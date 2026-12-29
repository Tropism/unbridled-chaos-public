// The double pendulum: a pendulum hung from a pendulum, which is about the simplest thing
// there is that moves chaotically. The picture is a map of how it starts: across, how far the
// upper arm is lifted before it is let go; up and down, how far the lower arm is. Each point
// is coloured by how long the pendulum then swings before an arm first goes over the top.
//
// A click on the map lets a pendulum go from those two angles. It is drawn swinging, in the
// middle of the window, and the two angles it passes through are drawn as a path over the map.
// The pendulums let go belong to the window and to no scene, like the magnets' bobs.
//
// One more pendulum is held ready in the same place, and is the scene's: its two bobs are
// handles, dragged to set its arms, and a click on either lets it go as it stands.
//
// The sums are in Swing.h, written once for the processor and once more in field.hlsl.
#include "Swing.h"

#include "kit/FieldCanvas.h"
#include "kit/Module.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace uc::modules::doublependulum {
namespace {

// Must match the DoublePendulum buffer in field.hlsl.
struct Constants {
    float stride = 0.04f;
    int32_t strides = 1250;
    float spare[2] = {};
};

// The map's step, in the pendulum's own time: short enough for the picture to be the true one
// wherever it is not chaos, and long enough to be worked out for every pixel.
const double kStride = 0.04;
// The opening view: one whole turn of the lower arm from top to bottom, and a little over.
// (From side to side, the window being wide, it is nearly two turns of the upper.)
const View2D kOpening{0.0, 0.0, 6.9};
// No closer than single precision can tell two starts apart.
const double kShortestView = 0.002;

// ---- Pendulums let go by hand ----
// The most swinging at once (the oldest goes when another is let go), and the most let go by
// one click.
const int kMostLoose = 12;
const int kMostTogether = 6;
// Let go together, they start this far apart at most, as a share of the view's height: a few
// pixels, whatever the zoom.
const double kClusterReach = 0.004;
// How much of the pendulum's own time goes by in a second on screen, and the step they are
// worked out with (double precision, and much finer than the map's: they are few).
const double kPace = 3.0;
const double kLooseStep = 0.004;
// A pendulum is shown for this many seconds, fading out over the last few.
const double kShownFor = 120.0;
const double kFadesOver = 6.0;
// Where its two angles have been is remembered this many points back, a point every so much
// of its own time; and where its lower bob has been, likewise.
const size_t kPathPoints = 500;
const size_t kSwungPoints = 260;
const double kPointEvery = 0.02;
// The pendulum as drawn: each arm this long, and its pivot this far below the middle of the
// window, both as shares of the view's height.
const double kArm = 0.105;
const double kPivotBelow = 0.1;
// The pendulum held ready, as a scene has it to begin with: lifted a little, where it has
// too little energy for an arm to go over. Lifting it further is the first thing to try.
const double kHeldA = 0.5, kHeldB = 0.9;
// The wheel over one of its bobs turns that arm by this much a notch: a hundredth of a
// degree, the smallest nudge the panel can show. With Shift, a whole degree.
const double kNudge = kPi / 18000.0;
const double kCoarseNudge = kPi / 180.0;
// The held pendulum let go again within this much of where it was last let go from takes the
// one before with it (see letGoHeld): two degrees.
const double kNudgedWithin = kPi / 90.0;
const double kNoTurn = 1e-9;
// Colours to tell them apart.
const float kColours[kMostTogether][3] = {{1.0f, 0.95f, 0.8f},  {0.5f, 0.9f, 1.0f}, {1.0f, 0.6f, 0.6f},
                                          {0.65f, 1.0f, 0.65f}, {0.9f, 0.7f, 1.0f}, {1.0f, 0.8f, 0.45f}};

struct Loose {
    double a = 0.0, b = 0.0, p = 0.0, q = 0.0;  // the two angles (never wrapped) and their speeds
    // Which copy of the map it was let go in: added to its angles where they are drawn on it.
    double tileX = 0.0, tileY = 0.0;
    double startA = 0.0, startB = 0.0;
    double shown = 0.0;  // seconds on screen
    double sincePoint = 0.0;
    int colour = 0;
    int cluster = 0;
    std::vector<Point2D> path;   // its two angles, as they were
    std::vector<Point2D> swung;  // its lower bob, in arms' lengths from the pivot
};

double within(const Scene& scene, const char* id, double lowest, double highest, double otherwise) {
    const double value = scene.param(id, otherwise);
    if (!(value >= lowest)) return value < lowest ? lowest : otherwise;  // (not-a-number: the usual value)
    return value <= highest ? value : highest;
}

class DoublePendulumModule final : public Module {
public:
    DoublePendulumModule() {
        declareParams();
        declareHeld();
    }

