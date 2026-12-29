// Sandpiles: the rules on the processor (toppling worked out by hand, that the order of
// toppling does not matter, the carpet a heap leaves), pouring, the tables the graphics card
// topples and pours on against the same on the processor, square for square, and the module's
// clock, buttons and settings.
#include "FieldCheck.h"
#include "sandpiles/Sand.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

using namespace uc::modules::sandpiles;

namespace {

struct Bench {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    Bench() {
        uc::registerAllModules(registry);
        module = registry.find("sandpiles");
        REQUIRE(module != nullptr);
    }
};

// Rounds of toppling until nothing is left to topple; how many it took.
int settle(int width, int height, std::vector<uint32_t>& cells) {
    std::vector<uint32_t> next;
    int rounds = 0;
    while (!settled(cells)) {
        step(width, height, cells, next);
        cells.swap(next);
        ++rounds;
        REQUIRE(rounds < 1000000);
    }
    return rounds;
}

// The same, one square at a time and one four at a time, in the order given (forwards or
// backwards through the table, over and over).
void settleOneByOne(int width, int height, std::vector<uint32_t>& cells, bool backwards) {
    bool any = true;
    while (any) {
        any = false;
        for (int k = 0; k < width * height; ++k) {
            const int at = backwards ? width * height - 1 - k : k;
            if (cells[static_cast<size_t>(at)] < kTopplesAt) continue;
            any = true;
            cells[static_cast<size_t>(at)] -= kTopplesAt;
            const int x = at % width, y = at / width;
            if (x > 0) ++cells[static_cast<size_t>(at - 1)];
            if (x < width - 1) ++cells[static_cast<size_t>(at + 1)];
            if (y > 0) ++cells[static_cast<size_t>(at - width)];
            if (y < height - 1) ++cells[static_cast<size_t>(at + width)];
        }
    }
}

// How many squares of a field the card gave differ from a table.
int differing(const std::vector<float>& field, const std::vector<uint32_t>& cells) {
    int differ = field.size() == cells.size() ? 0 : 1000000;
    for (size_t i = 0; i < field.size() && i < cells.size(); ++i) differ += field[i] != static_cast<float>(cells[i]) ? 1 : 0;
    return differ;
}

}  // namespace

TEST_CASE("sandpiles: toppling, worked out by hand") {
    const auto at = [](const std::vector<uint32_t>& cells, int x, int y) { return cells[static_cast<size_t>(y) * 5 + x]; };
    std::vector<uint32_t> cells(25, 0), next;
    // Three grains stay where they are.
    cells[12] = 3;
    step(5, 5, cells, next);
    CHECK(next == cells);
    CHECK(settled(cells));
    // Four topple: one to each of the four squares beside it, none to the corners.
    cells[12] = 4;
    CHECK_FALSE(settled(cells));
    CHECK(toppling(cells) == 1);
    step(5, 5, cells, next);
    CHECK(at(next, 2, 2) == 0);
    CHECK(at(next, 1, 2) == 1);
    CHECK(at(next, 3, 2) == 1);
    CHECK(at(next, 2, 1) == 1);
    CHECK(at(next, 2, 3) == 1);
    CHECK(at(next, 1, 1) == 0);
    CHECK(grainsIn(next) == 4);
    // Seven: four go, three stay. Nine: two fours go, one grain stays.
    cells[12] = 7;
    step(5, 5, cells, next);
    CHECK(at(next, 2, 2) == 3);
    CHECK(at(next, 1, 2) == 1);
    cells[12] = 9;
    step(5, 5, cells, next);
    CHECK(at(next, 2, 2) == 1);
    CHECK(at(next, 3, 2) == 2);
    CHECK(grainsIn(next) == 9);
    // Neighbours that topple in the same round give to each other.
    cells[12] = 4;
    cells[13] = 4;
    step(5, 5, cells, next);
    CHECK(at(next, 2, 2) == 1);
    CHECK(at(next, 3, 2) == 1);
    CHECK(at(next, 4, 2) == 1);
    CHECK(grainsIn(next) == 8);
    // At the table's edge a grain is lost, and at a corner two.
    std::fill(cells.begin(), cells.end(), 0U);
    cells[2] = 4;  // the middle of the top edge
    step(5, 5, cells, next);
    CHECK(grainsIn(next) == 3);
    cells[2] = 0;
    cells[0] = 4;
    step(5, 5, cells, next);
    CHECK(grainsIn(next) == 2);
    CHECK(at(next, 1, 0) == 1);
    CHECK(at(next, 0, 1) == 1);
    // The colours: none, one, two and three grains apart, and a toppling square further still.
    CHECK(inkOf(0) == 0.0f);
    CHECK(inkOf(1) < inkOf(2));
    CHECK(inkOf(2) < inkOf(3));
    CHECK(inkOf(3) < inkOf(4));
    CHECK(inkOf(4) == inkOf(4000));
}

