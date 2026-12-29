// The bifurcation diagram: one number fed back into a simple rule, over and over. Across the
// picture goes the rule's own number (r, say); up it go the values the rule keeps coming back to
// once it has settled. One value, then two, then four, then chaos, with windows of order in it.
//
// Maps.h has the rules (plain sums, tested on the processor). The picture is a count: for every
// pixel across there is a column of separate runs of the rule, kept on the graphics card in double
// precision (step.hlsl moves them on a go), and every go each run adds one to the pixel its value
// is in (points.hlsl); tone.hlsl turns the counts into colours. Graphics without double precision
// cannot keep the runs, so there the processor does (`advance`: those two shaders over again in
// C++, a change to one being a change to both), and the card only colours the count. Kit's CountCanvas does much the
// same for points of the plane, in single precision and from one cloud of points for every view;
// here the runs are laid out to fit the view, which is what lets the diagram be looked into deeply.
//
// The other picture is the cobweb of one setting of the rule's number (cobweb.hlsl): why that
// setting settles, or does not. It is the diagram's companion for the place under the pointer.
#include "Maps.h"

#include "kit/Crew.h"
#include "kit/Module.h"
#include "kit/Palette.h"
#include "kit/Words.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

namespace uc::modules::bifurcation {
namespace {

// Every pixel across the picture has this many runs of the rule. (Few, and many goes each: what
// costs the time is bringing them to where they settle, which goes by how many there are.)
const int kRows = 64;
// A picture is finished when a pixel would have this many values in it, were the values spread
// evenly up the picture...
const double kEnough = 120.0;
// ...or when the runs have had this many goes, whichever comes first: looking closely at the
// thick of chaos, few values land in the picture, and it would take all day.
const double kMostTurns = 60000.0;
// A picture is never taken to be emptier than this: where less than this share of the values
// lands in it, it is left dim and grainy, which is what it is.
const double kLeastShare = 0.002;
// While the view is moving the runs are not started afresh: they are moved on this many goes at
// the new settings of the rule's number, which are close to the old, and counted at once.
const int kQuickSettle = 32;
// ...and counted for at least this many goes, however little time there is.
const double kQuickLeast = 24.0;
// The longest a frame spends counting while the view is moving.
const double kMovingSeconds = 0.004;
// How many times busier than an even spread is shown as brightest, at a Brightness of 1.
const double kBrightest = 60.0;
// How much of the palette the range from faintest to busiest is spread over, at a Stretch of 1.
const double kPaletteSpan = 0.75;
const int kPaletteWidth = 1024;
// A pixel is never narrower than this, in the picture's own units: nearer, and doubles run out.
const double kFinestPixel = 1.0e-12;
const double kFinestCobwebPixel = 1.0e-6;
const double kWidest = 1000.0;
// A cobweb's lines are this share of the picture's height thick.
const double kLineShare = 0.0016;

const char* const kNumberIds[kMaps] = {"logisticAt", "sineAt", "tentAt", "quadraticAt", "cubicAt"};
const char* const kPages[kMaps] = {"logistic-map", "sine-map", "tent-map", "quadratic-map", "cubic-map"};

// Must match the buffers in step.hlsl, points.hlsl, tone.hlsl and cobweb.hlsl.
struct RuleConstants {
    double left, perColumn, seedLow, seedSpan, least, most, nudge, perRow;
    uint32_t map, mode, turn, firstColumn;
};
struct ViewConstants {
    double valueMiddle, perValue;
    uint32_t columns, rows;
    float perTurn, spare;
};
struct ToneConstants {
    float perBin, gain, top, colourOffset;
    float colourSpan;
    uint32_t colourBy;
    float spare[2];
    float background[3];
    float spare1;
};
struct CobwebConstants {
    float middle[2], reach[2];
    float frameSize[2], thick, number;
    float from;
    uint32_t map;
    int32_t steps, spare;
    float colourOffset, colourStretch, least, most;
};

double seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double within(double value, double low, double high, double otherwise) {
    if (!(value == value)) return otherwise;
    return value < low ? low : (value > high ? high : value);
}

int mapOf(const Scene& scene) {
    const int map = static_cast<int>(scene.param("map", 0.0));
    return map >= 0 && map < kMaps ? map : 0;
}

bool cobwebOf(const Scene& scene) {
    return scene.param("show", 0.0) >= 0.5;
}

double widenOf(const Scene& scene) {
    return within(scene.param("widen", 1.0), 1.0, kWidest, 1.0);
}

// The setting of the rule's number that a cobweb is of.
//
// The tent map's stops a little short of 2. At 2 exactly every go doubles the number, which in
// binary only moves its digits along: a run has thrown all its digits away within a few dozen
// goes and sits at nothing ever after, which is the arithmetic's doing and not the rule's.
double mostFor(int map) {
    return map == kTent ? 1.9999 : mapInfo(map).most;
}

double numberOf(const Scene& scene) {
    const int map = mapOf(scene);
    const MapInfo& info = mapInfo(map);
    return within(scene.param(kNumberIds[map], info.example), info.least, mostFor(map), info.example);
}

// Which picture a view is of: the rule, and whether it is a cobweb.
int kindOf(const Scene& scene) {
    return mapOf(scene) * 2 + (cobwebOf(scene) ? 1 : 0);
}

// Where a cobweb's run starts, and where it has got to after the goes that are left out.
double cobwebStart(const Scene& scene) {
    const int map = mapOf(scene);
    const MapInfo& info = mapInfo(map);
    const double p = numberOf(scene);
    double x = info.seedLow + (info.seedHigh - info.seedLow) * within(scene.param("from", 0.3), 0.0, 1.0, 0.3);
    const int skipped = static_cast<int>(within(scene.param("skip", 0.0), 0.0, 5000.0, 0.0));
    for (int i = 0; i < skipped; ++i) x = apply(map, p, x);
    return x;
}

std::string shortNumber(double value, int figures = 6) {
    char text[48];
    std::snprintf(text, sizeof(text), "%.*g", figures, value);
    return text;
}

// What becomes of the rule at this setting, in a few words.
std::string fateWords(const Fate& fate) {
    if (fate.away) return "flies away";
    if (fate.period == 1) return "settles on one value";
    if (fate.period > 1) return "a cycle of " + std::to_string(fate.period);
    if (fate.lyapunov > 0.0) return "chaos";
    return "still settling";
}

// What a picture of the diagram is a count of: which runs, and where their values go in it.
struct Picture {
    int map = -1;
    int width = 0, height = 0;
    double left = 0.0, perColumn = 0.0;        // the rule's number at the whole picture's left edge, and a pixel's worth of it
    int firstColumn = 0;                       // which column of the whole picture this one's first is
    double valueMiddle = 0.0, perValue = 0.0;  // the value at mid height, and how much of half the height one unit of value is
    int settle = 0;                            // goes before counting
    // Of the whole picture this is part of (itself, unless it is one tile of a saved picture):
    double share = 1.0;      // the share of the runs' values that land in it
    double wholeRows = 1.0;  // how many pixels tall it is
    double wanted = 0.0;     // how many goes to count
    double nudge = 0.0;
    double wholeTop = 0.0;  // the value at the top of the whole picture

