// The Mandelbulb: the power of a point of space by hand, what is known of the bulb, the estimate of
// distance that lines of sight are followed by, the camera, the module's buttons, and what the
// graphics card draws against the same thing worked out on the processor.
#include "FieldCheck.h"
#include "kit/Orbit.h"
#include "mandelbulb/Bulb.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

using namespace uc::modules::mandelbulb;

namespace {

struct Bulb {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    Bulb() {
        uc::registerAllModules(registry);
        module = registry.find("mandelbulb");
        REQUIRE(module != nullptr);
    }
};

Vec targetOf(const uc::Scene& scene) {
    return {scene.param("tx", 0.0), scene.param("ty", 0.0), scene.param("tz", 0.0)};
}
Vec eyeOf(const uc::Scene& scene) {
    return targetOf(scene) + outward(scene.view.x, scene.view.y) * rangeOf(scene.view.height);
}

// The line of sight through the middle of a pixel (as sightOf in bulb.hlsl).
void sightOf(const uc::OrbitLens& lens, int width, int height, int px, int py, Vec& origin, Vec& direction) {
    const double nx = (px + 0.5) / width * 2.0 - 1.0, ny = 1.0 - (py + 0.5) / height * 2.0;
    const double across = (nx + lens.offsetX) / lens.scaleX, upward = (ny + lens.offsetY) / lens.scaleY;
    origin = {lens.eye[0], lens.eye[1], lens.eye[2]};
    direction = unit({lens.forward[0] + lens.right[0] * across + lens.up[0] * upward,
                      lens.forward[1] + lens.right[1] * across + lens.up[1] * upward,
                      lens.forward[2] + lens.right[2] * across + lens.up[2] * upward});
}

void checkNear(const Vec& got, const Vec& wanted, double slack = 1e-9) {
    CHECK(got.x == doctest::Approx(wanted.x).epsilon(slack).scale(1.0));
    CHECK(got.y == doctest::Approx(wanted.y).epsilon(slack).scale(1.0));
    CHECK(got.z == doctest::Approx(wanted.z).epsilon(slack).scale(1.0));
}

Vec random3(std::mt19937_64& dice, double size) {
    std::uniform_real_distribution<double> spread(-size, size);
    return {spread(dice), spread(dice), spread(dice)};
}

}  // namespace

TEST_CASE("mandelbulb: the power of a point, by hand") {
    // Up the pole the angle from it is 0, and stays 0: the point only moves along the pole.
    checkNear(powered({0.0, 0.0, 1.0}, 8.0), {0.0, 0.0, 1.0});
    checkNear(powered({0.0, 0.0, 2.0}, 3.0), {0.0, 0.0, 8.0});
    // Down the pole the angle from it is half a turn: twice that is a whole one, three times a half.
    checkNear(powered({0.0, 0.0, -2.0}, 2.0), {0.0, 0.0, 4.0});
    checkNear(powered({0.0, 0.0, -2.0}, 3.0), {0.0, 0.0, -8.0});
    // On the equator the angle from the pole is a quarter turn: doubled, it points down the pole.
    checkNear(powered({1.0, 0.0, 0.0}, 2.0), {0.0, 0.0, -1.0});
    // ...and four times it, back up, with the size raised to the fourth.
    checkNear(powered({std::sqrt(2.0), std::sqrt(2.0), 0.0}, 4.0), {0.0, 0.0, 16.0});
    // (1, 2, 2) is 3 from the middle; its cube, worked out from the triple-angle rules:
    // cos of the angle from the pole is 2/3, so cos of three times it is 4(2/3)^3 - 3(2/3), -22/27,
    // and so on round the equator. It comes to (-15.4, -2.8, -22), which is 27 from the middle.
    checkNear(powered({1.0, 2.0, 2.0}, 3.0), {-15.4, -2.8, -22.0});
    // The middle goes nowhere, and the first power is the point itself.
    checkNear(powered({0.0, 0.0, 0.0}, 8.0), {0.0, 0.0, 0.0});
    checkNear(powered({0.3, -0.7, 0.2}, 1.0), {0.3, -0.7, 0.2});

    std::mt19937_64 dice(11);
    for (double n : {2.0, 3.0, 8.0, 5.5}) {
        CAPTURE(n);
        for (int i = 0; i < 200; ++i) {
            const Vec v = random3(dice, 1.5);
            const Vec p = powered(v, n);
            // Its size is the point's, raised to the power: as for complex numbers.
            CHECK(length(p) == doctest::Approx(std::pow(length(v), n)).epsilon(1e-9));
            // Twice the point, 2^n times the power.
            checkNear(powered(v * 2.0, n), p * std::pow(2.0, n), 1e-9);
            // Turning the point about the pole turns its power n times as far. (For a whole power:
            // otherwise it matters which side of the seam, where the angle round begins again, the
            // point is.)
            if (n == std::floor(n)) {
                const double turn = 0.3, c = std::cos(turn), sn = std::sin(turn), cn = std::cos(n * turn), snn = std::sin(n * turn);
                checkNear(powered({v.x * c - v.y * sn, v.x * sn + v.y * c, v.z}, n), {p.x * cn - p.y * snn, p.x * snn + p.y * cn, p.z},
                          1e-8);
            }
            // And the mirror image's power is the power's mirror image.
            checkNear(powered({v.x, -v.y, v.z}, n), {p.x, -p.y, p.z}, 1e-9);
        }
    }
}

