// The Mandelbrot family beyond the plain set: Multibrot, the Burning Ship, Julia sets, Newton's method,
// and the tools that work on a single point.
#include "mandelbrot/Formula.h"

#include "Environment.h"
#include "FieldCheck.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <vector>

using uc::modules::mandelbrot::escapeValue;
using uc::modules::mandelbrot::Formula;
using uc::modules::mandelbrot::kNewtonGroup;
using uc::modules::mandelbrot::newtonValue;
using uc::modules::mandelbrot::orbit;
using uc::modules::mandelbrot::Recipe;

namespace {

Recipe recipe(Formula formula, int power = 2, int iterations = 500) {
    Recipe r;
    r.formula = formula;
    r.power = power;
    r.iterations = iterations;
    return r;
}

Recipe julia(Formula formula, double cx, double cy, int power = 2, int iterations = 500) {
    Recipe r = recipe(formula, power, iterations);
    r.julia = true;
    r.cx = cx;
    r.cy = cy;
    return r;
}

// Which root a Newton value says the point reached, and in how many steps.
int rootOf(float value) {
    return static_cast<int>(std::floor(value / kNewtonGroup));
}
float stepsOf(float value) {
    return value - static_cast<float>(rootOf(value)) * kNewtonGroup;
}

struct Family {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    Family() {
        uc::registerAllModules(registry);
        module = registry.find("mandelbrot");
        REQUIRE(module != nullptr);
    }
    uc::Scene scene(double formula, const uc::View2D& view) const {
        uc::Scene made = module->defaultScene();
        made.params["formula"] = formula;
        made.view = view;
        return made;
    }
    // The card's field must match the processor's wherever the value can be pinned down, and enough
    // of the picture must be like that for the comparison to mean something.
    // `spread` is how far apart the lowest and highest outside values must be: a view that is all one
    // value would agree whatever the shader did.
    // `undecidedShare` is the share of pixels allowed to disagree about inside and outside (see Agreement).
    Agreement check(const uc::Scene& scene, double grain, float allowed, double steadyShare, double spread, int coarseness = 1,
                    double undecidedShare = 0.0) {
        const Agreement a = compareField(*module, context, scene, 160, 90, grain, allowed, coarseness);
        CHECK(a.steady > a.pixels * steadyShare);
        CHECK(a.highest - a.lowest > spread);
        // Where both say "outside", they give the same value. (Windows' software graphics work some
        // sums out a hair differently from any card, a higher power among them: there, one steady
        // pixel in a thousand may be out.)
        CHECK(a.different - a.undecided <= (graphics.gpu.software() ? a.steady / 1000 : 0));
        CHECK(a.undecided <= a.steady * undecidedShare);
        return a;
    }
};

}  // namespace

TEST_CASE("multibrot: the origin stays, far points leave, and the picture has the power's symmetry") {
    for (int power = 3; power <= 8; ++power) {
        CAPTURE(power);
        const Recipe r = recipe(Formula::Multibrot, power);
        CHECK(escapeValue<double>(r, 0.0, 0.0) == -1.0f);
        CHECK(escapeValue<double>(r, 0.3, 0.2) == -1.0f);
        CHECK(escapeValue<double>(r, 1.5, 1.5) >= 0.0f);
        // Turning the plane by one part in (power - 1) of a full turn leaves the set as it was.
        const double turn = 6.283185307179586 / (power - 1);
        const double x = 0.9, y = 0.35;
        const double tx = x * std::cos(turn) - y * std::sin(turn), ty = x * std::sin(turn) + y * std::cos(turn);
        CHECK(escapeValue<double>(r, tx, ty) == doctest::Approx(escapeValue<double>(r, x, y)).epsilon(1e-4));
    }
}

TEST_CASE("multibrot: the count is smooth for every power") {
    for (int power = 3; power <= 8; ++power) {
        CAPTURE(power);
        const Recipe r = recipe(Formula::Multibrot, power);
        float previous = escapeValue<double>(r, 1.2, 0.5);
        float largestStep = 0.0f;
        for (int i = 1; i <= 2000; ++i) {
            const float value = escapeValue<double>(r, 1.2 + i * 0.001, 0.5);
            largestStep = std::max(largestStep, std::fabs(value - previous));
            previous = value;
        }
        CHECK(largestStep < 0.05f);
    }
}

