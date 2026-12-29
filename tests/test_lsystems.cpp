// L-systems: the rewriting, the turtle, and what the graphics card makes of the turtle's lines.
#include "FieldCheck.h"
#include "core/Image.h"
#include "lsystems/Grammar.h"

#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>

using namespace uc::modules::lsystems;

namespace {

const SystemInfo& systemCalled(const char* id) {
    for (int i = 0; i < systemCount(); ++i)
        if (std::string(systemInfo(i).id) == id) return systemInfo(i);
    FAIL("no system called " << id);
    return systemInfo(0);
}
int indexOf(const char* id) {
    for (int i = 0; i < systemCount(); ++i)
        if (std::string(systemInfo(i).id) == id) return i;
    FAIL("no system called " << id);
    return 0;
}

Drawing drawingOf(const char* id, int generations, uint32_t seed = 0) {
    const SystemInfo& system = systemCalled(id);
    return drawn(system, rewritten(system, generations, seed).letters, system.angle);
}

// A place on the paper, to the nearest millionth of a step: for telling whether two are the same.
std::pair<long long, long long> spot(double x, double y) {
    return {std::llround(x * 1e6), std::llround(y * 1e6)};
}

uc::Module* theModule(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("lsystems");
    REQUIRE(module != nullptr);
    return module;
}

// (The scene's colours are a palette of one colour, so that every line has the same light whatever
// the colours go by: the tests of the picture measure how much of each pixel is covered.)
uc::Scene sceneOf(const uc::Module& module, const char* id, int generations) {
    uc::Scene scene = module.defaultScene();
    scene.colour.stops = {{0.0, 230, 200, 120}};
    scene.params["system"] = indexOf(id);
    scene.params[std::string(id) + "Generations"] = generations;
    return scene;
}

uc::Image pictured(Graphics& graphics, uc::Module& module, const uc::Scene& scene, int width, int height) {
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::Image image;
    image.width = width;
    image.height = height;
    uc::Texture target = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(static_cast<bool>(target));
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = width;
    frame.height = height;
    REQUIRE(module.render(context, scene, frame) == uc::Drawn::Finished);
    REQUIRE(graphics.gpu.read(target, image.rgba));
    return image;
}

// A pixel's green as light (what the card added up, before it was stored as a colour).
double lightAt(const uc::Image& image, int x, int y) {
    const size_t at = (static_cast<size_t>(y) * static_cast<size_t>(image.width) + static_cast<size_t>(x)) * 4 + 1;
    return std::pow(image.rgba[at] / 255.0, 2.2);
}

// The light of a line that covers a pixel wholly, and of the background, both measured: from a
// close view of one broad line (the top side of the triangle the snowflake starts as).
struct Lights {
    double line = 0.0, ground = 0.0;
};
Lights measuredLights(Graphics& graphics, uc::Module& module) {
    uc::Scene broad = sceneOf(module, "snowflake", 0);
    broad.params["thickness"] = 4.0;
    const Drawing three = drawingOf("snowflake", 0);
    const Fit fit = fitOf(three);
    broad.view = {0.0, (three.top - fit.middleY) * fit.step, 0.5};
    const uc::Image side = pictured(graphics, module, broad, 320, 180);
    Lights lights;
    lights.line = lightAt(side, 160, 90);
    lights.ground = lightAt(side, 160, 20);
    CHECK(lights.line > 0.05);
    CHECK(lightAt(side, 160, 88) == lights.line);
    CHECK(lightAt(side, 60, 91) == lights.line);
    CHECK(lights.ground < 0.004);
    CHECK(lightAt(side, 300, 30) == lights.ground);
    return lights;
}

// How much of each pixel the lines of a scene cover, worked out here from the turtle's lines: the
// sums of Kit's lines.hlsl and lines_resolve.hlsl again, on the processor.
std::vector<double> coverOf(const SystemInfo& system, const Drawing& drawing, const uc::View2D& view, int width, int height,
                            double thickness, double brightness, double drawnShare = 1.0) {
    const Fit fit = fitOf(drawing);
    const double perUnit = height / view.height;
    std::vector<double> cover(static_cast<size_t>(width) * static_cast<size_t>(height), 0.0);
    const size_t shown = static_cast<size_t>(std::floor(drawnShare * static_cast<double>(drawing.lines.size()) + 0.5));
    for (size_t i = 0; i < shown; ++i) {
        const Line& line = drawing.lines[i];
        // In pixels from the picture's top left corner.
        const double ax = ((line.fromX - fit.middleX) * fit.step - view.x) * perUnit + 0.5 * width;
        const double ay = 0.5 * height - ((line.fromY - fit.middleY) * fit.step - view.y) * perUnit;
        const double bx = ((line.toX - fit.middleX) * fit.step - view.x) * perUnit + 0.5 * width;
        const double by = 0.5 * height - ((line.toY - fit.middleY) * fit.step - view.y) * perUnit;
        const double half = halfWidthOf(system, drawing, fit, line.depth) * thickness * perUnit;
        const double span = std::hypot(bx - ax, by - ay);
        const double fx = (bx - ax) / span, fy = (by - ay) / span;
        const double reach = std::max(half, 0.5) + 1.0;
        const int left = std::max(0, static_cast<int>(std::floor(std::min(ax, bx) - reach)));
        const int right = std::min(width - 1, static_cast<int>(std::ceil(std::max(ax, bx) + reach)));
        const int top = std::max(0, static_cast<int>(std::floor(std::min(ay, by) - reach)));
        const int bottom = std::min(height - 1, static_cast<int>(std::ceil(std::max(ay, by) + reach)));
        for (int y = top; y <= bottom; ++y) {
            for (int x = left; x <= right; ++x) {
                const double px = x + 0.5 - ax, py = y + 0.5 - ay;
                const double along = px * fx + py * fy, across = -px * fy + py * fx;
                const double lengthways = std::min(std::min(std::max(0.5 + std::min(along, span - along), 0.0), 1.0), span);
                const double sideways = half >= 0.5 ? std::min(std::max(half + 0.5 - std::fabs(across), 0.0), 1.0)
                                                    : std::min(std::max(1.0 - std::fabs(across), 0.0), 1.0) * (half / 0.5);
                const double beyond = along - std::min(std::max(along, 0.0), span);
                const double rounded = std::min(std::max(half + 0.5 - std::hypot(beyond, across), 0.0), 1.0);
                // A broad line lies over what was drawn before it; a fine one is added to it.
                const double inky = std::min(std::max(half - 0.5, 0.0), 1.0);
                const double part = lengthways * sideways * (1.0 - inky) + rounded * inky;
                double& here = cover[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
                here = part + here * (1.0 - part * inky);
            }
        }
    }
    for (double& c : cover) c = std::min(c * brightness, 1.0);
    return cover;
}

}  // namespace

TEST_CASE("lsystems: a generation swaps every letter for what its rule says, all at once") {
    Dice dice(0);
    const SystemInfo& snowflake = systemCalled("snowflake");
    CHECK(rewritten(snowflake, 0).letters == "F--F--F");
    CHECK(rewritten(snowflake, 1).letters == "F+F--F+F--F+F--F+F--F+F--F+F");
    CHECK(rewrittenOnce(snowflake, "F", dice) == "F+F--F+F");
    CHECK(rewrittenOnce(snowflake, "+-", dice) == "+-");  // letters with no rule stay

    const SystemInfo& dragon = systemCalled("dragon");
    CHECK(rewritten(dragon, 1).letters == "F+G");
    CHECK(rewritten(dragon, 2).letters == "F+G+F-G");
    CHECK(rewritten(dragon, 3).letters == "F+G+F-G+F+G-F-G");

    // Both letters are swapped in the same generation: the A's that B's rule makes are not swapped
    // again until the next.
    const SystemInfo& arrowhead = systemCalled("arrowhead");
    CHECK(rewritten(arrowhead, 1).letters == "B-A-B");
    CHECK(rewritten(arrowhead, 2).letters == "A+B+A-B-A-B-A+B+A");

    const SystemInfo& plant = systemCalled("plant");
    CHECK(rewritten(plant, 1).letters == "F+[[X]-X]-F[-FX]+X");
    CHECK(rewritten(plant, 2).letters == "FF+[[F+[[X]-X]-F[-FX]+X]-F+[[X]-X]-F[-FX]+X]-FF[-FFF+[[X]-X]-F[-FX]+X]+F+[[X]-X]-F[-FX]+X");

    const Word word = rewritten(snowflake, 3);
    CHECK(word.generations == 3);
}

TEST_CASE("lsystems: how many letters and lines there will be is known without writing the word") {
    for (int i = 0; i < systemCount(); ++i) {
        const SystemInfo& system = systemInfo(i);
        CAPTURE(system.id);
        const int most = mostGenerations(system);
        CHECK(most >= system.generations);
        CHECK(linesAfter(system, most) <= kMostLines);
        CHECK(lengthAfter(system, most) <= static_cast<double>(kMostLetters));
        // One more would be too many (or is not offered at all).
        if (most < kMostGenerations) {
            const bool tooMany =
                linesAfter(system, most + 1) > kMostLines || lengthAfter(system, most + 1) > static_cast<double>(kMostLetters);
            CHECK(tooMany);
        }
        for (int generations = 0; generations <= std::min(most, 7); ++generations) {
            CAPTURE(generations);
            const Word word = rewritten(system, generations, 3);
            REQUIRE(word.generations == generations);
            double lines = 0.0;
            for (const char letter : word.letters) lines += isDrawn(system, letter) ? 1.0 : 0.0;
            if (system.byChance) {
                // The count is of the most there could be.
                CHECK(lines <= linesAfter(system, generations));
                CHECK(static_cast<double>(word.letters.size()) <= lengthAfter(system, generations));
            } else {
                CHECK(lines == linesAfter(system, generations));
                CHECK(static_cast<double>(word.letters.size()) == lengthAfter(system, generations));
            }
            CHECK(static_cast<double>(drawn(system, word.letters, system.angle).lines.size()) == lines);
        }
    }
    CHECK(linesAfter(systemCalled("snowflake"), 5) == 3.0 * 1024.0);
    CHECK(linesAfter(systemCalled("hilbert"), 6) == 4095.0);
    CHECK(linesAfter(systemCalled("gosper"), 3) == 343.0);
    CHECK(linesAfter(systemCalled("dragon"), 10) == 1024.0);
}

TEST_CASE("lsystems: a word asked for too many generations stops at the last that fits") {
    const SystemInfo& island = systemCalled("island");
    const Word word = rewritten(island, 40);
    CHECK(word.generations < 40);
    CHECK(word.letters.size() <= kMostLetters);
    CHECK(lengthAfter(island, word.generations + 1) > static_cast<double>(kMostLetters));
    CHECK(rewritten(island, -3).generations == 0);
}

TEST_CASE("lsystems: the turtle goes forward, turns left and right, and comes back to places it remembered") {
    SystemInfo plain = systemCalled("snowflake");  // only for its letters: F draws
    plain.heading = 0.0;

    // A square, anticlockwise: + is a turn to the left.
    Drawing square = drawn(plain, "F+F+F+F", 90.0);
    REQUIRE(square.lines.size() == 4);
    const double corners[4][4] = {{0, 0, 1, 0}, {1, 0, 1, 1}, {1, 1, 0, 1}, {0, 1, 0, 0}};
    for (int i = 0; i < 4; ++i) {
        CHECK(square.lines[i].fromX == doctest::Approx(corners[i][0]).epsilon(1e-12));
        CHECK(square.lines[i].fromY == doctest::Approx(corners[i][1]).epsilon(1e-12));
        CHECK(square.lines[i].toX == doctest::Approx(corners[i][2]).epsilon(1e-12));
        CHECK(square.lines[i].toY == doctest::Approx(corners[i][3]).epsilon(1e-12));
        CHECK(square.lines[i].heading == doctest::Approx(90.0 * i));
        CHECK(square.lines[i].depth == 0);
    }
    CHECK(square.left == doctest::Approx(0.0));
    CHECK(square.right == doctest::Approx(1.0));
    CHECK(square.bottom == doctest::Approx(0.0));
    CHECK(square.top == doctest::Approx(1.0));

    // - is a turn to the right: the square goes below the start.
    Drawing below = drawn(plain, "F-F-F-F", 90.0);
    CHECK(below.bottom == doctest::Approx(-1.0));
    CHECK(below.top == doctest::Approx(0.0));
    CHECK(below.lines[1].heading == doctest::Approx(270.0));

    // f moves without drawing; | turns right round; other letters are passed over.
    Drawing gap = drawn(plain, "FfXF|F", 90.0);
    REQUIRE(gap.lines.size() == 3);
    CHECK(gap.lines[1].fromX == doctest::Approx(2.0));
    CHECK(gap.lines[1].toX == doctest::Approx(3.0));
    CHECK(gap.lines[2].fromX == doctest::Approx(3.0));
    CHECK(gap.lines[2].toX == doctest::Approx(2.0));
    CHECK(gap.lines[2].heading == doctest::Approx(180.0));

    // [ remembers the place and the way faced; ] goes back to both.
    Drawing fork = drawn(plain, "F[+F[+F]F]F", 90.0);
    REQUIRE(fork.lines.size() == 5);
    CHECK(fork.lines[1].depth == 1);
    CHECK(fork.lines[2].depth == 2);
    CHECK(fork.lines[3].depth == 1);
    CHECK(fork.lines[3].fromX == doctest::Approx(1.0));  // back at the first branch's end, facing up again
    CHECK(fork.lines[3].fromY == doctest::Approx(1.0));
    CHECK(fork.lines[3].toY == doctest::Approx(2.0));
    CHECK(fork.lines[4].depth == 0);
    CHECK(fork.lines[4].fromX == doctest::Approx(1.0));  // back on the trunk, facing along it
    CHECK(fork.lines[4].fromY == doctest::Approx(0.0));
    CHECK(fork.lines[4].toX == doctest::Approx(2.0));
    CHECK(fork.deepest == 2);

    // A ] with nothing remembered is passed over, and so is an empty word.
    CHECK(drawn(plain, "]F", 90.0).lines.size() == 1);
    CHECK(drawn(plain, "", 90.0).lines.empty());

    // The way the turtle faces to begin with.
    SystemInfo up = plain;
    up.heading = 90.0;
    Drawing risen = drawn(up, "F", 60.0);
    CHECK(risen.lines[0].toX == doctest::Approx(0.0).epsilon(1e-12));
    CHECK(risen.lines[0].toY == doctest::Approx(1.0));
}

TEST_CASE("lsystems: the Koch snowflake closes, and is as big as the sums say") {
    for (int generations = 0; generations <= 9; ++generations) {
        CAPTURE(generations);
        const Drawing flake = drawingOf("snowflake", generations);
        REQUIRE(flake.lines.size() == static_cast<size_t>(3.0 * std::pow(4.0, generations)));
        // It ends where it began, to a millionth of a millionth of its size, however many turns.
        const double side = std::pow(3.0, generations);
        CHECK(std::hypot(flake.lines.back().toX, flake.lines.back().toY) < 1e-9 * side);
        // Each line follows on from the one before.
        double worst = 0.0;
        for (size_t i = 1; i < flake.lines.size(); ++i)
            worst =
                std::max(worst, std::hypot(flake.lines[i].fromX - flake.lines[i - 1].toX, flake.lines[i].fromY - flake.lines[i - 1].toY));
        CHECK(worst == 0.0);
        // It is as wide as the triangle it started as, whose side is 3 to the power of the
        // generations in steps; from the second generation on it is taller by 2 over root 3 (a
        // six-pointed star's height to its width).
        CHECK(flake.right - flake.left == doctest::Approx(side).epsilon(1e-9));
        if (generations >= 1) CHECK(flake.top - flake.bottom == doctest::Approx(side * 2.0 / std::sqrt(3.0)).epsilon(1e-9));
    }
}

TEST_CASE("lsystems: the Hilbert curve visits every square of its grid once") {
    for (int generations = 1; generations <= 7; ++generations) {
        CAPTURE(generations);
        const Drawing curve = drawingOf("hilbert", generations);
        const int side = 1 << generations;
        REQUIRE(curve.lines.size() == static_cast<size_t>(side) * static_cast<size_t>(side) - 1);
        std::set<std::pair<long long, long long>> visited;
        visited.insert(spot(curve.lines.front().fromX - curve.left, curve.lines.front().fromY - curve.bottom));
        for (const Line& line : curve.lines) visited.insert(spot(line.toX - curve.left, line.toY - curve.bottom));
        CHECK(visited.size() == static_cast<size_t>(side) * static_cast<size_t>(side));
        // Every one of them a grid point of a square side - 1 across.
        bool onGrid = true;
        for (const auto& place : visited)
            onGrid = onGrid && place.first % 1000000 == 0 && place.second % 1000000 == 0 && place.first >= 0 && place.second >= 0 &&
                     place.first <= (side - 1) * 1000000LL && place.second <= (side - 1) * 1000000LL;
        CHECK(onGrid);
    }
}

TEST_CASE("lsystems: the dragon curve folds like paper, and never goes along the same line twice") {
    // Which way it turns at each corner: fold a strip in half n times and unfold it, and the creases
    // are those of n - 1 folds, then one more, then those of n - 1 again backwards and turned over.
    std::string before;
    for (int generations = 1; generations <= 12; ++generations) {
        CAPTURE(generations);
        const Drawing dragon = drawingOf("dragon", generations);
        REQUIRE(dragon.lines.size() == (static_cast<size_t>(1) << generations));
        std::string turns;
        for (size_t i = 1; i < dragon.lines.size(); ++i) {
            const double turned = std::fmod(dragon.lines[i].heading - dragon.lines[i - 1].heading + 360.0, 360.0);
            turns += turned == doctest::Approx(90.0) ? 'L' : (turned == doctest::Approx(270.0) ? 'R' : '?');
        }
        if (generations == 1) CHECK(turns == "L");
        if (generations == 2) CHECK(turns == "LLR");
        if (generations == 3) CHECK(turns == "LLRLLRR");
        if (generations > 1) {
            std::string folded = before + "L";
            for (size_t i = before.size(); i-- > 0;) folded += before[i] == 'L' ? 'R' : 'L';
            CHECK(turns == folded);
        }
        before = turns;

        std::set<std::pair<std::pair<long long, long long>, std::pair<long long, long long>>> walked;
        for (const Line& line : dragon.lines) {
            auto a = spot(line.fromX, line.fromY), b = spot(line.toX, line.toY);
            if (b < a) std::swap(a, b);
            walked.insert({a, b});
        }
        CHECK(walked.size() == dragon.lines.size());
    }
}

TEST_CASE("lsystems: the arrowhead, the Gosper curve and the C curve go where they should") {
    // The arrowhead runs from one corner of a triangle to the next: 2 to the power n steps away,
    // and never outside the triangle.
    for (int generations = 1; generations <= 8; ++generations) {
        CAPTURE(generations);
        const Drawing arrow = drawingOf("arrowhead", generations);
        const double side = std::pow(2.0, generations);
        REQUIRE(arrow.lines.size() == static_cast<size_t>(std::pow(3.0, generations)));
        CHECK(std::hypot(arrow.lines.back().toX, arrow.lines.back().toY) == doctest::Approx(side).epsilon(1e-9));
        // (An even number of generations lies flat along its side; an odd number comes out
        // turned, which is why the picture flips as Generations goes up.)
        if (generations % 2 == 0) {
            CHECK(arrow.right - arrow.left == doctest::Approx(side).epsilon(1e-9));
            // (One row short of the triangle's tip: the tip is the corner of a hole.)
            CHECK(arrow.top - arrow.bottom == doctest::Approx((side - 1.0) * std::sqrt(3.0) / 2.0).epsilon(1e-9));
            CHECK(arrow.lines.back().toY == doctest::Approx(0.0).epsilon(1e-9));
        }
    }
    // ...and it never comes to the same place twice.
    {
        const Drawing arrow = drawingOf("arrowhead", 7);
        std::set<std::pair<long long, long long>> visited;
        visited.insert(spot(0.0, 0.0));
        for (const Line& line : arrow.lines) visited.insert(spot(line.toX, line.toY));
        CHECK(visited.size() == arrow.lines.size() + 1);
    }
    // The Gosper curve never comes to the same place twice, and each generation its ends are
    // root 7 times as far apart.
    for (int generations = 1; generations <= 5; ++generations) {
        CAPTURE(generations);
        const Drawing gosper = drawingOf("gosper", generations);
        REQUIRE(gosper.lines.size() == static_cast<size_t>(std::pow(7.0, generations)));
        std::set<std::pair<long long, long long>> visited;
        visited.insert(spot(0.0, 0.0));
        for (const Line& line : gosper.lines) visited.insert(spot(line.toX, line.toY));
        CHECK(visited.size() == gosper.lines.size() + 1);
        CHECK(std::hypot(gosper.lines.back().toX, gosper.lines.back().toY) ==
              doctest::Approx(std::pow(std::sqrt(7.0), generations)).epsilon(1e-9));
    }
    // Each generation of the C curve puts two lines at right angles where one was: its ends are
    // root 2 times as far apart, and it is twice as long.
    for (int generations = 0; generations <= 14; ++generations) {
        CAPTURE(generations);
        const Drawing levy = drawingOf("levy", generations);
        REQUIRE(levy.lines.size() == (static_cast<size_t>(1) << generations));
        CHECK(std::hypot(levy.lines.back().toX, levy.lines.back().toY) ==
              doctest::Approx(std::pow(std::sqrt(2.0), generations)).epsilon(1e-9));
    }
    // Unlike the dragon, the C curve runs over some of its own lines again.
    {
        const Drawing levy = drawingOf("levy", 12);
        std::set<std::pair<std::pair<long long, long long>, std::pair<long long, long long>>> walked;
        for (const Line& line : levy.lines) {
            auto a = spot(line.fromX, line.fromY), b = spot(line.toX, line.toY);
            if (b < a) std::swap(a, b);
            walked.insert({a, b});
        }
        CHECK(walked.size() < levy.lines.size() * 9 / 10);
    }
    // The Koch island closes, with eight lines where each one was.
    for (int generations = 0; generations <= 4; ++generations) {
        const Drawing island = drawingOf("island", generations);
        REQUIRE(island.lines.size() == static_cast<size_t>(4.0 * std::pow(8.0, generations)));
        CHECK(std::hypot(island.lines.back().toX, island.lines.back().toY) < 1e-9 * std::pow(4.0, generations));
    }
}

TEST_CASE("lsystems: the plants hang together") {
    for (int i = 0; i < systemCount(); ++i) {
        const SystemInfo& system = systemInfo(i);
        CAPTURE(system.id);
        // Every [ in a rule has its ], in every system.
        for (const Rule& rule : system.rules) {
            int open = 0;
            bool never = true;
            for (const char* c = rule.becomes; *c; ++c) {
                open += *c == '[' ? 1 : (*c == ']' ? -1 : 0);
                never = never && open >= 0;
            }
            CHECK(open == 0);
            CHECK(never);
        }
        if (std::string(system.page) != "branching" && !system.byChance) continue;
        const Word word = rewritten(system, system.generations, 5);
        const Drawing plant = drawn(system, word.letters, system.angle);
        REQUIRE(plant.lines.size() > 100);
        CHECK(plant.deepest >= 2);
        CHECK(system.heading > 0.0);  // it grows upwards
        CHECK(plant.top > -plant.bottom);
        // Every line starts where an earlier one ended, or at the root: nothing floats.
        std::set<std::pair<long long, long long>> ends;
        ends.insert(spot(0.0, 0.0));
        bool joined = true;
        for (const Line& line : plant.lines) {
            joined = joined && ends.count(spot(line.fromX, line.fromY)) > 0;
            ends.insert(spot(line.toX, line.toY));
        }
        CHECK(joined);
    }
}

TEST_CASE("lsystems: a plant grown by chance is the same for the same seed, and uses each rule about as often") {
    const SystemInfo& chance = systemCalled("chance");
    REQUIRE(chance.byChance);
    CHECK(rewritten(chance, 6, 7).letters == rewritten(chance, 6, 7).letters);
    // One more generation carries the same plant on: the throws already made are kept. (So the
    // first letters of the word, which only ever grow at their far end, stay as they were.)
    {
        Dice dice(7);
        std::string word = chance.start;
        for (int generation = 1; generation <= 5; ++generation) {
            word = rewrittenOnce(chance, word, dice);
            CHECK(rewritten(chance, generation, 7).letters == word);
        }
    }
    std::set<std::string> grown;
    for (uint32_t seed = 0; seed < 40; ++seed) grown.insert(rewritten(chance, 5, seed).letters);
    CHECK(grown.size() >= 39);

    // One generation of a long word of F's: each letter becomes one of the three, as often as not
    // each. (9 letters, 5 and 5 are their lengths.)
    Dice dice(11);
    const std::string once = rewrittenOnce(chance, std::string(30000, 'F'), dice);
    // Told apart by counting: the first rule has both a + and a -, the second only a +, the third only a -.
    double plus = 0.0, minus = 0.0;
    for (const char letter : once) {
        plus += letter == '+' ? 1.0 : 0.0;
        minus += letter == '-' ? 1.0 : 0.0;
    }
    const double both = plus + minus - 30000.0, onlyPlus = plus - both, onlyMinus = minus - both;
    CHECK(both == doctest::Approx(10000.0).epsilon(0.04));
    CHECK(onlyPlus == doctest::Approx(10000.0).epsilon(0.04));
    CHECK(onlyMinus == doctest::Approx(10000.0).epsilon(0.04));

    // A system that does not go by chance takes no notice of the seed.
    const SystemInfo& bush = systemCalled("bush");
    CHECK(rewritten(bush, 3, 1).letters == rewritten(bush, 3, 2).letters);
}

TEST_CASE("lsystems: a drawing is fitted into its frame, whatever its shape") {
    for (int i = 0; i < systemCount(); ++i) {
        const SystemInfo& system = systemInfo(i);
        CAPTURE(system.id);
        for (const double angle : {system.angle, 7.0, 90.0, 133.0}) {
            CAPTURE(angle);
            const Drawing drawing = drawn(system, rewritten(system, std::min(system.generations, 4), 2).letters, angle);
            if (drawing.lines.empty()) continue;
            const Fit fit = fitOf(drawing);
            const double wide = (drawing.right - drawing.left) * fit.step, tall = (drawing.top - drawing.bottom) * fit.step;
            CHECK(wide <= kFrameWidth * (1.0 + 1e-9));
            CHECK(tall <= kFrameHeight * (1.0 + 1e-9));
            const bool touches = wide >= kFrameWidth * (1.0 - 1e-9) || tall >= kFrameHeight * (1.0 - 1e-9);
            CHECK(touches);
            CHECK((drawing.left - fit.middleX) == doctest::Approx(-(drawing.right - fit.middleX)));
            CHECK((drawing.bottom - fit.middleY) == doctest::Approx(-(drawing.top - fit.middleY)));
        }
    }
    // Nothing drawn: still a size that can be used.
    const Fit nothing = fitOf(Drawing{});
    CHECK(nothing.step > 0.0);
    CHECK(std::isfinite(nothing.step));
}

TEST_CASE("lsystems: the module's settings, and what it says about the picture") {
    uc::ModuleRegistry registry;
    uc::Module* module = theModule(registry);
    const uc::Scene opening = module->defaultScene();
    CHECK(module->note(opening) == "branching");
    CHECK(module->smoothsItself());
    CHECK_FALSE(module->coloursInBands());

    // Every system has its own Generations, no higher than it can draw, and its own Angle.
    for (int i = 0; i < systemCount(); ++i) {
        const SystemInfo& system = systemInfo(i);
        CAPTURE(system.id);
        const uc::ParamSpec* generations = nullptr;
        const uc::ParamSpec* angle = nullptr;
        for (const uc::ParamSpec& spec : module->params()) {
            if (spec.id == std::string(system.id) + "Generations") generations = &spec;
            if (spec.id == std::string(system.id) + "Angle") angle = &spec;
        }
        REQUIRE(generations != nullptr);
        REQUIRE(angle != nullptr);
        CHECK(generations->highest == mostGenerations(system));
        CHECK(generations->start == system.generations);
        CHECK(generations->showWith == "system");
        CHECK(generations->showWithValue == i);
        // The angle is the picture's own, not one the program may choose again: Home and Wander
        // leave it be.
        CHECK_FALSE(angle->automatic);
        CHECK(angle->start == system.angle);

        uc::Scene scene = sceneOf(*module, system.id, system.generations);
        CHECK(module->note(scene) == system.page);
        // Another angle is another drawing; the button brings the system's own back.
        uc::Scene turned = scene;
        turned.params[angle->id] = 77.0;
        module->tidy(turned);
        CHECK(turned.params[angle->id] == 77.0);
        CHECK_FALSE(module->samePicture(turned, scene));
        CHECK(module->readout(turned).lines.size() == module->readout(scene).lines.size() + 1);
        module->pressed(turned, "ownAngleButton");
        CHECK(turned.params[angle->id] == system.angle);
        CHECK(module->samePicture(turned, scene));
        // More or fewer generations of it are the same thing, more or less grown.
        uc::Scene younger = scene;
        younger.params[generations->id] = 1.0;
        CHECK(module->samePicture(younger, scene));
        // Too many generations are reined in.
        scene.params[generations->id] = 99.0;
        module->tidy(scene);
        CHECK(scene.params[generations->id] == mostGenerations(system));
    }

    // What the panel says.
    uc::Scene flake = sceneOf(*module, "snowflake", 4);
    uc::Readout said = module->readout(flake);
    REQUIRE(said.lines.size() == 3);
    CHECK(said.lines[0] == "Starts as F--F--F");
    CHECK(said.lines[1] == "Each F becomes F+F--F+F");
    CHECK(said.lines[2] == "4 generations: 768 lines.");
    flake.params["snowflakeGenerations"] = 9.0;
    CHECK(module->readout(flake).lines[2] == "9 generations: 786,432 lines.");
    flake.params["snowflakeGenerations"] = 1.0;
    CHECK(module->readout(flake).lines[2] == "1 generation: 12 lines.");
    uc::Scene seedling = sceneOf(*module, "plant", 0);
    said = module->readout(seedling);
    REQUIRE(said.lines.size() == 4);
    CHECK(said.lines[0] == "Starts as X");
    CHECK(said.lines[1] == "Each X becomes F+[[X]-X]-F[-FX]+X");
    CHECK(said.lines[2] == "Each F becomes FF");
    CHECK(said.lines[3] == "0 generations: nothing to draw yet.");
    said = module->readout(sceneOf(*module, "chance", 3));
    REQUIRE(said.lines.size() == 3);
    CHECK(said.lines[1] == "Each F becomes one of these, by chance: F[+F]F[-F]F F[+F]F F[-F]F");

    // The buttons.
    uc::Scene pressed = opening;
    module->pressed(pressed, "drawButton");
    CHECK(pressed.params["drawn"] == 0.0);
    CHECK(module->samePicture(pressed, opening));
    // ...and the clock that button starts: it runs until the drawing is whole, and then stops.
    CHECK(module->animate(pressed, 1.0));
    CHECK(pressed.params["drawn"] > 0.0);
    CHECK(pressed.params["drawn"] < 0.5);
    uc::Scene ahead = opening;
    ahead.params["drawn"] = 0.0;
    module->later(ahead, 1.0);
    CHECK(ahead.params["drawn"] == pressed.params["drawn"]);
    module->later(ahead, 1000.0);
    CHECK(ahead.params["drawn"] == 1.0);
    CHECK_FALSE(module->animate(ahead, 1.0));
    uc::Scene chance = sceneOf(*module, "chance", 5);
    const uc::Scene firstGrown = chance;
    module->pressed(chance, "growButton");
    CHECK(chance.params["seed"] == 1.0);
    CHECK_FALSE(module->samePicture(chance, firstGrown));  // another plant: it starts at the opening view

    // Views: every picture opens the same way, and none can be looked into further than a few steps.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    CHECK(module->openingView(flake).height == opening.view.height);
    for (int i = 0; i < systemCount(); ++i) {
        const SystemInfo& system = systemInfo(i);
        CAPTURE(system.id);
        const uc::Scene scene = sceneOf(*module, system.id, mostGenerations(system));
        const double shortest = module->shortestView(context, scene, 1080);
        CHECK(shortest >= 0.002);
        CHECK(shortest <= 1.0);
        CHECK(module->shortestView(context, sceneOf(*module, system.id, 1), 1080) >= shortest);
        CHECK_FALSE(module->samePicture(scene, sceneOf(*module, systemInfo((i + 1) % systemCount()).id, 2)));
    }
}

TEST_CASE("lsystems: the picture the card draws is the turtle's lines, as wide as they should be") {
    Graphics graphics;
    uc::ModuleRegistry registry;
    uc::Module* module = theModule(registry);

    const Lights lights = measuredLights(graphics, *module);

    struct Case {
        const char* name;
        const char* system;
        int generations;
        uc::View2D view;
        double thickness, brightness, drawnShare;
    };
    const Case cases[] = {
        {"a snowflake of a few broad lines", "snowflake", 2, {0.0, 0.0, 2.3}, 4.0, 1.0, 1.0},
        {"a bush, trunk broader than twig", "bush", 2, {0.0, 0.0, 2.3}, 4.0, 1.0, 1.0},
        {"a bush close to", "bush", 3, {0.1, -0.4, 0.5}, 1.0, 1.0, 1.0},
        {"fine lines, each thinner than a pixel", "hilbert", 5, {0.0, 0.0, 2.3}, 0.5, 4.0, 1.0},
        {"fine lines, brighter", "gosper", 4, {0.0, 0.0, 2.3}, 1.0, 3.0, 1.0},
        {"lines a little longer than a pixel", "dragon", 13, {0.0, 0.0, 2.3}, 1.0, 2.0, 1.0},
        {"lines shorter than a pixel", "dragon", 15, {0.0, 0.0, 2.3}, 1.0, 2.0, 1.0},
        {"lines less than half a pixel long", "dragon", 16, {0.013, 0.007, 2.3}, 1.0, 2.0, 1.0},
        {"lines between fine and broad", "bush", 3, {0.0, 0.0, 1.7}, 2.5, 1.0, 1.0},
        {"half drawn", "arrowhead", 5, {0.0, 0.0, 2.3}, 2.0, 1.0, 0.5},
        {"off to one side", "plant", 4, {0.7, 0.3, 1.1}, 2.0, 1.0, 1.0},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        const SystemInfo& system = systemCalled(c.system);
        uc::Scene scene = sceneOf(*module, c.system, c.generations);
        scene.view = c.view;
        scene.params["thickness"] = c.thickness;
        scene.params["brightness"] = c.brightness;
        scene.params["drawn"] = c.drawnShare;
        const int width = 320, height = 180;
        const uc::Image picture = pictured(graphics, *module, scene, width, height);
        const Drawing drawing = drawingOf(c.system, c.generations);
        const std::vector<double> cover = coverOf(system, drawing, c.view, width, height, c.thickness, c.brightness, c.drawnShare);
        double worst = 0.0, total = 0.0, counted = 0.0;
        int lit = 0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const double here = (lightAt(picture, x, y) - lights.ground) / (lights.line - lights.ground);
                const double there = cover[static_cast<size_t>(y) * width + static_cast<size_t>(x)];
                worst = std::max(worst, std::fabs(here - there));
                total += here;
                counted += there;
                lit += there > 0.02 ? 1 : 0;
            }
        }
        MESSAGE(std::string(c.name) << ": worst pixel " << worst << " apart; covered " << total << " pixels against " << counted << "; "
                                    << lit << " pixels lit");
        CHECK(worst < 0.04);
        CHECK(total == doctest::Approx(counted).epsilon(0.01));
        CHECK(lit > 200);
        CHECK(lit < width * height * 3 / 4);
    }
}

