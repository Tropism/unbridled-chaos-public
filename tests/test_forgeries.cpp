// Fractal forgeries: the noise and the pile of layers, the window that keeps single precision enough
// at any depth, the landscape's line of sight, and what the graphics card draws against the same
// thing worked out on the processor.
#include "FieldCheck.h"
#include "core/Image.h"
#include "forgeries/Heights.h"
#include "kit/Export.h"
#include "kit/Orbit.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using namespace uc::modules::forgeries;

namespace {

struct Forge {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    Forge() {
        uc::registerAllModules(registry);
        module = registry.find("forgeries");
        REQUIRE(module != nullptr);
    }
    // A scene of one kind (0 landscape, 1 map, 2 planet, 3 clouds), at that kind's opening view.
    uc::Scene scene(int kind) const {
        uc::Scene s = module->defaultScene();
        s.params["kind"] = kind;
        s.params["shown"] = kind;
        s.view = module->openingView(s);
        return s;
    }
};

World worldOf(const uc::Scene& scene) {
    World world;
    world.seed = static_cast<uint32_t>(scene.param("seed", 1.0));
    world.roughness = 3.0 - scene.param("dimension", 2.15);
    return world;
}

// The line of sight through the middle of a pixel (as sightOf in land.hlsl).
void sightOf(const uc::OrbitLens& lens, int width, int height, int px, int py, double origin[3], double direction[3]) {
    const double nx = (px + 0.5) / width * 2.0 - 1.0, ny = 1.0 - (py + 0.5) / height * 2.0;
    double length = 0.0;
    for (int i = 0; i < 3; ++i) {
        origin[i] = lens.eye[i];
        direction[i] =
            lens.forward[i] + lens.right[i] * ((nx + lens.offsetX) / lens.scaleX) + lens.up[i] * ((ny + lens.offsetY) / lens.scaleY);
        length += direction[i] * direction[i];
    }
    for (int i = 0; i < 3; ++i) direction[i] /= std::sqrt(length);
}

}  // namespace

TEST_CASE("forgeries: a layer's sheet is smooth, and its slopes and curvatures are right") {
    std::mt19937_64 rng(11);
    std::uniform_real_distribution<double> any(0.0, 1.0);
    double worstSlope = 0.0, worstCurve = 0.0, most = 0.0;
    for (int i = 0; i < 4000; ++i) {
        const uint32_t ix = static_cast<uint32_t>(rng()), iy = static_cast<uint32_t>(rng());
        const double fx = 0.02 + 0.96 * any(rng), fy = 0.02 + 0.96 * any(rng), e = 1e-4;
        const Bump b = bumpAt(ix, iy, fx, fy, 3);
        const auto f = [&](double x, double y) { return bumpAt(ix, iy, x, y, 3).value; };
        most = std::max(most, std::fabs(b.value));
        worstSlope = std::max(worstSlope, std::fabs(b.dx - (f(fx + e, fy) - f(fx - e, fy)) / (2.0 * e)));
        worstSlope = std::max(worstSlope, std::fabs(b.dy - (f(fx, fy + e) - f(fx, fy - e)) / (2.0 * e)));
        worstCurve = std::max(worstCurve, std::fabs(b.dxx - (f(fx + e, fy) - 2.0 * b.value + f(fx - e, fy)) / (e * e)));
        worstCurve = std::max(worstCurve, std::fabs(b.dyy - (f(fx, fy + e) - 2.0 * b.value + f(fx, fy - e)) / (e * e)));
        worstCurve = std::max(
            worstCurve, std::fabs(b.dxy - (f(fx + e, fy + e) - f(fx + e, fy - e) - f(fx - e, fy + e) + f(fx - e, fy - e)) / (4.0 * e * e)));
    }
    CHECK(worstSlope < 1e-6);
    CHECK(worstCurve < 1e-4);
    CHECK(most < 1.5);

    // Across the edge between one grid square and the next there is no step, no crease and no
    // change of curvature: the same place, named from either square, gives the same numbers.
    for (int i = 0; i < 2000; ++i) {
        const uint32_t ix = static_cast<uint32_t>(rng()), iy = static_cast<uint32_t>(rng());
        const double along = any(rng);
        const Bump left = bumpAt(ix, iy, 1.0, along, 9), right = bumpAt(ix + 1U, iy, 0.0, along, 9);
        CHECK(left.value == doctest::Approx(right.value).epsilon(1e-12).scale(1.0));
        CHECK(left.dx == doctest::Approx(right.dx).epsilon(1e-12).scale(1.0));
        CHECK(left.dy == doctest::Approx(right.dy).epsilon(1e-12).scale(1.0));
        CHECK(left.dxx == doctest::Approx(right.dxx).epsilon(1e-10).scale(1.0));
        CHECK(left.dxy == doctest::Approx(right.dxy).epsilon(1e-10).scale(1.0));
        const Bump below = bumpAt(ix, iy, along, 1.0, 9), above = bumpAt(ix, iy + 1U, along, 0.0, 9);
        CHECK(below.value == doctest::Approx(above.value).epsilon(1e-12).scale(1.0));
        CHECK(below.dy == doctest::Approx(above.dy).epsilon(1e-12).scale(1.0));
        CHECK(below.dyy == doctest::Approx(above.dyy).epsilon(1e-10).scale(1.0));
    }
    // And at a grid corner the sheet is at 0, sloping as that corner's slope says.
    const Bump corner = bumpAt(40, 50, 0.0, 0.0, 9);
    const Slope2 slope = slopeAt(40, 50, 9);
    CHECK(corner.value == 0.0);
    CHECK(corner.dx == doctest::Approx(slope.x));
    CHECK(corner.dy == doctest::Approx(slope.y));
}

