// The Mandelbrot family: the Mandelbrot set, its higher powers (Multibrot), the Burning Ship, the Julia
// set of any point of those, and Newton's method. Each picture is a field of numbers (field.hlsl and
// newton.hlsl on the graphics card, Formula.h on the processor), drawn and coloured by the kit's FieldCanvas.
#include "DeepPixel.h"
#include "DeepReference.h"
#include "Formula.h"

#include "kit/FieldCanvas.h"
#include "kit/Module.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

namespace uc::modules::mandelbrot {
namespace {

// Must match the Mandelbrot buffer in field.hlsl (newton.hlsl reads only the first two numbers).
struct Constants {
    int32_t iterations = 0;
    int32_t power = 2;
    int32_t julia = 0;
    int32_t spare = 0;
    double cx = 0.0, cy = 0.0;     // a Julia set's constant, for the double-precision shader
    float cxf = 0.0f, cyf = 0.0f;  // and for the single-precision one
    int32_t afresh = 0;            // deep.hlsl: where in its table the path to measure afresh from begins
    int32_t spare3 = 0;
};
static_assert(sizeof(Constants) == 48, "must match field.hlsl");

// The path drawn for a point is at most this many steps long.
const int kPathSteps = 400;

// Deep zoom (DeepReference.h, deep.hlsl). Pixels finer than this are drawn by the deep method: a
// little before plain double precision gives out (at 4e-16), so the two overlap where both are right.
const double kDeepPixel = 1e-14;
// The finest pixel the deep method draws. Its sums are still doubles, and those end near 1e-308.
const double kDeepestPixel = 1e-300;
// The finest difference between pixels that a path's digits are asked to serve (leanBits): the
// long numbers end a little below it.
const double kFinestServed = 1e-305;
// A Julia set's zoom limit looks no further along its path than this for steps that shrink the
// differences between pixels: it is asked for on every frame.
const int kLimitLooksAhead = 1000;
// A reference path serves any view whose centre is within this many pixels of the path's own point:
// further than that, a double could not say exactly how far a pixel is from it.
const double kPathReach = 1e9;
// A Julia set remembers where on the map it was called up from as plain numbers, which place a view
// no finer than this.
const double kShallowestRemembered = 1e-12;
// The reference path is laid out in a table this many steps wide.
const int kPathTableWidth = 4096;
// The furthest a Julia set's constant may be from the origin, each way. Beyond 2 every Julia set is dust.
const double kFurthestC = 2.0;

const View2D kMandelbrotView{-0.75, 0.0, 2.7};
const View2D kMultibrotView{0.0, 0.0, 2.8};
const View2D kBurningShipView{-0.45, 0.55, 3.3};
const View2D kNewtonView{0.0, 0.0, 3.0};
const View2D kJuliaView{0.0, 0.0, 3.2};

double within(double value, double lowest, double highest, double otherwise) {
    if (!(value == value)) return otherwise;  // not a number
    return value < lowest ? lowest : value > highest ? highest : value;
}

// What a scene's settings say to draw. Anything a scene file might hold is brought to something usable.
Recipe recipeFor(const Scene& scene) {
    Recipe recipe;
    recipe.formula = static_cast<Formula>(static_cast<int>(within(std::round(scene.param("formula", 0.0)), 0.0, kFormulas - 1.0, 0.0)));
    if (recipe.formula == Formula::Multibrot)
        recipe.power = static_cast<int>(within(std::round(scene.param("power", 3.0)), kLowestPower, kHighestPower, 3.0));
    else if (recipe.formula == Formula::Newton)
        recipe.power = static_cast<int>(within(std::round(scene.param("roots", 3.0)), kLowestPower, kHighestPower, 3.0));
    recipe.julia = recipe.formula != Formula::Newton && scene.param("julia", 0.0) >= 0.5;
    recipe.cx = within(scene.param("cx", 0.0), -kFurthestC, kFurthestC, 0.0);
    recipe.cy = within(scene.param("cy", 0.0), -kFurthestC, kFurthestC, 0.0);

    // The iteration limit: the scene's own "iterations" setting, or, when that is 0, chosen from the depth.
    const bool newton = recipe.formula == Formula::Newton;
    const double most = newton ? kNewtonMost : 1000000.0;
    const double chosen = scene.param("iterations", 0.0);
    if (chosen >= 1.0)
        recipe.iterations = static_cast<int>(chosen < most ? chosen : most);
    else
        recipe.iterations = newton ? automaticNewtonIterations(scene.view.height) : automaticIterations(scene.view.height);
    return recipe;
}

std::vector<ParamSpec> settingsList() {
    std::vector<ParamSpec> list;
    {
        ParamSpec spec;
        spec.id = "formula";
        spec.label = "Formula";
        spec.help =
            "The rule applied over and over to each point. Mandelbrot: square it and add the point. Multibrot: a "
            "higher power than the square. Burning Ship: make both parts positive first. Newton: hunt for the "
            "roots of an equation, and colour each point by the root it finds.";
        spec.kind = ParamSpec::Kind::Choice;
        spec.choices = {"Mandelbrot", "Multibrot", "Burning Ship", "Newton"};
        spec.lowest = 0.0;
        spec.highest = kFormulas - 1.0;
        spec.resetsView = true;
        list.push_back(spec);
    }
    {
        ParamSpec spec;
        spec.id = "power";
        spec.label = "Power";
        spec.help = "The power each point is raised to. The set grows one lobe fewer than the power.";
        spec.kind = ParamSpec::Kind::Whole;
        spec.lowest = kLowestPower;
        spec.highest = kHighestPower;
        spec.start = 3.0;
        spec.showWith = "formula";
        spec.showWithValue = static_cast<double>(Formula::Multibrot);
        list.push_back(spec);
    }
    {
        ParamSpec spec;
        spec.id = "roots";
        spec.label = "Roots";
        spec.help = "How many answers the equation has. Each gets its own colours; the tangled borders are where the method cannot decide.";
        spec.kind = ParamSpec::Kind::Whole;
        spec.lowest = kLowestPower;
        spec.highest = kHighestPower;
        spec.start = 3.0;
        spec.showWith = "formula";
        spec.showWithValue = static_cast<double>(Formula::Newton);
        list.push_back(spec);
    }
    {
        ParamSpec spec;
        spec.id = "iterations";
        spec.label = "Iterations";
        spec.help =
            "How many steps a point is followed before it is counted as inside the set. More shows finer "
            "detail at the edge and takes longer. Automatic raises it as you zoom in.";
        spec.kind = ParamSpec::Kind::Whole;
        spec.lowest = 16.0;
        spec.highest = 1000000.0;
        spec.start = 0.0;
        spec.logarithmic = true;
        spec.automatic = true;
        list.push_back(spec);
    }
    {
        ParamSpec spec;
        spec.id = "julia";
        spec.label = "Julia set";
        spec.kind = ParamSpec::Kind::Toggle;
        spec.hidden = true;  // worked by swapping the two pictures
        list.push_back(spec);
    }
    const char* const parts[2][3] = {{"cx", "c, across", "across"}, {"cy", "c, up", "up and down"}};
    for (const auto& part : parts) {
        ParamSpec spec;
        spec.id = part[0];
        spec.label = part[1];
        spec.help = std::string("The point this Julia set belongs to, ") + part[2] +
                    ". Every point of the map has a Julia set of its own; slide this to watch one turn into the next.";
        spec.lowest = -kFurthestC;
        spec.highest = kFurthestC;
        spec.showWith = "julia";
        spec.showWithValue = 1.0;
        list.push_back(spec);
    }
    // Where the map was being looked at when its Julia set took over the window, so that swapping back
    // returns there. A height of 0: the map's opening view.
    const char* const map[3] = {"mapX", "mapY", "mapHeight"};
    for (int i = 0; i < 3; ++i) {
        ParamSpec spec;
        spec.id = map[i];
        spec.label = map[i];
        spec.lowest = i == 2 ? 0.0 : -100.0;
        spec.highest = 100.0;
        spec.hidden = true;
        spec.aboutView = true;
        list.push_back(spec);
    }
    return list;
}

class MandelbrotModule final : public Module {
public:
    const ModuleInfo& info() const override { return info_; }
    bool canBeLit() const override { return true; }

