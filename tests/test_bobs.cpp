// Several bobs let go at once (Bobs.h): each is followed as the frames go by, leaves a trail, and
// ends as a dot where it started that knows which resting place it came to.
#include "doctest.h"
#include "magnets/Bobs.h"

#include <cmath>
#include <random>
#include <string>
#include <vector>

using namespace uc::modules::magnets;

namespace {

Table openingTable() {
    Table table = tableFor(3, 1.0, 0.0, 0.3, 0.5, 0.2);
    table.spread = spreadOf(table);
    return table;
}

// Frames of a sixtieth of a second, four of the bob's own time to the second, until nothing is
// left changing. The answer is how many frames that took.
int runOut(Bobs& bobs, const Table& table, const Plan& plan, int most = 200000) {
    int frames = 0;
    while (frames < most && bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0)) ++frames;
    return frames;
}

}  // namespace

TEST_CASE("bobs: one let go swings, leaves a trail, and ends as a dot for the place the map gives it") {
    const Table table = openingTable();
    const Plan plan = planFor(table);
    REQUIRE(plan.restCount == 3);
    Bobs bobs;
    CHECK(bobs.empty());
    CHECK_FALSE(bobs.step(table, plan, 0.1, 0.02));  // nothing there: nothing changes

    bobs.letGo(table, 1.62, 1.05);
    REQUIRE(bobs.loose().size() == 1);
    CHECK(bobs.swinging() == 1);
    CHECK(bobs.loose()[0].trail.size() == 1);
    CHECK(bobs.loose()[0].rest == -1);
    CHECK(bobs.landed().empty());

    // A second of it: it has moved, towards the middle, and its trail is where it has been.
    for (int i = 0; i < 60; ++i) CHECK(bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0));
    {
        const Loose& b = bobs.loose()[0];
        CHECK(b.age == doctest::Approx(4.0).epsilon(0.01));
        CHECK(std::hypot(b.bob.x, b.bob.y) < std::hypot(1.62, 1.05));
        REQUIRE(b.trail.size() > 50);
        CHECK(b.trail.front().x == 1.62);
        CHECK(std::hypot(b.trail.back().x - b.bob.x, b.trail.back().y - b.bob.y) < kTrailEvery);
        for (size_t i = 1; i < b.trail.size(); ++i) {
            const double gap = std::hypot(b.trail[i].x - b.trail[i - 1].x, b.trail[i].y - b.trail[i - 1].y);
            CHECK(gap >= kTrailEvery);
            CHECK(gap < 0.2);  // (no step of a bob is longer than this)
        }
    }

    // It is caught before it stops, and by the place the map gives its start.
    const Fate fate = follow(table, plan, 1.62, 1.05);
    REQUIRE(fate.caught);
    int frames = 60;
    bool seenCaught = false;
    while (bobs.swinging() == 1 && frames < 100000) {
        bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
        ++frames;
        if (bobs.loose()[0].rest >= 0 && !bobs.loose()[0].still) {
            CHECK(bobs.loose()[0].rest == fate.rest);
            CHECK(bobs.loose()[0].age >= fate.time);
            CHECK(bobs.loose()[0].age < fate.time + 4.0 / 60.0 + plan.dt);
            seenCaught = true;
            break;
        }
    }
    REQUIRE(seenCaught);
    REQUIRE(bobs.swinging() == 1);
    // Stopped, it is over that place, the dot is made at once, and the trail lingers a while.
    while (bobs.swinging() == 1 && frames < 100000) {
        bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
        ++frames;
    }
    REQUIRE(bobs.loose().size() == 1);
    CHECK(bobs.loose()[0].still);
    // (Once nothing more of its circling in could be seen: within seconds of being caught, not
    // the minute and more it would take to stop to the last decimal.)
    CHECK(bobs.loose()[0].age < fate.time + 60.0);
    CHECK(std::hypot(bobs.loose()[0].bob.x - plan.rests[fate.rest].x, bobs.loose()[0].bob.y - plan.rests[fate.rest].y) < 0.01);
    REQUIRE(bobs.landed().size() == 1);
    CHECK(bobs.landed()[0].x == 1.62);
    CHECK(bobs.landed()[0].y == 1.05);
    CHECK(bobs.landed()[0].rest == fate.rest);
    const int lingered = runOut(bobs, table, plan);
    CHECK(lingered == doctest::Approx(kStillFor * 60.0).epsilon(0.02));
    CHECK(bobs.loose().empty());
    CHECK(bobs.landed().size() == 1);
    CHECK_FALSE(bobs.empty());
    CHECK_FALSE(bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0));
    bobs.clear();
    CHECK(bobs.empty());
}

