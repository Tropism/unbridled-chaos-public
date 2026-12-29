// Circles that are mirrors. Each turns one side of itself into the other; a point is mirrored
// again and again until no circle mirrors it any more, and the picture is how many mirrorings
// that took. The circles are things on the picture to take hold of: dragged by the middle,
// made bigger and smaller by a handle on the rim, turned inside out with a click.
//
// It is a number for every pixel, so Kit's FieldCanvas does the drawing: field.hlsl works the
// number out on the card, Mirrors.h on the processor.
#include "Mirrors.h"

#include "kit/FieldCanvas.h"
#include "kit/Module.h"
#include "kit/View.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace uc::modules::circles {
namespace {

// Must match the Mirrors buffer in field.hlsl.
struct Constants {
    float circles[kMostCircles][4];
    int32_t count = 0;
    int32_t goes = 0;
    int32_t spare0 = 0;
    int32_t spare1 = 0;
};

const View2D kOpening{0.0, 0.0, 3.8};
const double kReach = 4.0;         // how far from the middle a circle's middle can be put
const double kLeastRadius = 1e-4;  // of a circle
// A circle is not dragged smaller than this part of the view's height (a twentieth of the
// plane's unit at the opening view), so that its two handles stay apart on the screen; a
// closer view lets it be made smaller.
const double kLeastRadiusInView = 0.05 / 3.8;
const double kMostRadius = 4.0;
const double kNewRadius = 0.3;  // of a circle that has just been added
const double kLeastGoes = 10.0;
const double kOpeningGoes = 300.0;  // followed at the opening view, when the setting is automatic
const int kPathGoes = 200;          // the most mirrorings "Path of the point" draws
const int kOpeningCount = 6;        // circles it opens with: five in a necklace round a sixth
// A circle's outline is drawn as far as the view can see it, in straight pieces short enough to
// stay within this part of the view's height of the true curve (a quarter of a pixel or so).
const double kOutlineError = 1.0 / 4000.0;
const double kOutlineReach = 1.5;  // view heights from the view's middle: past any corner of the picture
const double kMostOutlinePieces = 4096.0;
const double kPi = 3.141592653589793;

double within(double value, double lowest, double highest, double otherwise) {
    if (!(value == value)) return otherwise;  // not a number
    return value < lowest ? lowest : value > highest ? highest : value;
}

// The name of one of circle `i`'s settings: "c3x".
std::string circleId(int i, const char* what) {
    return std::string("c") + static_cast<char>('0' + i) + what;
}

// Where circle `i` is to begin with: five in a necklace round a sixth, and the rest (not in
// use until they are added) small ones in the middle.
Circle startOf(int i) {
    const Mirrors opening = roundOne(kOpeningCount - 1);
    return i < opening.count ? opening.circles[i] : Circle{0.0, 0.0, kNewRadius, false};
}

// The mirrors a scene describes, in the numbers the card is given.
Mirrors mirrorsOf(const Scene& scene) {
    Mirrors m;
    m.count = static_cast<int>(within(std::round(scene.param("count", kOpeningCount)), kFewestCircles, kMostCircles, kOpeningCount));
    for (int i = 0; i < m.count; ++i) {
        const Circle start = startOf(i);
        m.circles[i].x = within(scene.param(circleId(i, "x"), start.x), -kReach, kReach, start.x);
        m.circles[i].y = within(scene.param(circleId(i, "y"), start.y), -kReach, kReach, start.y);
        m.circles[i].radius = within(scene.param(circleId(i, "r"), start.radius), kLeastRadius, kMostRadius, start.radius);
        m.circles[i].outside = scene.param(circleId(i, "out"), 0.0) >= 0.5;
    }
    return rounded(m);
}

// A circle's outline as far as the view can see it: all of it, or the arc that faces the view
// when the circle is much bigger than the view. Nothing if it is out of sight.
void outlineOf(const Circle& c, const View2D& view, std::vector<Point2D>& points) {
    const double height = view.height > 0.0 ? view.height : kOpening.height;
    const Point2D middle = centreOf(view);
    const double reach = kOutlineReach * height;
    const double away = std::hypot(c.x - middle.x, c.y - middle.y);
    if (!(std::fabs(away - c.radius) <= reach) || !(c.radius > 0.0)) return;
    double from = 0.0, sweep = 2.0 * kPi;
    if (away > 0.0) {
        // (The points of the circle within `reach` of the view's middle.)
        const double cosine = (away * away + c.radius * c.radius - reach * reach) / (2.0 * away * c.radius);
        const double half = std::acos(within(cosine, -1.0, 1.0, -1.0));
        from = std::atan2(middle.y - c.y, middle.x - c.x) - half;
        sweep = 2.0 * half;
    }
    // (A straight piece across an angle a lies radius x a x a / 8 inside the curve.)
    const double piece = std::sqrt(8.0 * kOutlineError * height / c.radius);
    const int pieces = static_cast<int>(within(std::ceil(sweep / piece), 24.0, kMostOutlinePieces, 96.0));
    points.reserve(static_cast<size_t>(pieces) + 1);
    for (int k = 0; k <= pieces; ++k) {
        const double angle = from + sweep * k / pieces;
        points.push_back({c.x + c.radius * std::cos(angle), c.y + c.radius * std::sin(angle)});
    }
}

// Where on its rim circle `i`'s handle sits: the angle it was last dragged to.
double rimAngle(const Scene& scene, int i) {
    return within(scene.param(circleId(i, "a"), -0.25 * kPi), -kPi, kPi, -0.25 * kPi);
}

// How many mirrorings are followed from every point: the scene's own setting or, when that is
// 0, chosen to suit. Where two circles touch, the mirrorings needed grow without end as the
// touching point is neared (as one over the distance to it), so a closer view needs more in
// proportion.
int goesFor(const Scene& scene) {
    const double chosen = scene.param("goes", 0.0);
    if (chosen >= 1.0) return static_cast<int>(within(chosen, kLeastGoes, kMostGoes, kOpeningGoes));
    const double height = scene.view.height > 0.0 ? scene.view.height : kOpening.height;
    return static_cast<int>(
        within(std::round(kOpeningGoes * std::max(kOpening.height / height, 1.0)), kOpeningGoes, kMostGoes, kOpeningGoes));
}

// The wheel over a circle: each notch makes it this much larger.
const double kRollGrows = 1.08;

class CirclesModule final : public Module {
public:
    CirclesModule() { declareParams(); }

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