    std::string note(const Scene& scene) const override {
        const Recipe recipe = recipeFor(scene);
        if (recipe.formula == Formula::Newton) return "newton";
        if (recipe.julia) return "julia";
        if (recipe.formula == Formula::Multibrot) return "multibrot";
        if (recipe.formula == Formula::BurningShip) return "burning-ship";
        // Past where ordinary numbers reach, the thing to say about the picture is how it is still there.
        if (scene.view.height < kShallowestRemembered) return "deep-zoom";
        return "mandelbrot";
    }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        scene.view = kMandelbrotView;
        tidy(scene);  // every setting at its starting value; iterations 0 means chosen from the depth
        return scene;
    }

    const std::vector<ParamSpec>& params() const override { return params_; }

    void tidy(Scene& scene) const override {
        Module::tidy(scene);
        // Newton's method has no map and Julia sets: every one of its pictures stands alone. It also
        // settles long before the other formulas' iteration limits, so its own limit is lower.
        if (recipeFor(scene).formula == Formula::Newton) {
            scene.params["julia"] = 0.0;
            if (scene.param("iterations", 0.0) > kNewtonMost) scene.params["iterations"] = kNewtonMost;
        }
    }

    bool samePicture(const Scene& a, const Scene& b) const override {
        // What shapes the picture, and nothing that is only waiting its turn: the other formulas' powers,
        // a Julia set's point while the map is showing.
        const Recipe one = recipeFor(a), other = recipeFor(b);
        return one.formula == other.formula && one.power == other.power && one.julia == other.julia &&
               (!one.julia || (one.cx == other.cx && one.cy == other.cy));
    }

