// Reaction and diffusion: two chemicals in a world of cells, spreading and reacting, which
// between them make spots, stripes and mazes out of next to nothing (the Gray-Scott model).
// The world lives on the graphics card and is stepped there (step.hlsl); show.hlsl draws it.
// The sums are in Chemistry.h.
//
// A scene holds the recipe (how fast one chemical is fed in and the other taken away), how the
// world starts and how many steps it has run, so a place to visit, a poster or a frame of a
// video is made by running the world from its start. Two things a scene does not hold: what
// has been painted on the window's world with the mouse (Module::stroke), and what the recipe
// was earlier, if it has been changed while the world ran. Both are in the world on the card
// and nowhere else. A picture saved of such a world is made from a copy of it; a bookmark of
// it comes back as the world its settings make from the start.
#include "Chemistry.h"

#include "kit/Module.h"
#include "kit/Palette.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

namespace uc::modules::reaction {
namespace {

const int kPaletteWidth = 1024;
struct Size {
    int width, height;
    const char* name;
};
const Size kSizes[] = {{320, 180, "320 x 180"}, {640, 360, "640 x 360"}, {1280, 720, "1280 x 720"}};
const int kSizeCount = static_cast<int>(sizeof(kSizes) / sizeof(kSizes[0]));
const double kMostSteps = 1e9;
const double kClosest = 12.0;      // the shortest view, in cells
const int kStepsAtOnce = 16;       // steps between looks at the clock, when catching up
const double kCountGap = 0.25;     // how much the pattern covers is measured this often, in seconds
const size_t kGraphLength = 240;   // and this many measures are kept for the graph
const double kMostAhead = 60.0;    // the clock waits for a card that is at least this many steps behind
const size_t kMostPending = 2048;  // touches of the brush waiting to be put on the card: no more are kept
const double kBroadestBrush = 30.0;

// Recipes with names: what each feed and kill gives was looked at before it was named.
struct Pattern {
    const char* name;
    double feed, kill;
};
const Pattern kPatterns[] = {
    {"Spots that divide", 0.0367, 0.0649},
    {"Coral", 0.0545, 0.062},
    {"Mazes", 0.029, 0.057},
    {"Holes", 0.039, 0.058},
    {"Threads", 0.05, 0.065},
    {"Worms", 0.062, 0.063},
    {"Restless spots", 0.018, 0.051},
    {"Flickering spots", 0.014, 0.054},
    {"Turmoil", 0.026, 0.051},
};
const int kOwn = static_cast<int>(sizeof(kPatterns) / sizeof(kPatterns[0]));  // "Your own" comes after them

static_assert(sizeof(Cell) == 8, "a cell is two floats, as the card keeps it");

// Must match the Recipe buffer in step.hlsl.
struct StepConstants {
    int32_t size[2];
    float feed, kill;
};
static_assert(sizeof(StepConstants) == 16, "must match the Recipe buffer in step.hlsl");

// Must match the Brush buffer in step.hlsl.
struct BrushConstants {
    float middle[2];
    float half[2];
    float radius, rubbing;
    float spare[2];
};
static_assert(sizeof(BrushConstants) == 32, "must match the Brush buffer in step.hlsl");

// Must match the Show buffer in show.hlsl.
struct ShowConstants {
    int32_t middleCell[2];
    float middleWithin[2];
    float frameSize[2];
    float cellsPerPixel, offset;
    float stretch, relief;
    int32_t size[2];
    int32_t taps;
    int32_t spare[3];
};
static_assert(sizeof(ShowConstants) == 64, "must match the Show buffer in show.hlsl");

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

const Size& sizeOf(const Scene& scene) {
    return kSizes[whole(scene, "size", 1.0, 0.0, kSizeCount - 1)];
}
Setup setupOf(const Scene& scene) {
    Setup setup;
    const Size& size = sizeOf(scene);
    setup.width = size.width;
    setup.height = size.height;
    setup.seed = static_cast<uint32_t>(whole(scene, "seed", 1.0, 1.0, 9999.0));
    setup.start = static_cast<Start>(whole(scene, "start", 0.0, 0.0, 2.0));
    setup.restarts = whole(scene, "restarts", 0.0, 0.0, 1e6);
    return setup;
}
Recipe recipeOf(const Scene& scene) {
    Recipe recipe;
    recipe.feed = static_cast<float>(within(scene.param("feed", kPatterns[0].feed), 0.0, 0.12));
    recipe.kill = static_cast<float>(within(scene.param("kill", kPatterns[0].kill), 0.03, 0.075));
    return recipe;
}
bool same(const Recipe& a, const Recipe& b) {
    return a.feed == b.feed && a.kill == b.kill;
}
// Whether the scene's world has had this recipe from its start. (The recipe it began with is
// kept in hidden settings by `tidy`; a scene without them, such as a place to visit, is one.)
bool sinceTheStart(const Scene& scene) {
    const double feed = scene.param("feedBorn", -1.0), kill = scene.param("killBorn", -1.0);
    if (!(feed >= 0.0) || !(kill >= 0.0)) return true;
    Recipe born;
    born.feed = static_cast<float>(within(feed, 0.0, 0.12));
    born.kill = static_cast<float>(within(kill, 0.03, 0.075));
    return same(born, recipeOf(scene));
}
// The brush's reach, in cells either side of its line; and whether dragging on the picture paints.
double brushOf(const Scene& scene) {
    return within(std::round(scene.param("brush", 4.0)), 1.0, kBroadestBrush);
}
bool drawnOn(const Scene& scene) {
    return scene.param("draw", 1.0) >= 0.5;
}

// Differs whenever the world's start would, and for each time it has been started again. (The
// recipe is left out: it may be changed while a world runs, and the world carries on.)
// Take care in changing what goes into it: bookmarks keep a number made from it (markOf), and one
// whose number no longer fits opens at step 0.
std::string keyOf(const Setup& setup) {
    return numbers({static_cast<double>(setup.width), static_cast<double>(setup.height), static_cast<double>(setup.seed),
                    static_cast<double>(setup.start), static_cast<double>(setup.restarts)});
}

// A number for the scene's world, kept in the scene (the hidden setting "mark"), so that `tidy`
// can tell when a setting has made it another world: 1 to 16,777,215, exact in a double.
double markOf(const Scene& scene) {
    uint32_t hash = 2166136261U;
    for (const char c : keyOf(setupOf(scene))) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619U;
    return 1.0 + hash % 16777215U;
}

long long stepsOf(const Scene& scene) {
    return static_cast<long long>(std::floor(within(scene.param("generation", 0.0), 0.0, kMostSteps)));
}
double speedOf(const Scene& scene) {
    return within(scene.param("speed", 600.0), 10.0, 3000.0);
}

}  // namespace

class ReactionModule final : public Module {
public:
    ReactionModule() { declareParams(); }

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

