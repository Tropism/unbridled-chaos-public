// The attractor pictures: the maps' sums, the numbers picked at random, and the picture the graphics
// card builds up against the same thing counted on the processor.
#include "FieldCheck.h"
#include "density/Maps.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

using namespace uc::modules::density;

namespace {

Numbers knownGood(int map) {
    const MapInfo& info = mapInfo(map);
    return {info.a, info.b, info.c, info.d};
}

}  // namespace

TEST_CASE("density: each map's sum, at a point worked out by hand") {
    // With a = 1, b = 2, c = 3, d = 4 at the point (0.5, -0.25).
    const double a = 1.0, b = 2.0, c = 3.0, d = 4.0, x0 = 0.5, y0 = -0.25;
    double x = x0, y = y0;
    applyMap(kClifford, a, b, c, d, x, y);
    CHECK(x == doctest::Approx(std::sin(-0.25) + 3.0 * std::cos(0.5)));  // sin(a y) + c cos(a x)
    CHECK(y == doctest::Approx(std::sin(1.0) + 4.0 * std::cos(-0.5)));   // sin(b x) + d cos(b y)
    CHECK(x == doctest::Approx(2.385343726));
    CHECK(y == doctest::Approx(4.351801232));

    x = x0, y = y0;
    applyMap(kDeJong, a, b, c, d, x, y);
    CHECK(x == doctest::Approx(std::sin(-0.25) - std::cos(1.0)));  // sin(a y) - cos(b x)
    CHECK(y == doctest::Approx(std::sin(1.5) - std::cos(-1.0)));   // sin(c x) - cos(d y)
    CHECK(x == doctest::Approx(-0.787706265));
    CHECK(y == doctest::Approx(0.457192681));

    x = x0, y = y0;
    applyMap(kSvensson, a, b, c, d, x, y);
    CHECK(x == doctest::Approx(4.0 * std::sin(0.5) - std::sin(-0.5)));  // d sin(a x) - sin(b y)
    CHECK(y == doctest::Approx(3.0 * std::cos(0.5) + std::cos(-0.5)));  // c cos(a x) + cos(b y)
    CHECK(x == doctest::Approx(2.397127693));
    CHECK(y == doctest::Approx(3.510330248));

    x = x0, y = y0;
    applyMap(kDream, a, b, c, d, x, y);
    CHECK(x == doctest::Approx(std::sin(-0.5) + 3.0 * std::sin(1.0)));   // sin(b y) + c sin(b x)
    CHECK(y == doctest::Approx(std::sin(0.5) + 4.0 * std::sin(-0.25)));  // sin(a x) + d sin(a y)
    CHECK(x == doctest::Approx(2.044987416));
    CHECK(y == doctest::Approx(-0.510190298));
}

TEST_CASE("density: the numbers each map starts with give chaos, spread over a good part of its box") {
    for (int map = 0; map < kMaps; ++map) {
        CAPTURE(map);
        const Numbers n = knownGood(map);
        const Measured m = measure(map, n, 20000);
        CHECK(m.finite);
        CHECK(m.stretch > 0.2);
        CHECK(m.fill > 0.3);
        CHECK(worthLooking(m));
        // Nothing ever lands outside the box the sums allow.
        double x = 0.0, y = 0.0;
        furthest(map, n, x, y);
        CHECK(m.left >= -x - 1e-9);
        CHECK(m.right <= x + 1e-9);
        CHECK(m.bottom >= -y - 1e-9);
        CHECK(m.top <= y + 1e-9);
        CHECK(m.right - m.left > 1.0);
        CHECK(m.top - m.bottom > 1.0);
    }
}

TEST_CASE("density: numbers that give nothing to look at are told apart") {
    // Small numbers: the point is drawn in to one place and stays there.
    const Measured still = measure(kClifford, {0.1, 0.1, 0.1, 0.1});
    CHECK(still.stretch < 0.0);
    CHECK_FALSE(worthLooking(still));
    // A De Jong setting that settles into a short loop: a few dots.
    const Measured loop = measure(kDeJong, {0.5, 0.5, 0.5, 0.5});
    CHECK_FALSE(worthLooking(loop));
}