    bool sameCount(const Picture& other) const {
        return map == other.map && width == other.width && height == other.height && left == other.left && perColumn == other.perColumn &&
               firstColumn == other.firstColumn && valueMiddle == other.valueMiddle && perValue == other.perValue &&
               settle == other.settle && wholeRows == other.wholeRows && wholeTop == other.wholeTop;
    }
};

// A number rounded to a grid much finer than `span`, so that two sums that should give the same
// number, and differ in their last digits, do.
double snapped(double value, double span) {
    if (!(span > 0.0)) return value;
    const double grid = std::exp2(std::round(std::log2(span)) - 20.0);
    return std::round(value / grid) * grid;
}

class BifurcationModule final : public Module {
public:
    BifurcationModule() { buildParams(); }

    const ModuleInfo& info() const override { return info_; }
    const std::vector<ParamSpec>& params() const override { return params_; }
    std::string note(const Scene& scene) const override { return kPages[mapOf(scene)]; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.colour.palette = "Ember";
        scene.view = openingView(scene);
        return scene;
    }

    // The diagram: the whole stretch of the rule's number worth looking at, across a picture 16
    // wide and 9 tall. A cobweb: the square the values live in, with a little room.
    View2D openingView(const Scene& scene) const override {
        const int map = mapOf(scene);
        const MapInfo& info = mapInfo(map);
        if (cobwebOf(scene)) {
            const double middle = (info.bottom + info.top) * 0.5;
            return {middle, middle, (info.top - info.bottom) * 1.12};
        }
        const double widen = widenOf(scene);
        return {(info.low + info.high) * 0.5 * widen, (info.bottom + info.top) * 0.5 * plainScale(map),
                (info.high - info.low) * widen * 9.0 / 16.0};
    }

    // `tidy` has already put the view where a changed setting wants it.
    View2D firstView(const Scene& scene) const override { return scene.view; }

    double shortestView(RenderContext&, const Scene& scene, int pictureHeight) const override {
        const double rows = std::max(pictureHeight, 1);
        return cobwebOf(scene) ? rows * kFinestCobwebPixel : rows * kFinestPixel * widenOf(scene);
    }

    bool smoothsItself() const override { return true; }
    bool coloursInBands() const override { return false; }

    // The view can glide between two scenes of one rule drawn the same way. (A cobweb's own
    // settings change what is drawn in the square, not where the square is.)
    bool samePicture(const Scene& p, const Scene& q) const override {
        if (kindOf(p) != kindOf(q)) return false;
        return cobwebOf(p) || widenOf(p) == widenOf(q);
    }

    // The view is in the picture's own units, and those go by the rule, by which picture it is
    // and by how far the diagram is widened. Two hidden settings say which of those the scene's
    // view was made for; when a setting has changed since, the view is put right here: the
    // opening view for another rule, the view the diagram was left at when coming back from a
    // cobweb, and the same middle when only the widening has changed.
    void tidy(Scene& scene) const override {
        const bool marked = scene.params.count("viewOf") != 0 && scene.params.count("viewWiden") != 0;
        const int wasKind = marked ? static_cast<int>(scene.param("viewOf", 0.0)) : -1;
        const double wasWiden = within(scene.param("viewWiden", 1.0), 1.0, kWidest, 1.0);
        Module::tidy(scene);
        const int kind = kindOf(scene);
        if (marked && wasKind != kind) {
            const Point2D centre = centreOf(scene.view);
            if (wasKind / 2 != kind / 2) {
                scene.params["widen"] = 1.0;
                scene.params["backHeight"] = 0.0;
                scene.view = openingView(scene);
            } else if (cobwebOf(scene)) {
                scene.params["backX"] = within(centre.x / wasWiden, -100.0, 100.0, 0.0);
                scene.params["backY"] = within(centre.y, -100.0, 100.0, 0.0);
                scene.params["backHeight"] = within(scene.view.height, 0.0, 1.0e6, 0.0);
                scene.view = openingView(scene);
            } else {
                scene.view = diagramLeftAt(scene);
            }
        } else if (marked && !cobwebOf(scene) && wasWiden != widenOf(scene)) {
            const Point2D centre = centreOf(scene.view);
            scene.view = View2D{centre.x * widenOf(scene) / wasWiden, centre.y, scene.view.height};
        }
        scene.params["viewOf"] = kind;
        scene.params["viewWiden"] = widenOf(scene);
    }

    ProbeTools probeTools(const Scene& scene) const override {
        ProbeTools tools;
        tools.plainPlaces = true;
        if (cobwebOf(scene)) {
            tools.companion = "The diagram it comes from";
        } else {
            tools.companion = "Cobweb of this place";
            tools.overlay = "Where it settles here";
        }
        return tools;
    }

    bool companion(const Scene& scene, const Probe& probe, Companion& out) const override {
        const int map = mapOf(scene);
        const MapInfo& info = mapInfo(map);
        out = Companion{};
        out.scene = scene;
        if (!cobwebOf(scene)) {
            // The diagram's companion: the cobweb of the setting under the pointer.
            const double p = probe.x / widenOf(scene);
            if (!(p >= info.least && p <= info.most)) return false;
            const Point2D centre = centreOf(scene.view);
            out.scene.params["show"] = 1.0;
            out.scene.params[kNumberIds[map]] = p;
            out.scene.params["backX"] = within(centre.x / widenOf(scene), -100.0, 100.0, 0.0);
            out.scene.params["backY"] = within(centre.y, -100.0, 100.0, 0.0);
            out.scene.params["backHeight"] = within(scene.view.height, 0.0, 1.0e6, 0.0);
            out.scene.view = openingView(out.scene);
            out.title = std::string(info.symbol) + " = " + shortNumber(p) + ": " + fateWords(fateFor(map, p));
        } else {
            // A cobweb's companion: the diagram, where it was left, with the cobweb's setting marked.
            out.scene.params["show"] = 0.0;
            out.scene.view = diagramLeftAt(out.scene);
            out.title = "The diagram";
            out.hasProbe = true;
            out.probe.x = numberOf(scene) * widenOf(scene);
            out.probe.y = centreOf(out.scene.view).y;
            out.probe.held = true;
        }
        out.scene.params["viewOf"] = kindOf(out.scene);
        out.scene.params["viewWiden"] = widenOf(out.scene);
        return true;
    }

