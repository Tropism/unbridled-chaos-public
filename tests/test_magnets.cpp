// Magnets and a pendulum: the sums, the lie of the land they find, when a bob counts as caught, and
// the picture the graphics card draws against the same thing worked out on the processor.
#include "FieldCheck.h"
#include "magnets/Bobs.h"
#include "magnets/Pendulum.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

using namespace uc::modules::magnets;

namespace {

const double kTurn = 6.283185307179586;

struct Setting {
    const char* name;
    int ring;
    double pull, middle, height, spring, friction;
};

// The settings as they come, each slider's ends, and a few awkward mixtures.
const Setting kSettings[] = {
    {"as it opens", 3, 1.0, 0.0, 0.3, 0.5, 0.2},
    {"two magnets", 2, 1.0, 0.0, 0.3, 0.5, 0.2},
    {"six magnets", 6, 1.0, 0.0, 0.3, 0.5, 0.2},
    {"a magnet in the middle that pulls", 3, 1.0, 1.0, 0.3, 0.5, 0.2},
    {"a magnet in the middle that pushes", 3, 1.0, -1.0, 0.3, 0.5, 0.2},
    {"low over the magnets", 3, 1.0, 0.0, 0.15, 0.5, 0.2},
    {"high over the magnets", 3, 1.0, 0.0, 1.0, 0.5, 0.2},
    {"weak magnets", 3, 0.25, 0.0, 0.3, 0.5, 0.2},
    {"strong magnets", 4, 3.0, 0.0, 0.3, 0.5, 0.2},
    {"little gravity", 5, 1.0, -1.0, 0.2, 0.1, 0.1},
    {"much gravity and friction", 2, 1.0, 0.0, 0.3, 2.0, 1.0},
    {"little friction", 3, 1.0, 0.0, 0.3, 0.5, 0.05},
    {"everything at once", 6, 3.0, 3.0, 0.15, 0.1, 0.05},
};

Table tableOf(const Setting& s) {
    return tableFor(s.ring, s.pull, s.middle, s.height, s.spring, s.friction);
}

// A bob carried on until it has all but stopped.
Bob stopped(const Table& table, const Plan& plan, Bob bob) {
    for (int k = 0; k < 600000; ++k) {
        stepBob(table, bob, plan.dt);
        if (bob.vx * bob.vx + bob.vy * bob.vy + (bob.ax * bob.ax + bob.ay * bob.ay) * 0.01 < 1e-9) break;
    }
    return bob;
}

uc::Module* magnetsModule(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("magnets");
    REQUIRE(module != nullptr);
    return module;
}

int groupOf(double value) {
    return static_cast<int>(std::floor(value / kGroup));
}

}  // namespace

TEST_CASE("magnets: the pull on the bob, worked out by hand") {
    // One magnet of pull 2 at (1, 0), the bob half a unit above the table, gravity 0.5.
    Table table;
    table.magnets[0] = {1.0, 0.0, 2.0};
    table.count = 1;
    table.height = 0.5;
    table.spring = 0.5;
    double ax = 0.0, ay = 0.0, hill = 0.0;
    // At the middle: a unit from the magnet along the table, so sqrt(1.25) from it in space.
    pullAt(table, 0.0, 0.0, ax, ay, hill);
    CHECK(ax ==
          doctest::Approx(2.0 / std::pow(1.25, 1.5)));  // towards the magnet, as the inverse square, times how level the line to it is
    CHECK(ax == doctest::Approx(1.431083506));
    CHECK(ay == 0.0);
    CHECK(hill == doctest::Approx(-2.0 / std::sqrt(1.25)));
    // Off to one side: gravity pulls back to the middle as well.
    pullAt(table, 0.5, 0.25, ax, ay, hill);
    const double d3 = std::pow(0.25 + 0.0625 + 0.25, 1.5);
    CHECK(ax == doctest::Approx(-0.25 + 2.0 * 0.5 / d3));
    CHECK(ay == doctest::Approx(-0.125 - 2.0 * 0.25 / d3));
    CHECK(hill == doctest::Approx(0.25 * (0.25 + 0.0625) - 2.0 / std::sqrt(0.5625)));
    // A magnet that pushes does the opposite.
    table.magnets[0].pull = -2.0;
    table.spring = 0.0;
    pullAt(table, 0.0, 0.0, ax, ay, hill);
    CHECK(ax == doctest::Approx(-1.431083506));
    CHECK(hill > 0.0);
}

TEST_CASE("magnets: the pull is straight downhill, and the slope's own changes are the slope's") {
    for (const Setting& s : kSettings) {
        CAPTURE(s.name);
        const Table table = tableOf(s);
        std::mt19937 dice(3);
        std::uniform_real_distribution<double> place(-2.0, 2.0);
        for (int i = 0; i < 20; ++i) {
            const double x = place(dice), y = place(dice), e = 1e-5;
            double ax, ay, hill, a2, b2, east, west, north, south;
            pullAt(table, x, y, ax, ay, hill);
            pullAt(table, x + e, y, a2, b2, east);
            pullAt(table, x - e, y, a2, b2, west);
            pullAt(table, x, y + e, a2, b2, north);
            pullAt(table, x, y - e, a2, b2, south);
            const double scale = 1.0 + std::fabs(ax) + std::fabs(ay);
            CHECK(std::fabs(-(east - west) / (2.0 * e) - ax) < 1e-5 * scale);
            CHECK(std::fabs(-(north - south) / (2.0 * e) - ay) < 1e-5 * scale);

            double gx, gy, hxx, hxy, hyy, gx2, gy2, gx0, gy0, unused[3];
            slopeAt(table, x, y, gx, gy, hxx, hxy, hyy);
            CHECK(gx == doctest::Approx(-ax).epsilon(1e-9));
            CHECK(gy == doctest::Approx(-ay).epsilon(1e-9));
            slopeAt(table, x + e, y, gx2, gy2, unused[0], unused[1], unused[2]);
            slopeAt(table, x - e, y, gx0, gy0, unused[0], unused[1], unused[2]);
            const double curve = 1.0 + std::fabs(hxx) + std::fabs(hxy) + std::fabs(hyy);
            CHECK(std::fabs((gx2 - gx0) / (2.0 * e) - hxx) < 1e-4 * curve);
            CHECK(std::fabs((gy2 - gy0) / (2.0 * e) - hxy) < 1e-4 * curve);
            slopeAt(table, x, y + e, gx2, gy2, unused[0], unused[1], unused[2]);
            slopeAt(table, x, y - e, gx0, gy0, unused[0], unused[1], unused[2]);
            CHECK(std::fabs((gy2 - gy0) / (2.0 * e) - hyy) < 1e-4 * curve);
        }
    }
}

TEST_CASE("magnets: without friction the bob keeps its energy, and with it only ever loses it") {
    for (const Setting& s : kSettings) {
        CAPTURE(s.name);
        Table table = tableOf(s);
        const Plan plan = planFor(table);
        // Without friction: the energy after two thousand steps is what it was, to a part in a thousand
        // of the swing's size.
        Table smooth = table;
        smooth.friction = 0.0;
        Bob bob = bobAt(smooth, 1.7, 0.6);
        const double start = energyOf(bob);
        double lowest = bob.hill, wandered = 0.0;
        for (int i = 0; i < 2000; ++i) {
            stepBob(smooth, bob, plan.dt);
            lowest = std::min(lowest, bob.hill);
            wandered = std::max(wandered, std::fabs(energyOf(bob) - start));
        }
        CHECK(wandered < 2e-3 * (start - lowest));
        // With it: down, and never up by more than the step's own error.
        bob = bobAt(table, 1.7, 0.6);
        double before = energyOf(bob);
        for (int i = 0; i < 2000; ++i) {
            stepBob(table, bob, plan.dt);
            const double now = energyOf(bob);
            CHECK(now < before + 2e-4 * (start - lowest));
            before = now;
        }
        CHECK(before < start);
    }
}

TEST_CASE("magnets: halving the step quarters the error") {
    const Table table = tableOf(kSettings[0]);
    const auto after = [&](double dt, int steps) {
        Bob bob = bobAt(table, 1.4, -0.8);
        for (int i = 0; i < steps; ++i) stepBob(table, bob, dt);
        return bob;
    };
    const Bob truth = after(0.0005, 8000), coarse = after(0.016, 250), fine = after(0.008, 500);
    const double coarseError = std::hypot(coarse.x - truth.x, coarse.y - truth.y),
                 fineError = std::hypot(fine.x - truth.x, fine.y - truth.y);
    CHECK(coarseError < 0.02);
    CHECK(coarseError / fineError > 3.0);
    CHECK(coarseError / fineError < 5.0);
}

