#include "kit/Palette.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace uc {

namespace {

uint8_t toByte(double value) {
    return static_cast<uint8_t>(std::lround(value < 0.0 ? 0.0 : value > 255.0 ? 255.0 : value));
}

// The slope a smooth curve should have at a stop, given the straight-line slopes into it (`before`,
// over a gap of `gapBefore`) and out of it (`after`, over `gapAfter`). Where the colour turns round at
// the stop the slope is 0, and otherwise it is held between the two, so the curve never swings past
// the stops' own values (the Fritsch-Carlson rule for a monotone cubic).
double slopeAt(double before, double gapBefore, double after, double gapAfter) {
    if (before * after <= 0.0) return 0.0;
    const double w1 = 2.0 * gapAfter + gapBefore, w2 = gapAfter + 2.0 * gapBefore;
    return (w1 + w2) / (w1 / before + w2 / after);
}

}  // namespace

Palette::Stop Palette::colourAt(double place) const {
    Stop colour;
    const int n = static_cast<int>(stops.size());
    if (n == 0) return colour;
    const double t = std::isfinite(place) ? place - std::floor(place) : 0.0;
    colour.at = t;
    auto stop = [&](int i) -> const Stop& { return stops[static_cast<size_t>(((i % n) + n) % n)]; };
    // A stop's position, unwrapped so that stop n is stop 0 one loop later.
    auto at = [&](int i) { return stop(i).at + std::floor(static_cast<double>(i) / n); };
    auto channel = [](const Stop& s, int c) { return static_cast<double>(c == 0 ? s.red : c == 1 ? s.green : s.blue); };
    // The straight-line slope of channel c from stop i to the next.
    auto rise = [&](int i, int c) {
        const double gap = at(i + 1) - at(i);
        return gap > 0.0 ? (channel(stop(i + 1), c) - channel(stop(i), c)) / gap : 0.0;
    };
    // The pair of stops t lies between: the last stop at or before it, and the next (wrapping round).
    int i = n - 1;
    while (i >= 0 && stops[static_cast<size_t>(i)].at > t) --i;  // -1 means "before the first stop"
    const double gap = at(i + 1) - at(i);
    const double f = gap > 0.0 ? (t - at(i)) / gap : 0.0;
    // A smooth curve through the stops: level and slope both carry across each stop, so the colours
    // have no creases there, and between two stops each channel moves one way only.
    const double f2 = f * f, f3 = f2 * f;
    const double h00 = 2.0 * f3 - 3.0 * f2 + 1.0, h10 = f3 - 2.0 * f2 + f, h01 = -2.0 * f3 + 3.0 * f2, h11 = f3 - f2;
    uint8_t* const out[3] = {&colour.red, &colour.green, &colour.blue};
    for (int c = 0; c < 3; ++c) {
        const double m0 = slopeAt(rise(i - 1, c), at(i) - at(i - 1), rise(i, c), gap);
        const double m1 = slopeAt(rise(i, c), gap, rise(i + 1, c), at(i + 2) - at(i + 1));
        *out[c] = toByte(h00 * channel(stop(i), c) + h10 * gap * m0 + h01 * channel(stop(i + 1), c) + h11 * gap * m1);
    }
    return colour;
}

std::vector<uint8_t> Palette::row(int width) const {
    std::vector<uint8_t> pixels(static_cast<size_t>(width > 0 ? width : 0) * 4, 255);
    if (stops.empty() || width <= 0) return pixels;
    for (int x = 0; x < width; ++x) {
        const Stop colour = colourAt((x + 0.5) / width);
        uint8_t* p = &pixels[static_cast<size_t>(x) * 4];
        p[0] = colour.red;
        p[1] = colour.green;
        p[2] = colour.blue;
    }
    return pixels;
}

bool operator==(const Palette::Stop& a, const Palette::Stop& b) {
    return a.at == b.at && a.red == b.red && a.green == b.green && a.blue == b.blue;
}

