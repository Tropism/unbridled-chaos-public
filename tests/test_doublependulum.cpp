// The double pendulum: its sums against values worked out by hand, against what a pendulum
// must do (keep its energy, swing as the textbooks say when the swings are small, never go
// over the top without the energy to), and the picture the graphics card draws against the
// same sums on the processor. Then the pendulums a click lets go.
#include "FieldCheck.h"
#include "doublependulum/Swing.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

using namespace uc::modules::doublependulum;

namespace {

uc::Module* pendulumModule(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("doublependulum");
    REQUIRE(module != nullptr);
    return module;
}

}  // namespace

TEST_CASE("double pendulum: how the arms speed up, at places worked out by hand") {
    double upper = 9.0, lower = 9.0;
    // Hanging at rest, nothing happens.
    rates(0.0, 0.0, 0.0, 0.0, upper, lower);
    CHECK(upper == 0.0);
    CHECK(lower == 0.0);
    // The upper arm level and the lower hanging from its end: the upper falls as one pendulum
    // would, and the lower, hanging straight, is not turned.
    rates(kPi / 2.0, 0.0, 0.0, 0.0, upper, lower);
    CHECK(upper == doctest::Approx(-1.0));
    CHECK(lower == doctest::Approx(0.0));
    // The lower arm level on a hanging upper arm: it falls as one pendulum would, and for
    // that moment pulls the upper neither way.
    rates(0.0, kPi / 2.0, 0.0, 0.0, upper, lower);
    CHECK(upper == doctest::Approx(0.0));
    CHECK(lower == doctest::Approx(-1.0));
    // Both arms in one straight line, lifted. The arms pull each bob only along that line, so
    // across it each falls by its own weight, as one pendulum's bob would: the upper arm
    // turns at minus the sine, and the lower, carried along with it, is not turned itself.
    rates(1.0, 1.0, 0.0, 0.0, upper, lower);
    CHECK(upper == doctest::Approx(-std::sin(1.0)));
    CHECK(lower == doctest::Approx(0.0));
}

TEST_CASE("double pendulum: it keeps its energy as it swings") {
    CHECK(energy(0.0, 0.0, 0.0, 0.0) == -3.0);
    CHECK(energy(kPi / 2.0, kPi / 2.0, 0.0, 0.0) == doctest::Approx(0.0));
    const double starts[3][2] = {{1.0, 0.5}, {2.5, -1.0}, {3.0, 3.0}};
    for (const auto& start : starts) {
        CAPTURE(start[0]);
        // With the fine step the swinging pendulums are drawn with.
        double a = start[0], b = start[1], p = 0.0, q = 0.0;
        const double began = energy(a, b, p, q);
        double worst = 0.0;
        for (int i = 0; i < 10000; ++i) {
            stepped(a, b, p, q, 0.004);
            worst = std::max(worst, std::fabs(energy(a, b, p, q) - began));
        }
        CHECK(worst < 1e-6);
        // And with the map's coarser one, over the time the map watches for: near enough.
        a = start[0], b = start[1], p = 0.0, q = 0.0;
        worst = 0.0;
        for (int i = 0; i < 1250; ++i) {
            stepped(a, b, p, q, 0.04);
            worst = std::max(worst, std::fabs(energy(a, b, p, q) - began));
        }
        CHECK(worst < 0.01);
    }
}

TEST_CASE("double pendulum: small swings are the two the textbooks give") {
    // Swinging a little, a double pendulum with equal arms and bobs has two simple motions.
    // In step, the lower arm leaning root 2 times as far as the upper: a swing takes 2 pi over
    // the root of (2 - root 2). Out of step, the lower arm as far the other way: 2 pi over the
    // root of (2 + root 2). After one such time the pendulum is back where it started.
    const double root = std::sqrt(2.0);
    const double cases[2][2] = {{root, 2.0 - root}, {-root, 2.0 + root}};
    for (const auto& c : cases) {
        CAPTURE(c[0]);
        const double period = 2.0 * kPi / std::sqrt(c[1]);
        const int steps = 20000;
        double a = 1e-3, b = 1e-3 * c[0], p = 0.0, q = 0.0;
        for (int i = 0; i < steps / 2; ++i) stepped(a, b, p, q, period / steps);
        CHECK(std::fabs(a + 1e-3) < 1e-7);
        CHECK(std::fabs(b + 1e-3 * c[0]) < 1e-7);
        for (int i = 0; i < steps / 2; ++i) stepped(a, b, p, q, period / steps);
        CHECK(std::fabs(a - 1e-3) < 1e-7);
        CHECK(std::fabs(b - 1e-3 * c[0]) < 1e-7);
    }
}

