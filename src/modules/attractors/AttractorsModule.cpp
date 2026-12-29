// Strange attractors: points moving through space under a few simple rules, never settling and never
// repeating, drawn as glowing trails that the view circles.
//
// Systems.h has the rules, Trails.h the moving points (both plain sums, tested on the processor);
// lines.hlsl draws the trails and resolve.hlsl turns their summed light into the picture. This file
// joins them to the app: the settings, the clock, the camera, and what is sent to the graphics card.
#include "Systems.h"
#include "Trails.h"

#include "kit/Module.h"
#include "kit/Orbit.h"
#include "kit/Palette.h"
#include "kit/Words.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace uc::modules::attractors {
namespace {

// A scene opened from a file is run for at most this many steps before it is first shown: enough for
// every trail to be full, without a long wait for a scene that had been running for hours.
const int kMostWarm = 1500;
// ...and no more than this many point-steps in all, so that it never takes longer than a blink: many
// points start with short trails, which fill as they are watched.
const double kMostWarmWork = 720000.0;
// Two points alone cost next to nothing, so a scene of them is run on for longer.
const int kMostPairWarm = 6000;
// A new scene's age: its trails are already full.
const double kOpeningAge = 800.0;
// In one frame the points move on by no more than this, however long the frame took.
const int kMostStepsAFrame = 120;
// A picture going to a file whose trails are those of the last such picture this many steps on, or
// fewer, has them carried on from there (a video's frames); further on, they are worked out afresh.
const double kMostCarriedOn = 20000.0;
// A change to how many points there are waits until the slider has been still this long, in seconds:
// starting them afresh at every value it passes through would make the picture stutter.
const double kPointsSettle = 0.2;
// Half a trail's width in pixels (glow included) in a picture 1080 high and 1920 wide or wider, for a
// line at the distance of what is looked at. Other sizes of picture scale it, by whichever of height and
// width is the tighter fit, so a poster looks like the window.
const double kHalfWidth = 5.0;
// The light one trail gives at the Brightness setting's middle.
const double kLight = 0.4;
// How much of the palette the range of speeds is spread over, at a Stretch of 1.
const double kColourSpan = 0.7;
const int kPaletteWidth = 1024;

// Must match the Lines buffer in lines.hlsl.
struct LineConstants {
    float eye[3];
    float scaleX;
    float right[3];
    float scaleY;
    float up[3];
    float offsetX;
    float forward[3];
    float offsetY;
    float nearest;
    float halfWidth;
    float frameSize[2];
    uint32_t points;
    uint32_t slots;
    uint32_t head;
    uint32_t shown;
    float colourOffset;
    float colourSpan;
    float brightness;
    uint32_t pair;
    float focusDepth;
    float spare[3];
};
// Must match the Resolve buffer in resolve.hlsl.
struct ResolveConstants {
    float background[3];
    float spare;
};

int systemOf(const Scene& scene) {
    const int system = static_cast<int>(scene.param("system", 0.0));
    return system >= 0 && system < kSystems ? system : 0;
}

double knobOf(const Scene& scene) {
    const SystemInfo& info = systemInfo(systemOf(scene));
    const double knob = scene.param(info.knobId, info.knobStart);
    return knob >= info.knobLowest ? (knob <= info.knobHighest ? knob : info.knobHighest) : info.knobLowest;  // also catches not-a-number
}

// One of a scene's numbers, kept between two bounds whatever the scene says (not-a-number included).
double bounded(const Scene& scene, const char* id, double fallback, double lowest, double highest) {
    const double value = scene.param(id, fallback);
    return value >= lowest ? (value <= highest ? value : highest) : lowest;
}

double ageOf(const Scene& scene) {
    return bounded(scene, "age", kOpeningAge, 0.0, 1e15);
}

Trails::Setup setupOf(const Scene& scene) {
    Trails::Setup setup;
    setup.system = systemOf(scene);
    setup.pair = scene.param("pair", 0.0) >= 0.5;
    setup.points = setup.pair ? 2 : static_cast<int>(bounded(scene, "points", 800.0, 1.0, 4000.0));
    setup.together = scene.param("together", 0.0) >= 0.5;
    setup.launch = static_cast<int>(bounded(scene, "launch", 0.0, 0.0, 1e9));
    return setup;
}

// How long a scene's points are run before it is first shown.
int warmOf(const Scene& scene) {
    const double age = ageOf(scene);
    if (scene.param("pair", 0.0) >= 0.5) return static_cast<int>(std::min(age, static_cast<double>(kMostPairWarm)));
    const double most = std::min(static_cast<double>(kMostWarm), std::floor(kMostWarmWork / setupOf(scene).points));
    return static_cast<int>(std::min(age, most));
}

// What a scene's points are started as. Points launched from one place longer ago than can be run
// again have long since spread all over the attractor, so that is how they are started: spread out.
Trails::Setup startOf(const Scene& scene) {
    Trails::Setup setup = setupOf(scene);
    if (setup.together && !setup.pair && ageOf(scene) > warmOf(scene)) setup.together = false;
    return setup;
}

// What the graphics card holds of one set of trails, and the picture's light before it is resolved.
struct Canvas {
    Texture light;
    PointBuffer places;
    int generation = -1;  // of the trails the card's copy was made from
    long long age = -1;   // and how far along they were
};

class AttractorsModule final : public Module {
public:
    AttractorsModule() { buildParams(); }

