// Frost: the rule on the processor (a step worked out by hand, a wander that is fair, frost
// that grows from its seed and uses the mist up), planting, the panes the graphics card steps
// and plants on against the same on the processor, square for square, and the module's clock,
// buttons and settings.
#include "FieldCheck.h"
#include "frost/Frost.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace uc::modules::frost;

namespace {

struct Bench {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    Bench() {
        uc::registerAllModules(registry);
        module = registry.find("frost");
        REQUIRE(module != nullptr);
    }
};

// How many squares of a field the card gave differ from a pane.
int differing(const std::vector<float>& field, const std::vector<uint32_t>& cells) {
    int differ = field.size() == cells.size() ? 0 : 1000000;
    for (size_t i = 0; i < field.size() && i < cells.size(); ++i) differ += field[i] != static_cast<float>(cells[i]) ? 1 : 0;
    return differ;
}

// Where the rule takes whatever is on a square at a step, on a pane with no ice: worked out
// the other way round from Frost.h's `step` (which asks what comes to a square).
void carried(int width, int height, uint32_t round, const Rule& rule, int& x, int& y) {
    const int shift = static_cast<int>(round & 1U);
    const int ix = (x + shift) & 1, iy = (y + shift) & 1;
    const int left = x - ix, top = y - iy;
    if (left < 0 || top < 0 || left + 1 >= width || top + 1 >= height) return;
    const bool clockwise = ((thrown(rule.seed, kTurnSalt, round, left, top) >> 16) & 1U) != 0;
    // Clockwise, as the pane is seen: top left to top right to bottom right to bottom left.
    const int toX = clockwise ? 1 - iy : iy, toY = clockwise ? ix : 1 - ix;
    x = left + toX;
    y = top + toY;
}

std::vector<uint32_t> stepped(int width, int height, uint32_t from, int rounds, const Rule& rule, std::vector<uint32_t> cells) {
    std::vector<uint32_t> next;
    for (int i = 0; i < rounds; ++i) {
        step(width, height, from + static_cast<uint32_t>(i), rule, cells, next);
        cells.swap(next);
    }
    return cells;
}

}  // namespace