TEST_CASE("double pendulum: no arm goes over the top without the energy to, and a mirrored start is a mirrored swing") {
    int forbidden = 0, flipped = 0, all = 0;
    for (int i = 0; i < 40; ++i)
        for (int j = 0; j < 40; ++j) {
            const float a = static_cast<float>(-kPi + (i + 0.5) * 2.0 * kPi / 40.0),
                        b = static_cast<float>(-kPi + (j + 0.5) * 2.0 * kPi / 40.0);
            const int after = flipsAfter(a, b, 0.04f, 1250);
            ++all;
            if (after > 0) ++flipped;
            if (cannotFlip(a, b)) {
                ++forbidden;
                CHECK(after == -1);
            }
            // (The sums are odd in the angles: every step of the mirrored swing is the mirror's.)
            CHECK(flipsAfter(-a, -b, 0.04f, 1250) == after);
        }
    // Three starts in ten have too little energy, and most of the rest go over.
    CHECK(forbidden > all / 5);
    CHECK(forbidden < all / 3);
    CHECK(flipped > all / 2);
    // Let go from nearly straight up, it is over at once; hanging, never.
    const int soon = flipsAfter(3.0, 3.0, 0.04, 1250);
    CHECK(soon > 0);
    CHECK(soon < 100);
    CHECK(flipsAfter(0.0, 0.0, 0.04, 1250) == -1);
    CHECK(flipsAfter(0.5, -0.5, 0.04, 1250) == -1);
    // A start written a whole turn round is the same start.
    CHECK(wrapped(3.0 + 2.0 * kPi) == doctest::Approx(3.0));
    CHECK(wrapped(-3.0 - 4.0 * kPi) == doctest::Approx(-3.0));
    CHECK(wrapped(4.0) == doctest::Approx(4.0 - 2.0 * kPi));
    CHECK(flipsAfter(3.0 + 2.0 * kPi, 3.0 - 2.0 * kPi, 0.04, 1250) == soon);
}

TEST_CASE("double pendulum: the picture the card draws is the one the processor works out") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = pendulumModule(registry);
    uc::Scene scene = module->defaultScene();
    scene.params["watch"] = 30.0;
    const int width = 160, height = 90;
    // Point for point where the answer can be pinned down: where no arm goes over, and where
    // one goes over before chaos has had time to tell. (The picture's number is the time
    // times kPerUnit; a step either way is 0.4 of it.)
    const Agreement a = compareField(*module, context, scene, width, height, kSingleGrain, 4.0f);
    CAPTURE(a.steady);
    CAPTURE(a.different);
    CAPTURE(a.inside);
    CHECK(a.steady > a.pixels * 0.35);
    CHECK(a.different <= a.steady / 200);
    CHECK(a.inside > a.pixels / 4);
    CHECK(a.highest > 20.0);
    // And on the whole, chaos included: as many starts go over on the card as on the
    // processor, and where both go over they take as long on average.
    std::vector<float> field;
    REQUIRE(module->renderField(context, scene, width, height, field, 1));
    int cardOver = 0, processorOver = 0, forbidden = 0;
    double cardSum = 0.0, processorSum = 0.0;
    for (int py = 0; py < height; ++py)
        for (int px = 0; px < width; ++px) {
            const uc::Point2D at = uc::planeFromPixel(scene.view, width, height, px + 0.5, py + 0.5);
            double expected = 0.0;
            REQUIRE(module->evaluate(scene, at.x, at.y, expected));
            const float got = field[static_cast<size_t>(py) * width + px];
            if (got >= 0.0f) ++cardOver, cardSum += got;
            if (expected >= 0.0) ++processorOver, processorSum += expected;
            if (cannotFlip(wrapped(at.x), wrapped(at.y))) {
                ++forbidden;
                CHECK(got < 0.0f);
            }
        }
    CHECK(forbidden > 1000);
    CHECK(std::abs(cardOver - processorOver) < width * height / 100);
    CHECK(cardSum / cardOver == doctest::Approx(processorSum / processorOver).epsilon(0.05));
    // The rough picture a moving view is shown holds the same numbers, block by block.
    const Agreement rough = compareField(*module, context, scene, width, height, kSingleGrain, 4.0f, 4);
    CHECK(rough.steady > rough.pixels * 0.4);
    CHECK(rough.different <= rough.steady / 200);
}

TEST_CASE("double pendulum: the map repeats with every whole turn, and watching longer finds more") {
    uc::ModuleRegistry registry;
    uc::Module* module = pendulumModule(registry);
    uc::Scene scene = module->defaultScene();
    double here = 0.0, there = 0.0;
    REQUIRE(module->evaluate(scene, 2.9, 2.5, here));
    REQUIRE(module->evaluate(scene, 2.9 - 2.0 * kPi, 2.5 + 2.0 * kPi, there));
    CHECK(here > 0.0);
    CHECK(std::fabs(there - here) <= 0.41);  // (the same to a step: a turn round is not quite the same float)
    // The picture's number is the time, times kPerUnit.
    CHECK(here == doctest::Approx(flipsAfter(2.9f, 2.5f, 0.04f, 1250) * 0.04 * kPerUnit));
    // Watched for longer, more starts are seen to go over, and none that did stops doing so.
    int brief = 0, longer = 0;
    uc::Scene patient = scene;
    scene.params["watch"] = 10.0;
    patient.params["watch"] = 80.0;
    for (int i = 0; i < 400; ++i) {
        const double x = -3.0 + 6.0 * (i % 20) / 19.0, y = -3.0 + 6.0 * (i / 20) / 19.0;
        double quick = 0.0, slow = 0.0;
        module->evaluate(scene, x, y, quick);
        module->evaluate(patient, x, y, slow);
        if (quick >= 0.0) {
            ++brief;
            CHECK(slow == quick);
        }
        if (slow >= 0.0) ++longer;
    }
    CHECK(longer > brief);
    // Nonsense in a scene is brought into range.
    scene.params["watch"] = std::nan("");
    double value = 0.0;
    CHECK(module->evaluate(scene, 2.9, 2.5, value));
    CHECK(value == here);
    scene.params["watch"] = 1e9;
    CHECK(module->evaluate(scene, 0.1, 0.1, value));
    CHECK(value == -1.0);
}

