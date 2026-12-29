// Reaction and diffusion: two chemicals, U and V, in a grid of cells. Each spreads into the
// cells next door (V half as fast as U); where they meet, V turns U into more V; U is fed in
// everywhere and V drains away. (The Gray-Scott model. With the reaction's speed, the grid and
// the time step all taken as 1, as here, two numbers are left to choose: the feed and the kill.)
//
// These are the sums for the processor. step.hlsl does the same on the graphics card, in the
// same order, and the tests hold the two together: not to the last digit, since cards differ
// in how they round, but closely for as long as rounding has not had time to grow.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace uc::modules::reaction {

struct Cell {
    float u = 1.0f;  // what is used up
    float v = 0.0f;  // what uses it
};

struct Recipe {
    float feed = 0.055f;  // how fast U is put back
    float kill = 0.062f;  // how fast V is taken away (on top of the feed)
};

// How fast each spreads, and how a cell's neighbours count: those that share a side, and those
// at its corners. (A cell and its eight neighbours, weighed so that spreading is as nearly the
// same in every direction as nine cells can make it.)
constexpr float kSpreadU = 1.0f;
constexpr float kSpreadV = 0.5f;
constexpr float kSideWeight = 0.2f;
constexpr float kCornerWeight = 0.05f;

// A cell one step on, given the four neighbours that share a side with it added up, and the
// four at its corners added up.
inline Cell nextCell(const Recipe& recipe, const Cell& self, const Cell& sides, const Cell& corners) {
    const float spreadU = kSideWeight * sides.u + kCornerWeight * corners.u - self.u;
    const float spreadV = kSideWeight * sides.v + kCornerWeight * corners.v - self.v;
    const float react = self.u * self.v * self.v;
    Cell next;
    next.u = self.u + (kSpreadU * spreadU - react + recipe.feed * (1.0f - self.u));
    next.v = self.v + (kSpreadV * spreadV + react - (recipe.feed + recipe.kill) * self.v);
    next.u = std::min(std::max(next.u, 0.0f), 1.0f);
    next.v = std::min(std::max(next.v, 0.0f), 1.0f);
    return next;
}

// Every cell of a width x height world one step on. Rows run top to bottom; the edges join.
inline void step(const Recipe& recipe, int width, int height, const std::vector<Cell>& from, std::vector<Cell>& to) {
    to.resize(from.size());
    for (int y = 0; y < height; ++y) {
        const Cell* above = &from[static_cast<size_t>((y + height - 1) % height) * width];
        const Cell* row = &from[static_cast<size_t>(y) * width];
        const Cell* below = &from[static_cast<size_t>((y + 1) % height) * width];
        for (int x = 0; x < width; ++x) {
            const int left = x == 0 ? width - 1 : x - 1, right = x == width - 1 ? 0 : x + 1;
            Cell sides, corners;
            // (Added in the order the card adds them: up, left, right, down.)
            sides.u = ((above[x].u + row[left].u) + row[right].u) + below[x].u;
            sides.v = ((above[x].v + row[left].v) + row[right].v) + below[x].v;
            corners.u = ((above[left].u + above[right].u) + below[left].u) + below[right].u;
            corners.v = ((above[left].v + above[right].v) + below[left].v) + below[right].v;
            to[static_cast<size_t>(y) * width + x] = nextCell(recipe, row[x], sides, corners);
        }
    }
}

// ---- The brush ----
//
// A touch of the brush: a short straight line, `radius` cells broad either side, with an edge a
// cell wide where it fades out. Drawing puts down the mixture a pattern grows from (half U, a
// quarter V); rubbing out puts back the empty state (all U, no V).
constexpr float kDrawnU = 0.5f;
constexpr float kDrawnV = 0.25f;

struct Dab {
    float middleX = 0.0f, middleY = 0.0f;  // the line's middle, in cells across and down from the top left
    float halfX = 0.0f, halfY = 0.0f;      // from its middle to one end
    float radius = 3.0f;
    bool rubbing = false;
};

// How much of a cell the dab covers: 1 well inside, 0 outside. The world's edges join up.
inline float cover(const Dab& dab, int width, int height, int x, int y) {
    float dx = (static_cast<float>(x) + 0.5f) - dab.middleX, dy = (static_cast<float>(y) + 0.5f) - dab.middleY;
    dx -= static_cast<float>(width) * std::round(dx / static_cast<float>(width));
    dy -= static_cast<float>(height) * std::round(dy / static_cast<float>(height));
    const float length2 = dab.halfX * dab.halfX + dab.halfY * dab.halfY;
    const float along = length2 > 0.0f ? std::min(std::max((dx * dab.halfX + dy * dab.halfY) / length2, -1.0f), 1.0f) : 0.0f;
    const float awayX = dx - along * dab.halfX, awayY = dy - along * dab.halfY;
    const float away = std::sqrt(awayX * awayX + awayY * awayY);
    return std::min(std::max(dab.radius + 0.5f - away, 0.0f), 1.0f);
}

