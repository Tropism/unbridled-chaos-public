#pragma once
// The sums of the fractal forgeries: one made-up surface, rough in the way land is rough.
//
// The surface is a pile of layers. Each layer is a smooth, random, rolling sheet ("noise": at every
// corner of a square grid a random slope is chosen, and the sheet is blended smoothly between them).
// The next layer down has bumps half as wide and 2^-H times as tall, and so on without end. H is the
// roughness: at 1 the small bumps die away fast and the surface is smooth; near 0 they hardly shrink
// at all and it is a mass of spikes. The surface's fractal dimension is 3 - H.
//
// The same sums are written in land.hlsl for the graphics card. The tests check one against the other.
#include "kit/Orbit.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace uc::modules::forgeries {

constexpr int kMostLayers = 60;  // more than a double can tell apart
constexpr int kMostDirect = 24;  // layers the card works out in full for one picture (the size of its tables)
// A layer whose bumps are more than this many times as wide as the picture is summed up beforehand,
// on the processor, as a tilted and gently curved sheet (see windowFor).
constexpr double kWide = 128.0;
// The heights are scaled so that, whatever the roughness, they spread about 0 with this standard
// deviation or thereabouts: most of the land is within three times it of 0.
constexpr double kSpread = 0.3;
constexpr double kNoiseSpread = 0.176;    // the standard deviation of one layer's sheet (measured)
constexpr double kNoiseSpread3 = 0.1912;  // and of a layer of the globe's, which is noise in space
constexpr double kNoiseSlope = 0.72;      // the usual steepness of one layer's sheet, per grid square (measured)

// The finest layer worth drawing has bumps this many pixels wide: finer ones only add speckle.
constexpr double kFinestBump = 2.5;
// How many layers a picture can show, where a pixel is `pixel` of the widest layer's grid squares wide.
inline int layersShown(double pixel, int most) {
    const double finest = std::floor(std::log2(1.0 / (kFinestBump * std::max(pixel, 1e-300)))) + 1.0;
    return finest >= 1.0 ? (finest <= most ? static_cast<int>(finest) : most) : 1;
}

// ---- Random numbers that are the same every time ----

