// A tree to bend: a trunk that forks, and forks again the same way at every fork. The tips of
// the first fork's branches are handles: drag one and every fork of the tree follows, since
// every branch carries a small copy of the whole.
//
// Tree.h has the sums (plain, tested on the processor). Kit's LineCanvas draws the lines. This
// file joins them to the app: the settings, the handles, and what is kept between frames.
#include "Tree.h"

#include "kit/LineCanvas.h"
#include "kit/Module.h"
#include "kit/Palette.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace uc::modules::tree {
namespace {

// The view every tree opens with: the trunk's foot near the bottom, room above for the crown.
const View2D kOpening{0.0, 1.55, 4.3};
// The tree it opens with: two branches alike, each this long and turned this far.
const double kOpeningLength = 0.72, kOpeningTurn = 26.0;
// How many generations a tree of one, two, three and four branches a fork starts with.
const int kOpeningGenerations[kMostBranches] = {40, 12, 8, 6};
// A new branch's tip is put no nearer than this to another's, if that can be done.
const double kClear = 0.3;
// "Grow it again" takes this long, in seconds.
const double kGrowSeconds = 7.0;
// Where in the palette the trunk is and how much of it the tree is spread over, at a Stretch
// of 1, when the colours go by how deep a branch is or how far along it comes.
const double kColourStart = 0.88, kColourSpan = 0.62;

double within(double value, double lowest, double highest, double otherwise) {
    if (!(value == value)) return otherwise;  // not a number
    return value < lowest ? lowest : value > highest ? highest : value;
}

// The name of one of branch `i`'s two settings: "b2x".
std::string branchId(int i, const char* what) {
    return std::string("b") + static_cast<char>('0' + i) + what;
}

// Where branch `i` is to begin with: the opening tree's two, and the rest (not in use until
// they are added) straight up.
Branch startOf(int i) {
    if (i < 2) return twoAlike(kOpeningLength, kOpeningTurn).branches[i];
    return branchOf(0.5, 0.0);
}

// The tree a scene describes.
Shape shapeOf(const Scene& scene) {
    Shape shape;
    shape.count = static_cast<int>(within(std::round(scene.param("count", 2.0)), 1.0, kMostBranches, 2.0));
    for (int i = 0; i < shape.count; ++i) {
        const Branch start = startOf(i);
        const Branch b{scene.param(branchId(i, "x"), start.x), scene.param(branchId(i, "y"), start.y)};
        shape.branches[i] = std::isfinite(b.x) && std::isfinite(b.y) ? allowed(b) : start;
    }
    return shape;
}

void put(Scene& scene, int i, const Branch& branch) {
    scene.params[branchId(i, "x")] = branch.x;
    scene.params[branchId(i, "y")] = branch.y;
}

// The name of the setting that says how many generations a tree of `count` branches has: each
// has its own, since each can have a different most.
std::string generationsId(int count) {
    return "generations" + std::to_string(count);
}

int generationsOf(const Scene& scene) {
    const int count = shapeOf(scene).count;
    const double start = kOpeningGenerations[count - 1];
    return static_cast<int>(within(std::round(scene.param(generationsId(count), start)), 1.0, mostGenerationsFor(count), start));
}

bool alike(const Scene& scene) {
    return scene.param("alike", 1.0) >= 0.5;
}

// Two tips no further apart than this are taken for mirror images of each other, or for one
// place.
const double kMirrorSlack = 0.02;
// The branch that goes with branch `which` while both sides are kept alike: the one whose tip
// is the mirror image of its tip, across the trunk. If it has none, and is not on the trunk's
// line itself, and exactly one other branch is in the same case, then that one (so that a
// lopsided pair is made alike by the first drag). Otherwise none, -1: the branch moves alone.
int partnerOf(const Shape& shape, int which) {
    const auto twin = [&](int i) {
        const Branch across = mirrored(shape.branches[i]);
        for (int j = 0; j < shape.count; ++j)
            if (j != i && std::hypot(shape.branches[j].x - across.x, shape.branches[j].y - across.y) <= kMirrorSlack) return j;
        return -1;
    };
    const auto upright = [&](int i) { return std::fabs(shape.branches[i].x) <= kMirrorSlack * 0.5; };
    if (twin(which) >= 0) return twin(which);
    if (upright(which)) return -1;
    int found = -1, lone = 0;
    for (int j = 0; j < shape.count; ++j) {
        if (j == which || upright(j) || twin(j) >= 0) continue;
        found = j;
        ++lone;
    }
    return lone == 1 ? found : -1;
}

// A whole number with its thousands marked off: 12,345.
std::string counted(double value) {
    char digits[32];
    std::snprintf(digits, sizeof(digits), "%.0f", value);
    std::string text = digits;
    for (int at = static_cast<int>(text.size()) - 3; at > 0; at -= 3) text.insert(static_cast<size_t>(at), ",");
    return text;
}

// A drawing, ready for the graphics card, and what it is a drawing of.
struct Made {
    bool any = false;
    Shape shape;
    int generations = -1;
    std::vector<float> points;  // eight numbers a line: see kit/LineCanvas.h
    size_t lines = 0;
    int serial = 0;  // goes up each time it is made again
};

bool same(const Shape& a, const Shape& b) {
    if (a.count != b.count) return false;
    for (int i = 0; i < a.count; ++i)
        if (a.branches[i].x != b.branches[i].x || a.branches[i].y != b.branches[i].y) return false;
    return true;
}

// The wheel over a tip: each notch makes its branch this much longer, or with Shift turns it
// this many degrees.
const double kRollGrows = 1.05, kRollTurns = 3.0;

class TreeModule final : public Module {
public:
    TreeModule() { declareParams(); }