const std::vector<Palette>& palettes() {
    // Each is a loop: after the last stop the colours run back round to the first.
    static const std::vector<Palette> all{
        {"Deep blue to amber", {{0.0, 0, 7, 100}, {0.16, 32, 107, 203}, {0.42, 237, 255, 255}, {0.6425, 255, 170, 0}, {0.8575, 0, 2, 0}}},
        {"Ember", {{0.0, 12, 0, 0}, {0.25, 150, 12, 0}, {0.5, 255, 120, 0}, {0.7, 255, 228, 120}, {0.85, 255, 255, 245}}},
        {"Glacier", {{0.0, 4, 12, 40}, {0.3, 20, 90, 160}, {0.55, 120, 210, 230}, {0.75, 240, 250, 255}, {0.9, 90, 120, 190}}},
        {"Moss and gold", {{0.0, 8, 20, 12}, {0.3, 40, 110, 60}, {0.55, 170, 200, 90}, {0.75, 250, 225, 140}, {0.9, 120, 70, 30}}},
        {"Dusk", {{0.0, 15, 10, 45}, {0.25, 90, 30, 110}, {0.5, 220, 80, 100}, {0.7, 255, 170, 90}, {0.85, 255, 235, 190}}},
        {"Lagoon", {{0.0, 0, 20, 30}, {0.3, 0, 110, 120}, {0.55, 90, 220, 180}, {0.75, 245, 250, 210}, {0.9, 230, 130, 90}}},
        {"Autumn", {{0.0, 30, 10, 5}, {0.25, 140, 30, 10}, {0.5, 230, 120, 20}, {0.7, 250, 210, 90}, {0.88, 90, 110, 40}}},
        {"Copper", {{0.0, 10, 5, 0}, {0.35, 150, 75, 40}, {0.6, 240, 170, 110}, {0.8, 255, 240, 220}, {0.92, 60, 90, 100}}},
        {"Electric", {{0.0, 5, 0, 30}, {0.2, 60, 0, 200}, {0.4, 0, 180, 255}, {0.6, 240, 255, 255}, {0.8, 255, 0, 160}}},
        {"Spectrum",
         {{0.0, 255, 0, 0},
          {1.0 / 6.0, 255, 255, 0},
          {2.0 / 6.0, 0, 255, 0},
          {3.0 / 6.0, 0, 255, 255},
          {4.0 / 6.0, 0, 0, 255},
          {5.0 / 6.0, 255, 0, 255}}},
        {"Ink", {{0.0, 0, 0, 0}, {0.5, 255, 255, 255}}},
        // For made-up land (the fractal forgeries, which put the shore at the loop's start): up from
        // the shore through sand, green, rock and snow in the first half, and down from it through
        // shallows to the deep in the second.
        {"Atlas",
         {{0.0, 214, 200, 150},
          {0.025, 104, 152, 74},
          {0.13, 44, 104, 54},
          {0.23, 112, 108, 72},
          {0.32, 122, 106, 96},
          {0.39, 152, 150, 150},
          {0.44, 244, 247, 250},
          {0.5, 255, 255, 255},
          {0.505, 4, 10, 40},
          {0.75, 10, 42, 112},
          {0.93, 30, 98, 172},
          {0.985, 92, 172, 202},
          {0.999, 134, 204, 212}}},
        {"Paper", {{0.0, 250, 246, 235}, {0.5, 40, 45, 60}}},
    };
    return all;
}

const Palette& defaultPalette() {
    return palettes().front();
}

const Palette& findPalette(std::string_view name) {
    for (const Palette& palette : palettes())
        if (palette.name == name) return palette;
    return defaultPalette();
}