TEST_CASE("forgeries: the heights spread the same however rough the surface") {
    std::mt19937_64 rng(5);
    std::uniform_real_distribution<double> any(-20.0, 20.0);
    for (double roughness : {1.0, 0.85, 0.5, 0.1}) {
        CAPTURE(roughness);
        World world;
        world.roughness = roughness;
        double sum = 0.0, squares = 0.0, globe = 0.0;
        const int tries = 40000;
        for (int i = 0; i < tries; ++i) {
            world.seed = 1 + i % 40;
            const double h = heightAt(world, any(rng), any(rng), 30);
            sum += h;
            squares += h * h;
            const double x = any(rng), y = any(rng), z = any(rng), r = std::sqrt(x * x + y * y + z * z);
            const double g = globeHeight(world, x / r, y / r, z / r, kMostGlobeLayers);
            globe += g * g;
        }
        CHECK(std::fabs(sum / tries) < 0.02);
        CHECK(std::sqrt(squares / tries) == doctest::Approx(kSpread).epsilon(0.08));
        // (The globe stops at fourteen layers, so the roughest ones are a little short of their full spread.)
        CHECK(std::sqrt(globe / tries) == doctest::Approx(kSpread).epsilon(roughness < 0.3 ? 0.25 : 0.1));
    }
    // Each layer's bumps are 2^-H as tall as the one before's.
    World world;
    world.roughness = 0.7;
    CHECK(amplitudeOf(world, 5) / amplitudeOf(world, 4) == doctest::Approx(std::pow(2.0, -0.7)));
    // The same world is the same every time, and another seed is another world.
    World other = world;
    other.seed = 2;
    CHECK(heightAt(world, 0.3, 0.4, 12) == heightAt(world, 0.3, 0.4, 12));
    CHECK(heightAt(world, 0.3, 0.4, 12) != heightAt(other, 0.3, 0.4, 12));
    // More layers add finer bumps to the same land: the difference is no more than they can come to.
    CHECK(std::fabs(heightAt(world, 0.3, 0.4, 20) - heightAt(world, 0.3, 0.4, 8)) < 4.0 * amplitudeOf(world, 8));
}

TEST_CASE("forgeries: a window on the surface gives the surface's own heights, however small it is") {
    std::mt19937_64 rng(7);
    std::uniform_real_distribution<double> any(0.0, 1.0);
    for (double roughness : {0.85, 0.3}) {
        for (double size : {24.0, 3.0, 0.01, 1e-5, 1e-9, 3e-11}) {
            CAPTURE(roughness);
            CAPTURE(size);
            World world;
            world.seed = 7;
            world.roughness = roughness;
            const double x = 0.3137, y = -1.2345;
            const int layers = std::min(kMostLayers, 11 + std::max(0, static_cast<int>(std::ceil(std::log2(1.0 / size)))));
            const Window window = windowFor(world, x, y, size, layers);
            CHECK(window.first + window.count == layers);
            // Only layers whose bumps are very wide beside the window are summed up beforehand.
            if (window.first > 0) CHECK(std::ldexp(size, window.first - 1) < 1.0 / kWide);
            if (window.count > 0) CHECK(window.layers[0].scale >= 1.0 / kWide);
            const double middle = windowHeight(window, 0.0, 0.0, window.count);
            double worst = 0.0, relief = 0.0;
            for (int i = 0; i < 1500; ++i) {
                const double u = 1.78 * any(rng) - 0.89, v = any(rng) - 0.5;
                const double here = windowHeight(window, u, v, window.count);
                worst = std::max(worst, std::fabs(here - heightAt(world, x + u * size, y + v * size, layers)));
                relief = std::max(relief, std::fabs(here - middle));
            }
            // Against how much the land rises and falls within the window: far less than a pixel's worth.
            // (A rougher surface's wide layers bend more within the window.)
            CHECK(worst < (roughness < 0.5 ? 1e-3 : 2e-4) * relief);
        }
    }
    // A window with more layers than the card's tables hold keeps the widest of them.
    World world;
    const Window deep = windowFor(world, 0.1, 0.2, 1.0, 40);
    CHECK(deep.first == 0);
    CHECK(deep.count == kMostDirect);
}

TEST_CASE("forgeries: how many layers a picture can show") {
    // Bumps two and a half pixels wide are the finest shown: with 1024 pixels to the widest bump, eight halvings.
    CHECK(layersShown(1.0 / 1024.0, 60) == 9);
    CHECK(layersShown(1.0 / 1023.0, 60) == 9);
    CHECK(layersShown(1.0 / 640.0, 60) == 9);
    CHECK(layersShown(1.0 / 639.0, 60) == 8);
    CHECK(layersShown(100.0, 60) == 1);
    CHECK(layersShown(1e-30, 60) == 60);
    CHECK(layersShown(1e-30, 14) == 14);
    CHECK(layersShown(0.0, 60) == 60);
}

TEST_CASE("forgeries: a block of land") {
    World world;
    world.seed = 3;
    for (double size : {3.0, 0.004, 2e-8}) {
        CAPTURE(size);
        const int layers = 10 + std::max(0, static_cast<int>(std::ceil(std::log2(1.0 / size))));
        const Land land = landFor(world, 0.4, -0.7, size, layers, 1.0, -0.05);
        // The table holds the layers with bumps at least eight of its squares wide, and no others.
        REQUIRE(land.gridLayers > 0);
        CHECK(land.window.layers[land.gridLayers - 1].scale <= kGridSide / kGridFinest);
        if (land.gridLayers < land.window.count) CHECK(land.window.layers[land.gridLayers].scale > kGridSide / kGridFinest);
        // Whatever its size, the land stands about kRelief of the block's side from lowest to highest...
        std::mt19937_64 rng(1);
        std::uniform_real_distribution<double> any(-0.5, 0.5);
        double low = 1e300, high = -1e300, over = 0.0;
        const std::vector<float> grid = gridOf(land);
        for (int i = 0; i < 20000; ++i) {
            const double u = any(rng), v = any(rng), z = landZ(land, u, v, land.window.count);
            low = std::min(low, z);
            high = std::max(high, z);
            over = std::max(over, z - gridZ(grid, u, v));
        }
        CHECK(high - low > 0.8 * kRelief);
        CHECK(high - low < 1.5 * kRelief);
        // ...inside the block, with solid ground under it...
        CHECK(low > land.lowZ);
        CHECK(high < land.highZ);
        CHECK(land.bottomZ == doctest::Approx(land.lowZ - kSlab));
        // ...and never further above what the table says than the band allows.
        CHECK(over < land.band + 0.005);
        CHECK(land.band > 0.0);
        CHECK(land.band < 0.2 * kRelief);
        // The middle of the block is the table's own zero.
        CHECK(landZ(land, 0.0, 0.0, land.gridLayers) == doctest::Approx(0.0).scale(1.0));
        // A tone is half the height above the sea, as the world measures heights.
        const double h = windowHeight(land.window, 0.2, -0.3, land.window.count);
        CHECK(land.toneBase + landZ(land, 0.2, -0.3, land.window.count) * land.tonePerZ ==
              doctest::Approx(0.5 * (h + 0.05)).epsilon(1e-9).scale(1.0));
    }
    // Twice the relief is twice as tall.
    const Land one = landFor(world, 0.0, 0.0, 3.0, 10, 1.0, 0.0), two = landFor(world, 0.0, 0.0, 3.0, 10, 2.0, 0.0);
    CHECK(landZ(two, 0.3, 0.1, 10) == doctest::Approx(2.0 * landZ(one, 0.3, 0.1, 10)));
    // A sea far above the land is shown just covering it, and one far below is simply not there.
    const Land drowned = landFor(world, 0.0, 0.0, 3.0, 10, 1.0, 1.0);
    CHECK(drowned.seaZ > drowned.highZ - 0.05);
    CHECK(drowned.seaZ < drowned.highZ);
    CHECK(drowned.highZ - drowned.lowZ < 3.0 * kRelief);
    const Land dry = landFor(world, 0.0, 0.0, 3.0, 10, 1.0, -1.0);
    CHECK(dry.seaZ == doctest::Approx((-1.0 - dry.level) * dry.perHeight));
    CHECK(dry.bottomZ == doctest::Approx(dry.lowZ - kSlab));

    // The table: exact at its own corners, blended between.
    const std::vector<float> grid = gridOf(one, 64);
    CHECK(gridZ(grid, -0.5, -0.5, 64) == doctest::Approx(landZ(one, -0.5, -0.5, one.gridLayers)).epsilon(1e-5).scale(1.0));
    CHECK(gridZ(grid, 0.5, 0.5, 64) == doctest::Approx(landZ(one, 0.5, 0.5, one.gridLayers)).epsilon(1e-5).scale(1.0));
    CHECK(gridZ(grid, 0.25, -0.125, 64) == doctest::Approx(landZ(one, 0.25, -0.125, one.gridLayers)).epsilon(1e-5).scale(1.0));
    const double between = gridZ(grid, 0.25 + 0.5 / 64.0, -0.125, 64);
    CHECK(between ==
          doctest::Approx(0.5 * (gridZ(grid, 0.25, -0.125, 64) + gridZ(grid, 0.25 + 1.0 / 64.0, -0.125, 64))).epsilon(1e-6).scale(1.0));
    CHECK(gridZ(grid, 3.0, -3.0, 64) == gridZ(grid, 0.5, -0.5, 64));  // off the edge: the edge
}

