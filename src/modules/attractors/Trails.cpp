#include "Trails.h"

#include <algorithm>
#include <cmath>

namespace uc::modules::attractors {

namespace {

// Steps a path is followed before anything is taken from it, so that it is on the attractor.
const int kSettle = 3000;
// The separation log is halved in detail whenever it reaches this many entries.
const size_t kLogMost = 2048;

// A well-mixed number from a counter: the same counter always gives the same number.
uint64_t mixed(uint64_t n) {
    n += 0x9E3779B97F4A7C15ull;
    n = (n ^ (n >> 30)) * 0xBF58476D1CE4E5B9ull;
    n = (n ^ (n >> 27)) * 0x94D049BB133111EBull;
    return n ^ (n >> 31);
}
// Between -1 and 1.
double spread(uint64_t n) {
    return static_cast<double>(mixed(n) >> 11) * (2.0 / 9007199254740992.0) - 1.0;
}

bool lost(const SystemInfo& info, const Vec3& p) {
    const Vec3 d = p - info.middle;
    const double far_ = info.reach * 50.0;
    return !(std::fabs(d.x) < far_ && std::fabs(d.y) < far_ && std::fabs(d.z) < far_);  // also catches not-a-number
}

}  // namespace

void Trails::start(const Setup& setup, double knob, int warm) {
    setup_ = setup;
    setup_.points = setup.pair ? 2 : std::max(setup.points, 1);
    ++generation_;
    knob_ = knob;
    const SystemInfo& info = systemInfo(setup_.system);
    slots_ = setup_.pair ? kPairSlots : kSlots;
    head_ = 0;
    filled_ = 0;
    age_ = 0;
    breaks_ = 0;
    separationLog_.clear();
    logStride_ = 1;
    logSkip_ = 0;
    now_.assign(static_cast<size_t>(setup_.points), Vec3{});
    data_.assign(static_cast<size_t>(slots_) * setup_.points * 4, 0.0f);

    // One path, followed until it is on the attractor (or wherever this setting sends it).
    Vec3 walker = info.start;
    for (int i = 0; i < kSettle; ++i) {
        walker = stepped(setup_.system, knob_, walker, info.step);
        if (lost(info, walker)) walker = info.start;
    }
    if (setup_.together || setup_.pair) {
        // Each launch begins from a different place along that path.
        const int along = static_cast<int>(mixed(static_cast<uint64_t>(setup_.launch) + 77) % 4000);
        for (int i = 0; i < along; ++i) {
            walker = stepped(setup_.system, knob_, walker, info.step);
            if (lost(info, walker)) walker = info.start;
        }
        if (setup_.pair) {
            now_[0] = walker;
            now_[1] = walker + Vec3{info.reach * kPairGap, 0.0, 0.0};
        } else {
            // Within a hair of one place: a thousandth of the attractor's reach, less than a pixel across.
            for (int p = 0; p < setup_.points; ++p) {
                const uint64_t n = static_cast<uint64_t>(p) * 3 + 1000;
                now_[static_cast<size_t>(p)] = walker + Vec3{spread(n), spread(n + 1), spread(n + 2)} * (info.reach * 1e-3);
            }
        }
    } else {
        // Spread out: places taken from along the path, each nudged a little off it so that no two
        // points follow one another round the very same track.
        for (int p = 0; p < setup_.points; ++p) {
            const int gap = 20 + static_cast<int>(mixed(static_cast<uint64_t>(p) + 5000) % 40);
            for (int i = 0; i < gap; ++i) {
                walker = stepped(setup_.system, knob_, walker, info.step);
                if (lost(info, walker)) walker = info.start;
            }
            const uint64_t n = static_cast<uint64_t>(p) * 3 + 9000;
            now_[static_cast<size_t>(p)] = walker + Vec3{spread(n), spread(n + 1), spread(n + 2)} * (info.reach * 0.003);
        }
    }
    firstSeparation_ = setup_.pair ? length(now_[1] - now_[0]) : 0.0;
    record();
    advance(std::max(warm, 0));
}

Vec3 Trails::startingPlace(int point) const {
    const SystemInfo& info = systemInfo(setup_.system);
    const uint64_t n = static_cast<uint64_t>(point) * 3 + static_cast<uint64_t>(age_) * 7919;
    return info.start + Vec3{spread(n), spread(n + 1), spread(n + 2)} * (info.reach * 0.003);
}

// Writes where every point is now into the next slot.
void Trails::record() {
    const SystemInfo& info = systemInfo(setup_.system);
    head_ = filled_ == 0 ? 0 : (head_ + 1) % slots_;
    filled_ = std::min(filled_ + 1, slots_);
    float* row = &data_[static_cast<size_t>(head_) * setup_.points * 4];
    for (int p = 0; p < setup_.points; ++p) {
        const Vec3& at = now_[static_cast<size_t>(p)];
        const double speed = length(flow(setup_.system, knob_, at)) / info.fastest;
        row[p * 4 + 0] = static_cast<float>(at.x);
        row[p * 4 + 1] = static_cast<float>(at.y);
        row[p * 4 + 2] = static_cast<float>(at.z);
        row[p * 4 + 3] = static_cast<float>(std::min(std::max(speed, 0.0), 1.0));
    }
    if (setup_.pair) {
        if (logSkip_ == 0) {
            separationLog_.push_back(static_cast<float>(std::log10(std::max(separation(), 1e-300))));
            if (separationLog_.size() >= kLogMost) {
                // Keep every other entry, and from now on log half as often.
                for (size_t i = 0; i < separationLog_.size() / 2; ++i) separationLog_[i] = separationLog_[i * 2];
                separationLog_.resize(separationLog_.size() / 2);
                logStride_ *= 2;
                // The last entry kept is one old stride back, so the next is due one old stride on.
                logSkip_ = logStride_ / 2 - 1;
            }
        }
        logSkip_ = (logSkip_ + 1) % logStride_;
    }
}

void Trails::advance(int steps) {
    if (!started()) return;
    const SystemInfo& info = systemInfo(setup_.system);
    for (int s = 0; s < steps; ++s) {
        ++age_;
        std::vector<int> put;  // points that flew off this step
        for (int p = 0; p < setup_.points; ++p) {
            Vec3& at = now_[static_cast<size_t>(p)];
            at = stepped(setup_.system, knob_, at, info.step);
            if (lost(info, at)) {
                at = startingPlace(p);
                put.push_back(p);
                ++breaks_;
            }
        }
        record();
        // A point put back did not travel there: its trail is broken at this place, not drawn across.
        for (int p : put) data_[(static_cast<size_t>(head_) * setup_.points + p) * 4 + 3] = -1.0f;
    }
}

double Trails::separation() const {
    return setup_.pair && now_.size() >= 2 ? length(now_[1] - now_[0]) : 0.0;
}

}  // namespace uc::modules::attractors