TEST_CASE("frost: a step, worked out by hand") {
    Rule rule;
    // A block of four is turned a quarter turn: a speck in its top left corner goes to the top
    // right or the bottom left, and over many throws of the dice about as often to each.
    int right = 0, down = 0;
    for (uint32_t seed = 1; seed <= 400; ++seed) {
        rule.seed = seed;
        std::vector<uint32_t> next;
        step(2, 2, 0, rule, {kLoose, kEmpty, kEmpty, kEmpty}, next);
        REQUIRE(looseIn(next) == 1);
        REQUIRE(next[0] == kEmpty);
        REQUIRE(next[3] == kEmpty);
        right += next[1] == kLoose ? 1 : 0;
        down += next[2] == kLoose ? 1 : 0;
        // The whole block turns together: three specks and a gap.
        step(2, 2, 0, rule, {kLoose, kLoose, kEmpty, kLoose}, next);
        // (Clockwise the gap comes to the top left; the other way, to the bottom right.)
        CHECK(next == (next[0] == kEmpty ? std::vector<uint32_t>{kEmpty, kLoose, kLoose, kLoose}
                                         : std::vector<uint32_t>{kLoose, kLoose, kLoose, kEmpty}));
        // On the odd steps the blocks are cut one square over and one down: a pane of two by two
        // is all half blocks then, and nothing in it moves.
        step(2, 2, 1, rule, {kLoose, kEmpty, kEmpty, kLoose}, next);
        CHECK(next == std::vector<uint32_t>{kLoose, kEmpty, kEmpty, kLoose});
    }
    CHECK(right + down == 400);
    CHECK(right > 160);
    CHECK(down > 160);

    // A lone speck goes where `carried` says, one square at a time, and stays on the pane.
    for (uint32_t seed : {3U, 77U, 4001U}) {
        rule.seed = seed;
        const int width = 12, height = 8;
        std::vector<uint32_t> cells(static_cast<size_t>(width) * height, kEmpty), next;
        int x = 5, y = 3;
        cells[static_cast<size_t>(y) * width + x] = kLoose;
        int moves = 0;
        for (uint32_t round = 0; round < 400; ++round) {
            const int wasX = x, wasY = y;
            carried(width, height, round, rule, x, y);
            REQUIRE(std::abs(x - wasX) + std::abs(y - wasY) <= 1);
            moves += std::abs(x - wasX) + std::abs(y - wasY);
            step(width, height, round, rule, cells, next);
            cells.swap(next);
            REQUIRE(looseIn(cells) == 1);
            REQUIRE(cells[static_cast<size_t>(y) * width + x] == kLoose);
        }
        CHECK(moves > 300);  // (it stays only in the half blocks at the edges)
    }

    // Ice does not move, a block with ice in it is not turned, and a speck touching ice freezes
    // (corners count), telling of the round after the step. One too far off to come to touch
    // it in the step does not, whichever way its block turns.
    rule.seed = 9;
    {
        const int width = 6, height = 4;
        std::vector<uint32_t> cells(static_cast<size_t>(width) * height, kEmpty), next;
        cells[1 * 6 + 2] = kIce + 5;  // ice at (2, 1)
        cells[0 * 6 + 3] = kLoose;    // touching it at a corner, in its block at an even step
        cells[3 * 6 + 5] = kLoose;    // in the far corner
        for (uint32_t seed = 1; seed <= 50; ++seed) {
            Rule thrown = rule;
            thrown.seed = seed;
            step(width, height, 40, thrown, cells, next);
            REQUIRE(next[1 * 6 + 2] == kIce + 5);
            REQUIRE(next[0 * 6 + 3] == kIce + 41);
            REQUIRE(iceIn(next) == 2);
            REQUIRE(looseIn(next) == 1);
        }
        // A speck that comes to touch the ice by the step's move freezes in the same step.
        int frozen = 0, wentUp = 0;
        for (uint32_t seed = 1; seed <= 200; ++seed) {
            rule.seed = seed;
            std::vector<uint32_t> one(static_cast<size_t>(width) * height, kEmpty);
            one[2 * 6 + 4] = kIce;    // ice at (4, 2)
            one[1 * 6 + 2] = kLoose;  // a speck at (2, 1): not touching it, and in another block
            step(width, height, 0, rule, one, next);
            REQUIRE(iceIn(next) + looseIn(next) == 2);
            if (next[1 * 6 + 3] == kIce + 1) {
                ++frozen;  // (it went across to (3, 1), which touches the ice at a corner)
            } else {
                REQUIRE(next[0 * 6 + 2] == kLoose);  // (or up to (2, 0), which does not)
                ++wentUp;
            }
        }
        CHECK(frozen > 60);
        CHECK(wentUp > 60);
    }

    // Never sticky, and nothing freezes; a late round's ice tells of no later than kLatest.
    {
        Rule never;
        never.sticks = 0;
        std::vector<uint32_t> cells(36, kLoose), next;
        cells[14] = kIce;
        for (uint32_t round = 0; round < 50; ++round) {
            step(6, 6, round, never, cells, next);
            cells.swap(next);
        }
        CHECK(iceIn(cells) == 1);
        CHECK(looseIn(cells) == 35);
        Rule always;
        step(6, 6, 4000000000U, always, cells, next);
        CHECK(iceIn(next) > 1);
        for (const uint32_t cell : next) CHECK(cell <= kIce + kLatest);
    }
}

