// Lyapunov fractals: the exponent's sum, checked against values worked out by hand and against
// what the exponent means (how fast two runs close together pull together or fly apart), and the
// picture the graphics card draws against the same sum on the processor.
#include "FieldCheck.h"
#include "lyapunov/Exponent.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace uc::modules::lyapunov;

namespace {

uc::Module* lyapunovModule(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("lyapunov");
    REQUIRE(module != nullptr);
    return module;
}

Sequence made(const char* letters) {
    Sequence sequence;
    REQUIRE(sequenceFrom(letters, sequence));
    return sequence;
}

// A scene whose sequence is these letters, by way of the made-up sequence's hidden settings.
uc::Scene sceneOf(uc::Module& module, const char* letters) {
    const Sequence sequence = made(letters);
    uc::Scene scene = module.defaultScene();
    scene.params["sequence"] = 1e9;  // past the named ones: the made-up sequence
    scene.params["length"] = sequence.length;
    scene.params["pattern"] = sequence.pattern;
    module.tidy(scene);
    return scene;
}

// How fast two runs a hair apart close up or part, measured directly: the logarithm of how much
// their difference has grown, for each go. It is what the exponent is the name for.
double byDifference(const Sequence& sequence, double a, double b, int warm, int goes) {
    double x = kStart;
    int letter = 0;
    const auto go = [&](double& value, int which) {
        const double r = (sequence.pattern >> which) & 1u ? b : a;
        value = r * value * (1.0 - value);
    };
    for (int i = 0; i < warm; ++i) {
        go(x, letter);
        letter = letter + 1 == sequence.length ? 0 : letter + 1;
    }
    const double gap = 1e-9;
    double other = x + gap;
    for (int i = 0; i < goes; ++i) {
        go(x, letter);
        go(other, letter);
        letter = letter + 1 == sequence.length ? 0 : letter + 1;
    }
    return std::log(std::fabs(other - x) / gap) / goes;
}

}  // namespace

TEST_CASE("lyapunov: sequences of letters") {
    const Sequence ab = made("AB");
    CHECK(ab.length == 2);
    CHECK(ab.pattern == 0b10u);
    CHECK(lettersOf(ab) == "AB");
    CHECK(lettersOf(made("BBBBBBAAAAAA")) == "BBBBBBAAAAAA");
    CHECK(made("AABAB").pattern == 0b10100u);
    Sequence sequence;
    CHECK_FALSE(sequenceFrom("", sequence));
    CHECK_FALSE(sequenceFrom("ABC", sequence));
    CHECK_FALSE(sequenceFrom("ab", sequence));
    CHECK_FALSE(sequenceFrom(std::string(kLongest + 1, 'A'), sequence));
    CHECK(sequenceFrom(std::string(kLongest, 'B'), sequence));
    CHECK(sequence.pattern == 0xffffu);
    // Whatever is asked for, a sequence comes out.
    CHECK(usable(0, 5.0).length == 1);
    CHECK(usable(99, 5.0).length == kLongest);
    CHECK(usable(3, 5.0).pattern == 5u);
    CHECK(usable(3, 8.0).pattern == 0u);  // more letters than it has
    CHECK(usable(3, -1.0).pattern == 0u);
    CHECK(usable(3, std::nan("")).pattern == 0u);
}

TEST_CASE("lyapunov: with both numbers the same it is the logistic map, whose exponent is known") {
    // Where the logistic map settles on one value, 1 - 1/r, each go multiplies a small difference
    // by r (1 - 2x) there, which is 2 - r: the exponent is the logarithm of its size.
    for (const char* letters : {"A", "AB", "AABAB", "BBBBBBAAAAAA"}) {
        CAPTURE(letters);
        const Sequence sequence = made(letters);
        CHECK(exponentAt(sequence, 2.5, 2.5, 2000, 2000).exponent == doctest::Approx(std::log(0.5)));
        CHECK(exponentAt(sequence, 1.5, 1.5, 2000, 2000).exponent == doctest::Approx(std::log(0.5)));
        CHECK(exponentAt(sequence, 2.9, 2.9, 4000, 2000).exponent == doctest::Approx(std::log(0.9)));
        // On a cycle of two, two goes multiply it by 4 + 2r - r^2.
        CHECK(exponentAt(sequence, 3.2, 3.2, 2000, 2000).exponent == doctest::Approx(0.5 * std::log(0.16)));
        // At 2 the settled value is the top of the hump, where a small difference is wiped out
        // altogether: the exponent is as far below 0 as is counted.
        CHECK(exponentAt(sequence, 2.0, 2.0, 100, 100).exponent == doctest::Approx(std::log(kLeast)));
        // Chaos: at 3.9 the exponent is known to be a little under a half.
        CHECK(exponentAt(sequence, 3.9, 3.9, 5000, 200000).exponent == doctest::Approx(0.4945).epsilon(0.02));
        // Past 4 the runs fly away.
        CHECK(exponentAt(sequence, 4.2, 4.2, 100, 100).away);
        CHECK_FALSE(exponentAt(sequence, 3.99, 3.99, 100, 100).away);
    }
}

