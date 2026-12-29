// Lyapunov fractals: a map of where the logistic map settles down and where it never does, when
// its number is not one number but two, taken in turn. Each point of the picture is a pair
// (a across, b up); its colour is the Lyapunov exponent of the run there (Exponent.h).
//
// It is a number for every pixel, so Kit's FieldCanvas does the drawing: field.hlsl works the
// number out, in double precision wherever the card has it.
#include "Exponent.h"

#include "kit/FieldCanvas.h"
#include "kit/Module.h"
#include "kit/Words.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace uc::modules::lyapunov {
namespace {

// Must match the Lyapunov buffer in field.hlsl.
struct Constants {
    uint32_t length = 2;
    uint32_t pattern = 2;
    int32_t warm = 0;
    int32_t goes = 0;
};

// The sequences offered by name, and the piece of the plane each opens on (its middle and height).
struct Offered {
    const char* label;
    const char* letters;
    View2D view;
};
// The usual piece: b from 2 to 4 and a little over, a from nearly 0 to a little past 4. (Below 2
// there is only order, and past 4 the runs fly away.)
const View2D kUsual{2.2, 3.0, 2.3};
const Offered kOffered[] = {
    {"AB", "AB", kUsual},
    {"AAB", "AAB", kUsual},
    {"AABB", "AABB", kUsual},
    {"AABAB", "AABAB", kUsual},
    {"AAAABBBB", "AAAABBBB", kUsual},
    {"ABBBBBBB", "ABBBBBBB", kUsual},
    {"BBBBBBAAAAAA (Zircon Zity)", "BBBBBBAAAAAA", {3.25, 2.95, 0.9}},
};
constexpr int kOfferedCount = static_cast<int>(sizeof(kOffered) / sizeof(kOffered[0]));
// The choice after the named ones: a sequence made up by "Another sequence". (A scene holds
// the choice's number, so a name added to the list above would turn every saved made-up
// sequence into it: a new name needs a way round that first.)
constexpr int kSurprise = kOfferedCount;

constexpr double kLeastGoes = 50.0, kMostGoes = 50000.0;
constexpr float kChaosShift = 0.36f;
constexpr double kFinestPixel = 1e-12;  // closer than this, a double has too few digits left to tell a from its neighbour

double within(double value, double lowest, double highest, double otherwise) {
    if (!(value == value)) return otherwise;  // not a number
    return value < lowest ? lowest : value > highest ? highest : value;
}

uint32_t mixed(uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}

int choiceOf(const Scene& scene) {
    return static_cast<int>(within(std::round(scene.param("sequence", 0.0)), 0.0, kSurprise, 0.0));
}

// The sequence a scene asks for.
Sequence sequenceOf(const Scene& scene) {
    const int choice = choiceOf(scene);
    Sequence sequence;
    if (choice < kOfferedCount) {
        sequenceFrom(kOffered[choice].letters, sequence);
        return sequence;
    }
    sequence = usable(static_cast<int>(within(scene.param("length", 2.0), 1.0, kLongest, 2.0)), scene.param("pattern", 2.0));
    return sequence;
}

// Whether a sequence is a shorter one said over (ABAB is AB; all one letter is that letter).
bool saidOver(const Sequence& sequence) {
    for (int shorter = 1; shorter < sequence.length; ++shorter) {
        if (sequence.length % shorter != 0) continue;
        bool same = true;
        for (int i = shorter; i < sequence.length && same; ++i)
            same = ((sequence.pattern >> i) & 1u) == ((sequence.pattern >> (i % shorter)) & 1u);
        if (same) return true;
    }
    return false;
}

// The sequence the n-th press of "Another sequence" gives: two to twelve letters, some of each,
// and not a shorter sequence said over.
Sequence surprise(int turn) {
    for (uint32_t tries = 0;; ++tries) {
        const uint32_t dice = mixed(static_cast<uint32_t>(turn) * 0x9e3779b9u + tries * 0x85ebca6bu + 1u);
        Sequence sequence;
        sequence.length = 2 + static_cast<int>(dice % 11u);
        sequence.pattern = (dice >> 8) & ((1u << sequence.length) - 1u);
        if (!saidOver(sequence)) return sequence;
    }
}

// How many goes are measured at every point: the scene's own setting or, when that is 0, chosen
// from the depth. The deeper the view, the finer the differences between neighbouring points,
// and the longer a run has to be for them to show.
int goesFor(const Scene& scene) {
    const double chosen = scene.param("goes", 0.0);
    if (chosen >= 1.0) return static_cast<int>(within(chosen, kLeastGoes, kMostGoes, 600.0));
    const double height = scene.view.height > 0.0 ? scene.view.height : kUsual.height;
    const double deeper = std::max(std::log2(kUsual.height / height), 0.0);
    return static_cast<int>(within(std::round(600.0 * (1.0 + 0.5 * deeper)), 600.0, 12000.0, 600.0));
}

// The goes a run is given first, to find where it settles: half as many again.
int warmFor(int goes) {
    return std::max(goes / 2, 100);
}

class LyapunovModule final : public Module {
public:
    LyapunovModule() { declareParams(); }

