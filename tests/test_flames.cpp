// Fractal flames: the bends' sums, the moves, the dice, measuring a flame and making one up, and
// the picture the graphics card builds up against the same flame played on the processor.
#include "FieldCheck.h"
#include "Heavy.h"
#include "flames/Flame.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace uc::modules::flames;

namespace {

uc::Module* flamesModule(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("flames");
    REQUIRE(module != nullptr);
    return module;
}

// Three plain moves, each halving the plane towards a corner of a triangle: the chaos game's
// triangle, with corners at (0, 0), (1, 0) and (0, 1).
Flame triangle() {
    Flame flame;
    const double corners[3][2] = {{0.0, 0.0}, {1.0, 0.0}, {0.0, 1.0}};
    for (int i = 0; i < 3; ++i) {
        Move& move = flame.moves[i];
        move.a = move.d = 0.5;
        move.e = 0.5 * corners[i][0];
        move.f = 0.5 * corners[i][1];
        move.chance = 1.0;
        move.colour = i / 2.0;
    }
    return flame;
}

// A flame of three moves that shrink, turn and shift, each bent the same way: what one bend alone
// does to a plain shape.
Flame bentAllOver(int kind) {
    Flame flame;
    const double turns[3] = {25.0, 140.0, 260.0}, sizes[3] = {0.7, 0.6, 0.65};
    const double shifts[3][2] = {{0.6, 0.1}, {-0.5, 0.5}, {-0.1, -0.7}};
    for (int i = 0; i < 3; ++i) {
        Move& move = flame.moves[i];
        const double angle = turns[i] * kPi / 180.0;
        move.a = sizes[i] * std::cos(angle);
        move.b = -sizes[i] * std::sin(angle);
        move.c = sizes[i] * std::sin(angle);
        move.d = sizes[i] * std::cos(angle);
        move.e = shifts[i][0];
        move.f = shifts[i][1];
        move.chance = 1.0 - 0.2 * i;
        move.colour = i / 2.0;
        move.first = kind;
    }
    return flame;
}

void put(uc::Scene& scene, const Flame& flame) {
    for (int i = 0; i < kMostMoves; ++i) {
        const Move& move = flame.moves[i];
        const std::string m = "m" + std::to_string(i + 1);
        scene.params[m + "a"] = move.a;
        scene.params[m + "b"] = move.b;
        scene.params[m + "c"] = move.c;
        scene.params[m + "d"] = move.d;
        scene.params[m + "e"] = move.e;
        scene.params[m + "f"] = move.f;
        scene.params[m + "chance"] = move.chance;
        scene.params[m + "colour"] = move.colour;
        scene.params[m + "first"] = move.first;
        scene.params[m + "second"] = move.second;
        scene.params[m + "mix"] = move.mix;
    }
    scene.params["bend"] = flame.bend;
    scene.params["turn"] = flame.turn;
    scene.params["symmetry"] = flame.symmetry;
    scene.params["mirrored"] = flame.mirrored ? 1.0 : 0.0;
}

struct Bent {
    double x, y;
};
Bent bent(int kind, double x, double y, bool coin = false) {
    Bent to{};
    vary(kind, x, y, coin, to.x, to.y);
    return to;
}

}  // namespace

TEST_CASE("flames: each bend, at a point worked out by hand") {
    // The point (3, 4): 5 from the middle, and its angle (measured from the y axis, as flam3 does)
    // has a sine of 3/5 and a cosine of 4/5.
    const double theta = std::atan2(3.0, 4.0);
    const auto check = [](int kind, double x, double y) {
        CAPTURE(kind);
        const Bent to = bent(kind, 3.0, 4.0);
        CHECK(to.x == doctest::Approx(x).epsilon(1e-9));
        CHECK(to.y == doctest::Approx(y).epsilon(1e-9));
    };
    check(kLinear, 3.0, 4.0);
    check(kSinusoidal, std::sin(3.0), std::sin(4.0));
    check(kSpherical, 3.0 / 25.0, 4.0 / 25.0);
    check(kSwirl, 3.0 * std::sin(25.0) - 4.0 * std::cos(25.0), 3.0 * std::cos(25.0) + 4.0 * std::sin(25.0));
    check(kHorseshoe, -7.0 / 5.0, 24.0 / 5.0);
    check(kPolar, theta / kPi, 4.0);
    check(kHandkerchief, 5.0 * std::sin(theta + 5.0), 5.0 * std::cos(theta - 5.0));
    check(kHeart, 5.0 * std::sin(5.0 * theta), -5.0 * std::cos(5.0 * theta));
    check(kSpiral, (0.8 + std::sin(5.0)) / 5.0, (0.6 - std::cos(5.0)) / 5.0);
    check(kHyperbolic, 0.6 / 5.0, 0.8 * 5.0);
    check(kDiamond, 0.6 * std::cos(5.0), 0.8 * std::sin(5.0));
    check(kFisheye, 4.0 / 3.0, 1.0);
    check(kEyefish, 1.0, 4.0 / 3.0);
    check(kBubble, 3.0 / 7.25, 4.0 / 7.25);
    check(kCylinder, std::sin(3.0), 4.0);
    check(kTangent, std::sin(3.0) / std::cos(4.0), std::tan(4.0));
    check(kCross, 3.0 / 7.0, 4.0 / 7.0);
    check(kExponential, std::exp(2.0), 0.0);  // (the sine of four half-turns is nothing)
    check(kCosine, -std::cosh(4.0), 0.0);
    {
        const double n0 = std::sin(theta + 5.0), n1 = std::cos(theta - 5.0);
        check(kEx, 5.0 * (n0 * n0 * n0 + n1 * n1 * n1), 5.0 * (n0 * n0 * n0 - n1 * n1 * n1));
    }
    // The disc: 5 from the middle is five half-turns, where the sine is nothing and the cosine -1.
    const Bent disc = bent(kDisc, 3.0, 4.0);
    CHECK(std::fabs(disc.x) < 1e-12);
    CHECK(disc.y == doctest::Approx(-theta / kPi));
    // Bent: the left half is stretched to twice as wide, the lower half squashed to half as tall.
    CHECK(bent(kBent, -1.0, -2.0).x == -2.0);
    CHECK(bent(kBent, -1.0, -2.0).y == -1.0);
    CHECK(bent(kBent, 1.0, 2.0).x == 1.0);
    CHECK(bent(kBent, 1.0, 2.0).y == 2.0);
}

TEST_CASE("flames: what is known about the bends") {
    const double points[][2] = {{3.0, 4.0}, {-0.3, 0.8}, {0.45, -1.7}, {-2.2, -0.6}, {0.01, 0.02}};
    for (const auto& p : points) {
        const double x = p[0], y = p[1], r = std::hypot(x, y);
        CAPTURE(x);
        CAPTURE(y);
        // Spherical turns the plane inside out about the circle 1 from the middle: twice is back.
        const Bent out = bent(kSpherical, x, y), back = bent(kSpherical, out.x, out.y);
        CHECK(back.x == doctest::Approx(x).epsilon(1e-6));
        CHECK(back.y == doctest::Approx(y).epsilon(1e-6));
        CHECK(std::hypot(out.x, out.y) == doctest::Approx(1.0 / r).epsilon(1e-6));
        // The horseshoe, the swirl and the handkerchief's cousin the heart keep a point as far from
        // the middle as it was.
        CHECK(std::hypot(bent(kHorseshoe, x, y).x, bent(kHorseshoe, x, y).y) == doctest::Approx(r).epsilon(1e-6));
        CHECK(std::hypot(bent(kSwirl, x, y).x, bent(kSwirl, x, y).y) == doctest::Approx(r).epsilon(1e-9));
        CHECK(std::hypot(bent(kHeart, x, y).x, bent(kHeart, x, y).y) == doctest::Approx(r).epsilon(1e-9));
        // Julia is a square root: either answer, squared (as a complex number), gives the point
        // back with its x and y changed over, which is how flam3 measures its angles. The two
        // answers are opposite each other.
        for (bool coin : {false, true}) {
            const Bent root = bent(kJulia, x, y, coin);
            CHECK(root.x * root.x - root.y * root.y == doctest::Approx(y).epsilon(1e-9));
            CHECK(2.0 * root.x * root.y == doctest::Approx(x).epsilon(1e-9));
        }
        CHECK(bent(kJulia, x, y, true).x == doctest::Approx(-bent(kJulia, x, y, false).x));
        CHECK(bent(kJulia, x, y, true).y == doctest::Approx(-bent(kJulia, x, y, false).y));
        // The fisheye is the eyefish with x and y changed over; both pull the far plane in to
        // within 2 of the middle, as the bubble does, and the diamond and sinusoidal to within 1.
        CHECK(bent(kFisheye, x, y).x == bent(kEyefish, x, y).y);
        CHECK(bent(kFisheye, x, y).y == bent(kEyefish, x, y).x);
        CHECK(std::hypot(bent(kEyefish, x, y).x, bent(kEyefish, x, y).y) < 2.0);
        CHECK(std::hypot(bent(kBubble, x, y).x, bent(kBubble, x, y).y) <= 1.0 + 1e-12);
        CHECK(std::fabs(bent(kDiamond, x, y).x) <= 1.0);
        CHECK(std::fabs(bent(kSinusoidal, x, y).y) <= 1.0);
        // Polar lays the angle out from -1 to 1.
        CHECK(std::fabs(bent(kPolar, x, y).x) <= 1.0);
        CHECK(bent(kPolar, x, y).y == doctest::Approx(r - 1.0));
        // Only julia tosses the coin.
        for (int kind = 0; kind < kVariations; ++kind) {
            if (kind == kJulia) continue;
            CHECK(bent(kind, x, y, true).x == bent(kind, x, y, false).x);
            CHECK(bent(kind, x, y, true).y == bent(kind, x, y, false).y);
        }
    }
    // At the very middle nothing is divided by nothing: every bend gives a number.
    for (int kind = 0; kind < kVariations; ++kind) {
        CAPTURE(kind);
        const Bent to = bent(kind, 0.0, 0.0);
        CHECK(std::isfinite(to.x));
        CHECK(std::isfinite(to.y));
    }
    // Every bend has a name of its own.
    std::set<std::string> names;
    for (int kind = 0; kind < kVariations; ++kind) {
        CHECK(std::string(variationInfo(kind).name).size() > 1);
        CHECK(std::string(variationInfo(kind).inWords).size() > 1);
        names.insert(variationInfo(kind).name);
    }
    CHECK(names.size() == static_cast<size_t>(kVariations));
    CHECK(std::string(variationInfo(99).name) == variationInfo(kLinear).name);
}

