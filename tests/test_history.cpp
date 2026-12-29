#include "kit/ViewHistory.h"

#include "doctest.h"

using uc::View2D;
using uc::ViewHistory;

namespace {

// Stands in for the app: a view that glides towards a target, and a history told about it the way the
// app tells it.
struct Flight {
    ViewHistory history;
    View2D view, heading;
    explicit Flight(const View2D& start, size_t longest = 500) : history(longest), view(start), heading(start) { history.start(start); }

    bool moving() const { return view != heading; }
    // The user starts a move of their own towards `to` (a wheel zoom, say).
    void userGoes(const View2D& to) {
        history.userMoves(heading);
        heading = to;
    }
    // The glide gets part of the way there: the view is somewhere between.
    void partWay() { view = {(view.x + heading.x) / 2, (view.y + heading.y) / 2, (view.height + heading.height) / 2}; }
    // The glide arrives and the picture comes to rest.
    void lands() {
        view = heading;
        history.rests(view);
    }
    // Backspace. Returns false if there was nowhere to go.
    bool back() {
        const auto to = history.back(view, moving(), heading);
        if (to) heading = *to;
        return to.has_value();
    }
};

const View2D v0{0.0, 0.0, 4.0}, v1{1.0, 0.0, 2.0}, v2{1.0, 1.0, 1.0}, v3{2.0, 1.0, 0.5};

}  // namespace

TEST_CASE("view history: Backspace walks back through the views the picture rested on") {
    Flight f(v0);
    f.userGoes(v1);
    f.lands();
    f.userGoes(v2);
    f.lands();

    REQUIRE(f.back());
    CHECK(f.heading == v1);
    f.lands();
    REQUIRE(f.back());
    CHECK(f.heading == v0);
    f.lands();
    CHECK_FALSE(f.back());  // nothing earlier
    CHECK(f.heading == v0);
}

TEST_CASE("view history: two quick presses step back twice, and nothing is lost") {
    Flight f(v0);
    f.userGoes(v1);
    f.lands();
    f.userGoes(v2);
    f.lands();

    REQUIRE(f.back());  // heading for v1
    f.partWay();
    REQUIRE(f.back());  // pressed again before arriving: on to v0
    CHECK(f.heading == v0);
    f.lands();
    CHECK(f.view == v0);

    // Moving on from there and stepping back returns to v0, where the two presses ended up.
    f.userGoes(v3);
    f.lands();
    REQUIRE(f.back());
    CHECK(f.heading == v0);
    f.lands();
    CHECK_FALSE(f.back());
}

TEST_CASE("view history: a third quick press with nothing earlier lets the step back finish") {
    Flight f(v0);
    f.userGoes(v1);
    f.lands();
    REQUIRE(f.back());  // heading for v0
    f.partWay();
    CHECK_FALSE(f.back());  // nothing before v0
    CHECK(f.heading == v0);
    f.lands();
    f.userGoes(v2);
    f.lands();
    REQUIRE(f.back());
    CHECK(f.heading == v0);
}

TEST_CASE("view history: Backspace part-way through a move of the user's own cancels that move") {
    Flight f(v0);
    f.userGoes(v1);
    f.lands();
    f.userGoes(v2);
    f.partWay();
    REQUIRE(f.back());
    CHECK(f.heading == v1);  // back to where the move started, not a step further
    f.lands();

    // The cancelled move left no trace, and the history still works afterwards.
    f.userGoes(v3);
    f.lands();
    REQUIRE(f.back());
    CHECK(f.heading == v1);
    f.lands();
    REQUIRE(f.back());
    CHECK(f.heading == v0);
}

TEST_CASE("view history: moving on part-way through a step back remembers where the step was heading") {
    Flight f(v0);
    f.userGoes(v1);
    f.lands();
    f.userGoes(v2);
    f.lands();
    REQUIRE(f.back());  // heading for v1
    f.partWay();
    f.userGoes(v3);  // the user zooms somewhere else before it arrives
    f.lands();

    REQUIRE(f.back());
    CHECK(f.heading == v1);
    f.lands();
    REQUIRE(f.back());
    CHECK(f.heading == v0);
}

TEST_CASE("view history: resting in the same place adds nothing, and the list has a longest length") {
    Flight f(v0, 3);
    f.history.rests(v0);
    f.history.rests(v0);
    CHECK(f.history.size() == 0);

    for (int i = 1; i <= 10; ++i) {
        f.userGoes({static_cast<double>(i), 0.0, 1.0});
        f.lands();
    }
    CHECK(f.history.size() == 3);
    REQUIRE(f.back());
    CHECK(f.heading == View2D{9.0, 0.0, 1.0});  // the newest are the ones kept
    f.lands();
    REQUIRE(f.back());
    f.lands();
    REQUIRE(f.back());
    CHECK(f.heading == View2D{7.0, 0.0, 1.0});
    f.lands();
    CHECK_FALSE(f.back());
}

TEST_CASE("view history: a view that turns by itself is still at rest, and Backspace steps back past the turning") {
    Flight f(v0);
    f.userGoes(v1);
    f.lands();
    // The picture turns slowly on its own for a while: the app follows it.
    const auto drift = [&](double by) {
        f.view.x += by;
        f.heading = f.view;
        f.history.drifts(f.view);
    };
    for (int i = 0; i < 100; ++i) drift(0.1);
    CHECK(f.history.size() == 1);  // none of that is a place to step back to

    // Backspace goes to the view before, not back along the turning.
    REQUIRE(f.back());
    CHECK(f.heading == v0);
    // It keeps turning on the way: that neither cancels the step back nor counts as arriving.
    f.partWay();
    f.history.drifts(f.view);
    f.lands();
    for (int i = 0; i < 10; ++i) drift(0.1);
    CHECK(f.history.size() == 0);
    CHECK_FALSE(f.back());  // back at the start: nowhere further to go

    // A move of the user's own, made while it turns, is one step.
    f.userGoes(v2);
    f.lands();
    for (int i = 0; i < 10; ++i) drift(0.1);
    f.userGoes(v3);
    f.lands();
    CHECK(f.history.size() == 2);
    REQUIRE(f.back());
    CHECK(f.heading.x == doctest::Approx(v2.x + 1.0));  // where the turning had carried the second view
    CHECK(f.heading.height == v2.height);
}
