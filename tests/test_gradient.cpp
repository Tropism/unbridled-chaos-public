// Colours of the user's own: the sums behind the gradient editor.
#include "doctest.h"

#include "kit/Palette.h"

#include <cmath>
#include <cstdlib>

using Stop = uc::Palette::Stop;

TEST_CASE("gradient: a palette's colour at a place is what its row shows there") {
    for (const uc::Palette& palette : uc::palettes()) {
        CAPTURE(palette.name);
        const int width = 64;
        const std::vector<uint8_t> row = palette.row(width);
        for (int x = 0; x < width; ++x) {
            const Stop colour = palette.colourAt((x + 0.5) / width);
            CHECK(colour.red == row[static_cast<size_t>(x) * 4]);
            CHECK(colour.green == row[static_cast<size_t>(x) * 4 + 1]);
            CHECK(colour.blue == row[static_cast<size_t>(x) * 4 + 2]);
        }
        // At a stop the colour is the stop's own, and the loop comes round.
        for (const Stop& stop : palette.stops) {
            const Stop there = palette.colourAt(stop.at);
            CHECK(there.red == stop.red);
            CHECK(there.green == stop.green);
            CHECK(there.blue == stop.blue);
        }
        const Stop once = palette.colourAt(0.3), twice = palette.colourAt(1.3), before = palette.colourAt(-0.7);
        CHECK(once.red == twice.red);
        CHECK(once.blue == before.blue);
    }
    // A palette with nothing in it has a colour all the same (black), and one with one stop is that colour throughout.
    uc::Palette none;
    CHECK(none.colourAt(0.5).red == 0);
    uc::Palette one;
    one.stops = {{0.4, 9, 8, 7}};
    CHECK(one.colourAt(0.9).red == 9);
    CHECK(one.colourAt(0.1).blue == 7);
}

TEST_CASE("gradient: stops are put in order, in range and within the limit") {
    const std::vector<Stop> tidy =
        uc::tidiedStops({{0.75, 1, 0, 0}, {1.25, 2, 0, 0}, {-0.5, 3, 0, 0}, {0.25, 4, 0, 0}, {std::nan(""), 5, 0, 0}});
    REQUIRE(tidy.size() == 5);
    CHECK(tidy[0].red == 5);  // not a number: the start
    CHECK(tidy[0].at == 0.0);
    CHECK(tidy[1].red == 2);  // 1.25 is 0.25, and came before the other stop at 0.25
    CHECK(tidy[2].red == 4);
    CHECK(tidy[3].red == 3);  // -0.5 is 0.5
    CHECK(tidy[3].at == 0.5);
    CHECK(tidy[4].red == 1);
    for (const Stop& stop : tidy) CHECK((stop.at >= 0.0 && stop.at < 1.0));
    CHECK(uc::tidiedStops(tidy) == tidy);  // nothing more to do the second time

    std::vector<Stop> many(100);
    for (size_t i = 0; i < many.size(); ++i) many[i].at = static_cast<double>(i) / 100.0;
    CHECK(uc::tidiedStops(many).size() == uc::ColourSettings::kMostStops);
    CHECK(uc::tidiedStops({}).empty());
}

TEST_CASE("gradient: reversed, the same colours run the other way") {
    for (const uc::Palette& palette : uc::palettes()) {
        CAPTURE(palette.name);
        uc::Palette mirrored;
        mirrored.stops = uc::reversedStops(palette.stops);
        REQUIRE(mirrored.stops.size() == palette.stops.size());
        for (int i = 1; i < 40; ++i) {
            const double t = i / 40.0;
            const Stop a = palette.colourAt(t), b = mirrored.colourAt(1.0 - t);
            CAPTURE(t);
            CHECK(std::abs(a.red - b.red) <= 1);
            CHECK(std::abs(a.green - b.green) <= 1);
            CHECK(std::abs(a.blue - b.blue) <= 1);
        }
        // Twice is back where it began (to the last digit or so of each place).
        const std::vector<Stop> twice = uc::reversedStops(mirrored.stops);
        REQUIRE(twice.size() == palette.stops.size());
        for (size_t i = 0; i < twice.size(); ++i) {
            CHECK(twice[i].at == doctest::Approx(palette.stops[i].at));
            CHECK(twice[i].red == palette.stops[i].red);
        }
    }
}