TEST_CASE("burning ship: it is the textbook rule, drawn the right way up") {
    // The textbook rule is z -> (|Re z| + i|Im z|)^2 + c, which draws the ship upside down when y grows
    // upwards. Ours flips the picture top to bottom, so our value at (x, y) is the textbook's at (x, -y).
    const Recipe r = recipe(Formula::BurningShip, 2, 300);
    int inside = 0, outside = 0;
    for (double x = -2.2; x <= 1.3; x += 0.07) {
        for (double y = -0.9; y <= 2.0; y += 0.07) {
            std::complex<double> z = 0.0;
            const std::complex<double> c(x, -y);
            int n = 0;
            for (; n < 300; ++n) {
                z = std::complex<double>(std::fabs(z.real()), std::fabs(z.imag()));
                z = z * z + c;
                if (std::norm(z) > 65536.0) break;
            }
            const float ours = escapeValue<double>(r, x, y);
            CAPTURE(x);
            CAPTURE(y);
            if (n >= 300) {
                CHECK(ours == -1.0f);
                ++inside;
            } else {
                CHECK(ours >= 0.0f);
                CHECK(ours <= n);  // the smoothed count runs one to two behind the whole one
                CHECK(ours >= std::max(n - 2.5, 0.0));
                ++outside;
            }
        }
    }
    CHECK(inside > 100);
    CHECK(outside > 500);
    // Not a mirror image top to bottom: the ship's masts are above the waterline and nothing matches below.
    CHECK(escapeValue<double>(r, -1.755, 0.03) != escapeValue<double>(r, -1.755, -0.03));
}

TEST_CASE("julia sets: with c = 0 it is the unit disc, and every set is the same turned half way round") {
    const Recipe disc = julia(Formula::Mandelbrot, 0.0, 0.0);
    CHECK(escapeValue<double>(disc, 0.5, 0.5) == -1.0f);
    CHECK(escapeValue<double>(disc, 0.0, 0.99) == -1.0f);
    CHECK(escapeValue<double>(disc, 0.0, 1.01) >= 0.0f);
    CHECK(escapeValue<double>(disc, 0.8, 0.8) >= 0.0f);

    const Recipe seahorse = julia(Formula::Mandelbrot, -0.7453, 0.1127);
    for (double x = -1.5; x <= 1.5; x += 0.173) {
        for (double y = -1.0; y <= 1.0; y += 0.131) {
            CAPTURE(x);
            CAPTURE(y);
            CHECK(escapeValue<double>(seahorse, x, y) == escapeValue<double>(seahorse, -x, -y));
        }
    }
}

TEST_CASE("julia sets: a point's Julia set, started at that point, is the map's own path one step on") {
    // The map follows 0 -> c -> c*c + c ...; the Julia set of c, started at c, follows c -> c*c + c ...
    // So where the map says "escaped in n steps", the Julia set says n - 1, for every formula.
    const double points[][2] = {{0.4, 0.3}, {-0.8, 0.4}, {0.1, 0.9}, {-1.6, 0.2}, {0.5, -0.6}};
    const struct {
        Formula formula;
        int power;
    } kinds[] = {{Formula::Mandelbrot, 2}, {Formula::Multibrot, 3}, {Formula::Multibrot, 6}, {Formula::BurningShip, 2}};
    for (const auto& kind : kinds) {
        for (const auto& c : points) {
            CAPTURE(static_cast<int>(kind.formula));
            CAPTURE(kind.power);
            CAPTURE(c[0]);
            CAPTURE(c[1]);
            const float map = escapeValue<double>(recipe(kind.formula, kind.power), c[0], c[1]);
            const float set = escapeValue<double>(julia(kind.formula, c[0], c[1], kind.power), c[0], c[1]);
            if (map < 0.0f) {
                CHECK(set == -1.0f);
            } else {
                REQUIRE(map >= 1.0f);
                CHECK(set == doctest::Approx(map - 1.0f).epsilon(1e-5));
            }
        }
    }
}

TEST_CASE("newton: a point beside a root reaches that root at once, and far points take longer") {
    for (int power = 3; power <= 8; ++power) {
        for (int root = 0; root < power; ++root) {
            CAPTURE(power);
            CAPTURE(root);
            const double angle = 6.283185307179586 * root / power;
            const float beside = newtonValue<double>(power, 200, 1.001 * std::cos(angle), 1.001 * std::sin(angle));
            REQUIRE(beside >= 0.0f);
            CHECK(rootOf(beside) == root);
            CHECK(stepsOf(beside) < 1.0f);
            const float distant = newtonValue<double>(power, 200, 30.0 * std::cos(angle), 30.0 * std::sin(angle));
            REQUIRE(distant >= 0.0f);
            CHECK(rootOf(distant) == root);  // straight out from a root, it comes straight back in
            CHECK(stepsOf(distant) > stepsOf(beside) + 5.0f);
        }
    }
}