TEST_CASE("magnets: every level place of the hill is found") {
    for (const Setting& s : kSettings) {
        CAPTURE(s.name);
        const Table table = tableOf(s);
        const std::vector<Level> levels = levelPlaces(table);
        // Hollows and tops together are one more than the passes: a missed one would break the count.
        CHECK(countsAddUp(levels));
        int hollows = 0;
        for (const Level& level : levels) {
            double gx, gy, hxx, hxy, hyy;
            slopeAt(table, level.x, level.y, gx, gy, hxx, hxy, hyy);
            CHECK(std::hypot(gx, gy) < 1e-9);
            if (level.kind == Level::Hollow) ++hollows;
            // The table looks the same turned by one magnet's place round the ring: so do its level places.
            const double turn = kTurn / s.ring, tx = level.x * std::cos(turn) - level.y * std::sin(turn),
                         ty = level.x * std::sin(turn) + level.y * std::cos(turn);
            bool matched = false;
            for (const Level& other : levels)
                if (std::hypot(other.x - tx, other.y - ty) < 1e-6 && other.kind == level.kind) matched = true;
            CHECK(matched);
        }
        // The same hollows as a plain search of a fine grid finds: places lower than all their neighbours.
        // (The grid sits askew of the table's mirror lines, or two of its places either side of one
        // would be equally low and neither the lowest.)
        const int side = 500;
        const double half = 3.0, cell = 2.0 * half / side, askewX = 0.0037, askewY = 0.0019;
        std::vector<double> hill(static_cast<size_t>(side) * side);
        for (int j = 0; j < side; ++j)
            for (int i = 0; i < side; ++i) {
                double ax, ay;
                pullAt(table, -half + (i + 0.5) * cell + askewX, -half + (j + 0.5) * cell + askewY, ax, ay,
                       hill[static_cast<size_t>(j) * side + i]);
            }
        int lowPlaces = 0;
        for (int j = 1; j + 1 < side; ++j)
            for (int i = 1; i + 1 < side; ++i) {
                const double here = hill[static_cast<size_t>(j) * side + i];
                bool lowest = true;
                for (int dj = -1; dj <= 1; ++dj)
                    for (int di = -1; di <= 1; ++di)
                        if ((di != 0 || dj != 0) && hill[static_cast<size_t>(j + dj) * side + (i + di)] <= here) lowest = false;
                if (lowest) ++lowPlaces;
            }
        CHECK(hollows == lowPlaces);
    }
}

TEST_CASE("magnets: where a bob can come to rest") {
    // Three magnets: a hollow by each, in the magnets' order, each with a rim between its bottom and
    // the pass out of it.
    const Table table = tableOf(kSettings[0]);
    const Plan plan = planFor(table);
    REQUIRE(plan.restCount == 3);
    for (int i = 0; i < 3; ++i) {
        CAPTURE(i);
        const Rest& rest = plan.rests[i];
        CHECK(rest.magnet == i);
        CHECK(std::hypot(rest.x - table.magnets[i].x, rest.y - table.magnets[i].y) < 0.1);
        // A little nearer the middle than the magnet itself: gravity pulls it in.
        CHECK(std::hypot(rest.x, rest.y) < 1.0);
        CHECK(rest.rim > rest.hill);
        CHECK(rest.rim <= plan.highestRim);
        CHECK(rest.reach > 0.2);
        CHECK(rest.reach < 1.0);
        // A bob lying there is caught there, at once.
        CHECK(caughtBy(plan, rest.x, rest.y, rest.hill) == i);
        const Fate fate = follow(table, plan, rest.x, rest.y);
        CHECK(fate.caught);
        CHECK(fate.rest == i);
        CHECK(fate.time == 0.0);
        CHECK(fieldValue(table, plan, rest.x, rest.y) == i * kGroup);
    }
    // Plenty of energy, or far from every hollow: caught by nothing.
    CHECK(caughtBy(plan, plan.rests[0].x, plan.rests[0].y, plan.highestRim + 0.1) == -1);
    CHECK(caughtBy(plan, 0.0, 0.0, plan.rests[0].hill) == -1);

    // The step is a small part of the quickest swing, and there is time enough.
    CHECK(plan.dt * std::sqrt(table.spring + 1.0 / std::pow(table.height, 3.0)) == doctest::Approx(0.1));
    CHECK(plan.steps * plan.dt > 100.0);

    // A magnet in the middle that pulls is a fourth place, after the ring's; one that pushes is not.
    CHECK(planFor(tableOf(kSettings[3])).restCount == 4);
    CHECK(planFor(tableOf(kSettings[3])).rests[3].magnet == 3);
    CHECK(planFor(tableOf(kSettings[4])).restCount == 3);
    // High over the magnets their pulls merge: one hollow, in the middle, over no magnet.
    const Plan high = planFor(tableOf(kSettings[6]));
    REQUIRE(high.restCount == 1);
    CHECK(std::hypot(high.rests[0].x, high.rests[0].y) < 1e-6);
    CHECK(high.rests[0].magnet == -1);
    // Weak magnets: gravity makes a fourth hollow in the middle, over no magnet.
    const Plan weak = planFor(tableOf(kSettings[7]));
    REQUIRE(weak.restCount == 4);
    CHECK(weak.rests[3].magnet == -1);
    CHECK(std::hypot(weak.rests[3].x, weak.rests[3].y) < 1e-6);
}

TEST_CASE("magnets: the plan's resting places are the hill's hollows") {
    // The plan reads the hill off a grid; Newton's method finds its level places another way. At
    // settings where no hollow is about to appear or vanish, they find the same hollows.
    for (const Setting& s : kSettings) {
        CAPTURE(s.name);
        const Table table = tableOf(s);
        const Plan plan = planFor(table);
        const std::vector<Level> levels = levelPlaces(table);
        int hollows = 0;
        double highestPass = -1e300;
        for (const Level& level : levels) {
            if (level.kind == Level::Pass) highestPass = std::max(highestPass, level.hill);
            if (level.kind != Level::Hollow) continue;
            ++hollows;
            bool matched = false;
            for (int i = 0; i < plan.restCount; ++i)
                if (std::hypot(plan.rests[i].x - level.x, plan.rests[i].y - level.y) < 1e-6) matched = true;
            CHECK(matched);
        }
        CHECK(plan.restCount == hollows);
        for (int i = 0; i < plan.restCount; ++i) {
            CAPTURE(i);
            const Rest& rest = plan.rests[i];
            CHECK(rest.rim > rest.hill);
            CHECK(rest.reach > 0.0);
            CHECK(rest.reach2 == rest.reach * rest.reach);
            CHECK(rest.perDepth == doctest::Approx(1.0 / (rest.rim - rest.hill)));
            if (plan.restCount > 1) {
                CHECK(rest.rim < highestPass);  // (a rim is a pass's height, less a little)
                CHECK(rest.reach < kNoReachLimit);
                // No other resting place is within its reach.
                for (int j = 0; j < plan.restCount; ++j)
                    if (j != i) CHECK(std::hypot(plan.rests[j].x - rest.x, plan.rests[j].y - rest.y) > rest.reach);
            }
        }
    }
}

TEST_CASE("magnets: the dips of a hill given on a grid") {
    // A strip of five places: two dips, 0 and 2 deep, with a ridge of 5 between them, the edges higher.
    //   9 0 5 2 9   (three rows the same, so the strip is the whole story)
    const int side = 5;
    const double row[side] = {9.0, 0.0, 5.0, 2.0, 9.0};
    std::vector<double> hill;
    for (int j = 0; j < side; ++j)
        for (int i = 0; i < side; ++i) hill.push_back(row[i] + 0.001 * j);  // (a hair's tilt, so each dip has one lowest place)
    std::vector<int> order(hill.size());
    for (size_t c = 0; c < order.size(); ++c) order[c] = static_cast<int>(c);
    std::sort(order.begin(), order.end(), [&](int p, int q) { return hill[static_cast<size_t>(p)] < hill[static_cast<size_t>(q)]; });
    std::vector<Dip> dips;
    dipsOf(hill, order, side, 0.5, dips);
    REQUIRE(dips.size() == 2);
    CHECK(dips[0].cell == 1);
    CHECK(dips[0].floor == 0.0);
    CHECK(dips[0].depth > 1e100);  // the deepest never spills into another
    CHECK(dips[1].cell == 3);
    CHECK(dips[1].depth == doctest::Approx(3.0));  // from 2 up to the ridge at 5
    for (const Dip& dip : dips) {
        CHECK_FALSE(dip.filled);
        CHECK(dip.rimmed);
        CHECK(dip.rim == doctest::Approx(5.0));
        CHECK(dip.rimCell == 2);
    }
    // Asked to count only dips deeper than 4, the shallower one is filled in, and the other has
    // the table to itself.
    dipsOf(hill, order, side, 4.0, dips);
    REQUIRE(dips.size() == 2);
    CHECK_FALSE(dips[0].filled);
    CHECK_FALSE(dips[0].rimmed);
    CHECK(dips[1].filled);
}

TEST_CASE("magnets: settings where a hollow is about to appear, vanish or join another") {
    // Found by the review of this module: at each of these an earlier way of reading the hill gave a
    // picture of one colour, or left bobs uncaught.
    const Setting awkward[] = {
        {"two hollows about to become one", 2, 1.0, 0.0, 0.917, 0.5, 0.2},
        {"a faint hollow in the middle, low magnets", 5, 0.72, 0.0, 0.18, 1.57, 0.2},
        {"a faint hollow in the middle", 3, 0.5, 0.0, 0.2, 0.63, 0.2},
        {"six hollows about to become one", 6, 1.0, 0.0, 0.574, 0.5, 0.2},
        {"a floor that is nearly a level ring", 6, 1.0, -1.0, 0.98, 0.5, 0.2},
        {"a floor that is a level ring", 6, 1.0, -1.0, 0.992, 0.5, 0.2},
        {"five hollows about to become one", 5, 1.0, 0.0, 0.552, 0.5, 0.2},
        {"a hollow in the middle a hair deep", 3, 0.5533, 0.0, 0.6049, 0.1081, 0.2},
        {"two strong magnets, high up", 2, 3.0, 0.0, 1.0, 0.5, 0.2},
    };
    for (const Setting& s : awkward) {
        CAPTURE(s.name);
        const Table table = tableOf(s);
        const Plan plan = planFor(table);
        REQUIRE(plan.restCount >= 1);
        REQUIRE(plan.restCount <= kMostRests);
        for (int i = 0; i < plan.restCount; ++i) {
            const Rest& rest = plan.rests[i];
            // Still so once the numbers are rounded as the graphics card has them.
            CHECK(static_cast<float>(rest.rim) > rest.hill);
            CHECK(static_cast<float>(rest.reach2) > 0.0f);
            CHECK(std::isfinite(static_cast<float>(rest.perDepth)));
            CHECK(rest.perDepth > 0.0);
            if (plan.restCount > 1) CHECK(rest.reach < kNoReachLimit);  // no hollow may catch everything
        }
        // Every bob is given to the resting place it truly ends nearest, and all but a few are caught
        // before the time runs out.
        std::mt19937 dice(5);
        std::uniform_real_distribution<double> place(-2.5, 2.5);
        int loose = 0, wrong = 0;
        const int starts = 80;
        for (int i = 0; i < starts; ++i) {
            const double x = place(dice), y = place(dice);
            const Fate fate = follow(table, plan, x, y);
            if (!fate.caught) ++loose;
            const Bob end = stopped(table, plan, fate.bob);
            if (restNear(plan, end.x, end.y) != fate.rest) ++wrong;
            const float value = fieldValue(table, plan, x, y);
            CHECK(value >= 0.0f);  // never the "no answer" that would be drawn black
            CHECK(value < plan.restCount * kGroup);
        }
        CHECK(wrong == 0);
        CHECK(loose <= starts / 20);
    }
}