    // The view is measured in cells, from the world's middle: as it opens, the whole world's
    // height.
    View2D openingView(const Scene& scene) const override { return View2D{0.0, 0.0, static_cast<double>(sizeOf(scene).height)}; }

    double shortestView(RenderContext&, const Scene&, int) const override { return kClosest; }

    void tidy(Scene& scene) const override {
        // (Read before the settings left out are filled in: a scene with neither has none.)
        const double hadMark = scene.param("mark", 0.0);
        const double hadPattern = scene.param("patternWas", -1.0);
        Module::tidy(scene);
        // A pattern picked by name writes its recipe into Feed and Kill; a recipe moved away
        // from it is "Your own". (So a scene written by hand with its own feed and kill has to
        // say that its pattern is the last one.)
        int pattern = whole(scene, "pattern", 0.0, 0.0, kOwn);
        if (pattern < kOwn) {
            const Pattern& named = kPatterns[pattern];
            if (pattern != hadPattern) {
                scene.params["feed"] = named.feed;
                scene.params["kill"] = named.kill;
            } else if (scene.param("feed", named.feed) != named.feed || scene.param("kill", named.kill) != named.kill) {
                pattern = kOwn;
                scene.params["pattern"] = pattern;
            }
        }
        scene.params["patternWas"] = pattern;
        // A setting that makes it another world (its size, how it starts) starts that world's
        // clock. (A scene that has no mark yet, such as a place to visit, is taken as it comes.)
        const double mark = markOf(scene);
        if (hadMark >= 1.0 && hadMark != mark) scene.params["generation"] = 0.0;
        scene.params["mark"] = mark;
        // The recipe the world began with: the one in hand while the world is at its start (or
        // when the scene does not say). A scene whose recipe is still that one names a world
        // that can be made from its start; one whose recipe has moved since names the window's
        // world carried on. `bring` goes by it to tell a recipe moved as the world ran from
        // another scene altogether (a place to visit, with another recipe and the same start).
        if (stepsOf(scene) <= 0 || !(scene.param("feedBorn", -1.0) >= 0.0) || !(scene.param("killBorn", -1.0) >= 0.0)) {
            scene.params["feedBorn"] = scene.param("feed", kPatterns[0].feed);
            scene.params["killBorn"] = scene.param("kill", kPatterns[0].kill);
        }
    }

