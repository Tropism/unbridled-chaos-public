// L-systems: plants and curves grown from a short word and a rule for rewriting it, and drawn by a
// turtle that reads the word as orders.
//
// Grammar.h has the rewriting and the turtle (plain sums, tested on the processor). Kit's
// LineCanvas draws the turtle's lines. This file joins them to the app: the settings, and what is
// kept between frames.
#include "Grammar.h"

#include "kit/LineCanvas.h"
#include "kit/Module.h"
#include "kit/Palette.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace uc::modules::lsystems {
namespace {

// The system a new scene shows: the first of the plants.
const int kOpeningSystem = 7;
// The view every picture opens with: the drawing is fitted into a frame kFrameHeight tall
// (Grammar.h), and this leaves a margin round it.
const View2D kOpening{0.0, 0.0, 2.3};
// "Draw it again" takes this long, in seconds.
const double kDrawSeconds = 8.0;
// How much of the palette the colours are spread over, at a Stretch of 1, and where they start: a
// little way in, since most palettes start at black.
const double kColourSpan = 0.7, kColourStart = 0.24;

// One of a scene's numbers, kept between two bounds whatever the scene says (not-a-number included).
double bounded(const Scene& scene, const std::string& id, double fallback, double lowest, double highest) {
    const double value = scene.param(id, fallback);
    return value >= lowest ? (value <= highest ? value : highest) : lowest;
}

int systemOf(const Scene& scene) {
    const double system = scene.param("system", kOpeningSystem);
    return system >= 0.0 && system < systemCount() ? static_cast<int>(system) : kOpeningSystem;
}

std::string generationsId(const SystemInfo& info) {
    return std::string(info.id) + "Generations";
}
std::string angleId(const SystemInfo& info) {
    return std::string(info.id) + "Angle";
}

// The most generations each system is offered, worked out once: the sum is not a small one.
int mostOf(int system) {
    static const std::vector<int> most = [] {
        std::vector<int> all;
        for (int i = 0; i < systemCount(); ++i) all.push_back(mostGenerations(systemInfo(i)));
        return all;
    }();
    return most[static_cast<size_t>(system)];
}

int generationsOf(const Scene& scene) {
    const int system = systemOf(scene);
    const SystemInfo& info = systemInfo(system);
    return static_cast<int>(std::lround(bounded(scene, generationsId(info), info.generations, 0.0, mostOf(system))));
}

// The angle of a turn, in degrees.
double angleOf(const Scene& scene) {
    const SystemInfo& info = systemInfo(systemOf(scene));
    return bounded(scene, angleId(info), info.angle, 1.0, 179.0);
}

uint32_t seedOf(const Scene& scene) {
    return static_cast<uint32_t>(bounded(scene, "seed", 0.0, 0.0, 1e6));
}

// A whole number with its thousands marked off: 1,048,576.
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
    int system = -1, generations = -1;
    double angle = 0.0;
    uint32_t seed = 0;
    std::vector<float> points;  // eight numbers a line: see kit/LineCanvas.h
    size_t lines = 0;
    double step = 1.0;  // how long one of the turtle's steps is, in the drawing's units
    bool branches = false;
    int serial = 0;  // goes up each time it is made again
};

class LSystemsModule final : public Module {
public:
    LSystemsModule() { buildParams(); }

    const ModuleInfo& info() const override { return info_; }
    const std::vector<ParamSpec>& params() const override { return params_; }
    std::string note(const Scene& scene) const override { return systemInfo(systemOf(scene)).page; }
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

    // Two scenes of the same word, read with the same angle, are the same thing, more or less grown:
    // the view may fly from one to the other. Another angle, or another throw of the dice, is
    // another drawing with nothing to fly across.
    bool samePicture(const Scene& a, const Scene& b) const override {
        return systemOf(a) == systemOf(b) && angleOf(a) == angleOf(b) && seedOf(a) == seedOf(b);
    }

