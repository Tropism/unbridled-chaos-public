// The Buddhabrot: the sums, and the picture the graphics card builds up against the same thing
// counted on the processor.
#include "Environment.h"
#include "FieldCheck.h"
#include "Heavy.h"
#include "buddhabrot/Orbits.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <string>
#include <vector>

using namespace uc::modules::buddhabrot;

namespace {

uc::Module* buddhabrotModule(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("buddhabrot");
    REQUIRE(module != nullptr);
    return module;
}

// The share of the places lit that each cell of a grid over the view gets, counted on the
// processor: c picked evenly from the box by a generator of its own, in doubles, every run that
// is of the kind wanted followed from its first place to its last.
std::vector<double> countedShares(const uc::Scene& scene, int across, int down, int longest, int shortest, bool stays, bool upright,
                                  double placesWanted, unsigned seed = 20261228) {
    std::vector<double> counted(static_cast<size_t>(across) * down, 0.0);
    std::mt19937_64 dice(seed);
    std::uniform_real_distribution<double> anywhere(-kBox, kBox), unit(0.0, 1.0);
    double inside = 0.0;
    while (inside < placesWanted) {
        const double cRe = anywhere(dice), cIm = anywhere(dice);
        if (unit(dice) >= shareUsed(cRe, cIm)) continue;
        int places = 0;
        if (inTheBody(cRe, cIm)) {
            places = stays ? longest : 0;
        } else {
            const int flies = lasts(cRe, cIm, longest);
            places = stays ? (flies == 0 ? longest : 0) : (flies >= shortest ? flies : 0);
        }
        if (places == 0) continue;
        double re = cRe, im = cIm;
        for (int n = 0; n < places; ++n) {
            if (n > 0) moved(re, im, cRe, cIm);
            const uc::Point2D at =
                upright ? uc::pixelFromPlane(scene.view, across, down, im, -re) : uc::pixelFromPlane(scene.view, across, down, re, im);
            const int px = static_cast<int>(std::floor(at.x)), py = static_cast<int>(std::floor(at.y));
            if (px < 0 || px >= across || py < 0 || py >= down) continue;
            counted[static_cast<size_t>(py) * across + px] += 1.0;
            inside += 1.0;
        }
    }
    for (double& share : counted) share /= inside;
    return counted;
}

// The card's picture, drawn `finer` times finer and added up into the same grid, as shares.
std::vector<double> cardShares(uc::Module& module, uc::RenderContext& context, const uc::Scene& scene, int across, int down, int finer) {
    std::vector<float> field;
    REQUIRE(module.renderField(context, scene, across * finer, down * finer, field, 1));
    REQUIRE(field.size() == static_cast<size_t>(across * finer) * (down * finer));
    std::vector<double> shares(static_cast<size_t>(across) * down, 0.0);
    double total = 0.0;
    for (int y = 0; y < down * finer; ++y) {
        for (int x = 0; x < across * finer; ++x) {
            const double value = field[static_cast<size_t>(y) * (across * finer) + x];
            shares[static_cast<size_t>(y / finer) * across + x / finer] += value;
            total += value;
        }
    }
    REQUIRE(total > 0.0);
    for (double& share : shares) share /= total;
    return shares;
}

}  // namespace

TEST_CASE("buddhabrot: one go is z squared plus c") {
    double re = 1.0, im = 2.0;
    moved(re, im, 0.5, -0.25);  // (1 + 2i)^2 = -3 + 4i
    CHECK(re == -2.5);
    CHECK(im == 3.75);
    float fRe = 1.0f, fIm = 2.0f;
    moved(fRe, fIm, 0.5f, -0.25f);
    CHECK(fRe == -2.5f);
    CHECK(fIm == 3.75f);
}