bool operator==(const ColourSettings& a, const ColourSettings& b) {
    // No name means the default palette, so the two are the same setting.
    const std::string& first = a.palette.empty() ? defaultPalette().name : a.palette;
    const std::string& second = b.palette.empty() ? defaultPalette().name : b.palette;
    return first == second && a.stops == b.stops && a.offset == b.offset && a.stretch == b.stretch && a.smoothness == b.smoothness &&
           a.cycle == b.cycle && a.relief == b.relief && a.light == b.light && a.lightHeight == b.lightHeight;
}

ColourSettings blended(const ColourSettings& from, const ColourSettings& to, double part) {
    if (!(part > 0.0)) return from;
    if (!(part < 1.0)) return to;
    const ColourSettings a = tidied(from), b = tidied(to);
    ColourSettings mixed = b;
    const Palette first = paletteFor(a), second = paletteFor(b);
    if (first.stops != second.stops) {
        // As many colours as a palette may have, evenly round the loop: enough that either palette
        // comes through it looking like itself.
        const int count = static_cast<int>(ColourSettings::kMostStops);
        mixed.stops.clear();
        for (int i = 0; i < count; ++i) {
            const double at = static_cast<double>(i) / count;
            const Palette::Stop p = first.colourAt(at), q = second.colourAt(at);
            auto mix = [&](uint8_t x, uint8_t y) { return static_cast<uint8_t>(std::lround(x + (y - x) * part)); };
            mixed.stops.push_back({at, mix(p.red, q.red), mix(p.green, q.green), mix(p.blue, q.blue)});
        }
    }
    double turn = b.offset - a.offset;
    turn -= std::round(turn);  // the short way round
    mixed.offset = a.offset + turn * part;
    mixed.offset -= std::floor(mixed.offset);
    mixed.stretch = a.stretch * std::pow(b.stretch / a.stretch, part);
    mixed.smoothness = a.smoothness + (b.smoothness - a.smoothness) * part;
    // The light fades in or out, and swings the short way round. (An unlit picture has no light
    // to swing from: the light is where the lit one has it.)
    mixed.relief = a.relief + (b.relief - a.relief) * part;
    const ColourSettings& lit = a.relief > 0.0 ? a : b;
    const ColourSettings& other = b.relief > 0.0 ? b : lit;
    double round = other.light - lit.light;
    round -= 360.0 * std::round(round / 360.0);
    mixed.light = lit.light + round * (a.relief > 0.0 ? part : 0.0);
    mixed.light -= 360.0 * std::floor(mixed.light / 360.0);
    if (mixed.light >= 360.0) mixed.light = 0.0;
    mixed.lightHeight = lit.lightHeight + (other.lightHeight - lit.lightHeight) * (a.relief > 0.0 ? part : 0.0);
    return mixed;
}

ColourSettings tidied(const ColourSettings& colour) {
    // Written so that not-a-number falls to the setting's ordinary value.
    auto within = [](double value, double lowest, double highest, double otherwise) {
        if (!(value == value)) return otherwise;
        return value < lowest ? lowest : value > highest ? highest : value;
    };
    ColourSettings tidy;
    tidy.palette = colour.palette;
    tidy.stops = tidiedStops(colour.stops);
    tidy.offset = std::isfinite(colour.offset) ? colour.offset - std::floor(colour.offset) : 0.0;  // 0 up to 1
    if (tidy.offset >= 1.0) tidy.offset = 0.0;                                                     // a hair below 0 rounds up to exactly 1
    tidy.stretch = within(colour.stretch, ColourSettings::kNarrowest, ColourSettings::kWidest, 1.0);
    tidy.smoothness = within(colour.smoothness, 0.0, 1.0, 1.0);
    tidy.cycle = within(colour.cycle, -ColourSettings::kFastest, ColourSettings::kFastest, 0.0);
    tidy.relief = within(colour.relief, 0.0, 1.0, 0.0);
    tidy.light = std::isfinite(colour.light) ? colour.light - 360.0 * std::floor(colour.light / 360.0) : 135.0;  // 0 up to 360
    if (tidy.light >= 360.0) tidy.light = 0.0;
    tidy.lightHeight = within(colour.lightHeight, ColourSettings::kLowestLight, ColourSettings::kHighestLight, 40.0);
    return tidy;
}

