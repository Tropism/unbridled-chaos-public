// Sandpiles: grains of sand on a table of squares, where any square with four grains topples
// on to its neighbours. A heap in the middle, or grains poured on with the mouse, spreads out
// by avalanches into a carpet with a pattern at every size. The table lives on the graphics
// card and is toppled there, a round at a time (step.hlsl); show.hlsl draws it. The rules are
// in Sand.h.
//
// A table is fixed by how it starts and how many rounds it has run: the scene holds those, so
// a bookmark, a poster or a frame of a video is made again by running the table from its
// start. What a scene does not hold is what has been poured on the window's table with the
// mouse (Module::stroke): that is in the table on the card and nowhere else. A picture saved
// of such a table is made from a copy of it; a bookmark of it comes back as the table was
// before anything was poured on it. The scene does hold the number of the latest stroke poured
// in it (the hidden setting "poured"), and a poured-on table is shown only for the scene
// with its number: a place, or a bookmark, that has the same settings is another scene and
// gets the table its settings make.
#include "Sand.h"

#include "kit/Module.h"
#include "kit/Palette.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

namespace uc::modules::sandpiles {
namespace {

const int kPaletteWidth = 1024;
struct Size {
    int width, height;
    const char* name;
};
const Size kSizes[] = {{256, 144, "256 x 144"}, {512, 288, "512 x 288"}, {1024, 576, "1024 x 576"}};
const int kSizeCount = static_cast<int>(sizeof(kSizes) / sizeof(kSizes[0]));
const double kMostRounds = 1e9;
const double kClosest = 12.0;           // the shortest view, in squares
const int kRoundsAtOnce = 16;           // rounds between looks at the clock, when catching up
const double kCountGap = 0.1;           // the table is counted this often, in seconds
const size_t kGraphLength = 240;        // and this many counts are kept for the graph
const double kMostAhead = 60.0;         // the clock waits for a card that is at least this many rounds behind
const size_t kMostPending = 4096;       // touches of the hand waiting to be put on the card: no more are kept
const long long kRestLookEvery = 1024;  // rounds between looks for a table at rest, when catching up
const double kMostStamp = 9e15;         // (whole numbers are exact in a double up to here)

// Must match the Table buffer in step.hlsl.
struct StepConstants {
    int32_t size[2];
    int32_t spare[2];
};
static_assert(sizeof(StepConstants) == 16, "must match the Table buffer in step.hlsl");

// Must match the Hand buffer in step.hlsl.
struct HandConstants {
    int32_t at[2];
    int32_t radius, grains;
    int32_t from[2];
    int32_t joined, spare;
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
    int32_t spare[2];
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
    setup.pile = scene.param("start", 0.0) >= 0.5 ? 0U : static_cast<uint32_t>(whole(scene, "pile", 50000.0, 1.0, 1000000.0));
    setup.level = static_cast<uint32_t>(whole(scene, "level", 0.0, 0.0, 3.0));
    setup.restarts = whole(scene, "restarts", 0.0, 0.0, 1e6);
    return setup;
}
// The hand's reach, in squares either side of the one it is on (0: that square alone); how many
// grains a touch gives each square; and whether dragging on the picture pours.
int handOf(const Scene& scene) {
    return whole(scene, "hand", 1.0, 1.0, kBroadestHand + 1.0) - 1;
}
int helpingOf(const Scene& scene) {
    return whole(scene, "helping", 1000.0, 1.0, 100000.0);
}
bool poursOn(const Scene& scene) {
    return scene.param("draw", 1.0) >= 0.5;
}

// Differs whenever the table would, at the same round, and for each time it has been started
// again.
// Take care in changing what goes into it: bookmarks keep a number made from it (markOf), and one
// whose number no longer fits opens at round 0.
std::string keyOf(const Setup& setup) {
    return numbers({static_cast<double>(setup.width), static_cast<double>(setup.height), static_cast<double>(setup.pile),
                    static_cast<double>(setup.level), static_cast<double>(setup.restarts)});
}

// A number for the scene's table, kept in the scene (the hidden setting "mark"), so that `tidy`
// can tell when a setting has made it another table: 1 to 16,777,215, exact in a double.
double markOf(const Scene& scene) {
    uint32_t hash = 2166136261U;
    for (const char c : keyOf(setupOf(scene))) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619U;
    return 1.0 + hash % 16777215U;
}

// The number of the latest touch of the hand on the table the scene shows, or 0: see
// Table::poured.
long long stampOf(const Scene& scene) {
    return static_cast<long long>(within(std::round(scene.param("poured", 0.0)), 0.0, kMostStamp));
}

long long roundsOf(const Scene& scene) {
    return static_cast<long long>(std::floor(within(scene.param("generation", 0.0), 0.0, kMostRounds)));
}
double speedOf(const Scene& scene) {
    return within(scene.param("speed", 2000.0), 1.0, 10000.0);
}

}  // namespace

class SandpilesModule final : public Module {
public:
    SandpilesModule() {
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
        scene.colour.palette = "Ember";
        return scene;
    }

