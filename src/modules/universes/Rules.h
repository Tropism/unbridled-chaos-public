// Toy universes: cellular automata. A world is a grid of cells, each holding a small number; at
// every tick of the clock (a generation) every cell looks at its neighbours and takes a new number
// by a fixed rule, all cells at once. The grid's edges join up, left to right and top to bottom, so
// that no cell is at an edge.
//
// These are the rules as plain sums, for the processor. step.hlsl does the same on the graphics
// card, and the tests hold the two to the same answer, cell for cell.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace uc::modules::universes {

// ---- What a cell's number means ----
//
// Life and its kin: a cell is alive or dead. Alive is kAlive. A dead cell's number is for how many
// more generations it glows: the rule's `glow` when the cell dies, one less every generation, to
// nothing. The glow is only for looking at: the rule sees "not alive". Brian's Brain has a third
// state, kDying, between alive and dead.
// A cyclic world: the cell's colour, from 0 up to one less than the number of colours.
// An excitable world: kResting, kExcited, or recovering: kRecovering in the first generation of
// its recovery, one more in each generation after.
constexpr int kAlive = 255;
constexpr int kDying = 254;
constexpr int kGlow = 253;  // a dead cell's number is at most this: the longest glow
constexpr int kResting = 0;
constexpr int kExcited = 1;
constexpr int kRecovering = 2;

enum class Family { Life = 0, Cyclic = 1, Excitable = 2 };

struct Rule {
    Family family = Family::Life;
    // Life and its kin. Bit n of `birth`: a dead cell with n live neighbours comes alive. Bit n of
    // `survive`: a live cell with n live neighbours stays alive. The neighbours are the eight
    // cells round it.
    uint32_t birth = 1U << 3;
    uint32_t survive = (1U << 2) | (1U << 3);
    // Brian's Brain: no live cell survives, and each takes a generation to die, during which it is
    // neither alive nor able to be born.
    bool brain = false;
    int glow = 0;  // for how many generations a dead cell glows: 0 (not at all) to kGlow
    // A cyclic world: how many colours, and how many neighbours of the next colour it takes to be
    // turned to it.
    int states = 14;
    int threshold = 1;
    // An excitable world: how many generations a cell that has been excited takes to recover,
    // during which it cannot be excited again. With 1 it is Greenberg and Hastings' rule.
    int recovery = 1;
    // Cyclic and excitable worlds: the neighbours are the eight cells round a cell, or only the
    // four that share a side with it.
    bool eight = false;
};

// A rule of Life's kind from its usual name: "B3/S23" is born with 3 neighbours, survives with 2
// or 3. Anything else in the text is passed over.
inline void lifeRule(const std::string& text, uint32_t& birth, uint32_t& survive) {
    birth = survive = 0;
    uint32_t* into = nullptr;
    for (char c : text) {
        if (c == 'B' || c == 'b')
            into = &birth;
        else if (c == 'S' || c == 's')
            into = &survive;
        else if (c >= '0' && c <= '8' && into)
            *into |= 1U << (c - '0');
    }
}

// Life and its kin, by name. The last is Brian's Brain, which has a third state.
struct NamedRule {
    const char* name;
    const char* text;  // births and survivals
    bool brain;
};
constexpr NamedRule kLifeRules[] = {
    {"Life", "B3/S23", false},         {"HighLife", "B36/S23", false},       {"Day & Night", "B3678/S34678", false},
    {"Seeds", "B2/S", false},          {"Replicator", "B1357/S1357", false}, {"Life without Death", "B3/S012345678", false},
    {"Anneal", "B4678/S35678", false}, {"Diamoeba", "B35678/S5678", false},  {"2x2", "B36/S125", false},
    {"Morley", "B368/S245", false},    {"34 Life", "B34/S34", false},        {"Brian's Brain", "B2/S", true},
};
constexpr int kLifeRuleCount = static_cast<int>(sizeof(kLifeRules) / sizeof(kLifeRules[0]));

// ---- One generation ----

// What a dead cell's glow starts at, and what it is a generation on.
inline int firstGlow(const Rule& rule) {
    return std::min(std::max(rule.glow, 0), kGlow);
}
inline int fadedGlow(int glow) {
    return std::max(glow - 1, 0);
}

