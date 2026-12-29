// Taking back things done with the mouse: the steps Undo keeps, and what it hands back.
#include "Undo.h"

#include "doctest.h"

#include <cmath>
#include <optional>

namespace {

// The settings as they stand once a change has been made to them.
Undo::Settings applied(Undo::Settings settings, const Undo::Change& change) {
    for (const auto& [id, value] : change.settings) {
        if (value)
            settings[id] = *value;
        else
            settings.erase(id);
    }
    return settings;
}

}  // namespace

TEST_CASE("undo: a step is taken back, and can be done again") {
    Undo undo;
    CHECK(undo.steps() == 0);
    CHECK_FALSE(undo.back().has_value());
    CHECK_FALSE(undo.again().has_value());

    const Undo::Settings first{{"x", 1.0}, {"y", 2.0}, {"bright", 5.0}};
    Undo::Settings second = first;
    second["x"] = 1.5;
    undo.did(first, second);
    Undo::Settings third = second;
    third["y"] = -2.0;
    third["x"] = 3.0;
    undo.did(second, third);
    CHECK(undo.steps() == 2);

    // Back: the latest first, and only what that step changed.
    std::optional<Undo::Change> change = undo.back();
    REQUIRE(change.has_value());
    CHECK(change->settings.size() == 2);
    CHECK_FALSE(change->movesView);
    CHECK(applied(third, *change) == second);
    change = undo.back();
    REQUIRE(change.has_value());
    CHECK(change->settings.size() == 1);
    CHECK(applied(second, *change) == first);
    CHECK_FALSE(undo.back().has_value());
    CHECK(undo.undone() == 2);

    // Again: in the order they were made.
    change = undo.again();
    REQUIRE(change.has_value());
    CHECK(applied(first, *change) == second);
    change = undo.again();
    REQUIRE(change.has_value());
    CHECK(applied(second, *change) == third);
    CHECK_FALSE(undo.again().has_value());
    CHECK(undo.steps() == 2);
}

TEST_CASE("undo: a step leaves alone what has been changed since") {
    Undo undo;
    const Undo::Settings before{{"x", 1.0}, {"bright", 5.0}};
    Undo::Settings after = before;
    after["x"] = 4.0;
    undo.did(before, after);
    // A slider is moved (no step of its own), and then the step is taken back.
    Undo::Settings now = after;
    now["bright"] = 9.0;
    const std::optional<Undo::Change> change = undo.back();
    REQUIRE(change.has_value());
    now = applied(now, *change);
    CHECK(now.at("x") == 1.0);
    CHECK(now.at("bright") == 9.0);
}

TEST_CASE("undo: settings that come and go, and values that are not numbers") {
    Undo undo;
    const Undo::Settings before{{"kept", 1.0}, {"gone", 2.0}, {"odd", std::nan("")}};
    const Undo::Settings after{{"kept", 1.0}, {"new", 3.0}, {"odd", std::nan("")}};
    undo.did(before, after);
    REQUIRE(undo.steps() == 1);
    std::optional<Undo::Change> change = undo.back();
    REQUIRE(change.has_value());
    CHECK(change->settings.size() == 2);  // (not "kept", and not "odd": it did not change)
    Undo::Settings now = applied(after, *change);
    CHECK(now.count("new") == 0);
    CHECK(now.at("gone") == 2.0);
    change = undo.again();
    REQUIRE(change.has_value());
    now = applied(now, *change);
    CHECK(now.count("gone") == 0);
    CHECK(now.at("new") == 3.0);
}

TEST_CASE("undo: nothing changed is no step; a new step forgets what was taken back") {
    Undo undo;
    const Undo::Settings same{{"x", 1.0}};
    undo.did(same, same);
    CHECK(undo.steps() == 0);
    undo.did(same, same, uc::View2D{0.0, 0.0, 3.0}, uc::View2D{0.0, 0.0, 3.0});
    CHECK(undo.steps() == 0);

    undo.did({{"x", 1.0}}, {{"x", 2.0}});
    undo.did({{"x", 2.0}}, {{"x", 3.0}});
    REQUIRE(undo.back().has_value());
    CHECK(undo.undone() == 1);
    undo.did({{"x", 2.0}}, {{"x", 7.0}});
    CHECK(undo.undone() == 0);
    CHECK_FALSE(undo.again().has_value());
    CHECK(undo.steps() == 2);
    const std::optional<Undo::Change> change = undo.back();
    REQUIRE(change.has_value());
    CHECK(change->settings.at("x") == 2.0);

    undo.clear();
    CHECK(undo.steps() == 0);
    CHECK(undo.undone() == 0);
    CHECK_FALSE(undo.back().has_value());
}

