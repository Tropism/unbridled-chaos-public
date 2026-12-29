// Newton's method with roots put anywhere (Roots.h): the step against the textbook's, what is
// known about where guesses go, and the picture the graphics card draws against the same sums on
// the processor.
#include "FieldCheck.h"
#include "roots/Roots.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <random>
#include <string>
#include <vector>

using namespace uc::modules::roots;

namespace {

using Complex = std::complex<double>;

// p and p' for the equation, multiplied out the long way.
void polynomial(const Equation& e, Complex z, Complex& p, Complex& slope) {
    p = 1.0;
    slope = 0.0;
    for (int k = 0; k < e.count; ++k)
        for (int n = 0; n < e.roots[k].times; ++n) {
            const Complex factor = z - Complex(e.roots[k].x, e.roots[k].y);
            slope = slope * factor + p;  // (the product rule)
            p *= factor;
        }
}

// One go, and whether it could be taken.
bool go(const Equation& e, double& x, double& y) {
    return stepFrom(e, look(e, x, y), x, y);
}

Equation of(std::vector<Root> roots, double stride = 1.0) {
    Equation e;
    e.count = static_cast<int>(roots.size());
    for (int k = 0; k < e.count; ++k) e.roots[k] = roots[static_cast<size_t>(k)];
    e.stride = stride;
    return e;
}

uc::Module* rootsModule(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("roots");
    REQUIRE(module != nullptr);
    return module;
}

void put(uc::Scene& scene, const Equation& e) {
    scene.params["count"] = e.count;
    for (int k = 0; k < e.count; ++k) {
        const std::string id = std::string("r") + static_cast<char>('0' + k);
        scene.params[id + "x"] = e.roots[k].x;
        scene.params[id + "y"] = e.roots[k].y;
        scene.params[id + "twice"] = e.roots[k].times > 1 ? 1.0 : 0.0;
    }
    scene.params["stride"] = e.stride;
}

}  // namespace

TEST_CASE("roots: a go of the method, worked out by hand") {
    // z squared = 1, whose roots are 1 and -1: the rule is z - (z^2 - 1) / 2z.
    const Equation e = of({{1.0, 0.0, 1}, {-1.0, 0.0, 1}});
    double x = 2.0, y = 0.0;
    REQUIRE(go(e, x, y));  // 2 - 3/4
    CHECK(x == doctest::Approx(1.25));
    CHECK(y == doctest::Approx(0.0));
    x = 0.0;
    y = 1.0;
    REQUIRE(go(e, x, y));  // i - (-2) / 2i = i + 1/i = 0
    CHECK(x == doctest::Approx(0.0).scale(1.0));
    CHECK(y == doctest::Approx(0.0).scale(1.0));
    CHECK_FALSE(go(e, x, y));  // and from 0 the slope is level: no step can be taken
    // Half the stride is half the step.
    const Equation half = of({{1.0, 0.0, 1}, {-1.0, 0.0, 1}}, 0.5);
    x = 2.0;
    y = 0.0;
    REQUIRE(go(half, x, y));
    CHECK(x == doctest::Approx(2.0 - 0.375));
    // What a guess sees: the nearest root, and how near.
    const Looked<double> seen = look(e, -0.75, 0.5);
    CHECK(seen.nearest == 1);
    CHECK(seen.distance2 == doctest::Approx(0.25 * 0.25 + 0.5 * 0.5));
}

TEST_CASE("roots: the step is the textbook's z - p/p', wherever the roots are and however often each counts") {
    std::mt19937_64 dice(5);
    std::uniform_real_distribution<double> place(-3.0, 3.0), stride(0.2, 2.0);
    for (int trial = 0; trial < 300; ++trial) {
        Equation e;
        e.count = 2 + trial % 7;
        for (int k = 0; k < e.count; ++k) e.roots[k] = {place(dice), place(dice), 1 + static_cast<int>(dice() % 2)};
        e.stride = stride(dice);
        const Complex z(place(dice), place(dice));
        Complex p, slope;
        polynomial(e, z, p, slope);
        const Complex expected = z - e.stride * p / slope;
        double x = z.real(), y = z.imag();
        REQUIRE(go(e, x, y));
        CHECK(x == doctest::Approx(expected.real()).epsilon(1e-9).scale(1.0));
        CHECK(y == doctest::Approx(expected.imag()).epsilon(1e-9).scale(1.0));
    }
    // In a ring the roots are the answers of z^n = 1, and the step is that equation's.
    for (int n = kFewestRoots; n <= kMostRoots; ++n) {
        const Equation e = ring(n);
        REQUIRE(e.count == n);
        for (int trial = 0; trial < 20; ++trial) {
            const Complex z(place(dice), place(dice));
            const Complex expected = z - (std::pow(z, n) - 1.0) / (static_cast<double>(n) * std::pow(z, n - 1));
            double x = z.real(), y = z.imag();
            REQUIRE(go(e, x, y));
            CHECK(x == doctest::Approx(expected.real()).epsilon(1e-9).scale(1.0));
            CHECK(y == doctest::Approx(expected.imag()).epsilon(1e-9).scale(1.0));
        }
    }
}