TEST_CASE("mandelbulb: what is known of the bulb") {
    // No point of the Mandelbrot set is further than 2 from the middle, and the same argument
    // serves here: 2 for the power 2, less for the higher powers.
    CHECK(reach(2.0) == doctest::Approx(2.0));
    CHECK(reach(8.0) == doctest::Approx(std::pow(2.0, 1.0 / 7.0)));
    CHECK(reach(12.0) < reach(8.0));

    // The middle stays, for ever.
    for (double power : {2.0, 3.0, 8.0, 11.5}) {
        const Fate fate = fateOf({0.0, 0.0, 0.0}, power, kMostGoes);
        CHECK(fate.stays);
        CHECK(fate.goes == kMostGoes);
        CHECK(fate.distance == 0.0);
        CHECK(fate.nearest == 0.0);
    }

    // On the pole the rule is the one for plain numbers, z -> z^n + c, of which everything is
    // known. For the power 2 the numbers that stay are those from -2 to 1/4.
    CHECK(fateOf({0.0, 0.0, 0.24}, 2.0, kMostGoes).stays);
    CHECK_FALSE(fateOf({0.0, 0.0, 0.3}, 2.0, kMostGoes).stays);
    CHECK(fateOf({0.0, 0.0, -1.9}, 2.0, kMostGoes).stays);
    CHECK_FALSE(fateOf({0.0, 0.0, -2.1}, 2.0, kMostGoes).stays);
    // For the power 8, from minus the seventh root of 2 (where z^8 + c = -c) up to 7 / 8^(8/7)
    // (where the graph of z^8 + c just touches the line of numbers that do not move): 0.6501.
    const double top = 7.0 / std::pow(8.0, 8.0 / 7.0), bottom = -std::pow(2.0, 1.0 / 7.0);
    CHECK(top == doctest::Approx(0.6501).epsilon(0.001));
    CHECK(fateOf({0.0, 0.0, top - 0.01}, 8.0, kMostGoes).stays);
    CHECK_FALSE(fateOf({0.0, 0.0, top + 0.03}, 8.0, kMostGoes).stays);
    CHECK(fateOf({0.0, 0.0, bottom + 0.005}, 8.0, kMostGoes).stays);
    CHECK_FALSE(fateOf({0.0, 0.0, bottom - 0.005}, 8.0, kMostGoes).stays);

    std::mt19937_64 dice(3);
    // (Not the power 2, where n - 1 times round is once round and the turn would test nothing.)
    for (double power : {3.0, 4.0, 8.0}) {
        CAPTURE(power);
        const int arms = static_cast<int>(power) - 1;
        int beyond = 0, ranAway = 0, compared = 0, alike = 0, mirrored = 0;
        for (int i = 0; i < 3000; ++i) {
            const Vec c = random3(dice, 2.4);
            const Fate fate = fateOf(c, power, 12);
            // Everything further out than `reach` runs away.
            if (length(c) > reach(power) * 1.1) {
                ++beyond;
                ranAway += fateOf(c, power, kMostGoes).stays ? 0 : 1;
                continue;
            }
            // The bulb is alike n - 1 times round the pole (a turn of 1/(n-1) is turned n times as
            // far by the power: a whole turn more), and its two halves are mirror images.
            const double turn = 2.0 * kPi / arms, cs = std::cos(turn), sn = std::sin(turn);
            const Fate turned = fateOf({c.x * cs - c.y * sn, c.x * sn + c.y * cs, c.z}, power, 12);
            const Fate other = fateOf({c.x, -c.y, c.z}, power, 12);
            ++compared;
            alike += turned.stays == fate.stays && turned.goes == fate.goes ? 1 : 0;
            mirrored += other.stays == fate.stays && other.goes == fate.goes ? 1 : 0;
        }
        CHECK(beyond > 500);
        CHECK(ranAway == beyond);
        CHECK(compared > 100);
        // (All but the odd point that sits on the edge between one count of goes and the next.)
        CHECK(alike >= compared - compared / 100);
        CHECK(mirrored >= compared - compared / 100);
    }

    // The nearest a point came to the middle. -1 on the pole, squared and added to itself, is at
    // the middle after one go; a point that is thrown out at once was never nearer than it began.
    CHECK(fateOf({0.0, 0.0, -1.0}, 2.0, 10).stays);
    CHECK(fateOf({0.0, 0.0, -1.0}, 2.0, 10).nearest < 1e-12);
    const Fate thrown = fateOf({3.0, 0.0, 0.0}, 8.0, 12);
    CHECK_FALSE(thrown.stays);
    CHECK(thrown.goes == 1);
    CHECK(thrown.nearest == 3.0);
    // And with the fewest goes offered, nothing that stays reaches the ball taken to hold the bulb.
    std::mt19937_64 round(21);
    for (double power : {2.0, 2.3, 3.0, 8.0}) {
        CAPTURE(power);
        int poking = 0;
        for (int i = 0; i < 20000; ++i)
            poking += fateOf(unit(random3(round, 1.0)) * (reach(power) + kMargin), power, kFewestGoes).stays ? 1 : 0;
        CHECK(poking == 0);
    }
}

