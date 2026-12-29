#pragma once
// Newton's method for an equation whose answers are put where the user likes.
//
// The equation is (z - r1)(z - r2)...(z - rn) = 0, so its answers (its roots) are r1 to rn, and
// they are the settings. Newton's method takes a guess z and makes a better one,
//
//     z  ->  z - stride * p(z) / p'(z)
//
// (stride 1 is the method itself). For a product like this, p'(z) / p(z) is simply the sum of
// 1 / (z - r) over the roots, each counted as many times as it is a root, so no powers are needed
// and the roots can be anywhere. The same sums as field.hlsl, which the tests hold it to.

#include <cmath>

namespace uc::modules::roots {

const int kMostRoots = 8;
const int kFewestRoots = 2;
const float kGroup = 1024.0f;  // a field value is the root's number times this, plus the goes it took
const int kMostGoes = 1000;    // so the goes stay below kGroup
const float kClose = 1e-6f;    // a guess nearer a root than this (the distance squared) has arrived

struct Root {
    double x = 0.0, y = 0.0;
    int times = 1;  // how many times over it is an answer (2: a double root)
};

struct Equation {
    Root roots[kMostRoots];
    int count = 0;
    double stride = 1.0;  // how much of Newton's step is taken each go
};

// The answers of z^count = 1: evenly round a circle of radius 1, the first at 1.
inline Equation ring(int count, double stride = 1.0) {
    Equation e;
    e.count = count < kFewestRoots ? kFewestRoots : (count > kMostRoots ? kMostRoots : count);
    e.stride = stride;
    for (int k = 0; k < e.count; ++k) {
        const double angle = 6.283185307179586 * k / e.count;
        e.roots[k] = {std::cos(angle), std::sin(angle), 1};
    }
    return e;
}

// The equation with every number rounded to single precision, as the card is given it. (The
// card and the processor then work from the very same numbers.)
inline Equation rounded(Equation e) {
    for (int k = 0; k < e.count; ++k) {
        e.roots[k].x = static_cast<double>(static_cast<float>(e.roots[k].x));
        e.roots[k].y = static_cast<double>(static_cast<float>(e.roots[k].y));
    }
    e.stride = static_cast<double>(static_cast<float>(e.stride));
    return e;
}

// What a guess at (x, y) needs to know: which root is nearest, how near (the distance squared),
// and the sum of 1 / (z - r) over the roots, which is p'/p.
template <typename Real>
struct Looked {
    int nearest = 0;
    float distance2 = 3e38f;
    Real sumX = 0, sumY = 0;
};

template <typename Real>
Looked<Real> look(const Equation& e, Real x, Real y) {
    Looked<Real> seen;
    for (int k = 0; k < e.count; ++k) {
        const Real dx = x - static_cast<Real>(e.roots[k].x), dy = y - static_cast<Real>(e.roots[k].y);
        const Real m = dx * dx + dy * dy;
        const float d = static_cast<float>(m);
        if (d < seen.distance2) {
            seen.distance2 = d;
            seen.nearest = k;
        }
        if (m > 0) {  // 1 / (dx + i dy) = (dx - i dy) / m
            const Real weight = static_cast<Real>(e.roots[k].times) / m;
            seen.sumX += weight * dx;
            seen.sumY -= weight * dy;
        }
    }
    return seen;
}

// One go of the method from (x, y), given what `look` saw there. False if no step can be taken
// (the slope is level: p' is 0, or the guess has flown off).
template <typename Real>
bool stepFrom(const Equation& e, const Looked<Real>& seen, Real& x, Real& y) {
    const Real size = seen.sumX * seen.sumX + seen.sumY * seen.sumY;
    if (!(size > 0)) return false;
    // z - stride / sum, and 1 / (sx + i sy) = (sx - i sy) / size.
    x -= static_cast<Real>(e.stride) * seen.sumX / size;
    y += static_cast<Real>(e.stride) * seen.sumY / size;
    return true;
}

// The field at (px, py): which root the guesses from there reach, and in how many goes. The
// value is root * kGroup + goes, the goes smoothed (so that the shading has no steps in it), or
// -1 if they have not arrived after `goes` goes.
template <typename Real>
float fieldValue(const Equation& e, int goes, Real px, Real py) {
    Real x = px, y = py;
    float before = 1.0f;
    for (int n = 0; n <= goes; ++n) {
        const Looked<Real> seen = look(e, x, y);
        if (seen.distance2 < kClose) {
            // How far through its last go it crossed the line: from how far outside it was
            // before, and how far inside it is now.
            float part = 0.0f;
            if (n > 0 && seen.distance2 > 0.0f && before > seen.distance2)
                part = (std::log(before) - std::log(kClose)) / (std::log(before) - std::log(seen.distance2));
            part = part < 0.0f ? 0.0f : (part > 1.0f ? 1.0f : part);
            const float taken = n > 0 ? static_cast<float>(n - 1) + part : 0.0f;
            return static_cast<float>(seen.nearest) * kGroup + (taken < kGroup - 1.0f ? taken : kGroup - 1.0f);
        }
        if (n == goes) break;
        before = seen.distance2;
        if (!stepFrom(e, seen, x, y)) return -1.0f;
    }
    return -1.0f;
}

// Which root a field value says was reached (-1: none), and in how many goes.
inline int rootOf(float value) {
    return value < 0.0f ? -1 : static_cast<int>(std::floor(value / kGroup));
}
inline float goesOf(float value) {
    return value < 0.0f ? -1.0f : value - static_cast<float>(rootOf(value)) * kGroup;
}

}  // namespace uc::modules::roots