TEST_CASE("buddhabrot: how many places a run has before it flies away") {
    // From 1: 1, 2, 5, and then 26, which is further than 10 from the middle. Three places.
    CHECK(lasts(1.0, 0.0, 100) == 3);
    // From 3: 3, then 12.
    CHECK(lasts(3.0, 0.0, 100) == 1);
    // From 0 the run stays at 0; from -2 it goes to 2 and stays; from i it goes round i - 1 and -i.
    CHECK(lasts(0.0, 0.0, 5000) == 0);
    CHECK(lasts(-2.0, 0.0, 5000) == 0);
    CHECK(lasts(0.0, 1.0, 5000) == 0);
    // Just past the cusp at a quarter the run creeps through for a long time, and then flies.
    const int creeps = lasts(0.2501, 0.0, 5000);
    CHECK(creeps > 250);
    CHECK(creeps < 400);
    // A run that has not flown in the goes it is given counts as staying; given more, it is the same run.
    CHECK(lasts(0.2501, 0.0, creeps - 1) == 0);
    CHECK(lasts(0.2501, 0.0, creeps) == creeps);
    CHECK(lasts(0.2501, 0.0, creeps + 1000) == creeps);
    // Single precision gives the same count for runs this short.
    CHECK(lasts(1.0f, 0.0f, 100) == 3);
    CHECK(lasts(0.4f, 0.3f, 100) == lasts(static_cast<double>(0.4f), static_cast<double>(0.3f), 100));
}

TEST_CASE("buddhabrot: a run that has gone further than 2 from the middle never comes back") {
    // Which is why following it out to 10 changes nothing inside: the picture within 2 of the
    // middle is the same however far the runs are followed.
    std::mt19937_64 dice(7);
    std::uniform_real_distribution<double> anywhere(-2.0, 2.0);
    int flew = 0;
    for (int i = 0; i < 20000; ++i) {
        const double cRe = anywhere(dice), cIm = anywhere(dice);
        if (cRe * cRe + cIm * cIm > 4.0) continue;
        double re = cRe, im = cIm, furthest = 0.0;
        bool left = false, back = false;
        for (int n = 0; n < 200 && furthest < 1e6; ++n) {
            const double away = re * re + im * im;
            back = back || (left && away <= 4.0);
            left = left || away > 4.0;
            furthest = std::max(furthest, away);
            moved(re, im, cRe, cIm);
        }
        CHECK_FALSE(back);
        flew += left ? 1 : 0;
    }
    CHECK(flew > 5000);
}

TEST_CASE("buddhabrot: the heart and the round bulb are known without running anything") {
    CHECK(inTheBody(0.0, 0.0));
    CHECK(inTheBody(-1.0, 0.0));
    CHECK(inTheBody(-0.1, 0.6));
    CHECK(inTheBody(0.24, 0.0));
    CHECK_FALSE(inTheBody(0.26, 0.0));    // past the cusp
    CHECK_FALSE(inTheBody(-0.75, 0.1));   // in the notch between the two
    CHECK_FALSE(inTheBody(-1.3, 0.0));    // past the round bulb (the next bulb is not counted)
    CHECK_FALSE(inTheBody(-0.12, 0.75));  // the bulb on top
    // Nothing in them flies away, however long it is given. (A grid over both.)
    int inside = 0;
    for (int y = -70; y <= 70; ++y) {
        for (int x = -130; x <= 40; ++x) {
            const double re = x * 0.01 + 0.0003, im = y * 0.01 + 0.0007;
            if (!inTheBody(re, im)) continue;
            ++inside;
            if (lasts(re, im, 3000) != 0) CHECK_MESSAGE(false, "a run from " << re << ", " << im << " flew away");
        }
    }
    CHECK(inside > 5000);
}