// The cell's next number, given its own and its eight neighbours' (in any order; the first four
// are the ones that share a side with it).
inline int nextCell(const Rule& rule, int self, const int around[8]) {
    switch (rule.family) {
    case Family::Life: {
        int alive = 0;
        for (int i = 0; i < 8; ++i) alive += around[i] == kAlive ? 1 : 0;
        if (self == kAlive) {
            if (rule.brain) return kDying;
            return (rule.survive >> alive) & 1U ? kAlive : firstGlow(rule);
        }
        if (self == kDying) return firstGlow(rule);
        return (rule.birth >> alive) & 1U ? kAlive : fadedGlow(self);
    }
    case Family::Cyclic: {
        const int next = (self + 1) % rule.states;
        int ahead = 0;
        for (int i = 0; i < (rule.eight ? 8 : 4); ++i) ahead += around[i] == next ? 1 : 0;
        return ahead >= rule.threshold ? next : self;
    }
    default: {
        if (self == kExcited) return kRecovering;
        if (self >= kRecovering) return self - kRecovering + 1 >= rule.recovery ? kResting : self + 1;
        for (int i = 0; i < (rule.eight ? 8 : 4); ++i)
            if (around[i] == kExcited) return kExcited;
        return kResting;
    }
    }
}

// Every cell of a width x height world a generation on. Rows run top to bottom; the edges join.
inline void step(const Rule& rule, int width, int height, const std::vector<uint8_t>& from, std::vector<uint8_t>& to) {
    to.resize(from.size());
    for (int y = 0; y < height; ++y) {
        const uint8_t* above = &from[static_cast<size_t>((y + height - 1) % height) * width];
        const uint8_t* row = &from[static_cast<size_t>(y) * width];
        const uint8_t* below = &from[static_cast<size_t>((y + 1) % height) * width];
        uint8_t* out = &to[static_cast<size_t>(y) * width];
        for (int x = 0; x < width; ++x) {
            const int left = x == 0 ? width - 1 : x - 1, right = x == width - 1 ? 0 : x + 1;
            const int around[8] = {above[x], row[left], row[right], below[x], above[left], above[right], below[left], below[right]};
            out[x] = static_cast<uint8_t>(nextCell(rule, row[x], around));
        }
    }
}

// ---- How a world starts ----

enum class Start { Soup = 0, Patch = 1, Pentomino = 2, Gun = 3, Nothing = 4 };