    const std::vector<ParamSpec>& params() const override { return params_; }

    // The view is measured in squares, from the table's middle: as it opens, the whole table's
    // height.
    View2D openingView(const Scene& scene) const override { return View2D{0.0, 0.0, static_cast<double>(sizeOf(scene).height)}; }

    double shortestView(RenderContext&, const Scene&, int) const override { return kClosest; }

    void tidy(Scene& scene) const override {
        // (Read before the settings left out are filled in: a scene with no mark has none.)
        const double had = scene.param("mark", 0.0);
        Module::tidy(scene);
        // A setting that makes it another table (its size, its heap) starts that table's clock.
        // (A scene that has no mark yet, such as a place to visit, is taken as it comes.)
        const double mark = markOf(scene);
        if (had >= 1.0 && had != mark) scene.params["generation"] = 0.0;
        scene.params["mark"] = mark;
    }

    // The same size of table: the view carries over.
    bool samePicture(const Scene& a, const Scene& b) const override { return a.param("size", 1.0) == b.param("size", 1.0); }

    bool smoothsItself() const override { return true; }
    bool coloursInBands() const override { return false; }
    // An empty square is the palette's dark start.
    bool coloursDrift(const Scene&) const override { return false; }

    std::string note(const Scene&) const override { return "sandpiles"; }

    // The scene's clock is how many rounds of toppling the table has had, kept with a fraction
    // so that slow speeds add up.
    bool animate(Scene& scene, double seconds) override {
        if (scene.param("running", 1.0) < 0.5 || !(seconds > 0.0)) return false;
        const double before = within(scene.param("generation", 0.0), 0.0, kMostRounds);
        // A card that cannot keep up (or has a long way to catch up) is waited for, so that the
        // picture does not fall further and further behind the clock.
        const std::string key = keyOf(setupOf(scene));
        if (shownRounds_ >= 0 && before - static_cast<double>(shownRounds_) > std::max(speedOf(scene), kMostAhead) && shownKey_ == key)
            return true;
        // A table at rest stays as it is: its clock stops, until sand is poured on it.
        const Table& table = tables_[0];
        if (table.restFrom >= 0 && table.restFrom <= roundsOf(scene) && table.key == key && fits(table, stampFor(scene)) &&
            pending_.empty())
            return false;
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
        } else if (button == "again") {
            scene.params["generation"] = 0.0;
            // (Counted, so that a table poured on at round 0 is made afresh: see Setup.)
            scene.params["restarts"] = std::fmod(within(scene.param("restarts", 0.0), 0.0, 1e6) + 1.0, 1e6);
            scene.params["poured"] = 0.0;
            scene.params["mark"] = markOf(scene);
        }
    }