TEST_CASE("newton: where it cannot settle it says so") {
    CHECK(newtonValue<double>(3, 200, 0.0, 0.0) == -1.0f);  // no step can be taken from the middle
    CHECK(newtonValue<double>(3, 2, 30.0, 0.0) == -1.0f);   // not enough steps to get in from far out
    CHECK(newtonValue<double>(3, 200, 30.0, 0.0) >= 0.0f);
}

TEST_CASE("newton: the step count is smooth within a root's own ground, and never reaches the next root's numbers") {
    float previous = newtonValue<double>(3, 500, 1.2, 0.0);
    float largestStep = 0.0f, highest = 0.0f;
    for (int i = 1; i <= 4000; ++i) {
        const float value = newtonValue<double>(3, 500, 1.2 + i * 0.005, 0.0);
        REQUIRE(rootOf(value) == 0);
        largestStep = std::max(largestStep, std::fabs(value - previous));
        highest = std::max(highest, value);
        previous = value;
    }
    CHECK(largestStep < 0.05f);
    CHECK(highest > 5.0f);  // it did cross several whole steps
    CHECK(highest < kNewtonGroup);
}

TEST_CASE("orbit: the path is the formula applied over and over") {
    // c = -1 on the map: 0, -1, 0, -1 ... a loop of two.
    const auto loop = orbit(Formula::Mandelbrot, 2, 0.0, 0.0, -1.0, 0.0, 6);
    REQUIRE(loop.size() == 7);
    for (size_t i = 0; i < loop.size(); ++i) {
        CHECK(loop[i].first == (i % 2 == 0 ? 0.0 : -1.0));
        CHECK(loop[i].second == 0.0);
    }
    // c = 1 runs away: 0, 1, 2, 5, 26, 677 ... and the path stops once it is plainly gone.
    const auto away = orbit(Formula::Mandelbrot, 2, 0.0, 0.0, 1.0, 0.0, 400);
    REQUIRE(away.size() >= 6);
    CHECK(away[3].first == 5.0);
    CHECK(away[5].first == 677.0);
    CHECK(away.size() < 12);
    CHECK(std::isfinite(away.back().first));
    // Newton's method from 2 walks in to the root at 1 and stops there.
    const auto home = orbit(Formula::Newton, 3, 2.0, 0.0, 0.0, 0.0, 400);
    REQUIRE(home.size() >= 3);
    CHECK(home.size() < 20);
    CHECK(home.back().first == doctest::Approx(1.0));
    CHECK(home.back().second == doctest::Approx(0.0));
    // From a point where no step can be taken, the path is just that point.
    CHECK(orbit(Formula::Newton, 3, 0.0, 0.0, 0.0, 0.0, 400).size() == 1);
}

