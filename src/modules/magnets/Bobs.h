#pragma once
// Several bobs let go on the table at once, each swinging in its own time until a magnet has it.
//
// Unlike the map (which asks, for every place, where a bob let go there would end), these are
// followed step by step as the frames go by, over the table as it is at each moment: move a
// magnet while they swing and they feel it. What is kept of each is its trail, and, once it has
// stopped, a dot where it was let go that remembers which resting place it came to. Enough such
// dots are the map, made by hand.

#include "Pendulum.h"
#include "kit/View.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace uc::modules::magnets {

const int kMostBobs = 12;           // swinging at once
const int kMostLanded = 4000;       // dots kept
const int kMostTrail = 3000;        // points kept of one bob's trail
const double kTrailEvery = 0.006;   // a trail gets a point each time the bob has moved this far
const double kStillFor = 2.5;       // seconds a stopped bob's trail takes to fade away
const double kLongestLife = 900.0;  // a bob's own time after which it is taken to have stopped
// A bob a hollow has caught has stopped, for all that can be seen, once it is this near the
// resting place and its speed squared is under this. (It would circle in for ever otherwise.)
const double kSettledWithin = 0.004;
const double kSettledSpeed2 = 2e-5;

// One bob that has been let go and has not yet gone.
struct Loose {
    Bob bob;
    double startX = 0.0, startY = 0.0;
    double age = 0.0;       // how long it has swung, in its own time
    int rest = -1;          // the resting place that has caught it; -1 while it is loose
    bool fair = true;       // the table has been the same since it was let go
    bool still = false;     // it has stopped
    double stillFor = 0.0;  // and for how many seconds
    int cluster = 0;        // which cluster it was let go in; 0 if by itself
    int member = -1;        // and which of that cluster's bobs it is
    // Where it has been, oldest first: a point for every `kTrailEvery` it has moved. (Where it
    // is now is `bob`, up to that far on from the last of these.)
    std::vector<Point2D> trail;
};

// Where a bob was let go, and the resting place it came to.
struct Landed {
    double x = 0.0, y = 0.0;
    int rest = 0;
};

// What is kept about the last cluster: several bobs let go together from almost the same spot,
// to see whether they stay together.
struct Cluster {
    int id = 0;                 // 0: there has been none
    int count = 0;              // how many bobs
    double across = 0.0;        // how far apart its furthest two were when they were let go
    double apart = 0.0;         // and how far apart they are now, each where it is or where it stopped
    int stopped = 0;            // how many of them have stopped
    int taken = 0;              // how many were taken off the table, to make room, before they stopped
    std::vector<int> places;    // the resting places they stopped at, each once
    std::vector<float> lately;  // `apart` as it went, oldest first
    // Where each of them is, or was when it stopped (a bob that has stopped and faded from the
    // table still counts for how far apart they ended), and which of them were taken off.
    std::vector<Point2D> where;
    std::vector<char> out;
    // All of them are done with: stopped, or taken off.
    bool over() const { return stopped + taken >= count; }
};
const int kMostLately = 600;  // points kept of that

class Bobs {
public:
    const std::vector<Loose>& loose() const { return loose_; }
    const std::vector<Landed>& landed() const { return landed_; }
    int swinging() const {
        int n = 0;
        for (const Loose& b : loose_) n += b.still ? 0 : 1;
        return n;
    }
    bool empty() const { return loose_.empty() && landed_.empty(); }
    const Cluster& cluster() const { return cluster_; }

