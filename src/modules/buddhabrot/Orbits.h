#pragma once
// The Buddhabrot's sums. The rule is the Mandelbrot set's: a number c is picked, and a run starts
// at c and goes on by z squared plus c. The Mandelbrot set colours c by how long its run lasts
// before it flies away. The Buddhabrot keeps c dark and lights every place the run visits on the
// way: a count, over millions of runs, of where they have been.
//
// step.hlsl is the same sums for the graphics card (in floats); the tests count a picture with
// these, in doubles, and hold the card's to it.
#include <algorithm>
#include <cmath>

namespace uc::modules::buddhabrot {

// Where c is picked from: evenly from the square this far each way from the middle...
constexpr double kBox = 3.0;
// ...of which every c within this of the middle is used (the Mandelbrot set is well inside it, and
// a run starting further out than this flies straight off)...
constexpr double kWhole = 2.0;
// ...and fewer and fewer of those further out, none at kBox: so that the glow of the runs that
// leave at once fades away, and does not stop at an edge.

// A run is followed until it is 10 from the middle. (Once it is more than 2 away it never comes
// back; followed this much further, the last of it trails off beyond the picture.)
constexpr double kFar = 10.0;
// The longest a run can be asked to be.
constexpr int kLongest = 5000;

// The share of the c picked at this place that are used.
template <typename Real>
Real shareUsed(Real re, Real im) {
    const Real away = std::sqrt(re * re + im * im);
    const Real t = std::min(std::max((Real(kBox) - away) / Real(kBox - kWhole), Real(0)), Real(1));
    return t * t * (Real(3) - Real(2) * t);
}

// Whether c is in the Mandelbrot set's heart-shaped body or the round bulb to its left, where no
// run ever flies away: known from where c is, without running it.
template <typename Real>
bool inTheBody(Real re, Real im) {
    const Real q = (re - Real(0.25)) * (re - Real(0.25)) + im * im;
    if (q * (q + (re - Real(0.25))) <= Real(0.25) * im * im) return true;
    return (re + Real(1)) * (re + Real(1)) + im * im <= Real(0.0625);
}

// One go: z squared plus c.
template <typename Real>
void moved(Real& re, Real& im, Real cRe, Real cIm) {
    const Real next = (re * re - im * im) + cRe;
    im = (Real(2) * re * im) + cIm;
    re = next;
}

// How many places a run from c visits before it flies away: c itself is the first. 0 if it has
// not flown after `longest` of them.
template <typename Real>
int lasts(Real cRe, Real cIm, int longest) {
    Real re = cRe, im = cIm;
    for (int n = 1; n <= longest; ++n) {
        moved(re, im, cRe, cIm);
        if (re * re + im * im > Real(kFar * kFar)) return n;
    }
    return 0;
}

}  // namespace uc::modules::buddhabrot