TEST_CASE("undo: a step that started a picture puts the view back, and one that did not leaves it") {
    Undo undo;
    const uc::View2D here{0.5, -0.25, 3.0}, there{2.0, 1.0, 0.5};
    undo.did({{"made", 1.0}}, {{"made", 2.0}}, here, there);
    undo.did({{"count", 2.0}}, {{"count", 3.0}});
    // (A picture started where the last one was: the view is put back all the same, since it
    // may have been taken anywhere by the time the step is taken back.)
    undo.did({{"made", 2.0}}, {{"made", 3.0}}, there, there);
    std::optional<Undo::Change> change = undo.back();
    REQUIRE(change.has_value());
    CHECK(change->movesView);
    CHECK(change->view == there);
    change = undo.back();
    REQUIRE(change.has_value());
    CHECK_FALSE(change->movesView);
    change = undo.back();
    REQUIRE(change.has_value());
    CHECK(change->movesView);
    CHECK(change->view == here);
    CHECK(change->settings.at("made") == 1.0);
    change = undo.again();
    REQUIRE(change.has_value());
    CHECK(change->movesView);
    CHECK(change->view == there);
    // The view alone is a step too; nothing at all is none.
    undo.clear();
    undo.did({{"x", 1.0}}, {{"x", 1.0}}, here, there);
    CHECK(undo.steps() == 1);
    undo.did({{"x", 1.0}}, {{"x", 1.0}}, there, there);
    CHECK(undo.steps() == 1);
}

TEST_CASE("undo: a drag is one step, of what the handle changed and nothing that moved meanwhile") {
    Undo undo;
    Undo::Settings scene{{"x", 1.0}, {"y", 2.0}, {"clock", 0.0}, {"other", 5.0}};
    CHECK_FALSE(undo.making());
    for (int frame = 1; frame <= 10; ++frame) {
        const Undo::Settings before = scene;
        scene["x"] = 1.0 + frame;                 // the handle, this frame
        if (frame == 4) scene["partner"] = -1.0;  // (it brings a setting into being part of the way)
        undo.during(before, scene);
        scene["clock"] += 0.1;  // the picture's own clock, between frames
    }
    CHECK(undo.making());
    CHECK(undo.steps() == 0);
    undo.finish(scene);
    CHECK_FALSE(undo.making());
    REQUIRE(undo.steps() == 1);
    CHECK(undo.holds("x"));
    CHECK(undo.holds("partner"));
    CHECK_FALSE(undo.holds("clock"));
    CHECK_FALSE(undo.holds("y"));
    scene["clock"] = 7.0;
    const std::optional<Undo::Change> change = undo.back();
    REQUIRE(change.has_value());
    CHECK_FALSE(change->movesView);
    const Undo::Settings backed = applied(scene, *change);
    CHECK(backed == Undo::Settings{{"x", 1.0}, {"y", 2.0}, {"clock", 7.0}, {"other", 5.0}});
    CHECK(undo.holds("x"));  // (it can be done again: the step still holds it)
    CHECK(applied(backed, *undo.again()).at("x") == 11.0);

    // A thing dragged away and back again where it began is no step; nor is a drag forgotten
    // part of the way.
    undo.clear();
    Undo::Settings before = scene;
    scene["y"] = 9.0;
    undo.during(before, scene);
    before = scene;
    scene["y"] = 2.0;
    undo.during(before, scene);
    undo.finish(scene);
    CHECK(undo.steps() == 0);
    before = scene;
    scene["y"] = 9.0;
    undo.during(before, scene);
    undo.clear();
    CHECK_FALSE(undo.making());
    undo.finish(scene);
    CHECK(undo.steps() == 0);
    CHECK_FALSE(undo.holds("y"));

    // A step made while another is in the making (a button pressed before a roll of the wheel
    // was counted as over) ends that one first: they are taken back in the order they were done.
    before = scene;
    scene["y"] = 4.0;
    undo.during(before, scene);
    before = scene;
    scene["z"] = 1.0;
    undo.did(before, scene);
    CHECK_FALSE(undo.making());
    REQUIRE(undo.steps() == 2);
    std::optional<Undo::Change> last = undo.back();
    REQUIRE(last.has_value());
    CHECK(last->settings.count("z") == 1);
    CHECK(last->settings.count("y") == 0);
    last = undo.back();
    REQUIRE(last.has_value());
    REQUIRE(last->settings.at("y").has_value());
    CHECK(*last->settings.at("y") == 9.0);
}

TEST_CASE("undo: settings that differ only in their last digits are the same") {
    const Undo::Settings a = {{"x", 1.0}, {"y", -250.0}, {"z", 0.0}};
    CHECK(Undo::asGoodAsSame(a, a));
    CHECK(Undo::asGoodAsSame(a, {{"x", 1.0 + 1e-12}, {"y", -250.0 * (1.0 + 1e-13)}, {"z", 1e-15}}));
    CHECK_FALSE(Undo::asGoodAsSame(a, {{"x", 1.0006}, {"y", -250.0}, {"z", 0.0}}));
    CHECK_FALSE(Undo::asGoodAsSame(a, {{"x", 1.0}, {"y", -250.0}}));
    CHECK_FALSE(Undo::asGoodAsSame(a, {{"x", 1.0}, {"y", -250.0}, {"w", 0.0}}));
    CHECK_FALSE(Undo::asGoodAsSame(a, {{"x", std::nan("")}, {"y", -250.0}, {"z", 0.0}}));
}

TEST_CASE("undo: no more steps are kept than it was made for") {
    Undo undo(3);
    for (int i = 0; i < 10; ++i) undo.did({{"x", static_cast<double>(i)}}, {{"x", i + 1.0}});
    CHECK(undo.steps() == 3);
    std::optional<Undo::Change> change;
    double last = -1.0;
    while ((change = undo.back())) last = *change->settings.at("x");
    CHECK(last == 7.0);  // the oldest kept is the eighth
}
