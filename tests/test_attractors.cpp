// The strange attractors' sums: each system's rule, the stepping, and the moving points with their trails.
#include "attractors/Systems.h"
#include "attractors/Trails.h"

#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace uc::modules::attractors;

namespace {

double knobStart(int system) {
    return systemInfo(system).knobStart;
}

// What one long path does: how far from the system's middle it gets, and how fast it goes.
struct Travel {
    double furthest = 0.0;
    double nearest = 1e300;  // the closest any place on it comes to being the furthest (how big the thing is across)
    double fastest = 0.0;
    double typical = 0.0;  // the middle speed
    bool finite = true;
    Vec3 low{1e300, 1e300, 1e300}, high{-1e300, -1e300, -1e300};
};

Travel travel(int system, double knob, int steps) {
    const SystemInfo& info = systemInfo(system);
    Travel result;
    Vec3 p = info.start;
    for (int i = 0; i < 3000; ++i) p = stepped(system, knob, p, info.step);  // onto the attractor first
    std::vector<double> speeds;
    for (int i = 0; i < steps; ++i) {
        p = stepped(system, knob, p, info.step);
        if (!(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z))) {
            result.finite = false;
            break;
        }
        result.furthest = std::max(result.furthest, length(p - info.middle));
        const double speed = length(flow(system, knob, p));
        result.fastest = std::max(result.fastest, speed);
        speeds.push_back(speed);
        result.low = {std::min(result.low.x, p.x), std::min(result.low.y, p.y), std::min(result.low.z, p.z)};
        result.high = {std::max(result.high.x, p.x), std::max(result.high.y, p.y), std::max(result.high.z, p.z)};
    }
    if (!speeds.empty()) {
        std::nth_element(speeds.begin(), speeds.begin() + static_cast<long long>(speeds.size() / 2), speeds.end());
        result.typical = speeds[speeds.size() / 2];
    }
    return result;
}

}  // namespace

TEST_CASE("attractors: each system's rule, at a point worked out by hand") {
    const auto check = [](const Vec3& got, double x, double y, double z) {
        CHECK(got.x == doctest::Approx(x));
        CHECK(got.y == doctest::Approx(y));
        CHECK(got.z == doctest::Approx(z));
    };
    check(flow(kLorenz, 28.0, {1, 1, 1}), 0.0, 26.0, 1.0 - 8.0 / 3.0);
    check(flow(kLorenz, 28.0, {2, -1, 3}), -30.0, 51.0, -10.0);
    check(flow(kRossler, 5.7, {1, 1, 1}), -2.0, 1.2, -4.5);
    check(flow(kAizawa, 0.1, {0, 0, 0}), 0.0, 0.0, 0.6);
    // (z - b) x - d y,  d x + (z - b) y,  c + a z - z^3/3 - (x^2 + y^2)(1 + e z) + f z x^3  at (1, 0, 1):
    check(flow(kAizawa, 0.1, {1, 0, 1}), 0.3, 3.5, 0.6 + 0.95 - 1.0 / 3.0 - 1.25 + 0.1);
    check(flow(kThomas, 0.19, {0, 0, 0}), 0.0, 0.0, 0.0);
    check(flow(kThomas, 0.2, {1, 2, 3}), std::sin(2.0) - 0.2, std::sin(3.0) - 0.4, std::sin(1.0) - 0.6);
    check(flow(kAizawa, 0.4, {1, 0, 1}), 0.3, 3.5, 0.6 + 0.95 - 1.0 / 3.0 - 1.25 + 0.4);
    check(flow(kHalvorsen, 1.89, {1, 0, 0}), -1.89, -4.0, -5.0);
    check(flow(kHalvorsen, 1.89, {1, 2, 3}), -1.89 - 8.0 - 12.0 - 4.0, -3.78 - 12.0 - 4.0 - 9.0, -5.67 - 4.0 - 8.0 - 1.0);
    check(flow(kChen, 28.0, {1, 1, 1}), 0.0, 20.0, -2.0);
}

