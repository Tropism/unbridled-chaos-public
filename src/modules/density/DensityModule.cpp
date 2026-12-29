// Attractors as pictures: a simple rule that takes each point of the plane to another, applied over
// and over. Where one point lands, time after time, is the attractor; the picture is a count of how
// often each pixel is landed in, built up like a long exposure.
//
// Maps.h has the rules (plain sums, tested on the processor), and step.hlsl is the same rules for the
// graphics card. Keeping a million points, moving them on, counting them into a picture and colouring
// the counts is Kit's CountCanvas; this file joins the two to the app.
#include "Maps.h"

#include "kit/CountCanvas.h"
#include "kit/Module.h"
#include "kit/Words.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace uc::modules::density {
namespace {

// Newly scattered points are moved on this many times before any is counted, to bring them on to the attractor.
const int kSettlingPasses = 80;
// A pixel is never narrower than this in the plane. The closer the view, the fewer of the points land
// in it: with pixels this small an evenly busy pixel is left about sixty points, and any finer would
// be a picture of specks.
const double kSmallestPixel = 1.0e-4;
// The opening view shows the whole attractor with this much room above and below it, and across no
// more than this share of the picture's width, which leaves the panels at the sides clear of it.
const double kRoom = 1.25;
const double kWidthUsed = 0.66;
const char* const kPrefixes[kMaps] = {"clifford", "dejong", "svensson", "dream"};

// Must match the Rule buffer in step.hlsl.
struct RuleConstants {
    float numbers[4];
    uint32_t map;
    uint32_t spare[3];
};

int mapOf(const Scene& scene) {
    const int map = static_cast<int>(scene.param("map", 0.0));
    return map >= 0 && map < kMaps ? map : 0;
}

std::string numberId(int map, int which) {
    return std::string(kPrefixes[map]) + static_cast<char>('A' + which);
}

// The map's four numbers, as the scene has them: kept in range whatever the scene says, and rounded to
// floats, since floats are what the graphics card is given.
Numbers numbersOf(const Scene& scene, int map) {
    const MapInfo& info = mapInfo(map);
    const double starts[4] = {info.a, info.b, info.c, info.d};
    double out[4];
    for (int i = 0; i < 4; ++i) {
        const double value = scene.param(numberId(map, i), starts[i]);
        out[i] = static_cast<float>(value >= -kWidestNumber ? (value <= kWidestNumber ? value : kWidestNumber) : -kWidestNumber);
    }
    return {out[0], out[1], out[2], out[3]};
}

bool same(const Numbers& p, const Numbers& q) {
    return p.a == q.a && p.b == q.b && p.c == q.c && p.d == q.d;
}

class DensityModule final : public Module {
public:
    DensityModule() { buildParams(); }

    const ModuleInfo& info() const override { return info_; }

    std::string note(const Scene& scene) const override {
        static const char* const kPages[kMaps] = {"clifford", "de-jong", "svensson", "fractal-dream"};
        return kPages[mapOf(scene)];
    }
    const std::vector<ParamSpec>& params() const override { return params_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.colour.palette = "Ember";
        scene.view = openingView(scene);
        return scene;
    }

    // The whole attractor, with a little room round it.
    View2D openingView(const Scene& scene) const override {
        const Measured& m = measured(mapOf(scene), numbersOf(scene, mapOf(scene)));
        const double wide = m.right - m.left, tall = m.top - m.bottom;
        if (!m.finite || !(wide >= 0.0) || !(tall >= 0.0)) return {0.0, 0.0, 5.0};
        // Fitted for a picture 16 wide and 9 tall; a picture of another shape keeps its width.
        const double height = std::max({tall * kRoom, wide * 9.0 / 16.0 / kWidthUsed, 0.25});
        return {(m.left + m.right) * 0.5, (m.bottom + m.top) * 0.5, height};
    }