    const ModuleInfo& info() const override { return info_; }
    const std::vector<ParamSpec>& params() const override { return params_; }
    std::string note(const Scene&) const override { return "tree"; }
    bool coloursInBands() const override { return false; }
    // Every line has a soft edge already: a saved picture is not drawn larger and averaged.
    bool smoothsItself() const override { return true; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.view = kOpening;
        scene.colour.palette = "Moss and gold";
        return scene;
    }

    View2D openingView(const Scene&) const override { return kOpening; }
    // Every tree stands on the same ground: a branch added or taken away leaves the view where
    // it is.
    View2D firstView(const Scene& scene) const override { return scene.view; }

    // No closer than single precision, which the card places the lines with, can hold steady.
    double shortestView(RenderContext&, const Scene&, int pictureHeight) const override {
        return std::min(std::max(0.002, pictureHeight * 2e-6), 1.0);
    }

    // ---- The first fork's branches, each with its tip to take hold of ----
    std::vector<Handle> handles(const Scene& scene) const override {
        const Shape shape = shapeOf(scene);
        std::vector<Handle> tips;
        for (int i = 0; i < shape.count; ++i) tips.push_back({shape.branches[i].x, shape.branches[i].y, false, false});
        return tips;
    }

    // A tip moved: the branch goes with it, as far as a branch may be long or short. With
    // "Both sides alike" ticked the branch that mirrors it across the trunk, if there is one,
    // is put where a mirror down the trunk would show it (see partnerOf).
    void handleMoved(Scene& scene, int which, double x, double y) const override {
        const Shape shape = shapeOf(scene);
        if (which < 0 || which >= shape.count || !std::isfinite(x) || !std::isfinite(y)) return;
        const Branch moved = allowed(Branch{x, y});
        put(scene, which, moved);
        const int partner = alike(scene) ? partnerOf(shape, which) : -1;
        if (partner >= 0) put(scene, partner, mirrored(moved));
    }

