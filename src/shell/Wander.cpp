#include "Wander.h"

#include <algorithm>
#include <numeric>

namespace {

// ---- How ambient mode feels. These are the numbers to tune. ----
// When it is switched on it sets off almost at once, so that something is seen to happen.
const double kFirstRest = 1.5;
// However long a picture takes to finish, a rest is never longer than this.
const double kLongestRest = 90.0;
// One picture giving way to another: this long to go dark, and as long to come up.
const double kFadeSeconds = 1.6;

}  // namespace

Wander::Wander(unsigned seed) : random_(seed) {}

void Wander::start(double now) {
    phase_ = Phase::Resting;
    began_ = now;
    finishedAt_ = -1.0;
    first_ = true;
}

void Wander::stop() {
    phase_ = Phase::Off;
}

Wander::Action Wander::update(double now, bool finished, double restSeconds, bool anywhere) {
    switch (phase_) {
    case Phase::Resting: {
        if (finished && finishedAt_ < 0.0) finishedAt_ = now;
        if (!anywhere) return Action::None;
        const bool rested = first_ ? now - began_ >= kFirstRest : finishedAt_ >= 0.0 && now - finishedAt_ >= restSeconds;
        if (rested || now - began_ >= kLongestRest) return Action::Leave;
        return Action::None;
    }
    case Phase::Travelling:
        if (now - began_ >= seconds_) {
            stay(now);
            return Action::Arrived;
        }
        return Action::None;
    case Phase::FadingOut:
        if (now - began_ >= kFadeSeconds) {
            phase_ = Phase::FadingIn;
            began_ = now;
            return Action::Switch;
        }
        return Action::None;
    case Phase::FadingIn:
        if (now - began_ >= kFadeSeconds) stay(now);
        return Action::None;
    case Phase::Off:
        break;
    }
    return Action::None;
}

void Wander::travel(double now, double seconds) {
    phase_ = Phase::Travelling;
    began_ = now;
    seconds_ = std::max(seconds, 0.0);
}

void Wander::cut(double now) {
    phase_ = Phase::FadingOut;
    began_ = now;
}

void Wander::stay(double now) {
    phase_ = Phase::Resting;
    began_ = now;
    finishedAt_ = -1.0;
    first_ = false;
}

double Wander::travelled(double now) const {
    return phase_ == Phase::Travelling ? std::min(std::max(now - began_, 0.0), seconds_) : 0.0;
}

double Wander::veil(double now) const {
    if (phase_ != Phase::FadingOut && phase_ != Phase::FadingIn) return 0.0;
    const double part = std::min(std::max((now - began_) / kFadeSeconds, 0.0), 1.0);
    const double eased = part * part * (3.0 - 2.0 * part);
    return phase_ == Phase::FadingOut ? eased : 1.0 - eased;
}

int Wander::next(int count) {
    if (count <= 0) return -1;
    // (A place was added or taken away since the bag was filled: start a new round.)
    if (bag_.empty() || std::any_of(bag_.begin(), bag_.end(), [&](int place) { return place >= count; })) {
        bag_.resize(static_cast<size_t>(count));
        std::iota(bag_.begin(), bag_.end(), 0);
        std::shuffle(bag_.begin(), bag_.end(), random_);
        // Not the place just left, first thing in the new round.
        if (count > 1 && bag_.back() == last_) std::swap(bag_.back(), bag_.front());
    }
    last_ = bag_.back();
    bag_.pop_back();
    return last_;
}

std::map<std::string, double> arrivalSettings(const uc::Module& module, const uc::Scene& current, const uc::Scene& place,
                                              std::map<std::string, double> settings) {
    uc::Scene after = place;
    module.later(after, 1.0);
    for (const auto& [id, value] : after.params) {
        const auto was = place.params.find(id);
        if (was != place.params.end() && was->second == value) continue;
        const auto now = current.params.find(id);
        if (now != current.params.end()) settings[id] = now->second;
    }
    return settings;
}
