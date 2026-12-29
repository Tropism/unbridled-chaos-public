// Circles that are mirrors (Mirrors.h): mirroring against what the textbook says of it, what is
// known about where the mirrorings end, the module's circles as things to take hold of, and the
// picture the graphics card draws against the same sums on the processor.
#include "FieldCheck.h"
#include "circles/Mirrors.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace uc::modules::circles;

namespace {

const double kTurn = 6.283185307179586;

Mirrors of(std::vector<Circle> circles) {
    Mirrors m;
    m.count = static_cast<int>(circles.size());
    for (int k = 0; k < m.count; ++k) m.circles[k] = circles[static_cast<size_t>(k)];
    putInOrder(m);
    return m;
}

uc::Module* circlesModule(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("circles");
    REQUIRE(module != nullptr);
    return module;
}

void put(uc::Scene& scene, const Mirrors& m) {
    scene.params["count"] = m.count;
    for (int k = 0; k < m.count; ++k) {
        const std::string id = std::string("c") + static_cast<char>('0' + k);
        scene.params[id + "x"] = m.circles[k].x;
        scene.params[id + "y"] = m.circles[k].y;
        scene.params[id + "r"] = m.circles[k].radius;
        scene.params[id + "out"] = m.circles[k].outside ? 1.0 : 0.0;
    }
}

// The circle through three points: its middle and radius.
Circle through(double ax, double ay, double bx, double by, double cx, double cy) {
    const double d = 2.0 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by));
    const double a2 = ax * ax + ay * ay, b2 = bx * bx + by * by, c2 = cx * cx + cy * cy;
    Circle c;
    c.x = (a2 * (by - cy) + b2 * (cy - ay) + c2 * (ay - by)) / d;
    c.y = (a2 * (cx - bx) + b2 * (ax - cx) + c2 * (bx - ax)) / d;
    c.radius = std::hypot(ax - c.x, ay - c.y);
    return c;
}

}  // namespace

TEST_CASE("circles: mirroring in a circle, worked out by hand") {
    // In a circle of radius 2 round the origin, a point at distance 1 goes to distance 4 on
    // the same ray (1 x 4 = 2 squared), and back again.
    const Mirrors one = of({{0.0, 0.0, 2.0, false}});
    double x = 1.0, y = 0.0;
    REQUIRE(mirrored(one, 0, x, y));
    CHECK(x == doctest::Approx(4.0));
    CHECK(y == doctest::Approx(0.0));
    REQUIRE(mirrored(one, 0, x, y));
    CHECK(x == doctest::Approx(1.0));
    // Anywhere: the distances multiply to the radius squared, on one ray; a point on the
    // circle stays where it is; the middle has nowhere to go.
    const Mirrors off = of({{0.7, -0.4, 1.3, false}});
    for (int n = 0; n < 40; ++n) {
        const double angle = 0.37 * n, away = 0.05 + 0.11 * n;
        const double px = 0.7 + away * std::cos(angle), py = -0.4 + away * std::sin(angle);
        x = px;
        y = py;
        REQUIRE(mirrored(off, 0, x, y));
        CHECK(std::hypot(x - 0.7, y + 0.4) * away == doctest::Approx(1.3 * 1.3));
        CHECK(std::atan2(y + 0.4, x - 0.7) == doctest::Approx(std::atan2(py + 0.4, px - 0.7)));
        REQUIRE(mirrored(off, 0, x, y));
        CHECK(x == doctest::Approx(px));
        CHECK(y == doctest::Approx(py));
    }
    x = 0.7 + 1.3 * std::cos(1.0);
    y = -0.4 + 1.3 * std::sin(1.0);
    const double onX = x, onY = y;
    REQUIRE(mirrored(off, 0, x, y));
    CHECK(x == doctest::Approx(onX));
    CHECK(y == doctest::Approx(onY));
    x = 0.7;
    y = -0.4;
    CHECK_FALSE(mirrored(off, 0, x, y));

    // A circle is mirrored into a circle: every point of one, mirrored, lies on the circle
    // through three of them.
    const Circle other{2.1, 0.9, 0.6, false};
    double image[3][2];
    for (int n = 0; n < 3; ++n) {
        image[n][0] = other.x + other.radius * std::cos(2.0 * n);
        image[n][1] = other.y + other.radius * std::sin(2.0 * n);
        REQUIRE(mirrored(off, 0, image[n][0], image[n][1]));
    }
    const Circle made = through(image[0][0], image[0][1], image[1][0], image[1][1], image[2][0], image[2][1]);
    CHECK(made.radius < other.radius);  // (it is inside the mirror, which is smaller than where it came from)
    for (int n = 0; n < 60; ++n) {
        x = other.x + other.radius * std::cos(kTurn * n / 60.0);
        y = other.y + other.radius * std::sin(kTurn * n / 60.0);
        REQUIRE(mirrored(off, 0, x, y));
        CHECK(std::hypot(x - made.x, y - made.y) == doctest::Approx(made.radius));
        CHECK(std::hypot(x - 0.7, y + 0.4) < 1.3);
    }
}

