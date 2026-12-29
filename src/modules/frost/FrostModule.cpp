// Frost: specks that wander at random over a pane of squares and freeze where they touch ice,
// which grows into trees as frost does on a window (diffusion-limited aggregation). The ice
// starts as a seed, a line, a frame or whatever is planted with the mouse. The pane lives on
// the graphics card and is stepped there (step.hlsl); show.hlsl draws it. The rules are in
// Frost.h.
//
// A pane is fixed by how it starts and how many steps it has run: the scene holds those, so a
// bookmark, a poster or a frame of a video is made again by running the pane from its start.
// What a scene does not hold is what has been planted on the window's pane with the mouse
// (Module::stroke): that is in the pane on the card and nowhere else. A picture saved of such
// a pane is made from a copy of it; a bookmark of it comes back as the pane was before
// anything was planted. The scene does hold the number of the latest stroke made in it (the
// hidden setting "planted"), and a planted-on pane is shown only for the scene with its
// number: a place, or a bookmark, that has the same settings is another scene and gets the
// pane its settings make. (This is the sandpiles' way of doing it.)
#include "Frost.h"

#include "kit/Module.h"
#include "kit/Palette.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

namespace uc::modules::frost {
namespace {

const int kPaletteWidth = 1024;
struct Size {
    int width, height;
    const char* name;
};
const Size kSizes[] = {{256, 144, "256 x 144"}, {512, 288, "512 x 288"}, {1024, 576, "1024 x 576"}};
const int kSizeCount = static_cast<int>(sizeof(kSizes) / sizeof(kSizes[0]));
const double kMostRounds = static_cast<double>(kLatest);
const double kClosest = 12.0;           // the shortest view, in squares
const int kRoundsAtOnce = 16;           // steps between looks at the clock, when catching up
const double kCountGap = 0.1;           // the pane is counted this often, in seconds
const size_t kGraphLength = 240;        // and this many counts are kept for the graph
const double kMostAhead = 60.0;         // the clock waits for a card that is at least this many steps behind
const size_t kMostPending = 4096;       // touches of the hand waiting to be put on the card: no more are kept
const long long kRestLookEvery = 2048;  // steps between looks for a pane at rest, when catching up
const double kMostStamp = 9e15;         // (whole numbers are exact in a double up to here)

// Must match the Pane buffer in step.hlsl.
struct StepConstants {
    int32_t size[2];
    uint32_t round, seed;
    uint32_t sticks;
    uint32_t spare[3];
};
static_assert(sizeof(StepConstants) == 32, "must match the Pane buffer in step.hlsl");

// Must match the Hand buffer in step.hlsl.
struct HandConstants {
    int32_t at[2];
    int32_t radius, melts;
    uint32_t round;
    uint32_t spare[3];
};
static_assert(sizeof(HandConstants) == 32, "must match the Hand buffer in step.hlsl");

// Must match the Show buffer in show.hlsl.
struct ShowConstants {
    float middle[2];
    float frameSize[2];
    float cellsPerPixel, offset;
    float stretch;
    int32_t taps;
    int32_t size[2];
    float spare[2];
};
static_assert(sizeof(ShowConstants) == 48, "must match the Show buffer in show.hlsl");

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
    setup.start = static_cast<Start>(whole(scene, "start", 0.0, 0.0, kStarts - 1));
    setup.mist = within(scene.param("mist", 10.0), 1.0, 40.0) / 100.0;
    setup.rule.seed = static_cast<uint32_t>(whole(scene, "seed", 1.0, 1.0, 9999.0));
    setup.rule.sticks = static_cast<uint32_t>(std::lround(within(scene.param("stick", 100.0), 1.0, 100.0) / 100.0 * kAlways));
    setup.restarts = whole(scene, "restarts", 0.0, 0.0, 1e6);
    return setup;
}
// The hand's reach, in squares either side of the one it is on (0: that square alone), and
// whether dragging on the picture plants.
int handOf(const Scene& scene) {
    return whole(scene, "hand", 1.0, 1.0, kBroadestHand + 1.0) - 1;
}
bool plantsOn(const Scene& scene) {
    return scene.param("draw", 1.0) >= 0.5;
}

// Differs whenever the pane would, at the same round, and for each time it has been started
// again.
// Take care in changing what goes into it: bookmarks keep a number made from it (markOf), and one
// whose number no longer fits opens at step 0.
std::string keyOf(const Setup& setup) {
    return numbers({static_cast<double>(setup.width), static_cast<double>(setup.height), static_cast<double>(setup.start), setup.mist,
                    static_cast<double>(setup.rule.seed), static_cast<double>(setup.rule.sticks), static_cast<double>(setup.restarts)});
}

// A number for the scene's pane, kept in the scene (the hidden setting "mark"), so that `tidy`
// can tell when a setting has made it another pane: 1 to 16,777,215, exact in a double.
double markOf(const Scene& scene) {
    uint32_t hash = 2166136261U;
    for (const char c : keyOf(setupOf(scene))) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619U;
    return 1.0 + hash % 16777215U;
}

// The number of the latest touch of the hand on the pane the scene shows, or 0: see
// Pane::planted.
long long stampOf(const Scene& scene) {
    return static_cast<long long>(within(std::round(scene.param("planted", 0.0)), 0.0, kMostStamp));
}

long long roundsOf(const Scene& scene) {
    return static_cast<long long>(std::floor(within(scene.param("generation", 0.0), 0.0, kMostRounds)));
}
double speedOf(const Scene& scene) {
    return within(scene.param("speed", 600.0), 1.0, 10000.0);
}

}  // namespace