struct Setup {
    Rule rule;
    int width = 512;
    int height = 288;
    uint32_t seed = 1;
    Start start = Start::Soup;  // (cyclic and excitable worlds always start as soup)
    double density = 0.3;       // the share of cells filled, where the start is random
    // How many times the world has been started again. It changes nothing about the start: it
    // tells one running of a world from the next, so that a world drawn on at generation 0 and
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
// A number from 0 up to (not including) 1 for a cell of a world.
inline double chance(uint32_t seed, int x, int y, uint32_t salt) {
    const uint32_t n =
        mixed(mixed(seed * 0x9e3779b9U + salt) ^ (static_cast<uint32_t>(x) * 0x85ebca6bU) ^ (static_cast<uint32_t>(y) * 0xc2b2ae35U));
    return n / 4294967296.0;
}

// Sets down a pattern written the usual way for Life (run-length encoded: "3o" is three live
// cells, "2b" two dead, "$" the end of a row, "!" the end), its top left corner at (left, top).
inline void stamp(std::vector<uint8_t>& cells, int width, int height, int left, int top, const char* pattern) {
    int x = 0, y = 0, run = 0;
    for (const char* c = pattern; *c && *c != '!'; ++c) {
        if (*c >= '0' && *c <= '9') {
            run = run * 10 + (*c - '0');
            continue;
        }
        const int count = std::max(run, 1);
        run = 0;
        if (*c == '$') {
            y += count;
            x = 0;
        } else if (*c == 'b' || *c == 'o') {
            if (*c == 'o')
                for (int i = 0; i < count; ++i) {
                    const int px = ((left + x + i) % width + width) % width, py = ((top + y) % height + height) % height;
                    cells[static_cast<size_t>(py) * width + px] = kAlive;
                }
            x += count;
        }
    }
}

// The R-pentomino: five cells that take a very long time to settle down.
constexpr const char* kPentomino = "b2o$2o$bo!";
// Bill Gosper's glider gun: it sends out a glider every thirty generations.
constexpr const char* kGun = "24bo$22bobo$12b2o6b2o12b2o$11bo3bo4b2o12b2o$2o8bo5bo3b2o$2o8bo3bob2o4bobo$10bo5bo7bo$11bo3bo$12b2o!";
constexpr int kPatchSide = 24;  // a patch in the middle is this many cells square

// The world at generation 0.
inline std::vector<uint8_t> startOf(const Setup& setup) {
    const int width = setup.width, height = setup.height;
    std::vector<uint8_t> cells(static_cast<size_t>(width) * height, 0);
    const Rule& rule = setup.rule;
    if (rule.family == Family::Cyclic) {
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                cells[static_cast<size_t>(y) * width + x] =
                    static_cast<uint8_t>(std::min(static_cast<int>(chance(setup.seed, x, y, 1) * rule.states), rule.states - 1));
        return cells;
    }
    if (rule.family == Family::Excitable) {
        // Each filled cell is excited or somewhere in its recovery, as likely one as another:
        // enough disorder for waves to begin.
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                if (chance(setup.seed, x, y, 2) >= setup.density) continue;
                const int stage = std::min(static_cast<int>(chance(setup.seed, x, y, 4) * (rule.recovery + 1)), rule.recovery);
                cells[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(kExcited + stage);
            }
        return cells;
    }
    switch (setup.start) {
    case Start::Soup:
    case Start::Patch: {
        const bool patch = setup.start == Start::Patch;
        const int side = std::min(kPatchSide, std::min(width, height));
        const int left = patch ? (width - side) / 2 : 0, top = patch ? (height - side) / 2 : 0;
        const int right = patch ? left + side : width, bottom = patch ? top + side : height;
        for (int y = top; y < bottom; ++y)
            for (int x = left; x < right; ++x)
                if (chance(setup.seed, x, y, 3) < setup.density) cells[static_cast<size_t>(y) * width + x] = kAlive;
        break;
    }
    case Start::Pentomino:
        stamp(cells, width, height, width / 2 - 1, height / 2 - 1, kPentomino);
        break;
    case Start::Gun:
        // Up in a corner, so that its gliders have the whole world to cross.
        stamp(cells, width, height, width / 8, height / 8, kGun);
        break;
    case Start::Nothing:  // (an empty world, to be drawn on)
        break;
    }
    return cells;
}

// ---- Drawing on a world by hand ----
//
// A touch of the brush: every cell within the brush's reach of a short straight line takes one
// number. The line runs from one cell to another, and the brush reaches `radius` cells and a half
// from it, so that what is measured (from the middle of a cell to the line between the middles
// of two others) is never exactly at the brush's edge, and whole numbers decide every cell: the
// card and the processor cannot disagree about one. The world's edges join up for the brush too.
constexpr int kLongestDab = 32;     // cells from one end of a dab to the other, across or down
constexpr int kBroadestBrush = 20;  // the largest `radius`

struct Dab {
    int fromX = 0, fromY = 0;    // the cell the line starts in (across, and down from the top)
    int alongX = 0, alongY = 0;  // from there to the cell it ends in: no more than kLongestDab
    int radius = 0;              // 0: the cells on the line alone
    int value = 0;               // what the cells under it become
};

// Whether the dab covers a cell of a width x height world.
inline bool covers(const Dab& dab, int width, int height, int x, int y) {
    // From the line's start to the cell, the short way round the world.
    const int dx = ((x - dab.fromX) % width + width + width / 2) % width - width / 2;
    const int dy = ((y - dab.fromY) % height + height + height / 2) % height - height / 2;
    const int reach = dab.radius * dab.radius + dab.radius;  // (radius + 1/2) squared, less the quarter
    const int along = dx * dab.alongX + dy * dab.alongY, length2 = dab.alongX * dab.alongX + dab.alongY * dab.alongY;
    if (length2 == 0 || along <= 0) return dx * dx + dy * dy <= reach;
    if (along >= length2) {
        const int ex = dx - dab.alongX, ey = dy - dab.alongY;
        return ex * ex + ey * ey <= reach;
    }
    const int across = dx * dab.alongY - dy * dab.alongX, breadth = 2 * dab.radius + 1;
    // (A cell far to the side is not under the brush, and its `across` squared would not fit a
    // whole number in the biggest world: no cell the brush covers is past this.)
    if (across > breadth * kLongestDab || across < -breadth * kLongestDab) return false;
    return 4 * across * across <= breadth * breadth * length2;
}

inline void paint(std::vector<uint8_t>& cells, int width, int height, const Dab& dab) {
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (covers(dab, width, height, x, y)) cells[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(dab.value);
}

// A stroke from one place to another (in cells across and down from the world's top left
// corner, with fractions, and not necessarily inside the world) as dabs laid end to end.
inline void dabsFor(double fromX, double fromY, double toX, double toY, int radius, int value, int width, int height,
                    std::vector<Dab>& out) {
    if (!(std::fabs(fromX) < 1e9 && std::fabs(fromY) < 1e9 && std::fabs(toX) < 1e9 && std::fabs(toY) < 1e9)) return;
    const long long ax = static_cast<long long>(std::floor(fromX)), ay = static_cast<long long>(std::floor(fromY));
    const long long bx = static_cast<long long>(std::floor(toX)), by = static_cast<long long>(std::floor(toY));
    const long long longest = std::max(std::llabs(bx - ax), std::llabs(by - ay));
    // (A stroke right across a big world at one go is cut down to what a hand could have drawn.)
    const long long pieces = std::min<long long>(std::max<long long>((longest + kLongestDab - 1) / kLongestDab, 1), 512);
    long long x = ax, y = ay;
    for (long long i = 1; i <= pieces; ++i) {
        const long long nx = ax + (bx - ax) * i / pieces, ny = ay + (by - ay) * i / pieces;
        Dab dab;
        dab.fromX = static_cast<int>((x % width + width) % width);
        dab.fromY = static_cast<int>((y % height + height) % height);
        dab.alongX = static_cast<int>(std::min<long long>(std::max<long long>(nx - x, -kLongestDab), kLongestDab));
        dab.alongY = static_cast<int>(std::min<long long>(std::max<long long>(ny - y, -kLongestDab), kLongestDab));
        dab.radius = std::min(std::max(radius, 0), kBroadestBrush);
        dab.value = value;
        out.push_back(dab);
        x = nx;
        y = ny;
    }
}

// The world at a generation, worked out from its start. (For the tests, and for checking the
// card: the card keeps its own world and steps that.)
inline std::vector<uint8_t> worldAt(const Setup& setup, int generation) {
    std::vector<uint8_t> cells = startOf(setup), next;
    for (int i = 0; i < generation; ++i) {
        step(setup.rule, setup.width, setup.height, cells, next);
        cells.swap(next);
    }
    return cells;
}

// How many cells are "on": alive, in Life and its kin; excited, in an excitable world. (A cyclic
// world has no such thing: 0.)
inline int population(const Rule& rule, const std::vector<uint8_t>& cells) {
    if (rule.family == Family::Cyclic) return 0;
    const int on = rule.family == Family::Life ? kAlive : kExcited;
    int count = 0;
    for (uint8_t cell : cells) count += cell == on ? 1 : 0;
    return count;
}

// ---- Colour ----

// Where on the palette's loop a cell's colour is. The palettes start dark and brighten towards
// the middle of the loop, so: an empty cell is the loop's start; a live (or excited) cell is well
// round it, where the palettes are bright; a dying cell is between; and a dead cell's glow, or a
// recovering cell, slides back down to the start as it fades or recovers. A cyclic world's colours are spread
// evenly round the whole loop, which is a circle as they are.
constexpr double kOnInk = 0.6;
constexpr double kBetweenInk = 0.35;
constexpr double kGlowInk = 0.3;  // where a glow starts
inline double inkOf(const Rule& rule, int cell) {
    switch (rule.family) {
    case Family::Life:
        if (cell == kAlive) return kOnInk;
        if (cell == kDying) return kBetweenInk;
        // (A glow left by a longer setting than the rule's now is shown as a whole one.)
        return rule.glow > 0 ? kGlowInk * std::min(cell, rule.glow) / static_cast<double>(rule.glow) : 0.0;
    case Family::Cyclic:
        return static_cast<double>(cell % rule.states) / rule.states;
    default:
        if (cell == kExcited) return kOnInk;
        if (cell < kRecovering) return 0.0;
        return kBetweenInk * std::max(1.0 - static_cast<double>(cell - kRecovering) / rule.recovery, 0.0);
    }
}

}  // namespace uc::modules::universes
