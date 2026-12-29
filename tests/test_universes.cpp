// Toy universes: the rules on the processor (what is known of Life's patterns, and of the other
// worlds), the worlds the graphics card steps against the same worlds stepped on the processor,
// cell for cell, and the module's clock, buttons and settings.
#include "FieldCheck.h"
#include "Heavy.h"
#include "core/Image.h"
#include "kit/Palette.h"
#include "universes/Rules.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace uc::modules::universes;

namespace {

struct Toy {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    Toy() {
        uc::registerAllModules(registry);
        module = registry.find("universes");
        REQUIRE(module != nullptr);
    }
};

Rule life(const char* text = "B3/S23") {
    Rule rule;
    lifeRule(text, rule.birth, rule.survive);
    return rule;
}

// A world of dead cells with a pattern set down in it.
std::vector<uint8_t> worldWith(int width, int height, int left, int top, const char* pattern) {
    std::vector<uint8_t> cells(static_cast<size_t>(width) * height, 0);
    stamp(cells, width, height, left, top, pattern);
    return cells;
}

std::vector<uint8_t> after(const Rule& rule, int width, int height, std::vector<uint8_t> cells, int generations) {
    std::vector<uint8_t> next;
    for (int i = 0; i < generations; ++i) {
        step(rule, width, height, cells, next);
        cells.swap(next);
    }
    return cells;
}

int count(const std::vector<uint8_t>& cells, int value) {
    return static_cast<int>(std::count(cells.begin(), cells.end(), static_cast<uint8_t>(value)));
}

// The same world with everything moved across and down, round the edges.
std::vector<uint8_t> shifted(const std::vector<uint8_t>& cells, int width, int height, int across, int down) {
    std::vector<uint8_t> out(cells.size());
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            out[static_cast<size_t>((y + down + height) % height) * width + (x + across + width) % width] =
                cells[static_cast<size_t>(y) * width + x];
    return out;
}

}  // namespace

TEST_CASE("universes: a rule's name says which counts of neighbours bring birth and survival") {
    uint32_t birth = 0, survive = 0;
    lifeRule("B3/S23", birth, survive);
    CHECK(birth == (1U << 3));
    CHECK(survive == ((1U << 2) | (1U << 3)));
    lifeRule("B36/S125", birth, survive);
    CHECK(birth == ((1U << 3) | (1U << 6)));
    CHECK(survive == ((1U << 1) | (1U << 2) | (1U << 5)));
    lifeRule("B2/S", birth, survive);
    CHECK(birth == (1U << 2));
    CHECK(survive == 0U);
    lifeRule("B3/S012345678", birth, survive);
    CHECK(survive == 0x1ffU);
    // Every rule in the list reads as something, and only the last is Brian's Brain.
    for (int i = 0; i < kLifeRuleCount; ++i) {
        lifeRule(kLifeRules[i].text, birth, survive);
        CHECK(birth != 0U);
        CHECK(kLifeRules[i].brain == (i == kLifeRuleCount - 1));
    }
}

TEST_CASE("universes: Life's best-known patterns do what they are known to do") {
    const Rule rule = life();
    const int width = 40, height = 30;
    SUBCASE("a block stays as it is") {
        const std::vector<uint8_t> block = worldWith(width, height, 10, 10, "2o$2o!");
        CHECK(after(rule, width, height, block, 1) == block);
    }
    SUBCASE("a blinker comes back every second generation") {
        const std::vector<uint8_t> blinker = worldWith(width, height, 10, 10, "3o!");
        CHECK(after(rule, width, height, blinker, 1) != blinker);
        CHECK(after(rule, width, height, blinker, 1) == worldWith(width, height, 11, 9, "o$o$o!"));
        CHECK(after(rule, width, height, blinker, 2) == blinker);
    }
    SUBCASE("a glider is itself again four generations on, one cell across and one down") {
        const std::vector<uint8_t> glider = worldWith(width, height, 5, 5, "bo$2bo$3o!");
        const std::vector<uint8_t> later = after(rule, width, height, glider, 4);
        CHECK(later == shifted(glider, width, height, 1, 1));
        // And it goes round the world: the edges join up.
        CHECK(after(rule, width, height, glider, 4 * 120) == shifted(glider, width, height, 120 % width, 120 % height));
    }
    SUBCASE("a lone cell dies, and with no glow it leaves nothing") {
        const std::vector<uint8_t> one = worldWith(width, height, 3, 3, "o!");
        CHECK(count(after(rule, width, height, one, 1), 0) == width * height);
    }
}

TEST_CASE("universes: Gosper's gun sends out a glider every thirty generations") {
    Setup setup;
    setup.width = 160;
    setup.height = 120;
    setup.start = Start::Gun;
    const std::vector<uint8_t> start = startOf(setup);
    CHECK(population(setup.rule, start) == 36);
    // Before the first glider has gone round the world and come back to the gun, the count of live
    // cells at the same moment of each thirty goes up by a glider's five.
    std::vector<uint8_t> cells = after(setup.rule, setup.width, setup.height, start, 60);
    int before = population(setup.rule, cells);
    for (int round = 0; round < 6; ++round) {
        cells = after(setup.rule, setup.width, setup.height, cells, 30);
        const int now = population(setup.rule, cells);
        CHECK(now - before == 5);
        before = now;
    }
}

TEST_CASE("universes: the R-pentomino takes 1103 generations to settle, into 116 cells") {
    // (On the world the app opens with. Its edges join, so the six gliders the pattern sends off
    // come round again in the end and hit what was left; but not before it has settled.)
    Setup setup;
    setup.width = 512;
    setup.height = 288;
    setup.start = Start::Pentomino;
    std::vector<uint8_t> cells = startOf(setup);
    CHECK(population(setup.rule, cells) == 5);
    cells = after(setup.rule, setup.width, setup.height, cells, 1103);
    CHECK(population(setup.rule, cells) == 116);
    // Settled: from here on the count keeps to 116 (blinkers blink and gliders glide, no more).
    for (int i = 0; i < 12; ++i) {
        cells = after(setup.rule, setup.width, setup.height, cells, 1);
        CHECK(population(setup.rule, cells) == 116);
    }
    // And it had not settled before.
    const std::vector<uint8_t> earlier = worldAt(setup, 1000);
    CHECK(population(setup.rule, earlier) != 116);
}

TEST_CASE("universes: a dead cell glows for as many generations as the rule says, and the rule does not see it") {
    Rule rule = life();
    rule.glow = 5;
    const int width = 20, height = 20;
    std::vector<uint8_t> cells = worldWith(width, height, 5, 5, "o!");
    // The generation it dies in, its glow is whole; four generations later there is one left,
    // and after five, none.
    cells = after(rule, width, height, cells, 1);
    CHECK(cells[5 * width + 5] == 5);
    CHECK(inkOf(rule, 5) == doctest::Approx(kGlowInk));
    cells = after(rule, width, height, cells, 1);
    CHECK(cells[5 * width + 5] == 4);
    cells = after(rule, width, height, cells, 3);
    CHECK(cells[5 * width + 5] == 1);
    CHECK(inkOf(rule, 1) > 0.0);
    cells = after(rule, width, height, cells, 1);
    CHECK(cells[5 * width + 5] == 0);
    // Every length is its own, up to the longest.
    for (int glow : {1, 2, 73, 101, 120, kGlow}) {
        CAPTURE(glow);
        rule.glow = glow;
        std::vector<uint8_t> one = after(rule, width, height, worldWith(width, height, 5, 5, "o!"), glow);
        CHECK(one[5 * width + 5] == 1);
        CHECK(after(rule, width, height, one, 1)[5 * width + 5] == 0);
    }
    // A mark left by a longer glow than the rule's now is shown whole, not brighter than whole.
    rule.glow = 10;
    CHECK(inkOf(rule, 40) == doctest::Approx(kGlowInk));
    // With and without a glow, the same cells are alive at every generation.
    Setup plain, glowing;
    plain.width = glowing.width = 64;
    plain.height = glowing.height = 48;
    glowing.rule.glow = 36;
    const std::vector<uint8_t> a = worldAt(plain, 60), b = worldAt(glowing, 60);
    int differ = 0, glows = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        differ += (a[i] == kAlive) != (b[i] == kAlive) ? 1 : 0;
        glows += b[i] != kAlive && b[i] != 0 ? 1 : 0;
        CHECK((a[i] == kAlive || a[i] == 0));
    }
    CHECK(differ == 0);
    CHECK(glows > 100);
}

