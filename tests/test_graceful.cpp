// What the program does on a PC whose graphics lack something: it says so, carries on with the
// rest, and where it can, does the work another way.

#include "Environment.h"
#include "FieldCheck.h"
#include "core/Gpu.h"
#include "core/Paths.h"
#include "core/Shaders.h"
#include "kit/Crew.h"
#include "kit/FieldCanvas.h"
#include "kit/Module.h"
#include "kit/ProcessorField.h"
#include "kit/Scene.h"
#include "kit/View.h"

#include "doctest.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

namespace {

// A graphics device made out to be less than it is (UC_PRETEND), with no window.
struct Lesser {
    uc::Gpu gpu;
    uc::ShaderLibrary shaders;
    explicit Lesser(const wchar_t* what) {
        Environment pretend(L"UC_PRETEND", what);
        REQUIRE(gpu.create(nullptr, false));
        shaders.init(gpu.device(), uc::shaderRoot(), gpu.doubles(), gpu.extendedDoubles());
    }
};

// One of the app's places, by its file.
uc::Scene place(const char* module, const char* name) {
    uc::Scene scene;
    std::string error;
    const auto file = uc::shaderRoot() / "modules" / module / "places" / (std::string(name) + ".json");
    REQUIRE_MESSAGE(uc::loadScene(file, scene, error), error);
    return scene;
}

// A scene's picture, drawn frame after frame as a window draws it, until it is finished.
std::vector<uint8_t> drawnInFrames(uc::Module& module, uc::RenderContext& context, const uc::Scene& scene, int width, int height) {
    uc::Texture target = context.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(target);
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = width;
    frame.height = height;
    const auto start = std::chrono::steady_clock::now();
    uc::Drawn drawn = uc::Drawn::Unfinished;
    while (drawn == uc::Drawn::Unfinished && std::chrono::steady_clock::now() - start < std::chrono::seconds(60))
        drawn = module.render(context, scene, frame);
    REQUIRE(drawn == uc::Drawn::Finished);
    std::vector<uint8_t> pixels;
    REQUIRE(context.gpu.read(target, pixels));
    return pixels;
}

// Moves a scene's view in to a busy part of its picture, with pixels of the size given: again and
// again to a point of a grid over the view that takes longer to get away than most (than the
// share of them given: the very longest of all can be where no pixel is calm enough to hold
// to), and a tenth of the height.
void toABusyPlace(const uc::Module& module, uc::Scene& scene, double pixel, int height, double share) {
    struct Found {
        double value, x, y;
    };
    while (scene.view.height > pixel * height) {
        const uc::Point2D middle = uc::centreOf(scene.view);
        std::vector<Found> found;
        for (int j = 0; j < 48; ++j)
            for (int i = 0; i < 48; ++i) {
                const double x = middle.x + (i / 47.0 - 0.5) * scene.view.height;
                const double y = middle.y + (j / 47.0 - 0.5) * scene.view.height;
                double value = 0.0;
                if (module.evaluate(scene, x, y, value) && value >= 0.0) found.push_back({value, x, y});
            }
        REQUIRE(!found.empty());
        std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.value < b.value; });
        const Found& chosen = found[std::min(found.size() - 1, static_cast<size_t>(found.size() * share))];
        scene.view = {chosen.x, chosen.y, std::max(scene.view.height * 0.1, pixel * height)};
    }
}

// The value a plain picture's pixel should hold: easy to work out, and different at every point.
float plain(double x, double y) {
    return static_cast<float>(x + 1000.0 * y);
}

}  // namespace

