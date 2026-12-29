// Reaction and diffusion: the sums on the processor (a step worked out by hand, what is kept
// and what is lost, what the named recipes do), the brush, the worlds the graphics card steps
// and paints against the same on the processor, and the module's clock, buttons and settings.
#include "FieldCheck.h"
#include "reaction/Chemistry.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace uc::modules::reaction;

namespace {

struct Bench {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    Bench() {
        uc::registerAllModules(registry);
        module = registry.find("reaction");
        REQUIRE(module != nullptr);
    }
};

std::vector<Cell> after(const Recipe& recipe, int width, int height, std::vector<Cell> cells, int steps) {
    std::vector<Cell> next;
    for (int i = 0; i < steps; ++i) {
        step(recipe, width, height, cells, next);
        cells.swap(next);
    }
    return cells;
}

double total(const std::vector<Cell>& cells) {
    double sum = 0.0;
    for (const Cell& cell : cells) sum += static_cast<double>(cell.u) + cell.v;
    return sum;
}

// How many separate patches of the second chemical there are (cells that touch by a side
// are one patch; the world's edges join).
int patches(const std::vector<Cell>& cells, int width, int height) {
    std::vector<char> seen(cells.size(), 0);
    std::vector<int> stack;
    int count = 0;
    for (int start = 0; start < width * height; ++start) {
        if (seen[static_cast<size_t>(start)] || cells[static_cast<size_t>(start)].v <= 0.1f) continue;
        ++count;
        stack.push_back(start);
        seen[static_cast<size_t>(start)] = 1;
        while (!stack.empty()) {
            const int at = stack.back();
            stack.pop_back();
            const int x = at % width, y = at / width;
            const int next[4] = {y * width + (x + 1) % width, y * width + (x + width - 1) % width, ((y + 1) % height) * width + x,
                                 ((y + height - 1) % height) * width + x};
            for (const int n : next)
                if (!seen[static_cast<size_t>(n)] && cells[static_cast<size_t>(n)].v > 0.1f) {
                    seen[static_cast<size_t>(n)] = 1;
                    stack.push_back(n);
                }
        }
    }
    return count;
}

// The greatest difference in the second chemical between a field the card gave and a world.
double apart(const std::vector<float>& field, const std::vector<Cell>& cells) {
    if (field.size() != cells.size()) return 1e9;
    double worst = 0.0;
    for (size_t i = 0; i < field.size(); ++i) worst = std::max(worst, std::fabs(static_cast<double>(field[i]) - cells[i].v));
    return worst;
}

}  // namespace