    // The same grid: the recipe, the start and how far it has run may differ, and the view
    // carries over.
    bool samePicture(const Scene& a, const Scene& b) const override { return a.param("size", 1.0) == b.param("size", 1.0); }

    bool smoothsItself() const override { return true; }
    bool coloursInBands() const override { return false; }
    // Where there is none of the second chemical is the palette's dark start.
    bool coloursDrift(const Scene&) const override { return false; }

    std::string note(const Scene&) const override { return "reaction"; }

    // The scene's clock is how many steps the world has run, kept with a fraction.
    bool animate(Scene& scene, double seconds) override {
        if (scene.param("running", 1.0) < 0.5 || !(seconds > 0.0)) return false;
        const double before = within(scene.param("generation", 0.0), 0.0, kMostSteps);
        // A card that cannot keep up (or has a long way to catch up) is waited for, so that the
        // picture does not fall further and further behind the clock.
        if (shownSteps_ >= 0 && before - static_cast<double>(shownSteps_) > std::max(speedOf(scene), kMostAhead) &&
            shownKey_ == keyOf(setupOf(scene)))
            return true;
        const double after = std::min(before + std::min(seconds, 0.1) * speedOf(scene), kMostSteps);
        scene.params["generation"] = after;
        return std::floor(after) != std::floor(before);
    }