TEST_CASE("lyapunov: the exponent is how fast two runs a hair apart close up or part") {
    struct Case {
        const char* letters;
        double a, b;
    };
    // Order, of several kinds, in several sequences.
    const Case cases[] = {{"AB", 3.2, 2.7}, {"AB", 2.4, 3.6},   {"AAB", 3.3, 2.2},          {"AABAB", 2.6, 3.4},
                          {"AB", 1.2, 3.9}, {"AABB", 3.1, 3.3}, {"BBBBBBAAAAAA", 3.5, 2.8}, {"AB", 1.8, 3.4}};
    for (const Case& c : cases) {
        CAPTURE(c.letters);
        CAPTURE(c.a);
        CAPTURE(c.b);
        const Sequence sequence = made(c.letters);
        const Measured measured = exponentAt(sequence, c.a, c.b, 6000, 6000);
        REQUIRE_FALSE(measured.away);
        REQUIRE(measured.exponent < -0.02);
        // (Over a whole number of times round the sequence, and round the cycle the run has
        // settled into, which is as long as the sequence or two or four times that: part of
        // a cycle stretches more or less than the whole. And few enough goes that the
        // difference has not shrunk past what a double can hold.)
        const int most = static_cast<int>(8.0 / -measured.exponent);
        const int round = most >= 4 * sequence.length ? 4 * sequence.length : sequence.length;
        const int goes = round * std::max(1, most / round);
        const double direct = byDifference(sequence, c.a, c.b, 6000, goes);
        CHECK(std::fabs(direct - measured.exponent) < 0.01 * -measured.exponent);
    }
    // Chaos: the difference grows. (Over a short stretch, and averaged over many, since no two
    // stretches of a chaotic run stretch alike.)
    const Sequence ab = made("AB");
    const Measured chaos = exponentAt(ab, 3.7, 3.9, 5000, 200000);
    REQUIRE(chaos.exponent > 0.1);
    double total = 0.0;
    for (int i = 0; i < 400; ++i) total += byDifference(ab, 3.7, 3.9, 5000 + 2 * i * 37, 20);
    CHECK(std::fabs(total / 400 - chaos.exponent) < 0.05 * chaos.exponent);
}

TEST_CASE("lyapunov: the order of the letters matters, and where a sequence starts does not") {
    // A, B, A, B... from the far past is the same run as B, A, B, A...: the same exponent.
    for (const double a : {2.4, 3.2, 3.6}) {
        const double b = 6.3 - a;
        CAPTURE(a);
        CHECK(exponentAt(made("AB"), a, b, 6000, 6000).exponent ==
              doctest::Approx(exponentAt(made("BA"), a, b, 6000, 6000).exponent).epsilon(0.01));
        CHECK(exponentAt(made("AAB"), a, b, 6000, 6000).exponent ==
              doctest::Approx(exponentAt(made("ABA"), a, b, 6000, 6000).exponent).epsilon(0.01));
    }
    // Swapping the letters is swapping the numbers, exactly.
    CHECK(exponentAt(made("AAB"), 3.3, 2.2, 500, 500).exponent == exponentAt(made("BBA"), 2.2, 3.3, 500, 500).exponent);
    // A go's number is the letter's whose turn it is, the first letter's first, and the stretch
    // counted is the one at where the run is before it moves. One go, then two, from 0.3:
    const double a = 3.3, b = 2.2, x1 = a * 0.3 * 0.7;
    CHECK(exponentAt(made("AB"), a, b, 0, 1, 0.3).exponent == doctest::Approx(std::log(a * 0.4)));
    CHECK(exponentAt(made("BA"), a, b, 0, 1, 0.3).exponent == doctest::Approx(std::log(b * 0.4)));
    CHECK(exponentAt(made("AB"), a, b, 0, 2, 0.3).exponent ==
          doctest::Approx(0.5 * (std::log(a * 0.4) + std::log(std::fabs(b * (1.0 - 2.0 * x1))))));
    // A sequence of one letter never looks at the other number.
    CHECK(exponentAt(made("A"), 3.2, 1.7, 500, 500).exponent == exponentAt(made("AB"), 3.2, 3.2, 500, 500).exponent);
    CHECK(exponentAt(made("B"), 1.7, 3.2, 500, 500).exponent == exponentAt(made("AB"), 3.2, 3.2, 500, 500).exponent);
    // But AAB is not ABB.
    CHECK(std::fabs(exponentAt(made("AAB"), 3.3, 2.2, 6000, 6000).exponent - exponentAt(made("ABB"), 3.3, 2.2, 6000, 6000).exponent) > 0.1);
}