TEST_CASE("reaction: a step of the sums, worked out by hand") {
    const Recipe recipe{0.04f, 0.06f};
    // A world with nothing of the second chemical in it stays as it is, whatever the recipe.
    std::vector<Cell> empty(12 * 8);
    for (const Cell& cell : after(recipe, 12, 8, empty, 5)) {
        CHECK(cell.u == 1.0f);
        CHECK(cell.v == 0.0f);
    }
    // One cell by hand: u 0.5 and v 0.25 among neighbours whose sides hold (0.9, 0.1) each and
    // whose corners hold (1, 0).
    const Cell next = nextCell(recipe, Cell{0.5f, 0.25f}, Cell{3.6f, 0.4f}, Cell{4.0f, 0.0f});
    const double spreadU = 0.2 * 3.6 + 0.05 * 4.0 - 0.5, spreadV = 0.2 * 0.4 + 0.05 * 0.0 - 0.25;
    const double react = 0.5 * 0.25 * 0.25;
    CHECK(next.u == doctest::Approx(0.5 + spreadU - react + 0.04 * 0.5).epsilon(1e-6));
    CHECK(next.v == doctest::Approx(0.25 + 0.5 * spreadV + react - 0.1 * 0.25).epsilon(1e-6));
    // Spreading alone (nothing to react with, nothing fed or taken): a cell's worth of the second
    // chemical goes half to its neighbours, four parts to each at a side for one at a corner.
    std::vector<Cell> one(9 * 9, Cell{0.0f, 0.0f});
    one[4 * 9 + 4].v = 0.8f;
    const std::vector<Cell> spread = after(Recipe{0.0f, 0.0f}, 9, 9, one, 1);
    CHECK(spread[4 * 9 + 4].v == doctest::Approx(0.4f));
    CHECK(spread[4 * 9 + 5].v == doctest::Approx(0.08f));
    CHECK(spread[3 * 9 + 4].v == doctest::Approx(0.08f));
    CHECK(spread[3 * 9 + 3].v == doctest::Approx(0.02f));
    CHECK(spread[4 * 9 + 6].v == 0.0f);
    // Nothing fed and nothing taken away: what there is of the two together is kept, however it
    // spreads and reacts (the reaction makes one of the second from one of the first). (For a
    // while: with nothing taken away the second chemical runs away, and is cut off at 1.)
    Setup setup;
    setup.width = 48;
    setup.height = 32;
    setup.start = Start::One;
    std::vector<Cell> world = startOf(setup);
    const double before = total(world);
    world = after(Recipe{0.0f, 0.0f}, 48, 32, world, 10);
    CHECK(total(world) == doctest::Approx(before).epsilon(2e-6));
    CHECK(std::fabs(total(after(Recipe{0.02f, 0.0f}, 48, 32, startOf(setup), 10)) - before) > 0.1);
    setup.start = Start::Seeds;
    // And the edges join: the same world moved round them is the same world, moved.
    std::vector<Cell> moved(world.size());
    world = startOf(setup);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 48; ++x)
            moved[static_cast<size_t>((y + 20) % 32) * 48 + (x + 30) % 48] = world[static_cast<size_t>(y) * 48 + x];
    const std::vector<Cell> a = after(recipe, 48, 32, world, 60), b = after(recipe, 48, 32, moved, 60);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 48; ++x) {
            REQUIRE(b[static_cast<size_t>((y + 20) % 32) * 48 + (x + 30) % 48].u == a[static_cast<size_t>(y) * 48 + x].u);
            REQUIRE(b[static_cast<size_t>((y + 20) % 32) * 48 + (x + 30) % 48].v == a[static_cast<size_t>(y) * 48 + x].v);
        }
}

TEST_CASE("reaction: what recipes do") {
    Setup setup;
    setup.width = 128;
    setup.height = 96;
    setup.start = Start::One;
    const std::vector<Cell> start = startOf(setup);
    REQUIRE(patches(start, 128, 96) == 1);
    // Spots that divide: one seed becomes many separate spots, and goes on becoming more.
    const Recipe divide{0.0367f, 0.0649f};
    const std::vector<Cell> early = after(divide, 128, 96, start, 3000);
    const std::vector<Cell> late = after(divide, 128, 96, early, 5000);
    CHECK(patches(early, 128, 96) >= 4);
    CHECK(patches(late, 128, 96) > patches(early, 128, 96) + 4);
    CHECK(covered(late) > covered(early));
    // Mazes: one seed grows into stripes that join up, a few patches or one, over much of the
    // world.
    const std::vector<Cell> maze = after(Recipe{0.029f, 0.057f}, 128, 96, start, 8000);
    CHECK(covered(maze) > 0.4);
    CHECK(covered(maze) < 0.8);
    CHECK(patches(maze, 128, 96) < 12);
    // Too much taken away, and everything dies out.
    const std::vector<Cell> dead = after(Recipe{0.03f, 0.072f}, 128, 96, start, 3000);
    CHECK(covered(dead) == 0.0);
    for (const Cell& cell : dead) REQUIRE(cell.v < 1e-6f);
    // Nothing leaves the range the card keeps.
    for (const Cell& cell : late) {
        REQUIRE((cell.u >= 0.0f && cell.u <= 1.0f));
        REQUIRE((cell.v >= 0.0f && cell.v <= 1.0f));
    }
}

