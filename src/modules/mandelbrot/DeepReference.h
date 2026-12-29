#pragma once
#include "kit/BigFixed.h"

#include <atomic>
#include <thread>
#include <vector>

// Deep zoom. Past about ten trillion times, a double has too few digits to tell one pixel's point
// from the next. So one point's path is worked out with as many digits as the depth needs, slowly,
// on the processor; and every pixel is then worked out as a small difference from that path, which
// ordinary doubles hold perfectly well (deep.hlsl). This file is the path.
//
// The rule is z -> z to a whole power, + c. On the map (the Mandelbrot set, or a Multibrot) the
// path is that of one c, starting from z = 0. In a Julia set c is fixed and the path is that of one
// starting z; such a picture needs a second path as well, that of 0 under the same c, which is
// simply the map's path for that c (deep.hlsl says why).

namespace uc::modules::mandelbrot {

// Which rule a path follows.
struct PathRule {
    int power = 2;       // z squared, or z to a higher whole power
    bool julia = false;  // false: the path starts at 0 and its point is c. true: it starts at its
                         // point, and c is `constant`
    BigPoint constant;   // a Julia set's c, exactly as it was used
};
inline bool operator==(const PathRule& a, const PathRule& b) {
    return a.power == b.power && a.julia == b.julia && (!a.julia || a.constant == b.constant);
}
inline bool operator!=(const PathRule& a, const PathRule& b) {
    return !(a == b);
}

// The path of one point under z -> z^power + c: of one c, starting from z = 0; or, in a Julia set,
// of one starting z.
struct ReferencePath {
    BigPoint point;  // c (or a Julia set's starting z), exactly as it was used
    PathRule rule;
    int pieces = 0;             // how many pieces after the point the sums kept (kit/BigFixed.h)
    std::vector<double> steps;  // z after 0, 1, 2, ... steps, as doubles: x then y for each
    bool escaped = false;       // the last step is the first to leave: the path ends there
    BigFixed x, y;              // z after the last step done in long numbers: where to carry on from

    // How many steps have been taken.
    int count() const { return steps.empty() ? 0 : static_cast<int>(steps.size() / 2) - 1; }
};

// How many pieces a path needs to be good for pixels of this size, with room to zoom a good way
// further before a new one is needed; and the finest pixel a path of so many pieces is good for.
int piecesFor(double pixelSize);
double finestPixelFor(int pieces);

// A path's digits are counted from the size of a pixel, since a pixel is the least two points of
// the picture differ by. On the map that stays so: the pixels' own offsets are added in again
// at every step. In a Julia set nothing is added, and a step from near 0 makes differences
// far smaller (two points h apart, h from 0, are about h^power apart a step later). The path
// must then be right to that much, or it is no path of this picture's at all.
//
// This follows the difference between two neighbouring pixels along a Julia set's path (its
// first point, and `laterSteps` more: x then y for each) and gives the least it comes to, as a
// power of 2 of its size at the start: 0, or less. `pixelBits` is the pixel's size as a power of
// 2, `reach` how far in pixels the picture's furthest pixel is from the path's point (0: the
// path's own point alone is asked about). It stops once the picture has spread as wide as the
// set, after which its pixels go their own ways.
double leanBits(double firstX, double firstY, const double* later, int laterSteps, int power, double pixelBits, double reach);

// An empty path, from 0, for the c nearest `point` that `pieces` pieces can hold.
ReferencePath startPath(const BigPoint& point, int pieces, int power = 2);
// An empty path for a Julia set: from the z nearest `start`, under the c nearest `constant`.
ReferencePath startJuliaPath(const BigPoint& start, const BigPoint& constant, int pieces, int power = 2);
// The largest size of z from which one more step is still worked out in long numbers. Past it
// the step is done in doubles: the long numbers have no room for the answer, and the step is
// the path's last anyway (it leaves), where a double is all that is kept of it.
double furthestLongStep(int power);
// Carries a path on until it has `count` steps, or escapes, or `stop` is set (looked at now and then).
void extendPath(ReferencePath& path, int count, const std::atomic<bool>& stop);

// Carries a path on in a thread of its own, so that the window stays lively meanwhile. One job at a time.
class PathWorker {
public:
    PathWorker() = default;
    ~PathWorker() { abandon(); }
    PathWorker(const PathWorker&) = delete;
    PathWorker& operator=(const PathWorker&) = delete;

    void start(ReferencePath from, int count);
    bool busy() const { return busy_; }
    // The job in hand has been carried as far as was asked.
    bool finished() const { return busy_ && done_.load(); }
    // What the job in hand is working on, and how many steps it was asked for.
    const BigPoint& point() const { return point_; }
    const PathRule& rule() const { return rule_; }
    int pieces() const { return pieces_; }
    int count() const { return count_; }
    // The job's path. Waits for it if it is not finished.
    ReferencePath take();
    // Stops the job and throws its work away.
    void abandon();

private:
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> done_{false};
    bool busy_ = false;
    ReferencePath work_;  // the thread's alone while it runs
    BigPoint point_;
    PathRule rule_;
    int pieces_ = 0;
    int count_ = 0;
};

}  // namespace uc::modules::mandelbrot