class FrostModule final : public Module {
public:
    FrostModule() {
        declareParams();
        // Touches are numbered from the time of day, so that the numbers of one running of the
        // program are not met again in the next (a bookmark keeps one).
        const long long seconds =
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        touches_ = (seconds > 0 ? seconds % 4000000000LL : 0) * 65536LL;
    }

    const ModuleInfo& info() const override { return info_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.view = openingView(scene);
        scene.colour.palette = "Glacier";
        return scene;
    }

    const std::vector<ParamSpec>& params() const override { return params_; }

    // The view is measured in squares, from the pane's middle: as it opens, the whole pane's
    // height.
    View2D openingView(const Scene& scene) const override { return View2D{0.0, 0.0, static_cast<double>(sizeOf(scene).height)}; }

    double shortestView(RenderContext&, const Scene&, int) const override { return kClosest; }

    void tidy(Scene& scene) const override {
        // (Read before the settings left out are filled in: a scene with no mark has none.)
        const double had = scene.param("mark", 0.0);
        Module::tidy(scene);
        // A setting that makes it another pane (its size, its mist...) starts that pane's clock.
        // (A scene that has no mark yet, such as a place to visit, is taken as it comes.)
        const double mark = markOf(scene);
        if (had >= 1.0 && had != mark) scene.params["generation"] = 0.0;
        scene.params["mark"] = mark;
    }

    // The same size of pane: the view carries over.
    bool samePicture(const Scene& a, const Scene& b) const override { return a.param("size", 1.0) == b.param("size", 1.0); }

    bool smoothsItself() const override { return true; }
    bool coloursInBands() const override { return false; }
    // The glass is the palette's start.
    bool coloursDrift(const Scene&) const override { return false; }

    std::string note(const Scene&) const override { return "frost"; }

    // The scene's clock is how many steps the pane has had, kept with a fraction so that slow
    // speeds add up.
    bool animate(Scene& scene, double seconds) override {
        if (scene.param("running", 1.0) < 0.5 || !(seconds > 0.0)) return false;
        const double before = within(scene.param("generation", 0.0), 0.0, kMostRounds);
        // A card that cannot keep up (or has a long way to catch up) is waited for, so that the
        // picture does not fall further and further behind the clock.
        const std::string key = keyOf(setupOf(scene));
        if (shownRounds_ >= 0 && before - static_cast<double>(shownRounds_) > std::max(speedOf(scene), kMostAhead) && shownKey_ == key)
            return true;
        // A pane with no speck left to wander stays as it is: its clock stops, until it is
        // started again. (Ice planted on it or melted from it changes it, but nothing then
        // moves, so the clock stays stopped while such strokes wait to be put on the card.)
        const Pane& pane = panes_[0];
        if (pane.restFrom >= 0 && pane.restFrom <= roundsOf(scene) && pane.key == key && fits(pane, stampFor(scene))) return false;
        const double after = std::min(before + std::min(seconds, 0.1) * speedOf(scene), kMostRounds);
        scene.params["generation"] = after;
        return std::floor(after) != std::floor(before);
    }