TEST_CASE("lyapunov: some pairs can settle two ways, and the start picks one") {
    // With a = 3.132 and b = 3.1 taken in turn there are two cycles a run can settle into (the
    // high value landing on the a go, or on the b go), and they are not equally firm. Which a run
    // gets depends on where it starts: the picture starts every run at a half, and shows that one.
    const Sequence ab = made("AB");
    const double fromHalf = exponentAt(ab, 3.132, 3.1, 20000, 20000).exponent;
    const double fromElsewhere = exponentAt(ab, 3.132, 3.1, 20000, 20000, 0.8).exponent;
    CHECK(fromHalf == doctest::Approx(-0.5207).epsilon(0.01));
    CHECK(fromElsewhere == doctest::Approx(-0.1384).epsilon(0.01));
    // Both are settled, not on their way: twice as long gives the same.
    CHECK(exponentAt(ab, 3.132, 3.1, 40000, 40000).exponent == doctest::Approx(fromHalf).epsilon(0.001));
    CHECK(exponentAt(ab, 3.132, 3.1, 40000, 40000, 0.8).exponent == doctest::Approx(fromElsewhere).epsilon(0.001));
    // With the two numbers equal there is one cycle, gone round one way or the other: one exponent.
    CHECK(exponentAt(ab, 3.1, 3.1, 20000, 20000).exponent == doctest::Approx(exponentAt(ab, 3.1, 3.1, 20000, 20000, 0.8).exponent));
}

TEST_CASE("lyapunov: the picture's number holds the exponent") {
    double exponent = 0.0;
    CHECK(fieldValue({true, 0.3}) < 0.0);
    CHECK_FALSE(exponentOf(fieldValue({true, 0.3}), exponent));
    for (const double value : {-2.4, -2.0, -0.31, -0.0004, 0.0, 0.0004, 0.31, 0.69}) {
        REQUIRE(exponentOf(fieldValue({false, value}), exponent));
        CHECK(exponent == doctest::Approx(value));
        CHECK((fieldValue({false, value}) >= kGroup) == (value >= 0.0));  // order below the group's size, chaos above
    }
    // The very large are shown as large, and stay in their group.
    CHECK(fieldValue({false, -25.0}) < kGroup);
    CHECK(fieldValue({false, -25.0}) == doctest::Approx(kMostSize * kPerUnit));
    CHECK(fieldValue({false, 25.0}) < 2.0 * kGroup);
    // Order's colours stop at the palette's black: the fastest-settling threads are not carried
    // on round it into the colours that mean chaos. (Order goes the square root of its number,
    // times the density, round the palette; chaos starts 0.36 of the way round.)
    const double furthestOrder = std::sqrt(kMostSize * kPerUnit) * 0.0136;
    CHECK(furthestOrder == doctest::Approx(0.8575 - 0.6425).epsilon(0.01));  // amber to black in "Deep blue to amber"
    CHECK(furthestOrder < 0.36);
}