TEST_CASE("bobs: many at once, each ending where the map says, whatever the frames are like") {
    struct Case {
        const char* name;
        Table table;
    };
    Table askew;
    askew.count = 5;
    askew.magnets[0] = {-0.9, 0.5, 1.0};
    askew.magnets[1] = {0.7, 0.9, 1.0};
    askew.magnets[2] = {0.2, -0.8, 1.0};
    askew.magnets[3] = {1.4, -0.3, 1.0};
    askew.magnets[4] = {0.0, 0.1, -1.0};  // (one that pushes)
    askew.height = 0.25;
    askew.spring = 0.5;
    askew.friction = 0.15;
    askew.spread = spreadOf(askew);
    const Case cases[] = {{"as it opens", openingTable()}, {"five put by hand, one pushing", askew}};
    for (const Case& c : cases) {
        CAPTURE(std::string(c.name));
        const Plan plan = planFor(c.table);
        std::mt19937_64 dice(11);
        std::uniform_real_distribution<double> place(-2.2, 2.2), frame(0.001, 0.05);
        Bobs bobs;
        std::vector<uc::Point2D> starts;
        for (int i = 0; i < kMostBobs; ++i) {
            starts.push_back({place(dice), place(dice)});
            bobs.letGo(c.table, starts.back().x, starts.back().y);
        }
        CHECK(bobs.swinging() == kMostBobs);
        // Frames of uneven length, some very long (the step is the plan's own all the same).
        int frames = 0;
        while (frames < 400000) {
            const double seconds = frames % 50 == 49 ? 0.4 : frame(dice);
            if (!bobs.step(c.table, plan, 4.0 * seconds, seconds)) break;
            ++frames;
            CHECK(static_cast<int>(bobs.loose().size()) <= kMostBobs);
        }
        CHECK(bobs.loose().empty());
        REQUIRE(bobs.landed().size() == static_cast<size_t>(kMostBobs));
        int distinct = 0;
        std::vector<bool> used(kMostRests, false);
        for (const Landed& dot : bobs.landed()) {
            // (They stop in any order: find each one's start.)
            bool known = false;
            for (const uc::Point2D& start : starts) known = known || (start.x == dot.x && start.y == dot.y);
            CHECK(known);
            CHECK(dot.rest == follow(c.table, plan, dot.x, dot.y).rest);
            if (!used[static_cast<size_t>(dot.rest)]) ++distinct;
            used[static_cast<size_t>(dot.rest)] = true;
        }
        CHECK(distinct >= 2);
    }
}

