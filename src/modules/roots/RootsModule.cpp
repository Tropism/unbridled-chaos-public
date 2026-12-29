// Newton's method, with the roots where you put them. The picture says, for every starting
// guess, which root the method reaches from there; the roots are discs on the picture that can
// be dragged, and the borders between their colours writhe as they move.
//
// It is a number for every pixel, so Kit's FieldCanvas does the drawing: field.hlsl works the
// number out on the card, Roots.h on the processor.
#include "Roots.h"

#include "kit/FieldCanvas.h"
#include "kit/Module.h"
#include "kit/View.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace uc::modules::roots {
namespace {

// Must match the Roots buffer in field.hlsl.
struct Constants {
    float roots[kMostRoots][4];
    int32_t count = 0;
    int32_t goes = 0;
    float stride = 1.0f;
    float spare = 0.0f;
};

const View2D kOpening{0.0, 0.0, 3.2};
const double kReach = 4.0;        // how far from the middle a root can be put
const double kLeastStride = 0.1;  // of Newton's step
const double kMostStride = 2.0;   // (at 2 a guess is thrown as far past a plain root as it was short of it)
const double kLeastGoes = 10.0;
const int kPathGoes = 80;  // the most guesses "Path of the guesses" draws

double within(double value, double lowest, double highest, double otherwise) {
    if (!(value == value)) return otherwise;  // not a number
    return value < lowest ? lowest : value > highest ? highest : value;
}

// The name of one of root `i`'s settings: "r3x".
std::string rootId(int i, const char* what) {
    return std::string("r") + static_cast<char>('0' + i) + what;
}

// Where root `i` is to begin with: three evenly round a circle, the rest (not in use until
// they are added) in the middle.
Root startOf(int i) {
    const Equation three = ring(3);
    return i < three.count ? three.roots[i] : Root{};
}

// The equation a scene describes, in the numbers the card is given.
Equation equationOf(const Scene& scene) {
    Equation e;
    e.count = static_cast<int>(within(std::round(scene.param("count", 3.0)), kFewestRoots, kMostRoots, 3.0));
    for (int i = 0; i < e.count; ++i) {
        const Root start = startOf(i);
        e.roots[i].x = within(scene.param(rootId(i, "x"), start.x), -kReach, kReach, start.x);
        e.roots[i].y = within(scene.param(rootId(i, "y"), start.y), -kReach, kReach, start.y);
        e.roots[i].times = scene.param(rootId(i, "twice"), 0.0) >= 0.5 ? 2 : 1;
    }
    e.stride = within(scene.param("stride", 1.0), kLeastStride, kMostStride, 1.0);
    return rounded(e);
}

// How many goes are tried from every point: the scene's own setting or, when that is 0, chosen
// to suit. Deeper views need more (the borders there are between guesses that wander longer),
// and so does a stride or a double root that makes the last approach a slow one: each go then
// leaves a fixed share of the distance still to cover, and the nearer that share is to all of
// it, the more goes it takes.
int goesFor(const Scene& scene, const Equation& e) {
    const double chosen = scene.param("goes", 0.0);
    if (chosen >= 1.0) return static_cast<int>(within(chosen, kLeastGoes, kMostGoes, 100.0));
    const double height = scene.view.height > 0.0 ? scene.view.height : kOpening.height;
    const double deeper = std::max(std::log2(kOpening.height / height), 0.0);
    double left = 0.5;  // the share of the distance left after a go, at its worst
    int all = 0;
    for (int i = 0; i < e.count; ++i) {
        left = std::max(left, std::fabs(1.0 - e.stride / e.roots[i].times));
        all += e.roots[i].times;
    }
    // A guess thrown far out, or one in among roots close together, sees them all as one root
    // as many times over as there are roots, and comes in at that root's pace.
    if (all > 0) left = std::max(left, 1.0 - e.stride / all);
    const double slower = std::log(0.5) / std::log(std::min(left, 0.999));
    return static_cast<int>(within(std::round((60.0 + 12.0 * deeper) * slower), 60.0, kMostGoes, 100.0));
}

class RootsModule final : public Module {
public:
    RootsModule() { declareParams(); }

    const ModuleInfo& info() const override { return info_; }
    bool canBeLit() const override { return true; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.colour.palette = "Dusk";
        scene.colour.offset = 0.1;
        scene.view = openingView(scene);
        return scene;
    }