TEST_CASE("sandpiles: the order of toppling does not matter") {
    // (Why the model is called abelian: Dhar, 1990.)
    std::mt19937 dice(11);
    for (int trial = 0; trial < 6; ++trial) {
        CAPTURE(trial);
        const int width = 24, height = 16;
        std::vector<uint32_t> start(static_cast<size_t>(width) * height);
        for (uint32_t& cell : start) cell = dice() % 10;
        start[dice() % start.size()] += 300;
        std::vector<uint32_t> together = start, forwards = start, backwards = start;
        settle(width, height, together);
        settleOneByOne(width, height, forwards, false);
        settleOneByOne(width, height, backwards, true);
        CHECK(settled(together));
        CHECK(together == forwards);
        CHECK(together == backwards);
        CHECK(grainsIn(together) < grainsIn(start));  // (so full a table sheds sand over its edge)
    }
}

TEST_CASE("sandpiles: a heap leaves a carpet with the square's symmetries") {
    Setup setup;
    setup.width = 97;
    setup.height = 97;
    setup.pile = 6000;
    std::vector<uint32_t> cells = startOf(setup);
    CHECK(cells[static_cast<size_t>(48) * 97 + 48] == 6000);
    CHECK(grainsIn(cells) == 6000);
    const int rounds = settle(97, 97, cells);
    CHECK(rounds > 500);
    CHECK(rounds < 3000);
    // Nothing reached the edge, so no grain was lost; and it is at rest.
    CHECK(grainsIn(cells) == 6000);
    CHECK(tableAt(setup, rounds) == cells);
    CHECK(tableAt(setup, rounds + 50) == cells);
    CHECK(tableAt(setup, rounds - 1) != cells);
    // The same turned a quarter turn, and in a mirror.
    int reach = 0;
    for (int y = 0; y < 97; ++y)
        for (int x = 0; x < 97; ++x) {
            const uint32_t here = cells[static_cast<size_t>(y) * 97 + x];
            REQUIRE(here == cells[static_cast<size_t>(x) * 97 + (96 - y)]);
            REQUIRE(here == cells[static_cast<size_t>(y) * 97 + (96 - x)]);
            if (here > 0) reach = std::max(reach, std::abs(x - 48));
        }
    // It is roughly round: about as far along the diagonal as along the row, and a good way
    // short of the table's edge.
    CHECK(reach > 20);
    CHECK(reach < 40);
    int diagonal = 0;
    for (int k = 0; k < 48; ++k)
        if (cells[static_cast<size_t>(48 + k) * 97 + 48 + k] > 0) diagonal = k;
    CHECK(diagonal * 1.4142 > reach * 0.8);
    CHECK(diagonal * 1.4142 < reach * 1.2);
    // Most of the carpet's squares hold two or three grains.
    int full = 0, covered = 0;
    for (const uint32_t grains : cells) {
        covered += grains > 0 ? 1 : 0;
        full += grains >= 2 ? 1 : 0;
    }
    CHECK(full > covered * 0.6);

    // Sand everywhere to begin with: one grain short of toppling, and one grain more in the
    // middle sets off an avalanche in which every square topples, and sand is shed over the
    // edge. (Most squares get back the four grains they gave, and end as they began.)
    Setup brink;
    brink.width = 33;
    brink.height = 33;
    brink.pile = 1;
    brink.level = 3;
    std::vector<uint32_t> table = startOf(brink);
    const std::vector<uint32_t> before = table;
    CHECK(grainsIn(table) == 33ULL * 33 * 3 + 1);
    std::vector<char> toppled(table.size(), 0);
    std::vector<uint32_t> following;
    while (!settled(table)) {
        for (size_t i = 0; i < table.size(); ++i)
            if (table[i] >= kTopplesAt) toppled[i] = 1;
        step(33, 33, table, following);
        table.swap(following);
    }
    CHECK(std::count(toppled.begin(), toppled.end(), 1) == 33 * 33);
    CHECK(grainsIn(table) < grainsIn(before));
    int changed = 0;
    for (size_t i = 0; i < table.size(); ++i) changed += table[i] != before[i] ? 1 : 0;
    CHECK(changed > 0);
    CHECK(changed < 33 * 33 / 4);
    // No pile: the level alone, at rest.
    brink.pile = 0;
    CHECK(settled(startOf(brink)));
}