TEST_CASE("buddhabrot: where c is picked from") {
    // All of those within 2 of the middle, none past 3, and smoothly fewer between.
    CHECK(shareUsed(0.0, 0.0) == 1.0);
    CHECK(shareUsed(-2.0, 0.0) == 1.0);
    CHECK(shareUsed(1.2, 1.6) == 1.0);
    CHECK(shareUsed(0.0, 2.5) == doctest::Approx(0.5));
    CHECK(shareUsed(3.0, 0.0) == 0.0);
    CHECK(shareUsed(3.0, 3.0) == 0.0);
    double before = 1.0;
    for (double away = 2.0; away <= 3.0; away += 0.01) {
        const double share = shareUsed(away, 0.0);
        CHECK(share <= before);
        before = share;
    }
    // The Mandelbrot set is well inside: every c further out than 2 flies away before long.
    for (double turn = 0.0; turn < 6.28; turn += 0.01) CHECK(lasts(2.001 * std::cos(turn), 2.001 * std::sin(turn), 100) != 0);
}

TEST_CASE("buddhabrot: the picture the card builds up is the one the processor counts") {
    if (leftToAGraphicsCard()) return;
    // The card keeps a million runs going at once, in floats, each picking its next c by a recipe of
    // its own; here they are run one after another in doubles, c picked by another generator
    // altogether. No two such counts light the same places in the same order, but both fill in
    // the same picture: the share of the light each part of it gets must agree.
    //
    // The card's count is short beside its longest runs (a few dozen goes of each point, where a
    // run may have hundreds of places or thousands): it agrees only because the points start out
    // spread along their runs as they would be found after a long time. Started together from
    // their first places, it would be a picture of how runs begin. (Two mistakes of that kind
    // were made on the way here, and each put the two counts 6% to 37% apart.)
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = buddhabrotModule(registry);
    struct Case {
        const char* name;
        int longest, shortest;
        bool stays, upright;
        double allowed;
    };
    const Case cases[] = {
        {"as it opens", 1000, 20, false, true, 0.04},     {"every run, short ones too", 100, 1, false, true, 0.03},
        {"lying down", 300, 5, false, false, 0.03},       {"long runs only", 2000, 200, false, true, 0.05},
        {"the runs that stay", 300, 1, true, true, 0.07},
    };
    const int across = 64, down = 36;
    for (const Case& c : cases) {
        CAPTURE(c.name);
        uc::Scene scene = module->defaultScene();
        scene.params["longest"] = c.longest;
        scene.params["shortest"] = c.shortest;
        scene.params["runs"] = c.stays ? 1.0 : 0.0;
        scene.params["upright"] = c.upright ? 1.0 : 0.0;
        module->tidy(scene);
        scene.view = module->openingView(scene);
        const std::vector<double> card = cardShares(*module, context, scene, across, down, 4);
        // Counted twice over, with different dice: how far the two counts are from each other
        // is how much of any disagreement is only grain.
        const std::vector<double> once = countedShares(scene, across, down, c.longest, c.shortest, c.stays, c.upright, 5.0e6, 20261228);
        const std::vector<double> again = countedShares(scene, across, down, c.longest, c.shortest, c.stays, c.upright, 5.0e6, 99);
        // And the card's picture counted four times as long: the same picture, since the points
        // start out spread along their runs. (The longer count begins as the shorter one did,
        // so a quarter of it is the same light: the check is that much weaker than it reads.)
        const std::vector<double> longer = cardShares(*module, context, scene, across, down, 8);
        double apart = 0.0, grain = 0.0, cards = 0.0, busiest = 0.0;
        int lit = 0;
        for (size_t i = 0; i < card.size(); ++i) {
            const double counted = 0.5 * (once[i] + again[i]);
            apart += std::fabs(card[i] - counted);
            grain += std::fabs(once[i] - again[i]);
            cards += std::fabs(card[i] - longer[i]);
            busiest = std::max(busiest, counted);
            lit += counted > 0.0 ? 1 : 0;
        }
        MESSAGE(std::string(c.name) << ": the card's shares and the count's are apart by " << apart << " in all (two counts by " << grain
                                    << ", the card counted for longer by " << cards << "); the busiest cell has " << busiest << "; " << lit
                                    << " cells lit");
        CHECK(apart < c.allowed);
        CHECK(apart < grain);
        CHECK(cards < 0.02);
        CHECK(busiest < 0.2);  // it is a picture, not everything in one place
        CHECK(lit > across * down / 20);
    }
}

