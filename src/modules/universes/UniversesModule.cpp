// Toy universes: cellular automata. A world of cells lives on the graphics card and is stepped
// there, a generation at a time (step.hlsl); show.hlsl draws it. The rules are in Rules.h.
//
// A world is fixed by its rule, its start and how many generations it has run: the scene holds
// those and nothing else, so a bookmark, a poster or a frame of a video is made again by running
// the world from its start. The module keeps a world for each picture it is asked for (the
// window's, one being saved) and carries each on from where it had got to when it can.
//
// The one thing a scene does not hold is what has been drawn on the window's world with the
// mouse (Module::stroke): that is in the world on the card and nowhere else. A picture saved
// of such a world is made from a copy of it; a bookmark of it comes back as the world was
// before it was drawn on.
#include "Rules.h"

#include "core/Log.h"
#include "kit/Module.h"
#include "kit/Palette.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

namespace uc::modules::universes {
namespace {

const int kPaletteWidth = 1024;
struct Size {
    int width, height;
    const char* name;
};
const Size kSizes[] = {{256, 144, "256 x 144"}, {512, 288, "512 x 288"}, {1024, 576, "1024 x 576"}, {2048, 1152, "2048 x 1152"}};
const int kSizeCount = static_cast<int>(sizeof(kSizes) / sizeof(kSizes[0]));
const double kMostGenerations = 1e9;
const double kClosest = 12.0;      // the shortest view, in cells
const int kStepsAtOnce = 8;        // generations between looks at the clock, when catching up
const double kCountGap = 0.1;      // the live cells of a running world are counted this often, in seconds
const size_t kGraphLength = 240;   // and this many counts are kept for the graph
const double kMostAhead = 30.0;    // the clock waits for a card that is at least this many generations behind
const size_t kMostPending = 2048;  // touches of the brush waiting to be put on the card: no more are kept

// Must match the Rule buffer in step.hlsl.
struct StepConstants {
    int32_t size[2];
    uint32_t family, birth;
    uint32_t survive, brain;
    int32_t glow, states;
    int32_t threshold;
    uint32_t eight;
    int32_t recovery;
    uint32_t spare;
};
static_assert(sizeof(StepConstants) == 48, "must match the Rule buffer in step.hlsl");

// Must match the Brush buffer in step.hlsl.
struct BrushConstants {
    int32_t from[2];
    int32_t along[2];
    int32_t radius, value;
    int32_t spare[2];
};
static_assert(sizeof(BrushConstants) == 32, "must match the Brush buffer in step.hlsl");

// Must match the Show buffer in show.hlsl.
struct ShowConstants {
    int32_t middleCell[2];
    float middleWithin[2];
    float frameSize[2];
    float cellsPerPixel, offset;
    float stretch;
    uint32_t family;
    int32_t states, taps;
    int32_t size[2];
    float gridLine;
    int32_t recovery;
    int32_t glow;
    int32_t spare[3];
};
static_assert(sizeof(ShowConstants) == 80, "must match the Show buffer in show.hlsl");

double within(double value, double lowest, double highest) {
    return value >= lowest ? (value <= highest ? value : highest) : lowest;  // (anything not a number comes out lowest)
}
int whole(const Scene& scene, const char* id, double fallback, double lowest, double highest) {
    return static_cast<int>(within(std::round(scene.param(id, fallback)), lowest, highest));
}

std::string numbers(std::initializer_list<double> values) {
    std::string text;
    char one[32];
    for (double value : values) {
        std::snprintf(one, sizeof(one), "%.17g,", value);
        text += one;
    }
    return text;
}

// A whole number with its thousands marked off: 12,345.
std::string counted(long long value) {
    std::string digits = std::to_string(value < 0 ? -value : value), text;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) text += ',';
        text += digits[i];
    }
    return value < 0 ? "-" + text : text;
}

Family familyOf(const Scene& scene) {
    return static_cast<Family>(whole(scene, "family", 0.0, 0.0, 2.0));
}
const Size& sizeOf(const Scene& scene) {
    return kSizes[whole(scene, "size", 1.0, 0.0, kSizeCount - 1)];
}
Setup setupOf(const Scene& scene) {
    Setup setup;
    Rule& rule = setup.rule;
    rule.family = familyOf(scene);
    const NamedRule& named = kLifeRules[whole(scene, "rule", 0.0, 0.0, kLifeRuleCount - 1)];
    lifeRule(named.text, rule.birth, rule.survive);
    rule.brain = named.brain;
    rule.glow = whole(scene, "glow", 12.0, 0.0, 120.0);
    rule.states = whole(scene, "states", 14.0, 3.0, 24.0);
    rule.eight = scene.param("neighbours", 0.0) >= 0.5;
    rule.threshold = whole(scene, "threshold", 1.0, 1.0, rule.eight ? 8.0 : 4.0);
    rule.recovery = whole(scene, "recovery", 6.0, 1.0, 30.0);
    const Size& size = sizeOf(scene);
    setup.width = size.width;
    setup.height = size.height;
    setup.seed = static_cast<uint32_t>(whole(scene, "seed", 1.0, 1.0, 9999.0));
    setup.start = static_cast<Start>(whole(scene, "start", 0.0, 0.0, 4.0));
    setup.density = within(scene.param("density", 0.3), 0.0, 0.99);
    setup.restarts = whole(scene, "restarts", 0.0, 0.0, 1e6);
    return setup;
}
// The brush's reach, in cells either side of its line (0: the line alone); and whether dragging
// on the picture draws.
int brushOf(const Scene& scene) {
    return whole(scene, "brush", 3.0, 1.0, kBroadestBrush + 1.0) - 1;
}
bool drawnOn(const Scene& scene) {
    return scene.param("draw", 0.0) >= 0.5;
}