    const std::vector<ParamSpec>& params() const override { return params_; }

    std::string note(const Scene&) const override { return "roots"; }

    View2D openingView(const Scene&) const override { return kOpening; }

    // Every equation is seen on the same plane: a button that changes it (a root added, the
    // ring put back) leaves the view where it is.
    View2D firstView(const Scene& scene) const override { return scene.view; }

    double effective(const Scene& scene, const std::string& setting) const override {
        if (setting == "goes") return goesFor(scene, equationOf(scene));
        return Module::effective(scene, setting);
    }

    // ---- The roots, each a thing to take hold of ----
    std::vector<Handle> handles(const Scene& scene) const override {
        const Equation e = equationOf(scene);
        std::vector<Handle> places;
        for (int i = 0; i < e.count; ++i) places.push_back({e.roots[i].x, e.roots[i].y, e.roots[i].times > 1});
        return places;
    }

    void handleMoved(Scene& scene, int which, double x, double y) const override {
        if (which < 0 || which >= equationOf(scene).count || !std::isfinite(x) || !std::isfinite(y)) return;
        scene.params[rootId(which, "x")] = within(x, -kReach, kReach, 0.0);
        scene.params[rootId(which, "y")] = within(y, -kReach, kReach, 0.0);
    }

    // A root clicked: it becomes a double root, or a plain one again.
    bool handleClicked(Scene& scene, int which) const override {
        if (which < 0 || which >= equationOf(scene).count) return false;
        const std::string id = rootId(which, "twice");
        scene.params[id] = scene.param(id, 0.0) >= 0.5 ? 0.0 : 1.0;
        return true;
    }

    // A root right-clicked: it is taken out of the equation, unless only two are left.
    bool handleRemoved(Scene& scene, int which) const override {
        const int count = equationOf(scene).count;
        if (which < 0 || which >= count || count <= kFewestRoots) return false;
        for (int i = which; i + 1 < count; ++i)
            for (const char* what : {"x", "y", "twice"}) scene.params[rootId(i, what)] = scene.param(rootId(i + 1, what), 0.0);
        for (const char* what : {"x", "y", "twice"}) scene.params[rootId(count - 1, what)] = 0.0;
        scene.params["count"] = count - 1;
        return true;
    }

    void pressedAt(Scene& scene, const std::string& button, const Probe& probe) const override {
        const Equation e = equationOf(scene);
        if (button == "ring") {  // evenly round a circle, each counting once: z^n = 1
            const Equation round = ring(e.count);
            for (int i = 0; i < round.count; ++i) {
                scene.params[rootId(i, "x")] = round.roots[i].x;
                scene.params[rootId(i, "y")] = round.roots[i].y;
                scene.params[rootId(i, "twice")] = 0.0;
            }
            return;
        }
        if (button != "add" || e.count >= kMostRoots) return;
        // Where the held point is, if one is held; otherwise in whichever of a few places has
        // the most room round it (nearer the middle for choice: it is where the eye is).
        Point2D at{0.0, 0.0};
        if (probe.held && std::isfinite(probe.x) && std::isfinite(probe.y)) {
            at = {probe.x, probe.y};
        } else {
            double most = -1e9;
            for (int circle = 0; circle < 4; ++circle)
                for (int spoke = 0; spoke < (circle == 0 ? 1 : 12); ++spoke) {
                    const double angle = 6.283185307179586 * (spoke + 0.5 * circle) / 12.0, radius = 0.6 * circle;
                    const Point2D here{radius * std::cos(angle), radius * std::sin(angle)};
                    double room = 1e9;
                    for (int i = 0; i < e.count; ++i) room = std::min(room, std::hypot(here.x - e.roots[i].x, here.y - e.roots[i].y));
                    if (room - 0.3 * radius > most + 1e-9) {
                        most = room - 0.3 * radius;
                        at = here;
                    }
                }
        }
        scene.params[rootId(e.count, "x")] = within(at.x, -kReach, kReach, 0.0);
        scene.params[rootId(e.count, "y")] = within(at.y, -kReach, kReach, 0.0);
        scene.params[rootId(e.count, "twice")] = 0.0;
        scene.params["count"] = e.count + 1;
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const Equation e = equationOf(scene);
        int doubles = 0;
        for (int i = 0; i < e.count; ++i) doubles += e.roots[i].times > 1 ? 1 : 0;
        std::string first = std::to_string(e.count) + " roots";
        if (doubles == 1) first += ", one of them double";
        if (doubles > 1) first += ", " + std::to_string(doubles) + " of them double";
        readout.lines.push_back(first + ". Up to " + std::to_string(goesFor(scene, e)) + " goes tried from every point.");
        readout.lines.push_back(
            "Drag a root to move it. A click makes it a double root (marked with a bar), which the method only creeps "
            "up on; a right-click takes it away.");
        return readout;
    }