Palette paletteFor(const ColourSettings& colour) {
    if (colour.stops.empty()) return findPalette(colour.palette);
    Palette own;
    own.name = colour.palette.empty() ? "My colours" : colour.palette;
    own.stops = tidiedStops(colour.stops);
    return own;
}

std::string paletteKey(const ColourSettings& colour) {
    if (colour.stops.empty()) return findPalette(colour.palette).name;
    std::string key = "#";  // (no built-in palette's name begins so)
    for (const Palette::Stop& stop : tidiedStops(colour.stops)) key += stopText(stop) + ";";
    return key;
}

std::vector<Palette::Stop> tidiedStops(std::vector<Palette::Stop> stops) {
    if (stops.size() > ColourSettings::kMostStops) stops.resize(ColourSettings::kMostStops);
    for (Palette::Stop& stop : stops) {
        // The palette is a loop, so a place is its part after the point. A stop written at exactly 1
        // is meant for the far end, not the start: it goes a hair before the end.
        const bool atEnd = stop.at == 1.0;
        stop.at = std::isfinite(stop.at) ? stop.at - std::floor(stop.at) : 0.0;
        if (stop.at >= 1.0) stop.at = 0.0;  // a hair below 0 rounds up to exactly 1
        if (atEnd) stop.at = std::nextafter(1.0, 0.0);
    }
    std::stable_sort(stops.begin(), stops.end(), [](const Palette::Stop& a, const Palette::Stop& b) { return a.at < b.at; });
    return stops;
}

std::vector<Palette::Stop> reversedStops(const std::vector<Palette::Stop>& stops) {
    // Mirrored about the loop's start, which is also its end: what was a quarter of the way round is
    // three quarters, and a stop at the very start stays there.
    std::vector<Palette::Stop> mirrored = tidiedStops(stops);
    for (Palette::Stop& stop : mirrored) stop.at = stop.at == 0.0 ? 0.0 : 1.0 - stop.at;
    std::reverse(mirrored.begin(), mirrored.end());  // so that stops which shared a place keep their order, mirrored
    return tidiedStops(mirrored);
}

std::vector<Palette::Stop> evenlySpaced(std::vector<Palette::Stop> stops) {
    stops = tidiedStops(stops);
    for (size_t i = 0; i < stops.size(); ++i) stops[i].at = static_cast<double>(i) / static_cast<double>(stops.size());
    return stops;
}

std::string stopText(const Palette::Stop& stop) {
    char text[64];
    std::snprintf(text, sizeof text, "%.17g #%02x%02x%02x", stop.at, static_cast<unsigned>(stop.red), static_cast<unsigned>(stop.green),
                  static_cast<unsigned>(stop.blue));
    return text;
}

bool stopFromText(const std::string& text, Palette::Stop& stop) {
    const size_t hash = text.find('#');
    if (hash == std::string::npos || hash == 0 || text.size() != hash + 7) return false;
    char* end = nullptr;
    const std::string place = text.substr(0, hash);
    const double at = std::strtod(place.c_str(), &end);
    if (end == place.c_str() || !std::isfinite(at)) return false;
    for (; *end; ++end)
        if (*end != ' ') return false;
    unsigned value = 0;
    for (size_t i = hash + 1; i < text.size(); ++i) {
        const char c = text[i];
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return false;
        value = value * 16 + static_cast<unsigned>(digit);
    }
    stop.at = at;
    stop.red = static_cast<uint8_t>(value >> 16);
    stop.green = static_cast<uint8_t>((value >> 8) & 0xFF);
    stop.blue = static_cast<uint8_t>(value & 0xFF);
    return true;
}

}  // namespace uc