TEST_CASE("magnets: a bob still loose when the time runs out is given to the nearest resting place") {
    const Table table = tableOf(kSettings[0]);
    Plan plan = planFor(table);
    plan.steps = 3;  // far too few
    const Fate fate = follow(table, plan, 2.0, 1.9);
    CHECK_FALSE(fate.caught);
    CHECK(fate.rest == restNear(plan, fate.bob.x, fate.bob.y));
    CHECK(fate.time == doctest::Approx(3 * plan.dt));
    CHECK(fieldValue(table, plan, 2.0, 1.9) == doctest::Approx(fate.rest * kGroup + 3 * plan.dt * plan.timeScale));
    // The nearest: by the top magnet, the first; down on the left, the second.
    CHECK(restNear(plan, 0.1, 1.2) == 0);
    CHECK(restNear(plan, -1.0, -0.7) == 1);
}

TEST_CASE("magnets: a bob that has been caught stays caught, and every bob is caught in time") {
    for (const Setting& s : kSettings) {
        CAPTURE(s.name);
        const Table table = tableOf(s);
        const Plan plan = planFor(table);
        std::mt19937 dice(7);
        std::uniform_real_distribution<double> place(-2.5, 2.5);
        int loose = 0, elsewhere = 0;
        double longest = 0.0;
        for (int i = 0; i < 250; ++i) {
            const Fate fate = follow(table, plan, place(dice), place(dice));
            if (!fate.caught) {
                ++loose;
                continue;
            }
            longest = std::max(longest, fate.time);
            // Carried on until it has all but stopped, it is lying in the hollow that caught it.
            const Bob end = stopped(table, plan, fate.bob);
            if (std::hypot(end.x - plan.rests[fate.rest].x, end.y - plan.rests[fate.rest].y) > 1e-2) ++elsewhere;
        }
        CHECK(loose == 0);
        CHECK(elsewhere == 0);
        CHECK(longest < 0.5 * plan.steps * plan.dt);  // with time to spare
    }
}

TEST_CASE("magnets: the picture has the table's symmetry") {
    // Three magnets: turning the start a third of the way round turns the end with it, and a start
    // mirrored left to right ends mirrored. (Starts that are caught quickly: a long wander would
    // multiply the last digits of the turned numbers into a different end.)
    const Table table = tableOf(kSettings[0]);
    const Plan plan = planFor(table);
    const double starts[][2] = {{0.2, 0.7}, {-0.3, 1.2}, {0.5, 0.2}, {0.1, -0.2}};
    for (const auto& start : starts) {
        CAPTURE(start[0]);
        const Fate fate = follow(table, plan, start[0], start[1]);
        REQUIRE(fate.caught);
        const double turn = kTurn / 3.0, tx = start[0] * std::cos(turn) - start[1] * std::sin(turn),
                     ty = start[0] * std::sin(turn) + start[1] * std::cos(turn);
        const Fate turned = follow(table, plan, tx, ty);
        REQUIRE(turned.caught);
        CHECK(turned.rest == (fate.rest + 1) % 3);
        CHECK(turned.time == doctest::Approx(fate.time).epsilon(0.01));  // (each hollow's reach is read off a grid, to a grid's fineness)
        const Fate mirrored = follow(table, plan, -start[0], start[1]);
        REQUIRE(mirrored.caught);
        // The first magnet is on the mirror line; the other two change places.
        CHECK(mirrored.rest == (3 - fate.rest) % 3);
        CHECK(mirrored.time == doctest::Approx(fate.time).epsilon(0.01));
    }
}

TEST_CASE("magnets: the path of one bob") {
    const Table table = tableOf(kSettings[0]);
    const Plan plan = planFor(table);
    std::vector<Bob> path;
    bool still = false;
    const double took = pathOf(table, plan, 1.62, 1.05, 4000.0, 2, path, &still);
    CHECK(still);
    CHECK(took > 5.0);
    CHECK(took < 200.0);
    REQUIRE(path.size() > 100);
    CHECK(path.front().x == 1.62);
    CHECK(path.front().y == 1.05);
    // It ends lying in a hollow: the one the picture says.
    const Fate fate = follow(table, plan, 1.62, 1.05);
    REQUIRE(fate.caught);
    CHECK(std::hypot(path.back().x - plan.rests[fate.rest].x, path.back().y - plan.rests[fate.rest].y) < 1e-2);
    CHECK(took > fate.time);  // caught well before it stops
    // No stride between two of its places is long: it is a curve, not a scatter.
    for (size_t i = 1; i < path.size(); ++i) CHECK(std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y) < 0.25);
    // Stopped short, it is as far as the bob had got by then, and not at rest.
    std::vector<Bob> part;
    const double partTook = pathOf(table, plan, 1.62, 1.05, 3.0, 2, part, &still);
    CHECK_FALSE(still);
    CHECK(partTook == doctest::Approx(3.0).epsilon(0.01));
    REQUIRE(part.size() > 10);
    CHECK(part[5].x == path[5].x);
    CHECK(part.size() < path.size());
    // No time at all: only the start.
    pathOf(table, plan, 1.62, 1.05, 0.0, 2, part, &still);
    CHECK(part.size() == 1);
}

TEST_CASE("magnets: the picture the card draws is the one the processor works out") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = magnetsModule(registry);
    struct Case {
        const char* name;
        double magnets, middle, height, friction;
        uc::View2D view;
        double steadyShare;
    };
    // Single precision's roundings grow along a bob's path, so a pixel counts as steady only if a
    // nudge far larger than one rounding leaves it alone.
    const double grain = 1e-6;
    const Case cases[] = {
        {"as it opens", 3, 0, 0.3, 0.2, {0.0, 0.0, 5.0}, 0.75},
        {"five magnets and one that pushes", 5, 2, 0.3, 0.2, {0.0, 0.0, 5.0}, 0.5},
        {"a magnet in the middle that pulls, closer", 3, 1, 0.3, 0.2, {0.4, 0.3, 1.5}, 0.6},
        {"high and slow", 4, 0, 0.6, 0.6, {0.0, 0.0, 5.0}, 0.8},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        uc::Scene scene = module->defaultScene();
        scene.params["magnets"] = c.magnets;
        scene.params["middle"] = c.middle;
        scene.params["height"] = c.height;
        scene.params["friction"] = c.friction;
        scene.view = c.view;
        const Agreement a = compareField(*module, context, scene, 160, 90, grain, 0.25f);
        CHECK(a.steady > a.pixels * c.steadyShare);
        CHECK(a.inside == 0);     // every bob is caught
        CHECK(a.undecided == 0);  // and the card agrees
        CHECK(a.different <= a.steady / 500);
        if (c.height < 0.5) CHECK(a.highest - a.lowest > kGroup);  // more than one hollow's colours are there
        // The rough picture shown while the view moves holds the same values, block by block.
        const Agreement rough = compareField(*module, context, scene, 160, 90, grain, 0.25f, 4);
        CHECK(rough.different <= rough.steady / 500);
    }
}

TEST_CASE("magnets: close views are worked out in double precision, and agree to the last digits") {
    Graphics graphics;  // (graphics without double-precision division leave these to the processor: the same test holds)
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = magnetsModule(registry);
    uc::Scene scene = module->defaultScene();
    // On an edge between two basins, with pixels of a few millionths.
    scene.view = {2.0379391, 1.7246230, 3e-4};
    const Agreement a = compareField(*module, context, scene, 160, 90, 1e-13, 0.01f);
    CHECK(a.steady > a.pixels * 0.9);
    CHECK(a.different == 0);
    CHECK(a.highest - a.lowest > kGroup);
    // And with little friction, where a bob wanders longest and the roundings grow most.
    scene.params["friction"] = 0.05;
    scene.view = {1.5, 1.0, 5e-3};
    const Agreement slow = compareField(*module, context, scene, 96, 54, 1e-13, 0.01f);
    CHECK(slow.steady > slow.pixels * 0.3);
    CHECK(slow.different <= slow.steady / 200);
}