TEST_CASE("frost: with no ice the specks are all kept, and each wanders fairly") {
    // Kept: a pane of mist, stepped a long way.
    Setup setup;
    setup.width = 64;
    setup.height = 40;
    setup.start = Start::Nothing;
    setup.mist = 0.2;
    const std::vector<uint32_t> start = startOf(setup);
    const int specks = looseIn(start);
    CHECK(specks > 64 * 40 * 0.15);
    CHECK(specks < 64 * 40 * 0.25);
    const std::vector<uint32_t> after = stepped(64, 40, 0, 500, setup.rule, start);
    CHECK(looseIn(after) == specks);
    CHECK(iceIn(after) == 0);
    CHECK(after != start);

    // Fairly: many specks let go from the middle of a big pane drift nowhere on the whole,
    // spread as far across as down, and spread as the square root of the time (twice as far
    // in four times as long).
    const int width = 4000, height = 4000, walkers = 4000;
    double sumX = 0.0, sumY = 0.0, squareX = 0.0, squareY = 0.0, early = 0.0;
    for (int n = 0; n < walkers; ++n) {
        Rule rule;
        rule.seed = static_cast<uint32_t>(n + 1);
        int x = 2000 + (n & 1), y = 2000 + ((n >> 1) & 1);
        const int fromX = x, fromY = y;
        for (uint32_t round = 0; round < 400; ++round) {
            carried(width, height, round, rule, x, y);
            if (round == 99) early += static_cast<double>(x - fromX) * (x - fromX) + static_cast<double>(y - fromY) * (y - fromY);
        }
        sumX += x - fromX;
        sumY += y - fromY;
        squareX += static_cast<double>(x - fromX) * (x - fromX);
        squareY += static_cast<double>(y - fromY) * (y - fromY);
    }
    const double spread = (squareX + squareY) / walkers;
    MESSAGE("after 400 steps: mean square distance " << spread << " (across " << squareX / walkers << ", down " << squareY / walkers
                                                     << "), drift " << sumX / walkers << ", " << sumY / walkers << "; after 100 steps "
                                                     << early / walkers);
    CHECK(std::fabs(sumX / walkers) < 1.5);
    CHECK(std::fabs(sumY / walkers) < 1.5);
    CHECK(squareX / squareY > 0.85);
    CHECK(squareX / squareY < 1.18);
    CHECK(spread / (early / walkers) > 3.4);
    CHECK(spread / (early / walkers) < 4.6);
    CHECK(spread > 400.0 * 0.8);  // (no slower than a plain random walk)
}

TEST_CASE("frost: frost grows from its seed, in one piece, and uses the mist up") {
    Setup setup;
    setup.width = 96;
    setup.height = 64;
    setup.mist = 0.15;
    std::vector<uint32_t> cells = startOf(setup), next;
    const int width = setup.width, height = setup.height;
    CHECK(cells[static_cast<size_t>(32) * width + 48] == kIce);
    CHECK(iceIn(cells) == 1);
    const int all = looseIn(cells) + iceIn(cells);
    int ice = 1;
    long long rounds = 0;
    for (; rounds < 150000 && looseIn(cells) > 0; ++rounds) {
        step(width, height, static_cast<uint32_t>(rounds), setup.rule, cells, next);
        cells.swap(next);
        if (rounds % 500 == 0) {
            // Nothing is made and nothing lost, and ice only grows.
            REQUIRE(looseIn(cells) + iceIn(cells) == all);
            REQUIRE(iceIn(cells) >= ice);
            ice = iceIn(cells);
        }
    }
    MESSAGE("every speck frozen after " << rounds << " steps: " << iceIn(cells) << " squares of ice");
    CHECK(looseIn(cells) == 0);
    CHECK(iceIn(cells) == all);
    // A pane with no specks left stays as it is.
    step(width, height, static_cast<uint32_t>(rounds), setup.rule, cells, next);
    CHECK(next == cells);

    // Every square of ice but the seed froze touching ice that was there before it.
    int orphans = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const uint32_t here = cells[static_cast<size_t>(y) * width + x];
            if (!isIce(here) || here == kIce) continue;
            bool older = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
                    const uint32_t there = cells[static_cast<size_t>(ny) * width + nx];
                    if (isIce(there) && there < here) older = true;
                }
            orphans += older ? 0 : 1;
        }
    CHECK(orphans == 0);
    // It is a branching thing, mostly gaps: of the squares the ice reaches across (the box
    // that holds it), it fills well under half.
    int left = width, right = -1, top = height, bottom = -1;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (isIce(cells[static_cast<size_t>(y) * width + x])) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
    const int box = (right - left + 1) * (bottom - top + 1);
    CHECK(box > width * height / 2);
    CHECK(iceIn(cells) < box / 4);
}