    const ModuleInfo& info() const override { return info_; }
    std::string note(const Scene&) const override { return "doublependulum"; }
    const std::vector<ParamSpec>& params() const override { return params_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        scene.view = kOpening;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.colour.palette = "Dusk";
        return scene;
    }

    View2D openingView(const Scene&) const override { return kOpening; }
    double shortestView(RenderContext&, const Scene&, int) const override { return kShortestView; }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        return canvas(frame.surface).render(context, job(context, scene, frame.width, frame.height), frame);
    }

    // The same sum as field.hlsl, on the processor, in single precision as the card has it.
    bool evaluate(const Scene& scene, double x, double y, double& value) const override {
        const int strides = stridesOf(scene);
        const int flipped = flipsAfter(static_cast<float>(x), static_cast<float>(y), static_cast<float>(kStride), strides);
        value = flipped < 0 ? -1.0 : static_cast<double>(static_cast<float>(flipped) * static_cast<float>(kStride) * kPerUnit);
        return true;
    }

    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        return canvas(0).renderField(context, job(context, scene, width, height), field, coarseness);
    }

    // A click on the map lets a pendulum go from the two angles clicked on: or several, from
    // almost the same two. (The scene is left as it is: the pendulum held ready is set by its
    // bobs alone, so that a click neither moves it nor costs the steps Ctrl+Z could take back.)
    bool clicked(Scene& scene, const Click& click) const override {
        const Point2D centre = centreOf(scene.view);
        const double x = centre.x + click.x * click.aspect * scene.view.height * 0.5, y = centre.y + click.y * scene.view.height * 0.5;
        if (!std::isfinite(x) || !std::isfinite(y)) return false;
        letGo(x, y, togetherOf(scene), scene.view.height * kClusterReach);
        return true;
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button == "clear") {
            loose_.clear();
            heldBefore_ = false;
        }
        if (button == "letgo") letGoHeld(scene);
    }

    // The map is the same map however the held pendulum stands, and however many a click lets
    // go: a bob dragged while the map is still sharpening does not start it afresh.
    bool samePicture(const Scene& a, const Scene& b) const override { return stridesOf(a) == stridesOf(b); }

    // ---- The pendulum held ready: its two bobs are things to take hold of ----
    std::vector<Handle> handles(const Scene& scene) const override {
        const Stand stand = standOf(scene);
        const double a = heldOf(scene, "heldA", kHeldA), b = heldOf(scene, "heldB", kHeldB);
        Handle upper, lower;
        upper.x = stand.pivotX + stand.arm * std::sin(a), upper.y = stand.pivotY - stand.arm * std::cos(a);
        lower.x = upper.x + stand.arm * std::sin(b), lower.y = upper.y - stand.arm * std::cos(b);
        return {upper, lower};
    }

    // A bob dragged: its arm points from its joint towards where it was taken. (The upper bob
    // takes the lower arm along with it, pointing as it did.)
    void handleMoved(Scene& scene, int which, double x, double y) const override {
        if ((which != 0 && which != 1) || !std::isfinite(x) || !std::isfinite(y)) return;
        const Stand stand = standOf(scene);
        double jointX = stand.pivotX, jointY = stand.pivotY;
        if (which == 1) {
            const double a = heldOf(scene, "heldA", kHeldA);
            jointX += stand.arm * std::sin(a), jointY -= stand.arm * std::cos(a);
        }
        const double dx = x - jointX, dy = y - jointY;
        if (!(std::hypot(dx, dy) > stand.arm * 1e-6)) return;  // (right on the joint: no way to point)
        scene.params[which == 0 ? "heldA" : "heldB"] = wrapped(std::atan2(dx, -dy));
    }

    // The wheel over a bob: its arm is turned a very little (forward: anticlockwise), so that
    // the pendulum can be let go twice from starts a hair apart.
    bool handleRolled(Scene& scene, int which, double notches, bool turning) const override {
        if ((which != 0 && which != 1) || !std::isfinite(notches)) return false;
        const char* id = which == 0 ? "heldA" : "heldB";
        scene.params[id] = wrapped(heldOf(scene, id, which == 0 ? kHeldA : kHeldB) + notches * (turning ? kCoarseNudge : kNudge));
        return true;
    }

    // A bob clicked: the pendulum is let go as it stands. (Nothing in the scene changes: the
    // one held stays, ready to be let go again.)
    bool handleClicked(Scene& scene, int which) const override {
        if (which == 0 || which == 1) letGoHeld(scene);
        return false;
    }

    bool animate(Scene&, double seconds) override {
        if (loose_.empty() || !(seconds > 0.0)) return false;
        const double shown = std::min(seconds, 0.1);
        const int steps = std::max(static_cast<int>(std::ceil(shown * kPace / kLooseStep)), 1);
        const double step = shown * kPace / steps;
        for (Loose& l : loose_) {
            l.shown += shown;
            for (int i = 0; i < steps; ++i) {
                stepped(l.a, l.b, l.p, l.q, step);
                l.sincePoint += step;
                if (l.sincePoint >= kPointEvery) {
                    l.sincePoint = 0.0;
                    remember(l);
                }
            }
        }
        loose_.erase(
            std::remove_if(loose_.begin(), loose_.end(), [](const Loose& l) { return l.shown >= kShownFor || !std::isfinite(l.a); }),
            loose_.end());
        return true;
    }

    // Each pendulum twice over: itself, swinging from a pivot below the middle of the window
    // (the same size on screen whatever the view), with the path its lower bob has taken; and
    // on the map, the path its two angles have taken from where it was let go.
    void traces(const Scene& scene, Traces& out) const override {
        out = Traces{};
        const Stand stand = standOf(scene);
        const double arm = stand.arm, pivotX = stand.pivotX, pivotY = stand.pivotY;
        for (const Loose& l : loose_) {
            const float* colour = kColours[l.colour % kMostTogether];
            const float strength = static_cast<float>(std::min(std::max((kShownFor - l.shown) / kFadesOver, 0.0), 1.0));
            const auto coloured = [&](Trace& trace) {
                trace.red = colour[0], trace.green = colour[1], trace.blue = colour[2];
                trace.strength = strength;
            };
            // On the map.
            Trace path;
            path.points.reserve(l.path.size() + 1);
            for (const Point2D& at : l.path) path.points.push_back({at.x + l.tileX, at.y + l.tileY});
            path.points.push_back({l.a + l.tileX, l.b + l.tileY});
            path.head = true;
            coloured(path);
            out.lines.push_back(std::move(path));
            Spot start;
            start.x = l.startA + l.tileX, start.y = l.startB + l.tileY;
            start.red = colour[0], start.green = colour[1], start.blue = colour[2];
            start.hollow = true;
            out.spots.push_back(start);
            // Itself: where its lower bob has been, then its two arms.
            Trace swung;
            swung.points.reserve(l.swung.size() + 1);
            for (const Point2D& at : l.swung) swung.points.push_back({pivotX + at.x * arm, pivotY + at.y * arm});
            const double firstX = std::sin(l.a), firstY = -std::cos(l.a);
            const double secondX = firstX + std::sin(l.b), secondY = firstY - std::cos(l.b);
            swung.points.push_back({pivotX + secondX * arm, pivotY + secondY * arm});
            coloured(swung);
            swung.strength *= 0.4f;  // (fainter than the arms, which it runs up to)
            out.lines.push_back(std::move(swung));
            Trace arms;
            arms.points = {
                {pivotX, pivotY}, {pivotX + firstX * arm, pivotY + firstY * arm}, {pivotX + secondX * arm, pivotY + secondY * arm}};
            arms.fades = false;
            arms.head = true;
            coloured(arms);
            out.lines.push_back(std::move(arms));
            Spot bob;
            bob.x = pivotX + firstX * arm, bob.y = pivotY + firstY * arm;
            bob.red = colour[0] * strength, bob.green = colour[1] * strength, bob.blue = colour[2] * strength;
            out.spots.push_back(bob);
        }
        // (The pivot is a dot: the one white ring is the held pendulum's place on the map.)
        Spot pivot;
        pivot.x = pivotX, pivot.y = pivotY;
        out.spots.push_back(pivot);
        // Last, the pendulum held ready (its bobs are the handles, which the shell draws), and a
        // ring on the map at the two angles it stands at.
        const double a = heldOf(scene, "heldA", kHeldA), b = heldOf(scene, "heldB", kHeldB);
        Trace held;
        const double upperX = pivotX + arm * std::sin(a), upperY = pivotY - arm * std::cos(a);
        held.points = {{pivotX, pivotY}, {upperX, upperY}, {upperX + arm * std::sin(b), upperY - arm * std::cos(b)}};
        held.fades = false;
        held.strength = 0.8f;
        out.lines.push_back(std::move(held));
        Spot stands;
        heldOnMap(scene, stands.x, stands.y);
        stands.hollow = true;
        out.spots.push_back(stands);
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        char text[320];
        std::snprintf(text, sizeof text,
                      "Across: how far the upper arm is lifted before it is let go. Up and down: the lower arm. Black: no arm "
                      "goes over the top in %.0f swings' worth of time.",
                      within(scene, "watch", kLeastWatch, kMostWatch, kUsualWatch) / kSwing);
        readout.lines.push_back(text);
        // What the map says of where the pendulum held ready stands. (The map's own sum, kept
        // from one frame to the next while the pendulum and the time watched stay as they are.)
        const float a = static_cast<float>(heldOf(scene, "heldA", kHeldA)), b = static_cast<float>(heldOf(scene, "heldB", kHeldB));
        const int strides = stridesOf(scene);
        if (a != forecastA_ || b != forecastB_ || strides != forecastStrides_) {
            forecastA_ = a, forecastB_ = b, forecastStrides_ = strides;
            forecast_ = cannotFlip(a, b) ? -1 : flipsAfter(a, b, static_cast<float>(kStride), strides);
        }
        if (cannotFlip(a, b))
            readout.lines.push_back("The pendulum held ready has too little energy, as it stands, for an arm ever to go over the top.");
        else if (forecast_ < 0)
            readout.lines.push_back(
                "By the map, the pendulum held ready, let go as it stands, sends no arm over the top in the time watched.");
        else {
            std::snprintf(text, sizeof text,
                          "By the map, the pendulum held ready, let go as it stands, sends an arm over the top after about %.1f swings' "
                          "worth.",
                          forecast_ * kStride / kSwing);
            readout.lines.push_back(text);
        }
        std::snprintf(text, sizeof text,
                      "It stands with its upper arm %.2f degrees from hanging and its lower %.2f: the white ring on the map.",
                      degreesOf(heldOf(scene, "heldA", kHeldA)), degreesOf(heldOf(scene, "heldB", kHeldB)));
        readout.lines.push_back(text);
        readout.lines.push_back(
            togetherOf(scene) > 1
                ? "Drag a bob to set it, or roll the wheel over one (or hold + or -) to turn it a hundredth of a degree. Click one to "
                  "let it go. Or click the map."
                : "Drag a bob to set it, or roll the wheel over one (or hold + or -) to turn it a hundredth of a degree. Click one to "
                  "let it go: after a small turn, the one let go before goes again beside it. Or click the map.");
        if (loose_.empty()) return readout;
        std::snprintf(text, sizeof text, loose_.size() == 1 ? "%d pendulum swinging." : "%d pendulums swinging.",
                      static_cast<int>(loose_.size()));
        readout.lines.push_back(text);
        // The last ones let go together: how far apart their arms pointed as they began, and
        // how far apart they point now (a whole turn more or less is the same way).
        const int cluster = loose_.back().cluster;
        const auto apart = [](double first, double second) { return std::fabs(wrapped(first - second)); };
        double began = 0.0, now = 0.0;
        int members = 0;
        for (size_t i = 0; i < loose_.size(); ++i) {
            if (loose_[i].cluster != cluster) continue;
            ++members;
            for (size_t j = i + 1; j < loose_.size(); ++j) {
                if (loose_[j].cluster != cluster) continue;
                began = std::max({began, apart(loose_[i].startA, loose_[j].startA), apart(loose_[i].startB, loose_[j].startB)});
                now = std::max({now, apart(loose_[i].a, loose_[j].a), apart(loose_[i].b, loose_[j].b)});
            }
        }
        if (members >= 2) {
            std::snprintf(
                text, sizeof text,
                "The last %d were let go with their arms %.3g degrees apart at most. Now they point as much as %.0f degrees apart.",
                members, began * 180.0 / kPi, now * 180.0 / kPi);
            readout.lines.push_back(text);
        }
        return readout;
    }