TEST_CASE("circles: which circle mirrors a point, and how many mirrorings there are") {
    // Two apart. Outside both nothing mirrors a point: 0. Inside one it is mirrored out, and
    // if that lands it inside the other's image... it does not, here: once.
    const Mirrors two = of({{-1.0, 0.0, 0.75, false}, {1.0, 0.0, 0.75, false}});
    CHECK(mirrorFor(two, 0.0, 0.0) == -1);
    CHECK(mirrorFor(two, -1.2, 0.1) == 0);
    CHECK(mirrorFor(two, 1.2, 0.1) == 1);
    CHECK(fieldValue<double>(two, 100, 0.0, 0.5) == 0.0f);
    CHECK(fieldValue<double>(two, 100, -1.0, 0.7) == 1.0f);
    CHECK(firstOf(fieldValue<double>(two, 100, 1.0, 0.7)) == 1);
    CHECK(countOf(fieldValue<double>(two, 100, 1.0, 0.7)) == 1);
    // The other circle is seen in the first, small: from x = -0.55 to -0.7954 on the line
    // between them (0.75 squared over 1.25 and over 2.75 from the middle). A point in there is
    // mirrored into the other circle, and so twice at least.
    CHECK(countOf(fieldValue<double>(two, 100, -0.54, 0.0)) == 1);
    CHECK(countOf(fieldValue<double>(two, 100, -0.56, 0.0)) == 2);
    CHECK(countOf(fieldValue<double>(two, 100, -0.79, 0.0)) >= 2);
    CHECK(countOf(fieldValue<double>(two, 100, -0.80, 0.0)) == 1);
    CHECK(firstOf(fieldValue<double>(two, 100, -0.56, 0.0)) == 0);
    // A circle's very middle is thrown infinitely far: no count.
    CHECK(fieldValue<double>(two, 100, -1.0, 0.0) == -1.0f);
    // No goes: nothing can be said of a point a circle mirrors.
    CHECK(fieldValue<double>(two, 0, -1.2, 0.1) == -1.0f);
    CHECK(fieldValue<double>(two, 0, 0.0, 0.5) == 0.0f);
    // Where two overlap, the one with the smaller mirroring side has the point, wherever in
    // the list it is: the smaller of two plain circles (the earlier, of two the same size)...
    const Mirrors over = of({{-0.3, 0.0, 1.0, false}, {0.3, 0.0, 1.0, false}});
    CHECK(mirrorFor(over, 0.0, 0.2) == 0);
    CHECK(mirrorFor(over, 1.0, 0.0) == 1);
    const Mirrors smallOnBig = of({{0.0, 0.0, 2.0, false}, {0.5, 0.0, 0.5, false}});
    CHECK(mirrorFor(smallOnBig, 0.6, 0.1) == 1);
    CHECK(mirrorFor(smallOnBig, -1.0, 0.0) == 0);
    const Mirrors bigOnSmall = of({{0.5, 0.0, 0.5, false}, {0.0, 0.0, 2.0, false}});
    CHECK(mirrorFor(bigOnSmall, 0.6, 0.1) == 0);
    CHECK(mirrorFor(bigOnSmall, -1.0, 0.0) == 1);
    // ...a plain circle before one turned inside out, and of two turned inside out the bigger.
    const Mirrors mixed = of({{0.0, 0.0, 0.5, true}, {2.0, 0.0, 1.0, false}, {0.0, 0.0, 3.0, true}});
    CHECK(mirrorFor(mixed, 2.2, 0.0) == 1);
    CHECK(mirrorFor(mixed, 5.0, 0.0) == 2);
    CHECK(mirrorFor(mixed, 0.0, 1.0) == 0);
    CHECK(mirrorFor(mixed, 0.1, 0.1) == -1);
    // So the picture does not go by the order of the list: the same circles listed backwards
    // give every point the same count, and the same first circle under its other number. (One
    // is inside out, one has been moved over its neighbour, and no two are the same size.)
    Mirrors forwards = roundOne(5);
    for (int k = 0; k < 6; ++k) forwards.circles[k].radius *= 1.0 + 0.01 * k;
    forwards.circles[2].outside = true;
    forwards.circles[0].x += 0.3;
    forwards.circles[4].radius = 0.9;
    putInOrder(forwards);
    Mirrors backwards;
    backwards.count = 6;
    for (int k = 0; k < 6; ++k) backwards.circles[k] = forwards.circles[5 - k];
    putInOrder(backwards);
    int mirroredTwice = 0;
    for (int n = 0; n < 4000; ++n) {
        const double px = -3.0 + 6.0 * std::fmod(n * 0.6180339887, 1.0), py = -2.0 + 4.0 * std::fmod(n * 0.7548776662, 1.0);
        const float a = fieldValue<double>(forwards, 300, px, py), b = fieldValue<double>(backwards, 300, px, py);
        REQUIRE(countOf(a) == countOf(b));
        if (countOf(a) > 0) REQUIRE(firstOf(a) == 5 - firstOf(b));
        mirroredTwice += countOf(a) >= 2 ? 1 : 0;
    }
    CHECK(mirroredTwice > 400);
    // And a circle turned inside out among others still leaves them their work: with the top
    // one of the opening six inside out, points inside the others are mirrored as before.
    Mirrors top = roundOne(5);
    top.circles[0].outside = true;
    putInOrder(top);
    CHECK(mirrorFor(top, 0.0, 0.1) == 5);
    CHECK(mirrorFor(top, top.circles[1].x, top.circles[1].y + 0.1) == 1);
    CHECK(mirrorFor(top, 3.0, -3.0) == 0);
    CHECK(countOf(fieldValue<double>(top, 300, 0.2, -0.45)) >= 3);

    // Turned inside out, a circle mirrors what is outside it and leaves its inside alone.
    const Mirrors out = of({{0.0, 0.0, 1.0, true}});
    CHECK(mirrorFor(out, 0.3, 0.3) == -1);
    CHECK(mirrorFor(out, 3.0, 0.0) == 0);
    CHECK(countOf(fieldValue<double>(out, 100, 3.0, 0.0)) == 1);
    CHECK(fieldValue<double>(out, 100, 0.3, 0.3) == 0.0f);

    // Rounded as the card is given them, the numbers are single precision's own.
    const Mirrors exact = rounded(of({{0.1, 0.2, 0.3, false}}));
    CHECK(exact.circles[0].x == static_cast<double>(0.1f));
    CHECK(exact.circles[0].radius == static_cast<double>(0.3f));
    CHECK(firstOf(-1.0f) == -1);
    CHECK(countOf(-1.0f) == -1);
    CHECK(firstOf(3.0f * kGroup + 17.0f) == 3);
    CHECK(countOf(3.0f * kGroup + 17.0f) == 17);
}