TEST_CASE("magnets: settings, views and what the panel says") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = magnetsModule(registry);
    const uc::Scene scene = module->defaultScene();
    CHECK(scene.param("magnets", 0.0) == 3.0);
    CHECK(module->openingView(scene).height == 5.0);
    CHECK(module->note(scene) == "magnets");
    CHECK(module->coloursInBands());
    CHECK_FALSE(module->smoothsItself());
    REQUIRE(module->readout(scene).lines.size() == 2);
    CHECK(module->readout(scene).lines[0] == "3 places a bob can come to rest.");
    CHECK(module->readout(scene).lines[1].find("Drag a magnet") == 0);

    // The field's value is the processor's sum.
    double value = 0.0;
    REQUIRE(module->evaluate(scene, 0.0, 0.9, value));
    CHECK(groupOf(value) == 0);  // right by the first magnet, at the top
    REQUIRE(module->evaluate(scene, -0.8, -0.45, value));
    CHECK(groupOf(value) == 1);
    REQUIRE(module->evaluate(scene, 0.8, -0.45, value));
    CHECK(groupOf(value) == 2);

    // A scene file can say anything: the sums still have numbers they can use.
    uc::Scene wild = scene;
    wild.params["magnets"] = 99.0;
    wild.params["middle"] = -7.0;
    wild.params["height"] = 0.0;
    wild.params["pull"] = std::nan("");
    wild.params["gravity"] = -3.0;
    wild.params["friction"] = 1e30;
    for (bool tidied : {false, true}) {
        CAPTURE(tidied);
        uc::Scene asked = wild;
        if (tidied) module->tidy(asked);
        REQUIRE(module->evaluate(asked, 0.3, 0.2, value));
        CHECK(std::isfinite(value));
        CHECK(value >= 0.0);
        uc::Overlay over;
        module->overlay(asked, uc::Probe{0.3, 0.2, false}, over);
        for (const uc::Point2D& p : over.path) CHECK((std::isfinite(p.x) && std::isfinite(p.y)));
    }

    // High over the magnets there is one place to end.
    uc::Scene high = scene;
    high.params["height"] = 1.0;
    CHECK(module->readout(high).lines[0] == "Every bob ends in the same place.");

    // A taller picture has finer pixels, so it cannot be zoomed as far.
    CHECK(module->shortestView(context, scene, 1440) > 0.0);
    CHECK(module->shortestView(context, scene, 2880) == doctest::Approx(2.0 * module->shortestView(context, scene, 1440)));
    CHECK(module->shortestView(context, scene, 1440) < 1e-3);
}

TEST_CASE("magnets: one bob's path, drawn over the picture") {
    uc::ModuleRegistry registry;
    uc::Module* module = magnetsModule(registry);
    uc::Scene scene = module->defaultScene();
    CHECK(module->probeTools(scene).overlay == "Path of the bob");
    CHECK_FALSE(module->probeTools(scene).overlayNow);
    CHECK(module->probeTools(scene).plainPlaces);

    // From the point to where the bob stops: a curve, the point first, with the point and the three
    // magnets ringed.
    uc::Overlay over;
    module->overlay(scene, uc::Probe{1.2, -0.7, false}, over);
    CHECK(over.curve);
    CHECK(over.dots.empty());
    REQUIRE(over.path.size() > 200);
    CHECK(over.path.size() <= 5002);
    CHECK(over.path.front().x == 1.2);
    CHECK(over.path.front().y == -0.7);
    // The point is ringed. The magnets are not, here: each is a handle, which the shell draws.
    REQUIRE(over.marks.size() == 1);
    CHECK(over.marks[0].x == 1.2);
    std::vector<uc::Handle> magnets = module->handles(scene);
    REQUIRE(magnets.size() == 3);
    CHECK(magnets[0].x == doctest::Approx(0.0).epsilon(1e-6));
    CHECK(magnets[0].y == doctest::Approx(1.0));
    // It ends by the magnet the picture gives that point.
    double value = 0.0;
    REQUIRE(module->evaluate(scene, 1.2, -0.7, value));
    const uc::Handle magnet = magnets[static_cast<size_t>(groupOf(value))];
    CHECK(std::hypot(over.path.back().x - magnet.x, over.path.back().y - magnet.y) < 0.1);
    // A magnet in the middle is one more to take hold of.
    scene.params["middle"] = 2.0;
    module->overlay(scene, uc::Probe{1.2, -0.7, false}, over);
    CHECK(over.marks.size() == 1);
    CHECK(module->handles(scene).size() == 4);
    // No point: nothing.
    module->overlay(scene, uc::Probe{std::nan(""), 0.0, false}, over);
    CHECK(over.path.empty());
}

TEST_CASE("magnets: letting a bob go") {
    uc::ModuleRegistry registry;
    uc::Module* module = magnetsModule(registry);
    uc::Scene scene = module->defaultScene();
    CHECK_FALSE(module->animate(scene, 0.016));  // nothing moves until it is asked to

    // From the held point...
    module->pressedAt(scene, "letGo", uc::Probe{-1.4, 0.9, true});
    CHECK(scene.param("swinging", 0.0) == 1.0);
    CHECK(scene.param("startX", 0.0) == -1.4);
    CHECK(scene.param("startY", 0.0) == 0.9);
    CHECK(scene.param("swung", -1.0) == 0.0);
    CHECK(module->probeTools(scene).overlayNow);
    CHECK(module->samePicture(scene, module->defaultScene()));  // the picture itself is as it was
    // ...whose path is shown wherever the pointer is: at first only the start.
    uc::Overlay over;
    module->overlay(scene, uc::Probe{2.0, 2.0, false}, over);
    REQUIRE(over.path.size() == 1);
    CHECK(over.path[0].x == -1.4);

    // It swings in its own time: four of the bob's own units a second, the bob first in the path.
    double clock = 0.0;
    const auto run = [&](double until) {
        while (clock < until && scene.param("swinging", 0.0) >= 0.5) {
            CHECK(module->animate(scene, 1.0 / 60.0));
            clock += 1.0 / 60.0;
        }
    };
    run(1.0);
    CHECK(scene.param("swung", 0.0) == doctest::Approx(4.0).epsilon(0.02));
    module->overlay(scene, uc::Probe{2.0, 2.0, false}, over);
    REQUIRE(over.path.size() > 50);
    CHECK(over.path.back().x == -1.4);
    CHECK(over.path.back().y == 0.9);
    CHECK(std::hypot(over.path.front().x + 1.4, over.path.front().y - 0.9) > 0.3);  // it has moved off
    CHECK(over.marks[0].x == over.path.front().x);                                  // the bob is ringed
    const size_t afterOneSecond = over.path.size();
    run(2.0);
    module->overlay(scene, uc::Probe{2.0, 2.0, false}, over);
    CHECK(over.path.size() > afterOneSecond);
    // A stutter of a whole second moves it on by no more than a tenth of one.
    const double before = scene.param("swung", 0.0);
    CHECK(module->animate(scene, 1.0));
    CHECK(scene.param("swung", 0.0) == doctest::Approx(before + 0.4));

    // A little after the bob has stopped, it is over.
    run(120.0);
    CHECK(clock < 60.0);
    CHECK(clock > 3.0);
    CHECK(scene.param("swinging", 1.0) == 0.0);
    CHECK_FALSE(module->probeTools(scene).overlayNow);
    CHECK_FALSE(module->animate(scene, 1.0 / 60.0));

    // With no point held it starts from a place of the program's own; pressed again, it stops.
    module->pressedAt(scene, "letGo", uc::Probe{0.3, 0.3, false});
    CHECK(scene.param("swinging", 0.0) == 1.0);
    CHECK(scene.param("startX", 0.0) != 0.3);
    module->pressedAt(scene, "letGo", uc::Probe{0.3, 0.3, false});
    CHECK(scene.param("swinging", 1.0) == 0.0);
    // Another button's name does nothing.
    module->pressedAt(scene, "somethingElse", uc::Probe{0.3, 0.3, true});
    CHECK(scene.param("swinging", 1.0) == 0.0);
}

