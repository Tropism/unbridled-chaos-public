// Frost: specks that wander at random over a pane of squares and freeze where they touch ice
// (diffusion-limited aggregation, after Witten and Sander). The ice grows into trees.
//
// The wandering is a block rule (the Margolus neighbourhood): at each step the pane is cut
// into blocks of two squares by two, and every block is turned a quarter turn, one way or the
// other at random, taking its specks with it. The next step cuts the blocks one square over
// and one down, so a speck goes from block to block. A block with ice in it is not turned, and
// neither are the half blocks left at the pane's edges on the steps that cut there: specks
// cannot leave the pane. After the turn, a speck with ice on any of the eight squares round it
// may freeze (the ice as it was before the step).
//
// These are the rules for the processor. step.hlsl does the same on the graphics card, where a
// square's number is kept in a float (whole numbers up to 16 million are exact in one), and
// the tests hold the two together square for square.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace uc::modules::frost {

// What a square holds: nothing, a speck that wanders, or ice. Ice is kIce and upwards: kIce
// plus the step it froze at, which the picture is coloured by.
constexpr uint32_t kEmpty = 0, kLoose = 1, kIce = 2;
constexpr uint32_t kLatest = 10000000;  // the latest step a square of ice can tell of
constexpr uint32_t kAlways = 16777216;  // Rule::sticks for a speck that always freezes

inline bool isIce(uint32_t cell) {
    return cell >= kIce;
}

// A well-mixed number from one. (The same in step.hlsl.)
inline uint32_t mixed(uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    n ^= n >> 16;
    return n;
}

struct Rule {
    uint32_t seed = 1;          // the dice
    uint32_t sticks = kAlways;  // the chance that a speck touching ice freezes, in parts of kAlways
};

// The dice for a square (or a block, by its top left square) at a step.
inline uint32_t thrown(uint32_t seed, uint32_t salt, uint32_t step, int x, int y) {
    uint32_t n = mixed((seed + salt) * 0x9e3779b9U + step);
    n = mixed(n ^ (static_cast<uint32_t>(x) * 0x85ebca6bU));
    return mixed(n ^ (static_cast<uint32_t>(y) * 0xc2b2ae35U));
}
constexpr uint32_t kTurnSalt = 0x1f83d9abU, kStickSalt = 0x5be0cd19U;

// One step, the one that takes the pane from `round` to the round after. Rows run top to
// bottom.
inline void step(int width, int height, uint32_t round, const Rule& rule, const std::vector<uint32_t>& from, std::vector<uint32_t>& to) {
    to.resize(from.size());
    const auto at = [&](int x, int y) { return from[static_cast<size_t>(y) * width + x]; };
    const int shift = static_cast<int>(round & 1U);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            uint32_t cell = at(x, y);
            // The square's block, and where in it the square is.
            const int ix = (x + shift) & 1, iy = (y + shift) & 1;
            const int left = x - ix, top = y - iy;
            if (left >= 0 && top >= 0 && left + 1 < width && top + 1 < height &&
                !(isIce(at(left, top)) || isIce(at(left + 1, top)) || isIce(at(left, top + 1)) || isIce(at(left + 1, top + 1)))) {
                // Turned clockwise (as the pane is seen), or the other way: what comes here.
                const bool clockwise = ((thrown(rule.seed, kTurnSalt, round, left, top) >> 16) & 1U) != 0;
                const int fromX = clockwise ? iy : 1 - iy, fromY = clockwise ? 1 - ix : ix;
                cell = at(left + fromX, top + fromY);
            }
            if (cell == kLoose) {
                bool touching = false;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = x + dx, ny = y + dy;
                        if (nx >= 0 && ny >= 0 && nx < width && ny < height && isIce(at(nx, ny))) touching = true;
                    }
                if (touching && (thrown(rule.seed, kStickSalt, round, x, y) >> 8) < rule.sticks)
                    cell = kIce + std::min(round + 1U, kLatest);
            }
            to[static_cast<size_t>(y) * width + x] = cell;
        }
}

inline int looseIn(const std::vector<uint32_t>& cells) {
    int count = 0;
    for (const uint32_t cell : cells) count += cell == kLoose ? 1 : 0;
    return count;
}
inline int iceIn(const std::vector<uint32_t>& cells) {
    int count = 0;
    for (const uint32_t cell : cells) count += isIce(cell) ? 1 : 0;
    return count;
}

// ---- How a pane starts ----

enum class Start { Seed = 0, Line = 1, Frame = 2, Scattered = 3, Nothing = 4 };
constexpr int kStarts = 5;
constexpr int kScattered = 12;  // seeds, for Start::Scattered

struct Setup {
    int width = 512;
    int height = 288;
    Start start = Start::Seed;
    double mist = 0.1;  // the share of squares that begin with a speck
    Rule rule;
    // How many times the pane has been started again: it tells one running from the next, so
    // that a pane planted on at step 0 and started again is made afresh.
    int restarts = 0;
};