TEST_CASE("sandpiles: pouring and sweeping") {
    const int width = 40, height = 30;
    std::vector<uint32_t> cells(static_cast<size_t>(width) * height, 1);
    // A hand one square broad pours on one square; a broader one on a round patch.
    pour(cells, width, height, Dab{10, 10, 0, 5});
    CHECK(cells[10 * width + 10] == 6);
    CHECK(cells[10 * width + 11] == 1);
    CHECK(grainsIn(cells) == 1200 + 5);
    pour(cells, width, height, Dab{25, 15, 2, 10});
    CHECK(cells[15 * width + 25] == 11);
    CHECK(cells[15 * width + 27] == 11);
    CHECK(cells[13 * width + 26] == 11);
    CHECK(cells[13 * width + 27] == 1);  // (the corner of the square round it)
    CHECK(cells[15 * width + 28] == 1);
    CHECK(grainsIn(cells) == 1205 + 21 * 10);  // (a patch of radius 2 is 21 squares)
    // Sweeping leaves nothing; beyond the table's edge there is nothing to pour on.
    pour(cells, width, height, Dab{25, 15, 3, -1});
    CHECK(cells[15 * width + 25] == 0);
    CHECK(cells[15 * width + 28] == 0);
    CHECK(cells[15 * width + 29] == 1);
    const unsigned long long had = grainsIn(cells);
    pour(cells, width, height, Dab{-50, 10, 4, 7});
    pour(cells, width, height, Dab{10, 500, 4, 7});
    CHECK(grainsIn(cells) == had);
    pour(cells, width, height, Dab{0, 0, 1, 2});
    CHECK(grainsIn(cells) == had + 4 * 2);  // (the four squares of the patch that are on the table)
    // No square is given more than it can keep.
    pour(cells, width, height, Dab{5, 5, 0, 2000000000});
    CHECK(cells[5 * width + 5] == kMostGrains);

    // A stroke: one touch on each square the hand passes over, none where it has not moved on
    // (unless the stroke begins there), however far it went in one go.
    std::vector<Dab> dabs;
    dabsFor(3.2, 4.9, 3.8, 4.1, 0, 50, true, dabs);
    REQUIRE(dabs.size() == 1);
    CHECK(dabs[0].x == 3);
    CHECK(dabs[0].y == 4);
    CHECK(dabs[0].grains == 50);
    dabsFor(3.8, 4.1, 3.3, 4.6, 0, 50, false, dabs);
    CHECK(dabs.size() == 1);
    dabsFor(3.3, 4.6, 9.5, 6.5, 2, 50, false, dabs);
    REQUIRE(dabs.size() == 7);
    CHECK(dabs[1].x == 4);
    CHECK(dabs[6].x == 9);
    CHECK(dabs[6].y == 6);
    CHECK(dabs[6].radius == 2);
    for (size_t i = 2; i < dabs.size(); ++i) {
        CHECK(std::abs(dabs[i].x - dabs[i - 1].x) <= 1);
        CHECK(std::abs(dabs[i].y - dabs[i - 1].y) <= 1);
    }
    // The first touch of a stroke that begins stands alone; each one after is joined to the
    // one before, and gives nothing to the squares that one covered.
    dabs.clear();
    dabsFor(10.5, 10.5, 14.5, 10.5, 3, 50, true, dabs);
    REQUIRE(dabs.size() == 5);
    CHECK_FALSE(dabs[0].joined);
    for (size_t i = 1; i < dabs.size(); ++i) {
        CHECK(dabs[i].joined);
        CHECK(dabs[i].fromX == dabs[i - 1].x);
        CHECK(dabs[i].fromY == dabs[i - 1].y);
    }
    CHECK(covers(dabs[0], 10, 10));
    CHECK_FALSE(covers(dabs[1], 10, 10));  // (the touch before had it)
    CHECK(covers(dabs[1], 14, 10));        // (new under the hand: three squares ahead of its middle)
    CHECK_FALSE(covers(dabs[1], 15, 10));
    // (A stroke that carries on from an earlier one is joined to where that one ended.)
    dabs.clear();
    dabsFor(14.5, 10.5, 15.5, 10.5, 3, 50, false, dabs);
    REQUIRE(dabs.size() == 1);
    CHECK(dabs[0].joined);
    CHECK(dabs[0].fromX == 14);
    // So a broad hand dragged straight gives every square it passes over its grains once,
    // whichever way it goes; and dragged on a slant, a few squares at its rim twice or three
    // times, where before the middle of its path had them dozens of times.
    for (int radius = 0; radius <= kBroadestHand; ++radius) {
        struct Way {
            double toX, toY;
            uint32_t most;
        };
        for (const Way& way : {Way{70.5, 20.5, 1}, Way{20.5, 70.5, 1}, Way{70.5, 70.5, 1}, Way{70.5, 43.5, 3}, Way{31.5, 70.5, 3}}) {
            CAPTURE(radius);
            CAPTURE(way.toX);
            std::vector<uint32_t> table(100 * 100, 0);
            dabs.clear();
            dabsFor(20.5, 20.5, way.toX, way.toY, radius, 1, true, dabs);
            for (const Dab& dab : dabs) pour(table, 100, 100, dab);
            uint32_t most = 0;
            unsigned long long twice = 0;
            for (const uint32_t grains : table) {
                most = std::max(most, grains);
                twice += grains > 1 ? 1 : 0;
            }
            CHECK(most >= 1);
            CHECK(most <= way.most);
            CHECK(twice * 20 <= grainsIn(table));  // (no more than a twentieth of them)
            // And none is left out: every square within the hand's reach of the path has some.
            for (const Dab& dab : dabs)
                for (int y = dab.y - radius; y <= dab.y + radius; ++y)
                    for (int x = dab.x - radius; x <= dab.x + radius; ++x)
                        if (patchCovers(dab.x, dab.y, radius, x, y)) CHECK(table[static_cast<size_t>(y) * 100 + x] >= 1);
        }
    }
    // A touch that reaches no square of the table is known for one.
    CHECK(reaches(Dab{-3, 5, 3, 1}, 40, 30));
    CHECK_FALSE(reaches(Dab{-4, 5, 3, 1}, 40, 30));
    CHECK(reaches(Dab{42, 32, 3, 1}, 40, 30));
    CHECK_FALSE(reaches(Dab{43, 5, 3, 1}, 40, 30));
    CHECK_FALSE(reaches(Dab{5, 33, 3, 1}, 40, 30));
    // Sweeping, a hand broader than is allowed, a stroke from far away, and nonsense.
    dabs.clear();
    dabsFor(1.0, 1.0, 1.0, 1.0, 99, -1, true, dabs);
    REQUIRE(dabs.size() == 1);
    CHECK(dabs[0].grains == -1);
    CHECK(dabs[0].radius == kBroadestHand);
    dabs.clear();
    dabsFor(0.0, 0.0, 90000.0, 10.0, 0, 5, false, dabs);
    CHECK(dabs.size() == 512);
    dabs.clear();
    dabsFor(std::nan(""), 0.0, 1.0, 1.0, 0, 5, true, dabs);
    dabsFor(0.0, 0.0, 1e300, 1.0, 0, 5, true, dabs);
    CHECK(dabs.empty());
}