TEST_CASE("roots: the field says which root, and in how many goes") {
    const Equation three = ring(3);
    for (int k = 0; k < 3; ++k) {
        CAPTURE(k);
        // On a root, and beside it: that root, at once or nearly.
        CHECK(fieldValue<double>(three, 100, three.roots[k].x, three.roots[k].y) == k * kGroup);
        const float beside = fieldValue<double>(three, 100, three.roots[k].x * 1.02, three.roots[k].y * 1.02);
        CHECK(rootOf(beside) == k);
        CHECK(goesOf(beside) < 3.0f);
        // Far out along the same spoke: the same root, after more goes. (Far away the rule is
        // nearly "come a third of the way in", which keeps to the spoke.)
        const float distant = fieldValue<double>(three, 100, three.roots[k].x * 40.0, three.roots[k].y * 40.0);
        CHECK(rootOf(distant) == k);
        CHECK(goesOf(distant) > goesOf(beside) + 5.0f);
    }
    // Too few goes to get in from far out, and a start from which no step can be taken: -1.
    CHECK(fieldValue<double>(three, 2, 40.0, 0.0) == -1.0f);
    CHECK(fieldValue<double>(of({{1.0, 0.0, 1}, {-1.0, 0.0, 1}}), 100, 0.0, 0.0) == -1.0f);
    CHECK(rootOf(-1.0f) == -1);
    // The goes are smooth: along a line in to a root they fall steadily, with no steps in them.
    float last = fieldValue<double>(three, 200, 3.0, 0.0);
    for (double x = 2.999; x > 1.0005; x -= 0.001) {
        const float here = fieldValue<double>(three, 200, x, 0.0);
        REQUIRE(rootOf(here) == 0);
        CHECK(goesOf(here) <= goesOf(last) + 1e-4f);
        CHECK(goesOf(last) - goesOf(here) < 0.2f);
        last = here;
    }
    CHECK(goesOf(last) < 0.05f);
}

TEST_CASE("roots: with two roots, every guess goes to the nearer") {
    // (What Cayley found in 1879: the border is the straight line half way between them.)
    std::mt19937_64 dice(8);
    std::uniform_real_distribution<double> place(-3.0, 3.0);
    for (int trial = 0; trial < 40; ++trial) {
        const Equation e = of({{place(dice), place(dice), 1}, {place(dice), place(dice), 1}});
        const double apart = std::hypot(e.roots[0].x - e.roots[1].x, e.roots[0].y - e.roots[1].y);
        if (apart < 0.2) continue;
        for (int n = 0; n < 200; ++n) {
            const double x = place(dice), y = place(dice);
            const double toFirst = std::hypot(x - e.roots[0].x, y - e.roots[0].y),
                         toSecond = std::hypot(x - e.roots[1].x, y - e.roots[1].y);
            if (std::fabs(toFirst - toSecond) < 1e-3 * apart) continue;  // (on the line itself, near enough)
            CHECK(rootOf(fieldValue<double>(e, 400, x, y)) == (toFirst < toSecond ? 0 : 1));
        }
    }
}