TEST_CASE("gradient: spaced evenly, the colours keep their order") {
    const std::vector<Stop> even = uc::evenlySpaced({{0.9, 3, 0, 0}, {0.1, 1, 0, 0}, {0.12, 2, 0, 0}, {0.95, 4, 0, 0}});
    REQUIRE(even.size() == 4);
    for (size_t i = 0; i < even.size(); ++i) {
        CHECK(static_cast<size_t>(even[i].red) == i + 1);
        CHECK(even[i].at == i / 4.0);
    }
    CHECK(uc::evenlySpaced({}).empty());
}

TEST_CASE("gradient: a stop as text, and back") {
    const Stop stop{1.0 / 3.0, 255, 128, 0};
    CHECK(uc::stopText({0.25, 255, 136, 0}) == "0.25 #ff8800");
    Stop back;
    REQUIRE(uc::stopFromText(uc::stopText(stop), back));
    CHECK(back == stop);  // every digit of the place
    REQUIRE(uc::stopFromText("0 #000000", back));
    CHECK(back == Stop{0.0, 0, 0, 0});
    REQUIRE(uc::stopFromText("0.5#ABCDEF", back));
    CHECK(back == Stop{0.5, 0xAB, 0xCD, 0xEF});
    for (const char* bad : {"", "#ff8800", "0.5", "0.5 ff8800", "0.5 #ff880", "0.5 #ff88000", "0.5 #gg8800", "half #ff8800",
                            "0.5 x #ff8800", "inf #ff8800", "nan #ff8800"}) {
        CAPTURE(bad);
        CHECK_FALSE(uc::stopFromText(bad, back));
    }
}

TEST_CASE("gradient: which palette a scene's colours ask for") {
    uc::ColourSettings colour;
    CHECK(uc::paletteFor(colour).name == uc::defaultPalette().name);
    CHECK(uc::paletteKey(colour) == uc::defaultPalette().name);
    colour.palette = "Ember";
    CHECK(uc::paletteFor(colour).stops == uc::findPalette("Ember").stops);
    CHECK(uc::paletteKey(colour) == "Ember");

    // With stops of its own, the name is only a name, even a built-in palette's.
    colour.stops = {{0.5, 1, 2, 3}, {0.0, 4, 5, 6}};
    const uc::Palette own = uc::paletteFor(colour);
    CHECK(own.name == "Ember");
    REQUIRE(own.stops.size() == 2);
    CHECK(own.stops[0].red == 4);  // in order
    const std::string key = uc::paletteKey(colour);
    CHECK(key != "Ember");
    // The key follows the colours, not the name or the order the stops were given in.
    uc::ColourSettings other = colour;
    other.palette = "Something else";
    std::swap(other.stops[0], other.stops[1]);
    CHECK(uc::paletteKey(other) == key);
    other.stops[0].blue = 200;
    CHECK(uc::paletteKey(other) != key);
    other = colour;
    other.stops[1].at = 0.01;
    CHECK(uc::paletteKey(other) != key);
    colour.palette.clear();
    CHECK(!uc::paletteFor(colour).name.empty());

    // Settings are the same only if their stops are; tidying puts the stops right too.
    uc::ColourSettings a, b;
    a.stops = {{0.0, 1, 1, 1}, {0.5, 2, 2, 2}};
    b.stops = a.stops;
    CHECK(a == b);
    b.stops[1].green = 3;
    CHECK(a != b);
    b.stops = {{1.5, 2, 2, 2}, {0.0, 1, 1, 1}};
    CHECK(uc::tidied(b) == a);
}

