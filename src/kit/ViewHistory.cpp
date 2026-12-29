#include "kit/ViewHistory.h"

namespace uc {

void ViewHistory::start(const View2D& view) {
    earlier_.clear();
    rest_ = view;
    steppingBack_ = false;
}

void ViewHistory::userMoves(const View2D& heading) {
    if (!steppingBack_) return;
    rest_ = heading;
    steppingBack_ = false;
}

std::optional<View2D> ViewHistory::back(const View2D& current, bool moving, const View2D& heading) {
    if (steppingBack_) {
        // Already on the way back to `heading`: treat that step as made and take another.
        rest_ = heading;
        if (earlier_.empty()) return std::nullopt;
        const View2D view = earlier_.back();
        earlier_.pop_back();
        return view;
    }
    if (moving || current != rest_) {
        steppingBack_ = true;
        return rest_;
    }
    if (earlier_.empty()) return std::nullopt;
    steppingBack_ = true;
    const View2D view = earlier_.back();
    earlier_.pop_back();
    return view;
}

void ViewHistory::drifts(const View2D& view) {
    if (!steppingBack_) rest_ = view;
}

void ViewHistory::rests(const View2D& view) {
    if (view != rest_) {
        if (!steppingBack_) {
            earlier_.push_back(rest_);
            if (earlier_.size() > longest_) earlier_.erase(earlier_.begin());
        }
        rest_ = view;
    }
    steppingBack_ = false;
}

}  // namespace uc
