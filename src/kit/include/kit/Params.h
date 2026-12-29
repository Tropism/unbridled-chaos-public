#pragma once
#include <string>
#include <vector>

namespace uc {

// One of a module's settings, described as data. The module says what the setting is; the shell turns
// that into a slider or a tick box, so modules hold no interface code. The value itself lives in the
// scene (Scene::params) under `id`.
struct ParamSpec {
    enum class Kind {
        Number,  // any value between lowest and highest
        Whole,   // whole numbers only
        Toggle,  // off (0) or on (1)
        Choice,  // one of the named `choices`: the value is its place in the list, from 0
        Button,  // something to press. It has no value in the scene: a press is handed to Module::pressed
    };

    std::string id;     // the name in Scene::params and in scene files: "iterations". Never changes.
    std::string label;  // shown beside the control: "Iterations"
    std::string help;   // one or two plain sentences, shown when the pointer rests on the control
    Kind kind = Kind::Number;
    double lowest = 0.0;
    double highest = 1.0;
    double start = 0.0;  // the value a new scene has
    // The slider is spread evenly over the value's size (1, 10, 100, 1000 equally far apart). For
    // settings that range over several powers of ten. lowest must be above 0.
    bool logarithmic = false;
    // The value 0 means "choose for me", shown as a tick box beside the slider. What was chosen is
    // Module::effective().
    bool automatic = false;
    // An automatic setting whose choice goes by the size of the picture being made, not by its
    // view: a saved picture, bigger than the window's, chooses again and is not held to the window's.
    bool suitsPicture = false;
    // Kind::Choice: what each value is called, in order.
    std::vector<std::string> choices;
    // The setting is kept in the scene but given no control: something else works it (a swap, a click).
    bool hidden = false;
    // Shown only while another setting has a certain value: the power only for the formula that has
    // one, say. Empty: always shown.
    std::string showWith;
    double showWithValue = 0.0;
    // ...or the other way about: shown except while that setting has that value.
    bool showWithout = false;
    // A second setting that must also have a certain value for this one to be shown. Empty: none.
    std::string showAlso;
    double showAlsoValue = 0.0;
    // Changing it gives a different picture altogether (another formula): the view goes back to the
    // opening one for the new picture (Module::openingView).
    bool resetsView = false;
    // It records a view of the picture (where a Julia set's map was left), not something that shapes
    // it: it goes back to its start when a resetsView setting changes, and two scenes that differ only
    // in it are the same picture (Module::samePicture).
    bool aboutView = false;
};

// The nearest value the setting can have: inside its range, a whole number if it must be one. A value
// of 0 (or anything not a number) in an automatic setting stays 0.
double clamped(const ParamSpec& spec, double value);

}  // namespace uc
