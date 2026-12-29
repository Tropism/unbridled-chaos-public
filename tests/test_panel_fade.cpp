#include "PanelFade.h"

#include "doctest.h"

namespace {

// Runs the fade for a while at 100 frames a second with the same thing happening every frame.
void run(PanelFade& fade, double seconds, PanelFade::Frame frame = {}) {
    frame.dt = 0.01;
    for (double t = 0.0; t < seconds; t += frame.dt) fade.update(frame);
}

PanelFade::Frame navigating() {
    PanelFade::Frame frame;
    frame.navigating = true;
    return frame;
}
PanelFade::Frame pointerMoving() {
    PanelFade::Frame frame;
    frame.pointerMoved = true;
    return frame;
}
PanelFade::Frame engaged() {
    PanelFade::Frame frame;
    frame.engaged = true;
    return frame;
}

}  // namespace

TEST_CASE("panel fade: the panels are there at the start, and fade out when left alone") {
    PanelFade fade;
    CHECK(fade.alpha() == 1.0f);
    CHECK(fade.takesMouse());
    run(fade, 3.0);
    CHECK(fade.alpha() == 1.0f);  // still there: the opening pause is longer than the usual one
    run(fade, 6.0);
    CHECK(fade.alpha() == 0.0f);
    CHECK_FALSE(fade.takesMouse());
    CHECK_FALSE(fade.busy());  // nothing more will change by itself
}

TEST_CASE("panel fade: moving the view sends them away at once, and the mouse goes through") {
    PanelFade fade;
    PanelFade::Frame frame = navigating();
    frame.dt = 0.01;
    fade.update(frame);
    CHECK_FALSE(fade.takesMouse());  // from the very first frame, though they are still fading
    CHECK(fade.alpha() > 0.5f);
    CHECK(fade.busy());
    run(fade, 1.5, navigating());
    CHECK(fade.alpha() == 0.0f);
}

TEST_CASE("panel fade: aiming between wheel notches does not bring them back; reaching for them afterwards does") {
    PanelFade fade;
    run(fade, 1.5, navigating());
    REQUIRE(fade.alpha() == 0.0f);

    run(fade, 0.5, pointerMoving());  // the pointer moves straight after zooming: still flying
    CHECK(fade.alpha() == 0.0f);
    run(fade, 0.2, navigating());
    run(fade, 0.5, pointerMoving());
    CHECK(fade.alpha() == 0.0f);

    run(fade, 1.0);               // the flying stops...
    CHECK(fade.alpha() == 0.0f);  // ...and nothing happens until the pointer moves
    run(fade, 0.5, pointerMoving());
    CHECK(fade.alpha() == 1.0f);
    CHECK(fade.takesMouse());
}

TEST_CASE("panel fade: they stay while in use, and go a few seconds after") {
    PanelFade fade;
    run(fade, 30.0, engaged());  // the pointer rests on a panel for half a minute
    CHECK(fade.alpha() == 1.0f);
    CHECK_FALSE(fade.busy());  // and nothing needs redrawing meanwhile
    run(fade, 3.0);
    CHECK(fade.alpha() == 1.0f);
    run(fade, 2.5);
    CHECK(fade.alpha() == 0.0f);

    // A shortcut key that works a panel (the next palette, say) brings them back to show what it did.
    PanelFade::Frame key;
    key.keyPressed = true;
    run(fade, 0.5, key);
    CHECK(fade.alpha() == 1.0f);
}

TEST_CASE("panel fade: hidden by the Tab key they stay hidden whatever happens, until Tab again") {
    PanelFade fade;
    fade.setHiddenByUser(true);
    run(fade, 1.5);
    CHECK(fade.alpha() == 0.0f);
    run(fade, 1.0, pointerMoving());
    run(fade, 1.0, engaged());
    CHECK(fade.alpha() == 0.0f);
    CHECK_FALSE(fade.takesMouse());

    fade.setHiddenByUser(false);
    CHECK(fade.busy());
    run(fade, 0.5);
    CHECK(fade.alpha() == 1.0f);
}

TEST_CASE("panel fade: 'always' never fades, 'hidden' never shows") {
    PanelFade always;
    always.setMode(PanelFade::Mode::Always);
    run(always, 20.0);
    run(always, 2.0, navigating());
    CHECK(always.alpha() == 1.0f);
    CHECK(always.takesMouse());

    PanelFade hidden;
    hidden.setMode(PanelFade::Mode::Hidden);
    CHECK(hidden.alpha() == 0.0f);  // from the very first frame, not after a fade
    CHECK_FALSE(hidden.busy());
    run(hidden, 0.01, engaged());
    CHECK(hidden.alpha() == 0.0f);
    run(hidden, 1.5, engaged());
    CHECK(hidden.alpha() == 0.0f);
    CHECK_FALSE(hidden.takesMouse());
}

TEST_CASE("panel fade: fading takes the same time whatever the frame rate") {
    PanelFade fast, slow;
    PanelFade::Frame frame = navigating();
    frame.dt = 0.002;
    for (int i = 0; i < 50; ++i) fast.update(frame);  // 0.1 s in 50 frames
    frame.dt = 0.02;
    for (int i = 0; i < 5; ++i) slow.update(frame);  // 0.1 s in 5 frames
    CHECK(fast.alpha() == doctest::Approx(slow.alpha()).epsilon(0.02));
    CHECK(fast.alpha() < 0.75f);
    CHECK(fast.alpha() > 0.5f);
}
