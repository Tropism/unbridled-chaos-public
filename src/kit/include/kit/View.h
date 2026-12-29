#pragma once
#include "kit/BigFixed.h"

namespace uc {

// Which part of the plane a picture shows: its centre, and how tall the visible region is, both in the
// fractal's own units. The width follows from the picture's shape. y grows upwards, as on graph paper.
struct View2D {
    double x = 0.0;
    double y = 0.0;
    double height = 1.0;
    // Where x and y are measured from. Almost always the plane's own origin, (0, 0), and then x and y
    // are simply the centre. Deep in a picture a double has too few digits to say where the view is:
    // there the place is kept in `origin`, to hundreds of digits, and x and y say only how far from
    // it the centre is. Code that wants the centre as plain numbers asks centreOf(); only code that
    // works at such depths need look at `origin` at all.
    BigPoint origin;

    // The size of one pixel, for a picture this many pixels tall.
    double pixelSize(int pictureHeight) const { return height / pictureHeight; }
};

// The same place and the same height, however each is measured.
bool operator==(const View2D& a, const View2D& b);
inline bool operator!=(const View2D& a, const View2D& b) {
    return !(a == b);
}

// Views shorter than this are measured from an origin of their own while they are being moved about
// (ViewAnimator sees to it). Far above the depth where doubles fail, so nothing is near its limit.
constexpr double kDeepViewBelow = 1e-7;

struct Point2D;
// The view's centre as ordinary numbers: exact for a shallow view, the nearest doubles for a deep one.
Point2D centreOf(const View2D& view);
// The view's centre to every digit.
BigPoint exactCentre(const View2D& view);
// The same view, measured from another origin.
View2D measuredFrom(const View2D& view, const BigPoint& origin);
// The same view, measured from the plane's own origin (to the nearest doubles, if it was deep).
View2D measuredPlainly(const View2D& view);

// A point of the plane, and the conversion between it and a pixel of a picture.
struct Point2D {
    double x = 0.0;
    double y = 0.0;
};
// The centre of the pixel in column px, row py is (px + 0.5, py + 0.5). The point is in the plane's
// own coordinates (to the nearest doubles, in a deep view).
Point2D planeFromPixel(const View2D& view, int width, int height, double px, double py);
Point2D pixelFromPlane(const View2D& view, int width, int height, double x, double y);
// The same, measured as the view's own x and y are (from view.origin): exact however deep the view.
Point2D offsetFromPixel(const View2D& view, int width, int height, double px, double py);

// Trims the line from a to b to the part inside a rectangle. False if none of it is inside (or an end
// is not a number). For drawing lines whose ends may be astronomically far off the picture.
bool clipSegment(Point2D& a, Point2D& b, double left, double top, double right, double bottom);

// Moves a view smoothly. Zooming is always "about" a point that stays put on screen: the point under
// the cursor for the wheel, or, when gliding from one view to another, the one point the two views share.
class ViewAnimator {
public:
    // Views taller than `tallest` or shorter than `shortest` are never reached.
    void setLimits(double shortest, double tallest);

    const View2D& view() const { return current_; }
    const View2D& target() const { return target_; }  // where it is heading
    bool moving() const { return mode_ != Mode::Still; }

    // Goes there at once.
    void jumpTo(const View2D& view);
    // Glides there.
    void glideTo(const View2D& view);
    // Zooms by `factor` (below 1 zooms in) keeping the point (x, y) where it is on screen. The point
    // is measured as view()'s own x and y are: offsetFromPixel(view(), ...) gives it for a pixel.
    void zoomAbout(double x, double y, double factor);
    // Shifts the view by this much of the plane, at once (dragging).
    void panBy(double dx, double dy);

    // Advances by `seconds`. Returns true if the view changed.
    bool update(double seconds);

private:
    enum class Mode { Still, Zoom, Slide };
    double clampHeight(double height) const;
    void arrive();
    void keepClose();

    // Both are always measured from the same origin, and so are the anchor and the lever.
    View2D current_;
    View2D target_;
    // The view a glide is heading for, as it was given: on arrival the view is exactly that.
    View2D arrival_;
    bool gliding_ = false;
    Mode mode_ = Mode::Still;
    // While zooming, the centre is anchor + lever * (height - anchorHeight). For a zoom about a point
    // the anchor is that point, which stays put, and anchorHeight is 0. For a glide the anchor is the
    // centre of the smaller of the two views and anchorHeight its height: the glide is then exact at
    // the end whose place needs the most digits.
    double anchorX_ = 0.0, anchorY_ = 0.0;
    double anchorHeight_ = 0.0;
    double leverX_ = 0.0, leverY_ = 0.0;
    double shortest_ = 1e-300;
    double tallest_ = 1e300;
};

}  // namespace uc
