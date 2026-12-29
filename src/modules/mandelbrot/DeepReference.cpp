#include "DeepReference.h"

#include "Formula.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace uc::modules::mandelbrot {

namespace {

// Bits kept beyond the size of a pixel, so that the rounding in each step of the path (which grows
// along the path just as a pixel's own offset does) stays thousands of millions of times smaller
// than the offsets it is compared with.
const int kGuardBits = 32;
// Bits of room to zoom further in before a path with more digits is needed: about 19 decimal places.
const int kRoomBits = 64;

// A complex number in long numbers, and the two sums the path needs of it.
struct Long {
    BigFixed x, y;
};
Long squared(const Long& z, int pieces) {
    const BigFixed xx = BigFixed::multiply(z.x, z.x, pieces);
    const BigFixed yy = BigFixed::multiply(z.y, z.y, pieces);
    const BigFixed xy = BigFixed::multiply(z.x, z.y, pieces);
    return {xx - yy, xy.doubled()};
}
Long times(const Long& a, const Long& b, int pieces) {
    return {BigFixed::multiply(a.x, b.x, pieces) - BigFixed::multiply(a.y, b.y, pieces),
            BigFixed::multiply(a.x, b.y, pieces) + BigFixed::multiply(a.y, b.x, pieces)};
}
// z to a whole power of 2 or more, by squaring and multiplying.
Long powered(const Long& z, int power, int pieces) {
    int top = 1;
    while (top * 2 <= power) top *= 2;
    Long result = z;
    for (int bit = top / 2; bit >= 1; bit /= 2) {
        result = squared(result, pieces);
        if (power & bit) result = times(result, z, pieces);
    }
    return result;
}

}  // namespace

double furthestLongStep(int power) {
    // The whole part of a long number holds up to 2^32. Every product on the way to z^power is
    // at most that size, and two of them are added: so z^power is kept under 2^30.
    return std::pow(2.0, 30.0 / std::max(power, 2));
}

int piecesFor(double pixelSize) {
    const double bits = std::ceil(-std::log2(pixelSize > 0.0 ? pixelSize : 1.0)) + kGuardBits + kRoomBits;
    const int pieces = static_cast<int>(std::ceil(bits / 32.0));
    return std::min(std::max(pieces, 3), BigFixed::kFraction);
}

double finestPixelFor(int pieces) {
    return std::ldexp(1.0, kGuardBits - 32 * pieces);
}

double leanBits(double firstX, double firstY, const double* later, int laterSteps, int power, double pixelBits, double reach) {
    const double reachBits = std::log2(std::max(reach, 1.0));
    double grown = 0.0, lowest = 0.0;
    for (int k = 0; k <= laterSteps; ++k) {
        const double apart = pixelBits + grown;  // how far apart two neighbours are by now
        if (apart + reachBits >= 0.0) break;
        const double x = k == 0 ? firstX : later[2 * (k - 1)];
        const double y = k == 0 ? firstY : later[2 * (k - 1) + 1];
        // The step multiplies a difference by power * z^(power - 1), z being the size of the
        // pixels' own z: the path's, less however far the picture reaches from it, and never
        // less than the difference itself (the pixel nearest 0 is about that far from it).
        const double clear = std::hypot(x, y) - reach * std::exp2(apart);
        double size = apart;
        if (clear > 0.0) size = std::max(size, std::log2(clear));
        grown += std::log2(static_cast<double>(power)) + (power - 1) * size;
        lowest = std::min(lowest, grown);
    }
    return lowest;
}

ReferencePath startPath(const BigPoint& point, int pieces, int power) {
    ReferencePath path;
    path.pieces = std::min(std::max(pieces, 1), BigFixed::kFraction);
    path.point = {point.x.cut(path.pieces), point.y.cut(path.pieces)};
    path.rule.power = std::min(std::max(power, 2), kHighestPower);
    return path;
}

ReferencePath startJuliaPath(const BigPoint& start, const BigPoint& constant, int pieces, int power) {
    ReferencePath path = startPath(start, pieces, power);
    path.rule.julia = true;
    path.rule.constant = {constant.x.cut(path.pieces), constant.y.cut(path.pieces)};
    return path;
}

void extendPath(ReferencePath& path, int count, const std::atomic<bool>& stop) {
    const bool julia = path.rule.julia;
    const int power = path.rule.power;
    if (path.steps.empty()) {
        path.x = julia ? path.point.x : BigFixed();
        path.y = julia ? path.point.y : BigFixed();
        path.steps = {path.x.toDouble(), path.y.toDouble()};
        path.escaped = false;
    }
    path.steps.reserve(static_cast<size_t>(std::max(count, 0)) * 2 + 2);
    const int pieces = path.pieces;
    const BigPoint& c = julia ? path.rule.constant : path.point;
    const double furthest = furthestLongStep(power);
    for (int taken = path.count(); taken < count && !path.escaped; ++taken) {
        if ((taken & 127) == 0 && stop.load()) return;
        double x = path.steps[path.steps.size() - 2], y = path.steps[path.steps.size() - 1];
        if (!(x * x + y * y <= furthest * furthest)) {
            // Too far out for the long numbers to hold the next step, which leaves in any case.
            // (Only a Julia set's path can begin so far out, and only a power of 4 or more can
            // get there from inside the distance called "escaped".)
            step(power == 2 ? Formula::Mandelbrot : Formula::Multibrot, power, x, y, c.x.toDouble(), c.y.toDouble());
            path.steps.push_back(std::isfinite(x) ? x : 1e30);
            path.steps.push_back(std::isfinite(y) ? y : 1e30);
            path.escaped = true;
            break;
        }
        if (power == 2) {
            // z * z + c, in its two parts.
            const BigFixed xx = BigFixed::multiply(path.x, path.x, pieces);
            const BigFixed yy = BigFixed::multiply(path.y, path.y, pieces);
            const BigFixed xy = BigFixed::multiply(path.x, path.y, pieces);
            path.x = xx - yy + c.x;
            path.y = xy.doubled() + c.y;
        } else {
            const Long next = powered({path.x, path.y}, power, pieces);
            path.x = next.x + c.x;
            path.y = next.y + c.y;
        }
        x = path.x.toDouble();
        y = path.y.toDouble();
        path.steps.push_back(x);
        path.steps.push_back(y);
        if (x * x + y * y > 65536.0) path.escaped = true;  // the same distance the shaders call "escaped"
    }
}

void PathWorker::start(ReferencePath from, int count) {
    abandon();
    work_ = std::move(from);
    point_ = work_.point;
    rule_ = work_.rule;
    pieces_ = work_.pieces;
    count_ = count;
    stop_ = false;
    done_ = false;
    busy_ = true;
    thread_ = std::thread([this, count] {
        extendPath(work_, count, stop_);
        done_ = true;
    });
}

ReferencePath PathWorker::take() {
    if (!busy_) return ReferencePath{};
    if (thread_.joinable()) thread_.join();
    busy_ = false;
    return std::move(work_);
}

void PathWorker::abandon() {
    if (!busy_) return;
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    busy_ = false;
    work_ = ReferencePath{};
}

}  // namespace uc::modules::mandelbrot