TEST_CASE("flames: a move, worked out by hand") {
    Flame flame;
    Move& move = flame.moves[2];
    move.a = 0.5;
    move.b = -1.0;
    move.c = 0.25;
    move.d = 2.0;
    move.e = 3.0;
    move.f = -1.0;
    move.chance = 1.0;
    move.colour = 0.8;
    move.first = kSpherical;
    move.second = kLinear;
    // The plain part takes (2, 1) to (0.5 x 2 - 1 + 3, 0.25 x 2 + 2 - 1) = (3, 1.5).
    double x = 2.0, y = 1.0, colour = 0.2;
    flame.bend = 0.0;
    applyMove(flame, 2, false, x, y, colour);
    CHECK(x == doctest::Approx(3.0));
    CHECK(y == doctest::Approx(1.5));
    CHECK(colour == doctest::Approx(0.5));  // half-way from 0.2 to the move's 0.8
    // Bent all the way, spherical: (3, 1.5) / (9 + 2.25).
    x = 2.0, y = 1.0;
    flame.bend = 1.0;
    applyMove(flame, 2, false, x, y, colour);
    CHECK(x == doctest::Approx(3.0 / 11.25));
    CHECK(y == doctest::Approx(1.5 / 11.25));
    CHECK(colour == doctest::Approx(0.65));
    // A quarter of the second way (no bend at all) mixed in.
    x = 2.0, y = 1.0;
    move.mix = 0.25;
    applyMove(flame, 2, false, x, y, colour);
    CHECK(x == doctest::Approx(0.75 * 3.0 / 11.25 + 0.25 * 3.0));
    CHECK(y == doctest::Approx(0.75 * 1.5 / 11.25 + 0.25 * 1.5));
    // Half bent: half-way from the plain place to the bent one.
    x = 2.0, y = 1.0;
    move.mix = 0.0;
    flame.bend = 0.5;
    applyMove(flame, 2, false, x, y, colour);
    CHECK(x == doctest::Approx(0.5 * (3.0 + 3.0 / 11.25)));
    CHECK(y == doctest::Approx(0.5 * (1.5 + 1.5 / 11.25)));

    // The colour remembers the way the point came: the last move counts for half, the one before
    // for a quarter, and so on.
    Flame two = triangle();
    double c = 0.0;
    x = 0.3, y = 0.3;
    for (int go : {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 1})
        applyMove(two, go, false, x, y, c);
    CHECK(c == doctest::Approx(0.5 * 0.5 + 0.25 * 1.0));

    // Turning the flame turns every move's plain part: a quarter turn makes "leave it alone" into
    // "turn it a quarter".
    Flame turned;
    turned.moves[0].chance = 1.0;
    turned.moves[0].e = 0.3;
    turned.turn = 90.0;
    const Flame ready = readied(turned);
    CHECK(ready.moves[0].a == doctest::Approx(0.0).epsilon(1e-6));
    CHECK(ready.moves[0].b == doctest::Approx(-1.0));
    CHECK(ready.moves[0].c == doctest::Approx(1.0));
    CHECK(ready.moves[0].d == doctest::Approx(0.0).epsilon(1e-6));
    CHECK(ready.moves[0].e == static_cast<float>(0.3));
    CHECK(ready.turn == 0.0);
    // Readied twice is readied once: the numbers are floats already.
    CHECK(same(readied(ready), ready));
    CHECK_FALSE(same(ready, turned));
}

TEST_CASE("flames: the dice pick each move as often as its chance says") {
    Flame flame = triangle();
    flame.moves[0].chance = 0.5;
    flame.moves[1].chance = 0.0;  // never made: not in the flame
    flame.moves[2].chance = 1.5;
    flame.moves[4] = flame.moves[0];
    flame.moves[4].chance = 2.0;
    CHECK(moveCount(flame) == 3);
    // The chances are 0.5, 1.5 and 2 in 4: the first eighth of the throws, the next three, the last four.
    CHECK(choose(flame, 0.0) == 0);
    CHECK(choose(flame, 0.124) == 0);
    CHECK(choose(flame, 0.126) == 2);
    CHECK(choose(flame, 0.499) == 2);
    CHECK(choose(flame, 0.501) == 4);
    CHECK(choose(flame, 0.999999) == 4);
    Dice dice(3);
    Player player;
    int made[kMostMoves] = {};
    const int goes = 200000;
    const Flame ready = readied(flame);
    for (int i = 0; i < goes; ++i) {
        play(ready, player, dice);
        ++made[player.last];
    }
    CHECK(made[1] == 0);
    CHECK(made[3] == 0);
    CHECK(made[0] == doctest::Approx(goes / 8.0).epsilon(0.03));
    CHECK(made[2] == doctest::Approx(goes * 3.0 / 8.0).epsilon(0.02));
    CHECK(made[4] == doctest::Approx(goes / 2.0).epsilon(0.02));
    // Seeds next to each other give throws that have nothing to do with each other (not the same
    // throws a place further on, which is what an unmixed seed would give).
    Dice lower(21), upper(22);
    std::set<uint64_t> fromLower;
    for (int i = 0; i < 200; ++i) fromLower.insert(lower.bits());
    int shared = 0;
    for (int i = 0; i < 200; ++i) shared += fromLower.count(upper.bits()) > 0 ? 1 : 0;
    CHECK(shared == 0);

    // The dice: the same seed, the same throws; numbers from 0 up to 1, evenly.
    Dice one(11), other(11), another(12);
    double total = 0.0;
    bool differs = false;
    for (int i = 0; i < 100000; ++i) {
        const double thrown = one.next();
        CHECK(thrown == other.next());
        differs = differs || thrown != another.next();
        REQUIRE((thrown >= 0.0 && thrown < 1.0));
        total += thrown;
    }
    CHECK(differs);
    CHECK(total / 100000 == doctest::Approx(0.5).epsilon(0.01));
}

TEST_CASE("flames: with no bend it is the chaos game") {
    // Three moves that halve the plane towards the corners of a triangle make Sierpinski's
    // triangle, whatever bends the moves have, when none of the bend is used: nothing ever lands
    // in the middle triangle, the one between the middles of the three sides.
    Flame flame = triangle();
    flame.bend = 0.0;
    flame.moves[0].first = kSwirl;
    flame.moves[1].first = kJulia;
    flame.moves[2].first = kSpherical;
    flame.moves[2].second = kHeart;
    flame.moves[2].mix = 0.5;
    const Flame ready = readied(flame);
    Dice dice(5);
    Player player;
    for (int i = 0; i < 200; ++i) play(ready, player, dice);
    int inTheHole = 0, outside = 0, thirds[3] = {};
    const int goes = 300000;
    for (int i = 0; i < goes; ++i) {
        play(ready, player, dice);
        const double x = player.x, y = player.y;
        if (x < 0.5 - 1e-9 && y < 0.5 - 1e-9 && x + y > 0.5 + 1e-9) ++inTheHole;
        if (x < -1e-9 || y < -1e-9 || x + y > 1.0 + 1e-9) ++outside;
        ++thirds[x >= 0.5 ? 1 : (y >= 0.5 ? 2 : 0)];
    }
    CHECK(inTheHole == 0);
    CHECK(outside == 0);
    CHECK(player.lost == 0);
    // Each of its three half-size copies gets a third of the landings.
    for (int count : thirds) CHECK(count == doctest::Approx(goes / 3.0).epsilon(0.02));
    // The same flame bent all the way is something else.
    flame.bend = 1.0;
    const Flame bentReady = readied(flame);
    Player other;
    int strays = 0;
    for (int i = 0; i < 20000; ++i) {
        play(bentReady, other, dice);
        if (other.x < -1e-9 || other.y < -1e-9 || other.x + other.y > 1.0 + 1e-9) ++strays;
    }
    CHECK(strays > 1000);
}