TEST_CASE("bobs: no more than twelve, a long trail thinned, and a changed table") {
    const Table table = openingTable();
    const Plan plan = planFor(table);
    Bobs bobs;
    for (int i = 0; i < kMostBobs + 3; ++i) bobs.letGo(table, 0.1 * i, 2.0);
    REQUIRE(static_cast<int>(bobs.loose().size()) == kMostBobs);
    CHECK(bobs.loose().front().startX == doctest::Approx(0.3));  // the first three made room
    CHECK(bobs.loose().back().startX == doctest::Approx(0.1 * (kMostBobs + 2)));
    bobs.letGo(table, std::nan(""), 0.0);  // nowhere: not let go
    CHECK(static_cast<int>(bobs.loose().size()) == kMostBobs);
    bobs.clear();

    // With next to no friction a bob swings a very long way: its trail stays within bounds, keeps
    // its start, and is finest at the bob's end.
    Table slippery = table;
    slippery.friction = 0.004;
    const Plan slipperyPlan = planFor(slippery);
    bobs.letGo(slippery, 2.0, 1.5);
    for (int i = 0; i < 60 * 60; ++i) bobs.step(slippery, slipperyPlan, 4.0 / 60.0, 1.0 / 60.0);
    REQUIRE(bobs.loose().size() == 1);
    {
        const std::vector<uc::Point2D>& trail = bobs.loose()[0].trail;
        CHECK(static_cast<int>(trail.size()) <= kMostTrail);
        CHECK(static_cast<int>(trail.size()) > kMostTrail / 2);
        CHECK(trail.front().x == 2.0);
        const size_t n = trail.size();
        CHECK(std::hypot(trail[n - 1].x - trail[n - 2].x, trail[n - 1].y - trail[n - 2].y) < 4.0 * kTrailEvery);
    }
    // And one that never settles is taken to have stopped in the end, leaving no dot (it never
    // got anywhere).
    Table frictionless = table;
    frictionless.friction = 0.0;
    const Plan forever = planFor(frictionless);
    bobs.clear();
    bobs.letGo(frictionless, 2.0, 1.5);
    const int frames = runOut(bobs, frictionless, forever, 60 * 600);
    CHECK(frames < 60 * 600);
    CHECK(bobs.empty());

    // A magnet moved while bobs are in the air: the dots go, for they belonged to the old table;
    // the bobs swing on over the new one and come to rest, and leave no dots of their own.
    bobs.clear();
    bobs.letGo(table, 1.0, 1.0);
    runOut(bobs, table, plan);
    REQUIRE(bobs.landed().size() == 1);
    bobs.letGo(table, -1.5, 0.4);
    bobs.letGo(table, 0.3, -1.9);
    for (int i = 0; i < 90; ++i) bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
    Table moved = table;
    moved.magnets[0].x = 0.8;
    moved.magnets[0].y = 0.2;
    moved.spread = spreadOf(moved);
    const Plan movedPlan = planFor(moved);
    bobs.tableChanged(moved);
    CHECK(bobs.landed().empty());
    REQUIRE(bobs.loose().size() == 2);
    CHECK_FALSE(bobs.loose()[0].fair);
    while (bobs.swinging() > 0) bobs.step(moved, movedPlan, 4.0 / 60.0, 1.0 / 60.0);
    for (const Loose& b : bobs.loose()) {
        REQUIRE(b.rest >= 0);
        CHECK(std::hypot(b.bob.x - movedPlan.rests[b.rest].x, b.bob.y - movedPlan.rests[b.rest].y) < 0.01);
    }
    runOut(bobs, moved, movedPlan);
    CHECK(bobs.empty());
    // One let go after the change is fair again.
    bobs.letGo(moved, 1.0, 1.0);
    runOut(bobs, moved, movedPlan);
    REQUIRE(bobs.landed().size() == 1);
    CHECK(bobs.landed()[0].rest == follow(moved, movedPlan, 1.0, 1.0).rest);
}

