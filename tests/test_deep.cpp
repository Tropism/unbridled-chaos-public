// Deep zoom: the reference path, and the deep shader against sums done with every digit kept.
#include "Heavy.h"
#include "mandelbrot/DeepReference.h"
#include "mandelbrot/Formula.h"

#include "FieldCheck.h"
#include "kit/BigFixed.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

using uc::BigFixed;
using uc::BigPoint;
using uc::modules::mandelbrot::extendPath;
using uc::modules::mandelbrot::finestPixelFor;
using uc::modules::mandelbrot::furthestLongStep;
using uc::modules::mandelbrot::PathWorker;
using uc::modules::mandelbrot::piecesFor;
using uc::modules::mandelbrot::ReferencePath;
using uc::modules::mandelbrot::startJuliaPath;
using uc::modules::mandelbrot::startPath;

namespace {

const std::atomic<bool> kNeverStop{false};

// The Mandelbrot value of the point c, as field.hlsl gives it, with every sum done in long numbers
// of `pieces` pieces: slow, and as right as can be.
float exactValue(const BigPoint& c, int iterations, int pieces) {
    BigFixed x, y;
    for (int n = 0; n < iterations; ++n) {
        const BigFixed xx = BigFixed::multiply(x, x, pieces);
        const BigFixed yy = BigFixed::multiply(y, y, pieces);
        const BigFixed xy = BigFixed::multiply(x, y, pieces);
        x = xx - yy + c.x;
        y = xy.doubled() + c.y;
        const double dx = x.toDouble(), dy = y.toDouble();
        const double r2 = dx * dx + dy * dy;
        if (r2 > 65536.0) return std::max(0.0f, static_cast<float>(n + 1) + 1.0f - std::log2(0.5f * std::log2(static_cast<float>(r2))));
    }
    return -1.0f;
}

// The value of a point as field.hlsl gives it for z -> z^power + c, with every sum done in long
// numbers: on the map (`point` is c, and z starts at 0) or in a Julia set (`point` is where z
// starts, and c is `constant`). Written apart from DeepReference.cpp and more plainly: the power
// is made by multiplying one at a time. -2 if the sums went wrong.
float exactFamilyValue(bool julia, int power, const BigPoint& point, const BigPoint& constant, int iterations, int pieces) {
    BigFixed x = julia ? point.x : BigFixed(), y = julia ? point.y : BigFixed();
    const BigPoint& c = julia ? constant : point;
    // (While z is no further out than this, z^power fits a long number's whole part with room to spare.)
    const double roomy = std::pow(2.0, 28.0 / power);
    for (int n = 0; n < iterations; ++n) {
        double dx = x.toDouble(), dy = y.toDouble();
        const bool leaving = dx * dx + dy * dy > roomy * roomy;
        if (leaving) {
            // The step that leaves: doubles are enough to say how far it went.
            double zr = dx, zi = dy;
            for (int k = 1; k < power; ++k) {
                const double t = zr * dx - zi * dy;
                zi = zr * dy + zi * dx;
                zr = t;
            }
            dx = zr + c.x.toDouble();
            dy = zi + c.y.toDouble();
        } else {
            BigFixed zr = x, zi = y;
            for (int k = 1; k < power; ++k) {
                const BigFixed t = BigFixed::multiply(zr, x, pieces) - BigFixed::multiply(zi, y, pieces);
                zi = BigFixed::multiply(zr, y, pieces) + BigFixed::multiply(zi, x, pieces);
                zr = t;
            }
            x = zr + c.x;
            y = zi + c.y;
            dx = x.toDouble();
            dy = y.toDouble();
        }
        const double r2 = dx * dx + dy * dy;
        if (r2 > 65536.0) {
            float smooth = std::log2(0.5f * std::log2(static_cast<float>(r2)));
            if (power != 2) smooth /= std::log2(static_cast<float>(power));
            return std::max(0.0f, static_cast<float>(n + 1) + 1.0f - smooth);
        }
        if (leaving) return -2.0f;
    }
    return -1.0f;
}

}  // namespace

TEST_CASE("deep path: paths that can be followed by hand come out to the last digit") {
    // c = i: 0, i, -1 + i, -i, -1 + i, -i, ... for ever, and exactly.
    ReferencePath path = startPath({BigFixed(0.0), BigFixed(1.0)}, 20);
    extendPath(path, 5000, kNeverStop);
    CHECK(path.count() == 5000);
    CHECK_FALSE(path.escaped);
    REQUIRE(path.steps.size() == 5001u * 2);
    CHECK(path.steps[0] == 0.0);
    CHECK(path.steps[1] == 0.0);
    CHECK(path.steps[2] == 0.0);
    CHECK(path.steps[3] == 1.0);
    bool exact = true;
    for (int step = 2; step <= 5000; ++step) {
        const double x = path.steps[step * 2], y = path.steps[step * 2 + 1];
        if (step % 2 == 0 ? (x != -1.0 || y != 1.0) : (x != 0.0 || y != -1.0)) exact = false;
    }
    CHECK(exact);
    CHECK(path.x == BigFixed(-1.0));  // after an even number of steps
    CHECK(path.y == BigFixed(1.0));

    // c = -2: 0, -2, 2, 2, 2, ...
    path = startPath({BigFixed(-2.0), BigFixed(0.0)}, 5);
    extendPath(path, 300, kNeverStop);
    CHECK(path.count() == 300);
    CHECK(path.steps[2] == -2.0);
    CHECK(path.steps[600] == 2.0);

    // c = 1: 0, 1, 2, 5, 26, 677, and 677 is out. The path ends with the step that left.
    path = startPath({BigFixed(1.0), BigFixed(0.0)}, 5);
    extendPath(path, 300, kNeverStop);
    CHECK(path.escaped);
    CHECK(path.count() == 5);
    CHECK(path.steps[10] == 677.0);
    extendPath(path, 600, kNeverStop);  // and stays ended
    CHECK(path.count() == 5);
}

TEST_CASE("deep path: it agrees with plain doubles while those are good enough, and can be carried on") {
    const double cx = -0.743643887037151, cy = 0.131825904205330;
    ReferencePath whole = startPath({BigFixed(cx), BigFixed(cy)}, 12);
    extendPath(whole, 900, kNeverStop);
    REQUIRE(whole.count() == 900);

    // The first steps, before the doubles' rounding has had time to grow.
    double x = 0.0, y = 0.0;
    for (int step = 1; step <= 12; ++step) {
        const double nx = x * x - y * y + cx;
        y = 2.0 * x * y + cy;
        x = nx;
        CAPTURE(step);
        CHECK(whole.steps[step * 2] == doctest::Approx(x).epsilon(1e-11));
        CHECK(whole.steps[step * 2 + 1] == doctest::Approx(y).epsilon(1e-11));
    }

    // In three goes, one of them cut short, it comes to the same path exactly.
    ReferencePath parts = startPath({BigFixed(cx), BigFixed(cy)}, 12);
    extendPath(parts, 250, kNeverStop);
    CHECK(parts.count() == 250);
    const std::atomic<bool> stopAtOnce{true};
    extendPath(parts, 900, stopAtOnce);
    CHECK(parts.count() < 900);
    extendPath(parts, 900, kNeverStop);
    CHECK(parts.count() == 900);
    CHECK(parts.steps == whole.steps);
    CHECK(parts.x == whole.x);
    CHECK(parts.y == whole.y);

    // And in a thread of its own.
    PathWorker worker;
    CHECK_FALSE(worker.busy());
    worker.start(startPath({BigFixed(cx), BigFixed(cy)}, 12), 900);
    CHECK(worker.busy());
    CHECK(worker.count() == 900);
    CHECK(worker.pieces() == 12);
    const ReferencePath made = worker.take();
    CHECK_FALSE(worker.busy());
    CHECK(made.steps == whole.steps);
    worker.start(startPath({BigFixed(cx), BigFixed(cy)}, 30), 2000000);
    worker.abandon();  // comes back at once, and nothing is left running
    CHECK_FALSE(worker.busy());
}