TEST_CASE("attractors: Lorenz's two resting places are where the sums say") {
    // x = y = +-sqrt(beta (rho - 1)), z = rho - 1: nothing moves there.
    for (double rho : {10.0, 28.0}) {
        const double side = std::sqrt(8.0 / 3.0 * (rho - 1.0));
        for (double sign : {-1.0, 1.0}) CHECK(length(flow(kLorenz, rho, {sign * side, sign * side, rho - 1.0})) < 1e-9);
    }
    // Under the threshold, a path spirals in to one of them and stays; over it, it never does.
    const double side = std::sqrt(8.0 / 3.0 * 9.0);
    Vec3 p = systemInfo(kLorenz).start;
    for (int i = 0; i < 40000; ++i) p = stepped(kLorenz, 10.0, p, 0.005);
    CHECK(std::fabs(std::fabs(p.x) - side) < 1e-6);
    CHECK(p.z == doctest::Approx(9.0).epsilon(1e-6));
    CHECK(travel(kLorenz, 28.0, 40000).typical > 20.0);
}

TEST_CASE("attractors: halving the time step makes a step sixteen times as exact") {
    for (int system = 0; system < kSystems; ++system) {
        CAPTURE(system);
        const SystemInfo& info = systemInfo(system);
        const double knob = knobStart(system), span = info.step * 64.0;
        const auto after = [&](int pieces) {
            Vec3 p = info.start;
            for (int i = 0; i < pieces; ++i) p = stepped(system, knob, p, span / pieces);
            return p;
        };
        const Vec3 exact = after(4096);
        const double coarse = length(after(16) - exact), fine = length(after(32) - exact);
        REQUIRE(coarse > 0.0);
        CHECK(coarse / fine > 10.0);  // fourth order: 16, give or take
        CHECK(coarse / fine < 24.0);
        // And at the step actually used the path is right to a hair over that stretch.
        CHECK(length(after(64) - exact) < 1e-5 * info.reach);
    }
}

TEST_CASE("attractors: each one is the size and speed the module believes") {
    for (int system = 0; system < kSystems; ++system) {
        const SystemInfo& info = systemInfo(system);
        CAPTURE(system);
        const Travel seen = travel(system, knobStart(system), 120000);
        REQUIRE(seen.finite);
        // The camera's idea of how far it reaches is right to within a third...
        CHECK(seen.furthest < info.reach * 1.3);
        CHECK(seen.furthest > info.reach * 0.7);
        // ...the opening view has room for all of it, without it being lost in the middle...
        CHECK(info.height > seen.furthest * 1.2);
        CHECK(info.height < seen.furthest * 3.2);
        // ...and its speeds are spread over the colours: the middle speed neither at the bottom nor off the top.
        CHECK(seen.typical / info.fastest > 0.08);
        CHECK(seen.typical / info.fastest < 0.75);
        CHECK(seen.fastest / info.fastest > 0.9);
        CHECK(seen.fastest / info.fastest < 5.5);
        // It is a thing with some depth every way, not a line or a dot (chaos, not a loop that died).
        const double thinnest = std::min({seen.high.x - seen.low.x, seen.high.y - seen.low.y, seen.high.z - seen.low.z});
        CHECK(thinnest > info.reach * 0.15);
    }
}

TEST_CASE("attractors: nothing flies off anywhere in a setting's range") {
    for (int system = 0; system < kSystems; ++system) {
        const SystemInfo& info = systemInfo(system);
        CAPTURE(system);
        CHECK(info.knobLowest < info.knobStart);
        CHECK(info.knobStart < info.knobHighest);
        for (int notch = 0; notch <= 8; ++notch) {
            const double knob = info.knobLowest + (info.knobHighest - info.knobLowest) * notch / 8.0;
            CAPTURE(knob);
            const Travel seen = travel(system, knob, 30000);
            CHECK(seen.finite);
            CHECK(seen.furthest < info.reach * 6.0);  // still in or near the picture
        }
    }
}