TEST_CASE("circles: the arrangements the buttons make touch as they should") {
    // A necklace: each touches the next (their middles as far apart as their radii together),
    // and no other.
    for (int count = kFewestCircles + 1; count <= kMostCircles; ++count) {
        const Mirrors m = necklace(count);
        REQUIRE(m.count == count);
        for (int a = 0; a < count; ++a)
            for (int b = a + 1; b < count; ++b) {
                const double apart = std::hypot(m.circles[a].x - m.circles[b].x, m.circles[a].y - m.circles[b].y);
                const bool neighbours = b == a + 1 || (a == 0 && b == count - 1);
                if (neighbours)
                    CHECK(apart == doctest::Approx(m.circles[a].radius + m.circles[b].radius));
                else
                    CHECK(apart > m.circles[a].radius + m.circles[b].radius + 1e-9);
            }
    }
    CHECK(necklace(1).count == kFewestCircles);
    CHECK(necklace(99).count == kMostCircles);
    // Round one more: the one in the middle touches them all, and is the last.
    const Mirrors six = roundOne(5);
    REQUIRE(six.count == 6);
    for (int a = 0; a < 5; ++a)
        CHECK(std::hypot(six.circles[a].x, six.circles[a].y) == doctest::Approx(six.circles[a].radius + six.circles[5].radius));
    CHECK(roundOne(99).count == kMostCircles);
    // Four that all touch: the three inside touch each other, and each touches the one round
    // them from within (their middles apart by the difference of the radii).
    const Mirrors four = fourThatTouch();
    REQUIRE(four.count == 4);
    CHECK(four.circles[0].outside);
    for (int a = 1; a < 4; ++a) {
        CHECK_FALSE(four.circles[a].outside);
        CHECK(std::hypot(four.circles[a].x, four.circles[a].y) == doctest::Approx(four.circles[0].radius - four.circles[a].radius));
        for (int b = a + 1; b < 4; ++b)
            CHECK(std::hypot(four.circles[a].x - four.circles[b].x, four.circles[a].y - four.circles[b].y) ==
                  doctest::Approx(four.circles[a].radius + four.circles[b].radius));
    }
}

TEST_CASE("circles: where the mirrorings never end") {
    // Circles apart: every point is done with in a few mirrorings but for a dust of points,
    // and the nearer a point is to the dust the more it takes. On the line between two circles
    // the dust has a point that the two swap for ever: where x * x = 1 - 0.75 * 0.75... worked
    // out here by mirroring a guess back and forth until it settles.
    const Mirrors two = of({{-1.0, 0.0, 0.75, false}, {1.0, 0.0, 0.75, false}});
    double x = -0.6, y = 0.0;
    for (int n = 0; n < 200; ++n) {
        // (Backwards: from where a point is, to the point inside the other circle that is
        // mirrored on to it.)
        REQUIRE(mirrored(two, n % 2 == 0 ? 1 : 0, x, y));
    }
    // It is the point both mirrors swap with its twin on the other side.
    double twinX = x, twinY = y;
    REQUIRE(mirrored(two, mirrorFor(two, twinX, twinY), twinX, twinY));
    CHECK(twinX == doctest::Approx(-x));
    int before = 0;
    for (double off : {1e-1, 1e-2, 1e-3, 1e-4, 1e-5}) {
        const int count = countOf(fieldValue<double>(two, 1000, x + off, 0.0));
        CHECK(count > before);
        before = count;
    }
    CHECK(before < 40);  // (each mirroring makes the distance to the dust several times bigger)

    // Circles that touch: the nearer the touching point, the more mirrorings, without end, and
    // far more of them than the dust takes: about one over the distance.
    const Mirrors three = necklace(3);
    const double touchX = 0.5 * (three.circles[0].x + three.circles[1].x), touchY = 0.5 * (three.circles[0].y + three.circles[1].y);
    // (Towards the first circle's middle from the touching point.)
    const double towardsX = (three.circles[0].x - touchX) / three.circles[0].radius;
    const double towardsY = (three.circles[0].y - touchY) / three.circles[0].radius;
    int last = 0;
    for (double off : {1e-1, 1e-2, 1e-3}) {
        const int count = countOf(fieldValue<double>(three, 4000, touchX + off * towardsX, touchY + off * towardsY));
        CHECK(count > 3 * last);
        last = count;
    }
    CHECK(last > 300);
    // With too few goes to follow them, such points have no count.
    CHECK(fieldValue<double>(three, 100, touchX + 1e-3 * towardsX, touchY + 1e-3 * towardsY) == -1.0f);

    // A necklace's mirrorings never end on the circle through its touching points (each mirror
    // crosses that circle squarely, and so mirrors it into itself): points on it take far more
    // mirrorings than points a little off it.
    for (int count : {3, 5, 8}) {
        const Mirrors m = necklace(count);
        const double ring = std::cos(0.5 * kTurn / count);  // how far out the touching points are
        int on = 0, inside = 0, outside = 0;
        for (int n = 0; n < 50; ++n) {
            const double angle = 0.123 + kTurn * n / 50.0;
            const auto countAt = [&](double radius) {
                const float value = fieldValue<double>(m, 4000, radius * std::cos(angle), radius * std::sin(angle));
                return value < 0.0f ? 4000 : countOf(value);
            };
            on += countAt(ring);
            inside += countAt(ring - 0.01);
            outside += countAt(ring + 0.01);
        }
        CAPTURE(count);
        CHECK(on > 4 * inside);
        CHECK(on > 4 * outside);
    }

    // Four that all touch: the same goes for the circle through the touching points of the
    // three inside, which is one circle of the Apollonian gasket their mirrorings fill in.
    const Mirrors four = fourThatTouch();
    const double ring = std::hypot(0.5 * (four.circles[1].x + four.circles[2].x), 0.5 * (four.circles[1].y + four.circles[2].y));
    int on = 0, off = 0;
    for (int n = 0; n < 50; ++n) {
        const double angle = 0.123 + kTurn * n / 50.0;
        const auto countAt = [&](double radius) {
            const float value = fieldValue<double>(four, 4000, radius * std::cos(angle), radius * std::sin(angle));
            return value < 0.0f ? 4000 : countOf(value);
        };
        on += countAt(ring);
        off += countAt(ring - 0.004) + countAt(ring + 0.004);
    }
    CHECK(on > 4 * off);
    // And it has the symmetry of its circles: a third of a turn, and left for right.
    for (int n = 0; n < 200; ++n) {
        const double px = -1.4 + 0.0141 * n, py = 1.3 - 0.0127 * n;
        const double c = std::cos(kTurn / 3.0), s = std::sin(kTurn / 3.0);
        const int here = countOf(fieldValue<double>(four, 400, px, py));
        const int turned = countOf(fieldValue<double>(four, 400, c * px - s * py, s * px + c * py));
        const int flipped = countOf(fieldValue<double>(four, 400, -px, py));
        // (Right at an edge the last digit decides, and turning changes the last digit.)
        if (here != turned || here != flipped) {
            const int nudged = countOf(fieldValue<double>(four, 400, px + 1e-9, py - 1e-9));
            const int back = countOf(fieldValue<double>(four, 400, px - 1e-9, py + 1e-9));
            CHECK((nudged != here || back != here));
        }
    }
}