TEST_CASE("family: the graphics card and the processor work out the same field for every formula") {
    Family f;

    SUBCASE("multibrot, power 3") {
        uc::Scene scene = f.scene(1.0, {0.0, 0.0, 2.8});
        const Agreement a = f.check(scene, kSingleGrain, 0.02f, 0.9, 10.0);
        CHECK(a.inside > 1000);
    }
    SUBCASE("multibrot, power 7, off-centre") {
        uc::Scene scene = f.scene(1.0, {0.4, 0.7, 1.2});
        scene.params["power"] = 7.0;
        const Agreement a = f.check(scene, kSingleGrain, 0.02f, 0.8, 5.0);
        CHECK(a.inside > 500);
    }
    SUBCASE("multibrot in double precision, among the filaments beside its edge") {
        uc::Scene scene = f.scene(1.0, {0.4115895663277228, 0.5949194552215755, 3e-6});
        f.check(scene, kDoubleGrain, 0.01f, 0.1, 20.0);
    }
    // The Burning Ship has stretches (around its "antenna") where points wander for hundreds of steps and
    // then may or may not leave: a pixel or two in a thousand may be called differently there.
    SUBCASE("burning ship: the whole of it") {
        const Agreement a = f.check(f.scene(2.0, {-0.45, 0.55, 3.3}), kSingleGrain, 0.02f, 0.9, 10.0, 1, 0.002);
        CHECK(a.inside > 500);
    }
    SUBCASE("burning ship: the ship itself, and its rough field while moving") {
        f.check(f.scene(2.0, {-1.755, 0.045, 0.11}), kSingleGrain, 0.02f, 0.5, 5.0, 1, 0.002);
        f.check(f.scene(2.0, {-1.755, 0.045, 0.11}), kSingleGrain, 0.02f, 0.5, 5.0, 4, 0.002);
    }
    SUBCASE("burning ship in double precision, among the rigging beside the hull") {
        f.check(f.scene(2.0, {-1.7745404850889261, 0.017051688315028478, 3e-6}), kDoubleGrain, 0.01f, 0.1, 20.0, 1, 0.002);
    }
    SUBCASE("a julia set, whole and deep") {
        uc::Scene scene = f.scene(0.0, {0.0, 0.0, 3.2});
        scene.params["julia"] = 1.0;
        scene.params["cx"] = -0.7453;
        scene.params["cy"] = 0.1127;
        f.check(scene, kSingleGrain, 0.02f, 0.8, 10.0);
        // Deep in at a point that is always on a Julia set's edge (where z*z + c = z). At this depth a
        // constant held in single precision would put the whole picture a pixel or more out of place,
        // so this also checks that the card is given every digit of c.
        scene.view = {1.4992397889602271 + 2e-6, -0.05639287048270543, 3e-6};
        f.check(scene, kDoubleGrain, 0.01f, 0.1, 20.0);
    }
    SUBCASE("the julia set of a burning ship point, and of a multibrot point") {
        uc::Scene ship = f.scene(2.0, {0.0, 0.0, 3.2});
        ship.params["julia"] = 1.0;
        ship.params["cx"] = -1.2;
        ship.params["cy"] = 0.3;
        f.check(ship, kSingleGrain, 0.02f, 0.7, 5.0);
        uc::Scene cube = f.scene(1.0, {0.0, 0.0, 3.2});
        cube.params["julia"] = 1.0;
        cube.params["power"] = 4.0;
        cube.params["cx"] = 0.6;
        cube.params["cy"] = 0.55;
        f.check(cube, kSingleGrain, 0.02f, 0.7, 5.0);
    }
    SUBCASE("newton: three roots and seven") {
        const Agreement three = f.check(f.scene(3.0, {0.0, 0.0, 3.0}), kSingleGrain, 0.02f, 0.85, 5.0);
        CHECK(three.highest > 2.0 * kNewtonGroup);  // all three roots' numbers appear
        CHECK(three.lowest < kNewtonGroup);
        uc::Scene seven = f.scene(3.0, {0.2, -0.3, 2.0});
        seven.params["roots"] = 7.0;
        const Agreement a = f.check(seven, kSingleGrain, 0.02f, 0.7, 5.0);
        CHECK(a.highest > 6.0 * kNewtonGroup);
    }
    SUBCASE("newton: eight roots, close on the middle, where the first step throws points furthest") {
        uc::Scene eight = f.scene(3.0, {0.0, 0.0, 0.5});
        eight.params["roots"] = 8.0;
        const Agreement a = f.check(eight, kSingleGrain, 0.02f, 0.4, 5.0);
        CHECK(a.steady - a.inside > 2000);  // most of it does settle, and is not just painted black
    }
    SUBCASE("newton: the rough field, and double precision") {
        f.check(f.scene(3.0, {0.0, 0.0, 3.0}), kSingleGrain, 0.02f, 0.85, 5.0, 4);
        // Deep in at a point the method sends to the middle, where all three roots' grounds meet.
        f.check(f.scene(3.0, {-0.7937005259840998, 0.0, 3e-6}), kDoubleGrain, 0.01f, 0.1, 20.0);
    }
}

TEST_CASE("family: settings from a file are brought to something that can be drawn") {
    Family f;
    uc::Scene scene = f.module->defaultScene();
    scene.params.clear();
    scene.params["formula"] = 99.0;
    scene.params["power"] = -4.0;
    scene.params["cx"] = std::nan("");
    scene.params["julia"] = 1.0;
    f.module->tidy(scene);
    CHECK(scene.param("formula", -1.0) == 3.0);  // the last formula there is
    CHECK(scene.param("power", -1.0) == 3.0);    // the lowest power
    CHECK(scene.param("cx", -1.0) == 0.0);
    CHECK(scene.param("julia", -1.0) == 0.0);       // Newton's method has no Julia sets
    CHECK(scene.param("iterations", -1.0) == 0.0);  // what was missing is filled in
    CHECK(scene.param("roots", -1.0) == 3.0);

    // Untidied, it still draws: the module never trusts the numbers it is given.
    uc::Scene wild = f.module->defaultScene();
    wild.params["formula"] = -7.0;
    wild.params["julia"] = 1.0;
    wild.params["cx"] = 1e300;
    wild.params["cy"] = std::nan("");
    double value = 0.0;
    CHECK(f.module->evaluate(wild, 0.1, 0.1, value));
    CHECK(std::isfinite(value));

    // Newton's method never needs, and never gets, more than its limit.
    uc::Scene newton = f.scene(3.0, {0.0, 0.0, 3.0});
    newton.params["iterations"] = 500000.0;
    CHECK(f.module->effective(newton, "iterations") == 1000.0);
    newton.params["iterations"] = 0.0;
    CHECK(f.module->effective(newton, "iterations") == 128.0);
}