    const ModuleInfo& info() const override { return info_; }

    // Each system has a page; two points alone are about something else, whichever system they are on.
    std::string note(const Scene& scene) const override {
        static const char* const kPages[kSystems] = {"lorenz", "rossler", "aizawa", "thomas", "halvorsen", "chen"};
        if (scene.param("pair", 0.0) >= 0.5) return "butterfly-effect";
        return kPages[systemOf(scene)];
    }
    ViewKind viewKind(const Scene&) const override { return ViewKind::Orbit; }
    bool coloursInBands() const override { return false; }
    const std::vector<ParamSpec>& params() const override { return params_; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.view = openingView(scene);
        return scene;
    }

    View2D openingView(const Scene& scene) const override {
        const SystemInfo& info = systemInfo(systemOf(scene));
        return {info.turn, info.tilt, info.height};
    }

    // Two scenes of the same system are the same thing seen from different places, whatever else differs.
    bool samePicture(const Scene& a, const Scene& b) const override { return systemOf(a) == systemOf(b); }

    void pressed(Scene& scene, const std::string& button) const override {
        if (button != "launchButton") return;
        // Every point again from one place, a new place each time, and the clock back to nothing. (Two
        // points alone always start from one place: for them it is only a new place.)
        if (scene.param("pair", 0.0) < 0.5) scene.params["together"] = 1.0;
        scene.params["launch"] = std::fmod(scene.param("launch", 0.0) + 1.0, 1e6);
        scene.params["age"] = 0.0;
    }

    bool animate(Scene& scene, double seconds) override {
        watched_ = true;
        sync(scene, std::max(seconds, 0.0), true);
        // Points started spread out although the scene said "launched": the scene is put right.
        if (liveWanted_.together && !live_.setup().together) {
            scene.params["together"] = 0.0;
            liveWanted_.together = false;
        }
        const SystemInfo& info = systemInfo(live_.setup().system);
        const double speed = std::min(std::max(scene.param("speed", 1.0), 0.0), 4.0);
        owed_ += std::max(seconds, 0.0) * speed * info.pace / info.step;
        const int steps = static_cast<int>(std::min(std::floor(owed_), static_cast<double>(kMostStepsAFrame)));
        owed_ = std::min(owed_ - steps, 1.0);  // what could not be done in this frame is not saved up
        if (steps > 0) live_.advance(steps);
        sceneAge_ = static_cast<double>(live_.age());
        scene.params["age"] = sceneAge_;
        const double spin = scene.param("spin", 0.0);
        if (spin != 0.0 && seconds > 0.0) scene.view.x += spin * seconds;
        return steps > 0 || (spin != 0.0 && seconds > 0.0) || live_.generation() != animatedGeneration_
                   ? (animatedGeneration_ = live_.generation(), true)
                   : false;
    }