TEST_CASE("lsystems: lines shorter than a pixel give the same light wherever in the pixels they fall") {
    // A Hilbert curve whose steps are half a pixel long, every one of them along the rows or the
    // columns of pixels. Slide the view by eighths of a pixel: the lines fall differently in the
    // pixels each time, and the light they give must not change. (A line that faded in and out
    // over a pixel at each end gave a third more in some places than in others.)
    Graphics graphics;
    uc::ModuleRegistry registry;
    uc::Module* module = theModule(registry);
    const Lights lights = measuredLights(graphics, *module);
    const SystemInfo& system = systemCalled("hilbert");
    const int width = 320, height = 180, generations = 8;
    const Drawing drawing = drawingOf("hilbert", generations);
    const Fit fit = fitOf(drawing);
    const double perUnit = 0.5 / fit.step;  // half a pixel to a step
    uc::Scene scene = sceneOf(*module, "hilbert", generations);
    scene.params["brightness"] = 2.0;
    const double halfWidth = halfWidthOf(system, drawing, fit, 0) * perUnit;
    REQUIRE(halfWidth < 0.1);
    const double due = static_cast<double>(drawing.lines.size()) * 0.5 * 2.0 * halfWidth * 2.0;  // length x width x brightness
    double least = 1e300, most = 0.0;
    for (int slide = 0; slide < 8; ++slide) {
        scene.view = {slide / 8.0 / perUnit, slide / 8.0 / perUnit * 0.5, height / perUnit};
        const uc::Image picture = pictured(graphics, *module, scene, width, height);
        double total = 0.0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) total += (lightAt(picture, x, y) - lights.ground) / (lights.line - lights.ground);
        least = std::min(least, total);
        most = std::max(most, total);
    }
    MESSAGE("light between " << least << " and " << most << " pixels; due " << due);
    CHECK(most / least < 1.01);
    CHECK(least == doctest::Approx(due).epsilon(0.02));
    CHECK(most == doctest::Approx(due).epsilon(0.02));
}