// Scrambles a whole number thoroughly ("lowbias32", Chris Wellons).
inline uint32_t mixed(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

// Which world, how rough, and how many layers deep.
struct World {
    uint32_t seed = 1;
    double roughness = 0.85;  // H, above 0 and at most 1
    int layers = 12;
};

// What tells layer `layer` of world `seed` apart from every other.
inline uint32_t saltOf(uint32_t seed, int layer) {
    return mixed(seed * 0x9E3779B9U + static_cast<uint32_t>(layer) * 0x85EBCA6BU + 0x01234567U);
}
// Each layer's grid is slid by its own random part of a square, so that no place is a grid corner of
// every layer at once (the sheets are all 0 at their corners, and the pile would be pinched there).
inline double shiftX(uint32_t salt) {
    return (mixed(salt ^ 0xA511E9B3U) >> 8) / 16777216.0;
}
inline double shiftY(uint32_t salt) {
    return (mixed(salt ^ 0x63D83595U) >> 8) / 16777216.0;
}
inline double shiftZ(uint32_t salt) {
    return (mixed(salt ^ 0x2545F491U) >> 8) / 16777216.0;
}

// How tall layer `layer`'s bumps are.
inline double amplitudeOf(const World& world, int layer) {
    // The spreads of the layers add as squares: 1 + 4^-H + 16^-H + ... = 1 / (1 - 4^-H).
    const double whole = std::sqrt(1.0 - std::pow(4.0, -world.roughness));
    return kSpread / kNoiseSpread * whole * std::pow(2.0, -world.roughness * layer);
}

// ---- One layer's sheet ----

struct Slope2 {
    double x = 0.0, y = 0.0;
};
// The slope chosen at a grid corner: each part somewhere from -1 to 1.
inline Slope2 slopeAt(uint32_t ix, uint32_t iy, uint32_t salt) {
    const uint32_t h = mixed(ix ^ mixed(iy ^ salt));
    return {(h & 0xFFFFU) / 32767.5 - 1.0, (h >> 16) / 32767.5 - 1.0};
}

// The blend between one corner and the next: level at both, and its slope and curvature 0 there, so
// that the sheet has no creases.
inline double fade(double t) {
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}
inline double fadeSlope(double t) {
    return 30.0 * t * t * (t - 1.0) * (t - 1.0);
}
inline double fadeCurve(double t) {
    return 60.0 * t * (t - 1.0) * (2.0 * t - 1.0);
}

// A sheet's height at a place, with its slopes and curvatures there.
struct Bump {
    double value = 0.0;
    double dx = 0.0, dy = 0.0;
    double dxx = 0.0, dxy = 0.0, dyy = 0.0;
};
// The sheet in the grid square whose lower corner is (ix, iy), at (fx, fy) of the way across it.
inline Bump bumpAt(uint32_t ix, uint32_t iy, double fx, double fy, uint32_t salt) {
    const Slope2 g00 = slopeAt(ix, iy, salt), g10 = slopeAt(ix + 1U, iy, salt);
    const Slope2 g01 = slopeAt(ix, iy + 1U, salt), g11 = slopeAt(ix + 1U, iy + 1U, salt);
    // What each corner's slope alone would make the height here.
    const double n00 = g00.x * fx + g00.y * fy;
    const double n10 = g10.x * (fx - 1.0) + g10.y * fy;
    const double n01 = g01.x * fx + g01.y * (fy - 1.0);
    const double n11 = g11.x * (fx - 1.0) + g11.y * (fy - 1.0);
    const double u = fade(fx), v = fade(fy), u1 = fadeSlope(fx), v1 = fadeSlope(fy), u2 = fadeCurve(fx), v2 = fadeCurve(fy);
    const double a = n10 - n00, ax = g10.x - g00.x, ay = g10.y - g00.y;
    const double b = n01 - n00, bx = g01.x - g00.x, by = g01.y - g00.y;
    const double c = n00 - n10 - n01 + n11, cx = g00.x - g10.x - g01.x + g11.x, cy = g00.y - g10.y - g01.y + g11.y;
    Bump bump;
    bump.value = n00 + u * a + v * b + u * v * c;
    bump.dx = g00.x + u1 * a + u * ax + v * bx + u1 * v * c + u * v * cx;
    bump.dy = g00.y + u * ay + v1 * b + v * by + u * v1 * c + u * v * cy;
    bump.dxx = u2 * a + 2.0 * u1 * ax + u2 * v * c + 2.0 * u1 * v * cx;
    bump.dyy = v2 * b + 2.0 * v1 * by + u * v2 * c + 2.0 * u * v1 * cy;
    bump.dxy = u1 * ay + v1 * bx + u1 * v1 * c + u1 * v * cy + u * v1 * cx;
    return bump;
}

// Where a place of the world is on one layer's grid: which square, and how far across it.
struct Place {
    uint32_t cellX = 0, cellY = 0;  // the grid goes round after 2^32 squares, far further than anything shown
    double fracX = 0.0, fracY = 0.0;
};
inline uint32_t wrappedCell(double cell) {
    double m = std::fmod(cell, 4294967296.0);
    if (m < 0.0) m += 4294967296.0;
    return m >= 4294967296.0 ? 0U : static_cast<uint32_t>(m);
}
inline Place placeOn(int layer, uint32_t salt, double x, double y) {
    // Doubling is exact, so the place on the grid has every digit the place in the world had.
    const double gx = std::ldexp(x, layer), gy = std::ldexp(y, layer);
    double cx = std::floor(gx), cy = std::floor(gy);
    double fx = gx - cx + shiftX(salt), fy = gy - cy + shiftY(salt);
    if (fx >= 1.0) fx -= 1.0, cx += 1.0;
    if (fy >= 1.0) fy -= 1.0, cy += 1.0;
    return {wrappedCell(cx), wrappedCell(cy), fx, fy};
}

// The surface's height at a place: the first `layers` layers, each worked out in full. This is the
// plain statement of what the surface is; everything else here is a quicker way to the same number.
inline double heightAt(const World& world, double x, double y, int layers) {
    double sum = 0.0;
    for (int layer = 0; layer < layers; ++layer) {
        const uint32_t salt = saltOf(world.seed, layer);
        const Place place = placeOn(layer, salt, x, y);
        sum += amplitudeOf(world, layer) * bumpAt(place.cellX, place.cellY, place.fracX, place.fracY, salt).value;
    }
    return sum;
}

// ---- A window on the surface ----

// The surface inside one square of the world, set up so that single precision is enough however
// small the square: places are measured from the square's middle in units of its side (u, v: from
// -0.5 to 0.5 across it), and each layer's grid from the grid square the middle is in.
struct Layer {
    uint32_t cellX = 0, cellY = 0;  // the grid square the window's middle is in
    uint32_t salt = 0;
    double fracX = 0.0, fracY = 0.0;  // how far across that square the middle is
    double scale = 0.0;               // grid squares to one side of the window
    double amplitude = 0.0;
};
struct Window {
    double x = 0.0, y = 0.0;  // the middle, in the world
    double size = 1.0;        // the side
    // The layers too wide to see as bumps from here, added up: their height at the middle, and how
    // that changes across the window (slope, and curvature, per side of the window).
    double base = 0.0;
    double slopeX = 0.0, slopeY = 0.0;
    double curveXX = 0.0, curveXY = 0.0, curveYY = 0.0;
    int first = 0;  // the first layer worked out in full
    int count = 0;  // how many are
    Layer layers[kMostDirect];
};

inline Window windowFor(const World& world, double x, double y, double size, int layers) {
    Window window;
    window.x = x;
    window.y = y;
    window.size = size;
    layers = std::min(std::max(layers, 1), kMostLayers);
    const int wide = static_cast<int>(std::ceil(std::log2(1.0 / (kWide * size))));
    window.first = std::min(std::max(wide, 0), layers);
    window.count = std::min(layers - window.first, kMostDirect);
    for (int layer = 0; layer < window.first; ++layer) {
        const uint32_t salt = saltOf(world.seed, layer);
        const Place place = placeOn(layer, salt, x, y);
        const Bump bump = bumpAt(place.cellX, place.cellY, place.fracX, place.fracY, salt);
        const double amplitude = amplitudeOf(world, layer), scale = std::ldexp(size, layer);
        window.base += amplitude * bump.value;
        window.slopeX += amplitude * bump.dx * scale;
        window.slopeY += amplitude * bump.dy * scale;
        window.curveXX += amplitude * bump.dxx * scale * scale;
        window.curveXY += amplitude * bump.dxy * scale * scale;
        window.curveYY += amplitude * bump.dyy * scale * scale;
    }
    for (int i = 0; i < window.count; ++i) {
        const int layer = window.first + i;
        Layer& out = window.layers[i];
        out.salt = saltOf(world.seed, layer);
        const Place place = placeOn(layer, out.salt, x, y);
        out.cellX = place.cellX;
        out.cellY = place.cellY;
        out.fracX = place.fracX;
        out.fracY = place.fracY;
        out.scale = std::ldexp(size, layer);
        out.amplitude = amplitudeOf(world, layer);
    }
    return window;
}

// ---- Colours that suit the view ----
//
// The colours go by height above the sea. In a small piece of the surface the heights differ too
// little for colours to tell them apart, so there the fine layers (the ones whose bumps are no wider
// than the piece) count for more in the colour than they do in the height: enough that their spread
// is always kToneSpread, about what the whole surface's is. Nothing is added while the piece is wide
// enough to have that spread by itself.
constexpr double kToneSpread = 0.24;

// How far a layer counts as fine in a piece `size` across: wholly when its bumps are no wider than
// the piece, not at all when they are four times as wide, and smoothly between (so that nothing
// jumps as the view zooms).
inline double fineness(int layer, double size) {
    const double t = std::min(std::max(0.5 * (2.0 + layer + std::log2(size)), 0.0), 1.0);
    return t * t * (3.0 - 2.0 * t);
}
// How many more times the fine layers count in the colour than in the height.
inline double boostFor(const World& world, double size, int layers) {
    double fine = 0.0;
    for (int layer = 0; layer < std::min(std::max(layers, 1), kMostLayers); ++layer) {
        const double part = fineness(layer, size) * amplitudeOf(world, layer);
        fine += part * part;
    }
    const double spread = kNoiseSpread * std::sqrt(fine);
    return spread > 1e-300 ? std::max(0.0, kToneSpread / spread - 1.0) : 0.0;
}
// What a layer of a window adds to the tone for each unit of its sheet, on top of half its height.
// `size` is the piece the picture as a whole shows (a poster's tile is a smaller window on it).
inline double toneExtra(const World& world, int layer, double size, double boost) {
    return 0.5 * boost * fineness(layer, size) * amplitudeOf(world, layer);
}
constexpr double kShoreTone = 0.004;  // land's tone is never under this, nor the sea bed's over its negative

// The fine layers' extra to the tone at a place, each layer worked out in full: the plain statement,
// as heightAt is of the height.
inline double extraAt(const World& world, double x, double y, int layers, double size, double boost) {
    double sum = 0.0;
    for (int layer = 0; layer < layers; ++layer) {
        const uint32_t salt = saltOf(world.seed, layer);
        const Place place = placeOn(layer, salt, x, y);
        sum += toneExtra(world, layer, size, boost) * bumpAt(place.cellX, place.cellY, place.fracX, place.fracY, salt).value;
    }
    return sum;
}

// The wide layers' part of the height at (u, v) of the window.
inline double sheetOf(const Window& window, double u, double v) {
    return window.base + window.slopeX * u + window.slopeY * v +
           0.5 * (window.curveXX * u * u + 2.0 * window.curveXY * u * v + window.curveYY * v * v);
}
// One full layer's part.
inline double layerAt(const Layer& layer, double u, double v) {
    const double gx = layer.fracX + u * layer.scale, gy = layer.fracY + v * layer.scale;
    const double cx = std::floor(gx), cy = std::floor(gy);
    const uint32_t ix = layer.cellX + static_cast<uint32_t>(static_cast<int32_t>(cx));
    const uint32_t iy = layer.cellY + static_cast<uint32_t>(static_cast<int32_t>(cy));
    return layer.amplitude * bumpAt(ix, iy, gx - cx, gy - cy, layer.salt).value;
}
// The surface's height at (u, v) of the window, using the first `count` of its full layers.
inline double windowHeight(const Window& window, double u, double v, int count) {
    double sum = sheetOf(window, u, v);
    for (int i = 0; i < std::min(count, window.count); ++i) sum += layerAt(window.layers[i], u, v);
    return sum;
}

// The tone at (u, v) of a window: half the height above the sea, and the fine layers' extra, which
// never takes land below the shore's tone or the sea bed above it.
inline double toneAt(const World& world, const Window& window, double u, double v, int count, double sea, double size, double boost) {
    double height = sheetOf(window, u, v), extra = 0.0;
    for (int i = 0; i < std::min(count, window.count); ++i) {
        const double part = layerAt(window.layers[i], u, v);
        height += part;
        extra += toneExtra(world, window.first + i, size, boost) / window.layers[i].amplitude * part;
    }
    const double tone = 0.5 * (height - sea) + extra;
    return height >= sea ? std::max(tone, kShoreTone) : std::min(tone, -kShoreTone);
}

// ---- The globe ----

struct Slope3 {
    double x = 0.0, y = 0.0, z = 0.0;
};
inline Slope3 slope3At(uint32_t ix, uint32_t iy, uint32_t iz, uint32_t salt) {
    const uint32_t h = mixed(ix ^ mixed(iy ^ mixed(iz ^ salt)));
    return {(h & 0x7FFU) / 1023.5 - 1.0, ((h >> 11) & 0x7FFU) / 1023.5 - 1.0, (h >> 22) / 511.5 - 1.0};
}
// A layer of noise that fills space, at a place on its grid.
inline double bump3At(double gx, double gy, double gz, uint32_t salt) {
    const double cx = std::floor(gx), cy = std::floor(gy), cz = std::floor(gz);
    const double fx = gx - cx, fy = gy - cy, fz = gz - cz;
    const uint32_t ix = static_cast<uint32_t>(static_cast<int32_t>(cx)), iy = static_cast<uint32_t>(static_cast<int32_t>(cy));
    const uint32_t iz = static_cast<uint32_t>(static_cast<int32_t>(cz));
    double corner[2][2][2];
    for (uint32_t k = 0; k < 2; ++k)
        for (uint32_t j = 0; j < 2; ++j)
            for (uint32_t i = 0; i < 2; ++i) {
                const Slope3 g = slope3At(ix + i, iy + j, iz + k, salt);
                corner[k][j][i] = g.x * (fx - i) + g.y * (fy - j) + g.z * (fz - k);
            }
    const double u = fade(fx), v = fade(fy), w = fade(fz);
    const double low = corner[0][0][0] + u * (corner[0][0][1] - corner[0][0][0]);
    const double lowUp = corner[0][1][0] + u * (corner[0][1][1] - corner[0][1][0]);
    const double high = corner[1][0][0] + u * (corner[1][0][1] - corner[1][0][0]);
    const double highUp = corner[1][1][0] + u * (corner[1][1][1] - corner[1][1][0]);
    const double front = low + v * (lowUp - low), back = high + v * (highUp - high);
    return front + w * (back - front);
}
constexpr double kGlobeGrain = 1.7;  // grid squares of the widest layer to the globe's radius
constexpr int kMostGlobeLayers = 14;
// The globe's height at the place on it in direction (x, y, z) from its middle (a unit vector).
inline double globeHeight(const World& world, double x, double y, double z, int layers) {
    double sum = 0.0;
    for (int layer = 0; layer < std::min(layers, kMostGlobeLayers); ++layer) {
        const uint32_t salt = saltOf(world.seed, layer + 100);
        const double scale = std::ldexp(kGlobeGrain, layer);
        sum += amplitudeOf(world, layer) * (kNoiseSpread / kNoiseSpread3) *
               bump3At(x * scale + 8.0 * shiftX(salt), y * scale + 8.0 * shiftY(salt), z * scale + 8.0 * shiftZ(salt), salt);
    }
    return sum;
}

// ---- The landscape: a square block of the land, seen from outside ----

constexpr int kGridSide = 1024;      // the block's heights are also kept as a table of this many squares a side
constexpr double kGridFinest = 8.0;  // which holds only the layers with bumps at least this many squares wide
constexpr double kSlab = 0.06;       // how much solid ground there is under the lowest point, in block sides
constexpr double kRelief = 0.3;      // how tall the block's land is from lowest to highest, in block sides, at a Relief setting of 1
constexpr double kShading = 0.7;     // heights against widths for the map's shading, at a Relief setting of 1
constexpr int kMarchSteps = 200;

// A window on the land, stood up as a block: across it u and v run from -0.5 to 0.5, and a height h of
// the world is z = (h - level) * perHeight up from the block's own zero.
struct Land {
    Window window;
    double level = 0.0;      // the height at the block's middle: z is measured from it
    double perHeight = 1.0;  // z for each unit of the world's height
    double seaZ = 0.0;       // where the sea's surface is
    // What a z is as a tone (see paletteAt): tone = toneBase + z * tonePerZ.
    double toneBase = 0.0, tonePerZ = 0.0;
    double lowZ = 0.0, highZ = 0.0;  // the range the land keeps to (found by trying it, with room to spare)
    double bottomZ = 0.0;            // the block's underside
    int gridLayers = 0;              // how many of the window's full layers the table of heights holds
    // The land is never further above what the table says than this (but for a rare spike).
    double band = 0.0;
    double steep = 1.0;  // about how steep the steepest slopes are
};

// How much the heights are shrunk for a window of this size, where a fixed rule is wanted (the map's
// shading). Heights and widths do not shrink together on this surface: a piece a tenth as wide has
// bumps 10^-H as tall, not a tenth. So heights are scaled by size^H; pieces wider than the widest
// bumps have no more height to them however wide they are, and are scaled by their size.
inline double liftOf(double size, double roughness) {
    return std::pow(size, roughness) * std::pow(1.0 + size * size, (1.0 - roughness) / 2.0);
}

// The land of a window, with the sea at height `sea` of the world. `layers` as in windowFor. The
// heights are scaled to suit the piece: whatever its size, its land stands kRelief * relief of its
// side from lowest to highest. (Any piece of this surface, scaled so, looks like any other: that is
// what makes it a fractal.)
inline Land landFor(const World& world, double x, double y, double size, int layers, double relief, double sea) {
    Land land;
    land.window = windowFor(world, x, y, size, layers);
    const Window& window = land.window;
    // The table's layers: those with bumps at least kGridFinest squares of it wide.
    const int finest = static_cast<int>(std::floor(std::log2(kGridSide / (kGridFinest * size)))) + 1;
    land.gridLayers = std::min(std::max(finest - window.first, 0), window.count);
    // (Measured from the table's own height at the middle, so that the table is the same however
    // many finer layers are drawn on top of it.)
    land.level = windowHeight(window, 0.0, 0.0, land.gridLayers);
    // The range, by trying a grid of places.
    const int tries = 48;
    double low = 1e300, high = -1e300;
    for (int j = 0; j <= tries; ++j)
        for (int i = 0; i <= tries; ++i) {
            const double here =
                windowHeight(window, static_cast<double>(i) / tries - 0.5, static_cast<double>(j) / tries - 0.5, land.gridLayers) -
                land.level;
            low = std::min(low, here);
            high = std::max(high, here);
        }
    // (A piece with no height to it at all is left flat.)
    land.perHeight = kRelief * relief / std::max(high - low, 1e-300);
    if (!(land.perHeight < 1e300)) land.perHeight = 1.0;
    low *= land.perHeight;
    high *= land.perHeight;
    land.seaZ = (sea - land.level) * land.perHeight;
    land.toneBase = 0.5 * (land.level - sea);
    land.tonePerZ = 0.5 / land.perHeight;
    // The finer layers ride on top of the table's. Their spreads add as squares; three and a half
    // times the total is more than they come to anywhere but a few places in ten thousand.
    double finer = 0.0;
    for (int i = land.gridLayers; i < window.count; ++i) finer += window.layers[i].amplitude * window.layers[i].amplitude;
    land.band = land.perHeight * 3.5 * kNoiseSpread * std::sqrt(finer) + 1e-4;
    // How steep it gets, for choosing strides: twice the slopes' usual size. Each layer's slopes are
    // its bumps' height over their width; the layers' add as squares.
    double slopes = 0.0;
    for (int i = 0; i < window.count; ++i)
        slopes += window.layers[i].amplitude * window.layers[i].scale * window.layers[i].amplitude * window.layers[i].scale;
    land.steep = land.perHeight * (2.0 * kNoiseSlope * std::sqrt(slopes) + std::hypot(window.slopeX, window.slopeY));
    const double room = 0.15 * (high - low) + land.band + 0.01;
    land.lowZ = low - room;
    land.highZ = high + room;
    // A sea far above the land would stand as a tall block of water: it is shown just covering it.
    land.seaZ = std::min(land.seaZ, land.highZ + 0.02);
    land.highZ = std::max(land.highZ, land.seaZ + 0.002);
    land.bottomZ = land.lowZ - kSlab;
    return land;
}

// The land's height at (u, v) of the block, as z, from the first `count` full layers.
inline double landZ(const Land& land, double u, double v, int count) {
    return (windowHeight(land.window, u, v, count) - land.level) * land.perHeight;
}

// The table of heights: (kGridSide + 1) squared numbers, rows from v = -0.5 up, each row from u = -0.5.
inline std::vector<float> gridOf(const Land& land, int side = kGridSide) {
    std::vector<float> grid(static_cast<size_t>(side + 1) * (side + 1));
    for (int j = 0; j <= side; ++j)
        for (int i = 0; i <= side; ++i)
            grid[static_cast<size_t>(j) * (side + 1) + i] =
                static_cast<float>(landZ(land, static_cast<double>(i) / side - 0.5, static_cast<double>(j) / side - 0.5, land.gridLayers));
    return grid;
}
// The table's height at (u, v), blended between its four nearest numbers.
inline double gridZ(const std::vector<float>& grid, double u, double v, int side = kGridSide) {
    const double gx = std::min(std::max((u + 0.5) * side, 0.0), static_cast<double>(side));
    const double gy = std::min(std::max((v + 0.5) * side, 0.0), static_cast<double>(side));
    const int ix = std::min(static_cast<int>(gx), side - 1), iy = std::min(static_cast<int>(gy), side - 1);
    const double fx = gx - ix, fy = gy - iy;
    const size_t at = static_cast<size_t>(iy) * (side + 1) + ix;
    const double low = grid[at] + fx * (grid[at + 1] - grid[at]);
    const double high = grid[at + side + 1] + fx * (grid[at + side + 2] - grid[at + side + 1]);
    return low + fy * (high - low);
}

// What a line of sight meets.
enum class What { Nothing = 0, Land = 1, Water = 2, EarthSide = 3, WaterSide = 4 };
struct Seen {
    What what = What::Nothing;
    double t = 0.0;           // how far along the line
    double u = 0.0, v = 0.0;  // where on the block
    double z = 0.0;           // the land's own height there (under the water, for water), or the height on a cut side
};

// Follows the line from (ox, oy, oz) in direction (dx, dy, dz), a unit vector, to the first thing of
// the block it meets. `pixelAngle` is the angle between neighbouring pixels' lines: no step along the
// line is shorter than a pixel is wide there. `count` full layers are used for the land itself.
inline Seen seenAlong(const Land& land, const std::vector<float>& grid, const double origin[3], const double direction[3],
                      double pixelAngle, int count, int side = kGridSide) {
    Seen seen;
    // Where the line is inside the block.
    const double low[3] = {-0.5, -0.5, land.bottomZ}, high[3] = {0.5, 0.5, land.highZ};
    double enter = -1e300, leave = 1e300;
    int enterBy = 2;  // which pair of faces it comes in through: 0 and 1 are the sides
    bool enterLow = false;
    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(direction[axis]) < 1e-12) {
            if (origin[axis] < low[axis] || origin[axis] > high[axis]) return seen;
            continue;
        }
        const double a = (low[axis] - origin[axis]) / direction[axis], b = (high[axis] - origin[axis]) / direction[axis];
        if (std::min(a, b) > enter) {
            enter = std::min(a, b);
            enterBy = axis;
            enterLow = a < b;
        }
        leave = std::min(leave, std::max(a, b));
    }
    if (leave <= std::max(enter, 0.0)) return seen;
    auto place = [&](double t, double p[3]) {
        for (int axis = 0; axis < 3; ++axis) p[axis] = origin[axis] + direction[axis] * t;
        p[0] = std::min(std::max(p[0], -0.5), 0.5);
        p[1] = std::min(std::max(p[1], -0.5), 0.5);
    };
    double t = std::max(enter, 0.0);
    double p[3];
    place(t, p);
    // The sea is level, so where the line would come down to it is known outright: nothing is
    // looked for beyond that, and a line that skims a long way over the water costs no more steps
    // than any other.
    double last = leave;
    bool toSea = false;
    if (direction[2] < 0.0) {
        const double sea = (land.seaZ - origin[2]) / direction[2];
        if (sea < leave) {
            last = std::max(sea, t);
            toSea = true;
        }
    }
    if (enter > 0.0 && (enterBy != 2 || enterLow)) {
        // In through a side, or from underneath: below the land there it is the cut earth, and below
        // the sea the cut water.
        const double ground = landZ(land, p[0], p[1], count);
        if (enterBy == 2 || p[2] < ground || p[2] < land.seaZ) {
            seen.what = enterBy == 2 || p[2] < ground ? What::EarthSide : What::WaterSide;
            seen.t = t;
            seen.u = p[0];
            seen.v = p[1];
            seen.z = p[2];
            return seen;
        }
    }
    // Over the top of the land: step along until under it. Far above, the table says how far it is
    // safe to go; close to, the land itself is asked.
    const double level = std::sqrt(direction[0] * direction[0] + direction[1] * direction[1]);
    const double stride = 0.6 / (1.0 + land.steep * level);
    double before = t;
    // (Out of steps while still above the land, the line is skimming it: what is under the line
    // there is shown, which is as near as makes no difference.)
    bool met = true;
    for (int i = 0; i < kMarchSteps; ++i) {
        place(t, p);
        const double rough = std::max(gridZ(grid, p[0], p[1], side), land.seaZ);
        double step = 0.0;
        if (p[2] - rough > land.band) {
            step = (p[2] - rough - land.band) * stride;
        } else {
            const double surface = std::max(landZ(land, p[0], p[1], count), land.seaZ);
            if (p[2] <= surface) break;
            step = (p[2] - surface) * stride;
        }
        if (t >= last) {
            met = toSea;  // down to the sea; or out the far side, having met nothing
            break;
        }
        before = t;
        t = std::min(t + std::max(step, std::max(t * pixelAngle, 5e-4)), last);
    }
    if (!met) return seen;
    // Between the last place above and this one below, home in.
    double above = before, below = t;
    for (int i = 0; i < 8; ++i) {
        const double middle = 0.5 * (above + below);
        place(middle, p);
        if (p[2] <= std::max(landZ(land, p[0], p[1], count), land.seaZ))
            below = middle;
        else
            above = middle;
    }
    place(below, p);
    const double ground = landZ(land, p[0], p[1], count);
    seen.what = ground < land.seaZ ? What::Water : What::Land;
    seen.t = below;
    seen.u = p[0];
    seen.v = p[1];
    seen.z = ground;
    return seen;
}