    std::string note(const Scene&) const override { return "circles"; }

    View2D openingView(const Scene&) const override { return kOpening; }

    // Every arrangement is seen on the same plane: a button that changes it (a circle added,
    // the necklace put back) leaves the view where it is.
    View2D firstView(const Scene& scene) const override { return scene.view; }

    double effective(const Scene& scene, const std::string& setting) const override {
        if (setting == "goes") return goesFor(scene);
        return Module::effective(scene, setting);
    }

    // ---- The circles, each with two things to take hold of: its middle, a place on its rim ----
    std::vector<Handle> handles(const Scene& scene) const override {
        const Mirrors m = mirrorsOf(scene);
        std::vector<Handle> places;
        for (int i = 0; i < m.count; ++i) {
            const Circle& c = m.circles[i];
            const double angle = rimAngle(scene, i);
            places.push_back({c.x, c.y, c.outside, false});
            places.push_back({c.x + c.radius * std::cos(angle), c.y + c.radius * std::sin(angle), c.outside, true});
        }
        return places;
    }

    // The middle moved: the circle goes with it. The rim's handle moved: the circle is as big
    // as that makes it, and the handle stays under the pointer.
    void handleMoved(Scene& scene, int which, double x, double y) const override {
        const Mirrors m = mirrorsOf(scene);
        const int i = which / 2;
        if (which < 0 || i >= m.count || !std::isfinite(x) || !std::isfinite(y)) return;
        if (which % 2 == 0) {
            scene.params[circleId(i, "x")] = within(x, -kReach, kReach, 0.0);
            scene.params[circleId(i, "y")] = within(y, -kReach, kReach, 0.0);
            return;
        }
        const double dx = x - m.circles[i].x, dy = y - m.circles[i].y;
        scene.params[circleId(i, "r")] = within(std::hypot(dx, dy), leastInView(scene), kMostRadius, kNewRadius);
        if (dx != 0.0 || dy != 0.0) scene.params[circleId(i, "a")] = std::atan2(dy, dx);
    }

    // The smallest a circle may be made in the view in hand: one that can still be taken hold of.
    static double leastInView(const Scene& scene) {
        const double height = scene.view.height > 0.0 ? scene.view.height : kOpening.height;
        return within(kLeastRadiusInView * height, kLeastRadius, kMostRadius, kLeastRadius);
    }