TEST_CASE("deep path: more depth asks for more digits, with room to go further") {
    CHECK(piecesFor(1e-14) >= 4);
    CHECK(piecesFor(1e-300) == BigFixed::kFraction);
    int last = 0;
    for (double pixel = 1e-10; pixel > 1e-300; pixel *= 1e-10) {
        const int pieces = piecesFor(pixel);
        CAPTURE(pixel);
        CHECK(pieces >= last);
        last = pieces;
        // Good for these pixels, and for ones many millions of times finer.
        if (pieces < BigFixed::kFraction) CHECK(finestPixelFor(pieces) <= pixel * 1e-18);
        // A point is kept to far below a pixel.
        const ReferencePath path = startPath({BigFixed(1.0 / 3.0), BigFixed(-2.0 / 7.0)}, pieces);
        CHECK(path.pieces == pieces);
    }
    CHECK(finestPixelFor(BigFixed::kFraction) < 1e-300);
}

TEST_CASE("deep zoom: the shader agrees with sums done to every digit, hundreds of digits down") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) {
        MESSAGE("this graphics card has no double precision: deep zoom is not offered, and not checked");
        return;
    }

    // Around c = i, where the set's threads run through every picture however deep, and the number of
    // steps a point takes grows only slowly with depth. The view is centred a little off i itself.
    const int width = 48, height = 27;
    struct Case {
        double height;
        int iterations;
    };
    // The last is as deep as the program goes: pixels of 1e-300.
    for (const Case& each : {Case{1e-20, 400}, Case{1e-60, 600}, Case{1e-150, 1200}, Case{1e-280, 2000}, Case{27e-300, 2200}}) {
        CAPTURE(each.height);
        uc::Scene scene = module->defaultScene();
        scene.params["iterations"] = each.iterations;
        scene.view = uc::View2D{0.0, 0.0, each.height};
        scene.view.origin = {BigFixed(0.0) + BigFixed(0.31 * each.height), BigFixed(1.0) + BigFixed(-0.17 * each.height)};
        CHECK(module->shortestView(context, scene, 900) < 1e-290);

        std::vector<float> field;
        REQUIRE(module->renderField(context, scene, width, height, field));
        REQUIRE(graphics.shaders.lastError().empty());
        REQUIRE(field.size() == static_cast<size_t>(width) * height);

        const int pieces = piecesFor(each.height / height);
        const BigPoint centre = uc::exactCentre(scene.view);
        int different = 0, inside = 0;
        double worst = 0.0, lowest = 1e30, highest = -1e30;
        for (int py = 0; py < height; ++py) {
            for (int px = 0; px < width; ++px) {
                const uc::Point2D offset = uc::offsetFromPixel(scene.view, width, height, px + 0.5, py + 0.5);
                const BigPoint c{centre.x + BigFixed(offset.x - scene.view.x), centre.y + BigFixed(offset.y - scene.view.y)};
                const float expected = exactValue(c, each.iterations, pieces);
                const float got = field[static_cast<size_t>(py) * width + px];
                if (expected < 0.0f) ++inside;
                if ((expected < 0.0f) != (got < 0.0f)) {
                    ++different;
                    continue;
                }
                if (expected < 0.0f) continue;
                lowest = std::min<double>(lowest, expected);
                highest = std::max<double>(highest, expected);
                worst = std::max<double>(worst, std::fabs(got - expected));
                if (std::fabs(got - expected) > 0.01) ++different;
            }
        }
        CAPTURE(worst);
        CAPTURE(inside);
        CHECK(different == 0);
        // There is a picture there to get right: the values vary across it, and grow with depth.
        CHECK(highest - lowest > 2.0);
        CHECK(lowest > std::log10(1.0 / each.height));
    }
}

TEST_CASE("deep zoom: round a small copy of the set, where every pixel starts measuring again and again, the sums still agree") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) return;

    // "Deep: a lagoon of stars": the middle of the picture is the middle of a small copy, so the path
    // the pixels are measured from comes back to nought over and over, and every pixel that passes
    // close to nought on its own way starts measuring from the path's first step again (the test
    // above, round i, never does that). Few pixels, because each is followed for tens of thousands
    // of steps with every digit.
    const int width = 16, height = 9, iterations = 60000;
    uc::Scene scene = module->defaultScene();
    scene.params["iterations"] = iterations;
    scene.view = uc::View2D{0.0, 0.0, 1.106708857816272e-34};
    REQUIRE(BigFixed::fromDecimal("-0.743667103455510080099770684823943343434625306020444126150271701", scene.view.origin.x));
    REQUIRE(BigFixed::fromDecimal("0.131820035754767511539326730613836433286644134196210971436857579", scene.view.origin.y));

    std::vector<float> field;
    REQUIRE(module->renderField(context, scene, width, height, field));
    REQUIRE(field.size() == static_cast<size_t>(width) * height);
    const int pieces = piecesFor(scene.view.height / height);
    const BigPoint centre = uc::exactCentre(scene.view);
    int different = 0, outside = 0, unsteady = 0;
    double worst = 0.0, lowest = 1e30, highest = -1e30;
    for (int py = 0; py < height; ++py) {
        for (int px = 0; px < width; ++px) {
            const uc::Point2D offset = uc::offsetFromPixel(scene.view, width, height, px + 0.5, py + 0.5);
            const BigPoint c{centre.x + BigFixed(offset.x - scene.view.x), centre.y + BigFixed(offset.y - scene.view.y)};
            const float expected = exactValue(c, iterations, pieces);
            const float got = field[static_cast<size_t>(py) * width + px];
            // Here and there a point sits on a spike far thinner than anything a picture can show:
            // a millionth of a pixel to the side, the true value is tens or hundreds lower. No sum
            // done in sixteen digits can be held to a value there, so a difference at such a point
            // is not counted against the shader. (Measured over 2,304 points of this view: 14 such,
            // and every other point agreeing to the last digit a float holds, though a quarter of
            // them are rough on a smaller scale.)
            const auto onSpike = [&] {
                const BigPoint beside{c.x + BigFixed(1e-6 * scene.view.height / height), c.y};
                return std::fabs(exactValue(beside, iterations, pieces) - expected) > 5.0f;
            };
            if ((expected < 0.0f) != (got < 0.0f)) {
                if (onSpike())
                    ++unsteady;
                else
                    ++different;
                continue;
            }
            if (expected < 0.0f) continue;
            if (std::fabs(got - expected) > 0.05) {
                if (onSpike())
                    ++unsteady;
                else
                    ++different;
                continue;
            }
            ++outside;
            lowest = std::min<double>(lowest, expected);
            highest = std::max<double>(highest, expected);
            worst = std::max<double>(worst, std::fabs(got - expected));
        }
    }
    MESSAGE("round a small copy: " << outside << " of " << width * height << " pixels agree, " << unsteady << " differ on a spike, values "
                                   << lowest << " to " << highest << ", worst difference " << worst);
    CHECK(different == 0);
    CHECK(unsteady <= width * height / 40);
    CHECK(outside > width * height / 2);
    CHECK(highest > 5000.0);  // long paths: thousands of steps before leaving
}

