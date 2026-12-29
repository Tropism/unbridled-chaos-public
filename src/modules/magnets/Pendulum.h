#pragma once
// The sums of the magnets and the pendulum, on the processor: what field.hlsl does on the graphics
// card, and what the tests check it against.
//
// A pendulum's bob swings just above a table with magnets on it. Seen from above it is a point moving
// in the plane, pulled three ways:
//
//   - back towards the middle, where it would hang straight down, in proportion to how far out it is
//     (gravity, for a pendulum that is long beside the size of its swings);
//   - towards each magnet (or away from one that pushes), falling off as the square of the distance,
//     measured in space: the bob is `height` above the magnets, so the pull never becomes infinite;
//   - against its own motion, in proportion to its speed (friction).
//
// Friction means it always comes to rest somewhere, and nearly always over a magnet. Which one is the
// question the picture answers for every place the bob could be let go from.
//
// Lengths are measured in units of the ring the magnets stand on, whose radius is 1.
#include <algorithm>
#include <cmath>
#include <vector>

namespace uc::modules::magnets {

const int kMostMagnets = 8;  // six in a ring and one in the middle, with room to spare
const int kMostRests = 12;   // places a bob can come to rest (each magnet's, and what the hill has between them)
// A field value says two things: where the bob ended (the group) and how long it took. It is
// group * kGroup + time, with the time always below kGroup.
const float kGroup = 1024.0f;

struct Magnet {
    double x = 0.0, y = 0.0;
    double pull = 0.0;  // below 0: it pushes
};

struct Table {
    Magnet magnets[kMostMagnets];
    int count = 0;
    double height = 0.3;    // of the bob above the magnets
    double spring = 0.5;    // the pull back to the middle, for each unit of distance from it
    double friction = 0.2;  // the drag, for each unit of speed
    // No magnet is further from the middle than this. 1 for magnets in a ring; more where they have
    // been put by hand (`spreadOf`).
    double spread = 1.0;
};

// Magnets put by hand may be this far from the middle, each way.
const double kTableReach = 2.0;

// How far out a table's magnets go, in quarter steps and never less than the ring's 1 (so that a
// ring's magnets written out one by one make the very table the ring does).
inline double spreadOf(const Table& table) {
    double furthest = 0.0;
    for (int i = 0; i < table.count; ++i) furthest = std::max(furthest, std::hypot(table.magnets[i].x, table.magnets[i].y));
    return std::max(1.0, std::ceil((furthest - 1e-6) * 4.0) / 4.0);
}

// The table as the settings give it: `ring` magnets evenly round a circle of radius 1, the first at
// the top, and perhaps one in the middle (`middle` is its pull: 0 for none, below 0 if it pushes).
inline Table tableFor(int ring, double pull, double middle, double height, double spring, double friction) {
    const double kTurn = 6.283185307179586;
    Table table;
    ring = std::min(std::max(ring, 1), kMostMagnets - 1);
    for (int i = 0; i < ring; ++i) {
        const double angle = kTurn * (0.25 + static_cast<double>(i) / ring);
        table.magnets[table.count++] = {std::cos(angle), std::sin(angle), pull};
    }
    if (middle != 0.0) table.magnets[table.count++] = {0.0, 0.0, middle};
    table.height = height;
    table.spring = spring;
    table.friction = friction;
    return table;
}

// The pull on a bob at (x, y), leaving friction out, and how high up the "hill" it is there (its
// potential energy): the pull is straight downhill, and as strong as the hill is steep.
inline void pullAt(const Table& table, double x, double y, double& ax, double& ay, double& hill) {
    ax = -table.spring * x;
    ay = -table.spring * y;
    hill = 0.5 * table.spring * (x * x + y * y);
    const double h2 = table.height * table.height;
    for (int i = 0; i < table.count; ++i) {
        const Magnet& m = table.magnets[i];
        const double dx = m.x - x, dy = m.y - y;
        const double inverse = 1.0 / std::sqrt(dx * dx + dy * dy + h2);  // one over the distance
        const double cubed = m.pull * inverse * inverse * inverse;
        ax += dx * cubed;
        ay += dy * cubed;
        hill -= m.pull * inverse;
    }
}

struct Bob {
    double x = 0.0, y = 0.0;
    double vx = 0.0, vy = 0.0;
    double ax = 0.0, ay = 0.0;  // the pull where it is (kept from one step to the next)
    double hill = 0.0;          // and how high up the hill
};

inline Bob bobAt(const Table& table, double x, double y) {
    Bob bob;
    bob.x = x;
    bob.y = y;
    pullAt(table, x, y, bob.ax, bob.ay, bob.hill);
    return bob;
}

// The bob's energy: of its motion, and of its height on the hill. Friction only ever takes it away.
inline double energyOf(const Bob& bob) {
    return 0.5 * (bob.vx * bob.vx + bob.vy * bob.vy) + bob.hill;
}

// Moves the bob on by a short time `dt`. (Half the push, the whole move, the other half of the push
// from the new place: twice as accurate as pushing all at once, for the same work.)
inline void stepBob(const Table& table, Bob& bob, double dt) {
    const double halfStep = 0.5 * dt, f = table.friction;
    const double hx = bob.vx + halfStep * (bob.ax - f * bob.vx), hy = bob.vy + halfStep * (bob.ay - f * bob.vy);
    bob.x += dt * hx;
    bob.y += dt * hy;
    pullAt(table, bob.x, bob.y, bob.ax, bob.ay, bob.hill);
    const double eased = 1.0 / (1.0 + halfStep * f);
    bob.vx = (hx + halfStep * bob.ax) * eased;
    bob.vy = (hy + halfStep * bob.ay) * eased;
}

// ---- The lie of the land ----
// A place where the hill is level: a hollow (a bob can rest there), a pass between two hollows, or a top.
struct Level {
    enum Kind { Hollow, Pass, Top };
    double x = 0.0, y = 0.0;
    double hill = 0.0;
    Kind kind = Hollow;
};

// The slope of the hill at (x, y) and how the slope itself changes there (for finding level places).
inline void slopeAt(const Table& table, double x, double y, double& gx, double& gy, double& hxx, double& hxy, double& hyy) {
    gx = table.spring * x;
    gy = table.spring * y;
    hxx = hyy = table.spring;
    hxy = 0.0;
    const double h2 = table.height * table.height;
    for (int i = 0; i < table.count; ++i) {
        const Magnet& m = table.magnets[i];
        const double ex = x - m.x, ey = y - m.y;
        const double s = 1.0 / std::sqrt(ex * ex + ey * ey + h2), s3 = m.pull * s * s * s, s5 = 3.0 * s3 * s * s;
        gx += ex * s3;
        gy += ey * s3;
        hxx += s3 - ex * ex * s5;
        hyy += s3 - ey * ey * s5;
        hxy -= ex * ey * s5;
    }
}

// Newton's method for a level place, from (x, y). True if it found one (and moves x, y to it).
inline bool levelFrom(const Table& table, double reach, double& x, double& y) {
    for (int n = 0; n < 60; ++n) {
        double gx, gy, hxx, hxy, hyy;
        slopeAt(table, x, y, gx, gy, hxx, hxy, hyy);
        if (gx * gx + gy * gy < 1e-22) return true;
        const double det = hxx * hyy - hxy * hxy;
        if (!(std::fabs(det) > 1e-12)) return false;
        double dx = -(hyy * gx - hxy * gy) / det, dy = -(hxx * gy - hxy * gx) / det;
        const double stride = std::sqrt(dx * dx + dy * dy);
        if (stride > 0.1) {  // no leaps: a long stride lands somewhere unrelated
            dx *= 0.1 / stride;
            dy *= 0.1 / stride;
        }
        x += dx;
        y += dy;
        if (!(std::fabs(x) < 2.0 * reach && std::fabs(y) < 2.0 * reach)) return false;
    }
    return false;
}

// Every level place of the hill, found by starting Newton's method from many places: a grid over the
// whole table, a finer one over the ring, and round each magnet. (Far out the pull back to the middle
// outweighs every magnet, so there are none there.) The picture is not worked out from these: where
// a hollow is about to appear or vanish the method can miss one. They are a second opinion, for the
// tests to hold `planFor` against at settings where both can be trusted.
inline double farthestLevel(const Table& table) {
    double pulls = 0.0;
    for (int i = 0; i < table.count; ++i) pulls += std::fabs(table.magnets[i].pull);
    return std::max(2.0, table.spread + 1.2 * std::cbrt(pulls / std::max(table.spring, 1e-6)));
}

inline Level::Kind kindAt(const Table& table, double x, double y) {
    double gx, gy, hxx, hxy, hyy;
    slopeAt(table, x, y, gx, gy, hxx, hxy, hyy);
    return hxx * hyy - hxy * hxy < 0.0 ? Level::Pass : (hxx + hyy > 0.0 ? Level::Hollow : Level::Top);
}

inline std::vector<Level> levelPlaces(const Table& table) {
    const double reach = farthestLevel(table);
    std::vector<Level> found;
    const auto tryFrom = [&](double x, double y) {
        if (!levelFrom(table, reach, x, y)) return;
        for (const Level& level : found)
            if (std::hypot(level.x - x, level.y - y) < 1e-5) return;
        double ax, ay;
        Level level;
        level.x = x;
        level.y = y;
        pullAt(table, x, y, ax, ay, level.hill);
        level.kind = kindAt(table, x, y);
        found.push_back(level);
    };
    // (Each grid is off its own lines of symmetry by a hair, so that no start sits where the method stalls.)
    const auto grid = [&](double half, int side) {
        for (int j = 0; j < side; ++j)
            for (int i = 0; i < side; ++i)
                tryFrom(half * (2.0 * (i + 0.5) / side - 1.0) + 1.3e-3, half * (2.0 * (j + 0.5) / side - 1.0) + 0.7e-3);
    };
    grid(reach, 28);
    grid(1.7 * table.spread, 34);
    for (int i = 0; i < table.count; ++i) {
        const double step = 0.4 * table.height;
        for (int j = -2; j <= 2; ++j)
            for (int k = -2; k <= 2; ++k) tryFrom(table.magnets[i].x + k * step + 1e-4, table.magnets[i].y + j * step - 1e-4);
    }
    return found;
}

// A hill that rises without end far out has one more hollow and top, taken together, than it has
// passes. (So a search that comes back with any other count has missed a level place.)
inline bool countsAddUp(const std::vector<Level>& levels) {
    int hollows = 0, passes = 0, tops = 0;
    for (const Level& level : levels) (level.kind == Level::Hollow ? hollows : level.kind == Level::Pass ? passes : tops) += 1;
    return hollows + tops - passes == 1;
}

// ---- How the picture is worked out ----
// A place a bob can come to rest: the bottom of a hollow.
struct Rest {
    double x = 0.0, y = 0.0;
    double hill = 0.0;
    int magnet = -1;  // the magnet it is over, or -1 if none (the middle of the table, say)
    // A bob with less energy than `rim`, and within `reach` of here, cannot get out of this hollow:
    // the rim is a little below the lowest pass out of it, and everything within reach that is
    // below the rim is this hollow's.
    double rim = 0.0;
    double reach = 0.0;
    double reach2 = 0.0;    // the reach, squared
    double perDepth = 0.0;  // one over how far the rim is above the bottom
};

struct Plan {
    Rest rests[kMostRests];  // in the order of their colours
    int restCount = 0;
    double highestRim = 0.0;  // a bob with more energy than this is caught by nothing yet
    double dt = 0.02;         // the time step
    int steps = 1;            // the most steps to follow a bob for
    double timeScale = 1.0;   // a field value's time is the bob's own time multiplied by this
};

const double kOverAMagnet = 0.7;  // a resting place this near a magnet is that magnet's
const int kMostSteps = 100000;
const int kLieSide = 256;          // the hill is read off a grid of this many places each way
const double kShallowest = 2e-4;   // a dip shallower than this share of a magnet's own is not a hollow
const double kNoReachLimit = 1e6;  // the reach of a hollow that has the table to itself
const double kFarStart = 2.5;      // a start out at the edge of the opening view
const double kUsualToLose = 1.4;   // how much such a start has to lose with the opening settings, as a logarithm

// A dip in the hill as the grid has it.
struct Dip {
    int cell = 0;          // the grid's lowest place in it
    double floor = 0.0;    // the hill there
    double depth = 1e300;  // how far it fills before it spills into a deeper one (the deepest of all never does)
    int spillCell = 0;     // where it spills
    bool filled = false;   // too shallow to count: part of the hollow it spills into
    bool rimmed = false;   // its hollow meets another at some level
    double rim = 0.0;      // that level
    int rimCell = 0;       // and where
};

// The dips of a hill given on a square grid, found the way rising water would find them: the grid's
// places are taken from the lowest up, each joining the water already next to it. A place with none
// next to it is the bottom of a new dip; a place with two waters next to it is where they meet.
// A dip that meets a deeper one before it is `least` deep is filled in; or, given `fill`, the dips
// it says (they come in the same order every time for the same hill).
inline void dipsOf(const std::vector<double>& hill, const std::vector<int>& order, int side, double least, std::vector<Dip>& dips,
                   const std::vector<char>* fill = nullptr) {
    const size_t count = hill.size();
    std::vector<int> parent(count, -1);  // which water a place belongs to (as a chain to follow), -1 if dry
    std::vector<int> only(count, -1);    // for a water: the one dip it holds, or -1 if it holds several
    std::vector<int> eldest(count, -1);  // for a water: its deepest dip
    dips.clear();
    const auto waterOf = [&](int c) {
        while (parent[static_cast<size_t>(c)] != c) {
            const int up = parent[static_cast<size_t>(c)];
            parent[static_cast<size_t>(c)] = parent[static_cast<size_t>(up)];
            c = parent[static_cast<size_t>(c)];
        }
        return c;
    };
    for (int c : order) {
        const size_t at = static_cast<size_t>(c);
        const int cx = c % side, cy = c / side;
        int waters[8], found = 0;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = cx + dx, ny = cy + dy;
                if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= side || ny >= side) continue;
                const int next = ny * side + nx;
                if (parent[static_cast<size_t>(next)] < 0) continue;
                const int water = waterOf(next);
                bool seen = false;
                for (int i = 0; i < found; ++i) seen = seen || waters[i] == water;
                if (!seen) waters[found++] = water;
            }
        if (found == 0) {
            parent[at] = c;
            only[at] = eldest[at] = static_cast<int>(dips.size());
            Dip dip;
            dip.cell = c;
            dip.floor = hill[at];
            dips.push_back(dip);
            continue;
        }
        // The deepest water takes in the others.
        int base = waters[0];
        const auto floorOf = [&](int water) { return dips[static_cast<size_t>(eldest[static_cast<size_t>(water)])].floor; };
        for (int i = 1; i < found; ++i)
            if (floorOf(waters[i]) < floorOf(base)) base = waters[i];
        parent[at] = base;
        for (int i = 0; i < found; ++i) {
            const int water = waters[i];
            if (water == base) continue;
            Dip& young = dips[static_cast<size_t>(eldest[static_cast<size_t>(water)])];
            young.depth = hill[at] - young.floor;
            young.spillCell = c;
            const bool shallow = fill ? (*fill)[static_cast<size_t>(eldest[static_cast<size_t>(water)])] != 0 : young.depth < least;
            if (only[static_cast<size_t>(water)] >= 0 && shallow) {
                young.filled = true;
            } else {
                for (int which : {only[static_cast<size_t>(water)], only[static_cast<size_t>(base)]}) {
                    if (which < 0) continue;
                    Dip& dip = dips[static_cast<size_t>(which)];
                    dip.rimmed = true;
                    dip.rim = hill[at];
                    dip.rimCell = c;
                }
                only[static_cast<size_t>(base)] = -1;
            }
            parent[static_cast<size_t>(water)] = base;
        }
    }
}

