#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace uc {

// A band of colours that repeats: colour stops placed round a loop, blended smoothly between.
struct Palette {
    struct Stop {
        double at = 0.0;  // where on the loop, 0 up to (not including) 1
        uint8_t red = 0, green = 0, blue = 0;
    };
    std::string name;         // shown in the palette list and written into scenes. Never changes.
    std::vector<Stop> stops;  // in order of `at`

    // The loop as a row of `width` pixels, 4 bytes each (red, green, blue, alpha), ready to be a texture.
    std::vector<uint8_t> row(int width) const;
    // The colour at one place on the loop (any number: 1.25 is 0.25).
    Stop colourAt(double at) const;
};
bool operator==(const Palette::Stop& a, const Palette::Stop& b);
inline bool operator!=(const Palette::Stop& a, const Palette::Stop& b) {
    return !(a == b);
}

// The built-in palettes, in the order they are listed. The first is the one new scenes use.
const std::vector<Palette>& palettes();
const Palette& defaultPalette();
// The palette of this name; the default palette if there is none (a scene from a newer version, say).
const Palette& findPalette(std::string_view name);

// How a picture is coloured: which palette, and how it is laid over the fractal's numbers. Part of a
// scene, so a bookmark brings its colours back with it. Changing any of it never redraws the fractal
// itself, only the colouring.
struct ColourSettings {
    std::string palette;  // a Palette::name. Empty means the default palette.
    // Colours of the user's own making (the gradient editor's): the palette's stops, in order. Empty
    // means the built-in palette that `palette` names; with stops, `palette` is only what they are called.
    std::vector<Palette::Stop> stops;
    double offset = 0.0;      // slides the colours along: 1 is a whole loop of the palette
    double stretch = 1.0;     // above 1 spreads the colours wider apart, below 1 packs them closer
    double smoothness = 1.0;  // 1: colours blend into each other. 0: one flat colour per step, in bands.
    double cycle = 0.0;       // the colours travel by themselves, this many loops a second (0: still)
    // Relief: above 0, a picture that is a number for every pixel (Module::canBeLit) is lit from
    // one side as if the numbers were heights, this strongly (1 at most). The light comes from
    // `light` degrees round the picture (0 is its right-hand side, 90 its top) and stands
    // `lightHeight` degrees above it.
    double relief = 0.0;
    double light = 135.0;
    double lightHeight = 40.0;

    static constexpr double kNarrowest = 0.05, kWidest = 20.0;          // the range of stretch
    static constexpr double kFastest = 2.0;                             // the range of cycle, either way
    static constexpr size_t kMostStops = 32;                            // as many colours as a palette of the user's may have
    static constexpr double kOrdinaryRelief = 0.6;                      // how strongly a picture is lit when it is first lit
    static constexpr double kLowestLight = 10.0, kHighestLight = 85.0;  // the range of lightHeight
};
bool operator==(const ColourSettings& a, const ColourSettings& b);
inline bool operator!=(const ColourSettings& a, const ColourSettings& b) {
    return !(a == b);
}
// The same settings with every number brought into its range (what a scene file holds can be anything).
ColourSettings tidied(const ColourSettings& colour);

// Colours part of the way from one set to another, for a picture that changes its colours gradually:
// 0 gives `from` and 1 gives `to`, exactly. In between the two palettes are mixed place for place
// (as colours of its own, called what `to`'s are called), the offset goes the short way round the
// loop, and the stretch changes by equal proportions. The cycling is `to`'s throughout.
ColourSettings blended(const ColourSettings& from, const ColourSettings& to, double part);

// The palette these settings ask for: the user's own stops if there are any, else the built-in
// palette of that name (the default one if there is none of that name).
Palette paletteFor(const ColourSettings& colour);
// Text that is the same for the same colours and differs otherwise: what to remember a palette's
// texture by, so that it is made again only when the colours change.
std::string paletteKey(const ColourSettings& colour);

// ---- Stops of the user's own (the gradient editor's sums) ----

// Stops as a palette holds them: each place from 0 up to (not including) 1, in order of place (stops
// at the same place keep the order they came in), and no more than ColourSettings::kMostStops.
std::vector<Palette::Stop> tidiedStops(std::vector<Palette::Stop> stops);
// The same colours running the other way round the loop.
std::vector<Palette::Stop> reversedStops(const std::vector<Palette::Stop>& stops);
// The same colours in the same order, spread at equal distances round the loop from 0.
std::vector<Palette::Stop> evenlySpaced(std::vector<Palette::Stop> stops);
// A stop as a scene file holds it, "0.25 #ff8800" (place, then red, green and blue in hexadecimal),
// and back again. False if the text is not like that.
std::string stopText(const Palette::Stop& stop);
bool stopFromText(const std::string& text, Palette::Stop& stop);

}  // namespace uc
