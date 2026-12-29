#include "kit/View.h"

#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <limits>

using uc::Point2D;
using uc::View2D;
using uc::ViewAnimator;

namespace {

const int kWidth = 1600, kHeight = 900;

// Runs the animator at 100 frames a second until it stops (or two seconds pass). Returns the frames taken.
int settle(ViewAnimator& animator) {
    int frames = 0;
    while (animator.moving() && frames < 200) {
        animator.update(0.01);
        ++frames;
    }
    return frames;
}

}  // namespace

TEST_CASE("view: pixels and plane points convert both ways, with y pointing up") {
    const View2D view{-0.75, 0.25, 3.0};
    const Point2D centre = uc::planeFromPixel(view, kWidth, kHeight, kWidth / 2.0, kHeight / 2.0);
    CHECK(centre.x == doctest::Approx(-0.75));
    CHECK(centre.y == doctest::Approx(0.25));

    const Point2D topLeft = uc::planeFromPixel(view, kWidth, kHeight, 0.0, 0.0);
    CHECK(topLeft.y == doctest::Approx(0.25 + 1.5));                      // the top of the picture is the high y
    CHECK(topLeft.x == doctest::Approx(-0.75 - 1.5 * kWidth / kHeight));  // and the view's width follows its shape

    const Point2D back = uc::pixelFromPlane(view, kWidth, kHeight, topLeft.x, topLeft.y);
    CHECK(back.x == doctest::Approx(0.0).epsilon(1e-9));
    CHECK(back.y == doctest::Approx(0.0).epsilon(1e-9));
}

TEST_CASE("view animator: zooming keeps the point under the cursor exactly where it is, every frame") {
    ViewAnimator animator;
    animator.jumpTo({-0.75, 0.0, 3.0});
    const double cursorX = 1234.5, cursorY = 321.5;
    const Point2D under = uc::planeFromPixel(animator.view(), kWidth, kHeight, cursorX, cursorY);

    animator.zoomAbout(under.x, under.y, 0.25);
    REQUIRE(animator.moving());
    int frames = 0;
    while (animator.moving() && frames < 200) {
        animator.update(0.01);
        ++frames;
        const Point2D now = uc::pixelFromPlane(animator.view(), kWidth, kHeight, under.x, under.y);
        REQUIRE(now.x == doctest::Approx(cursorX).epsilon(1e-9));
        REQUIRE(now.y == doctest::Approx(cursorY).epsilon(1e-9));
    }
    CHECK(frames < 200);  // it does come to rest
    CHECK(frames > 5);    // and not in one jump: the motion is eased
    CHECK(animator.view().height == doctest::Approx(0.75));
}

TEST_CASE("view animator: a second wheel notch part-way through adds to the first") {
    ViewAnimator animator;
    animator.jumpTo({0.0, 0.0, 4.0});
    animator.zoomAbout(0.5, 0.5, 0.5);
    animator.update(0.02);
    animator.zoomAbout(0.5, 0.5, 0.5);
    settle(animator);
    CHECK(animator.view().height == doctest::Approx(1.0));
    // (0.5, 0.5) stayed where it was: an eighth of the way up and right from the centre, in view heights.
    CHECK((0.5 - animator.view().x) / animator.view().height == doctest::Approx(0.125));
    CHECK((0.5 - animator.view().y) / animator.view().height == doctest::Approx(0.125));
}

TEST_CASE("view animator: gliding reaches the target exactly, whatever the change") {
    const View2D from{-0.75, 0.0, 3.0};
    SUBCASE("zooming in a long way") {
        ViewAnimator animator;
        animator.jumpTo(from);
        const View2D to{-0.743643887037151, 0.131825904205330, 1e-9};
        animator.glideTo(to);
        settle(animator);
        CHECK_FALSE(animator.moving());
        CHECK(animator.view() == to);
    }
    SUBCASE("zooming out") {
        ViewAnimator animator;
        animator.jumpTo({-1.4, 0.001, 1e-6});
        animator.glideTo(from);
        settle(animator);
        CHECK(animator.view() == from);
    }
    SUBCASE("the same size, somewhere else") {
        ViewAnimator animator;
        animator.jumpTo(from);
        const View2D to{0.3, -0.5, 3.0};
        animator.glideTo(to);
        const int frames = settle(animator);
        CHECK(frames > 5);
        CHECK(animator.view() == to);
    }
    SUBCASE("to where it already is") {
        ViewAnimator animator;
        animator.jumpTo(from);
        animator.glideTo(from);
        CHECK_FALSE(animator.moving());
    }
}