TEST_CASE("roots: a plain root is closed in on faster and faster, a double one only by halves") {
    // A plain root: the distance left is squared, near enough, each go.
    const Equation plain = of({{0.0, 0.0, 1}, {2.0, 1.0, 1}, {-1.5, 2.0, 1}});
    double x = 0.05, y = 0.02;
    double before = std::hypot(x, y);
    for (int n = 0; n < 3; ++n) {
        REQUIRE(go(plain, x, y));
        const double now = std::hypot(x, y);
        CHECK(now < 2.0 * before * before);
        before = now;
    }
    CHECK(before < 1e-10);
    // The same root counted twice: each go halves the distance, and no better.
    const Equation twice = of({{0.0, 0.0, 2}, {2.0, 1.0, 1}, {-1.5, 2.0, 1}});
    x = 0.05;
    y = 0.02;
    before = std::hypot(x, y);
    for (int n = 0; n < 12; ++n) {
        REQUIRE(go(twice, x, y));
        const double now = std::hypot(x, y);
        CHECK(now / before == doctest::Approx(0.5).epsilon(0.05));
        before = now;
    }
    // So it takes many more goes to arrive...
    const float slow = fieldValue<double>(twice, 200, 0.3, 0.1), quick = fieldValue<double>(plain, 200, 0.3, 0.1);
    REQUIRE(rootOf(slow) == 0);
    REQUIRE(rootOf(quick) == 0);
    CHECK(goesOf(slow) > goesOf(quick) + 4.0f);
    // ...unless the stride is 2, which is the cure for a double root: fast again. A plain root
    // is then overshot by very nearly as far as it was missed, and only crept up on.
    const Equation cured = of({{0.0, 0.0, 2}, {2.0, 1.0, 1}, {-1.5, 2.0, 1}}, 2.0);
    const float again = fieldValue<double>(cured, 200, 0.3, 0.1);
    REQUIRE(rootOf(again) == 0);
    CHECK(goesOf(again) < goesOf(quick) + 1.0f);
    CHECK(fieldValue<double>(cured, 200, 2.05, 1.02) == -1.0f);
    x = 2.05;
    y = 1.02;
    const double short0 = std::hypot(x - 2.0, y - 1.0);
    REQUIRE(go(cured, x, y));
    CHECK(std::hypot(x - 2.0, y - 1.0) == doctest::Approx(short0).epsilon(0.1));
}

TEST_CASE("roots: an equation with guesses that never arrive") {
    // z^3 - 2z + 2 = 0: from 0 the method goes to 1, and from 1 back to 0, for ever; and guesses
    // near 0 are drawn into the same round. Its roots, to put on the picture:
    const double a = -1.7692923542386314, re = 0.8846461771193157, im = 0.5897428050222055;
    const Equation e = of({{a, 0.0, 1}, {re, im, 1}, {re, -im, 1}});
    // (They are its roots: multiplied out, the equation has no z^2, -2 z and +2.)
    Complex p, slope;
    polynomial(e, Complex(0.0, 0.0), p, slope);
    CHECK(p.real() == doctest::Approx(2.0).epsilon(1e-9));
    CHECK(slope.real() == doctest::Approx(-2.0).epsilon(1e-9));
    polynomial(e, Complex(1.0, 0.0), p, slope);
    CHECK(p.real() == doctest::Approx(1.0).epsilon(1e-9));
    CHECK(slope.real() == doctest::Approx(1.0).epsilon(1e-9));
    double x = 0.0, y = 0.0;
    REQUIRE(go(e, x, y));
    CHECK(x == doctest::Approx(1.0).epsilon(1e-9));
    REQUIRE(go(e, x, y));
    CHECK(std::fabs(x) < 1e-9);
    // Near 0, and near 1: never arriving, however many goes.
    for (const double start : {0.0, 0.02, -0.03, 1.0, 1.01}) {
        CAPTURE(start);
        CHECK(fieldValue<double>(e, 1000, start, 0.01) == -1.0f);
    }
    // Elsewhere they arrive as usual.
    CHECK(rootOf(fieldValue<double>(e, 200, -2.0, 0.0)) == 0);
    CHECK(rootOf(fieldValue<double>(e, 200, 1.0, 1.0)) == 1);
    CHECK(rootOf(fieldValue<double>(e, 200, 1.0, -1.0)) == 2);
}

