#include "kit/Journey.h"

#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <string>

using uc::BigFixed;
using uc::BigPoint;
using uc::Journey;
using uc::Point2D;
using uc::View2D;

namespace {

const double kRho = 1.4;  // as in Journey.cpp

// How far apart two views' centres are, worked out to every digit first.
double apart(const View2D& a, const View2D& b) {
    const BigPoint p = uc::exactCentre(a), q = uc::exactCentre(b);
    return std::hypot((q.x - p.x).toDouble(), (q.y - p.y).toDouble());
}

// A view centred on a place given in decimal digits.
View2D deepView(const std::string& x, const std::string& y, double height) {
    View2D view;
    REQUIRE(BigFixed::fromDecimal(x, view.origin.x));
    REQUIRE(BigFixed::fromDecimal(y, view.origin.y));
    view.x = view.y = 0.0;
    view.height = height;
    return view;
}

// The pace the eye judges between two views a small step apart: a slide counts by how much of the
// view it crosses, a zoom by how many times, weighed as the journey weighs them.
double pace(const View2D& a, const View2D& b) {
    const double height = std::sqrt(a.height * b.height);
    const double slide = kRho * apart(a, b) / height, zoom = std::log(b.height / a.height) / kRho;
    return std::hypot(slide, zoom);
}

// Walks a journey in `steps` equal steps, checking that it is one even sweep: every number finite, and
// every step the same pace as the eye judges it.
void checkEven(const Journey& journey, int steps) {
    const double step = journey.length() / steps;
    View2D before = journey.at(0.0);
    double worst = 0.0;
    for (int i = 1; i <= steps; ++i) {
        const View2D view = journey.at(step * i);
        REQUIRE(std::isfinite(view.x));
        REQUIRE(std::isfinite(view.y));
        REQUIRE(view.height > 0.0);
        REQUIRE(std::isfinite(view.height));
        worst = std::max(worst, std::fabs(pace(before, view) / step - 1.0));
        before = view;
    }
    CHECK(worst < 0.02);
}

}  // namespace

TEST_CASE("journey: begins and ends exactly at the views it was given") {
    const View2D from{-0.75, 0.0, 3.0}, to{-0.7436438870, 0.1318259042, 2e-9};
    const Journey journey(from, to);
    CHECK(journey.length() > 10.0);
    CHECK(journey.at(0.0) == from);
    CHECK(journey.at(-1.0) == from);
    CHECK(journey.at(journey.length()) == to);
    CHECK(journey.at(journey.length() + 5.0) == to);
    checkEven(journey, 4000);
}

TEST_CASE("journey: between two sizes of one place it is a plain zoom, so many times a step") {
    const View2D from{0.3, 0.5, 2.0}, to{0.3, 0.5, 2.0 / 1000.0};
    const Journey in(from, to), out(to, from);
    CHECK(in.length() == doctest::Approx(std::log(1000.0) / kRho));
    CHECK(out.length() == doctest::Approx(in.length()));
    const View2D third = in.at(1.0);
    CHECK(third.height == doctest::Approx(2.0 / uc::kJourneyZoomAStep));
    CHECK(uc::centreOf(third).x == doctest::Approx(0.3));
    CHECK(uc::centreOf(third).y == doctest::Approx(0.5));
    // The way out is the way in, backwards.
    CHECK(out.at(out.length() - 1.0).height == doctest::Approx(third.height));
    CHECK(in.tallestOnTheWay() == doctest::Approx(2.0));
}

TEST_CASE("journey: two views a hair apart are zoomed between about the one point they share") {
    // The point that sits at the same place on screen in both views stays there all the way.
    const View2D from{0.0, 0.0, 1.0}, to{4e-7, -3e-7, 1e-5};
    const Journey journey(from, to);
    // That point p has (p - c0) / h0 == (p - c1) / h1.
    const double px = (to.x * from.height - from.x * to.height) / (from.height - to.height);
    const double py = (to.y * from.height - from.y * to.height) / (from.height - to.height);
    for (double along = 0.0; along <= journey.length(); along += journey.length() / 16.0) {
        const View2D view = journey.at(along);
        const Point2D centre = uc::centreOf(view);
        CHECK((px - centre.x) / view.height == doctest::Approx(px / from.height).epsilon(1e-9));
        CHECK((py - centre.y) / view.height == doctest::Approx(py / from.height).epsilon(1e-9));
    }
    checkEven(journey, 2000);
}

TEST_CASE("journey: between two far places it goes out until both are in sight, and is the same both ways") {
    const View2D from{-1.75, 0.0, 0.001}, to{0.25, 0.5, 0.001};
    const Journey there(from, to), back(to, from);
    CHECK(there.length() == doctest::Approx(back.length()));
    // Half way, it is half way across, and as far out as it goes: far enough to see both ends.
    const View2D middle = there.at(there.length() / 2.0);
    CHECK(uc::centreOf(middle).x == doctest::Approx(-0.75));
    CHECK(uc::centreOf(middle).y == doctest::Approx(0.25));
    CHECK(middle.height == doctest::Approx(there.tallestOnTheWay()));
    CHECK(middle.height > apart(from, to) * 0.9);
    CHECK(middle.height < apart(from, to) * 3.0);
    // The height only rises to the middle and only falls after it.
    double before = from.height;
    for (int i = 1; i <= 200; ++i) {
        const double height = there.at(there.length() * i / 200.0).height;
        if (i <= 100)
            CHECK(height >= before);
        else
            CHECK(height <= before);
        before = height;
    }
    // Backwards it passes through the same views.
    const View2D a = there.at(there.length() * 0.3), b = back.at(back.length() * 0.7);
    CHECK(a.height == doctest::Approx(b.height));
    CHECK(apart(a, b) < 1e-9 * a.height);
    checkEven(there, 4000);
}

