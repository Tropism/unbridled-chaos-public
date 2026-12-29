#pragma once
#include "kit/View.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace uc {

// The views the picture has come to rest on, so the user can step back through them.
//
// The owner tells it three things: when the user moves the view themselves (userMoves), when the view is
// at rest (rests, every such frame), and when the user asks to step back (back). `heading` is always
// where the view is gliding to at that moment: ViewAnimator::target().
class ViewHistory {
public:
    explicit ViewHistory(size_t longest = 500) : longest_(longest) {}

    // Forgets everything. `view` is where the picture rests now.
    void start(const View2D& view);

    // The user is about to move the view (wheel, drag, keys, Home). If a step back was under way, it
    // counts as made: the view it was heading for becomes the place this new move started from.
    void userMoves(const View2D& heading);

    // The user asked to step back. Returns the view to glide to, or nothing if there is nowhere to go.
    //  - At rest: the view before this one.
    //  - Part-way through a move of the user's own: where that move started.
    //  - Part-way through a step back: one view further back still, so quick presses each count.
    std::optional<View2D> back(const View2D& current, bool moving, const View2D& heading);

    // The view is at rest here (not gliding, not being dragged). Somewhere new, reached by the user's own
    // move, puts the place it left on the list.
    void rests(const View2D& view);

    // The view moved by itself while at rest (a picture that turns slowly on its own): the place it is
    // resting is wherever it has got to. Nothing goes on the list, and nothing the user did is undone by it.
    void drifts(const View2D& view);

    size_t size() const { return earlier_.size(); }

private:
    std::vector<View2D> earlier_;  // oldest first
    View2D rest_;                  // the last view the picture rested on
    bool steppingBack_ = false;    // the move under way is a step back, so where it lands is not new
    size_t longest_;
};

}  // namespace uc