    void later(Scene& scene, double seconds) const override {
        if (scene.param("running", 1.0) < 0.5 || !(seconds > 0.0)) return;
        scene.params["generation"] =
            std::min(within(scene.param("generation", 0.0), 0.0, kMostSteps) + seconds * speedOf(scene), kMostSteps);
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button == "again") {
            scene.params["generation"] = 0.0;
            // (Counted, so that a world painted on at step 0 is made afresh: see Setup.)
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

    // ---- Painting on the world ----
    // The brush is as broad as its setting says, and half a cell more for its soft edge.
    double brush(const Scene& scene) const override { return drawnOn(scene) ? brushOf(scene) + 0.5 : 0.0; }

    // (An empty dish is for painting on.)
    bool showsByItself(const Scene& scene) const override { return setupOf(scene).start != Start::Nothing; }

    // A stroke is kept as touches of the brush until the window's picture is next drawn, which
    // is when they are put on the card.
    void stroke(Scene& scene, const Stroke& stroke) override {
        if (!drawnOn(scene)) return;
        const Setup setup = setupOf(scene);
        const std::string key = keyOf(setup);
        if (key != pendingKey_) pending_.clear();  // (touches meant for another world)
        pendingKey_ = key;
        // (The picture is measured in cells from the world's middle, upwards; the brush in cells
        // across and down from its top left corner.)
        dabsFor(stroke.fromX + 0.5 * setup.width, 0.5 * setup.height - stroke.fromY, stroke.toX + 0.5 * setup.width,
                0.5 * setup.height - stroke.toY, brushOf(scene), stroke.rubbing, setup.width, setup.height, pending_);
        if (pending_.size() > kMostPending) pending_.erase(pending_.begin(), pending_.end() - static_cast<long long>(kMostPending));
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const Setup setup = setupOf(scene);
        const long long wanted = stepsOf(scene);
        std::string line = "Step " + counted(wanted) + ".";
        if (shownSteps_ >= 0 && shownSteps_ < wanted && shownKey_ == keyOf(setup))
            line = "Step " + counted(shownSteps_) + ", on the way to " + counted(wanted) + ".";
        readout.lines.push_back(line);
        if (drawnOn(scene))
            readout.lines.push_back(
                "Drag on the picture to paint, and with the right button to rub out. The wheel, + and - and the arrow keys still move the "
                "view.");
        if (worlds_[0].drawn > 0 && worlds_[0].key == keyOf(setup))
            readout.lines.push_back("Changed by hand as it ran. Start again gives the world these settings make from the start.");
        if (covers_.empty() || shownKey_ != keyOf(setup)) return readout;
        if (covers_.back() <= 0.0f && setup.start == Start::Nothing && worlds_[0].drawn == 0) {
            readout.lines.push_back("The dish is empty. Paint on it.");
        } else if (covers_.back() <= 0.0f && shownSteps_ > 0) {
            readout.lines.push_back("Nothing is left of the pattern. Paint some more, or move Feed and Kill.");
        } else {
            char share[64];
            std::snprintf(share, sizeof(share), "The pattern covers %.1f%% of the world.", 100.0 * covers_.back());
            readout.lines.push_back(share);
        }
        if (covers_.size() < 2) return readout;
        readout.graph = covers_;
        readout.graphCaption = "how much it covers, lately";
        return readout;
    }

    // What step.hlsl has made of the scene's world at its step, one number a pixel: how much of
    // the second chemical is in the cell under the pixel's middle. A picture the world's own size
    // at the opening view is the world itself, cell for pixel.
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        if (coarseness != 1 || width <= 0 || height <= 0 || !ready(context)) return false;
        World world;
        const Setup setup = setupOf(scene);
        // (The window's world, if it has been changed by hand and has not gone past the step: the
        // field is then of the world as changed. Otherwise the world from its start.)
        if (!bring(context, world, setup, recipeOf(scene), sinceTheStart(scene), stepsOf(scene), 1e9,
                   worlds_[0].drawn > 0 ? &worlds_[0] : nullptr))
            return false;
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
        const long long wanted = stepsOf(scene);
        const long long before = world.key == keyOf(setup) ? world.steps : -1;
        // (A picture being saved may start from the window's world: see `bring`.)
        if (!bring(context, world, setup, recipeOf(scene), sinceTheStart(scene), wanted, frame.budgetSeconds,
                   surface == Frame::kExportSurface ? &worlds_[0] : nullptr))
            return Drawn::Failed;
        // What the mouse has painted since the window's picture was last made goes on its world
        // now.
        if (surface == 0 && !pending_.empty()) {
            if (pendingKey_ == world.key) {
                touch(context, world, setup);
                measuredAt_ = -1;  // (the measure in the panel is out of date)
            }
            pending_.clear();
        }
        draw(context, world, setup, scene, frame, frame.target, show_->shader.Get());
        // Wait for the card, so that the time this took is known to whoever is counting.
        gpu.finish();
        if (gpu.lost()) return Drawn::Failed;
        if (surface == 0) {
            // For the panel: where the world has got to, and now and then how much the pattern
            // covers.
            if (shownKey_ != world.key || world.steps < before) covers_.clear();
            shownKey_ = world.key;
            shownSteps_ = world.steps;
            const auto now = std::chrono::steady_clock::now();
            const bool settled = world.steps >= wanted && scene.param("running", 1.0) < 0.5;
            const bool due = std::chrono::duration<double>(now - lastMeasure_).count() >= kCountGap;
            if (covers_.empty() || ((world.steps != measuredAt_ || measuredAt_ < 0) && (settled || due))) {
                lastMeasure_ = now;
                measuredAt_ = world.steps;
                std::vector<uint8_t> bytes;
                if (gpu.read(world.cells[world.now], bytes)) {
                    std::vector<Cell> cells(bytes.size() / sizeof(Cell));
                    std::memcpy(cells.data(), bytes.data(), cells.size() * sizeof(Cell));
                    if (covers_.size() >= kGraphLength) covers_.erase(covers_.begin());
                    covers_.push_back(static_cast<float>(covered(cells)));
                }
            }
        }
        return world.steps >= wanted ? Drawn::Finished : Drawn::Unfinished;
    }

private:
    // A world on the card: two grids of cells, written turn and turn about.
    struct World {
        Texture cells[2];
        int now = 0;  // which of the two holds the present
        std::string key;
        long long steps = -1;
        Recipe recipe;  // the one it was last stepped with
        Recipe born;    // the one it took its first step with
        // 0 until it has been changed by hand (a touch of the brush, or another recipe part of
        // the way through), and then the number of its latest change, counted over every world
        // there has been (`changes_`): two worlds with the same number here are the same world,
        // one a copy of the other. A world with any is no longer the one its settings and step
        // name.
        long long drawn = 0;
    };

