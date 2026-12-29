#pragma once
#include <cmath>
#include <utility>
#include <vector>

namespace uc::modules::mandelbrot {

// How far a point's orbit gets before it is counted as escaped (the square of the distance).
// Far larger than the 4 that proves escape, because the smooth colouring below needs the room.
const double kEscapeSquared = 65536.0;

// The rule that is applied over and over. Each takes a point z and a constant c and gives the next z.
enum class Formula {
    Mandelbrot = 0,   // z*z + c
    Multibrot = 1,    // z to a higher whole power, + c
    BurningShip = 2,  // as the Mandelbrot rule, but z's two parts are made positive before squaring
    Newton = 3,       // not an escape at all: Newton's method hunting for the roots of z^n = 1 (see newtonValue)
};
const int kFormulas = 4;
const int kLowestPower = 3, kHighestPower = 8;  // for Multibrot and Newton; the Mandelbrot rule is power 2

// Everything that decides the picture apart from the view.
struct Recipe {
    Formula formula = Formula::Mandelbrot;
    int power = 2;       // Multibrot: the power z is raised to. Newton: how many roots. Otherwise 2.
    bool julia = false;  // false: the map, where each point is a c and z starts at 0.
                         // true: one Julia set, where each point is a starting z and c is fixed.
    double cx = 0.0;     // the fixed c of a Julia set
    double cy = 0.0;
    int iterations = 256;
};

// One step of the rule: z becomes f(z) + c. The same sums as field.hlsl, in the same order.
template <typename Real>
inline void step(Formula formula, int power, Real& x, Real& y, Real cx, Real cy) {
    if (formula == Formula::Multibrot) {
        Real zr = x, zi = y;  // z, multiplied by itself power - 1 times
        for (int k = 1; k < power; ++k) {
            const Real t = zr * x - zi * y;
            zi = zr * y + zi * x;
            zr = t;
        }
        x = zr + cx;
        y = zi + cy;
    } else if (formula == Formula::BurningShip) {
        // With y growing upwards, as everywhere in this program, the minus sign is what puts the ship
        // the right way up.
        const Real xy = x * y;
        const Real newY = Real(-2) * (xy < Real(0) ? -xy : xy) + cy;
        x = x * x - y * y + cx;
        y = newY;
    } else {
        const Real newY = Real(2) * x * y + cy;
        x = x * x - y * y + cx;
        y = newY;
    }
}

// The field at the point (px, py), worked out on the processor. It is the same calculation as
// field.hlsl, line for line, and the tests check that the two agree.
//
// z is replaced by f(z) + c over and over. If z never gets far from 0, the answer is -1 ("inside").
// Otherwise the answer is how many steps the escape took, with a fractional part worked out from how
// far past the boundary the last step landed, so the values (and colours) change smoothly from one
// point to the next and not in visible steps.
template <typename Real>
float escapeValue(const Recipe& recipe, Real px, Real py) {
    Real x = 0, y = 0, cx = px, cy = py;
    if (recipe.julia) {
        x = px;
        y = py;
        cx = Real(recipe.cx);
        cy = Real(recipe.cy);
    } else if (recipe.formula == Formula::Mandelbrot) {
        // Two big regions known to be inside the set, the heart-shaped body and the disc to its left.
        // Testing for them first saves running the full count for every point in them.
        const Real q = (cx - Real(0.25)) * (cx - Real(0.25)) + cy * cy;
        if (q * (q + (cx - Real(0.25))) <= Real(0.25) * cy * cy) return -1.0f;
        if ((cx + Real(1)) * (cx + Real(1)) + cy * cy <= Real(0.0625)) return -1.0f;
    }

    for (int n = 0; n < recipe.iterations; ++n) {
        step(recipe.formula, recipe.power, x, y, cx, cy);
        const Real distance = x * x + y * y;
        if (distance > Real(kEscapeSquared)) {
            const float distanceSquared = static_cast<float>(distance);
            float smooth = std::log2(0.5f * std::log2(distanceSquared));
            // A higher power throws points outwards faster, so the fraction is measured in its own steps.
            if (recipe.formula == Formula::Multibrot) smooth /= std::log2(static_cast<float>(recipe.power));
            const float value = static_cast<float>(n + 1) + 1.0f - smooth;
            return value > 0.0f ? value : 0.0f;
        }
    }
    return -1.0f;
}

// ---- Newton's method ----
// A Newton field's value says two things at once: which root the point ended at, and how long it took.
// It is root * kNewtonGroup + steps, with the steps always below kNewtonGroup.
const float kNewtonGroup = 1024.0f;
const int kNewtonMost = 1000;      // so the iteration limit stays below kNewtonGroup
const float kNewtonClose = 1e-3f;  // a step shorter than this (squared) means the point has arrived

// One step of Newton's method for z^power = 1: z becomes z - (z^power - 1) / (power * z^(power-1)),
// which tidies to ((power - 1) * z + (1/z)^(power-1)) / power. False where no step can be taken (z = 0).
//
// It is worked out through 1/z, and not through z^(power-1), for a reason: a point near the middle is
// thrown a very long way out by its first step, and from out there z^(power-1) is too big for single
// precision to hold. 1/z of a far point just fades to nothing, which is the right answer.
template <typename Real>
inline bool newtonStep(int power, Real& x, Real& y) {
    const Real m = x * x + y * y;
    if (!(m > Real(0))) return false;
    const Real ux = x / m, uy = -y / m;  // 1/z
    Real wr = ux, wi = uy;               // (1/z)^(power-1)
    for (int k = 2; k < power; ++k) {
        const Real t = wr * ux - wi * uy;
        wi = wr * uy + wi * ux;
        wr = t;
    }
    x = (Real(power - 1) * x + wr) / Real(power);
    y = (Real(power - 1) * y + wi) / Real(power);
    return true;
}

// The Newton field at (px, py): the same calculation as newton.hlsl, line for line.
//
// Newton's method is a way of finding where an equation is solved: guess, and the rule gives a better
// guess. Here the equation is z^power = 1, which has `power` answers (roots) spaced evenly round a
// circle. Every starting point is followed until it settles on one of them. Which root it reaches
// decides the colour family; how many steps it took (smoothed, like the escape count) shades it.
// -1 if it had not settled when the steps ran out.
template <typename Real>
float newtonValue(int power, int iterations, Real px, Real py) {
    Real x = px, y = py;
    float before = 1.0f;  // the step before, squared; 1 stands in for the one before the first
    for (int n = 0; n < iterations; ++n) {
        const Real ox = x, oy = y;
        if (!newtonStep(power, x, y)) return -1.0f;
        const float size = static_cast<float>((x - ox) * (x - ox) + (y - oy) * (y - oy));
        if (size < kNewtonClose) {
            // How far through this last step the point "arrived": 0 if the step before only just missed,
            // towards 1 if this one only just made it. It joins the whole steps up smoothly.
            float fraction = 0.0f;
            if (size > 0.0f) fraction = (std::log(kNewtonClose) - std::log(before)) / (std::log(size) - std::log(before));
            fraction = fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
            // Which root: they sit at equal angles round the circle, the first at angle 0.
            const float turn = std::atan2(static_cast<float>(y), static_cast<float>(x)) / 6.2831853f;
            float root = std::floor(turn * static_cast<float>(power) + 0.5f);
            if (root < 0.0f) root += static_cast<float>(power);
            if (root >= static_cast<float>(power)) root -= static_cast<float>(power);
            const float steps = static_cast<float>(n) + fraction;
            return root * kNewtonGroup + (steps < kNewtonGroup - 1.0f ? steps : kNewtonGroup - 1.0f);
        }
        before = size;
    }
    return -1.0f;
}

// The path a point takes: where z is after each step, starting from (x, y), for a constant c. It stops
// after `most` steps or once z has plainly left (the last point is then the first one outside). Under
// Newton's method nothing leaves for good (a point thrown far off walks back in), so that path stops
// only when it arrives.
inline std::vector<std::pair<double, double>> orbit(Formula formula, int power, double x, double y, double cx, double cy, int most) {
    std::vector<std::pair<double, double>> path;
    path.emplace_back(x, y);
    for (int n = 0; n < most; ++n) {
        if (formula == Formula::Newton) {
            const double ox = x, oy = y;
            if (!newtonStep(power, x, y)) break;
            if ((x - ox) * (x - ox) + (y - oy) * (y - oy) < 1e-24) break;  // arrived: nothing more to see
        } else {
            step(formula, power, x, y, cx, cy);
        }
        if (formula == Formula::Newton ? !(std::isfinite(x) && std::isfinite(y)) : !(x * x + y * y < 1e12)) {  // also stops on not-a-number
            if (std::isfinite(x) && std::isfinite(y)) path.emplace_back(x, y);
            break;
        }
        path.emplace_back(x, y);
    }
    return path;
}

// The iteration limit used when a scene leaves it to us: more as the view gets deeper, because the
// deeper the zoom, the longer points near the edge take to escape.
inline int automaticIterations(double viewHeight) {
    const double depth = std::log2(3.0 / viewHeight);  // how many doublings in from the opening view
    const double count = 256.0 + 48.0 * std::pow(depth > 0.0 ? depth : 0.0, 1.5);
    return static_cast<int>(count < 100000.0 ? count : 100000.0);
}
// Newton's method settles far sooner than an escape takes, so it starts with fewer.
inline int automaticNewtonIterations(double viewHeight) {
    const int count = automaticIterations(viewHeight) / 2;
    return count < kNewtonMost ? count : kNewtonMost;
}

}  // namespace uc::modules::mandelbrot