TEST_CASE("double pendulum: a click lets pendulums go, which swing, are drawn and are stopped") {
    uc::ModuleRegistry registry;
    uc::Module* module = pendulumModule(registry);
    uc::Scene scene = module->defaultScene();
    module->tidy(scene);
    CHECK(module->note(scene) == "doublependulum");
    CHECK(module->openingView(scene) == scene.view);
    const double tall = scene.view.height;
    const auto said = [&]() {
        std::string all;
        for (const std::string& line : module->readout(scene).lines) all += line + "\n";
        return all;
    };
    // With none let go there is the pendulum held ready (its arms, the pivot, and a ring on the
    // map where it stands), which every picture ends with.
    uc::Traces drawn;
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() == 1);
    CHECK(drawn.spots.size() == 2);
    CHECK(said().find("click the map") != std::string::npos);
    CHECK_FALSE(module->animate(scene, 0.05));

    // One click, one pendulum: its path over the map, the path of its lower bob, and its two
    // arms; a ring where it was let go, its upper bob, and the pivot.
    uc::Click click;
    click.x = 0.5, click.y = 0.25, click.aspect = 16.0 / 9.0;
    const double startX = 0.5 * (16.0 / 9.0) * tall * 0.5, startY = 0.25 * tall * 0.5;
    const uc::Scene before = scene;
    REQUIRE(module->clicked(scene, click));
    // The pendulums are the window's, and no scene's: the click leaves the scene as it was
    // (the pendulum held ready too), so that no step Ctrl+Z could take back is lost by it.
    CHECK(scene.params == before.params);
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() == 4);
    REQUIRE(drawn.spots.size() == 4);
    // (Last of the spots, the held one's ring on the map: where it stood, not where the click was.)
    CHECK(drawn.spots.back().hollow);
    CHECK(drawn.spots.back().x == doctest::Approx(before.param("heldA", 9.0)));
    CHECK(drawn.spots.back().y == doctest::Approx(before.param("heldB", 9.0)));
    CHECK_FALSE(drawn.spots[2].hollow);  // (the pivot is a dot)
    CHECK(drawn.spots[0].x == doctest::Approx(startX));
    CHECK(drawn.spots[0].y == doctest::Approx(startY));
    CHECK(drawn.spots[0].hollow);
    CHECK(drawn.lines[0].points.back().x == doctest::Approx(startX));
    CHECK(drawn.lines[0].head);
    const auto armsOf = [&](const uc::Traces& traces, size_t pendulum) {
        const uc::Trace& arms = traces.lines[pendulum * 3 + 2];
        REQUIRE(arms.points.size() == 3);
        const double upper = std::hypot(arms.points[1].x - arms.points[0].x, arms.points[1].y - arms.points[0].y);
        const double lower = std::hypot(arms.points[2].x - arms.points[1].x, arms.points[2].y - arms.points[1].y);
        CHECK(upper == doctest::Approx(lower));
        CHECK_FALSE(arms.fades);
        return upper;
    };
    const double arm = armsOf(drawn, 0);
    CHECK(arm > tall * 0.05);
    CHECK(arm < tall * 0.2);
    // As it was let go, the upper arm stands at the angle clicked on: startX round from
    // hanging down, anticlockwise.
    const uc::Trace& arms = drawn.lines[2];
    CHECK(arms.points[1].x - arms.points[0].x == doctest::Approx(arm * std::sin(startX)));
    CHECK(arms.points[1].y - arms.points[0].y == doctest::Approx(-arm * std::cos(startX)));
    CHECK(said().find("1 pendulum swinging") != std::string::npos);

    // It swings: its arms keep their length, its angles move off from where they began, and
    // the ring stays where it was let go.
    for (int i = 0; i < 40; ++i) CHECK(module->animate(scene, 0.05));
    uc::Traces later;
    module->traces(scene, later);
    REQUIRE(later.lines.size() == 4);
    CHECK(armsOf(later, 0) == doctest::Approx(arm));
    CHECK(later.lines[0].points.size() > 50);
    CHECK(std::hypot(later.lines[0].points.back().x - startX, later.lines[0].points.back().y - startY) > 0.05);
    CHECK(later.lines[0].points.front().x == doctest::Approx(startX));
    CHECK(later.spots[0].x == doctest::Approx(startX));
    CHECK(later.lines[1].points.size() > 50);
    // In a view twice as tall the pendulum is drawn twice as large: the same size on screen.
    uc::Scene wide = scene;
    wide.view.height = tall * 2.0;
    uc::Traces wider;
    module->traces(wide, wider);
    CHECK(armsOf(wider, 0) == doctest::Approx(arm * 2.0));

    // Several at one click, from almost the same two angles: the panel says how far apart
    // they began, and how far apart they are.
    scene.params["together"] = 5.0;
    click.x = -0.4, click.y = 0.7;
    REQUIRE(module->clicked(scene, click));
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() == 19);
    CHECK(said().find("6 pendulums swinging") != std::string::npos);
    CHECK(said().find("The last 5 were let go") != std::string::npos);
    // (They began a few degrees apart, a few pixels in this view; and however many times an
    // arm has gone round, two arms are never said to point more than half a turn apart.)
    {
        const std::string all = said();
        const size_t at = all.find("with their arms ");
        REQUIRE(at != std::string::npos);
        const double degrees = std::atof(all.c_str() + at + 16);
        CHECK(degrees > 1.0);
        CHECK(degrees < 4.0);
    }
    for (int i = 0; i < 400; ++i) module->animate(scene, 0.05);
    {
        const std::string all = said();
        const size_t at = all.find("as much as ");
        REQUIRE(at != std::string::npos);
        const double degrees = std::atof(all.c_str() + at + 11);
        CHECK(degrees > 5.0);
        CHECK(degrees <= 180.0);
    }
    const double clickedX = -0.4 * (16.0 / 9.0) * tall * 0.5, clickedY = 0.7 * tall * 0.5;
    for (size_t i = 1; i < 6; ++i) {
        const uc::Spot& start = drawn.spots[i * 2];
        const double off = std::hypot(start.x - clickedX, start.y - clickedY);
        CHECK(off > 0.0);
        CHECK(off < tall * 0.01);
    }
    // No more than a dozen at once: the oldest go.
    for (int i = 0; i < 3; ++i) REQUIRE(module->clicked(scene, click));
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() == 37);
    CHECK(said().find("12 pendulums swinging") != std::string::npos);

    // A click in another copy of the map lets one go there: the ring is where the click was.
    module->pressed(scene, "clear");
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() == 1);
    CHECK_FALSE(module->animate(scene, 0.05));
    scene.params["together"] = 1.0;
    scene.view = {4.0 * kPi, -2.0 * kPi, tall};
    click.x = 0.0, click.y = 0.3;
    REQUIRE(module->clicked(scene, click));
    module->traces(scene, drawn);
    REQUIRE(drawn.spots.size() == 4);
    CHECK(drawn.spots[0].x == doctest::Approx(4.0 * kPi));
    CHECK(drawn.spots[0].y == doctest::Approx(-2.0 * kPi + 0.3 * tall * 0.5));
    // And it is the pendulum of that place in the first copy: its upper arm hangs (two whole
    // turns round is no lift at all), its lower is lifted by what the click was above the middle.
    {
        const uc::Trace& copyArms = drawn.lines[2];
        const double length = std::hypot(copyArms.points[1].x - copyArms.points[0].x, copyArms.points[1].y - copyArms.points[0].y);
        CHECK(copyArms.points[1].x - copyArms.points[0].x == doctest::Approx(0.0).epsilon(1e-9));
        CHECK(copyArms.points[1].y - copyArms.points[0].y == doctest::Approx(-length));
        CHECK(copyArms.points[2].x - copyArms.points[1].x == doctest::Approx(length * std::sin(0.3 * tall * 0.5)));
    }
    // Nonsense is no click.
    click.x = std::nan("");
    CHECK_FALSE(module->clicked(scene, click));
    module->pressed(scene, "clear");
}