    // Over the diagram: the values the rule settles to at the setting under the pointer, ringed
    // (a cycle), or a couple of hundred of the values it wanders through, as dots (chaos).
    void overlay(const Scene& scene, const Probe& probe, Overlay& out) const override {
        if (cobwebOf(scene)) return;
        const int map = mapOf(scene);
        const MapInfo& info = mapInfo(map);
        const double widen = widenOf(scene), scale = plainScale(map);
        const double p = probe.x / widen;
        if (!(p >= info.least && p <= info.most)) return;
        const Fate& fate = fateFor(map, p);
        if (fate.away) return;
        // (The cubic map is its own mirror image: what one run settles to, upside down, is what
        // another does, and the picture shows both.)
        const bool twins = map == kCubic;
        if (!fate.cycle.empty()) {
            for (const double value : fate.cycle) out.marks.push_back({probe.x, value * scale});
            if (twins) {
                for (const double value : fate.cycle) {
                    bool there = false;
                    for (const double other : fate.cycle) there = there || std::fabs(other + value) < 1e-6;
                    if (!there) out.marks.push_back({probe.x, -value * scale});
                }
            }
            return;
        }
        double x = (info.seedLow + info.seedHigh) * 0.5 + (info.seedHigh - info.seedLow) * 0.1;
        for (int i = 0; i < 2000; ++i) x = apply(map, p, x);
        for (int i = 0; i < 200; ++i) {
            x = apply(map, p, x);
            out.dots.push_back({probe.x, (twins && i % 2 == 1 ? -x : x) * scale});
        }
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const int map = mapOf(scene);
        const MapInfo& info = mapInfo(map);
        if (!cobwebOf(scene)) {
            const Canvas& canvas = canvases_[0];
            if (canvas.has && canvas.turns > 0.0) {
                const double runs = static_cast<double>(canvas.picture.width) * kRows;
                readout.lines.push_back(plainNumber(runs) + " runs of the rule, " + plainNumber(canvas.turns) +
                                        (canvas.done() ? " goes each." : " goes each so far."));
            }
            return readout;
        }
        const double p = numberOf(scene);
        const Fate& fate = fateFor(map, p);
        readout.lines.push_back(std::string(info.symbol) + " = " + shortNumber(p, 10));
        if (fate.away) {
            readout.lines.push_back("The value flies away.");
        } else if (fate.period == 1) {
            readout.lines.push_back("Settles on one value: " + shortNumber(fate.cycle.empty() ? 0.0 : fate.cycle[0]) + ".");
        } else if (fate.period > 1) {
            std::string line = "Settles into a cycle of " + std::to_string(fate.period);
            if (!fate.cycle.empty() && fate.period <= 8) {
                line += ":";
                for (const double value : fate.cycle) line += " " + shortNumber(value, 4);
            }
            readout.lines.push_back(line + ".");
        } else if (fate.lyapunov > 0.0) {
            readout.lines.push_back("Chaos: it never settles.");
        } else {
            readout.lines.push_back("Still settling after 20,000 goes.");
        }
        if (!fate.away)
            readout.lines.push_back("Lyapunov exponent " + shortNumber(fate.lyapunov, 3) +
                                    (fate.lyapunov > 0.0 ? " (above 0: chaos)." : "."));
        readout.graph = series(map, p, cobwebStart(scene), 160);
        for (float& value : readout.graph)
            if (!(std::fabs(value) < 1e5f)) value = 0.0f;
        readout.graphCaption = "x, go by go";
        return readout;
    }

    bool onProcessor(int surface) const override { return surface >= 0 && surface < Frame::kSurfaces && diagramOnProcessor_[surface]; }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        if (!frame.target || frame.width <= 0 || frame.height <= 0) return Drawn::Failed;
        if (!ready(context)) return Drawn::Failed;
        Canvas& canvas = canvases_[frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0];
        // (A cobweb is light work, and the card's whatever it lacks.)
        diagramOnProcessor_[frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0] = byProcessor_ && !cobwebOf(scene);
        if (cobwebOf(scene)) return drawCobweb(context, canvas, scene, frame);

        Gpu& gpu = context.gpu;
        const bool saving = frame.surface == Frame::kExportSurface;
        const double budget = frame.moving ? std::min(frame.budgetSeconds, kMovingSeconds) : frame.budgetSeconds;
        if (!count(gpu, canvas, pictureOf(canvas, scene, frame.width, frame.height, frame.crop), saving, frame.moving, budget))
            return Drawn::Failed;
        if (!palette(gpu, canvas, scene.colour)) return Drawn::Failed;

        // ---- The counts, as a picture ----
        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        const double brightness = within(scene.param("brightness", 1.0), 0.05, 200.0, 1.0);
        ToneConstants tone{};
        tone.perBin = static_cast<float>(perBin(canvas));
        tone.gain = static_cast<float>(4.0 * brightness);
        tone.top = static_cast<float>(1.0 / std::log(1.0 + 4.0 * kBrightest));
        tone.colourOffset = static_cast<float>(offset - std::floor(offset));
        tone.colourSpan = static_cast<float>(kPaletteSpan / colour.stretch);
        tone.colourBy = scene.param("colourBy", 0.0) >= 0.5 ? 1u : 0u;
        tone.background[0] = 0.0012f;
        tone.background[1] = 0.0016f;
        tone.background[2] = 0.0035f;
        gpu.setConstants(canvas.toneConstants.Get(), &tone, sizeof(tone));
        ID3D11DeviceContext* device = gpu.context();
        ID3D11Buffer* buffer = canvas.toneConstants.Get();
        device->PSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* read[2] = {canvas.hits.resource.Get(), canvas.palette.resource.Get()};
        device->PSSetShaderResources(0, 2, read);
        ID3D11SamplerState* sampler = gpu.linearWrapSampler();
        device->PSSetSamplers(0, 1, &sampler);
        gpu.drawRect(frame.target, {0, 0, frame.width, frame.height}, tone_->shader.Get());
        ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
        device->PSSetShaderResources(0, 2, none);
        if (gpu.lost()) return Drawn::Failed;
        return canvas.done() ? Drawn::Finished : Drawn::Unfinished;
    }

