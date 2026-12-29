#include "kit/View.h"

#include <algorithm>
#include <cmath>

namespace uc {

namespace {

// How quickly motion settles: after this many seconds, 63% of the remaining distance is covered.
const double kSettleSeconds = 0.07;
// Close enough to the target to stop: a ten-thousandth of the view, far less than a pixel.
const double kDone = 1e-4;
// Views further apart than this many heights of the larger one are jumped between, not glided.
const double kGlideReach = 1e6;

}  // namespace

bool operator==(const View2D& a, const View2D& b) {
    if (a.height != b.height) return false;
    if (a.origin == b.origin) return a.x == b.x && a.y == b.y;
    return exactCentre(a) == exactCentre(b);
}

Point2D centreOf(const View2D& view) {
    if (view.origin.isZero()) return {view.x, view.y};
    return {view.origin.x.toDouble() + view.x, view.origin.y.toDouble() + view.y};
}

BigPoint exactCentre(const View2D& view) {
    return {view.origin.x + BigFixed(view.x), view.origin.y + BigFixed(view.y)};
}

View2D measuredFrom(const View2D& view, const BigPoint& origin) {
    if (view.origin == origin) return view;
    View2D same = view;
    // The two origins' difference is worked out to every digit and only then made a double, so a
    // view a hair from the new origin is still exactly placed.
    same.x = (view.origin.x - origin.x).toDouble() + view.x;
    same.y = (view.origin.y - origin.y).toDouble() + view.y;
    same.origin = origin;
    return same;
}

View2D measuredPlainly(const View2D& view) {
    return measuredFrom(view, BigPoint{});
}

Point2D planeFromPixel(const View2D& view, int width, int height, double px, double py) {
    const double size = view.pixelSize(height);
    const Point2D centre = centreOf(view);
    return {centre.x + (px - width * 0.5) * size, centre.y - (py - height * 0.5) * size};
}

Point2D pixelFromPlane(const View2D& view, int width, int height, double x, double y) {
    const double size = view.pixelSize(height);
    const Point2D centre = centreOf(view);
    return {(x - centre.x) / size + width * 0.5, (centre.y - y) / size + height * 0.5};
}

Point2D offsetFromPixel(const View2D& view, int width, int height, double px, double py) {
    const double size = view.pixelSize(height);
    return {view.x + (px - width * 0.5) * size, view.y - (py - height * 0.5) * size};
}

bool clipSegment(Point2D& a, Point2D& b, double left, double top, double right, double bottom) {
    if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y)) return false;
    // The line is a + t * (b - a) for t from 0 to 1. Each edge of the rectangle narrows the range of t
    // that is inside it (the Liang-Barsky method).
    const double dx = b.x - a.x, dy = b.y - a.y;
    double from = 0.0, to = 1.0;
    const double along[4] = {-dx, dx, -dy, dy};
    const double room[4] = {a.x - left, right - a.x, a.y - top, bottom - a.y};
    for (int edge = 0; edge < 4; ++edge) {
        if (along[edge] == 0.0) {
            if (room[edge] < 0.0) return false;  // runs beside this edge, on its outside
            continue;
        }
        const double t = room[edge] / along[edge];
        if (along[edge] < 0.0)
            from = std::max(from, t);  // coming in across this edge
        else
            to = std::min(to, t);  // going out across it
    }
    if (from > to) return false;
    const Point2D start = a;
    a = {start.x + from * dx, start.y + from * dy};
    b = {start.x + to * dx, start.y + to * dy};
    return true;
}

void ViewAnimator::setLimits(double shortest, double tallest) {
    shortest_ = shortest;
    tallest_ = tallest;
    // The limits can tighten under a view that was inside them (a taller window can show less depth).
    if (clampHeight(current_.height) != current_.height) {
        jumpTo(current_);
    } else if (clampHeight(target_.height) != target_.height) {
        glideTo(target_);
    }
}

double ViewAnimator::clampHeight(double height) const {
    return std::min(std::max(height, shortest_), tallest_);
}

void ViewAnimator::jumpTo(const View2D& view) {
    current_ = view;
    current_.height = clampHeight(view.height);
    target_ = current_;
    mode_ = Mode::Still;
    gliding_ = false;
    keepClose();
}

// The glide (or zoom) has reached its end.
void ViewAnimator::arrive() {
    current_ = target_;
    if (gliding_) current_ = target_ = arrival_;  // exactly the view asked for, measured as it was given
    gliding_ = false;
    mode_ = Mode::Still;
    keepClose();
}