    // The wheel rolled over a tip: its branch grows longer or shorter, or with Shift turns about
    // the fork, as far as a branch may. (Whatever dragging the tip there would do: a partner
    // on the other side follows.)
    bool handleRolled(Scene& scene, int which, double notches, bool turning) const override {
        const Shape shape = shapeOf(scene);
        if (which < 0 || which >= shape.count || !std::isfinite(notches)) return false;
        const Branch& branch = shape.branches[which];
        const Branch rolled = turning ? branchOf(lengthOf(branch), turnOf(branch) + notches * kRollTurns)
                                      : branchOf(lengthOf(branch) * std::pow(kRollGrows, notches), turnOf(branch));
        handleMoved(scene, which, rolled.x, rolled.y);
        return true;
    }

    // A tip right-clicked: its branch is taken away from every fork, unless it is the only one.
    bool handleRemoved(Scene& scene, int which) const override {
        const Shape shape = shapeOf(scene);
        if (which < 0 || which >= shape.count || shape.count <= 1) return false;
        for (int i = which; i + 1 < shape.count; ++i) put(scene, i, shape.branches[i + 1]);
        put(scene, shape.count - 1, startOf(shape.count - 1));
        scene.params["count"] = shape.count - 1;
        return true;
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button == "grow") {
            scene.params["drawn"] = 0.0;
            return;
        }
        const Shape shape = shapeOf(scene);
        if (button != "add" || shape.count >= kMostBranches) return;
        // The first of a few ways (straight up for choice) that is clear of the branches there
        // are, or failing that the clearest.
        Branch added = branchOf(0.5, 0.0);
        double most = -1.0;
        for (const double turn : {0.0, 60.0, -60.0, 30.0, -30.0, 110.0, -110.0}) {
            const Branch here = branchOf(0.5, turn);
            double room = 1e9;
            for (int i = 0; i < shape.count; ++i)
                room = std::min(room, std::hypot(here.x - shape.branches[i].x, here.y - shape.branches[i].y));
            if (room > most + 1e-9) {
                most = room;
                added = here;
            }
            if (room >= kClear) break;
        }
        put(scene, shape.count, added);
        scene.params["count"] = shape.count + 1;
    }