TEST_CASE("bobs: making room for a thirteenth") {
    const Table table = openingTable();
    const Plan plan = planFor(table);
    // Twelve, by the three magnets: all caught almost at once, none yet stopped.
    Bobs bobs;
    for (int i = 0; i < kMostBobs; ++i) {
        const Magnet& by = table.magnets[i % 3];
        bobs.letGo(table, by.x * (1.05 + 0.01 * i), by.y * (1.05 + 0.01 * i));
    }
    for (int i = 0; i < 30; ++i) bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
    REQUIRE(bobs.swinging() == kMostBobs);
    for (const Loose& b : bobs.loose()) REQUIRE(b.rest >= 0);
    REQUIRE(bobs.landed().empty());
    const double firstX = bobs.loose()[0].startX, firstY = bobs.loose()[0].startY;
    const int firstRest = bobs.loose()[0].rest;
    // A thirteenth: the one let go longest ago goes, and since a magnet had it, its dot is left.
    bobs.letGo(table, 2.0, 2.0);
    CHECK(bobs.loose().size() == static_cast<size_t>(kMostBobs));
    REQUIRE(bobs.landed().size() == 1);
    CHECK(bobs.landed()[0].x == firstX);
    CHECK(bobs.landed()[0].y == firstY);
    CHECK(bobs.landed()[0].rest == firstRest);
    CHECK(bobs.loose().back().startX == 2.0);
    // One more, at once: the next oldest is caught too, and leaves its dot. But the new one
    // from far out, pushed out before anything has it, would leave none.
    Bobs early;
    for (int i = 0; i < kMostBobs + 1; ++i) early.letGo(table, 2.0 + 0.01 * i, 2.0);
    CHECK(early.loose().size() == static_cast<size_t>(kMostBobs));
    CHECK(early.landed().empty());
    CHECK(early.loose().front().startX == 2.01);

    // When some have stopped and are only fading, one of those goes first, and no dot is made
    // twice: every bob ends with exactly one.
    int frames = 0;
    while (bobs.swinging() == kMostBobs && frames < 100000) {
        bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
        ++frames;
    }
    REQUIRE(bobs.swinging() < kMostBobs);
    const size_t dots = bobs.landed().size();
    const int swinging = bobs.swinging();
    bobs.letGo(table, -2.0, 1.0);
    CHECK(bobs.landed().size() == dots);
    CHECK(bobs.swinging() == swinging + 1);
    runOut(bobs, table, plan);
    CHECK(bobs.loose().empty());
    CHECK(bobs.landed().size() == static_cast<size_t>(kMostBobs) + 2);  // the twelve, and the two from far out

    // A bob let go on a pass between two magnets, where it is hardly pulled at all, is not taken
    // to have stopped there: it creeps off and ends where the map says.
    const double passX = 0.5 * (table.magnets[0].x + table.magnets[1].x), passY = 0.5 * (table.magnets[0].y + table.magnets[1].y);
    Bobs balanced;
    balanced.letGo(table, passX * 1.0005, passY * 1.0005);
    balanced.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
    CHECK(balanced.swinging() == 1);
    runOut(balanced, table, plan);
    const Fate fate = follow(table, plan, passX * 1.0005, passY * 1.0005);
    if (fate.caught) {
        REQUIRE(balanced.landed().size() == 1);
        CHECK(balanced.landed()[0].rest == fate.rest);
    }
}