TEST_CASE("flames: symmetry makes every arm alike, and the mirror both halves") {
    // By hand: a quarter turn takes (1, 0) to (0, 1); and the mirror puts a point across the y axis.
    Flame four;
    four.symmetry = 4;
    double x = 1.0, y = 0.0;
    applySymmetry(four, 1, false, x, y);
    CHECK(x == doctest::Approx(0.0).epsilon(1e-9));
    CHECK(y == doctest::Approx(1.0));
    applySymmetry(four, 4, true, x, y);  // four quarters is no turn, and there is no mirror
    CHECK(y == doctest::Approx(1.0));
    four.mirrored = true;
    x = 0.3, y = 0.7;
    applySymmetry(four, 0, true, x, y);
    CHECK(x == -0.3);
    CHECK(y == 0.7);
    applySymmetry(four, 0, false, x, y);
    CHECK(x == -0.3);

    // A lopsided flame, given three arms: each third of a turn round the middle gets a third of
    // the landings; mirrored as well, each sixth gets a sixth.
    for (bool mirrored : {false, true}) {
        CAPTURE(mirrored);
        Flame flame = bentAllOver(kSinusoidal);
        flame.symmetry = 3;
        flame.mirrored = mirrored;
        const Flame ready = readied(flame);
        Dice dice(9);
        Player player;
        for (int i = 0; i < 200; ++i) play(ready, player, dice);
        int sixths[6] = {};
        const int goes = 600000;
        for (int i = 0; i < goes; ++i) {
            play(ready, player, dice);
            // (Measured from the y axis, which is where the mirror is.)
            const double round = std::atan2(player.x, player.y) / (2.0 * kPi) + 0.5;
            ++sixths[std::min(static_cast<int>(round * 6.0), 5)];
        }
        // Sixths 0 and 5 are either side of the mirror, and so are 1 and 4, and 2 and 3; a third
        // of a turn takes each sixth to the next but one.
        for (int i = 0; i < 6; ++i) CHECK(sixths[i] == doctest::Approx(sixths[(i + 2) % 6]).epsilon(0.03));
        const int thirds[3] = {sixths[0] + sixths[1], sixths[2] + sixths[3], sixths[4] + sixths[5]};
        for (int count : thirds) CHECK(count == doctest::Approx(goes / 3.0).epsilon(0.02));
        if (mirrored) {
            CHECK(sixths[0] == doctest::Approx(sixths[5]).epsilon(0.03));
            CHECK(sixths[1] == doctest::Approx(sixths[4]).epsilon(0.03));
            CHECK(sixths[2] == doctest::Approx(sixths[3]).epsilon(0.03));
        } else {
            // (The flame itself is lopsided: without the mirror the halves of an arm differ.)
            CHECK(std::abs(sixths[0] - sixths[1]) > goes / 100);
        }
    }
}

TEST_CASE("flames: measuring a flame") {
    // The triangle: its box is the square from 0 to 1 (the furthest hundredth each way left out,
    // and a little room put back), a third of which it fills... less, in fact, being a fractal.
    Flame flame = triangle();
    flame.bend = 0.0;
    const Measured m = measure(flame);
    REQUIRE(m.finite);
    CHECK(m.left == doctest::Approx(0.0).epsilon(0.08));
    CHECK(m.right == doctest::Approx(1.0).epsilon(0.08));
    CHECK(m.bottom == doctest::Approx(0.0).epsilon(0.08));
    CHECK(m.top == doctest::Approx(1.0).epsilon(0.08));
    CHECK(m.fill > 0.15);
    CHECK(m.fill < 0.45);
    CHECK(m.lost == 0.0);
    CHECK(m.inside > 0.96);
    CHECK(m.busiest < 0.02);
    CHECK(areaOf(m) == doctest::Approx((m.right - m.left) * (m.top - m.bottom) * m.fill));
    CHECK(countedArea(m) == doctest::Approx(kExposure * areaOf(m)));
    CHECK_FALSE(worthLooking(m) == false);
    // The same flame measures the same.
    const Measured again = measure(flame);
    CHECK(again.left == m.left);
    CHECK(again.fill == m.fill);

    // A flame is measured the way the card plays it: many points, a few dozen goes each. For one
    // that settles that is as good as one point played for long. One that never settles has no
    // picture to measure, only how far its points have got: the triangle's moves with "bent", which
    // doubles what the move has just halved on the left, so that a point there wanders for ever.
    // One point played for long would say it is a hundred wide and more; the card's points, when
    // it begins to draw them, are within a few dozen.
    Flame wandering = triangle();
    for (int i = 0; i < 3; ++i) {
        Move& move = wandering.moves[i];
        move.e = 0.5 * std::cos((90.0 + 120.0 * i) * kPi / 180.0);  // (the triangle with its middle at 0)
        move.f = 0.5 * std::sin((90.0 + 120.0 * i) * kPi / 180.0);
        move.first = kBent;
    }
    const Measured wandered = measure(wandering);
    REQUIRE(wandered.finite);
    CHECK(wandered.right - wandered.left > 4.0);
    CHECK(wandered.right - wandered.left < 30.0);
    MESSAGE("a flame that never settles is measured " << wandered.right - wandered.left << " wide");

    // The whole round, for a flame kept turning: a box that holds the flame's own at ten turns in
    // twelve, at each edge, whatever the flame's turn is just now.
    Flame turned = openingFlame();
    const Measured round = measureRound(turned);
    REQUIRE(round.finite);
    turned.turn = 77.0;
    const Measured roundToo = measureRound(turned);
    CHECK(roundToo.left == round.left);
    CHECK(roundToo.top == round.top);
    CHECK(roundToo.fill == round.fill);
    int held[4] = {}, bigger = 0, smaller = 0;
    for (int i = 0; i < 12; ++i) {
        turned.turn = 30.0 * i;
        const Measured own = measure(turned);
        held[0] += own.left >= round.left ? 1 : 0;
        held[1] += own.right <= round.right ? 1 : 0;
        held[2] += own.bottom >= round.bottom ? 1 : 0;
        held[3] += own.top <= round.top ? 1 : 0;
        bigger += areaOf(own) >= areaOf(round) ? 1 : 0;
        smaller += areaOf(own) <= areaOf(round) ? 1 : 0;
    }
    for (int count : held) CHECK(count == 10);
    CHECK(bigger == 6);  // its area is the middle one of the twelve
    CHECK(smaller == 6);

    // Not worth looking at: no moves at all; a single move, which brings everything to one spot;
    // moves that double the plane, so that the point flies off however often it is put back; and
    // a strip too thin for a picture.
    CHECK_FALSE(measure(Flame{}).finite);
    CHECK_FALSE(worthLooking(measure(Flame{})));
    Flame spot;
    spot.moves[0].a = spot.moves[0].d = 0.5;
    spot.moves[0].chance = 1.0;
    spot.bend = 0.0;
    CHECK_FALSE(worthLooking(measure(spot)));
    Flame flying = triangle();
    flying.bend = 0.0;
    for (Move& move : flying.moves) move.a = move.d = 2.0;
    const Measured flown = measure(flying);
    CHECK(flown.lost > 0.01);
    CHECK_FALSE(worthLooking(flown));
    Flame strip = triangle();
    strip.bend = 0.0;
    for (Move& move : strip.moves) move.f = 0.0, move.e *= 2.0;  // all three along the x axis
    CHECK_FALSE(worthLooking(measure(strip)));
}

TEST_CASE("flames: Surprise me makes flames worth looking at, different each time, the same for the same turn") {
    std::set<std::string> seen;
    int bends[kVariations] = {};
    for (int turn = 1; turn <= 40; ++turn) {
        CAPTURE(turn);
        const Flame flame = surprise(turn);
        CHECK(worthLooking(measure(flame)));
        CHECK(same(flame, surprise(turn)));
        CHECK(moveCount(flame) >= 2);
        CHECK(moveCount(flame) <= 4);
        CHECK(flame.bend == 1.0);
        CHECK(flame.symmetry == 1);
        std::string key;
        for (const Move& move : flame.moves) {
            if (!(move.chance > 0.0)) continue;
            key += std::to_string(move.a) + "," + std::to_string(move.e) + "," + std::to_string(move.first) + ";";
            ++bends[move.first];
            // Every number is one a scene keeps exactly: three places, within the settings' ranges.
            for (double number : {move.a, move.b, move.c, move.d, move.e, move.f, move.chance, move.colour, move.mix}) {
                CHECK(std::fabs(number * 1000.0 - std::round(number * 1000.0)) < 1e-6);
                CHECK(std::fabs(number) <= 4.0);
            }
            CHECK(move.colour >= 0.0);
            CHECK(move.colour <= 1.0);
            CHECK(move.chance <= 1.0);
            CHECK(move.first != kLinear);
        }
        seen.insert(key);
    }
    CHECK(seen.size() == 40);
    // Between them they use a good many of the bends.
    int used = 0;
    for (int count : bends) used += count > 0 ? 1 : 0;
    CHECK(used >= 12);
    // The flame the module opens with is one of these in kind.
    CHECK(worthLooking(measure(openingFlame())));
}