TEST_CASE("view animator: a glide never leaves the range between its two zoom levels") {
    ViewAnimator animator;
    animator.jumpTo({-0.75, 0.0, 3.0});
    animator.glideTo({0.25, 0.5, 0.001});
    while (animator.moving()) {
        animator.update(0.01);
        CHECK(animator.view().height <= 3.0);
        CHECK(animator.view().height >= 0.001);
    }
}

TEST_CASE("view animator: dragging moves the view at once and carries a zoom in progress with it") {
    ViewAnimator animator;
    animator.jumpTo({0.0, 0.0, 2.0});
    animator.panBy(0.5, -0.25);
    CHECK(animator.view().x == doctest::Approx(0.5));
    CHECK(animator.view().y == doctest::Approx(-0.25));
    CHECK_FALSE(animator.moving());

    // Zoom about the centre, drag part-way through: the zoom still ends centred on the dragged-to point.
    animator.zoomAbout(animator.view().x, animator.view().y, 0.5);
    animator.update(0.02);
    animator.panBy(1.0, 1.0);
    settle(animator);
    CHECK(animator.view().height == doctest::Approx(1.0));
    CHECK(animator.view().x == doctest::Approx(1.5));
    CHECK(animator.view().y == doctest::Approx(0.75));
}

TEST_CASE("view animator: the limits stop a zoom, in both directions") {
    ViewAnimator animator;
    animator.setLimits(0.01, 10.0);
    animator.jumpTo({0.0, 0.0, 1.0});
    for (int i = 0; i < 50; ++i) animator.zoomAbout(0.0, 0.0, 0.5);
    settle(animator);
    CHECK(animator.view().height == doctest::Approx(0.01));
    animator.zoomAbout(0.0, 0.0, 0.5);  // already at the limit: nothing to do
    CHECK_FALSE(animator.moving());

    for (int i = 0; i < 50; ++i) animator.zoomAbout(0.0, 0.0, 2.0);
    settle(animator);
    CHECK(animator.view().height == doctest::Approx(10.0));

    animator.jumpTo({0.0, 0.0, 1e-9});
    CHECK(animator.view().height == doctest::Approx(0.01));
    animator.glideTo({1.0, 1.0, 1e9});
    settle(animator);
    CHECK(animator.view().height == doctest::Approx(10.0));
}

TEST_CASE("view animator: motion settles in about the same time whatever the frame rate") {
    auto secondsToSettle = [](double frameSeconds) {
        ViewAnimator animator;
        animator.jumpTo({0.0, 0.0, 1.0});
        animator.zoomAbout(0.0, 0.0, 0.1);
        double t = 0.0;
        while (animator.moving() && t < 5.0) {
            animator.update(frameSeconds);
            t += frameSeconds;
        }
        return t;
    };
    const double fast = secondsToSettle(1.0 / 164.0), slow = secondsToSettle(1.0 / 30.0);
    CHECK(fast < 1.0);
    CHECK(slow < 1.0);
    CHECK(std::fabs(fast - slow) < 0.1);
}

TEST_CASE("view animator: limits that tighten under the view bring it back inside them") {
    ViewAnimator animator;
    animator.setLimits(1e-6, 10.0);
    animator.jumpTo({0.5, 0.25, 1e-6});  // as deep as allowed

    animator.setLimits(1.6e-6, 10.0);  // a taller window: the same depth no longer has the digits
    CHECK(animator.view().height == doctest::Approx(1.6e-6));
    CHECK(animator.view().x == 0.5);
    CHECK(animator.view().y == 0.25);
    CHECK_FALSE(animator.moving());
    animator.zoomAbout(0.5, 0.25, 0.5);  // zooming in at the limit does nothing; it must not zoom out
    CHECK_FALSE(animator.moving());
    CHECK(animator.view().height == doctest::Approx(1.6e-6));

    // A zoom already heading past the new limit is stopped at it.
    animator.setLimits(1e-9, 10.0);
    animator.zoomAbout(0.5, 0.25, 0.001);
    animator.update(0.01);
    animator.setLimits(1e-7, 10.0);
    settle(animator);
    CHECK(animator.view().height == doctest::Approx(1e-7));
}