TEST_CASE("bobs: a cluster let go together stays together inside a basin and parts company at a border") {
    const Table table = openingTable();
    const Plan plan = planFor(table);
    const auto restAt = [&](double x, double y) { return follow(table, plan, x, y).rest; };

    // Nothing let go: no cluster. One bob "together" is a bob by itself.
    Bobs bobs;
    CHECK(bobs.cluster().id == 0);
    bobs.letGoTogether(table, 0.3, 0.3, 1, 0.01);
    CHECK(bobs.loose().size() == 1);
    CHECK(bobs.loose()[0].cluster == 0);
    CHECK(bobs.cluster().id == 0);
    bobs.letGoTogether(table, std::nan(""), 0.3, 5, 0.01);
    bobs.letGoTogether(table, 0.3, 0.3, 5, std::nan(""));
    CHECK(bobs.loose().size() == 1);
    bobs.clear();

    // Close by a magnet, well inside its basin: eight bobs a hundredth apart all end over it,
    // closer together than they began.
    {
        const double x = table.magnets[0].x + 0.05, y = table.magnets[0].y + 0.05, reach = 0.01;
        bobs.letGoTogether(table, x, y, 8, reach);
        REQUIRE(bobs.loose().size() == 8);
        const Cluster& cluster = bobs.cluster();
        CHECK(cluster.id == 1);
        CHECK(cluster.count == 8);
        CHECK(cluster.across > reach);
        CHECK(cluster.across <= 2.0 * reach + 1e-12);
        CHECK(cluster.stopped == 0);
        CHECK_FALSE(cluster.over());
        // (The first is where the click was, and none is further from it than the reach.)
        CHECK(bobs.loose()[0].startX == x);
        CHECK(bobs.loose()[0].startY == y);
        for (const Loose& b : bobs.loose()) {
            CHECK(b.cluster == 1);
            CHECK(std::hypot(b.startX - x, b.startY - y) <= reach + 1e-12);
        }
        runOut(bobs, table, plan);
        CHECK(bobs.loose().empty());
        CHECK(cluster.stopped == 8);
        REQUIRE(cluster.places.size() == 1);
        CHECK(cluster.places[0] == restAt(x, y));
        CHECK(cluster.apart < cluster.across);
        REQUIRE(cluster.lately.size() >= 2);
        CHECK(static_cast<int>(cluster.lately.size()) <= kMostLately);
        CHECK(*std::max_element(cluster.lately.begin(), cluster.lately.end()) < 0.5f);
        CHECK(bobs.landed().size() == 8);
    }

    // On a border between two basins (found on the map): twelve bobs end in more than one place,
    // far apart, each where the map says a bob from its start ends.
    {
        double borderX = std::nan("");
        const double y = 0.4;
        for (double x = -2.0; x < 2.0 && !std::isfinite(borderX); x += 0.02) {
            const int here = restAt(x, y), next = restAt(x + 0.02, y);
            if (here != next) borderX = x + 0.01;
        }
        REQUIRE(std::isfinite(borderX));
        bobs.clear();
        bobs.letGoTogether(table, borderX, y, 99, 0.03);  // (no more than there may be at once)
        REQUIRE(static_cast<int>(bobs.loose().size()) == kMostBobs);
        const Cluster& cluster = bobs.cluster();
        CHECK(cluster.count == kMostBobs);
        std::vector<int> fates;
        for (const Loose& b : bobs.loose()) fates.push_back(restAt(b.startX, b.startY));
        runOut(bobs, table, plan);
        CHECK(cluster.stopped == kMostBobs);
        CHECK(cluster.places.size() >= 2);
        for (const int rest : cluster.places) CHECK(std::find(fates.begin(), fates.end(), rest) != fates.end());
        for (const int fate : fates) CHECK(std::find(cluster.places.begin(), cluster.places.end(), fate) != cluster.places.end());
        CHECK(*std::max_element(cluster.lately.begin(), cluster.lately.end()) > 0.5f);
        CHECK(static_cast<int>(cluster.lately.size()) <= kMostLately);
        CHECK(cluster.lately.front() == doctest::Approx(cluster.across).epsilon(0.5));
        // How far apart they ended is between where each stopped, though all have faded from
        // the table by now: as far as two of the resting places are from each other, as near
        // as a stopped bob is to its place. And that is where the graph ends.
        CHECK(cluster.over());
        double widest = 0.0;
        for (const int a : cluster.places)
            for (const int b : cluster.places)
                widest = std::max(widest, std::hypot(plan.rests[a].x - plan.rests[b].x, plan.rests[a].y - plan.rests[b].y));
        CHECK(cluster.apart == doctest::Approx(widest).epsilon(0.02));
        CHECK(cluster.lately.back() == doctest::Approx(widest).epsilon(0.02));
        // Once it is over nothing more is added to the graph, however long the table is left.
        const std::vector<float> ended = cluster.lately;
        bobs.letGo(table, 0.2, 0.1);
        runOut(bobs, table, plan);
        CHECK(cluster.lately == ended);
    }

    // A second cluster is the one that is told about, though the first's bobs swing on; a
    // bob let go by itself changes nothing; and a cleared table has no cluster.
    bobs.clear();
    CHECK(bobs.cluster().id == 0);
    bobs.letGoTogether(table, 0.5, 0.5, 4, 0.01);
    const int first = bobs.cluster().id;
    bobs.letGoTogether(table, -0.5, 0.2, 3, 0.02);
    CHECK(bobs.cluster().id != first);
    CHECK(bobs.cluster().count == 3);
    CHECK(bobs.swinging() == 7);
    bobs.letGo(table, 1.0, 1.0);
    CHECK(bobs.cluster().count == 3);
    CHECK(bobs.swinging() == 8);
    runOut(bobs, table, plan);
    CHECK(bobs.cluster().stopped == 3);
    CHECK(bobs.cluster().over());

    // Bobs taken off the table to make room, before they have stopped, are told to their
    // cluster: it is over when the rest have stopped, and how far apart they are is measured
    // without them.
    bobs.clear();
    bobs.letGoTogether(table, 0.9, 0.4, kMostBobs, 0.02);
    for (int i = 0; i < 30; ++i) bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
    REQUIRE(bobs.swinging() == kMostBobs);
    bobs.letGo(table, -1.0, -1.0);  // (the first of the cluster makes way)
    CHECK(bobs.cluster().taken == 1);
    CHECK(bobs.cluster().stopped == 0);
    CHECK_FALSE(bobs.cluster().over());
    CHECK(bobs.cluster().out[0] == 1);
    runOut(bobs, table, plan);
    CHECK(bobs.cluster().stopped == kMostBobs - 1);
    CHECK(bobs.cluster().over());
    // All of them taken off at once (as "Let twelve go" does): over, with none stopped.
    bobs.clear();
    bobs.letGoTogether(table, 0.9, 0.4, kMostBobs, 0.02);
    for (int i = 0; i < 30; ++i) bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
    const size_t points = bobs.cluster().lately.size();
    for (int i = 0; i < kMostBobs; ++i) bobs.letGo(table, -1.0 + 0.1 * i, -1.0);
    CHECK(bobs.cluster().taken == kMostBobs);
    CHECK(bobs.cluster().over());
    for (int i = 0; i < 100; ++i) bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
    CHECK(bobs.cluster().lately.size() == points);
    CHECK(bobs.cluster().stopped == 0);
    // A new cluster's own bobs are never the ones that make way for it, with a full table.
    bobs.letGoTogether(table, 0.3, -0.6, kMostBobs, 0.02);
    CHECK(bobs.cluster().taken == 0);
    REQUIRE(static_cast<int>(bobs.loose().size()) == kMostBobs);
    for (const Loose& b : bobs.loose()) CHECK(b.cluster == bobs.cluster().id);

    // The table changed while a cluster swings: nothing more is said of it (where its bobs end
    // no longer answers to where they began). One that is over stays told.
    Table moved = table;
    moved.magnets[0].x += 0.3;
    moved.spread = spreadOf(moved);
    const Plan movedPlan = planFor(moved);
    for (int i = 0; i < 30; ++i) bobs.step(table, plan, 4.0 / 60.0, 1.0 / 60.0);
    bobs.tableChanged(moved);
    CHECK(bobs.cluster().id == 0);
    runOut(bobs, moved, movedPlan);
    CHECK(bobs.cluster().id == 0);
    bobs.clear();
    bobs.letGoTogether(moved, 0.5, 0.5, 4, 0.01);
    runOut(bobs, moved, movedPlan);
    REQUIRE(bobs.cluster().over());
    bobs.tableChanged(table);
    CHECK(bobs.cluster().count == 4);
    CHECK(bobs.cluster().stopped == 4);
}