TEST_CASE("flames: the picture the card builds up is the one the processor counts") {
    if (leftToAGraphicsCard()) return;
    // The card plays a million points at once with its own dice, in floats; here one point is
    // played a few million times by Flame.h, in doubles. No two such runs land in the same places
    // in the same order, but both fill in the same picture: the share of all the landings that
    // each part of it gets must agree, and so must the share that lands in the picture at all (a
    // flame has no edge: the view holds nearly all of it, not all).
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = flamesModule(registry);
    const int width = 64, height = 36;

    struct Case {
        std::string name;
        Flame flame;
    };
    std::vector<Case> cases;
    for (int kind = 0; kind < kVariations; ++kind) cases.push_back({std::string("all ") + variationInfo(kind).inWords, bentAllOver(kind)});
    cases.push_back({"the opening flame", openingFlame()});
    for (int turn : {2, 3, 5, 8}) cases.push_back({"surprise " + std::to_string(turn), surprise(turn)});
    Flame arms = surprise(4);
    arms.symmetry = 5;
    arms.mirrored = true;
    cases.push_back({"five arms, mirrored", arms});
    Flame halfBent = surprise(6);
    halfBent.bend = 0.5;
    halfBent.turn = 40.0;
    cases.push_back({"half bent, turned", halfBent});
    Flame plain = triangle();
    plain.bend = 0.0;
    cases.push_back({"the plain triangle", plain});

    for (const Case& c : cases) {
        CAPTURE(c.name);
        uc::Scene scene = module->defaultScene();
        put(scene, c.flame);
        module->tidy(scene);
        scene.view = module->openingView(scene);
        std::vector<float> field;
        REQUIRE(module->renderField(context, scene, width, height, field, 1));
        REQUIRE(field.size() == static_cast<size_t>(width) * height);

        const Flame ready = readied(c.flame);
        // The field is how busy each pixel is against an even spread over the area the flame is
        // counted over: so a pixel's share of all the landings is that, times the pixel's own
        // share of that area.
        const double pixel = scene.view.height / height;
        const double shareOfArea = pixel * pixel / countedArea(measure(ready));
        std::vector<double> counted(field.size(), 0.0);
        Dice dice(21);
        Player player;
        for (int i = 0; i < 200; ++i) play(ready, player, dice);
        const int goes = 3000000;
        double inside = 0.0;
        for (int i = 0; i < goes; ++i) {
            play(ready, player, dice);
            const uc::Point2D at = uc::pixelFromPlane(scene.view, width, height, player.x, player.y);
            const int px = static_cast<int>(std::floor(at.x)), py = static_cast<int>(std::floor(at.y));
            if (px < 0 || px >= width || py < 0 || py >= height) continue;
            counted[static_cast<size_t>(py) * width + px] += 1.0;
            inside += 1.0;
        }
        double apart = 0.0, busiest = 0.0, cardInside = 0.0;
        for (size_t i = 0; i < field.size(); ++i) {
            const double cardShare = field[i] * shareOfArea;
            apart += std::fabs(cardShare - counted[i] / goes);
            cardInside += cardShare;
            busiest = std::max(busiest, counted[i] / goes);
        }
        CAPTURE(apart);
        CAPTURE(cardInside);
        CHECK(apart < 0.03);                                  // the shares differ by under 3% of the whole, all told
        CHECK(std::fabs(cardInside - inside / goes) < 0.01);  // as many land in the picture
        CHECK(inside / goes > 0.9);                           // which holds nearly all of the flame
        // ...and is a picture, not everything in one pixel. ("Cross" comes nearest: its arms reach so
        // far that the view to hold them leaves half the flame in the middle pixel of so small a picture.)
        CHECK(busiest < 0.7);
        MESSAGE(c.name << ": shares apart by " << apart << " in all; in the picture " << cardInside << " against " << inside / goes);
    }
}

TEST_CASE("flames: the module's settings, its button and its views") {
    uc::ModuleRegistry registry;
    uc::Module* module = flamesModule(registry);
    CHECK(module->smoothsItself());
    CHECK_FALSE(module->coloursInBands());
    const uc::Scene scene = module->defaultScene();
    CHECK(module->viewKind(scene) == uc::ViewKind::Plane);
    CHECK(module->note(scene) == "flames");

    // The scene it opens with holds the opening flame, whole.
    const Flame& opening = openingFlame();
    CHECK(scene.param("m1a", 99.0) == opening.moves[0].a);
    CHECK(scene.param("m2f", 99.0) == opening.moves[1].f);
    CHECK(scene.param("m1first", 99.0) == opening.moves[0].first);
    CHECK(scene.param("m5chance", 99.0) == opening.moves[4].chance);
    CHECK(scene.param("bend", 0.0) == 1.0);

    // The opening view holds the flame's box, and not much more.
    const auto holds = [&](const uc::Scene& shown, const Flame& flame) {
        const Measured m = measure(flame);
        const uc::View2D view = module->openingView(shown);
        CHECK(view.y + view.height * 0.5 > m.top);
        CHECK(view.y - view.height * 0.5 < m.bottom);
        CHECK(view.x + view.height * 0.5 * 16.0 / 9.0 > m.right);
        CHECK(view.x - view.height * 0.5 * 16.0 / 9.0 < m.left);
        CHECK(view.height < std::max((m.top - m.bottom) * 1.6, (m.right - m.left) * 1.2));
    };
    holds(scene, opening);

    // Surprise me: another flame every press, the one the sums make for that press, shown whole.
    uc::Scene pressed = scene;
    pressed.params["bend"] = 0.3;
    pressed.params["turn"] = 77.0;
    pressed.params["move"] = 3.0;
    pressed.params["brightness"] = 2.0;
    module->pressed(pressed, "surprise");
    CHECK(pressed.param("made", 0.0) == 1.0);
    CHECK_FALSE(module->samePicture(scene, pressed));
    CHECK(pressed.param("bend", 0.0) == 1.0);
    CHECK(pressed.param("turn", 9.0) == 0.0);
    CHECK(pressed.param("brightness", 0.0) == 2.0);  // how it is shown is left alone
    uc::Scene expected = scene;
    put(expected, surprise(1));
    CHECK(module->samePicture(pressed, expected));
    holds(pressed, surprise(1));
    uc::Scene twice = pressed;
    module->pressed(twice, "surprise");
    CHECK(twice.param("made", 0.0) == 2.0);
    CHECK_FALSE(module->samePicture(pressed, twice));
    uc::Scene other = scene;
    module->pressed(other, "nothing of the kind");
    CHECK(module->samePicture(scene, other));

    // How it is shown does not make it another picture; anything of the flame's does.
    uc::Scene looks = scene;
    looks.params["brightness"] = 3.0;
    looks.params["colourBy"] = 1.0;
    looks.params["move"] = 2.0;
    looks.params["made"] = 40.0;
    looks.colour.palette = "Ember";
    CHECK(module->samePicture(scene, looks));
    for (const char* id : {"m1a", "m2e", "m1chance", "m1colour", "m1first", "bend", "turn", "symmetry", "mirrored"}) {
        CAPTURE(std::string(id));
        uc::Scene nudged = scene;
        nudged.params[id] = scene.param(id, 0.0) + (std::string(id) == "m1first" || std::string(id) == "symmetry" ? 1.0 : 0.05);
        if (std::string(id) == "bend") nudged.params[id] = 0.9;
        if (std::string(id) == "mirrored") nudged.params[id] = 1.0;
        CHECK_FALSE(module->samePicture(scene, nudged));
    }

    // Kept turning, the flame's clock is its Turn: six degrees a second, round and round. A flame
    // not kept turning stays as it is.
    uc::Scene turning = scene;
    module->later(turning, 10.0);
    CHECK(turning.params == scene.params);
    CHECK_FALSE(module->animate(turning, 0.02));
    turning.params["turning"] = 1.0;
    turning.params["turn"] = 350.0;
    module->later(turning, 5.0);
    CHECK(turning.param("turn", -1.0) == doctest::Approx(20.0));
    CHECK(module->animate(turning, 0.05));
    CHECK(turning.param("turn", -1.0) == doctest::Approx(20.3));
    CHECK(module->animate(turning, 30.0));  // (a long pause is not caught up with)
    CHECK(turning.param("turn", -1.0) == doctest::Approx(20.9));
    CHECK_FALSE(module->samePicture(scene, turning));

    // The readout says how many moves there are and what each is.
    const uc::Readout readout = module->readout(scene);
    REQUIRE(readout.lines.size() >= static_cast<size_t>(1 + moveCount(opening)));
    CHECK(readout.lines[0] == std::to_string(moveCount(opening)) + " moves.");
    CHECK(readout.lines[1].find("Move 1, ") == 0);
    CHECK(readout.lines[1].find(variationInfo(opening.moves[0].first).inWords) != std::string::npos);
    uc::Scene none = scene;
    for (int i = 1; i <= kMostMoves; ++i) none.params["m" + std::to_string(i) + "chance"] = 0.0;
    CHECK(module->readout(none).lines[0] == "No moves: nothing to draw.");

    // A scene file can say anything: the module still has a flame to play and a view to show it in.
    uc::Scene wild = scene;
    wild.params["m1a"] = std::nan("");
    wild.params["m2b"] = 1e30;
    wild.params["m3first"] = 99.0;
    wild.params["m3second"] = -5.0;
    wild.params["m1chance"] = -3.0;
    wild.params["symmetry"] = 1e9;
    wild.params["bend"] = -2.0;
    wild.params["turn"] = std::nan("");
    for (uc::Scene asked : {wild, none}) {
        for (bool tidied : {false, true}) {
            CAPTURE(tidied);
            if (tidied) module->tidy(asked);
            const uc::View2D view = module->openingView(asked);
            CHECK(std::isfinite(view.x));
            CHECK(std::isfinite(view.y));
            CHECK(std::isfinite(view.height));
            CHECK(view.height > 0.0);
            CHECK(module->samePicture(asked, asked));
            CHECK(module->readout(asked).lines.size() >= 1);
        }
    }

    // A taller picture has finer pixels, so it cannot be zoomed as far.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    CHECK(module->shortestView(context, scene, 1440) > 0.0);
    CHECK(module->shortestView(context, scene, 4961) > module->shortestView(context, scene, 1440) * 3.0);
    // ...and a flame with nothing in it still draws: an empty picture, not a failure. (Not the
    // first move played by itself, though it has no chance.)
    std::vector<float> field;
    none.view = module->openingView(none);
    REQUIRE(module->renderField(context, none, 32, 18, field, 1));
    double landed = 0.0;
    for (float v : field) landed += v;
    CHECK(landed == 0.0);

    // Kept turning, a flame has one opening view all the way round, which holds it for most of
    // the way: so the view does not wander as it turns. It is another view than the still flame's,
    // and ticking the box goes to it.
    uc::Scene round = scene;
    round.params["turning"] = 1.0;
    const uc::View2D held = module->openingView(round);
    int within = 0;
    for (int turn = 0; turn < 360; turn += 30) {
        round.params["turn"] = turn;
        const uc::View2D now = module->openingView(round);
        CHECK(now.x == held.x);
        CHECK(now.y == held.y);
        CHECK(now.height == held.height);
        uc::Scene still = round;
        still.params["turning"] = 0.0;
        const uc::View2D own = module->openingView(still);
        within += own.height <= held.height * 1.001 ? 1 : 0;
    }
    CHECK(within >= 9);  // the flame's own view is no bigger, at most turns
    CHECK(held.height > module->openingView(scene).height * 0.8);
    bool resets = false;
    for (const uc::ParamSpec& spec : module->params()) resets = resets || (spec.id == "turning" && spec.resetsView);
    CHECK(resets);
}

