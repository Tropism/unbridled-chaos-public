// Fractal forgeries: one made-up surface, rough in the way land is rough, seen as a landscape, a map,
// a planet or clouds. The sums are in Heights.h; land.hlsl works them out for every pixel (what is
// seen there, how high, how lit) and colour.hlsl turns that into colours from the palette.
//
// The module draws for itself, in two steps, so that a change of colours shows at once, from the
// land already worked out. A still picture is drawn several times over, each a fraction of a pixel
// off, and the average shown: that smooths its edges (after a change of colours, over again).
#include "Heights.h"

#include "core/Log.h"
#include "kit/Module.h"
#include "kit/Orbit.h"
#include "kit/Palette.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

namespace uc::modules::forgeries {
namespace {

enum Kind { kLandscape = 0, kMap = 1, kPlanet = 2, kClouds = 3 };

const int kPaletteWidth = 1024;
const int kSamples = 8;          // a still picture is the average of this many, each a little off the pixel's middle
const int kRestlessSamples = 2;  // and one that changes at every call, of this many
const float kJitter[kSamples][2] = {{0.0f, 0.0f},       {0.0f, -0.167f},  {-0.25f, 0.167f},   {0.25f, -0.389f},
                                    {-0.375f, -0.056f}, {0.125f, 0.278f}, {-0.125f, -0.278f}, {0.375f, 0.389f}};
const double kMapHeight = 3.0;         // the map's opening view: a few of the widest bumps
const double kWidestPatch = 24.0;      // as much of the map as the shell lets on screen
const double kNominalHeight = 1080.0;  // the picture height assumed where none is known
const View2D kLandscapeView{-58.0, 27.0, 1.15};
const double kFirstWorld = 4.0;  // the world shown first: it has a snowy mountain over a bay
const View2D kPlanetView{-70.0, 18.0, 1.3};

// Must match the Forge buffer in land.hlsl.
struct ForgeConstants {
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
    float sun[3];
    float pixelAngle;
    float sheetBase, sheetX, sheetY, sheetXX;
    float sheetXY, sheetYY, seaZ, topZ;
    float bottomZ, band, steep, toneBase;
    float tonePerZ, bumpiness, coverZ, perSoft;
    uint32_t count, gridCount, globeLayers, gridSide;
    float globeSea, skyTone, planeHeight, part;
    uint32_t cells[kMostDirect][4];
    float grids[kMostDirect][4];
    float globes[16][4];
    float tones[kMostDirect][4];
};
static_assert(sizeof(ForgeConstants) == 12 * 16 + kMostDirect * 48 + 16 * 16, "must match the Forge buffer in land.hlsl");
static_assert(kMostDirect == 24 && kMostGlobeLayers <= 16, "the tables in land.hlsl are this size");

// Must match the Colour buffer in colour.hlsl.
struct ColourConstants {
    float offset, stretch, smoothness, samples;
    float backTop[3];
    float cropTop;
    float backBottom[3];
    float cropHeight;
    float frameSize[2];
    float spare[2];
};

// Everything about one picture that the land's shader needs.
struct Shot {
    int kind = kLandscape;
    int layers = 1;  // as drawn
    ForgeConstants constants{};
    std::string key;      // differs whenever what is seen would
    std::string gridKey;  // the landscape: differs whenever its table of heights would
};

double within(double value, double lowest, double highest) {
    return value >= lowest ? (value <= highest ? value : highest) : lowest;  // (anything not a number comes out lowest)
}

int kindOf(const Scene& scene) {
    return static_cast<int>(within(std::round(scene.param("kind", 0.0)), 0.0, 3.0));
}
bool flat(int kind) {
    return kind == kMap || kind == kClouds;
}
World worldOf(const Scene& scene) {
    World world;
    world.seed = static_cast<uint32_t>(within(std::round(scene.param("seed", kFirstWorld)), 1.0, 9999.0));
    world.roughness = 3.0 - within(scene.param("dimension", 2.15), 2.0, 2.9);
    return world;
}
double reliefOf(const Scene& scene) {
    return within(scene.param("relief", 1.0), 0.2, 3.0);
}
double seaOf(const Scene& scene) {
    return within(scene.param("sea", 0.0), -1.0, 1.0);
}
// The height clouds begin at, for a share of the sky covered: the heights spread about 0 like a bell.
double cloudLevel(const Scene& scene) {
    return kSpread * 2.4 * (0.5 - within(scene.param("cover", 0.5), 0.0, 1.0));
}
const double kCloudSoft = 0.3;  // the height over which cloud thickens from nothing to solid

// How many layers a picture shows: as many as its pixels can, or fewer if the scene says so.
// `pixel` is a pixel's width in the widest layer's grid squares.
int layersFor(const Scene& scene, double pixel, int most) {
    const int shown = layersShown(pixel, most);
    const int asked = static_cast<int>(within(std::round(scene.param("detail", 0.0)), 0.0, kMostLayers));
    return asked > 0 ? std::min(asked, shown) : shown;
}

// (Clouds are lit from the side the sun is on, at a fixed height: their Sun height is not offered,
// and a sun straight overhead would be on no side.)
void sunOf(const Scene& scene, float sun[3]) {
    const double round = within(scene.param("sun", 315.0), 0.0, 360.0) * 3.14159265358979 / 180.0;
    const double up = (kindOf(scene) == kClouds ? 35.0 : within(scene.param("sunHeight", 35.0), 2.0, 90.0)) * 3.14159265358979 / 180.0;
    sun[0] = static_cast<float>(std::sin(round) * std::cos(up));
    sun[1] = static_cast<float>(std::cos(round) * std::cos(up));
    sun[2] = static_cast<float>(std::sin(up));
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

// `whole` is the side of the piece the picture as a whole shows: the colours are spread to suit it.
void fillWindow(ForgeConstants& c, const World& world, const Window& window, double level, double perHeight, double whole, int layers) {
    const double boost = boostFor(world, whole, layers);
    c.sheetBase = static_cast<float>((window.base - level) * perHeight);
    c.sheetX = static_cast<float>(window.slopeX * perHeight);
    c.sheetY = static_cast<float>(window.slopeY * perHeight);
    c.sheetXX = static_cast<float>(window.curveXX * perHeight);
    c.sheetXY = static_cast<float>(window.curveXY * perHeight);
    c.sheetYY = static_cast<float>(window.curveYY * perHeight);
    c.count = static_cast<uint32_t>(window.count);
    for (int i = 0; i < window.count; ++i) {
        const Layer& layer = window.layers[i];
        c.cells[i][0] = layer.cellX;
        c.cells[i][1] = layer.cellY;
        c.cells[i][2] = layer.salt;
        c.grids[i][0] = static_cast<float>(layer.fracX);
        c.grids[i][1] = static_cast<float>(layer.fracY);
        c.grids[i][2] = static_cast<float>(layer.scale);
        c.grids[i][3] = static_cast<float>(layer.amplitude * perHeight);
        c.tones[i][0] = static_cast<float>(toneExtra(world, window.first + i, whole, boost));
    }
}

void fillLens(ForgeConstants& c, const OrbitLens& lens, int frameHeight) {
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
    c.pixelAngle = 2.0f / (lens.scaleY * static_cast<float>(frameHeight));
}

// The flat pictures' window: the frame's own view, measured in its heights.
struct Flat {
    Window window;
    double level = 0.0;
    double perHeight = 1.0;
};
// `wholeHeight` is the height of the view of the whole picture this frame is part of: the heights
// are scaled to suit that, so that a poster's tiles agree.
Flat flatFor(const World& world, const View2D& view, double wholeHeight, int layers, double relief) {
    Flat out;
    const Point2D centre = centreOf(view);
    out.window = windowFor(world, centre.x, centre.y, view.height, layers);
    out.level = windowHeight(out.window, 0.0, 0.0, out.window.count);
    // (z is measured in this frame's own heights: a tile's are smaller than the whole picture's.)
    out.perHeight = kShading * relief / liftOf(wholeHeight, world.roughness) * (wholeHeight / view.height);
    return out;
}

class ForgeriesModule final : public Module {
public:
    ForgeriesModule() { declareParams(); }

    const ModuleInfo& info() const override { return info_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.view = kLandscapeView;
        scene.colour.palette = "Atlas";
        return scene;
    }

    const std::vector<ParamSpec>& params() const override { return params_; }

    ViewKind viewKind(const Scene& scene) const override { return flat(kindOf(scene)) ? ViewKind::Plane : ViewKind::Orbit; }

    View2D openingView(const Scene& scene) const override {
        switch (kindOf(scene)) {
        case kLandscape:
            return kLandscapeView;
        case kPlanet:
            return kPlanetView;
        default:
            return View2D{0.0, 0.0, kMapHeight};
        }
    }

    // The map (and the sky) come back where they were left.
    View2D firstView(const Scene& scene) const override {
        if (!flat(kindOf(scene))) return openingView(scene);
        return View2D{scene.param("patchX", 0.0), scene.param("patchY", 0.0),
                      within(scene.param("patchSize", kMapHeight), 1e-11, kWidestPatch)};
    }

    void tidy(Scene& scene) const override {
        Module::tidy(scene);
        // The view on screen belongs to the kind of picture that was showing. When the kind has just
        // been changed from a flat one, that view is the piece of the map to carry over: the
        // landscape is made of it, and the map comes back to it.
        const int kind = kindOf(scene), shown = static_cast<int>(within(std::round(scene.param("shown", 0.0)), 0.0, 3.0));
        if (kind != shown && flat(shown) && scene.view.height > 0.0 && scene.view.height < 1e300) {
            const Point2D centre = centreOf(scene.view);
            scene.params["patchX"] = within(centre.x, -1e9, 1e9);
            scene.params["patchY"] = within(centre.y, -1e9, 1e9);
            scene.params["patchSize"] = within(scene.view.height, 1e-11, kWidestPatch);
        }
        scene.params["shown"] = kind;
    }

    // Any two scenes of the same kind: the view stays where it is when the world under it changes.
    // The same surface, lit and cut the same way: only then is there something to travel across
    // from one view to another. Settings the kind of picture takes no notice of do not count.
    bool samePicture(const Scene& a, const Scene& b) const override {
        const int kind = kindOf(a);
        if (kind != kindOf(b)) return false;
        const auto same = [&](const char* id, double otherwise) { return a.param(id, otherwise) == b.param(id, otherwise); };
        if (!same("seed", kFirstWorld) || !same("dimension", 2.15) || !same("sun", 315.0)) return false;
        if (kind == kClouds) return same("cover", 0.5);
        if (!same("sea", 0.0) || !same("relief", 1.0) || !same("sunHeight", 35.0)) return false;
        return kind != kLandscape || (same("patchX", 0.0) && same("patchY", 0.0) && same("patchSize", kMapHeight));
    }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button != "another") return;
        const uint32_t seed = static_cast<uint32_t>(within(std::round(scene.param("seed", kFirstWorld)), 1.0, 9999.0));
        // (A walk that goes through every world before it comes back to this one.)
        scene.params["seed"] = 1.0 + ((seed - 1U) * 3334U + 5741U) % 9999U;
        // A new world is met whole: the landscape is of all of its map again, and the map's place in
        // the old world means nothing in this one. (The shell starts the new picture at firstView.)
        scene.params["patchX"] = 0.0;
        scene.params["patchY"] = 0.0;
        scene.params["patchSize"] = kMapHeight;
    }