TEST_CASE("roots: nonsense does no harm") {
    Equation none;
    CHECK(fieldValue<double>(none, 50, 0.3, 0.2) == -1.0f);  // no roots: nowhere to arrive
    const Equation e = ring(3);
    CHECK(fieldValue<double>(e, 50, std::nan(""), 0.0) == -1.0f);
    CHECK(fieldValue<double>(e, 50, 1e300, -1e300) == -1.0f);
    CHECK(fieldValue<double>(e, 0, 5.0, 5.0) == -1.0f);
    CHECK(fieldValue<double>(e, 0, 1.0, 0.0) == 0.0f);
    CHECK(ring(1).count == kFewestRoots);
    CHECK(ring(99).count == kMostRoots);
    // Two roots on top of each other act as one double root, and the lower-numbered is the
    // one named.
    const Equation heap = of({{1.0, 1.0, 1}, {1.0, 1.0, 1}, {-1.0, 0.0, 1}});
    CHECK(rootOf(fieldValue<double>(heap, 200, 1.2, 1.1)) == 0);
}

TEST_CASE("roots: the graphics card draws what the processor works out") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = rootsModule(registry);
    struct Case {
        const char* name;
        Equation equation;
        uc::View2D view;
        double grain;
        double steadyShare;
    };
    const Equation askew = of({{-1.2, 0.7, 1}, {0.9, 1.1, 1}, {1.4, -0.6, 1}, {-0.3, -1.3, 1}, {0.1, 0.2, 1}});
    const Equation withDouble = of({{-1.0, 0.4, 2}, {0.8, 0.9, 1}, {0.6, -1.0, 1}});
    const Equation longStride = of({{1.0, 0.0, 1}, {-0.5, 0.8660254, 1}, {-0.5, -0.8660254, 1}}, 1.6);
    const Equation shortStride = of({{1.0, 0.0, 1}, {-0.5, 0.8660254, 1}, {-0.5, -0.8660254, 1}}, 0.5);
    const Equation cycling =
        of({{-1.7692923542386314, 0.0, 1}, {0.8846461771193157, 0.5897428050222055, 1}, {0.8846461771193157, -0.5897428050222055, 1}});
    Equation eight = ring(8);
    eight.roots[3].x += 0.4;
    eight.roots[6].times = 2;
    const Case cases[] = {
        {"three in a ring", ring(3), {0.0, 0.0, 3.2}, kSingleGrain, 0.85},
        {"five put by hand", askew, {0.0, 0.0, 4.0}, kSingleGrain, 0.7},
        {"one double", withDouble, {0.0, 0.0, 3.2}, kSingleGrain, 0.7},
        {"a long stride", longStride, {0.0, 0.0, 3.2}, kSingleGrain, 0.5},
        {"a short stride", shortStride, {0.0, 0.0, 3.2}, kSingleGrain, 0.7},
        {"guesses that never arrive", cycling, {0.0, 0.0, 3.2}, kSingleGrain, 0.6},
        {"eight, one moved and one double", eight, {0.0, 0.0, 4.0}, kSingleGrain, 0.4},
        {"closer in, on a border", askew, {0.42, 0.63, 0.3}, kSingleGrain, 0.4},
    };
    for (const Case& c : cases) {
        CAPTURE(std::string(c.name));
        uc::Scene scene = module->defaultScene();
        put(scene, c.equation);
        module->tidy(scene);
        scene.view = c.view;
        const Agreement a = compareField(*module, context, scene, 160, 90, c.grain, 0.02f);
        CHECK(a.steady > a.pixels * c.steadyShare);
        CHECK(a.highest - a.lowest > kGroup);  // more than one root's colour is in the picture
        CHECK(a.different - a.undecided == 0);
        CHECK(a.undecided <= a.steady * 0.004);
        MESSAGE(c.name << ": " << a.steady << " steady of " << a.pixels << ", " << a.different << " different, " << a.undecided
                       << " undecided, " << a.inside << " inside");
    }
    // The rough picture a moving view is shown is the same field, in blocks.
    {
        uc::Scene scene = module->defaultScene();
        const Agreement a = compareField(*module, context, scene, 160, 90, kSingleGrain, 0.02f, 4);
        CHECK(a.steady > a.pixels * 0.8);
        CHECK(a.different - a.undecided == 0);
    }
    // A view too deep for single precision: in double where the card can divide in it, and on
    // the processor where it cannot.
    {
        uc::Scene scene = module->defaultScene();
        put(scene, askew);
        module->tidy(scene);
        // (Round a place where the slope is level, so that the guesses near it are thrown far
        // off in every direction: all the colours meet there at every depth. The roots are
        // 1, -1 and i, which single precision holds exactly, and the place is (root 2 + i) / 3.)
        put(scene, of({{1.0, 0.0, 1}, {-1.0, 0.0, 1}, {0.0, 1.0, 1}}));
        module->tidy(scene);
        scene.view = {0.47140452079103168, 0.33333333333333333, 3e-6};
        const Agreement a = compareField(*module, context, scene, 160, 90, kDoubleGrain, 0.02f);
        CHECK(a.steady > a.pixels * 0.1);
        CHECK(a.highest - a.lowest > kGroup);
        CHECK(a.different - a.undecided == 0);
        MESSAGE("deep: " << a.steady << " steady of " << a.pixels << ", values " << a.lowest << " to " << a.highest);
    }
}