namespace {

// Three plain moves, no two alike and none that only shrinks (so that turning the flame is
// not the same as turning its triangles' corners about), with no corner of one triangle on
// a corner of another. The second is the triangle's second: it halves the plane towards (1, 0).
Flame threeUnlike() {
    Flame flame = triangle();
    Move& first = flame.moves[0];
    first.a = 0.6, first.b = -0.2, first.c = 0.3, first.d = 0.5, first.e = -0.4, first.f = 0.1;
    Move& third = flame.moves[2];
    third.a = 0.3, third.b = 0.4, third.c = -0.4, third.d = 0.3, third.e = 0.2, third.f = 0.7;
    return flame;
}

// The flame a scene holds, read as the module reads it (numbers in range are taken as they are).
Flame flameIn(const uc::Scene& scene) {
    Flame flame;
    for (int i = 0; i < kMostMoves; ++i) {
        const std::string m = "m" + std::to_string(i + 1);
        Move& move = flame.moves[i];
        move.a = scene.param(m + "a", 0.0), move.b = scene.param(m + "b", 0.0), move.c = scene.param(m + "c", 0.0);
        move.d = scene.param(m + "d", 0.0), move.e = scene.param(m + "e", 0.0), move.f = scene.param(m + "f", 0.0);
        move.chance = scene.param(m + "chance", 0.0);
        move.colour = scene.param(m + "colour", 0.0);
        move.first = static_cast<int>(scene.param(m + "first", 0.0));
        move.second = static_cast<int>(scene.param(m + "second", 0.0));
        move.mix = scene.param(m + "mix", 0.0);
    }
    flame.bend = 0.0;  // (the plain parts alone: where the triangles are)
    flame.turn = scene.param("turn", 0.0);
    return flame;
}

// Where the plain part of a scene's move `index` sends a point, as the flame is played.
std::pair<double, double> sentTo(const uc::Scene& scene, int index, double x, double y) {
    double colour = 0.0;
    applyMove(readied(flameIn(scene)), index, false, x, y, colour);
    return {x, y};
}

}  // namespace