TEST_CASE("graceful: a field worked out on the processor gives every pixel the value at its own middle") {
    const struct {
        int width, height;
    } sizes[] = {{37, 23}, {160, 90}, {1, 1}, {16, 5}, {5, 64}};
    for (const auto& size : sizes) {
        for (const std::vector<int>& blocks :
             {std::vector<int>{16, 4, 1}, std::vector<int>{1}, std::vector<int>{3}, std::vector<int>{16}}) {
            CAPTURE(size.width);
            CAPTURE(size.height);
            CAPTURE(blocks.back());
            uc::ProcessorField work;
            uc::ProcessorField::Work job;
            job.width = size.width;
            job.height = size.height;
            job.at = plain;
            job.blocks = blocks;
            work.start(job);
            REQUIRE(work.wait(30.0));
            std::vector<float> field;
            int shown = 0;
            REQUIRE(work.take(field, shown));
            CHECK(shown == blocks.back());
            REQUIRE(field.size() == static_cast<size_t>(size.width) * size.height);
            const int block = blocks.back();
            int wrong = 0;
            for (int py = 0; py < size.height; ++py)
                for (int px = 0; px < size.width; ++px) {
                    // (The middle of the pixel's block, in pixels from the picture's middle; y grows upwards.)
                    const double x = (px / block + 0.5) * block - 0.5 * size.width;
                    const double y = -((py / block + 0.5) * block - 0.5 * size.height);
                    if (field[static_cast<size_t>(py) * size.width + px] != plain(x, y)) ++wrong;
                }
            CHECK(wrong == 0);
            // Nothing new since: nothing handed over twice.
            CHECK_FALSE(work.take(field, shown));
            CHECK(work.finished());
        }
    }
    CHECK(uc::ProcessorField::threads() >= 1);
    CHECK(uc::ProcessorField::threads() <= 8);
}

TEST_CASE("graceful: work on the processor that is no longer wanted is dropped at once, and the new work is what comes out") {
    std::atomic<int> slowCalls{0};
    uc::ProcessorField work;
    uc::ProcessorField::Work slow;
    slow.width = 640;
    slow.height = 360;
    slow.at = [&slowCalls](double, double) {
        ++slowCalls;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        return 7.0f;
    };
    work.start(slow);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::vector<float> field;
    int blocks = 0;
    CHECK_FALSE(work.finished());

    uc::ProcessorField::Work quick;
    quick.width = 32;
    quick.height = 18;
    quick.at = plain;
    const auto before = std::chrono::steady_clock::now();
    work.start(quick);  // (which first stops the slow work: each thread is at most one point from noticing)
    CHECK(std::chrono::steady_clock::now() - before < std::chrono::seconds(2));
    const int callsAtSwitch = slowCalls.load();
    REQUIRE(work.wait(30.0));
    REQUIRE(work.take(field, blocks));
    REQUIRE(field.size() == 32u * 18u);
    CHECK(field[0] == plain(0.5 - 16.0, -(0.5 - 9.0)));
    CHECK(slowCalls.load() == callsAtSwitch);  // the slow work really did stop
    CHECK(callsAtSwitch < 640 * 360);

    // Stopped with nothing after it, there is nothing to take or wait for.
    work.stop();
    CHECK_FALSE(work.finished());
    CHECK_FALSE(work.take(field, blocks));
}

