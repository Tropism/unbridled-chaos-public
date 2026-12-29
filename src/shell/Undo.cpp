#include "Undo.h"

#include <cmath>
#include <utility>

namespace {

// Two values are the same setting unchanged if they are equal, or are both not numbers.
bool unchanged(double a, double b) {
    return a == b || (a != a && b != b);
}

// The settings that differ between `before` and `after`: each as it was (the answer) and as it
// became (`became`). One that a side has not got is nothing on that side.
std::map<std::string, std::optional<double>> differing(const Undo::Settings& before, const Undo::Settings& after,
                                                       std::map<std::string, std::optional<double>>& became) {
    std::map<std::string, std::optional<double>> was;
    for (const auto& [id, value] : before) {
        const auto now = after.find(id);
        if (now == after.end()) {
            was[id] = value;
            became[id] = std::nullopt;
        } else if (!unchanged(value, now->second)) {
            was[id] = value;
            became[id] = now->second;
        }
    }
    for (const auto& [id, value] : after) {
        if (before.find(id) != before.end()) continue;
        was[id] = std::nullopt;
        became[id] = value;
    }
    return was;
}

}  // namespace

void Undo::did(const Settings& before, const Settings& after) {
    if (making()) finish(before);  // (a step in the making ended where this one began)
    Step step;
    step.before = differing(before, after, step.after);
    if (step.before.empty()) return;  // nothing changed: no step
    keep(std::move(step));
}

void Undo::did(const Settings& before, const Settings& after, const uc::View2D& viewBefore, const uc::View2D& viewAfter) {
    if (making()) finish(before);
    Step step;
    step.before = differing(before, after, step.after);
    if (step.before.empty() && viewBefore == viewAfter) return;
    step.withView = true;
    step.viewBefore = viewBefore;
    step.viewAfter = viewAfter;
    keep(std::move(step));
}

void Undo::during(const Settings& before, const Settings& after) {
    std::map<std::string, std::optional<double>> became;
    // (Only a setting's first value is kept: what it was before the whole of the step.)
    for (const auto& [id, was] : differing(before, after, became)) making_.insert({id, was});
}

bool Undo::asGoodAsSame(const Settings& a, const Settings& b) {
    if (a.size() != b.size()) return false;
    auto other = b.begin();
    for (const auto& [id, value] : a) {
        if (other->first != id) return false;
        const double apart = std::fabs(value - other->second);
        if (!(apart <= 1e-9 * (1.0 + std::fabs(value)))) return false;
        ++other;
    }
    return true;
}

void Undo::finish(const Settings& now) {
    Step step;
    for (const auto& [id, was] : making_) {
        const auto found = now.find(id);
        const std::optional<double> is = found != now.end() ? std::optional<double>(found->second) : std::nullopt;
        if (was.has_value() == is.has_value() && (!was || unchanged(*was, *is))) continue;  // back where it began
        step.before[id] = was;
        step.after[id] = is;
    }
    making_.clear();
    if (!step.before.empty()) keep(std::move(step));
}

bool Undo::holds(const std::string& id) const {
    for (const std::vector<Step>* steps : {&done_, &undone_})
        for (const Step& step : *steps)
            if (step.before.find(id) != step.before.end()) return true;
    return false;
}

void Undo::keep(Step step) {
    done_.push_back(std::move(step));
    undone_.clear();
    if (done_.size() > most_) done_.erase(done_.begin());
}

std::optional<Undo::Change> Undo::back() {
    if (done_.empty()) return std::nullopt;
    Step step = std::move(done_.back());
    done_.pop_back();
    Change change;
    change.settings = step.before;
    change.movesView = step.withView;
    change.view = step.viewBefore;
    undone_.push_back(std::move(step));
    return change;
}

std::optional<Undo::Change> Undo::again() {
    if (undone_.empty()) return std::nullopt;
    Step step = std::move(undone_.back());
    undone_.pop_back();
    Change change;
    change.settings = step.after;
    change.movesView = step.withView;
    change.view = step.viewAfter;
    done_.push_back(std::move(step));
    return change;
}

void Undo::clear() {
    done_.clear();
    undone_.clear();
    making_.clear();
}