TEST_CASE("flames: shaped by hand, each move a triangle to drag") {
    uc::ModuleRegistry registry;
    uc::Module* module = flamesModule(registry);
    uc::Scene scene = module->defaultScene();
    const auto number = [&](const char* id) { return scene.param(id, 99.0); };
    const auto linesOf = [&](const uc::Scene& shown) {
        uc::Traces traces;
        module->traces(shown, traces);
        return traces.lines;
    };
    // Every corner of every triangle is where the flame, as it is played, sends the corner of
    // the triangle they are copies of. (Asked of the flame's own sums, not of the module.)
    const auto cornersAreTheFlames = [&](const uc::Scene& shown, int moves) {
        const std::vector<uc::Handle> shownAt = module->handles(shown);
        REQUIRE(shownAt.size() == static_cast<size_t>(3 * moves));
        const double from[3][2] = {{0.0, 0.0}, {1.0, 0.0}, {0.0, 1.0}};
        for (int i = 0; i < moves; ++i) {
            for (int c = 0; c < 3; ++c) {
                CAPTURE(i);
                CAPTURE(c);
                const std::pair<double, double> to = sentTo(shown, i, from[c][0], from[c][1]);
                CHECK(shownAt[static_cast<size_t>(3 * i + c)].x == doctest::Approx(to.first).epsilon(1e-5));
                CHECK(shownAt[static_cast<size_t>(3 * i + c)].y == doctest::Approx(to.second).epsilon(1e-5));
            }
        }
    };

    // Nothing to take hold of until it is asked for, and nothing drawn over the picture.
    put(scene, threeUnlike());
    scene.view = {0.5, 0.5, 3.0};
    CHECK(module->handles(scene).empty());
    CHECK(linesOf(scene).empty());
    const uc::Scene plain = scene;
    module->handleMoved(scene, 3, 2.0, 1.0);
    CHECK(scene.params == plain.params);
    CHECK_FALSE(module->handleClicked(scene, 3));
    CHECK_FALSE(module->handleRemoved(scene, 3));
    module->pressed(scene, "add");
    CHECK(scene.params == plain.params);

    // Asked for: three corners a move, the first where the move puts (0, 0) and the lesser two
    // where it puts (1, 0) and (0, 1). The second move halves the plane towards (1, 0).
    scene.params["shaping"] = 1.0;
    CHECK(module->samePicture(plain, scene));
    std::vector<uc::Handle> corners = module->handles(scene);
    REQUIRE(corners.size() == 9);
    CHECK(corners[3].x == doctest::Approx(0.5));
    CHECK(corners[3].y == doctest::Approx(0.0));
    CHECK_FALSE(corners[3].minor);
    CHECK(corners[4].x == doctest::Approx(1.0));
    CHECK(corners[4].y == doctest::Approx(0.0));
    CHECK(corners[4].minor);
    CHECK(corners[5].x == doctest::Approx(0.5));
    CHECK(corners[5].y == doctest::Approx(0.5));
    CHECK(corners[5].minor);
    cornersAreTheFlames(scene, 3);
    // The triangles are drawn, the one whose settings are in the panel the boldest, and faintly
    // the one they are copies of.
    std::vector<uc::Trace> lines = linesOf(scene);
    REQUIRE(lines.size() == 4);
    CHECK(lines[0].strength < 0.5f);
    REQUIRE(lines[0].points.size() == 4);
    CHECK(lines[0].points[1].x == 1.0);
    CHECK(lines[0].points[2].y == 1.0);
    CHECK(lines[1].strength == 1.0f);
    CHECK(lines[2].strength < 1.0f);
    REQUIRE(lines[2].points.size() == 4);
    CHECK(lines[2].points[1].x == doctest::Approx(1.0));
    CHECK(lines[2].points[2].y == doctest::Approx(0.5));
    CHECK_FALSE(lines[2].fades);
    CHECK(module->readout(scene).lines.back().find("Each triangle is a move") == 0);

    // The first corner takes the whole triangle with it: the move's shift, and nothing else.
    module->handleMoved(scene, 3, 2.0, 1.0);
    CHECK(number("m2e") == doctest::Approx(2.0));
    CHECK(number("m2f") == doctest::Approx(1.0));
    CHECK(number("m2a") == doctest::Approx(0.5));
    CHECK(number("m2b") == doctest::Approx(0.0));
    CHECK(number("m2c") == doctest::Approx(0.0));
    CHECK(number("m2d") == doctest::Approx(0.5));
    CHECK_FALSE(module->samePicture(plain, scene));
    // A lesser corner reshapes it: where the move puts (1, 0), then where it puts (0, 1).
    module->handleMoved(scene, 4, 2.25, 1.75);
    CHECK(number("m2a") == doctest::Approx(0.25));
    CHECK(number("m2c") == doctest::Approx(0.75));
    CHECK(number("m2b") == doctest::Approx(0.0));
    CHECK(number("m2d") == doctest::Approx(0.5));
    module->handleMoved(scene, 5, 1.5, 1.25);
    CHECK(number("m2b") == doctest::Approx(-0.5));
    CHECK(number("m2d") == doctest::Approx(0.25));
    CHECK(number("m2a") == doctest::Approx(0.25));
    CHECK(number("m2e") == doctest::Approx(2.0));
    // The other moves, and everything else about this one, are as they were.
    for (const char* id : {"m1a", "m1e", "m3d", "m3f", "m2chance", "m2colour", "m2first", "m1chance", "bend", "turn"}) {
        CAPTURE(std::string(id));
        CHECK(number(id) == plain.param(id, -99.0));
    }
    cornersAreTheFlames(scene, 3);

    // A turned flame's triangles are the turned ones, as the picture is, and a corner dragged
    // lands where it was taken, the others staying put.
    for (const double turn : {90.0, 37.0, 200.0}) {
        CAPTURE(turn);
        scene = plain;
        scene.params["shaping"] = 1.0;
        scene.params["turn"] = turn;
        cornersAreTheFlames(scene, 3);
        corners = module->handles(scene);
        const std::pair<double, double> unturned = sentTo(plain, 0, 1.0, 0.0);
        CHECK(std::hypot(corners[1].x - unturned.first, corners[1].y - unturned.second) > 0.2);
        const uc::Handle first = corners[0], third = corners[2];
        module->handleMoved(scene, 1, 0.3, 0.45);
        corners = module->handles(scene);
        CHECK(corners[1].x == doctest::Approx(0.3));
        CHECK(corners[1].y == doctest::Approx(0.45));
        CHECK(corners[2].x == doctest::Approx(third.x));
        CHECK(corners[2].y == doctest::Approx(third.y));
        CHECK(corners[0].x == doctest::Approx(first.x));
        CHECK(corners[0].y == doctest::Approx(first.y));
        CHECK(number("turn") == turn);
        cornersAreTheFlames(scene, 3);
        module->handleMoved(scene, 8, -0.2, 1.4);   // the third move's third corner
        module->handleMoved(scene, 3, -0.7, -0.3);  // the second move, whole
        cornersAreTheFlames(scene, 3);
        // Held where it is, a corner changes nothing at all, however often the shell asks.
        const uc::Scene still = scene;
        corners = module->handles(scene);
        for (int frame = 0; frame < 20; ++frame)
            for (int which : {1, 8, 3})
                module->handleMoved(scene, which, corners[static_cast<size_t>(which)].x, corners[static_cast<size_t>(which)].y);
        CHECK(scene.params == still.params);
    }

    // Limits: a corner taken far off stops at the widest a scene may hold, and nonsense is ignored.
    scene = plain;
    scene.params["shaping"] = 1.0;
    module->handleMoved(scene, 0, 100.0, -100.0);
    CHECK(number("m1e") == doctest::Approx(4.0));
    CHECK(number("m1f") == doctest::Approx(-4.0));
    CHECK(std::fabs(number("m1e")) <= 4.0);
    CHECK(std::fabs(number("m1f")) <= 4.0);
    CHECK(number("m1a") == doctest::Approx(0.6));  // (its shape is as it was)
    CHECK(number("m1d") == doctest::Approx(0.5));
    module->handleMoved(scene, 7, 1e30, 0.0);
    CHECK(number("m3a") == 4.0);
    CHECK(number("m3c") == doctest::Approx(-0.7));
    const uc::Scene held = scene;
    module->handleMoved(scene, 4, std::nan(""), 0.0);
    module->handleMoved(scene, 9, 0.0, 0.0);
    module->handleMoved(scene, -1, 0.0, 0.0);
    CHECK(scene.params == held.params);
    // ...and in a turned flame, where the move's numbers mix its two sides, a corner stopped
    // at the limit does not move the other corner.
    scene = plain;
    scene.params["shaping"] = 1.0;
    scene.params["turn"] = 45.0;
    module->handleMoved(scene, 2, -100.0, 0.1);  // the first move's third corner, as far left as it goes
    corners = module->handles(scene);
    const uc::Handle leftmost = corners[2];
    CHECK(leftmost.x < -2.0);
    // Its second, taken right: with the third where it is there is no room that way at all
    // (one of the move's numbers is at its limit already), so it stays where it was across,
    // and goes up as it was taken. Taken left, it has a little room.
    const double across = corners[1].x;
    module->handleMoved(scene, 1, 100.0, 1.0);
    corners = module->handles(scene);
    CHECK(corners[2].x == doctest::Approx(leftmost.x));
    CHECK(corners[2].y == doctest::Approx(leftmost.y));
    CHECK(corners[1].x == doctest::Approx(across));
    CHECK(corners[1].y == doctest::Approx(1.0));
    module->handleMoved(scene, 1, -100.0, 1.0);
    corners = module->handles(scene);
    CHECK(corners[2].x == doctest::Approx(leftmost.x));
    CHECK(corners[1].x == doctest::Approx(-0.4 - 0.4 * std::sqrt(0.5)));
    for (const char* id : {"m1a", "m1b", "m1c", "m1d"}) CHECK(std::fabs(number(id)) <= 4.0);
    cornersAreTheFlames(scene, 3);

    // A lesser corner that lies on its triangle's first is shown a little way off (along its
    // side if it has one, to the right or upwards if not), by a share of the view's height.
    scene = plain;
    scene.params["shaping"] = 1.0;
    scene.params["m1a"] = 0.0, scene.params["m1c"] = 0.0;   // (1, 0) goes to the first corner itself
    scene.params["m1b"] = 0.0, scene.params["m1d"] = 1e-3;  // (0, 1) goes just above it
    corners = module->handles(scene);
    CHECK(corners[1].x == doctest::Approx(-0.4 + 0.022 * 3.0));
    CHECK(corners[1].y == doctest::Approx(0.1));
    CHECK(corners[2].x == doctest::Approx(-0.4));
    CHECK(corners[2].y == doctest::Approx(0.1 + 0.022 * 3.0));
    scene.view.height = 0.01;  // seen from close to, the second is clear of it and is where it is
    corners = module->handles(scene);
    CHECK(corners[2].y == doctest::Approx(0.1 + 1e-3));
    CHECK(corners[1].x == doctest::Approx(-0.4 + 0.022 * 0.01));
    // So is one that lies on another triangle's first corner, where triangles meet: back along
    // its own side. (The chaos game's triangle: the first move's lesser corners are the other
    // two moves' first corners.) Every corner then has a place of its own to be taken hold of.
    scene = plain;
    put(scene, triangle());
    scene.params["shaping"] = 1.0;
    corners = module->handles(scene);
    REQUIRE(corners.size() == 9);
    CHECK(corners[1].x == doctest::Approx(0.5 - 0.022 * 3.0));
    CHECK(corners[1].y == doctest::Approx(0.0));
    CHECK(corners[2].x == doctest::Approx(0.0));
    CHECK(corners[2].y == doctest::Approx(0.5 - 0.022 * 3.0));
    for (size_t i = 0; i < corners.size(); ++i)
        for (size_t j = i + 1; j < corners.size(); ++j) CHECK(std::hypot(corners[i].x - corners[j].x, corners[i].y - corners[j].y) > 0.03);
    module->handleMoved(scene, 1, 0.6, 0.2);  // dragged, it goes where it is taken
    CHECK(number("m1a") == doctest::Approx(0.6));
    CHECK(number("m1c") == doctest::Approx(0.2));

    // A click on a corner brings its move's settings into the panel.
    scene = plain;
    scene.params["shaping"] = 1.0;
    CHECK(module->handleClicked(scene, 7));
    CHECK(number("move") == 2.0);
    CHECK_FALSE(module->handleClicked(scene, 8));
    CHECK_FALSE(module->handleClicked(scene, 9));
    CHECK(module->samePicture(plain, scene));
    CHECK(linesOf(scene)[3].strength == 1.0f);
    CHECK(linesOf(scene)[1].strength < 1.0f);

    // A right-click takes the move out of the flame; the corners then belong to the moves left,
    // in order. The last move stays.
    CHECK(module->handleRemoved(scene, 1));
    CHECK(number("m1chance") == 0.0);
    corners = module->handles(scene);
    REQUIRE(corners.size() == 6);
    CHECK(corners[0].x == doctest::Approx(0.5));  // the second move's
    CHECK(module->readout(scene).lines[0] == "2 moves.");
    module->handleMoved(scene, 0, 0.75, 0.25);
    CHECK(number("m2e") == doctest::Approx(0.75));
    CHECK(number("m1e") == plain.param("m1e", -9.0));
    CHECK(module->handleRemoved(scene, 5));
    CHECK(number("m3chance") == 0.0);
    CHECK_FALSE(module->handleRemoved(scene, 0));
    CHECK(number("m2chance") == 1.0);
    CHECK(module->handles(scene).size() == 3);
    // (A chance too small for the card to hold is no chance: no triangle for a move never made.)
    scene.params["m4chance"] = 1e-60;
    CHECK(module->handles(scene).size() == 3);
    scene.params["m4chance"] = 0.0;

    // "Add a move" puts the first move that is out back in: a small upright triangle in the
    // middle of the view, straight, with the view left where it is. Five at most.
    scene.view = {2.0, -1.0, 2.0};
    uc::Scene before = scene;
    module->pressed(scene, "add");
    CHECK_FALSE(module->samePicture(before, scene));
    CHECK(number("m1chance") == doctest::Approx(1.0));
    CHECK(number("m1first") == 0.0);
    CHECK(number("m1mix") == 0.0);
    CHECK(number("move") == 0.0);
    CHECK(module->firstView(scene) == scene.view);
    corners = module->handles(scene);
    REQUIRE(corners.size() == 6);
    CHECK(corners[1].x - corners[0].x == doctest::Approx(0.5));  // a quarter of the view's height
    CHECK(corners[1].y == doctest::Approx(corners[0].y));
    CHECK(corners[2].y - corners[0].y == doctest::Approx(0.5));
    CHECK(corners[2].x == doctest::Approx(corners[0].x));
    CHECK((corners[0].x + corners[1].x + corners[2].x) / 3.0 == doctest::Approx(2.0));
    CHECK((corners[0].y + corners[1].y + corners[2].y) / 3.0 == doctest::Approx(-1.0));
    cornersAreTheFlames(scene, 2);
    // Pressed again with the view where it was, the next is not put on top of the last.
    module->pressed(scene, "add");
    corners = module->handles(scene);
    REQUIRE(corners.size() == 9);
    CHECK(std::hypot(corners[6].x - corners[0].x, corners[6].y - corners[0].y) > 0.1);
    CHECK(std::fabs(corners[6].x - 2.0) < 1.0);  // (but still in sight)
    module->pressed(scene, "add");
    module->pressed(scene, "add");
    corners = module->handles(scene);
    REQUIRE(corners.size() == 15);
    for (size_t i = 0; i < corners.size(); i += 3)
        for (size_t j = i + 3; j < corners.size(); j += 3)
            CHECK(std::hypot(corners[i].x - corners[j].x, corners[i].y - corners[j].y) > 0.05);
    CHECK(number("move") == 4.0);
    before = scene;
    module->pressed(scene, "add");
    CHECK(scene.params == before.params);
    // Seen from far off or close to, the added triangle is of a size that brings points together.
    for (const double height : {1e-6, 1e6}) {
        CAPTURE(height);
        uc::Scene distant = plain;
        distant.params["shaping"] = 1.0;
        distant.view = {0.0, 0.0, height};
        module->pressed(distant, "add");
        const double side = distant.param("m4a", 99.0);
        CHECK(side >= 0.02);
        CHECK(side <= 0.6);
        CHECK(distant.param("m4d", 99.0) == side);
    }
    // In a turned flame the added triangle is upright in the picture all the same.
    {
        uc::Scene turned = plain;
        turned.params["shaping"] = 1.0;
        turned.params["turn"] = 40.0;
        turned.view = {0.0, 0.0, 2.0};
        module->pressed(turned, "add");
        corners = module->handles(turned);
        REQUIRE(corners.size() == 12);
        CHECK(corners[10].x - corners[9].x == doctest::Approx(0.5));
        CHECK(corners[10].y == doctest::Approx(corners[9].y));
        CHECK(corners[11].y - corners[9].y == doctest::Approx(0.5));
        cornersAreTheFlames(turned, 4);
    }
    // With the view somewhere no move may be, the triangle is put as near as one may be, and
    // the view goes to the flame, where it can be found.
    {
        uc::Scene away = plain;
        away.params["shaping"] = 1.0;
        away.view = {30.0, -20.0, 2.0};
        module->pressed(away, "add");
        corners = module->handles(away);
        REQUIRE(corners.size() == 12);
        for (size_t i = 9; i < 12; ++i) {
            CHECK(std::fabs(corners[i].x) <= 4.0);
            CHECK(std::fabs(corners[i].y) <= 4.0);
        }
        CHECK(away.param("m4a", 0.0) == doctest::Approx(0.5));
        CHECK(module->firstView(away) == module->openingView(away));
        CHECK_FALSE(module->firstView(away) == away.view);
    }
    // Surprise me shows its flame whole again.
    module->pressed(scene, "surprise");
    CHECK(module->firstView(scene) == module->openingView(scene));
    CHECK(number("shaping") == 1.0);

    // While the flame is kept turning the triangles are put away, their button with them, the
    // panel says so, and the view is the turning flame's own whatever was kept before.
    uc::Scene turning = plain;
    turning.params["shaping"] = 1.0;
    turning.params["stay"] = 1.0;
    CHECK(module->firstView(turning) == turning.view);
    turning.params["turning"] = 1.0;
    CHECK(module->handles(turning).empty());
    CHECK(linesOf(turning).empty());
    CHECK(module->readout(turning).lines.back().find("put away") != std::string::npos);
    CHECK(module->firstView(turning) == module->openingView(turning));
    const uc::Scene asItTurns = turning;
    module->pressed(turning, "add");
    CHECK(turning.params == asItTurns.params);
    bool found = false;
    for (const uc::ParamSpec& spec : module->params()) {
        if (spec.id != "add") continue;
        found = true;
        CHECK(spec.showWith == "shaping");
        CHECK(spec.showAlso == "turning");
        CHECK(spec.showAlsoValue == 0.0);
    }
    CHECK(found);
}

