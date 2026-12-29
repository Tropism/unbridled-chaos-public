// The rules behind the bifurcation diagram: each takes one number x to the next, and has one
// number of its own (r, say) that sets its character. The diagram is the values x keeps coming
// back to, for every r across the picture.
//
// Plain arithmetic, so the tests can run it on the processor and compare it with what the
// shaders do (step.hlsl has the same sums in double precision).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace uc::modules::bifurcation {

enum Map { kLogistic = 0, kSine, kTent, kQuadratic, kCubic, kMaps };

struct MapInfo {
    const char* name;          // in the list
    const char* formula;       // as plain text
    const char* symbol;        // the letter its own number goes by
    double low, high;          // the stretch of that number worth looking at: the diagram opens on it
    double bottom, top;        // the values x takes over that stretch
    double seedLow, seedHigh;  // runs start from values scattered between these
    double least, most;        // outside these the rule is not followed, and nothing is drawn
    double example;            // a setting of its number for the cobweb to open on
};

inline const MapInfo& mapInfo(int map) {
    static const MapInfo all[kMaps] = {
        {"Logistic map", "next x = r x (1 - x)", "r", 2.5, 4.0, 0.0, 1.0, 0.05, 0.95, -2.0, 4.0, 3.5},
        {"Sine map", "next x = r sin(pi x)", "r", 0.6, 1.0, 0.0, 1.0, 0.05, 0.95, 0.0, 1.0, 0.85},
        {"Tent map", "next x = r x below a half, r (1 - x) above", "r", 1.0, 2.0, 0.0, 1.0, 0.05, 0.95, 0.0, 2.0, 1.5},
        {"Mandelbrot's rule on the real line", "next x = x x + c", "c", -2.0, 0.25, -2.0, 2.0, -0.4, 0.4, -2.0, 0.25, -1.3},
        {"Cubic map", "next x = r x (1 - x x)", "r", 0.8, 2.6, -1.0, 1.0, -0.9, 0.9, -2.598076, 2.598076, 2.2},
    };
    return all[map >= 0 && map < kMaps ? map : 0];
}

// A value this far off has flown away for good: it is kept here, out of every picture.
constexpr double kAway = 1e6;

constexpr double kPi = 3.14159265358979323846;

// sin(pi x) for x from 0 to 1, by a sum of powers: the graphics card has no sine in double
// precision, so this is how step.hlsl does it, and it is good to 15 figures.
inline double sinPi(double x) {
    const double u = (x - 0.5) * kPi, w = u * u;  // sin(pi x) = cos(pi (x - 1/2))
    // 1 - w/2! + w^2/4! - ... + w^12/24!, from the far end. (The same numbers as step.hlsl.)
    double sum = 1.6117375710961184e-24;
    for (const double next :
         {-8.896791392450574e-22, 4.110317623312165e-19, -1.5619206968586225e-16, 4.779477332387385e-14, -1.1470745597729725e-11,
          2.08767569878681e-09, -2.755731922398589e-07, 2.48015873015873e-05, -0.001388888888888889, 0.041666666666666664, -0.5})
        sum = sum * w + next;
    return sum * w + 1.0;
}

// One go of the rule.
inline double apply(int map, double p, double x) {
    const MapInfo& info = mapInfo(map);
    if (!(p >= info.least && p <= info.most) || !(std::fabs(x) < kAway)) return kAway;
    double next = 0.0;
    switch (map) {
    case kSine:
        next = p * sinPi(x);
        break;
    case kTent:
        next = x < 0.5 ? p * x : p * (1.0 - x);
        break;
    case kQuadratic:
        next = x * x + p;
        break;
    case kCubic:
        next = p * x * (1.0 - x * x);
        break;
    default:
        next = p * x * (1.0 - x);
        break;
    }
    return std::fabs(next) < kAway ? next : kAway;
}

// How steep the rule is at x: a small difference in x is this many times as large a go later.
inline double slope(int map, double p, double x) {
    switch (map) {
    case kSine:
        return p * kPi * std::cos(kPi * x);
    case kTent:
        return x < 0.5 ? p : -p;
    case kQuadratic:
        return 2.0 * x;
    case kCubic:
        return p * (1.0 - 3.0 * x * x);
    default:
        return p * (1.0 - 2.0 * x);
    }
}