    View2D openingView(const Scene& scene) const override {
        const Recipe recipe = recipeFor(scene);
        if (recipe.formula == Formula::Newton) return kNewtonView;
        if (recipe.julia) return kJuliaView;
        if (recipe.formula == Formula::Multibrot) return kMultibrotView;
        if (recipe.formula == Formula::BurningShip) return kBurningShipView;
        return kMandelbrotView;
    }

    ProbeTools probeTools(const Scene& scene) const override {
        const Recipe recipe = recipeFor(scene);
        ProbeTools tools;
        // (Not offered where `overlay` would have nothing true to draw.)
        if (scene.view.height >= kShallowestRemembered) tools.overlay = "Path of the point";
        if (recipe.formula != Formula::Newton) tools.companion = recipe.julia ? "The map it comes from" : "Julia set of the point";
        return tools;
    }

    bool companion(const Scene& scene, const Probe& probe, Companion& out) const override {
        const Recipe recipe = recipeFor(scene);
        if (recipe.formula == Formula::Newton) return false;
        out = Companion{};
        out.scene = scene;
        if (!recipe.julia) {
            // The map's companion: the Julia set of the probed point. It remembers where the map was.
            out.scene.params["julia"] = 1.0;
            out.scene.params["cx"] = within(probe.x, -kFurthestC, kFurthestC, 0.0);
            out.scene.params["cy"] = within(probe.y, -kFurthestC, kFurthestC, 0.0);
            const Point2D centre = centreOf(scene.view);
            out.scene.params["mapX"] = within(centre.x, -100.0, 100.0, 0.0);
            out.scene.params["mapY"] = within(centre.y, -100.0, 100.0, 0.0);
            // (The way back is remembered as plain numbers, so it leads no deeper than those can say
            // where a view is: from a very deep view, back to the same spot some way further out.)
            out.scene.params["mapHeight"] = within(std::max(scene.view.height, kShallowestRemembered), 0.0, 100.0, 0.0);
            out.scene.view = kJuliaView;
            out.title = "Julia set of this point";
        } else {
            // A Julia set's companion: the map, where it was left, with the set's own point marked.
            out.scene.params["julia"] = 0.0;
            const double height = scene.param("mapHeight", 0.0);
            out.scene.view = height > 0.0 ? View2D{scene.param("mapX", 0.0), scene.param("mapY", 0.0), height} : openingView(out.scene);
            out.title = "The map, and this set's point on it";
            out.hasProbe = true;
            out.probe = {recipe.cx, recipe.cy, true};
        }
        return true;
    }

    void overlay(const Scene& scene, const Probe& probe, Overlay& out) const override {
        out = Overlay{};
        if (!std::isfinite(probe.x) || !std::isfinite(probe.y)) return;
        // The probed point is given in plain numbers, which in a very deep view cannot say which point
        // of the picture is meant: there is nothing true to draw there.
        if (scene.view.height < kShallowestRemembered) return;
        const Recipe recipe = recipeFor(scene);
        const int steps = recipe.iterations < kPathSteps ? recipe.iterations : kPathSteps;
        // On the map the probed point is c, and its path starts from 0. In a Julia set (and for Newton's
        // method) the probed point is where the path starts.
        const bool map = !recipe.julia && recipe.formula != Formula::Newton;
        const auto path = map ? orbit(recipe.formula, recipe.power, 0.0, 0.0, probe.x, probe.y, steps)
                              : orbit(recipe.formula, recipe.power, probe.x, probe.y, recipe.cx, recipe.cy, steps);
        out.path.reserve(path.size());
        for (const auto& point : path) out.path.push_back({point.first, point.second});
        out.marks.push_back({probe.x, probe.y});
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        // A picture nobody is watching being made (one going to a file) waits for a deep view's
        // reference path. One in the window does not: the last picture stays up until it is ready.
        bool waiting = false;
        const FieldJob work = job(context, scene, frame.surface, frame.width, frame.height, frame.sharpOnly, waiting);
        return waiting ? canvas(frame.surface).showAgain(context, work, frame) : canvas(frame.surface).render(context, work, frame);
    }