TEST_CASE("family: each formula opens on its own view") {
    Family f;
    const uc::Scene mandelbrot = f.module->defaultScene();
    CHECK(f.module->openingView(mandelbrot) == mandelbrot.view);
    uc::View2D seen[5];
    int count = 0;
    for (double formula = 0.0; formula <= 3.0; formula += 1.0) {
        uc::Scene scene = mandelbrot;
        scene.params["formula"] = formula;
        seen[count++] = f.module->openingView(scene);
    }
    uc::Scene set = mandelbrot;
    set.params["julia"] = 1.0;
    seen[count++] = f.module->openingView(set);
    for (int a = 0; a < count; ++a) {
        CHECK(seen[a].height > 2.0);
        CHECK(seen[a].height < 4.0);
        for (int b = a + 1; b < count; ++b) CHECK(seen[a] != seen[b]);
    }
}

TEST_CASE("family: the map and its Julia set swap, and swap back to where the map was") {
    Family f;
    uc::Scene map = f.module->defaultScene();
    map.view = {-0.74, 0.11, 0.05};
    map.colour.palette = "Ember";
    const uc::Probe probe{-0.7453, 0.1127, false};

    CHECK(f.module->probeTools(map).companion == "Julia set of the point");
    CHECK_FALSE(f.module->probeTools(map).overlay.empty());

    uc::Companion set;
    REQUIRE(f.module->companion(map, probe, set));
    CHECK(set.scene.module == "mandelbrot");
    CHECK(set.scene.param("julia", 0.0) == 1.0);
    CHECK(set.scene.param("cx", 0.0) == -0.7453);
    CHECK(set.scene.param("cy", 0.0) == 0.1127);
    CHECK(set.scene.view == f.module->openingView(set.scene));
    CHECK(set.scene.colour == map.colour);  // the same colours in both pictures
    CHECK_FALSE(set.hasProbe);
    CHECK_FALSE(set.title.empty());
    // It really is that point's Julia set: the unit disc it is not.
    double value = 0.0;
    REQUIRE(f.module->evaluate(set.scene, 0.0, 0.9, value));
    CHECK(value >= 0.0);

    // The Julia set's own companion is the map again, where it was, with the point held.
    CHECK(f.module->probeTools(set.scene).companion == "The map it comes from");
    uc::Companion back;
    REQUIRE(f.module->companion(set.scene, uc::Probe{0.3, 0.3, false}, back));
    CHECK(back.scene.param("julia", 1.0) == 0.0);
    CHECK(back.scene.view == map.view);
    REQUIRE(back.hasProbe);
    CHECK(back.probe.held);
    CHECK(back.probe.x == -0.7453);
    CHECK(back.probe.y == 0.1127);

    // A Julia set that never came from a map (one typed into a file) goes back to the map's opening view.
    uc::Scene typed = f.module->defaultScene();
    typed.params["julia"] = 1.0;
    typed.params["cx"] = 0.3;
    REQUIRE(f.module->companion(typed, uc::Probe{}, back));
    CHECK(back.scene.view == f.module->defaultScene().view);

    // A point far outside is brought to the edge of where Julia sets are worth having.
    REQUIRE(f.module->companion(map, uc::Probe{50.0, -50.0, false}, set));
    CHECK(set.scene.param("cx", 0.0) == 2.0);
    CHECK(set.scene.param("cy", 0.0) == -2.0);

    // Newton's method has no map and Julia sets, only the path.
    const uc::Scene newton = f.scene(3.0, {0.0, 0.0, 3.0});
    CHECK(f.module->probeTools(newton).companion.empty());
    CHECK_FALSE(f.module->probeTools(newton).overlay.empty());
    CHECK_FALSE(f.module->companion(newton, probe, set));
}