TEST_CASE("frost: less sticky frost is thicker") {
    // The ice's squares, and how many of the eight round each are ice too, on the whole.
    const auto thickness = [](uint32_t sticks) {
        Setup setup;
        setup.width = 128;
        setup.height = 96;
        setup.mist = 0.1;
        setup.rule.sticks = sticks;
        std::vector<uint32_t> cells = startOf(setup), next;
        for (uint32_t round = 0; round < 200000 && iceIn(cells) < 700; ++round) {
            step(setup.width, setup.height, round, setup.rule, cells, next);
            cells.swap(next);
        }
        REQUIRE(iceIn(cells) >= 700);
        long long beside = 0;
        for (int y = 1; y < setup.height - 1; ++y)
            for (int x = 1; x < setup.width - 1; ++x) {
                if (!isIce(cells[static_cast<size_t>(y) * setup.width + x])) continue;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if ((dx != 0 || dy != 0) && isIce(cells[static_cast<size_t>(y + dy) * setup.width + x + dx])) ++beside;
            }
        return static_cast<double>(beside) / iceIn(cells);
    };
    const double sticky = thickness(kAlways), slippery = thickness(kAlways / 33);
    MESSAGE("ice squares round a square of ice: " << sticky << " when it always sticks, " << slippery << " at 3 in 100");
    CHECK(slippery > sticky + 0.5);
}

TEST_CASE("frost: how a pane starts, and planting and melting") {
    Setup setup;
    setup.width = 256;
    setup.height = 144;
    for (int kind = 0; kind < kStarts; ++kind) {
        CAPTURE(kind);
        setup.start = static_cast<Start>(kind);
        const std::vector<uint32_t> cells = startOf(setup);
        const int expected[] = {1, 256, 2 * 256 + 2 * 142, kScattered, 0};
        CHECK(iceIn(cells) == expected[kind]);
        CHECK(looseIn(cells) > 256 * 144 * 0.08);
        CHECK(looseIn(cells) < 256 * 144 * 0.12);
        for (const uint32_t cell : cells) REQUIRE((cell == kEmpty || cell == kLoose || cell == kIce));
    }
    // Another start number, other specks; more mist, more of them.
    setup.start = Start::Nothing;
    Setup other = setup;
    other.rule.seed = 2;
    CHECK(startOf(other) != startOf(setup));
    other = setup;
    other.mist = 0.3;
    CHECK(looseIn(startOf(other)) > 2 * looseIn(startOf(setup)));

    // A touch makes ice of every square under the hand, at the round it is made; ice already
    // there keeps its own number; melting takes ice away and leaves specks.
    const int width = 40, height = 30;
    std::vector<uint32_t> cells(static_cast<size_t>(width) * height, kEmpty);
    cells[static_cast<size_t>(10) * width + 10] = kLoose;
    cells[static_cast<size_t>(10) * width + 11] = kIce + 3;
    plant(cells, width, height, Dab{10, 10, 2, false}, 500);
    CHECK(cells[static_cast<size_t>(10) * width + 10] == kIce + 500);
    CHECK(cells[static_cast<size_t>(10) * width + 11] == kIce + 3);
    CHECK(cells[static_cast<size_t>(8) * width + 10] == kIce + 500);
    CHECK(cells[static_cast<size_t>(8) * width + 8] == kEmpty);  // (the patch is round)
    CHECK(iceIn(cells) == 21);
    cells[static_cast<size_t>(12) * width + 12] = kLoose;
    plant(cells, width, height, Dab{12, 12, 1, true}, 600);
    CHECK(cells[static_cast<size_t>(11) * width + 11] == kEmpty);
    CHECK(cells[static_cast<size_t>(12) * width + 12] == kLoose);
    CHECK(cells[static_cast<size_t>(10) * width + 10] == kIce + 500);
    CHECK(iceIn(cells) == 18);  // (the hand's nine squares held three of ice)
    // A hand of one square, a touch off the pane, a touch at its corner.
    std::vector<uint32_t> empty(static_cast<size_t>(width) * height, kEmpty);
    plant(empty, width, height, Dab{-5, 3, 2, false}, 0);
    CHECK(iceIn(empty) == 0);
    CHECK_FALSE(reaches(Dab{-5, 3, 2, false}, width, height));
    plant(empty, width, height, Dab{0, 0, 1, false}, 0);
    CHECK(iceIn(empty) == 4);
    CHECK(empty[0] == kIce);
    plant(empty, width, height, Dab{39, 29, 0, false}, kLatest + 50);
    CHECK(empty[static_cast<size_t>(29) * width + 39] == kIce + kLatest);

    // A stroke is a touch on every square it passes over: none for a hand that has not moved,
    // unless the stroke begins there.
    std::vector<Dab> dabs;
    dabsFor(3.2, 4.9, 3.8, 4.1, 1, false, false, dabs);
    CHECK(dabs.empty());
    dabsFor(3.2, 4.9, 3.8, 4.1, 1, false, true, dabs);
    REQUIRE(dabs.size() == 1);
    CHECK(dabs[0].x == 3);
    CHECK(dabs[0].y == 4);
    CHECK(dabs[0].radius == 1);
    dabs.clear();
    dabsFor(3.5, 4.5, 13.5, 9.5, 0, true, false, dabs);
    REQUIRE(dabs.size() == 10);
    CHECK(dabs.back().x == 13);
    CHECK(dabs.back().y == 9);
    CHECK(dabs.back().melts);
    // The melting hand may be two squares broader than the broadest planting hand, and neither
    // is ever broader than that.
    std::vector<Dab> broad;
    dabsFor(5.5, 5.5, 5.5, 5.5, kBroadestHand + kMeltsBroader, true, true, broad);
    dabsFor(5.5, 5.5, 5.5, 5.5, 99, true, true, broad);
    dabsFor(5.5, 5.5, 5.5, 5.5, 99, false, true, broad);
    REQUIRE(broad.size() == 3);
    CHECK(broad[0].radius == 14);
    CHECK(broad[1].radius == 14);
    CHECK(broad[2].radius == 12);
    for (size_t i = 1; i < dabs.size(); ++i) CHECK(std::max(std::abs(dabs[i].x - dabs[i - 1].x), std::abs(dabs[i].y - dabs[i - 1].y)) == 1);
    dabs.clear();
    dabsFor(std::nan(""), 0.0, 1.0, 1.0, 0, false, true, dabs);
    dabsFor(0.0, 0.0, 1e30, 1.0, 0, false, true, dabs);
    CHECK(dabs.empty());
}