    // The wheel rolled over a circle (either handle): it grows or shrinks, within what dragging
    // its rim allows. A circle already smaller than this view would let it be made (it was made
    // in a closer one) gets no smaller, and grows from the size it is. (A circle turned is the
    // same circle: with Shift the wheel is the view's.)
    bool handleRolled(Scene& scene, int which, double notches, bool turning) const override {
        const Mirrors m = mirrorsOf(scene);
        const int i = which / 2;
        if (which < 0 || i >= m.count || turning || !std::isfinite(notches)) return false;
        const Circle& circle = m.circles[i];
        const double least = std::min(leastInView(scene), circle.radius);
        scene.params[circleId(i, "r")] = within(circle.radius * std::pow(kRollGrows, notches), least, kMostRadius, circle.radius);
        return true;
    }

    // A circle's middle clicked: it is turned inside out, or back.
    bool handleClicked(Scene& scene, int which) const override {
        if (which < 0 || which / 2 >= mirrorsOf(scene).count || which % 2 != 0) return false;
        const std::string id = circleId(which / 2, "out");
        scene.params[id] = scene.param(id, 0.0) >= 0.5 ? 0.0 : 1.0;
        return true;
    }

    // A circle right-clicked (by either handle): it is taken away, unless only two are left.
    bool handleRemoved(Scene& scene, int which) const override {
        const int count = mirrorsOf(scene).count, gone = which / 2;
        if (which < 0 || gone >= count || count <= kFewestCircles) return false;
        for (int i = gone; i + 1 < count; ++i)
            for (const char* what : kParts) scene.params[circleId(i, what)] = scene.param(circleId(i + 1, what), 0.0);
        const Circle spare{0.0, 0.0, kNewRadius, false};
        put(scene, count - 1, spare);
        scene.params["count"] = count - 1;
        return true;
    }

    void pressedAt(Scene& scene, const std::string& button, const Probe& probe) const override {
        const Mirrors m = mirrorsOf(scene);
        if (button == "ring" || button == "gasket") {
            const Mirrors made = button == "ring" ? necklace(m.count) : fourThatTouch();
            for (int i = 0; i < made.count; ++i) put(scene, i, made.circles[i]);
            scene.params["count"] = made.count;
            return;
        }
        if (button != "add" || m.count >= kMostCircles) return;
        // A small one for the view it is added in (at the opening view, kNewRadius). It goes
        // where the held point is, if one is held; otherwise in whichever of a few places in
        // view has most room: furthest outside the circles that mirror their insides, and
        // inside those that mirror their outsides (nearer the middle of the view for choice:
        // it is where the eye is).
        const double height = scene.view.height > 0.0 ? scene.view.height : kOpening.height;
        const double size = within(kNewRadius * height / kOpening.height, kLeastRadius, kMostRadius, kNewRadius);
        const Point2D middle = centreOf(scene.view);
        Point2D at = middle;
        if (probe.held && std::isfinite(probe.x) && std::isfinite(probe.y)) {
            at = {probe.x, probe.y};
        } else {
            double most = -1e9;
            for (int ring = 0; ring < 5; ++ring)
                for (int spoke = 0; spoke < (ring == 0 ? 1 : 12); ++spoke) {
                    const double angle = 2.0 * kPi * (spoke + 0.5 * ring) / 12.0, radius = 0.11 * height * ring;
                    const Point2D here{middle.x + radius * std::cos(angle), middle.y + radius * std::sin(angle)};
                    double room = 1e9;
                    for (int i = 0; i < m.count; ++i) {
                        const double outside = std::hypot(here.x - m.circles[i].x, here.y - m.circles[i].y) - m.circles[i].radius;
                        room = std::min(room, m.circles[i].outside ? -outside : outside);
                    }
                    if (room - 0.2 * radius > most + 1e-9) {
                        most = room - 0.2 * radius;
                        at = here;
                    }
                }
        }
        put(scene, m.count, Circle{within(at.x, -kReach, kReach, 0.0), within(at.y, -kReach, kReach, 0.0), size, false});
        scene.params["count"] = m.count + 1;
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const Mirrors m = mirrorsOf(scene);
        int turned = 0;
        for (int i = 0; i < m.count; ++i) turned += m.circles[i].outside ? 1 : 0;
        std::string first = std::to_string(m.count) + " circles";
        if (turned == 1) first += ", one of them turned inside out";
        if (turned > 1) first += ", " + std::to_string(turned) + " of them turned inside out";
        readout.lines.push_back(first + ". Up to " + std::to_string(goesFor(scene)) + " mirrorings followed from every point.");
        readout.lines.push_back(
            "Drag a circle by its middle to move it, and by the small handle on its rim to change its size (or roll the wheel "
            "over either, or hold + or -). A click on the middle "
            "turns it inside out, so that it mirrors what is outside it; a right-click takes it away.");
        return readout;
    }