    // ---- Pouring on the table ----
    // The hand is as broad as its setting says, and half a square more.
    double brush(const Scene& scene) const override { return poursOn(scene) ? handOf(scene) + 0.5 : 0.0; }

    // (A table with no heap on it lies still until sand is poured.)
    bool showsByItself(const Scene& scene) const override { return setupOf(scene).pile > 0; }

    // A stroke is kept as touches of the hand until the window's picture is next drawn, which
    // is when they are put on the card. Touches that reach no square of the table are left out,
    // and a stroke with none left changes nothing. The scene is given the number of the stroke,
    // which the table will have too once the touches are on it: that is how a scene is known
    // for the one the poured-on table belongs to, and a place or a bookmark with the same
    // settings for another, which gets the table as it was before any pouring.
    void stroke(Scene& scene, const Stroke& stroke) override {
        if (!poursOn(scene)) return;
        const Setup setup = setupOf(scene);
        const std::string key = keyOf(setup);
        if (key != pendingKey_) pending_.clear();  // (touches meant for another table)
        pendingKey_ = key;
        // (The picture is measured in squares from the table's middle, upwards; the hand in
        // squares across and down from its top left corner.)
        std::vector<Dab> dabs;
        dabsFor(stroke.fromX + 0.5 * setup.width, 0.5 * setup.height - stroke.fromY, stroke.toX + 0.5 * setup.width,
                0.5 * setup.height - stroke.toY, handOf(scene), stroke.rubbing ? -1 : helpingOf(scene), stroke.begins, dabs);
        const bool noneWaiting = pending_.empty();
        bool any = false;
        for (const Dab& dab : dabs)
            if (reaches(dab, setup.width, setup.height)) {
                pending_.push_back(dab);
                any = true;
            }
        if (!any) return;
        if (pending_.size() > kMostPending) pending_.erase(pending_.begin(), pending_.end() - static_cast<long long>(kMostPending));
        // (The table still has the number the scene had before the strokes that are waiting.)
        if (noneWaiting || stampOf(scene) != pendingStamp_) pendingFrom_ = stampOf(scene);
        pendingStamp_ = ++touches_;
        scene.params["poured"] = static_cast<double>(pendingStamp_);
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const Setup setup = setupOf(scene);
        const long long wanted = roundsOf(scene);
        std::string line = "Round " + counted(wanted) + ".";
        if (shownRounds_ >= 0 && shownRounds_ < wanted && shownKey_ == keyOf(setup))
            line = "Round " + counted(shownRounds_) + ", on the way to " + counted(wanted) + ".";
        readout.lines.push_back(line);
        if (poursOn(scene))
            readout.lines.push_back(
                "Click to pour sand, drag to pour a line of it, and drag with the right button to sweep it away. The wheel, + and - and "
                "the "
                "arrow keys still move the view.");
        if (tables_[0].poured > 0 && tables_[0].key == keyOf(setup) && tables_[0].poured == stampFor(scene))
            readout.lines.push_back("Poured on by hand. Start again gives the table as it was before.");
        if (shownKey_ != keyOf(setup) || shownGrains_ < 0) return readout;
        readout.lines.push_back(counted(shownGrains_) + (shownGrains_ == 1 ? " grain on the table. " : " grains on the table. ") +
                                (topples_.empty() || topples_.back() <= 0.0f
                                     ? std::string("It is at rest.")
                                     : counted(static_cast<long long>(topples_.back())) +
                                           (topples_.back() == 1.0f ? " square is toppling." : " squares are toppling.")));
        if (topples_.size() < 2) return readout;
        readout.graph = topples_;
        readout.graphCaption = "squares toppling, lately";
        return readout;
    }