TEST_CASE("frost: the card steps a pane as the processor does, square for square") {
    Bench bench;
    struct Kind {
        const char* name;
        int start;
        double mist, stick;
        int seed;
    };
    for (const Kind& kind : {Kind{"a seed", 0, 10.0, 100.0, 1}, Kind{"a line, thick mist", 1, 35.0, 100.0, 7},
                             Kind{"a frame, not very sticky", 2, 20.0, 5.0, 3}, Kind{"a dozen seeds", 3, 12.5, 40.0, 9999},
                             Kind{"no ice", 4, 10.0, 100.0, 42}}) {
        CAPTURE(std::string(kind.name));
        uc::Scene scene = bench.module->defaultScene();
        scene.params["size"] = 0.0;
        scene.params["start"] = kind.start;
        scene.params["mist"] = kind.mist;
        scene.params["stick"] = kind.stick;
        scene.params["seed"] = kind.seed;
        scene.params["running"] = 0.0;
        bench.module->tidy(scene);
        scene.view = bench.module->openingView(scene);
        Setup setup;
        setup.width = 256;
        setup.height = 144;
        setup.start = static_cast<Start>(kind.start);
        setup.mist = kind.mist / 100.0;
        setup.rule.seed = static_cast<uint32_t>(kind.seed);
        setup.rule.sticks = static_cast<uint32_t>(std::lround(kind.stick / 100.0 * kAlways));
        std::vector<uint32_t> pane = startOf(setup), next;
        int done = 0;
        for (const int rounds : {0, 1, 2, 3, 10, 101, 700}) {
            CAPTURE(rounds);
            for (; done < rounds; ++done) {
                step(256, 144, static_cast<uint32_t>(done), setup.rule, pane, next);
                pane.swap(next);
            }
            scene.params["generation"] = rounds;
            std::vector<float> field;
            REQUIRE(bench.module->renderField(bench.context, scene, 256, 144, field, 1));
            CHECK(differing(field, pane) == 0);
        }
        // (Something happened in that time, and where there was ice some froze.)
        CHECK(pane != startOf(setup));
        if (kind.start != 4) CHECK(iceIn(pane) > iceIn(startOf(setup)) + 50);
    }
    // Beyond the pane's edge the field says so.
    uc::Scene wide = bench.module->defaultScene();
    wide.params["size"] = 0.0;
    wide.params["running"] = 0.0;
    bench.module->tidy(wide);
    wide.view = bench.module->openingView(wide);
    std::vector<float> field;
    REQUIRE(bench.module->renderField(bench.context, wide, 256, 144, field, 1));
    CHECK(field[static_cast<size_t>(72) * 256 + 128] == 2.0f);
    wide.view.height *= 2.0;
    REQUIRE(bench.module->renderField(bench.context, wide, 256, 144, field, 1));
    CHECK(field[0] == -1.0f);
    CHECK(field[static_cast<size_t>(143) * 256 + 255] == -1.0f);
    CHECK(field[static_cast<size_t>(72) * 256 + 100] >= 0.0f);
}

