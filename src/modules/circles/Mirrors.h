#pragma once
// Circles that are mirrors: each turns one side of itself into the other.
//
// Mirroring in a circle (inversion) sends a point at distance d from the circle's middle to the
// point on the same ray at distance r * r / d: what was inside comes out, what was outside goes
// in, and the circle itself stays put. A circle here mirrors only the points on one side of it:
// those inside it or, if it has been turned inside out, those outside it. A point is mirrored
// again and again, each time in the first circle that has it on that side, until none has; the
// picture is how many mirrorings that took. Where it never ends is the pattern's limit set.
//
// The same sums as field.hlsl, which the tests hold it to.

#include <cmath>

namespace uc::modules::circles {

const int kMostCircles = 8;
const int kFewestCircles = 2;
const float kGroup = 4096.0f;  // a field value is the first mirror's number times this, plus the count
const int kMostGoes = 4000;    // so the count stays below kGroup

struct Circle {
    double x = 0.0, y = 0.0;
    double radius = 1.0;
    bool outside = false;  // turned inside out: it mirrors what is outside it
};

struct Mirrors {
    Circle circles[kMostCircles];
    int count = 0;
    // The order the circles are tried in: see putInOrder. (Made by it; as the list stands
    // until then.)
    int order[kMostCircles] = {0, 1, 2, 3, 4, 5, 6, 7};
};

// Where the mirroring sides of two circles overlap, the one with the smaller side has the
// point: a small circle laid over a big one, any plain circle before one turned inside out
// (whose side has no end), and of two turned inside out the bigger. Of two alike, the earlier
// in the list. So what a circle does never goes by where in the list it happens to be, and a
// circle is never left with nothing to mirror by a bigger one laid over it.
inline void putInOrder(Mirrors& m) {
    const auto before = [&](int a, int b) {
        const Circle& p = m.circles[a];
        const Circle& q = m.circles[b];
        if (p.outside != q.outside) return !p.outside;
        if (p.radius != q.radius) return p.outside ? p.radius > q.radius : p.radius < q.radius;
        return a < b;
    };
    for (int k = 0; k < kMostCircles; ++k) m.order[k] = k;
    for (int i = 1; i < m.count && i < kMostCircles; ++i) {
        const int moving = m.order[i];
        int j = i;
        for (; j > 0 && before(moving, m.order[j - 1]); --j) m.order[j] = m.order[j - 1];
        m.order[j] = moving;
    }
}

// The mirrors with every number rounded to single precision, as the card is given them. (The
// card and the processor then work from the very same numbers.)
inline Mirrors rounded(Mirrors m) {
    for (int k = 0; k < m.count; ++k) {
        m.circles[k].x = static_cast<double>(static_cast<float>(m.circles[k].x));
        m.circles[k].y = static_cast<double>(static_cast<float>(m.circles[k].y));
        m.circles[k].radius = static_cast<double>(static_cast<float>(m.circles[k].radius));
    }
    putInOrder(m);
    return m;
}

// A necklace: `count` circles round a ring of radius 1, each touching the next.
inline Mirrors necklace(int count) {
    Mirrors m;
    m.count = count < kFewestCircles ? kFewestCircles : (count > kMostCircles ? kMostCircles : count);
    const double turn = 6.283185307179586 / m.count;
    for (int k = 0; k < m.count; ++k) {
        // (The first at the top, so that three make a triangle the right way up.)
        const double angle = 1.5707963267948966 + turn * k;
        m.circles[k] = {std::cos(angle), std::sin(angle), std::sin(0.5 * turn), false};
    }
    putInOrder(m);
    return m;
}

// A necklace of `count` round one more in the middle that touches them all (so no more than
// one short of the most there can be). The middle one is the last.
inline Mirrors roundOne(int count) {
    Mirrors m = necklace(count < kMostCircles - 1 ? count : kMostCircles - 1);
    m.circles[m.count] = {0.0, 0.0, 1.0 - m.circles[0].radius, false};
    ++m.count;
    putInOrder(m);
    return m;
}

// Four that all touch: three in a ring, each touching the other two, and round them one turned
// inside out that touches all three. Their mirrorings fill in the Apollonian gasket.
inline Mirrors fourThatTouch() {
    Mirrors m;
    m.count = 4;
    const double inner = 2.0 * std::sqrt(3.0) - 3.0;  // three of this radius fit inside a circle of radius 1
    m.circles[0] = {0.0, 0.0, 1.0, true};
    for (int k = 0; k < 3; ++k) {
        const double angle = 1.5707963267948966 + 2.0943951023931953 * k;
        m.circles[k + 1] = {(1.0 - inner) * std::cos(angle), (1.0 - inner) * std::sin(angle), inner, false};
    }
    putInOrder(m);
    return m;
}

// Which circle mirrors the point (x, y): the first, in the order they are tried in, that has
// it on its mirroring side, or -1.
template <typename Real>
int mirrorFor(const Mirrors& m, Real x, Real y) {
    for (int i = 0; i < m.count; ++i) {
        const int k = m.order[i];
        const Real dx = x - static_cast<Real>(m.circles[k].x), dy = y - static_cast<Real>(m.circles[k].y);
        const Real d2 = dx * dx + dy * dy, r2 = static_cast<Real>(m.circles[k].radius) * static_cast<Real>(m.circles[k].radius);
        if (m.circles[k].outside ? d2 > r2 : d2 < r2) return k;
    }
    return -1;
}

// The point mirrored in circle `k`. False if it is the circle's very middle, whose image is
// infinitely far away.
template <typename Real>
bool mirrored(const Mirrors& m, int k, Real& x, Real& y) {
    const Real cx = static_cast<Real>(m.circles[k].x), cy = static_cast<Real>(m.circles[k].y);
    const Real dx = x - cx, dy = y - cy;
    const Real d2 = dx * dx + dy * dy, r2 = static_cast<Real>(m.circles[k].radius) * static_cast<Real>(m.circles[k].radius);
    if (!(d2 > 0)) return false;
    x = cx + r2 * dx / d2;
    y = cy + r2 * dy / d2;
    return true;
}

// The field at (px, py): how many mirrorings it takes before no circle mirrors the point any
// more, and which circle the first was. The value is first * kGroup + count (0 for a point no
// circle mirrors), or -1 if it is still being mirrored after `goes`.
template <typename Real>
float fieldValue(const Mirrors& m, int goes, Real px, Real py) {
    Real x = px, y = py;
    int first = 0;
    for (int n = 0; n <= goes; ++n) {
        const int k = mirrorFor(m, x, y);
        if (k < 0) return static_cast<float>(first) * kGroup + static_cast<float>(n);
        if (n == goes) break;
        if (n == 0) first = k;
        if (!mirrored(m, k, x, y)) return -1.0f;
    }
    return -1.0f;
}

// Which circle a field value says mirrored the point first (-1: the point is still being
// mirrored), and how many mirrorings there were.
inline int firstOf(float value) {
    return value < 0.0f ? -1 : static_cast<int>(std::floor(value / kGroup));
}
inline int countOf(float value) {
    return value < 0.0f ? -1 : static_cast<int>(value - static_cast<float>(firstOf(value)) * kGroup + 0.5f);
}

}  // namespace uc::modules::circles