    // For the tests: how busy each pixel is, against an even spread of the values up the picture,
    // once the picture is finished. With the colours set to show order and chaos, it is what they
    // go by: the average, over the values that landed in the pixel, of their runs' Lyapunov
    // exponents (from -0.7 or less as 0, to 0.7 or more as 1).
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field, int) override {
        if (width <= 0 || height <= 0 || cobwebOf(scene) || !ready(context)) return false;
        Canvas& canvas = canvases_[Frame::kExportSurface];
        const Picture picture = pictureOf(canvas, scene, width, height, Crop{});
        for (int i = 0; i < 100000 && !(canvas.has && canvas.picture.sameCount(picture) && canvas.done()); ++i)
            if (!count(context.gpu, canvas, picture, true, false, 0.05)) return false;
        std::vector<uint8_t> bytes;
        const size_t pixels = static_cast<size_t>(width) * height;
        if (!context.gpu.read(canvas.hits, bytes) || bytes.size() % pixels != 0 || bytes.size() / pixels < sizeof(float)) return false;
        const size_t stride = bytes.size() / pixels;
        if (stride < 2 * sizeof(float)) return false;
        const double each = perBin(canvas);
        const bool order = scene.param("colourBy", 0.0) >= 0.5;
        field.resize(pixels);
        for (size_t i = 0; i < field.size(); ++i) {
            float hit[2] = {0.0f, 0.0f};
            std::memcpy(hit, bytes.data() + i * stride, sizeof(hit));
            field[i] = static_cast<float>(order ? (hit[0] > 0.0f ? hit[1] / hit[0] : 0.0f) : hit[0] / each);
        }
        return true;
    }

private:
    // What one picture (the window's, the small one, one being saved) keeps on the card.
    struct Canvas {
        Texture runs[2];  // the runs: one column a pixel across, kRows to a column. Read one, write the other
        int now = 0;
        Texture hits;  // how many values have landed in each pixel, and the total of their measures of order
        Texture palette;
        std::string paletteName;
        ComPtr<ID3D11Buffer> ruleConstants, viewConstants, toneConstants, cobwebConstants;

        bool has = false;  // `picture` is what the runs and the count are of
        Picture picture;
        RuleConstants rule{};
        bool ruleSent = false;
        bool haveRuns = false;   // the runs have been started off
        bool quick = false;      // the runs were not started afresh for this view (it was moving)
        bool counting = false;   // the runs have settled, and `hits` is the count of this picture
        bool glimpse = false;    // nothing is on show yet: some of the settling goes are to be counted
        int settleLeft = 0;      // goes still to be had before counting
        double turns = 0.0;      // goes counted into `hits`
        double sinceZero = 0.0;  // goes since the runs' measures of order were last begun
        uint32_t steps = 0;
        int atOnce = 8;

        // Where the processor follows the runs (graphics without double precision): the runs, a
        // column of them after a column, and the count as `hits` holds it, to be sent there.
        std::vector<double> runX;
        std::vector<float> runTotal;
        std::vector<float> counted;
        int countedFloats = 2;     // how many numbers `hits` has to a pixel
        bool countedSent = false;  // `hits` holds `counted` as it stands

        bool done() const { return has && counting && !quick && turns >= picture.wanted; }
    };

    bool ready(RenderContext& context) {
        if (library_ != &context.shaders) {  // first use: fetch the shaders
            library_ = &context.shaders;
            for (Canvas& each : canvases_) each = Canvas{};
            // The runs are in double precision. Graphics without it would refuse the shaders that
            // follow them and throw them at the picture, so those are not asked for: the
            // processor does that work (`advance`), and the card only colours the count.
            byProcessor_ = !context.gpu.doubles();
            step_ = byProcessor_ ? nullptr : context.shaders.pixel("modules/bifurcation/step.hlsl");
            vertex_ = byProcessor_ ? nullptr : context.shaders.vertex("modules/bifurcation/points.hlsl", "vertex");
            pixel_ = byProcessor_ ? nullptr : context.shaders.pixel("modules/bifurcation/points.hlsl", "pixel");
            tone_ = context.shaders.pixel("modules/bifurcation/tone.hlsl");
            cobweb_ = context.shaders.pixel("modules/bifurcation/cobweb.hlsl");
        }
        return tone_->ok() && cobweb_->ok() && (byProcessor_ || (step_->ok() && vertex_->ok() && pixel_->ok()));
    }

    const Fate& fateFor(int map, double p) const {
        if (fateMap_ != map || fateAt_ != p) {
            const MapInfo& info = mapInfo(map);
            fate_ = fateOf(map, p, info.seedLow + (info.seedHigh - info.seedLow) * 0.3);
            fateMap_ = map;
            fateAt_ = p;
        }
        return fate_;
    }

    // The view the diagram was left at when it gave way to a cobweb, or its opening view.
    View2D diagramLeftAt(const Scene& scene) const {
        const double height = scene.param("backHeight", 0.0);
        if (!(height > 0.0)) return openingView(scene);
        return View2D{scene.param("backX", 0.0) * widenOf(scene), scene.param("backY", 0.0), height};
    }