    double shortestView(RenderContext& context, const Scene& scene, int pictureHeight) const override {
        const Recipe recipe = recipeFor(scene);
        // (Where the graphics lack double precision the processor does the sums, so the depth is the same.)
        (void)context;
        if (!drawsDeep(recipe)) return FieldCanvas::finestPixel(true) * pictureHeight;
        return (recipe.julia ? finestJuliaPixel(scene, recipe, pictureHeight) : kDeepestPixel) * pictureHeight;
    }

    double effective(const Scene& scene, const std::string& setting) const override {
        if (setting == "iterations") return recipeFor(scene).iterations;
        return scene.param(setting, 0.0);
    }

    bool onProcessor(int surface) const override { return surface >= 0 && surface < Frame::kSurfaces && onProcessor_[surface]; }

    bool evaluate(const Scene& scene, double x, double y, double& value) const override {
        const Recipe recipe = recipeFor(scene);
        value = recipe.formula == Formula::Newton ? newtonValue<double>(recipe.power, recipe.iterations, x, y)
                                                  : escapeValue<double>(recipe, x, y);
        return true;
    }

    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        bool waiting = false;
        const FieldJob work = job(context, scene, 0, width, height, true, waiting);
        return !waiting && canvas(0).renderField(context, work, field, coarseness);
    }

private:
    struct Shaders {
        bool fetched = false;
        PixelShader* plain = nullptr;
        PixelShader* doubles = nullptr;
    };

    FieldCanvas& canvas(int surface) { return canvas_[surface >= 0 && surface < Frame::kSurfaces ? surface : 0]; }

    // Whether pictures of this kind can be drawn by the deep method: the Mandelbrot set, its higher
    // powers, and the Julia sets of both. (The Burning Ship and Newton's method stop where doubles do.)
    static bool drawsDeep(const Recipe& recipe) { return recipe.formula == Formula::Mandelbrot || recipe.formula == Formula::Multibrot; }

    // One reference path a picture keeps: the one in use (empty: none yet) and one being worked out.
    struct Kept {
        ReferencePath path;
        uint64_t pathId = 0;  // changes whenever `path` does; no two paths of the module share one
        PathWorker worker;
    };
    // What one picture (the window's, the corner's, one going to a file) keeps for drawing deep views:
    // its paths, and the paths as a table. Each picture has its own, so that a file being saved from
    // one place and the window looking at another never wait on each other's paths. A Julia set
    // needs two paths (deep.hlsl): its own point's, and the path of 0, which is the second here.
    struct Deep {
        Kept kept[2];
        // The paths' numbers laid out as deep.hlsl reads them, and (for graphics that can do its
        // sums) as a table on the card. Each is made when first wanted for the paths in hand.
        std::shared_ptr<const std::vector<double>> numbers;
        uint64_t numberIds[2] = {};
        Texture table;
        uint64_t tableIds[2] = {};
    };

    Deep& deep(int surface) { return deep_[surface >= 0 && surface < Frame::kSurfaces ? surface : 0]; }

    // The finest pixel a Julia set can be drawn with where the scene's view is. The deep method's
    // differences are doubles, and must stay above kDeepestPixel all the way. Mostly that only
    // asks it of the pixel. But a step from near 0 shrinks differences (leanBits): at the very
    // middle of a Julia set a pixel of 1e-150 is 1e-300 from its neighbour one step later, and
    // that is as far as the view can go there.
    double finestJuliaPixel(const Scene& scene, const Recipe& recipe, int pictureHeight) const {
        const BigPoint centre = exactCentre(scene.view);
        const double pixel = scene.view.height / std::max(pictureHeight, 1);
        // A path in hand for this set, from near this view, says where the later steps go. Without
        // one, only the first step is known.
        double x = centre.x.toDouble(), y = centre.y.toDouble();
        const double* later = nullptr;
        int laterSteps = 0;
        for (const Deep& each : deep_) {
            const ReferencePath& path = each.kept[0].path;
            if (later || path.steps.empty() || !path.rule.julia || path.rule.power != recipe.power) continue;
            if (path.rule.constant != BigPoint{BigFixed(recipe.cx).cut(path.pieces), BigFixed(recipe.cy).cut(path.pieces)}) continue;
            const double dx = (centre.x - path.point.x).toDouble(), dy = (centre.y - path.point.y).toDouble();
            if (std::fabs(dx) > kPathReach * pixel || std::fabs(dy) > kPathReach * pixel) continue;
            x = path.steps[0];
            y = path.steps[1];
            later = path.steps.data() + 2;
            laterSteps = std::min(path.count(), kLimitLooksAhead);
        }
        // The path's own differences, with some taken off where they shrink at all: the pixels
        // of the picture nearest 0 shrink more than its middle does.
        const double margin = (recipe.power - 1) * std::log2(pictureHeight + 2.0);
        const auto reaches = [&](double pixelBits) {
            const double lean = leanBits(x, y, later, laterSteps, recipe.power, pixelBits, 0.0);
            return pixelBits + lean - (lean < -1.0 ? margin : 0.0) >= std::log2(kDeepestPixel);
        };
        double tooFine = std::log2(kDeepestPixel), fine = std::log2(kDeepPixel);
        if (reaches(tooFine)) return kDeepestPixel;
        for (int round = 0; round < 14; ++round) {
            const double between = 0.5 * (tooFine + fine);
            (reaches(between) ? fine : tooFine) = between;
        }
        return std::exp2(fine);
    }