TEST_CASE("lyapunov: the picture the card draws is the one the processor works out") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = lyapunovModule(registry);
    struct Case {
        const char* letters;
        uc::View2D view;
        double steadyShare;
    };
    const Case cases[] = {
        {"AB", {2.2, 3.0, 2.3}, 0.5},  // as it opens
        {"AB", {1.0, 1.0, 6.4}, 0.4},  // all of it, below zero too
        {"AABAB", {2.2, 3.0, 2.3}, 0.4}, {"BBBBBBAAAAAA", {3.25, 2.95, 0.9}, 0.3}, {"AAB", {3.4, 3.4, 0.5}, 0.2},
    };
    // Roundings grow along a chaotic run, the card's and the processor's alike: a pixel counts
    // as steady only where a nudge far larger than one rounding leaves the answer alone, which
    // is where the rule settles. Two hundredths of the exponent is allowed.
    const double grain = 2.0 * kSingleGrain;
    const float allowed = static_cast<float>(0.02 * kPerUnit);
    for (const Case& c : cases) {
        CAPTURE(c.letters);
        uc::Scene scene = sceneOf(*module, c.letters);
        scene.view = c.view;
        const Agreement a = compareField(*module, context, scene, 160, 90, grain, allowed);
        CHECK(a.steady > a.pixels * c.steadyShare);
        CHECK(a.different <= a.steady / 5000);
        CHECK(a.undecided <= 1);  // (right at the edge of where the runs fly away, the last digit decides)
        CHECK(a.inside < a.steady);
        // The rough picture shown while the view moves holds the same values, block by block.
        const Agreement rough = compareField(*module, context, scene, 160, 90, grain, allowed, 4);
        CHECK(rough.different <= rough.steady / 5000);
    }
}

TEST_CASE("lyapunov: every go measured is counted, however many there are") {
    // The card takes one logarithm for every four goes. Whatever is left over at the end, and
    // wherever the count of four stands when the measuring starts, no go is dropped or counted
    // twice: with so few goes, one would show. (A calm piece of the picture, held closely.)
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = lyapunovModule(registry);
    uc::Scene scene = sceneOf(*module, "AAB");
    scene.view = {2.5, 2.5, 0.5};
    for (const int goes : {50, 51, 53, 202, 206, 210}) {  // (202 goes are given 101 to settle: 206, 103; 210, 105)
        CAPTURE(goes);
        scene.params["goes"] = goes;
        const Agreement a = compareField(*module, context, scene, 160, 90, 2.0 * kSingleGrain, static_cast<float>(0.0005 * kPerUnit));
        CHECK(a.steady > a.pixels * 0.9);
        CHECK(a.different == 0);
    }
}

TEST_CASE("lyapunov: in chaos the card and the processor agree on the whole, if not point for point") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = lyapunovModule(registry);
    const int width = 160, height = 90;
    for (const char* letters : {"AB", "AABAB"}) {
        CAPTURE(letters);
        uc::Scene scene = sceneOf(*module, letters);
        scene.view = {3.75, 3.75, 0.45};  // the corner where most is chaos
        scene.params["goes"] = 2000.0;
        std::vector<float> field;
        REQUIRE(module->renderField(context, scene, width, height, field, 1));
        int chaosOnCard = 0, chaosOnProcessor = 0, awayOnCard = 0, awayOnProcessor = 0, signsApart = 0;
        double totalOnCard = 0.0, totalOnProcessor = 0.0;
        for (int py = 0; py < height; ++py) {
            for (int px = 0; px < width; ++px) {
                const uc::Point2D p = uc::planeFromPixel(scene.view, width, height, px + 0.5, py + 0.5);
                double expected = 0.0;
                REQUIRE(module->evaluate(scene, p.x, p.y, expected));
                const double got = field[static_cast<size_t>(py) * width + px];
                double onCard = 0.0, onProcessor = 0.0;
                const bool cardHas = exponentOf(got, onCard), processorHas = exponentOf(expected, onProcessor);
                awayOnCard += cardHas ? 0 : 1;
                awayOnProcessor += processorHas ? 0 : 1;
                if (!cardHas || !processorHas) continue;
                chaosOnCard += onCard > 0.0 ? 1 : 0;
                chaosOnProcessor += onProcessor > 0.0 ? 1 : 0;
                signsApart += (onCard > 0.0) != (onProcessor > 0.0) ? 1 : 0;
                totalOnCard += onCard;
                totalOnProcessor += onProcessor;
            }
        }
        const int pixels = width * height;
        CAPTURE(chaosOnCard);
        CAPTURE(chaosOnProcessor);
        CAPTURE(signsApart);
        CHECK(chaosOnProcessor > pixels / 4);
        CHECK(awayOnProcessor > pixels / 20);  // (the view runs past 4, where the runs fly away)
        CHECK(std::abs(awayOnCard - awayOnProcessor) <= pixels / 500);
        CHECK(std::abs(chaosOnCard - chaosOnProcessor) <= pixels / 100);
        CHECK(signsApart <= pixels / 50);
        CHECK(totalOnCard / pixels == doctest::Approx(totalOnProcessor / pixels).epsilon(0.02));
    }
}

