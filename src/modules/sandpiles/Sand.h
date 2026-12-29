// Sandpiles: grains of sand on a table of squares. A square that holds four or more grains
// topples: it gives one grain to each of the four squares beside it. A grain given past the
// table's edge is lost. (The abelian sandpile of Bak, Tang and Wiesenfeld.)
//
// These are the rules for the processor. step.hlsl does the same on the graphics card, where a
// square's grains are kept in a float (whole numbers up to 16 million are exact in one), and
// the tests hold the two together square for square.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace uc::modules::sandpiles {

constexpr uint32_t kTopplesAt = 4;
constexpr uint32_t kMostGrains = 10000000;  // on one square: more is not kept

// One round: every square with four or more grains gives away as many fours as it has, a
// grain of each four to each neighbour, all at once. Rows run top to bottom.
inline void step(int width, int height, const std::vector<uint32_t>& from, std::vector<uint32_t>& to) {
    to.resize(from.size());
    const auto given = [&](int x, int y) -> uint32_t {
        if (x < 0 || y < 0 || x >= width || y >= height) return 0;
        return from[static_cast<size_t>(y) * width + x] / kTopplesAt;
    };
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const uint32_t self = from[static_cast<size_t>(y) * width + x];
            to[static_cast<size_t>(y) * width + x] =
                std::min(self % kTopplesAt + given(x, y - 1) + given(x - 1, y) + given(x + 1, y) + given(x, y + 1), kMostGrains);
        }
}

// Whether nothing is left to topple.
inline bool settled(const std::vector<uint32_t>& cells) {
    for (const uint32_t grains : cells)
        if (grains >= kTopplesAt) return false;
    return true;
}

inline unsigned long long grainsIn(const std::vector<uint32_t>& cells) {
    unsigned long long sum = 0;
    for (const uint32_t grains : cells) sum += grains;
    return sum;
}
inline int toppling(const std::vector<uint32_t>& cells) {
    int count = 0;
    for (const uint32_t grains : cells) count += grains >= kTopplesAt ? 1 : 0;
    return count;
}

// ---- How a table starts ----

struct Setup {
    int width = 512;
    int height = 288;
    uint32_t pile = 100000;  // grains heaped on the middle square
    uint32_t level = 0;      // grains on every square to begin with, 0 to 3
    // How many times the table has been started again: it tells one running from the next, so
    // that a table poured on at step 0 and started again is made afresh.
    int restarts = 0;
};

inline std::vector<uint32_t> startOf(const Setup& setup) {
    std::vector<uint32_t> cells(static_cast<size_t>(setup.width) * setup.height, std::min<uint32_t>(setup.level, 3));
    cells[static_cast<size_t>(setup.height / 2) * setup.width + setup.width / 2] += std::min(setup.pile, kMostGrains - 3);
    return cells;
}

// The table after so many rounds. (For the tests.)
inline std::vector<uint32_t> tableAt(const Setup& setup, long long rounds) {
    std::vector<uint32_t> cells = startOf(setup), next;
    for (long long i = 0; i < rounds; ++i) {
        step(setup.width, setup.height, cells, next);
        cells.swap(next);
    }
    return cells;
}

// ---- Pouring ----
//
// A touch of the hand: a round patch of squares, each of which gets some grains, or is swept
// clean. Whole numbers decide which squares, so the card and the processor cannot differ.
constexpr int kBroadestHand = 12;

struct Dab {
    int x = 0, y = 0;  // the middle square, across and down from the top left
    int radius = 0;    // squares either side of it (0: that square alone)
    int grains = 1;    // given to each square; less than 0: the square is swept clean
    // The hand came here from a touch on another square (fromX, fromY) in the same drag: the
    // squares that touch covered have had their grains, and get none from this one.
    bool joined = false;
    int fromX = 0, fromY = 0;
};

inline bool patchCovers(int middleX, int middleY, int radius, int x, int y) {
    const long long dx = x - middleX, dy = y - middleY, r = radius;
    return dx * dx + dy * dy <= r * r + r;
}
inline bool covers(const Dab& dab, int x, int y) {
    return patchCovers(dab.x, dab.y, dab.radius, x, y) && !(dab.joined && patchCovers(dab.fromX, dab.fromY, dab.radius, x, y));
}

// Whether a touch reaches any square of the table at all.
inline bool reaches(const Dab& dab, int width, int height) {
    return dab.x >= -dab.radius && dab.y >= -dab.radius && dab.x < width + dab.radius && dab.y < height + dab.radius;
}

inline void pour(std::vector<uint32_t>& cells, int width, int height, const Dab& dab) {
    if (!reaches(dab, width, height)) return;
    for (int y = std::max(dab.y - dab.radius, 0); y <= std::min(dab.y + dab.radius, height - 1); ++y)
        for (int x = std::max(dab.x - dab.radius, 0); x <= std::min(dab.x + dab.radius, width - 1); ++x) {
            if (!covers(dab, x, y)) continue;
            uint32_t& cell = cells[static_cast<size_t>(y) * width + x];
            cell = dab.grains < 0 ? 0 : std::min(cell + static_cast<uint32_t>(dab.grains), kMostGrains);
        }
}

// A stroke from one place to another (in squares across and down, with fractions) as touches
// on each square it passes over: one touch a square, however fast or slowly the hand moved,
// and none for a hand that has not left the square it was on (unless the stroke begins there).
// Each touch after the first is joined to the one before, so that a broad hand gives a square
// its grains when it first comes over it and not again at every square it moves. (A broad
// hand dragged on a slant still gives a few squares at its rim twice: its round patch is made
// of squares, and its path of steps.)
inline void dabsFor(double fromX, double fromY, double toX, double toY, int radius, int grains, bool begins, std::vector<Dab>& out) {
    if (!(std::fabs(fromX) < 1e7 && std::fabs(fromY) < 1e7 && std::fabs(toX) < 1e7 && std::fabs(toY) < 1e7)) return;
    const int reach = std::min(std::max(radius, 0), kBroadestHand);
    const int ax = static_cast<int>(std::floor(fromX)), ay = static_cast<int>(std::floor(fromY));
    const int bx = static_cast<int>(std::floor(toX)), by = static_cast<int>(std::floor(toY));
    const int pieces = std::min(std::max(std::abs(bx - ax), std::abs(by - ay)), 512);
    const auto at = [&](int i) {
        const double part = pieces > 0 ? static_cast<double>(i) / pieces : 0.0;
        Dab dab;
        dab.x = static_cast<int>(std::lround(ax + (bx - ax) * part));
        dab.y = static_cast<int>(std::lround(ay + (by - ay) * part));
        return dab;
    };
    for (int i = begins ? 0 : 1; i <= pieces; ++i) {
        Dab dab = at(i);
        dab.radius = reach;
        dab.grains = grains < 0 ? -1 : grains;
        if (i > 0) {
            const Dab before = at(i - 1);
            dab.joined = true;
            dab.fromX = before.x;
            dab.fromY = before.y;
        }
        out.push_back(dab);
    }
}

// ---- Colour ----
// Where on the palette's loop a square's colour is: none, one, two, three, and toppling.
inline float inkOf(uint32_t grains) {
    return grains >= kTopplesAt ? 0.95f : 0.22f * static_cast<float>(grains);
}

}  // namespace uc::modules::sandpiles