TEST_CASE("deep zoom: where doubles still reach, the deep shader draws what the plain one does") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) return;

    // Scenes with "deep" set are drawn by the deep method at any depth. These are places with all of
    // it: the inside of the set, its edge, and points that come close to 0 again and again.
    const int width = 160, height = 90;
    struct Place {
        double x, y, height;
        int iterations;
    };
    for (const Place& place :
         {Place{-0.75, 0.0, 2.7, 300}, Place{-0.1, 0.8, 0.6, 500}, Place{-0.743643887037151, 0.131825904205330, 3e-6, 3000},
          Place{-0.743643887037151, 0.131825904205330, 3e-9, 5000}, Place{-1.7549, 0.0, 0.02, 2000}}) {
        CAPTURE(place.x);
        CAPTURE(place.height);
        uc::Scene scene = module->defaultScene();
        scene.view = {place.x, place.y, place.height};
        scene.params["iterations"] = place.iterations;
        scene.params["deep"] = 1.0;
        const Agreement a = compareField(*module, context, scene, width, height, kDoubleGrain, 0.02f);
        CAPTURE(a.worst);
        CAPTURE(a.steady);
        CAPTURE(a.inside);
        CHECK(a.steady > a.pixels / 2);
        CHECK(a.different == 0);
    }
}

TEST_CASE("deep zoom: in a window the picture arrives when its path is ready, and is the picture a file would get") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) return;

    uc::Scene scene = module->defaultScene();
    // A small copy of the set with its ring of spirals, thirty-four places down ("Deep: a lagoon of stars").
    scene.view = uc::View2D{0.0, 0.0, 1.106708857816272e-34};
    REQUIRE(BigFixed::fromDecimal("-0.743667103455510080099770684823943343434625306020444126150271701", scene.view.origin.x));
    REQUIRE(BigFixed::fromDecimal("0.131820035754767511539326730613836433286644134196210971436857579", scene.view.origin.y));

    const int width = 160, height = 90;
    uc::Texture target = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(target);
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = width;
    frame.height = height;

    // Frame after frame, as a window does it: never Failed, and Finished before long.
    const auto start = std::chrono::steady_clock::now();
    uc::Drawn drawn = uc::Drawn::Unfinished;
    int frames = 0;
    while (drawn == uc::Drawn::Unfinished && std::chrono::steady_clock::now() - start < std::chrono::seconds(30)) {
        drawn = module->render(context, scene, frame);
        ++frames;
    }
    CAPTURE(frames);
    REQUIRE(drawn == uc::Drawn::Finished);
    std::vector<uint8_t> shown;
    REQUIRE(graphics.gpu.read(target, shown));

    // The same scene drawn in one go for a file (which waits for the path) on its own surface.
    uc::Texture other = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    uc::Frame file = frame;
    file.target = other.target.Get();
    file.surface = uc::Frame::kExportSurface;
    file.sharpOnly = true;
    drawn = uc::Drawn::Unfinished;
    for (int calls = 0; drawn == uc::Drawn::Unfinished && calls < 10000; ++calls) drawn = module->render(context, scene, file);
    REQUIRE(drawn == uc::Drawn::Finished);
    std::vector<uint8_t> saved;
    REQUIRE(graphics.gpu.read(other, saved));
    CHECK(shown == saved);

    // And it is a picture: not one flat colour.
    int different = 0;
    for (size_t i = 4; i < shown.size(); i += 4)
        if (shown[i] != shown[0] || shown[i + 1] != shown[1] || shown[i + 2] != shown[2]) ++different;
    CHECK(different > width * height / 4);

    // A step to the side by a few pixels, deep down, is the same picture moved over: the path is
    // reused, and the pixels line up.
    uc::Scene beside = scene;
    beside.view.x = 16.0 * scene.view.pixelSize(height);
    drawn = uc::Drawn::Unfinished;
    for (int calls = 0; drawn == uc::Drawn::Unfinished && calls < 10000; ++calls) drawn = module->render(context, beside, file);
    REQUIRE(drawn == uc::Drawn::Finished);
    std::vector<uint8_t> moved;
    REQUIRE(graphics.gpu.read(other, moved));
    int mismatched = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 16; x < width; ++x)
            for (int c = 0; c < 3; ++c)
                if (std::abs(int(moved[(static_cast<size_t>(y) * width + x - 16) * 4 + c]) -
                             int(saved[(static_cast<size_t>(y) * width + x) * 4 + c])) > 2)
                    ++mismatched;
    // (All but a few: right at the set's edge a pixel's colour turns on the last digit of its sums,
    // and those digits differ when the same point is reached from a different middle.)
    CHECK(mismatched < width * height * 3 / 200);
}

TEST_CASE("deep zoom: what plain numbers cannot say is left unsaid") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    uc::Scene deep = module->defaultScene();
    deep.view = uc::View2D{0.0, 0.0, 1e-150};
    deep.view.origin = {BigFixed(-0.75) + BigFixed(1e-120), BigFixed(0.1)};

    // The Julia set of a point there remembers the way back as plain numbers: to the same spot, as
    // close in as those can place a view, and no closer.
    uc::Companion set;
    REQUIRE(module->companion(deep, uc::Probe{-0.75, 0.1, false}, set));
    CHECK(set.scene.param("julia", 0.0) == 1.0);
    CHECK(set.scene.param("mapX", 0.0) == -0.75);
    CHECK(set.scene.param("mapY", 0.0) == 0.1);
    CHECK(set.scene.param("mapHeight", 0.0) == doctest::Approx(1e-12));
    uc::Companion back;
    REQUIRE(module->companion(set.scene, uc::Probe{}, back));
    CHECK(back.scene.view.height == doctest::Approx(1e-12));
    CHECK(back.scene.view.origin.isZero());

    // The note beside a picture that deep is about how it comes to be there at all.
    CHECK(module->note(deep) == "deep-zoom");
    CHECK(module->note(set.scene) == "julia");
    CHECK(module->note(module->defaultScene()) == "mandelbrot");

    // No path is drawn for a point that plain numbers cannot tell from its neighbours.
    uc::Overlay over;
    module->overlay(deep, uc::Probe{-0.75, 0.1, true}, over);
    CHECK(over.path.empty());
    CHECK(over.marks.empty());
    CHECK(module->probeTools(deep).overlay.empty());
    CHECK_FALSE(module->probeTools(deep).companion.empty());
    uc::Scene shallow = deep;
    shallow.view = uc::View2D{-0.75, 0.1, 1e-6};
    module->overlay(shallow, uc::Probe{-0.75, 0.1, true}, over);
    CHECK_FALSE(over.path.empty());
    CHECK_FALSE(module->probeTools(shallow).overlay.empty());
}