TEST_CASE("circles: the graphics card draws what the processor works out") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = circlesModule(registry);
    struct Case {
        const char* name;
        Mirrors mirrors;
        uc::View2D view;
        double steadyShare;
        float atLeast;    // the most mirrorings seen, at least
        int goes;         // followed (0: as many as the module chooses)
        int darkAtLeast;  // pixels still being mirrored when the goes run out, at least
    };
    const Mirrors apart = of({{-1.1, 0.5, 0.8, false}, {1.0, 0.7, 0.7, false}, {0.1, -1.0, 0.75, false}, {0.0, 0.35, 0.3, false}});
    const Mirrors over = of({{-0.5, 0.0, 1.0, false}, {0.5, 0.0, 1.0, false}, {0.0, 0.9, 0.8, false}});
    Mirrors eight = necklace(8);
    eight.circles[3].x += 0.2;
    eight.circles[6].outside = true;
    putInOrder(eight);
    // A small circle laid over a big one and listed after it, another small one, and round
    // them all one turned inside out that is listed first.
    const Mirrors laid = of({{0.0, 0.0, 2.5, true}, {0.0, 0.0, 1.5, false}, {0.4, 0.2, 0.4, false}, {-0.5, -0.3, 0.3, false}});
    const Case cases[] = {
        {"as it opens: five round one", roundOne(5), {0.0, 0.0, 3.8}, 0.9, 20.0f, 0, 0},
        {"four that all touch", fourThatTouch(), {0.0, 0.0, 2.6}, 0.85, 20.0f, 0, 0},
        {"four apart", apart, {0.0, 0.0, 4.6}, 0.9, 4.0f, 0, 0},
        {"three that overlap", over, {0.0, 0.0, 4.6}, 0.5, 2.0f, 0, 0},
        {"eight, one moved and one inside out", eight, {0.0, 0.0, 4.6}, 0.5, 4.0f, 0, 0},
        {"small circles laid over a big one, inside a mirror", laid, {0.0, 0.0, 6.0}, 0.5, 4.0f, 0, 0},
        {"closer in, by a touching point", fourThatTouch(), {0.0, 0.97, 0.2}, 0.5, 20.0f, 0, 0},
        {"too few goes: dark where they run out", fourThatTouch(), {0.0, 0.0, 2.6}, 0.5, 5.0f, 12, 150},
        {"too few goes, by a touching point", roundOne(5), {0.0, 0.55, 0.4}, 0.3, 5.0f, 10, 250},
    };
    for (const Case& c : cases) {
        CAPTURE(std::string(c.name));
        uc::Scene scene = module->defaultScene();
        put(scene, c.mirrors);
        scene.params["goes"] = c.goes;
        module->tidy(scene);
        scene.view = c.view;
        const Agreement a = compareField(*module, context, scene, 160, 90, kSingleGrain, 0.02f);
        CHECK(a.steady > a.pixels * c.steadyShare);
        CHECK(a.different == 0);
        // (Where the goes run out the card must say so as the processor does: -1.)
        CHECK(a.inside >= c.darkAtLeast);
        MESSAGE(c.name << ": " << a.steady << " steady of " << a.pixels << ", " << a.different << " different, " << a.undecided
                       << " undecided, " << a.inside << " without a count, values " << a.lowest << " to " << a.highest);
        // The most mirrorings in the picture, by the processor.
        float most = 0.0f;
        for (int py = 0; py < 90; ++py)
            for (int px = 0; px < 160; ++px) {
                const uc::Point2D p = uc::planeFromPixel(scene.view, 160, 90, px + 0.5, py + 0.5);
                double value = 0.0;
                REQUIRE(module->evaluate(scene, p.x, p.y, value));
                if (value >= 0.0) most = std::max(most, static_cast<float>(countOf(static_cast<float>(value))));
            }
        CHECK(most >= c.atLeast);
    }
    // The rough picture a moving view is shown is the same field, in blocks.
    {
        uc::Scene scene = module->defaultScene();
        const Agreement a = compareField(*module, context, scene, 160, 90, kSingleGrain, 0.02f, 4);
        CHECK(a.steady > a.pixels * 0.8);
        CHECK(a.different == 0);
    }
    // A view too deep for single precision (in double where the card can divide in it, on the processor where it cannot): the
    // edge of the small picture of one circle seen in another (at x = -0.55 exactly: 0.75
    // squared over 1.25 from the middle of the circle at -1, and all of those single
    // precision holds exactly).
    {
        uc::Scene scene = module->defaultScene();
        put(scene, of({{-1.0, 0.0, 0.75, false}, {1.0, 0.0, 0.75, false}}));
        module->tidy(scene);
        scene.view = {-0.55, 0.0, 3e-6};
        const Agreement a = compareField(*module, context, scene, 160, 90, kDoubleGrain, 0.02f);
        CHECK(a.steady > a.pixels * 0.9);
        CHECK(a.lowest == 1.0);
        CHECK(a.highest == 2.0);
        CHECK(a.different == 0);
        // And with a circle turned inside out: far outside a mirror of radius 2, the edge of
        // what it shows of a small circle inside it (whose rim at x = 0.25 is seen at x = 16).
        put(scene, of({{0.0, 0.0, 2.0, true}, {0.5, 0.0, 0.25, false}}));
        module->tidy(scene);
        scene.view = {16.0, 0.0, 3e-5};
        const Agreement b = compareField(*module, context, scene, 160, 90, kDoubleGrain, 0.02f);
        CHECK(b.steady > b.pixels * 0.9);
        CHECK(firstOf(static_cast<float>(b.lowest)) == 0);
        CHECK(countOf(static_cast<float>(b.lowest)) == 1);
        CHECK(countOf(static_cast<float>(b.highest)) == 2);
        CHECK(b.different == 0);
    }
}