    bool coloursDrift(const Scene&) const override { return false; }  // the sea stays blue

    double shortestView(RenderContext&, const Scene& scene, int pictureHeight) const override {
        // Things in space are looked at from outside (shotFor keeps to this too, since turning
        // the view changes it).
        if (kindOf(scene) == kPlanet) return closestPlanetView();
        if (kindOf(scene) == kLandscape) return closestLandscapeView(scene.view.y, usualHalf(reliefOf(scene)));
        // A double has about 16 digits: this leaves a pixel some fifty of its smallest steps wide.
        const Point2D centre = centreOf(scene.view);
        return pictureHeight * 1.2e-14 * std::max({1.0, std::fabs(centre.x), std::fabs(centre.y)});
    }

    double effective(const Scene& scene, const std::string& setting) const override {
        if (setting != "detail" || scene.param("detail", 0.0) != 0.0) return scene.param(setting, 0.0);
        return lastLayers_ > 0 ? lastLayers_ : layersOf(scene, kNominalHeight, 1.0);
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const World world = worldOf(scene);
        char line[160];
        std::snprintf(line, sizeof(line), "Fractal dimension %.2f: each layer's bumps are %.0f%% as tall as the last.",
                      3.0 - world.roughness, 100.0 * std::pow(2.0, -world.roughness));
        readout.lines.push_back(line);
        if (kindOf(scene) == kLandscape) {
            std::snprintf(line, sizeof(line), "A piece of the map %.3g across, at (%.6g, %.6g).", scene.param("patchSize", kMapHeight),
                          scene.param("patchX", 0.0), scene.param("patchY", 0.0));
            readout.lines.push_back(line);
        }
        return readout;
    }