TEST_CASE("mandelbulb: the estimate of distance") {
    // Outside the bulb the estimate is above 0 and shrinks on the way in; a point of the bulb has
    // 0.
    double last = 1e9;
    for (double x = 3.0; x > 1.3; x -= 0.1) {
        const Fate fate = fateOf({x, 0.2, 0.1}, 8.0, 12);
        REQUIRE_FALSE(fate.stays);
        CHECK(fate.distance > 0.0);
        CHECK(fate.distance < last);
        // Never more than the distance to the ball that holds the bulb... nor absurdly less.
        CHECK(fate.distance < length(Vec{x, 0.2, 0.1}));
        CHECK(fate.distance > 0.2 * (length(Vec{x, 0.2, 0.1}) - reach(8.0)));
        last = fate.distance;
    }

    // It is an estimate, not a promise, which is why a stride is only a share of it (kStride).
    // For nearly every point outside, nothing within that share of the estimate stays.
    std::mt19937_64 dice(5);
    for (double power : {2.0, 3.0, 8.0, 8.5, 12.0}) {
        CAPTURE(power);
        const double bound = reach(power) + kMargin;
        int outside = 0, tooLong = 0;
        for (int i = 0; i < 3000; ++i) {
            const Vec c = random3(dice, bound);
            const Fate fate = fateOf(c, power, 10);
            if (fate.stays || length(c) > bound) continue;
            ++outside;
            bool found = false;
            for (int k = 0; k < 40 && !found; ++k)
                found = fateOf(c + unit(random3(dice, 1.0)) * (fate.distance * kStride), power, 10).stays;
            tooLong += found ? 1 : 0;
        }
        CAPTURE(outside);
        CAPTURE(tooLong);
        CHECK(outside > 500);
        CHECK(tooLong <= outside / 50);
    }
}