    // No closer than a few of the turtle's steps: there is nothing smaller to see. (And no closer
    // than single precision, which the card places the lines with, can hold steady.)
    double shortestView(RenderContext&, const Scene& scene, int pictureHeight) const override {
        const Made& made = madeFor(scene, 0);
        return std::min(std::max({3.0 * made.step, 0.002, pictureHeight * 2e-6}), 1.0);
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button == "drawButton") scene.params["drawn"] = 0.0;
        if (button == "growButton") scene.params["seed"] = std::fmod(seedOf(scene) + 1.0, 1e6);
        if (button == "ownAngleButton") {
            const SystemInfo& info = systemInfo(systemOf(scene));
            scene.params[angleId(info)] = info.angle;
        }
    }

    // The scene's clock is how much of the drawing has been drawn, from 0 to 1: it only runs while
    // the turtle is at work.
    bool animate(Scene& scene, double seconds) override {
        const double drawn = bounded(scene, "drawn", 1.0, 0.0, 1.0);
        if (drawn >= 1.0) return false;
        scene.params["drawn"] = std::min(drawn + std::max(seconds, 0.0) / kDrawSeconds, 1.0);
        return true;
    }
    void later(Scene& scene, double seconds) const override {
        scene.params["drawn"] = std::min(bounded(scene, "drawn", 1.0, 0.0, 1.0) + std::max(seconds, 0.0) / kDrawSeconds, 1.0);
    }

    Readout readout(const Scene& scene) const override {
        const SystemInfo& info = systemInfo(systemOf(scene));
        Readout readout;
        readout.lines.push_back(std::string("Starts as ") + info.start);
        for (size_t i = 0; i < info.rules.size(); ++i) {
            const Rule& rule = info.rules[i];
            if (i > 0 && info.rules[i - 1].letter == rule.letter) continue;  // said with the first
            std::string line = std::string("Each ") + rule.letter + " becomes ";
            size_t ways = 0;
            for (const Rule& other : info.rules) ways += other.letter == rule.letter ? 1 : 0;
            if (ways > 1 && info.byChance) {
                line += "one of these, by chance:";
                for (const Rule& other : info.rules)
                    if (other.letter == rule.letter) line += std::string(" ") + other.becomes;
            } else {
                line += rule.becomes;
            }
            readout.lines.push_back(line);
        }
        const double angle = angleOf(scene);
        if (std::fabs(angle - info.angle) > 1e-9) {
            char turning[96];
            std::snprintf(turning, sizeof(turning), "Turning %.4g degrees. The rules' own angle is %.4g.", angle, info.angle);
            readout.lines.push_back(turning);
        }
        const int generations = generationsOf(scene);
        // (For a plant grown by chance the count is of the one in the window, if it is that one.)
        const Made& window = made_[0];
        const bool known = !info.byChance || (window.any && window.system == systemOf(scene) && window.generations == generations &&
                                              window.seed == seedOf(scene));
        const double lines = info.byChance ? static_cast<double>(window.lines) : linesAfter(info, generations);
        std::string line = counted(generations) + (generations == 1 ? " generation" : " generations");
        if (known)
            line += lines == 0.0 ? ": nothing to draw yet." : ": " + counted(lines) + (lines == 1.0 ? " line." : " lines.");
        else
            line += ".";
        readout.lines.push_back(line);
        return readout;
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        const int surface = frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0;
        const Made& made = madeFor(scene, surface);

        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        // What the colours go by: 0 is "whichever suits", which is the branch for a thing that
        // branches and how far along for one that does not.
        const int asked = static_cast<int>(bounded(scene, "colourBy", 0.0, 0.0, 3.0));
        const int colourBy = asked == 0 ? (made.branches ? 1 : 0) : asked - 1;
        const bool round = colourBy == 2;  // a direction: once round is once round the palette

        LineJob job;
        job.points = made.points.data();
        job.lines = made.lines;
        job.from = &made;
        job.serial = made.serial;
        const double drawn = bounded(scene, "drawn", 1.0, 0.0, 1.0);
        job.shown = static_cast<size_t>(std::floor(drawn * static_cast<double>(made.lines) + 0.5));
        job.thickness = static_cast<float>(bounded(scene, "thickness", 1.0, 0.25, 4.0));
        job.colourBy = colourBy;
        job.colourStart = static_cast<float>((offset - std::floor(offset)) + (round ? 0.0 : kColourStart));
        job.colourSpan = static_cast<float>((round ? 1.0 : kColourSpan) / colour.stretch);
        job.brightness = static_cast<float>(bounded(scene, "brightness", 1.0, 0.1, 10.0));
        return canvas_.render(context, job, scene.view, scene.colour, frame);
    }