// Differs whenever the world would, at the same generation. (The glow is left out: it is only for
// looking at, and a world need not start again because it was changed.)
// Take care in changing what goes into it: bookmarks keep a number made from it (markOf), and one
// whose number no longer fits opens at generation 0.
std::string keyOf(const Setup& setup) {
    const Rule& rule = setup.rule;
    std::string key = numbers({static_cast<double>(rule.family), static_cast<double>(setup.width), static_cast<double>(setup.height),
                               static_cast<double>(setup.seed)});
    switch (rule.family) {
    case Family::Life:
        key += numbers({static_cast<double>(rule.birth), static_cast<double>(rule.survive), rule.brain ? 1.0 : 0.0,
                        static_cast<double>(setup.start), setup.start == Start::Soup || setup.start == Start::Patch ? setup.density : 0.0});
        break;
    case Family::Cyclic:
        key += numbers({static_cast<double>(rule.states), static_cast<double>(rule.threshold), rule.eight ? 1.0 : 0.0});
        break;
    default:
        key += numbers({rule.eight ? 1.0 : 0.0, static_cast<double>(rule.recovery), setup.density});
        break;
    }
    // (Left out while it is 0, so that bookmarks made before it was counted keep their marks.)
    if (setup.restarts > 0) key += numbers({static_cast<double>(setup.restarts)});
    return key;
}

// A number for the scene's world, kept in the scene (the hidden setting "mark"), so that `tidy`
// can tell when a setting has made it another world: 1 to 16,777,215, exact in a double.
double markOf(const Scene& scene) {
    uint32_t hash = 2166136261U;
    for (const char c : keyOf(setupOf(scene))) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619U;
    return 1.0 + hash % 16777215U;
}

long long generationOf(const Scene& scene) {
    return static_cast<long long>(std::floor(within(scene.param("generation", 0.0), 0.0, kMostGenerations)));
}
double speedOf(const Scene& scene) {
    return within(scene.param("speed", 12.0), 1.0, 500.0);
}

}  // namespace

class UniversesModule final : public Module {
public:
    UniversesModule() { declareParams(); }

    const ModuleInfo& info() const override { return info_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.view = openingView(scene);
        scene.colour.palette = "Ember";
        return scene;
    }

    const std::vector<ParamSpec>& params() const override { return params_; }

    // The view is measured in cells, from the world's middle: as it opens, the whole world's height.
    View2D openingView(const Scene& scene) const override { return View2D{0.0, 0.0, static_cast<double>(sizeOf(scene).height)}; }

    double shortestView(RenderContext&, const Scene&, int) const override { return kClosest; }

    void tidy(Scene& scene) const override {
        // (Read before the settings left out are filled in: a scene with no mark has none.)
        const double had = scene.param("mark", 0.0);
        Module::tidy(scene);
        // (With four neighbours, no more than four can be of the next colour.)
        if (scene.param("neighbours", 0.0) < 0.5) scene.params["threshold"] = std::min(scene.param("threshold", 1.0), 4.0);
        // A setting that makes it another world (the rule, the start number...) starts that world's
        // clock: a world is not joined part of the way through. (A scene that has no mark yet,
        // such as a place to visit, is taken as it comes.)
        const double mark = markOf(scene);
        if (had >= 1.0 && had != mark) scene.params["generation"] = 0.0;
        scene.params["mark"] = mark;
    }

    // The same kind of world on the same grid: its start, its speed and how far it has run may
    // differ, and the view carries over.
    bool samePicture(const Scene& a, const Scene& b) const override {
        for (const char* id : {"family", "size"})
            if (a.param(id, 0.0) != b.param(id, 0.0)) return false;
        switch (familyOf(a)) {
        case Family::Life:
            return a.param("rule", 0.0) == b.param("rule", 0.0) && a.param("start", 0.0) == b.param("start", 0.0);
        case Family::Cyclic:
            return a.param("states", 0.0) == b.param("states", 0.0) && a.param("threshold", 0.0) == b.param("threshold", 0.0) &&
                   a.param("neighbours", 0.0) == b.param("neighbours", 0.0);
        default:
            return a.param("neighbours", 0.0) == b.param("neighbours", 0.0) && a.param("recovery", 0.0) == b.param("recovery", 0.0);
        }
    }

