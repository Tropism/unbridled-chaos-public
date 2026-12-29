#pragma once
// A tree that forks the same way at every fork. The trunk runs from (0, 0) up to (0, 1). At its
// top stand a few branches, each given by where its tip is; and every branch forks at its own
// top just as the trunk does, turned and shrunk as that branch is against the trunk. So each
// branch carries a small copy of the whole tree.
//
// These are the sums, on the processor: the module sends the lines they make to Kit's
// LineCanvas, and the tests work with them directly.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace uc::modules::tree {

const int kMostBranches = 4;      // at a fork
const int kMostGenerations = 60;  // of forks (reached only by a tree of one branch: a spiral)
const double kMostLines = 300000.0;
// How long a branch may be, against the one it grows from. (At 1 the tree would never get
// smaller and never end.)
const double kShortest = 0.05, kLongest = 0.95;
// Half the trunk's width, in trunks. A branch is as much thinner as it is shorter, so that the
// small copy of the tree on a branch is a true copy, widths and all.
const double kTrunkHalfWidth = 0.03;
const double kPi = 3.141592653589793;

// A branch of the first fork: where its tip is.
struct Branch {
    double x = 0.0, y = 1.5;
};
struct Shape {
    Branch branches[kMostBranches];
    int count = 2;
};

// How long a branch is, in trunks, and how far it turns from straight on, in degrees: to the
// left (anticlockwise) counted up, to the right down, from -180 to 180.
inline double lengthOf(const Branch& b) {
    return std::hypot(b.x, b.y - 1.0);
}
inline double turnOf(const Branch& b) {
    return std::atan2(-b.x, b.y - 1.0) * 180.0 / kPi;
}
inline Branch branchOf(double length, double turn) {
    const double angle = turn * kPi / 180.0;
    return {-length * std::sin(angle), 1.0 + length * std::cos(angle)};
}
// The branch nearest to `b` that is neither too short nor too long: the same way, and as long
// as it may be. (One with no length, or with numbers that are not numbers, goes straight up.)
inline Branch allowed(const Branch& b) {
    const double length = lengthOf(b);
    if (!(length > 1e-9) || !std::isfinite(length)) return branchOf(kShortest, 0.0);
    const double wanted = std::min(std::max(length, kShortest), kLongest);
    return {b.x * wanted / length, 1.0 + (b.y - 1.0) * wanted / length};
}
// The same branch on the other side of the trunk.
inline Branch mirrored(const Branch& b) {
    return {-b.x, b.y};
}

// A tree with two branches alike, one each side: `length` long, turned `turn` degrees.
inline Shape twoAlike(double length, double turn) {
    Shape shape;
    shape.count = 2;
    shape.branches[0] = branchOf(length, turn);
    shape.branches[1] = branchOf(length, -turn);
    return shape;
}

// How many lines a tree has whose twigs are `generations` forks from the trunk: the trunk, its
// branches, their branches and so on.
inline double linesIn(int count, int generations) {
    double lines = 0.0, level = 1.0;
    for (int g = 0; g <= generations; ++g, level *= count) lines += level;
    return lines;
}
// The most generations a tree of `count` branches a fork is drawn with.
inline int mostGenerationsFor(int count) {
    int most = 1;
    while (most < kMostGenerations && linesIn(count, most + 1) <= kMostLines) ++most;
    return most;
}

struct Line {
    double fromX = 0.0, fromY = 0.0, toX = 0.0, toY = 0.0;
    int depth = 0;         // forks between it and the trunk (the trunk: 0)
    double scale = 1.0;    // its length, in trunks
    double heading = 0.0;  // which way it points, in degrees anticlockwise from due east, 0 to 360
};