TEST_CASE("frost: the card plants on a pane as the processor does, the pane carries on, and whose it is") {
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
    scene.params["start"] = 4.0;  // no ice
    scene.params["running"] = 0.0;
    scene.params["hand"] = 2.0;
    bench.module->tidy(scene);
    scene.params["generation"] = 30.0;
    scene.view = bench.module->openingView(scene);
    CHECK(bench.module->brush(scene) == 1.5);
    CHECK_FALSE(bench.module->showsByItself(scene));
    Setup setup;
    setup.width = width;
    setup.height = height;
    setup.start = Start::Nothing;
    std::vector<uint32_t> expected = stepped(width, height, 0, 30, setup.rule, startOf(setup));
    draw(scene, 0);
    REQUIRE(differing(fieldOf(scene), expected) == 0);
    CHECK(says(scene, "Step 30."));
    CHECK(says(scene, "wandering, and no ice for them to freeze on."));
    CHECK_FALSE(says(scene, "Planted on by hand"));
    const uc::Scene unplanted = scene;

    // Strokes, as the shell hands them over. (The picture is in squares from the pane's middle,
    // upwards.)
    struct Line {
        double fromX, fromY, toX, toY;
        bool begins, melting;
    };
    const auto strokes = [&](uint32_t round, std::initializer_list<Line> lines) {
        std::vector<Dab> dabs;
        for (const Line& one : lines) {
            uc::Stroke stroke;
            stroke.fromX = one.fromX;
            stroke.fromY = one.fromY;
            stroke.toX = one.toX;
            stroke.toY = one.toY;
            stroke.rubbing = one.melting;
            stroke.begins = one.begins;
            bench.module->stroke(scene, stroke);
            dabsFor(one.fromX + 0.5 * width, 0.5 * height - one.fromY, one.toX + 0.5 * width, 0.5 * height - one.toY, one.melting ? 3 : 1,
                    one.melting, one.begins, dabs);
        }
        for (const Dab& dab : dabs) plant(expected, width, height, dab, round);
    };
    // A click, a line, a line that leaves the pane, and a little of the first line melted.
    strokes(30, {{-40.5, 10.5, -40.5, 10.5, true, false},
                 {20.0, -30.0, 20.0, -30.0, true, false},
                 {20.0, -30.0, 45.0, -22.0, false, false},
                 {110.0, 50.0, 110.0, 50.0, true, false},
                 {110.0, 50.0, 150.0, 90.0, false, false},
                 {30.0, -27.0, 30.0, -27.0, true, true},
                 {30.0, -27.0, 34.0, -26.0, false, true}});
    CHECK(scene.param("planted", 0.0) > 0.0);
    const std::vector<uint8_t> picture = draw(scene, 0);
    CHECK(differing(fieldOf(scene), expected) == 0);
    CHECK(iceIn(expected) > 100);
    CHECK(says(scene, "Planted on by hand"));
    CHECK(says(scene, "squares of ice, and "));

    // The pane carries on from what was planted, and the frost grows on it.
    scene.params["generation"] = 400.0;
    const int planted = iceIn(expected);
    expected = stepped(width, height, 30, 370, setup.rule, expected);
    draw(scene, 0);
    CHECK(differing(fieldOf(scene), expected) == 0);
    CHECK(iceIn(expected) > planted + 100);
    // A picture saved of it is of the pane as planted on.
    CHECK(draw(scene, uc::Frame::kExportSurface) == draw(scene, 0));
    // More planting, at the later round.
    strokes(400, {{-100.0, -50.0, -100.0, -50.0, true, false}, {-100.0, -50.0, -60.0, -50.0, false, false}});
    draw(scene, 0);
    CHECK(differing(fieldOf(scene), expected) == 0);

    // The scene as it was before anything was planted (a bookmark made then, or the place
    // opened again) is another scene: it gets the pane its settings make.
    CHECK(differing(fieldOf(unplanted), stepped(width, height, 0, 30, setup.rule, startOf(setup))) == 0);
    draw(unplanted, 0);
    CHECK_FALSE(says(unplanted, "Planted on by hand"));
    CHECK(says(unplanted, "no ice for them to freeze on"));
    // And the planted scene, opened after that, has lost its planting (it lived only on the
    // card): it is made afresh from its settings, as a bookmark of it would be.
    draw(scene, 0);
    CHECK_FALSE(says(scene, "Planted on by hand"));

    // Start again clears the planting; a touch off the pane changes nothing.
    uc::Scene fresh = unplanted;
    fresh.params["generation"] = 0.0;
    bench.module->tidy(fresh);
    uc::Stroke off;
    off.fromX = off.toX = 500.0;
    off.fromY = off.toY = 500.0;
    off.begins = true;
    bench.module->stroke(fresh, off);
    CHECK(fresh.param("planted", 0.0) == 0.0);
    uc::Stroke on;
    on.fromX = on.toX = 0.5;
    on.fromY = on.toY = 0.5;
    on.begins = true;
    bench.module->stroke(fresh, on);
    CHECK(fresh.param("planted", 0.0) > 0.0);
    draw(fresh, 0);
    CHECK(says(fresh, "Planted on by hand"));
    bench.module->pressed(fresh, "again");
    bench.module->tidy(fresh);
    CHECK(fresh.param("planted", 1.0) == 0.0);
    draw(fresh, 0);
    CHECK_FALSE(says(fresh, "Planted on by hand"));
    CHECK(differing(fieldOf(fresh), startOf(setup)) == 0);
    // With planting unticked, dragging is not the module's.
    fresh.params["draw"] = 0.0;
    CHECK(bench.module->brush(fresh) == 0.0);
    bench.module->stroke(fresh, on);
    CHECK(fresh.param("planted", 1.0) == 0.0);
}