TEST_CASE("forgeries: what a line of sight meets") {
    World world;
    world.seed = 3;
    const Land land = landFor(world, 0.0, 0.0, 3.0, 9, 1.0, 0.0);
    const std::vector<float> grid = gridOf(land);
    const int count = land.window.count;
    const double angle = 1e-3;
    // Find a place well up on dry land and one well out to sea.
    double dryU = 0.0, dryV = 0.0, wetU = 0.0, wetV = 0.0, driest = -1e300, wettest = 1e300;
    for (int j = -8; j <= 8; ++j)
        for (int i = -8; i <= 8; ++i) {
            const double z = landZ(land, i / 20.0, j / 20.0, count);
            if (z > driest) driest = z, dryU = i / 20.0, dryV = j / 20.0;
            if (z < wettest) wettest = z, wetU = i / 20.0, wetV = j / 20.0;
        }
    REQUIRE(driest > land.seaZ + 0.02);
    REQUIRE(wettest < land.seaZ - 0.02);

    const double down[3] = {0.0, 0.0, -1.0};
    {
        // Straight down onto the land: the land, at its own height there.
        const double from[3] = {dryU, dryV, 5.0};
        const Seen seen = seenAlong(land, grid, from, down, angle, count);
        CHECK(seen.what == What::Land);
        CHECK(seen.z == doctest::Approx(driest).epsilon(1e-9).scale(1.0));
        CHECK(5.0 - seen.t == doctest::Approx(driest).epsilon(0.01).scale(1.0));
        CHECK(seen.u == doctest::Approx(dryU));
        CHECK(seen.v == doctest::Approx(dryV));
    }
    {
        // Straight down onto the sea: water, at the sea's level, with the sea bed's height reported.
        const double from[3] = {wetU, wetV, 5.0};
        const Seen seen = seenAlong(land, grid, from, down, angle, count);
        CHECK(seen.what == What::Water);
        CHECK(seen.z == doctest::Approx(wettest).epsilon(1e-9).scale(1.0));
        CHECK(5.0 - seen.t == doctest::Approx(land.seaZ).epsilon(0.005).scale(1.0));
    }
    {
        // Past the block altogether, and away from it: nothing.
        const double from[3] = {2.0, 2.0, 5.0};
        CHECK(seenAlong(land, grid, from, down, angle, count).what == What::Nothing);
        const double up[3] = {0.0, 0.0, 1.0};
        CHECK(seenAlong(land, grid, from, up, angle, count).what == What::Nothing);
        const double origin[3] = {0.0, 0.0, 5.0};
        CHECK(seenAlong(land, grid, origin, up, angle, count).what == What::Nothing);
    }
    {
        // Level, into a side of the block: under the land there it is cut earth; over the land,
        // but under the sea, cut water; over both, the line goes on in and meets whatever is next.
        double edgeZ = landZ(land, -0.5, wetV, count);
        const double along[3] = {1.0, 0.0, 0.0};
        const double low[3] = {-3.0, wetV, std::min(edgeZ, land.seaZ) - 0.01};
        const Seen earth = seenAlong(land, grid, low, along, angle, count);
        CHECK(earth.what == What::EarthSide);
        CHECK(earth.t == doctest::Approx(2.5));
        CHECK(earth.z == doctest::Approx(low[2]));
        // (Search the edge for a place where the sea stands against it.)
        bool found = false;
        for (int i = -49; i <= 49 && !found; ++i) {
            edgeZ = landZ(land, -0.5, i / 100.0, count);
            if (edgeZ < land.seaZ - 0.01) {
                const double wet[3] = {-3.0, i / 100.0, 0.5 * (edgeZ + land.seaZ)};
                const Seen water = seenAlong(land, grid, wet, along, angle, count);
                CHECK(water.what == What::WaterSide);
                CHECK(water.t == doctest::Approx(2.5));
                found = true;
            }
        }
        CHECK(found);
        const double high[3] = {-3.0, wetV, land.highZ + 0.5};
        CHECK(seenAlong(land, grid, high, along, angle, count).what == What::Nothing);
        // From underneath: the block's underside.
        const double under[3] = {0.1, 0.1, land.bottomZ - 2.0};
        const double upward[3] = {0.0, 0.0, 1.0};
        CHECK(seenAlong(land, grid, under, upward, angle, count).what == What::EarthSide);
    }
    {
        // Slanting lines from all round, aimed at places on the block: each ends on the surface it
        // says it does, and there is nothing in the way before it.
        std::mt19937_64 rng(3);
        std::uniform_real_distribution<double> any(-0.45, 0.45), turn(0.0, 6.283185307179586), tilt(0.25, 1.4);
        int land_ = 0, water = 0, sides = 0, beyond = 0;
        for (int i = 0; i < 400; ++i) {
            const double u = any(rng), v = any(rng), round = turn(rng), up = tilt(rng);
            const double direction[3] = {-std::cos(up) * std::cos(round), -std::cos(up) * std::sin(round), -std::sin(up)};
            const double aim = std::max(landZ(land, u, v, count), land.seaZ);
            const double from[3] = {u - 4.0 * direction[0], v - 4.0 * direction[1], aim - 4.0 * direction[2]};
            const Seen seen = seenAlong(land, grid, from, direction, angle, count);
            CAPTURE(i);
            // (A low line may come in through a side of the block, under the land's edge.)
            if (seen.what == What::EarthSide || seen.what == What::WaterSide) {
                ++sides;
                continue;
            }
            REQUIRE((seen.what == What::Land || seen.what == What::Water));
            (seen.what == What::Land ? land_ : water) += 1;
            // It stops at or before the place aimed at (something nearer may be in the way). Where
            // the line only grazes the land there, it may slip past a sliver thinner than a pixel
            // is wide (no stride is shorter than that): a few in a hundred of these lines do.
            if (seen.t > 4.0 + 0.01) ++beyond;
            CHECK(seen.t < 4.0 + 0.08);
            // ...on the surface...
            const double surface = std::max(landZ(land, seen.u, seen.v, count), land.seaZ);
            CHECK(from[2] + direction[2] * seen.t == doctest::Approx(surface).epsilon(0.01).scale(1.0));
            CHECK((seen.what == What::Water) == (seen.z < land.seaZ));
            // ...and the line up to there is above the surface all the way.
            for (int k = 1; k < 40; ++k) {
                const double t = seen.t * k / 40.0 - 0.01;
                const double pu = from[0] + direction[0] * t, pv = from[1] + direction[1] * t, pz = from[2] + direction[2] * t;
                if (std::fabs(pu) > 0.5 || std::fabs(pv) > 0.5 || t < 0.0) continue;
                CHECK(pz > std::max(landZ(land, pu, pv, count), land.seaZ) - 0.004);
            }
        }
        CHECK(land_ > 50);
        CHECK(water > 50);
        CHECK(sides < 100);
        CHECK(beyond <= 8);
    }
}