TEST_CASE("clipSegment: a line is trimmed to the part inside the rectangle") {
    // Wholly inside: untouched.
    Point2D a{10.0, 10.0}, b{90.0, 40.0};
    REQUIRE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));
    CHECK(a.x == 10.0);
    CHECK(b.y == 40.0);

    // Crossing two edges: both ends come in to the edges, and the line keeps its slope.
    a = {-100.0, 25.0};
    b = {300.0, 25.0};
    REQUIRE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));
    CHECK(a.x == doctest::Approx(0.0));
    CHECK(b.x == doctest::Approx(100.0));
    CHECK(a.y == doctest::Approx(25.0));
    CHECK(b.y == doctest::Approx(25.0));

    a = {50.0, -50.0};
    b = {150.0, 50.0};  // down and to the right at 45 degrees
    REQUIRE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));
    CHECK(a.x == doctest::Approx(100.0));
    CHECK(a.y == doctest::Approx(0.0));
    CHECK(b.x == doctest::Approx(100.0));  // it only touches the corner

    // One end astronomically far away, as a path's last point can be: the near part survives exactly.
    a = {50.0, 25.0};
    b = {1e30, 25.0 + 1e30};
    REQUIRE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));
    CHECK(a.x == 50.0);
    CHECK(b.x == doctest::Approx(75.0));
    CHECK(b.y == doctest::Approx(50.0));
}

TEST_CASE("clipSegment: a line that misses the rectangle, or is not a line at all, is refused") {
    Point2D a{-10.0, -10.0}, b{-5.0, 200.0};
    CHECK_FALSE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));  // passes to the left
    a = {-10.0, 60.0};
    b = {200.0, 70.0};
    CHECK_FALSE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));  // passes underneath
    a = {150.0, 25.0};
    b = {120.0, 25.0};
    CHECK_FALSE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));  // points at it but stops short
    a = {std::nan(""), 0.0};
    b = {10.0, 10.0};
    CHECK_FALSE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));
    a = {10.0, 10.0};
    b = {std::numeric_limits<double>::infinity(), 10.0};
    CHECK_FALSE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));
    // A single point counts as a line of no length: kept if inside, refused if not.
    a = b = {20.0, 20.0};
    CHECK(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));
    a = b = {200.0, 20.0};
    CHECK_FALSE(uc::clipSegment(a, b, 0.0, 0.0, 100.0, 50.0));
}

// ---- Deep views: measured from an origin held to hundreds of digits ----

namespace {

using uc::BigFixed;
using uc::BigPoint;

// A plane point, to every digit: the view's exact centre plus an offset from it.
BigPoint exactPoint(const View2D& view, double px, double py) {
    const Point2D offset = uc::offsetFromPixel(view, kWidth, kHeight, px, py);
    return {view.origin.x + BigFixed(offset.x), view.origin.y + BigFixed(offset.y)};
}

// Where a point held to every digit falls in a view, in pixels.
Point2D pixelOfExact(const View2D& view, const BigPoint& point) {
    const double size = view.pixelSize(kHeight);
    const BigPoint centre = uc::exactCentre(view);
    return {(point.x - centre.x).toDouble() / size + kWidth * 0.5, (centre.y - point.y).toDouble() / size + kHeight * 0.5};
}

}  // namespace

TEST_CASE("deep view: the same place is the same view however it is measured") {
    View2D plain{-0.75, 0.1, 1e-3};
    View2D moved = uc::measuredFrom(plain, BigPoint{BigFixed(-0.75), BigFixed(0.1)});
    CHECK(moved.x == 0.0);
    CHECK(moved.y == 0.0);
    CHECK(moved == plain);
    CHECK(uc::measuredPlainly(moved).x == -0.75);
    CHECK(uc::centreOf(moved).y == 0.1);

    // A hair's difference that doubles could not hold apart is still a difference.
    View2D deep{0.0, 0.0, 1e-100};
    deep.origin = {BigFixed(-0.75), BigFixed(0.1)};
    View2D beside = deep;
    beside.x = 3e-100;
    CHECK(beside != deep);
    CHECK(uc::centreOf(beside).x == uc::centreOf(deep).x);  // the same to a double's eye
    // Measured from each other's origin and back, nothing is lost.
    const View2D there = uc::measuredFrom(beside, BigPoint{BigFixed(-0.75) + BigFixed(3e-100), BigFixed(0.1)});
    CHECK(there.x == 0.0);
    CHECK(there == beside);
    CHECK(uc::measuredFrom(there, deep.origin).x == 3e-100);
}