TEST_CASE("double pendulum: the oldest goes at a dozen, each stops after two minutes, and the frame rate does not matter") {
    uc::ModuleRegistry registry;
    uc::Module* module = pendulumModule(registry);
    uc::Scene scene = module->defaultScene();
    module->tidy(scene);
    uc::Click click;
    click.aspect = 16.0 / 9.0;
    // Thirteen let go one by one, each a little further right: the first is the one that goes.
    for (int i = 0; i < 13; ++i) {
        click.x = -0.3 + 0.05 * i, click.y = 0.4;
        REQUIRE(module->clicked(scene, click));
    }
    uc::Traces drawn;
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() >= 36);
    const double tall = scene.view.height;
    CHECK(drawn.spots[0].x == doctest::Approx((-0.3 + 0.05) * (16.0 / 9.0) * tall * 0.5));
    // They fade over their last seconds and are gone after two minutes.
    module->pressed(scene, "clear");
    click.x = 0.2, click.y = 0.1;
    REQUIRE(module->clicked(scene, click));
    for (int i = 0; i < 1150; ++i) REQUIRE(module->animate(scene, 0.1));  // 115 seconds
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() >= 3);
    CHECK(drawn.lines[2].strength < 1.0f);
    CHECK(drawn.lines[2].strength > 0.0f);
    for (int i = 0; i < 60; ++i) module->animate(scene, 0.1);
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() < 3);
    CHECK_FALSE(module->animate(scene, 0.1));

    // The same seconds in one piece or in several give the same swing (to the fineness of the
    // steps, over a time too short for chaos to tell); and a long pause is not caught up on.
    uc::ModuleRegistry otherRegistry;
    uc::Module* other = pendulumModule(otherRegistry);
    click.x = 0.1, click.y = 0.2;
    REQUIRE(module->clicked(scene, click));
    REQUIRE(other->clicked(scene, click));
    for (int i = 0; i < 10; ++i) module->animate(scene, 0.1);
    for (int i = 0; i < 40; ++i) other->animate(scene, 0.025);
    uc::Traces whole, pieces;
    module->traces(scene, whole);
    other->traces(scene, pieces);
    REQUIRE(whole.lines.size() >= 3);
    REQUIRE(pieces.lines.size() >= 3);
    CHECK(whole.lines[0].points.back().x == doctest::Approx(pieces.lines[0].points.back().x).epsilon(1e-6));
    CHECK(whole.lines[0].points.back().y == doctest::Approx(pieces.lines[0].points.back().y).epsilon(1e-6));
    CHECK(std::hypot(whole.lines[0].points.back().x - whole.lines[0].points.front().x,
                     whole.lines[0].points.back().y - whole.lines[0].points.front().y) > 0.01);
    module->animate(scene, 30.0);
    other->animate(scene, 0.1);
    module->traces(scene, whole);
    other->traces(scene, pieces);
    CHECK(whole.lines[0].points.back().x == doctest::Approx(pieces.lines[0].points.back().x).epsilon(1e-6));
    module->pressed(scene, "clear");
    other->pressed(scene, "clear");
}