    void later(Scene& scene, double seconds) const override {
        if (scene.param("running", 1.0) < 0.5 || !(seconds > 0.0)) return;
        scene.params["generation"] =
            std::min(within(scene.param("generation", 0.0), 0.0, kMostRounds) + seconds * speedOf(scene), kMostRounds);
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button == "step") {
            scene.params["running"] = 0.0;
            scene.params["generation"] = std::min(static_cast<double>(roundsOf(scene)) + 1.0, kMostRounds);
        } else if (button == "again" || button == "another") {
            if (button == "another") {
                // Another number for the dice, from the one in use: all 9,999 come round in turn.
                const uint32_t seed = static_cast<uint32_t>(whole(scene, "seed", 1.0, 1.0, 9999.0));
                scene.params["seed"] = 1.0 + ((seed - 1U) * 3334U + 5741U) % 9999U;
            } else {
                // (Counted, so that a pane planted on at step 0 is made afresh: see Setup.)
                scene.params["restarts"] = std::fmod(within(scene.param("restarts", 0.0), 0.0, 1e6) + 1.0, 1e6);
            }
            scene.params["generation"] = 0.0;
            scene.params["planted"] = 0.0;
            scene.params["mark"] = markOf(scene);
        }
    }

    // ---- Planting on the pane ----
    // The hand is as broad as its setting says, and half a square more.
    double brush(const Scene& scene) const override { return plantsOn(scene) ? handOf(scene) + 0.5 : 0.0; }

    // (A pane with no ice on it shows nothing but specks until some is planted.)
    bool showsByItself(const Scene& scene) const override { return setupOf(scene).start != Start::Nothing; }

    // A stroke is kept as touches of the hand until the window's picture is next drawn, which
    // is when they are put on the card. Touches that reach no square of the pane are left out,
    // and a stroke with none left changes nothing. The scene is given the number of the stroke,
    // which the pane will have too once the touches are on it: that is how a scene is known
    // for the one the planted-on pane belongs to, and a place or a bookmark with the same
    // settings for another, which gets the pane as it was before any planting.
    void stroke(Scene& scene, const Stroke& stroke) override {
        if (!plantsOn(scene)) return;
        const Setup setup = setupOf(scene);
        const std::string key = keyOf(setup);
        if (key != pendingKey_) pending_.clear();  // (touches meant for another pane)
        pendingKey_ = key;
        // (The picture is measured in squares from the pane's middle, upwards; the hand in
        // squares across and down from its top left corner.)
        std::vector<Dab> dabs;
        dabsFor(stroke.fromX + 0.5 * setup.width, 0.5 * setup.height - stroke.fromY, stroke.toX + 0.5 * setup.width,
                0.5 * setup.height - stroke.toY, handOf(scene) + (stroke.rubbing ? kMeltsBroader : 0), stroke.rubbing, stroke.begins, dabs);
        const bool noneWaiting = pending_.empty();
        bool any = false;
        for (const Dab& dab : dabs)
            if (reaches(dab, setup.width, setup.height)) {
                pending_.push_back(dab);
                any = true;
            }
        if (!any) return;
        if (pending_.size() > kMostPending) pending_.erase(pending_.begin(), pending_.end() - static_cast<long long>(kMostPending));
        // (The pane still has the number the scene had before the strokes that are waiting.)
        if (noneWaiting || stampOf(scene) != pendingStamp_) pendingFrom_ = stampOf(scene);
        pendingStamp_ = ++touches_;
        scene.params["planted"] = static_cast<double>(pendingStamp_);
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const Setup setup = setupOf(scene);
        const long long wanted = roundsOf(scene);
        std::string line = "Step " + counted(wanted) + ".";
        if (wanted >= static_cast<long long>(kMostRounds)) line += " A pane is run no further than this: Start again for more.";
        if (shownRounds_ >= 0 && shownRounds_ < wanted && shownKey_ == keyOf(setup))
            line = "Step " + counted(shownRounds_) + ", on the way to " + counted(wanted) + ".";
        readout.lines.push_back(line);
        if (plantsOn(scene))
            readout.lines.push_back(
                "Click to plant ice, drag to draw a line of it, and drag with the right button to melt ice away. The wheel, + and - and "
                "the "
                "arrow keys still move the view.");
        if (panes_[0].planted > 0 && panes_[0].key == keyOf(setup) && panes_[0].planted == stampFor(scene))
            readout.lines.push_back("Planted on by hand. Start again gives the pane as it was before.");
        if (shownKey_ != keyOf(setup) || shownIce_ < 0) return readout;
        const std::string ice = counted(shownIce_) + (shownIce_ == 1 ? " square of ice" : " squares of ice");
        const std::string loose = counted(shownLoose_) + (shownLoose_ == 1 ? " speck" : " specks");
        if (shownIce_ == 0 && shownLoose_ == 0)
            readout.lines.push_back("No ice, and no specks left to make any. Start again for more mist.");
        else if (shownIce_ == 0)
            readout.lines.push_back(loose + " wandering, and no ice for " + (shownLoose_ == 1 ? "it" : "them") + " to freeze on.");
        else if (shownLoose_ == 0)
            readout.lines.push_back(ice + ". Every speck has frozen.");
        else
            readout.lines.push_back(ice + ", and " + loose + " still wandering.");
        if (shownIce_ > 0) {
            // (Of the pane's squares. Every speck that freezes is one more square of ice, so a
            // finished frost covers what the mist and the first ice did between them.)
            const double share = 100.0 * shownIce_ / (static_cast<double>(setup.width) * setup.height);
            char text[96];
            std::snprintf(text, sizeof(text), share < 9.95 ? "The ice covers %.1f%% of the pane." : "The ice covers %.0f%% of the pane.",
                          share);
            readout.lines.push_back(text);
        }
        if (grown_.size() < 2) return readout;
        readout.graph = grown_;
        readout.graphCaption = "squares of ice, lately";
        return readout;
    }

    // What step.hlsl has made of the scene's pane at its round, one number a pixel: the number
    // of the square under the pixel's middle (-1 beyond the pane). A picture the pane's own
    // size at the opening view is the pane itself, square for pixel.
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        if (coarseness != 1 || width <= 0 || height <= 0 || !ready(context)) return false;
        Pane pane;
        const Setup setup = setupOf(scene);
        // (The window's pane, if it has been planted on and has not gone past the round: the field
        // is then of the pane as planted on. Otherwise the pane from its start.)
        if (!bring(context, pane, setup, stampFor(scene), roundsOf(scene), 1e9, panes_[0].planted > 0 ? &panes_[0] : nullptr)) return false;
        Texture out = context.gpu.createTexture(width, height, DXGI_FORMAT_R32_FLOAT);
        if (!out) return false;
        Frame frame;
        frame.width = width;
        frame.height = height;
        draw(context, pane, setup, scene, frame, out.target.Get(), field_->shader.Get());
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
        Pane& pane = panes_[surface];
        const Setup setup = setupOf(scene);
        const long long wanted = roundsOf(scene);
        const long long before = pane.key == keyOf(setup) ? pane.rounds : -1;
        // (A picture being saved may start from the window's pane: see `bring`.)
        if (!bring(context, pane, setup, stampFor(scene), wanted, frame.budgetSeconds,
                   surface == Frame::kExportSurface ? &panes_[0] : nullptr))
            return Drawn::Failed;
        // What the mouse has planted since the window's picture was last made goes on its pane
        // now.
        if (surface == 0 && !pending_.empty()) {
            if (pendingKey_ == pane.key) {
                touch(context, pane, setup);
                countedAt_ = -1;  // (the count in the panel is out of date)
            }
            pending_.clear();
        }
        draw(context, pane, setup, scene, frame, frame.target, show_->shader.Get());
        // Wait for the card, so that the time this took is known to whoever is counting.
        gpu.finish();
        if (gpu.lost()) return Drawn::Failed;
        if (surface == 0) {
            // For the panel: where the pane has got to, and now and then how much ice is on it,
            // how many specks are left, and how the ice fills the pane.
            if (shownKey_ != pane.key || pane.rounds < before) {
                grown_.clear();
                shownIce_ = -1;
            }
            shownKey_ = pane.key;
            shownRounds_ = pane.rounds;
            const auto now = std::chrono::steady_clock::now();
            const bool stopped = pane.rounds >= wanted && scene.param("running", 1.0) < 0.5;
            const bool due = std::chrono::duration<double>(now - lastCount_).count() >= kCountGap;
            // (And at once when the pane has been found at rest on the way, which the panel has
            // yet to hear.)
            const bool restUnsaid = pane.restFrom >= 0 && shownLoose_ != 0;
            if (shownIce_ < 0 || restUnsaid || (pane.rounds != countedAt_ && (stopped || due))) {
                lastCount_ = now;
                countedAt_ = pane.rounds;
                std::vector<uint32_t> cells;
                if (readBack(context, pane, cells)) {
                    shownIce_ = iceIn(cells);
                    shownLoose_ = looseIn(cells);
                    pane.restFrom = shownLoose_ == 0 ? pane.rounds : -1;
                    if (grown_.size() >= kGraphLength) grown_.erase(grown_.begin());
                    grown_.push_back(static_cast<float>(shownIce_));
                }
            }
        }
        return pane.rounds >= wanted ? Drawn::Finished : Drawn::Unfinished;
    }