TEST_CASE("attractors: points that start spread out are all over the attractor, with full trails") {
    for (int system = 0; system < kSystems; ++system) {
        const SystemInfo& info = systemInfo(system);
        CAPTURE(system);
        Trails trails;
        Trails::Setup setup;
        setup.system = system;
        setup.points = 300;
        trails.start(setup, knobStart(system), 700);
        CHECK(trails.points() == 300);
        CHECK(trails.age() == 700);
        CHECK(trails.filled() == Trails::kSlots);
        CHECK(trails.breaks() == 0);
        Vec3 low{1e300, 1e300, 1e300}, high{-1e300, -1e300, -1e300};
        for (int p = 0; p < trails.points(); ++p) {
            const float* at = trails.at(trails.head(), p);
            REQUIRE(std::isfinite(at[0]));
            CHECK(at[3] >= 0.0f);
            CHECK(at[3] <= 1.0f);
            low = {std::min(low.x, double(at[0])), std::min(low.y, double(at[1])), std::min(low.z, double(at[2]))};
            high = {std::max(high.x, double(at[0])), std::max(high.y, double(at[1])), std::max(high.z, double(at[2]))};
        }
        CHECK(length(high - low) > info.reach * 0.8);
    }
}

TEST_CASE("attractors: the same scene always gives exactly the same points") {
    Trails::Setup setup;
    setup.system = kRossler;
    setup.points = 50;
    Trails a, b, c;
    a.start(setup, 5.7, 400);
    b.start(setup, 5.7, 150);
    b.advance(250);  // the same steps, taken in two goes
    CHECK(a.data() == b.data());
    CHECK(a.head() == b.head());
    // A different setting is a different path.
    c.start(setup, 6.5, 400);
    CHECK(a.data() != c.data());
    // Starting again leaves nothing behind from before.
    c.start(setup, 5.7, 400);
    CHECK(a.data() == c.data());
    CHECK(c.generation() == 2);
}

TEST_CASE("attractors: trails are kept round and round, newest at the head") {
    Trails::Setup setup;
    setup.system = kLorenz;
    setup.points = 3;
    Trails trails;
    trails.start(setup, 28.0, 0);
    CHECK(trails.filled() == 1);
    CHECK(trails.head() == 0);
    trails.advance(10);
    CHECK(trails.filled() == 11);
    CHECK(trails.head() == 10);
    // Each place is one step on from the one before it.
    for (int p = 0; p < 3; ++p) {
        const float* before = trails.at(9, p);
        const float* after = trails.at(10, p);
        const Vec3 next = stepped(kLorenz, 28.0, {before[0], before[1], before[2]}, systemInfo(kLorenz).step);
        CHECK(after[0] == doctest::Approx(next.x).epsilon(1e-4));
        CHECK(after[1] == doctest::Approx(next.y).epsilon(1e-4));
        CHECK(after[2] == doctest::Approx(next.z).epsilon(1e-4));
    }
    trails.advance(Trails::kSlots + 5);  // past the end and round again
    CHECK(trails.filled() == Trails::kSlots);
    CHECK(trails.head() == 15);
    CHECK(trails.age() == Trails::kSlots + 15);
}

