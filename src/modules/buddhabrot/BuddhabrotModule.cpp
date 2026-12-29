// The Buddhabrot: the Mandelbrot set's rule, drawn another way. A number c is picked at random and
// its run followed (z squared plus c, from c). If the run flies away, every place it visited on
// the way is lit a little. Millions of runs later the picture is where they have been.
//
// Orbits.h has the sums (plain, tested on the processor), and step.hlsl is the same for the
// graphics card. Keeping a million points, moving them on, counting them into a picture and
// colouring the counts is Kit's CountCanvas; this file joins the two to the app.
#include "Orbits.h"

#include "kit/CountCanvas.h"
#include "kit/Module.h"
#include "kit/Words.h"

#include <algorithm>
#include <cmath>

namespace uc::modules::buddhabrot {
namespace {

// The points are given this many goes to find their first runs before anything is counted. Few:
// they are all done in one frame, and where only long runs are wanted a go is a good deal of
// work. (Each point starts its first run part of the way along, whenever it finds it, so the
// count is a fair one from the first: step.hlsl says why. More goes here would only have more
// of the points lit when the picture first shows.)
const int kFirstGoes = 4;
// About how many goes of the rule a point may spend on finding its next run, each go.
const int kBudget = 256;
// How many points a picture takes goes by this (CountCanvas calls it the box's area: a pixel gets
// 150 points, were they spread evenly over it). The runs' places are spread far more thinly than a
// strange attractor's points, so it is several times the area the picture covers.
const double kBoxArea = 60.0;
// The whole of it, with the set's long axis lying down and standing up. (For a picture 16 by 9.)
const View2D kLyingDown{-0.4, 0.0, 3.2};
const View2D kStandingUp{0.0, 0.35, 3.7};

// Must match the Rule buffer in step.hlsl.
struct RuleConstants {
    uint32_t longest;
    uint32_t shortest;
    uint32_t stays;
    uint32_t upright;
    uint32_t budget;
    uint32_t spare[3];
};

double within(double value, double lowest, double highest, double otherwise) {
    if (!(value == value)) return otherwise;  // not a number
    return value < lowest ? lowest : value > highest ? highest : value;
}

bool staysOf(const Scene& scene) {
    return scene.param("runs", 0.0) >= 0.5;
}
bool uprightOf(const Scene& scene) {
    return scene.param("upright", 1.0) >= 0.5;
}
int longestOf(const Scene& scene) {
    return static_cast<int>(within(std::round(scene.param("longest", 1000.0)), 10.0, kLongest, 1000.0));
}
int shortestOf(const Scene& scene) {
    const double longest = longestOf(scene);
    return static_cast<int>(within(std::round(scene.param("shortest", 20.0)), 1.0, longest, std::min(20.0, longest)));
}

class BuddhabrotModule final : public Module {
public:
    BuddhabrotModule() { buildParams(); }

    const ModuleInfo& info() const override { return info_; }
    std::string note(const Scene& scene) const override { return staysOf(scene) ? "anti-buddhabrot" : "buddhabrot"; }
    const std::vector<ParamSpec>& params() const override { return params_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.colour.palette = "Glacier";
        scene.view = openingView(scene);
        return scene;
    }

    View2D openingView(const Scene& scene) const override { return uprightOf(scene) ? kStandingUp : kLyingDown; }

    // Closer than this too few of the runs' places land in the picture for it to be more than specks.
    double shortestView(RenderContext&, const Scene&, int pictureHeight) const override {
        return std::max(pictureHeight, 1) * CountCanvas::smallestPixel(4.0);
    }

    // A count of points is as smooth as a picture gets: nothing is gained by drawing it larger.
    bool smoothsItself() const override { return true; }
    bool coloursInBands() const override { return false; }

    // Turned or not, the view means something else: otherwise one view serves every setting.
    bool samePicture(const Scene& p, const Scene& q) const override { return uprightOf(p) == uprightOf(q); }

    void tidy(Scene& scene) const override {
        Module::tidy(scene);
        // No run can be asked to be shorter than the shortest and longer than the longest.
        scene.params["longest"] = longestOf(scene);
        scene.params["shortest"] = shortestOf(scene);
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        if (staysOf(scene))
            readout.lines.push_back("Runs that have not flown away after " + plainNumber(longestOf(scene)) + " goes, followed that far.");
        else if (shortestOf(scene) > 1)
            readout.lines.push_back("Runs that fly away after " + plainNumber(shortestOf(scene)) + " to " + plainNumber(longestOf(scene)) +
                                    " goes.");
        else
            readout.lines.push_back("Runs that fly away within " + plainNumber(longestOf(scene)) + " goes.");
        const CountCanvas& canvas = canvases_[0];
        if (canvas.points() > 0.0)
            readout.lines.push_back(plainNumber(canvas.points()) + (canvas.points() < canvas.wanted() ? " goes so far." : " goes."));
        return readout;
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        RuleConstants rule{};
        const CountJob job = jobFor(context, scene, rule);
        return canvases_[frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0].render(context, job, scene.view,
                                                                                                            scene.colour, frame);
    }