    // The scene's clock is the points' age, in steps: later, they have taken so many more.
    void later(Scene& scene, double seconds) const override {
        const SystemInfo& info = systemInfo(systemOf(scene));
        const double speed = std::min(std::max(scene.param("speed", 1.0), 0.0), 4.0);
        scene.params["age"] = ageOf(scene) + std::floor(std::max(seconds, 0.0) * speed * info.pace / info.step);
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        if (scene.param("pair", 0.0) < 0.5 || !live_.started() || !live_.setup().pair) return readout;
        const double first = live_.firstSeparation(), apart = live_.separation();
        readout.lines.push_back("The two started " + plainNumber(first) + " apart: a millionth of the attractor's size.");
        std::string now = "Now " + plainNumber(apart) + " apart";
        if (first > 0.0 && apart > first * 1.5)
            now += ": " + plainNumber(apart / first) + " times as far.";
        else
            now += ".";
        readout.lines.push_back(now);
        readout.graph = live_.separationLog();
        readout.graphCaption = "How far apart, over time. Each step up the graph is ten times further.";
        return readout;
    }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        if (!frame.target || frame.width <= 0 || frame.height <= 0) return Drawn::Failed;
        if (library_ != &context.shaders) {  // first use: fetch the shaders
            library_ = &context.shaders;
            vertex_ = context.shaders.vertex("modules/attractors/lines.hlsl", "vertex");
            pixel_ = context.shaders.pixel("modules/attractors/lines.hlsl", "pixel");
            resolve_ = context.shaders.pixel("modules/attractors/resolve.hlsl");
            for (Canvas& canvas : canvases_) canvas = Canvas{};
            palette_ = Texture{};
            lineConstants_ = context.gpu.createConstants(sizeof(LineConstants));
            resolveConstants_ = context.gpu.createConstants(sizeof(ResolveConstants));
        }
        if (!vertex_->ok() || !pixel_->ok() || !resolve_->ok() || !lineConstants_ || !resolveConstants_) return Drawn::Failed;
        Gpu& gpu = context.gpu;

        // A picture going to a file is of the points as they stood when it was asked for, however long
        // its tiles take; the window's is of the points as they are.
        const bool saving = frame.surface == Frame::kExportSurface;
        Trails& trails = saving ? still(scene, frame.crop.left <= 0.0 && frame.crop.top <= 0.0) : (sync(scene, 0.0, false), live_);
        Canvas& canvas = canvases_[saving ? 1 : 0];
        if (!upload(gpu, trails, canvas)) return Drawn::Failed;
        if (!canvas.light || canvas.light.width != frame.width || canvas.light.height != frame.height) {
            canvas.light = gpu.createTexture(frame.width, frame.height, DXGI_FORMAT_R16G16B16A16_FLOAT);
            if (!canvas.light) return Drawn::Failed;
        }
        const std::string paletteKeyNow = paletteKey(scene.colour);
        if (!palette_ || paletteName_ != paletteKeyNow) {
            palette_ = gpu.createTexture(kPaletteWidth, 1, paletteFor(scene.colour).row(kPaletteWidth));
            paletteName_ = paletteKeyNow;
            if (!palette_) return Drawn::Failed;
        }

        // ---- The trails, as light added up ----
        const SystemInfo& info = systemInfo(trails.setup().system);
        const double wholeWidth = frame.width / frame.crop.width, wholeHeight = frame.height / frame.crop.height;
        const OrbitLens lens = orbitLens(scene.view, {info.middle.x, info.middle.y, info.middle.z}, wholeWidth / wholeHeight, frame.crop);
        const ColourSettings colour = tidied(scene.colour);
        const double offset = colour.offset + frame.colourPhase;
        const double length = std::min(std::max(scene.param("trail", 0.45), 0.02), 1.0);
        const int shown = std::min(trails.filled(), std::max(2, static_cast<int>(std::lround(length * trails.slots()))));