TEST_CASE("universes: Life's kin") {
    const int width = 48, height = 48;
    SUBCASE("Seeds: every live cell dies at once, and two side by side make four more") {
        const Rule rule = life("B2/S");
        const std::vector<uint8_t> pair = worldWith(width, height, 20, 20, "2o!");
        const std::vector<uint8_t> next = after(rule, width, height, pair, 1);
        CHECK(next[20 * width + 20] == 0);
        CHECK(next[20 * width + 21] == 0);
        CHECK(count(next, kAlive) == 4);
    }
    SUBCASE("Replicator: one cell becomes eight copies of itself, then eight further off") {
        const Rule rule = life("B1357/S1357");
        const std::vector<uint8_t> one = worldWith(width, height, 24, 24, "o!");
        CHECK(count(after(rule, width, height, one, 1), kAlive) == 8);
        // After two, four and eight generations the pattern is eight copies of the start, as far
        // off as the generations: for one cell, eight cells.
        for (int generations : {2, 4, 8}) {
            const std::vector<uint8_t> later = after(rule, width, height, one, generations);
            CHECK(count(later, kAlive) == 8);
            CHECK(later[static_cast<size_t>(24 - generations) * width + 24 - generations] == kAlive);
            CHECK(later[static_cast<size_t>(24) * width + 24 + generations] == kAlive);
        }
    }
    SUBCASE("Life without Death: no live cell ever dies") {
        Setup setup;
        setup.width = width;
        setup.height = height;
        setup.start = Start::Patch;
        lifeRule("B3/S012345678", setup.rule.birth, setup.rule.survive);
        std::vector<uint8_t> cells = startOf(setup);
        for (int i = 0; i < 20; ++i) {
            const std::vector<uint8_t> next = after(setup.rule, width, height, cells, 1);
            for (size_t c = 0; c < cells.size(); ++c)
                if (cells[c] == kAlive) REQUIRE(next[c] == kAlive);
            cells = next;
        }
        CHECK(population(setup.rule, cells) > population(setup.rule, startOf(setup)));
    }
    SUBCASE("Day & Night: a world and its negative do the same thing") {
        Setup setup;
        setup.width = width;
        setup.height = height;
        setup.density = 0.5;
        lifeRule("B3678/S34678", setup.rule.birth, setup.rule.survive);
        const std::vector<uint8_t> start = startOf(setup);
        std::vector<uint8_t> negative(start.size());
        for (size_t i = 0; i < start.size(); ++i) negative[i] = start[i] == kAlive ? 0 : kAlive;
        const std::vector<uint8_t> a = after(setup.rule, width, height, start, 25), b = after(setup.rule, width, height, negative, 25);
        for (size_t i = 0; i < a.size(); ++i) REQUIRE((a[i] == kAlive) != (b[i] == kAlive));
    }
    SUBCASE("Brian's Brain: on, dying, off; and born only beside exactly two that are on") {
        Rule rule = life("B2/S");
        rule.brain = true;
        std::vector<uint8_t> cells = worldWith(width, height, 20, 20, "2o!");
        cells = after(rule, width, height, cells, 1);
        CHECK(cells[20 * width + 20] == kDying);
        CHECK(cells[20 * width + 21] == kDying);
        CHECK(count(cells, kAlive) == 4);  // above and below the pair
        cells = after(rule, width, height, cells, 1);
        CHECK(cells[20 * width + 20] == 0);  // (no glow in this rule as set up here)
        CHECK(count(cells, kDying) == 4);
        // A dying cell is not born again, though two live cells are beside it.
        std::vector<uint8_t> blocked = worldWith(width, height, 10, 10, "obo!");
        blocked[10 * width + 11] = kDying;
        CHECK(after(rule, width, height, blocked, 1)[10 * width + 11] == 0);
    }
}

TEST_CASE("universes: a cyclic world") {
    Rule rule;
    rule.family = Family::Cyclic;
    rule.states = 5;
    const int width = 16, height = 16;
    std::vector<uint8_t> cells(static_cast<size_t>(width) * height, 2);
    SUBCASE("a cell is eaten by a neighbour of the next colour, and by no other") {
        cells[5 * width + 5] = 3;  // the next colour after 2
        cells[9 * width + 9] = 4;  // not the next
        const std::vector<uint8_t> next = after(rule, width, height, cells, 1);
        CHECK(count(next, 3) == 5);       // the cell and the four beside it
        CHECK(next[4 * width + 4] == 2);  // a corner is not a neighbour, with four
        CHECK(count(next, 4) == 1);
        CHECK(next[9 * width + 9] == 4);
    }
    SUBCASE("the last colour is eaten by the first") {
        std::fill(cells.begin(), cells.end(), static_cast<uint8_t>(4));
        cells[0] = 0;
        const std::vector<uint8_t> next = after(rule, width, height, cells, 1);
        CHECK(count(next, 0) == 5);  // round the edges too
        CHECK(next[static_cast<size_t>(height - 1) * width] == 0);
        CHECK(next[width - 1] == 0);
    }
    SUBCASE("with eight neighbours corners count; with a higher threshold one neighbour is not enough") {
        cells[5 * width + 5] = 3;
        rule.eight = true;
        CHECK(count(after(rule, width, height, cells, 1), 3) == 9);
        rule.threshold = 2;
        CHECK(count(after(rule, width, height, cells, 1), 3) == 1);
        cells[5 * width + 7] = 3;
        // The three cells between and beside the two have both as neighbours.
        CHECK(count(after(rule, width, height, cells, 1), 3) == 2 + 3);
    }
    SUBCASE("from a random start it winds up with every cell turning through the colours") {
        Setup setup;
        setup.rule = rule;
        setup.rule.states = 8;
        setup.width = 96;
        setup.height = 64;
        std::vector<uint8_t> world = worldAt(setup, 600);
        int turning = 0;
        const std::vector<uint8_t> next = after(setup.rule, setup.width, setup.height, world, 1);
        for (size_t i = 0; i < world.size(); ++i) {
            REQUIRE(world[i] < 8);
            turning += next[i] != world[i] ? 1 : 0;
        }
        MESSAGE(turning << " of " << world.size() << " cells change colour in generation 601");
        CHECK(turning > static_cast<int>(world.size()) * 9 / 10);
    }
}