    // The scene's clock is how much of the tree has grown, from 0 to 1: it only runs while the
    // tree is growing.
    bool animate(Scene& scene, double seconds) override {
        const double drawn = within(scene.param("drawn", 1.0), 0.0, 1.0, 1.0);
        if (drawn >= 1.0) return false;
        scene.params["drawn"] = std::min(drawn + std::max(seconds, 0.0) / kGrowSeconds, 1.0);
        return true;
    }
    void later(Scene& scene, double seconds) const override {
        scene.params["drawn"] = std::min(within(scene.param("drawn", 1.0), 0.0, 1.0, 1.0) + std::max(seconds, 0.0) / kGrowSeconds, 1.0);
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const Shape shape = shapeOf(scene);
        const int generations = generationsOf(scene);
        readout.lines.push_back((shape.count == 1 ? std::string("One branch") : std::to_string(shape.count) + " branches") +
                                " at every fork, " + std::to_string(generations) + (generations == 1 ? " generation" : " generations") +
                                " of forks: " + counted(linesIn(shape.count, generations)) + " lines.");
        for (int i = 0; i < shape.count; ++i) {
            const double turn = turnOf(shape.branches[i]);
            char text[160];
            if (std::fabs(turn) < 0.5)
                std::snprintf(text, sizeof(text), "Branch %d: %.2f as long as what it grows from, and straight on.", i + 1,
                              lengthOf(shape.branches[i]));
            else if (std::fabs(turn) >= 179.5)
                std::snprintf(text, sizeof(text), "Branch %d: %.2f as long as what it grows from, and turned straight back.", i + 1,
                              lengthOf(shape.branches[i]));
            else
                std::snprintf(text, sizeof(text), "Branch %d: %.2f as long as what it grows from, turned %.0f degrees to the %s.", i + 1,
                              lengthOf(shape.branches[i]), std::fabs(turn), turn > 0.0 ? "left" : "right");
            readout.lines.push_back(text);
        }
        if (shape.count >= 2) {
            const double dimension = tipsDimension(shape);
            char text[200];
            // (Told by the number as it is printed: the H tree's is 2, give or take what its
            // tips were rounded by when they were written down.)
            if (dimension < 2.005)
                std::snprintf(text, sizeof(text),
                              "The tips of the twigs: a dimension of %.2f if the tree's copies of itself keep clear of each other, and no "
                              "more than that if they overlap.",
                              dimension);
            else
                std::snprintf(
                    text, sizeof(text),
                    "The tips of the twigs: the branches are too long for the tree's copies of itself to keep clear of each other, "
                    "and they overlap.");
            readout.lines.push_back(text);
        }
        readout.lines.push_back(
            "Drag the tip of a branch at the first fork, and every fork follows. Roll the wheel over a tip (or hold + or -) to make the "
            "branch "
            "longer or shorter, and with Shift held to turn it. A right-click on a tip takes that branch away.");
        return readout;
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        const int surface = frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0;
        const Made& made = madeFor(scene, surface);

        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        // What the colours go by: how deep the branch, which way it points, how far along.
        const int asked = static_cast<int>(within(scene.param("colourBy", 0.0), 0.0, 2.0, 0.0));
        const int colourBy = asked == 0 ? 1 : asked == 1 ? 2 : 0;
        const bool round = colourBy == 2;  // a direction: once round is once round the palette

        LineJob job;
        job.points = made.points.data();
        job.lines = made.lines;
        job.from = &made;
        job.serial = made.serial;
        job.shown = grownSoFar(made.shape.count, made.generations, within(scene.param("drawn", 1.0), 0.0, 1.0, 1.0));
        job.thickness = static_cast<float>(within(scene.param("thickness", 1.0), 0.25, 4.0, 1.0));
        job.colourBy = colourBy;
        job.colourStart = static_cast<float>((offset - std::floor(offset)) + (round ? 0.0 : kColourStart));
        job.colourSpan = static_cast<float>((round ? 1.0 : kColourSpan) / colour.stretch);
        job.brightness = static_cast<float>(within(scene.param("brightness", 1.0), 0.1, 10.0, 1.0));
        return canvas_.render(context, job, scene.view, scene.colour, frame);
    }

private:
    // The drawing a scene asks for, made again only if it is not the one in hand. Each of the
    // module's pictures keeps its own, so that a picture being saved and the one in the window
    // do not make each other's again.
    const Made& madeFor(const Scene& scene, int surface) const {
        Made& made = made_[surface];
        const Shape shape = shapeOf(scene);
        const int generations = generationsOf(scene);
        if (made.any && made.generations == generations && same(made.shape, shape)) return made;
        const std::vector<Line> lines = grown(shape, generations);
        made.any = true;
        made.shape = shape;
        made.generations = generations;
        made.lines = lines.size();
        ++made.serial;
        made.points.resize(8 * made.lines);
        float* out = made.points.data();
        const double count = static_cast<double>(made.lines);
        for (size_t i = 0; i < made.lines; ++i, out += 8) {
            const Line& line = lines[i];
            out[0] = static_cast<float>(line.fromX);
            out[1] = static_cast<float>(line.fromY);
            out[2] = static_cast<float>(line.toX);
            out[3] = static_cast<float>(line.toY);
            out[4] = static_cast<float>((static_cast<double>(i) + 0.5) / count);
            out[5] = static_cast<float>(static_cast<double>(line.depth) / generations);
            out[6] = static_cast<float>(line.heading / 360.0);
            out[7] = static_cast<float>(kTrunkHalfWidth * line.scale);
        }
        return made;
    }