    // A path that is wanted: its rule, and its point. The point must be the very one (a Julia
    // set's c, for the path of 0), or need only be near (the middle of the view: the pixels are
    // measured from wherever the path's point is).
    struct Wanted {
        PathRule rule;
        BigPoint point;
        bool exactly = false;
        double halfDiagonal = 0.0;  // of the picture, in pixels
        // The pixel the path's digits must serve, where that is not for the path to say (0): a
        // Julia set's second path is held to what its first needs.
        double finePixel = 0.0;
    };

    // The reference path to draw a deep view against, or null while there is none that will do (one
    // is then being worked out; with `wait`, it is waited for). `which` says which of the picture's
    // two paths it is. `steps` is how many steps of the picture it can be used for: fewer than
    // `iterations` while a longer path is on its way. `fine` is the pixel its digits were held to:
    // the picture's own, or in a Julia set one as much finer as the differences between pixels
    // become on the way (leanBits).
    const ReferencePath* referenceFor(Deep& mine, int which, const Wanted& wanted, double pixel, int iterations, bool wait, int& steps,
                                      double& fine) {
        Kept& own = mine.kept[which];
        // Whether a path follows the wanted sums from the wanted point (or near enough), whatever its digits.
        const auto follows = [&](const BigPoint& point, const PathRule& rule, int pieces) {
            if (rule.power != wanted.rule.power || rule.julia != wanted.rule.julia) return false;
            // (A path's c and point are kept only as far as its sums go.)
            if (rule.julia && rule.constant != BigPoint{wanted.rule.constant.x.cut(pieces), wanted.rule.constant.y.cut(pieces)})
                return false;
            if (wanted.exactly) return point == BigPoint{wanted.point.x.cut(pieces), wanted.point.y.cut(pieces)};
            const double dx = (wanted.point.x - point.x).toDouble(), dy = (wanted.point.y - point.y).toDouble();
            return std::fabs(dx) <= kPathReach * pixel && std::fabs(dy) <= kPathReach * pixel;
        };
        // The pixel the digits must serve. A Julia set's is known from its path; until there is
        // one (even one with too few digits will say), from where the path would start.
        const auto finePixel = [&]() {
            if (wanted.finePixel > 0.0) return wanted.finePixel;
            if (!wanted.rule.julia) return pixel;
            const ReferencePath& path = own.path;
            double lean = 0.0;
            if (!path.steps.empty() && follows(path.point, path.rule, path.pieces)) {
                const double away =
                    std::hypot((wanted.point.x - path.point.x).toDouble(), (wanted.point.y - path.point.y).toDouble()) / pixel;
                lean = leanBits(path.steps[0], path.steps[1], path.steps.data() + 2, path.count(), path.rule.power, std::log2(pixel),
                                wanted.halfDiagonal + away + 2.0);
            } else {
                lean = leanBits(wanted.point.x.toDouble(), wanted.point.y.toDouble(), nullptr, 0, wanted.rule.power, std::log2(pixel),
                                wanted.halfDiagonal + 2.0);
            }
            return std::max(pixel * std::exp2(lean), kFinestServed);
        };
        const auto good = [&](const BigPoint& point, const PathRule& rule, int pieces) {
            return follows(point, rule, pieces) && finestPixelFor(pieces) <= fine;
        };
        const auto serves = [&](const ReferencePath& path) {
            return !path.steps.empty() && good(path.point, path.rule, path.pieces) && (path.escaped || path.count() >= iterations);
        };
        const int enough = iterations + iterations / 4 + 64;  // some to spare, so that a little more depth needs no new path
        fine = finePixel();
        for (int round = 0; round < 6; ++round) {
            if (own.worker.busy() && (own.worker.finished() || wait)) {
                // (Kept even with too few digits: it is what says how many are needed.)
                ReferencePath made = own.worker.take();
                if (!made.steps.empty() && follows(made.point, made.rule, made.pieces)) {
                    own.path = std::move(made);
                    own.pathId = ++lastPathId_;
                    fine = finePixel();
                }
            }
            // A path another picture already has is as good as one worked out afresh: a wallpaper of
            // the view on screen starts at once.
            if (!serves(own.path)) {
                for (Deep& other : deep_) {
                    for (Kept& theirs : other.kept) {
                        if (&theirs == &own || !serves(theirs.path) || serves(own.path)) continue;
                        own.path = theirs.path;
                        own.pathId = ++lastPathId_;
                        fine = finePixel();
                    }
                }
            }
            const bool usable = !own.path.steps.empty() && good(own.path.point, own.path.rule, own.path.pieces);
            const bool longEnough = usable && (own.path.escaped || own.path.count() >= iterations);
            // (A path good for pixels only a little finer than these will soon not be: a new one is begun in good time.)
            const bool roomLeft =
                usable && (own.path.pieces >= BigFixed::kFraction || finestPixelFor(own.path.pieces) <= fine / 4294967296.0);
            if (longEnough && roomLeft) break;
            if (own.worker.busy()) {
                const bool useful = good(own.worker.point(), own.worker.rule(), own.worker.pieces()) && own.worker.count() >= iterations;
                if (useful && !wait) break;  // on its way
                if (!useful) own.worker.abandon();
            }
            if (!own.worker.busy()) {
                if (usable && roomLeft)
                    own.worker.start(own.path, enough);  // the same path, carried further (a copy: this one is still in use)
                else if (wanted.rule.julia)
                    own.worker.start(startJuliaPath(wanted.point, wanted.rule.constant, piecesFor(fine), wanted.rule.power), enough);
                else
                    own.worker.start(startPath(wanted.point, piecesFor(fine), wanted.rule.power), enough);
            }
            if (!wait) break;
        }
        if (own.path.steps.empty() || !good(own.path.point, own.path.rule, own.path.pieces)) return nullptr;
        steps = own.path.escaped ? iterations : std::min(iterations, own.path.count());
        return &own.path;
    }