    // What step.hlsl has made of the scene's table at its round, one number a pixel: the grains
    // on the square under the pixel's middle (-1 beyond the table). A picture the table's own
    // size at the opening view is the table itself, square for pixel.
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        if (coarseness != 1 || width <= 0 || height <= 0 || !ready(context)) return false;
        Table table;
        const Setup setup = setupOf(scene);
        // (The window's table, if it has been poured on and has not gone past the round: the field
        // is then of the table as poured on. Otherwise the table from its start.)
        if (!bring(context, table, setup, stampFor(scene), roundsOf(scene), 1e9, tables_[0].poured > 0 ? &tables_[0] : nullptr))
            return false;
        Texture out = context.gpu.createTexture(width, height, DXGI_FORMAT_R32_FLOAT);
        if (!out) return false;
        Frame frame;
        frame.width = width;
        frame.height = height;
        draw(context, table, setup, scene, frame, out.target.Get(), field_->shader.Get());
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
        Table& table = tables_[surface];
        const Setup setup = setupOf(scene);
        const long long wanted = roundsOf(scene);
        const long long before = table.key == keyOf(setup) ? table.rounds : -1;
        // (A picture being saved may start from the window's table: see `bring`.)
        if (!bring(context, table, setup, stampFor(scene), wanted, frame.budgetSeconds,
                   surface == Frame::kExportSurface ? &tables_[0] : nullptr))
            return Drawn::Failed;
        // What the mouse has poured since the window's picture was last made goes on its table
        // now.
        if (surface == 0 && !pending_.empty()) {
            if (pendingKey_ == table.key) {
                touch(context, table, setup);
                countedAt_ = -1;  // (the count in the panel is out of date)
            }
            pending_.clear();
        }
        draw(context, table, setup, scene, frame, frame.target, show_->shader.Get());
        // Wait for the card, so that the time this took is known to whoever is counting.
        gpu.finish();
        if (gpu.lost()) return Drawn::Failed;
        if (surface == 0) {
            // For the panel: where the table has got to, and now and then how much sand is on it
            // and how many squares are toppling.
            if (shownKey_ != table.key || table.rounds < before) {
                topples_.clear();
                shownGrains_ = -1;
            }
            shownKey_ = table.key;
            shownRounds_ = table.rounds;
            const auto now = std::chrono::steady_clock::now();
            const bool stopped = table.rounds >= wanted && scene.param("running", 1.0) < 0.5;
            const bool due = std::chrono::duration<double>(now - lastCount_).count() >= kCountGap;
            // (And at once when the table has been found at rest on the way, which the panel
            // has yet to hear.)
            const bool restUnsaid = table.restFrom >= 0 && (topples_.empty() || topples_.back() > 0.0f);
            if (shownGrains_ < 0 || restUnsaid || (table.rounds != countedAt_ && (stopped || due))) {
                lastCount_ = now;
                countedAt_ = table.rounds;
                std::vector<uint8_t> bytes;
                if (gpu.read(table.cells[table.now], bytes)) {
                    const size_t count = bytes.size() / sizeof(float);
                    double grains = 0.0;
                    int toppling = 0;
                    for (size_t i = 0; i < count; ++i) {
                        float one;
                        std::memcpy(&one, bytes.data() + i * sizeof(float), sizeof(float));
                        grains += one;
                        toppling += one >= static_cast<float>(kTopplesAt) ? 1 : 0;
                    }
                    shownGrains_ = static_cast<long long>(grains + 0.5);
                    table.restFrom = toppling == 0 ? table.rounds : -1;
                    if (topples_.size() >= kGraphLength) topples_.erase(topples_.begin());
                    topples_.push_back(static_cast<float>(toppling));
                }
            }
        }
        return table.rounds >= wanted ? Drawn::Finished : Drawn::Unfinished;
    }