TEST_CASE("magnets: magnets taken hold of, moved, turned over, taken away and added") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = magnetsModule(registry);
    const uc::Scene ring = module->defaultScene();
    const std::vector<uc::Handle> first = module->handles(ring);
    REQUIRE(first.size() == 3);
    const auto valueAt = [&](const uc::Scene& scene, double x, double y) {
        double value = 0.0;
        REQUIRE(module->evaluate(scene, x, y, value));
        return value;
    };

    // Taking hold of a magnet writes every magnet's place into the scene. Put down where it was,
    // nothing has changed: the picture is the ring's, value for value.
    uc::Scene scene = ring;
    module->handleMoved(scene, 0, first[0].x, first[0].y);
    module->tidy(scene);
    CHECK(scene.param("placed", 0.0) == 1.0);
    CHECK(scene.param("count", 0.0) == 3.0);
    std::vector<uc::Handle> now = module->handles(scene);
    REQUIRE(now.size() == 3);
    for (size_t i = 0; i < 3; ++i) {
        CHECK(now[i].x == first[i].x);
        CHECK(now[i].y == first[i].y);
    }
    std::mt19937_64 dice(4);
    std::uniform_real_distribution<double> spread(-2.4, 2.4);
    for (int i = 0; i < 300; ++i) {
        const double x = spread(dice), y = spread(dice);
        CHECK(valueAt(scene, x, y) == valueAt(ring, x, y));
    }
    // A button that changes the table starts the new picture where the view already is.
    {
        uc::Scene zoomed = ring;
        zoomed.view = {0.4, -0.3, 0.8};
        module->pressedAt(zoomed, "add", uc::Probe{});
        module->tidy(zoomed);
        CHECK_FALSE(module->samePicture(ring, zoomed));
        CHECK(module->firstView(zoomed) == zoomed.view);
    }
    // The same table written out by a second module, which has worked nothing out yet, gives
    // the same numbers as the ring did on the first (so they do not come from one memory).
    {
        uc::ModuleRegistry another;
        uc::Module* fresh = magnetsModule(another);
        std::mt19937_64 again(4);
        for (int i = 0; i < 100; ++i) {
            const double x = spread(again), y = spread(again);
            double value = 0.0;
            REQUIRE(fresh->evaluate(scene, x, y, value));
            CHECK(value == valueAt(ring, x, y));
        }
    }

    // Moved, it is where it was put, the others where they were, and the land round it is its own.
    module->handleMoved(scene, 1, -0.3, -0.3);
    module->tidy(scene);
    now = module->handles(scene);
    CHECK(now[1].x == -0.3);
    CHECK(now[1].y == -0.3);
    CHECK(now[0].y == first[0].y);
    CHECK(now[2].x == first[2].x);
    CHECK(module->readout(scene).lines[0] == "3 places a bob can come to rest.");
    CHECK(groupOf(valueAt(scene, -0.32, -0.32)) == 1);
    CHECK(groupOf(valueAt(scene, first[0].x + 0.02, first[0].y)) == 0);
    CHECK(groupOf(valueAt(scene, first[2].x, first[2].y - 0.02)) == 2);
    int changed = 0;
    for (int i = 0; i < 300; ++i) {
        const double x = spread(dice), y = spread(dice);
        changed += groupOf(valueAt(scene, x, y)) != groupOf(valueAt(ring, x, y)) ? 1 : 0;
    }
    CHECK(changed > 30);

    // It cannot be taken off the table, or to nowhere; and there is no magnet 7 here to move.
    module->handleMoved(scene, 1, 9.0, -9.0);
    module->tidy(scene);
    CHECK(module->handles(scene)[1].x == kTableReach);
    CHECK(module->handles(scene)[1].y == -kTableReach);
    const uc::Scene before = scene;
    module->handleMoved(scene, 1, std::nan(""), 0.0);
    module->handleMoved(scene, 7, 0.0, 0.0);
    module->handleMoved(scene, -1, 0.0, 0.0);
    CHECK(scene.params == before.params);
    CHECK_FALSE(module->handleClicked(scene, 3));
    CHECK_FALSE(module->handleRemoved(scene, 3));
    // Out at the corner it still holds what is let go beside it.
    CHECK(module->readout(scene).lines[0] == "3 places a bob can come to rest.");
    CHECK(groupOf(valueAt(scene, kTableReach - 0.03, -kTableReach + 0.03)) == 1);

    // A click turns a magnet over: it pushes, and nothing comes to rest over it.
    module->handleMoved(scene, 1, -0.3, -0.3);
    REQUIRE(module->handleClicked(scene, 1));
    module->tidy(scene);
    CHECK(scene.param("m1push", 0.0) == 1.0);
    CHECK(module->handles(scene)[1].other);  // (and is drawn as one that pushes)
    CHECK_FALSE(module->handles(scene)[0].other);
    CHECK(module->readout(scene).lines[0] == "2 places a bob can come to rest.");
    {
        // Neither of the two places left is over the magnet that pushes: a bob let go right beside
        // it ends well away from it.
        Table table = tableFor(3, 1.0, 0.0, 0.3, 0.5, 0.2);
        table.magnets[1] = {-0.3, -0.3, -1.0};
        table.spread = spreadOf(table);
        const Plan plan = planFor(table);
        REQUIRE(plan.restCount == 2);
        for (int i = 0; i < plan.restCount; ++i) CHECK(std::hypot(plan.rests[i].x + 0.3, plan.rests[i].y + 0.3) > 0.5);
        const Bob bob = stopped(table, plan, bobAt(table, -0.29, -0.31));
        CHECK(std::hypot(bob.x + 0.3, bob.y + 0.3) > 0.5);
    }
    REQUIRE(module->handleClicked(scene, 1));
    CHECK(scene.param("m1push", 0.0) == 0.0);
    CHECK(module->readout(scene).lines[0] == "3 places a bob can come to rest.");
    // Turned over from the ring, too: that is what writes the places out.
    uc::Scene turned = ring;
    REQUIRE(module->handleClicked(turned, 2));
    CHECK(turned.param("placed", 0.0) == 1.0);
    CHECK(turned.param("m2push", 0.0) == 1.0);
    CHECK(module->handles(turned)[2].x == first[2].x);

    // A right-click takes one away, and those after it move up. The last one stays.
    REQUIRE(module->handleRemoved(scene, 0));
    module->tidy(scene);
    now = module->handles(scene);
    REQUIRE(now.size() == 2);
    CHECK(now[0].x == -0.3);
    CHECK(now[1].x == first[2].x);
    REQUIRE(module->handleRemoved(scene, 1));
    CHECK(module->handles(scene).size() == 1);
    CHECK_FALSE(module->handleRemoved(scene, 0));
    CHECK(module->handles(scene).size() == 1);
    CHECK(module->readout(scene).lines[0] == "Every bob ends in the same place.");

    // "Add a magnet": at the held point if there is one, otherwise where there is room. No more
    // than eight.
    module->pressedAt(scene, "add", uc::Probe{-0.6, 0.7, true});
    module->tidy(scene);
    now = module->handles(scene);
    REQUIRE(now.size() == 2);
    CHECK(now[1].x == -0.6);
    CHECK(now[1].y == 0.7);
    for (int i = 0; i < 9; ++i) {
        module->pressedAt(scene, "add", uc::Probe{0.0, 0.0, false});
        module->tidy(scene);
    }
    now = module->handles(scene);
    REQUIRE(now.size() == static_cast<size_t>(kMostMagnets));
    for (size_t i = 0; i < now.size(); ++i)
        for (size_t j = 0; j < i; ++j) CHECK(std::hypot(now[i].x - now[j].x, now[i].y - now[j].y) > 0.3);
    // From the ring, the button keeps the ring's magnets and adds one.
    uc::Scene more = ring;
    module->pressedAt(more, "add", uc::Probe{});
    module->tidy(more);
    REQUIRE(module->handles(more).size() == 4);
    CHECK(module->handles(more)[0].y == first[0].y);
    CHECK(std::hypot(module->handles(more)[3].x, module->handles(more)[3].y) < 0.01);  // (the middle has the most room)

    // "Back in a ring" is the ring again, as its settings have it.
    module->pressedAt(scene, "ring", uc::Probe{});
    module->tidy(scene);
    CHECK(scene.param("placed", 1.0) == 0.0);
    now = module->handles(scene);
    REQUIRE(now.size() == 3);
    CHECK(now[1].x == first[1].x);
    for (int i = 0; i < 50; ++i) {
        const double x = spread(dice), y = spread(dice);
        CHECK(valueAt(scene, x, y) == valueAt(ring, x, y));
    }

    // A scene of nonsense is put in order, and gives a picture.
    uc::Scene wild = ring;
    wild.params["placed"] = 1.0;
    wild.params["count"] = 99.0;
    wild.params["m0x"] = std::nan("");
    wild.params["m1y"] = -1e30;
    module->tidy(wild);
    CHECK(module->handles(wild).size() == static_cast<size_t>(kMostMagnets));
    for (const uc::Handle& at : module->handles(wild)) {
        CHECK(std::fabs(at.x) <= kTableReach);
        CHECK(std::fabs(at.y) <= kTableReach);
    }
    CHECK(std::isfinite(valueAt(wild, 0.3, 0.4)));
}

TEST_CASE("magnets: with magnets put anywhere, the card still draws what the processor works out") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = magnetsModule(registry);
    struct Put {
        double x, y;
        bool pushes;
    };
    struct Case {
        const char* name;
        int rests;  // (two magnets close together make one hollow between them)
        double steadyShare;
        uc::View2D view;
        std::vector<Put> magnets;
    };
    const Case cases[] = {
        {"four, askew", 4, 0.5, {0.0, 0.0, 5.0}, {{-0.9, 0.5, false}, {0.7, 0.9, false}, {0.2, -0.8, false}, {1.4, -0.3, false}}},
        {"two close together and one far out", 2, 0.5, {0.0, 0.0, 5.0}, {{-0.2, 0.0, false}, {0.2, 0.05, false}, {1.9, 1.9, false}}},
        {"one that pushes among three",
         3,
         0.4,
         {0.0, 0.0, 5.0},
         {{0.0, 0.1, true}, {-1.0, -0.6, false}, {1.0, -0.6, false}, {0.1, 1.2, false}}},
        {"eight",
         8,
         0.4,
         {0.0, 0.0, 5.0},
         {{-1.5, 1.0, false},
          {-0.5, 1.2, false},
          {0.6, 1.1, false},
          {1.6, 0.8, false},
          {-1.4, -0.9, false},
          {-0.4, -1.1, false},
          {0.5, -1.3, false},
          {1.5, -1.0, false}}},
        {"closer in", 3, 0.5, {0.3, 0.2, 1.2}, {{-0.9, 0.5, false}, {0.7, 0.9, false}, {0.2, -0.8, false}}},
    };
    for (const Case& c : cases) {
        CAPTURE(std::string(c.name));
        uc::Scene scene = module->defaultScene();
        scene.params["placed"] = 1.0;
        scene.params["count"] = static_cast<double>(c.magnets.size());
        for (size_t i = 0; i < c.magnets.size(); ++i) {
            const std::string id = std::string("m") + static_cast<char>('0' + i);
            scene.params[id + "x"] = c.magnets[i].x;
            scene.params[id + "y"] = c.magnets[i].y;
            scene.params[id + "push"] = c.magnets[i].pushes ? 1.0 : 0.0;
        }
        module->tidy(scene);
        scene.view = c.view;
        CHECK(module->readout(scene).lines[0] == std::to_string(c.rests) + " places a bob can come to rest.");
        const Agreement a = compareField(*module, context, scene, 160, 90, 1e-6, 0.25f);
        CAPTURE(a.steady);
        CAPTURE(a.different);
        CHECK(a.steady > a.pixels * c.steadyShare);
        CHECK(a.inside == 0);
        CHECK(a.undecided == 0);
        CHECK(a.different <= a.steady / 500);
        CHECK(a.highest - a.lowest > kGroup);
    }
}