TEST_CASE("mandelbulb: following a line of sight") {
    const double angle = pixelAngleOf(1080.0);
    // A line that misses the ball the bulb is in, and one that looks away from it.
    CHECK_FALSE(march({4.0, 0.0, 3.0}, {-1.0, 0.0, 0.0}, 8.0, 10, angle).hit);
    CHECK_FALSE(march({4.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, 8.0, 10, angle).hit);
    // One that goes through the ball but past the bulb: between the bulb and the ball's edge.
    CHECK_FALSE(march({4.0, 0.0, reach(8.0) + 0.02}, {-1.0, 0.0, 0.0}, 8.0, 10, angle).hit);

    // Straight down the pole on to the power 8's top, which on the pole is at 0.6501 (above): with
    // few goes the thing drawn is a little fatter than the bulb, and with more it closes in.
    const double top = 7.0 / std::pow(8.0, 8.0 / 7.0);
    double last = 1e9;
    for (int goes : {6, 10, 20, 40}) {
        CAPTURE(goes);
        const Hit hit = march({0.0, 0.0, 4.0}, {0.0, 0.0, -1.0}, 8.0, goes, angle);
        REQUIRE(hit.hit);
        CHECK_FALSE(hit.within);
        CHECK(hit.at.z == doctest::Approx(4.0 - hit.range));
        CHECK(hit.at.z > top);
        CHECK(hit.at.z < top + 0.4);
        CHECK(hit.at.z <= last);
        CHECK(hit.fine == doctest::Approx(hit.range * angle * kFine));
        CHECK(hit.fate.distance < hit.fine);
        CHECK(hit.strides < kMostStrides);
        last = hit.at.z;
    }
    CHECK(last < top + 0.05);

    // A line that begins in the bulb.
    const Hit within = march({0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, 8.0, 10, angle);
    CHECK(within.hit);
    CHECK(within.within);
    CHECK(within.range == 0.0);

    // Where a line stops, the bulb is: something that stays is within a few times the fineness.
    std::mt19937_64 dice(8);
    int hits = 0, there = 0;
    for (int i = 0; i < 300; ++i) {
        const Vec from = unit(random3(dice, 1.0)) * 4.0;
        const Hit hit = march(from, unit(random3(dice, 0.3) - from), 8.0, 6, angle);
        if (!hit.hit) continue;
        ++hits;
        bool found = false;
        for (int k = 0; k < 200 && !found; ++k) found = fateOf(hit.at + unit(random3(dice, 1.0)) * (hit.fine * 6.0), 8.0, 6).stays;
        there += found ? 1 : 0;
    }
    CHECK(hits > 250);
    CHECK(there >= hits * 95 / 100);
}

TEST_CASE("mandelbulb: the camera, and how many goes a picture gets") {
    CHECK(viewAtRange(rangeOf(2.5)) == doctest::Approx(2.5));
    CHECK(rangeOf(1.0) == doctest::Approx(0.5 / std::tan(uc::kOrbitFieldOfView * kPi / 360.0)));
    // The camera's place and the way it looks, as kit/Orbit.h has them.
    const Vec target{0.3, -0.2, 0.5};
    const uc::View2D view{-62.0, 24.0, 1.7};
    const uc::OrbitLens lens = uc::orbitLens(view, {target.x, target.y, target.z}, 16.0 / 9.0);
    const Vec out = outward(view.x, view.y);
    checkNear({lens.eye[0], lens.eye[1], lens.eye[2]}, target + out * rangeOf(view.height), 1e-6);
    checkNear({lens.forward[0], lens.forward[1], lens.forward[2]}, out * -1.0, 1e-6);
    // Neighbouring pixels' lines of sight are this far apart.
    Vec o, a, b;
    sightOf(lens, 1920, 1080, 960, 540, o, a);
    sightOf(lens, 1920, 1080, 960, 541, o, b);
    CHECK(std::acos(std::min(dot(a, b), 1.0)) == doctest::Approx(pixelAngleOf(1080.0)).epsilon(0.01));

    // More goes as a pixel spans less; fewer for a higher power; always within what is offered.
    CHECK(goesFor(wholeView(8.0) / 1080.0, 8.0) == 10);
    int last = 0;
    for (double span = 1.0; span > 1e-9; span *= 0.5) {
        const int goes = goesFor(span, 8.0);
        CHECK(goes >= last);
        CHECK(goes >= 5);
        CHECK(goes <= kMostGoes);
        CHECK(goesFor(span, 2.0) >= goes);
        CHECK(goesFor(span, 12.0) <= goes);
        last = goes;
    }
    CHECK(goesFor(1e-6, 8.0) > 15);
    // The view that shows the whole bulb is taller for the low powers, whose bulbs are bigger.
    CHECK(wholeView(2.0) > wholeView(8.0) * 1.5);
    CHECK(wholeView(8.0) > 2.0 * reach(8.0));
}

TEST_CASE("mandelbulb: the card follows the lines of sight as the processor does") {
    Bulb bulb;
    const int width = 192, height = 108;
    struct Shot {
        const char* name;
        double power;
        uc::View2D view;
        Vec target;
        int goes;  // 0: left to the program
    };
    const Shot shots[] = {
        {"the opening view", 8.0, {-62.0, 24.0, wholeView(8.0)}, {0.0, 0.0, 0.0}, 0},
        {"from above", 8.0, {30.0, 80.0, 2.6}, {0.0, 0.0, 0.0}, 0},
        {"the power 2", 2.0, {-62.0, 24.0, wholeView(2.0)}, {0.0, 0.0, 0.0}, 0},
        {"the power 3, from below", 3.0, {140.0, -35.0, wholeView(3.0)}, {0.0, 0.0, 0.0}, 0},
        {"between two powers", 5.5, {10.0, 10.0, 3.2}, {0.0, 0.0, 0.0}, 8},
        {"the power 12, few goes", 12.0, {200.0, 40.0, 2.8}, {0.0, 0.0, 0.0}, 4},
        {"close to the surface", 8.0, {-62.0, 24.0, 0.08}, {0.415924122, -0.782239505, 0.394446362}, 0},
        {"closer", 8.0, {-40.0, 35.0, 0.004}, {0.415924122, -0.782239505, 0.394446362}, 0},
        // (Close to the pole, where the angle from it is small and easily lost in single precision.)
        {"straight down the pole", 8.0, {0.0, 89.0, 0.05}, {0.0, 0.0, 0.708299229}, 0},
    };
    for (const Shot& shot : shots) {
        CAPTURE(std::string(shot.name));
        uc::Scene scene = bulb.module->defaultScene();
        scene.params["power"] = shot.power;
        scene.params["goes"] = shot.goes;
        scene.params["tx"] = shot.target.x;
        scene.params["ty"] = shot.target.y;
        scene.params["tz"] = shot.target.z;
        scene.view = shot.view;
        bulb.module->tidy(scene);
        std::vector<float> field;
        REQUIRE(bulb.module->renderField(bulb.context, scene, width, height, field, 1));
        REQUIRE(field.size() == static_cast<size_t>(width) * height);

        const int goes = shot.goes > 0 ? shot.goes : goesFor(shot.view.height / height, shot.power);
        const uc::OrbitLens lens =
            uc::orbitLens(shot.view, {shot.target.x, shot.target.y, shot.target.z}, static_cast<double>(width) / height);
        const double angle = pixelAngleOf(height);
        // Where the two agree that the bulb is seen, how far apart they put it, against how far off
        // it is (a fiftieth is a few times what counts as reaching the surface, in so small a
        // picture). Single precision takes the same strides to within its last digits, and at the
        // surface's edge, where a line just skims past or just catches, that is enough to differ:
        // those pixels are counted, and must be few.
        int seen = 0, missed = 0, disagree = 0, apart = 0, alike = 0;
        for (int py = 0; py < height; ++py) {
            for (int px = 0; px < width; ++px) {
                Vec origin, direction;
                sightOf(lens, width, height, px, py, origin, direction);
                const Hit hit = march(origin, direction, shot.power, goes, angle);
                const float got = field[static_cast<size_t>(py) * width + px];
                if (!hit.hit) {
                    ++missed;
                    disagree += got != -1000.0f ? 1 : 0;
                    continue;
                }
                ++seen;
                if (got == -1000.0f) {
                    ++disagree;
                    continue;
                }
                apart += std::fabs(got - hit.range) > 0.02 * hit.range ? 1 : 0;
                alike += std::fabs(got - hit.range) <= 1e-4 * hit.range ? 1 : 0;
            }
        }
        MESSAGE(std::string(shot.name) << ": " << goes << " goes; the bulb in " << seen << " pixels, nothing in " << missed
                                       << "; seen by one and not the other " << disagree << ", put more than a fiftieth of its range apart "
                                       << apart << ", put within a ten-thousandth of it " << alike);
        CHECK(seen > width * height / 16);
        CHECK(disagree <= width * height / 100);
        CHECK(apart <= seen / 100);
        // The two take the very same strides, so nearly every line of sight stops at the same one:
        // a card with another share of the estimate for its stride, another fineness, another
        // bailout or another rule for the slope would stop somewhere else within the half pixel,
        // and agree like this almost nowhere. (Close in, single precision is some way from double,
        // and a good many lines stop a stride apart; seen whole, hardly any do.)
        if (shot.view.height > 1.0)
            CHECK(alike >= seen - seen / 100);
        else
            CHECK(alike >= seen / 4);
    }
}

TEST_CASE("mandelbulb: the module's settings, views and buttons") {
    Bulb bulb;
    uc::Module& module = *bulb.module;
    uc::Scene scene = module.defaultScene();
    CHECK(scene.module == "mandelbulb");
    CHECK(module.viewKind(scene) == uc::ViewKind::Orbit);
    CHECK_FALSE(module.coloursInBands());
    CHECK(module.note(scene) == "mandelbulb");
    CHECK(scene.param("power", 0.0) == 8.0);
    CHECK(scene.view.height == doctest::Approx(wholeView(8.0)));
    CHECK(module.openingView(scene).height == doctest::Approx(scene.view.height));

    // The whole bulb is in the opening view whatever the power: the low powers' bulbs are bigger.
    uc::Scene two = scene;
    two.params["power"] = 2.0;
    CHECK(module.openingView(two).height > module.openingView(scene).height * 1.5);

    // Goes left to the program: more of them close in, and for a bigger picture.
    CHECK(module.effective(scene, "goes") == 10.0);
    uc::Scene close = scene;
    close.view.height = 0.01;
    CHECK(module.effective(close, "goes") > 12.0);
    close.params["goes"] = 7.0;
    CHECK(module.effective(close, "goes") == 7.0);
    CHECK(module.effective(scene, "power") == 8.0);

    // The view may close in until a pixel spans a few millionths: more pixels, not so close.
    CHECK(module.shortestView(bulb.context, scene, 1080) > 0.0);
    CHECK(module.shortestView(bulb.context, scene, 1080) < 0.01);
    CHECK(module.shortestView(bulb.context, scene, 4320) == doctest::Approx(4.0 * module.shortestView(bulb.context, scene, 1080)));

    // Circling the middle, the bulb can be taken all the way round.
    CHECK(module.ambientSwing(scene) == 0.0);
    CHECK(module.readout(scene).lines.size() == 2);
    CHECK(module.readout(scene).lines[0].find("Power 8, 10 goes") != std::string::npos);
    CHECK(module.readout(scene).lines[1].find("middle") != std::string::npos);

    // "Circle what is in the middle": the view now turns about the first of the bulb along the
    // camera's own line of sight. The camera has not moved, and looks the same way.
    uc::Scene circled = scene;
    module.pressed(circled, "circle");
    module.tidy(circled);
    CHECK_FALSE(module.samePicture(scene, circled));
    const Vec target = targetOf(circled);
    CHECK(length(target) > 0.5);
    CHECK(length(target) < reach(8.0));
    // (As the shell does for a button that makes another picture.)
    circled.view = module.firstView(circled);
    CHECK(circled.view.x == scene.view.x);
    CHECK(circled.view.y == scene.view.y);
    CHECK(circled.view.height < scene.view.height);
    checkNear(eyeOf(circled), eyeOf(scene), 1e-9);
    // The place is on the bulb: the camera's line of sight reaches it, there.
    const Hit hit = march(eyeOf(scene), outward(scene.view.x, scene.view.y) * -1.0, 8.0, 10, pixelAngleOf(1080.0));
    REQUIRE(hit.hit);
    checkNear(target, hit.at, 1e-9);
    CHECK(fateOf(target, 8.0, 10).distance < hit.fine);
    // Such a view is swung to and fro when left to itself, not taken round the back.
    CHECK(module.ambientSwing(circled) > 5.0);
    CHECK(module.ambientSwing(circled) < 30.0);
    CHECK(module.readout(circled).lines[1].find("a place on the bulb") != std::string::npos);
    // Home is still a view of the whole bulb, and the zoom may go as deep as before.
    CHECK(module.openingView(circled).height == doctest::Approx(wholeView(8.0)));

    // Pressed again from closer and from another side, it moves to what is in the middle now.
    uc::Scene again = circled;
    again.view.height *= 0.2;
    again.view.x += 25.0;
    const Vec eyeBefore = eyeOf(again);
    module.pressed(again, "circle");
    module.tidy(again);
    again.view = module.firstView(again);
    checkNear(eyeOf(again), eyeBefore, 1e-9);
    CHECK(length(targetOf(again) - target) < 0.5);

    // A click on the bulb does the same for the place clicked: the camera stays where it is and
    // turns to face it, so the place is then in the middle of the picture.
    for (const uc::Click& click : {uc::Click{0.25, 0.3, 16.0 / 9.0}, uc::Click{-0.2, -0.35, 16.0 / 9.0}, uc::Click{0.1, 0.0, 1.0}}) {
        CAPTURE(click.x);
        uc::Scene clicked = scene;
        REQUIRE(module.clicked(clicked, click));
        module.tidy(clicked);
        CHECK_FALSE(module.samePicture(scene, clicked));
        clicked.view = module.firstView(clicked);
        checkNear(eyeOf(clicked), eyeOf(scene), 1e-9);
        CHECK(std::fabs(clicked.view.x - scene.view.x) < 40.0);
        CHECK(clicked.view.x != scene.view.x);
        // The place is where that pixel's line of sight met the bulb...
        const uc::OrbitLens lens = uc::orbitLens(scene.view, {0.0, 0.0, 0.0}, click.aspect);
        const int wide = static_cast<int>(1000 * click.aspect), high = 1000;
        Vec origin, direction;
        sightOf(lens, wide, high, static_cast<int>((click.x + 1.0) * 0.5 * wide), static_cast<int>((1.0 - click.y) * 0.5 * high), origin,
                direction);
        const Hit seen = march(origin, direction, 8.0, 10, pixelAngleOf(1080.0));
        REQUIRE(seen.hit);
        CHECK(length(targetOf(clicked) - seen.at) < 0.01);
        // ...and it is now straight ahead, at the range the view's height says.
        const Hit ahead = march(eyeOf(clicked), outward(clicked.view.x, clicked.view.y) * -1.0, 8.0, 10, pixelAngleOf(1080.0));
        REQUIRE(ahead.hit);
        CHECK(length(ahead.at - targetOf(clicked)) < 1e-6);
        CHECK(viewAtRange(ahead.range) == doctest::Approx(clicked.view.height).epsilon(1e-6));
    }
    // A click on the empty space round the bulb does nothing.
    uc::Scene missed = scene;
    CHECK_FALSE(module.clicked(missed, uc::Click{-0.95, 0.9, 16.0 / 9.0}));
    CHECK(missed.params == scene.params);
    // A module to which a click means nothing says so.
    uc::Module* flat = bulb.registry.find("mandelbrot");
    REQUIRE(flat != nullptr);
    uc::Scene flatScene = flat->defaultScene();
    CHECK_FALSE(flat->clicked(flatScene, uc::Click{0.0, 0.0, 1.0}));

    // "Circle the whole bulb": back to the middle, from the side the camera is on.
    uc::Scene back = again;
    module.pressed(back, "whole");
    module.tidy(back);
    CHECK_FALSE(module.samePicture(again, back));
    CHECK(length(targetOf(back)) == 0.0);
    back.view = module.firstView(back);
    CHECK(back.view.x == again.view.x);
    CHECK(back.view.height == doctest::Approx(wholeView(8.0)));
    // (Where a button's picture starts is about the view, not the picture.)
    CHECK(module.samePicture(back, scene));

    // With nothing in the middle of the picture, the button leaves things as they are: a place
    // that is on the power 2's bulb and well outside the power 8's.
    uc::Scene empty = scene;
    empty.params["tx"] = 0.0;
    empty.params["ty"] = 0.0;
    empty.params["tz"] = -1.9;
    empty.view = {0.0, 0.0, 0.5};
    module.tidy(empty);
    uc::Scene pressed = empty;
    module.pressed(pressed, "circle");
    CHECK(pressed.params == empty.params);

    // Another power is another picture. The light, the shadows and the colouring are not: the view
    // glides between two places that differ only in those.
    uc::Scene other = scene;
    other.params["power"] = 7.0;
    CHECK_FALSE(module.samePicture(scene, other));
    other = scene;
    other.params["lightRound"] = 10.0;
    other.params["shadows"] = 0.0;
    other.params["colourBy"] = 1.0;
    other.params["goes"] = 20.0;
    CHECK(module.samePicture(scene, other));
    // "Circle the whole bulb" pressed while the middle is circled already is the same picture from
    // further off, which the shell glides to.
    uc::Scene nearer = scene;
    nearer.view.height = 0.9;
    nearer.view.x = 10.0;
    uc::Scene out = nearer;
    module.pressed(out, "whole");
    module.tidy(out);
    CHECK(module.samePicture(nearer, out));
    CHECK(module.firstView(out) != module.firstView(nearer));
    CHECK(module.firstView(out).x == 10.0);
    CHECK(module.firstView(out).height == doctest::Approx(wholeView(8.0)));

    // A click from nearly straight above, beyond the pole: the tilt stays short of straight down.
    uc::Scene above = scene;
    above.view = {30.0, 86.0, 2.6};
    REQUIRE(module.clicked(above, uc::Click{0.0, 0.25, 16.0 / 9.0}));
    module.tidy(above);
    above.view = module.firstView(above);
    CHECK(std::fabs(above.view.y) <= 89.0);
    CHECK(above.view.height > 0.0);
    CHECK(length(targetOf(above)) < reach(8.0));

    // The camera inside the bulb: the panel says so, and the card draws nothing but that.
    uc::Scene inside = scene;
    inside.view.height = 0.05;
    CHECK(module.readout(inside).lines.back().find("inside the bulb") != std::string::npos);
    std::vector<float> field;
    REQUIRE(module.renderField(bulb.context, inside, 32, 18, field, 1));
    for (float value : field) CHECK(value == 0.0f);

    // A scene of nonsense is put in order, and drawn.
    uc::Scene wild = scene;
    wild.params["power"] = std::nan("");
    wild.params["goes"] = 1e9;
    wild.params["tx"] = -1e30;
    wild.params["lightTilt"] = 1e9;
    wild.view.height = std::nan("");
    module.tidy(wild);
    CHECK(wild.param("power", 0.0) >= kLeastPower);
    CHECK(wild.param("goes", 0.0) <= kMostGoes);
    CHECK(wild.param("tx", 0.0) >= -3.0);
    CHECK(module.renderField(bulb.context, wild, 32, 18, field, 1));
}