TEST_CASE("buddhabrot: turned upright it is the same picture, turned") {
    if (leftToAGraphicsCard()) return;
    // The same runs, each place shown a quarter turn round: a square picture of the one is the
    // other's, turned. (All but exactly: a place on the very edge of a pixel may be counted next door.)
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = buddhabrotModule(registry);
    const int side = 128;
    uc::Scene standing = module->defaultScene(), lying = standing;
    standing.params["upright"] = 1.0;
    standing.view = {0.0, 0.5, 3.2};
    lying.params["upright"] = 0.0;
    lying.view = {-0.5, 0.0, 3.2};
    std::vector<float> a, b;
    REQUIRE(module->renderField(context, standing, side, side, a, 1));
    REQUIRE(module->renderField(context, lying, side, side, b, 1));
    double total = 0.0, apart = 0.0;
    for (int row = 0; row < side; ++row) {
        for (int column = 0; column < side; ++column) {
            const double one = a[static_cast<size_t>(row) * side + column];
            const double other = b[static_cast<size_t>(side - 1 - column) * side + row];
            total += one;
            apart += std::fabs(one - other);
        }
    }
    REQUIRE(total > 0.0);
    MESSAGE("turned: apart by " << apart / total << " of the whole");
    CHECK(apart / total < 0.005);
}

TEST_CASE("buddhabrot: built up in strips over many short frames, it is the picture built up in one go") {
    if (leftToAGraphicsCard()) return;
    // On slow graphics a go of the rule is too much to send at once (Windows stops a driver that
    // one lot of drawing keeps busy for two seconds), so it is done in strips, and a window's
    // frame leaves it part-way to be carried on by the next. Made out to be a hundred times
    // slower than they are, these graphics do it that way: the picture must be the very same.
    const int width = 160, height = 120;
    struct Built {
        std::vector<uint8_t> pixels;
        std::vector<float> field;
        int calls = 0;
        bool software = false;
    };
    const auto build = [&](const wchar_t* pretend, double budget) {
        Built built;
        Environment as(L"UC_PRETEND", pretend);
        Graphics graphics;
        uc::RenderContext context{graphics.gpu, graphics.shaders};
        uc::ModuleRegistry registry;
        uc::Module* module = buddhabrotModule(registry);
        uc::Scene scene = module->defaultScene();
        scene.params["longest"] = 2000.0;
        scene.params["shortest"] = 100.0;
        uc::Texture target = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
        REQUIRE(static_cast<bool>(target));
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        frame.budgetSeconds = budget;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        const auto began = std::chrono::steady_clock::now();
        while (drawn == uc::Drawn::Unfinished && std::chrono::steady_clock::now() - began < std::chrono::seconds(300)) {
            drawn = module->render(context, scene, frame);
            ++built.calls;
        }
        REQUIRE(drawn == uc::Drawn::Finished);
        REQUIRE(graphics.gpu.read(target, built.pixels));
        // (And a picture going to a file, which is finished in the call that begins it.)
        REQUIRE(module->renderField(context, scene, width, height, built.field, 1));
        built.software = graphics.gpu.software();
        return built;
    };
    const Built whole = build(nullptr, 1.0);
    const Built strips = build(L"slow-graphics", 0.001);
    MESSAGE("in one go: " << whole.calls << " calls; in strips: " << strips.calls);
    REQUIRE(whole.pixels.size() == strips.pixels.size());
    REQUIRE(whole.field.size() == strips.field.size());
    size_t differing = 0, fieldDiffering = 0;
    double total = 0.0;
    for (size_t i = 0; i < whole.pixels.size(); ++i) differing += whole.pixels[i] != strips.pixels[i];
    for (size_t i = 0; i < whole.field.size(); ++i) {
        fieldDiffering += whole.field[i] != strips.field[i];
        total += whole.field[i];
    }
    CHECK(total > 0.0);
    CHECK(differing == 0);
    CHECK(fieldDiffering == 0);
    // It really was done in strips left part-way, or this proved nothing: a call that leaves no
    // go part-way finishes one go at the least, and there are fewer than twenty goes in this
    // picture (four before the counting, thirteen counted). (Windows' software graphics are
    // never sent less at a time: nothing watches how long they take.)
    if (!strips.software) CHECK(strips.calls > 100);
}