TEST_CASE("magnets: tables only placed magnets can make") {
    struct Case {
        const char* name;
        double height, spring;
        int rests;
        std::vector<Magnet> magnets;
    };
    std::vector<Magnet> round, pushers, edges, heap(8, Magnet{0.5, 0.5, 1.0});
    for (int i = 0; i < 8; ++i) {
        round.push_back({2.0 * std::cos(i * kTurn / 8.0), 2.0 * std::sin(i * kTurn / 8.0), 1.0});
        pushers.push_back({1.5 * std::cos(i * kTurn / 8.0 + 0.1), 1.5 * std::sin(i * kTurn / 8.0 + 0.1), -1.0});
    }
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            if (i != 0 || j != 0) edges.push_back({2.0 * i, 2.0 * j, 1.0});
    const Case cases[] = {
        // Eight magnets far enough out leave a ninth hollow in the middle, where gravity alone holds the bob.
        {"eight round the edge, and the middle", 0.3, 1.0, 9, round},
        // With none that pulls there are still places to rest: between the pushers, and in the middle.
        {"eight that push", 0.3, 0.5, 9, pushers},
        // The smallest hollows there can be (the bob low over the magnets), on the widest table.
        {"low over magnets at the table's edges", 0.15, 0.5, 9, edges},
        {"eight on one spot", 0.3, 0.5, 1, heap},
        {"one that pushes, alone", 0.3, 0.5, 1, {Magnet{1.2, 0.4, -1.0}}},
    };
    for (const Case& c : cases) {
        CAPTURE(std::string(c.name));
        Table table;
        table.count = static_cast<int>(c.magnets.size());
        for (int i = 0; i < table.count; ++i) table.magnets[i] = c.magnets[static_cast<size_t>(i)];
        table.height = c.height;
        table.spring = c.spring;
        table.friction = 0.2;
        table.spread = spreadOf(table);
        CHECK(table.spread >= 1.0);
        const Plan plan = planFor(table);
        CHECK(plan.restCount == c.rests);
        REQUIRE(plan.restCount <= kMostRests);
        // The plan's resting places are the hill's hollows, found another way.
        const std::vector<Level> levels = levelPlaces(table);
        int hollows = 0;
        for (const Level& level : levels) {
            if (level.kind != Level::Hollow) continue;
            ++hollows;
            bool known = false;
            for (int i = 0; i < plan.restCount; ++i)
                known = known || std::hypot(plan.rests[i].x - level.x, plan.rests[i].y - level.y) < 1e-3;
            CHECK(known);
        }
        if (c.magnets.size() > 1 && c.rests > 1) CHECK(hollows == plan.restCount);
        // Every bob is caught, and stops in the hollow that caught it.
        std::mt19937_64 dice(9);
        std::uniform_real_distribution<double> place(-2.6, 2.6);
        for (int i = 0; i < 60; ++i) {
            const Fate fate = follow(table, plan, place(dice), place(dice));
            REQUIRE(fate.caught);
            const Bob bob = stopped(table, plan, fate.bob);
            CHECK(std::hypot(bob.x - plan.rests[fate.rest].x, bob.y - plan.rests[fate.rest].y) < 2e-3);
        }
    }
    // How wide the lie of the land is read: the ring's own width for a ring, and as far as the
    // furthest magnet, to the next quarter, for magnets further out.
    CHECK(spreadOf(tableFor(6, 1.0, 1.0, 0.3, 0.5, 0.2)) == 1.0);
    Table wider = tableFor(3, 1.0, 0.0, 0.3, 0.5, 0.2);
    wider.magnets[2] = {1.1, 0.0, 1.0};
    CHECK(spreadOf(wider) == 1.25);
    wider.magnets[2] = {-2.0, 2.0, 1.0};
    CHECK(spreadOf(wider) == 3.0);
}