inline void paint(std::vector<Cell>& cells, int width, int height, const Dab& dab) {
    const float toU = dab.rubbing ? 1.0f : kDrawnU, toV = dab.rubbing ? 0.0f : kDrawnV;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const float share = cover(dab, width, height, x, y);
            Cell& cell = cells[static_cast<size_t>(y) * width + x];
            cell.u = cell.u + (toU - cell.u) * share;
            cell.v = cell.v + (toV - cell.v) * share;
        }
}

// A stroke from one place to another as dabs end to end, none longer than a quarter of the
// world is high (so that a dab is never so long that it meets itself round the world).
inline void dabsFor(double fromX, double fromY, double toX, double toY, double radius, bool rubbing, int width, int height,
                    std::vector<Dab>& out) {
    if (!(std::fabs(fromX) < 1e9 && std::fabs(fromY) < 1e9 && std::fabs(toX) < 1e9 && std::fabs(toY) < 1e9)) return;
    const double longest = std::max(std::min(width, height) * 0.25, 1.0);
    const double length = std::hypot(toX - fromX, toY - fromY);
    const int pieces = static_cast<int>(std::min(std::max(std::ceil(length / longest), 1.0), 256.0));
    for (int i = 0; i < pieces; ++i) {
        const double ax = fromX + (toX - fromX) * i / pieces, ay = fromY + (toY - fromY) * i / pieces;
        const double bx = fromX + (toX - fromX) * (i + 1) / pieces, by = fromY + (toY - fromY) * (i + 1) / pieces;
        // The middle, brought inside the world.
        double mx = (ax + bx) * 0.5, my = (ay + by) * 0.5;
        mx -= std::floor(mx / width) * width;
        my -= std::floor(my / height) * height;
        Dab dab;
        dab.middleX = static_cast<float>(mx);
        dab.middleY = static_cast<float>(my);
        dab.halfX = static_cast<float>((bx - ax) * 0.5);
        dab.halfY = static_cast<float>((by - ay) * 0.5);
        dab.radius = static_cast<float>(std::min(std::max(radius, 0.5), std::min(width, height) * 0.2));
        dab.rubbing = rubbing;
        out.push_back(dab);
    }
}

// ---- How a world starts ----

enum class Start { Seeds = 0, One = 1, Nothing = 2 };

struct Setup {
    int width = 640;
    int height = 360;
    uint32_t seed = 1;
    Start start = Start::Seeds;
    // How many times the world has been started again. It changes nothing about the start: it
    // tells one running of a world from the next, so that a world painted on at step 0 and
    // started again is made afresh.
    int restarts = 0;
};

// A well-mixed number from one: the dice the starts are thrown with.
inline uint32_t mixed(uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    n ^= n >> 16;
    return n;
}

constexpr int kSeeds = 24;  // how many are scattered

// The world at step 0: all U and no V, but for the seeds, which are touches of the brush.
inline std::vector<Cell> startOf(const Setup& setup) {
    std::vector<Cell> cells(static_cast<size_t>(setup.width) * setup.height);
    if (setup.start == Start::Nothing) return cells;
    uint32_t dice = mixed(setup.seed * 0x9e3779b9U + 17U);
    const auto thrown = [&]() {
        dice = mixed(dice + 0x9e3779b9U);
        return dice / 4294967296.0;
    };
    const int count = setup.start == Start::One ? 1 : kSeeds;
    for (int i = 0; i < count; ++i) {
        Dab dab;
        const double x = setup.start == Start::One ? setup.width * 0.5 : thrown() * setup.width;
        const double y = setup.start == Start::One ? setup.height * 0.5 : thrown() * setup.height;
        const double turn = thrown() * 6.283185307179586, reach = 2.0 + thrown() * 6.0;
        dab.middleX = static_cast<float>(x);
        dab.middleY = static_cast<float>(y);
        dab.halfX = static_cast<float>(std::cos(turn) * reach);
        dab.halfY = static_cast<float>(std::sin(turn) * reach);
        dab.radius = static_cast<float>(3.0 + thrown() * 3.0);
        paint(cells, setup.width, setup.height, dab);
    }
    return cells;
}

// The world at a step, worked out from its start. (For the tests.)
inline std::vector<Cell> worldAt(const Setup& setup, const Recipe& recipe, int steps) {
    std::vector<Cell> cells = startOf(setup), next;
    for (int i = 0; i < steps; ++i) {
        step(recipe, setup.width, setup.height, cells, next);
        cells.swap(next);
    }
    return cells;
}

// The share of the world where there is V enough to see.
inline double covered(const std::vector<Cell>& cells) {
    size_t count = 0;
    for (const Cell& cell : cells) count += cell.v > 0.1f ? 1 : 0;
    return cells.empty() ? 0.0 : static_cast<double>(count) / static_cast<double>(cells.size());
}

// ---- Colour ----
// Where on the palette's loop a cell's colour is: by how much V it holds. (Patterns have about
// a third of V at their fullest.)
constexpr float kFullV = 0.36f;
constexpr float kFullInk = 0.72f;
inline float inkOf(float v) {
    return kFullInk * std::min(std::max(v / kFullV, 0.0f), 1.0f);
}

}  // namespace uc::modules::reaction