// Reads the lie of the land: where a bob can come to rest, and for each such hollow a rim and a
// reach that settle when a bob has been caught by it.
inline Plan planFor(const Table& table) {
    Plan plan;
    // The hill, on a grid over everywhere it can have a level place. (The grid sits askew of the
    // table's mirror lines, so that no two of its places are level with each other by symmetry.)
    const int side = kLieSide;
    const size_t count = static_cast<size_t>(side) * side;
    const double half = farthestLevel(table), cell = 2.0 * half / side;
    const auto placeOf = [&](int c, double& x, double& y) {
        x = -half + (c % side + 0.5) * cell + 0.31 * cell;
        y = -half + (c / side + 0.5) * cell + 0.17 * cell;
    };
    std::vector<double> hill(count);
    for (size_t c = 0; c < count; ++c) {
        double x, y, ax, ay;
        placeOf(static_cast<int>(c), x, y);
        pullAt(table, x, y, ax, ay, hill[c]);
    }
    std::vector<int> order(count);
    for (size_t c = 0; c < count; ++c) order[c] = static_cast<int>(c);
    std::sort(order.begin(), order.end(), [&](int p, int q) {
        const double a = hill[static_cast<size_t>(p)], b = hill[static_cast<size_t>(q)];
        return a != b ? a < b : p < q;
    });

    // A level place of the kind asked for, found by Newton's method from one of the grid's places:
    // true if there is one beside it.
    const auto exactly = [&](int from, Level::Kind kind, double& x, double& y, double& height) {
        double cellX, cellY, ax, ay;
        placeOf(from, cellX, cellY);
        x = cellX;
        y = cellY;
        const bool found = levelFrom(table, half, x, y) && kindAt(table, x, y) == kind && std::hypot(x - cellX, y - cellY) < 2.5 * cell;
        if (!found) {
            x = cellX;
            y = cellY;
        }
        pullAt(table, x, y, ax, ay, height);
        return found;
    };

    // Its dips. Those too shallow to matter are filled in (a magnet's own dip is `deepest` deep, or
    // so), and if there are still more than there are colours for, the shallowest of those too.
    // How deep each is is measured exactly where it can be, from its bottom to the pass it spills
    // over, so that hollows the table's symmetry makes alike are kept or filled in alike.
    double deepest = 0.0;
    for (int i = 0; i < table.count; ++i) deepest = std::max(deepest, std::fabs(table.magnets[i].pull) / table.height);
    const double least = kShallowest * (deepest + table.spring);
    std::vector<Dip> dips;
    dipsOf(hill, order, side, 0.3 * least, dips);
    std::vector<char> fill(dips.size(), 0);
    std::vector<double> depth(dips.size(), 1e300);
    std::vector<double> kept;
    for (size_t i = 0; i < dips.size(); ++i) {
        const Dip& dip = dips[i];
        if (dip.depth < 1e299) {
            double x, y, bottom, pass;
            depth[i] = dip.depth;
            if (!dip.filled && exactly(dip.cell, Level::Hollow, x, y, bottom) && exactly(dip.spillCell, Level::Pass, x, y, pass))
                depth[i] = pass - bottom;
        }
        fill[i] = dip.filled || depth[i] < least;
        if (!fill[i]) kept.push_back(depth[i]);
    }
    if (kept.size() > static_cast<size_t>(kMostRests)) {
        std::sort(kept.begin(), kept.end(), [](double p, double q) { return p > q; });
        const double tooShallow = kept[static_cast<size_t>(kMostRests)] * (1.0 + 1e-9);
        for (size_t i = 0; i < dips.size(); ++i) fill[i] = fill[i] || depth[i] <= tooShallow;
    }
    dipsOf(hill, order, side, 0.0, dips, &fill);

    std::vector<Rest> rests;
    std::vector<int> flooded(count, -1);
    std::vector<int> pending;
    int live = 0;
    for (const Dip& dip : dips) live += dip.filled ? 0 : 1;
    for (const Dip& dip : dips) {
        if (dip.filled || rests.size() >= static_cast<size_t>(kMostRests)) continue;
        const int which = static_cast<int>(rests.size());
        Rest rest;
        // The bottom, as exactly as Newton's method gives it from the grid's lowest place (which it
        // may not: a bottom that is flat, or a ring, has no one place).
        exactly(dip.cell, Level::Hollow, rest.x, rest.y, rest.hill);
        double nearest = kOverAMagnet;
        for (int i = 0; i < table.count; ++i) {
            const double away = std::hypot(rest.x - table.magnets[i].x, rest.y - table.magnets[i].y);
            if (table.magnets[i].pull > 0.0 && away < nearest) {
                nearest = away;
                rest.magnet = i;
            }
        }
        if (live < 2 || !dip.rimmed) {
            // The only hollow there is: nothing to be caught by, so the time shown is the time to
            // come nearly to rest.
            rest.rim = rest.hill + std::max(0.05 * std::max(table.spring, 0.1), 2.0 * least);
            rest.reach = kNoReachLimit;
        } else {
            // The rim: a little below the pass where this hollow meets another, which is found
            // exactly where Newton's method finds one beside the grid's.
            double x, y, passHill;
            const bool exact = exactly(dip.rimCell, Level::Pass, x, y, passHill);
            double level = exact ? std::min(dip.rim, passHill) : dip.rim;
            level = std::max(level, rest.hill + 0.5 * least);
            rest.rim = level - (exact ? 0.02 : 0.05) * (level - rest.hill);
            // The reach: short of the nearest place below the rim that is not this hollow's. This
            // hollow's are those the water reaches from its bottom without rising to the rim.
            pending.clear();
            if (hill[static_cast<size_t>(dip.cell)] < rest.rim) {
                flooded[static_cast<size_t>(dip.cell)] = which;
                pending.push_back(dip.cell);
            }
            while (!pending.empty()) {
                const int c = pending.back();
                pending.pop_back();
                const int cx = c % side, cy = c / side;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = cx + dx, ny = cy + dy;
                        if (nx < 0 || ny < 0 || nx >= side || ny >= side) continue;
                        const size_t next = static_cast<size_t>(ny) * side + nx;
                        if (flooded[next] == which || !(hill[next] < rest.rim)) continue;
                        flooded[next] = which;
                        pending.push_back(static_cast<int>(next));
                    }
            }
            double least2 = 1e300;
            for (size_t c = 0; c < count; ++c) {
                if (flooded[c] == which || !(hill[c] < rest.rim)) continue;
                double x2, y2;
                placeOf(static_cast<int>(c), x2, y2);
                least2 = std::min(least2, (x2 - rest.x) * (x2 - rest.x) + (y2 - rest.y) * (y2 - rest.y));
            }
            rest.reach = least2 < 1e299 ? std::max(0.8 * (std::sqrt(least2) - 1.5 * cell), 0.25 * cell) : kNoReachLimit;
        }
        rests.push_back(rest);
    }
    if (rests.empty()) {  // (cannot happen: the grid has a lowest place)
        Rest rest;
        double ax, ay;
        pullAt(table, 0.0, 0.0, ax, ay, rest.hill);
        rest.rim = rest.hill + 0.05;
        rest.reach = kNoReachLimit;
        rests.push_back(rest);
    }
    // In the order of the magnets, any resting place that is over none of them last.
    std::sort(rests.begin(), rests.end(), [&](const Rest& p, const Rest& q) {
        const int a = p.magnet < 0 ? table.count : p.magnet, b = q.magnet < 0 ? table.count : q.magnet;
        if (a != b) return a < b;
        return std::atan2(p.y, p.x) < std::atan2(q.y, q.x);
    });
    plan.restCount = static_cast<int>(rests.size());
    for (int i = 0; i < plan.restCount; ++i) {
        Rest& rest = rests[static_cast<size_t>(i)];
        rest.reach2 = rest.reach * rest.reach;
        rest.perDepth = 1.0 / (rest.rim - rest.hill);
        plan.rests[i] = rest;
        plan.highestRim = i == 0 ? rest.rim : std::max(plan.highestRim, rest.rim);
    }

    // The step: a small part of the quickest swing there can be, which is right over a magnet.
    double quickest = table.spring;
    for (int i = 0; i < table.count; ++i)
        quickest = std::max(quickest, table.spring + std::fabs(table.magnets[i].pull) / (table.height * table.height * table.height));
    plan.dt = std::min(std::max(0.1 / std::sqrt(quickest), 0.002), 0.03);
    // Long enough for friction to have taken nearly all the energy there was, whatever the start.
    const double longest = 30.0 / std::max(table.friction, 1e-3) + 20.0;
    plan.steps = static_cast<int>(std::min(std::ceil(longest / plan.dt), static_cast<double>(kMostSteps)));
    // The time shown is counted in the time friction takes to wear the bob's energy down by a set
    // share. Where the hollows are shallow every bob has far more to lose before one can hold it,
    // and the whole picture would be dark: so the count is slowed by as much as the hollows are
    // shallower than usual (as a logarithm: by how many such shares).
    double lowest = plan.rests[0].hill, shallowest = plan.rests[0].rim - plan.rests[0].hill, ax, ay, outer;
    for (int i = 1; i < plan.restCount; ++i) {
        lowest = std::min(lowest, plan.rests[i].hill);
        shallowest = std::min(shallowest, plan.rests[i].rim - plan.rests[i].hill);
    }
    pullAt(table, kFarStart, 0.0, ax, ay, outer);
    const double toLose = std::log(std::max(outer - lowest, shallowest) / shallowest);
    plan.timeScale = 4.0 * table.friction / std::max(1.0, toLose / kUsualToLose);
    return plan;
}