private:
    // The drawing a scene asks for, made again only if it is not the one in hand. Each of the
    // module's pictures keeps its own, so that a picture being saved and the one in the window do
    // not make each other's again.
    const Made& madeFor(const Scene& scene, int surface) const {
        Made& made = made_[surface];
        const int system = systemOf(scene), generations = generationsOf(scene);
        const double angle = angleOf(scene);
        const SystemInfo& info = systemInfo(system);
        const uint32_t seed = info.byChance ? seedOf(scene) : 0;
        if (made.any && made.system == system && made.generations == generations && made.angle == angle && made.seed == seed) return made;

        // The word is the same whatever the angle: it is kept, for the angle's slider.
        if (wordSystem_ != system || wordGenerations_ != generations || wordSeed_ != seed) {
            word_ = rewritten(info, generations, seed);
            wordSystem_ = system;
            wordGenerations_ = generations;
            wordSeed_ = seed;
        }
        const Drawing drawing = drawn(info, word_.letters, angle);
        const Fit fit = fitOf(drawing);

        made.any = true;
        made.system = system;
        made.generations = generations;
        made.angle = angle;
        made.seed = seed;
        made.lines = drawing.lines.size();
        made.step = fit.step;
        made.branches = drawing.deepest > 0;
        ++made.serial;
        made.points.resize(8 * made.lines);
        // How wide the lines at each depth of branching are.
        std::vector<float> widths(static_cast<size_t>(drawing.deepest) + 1);
        for (size_t depth = 0; depth < widths.size(); ++depth)
            widths[depth] = static_cast<float>(halfWidthOf(info, drawing, fit, static_cast<int>(depth)));
        float* out = made.points.data();
        const double count = static_cast<double>(made.lines), deepest = std::max(drawing.deepest, 1);
        for (size_t i = 0; i < made.lines; ++i, out += 8) {
            const Line& line = drawing.lines[i];
            out[0] = static_cast<float>((line.fromX - fit.middleX) * fit.step);
            out[1] = static_cast<float>((line.fromY - fit.middleY) * fit.step);
            out[2] = static_cast<float>((line.toX - fit.middleX) * fit.step);
            out[3] = static_cast<float>((line.toY - fit.middleY) * fit.step);
            out[4] = static_cast<float>((static_cast<double>(i) + 0.5) / count);
            out[5] = static_cast<float>(line.depth / deepest);
            out[6] = line.heading / 360.0f;
            out[7] = widths[static_cast<size_t>(line.depth)];
        }
        return made;
    }

    void buildParams() {
        ParamSpec system;
        system.id = "system";
        system.label = "Grow";
        system.help = "Which word and rules to start from. The curves come first, then the plants.";
        system.kind = ParamSpec::Kind::Choice;
        for (int i = 0; i < systemCount(); ++i) system.choices.push_back(systemInfo(i).name);
        system.highest = systemCount() - 1;
        system.start = kOpeningSystem;
        system.resetsView = true;
        params_.push_back(system);

        for (int i = 0; i < systemCount(); ++i) {
            const SystemInfo& info = systemInfo(i);
            ParamSpec generations;
            generations.id = generationsId(info);
            generations.label = "Generations";
            generations.help =
                "How many times the rules are used. Each time, every letter of the word is swapped for what its rule says, so the "
                "word grows fast, and the picture with it. 0 is the word it starts as.";
            generations.kind = ParamSpec::Kind::Whole;
            generations.lowest = 0.0;
            generations.highest = mostOf(i);
            generations.start = info.generations;
            generations.showWith = "system";
            generations.showWithValue = i;
            params_.push_back(generations);

            ParamSpec angle;
            angle.id = angleId(info);
            angle.label = "Angle";
            angle.help =
                "How far the turtle turns at each + and - in the word, in degrees. It starts at the angle that belongs to the "
                "rules; a little either way and the same word draws something quite different.";
            angle.lowest = 1.0;
            angle.highest = 179.0;
            angle.start = info.angle;
            angle.showWith = "system";
            angle.showWithValue = i;
            params_.push_back(angle);
        }

        ParamSpec own;
        own.id = "ownAngleButton";
        own.label = "The rules' own angle";
        own.help = "Puts Angle back to the one that belongs to these rules.";
        own.kind = ParamSpec::Kind::Button;
        params_.push_back(own);

        ParamSpec grow;
        grow.id = "growButton";
        grow.label = "Grow another";
        grow.help = "Grows the plant again from the same rules. Chance picks differently, so no two are alike.";
        grow.kind = ParamSpec::Kind::Button;
        for (int i = 0; i < systemCount(); ++i) {
            if (!systemInfo(i).byChance) continue;
            grow.showWith = "system";
            grow.showWithValue = i;
        }
        params_.push_back(grow);

        ParamSpec draw;
        draw.id = "drawButton";
        draw.label = "Draw it again";
        draw.help = "Watch the turtle draw the picture from its first line to its last.";
        draw.kind = ParamSpec::Kind::Button;
        params_.push_back(draw);

        ParamSpec thickness;
        thickness.id = "thickness";
        thickness.label = "Line width";
        thickness.help = "How broad the lines are. Their width belongs to the drawing, not the screen, so they broaden as you zoom in.";
        thickness.lowest = 0.25;
        thickness.highest = 4.0;
        thickness.start = 1.0;
        thickness.logarithmic = true;
        params_.push_back(thickness);

        ParamSpec brightness;
        brightness.id = "brightness";
        brightness.label = "Brightness";
        brightness.help = "Where the lines are too fine and too many to tell apart they show as a glow. This makes it stronger or fainter.";
        brightness.lowest = 0.1;
        brightness.highest = 10.0;
        brightness.start = 1.0;
        brightness.logarithmic = true;
        params_.push_back(brightness);

        ParamSpec colourBy;
        colourBy.id = "colourBy";
        colourBy.label = "Colour by";
        colourBy.help =
            "What a line's colour says about it: how far along the drawing it comes, how many branches off the trunk it is, or "
            "which way it points. Whichever suits is the branch for plants and how far along for curves.";
        colourBy.kind = ParamSpec::Kind::Choice;
        colourBy.choices = {"Whichever suits", "How far along", "How deep the branch", "Which way it points"};
        colourBy.highest = 3.0;
        params_.push_back(colourBy);

        // Kept in the scene, with no control of their own. The seed says which plant chance grew.
        ParamSpec seed;
        seed.id = "seed";
        seed.label = "Which one chance grew";
        seed.kind = ParamSpec::Kind::Whole;
        seed.highest = 1e6;
        seed.hidden = true;
        params_.push_back(seed);

        // How much of it the turtle has drawn says where the picture is in its story, not which
        // picture it is: it starts again when the system changes.

        ParamSpec drawn;
        drawn.id = "drawn";
        drawn.label = "How much is drawn";
        drawn.highest = 1.0;
        drawn.start = 1.0;
        drawn.hidden = true;
        drawn.aboutView = true;
        params_.push_back(drawn);
    }

    ModuleInfo info_{"lsystems", "Plants and curves",
                     "A short word, and a rule for rewriting it, used over and over. A turtle draws what the word says."};
    std::vector<ParamSpec> params_;

    // What was last made for each of the module's pictures (made when asked for, by whoever asks).
    mutable Made made_[Frame::kSurfaces];
    mutable Word word_;
    mutable int wordSystem_ = -1, wordGenerations_ = -1;
    mutable uint32_t wordSeed_ = 0;

    LineCanvas canvas_;
};

}  // namespace
}  // namespace uc::modules::lsystems

namespace uc::modules {

void register_lsystems(ModuleRegistry& registry) {
    registry.add(std::make_unique<lsystems::LSystemsModule>());
}

}  // namespace uc::modules
