#include "mandelbrot/Formula.h"

#include "FieldCheck.h"

#include <cmath>
#include <memory>
#include <vector>

using uc::modules::mandelbrot::automaticIterations;

using uc::modules::mandelbrot::Recipe;

namespace {

// The plain Mandelbrot set's value at c = (x, y).
float mandelbrotValue(double x, double y, int iterations) {
    Recipe recipe;
    recipe.iterations = iterations;
    return uc::modules::mandelbrot::escapeValue<double>(recipe, x, y);
}

}  // namespace

TEST_CASE("mandelbrot formula: points known to be inside the set never escape") {
    // The last three are in none of the regions the formula has a shortcut for: the tip of the "needle",
    // and the middles of the largest bulb above the body and of the small copy of the set on the needle.
    const double inside[][2] = {{0.0, 0.0}, {-1.0, 0.0}, {-0.5, 0.5},           {0.25, 0.0},   {-0.75, 0.0},
                                {0.0, 0.5}, {-2.0, 0.0}, {-0.122561, 0.744862}, {-1.7549, 0.0}};
    for (const auto& c : inside) {
        CAPTURE(c[0]);
        CAPTURE(c[1]);
        CHECK(mandelbrotValue(c[0], c[1], 5000) == -1.0f);
    }
}

TEST_CASE("mandelbrot formula: points outside escape, sooner the further out they are") {
    CHECK(mandelbrotValue(2.5, 0.0, 100) >= 0.0f);
    CHECK(mandelbrotValue(0.26, 0.0, 1000) > 0.0f);       // just past the cusp: escapes, but slowly
    CHECK(mandelbrotValue(-2.01, 0.0, 1000) > 0.0f);      // just past the left tip
    CHECK(mandelbrotValue(1000.0, 1000.0, 100) == 0.0f);  // never below 0, however far out

    float previous = mandelbrotValue(0.3, 0.0, 1000);
    for (double x = 0.35; x < 2.0; x += 0.05) {
        const float value = mandelbrotValue(x, 0.0, 1000);
        CAPTURE(x);
        CHECK(value < previous);
        previous = value;
    }
}

TEST_CASE("mandelbrot formula: the count is smooth, with no steps between neighbouring points") {
    // Along a line well outside the set, the whole-number escape count jumps by 1 now and then. The
    // smoothed value must not: a tiny move changes it by a tiny amount.
    float previous = mandelbrotValue(0.5, 0.5, 1000);
    float largestStep = 0.0f;
    for (int i = 1; i <= 2000; ++i) {
        const float value = mandelbrotValue(0.5 + i * 0.001, 0.5, 1000);
        largestStep = std::max(largestStep, std::fabs(value - previous));
        previous = value;
    }
    CHECK(largestStep < 0.05f);
    CHECK(mandelbrotValue(0.5, 0.5, 1000) - mandelbrotValue(2.5, 0.5, 1000) > 2.0f);  // though it did cross several whole counts
}

TEST_CASE("mandelbrot formula: too few iterations calls a slow escaper \"inside\"; enough finds it out") {
    // Just right of the cusp of the heart shape, where points creep along for hundreds of steps before leaving.
    CHECK(mandelbrotValue(0.2501, 0.0, 100) == -1.0f);
    const float value = mandelbrotValue(0.2501, 0.0, 1000);
    CHECK(value > 250.0f);
    CHECK(value < 400.0f);
}

TEST_CASE("mandelbrot formula: the picture is a mirror image about the horizontal axis") {
    for (double x = -2.0; x <= 0.5; x += 0.137) {
        for (double y = 0.01; y <= 1.2; y += 0.093) {
            CAPTURE(x);
            CAPTURE(y);
            CHECK(mandelbrotValue(x, y, 500) == mandelbrotValue(x, -y, 500));
        }
    }
}

TEST_CASE("mandelbrot: automatic iterations start modest and grow with depth") {
    CHECK(automaticIterations(3.0) == 256);
    CHECK(automaticIterations(100.0) == 256);  // zoomed out: no fewer
    CHECK(automaticIterations(2.7) >= 256);
    CHECK(automaticIterations(2.7) < 270);
    int previous = automaticIterations(3.0);
    for (double height = 1.0; height > 1e-13; height *= 0.1) {
        const int now = automaticIterations(height);
        CAPTURE(height);
        CHECK(now > previous);
        previous = now;
    }
    CHECK(automaticIterations(3e-12) > 5000);
    CHECK(automaticIterations(3e-12) < 20000);
    CHECK(automaticIterations(1e-300) == 100000);  // capped
}