TEST_CASE("forgeries: where a height belongs on the palette") {
    CHECK(paletteAt(0.0, 1.0) == 0.0);  // the shore is the loop's start
    CHECK(paletteAt(0.2, 1.0) == doctest::Approx(0.2));
    CHECK(paletteAt(0.2, 2.0) == doctest::Approx(0.4));
    CHECK(paletteAt(-0.2, 1.0) == doctest::Approx(-0.2));
    // Land keeps to the loop's first half and the sea to its second, however the colours are stretched.
    CHECK(paletteAt(3.0, 1.0) == doctest::Approx(0.49));
    CHECK(paletteAt(0.3, 20.0) == doctest::Approx(0.49));
    CHECK(paletteAt(-3.0, 1.0) == doctest::Approx(-0.49));
}

TEST_CASE("forgeries: the colours are spread to suit a small piece, and left alone in a wide one") {
    World world;
    world.seed = 4;
    for (double roughness : {0.85, 0.5}) {
        CAPTURE(roughness);
        world.roughness = roughness;
        // The whole map has all the spread of heights there is: nothing is added.
        CHECK(boostFor(world, 3.0, layersShown(3.0 / 1080.0, kMostLayers)) == 0.0);
        CHECK(boostFor(world, 24.0, 5) == 0.0);
        // Closer in, more and more, and smoothly: no jump as the view zooms.
        double before = 0.0;
        for (double size = 3.0; size > 1e-11; size /= 1.01) {
            const int layers = layersShown(size / 1080.0, kMostLayers);
            const double boost = boostFor(world, size, layers);
            REQUIRE(boost >= before - 0.02 * (1.0 + before));  // (a layer coming into view may take a little off)
            REQUIRE(boost <= before + 0.03 * (1.0 + before));
            before = boost;
        }
        CHECK(before > 1e4);
        // A layer counts wholly when its bumps are no wider than the piece, and not at all at four times that.
        CHECK(fineness(0, 1.0) == 1.0);
        CHECK(fineness(0, 0.25) == 0.0);
        CHECK(fineness(10, 0.25 / 1024.0) == 0.0);
        CHECK(fineness(10, 0.5 / 1024.0) == doctest::Approx(0.5));
        CHECK(fineness(12, 1.0 / 1024.0) == 1.0);

        // What comes of it: tones spread about as widely in a small piece as over the whole map,
        // land never below the shore's tone, the sea bed never above it.
        for (double size : {3.0, 1e-3, 1e-7}) {
            CAPTURE(size);
            const int layers = layersShown(size / 1080.0, kMostLayers);
            // (A place on the shore, so that the piece has both land and sea.)
            const Window window = windowFor(world, 1.0330425978498088, -0.42, size, layers);
            const double sea = roughness == 0.85 ? 0.0 : windowHeight(window, 0.0, 0.0, window.count);
            const double boost = boostFor(world, size, layers);
            std::mt19937 rng(9);
            std::uniform_real_distribution<double> any(-0.5, 0.5);
            double sum = 0.0, squares = 0.0;
            int land = 0, wrong = 0;
            const int tries = 4000;
            for (int i = 0; i < tries; ++i) {
                const double u = any(rng), v = any(rng);
                const double height = windowHeight(window, u, v, window.count);
                const double tone = toneAt(world, window, u, v, window.count, sea, size, boost);
                // (With nothing added it is half the height, but for keeping clear of the shore's tone.)
                if (boost == 0.0) REQUIRE(tone == doctest::Approx(0.5 * (height - sea)).epsilon(0.0045).scale(1.0));
                if (height >= sea) ++land;
                if ((height >= sea) != (tone > 0.0) || std::fabs(tone) < kShoreTone * 0.999) ++wrong;
                sum += tone;
                squares += tone * tone;
            }
            CHECK(wrong == 0);
            CHECK(land > tries / 20);
            CHECK(land < tries - tries / 20);
            const double spread = std::sqrt(squares / tries - (sum / tries) * (sum / tries));
            CHECK(spread > 0.03);
            CHECK(spread < 0.25);
        }
    }
}