TEST_CASE("family: the path of a point starts where it should and marks the point") {
    Family f;
    const uc::Scene map = f.module->defaultScene();
    uc::Overlay over;
    f.module->overlay(map, uc::Probe{-1.0, 0.0, false}, over);
    REQUIRE(over.path.size() > 4);
    CHECK(over.path[0].x == 0.0);   // on the map a path starts from 0...
    CHECK(over.path[1].x == -1.0);  // ...and its first step lands on the point itself
    CHECK(over.path[2].x == 0.0);
    REQUIRE(over.marks.size() == 1);
    CHECK(over.marks[0].x == -1.0);
    CHECK(over.path.size() <= 401);  // never longer than is worth drawing

    uc::Scene set = map;
    set.params["julia"] = 1.0;
    set.params["cx"] = -1.0;
    f.module->overlay(set, uc::Probe{0.5, 0.25, true}, over);
    REQUIRE(over.path.size() > 2);
    CHECK(over.path[0].x == 0.5);  // in a Julia set it starts from the point
    CHECK(over.path[0].y == 0.25);
    CHECK(over.path[1].x == doctest::Approx(0.5 * 0.5 - 0.25 * 0.25 - 1.0));

    f.module->overlay(map, uc::Probe{std::nan(""), 0.0, false}, over);
    CHECK(over.path.empty());
    CHECK(over.marks.empty());
}