TEST_CASE("lyapunov: close views are worked out in double precision") {
    Graphics graphics;  // (graphics without double precision leave these sums to the processor: the same test holds)
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = lyapunovModule(registry);
    uc::Scene scene = sceneOf(*module, "AB");
    // In a patch of order, with pixels of a few thousand millionths: single precision cannot
    // tell one pixel's numbers from the next's there.
    scene.view = {3.3, 3.3, 4e-7};
    scene.params["goes"] = 600.0;
    const Agreement a = compareField(*module, context, scene, 160, 90, 1e-13, static_cast<float>(0.02 * kPerUnit));
    CHECK(a.steady > a.pixels * 0.9);
    CHECK(a.different == 0);
    // And a lopsided sequence, where the two numbers are far apart.
    uc::Scene lopsided = sceneOf(*module, "AABAB");
    lopsided.view = {2.6, 3.4, 4e-7};
    lopsided.params["goes"] = 600.0;
    const Agreement other = compareField(*module, context, lopsided, 160, 90, 1e-13, static_cast<float>(0.02 * kPerUnit));
    CHECK(other.steady > other.pixels * 0.9);
    CHECK(other.different == 0);
    // The picture is not one flat value: neighbouring pixels differ, as they could not in single precision.
    std::vector<float> field;
    REQUIRE(module->renderField(context, scene, 160, 90, field, 1));
    std::set<float> values(field.begin(), field.end());
    // (Single precision has three numbers at most across this picture, and three up it.)
    CHECK(values.size() > 20);
}

TEST_CASE("lyapunov: AB seen in a mirror is BA") {
    // Swapping the letters swaps the numbers: BA's picture is AB's turned over about the line
    // where the two numbers are equal, to the last digit. (It holds the card's two numbers and
    // two letters to each other. Which is which, and the order the letters are taken in, are
    // held by the comparison with the processor's sum, whose own are checked go by go.)
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = lyapunovModule(registry);
    const int side = 96;
    for (const auto& pair : {std::pair<const char*, const char*>{"AB", "BA"}, {"AAB", "BBA"}, {"AABAB", "BBABA"}}) {
        CAPTURE(pair.first);
        uc::Scene one = sceneOf(*module, pair.first), other = sceneOf(*module, pair.second);
        one.view = other.view = {3.0, 3.0, 2.4};
        std::vector<float> a, b;
        REQUIRE(module->renderField(context, one, side, side, a, 1));
        REQUIRE(module->renderField(context, other, side, side, b, 1));
        int apart = 0, lopsided = 0;
        for (int py = 0; py < side; ++py) {
            for (int px = 0; px < side; ++px) {
                // (Across is up in the mirror: the pixel at (px, py) is the one at (side - 1 - py, side - 1 - px).)
                const float here = a[static_cast<size_t>(py) * side + px];
                apart += here != b[static_cast<size_t>(side - 1 - px) * side + (side - 1 - py)] ? 1 : 0;
                lopsided += here != a[static_cast<size_t>(side - 1 - px) * side + (side - 1 - py)] ? 1 : 0;
            }
        }
        CHECK(apart == 0);
        // ...and a sequence with more of one letter than the other is not its own mirror image.
        if (std::string(pair.first) != "AB") CHECK(lopsided > side * side / 4);
    }
}

