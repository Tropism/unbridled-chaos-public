#include "PanelFade.h"

#include <algorithm>
#include <cmath>

namespace {

// ---- How the fading feels. These are the numbers to tune. ----
// Left alone this long, the panels fade out.
const double kIdleSeconds = 4.0;
// When the app starts they stay a little longer, so they are seen before they go.
const double kOpeningSeconds = 7.0;
// After the view was last moved, the pointer has to wait this long before moving it brings the panels
// back. It covers the small pointer movements made between wheel notches to aim a zoom.
const double kAfterNavigationSeconds = 0.9;
// How quickly they appear and disappear: the time to cover most (63%) of the way.
const double kFadeInSeconds = 0.07;
const double kFadeOutSeconds = 0.22;
// Below this they are as good as invisible and are not drawn or clickable at all.
const double kInvisible = 0.02;

}  // namespace

void PanelFade::setMode(Mode mode) {
    mode_ = mode;
    if (mode == Mode::Hidden) alpha_ = 0.0;
    if (mode == Mode::Always && !hiddenByUser_) alpha_ = 1.0;
}

void PanelFade::setHiddenByUser(bool hidden) {
    hiddenByUser_ = hidden;
    if (!hidden) {
        shown_ = true;
        sinceUse_ = 0.0;
        opening_ = false;
    }
}

bool PanelFade::wanted() const {
    if (mode_ == Mode::Hidden || hiddenByUser_) return false;
    if (mode_ == Mode::Always) return true;
    return shown_;
}

void PanelFade::update(const Frame& frame) {
    const double dt = std::max(frame.dt, 0.0);
    sinceUse_ += dt;
    sinceNavigation_ += dt;

    if (frame.navigating) {
        // Flying: out of the way at once.
        sinceNavigation_ = 0.0;
        shown_ = false;
        opening_ = false;
    } else if (frame.engaged || frame.keyPressed) {
        shown_ = true;
        sinceUse_ = 0.0;
        opening_ = false;
    } else if (frame.pointerMoved && sinceNavigation_ >= kAfterNavigationSeconds) {
        shown_ = true;
        sinceUse_ = 0.0;
    } else if (shown_ && sinceUse_ >= (opening_ ? kOpeningSeconds : kIdleSeconds)) {
        shown_ = false;
        opening_ = false;
    }

    const double target = wanted() ? 1.0 : 0.0;
    const double pace = target > alpha_ ? kFadeInSeconds : kFadeOutSeconds;
    alpha_ += (target - alpha_) * (1.0 - std::exp(-dt / pace));
    if (std::fabs(target - alpha_) < 0.005) alpha_ = target;
}

bool PanelFade::takesMouse() const {
    return wanted() && alpha_ > kInvisible;
}

bool PanelFade::busy() const {
    return alpha_ != (wanted() ? 1.0 : 0.0);
}