private:
    // A pane on the card: two grids of squares, written turn and turn about.
    struct Pane {
        Texture cells[2];
        int now = 0;  // which of the two holds the present
        std::string key;
        long long rounds = -1;
        // 0 until the hand has touched it, and then the number of the latest stroke put on it,
        // counted over every pane there has been (`touches_`): two panes with the same number
        // here are the same pane, one a copy of the other. A pane with any is no longer the one
        // its key and round name, and is shown only for a scene that has the same number (the
        // hidden setting "planted").
        long long planted = 0;
        // Not below 0 once the pane has been found with no speck left to wander: the round it
        // was found so at. It will be the same at every round after, so none of them need
        // working out.
        long long restFrom = -1;
        long long lookedAt = 0;  // the round it was last looked at for that, when catching up
    };

    // Whether a pane is the one a scene with this number for its latest touch shows: a pane
    // never planted on is anyone's, a pane planted on only the scene's it was planted on in.
    static bool fits(const Pane& pane, long long stamp) { return pane.planted == 0 || pane.planted == stamp; }

    // The number the scene's pane has: the scene's own, or, while strokes made in this scene
    // wait to be put on the card, the number the scene had before them.
    long long stampFor(const Scene& scene) const {
        const long long stamp = stampOf(scene);
        return !pending_.empty() && stamp == pendingStamp_ ? pendingFrom_ : stamp;
    }

    bool ready(RenderContext& context) {
        if (library_ != &context.shaders) {
            library_ = &context.shaders;
            copy_ = context.shaders.pixel("modules/frost/step.hlsl", "copyPixel");
            step_ = context.shaders.pixel("modules/frost/step.hlsl", "stepPixel");
            plant_ = context.shaders.pixel("modules/frost/step.hlsl", "plantPixel");
            show_ = context.shaders.pixel("modules/frost/show.hlsl", "showPixel");
            field_ = context.shaders.pixel("modules/frost/show.hlsl", "fieldPixel");
            stepConstants_ = context.gpu.createConstants(sizeof(StepConstants));
            showConstants_ = context.gpu.createConstants(sizeof(ShowConstants));
            handConstants_ = context.gpu.createConstants(sizeof(HandConstants));
            for (Pane& pane : panes_) pane = Pane{};
            palette_ = Texture{};
        }
        return copy_->ok() && step_->ok() && plant_->ok() && show_->ok() && field_->ok() && stepConstants_ && showConstants_ &&
               handConstants_;
    }

    // Brings a pane to a round of a setup: from where it is if it is the same pane and not yet
    // that far, from its start otherwise. It stops when `seconds` have gone, with the pane as
    // far as it got: the caller sees from Pane::rounds whether that was all the way.
    // `stamp` is the scene's number for its latest touch of the hand: a pane planted on in
    // another scene (a place opened over it, a bookmark made before the planting) is not this
    // scene's, and is made afresh.
    // `like`, if given, is another pane that may be copied when it is the same pane and nearer
    // the round wanted, and is copied whenever it has been planted on differently from this one
    // (and has not gone past the round wanted), since then no running from the start would give
    // it.
    // A pane found at rest is not stepped: it would only stay as it is.
    bool bring(RenderContext& context, Pane& pane, const Setup& setup, long long stamp, long long wanted, double seconds,
               const Pane* like) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        const std::string key = keyOf(setup);
        const PixelRect all{0, 0, setup.width, setup.height};
        ID3D11ShaderResourceView* none = nullptr;
        const auto serves = [&](const Pane& one) {
            return one.key == key && one.rounds >= 0 && (one.rounds <= wanted || (one.restFrom >= 0 && one.restFrom <= wanted)) &&
                   fits(one, stamp);
        };
        const bool afresh = !serves(pane);
        const bool borrow = like && like != &pane && serves(*like) &&
                            (afresh || like->rounds > pane.rounds || like->planted != pane.planted) && like->cells[like->now] &&
                            like->cells[like->now].width == setup.width && like->cells[like->now].height == setup.height;
        if (afresh || borrow) {
            pane.rounds = -1;  // (until it is whole again: a failure below leaves no half-made pane)
            for (Texture& cells : pane.cells)
                if (!cells || cells.width != setup.width || cells.height != setup.height) {
                    cells = gpu.createTexture(setup.width, setup.height, DXGI_FORMAT_R32_FLOAT);
                    if (!cells) return false;
                }
            Texture start;
            if (!borrow) {
                const std::vector<uint32_t> made = startOf(setup);
                std::vector<float> asFloats(made.size());
                for (size_t i = 0; i < made.size(); ++i) asFloats[i] = static_cast<float>(made[i]);
                start = gpu.createTable(setup.width, setup.height, DXGI_FORMAT_R32_FLOAT, asFloats.data(), sizeof(float));
                if (!start) return false;
            }
            setPane(context, setup, 0);
            ID3D11ShaderResourceView* from = borrow ? like->cells[like->now].resource.Get() : start.resource.Get();
            device->PSSetShaderResources(0, 1, &from);
            gpu.drawRect(pane.cells[0].target.Get(), all, copy_->shader.Get());
            device->PSSetShaderResources(0, 1, &none);
            pane.now = 0;
            pane.key = key;
            pane.rounds = borrow ? like->rounds : 0;
            pane.planted = borrow ? like->planted : 0;
            pane.restFrom = borrow ? like->restFrom : -1;
            pane.lookedAt = pane.rounds;
        }
        if (pane.restFrom >= 0) pane.rounds = wanted;  // (at rest: every later round is the same, and so is every one back to it)
        if (pane.rounds >= wanted) return !gpu.lost();

        const auto began = std::chrono::steady_clock::now();
        while (pane.rounds < wanted) {
            const long long batch = std::min<long long>(wanted - pane.rounds, kRoundsAtOnce);
            for (long long i = 0; i < batch; ++i) {
                setPane(context, setup, pane.rounds + i);
                ID3D11ShaderResourceView* from = pane.cells[pane.now].resource.Get();
                device->PSSetShaderResources(0, 1, &from);
                gpu.drawRect(pane.cells[1 - pane.now].target.Get(), all, step_->shader.Get());
                device->PSSetShaderResources(0, 1, &none);
                pane.now = 1 - pane.now;
            }
            pane.rounds += batch;
            if (pane.rounds >= wanted) break;
            gpu.finish();
            if (gpu.lost()) return false;
            // With a long way still to go, look now and then whether every speck has frozen.
            if (pane.rounds - pane.lookedAt >= kRestLookEvery) {
                pane.lookedAt = pane.rounds;
                std::vector<uint32_t> cells;
                if (readBack(context, pane, cells) && looseIn(cells) == 0) {
                    pane.restFrom = pane.rounds;
                    pane.rounds = wanted;
                    break;
                }
            }
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() >= seconds) break;
        }
        return !gpu.lost();
    }

    // A pane's squares as the card has them.
    bool readBack(RenderContext& context, const Pane& pane, std::vector<uint32_t>& cells) {
        std::vector<uint8_t> bytes;
        if (!context.gpu.read(pane.cells[pane.now], bytes)) return false;
        cells.resize(bytes.size() / sizeof(float));
        for (size_t i = 0; i < cells.size(); ++i) {
            float one;
            std::memcpy(&one, bytes.data() + i * sizeof(float), sizeof(float));
            cells[i] = one > 0.0f ? static_cast<uint32_t>(std::lround(static_cast<double>(one))) : 0U;
        }
        return true;
    }

    // Puts the touches of the hand that are waiting on to a pane, in the order they were made.
    void touch(RenderContext& context, Pane& pane, const Setup& setup) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        if (!pane.cells[0] || !pane.cells[1] || pane.rounds < 0) return;
        setPane(context, setup, pane.rounds);
        const PixelRect all{0, 0, setup.width, setup.height};
        ID3D11ShaderResourceView* none = nullptr;
        ID3D11Buffer* buffer = handConstants_.Get();
        device->PSSetConstantBuffers(1, 1, &buffer);
        for (const Dab& dab : pending_) {
            HandConstants constants{};
            constants.at[0] = dab.x;
            constants.at[1] = dab.y;
            constants.radius = dab.radius;
            constants.melts = dab.melts ? 1 : 0;
            constants.round = static_cast<uint32_t>(within(static_cast<double>(pane.rounds), 0.0, kMostRounds));
            gpu.setConstants(handConstants_.Get(), &constants, sizeof(constants));
            ID3D11ShaderResourceView* from = pane.cells[pane.now].resource.Get();
            device->PSSetShaderResources(0, 1, &from);
            gpu.drawRect(pane.cells[1 - pane.now].target.Get(), all, plant_->shader.Get());
            device->PSSetShaderResources(0, 1, &none);
            pane.now = 1 - pane.now;
            pane.planted = pendingStamp_;
        }
    }

    // Hands the pane's size, its dice and the round a step starts from to the card, for
    // step.hlsl.
    void setPane(RenderContext& context, const Setup& setup, long long round) {
        Gpu& gpu = context.gpu;
        StepConstants constants{};
        constants.size[0] = setup.width;
        constants.size[1] = setup.height;
        constants.round = static_cast<uint32_t>(within(static_cast<double>(round), 0.0, kMostRounds));
        constants.seed = setup.rule.seed;
        constants.sticks = setup.rule.sticks;
        gpu.setConstants(stepConstants_.Get(), &constants, sizeof(constants));
        ID3D11Buffer* buffer = stepConstants_.Get();
        gpu.context()->PSSetConstantBuffers(0, 1, &buffer);
    }

    // Draws the pane as the scene's view sees it, with show.hlsl's `shader`.
    void draw(RenderContext& context, const Pane& pane, const Setup& setup, const Scene& scene, const Frame& frame,
              ID3D11RenderTargetView* target, ID3D11PixelShader* shader) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        const double cellsPerPixel = within(scene.view.height, 1e-3, 1e9) / frame.height;
        // The frame's middle, in squares across and down from the pane's top left corner.
        const Point2D centre = centreOf(scene.view);
        ShowConstants constants{};
        constants.middle[0] = static_cast<float>(within(centre.x + 0.5 * setup.width, -1e6, 1e6));
        constants.middle[1] = static_cast<float>(within(0.5 * setup.height - centre.y, -1e6, 1e6));
        constants.frameSize[0] = static_cast<float>(frame.width);
        constants.frameSize[1] = static_cast<float>(frame.height);
        constants.cellsPerPixel = static_cast<float>(cellsPerPixel);
        constants.offset = static_cast<float>(offset - std::floor(offset));
        constants.stretch = static_cast<float>(colour.stretch);
        // Enough looks across a pixel to smooth a square's edge, and to meet every square under
        // a pixel that covers several.
        constants.taps = static_cast<int32_t>(within(std::ceil(cellsPerPixel * 2.0), 3.0, 8.0));
        constants.size[0] = setup.width;
        constants.size[1] = setup.height;
        gpu.setConstants(showConstants_.Get(), &constants, sizeof(constants));
        ID3D11Buffer* buffer = showConstants_.Get();
        device->PSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* inputs[2] = {pane.cells[pane.now].resource.Get(), palette_ ? palette_.resource.Get() : nullptr};
        device->PSSetShaderResources(0, 2, inputs);
        ID3D11SamplerState* sampler = gpu.linearWrapSampler();
        device->PSSetSamplers(0, 1, &sampler);
        gpu.drawRect(target, {0, 0, frame.width, frame.height}, shader);
        ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
        device->PSSetShaderResources(0, 2, none);
    }

    void declareParams() {
        ParamSpec start;
        start.id = "start";
        start.label = "Starts as";
        start.help =
            "The ice on the pane at step 0, for the frost to grow from: one square in the middle, a line along the bottom, a "
            "frame all round, a dozen squares here and there, or none, for you to plant.";
        start.kind = ParamSpec::Kind::Choice;
        start.choices = {"A seed in the middle", "A line along the bottom", "A frame all round", "A dozen seeds", "No ice: plant your own"};
        start.highest = kStarts - 1.0;
        params_.push_back(start);

        ParamSpec mist;
        mist.id = "mist";
        mist.label = "Mist";
        mist.help =
            "How many squares in a hundred begin with a speck that wanders. Thin mist grows slow, wispy frost with long bare "
            "branches; thick mist grows it fast and bushy.";
        mist.lowest = 1.0;
        mist.highest = 40.0;
        mist.start = 10.0;
        params_.push_back(mist);

        ParamSpec stick;
        stick.id = "stick";
        stick.label = "Stickiness";
        stick.help =
            "The chance in a hundred, at each step, that a speck touching ice freezes. Less sticky, and a speck gets further "
            "in among the branches before it freezes: the frost is thicker and mossier.";
        stick.lowest = 1.0;
        stick.highest = 100.0;
        stick.start = 100.0;
        stick.logarithmic = true;
        params_.push_back(stick);

        ParamSpec seed;
        seed.id = "seed";
        seed.label = "Start number";
        seed.help = "Which throw of the dice the specks start from and wander by. Every number gives another frost of the same kind.";
        seed.kind = ParamSpec::Kind::Whole;
        seed.lowest = 1.0;
        seed.highest = 9999.0;
        seed.start = 1.0;
        params_.push_back(seed);

        ParamSpec another;
        another.id = "another";
        another.label = "Another start";
        another.help = "Starts again with another throw of the dice.";
        another.kind = ParamSpec::Kind::Button;
        params_.push_back(another);

        ParamSpec size;
        size.id = "size";
        size.label = "Pane";
        size.help = "How many squares the pane has, across and down. Specks cannot leave it.";
        size.kind = ParamSpec::Kind::Choice;
        for (const Size& one : kSizes) size.choices.push_back(one.name);
        size.highest = kSizeCount - 1;
        size.start = 1.0;
        size.resetsView = true;
        params_.push_back(size);

        ParamSpec speed;
        speed.id = "speed";
        speed.label = "Speed";
        speed.help = "Steps a second. In a step the specks shuffle a square, across or up and down, and those that touch ice may freeze.";
        speed.lowest = 1.0;
        speed.highest = 10000.0;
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

        ParamSpec stepButton;
        stepButton.id = "step";
        stepButton.label = "One step";
        stepButton.help = "Stops the clock and moves the specks on by one step.";
        stepButton.kind = ParamSpec::Kind::Button;
        params_.push_back(stepButton);

        ParamSpec again;
        again.id = "again";
        again.label = "Start again";
        again.help = "Back to step 0, with the same start. What has been planted is gone.";
        again.kind = ParamSpec::Kind::Button;
        params_.push_back(again);

        ParamSpec drawing;
        drawing.id = "draw";
        drawing.label = "Plant with the mouse";
        drawing.help =
            "A click on the picture then turns that square to ice, dragging draws a line of ice, and dragging with the right "
            "button melts ice away (with a hand a little broader). The wheel, + and - and the arrow keys still move the view. Unticked, "
            "dragging "
            "moves the view. "
            "What is planted is not kept in a bookmark.";
        drawing.kind = ParamSpec::Kind::Toggle;
        drawing.start = 1.0;
        params_.push_back(drawing);

        ParamSpec hand;
        hand.id = "hand";
        hand.label = "Hand";
        hand.help = "How broad the hand is: 1 touches one square, 2 a patch three squares across, and so on.";
        hand.kind = ParamSpec::Kind::Whole;
        hand.lowest = 1.0;
        hand.highest = kBroadestHand + 1.0;
        hand.start = 1.0;
        hand.showWith = "draw";
        hand.showWithValue = 1.0;
        params_.push_back(hand);

        ParamSpec generation;
        generation.id = "generation";
        generation.label = "Step";
        generation.hidden = true;  // the clock: worked by Running and the buttons
        generation.lowest = 0.0;
        generation.highest = kMostRounds;
        params_.push_back(generation);

        ParamSpec restarts;
        restarts.id = "restarts";
        restarts.label = "Times started again";
        restarts.hidden = true;  // see Setup::restarts
        restarts.lowest = 0.0;
        restarts.highest = 1e6;
        params_.push_back(restarts);

        ParamSpec planted;
        planted.id = "planted";
        planted.label = "Latest touch of the hand";
        planted.hidden = true;  // which planted-on pane is this scene's: see Pane::planted
        planted.lowest = 0.0;
        planted.highest = kMostStamp;
        params_.push_back(planted);

        ParamSpec mark;
        mark.id = "mark";
        mark.label = "Pane's mark";
        mark.hidden = true;  // which pane the clock belongs to: see markOf
        mark.lowest = 0.0;
        mark.highest = 16777216.0;
        // (It starts as the opening pane's own mark, so that the opening scene has one.)
        Scene opening;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) opening.params[spec.id] = spec.start;
        mark.start = markOf(opening);
        params_.push_back(mark);
    }

    ModuleInfo info_{"frost", "Frost", "Specks that wander at random and freeze where they touch ice, which grows into trees."};
    std::vector<ParamSpec> params_;
    Pane panes_[Frame::kSurfaces];
    Texture palette_;
    std::string paletteName_;
    ComPtr<ID3D11Buffer> stepConstants_, showConstants_, handConstants_;
    // Touches of the hand made since the window's picture was last drawn, and the pane they
    // were meant for.
    std::vector<Dab> pending_;
    std::string pendingKey_;
    long long pendingStamp_ = 0;  // the number of the latest stroke among them
    long long pendingFrom_ = 0;   // and the number the scene had before the first of them
    long long touches_ = 0;       // the number of the latest stroke of the hand there has been: see Pane::planted
    const ShaderLibrary* library_ = nullptr;
    PixelShader* copy_ = nullptr;
    PixelShader* step_ = nullptr;
    PixelShader* plant_ = nullptr;
    PixelShader* show_ = nullptr;
    PixelShader* field_ = nullptr;
    // For the panel: the window's pane as last drawn and as last counted.
    std::string shownKey_;
    long long shownRounds_ = -1;
    long long shownIce_ = -1;
    long long shownLoose_ = -1;
    std::vector<float> grown_;
    long long countedAt_ = -1;  // the round of the last count
    std::chrono::steady_clock::time_point lastCount_{};
};

}  // namespace uc::modules::frost

namespace uc::modules {

void register_frost(ModuleRegistry& registry) {
    registry.add(std::make_unique<frost::FrostModule>());
}

}  // namespace uc::modules
