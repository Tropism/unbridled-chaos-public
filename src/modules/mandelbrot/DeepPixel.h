#pragma once
// One pixel of a deep view, worked out on the processor: deep.hlsl's sums, line for line, for
// graphics that cannot do them (no double precision). The two must be kept in step: the tests
// hold each to the other.

#include <algorithm>
#include <cmath>

namespace uc::modules::mandelbrot {

// What deep.hlsl is handed in its constants and its table.
struct DeepSums {
    const double* path = nullptr;  // the table: two doubles a step, a Julia set's second path after its first
    int iterations = 0;            // how many steps to try before deciding a point is inside
    int power = 2;
    bool julia = false;
    int pathLast = 0;  // the last step the table holds
    int afresh = 0;    // where in the table the path to measure afresh from begins: 0 on the map
};

// The field's value at a point measured from the reference point: -1 inside, else the smoothed
// count of steps it took to leave.
inline float deepValue(const DeepSums& sums, double d0x, double d0y) {
    double dx = 0.0, dy = 0.0;
    double eachX = d0x, eachY = d0y;  // what is added at every step: the pixel's own share of c
    double Zx = 0.0, Zy = 0.0;        // the step of the path z is being measured against
    if (sums.julia) {
        dx = d0x;
        dy = d0y;
        eachX = eachY = 0.0;
        Zx = sums.path[0];
        Zy = sums.path[1];
    }
    double r2 = 0.0;
    int at = 0;
    int n = 0;
    for (; n < sums.iterations; ++n) {
        if (sums.power > 2) {
            const double wasX = Zx + dx, wasY = Zy + dy;
            double sumX = wasX + Zx, sumY = wasY + Zy;
            double ZkX = Zx, ZkY = Zy;
            for (int k = 2; k < sums.power; ++k) {
                const double nextX = ZkX * Zx - ZkY * Zy, nextY = ZkX * Zy + ZkY * Zx;
                ZkX = nextX;
                ZkY = nextY;
                const double timesX = wasX * sumX - wasY * sumY, timesY = wasX * sumY + wasY * sumX;
                sumX = timesX + ZkX;
                sumY = timesY + ZkY;
            }
            const double newX = dx * sumX - dy * sumY, newY = dx * sumY + dy * sumX;
            dx = newX + eachX;
            dy = newY + eachY;
        } else {
            const double sx = 2.0 * Zx + dx, sy = 2.0 * Zy + dy;
            const double newX = sx * dx - sy * dy + eachX, newY = sx * dy + sy * dx + eachY;
            dx = newX;
            dy = newY;
        }
        ++at;
        Zx = sums.path[2 * at];
        Zy = sums.path[2 * at + 1];
        const double zx = Zx + dx, zy = Zy + dy;
        const double zBig = std::max(std::abs(zx), std::abs(zy));
        if (zBig > 181.0) {
            r2 = zx * zx + zy * zy;
            if (r2 > 65536.0) break;
        }
        const int last = at < sums.afresh ? sums.afresh - 1 : sums.pathLast;
        if (zBig < std::max(std::abs(dx), std::abs(dy)) || at >= last) {
            dx = zx;
            dy = zy;
            at = sums.afresh;
            Zx = Zy = 0.0;
        }
    }
    if (n >= sums.iterations) return -1.0f;
    float smooth = std::log2(0.5f * std::log2(static_cast<float>(r2)));
    if (sums.power > 2) smooth /= std::log2(static_cast<float>(sums.power));  // a higher power throws points outwards faster
    return std::max(0.0f, static_cast<float>(n + 1) + 1.0f - smooth);
}

}  // namespace uc::modules::mandelbrot