    // ---- One point's guesses ----
    ProbeTools probeTools(const Scene&) const override {
        ProbeTools tools;
        tools.overlay = "Path of the guesses";
        return tools;
    }

    void overlay(const Scene& scene, const Probe& probe, Overlay& out) const override {
        out = Overlay{};
        if (!std::isfinite(probe.x) || !std::isfinite(probe.y)) return;
        const Equation e = equationOf(scene);
        double x = probe.x, y = probe.y;
        out.marks.push_back({x, y});
        const int goes = std::min(goesFor(scene, e), kPathGoes);
        for (int n = 0; n <= goes; ++n) {
            out.path.push_back({x, y});
            const Looked<double> seen = look(e, x, y);
            if (seen.distance2 < kClose || !stepFrom(e, seen, x, y)) break;
            if (!std::isfinite(x) || !std::isfinite(y) || std::fabs(x) > 1e6 || std::fabs(y) > 1e6) break;
        }
    }

    double shortestView(RenderContext& context, const Scene&, int pictureHeight) const override {
        (void)context;  // (graphics without double precision leave fine views to the processor, which has it)
        return FieldCanvas::finestPixel(true) * std::max(pictureHeight, 1);
    }

    bool onProcessor(int surface) const override { return surface >= 0 && surface < Frame::kSurfaces && onProcessor_[surface]; }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        const FieldJob wanted = job(context, scene, frame.width, frame.height);
        onProcessor_[frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0] = static_cast<bool>(wanted.onProcessor);
        return canvas(frame.surface).render(context, wanted, frame);
    }

    // The same number as field.hlsl gives, on the processor.
    bool evaluate(const Scene& scene, double x, double y, double& value) const override {
        const Equation e = equationOf(scene);
        value = fieldValue<double>(e, goesFor(scene, e), x, y);
        return true;
    }

    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        return canvas(0).renderField(context, job(context, scene, width, height), field, coarseness);
    }

