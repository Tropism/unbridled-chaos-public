#pragma once

// Decides how visible the floating panels are. The picture comes first: the panels are there when you
// reach for them and gone while you fly around.
//
//  - While you move the view (drag, wheel, keys) they fade right out and let the mouse through, so the
//    wheel keeps zooming even where a panel was.
//  - They come back when the pointer moves again once the flying has stopped.
//  - They stay while the pointer is on one, or a control is in use.
//  - Left alone for a few seconds they fade out again.
//  - They can be hidden outright (the Tab key) or kept always on.
//
// The numbers that set the feel are at the top of PanelFade.cpp.
class PanelFade {
public:
    enum class Mode {
        Automatic,  // the behaviour above
        Always,     // never fade (for looking at the panels, and for screenshots)
        Hidden,     // never show
    };

    // What happened since the last frame.
    struct Frame {
        double dt = 0.0;            // seconds since the last frame
        bool pointerMoved = false;  // the mouse pointer moved
        bool navigating = false;    // the view was moved: a drag on the picture, the wheel, a movement key
        bool engaged = false;       // the pointer is over a panel, or a control or text box is in use
        bool keyPressed = false;    // a key that works the panels was pressed (a shortcut): show them
    };

    // Takes effect at once, with no fade: "hidden" never shows a panel, not even for the first frame.
    void setMode(Mode mode);
    Mode mode() const { return mode_; }
    // The Tab key: hides the panels until it is pressed again.
    void setHiddenByUser(bool hidden);
    bool hiddenByUser() const { return hiddenByUser_; }

    void update(const Frame& frame);

    // How solid the panels are drawn: 0 (not at all) to 1.
    float alpha() const { return static_cast<float>(alpha_); }
    // Whether the panels may take the mouse. False while they are out of the way, so that clicks and the
    // wheel reach the picture.
    bool takesMouse() const;
    // Whether the panels are part-way through fading: the window must keep drawing frames while this is
    // true. (The pause before they fade out by themselves only needs update() called now and then.)
    bool busy() const;

private:
    bool wanted() const;  // whether the panels should be showing

    Mode mode_ = Mode::Automatic;
    bool hiddenByUser_ = false;
    double alpha_ = 1.0;
    double sinceUse_ = 0.0;         // seconds since the panels were last wanted for something
    double sinceNavigation_ = 1e9;  // seconds since the view was last moved by hand
    bool shown_ = true;             // showing (or fading in), as against hidden (or fading out)
    bool opening_ = true;           // the first few seconds after the app starts
};