    const ModuleInfo& info() const override { return info_; }
    bool canBeLit() const override { return true; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        // Amber for order, shading to black; blue for chaos: the colours these pictures were first shown in.
        scene.colour.palette = "Deep blue to amber";
        scene.colour.offset = 0.6425;
        scene.view = openingView(scene);
        return scene;
    }

    const std::vector<ParamSpec>& params() const override { return params_; }

    View2D openingView(const Scene& scene) const override {
        const int choice = choiceOf(scene);
        return choice < kOfferedCount ? kOffered[choice].view : kUsual;
    }

    // The colours mean something (which side of 0 the exponent is): there are no bands to smooth.
    bool coloursInBands() const override { return false; }

    void tidy(Scene& scene) const override {
        Module::tidy(scene);
        // (A scene file's made-up sequence can be anything: keep it to one that is a sequence.)
        const Sequence made = usable(static_cast<int>(within(scene.param("length", 2.0), 1.0, kLongest, 2.0)), scene.param("pattern", 2.0));
        scene.params["length"] = made.length;
        scene.params["pattern"] = made.pattern;
    }

    // Two scenes are the same picture when their sequences are: the made-up sequence kept in the
    // scene does nothing while a named one is chosen.
    bool samePicture(const Scene& a, const Scene& b) const override { return sequenceOf(a) == sequenceOf(b); }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button != "surprise") return;
        const double turn = std::fmod(within(scene.param("turn", 0.0), 0.0, 1e9, 0.0) + 1.0, 1e9);
        const Sequence made = surprise(static_cast<int>(turn));
        scene.params["turn"] = turn;
        scene.params["sequence"] = kSurprise;
        scene.params["length"] = made.length;
        scene.params["pattern"] = made.pattern;
    }

    double effective(const Scene& scene, const std::string& setting) const override {
        if (setting == "goes") return goesFor(scene);
        return Module::effective(scene, setting);
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const std::string letters = lettersOf(sequenceOf(scene));
        readout.lines.push_back("Sequence " + letters + ": a across, b up.");
        const int goes = goesFor(scene);
        readout.lines.push_back(plainNumber(goes) + " goes measured at every point, after " + plainNumber(warmFor(goes)) + " to settle.");
        return readout;
    }

    double shortestView(RenderContext& context, const Scene& scene, int pictureHeight) const override {
        (void)scene;
        (void)context;  // (graphics without double precision leave the sums to the processor, which has it)
        return std::max(pictureHeight, 1) * kFinestPixel;
    }

    bool onProcessor(int surface) const override { return surface >= 0 && surface < Frame::kSurfaces && onProcessor_[surface]; }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        const FieldJob wanted = job(context, scene, frame.width, frame.height);
        onProcessor_[frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0] = static_cast<bool>(wanted.onProcessor);
        return canvas(frame.surface).render(context, wanted, frame);
    }

    // The same number as field.hlsl gives, on the processor.
    bool evaluate(const Scene& scene, double x, double y, double& value) const override {
        const int goes = goesFor(scene);
        value = fieldValue(exponentAt(sequenceOf(scene), x, y, warmFor(goes), goes));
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
            const char* file = "modules/lyapunov/field.hlsl";
            plain_ = context.shaders.pixel(file);
            fine_ = context.gpu.doubles() ? context.shaders.pixel(file, "main", {{"UC_DOUBLE", "1"}}) : nullptr;
            for (FieldCanvas& each : canvas_) each = FieldCanvas{};
        }
        const Sequence sequence = sequenceOf(scene);
        const int goes = goesFor(scene);
        constants_.length = static_cast<uint32_t>(sequence.length);
        constants_.pattern = sequence.pattern;
        constants_.warm = warmFor(goes);
        constants_.goes = goes;

        FieldJob job;
        job.view = scene.view;
        job.width = width;
        job.height = height;
        // Double precision at every depth, where the card has it. A view this shallow has digits
        // enough in single precision, but a chaotic run has not: a float can hold so few different
        // numbers that the run is soon going round a short loop of them, and its exponent is that
        // loop's, however long it is measured. (The double shader reads its point in doubles
        // whatever the depth: the canvas hands every shader both.)
        job.shader = fine_ ? fine_ : plain_;
        job.shaderDouble = fine_;
        // On graphics without double precision the processor does the sums, for the same reason:
        // the single-precision shader's picture is not this picture drawn less finely, but another.
        if (!fine_) {
            const int warm = warmFor(goes);
            job.onProcessor = [sequence, warm, goes](double a, double b) {
                return static_cast<float>(fieldValue(exponentAt(sequence, a, b, warm, goes)));
            };
        }
        job.constants = &constants_;
        job.constantsBytes = sizeof(constants_);
        uint64_t settings = 1469598103934665603ull;
        const unsigned char* bytes = reinterpret_cast<const unsigned char*>(&constants_);
        for (size_t i = 0; i < sizeof(constants_); ++i) settings = (settings ^ bytes[i]) * 1099511628211ull;
        job.settings = settings;
        job.costPerPixel = constants_.warm + constants_.goes;
        job.colour = scene.colour;
        // Order and chaos are the canvas's two groups. Each travels the palette as its exponent
        // gets further from 0, chaos starting a good third of the way round from where order does.
        job.colourGroupSize = static_cast<float>(kGroup);
        job.colourGroupShift = kChaosShift;
        job.colourDensity = 0.0136f;
        return job;
    }

    void declareParams() {
        {
            ParamSpec spec;
            spec.id = "sequence";
            spec.label = "Sequence";
            spec.help =
                "The order the two numbers take their turns in, over and over. AB: a, then b. AAB: a twice, then b. "
                "Each order gives a different picture.";
            spec.kind = ParamSpec::Kind::Choice;
            for (const Offered& offered : kOffered) spec.choices.push_back(offered.label);
            spec.choices.push_back("One made up");
            spec.lowest = 0.0;
            spec.highest = kSurprise;
            spec.resetsView = true;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "surprise";
            spec.label = "Another sequence";
            spec.help = "Makes a sequence up: two to twelve letters, in an order nobody chose.";
            spec.kind = ParamSpec::Kind::Button;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "goes";
            spec.label = "Goes measured";
            spec.help =
                "How many goes of the rule are measured at every point. More shows finer detail, takes longer, "
                "and makes the chaos less grainy. Automatic raises it as you zoom in.";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = kLeastGoes;
            spec.highest = kMostGoes;
            spec.start = 0.0;
            spec.logarithmic = true;
            spec.automatic = true;
            params_.push_back(spec);
        }
        // Kept in the scene with no control of their own: the made-up sequence, and how many times
        // "Another sequence" has been pressed (which is what makes each press give a new one).
        {
            ParamSpec spec;
            spec.id = "length";
            spec.label = "Letters in the made-up sequence";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = 1.0;
            spec.highest = kLongest;
            spec.start = 2.0;
            spec.hidden = true;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "pattern";
            spec.label = "Which letters of it are B";
            spec.kind = ParamSpec::Kind::Whole;
            spec.lowest = 0.0;
            spec.highest = 65535.0;
            spec.start = 2.0;
            spec.hidden = true;
            params_.push_back(spec);
        }
        {
            ParamSpec spec;
            spec.id = "turn";
            spec.label = "Sequences made up so far";
            spec.kind = ParamSpec::Kind::Whole;
            spec.highest = 1e9;
            spec.hidden = true;
            params_.push_back(spec);
        }
    }

    ModuleInfo info_{
        "lyapunov", "Lyapunov fractals",
        "The logistic map with two numbers taking turns. A map of every pair: where the rule settles down, and where it never does."};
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
}  // namespace uc::modules::lyapunov

namespace uc::modules {

void register_lyapunov(ModuleRegistry& registry) {
    registry.add(std::make_unique<lyapunov::LyapunovModule>());
}

}  // namespace uc::modules