TEST_CASE("journey: a short slide between two views of one size hardly zooms out at all") {
    const View2D from{0.0, 0.0, 1.0}, to{0.1, 0.0, 1.0};
    const Journey journey(from, to);
    CHECK(journey.tallestOnTheWay() < 1.02);
    CHECK(journey.length() == doctest::Approx(kRho * 0.1).epsilon(0.02));
    checkEven(journey, 500);
}

TEST_CASE("journey: a view taller than the limit is never shown on the way") {
    const View2D from{-1.75, 0.0, 0.001}, to{0.25, 0.5, 0.001};
    const Journey journey(from, to, 1.0);
    CHECK(journey.tallestOnTheWay() == doctest::Approx(1.0));
    for (int i = 0; i <= 100; ++i) CHECK(journey.at(journey.length() * i / 100.0).height <= 1.0);
    CHECK(journey.at(journey.length()) == to);
    // A limit lower than the views it was given does not shrink them.
    const Journey low(View2D{0.0, 0.0, 3.0}, View2D{0.0, 0.0, 0.01}, 1.0);
    CHECK(low.at(0.0).height == 3.0);
}

TEST_CASE("journey: runs exactly into a view hundreds of digits deep") {
    const std::string x = "-0.776610592599701856" + std::string(250, '3') + "1", y = "0.134608961675028166" + std::string(250, '6') + "2";
    const View2D deep = deepView(x, y, 1.2e-277);
    const View2D opening{-0.75, 0.0, 3.0};
    const Journey in(opening, deep);
    CHECK(in.length() == doctest::Approx(std::log(3.0 / 1.2e-277) / kRho).epsilon(0.02));
    CHECK(in.at(in.length()) == deep);
    // On the last stretch the view is a zoom about the deep place: never more than a few of its own
    // heights away, to every digit, and closing in.
    double before = 1e300;
    for (double left = 30.0; left > 0.0; left -= 0.37) {
        const View2D view = in.at(in.length() - left);
        const double away = apart(view, deep) / view.height;
        CHECK(view.height > deep.height);
        CHECK(away < 1.0);
        CHECK(away <= before);
        before = away;
    }
    checkEven(in, 6000);

    // And out of it again, to another deep place a long way off.
    const View2D other = deepView("0.250000000000000001" + std::string(100, '7'), "0.000000000000000002" + std::string(100, '5'), 3e-110);
    const Journey across(deep, other);
    CHECK(across.at(0.0) == deep);
    CHECK(across.at(across.length()) == other);
    CHECK(across.tallestOnTheWay() > 0.5);
    CHECK(across.tallestOnTheWay() < 4.0);
    // Just after leaving, the view is still measured from the place it left, so it has its digits.
    const View2D leaving = across.at(1.0);
    CHECK(leaving.height == doctest::Approx(1.2e-277 * uc::kJourneyZoomAStep).epsilon(0.01));
    CHECK(apart(leaving, deep) < leaving.height);
    checkEven(across, 8000);
}

TEST_CASE("journey: views that cannot be travelled between are jumped between") {
    const View2D from{0.0, 0.0, 1.0};
    View2D bad = from;
    bad.height = 0.0;
    CHECK(Journey(from, bad).length() == 0.0);
    CHECK(Journey(from, bad).at(0.0) == bad);
    CHECK(Journey(from, from).length() == 0.0);
    CHECK(Journey().length() == 0.0);
}

TEST_CASE("journey: the clock gathers speed, holds it, and slows to a stop") {
    const double length = 40.0, pace = 0.5, ramp = 3.0;
    const double duration = uc::journeySeconds(length, pace, ramp);
    CHECK(duration == doctest::Approx(length / pace + ramp));
    CHECK(uc::journeyAlong(length, duration, ramp, 0.0) == 0.0);
    CHECK(uc::journeyAlong(length, duration, ramp, -1.0) == 0.0);
    CHECK(uc::journeyAlong(length, duration, ramp, duration) == length);
    CHECK(uc::journeyAlong(length, duration, ramp, duration + 1.0) == length);
    CHECK(uc::journeyAlong(length, duration, ramp, duration / 2.0) == doctest::Approx(length / 2.0));
    double before = 0.0, fastest = 0.0, speedBefore = 0.0, sharpest = 0.0;
    const double tick = 0.01;
    for (double t = tick; t <= duration; t += tick) {
        const double along = uc::journeyAlong(length, duration, ramp, t);
        const double speed = (along - before) / tick;
        CHECK(speed >= 0.0);
        fastest = std::max(fastest, speed);
        sharpest = std::max(sharpest, std::fabs(speed - speedBefore) / tick);
        before = along;
        speedBefore = speed;
    }
    CHECK(fastest == doctest::Approx(pace).epsilon(0.001));  // never faster than the pace asked for
    CHECK(sharpest < pace / ramp * 1.6);                     // and never a jolt: the ramps are smooth
    // In the middle it is steady.
    const double a = uc::journeyAlong(length, duration, ramp, 20.0), b = uc::journeyAlong(length, duration, ramp, 21.0);
    CHECK(b - a == doctest::Approx(pace));

    // A short journey takes the two ramps, and goes slower.
    CHECK(uc::journeySeconds(0.3, pace, ramp) == doctest::Approx(2.0 * ramp));
    CHECK(uc::journeyAlong(0.3, 2.0 * ramp, ramp, ramp) == doctest::Approx(0.15));
    CHECK(uc::journeySeconds(0.0, pace, ramp) == 0.0);
    // A ramp longer than half the time is cut to half.
    CHECK(uc::journeyAlong(10.0, 4.0, 30.0, 2.0) == doctest::Approx(5.0));
}