TEST_CASE("forgeries: the card draws the map's heights as the processor works them out") {
    Forge forge;
    struct View {
        const char* name;
        double x, y, height, dimension;
        int fewer;  // layers left off the most this small picture can show
        int kind;
    };
    const View views[] = {
        {"the opening map", 0.0, 0.0, 3.0, 2.15, 0, 1},
        {"the widest view", 5.0, -3.0, 24.0, 2.15, 0, 1},
        {"close", 0.31, -1.2, 0.02, 2.15, 1, 1},
        {"closer than single precision can place", -0.6181, 0.2934, 3e-6, 2.15, 0, 1},
        {"as close as it goes", 0.123456789, 0.987654321, 4e-11, 2.15, 0, 1},
        {"far from the middle", 1500.25, -730.5, 0.5, 2.15, 2, 1},
        {"rough", 0.4, 0.4, 1.0, 2.7, 0, 1},
        {"rough and close", 0.4, 0.4, 1e-4, 2.7, 0, 1},
        {"smooth", 0.4, 0.4, 0.3, 2.0, 0, 1},
        {"clouds", 0.0, 0.0, 3.0, 2.3, 0, 3},
        {"clouds, close", 0.2, 0.1, 0.004, 2.3, 3, 3},
    };
    for (const View& view : views) {
        CAPTURE(view.name);
        uc::Scene scene = forge.scene(view.kind);
        scene.view = {view.x, view.y, view.height};
        scene.params["dimension"] = view.dimension;
        // The layers are named outright: evaluate() cannot know how small this picture is.
        scene.params["detail"] = std::max(1, layersShown(view.height / 90.0, kMostLayers) - view.fewer);
        scene.params["seed"] = 12.0;
        forge.module->tidy(scene);
        // (A nudge of a few millionths of a pixel: the heights are smooth, so only the card's rounding shows.)
        const Agreement agreement = compareField(*forge.module, forge.context, scene, 160, 90, view.height * 1e-9, 4e-3f);
        CHECK(agreement.steady > agreement.pixels * 95 / 100);
        CHECK(agreement.different == 0);
        // The heights are measured from the middle of the view and scaled to suit it: neither all
        // alike nor enormous, at any depth.
        std::vector<float> field;
        REQUIRE(forge.module->renderField(forge.context, scene, 160, 90, field, 1));
        const auto ends = std::minmax_element(field.begin(), field.end());
        CHECK(*ends.second - *ends.first > 0.01);
        CHECK(*ends.second - *ends.first < 50.0);
    }
}

TEST_CASE("forgeries: the card follows a line of sight to the landscape as the processor does") {
    Forge forge;
    struct Shot {
        const char* name;
        double turn, tilt, height, dimension, sea, relief, patchX, patchY, patchSize;
        int detail = 0;  // Layers, where it is not left to the program
    };
    const Shot shots[] = {
        {"as it opens", -58.0, 27.0, 1.15, 2.15, 0.0, 1.0, 0.0, 0.0, 3.0},
        {"from low down, as close as it lets the camera", 130.0, 8.0, 0.1, 2.15, -0.1, 1.5, 0.0, 0.0, 3.0},
        {"skimming the sea", 75.0, 3.0, 1.0, 2.15, 0.2, 1.0, 0.0, 0.0, 3.0},
        {"from above", 20.0, 80.0, 1.2, 2.3, 0.1, 0.6, 0.7, 0.2, 1.0},
        {"a small piece of the map", -100.0, 35.0, 1.3, 2.15, 0.0, 1.0, 0.31, -1.2, 2e-5},
        {"from underneath", 40.0, -30.0, 1.6, 2.15, 0.0, 1.0, 0.0, 0.0, 3.0},
        // The same small piece twice, with so few layers that every one is wider than the piece:
        // the table of heights the march goes by is a different one each time, though it holds
        // the same number of layers (none: they are all in the sheet).
        {"a small piece, three layers", -100.0, 35.0, 1.3, 2.15, 0.0, 1.0, 0.31, -1.2, 2e-5, 3},
        {"the same piece, six layers", -100.0, 35.0, 1.3, 2.15, 0.0, 1.0, 0.31, -1.2, 2e-5, 6},
    };
    const int width = 240, height = 135;
    for (const Shot& shot : shots) {
        CAPTURE(shot.name);
        uc::Scene scene = forge.scene(0);
        scene.view = {shot.turn, shot.tilt, shot.height};
        scene.params["dimension"] = shot.dimension;
        scene.params["sea"] = shot.sea;
        scene.params["relief"] = shot.relief;
        scene.params["patchX"] = shot.patchX;
        scene.params["patchY"] = shot.patchY;
        scene.params["patchSize"] = shot.patchSize;
        scene.params["seed"] = 5.0;
        scene.params["detail"] = shot.detail;
        forge.module->tidy(scene);
        std::vector<float> field;
        REQUIRE(forge.module->renderField(forge.context, scene, width, height, field, 1));
        REQUIRE(forge.context.shaders.lastError().empty());

        // The same on the processor: the land as the module sets it up, and the camera's lines.
        const World world = worldOf(scene);
        // (The camera comes no closer than keeps it outside the block.)
        uc::View2D from = scene.view;
        from.height = std::max(shot.height, closestLandscapeView(shot.tilt, usualHalf(shot.relief)));
        const int shown = layersShown(from.height / height * shot.patchSize, kMostLayers);
        const int layers = shot.detail > 0 ? std::min(shot.detail, shown) : shown;
        const Land land = landFor(world, shot.patchX, shot.patchY, shot.patchSize, layers, shot.relief, shot.sea);
        from.height = std::max(from.height, closestLandscapeView(shot.tilt, 0.5 * (land.highZ - land.bottomZ)));
        const std::vector<float> grid = gridOf(land);
        const uc::OrbitLens lens = uc::orbitLens(from, {0.0, 0.0, 0.5 * (land.bottomZ + land.highZ)}, static_cast<double>(width) / height);
        // The camera is outside the block: above its top, or beyond its sides.
        CHECK((lens.eye[2] > land.highZ || std::max(std::fabs(lens.eye[0]), std::fabs(lens.eye[1])) > 0.5));
        const double pixelAngle = 2.0 / (lens.scaleY * height);
        int something = 0, apart = 0, kinds[5] = {};
        double total = 0.0;
        for (int py = 0; py < height; ++py)
            for (int px = 0; px < width; ++px) {
                double origin[3], direction[3];
                sightOf(lens, width, height, px, py, origin, direction);
                const Seen seen = seenAlong(land, grid, origin, direction, pixelAngle, land.window.count);
                kinds[static_cast<int>(seen.what)] += 1;
                const float got = field[static_cast<size_t>(py) * width + px];
                const double expected = seen.what == What::Nothing ? -1000.0 : seen.z;
                if (seen.what != What::Nothing) ++something;
                // At an outline a hair's difference in the line is the difference between a near
                // hill and a far one: a few pixels may disagree outright.
                if (std::fabs(got - expected) > 0.01)
                    ++apart;
                else
                    total += std::fabs(got - expected);
            }
        MESSAGE(shot.name << ": " << something << " of " << width * height << " pixels show the block (land " << kinds[1] << ", water "
                          << kinds[2] << ", cut earth " << kinds[3] << ", cut water " << kinds[4] << "); " << apart
                          << " apart; the rest differ by " << total / (width * height - apart) << " on average");
        CHECK(something > width * height / 6);
        CHECK(apart < width * height / 100);
        CHECK(total / (width * height - apart) < 2e-4);
        if (shot.tilt > 0.0) {
            CHECK(kinds[1] > 500);
            if (shot.tilt < 60.0) CHECK(kinds[3] > 100);
        } else {
            CHECK(kinds[3] > 2000);  // the underside
        }
    }
}

