#pragma once
#include "kit/Module.h"

#include <map>
#include <random>
#include <string>
#include <vector>

// Ambient mode: the program travelling by itself from one place to the next, resting at each. This is
// only its clockwork (when to rest, when to go, which place next, how dark the picture is while one
// picture gives way to another); the app does the travelling. Plain logic, so it can be tested.
//
// It goes round like this:
//   Resting      at a place, until the picture has been finished for a while (or long enough anyway).
//   Travelling   a journey to the next place, when the two are views of one picture.
//   FadingOut    ...or, when they are different pictures, the one on screen dims to black,
//   FadingIn     the other takes its place, and comes up.
//
// The numbers that set its feel are at the top of Wander.cpp.
class Wander {
public:
    enum class Phase { Off, Resting, Travelling, FadingOut, FadingIn };
    // What the app is to do now.
    enum class Action {
        None,
        Leave,    // the rest is over: choose where next, and call travel() or cut()
        Switch,   // the picture has gone dark: put the next one in its place
        Arrived,  // the journey is over: the view is the place's own
    };

    explicit Wander(unsigned seed = 1);

    // Begins, resting briefly at the view on screen.
    void start(double now);
    void stop();
    bool on() const { return phase_ != Phase::Off; }
    Phase phase() const { return phase_; }

    // Once a frame while on. `finished`: the picture on screen is fully drawn. `restSeconds`: how long
    // to stay once it is. `anywhere`: there is somewhere else to go.
    Action update(double now, bool finished, double restSeconds, bool anywhere);

    // In answer to Leave: a journey of this many seconds begins...
    void travel(double now, double seconds);
    // ...or the picture is to give way to another.
    void cut(double now);
    // Neither: stay a while longer and ask again.
    void stay(double now);

    // While travelling: how many seconds of the journey are gone, and how long it is in all.
    double travelled(double now) const;
    double journeySeconds() const { return seconds_; }
    // How dark the picture is to be drawn, from 0 (as it is) to 1 (black).
    double veil(double now) const;

    // Which of `count` places to go to next: every one once, in a shuffled order, before any comes
    // round again, and never the same one twice running. -1 if there are none.
    int next(int count);

private:
    Phase phase_ = Phase::Off;
    double began_ = 0.0;      // when this phase began
    double finishedAt_ = -1;  // when the picture was first seen finished in this rest; -1: not yet
    bool first_ = false;      // this rest is the one it began with
    double seconds_ = 0.0;    // how long the journey under way takes
    std::mt19937 random_;
    std::vector<int> bag_;  // places still to come this time round, the next one last
    int last_ = -1;
};

// The settings to arrive at a place with, at the end of a journey there: `settings` (the place's
// own, as the app has made them up), except that a picture that moves by itself keeps its clock
// as it now stands. It was given the place's clock when the journey began and has been running
// since: put back, it would jump. (Its clock is whatever Module::later moves on.)
std::map<std::string, double> arrivalSettings(const uc::Module& module, const uc::Scene& current, const uc::Scene& place,
                                              std::map<std::string, double> settings);