// The tree's lines, a generation at a time: the trunk, then its branches, then theirs. Within a
// generation they come in the order of the lines they grow from, and a fork's branches in the
// order of the shape's.
inline std::vector<Line> grown(const Shape& shape, int generations) {
    // Where a line starts, and the move that carries the trunk on to it, as a complex number m:
    // the line runs from its start to its start + m x i.
    struct Start {
        double x, y, re, im;
    };
    const int count = std::min(std::max(shape.count, 1), kMostBranches);
    // Each branch as such a move: the tip less the trunk's top, divided by i.
    double re[kMostBranches], im[kMostBranches];
    for (int k = 0; k < count; ++k) {
        re[k] = shape.branches[k].y - 1.0;
        im[k] = -shape.branches[k].x;
    }
    std::vector<Line> lines;
    lines.reserve(static_cast<size_t>(std::min(linesIn(count, generations), kMostLines)));
    std::vector<Start> level{{0.0, 0.0, 1.0, 0.0}}, next;
    for (int g = 0; g <= generations; ++g) {
        next.clear();
        if (g < generations) next.reserve(level.size() * static_cast<size_t>(count));
        for (const Start& s : level) {
            Line line;
            line.fromX = s.x;
            line.fromY = s.y;
            line.toX = s.x - s.im;
            line.toY = s.y + s.re;
            line.depth = g;
            line.scale = std::hypot(s.re, s.im);
            const double heading = std::atan2(s.re, -s.im) * 180.0 / kPi;
            line.heading = heading < 0.0 ? heading + 360.0 : heading;
            lines.push_back(line);
            if (g < generations)
                for (int k = 0; k < count; ++k)
                    next.push_back({line.toX, line.toY, s.re * re[k] - s.im * im[k], s.re * im[k] + s.im * re[k]});
        }
        level.swap(next);
    }
    return lines;
}

// How many of a tree's lines are drawn when `share` of its growing is done (0 to 1): it grows a
// generation at a time, each taking as long as the last, and within a generation line by line.
inline size_t grownSoFar(int count, int generations, double share) {
    const double all = linesIn(count, generations);
    if (!(share < 1.0)) return static_cast<size_t>(all);
    if (!(share > 0.0)) return 0;
    const double at = share * (generations + 1);
    const int whole = static_cast<int>(std::floor(at));
    const double before = whole > 0 ? linesIn(count, whole - 1) : 0.0;
    const double level = linesIn(count, whole) - before;
    return static_cast<size_t>(std::min(std::floor(before + (at - whole) * level + 0.5), all));
}

// The dimension of the tips of the twigs, were the tree grown for ever and its copies of itself
// clear of each other: the number D for which the branches' lengths, each raised to the power
// D, add up to 1. (For two branches each half the trunk's length it is 1: 1/2 + 1/2.) Where the
// copies overlap, the tips' true dimension is no more than this, and never more than a plane's 2.
// 0 for a tree of one branch, whose tips close in on one point.
inline double tipsDimension(const Shape& shape) {
    const int count = std::min(std::max(shape.count, 1), kMostBranches);
    if (count < 2) return 0.0;
    const auto sum = [&](double d) {
        double total = 0.0;
        for (int k = 0; k < count; ++k) total += std::pow(lengthOf(shape.branches[k]), d);
        return total;
    };
    double low = 0.0, high = 1.0;
    while (sum(high) > 1.0 && high < 1e6) high *= 2.0;
    for (int n = 0; n < 80; ++n) {
        const double middle = 0.5 * (low + high);
        (sum(middle) > 1.0 ? low : high) = middle;
    }
    return 0.5 * (low + high);
}

// No part of the tree is further than this from the trunk's foot: the lengths of the trunk, a
// longest branch, a longest branch of that and so on, added up.
inline double reachOf(const Shape& shape) {
    double longest = 0.0;
    for (int k = 0; k < std::min(std::max(shape.count, 1), kMostBranches); ++k) longest = std::max(longest, lengthOf(shape.branches[k]));
    return 1.0 / (1.0 - std::min(longest, 0.999));
}

}  // namespace uc::modules::tree