    // ---- The surface as numbers, for the tests ----
    // The flat pictures: what the colour at a place goes by. For the map, its tone before land and
    // sea are kept to their own halves of the palette (half the height above the sea, and the fine
    // layers' extra); for clouds, how far into cloud the place is, in thicknesses. The layers are the scene's Detail,
    // or what a picture kNominalHeight pixels tall would show if that is left to the program: a
    // picture that shows fewer, because its pixels are too wide, will not match this.
    bool evaluate(const Scene& scene, double x, double y, double& value) const override {
        if (!flat(kindOf(scene))) return false;
        const World world = worldOf(scene);
        const int layers = layersOf(scene, kNominalHeight, 1.0);
        const Flat set = flatFor(world, scene.view, scene.view.height, layers, reliefOf(scene));
        const int count = set.window.first + set.window.count;
        const double height = heightAt(world, x, y, count);
        const double extra = extraAt(world, x, y, count, scene.view.height, boostFor(world, scene.view.height, layers));
        value = kindOf(scene) == kMap ? 0.5 * (height - seaOf(scene)) + extra : (height + 2.0 * extra - cloudLevel(scene)) / kCloudSoft;
        return true;
    }

    // What land.hlsl makes of the scene, one number a pixel: the flat pictures' as evaluate()
    // gives it; for the landscape and the planet the height of what is seen (Seen::z in Heights.h, the
    // globe's height) and -1000 where there is nothing.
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
        if (frame.surface == 0) lastLayers_ = shot.layers;
        // While the view moves one sample is all there is time for; the rest follow once it stops.
        const bool quick = frame.moving && !frame.sharpOnly;
        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        const std::string key = shot.key + (quick ? "moving" : "still");
        const std::string colourKey = paletteKeyNow + numbers({offset, colour.stretch, colour.smoothness});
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
            // New colours start from the sample whose land is in hand, so they show at once.
            canvas.colourKey = colourKey;
            canvas.samples = 0;
            canvas.start = canvas.holds >= 0 ? canvas.holds : 0;
        }