TEST_CASE("universes: an excitable world") {
    Rule rule;
    rule.family = Family::Excitable;
    const int width = 41, height = 41;
    std::vector<uint8_t> cells(static_cast<size_t>(width) * height, kResting);
    cells[20 * width + 20] = kExcited;
    SUBCASE("one excited cell sends out a ring, and leaves rest behind it") {
        for (int generation = 1; generation <= 8; ++generation) {
            cells = after(rule, width, height, cells, 1);
            CHECK(count(cells, kExcited) == 4 * generation);                                   // a diamond's edge
            CHECK(count(cells, kRecovering) == (generation == 1 ? 1 : 4 * (generation - 1)));  // the ring before
        }
        CHECK(cells[20 * width + 20] == kResting);
    }
    SUBCASE("with eight neighbours the ring is a square") {
        rule.eight = true;
        cells = after(rule, width, height, cells, 3);
        CHECK(count(cells, kExcited) == 8 * 3);
    }
    SUBCASE("two waves that meet put each other out") {
        cells[20 * width + 30] = kExcited;
        cells = after(rule, width, height, cells, 200);
        CHECK(count(cells, kExcited) == 0);
        CHECK(count(cells, kRecovering) == 0);
    }
    SUBCASE("a longer recovery: a cell counts its generations of recovering, and cannot be excited meanwhile") {
        rule.recovery = 4;
        std::vector<uint8_t> one(static_cast<size_t>(width) * height, kResting);
        one[20 * width + 20] = kExcited;
        for (int stage = 0; stage < 4; ++stage) {
            one = after(rule, width, height, one, 1);
            CHECK(one[20 * width + 20] == kRecovering + stage);
            one[20 * width + 21] = kExcited;  // (a neighbour excited again and again does not wake it)
        }
        one = after(rule, width, height, one, 1);
        CHECK(one[20 * width + 20] == kResting);
        one[20 * width + 21] = kExcited;
        CHECK(after(rule, width, height, one, 1)[20 * width + 20] == kExcited);
        // Its colour slides back to the empty colour as it recovers.
        CHECK(inkOf(rule, kRecovering) == kBetweenInk);
        CHECK(inkOf(rule, kRecovering + 3) < inkOf(rule, kRecovering + 1));
        CHECK(inkOf(rule, kRecovering + 3) > 0.0);
        // A scattered start has cells at every stage.
        Setup setup;
        setup.rule = rule;
        const std::vector<uint8_t> start = startOf(setup);
        for (int stage = 0; stage <= 4; ++stage) CHECK(std::fabs(count(start, kExcited + stage) / (512.0 * 288.0) - 0.3 / 5.0) < 0.01);
        CHECK(count(start, kExcited + 5) == 0);
    }
    SUBCASE("a scattered start keeps waves going") {
        Setup setup;
        setup.rule = rule;
        setup.width = 96;
        setup.height = 64;
        CHECK(population(rule, worldAt(setup, 500)) > 100);
    }
}

TEST_CASE("universes: how worlds start") {
    Setup setup;
    setup.width = 256;
    setup.height = 144;
    const std::vector<uint8_t> soup = startOf(setup);
    CHECK(std::fabs(population(setup.rule, soup) / (256.0 * 144.0) - 0.3) < 0.02);
    CHECK(startOf(setup) == soup);  // the same start number, the same start
    setup.seed = 2;
    CHECK(startOf(setup) != soup);
    setup.density = 0.7;
    CHECK(std::fabs(population(setup.rule, startOf(setup)) / (256.0 * 144.0) - 0.7) < 0.02);
    setup.start = Start::Patch;
    const std::vector<uint8_t> patch = startOf(setup);
    CHECK(population(setup.rule, patch) > kPatchSide * kPatchSide / 2);
    CHECK(population(setup.rule, patch) <= kPatchSide * kPatchSide);
    CHECK(patch[0] == 0);
    setup.start = Start::Pentomino;
    CHECK(population(setup.rule, startOf(setup)) == 5);
    // A cyclic world starts with about as many cells of each colour; an excitable one with half
    // of its filled cells excited and half recovering.
    Setup cyclic;
    cyclic.rule.family = Family::Cyclic;
    cyclic.rule.states = 6;
    const std::vector<uint8_t> colours = startOf(cyclic);
    for (int colour = 0; colour < 6; ++colour) CHECK(std::fabs(count(colours, colour) / (512.0 * 288.0) - 1.0 / 6.0) < 0.01);
    CHECK(count(colours, 6) == 0);
    Setup excitable;
    excitable.rule.family = Family::Excitable;
    excitable.density = 0.2;
    const std::vector<uint8_t> waves = startOf(excitable);
    CHECK(std::fabs(count(waves, kExcited) / (512.0 * 288.0) - 0.1) < 0.01);
    CHECK(std::fabs(count(waves, kRecovering) / (512.0 * 288.0) - 0.1) < 0.01);
}

TEST_CASE("universes: a cell's colour") {
    Rule rule = life();
    CHECK(inkOf(rule, kAlive) == kOnInk);
    CHECK(inkOf(rule, 0) == 0.0);
    CHECK(inkOf(rule, kDying) == kBetweenInk);
    // A glow slides back towards the empty colour as it fades, and starts short of a dying cell's.
    double last = kBetweenInk;
    rule.glow = 120;
    for (int glow = 120; glow >= 0; glow -= 12) {
        const double ink = inkOf(rule, glow);
        CHECK(ink < last);
        last = ink;
    }
    rule.family = Family::Cyclic;
    rule.states = 8;
    for (int colour = 0; colour < 8; ++colour) CHECK(inkOf(rule, colour) == doctest::Approx(colour / 8.0));
    rule.family = Family::Excitable;
    CHECK(inkOf(rule, kResting) == 0.0);
    CHECK(inkOf(rule, kExcited) == kOnInk);
    CHECK(inkOf(rule, kRecovering) == kBetweenInk);
}

TEST_CASE("universes: the card steps every kind of world as the processor does, cell for cell") {
    Toy toy;
    struct Case {
        std::string name;
        int family, rule, start, states, threshold, neighbours, generations;
        double glow;
        double density = 0.3;
        int recovery = 1;
    };
    const Case cases[] = {
        {"Life from a soup", 0, 0, 0, 14, 1, 0, 120, 12.0},
        {"Life with no afterglow", 0, 0, 0, 14, 1, 0, 37, 0.0},
        {"the glider gun", 0, 0, 3, 14, 1, 0, 150, 30.0},
        {"the R-pentomino", 0, 0, 2, 14, 1, 0, 200, 5.0},
        {"HighLife", 0, 1, 0, 14, 1, 0, 60, 12.0},
        {"Day & Night", 0, 2, 0, 14, 1, 0, 60, 12.0},
        {"Seeds from a patch", 0, 3, 1, 14, 1, 0, 40, 60.0},
        {"Replicator from a patch", 0, 4, 1, 14, 1, 0, 33, 12.0},
        {"Life without Death", 0, 5, 1, 14, 1, 0, 50, 12.0},
        {"Anneal", 0, 6, 0, 14, 1, 0, 60, 12.0, 0.5},
        {"Diamoeba", 0, 7, 0, 14, 1, 0, 60, 12.0, 0.5},
        {"2x2", 0, 8, 0, 14, 1, 0, 60, 12.0},
        {"Morley", 0, 9, 0, 14, 1, 0, 60, 12.0},
        {"34 Life", 0, 10, 0, 14, 1, 0, 60, 12.0},
        {"Brian's Brain", 0, 11, 0, 14, 1, 0, 90, 12.0},
        {"cyclic, fourteen colours, four neighbours", 1, 0, 0, 14, 1, 0, 150, 12.0},
        {"cyclic, three colours, eight neighbours, threshold three", 1, 0, 0, 3, 3, 1, 150, 12.0},
        {"cyclic, twenty-four colours, eight neighbours", 1, 0, 0, 24, 1, 1, 100, 12.0},
        {"excitable, four neighbours", 2, 0, 0, 14, 1, 0, 150, 12.0},
        {"excitable, eight neighbours", 2, 0, 0, 14, 1, 1, 150, 12.0},
        {"excitable, a recovery of six", 2, 0, 0, 14, 1, 0, 200, 12.0, 0.3, 6},
        {"excitable, a recovery of thirty", 2, 0, 0, 14, 1, 0, 45, 12.0, 0.6, 30},
        {"excitable, eight neighbours, a recovery of three", 2, 0, 0, 14, 1, 1, 80, 12.0, 0.3, 3},
        {"Life with the longest afterglow", 0, 0, 0, 14, 1, 0, 130, 120.0},
        {"Life with an afterglow of one generation", 0, 0, 0, 14, 1, 0, 30, 1.0},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        uc::Scene scene = toy.module->defaultScene();
        scene.params["family"] = c.family;
        scene.params["rule"] = c.rule;
        scene.params["start"] = c.start;
        scene.params["states"] = c.states;
        scene.params["threshold"] = c.threshold;
        scene.params["neighbours"] = c.neighbours;
        scene.params["glow"] = c.glow;
        scene.params["density"] = c.density;
        scene.params["recovery"] = c.recovery;
        scene.params["size"] = 0.0;  // 256 x 144
        scene.params["seed"] = 7.0;
        toy.module->tidy(scene);
        scene.params["generation"] = c.generations;  // (after tidying: another world starts at generation 0)
        scene.view = toy.module->openingView(scene);
        CHECK(scene.view.height == 144.0);
        std::vector<float> field;
        REQUIRE(toy.module->renderField(toy.context, scene, 256, 144, field, 1));
        REQUIRE(toy.context.shaders.lastError().empty());

        // The same world on the processor, set up from the same numbers.
        Setup setup;
        setup.rule.family = static_cast<Family>(c.family);
        lifeRule(kLifeRules[c.rule].text, setup.rule.birth, setup.rule.survive);
        setup.rule.brain = kLifeRules[c.rule].brain;
        setup.rule.glow = static_cast<int>(c.glow);
        setup.rule.states = c.states;
        setup.rule.threshold = c.threshold;
        setup.rule.eight = c.neighbours == 1;
        setup.width = 256;
        setup.height = 144;
        setup.seed = 7;
        setup.start = static_cast<Start>(c.start);
        setup.density = c.density;
        setup.rule.recovery = c.recovery;
        const std::vector<uint8_t> expected = worldAt(setup, c.generations);
        REQUIRE(field.size() == expected.size());
        int differ = 0, busy = 0;
        for (size_t i = 0; i < expected.size(); ++i) {
            differ += field[i] != static_cast<float>(expected[i]) ? 1 : 0;
            busy += expected[i] != expected[0] ? 1 : 0;
        }
        MESSAGE(c.name << ": " << differ << " cells differ after " << c.generations << " generations; " << busy
                       << " cells are unlike the first");
        CHECK(differ == 0);
        CHECK(busy > 20);  // (there is something there to compare)
    }
}