// How near a bob is to being caught by hollow `i`: below 0, it is caught. (Two things must hold, so
// this is the one that is further from holding: its energy against the rim, or its distance against
// the reach, each as a share.)
inline double looseness(const Plan& plan, int i, double x, double y, double energy) {
    const Rest& rest = plan.rests[i];
    const double dx = x - rest.x, dy = y - rest.y;
    return std::max((energy - rest.rim) * rest.perDepth, (dx * dx + dy * dy - rest.reach2) / rest.reach2);
}

// The hollow that has caught a bob at (x, y) with this energy, or -1 if none has.
inline int caughtBy(const Plan& plan, double x, double y, double energy) {
    if (!(energy < plan.highestRim)) return -1;
    for (int i = 0; i < plan.restCount; ++i)
        if (looseness(plan, i, x, y, energy) < 0.0) return i;
    return -1;
}

// The resting place nearest (x, y).
inline int restNear(const Plan& plan, double x, double y) {
    int best = 0;
    double least = 0.0;
    for (int i = 0; i < plan.restCount; ++i) {
        const double dx = x - plan.rests[i].x, dy = y - plan.rests[i].y, d2 = dx * dx + dy * dy;
        if (i == 0 || d2 < least) {
            least = d2;
            best = i;
        }
    }
    return best;
}