TEST_CASE("deep zoom: a picture being saved from one deep place does not hold up the window at another") {
    if (leftToAGraphicsCard()) return;
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) return;

    // The picture being saved: large, and heavy.
    uc::Scene saved = module->defaultScene();
    saved.params["iterations"] = 60000.0;
    saved.view = uc::View2D{0.0, 0.0, 1.106708857816272e-34};
    REQUIRE(BigFixed::fromDecimal("-0.743667103455510080099770684823943343434625306020444126150271701", saved.view.origin.x));
    REQUIRE(BigFixed::fromDecimal("0.131820035754767511539326730613836433286644134196210971436857579", saved.view.origin.y));
    uc::Texture file = graphics.gpu.createTexture(640, 360, DXGI_FORMAT_R8G8B8A8_UNORM);
    uc::Frame saving;
    saving.target = file.target.Get();
    saving.width = 640;
    saving.height = 360;
    saving.surface = uc::Frame::kExportSurface;
    saving.sharpOnly = true;
    saving.budgetSeconds = 0.002;

    // The window, meanwhile, at another deep place too far off to share a path: small and light.
    uc::Scene shown = saved;
    shown.params["iterations"] = 4000.0;
    shown.view.origin.x = shown.view.origin.x + BigFixed(1e-20);
    uc::Texture window = graphics.gpu.createTexture(64, 36, DXGI_FORMAT_R8G8B8A8_UNORM);
    uc::Frame showing;
    showing.target = window.target.Get();
    showing.width = 64;
    showing.height = 36;
    showing.budgetSeconds = 0.002;

    // A step of the save, then a frame of the window, as the app takes them.
    uc::Drawn savedYet = uc::Drawn::Unfinished, shownYet = uc::Drawn::Unfinished;
    int turns = 0, windowDoneAt = -1, saveDoneAt = -1;
    const auto start = std::chrono::steady_clock::now();
    while ((savedYet == uc::Drawn::Unfinished || shownYet == uc::Drawn::Unfinished) &&
           std::chrono::steady_clock::now() - start < std::chrono::seconds(60)) {
        ++turns;
        if (savedYet == uc::Drawn::Unfinished) {
            savedYet = module->render(context, saved, saving);
            if (savedYet != uc::Drawn::Unfinished) saveDoneAt = turns;
        }
        if (shownYet == uc::Drawn::Unfinished) {
            shownYet = module->render(context, shown, showing);
            if (shownYet != uc::Drawn::Unfinished) windowDoneAt = turns;
        }
    }
    CAPTURE(turns);
    CAPTURE(windowDoneAt);
    CAPTURE(saveDoneAt);
    CHECK(savedYet == uc::Drawn::Finished);
    CHECK(shownYet == uc::Drawn::Finished);
    // The window had its picture long before the save was through.
    CHECK(windowDoneAt > 0);
    CHECK(windowDoneAt < saveDoneAt);

    // And a wallpaper of the very view the window shows starts from the window's path: its first
    // step already draws, with no path to wait for.
    uc::Scene same = shown;
    uc::Texture copy = graphics.gpu.createTexture(64, 36, DXGI_FORMAT_R8G8B8A8_UNORM);
    uc::Frame copying = showing;
    copying.target = copy.target.Get();
    copying.surface = uc::Frame::kExportSurface;
    copying.sharpOnly = true;
    copying.budgetSeconds = 1.0;
    CHECK(module->render(context, same, copying) == uc::Drawn::Finished);
    std::vector<uint8_t> a, b;
    REQUIRE(graphics.gpu.read(window, a));
    REQUIRE(graphics.gpu.read(copy, b));
    CHECK(a == b);
}

TEST_CASE("deep path: higher powers and Julia sets' paths can be followed by hand too") {
    // The cube, c = i: 0, i, i * i * i + i = 0, i, ... for ever.
    ReferencePath path = startPath({BigFixed(0.0), BigFixed(1.0)}, 20, 3);
    CHECK(path.rule.power == 3);
    CHECK_FALSE(path.rule.julia);
    extendPath(path, 2000, kNeverStop);
    CHECK(path.count() == 2000);
    CHECK_FALSE(path.escaped);
    bool exact = true;
    for (int step = 0; step <= 2000; ++step)
        if (path.steps[step * 2] != 0.0 || path.steps[step * 2 + 1] != (step % 2 ? 1.0 : 0.0)) exact = false;
    CHECK(exact);

    // The fourth power, c = -1: 0, -1, 0, -1, ...
    path = startPath({BigFixed(-1.0), BigFixed(0.0)}, 8, 4);
    extendPath(path, 501, kNeverStop);
    CHECK(path.steps[1000] == 0.0);
    CHECK(path.steps[1002] == -1.0);
    CHECK(path.x == BigFixed(-1.0));

    // The eighth power, c = 1: 0, 1, 2, 257, which is out; and it ends there.
    path = startPath({BigFixed(1.0), BigFixed(0.0)}, 5, 8);
    extendPath(path, 300, kNeverStop);
    CHECK(path.escaped);
    CHECK(path.count() == 3);
    CHECK(path.steps[6] == 257.0);
    // c = 3 + 2i: the second step is (3 + 2i)^8 + 3 + 2i = -239 - 28560i + c, exactly.
    path = startPath({BigFixed(3.0), BigFixed(2.0)}, 5, 8);
    extendPath(path, 300, kNeverStop);
    CHECK(path.escaped);
    CHECK(path.count() == 2);
    CHECK(path.steps[2] == 3.0);
    CHECK(path.steps[4] == -236.0);
    CHECK(path.steps[5] == -28558.0);
    // c = 20: the second step is 20^8 + 20, more than the long numbers' whole part holds, and is
    // worked out in doubles.
    path = startPath({BigFixed(20.0), BigFixed(0.0)}, 5, 8);
    extendPath(path, 300, kNeverStop);
    CHECK(path.escaped);
    CHECK(path.count() == 2);
    CHECK(path.steps[2] == 20.0);
    CHECK(path.steps[4] == doctest::Approx(2.56e10 + 20.0).epsilon(1e-14));
    CHECK(path.steps[5] == 0.0);
    // How far out a step is still done in long numbers: never short of the distance called
    // "escaped" for the square and the cube, whose paths are therefore long numbers throughout.
    CHECK(furthestLongStep(2) > 256.0);
    CHECK(furthestLongStep(3) > 256.0);
    CHECK(furthestLongStep(8) < 256.0);
    CHECK(std::pow(furthestLongStep(8), 8.0) <= 1073741824.0 * 1.0000001);
    CHECK(std::pow(furthestLongStep(8), 8.0) > 65536.0 * 256.0);  // (so the step after it leaves for certain)

    // A Julia set's path starts at its point. c = i, from -i: -i, -1 + i, -i, ... for ever.
    path = startJuliaPath({BigFixed(0.0), BigFixed(-1.0)}, {BigFixed(0.0), BigFixed(1.0)}, 20);
    CHECK(path.rule.julia);
    CHECK(path.rule.power == 2);
    CHECK(path.rule.constant == BigPoint{BigFixed(0.0), BigFixed(1.0)});
    extendPath(path, 3000, kNeverStop);
    CHECK(path.count() == 3000);
    exact = true;
    for (int step = 0; step <= 3000; ++step) {
        const double x = path.steps[step * 2], y = path.steps[step * 2 + 1];
        if (step % 2 == 0 ? (x != 0.0 || y != -1.0) : (x != -1.0 || y != 1.0)) exact = false;
    }
    CHECK(exact);
    // The path of 0 under the same c is the map's path for it, which is what a Julia set's
    // second path is.
    ReferencePath second = startPath({BigFixed(0.0), BigFixed(1.0)}, 20);
    extendPath(second, 10, kNeverStop);
    CHECK(second.steps[0] == 0.0);
    CHECK(second.steps[3] == 1.0);   // i
    CHECK(second.steps[4] == -1.0);  // -1 + i
    // From far outside, the fifth power: 100 goes to ten thousand million at once, in doubles.
    path = startJuliaPath({BigFixed(100.0), BigFixed(0.0)}, {BigFixed(0.25), BigFixed(0.0)}, 6, 5);
    extendPath(path, 50, kNeverStop);
    CHECK(path.escaped);
    CHECK(path.count() == 1);
    CHECK(path.steps[0] == 100.0);
    CHECK(path.steps[2] == doctest::Approx(1e10 + 0.25).epsilon(1e-14));
    // And from just inside: 20 to the fifth is 3,200,000, worked out in long numbers, exactly.
    path = startJuliaPath({BigFixed(20.0), BigFixed(0.0)}, {BigFixed(0.25), BigFixed(0.0)}, 6, 5);
    extendPath(path, 50, kNeverStop);
    CHECK(path.count() == 1);
    CHECK(path.steps[2] == 3200000.25);
    // Carried on in parts, a Julia set's path of a higher power comes to the same.
    ReferencePath whole = startJuliaPath({BigFixed(0.3), BigFixed(0.2)}, {BigFixed(0.4), BigFixed(0.6)}, 9, 3);
    extendPath(whole, 700, kNeverStop);
    ReferencePath parts = startJuliaPath({BigFixed(0.3), BigFixed(0.2)}, {BigFixed(0.4), BigFixed(0.6)}, 9, 3);
    extendPath(parts, 123, kNeverStop);
    extendPath(parts, 700, kNeverStop);
    CHECK(parts.steps == whole.steps);
    CHECK(parts.x == whole.x);
    // Its first steps are what plain doubles give.
    double x = 0.3, y = 0.2;
    for (int step = 1; step <= 8 && step <= whole.count(); ++step) {
        uc::modules::mandelbrot::step(uc::modules::mandelbrot::Formula::Multibrot, 3, x, y, 0.4, 0.6);
        CHECK(whole.steps[step * 2] == doctest::Approx(x).epsilon(1e-10));
        CHECK(whole.steps[step * 2 + 1] == doctest::Approx(y).epsilon(1e-10));
    }
}