    bool ready(RenderContext& context) {
        if (library_ != &context.shaders) {
            library_ = &context.shaders;
            copy_ = context.shaders.pixel("modules/reaction/step.hlsl", "copyPixel");
            step_ = context.shaders.pixel("modules/reaction/step.hlsl", "stepPixel");
            paint_ = context.shaders.pixel("modules/reaction/step.hlsl", "paintPixel");
            show_ = context.shaders.pixel("modules/reaction/show.hlsl", "showPixel");
            field_ = context.shaders.pixel("modules/reaction/show.hlsl", "fieldPixel");
            stepConstants_ = context.gpu.createConstants(sizeof(StepConstants));
            showConstants_ = context.gpu.createConstants(sizeof(ShowConstants));
            brushConstants_ = context.gpu.createConstants(sizeof(BrushConstants));
            for (World& world : worlds_) world = World{};
            palette_ = Texture{};
        }
        return copy_->ok() && step_->ok() && paint_->ok() && show_->ok() && field_->ok() && stepConstants_ && showConstants_ &&
               brushConstants_;
    }

    // Brings a world to a step of a setup: from where it is if it is the same world and not yet
    // that far, from its start otherwise. It stops when `seconds` have gone, with the world as
    // far as it got: the caller sees from World::steps whether that was all the way.
    // `like`, if given, is another world that may be copied when it is the same world and nearer
    // the step wanted: a picture saved of a world that has run for an hour then starts from the
    // window's. And it is copied whenever it has been changed by hand differently from this one
    // (and has not gone past the step wanted), since then no running from the start would give it.
    // `fromItsStart` says the scene's world has had `recipe` from its first step: a world that
    // began with another is then not the scene's, however alike their settings (a place to visit
    // opened over another, with the same start and another recipe), and is made afresh. A scene
    // whose recipe moved as its world ran says no, and the world in hand carries on with it.
    bool bring(RenderContext& context, World& world, const Setup& setup, const Recipe& recipe, bool fromItsStart, long long wanted,
               double seconds, const World* like) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        const std::string key = keyOf(setup);
        const PixelRect all{0, 0, setup.width, setup.height};
        ID3D11ShaderResourceView* none = nullptr;
        const auto another = [&](const World& w) { return fromItsStart && w.steps > 0 && !same(w.born, recipe); };
        const bool afresh = world.key != key || world.steps < 0 || world.steps > wanted || another(world);
        const bool borrow = like && like != &world && like->key == key && like->steps >= 0 && like->steps <= wanted && !another(*like) &&
                            (afresh || like->steps > world.steps || like->drawn != world.drawn) && like->cells[like->now] &&
                            like->cells[like->now].width == setup.width && like->cells[like->now].height == setup.height;
        if (afresh || borrow) {
            world.steps = -1;  // (until it is whole again: a failure below leaves no half-made world)
            for (Texture& cells : world.cells)
                if (!cells || cells.width != setup.width || cells.height != setup.height) {
                    cells = gpu.createTexture(setup.width, setup.height, DXGI_FORMAT_R32G32_FLOAT);
                    if (!cells) return false;
                }
            Texture table;
            if (!borrow) {
                const std::vector<Cell> start = startOf(setup);
                table = gpu.createTable(setup.width, setup.height, DXGI_FORMAT_R32G32_FLOAT, start.data(), sizeof(Cell));
                if (!table) return false;
            }
            setRecipe(context, setup, recipe);  // (the copying shader is in the same file, and reads nothing from it)
            ID3D11ShaderResourceView* from = borrow ? like->cells[like->now].resource.Get() : table.resource.Get();
            device->PSSetShaderResources(0, 1, &from);
            gpu.drawRect(world.cells[0].target.Get(), all, copy_->shader.Get());
            device->PSSetShaderResources(0, 1, &none);
            world.now = 0;
            world.key = key;
            world.steps = borrow ? like->steps : 0;
            world.drawn = borrow ? like->drawn : 0;
            world.recipe = borrow ? like->recipe : recipe;
            world.born = borrow ? like->born : recipe;
        }
        if (world.steps >= wanted) return !gpu.lost();
        // Stepped with another recipe part of the way through: the world carries on with it, and
        // is from then on a world no start gives. (Counted when a step is run with it, so that
        // looking through the patterns while the world stands still changes nothing.)
        if (world.steps == 0) world.born = recipe;
        if (!same(world.recipe, recipe)) {
            if (world.steps > 0) world.drawn = ++changes_;
            world.recipe = recipe;
        }