    double shortestView(RenderContext&, const Scene&, int pictureHeight) const override {
        return std::max(pictureHeight, 1) * kSmallestPixel;
    }

    // A count of points is as smooth as a picture gets: nothing is gained by drawing it larger.
    bool smoothsItself() const override { return true; }
    bool coloursInBands() const override { return false; }

    // The same map with the same four numbers is the same picture.
    bool samePicture(const Scene& p, const Scene& q) const override {
        return mapOf(p) == mapOf(q) && same(numbersOf(p, mapOf(p)), numbersOf(q, mapOf(q)));
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button != "surprise") return;
        const int map = mapOf(scene);
        const double turn = std::fmod(std::max(scene.param("turn", 0.0), 0.0) + 1.0, 1e9);
        const Numbers found = randomNumbers(map, static_cast<int>(turn));
        scene.params["turn"] = turn;
        scene.params[numberId(map, 0)] = found.a;
        scene.params[numberId(map, 1)] = found.b;
        scene.params[numberId(map, 2)] = found.c;
        scene.params[numberId(map, 3)] = found.d;
    }

    Readout readout(const Scene&) const override {
        Readout readout;
        const CountCanvas& canvas = canvases_[0];
        if (canvas.points() > 0.0)
            readout.lines.push_back(plainNumber(canvas.points()) + (canvas.points() < canvas.wanted() ? " points so far." : " points."));
        return readout;
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        RuleConstants rule{};
        const CountJob job = jobFor(context, scene, rule);
        return canvases_[frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0].render(context, job, scene.view,
                                                                                                            scene.colour, frame);
    }

    // For the tests: how busy each pixel is, against an even spread of the points over the attractor's
    // box, once the picture is finished.
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field, int) override {
        RuleConstants rule{};
        const CountJob job = jobFor(context, scene, rule);
        return canvases_[Frame::kExportSurface].field(context, job, scene.view, width, height, field);
    }