TEST_CASE("reaction: the brush") {
    const int width = 96, height = 64;
    Dab dab;
    dab.middleX = 40.0f;
    dab.middleY = 30.5f;  // (the middle of a row of cells)
    dab.halfX = 10.0f;
    dab.halfY = 0.0f;
    dab.radius = 3.0f;
    // All of a cell well inside, none of one outside, part of one at the edge; round ends.
    CHECK(cover(dab, width, height, 40, 30) == 1.0f);
    CHECK(cover(dab, width, height, 30, 32) == 1.0f);
    CHECK(cover(dab, width, height, 40, 28) == 1.0f);
    CHECK(cover(dab, width, height, 40, 27) == 0.5f);  // (its middle is 3 from the line: the soft edge)
    CHECK(cover(dab, width, height, 40, 26) == 0.0f);
    CHECK(cover(dab, width, height, 52, 30) == 1.0f);  // (past the end, within the round of it)
    CHECK(cover(dab, width, height, 54, 30) == 0.0f);
    CHECK(cover(dab, width, height, 52, 33) < cover(dab, width, height, 50, 33));
    // Round the world's edges.
    dab.middleX = 2.0f;
    CHECK(cover(dab, width, height, 94, 30) == 1.0f);
    CHECK(cover(dab, width, height, 80, 30) == 0.0f);
    // A touch with no length is a round spot.
    Dab spot;
    spot.middleX = 20.5f;
    spot.middleY = 20.5f;
    spot.radius = 4.0f;
    CHECK(cover(spot, width, height, 20, 20) == 1.0f);
    CHECK(cover(spot, width, height, 23, 20) == 1.0f);
    CHECK(cover(spot, width, height, 24, 20) == 0.5f);
    CHECK(cover(spot, width, height, 25, 20) == 0.0f);
    CHECK(cover(spot, width, height, 23, 23) > 0.0f);
    CHECK(cover(spot, width, height, 24, 24) == 0.0f);

    // Painting puts down the mixture patterns grow from; rubbing out puts back the empty state.
    std::vector<Cell> cells(static_cast<size_t>(width) * height);
    paint(cells, width, height, spot);
    CHECK(cells[20 * width + 20].u == kDrawnU);
    CHECK(cells[20 * width + 20].v == kDrawnV);
    CHECK(cells[40 * width + 60].u == 1.0f);
    CHECK(cells[40 * width + 60].v == 0.0f);
    // (At the soft edge each takes a cell part of the way.)
    CHECK(cells[20 * width + 24].u == 0.75f);
    CHECK(cells[20 * width + 24].v == 0.125f);
    const std::vector<Cell> painted = cells;
    spot.rubbing = true;
    paint(cells, width, height, spot);
    CHECK(cells[20 * width + 20].u == 1.0f);
    CHECK(cells[20 * width + 20].v == 0.0f);
    CHECK(cells[20 * width + 24].u == 0.875f);
    for (size_t i = 0; i < cells.size(); ++i) {
        REQUIRE(cells[i].u >= painted[i].u);
        REQUIRE(cells[i].v <= painted[i].v);
    }

    // A stroke is touches end to end, none long, however far it goes; its ends are where the
    // stroke's were (round the world, if it left it).
    std::vector<Dab> dabs;
    dabsFor(10.0, 12.0, 300.0, -50.0, 5.0, false, width, height, dabs);
    REQUIRE(dabs.size() > 4);
    double x = 10.0, y = 12.0;
    for (const Dab& one : dabs) {
        CHECK(std::hypot(one.halfX, one.halfY) * 2.0 <= height * 0.25 + 1e-3);
        CHECK(one.radius == 5.0f);
        CHECK((one.middleX >= 0.0f && one.middleX <= static_cast<float>(width)));
        CHECK((one.middleY >= 0.0f && one.middleY <= static_cast<float>(height)));
        // (Its beginning is where the last ended, give or take whole worlds.)
        const double fromX = one.middleX - one.halfX - x, fromY = one.middleY - one.halfY - y;
        CHECK(std::fabs(fromX - width * std::round(fromX / width)) < 1e-3);
        CHECK(std::fabs(fromY - height * std::round(fromY / height)) < 1e-3);
        x += 2.0 * one.halfX;
        y += 2.0 * one.halfY;
    }
    CHECK(x == doctest::Approx(300.0).epsilon(1e-5));
    CHECK(y == doctest::Approx(-50.0).epsilon(1e-5));
    // A brush broader than the world allows is narrowed; nonsense gives nothing.
    dabs.clear();
    dabsFor(1.0, 1.0, 2.0, 2.0, 500.0, true, width, height, dabs);
    REQUIRE(dabs.size() == 1);
    CHECK(dabs[0].radius <= height * 0.2f);
    CHECK(dabs[0].rubbing);
    dabs.clear();
    dabsFor(std::nan(""), 1.0, 2.0, 2.0, 3.0, false, width, height, dabs);
    dabsFor(1.0, 1.0, 1e300, 2.0, 3.0, false, width, height, dabs);
    CHECK(dabs.empty());
}