TEST_CASE("graceful: the graphics can be made out to be less than they are, and say what they are") {
    Environment plainAdapter(L"UC_ADAPTER", nullptr);
    SUBCASE("without double precision") {
        // (Nothing else is made out to be different: on a PC with no graphics card the program
        // falls back to Windows' software graphics with or without the pretence.)
        bool fallsBackAnyway = false;
        {
            Environment none(L"UC_PRETEND", nullptr);
            uc::Gpu plain;
            REQUIRE(plain.create(nullptr, false));
            fallsBackAnyway = plain.fellBack();
        }
        Lesser lesser(L"no-doubles");
        CHECK_FALSE(lesser.gpu.doubles());
        CHECK_FALSE(lesser.gpu.extendedDoubles());
        CHECK(lesser.gpu.fellBack() == fallsBackAnyway);
    }
    SUBCASE("without the rest of double precision") {
        Lesser lesser(L"no-extended-doubles");
        CHECK(lesser.gpu.doubles());
        CHECK_FALSE(lesser.gpu.extendedDoubles());
    }
    SUBCASE("with no adapter that can run the program, Windows' software one is used, and that is known") {
        Lesser lesser(L"no-hardware");
        CHECK(lesser.gpu.software());
        CHECK(lesser.gpu.fellBack());
        CHECK(lesser.gpu.adapterName().find("software") != std::string::npos);
    }
    SUBCASE("the software one asked for is not a falling back") {
        Environment asked(L"UC_ADAPTER", L"software");
        Environment none(L"UC_PRETEND", nullptr);
        uc::Gpu gpu;
        REQUIRE(gpu.create(nullptr, false));
        CHECK(gpu.software());
        CHECK_FALSE(gpu.fellBack());
    }
    SUBCASE("with no graphics at all it does not start, and says why in plain words") {
        Environment pretend(L"UC_PRETEND", L"no-graphics");
        uc::Gpu gpu;
        CHECK_FALSE(gpu.create(nullptr, false));
        CHECK(gpu.failure().find("DirectX 11") != std::string::npos);
        CHECK(gpu.failure().find("driver") != std::string::npos);
    }
    SUBCASE("an adapter asked for and not there is named in the reason") {
        Environment asked(L"UC_ADAPTER", L"no such card anywhere");
        uc::Gpu gpu;
        CHECK_FALSE(gpu.create(nullptr, false));
        CHECK(gpu.failure().find("no such card anywhere") != std::string::npos);
    }
    SUBCASE("a driver made to give out does so when its time comes, and not before") {
        Lesser lesser(L"no-doubles,Lost-After=2");
        CHECK_FALSE(lesser.gpu.doubles());
        CHECK_FALSE(lesser.gpu.lost());
        std::this_thread::sleep_for(std::chrono::milliseconds(2300));
        CHECK(lesser.gpu.lost());
    }
}

TEST_CASE("graceful: without double precision on the card, the Mandelbrot family's fine views are worked out on the processor") {
    Environment plainAdapter(L"UC_ADAPTER", nullptr);
    Lesser lesser(L"no-doubles");
    uc::RenderContext context{lesser.gpu, lesser.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module);

    // (The processor's sums here are the very ones `evaluate` does, at very nearly the same points:
    // what is being held to account is the canvas's side of it, pixel by pixel and block by block.)
    auto check = [&](uc::Scene scene, int coarseness) {
        module->tidy(scene);
        const Agreement a = compareField(*module, context, scene, 160, 90, kDoubleGrain, 0.02f, coarseness);
        CHECK(a.steady > a.pixels * 0.3);
        CHECK(a.different == 0);
        CHECK(a.highest - a.lowest > 2.0);
    };
    SUBCASE("the map, a million times in") {
        uc::Scene scene = module->defaultScene();
        scene.view = {-0.743643887037151, 0.131825904205330, 3e-6};
        check(scene, 1);
        check(scene, 4);  // the rough picture: each block holds the value at its own middle
    }
    SUBCASE("a Julia set, the Burning Ship and Newton's method, each past where single precision gives out") {
        // (A Julia set in one piece: at the busiest place of one that is dust, no pixel is calm enough to hold to.)
        uc::Scene julia = place("mandelbrot", "10-julia-rabbit");
        toABusyPlace(*module, julia, 2e-9, 90, 1.0);
        check(julia, 1);
        uc::Scene ship = place("mandelbrot", "13-burning-ship");
        toABusyPlace(*module, ship, 4e-9, 90, 0.9);
        check(ship, 1);
        uc::Scene newton = place("mandelbrot", "16-newton-five");
        toABusyPlace(*module, newton, 3e-9, 90, 1.0);
        check(newton, 1);
    }
    SUBCASE("they go as deep as they do with double precision on the card") {
        Graphics graphics;
        uc::RenderContext usual{graphics.gpu, graphics.shaders};
        for (const char* name : {"01-seahorse-valley", "09-julia-seahorse", "13-burning-ship", "15-multibrot-five", "16-newton-five"}) {
            CAPTURE(name);
            const uc::Scene scene = place("mandelbrot", name);
            CHECK(module->shortestView(context, scene, 900) == module->shortestView(usual, scene, 900));
        }
        CHECK(module->shortestView(context, place("mandelbrot", "01-seahorse-valley"), 900) < 1e-290);
    }
}