TEST_CASE("buddhabrot: the module's settings and its views") {
    uc::ModuleRegistry registry;
    uc::Module* module = buddhabrotModule(registry);
    CHECK(module->smoothsItself());
    CHECK_FALSE(module->coloursInBands());
    uc::Scene scene = module->defaultScene();
    CHECK(module->viewKind(scene) == uc::ViewKind::Plane);
    CHECK(module->note(scene) == "buddhabrot");

    // Standing up, the opening view holds the set's long axis (-2 to a half) up the picture;
    // lying down, across it.
    const uc::View2D standing = module->openingView(scene);
    CHECK(standing.y + standing.height * 0.5 > 2.0);
    CHECK(standing.y - standing.height * 0.5 < -0.5);
    uc::Scene lying = scene;
    lying.params["upright"] = 0.0;
    const uc::View2D flat = module->openingView(lying);
    CHECK(flat.x - flat.height * 0.5 * 16.0 / 9.0 < -2.0);
    CHECK(flat.x + flat.height * 0.5 * 16.0 / 9.0 > 0.5);
    // Turning it is another picture, as far as the view goes; nothing else is.
    CHECK_FALSE(module->samePicture(scene, lying));
    uc::Scene other = scene;
    other.params["longest"] = 50.0;
    other.params["runs"] = 1.0;
    other.params["brightness"] = 3.0;
    other.params["colourBy"] = 1.0;
    CHECK(module->samePicture(scene, other));
    CHECK(module->note(other) == "anti-buddhabrot");

    // No run can be asked to be shorter than the shortest and longer than the longest.
    uc::Scene odd = scene;
    odd.params["longest"] = 30.0;
    odd.params["shortest"] = 500.0;
    module->tidy(odd);
    CHECK(odd.param("longest", 0.0) == 30.0);
    CHECK(odd.param("shortest", 0.0) == 30.0);
    // (A scene that was never tidied, with nonsense in it: still no shortest past the longest.)
    uc::Scene nonsense = scene;
    nonsense.params["longest"] = 12.0;
    nonsense.params["shortest"] = std::nan("");
    CHECK(module->readout(nonsense).lines.at(0) == "Runs that fly away after 12 to 12 goes.");
    odd.params["longest"] = 1e9;
    odd.params["shortest"] = -4.0;
    module->tidy(odd);
    CHECK(odd.param("longest", 0.0) == kLongest);
    CHECK(odd.param("shortest", 0.0) == 1.0);

    // The panel says which runs are shown.
    CHECK(module->readout(scene).lines.at(0) == "Runs that fly away after 20 to 1,000 goes.");
    uc::Scene every = scene;
    every.params["shortest"] = 1.0;
    CHECK(module->readout(every).lines.at(0) == "Runs that fly away within 1,000 goes.");
    CHECK(module->readout(other).lines.at(0) == "Runs that have not flown away after 50 goes, followed that far.");

    // A taller picture has finer pixels, so it cannot be zoomed as far.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    CHECK(module->shortestView(context, scene, 1440) > 0.0);
    CHECK(module->shortestView(context, scene, 1440) < standing.height / 10.0);
    CHECK(module->shortestView(context, scene, 4961) > module->shortestView(context, scene, 1440) * 3.0);
}