TEST_CASE("flames: shaped by hand, the view does not go after a flame sent flying") {
    uc::ModuleRegistry registry;
    uc::Module* module = flamesModule(registry);
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::Scene scene = module->defaultScene();
    put(scene, threeUnlike());
    scene.view = {0.5, 0.5, 3.0};

    // The opening view of a flame being shaped holds its triangles, and the one they are
    // copies of, as well as its picture.
    scene.params["shaping"] = 1.0;
    const auto holds = [&](const uc::Scene& shown) {
        const uc::View2D view = module->openingView(shown);
        std::vector<uc::Handle> points = module->handles(shown);
        points.push_back({0.0, 0.0}), points.push_back({1.0, 0.0}), points.push_back({0.0, 1.0});
        for (const uc::Handle& at : points) {
            if (std::fabs(at.x) > 10.0 || std::fabs(at.y) > 10.0) continue;  // (no further than it reaches)
            CHECK(std::fabs(at.x - view.x) <= view.height * 0.5 * 16.0 / 9.0);
            CHECK(std::fabs(at.y - view.y) <= view.height * 0.5);
        }
    };
    holds(scene);
    module->handleMoved(scene, 3, 3.0, -2.5);  // a triangle dragged well away from the picture
    holds(scene);

    // One move left, which brings everything to a point: the view may still be as far out as
    // it was, and need not come in to the point.
    uc::Scene one = scene;
    REQUIRE(module->handleRemoved(one, 0));
    REQUIRE(module->handleRemoved(one, 0));
    CHECK(module->openingView(one).height >= 1.2);

    // A move made larger than the plane it works on sends the points flying, further every go.
    // Not shaped by hand, the view would open on wherever they have got to; shaped, it opens
    // no wider than the reach it is given, and can still be as close as it was.
    uc::Scene flying = scene;
    flying.params["m1chance"] = 0.0;
    flying.params["m3chance"] = 0.0;
    module->handleMoved(flying, 1, 3.0 + 3.5, -2.5);  // the move left: its side 3.5 times as long
    CHECK(flying.param("m2a", 0.0) == doctest::Approx(3.5));
    uc::Scene unshaped = flying;
    unshaped.params["shaping"] = 0.0;
    CHECK(module->openingView(unshaped).height > 1000.0);
    CHECK(module->openingView(flying).height < 40.0);
    CHECK(module->shortestView(context, unshaped, 900) > 3.0);
    CHECK(module->shortestView(context, flying, 900) < 0.5);
    holds(flying);
}

