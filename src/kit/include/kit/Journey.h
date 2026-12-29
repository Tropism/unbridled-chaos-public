#pragma once
#include "kit/View.h"

namespace uc {

// The way from one view of a flat picture to another that is easiest on the eye: out until both
// places are in sight, across, and in again, all in one sweep. Two views that are nearly the same
// place are simply zoomed between. (The path is van Wijk and Nuij's, "Smooth and efficient zooming and
// panning", 2003: the one along which the picture moves at an even pace as the eye judges it, where a
// zoom of so many times counts the same as a slide of so many screens.)
//
// It is measured in steps. One step zooms the picture kJourneyZoomAStep times, or slides it about
// 0.7 of its own height. Ambient mode and videos are both journeys, travelled at a pace of their own.
//
// Either end may be hundreds of digits deep: the way is worked out from each end's own place, so the
// journey runs into its last view exactly.
class Journey {
public:
    Journey() = default;
    // The view never grows taller than `tallest` on the way (0: no limit).
    Journey(const View2D& from, const View2D& to, double tallest = 0.0);

    double length() const { return length_; }
    // The view `along` the way, from 0 (the first view, exactly as it was given) to length() (the
    // last, likewise). A deep view on the way is measured from the nearer end's place.
    View2D at(double along) const;
    // The tallest the view gets.
    double tallestOnTheWay() const { return tallestSeen_; }

    const View2D& from() const { return from_; }
    const View2D& to() const { return to_; }

private:
    enum class Kind { None, Zoom, Slide, Sweep };
    Kind kind_ = Kind::None;
    View2D from_, to_;
    double length_ = 0.0;
    double tallest_ = 0.0;
    double tallestSeen_ = 0.0;
    // The step from the first view's centre to the last's, and its length.
    double dx_ = 0.0, dy_ = 0.0, apart_ = 0.0;
    // For a sweep (see Journey.cpp).
    double scale_ = 1.0, w0_ = 1.0, w1_ = 1.0, r0_ = 0.0;
};

// What one step of a journey is, as a zoom: about four times.
extern const double kJourneyZoomAStep;

// How long a journey of `length` steps takes at `pace` steps a second, given `ramp` seconds to get up
// to speed and as long to slow down at the end. A short one takes the two ramps and goes slower.
double journeySeconds(double length, double pace, double ramp);
// How far along a journey of `length` steps is, `seconds` after it began, if it is to take `duration`
// seconds in all: gathering speed for `ramp` seconds (half the duration at most), then steady, then
// slowing over as long. 0 before it begins, `length` once it is over.
double journeyAlong(double length, double duration, double ramp, double seconds);

}  // namespace uc