TEST_CASE("magnets: pendulums let go by clicks, several at once") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = magnetsModule(registry);
    const uc::Scene map = module->defaultScene();
    uc::Scene scene = map;
    scene.params["show"] = 1.0;
    module->tidy(scene);
    const auto traced = [&](const uc::Scene& of) {
        uc::Traces traces;
        module->traces(of, traces);
        return traces;
    };
    // A second of the window's frames at a time.
    const auto runFor = [&](uc::Scene& of, double seconds) {
        bool changing = false;
        for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) changing = module->animate(of, 1.0 / 60.0);
        return changing;
    };
    const auto clickAt = [&](uc::Scene& of, double x, double y) {
        // (The view is 5 tall, and the picture 16 by 9.)
        return module->clicked(of, uc::Click{x / (2.5 * 16.0 / 9.0), y / 2.5, 16.0 / 9.0});
    };

    // With the map, a click is the point tools' (it holds the point), and nothing moves over the
    // picture. The view is another way of seeing the same table: same picture, same numbers.
    {
        uc::Scene still = map;
        CHECK_FALSE(clickAt(still, 1.0, 1.0));
        CHECK(traced(still).lines.empty());
        CHECK(traced(still).spots.empty());
        CHECK(module->probeTools(map).overlay == "Path of the bob");
        CHECK(module->probeTools(scene).overlay.empty());
        CHECK(module->samePicture(map, scene));
        double a = 0.0, b = 0.0;
        REQUIRE(module->evaluate(map, 0.7, -1.1, a));
        REQUIRE(module->evaluate(scene, 0.7, -1.1, b));
        CHECK(a == b);
        CHECK_FALSE(module->animate(scene, 1.0 / 60.0));  // nothing let go: nothing to move
    }

    // A click lets a bob go from the place clicked: a line that is only its start as yet, with the
    // bob at its end, and a ring where it was let go.
    REQUIRE(clickAt(scene, 1.62, 1.05));
    {
        const uc::Traces traces = traced(scene);
        REQUIRE(traces.lines.size() == 1);
        CHECK(traces.lines[0].head);
        REQUIRE(traces.lines[0].points.size() == 1);
        CHECK(traces.lines[0].points[0].x == doctest::Approx(1.62));
        CHECK(traces.lines[0].points[0].y == doctest::Approx(1.05));
        REQUIRE(traces.spots.size() == 1);
        CHECK(traces.spots[0].hollow);
        CHECK(module->readout(scene).lines[1] == "Click the table to let a bob go. 1 swinging.");
    }
    // It swings: the line grows, and its new end is the bob, somewhere else.
    CHECK(runFor(scene, 1.0));
    {
        const uc::Traces traces = traced(scene);
        REQUIRE(traces.lines.size() == 1);
        CHECK(traces.lines[0].points.size() > 50);
        CHECK(traces.lines[0].points.front().x == doctest::Approx(1.62));
        CHECK(std::hypot(traces.lines[0].points.back().x - 1.62, traces.lines[0].points.back().y - 1.05) > 0.3);
        CHECK(traces.lines[0].strength == 1.0f);
    }
    // More, while it swings: one by each magnet, where there is no doubt which has it.
    const std::vector<uc::Handle> magnets = module->handles(scene);
    REQUIRE(magnets.size() == 3);
    for (const uc::Handle& magnet : magnets) REQUIRE(clickAt(scene, magnet.x * 1.1, magnet.y * 1.1));
    CHECK(traced(scene).lines.size() == 4);
    CHECK(module->readout(scene).lines[1] == "Click the table to let a bob go. 4 swinging.");
    // Left to themselves they all stop, the lines fade and go, and each leaves a dot where it was
    // let go, in the colour of its resting place: three colours for the three by the magnets,
    // and for the first the colour of the magnet the map gives its start.
    for (int i = 0; i < 200 && runFor(scene, 1.0); ++i) {
    }
    {
        const uc::Traces traces = traced(scene);
        CHECK(traces.lines.empty());
        REQUIRE(traces.spots.size() == 4);
        const auto same = [](const uc::Spot& p, const uc::Spot& q) { return p.red == q.red && p.green == q.green && p.blue == q.blue; };
        const auto spotAt = [&](double x, double y) {
            for (const uc::Spot& spot : traces.spots)
                if (std::hypot(spot.x - x, spot.y - y) < 1e-9) return spot;
            FAIL("no dot where a bob was let go");
            return uc::Spot{};
        };
        const uc::Spot byMagnet[3] = {spotAt(magnets[0].x * 1.1, magnets[0].y * 1.1), spotAt(magnets[1].x * 1.1, magnets[1].y * 1.1),
                                      spotAt(magnets[2].x * 1.1, magnets[2].y * 1.1)};
        CHECK_FALSE(same(byMagnet[0], byMagnet[1]));
        CHECK_FALSE(same(byMagnet[1], byMagnet[2]));
        CHECK_FALSE(same(byMagnet[0], byMagnet[2]));
        double value = 0.0;
        REQUIRE(module->evaluate(scene, 1.62, 1.05, value));
        CHECK(same(spotAt(1.62, 1.05), byMagnet[groupOf(value)]));
        for (const uc::Spot& spot : traces.spots) {
            CHECK_FALSE(spot.hollow);
            CHECK(std::max({spot.red, spot.green, spot.blue}) >= 0.6f);  // (bright enough to see on the dark)
        }
        CHECK(module->readout(scene).lines[1] == "Click the table to let a bob go. 4 have come to rest.");
        CHECK_FALSE(module->animate(scene, 1.0 / 60.0));
    }

    // A palette whose colours differ only in how dark they are still gives each place its own,
    // and all of them bright enough to see.
    {
        uc::Scene ink = scene;
        ink.colour.palette = "Ink";
        const uc::Traces traces = traced(ink);
        REQUIRE(traces.spots.size() == 4);
        std::vector<float> brightness;
        for (const uc::Spot& spot : traces.spots) {
            const float b = std::max({spot.red, spot.green, spot.blue});
            CHECK(b >= 0.6f);
            bool isNew = true;
            for (float seen : brightness) isNew = isNew && std::fabs(seen - b) > 0.02f;
            if (isNew) brightness.push_back(b);
        }
        CHECK(brightness.size() == 3);
    }
    // A click goes by the view: the same place in the window is another place on the table once
    // the view has moved and closed in.
    {
        uc::Scene closer = scene;
        closer.view = {0.4, -0.3, 1.0};
        REQUIRE(module->clicked(closer, uc::Click{0.5, -0.5, 2.0}));
        const uc::Traces traces = traced(closer);
        REQUIRE(traces.lines.size() == 1);
        CHECK(traces.lines[0].points[0].x == doctest::Approx(0.4 + 0.5 * 0.5 * 2.0));
        CHECK(traces.lines[0].points[0].y == doctest::Approx(-0.3 - 0.5 * 0.5));
        // While it swings, the line's last point is the bob itself, not the last point the
        // trail happened to keep.
        runFor(closer, 0.21);
        const uc::Traces later = traced(closer);
        REQUIRE(later.lines.size() == 1);
        REQUIRE(later.lines[0].points.size() >= 2);
        Table table = tableFor(3, 1.0, 0.0, 0.3, 0.5, 0.2);
        table.spread = spreadOf(table);
        const Plan plan = planFor(table);
        Bobs alone;
        alone.letGo(table, 0.9, -0.55);
        for (int i = 0; i < static_cast<int>(0.21 * 60.0); ++i) alone.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
        REQUIRE(alone.loose().size() == 1);
        const uc::Point2D head = later.lines[0].points.back();
        // (To within what the module's rounding of its table to single precision changes: far
        // less than the trail's spacing, which is how far behind the last kept point can be.)
        CHECK(std::fabs(head.x - alone.loose()[0].bob.x) < 1e-4);
        CHECK(std::fabs(head.y - alone.loose()[0].bob.y) < 1e-4);
        CHECK(std::hypot(head.x - 0.9, head.y + 0.55) > 0.01);
        for (int i = 0; i < 200 && runFor(closer, 1.0); ++i) {
        }
        CHECK(traced(closer).spots.size() == 5);
        // (That one's dot stays for what follows: five have come to rest.)
    }

    // "Let twelve go": a dozen at once, all on the table, and never more than a dozen in the air.
    module->pressedAt(scene, "shower", uc::Probe{});
    {
        const uc::Traces traces = traced(scene);
        REQUIRE(traces.lines.size() == 12);
        for (const uc::Trace& line : traces.lines) {
            CHECK(std::fabs(line.points[0].x) <= 3.0);
            CHECK(std::fabs(line.points[0].y) <= 2.5);
        }
        CHECK(traces.spots.size() == 5 + 12);
    }
    module->pressedAt(scene, "shower", uc::Probe{});
    REQUIRE(clickAt(scene, 0.2, 0.3));
    CHECK(traced(scene).lines.size() == 12);
    runFor(scene, 2.0);

    // A magnet moved under them: the dots go (they were for the table as it was), the bobs swing
    // on over the new table and stop, and leave none.
    module->handleMoved(scene, 0, 0.5, 0.4);
    module->tidy(scene);
    {
        const uc::Traces traces = traced(scene);
        CHECK(traces.lines.size() == 12);
        CHECK(traces.spots.empty());
    }
    for (int i = 0; i < 200 && runFor(scene, 1.0); ++i) {
    }
    CHECK(traced(scene).lines.empty());
    CHECK(traced(scene).spots.empty());
    // One let go now is for the new table, and leaves its dot.
    REQUIRE(clickAt(scene, -1.0, 0.5));
    for (int i = 0; i < 200 && runFor(scene, 1.0); ++i) {
    }
    CHECK(traced(scene).spots.size() == 1);

    // "Clear the table".
    REQUIRE(clickAt(scene, 1.0, 0.5));
    module->pressedAt(scene, "clear", uc::Probe{});
    CHECK(traced(scene).lines.empty());
    CHECK(traced(scene).spots.empty());
    CHECK(module->readout(scene).lines[1] == "Click the table to let a bob go.");

    // The map is kept back behind the pendulums in the window, by as much as the setting says,
    // and not at all in a picture going to a file.
    const uc::Texture target = graphics.gpu.createTexture(160, 90, DXGI_FORMAT_R8G8B8A8_UNORM);
    const auto light = [&](const uc::Scene& of, int surface, bool underTraces = true, double phase = 0.0) {
        uc::Frame frame;
        frame.underTraces = underTraces;
        frame.colourPhase = phase;
        frame.target = target.target.Get();
        frame.width = target.width;
        frame.height = target.height;
        frame.budgetSeconds = 1.0;
        frame.surface = surface;
        uc::Drawn result = uc::Drawn::Unfinished;
        for (int i = 0; i < 500 && result == uc::Drawn::Unfinished; ++i) result = module->render(context, of, frame);
        REQUIRE(result == uc::Drawn::Finished);
        std::vector<uint8_t> rgba;
        REQUIRE(graphics.gpu.read(target, rgba));
        double sum = 0.0;
        for (size_t i = 0; i < rgba.size(); i += 4) sum += rgba[i] + rgba[i + 1] + rgba[i + 2];
        return sum / (rgba.size() / 4);
    };
    uc::Scene behind = map;
    behind.params["show"] = 1.0;
    const double full = light(map, 0);
    behind.params["mapShare"] = 0.3;
    const double third = light(behind, 0);
    behind.params["mapShare"] = 1.0;
    const double all = light(behind, 0);
    behind.params["mapShare"] = 0.0;
    const double none = light(behind, 0);
    CHECK(full > 100.0);
    CHECK(all == doctest::Approx(full).epsilon(0.001));
    CHECK(third == doctest::Approx(0.3 * full + 0.7 * none).epsilon(0.03));
    CHECK(none < 40.0);
    CHECK(none > 5.0);  // (the table's own dark colour, not black)
    // Where no pendulums will be drawn over it, the map is whole: a picture going to a file, a
    // bookmark's small picture of the window, ambient mode.
    CHECK(light(behind, uc::Frame::kExportSurface, false) == doctest::Approx(full).epsilon(0.001));
    CHECK(light(behind, 0, false) == doctest::Approx(full).epsilon(0.001));

    // With the colours cycling, the dots keep to the colours of the map as it was last drawn.
    {
        uc::Scene cycling = map;
        cycling.params["show"] = 1.0;
        module->tidy(cycling);
        light(cycling, 0, true, 0.0);
        const std::vector<uc::Handle> at = module->handles(cycling);
        REQUIRE(clickAt(cycling, at[0].x * 1.1, at[0].y * 1.1));
        for (int i = 0; i < 200 && runFor(cycling, 1.0); ++i) {
        }
        const uc::Traces before = traced(cycling);
        REQUIRE(before.spots.size() == 1);
        light(cycling, 0, true, 0.37);
        const uc::Traces after = traced(cycling);
        REQUIRE(after.spots.size() == 1);
        uc::Scene shifted = cycling;
        shifted.colour.offset += 0.37;
        light(shifted, 0, true, 0.0);
        const uc::Traces same = traced(shifted);
        REQUIRE(same.spots.size() == 1);
        CHECK(after.spots[0].red == doctest::Approx(same.spots[0].red));
        CHECK(after.spots[0].green == doctest::Approx(same.spots[0].green));
        CHECK(after.spots[0].blue == doctest::Approx(same.spots[0].blue));
        const float moved = std::fabs(after.spots[0].red - before.spots[0].red) + std::fabs(after.spots[0].green - before.spots[0].green) +
                            std::fabs(after.spots[0].blue - before.spots[0].blue);
        CHECK(moved > 0.05f);
        module->pressedAt(cycling, "clear", uc::Probe{});
    }
}