private:
    // One swing of a single arm, to and fro, takes about this much of the pendulum's own time.
    static constexpr double kSwing = 2.0 * kPi;
    static constexpr double kLeastWatch = 10.0, kMostWatch = 400.0, kUsualWatch = 50.0;

    static int stridesOf(const Scene& scene) {
        return static_cast<int>(std::lround(within(scene, "watch", kLeastWatch, kMostWatch, kUsualWatch) / kStride));
    }
    static int togetherOf(const Scene& scene) { return static_cast<int>(std::lround(within(scene, "together", 1.0, kMostTogether, 1.0))); }

    // Where the pendulums are drawn: the pivot, and how long an arm is, in the picture's own
    // coordinates. They go by the view, so that the pendulum keeps its place on the screen.
    struct Stand {
        double pivotX = 0.0, pivotY = 0.0, arm = 1.0;
    };
    static Stand standOf(const Scene& scene) {
        const Point2D centre = centreOf(scene.view);
        const double height = std::isfinite(scene.view.height) && scene.view.height > 0.0 ? scene.view.height : kOpening.height;
        return {centre.x, centre.y - kPivotBelow * height, kArm * height};
    }
    // One of the held pendulum's angles, whatever the scene says.
    static double heldOf(const Scene& scene, const char* id, double usual) {
        const double value = scene.param(id, usual);
        return std::isfinite(value) ? wrapped(value) : usual;
    }
    // Where the held pendulum stands on the map: in the copy of it nearest the view's middle.
    static void heldOnMap(const Scene& scene, double& x, double& y) {
        const Point2D centre = centreOf(scene.view);
        const double a = heldOf(scene, "heldA", kHeldA), b = heldOf(scene, "heldB", kHeldB);
        const double turn = 2.0 * kPi;
        x = a + (std::isfinite(centre.x) ? turn * std::round((centre.x - a) / turn) : 0.0);
        y = b + (std::isfinite(centre.y) ? turn * std::round((centre.y - b) / turn) : 0.0);
    }
    // The held pendulum let go as it stands. Let go by itself after a small turn, it does not
    // go alone: the one let go before it is taken back and let go again beside it, so that
    // the two start at the same moment, a hair apart. (Two of different ages cannot be set
    // against each other: they are at different places in their swings whatever the start.)
    void letGoHeld(const Scene& scene) const {
        double x = 0.0, y = 0.0;
        heldOnMap(scene, x, y);
        const double height = std::isfinite(scene.view.height) && scene.view.height > 0.0 ? scene.view.height : kOpening.height;
        const int count = togetherOf(scene);
        if (count > 1) {
            letGo(x, y, count, height * kClusterReach);
            heldBefore_ = false;
            return;
        }
        const auto swinging = [&](int cluster) {
            return std::any_of(loose_.begin(), loose_.end(), [&](const Loose& l) { return l.cluster == cluster; });
        };
        // (The one before, in the copy of the map this one is in.)
        const double beforeX = x + wrapped(heldBeforeX_ - x), beforeY = y + wrapped(heldBeforeY_ - y);
        const double off = std::max(std::fabs(beforeX - x), std::fabs(beforeY - y));
        // (Less than a thousandth of the finest turn is no turn: the sums above, a whole turn
        // from the middle, can be out by a rounding.)
        if (heldBefore_ && off > kNoTurn && off <= kNudgedWithin && swinging(heldBeforeCluster_)) {
            const int was = heldBeforeCluster_;
            loose_.erase(std::remove_if(loose_.begin(), loose_.end(), [&](const Loose& l) { return l.cluster == was; }), loose_.end());
            ++clusters_;
            add(started(beforeX, beforeY, clusters_ % kMostTogether, clusters_));
            add(started(x, y, (clusters_ + 3) % kMostTogether, clusters_));
        } else {
            letGo(x, y, 1, 0.0);
        }
        heldBefore_ = true;
        heldBeforeX_ = x, heldBeforeY_ = y;
        heldBeforeCluster_ = clusters_;
    }

    // An angle in degrees, for the panel. (Never "-0.00".)
    static double degreesOf(double angle) {
        const double degrees = angle * 180.0 / kPi;
        return std::fabs(degrees) < 0.005 ? 0.0 : degrees;
    }

    static void remember(Loose& l) {
        if (l.path.size() >= kPathPoints) l.path.erase(l.path.begin(), l.path.begin() + static_cast<std::ptrdiff_t>(kPathPoints / 4));
        l.path.push_back({l.a, l.b});
        if (l.swung.size() >= kSwungPoints) l.swung.erase(l.swung.begin(), l.swung.begin() + static_cast<std::ptrdiff_t>(kSwungPoints / 4));
        l.swung.push_back({std::sin(l.a) + std::sin(l.b), -std::cos(l.a) - std::cos(l.b)});
    }

    // One pendulum at rest at the two angles (x, y), in whichever copy of the map that is.
    static Loose started(double x, double y, int colour, int cluster) {
        Loose l;
        l.a = l.startA = wrapped(x);
        l.b = l.startB = wrapped(y);
        l.tileX = x - l.a;
        l.tileY = y - l.b;
        l.colour = colour;
        l.cluster = cluster;
        remember(l);
        return l;
    }
    void add(Loose l) const {
        if (loose_.size() >= static_cast<size_t>(kMostLoose)) loose_.erase(loose_.begin());
        loose_.push_back(std::move(l));
    }
    // `count` pendulums let go from rest at the two angles (x, y), or round them `reach` away.
    void letGo(double x, double y, int count, double reach) const {
        ++clusters_;
        for (int i = 0; i < count; ++i) {
            const double turned = 2.0 * kPi * i / std::max(count, 1);
            const double atX = x + (count > 1 ? reach * std::cos(turned) : 0.0), atY = y + (count > 1 ? reach * std::sin(turned) : 0.0);
            add(started(atX, atY, count > 1 ? i : clusters_ % kMostTogether, clusters_));
        }
    }

    FieldJob job(RenderContext& context, const Scene& scene, int width, int height) {
        if (library_ != &context.shaders) {  // first use: fetch the shader
            library_ = &context.shaders;
            shader_ = context.shaders.pixel("modules/doublependulum/field.hlsl");
            for (FieldCanvas& each : canvas_) each = FieldCanvas{};
        }
        constants_.stride = static_cast<float>(kStride);
        constants_.strides = stridesOf(scene);

        FieldJob job;
        // (The map repeats with every turn: it is worked out in the copy nearest 0, where
        // single precision tells the most starts apart.)
        job.view = scene.view;
        const double turn = 2.0 * kPi;
        if (std::isfinite(job.view.x)) job.view.x -= turn * std::round(job.view.x / turn);
        if (std::isfinite(job.view.y)) job.view.y -= turn * std::round(job.view.y / turn);
        job.width = width;
        job.height = height;
        job.shader = shader_;  // single precision at every depth: the card has no sines in double
        job.constants = &constants_;
        job.constantsBytes = sizeof(constants_);
        job.settings = static_cast<uint64_t>(constants_.strides);
        // (Four goes at the rates a step, each a handful of sines.)
        job.costPerPixel = constants_.strides * 16.0;
        job.colour = scene.colour;
        job.colourDensity = 0.05f;
        return job;
    }

    void declareParams() {
        ParamSpec watch;
        watch.id = "watch";
        watch.label = "Watch for";
        watch.help =
            "How long each pendulum is followed, waiting for an arm to go over the top. One swing of a single arm takes about "
            "6 of these. Longer finds the slow ones among the black, and takes longer to draw.";
        watch.lowest = kLeastWatch;
        watch.highest = kMostWatch;
        watch.start = kUsualWatch;
        watch.logarithmic = true;
        params_.push_back(watch);

        ParamSpec together;
        together.id = "together";
        together.label = "Let go together";
        together.help =
            "How many pendulums a click lets go, from almost the same two angles. Lifted only a little they stay together; "
            "lifted high they part company, sooner where the map is speckled.";
        together.kind = ParamSpec::Kind::Whole;
        together.lowest = 1;
        together.highest = kMostTogether;
        together.start = 1;
        params_.push_back(together);

        ParamSpec letgo;
        letgo.id = "letgo";
        letgo.label = "Let it go";
        letgo.help = "Lets go the pendulum held ready in the middle, as it stands: the same as clicking one of its bobs.";
        letgo.kind = ParamSpec::Kind::Button;
        params_.push_back(letgo);

        ParamSpec clear;
        clear.id = "clear";
        clear.label = "Stop them all";
        clear.help = "Takes away the pendulums that are swinging.";
        clear.kind = ParamSpec::Kind::Button;
        params_.push_back(clear);
    }

    // (Hidden: the two angles the pendulum held ready stands at, set by dragging its bobs.)
    void declareHeld() {
        const char* ids[2] = {"heldA", "heldB"};
        const double starts[2] = {kHeldA, kHeldB};
        for (int i = 0; i < 2; ++i) {
            ParamSpec held;
            held.id = ids[i];
            held.label = ids[i];
            held.lowest = -3.2;
            held.highest = 3.2;
            held.start = starts[i];
            held.hidden = true;
            params_.push_back(held);
        }
    }

    ModuleInfo info_{"doublependulum", "The double pendulum",
                     "A pendulum hung from a pendulum. The picture is a map of how it was let go: click it, and one swings."};
    std::vector<ParamSpec> params_;
    FieldCanvas& canvas(int surface) { return canvas_[surface >= 0 && surface < Frame::kSurfaces ? surface : 0]; }
    FieldCanvas canvas_[Frame::kSurfaces];
    Constants constants_;
    const ShaderLibrary* library_ = nullptr;
    PixelShader* shader_ = nullptr;
    // The pendulums let go: the window's, and no scene's.
    mutable std::vector<Loose> loose_;
    mutable int clusters_ = 0;
    // Where the held pendulum was last let go from by itself (on the map), and which let-go
    // that was: for letting that one go again beside a nudged one.
    mutable bool heldBefore_ = false;
    mutable double heldBeforeX_ = 0.0, heldBeforeY_ = 0.0;
    mutable int heldBeforeCluster_ = 0;
    // What the map says the held pendulum would do, and what that was worked out for.
    mutable float forecastA_ = -9.0f, forecastB_ = -9.0f;
    mutable int forecastStrides_ = 0, forecast_ = -1;
};

}  // namespace
}  // namespace uc::modules::doublependulum

namespace uc::modules {

void register_doublependulum(ModuleRegistry& registry) {
    registry.add(std::make_unique<doublependulum::DoublePendulumModule>());
}

}  // namespace uc::modules