TEST_CASE("roots: the module's roots are taken hold of, moved, doubled, taken away and added") {
    uc::ModuleRegistry registry;
    uc::Module* module = rootsModule(registry);
    uc::Scene scene = module->defaultScene();
    CHECK(module->note(scene) == "roots");
    CHECK(module->probeTools(scene).overlay == "Path of the guesses");
    CHECK(module->firstView(scene) == scene.view);

    // As it opens: three in a ring, the picture the old Newton fractal is.
    std::vector<uc::Handle> roots = module->handles(scene);
    REQUIRE(roots.size() == 3);
    CHECK(roots[0].x == doctest::Approx(1.0));
    CHECK(roots[1].x == doctest::Approx(-0.5));
    CHECK(roots[1].y == doctest::Approx(0.8660254).epsilon(1e-6));
    for (const uc::Handle& root : roots) CHECK_FALSE(root.other);
    double value = 0.0;
    REQUIRE(module->evaluate(scene, 1.3, 0.1, value));
    CHECK(rootOf(static_cast<float>(value)) == 0);
    CHECK(module->readout(scene).lines[0] == "3 roots. Up to 103 goes tried from every point.");

    // Moved: the root is where it was put (as near as single precision holds it), and the
    // picture changes.
    const uc::Scene before = scene;
    module->handleMoved(scene, 0, 0.3, -1.25);
    module->tidy(scene);
    roots = module->handles(scene);
    CHECK(roots[0].x == doctest::Approx(0.3).epsilon(1e-6));
    CHECK(roots[0].y == doctest::Approx(-1.25));
    CHECK(roots[1].x == doctest::Approx(-0.5));
    CHECK_FALSE(module->samePicture(before, scene));
    REQUIRE(module->evaluate(scene, 0.3, -1.2, value));
    CHECK(rootOf(static_cast<float>(value)) == 0);
    // Not beyond reach, and nothing for a root that is not there or a place that is nowhere.
    module->handleMoved(scene, 1, 99.0, -99.0);
    module->tidy(scene);
    CHECK(module->handles(scene)[1].x == 4.0);
    CHECK(module->handles(scene)[1].y == -4.0);
    const uc::Scene steady = scene;
    module->handleMoved(scene, 3, 0.0, 0.0);
    module->handleMoved(scene, -1, 0.0, 0.0);
    module->handleMoved(scene, 0, std::nan(""), 0.0);
    CHECK(scene.params == steady.params);

    // Clicked: a double root, marked, slower to reach, and said so. Clicked again: plain.
    REQUIRE(module->handleClicked(scene, 0));
    module->tidy(scene);
    CHECK(module->handles(scene)[0].other);
    CHECK(module->readout(scene).lines[0].find("3 roots, one of them double.") == 0);
    double slow = 0.0, quick = 0.0;
    REQUIRE(module->evaluate(scene, 0.5, -1.0, slow));
    REQUIRE(module->handleClicked(scene, 0));
    module->tidy(scene);
    CHECK_FALSE(module->handles(scene)[0].other);
    REQUIRE(module->evaluate(scene, 0.5, -1.0, quick));
    CHECK(rootOf(static_cast<float>(slow)) == 0);
    CHECK(goesOf(static_cast<float>(slow)) > goesOf(static_cast<float>(quick)) + 3.0f);
    CHECK_FALSE(module->handleClicked(scene, 3));

    // "Add a root", up to eight: each in a place of its own, the view left where it is.
    scene.view = {0.5, 0.25, 1.0};
    for (int count = 4; count <= kMostRoots; ++count) {
        module->pressedAt(scene, "add", uc::Probe{});
        module->tidy(scene);
        roots = module->handles(scene);
        REQUIRE(roots.size() == static_cast<size_t>(count));
        for (int i = 0; i + 1 < count; ++i)
            CHECK(std::hypot(roots[static_cast<size_t>(i)].x - roots.back().x, roots[static_cast<size_t>(i)].y - roots.back().y) > 0.3);
        CHECK(module->firstView(scene) == scene.view);
    }
    const uc::Scene full = scene;
    module->pressedAt(scene, "add", uc::Probe{});
    CHECK(scene.params == full.params);
    // With a point held, the new root goes there.
    uc::Scene held = module->defaultScene();
    module->pressedAt(held, "add", uc::Probe{-1.5, 0.75, true});
    module->tidy(held);
    REQUIRE(module->handles(held).size() == 4);
    CHECK(module->handles(held)[3].x == -1.5);
    CHECK(module->handles(held)[3].y == 0.75);

    // A right-click takes a root away, and those after it move up, a double one still double;
    // the last two stay.
    const uc::Handle fifth = module->handles(scene)[4];
    REQUIRE(module->handleClicked(scene, 5));
    module->tidy(scene);
    REQUIRE(module->handleRemoved(scene, 3));
    module->tidy(scene);
    REQUIRE(module->handles(scene).size() == 7);
    CHECK(module->handles(scene)[3].x == fifth.x);
    CHECK(module->handles(scene)[3].y == fifth.y);
    for (int i = 0; i < 7; ++i) CHECK(module->handles(scene)[static_cast<size_t>(i)].other == (i == 4));
    CHECK(module->readout(scene).lines[0].find("7 roots, one of them double.") == 0);
    REQUIRE(module->handleClicked(scene, 0));
    module->tidy(scene);
    CHECK(module->readout(scene).lines[0].find("7 roots, 2 of them double.") == 0);
    REQUIRE(module->handleClicked(scene, 0));
    REQUIRE(module->handleClicked(scene, 4));
    module->tidy(scene);
    while (module->handles(scene).size() > 2) {
        REQUIRE(module->handleRemoved(scene, 0));
        module->tidy(scene);
    }
    CHECK_FALSE(module->handleRemoved(scene, 0));
    CHECK_FALSE(module->handleRemoved(scene, 5));
    CHECK(module->handles(scene).size() == 2);

    // "Back in a ring": evenly round a circle again, however many there are, none double.
    uc::Scene five = module->defaultScene();
    module->pressedAt(five, "add", uc::Probe{});
    module->pressedAt(five, "add", uc::Probe{});
    module->handleClicked(five, 2);
    module->handleMoved(five, 4, 2.0, 2.0);
    module->pressedAt(five, "ring", uc::Probe{});
    module->tidy(five);
    roots = module->handles(five);
    REQUIRE(roots.size() == 5);
    for (size_t k = 0; k < 5; ++k) {
        CHECK(roots[k].x == doctest::Approx(std::cos(6.283185307179586 * k / 5.0)).epsilon(1e-6).scale(1.0));
        CHECK(roots[k].y == doctest::Approx(std::sin(6.283185307179586 * k / 5.0)).epsilon(1e-6).scale(1.0));
        CHECK_FALSE(roots[k].other);
    }
}