    bool smoothsItself() const override { return true; }
    bool coloursInBands() const override { return false; }
    // An empty cell is the palette's dark start, except in a cyclic world, whose colours are a
    // circle like the palette's and may drift round it.
    bool coloursDrift(const Scene& scene) const override { return familyOf(scene) == Family::Cyclic; }

    std::string note(const Scene& scene) const override {
        switch (familyOf(scene)) {
        case Family::Life:
            return "life";
        case Family::Cyclic:
            return "cyclic";
        default:
            return "excitable";
        }
    }

    // The scene's clock is its generation, kept with a fraction so that slow speeds add up.
    bool animate(Scene& scene, double seconds) override {
        if (scene.param("running", 1.0) < 0.5 || !(seconds > 0.0)) return false;
        const double before = within(scene.param("generation", 0.0), 0.0, kMostGenerations);
        // A card that cannot keep up (or has a long way to catch up) is waited for, so that the
        // picture does not fall further and further behind the clock.
        if (shownGeneration_ >= 0 && before - static_cast<double>(shownGeneration_) > std::max(speedOf(scene), kMostAhead) &&
            shownKey_ == keyOf(setupOf(scene)))
            return true;
        const double after = std::min(before + std::min(seconds, 0.1) * speedOf(scene), kMostGenerations);
        scene.params["generation"] = after;
        return std::floor(after) != std::floor(before);
    }