TEST_CASE("circles: the module's circles are taken hold of, moved, resized, turned inside out, taken away and added") {
    uc::ModuleRegistry registry;
    uc::Module* module = circlesModule(registry);
    uc::Scene scene = module->defaultScene();
    CHECK(module->note(scene) == "circles");
    CHECK(module->probeTools(scene).overlay == "Path of the point");
    CHECK(module->firstView(scene) == scene.view);

    // As it opens: five round one, each with a handle at its middle and a lesser one on its rim.
    std::vector<uc::Handle> handles = module->handles(scene);
    REQUIRE(handles.size() == 12);
    const Mirrors opening = rounded(roundOne(5));
    for (int i = 0; i < 6; ++i) {
        const uc::Handle& middle = handles[static_cast<size_t>(2 * i)];
        const uc::Handle& rim = handles[static_cast<size_t>(2 * i + 1)];
        CHECK(middle.x == opening.circles[i].x);
        CHECK(middle.y == opening.circles[i].y);
        CHECK_FALSE(middle.minor);
        CHECK(rim.minor);
        CHECK_FALSE(middle.other);
        CHECK(std::hypot(rim.x - middle.x, rim.y - middle.y) == doctest::Approx(opening.circles[i].radius));
    }
    CHECK(module->readout(scene).lines[0] == "6 circles. Up to 300 mirrorings followed from every point.");
    double value = 0.0;
    REQUIRE(module->evaluate(scene, 3.0, 3.0, value));
    CHECK(value == 0.0);
    REQUIRE(module->evaluate(scene, 0.1, 0.05, value));
    CHECK(firstOf(static_cast<float>(value)) == 5);

    // Closer in, more mirrorings are followed (in proportion), up to the most there can be;
    // and the setting says how many when it is not left to itself.
    uc::Scene close = scene;
    close.view.height = 0.38;
    CHECK(module->effective(close, "goes") == 3000.0);
    close.view.height = 0.01;
    CHECK(module->effective(close, "goes") == kMostGoes);
    close.params["goes"] = 55.0;
    CHECK(module->effective(close, "goes") == 55.0);

    // The middle moved: the circle goes with it, its size as it was, and the picture changes.
    const uc::Scene before = scene;
    module->handleMoved(scene, 0, 0.3, 1.75);
    module->tidy(scene);
    handles = module->handles(scene);
    CHECK(handles[0].x == doctest::Approx(0.3).epsilon(1e-6));
    CHECK(handles[0].y == 1.75);
    CHECK(std::hypot(handles[1].x - handles[0].x, handles[1].y - handles[0].y) == doctest::Approx(opening.circles[0].radius));
    CHECK(handles[2].x == opening.circles[1].x);
    CHECK_FALSE(module->samePicture(before, scene));
    // The rim's handle moved: the circle is as big as that makes it, its middle where it was,
    // and the handle stays where it was put.
    module->handleMoved(scene, 1, 0.3 - 0.5, 1.75);
    module->tidy(scene);
    handles = module->handles(scene);
    CHECK(handles[0].x == doctest::Approx(0.3).epsilon(1e-6));
    CHECK(handles[1].x == doctest::Approx(-0.2).epsilon(1e-6));
    CHECK(handles[1].y == doctest::Approx(1.75));
    REQUIRE(module->evaluate(scene, 0.3, 1.3, value));
    CHECK(value > 0.0);
    REQUIRE(module->evaluate(scene, 0.3, 1.2, value));
    CHECK(value == 0.0);
    // Not beyond reach, not smaller or bigger than a circle may be, and nothing for a circle
    // that is not there or a place that is nowhere.
    module->handleMoved(scene, 2, 99.0, -99.0);
    module->handleMoved(scene, 3, 4.0, -4.0 + 1e-4);
    module->handleMoved(scene, 5, 0.0, 9.0);
    module->tidy(scene);
    handles = module->handles(scene);
    CHECK(handles[2].x == 4.0);
    CHECK(handles[2].y == -4.0);
    CHECK(std::hypot(handles[3].x - handles[2].x, handles[3].y - handles[2].y) == doctest::Approx(0.05));
    CHECK(std::hypot(handles[5].x - handles[4].x, handles[5].y - handles[4].y) == doctest::Approx(4.0));
    const uc::Scene steady = scene;
    module->handleMoved(scene, 12, 0.0, 0.0);
    module->handleMoved(scene, -1, 0.0, 0.0);
    module->handleMoved(scene, 0, std::nan(""), 0.0);
    module->handleMoved(scene, 1, 0.0, std::nan(""));
    CHECK(scene.params == steady.params);

    // A middle clicked: the circle is turned inside out, marked, and said so; again, and it
    // is back. A click on the rim's handle does nothing.
    scene = module->defaultScene();
    REQUIRE(module->handleClicked(scene, 10));
    module->tidy(scene);
    handles = module->handles(scene);
    CHECK(handles[10].other);
    CHECK(handles[11].other);
    CHECK_FALSE(handles[0].other);
    CHECK(module->readout(scene).lines[0].find("6 circles, one of them turned inside out.") == 0);
    REQUIRE(module->evaluate(scene, 3.0, 3.0, value));
    CHECK(firstOf(static_cast<float>(value)) == 5);
    CHECK(countOf(static_cast<float>(value)) >= 1);
    REQUIRE(module->handleClicked(scene, 10));
    module->tidy(scene);
    CHECK(scene.params == module->defaultScene().params);
    CHECK_FALSE(module->handleClicked(scene, 11));
    CHECK_FALSE(module->handleClicked(scene, 12));
    CHECK_FALSE(module->handleClicked(scene, -1));

    // "Add a circle", up to eight: each a small one, in view, outside every circle there is
    // (while there is room), and the view left where it is.
    for (int count = 7; count <= kMostCircles; ++count) {
        const Mirrors had = rounded(roundOne(5));
        module->pressedAt(scene, "add", uc::Probe{});
        module->tidy(scene);
        handles = module->handles(scene);
        REQUIRE(handles.size() == static_cast<size_t>(2 * count));
        const uc::Handle& made = handles[static_cast<size_t>(2 * count - 2)];
        const uc::Handle& rim = handles[static_cast<size_t>(2 * count - 1)];
        CHECK(std::hypot(rim.x - made.x, rim.y - made.y) == doctest::Approx(0.3));
        CHECK(std::fabs(made.y) < 1.9);
        for (int i = 0; i < had.count; ++i)
            CHECK(std::hypot(had.circles[i].x - made.x, had.circles[i].y - made.y) > had.circles[i].radius + 0.3);
        for (int i = 6; i + 1 < count; ++i)
            CHECK(std::hypot(handles[static_cast<size_t>(2 * i)].x - made.x, handles[static_cast<size_t>(2 * i)].y - made.y) > 0.6);
        CHECK(module->firstView(scene) == scene.view);
    }
    // In a closer view the one added is smaller in proportion, and in that view; in a very
    // close one, as small as a circle can be.
    {
        uc::Scene nearer = module->defaultScene();
        nearer.view = {0.5, 0.25, 0.38};
        module->pressedAt(nearer, "add", uc::Probe{});
        module->tidy(nearer);
        const std::vector<uc::Handle> closer = module->handles(nearer);
        REQUIRE(closer.size() == 14);
        CHECK(std::hypot(closer[13].x - closer[12].x, closer[13].y - closer[12].y) == doctest::Approx(0.03));
        CHECK(std::hypot(closer[12].x - 0.5, closer[12].y - 0.25) < 0.19);
        CHECK(module->firstView(nearer) == nearer.view);
        // Its rim's handle can be dragged in to a seventy-sixth of that view's height, and no
        // further: less in a closer view than in the opening one.
        module->handleMoved(nearer, 13, closer[12].x, closer[12].y);
        module->tidy(nearer);
        const std::vector<uc::Handle> shrunk = module->handles(nearer);
        CHECK(std::hypot(shrunk[13].x - shrunk[12].x, shrunk[13].y - shrunk[12].y) == doctest::Approx(0.005));
        uc::Scene deep = module->defaultScene();
        deep.view = {0.5, 0.25, 0.0005};
        module->pressedAt(deep, "add", uc::Probe{});
        module->tidy(deep);
        const std::vector<uc::Handle> tiny = module->handles(deep);
        REQUIRE(tiny.size() == 14);
        CHECK(std::hypot(tiny[13].x - tiny[12].x, tiny[13].y - tiny[12].y) == doctest::Approx(1e-4));
    }
    const uc::Scene full = scene;
    module->pressedAt(scene, "add", uc::Probe{});
    CHECK(scene.params == full.params);
    // With a point held, the new circle goes there.
    uc::Scene held = module->defaultScene();
    module->pressedAt(held, "add", uc::Probe{-1.5, 0.75, true});
    module->tidy(held);
    REQUIRE(module->handles(held).size() == 14);
    CHECK(module->handles(held)[12].x == -1.5);
    CHECK(module->handles(held)[12].y == 0.75);

    // A right-click (on either handle) takes a circle away, and those after it move up, one
    // turned inside out still so, its size and its handle's place with it; the last two stay.
    module->handleMoved(scene, 9, handles[8].x, handles[8].y + 0.7);
    REQUIRE(module->handleClicked(scene, 8));
    module->tidy(scene);
    const std::vector<uc::Handle> was = module->handles(scene);
    REQUIRE(module->handleRemoved(scene, 5));
    module->tidy(scene);
    handles = module->handles(scene);
    REQUIRE(handles.size() == 14);
    for (size_t i = 4; i < 14; ++i) {
        CHECK(handles[i].x == was[i + 2].x);
        CHECK(handles[i].y == was[i + 2].y);
        CHECK(handles[i].other == was[i + 2].other);
    }
    CHECK(handles[6].other);
    CHECK(module->readout(scene).lines[0].find("7 circles, one of them turned inside out.") == 0);
    while (module->handles(scene).size() > 4) {
        REQUIRE(module->handleRemoved(scene, 0));
        module->tidy(scene);
    }
    CHECK_FALSE(module->handleRemoved(scene, 0));
    CHECK_FALSE(module->handleRemoved(scene, 4));
    CHECK_FALSE(module->handleRemoved(scene, -1));
    CHECK(module->handles(scene).size() == 4);
    // One added after some were taken away is a plain small one, whatever was there before.
    scene.view = module->openingView(scene);
    module->pressedAt(scene, "add", uc::Probe{0.0, 0.0, true});
    module->tidy(scene);
    handles = module->handles(scene);
    REQUIRE(handles.size() == 6);
    CHECK_FALSE(handles[4].other);
    CHECK(std::hypot(handles[5].x - handles[4].x, handles[5].y - handles[4].y) == doctest::Approx(0.3));

    // "Back in a necklace": as many as there are, each touching the next, none inside out.
    scene = module->defaultScene();
    REQUIRE(module->handleClicked(scene, 0));
    module->pressedAt(scene, "ring", uc::Probe{});
    module->tidy(scene);
    handles = module->handles(scene);
    REQUIRE(handles.size() == 12);
    const Mirrors ring = rounded(necklace(6));
    for (int i = 0; i < 6; ++i) {
        CHECK(handles[static_cast<size_t>(2 * i)].x == ring.circles[i].x);
        CHECK(handles[static_cast<size_t>(2 * i)].y == ring.circles[i].y);
        CHECK_FALSE(handles[static_cast<size_t>(2 * i)].other);
    }
    // "Four that all touch": four, the first inside out.
    module->pressedAt(scene, "gasket", uc::Probe{});
    module->tidy(scene);
    handles = module->handles(scene);
    REQUIRE(handles.size() == 8);
    CHECK(handles[0].other);
    CHECK_FALSE(handles[2].other);
    CHECK(module->readout(scene).lines[0].find("4 circles, one of them turned inside out.") == 0);
    REQUIRE(module->evaluate(scene, 0.0, 0.0, value));
    CHECK(value == 0.0);  // (the gap in the middle of the three is mirrored by nothing)

    // The circles' outlines are drawn over the picture, one each, closed, on the circle, in
    // pieces short enough to keep to the curve; a circle inside out in another colour; and
    // not at all when they are turned off.
    uc::Traces traces;
    module->traces(scene, traces);
    REQUIRE(traces.lines.size() == 4);
    const Mirrors four = rounded(fourThatTouch());
    // How far the straight pieces of an outline stray inside its circle, at most.
    const auto strays = [](const uc::Trace& outline, const Circle& c) {
        double most = 0.0;
        for (size_t k = 1; k < outline.points.size(); ++k) {
            const double mx = 0.5 * (outline.points[k].x + outline.points[k - 1].x),
                         my = 0.5 * (outline.points[k].y + outline.points[k - 1].y);
            most = std::max(most, std::fabs(std::hypot(mx - c.x, my - c.y) - c.radius));
        }
        return most;
    };
    for (int i = 0; i < 4; ++i) {
        const uc::Trace& outline = traces.lines[static_cast<size_t>(i)];
        CHECK_FALSE(outline.fades);
        CHECK_FALSE(outline.head);
        REQUIRE(outline.points.size() >= 25);
        CHECK(outline.points.front().x == doctest::Approx(outline.points.back().x));
        CHECK(outline.points.front().y == doctest::Approx(outline.points.back().y));
        for (const uc::Point2D& p : outline.points)
            CHECK(std::hypot(p.x - four.circles[i].x, p.y - four.circles[i].y) == doctest::Approx(four.circles[i].radius));
        CHECK(strays(outline, four.circles[i]) < scene.view.height / 3000.0);
    }
    CHECK(traces.lines[0].blue != traces.lines[1].blue);
    CHECK(traces.spots.empty());
    // In a close view by a touching point (the big circle's and the top one's, at (0, 1)) only
    // the circles that pass through the view are drawn, as arcs across it, and as true to
    // the curve for the view's size as before: they do not turn into straight lines.
    {
        uc::Scene byTouch = scene;
        byTouch.view = {0.0, 0.999, 0.004};
        uc::Traces arcs;
        module->traces(byTouch, arcs);
        REQUIRE(arcs.lines.size() == 2);
        for (int i = 0; i < 2; ++i) {
            const uc::Trace& arc = arcs.lines[static_cast<size_t>(i)];
            REQUIRE(arc.points.size() >= 25);
            CHECK(arc.points.size() <= 4097);
            for (const uc::Point2D& p : arc.points) {
                REQUIRE(std::hypot(p.x - four.circles[i].x, p.y - four.circles[i].y) == doctest::Approx(four.circles[i].radius));
                REQUIRE(std::hypot(p.x, p.y - 0.999) < 0.004 * 1.6);
            }
            CHECK(strays(arc, four.circles[i]) < 0.004 / 3000.0);
            // (It crosses the whole view: its ends are beyond the picture's corners.)
            CHECK(std::hypot(arc.points.front().x, arc.points.front().y - 0.999) > 0.004 * 1.2);
            CHECK(std::hypot(arc.points.back().x, arc.points.back().y - 0.999) > 0.004 * 1.2);
        }
        // A view with no circle through it has no outlines.
        byTouch.view = {0.0, 0.0, 0.01};
        module->traces(byTouch, arcs);
        CHECK(arcs.lines.empty());
    }
    scene.params["outlines"] = 0.0;
    module->traces(scene, traces);
    CHECK(traces.lines.empty());
    CHECK(module->handles(scene).size() == 8);  // (they can still be taken hold of)

    // "Path of the point": where a point's mirrorings take it, ending where no circle
    // mirrors it.
    uc::Overlay overlay;
    scene = module->defaultScene();
    module->overlay(scene, uc::Probe{0.1, 0.05, true}, overlay);
    REQUIRE(overlay.path.size() >= 2);
    CHECK(overlay.path[0].x == 0.1);
    REQUIRE(module->evaluate(scene, 0.1, 0.05, value));
    CHECK(overlay.path.size() == static_cast<size_t>(countOf(static_cast<float>(value)) + 1));
    REQUIRE(module->evaluate(scene, overlay.path.back().x, overlay.path.back().y, value));
    CHECK(value == 0.0);
    module->overlay(scene, uc::Probe{std::nan(""), 0.0, true}, overlay);
    CHECK(overlay.path.empty());

    // Settings out of range, or not numbers at all, are put right.
    scene = module->defaultScene();
    scene.params["count"] = 99.0;
    scene.params["c0r"] = -5.0;
    scene.params["c1x"] = std::nan("");
    scene.params["goes"] = 1e9;
    module->tidy(scene);
    CHECK(module->handles(scene).size() == 16);
    CHECK(std::hypot(module->handles(scene)[1].x - module->handles(scene)[0].x,
                     module->handles(scene)[1].y - module->handles(scene)[0].y) == doctest::Approx(1e-4));
    CHECK(std::isfinite(module->handles(scene)[2].x));
    CHECK(module->effective(scene, "goes") == kMostGoes);
}