TEST_CASE("double pendulum: many turns from the middle the card still draws the same map") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = pendulumModule(registry);
    uc::Scene scene = module->defaultScene();
    scene.params["watch"] = 20.0;
    // One part of the map, here and a hundred thousand turns away, where single precision
    // could tell only a dozen starts apart across the picture: the same numbers, pixel for
    // pixel but for a few where chaos has the last word (the far one is worked out in the
    // copy nearest 0).
    scene.view = {2.2, 1.9, 0.5};
    std::vector<float> here, there;
    REQUIRE(module->renderField(context, scene, 96, 54, here, 1));
    scene.view = {2.2 + 2e5 * kPi, 1.9 - 2e5 * kPi, 0.5};
    REQUIRE(module->renderField(context, scene, 96, 54, there, 1));
    REQUIRE(here.size() == there.size());
    int same = 0, over = 0;
    for (size_t i = 0; i < here.size(); ++i) {
        if (std::fabs(here[i] - there[i]) <= 0.41f) ++same;
        if (here[i] >= 0.0f) ++over;
    }
    CHECK(over > static_cast<int>(here.size()) / 2);
    CHECK(same >= static_cast<int>(here.size()) * 9 / 10);
}

TEST_CASE("double pendulum: the pendulum held ready is set by its bobs and let go by a click on one") {
    uc::ModuleRegistry registry;
    uc::Module* module = pendulumModule(registry);
    uc::Scene scene = module->defaultScene();
    module->tidy(scene);
    const auto said = [&]() {
        std::string all;
        for (const std::string& line : module->readout(scene).lines) all += line + "\n";
        return all;
    };
    // Two handles: the upper bob an arm's length from the pivot, the lower an arm's length
    // from the upper, each at its angle from hanging down. The arms drawn end on them.
    std::vector<uc::Handle> bobs = module->handles(scene);
    REQUIRE(bobs.size() == 2);
    uc::Traces drawn;
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() == 1);
    REQUIRE(drawn.lines[0].points.size() == 3);
    const uc::Point2D pivot = drawn.lines[0].points[0];
    CHECK(drawn.lines[0].points[1].x == doctest::Approx(bobs[0].x));
    CHECK(drawn.lines[0].points[2].y == doctest::Approx(bobs[1].y));
    const double arm = std::hypot(bobs[0].x - pivot.x, bobs[0].y - pivot.y);
    CHECK(std::hypot(bobs[1].x - bobs[0].x, bobs[1].y - bobs[0].y) == doctest::Approx(arm));
    const double a = scene.param("heldA", 9.0), b = scene.param("heldB", 9.0);
    CHECK(bobs[0].x - pivot.x == doctest::Approx(arm * std::sin(a)));
    CHECK(bobs[0].y - pivot.y == doctest::Approx(-arm * std::cos(a)));
    CHECK(bobs[1].x - bobs[0].x == doctest::Approx(arm * std::sin(b)));
    // The ring on the map is at those two angles.
    CHECK(drawn.spots.back().x == doctest::Approx(a));
    CHECK(drawn.spots.back().y == doctest::Approx(b));

    // The upper bob dragged out level to the right, however far: the upper arm is level, and
    // the lower arm goes along pointing as it did.
    module->handleMoved(scene, 0, pivot.x + arm * 7.0, pivot.y);
    module->tidy(scene);
    CHECK(scene.param("heldA", 9.0) == doctest::Approx(kPi / 2.0));
    CHECK(scene.param("heldB", 9.0) == doctest::Approx(b));
    bobs = module->handles(scene);
    CHECK(bobs[0].x == doctest::Approx(pivot.x + arm));
    CHECK(bobs[0].y == doctest::Approx(pivot.y));
    // The lower bob taken straight below its joint: the lower arm hangs. Straight above: it
    // stands on end (half a turn, either way round).
    module->handleMoved(scene, 1, bobs[0].x, bobs[0].y - arm * 0.3);
    CHECK(scene.param("heldB", 9.0) == doctest::Approx(0.0));
    module->handleMoved(scene, 1, bobs[0].x, bobs[0].y + arm * 3.0);
    module->tidy(scene);
    CHECK(std::fabs(scene.param("heldB", 9.0)) == doctest::Approx(kPi));
    // Out to the lower left of its joint, an eighth of a turn from hanging: the arm points there
    // (to the left of hanging is the negative way round). Up and to the right, three eighths.
    module->handleMoved(scene, 1, bobs[0].x - arm * 2.0, bobs[0].y - arm * 2.0);
    CHECK(scene.param("heldB", 9.0) == doctest::Approx(-kPi / 4.0));
    module->handleMoved(scene, 1, bobs[0].x + arm * 0.5, bobs[0].y + arm * 0.5);
    CHECK(scene.param("heldB", 9.0) == doctest::Approx(3.0 * kPi / 4.0));
    // And the upper bob likewise, up and to the left.
    module->handleMoved(scene, 0, pivot.x - arm, pivot.y + arm);
    CHECK(scene.param("heldA", 9.0) == doctest::Approx(-3.0 * kPi / 4.0));
    bobs = module->handles(scene);
    CHECK(bobs[0].x == doctest::Approx(pivot.x - arm * std::sqrt(0.5)));
    CHECK(bobs[0].y == doctest::Approx(pivot.y + arm * std::sqrt(0.5)));
    // Nonsense moves nothing; nor does a bob there is not, nor one put right on its joint.
    const uc::Scene set = scene;
    module->handleMoved(scene, 0, std::nan(""), 0.0);
    module->handleMoved(scene, 2, 1.0, 1.0);
    module->handleMoved(scene, -1, 1.0, 1.0);
    module->handleMoved(scene, 0, pivot.x, pivot.y);
    CHECK(scene.params == set.params);
    // How it stands is no part of the map: the same picture, and the view stays.
    CHECK(module->samePicture(module->defaultScene(), scene));
    uc::Scene longer = scene;
    longer.params["watch"] = 80.0;
    CHECK_FALSE(module->samePicture(longer, scene));

    // What it would do, said in the panel: hanging low, energy forbids; nearly on end, over soon.
    scene.params["heldA"] = 0.3, scene.params["heldB"] = -0.4;
    CHECK(said().find("too little energy") != std::string::npos);
    scene.params["heldA"] = 3.0, scene.params["heldB"] = 3.0;
    CHECK(said().find("over the top after") != std::string::npos);
    // (Outside the part energy forbids, and not over in a short watch.)
    scene.params["heldA"] = 0.9, scene.params["heldB"] = 1.9, scene.params["watch"] = 10.0;
    REQUIRE_FALSE(cannotFlip(0.9f, 1.9f));
    REQUIRE(flipsAfter(0.9f, 1.9f, 0.04f, 250) < 0);
    CHECK(said().find("in the time watched") != std::string::npos);
    scene.params["watch"] = 50.0;

    // A click on a bob lets it go as it stands, and it stays held, ready to go again: nothing
    // in the scene changes. The one let go starts on the held one's ring.
    scene.params["heldA"] = 2.0, scene.params["heldB"] = -1.5;
    const uc::Scene held = scene;
    CHECK_FALSE(module->handleClicked(scene, 1));
    CHECK(scene.params == held.params);
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() == 4);
    CHECK(drawn.spots[0].x == doctest::Approx(2.0));
    CHECK(drawn.spots[0].y == doctest::Approx(-1.5));
    CHECK(drawn.spots[0].hollow);
    CHECK(said().find("1 pendulum swinging") != std::string::npos);
    // As it is let go its arms lie on the held one's.
    CHECK(drawn.lines[2].points[2].x == doctest::Approx(drawn.lines[3].points[2].x));
    CHECK(drawn.lines[2].points[2].y == doctest::Approx(drawn.lines[3].points[2].y));
    // The button does the same, and "Let go together" counts for both.
    scene.params["together"] = 4.0;
    const uc::Scene four = scene;
    module->pressed(scene, "letgo");
    CHECK(scene.params == four.params);
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() == 16);
    CHECK_FALSE(module->handleClicked(scene, 7));
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() == 16);
    // In a view many turns away it is let go, and its ring drawn, in the copy of the map in view.
    module->pressed(scene, "clear");
    scene.params["together"] = 1.0;
    scene.view = {6.0 * kPi + 0.5, -4.0 * kPi, 3.0};
    CHECK_FALSE(module->handleClicked(scene, 0));
    module->traces(scene, drawn);
    REQUIRE(drawn.spots.size() == 4);
    CHECK(drawn.spots[0].x == doctest::Approx(6.0 * kPi + 2.0));
    CHECK(drawn.spots[0].y == doctest::Approx(-4.0 * kPi - 1.5));
    CHECK(drawn.spots.back().x == doctest::Approx(6.0 * kPi + 2.0));
    CHECK(drawn.spots.back().y == doctest::Approx(-4.0 * kPi - 1.5));
    // The handles went with the view: the same size and place on the screen.
    bobs = module->handles(scene);
    CHECK(std::hypot(bobs[1].x - bobs[0].x, bobs[1].y - bobs[0].y) == doctest::Approx(arm * 3.0 / 6.9));
    // Nonsense in a scene is the usual pendulum, not a broken one.
    scene.params["heldA"] = std::nan("");
    bobs = module->handles(scene);
    CHECK(std::isfinite(bobs[0].x));
    CHECK(std::isfinite(bobs[1].y));
    module->pressed(scene, "clear");
}