TEST_CASE("deep zoom: Julia sets and higher powers agree with sums done in long numbers, hundreds of digits down") {
    if (leftToAGraphicsCard()) return;
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) {
        MESSAGE("this graphics card has no double precision: deep zoom is not offered, and not checked");
        return;
    }

    // Each is a place whose picture has threads in it however deep: a point whose path repeats and
    // pushes its neighbours away. (The digits were worked out in Python with 420 kept.)
    struct Depth {
        double height;
        int iterations;
    };
    struct Case {
        const char* name;
        bool julia;
        int power;
        double cx, cy;  // a Julia set's c
        const char* x;  // the place: on the map a c, in a Julia set a z
        const char* y;
        Depth depths[3];
        bool rough;  // a picture so jagged that some pixels cannot be held to
    };
    const Case cases[] = {
        // The Julia set of i, about -i, which its own path lands on: 0, i, -1 + i, -i, -1 + i, ...
        {"Julia set of i", true, 2, 0.0, 1.0, "0", "-1", {{1e-20, 100}, {1e-150, 500}, {18e-300, 900}}, false},
        // The cube's map, where the path of c lands on a point that stays put (c * c is one less
        // than a cube root of 1).
        {"the cube's map",
         false,
         3,
         0.0,
         0.0,
         "0.3406250193166066401943942440378308889772101025491253031197026326145173773487952343630988949291"
         "399753177594601305713199721022589856485166787850209875432320051377245596544746622989908421817848"
         "790596442109039655926024438112392387197270785544211312078231931407922255067611487612818143545275"
         "285753036705655514199102332647537109979576460400949679",
         "1.2712298784187062391356129910210649767284143282267776782136791436934807913447441969146767160282"
         "631933396985181626638437283262450381644243328982863195606645889473223966573714015302679689506918"
         "934527700571712003809231292205368581525859863376676655240443359592661903330133245688152158896891"
         "887950070201114338828176934784965526429270293502469868",
         {{1e-20, 80}, {1e-150, 300}, {18e-300, 520}},
         false},
        // The same for the eighth power (c to the seventh is one less than an eighth root of 1).
        {"the eighth power's map",
         false,
         8,
         0.0,
         0.0,
         "0.9249025421707857292202180653968530636819138173709137299011070570860354682451572186890699955429"
         "028774185183089750240937709175383639997543156046671195428857341890817077092080583932918843259074"
         "657135949088437381098013676476428541958082118837713332735637373882490211806985639977921920376061"
         "639812271541164675398939509881939324432211571508361493",
         "0.2664598321130291392271252604468627803314571242473560568503058432109031440462105169905207768874"
         "931542077897597166221125235525946804509965121117116822111990555768243675416486644190840871246556"
         "029424044000359681061544551125711041346480853179300858387667291033456745483259380536464303802620"
         "736502383922020018208320671418833702457994175355619279",
         {{1e-20, 80}, {1e-150, 280}, {18e-300, 480}},
         false},
        // Julia sets of the cube and of the eighth power, each about a point that stays put and
        // pushes away. These two have insides as well.
        {"a Julia set of the cube",
         true,
         3,
         0.4,
         0.6,
         "0.9748171505473181301467021570294070987088526161396754467961047468564443486743833098618807278373"
         "239571044491667824392710996690497174898599137066775711224291458424871634571080104378405465279289"
         "134272359733943994149688250914852927210112166690556249707212104935216462400412300627717831080522"
         "222328936054745010269403586865903635564383721203060233",
         "-0.346699601151071086792090521639546472899547091443924677898804359828694810571326749077121104498"
         "415914625273789139931153172639580399609344898716414048714028249259259948741739001284856580564538"
         "075912445278684920680645676536788530723921658413666038808253449489195800123508244641658281995291"
         "9635734639414887797637234742359416219431646588631871965",
         {{1e-20, 160}, {1e-150, 400}, {18e-300, 700}},
         false},
        {"a Julia set of the eighth power",
         true,
         8,
         -0.35,
         0.72,
         "1.0595684494299360412126516008030950294847878362708348722716234941894822635993947112990651003606"
         "018953821992235995473854308488366067334957372507338535615076777288107051785925065914990634678483"
         "882834716557011122009082232022190834663839141286802013198408263734837232682961205672827680160511"
         "507386826305839706957443222945520353990372344691034274",
         "-0.067576004676200393123461628040849262795827237376621728919350826277150014839676565309487132004"
         "359787399117911366860858884451844202343558099558915722851837750920531382960918288668595149354703"
         "484949324297143198012886947114475335936196558966711147966659285047369309807625692209061534130915"
         "8217150206127609772812203634048846984114835166137566899",
         {{1e-20, 60}, {1e-150, 200}, {18e-300, 360}},
         false},
        // A Julia set that is dust, whose path of 0 leaves after 255 steps: every pixel is
        // measured afresh many times. Its picture is jagged beyond any sums' reach in places.
        {"a Julia set that is dust",
         true,
         2,
         -0.8,
         0.156,
         "1.5275031186435346322746079313519161694753124175117324939057282566585686365256957860204218797313"
         "351184801444002570910951865534481777051308796130172927856717641520997246593777747333554733692653"
         "533497725634901756289430561671972800422120905766803724335507079262252218970227856655780324849756"
         "165042660561966897203373935537009812284872684369861315",
         "-0.075912178352287865376456865868742942799734402525730952654506243139459159550421806597174420588"
         "911813206756769732574586094721158660828801112776142780444448191604413522810973643723335613907471"
         "955114540964164395977029874058280091167396580640821604934534492290629684390547754472220629433559"
         "9167893730870193818477939093402694549982808583759515907",
         {{1e-20, 900}, {1e-150, 2700}, {0.0, 0}},
         true},
    };
    const int width = 32, height = 18;
    for (const Case& each : cases) {
        for (const Depth& depth : each.depths) {
            if (depth.height <= 0.0) continue;
            CAPTURE(each.name);
            CAPTURE(depth.height);
            uc::Scene scene = module->defaultScene();
            scene.params["formula"] = each.power == 2 ? 0.0 : 1.0;
            scene.params["power"] = each.power == 2 ? 3.0 : each.power;
            scene.params["julia"] = each.julia ? 1.0 : 0.0;
            scene.params["cx"] = each.cx;
            scene.params["cy"] = each.cy;
            scene.params["iterations"] = depth.iterations;
            module->tidy(scene);
            BigFixed placeX, placeY;
            REQUIRE(BigFixed::fromDecimal(each.x, placeX));
            REQUIRE(BigFixed::fromDecimal(each.y, placeY));
            scene.view = uc::View2D{0.0, 0.0, depth.height};
            scene.view.origin = {placeX + BigFixed(0.31 * depth.height), placeY + BigFixed(-0.17 * depth.height)};
            CHECK(module->shortestView(context, scene, 900) < 1e-290);

            std::vector<float> field;
            REQUIRE(module->renderField(context, scene, width, height, field));
            REQUIRE(graphics.shaders.lastError().empty());
            REQUIRE(field.size() == static_cast<size_t>(width) * height);

            // (More digits than the paths keep, where there are more to be had.)
            const int pieces = std::min(piecesFor(depth.height / height) + 8, BigFixed::kFraction);
            const BigPoint centre = uc::exactCentre(scene.view);
            const BigPoint constant{BigFixed(each.cx), BigFixed(each.cy)};
            const double pixel = depth.height / height;
            int different = 0, inside = 0, held = 0;
            double worst = 0.0, lowest = 1e30, highest = -1e30;
            for (int py = 0; py < height; ++py) {
                for (int px = 0; px < width; ++px) {
                    const uc::Point2D offset = uc::offsetFromPixel(scene.view, width, height, px + 0.5, py + 0.5);
                    const BigPoint at{centre.x + BigFixed(offset.x - scene.view.x), centre.y + BigFixed(offset.y - scene.view.y)};
                    const float expected = exactFamilyValue(each.julia, each.power, at, constant, depth.iterations, pieces);
                    REQUIRE(expected > -1.5f);
                    if (each.rough) {
                        // A pixel is held to only if a ten-millionth of a pixel to the side is the same.
                        const BigPoint beside{at.x + BigFixed(1e-7 * pixel), at.y + BigFixed(1e-7 * pixel)};
                        const float nudged = exactFamilyValue(each.julia, each.power, beside, constant, depth.iterations, pieces);
                        if (std::fabs(nudged - expected) > 0.002f) continue;
                    }
                    ++held;
                    const float got = field[static_cast<size_t>(py) * width + px];
                    if (expected < 0.0f) ++inside;
                    if ((expected < 0.0f) != (got < 0.0f)) {
                        ++different;
                        continue;
                    }
                    if (expected < 0.0f) continue;
                    lowest = std::min<double>(lowest, expected);
                    highest = std::max<double>(highest, expected);
                    worst = std::max<double>(worst, std::fabs(got - expected));
                    if (std::fabs(got - expected) > 0.01) ++different;
                }
            }
            CAPTURE(worst);
            CAPTURE(inside);
            CAPTURE(held);
            CHECK(different == 0);
            CHECK(held >= width * height * 85 / 100);
            // There is a picture there to get right: the values vary across it.
            CHECK(highest - lowest > 2.0);
            CHECK(inside < held);
        }
    }
}

