#include "Wander.h"

#include "doctest.h"

#include <set>
#include <vector>

using Action = Wander::Action;
using Phase = Wander::Phase;

TEST_CASE("wander: sets off soon after it is switched on, then rests properly at each place") {
    Wander wander;
    CHECK(!wander.on());
    CHECK(wander.update(0.0, true, 10.0, true) == Action::None);
    wander.start(100.0);
    CHECK(wander.on());
    CHECK(wander.phase() == Phase::Resting);
    CHECK(wander.update(100.5, false, 10.0, true) == Action::None);
    CHECK(wander.update(101.6, false, 10.0, true) == Action::Leave);  // the first rest is short, finished or not

    wander.travel(102.0, 30.0);
    CHECK(wander.phase() == Phase::Travelling);
    CHECK(wander.journeySeconds() == 30.0);
    CHECK(wander.travelled(112.0) == doctest::Approx(10.0));
    CHECK(wander.update(131.9, false, 10.0, true) == Action::None);
    CHECK(wander.update(132.0, false, 10.0, true) == Action::Arrived);
    CHECK(wander.phase() == Phase::Resting);

    // The rest is counted from when the picture is finished, not from arriving.
    CHECK(wander.update(150.0, false, 10.0, true) == Action::None);
    CHECK(wander.update(151.0, true, 10.0, true) == Action::None);
    CHECK(wander.update(160.9, true, 10.0, true) == Action::None);
    CHECK(wander.update(161.0, true, 10.0, true) == Action::Leave);
    // Asked to stay, it rests afresh.
    wander.stay(161.0);
    CHECK(wander.update(165.0, true, 10.0, true) == Action::None);
    CHECK(wander.update(175.1, true, 10.0, true) == Action::Leave);
}

TEST_CASE("wander: a picture that never finishes is left in the end, and with nowhere to go it stays") {
    Wander wander;
    wander.start(0.0);
    wander.stay(0.0);  // (past the short first rest)
    CHECK(wander.update(60.0, false, 10.0, true) == Action::None);
    CHECK(wander.update(90.0, false, 10.0, true) == Action::Leave);
    wander.stay(90.0);
    CHECK(wander.update(1000.0, true, 10.0, false) == Action::None);
    CHECK(wander.update(2000.0, true, 10.0, false) == Action::None);
    CHECK(wander.phase() == Phase::Resting);
    wander.stop();
    CHECK(!wander.on());
    CHECK(wander.update(3000.0, true, 10.0, true) == Action::None);
}

TEST_CASE("wander: one picture gives way to another through black") {
    Wander wander;
    wander.start(0.0);
    CHECK(wander.veil(1.0) == 0.0);
    wander.cut(10.0);
    CHECK(wander.phase() == Phase::FadingOut);
    CHECK(wander.veil(10.0) == 0.0);
    CHECK(wander.veil(10.8) == doctest::Approx(0.5));
    CHECK(wander.update(11.0, true, 10.0, true) == Action::None);
    CHECK(wander.update(11.7, true, 10.0, true) == Action::Switch);  // dark: now is the moment
    CHECK(wander.phase() == Phase::FadingIn);
    CHECK(wander.veil(11.7) == doctest::Approx(1.0));
    CHECK(wander.veil(12.5) == doctest::Approx(0.5));
    CHECK(wander.update(12.5, false, 10.0, true) == Action::None);
    CHECK(wander.phase() == Phase::FadingIn);
    CHECK(wander.update(13.4, false, 10.0, true) == Action::None);
    CHECK(wander.phase() == Phase::Resting);
    CHECK(wander.veil(13.4) == 0.0);
    // The veil only ever goes one way in each half.
    Wander again;
    again.start(0.0);
    again.cut(0.0);
    double before = 0.0;
    for (double t = 0.0; t < 1.6; t += 0.05) {
        CHECK(again.veil(t) >= before);
        before = again.veil(t);
    }
}

TEST_CASE("wander: every place comes round once before any comes again, and none twice running") {
    Wander wander(7);
    CHECK(wander.next(0) == -1);
    CHECK(wander.next(1) == 0);
    CHECK(wander.next(1) == 0);  // with one place there is nothing else to choose

    int last = -1;
    for (int round = 0; round < 50; ++round) {
        std::set<int> seen;
        for (int i = 0; i < 6; ++i) {
            const int place = wander.next(6);
            CHECK(place >= 0);
            CHECK(place < 6);
            CHECK(place != last);
            last = place;
            seen.insert(place);
        }
        if (round > 0) CHECK(seen.size() == 6);  // (the first round began with what was left of the one-place bag)
    }
    // Fewer places than before: nothing out of range is ever handed out.
    for (int i = 0; i < 20; ++i) CHECK(wander.next(3) < 3);

    // Two runs from different seeds do not take the same road.
    Wander one(1), two(2);
    std::vector<int> a, b;
    for (int i = 0; i < 24; ++i) {
        a.push_back(one.next(12));
        b.push_back(two.next(12));
    }
    CHECK(a != b);
}

TEST_CASE("wander: a picture that moves by itself is not put back on arriving") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* universes = registry.find("universes");
    uc::Module* mandelbrot = registry.find("mandelbrot");
    REQUIRE(universes != nullptr);
    REQUIRE(mandelbrot != nullptr);

    // The place has a world at generation 60. The journey there began with that, and the world
    // has run on to 185 meanwhile: it arrives at 185, with the place's other settings.
    uc::Scene place = universes->defaultScene();
    place.params["generation"] = 60.0;
    place.params["speed"] = 4.0;
    uc::Scene current = place;
    current.params["generation"] = 185.5;
    current.params["speed"] = 12.0;
    std::map<std::string, double> settings = arrivalSettings(*universes, current, place, place.params);
    CHECK(settings["generation"] == 185.5);
    CHECK(settings["speed"] == 4.0);
    // A paused world has no clock running: it arrives as the place has it.
    place.params["running"] = 0.0;
    current.params["running"] = 0.0;
    settings = arrivalSettings(*universes, current, place, place.params);
    CHECK(settings["generation"] == 60.0);
    // A picture that does not move by itself arrives with the place's settings, untouched.
    uc::Scene set = mandelbrot->defaultScene();
    uc::Scene other = set;
    other.params["iterations"] = 777.0;
    CHECK(arrivalSettings(*mandelbrot, other, set, set.params) == set.params);
}