private:
    // A table on the card: two grids of squares, written turn and turn about.
    struct Table {
        Texture cells[2];
        int now = 0;  // which of the two holds the present
        std::string key;
        long long rounds = -1;
        // 0 until the hand has touched it, and then the number of the latest stroke put on it,
        // counted over every table there has been (`touches_`): two tables with the same number
        // here are the same table, one a copy of the other. A table with any is no longer the one
        // its key and round name, and is shown only for a scene that has the same number (the
        // hidden setting "poured").
        long long poured = 0;
        // Not below 0 once the table has been found at rest: the round it was found so at. It
        // will be the same at every round after, so none of them need working out.
        long long restFrom = -1;
        long long lookedAt = 0;  // the round it was last looked at for that, when catching up
    };

    // Whether a table is the one a scene with this number for its latest touch shows: a table
    // never poured on is anyone's, a table poured on only the scene's it was poured on in.
    static bool fits(const Table& table, long long stamp) { return table.poured == 0 || table.poured == stamp; }

    // The number the scene's table has: the scene's own, or, while strokes made in this scene
    // wait to be put on the card, the number the scene had before them.
    long long stampFor(const Scene& scene) const {
        const long long stamp = stampOf(scene);
        return !pending_.empty() && stamp == pendingStamp_ ? pendingFrom_ : stamp;
    }

    bool ready(RenderContext& context) {
        if (library_ != &context.shaders) {
            library_ = &context.shaders;
            copy_ = context.shaders.pixel("modules/sandpiles/step.hlsl", "copyPixel");
            step_ = context.shaders.pixel("modules/sandpiles/step.hlsl", "stepPixel");
            pour_ = context.shaders.pixel("modules/sandpiles/step.hlsl", "pourPixel");
            show_ = context.shaders.pixel("modules/sandpiles/show.hlsl", "showPixel");
            field_ = context.shaders.pixel("modules/sandpiles/show.hlsl", "fieldPixel");
            stepConstants_ = context.gpu.createConstants(sizeof(StepConstants));
            showConstants_ = context.gpu.createConstants(sizeof(ShowConstants));
            handConstants_ = context.gpu.createConstants(sizeof(HandConstants));
            for (Table& table : tables_) table = Table{};
            palette_ = Texture{};
        }
        return copy_->ok() && step_->ok() && pour_->ok() && show_->ok() && field_->ok() && stepConstants_ && showConstants_ &&
               handConstants_;
    }

    // Brings a table to a round of a setup: from where it is if it is the same table and not yet
    // that far, from its start otherwise. It stops when `seconds` have gone, with the table as
    // far as it got: the caller sees from Table::rounds whether that was all the way.
    // `stamp` is the scene's number for its latest touch of the hand: a table poured on in
    // another scene (a place opened over it, a bookmark made before the pouring) is not this
    // scene's, and is made afresh.
    // `like`, if given, is another table that may be copied when it is the same table and nearer
    // the round wanted, and is copied whenever it has been poured on differently from this one
    // (and has not gone past the round wanted), since then no running from the start would give
    // it.
    // A table found at rest is not stepped: it would only stay as it is.
    bool bring(RenderContext& context, Table& table, const Setup& setup, long long stamp, long long wanted, double seconds,
               const Table* like) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        const std::string key = keyOf(setup);
        const PixelRect all{0, 0, setup.width, setup.height};
        ID3D11ShaderResourceView* none = nullptr;
        const auto serves = [&](const Table& one) {
            return one.key == key && one.rounds >= 0 && (one.rounds <= wanted || (one.restFrom >= 0 && one.restFrom <= wanted)) &&
                   fits(one, stamp);
        };
        const bool afresh = !serves(table);
        const bool borrow = like && like != &table && serves(*like) &&
                            (afresh || like->rounds > table.rounds || like->poured != table.poured) && like->cells[like->now] &&
                            like->cells[like->now].width == setup.width && like->cells[like->now].height == setup.height;
        setTable(context, setup);
        if (afresh || borrow) {
            table.rounds = -1;  // (until it is whole again: a failure below leaves no half-made table)
            for (Texture& cells : table.cells)
                if (!cells || cells.width != setup.width || cells.height != setup.height) {
                    cells = gpu.createTexture(setup.width, setup.height, DXGI_FORMAT_R32_FLOAT);
                    if (!cells) return false;
                }
            Texture start;
            if (!borrow) {
                const std::vector<uint32_t> grains = startOf(setup);
                std::vector<float> asFloats(grains.size());
                for (size_t i = 0; i < grains.size(); ++i) asFloats[i] = static_cast<float>(grains[i]);
                start = gpu.createTable(setup.width, setup.height, DXGI_FORMAT_R32_FLOAT, asFloats.data(), sizeof(float));
                if (!start) return false;
            }
            ID3D11ShaderResourceView* from = borrow ? like->cells[like->now].resource.Get() : start.resource.Get();
            device->PSSetShaderResources(0, 1, &from);
            gpu.drawRect(table.cells[0].target.Get(), all, copy_->shader.Get());
            device->PSSetShaderResources(0, 1, &none);
            table.now = 0;
            table.key = key;
            table.rounds = borrow ? like->rounds : 0;
            table.poured = borrow ? like->poured : 0;
            table.restFrom = borrow ? like->restFrom : -1;
            table.lookedAt = table.rounds;
        }
        if (table.restFrom >= 0) table.rounds = wanted;  // (at rest: every later round is the same, and so is every one back to it)
        if (table.rounds >= wanted) return !gpu.lost();

        const auto began = std::chrono::steady_clock::now();
        while (table.rounds < wanted) {
            const long long batch = std::min<long long>(wanted - table.rounds, kRoundsAtOnce);
            for (long long i = 0; i < batch; ++i) {
                ID3D11ShaderResourceView* from = table.cells[table.now].resource.Get();
                device->PSSetShaderResources(0, 1, &from);
                gpu.drawRect(table.cells[1 - table.now].target.Get(), all, step_->shader.Get());
                device->PSSetShaderResources(0, 1, &none);
                table.now = 1 - table.now;
            }
            table.rounds += batch;
            if (table.rounds >= wanted) break;
            gpu.finish();
            if (gpu.lost()) return false;
            // With a long way still to go, look now and then whether it has come to rest.
            if (table.rounds - table.lookedAt >= kRestLookEvery) {
                table.lookedAt = table.rounds;
                if (toppling(context, table) == 0) {
                    table.restFrom = table.rounds;
                    table.rounds = wanted;
                    break;
                }
            }
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() >= seconds) break;
        }
        return !gpu.lost();
    }

    // How many squares of a table hold enough to topple (or -1 if the card will not say).
    int toppling(RenderContext& context, const Table& table) {
        std::vector<uint8_t> bytes;
        if (!context.gpu.read(table.cells[table.now], bytes)) return -1;
        int count = 0;
        for (size_t i = 0; i + sizeof(float) <= bytes.size(); i += sizeof(float)) {
            float one;
            std::memcpy(&one, bytes.data() + i, sizeof(float));
            count += one >= static_cast<float>(kTopplesAt) ? 1 : 0;
        }
        return count;
    }

    // Puts the touches of the hand that are waiting on to a table, in the order they were made.
    void touch(RenderContext& context, Table& table, const Setup& setup) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        if (!table.cells[0] || !table.cells[1] || table.rounds < 0) return;
        setTable(context, setup);
        const PixelRect all{0, 0, setup.width, setup.height};
        ID3D11ShaderResourceView* none = nullptr;
        ID3D11Buffer* buffer = handConstants_.Get();
        device->PSSetConstantBuffers(1, 1, &buffer);
        for (const Dab& dab : pending_) {
            HandConstants constants{};
            constants.at[0] = dab.x;
            constants.at[1] = dab.y;
            constants.radius = dab.radius;
            constants.grains = dab.grains;
            constants.from[0] = dab.fromX;
            constants.from[1] = dab.fromY;
            constants.joined = dab.joined ? 1 : 0;
            gpu.setConstants(handConstants_.Get(), &constants, sizeof(constants));
            ID3D11ShaderResourceView* from = table.cells[table.now].resource.Get();
            device->PSSetShaderResources(0, 1, &from);
            gpu.drawRect(table.cells[1 - table.now].target.Get(), all, pour_->shader.Get());
            device->PSSetShaderResources(0, 1, &none);
            table.now = 1 - table.now;
            table.poured = pendingStamp_;
            table.restFrom = -1;  // (until it is counted again)
        }
    }

    // Hands the table's size to the card, for step.hlsl.
    void setTable(RenderContext& context, const Setup& setup) {
        Gpu& gpu = context.gpu;
        StepConstants constants{};
        constants.size[0] = setup.width;
        constants.size[1] = setup.height;
        gpu.setConstants(stepConstants_.Get(), &constants, sizeof(constants));
        ID3D11Buffer* buffer = stepConstants_.Get();
        gpu.context()->PSSetConstantBuffers(0, 1, &buffer);
    }

    // Draws the table as the scene's view sees it, with show.hlsl's `shader`.
    void draw(RenderContext& context, const Table& table, const Setup& setup, const Scene& scene, const Frame& frame,
              ID3D11RenderTargetView* target, ID3D11PixelShader* shader) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        const double cellsPerPixel = within(scene.view.height, 1e-3, 1e9) / frame.height;
        // The frame's middle, in squares across and down from the table's top left corner.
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
        ID3D11ShaderResourceView* inputs[2] = {table.cells[table.now].resource.Get(), palette_ ? palette_.resource.Get() : nullptr};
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
        start.help = "What is on the table at round 0: one tall heap on the middle square, or nothing, for you to pour on.";
        start.kind = ParamSpec::Kind::Choice;
        start.choices = {"A heap in the middle", "An empty table"};
        start.highest = 1.0;
        params_.push_back(start);

        ParamSpec pile;
        pile.id = "pile";
        pile.label = "Grains in the heap";
        pile.help =
            "How many grains the heap has. It all starts on one square, and topples outwards until no square holds four. "
            "More grains, a bigger carpet, with the smaller ones' patterns inside it.";
        pile.kind = ParamSpec::Kind::Whole;
        pile.lowest = 1.0;
        pile.highest = 1000000.0;
        pile.start = 50000.0;
        pile.logarithmic = true;
        pile.showWith = "start";
        pile.showWithValue = 0.0;
        params_.push_back(pile);

        ParamSpec level;
        level.id = "level";
        level.label = "Sand everywhere";
        level.help =
            "How many grains every square has to begin with. With 3, every square is one grain short of toppling, and a "
            "single grain sets off an avalanche that crosses the table.";
        level.kind = ParamSpec::Kind::Whole;
        level.lowest = 0.0;
        level.highest = 3.0;
        level.start = 0.0;
        params_.push_back(level);

        ParamSpec size;
        size.id = "size";
        size.label = "Table";
        size.help = "How many squares the table has, across and down. Sand that topples off its edge is gone.";
        size.kind = ParamSpec::Kind::Choice;
        for (const Size& one : kSizes) size.choices.push_back(one.name);
        size.highest = kSizeCount - 1;
        size.start = 1.0;
        size.resetsView = true;
        params_.push_back(size);

        ParamSpec speed;
        speed.id = "speed";
        speed.label = "Speed";
        speed.help = "Rounds of toppling a second. In a round every square with four grains or more topples at once.";
        speed.lowest = 1.0;
        speed.highest = 10000.0;
        speed.start = 2000.0;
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
        stepButton.label = "One round";
        stepButton.help = "Stops the clock and topples every square that can: each gives away all the fours it has.";
        stepButton.kind = ParamSpec::Kind::Button;
        params_.push_back(stepButton);

        ParamSpec again;
        again.id = "again";
        again.label = "Start again";
        again.help = "Back to round 0, with the same start. What has been poured on is gone.";
        again.kind = ParamSpec::Kind::Button;
        params_.push_back(again);

        ParamSpec drawing;
        drawing.id = "draw";
        drawing.label = "Pour with the mouse";
        drawing.help =
            "A click on the picture then pours sand on that square, dragging pours it on every square passed over, and "
            "dragging with the right button sweeps sand away. The wheel, + and - and the arrow keys still move the view. Unticked, "
            "dragging moves the view. What is poured is not kept in a bookmark.";
        drawing.kind = ParamSpec::Kind::Toggle;
        drawing.start = 1.0;
        params_.push_back(drawing);

        ParamSpec helping;
        helping.id = "helping";
        helping.label = "Grains a touch";
        helping.help = "How many grains a touch pours on each square under the hand. One grain at a time shows single avalanches.";
        helping.kind = ParamSpec::Kind::Whole;
        helping.lowest = 1.0;
        helping.highest = 100000.0;
        helping.start = 1000.0;
        helping.logarithmic = true;
        helping.showWith = "draw";
        helping.showWithValue = 1.0;
        params_.push_back(helping);

        ParamSpec hand;
        hand.id = "hand";
        hand.label = "Hand";
        hand.help = "How broad the hand is: 1 pours on one square, 2 on a patch three squares across, and so on.";
        hand.kind = ParamSpec::Kind::Whole;
        hand.lowest = 1.0;
        hand.highest = kBroadestHand + 1.0;
        hand.start = 1.0;
        hand.showWith = "draw";
        hand.showWithValue = 1.0;
        params_.push_back(hand);

        ParamSpec generation;
        generation.id = "generation";
        generation.label = "Round";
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

        ParamSpec poured;
        poured.id = "poured";
        poured.label = "Latest touch of the hand";
        poured.hidden = true;  // which poured-on table is this scene's: see Table::poured
        poured.lowest = 0.0;
        poured.highest = kMostStamp;
        params_.push_back(poured);

        ParamSpec mark;
        mark.id = "mark";
        mark.label = "Table's mark";
        mark.hidden = true;  // which table the clock belongs to: see markOf
        mark.lowest = 0.0;
        mark.highest = 16777216.0;
        // (It starts as the opening table's own mark, so that the opening scene has one.)
        Scene opening;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) opening.params[spec.id] = spec.start;
        mark.start = markOf(opening);
        params_.push_back(mark);
    }

    ModuleInfo info_{"sandpiles", "Sandpiles", "Grains of sand that topple four at a time, and the carpets their avalanches leave."};
    std::vector<ParamSpec> params_;
    Table tables_[Frame::kSurfaces];
    Texture palette_;
    std::string paletteName_;
    ComPtr<ID3D11Buffer> stepConstants_, showConstants_, handConstants_;
    // Touches of the hand made since the window's picture was last drawn, and the table they
    // were meant for.
    std::vector<Dab> pending_;
    std::string pendingKey_;
    long long pendingStamp_ = 0;  // the number of the latest stroke among them
    long long pendingFrom_ = 0;   // and the number the scene had before the first of them
    long long touches_ = 0;       // the number of the latest stroke of the hand there has been: see Table::poured
    const ShaderLibrary* library_ = nullptr;
    PixelShader* copy_ = nullptr;
    PixelShader* step_ = nullptr;
    PixelShader* pour_ = nullptr;
    PixelShader* show_ = nullptr;
    PixelShader* field_ = nullptr;
    // For the panel: the window's table as last drawn and as last counted.
    std::string shownKey_;
    long long shownRounds_ = -1;
    long long shownGrains_ = -1;
    std::vector<float> topples_;
    long long countedAt_ = -1;  // the round of the last count
    std::chrono::steady_clock::time_point lastCount_{};
};

}  // namespace uc::modules::sandpiles

namespace uc::modules {

void register_sandpiles(ModuleRegistry& registry) {
    registry.add(std::make_unique<sandpiles::SandpilesModule>());
}

}  // namespace uc::modules