TEST_CASE("circles: the wheel over a circle makes it larger or smaller") {
    uc::ModuleRegistry registry;
    uc::Module* module = circlesModule(registry);
    const uc::Scene before = module->defaultScene();
    const std::vector<uc::Handle> was = module->handles(before);
    REQUIRE(was.size() == 12);
    const double radius = std::hypot(was[3].x - was[2].x, was[3].y - was[2].y);

    // Over its middle or over the handle on its rim: two notches forward, 1.08 x 1.08 as large,
    // its middle where it was and the rim's handle the same way out. Nothing else moves.
    for (const int handle : {2, 3}) {
        CAPTURE(handle);
        uc::Scene scene = before;
        REQUIRE(module->handleRolled(scene, handle, 2.0, false));
        module->tidy(scene);
        const std::vector<uc::Handle> now = module->handles(scene);
        REQUIRE(now.size() == 12);
        CHECK(now[2].x == was[2].x);
        CHECK(now[2].y == was[2].y);
        CHECK(now[3].x - now[2].x == doctest::Approx((was[3].x - was[2].x) * 1.08 * 1.08));
        CHECK(now[3].y - now[2].y == doctest::Approx((was[3].y - was[2].y) * 1.08 * 1.08));
        for (const size_t other : {size_t{0}, size_t{1}, size_t{4}, size_t{5}, size_t{10}, size_t{11}}) {
            CHECK(now[other].x == was[other].x);
            CHECK(now[other].y == was[other].y);
        }
        CHECK_FALSE(module->samePicture(before, scene));
        REQUIRE(module->handleRolled(scene, handle, -2.0, false));
        module->tidy(scene);
        const std::vector<uc::Handle> back = module->handles(scene);
        CHECK(std::hypot(back[3].x - back[2].x, back[3].y - back[2].y) == doctest::Approx(radius));
    }

    // As far as dragging the rim could take it, and no further, either way.
    uc::Scene scene = before;
    for (int i = 0; i < 300; ++i) CHECK(module->handleRolled(scene, 2, 1.0, false));
    module->tidy(scene);
    std::vector<uc::Handle> now = module->handles(scene);
    const double largest = std::hypot(now[3].x - now[2].x, now[3].y - now[2].y);
    uc::Scene dragged = before;
    module->handleMoved(dragged, 3, 1e6, 0.0);
    module->tidy(dragged);
    const std::vector<uc::Handle> pulled = module->handles(dragged);
    CHECK(largest == doctest::Approx(std::hypot(pulled[3].x - pulled[2].x, pulled[3].y - pulled[2].y)));
    for (int i = 0; i < 600; ++i) CHECK(module->handleRolled(scene, 2, -1.0, false));
    module->tidy(scene);
    now = module->handles(scene);
    const double least = std::hypot(now[3].x - now[2].x, now[3].y - now[2].y);
    uc::Scene pushed = before;
    module->handleMoved(pushed, 3, now[2].x, now[2].y);
    module->tidy(pushed);
    const std::vector<uc::Handle> pushedIn = module->handles(pushed);
    CHECK(least > 0.0);
    CHECK(least < radius * 0.2);
    CHECK(least == doctest::Approx(std::hypot(pushedIn[3].x - pushedIn[2].x, pushedIn[3].y - pushedIn[2].y)));
    // (Against either end the rim's handle stays at the angle it was dragged to, digit for digit.)
    const double angleWas = scene.param("c1a", -9.0);
    CHECK(module->handleRolled(scene, 2, -1.0, false));
    CHECK(scene.param("c1a", 9.0) == angleWas);

    // A circle smaller than this view would let one be made (it was made in a closer view) is
    // not made larger by rolling back, and grows from the size it is.
    scene = before;
    scene.params["c1r"] = least * 0.8;
    module->tidy(scene);
    now = module->handles(scene);
    REQUIRE(std::hypot(now[3].x - now[2].x, now[3].y - now[2].y) == doctest::Approx(least * 0.8));
    CHECK(module->handleRolled(scene, 2, -1.0, false));
    module->tidy(scene);
    now = module->handles(scene);
    CHECK(std::hypot(now[3].x - now[2].x, now[3].y - now[2].y) == doctest::Approx(least * 0.8));
    CHECK(module->handleRolled(scene, 2, 1.0, false));
    module->tidy(scene);
    now = module->handles(scene);
    CHECK(std::hypot(now[3].x - now[2].x, now[3].y - now[2].y) == doctest::Approx(least * 0.8 * 1.08));

    // A circle turned is the same circle: with Shift the wheel is the view's. So it is for
    // nonsense and for a handle there is not.
    scene = before;
    CHECK_FALSE(module->handleRolled(scene, 2, 1.0, true));
    CHECK_FALSE(module->handleRolled(scene, 12, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, -1, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, 2, std::nan(""), false));
    CHECK(scene.params == before.params);
}