TEST_CASE("sandpiles: the card topples a table as the processor does, square for square") {
    Bench bench;
    struct Kind {
        const char* name;
        int pile, level;
    };
    for (const Kind& kind : {Kind{"a heap", 3000, 0}, Kind{"a heap on sand", 400, 2}, Kind{"one grain on the brink", 1, 3}}) {
        CAPTURE(std::string(kind.name));
        uc::Scene scene = bench.module->defaultScene();
        scene.params["size"] = 0.0;
        scene.params["pile"] = kind.pile;
        scene.params["level"] = kind.level;
        scene.params["running"] = 0.0;
        bench.module->tidy(scene);
        scene.view = bench.module->openingView(scene);
        Setup setup;
        setup.width = 256;
        setup.height = 144;
        setup.pile = static_cast<uint32_t>(kind.pile);
        setup.level = static_cast<uint32_t>(kind.level);
        std::vector<uint32_t> table = startOf(setup), next;
        int done = 0;
        for (const int rounds : {0, 1, 2, 7, 60, 400}) {
            CAPTURE(rounds);
            for (; done < rounds; ++done) {
                step(256, 144, table, next);
                table.swap(next);
            }
            scene.params["generation"] = rounds;
            std::vector<float> field;
            REQUIRE(bench.module->renderField(bench.context, scene, 256, 144, field, 1));
            CHECK(differing(field, table) == 0);
        }
        // (Something happened in that time: the test is not of two tables at rest from the start.)
        CHECK(table != startOf(setup));
    }
    // Beyond the table's edge the field says so.
    uc::Scene wide = bench.module->defaultScene();
    wide.params["size"] = 0.0;
    wide.params["running"] = 0.0;
    bench.module->tidy(wide);
    wide.view = bench.module->openingView(wide);
    std::vector<float> field;
    REQUIRE(bench.module->renderField(bench.context, wide, 256, 144, field, 1));
    CHECK(field[0] == 0.0f);
    CHECK(field[static_cast<size_t>(72) * 256 + 128] == 50000.0f);
    wide.view.height *= 2.0;
    REQUIRE(bench.module->renderField(bench.context, wide, 256, 144, field, 1));
    CHECK(field[0] == -1.0f);
    CHECK(field[static_cast<size_t>(143) * 256 + 255] == -1.0f);
    CHECK(field[static_cast<size_t>(72) * 256 + 100] == 0.0f);
}