// What becomes of a run of the rule in the long run.
struct Fate {
    bool away = false;          // it flies off
    int period = 0;             // it settles into a cycle of this many values (0: no cycle was found)
    double lyapunov = 0.0;      // the Lyapunov exponent: below 0 it settles, above 0 it is chaos
    std::vector<double> cycle;  // the cycle's values, if it is a short one
};

constexpr int kLongestCycle = 4096;  // the longest cycle looked for
constexpr int kCycleKept = 64;       // the longest whose values are listed

// Follows a run from x for `settle` goes, measures it over `measure` more, and looks for a cycle.
inline Fate fateOf(int map, double p, double x, int settle = 20000, int measure = 20000) {
    Fate fate;
    for (int i = 0; i < settle; ++i) x = apply(map, p, x);
    double sum = 0.0;
    for (int i = 0; i < measure; ++i) {
        sum += std::log(std::max(std::fabs(slope(map, p, x)), 1e-300));
        x = apply(map, p, x);
    }
    if (!(std::fabs(x) < kAway)) {
        fate.away = true;
        return fate;
    }
    fate.lyapunov = sum / std::max(measure, 1);
    // A cycle: the first go at which it is back where it was, and is so again a lap later.
    const double close = 1e-7 * std::max(1.0, std::fabs(x));
    const double from = x;
    std::vector<double> lap;
    for (int n = 1; n <= kLongestCycle; ++n) {
        lap.push_back(x);
        x = apply(map, p, x);
        if (std::fabs(x - from) >= close) continue;
        bool again = true;
        double y = x;
        for (int i = 0; i < n && again; ++i) {
            again = std::fabs(y - lap[static_cast<size_t>(i)]) < close * 10.0;
            y = apply(map, p, y);
        }
        if (!again) continue;
        fate.period = n;
        if (n <= kCycleKept) {
            fate.cycle = lap;
            std::sort(fate.cycle.begin(), fate.cycle.end());
        }
        break;
    }
    // (A run that only seems to come back, in the thick of chaos, is not a cycle.)
    if (fate.lyapunov > 0.005) {
        fate.period = 0;
        fate.cycle.clear();
    }
    return fate;
}

// The first `count` values of a run from x, for a graph.
inline std::vector<float> series(int map, double p, double x, int count) {
    std::vector<float> values;
    for (int i = 0; i < count; ++i) {
        values.push_back(static_cast<float>(x));
        x = apply(map, p, x);
    }
    return values;
}

// A well-mixed whole number from a counter (the same as step.hlsl's).
inline uint32_t mixed(uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    n ^= n >> 16;
    return n;
}

// Of the values runs take once settled, for the rule's number from pLow to pHigh, the share that
// lies between vLow and vHigh: how full a picture of that part of the diagram is. A rough
// measure from a few dozen runs, the same every time it is asked.
inline double shareWithin(int map, double pLow, double pHigh, double vLow, double vHigh) {
    const MapInfo& info = mapInfo(map);
    const int columns = 33, runs = 3, settle = 400, counted = 300;
    long long inside = 0, all = 0;
    for (int column = 0; column < columns; ++column) {
        const double p = pLow + (pHigh - pLow) * (column + 0.5) / columns;
        if (!(p >= info.least && p <= info.most)) continue;  // (no rule there: nothing is drawn, so it is not counted)
        for (int run = 0; run < runs; ++run) {
            const double at = mixed(static_cast<uint32_t>(column * runs + run + 1)) / 4294967296.0;
            double x = info.seedLow + (info.seedHigh - info.seedLow) * at;
            for (int i = 0; i < settle; ++i) x = apply(map, p, x);
            for (int i = 0; i < counted; ++i) {
                x = apply(map, p, x);
                inside += x >= vLow && x <= vHigh ? 1 : 0;
            }
            all += counted;
        }
    }
    return all > 0 ? static_cast<double>(inside) / static_cast<double>(all) : 1.0;
}

// How many of the picture's units one unit of x is tall: such that the rule's whole diagram
// fills a picture sixteen wide and nine tall, with a little room above and below.
constexpr double kRoom = 1.08;
inline double plainScale(int map) {
    const MapInfo& info = mapInfo(map);
    return (info.high - info.low) * (9.0 / 16.0) / ((info.top - info.bottom) * kRoom);
}

}  // namespace uc::modules::bifurcation