TEST_CASE("frost: a pane whose specks have all frozen is at rest, and its clock stops") {
    Bench bench;
    uc::Gpu& gpu = bench.graphics.gpu;
    const int width = 256, height = 144;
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
    };
    const auto says = [&](const uc::Scene& scene, const char* words) {
        for (const std::string& line : bench.module->readout(scene).lines)
            if (line.find(words) != std::string::npos) return true;
        return false;
    };
    // Thick mist inside a frame of ice freezes soon.
    uc::Scene scene = bench.module->defaultScene();
    scene.params["size"] = 0.0;
    scene.params["start"] = 2.0;
    scene.params["mist"] = 40.0;
    bench.module->tidy(scene);
    scene.view = bench.module->openingView(scene);
    scene.params["generation"] = 3.0;
    draw(scene);
    CHECK(says(scene, "still wandering"));
    CHECK(bench.module->animate(scene, 0.01));
    // A round far beyond the last freezing costs no more than getting to it.
    scene.params["generation"] = 9000000.0;
    draw(scene);
    CHECK(says(scene, "Step 9,000,000."));
    CHECK(says(scene, "Every speck has frozen."));
    CHECK(says(scene, "The ice covers 4"));
    CHECK_FALSE(bench.module->animate(scene, 0.01));
    CHECK(scene.param("generation", 0.0) == 9000000.0);
    // Ice melted from a pane at rest and planted on it goes on to the card, the new ice telling
    // of that round exactly (a number past where careless rounding would lose it); and the
    // clock stays stopped while the strokes wait and after them, since nothing is left to move.
    {
        uc::Stroke click;
        click.fromX = click.toX = 0.5;
        click.fromY = click.toY = 0.5;
        click.begins = true;
        uc::Stroke melt = click;
        melt.rubbing = true;
        bench.module->stroke(scene, melt);
        bench.module->stroke(scene, click);
        CHECK_FALSE(bench.module->animate(scene, 0.01));
        draw(scene);
        std::vector<float> field;
        REQUIRE(bench.module->renderField(bench.context, scene, width, height, field, 1));
        CHECK(field[71 * 256 + 128] == 9000002.0f);  // (the square just right of and above the middle)
        CHECK(field[71 * 256 + 126] == 0.0f);
        CHECK(field[73 * 256 + 128] == 0.0f);
        CHECK(says(scene, "Planted on by hand"));
        CHECK(says(scene, "Every speck has frozen."));
        CHECK_FALSE(bench.module->animate(scene, 0.01));
        CHECK(scene.param("generation", 0.0) == 9000000.0);
    }
    // An earlier round after that is made from the start again, and is not at rest.
    scene.params["generation"] = 2.0;
    draw(scene);
    CHECK(says(scene, "still wandering"));
    CHECK(bench.module->animate(scene, 0.01));
}