// ---- How close the camera may come ----

// The landscape and the planet are looked at from outside. These are the shortest views
// (kit/Orbit.h: a view's height is the height of the picture at the middle's distance) that keep
// the camera out of them.
constexpr double kGlobeRadius = 0.5;
inline double orbitDistance(double viewHeight) {
    return viewHeight * 0.5 / std::tan(kOrbitFieldOfView * 3.14159265358979 / 360.0);
}
inline double viewAtDistance(double distance) {
    return distance * 2.0 * std::tan(kOrbitFieldOfView * 3.14159265358979 / 360.0);
}
// The planet: no nearer its middle than a fifth of its radius above the ground.
inline double closestPlanetView() {
    return viewAtDistance(1.2 * kGlobeRadius);
}
// The landscape, seen from `tilt` degrees above level, its block `half` thick above and below
// its middle (which is what the camera looks at): either higher than the block's top, or out
// beyond the block's corners.
inline double closestLandscapeView(double tilt, double half) {
    const double angle = std::min(std::max(tilt, -kSteepestTilt), kSteepestTilt) * 3.14159265358979 / 180.0;
    const double outside = 0.75 / std::cos(angle);
    const double over = angle > 1e-6 ? (half + 0.02) / std::sin(angle) : 1e300;
    return viewAtDistance(std::min(outside, over));
}

// About how thick half a block is for a Relief, before the block itself has been made: three
// tenths of its side is the land's own range, and the rest allows for the room left above and
// below and the slab under it. (A very rough land's block is thicker: see the module's shotFor.)
inline double usualHalf(double relief) {
    return 0.5 * (1.3 * kRelief * relief + 0.15);
}

// ---- Colour ----

// Where on the palette's loop a height belongs. The shore is the loop's start: land climbs from
// there through the first half of the loop, and the sea bed sinks back from its end through the
// second half. `tone` is the height above the sea, halved (so that all but the highest peaks and the
// deepest trenches fit their half); `stretch` is the colour setting. Neither half strays into the other.
inline double paletteAt(double tone, double stretch) {
    return std::min(std::max(tone * stretch, -0.49), 0.49);
}

}  // namespace uc::modules::forgeries