// What became of a bob let go at rest from (x, y).
struct Fate {
    bool caught = false;
    int rest = 0;       // which resting place's hollow it was caught in
    double time = 0.0;  // when it was caught, in the bob's own time
    Bob bob;            // as it was then
};

inline Fate follow(const Table& table, const Plan& plan, double x, double y) {
    Fate fate;
    fate.bob = bobAt(table, x, y);
    double energy = energyOf(fate.bob);
    double beforeX = x, beforeY = y, beforeEnergy = energy;
    int n = 0, hollow = caughtBy(plan, x, y, energy);
    if (hollow < 0) {
        for (n = 0; n < plan.steps; ++n) {
            beforeX = fate.bob.x;
            beforeY = fate.bob.y;
            beforeEnergy = energy;
            stepBob(table, fate.bob, plan.dt);
            energy = energyOf(fate.bob);
            hollow = caughtBy(plan, fate.bob.x, fate.bob.y, energy);
            if (hollow >= 0) break;
        }
    }
    if (hollow < 0) {
        // Still loose when the time ran out (creeping along a floor that is nearly level, as a
        // rule): it is given to the resting place it is nearest.
        fate.rest = restNear(plan, fate.bob.x, fate.bob.y);
        fate.time = plan.steps * plan.dt;
        return fate;
    }
    fate.caught = true;
    fate.rest = hollow;
    // The moment within the last step at which it was caught.
    const double was = looseness(plan, hollow, beforeX, beforeY, beforeEnergy),
                 is = looseness(plan, hollow, fate.bob.x, fate.bob.y, energy);
    double part = 0.0;
    if (was > is) part = std::min(std::max(was / (was - is), 0.0), 1.0);
    fate.time = (n + part) * plan.dt;
    return fate;
}