TEST_CASE("deep zoom: where doubles still reach, the deep shader draws Julia sets and higher powers as the plain one does") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) return;

    const int width = 160, height = 90;
    struct Place {
        const char* name;
        int power;  // 2: the square
        bool julia;
        double cx, cy;
        double x, y, height;
        int iterations;
    };
    const Place places[] = {
        {"the cube, whole", 3, false, 0.0, 0.0, 0.0, 0.0, 2.8, 300},
        {"the fifth power, an edge", 5, false, 0.0, 0.0, 0.7, 0.5, 0.4, 500},
        {"the eighth power, whole", 8, false, 0.0, 0.0, 0.0, 0.0, 2.8, 200},
        {"the eighth power, far outside, where the path's second step is done in doubles", 8, false, 0.0, 0.0, 20.0, 0.0, 3.0, 100},
        {"a Julia set that is dust", 2, true, -0.8, 0.156, 0.0, 0.0, 3.2, 500},
        {"the rabbit, whole: a Julia set with an inside", 2, true, -0.123, 0.745, 0.0, 0.0, 3.2, 400},
        {"the rabbit, close to", 2, true, -0.123, 0.745, 0.3, 0.3, 0.02, 1000},
        {"the cauliflower, where points creep", 2, true, 0.25, 0.0, 0.0, 0.0, 3.0, 2000},
        {"a Julia set that is a line (c = -2), whose path of 0 never leaves", 2, true, -2.0, 0.0, 0.0, 0.0, 5.0, 300},
        {"a Julia set of the fourth power", 4, true, 0.5, 0.4, 0.0, 0.0, 3.0, 300},
        {"a Julia set of the eighth power", 8, true, -0.35, 0.72, 0.0, 0.0, 2.6, 200},
        {"a Julia set of the eighth power, far outside, where the first step is done in doubles", 8, true, -0.35, 0.72, 20.0, 0.0, 3.0,
         100},
    };
    for (const Place& place : places) {
        CAPTURE(place.name);
        uc::Scene scene = module->defaultScene();
        scene.params["formula"] = place.power == 2 ? 0.0 : 1.0;
        scene.params["power"] = place.power == 2 ? 3.0 : place.power;
        scene.params["julia"] = place.julia ? 1.0 : 0.0;
        scene.params["cx"] = place.cx;
        scene.params["cy"] = place.cy;
        scene.params["iterations"] = place.iterations;
        module->tidy(scene);
        scene.view = {place.x, place.y, place.height};
        scene.params["deep"] = 1.0;
        const Agreement a = compareField(*module, context, scene, width, height, kDoubleGrain, 0.02f);
        REQUIRE(graphics.shaders.lastError().empty());
        CAPTURE(a.worst);
        CAPTURE(a.steady);
        CAPTURE(a.inside);
        CHECK(a.steady > a.pixels / 2);
        CHECK(a.different == 0);
    }
}