TEST_CASE("lyapunov: settings, views and what the panel says") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = lyapunovModule(registry);
    const uc::Scene scene = module->defaultScene();
    CHECK(scene.param("sequence", -1.0) == 0.0);
    CHECK(module->note(scene) == "lyapunov");
    CHECK_FALSE(module->coloursInBands());
    CHECK(module->openingView(scene) == scene.view);
    CHECK(module->viewKind(scene) == uc::ViewKind::Plane);
    const uc::Readout readout = module->readout(scene);
    REQUIRE(readout.lines.size() == 2);
    CHECK(readout.lines[0].find("Sequence AB:") == 0);

    // The goes: automatic rises with depth; a number asked for is used.
    const double atOpening = module->effective(scene, "goes");
    CHECK(atOpening == 600.0);
    uc::Scene deep = scene;
    deep.view.height = scene.view.height / 1024.0;
    CHECK(module->effective(deep, "goes") == 3600.0);
    deep.view.height = 1e-9;
    CHECK(module->effective(deep, "goes") > 9000.0);
    CHECK(module->effective(deep, "goes") <= 12000.0);
    deep.params["goes"] = 250.0;
    CHECK(module->effective(deep, "goes") == 250.0);
    deep.params["goes"] = 1e9;
    CHECK(module->effective(deep, "goes") == 50000.0);

    // Each named sequence, and what it opens on.
    const uc::ParamSpec* sequence = nullptr;
    for (const uc::ParamSpec& spec : module->params())
        if (spec.id == "sequence") sequence = &spec;
    REQUIRE(sequence != nullptr);
    CHECK(sequence->resetsView);
    REQUIRE(sequence->choices.size() >= 5);
    std::set<std::string> seen;
    for (size_t i = 0; i + 1 < sequence->choices.size(); ++i) {
        uc::Scene named = scene;
        named.params["sequence"] = static_cast<double>(i);
        module->tidy(named);
        const std::string line = module->readout(named).lines[0];
        const std::string letters = line.substr(9, line.find(':') - 9);
        CAPTURE(letters);
        CHECK(sequence->choices[i].find(letters) == 0);  // the choice is called by its letters
        CHECK(seen.insert(letters).second);
        CHECK(module->samePicture(named, scene) == (i == 0));
        // The piece it opens on has something of both order and chaos in it.
        named.view = module->openingView(named);
        std::vector<float> field;
        REQUIRE(module->renderField(context, named, 96, 54, field, 1));
        int order = 0, chaos = 0;
        for (const float value : field) {
            order += value >= 0.0f && value < kGroup ? 1 : 0;
            chaos += value >= kGroup ? 1 : 0;
        }
        CHECK(order > 96 * 54 / 5);
        CHECK(chaos > 96 * 54 / 40);
    }

    // "Another sequence" makes one up: two to twelve letters, some of each, a new one each press.
    uc::Scene pressed = scene;
    std::set<std::string> madeUp;
    for (int i = 0; i < 40; ++i) {
        module->pressed(pressed, "surprise");
        CHECK(pressed.param("sequence", 0.0) == static_cast<double>(sequence->choices.size() - 1));
        const std::string line = module->readout(pressed).lines[0];
        const std::string letters = line.substr(9, line.find(':') - 9);
        CAPTURE(letters);
        CHECK(letters.size() >= 2);
        CHECK(letters.size() <= 12);
        CHECK(letters.find('A') != std::string::npos);
        CHECK(letters.find('B') != std::string::npos);
        CHECK(letters.find_first_not_of("AB") == std::string::npos);
        madeUp.insert(letters);
        if (letters != "AB") CHECK_FALSE(module->samePicture(pressed, scene));
    }
    CHECK(madeUp.size() > 30);
    // The made-up sequence does nothing while a named one is chosen.
    uc::Scene back = pressed;
    back.params["sequence"] = 0.0;
    CHECK(module->samePicture(back, scene));

    // A scene file can say anything.
    uc::Scene odd = scene;
    odd.params["sequence"] = 99.0;
    odd.params["length"] = 40.0;
    odd.params["pattern"] = -3.0;
    module->tidy(odd);
    CHECK(odd.param("length", 0.0) == kLongest);
    CHECK(odd.param("pattern", -1.0) == 0.0);
    double value = 0.0;
    CHECK(module->evaluate(odd, 2.5, 2.5, value));
    CHECK(value == doctest::Approx(-std::log(0.5) * kPerUnit));

    // How close a view may go: a pixel of a millionth of a millionth.
    CHECK(module->shortestView(context, scene, 1440) == doctest::Approx(1.44e-9));
}