TEST_CASE("flames: the wheel over a corner makes its triangle larger or smaller, and with Shift turns it") {
    uc::ModuleRegistry registry;
    uc::Module* module = flamesModule(registry);
    uc::Scene scene = module->defaultScene();
    put(scene, threeUnlike());
    scene.view = {0.5, 0.5, 3.0};
    // The triangle of move `index` as the flame plays it: where it sends (0, 0), (1, 0), (0, 1).
    struct Corners {
        double x[3], y[3];
    };
    const auto triangleIn = [](const uc::Scene& shown, int index) {
        Corners t;
        const double from[3][2] = {{0.0, 0.0}, {1.0, 0.0}, {0.0, 1.0}};
        for (int c = 0; c < 3; ++c) {
            const std::pair<double, double> to = sentTo(shown, index, from[c][0], from[c][1]);
            t.x[c] = to.first;
            t.y[c] = to.second;
        }
        return t;
    };

    // With the triangles away the wheel is the view's.
    CHECK_FALSE(module->handleRolled(scene, 4, 1.0, false));
    scene.params["shaping"] = 1.0;
    const uc::Scene before = scene;

    // Two notches forward over any corner of the second move: its sides are 1.08 x 1.08 as
    // long, from the same first corner and the same way. Nothing else in the flame changes.
    for (const int corner : {3, 4, 5}) {
        CAPTURE(corner);
        scene = before;
        REQUIRE(module->handleRolled(scene, corner, 2.0, false));
        const Corners was = triangleIn(before, 1), now = triangleIn(scene, 1);
        CHECK(now.x[0] == doctest::Approx(was.x[0]));
        CHECK(now.y[0] == doctest::Approx(was.y[0]));
        for (int c = 1; c < 3; ++c) {
            CHECK(now.x[c] - now.x[0] == doctest::Approx((was.x[c] - was.x[0]) * 1.08 * 1.08).epsilon(1e-5));
            CHECK(now.y[c] - now.y[0] == doctest::Approx((was.y[c] - was.y[0]) * 1.08 * 1.08).epsilon(1e-5));
        }
        for (const char* id : {"m1a", "m1e", "m3d", "m3f", "m2chance", "m2colour", "m2first", "m2e", "m2f", "bend", "turn", "move"})
            CHECK(scene.param(id, -99.0) == before.param(id, -99.0));
        CHECK_FALSE(module->samePicture(before, scene));
        // ...and two notches back puts it as it was.
        REQUIRE(module->handleRolled(scene, corner, -2.0, false));
        CHECK(scene.param("m2a", 0.0) == doctest::Approx(before.param("m2a", 9.0)));
        CHECK(scene.param("m2d", 0.0) == doctest::Approx(before.param("m2d", 9.0)));
    }

    // With Shift, eighteen notches are a quarter turn anticlockwise about the first corner.
    scene = before;
    REQUIRE(module->handleRolled(scene, 3, 18.0, true));
    {
        const Corners was = triangleIn(before, 1), now = triangleIn(scene, 1);
        CHECK(now.x[0] == doctest::Approx(was.x[0]));
        CHECK(now.y[0] == doctest::Approx(was.y[0]));
        for (int c = 1; c < 3; ++c) {
            CHECK(now.x[c] - now.x[0] == doctest::Approx(-(was.y[c] - was.y[0])).epsilon(1e-5));
            CHECK(now.y[c] - now.y[0] == doctest::Approx(was.x[c] - was.x[0]).epsilon(1e-5));
        }
    }
    REQUIRE(module->handleRolled(scene, 3, -18.0, true));
    CHECK(scene.param("m2a", 0.0) == doctest::Approx(before.param("m2a", 9.0)));
    CHECK(scene.param("m2b", 9.0) == doctest::Approx(before.param("m2b", 0.0)));

    // In a turned flame, the triangle in the picture is what grows and turns.
    for (const double turn : {37.0, 200.0}) {
        CAPTURE(turn);
        uc::Scene turned = before;
        turned.params["turn"] = turn;
        const Corners was = triangleIn(turned, 0);
        REQUIRE(module->handleRolled(turned, 1, 1.0, false));
        REQUIRE(module->handleRolled(turned, 2, 18.0, true));
        const Corners now = triangleIn(turned, 0);
        CHECK(now.x[0] == doctest::Approx(was.x[0]).epsilon(1e-5));
        for (int c = 1; c < 3; ++c) {
            CHECK(now.x[c] - now.x[0] == doctest::Approx(-(was.y[c] - was.y[0]) * 1.08).epsilon(1e-4));
            CHECK(now.y[c] - now.y[0] == doctest::Approx((was.x[c] - was.x[0]) * 1.08).epsilon(1e-4));
        }
    }

    // Limits. Rolled forward for ever, the triangle stops growing while its numbers are still
    // ones a scene may hold, and keeps its shape; rolled back for ever, it stops while it can
    // still be seen and taken hold of. The wheel stays the triangle's all the while.
    scene = before;
    const Corners shape = triangleIn(before, 0);
    const double leaning =
        std::atan2(shape.y[2] - shape.y[0], shape.x[2] - shape.x[0]) - std::atan2(shape.y[1] - shape.y[0], shape.x[1] - shape.x[0]);
    const double sides =
        std::hypot(shape.x[2] - shape.x[0], shape.y[2] - shape.y[0]) / std::hypot(shape.x[1] - shape.x[0], shape.y[1] - shape.y[0]);
    for (int i = 0; i < 200; ++i) CHECK(module->handleRolled(scene, 0, 1.0, false));
    for (const char* id : {"m1a", "m1b", "m1c", "m1d"}) CHECK(std::fabs(scene.param(id, 99.0)) <= 4.0);
    Corners grown = triangleIn(scene, 0);
    CHECK(std::hypot(grown.x[1] - grown.x[0], grown.y[1] - grown.y[0]) > 2.0);
    const auto sameShape = [&](const Corners& t) {
        const double lean = std::atan2(t.y[2] - t.y[0], t.x[2] - t.x[0]) - std::atan2(t.y[1] - t.y[0], t.x[1] - t.x[0]);
        CHECK(std::remainder(lean - leaning, 2.0 * kPi) == doctest::Approx(0.0).epsilon(1e-4));
        CHECK(std::hypot(t.x[2] - t.x[0], t.y[2] - t.y[0]) / std::hypot(t.x[1] - t.x[0], t.y[1] - t.y[0]) ==
              doctest::Approx(sides).epsilon(1e-3));
    };
    sameShape(grown);
    for (int i = 0; i < 600; ++i) CHECK(module->handleRolled(scene, 0, -1.0, false));
    const Corners shrunk = triangleIn(scene, 0);
    const double longer = std::max(std::hypot(shrunk.x[1] - shrunk.x[0], shrunk.y[1] - shrunk.y[0]),
                                   std::hypot(shrunk.x[2] - shrunk.x[0], shrunk.y[2] - shrunk.y[0]));
    CHECK(longer >= 0.01 * 0.999);
    CHECK(longer < 0.012);
    sameShape(shrunk);
    for (int i = 0; i < 100; ++i) CHECK(module->handleRolled(scene, 0, 7.0, true));
    sameShape(triangleIn(scene, 0));

    // A turn can be out of bounds too: a long side lying corner to corner of what a scene may
    // hold has no room to lie flat. Such a turn is refused, the triangle left as it was and the
    // wheel still its own; a turn that fits is made.
    scene = before;
    scene.params["m1a"] = 3.5, scene.params["m1c"] = 3.5, scene.params["m1b"] = -0.5, scene.params["m1d"] = 0.5;
    scene.params["m1e"] = 0.0, scene.params["m1f"] = 0.0;
    module->tidy(scene);
    const uc::Scene diagonal = scene;
    CHECK(module->handleRolled(scene, 0, 9.0, true));
    CHECK(scene.params == diagonal.params);
    CHECK(module->handleRolled(scene, 0, 18.0, true));
    CHECK(scene.param("m1a", 9.0) == doctest::Approx(-3.5).epsilon(1e-6));
    CHECK(scene.param("m1c", 9.0) == doctest::Approx(3.5).epsilon(1e-6));

    // Nonsense is not the triangle's, nor is a corner there is not; and while the flame is kept
    // turning the triangles are away.
    scene = before;
    CHECK_FALSE(module->handleRolled(scene, 9, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, -1, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, 0, std::nan(""), false));
    CHECK(scene.params == before.params);
    scene.params["turning"] = 1.0;
    CHECK_FALSE(module->handleRolled(scene, 0, 1.0, false));
}