        LineConstants lines{};
        for (int i = 0; i < 3; ++i) {
            lines.eye[i] = lens.eye[i];
            lines.right[i] = lens.right[i];
            lines.up[i] = lens.up[i];
            lines.forward[i] = lens.forward[i];
        }
        lines.scaleX = lens.scaleX;
        lines.scaleY = lens.scaleY;
        lines.offsetX = lens.offsetX;
        lines.offsetY = lens.offsetY;
        lines.nearest = lens.nearest;
        lines.halfWidth =
            static_cast<float>(kHalfWidth * std::min(wholeHeight, wholeWidth * 9.0 / 16.0) / 1080.0 * (trails.setup().pair ? 1.6 : 1.0));
        lines.frameSize[0] = static_cast<float>(frame.width);
        lines.frameSize[1] = static_cast<float>(frame.height);
        lines.points = static_cast<uint32_t>(trails.points());
        lines.slots = static_cast<uint32_t>(trails.slots());
        lines.head = static_cast<uint32_t>(trails.head());
        lines.shown = static_cast<uint32_t>(shown);
        lines.colourOffset = static_cast<float>(offset - std::floor(offset));
        lines.colourSpan = static_cast<float>(kColourSpan / colour.stretch);
        lines.brightness =
            static_cast<float>(kLight * std::min(std::max(scene.param("glow", 1.0), 0.05), 20.0) * (trails.setup().pair ? 2.0 : 1.0));
        lines.pair = trails.setup().pair ? 1u : 0u;
        lines.focusDepth = lens.nearest * 100.0f;  // the lens puts its nearest distance at a hundredth of the way to the target
        gpu.setConstants(lineConstants_.Get(), &lines, sizeof(lines));

        ID3D11DeviceContext* device = gpu.context();
        const float nothing[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        device->ClearRenderTargetView(canvas.light.target.Get(), nothing);
        if (shown >= 2) {
            ID3D11Buffer* buffer = lineConstants_.Get();
            device->VSSetConstantBuffers(0, 1, &buffer);
            device->PSSetConstantBuffers(0, 1, &buffer);
            ID3D11ShaderResourceView* places = canvas.places.resource.Get();
            device->VSSetShaderResources(0, 1, &places);
            ID3D11ShaderResourceView* colours = palette_.resource.Get();
            device->PSSetShaderResources(1, 1, &colours);
            ID3D11SamplerState* sampler = gpu.linearWrapSampler();
            device->PSSetSamplers(0, 1, &sampler);
            gpu.drawAdded(canvas.light.target.Get(), frame.width, frame.height, vertex_->shader.Get(), pixel_->shader.Get(),
                          6 * trails.points() * (shown - 1));
            ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
            device->VSSetShaderResources(0, 1, none);
            device->PSSetShaderResources(0, 2, none);
        }

        // ---- The light, as a picture ----
        ResolveConstants resolve{};
        resolve.background[0] = 0.0012f;
        resolve.background[1] = 0.0016f;
        resolve.background[2] = 0.0035f;
        gpu.setConstants(resolveConstants_.Get(), &resolve, sizeof(resolve));
        ID3D11Buffer* pass = resolveConstants_.Get();
        device->PSSetConstantBuffers(0, 1, &pass);
        ID3D11ShaderResourceView* light = canvas.light.resource.Get();
        device->PSSetShaderResources(0, 1, &light);
        gpu.drawRect(frame.target, {0, 0, frame.width, frame.height}, resolve_->shader.Get());
        ID3D11ShaderResourceView* none = nullptr;
        device->PSSetShaderResources(0, 1, &none);
        return gpu.lost() ? Drawn::Failed : Drawn::Finished;
    }

private:
    // Brings the points on screen into line with a scene. `seconds` have passed since the last time;
    // `animating` says the call is the once-a-frame one, which is the one that counts time.
    void sync(const Scene& scene, double seconds, bool animating) {
        const Trails::Setup wanted = setupOf(scene);
        const double age = ageOf(scene);
        // The age is written back to the scene on screen every frame, so a scene whose age is anything
        // else has come from somewhere else (a bookmark, a file, the Launch button's "from nothing"):
        // it is started as it says, as far along as it says.
        if (!live_.started() || age != sceneAge_) {
            startLive(scene, warmOf(scene));
        } else if (wanted != liveWanted_) {
            // A setting changed while it was being watched.
            Trails::Setup butPoints = wanted;
            butPoints.points = liveWanted_.points;
            if (watched_ && butPoints == liveWanted_) {
                // Only how many points: wait for the slider to stop.
                if (animating) {
                    if (wanted.points != waitingFor_) waited_ = 0.0;
                    waitingFor_ = wanted.points;
                    waited_ += seconds;
                }
                if (!animating || waited_ < kPointsSettle) {
                    live_.setKnob(knobOf(scene));
                    return;
                }
            }
            // Two points are for watching from their start; anything else is shown as far along as it had got.
            startLive(scene, wanted.pair ? 0 : warmOf(scene));
        } else {
            live_.setKnob(knobOf(scene));
        }
    }