TEST_CASE("sandpiles: the card pours on a table as the processor does, and the table carries on from it") {
    Bench bench;
    uc::Gpu& gpu = bench.graphics.gpu;
    const int width = 256, height = 144;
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
    scene.params["start"] = 1.0;  // an empty table
    scene.params["running"] = 0.0;
    scene.params["helping"] = 700.0;
    scene.params["hand"] = 2.0;
    bench.module->tidy(scene);
    scene.view = bench.module->openingView(scene);
    CHECK(bench.module->brush(scene) == 1.5);
    Setup setup;
    setup.width = width;
    setup.height = height;
    setup.pile = 0;
    std::vector<uint32_t> expected = startOf(setup);
    draw(scene, 0);
    REQUIRE(differing(fieldOf(scene), expected) == 0);
    CHECK(says(scene, "0 grains on the table. It is at rest."));
    CHECK_FALSE(says(scene, "Poured on by hand"));

    // Strokes, as the shell hands them over. (The picture is in squares from the table's middle,
    // upwards.)
    struct Line {
        double fromX, fromY, toX, toY;
        bool begins, sweeping;
    };
    const auto strokes = [&](std::initializer_list<Line> lines) {
        std::vector<Dab> dabs;
        for (const Line& one : lines) {
            uc::Stroke stroke;
            stroke.fromX = one.fromX;
            stroke.fromY = one.fromY;
            stroke.toX = one.toX;
            stroke.toY = one.toY;
            stroke.rubbing = one.sweeping;
            stroke.begins = one.begins;
            bench.module->stroke(scene, stroke);
            dabsFor(one.fromX + 0.5 * width, 0.5 * height - one.fromY, one.toX + 0.5 * width, 0.5 * height - one.toY, 1,
                    one.sweeping ? -1 : 700, one.begins, dabs);
        }
        for (const Dab& dab : dabs) pour(expected, width, height, dab);
    };
    // A click, a click held still (which pours once), a line, and a line that leaves the table.
    strokes({{-40.5, 10.5, -40.5, 10.5, true, false},
             {-40.5, 10.5, -40.5, 10.5, false, false},
             {20.0, -30.0, 20.0, -30.0, true, false},
             {20.0, -30.0, 45.0, -22.0, false, false},
             {110.0, 50.0, 110.0, 50.0, true, false},
             {110.0, 50.0, 150.0, 90.0, false, false}});
    draw(scene, 0);
    CHECK(differing(fieldOf(scene), expected) == 0);
    CHECK(grainsIn(expected) > 700ULL * 5 * 20);
    CHECK(expected[static_cast<size_t>(61) * width + 87] == 700);
    CHECK(says(scene, "Poured on by hand"));
    CHECK(says(scene, "squares are toppling."));
    // Sweeping some of it away.
    strokes({{30.0, -40.0, 30.0, -40.0, true, true}, {30.0, -40.0, 30.0, -15.0, false, true}});
    draw(scene, 0);
    CHECK(differing(fieldOf(scene), expected) == 0);

    // The table carries on from what was poured, and a picture saved of it shows it too.
    scene.params["generation"] = 150.0;
    const std::vector<uint8_t> window = draw(scene, 0);
    std::vector<uint32_t> next;
    for (int i = 0; i < 150; ++i) {
        step(width, height, expected, next);
        expected.swap(next);
    }
    CHECK(differing(fieldOf(scene), expected) == 0);
    CHECK(draw(scene, uc::Frame::kExportSurface) == window);
    // More poured as it runs.
    strokes({{0.0, 0.0, 0.0, 0.0, true, false}});
    draw(scene, 0);
    scene.params["generation"] = 190.0;
    draw(scene, 0);
    for (int i = 0; i < 40; ++i) {
        step(width, height, expected, next);
        expected.swap(next);
    }
    CHECK(differing(fieldOf(scene), expected) == 0);

    // Start again: the empty table; and again when it is pressed with the table still at its
    // start.
    bench.module->pressed(scene, "again");
    bench.module->tidy(scene);
    CHECK(scene.param("generation", 1.0) == 0.0);
    draw(scene, 0);
    expected = startOf(setup);
    CHECK(differing(fieldOf(scene), expected) == 0);
    CHECK_FALSE(says(scene, "Poured on by hand"));
    strokes({{5.0, 5.0, 5.0, 5.0, true, false}});
    draw(scene, 0);
    CHECK(differing(fieldOf(scene), expected) == 0);
    CHECK(grainsIn(expected) == 700ULL * 9);  // (a hand of 2 is a patch three squares across)
    bench.module->pressed(scene, "again");
    bench.module->tidy(scene);
    draw(scene, 0);
    expected = startOf(setup);
    CHECK(differing(fieldOf(scene), expected) == 0);

    // A picture saved of a table that was poured on, made afresh and poured on again shows the
    // new sand, though both pourings were of as many touches.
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
        // (Another table in the window, and back: the window's is made afresh, the saved one's
        // is not.)
        uc::Scene elsewhere = scene;
        elsewhere.params["start"] = 0.0;
        elsewhere.params["pile"] = 500.0;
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
    // (An empty table: ambient mode is told that nothing happens on it by itself.)
    CHECK_FALSE(bench.module->showsByItself(scene));

    // With the box unticked the mouse pours nothing, and there is no hand.
    scene.params["draw"] = 0.0;
    CHECK(bench.module->brush(scene) == 0.0);
    uc::Stroke idle;
    idle.begins = true;
    bench.module->stroke(scene, idle);
    draw(scene, 0);
    CHECK(differing(fieldOf(scene), expected) == 0);
}