TEST_CASE("frost: the clock, the buttons and the settings") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("frost");
    REQUIRE(module != nullptr);
    uc::Scene scene = module->defaultScene();
    module->tidy(scene);
    CHECK(module->note(scene) == "frost");
    CHECK(module->openingView(scene).height == 288.0);
    CHECK(module->brush(scene) == 0.5);
    CHECK(module->showsByItself(scene));

    // The clock runs at the speed set, stops when it is told to, and a video's frames are later.
    scene.params["speed"] = 100.0;
    CHECK(module->animate(scene, 0.05));
    CHECK(scene.param("generation", 0.0) == doctest::Approx(5.0));
    uc::Scene film = scene;
    module->later(film, 2.0);
    CHECK(film.param("generation", 0.0) == doctest::Approx(205.0));
    scene.params["running"] = 0.0;
    CHECK_FALSE(module->animate(scene, 0.05));
    // One step stops the clock and moves it on by one.
    scene.params["running"] = 1.0;
    module->pressed(scene, "step");
    module->tidy(scene);
    CHECK(scene.param("running", 1.0) == 0.0);
    CHECK(scene.param("generation", 0.0) == 6.0);
    // The clock stops at the last round ice can tell of.
    scene.params["running"] = 1.0;
    scene.params["generation"] = 9999999.5;
    scene.params["speed"] = 10000.0;
    module->animate(scene, 0.1);
    CHECK(scene.param("generation", 0.0) == 10000000.0);
    // ...and stays there, and the panel says why nothing moves any more.
    CHECK_FALSE(module->animate(scene, 0.1));
    CHECK(scene.param("generation", 0.0) == 10000000.0);
    CHECK(module->readout(scene).lines[0] == "Step 10,000,000. A pane is run no further than this: Start again for more.");

    // Another start, mist, stickiness, start number or size is another pane, from step 0; and
    // so are Start again and Another start (which changes the start number).
    for (const char* id : {"start", "mist", "stick", "seed", "size"}) {
        CAPTURE(std::string(id));
        scene.params["generation"] = 40.0;
        scene.params[id] = scene.param(id, 0.0) + (std::string(id) == "stick" ? -50.0 : 1.0);
        module->tidy(scene);
        CHECK(scene.param("generation", 1.0) == 0.0);
    }
    scene.params["generation"] = 40.0;
    module->pressed(scene, "again");
    module->tidy(scene);
    CHECK(scene.param("generation", 1.0) == 0.0);
    scene.params["generation"] = 40.0;
    const double seed = scene.param("seed", 0.0);
    module->pressed(scene, "another");
    module->tidy(scene);
    CHECK(scene.param("generation", 1.0) == 0.0);
    CHECK(scene.param("seed", 0.0) != seed);
    CHECK(scene.param("seed", 0.0) >= 1.0);
    CHECK(scene.param("seed", 0.0) <= 9999.0);
    // The speed and the hand are not: the clock carries on.
    scene.params["generation"] = 40.0;
    scene.params["speed"] = 50.0;
    scene.params["hand"] = 3.0;
    module->tidy(scene);
    CHECK(scene.param("generation", 0.0) == 40.0);
    // The same size is the same picture as far as the view goes; another size is not.
    uc::Scene other = scene;
    other.params["mist"] = 33.0;
    CHECK(module->samePicture(scene, other));
    other.params["size"] = 0.0;
    CHECK_FALSE(module->samePicture(scene, other));

    // Nonsense does no harm.
    uc::Scene nonsense = module->defaultScene();
    for (auto& entry : nonsense.params) entry.second = std::nan("");
    module->tidy(nonsense);
    CHECK(module->readout(nonsense).lines.size() >= 1);
    nonsense.params["mist"] = 1e300;
    nonsense.params["stick"] = -1e300;
    nonsense.params["hand"] = 1e300;
    nonsense.params["generation"] = -5.0;
    module->tidy(nonsense);
    CHECK(module->brush(nonsense) >= 0.0);
    module->animate(nonsense, 0.016);
    CHECK(nonsense.param("generation", -1.0) >= 0.0);
}