TEST_CASE("deep view: each zoom holds the point under the cursor, down through hundreds of digits") {
    ViewAnimator animator;
    animator.setLimits(1e-290, 100.0);
    animator.jumpTo({-0.75, 0.1, 3.0});
    const double px = 1130.5, py = 260.5;
    double worst = 0.0;
    int notches = 0;
    while (animator.target().height > 1e-280 && notches++ < 1200) {
        // A wheel notch at the cursor, and a few frames of it, so that the zoom is part-way through
        // when the next arrives. The point that was under the cursor when the wheel turned is still
        // under it after those frames. (Which point that is, is only as fine as a pixel is at the
        // time: the pointer cannot say more. So each notch is judged on its own.)
        const BigPoint held = exactPoint(animator.view(), px, py);
        const Point2D under = uc::offsetFromPixel(animator.view(), kWidth, kHeight, px, py);
        const double before = animator.view().height;
        animator.zoomAbout(under.x, under.y, 0.5);
        for (int frame = 0; frame < 3; ++frame) animator.update(0.01);
        CHECK(animator.view().height < before);
        const Point2D now = pixelOfExact(animator.view(), held);
        const double off = std::max(std::fabs(now.x - px), std::fabs(now.y - py));
        // Shallow, where doubles place the view, a notch may be out by what a double's last digit
        // is worth (as it always was); deep, by next to nothing.
        if (animator.view().height < 1e-9) worst = std::max(worst, off);
        CHECK(off < 1e-2);
    }
    CHECK(worst < 1e-6);
    settle(animator);
    CHECK(animator.view().height < 1e-270);
    // The view's own x and y stay small: they are measured from somewhere close by.
    CHECK(std::fabs(animator.view().x) <= 65.0 * animator.view().height);
    CHECK(std::fabs(animator.view().y) <= 65.0 * animator.view().height);
    CHECK_FALSE(animator.view().origin.isZero());

    // Dragging at that depth moves the picture by exactly the pixels dragged.
    const BigPoint held = exactPoint(animator.view(), px, py);
    const double pixel = animator.view().pixelSize(kHeight);
    animator.panBy(-200.0 * pixel, 50.0 * pixel);
    const Point2D dragged = pixelOfExact(animator.view(), held);
    CHECK(dragged.x == doctest::Approx(px + 200.0).epsilon(1e-9));
    CHECK(dragged.y == doctest::Approx(py + 50.0).epsilon(1e-9));
}

TEST_CASE("deep view: gliding out to a shallow view and back in arrives exactly") {
    View2D deep{0.0, 0.0, 2e-180};
    REQUIRE(BigFixed::fromDecimal("-0.74364388703715870475" + std::string(170, '7'), deep.origin.x));
    REQUIRE(BigFixed::fromDecimal("0.13182590420531197049" + std::string(170, '3'), deep.origin.y));
    const View2D opening{-0.75, 0.0, 2.7};

    ViewAnimator animator;
    animator.setLimits(1e-290, 100.0);
    animator.jumpTo(deep);
    CHECK(animator.view() == deep);

    animator.glideTo(opening);
    double last = animator.view().height;
    int frames = 0;
    while (animator.moving() && frames++ < 400) {
        animator.update(0.01);
        CHECK(animator.view().height >= last);  // out all the way, never back in
        last = animator.view().height;
    }
    CHECK_FALSE(animator.moving());
    CHECK(animator.view() == opening);
    CHECK(animator.view().origin.isZero());  // a shallow view at rest is measured plainly again
    CHECK(animator.view().x == -0.75);

    animator.glideTo(deep);
    frames = 0;
    while (animator.moving() && frames++ < 400) animator.update(0.01);
    CHECK_FALSE(animator.moving());
    CHECK(animator.view() == deep);
    // Every digit of the place came through.
    CHECK(uc::exactCentre(animator.view()) == uc::exactCentre(deep));

    // And from one deep place to another, far off at another depth.
    View2D other{0.0, 0.0, 5e-120};
    other.origin = {BigFixed(0.25) + BigFixed(1e-90), BigFixed(-1e-70)};
    animator.glideTo(other);
    frames = 0;
    while (animator.moving() && frames++ < 400) animator.update(0.01);
    CHECK_FALSE(animator.moving());
    CHECK(uc::exactCentre(animator.view()) == uc::exactCentre(other));
    CHECK(animator.view().height == 5e-120);
}