TEST_CASE("gradient: every built-in palette's stops are tidy already") {
    // The editor takes a palette's stops afresh whenever tidying its own list gives something else:
    // a built-in palette that tidying changed would be taken afresh every frame.
    for (const uc::Palette& palette : uc::palettes()) {
        CAPTURE(palette.name);
        CHECK(uc::tidiedStops(palette.stops) == palette.stops);
    }
}

TEST_CASE("gradient: a stop written at exactly 1 is the far end, not the start") {
    const std::vector<uc::Palette::Stop> tidy = uc::tidiedStops({{0.0, 0, 0, 0}, {1.0, 255, 255, 255}});
    REQUIRE(tidy.size() == 2);
    CHECK(tidy[0].at == 0.0);
    CHECK(tidy[1].at > 0.999);
    CHECK(tidy[1].at < 1.0);
    CHECK(tidy[1].red == 255);
    CHECK(uc::tidiedStops(tidy) == tidy);
    uc::Palette::Stop read;
    REQUIRE(uc::stopFromText(uc::stopText(tidy[1]), read));
    CHECK(read == tidy[1]);
}

TEST_CASE("colours: part of the way from one set to another") {
    uc::ColourSettings ember, glacier;
    ember.palette = "Ember";
    ember.offset = 0.9;
    ember.stretch = 0.2;
    ember.smoothness = 1.0;
    glacier.palette = "Glacier";
    glacier.offset = 0.1;
    glacier.stretch = 3.2;
    glacier.smoothness = 0.0;
    glacier.cycle = 0.05;

    // The two ends are the two sets, exactly: nothing of the mixing is left in them.
    CHECK(uc::blended(ember, glacier, 0.0) == ember);
    CHECK(uc::blended(ember, glacier, -1.0) == ember);
    CHECK(uc::blended(ember, glacier, 1.0) == glacier);
    CHECK(uc::blended(ember, glacier, 2.0) == glacier);

    const uc::ColourSettings half = uc::blended(ember, glacier, 0.5);
    CHECK(half.palette == "Glacier");
    CHECK(half.stops.size() == uc::ColourSettings::kMostStops);
    CHECK(half.offset == doctest::Approx(0.0));   // from 0.9 to 0.1 the short way, through the join
    CHECK(half.stretch == doctest::Approx(0.8));  // by equal proportions: four times, and four times again
    CHECK(half.smoothness == doctest::Approx(0.5));
    CHECK(half.cycle == 0.05);
    // Each colour is half way between the two palettes' colours at its place.
    const uc::Palette a = uc::paletteFor(ember), b = uc::paletteFor(glacier), mixed = uc::paletteFor(half);
    for (double at : {0.0, 0.25, 0.5, 0.75}) {
        const uc::Palette::Stop p = a.colourAt(at), q = b.colourAt(at), m = mixed.colourAt(at);
        CHECK(std::abs(m.red - (p.red + q.red) / 2) <= 1);
        CHECK(std::abs(m.green - (p.green + q.green) / 2) <= 1);
        CHECK(std::abs(m.blue - (p.blue + q.blue) / 2) <= 1);
    }
    // Close to either end, the mixture looks like that end everywhere round the loop.
    const uc::Palette nearly = uc::paletteFor(uc::blended(ember, glacier, 0.999));
    for (int i = 0; i < 200; ++i) {
        const uc::Palette::Stop m = nearly.colourAt(i / 200.0), q = b.colourAt(i / 200.0);
        CHECK(std::abs(m.red - q.red) <= 6);
        CHECK(std::abs(m.green - q.green) <= 6);
        CHECK(std::abs(m.blue - q.blue) <= 6);
    }

    // Two sets with the same palette keep it as it is: only the numbers move.
    uc::ColourSettings wide = ember;
    wide.stretch = 0.8;
    const uc::ColourSettings between = uc::blended(ember, wide, 0.5);
    CHECK(between.stops.empty());
    CHECK(between.palette == "Ember");
    CHECK(between.stretch == doctest::Approx(0.4));
}