TEST_CASE("reaction: how worlds start") {
    Setup setup;
    setup.width = 320;
    setup.height = 180;
    setup.start = Start::Nothing;
    for (const Cell& cell : startOf(setup)) {
        REQUIRE(cell.u == 1.0f);
        REQUIRE(cell.v == 0.0f);
    }
    setup.start = Start::One;
    const std::vector<Cell> one = startOf(setup);
    CHECK(patches(one, 320, 180) == 1);
    CHECK(one[90 * 320 + 160].v == kDrawnV);
    CHECK(one[10 * 320 + 10].v == 0.0f);
    setup.start = Start::Seeds;
    const std::vector<Cell> seeds = startOf(setup);
    CHECK(patches(seeds, 320, 180) > kSeeds / 2);
    CHECK(patches(seeds, 320, 180) <= kSeeds);
    CHECK(covered(seeds) > 0.01);
    CHECK(covered(seeds) < 0.15);
    // The same number is the same start, another number another.
    const std::vector<Cell> again = startOf(setup);
    setup.seed = 2;
    const std::vector<Cell> other = startOf(setup);
    int differ = 0, same = 0;
    for (size_t i = 0; i < seeds.size(); ++i) {
        same += seeds[i].v == again[i].v ? 1 : 0;
        differ += seeds[i].v != other[i].v ? 1 : 0;
    }
    CHECK(same == static_cast<int>(seeds.size()));
    CHECK(differ > 500);
    // The colour goes up the palette with how much of the second chemical there is.
    CHECK(inkOf(0.0f) == 0.0f);
    CHECK(inkOf(0.18f) == doctest::Approx(0.36f));
    CHECK(inkOf(0.9f) == kFullInk);
}

TEST_CASE("reaction: the card steps a world as the processor does") {
    Bench bench;
    struct Named {
        const char* name;
        int pattern;
        float feed, kill;
    };
    for (const Named& named : {Named{"spots that divide", 0, 0.0367f, 0.0649f}, Named{"coral", 1, 0.0545f, 0.062f},
                               Named{"mazes", 2, 0.029f, 0.057f}, Named{"turmoil", 8, 0.026f, 0.051f}}) {
        CAPTURE(std::string(named.name));
        uc::Scene scene = bench.module->defaultScene();
        scene.params["size"] = 0.0;
        scene.params["pattern"] = named.pattern;
        scene.params["running"] = 0.0;
        scene.params["seed"] = 7.0;
        bench.module->tidy(scene);
        CHECK(scene.param("feed", 0.0) == doctest::Approx(named.feed));
        CHECK(scene.param("kill", 0.0) == doctest::Approx(named.kill));
        scene.view = bench.module->openingView(scene);
        Setup setup;
        setup.width = 320;
        setup.height = 180;
        setup.seed = 7;
        const Recipe recipe{named.feed, named.kill};
        std::vector<Cell> world = startOf(setup);
        int done = 0;
        // (Cards differ from the processor in how they round, and the difference has longer to
        // grow the longer the world runs.)
        struct Stage {
            int steps;
            double allowed;
        };
        for (const Stage& stage : {Stage{0, 0.0}, Stage{1, 1e-6}, Stage{40, 2e-5}, Stage{600, 2e-3}}) {
            CAPTURE(stage.steps);
            world = after(recipe, 320, 180, world, stage.steps - done);
            done = stage.steps;
            scene.params["generation"] = stage.steps;
            std::vector<float> field;
            REQUIRE(bench.module->renderField(bench.context, scene, 320, 180, field, 1));
            CHECK(apart(field, world) <= stage.allowed);
        }
        // And it has made something by then: the test is not of two empty worlds.
        CHECK(covered(world) > 0.03);
    }
}