private:
    // What following one point says about these numbers (how big the attractor is, above all). Kept
    // from one frame to the next, since a slider held still asks every frame.
    // (The last few are kept, not just the last: the window and a picture being saved may be of
    // different numbers, and ask turn and turn about.)
    const Measured& measured(int map, const Numbers& numbers) const {
        for (const Kept& kept : measured_)
            if (kept.map == map && same(kept.numbers, numbers)) return kept.measured;
        Kept& kept = measured_[nextMeasured_];
        nextMeasured_ = (nextMeasured_ + 1) % measured_.size();
        kept.measured = measure(map, numbers, 20000);
        kept.map = map;
        kept.numbers = numbers;
        return kept.measured;
    }

    // The area of the box the attractor fits in: what "spread evenly" is measured over.
    double boxArea(int map, const Numbers& numbers) const {
        const Measured& m = measured(map, numbers);
        if (!m.finite) return 16.0;
        return std::max(m.right - m.left, 0.05) * std::max(m.top - m.bottom, 0.05);
    }

    // The picture of a scene, as CountCanvas is asked for it. `rule` is filled in and must outlive the job.
    CountJob jobFor(RenderContext& context, const Scene& scene, RuleConstants& rule) {
        if (library_ != &context.shaders) {  // first use: fetch the shader
            library_ = &context.shaders;
            step_ = context.shaders.pixel("modules/density/step.hlsl");
        }
        const int map = mapOf(scene);
        const Numbers numbers = numbersOf(scene, map);
        rule.numbers[0] = static_cast<float>(numbers.a);
        rule.numbers[1] = static_cast<float>(numbers.b);
        rule.numbers[2] = static_cast<float>(numbers.c);
        rule.numbers[3] = static_cast<float>(numbers.d);
        rule.map = static_cast<uint32_t>(map);
        const Measured& m = measured(map, numbers);
        CountJob job;
        job.step = step_;
        job.rule = &rule;
        job.ruleBytes = sizeof(rule);
        job.settlingPasses = kSettlingPasses;
        job.boxArea = boxArea(map, numbers);
        // (How far a point has just jumped is its third number: the longest jump there could be counts as 1.)
        job.tagUnit = std::max(std::hypot(m.right - m.left, m.top - m.bottom), 0.05);
        job.brightness = scene.param("brightness", 1.0);
        job.colourByTag = scene.param("colourBy", 0.0) >= 0.5;
        return job;
    }

    void buildParams() {
        ParamSpec map;
        map.id = "map";
        map.label = "Map";
        map.help = "Which rule the point is moved by. Each takes where the point is and gives where it goes next.";
        map.kind = ParamSpec::Kind::Choice;
        for (int i = 0; i < kMaps; ++i) map.choices.push_back(mapInfo(i).name);
        map.highest = kMaps - 1;
        map.resetsView = true;
        params_.push_back(map);

        static const char* const kLetters[4] = {"a", "b", "c", "d"};
        for (int i = 0; i < kMaps; ++i) {
            const MapInfo& info = mapInfo(i);
            const double starts[4] = {info.a, info.b, info.c, info.d};
            for (int n = 0; n < 4; ++n) {
                ParamSpec number;
                number.id = numberId(i, n);
                number.label = kLetters[n];
                number.help = std::string("One of the four numbers in the rule: ") + info.formula +
                              ". A small change can give quite another picture; many values give only a few dots.";
                number.lowest = -kWidestNumber;
                number.highest = kWidestNumber;
                number.start = starts[n];
                number.showWith = "map";
                number.showWithValue = i;
                params_.push_back(number);
            }
        }

        ParamSpec surprise;
        surprise.id = "surprise";
        surprise.label = "Surprise me";
        surprise.help = "Picks four numbers at random, keeps trying until they give a picture worth looking at, and fits the view to it.";
        surprise.kind = ParamSpec::Kind::Button;
        params_.push_back(surprise);

        ParamSpec brightness;
        brightness.id = "brightness";
        brightness.label = "Brightness";
        brightness.help = "How bright the places are that the point seldom visits. The busiest are bright whatever this is.";
        brightness.lowest = 0.1;
        brightness.highest = 10.0;
        brightness.start = 1.0;
        brightness.logarithmic = true;
        params_.push_back(brightness);

        ParamSpec colourBy;
        colourBy.id = "colourBy";
        colourBy.label = "Colour by";
        colourBy.help =
            "What the colours show. How often: the palette runs from the places seldom visited to the busiest. How far it jumps: "
            "each place is coloured by how far the point had just come to get there, and is as bright as it is busy.";
        colourBy.kind = ParamSpec::Kind::Choice;
        colourBy.choices = {"How often", "How far it jumps"};
        colourBy.highest = 1.0;
        params_.push_back(colourBy);

        // Kept in the scene with no control of its own: how many times Surprise me has been pressed,
        // which is what makes each press give different numbers.
        ParamSpec turn;
        turn.id = "turn";
        turn.label = "Surprises so far";
        turn.kind = ParamSpec::Kind::Whole;
        turn.highest = 1e9;
        turn.hidden = true;
        params_.push_back(turn);
    }

    ModuleInfo info_{"density", "Attractor pictures",
                     "One point, moved by a simple rule millions of times. The picture is where it has been: brighter, the more often."};
    std::vector<ParamSpec> params_;

    struct Kept {
        int map = -1;
        Numbers numbers;
        Measured measured;
    };
    mutable std::array<Kept, 4> measured_;
    mutable size_t nextMeasured_ = 0;

    CountCanvas canvases_[Frame::kSurfaces];
    const ShaderLibrary* library_ = nullptr;
    PixelShader* step_ = nullptr;
};

}  // namespace
}  // namespace uc::modules::density

namespace uc::modules {

void register_density(ModuleRegistry& registry) {
    registry.add(std::make_unique<density::DensityModule>());
}

}  // namespace uc::modules