    // The picture's paths (one, or a Julia set's two, one after the other) as a table the deep
    // shader can read. Null if it could not be made.
    ID3D11ShaderResourceView* pathTable(RenderContext& context, Deep& own, bool both) {
        const uint64_t ids[2] = {own.kept[0].pathId, both ? own.kept[1].pathId : 0};
        if (!own.table || own.tableIds[0] != ids[0] || own.tableIds[1] != ids[1]) {
            const std::shared_ptr<const std::vector<double>> numbers = pathNumbers(own, both);
            const int rows = static_cast<int>(numbers->size() / 2 / kPathTableWidth);
            // Each step is two doubles: sixteen bytes, which the shader reads as four whole numbers.
            own.table = context.gpu.createTable(kPathTableWidth, rows, DXGI_FORMAT_R32G32B32A32_UINT, numbers->data(), 2 * sizeof(double));
            own.tableIds[0] = ids[0];
            own.tableIds[1] = ids[1];
        }
        return own.table.resource.Get();
    }

    // The same paths as plain numbers, two doubles a step, filled out to whole rows of the table.
    // Shared, so that sums under way on the processor keep theirs while the picture moves on.
    static std::shared_ptr<const std::vector<double>> pathNumbers(Deep& own, bool both) {
        const uint64_t ids[2] = {own.kept[0].pathId, both ? own.kept[1].pathId : 0};
        if (!own.numbers || own.numberIds[0] != ids[0] || own.numberIds[1] != ids[1]) {
            const ReferencePath& first = own.kept[0].path;
            const int firstEntries = first.count() + 1;
            const int secondEntries = both ? own.kept[1].path.count() + 1 : 0;
            const int entries = firstEntries + secondEntries;
            const int rows = (entries + kPathTableWidth - 1) / kPathTableWidth;
            auto padded = std::make_shared<std::vector<double>>(static_cast<size_t>(rows) * kPathTableWidth * 2, 0.0);
            std::memcpy(padded->data(), first.steps.data(), static_cast<size_t>(firstEntries) * 2 * sizeof(double));
            if (both)
                std::memcpy(padded->data() + static_cast<size_t>(firstEntries) * 2, own.kept[1].path.steps.data(),
                            static_cast<size_t>(secondEntries) * 2 * sizeof(double));
            own.numbers = padded;
            own.numberIds[0] = ids[0];
            own.numberIds[1] = ids[1];
        }
        return own.numbers;
    }