// The field's value for a bob let go from (x, y): the same calculation as field.hlsl, line for line.
inline float fieldValue(const Table& table, const Plan& plan, double x, double y) {
    const Fate fate = follow(table, plan, x, y);
    const double time = std::min(fate.time * plan.timeScale, static_cast<double>(kGroup) - 1.0);
    return static_cast<float>(fate.rest) * kGroup + static_cast<float>(time);
}

// The path of a bob let go from (x, y), until `until` in its own time or until it has all but
// stopped, whichever is first: where it was every `every` steps, the start first and the place it
// had reached last. The answer is how long that took; `stopped` says whether it had all but stopped.
inline double pathOf(const Table& table, const Plan& plan, double x, double y, double until, int every, std::vector<Bob>& path,
                     bool* stopped = nullptr) {
    path.clear();
    Bob bob = bobAt(table, x, y);
    path.push_back(bob);
    const int most = std::min(static_cast<int>(std::max(until, 0.0) / plan.dt), 2 * kMostSteps);
    every = std::max(every, 1);
    bool still = false;
    int n = 0;
    for (n = 0; n < most; ++n) {
        stepBob(table, bob, plan.dt);
        if ((n + 1) % every == 0) path.push_back(bob);
        // All but stopped: hardly moving, and hardly pulled.
        if (bob.vx * bob.vx + bob.vy * bob.vy + (bob.ax * bob.ax + bob.ay * bob.ay) * 0.01 < 1e-7) {
            still = true;
            ++n;
            break;
        }
    }
    if (n % every != 0) path.push_back(bob);
    if (stopped) *stopped = still;
    return n * plan.dt;
}

}  // namespace uc::modules::magnets