TEST_CASE("lsystems: a line's colour says what Colour by asks of it") {
    // The triangle the snowflake starts as: three lines, one after another, all on the trunk, each
    // pointing its own way.
    Graphics graphics;
    uc::ModuleRegistry registry;
    uc::Module* module = theModule(registry);
    const SystemInfo& system = systemCalled("snowflake");
    const Drawing triangle = drawingOf("snowflake", 0);
    REQUIRE(triangle.lines.size() == 3);
    const Fit fit = fitOf(triangle);
    uc::Scene scene = module->defaultScene();
    scene.colour.palette = "Spectrum";
    scene.params["system"] = indexOf("snowflake");
    scene.params["snowflakeGenerations"] = 0.0;
    scene.params["thickness"] = 4.0;
    const auto coloursBy = [&](double colourBy) {
        scene.params["colourBy"] = colourBy;
        std::array<std::array<int, 3>, 3> colours{};
        for (size_t i = 0; i < 3; ++i) {
            const Line& line = triangle.lines[i];
            // The middle of each line, close to: the middle pixel is all line.
            scene.view = {(0.5 * (line.fromX + line.toX) - fit.middleX) * fit.step,
                          (0.5 * (line.fromY + line.toY) - fit.middleY) * fit.step, 0.3};
            const uc::Image picture = pictured(graphics, *module, scene, 64, 36);
            const size_t at = (static_cast<size_t>(18) * 64 + 32) * 4;
            colours[i] = {picture.rgba[at], picture.rgba[at + 1], picture.rgba[at + 2]};
        }
        return colours;
    };
    const auto apart = [](const std::array<int, 3>& a, const std::array<int, 3>& b) {
        return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]);
    };
    REQUIRE(halfWidthOf(system, triangle, fit, 0) * 4.0 * 36.0 / 0.3 > 1.2);
    const auto along = coloursBy(1.0);
    CHECK(apart(along[0], along[1]) > 40);
    CHECK(apart(along[1], along[2]) > 40);
    const auto deep = coloursBy(2.0);  // all three are on the trunk
    CHECK(deep[0] == deep[1]);
    CHECK(deep[1] == deep[2]);
    const auto pointing = coloursBy(3.0);
    CHECK(apart(pointing[0], pointing[1]) > 40);
    CHECK(apart(pointing[1], pointing[2]) > 40);
    CHECK(apart(pointing[0], pointing[2]) > 40);
    // "Whichever suits" is how far along, for a curve.
    CHECK(coloursBy(0.0) == along);
    // And whatever it is coloured by, a line is never too dark to see.
    for (const auto& colour : {along[0], along[1], along[2], deep[0], pointing[0], pointing[1], pointing[2]})
        CHECK(std::max({colour[0], colour[1], colour[2]}) > 120);
}