        setRecipe(context, setup, recipe);
        const auto began = std::chrono::steady_clock::now();
        while (world.steps < wanted) {
            const long long batch = std::min<long long>(wanted - world.steps, kStepsAtOnce);
            for (long long i = 0; i < batch; ++i) {
                ID3D11ShaderResourceView* from = world.cells[world.now].resource.Get();
                device->PSSetShaderResources(0, 1, &from);
                gpu.drawRect(world.cells[1 - world.now].target.Get(), all, step_->shader.Get());
                device->PSSetShaderResources(0, 1, &none);
                world.now = 1 - world.now;
            }
            world.steps += batch;
            if (world.steps >= wanted) break;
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
        if (!world.cells[0] || !world.cells[1] || world.steps < 0) return;
        setRecipe(context, setup, world.recipe);  // (the brush's shader reads the world's size from it)
        const PixelRect all{0, 0, setup.width, setup.height};
        ID3D11ShaderResourceView* none = nullptr;
        ID3D11Buffer* buffer = brushConstants_.Get();
        device->PSSetConstantBuffers(1, 1, &buffer);
        for (const Dab& dab : pending_) {
            BrushConstants constants{};
            constants.middle[0] = dab.middleX;
            constants.middle[1] = dab.middleY;
            constants.half[0] = dab.halfX;
            constants.half[1] = dab.halfY;
            constants.radius = dab.radius;
            constants.rubbing = dab.rubbing ? 1.0f : 0.0f;
            gpu.setConstants(brushConstants_.Get(), &constants, sizeof(constants));
            ID3D11ShaderResourceView* from = world.cells[world.now].resource.Get();
            device->PSSetShaderResources(0, 1, &from);
            gpu.drawRect(world.cells[1 - world.now].target.Get(), all, paint_->shader.Get());
            device->PSSetShaderResources(0, 1, &none);
            world.now = 1 - world.now;
            world.drawn = ++changes_;
        }
    }