TEST_CASE("density: Surprise me picks numbers worth looking at, different each time, the same for the same turn") {
    for (int map = 0; map < kMaps; ++map) {
        CAPTURE(map);
        std::set<std::vector<double>> seen;
        for (int turn = 1; turn <= 25; ++turn) {
            CAPTURE(turn);
            const Numbers n = randomNumbers(map, turn);
            const Numbers again = randomNumbers(map, turn);
            CHECK(n.a == again.a);
            CHECK(n.b == again.b);
            CHECK(n.c == again.c);
            CHECK(n.d == again.d);
            for (double v : {n.a, n.b, n.c, n.d}) {
                CHECK(std::fabs(v) <= kWidestNumber);
                CHECK(std::round(v * 1000.0) / 1000.0 == v);  // three places: what the sliders show is what is used
            }
            CHECK(worthLooking(measure(map, n)));
            seen.insert({n.a, n.b, n.c, n.d});
        }
        CHECK(seen.size() == 25);
    }
}

TEST_CASE("density: the picture the card builds up is the one the processor counts") {
    // The card moves a million points by the shader's copy of each map, in floats; here one point is
    // moved four million times by Maps.h, in doubles. Chaos means no two such runs visit the same
    // places in the same order, but both fill in the same picture: the share of visits each part of
    // it gets must agree.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("density");
    REQUIRE(module != nullptr);
    const int width = 64, height = 36;
    static const char* const kPrefixes[kMaps] = {"clifford", "dejong", "svensson", "dream"};
    for (int map = 0; map < kMaps; ++map) {
        CAPTURE(map);
        uc::Scene scene = module->defaultScene();
        scene.params["map"] = map;
        scene.view = module->openingView(scene);
        std::vector<float> field;
        REQUIRE(module->renderField(context, scene, width, height, field, 1));
        REQUIRE(field.size() == static_cast<size_t>(width) * height);
        double total = 0.0;
        for (float v : field) total += v;
        REQUIRE(total > 0.0);

        // The same numbers the card was given: the scene's, as floats.
        Numbers n;
        double* each[4] = {&n.a, &n.b, &n.c, &n.d};
        for (int i = 0; i < 4; ++i)
            *each[i] = static_cast<float>(scene.param(std::string(kPrefixes[map]) + static_cast<char>('A' + i), 99.0));
        CHECK(n.a == doctest::Approx(mapInfo(map).a));

        // Every point lands in the opening view, so the pixels' shares add up to the whole.
        const Measured m = measure(map, n, 20000);
        const double box = (m.right - m.left) * (m.top - m.bottom), pixel = scene.view.height / height;
        CHECK(total * pixel * pixel / box == doctest::Approx(1.0).epsilon(0.01));

        std::vector<double> counted(field.size(), 0.0);
        double x = 0.1, y = 0.1, inside = 0.0;
        for (int i = 0; i < 500; ++i) applyMap(map, n.a, n.b, n.c, n.d, x, y);
        const int goes = 4000000;
        for (int i = 0; i < goes; ++i) {
            applyMap(map, n.a, n.b, n.c, n.d, x, y);
            const uc::Point2D at = uc::pixelFromPlane(scene.view, width, height, x, y);
            const int px = static_cast<int>(std::floor(at.x)), py = static_cast<int>(std::floor(at.y));
            if (px < 0 || px >= width || py < 0 || py >= height) continue;
            counted[static_cast<size_t>(py) * width + px] += 1.0;
            inside += 1.0;
        }
        CHECK(inside == goes);
        double apart = 0.0, busiest = 0.0;
        for (size_t i = 0; i < field.size(); ++i) {
            apart += std::fabs(field[i] / total - counted[i] / inside);
            busiest = std::max(busiest, counted[i] / inside);
        }
        CAPTURE(apart);
        CHECK(apart < 0.03);   // the shares differ by under 3% of the whole, all told
        CHECK(busiest < 0.2);  // and it is a picture, not everything in one pixel
        MESSAGE("map " << map << ": shares apart by " << apart << " in all");
    }
}