TEST_CASE("forgeries: the card draws the globe's heights as the processor works them out") {
    Forge forge;
    const int width = 240, height = 135;
    // (The last of these is closer than the camera goes: it stops a fifth of the radius above the ground.)
    for (double zoom : {1.3, 0.6, 0.035}) {
        CAPTURE(zoom);
        uc::Scene scene = forge.scene(2);
        scene.view = {-70.0, 18.0, zoom};
        scene.params["seed"] = 8.0;
        forge.module->tidy(scene);
        std::vector<float> field;
        REQUIRE(forge.module->renderField(forge.context, scene, width, height, field, 1));
        const World world = worldOf(scene);
        uc::View2D from = scene.view;
        from.height = std::max(zoom, closestPlanetView());
        const double distance = orbitDistance(from.height);
        const int layers =
            layersShown(from.height / height * (distance - kGlobeRadius) / distance / kGlobeRadius * kGlobeGrain, kMostGlobeLayers);
        const uc::OrbitLens lens = uc::orbitLens(from, {0.0, 0.0, 0.0}, static_cast<double>(width) / height);
        CHECK(std::sqrt(lens.eye[0] * lens.eye[0] + lens.eye[1] * lens.eye[1] + lens.eye[2] * lens.eye[2]) > 1.15 * kGlobeRadius);
        int globe = 0, apart = 0;
        double worst = 0.0;
        for (int py = 0; py < height; ++py)
            for (int px = 0; px < width; ++px) {
                double o[3], d[3];
                sightOf(lens, width, height, px, py, o, d);
                const double along = o[0] * d[0] + o[1] * d[1] + o[2] * d[2];
                const double inside = along * along - (o[0] * o[0] + o[1] * o[1] + o[2] * o[2] - 0.25);
                const float got = field[static_cast<size_t>(py) * width + px];
                // (Right at the globe's edge the card and the processor may differ on whether the line touches it.)
                if (std::fabs(inside) < 1e-3) continue;
                if (inside <= 0.0 || along >= 0.0) {
                    if (got != -1000.0f) ++apart;
                    continue;
                }
                ++globe;
                const double t = -along - std::sqrt(inside);
                double p[3], length = 0.0;
                for (int i = 0; i < 3; ++i) p[i] = o[i] + d[i] * t, length += p[i] * p[i];
                length = std::sqrt(length);
                const double expected = globeHeight(world, p[0] / length, p[1] / length, p[2] / length, layers);
                if (got == -1000.0f)
                    ++apart;
                else
                    worst = std::max(worst, std::fabs(got - expected));
            }
        MESSAGE("view height " << zoom << ": " << layers << " layers, " << globe << " pixels of globe, worst difference " << worst);
        CHECK(globe > width * height / 5);
        CHECK(apart == 0);
        CHECK(worst < 3e-3);
    }
}