TEST_CASE("universes: each cell is drawn in the colour the rules give it") {
    // A cell a pixel, so every pixel is one cell's colour: the palette at the place inkOf names.
    Toy toy;
    uc::Gpu& gpu = toy.graphics.gpu;
    const int width = 256, height = 144;
    uc::Texture target = gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(target);
    struct Case {
        std::string name;
        int family, rule, states, recovery, glow, generations;
        const char* palette;
    };
    const Case cases[] = {
        {"Life with an afterglow", 0, 0, 14, 6, 30, 60, "Ember"},
        {"Brian's Brain", 0, 11, 14, 6, 9, 60, "Electric"},
        {"cyclic, eleven colours", 1, 0, 11, 6, 12, 80, "Spectrum"},
        {"excitable, a recovery of seven", 2, 0, 14, 7, 12, 80, "Glacier"},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        uc::Scene scene = toy.module->defaultScene();
        scene.params["family"] = c.family;
        scene.params["rule"] = c.rule;
        scene.params["states"] = c.states;
        scene.params["recovery"] = c.recovery;
        scene.params["glow"] = c.glow;
        scene.params["size"] = 0.0;
        scene.colour.palette = c.palette;
        scene.colour.offset = 0.07;
        toy.module->tidy(scene);
        scene.params["generation"] = c.generations;
        scene.view = toy.module->openingView(scene);
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (int calls = 0; calls < 1000 && drawn == uc::Drawn::Unfinished; ++calls) drawn = toy.module->render(toy.context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        std::vector<uint8_t> rgba;
        REQUIRE(gpu.read(target, rgba));

        Setup setup;
        setup.rule.family = static_cast<Family>(c.family);
        lifeRule(kLifeRules[c.rule].text, setup.rule.birth, setup.rule.survive);
        setup.rule.brain = kLifeRules[c.rule].brain;
        setup.rule.glow = c.glow;
        setup.rule.states = c.states;
        setup.rule.recovery = c.recovery;
        setup.width = width;
        setup.height = height;
        const std::vector<uint8_t> cells = worldAt(setup, c.generations);
        const uc::Palette palette = uc::paletteFor(scene.colour);
        int wrong = 0, kinds = 0;
        std::vector<char> met(256, 0);
        for (size_t i = 0; i < cells.size(); ++i) {
            kinds += met[cells[i]] ? 0 : 1;
            met[cells[i]] = 1;
            const uc::Palette::Stop colour = palette.colourAt(scene.colour.offset + inkOf(setup.rule, cells[i]));
            const int apart = std::max(
                {std::abs(rgba[i * 4] - colour.red), std::abs(rgba[i * 4 + 1] - colour.green), std::abs(rgba[i * 4 + 2] - colour.blue)});
            wrong += apart > 4 ? 1 : 0;
        }
        MESSAGE(c.name << ": " << kinds << " kinds of cell, " << wrong << " pixels not their cell's colour");
        CHECK(wrong == 0);
        CHECK(kinds >= 3);
    }
}

TEST_CASE("universes: the view slides and zooms over a world whose edges join up") {
    Toy toy;
    uc::Scene scene = toy.module->defaultScene();
    scene.params["size"] = 0.0;
    toy.module->tidy(scene);
    scene.params["generation"] = 40.0;
    Setup setup;
    setup.width = 256;
    setup.height = 144;
    setup.rule.glow = 12;
    const std::vector<uint8_t> world = worldAt(setup, 40);
    struct View {
        double x, y, height;
    };
    // (Each puts pixel middles well inside cells: a whole number of pixels to a cell, the view's
    // middle on a corner of four cells.)
    for (const View& view : {View{0.0, 0.0, 144.0}, View{37.0, -20.0, 72.0}, View{-300.0, 500.0, 36.0}, View{1000.0, 1000.0, 144.0}}) {
        CAPTURE(view.x);
        scene.view = {view.x, view.y, view.height};
        const int width = 256, height = 144;
        std::vector<float> field;
        REQUIRE(toy.module->renderField(toy.context, scene, width, height, field, 1));
        const double pixel = view.height / height;
        int differ = 0;
        for (int py = 0; py < height; ++py)
            for (int px = 0; px < width; ++px) {
                // The cell under the pixel's middle: across and down from the world's top left corner.
                const double across = view.x + 128.0 + (px + 0.5 - width / 2.0) * pixel,
                             down = 72.0 - view.y + (py + 0.5 - height / 2.0) * pixel;
                const int cx = ((static_cast<int>(std::floor(across)) % 256) + 256) % 256,
                          cy = ((static_cast<int>(std::floor(down)) % 144) + 144) % 144;
                differ +=
                    field[static_cast<size_t>(py) * width + px] != static_cast<float>(world[static_cast<size_t>(cy) * 256 + cx]) ? 1 : 0;
            }
        CHECK(differ == 0);
    }
}

TEST_CASE("universes: the clock, the buttons and the settings") {
    Toy toy;
    uc::Module& module = *toy.module;
    const uc::Scene opening = module.defaultScene();
    CHECK(module.viewKind(opening) == uc::ViewKind::Plane);
    CHECK(opening.view.height == 288.0);
    CHECK(module.smoothsItself());
    CHECK(!module.coloursInBands());
    // In ambient mode a cyclic world's colours may drift round the palette; the others' stay, so
    // that empty cells stay dark.
    CHECK(!module.coloursDrift(opening));
    {
        uc::Scene circle = opening;
        circle.params["family"] = 1.0;
        CHECK(module.coloursDrift(circle));
        circle.params["family"] = 2.0;
        CHECK(!module.coloursDrift(circle));
    }
    CHECK(module.shortestView(toy.context, opening, 1440) > 0.0);

    // The clock runs at the scene's speed, and stops when told.
    uc::Scene scene = opening;
    scene.params["speed"] = 20.0;
    bool changed = false;
    for (int i = 0; i < 60; ++i) changed = module.animate(scene, 1.0 / 60.0) || changed;
    CHECK(changed);
    CHECK(scene.param("generation", 0.0) == doctest::Approx(20.0));
    CHECK(!module.animate(scene, 0.0));
    scene.params["running"] = 0.0;
    CHECK(!module.animate(scene, 1.0));
    CHECK(scene.param("generation", 0.0) == doctest::Approx(20.0));
    // A slow clock still adds up: one generation every second, sixty frames to the second.
    uc::Scene slow = opening;
    slow.params["speed"] = 1.0;
    int ticks = 0;
    for (int i = 0; i < 600; ++i) ticks += module.animate(slow, 1.0 / 60.0) ? 1 : 0;
    CHECK(ticks >= 9);
    CHECK(ticks <= 10);
    // A long pause between frames (the window was covered) is not made up all at once.
    uc::Scene held = opening;
    module.animate(held, 30.0);
    CHECK(held.param("generation", 0.0) < 2.0);

    // A video's frames: later by so many seconds is later by so many generations.
    uc::Scene film = opening;
    film.params["speed"] = 30.0;
    module.later(film, 2.0);
    CHECK(film.param("generation", 0.0) == doctest::Approx(60.0));
    CHECK(film.view.height == opening.view.height);
    film.params["running"] = 0.0;
    module.later(film, 2.0);
    CHECK(film.param("generation", 0.0) == doctest::Approx(60.0));

    // The buttons.
    scene.params["running"] = 1.0;
    scene.params["generation"] = 41.7;
    module.pressed(scene, "step");
    CHECK(scene.param("generation", 0.0) == 42.0);
    CHECK(scene.param("running", 1.0) == 0.0);
    module.pressed(scene, "step");
    CHECK(scene.param("generation", 0.0) == 43.0);
    CHECK(module.samePicture(scene, opening));
    module.pressed(scene, "again");
    CHECK(scene.param("generation", 1.0) == 0.0);
    CHECK(scene.param("seed", 0.0) == opening.param("seed", 0.0));
    scene.params["generation"] = 99.0;
    module.pressed(scene, "another");
    CHECK(scene.param("generation", 1.0) == 0.0);
    CHECK(scene.param("seed", 0.0) != opening.param("seed", 0.0));
    CHECK(module.samePicture(scene, opening));  // another start of the same kind of world: the view stays
    {
        std::vector<char> met(10000, 0);
        uc::Scene walk = opening;
        int different = 0;
        for (int i = 0; i < 9999; ++i) {
            const int seed = static_cast<int>(walk.param("seed", 0.0));
            REQUIRE(seed >= 1);
            REQUIRE(seed <= 9999);
            different += met[static_cast<size_t>(seed)] ? 0 : 1;
            met[static_cast<size_t>(seed)] = 1;
            module.pressed(walk, "another");
        }
        CHECK(different == 9999);
    }

    // A setting that makes it another world starts that world's clock: a world is not joined part
    // of the way through. One that leaves it the same world leaves the clock alone.
    {
        uc::Scene world = opening;
        const auto clockAfter = [&](const char* id, double value) {
            world.params["generation"] = 500.0;
            module.tidy(world);
            REQUIRE(world.param("generation", 0.0) == 500.0);
            world.params[id] = value;
            module.tidy(world);
            return world.param("generation", -1.0);
        };
        CHECK(clockAfter("speed", 90.0) == 500.0);
        CHECK(clockAfter("glow", 60.0) == 500.0);
        CHECK(clockAfter("running", 0.0) == 500.0);
        CHECK(clockAfter("states", 9.0) == 500.0);  // (nothing to Life)
        CHECK(clockAfter("rule", 3.0) == 0.0);
        CHECK(clockAfter("seed", 77.0) == 0.0);
        CHECK(clockAfter("density", 0.5) == 0.0);
        CHECK(clockAfter("size", 0.0) == 0.0);
        CHECK(clockAfter("start", 3.0) == 0.0);
        CHECK(clockAfter("density", 0.6) == 500.0);  // (the glider gun is not scattered)
        CHECK(clockAfter("family", 1.0) == 0.0);
        CHECK(clockAfter("rule", 5.0) == 500.0);  // (nothing to a cyclic world)
        CHECK(clockAfter("states", 5.0) == 0.0);
        CHECK(clockAfter("neighbours", 1.0) == 0.0);
        CHECK(clockAfter("family", 2.0) == 0.0);
        CHECK(clockAfter("recovery", 9.0) == 0.0);
        // "Another start" is at generation 0 already, and is not sent back there again later.
        module.pressed(world, "another");
        world.params["generation"] = 40.0;
        module.tidy(world);
        CHECK(world.param("generation", 0.0) == 40.0);
        // A scene that comes without the mark (a place to visit) is taken as it comes.
        uc::Scene place = opening;
        place.params.erase("mark");
        place.params["start"] = 3.0;
        place.params["generation"] = 19000.0;
        module.tidy(place);
        CHECK(place.param("generation", 0.0) == 19000.0);
        CHECK(place.param("mark", 0.0) >= 1.0);
        // The settings that pick another world show the whole of it; the start number does not
        // move the view.
        for (const uc::ParamSpec& spec : module.params()) {
            CAPTURE(spec.id);
            const bool picks = spec.id == "family" || spec.id == "rule" || spec.id == "start" || spec.id == "size";
            CHECK(spec.resetsView == picks);
        }
    }

    // Which scenes the view carries over between.
    uc::Scene other = opening;
    other.params["rule"] = 3.0;
    CHECK(!module.samePicture(other, opening));
    other = opening;
    other.params["family"] = 1.0;
    CHECK(!module.samePicture(other, opening));
    other.params["rule"] = 5.0;  // nothing to a cyclic world
    uc::Scene cyclic = opening;
    cyclic.params["family"] = 1.0;
    CHECK(module.samePicture(other, cyclic));
    cyclic.params["states"] = 5.0;
    CHECK(!module.samePicture(other, cyclic));
    other = opening;
    other.params["size"] = 2.0;
    CHECK(!module.samePicture(other, opening));
    CHECK(module.openingView(other).height == 576.0);
    other = opening;
    other.params["glow"] = 0.0;
    other.params["speed"] = 100.0;
    other.params["generation"] = 5000.0;
    CHECK(module.samePicture(other, opening));

    // Settings that do not go together are put right, and nonsense is brought into range.
    uc::Scene odd = opening;
    odd.params["family"] = 1.0;
    odd.params["neighbours"] = 0.0;
    odd.params["threshold"] = 7.0;
    odd.params["states"] = 99.0;
    odd.params["generation"] = -5.0;
    odd.params["size"] = 17.0;
    odd.params["recovery"] = 0.0;
    module.tidy(odd);
    CHECK(odd.param("threshold", 0.0) == 4.0);
    CHECK(odd.param("states", 0.0) == 24.0);
    CHECK(odd.param("generation", 1.0) == 0.0);
    CHECK(odd.param("size", 0.0) == 3.0);
    CHECK(odd.param("recovery", 0.0) == 1.0);

    // The notes page is the one about the kind of world in hand.
    CHECK(module.note(opening) == "life");
    CHECK(module.note(cyclic) == "cyclic");
    cyclic.params["family"] = 2.0;
    CHECK(module.note(cyclic) == "excitable");
}

TEST_CASE("universes: a world on screen carries on, goes back to its start, and is drawn in colour") {
    if (leftToAGraphicsCard()) return;
    Toy toy;
    uc::Gpu& gpu = toy.graphics.gpu;
    const int width = 512, height = 288;
    uc::Texture target = gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(target);
    const double kNoTime = 1e-9;  // a call given this does as little as a call can
    const auto draw = [&](const uc::Scene& scene, int surface, int& calls, double budget = 0.008) {
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        frame.surface = surface;
        frame.budgetSeconds = budget;
        frame.sharpOnly = surface == uc::Frame::kExportSurface;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (calls = 0; calls < 100000 && drawn == uc::Drawn::Unfinished; ++calls) drawn = toy.module->render(toy.context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        uc::Image image;
        image.width = width;
        image.height = height;
        REQUIRE(gpu.read(target, image.rgba));
        return image;
    };
    const auto same = [](const uc::Image& a, const uc::Image& b) { return a.rgba == b.rgba; };
    uc::Scene scene = toy.module->defaultScene();
    scene.params["glow"] = 0.0;
    int calls = 0;

    // Generation 0 is the start: a cell a pixel here, so the bright pixels are the live cells.
    const uc::Image start = draw(scene, 0, calls);
    Setup setup;
    const std::vector<uint8_t> cells = startOf(setup);
    int wrong = 0;
    for (size_t i = 0; i < cells.size(); ++i) {
        const int brightness = start.rgba[i * 4] + start.rgba[i * 4 + 1] + start.rgba[i * 4 + 2];
        wrong += (cells[i] == kAlive) != (brightness > 150) ? 1 : 0;
    }
    CHECK(wrong == 0);

    // Stepping on from where it was gives the same picture as running there from the start
    // (the other picture's world, which starts from the start the window's world is still at).
    scene.params["generation"] = 75.0;
    const uc::Image fromStart = draw(scene, uc::Frame::kExportSurface, calls);
    scene.params["generation"] = 30.0;
    draw(scene, 0, calls);
    scene.params["generation"] = 75.0;
    const uc::Image carriedOn = draw(scene, 0, calls);
    CHECK(same(carriedOn, fromStart));
    CHECK(!same(carriedOn, start));
    // Going back (Start again) is going back.
    scene.params["generation"] = 0.0;
    CHECK(same(draw(scene, 0, calls), start));
    // The two pictures' worlds are kept apart: the saved one is still where it was, with nothing
    // to catch up. (Were they one world, it would be back at the start, many calls from here.)
    scene.params["generation"] = 75.0;
    CHECK(same(draw(scene, uc::Frame::kExportSurface, calls, kNoTime), fromStart));
    CHECK(calls == 1);

    // A long way to catch up takes more than one call, each showing how far it has got; the
    // panel is told; and the clock waits meanwhile.
    scene.params["generation"] = 400.0;
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = width;
    frame.height = height;
    frame.budgetSeconds = kNoTime;
    CHECK(toy.module->render(toy.context, scene, frame) == uc::Drawn::Unfinished);
    const uc::Readout onTheWay = toy.module->readout(scene);
    REQUIRE(!onTheWay.lines.empty());
    CHECK(onTheWay.lines[0].find("on the way to 400.") != std::string::npos);
    CHECK(toy.module->animate(scene, 0.05));  // (it asks to be drawn again)
    CHECK(scene.param("generation", 0.0) == 400.0);
    draw(scene, 0, calls, kNoTime);
    CHECK(calls > 20);
    CHECK(toy.module->readout(scene).lines[0] == "Generation 400.");
    toy.module->animate(scene, 0.05);
    CHECK(scene.param("generation", 0.0) > 400.0);

    // The panel's count is of the generation it names: a paused world, and one stepped by hand.
    const auto countShown = [&](const uc::Scene& shown) {
        const uc::Readout readout = toy.module->readout(shown);
        REQUIRE(readout.lines.size() == 2);
        CHECK(readout.lines[1].find("cells alive") != std::string::npos);
        long long number = 0;
        for (const char c : readout.lines[1]) {
            if (c == ' ') break;
            if (c >= '0' && c <= '9') number = number * 10 + (c - '0');
        }
        return number;
    };
    scene.params["running"] = 0.0;
    scene.params["generation"] = 1000.0;
    draw(scene, 0, calls, kNoTime);  // (caught up over many calls: the count is not one from the way there)
    CHECK(countShown(scene) == population(setup.rule, worldAt(setup, 1000)));
    std::vector<uint8_t> stepped = worldAt(setup, 1000), next;
    for (int i = 0; i < 3; ++i) {
        toy.module->pressed(scene, "step");
        draw(scene, 0, calls);
        step(setup.rule, setup.width, setup.height, stepped, next);
        stepped.swap(next);
        CHECK(countShown(scene) == population(setup.rule, stepped));
    }
    CHECK(toy.module->readout(scene).lines[0] == "Generation 1,003.");
    CHECK(toy.module->readout(scene).graph.size() >= 3);
    scene.params["running"] = 1.0;

    // A picture saved of a world the window has run a long way starts from the window's world,
    // and so needs no time; the window's is none the worse for it.
    scene.params["generation"] = 3000.0;
    const uc::Image distant = draw(scene, 0, calls);
    CHECK(same(draw(scene, uc::Frame::kExportSurface, calls, kNoTime), distant));
    CHECK(calls == 1);
    CHECK(same(draw(scene, 0, calls, kNoTime), distant));
    CHECK(calls == 1);
    // A video's frames, each a little later than the last: the saved picture's world carries on.
    for (int later = 1; later <= 3; ++later) {
        scene.params["generation"] = 3000.0 + later;
        draw(scene, uc::Frame::kExportSurface, calls, kNoTime);
        CHECK(calls == 1);
    }
    const uc::Image filmed = draw(scene, uc::Frame::kExportSurface, calls, kNoTime);
    CHECK(same(filmed, draw(scene, 0, calls)));
    CHECK(!same(filmed, distant));

    // Each kind of world is a picture of many colours, not one.
    for (int family = 0; family < 3; ++family) {
        CAPTURE(family);
        uc::Scene world = toy.module->defaultScene();
        world.params["family"] = family;
        world.params["generation"] = 200.0;
        const uc::Image image = draw(world, 0, calls);
        int brightest = 0, darkest = 765;
        for (size_t i = 0; i < image.rgba.size(); i += 4) {
            const int sum = image.rgba[i] + image.rgba[i + 1] + image.rgba[i + 2];
            brightest = std::max(brightest, sum);
            darkest = std::min(darkest, sum);
        }
        CHECK(brightest - darkest > 150);
    }
}

TEST_CASE("universes: a touch of the brush covers the cells within its reach of a line") {
    // Against the plain meaning: the middle of the cell is no further than the brush's radius
    // and a half from the line between the middles of the two cells, the short way round.
    const int width = 256, height = 144;
    const auto distance = [&](const Dab& dab, int x, int y) {
        double nearest = 1e9;
        for (int wrapX = -1; wrapX <= 1; ++wrapX)
            for (int wrapY = -1; wrapY <= 1; ++wrapY) {
                const double px = x - dab.fromX + wrapX * width, py = y - dab.fromY + wrapY * height;
                const double length2 = static_cast<double>(dab.alongX) * dab.alongX + static_cast<double>(dab.alongY) * dab.alongY;
                double along = length2 > 0.0 ? (px * dab.alongX + py * dab.alongY) / length2 : 0.0;
                along = std::min(std::max(along, 0.0), 1.0);
                nearest = std::min(nearest, std::hypot(px - along * dab.alongX, py - along * dab.alongY));
            }
        return nearest;
    };
    uint32_t dice = 9;
    const auto thrown = [&](int below) {
        dice = mixed(dice + 0x9e3779b9U);
        return static_cast<int>(dice % static_cast<uint32_t>(below));
    };
    for (int trial = 0; trial < 60; ++trial) {
        Dab dab;
        dab.fromX = thrown(width);
        dab.fromY = thrown(height);
        dab.alongX = trial % 7 == 0 ? 0 : thrown(2 * 20 + 1) - 20;
        dab.alongY = trial % 5 == 0 ? 0 : thrown(2 * 20 + 1) - 20;
        dab.radius = trial % 3 == 0 ? 0 : thrown(9);
        dab.value = 7;
        CAPTURE(dab.fromX);
        CAPTURE(dab.fromY);
        CAPTURE(dab.alongX);
        CAPTURE(dab.alongY);
        CAPTURE(dab.radius);
        int wrong = 0, covered = 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const bool is = covers(dab, width, height, x, y);
                covered += is ? 1 : 0;
                wrong += is != (distance(dab, x, y) <= dab.radius + 0.5) ? 1 : 0;
            }
        CHECK(wrong == 0);
        CHECK(covered >= 1);
        std::vector<uint8_t> cells(static_cast<size_t>(width) * height, 3);
        paint(cells, width, height, dab);
        CHECK(count(cells, 7) == covered);
        CHECK(count(cells, 3) == width * height - covered);
    }
    // The longest and broadest there can be: the whole numbers the card uses do not run out.
    Dab most;
    most.fromX = 5;
    most.fromY = 140;
    most.alongX = kLongestDab;
    most.alongY = -kLongestDab;
    most.radius = kBroadestBrush;
    int wrong = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) wrong += covers(most, width, height, x, y) != (distance(most, x, y) <= most.radius + 0.5) ? 1 : 0;
    CHECK(wrong == 0);
    // And in the biggest world, where a cell can be two thousand cells to the side of a dab: a
    // quick stroke straight down with the finest brush covers its own 33 cells and no others,
    // and the longest, broadest dabs cover what plain distance says.
    {
        const int bigWidth = 2048, bigHeight = 1152;
        Dab down;
        down.fromX = 700;
        down.fromY = 300;
        down.alongY = kLongestDab;
        int under = 0;
        for (int y = 0; y < bigHeight; ++y)
            for (int x = 0; x < bigWidth; ++x) under += covers(down, bigWidth, bigHeight, x, y) ? 1 : 0;
        CHECK(under == kLongestDab + 1);
        for (const Dab& dab : {Dab{2040, 1140, kLongestDab, kLongestDab, kBroadestBrush, 1}, Dab{3, 600, -23, kLongestDab, 0, 1},
                               Dab{1024, 5, 7, -kLongestDab, 9, 1}, Dab{1500, 900, kLongestDab, 0, kBroadestBrush, 1}}) {
            int differ = 0;
            for (int y = 0; y < bigHeight; ++y)
                for (int x = 0; x < bigWidth; ++x) {
                    // (The short way round the world, as doubles.)
                    const double px = std::remainder(static_cast<double>(x - dab.fromX), bigWidth);
                    const double py = std::remainder(static_cast<double>(y - dab.fromY), bigHeight);
                    const double length2 = static_cast<double>(dab.alongX) * dab.alongX + static_cast<double>(dab.alongY) * dab.alongY;
                    const double along = std::min(std::max((px * dab.alongX + py * dab.alongY) / length2, 0.0), 1.0);
                    const bool within = std::hypot(px - along * dab.alongX, py - along * dab.alongY) <= dab.radius + 0.5;
                    differ += covers(dab, bigWidth, bigHeight, x, y) != within ? 1 : 0;
                }
            CHECK(differ == 0);
        }
    }

    // A stroke is dabs end to end: from the cell it starts in to the cell it ends in, none
    // longer than a dab may be, each starting where the last ended (round the world's edges).
    std::vector<Dab> dabs;
    dabsFor(10.7, 20.2, 310.4, -150.9, 2, 1, width, height, dabs);
    REQUIRE(dabs.size() >= 10);
    CHECK(dabs.front().fromX == 10);
    CHECK(dabs.front().fromY == 20);
    long long x = 10, y = 20;
    for (const Dab& dab : dabs) {
        CHECK(dab.fromX == ((x % width) + width) % width);
        CHECK(dab.fromY == ((y % height) + height) % height);
        CHECK(std::abs(dab.alongX) <= kLongestDab);
        CHECK(std::abs(dab.alongY) <= kLongestDab);
        CHECK(dab.radius == 2);
        x += dab.alongX;
        y += dab.alongY;
    }
    CHECK(x == 310);
    CHECK(y == -151);
    // A touch in one place is one dab with no length; nonsense is none; and a brush is never
    // broader than the broadest.
    dabs.clear();
    dabsFor(3.5, 4.5, 3.9, 4.1, 99, 1, width, height, dabs);
    REQUIRE(dabs.size() == 1);
    CHECK(dabs[0].alongX == 0);
    CHECK(dabs[0].alongY == 0);
    CHECK(dabs[0].radius == kBroadestBrush);
    dabs.clear();
    dabsFor(std::nan(""), 0.0, 1.0, 1.0, 1, 1, width, height, dabs);
    dabsFor(0.0, 0.0, 1e300, 1.0, 1, 1, width, height, dabs);
    CHECK(dabs.empty());
    // An empty start is empty.
    Setup nothing;
    nothing.start = Start::Nothing;
    CHECK(population(nothing.rule, startOf(nothing)) == 0);
}