    // Lets `count` bobs go together: one at (x, y) and the rest round it, the furthest `reach`
    // away, spread evenly over the disc between. They are the cluster from then on (and the
    // one before is forgotten; its bobs swing on while there is room for them).
    void letGoTogether(const Table& table, double x, double y, int count, double reach) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(reach)) return;
        count = std::min(std::max(count, 1), kMostBobs);
        if (count == 1) {
            letGo(table, x, y);
            return;
        }
        cluster_ = Cluster{};
        cluster_.id = ++clusters_;
        cluster_.count = count;
        cluster_.where.assign(static_cast<size_t>(count), Point2D{x, y});
        cluster_.out.assign(static_cast<size_t>(count), 0);
        latelyEvery_ = 1;
        latelyCount_ = 0;
        for (int i = 0; i < count; ++i) {
            // (Round by the golden angle, out by the square root: evenly over the disc.)
            const double out = std::fabs(reach) * std::sqrt(i / (count - 1.0)), turned = i * 2.399963229728653;
            const Point2D place{x + out * std::cos(turned), y + out * std::sin(turned)};
            cluster_.where[static_cast<size_t>(i)] = place;
            letGo(table, place.x, place.y, cluster_.id, i);
        }
        measure();
        cluster_.across = cluster_.apart;
    }

    // Lets a bob go, at rest, from (x, y). With as many on the table as there may be, one is
    // taken away to make room: one that has stopped and is only fading, if there is one, and
    // failing that the one let go longest ago. If a hollow already has that one it leaves its
    // dot all the same, since it could have ended nowhere else. If it is one of the last
    // cluster's and had not stopped, the cluster is told that it will not.
    // (`cluster` and `member` are for letGoTogether.)
    void letGo(const Table& table, double x, double y, int cluster = 0, int member = -1) {
        if (!std::isfinite(x) || !std::isfinite(y)) return;
        if (static_cast<int>(loose_.size()) >= kMostBobs) {
            auto gone = std::find_if(loose_.begin(), loose_.end(), [](const Loose& b) { return b.still; });
            if (gone == loose_.end()) {
                gone = loose_.begin();
                if (gone->fair && gone->rest >= 0) land(*gone);
                if (ofTheCluster(*gone)) {
                    ++cluster_.taken;
                    cluster_.out[static_cast<size_t>(gone->member)] = 1;
                }
            }
            loose_.erase(gone);
        }
        if (loose_.empty()) owed_ = 0.0;  // (nothing was moving: no time is owed)
        Loose b;
        b.bob = bobAt(table, x, y);
        b.startX = x;
        b.startY = y;
        b.trail.push_back({x, y});
        b.cluster = cluster;
        b.member = member;
        loose_.push_back(std::move(b));
    }

    void clear() {
        loose_.clear();
        landed_.clear();
        cluster_ = Cluster{};
    }

    // The table is not what it was (a magnet moved, a setting changed). The dots said where
    // bobs end on the old table, so they go; bobs in the air swing on over the new one, but
    // where they end no longer says anything about where they started. So a cluster that is
    // still in the air is forgotten: nothing is said of it. (One that is over stays told.)
    void tableChanged(const Table& table) {
        landed_.clear();
        if (cluster_.id != 0 && !cluster_.over()) cluster_ = Cluster{};
        for (Loose& b : loose_) {
            b.fair = false;
            b.rest = -1;
            if (b.still) continue;
            pullAt(table, b.bob.x, b.bob.y, b.bob.ax, b.bob.ay, b.bob.hill);
        }
    }

    // Moves every bob on by `time` of its own time, which is `seconds` on the clock. True if
    // there is anything left that is changing.
    bool step(const Table& table, const Plan& plan, double time, double seconds) {
        if (!(plan.dt > 0.0)) return false;
        owed_ += std::max(time, 0.0);
        const int steps = std::min(static_cast<int>(owed_ / plan.dt), 4000);
        owed_ -= steps * plan.dt;
        if (owed_ > plan.dt) owed_ = 0.0;  // (too far behind to catch up: let it go)
        // (Asked before the bobs move, so that the step on which the last of a cluster stops is
        // measured too.)
        const bool measuring = cluster_.id != 0 && !cluster_.over();
        for (Loose& b : loose_) {
            if (b.still) {
                b.stillFor += std::max(seconds, 0.0);
                continue;
            }
            for (int n = 0; n < steps && !b.still; ++n) {
                stepBob(table, b.bob, plan.dt);
                b.age += plan.dt;
                if (b.rest < 0) b.rest = caughtBy(plan, b.bob.x, b.bob.y, energyOf(b.bob));
                const Point2D& last = b.trail.back();
                if (std::hypot(b.bob.x - last.x, b.bob.y - last.y) >= kTrailEvery) addToTrail(b);
                // Stopped: caught, and either all but still (hardly moving, hardly pulled) or
                // so near the resting place that no more of its circling in can be seen. A bob
                // that hardly moves but is not caught is balanced on a pass or a top, and is
                // left to creep off it, as the map's own bob is. Or lost: flown off to nowhere,
                // or never going to settle.
                const double speed2 = b.bob.vx * b.bob.vx + b.bob.vy * b.bob.vy;
                const double motion = speed2 + (b.bob.ax * b.bob.ax + b.bob.ay * b.bob.ay) * 0.01;
                bool settled = motion < 1e-7 && plan.restCount == 0;
                if (b.rest >= 0 && b.rest < plan.restCount) {
                    const Rest& place = plan.rests[b.rest];
                    settled =
                        motion < 1e-7 || (speed2 < kSettledSpeed2 && std::hypot(b.bob.x - place.x, b.bob.y - place.y) < kSettledWithin);
                }
                if (settled || !(motion < 1e12) || b.age > kLongestLife) b.still = true;
            }
            if (ofTheCluster(b) && std::isfinite(b.bob.x) && std::isfinite(b.bob.y))
                cluster_.where[static_cast<size_t>(b.member)] = {b.bob.x, b.bob.y};
            if (b.still) {
                if (std::isfinite(b.bob.x) && std::isfinite(b.bob.y)) addToTrail(b);
                if (ofTheCluster(b)) {
                    ++cluster_.stopped;
                    if (b.rest >= 0 && std::find(cluster_.places.begin(), cluster_.places.end(), b.rest) == cluster_.places.end())
                        cluster_.places.push_back(b.rest);
                }
                // (A dot only for a bob that a hollow has: one that was lost says nothing.)
                if (b.fair && b.rest >= 0) land(b);
            }
        }
        // How far apart the cluster's bobs are, while any of them is still moving.
        if (steps > 0 && measuring) {
            measure();
            if (latelyCount_++ % latelyEvery_ == 0) cluster_.lately.push_back(static_cast<float>(cluster_.apart));
            if (static_cast<int>(cluster_.lately.size()) > kMostLately) {
                // Too many: every other one goes, and from then on it is kept half as often.
                size_t kept = 0;
                for (size_t i = 0; i < cluster_.lately.size(); i += 2) cluster_.lately[kept++] = cluster_.lately[i];
                cluster_.lately.resize(kept);
                latelyEvery_ *= 2;
            }
        }
        const size_t before = loose_.size();
        loose_.erase(std::remove_if(loose_.begin(), loose_.end(), [](const Loose& b) { return b.still && b.stillFor >= kStillFor; }),
                     loose_.end());
        return !loose_.empty() || before != loose_.size();
    }