TEST_CASE("forgeries: settings, views and what the panel is told") {
    Forge forge;
    uc::Module& module = *forge.module;
    const uc::Scene opening = module.defaultScene();
    CHECK(opening.module == "forgeries");
    CHECK(opening.colour.palette == "Atlas");
    CHECK(uc::findPalette("Atlas").name == "Atlas");
    CHECK(module.viewKind(opening) == uc::ViewKind::Orbit);
    CHECK(module.viewKind(forge.scene(1)) == uc::ViewKind::Plane);
    CHECK(module.viewKind(forge.scene(2)) == uc::ViewKind::Orbit);
    CHECK(module.viewKind(forge.scene(3)) == uc::ViewKind::Plane);
    CHECK(module.note(opening) == "forgeries");
    CHECK(module.coloursInBands());

    // The landscape is the piece of the map that was on screen when Landscape was chosen...
    uc::Scene scene = forge.scene(1);
    scene.view = {0.75, -0.25, 0.125};
    module.tidy(scene);
    CHECK(scene.param("patchSize", 0.0) == 3.0);  // nothing has changed kind yet
    scene.params["kind"] = 0.0;
    module.tidy(scene);
    CHECK(scene.param("patchX", 0.0) == 0.75);
    CHECK(scene.param("patchY", 0.0) == -0.25);
    CHECK(scene.param("patchSize", 0.0) == 0.125);
    CHECK(scene.param("shown", -1.0) == 0.0);
    CHECK(module.firstView(scene) == module.openingView(scene));
    // ...which is not disturbed by turning the landscape about, or by looking at the planet...
    scene.view = {200.0, 40.0, 0.9};
    module.tidy(scene);
    scene.params["kind"] = 2.0;
    module.tidy(scene);
    CHECK(scene.param("patchSize", 0.0) == 0.125);
    // ...and the map comes back where it was left, with Home still the whole map.
    scene.params["kind"] = 1.0;
    module.tidy(scene);
    CHECK(module.firstView(scene) == uc::View2D{0.75, -0.25, 0.125});
    CHECK(module.openingView(scene) == uc::View2D{0.0, 0.0, 3.0});
    // The sky shares the map's place.
    scene.view = {2.0, 1.0, 0.5};
    scene.params["kind"] = 3.0;
    module.tidy(scene);
    CHECK(module.firstView(scene) == uc::View2D{2.0, 1.0, 0.5});
    // A scene from a file that does not say what its view was of is taken at its word: nothing is carried over.
    uc::Scene loaded = forge.scene(1);
    loaded.params.erase("shown");
    loaded.view = {9.0, 9.0, 0.001};
    module.tidy(loaded);
    CHECK(loaded.param("patchSize", 0.0) == 3.0);
    CHECK(loaded.param("shown", -1.0) == 1.0);

    // Settings from a file can be anything.
    uc::Scene wild = opening;
    wild.params["kind"] = 17.0;
    wild.params["dimension"] = -4.0;
    wild.params["seed"] = 1e12;
    wild.params["relief"] = 0.0;
    wild.params["patchSize"] = -1.0;
    wild.params["sea"] = std::nan("");
    module.tidy(wild);
    CHECK(wild.param("kind", -1.0) == 3.0);
    CHECK(wild.param("dimension", 0.0) == 2.0);
    CHECK(wild.param("seed", 0.0) == 9999.0);
    CHECK(wild.param("relief", 0.0) == 0.2);
    CHECK(wild.param("patchSize", 0.0) == 1e-11);
    CHECK(wild.param("sea", 5.0) >= -1.0);

    // Another world: a different one each time, within the slider's range, and the same from the same start.
    uc::Scene a = opening, b = opening;
    module.pressed(a, "another");
    module.pressed(b, "another");
    CHECK(a.param("seed", 0.0) == b.param("seed", 0.0));
    CHECK(a.param("seed", 0.0) != opening.param("seed", 0.0));
    CHECK(a.param("seed", 0.0) >= 1.0);
    CHECK(a.param("seed", 0.0) <= 9999.0);
    module.pressed(b, "another");
    CHECK(a.param("seed", 0.0) != b.param("seed", 0.0));
    // Pressed again and again it goes through every world before it comes back to the first.
    {
        std::vector<char> met(10000, 0);
        uc::Scene walk = opening;
        int different = 0;
        for (int i = 0; i < 9999; ++i) {
            const int world = static_cast<int>(walk.param("seed", 0.0));
            REQUIRE(world >= 1);
            REQUIRE(world <= 9999);
            different += met[static_cast<size_t>(world)] ? 0 : 1;
            met[static_cast<size_t>(world)] = 1;
            module.pressed(walk, "another");
        }
        CHECK(different == 9999);
        CHECK(walk.param("seed", 0.0) == opening.param("seed", 0.0));
    }
    // It is a different picture (the shell starts it at its first view), met whole: the map's
    // place in the old world means nothing in the new one.
    CHECK_FALSE(module.samePicture(opening, a));
    uc::Scene piece = forge.scene(1);
    piece.view = {0.3, -0.2, 0.01};
    piece.params["kind"] = 0.0;
    module.tidy(piece);
    CHECK(piece.param("patchSize", 0.0) == 0.01);
    module.pressed(piece, "another");
    module.tidy(piece);
    CHECK(piece.param("patchSize", 0.0) == 3.0);
    CHECK(piece.param("patchX", 1.0) == 0.0);
    uc::Scene map = forge.scene(1);
    map.view = {0.3, -0.2, 0.01};
    module.pressed(map, "another");
    module.tidy(map);
    CHECK(module.firstView(map) == uc::View2D{0.0, 0.0, 3.0});
    // What counts as the same picture, for travelling between views of it: the same surface, lit
    // and cut the same way. Settings the kind of picture ignores do not count, nor do the colours.
    CHECK_FALSE(module.samePicture(opening, forge.scene(2)));
    uc::Scene other = opening;
    other.view = {10.0, 40.0, 0.8};
    other.colour.palette = "Ember";
    other.params["cover"] = 0.9;
    CHECK(module.samePicture(opening, other));
    other.params["sunHeight"] = 10.0;
    CHECK_FALSE(module.samePicture(opening, other));
    other = opening;
    other.params["patchSize"] = 0.5;
    CHECK_FALSE(module.samePicture(opening, other));
    uc::Scene mapA = forge.scene(1), mapB = forge.scene(1);
    mapB.params["patchSize"] = 0.5;  // (only where the map was when the landscape was last asked for)
    mapB.view = {1.0, 1.0, 1e-6};
    CHECK(module.samePicture(mapA, mapB));
    mapB.params["dimension"] = 2.4;
    CHECK_FALSE(module.samePicture(mapA, mapB));
    uc::Scene skyA = forge.scene(3), skyB = forge.scene(3);
    skyB.params["sea"] = 0.4;
    CHECK(module.samePicture(skyA, skyB));
    skyB.params["cover"] = 0.2;
    CHECK_FALSE(module.samePicture(skyA, skyB));
    CHECK_FALSE(module.coloursDrift(opening));

    // The map can be zoomed until a double runs out of digits; things in space have their own limits.
    CHECK(module.shortestView(forge.context, forge.scene(1), 1440) > 0.0);
    CHECK(module.shortestView(forge.context, forge.scene(1), 1440) < 1e-10);
    // The camera stays outside the planet and the block of land, however the view is tilted.
    CHECK(module.shortestView(forge.context, forge.scene(2), 1440) == doctest::Approx(closestPlanetView()));
    CHECK(orbitDistance(closestPlanetView()) == doctest::Approx(1.2 * kGlobeRadius));
    for (double tilt : {-60.0, -5.0, 0.0, 1.0, 10.0, 27.0, 60.0, 89.0}) {
        CAPTURE(tilt);
        uc::Scene tilted = opening;
        tilted.view.y = tilt;
        const double closest = module.shortestView(forge.context, tilted, 1440);
        CHECK(closest == doctest::Approx(closestLandscapeView(tilt, usualHalf(1.0))));
        // Out beyond the block's corners, or over its top, whatever its thickness.
        for (double half : {0.1, usualHalf(1.0), 0.6}) {
            const double distance = orbitDistance(closestLandscapeView(tilt, half)), angle = tilt * 3.14159265358979 / 180.0;
            CHECK((distance * std::cos(angle) > 0.7072 || distance * std::sin(angle) > half));
        }
    }
    // The usual thickness is about right for the opening land.
    {
        const Land land = landFor(worldOf(opening), 0.0, 0.0, 3.0, 12, 1.0, 0.0);
        CHECK(0.5 * (land.highZ - land.bottomZ) < usualHalf(1.0));
        CHECK(0.5 * (land.highZ - land.bottomZ) > 0.6 * usualHalf(1.0));
    }
    CHECK(closestLandscapeView(27.0, usualHalf(3.0)) > closestLandscapeView(27.0, usualHalf(1.0)));
    double value = 0.0;
    CHECK_FALSE(module.evaluate(opening, 0.0, 0.0, value));
    CHECK(module.evaluate(forge.scene(1), 0.0, 0.0, value));

    const uc::Readout readout = module.readout(opening);
    REQUIRE(readout.lines.size() == 2);
    CHECK(readout.lines[0].find("2.15") != std::string::npos);
    CHECK(readout.lines[1].find("3 across") != std::string::npos);
    CHECK(module.readout(forge.scene(1)).lines.size() == 1);
    // Layers left to the program: as many as the picture can show.
    CHECK(module.effective(opening, "detail") >= 5.0);
    // A saved picture is not held to the layers the window showed: being bigger, it chooses again.
    CHECK(uc::withChoicesFixed(module, opening).param("detail", -1.0) == 0.0);
    uc::Scene fixed = opening;
    fixed.params["detail"] = 3.0;
    CHECK(module.effective(fixed, "detail") == 3.0);
}