        ColourConstants colours{};
        colours.offset = static_cast<float>(offset - std::floor(offset));
        colours.stretch = static_cast<float>(colour.stretch);
        colours.smoothness = static_cast<float>(colour.smoothness);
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
        Texture seen;   // what land.hlsl made of the latest sample
        Texture added;  // the samples' colours, added up
        std::string key, colourKey;
        int samples = 0;           // how many are added up
        int holds = -1;            // which sample `seen` is of
        int start = 0;             // which sample the adding up began with
        bool changed = false;      // the last call was for a different picture from the one before it
        double heaviestRow = 0.0;  // the most seconds a row of `seen` took the graphics (Gpu::drawRectInBands)
    };

    // The view's height as the camera keeps to it: no closer than leaves it outside what it looks at.
    double orbitHeight(const Scene& scene) const {
        const double closest =
            kindOf(scene) == kPlanet ? closestPlanetView() : closestLandscapeView(scene.view.y, usualHalf(reliefOf(scene)));
        return within(scene.view.height, closest, 1e6);
    }

    // The layers a picture of the scene shows, for a picture `pictureHeight` pixels tall of which
    // the frame in hand is `part` (1: all of it).
    int layersOf(const Scene& scene, double pictureHeight, double part) const {
        const int kind = kindOf(scene);
        if (flat(kind)) return layersFor(scene, scene.view.height / (pictureHeight * part), kMostLayers);
        const double seenFrom = orbitHeight(scene);
        const double pixel = seenFrom / pictureHeight;  // in block sides, at the middle
        if (kind == kPlanet) {
            // (A pixel's width on the nearest ground, which is nearer than the middle.)
            const double distance = orbitDistance(seenFrom);
            return layersFor(scene, pixel * (distance - kGlobeRadius) / distance / kGlobeRadius * kGlobeGrain, kMostGlobeLayers);
        }
        return layersFor(scene, pixel * within(scene.param("patchSize", kMapHeight), 1e-11, kWidestPatch), kMostLayers);
    }

    Shot shotFor(const Scene& scene, const Frame& frame) {
        Shot shot;
        shot.kind = kindOf(scene);
        const World world = worldOf(scene);
        const double wholeWidth = frame.width / frame.crop.width, wholeHeight = frame.height / frame.crop.height;
        shot.layers = layersOf(scene, wholeHeight, flat(shot.kind) ? frame.crop.height : 1.0);
        ForgeConstants& c = shot.constants;
        c.frameSize[0] = static_cast<float>(frame.width);
        c.frameSize[1] = static_cast<float>(frame.height);
        c.gridSide = kGridSide;
        c.planeHeight = 1.0f;
        sunOf(scene, c.sun);
        const double relief = reliefOf(scene), sea = seaOf(scene);
        const Point2D centre = centreOf(scene.view);
        shot.key = numbers({static_cast<double>(shot.kind),
                            static_cast<double>(world.seed),
                            world.roughness,
                            static_cast<double>(shot.layers),
                            relief,
                            sea,
                            scene.param("sun", 315.0),
                            scene.param("sunHeight", 35.0),
                            scene.param("cover", 0.5),
                            centre.x,
                            centre.y,
                            scene.view.height,
                            scene.param("patchX", 0.0),
                            scene.param("patchY", 0.0),
                            scene.param("patchSize", kMapHeight),
                            static_cast<double>(frame.width),
                            static_cast<double>(frame.height),
                            frame.crop.left,
                            frame.crop.top,
                            frame.crop.width,
                            frame.crop.height});

        if (flat(shot.kind)) {
            // The view of the whole picture is taller than this frame's by as much as the frame is a part of it.
            const Flat set = flatFor(world, scene.view, scene.view.height / frame.crop.height, shot.layers, relief);
            fillWindow(c, world, set.window, set.level, set.perHeight, scene.view.height / frame.crop.height, shot.layers);
            c.seaZ = static_cast<float>((sea - set.level) * set.perHeight);
            c.toneBase = static_cast<float>(0.5 * (set.level - sea));
            c.tonePerZ = static_cast<float>(0.5 / set.perHeight);
            c.coverZ = static_cast<float>((cloudLevel(scene) - set.level) * set.perHeight);
            c.perSoft = static_cast<float>(1.0 / (kCloudSoft * set.perHeight));
            c.skyTone = -0.2f;
            c.part = static_cast<float>(frame.crop.height);
        } else if (shot.kind == kPlanet) {
            View2D from = scene.view;
            from.height = orbitHeight(scene);
            const OrbitLens lens = orbitLens(from, {0.0, 0.0, 0.0}, wholeWidth / wholeHeight, frame.crop);
            fillLens(c, lens, frame.height);
            c.globeLayers = static_cast<uint32_t>(shot.layers);
            c.globeSea = static_cast<float>(sea);
            c.bumpiness = static_cast<float>(0.1 * relief);
            for (int i = 0; i < shot.layers; ++i) {
                const uint32_t salt = saltOf(world.seed, i + 100);
                c.cells[i][3] = salt;
                c.globes[i][0] = static_cast<float>(amplitudeOf(world, i) * (kNoiseSpread / kNoiseSpread3));
                c.globes[i][1] = static_cast<float>(8.0 * shiftX(salt));
                c.globes[i][2] = static_cast<float>(8.0 * shiftY(salt));
                c.globes[i][3] = static_cast<float>(8.0 * shiftZ(salt));
            }
        } else {
            const double x = scene.param("patchX", 0.0), y = scene.param("patchY", 0.0);
            const double size = within(scene.param("patchSize", kMapHeight), 1e-11, kWidestPatch);
            const std::string landKey =
                numbers({static_cast<double>(world.seed), world.roughness, static_cast<double>(shot.layers), relief, sea, x, y, size});
            if (landKey != landKey_) {
                land_ = landFor(world, x, y, size, shot.layers, relief, sea);
                landKey_ = landKey;
            }
            const Land& land = land_;
            fillWindow(c, world, land.window, land.level, land.perHeight, size, shot.layers);
            c.gridCount = static_cast<uint32_t>(land.gridLayers);
            c.seaZ = static_cast<float>(land.seaZ);
            c.topZ = static_cast<float>(land.highZ);
            c.bottomZ = static_cast<float>(land.bottomZ);
            c.band = static_cast<float>(land.band);
            c.steep = static_cast<float>(land.steep);
            c.toneBase = static_cast<float>(land.toneBase);
            c.tonePerZ = static_cast<float>(land.tonePerZ);
            // (Now that the block is made, its true thickness: a very rough land's is more than usual.)
            View2D from = scene.view;
            from.height = std::max(orbitHeight(scene), closestLandscapeView(scene.view.y, 0.5 * (land.highZ - land.bottomZ)));
            const OrbitLens lens = orbitLens(from, {0.0, 0.0, 0.5 * (land.bottomZ + land.highZ)}, wholeWidth / wholeHeight, frame.crop);
            fillLens(c, lens, frame.height);
            // (Which layers the table holds: the first of them, and how many. With so few layers
            // that all are in the sheet it holds none, and is still a different table for each count.)
            shot.gridKey = numbers({static_cast<double>(world.seed), world.roughness, static_cast<double>(land.window.first),
                                    static_cast<double>(land.gridLayers), relief, x, y, size});
        }
        return shot;
    }

    // Fetches the shaders and makes the buffers, the first time (and again if the library is another).
    bool ready(RenderContext& context) {
        if (library_ != &context.shaders) {
            library_ = &context.shaders;
            const char* file = "modules/forgeries/land.hlsl";
            const char* entries[4] = {"landscapePixel", "mapPixel", "planetPixel", "cloudsPixel"};
            for (int kind = 0; kind < 4; ++kind) {
                see_[kind] = context.shaders.pixel(file, entries[kind]);
                seeField_[kind] = context.shaders.pixel(file, entries[kind], {{"FIELD", "1"}});
            }
            gridShader_ = context.shaders.pixel(file, "gridPixel");
            whole_ = context.shaders.vertex("modules/forgeries/colour.hlsl", "wholeVertex");
            add_ = context.shaders.pixel("modules/forgeries/colour.hlsl", "addPixel");
            show_ = context.shaders.pixel("modules/forgeries/colour.hlsl", "showPixel");
            forgeConstants_ = context.gpu.createConstants(sizeof(ForgeConstants));
            colourConstants_ = context.gpu.createConstants(sizeof(ColourConstants));
            for (Canvas& canvas : canvases_) canvas = Canvas{};
            palette_ = Texture{};
            grid_ = Texture{};
            gridKey_.clear();
        }
        for (int kind = 0; kind < 4; ++kind)
            if (!see_[kind]->ok() || !seeField_[kind]->ok()) return false;
        return gridShader_->ok() && whole_->ok() && add_->ok() && show_->ok() && forgeConstants_ && colourConstants_;
    }

    // Runs land.hlsl for one sample of the picture, into `seen`.
    bool see(RenderContext& context, const Shot& shot, int sampleIndex, const Texture& seen, bool field, double& heaviestRow) {
        Gpu& gpu = context.gpu;
        ID3D11DeviceContext* device = gpu.context();
        ForgeConstants constants = shot.constants;
        constants.jitter[0] = kJitter[sampleIndex % kSamples][0];
        constants.jitter[1] = kJitter[sampleIndex % kSamples][1];
        gpu.setConstants(forgeConstants_.Get(), &constants, sizeof(constants));
        ID3D11Buffer* buffer = forgeConstants_.Get();
        device->PSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* none = nullptr;
        if (shot.kind == kLandscape) {
            // The table of heights the lines of sight stride over, when the land has changed.
            if (!grid_ || gridKey_ != shot.gridKey) {
                if (!grid_) grid_ = gpu.createTexture(kGridSide + 1, kGridSide + 1, DXGI_FORMAT_R32_FLOAT);
                if (!grid_) return false;
                device->PSSetShaderResources(0, 1, &none);
                gpu.drawRect(grid_.target.Get(), {0, 0, kGridSide + 1, kGridSide + 1}, gridShader_->shader.Get());
                gridKey_ = shot.gridKey;
            }
            ID3D11ShaderResourceView* table = grid_.resource.Get();
            device->PSSetShaderResources(0, 1, &table);
        }
        PixelShader* shader = field ? seeField_[shot.kind] : see_[shot.kind];
        // (In bands, each waited for: a line of sight is heavy, and how heavy goes by the place.)
        gpu.drawRectInBands(seen.target.Get(), {0, 0, seen.width, seen.height}, shader->shader.Get(), heaviestRow);
        device->PSSetShaderResources(0, 1, &none);
        return !gpu.lost();
    }

    void declareParams() {
        ParamSpec kind;
        kind.id = "kind";
        kind.label = "Seen as";
        kind.help =
            "Made-up land four ways. The landscape is the piece of the map that was on screen: "
            "choose Map, fly somewhere, then choose Landscape. The planet is a world of its own.";
        kind.kind = ParamSpec::Kind::Choice;
        kind.choices = {"Landscape", "Map", "Planet", "Clouds"};
        kind.highest = 3.0;
        kind.start = 0.0;
        kind.resetsView = true;
        params_.push_back(kind);

        ParamSpec dimension;
        dimension.id = "dimension";
        dimension.label = "Dimension";
        dimension.help =
            "How rough the surface is: its fractal dimension. At 2 it is as smooth as a sheet; towards 3 it is "
            "so crumpled that it nearly fills space.";
        dimension.lowest = 2.0;
        dimension.highest = 2.9;
        dimension.start = 2.15;
        params_.push_back(dimension);

        ParamSpec detail;
        detail.id = "detail";
        detail.label = "Layers";
        detail.help =
            "The surface is a pile of layers, each with bumps half as wide as the last. Turn this down to 1 and "
            "add them back one at a time to watch the land being made.";
        detail.kind = ParamSpec::Kind::Whole;
        detail.lowest = 1.0;
        detail.highest = kMostLayers;
        detail.start = 0.0;
        detail.automatic = true;
        detail.suitsPicture = true;  // a bigger picture can show more layers: a saved one chooses again
        params_.push_back(detail);

        ParamSpec sea;
        sea.id = "sea";
        sea.label = "Sea level";
        sea.help = "How high the sea stands. The colours follow it: the shore is where the palette begins.";
        sea.lowest = -1.0;
        sea.highest = 1.0;
        sea.start = 0.0;
        sea.showWith = "kind";
        sea.showWithValue = kClouds;
        sea.showWithout = true;
        params_.push_back(sea);

        ParamSpec cover;
        cover.id = "cover";
        cover.label = "Cloud cover";
        cover.help = "How much of the sky is cloud.";
        cover.lowest = 0.0;
        cover.highest = 1.0;
        cover.start = 0.5;
        cover.showWith = "kind";
        cover.showWithValue = kClouds;
        params_.push_back(cover);

        ParamSpec relief;
        relief.id = "relief";
        relief.label = "Relief";
        relief.help = "How tall the heights are drawn against the widths.";
        relief.lowest = 0.2;
        relief.highest = 3.0;
        relief.start = 1.0;
        relief.logarithmic = true;
        relief.showWith = "kind";
        relief.showWithValue = kClouds;
        relief.showWithout = true;
        params_.push_back(relief);

        ParamSpec sun;
        sun.id = "sun";
        sun.label = "Sun from";
        sun.help = "Which way the sun is, as a compass bearing in degrees: 0 is north (the top of the map), 90 east.";
        sun.lowest = 0.0;
        sun.highest = 360.0;
        sun.start = 315.0;
        params_.push_back(sun);

        ParamSpec sunHeight;
        sunHeight.id = "sunHeight";
        sunHeight.label = "Sun height";
        sunHeight.help = "How high the sun is, in degrees. A low sun throws long shadows.";
        sunHeight.lowest = 2.0;
        sunHeight.highest = 90.0;
        sunHeight.start = 35.0;
        sunHeight.showWith = "kind";
        sunHeight.showWithValue = kClouds;
        sunHeight.showWithout = true;
        params_.push_back(sunHeight);

        ParamSpec seed;
        seed.id = "seed";
        seed.label = "World";
        seed.help = "Which world: every number is a different one, and the same number is always the same world.";
        seed.kind = ParamSpec::Kind::Whole;
        seed.lowest = 1.0;
        seed.highest = 9999.0;
        seed.start = kFirstWorld;
        params_.push_back(seed);

        ParamSpec another;
        another.id = "another";
        another.label = "Another world";
        another.help = "Picks another world, and shows the whole of it.";
        another.kind = ParamSpec::Kind::Button;
        params_.push_back(another);

        // Where the map was left, and so the piece of it the landscape is.
        const char* ids[3] = {"patchX", "patchY", "patchSize"};
        const char* labels[3] = {"Piece of the map: across", "Piece of the map: up", "Piece of the map: size"};
        for (int i = 0; i < 3; ++i) {
            ParamSpec patch;
            patch.id = ids[i];
            patch.label = labels[i];
            patch.hidden = true;
            patch.lowest = i == 2 ? 1e-11 : -1e9;
            patch.highest = i == 2 ? kWidestPatch : 1e9;
            patch.start = i == 2 ? kMapHeight : 0.0;
            params_.push_back(patch);
        }
        // The kind of picture the scene's view is a view of (see tidy).
        ParamSpec shown;
        shown.id = "shown";
        shown.label = "The view is of";
        shown.kind = ParamSpec::Kind::Whole;
        shown.hidden = true;
        shown.highest = 3.0;
        params_.push_back(shown);
    }

    ModuleInfo info_{"forgeries", "Fractal forgeries",
                     "Made-up land, rough in the way real land is: as a landscape, a map, a planet or clouds."};
    std::vector<ParamSpec> params_;
    Canvas canvases_[Frame::kSurfaces];
    Land land_;
    std::string landKey_;
    Texture grid_;
    std::string gridKey_;
    Texture palette_;
    std::string paletteName_;
    ComPtr<ID3D11Buffer> forgeConstants_, colourConstants_;
    const ShaderLibrary* library_ = nullptr;
    PixelShader* see_[4] = {};
    PixelShader* seeField_[4] = {};
    PixelShader* gridShader_ = nullptr;
    VertexShader* whole_ = nullptr;
    PixelShader* add_ = nullptr;
    PixelShader* show_ = nullptr;
    mutable int lastLayers_ = 0;
};

}  // namespace
}  // namespace uc::modules::forgeries

namespace uc::modules {

void register_forgeries(ModuleRegistry& registry) {
    registry.add(std::make_unique<forgeries::ForgeriesModule>());
}

}  // namespace uc::modules