    void later(Scene& scene, double seconds) const override {
        if (scene.param("running", 1.0) < 0.5 || !(seconds > 0.0)) return;
        scene.params["generation"] =
            std::min(within(scene.param("generation", 0.0), 0.0, kMostGenerations) + seconds * speedOf(scene), kMostGenerations);
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button == "step") {
            scene.params["running"] = 0.0;
            scene.params["generation"] = std::min(static_cast<double>(generationOf(scene)) + 1.0, kMostGenerations);
        } else if (button == "again") {
            scene.params["generation"] = 0.0;
            // (Counted, so that a world drawn on at generation 0 is made afresh: see Setup.)
            scene.params["restarts"] = std::fmod(within(scene.param("restarts", 0.0), 0.0, 1e6) + 1.0, 1e6);
            scene.params["mark"] = markOf(scene);
        } else if (button == "another") {
            // (A walk that goes through every start before it comes back to this one.)
            const uint32_t seed = static_cast<uint32_t>(whole(scene, "seed", 1.0, 1.0, 9999.0));
            scene.params["seed"] = 1.0 + ((seed - 1U) * 3334U + 5741U) % 9999U;
            scene.params["generation"] = 0.0;
            scene.params["mark"] = markOf(scene);
        }
    }

    // ---- Drawing on the world ----
    // The brush is as broad as its setting says, and half a cell more (see Rules.h).
    double brush(const Scene& scene) const override { return drawnOn(scene) ? brushOf(scene) + 0.5 : 0.0; }

    // (A blank page, or a pond with nothing in it, is for drawing on.)
    bool showsByItself(const Scene& scene) const override {
        const Setup setup = setupOf(scene);
        if (setup.rule.family == Family::Life) return setup.start != Start::Nothing;
        return setup.rule.family != Family::Excitable || setup.density > 0.0;
    }

    // A stroke is kept as touches of the brush until the window's picture is next drawn, which
    // is when they are put on the card.
    void stroke(Scene& scene, const Stroke& stroke) override {
        if (!drawnOn(scene)) return;
        const Setup setup = setupOf(scene);
        const std::string key = keyOf(setup);
        if (key != pendingKey_) pending_.clear();  // (touches meant for another world)
        pendingKey_ = key;
        int value = 0;
        switch (setup.rule.family) {
        case Family::Life:
            value = stroke.rubbing ? 0 : kAlive;
            break;
        case Family::Cyclic:
            // Each new stroke is of the next colour round the circle.
            if (stroke.begins && !stroke.rubbing) colour_ = (colour_ + 1) % setup.rule.states;
            value = stroke.rubbing ? 0 : colour_ % setup.rule.states;
            break;
        default:
            value = stroke.rubbing ? kResting : kExcited;
            break;
        }
        // (The picture is measured in cells from the world's middle, upwards; the brush in cells
        // across and down from its top left corner.)
        dabsFor(stroke.fromX + 0.5 * setup.width, 0.5 * setup.height - stroke.fromY, stroke.toX + 0.5 * setup.width,
                0.5 * setup.height - stroke.toY, brushOf(scene), value, setup.width, setup.height, pending_);
        if (pending_.size() > kMostPending) pending_.erase(pending_.begin(), pending_.end() - static_cast<long long>(kMostPending));
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const Setup setup = setupOf(scene);
        const long long wanted = generationOf(scene);
        std::string line = "Generation " + counted(wanted) + ".";
        if (shownGeneration_ >= 0 && shownGeneration_ < wanted && shownKey_ == keyOf(setup))
            line = "Generation " + counted(shownGeneration_) + ", on the way to " + counted(wanted) + ".";
        readout.lines.push_back(line);
        if (drawnOn(scene))
            readout.lines.push_back(
                "Drag on the picture to draw, and with the right button to rub out. The wheel, + and - and the arrow keys still move the "
                "view.");
        if (worlds_[0].drawn > 0 && worlds_[0].key == keyOf(setup))
            readout.lines.push_back("Drawn on by hand. Start again gives the world as it was before.");
        if (setup.rule.family == Family::Cyclic || counts_.empty() || shownKey_ != keyOf(setup)) return readout;
        const double cells = static_cast<double>(setup.width) * setup.height;
        char share[48];
        std::snprintf(share, sizeof(share), " (%.1f%% of the world).", 100.0 * counts_.back() / cells);
        readout.lines.push_back(counted(static_cast<long long>(counts_.back())) +
                                (setup.rule.family == Family::Life ? " cells alive" : " cells excited") + share);
        if (counts_.size() < 2) return readout;
        readout.graph = counts_;
        readout.graphCaption = setup.rule.family == Family::Life ? "live cells, lately" : "excited cells, lately";
        return readout;
    }

    // What step.hlsl has made of the scene's world at its generation, one number a pixel: the
    // number in the cell under the pixel's middle. A picture the world's own size at the opening
    // view is the world itself, cell for pixel.
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        if (coarseness != 1 || width <= 0 || height <= 0 || !ready(context)) return false;
        World world;
        const Setup setup = setupOf(scene);
        // (The window's world, if it has been drawn on and has not gone past the generation: the
        // field is then of the world as drawn on. Otherwise the world from its start.)
        if (!bring(context, world, setup, generationOf(scene), 1e9, worlds_[0].drawn > 0 ? &worlds_[0] : nullptr)) return false;
        Texture out = context.gpu.createTexture(width, height, DXGI_FORMAT_R32_FLOAT);
        if (!out) return false;
        Frame frame;
        frame.width = width;
        frame.height = height;
        draw(context, world, setup, scene, frame, out.target.Get(), field_->shader.Get());
        std::vector<uint8_t> bytes;
        if (!context.gpu.read(out, bytes)) return false;
        field.resize(static_cast<size_t>(width) * height);
        std::memcpy(field.data(), bytes.data(), field.size() * sizeof(float));
        return true;
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        if (!frame.target || frame.width <= 0 || frame.height <= 0 || !ready(context)) return Drawn::Failed;
        Gpu& gpu = context.gpu;
        const std::string paletteKeyNow = paletteKey(scene.colour);
        if (!palette_ || paletteName_ != paletteKeyNow) {
            palette_ = gpu.createTexture(kPaletteWidth, 1, paletteFor(scene.colour).row(kPaletteWidth));
            paletteName_ = paletteKeyNow;
            if (!palette_) return Drawn::Failed;
        }
        const int surface = frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0;
        World& world = worlds_[surface];
        const Setup setup = setupOf(scene);
        const long long wanted = generationOf(scene);
        const long long before = world.key == keyOf(setup) ? world.generation : -1;
        // (A picture being saved may start from the window's world: see `bring`.)
        if (!bring(context, world, setup, wanted, frame.budgetSeconds, surface == Frame::kExportSurface ? &worlds_[0] : nullptr))
            return Drawn::Failed;
        // What the mouse has drawn since the window's picture was last made goes on its world now.
        if (surface == 0 && !pending_.empty()) {
            if (pendingKey_ == world.key) {
                touch(context, world, setup);
                countedAt_ = -1;  // (the count in the panel is out of date)
            }
            pending_.clear();
        }
        draw(context, world, setup, scene, frame, frame.target, show_->shader.Get());
        // Wait for the card, so that the time this took is known to whoever is counting.
        gpu.finish();
        if (gpu.lost()) return Drawn::Failed;
        if (surface == 0) {
            // For the panel: where the world has got to, and now and then how many cells are on.
            if (shownKey_ != world.key || world.generation < before) counts_.clear();
            shownKey_ = world.key;
            shownGeneration_ = world.generation;
            // A world that has stopped where it was wanted (paused, or stepped by hand) is counted
            // at once, so that the panel's count is of the generation it names; a running one
            // every so often.
            const auto now = std::chrono::steady_clock::now();
            const bool settled = world.generation >= wanted && scene.param("running", 1.0) < 0.5;
            const bool due = std::chrono::duration<double>(now - lastCount_).count() >= kCountGap;
            if (setup.rule.family != Family::Cyclic && (counts_.empty() || (world.generation != countedAt_ && (settled || due)))) {
                lastCount_ = now;
                countedAt_ = world.generation;
                std::vector<uint8_t> cells;
                if (gpu.read(world.cells[world.now], cells)) {
                    if (counts_.size() >= kGraphLength) counts_.erase(counts_.begin());
                    counts_.push_back(static_cast<float>(population(setup.rule, cells)));
                }
            }
        }
        return world.generation >= wanted ? Drawn::Finished : Drawn::Unfinished;
    }