TEST_CASE("forgeries: a picture is smoothed over several goes, at once for a file, and two a go while it will not keep still") {
    Forge forge;
    uc::Gpu& gpu = forge.graphics.gpu;
    const int width = 320, height = 180;
    uc::Texture target = gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(static_cast<bool>(target));
    const auto draw = [&](const uc::Scene& scene, bool moving, bool sharpOnly, int& calls) {
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        frame.moving = moving;
        frame.sharpOnly = sharpOnly;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (calls = 0; calls < 50 && drawn == uc::Drawn::Unfinished; ++calls) drawn = forge.module->render(forge.context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        uc::Image image;
        image.width = width;
        image.height = height;
        REQUIRE(gpu.read(target, image.rgba));
        return image;
    };
    const auto apart = [&](const uc::Image& a, const uc::Image& b, int slack) {
        int count = 0;
        for (size_t i = 0; i < a.rgba.size(); i += 4)
            if (std::abs(int(a.rgba[i]) - int(b.rgba[i])) > slack || std::abs(int(a.rgba[i + 1]) - int(b.rgba[i + 1])) > slack ||
                std::abs(int(a.rgba[i + 2]) - int(b.rgba[i + 2])) > slack)
                ++count;
        return count;
    };
    for (int kind = 0; kind < 4; ++kind) {
        CAPTURE(kind);
        uc::Scene scene = forge.scene(kind);
        int calls = 0;
        // On screen: a sample a go. A moving view makes do with one.
        const uc::Image rough = draw(scene, true, false, calls);
        CHECK(calls == 1);
        const uc::Image still = draw(scene, false, false, calls);
        CHECK(calls == 8);
        // Going to a file: all at once, and the same picture.
        const double world = scene.param("seed", 0.0);
        scene.params["seed"] = world + 1.0;
        draw(scene, false, false, calls);
        scene.params["seed"] = world;
        const uc::Image file = draw(scene, false, true, calls);
        CHECK(calls == 1);
        CHECK(apart(still, file, 0) == 0);
        // The smoothed picture is the rough one with softer edges: most of it is the same.
        CHECK(apart(rough, still, 40) < width * height / 4);
        CHECK(apart(rough, still, 0) > width * height / 200);
        // There is a picture there: many colours, not one.
        int brightest = 0, darkest = 765;
        for (size_t i = 0; i < still.rgba.size(); i += 4) {
            const int sum = still.rgba[i] + still.rgba[i + 1] + still.rgba[i + 2];
            brightest = std::max(brightest, sum);
            darkest = std::min(darkest, sum);
        }
        CHECK(brightest - darkest > 250);
        // Asked for again, it is there already.
        draw(scene, false, false, calls);
        CHECK(calls == 1);
        // Other colours: a different picture, finished again over the same number of goes, and
        // back to the first colours it is the first picture.
        uc::Scene other = scene;
        other.colour.palette = "Ember";
        const uc::Image ember = draw(other, false, false, calls);
        CHECK(calls == 8);
        CHECK(apart(ember, still, 8) > width * height / 10);
        const uc::Image again = draw(scene, false, false, calls);
        CHECK(calls == 8);
        // (The same eight samples, added up starting from another of them: the last digit may differ.)
        CHECK(apart(again, still, 1) == 0);

        // Ambient mode turns a thing in space a little at every call, and cycling colours are new at
        // every call: such a picture is never the same twice, so it is finished at each call, with
        // two samples. When it stops changing the rest follow.
        const bool flatKind = kind == 1 || kind == 3;
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        const auto restless = [&](bool unhurried, double cycle, bool turn, bool recolour) {
            uc::Scene moving = scene;
            moving.colour.cycle = cycle;
            frame.unhurried = unhurried;
            frame.colourPhase = 0.0;
            int finished = 0;
            for (int i = 0; i < 6; ++i) {
                if (turn) moving.view.x += flatKind ? 0.001 * moving.view.height : 0.3;
                if (recolour) frame.colourPhase += 0.002;
                if (forge.module->render(forge.context, moving, frame) == uc::Drawn::Finished) ++finished;
            }
            int more = 0;
            uc::Drawn drawn = uc::Drawn::Unfinished;
            for (; more < 20 && drawn == uc::Drawn::Unfinished; ++more) drawn = forge.module->render(forge.context, moving, frame);
            CHECK(drawn == uc::Drawn::Finished);
            frame.unhurried = false;
            frame.colourPhase = 0.0;
            return std::make_pair(finished, more);
        };
        const auto wandering = restless(true, 0.0, true, false);
        CHECK(wandering.first == 5);   // all but the first, which could not know
        CHECK(wandering.second == 6);  // then the other six samples
        const auto cycling = restless(false, 0.05, false, true);
        CHECK(cycling.first == 5);
        CHECK(cycling.second == 6);
        // A slider dragged (the scene changing, but not of itself) is not called finished meanwhile.
        const auto dragged = restless(false, 0.0, true, false);
        CHECK(dragged.first == 0);
        CHECK(dragged.second == 7);
    }
}