TEST_CASE("roots: the goes tried, the path of the guesses, and scenes of nonsense") {
    uc::ModuleRegistry registry;
    uc::Module* module = rootsModule(registry);
    uc::Scene scene = module->defaultScene();
    // Automatic: more goes the deeper the view, and when the stride or a double root makes the
    // method slow; never more than the field's values have room for.
    const double plain = module->effective(scene, "goes");
    CHECK(plain == 103.0);
    uc::Scene deep = scene;
    deep.view.height = 1e-6;
    CHECK(module->effective(deep, "goes") > plain + 100.0);
    uc::Scene strided = scene;
    strided.params["stride"] = 1.8;
    CHECK(module->effective(strided, "goes") > plain * 1.5);
    strided.params["stride"] = 2.0;
    CHECK(module->effective(strided, "goes") == kMostGoes);
    uc::Scene twice = scene;
    module->handleClicked(twice, 1);
    CHECK(module->effective(twice, "goes") > plain);
    twice.params["stride"] = 0.5;
    CHECK(module->effective(twice, "goes") > plain * 2.0);

    // The automatic number is enough. Roots evenly round a ring throw a guess near the middle
    // far out, and it comes back at a pace that goes by how many roots there are; roots heaped
    // on one place are a root many times over; and a stride just short of 2 only creeps.
    const auto darkShare = [&](const uc::Scene& s, double reach) {
        int dark = 0, all = 0;
        for (int j = 0; j < 60; ++j)
            for (int i = 0; i < 60; ++i) {
                double value = 0.0;
                REQUIRE(module->evaluate(s, (i + 0.37) / 60.0 * 2.0 * reach - reach, (j + 0.61) / 60.0 * 2.0 * reach - reach, value));
                dark += value < 0.0 ? 1 : 0;
                ++all;
            }
        return static_cast<double>(dark) / all;
    };
    for (int count = 3; count <= kMostRoots; ++count) {
        CAPTURE(count);
        uc::Scene ring = module->defaultScene();
        while (static_cast<int>(module->handles(ring).size()) < count) module->pressedAt(ring, "add", uc::Probe{});
        module->pressedAt(ring, "ring", uc::Probe{});
        module->tidy(ring);
        CHECK(darkShare(ring, 1.5) < 0.002);
        CHECK(darkShare(ring, 0.3) < 0.002);
        // Every root double, and a short stride.
        for (int i = 0; i < count; ++i) REQUIRE(module->handleClicked(ring, i));
        ring.params["stride"] = 0.6;
        module->tidy(ring);
        CHECK(darkShare(ring, 1.5) < 0.002);
        // All of them heaped on one place but one.
        for (int i = 1; i < count; ++i) module->handleMoved(ring, i, 0.25, -0.5);
        module->tidy(ring);
        CHECK(darkShare(ring, 1.5) < 0.002);
    }
    uc::Scene nearlyTwo = module->defaultScene();
    nearlyTwo.params["stride"] = 1.99;
    CHECK(darkShare(nearlyTwo, 1.5) < 0.01);
    uc::Scene chosen = scene;
    chosen.params["goes"] = 250.0;
    CHECK(module->effective(chosen, "goes") == 250.0);
    chosen.params["goes"] = 1e9;
    module->tidy(chosen);
    CHECK(module->effective(chosen, "goes") == kMostGoes);

    // The path of the guesses from a point: it starts there, each go is the method's, and it
    // ends at the root the picture gives the point.
    uc::Overlay path;
    module->overlay(scene, uc::Probe{1.6, 0.9, false}, path);
    REQUIRE(path.path.size() > 3);
    CHECK(path.path.front().x == 1.6);
    CHECK(path.path.front().y == 0.9);
    REQUIRE(path.marks.size() == 1);
    CHECK_FALSE(path.curve);
    {
        const Equation e = rounded(ring(3));
        double x = 1.6, y = 0.9;
        REQUIRE(go(e, x, y));
        CHECK(path.path[1].x == doctest::Approx(x));
        CHECK(path.path[1].y == doctest::Approx(y));
        double value = 0.0;
        REQUIRE(module->evaluate(scene, 1.6, 0.9, value));
        const int root = rootOf(static_cast<float>(value));
        REQUIRE(root >= 0);
        CHECK(std::hypot(path.path.back().x - e.roots[root].x, path.path.back().y - e.roots[root].y) < 1e-3);
    }
    // From the middle no step can be taken: the path is the point alone. Nowhere: nothing.
    module->overlay(scene, uc::Probe{0.0, 0.0, false}, path);
    CHECK(path.path.size() == 1);
    module->overlay(scene, uc::Probe{std::nan(""), 0.0, false}, path);
    CHECK(path.path.empty());
    CHECK(path.marks.empty());

    // A scene of nonsense is still an equation.
    uc::Scene wild = module->defaultScene();
    wild.params["count"] = 99.0;
    wild.params["r0x"] = std::nan("");
    wild.params["r1y"] = 1e30;
    wild.params["stride"] = -4.0;
    wild.params["goes"] = -7.0;
    module->tidy(wild);
    const std::vector<uc::Handle> roots = module->handles(wild);
    CHECK(roots.size() == static_cast<size_t>(kMostRoots));
    for (const uc::Handle& root : roots) {
        CHECK(std::isfinite(root.x));
        CHECK(std::fabs(root.y) <= 4.0);
    }
    double value = 0.0;
    CHECK(module->evaluate(wild, 0.3, 0.3, value));
    CHECK(std::isfinite(value));
    CHECK(module->effective(wild, "goes") >= 60.0);
}
