// A tree to bend: the sums of a tree that forks the same way at every fork, the module's
// handles and buttons, and what the graphics card makes of the tree's lines.
#include "FieldCheck.h"
#include "core/Image.h"
#include "tree/Tree.h"

#include <cmath>
#include <set>
#include <string>
#include <utility>

using namespace uc::modules::tree;

namespace {

uc::Module* theModule(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("tree");
    REQUIRE(module != nullptr);
    return module;
}

Shape of(std::initializer_list<Branch> branches) {
    Shape shape;
    shape.count = 0;
    for (const Branch& b : branches) shape.branches[shape.count++] = b;
    return shape;
}

void put(uc::Scene& scene, const Shape& shape) {
    scene.params["count"] = shape.count;
    for (int i = 0; i < shape.count; ++i) {
        const std::string id = std::string("b") + static_cast<char>('0' + i);
        scene.params[id + "x"] = shape.branches[i].x;
        scene.params[id + "y"] = shape.branches[i].y;
    }
}

// A line as four whole numbers, to the nearest millionth: for telling whether two are the same.
using Spot = std::pair<std::pair<long long, long long>, std::pair<long long, long long>>;
Spot spot(double ax, double ay, double bx, double by) {
    return {{std::llround(ax * 1e6), std::llround(ay * 1e6)}, {std::llround(bx * 1e6), std::llround(by * 1e6)}};
}

uc::Image pictured(Graphics& graphics, uc::Module& module, const uc::Scene& scene, int width, int height, int surface = 0) {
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
    frame.surface = surface;
    REQUIRE(module.render(context, scene, frame) == uc::Drawn::Finished);
    REQUIRE(graphics.gpu.read(target, image.rgba));
    return image;
}

// A pixel's green as light (what the card added up, before it was stored as a colour).
double lightAt(const uc::Image& image, int x, int y) {
    const size_t at = (static_cast<size_t>(y) * static_cast<size_t>(image.width) + static_cast<size_t>(x)) * 4 + 1;
    return std::pow(image.rgba[at] / 255.0, 2.2);
}

// How much of each pixel a tree's lines cover, worked out here: the sums of Kit's lines.hlsl
// and lines_resolve.hlsl again, on the processor.
std::vector<double> coverOf(const std::vector<Line>& lines, size_t shown, const uc::View2D& view, int width, int height, double thickness,
                            double brightness) {
    const double perUnit = height / view.height;
    std::vector<double> cover(static_cast<size_t>(width) * static_cast<size_t>(height), 0.0);
    for (size_t i = 0; i < shown && i < lines.size(); ++i) {
        const Line& line = lines[i];
        // In pixels from the picture's top left corner.
        const double ax = (line.fromX - view.x) * perUnit + 0.5 * width, ay = 0.5 * height - (line.fromY - view.y) * perUnit;
        const double bx = (line.toX - view.x) * perUnit + 0.5 * width, by = 0.5 * height - (line.toY - view.y) * perUnit;
        const double half = kTrunkHalfWidth * line.scale * thickness * perUnit;
        const double span = std::hypot(bx - ax, by - ay);
        const double fx = span > 1e-6 ? (bx - ax) / span : 1.0, fy = span > 1e-6 ? (by - ay) / span : 0.0;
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

TEST_CASE("tree: a fork, and the forks on it, worked out by hand") {
    // Two branches square to the trunk, each half as long: the first fork is a T, and each arm
    // of the T has a T of its own at its end, half the size and turned as the arm is.
    const Shape tee = twoAlike(0.5, 90.0);
    CHECK(tee.branches[0].x == doctest::Approx(-0.5));
    CHECK(tee.branches[0].y == doctest::Approx(1.0));
    CHECK(tee.branches[1].x == doctest::Approx(0.5));
    const std::vector<Line> lines = grown(tee, 2);
    REQUIRE(lines.size() == 7);
    struct Expected {
        double fromX, fromY, toX, toY;
        int depth;
        double scale, heading;
    };
    const Expected expected[7] = {
        {0.0, 0.0, 0.0, 1.0, 0, 1.0, 90.0},       // the trunk
        {0.0, 1.0, -0.5, 1.0, 1, 0.5, 180.0},     // its left branch, pointing west
        {0.0, 1.0, 0.5, 1.0, 1, 0.5, 0.0},        // its right branch, pointing east
        {-0.5, 1.0, -0.5, 0.75, 2, 0.25, 270.0},  // left of west is south
        {-0.5, 1.0, -0.5, 1.25, 2, 0.25, 90.0},   // right of west is north
        {0.5, 1.0, 0.5, 1.25, 2, 0.25, 90.0},     // left of east is north
        {0.5, 1.0, 0.5, 0.75, 2, 0.25, 270.0},    // right of east is south
    };
    for (int i = 0; i < 7; ++i) {
        CAPTURE(i);
        CHECK(lines[i].fromX == doctest::Approx(expected[i].fromX));
        CHECK(lines[i].fromY == doctest::Approx(expected[i].fromY));
        CHECK(lines[i].toX == doctest::Approx(expected[i].toX));
        CHECK(lines[i].toY == doctest::Approx(expected[i].toY));
        CHECK(lines[i].depth == expected[i].depth);
        CHECK(lines[i].scale == doctest::Approx(expected[i].scale));
        CHECK(std::fabs(std::remainder(lines[i].heading - expected[i].heading, 360.0)) < 1e-9);
    }

    // A branch said by its length and its turn, and read back; the other side of the trunk.
    const Branch b = branchOf(0.6, 30.0);
    CHECK(lengthOf(b) == doctest::Approx(0.6));
    CHECK(turnOf(b) == doctest::Approx(30.0));
    CHECK(b.x < 0.0);  // (a turn counted up is to the left)
    CHECK(turnOf(mirrored(b)) == doctest::Approx(-30.0));
    CHECK(lengthOf(mirrored(b)) == doctest::Approx(0.6));
    CHECK(turnOf(branchOf(0.3, -170.0)) == doctest::Approx(-170.0));
    // Too long or too short, a branch keeps its way and is as long as it may be; one with no
    // length at all, or nonsense for one, goes straight up.
    CHECK(lengthOf(allowed(branchOf(3.0, 40.0))) == doctest::Approx(kLongest));
    CHECK(turnOf(allowed(branchOf(3.0, 40.0))) == doctest::Approx(40.0));
    CHECK(lengthOf(allowed(branchOf(0.001, -75.0))) == doctest::Approx(kShortest));
    CHECK(turnOf(allowed(branchOf(0.001, -75.0))) == doctest::Approx(-75.0));
    CHECK(allowed(Branch{0.0, 1.0}).y == doctest::Approx(1.0 + kShortest));
    CHECK(allowed(Branch{std::nan(""), 1.0}).x == 0.0);
    CHECK(allowed(branchOf(0.4, 10.0)).x == branchOf(0.4, 10.0).x);
}

TEST_CASE("tree: how many lines there are, and how many generations a tree is given") {
    CHECK(linesIn(2, 0) == 1.0);
    CHECK(linesIn(2, 12) == 8191.0);
    CHECK(linesIn(3, 3) == 40.0);
    CHECK(linesIn(1, 60) == 61.0);
    CHECK(linesIn(4, 8) == 87381.0);
    // As many generations as keep the lines within bounds, and never more than sixty.
    CHECK(mostGenerationsFor(1) == 60);
    CHECK(mostGenerationsFor(2) == 17);
    CHECK(mostGenerationsFor(3) == 11);
    CHECK(mostGenerationsFor(4) == 8);
    for (int count = 1; count <= kMostBranches; ++count) {
        CHECK(linesIn(count, mostGenerationsFor(count)) <= kMostLines);
        Shape shape;
        shape.count = count;
        for (int i = 0; i < count; ++i) shape.branches[i] = branchOf(0.5, 40.0 * i - 60.0);
        const int generations = std::min(mostGenerationsFor(count), 7);
        const std::vector<Line> lines = grown(shape, generations);
        CHECK(static_cast<double>(lines.size()) == linesIn(count, generations));
        // A generation at a time, each line a branch's length shorter than what it grows from.
        for (size_t i = 1; i < lines.size(); ++i) REQUIRE(lines[i].depth >= lines[i - 1].depth);
        CHECK(lines.back().depth == generations);
        CHECK(lines.back().scale == doctest::Approx(std::pow(0.5, generations)));
    }

    // Growing: nothing at first, all at the end, never fewer as it goes, and at the end of
    // each generation's share of the time just the generations so far.
    CHECK(grownSoFar(2, 12, 0.0) == 0);
    CHECK(grownSoFar(2, 12, 1.0) == 8191);
    CHECK(grownSoFar(2, 12, 7.0) == 8191);
    CHECK(grownSoFar(2, 12, std::nan("")) == 8191);
    size_t before = 0;
    for (int n = 0; n <= 1000; ++n) {
        const size_t now = grownSoFar(3, 9, n / 1000.0);
        REQUIRE(now >= before);
        before = now;
    }
    for (int g = 1; g <= 12; ++g) CHECK(grownSoFar(2, 12, g / 13.0 + 1e-12) == static_cast<size_t>(linesIn(2, g - 1)));
    CHECK(grownSoFar(2, 12, 0.5 / 13.0) == 1);             // half way through the trunk's turn: the trunk (one line cannot be half drawn)
    CHECK(grownSoFar(2, 12, 12.5 / 13.0) == 4095 + 2048);  // half the twigs
}

TEST_CASE("tree: what grows from a branch is the whole tree, smaller and turned") {
    // Three branches, none like another.
    const Shape shape = of({branchOf(0.62, 35.0), branchOf(0.4, -80.0), branchOf(0.75, -8.0)});
    const int generations = 6;
    const std::vector<Line> whole = grown(shape, generations), less = grown(shape, generations - 1);
    std::set<Spot> all;
    for (const Line& line : whole) all.insert(spot(line.fromX, line.fromY, line.toX, line.toY));
    CHECK(all.size() == whole.size());  // (no two of this tree's lines are the same line)
    for (int k = 0; k < shape.count; ++k) {
        CAPTURE(k);
        // The move that carries the trunk on to branch k: a turn and a shrinking about the
        // trunk's foot, then a shift to the trunk's top.
        const double length = lengthOf(shape.branches[k]), angle = turnOf(shape.branches[k]) * kPi / 180.0;
        const double c = length * std::cos(angle), s = length * std::sin(angle);
        const auto moved = [&](double x, double y) { return std::pair<double, double>{c * x - s * y, 1.0 + s * x + c * y}; };
        size_t found = 0;
        for (const Line& line : less) {
            const auto from = moved(line.fromX, line.fromY), to = moved(line.toX, line.toY);
            found += all.count(spot(from.first, from.second, to.first, to.second));
        }
        CHECK(found == less.size());
    }
    // And the whole is the trunk and those copies, with nothing over.
    CHECK(whole.size() == 1 + shape.count * less.size());

    // No part of a tree is further from the trunk's foot than the sums say.
    for (const Shape& s : {shape, twoAlike(0.95, 5.0), twoAlike(0.5, 170.0), of({branchOf(0.9, 20.0)})}) {
        const double reach = reachOf(s);
        for (const Line& line : grown(s, s.count == 1 ? 60 : 10)) REQUIRE(std::hypot(line.toX, line.toY) <= reach + 1e-9);
    }
    CHECK(reachOf(twoAlike(0.5, 30.0)) == doctest::Approx(2.0));
}

TEST_CASE("tree: the H tree, and the dimension of a tree's tips") {
    // Branches square to the trunk, each shorter by the square root of 2: every line is upright
    // or level, and the twigs' tips are spread evenly over a rectangle twice the square root of
    // 2 wide and 2 tall (they come as close as you like to every point of it).
    const double ratio = std::sqrt(0.5);
    const Shape h = twoAlike(ratio, 90.0);
    const int generations = 12;
    const std::vector<Line> lines = grown(h, generations);
    int cells[8][8] = {};
    for (const Line& line : lines) {
        REQUIRE((std::fabs(line.toX - line.fromX) < 1e-9 || std::fabs(line.toY - line.fromY) < 1e-9));
        REQUIRE(line.scale == doctest::Approx(std::pow(ratio, line.depth)));
        if (line.depth != generations) continue;
        REQUIRE(std::fabs(line.toX) < std::sqrt(2.0));
        REQUIRE(line.toY > 0.0);
        REQUIRE(line.toY < 2.0);
        const int cx = static_cast<int>((line.toX + std::sqrt(2.0)) / (2.0 * std::sqrt(2.0)) * 8.0),
                  cy = static_cast<int>(line.toY / 2.0 * 8.0);
        ++cells[cy][cx];
    }
    for (int cy = 0; cy < 8; ++cy)
        for (int cx = 0; cx < 8; ++cx) CHECK(cells[cy][cx] == 64);  // (4,096 tips, 64 by 64 of them)
    // Two halves make 1 when the lengths are squared: a dimension of 2.
    CHECK(tipsDimension(h) == doctest::Approx(2.0));

    // Two branches half as long: 1. Three a third as long: 1. The angle does not come into it.
    CHECK(tipsDimension(twoAlike(0.5, 30.0)) == doctest::Approx(1.0));
    CHECK(tipsDimension(twoAlike(0.5, 140.0)) == doctest::Approx(1.0));
    CHECK(tipsDimension(of({branchOf(1.0 / 3.0, 50.0), branchOf(1.0 / 3.0, 0.0), branchOf(1.0 / 3.0, -50.0)})) == doctest::Approx(1.0));
    // Two of 0.6: log 2 over log (1 / 0.6).
    CHECK(tipsDimension(twoAlike(0.6, 30.0)) == doctest::Approx(std::log(2.0) / std::log(1.0 / 0.6)));
    // Unlike lengths: the number that makes the sum 1.
    const Shape uneven = of({branchOf(0.8, 14.0), branchOf(0.52, -62.0)});
    const double d = tipsDimension(uneven);
    CHECK(std::pow(0.8, d) + std::pow(0.52, d) == doctest::Approx(1.0));
    // Longer branches, more; four long ones, more than a plane has room for; one branch, none.
    CHECK(tipsDimension(twoAlike(0.7, 30.0)) > tipsDimension(twoAlike(0.6, 30.0)));
    CHECK(tipsDimension(of({branchOf(0.9, 40.0), branchOf(0.9, -40.0), branchOf(0.9, 100.0), branchOf(0.9, -100.0)})) > 2.0);
    CHECK(tipsDimension(of({branchOf(0.9, 40.0)})) == 0.0);
}

TEST_CASE("tree: the module's branches are taken hold of, moved, mirrored, taken away and added") {
    uc::ModuleRegistry registry;
    uc::Module* module = theModule(registry);
    uc::Scene scene = module->defaultScene();
    module->tidy(scene);
    CHECK(module->note(scene) == "tree");
    CHECK_FALSE(module->coloursInBands());
    CHECK(module->smoothsItself());
    CHECK(module->firstView(scene) == scene.view);

    // It opens with two branches alike, their tips to take hold of.
    std::vector<uc::Handle> tips = module->handles(scene);
    REQUIRE(tips.size() == 2);
    CHECK(tips[0].x == doctest::Approx(-tips[1].x));
    CHECK(tips[0].y == doctest::Approx(tips[1].y));
    CHECK(tips[0].x < 0.0);
    CHECK(std::hypot(tips[0].x, tips[0].y - 1.0) == doctest::Approx(0.72));
    CHECK(module->readout(scene).lines[0] == "2 branches at every fork, 12 generations of forks: 8,191 lines.");
    CHECK(module->readout(scene).lines[1] == "Branch 1: 0.72 as long as what it grows from, turned 26 degrees to the left.");
    CHECK(module->readout(scene).lines[2] == "Branch 2: 0.72 as long as what it grows from, turned 26 degrees to the right.");
    CHECK(module->readout(scene).lines[3].find("The tips of the twigs: a dimension of 2.11") == std::string::npos);
    CHECK(module->readout(scene).lines[3].find("the branches are too long") != std::string::npos);

    // A tip dragged: the branch goes with it, and with "Both sides alike" its partner too.
    module->handleMoved(scene, 0, -0.3, 1.4);
    module->tidy(scene);
    tips = module->handles(scene);
    CHECK(tips[0].x == doctest::Approx(-0.3));
    CHECK(tips[0].y == doctest::Approx(1.4));
    CHECK(tips[1].x == doctest::Approx(0.3));
    CHECK(tips[1].y == doctest::Approx(1.4));
    CHECK(module->readout(scene).lines[3].find("The tips of the twigs: a dimension of 1.00 if") == 0);
    module->handleMoved(scene, 1, 0.5, 0.9);
    tips = module->handles(scene);
    CHECK(tips[0].x == doctest::Approx(-0.5));
    CHECK(tips[0].y == doctest::Approx(0.9));
    // Unticked, each is bent by itself.
    scene.params["alike"] = 0.0;
    module->handleMoved(scene, 0, -0.2, 1.6);
    tips = module->handles(scene);
    CHECK(tips[0].x == doctest::Approx(-0.2));
    CHECK(tips[1].x == doctest::Approx(0.5));
    CHECK(tips[1].y == doctest::Approx(0.9));
    // No longer or shorter than a branch may be, and nothing for a tip that is not there or a
    // place that is nowhere.
    module->handleMoved(scene, 0, -6.0, 9.0);
    tips = module->handles(scene);
    CHECK(std::hypot(tips[0].x, tips[0].y - 1.0) == doctest::Approx(kLongest));
    CHECK(tips[0].x / (tips[0].y - 1.0) == doctest::Approx(-6.0 / 8.0));
    module->handleMoved(scene, 0, 0.0, 1.0);
    tips = module->handles(scene);
    CHECK(std::hypot(tips[0].x, tips[0].y - 1.0) == doctest::Approx(kShortest));
    const uc::Scene steady = scene;
    module->handleMoved(scene, 2, 0.3, 1.3);
    module->handleMoved(scene, -1, 0.3, 1.3);
    module->handleMoved(scene, 0, std::nan(""), 1.3);
    CHECK(scene.params == steady.params);
    CHECK_FALSE(module->handleClicked(scene, 0));

    // "Add a branch", up to four: each where there is room. A tree of more branches has its
    // own number of generations, fewer.
    scene = module->defaultScene();
    const uc::View2D view = scene.view;
    module->pressed(scene, "add");
    module->tidy(scene);
    tips = module->handles(scene);
    REQUIRE(tips.size() == 3);
    CHECK(tips[2].x == doctest::Approx(0.0));  // (straight up, between the two)
    CHECK(tips[2].y == doctest::Approx(1.5));
    CHECK(module->firstView(scene) == view);
    CHECK(module->readout(scene).lines[0] == "3 branches at every fork, 8 generations of forks: 9,841 lines.");
    // The fourth goes to one side, the middle being taken.
    module->pressed(scene, "add");
    module->tidy(scene);
    tips = module->handles(scene);
    REQUIRE(tips.size() == 4);
    CHECK(tips[3].x == doctest::Approx(-0.5 * std::sin(kPi / 3.0)));
    CHECK(tips[3].y == doctest::Approx(1.25));
    CHECK(module->readout(scene).lines[0] == "4 branches at every fork, 6 generations of forks: 5,461 lines.");
    const uc::Scene full = scene;
    module->pressed(scene, "add");
    CHECK(scene.params == full.params);

    // "Both sides alike" goes by which branch mirrors which, not by their order. The upright
    // third branch and the fourth, which has no mirror image, each move alone; the first
    // still takes the second.
    module->handleMoved(scene, 3, 0.6, 1.2);
    tips = module->handles(scene);
    CHECK(tips[3].x == doctest::Approx(0.6));
    CHECK(tips[2].x == doctest::Approx(0.0));
    CHECK(tips[2].y == doctest::Approx(1.5));
    CHECK(tips[0].x == doctest::Approx(full.param("b0x", 9.0)));
    CHECK(tips[1].x == doctest::Approx(full.param("b1x", 9.0)));
    module->handleMoved(scene, 2, 0.0, 1.8);
    tips = module->handles(scene);
    CHECK(tips[2].y == doctest::Approx(1.8));
    CHECK(tips[3].x == doctest::Approx(0.6));
    CHECK(tips[0].x == doctest::Approx(full.param("b0x", 9.0)));
    module->handleMoved(scene, 1, 0.4, 1.1);
    tips = module->handles(scene);
    CHECK(tips[0].x == doctest::Approx(-0.4));
    CHECK(tips[0].y == doctest::Approx(1.1));
    CHECK(tips[3].x == doctest::Approx(0.6));
    // A pair that mirror each other are partners wherever they are in the list: the third is
    // put across from the fourth by hand, and then goes with it.
    scene.params["b2x"] = -0.6;
    scene.params["b2y"] = 1.2;
    module->handleMoved(scene, 3, 0.7, 1.3);
    tips = module->handles(scene);
    CHECK(tips[2].x == doctest::Approx(-0.7));
    CHECK(tips[2].y == doctest::Approx(1.3));
    CHECK(tips[0].x == doctest::Approx(-0.4));
    // Of two branches that do not mirror each other, the other is brought across to match
    // at the first drag (a lopsided tree with the box just ticked).
    {
        uc::Scene lopsided = module->defaultScene();
        lopsided.params["b0x"] = -0.2;
        lopsided.params["b0y"] = 1.7;
        module->handleMoved(lopsided, 1, 0.5, 1.4);
        const std::vector<uc::Handle> pair = module->handles(lopsided);
        CHECK(pair[0].x == doctest::Approx(-0.5));
        CHECK(pair[0].y == doctest::Approx(1.4));
        // ...but not when there are three with no mirror images: each then moves alone.
        uc::Scene three = lopsided;
        three.params["count"] = 3.0;
        three.params["b0x"] = -0.2, three.params["b0y"] = 1.7;
        three.params["b1x"] = 0.5, three.params["b1y"] = 1.1;
        three.params["b2x"] = 0.3, three.params["b2y"] = 1.6;
        module->handleMoved(three, 1, 0.6, 1.2);
        const std::vector<uc::Handle> trio = module->handles(three);
        CHECK(trio[0].x == doctest::Approx(-0.2));
        CHECK(trio[2].x == doctest::Approx(0.3));
        CHECK(trio[1].x == doctest::Approx(0.6));
    }
    // After a branch is taken away the partners are still the ones that mirror each other.
    {
        uc::Scene three = module->defaultScene();
        module->pressed(three, "add");             // left, right and upright
        REQUIRE(module->handleRemoved(three, 0));  // right and upright are left
        const std::vector<uc::Handle> was = module->handles(three);
        module->handleMoved(three, 1, 0.0, 1.7);  // the upright one, dragged: the other stays
        std::vector<uc::Handle> now = module->handles(three);
        CHECK(now[0].x == doctest::Approx(was[0].x));
        CHECK(now[0].y == doctest::Approx(was[0].y));
        module->handleMoved(three, 0, 0.5, 1.5);  // and the right one leaves the upright one be
        now = module->handles(three);
        CHECK(now[1].x == doctest::Approx(0.0));
        CHECK(now[1].y == doctest::Approx(1.7));
    }

    // A tip right-clicked: its branch is gone, the later ones move up, and the last branch of
    // all cannot be taken away.
    REQUIRE(module->handleRemoved(scene, 1));
    tips = module->handles(scene);
    REQUIRE(tips.size() == 3);
    CHECK(tips[0].x == doctest::Approx(-0.4));
    CHECK(tips[1].x == doctest::Approx(-0.7));
    CHECK(tips[2].x == doctest::Approx(0.7));
    REQUIRE(module->handleRemoved(scene, 0));
    REQUIRE(module->handleRemoved(scene, 0));
    tips = module->handles(scene);
    REQUIRE(tips.size() == 1);
    CHECK(tips[0].x == doctest::Approx(0.7));
    CHECK_FALSE(module->handleRemoved(scene, 0));
    CHECK_FALSE(module->handleRemoved(scene, 1));
    CHECK_FALSE(module->handleRemoved(scene, -1));
    module->tidy(scene);
    CHECK(module->readout(scene).lines[0] == "One branch at every fork, 40 generations of forks: 41 lines.");
    CHECK(module->readout(scene).lines.size() == 3);  // (no word of the tips: there is one)
    // A lone branch has no partner to take with it, and may have sixty generations.
    module->handleMoved(scene, 0, -0.1, 1.9);
    scene.params["generations1"] = 99.0;
    scene.params["generations2"] = 99.0;
    module->tidy(scene);
    CHECK(scene.param("generations1", 0.0) == 60.0);
    CHECK(scene.param("generations2", 0.0) == 17.0);
    CHECK(module->readout(scene).lines[0] == "One branch at every fork, 60 generations of forks: 61 lines.");
    CHECK(module->handles(scene)[0].x == doctest::Approx(-0.1));
    // A branch straight on is said so, and so is one within half a degree of it (which would
    // otherwise be "0 degrees to the left"), and one that points back down the trunk.
    module->handleMoved(scene, 0, 0.0, 1.6);
    CHECK(module->readout(scene).lines[1] == "Branch 1: 0.60 as long as what it grows from, and straight on.");
    module->handleMoved(scene, 0, -0.004, 1.6);
    CHECK(module->readout(scene).lines[1] == "Branch 1: 0.60 as long as what it grows from, and straight on.");
    module->handleMoved(scene, 0, -0.02, 1.6);
    CHECK(module->readout(scene).lines[1] == "Branch 1: 0.60 as long as what it grows from, turned 2 degrees to the left.");
    for (const double x : {0.0, -0.0, 0.001}) {
        module->handleMoved(scene, 0, x, 0.5);
        CHECK(module->readout(scene).lines[1] == "Branch 1: 0.50 as long as what it grows from, and turned straight back.");
    }

    // The H tree as its place has it, its tips written to six places (a hair over 1/sqrt 2):
    // the panel gives its dimension as 2, and does not say that its copies overlap. So does
    // the tree at right angles; a tree with longer branches is told that they overlap.
    for (const double tip : {0.707107, std::sqrt(0.5)}) {
        uc::Scene h = module->defaultScene();
        h.params["b0x"] = -tip, h.params["b0y"] = 1.0;
        h.params["b1x"] = tip, h.params["b1y"] = 1.0;
        CHECK(module->readout(h).lines[3].find("The tips of the twigs: a dimension of 2.00 if") == 0);
        h.params["b0x"] = -0.5, h.params["b0y"] = 1.5;
        h.params["b1x"] = 0.5, h.params["b1y"] = 1.5;
        CHECK(module->readout(h).lines[3].find("The tips of the twigs: a dimension of 2.00 if") == 0);
        h.params["b0x"] = -0.52, h.params["b0y"] = 1.52;
        CHECK(module->readout(h).lines[3].find("overlap.") != std::string::npos);
        CHECK(module->readout(h).lines[3].find("dimension") == std::string::npos);
    }

    // Two trees are two pictures (so that a journey between them is made as one between two
    // pictures is), but a tree part grown is the same picture as the tree whole.
    {
        const uc::Scene whole = module->defaultScene();
        uc::Scene bent = whole, growing = whole, fewer = whole;
        module->handleMoved(bent, 0, -0.3, 1.4);
        growing.params["drawn"] = 0.4;
        fewer.params["generations2"] = 5.0;
        CHECK_FALSE(module->samePicture(whole, bent));
        CHECK_FALSE(module->samePicture(whole, fewer));
        CHECK(module->samePicture(whole, growing));
        CHECK(module->firstView(bent) == bent.view);
    }

    // A tip written by hand far outside is brought in along its own line, not bent.
    {
        uc::Scene wild = module->defaultScene();
        wild.params["alike"] = 0.0;
        wild.params["b0x"] = 2.0, wild.params["b0y"] = 3.0;
        const uc::Handle tip = module->handles(wild)[0];
        CHECK(tip.x == doctest::Approx(tip.y - 1.0));
        CHECK(std::hypot(tip.x, tip.y - 1.0) == doctest::Approx(kLongest));
        wild.params["b0x"] = std::nan("");
        CHECK(module->handles(wild)[0].x == doctest::Approx(module->handles(module->defaultScene())[0].x));
    }

    // "Grow it again": the tree grows from nothing for a few seconds, and then the clock stops.
    scene = module->defaultScene();
    CHECK_FALSE(module->animate(scene, 0.1));
    module->pressed(scene, "grow");
    CHECK(scene.param("drawn", 1.0) == 0.0);
    CHECK(module->animate(scene, 0.7));
    CHECK(scene.param("drawn", 0.0) == doctest::Approx(0.1));
    uc::Scene film = scene;
    module->later(film, 3.5);
    CHECK(film.param("drawn", 0.0) == doctest::Approx(0.6));
    CHECK(module->animate(scene, 100.0));
    CHECK(scene.param("drawn", 0.0) == 1.0);
    CHECK_FALSE(module->animate(scene, 0.1));
    // (How much has grown does not make it another picture.)
    CHECK(module->samePicture(scene, module->defaultScene()));

    // Settings out of range, or not numbers at all, are put right.
    scene = module->defaultScene();
    scene.params["count"] = 99.0;
    scene.params["b0x"] = std::nan("");
    scene.params["b1y"] = -50.0;
    scene.params["generations4"] = -3.0;
    module->tidy(scene);
    tips = module->handles(scene);
    REQUIRE(tips.size() == 4);
    for (const uc::Handle& tip : tips) {
        CHECK(std::isfinite(tip.x));
        CHECK(std::hypot(tip.x, tip.y - 1.0) >= kShortest - 1e-9);
        CHECK(std::hypot(tip.x, tip.y - 1.0) <= kLongest + 1e-9);
    }
    CHECK(scene.param("generations4", 0.0) == 1.0);
    CHECK(module->readout(scene).lines[0] == "4 branches at every fork, 1 generation of forks: 5 lines.");
}

TEST_CASE("tree: the picture the card draws is the tree's lines, as wide as they should be") {
    Graphics graphics;
    uc::ModuleRegistry registry;
    uc::Module* module = theModule(registry);
    // (A palette of one colour, so that every line has the same light whatever the colours go
    // by: these tests measure how much of each pixel is covered.)
    const auto sceneOf = [&](const Shape& shape, int generations) {
        uc::Scene scene = module->defaultScene();
        scene.colour.stops = {{0.0, 230, 200, 120}};
        put(scene, shape);
        scene.params["generations" + std::to_string(shape.count)] = generations;
        return scene;
    };

    // The light of a line that covers a pixel wholly, and of the background, both measured:
    // from a close view of the trunk, drawn broad.
    uc::Scene broad = sceneOf(twoAlike(0.5, 90.0), 1);
    broad.params["thickness"] = 4.0;
    broad.view = {0.0, 0.5, 0.5};
    const uc::Image side = pictured(graphics, *module, broad, 320, 180);
    const double lineLight = lightAt(side, 160, 90), ground = lightAt(side, 20, 90);
    CHECK(lineLight > 0.05);
    CHECK(lightAt(side, 150, 40) == lineLight);
    CHECK(ground < 0.004);
    CHECK(lightAt(side, 300, 30) == ground);

    struct Case {
        const char* name;
        Shape shape;
        int generations;
        uc::View2D view;
        double thickness, brightness, grownShare;
    };
    const Case cases[] = {
        {"a fork of a few broad lines", twoAlike(0.6, 40.0), 3, {0.0, 1.2, 3.0}, 4.0, 1.0, 1.0},
        {"the tree it opens with", twoAlike(0.72, 26.0), 9, {0.0, 1.45, 3.9}, 1.0, 1.0, 1.0},
        {"the H tree, its twigs finer than a pixel", twoAlike(std::sqrt(0.5), 90.0), 11, {0.0, 1.0, 2.6}, 1.0, 2.0, 1.0},
        {"three unlike branches, close to",
         of({branchOf(0.36, 62.0), branchOf(0.36, -58.0), branchOf(0.84, 4.0)}),
         6,
         {-0.1, 1.5, 1.2},
         2.0,
         1.0,
         1.0},
        {"one branch: a spiral", of({branchOf(0.9, 28.0)}), 40, {-1.0, 1.6, 4.5}, 2.5, 1.0, 1.0},
        {"half grown", twoAlike(0.66, 62.0), 8, {0.0, 1.2, 3.2}, 2.0, 1.0, 0.5},
        {"off to one side", twoAlike(0.72, 26.0), 7, {0.9, 2.0, 1.4}, 2.0, 1.0, 1.0},
    };
    for (const Case& c : cases) {
        CAPTURE(std::string(c.name));
        uc::Scene scene = sceneOf(c.shape, c.generations);
        scene.view = c.view;
        scene.params["thickness"] = c.thickness;
        scene.params["brightness"] = c.brightness;
        scene.params["drawn"] = c.grownShare;
        const int width = 320, height = 180;
        const uc::Image picture = pictured(graphics, *module, scene, width, height);
        const std::vector<Line> lines = grown(c.shape, c.generations);
        const std::vector<double> cover =
            coverOf(lines, grownSoFar(c.shape.count, c.generations, c.grownShare), c.view, width, height, c.thickness, c.brightness);
        double worst = 0.0, total = 0.0, counted = 0.0;
        int lit = 0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const double here = (lightAt(picture, x, y) - ground) / (lineLight - ground);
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

    // Two trees asked for turn and turn about, as the window's picture and one being saved
    // are, each come out as the tree asked for; and so does a tree that has changed.
    uc::Scene first = sceneOf(twoAlike(0.72, 26.0), 8), second = sceneOf(twoAlike(0.5, 100.0), 8);
    const uc::Image one = pictured(graphics, *module, first, 160, 90);
    const uc::Image two = pictured(graphics, *module, second, 160, 90, uc::Frame::kExportSurface);
    CHECK(one.rgba != two.rgba);
    CHECK(pictured(graphics, *module, first, 160, 90).rgba == one.rgba);
    CHECK(pictured(graphics, *module, second, 160, 90, uc::Frame::kExportSurface).rgba == two.rgba);
    CHECK(pictured(graphics, *module, second, 160, 90).rgba == two.rgba);
    CHECK(pictured(graphics, *module, first, 160, 90, uc::Frame::kExportSurface).rgba == one.rgba);
}

TEST_CASE("tree: the wheel over a tip makes its branch longer or shorter, and with Shift turns it") {
    uc::ModuleRegistry registry;
    uc::Module* module = theModule(registry);
    uc::Scene scene = module->defaultScene();
    module->tidy(scene);
    const uc::Scene before = scene;
    // A branch of the first fork, from its tip: how long, and turned how far to the left.
    const auto branchAt = [&](const uc::Scene& shown, size_t which) {
        const uc::Handle tip = module->handles(shown)[which];
        return std::pair<double, double>{std::hypot(tip.x, tip.y - 1.0), std::atan2(-tip.x, tip.y - 1.0) * 180.0 / kPi};
    };
    REQUIRE(branchAt(before, 0).first == doctest::Approx(0.72));
    REQUIRE(branchAt(before, 0).second == doctest::Approx(26.0));

    // A notch forward: 1.05 as long, turned as it was. Both sides alike: so is its partner.
    REQUIRE(module->handleRolled(scene, 0, 1.0, false));
    module->tidy(scene);
    CHECK(branchAt(scene, 0).first == doctest::Approx(0.72 * 1.05));
    CHECK(branchAt(scene, 0).second == doctest::Approx(26.0));
    CHECK(branchAt(scene, 1).first == doctest::Approx(0.72 * 1.05));
    CHECK(branchAt(scene, 1).second == doctest::Approx(-26.0));
    CHECK_FALSE(module->samePicture(before, scene));
    CHECK(module->readout(scene).lines[1] == "Branch 1: 0.76 as long as what it grows from, turned 26 degrees to the left.");
    // With Shift, two notches: turned six degrees further to the left, as long as it was; its
    // partner six further to the right.
    REQUIRE(module->handleRolled(scene, 0, 2.0, true));
    module->tidy(scene);
    CHECK(branchAt(scene, 0).first == doctest::Approx(0.72 * 1.05));
    CHECK(branchAt(scene, 0).second == doctest::Approx(32.0));
    CHECK(branchAt(scene, 1).second == doctest::Approx(-32.0));
    // And back again.
    REQUIRE(module->handleRolled(scene, 1, 2.0, true));  // (the right-hand one, turned left: back)
    REQUIRE(module->handleRolled(scene, 1, -1.0, false));
    module->tidy(scene);
    CHECK(branchAt(scene, 0).first == doctest::Approx(0.72));
    CHECK(branchAt(scene, 0).second == doctest::Approx(26.0));

    // Each side by itself: the other stays.
    scene = before;
    scene.params["alike"] = 0.0;
    module->tidy(scene);
    REQUIRE(module->handleRolled(scene, 0, 3.0, false));
    module->tidy(scene);
    CHECK(branchAt(scene, 0).first == doctest::Approx(0.72 * 1.05 * 1.05 * 1.05));
    CHECK(branchAt(scene, 1).first == doctest::Approx(0.72));

    // As long and as short as a branch may be, and no more; round and round it may go.
    scene = before;
    for (int i = 0; i < 100; ++i) CHECK(module->handleRolled(scene, 0, 1.0, false));
    module->tidy(scene);
    CHECK(branchAt(scene, 0).first == doctest::Approx(kLongest));
    for (int i = 0; i < 200; ++i) CHECK(module->handleRolled(scene, 0, -1.0, false));
    module->tidy(scene);
    CHECK(branchAt(scene, 0).first == doctest::Approx(kShortest));
    CHECK(branchAt(scene, 0).second == doctest::Approx(26.0));
    for (int i = 0; i < 120; ++i) CHECK(module->handleRolled(scene, 0, 1.0, true));  // 360 degrees
    module->tidy(scene);
    CHECK(branchAt(scene, 0).second == doctest::Approx(26.0));

    // Nonsense, and tips there are not, are not the tree's.
    scene = before;
    CHECK_FALSE(module->handleRolled(scene, 2, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, -1, 1.0, false));
    CHECK_FALSE(module->handleRolled(scene, 0, std::nan(""), false));
    CHECK(scene.params == before.params);
}