TEST_CASE("universes: the card draws on a world as the processor does, and the world carries on from it") {
    Toy toy;
    uc::Gpu& gpu = toy.graphics.gpu;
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
            drawn = toy.module->render(toy.context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        std::vector<uint8_t> pixels;
        REQUIRE(gpu.read(target, pixels));
        return pixels;
    };
    // The world on the card, cell for cell.
    const auto cellsOf = [&](const uc::Scene& scene) {
        std::vector<float> field;
        REQUIRE(toy.module->renderField(toy.context, scene, width, height, field, 1));
        std::vector<uint8_t> cells(field.size());
        for (size_t i = 0; i < field.size(); ++i) cells[i] = static_cast<uint8_t>(field[i]);
        return cells;
    };
    const auto differing = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
        int differ = a.size() == b.size() ? 0 : 1000000;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) differ += a[i] != b[i] ? 1 : 0;
        return differ;
    };
    struct Kind {
        const char* name;
        int family;
        int on;  // what the brush puts down
    };
    const auto saysDrawnOn = [&](const uc::Scene& scene) {
        for (const std::string& line : toy.module->readout(scene).lines)
            if (line.find("Drawn on by hand.") == 0) return true;
        return false;
    };
    for (const Kind& kind : {Kind{"Life", 0, kAlive}, Kind{"excitable", 2, kExcited}, Kind{"cyclic", 1, 1}}) {
        CAPTURE(std::string(kind.name));
        uc::Scene scene = toy.module->defaultScene();
        scene.params["family"] = kind.family;
        scene.params["size"] = 0.0;
        scene.params["start"] = 4.0;    // Life: nothing
        scene.params["density"] = 0.0;  // excitable: nothing
        scene.params["states"] = 5.0;
        scene.params["recovery"] = 3.0;
        scene.params["running"] = 0.0;
        scene.params["brush"] = 4.0;
        toy.module->tidy(scene);
        scene.params["generation"] = 0.0;
        scene.view = toy.module->openingView(scene);
        Setup setup;
        setup.width = width;
        setup.height = height;
        setup.start = Start::Nothing;
        setup.density = 0.0;
        setup.rule.family = static_cast<Family>(kind.family);
        setup.rule.states = 5;
        setup.rule.recovery = 3;
        setup.rule.glow = 12;
        std::vector<uint8_t> expected = startOf(setup);
        draw(scene, 0);
        REQUIRE(differing(cellsOf(scene), expected) == 0);

        // With the box unticked the mouse draws nothing, and there is no brush.
        CHECK(toy.module->brush(scene) == 0.0);
        uc::Stroke stroke;
        stroke.fromX = stroke.toX = 10.0;
        stroke.fromY = stroke.toY = 5.0;
        stroke.begins = true;
        toy.module->stroke(scene, stroke);
        draw(scene, 0);
        CHECK(differing(cellsOf(scene), expected) == 0);
        scene.params["draw"] = 1.0;
        CHECK(toy.module->brush(scene) == 3.5);

        // Strokes: a touch, a line, a long line that goes off one edge of the world and comes
        // back on the other, and a rubbing out across them.
        std::vector<Dab> dabs;
        const auto drawn = [&](double fromX, double fromY, double toX, double toY, bool begins, bool rubbing, int value) {
            uc::Stroke s;
            s.fromX = fromX;
            s.fromY = fromY;
            s.toX = toX;
            s.toY = toY;
            s.begins = begins;
            s.rubbing = rubbing;
            toy.module->stroke(scene, s);
            dabsFor(fromX + 0.5 * width, 0.5 * height - fromY, toX + 0.5 * width, 0.5 * height - toY, 3, value, width, height, dabs);
        };
        const int off = 0;
        drawn(-60.3, 20.7, -60.3, 20.7, true, false, kind.on);
        drawn(-60.3, 20.7, -20.2, 35.1, false, false, kind.on);
        drawn(-20.2, 35.1, 190.9, -50.2, false, false, kind.on);
        drawn(-90.0, -30.0, -90.0, -30.0, true, true, off);
        drawn(-90.0, -30.0, 80.0, 60.0, false, true, off);
        for (const Dab& dab : dabs) paint(expected, width, height, dab);
        REQUIRE(count(expected, kind.on) > 500);
        draw(scene, 0);
        CHECK(differing(cellsOf(scene), expected) == 0);
        CHECK(saysDrawnOn(scene));

        // The world carries on from what was drawn, on the card as on the processor...
        scene.params["generation"] = 25.0;
        expected = after(setup.rule, width, height, expected, 25);
        CHECK(differing(cellsOf(scene), expected) == 0);
        // ...and a picture saved of it is a picture of it: the same as the window's.
        const std::vector<uint8_t> window = draw(scene, 0);
        CHECK(draw(scene, uc::Frame::kExportSurface) == window);
        // Drawn on again where it has got to, and on again from there.
        dabs.clear();
        drawn(30.0, -40.0, 30.0, -40.0, true, false, kind.family == 1 ? 2 : kind.on);
        drawn(30.0, -40.0, 75.0, -41.0, false, false, kind.family == 1 ? 2 : kind.on);
        for (const Dab& dab : dabs) paint(expected, width, height, dab);
        draw(scene, 0);
        CHECK(differing(cellsOf(scene), expected) == 0);
        scene.params["generation"] = 40.0;
        expected = after(setup.rule, width, height, expected, 15);
        CHECK(differing(cellsOf(scene), expected) == 0);
        const std::vector<uint8_t> later = draw(scene, 0);
        CHECK(draw(scene, uc::Frame::kExportSurface) == later);
        CHECK(later != window);

        // Start again is the world as it began, with nothing drawn on it; and it says so.
        toy.module->pressed(scene, "again");
        toy.module->tidy(scene);
        draw(scene, 0);
        CHECK(differing(cellsOf(scene), startOf(setup)) == 0);
        CHECK_FALSE(saysDrawnOn(scene));
        // And when it is pressed with the world still at its start, what was drawn there goes too.
        {
            uc::Stroke s;
            s.fromX = s.toX = 12.0;
            s.fromY = s.toY = -8.0;
            s.begins = true;
            toy.module->stroke(scene, s);
            draw(scene, 0);
            CHECK(saysDrawnOn(scene));
            if (kind.family != 1) CHECK(differing(cellsOf(scene), startOf(setup)) > 0);
            const double mark = scene.param("mark", 0.0);
            toy.module->pressed(scene, "again");
            toy.module->tidy(scene);
            CHECK(scene.param("mark", 0.0) != mark);
            draw(scene, 0);
            CHECK(differing(cellsOf(scene), startOf(setup)) == 0);
            CHECK_FALSE(saysDrawnOn(scene));
        }
        // A stroke made for one world is not put on another.
        drawn(0.0, 0.0, 0.0, 0.0, true, false, kind.on);
        scene.params["size"] = 1.0;
        toy.module->tidy(scene);
        scene.params["generation"] = 0.0;
        uc::Texture big = gpu.createTexture(512, 288, DXGI_FORMAT_R8G8B8A8_UNORM);
        uc::Frame frame;
        frame.target = big.target.Get();
        frame.width = 512;
        frame.height = 288;
        frame.budgetSeconds = 0.05;
        REQUIRE(toy.module->render(toy.context, scene, frame) == uc::Drawn::Finished);
        CHECK_FALSE(saysDrawnOn(scene));
    }

    // A picture saved of a world that was drawn on, made afresh and drawn on again shows the
    // new drawing, though both drawings were of as many touches.
    {
        uc::Scene scene = toy.module->defaultScene();
        scene.params["size"] = 0.0;
        scene.params["start"] = 4.0;
        scene.params["running"] = 0.0;
        scene.params["draw"] = 1.0;
        toy.module->tidy(scene);
        scene.params["generation"] = 0.0;
        scene.view = toy.module->openingView(scene);
        const auto touch = [&](double x, double y) {
            uc::Stroke s;
            s.fromX = s.toX = x;
            s.fromY = s.toY = y;
            s.begins = true;
            toy.module->stroke(scene, s);
        };
        touch(-50.0, 20.0);
        const std::vector<uint8_t> first = draw(scene, 0);
        CHECK(draw(scene, uc::Frame::kExportSurface) == first);
        // (Another world in the window, and back: the window's is made afresh, the saved one's
        // is not.)
        uc::Scene elsewhere = scene;
        elsewhere.params["seed"] = 77.0;
        elsewhere.params["start"] = 0.0;
        toy.module->tidy(elsewhere);
        draw(elsewhere, 0);
        touch(60.0, -30.0);
        const std::vector<uint8_t> second = draw(scene, 0);
        CHECK(second != first);
        CHECK(draw(scene, uc::Frame::kExportSurface) == second);
    }

    // Ambient mode is told which scenes have nothing in them until somebody draws.
    {
        uc::Scene scene = toy.module->defaultScene();
        toy.module->tidy(scene);
        CHECK(toy.module->showsByItself(scene));
        scene.params["start"] = 4.0;  // a blank page
        toy.module->tidy(scene);
        CHECK_FALSE(toy.module->showsByItself(scene));
        scene.params["family"] = 2.0;  // an excitable world always starts as soup: with none in it,
        scene.params["density"] = 0.0;
        toy.module->tidy(scene);
        CHECK_FALSE(toy.module->showsByItself(scene));
        scene.params["density"] = 0.1;
        toy.module->tidy(scene);
        CHECK(toy.module->showsByItself(scene));
        scene.params["family"] = 1.0;
        toy.module->tidy(scene);
        CHECK(toy.module->showsByItself(scene));
    }

    // The biggest world, where the brush's sums are largest: quick strokes straight down and
    // slanting, with the finest brush and the broadest.
    {
        const int bigWidth = 2048, bigHeight = 1152;
        uc::Scene scene = toy.module->defaultScene();
        scene.params["size"] = 3.0;
        scene.params["start"] = 4.0;
        scene.params["running"] = 0.0;
        scene.params["draw"] = 1.0;
        toy.module->tidy(scene);
        scene.params["generation"] = 0.0;
        scene.view = toy.module->openingView(scene);
        Setup setup;
        setup.width = bigWidth;
        setup.height = bigHeight;
        setup.start = Start::Nothing;
        std::vector<uint8_t> expected = startOf(setup);
        std::vector<Dab> dabs;
        const auto drawn = [&](double fromX, double fromY, double toX, double toY, int brush) {
            scene.params["brush"] = brush;
            uc::Stroke s;
            s.fromX = fromX;
            s.fromY = fromY;
            s.toX = toX;
            s.toY = toY;
            s.begins = true;
            toy.module->stroke(scene, s);
            dabsFor(fromX + 0.5 * bigWidth, 0.5 * bigHeight - fromY, toX + 0.5 * bigWidth, 0.5 * bigHeight - toY, brush - 1, kAlive,
                    bigWidth, bigHeight, dabs);
        };
        drawn(-300.2, 200.3, -300.2, 140.1, 1);
        drawn(400.6, 100.0, 425.0, 40.0, 1);
        drawn(-700.0, -300.0, -690.0, -364.0, 21);
        drawn(1010.0, 560.0, 1030.0, 590.0, 21);  // (over the world's corner)
        for (const Dab& dab : dabs) paint(expected, bigWidth, bigHeight, dab);
        draw(scene, 0);
        std::vector<float> field;
        REQUIRE(toy.module->renderField(toy.context, scene, bigWidth, bigHeight, field, 1));
        REQUIRE(field.size() == expected.size());
        int differ = 0, alive = 0;
        for (size_t i = 0; i < field.size(); ++i) {
            differ += static_cast<uint8_t>(field[i]) != expected[i] ? 1 : 0;
            alive += expected[i] == kAlive ? 1 : 0;
        }
        CHECK(differ == 0);
        // (The two fine strokes are 61 cells each, and nothing like the thousands a sum that ran
        // out would give; the broad ones are a few thousand between them.)
        CHECK(alive > 2 * 61 + 2000);
        CHECK(alive < 2 * 61 + 9000);
    }
}
