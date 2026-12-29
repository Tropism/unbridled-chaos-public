// The maps behind the density pictures: each takes a point of the plane to another, and a picture is
// where one point lands when that is done millions of times over.
//
// Plain arithmetic, written once for any number type, so the tests can run it on the processor and
// compare it with what the shader does.
#pragma once
#include <cmath>
#include <cstdint>

namespace uc::modules::density {

enum Map { kClifford = 0, kDeJong, kSvensson, kDream, kMaps };

struct MapInfo {
    const char* name;     // in the list
    const char* formula;  // shown under it, as plain text
    double a, b, c, d;    // a setting of its four numbers known to give a good picture
};

inline const MapInfo& mapInfo(int map) {
    static const MapInfo all[kMaps] = {
        {"Clifford", "x' = sin(a y) + c cos(a x),  y' = sin(b x) + d cos(b y)", -1.4, 1.6, 1.0, 0.7},
        {"De Jong", "x' = sin(a y) - cos(b x),  y' = sin(c x) - cos(d y)", 1.4, -2.3, 2.4, -2.1},
        {"Svensson", "x' = d sin(a x) - sin(b y),  y' = c cos(a x) + cos(b y)", 1.5, -1.8, 1.6, 0.9},
        {"Fractal Dream", "x' = sin(b y) + c sin(b x),  y' = sin(a x) + d sin(a y)", -0.966918, 2.879879, 0.765145, 0.744728},
    };
    return all[map >= 0 && map < kMaps ? map : 0];
}

// The four numbers each go from minus this to this.
const double kWidestNumber = 3.0;

struct Numbers {
    double a = 0.0, b = 0.0, c = 0.0, d = 0.0;
};

// One go of the map: where the point (x, y) lands.
template <class T>
inline void applyMap(int map, T a, T b, T c, T d, T& x, T& y) {
    using std::cos;
    using std::sin;
    T nx, ny;
    switch (map) {
    case kDeJong:
        nx = sin(a * y) - cos(b * x);
        ny = sin(c * x) - cos(d * y);
        break;
    case kSvensson:
        nx = d * sin(a * x) - sin(b * y);
        ny = c * cos(a * x) + cos(b * y);
        break;
    case kDream:
        nx = sin(y * b) + c * sin(x * b);
        ny = sin(x * a) + d * sin(y * a);
        break;
    case kClifford:
    default:
        nx = sin(a * y) + c * cos(a * x);
        ny = sin(b * x) + d * cos(b * y);
        break;
    }
    x = nx;
    y = ny;
}

// The furthest any point can land from the middle, each way: every map here is sines and cosines with
// fixed weights, so its picture fits in a known box whatever the point it started from.
inline void furthest(int map, const Numbers& n, double& x, double& y) {
    switch (map) {
    case kDeJong:
        x = 2.0;
        y = 2.0;
        break;
    case kSvensson:
        x = std::fabs(n.d) + 1.0;
        y = std::fabs(n.c) + 1.0;
        break;
    case kDream:
    case kClifford:
    default:
        x = 1.0 + std::fabs(n.c);
        y = 1.0 + std::fabs(n.d);
        break;
    }
}

// What following one point for a while says about a setting of the numbers.
struct Measured {
    bool finite = true;
    double stretch = 0.0;                                     // how fast two neighbouring points part, per go: above 0 is chaos
    double fill = 0.0;                                        // the share of a 48 x 48 grid laid over its box that the point visits
    double left = 0.0, right = 0.0, bottom = 0.0, top = 0.0;  // the box it stays in
};

inline Measured measure(int map, const Numbers& n, int steps = 4000) {
    Measured m;
    double x = 0.1, y = 0.1;
    for (int i = 0; i < 500; ++i) applyMap(map, n.a, n.b, n.c, n.d, x, y);
    const double gap = 1e-7;
    double qx = x + gap, qy = y, total = 0.0;
    m.left = m.right = x;
    m.bottom = m.top = y;
    for (int i = 0; i < steps; ++i) {
        applyMap(map, n.a, n.b, n.c, n.d, x, y);
        applyMap(map, n.a, n.b, n.c, n.d, qx, qy);
        const double apart = std::hypot(qx - x, qy - y);
        if (!(apart > 0.0) || !std::isfinite(apart)) {
            m.finite = apart == 0.0;  // the two fell together: a point that settles, not one that blew up
            m.stretch = -1.0;
            return m;
        }
        total += std::log(apart / gap);
        qx = x + (qx - x) * gap / apart;
        qy = y + (qy - y) * gap / apart;
        m.left = std::fmin(m.left, x);
        m.right = std::fmax(m.right, x);
        m.bottom = std::fmin(m.bottom, y);
        m.top = std::fmax(m.top, y);
    }
    m.stretch = total / steps;
    const double wide = std::fmax(m.right - m.left, 1e-9), tall = std::fmax(m.top - m.bottom, 1e-9);
    bool seen[48 * 48] = {};
    int count = 0;
    for (int i = 0; i < steps; ++i) {
        applyMap(map, n.a, n.b, n.c, n.d, x, y);
        const int cx = static_cast<int>(std::fmin(47.0, std::fmax(0.0, (x - m.left) / wide * 48.0)));
        const int cy = static_cast<int>(std::fmin(47.0, std::fmax(0.0, (y - m.bottom) / tall * 48.0)));
        if (!seen[cy * 48 + cx]) {
            seen[cy * 48 + cx] = true;
            ++count;
        }
    }
    m.fill = count / (48.0 * 48.0);
    return m;
}

// A setting worth looking at: chaotic, and spread over a good part of its box (not a few dots or a thin loop).
inline bool worthLooking(const Measured& m) {
    return m.finite && m.stretch > 0.1 && m.fill > 0.12;
}

// A well-mixed number between -1 and 1 from a counter.
inline double mixedUnit(uint64_t n) {
    n += 0x9E3779B97F4A7C15ull;
    n = (n ^ (n >> 30)) * 0xBF58476D1CE4E5B9ull;
    n = (n ^ (n >> 27)) * 0x94D049BB133111EBull;
    n ^= n >> 31;
    return static_cast<double>(n >> 11) * (2.0 / 9007199254740992.0) - 1.0;
}

// The `turn`-th random setting of a map that is worth looking at: the same turn always gives the same
// numbers. Each is rounded to three places, so what the sliders show is exactly what is used.
inline Numbers randomNumbers(int map, int turn, double range = kWidestNumber) {
    Numbers n;
    for (uint64_t attempt = 0; attempt < 400; ++attempt) {
        const uint64_t at = (static_cast<uint64_t>(turn) * 1000 + attempt) * 4 + static_cast<uint64_t>(map) * 7919;
        n.a = std::round(mixedUnit(at) * range * 1000.0) / 1000.0;
        n.b = std::round(mixedUnit(at + 1) * range * 1000.0) / 1000.0;
        n.c = std::round(mixedUnit(at + 2) * range * 1000.0) / 1000.0;
        n.d = std::round(mixedUnit(at + 3) * range * 1000.0) / 1000.0;
        if (worthLooking(measure(map, n))) return n;
    }
    const MapInfo& info = mapInfo(map);
    return {info.a, info.b, info.c, info.d};
}

}  // namespace uc::modules::density