TEST_CASE("density: the module's settings, its button and its views") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("density");
    REQUIRE(module != nullptr);
    CHECK(module->smoothsItself());
    CHECK(module->viewKind(module->defaultScene()) == uc::ViewKind::Plane);
    uc::Scene scene = module->defaultScene();

    // The opening view holds the whole attractor.
    const Measured m = measure(kClifford, knownGood(kClifford), 20000);
    const uc::View2D opening = module->openingView(scene);
    CHECK(opening.y + opening.height * 0.5 > m.top);
    CHECK(opening.y - opening.height * 0.5 < m.bottom);
    CHECK(opening.x + opening.height * 0.5 * 16.0 / 9.0 > m.right);
    CHECK(opening.x - opening.height * 0.5 * 16.0 / 9.0 < m.left);
    CHECK(opening.height < (m.top - m.bottom) * 1.6);

    // Surprise me: other numbers, so another picture, with a view of its own.
    uc::Scene pressed = scene;
    module->pressed(pressed, "surprise");
    module->tidy(pressed);
    CHECK_FALSE(module->samePicture(scene, pressed));
    CHECK(pressed.param("turn", 0.0) == 1.0);
    CHECK(pressed.param("cliffordA", 99.0) != scene.param("cliffordA", 99.0));
    CHECK(pressed.param("dejongA", 99.0) == scene.param("dejongA", 99.0));  // only the map on screen changes
    uc::Scene twice = pressed;
    module->pressed(twice, "surprise");
    CHECK_FALSE(module->samePicture(pressed, twice));

    // Colours and brightness do not make it another picture; a number does.
    uc::Scene brighter = scene;
    brighter.params["brightness"] = 3.0;
    brighter.params["colourBy"] = 1.0;
    CHECK(module->samePicture(scene, brighter));
    uc::Scene nudged = scene;
    nudged.params["cliffordB"] = scene.param("cliffordB", 0.0) + 0.01;
    CHECK_FALSE(module->samePicture(scene, nudged));

    // A taller picture has finer pixels, so it cannot be zoomed as far.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    CHECK(module->shortestView(context, uc::Scene{}, 1440) > 0.0);
    CHECK(module->shortestView(context, uc::Scene{}, 4961) > module->shortestView(context, uc::Scene{}, 1440) * 3.0);
}

TEST_CASE("density: a point that settles is counted in the one pixel it settles in") {
    // With small numbers Clifford's map draws every point in to one resting place. That makes a sharp
    // check of where the card puts a point: the whole count belongs in the pixel that place is in, and
    // a picture turned over, slid or scaled by even one pixel would put it elsewhere.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("density");
    REQUIRE(module != nullptr);
    const int width = 64, height = 36;
    uc::Scene scene = module->defaultScene();
    scene.params["map"] = kClifford;
    const double tiny = static_cast<float>(0.1);  // as the card has it
    for (const char* id : {"cliffordA", "cliffordB", "cliffordC", "cliffordD"}) scene.params[id] = tiny;
    module->tidy(scene);
    double x = 0.1, y = 0.1;
    for (int i = 0; i < 2000; ++i) applyMap(kClifford, tiny, tiny, tiny, tiny, x, y);
    double nextX = x, nextY = y;
    applyMap(kClifford, tiny, tiny, tiny, tiny, nextX, nextY);
    REQUIRE(std::abs(nextX - x) < 1e-12);
    REQUIRE(std::abs(nextY - y) < 1e-12);

    // Not worth looking at, and Surprise me would never choose it; but it must still be drawn, and end.
    const Measured m = measure(kClifford, Numbers{tiny, tiny, tiny, tiny});
    CHECK(!worthLooking(m));
    const uc::View2D opening = module->openingView(scene);
    CHECK(opening.height >= 0.25);
    CHECK(opening.height < 4.0);

    // A view with the resting place at the middle of pixel (40, 11): off centre both ways, so that a
    // picture mirrored either way is caught.
    const int column = 40, row = 11;
    scene.view.height = 1.0;
    const double pixel = scene.view.height / height;
    scene.view.x = x - (column + 0.5 - width * 0.5) * pixel;
    scene.view.y = y + (row + 0.5 - height * 0.5) * pixel;
    const uc::Point2D at = uc::pixelFromPlane(scene.view, width, height, x, y);
    REQUIRE(at.x == doctest::Approx(column + 0.5));
    REQUIRE(at.y == doctest::Approx(row + 0.5));
    std::vector<float> field;
    REQUIRE(module->renderField(context, scene, width, height, field, 1));
    REQUIRE(field.size() == static_cast<size_t>(width) * height);
    double there = 0.0, elsewhere = 0.0;
    for (int py = 0; py < height; ++py)
        for (int px = 0; px < width; ++px) (px == column && py == row ? there : elsewhere) += field[static_cast<size_t>(py) * width + px];
    CHECK(there > 0.0);
    CHECK(elsewhere == 0.0);

    // And with every number at nothing, where each point goes to the middle and stays.
    for (const char* id : {"cliffordA", "cliffordB", "cliffordC", "cliffordD"}) scene.params[id] = 0.0;
    module->tidy(scene);
    scene.view = module->openingView(scene);
    CHECK(scene.view.height >= 0.25);
    REQUIRE(module->renderField(context, scene, width, height, field, 1));
    double all = 0.0;
    for (float v : field) all += v;
    CHECK(all > 0.0);
}