    // The circles' outlines, drawn over the picture (and not in a saved one).
    void traces(const Scene& scene, Traces& out) const override {
        out = Traces{};
        if (scene.param("outlines", 1.0) < 0.5) return;
        const Mirrors m = mirrorsOf(scene);
        for (int i = 0; i < m.count; ++i) {
            const Circle& c = m.circles[i];
            Trace outline;
            outline.fades = false;
            outline.strength = 0.55f;
            // (One turned inside out is warmer, as its handle is of the second sort.)
            outline.red = c.outside ? 1.0f : 0.92f;
            outline.green = c.outside ? 0.8f : 0.94f;
            outline.blue = c.outside ? 0.6f : 1.0f;
            outlineOf(c, scene.view, outline.points);
            if (outline.points.size() >= 2) out.lines.push_back(std::move(outline));
        }
    }

    // ---- One point's mirrorings ----
    ProbeTools probeTools(const Scene&) const override {
        ProbeTools tools;
        tools.overlay = "Path of the point";
        return tools;
    }

    void overlay(const Scene& scene, const Probe& probe, Overlay& out) const override {
        out = Overlay{};
        if (!std::isfinite(probe.x) || !std::isfinite(probe.y)) return;
        const Mirrors m = mirrorsOf(scene);
        double x = probe.x, y = probe.y;
        out.marks.push_back({x, y});
        const int goes = std::min(goesFor(scene), kPathGoes);
        for (int n = 0; n <= goes; ++n) {
            out.path.push_back({x, y});
            const int k = mirrorFor(m, x, y);
            if (k < 0 || !mirrored(m, k, x, y)) break;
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
        value = fieldValue<double>(mirrorsOf(scene), goesFor(scene), x, y);
        return true;
    }

    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        return canvas(0).renderField(context, job(context, scene, width, height), field, coarseness);
    }

private:
    static constexpr const char* kParts[] = {"x", "y", "r", "a", "out"};

    // Writes a circle into the scene as circle `i`, with its rim's handle back where it starts.
    static void put(Scene& scene, int i, const Circle& c) {
        scene.params[circleId(i, "x")] = c.x;
        scene.params[circleId(i, "y")] = c.y;
        scene.params[circleId(i, "r")] = c.radius;
        scene.params[circleId(i, "a")] = -0.25 * kPi;
        scene.params[circleId(i, "out")] = c.outside ? 1.0 : 0.0;
    }

    FieldJob job(RenderContext& context, const Scene& scene, int width, int height) {
        if (library_ != &context.shaders) {  // first use: fetch the shaders
            library_ = &context.shaders;
            const char* file = "modules/circles/field.hlsl";
            plain_ = context.shaders.pixel(file);
            // (The double-precision sums divide, which only cards with the fuller set of double
            // instructions can do.)
            fine_ = context.gpu.doubles() && context.gpu.extendedDoubles() ? context.shaders.pixel(file, "main", {{"UC_DOUBLE", "1"}})
                                                                           : nullptr;
            for (FieldCanvas& each : canvas_) each = FieldCanvas{};
        }
        const Mirrors m = mirrorsOf(scene);
        constants_ = Constants{};
        // (In the order they are tried in, each with its own number: see field.hlsl.)
        for (int i = 0; i < m.count; ++i) {
            const Circle& c = m.circles[m.order[i]];
            constants_.circles[i][0] = static_cast<float>(c.x);
            constants_.circles[i][1] = static_cast<float>(c.y);
            constants_.circles[i][2] = static_cast<float>(c.radius);
            constants_.circles[i][3] = static_cast<float>(m.order[i]) + (c.outside ? 0.5f : 0.0f);
        }
        constants_.count = m.count;
        constants_.goes = goesFor(scene);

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
            job.onProcessor = [m, goes](double x, double y) { return fieldValue<double>(m, goes, x, y); };
        }
        job.constants = &constants_;
        job.constantsBytes = sizeof(constants_);
        uint64_t settings = 1469598103934665603ull;
        const unsigned char* bytes = reinterpret_cast<const unsigned char*>(&constants_);
        for (size_t i = 0; i < sizeof(constants_); ++i) settings = (settings ^ bytes[i]) * 1099511628211ull;
        job.settings = settings;
        // (Most points are done in a few mirrorings, but by a touching point most of the
        // picture can need most of the goes.)
        job.costPerPixel = constants_.goes * 0.25 * m.count;
        job.colour = scene.colour;
        // Coloured by the count, which travels the palette faster than escape counts in the
        // thousands do; and, if asked, each circle's points start a fair share further round it.
        job.colourGroupSize = kGroup;
        job.colourGroupShift = scene.param("each", 0.0) >= 0.5 ? 1.0f / static_cast<float>(m.count) : 0.0f;
        job.colourDensity = 0.3f;
        return job;
    }