TEST_CASE("sandpiles: whose a poured-on table is, touches off the table, a broad hand, and a table at rest") {
    Bench bench;
    uc::Gpu& gpu = bench.graphics.gpu;
    const int width = 256, height = 144;
    uc::Texture target = gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(target);
    const auto drawWith = [&](uc::Module* module, const uc::Scene& scene, int surface) {
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        frame.surface = surface;
        frame.budgetSeconds = 0.05;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (int calls = 0; calls < 2000 && drawn == uc::Drawn::Unfinished; ++calls) drawn = module->render(bench.context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
    };
    const auto draw = [&](const uc::Scene& scene) { drawWith(bench.module, scene, 0); };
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
    const auto touch = [&](uc::Scene& scene, double x, double y) {
        uc::Stroke s;
        s.fromX = s.toX = x;
        s.fromY = s.toY = y;
        s.begins = true;
        bench.module->stroke(scene, s);
    };
    Setup setup;
    setup.width = width;
    setup.height = height;
    setup.pile = 3000;

    // ---- Whose the table is ----
    uc::Scene scene = bench.module->defaultScene();
    scene.params["size"] = 0.0;
    scene.params["pile"] = 3000.0;
    scene.params["running"] = 0.0;
    scene.params["helping"] = 700.0;
    bench.module->tidy(scene);
    scene.view = bench.module->openingView(scene);
    scene.params["generation"] = 20.0;
    // A place with the same settings at a later round, as it would be opened from the notes.
    uc::Scene place = scene;
    place.params["generation"] = 60.0;
    draw(scene);
    CHECK(differing(fieldOf(scene), tableAt(setup, 20)) == 0);
    CHECK(scene.param("poured", -1.0) == 0.0);
    touch(scene, 30.0, 10.0);
    CHECK(scene.param("poured", 0.0) > 0.0);  // (the scene is marked as the one that was poured in)
    draw(scene);
    CHECK(differing(fieldOf(scene), tableAt(setup, 20)) > 0);
    CHECK(says(scene, "Poured on by hand"));
    // The place is the table as its settings make it, not the window's with the place's clock.
    draw(place);
    CHECK(differing(fieldOf(place), tableAt(setup, 60)) == 0);
    CHECK_FALSE(says(place, "Poured on by hand"));
    // A bookmark made of a poured-on table, opened after more was poured: the table as it was
    // before any pouring. (Opened with nothing poured since, it is the table on the screen.)
    scene.params["generation"] = 80.0;
    draw(scene);
    touch(scene, -30.0, 10.0);
    draw(scene);
    const uc::Scene bookmark = scene;
    const std::vector<float> marked = fieldOf(scene);
    CHECK(differing(marked, tableAt(setup, 80)) > 0);
    draw(bookmark);
    CHECK(fieldOf(bookmark) == marked);
    touch(scene, -30.0, -10.0);
    touch(scene, -31.0, -10.0);  // (two strokes before the picture is next drawn)
    draw(scene);
    CHECK(fieldOf(scene) != marked);
    CHECK(says(scene, "Poured on by hand"));
    draw(bookmark);
    CHECK(differing(fieldOf(bookmark), tableAt(setup, 80)) == 0);
    CHECK_FALSE(says(bookmark, "Poured on by hand"));
    // Pouring carries on from what was poured before, stroke after stroke.
    {
        uc::Scene empty = scene;
        empty.params["start"] = 1.0;
        bench.module->tidy(empty);
        draw(empty);
        std::vector<uint32_t> expected(static_cast<size_t>(width) * height, 0);
        for (int n = 0; n < 5; ++n) {
            touch(empty, -50.0 + 20.0 * n, 0.0);
            pour(expected, width, height, Dab{static_cast<int>(std::floor(-50.0 + 20.0 * n + 128.0)), 72, 0, 700});
            if (n != 2) draw(empty);  // (and once two strokes wait together)
        }
        CHECK(differing(fieldOf(empty), expected) == 0);
        // Start again clears the mark with the sand.
        bench.module->pressed(empty, "again");
        bench.module->tidy(empty);
        CHECK(empty.param("poured", -1.0) == 0.0);
    }

    // ---- Touches off the table ----
    uc::Scene empty = bench.module->defaultScene();
    empty.params["size"] = 0.0;
    empty.params["start"] = 1.0;
    empty.params["running"] = 0.0;
    empty.params["helping"] = 700.0;
    empty.params["hand"] = 2.0;
    bench.module->tidy(empty);
    empty.view = bench.module->openingView(empty);
    draw(empty);
    std::vector<uint32_t> expected(static_cast<size_t>(width) * height, 0);
    // Beside the table, and very far from it (where the card's whole numbers would wrap round):
    // nothing is poured, the scene is as it was, and the panel does not say it was poured on.
    const uc::Scene untouched = empty;
    touch(empty, 130.5, 0.0);
    touch(empty, 0.0, -74.5);
    touch(empty, 50000.0, 0.0);
    touch(empty, -70000.0, 93000.0);
    CHECK(empty.params == untouched.params);
    draw(empty);
    CHECK(differing(fieldOf(empty), expected) == 0);
    CHECK_FALSE(says(empty, "Poured on by hand"));
    // Just over the edge, the part of the hand that is on the table pours.
    touch(empty, 128.5, 0.0);
    pour(expected, width, height, Dab{256, 72, 1, 700});
    CHECK(grainsIn(expected) == 3 * 700ULL);
    draw(empty);
    CHECK(differing(fieldOf(empty), expected) == 0);
    CHECK(says(empty, "Poured on by hand"));
    // A stroke that comes in from far away pours where it is on the table, and nowhere else.
    {
        uc::Stroke s;
        s.fromX = 50000.0;
        s.fromY = 10.0;
        s.toX = 0.0;
        s.toY = 10.0;
        bench.module->stroke(empty, s);
        std::vector<Dab> dabs;
        dabsFor(50000.0 + 128.0, 72.0 - 10.0, 128.0, 72.0 - 10.0, 1, 700, false, dabs);
        const unsigned long long before = grainsIn(expected);
        for (const Dab& dab : dabs) pour(expected, width, height, dab);
        CHECK(grainsIn(expected) > before);
        draw(empty);
        CHECK(differing(fieldOf(empty), expected) == 0);
    }

    // ---- A broad hand, dragged ----
    bench.module->pressed(empty, "again");
    empty.params["hand"] = 9.0;
    bench.module->tidy(empty);
    draw(empty);
    expected.assign(expected.size(), 0);
    {
        // In three strokes, straight across: every square under the hand has its helping once.
        const double stops[] = {-60.0, -31.5, 2.25, 40.0};
        std::vector<Dab> dabs;
        for (int n = 0; n < 3; ++n) {
            uc::Stroke s;
            s.fromX = stops[n];
            s.toX = stops[n + 1];
            s.fromY = s.toY = -20.0;
            s.begins = n == 0;
            bench.module->stroke(empty, s);
            dabsFor(stops[n] + 128.0, 92.0, stops[n + 1] + 128.0, 92.0, 8, 700, n == 0, dabs);
            if (n == 1) draw(empty);
        }
        for (const Dab& dab : dabs) pour(expected, width, height, dab);
        draw(empty);
        const std::vector<float> field = fieldOf(empty);
        CHECK(differing(field, expected) == 0);
        CHECK(*std::max_element(field.begin(), field.end()) == 700.0f);
        CHECK(field[static_cast<size_t>(92) * width + 128] == 700.0f);
        CHECK(field[static_cast<size_t>(84) * width + 100] == 700.0f);  // (at the hand's rim)
        CHECK(field[static_cast<size_t>(83) * width + 100] == 0.0f);
    }

    // ---- A table at rest ----
    uc::Scene heap = bench.module->defaultScene();
    heap.params["size"] = 0.0;
    heap.params["pile"] = 3000.0;
    heap.params["speed"] = 10000.0;
    heap.params["helping"] = 700.0;
    bench.module->tidy(heap);
    heap.view = bench.module->openingView(heap);
    std::vector<uint32_t> rested = startOf(setup);
    const int restsAt = settle(width, height, rested);
    REQUIRE(restsAt < 3000);
    // While it topples the clock runs.
    heap.params["generation"] = 10.0;
    draw(heap);
    CHECK(bench.module->animate(heap, 0.01));
    CHECK(heap.param("generation", 0.0) == doctest::Approx(110.0));
    // Once it is at rest (and has been seen to be) the clock stops, and the panel's round with it.
    heap.params["generation"] = 5000.0;
    draw(heap);
    CHECK(differing(fieldOf(heap), rested) == 0);
    CHECK_FALSE(bench.module->animate(heap, 0.05));
    CHECK(heap.param("generation", 0.0) == 5000.0);
    CHECK(says(heap, "Round 5,000."));
    CHECK(says(heap, "It is at rest."));
    // A round far later costs nothing: the table is the same at every one of them. So does an
    // earlier one that is still after it came to rest.
    heap.params["generation"] = 900000000.0;
    draw(heap);
    CHECK(differing(fieldOf(heap), rested) == 0);
    drawWith(bench.module, heap, uc::Frame::kExportSurface);
    heap.params["generation"] = 4000.0;
    draw(heap);
    CHECK(differing(fieldOf(heap), rested) == 0);
    CHECK(says(heap, "Round 4,000."));
    // Before it came to rest is another matter: the table is made again and run to there.
    heap.params["generation"] = 30.0;
    draw(heap);
    CHECK(differing(fieldOf(heap), tableAt(setup, 30)) == 0);
    CHECK(bench.module->animate(heap, 0.01));
    // Sand poured on a table at rest sets it going again, and the clock with it.
    heap.params["generation"] = 5000.0;
    heap.params["running"] = 0.0;
    draw(heap);
    touch(heap, 0.0, 0.0);
    draw(heap);
    CHECK(says(heap, "toppling."));
    heap.params["running"] = 1.0;
    CHECK(bench.module->animate(heap, 0.01));
    CHECK(heap.param("generation", 0.0) > 5000.0);
    // A bookmark of a table long at rest, opened by a program that has only just started, is
    // not toppled round by round to its round.
    {
        uc::ModuleRegistry fresh;
        uc::registerAllModules(fresh);
        uc::Module* another = fresh.find("sandpiles");
        REQUIRE(another != nullptr);
        uc::Scene old = another->defaultScene();
        old.params["size"] = 0.0;
        old.params["pile"] = 3000.0;
        another->tidy(old);
        old.view = another->openingView(old);
        old.params["generation"] = 900000000.0;
        drawWith(another, old, 0);
        std::vector<float> field;
        REQUIRE(another->renderField(bench.context, old, width, height, field, 1));
        CHECK(differing(field, rested) == 0);
        CHECK_FALSE(another->animate(old, 0.05));
        bool atRest = false;
        for (const std::string& line : another->readout(old).lines) atRest = atRest || line.find("It is at rest.") != std::string::npos;
        CHECK(atRest);
    }
}

TEST_CASE("sandpiles: the clock, the buttons and the settings") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("sandpiles");
    REQUIRE(module != nullptr);
    uc::Scene scene = module->defaultScene();
    module->tidy(scene);
    CHECK(module->note(scene) == "sandpiles");
    CHECK(module->openingView(scene).height == 288.0);
    CHECK(module->brush(scene) == 0.5);

    // The clock runs at the speed set, stops when it is told to, and a video's frames are later.
    scene.params["speed"] = 100.0;
    CHECK(module->animate(scene, 0.05));
    CHECK(scene.param("generation", 0.0) == doctest::Approx(5.0));
    uc::Scene film = scene;
    module->later(film, 2.0);
    CHECK(film.param("generation", 0.0) == doctest::Approx(205.0));
    scene.params["running"] = 0.0;
    CHECK_FALSE(module->animate(scene, 0.05));
    // One round stops the clock and moves it on by one.
    scene.params["running"] = 1.0;
    module->pressed(scene, "step");
    module->tidy(scene);
    CHECK(scene.param("running", 1.0) == 0.0);
    CHECK(scene.param("generation", 0.0) == 6.0);

    // Another heap, another level or another size is another table, from round 0; and so is
    // Start again.
    for (const char* id : {"pile", "level", "size", "start"}) {
        CAPTURE(std::string(id));
        scene.params["generation"] = 40.0;
        scene.params[id] = scene.param(id, 0.0) + 1.0;
        module->tidy(scene);
        CHECK(scene.param("generation", 1.0) == 0.0);
    }
    scene.params["generation"] = 40.0;
    module->pressed(scene, "again");
    module->tidy(scene);
    CHECK(scene.param("generation", 1.0) == 0.0);
    // The speed and the hand are not: the clock carries on.
    scene.params["generation"] = 40.0;
    scene.params["speed"] = 50.0;
    scene.params["hand"] = 3.0;
    scene.params["helping"] = 5.0;
    module->tidy(scene);
    CHECK(scene.param("generation", 0.0) == 40.0);
    // The same size is the same picture as far as the view goes; another size is not.
    uc::Scene other = scene;
    other.params["pile"] = 77.0;
    CHECK(module->samePicture(scene, other));
    other.params["size"] = 0.0;
    CHECK_FALSE(module->samePicture(scene, other));

    // Nonsense does no harm.
    uc::Scene nonsense = module->defaultScene();
    for (auto& entry : nonsense.params) entry.second = std::nan("");
    module->tidy(nonsense);
    CHECK(module->readout(nonsense).lines.size() >= 1);
    nonsense.params["pile"] = 1e300;
    nonsense.params["helping"] = -1e300;
    nonsense.params["hand"] = 1e300;
    nonsense.params["generation"] = -5.0;
    module->tidy(nonsense);
    CHECK(module->brush(nonsense) >= 0.0);
    module->animate(nonsense, 0.016);
    CHECK(nonsense.param("generation", -1.0) >= 0.0);
}