private:
    void land(const Loose& b) {
        if (static_cast<int>(landed_.size()) >= kMostLanded) landed_.erase(landed_.begin());
        landed_.push_back({b.startX, b.startY, b.rest});
    }

    static void addToTrail(Loose& b) {
        b.trail.push_back({b.bob.x, b.bob.y});
        if (static_cast<int>(b.trail.size()) <= kMostTrail) return;
        // Too long: every other point of its older half goes. (The old end gets coarser and
        // coarser, where the bob was moving widely and is drawn faintly anyway.)
        const size_t half = b.trail.size() / 2;
        size_t kept = 0;
        for (size_t i = 0; i < b.trail.size(); ++i)
            if (i >= half || i % 2 == 0) b.trail[kept++] = b.trail[i];
        b.trail.resize(kept);
    }

    // Whether a bob is one of the last cluster's.
    bool ofTheCluster(const Loose& b) const {
        return b.cluster != 0 && b.cluster == cluster_.id && b.member >= 0 && b.member < static_cast<int>(cluster_.where.size());
    }

    // The greatest distance between two of the cluster's bobs, each where it is or where it
    // stopped, leaving out those taken off the table (if that leaves two).
    void measure() {
        double most = -1.0;
        for (size_t i = 0; i < cluster_.where.size(); ++i) {
            if (cluster_.out[i]) continue;
            for (size_t j = i + 1; j < cluster_.where.size(); ++j) {
                if (cluster_.out[j]) continue;
                const double gap = std::hypot(cluster_.where[i].x - cluster_.where[j].x, cluster_.where[i].y - cluster_.where[j].y);
                if (std::isfinite(gap)) most = std::max(most, gap);
            }
        }
        if (most >= 0.0) cluster_.apart = most;
    }

    std::vector<Loose> loose_;
    std::vector<Landed> landed_;
    Cluster cluster_;
    int clusters_ = 0;  // how many clusters there have been
    // Cluster::lately gets a point every so many calls of `step`, and the calls so far.
    int latelyEvery_ = 1, latelyCount_ = 0;
    double owed_ = 0.0;  // time not yet stepped, less than one step
};

}  // namespace uc::modules::magnets