    void declareParams() {
        {
            ParamSpec spec;
            spec.id = "add";
            spec.label = "Add a circle";
            spec.help = "One more mirror, a small one, put where there is most room in view. There can be up to eight.";
            spec.kind = ParamSpec::Kind::Button;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "ring";
            spec.label = "Back in a necklace";
            spec.help = "Puts the circles round a ring, each just touching the next, none turned inside out.";
            spec.kind = ParamSpec::Kind::Button;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "gasket";
            spec.label = "Four that all touch";
            spec.help =
                "Three circles that each touch the other two, inside a fourth, turned inside out, that touches all three. Their "
                "mirrorings fill in the Apollonian gasket.";
            spec.kind = ParamSpec::Kind::Button;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "outlines";
            spec.label = "Show the circles";
            spec.help = "Draws the circles themselves over the picture. (A saved picture never has them.)";
            spec.kind = ParamSpec::Kind::Toggle;
            spec.start = 1.0;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "each";
            spec.label = "A colour for each circle";
            spec.help = "Colours a point by the circle that mirrored it first as well as by how many mirrorings it took.";
            spec.kind = ParamSpec::Kind::Toggle;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "goes";
            spec.label = "Mirrorings followed";
            spec.help =
                "How many mirrorings are followed from every point before giving up on it (such points are left dark). Automatic "
                "raises it as you zoom in: where two circles touch, the nearer the touching point the more it takes.";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = kLeastGoes;
            spec.highest = kMostGoes;
            spec.start = 0.0;
            spec.logarithmic = true;
            spec.automatic = true;
            params_.push_back(spec);
        }
        // Kept in the scene with no controls of their own: the circles, which are moved by hand.
        {
            ParamSpec spec;
            spec.id = "count";
            spec.label = "Circles";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = kFewestCircles;
            spec.highest = kMostCircles;
            spec.start = kOpeningCount;
            spec.hidden = true;
            params_.push_back(spec);
        }
        for (int i = 0; i < kMostCircles; ++i) {
            const Circle start = startOf(i);
            const std::string name = "Circle " + std::to_string(i + 1);
            struct Part {
                const char* id;
                const char* label;
                double lowest, highest, start;
            };
            const Part parts[] = {{"x", ", x", -kReach, kReach, start.x},
                                  {"y", ", y", -kReach, kReach, start.y},
                                  {"r", ", radius", kLeastRadius, kMostRadius, start.radius},
                                  {"a", ", where its handle is", -kPi, kPi, -0.25 * kPi}};
            for (const Part& part : parts) {
                ParamSpec spec;
                spec.id = circleId(i, part.id);
                spec.label = name + part.label;
                spec.lowest = part.lowest;
                spec.highest = part.highest;
                spec.start = part.start;
                spec.hidden = true;
                params_.push_back(spec);
            }
            ParamSpec out;
            out.id = circleId(i, "out");
            out.label = name + " is turned inside out";
            out.kind = ParamSpec::Kind::Toggle;
            out.hidden = true;
            params_.push_back(out);
        }
    }

    ModuleInfo info_{"circles", "Mirror circles",
                     "A few circles, each a mirror that turns its inside out. Mirrorings of mirrorings fill in circles within "
                     "circles, and the mirrors are yours to move."};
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
}  // namespace uc::modules::circles

namespace uc::modules {

void register_circles(ModuleRegistry& registry) {
    registry.add(std::make_unique<circles::CirclesModule>());
}

}  // namespace uc::modules
