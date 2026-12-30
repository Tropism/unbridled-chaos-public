// The Mandelbulb: the Mandelbrot set's rule tried on points of space (Daniel White and Paul
// Nylander, 2009). A solid thing, turned with the mouse. The sums are in Bulb.h; bulb.hlsl follows
// every pixel's line of sight to the bulb and says what is found there, and colour.hlsl turns that
// into colours from the palette.
//
// The module draws for itself, in two steps, so that a change of colours shows at once from what
// is already worked out. A still picture is drawn several times over, each a fraction of a pixel
// off, and the average shown: that smooths its edges.
//
// What the view circles is the middle of the bulb to begin with. A button moves it to whatever is
// in the middle of the picture, so that the surface can be gone down to and looked round; where
// it is, is kept in the scene (hidden settings).
#include "Bulb.h"

#include "kit/Module.h"
#include "kit/Orbit.h"
#include "kit/Palette.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

namespace uc::modules::mandelbulb {
namespace {

const int kPaletteWidth = 1024;
const int kSamples = 8;          // a still picture is the average of this many
const int kRestlessSamples = 2;  // and one that changes at every call, of this many
const float kJitter[kSamples][2] = {{0.0f, 0.0f},       {0.0f, -0.167f},  {-0.25f, 0.167f},   {0.25f, -0.389f},
                                    {-0.375f, -0.056f}, {0.125f, 0.278f}, {-0.125f, -0.278f}, {0.375f, 0.389f}};
const double kNominalHeight = 1080.0;  // the picture height assumed where none is known
const double kOpeningTurn = -62.0, kOpeningTilt = 24.0;
// The closest view: one pixel spans this much at the range of what is circled. Closer than that
// and single precision, which the card works in, cannot tell the surface's bumps apart.
const double kClosestSpan = 3e-6;
// A view that circles a place on the surface is swung this far to either side when left to
// itself, not taken all the way round: round the back of it is the inside of the bulb.
const double kSwing = 14.0;

// Must match the Bulb buffer in bulb.hlsl.
struct BulbConstants {
    float eye[3];
    float scaleX;
    float right[3];
    float scaleY;
    float up[3];
    float offsetX;
    float forward[3];
    float offsetY;
    float frameSize[2];
    float jitter[2];
    float light[3];
    float pixelAngle;
    float power;
    float bound;
    uint32_t most;
    uint32_t shadows;
    uint32_t colourBy;
    float nearRange;
    float spare[2];
};
static_assert(sizeof(BulbConstants) == 8 * 16, "must match the Bulb buffer in bulb.hlsl");

// Must match the Colour buffer in colour.hlsl.
struct ColourConstants {
    float offset, stretch, samples, cropTop;
    float backTop[3];
    float cropHeight;
    float backBottom[3];
    float spare;
    float frameSize[2];
    float spare2[2];
};
static_assert(sizeof(ColourConstants) == 4 * 16, "must match the Colour buffer in colour.hlsl");

// Everything about one picture that bulb.hlsl needs.
struct Shot {
    BulbConstants constants{};
    int goes = 0;     // as drawn
    std::string key;  // differs whenever what is seen would
};

double within(double value, double lowest, double highest) {
    // (Anything not a number comes out lowest.)
    return value >= lowest ? (value <= highest ? value : highest) : lowest;
}

double powerOf(const Scene& scene) {
    return within(scene.param("power", 8.0), kLeastPower, kMostPower);
}
// What the view circles.
Vec targetOf(const Scene& scene) {
    return {within(scene.param("tx", 0.0), -3.0, 3.0), within(scene.param("ty", 0.0), -3.0, 3.0),
            within(scene.param("tz", 0.0), -3.0, 3.0)};
}
bool circlesMiddle(const Scene& scene) {
    return length(targetOf(scene)) < 1e-9;
}
double heightOf(const Scene& scene) {
    return within(scene.view.height, 1e-9, 1e6);
}
// The goes a picture of the scene gets, in a picture `pictureHeight` pixels tall.
int goesOf(const Scene& scene, double pictureHeight) {
    const int asked = static_cast<int>(within(std::round(scene.param("goes", 0.0)), 0.0, kMostGoes));
    if (asked > 0) return std::max(asked, kFewestGoes);
    return goesFor(heightOf(scene) / std::max(pictureHeight, 1.0), powerOf(scene));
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

class MandelbulbModule final : public Module {
public:
    MandelbulbModule() { declareParams(); }

    const ModuleInfo& info() const override { return info_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.view = openingView(scene);
        scene.colour.palette = "Ember";
        scene.colour.offset = 0.35;
        scene.colour.stretch = 0.5;
        return scene;
    }

    const std::vector<ParamSpec>& params() const override { return params_; }

    ViewKind viewKind(const Scene&) const override { return ViewKind::Orbit; }
    bool coloursInBands() const override { return false; }

    // The whole bulb (the low powers' are bigger), from a little above.
    View2D openingView(const Scene& scene) const override { return {kOpeningTurn, kOpeningTilt, wholeView(powerOf(scene))}; }

    // After a button has moved what the view circles: the view that shows the same thing from
    // where the camera already was, which the button worked out and left in the scene.
    View2D firstView(const Scene& scene) const override {
        return {scene.param("firstX", kOpeningTurn), scene.param("firstY", kOpeningTilt),
                within(scene.param("firstH", wholeView(powerOf(scene))), 1e-9, 1e6)};
    }

    double shortestView(RenderContext&, const Scene&, int pictureHeight) const override {
        return kClosestSpan * std::max(pictureHeight, 1);
    }

    double ambientSwing(const Scene& scene) const override { return circlesMiddle(scene) ? 0.0 : kSwing; }

    double effective(const Scene& scene, const std::string& setting) const override {
        if (setting != "goes" || scene.param("goes", 0.0) != 0.0) return scene.param(setting, 0.0);
        return lastGoes_ > 0 ? lastGoes_ : goesOf(scene, kNominalHeight);
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button == "whole") {
            // Back to circling the middle, from the side the camera is on.
            scene.params["tx"] = scene.params["ty"] = scene.params["tz"] = 0.0;
            scene.params["firstX"] = scene.view.x;
            scene.params["firstY"] = scene.view.y;
            scene.params["firstH"] = wholeView(powerOf(scene));
            return;
        }
        if (button == "circle") circle(scene, 0.0, 0.0, 16.0 / 9.0);
    }

    // The view can glide between two scenes of the one bulb seen about the one place: the light,
    // the shadows and what the colours go by change the look of the picture, not what it is of.
    bool samePicture(const Scene& a, const Scene& b) const override {
        const Vec ta = targetOf(a), tb = targetOf(b);
        return a.module == b.module && powerOf(a) == powerOf(b) && ta.x == tb.x && ta.y == tb.y && ta.z == tb.z;
    }

    // A click on the bulb: the view turns about the place clicked.
    bool clicked(Scene& scene, const Click& click) const override { return circle(scene, click.x, click.y, click.aspect); }

    // Makes what is seen at (x, y) of the picture (-1 to 1 each way, the middle 0) the place the
    // view circles: the first of the bulb along that line of sight. The camera stays where it is
    // and turns to face the place, so the view is as tall as the place is far off. False, and
    // nothing changed, if there is no bulb there or the camera is inside it.
    bool circle(Scene& scene, double x, double y, double aspect) const {
        const Vec target = targetOf(scene);
        const OrbitLens lens = orbitLens({scene.view.x, scene.view.y, heightOf(scene)}, {target.x, target.y, target.z}, aspect);
        const double across = x / lens.scaleX, upward = y / lens.scaleY;
        // (The camera's place and its own line of sight in double precision: the lens keeps the
        // card's single precision, which is too coarse to stand still on at the closest views.)
        const Vec inward = outward(scene.view.x, scene.view.y) * -1.0;
        const Vec eye = target - inward * rangeOf(heightOf(scene));
        const Vec direction =
            unit({inward.x + lens.right[0] * across + lens.up[0] * upward, inward.y + lens.right[1] * across + lens.up[1] * upward,
                  inward.z + lens.right[2] * across + lens.up[2] * upward});
        const Hit hit = march(eye, direction, powerOf(scene), goesOf(scene, kNominalHeight), pixelAngleOf(kNominalHeight));
        if (!hit.hit || hit.within || !(hit.range > 0.0)) return false;
        double turn = scene.view.x, tilt = scene.view.y;
        if (x != 0.0 || y != 0.0) {
            // The turn and tilt that look at the place from where the camera is.
            const Vec out = unit(eye - hit.at);
            tilt = std::asin(std::min(std::max(out.z, -1.0), 1.0)) * 180.0 / kPi;
            tilt = std::min(std::max(tilt, -kSteepestTilt), kSteepestTilt);
            turn = std::atan2(out.y, out.x) * 180.0 / kPi;
            turn += 360.0 * std::round((scene.view.x - turn) / 360.0);  // (the same way round as before)
        }
        scene.params["tx"] = hit.at.x;
        scene.params["ty"] = hit.at.y;
        scene.params["tz"] = hit.at.z;
        scene.params["firstX"] = turn;
        scene.params["firstY"] = tilt;
        scene.params["firstH"] = viewAtRange(hit.range);
        return true;
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        char line[200];
        const double power = powerOf(scene);
        const int goes = static_cast<int>(effective(scene, "goes"));
        std::snprintf(line, sizeof(line), "Power %.3g, %d goes a point%s.", power, goes,
                      scene.param("goes", 0.0) == 0.0 ? " (chosen for this view)" : "");
        readout.lines.push_back(line);
        const Vec target = targetOf(scene);
        if (circlesMiddle(scene)) {
            readout.lines.push_back("Circling the middle of the bulb.");
        } else {
            std::snprintf(line, sizeof(line), "Circling a place on the bulb, at (%.4g, %.4g, %.4g).", target.x, target.y, target.z);
            readout.lines.push_back(line);
        }
        const Vec eye = target + outward(scene.view.x, scene.view.y) * rangeOf(heightOf(scene));
        if (length(eye) < reach(power) + kMargin && fateOf(eye, power, goes).stays)
            readout.lines.push_back("The camera is inside the bulb: turn back, or move away.");
        return readout;
    }

    // What bulb.hlsl makes of the scene, one number a pixel: how far along the pixel's line of
    // sight the bulb is reached (Hit::range in Bulb.h), -1000 where it is not, and 0 where the
    // camera is inside it.
    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        if (coarseness != 1 || width <= 0 || height <= 0 || !ready(context)) return false;
        Frame frame;
        frame.width = width;
        frame.height = height;
        const Shot shot = shotFor(scene, frame);
        Texture seen = context.gpu.createTexture(width, height, DXGI_FORMAT_R32G32B32A32_FLOAT);
        double heaviestRow = 0.0;
        if (!seen || !see(context, shot, 0, seen, true, heaviestRow)) return false;
        std::vector<uint8_t> bytes;
        if (!context.gpu.read(seen, bytes)) return false;
        field.resize(static_cast<size_t>(width) * height);
        for (size_t i = 0; i < field.size(); ++i) std::memcpy(&field[i], bytes.data() + i * 16, sizeof(float));
        return true;
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        if (!frame.target || frame.width <= 0 || frame.height <= 0 || !ready(context)) return Drawn::Failed;
        Gpu& gpu = context.gpu;
        Canvas& canvas = canvases_[frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0];
        if (!canvas.seen || canvas.seen.width != frame.width || canvas.seen.height != frame.height) {
            canvas.seen = gpu.createTexture(frame.width, frame.height, DXGI_FORMAT_R32G32B32A32_FLOAT);
            canvas.added = gpu.createTexture(frame.width, frame.height, DXGI_FORMAT_R16G16B16A16_FLOAT);
            canvas.key.clear();
            canvas.heaviestRow = 0.0;
            if (!canvas.seen || !canvas.added) return Drawn::Failed;
        }
        const std::string paletteKeyNow = paletteKey(scene.colour);
        if (!palette_ || paletteName_ != paletteKeyNow) {
            palette_ = gpu.createTexture(kPaletteWidth, 1, paletteFor(scene.colour).row(kPaletteWidth));
            paletteName_ = paletteKeyNow;
            if (!palette_) return Drawn::Failed;
        }

        const Shot shot = shotFor(scene, frame);
        if (frame.surface == 0) lastGoes_ = shot.goes;
        // While the view moves one sample is all there is time for; the rest follow once it stops.
        const bool quick = frame.moving && !frame.sharpOnly;
        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        const std::string key = shot.key + (quick ? "moving" : "still");
        const std::string colourKey = paletteKeyNow + numbers({offset, colour.stretch});
        // A picture that is different at every call (ambient mode turning it, the colours cycling)
        // would never get past its first sample: it is given two at each call and called finished.
        // (Only then: the shell goes on calling while those last, and once more when they stop,
        // which is when the rest of the samples follow. A slider being dragged is not such a case:
        // called finished, its last picture would be left at two.)
        const bool changed = canvas.key != key || canvas.colourKey != colourKey;
        const bool restless = changed && canvas.changed && !quick && !frame.sharpOnly && (frame.unhurried || scene.colour.cycle != 0.0);
        canvas.changed = changed && !quick;
        const int wanted = quick ? 1 : restless ? kRestlessSamples : kSamples;
        if (canvas.key != key) {
            canvas.key = key;
            canvas.samples = 0;
            canvas.holds = -1;
            canvas.start = 0;
        }
        if (canvas.colourKey != colourKey) {
            // New colours start from the sample that is in hand, so they show at once.
            canvas.colourKey = colourKey;
            canvas.samples = 0;
            canvas.start = canvas.holds >= 0 ? canvas.holds : 0;
        }

        ColourConstants colours{};
        colours.offset = static_cast<float>(offset - std::floor(offset));
        colours.stretch = static_cast<float>(colour.stretch);
        const float top[3] = {0.0012f, 0.0016f, 0.0035f}, bottom[3] = {0.0065f, 0.0085f, 0.0150f};
        for (int i = 0; i < 3; ++i) {
            colours.backTop[i] = top[i];
            colours.backBottom[i] = bottom[i];
        }
        colours.cropTop = static_cast<float>(frame.crop.top);
        colours.cropHeight = static_cast<float>(frame.crop.height);
        colours.frameSize[0] = static_cast<float>(frame.width);
        colours.frameSize[1] = static_cast<float>(frame.height);

        ID3D11DeviceContext* device = gpu.context();
        ID3D11Buffer* buffer = colourConstants_.Get();
        ID3D11SamplerState* sampler = gpu.linearWrapSampler();
        ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
        // A picture going to a file is finished in one go; one on screen a sample a frame.
        do {
            if (canvas.samples >= wanted) break;
            const int sample = (canvas.start + canvas.samples) % kSamples;
            if (canvas.holds != sample) {
                if (!see(context, shot, sample, canvas.seen, false, canvas.heaviestRow)) return Drawn::Failed;
                canvas.holds = sample;
            }
            if (canvas.samples == 0) {
                const float nothing[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                device->ClearRenderTargetView(canvas.added.target.Get(), nothing);
            }
            gpu.setConstants(colourConstants_.Get(), &colours, sizeof(colours));
            device->PSSetConstantBuffers(0, 1, &buffer);
            ID3D11ShaderResourceView* inputs[2] = {canvas.seen.resource.Get(), palette_.resource.Get()};
            device->PSSetShaderResources(0, 2, inputs);
            device->PSSetSamplers(0, 1, &sampler);
            gpu.drawAdded(canvas.added.target.Get(), frame.width, frame.height, whole_->shader.Get(), add_->shader.Get(), 3);
            device->PSSetShaderResources(0, 2, none);
            ++canvas.samples;
        } while (frame.sharpOnly || (restless && canvas.samples < wanted));

        colours.samples = static_cast<float>(canvas.samples);
        gpu.setConstants(colourConstants_.Get(), &colours, sizeof(colours));
        device->PSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* sum = canvas.added.resource.Get();
        device->PSSetShaderResources(0, 1, &sum);
        gpu.drawRect(frame.target, {0, 0, frame.width, frame.height}, show_->shader.Get());
        device->PSSetShaderResources(0, 2, none);
        // Wait for the card, so that the time this took is known to whoever is counting (the shell
        // draws more roughly while the view moves if frames take too long).
        gpu.finish();
        if (gpu.lost()) return Drawn::Failed;
        return canvas.samples >= wanted ? Drawn::Finished : Drawn::Unfinished;
    }

private:
    struct Canvas {
        Texture seen;   // what bulb.hlsl made of the latest sample
        Texture added;  // the samples' colours, added up
        std::string key, colourKey;
        int samples = 0;           // how many are added up
        int holds = -1;            // which sample `seen` is of
        int start = 0;             // which sample the adding up began with
        bool changed = false;      // the last call was for a different picture from the one before it
        double heaviestRow = 0.0;  // the most seconds a row of `seen` took the graphics (Gpu::drawRectInBands)
    };

    Shot shotFor(const Scene& scene, const Frame& frame) const {
        Shot shot;
        const double wholeWidth = frame.width / frame.crop.width, wholeHeight = frame.height / frame.crop.height;
        const double power = powerOf(scene);
        shot.goes = goesOf(scene, wholeHeight);
        View2D from = scene.view;
        from.height = heightOf(scene);
        const Vec target = targetOf(scene);
        const OrbitLens lens = orbitLens(from, {target.x, target.y, target.z}, wholeWidth / wholeHeight, frame.crop);
        BulbConstants& c = shot.constants;
        for (int i = 0; i < 3; ++i) {
            c.eye[i] = lens.eye[i];
            c.right[i] = lens.right[i];
            c.up[i] = lens.up[i];
            c.forward[i] = lens.forward[i];
        }
        c.scaleX = lens.scaleX;
        c.scaleY = lens.scaleY;
        c.offsetX = lens.offsetX;
        c.offsetY = lens.offsetY;
        c.frameSize[0] = static_cast<float>(frame.width);
        c.frameSize[1] = static_cast<float>(frame.height);
        c.pixelAngle = static_cast<float>(pixelAngleOf(wholeHeight));
        // The lamp is carried with the camera: so far round the line of sight, so far off it.
        const double round = within(scene.param("lightRound", 135.0), 0.0, 360.0) * kPi / 180.0;
        const double off = within(scene.param("lightTilt", 50.0), 0.0, 90.0) * kPi / 180.0;
        for (int i = 0; i < 3; ++i)
            c.light[i] = static_cast<float>(-lens.forward[i] * std::cos(off) +
                                            (lens.right[i] * std::cos(round) + lens.up[i] * std::sin(round)) * std::sin(off));
        c.power = static_cast<float>(power);
        c.bound = static_cast<float>(reach(power) + kMargin);
        c.most = static_cast<uint32_t>(shot.goes);
        c.shadows = scene.param("shadows", 1.0) >= 0.5 ? 1U : 0U;
        c.colourBy = scene.param("colourBy", 0.0) >= 0.5 ? 1U : 0U;
        c.nearRange = static_cast<float>(rangeOf(from.height));
        shot.key = numbers({power, static_cast<double>(shot.goes), target.x, target.y, target.z, scene.view.x, scene.view.y, from.height,
                            scene.param("lightRound", 135.0), scene.param("lightTilt", 50.0), static_cast<double>(c.shadows),
                            static_cast<double>(c.colourBy), static_cast<double>(frame.width), static_cast<double>(frame.height),
                            frame.crop.left, frame.crop.top, frame.crop.width, frame.crop.height});
        return shot;
    }

    bool ready(RenderContext& context) {
        if (library_ != &context.shaders) {
            library_ = &context.shaders;
            see_ = context.shaders.pixel("modules/mandelbulb/bulb.hlsl", "seePixel");
            seeField_ = context.shaders.pixel("modules/mandelbulb/bulb.hlsl", "seePixel", {{"FIELD", "1"}});
            whole_ = context.shaders.vertex("modules/mandelbulb/colour.hlsl", "wholeVertex");
            add_ = context.shaders.pixel("modules/mandelbulb/colour.hlsl", "addPixel");
            show_ = context.shaders.pixel("modules/mandelbulb/colour.hlsl", "showPixel");
            bulbConstants_ = context.gpu.createConstants(sizeof(BulbConstants));
            colourConstants_ = context.gpu.createConstants(sizeof(ColourConstants));
            for (Canvas& canvas : canvases_) canvas = Canvas{};
            palette_ = Texture{};
        }
        return see_->ok() && seeField_->ok() && whole_->ok() && add_->ok() && show_->ok() && bulbConstants_ && colourConstants_;
    }

    // Runs bulb.hlsl for one sample of the picture, into `seen`.
    bool see(RenderContext& context, const Shot& shot, int sampleIndex, const Texture& seen, bool field, double& heaviestRow) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        BulbConstants constants = shot.constants;
        constants.jitter[0] = kJitter[sampleIndex % kSamples][0];
        constants.jitter[1] = kJitter[sampleIndex % kSamples][1];
        gpu.setConstants(bulbConstants_.Get(), &constants, sizeof(constants));
        ID3D11Buffer* buffer = bulbConstants_.Get();
        device->PSSetConstantBuffers(0, 1, &buffer);
        // (In bands, each waited for: a line of sight is heavy, and how heavy goes by the place.)
        gpu.drawRectInBands(seen.target.Get(), {0, 0, seen.width, seen.height}, (field ? seeField_ : see_)->shader.Get(), heaviestRow);
        return !gpu.lost();
    }

