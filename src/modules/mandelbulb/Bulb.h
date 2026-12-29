#pragma once
// The Mandelbulb's sums, on the processor: bulb.hlsl does the same for every pixel, and the tests
// hold one to the other. Keep them in step.
//
// The Mandelbrot set is the points c of the plane for which z -> z squared + c, begun at 0, never
// runs away. Squaring a point of the plane doubles its angle and squares its distance from the
// middle. There is no such multiplying for points of space, but Daniel White and Paul Nylander
// (2009) tried the nearest thing: give a point of space its distance r and its two angles, as a
// place on the globe has (theta down from the pole, phi round the equator), and let the "nth
// power" multiply both angles by n and raise r to the nth:
//
//   v^n = r^n (sin(n theta) cos(n phi), sin(n theta) sin(n phi), cos(n theta))
//   r = |v|, theta = arccos(z / r), phi = the angle of (x, y)
//
// The Mandelbulb is the points c of space for which v -> v^n + c, begun at 0, never runs away.
#include "kit/Orbit.h"

#include <algorithm>
#include <cmath>

namespace uc::modules::mandelbulb {

const double kPi = 3.14159265358979323846;

struct Vec {
    double x = 0.0, y = 0.0, z = 0.0;
};
inline Vec operator+(const Vec& a, const Vec& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec operator-(const Vec& a, const Vec& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec operator*(const Vec& a, double s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline double dot(const Vec& a, const Vec& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline double length(const Vec& a) {
    return std::sqrt(dot(a, a));
}
inline Vec unit(const Vec& a) {
    const double size = length(a);
    return size > 0.0 ? a * (1.0 / size) : Vec{0.0, 0.0, 1.0};
}

// A point this far from the middle is on its way out for good. (Well beyond where that is first
// certain, which is `reach` below: the estimate of distance is truer the further out it is made.)
const double kBailout = 4.0;
const double kLeastPower = 2.0, kMostPower = 12.0;
// (With only two goes and a power below 3, parts of the thing drawn reach past the ball that is
// taken to hold the bulb, and show as flat patches. Three is the fewest that never do.)
const int kFewestGoes = 3, kMostGoes = 40;

// White and Nylander's nth power of a point of space.
inline Vec powered(const Vec& v, double n) {
    const double r = length(v);
    if (!(r > 1e-300)) return {};
    // (By the arc tangent, not the arc cosine of z / r: near the pole the cosine is all but 1 and
    // single precision, which the card uses, loses the angle in it.)
    const double theta = std::atan2(std::sqrt(v.x * v.x + v.y * v.y), v.z);
    const double phi = (v.x == 0.0 && v.y == 0.0) ? 0.0 : std::atan2(v.y, v.x);
    const double size = std::pow(r, n), across = std::sin(n * theta);
    return {size * across * std::cos(n * phi), size * across * std::sin(n * phi), size * std::cos(n * theta)};
}

// No point of the bulb is further from the middle than this: beyond it every go takes the point
// further out. (|v^n| is |v|^n, as for complex numbers, so the Mandelbrot set's argument holds: 2
// for the power 2, and less for higher powers.)
inline double reach(double power) {
    return std::pow(2.0, 1.0 / (std::max(power, 1.01) - 1.0));
}

// What becomes of a point c.
struct Fate {
    bool stays = true;      // it had not run away after all the goes it was given
    int goes = 0;           // how many it took to run away (or all of them)
    double nearest = 0.0;   // the nearest it came to the middle on the way
    double distance = 0.0;  // about how far c is from the bulb (0 if it stays): see below
};

// Follows c for at most `most` goes. The distance is an estimate, of the kind Hart, Sandin and
// Kauffman used (1989):
// alongside the point, a number that says how fast the point moves when c is nudged (it grows by
// n r^(n-1) each go, as the slope of a power does); once the point is far out,
// half of r ln r over that number is about the distance from c to the nearest point that stays.
// It is what lets a line of sight be followed in long strides: see `march`.
inline Fate fateOf(const Vec& c, double power, int most) {
    Fate fate;
    Vec v = c;
    double r = length(v), slope = 1.0;
    fate.nearest = r;
    while (fate.goes < most && r <= kBailout) {
        slope = power * std::pow(r, power - 1.0) * slope + 1.0;
        v = powered(v, power) + c;
        r = length(v);
        fate.nearest = std::min(fate.nearest, r);
        ++fate.goes;
    }
    fate.stays = !(r > kBailout);
    fate.distance = fate.stays ? 0.0 : 0.5 * std::log(r) * r / slope;
    return fate;
}

// ---- Following a line of sight ----

const int kMostStrides = 400;
// A stride is this share of the estimated distance: the estimate is not a promise, and a line that
// overshoots goes through the surface.
const double kStride = 0.7;
// The surface is reached when it is nearer than this share of what one pixel spans at that range:
// so a picture with more pixels, or a closer view, shows a finer surface.
const double kFine = 0.5;
// ...but never finer than single precision can tell apart, on the card.
const double kFinest = 2e-7;
// The room left round the bulb where lines of sight begin and end.
const double kMargin = 0.05;

struct Hit {
    bool hit = false;
    bool within = false;  // the line began inside the bulb, or touching it
    double range = 0.0;   // how far along the line
    Vec at;
    Fate fate;          // of the place reached
    int strides = 0;    // how many it took
    double fine = 0.0;  // how near counted as reached, there
};

// Follows the line from `origin` along `direction` (of length 1) until it reaches the bulb or
// leaves the ball that holds it. `pixelAngle` is the angle between neighbouring pixels' lines.
inline Hit march(const Vec& origin, const Vec& direction, double power, int most, double pixelAngle) {
    Hit out;
    const double bound = reach(power) + kMargin;
    const double along = dot(origin, direction), inside = along * along - (dot(origin, origin) - bound * bound);
    if (!(inside > 0.0)) return out;
    const double root = std::sqrt(inside), leave = -along + root;
    if (!(leave > 0.0)) return out;
    double range = std::max(-along - root, 0.0);
    for (int i = 0; i < kMostStrides; ++i) {
        const Vec at = origin + direction * range;
        const Fate fate = fateOf(at, power, most);
        const double fine = std::max(range * pixelAngle * kFine, kFinest);
        out.strides = i + 1;
        if (fate.distance < fine) {
            out.hit = true;
            out.within = i == 0 && range == 0.0;
            out.range = range;
            out.at = at;
            out.fate = fate;
            out.fine = fine;
            return out;
        }
        range += fate.distance * kStride;
        if (range > leave) return out;
    }
    // Out of strides: a line that skims the surface, creeping. What it is skimming is shown.
    out.hit = true;
    out.range = range;
    out.at = origin + direction * range;
    out.fate = fateOf(out.at, power, most);
    out.fine = std::max(range * pixelAngle * kFine, kFinest);
    return out;
}

// ---- The camera ----

// How far the camera is from what it circles, for a view of this height, and the other way about
// (kit/Orbit.h: the view's height is what is seen at that range).
inline double rangeOf(double viewHeight) {
    return viewHeight * 0.5 / std::tan(kOrbitFieldOfView * kPi / 360.0);
}
inline double viewAtRange(double range) {
    return range * 2.0 * std::tan(kOrbitFieldOfView * kPi / 360.0);
}
// The angle between neighbouring pixels' lines of sight, in a picture this many pixels tall.
inline double pixelAngleOf(double pictureHeight) {
    return 2.0 * std::tan(kOrbitFieldOfView * kPi / 360.0) / std::max(pictureHeight, 1.0);
}
// From what is circled towards the camera (kit/Orbit.h's turn and tilt).
inline Vec outward(double turn, double tilt) {
    const double round = turn * kPi / 180.0, up = std::min(std::max(tilt, -kSteepestTilt), kSteepestTilt) * kPi / 180.0;
    return {std::cos(up) * std::cos(round), std::cos(up) * std::sin(round), std::sin(up)};
}

// How many goes suit a picture: more as a pixel spans less of the bulb, since each go more
// brings out finer bumps, and bumps finer than a pixel only make it speckled. `span` is what one
// pixel spans at the range of what is circled.
inline int goesFor(double span, double power) {
    // (A higher power makes finer bumps at each go, so needs fewer of them.)
    const double each = std::log(std::max(power, 2.0)) / std::log(8.0);
    const double goes = 4.0 + 0.72 * std::log2(std::max(1.0 / std::max(span, 1e-12), 1.0)) / std::max(each, 0.4);
    return static_cast<int>(std::min(std::max(std::round(goes), 5.0), static_cast<double>(kMostGoes)));
}

// The view that shows the whole bulb, whatever the power: the low powers' bulbs are bigger.
inline double wholeView(double power) {
    return 2.75 * reach(power);
}

}  // namespace uc::modules::mandelbulb