    // What a picture of this scene, this size, is a count of. `crop` says which part it is of the
    // whole picture being made: how bright it is drawn, and how long it is counted for, go by the
    // whole, so that the tiles of a saved picture match.
    Picture pictureOf(const Canvas& canvas, const Scene& scene, int width, int height, const Crop& crop) const {
        const int map = mapOf(scene);
        const double widen = widenOf(scene), scale = plainScale(map);
        const Point2D centre = centreOf(scene.view);
        const double tall = scene.view.height, wide = tall * width / height;
        Picture picture;
        picture.map = map;
        picture.width = width;
        picture.height = height;
        // The whole picture, of which this may be one tile. Where its left edge is, and how wide it
        // is, are rounded a very little (to a millionth of its width), so that every tile works
        // them out to the same last digit: then a tile's runs are the very runs the whole picture
        // would have had in those columns, and the tiles join without a seam.
        const double partWide = crop.width > 0.0 ? crop.width : 1.0, partTall = crop.height > 0.0 ? crop.height : 1.0;
        const double wholeColumns = std::max(std::round(width / partWide), 1.0);
        const double wholeWide = wide / partWide, wholeTall = tall / partTall;
        const double wholeLeft = centre.x - wide * 0.5 - crop.left * wholeWide, wholeTop = centre.y + tall * 0.5 + crop.top * wholeTall;
        const double pSpan = snapped(wholeWide / widen, wholeWide / widen), vSpan = snapped(wholeTall / scale, wholeTall / scale);
        picture.left = snapped(wholeLeft / widen, pSpan);
        picture.perColumn = pSpan / wholeColumns;
        picture.firstColumn = static_cast<int>(std::round(crop.left * wholeColumns));
        picture.valueMiddle = centre.y / scale;
        picture.perValue = 2.0 * scale / tall;
        picture.settle = static_cast<int>(within(scene.param("settle", 3000.0), 1.0, 100000.0, 3000.0));
        picture.nudge = 0.05 * tall / height / scale;
        picture.wholeRows = height / partTall;
        picture.wholeTop = snapped(wholeTop / scale, vSpan);
        // (The same count as before keeps what was worked out for it: asked every frame.)
        if (canvas.has && canvas.picture.sameCount(picture)) {
            picture.share = canvas.picture.share;
            picture.wanted = canvas.picture.wanted;
            return picture;
        }
        const double vHigh = picture.wholeTop;
        picture.share = std::max(shareWithin(map, picture.left, picture.left + pSpan, vHigh - vSpan, vHigh), kLeastShare);
        picture.wanted = std::min(std::ceil(std::max(kEnough * picture.wholeRows / (kRows * picture.share), 64.0)), kMostTurns);
        return picture;
    }

    // The count a pixel would have by now if the runs' values were spread evenly up the picture.
    static double perBin(const Canvas& canvas) {
        return canvas.turns * kRows * canvas.picture.share / std::max(canvas.picture.wholeRows, 1.0);
    }

    bool sized(Gpu& gpu, Canvas& canvas, int width, int height) {
        if (!canvas.ruleConstants) canvas.ruleConstants = gpu.createConstants(sizeof(RuleConstants));
        if (!canvas.viewConstants) canvas.viewConstants = gpu.createConstants(sizeof(ViewConstants));
        if (!canvas.toneConstants) canvas.toneConstants = gpu.createConstants(sizeof(ToneConstants));
        if (byProcessor_) {
            const size_t runs = static_cast<size_t>(width) * kRows;
            if (canvas.runX.size() != runs) {
                canvas.runX.assign(runs, 0.0);
                canvas.runTotal.assign(runs, 0.0f);
                canvas.haveRuns = canvas.has = false;
            }
        } else if (!canvas.runs[0] || canvas.runs[0].width != width) {
            for (Texture& runs : canvas.runs) runs = gpu.createTexture(width, kRows, DXGI_FORMAT_R32G32B32A32_UINT);
            canvas.haveRuns = canvas.has = false;
        }
        if (!canvas.hits || canvas.hits.width != width || canvas.hits.height != height) {
            canvas.hits = gpu.createTexture(
                width, height, gpu.addsInto(DXGI_FORMAT_R32G32_FLOAT) ? DXGI_FORMAT_R32G32_FLOAT : DXGI_FORMAT_R32G32B32A32_FLOAT);
            canvas.has = false;
        }
        if (byProcessor_ && canvas.hits) {
            const int floats = canvas.hits.format == DXGI_FORMAT_R32G32_FLOAT ? 2 : 4;
            const size_t numbers = static_cast<size_t>(width) * height * floats;
            if (canvas.counted.size() != numbers || canvas.countedFloats != floats) {
                canvas.counted.assign(numbers, 0.0f);
                canvas.countedFloats = floats;
                canvas.countedSent = false;
            }
        }
        return canvas.ruleConstants && canvas.viewConstants && canvas.toneConstants && canvas.hits &&
               (byProcessor_ || (canvas.runs[0] && canvas.runs[1]));
    }

    bool palette(Gpu& gpu, Canvas& canvas, const ColourSettings& colours) {
        const std::string name = paletteKey(colours);
        if (!canvas.palette || canvas.paletteName != name) {
            canvas.palette = gpu.createTexture(kPaletteWidth, 1, paletteFor(colours).row(kPaletteWidth));
            canvas.paletteName = name;
        }
        return static_cast<bool>(canvas.palette);
    }

    // Every run has one go of the rule (or is started off, or jogged: Canvas::rule.mode).
    void step(Gpu& gpu, Canvas& canvas) {
        if (!canvas.ruleSent) {
            canvas.rule.turn = canvas.steps;
            gpu.setConstants(canvas.ruleConstants.Get(), &canvas.rule, sizeof(canvas.rule));
            canvas.ruleSent = true;
        }
        ID3D11DeviceContext* device = gpu.context();
        ID3D11Buffer* buffer = canvas.ruleConstants.Get();
        device->PSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* before = canvas.runs[canvas.now].resource.Get();
        device->PSSetShaderResources(0, 1, &before);
        const Texture& after = canvas.runs[1 - canvas.now];
        gpu.drawRect(after.target.Get(), {0, 0, after.width, after.height}, step_->shader.Get());
        ID3D11ShaderResourceView* none = nullptr;
        device->PSSetShaderResources(0, 1, &none);
        device->OMSetRenderTargets(0, nullptr, nullptr);
        canvas.now = 1 - canvas.now;
        ++canvas.steps;
        canvas.sinceZero = canvas.rule.mode == 1u ? 0.0 : (canvas.rule.mode == 2u ? 1.0 : canvas.sinceZero + 1.0);
        if (canvas.rule.mode != 0u) {
            canvas.rule.mode = 0u;
            canvas.ruleSent = false;
        }
    }

    // Every run adds one to the pixel its value is in.
    void land(Gpu& gpu, Canvas& canvas) {
        const Picture& picture = canvas.picture;
        ViewConstants view{};
        view.valueMiddle = picture.valueMiddle;
        view.perValue = picture.perValue;
        view.columns = static_cast<uint32_t>(picture.width);
        view.rows = kRows;
        view.perTurn = static_cast<float>(1.0 / std::max(canvas.sinceZero, 1.0));
        gpu.setConstants(canvas.viewConstants.Get(), &view, sizeof(view));
        ID3D11DeviceContext* device = gpu.context();
        ID3D11Buffer* buffer = canvas.viewConstants.Get();
        device->VSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* runs = canvas.runs[canvas.now].resource.Get();
        device->VSSetShaderResources(0, 1, &runs);
        gpu.drawAdded(canvas.hits.target.Get(), picture.width, picture.height, vertex_->shader.Get(), pixel_->shader.Get(),
                      picture.width * kRows, Gpu::Shapes::Points);
        ID3D11ShaderResourceView* none = nullptr;
        device->VSSetShaderResources(0, 1, &none);
        device->OMSetRenderTargets(0, nullptr, nullptr);
    }