private:
    FieldJob job(RenderContext& context, const Scene& scene, int width, int height) {
        if (library_ != &context.shaders) {  // first use: fetch the shaders
            library_ = &context.shaders;
            const char* file = "modules/roots/field.hlsl";
            plain_ = context.shaders.pixel(file);
            // (The double-precision sums divide, which only cards with the fuller set of double
            // instructions can do.)
            fine_ = context.gpu.doubles() && context.gpu.extendedDoubles() ? context.shaders.pixel(file, "main", {{"UC_DOUBLE", "1"}})
                                                                           : nullptr;
            for (FieldCanvas& each : canvas_) each = FieldCanvas{};
        }
        const Equation e = equationOf(scene);
        constants_ = Constants{};
        for (int i = 0; i < e.count; ++i) {
            constants_.roots[i][0] = static_cast<float>(e.roots[i].x);
            constants_.roots[i][1] = static_cast<float>(e.roots[i].y);
            constants_.roots[i][2] = static_cast<float>(e.roots[i].times);
        }
        constants_.count = e.count;
        constants_.goes = goesFor(scene, e);
        constants_.stride = static_cast<float>(e.stride);

        FieldJob job;
        job.view = scene.view;
        job.width = width;
        job.height = height;
        job.shader = plain_;
        job.shaderDouble = fine_;
        // A view too fine for single precision, on graphics without double precision (or without
        // the division these sums need in it): the processor does the sums.
        if (!fine_ && scene.view.pixelSize(std::max(height, 1)) < FieldCanvas::kSingleFinest) {
            const int goes = constants_.goes;
            job.onProcessor = [e, goes](double x, double y) { return fieldValue<double>(e, goes, x, y); };
        }
        job.constants = &constants_;
        job.constantsBytes = sizeof(constants_);
        uint64_t settings = 1469598103934665603ull;
        const unsigned char* bytes = reinterpret_cast<const unsigned char*>(&constants_);
        for (size_t i = 0; i < sizeof(constants_); ++i) settings = (settings ^ bytes[i]) * 1099511628211ull;
        job.settings = settings;
        job.costPerPixel = constants_.goes * 0.25 * e.count;  // (most points arrive long before the goes run out)
        job.colour = scene.colour;
        // Each root's points start a fair share further round the palette, and the few goes it
        // takes to reach a root travel the palette faster than escape counts in the thousands do.
        job.colourGroupSize = kGroup;
        job.colourGroupShift = 1.0f / static_cast<float>(e.count);
        job.colourDensity = 0.07f;
        return job;
    }

    void declareParams() {
        {
            ParamSpec spec;
            spec.id = "add";
            spec.label = "Add a root";
            spec.help = "One more answer to the equation, put where there is most room. There can be up to eight.";
            spec.kind = ParamSpec::Kind::Button;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "ring";
            spec.label = "Back in a ring";
            spec.help = "Puts the roots evenly round a circle, each counting once: the answers of z to the power of their number = 1.";
            spec.kind = ParamSpec::Kind::Button;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "stride";
            spec.label = "Stride";
            spec.help =
                "How much of Newton's step is taken each go. 1 is the method itself. Less, and the guesses creep; more, and they "
                "overshoot, and near 2 they overshoot so far that they hardly close in at all.";
            spec.lowest = kLeastStride;
            spec.highest = kMostStride;
            spec.start = 1.0;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "goes";
            spec.label = "Goes tried";
            spec.help =
                "How many goes of the method are tried from every point before giving up on it (such points are left dark). "
                "Automatic raises it as you zoom in, with more roots, and when the stride or a double root makes the method slow.";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = kLeastGoes;
            spec.highest = kMostGoes;
            spec.start = 0.0;
            spec.logarithmic = true;
            spec.automatic = true;
            params_.push_back(spec);
        }
        // Kept in the scene with no controls of their own: the roots, which are moved by hand.
        {
            ParamSpec spec;
            spec.id = "count";
            spec.label = "Roots";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = kFewestRoots;
            spec.highest = kMostRoots;
            spec.start = 3.0;
            spec.hidden = true;
            params_.push_back(spec);
        }
        for (int i = 0; i < kMostRoots; ++i) {
            const Root start = startOf(i);
            const double starts[] = {start.x, start.y};
            const char* const names[] = {"x", "y"};
            for (int n = 0; n < 2; ++n) {
                ParamSpec spec;
                spec.id = rootId(i, names[n]);
                spec.label = "Root " + std::to_string(i + 1) + ", " + names[n];
                spec.lowest = -kReach;
                spec.highest = kReach;
                spec.start = starts[n];
                spec.hidden = true;
                params_.push_back(spec);
            }
            ParamSpec twice;
            twice.id = rootId(i, "twice");
            twice.label = "Root " + std::to_string(i + 1) + " is double";
            twice.kind = ParamSpec::Kind::Toggle;
            twice.hidden = true;
            params_.push_back(twice);
        }
    }

    ModuleInfo info_{"roots", "Newton's roots",
                     "Newton's method hunts for the answers to an equation. The picture is which answer it finds from each "
                     "starting guess, and the answers are yours to move."};
    std::vector<ParamSpec> params_;
    FieldCanvas& canvas(int surface) { return canvas_[surface >= 0 && surface < Frame::kSurfaces ? surface : 0]; }
    FieldCanvas canvas_[Frame::kSurfaces];
    Constants constants_;
    bool onProcessor_[Frame::kSurfaces] = {};  // each picture, as last drawn, was worked out on the processor
    const ShaderLibrary* library_ = nullptr;
    PixelShader* plain_ = nullptr;
    PixelShader* fine_ = nullptr;
};

}  // namespace
}  // namespace uc::modules::roots

namespace uc::modules {

void register_roots(ModuleRegistry& registry) {
    registry.add(std::make_unique<roots::RootsModule>());
}

}  // namespace uc::modules