    void startLive(const Scene& scene, int warm) {
        live_.start(startOf(scene), knobOf(scene), warm);
        liveWanted_ = setupOf(scene);
        sceneAge_ = ageOf(scene);
        waited_ = 0.0;
        waitingFor_ = -1;
    }

    // The trails for a picture being saved: a copy of what is on screen, taken when the first piece of
    // the picture is asked for and kept for the rest; or, when the scene is not the one on screen (a
    // picture drawn straight from a scene file), the scene's own trails, worked out from the start.
    Trails& still(const Scene& scene, bool firstPiece) {
        const Trails::Setup wanted = setupOf(scene);
        const double age = ageOf(scene), knob = knobOf(scene);
        if (firstPiece || !still_.started() || stillWanted_ != wanted || stillAge_ != age || stillKnob_ != knob) {
            const bool sameTrails = still_.started() && stillWanted_ == wanted && stillKnob_ == knob;
            const double ahead = age - stillAge_;
            if (live_.started() && liveWanted_ == wanted && sceneAge_ == age && live_.knob() == knob) {
                still_ = live_;
                canvases_[1].generation = -1;  // the card's copy is of the last picture's trails
            } else if (sameTrails && ahead >= 0.0 && ahead <= kMostCarriedOn) {
                // The trails in hand, a little later (the next frame of a video): they are carried on
                // from where they are, and the card is sent only the new places.
                if (ahead > 0.0) still_.advance(static_cast<int>(ahead));
            } else {
                still_.start(startOf(scene), knob, warmOf(scene));
                canvases_[1].generation = -1;
            }
            stillWanted_ = wanted;
            stillAge_ = age;
            stillKnob_ = knob;
        }
        return still_;
    }

    // Sends the card whatever rows of the trails it does not have yet.
    static bool upload(Gpu& gpu, const Trails& trails, Canvas& canvas) {
        const size_t row = static_cast<size_t>(trails.points()), rows = static_cast<size_t>(trails.slots());
        if (!canvas.places || canvas.places.count != row * rows) {
            canvas.places = gpu.createPoints(row * rows);
            canvas.generation = -1;
            if (!canvas.places) return false;
        }
        const long long behind = trails.age() - canvas.age;
        if (canvas.generation != trails.generation() || behind < 0 || behind >= trails.slots()) {
            if (!gpu.setPoints(canvas.places, 0, trails.data().data(), row * rows)) return false;
        } else if (behind > 0) {
            // The newest `behind` rows, ending at the head; they may run off the end and start again at the top.
            const int first = (trails.head() - static_cast<int>(behind) + 1 + trails.slots()) % trails.slots();
            const int toEnd = std::min(static_cast<int>(behind), trails.slots() - first);
            if (!gpu.setPoints(canvas.places, static_cast<size_t>(first) * row, trails.at(first, 0), static_cast<size_t>(toEnd) * row))
                return false;
            if (toEnd < behind && !gpu.setPoints(canvas.places, 0, trails.at(0, 0), static_cast<size_t>(behind - toEnd) * row))
                return false;
        }
        canvas.generation = trails.generation();
        canvas.age = trails.age();
        return true;
    }