    void declareParams() {
        ParamSpec power;
        power.id = "power";
        power.label = "Power";
        power.help =
            "The rule is: raise the point to this power, then add where it started. 8 is the famous bulb. Whole numbers "
            "give a bulb alike all the way round; in between, it tears along a seam as it changes from one to the next.";
        power.lowest = kLeastPower;
        power.highest = kMostPower;
        power.start = 8.0;
        params_.push_back(power);

        ParamSpec goes;
        goes.id = "goes";
        goes.label = "Goes";
        goes.help =
            "How many times a point is put through the rule before it is taken to have stayed. Each go more brings out "
            "finer bumps. Left to the program, the closer the view the more it gives.";
        goes.kind = ParamSpec::Kind::Whole;
        goes.lowest = kFewestGoes;
        goes.highest = kMostGoes;
        goes.start = 0.0;
        goes.automatic = true;
        goes.suitsPicture = true;  // a bigger picture can show finer bumps: it chooses again
        params_.push_back(goes);

        ParamSpec circle;
        circle.id = "circle";
        circle.label = "Circle what is in the middle";
        circle.help =
            "Makes whatever is in the middle of the picture the thing the view turns about. Then the wheel goes down to "
            "it and dragging looks round it. Clicking a place on the bulb does the same for that place.";
        circle.kind = ParamSpec::Kind::Button;
        params_.push_back(circle);

        ParamSpec whole;
        whole.id = "whole";
        whole.label = "Circle the whole bulb";
        whole.help = "Back out to the whole bulb, turning about its middle again.";
        whole.kind = ParamSpec::Kind::Button;
        params_.push_back(whole);

        ParamSpec lightRound;
        lightRound.id = "lightRound";
        lightRound.label = "Light from";
        lightRound.help =
            "Which side the lamp is on, as the picture is looked at, in degrees: 0 is from the right, 90 from above, 180 "
            "from the left. The lamp goes with the camera.";
        lightRound.lowest = 0.0;
        lightRound.highest = 360.0;
        lightRound.start = 135.0;
        params_.push_back(lightRound);

        ParamSpec lightTilt;
        lightTilt.id = "lightTilt";
        lightTilt.label = "Light angle";
        lightTilt.help =
            "How far to the side the lamp is, in degrees. At 0 it shines from the camera, which flattens everything; "
            "towards 90 it rakes across and the bumps throw long shadows.";
        lightTilt.lowest = 0.0;
        lightTilt.highest = 90.0;
        lightTilt.start = 50.0;
        params_.push_back(lightTilt);

        ParamSpec shadows;
        shadows.id = "shadows";
        shadows.label = "Shadows";
        shadows.help = "Whether parts of the bulb throw shadows on other parts.";
        shadows.kind = ParamSpec::Kind::Toggle;
        shadows.start = 1.0;
        params_.push_back(shadows);

        ParamSpec colourBy;
        colourBy.id = "colourBy";
        colourBy.label = "Colour by";
        colourBy.help =
            "What picks a place's colour from the palette: the nearest its point came to the middle while it was put "
            "through the rule, which marks out the bulb's parts, or how far out the place is.";
        colourBy.kind = ParamSpec::Kind::Choice;
        colourBy.choices = {"How near the middle it came", "How far out it is"};
        colourBy.highest = 1.0;
        colourBy.start = 0.0;
        params_.push_back(colourBy);

        // What the view circles: a place in space, moved by the buttons.
        for (const char* id : {"tx", "ty", "tz"}) {
            ParamSpec place;
            place.id = id;
            place.label = id;
            place.lowest = -3.0;
            place.highest = 3.0;
            place.start = 0.0;
            place.hidden = true;
            params_.push_back(place);
        }
        // The view a button's picture starts at (firstView): about the view, not the picture.
        const struct {
            const char* id;
            double lowest, highest, start;
        } firsts[] = {{"firstX", -1e9, 1e9, kOpeningTurn}, {"firstY", -90.0, 90.0, kOpeningTilt}, {"firstH", 1e-9, 1e6, wholeView(8.0)}};
        for (const auto& first : firsts) {
            ParamSpec spec;
            spec.id = first.id;
            spec.label = first.id;
            spec.lowest = first.lowest;
            spec.highest = first.highest;
            spec.start = first.start;
            spec.hidden = true;
            spec.aboutView = true;
            params_.push_back(spec);
        }
    }

    ModuleInfo info_{"mandelbulb", "The Mandelbulb",
                     "The Mandelbrot set's rule tried in space: a bulb covered in bulbs, to turn and fly down to."};
    std::vector<ParamSpec> params_;
    Canvas canvases_[Frame::kSurfaces];
    Texture palette_;
    std::string paletteName_;
    ComPtr<ID3D11Buffer> bulbConstants_, colourConstants_;
    const ShaderLibrary* library_ = nullptr;
    PixelShader* see_ = nullptr;
    PixelShader* seeField_ = nullptr;
    VertexShader* whole_ = nullptr;
    PixelShader* add_ = nullptr;
    PixelShader* show_ = nullptr;
    mutable int lastGoes_ = 0;
};

}  // namespace
}  // namespace uc::modules::mandelbulb

namespace uc::modules {

void register_mandelbulb(ModuleRegistry& registry) {
    registry.add(std::make_unique<mandelbulb::MandelbulbModule>());
}

}  // namespace uc::modules