private:
    // A world on the card: two grids of cells, written turn and turn about.
    struct World {
        Texture cells[2];
        int now = 0;  // which of the two holds the present
        std::string key;
        long long generation = -1;
        // 0 until the brush has touched it, and then the number of its latest touch, counted
        // over every world there has been (`touches_`): two worlds with the same number here are
        // the same world, one a copy of the other. A world with any is no longer the one its key
        // and generation name.
        long long drawn = 0;
    };

    bool ready(RenderContext& context) {
        if (library_ != &context.shaders) {
            library_ = &context.shaders;
            copy_ = context.shaders.pixel("modules/universes/step.hlsl", "copyPixel");
            step_ = context.shaders.pixel("modules/universes/step.hlsl", "stepPixel");
            paint_ = context.shaders.pixel("modules/universes/step.hlsl", "paintPixel");
            brushConstants_ = context.gpu.createConstants(sizeof(BrushConstants));
            show_ = context.shaders.pixel("modules/universes/show.hlsl", "showPixel");
            field_ = context.shaders.pixel("modules/universes/show.hlsl", "fieldPixel");
            stepConstants_ = context.gpu.createConstants(sizeof(StepConstants));
            showConstants_ = context.gpu.createConstants(sizeof(ShowConstants));
            for (World& world : worlds_) world = World{};
            palette_ = Texture{};
        }
        return copy_->ok() && step_->ok() && paint_->ok() && show_->ok() && field_->ok() && stepConstants_ && showConstants_ &&
               brushConstants_;
    }

    // Brings a world to a generation of a setup: from where it is if it is the same world and not
    // yet that far, from its start otherwise. It stops when `seconds` have gone, with the world as
    // far as it got: the caller sees from World::generation whether that was all the way.
    // `like`, if given, is another world that may be copied when it is the same world and nearer
    // the generation wanted: a picture saved of a world that has run for a day then starts from
    // the window's, and need not run the day again. And it is copied whenever it has been drawn
    // on differently from this one (and has not gone past the generation wanted), since then no
    // running from the start would give it.
    bool bring(RenderContext& context, World& world, const Setup& setup, long long wanted, double seconds, const World* like) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        const std::string key = keyOf(setup);
        const PixelRect all{0, 0, setup.width, setup.height};
        ID3D11ShaderResourceView* none = nullptr;
        const bool afresh = world.key != key || world.generation < 0 || world.generation > wanted;
        const bool borrow = like && like != &world && like->key == key && like->generation >= 0 && like->generation <= wanted &&
                            (afresh || like->generation > world.generation || like->drawn != world.drawn) && like->cells[like->now] &&
                            like->cells[like->now].width == setup.width && like->cells[like->now].height == setup.height;
        if (afresh || borrow) {
            world.generation = -1;  // (until it is whole again: a failure below leaves no half-made world)
            for (Texture& cells : world.cells)
                if (!cells || cells.width != setup.width || cells.height != setup.height) {
                    cells = gpu.createTexture(setup.width, setup.height, DXGI_FORMAT_R8_UINT);
                    if (!cells) return false;
                }
            Texture table;
            if (!borrow) {
                const std::vector<uint8_t> start = startOf(setup);
                table = gpu.createTable(setup.width, setup.height, DXGI_FORMAT_R8_UINT, start.data(), 1);
                if (!table) return false;
            }
            ID3D11ShaderResourceView* from = borrow ? like->cells[like->now].resource.Get() : table.resource.Get();
            device->PSSetShaderResources(0, 1, &from);
            gpu.drawRect(world.cells[0].target.Get(), all, copy_->shader.Get());
            device->PSSetShaderResources(0, 1, &none);
            world.now = 0;
            world.key = key;
            world.generation = borrow ? like->generation : 0;
            world.drawn = borrow ? like->drawn : 0;
        }
        if (world.generation >= wanted) return !gpu.lost();

        setRule(context, setup);
        const auto began = std::chrono::steady_clock::now();
        while (world.generation < wanted) {
            const long long batch = std::min<long long>(wanted - world.generation, kStepsAtOnce);
            for (long long i = 0; i < batch; ++i) {
                ID3D11ShaderResourceView* from = world.cells[world.now].resource.Get();
                device->PSSetShaderResources(0, 1, &from);
                gpu.drawRect(world.cells[1 - world.now].target.Get(), all, step_->shader.Get());
                device->PSSetShaderResources(0, 1, &none);
                world.now = 1 - world.now;
            }
            world.generation += batch;
            if (world.generation >= wanted) break;
            gpu.finish();
            if (gpu.lost()) return false;
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() >= seconds) break;
        }
        return !gpu.lost();
    }

    // Puts the touches of the brush that are waiting on to a world, in the order they were made.
    void touch(RenderContext& context, World& world, const Setup& setup) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        if (!world.cells[0] || !world.cells[1] || world.generation < 0) return;
        setRule(context, setup);  // (the brush's shader reads the world's size from it)
        const PixelRect all{0, 0, setup.width, setup.height};
        ID3D11ShaderResourceView* none = nullptr;
        ID3D11Buffer* buffer = brushConstants_.Get();
        device->PSSetConstantBuffers(1, 1, &buffer);
        for (const Dab& dab : pending_) {
            BrushConstants constants{};
            constants.from[0] = dab.fromX;
            constants.from[1] = dab.fromY;
            constants.along[0] = dab.alongX;
            constants.along[1] = dab.alongY;
            constants.radius = dab.radius;
            constants.value = dab.value;
            gpu.setConstants(brushConstants_.Get(), &constants, sizeof(constants));
            ID3D11ShaderResourceView* from = world.cells[world.now].resource.Get();
            device->PSSetShaderResources(0, 1, &from);
            gpu.drawRect(world.cells[1 - world.now].target.Get(), all, paint_->shader.Get());
            device->PSSetShaderResources(0, 1, &none);
            world.now = 1 - world.now;
            world.drawn = ++touches_;
        }
    }

    // Hands the scene's rule to the card, for step.hlsl.
    void setRule(RenderContext& context, const Setup& setup) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        const Rule& rule = setup.rule;
        StepConstants constants{};
        constants.size[0] = setup.width;
        constants.size[1] = setup.height;
        constants.family = static_cast<uint32_t>(rule.family);
        constants.birth = rule.birth;
        constants.survive = rule.survive;
        constants.brain = rule.brain ? 1U : 0U;
        constants.glow = rule.glow;
        constants.states = rule.states;
        constants.threshold = rule.threshold;
        constants.eight = rule.eight ? 1U : 0U;
        constants.recovery = rule.recovery;
        gpu.setConstants(stepConstants_.Get(), &constants, sizeof(constants));
        ID3D11Buffer* buffer = stepConstants_.Get();
        device->PSSetConstantBuffers(0, 1, &buffer);
    }

    // Draws the world as the scene's view sees it, with show.hlsl's `shader`.
    void draw(RenderContext& context, const World& world, const Setup& setup, const Scene& scene, const Frame& frame,
              ID3D11RenderTargetView* target, ID3D11PixelShader* shader) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        const double cellsPerPixel = within(scene.view.height, 1e-3, 1e9) / frame.height;
        // The frame's middle, in cells across and down from the world's top left corner, brought
        // inside the world (its edges join up, so the picture repeats beyond them).
        const Point2D centre = centreOf(scene.view);
        double across = centre.x + 0.5 * setup.width, down = 0.5 * setup.height - centre.y;
        across -= std::floor(across / setup.width) * setup.width;
        down -= std::floor(down / setup.height) * setup.height;
        ShowConstants constants{};
        constants.middleCell[0] = static_cast<int32_t>(std::floor(across));
        constants.middleCell[1] = static_cast<int32_t>(std::floor(down));
        constants.middleWithin[0] = static_cast<float>(across - std::floor(across));
        constants.middleWithin[1] = static_cast<float>(down - std::floor(down));
        constants.frameSize[0] = static_cast<float>(frame.width);
        constants.frameSize[1] = static_cast<float>(frame.height);
        constants.cellsPerPixel = static_cast<float>(cellsPerPixel);
        constants.offset = static_cast<float>(offset - std::floor(offset));
        constants.stretch = static_cast<float>(colour.stretch);
        constants.family = static_cast<uint32_t>(setup.rule.family);
        constants.states = setup.rule.states;
        constants.recovery = setup.rule.recovery;
        constants.glow = setup.rule.glow;
        // Enough looks across a pixel to smooth a cell's edge, and to meet every cell under a
        // pixel that covers several.
        constants.taps = static_cast<int32_t>(within(std::ceil(cellsPerPixel * 2.0), 3.0, 8.0));
        constants.size[0] = setup.width;
        constants.size[1] = setup.height;
        // Lines between cells come in as a cell grows from 6 pixels wide to 14.
        constants.gridLine = static_cast<float>(0.5 * within((1.0 / cellsPerPixel - 6.0) / 8.0, 0.0, 1.0));
        gpu.setConstants(showConstants_.Get(), &constants, sizeof(constants));
        ID3D11Buffer* buffer = showConstants_.Get();
        device->PSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* inputs[2] = {world.cells[world.now].resource.Get(), palette_ ? palette_.resource.Get() : nullptr};
        device->PSSetShaderResources(0, 2, inputs);
        ID3D11SamplerState* sampler = gpu.linearWrapSampler();
        device->PSSetSamplers(0, 1, &sampler);
        gpu.drawRect(target, {0, 0, frame.width, frame.height}, shader);
        ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
        device->PSSetShaderResources(0, 2, none);
    }

    void declareParams() {
        ParamSpec family;
        family.id = "family";
        family.label = "Kind of world";
        family.help =
            "Life and its kin: cells alive or dead. Cyclic: colours that eat each other in a circle. "
            "Excitable: waves that cannot go back the way they came.";
        family.kind = ParamSpec::Kind::Choice;
        family.choices = {"Life and its kin", "Cyclic", "Excitable"};
        family.highest = 2.0;
        family.resetsView = true;
        params_.push_back(family);

        ParamSpec rule;
        rule.id = "rule";
        rule.label = "Rule";
        rule.help =
            "Which rule the cells live by. All but the last differ from Life only in how many neighbours bring a cell "
            "to life or keep it alive; Brian's Brain has cells that are dying as well.";
        rule.kind = ParamSpec::Kind::Choice;
        for (const NamedRule& named : kLifeRules) rule.choices.push_back(named.name);
        rule.highest = kLifeRuleCount - 1;
        rule.showWith = "family";
        rule.showWithValue = 0.0;
        rule.resetsView = true;
        params_.push_back(rule);

        ParamSpec start;
        start.id = "start";
        start.label = "Starts as";
        start.help =
            "What the world holds at generation 0: cells scattered everywhere, a small scattered patch in the "
            "middle, a famous pattern from Life, or nothing at all, for you to draw on.";
        start.kind = ParamSpec::Kind::Choice;
        start.choices = {"A soup", "A patch in the middle", "The R-pentomino", "A glider gun", "Nothing: yours to draw on"};
        start.highest = 4.0;
        start.showWith = "family";
        start.showWithValue = 0.0;
        start.resetsView = true;
        params_.push_back(start);

        ParamSpec states;
        states.id = "states";
        states.label = "Colours";
        states.help = "How many colours there are in the circle. Each is eaten by the next, and the last by the first.";
        states.kind = ParamSpec::Kind::Whole;
        states.lowest = 3.0;
        states.highest = 24.0;
        states.start = 14.0;
        states.showWith = "family";
        states.showWithValue = 1.0;
        params_.push_back(states);

        ParamSpec threshold;
        threshold.id = "threshold";
        threshold.label = "It takes";
        threshold.help = "How many of a cell's neighbours must be of the next colour for the cell to be eaten.";
        threshold.kind = ParamSpec::Kind::Whole;
        threshold.lowest = 1.0;
        threshold.highest = 8.0;
        threshold.start = 1.0;
        threshold.showWith = "family";
        threshold.showWithValue = 1.0;
        params_.push_back(threshold);

        ParamSpec recovery;
        recovery.id = "recovery";
        recovery.label = "Recovery takes";
        recovery.help =
            "For how many generations a cell that has been excited cannot be excited again. With 1 this is "
            "Greenberg and Hastings' rule; longer, and the waves are further apart.";
        recovery.kind = ParamSpec::Kind::Whole;
        recovery.lowest = 1.0;
        recovery.highest = 30.0;
        recovery.start = 6.0;
        recovery.showWith = "family";
        recovery.showWithValue = 2.0;
        params_.push_back(recovery);

        ParamSpec neighbours;
        neighbours.id = "neighbours";
        neighbours.label = "Neighbours";
        neighbours.help = "Which cells count as a cell's neighbours: the four that share a side with it, or all eight round it.";
        neighbours.kind = ParamSpec::Kind::Choice;
        neighbours.choices = {"Four", "Eight"};
        neighbours.highest = 1.0;
        neighbours.showWith = "family";
        neighbours.showWithValue = 0.0;
        neighbours.showWithout = true;
        params_.push_back(neighbours);

        ParamSpec density;
        density.id = "density";
        density.label = "Filled at the start";
        density.help =
            "The share of cells that are filled where the start is scattered. The R-pentomino and the glider gun are not scattered, and "
            "take no notice of it. At nothing the world starts empty, for you to draw on.";
        density.lowest = 0.0;
        density.highest = 0.99;
        density.start = 0.3;
        density.showWith = "family";
        density.showWithValue = 1.0;
        density.showWithout = true;
        params_.push_back(density);

        ParamSpec glow;
        glow.id = "glow";
        glow.label = "Afterglow";
        glow.help = "For how many generations a cell that has died goes on glowing. It is only for looking at: the rule sees a dead cell.";
        glow.kind = ParamSpec::Kind::Whole;
        glow.lowest = 0.0;
        glow.highest = 120.0;
        glow.start = 12.0;
        glow.showWith = "family";
        glow.showWithValue = 0.0;
        params_.push_back(glow);

        ParamSpec size;
        size.id = "size";
        size.label = "World";
        size.help = "How many cells the world has, across and down. Its edges join up: what leaves on the right comes back on the left.";
        size.kind = ParamSpec::Kind::Choice;
        for (const Size& one : kSizes) size.choices.push_back(one.name);
        size.highest = kSizeCount - 1;
        size.start = 1.0;
        size.resetsView = true;
        params_.push_back(size);

        ParamSpec speed;
        speed.id = "speed";
        speed.label = "Speed";
        speed.help = "Generations a second.";
        speed.lowest = 1.0;
        speed.highest = 500.0;
        speed.start = 12.0;
        speed.logarithmic = true;
        params_.push_back(speed);

        ParamSpec running;
        running.id = "running";
        running.label = "Running";
        running.help = "Untick to stop the clock.";
        running.kind = ParamSpec::Kind::Toggle;
        running.start = 1.0;
        params_.push_back(running);

        ParamSpec stepButton;
        stepButton.id = "step";
        stepButton.label = "One generation";
        stepButton.help = "Stops the clock and moves the world on by one generation.";
        stepButton.kind = ParamSpec::Kind::Button;
        params_.push_back(stepButton);

        ParamSpec again;
        again.id = "again";
        again.label = "Start again";
        again.help = "Back to generation 0, with the same start. What has been drawn on the world is gone.";
        again.kind = ParamSpec::Kind::Button;
        params_.push_back(again);

        ParamSpec seed;
        seed.id = "seed";
        seed.label = "Start number";
        seed.help =
            "Which scattering of cells the world starts with. The same number is always the same start. (The R-pentomino "
            "and the glider gun are not scattered: for them every number is the same.)";
        seed.kind = ParamSpec::Kind::Whole;
        seed.lowest = 1.0;
        seed.highest = 9999.0;
        seed.start = 1.0;
        params_.push_back(seed);

        ParamSpec another;
        another.id = "another";
        another.label = "Another start";
        another.help = "A different scattering of cells, from generation 0.";
        another.kind = ParamSpec::Kind::Button;
        params_.push_back(another);

        ParamSpec drawing;
        drawing.id = "draw";
        drawing.label = "Draw with the mouse";
        drawing.help =
            "Dragging on the picture then draws cells on the world, and dragging with the right button rubs them out. The "
            "wheel, + and - and the arrow keys still move the view. What is drawn is not kept in a bookmark.";
        drawing.kind = ParamSpec::Kind::Toggle;
        params_.push_back(drawing);

        ParamSpec brushSize;
        brushSize.id = "brush";
        brushSize.label = "Brush";
        brushSize.help = "How broad the brush is: 1 draws a line one cell wide, 2 a line three cells wide, and so on.";
        brushSize.kind = ParamSpec::Kind::Whole;
        brushSize.lowest = 1.0;
        brushSize.highest = kBroadestBrush + 1.0;
        brushSize.start = 3.0;
        brushSize.showWith = "draw";
        brushSize.showWithValue = 1.0;
        params_.push_back(brushSize);

        ParamSpec restarts;
        restarts.id = "restarts";
        restarts.label = "Times started again";
        restarts.hidden = true;  // see Setup::restarts
        restarts.lowest = 0.0;
        restarts.highest = 1e6;
        params_.push_back(restarts);

        ParamSpec generation;
        generation.id = "generation";
        generation.label = "Generation";
        generation.hidden = true;  // the clock: worked by Running and the buttons
        generation.lowest = 0.0;
        generation.highest = kMostGenerations;
        params_.push_back(generation);

        ParamSpec mark;
        mark.id = "mark";
        mark.label = "World's mark";
        mark.hidden = true;  // which world the clock belongs to: see markOf
        mark.lowest = 0.0;
        mark.highest = 16777216.0;
        // (It starts as the opening world's own mark, so that the opening scene has one.)
        Scene opening;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) opening.params[spec.id] = spec.start;
        mark.start = markOf(opening);
        params_.push_back(mark);
    }

    ModuleInfo info_{"universes", "Toy universes", "Worlds of cells that live by a simple rule: Life, and others."};
    std::vector<ParamSpec> params_;
    World worlds_[Frame::kSurfaces];
    Texture palette_;
    std::string paletteName_;
    ComPtr<ID3D11Buffer> stepConstants_, showConstants_, brushConstants_;
    // Touches of the brush made since the window's picture was last drawn, the world they were
    // meant for, and the colour a cyclic world's strokes have got to.
    std::vector<Dab> pending_;
    std::string pendingKey_;
    int colour_ = 0;
    long long touches_ = 0;  // every touch of the brush there has been: see World::drawn
    const ShaderLibrary* library_ = nullptr;
    PixelShader* copy_ = nullptr;
    PixelShader* step_ = nullptr;
    PixelShader* paint_ = nullptr;
    PixelShader* show_ = nullptr;
    PixelShader* field_ = nullptr;
    // For the panel: the window's world as last drawn.
    std::string shownKey_;
    long long shownGeneration_ = -1;
    std::vector<float> counts_;
    long long countedAt_ = -1;  // the generation of the last count
    std::chrono::steady_clock::time_point lastCount_{};
};

}  // namespace uc::modules::universes

namespace uc::modules {

void register_universes(ModuleRegistry& registry) {
    registry.add(std::make_unique<universes::UniversesModule>());
}

}  // namespace uc::modules