TEST_CASE("attractors: points launched together start within a hair of each other, then part") {
    for (int system = 0; system < kSystems; ++system) {
        const SystemInfo& info = systemInfo(system);
        CAPTURE(system);
        Trails::Setup setup;
        setup.system = system;
        setup.points = 200;
        setup.together = true;
        Trails trails;
        trails.start(setup, knobStart(system), 0);
        const auto spread = [&] {
            Vec3 low{1e300, 1e300, 1e300}, high{-1e300, -1e300, -1e300};
            for (int p = 0; p < trails.points(); ++p) {
                const float* at = trails.at(trails.head(), p);
                low = {std::min(low.x, double(at[0])), std::min(low.y, double(at[1])), std::min(low.z, double(at[2]))};
                high = {std::max(high.x, double(at[0])), std::max(high.y, double(at[1])), std::max(high.z, double(at[2]))};
            }
            return length(high - low);
        };
        CHECK(spread() < info.reach * 5e-3);
        // Long enough for chaos to have pulled them all over the attractor: about two minutes of watching at most.
        trails.advance(static_cast<int>(120.0 * info.pace / info.step));
        CHECK(spread() > info.reach * 0.5);
        CHECK(trails.breaks() == 0);

        // Another launch starts from another place.
        Trails other;
        setup.launch = 1;
        other.start(setup, knobStart(system), 0);
        const float* a = trails.at(0, 0);
        (void)a;
        Trails first;
        setup.launch = 0;
        first.start(setup, knobStart(system), 0);
        const float* here = first.at(0, 0);
        const float* there = other.at(0, 0);
        CHECK(length(Vec3{here[0] - double(there[0]), here[1] - double(there[1]), here[2] - double(there[2])}) > info.reach * 0.01);
    }
}

TEST_CASE("attractors: the butterfly effect, measured") {
    for (int system = 0; system < kSystems; ++system) {
        const SystemInfo& info = systemInfo(system);
        CAPTURE(system);
        Trails::Setup setup;
        setup.system = system;
        setup.pair = true;
        setup.points = 500;  // ignored: a pair is two
        Trails trails;
        trails.start(setup, knobStart(system), 0);
        CHECK(trails.points() == 2);
        CHECK(trails.slots() == Trails::kPairSlots);
        CHECK(trails.firstSeparation() == doctest::Approx(info.reach * Trails::kPairGap).epsilon(1e-6));
        CHECK(trails.separation() == doctest::Approx(trails.firstSeparation()).epsilon(1e-6));
        REQUIRE(trails.separationLog().size() == 1);
        CHECK(trails.separationLog()[0] == doctest::Approx(std::log10(trails.firstSeparation())).epsilon(1e-4));

        // Within three minutes of watching, the two are nowhere near each other.
        const int steps = static_cast<int>(180.0 * info.pace / info.step);
        double widest = 0.0;
        for (int i = 0; i < steps; i += 50) {
            trails.advance(50);
            widest = std::max(widest, trails.separation());
        }
        CHECK(widest > info.reach * 0.3);
        CHECK(widest / trails.firstSeparation() > 1e5);
        // The record of it is kept short however long it runs, and still starts at the start.
        CHECK(trails.separationLog().size() < 2100);
        CHECK(trails.separationLog().size() > 500);
        CHECK(trails.separationLog()[0] == doctest::Approx(std::log10(trails.firstSeparation())).epsilon(1e-4));
        CHECK(static_cast<long long>(trails.separationLog().size() - 1) * trails.separationStride() <= trails.age());
        CHECK(static_cast<long long>(trails.separationLog().size()) * trails.separationStride() > trails.age() - trails.separationStride());
    }
}

TEST_CASE("attractors: a point that flies off is put back, and its trail is broken there") {
    // Halvorsen's rule sends everything to infinity when its damping is too weak (the slider stops short of that).
    Trails::Setup setup;
    setup.system = kHalvorsen;
    setup.points = 40;
    Trails trails;
    trails.start(setup, 1.4, 100);
    CHECK(trails.breaks() == 0);
    trails.setKnob(0.6);
    trails.advance(6000);
    CHECK(trails.breaks() > 0);
    bool broken = false;
    for (int slot = 0; slot < trails.slots(); ++slot) {
        for (int p = 0; p < trails.points(); ++p) {
            const float* at = trails.at(slot, p);
            CHECK(std::isfinite(at[0]));
            CHECK(std::isfinite(at[1]));
            CHECK(std::isfinite(at[2]));
            CHECK(std::fabs(at[0]) < 1e4f);
            if (at[3] < 0.0f) broken = true;
        }
    }
    CHECK(broken);
}
