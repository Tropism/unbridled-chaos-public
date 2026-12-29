// The six strange attractors: each one's equations of motion, its one setting, and the numbers the
// module needs to show it (how big it is, how fast it goes, where to look from).
//
// Everything here is plain arithmetic on the processor, so the tests can check it directly.
#pragma once
#include <array>
#include <cmath>
#include <cstddef>

namespace uc::modules::attractors {

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};
inline Vec3 operator+(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 operator-(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 operator*(const Vec3& a, double s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline double length(const Vec3& a) {
    return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
}

enum System { kLorenz = 0, kRossler, kAizawa, kThomas, kHalvorsen, kChen, kSystems };

struct SystemInfo {
    const char* name;  // in the list
    // Its one setting. The id is the name in scene files and never changes.
    const char* knobId;
    const char* knobLabel;
    const char* knobHelp;
    double knobLowest, knobHighest, knobStart;

    Vec3 middle;     // what the camera looks at
    double reach;    // roughly how far the attractor stretches from there (at the starting setting)
    Vec3 start;      // a point from which the path soon joins the attractor
    double step;     // the time step of the sums
    double pace;     // how much of the system's own time passes in a second of watching, at speed 1
    double fastest;  // a speed near the top of what its points reach: the far end of the colours
    // The opening view: how far round, how far up (degrees), and how tall the region shown is.
    double turn, tilt, height;
};

// Sizes and speeds were measured by following one path for 120,000 steps at the starting setting. Each
// starting setting is one where the motion is properly chaotic (two points a hair apart are soon nowhere
// near each other): that was measured too, and for Thomas and Halvorsen it is not the value most often
// quoted, at which the motion turns out to be all but regular.
inline const SystemInfo& systemInfo(int system) {
    static const std::array<SystemInfo, kSystems> all = [] {
        std::array<SystemInfo, kSystems> list{};
        SystemInfo* s = nullptr;

        s = &list[kLorenz];
        s->name = "Lorenz";
        s->knobId = "lorenzRho";
        s->knobLabel = "Heating (rho)";
        s->knobHelp =
            "How hard the fluid is heated from below. Under about 24 every point spirals in to one of two resting places; over it "
            "the motion never settles and never repeats. Lorenz used 28.";
        s->knobLowest = 1.0;
        s->knobHighest = 60.0;
        s->knobStart = 28.0;
        s->middle = {0.0, 0.0, 25.0};
        s->reach = 38.0;
        s->start = {1.0, 1.0, 1.0};
        s->step = 0.005;
        s->pace = 0.6;
        s->fastest = 200.0;
        s->turn = -70.0;
        s->tilt = 12.0;
        s->height = 70.0;

        s = &list[kRossler];
        s->name = "R\xC3\xB6ssler";
        s->knobId = "rosslerC";
        s->knobLabel = "Fold (c)";
        s->knobHelp =
            "At 2 the path is one plain loop. Turn it up and the loop doubles, then doubles again, and by about 4.5 it is chaos. "
            "R\xC3\xB6ssler used 5.7.";
        s->knobLowest = 2.0;
        s->knobHighest = 12.0;
        s->knobStart = 5.7;
        s->middle = {0.5, -1.0, 9.0};
        s->reach = 18.0;
        s->start = {1.0, 1.0, 0.0};
        s->step = 0.02;
        s->pace = 5.0;
        s->fastest = 20.0;
        s->turn = -55.0;
        s->tilt = 28.0;
        s->height = 42.0;

        s = &list[kAizawa];
        s->name = "Aizawa";
        s->knobId = "aizawaF";
        s->knobLabel = "Twist (f)";
        s->knobHelp =
            "At 0 the points wind evenly round a doughnut, and two that start together stay together. A little twist breaks "
            "that: under 0.2 chaos comes and goes (0.1 is the usual value), and over 0.25 it takes over.";
        s->knobLowest = 0.0;
        s->knobHighest = 0.5;
        s->knobStart = 0.1;
        s->middle = {0.0, 0.0, 0.74};
        s->reach = 1.7;
        s->start = {0.1, 0.0, 0.0};
        s->step = 0.01;
        s->pace = 2.0;
        s->fastest = 5.0;
        s->turn = 20.0;
        s->tilt = 18.0;
        s->height = 4.4;

        s = &list[kThomas];
        s->name = "Thomas";
        s->knobId = "thomasB";
        s->knobLabel = "Friction (b)";
        s->knobHelp =
            "How strongly the motion is damped. With less the path wanders further through a maze of cells; with more it shrinks "
            "to a simple loop and, by 0.33, stops. Chaos comes and goes along the way: it is strong at 0.18 and at 0.1.";
        s->knobLowest = 0.1;
        s->knobHighest = 0.32;
        s->knobStart = 0.18;
        s->middle = {0.0, 0.0, 0.0};
        s->reach = 4.7;
        s->start = {1.1, 1.1, -0.01};
        s->step = 0.05;
        s->pace = 8.0;
        s->fastest = 1.6;
        s->turn = 30.0;
        s->tilt = 22.0;
        s->height = 11.5;

        s = &list[kHalvorsen];
        s->name = "Halvorsen";
        s->knobId = "halvorsenA";
        s->knobLabel = "Damping (a)";
        s->knobHelp =
            "How strongly the motion is damped. Up to about 1.5 it is wildly chaotic; with more it calms to an almost regular "
            "weave. The three wings are the same shape, each a third of a turn from the last.";
        s->knobLowest = 1.3;
        s->knobHighest = 2.5;
        s->knobStart = 1.4;
        s->middle = {-3.5, -3.5, -3.5};
        s->reach = 13.0;
        s->start = {-1.48, -1.51, 2.04};
        s->step = 0.005;
        s->pace = 0.6;
        s->fastest = 90.0;
        s->turn = 45.0;
        s->tilt = 35.26;
        s->height = 31.0;

        s = &list[kChen];
        s->name = "Chen";
        s->knobId = "chenC";
        s->knobLabel = "Drive (c)";
        s->knobHelp =
            "A cousin of Lorenz's equations with a tighter, more tangled pair of wings. 28 is the usual value; just past it the "
            "tangle gives way to a plain loop.";
        s->knobLowest = 22.0;
        s->knobHighest = 30.0;
        s->knobStart = 28.0;
        s->middle = {0.0, 0.0, 27.0};
        s->reach = 44.0;
        s->start = {-0.1, 0.5, -0.6};
        s->step = 0.002;
        s->pace = 0.3;
        s->fastest = 400.0;
        s->turn = -65.0;
        s->tilt = 10.0;
        s->height = 84.0;
        return list;
    }();
    return all[static_cast<size_t>(system >= 0 && system < kSystems ? system : 0)];
}

// Which way, and how fast, a point at p is moving.
inline Vec3 flow(int system, double k, const Vec3& p) {
    const double x = p.x, y = p.y, z = p.z;
    switch (system) {
    case kRossler:
        return {-y - z, x + 0.2 * y, 0.2 + z * (x - k)};
    case kAizawa: {
        const double a = 0.95, b = 0.7, c = 0.6, d = 3.5, e = 0.25;
        return {(z - b) * x - d * y, d * x + (z - b) * y,
                c + a * z - z * z * z / 3.0 - (x * x + y * y) * (1.0 + e * z) + k * z * x * x * x};
    }
    case kThomas:
        return {std::sin(y) - k * x, std::sin(z) - k * y, std::sin(x) - k * z};
    case kHalvorsen:
        return {-k * x - 4.0 * y - 4.0 * z - y * y, -k * y - 4.0 * z - 4.0 * x - z * z, -k * z - 4.0 * x - 4.0 * y - x * x};
    case kChen: {
        const double a = 35.0, b = 3.0;
        return {a * (y - x), (k - a) * x - x * z + k * y, x * y - b * z};
    }
    case kLorenz:
    default:
        return {10.0 * (y - x), x * (k - z) - y, x * y - (8.0 / 3.0) * z};
    }
}

// Where a point at p is one time step h later (the classic fourth-order Runge-Kutta rule).
inline Vec3 stepped(int system, double k, const Vec3& p, double h) {
    const Vec3 a = flow(system, k, p);
    const Vec3 b = flow(system, k, p + a * (h * 0.5));
    const Vec3 c = flow(system, k, p + b * (h * 0.5));
    const Vec3 d = flow(system, k, p + c * h);
    return p + (a + b * 2.0 + c * 2.0 + d) * (h / 6.0);
}

}  // namespace uc::modules::attractors