inline std::vector<uint32_t> startOf(const Setup& setup) {
    const int width = setup.width, height = setup.height;
    std::vector<uint32_t> cells(static_cast<size_t>(width) * height, kEmpty);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (thrown(setup.rule.seed, 0x243f6a88U, 0U, x, y) / 4294967296.0 < setup.mist)
                cells[static_cast<size_t>(y) * width + x] = kLoose;
    const auto ice = [&](int x, int y) {
        if (x >= 0 && y >= 0 && x < width && y < height) cells[static_cast<size_t>(y) * width + x] = kIce;
    };
    switch (setup.start) {
    case Start::Seed:
        ice(width / 2, height / 2);
        break;
    case Start::Line:
        for (int x = 0; x < width; ++x) ice(x, height - 1);
        break;
    case Start::Frame:
        for (int x = 0; x < width; ++x) {
            ice(x, 0);
            ice(x, height - 1);
        }
        for (int y = 0; y < height; ++y) {
            ice(0, y);
            ice(width - 1, y);
        }
        break;
    case Start::Scattered:
        for (int i = 0; i < kScattered; ++i) {
            // (Each a little in from the edges.)
            const uint32_t a = thrown(setup.rule.seed, 0x85a308d3U, static_cast<uint32_t>(i), 1, 0);
            const uint32_t b = thrown(setup.rule.seed, 0x85a308d3U, static_cast<uint32_t>(i), 0, 1);
            ice(width / 16 + static_cast<int>(a % static_cast<uint32_t>(width - width / 8)),
                height / 16 + static_cast<int>(b % static_cast<uint32_t>(height - height / 8)));
        }
        break;
    case Start::Nothing:
        break;
    }
    return cells;
}

// The pane after so many steps. (For the tests.)
inline std::vector<uint32_t> paneAt(const Setup& setup, long long rounds) {
    std::vector<uint32_t> cells = startOf(setup), next;
    for (long long i = 0; i < rounds; ++i) {
        step(setup.width, setup.height, static_cast<uint32_t>(i), setup.rule, cells, next);
        cells.swap(next);
    }
    return cells;
}

// ---- Planting ----
//
// A touch of the hand: a round patch of squares, each of which is made ice, or has its ice
// melted away. Whole numbers decide which squares, so the card and the processor cannot differ.
constexpr int kBroadestHand = 12;
// The hand is this many squares broader each side when it melts: one square of melting is
// too little to see or to aim.
constexpr int kMeltsBroader = 2;

struct Dab {
    int x = 0, y = 0;    // the middle square, across and down from the top left
    int radius = 0;      // squares either side of it (0: that square alone)
    bool melts = false;  // takes ice away, in place of making it
};

inline bool covers(const Dab& dab, int x, int y) {
    const long long dx = x - dab.x, dy = y - dab.y, r = dab.radius;
    return dx * dx + dy * dy <= r * r + r;
}

// Whether a touch reaches any square of the pane at all.
inline bool reaches(const Dab& dab, int width, int height) {
    return dab.x >= -dab.radius && dab.y >= -dab.radius && dab.x < width + dab.radius && dab.y < height + dab.radius;
}

// A touch at a round: a square made ice tells of that round (ice already there keeps its own);
// melting takes ice away and leaves specks alone.
inline void plant(std::vector<uint32_t>& cells, int width, int height, const Dab& dab, uint32_t round) {
    if (!reaches(dab, width, height)) return;
    for (int y = std::max(dab.y - dab.radius, 0); y <= std::min(dab.y + dab.radius, height - 1); ++y)
        for (int x = std::max(dab.x - dab.radius, 0); x <= std::min(dab.x + dab.radius, width - 1); ++x) {
            if (!covers(dab, x, y)) continue;
            uint32_t& cell = cells[static_cast<size_t>(y) * width + x];
            if (dab.melts)
                cell = isIce(cell) ? kEmpty : cell;
            else if (!isIce(cell))
                cell = kIce + std::min(round, kLatest);
        }
}

// A stroke from one place to another (in squares across and down, with fractions) as touches
// on each square it passes over, and none for a hand that has not left the square it was on
// (unless the stroke begins there).
inline void dabsFor(double fromX, double fromY, double toX, double toY, int radius, bool melts, bool begins, std::vector<Dab>& out) {
    if (!(std::fabs(fromX) < 1e7 && std::fabs(fromY) < 1e7 && std::fabs(toX) < 1e7 && std::fabs(toY) < 1e7)) return;
    const int reach = std::min(std::max(radius, 0), kBroadestHand + (melts ? kMeltsBroader : 0));
    const int ax = static_cast<int>(std::floor(fromX)), ay = static_cast<int>(std::floor(fromY));
    const int bx = static_cast<int>(std::floor(toX)), by = static_cast<int>(std::floor(toY));
    const int pieces = std::min(std::max(std::abs(bx - ax), std::abs(by - ay)), 1024);
    for (int i = begins ? 0 : 1; i <= pieces; ++i) {
        const double part = pieces > 0 ? static_cast<double>(i) / pieces : 0.0;
        Dab dab;
        dab.x = static_cast<int>(std::lround(ax + (bx - ax) * part));
        dab.y = static_cast<int>(std::lround(ay + (by - ay) * part));
        dab.radius = reach;
        dab.melts = melts;
        out.push_back(dab);
    }
}

}  // namespace uc::modules::frost