TEST_CASE("family: the main picture and the small one do not make each other start again") {
    Family f;
    // Two heavy pictures, each needing many calls to finish: the inside of a bulb, and the Julia set of
    // a point in it, where every point runs to the iteration limit.
    uc::Scene map = f.module->defaultScene();
    map.view = {-0.125, 0.75, 0.1};
    map.params["iterations"] = 20000;
    uc::Companion set;
    REQUIRE(f.module->companion(map, uc::Probe{-0.125, 0.75, false}, set));
    set.scene.view.height = 0.5;

    uc::Texture big = f.graphics.gpu.createTexture(320, 180, DXGI_FORMAT_R8G8B8A8_UNORM);
    uc::Texture little = f.graphics.gpu.createTexture(160, 120, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(static_cast<bool>(big));
    REQUIRE(static_cast<bool>(little));
    uc::Frame main;
    main.target = big.target.Get();
    main.width = 320;
    main.height = 180;
    main.budgetSeconds = 0.0;  // one piece a call
    uc::Frame corner;
    corner.target = little.target.Get();
    corner.width = 160;
    corner.height = 120;
    corner.surface = 1;
    corner.budgetSeconds = 0.0;

    // Turn and turn about, as the window draws them. If they shared their working space each call would
    // start the other's picture again and neither would ever finish. (A fast card takes a few dozen
    // calls. Graphics too slow for one pixel of this leave it to the processor, which works on
    // between the calls: so it is a minute that is allowed, not a number of calls.)
    int mainCalls = 0, cornerCalls = 0;
    uc::Drawn mainDrawn = uc::Drawn::Unfinished, cornerDrawn = uc::Drawn::Unfinished;
    const auto began = std::chrono::steady_clock::now();
    while ((mainDrawn == uc::Drawn::Unfinished || cornerDrawn == uc::Drawn::Unfinished) &&
           std::chrono::steady_clock::now() - began < std::chrono::seconds(60)) {
        if (mainDrawn == uc::Drawn::Unfinished) {
            mainDrawn = f.module->render(f.context, map, main);
            ++mainCalls;
        }
        if (cornerDrawn == uc::Drawn::Unfinished) {
            cornerDrawn = f.module->render(f.context, set.scene, corner);
            ++cornerCalls;
        }
    }
    MESSAGE("the main picture took " << mainCalls << " calls, the small one " << cornerCalls);
    REQUIRE(mainDrawn == uc::Drawn::Finished);
    REQUIRE(cornerDrawn == uc::Drawn::Finished);
    // Both really were drawn a piece at a time, or this proved nothing.
    CHECK(mainCalls >= 4);
    CHECK(cornerCalls >= 2);

    // Each is still finished after the other was drawn, with no time to draw anything again, and is
    // the same picture.
    std::vector<uint8_t> first, again, cornerPixels;
    REQUIRE(f.graphics.gpu.read(big, first));
    REQUIRE(f.graphics.gpu.read(little, cornerPixels));
    CHECK(f.module->render(f.context, map, main) == uc::Drawn::Finished);
    REQUIRE(f.graphics.gpu.read(big, again));
    CHECK(first == again);
    CHECK(f.module->render(f.context, set.scene, corner) == uc::Drawn::Finished);
    REQUIRE(f.graphics.gpu.read(little, again));
    CHECK(cornerPixels == again);
    CHECK(first != cornerPixels);
    CHECK(f.graphics.shaders.lastError().empty());

    // Moving the map does not start the small picture again either: its scene then differs only in
    // where it remembers the map to be.
    uc::Scene moved = map;
    moved.view.x += 0.01;
    uc::Companion after;
    REQUIRE(f.module->companion(moved, uc::Probe{-0.125, 0.75, false}, after));
    after.scene.view.height = 0.5;
    CHECK(after.scene != set.scene);
    CHECK(f.module->samePicture(after.scene, set.scene));
    CHECK(f.module->render(f.context, after.scene, corner) == uc::Drawn::Finished);
}

TEST_CASE("family: which scenes are the same picture") {
    Family f;
    const uc::Scene map = f.module->defaultScene();
    SUBCASE("the view and the iteration limit do not make it another picture") {
        uc::Scene other = map;
        other.view = {0.3, 0.1, 0.01};
        other.params["iterations"] = 5000;
        CHECK(f.module->samePicture(map, other));
    }
    SUBCASE("another formula does, and so does another power of the same one") {
        uc::Scene ship = map;
        ship.params["formula"] = 2;
        CHECK_FALSE(f.module->samePicture(map, ship));
        uc::Scene cubic = map, quartic = map;
        cubic.params["formula"] = quartic.params["formula"] = 1;
        cubic.params["power"] = 3;
        quartic.params["power"] = 4;
        CHECK_FALSE(f.module->samePicture(cubic, quartic));
    }
    SUBCASE("settings that are only waiting their turn do not") {
        // After a visit to a Julia set the map still carries that set's point and where the map was;
        // a power or a number of roots is carried by every scene. None of them shapes the map.
        uc::Scene visited = map;
        visited.params["cx"] = -0.74;
        visited.params["cy"] = 0.11;
        visited.params["mapX"] = -0.7;
        visited.params["mapHeight"] = 0.3;
        visited.params["power"] = 6;
        visited.params["roots"] = 7;
        CHECK(f.module->samePicture(map, visited));
        // The round trip the app makes: map, its Julia set, and back.
        uc::Companion set, back;
        REQUIRE(f.module->companion(map, uc::Probe{-0.74, 0.11, true}, set));
        REQUIRE(f.module->companion(set.scene, uc::Probe{0.0, 0.0, false}, back));
        CHECK(back.scene.param("cx", 0.0) == -0.74);
        CHECK(f.module->samePicture(map, back.scene));
    }
    SUBCASE("a Julia set is not its map, nor another point's Julia set") {
        uc::Companion one, two, moved;
        REQUIRE(f.module->companion(map, uc::Probe{-0.74, 0.11, true}, one));
        REQUIRE(f.module->companion(map, uc::Probe{-0.74, 0.12, true}, two));
        CHECK_FALSE(f.module->samePicture(map, one.scene));
        CHECK_FALSE(f.module->samePicture(one.scene, two.scene));
        // ...but it is the same Julia set wherever the map behind it was left.
        uc::Scene elsewhere = map;
        elsewhere.view = {-1.0, 0.2, 0.5};
        REQUIRE(f.module->companion(elsewhere, uc::Probe{-0.74, 0.11, true}, moved));
        CHECK(f.module->samePicture(one.scene, moved.scene));
    }
}

TEST_CASE("family: Newton's limits") {
    Family f;
    uc::Scene newton = f.module->defaultScene();
    newton.params["formula"] = 3;
    newton.params["roots"] = 8;
    SUBCASE("its iteration setting is brought down to what it uses") {
        newton.params["iterations"] = 50000;
        f.module->tidy(newton);
        CHECK(newton.param("iterations", 0.0) == 1000.0);
        CHECK(f.module->effective(newton, "iterations") == 1000.0);
        // The other formulas keep theirs.
        uc::Scene map = f.module->defaultScene();
        map.params["iterations"] = 50000;
        f.module->tidy(map);
        CHECK(map.param("iterations", 0.0) == 50000.0);
    }
    SUBCASE("a point thrown far off is followed all the way back") {
        // With eight roots a point near the middle is flung millions of units away, then walks back in
        // over a hundred steps. Its path must show that, since the picture colours it by where it ends.
        f.module->tidy(newton);
        uc::Overlay over;
        f.module->overlay(newton, uc::Probe{0.1, 0.0, false}, over);
        REQUIRE(over.path.size() > 50);
        double furthest = 0.0;
        for (const uc::Point2D& p : over.path) furthest = std::max(furthest, std::hypot(p.x, p.y));
        CHECK(furthest > 1e6);
        const uc::Point2D end = over.path.back();
        CHECK(std::hypot(end.x, end.y) == doctest::Approx(1.0).epsilon(1e-6));  // on a root: all eight are 1 from the middle
        // The middle itself has nowhere to go; that is no reason to fail.
        f.module->overlay(newton, uc::Probe{0.0, 0.0, false}, over);
        CHECK(over.path.size() == 1);
    }
}

TEST_CASE("family: Newton's roots are painted in different parts of the palette") {
    Family f;
    uc::Scene scene = f.scene(3.0, {0.0, 0.0, 3.0});
    scene.colour.palette = "Spectrum";
    uc::Texture target = f.graphics.gpu.createTexture(160, 90, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(static_cast<bool>(target));
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = 160;
    frame.height = 90;
    uc::Drawn drawn = uc::Drawn::Unfinished;
    for (int calls = 0; drawn == uc::Drawn::Unfinished && calls < 1000; ++calls) drawn = f.module->render(f.context, scene, frame);
    REQUIRE(drawn == uc::Drawn::Finished);
    std::vector<uint8_t> rgba;
    REQUIRE(f.graphics.gpu.read(target, rgba));
    // One pixel well inside each root's ground: beside (1, 0), (-0.5, 0.866) and (-0.5, -0.866).
    auto at = [&](double x, double y) {
        const uc::Point2D p = uc::pixelFromPlane(scene.view, 160, 90, x, y);
        return &rgba[(static_cast<size_t>(p.y) * 160 + static_cast<size_t>(p.x)) * 4];
    };
    auto apart = [](const uint8_t* a, const uint8_t* b) { return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]); };
    const uint8_t *one = at(1.3, 0.0), *two = at(-0.7, 1.1), *three = at(-0.7, -1.1);
    CHECK(apart(one, two) > 100);
    CHECK(apart(two, three) > 100);
    CHECK(apart(one, three) > 100);
}