    // What to hand the canvas for this scene. `waiting` comes back true if the picture cannot be
    // drawn yet (a deep view whose reference path is still being worked out): the job is then only
    // good for FieldCanvas::showAgain.
    FieldJob job(RenderContext& context, const Scene& scene, int surface, int width, int height, bool wait, bool& waiting) {
        waiting = false;
        if (library_ != &context.shaders) {  // first use, or a different graphics device: start over
            library_ = &context.shaders;
            for (Shaders& each : shaders_) each = Shaders{};
            for (FieldCanvas& each : canvas_) each = FieldCanvas{};
            deepShader_[0] = deepShader_[1] = nullptr;
            for (Deep& each : deep_) each.table = Texture{};
        }
        // What the graphics cannot work out, the processor does: more slowly, and the same picture.
        const bool cardDoubles = context.gpu.doubles();
        bool byProcessor = false;
        const Recipe recipe = recipeFor(scene);
        // Each formula's shader is compiled the first time that formula is drawn.
        Shaders& shaders = shaders_[static_cast<int>(recipe.formula)];
        if (!shaders.fetched) {
            shaders.fetched = true;
            const bool newton = recipe.formula == Formula::Newton;
            const char* file = newton ? "modules/mandelbrot/newton.hlsl" : "modules/mandelbrot/field.hlsl";
            ShaderDefines defines;
            if (!newton) defines.push_back({"UC_FORMULA", std::to_string(static_cast<int>(recipe.formula))});
            shaders.plain = context.shaders.pixel(file, "main", defines);
            defines.push_back({"UC_DOUBLE", "1"});
            // Newton's method divides, which double precision on some older cards cannot do in a shader:
            // there it stays in single precision, and the other formulas are unaffected.
            const bool doubles = context.gpu.doubles() && (!newton || context.gpu.extendedDoubles());
            shaders.doubles = doubles ? context.shaders.pixel(file, "main", defines) : nullptr;
        }

        constants_.iterations = recipe.iterations;
        constants_.spare = 0;
        constants_.afresh = 0;
        constants_.power = recipe.power;
        constants_.julia = recipe.julia ? 1 : 0;
        constants_.cx = recipe.cx;
        constants_.cy = recipe.cy;
        constants_.cxf = static_cast<float>(recipe.cx);
        constants_.cyf = static_cast<float>(recipe.cy);

        FieldJob job;
        job.view = scene.view;
        job.width = width;
        job.height = height;
        job.shader = shaders.plain;
        job.shaderDouble = shaders.doubles;
        job.constants = &constants_;
        job.constantsBytes = sizeof(constants_);
        // A number that changes whenever anything that shapes the field does.
        uint64_t mixed = 1469598103934665603ull;
        auto mix = [&mixed](uint64_t value) { mixed = (mixed ^ value) * 1099511628211ull; };
        uint64_t bits = 0;
        mix(static_cast<uint64_t>(recipe.formula));
        mix(static_cast<uint64_t>(recipe.power));
        mix(recipe.julia ? 1u : 0u);
        if (recipe.julia) {  // on the map c is each pixel's own point, and the scene's c does nothing
            std::memcpy(&bits, &recipe.cx, sizeof(bits));
            mix(bits);
            std::memcpy(&bits, &recipe.cy, sizeof(bits));
            mix(bits);
        }
        mix(static_cast<uint64_t>(recipe.iterations));
        job.settings = mixed;
        job.costPerPixel = recipe.iterations * (recipe.formula == Formula::Multibrot || recipe.formula == Formula::Newton ? 2.0 : 1.0);
        job.colour = scene.colour;

        // A view too deep for doubles (or, for the tests, any view of a scene with "deep" set) is
        // drawn against a reference path: the canvas is told where the view is from the path's own
        // point, which is a small number, and is handed the path to look up.
        const double pixel = scene.view.pixelSize(height);
        const bool deepView = drawsDeep(recipe) && (pixel < kDeepPixel || scene.param("deep", 0.0) >= 0.5);
        // (Or too heavy: a pixel of it by itself would keep these graphics busy for longer than
        // Windows lets a driver be.)
        if (!deepView && ((!shaders.doubles && pixel < FieldCanvas::kSingleFinest) || FieldCanvas::tooHeavy(context, job.costPerPixel))) {
            // Too fine for single precision, and no shader in double: the plain sums, in doubles.
            byProcessor = true;
            job.onProcessor = [recipe](double x, double y) {
                return recipe.formula == Formula::Newton ? newtonValue<double>(recipe.power, recipe.iterations, x, y)
                                                         : escapeValue<double>(recipe, x, y);
            };
        }
        if (deepView) {
            const bool higher = recipe.formula == Formula::Multibrot;
            PixelShader*& shader = deepShader_[higher ? 1 : 0];
            if (!shader && cardDoubles)
                shader =
                    context.shaders.pixel("modules/mandelbrot/deep.hlsl", "main", {{"UC_FORMULA", higher ? "1" : "0"}, {"UC_DOUBLE", "1"}});
            Deep& own = deep(surface);
            const BigPoint centre = exactCentre(scene.view);
            // The path of the view's own point: on the map that point is a c; in a Julia set it is
            // where z starts, and c is the set's.
            Wanted first;
            first.rule.power = recipe.power;
            first.rule.julia = recipe.julia;
            if (recipe.julia) first.rule.constant = {BigFixed(recipe.cx), BigFixed(recipe.cy)};
            first.point = centre;
            first.halfDiagonal = 0.5 * std::hypot(static_cast<double>(width), static_cast<double>(height));
            // A Julia set's second path, to measure afresh from: that of 0 under its c, which is
            // the map's path for that c.
            Wanted second;
            second.rule.power = recipe.power;
            second.point = first.rule.constant;
            second.exactly = true;
            int steps = 0, secondSteps = 0;
            double fine = pixel, secondFine = pixel;
            if (recipe.julia && wait) {
                // (Both are begun before either is waited for.)
                referenceFor(own, 0, first, pixel, recipe.iterations, false, steps, fine);
                second.finePixel = fine;
                referenceFor(own, 1, second, pixel, recipe.iterations, false, secondSteps, secondFine);
            }
            const ReferencePath* path = referenceFor(own, 0, first, pixel, recipe.iterations, wait, steps, fine);
            const ReferencePath* afresh = nullptr;
            if (recipe.julia) {
                second.finePixel = fine;
                afresh = referenceFor(own, 1, second, pixel, recipe.iterations, wait, secondSteps, secondFine);
                steps = std::min(steps, secondSteps);
            } else {
                own.kept[1].worker.abandon();  // (a Julia set's, if the picture was one a moment ago)
            }
            const bool havePaths = path && (afresh || !recipe.julia);
            // Each step looks the path up as well as doing its sums, and a higher power has more
            // sums: two products for each power past the square, and one more.
            const double deepCost = steps * (higher ? 2.0 * recipe.power - 2.0 : 2.0);
            // The card draws it if it has double precision, and if a pixel of it is not too much
            // for it; otherwise the processor does.
            const bool onCard = cardDoubles && !(havePaths && FieldCanvas::tooHeavy(context, deepCost));
            ID3D11ShaderResourceView* table = havePaths && onCard ? pathTable(context, own, recipe.julia) : nullptr;
            if (!havePaths || (onCard && !table)) {
                waiting = true;
                return job;
            }
            job.view = View2D{(centre.x - path->point.x).toDouble(), (centre.y - path->point.y).toDouble(), scene.view.height};
            constants_.iterations = steps;
            constants_.afresh = afresh ? path->count() + 1 : 0;
            constants_.spare = path->count() + (afresh ? afresh->count() + 1 : 0);
            if (onCard) {
                job.shader = job.shaderDouble = shader;
                job.table = table;
            } else {
                // The deep shader's sums (DeepPixel.h), from the same paths.
                byProcessor = true;
                DeepSums sums;
                sums.iterations = steps;
                sums.power = recipe.power;
                sums.julia = recipe.julia;
                sums.pathLast = constants_.spare;
                sums.afresh = constants_.afresh;
                const std::shared_ptr<const std::vector<double>> numbers = pathNumbers(own, recipe.julia);
                job.onProcessor = [sums, numbers](double x, double y) {
                    DeepSums mine = sums;
                    mine.path = numbers->data();
                    return deepValue(mine, x, y);
                };
            }
            mix(0xDEE9u);
            mix(own.kept[0].pathId);
            mix(afresh ? own.kept[1].pathId : 0);
            mix(static_cast<uint64_t>(steps));
            job.settings = mixed;
            job.costPerPixel = deepCost;
        }
        if (recipe.formula == Formula::Newton) {
            // Each root's points start a fair share further round the palette, and the few steps it
            // takes to reach a root travel the palette faster than escape counts in the thousands do.
            job.colourGroupSize = kNewtonGroup;
            job.colourGroupShift = 1.0f / static_cast<float>(recipe.power);
            job.colourDensity = 0.07f;
        }
        onProcessor_[surface >= 0 && surface < Frame::kSurfaces ? surface : 0] = byProcessor;
        return job;
    }

    ModuleInfo info_{"mandelbrot", "The Mandelbrot family",
                     "The Mandelbrot set and its relatives. Zoom into an edge and it never runs out of detail."};
    std::vector<ParamSpec> params_ = settingsList();
    FieldCanvas canvas_[Frame::kSurfaces];
    Shaders shaders_[kFormulas];
    Constants constants_;
    // Deep zoom.
    Deep deep_[Frame::kSurfaces];
    uint64_t lastPathId_ = 0;
    PixelShader* deepShader_[2] = {};          // the square, and the higher powers
    bool onProcessor_[Frame::kSurfaces] = {};  // each picture, as last drawn, was worked out on the processor
    const ShaderLibrary* library_ = nullptr;
};

}  // namespace
}  // namespace uc::modules::mandelbrot

namespace uc::modules {

// The module's one entry point: register_ followed by the folder's name.
void register_mandelbrot(ModuleRegistry& registry) {
    registry.add(std::make_unique<mandelbrot::MandelbrotModule>());
}

}  // namespace uc::modules