    // For the tests: how busy each pixel is, once the picture is finished.
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field, int) override {
        RuleConstants rule{};
        const CountJob job = jobFor(context, scene, rule);
        return canvases_[Frame::kExportSurface].field(context, job, scene.view, width, height, field);
    }

private:
    // The picture of a scene, as CountCanvas is asked for it. `rule` is filled in and must outlive the job.
    CountJob jobFor(RenderContext& context, const Scene& scene, RuleConstants& rule) {
        if (library_ != &context.shaders) {  // first use: fetch the shader
            library_ = &context.shaders;
            step_ = context.shaders.pixel("modules/buddhabrot/step.hlsl");
        }
        rule.longest = static_cast<uint32_t>(longestOf(scene));
        rule.shortest = static_cast<uint32_t>(shortestOf(scene));
        rule.stays = staysOf(scene) ? 1u : 0u;
        rule.upright = uprightOf(scene) ? 1u : 0u;
        rule.budget = kBudget;
        CountJob job;
        job.step = step_;
        job.rule = &rule;
        job.ruleBytes = sizeof(rule);
        job.settlingPasses = kFirstGoes;
        job.boxArea = kBoxArea;
        // (A place's third number is how many places its run has. The colours go by its logarithm,
        // from the shortest run shown to the longest there could be: most runs are short.)
        job.tagUnit = rule.longest;
        job.tagLowest = rule.shortest;
        job.brightness = within(scene.param("brightness", 1.0), 0.05, 200.0, 1.0);
        // (The runs that stay are all as long as each other: there is nothing to colour by.)
        job.colourByTag = !staysOf(scene) && scene.param("colourBy", 0.0) >= 0.5;
        return job;
    }

    void buildParams() {
        {
            ParamSpec spec;
            spec.id = "runs";
            spec.label = "Runs shown";
            spec.help =
                "Which runs are lit. Those that fly away: the Buddhabrot. Those that stay: the runs that never leave, which is the "
                "inside of the Mandelbrot set seen the same way.";
            spec.kind = ParamSpec::Kind::Choice;
            spec.choices = {"Those that fly away", "Those that stay"};
            spec.highest = 1.0;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "longest";
            spec.label = "Longest run";
            spec.help =
                "How many goes a run is given to fly away. A run that has not by then counts as staying. More shows the long, "
                "looping runs that pass close to the Mandelbrot set's edge: finer, fainter threads.";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = 10.0;
            spec.highest = kLongest;
            spec.start = 1000.0;
            spec.logarithmic = true;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "shortest";
            spec.label = "Shortest run";
            spec.help =
                "Runs that fly away sooner than this are left out. Most runs are short, and their glow fills the picture: raise this "
                "to see only the long ones. (It takes longer: such runs are hard to find.)";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = 1.0;
            spec.highest = 2000.0;
            spec.start = 20.0;
            spec.logarithmic = true;
            spec.showWith = "runs";
            spec.showWithValue = 0.0;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "brightness";
            spec.label = "Brightness";
            spec.help = "How bright the places are that the runs seldom visit. The busiest are bright whatever this is.";
            spec.lowest = 0.1;
            spec.highest = 10.0;
            spec.start = 1.0;
            spec.logarithmic = true;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "colourBy";
            spec.label = "Colour by";
            spec.help =
                "What the colours show. How often: the palette runs from the places seldom visited to the busiest. How long the runs "
                "are: each place is coloured by how long the runs that pass through it last, and is as bright as it is busy.";
            spec.kind = ParamSpec::Kind::Choice;
            spec.choices = {"How often", "How long the runs are"};
            spec.highest = 1.0;
            spec.showWith = "runs";
            spec.showWithValue = 0.0;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "upright";
            spec.label = "Turned upright";
            spec.help = "Turns the picture a quarter, so that the figure sits upright. Off: the same way round as the Mandelbrot set.";
            spec.kind = ParamSpec::Kind::Toggle;
            spec.start = 1.0;
            spec.resetsView = true;
            params_.push_back(spec);
        }
    }

    ModuleInfo info_{"buddhabrot", "The Buddhabrot",
                     "The Mandelbrot set's rule, drawn another way: not which runs fly away, but where they go on the way."};
    std::vector<ParamSpec> params_;
    CountCanvas canvases_[Frame::kSurfaces];
    const ShaderLibrary* library_ = nullptr;
    PixelShader* step_ = nullptr;
};

}  // namespace
}  // namespace uc::modules::buddhabrot

namespace uc::modules {

void register_buddhabrot(ModuleRegistry& registry) {
    registry.add(std::make_unique<buddhabrot::BuddhabrotModule>());
}

}  // namespace uc::modules