TEST_CASE("reaction: the card paints on a world as the processor does, and the world carries on from it") {
    Bench bench;
    uc::Gpu& gpu = bench.graphics.gpu;
    const int width = 320, height = 180;
    uc::Texture target = gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(target);
    // Draws the scene's picture as the window's (surface 0) or as one being saved, to the end.
    const auto draw = [&](const uc::Scene& scene, int surface) {
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        frame.surface = surface;
        frame.budgetSeconds = 0.05;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (int calls = 0; calls < 100000 && drawn == uc::Drawn::Unfinished; ++calls)
            drawn = bench.module->render(bench.context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        std::vector<uint8_t> pixels;
        REQUIRE(gpu.read(target, pixels));
        return pixels;
    };
    const auto fieldOf = [&](const uc::Scene& scene) {
        std::vector<float> field;
        REQUIRE(bench.module->renderField(bench.context, scene, width, height, field, 1));
        return field;
    };
    const auto says = [&](const uc::Scene& scene, const char* words) {
        for (const std::string& line : bench.module->readout(scene).lines)
            if (line.find(words) != std::string::npos) return true;
        return false;
    };

    uc::Scene scene = bench.module->defaultScene();
    scene.params["size"] = 0.0;
    scene.params["start"] = 2.0;  // nothing
    scene.params["running"] = 0.0;
    scene.params["brush"] = 5.0;
    bench.module->tidy(scene);
    scene.view = bench.module->openingView(scene);
    CHECK(scene.param("draw", 0.0) == 1.0);
    CHECK(bench.module->brush(scene) == 5.5);
    Setup setup;
    setup.width = width;
    setup.height = height;
    setup.start = Start::Nothing;
    const Recipe recipe{0.0367f, 0.0649f};
    std::vector<Cell> expected = startOf(setup);
    draw(scene, 0);
    REQUIRE(apart(fieldOf(scene), expected) == 0.0);
    CHECK_FALSE(says(scene, "Changed by hand"));
    CHECK(says(scene, "Drag on the picture to paint"));

    // Strokes: one across the middle, one that leaves the world on the right and comes back on
    // the left, a dot. (The picture is in cells from the world's middle, upwards.)
    struct Line {
        double fromX, fromY, toX, toY;
        bool rubbing;
    };
    const auto strokes = [&](std::initializer_list<Line> lines) {
        bool begins = true;
        std::vector<Dab> dabs;
        for (const Line& one : lines) {
            uc::Stroke stroke;
            stroke.fromX = one.fromX;
            stroke.fromY = one.fromY;
            stroke.toX = one.toX;
            stroke.toY = one.toY;
            stroke.rubbing = one.rubbing;
            stroke.begins = begins;
            begins = false;
            bench.module->stroke(scene, stroke);
            dabsFor(one.fromX + 0.5 * width, 0.5 * height - one.fromY, one.toX + 0.5 * width, 0.5 * height - one.toY, 5.0, one.rubbing,
                    width, height, dabs);
        }
        for (const Dab& dab : dabs) paint(expected, width, height, dab);
    };
    strokes({{-60.0, -20.0, 40.0, 30.0, false}, {120.0, 50.0, 220.0, 70.0, false}, {-100.0, 60.0, -100.0, 60.0, false}});
    draw(scene, 0);
    CHECK(apart(fieldOf(scene), expected) < 1e-5);
    CHECK(covered(expected) > 0.03);
    CHECK(says(scene, "Changed by hand"));
    // Rubbing out a piece of it.
    strokes({{-20.0, 20.0, -20.0, -30.0, true}});
    draw(scene, 0);
    CHECK(apart(fieldOf(scene), expected) < 1e-5);
    CHECK(expected[static_cast<size_t>(90) * width + 140].v == 0.0f);

    // The world carries on from what was painted, and a picture saved of it shows it too.
    scene.params["generation"] = 300.0;
    const std::vector<uint8_t> window = draw(scene, 0);
    expected = after(recipe, width, height, expected, 300);
    CHECK(apart(fieldOf(scene), expected) < 1e-3);
    CHECK(covered(expected) > 0.005);
    const std::vector<uint8_t> saved = draw(scene, uc::Frame::kExportSurface);
    CHECK(saved == window);

    // Another recipe part of the way through: the world carries on with it from where it was.
    scene.params["pattern"] = 2.0;
    bench.module->tidy(scene);
    CHECK(scene.param("generation", 0.0) == 300.0);
    scene.params["generation"] = 500.0;
    draw(scene, 0);
    expected = after(Recipe{0.029f, 0.057f}, width, height, expected, 200);
    CHECK(apart(fieldOf(scene), expected) < 2e-3);

    // Start again: the world as its settings make it from the start, which is empty; and again
    // when it is pressed with the world still at its start.
    bench.module->pressed(scene, "again");
    bench.module->tidy(scene);
    CHECK(scene.param("generation", 1.0) == 0.0);
    draw(scene, 0);
    expected = startOf(setup);
    CHECK(apart(fieldOf(scene), expected) == 0.0);
    CHECK_FALSE(says(scene, "Changed by hand"));
    strokes({{0.0, 0.0, 30.0, 0.0, false}});
    draw(scene, 0);
    CHECK(apart(fieldOf(scene), expected) < 1e-5);
    CHECK(covered(expected) > 0.0);
    bench.module->pressed(scene, "again");
    bench.module->tidy(scene);
    draw(scene, 0);
    expected = startOf(setup);
    CHECK(apart(fieldOf(scene), expected) == 0.0);

    // A picture saved of a world that was painted on, made afresh and painted on again shows
    // the new painting, though both were of as many touches.
    {
        const auto touch = [&](double x, double y) {
            uc::Stroke s;
            s.fromX = s.toX = x;
            s.fromY = s.toY = y;
            s.begins = true;
            bench.module->stroke(scene, s);
        };
        touch(-50.0, 20.0);
        const std::vector<uint8_t> first = draw(scene, 0);
        CHECK(draw(scene, uc::Frame::kExportSurface) == first);
        // (Another world in the window, and back: the window's is made afresh, the saved one's
        // is not.)
        uc::Scene elsewhere = scene;
        elsewhere.params["seed"] = 99.0;
        elsewhere.params["start"] = 0.0;
        bench.module->tidy(elsewhere);
        CHECK(bench.module->showsByItself(elsewhere));
        draw(elsewhere, 0);
        touch(60.0, -30.0);
        const std::vector<uint8_t> second = draw(scene, 0);
        CHECK(second != first);
        CHECK(draw(scene, uc::Frame::kExportSurface) == second);
        bench.module->pressed(scene, "again");
        bench.module->tidy(scene);
        draw(scene, 0);
    }
    // (An empty dish: ambient mode is told there is nothing to see in it.)
    CHECK_FALSE(bench.module->showsByItself(scene));

    // With the box unticked the mouse paints nothing, and there is no brush.
    scene.params["draw"] = 0.0;
    CHECK(bench.module->brush(scene) == 0.0);
    uc::Stroke idle;
    idle.fromX = idle.toX = 10.0;
    bench.module->stroke(scene, idle);
    draw(scene, 0);
    CHECK(apart(fieldOf(scene), expected) == 0.0);
}

TEST_CASE("reaction: a scene with another recipe is another world, unless the recipe moved as the world ran") {
    Bench bench;
    uc::Gpu& gpu = bench.graphics.gpu;
    const int width = 320, height = 180;
    uc::Texture target = gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(target);
    const auto draw = [&](const uc::Scene& scene) {
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        frame.budgetSeconds = 0.05;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (int calls = 0; calls < 100000 && drawn == uc::Drawn::Unfinished; ++calls)
            drawn = bench.module->render(bench.context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        std::vector<uint8_t> pixels;
        REQUIRE(gpu.read(target, pixels));
        return pixels;
    };
    const auto fieldOf = [&](const uc::Scene& scene) {
        std::vector<float> field;
        REQUIRE(bench.module->renderField(bench.context, scene, width, height, field, 1));
        return field;
    };
    const auto says = [&](const uc::Scene& scene, const char* words) {
        for (const std::string& line : bench.module->readout(scene).lines)
            if (line.find(words) != std::string::npos) return true;
        return false;
    };
    // A scene as a place to visit is: a pattern, a start and a step, and nothing kept from before.
    const auto place = [&](int pattern, double steps) {
        uc::Scene scene = bench.module->defaultScene();
        scene.params.clear();
        scene.params["size"] = 0.0;
        scene.params["pattern"] = pattern;
        scene.params["seed"] = 7.0;
        scene.params["running"] = 0.0;
        scene.params["generation"] = steps;
        bench.module->tidy(scene);
        scene.view = bench.module->openingView(scene);
        return scene;
    };
    Setup setup;
    setup.width = width;
    setup.height = height;
    setup.seed = 7;
    const Recipe spots{0.0367f, 0.0649f}, coral{0.0545f, 0.062f}, mazes{0.029f, 0.057f};
    const std::vector<Cell> start = startOf(setup);

    // Spots at step 300 in the window; then the place "coral", further on, with the same start.
    // It is coral from its own start, not the spots carried on, and nothing says it was changed.
    uc::Scene first = place(0, 300.0);
    draw(first);
    CHECK(apart(fieldOf(first), after(spots, width, height, start, 300)) < 2e-3);
    uc::Scene second = place(1, 400.0);
    const std::vector<uint8_t> picture = draw(second);
    const std::vector<Cell> coralAt400 = after(coral, width, height, start, 400);
    CHECK(apart(fieldOf(second), coralAt400) < 2e-3);
    CHECK_FALSE(says(second, "Changed by hand"));
    // (The window's picture is of that world too: the same as a module that never saw the spots.)
    {
        Bench other;
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        frame.budgetSeconds = 0.05;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (int calls = 0; calls < 100000 && drawn == uc::Drawn::Unfinished; ++calls)
            drawn = other.module->render(other.context, second, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        std::vector<uint8_t> pixels;
        REQUIRE(gpu.read(target, pixels));
        CHECK(pixels == picture);
    }

    // The recipe moved in the scene in hand, as the user's own does: the world carries on with
    // it from where it was, and says so.
    second.params["pattern"] = 2.0;
    bench.module->tidy(second);
    CHECK(second.param("generation", 0.0) == 400.0);
    second.params["generation"] = 460.0;
    draw(second);
    CHECK(says(second, "Changed by hand"));
    CHECK(apart(fieldOf(second), after(mazes, width, height, coralAt400, 60)) < 2e-3);

    // Looking through the patterns while the world stands still changes nothing: back at the
    // recipe it began with, it is still the world its settings make from the start.
    uc::Scene still = place(0, 200.0);
    draw(still);
    still.params["pattern"] = 2.0;
    bench.module->tidy(still);
    draw(still);
    still.params["pattern"] = 0.0;
    bench.module->tidy(still);
    draw(still);
    CHECK_FALSE(says(still, "Changed by hand"));
    still.params["generation"] = 260.0;
    draw(still);
    CHECK_FALSE(says(still, "Changed by hand"));
    CHECK(apart(fieldOf(still), after(spots, width, height, start, 260)) < 2e-3);

    // At its start a world takes whatever recipe is in hand, with nothing made afresh: what was
    // painted on an empty dish stays when another pattern is picked.
    uc::Scene dish = place(1, 0.0);
    dish.params["start"] = 2.0;
    bench.module->tidy(dish);
    dish.params["generation"] = 0.0;
    uc::Stroke stroke;
    stroke.fromX = -20.0;
    stroke.toX = 20.0;
    stroke.begins = true;
    bench.module->stroke(dish, stroke);
    draw(dish);
    const std::vector<float> painted = fieldOf(dish);
    CHECK(*std::max_element(painted.begin(), painted.end()) > 0.2f);
    dish.params["pattern"] = 4.0;
    bench.module->tidy(dish);
    draw(dish);
    CHECK(fieldOf(dish) == painted);

    // The view moved across the world's edge, and up: the cells shown are the ones round the
    // other side.
    uc::Scene moved = place(0, 300.0);
    moved.view.x += 163.0;
    moved.view.y += 7.0;
    const std::vector<Cell> spotsAt300 = after(spots, width, height, start, 300);
    const std::vector<float> field = fieldOf(moved);
    REQUIRE(field.size() == spotsAt300.size());
    double worst = 0.0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const Cell& cell = spotsAt300[static_cast<size_t>((y - 7 + height) % height) * width + (x + 163) % width];
            worst = std::max(worst, std::fabs(static_cast<double>(field[static_cast<size_t>(y) * width + x]) - cell.v));
        }
    CHECK(worst < 2e-3);
}

TEST_CASE("reaction: the clock, the buttons and the settings") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("reaction");
    REQUIRE(module != nullptr);
    uc::Scene scene = module->defaultScene();
    module->tidy(scene);
    CHECK(module->note(scene) == "reaction");
    CHECK(scene.param("pattern", -1.0) == 0.0);
    CHECK(module->openingView(scene).height == 360.0);

    // The clock runs at the speed set, stops when it is told to, and a video's frames are later.
    scene.params["speed"] = 100.0;
    CHECK(module->animate(scene, 0.05));
    CHECK(scene.param("generation", 0.0) == doctest::Approx(5.0));
    uc::Scene film = scene;
    module->later(film, 2.0);
    CHECK(film.param("generation", 0.0) == doctest::Approx(205.0));
    scene.params["running"] = 0.0;
    CHECK_FALSE(module->animate(scene, 0.05));
    CHECK(scene.param("generation", 0.0) == doctest::Approx(5.0));

    // A pattern picked by name sets the recipe, and the world's clock carries on.
    scene.params["pattern"] = 3.0;
    module->tidy(scene);
    CHECK(scene.param("feed", 0.0) == doctest::Approx(0.039));
    CHECK(scene.param("kill", 0.0) == doctest::Approx(0.058));
    CHECK(scene.param("generation", 0.0) == doctest::Approx(5.0));
    module->tidy(scene);
    CHECK(scene.param("pattern", -1.0) == 3.0);
    // The recipe moved by hand: the pattern says "Your own", and the recipe stays as moved.
    scene.params["feed"] = 0.045;
    module->tidy(scene);
    const double own = scene.param("pattern", -1.0);
    CHECK(own == module->params()[0].highest);
    CHECK(scene.param("feed", 0.0) == 0.045);
    CHECK(scene.param("kill", 0.0) == doctest::Approx(0.058));
    module->tidy(scene);
    CHECK(scene.param("feed", 0.0) == 0.045);
    // A scene written by hand with a pattern's name and nothing else gets its recipe.
    uc::Scene written;
    written.module = "reaction";
    written.params["pattern"] = 2.0;
    module->tidy(written);
    CHECK(written.param("feed", 0.0) == doctest::Approx(0.029));
    CHECK(written.param("kill", 0.0) == doctest::Approx(0.057));
    // And one that says the recipe is its own keeps it.
    uc::Scene mine;
    mine.module = "reaction";
    mine.params["pattern"] = own;
    mine.params["feed"] = 0.02;
    mine.params["kill"] = 0.05;
    module->tidy(mine);
    CHECK(mine.param("feed", 0.0) == 0.02);
    CHECK(mine.param("kill", 0.0) == 0.05);

    // Another size or another start is another world, from step 0; Start again and Another start
    // go back to 0 too, and Another start is a different scattering each time for a long while.
    scene.params["size"] = 0.0;
    module->tidy(scene);
    CHECK(scene.param("generation", 1.0) == 0.0);
    scene.params["generation"] = 40.0;
    scene.params["start"] = 1.0;
    module->tidy(scene);
    CHECK(scene.param("generation", 1.0) == 0.0);
    scene.params["generation"] = 40.0;
    module->pressed(scene, "again");
    module->tidy(scene);
    CHECK(scene.param("generation", 1.0) == 0.0);
    std::vector<double> seeds;
    for (int i = 0; i < 200; ++i) {
        scene.params["generation"] = 9.0;
        module->pressed(scene, "another");
        module->tidy(scene);
        CHECK(scene.param("generation", 1.0) == 0.0);
        const double seed = scene.param("seed", 0.0);
        CHECK(std::find(seeds.begin(), seeds.end(), seed) == seeds.end());
        seeds.push_back(seed);
    }
    // The same size is the same picture as far as the view goes; another size is not.
    uc::Scene other = scene;
    other.params["pattern"] = 4.0;
    CHECK(module->samePicture(scene, other));
    other.params["size"] = 2.0;
    CHECK_FALSE(module->samePicture(scene, other));

    // Nonsense does no harm.
    uc::Scene nonsense = module->defaultScene();
    for (auto& entry : nonsense.params) entry.second = std::nan("");
    module->tidy(nonsense);
    CHECK(module->readout(nonsense).lines.size() >= 1);
    nonsense.params["feed"] = 1e300;
    nonsense.params["kill"] = -1e300;
    nonsense.params["brush"] = 1e300;
    nonsense.params["generation"] = -5.0;
    module->tidy(nonsense);
    CHECK(module->brush(nonsense) >= 0.0);
    module->animate(nonsense, 0.016);
    CHECK(nonsense.param("generation", -1.0) >= 0.0);
    CHECK(module->readout(nonsense).lines.size() >= 1);
}