TEST_CASE("deep zoom: a Julia set's picture goes by its c to the last digit, and arrives in a window as it would in a file") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) return;

    // The Julia set of i about -i, forty places down.
    uc::Scene scene = module->defaultScene();
    scene.params["julia"] = 1.0;
    scene.params["cx"] = 0.0;
    scene.params["cy"] = 1.0;
    scene.params["iterations"] = 400;
    scene.view = uc::View2D{0.0, 0.0, 1e-40};
    scene.view.origin = {BigFixed(0.0) + BigFixed(0.31e-40), BigFixed(-1.0) + BigFixed(-0.17e-40)};
    const int width = 96, height = 54;
    std::vector<float> first, other, again;
    REQUIRE(module->renderField(context, scene, width, height, first));
    // The least change a double can make to c: -i is then not on the set at all (it is a millionth of
    // a millionth of a thousandth from where it was, and the picture is 1e-40 high), and every
    // point of the picture leaves together.
    uc::Scene nudged = scene;
    nudged.params["cy"] = std::nextafter(1.0, 2.0);
    REQUIRE(module->renderField(context, nudged, width, height, other));
    REQUIRE(module->renderField(context, scene, width, height, again));
    CHECK(first == again);
    float firstLow = 1e30f, firstHigh = -1e30f, otherLow = 1e30f, otherHigh = -1e30f;
    for (size_t i = 0; i < first.size(); ++i) {
        if (first[i] >= 0.0f) firstLow = std::min(firstLow, first[i]), firstHigh = std::max(firstHigh, first[i]);
        if (other[i] >= 0.0f) otherLow = std::min(otherLow, other[i]), otherHigh = std::max(otherHigh, other[i]);
    }
    CHECK(firstHigh - firstLow > 2.0f);
    CHECK(otherHigh - otherLow < 0.01f);
    CHECK(otherHigh >= 0.0f);

    // Frame after frame, as a window does it: never Failed, and Finished before long; and the
    // same picture as one drawn in one go for a file.
    uc::Texture target = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(target);
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = width;
    frame.height = height;
    // (Sixty places further down, where the paths in hand have too few digits: new ones are made.)
    scene.params["iterations"] = 600;
    scene.view = uc::View2D{0.0, 0.0, 1e-100};
    scene.view.origin = {BigFixed(0.0) + BigFixed(0.31e-100), BigFixed(-1.0) + BigFixed(-0.17e-100)};
    const auto start = std::chrono::steady_clock::now();
    uc::Drawn drawn = uc::Drawn::Unfinished;
    while (drawn == uc::Drawn::Unfinished && std::chrono::steady_clock::now() - start < std::chrono::seconds(30))
        drawn = module->render(context, scene, frame);
    REQUIRE(drawn == uc::Drawn::Finished);
    std::vector<uint8_t> shown, saved;
    REQUIRE(graphics.gpu.read(target, shown));
    uc::Texture file = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    uc::Frame toFile = frame;
    toFile.target = file.target.Get();
    toFile.surface = uc::Frame::kExportSurface;
    toFile.sharpOnly = true;
    drawn = uc::Drawn::Unfinished;
    for (int calls = 0; drawn == uc::Drawn::Unfinished && calls < 10000; ++calls) drawn = module->render(context, scene, toFile);
    REQUIRE(drawn == uc::Drawn::Finished);
    REQUIRE(graphics.gpu.read(file, saved));
    CHECK(shown == saved);
    int unlike = 0;
    for (size_t i = 4; i < shown.size(); i += 4)
        if (shown[i] != shown[0] || shown[i + 1] != shown[1] || shown[i + 2] != shown[2]) ++unlike;
    CHECK(unlike > width * height / 4);

    // The Burning Ship and Newton's method still stop where doubles do; the others go deep, as
    // maps and as Julia sets.
    uc::Scene kind = module->defaultScene();
    CHECK(module->shortestView(context, kind, 900) < 1e-290);
    kind.params["julia"] = 1.0;
    CHECK(module->shortestView(context, kind, 900) < 1e-290);
    kind.params["formula"] = 1.0;
    CHECK(module->shortestView(context, kind, 900) < 1e-290);
    kind.params["julia"] = 0.0;
    CHECK(module->shortestView(context, kind, 900) < 1e-290);
    kind.params["formula"] = 2.0;
    CHECK(module->shortestView(context, kind, 900) > 1e-14);
    kind.params["julia"] = 1.0;
    CHECK(module->shortestView(context, kind, 900) > 1e-14);
    kind.params["formula"] = 3.0;
    CHECK(module->shortestView(context, kind, 900) > 1e-14);
}