// Keeps a deep view's x and y small, by measuring from a nearer origin when they have grown: they are
// doubles, and are only exact enough while they are no more than a modest number of screens. (At 64
// screens a double still places the view to a million-millionth of a pixel.) A
// shallow view at rest goes back to being measured from the plane's own origin.
void ViewAnimator::keepClose() {
    // (Not in the middle of a glide: its two ends are already measured from the origin that suits
    // them, and moving it would cost the end it is heading for its digits.)
    if (gliding_ && mode_ != Mode::Still) return;
    const double kFurthest = 64.0;  // in heights of the view
    if (current_.height < kDeepViewBelow) {
        if (std::fabs(current_.x) <= kFurthest * current_.height && std::fabs(current_.y) <= kFurthest * current_.height) return;
        const double dx = current_.x, dy = current_.y;
        const BigPoint origin{current_.origin.x + BigFixed(dx), current_.origin.y + BigFixed(dy)};
        current_.origin = target_.origin = origin;
        current_.x = current_.y = 0.0;
        target_.x -= dx;
        target_.y -= dy;
        anchorX_ -= dx;
        anchorY_ -= dy;
    } else if (mode_ == Mode::Still && !current_.origin.isZero()) {
        current_ = target_ = measuredPlainly(current_);
    }
}

void ViewAnimator::glideTo(const View2D& view) {
    arrival_ = view;
    arrival_.height = clampHeight(view.height);
    gliding_ = true;
    // The way there is worked out with both views measured from one origin: the deeper view's, since
    // that is the one whose place needs the digits.
    if (arrival_.height < current_.height) current_ = measuredFrom(current_, arrival_.origin);
    target_ = measuredFrom(arrival_, current_.origin);
    const double h0 = current_.height, h1 = target_.height;
    // Two views very many screens apart are not glided between: the way would be a blur, and the
    // numbers that steer it would run out of digits. The picture goes straight there.
    const double apart = std::max(std::fabs(target_.x - current_.x), std::fabs(target_.y - current_.y));
    if (!(apart <= kGlideReach * std::max(h0, h1))) {
        arrive();
        return;
    }
    if (std::fabs(std::log(h1 / h0)) > 0.01) {
        // Two views of different sizes share exactly one point that sits at the same place on screen
        // in both, and zooming about it carries one view into the other. The centre moves along a
        // straight line as the height changes, written here from the smaller view's end, so that
        // however many times smaller it is the glide runs into it exactly.
        const bool inwards = h1 < h0;
        anchorX_ = inwards ? target_.x : current_.x;
        anchorY_ = inwards ? target_.y : current_.y;
        anchorHeight_ = inwards ? h1 : h0;
        leverX_ = (current_.x - target_.x) / (h0 - h1);
        leverY_ = (current_.y - target_.y) / (h0 - h1);
        mode_ = Mode::Zoom;
    } else {
        mode_ = (target_ != current_) ? Mode::Slide : Mode::Still;
        if (mode_ == Mode::Still) arrive();
    }
}

void ViewAnimator::zoomAbout(double x, double y, double factor) {
    if (!(factor > 0.0)) return;
    gliding_ = false;
    // From the view as it is on screen right now, so the point under the cursor is the one that stays.
    anchorX_ = x;
    anchorY_ = y;
    anchorHeight_ = 0.0;
    leverX_ = (current_.x - x) / current_.height;
    leverY_ = (current_.y - y) / current_.height;
    target_.height = clampHeight(target_.height * factor);
    target_.x = anchorX_ + leverX_ * target_.height;
    target_.y = anchorY_ + leverY_ * target_.height;
    mode_ = (target_.height != current_.height) ? Mode::Zoom : Mode::Still;
    if (mode_ == Mode::Still) target_ = current_;
    keepClose();
}

void ViewAnimator::panBy(double dx, double dy) {
    current_.x += dx;
    current_.y += dy;
    target_.x += dx;
    target_.y += dy;
    anchorX_ += dx;
    anchorY_ += dy;
    // (A glide under way carries on to the same place, shifted with everything else.)
    arrival_ = measuredFrom(arrival_, target_.origin);
    arrival_.x = target_.x;
    arrival_.y = target_.y;
    keepClose();
}

bool ViewAnimator::update(double seconds) {
    if (mode_ == Mode::Still) return false;
    const double step = 1.0 - std::exp(-std::max(seconds, 0.0) / kSettleSeconds);
    if (mode_ == Mode::Zoom) {
        // Heights are blended on a logarithmic scale, so each frame zooms by the same proportion.
        const double remaining = std::log(target_.height / current_.height);
        if (std::fabs(remaining) < kDone) {
            arrive();
        } else {
            current_.height *= std::exp(remaining * step);
            current_.x = anchorX_ + leverX_ * (current_.height - anchorHeight_);
            current_.y = anchorY_ + leverY_ * (current_.height - anchorHeight_);
            keepClose();
        }
    } else {
        const double dx = target_.x - current_.x, dy = target_.y - current_.y;
        if (std::hypot(dx, dy) < kDone * current_.height) {
            arrive();
        } else {
            current_.x += dx * step;
            current_.y += dy * step;
        }
    }
    return true;
}

}  // namespace uc