TEST_CASE("double pendulum: the wheel over a bob turns its arm a hundredth of a degree, and a nudged one is let go beside the one before") {
    uc::ModuleRegistry registry;
    uc::Module* module = pendulumModule(registry);
    uc::Scene scene = module->defaultScene();
    module->tidy(scene);
    const auto said = [&]() {
        std::string all;
        for (const std::string& line : module->readout(scene).lines) all += line + "\n";
        return all;
    };
    const double degree = kPi / 180.0;
    scene.params["heldA"] = 150.0 * degree, scene.params["heldB"] = -120.0 * degree;
    // The panel says how it stands, to the hundredth of a degree.
    CHECK(said().find("upper arm 150.00 degrees from hanging and its lower -120.00") != std::string::npos);
    // A notch forward over the lower bob: a hundredth of a degree anticlockwise, and the upper
    // arm as it was. Back again, and over the upper bob; parts of a notch count.
    uc::Scene before = scene;
    CHECK(module->handleRolled(scene, 1, 1.0, false));
    CHECK(scene.param("heldB", 9.0) == doctest::Approx(-119.99 * degree).epsilon(1e-9));
    CHECK(scene.param("heldA", 9.0) == before.param("heldA", 8.0));
    CHECK(said().find("lower -119.99") != std::string::npos);
    CHECK(module->samePicture(before, scene));
    CHECK(module->handleRolled(scene, 1, -1.0, false));
    CHECK(scene.param("heldB", 9.0) == doctest::Approx(-120.0 * degree).epsilon(1e-12));
    CHECK(module->handleRolled(scene, 0, -2.5, false));
    CHECK(scene.param("heldA", 9.0) == doctest::Approx(149.975 * degree).epsilon(1e-9));
    // With Shift a notch is a whole degree; and past straight up the angle comes round.
    scene.params["heldA"] = 179.5 * degree;
    CHECK(module->handleRolled(scene, 0, 1.0, true));
    CHECK(scene.param("heldA", 9.0) == doctest::Approx(-179.5 * degree).epsilon(1e-9));
    module->tidy(scene);
    CHECK(scene.param("heldA", 9.0) == doctest::Approx(-179.5 * degree).epsilon(1e-9));
    // A bob there is not, or nonsense for notches, leaves the wheel to the view.
    before = scene;
    CHECK_FALSE(module->handleRolled(scene, 2, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, -1, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, 0, std::nan(""), false));
    CHECK(scene.params == before.params);

    // Let go, left to swing two seconds, nudged by one notch and let go again: the one before
    // is taken back and goes again beside it. Two pendulums, both just started, a hundredth
    // of a degree apart.
    const auto apartNow = [&]() {
        const std::string all = said();
        const size_t at = all.find("as much as ");
        REQUIRE(at != std::string::npos);
        return std::atof(all.c_str() + at + 11);
    };
    scene.params["heldA"] = 150.0 * degree, scene.params["heldB"] = -120.0 * degree;
    module->handleClicked(scene, 1);
    for (int i = 0; i < 20; ++i) module->animate(scene, 0.1);
    uc::Traces drawn;
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() == 4);
    CHECK(drawn.lines[0].points.size() > 50);  // (it has been somewhere)
    module->handleRolled(scene, 1, 1.0, false);
    module->handleClicked(scene, 1);
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() == 7);
    CHECK(drawn.lines[0].points.size() <= 2);
    CHECK(drawn.lines[3].points.size() <= 2);
    CHECK(drawn.spots[0].x == doctest::Approx(150.0 * degree));
    CHECK(drawn.spots[0].y == doctest::Approx(-120.0 * degree));
    CHECK(drawn.spots[2].y == doctest::Approx(-119.99 * degree));
    {
        const std::string all = said();
        const size_t at = all.find("The last 2 were let go with their arms ");
        REQUIRE(at != std::string::npos);
        CHECK(std::atof(all.c_str() + at + 39) == doctest::Approx(0.01).epsilon(0.01));
    }
    // They are the same age, so at first they are together (two of different ages would be
    // a hundred degrees apart within half a second, nudge or no nudge)...
    CHECK(apartNow() < 0.5);
    for (int i = 0; i < 5; ++i) module->animate(scene, 0.1);
    CHECK(apartNow() < 2.0);
    // ...and chaos does the rest: within a minute on the screen they point far apart.
    double most = 0.0;
    for (int i = 0; i < 600; ++i) {
        module->animate(scene, 0.1);
        most = std::max(most, apartNow());
    }
    CHECK(most > 90.0);
    // Nudged and let go once more, there are still two: the last pair goes, and the latest
    // start goes again beside the new one.
    module->handleRolled(scene, 0, -1.0, false);
    module->handleClicked(scene, 0);
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() == 7);
    CHECK(drawn.spots[0].y == doctest::Approx(-119.99 * degree));
    CHECK(drawn.spots[0].x == doctest::Approx(150.0 * degree));
    CHECK(drawn.spots[2].x == doctest::Approx(149.99 * degree));

    // The same from a calm start, hanging low: the two stay together, however long.
    module->pressed(scene, "clear");
    scene.params["heldA"] = 0.5, scene.params["heldB"] = 0.9;
    module->handleClicked(scene, 1);
    for (int i = 0; i < 20; ++i) module->animate(scene, 0.1);
    module->handleRolled(scene, 1, 1.0, false);
    module->handleClicked(scene, 1);
    most = 0.0;
    for (int i = 0; i < 300; ++i) {
        module->animate(scene, 0.1);
        most = std::max(most, apartNow());
    }
    CHECK(most < 1.0);

    // Let go again with no turn at all, or after a large one, it goes alone, and the earlier
    // ones swing on: nothing is said of two of different ages.
    module->pressed(scene, "clear");
    module->handleClicked(scene, 1);
    for (int i = 0; i < 10; ++i) module->animate(scene, 0.1);
    module->handleClicked(scene, 1);
    module->traces(scene, drawn);
    REQUIRE(drawn.lines.size() == 7);
    CHECK(drawn.lines[0].points.size() > 20);
    CHECK(said().find("were let go with their arms") == std::string::npos);
    module->handleRolled(scene, 1, 5.0, true);
    module->handleClicked(scene, 1);
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() == 10);
    CHECK(said().find("were let go with their arms") == std::string::npos);
    // Nor does one that was stopped come back: after "Stop them all", a nudged one goes alone.
    module->pressed(scene, "clear");
    module->handleRolled(scene, 1, 1.0, false);
    module->handleClicked(scene, 1);
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() == 4);
    // Hanging straight down is 0.00 degrees, not -0.00.
    scene.params["heldA"] = -1e-6, scene.params["heldB"] = 0.0;
    CHECK(said().find("upper arm 0.00 degrees") != std::string::npos);
    scene.params["heldA"] = 150.0 * degree, scene.params["heldB"] = -120.0 * degree;
    // Several let go together are told of as before. One let go by itself before them, from
    // the same place, is not taken back by a nudge after them: the nudged one goes alone.
    module->handleClicked(scene, 0);
    scene.params["together"] = 3.0;
    CHECK(said().find("the one let go before goes again beside it") == std::string::npos);
    module->handleClicked(scene, 0);
    CHECK(said().find("The last 3 were let go") != std::string::npos);
    scene.params["together"] = 1.0;
    CHECK(said().find("the one let go before goes again beside it") != std::string::npos);
    module->handleRolled(scene, 1, 1.0, false);
    module->handleClicked(scene, 0);
    module->traces(scene, drawn);
    CHECK(drawn.lines.size() == 6 * 3 + 1);  // (one from before, one, three, one)
    CHECK(said().find("were let go with their arms") == std::string::npos);
    // A whole turn of the view away, the same place is still the same place: let go twice
    // there with no turn between, the second goes alone.
    module->pressed(scene, "clear");
    const double tried[5] = {0.3, 0.7, 1.1, 2.9, -2.3};
    for (const double a : tried) {
        scene.params["heldA"] = a, scene.params["heldB"] = 0.7 - a;
        scene.view.x = 0.0;
        module->handleClicked(scene, 0);
        scene.view.x = 2.0 * kPi;
        module->handleClicked(scene, 0);
        CHECK(said().find("were let go with their arms") == std::string::npos);
        scene.view.x = 0.0;
    }
    module->pressed(scene, "clear");
}