TEST_CASE("mandelbrot: the graphics card and the processor work out the same field") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module != nullptr);
    uc::Scene scene = module->defaultScene();

    // For the comparison to mean something, enough of the picture must be steady, and what is steady
    // must not be all one thing: `spread` is how far apart the lowest and highest outside values must be.
    auto check = [&](int width, int height, double grain, float allowed, double steadyShare, double spread, int coarseness = 1) {
        const Agreement a = compareField(*module, context, scene, width, height, grain, allowed, coarseness);
        CHECK(a.steady > a.pixels * steadyShare);
        CHECK(a.highest - a.lowest > spread);
        CHECK(a.different == 0);
        return a;
    };

    SUBCASE("the opening view (single precision on the card)") {
        const Agreement a = check(160, 90, kSingleGrain, 0.02f, 0.9, 20.0);
        CHECK(a.inside > 1000);             // the body of the set
        CHECK(a.steady - a.inside > 5000);  // and plenty outside it
    }
    SUBCASE("a picture whose width and height are not multiples of anything") {
        check(157, 83, kSingleGrain, 0.02f, 0.9, 20.0);
    }
    SUBCASE("off-centre, where a mistake in the up/down or left/right sense would show") {
        scene.view = {-0.1, 0.8, 0.6};
        const Agreement a = check(160, 90, kSingleGrain, 0.02f, 0.8, 20.0);
        CHECK(a.inside > 1000);
    }
    SUBCASE("the rough field a moving view is shown: each block holds the value at its own middle") {
        check(160, 90, kSingleGrain, 0.02f, 0.9, 20.0, 4);
        check(157, 83, kSingleGrain, 0.02f, 0.9, 20.0, 3);  // blocks cut off at the right and bottom edges
        check(157, 83, kSingleGrain, 0.02f, 0.9, 5.0, 16);  // the coarsest: 10 x 6 blocks, so less variety
    }
    // (Graphics without double precision leave what follows to the processor: the same tests hold.)
    SUBCASE("a million times in (double precision on the card)") {
        scene.view = {-0.743643887037151, 0.131825904205330, 3e-6};
        check(160, 90, kDoubleGrain, 0.01f, 0.5, 100.0);
    }
    SUBCASE("a billion times in, where single precision would show nothing but blocks") {
        scene.view = {-0.743643887037151, 0.131825904205330, 3e-9};
        check(160, 90, kDoubleGrain, 0.01f, 0.3, 100.0);
    }
    SUBCASE("the rough field in double precision") {
        scene.view = {-0.743643887037151, 0.131825904205330, 3e-6};
        check(157, 83, kDoubleGrain, 0.01f, 0.5, 100.0, 4);
    }
    SUBCASE("a chosen iteration limit is honoured") {
        scene.view = {-0.743643887037151, 0.131825904205330, 3e-6};
        scene.params["iterations"] = 300.0;
        CHECK(module->effective(scene, "iterations") == 300.0);
        const Agreement a = check(160, 90, kDoubleGrain, 0.01f, 0.5, 20.0);
        CHECK(a.highest < 301.0);
        CHECK(a.inside > 100);  // points that would escape later are counted as inside at this limit
    }
}

TEST_CASE("mandelbrot: a finished picture is drawn in full, and drawing it again changes nothing") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module != nullptr);
    const uc::Scene scene = module->defaultScene();

    const int width = 320, height = 180;
    uc::Texture target = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(target);
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = width;
    frame.height = height;

    auto finish = [&](const uc::Scene& which) {
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (int calls = 0; drawn == uc::Drawn::Unfinished && calls < 1000; ++calls) drawn = module->render(context, which, frame);
        return drawn;
    };
    REQUIRE(finish(scene) == uc::Drawn::Finished);
    std::vector<uint8_t> first, second;
    REQUIRE(graphics.gpu.read(target, first));

    // The centre of the opening view is inside the set: black. The corners are far outside: coloured.
    auto pixel = [&](int x, int y) { return &first[(static_cast<size_t>(y) * width + x) * 4]; };
    CHECK(pixel(width / 2, height / 2)[0] + pixel(width / 2, height / 2)[1] + pixel(width / 2, height / 2)[2] == 0);
    CHECK(pixel(2, 2)[0] + pixel(2, 2)[1] + pixel(2, 2)[2] > 0);
    CHECK(pixel(2, 2)[3] == 255);

    CHECK(module->render(context, scene, frame) == uc::Drawn::Finished);  // already finished: nothing more to do
    REQUIRE(graphics.gpu.read(target, second));
    CHECK(first == second);

    // A moving frame of another view, then still frames of the first, end at the same picture.
    frame.moving = true;
    uc::Scene nudged = scene;
    nudged.view.x += 0.01;
    CHECK(module->render(context, nudged, frame) != uc::Drawn::Failed);
    frame.moving = false;
    REQUIRE(finish(scene) == uc::Drawn::Finished);
    REQUIRE(graphics.gpu.read(target, second));
    CHECK(first == second);

    // With nowhere to draw, it says so.
    frame.target = nullptr;
    CHECK(module->render(context, scene, frame) == uc::Drawn::Failed);
}