TEST_CASE("deep view: a glide runs into a deep place, and does not have to be put right at the end") {
    // From the opening view to a place thirty-four digits down that is not at its middle.
    View2D deep{0.0, 0.0, 1.1e-34};
    REQUIRE(BigFixed::fromDecimal("-0.743667103455510080099770684823943343434625306020444126150271701", deep.origin.x));
    REQUIRE(BigFixed::fromDecimal("0.131820035754767511539326730613836433286644134196210971436857579", deep.origin.y));
    const BigPoint place = uc::exactCentre(deep);

    for (const double frame : {0.01, 1.0 / 60.0, 1.0 / 165.0}) {
        CAPTURE(frame);
        ViewAnimator animator;
        animator.setLimits(1e-290, 100.0);
        animator.jumpTo(View2D{-0.75, 0.0, 2.7});
        animator.glideTo(deep);
        REQUIRE(animator.moving());
        // How far the middle of the picture is from the place, in heights of the view as it is.
        const auto off = [&] {
            const BigPoint at = uc::exactCentre(animator.view());
            return std::hypot((at.x - place.x).toDouble(), (at.y - place.y).toDouble()) / animator.view().height;
        };
        const double atStart = off();
        double lastMoving = atStart;
        int frames = 0;
        while (frames++ < 4000) {
            animator.update(frame);
            if (!animator.moving()) break;
            lastMoving = off();
            CHECK(lastMoving <= atStart * 1.000001);  // never further off than it began, in screens
        }
        CHECK_FALSE(animator.moving());
        CHECK(animator.view() == deep);
        // The last picture drawn on the way was all but there: nothing jumps when it arrives.
        CHECK(lastMoving < 1e-4);

        // And the way back out leaves from where the picture is, and lands as exactly.
        animator.glideTo(View2D{-0.75, 0.0, 2.7});
        animator.update(frame);
        CHECK(off() <= atStart * 1.000001);  // the place stays as near the middle as it will be at the end
        frames = 0;
        while (animator.moving() && frames++ < 4000) animator.update(frame);
        CHECK(animator.view() == View2D{-0.75, 0.0, 2.7});
    }
}

TEST_CASE("deep view: between two deep places of one size, a near one is slid to and a far one is jumped to") {
    View2D here{0.0, 0.0, 1.1e-34};
    here.origin = {BigFixed(-0.75) + BigFixed(1e-21), BigFixed(0.1)};
    for (const double frame : {1.0 / 60.0, 1.0 / 165.0}) {
        CAPTURE(frame);
        ViewAnimator animator;
        animator.setLimits(1e-290, 100.0);
        animator.jumpTo(here);

        // Three screens to the side: slid to, and reached.
        View2D beside = here;
        beside.origin.x = beside.origin.x + BigFixed(3.3e-34);
        animator.glideTo(beside);
        CHECK(animator.moving());
        int frames = 0;
        while (animator.moving() && frames++ < 2000) animator.update(frame);
        CHECK_FALSE(animator.moving());
        CHECK(animator.view() == beside);

        // A hundred million million screens away (a distance no eye could follow): gone to at once.
        View2D far_ = here;
        far_.origin.x = far_.origin.x + BigFixed(1e-20);
        animator.glideTo(far_);
        CHECK_FALSE(animator.moving());
        CHECK(animator.view() == far_);
        CHECK(uc::exactCentre(animator.view()) == uc::exactCentre(far_));

        // The same between two shallow views at the old limit, where a slide used never to arrive.
        animator.jumpTo(View2D{-0.75, 0.1, 4e-13});
        animator.glideTo(View2D{0.3, 0.02, 4e-13});
        CHECK_FALSE(animator.moving());
        CHECK(animator.view() == View2D{0.3, 0.02, 4e-13});
        // A thousand screens is still a slide, and arrives.
        animator.glideTo(View2D{0.3 + 4e-10, 0.02, 4e-13});
        CHECK(animator.moving());
        frames = 0;
        while (animator.moving() && frames++ < 4000) animator.update(frame);
        CHECK_FALSE(animator.moving());
        CHECK(animator.view() == View2D{0.3 + 4e-10, 0.02, 4e-13});
    }
}