    void clearHits(Gpu& gpu, Canvas& canvas) {
        const float nothing[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        gpu.context()->ClearRenderTargetView(canvas.hits.target.Get(), nothing);
        std::fill(canvas.counted.begin(), canvas.counted.end(), 0.0f);  // (and the processor's own copy, if it keeps one)
        canvas.turns = 0.0;
    }

    // A number from 0 up to 1 from a whole one, as step.hlsl makes it.
    static double share(uint32_t n) { return static_cast<double>(static_cast<float>(n >> 8) * (1.0f / 16777216.0f)); }

    // step() and land() as the processor does them, for graphics without double precision:
    // every run has `goes` goes of the rule (the first of them in the mode in hand: started off,
    // jogged, or plain), and, if `landing`, adds itself to the count after each. The sums and
    // the scatter are step.hlsl's and points.hlsl's, line for line, so the picture is the one
    // the card would count. A column's runs and pixels are its own, so the crew's threads take
    // a stretch of columns each and never meet.
    void advance(Canvas& canvas, int goes, bool landing) {
        if (goes <= 0) return;
        if (!crew_) crew_ = std::make_unique<Crew>();
        const RuleConstants rule = canvas.rule;
        const Picture picture = canvas.picture;
        const uint32_t turn = canvas.steps;
        const double sinceBefore = canvas.sinceZero;
        const int map = picture.map, floats = canvas.countedFloats;
        double* const runX = canvas.runX.data();
        float* const runTotal = canvas.runTotal.data();
        float* const counted = canvas.counted.data();
        crew_->run(picture.width, [&](int from, int to) {
            for (int column = from; column < to; ++column) {
                const uint32_t whole = static_cast<uint32_t>(column) + rule.firstColumn;
                for (uint32_t row = 0; row < static_cast<uint32_t>(kRows); ++row) {
                    const double p =
                        rule.left + (static_cast<double>(static_cast<float>(whole)) + share(mixed(row * 2u + 1u))) * rule.perColumn;
                    const uint32_t index = mixed(whole) ^ (row * 0x9e3779b9u);
                    const double start =
                        rule.seedLow + rule.seedSpan * (static_cast<double>(row) + share(mixed(index * 2u + 7u))) * rule.perRow;
                    const size_t run = static_cast<size_t>(column) * kRows + row;
                    double x = runX[run], since = sinceBefore;
                    float total = runTotal[run];
                    for (int go = 0; go < goes; ++go) {
                        const uint32_t mode = go == 0 ? rule.mode : 0u;
                        if (mode == 1u) {
                            x = start;
                            total = 0.0f;
                            since = 0.0;
                        } else {
                            if (mode == 2u) {
                                x = std::fabs(x) < kAway ? x + rule.nudge * (share(mixed(index * 2u + 11u + turn * 0x9e3779b9u)) - 0.5)
                                                         : start;
                                total = 0.0f;
                                since = 1.0;
                            } else {
                                since += 1.0;
                            }
                            // (How steep the rule is here, for the colours: single precision is plenty.)
                            const float steep = static_cast<float>(std::fabs(slope(map, static_cast<float>(p), static_cast<float>(x))));
                            total += std::max(std::log(std::max(steep, 1e-30f)), -30.0f);
                            x = apply(map, p, x);
                        }
                        if (!landing) continue;
                        const double up = (x - picture.valueMiddle) * picture.perValue;
                        if (!(std::fabs(up) < 4.0)) continue;
                        // (The pixel a point at that height is drawn in: the picture's top is 1, its bottom -1.)
                        const double down = (1.0 - static_cast<double>(static_cast<float>(up))) * 0.5 * picture.height;
                        if (!(down >= 0.0 && down < picture.height)) continue;
                        const size_t pixel = (static_cast<size_t>(down) * picture.width + column) * floats;
                        const float perTurn = static_cast<float>(1.0 / std::max(since, 1.0));
                        counted[pixel] += 1.0f;
                        counted[pixel + 1] += std::min(std::max(0.5f + total * perTurn / 1.4f, 0.0f), 1.0f);
                    }
                    runX[run] = x;
                    runTotal[run] = total;
                }
            }
        });
        const double first = rule.mode == 1u ? 0.0 : (rule.mode == 2u ? 1.0 : sinceBefore + 1.0);
        canvas.sinceZero = first + (goes - 1);
        canvas.steps += static_cast<uint32_t>(goes);
        canvas.rule.mode = 0u;
        if (landing) canvas.countedSent = false;
    }

    // `goes` goes for every run, each counted into the picture or not.
    void go(Gpu& gpu, Canvas& canvas, int goes, bool landing) {
        if (byProcessor_) {
            advance(canvas, goes, landing);
            return;
        }
        for (int i = 0; i < goes; ++i) {
            step(gpu, canvas);
            if (landing) land(gpu, canvas);
        }
    }

    // Takes the count of `picture` as far as fits in `budget` seconds. False if the card failed.
    //
    // A finished picture is always the same picture: its runs are started afresh from the same
    // scatter of values, given `settle` goes to find where they settle, and then counted. A view
    // that has just changed has no time for that, and no need: the runs are kept, each a little
    // way along from where it was, and counted after a few goes. Once the view is at rest the
    // picture is made again properly, with the quick one on show meanwhile.
    bool count(Gpu& gpu, Canvas& canvas, const Picture& picture, bool saving, bool moving, double budget) {
        if (!sized(gpu, canvas, picture.width, picture.height)) return false;
        const bool another = !canvas.has || !canvas.picture.sameCount(picture);
        if (another || (canvas.quick && !moving)) {
            const bool afresh = !another || saving || !canvas.haveRuns || canvas.picture.map != picture.map;
            // (A picture of another view has nothing worth showing while its runs settle; a quick
            // picture of this very view has.)
            if (another && afresh) clearHits(gpu, canvas);
            const MapInfo& info = mapInfo(picture.map);
            canvas.picture = picture;
            canvas.has = true;
            canvas.rule = RuleConstants{};
            canvas.rule.left = picture.left;
            canvas.rule.perColumn = picture.perColumn;
            canvas.rule.seedLow = info.seedLow;
            canvas.rule.seedSpan = info.seedHigh - info.seedLow;
            canvas.rule.least = info.least;
            canvas.rule.most = info.most;
            canvas.rule.nudge = picture.nudge;
            canvas.rule.perRow = 1.0 / kRows;
            canvas.rule.firstColumn = static_cast<uint32_t>(picture.firstColumn);
            canvas.rule.map = static_cast<uint32_t>(picture.map);
            canvas.rule.mode = afresh ? 1u : 2u;
            canvas.ruleSent = false;
            canvas.quick = !afresh;
            // (A picture with nothing on show gets a first look at its runs on their way in.)
            canvas.glimpse = another && afresh && !saving;
            canvas.counting = false;
            canvas.settleLeft = afresh ? picture.settle : kQuickSettle;
            canvas.haveRuns = true;
        }
        budget = std::min(std::max(budget, 0.001), 1.0);
        const double start = seconds();
        double took = 0.0;  // how long the last round took: the next is not begun unless there is time for it
        for (;;) {
            const double began = seconds();
            if (!canvas.counting) {
                if (canvas.settleLeft <= 0) {
                    clearHits(gpu, canvas);
                    canvas.counting = true;
                    continue;
                }
                // (Settling goes are cheaper than counted ones: nothing is drawn.)
                const int goes = std::min(canvas.settleLeft, canvas.atOnce * 4);
                go(gpu, canvas, goes, false);
                canvas.settleLeft -= goes;
                if (canvas.glimpse) {
                    // Nothing is on show, and settling may take a while (seconds, if the user has
                    // asked for a long one): a few of the settling goes are counted, to be looked
                    // at meanwhile. The runs are none the different for it.
                    canvas.glimpse = false;
                    const int looks = std::min(canvas.settleLeft, static_cast<int>(kQuickLeast));
                    go(gpu, canvas, looks, true);
                    canvas.settleLeft -= looks;
                    canvas.turns += looks;
                }
                if (!byProcessor_) gpu.finish();
                took = std::max(seconds() - began, 1e-5);
            } else {
                if (canvas.turns >= canvas.picture.wanted) break;
                const int goes = static_cast<int>(std::min<double>(canvas.atOnce, canvas.picture.wanted - canvas.turns));
                go(gpu, canvas, goes, true);
                canvas.turns += goes;
                if (!byProcessor_) gpu.finish();
                // Aim for a few rounds of this in the time allowed, so that it is not overrun by much.
                took = std::max(seconds() - began, 1e-5);
                const double aim = goes * (budget / 4.0) / took;
                canvas.atOnce = static_cast<int>(std::min(std::max(aim, 1.0), std::min(canvas.atOnce * 2.0, 256.0)));
            }
            if (gpu.lost()) return false;
            // (A quick picture always gets as far as having something to show.)
            const bool mustGoOn = canvas.quick && (!canvas.counting || canvas.turns < std::min(kQuickLeast, canvas.picture.wanted));
            if (seconds() - start + took >= budget && !mustGoOn) break;
        }
        // (The processor's count goes to the card, which colours it as it does its own.)
        if (byProcessor_ && !canvas.countedSent) canvas.countedSent = gpu.write(canvas.hits, canvas.counted.data());
        return !gpu.lost();
    }

    Drawn drawCobweb(RenderContext& context, Canvas& canvas, const Scene& scene, const Frame& frame) {
        Gpu& gpu = context.gpu;
        if (!canvas.cobwebConstants) canvas.cobwebConstants = gpu.createConstants(sizeof(CobwebConstants));
        if (!canvas.cobwebConstants || !palette(gpu, canvas, scene.colour)) return Drawn::Failed;
        const int map = mapOf(scene);
        const MapInfo& info = mapInfo(map);
        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        const Point2D centre = centreOf(scene.view);
        const double tall = scene.view.height, wide = tall * frame.width / frame.height;
        CobwebConstants constants{};
        constants.middle[0] = static_cast<float>(centre.x);
        constants.middle[1] = static_cast<float>(centre.y);
        constants.reach[0] = static_cast<float>(wide * 0.5);
        constants.reach[1] = static_cast<float>(tall * 0.5);
        constants.frameSize[0] = static_cast<float>(frame.width);
        constants.frameSize[1] = static_cast<float>(frame.height);
        // (Against the whole picture's height: a tile of a saved picture has the same lines.)
        constants.thick = static_cast<float>(tall / (frame.crop.height > 0.0 ? frame.crop.height : 1.0) * kLineShare);
        constants.number = static_cast<float>(numberOf(scene));
        constants.from = static_cast<float>(within(cobwebStart(scene), -kAway, kAway, kAway));
        constants.map = static_cast<uint32_t>(map);
        constants.steps = static_cast<int32_t>(within(scene.param("goes", 60.0), 1.0, 300.0, 60.0));
        constants.colourOffset = static_cast<float>(offset - std::floor(offset));
        constants.colourStretch = static_cast<float>(1.0 / colour.stretch);
        constants.least = static_cast<float>(info.least);
        constants.most = static_cast<float>(info.most);
        gpu.setConstants(canvas.cobwebConstants.Get(), &constants, sizeof(constants));
        ID3D11DeviceContext* device = gpu.context();
        ID3D11Buffer* buffer = canvas.cobwebConstants.Get();
        device->PSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* read = canvas.palette.resource.Get();
        device->PSSetShaderResources(0, 1, &read);
        ID3D11SamplerState* sampler = gpu.linearWrapSampler();
        device->PSSetSamplers(0, 1, &sampler);
        gpu.drawRect(frame.target, {0, 0, frame.width, frame.height}, cobweb_->shader.Get());
        ID3D11ShaderResourceView* none = nullptr;
        device->PSSetShaderResources(0, 1, &none);
        return gpu.lost() ? Drawn::Failed : Drawn::Finished;
    }

    void buildParams() {
        ParamSpec map;
        map.id = "map";
        map.label = "Rule";
        map.help =
            "Which rule the number is fed back into. Each takes a value x and gives the next, and has one number of its own "
            "(r, or c) that sets its character: that is what goes across the diagram.";
        map.kind = ParamSpec::Kind::Choice;
        for (int i = 0; i < kMaps; ++i) map.choices.push_back(mapInfo(i).name);
        map.highest = kMaps - 1;
        map.resetsView = true;
        params_.push_back(map);

        ParamSpec show;
        show.id = "show";
        show.label = "Picture";
        show.help =
            "The diagram: every setting of the rule's number side by side, with the values the rule settles to above each. "
            "A cobweb: one setting, with the run drawn go by go, which shows why it settles or does not.";
        show.kind = ParamSpec::Kind::Choice;
        show.choices = {"The diagram", "A cobweb"};
        show.highest = 1.0;
        show.resetsView = true;
        params_.push_back(show);

        for (int i = 0; i < kMaps; ++i) {
            const MapInfo& info = mapInfo(i);
            ParamSpec number;
            number.id = kNumberIds[i];
            number.label = info.symbol;
            number.help = std::string("The rule's own number: ") + info.formula + ". Slide it and watch the run change its mind.";
            number.lowest = info.least;
            number.highest = mostFor(i);
            number.start = info.example;
            number.showWith = "map";
            number.showWithValue = i;
            number.showAlso = "show";
            number.showAlsoValue = 1.0;
            params_.push_back(number);
        }

        ParamSpec from;
        from.id = "from";
        from.label = "Starts from";
        from.help =
            "Where the run starts, from the low end of the values it may start at to the high end. Where a rule settles "
            "seldom depends on this; how it gets there does.";
        from.start = 0.3;
        from.showWith = "show";
        from.showWithValue = 1.0;
        params_.push_back(from);

        ParamSpec skip;
        skip.id = "skip";
        skip.label = "Goes left out";
        skip.help =
            "How many goes the run has before any is drawn. With none left out the way in is drawn too; with a few hundred "
            "left out, only what it settles to.";
        skip.kind = ParamSpec::Kind::Whole;
        skip.highest = 5000.0;
        skip.showWith = "show";
        skip.showWithValue = 1.0;
        params_.push_back(skip);

        ParamSpec goes;
        goes.id = "goes";
        goes.label = "Goes drawn";
        goes.help = "How many goes of the run are drawn. The later ones are the brighter.";
        goes.kind = ParamSpec::Kind::Whole;
        goes.lowest = 1.0;
        goes.highest = 300.0;
        goes.start = 60.0;
        goes.showWith = "show";
        goes.showWithValue = 1.0;
        params_.push_back(goes);

        ParamSpec widen;
        widen.id = "widen";
        widen.label = "Widened";
        widen.help =
            "Pulls the diagram out sideways by this much. The small copies of the diagram inside itself are narrower "
            "than they are tall: widened, one can fill the picture as the whole does.";
        widen.lowest = 1.0;
        widen.highest = kWidest;
        widen.start = 1.0;
        widen.logarithmic = true;
        widen.resetsView = true;
        widen.showWith = "show";
        widen.showWithValue = 0.0;
        params_.push_back(widen);

        ParamSpec settle;
        settle.id = "settle";
        settle.label = "Goes before counting";
        settle.help =
            "How many goes each run has before its values are counted into the picture. Few, and the picture shows the "
            "runs still on their way in. Close to a fork they take longer and longer to make up their minds.";
        settle.kind = ParamSpec::Kind::Whole;
        settle.lowest = 1.0;
        settle.highest = 100000.0;
        settle.start = 3000.0;
        settle.logarithmic = true;
        settle.showWith = "show";
        settle.showWithValue = 0.0;
        params_.push_back(settle);

        ParamSpec brightness;
        brightness.id = "brightness";
        brightness.label = "Brightness";
        brightness.help = "How bright the values are that seldom come up. The commonest are bright whatever this is.";
        brightness.lowest = 0.1;
        brightness.highest = 10.0;
        brightness.start = 1.0;
        brightness.logarithmic = true;
        brightness.showWith = "show";
        brightness.showWithValue = 0.0;
        params_.push_back(brightness);

        ParamSpec colourBy;
        colourBy.id = "colourBy";
        colourBy.label = "Colour by";
        colourBy.help =
            "What the colours show. How often: the palette runs from the values that seldom come up to the commonest. "
            "Order and chaos: each run is coloured by its Lyapunov exponent, from runs that settle fast, through "
            "those that barely settle, to chaos.";
        colourBy.kind = ParamSpec::Kind::Choice;
        colourBy.choices = {"How often", "Order and chaos"};
        colourBy.highest = 1.0;
        colourBy.showWith = "show";
        colourBy.showWithValue = 0.0;
        params_.push_back(colourBy);

        // Kept in the scene with no control of their own. Which picture the scene's view was made
        // for, and how far widened (see tidy)...
        ParamSpec viewOf;
        viewOf.id = "viewOf";
        viewOf.label = "The picture the view is of";
        viewOf.kind = ParamSpec::Kind::Whole;
        viewOf.highest = kMaps * 2 - 1;
        viewOf.hidden = true;
        params_.push_back(viewOf);
        ParamSpec viewWiden;
        viewWiden.id = "viewWiden";
        viewWiden.label = "The widening the view is of";
        viewWiden.lowest = 1.0;
        viewWiden.highest = kWidest;
        viewWiden.start = 1.0;
        viewWiden.hidden = true;
        params_.push_back(viewWiden);
        // ...and where the diagram was left when it gave way to a cobweb (no height: nowhere yet).
        static const char* const kBack[3][2] = {
            {"backX", "The diagram's view: across"}, {"backY", "The diagram's view: up"}, {"backHeight", "The diagram's view: height"}};
        for (int i = 0; i < 3; ++i) {
            ParamSpec back;
            back.id = kBack[i][0];
            back.label = kBack[i][1];
            back.lowest = i == 2 ? 0.0 : -100.0;
            back.highest = i == 2 ? 1.0e6 : 100.0;
            back.hidden = true;
            params_.push_back(back);
        }
    }

    ModuleInfo info_{"bifurcation", "Bifurcation diagram",
                     "One number fed back into a simple rule. Turn the rule's dial and what it settles to splits in two, and again, and "
                     "then into chaos."};
    std::vector<ParamSpec> params_;

    Canvas canvases_[Frame::kSurfaces];
    const ShaderLibrary* library_ = nullptr;
    PixelShader* step_ = nullptr;
    VertexShader* vertex_ = nullptr;
    PixelShader* pixel_ = nullptr;
    PixelShader* tone_ = nullptr;
    PixelShader* cobweb_ = nullptr;
    bool byProcessor_ = false;                        // the graphics have no double precision: the processor follows the runs
    bool diagramOnProcessor_[Frame::kSurfaces] = {};  // each picture, as last drawn, was a diagram made that way
    std::unique_ptr<Crew> crew_;

    mutable Fate fate_;
    mutable int fateMap_ = -1;
    mutable double fateAt_ = 0.0;
};

}  // namespace
}  // namespace uc::modules::bifurcation

namespace uc::modules {

void register_bifurcation(ModuleRegistry& registry) {
    registry.add(std::make_unique<bifurcation::BifurcationModule>());
}

}  // namespace uc::modules