TEST_CASE("graceful: a view that keeps moving is shown as it goes, a rough pass behind, and sharp once it rests") {
    Environment plainAdapter(L"UC_ADAPTER", nullptr);
    Lesser lesser(L"no-doubles");
    uc::RenderContext context{lesser.gpu, lesser.shaders};
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    // The Mandelbrot set past single precision, and a Lyapunov fractal (the processor's at any depth).
    for (const char* id : {"mandelbrot", "lyapunov"}) {
        CAPTURE(id);
        uc::Module* module = registry.find(id);
        REQUIRE(module);
        uc::Scene scene = module->defaultScene();
        if (std::string(id) == "mandelbrot") scene.view = {-0.743643887037151, 0.131825904205330, 3e-6};
        module->tidy(scene);
        const int width = 160, height = 90;
        uc::Texture target = lesser.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
        REQUIRE(target);
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        std::vector<uint8_t> before = drawnInFrames(*module, context, scene, width, height);

        // Sixty frames, each three pixels further along than the last and a sixtieth of a second
        // after it, as a window shows them. On a graphics card the picture must have changed in
        // twenty of them. Where Windows works the pictures out on the processor as well, with
        // other tests running beside this one, the processor can be too busy for that, fault or
        // no fault (tried: 2 changes in 60 frames on two crowded cores): there the view goes on
        // moving until twenty changes have been seen, for twenty seconds at most.
        frame.moving = true;
        const double step = 3.0 * scene.view.height / height;
        int changes = 0, frames = 0;
        std::vector<uint8_t> shown;
        const auto began = std::chrono::steady_clock::now();
        auto goOn = [&]() {
            if (frames < 60) return true;
            return lesser.gpu.software() && changes < 20 && std::chrono::steady_clock::now() - began < std::chrono::seconds(20);
        };
        for (; goOn(); ++frames) {
            std::this_thread::sleep_until(began + std::chrono::microseconds(16667) * frames);
            scene.view.x += step;
            REQUIRE(module->render(context, scene, frame) != uc::Drawn::Failed);
            REQUIRE(lesser.gpu.read(target, shown));
            if (shown != before) ++changes;
            before = shown;
        }
        MESSAGE(std::string(id) << ": the picture changed in " << changes << " of " << frames << " frames, which took "
                                << std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() << " s");
        CAPTURE(changes);
        // (The fault this is here for: work begun afresh every frame, and the first picture left up throughout.)
        CHECK(changes >= 20);

        // At rest it sharpens to the very picture a fresh start at that view gives.
        frame.moving = false;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        const auto start = std::chrono::steady_clock::now();
        while (drawn == uc::Drawn::Unfinished && std::chrono::steady_clock::now() - start < std::chrono::seconds(60))
            drawn = module->render(context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        REQUIRE(lesser.gpu.read(target, shown));
        uc::ModuleRegistry fresh;
        uc::registerAllModules(fresh);
        CHECK(shown == drawnInFrames(*fresh.find(id), context, scene, width, height));
    }
}

TEST_CASE("graceful: a crew does every part of its work once, round after round") {
    uc::Crew crew;
    for (const int items : {0, 1, 2, 7, 64, 1000, 100003}) {
        CAPTURE(items);
        std::vector<std::atomic<int>> done(static_cast<size_t>(items));
        std::atomic<int> calls{0}, outside{0};
        for (int round = 0; round < 3; ++round)
            crew.run(items, [&](int from, int to) {
                ++calls;
                // (Counted, not checked here: a check that fails throws, and this is another thread.)
                if (from < 0 || to > items || from >= to) {
                    ++outside;
                    return;
                }
                for (int i = from; i < to; ++i) ++done[static_cast<size_t>(i)];
            });
        CHECK(outside.load() == 0);
        int wrong = 0;
        for (const std::atomic<int>& each : done) wrong += each.load() == 3 ? 0 : 1;
        CHECK(wrong == 0);
        CHECK((items == 0) == (calls.load() == 0));
    }
}

TEST_CASE("graceful: the bifurcation diagram counted on the processor is the diagram the card counts") {
    Environment plainAdapter(L"UC_ADAPTER", nullptr);
    Environment plainRun(L"UC_PRETEND", nullptr);  // (the card's side of this must be the real card)
    Graphics graphics;
    if (!graphics.gpu.doubles()) return;  // (nothing to hold it to on a PC that really lacks them)
    uc::RenderContext usual{graphics.gpu, graphics.shaders};
    Lesser lesser(L"no-doubles");
    uc::RenderContext context{lesser.gpu, lesser.shaders};
    uc::ModuleRegistry cardSide, processorSide;
    uc::registerAllModules(cardSide);
    uc::registerAllModules(processorSide);
    uc::Module* onCard = cardSide.find("bifurcation");
    uc::Module* onProcessor = processorSide.find("bifurcation");
    REQUIRE(onCard);
    REQUIRE(onProcessor);
    const int width = 128, height = 72;
    // Every rule as it opens, and two of the places closer in; by how busy each pixel is, and by order and chaos.
    for (int map = 0; map < 7; ++map) {
        for (const double colourBy : {0.0, 1.0}) {
            CAPTURE(map);
            CAPTURE(colourBy);
            uc::Scene scene = onCard->defaultScene();
            if (map == 5) scene = place("bifurcation", "04-forks-within-forks");
            if (map == 6) scene = place("bifurcation", "05-the-window-of-three");
            if (map < 5) scene.params["map"] = map;
            scene.params["colourBy"] = colourBy;
            onCard->tidy(scene);
            std::vector<float> card, processor;
            REQUIRE(onCard->renderField(usual, scene, width, height, card, 1));
            REQUIRE(onProcessor->renderField(context, scene, width, height, processor, 1));
            REQUIRE(lesser.shaders.lastError().empty());
            REQUIRE(card.size() == processor.size());
            // The runs start from the same scatter and follow the same sums, so where the rule
            // settles the two counts are all but the same; where it is chaos they are two samples
            // of one picture. Held together a block of pixels at a time, and on the whole.
            double totalCard = 0.0, totalProcessor = 0.0, apart = 0.0;
            for (int by = 0; by < height; by += 8)
                for (int bx = 0; bx < width; bx += 8) {
                    double a = 0.0, b = 0.0;
                    for (int y = by; y < by + 8; ++y)
                        for (int x = bx; x < bx + 8; ++x) {
                            a += card[static_cast<size_t>(y) * width + x];
                            b += processor[static_cast<size_t>(y) * width + x];
                        }
                    totalCard += a;
                    totalProcessor += b;
                    apart += std::fabs(a - b);
                }
            CAPTURE(totalCard);
            CAPTURE(totalProcessor);
            CAPTURE(apart);
            CHECK(totalCard > 0.0);
            CHECK(totalProcessor == doctest::Approx(totalCard).epsilon(0.02));
            CHECK(apart < 0.08 * totalCard);
        }
    }
    CHECK_FALSE(onProcessor->onProcessor(0));  // (nothing was drawn for a window)
}

TEST_CASE("graceful: a deep picture worked out on the processor is the picture the card draws") {
    Environment plainAdapter(L"UC_ADAPTER", nullptr);
    Environment plainRun(L"UC_PRETEND", nullptr);  // (the card's side of this must be the real card)
    Graphics graphics;
    if (!graphics.gpu.doubles()) return;  // (nothing to hold it to on a PC that really lacks them)
    uc::RenderContext usual{graphics.gpu, graphics.shaders};
    Lesser lesser(L"no-doubles");
    uc::RenderContext context{lesser.gpu, lesser.shaders};
    // (A module keeps what it made for one graphics device: each side has modules of its own.)
    uc::ModuleRegistry cardSide, processorSide;
    uc::registerAllModules(cardSide);
    uc::registerAllModules(processorSide);
    uc::Module* onCard = cardSide.find("mandelbrot");
    uc::Module* onProcessor = processorSide.find("mandelbrot");
    REQUIRE(onCard);
    REQUIRE(onProcessor);

    // The map, a Julia set and a higher power, each far past double precision.
    for (const char* name : {"19-deep-stars", "24-deep-rabbit", "26-deep-fifth-power"}) {
        CAPTURE(name);
        const uc::Scene scene = place("mandelbrot", name);
        const int width = 128, height = 72;
        std::vector<float> card, processor;
        REQUIRE(onCard->renderField(usual, scene, width, height, card, 1));
        REQUIRE(onProcessor->renderField(context, scene, width, height, processor, 1));
        REQUIRE(card.size() == processor.size());
        int different = 0, outside = 0;
        double lowest = 1e30, highest = -1e30;
        for (size_t i = 0; i < card.size(); ++i) {
            if (std::abs(card[i] - processor[i]) > 0.01f) ++different;
            if (card[i] >= 0.0f) {
                ++outside;
                lowest = std::min<double>(lowest, card[i]);
                highest = std::max<double>(highest, card[i]);
            }
        }
        // (All but a few: where the picture is at its most broken a pixel's hundreds of steps come
        // out a little differently on the card, which rounds each step in its own way. What holds
        // the processor's sums to the true ones, pixel by pixel, is the deep zoom's own tests, run
        // without double precision.)
        CHECK(different <= width * height / 50);
        CHECK(outside > width * height / 4);  // (a picture with something in it)
        CHECK(highest - lowest > 5.0);

        // And in a window, frame after frame, it comes to the same picture.
        const std::vector<uint8_t> shownCard = drawnInFrames(*onCard, usual, scene, width, height);
        const std::vector<uint8_t> shownProcessor = drawnInFrames(*onProcessor, context, scene, width, height);
        REQUIRE(shownCard.size() == shownProcessor.size());
        int apart = 0;
        for (size_t i = 0; i < shownCard.size(); ++i)
            if (std::abs(static_cast<int>(shownCard[i]) - static_cast<int>(shownProcessor[i])) > 2) ++apart;
        CHECK(apart <= static_cast<int>(shownCard.size()) / 50);
        // The module says the processor worked it out (for the shell to tell the user); the card's does not.
        CHECK(onProcessor->onProcessor(0));
        CHECK_FALSE(onCard->onProcessor(0));
        CHECK_FALSE(onProcessor->onProcessor(uc::Frame::kExportSurface));  // (nothing was saved)
    }
}

TEST_CASE("graceful: without double precision every module still draws, and those the processor helps say so") {
    // (On the graphics the run was asked to use: where they are Windows' software graphics, the
    // program must know it, since it then waits far longer for a picture.)
    Environment plainRun(L"UC_PRETEND", nullptr);
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    {
        Graphics graphics;
        uc::RenderContext usual{graphics.gpu, graphics.shaders};
        if (graphics.gpu.doubles())
            for (const auto& module : registry.modules()) CHECK_MESSAGE(module->cannotDraw(usual).empty(), module->info().id);
    }
    Lesser lesser(L"no-doubles");
    uc::RenderContext context{lesser.gpu, lesser.shaders};
    int unable = 0;
    for (const auto& module : registry.modules()) {
        CAPTURE(module->info().id);
        CAPTURE(lesser.gpu.adapterName());
        CAPTURE(lesser.gpu.software());
        const std::string why = module->cannotDraw(context);
        uc::Scene scene = module->defaultScene();
        module->tidy(scene);
        const int width = 96, height = 54;
        uc::Texture target = lesser.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
        REQUIRE(target);
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (int frames = 0; frames < 20 && drawn == uc::Drawn::Unfinished; ++frames) drawn = module->render(context, scene, frame);
        if (!why.empty()) ++unable;
        CHECK(drawn != uc::Drawn::Failed);
        // (Graphics made out to lack double precision refuse a shader that uses it, as real ones
        // would: no module may so much as ask for one.)
        CHECK_MESSAGE(lesser.shaders.lastError().empty(), lesser.shaders.lastError());
        // The two pictures that are double precision at every depth are the processor's from the start.
        const std::string id = module->info().id;
        CHECK(module->onProcessor(0) == (id == "lyapunov" || id == "bifurcation"));
    }
    CHECK(unable == 0);  // (nothing in the program is barred: everything has a second way)
}