    void buildParams() {
        ParamSpec system;
        system.id = "system";
        system.label = "System";
        system.help = "Which set of rules the points move by. Each has its own shape.";
        system.kind = ParamSpec::Kind::Choice;
        for (int i = 0; i < kSystems; ++i) system.choices.push_back(systemInfo(i).name);
        system.highest = kSystems - 1;
        system.resetsView = true;
        params_.push_back(system);

        for (int i = 0; i < kSystems; ++i) {
            const SystemInfo& info = systemInfo(i);
            ParamSpec knob;
            knob.id = info.knobId;
            knob.label = info.knobLabel;
            knob.help = info.knobHelp;
            knob.lowest = info.knobLowest;
            knob.highest = info.knobHighest;
            knob.start = info.knobStart;
            knob.showWith = "system";
            knob.showWithValue = i;
            params_.push_back(knob);
        }

        ParamSpec pair;
        pair.id = "pair";
        pair.label = "Just two points";
        pair.help =
            "The butterfly effect. Two points start a millionth of the picture apart, too close to tell apart, and are followed. For "
            "a while they travel as one; then, quite suddenly, they go their own ways.";
        pair.kind = ParamSpec::Kind::Toggle;
        params_.push_back(pair);

        ParamSpec launch;
        launch.id = "launchButton";
        launch.label = "Launch from one place";
        launch.help =
            "Starts every point again from almost exactly the same place, a new place each time. Watch how long they stay together.";
        launch.kind = ParamSpec::Kind::Button;
        params_.push_back(launch);

        ParamSpec points;
        points.id = "points";
        points.label = "Points";
        points.help = "How many points are followed.";
        points.kind = ParamSpec::Kind::Whole;
        points.lowest = 20.0;
        points.highest = 4000.0;
        points.start = 800.0;
        points.logarithmic = true;
        points.showWith = "pair";
        points.showWithValue = 0.0;
        params_.push_back(points);

        ParamSpec trail;
        trail.id = "trail";
        trail.label = "Trail";
        trail.help = "How long a trail each point leaves behind it.";
        trail.lowest = 0.02;
        trail.highest = 1.0;
        trail.start = 0.45;
        params_.push_back(trail);

        ParamSpec speed;
        speed.id = "speed";
        speed.label = "Speed";
        speed.help = "How fast time passes. 0 stops it.";
        speed.lowest = 0.0;
        speed.highest = 4.0;
        speed.start = 1.0;
        params_.push_back(speed);

        ParamSpec glow;
        glow.id = "glow";
        glow.label = "Brightness";
        glow.help = "How much light each trail gives. Where many cross, their light adds up.";
        glow.lowest = 0.1;
        glow.highest = 10.0;
        glow.start = 1.0;
        glow.logarithmic = true;
        params_.push_back(glow);

        ParamSpec spin;
        spin.id = "spin";
        spin.label = "Turning";
        spin.help = "The view turns by itself, this many degrees a second. 0 keeps it still.";
        spin.lowest = -40.0;
        spin.highest = 40.0;
        spin.start = 5.0;
        params_.push_back(spin);

        // Kept in the scene, with no control of their own. They say where the points are in their story,
        // not which picture this is, so they start again when the system changes.
        ParamSpec together;
        together.id = "together";
        together.label = "Launched from one place";
        together.kind = ParamSpec::Kind::Toggle;
        together.hidden = true;
        together.aboutView = true;
        params_.push_back(together);

        ParamSpec launches;
        launches.id = "launch";
        launches.label = "Launches";
        launches.kind = ParamSpec::Kind::Whole;
        launches.highest = 1e6;
        launches.hidden = true;
        launches.aboutView = true;
        params_.push_back(launches);

        ParamSpec age;
        age.id = "age";
        age.label = "Steps taken";
        age.kind = ParamSpec::Kind::Whole;
        age.highest = 1e15;
        age.start = kOpeningAge;
        age.hidden = true;
        age.aboutView = true;
        params_.push_back(age);
    }

    ModuleInfo info_{"attractors", "Strange attractors",
                     "Points moving by a few simple rules, never settling and never repeating. Drag to look around."};
    std::vector<ParamSpec> params_;

    Trails live_;               // the points on screen
    Trails::Setup liveWanted_;  // what the scene asked for when they were started
    double sceneAge_ = -1.0;    // the age the scene on screen should be giving: any other is another scene
    bool watched_ = false;      // animate() is being called: the picture is on screen, not just being drawn
    double waited_ = 0.0;       // how long a change of Points has been waiting for the slider to stop
    int waitingFor_ = -1;       // ...and the number it is waiting on
    Trails still_;              // the points of a picture being saved
    Trails::Setup stillWanted_;
    double stillAge_ = -1.0, stillKnob_ = 0.0;
    double owed_ = 0.0;  // time steps due but not yet taken (at most one after a frame)
    int animatedGeneration_ = -1;

    Canvas canvases_[2];  // the window's, and a saved picture's
    Texture palette_;
    std::string paletteName_;
    ComPtr<ID3D11Buffer> lineConstants_, resolveConstants_;
    const ShaderLibrary* library_ = nullptr;
    VertexShader* vertex_ = nullptr;
    PixelShader* pixel_ = nullptr;
    PixelShader* resolve_ = nullptr;
};

}  // namespace
}  // namespace uc::modules::attractors

namespace uc::modules {

void register_attractors(ModuleRegistry& registry) {
    registry.add(std::make_unique<attractors::AttractorsModule>());
}

}  // namespace uc::modules
