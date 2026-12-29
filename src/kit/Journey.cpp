#include "kit/Journey.h"

#include <algorithm>
#include <cmath>

namespace uc {

namespace {

// How a zoom is weighed against a slide. At 1.4 (the paper's own finding of what people like), a
// journey zooms out a little further than is needed just to see both ends.
const double kRho = 1.4;
// Two views whose centres are closer than this much of the taller one's height are the same place
// seen at two sizes: the way between them is a zoom about the one point they share.
const double kSamePlace = 1e-6;

// The logarithms of sinh and cosh, which themselves overflow a double long before a deep journey ends
// (a dive of 300 digits has cosh of about 700 on the way).
double logCosh(double x) {
    x = std::fabs(x);
    return x + std::log1p(std::exp(-2.0 * x)) - std::log(2.0);
}
double logSinh(double x) {  // for x > 0; -infinity at 0
    if (x < 1e-5) return std::log(x);
    return x + std::log1p(-std::exp(-2.0 * x)) - std::log(2.0);
}

}  // namespace

const double kJourneyZoomAStep = std::exp(kRho);

Journey::Journey(const View2D& from, const View2D& to, double tallest) : from_(from), to_(to), tallest_(tallest) {
    const double h0 = from.height, h1 = to.height;
    tallestSeen_ = std::max(h0, h1);
    if (!(h0 > 0.0) || !(h1 > 0.0) || !std::isfinite(h0) || !std::isfinite(h1)) return;
    // The step between the two centres, taken to every digit before it is made a double.
    const BigPoint a = exactCentre(from), b = exactCentre(to);
    dx_ = (b.x - a.x).toDouble();
    dy_ = (b.y - a.y).toDouble();
    apart_ = std::hypot(dx_, dy_);
    scale_ = std::max(h0, h1);
    w0_ = h0 / scale_;
    w1_ = h1 / scale_;
    const double d = apart_ / scale_;
    if (!std::isfinite(d)) return;

    if (d < kSamePlace) {
        const double zoom = std::fabs(std::log(h1 / h0));
        if (zoom > 1e-12) {
            kind_ = Kind::Zoom;
            length_ = zoom / kRho;
        } else if (apart_ > 0.0) {
            kind_ = Kind::Slide;
            length_ = kRho * d;
        }
        return;
    }
    // The sweep. With heights w and distance u along the line between the centres, in units of the
    // taller view's height, the paper's path is
    //     w(s) = w0 cosh(r0) / cosh(rho s + r0)
    //     u(s) = (w0 / rho^2) sinh(rho s) / cosh(rho s + r0)
    // from s = 0 to S = (r1 - r0) / rho. (The second is the paper's formula with its two terms
    // brought together, which is what lets it be worked out in logarithms.) What is left to go is
    //     u(S) - u(s) = (w1 / rho^2) sinh(rho (S - s)) / cosh(rho s + r0)
    // and that is the one used for the second half, so that the last view is run into exactly.
    const double rho2 = kRho * kRho;
    const double b0 = (w1_ * w1_ - w0_ * w0_) / (2.0 * w0_ * rho2 * d) + rho2 * d / (2.0 * w0_);
    const double b1 = (w1_ * w1_ - w0_ * w0_) / (2.0 * w1_ * rho2 * d) - rho2 * d / (2.0 * w1_);
    const double r0 = std::asinh(-b0), r1 = std::asinh(-b1);
    if (!std::isfinite(r0) || !std::isfinite(r1) || !(r1 > r0)) return;  // (never seen; the picture then goes straight there)
    kind_ = Kind::Sweep;
    r0_ = r0;
    length_ = (r1 - r0) / kRho;
    // The top of the sweep is where rho s + r0 passes through nought, if it does.
    if (r0 < 0.0 && r1 > 0.0) tallestSeen_ = scale_ * w0_ * std::exp(logCosh(r0));
    if (tallest_ > 0.0) tallestSeen_ = std::min(tallestSeen_, std::max(tallest_, std::max(h0, h1)));
}

View2D Journey::at(double along) const {
    if (kind_ == Kind::None || !(along < length_)) return to_;
    if (!(along > 0.0)) return from_;

    // The view is placed from the end it is nearer to: `nearer` is that end, and (x, y) the step from
    // its centre.
    bool fromStart = true;
    double x = 0.0, y = 0.0, height = from_.height;
    switch (kind_) {
    case Kind::Zoom: {
        // About the point the two views share: the centre goes in a straight line as the height
        // changes, written from the smaller view's end.
        const double h0 = from_.height, h1 = to_.height;
        height = h0 * std::exp((h1 < h0 ? -kRho : kRho) * along);
        fromStart = h0 < h1;
        const double part = fromStart ? (height - h0) / (h1 - h0) : -(height - h1) / (h0 - h1);
        x = dx_ * part;
        y = dy_ * part;
        break;
    }
    case Kind::Slide: {
        const double part = along / length_;
        fromStart = part < 0.5;
        x = dx_ * (fromStart ? part : part - 1.0);
        y = dy_ * (fromStart ? part : part - 1.0);
        break;
    }
    case Kind::Sweep: {
        const double a = kRho * along + r0_, rho2 = kRho * kRho;
        height = scale_ * w0_ * std::exp(logCosh(r0_) - logCosh(a));
        const double gone = scale_ * (w0_ / rho2) * std::exp(logSinh(kRho * along) - logCosh(a));
        const double left = scale_ * (w1_ / rho2) * std::exp(logSinh(kRho * (length_ - along)) - logCosh(a));
        fromStart = gone <= left;
        const double step = fromStart ? gone : -left;
        x = dx_ / apart_ * step;
        y = dy_ / apart_ * step;
        break;
    }
    case Kind::None:
        break;
    }
    if (tallest_ > 0.0) height = std::min(height, std::max(tallest_, std::max(from_.height, to_.height)));

    const View2D& nearer = fromStart ? from_ : to_;
    View2D view;
    view.origin = exactCentre(nearer);
    view.x = x;
    view.y = y;
    view.height = height;
    // A view that is not deep is given as plain numbers, as views everywhere else are.
    return height >= kDeepViewBelow ? measuredPlainly(view) : view;
}

double journeySeconds(double length, double pace, double ramp) {
    if (!(length > 0.0) || !(pace > 0.0)) return 0.0;
    ramp = std::max(ramp, 0.0);
    return std::max(length / pace + ramp, 2.0 * ramp);
}

double journeyAlong(double length, double duration, double ramp, double seconds) {
    if (!(length > 0.0)) return 0.0;
    if (!(duration > 0.0) || !(seconds < duration)) return length;
    if (!(seconds > 0.0)) return 0.0;
    ramp = std::min(std::max(ramp, 0.0), duration * 0.5);
    // The speed rises as a smooth S over the ramp, holds, and falls the same way: so the two ramps
    // together cover what one ramp's time at full speed would.
    const double speed = length / (duration - ramp);
    // How far the rising ramp has gone after `t` of it: the S's area so far.
    const auto ramped = [&](double t) {
        const double u = t / ramp;
        return speed * ramp * (u * u * u - 0.5 * u * u * u * u);
    };
    if (seconds < ramp) return ramped(seconds);
    if (seconds > duration - ramp) return length - ramped(duration - seconds);
    return speed * (seconds - ramp * 0.5);
}

}  // namespace uc