TEST_CASE("lsystems: where two broad lines cross, the one drawn later shows") {
    // The snowflake's triangle with its turns at 72 degrees is three sides of a five-pointed star:
    // the third line crosses the first. Coloured by how far along they come, the two differ.
    Graphics graphics;
    uc::ModuleRegistry registry;
    uc::Module* module = theModule(registry);
    const SystemInfo& system = systemCalled("snowflake");
    const Drawing star = drawn(system, rewritten(system, 0).letters, 72.0);
    REQUIRE(star.lines.size() == 3);
    const Line& first = star.lines[0];
    const Line& third = star.lines[2];
    // Where they cross: first.from + s (first.to - first.from) = third.from + t (third.to - third.from).
    const double ux = first.toX - first.fromX, uy = first.toY - first.fromY;
    const double vx = third.toX - third.fromX, vy = third.toY - third.fromY;
    const double wx = third.fromX - first.fromX, wy = third.fromY - first.fromY;
    const double cross = ux * vy - uy * vx;
    REQUIRE(std::fabs(cross) > 0.1);
    const double s = (wx * vy - wy * vx) / cross, t = (wx * uy - wy * ux) / cross;
    REQUIRE(s > 0.05);
    REQUIRE(s < 0.95);
    REQUIRE(t > 0.05);
    REQUIRE(t < 0.95);
    const Fit fit = fitOf(star);
    const double crossX = (first.fromX + s * ux - fit.middleX) * fit.step, crossY = (first.fromY + s * uy - fit.middleY) * fit.step;

    uc::Scene scene = module->defaultScene();
    scene.colour.stops = {{0.0, 255, 40, 40}, {1.0, 40, 40, 255}};
    scene.params["system"] = indexOf("snowflake");
    scene.params["snowflakeGenerations"] = 0.0;
    scene.params["snowflakeAngle"] = 72.0;
    scene.params["colourBy"] = 1.0;  // how far along
    scene.params["thickness"] = 4.0;
    const int width = 320, height = 180;
    scene.view = {crossX, crossY, 0.2};
    const uc::Image picture = pictured(graphics, *module, scene, width, height);
    const double perUnit = height / scene.view.height;
    const auto colourAt = [&](double alongX, double alongY, double pixels) {
        // So many pixels from the crossing along a line that points this way (y upwards on paper).
        const double length = std::hypot(alongX, alongY);
        const int x = width / 2 + static_cast<int>(std::lround(pixels * alongX / length));
        const int y = height / 2 - static_cast<int>(std::lround(pixels * alongY / length));
        const size_t at = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
        return std::array<int, 3>{picture.rgba[at], picture.rgba[at + 1], picture.rgba[at + 2]};
    };
    // Both lines are far broader than a pixel here, and 50 pixels along either is clear of the other.
    REQUIRE(halfWidthOf(system, star, fit, 0) * 4.0 * perUnit > 5.0);
    const std::array<int, 3> crossing = colourAt(1.0, 0.0, 0.0);
    const std::array<int, 3> onFirst = colourAt(ux, uy, 50.0), onThird = colourAt(vx, vy, 50.0);
    CHECK(onFirst[0] > onFirst[2] + 40);  // the first line is the redder...
    CHECK(onThird[2] > onThird[0]);       // ...and the third the bluer
    CHECK(crossing == onThird);
    CHECK(colourAt(vx, vy, -50.0) == onThird);
    CHECK(colourAt(ux, uy, -50.0) == onFirst);
}