    void declareParams() {
        {
            ParamSpec spec;
            spec.id = "add";
            spec.label = "Add a branch";
            spec.help = "One more branch at every fork, put where there is room for it. There can be up to four.";
            spec.kind = ParamSpec::Kind::Button;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "alike";
            spec.label = "Both sides alike";
            spec.help =
                "A branch you drag takes the branch that mirrors it across the trunk along with it. (Of two branches that do "
                "not mirror each other, the other is brought across to match.) Untick it to bend each branch by itself.";
            spec.kind = ParamSpec::Kind::Toggle;
            spec.start = 1.0;
            params_.push_back(spec);
        }
        // (A tree of more branches can have fewer generations, the lines multiplying as they do:
        // each number of branches has a setting of its own, shown while it is the number in use.)
        for (int count = 1; count <= kMostBranches; ++count) {
            ParamSpec spec;
            spec.id = generationsId(count);
            spec.label = "Generations";
            spec.help =
                "How many times over the tree forks. Each generation has as many times more twigs as there are branches at a "
                "fork, so a tree of more branches can have fewer.";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = 1.0;
            spec.highest = mostGenerationsFor(count);
            spec.start = kOpeningGenerations[count - 1];
            spec.showWith = "count";
            spec.showWithValue = count;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "grow";
            spec.label = "Grow it again";
            spec.help = "Watch the tree grow from its trunk, a generation at a time.";
            spec.kind = ParamSpec::Kind::Button;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "thickness";
            spec.label = "Line width";
            spec.help = "How broad the lines are. Their width belongs to the tree, not the screen, so they broaden as you zoom in.";
            spec.lowest = 0.25;
            spec.highest = 4.0;
            spec.start = 1.0;
            spec.logarithmic = true;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "brightness";
            spec.label = "Brightness";
            spec.help = "Where the twigs are too fine and too many to tell apart they show as a glow. This makes it stronger or fainter.";
            spec.lowest = 0.1;
            spec.highest = 10.0;
            spec.start = 1.0;
            spec.logarithmic = true;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "colourBy";
            spec.label = "Colour by";
            spec.help =
                "What a line's colour says about it: how many forks it is from the trunk, which way it points, or how far along the "
                "drawing it comes.";
            spec.kind = ParamSpec::Kind::Choice;
            spec.choices = {"How deep the branch", "Which way it points", "How far along"};
            params_.push_back(spec);
        }
        // Kept in the scene with no controls of their own: the branches, which are moved by
        // hand, and how much of the tree has grown.
        {
            ParamSpec spec;
            spec.id = "count";
            spec.label = "Branches at a fork";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = 1.0;
            spec.highest = kMostBranches;
            spec.start = 2.0;
            spec.hidden = true;
            params_.push_back(spec);
        }
        for (int i = 0; i < kMostBranches; ++i) {
            const Branch start = startOf(i);
            ParamSpec x;
            x.id = branchId(i, "x");
            x.label = "Branch " + std::to_string(i + 1) + ", its tip's x";
            x.lowest = -1.0;
            x.highest = 1.0;
            x.start = start.x;
            x.hidden = true;
            params_.push_back(x);
            ParamSpec y;
            y.id = branchId(i, "y");
            y.label = "Branch " + std::to_string(i + 1) + ", its tip's y";
            y.lowest = 0.0;
            y.highest = 2.0;
            y.start = start.y;
            y.hidden = true;
            params_.push_back(y);
        }
        {
            // How much of it has grown says where the picture is in its story, not which
            // picture it is.
            ParamSpec spec;
            spec.id = "drawn";
            spec.label = "How much has grown";
            spec.highest = 1.0;
            spec.start = 1.0;
            spec.hidden = true;
            spec.aboutView = true;
            params_.push_back(spec);
        }
    }

    ModuleInfo info_{"tree", "A tree to bend",
                     "A trunk that forks, and forks again the same way at every fork. Drag the tips of its first branches and the "
                     "whole tree follows."};
    std::vector<ParamSpec> params_;
    // What was last made for each of the module's pictures (made when asked for, by whoever asks).
    mutable Made made_[Frame::kSurfaces];
    LineCanvas canvas_;
};

}  // namespace
}  // namespace uc::modules::tree

namespace uc::modules {

void register_tree(ModuleRegistry& registry) {
    registry.add(std::make_unique<tree::TreeModule>());
}

}  // namespace uc::modules