TEST_CASE("deep zoom: at the middle of a Julia set, where one step makes differences far smaller, the paths keep the digits that takes") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) return;

    // Each is a Julia set with 0 on it, looked at where its picture passes 0: at 0 itself, beside
    // it, or (the last) at a point that lands there after one step. Two pixels h apart there are
    // about h^power apart a step later, and the picture is only right if the paths are right to
    // that much. The depths of a case are drawn one after another by one module, so that a path
    // made for a shallower view is in hand at the next: it must not be taken for good enough.
    struct Depth {
        double height;
        int iterations;
    };
    struct Case {
        const char* name;
        int power;
        double cx, cy;
        const char* x;
        double besideX, besideY;  // how far from that point the view's middle is, in view heights
        std::vector<Depth> depths;
    };
    const Case cases[] = {
        {"the line (c = -2) beside 0", 2, -2.0, 0.0, "0", 0.31, -0.17, {{8e-14, 300}, {1e-24, 300}, {1e-34, 400}, {1e-100, 700}}},
        {"c = -1.8 at 0 itself", 2, -1.8, 0.0, "0", 0.0, 0.0, {{1e-36, 900}, {1e-100, 1700}, {1e-140, 2200}}},
        {"c = -1.8 beside 0", 2, -1.8, 0.0, "0", 0.31, -0.17, {{1e-40, 900}}},
        {"the fourth power, c = -1.25, beside 0", 4, -1.25, 0.0, "0", 0.31, -0.17, {{8e-14, 600}, {1e-30, 1000}, {1e-60, 1700}}},
        {"the dendrite (c = i) beside 0", 2, 0.0, 1.0, "0", 0.31, -0.17, {{1e-60, 700}}},
        {"the line (c = -2) beside the square root of 2",
         2,
         -2.0,
         0.0,
         "1."
         "414213562373095048801688724209698078569671875376948073176679737990732478462107038850387534327641572735013846230912297024924836055"
         "850737212644121497099935831413222665927505592755799950501152782060571470109559971605970274534596862014728517418640889198609552329"
         "2304843087143214508397626036279952514079896872533965463318088296406206152583523950",
         0.31,
         -0.17,
         {{1e-40, 400}, {1e-100, 700}}},
    };
    const int width = 16, height = 9;
    for (const Case& each : cases) {
        for (const Depth& depth : each.depths) {
            CAPTURE(each.name);
            CAPTURE(depth.height);
            uc::Scene scene = module->defaultScene();
            scene.params["formula"] = each.power == 2 ? 0.0 : 1.0;
            scene.params["power"] = each.power == 2 ? 3.0 : each.power;
            scene.params["julia"] = 1.0;
            scene.params["cx"] = each.cx;
            scene.params["cy"] = each.cy;
            scene.params["iterations"] = depth.iterations;
            module->tidy(scene);
            BigFixed placeX;
            REQUIRE(BigFixed::fromDecimal(each.x, placeX));
            scene.view = uc::View2D{0.0, 0.0, depth.height};
            scene.view.origin = {placeX + BigFixed(each.besideX * depth.height), BigFixed(each.besideY * depth.height)};
            // (A picture this size may go this deep here.)
            CHECK(module->shortestView(context, scene, height) <= depth.height);

            std::vector<float> field;
            REQUIRE(module->renderField(context, scene, width, height, field));
            REQUIRE(graphics.shaders.lastError().empty());
            REQUIRE(field.size() == static_cast<size_t>(width) * height);

            // The sums to hold it to keep every digit a long number has: far more than a pixel's
            // size calls for, as this needs.
            const int pieces = BigFixed::kFraction;
            const BigPoint centre = uc::exactCentre(scene.view);
            const BigPoint constant{BigFixed(each.cx), BigFixed(each.cy)};
            int different = 0, inside = 0;
            double worst = 0.0, lowest = 1e30, highest = -1e30;
            for (int py = 0; py < height; ++py) {
                for (int px = 0; px < width; ++px) {
                    const uc::Point2D offset = uc::offsetFromPixel(scene.view, width, height, px + 0.5, py + 0.5);
                    const BigPoint at{centre.x + BigFixed(offset.x - scene.view.x), centre.y + BigFixed(offset.y - scene.view.y)};
                    const float expected = exactFamilyValue(true, each.power, at, constant, depth.iterations, pieces);
                    REQUIRE(expected > -1.5f);
                    const float got = field[static_cast<size_t>(py) * width + px];
                    if (expected < 0.0f) ++inside;
                    if ((expected < 0.0f) != (got < 0.0f)) {
                        ++different;
                        continue;
                    }
                    if (expected < 0.0f) continue;
                    lowest = std::min<double>(lowest, expected);
                    highest = std::max<double>(highest, expected);
                    worst = std::max<double>(worst, std::fabs(got - expected));
                    if (std::fabs(got - expected) > 0.01) ++different;
                }
            }
            CAPTURE(worst);
            CAPTURE(inside);
            CAPTURE(lowest);
            CAPTURE(highest);
            CHECK(different == 0);
            // There is a picture there to get right: the values vary across it. (Nothing is inside
            // but, with c on the real line and the view's middle at 0, the one row of pixels
            // that lies on that line.)
            CHECK(highest - lowest > 2.0);
            CHECK(inside <= width);
        }
    }
}

TEST_CASE("deep zoom: at the middle of a Julia set the zoom ends sooner, and the last picture before it does is still right") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);
    if (!graphics.gpu.doubles()) return;

    uc::Scene scene = module->defaultScene();
    scene.params["julia"] = 1.0;
    scene.params["cx"] = -1.8;
    scene.params["cy"] = 0.0;
    scene.params["iterations"] = 2400;
    module->tidy(scene);
    scene.view = uc::View2D{0.0, 0.0, 1e-100};

    // At 0 itself a pixel of 1e-150 is about 1e-300 from its neighbour one step later, and the
    // deep method's doubles end there: half the digits it has elsewhere.
    const double atMiddle = module->shortestView(context, scene, 900);
    CHECK(atMiddle > 1e-147);
    CHECK(atMiddle < 1e-145);
    // A little way off, the step shrinks differences less, and the view may go deeper.
    scene.view.origin = {BigFixed(1e-120), BigFixed(0.0)};
    const double nearMiddle = module->shortestView(context, scene, 900);
    CHECK(nearMiddle > 1e-180);
    CHECK(nearMiddle < 1e-170);
    // Anywhere else in the same set, all the way.
    scene.view.origin = {BigFixed(0.5), BigFixed(0.0)};
    CHECK(module->shortestView(context, scene, 900) < 1e-290);
    // A higher power shrinks them more.
    uc::Scene eighth = scene;
    eighth.params["formula"] = 1.0;
    eighth.params["power"] = 8.0;
    module->tidy(eighth);
    eighth.view = uc::View2D{0.0, 0.0, 1e-20};
    const double eighthMiddle = module->shortestView(context, eighth, 900);
    CHECK(eighthMiddle > 1e-34);
    CHECK(eighthMiddle < 1e-31);
    // The map has no such place: it goes all the way at 0 too.
    uc::Scene map = scene;
    map.params["julia"] = 0.0;
    module->tidy(map);
    map.view = uc::View2D{0.0, 0.0, 1e-100};
    CHECK(module->shortestView(context, map, 900) < 1e-290);

    // The deepest picture there is at 0: still the picture long sums give.
    const int width = 16, height = 9;
    scene.view = uc::View2D{0.0, 0.0, 1e-100};
    scene.view.height = module->shortestView(context, scene, height) * 1.001;
    CHECK(scene.view.height < 1e-147);
    std::vector<float> field;
    REQUIRE(module->renderField(context, scene, width, height, field));
    REQUIRE(field.size() == static_cast<size_t>(width) * height);
    const BigPoint centre = uc::exactCentre(scene.view);
    const BigPoint constant{BigFixed(-1.8), BigFixed(0.0)};
    int different = 0, inside = 0;
    double lowest = 1e30, highest = -1e30;
    for (int py = 0; py < height; ++py) {
        for (int px = 0; px < width; ++px) {
            const uc::Point2D offset = uc::offsetFromPixel(scene.view, width, height, px + 0.5, py + 0.5);
            const BigPoint at{centre.x + BigFixed(offset.x - scene.view.x), centre.y + BigFixed(offset.y - scene.view.y)};
            const float expected = exactFamilyValue(true, 2, at, constant, 2400, BigFixed::kFraction);
            const float got = field[static_cast<size_t>(py) * width + px];
            REQUIRE(expected > -1.5f);
            // (The middle row lies on the real line, which never leaves.)
            if (expected < 0.0f) {
                ++inside;
                if (got >= 0.0f) ++different;
                continue;
            }
            lowest = std::min<double>(lowest, expected);
            highest = std::max<double>(highest, expected);
            if (std::fabs(got - expected) > 0.01) ++different;
        }
    }
    CAPTURE(lowest);
    CAPTURE(highest);
    CHECK(different == 0);
    CHECK(inside == width);
    CHECK(highest - lowest > 2.0);
}
