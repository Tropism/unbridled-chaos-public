// The moving points of an attractor and the trails they leave: plain sums on the processor, with no
// drawing in it, so the tests can run it directly.
#pragma once
#include "Systems.h"

#include <cstdint>
#include <vector>

namespace uc::modules::attractors {

class Trails {
public:
    struct Setup {
        int system = kLorenz;
        int points = 1;
        // False: the points start spread all over the attractor. True: they start together, within a
        // hair of one place, to be watched as they part.
        bool together = false;
        // Just two points, a known tiny distance apart, with the distance between them kept track of.
        bool pair = false;
        // Picks the place a together-start begins from, so that each launch starts somewhere new.
        int launch = 0;

        bool operator==(const Setup& o) const {
            return system == o.system && points == o.points && together == o.together && pair == o.pair && launch == o.launch;
        }
        bool operator!=(const Setup& o) const { return !(*this == o); }
    };

    // How many places of each point's trail are kept.
    static constexpr int kSlots = 600;
    static constexpr int kPairSlots = 3000;
    // How far apart the pair starts, as a share of the attractor's reach.
    static constexpr double kPairGap = 1e-6;

    // Places the points and runs them for `warm` steps. The same setup, knob and warm-up always give
    // exactly the same state.
    void start(const Setup& setup, double knob, int warm);
    bool started() const { return !data_.empty(); }
    const Setup& setup() const { return setup_; }

    // The system's setting. Changing it changes where the points go from here on.
    void setKnob(double knob) { knob_ = knob; }
    double knob() const { return knob_; }

    // Moves every point on by this many time steps.
    void advance(int steps);
    long long age() const { return age_; }  // steps since start

    int points() const { return setup_.points; }
    int slots() const { return slots_; }
    int head() const { return head_; }      // the slot holding each point's newest place
    int filled() const { return filled_; }  // how many slots hold something yet (up to slots)
    // Every place kept: 4 floats (x, y, z, and the point's speed there as a share of the system's
    // fastest, or -1 where the trail is broken because the point was put back after flying off),
    // slots() rows of points() each.
    const std::vector<float>& data() const { return data_; }
    const float* at(int slot, int point) const { return &data_[(static_cast<size_t>(slot) * setup_.points + point) * 4]; }
    // Goes up each time the points are placed afresh, so whoever keeps a copy of the rows (the graphics
    // card) knows the copy is no longer a few rows behind but of something else.
    int generation() const { return generation_; }

    // For a pair: how far apart the two points are now, and at each step since the start (thinned out
    // once there are thousands), as powers of ten.
    double separation() const;
    double firstSeparation() const { return firstSeparation_; }
    const std::vector<float>& separationLog() const { return separationLog_; }
    int separationStride() const { return logStride_; }  // steps between entries of the log
    int breaks() const { return breaks_; }               // how many times a point flew off and was put back

private:
    void record();
    Vec3 startingPlace(int point) const;

    Setup setup_;
    double knob_ = 0.0;
    std::vector<Vec3> now_;    // where each point is
    std::vector<float> data_;  // see data()
    int slots_ = 0;
    int head_ = 0;
    int filled_ = 0;
    long long age_ = 0;
    int generation_ = 0;
    int breaks_ = 0;
    double firstSeparation_ = 0.0;
    std::vector<float> separationLog_;
    int logStride_ = 1;
    int logSkip_ = 0;
};

}  // namespace uc::modules::attractors