    // Hands the world's size and the recipe to the card, for step.hlsl.
    void setRecipe(RenderContext& context, const Setup& setup, const Recipe& recipe) {
        Gpu& gpu = context.gpu;
        StepConstants constants{};
        constants.size[0] = setup.width;
        constants.size[1] = setup.height;
        constants.feed = recipe.feed;
        constants.kill = recipe.kill;
        gpu.setConstants(stepConstants_.Get(), &constants, sizeof(constants));
        ID3D11Buffer* buffer = stepConstants_.Get();
        gpu.context()->PSSetConstantBuffers(0, 1, &buffer);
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
        constants.relief = static_cast<float>(within(scene.param("relief", 0.5), 0.0, 1.0));
        constants.size[0] = setup.width;
        constants.size[1] = setup.height;
        // Enough looks across a pixel to meet every cell under a pixel that covers several.
        constants.taps = static_cast<int32_t>(within(std::ceil(cellsPerPixel), 1.0, 6.0));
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
        ParamSpec pattern;
        pattern.id = "pattern";
        pattern.label = "Pattern";
        pattern.help =
            "Recipes that are known to give something: each sets Feed and Kill. The world carries on from where it is, so "
            "one pattern can be watched turning into another. Move Feed or Kill yourself and this says Your own.";
        pattern.kind = ParamSpec::Kind::Choice;
        for (const Pattern& named : kPatterns) pattern.choices.push_back(named.name);
        pattern.choices.push_back("Your own");
        pattern.highest = kOwn;
        params_.push_back(pattern);

        ParamSpec feed;
        feed.id = "feed";
        feed.label = "Feed";
        feed.help =
            "How fast the first chemical, the one that is used up, is put back everywhere. A small change is a different "
            "pattern, or none.";
        feed.lowest = 0.0;
        feed.highest = 0.12;
        feed.start = kPatterns[0].feed;
        params_.push_back(feed);

        ParamSpec kill;
        kill.id = "kill";
        kill.label = "Kill";
        kill.help =
            "How much faster than the feed the second chemical, the one the picture shows, is taken away. Too high and every pattern dies "
            "out; "
            "too low and it floods the world.";
        kill.lowest = 0.03;
        kill.highest = 0.075;
        kill.start = kPatterns[0].kill;
        params_.push_back(kill);

        ParamSpec start;
        start.id = "start";
        start.label = "Starts as";
        start.help =
            "What the world holds at step 0: a scattering of small seeds of the second chemical, one seed in the middle, "
            "or nothing at all, for you to paint on.";
        start.kind = ParamSpec::Kind::Choice;
        start.choices = {"Scattered seeds", "One seed in the middle", "Nothing: yours to paint on"};
        start.highest = 2.0;
        params_.push_back(start);

        ParamSpec size;
        size.id = "size";
        size.label = "World";
        size.help =
            "How many cells the world has, across and down. Its edges join up: what leaves on the right comes back on the "
            "left. A bigger world has room for more of the pattern, and takes longer to fill.";
        size.kind = ParamSpec::Kind::Choice;
        for (const Size& one : kSizes) size.choices.push_back(one.name);
        size.highest = kSizeCount - 1;
        size.start = 1.0;
        size.resetsView = true;
        params_.push_back(size);

        ParamSpec speed;
        speed.id = "speed";
        speed.label = "Speed";
        speed.help = "Steps a second. The chemicals move a little at each step, so patterns take thousands of steps to form.";
        speed.lowest = 10.0;
        speed.highest = 3000.0;
        speed.start = 600.0;
        speed.logarithmic = true;
        params_.push_back(speed);

        ParamSpec running;
        running.id = "running";
        running.label = "Running";
        running.help = "Untick to stop the clock.";
        running.kind = ParamSpec::Kind::Toggle;
        running.start = 1.0;
        params_.push_back(running);

        ParamSpec again;
        again.id = "again";
        again.label = "Start again";
        again.help = "Back to step 0, with the same start. What has been painted is gone.";
        again.kind = ParamSpec::Kind::Button;
        params_.push_back(again);

        ParamSpec seed;
        seed.id = "seed";
        seed.label = "Start number";
        seed.help = "Which scattering of seeds the world starts with. The same number is always the same start.";
        seed.kind = ParamSpec::Kind::Whole;
        seed.lowest = 1.0;
        seed.highest = 9999.0;
        seed.start = 1.0;
        seed.showWith = "start";
        seed.showWithValue = 0.0;
        params_.push_back(seed);

        ParamSpec another;
        another.id = "another";
        another.label = "Another start";
        another.help = "A different scattering of seeds, from step 0.";
        another.kind = ParamSpec::Kind::Button;
        another.showWith = "start";
        another.showWithValue = 0.0;
        params_.push_back(another);

        ParamSpec drawing;
        drawing.id = "draw";
        drawing.label = "Paint with the mouse";
        drawing.help =
            "Dragging on the picture then paints the second chemical on the world, and dragging with the right button rubs "
            "it out. The wheel, + and - and the arrow keys still move the view. Unticked, dragging moves the view. What is painted is "
            "not kept in a bookmark.";
        drawing.kind = ParamSpec::Kind::Toggle;
        drawing.start = 1.0;
        params_.push_back(drawing);

        ParamSpec brushSize;
        brushSize.id = "brush";
        brushSize.label = "Brush";
        brushSize.help = "How broad the brush is, in cells either side of its middle.";
        brushSize.kind = ParamSpec::Kind::Whole;
        brushSize.lowest = 1.0;
        brushSize.highest = kBroadestBrush;
        brushSize.start = 4.0;
        brushSize.showWith = "draw";
        brushSize.showWithValue = 1.0;
        params_.push_back(brushSize);

        ParamSpec relief;
        relief.id = "relief";
        relief.label = "Relief";
        relief.help = "Lights the pattern from one side, as if the second chemical were heaped up. At 0 the picture is flat colour.";
        relief.lowest = 0.0;
        relief.highest = 1.0;
        relief.start = 0.5;
        params_.push_back(relief);

        ParamSpec generation;
        generation.id = "generation";
        generation.label = "Step";
        generation.hidden = true;  // the clock: worked by Running and the buttons
        generation.lowest = 0.0;
        generation.highest = kMostSteps;
        params_.push_back(generation);

        ParamSpec restarts;
        restarts.id = "restarts";
        restarts.label = "Times started again";
        restarts.hidden = true;  // see Setup::restarts
        restarts.lowest = 0.0;
        restarts.highest = 1e6;
        params_.push_back(restarts);

        ParamSpec feedBorn;
        feedBorn.id = "feedBorn";
        feedBorn.label = "Feed at the start";
        feedBorn.hidden = true;  // see tidy: under 0 is "not said"
        feedBorn.lowest = -1.0;
        feedBorn.highest = 0.12;
        feedBorn.start = -1.0;
        params_.push_back(feedBorn);

        ParamSpec killBorn;
        killBorn.id = "killBorn";
        killBorn.label = "Kill at the start";
        killBorn.hidden = true;
        killBorn.lowest = -1.0;
        killBorn.highest = 0.075;
        killBorn.start = -1.0;
        params_.push_back(killBorn);

        ParamSpec patternWas;
        patternWas.id = "patternWas";
        patternWas.label = "Pattern, as it was";
        patternWas.hidden = true;  // so that `tidy` can tell a pattern just picked from a recipe just moved
        patternWas.lowest = -1.0;
        patternWas.highest = kOwn;
        params_.push_back(patternWas);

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

    ModuleInfo info_{"reaction", "Reaction and diffusion",
                     "Two chemicals that make spots, stripes and mazes, and a brush to stir them with."};
    std::vector<ParamSpec> params_;
    World worlds_[Frame::kSurfaces];
    Texture palette_;
    std::string paletteName_;
    ComPtr<ID3D11Buffer> stepConstants_, showConstants_, brushConstants_;
    // Touches of the brush made since the window's picture was last drawn, and the world they
    // were meant for.
    std::vector<Dab> pending_;
    std::string pendingKey_;
    long long changes_ = 0;  // every change by hand there has been: see World::drawn
    const ShaderLibrary* library_ = nullptr;
    PixelShader* copy_ = nullptr;
    PixelShader* step_ = nullptr;
    PixelShader* paint_ = nullptr;
    PixelShader* show_ = nullptr;
    PixelShader* field_ = nullptr;
    // For the panel: the window's world as last drawn.
    std::string shownKey_;
    long long shownSteps_ = -1;
    std::vector<float> covers_;
    long long measuredAt_ = -1;  // the step of the last measure
    std::chrono::steady_clock::time_point lastMeasure_{};
};

}  // namespace uc::modules::reaction

namespace uc::modules {

void register_reaction(ModuleRegistry& registry) {
    registry.add(std::make_unique<reaction::ReactionModule>());
}

}  // namespace uc::modules