TEST_CASE("lsystems: lines too fine to see singly cover as much of the picture as their length and width make") {
    // A Hilbert curve fills its square evenly. However many generations, and however much finer
    // than the pixels its lines are, the light it gives is its length times its width.
    Graphics graphics;
    uc::ModuleRegistry registry;
    uc::Module* module = theModule(registry);
    const Lights lights = measuredLights(graphics, *module);

    for (const char* id : {"hilbert", "gosper", "dragon", "island"}) {
        const SystemInfo& system = systemCalled(id);
        for (int generations = mostGenerations(system) - 4; generations <= mostGenerations(system); ++generations) {
            CAPTURE(id);
            CAPTURE(generations);
            uc::Scene scene = sceneOf(*module, id, generations);
            const int width = 320, height = 180;
            const Drawing drawing = drawingOf(id, generations);
            const Fit fit = fitOf(drawing);
            const double perUnit = height / scene.view.height;
            const double half = halfWidthOf(system, drawing, fit, 0) * perUnit;
            REQUIRE(half < 0.5);
            // Length times width, in pixels (every line is one step long).
            const double expected = static_cast<double>(drawing.lines.size()) * fit.step * perUnit * 2.0 * half;
            // Measured twice: once as it is, and once with Brightness set so that the busiest pixel
            // is a good half covered. (A picture holds 256 levels of light: a faint one, measured
            // back from them, is out by a few parts in a hundred.)
            double brightness = 1.0;
            for (int go = 0; go < 2; ++go) {
                scene.params["brightness"] = brightness;
                const uc::Image picture = pictured(graphics, *module, scene, width, height);
                double total = 0.0, most = 0.0;
                for (int y = 0; y < height; ++y) {
                    for (int x = 0; x < width; ++x) {
                        const double here = (lightAt(picture, x, y) - lights.ground) / (lights.line - lights.ground);
                        total += here;
                        most = std::max(most, here);
                    }
                }
                MESSAGE(std::string(id) << " " << generations << ", brightness " << brightness << ": covered " << total
                                        << " pixels, against " << expected * brightness << "; most " << most);
                REQUIRE(most < 0.97);  // nowhere so crowded that the sum is cut short
                REQUIRE(most > 0.02);
                CHECK(total == doctest::Approx(expected * brightness).epsilon(go == 0 ? 0.03 : 0.01));
                brightness = std::min(0.6 / most, 10.0);
            }
        }
    }
}