TEST_CASE("family: on slow graphics a picture is sent in smaller lots, and one too heavy for them is the processor's") {
    // Windows stops a graphics driver that one lot of drawing keeps busy for two seconds, so a
    // picture is cut and sent by how fast the graphics are, and where one pixel alone would
    // take too long it is worked out on the processor. Made out to be a hundred times slower,
    // these graphics do both; either way it is the picture they draw as they are.
    const int width = 160, height = 90;
    struct Drew {
        std::vector<uint8_t> pixels;
        bool onProcessor = false;
        bool software = false;
    };
    const auto draw = [&](const wchar_t* pretend, double iterations) {
        Drew drew;
        Environment as(L"UC_PRETEND", pretend);
        Family f;
        uc::Scene scene = f.scene(0, {-0.7453, 0.1127, 1e-3});  // (close enough in for double precision)
        scene.params["iterations"] = iterations;
        uc::Texture target = f.graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
        REQUIRE(static_cast<bool>(target));
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        const auto began = std::chrono::steady_clock::now();
        while (drawn == uc::Drawn::Unfinished && std::chrono::steady_clock::now() - began < std::chrono::seconds(120))
            drawn = f.module->render(f.context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        REQUIRE(f.graphics.gpu.read(target, drew.pixels));
        drew.onProcessor = f.module->onProcessor(0);
        drew.software = f.graphics.gpu.software();
        return drew;
    };
    // How many pixels are another colour (by more than a shade or two in any part).
    const auto apart = [](const Drew& a, const Drew& b) {
        REQUIRE(a.pixels.size() == b.pixels.size());
        size_t count = 0;
        for (size_t i = 0; i + 3 < a.pixels.size(); i += 4) {
            int most = 0;
            for (size_t part = 0; part < 3; ++part) most = std::max(most, std::abs(int(a.pixels[i + part]) - int(b.pixels[i + part])));
            count += most > 2;
        }
        return count;
    };
    SUBCASE("light enough for a pixel: the card draws it, in smaller pieces, and it is the same to the last bit") {
        const Drew plain = draw(nullptr, 500.0), slow = draw(L"slow-graphics", 500.0);
        CHECK_FALSE(plain.onProcessor);
        CHECK_FALSE(slow.onProcessor);
        CHECK(plain.pixels == slow.pixels);
    }
    SUBCASE("too heavy for a pixel: the processor works it out, and says so") {
        const Drew plain = draw(nullptr, 200000.0), slow = draw(L"slow-graphics", 200000.0);
        CHECK_FALSE(plain.onProcessor);
        // (Windows' software graphics are never spared: nothing watches how long they take.)
        CHECK(slow.onProcessor == !slow.software);
        const size_t differing = apart(plain, slow);
        MESSAGE(differing << " of " << width * height << " pixels another colour");
        CHECK(differing <= static_cast<size_t>(width * height / 100));
    }
}
