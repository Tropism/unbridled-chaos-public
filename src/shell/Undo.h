#pragma once

#include "kit/View.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

// Things done to the scene with the mouse, kept so that they can be taken back (Ctrl+Z) and done
// again (Ctrl+Y): a handle dragged, clicked or taken away, a button that made another picture.
//
// A step is what the thing changed, and only that: the settings that were different afterwards,
// each with its value before and after. So taking a step back leaves alone whatever else has been
// changed since (a slider moved after a magnet was dragged stays where it was put). A step that
// started a picture (a button whose picture opens somewhere else) keeps both views as well.
//
// A step applies only while the settings it holds are as it left them. The shell forgets the
// steps when something that is no step changes one of those behind the panel's back (`holds`).
//
// What is not a step: sliders, the view, the colours, and anything drawn on a picture by hand.
class Undo {
public:
    using Settings = std::map<std::string, double>;

    // What to do to the scene to take a step back, or to make it again.
    struct Change {
        // Each setting to put back: its value, or nothing if the scene did not have it.
        std::map<std::string, std::optional<double>> settings;
        bool movesView = false;  // the view is to be put back too...
        uc::View2D view;         // ...here
    };

    explicit Undo(size_t most = 200) : most_(most) {}

    // Something was done: the settings stood as `before` and now stand as `after`. A thing that
    // changed nothing is no step. Whatever had been taken back and not done again is forgotten:
    // there is no doing it again now.
    void did(const Settings& before, const Settings& after);
    // The same for a thing that started a picture at a view of its own: the view is put back with
    // it, wherever it has been taken since (and whether or not the two views differ).
    void did(const Settings& before, const Settings& after, const uc::View2D& viewBefore, const uc::View2D& viewAfter);

    // A step made over many frames (a drag). Each frame's change is handed to `during`, as the
    // settings stood before and after that change alone, so that whatever else moved between
    // frames (a clock) is no part of the step; `finish`, with the settings as they stand at the
    // end, makes the one step of it. (A step made by `did` meanwhile ends it first, where that
    // step began, so that the two are kept in the order they were done.)
    void during(const Settings& before, const Settings& after);
    bool making() const { return !making_.empty(); }
    // Whether two lots of settings are the same but for their last digits: the same settings,
    // none differing by more than a part in a thousand million. (A thing pushed against a limit
    // comes back worked out afresh, and may differ so: nothing to see, and no step.)
    static bool asGoodAsSame(const Settings& a, const Settings& b);
    void finish(const Settings& now);

    // The latest step, to take back; nothing if there is none. It can then be done again.
    std::optional<Change> back();
    // The step last taken back, to do again; nothing if there is none.
    std::optional<Change> again();

    // The scene is another one (a place opened, another module): nothing done before applies.
    void clear();

    // Whether any step, taken back or not, holds this setting.
    bool holds(const std::string& id) const;

    size_t steps() const { return done_.size(); }     // how many can be taken back
    size_t undone() const { return undone_.size(); }  // how many can be done again

private:
    struct Step {
        std::map<std::string, std::optional<double>> before, after;  // only what differed
        bool withView = false;
        uc::View2D viewBefore, viewAfter;
    };
    void keep(Step step);

    size_t most_;
    std::vector<Step> done_;                               // oldest first
    std::vector<Step> undone_;                             // the one taken back first is last
    std::map<std::string, std::optional<double>> making_;  // a step in the making: each setting as it first was
};