TEST_CASE("magnets: a click can let several bobs go together, and the panel says how they fare") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("magnets");
    REQUIRE(module != nullptr);
    uc::Scene scene = module->defaultScene();
    scene.params["show"] = 1.0;
    scene.params["together"] = 5.0;
    module->tidy(scene);
    const auto says = [&](const char* words) {
        for (const std::string& line : module->readout(scene).lines)
            if (line.find(words) != std::string::npos) return true;
        return false;
    };
    CHECK_FALSE(says("The last"));
    const double aspect = 16.0 / 9.0;
    REQUIRE(module->clicked(scene, uc::Click{0.3, 0.2, aspect}));
    uc::Traces traces;
    module->traces(scene, traces);
    REQUIRE(traces.lines.size() == 5);
    // All from within a few thousandths of the view's height of the place clicked.
    const uc::Point2D centre = uc::centreOf(scene.view);
    const double x = centre.x + 0.3 * aspect * scene.view.height * 0.5, y = centre.y + 0.2 * scene.view.height * 0.5;
    CHECK(traces.lines[0].points[0].x == doctest::Approx(x));
    CHECK(traces.lines[0].points[0].y == doctest::Approx(y));
    for (const uc::Trace& trace : traces.lines) {
        const double off = std::hypot(trace.points[0].x - x, trace.points[0].y - y);
        CHECK(off <= scene.view.height * 0.0031);
    }
    CHECK(says("Click the table to let 5 bobs go together."));
    CHECK(says("The last 5 let go together began 0.02"));  // (to two figures: 0.02 something)
    CHECK(says("and are now"));
    // They swing until every one has stopped, and then the panel says where they ended.
    int frames = 0;
    while (frames < 200000 && module->animate(scene, 1.0 / 60.0)) ++frames;
    CHECK(frames > 120);
    CHECK(says(" apart, and all came to rest in the same place."));
    CHECK(module->readout(scene).graph.size() >= 2);
    // How many a click lets go is not part of the picture: a bookmark with another number is
    // glided to, not cut to.
    {
        uc::Scene other = scene;
        other.params["together"] = 2.0;
        CHECK(module->samePicture(scene, other));
    }
    // "Let twelve go" while a cluster swings takes its bobs off the table to make room, and
    // the panel says so in place of waiting for ever for them to stop.
    scene.params["together"] = 12.0;
    module->tidy(scene);
    REQUIRE(module->clicked(scene, uc::Click{0.3, 0.2, aspect}));
    for (int i = 0; i < 30; ++i) module->animate(scene, 1.0 / 60.0);
    CHECK(says("and are now"));
    module->pressedAt(scene, "shower", uc::Probe{});
    CHECK(says("The last 12 let go together began"));
    CHECK(says("and were taken off the table to make room before any came to rest."));
    // One taken off (a click with the setting back at 1), the rest left to stop.
    module->pressedAt(scene, "clear", uc::Probe{});
    REQUIRE(module->clicked(scene, uc::Click{0.3, 0.2, aspect}));
    for (int i = 0; i < 30; ++i) module->animate(scene, 1.0 / 60.0);
    scene.params["together"] = 1.0;
    module->tidy(scene);
    REQUIRE(module->clicked(scene, uc::Click{-0.5, -0.5, aspect}));
    CHECK(says("Click the table to let a bob go."));
    frames = 0;
    while (frames < 200000 && module->animate(scene, 1.0 / 60.0)) ++frames;
    CHECK(says("11 of them came to rest"));
    CHECK(says("; the others were taken off the table to make room."));
    // In a very close view the distances are tiny, and still written out in full.
    {
        uc::Scene close = scene;
        close.params["together"] = 12.0;
        module->tidy(close);
        close.view.height = 0.001;
        module->pressedAt(close, "clear", uc::Probe{});
        REQUIRE(module->clicked(close, uc::Click{0.1, 0.1, aspect}));
        bool told = false;
        for (const std::string& line : module->readout(close).lines) {
            CHECK(line.find("e-") == std::string::npos);
            told = told || line.find("began 0.0000") != std::string::npos;
        }
        CHECK(told);
        module->pressedAt(close, "clear", uc::Probe{});
    }
    scene.params["together"] = 5.0;
    module->tidy(scene);
    // More than there may be at once is cut down to that; nonsense is one bob.
    scene.params["together"] = 500.0;
    module->tidy(scene);
    CHECK(scene.param("together", 0.0) == 12.0);
    scene.params["together"] = std::nan("");
    module->tidy(scene);
    CHECK(scene.param("together", 0.0) == 1.0);
    // Cleared, and with one bob a click, there is no cluster to tell of.
    module->pressedAt(scene, "clear", uc::Probe{});
    REQUIRE(module->clicked(scene, uc::Click{-0.2, 0.1, aspect}));
    module->traces(scene, traces);
    CHECK(traces.lines.size() == 1);
    CHECK_FALSE(says("The last"));
}

TEST_CASE("magnets: the wheel over a magnet makes it stronger or weaker than the rest") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = magnetsModule(registry);
    const uc::Scene ring = module->defaultScene();
    const auto valueAt = [&](const uc::Scene& scene, double x, double y) {
        double value = 0.0;
        REQUIRE(module->evaluate(scene, x, y, value));
        return value;
    };
    const auto lastLines = [&](const uc::Scene& scene) {
        std::string all;
        for (const std::string& line : module->readout(scene).lines) all += line + "\n";
        return all;
    };
    for (const uc::Handle& handle : module->handles(ring)) CHECK(handle.size == 1.0f);
    CHECK(lastLines(ring).find("times as strong") == std::string::npos);
    CHECK(lastLines(ring).find("Roll the wheel over one") != std::string::npos);

    // Three notches forward over the first magnet: the magnets are written out one by one, and
    // that one pulls 1.1 x 1.1 x 1.1 as hard as the other two. It is drawn larger, and the
    // panel says so.
    uc::Scene scene = ring;
    REQUIRE(module->handleRolled(scene, 0, 3.0, false));
    module->tidy(scene);
    CHECK(scene.param("placed", 0.0) == 1.0);
    CHECK(scene.param("m0strong", 0.0) == 3.0);
    CHECK(scene.param("m1strong", 9.0) == 0.0);
    std::vector<uc::Handle> handles = module->handles(scene);
    REQUIRE(handles.size() == 3);
    CHECK(handles[0].size > 1.1f);
    CHECK(handles[1].size == 1.0f);
    CHECK(handles[0].x == doctest::Approx(module->handles(ring)[0].x));
    CHECK(lastLines(scene).find("Magnet 1 is 1.33 times as strong as the rest.") != std::string::npos);
    CHECK_FALSE(module->samePicture(ring, scene));
    // The picture is another one: somewhere a bob now ends at a different magnet.
    int changed = 0;
    for (int j = 0; j < 20; ++j)
        for (int i = 0; i < 20; ++i) {
            const double x = -1.9 + 0.2 * i, y = -1.9 + 0.2 * j;
            if (std::floor(valueAt(scene, x, y) / kGroup) != std::floor(valueAt(ring, x, y) / kGroup)) ++changed;
        }
    CHECK(changed > 5);
    // The card draws what the processor works out for it.
    scene.view = {0.0, 0.0, 5.0};
    const Agreement a = compareField(*module, context, scene, 160, 90, 1e-6, 0.25f);
    CAPTURE(a.steady);
    CAPTURE(a.different);
    CHECK(a.steady > a.pixels * 0.4);
    CHECK(a.different <= a.steady / 500);

    // Rolled back the same three notches, the table is the ring again, value for value.
    REQUIRE(module->handleRolled(scene, 0, -3.0, false));
    module->tidy(scene);
    CHECK(scene.param("m0strong", 9.0) == 0.0);
    CHECK(module->handles(scene)[0].size == 1.0f);
    CHECK(lastLines(scene).find("times as strong") == std::string::npos);
    for (const double x : {-1.3, 0.2, 0.9}) CHECK(valueAt(scene, x, 0.4) == valueAt(ring, x, 0.4));

    // Parts of a notch (a smooth wheel) that come back to where they began leave no trace.
    for (const double part : {0.1, 0.2, 0.3, -0.6}) REQUIRE(module->handleRolled(scene, 0, part, false));
    CHECK(scene.param("m0strong", 9.0) == 0.0);
    CHECK(lastLines(scene).find("times as strong") == std::string::npos);

    // Eight notches each way and no further; weaker magnets are drawn smaller, and several are
    // all named.
    for (int i = 0; i < 30; ++i) CHECK(module->handleRolled(scene, 1, 1.0, false));
    for (int i = 0; i < 30; ++i) CHECK(module->handleRolled(scene, 2, -1.0, false));
    module->tidy(scene);
    CHECK(scene.param("m1strong", 0.0) == 8.0);
    CHECK(scene.param("m2strong", 0.0) == -8.0);
    handles = module->handles(scene);
    CHECK(handles[1].size > 1.3f);
    CHECK(handles[2].size < 0.8f);
    CHECK(lastLines(scene).find("Magnet 2 is 2.14 times as strong as the rest, magnet 3 is 0.47 times as strong as the rest.") !=
          std::string::npos);

    // A magnet taken away takes its strength with it, and the others keep theirs; one added is
    // an ordinary one; one turned over keeps its strength, pushing.
    REQUIRE(module->handleRemoved(scene, 0));
    module->tidy(scene);
    CHECK(scene.param("m0strong", 0.0) == 8.0);
    CHECK(scene.param("m1strong", 0.0) == -8.0);
    CHECK(scene.param("m2strong", 9.0) == 0.0);
    module->pressedAt(scene, "add", uc::Probe{});
    module->tidy(scene);
    REQUIRE(module->handles(scene).size() == 3);
    CHECK(scene.param("m2strong", 9.0) == 0.0);
    REQUIRE(module->handleClicked(scene, 0));
    module->tidy(scene);
    CHECK(module->handles(scene)[0].other);
    CHECK(module->handles(scene)[0].size > 1.3f);

    // A magnet has no way to face: with Shift the wheel is the view's. So it is for nonsense
    // and for a magnet there is not.
    const uc::Scene held = scene;
    CHECK_FALSE(module->handleRolled(scene, 0, 1.0, true));
    CHECK_FALSE(module->handleRolled(scene, 7, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, -1, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, 0, std::nan(""), false));
    CHECK(scene.params == held.params);
}
