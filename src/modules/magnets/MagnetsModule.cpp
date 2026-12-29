// Magnets and a pendulum. A pendulum's bob swings over a table with magnets on it and comes to rest
// over one of them. The picture is a map of the table: every place is coloured by where a bob let go
// from it ends, and shaded by how long it is before it is caught. Close to a magnet the answer is
// plain; between them the colours are mixed finer and finer, and the least nudge changes the end.
//
// The picture is a number for every pixel (field.hlsl), drawn and coloured by the kit's FieldCanvas.
// The sums are in Pendulum.h, where the tests can reach them.
#include "Bobs.h"
#include "Pendulum.h"

#include "kit/FieldCanvas.h"
#include "kit/Module.h"
#include "kit/Palette.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>

namespace uc::modules::magnets {
namespace {

const double kOpeningHeight = 5.0;  // the ring of magnets is 2 across
// Pixels finer than this are worked out in double precision, at several times the work. In single
// precision each of a bob's thousands of steps is rounded at the seventh digit, and where the
// picture is finely mixed those roundings grow until they decide the end. Measured at the least
// friction offered, where they grow most: down to pixels of 7e-5 the two precisions draw the same
// stripes, and differ only where the mixing is finer than a pixel and both are speckle anyway.
const double kSingleFinest = 1e-4;
// The finest pixels drawn at all, with double precision and without.
const double kDoubleFinestPixel = 1e-10, kSingleFinestPixel = 1e-4;
// "Let it go": how much of the bob's own time passes in a second, how long the bob is left lying
// where it stopped, and where it starts if no point is held.
const double kPace = 4.0, kLinger = 6.0;
const double kStartX = 1.62, kStartY = 1.05;
// The path drawn over the picture: a point for about this much of the bob's time, and no more
// points than this (a longer path is sampled further apart).
const double kPathEvery = 0.02;
const int kMostPathPoints = 5000;
const double kLongestPath = 4000.0;

enum Middle { kNoMiddle = 0, kMiddlePulls, kMiddlePushes, kMiddles };
// What is shown: the map, or pendulums let go by hand over it.
enum Show { kTheMap = 0, kPendulums, kShows };
// "Let twelve go" scatters them over the part of the table in view, but no further out than this.
const double kShowerReach = 3.0;
// How far from the click the furthest bob of a cluster is let go, as a share of the view's height.
const double kClusterReach = 0.003;
// A trail or a dot is never darker than this, whatever the palette makes of its resting place.
const float kLeastBright = 0.6f;

// Must match the Dim buffer in dim.hlsl.
struct DimConstants {
    float hidden;
    float spare[3];
};

// Must match the Magnets buffer in field.hlsl.
struct Constants {
    float magnets[kMostMagnets][4];
    float rests[kMostRests][4];
    float restsMore[kMostRests][4];
    uint32_t magnetCount;
    uint32_t restCount;
    uint32_t steps;
    float dt;
    float height2;
    float spring;
    float friction;
    float highestRim;
    float timeScale;
    float spare[3];
};

// What a scene's settings come to: the numbers the card is given, and the same table and plan as the
// processor follows them (with every number rounded to single precision, as the card has it, so that
// the two work out the same thing).
const int kKeyNumbers = 4 + 3 * kMostMagnets;
struct Worked {
    double key[kKeyNumbers] = {-1.0};
    Constants constants{};
    Table table;
    Plan plan;
};

double within(const Scene& scene, const char* id, double lowest, double highest, double otherwise) {
    const double value = scene.param(id, otherwise);
    if (!(value >= lowest)) return value < lowest ? lowest : otherwise;  // (not-a-number: the usual value)
    return value <= highest ? value : highest;
}

// A distance on the table for the panel, to two figures and never with an exponent: 1.8, 0.027,
// 0.0000055 (a cluster let go in a very close view begins that near together).
std::string lengthText(double length) {
    if (!(length > 0.0) || !std::isfinite(length)) return "0";
    const int places = std::min(std::max(1 - static_cast<int>(std::floor(std::log10(length))), 0), 14);
    char text[48];
    std::snprintf(text, sizeof(text), "%.*f", places, length);
    return text;
}

// The wheel over a magnet: each notch makes it this much stronger, as far as kMostNotches each
// way from what the Pull setting gives every magnet (about twice as strong, or half).
const double kNotchStronger = 1.1, kMostNotches = 8.0;

// The settings that say where magnet `i` has been put, whether it pushes, and how many notches
// stronger than the others it has been made: "m3x", "m3push", "m3strong".
std::string magnetId(int i, const char* what) {
    return std::string("m") + static_cast<char>('0' + i) + what;
}

bool placed(const Scene& scene) {
    return scene.param("placed", 0.0) >= 0.5;
}

// The table a scene's settings describe: magnets in a ring, or wherever they have been put.
Table tableOf(const Scene& scene) {
    const double height = within(scene, "height", 0.15, 1.0, 0.3), pull = within(scene, "pull", 0.25, 3.0, 1.0);
    const double spring = within(scene, "gravity", 0.1, 2.0, 0.5), friction = within(scene, "friction", 0.05, 1.0, 0.2);
    if (!placed(scene)) {
        const int ring = static_cast<int>(std::lround(within(scene, "magnets", 2.0, 6.0, 3.0)));
        const int middle = static_cast<int>(std::lround(within(scene, "middle", 0.0, kMiddles - 1.0, 0.0)));
        return tableFor(ring, pull, middle == kMiddlePulls ? pull : (middle == kMiddlePushes ? -pull : 0.0), height, spring, friction);
    }
    Table table;
    const int count = static_cast<int>(std::lround(within(scene, "count", 1.0, kMostMagnets, 3.0)));
    for (int i = 0; i < count; ++i) {
        Magnet magnet;
        magnet.x = within(scene, magnetId(i, "x").c_str(), -kTableReach, kTableReach, 0.0);
        magnet.y = within(scene, magnetId(i, "y").c_str(), -kTableReach, kTableReach, 0.0);
        const double strength = std::pow(kNotchStronger, within(scene, magnetId(i, "strong").c_str(), -kMostNotches, kMostNotches, 0.0));
        magnet.pull = (scene.param(magnetId(i, "push"), 0.0) >= 0.5 ? -pull : pull) * strength;
        table.magnets[table.count++] = magnet;
    }
    table.height = height;
    table.spring = spring;
    table.friction = friction;
    return table;
}

// Writes the magnets out one by one into the scene, where each can then be moved by itself. (A
// scene whose magnets are placed already is left as it is.)
void place(Scene& scene) {
    if (placed(scene)) return;
    const Table table = tableOf(scene);
    for (int i = 0; i < kMostMagnets; ++i) {
        const bool there = i < table.count;
        scene.params[magnetId(i, "x")] = there ? table.magnets[i].x : 0.0;
        scene.params[magnetId(i, "y")] = there ? table.magnets[i].y : 0.0;
        scene.params[magnetId(i, "push")] = there && table.magnets[i].pull < 0.0 ? 1.0 : 0.0;
        scene.params[magnetId(i, "strong")] = 0.0;
    }
    scene.params["count"] = table.count;
    scene.params["placed"] = 1.0;
}

uint64_t hashOf(const void* bytes, size_t count, uint64_t seed) {
    uint64_t hash = 1469598103934665603ull ^ seed;
    const unsigned char* at = static_cast<const unsigned char*>(bytes);
    for (size_t i = 0; i < count; ++i) hash = (hash ^ at[i]) * 1099511628211ull;
    return hash;
}

class MagnetsModule final : public Module {
public:
    MagnetsModule() { declareParams(); }

    const ModuleInfo& info() const override { return info_; }
    bool canBeLit() const override { return true; }

    Scene defaultScene() const override {
        Scene scene;
        scene.module = info_.id;
        scene.view = {0.0, 0.0, kOpeningHeight};
        for (const ParamSpec& spec : params_)
            if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = spec.start;
        scene.colour.palette = "Dusk";
        scene.colour.offset = 0.12;  // (so that no magnet's colour is the palette's darkest)
        return scene;
    }

    const std::vector<ParamSpec>& params() const override { return params_; }

    View2D openingView(const Scene&) const override { return {0.0, 0.0, kOpeningHeight}; }

    // Every table is seen on the same plane: a button that changes the table (a magnet added, the
    // ring put back) leaves the view where it is.
    View2D firstView(const Scene& scene) const override { return scene.view; }

    double shortestView(RenderContext& context, const Scene&, int pictureHeight) const override {
        (void)context;  // (graphics without double precision leave fine views to the processor, which has it)
        return kDoubleFinestPixel * pictureHeight;
    }

    bool onProcessor(int surface) const override { return surface >= 0 && surface < Frame::kSurfaces && onProcessor_[surface]; }

    Drawn render(RenderContext& context, const Scene& scene, const Frame& frame) override {
        const FieldJob wanted = job(context, scene, frame.width, frame.height);
        onProcessor_[frame.surface >= 0 && frame.surface < Frame::kSurfaces ? frame.surface : 0] = static_cast<bool>(wanted.onProcessor);
        const Drawn drawn = canvas(frame.surface).render(context, wanted, frame);
        // Behind the pendulums the map is kept back, as much as the setting says. Only where the
        // pendulums are going to be drawn over it: a saved picture, a bookmark's small picture
        // and ambient mode have none, and are of the map.
        const double share = within(scene, "mapShare", 0.0, 1.0, 0.3);
        if (frame.underTraces && frame.height > 0) {
            // (What the traces need to know of the picture they are drawn over.)
            phase_ = frame.colourPhase;
            aspect_ = static_cast<double>(frame.width) / frame.height;
        }
        if (drawn != Drawn::Failed && pendulums(scene) && frame.underTraces && share < 1.0 && whole_ && dim_ && dimConstants_) {
            const DimConstants dim{static_cast<float>(1.0 - share), {0.0f, 0.0f, 0.0f}};
            context.gpu.setConstants(dimConstants_.Get(), &dim, sizeof(dim));
            ID3D11Buffer* buffers[] = {dimConstants_.Get()};
            context.gpu.context()->PSSetConstantBuffers(0, 1, buffers);
            context.gpu.drawLaidOver(frame.target, frame.width, frame.height, whole_->shader.Get(), dim_->shader.Get(), 3);
        }
        return drawn;
    }

    // The same sum as field.hlsl, on the processor.
    bool evaluate(const Scene& scene, double x, double y, double& value) const override {
        const Worked& w = worked(scene);
        value = fieldValue(w.table, w.plan, x, y);
        return true;
    }

    bool renderField(RenderContext& context, const Scene& scene, int width, int height, std::vector<float>& field,
                     int coarseness) override {
        return canvas(0).renderField(context, job(context, scene, width, height), field, coarseness);
    }

    // ---- One bob: its path over the picture, and letting it go ----
    ProbeTools probeTools(const Scene& scene) const override {
        ProbeTools tools;
        if (pendulums(scene)) return tools;  // (there a click lets a bob go, and holds no point)
        tools.overlay = "Path of the bob";
        tools.overlayNow = swinging(scene);
        tools.plainPlaces = true;
        return tools;
    }

    void overlay(const Scene& scene, const Probe& probe, Overlay& out) const override {
        out = Overlay{};
        const Worked& w = worked(scene);
        const bool swing = swinging(scene);
        const double x = swing ? scene.param("startX", kStartX) : probe.x, y = swing ? scene.param("startY", kStartY) : probe.y;
        if (!std::isfinite(x) || !std::isfinite(y)) return;
        // Swinging, the path is as far as the bob has got, the bob first (and so boldest). Otherwise
        // it is the whole way from the point to where the bob stops, the point first.
        const double until = swing ? std::max(scene.param("swung", 0.0), 0.0) : kLongestPath;
        int every = std::max(1, static_cast<int>(std::lround(kPathEvery / w.plan.dt)));
        std::vector<Bob> path;
        pathOf(w.table, w.plan, x, y, until, every, path);
        const size_t stride = path.size() / static_cast<size_t>(kMostPathPoints) + 1;
        out.curve = true;
        out.path.reserve(path.size() / stride + 2);
        if (swing) {
            for (size_t i = path.size(); i-- > 0;)
                if (i + 1 == path.size() || i % stride == 0) out.path.push_back({path[i].x, path[i].y});
            out.marks.push_back({path.back().x, path.back().y});
        } else {
            for (size_t i = 0; i < path.size(); ++i)
                if (i + 1 == path.size() || i % stride == 0) out.path.push_back({path[i].x, path[i].y});
            out.marks.push_back({x, y});
        }
        // (The magnets are not marked here: each is a handle, which the shell draws.)
    }

    // ---- The magnets, each a thing to take hold of ----
    std::vector<Handle> handles(const Scene& scene) const override {
        const Table table = tableOf(scene);
        std::vector<Handle> places;
        // (One made stronger or weaker by the wheel is drawn larger or smaller.)
        for (int i = 0; i < table.count; ++i) {
            const double notches = placed(scene) ? within(scene, magnetId(i, "strong").c_str(), -kMostNotches, kMostNotches, 0.0) : 0.0;
            Handle handle{table.magnets[i].x, table.magnets[i].y, table.magnets[i].pull < 0.0};
            handle.size = static_cast<float>(std::pow(kNotchStronger, notches * 0.5));
            places.push_back(handle);
        }
        return places;
    }

    // A magnet dragged somewhere else on the table.
    void handleMoved(Scene& scene, int which, double x, double y) const override {
        if (which < 0 || which >= tableOf(scene).count || !std::isfinite(x) || !std::isfinite(y)) return;
        place(scene);
        scene.params[magnetId(which, "x")] = std::min(std::max(x, -kTableReach), kTableReach);
        scene.params[magnetId(which, "y")] = std::min(std::max(y, -kTableReach), kTableReach);
    }

    // A magnet clicked: it is turned over, and pushes where it pulled.
    bool handleClicked(Scene& scene, int which) const override {
        if (which < 0 || which >= tableOf(scene).count) return false;
        place(scene);
        const std::string id = magnetId(which, "push");
        scene.params[id] = scene.param(id, 0.0) >= 0.5 ? 0.0 : 1.0;
        return true;
    }

    // The wheel rolled over a magnet: it is made stronger or weaker than the rest, a notch at a
    // time. (A magnet has no way to face: with Shift the wheel is the view's.)
    bool handleRolled(Scene& scene, int which, double notches, bool turning) const override {
        if (which < 0 || which >= tableOf(scene).count || turning || !std::isfinite(notches)) return false;
        place(scene);
        const std::string id = magnetId(which, "strong");
        const double now =
            std::min(std::max(within(scene, id.c_str(), -kMostNotches, kMostNotches, 0.0) + notches, -kMostNotches), kMostNotches);
        // (A smooth wheel rolls in parts of a notch, which do not always add back up to nothing.)
        scene.params[id] = std::fabs(now) < 1e-9 ? 0.0 : now;
        return true;
    }

    // A magnet right-clicked: it is taken off the table, unless it is the last one.
    bool handleRemoved(Scene& scene, int which) const override {
        const int count = tableOf(scene).count;
        if (which < 0 || which >= count || count < 2) return false;
        place(scene);
        for (int i = which; i + 1 < count; ++i)
            for (const char* what : {"x", "y", "push", "strong"}) scene.params[magnetId(i, what)] = scene.param(magnetId(i + 1, what), 0.0);
        for (const char* what : {"x", "y", "push", "strong"}) scene.params[magnetId(count - 1, what)] = 0.0;
        scene.params["count"] = count - 1;
        return true;
    }

    // ---- Pendulums let go by hand ----
    // A click on the table lets a bob go from there.
    bool clicked(Scene& scene, const Click& click) const override {
        if (!pendulums(scene)) return false;
        const Point2D centre = centreOf(scene.view);
        const double x = centre.x + click.x * click.aspect * scene.view.height * 0.5, y = centre.y + click.y * scene.view.height * 0.5;
        if (!std::isfinite(x) || !std::isfinite(y)) return false;
        // One bob, or several from almost the same spot: a few pixels across, whatever the zoom.
        bobs_.letGoTogether(tableNow(scene), x, y, togetherOf(scene), scene.view.height * kClusterReach);
        return true;
    }

    void traces(const Scene& scene, Traces& out) const override {
        out = Traces{};
        if (!pendulums(scene)) return;
        tableNow(scene);
        const Worked& w = worked(scene);
        // Each resting place's colour is the one the map gives a bob that is caught there at once.
        const std::string key = paletteKey(scene.colour);
        if (key != paletteKey_) {
            palette_ = paletteFor(scene.colour);
            paletteKey_ = key;
        }
        // (As the picture last drawn had it: the colours may be cycling.)
        const auto colourOf = [&](int rest, float& red, float& green, float& blue) {
            const Palette::Stop stop =
                palette_.colourAt(scene.colour.offset + phase_ + static_cast<double>(rest) / std::max(w.plan.restCount, 1));
            red = stop.red / 255.0f;
            green = stop.green / 255.0f;
            blue = stop.blue / 255.0f;
            // Brought up to where it shows over a dark table: a palette's darkest colour, as it
            // is, would be a line nobody could see. Every brightness is moved up into the range
            // that shows, the darker the less bright still, so that two places whose colours
            // differ only in how dark they are can still be told apart.
            const float brightest = std::max({red, green, blue});
            const float wanted = kLeastBright + (1.0f - kLeastBright) * brightest;
            if (brightest > 0.02f) {
                const float lift = wanted / brightest;
                red *= lift;
                green *= lift;
                blue *= lift;
            } else {
                red = green = blue = wanted;
            }
        };
        out.spots.reserve(bobs_.landed().size() + bobs_.loose().size());
        for (const Landed& dot : bobs_.landed()) {
            Spot spot;
            spot.x = dot.x;
            spot.y = dot.y;
            colourOf(dot.rest, spot.red, spot.green, spot.blue);
            out.spots.push_back(spot);
        }
        for (const Loose& b : bobs_.loose()) {
            Trace trace;
            trace.points = b.trail;
            // (The trail has a point for every so far the bob has gone: the bob itself is on from its last.)
            if (std::isfinite(b.bob.x) && std::isfinite(b.bob.y) && (b.bob.x != b.trail.back().x || b.bob.y != b.trail.back().y))
                trace.points.push_back({b.bob.x, b.bob.y});
            trace.head = true;
            trace.strength = b.still ? static_cast<float>(std::max(1.0 - b.stillFor / kStillFor, 0.0)) : 1.0f;
            // Loose, a bob and its trail are pale. From the moment a hollow has it they have that
            // place's colour: it can no longer end anywhere else.
            trace.red = trace.green = 0.93f;
            trace.blue = 0.96f;
            if (b.rest >= 0) colourOf(b.rest, trace.red, trace.green, trace.blue);
            out.lines.push_back(std::move(trace));
            // Where it was let go: a ring until it has stopped, when the dot takes over.
            if (b.fair && !b.still) {
                Spot start;
                start.x = b.startX;
                start.y = b.startY;
                start.red = trace.red;
                start.green = trace.green;
                start.blue = trace.blue;
                start.hollow = true;
                out.spots.push_back(start);
            }
        }
    }

    void pressedAt(Scene& scene, const std::string& button, const Probe& probe) const override {
        if (button == "clear") {
            bobs_.clear();
            return;
        }
        if (button == "shower") {
            // A dozen at once, scattered over the part of the table that is in view.
            if (!pendulums(scene)) return;
            const Table& table = tableNow(scene);
            const Point2D centre = centreOf(scene.view);
            const double halfTall = scene.view.height * 0.5, halfWide = halfTall * aspect_ * 0.62;  // (clear of the panels)
            const double left = std::max(centre.x - halfWide, -kShowerReach), right = std::min(centre.x + halfWide, kShowerReach);
            const double bottom = std::max(centre.y - halfTall * 0.9, -kShowerReach),
                         top = std::min(centre.y + halfTall * 0.9, kShowerReach);
            if (!(left < right) || !(bottom < top)) return;  // (the view is off the table)
            std::uniform_real_distribution<double> across(left, right), up(bottom, top);
            for (int i = 0; i < kMostBobs; ++i) {
                const double x = across(dice_), y = up(dice_);
                bobs_.letGo(table, x, y);
            }
            return;
        }
        if (button == "ring") {  // back in the ring the settings describe
            scene.params["placed"] = 0.0;
            return;
        }
        if (button == "add") {
            const Table table = tableOf(scene);
            if (table.count >= kMostMagnets) return;
            place(scene);
            // Where the held point is, if one is held; otherwise in whichever of a few places has
            // the most room round it.
            Point2D at{0.0, 0.0};
            if (probe.held && std::isfinite(probe.x) && std::isfinite(probe.y)) {
                at = {probe.x, probe.y};
            } else {
                double most = -1e9;
                for (int ring = 0; ring < 3; ++ring)
                    for (int spoke = 0; spoke < (ring == 0 ? 1 : 12); ++spoke) {
                        const double angle = 6.283185307179586 * (spoke + 0.5 * ring) / 12.0, radius = 0.75 * ring;
                        const Point2D here{radius * std::cos(angle), radius * std::sin(angle)};
                        double room = 1e9;
                        for (int i = 0; i < table.count; ++i)
                            room = std::min(room, std::hypot(here.x - table.magnets[i].x, here.y - table.magnets[i].y));
                        // (Nearer the middle for choice: it is where the eye is.)
                        if (room - 0.3 * radius > most + 1e-9) {
                            most = room - 0.3 * radius;
                            at = here;
                        }
                    }
            }
            scene.params[magnetId(table.count, "x")] = std::min(std::max(at.x, -kTableReach), kTableReach);
            scene.params[magnetId(table.count, "y")] = std::min(std::max(at.y, -kTableReach), kTableReach);
            scene.params[magnetId(table.count, "push")] = 0.0;
            scene.params[magnetId(table.count, "strong")] = 0.0;
            scene.params["count"] = table.count + 1;
            return;
        }
        if (button != "letGo") return;
        if (swinging(scene)) {  // pressed again: enough
            scene.params["swinging"] = 0.0;
            return;
        }
        const bool held = probe.held && std::isfinite(probe.x) && std::isfinite(probe.y);
        scene.params["startX"] = held ? probe.x : kStartX;
        scene.params["startY"] = held ? probe.y : kStartY;
        scene.params["swung"] = 0.0;
        scene.params["swinging"] = 1.0;
        tidy(scene);
    }

    bool animate(Scene& scene, double seconds) override {
        if (pendulums(scene)) {
            if (!(seconds > 0.0)) return false;
            const Table& table = tableNow(scene);
            const double shown = std::min(seconds, 0.1);
            return bobs_.step(table, worked(scene).plan, shown * kPace, shown);
        }
        if (!swinging(scene) || !(seconds > 0.0)) return false;
        const double swung = std::max(scene.param("swung", 0.0), 0.0) + std::min(seconds, 0.1) * kPace;
        scene.params["swung"] = swung;
        // It is over a little after the bob has stopped.
        if (swung > stopsAfter(scene) + kLinger) scene.params["swinging"] = 0.0;
        return true;
    }

    Readout readout(const Scene& scene) const override {
        Readout readout;
        const Worked& w = worked(scene);
        if (w.plan.restCount == 1)
            readout.lines.push_back("Every bob ends in the same place.");
        else
            readout.lines.push_back(std::to_string(w.plan.restCount) + " places a bob can come to rest.");
        if (pendulums(scene)) {
            tableNow(scene);
            const int swinging = bobs_.swinging();
            const size_t landed = bobs_.landed().size();
            const int together = togetherOf(scene);
            std::string line = together > 1 ? "Click the table to let " + std::to_string(together) + " bobs go together."
                                            : std::string("Click the table to let a bob go.");
            if (swinging > 0) line += " " + std::to_string(swinging) + " swinging.";
            if (landed > 0) line += " " + std::to_string(landed) + (landed == 1 ? " has come to rest." : " have come to rest.");
            readout.lines.push_back(line);
            // The last cluster: how far apart its bobs began, and are, and where they ended.
            const Cluster& cluster = bobs_.cluster();
            if (cluster.id != 0) {
                std::string words =
                    "The last " + std::to_string(cluster.count) + " let go together began " + lengthText(cluster.across) + " apart";
                const int places = static_cast<int>(cluster.places.size());
                if (!cluster.over()) {
                    words += ", and are now " + lengthText(cluster.apart) + " apart.";
                } else if (cluster.taken >= cluster.count) {
                    words += ", and were taken off the table to make room before any came to rest.";
                } else if (cluster.taken > 0) {
                    // (Some were taken off to make room for others before they stopped.)
                    words += ". " + std::to_string(cluster.stopped) + " of them came to rest";
                    if (places > 1) words += ", in " + std::to_string(places) + " different places";
                    if (places == 1 && cluster.stopped > 1) words += ", in the same place";
                    if (places == 0) words += ", though no magnet caught them";
                    words += "; the others were taken off the table to make room.";
                } else if (places > 1) {
                    words += ", and came to rest in " + std::to_string(places) + " different places.";
                } else if (places == 1) {
                    words += ", and all came to rest in the same place.";
                } else {
                    words += ". No magnet caught any of them.";
                }
                readout.lines.push_back(words);
                if (cluster.lately.size() >= 2) {
                    readout.graph = cluster.lately;
                    readout.graphCaption = "how far apart they were, from when they were let go";
                }
            }
        }
        // Magnets that the wheel has made stronger or weaker than the Pull setting says.
        if (placed(scene)) {
            std::string strengths;
            const int count = tableOf(scene).count;
            for (int i = 0; i < count; ++i) {
                const double notches = within(scene, magnetId(i, "strong").c_str(), -kMostNotches, kMostNotches, 0.0);
                if (notches == 0.0) continue;
                char text[64];
                std::snprintf(text, sizeof(text), "%smagnet %d is %.2f times as strong as the rest", strengths.empty() ? "" : ", ", i + 1,
                              std::pow(kNotchStronger, notches));
                strengths += text;
            }
            if (!strengths.empty()) {
                strengths[0] = 'M';
                readout.lines.push_back(strengths + ".");
            }
        }
        readout.lines.push_back(
            "Drag a magnet to move it. Roll the wheel over one (or hold + or -) to make it stronger or weaker. A click turns it over, so "
            "that it pushes; a right-click takes it away.");
        return readout;
    }

private:
    static bool swinging(const Scene& scene) { return scene.param("swinging", 0.0) >= 0.5 && !pendulums(scene); }
    static int togetherOf(const Scene& scene) { return static_cast<int>(std::lround(within(scene, "together", 1.0, kMostBobs, 1.0))); }
    static bool pendulums(const Scene& scene) { return std::lround(within(scene, "show", 0.0, kShows - 1.0, 0.0)) == kPendulums; }

    // The scene's table, as the bobs in the air are to feel it. If it is not the one they were
    // last moved over, they are told: the dots belonged to the old one.
    const Table& tableNow(const Scene& scene) const {
        const Worked& w = worked(scene);
        const uint64_t key = hashOf(&w.constants, sizeof(w.constants), 7);
        if (key != bobsKey_) {
            if (bobsKey_ != 0) bobs_.tableChanged(w.table);
            bobsKey_ = key;
        }
        return w.table;
    }

    // How long a bob let go from the scene's starting place swings before it has all but stopped.
    double stopsAfter(const Scene& scene) const {
        const Worked& w = worked(scene);
        const double x = scene.param("startX", kStartX), y = scene.param("startY", kStartY);
        const uint64_t key = hashOf(&w.constants, sizeof(w.constants), 0) ^ hashOf(&x, sizeof(x), 1) ^ hashOf(&y, sizeof(y), 2);
        if (key != stopKey_ || stopTime_ < 0.0) {
            std::vector<Bob> path;
            stopTime_ = std::isfinite(x) && std::isfinite(y) ? pathOf(w.table, w.plan, x, y, kLongestPath, 1 << 30, path) : 0.0;
            stopKey_ = key;
        }
        return stopTime_;
    }

    // A scene's settings, worked out (and kept until they change: finding the hill's level places
    // takes a moment).
    const Worked& worked(const Scene& scene) const {
        // As the card will have it: places, pulls and the rest in single precision.
        Table table = tableOf(scene);
        for (int i = 0; i < table.count; ++i) {
            table.magnets[i].x = static_cast<float>(table.magnets[i].x);
            table.magnets[i].y = static_cast<float>(table.magnets[i].y);
            table.magnets[i].pull = static_cast<float>(table.magnets[i].pull);
        }
        table.height = static_cast<float>(table.height);
        table.spring = static_cast<float>(table.spring);
        table.friction = static_cast<float>(table.friction);
        table.spread = spreadOf(table);
        double key[kKeyNumbers] = {};
        key[0] = table.count;
        key[1] = table.height;
        key[2] = table.spring;
        key[3] = table.friction;
        for (int i = 0; i < table.count; ++i) {
            key[4 + 3 * i] = table.magnets[i].x;
            key[5 + 3 * i] = table.magnets[i].y;
            key[6 + 3 * i] = table.magnets[i].pull;
        }
        if (std::memcmp(key, worked_.key, sizeof(key)) == 0) return worked_;
        Worked w;
        std::memcpy(w.key, key, sizeof(key));
        const float height2 = static_cast<float>(table.height * table.height);
        table.height = std::sqrt(static_cast<double>(height2));
        Plan plan = planFor(table);
        plan.dt = static_cast<float>(plan.dt);
        plan.timeScale = static_cast<float>(plan.timeScale);
        Constants& c = w.constants;
        for (int i = 0; i < table.count; ++i) {
            c.magnets[i][0] = static_cast<float>(table.magnets[i].x);
            c.magnets[i][1] = static_cast<float>(table.magnets[i].y);
            c.magnets[i][2] = static_cast<float>(table.magnets[i].pull);
        }
        for (int i = 0; i < plan.restCount; ++i) {
            Rest& rest = plan.rests[i];
            c.rests[i][0] = static_cast<float>(rest.x);
            c.rests[i][1] = static_cast<float>(rest.y);
            c.rests[i][2] = static_cast<float>(rest.rim);
            c.rests[i][3] = static_cast<float>(rest.reach2);
            c.restsMore[i][0] = static_cast<float>(rest.perDepth);
            rest.x = c.rests[i][0];
            rest.y = c.rests[i][1];
            rest.rim = c.rests[i][2];
            rest.reach2 = c.rests[i][3];
            rest.reach = std::sqrt(rest.reach2);
            rest.perDepth = c.restsMore[i][0];
            plan.highestRim = i == 0 ? rest.rim : std::max(plan.highestRim, rest.rim);
        }
        c.magnetCount = static_cast<uint32_t>(table.count);
        c.restCount = static_cast<uint32_t>(plan.restCount);
        c.steps = static_cast<uint32_t>(plan.steps);
        c.dt = static_cast<float>(plan.dt);
        c.height2 = height2;
        c.spring = static_cast<float>(table.spring);
        c.friction = static_cast<float>(table.friction);
        c.highestRim = static_cast<float>(plan.highestRim);
        c.timeScale = static_cast<float>(plan.timeScale);
        w.table = table;
        w.plan = plan;
        worked_ = w;
        return worked_;
    }

    FieldJob job(RenderContext& context, const Scene& scene, int width, int height) {
        if (library_ != &context.shaders) {  // first use: fetch the shaders
            library_ = &context.shaders;
            const char* file = "modules/magnets/field.hlsl";
            plain_ = context.shaders.pixel(file);
            // (The double-precision sums divide, which only cards with the fuller set of double
            // instructions can do.)
            fine_ = context.gpu.doubles() && context.gpu.extendedDoubles() ? context.shaders.pixel(file, "main", {{"UC_DOUBLE", "1"}})
                                                                           : nullptr;
            for (FieldCanvas& each : canvas_) each = FieldCanvas{};
            whole_ = context.shaders.vertex("modules/magnets/dim.hlsl", "wholeVertex");
            dim_ = context.shaders.pixel("modules/magnets/dim.hlsl", "dimPixel");
            dimConstants_ = context.gpu.createConstants(sizeof(DimConstants));
        }
        const Worked& w = worked(scene);
        constants_ = w.constants;
        const bool fine = fine_ && scene.view.pixelSize(std::max(height, 1)) < kSingleFinest;

        FieldJob job;
        job.view = scene.view;
        job.width = width;
        job.height = height;
        job.shader = fine ? fine_ : plain_;
        job.shaderDouble = fine_;
        // A view too fine for single precision, on graphics without double precision (or without
        // the division these sums need in it): the processor does the sums.
        if (!fine_ && scene.view.pixelSize(std::max(height, 1)) < kSingleFinest)
            job.onProcessor = [table = w.table, plan = w.plan](double x, double y) { return fieldValue(table, plan, x, y); };
        job.constants = &constants_;
        job.constantsBytes = sizeof(constants_);
        job.settings = hashOf(&constants_, sizeof(constants_), fine ? 1 : 0);
        // Most bobs are caught long before the time runs out; double precision is several times the work.
        job.costPerPixel = 0.3 * w.plan.steps * (2.0 + 3.0 * w.table.count) * (fine ? 6.0 : 1.0);
        job.colour = scene.colour;
        // Each resting place's colours start a further share of the way round the palette, and run
        // on from there with the time it took.
        job.colourGroupSize = kGroup;
        job.colourGroupShift = 1.0f / static_cast<float>(std::max(w.plan.restCount, 1));
        job.colourDensity = 0.012f;
        job.colourGroupFade = 9.0f;
        return job;
    }

    void declareParams() {
        ParamSpec show;
        show.id = "show";
        show.label = "Show";
        show.help =
            "The map: every place coloured by the magnet a bob let go there ends over. Pendulums: click the table to let a bob "
            "go from there, as many as a dozen at once, and watch each swing until a magnet has it. Each leaves a dot where it "
            "started, in its magnet's colour: enough of them and you have drawn the map yourself.";
        show.kind = ParamSpec::Kind::Choice;
        show.choices = {"The map", "Pendulums"};
        show.highest = kShows - 1.0;
        show.aboutView = true;
        params_.push_back(show);

        ParamSpec shower;
        shower.id = "shower";
        shower.label = "Let twelve go";
        shower.help = "Lets a dozen bobs go at once, from places scattered over the part of the table in view.";
        shower.kind = ParamSpec::Kind::Button;
        shower.showWith = "show";
        shower.showWithValue = kPendulums;
        params_.push_back(shower);

        ParamSpec together;
        together.id = "together";
        together.label = "Let go together";
        together.help =
            "How many bobs a click lets go, from almost the same spot: a few pixels across. Well inside a colour they stay "
            "together. Near a border they swing as one for a while and then part company.";
        together.kind = ParamSpec::Kind::Whole;
        together.lowest = 1.0;
        together.highest = kMostBobs;
        together.start = 1.0;
        together.showWith = "show";
        together.showWithValue = kPendulums;
        together.aboutView = true;  // (it changes what a click does, not the picture)
        params_.push_back(together);

        ParamSpec clear;
        clear.id = "clear";
        clear.label = "Clear the table";
        clear.help =
            "Takes away the bobs and the dots they have left. (Moving a magnet clears the dots too: they were for the table as it was.)";
        clear.kind = ParamSpec::Kind::Button;
        clear.showWith = "show";
        clear.showWithValue = kPendulums;
        params_.push_back(clear);

        ParamSpec mapShare;
        mapShare.id = "mapShare";
        mapShare.label = "Map behind";
        mapShare.help = "How strongly the map shows behind the pendulums. At 0 the table is dark, and the dots are all there is of it.";
        mapShare.lowest = 0.0;
        mapShare.highest = 1.0;
        mapShare.start = 0.3;
        mapShare.aboutView = true;
        mapShare.showWith = "show";
        mapShare.showWithValue = kPendulums;
        params_.push_back(mapShare);

        ParamSpec magnets;
        magnets.id = "magnets";
        magnets.label = "Magnets";
        magnets.help = "How many magnets stand in the ring.";
        magnets.kind = ParamSpec::Kind::Whole;
        magnets.lowest = 2.0;
        magnets.highest = 6.0;
        magnets.start = 3.0;
        magnets.showWith = "placed";  // (the ring's settings, while the magnets are in their ring)
        params_.push_back(magnets);

        ParamSpec middle;
        middle.id = "middle";
        middle.label = "In the middle";
        middle.help = "Another magnet in the middle of the ring: one that pulls the bob like the rest, or one that pushes it away.";
        middle.kind = ParamSpec::Kind::Choice;
        middle.choices = {"Nothing", "A magnet that pulls", "A magnet that pushes"};
        middle.highest = kMiddles - 1.0;
        middle.showWith = "placed";
        params_.push_back(middle);

        ParamSpec add;
        add.id = "add";
        add.label = "Add a magnet";
        add.help =
            "Puts another magnet on the table, up to eight: at the point you have clicked, if one is held, or else where "
            "there is most room. Drag it where you want it.";
        add.kind = ParamSpec::Kind::Button;
        params_.push_back(add);

        ParamSpec ring;
        ring.id = "ring";
        ring.label = "Back in a ring";
        ring.help = "Puts the magnets back in a ring, and brings back the two settings that say how many there are.";
        ring.kind = ParamSpec::Kind::Button;
        ring.showWith = "placed";
        ring.showWithValue = 1.0;
        params_.push_back(ring);

        ParamSpec height;
        height.id = "height";
        height.label = "Height";
        height.help = "How high the bob swings above the magnets. Lower, and each magnet's hold is tighter and stronger.";
        height.lowest = 0.15;
        height.highest = 1.0;
        height.start = 0.3;
        params_.push_back(height);

        ParamSpec pull;
        pull.id = "pull";
        pull.label = "Pull";
        pull.help = "How strong the magnets are.";
        pull.lowest = 0.25;
        pull.highest = 3.0;
        pull.start = 1.0;
        pull.logarithmic = true;
        params_.push_back(pull);

        ParamSpec gravity;
        gravity.id = "gravity";
        gravity.label = "Gravity";
        gravity.help = "How strongly the pendulum is pulled back to hang straight down, over the middle of the ring.";
        gravity.lowest = 0.1;
        gravity.highest = 2.0;
        gravity.start = 0.5;
        params_.push_back(gravity);

        ParamSpec friction;
        friction.id = "friction";
        friction.label = "Friction";
        friction.help = "How quickly the bob loses its swing. Less, and it wanders for longer before a magnet catches it.";
        friction.lowest = 0.05;
        friction.highest = 1.0;
        friction.start = 0.2;
        friction.logarithmic = true;
        params_.push_back(friction);

        ParamSpec letGo;
        letGo.id = "letGo";
        letGo.label = "Let it go";
        letGo.help =
            "Lets one bob go and shows it swinging in its own time: from the point you are holding (click the picture with "
            "\"Path of the bob\" ticked to hold one), or else from a place of the program's choosing. Press again to stop.";
        letGo.kind = ParamSpec::Kind::Button;
        letGo.showWith = "show";  // (with the map: among the pendulums a click does this)
        params_.push_back(letGo);

        // Kept in the scene with no controls of their own: whether a bob is swinging, for how long it
        // has been (in its own time), and where it was let go.
        ParamSpec swingingSpec;
        swingingSpec.id = "swinging";
        swingingSpec.label = "Swinging";
        swingingSpec.kind = ParamSpec::Kind::Toggle;
        swingingSpec.hidden = true;
        swingingSpec.aboutView = true;
        params_.push_back(swingingSpec);

        // Where the magnets are, once they have been moved by hand: none of these has a control.
        ParamSpec placedSpec;
        placedSpec.id = "placed";
        placedSpec.label = "Placed by hand";
        placedSpec.kind = ParamSpec::Kind::Toggle;
        placedSpec.hidden = true;
        params_.push_back(placedSpec);
        ParamSpec count;
        count.id = "count";
        count.label = "Placed magnets";
        count.kind = ParamSpec::Kind::Whole;
        count.lowest = 1.0;
        count.highest = kMostMagnets;
        count.start = 3.0;
        count.hidden = true;
        params_.push_back(count);
        for (int i = 0; i < kMostMagnets; ++i) {
            for (const char* what : {"x", "y", "push", "strong"}) {
                ParamSpec spec;
                spec.id = magnetId(i, what);
                spec.label = spec.id;
                spec.hidden = true;
                if (std::strcmp(what, "push") == 0) {
                    spec.kind = ParamSpec::Kind::Toggle;
                } else if (std::strcmp(what, "strong") == 0) {
                    spec.lowest = -kMostNotches;
                    spec.highest = kMostNotches;
                } else {
                    spec.lowest = -kTableReach;
                    spec.highest = kTableReach;
                }
                params_.push_back(spec);
            }
        }

        ParamSpec swung;
        swung.id = "swung";
        swung.label = "Swung for";
        swung.highest = 1e6;
        swung.hidden = true;
        swung.aboutView = true;
        params_.push_back(swung);

        for (const char* id : {"startX", "startY"}) {
            ParamSpec start;
            start.id = id;
            start.label = id;
            start.lowest = -1e3;
            start.highest = 1e3;
            start.start = std::strcmp(id, "startX") == 0 ? kStartX : kStartY;
            start.hidden = true;
            start.aboutView = true;
            params_.push_back(start);
        }
    }

    ModuleInfo info_{
        "magnets", "Magnets and pendulum",
        "A pendulum swings over magnets and comes to rest over one. The picture is which one, for every place it could start."};
    std::vector<ParamSpec> params_;
    FieldCanvas& canvas(int surface) { return canvas_[surface >= 0 && surface < Frame::kSurfaces ? surface : 0]; }
    FieldCanvas canvas_[Frame::kSurfaces];
    Constants constants_{};
    bool onProcessor_[Frame::kSurfaces] = {};  // each picture, as last drawn, was worked out on the processor
    mutable Worked worked_;
    mutable uint64_t stopKey_ = 0;
    mutable double stopTime_ = -1.0;
    // The pendulums let go by hand. They are not part of the scene: a bookmark or a saved
    // picture is of the table, and the table starts empty.
    mutable Bobs bobs_;
    mutable uint64_t bobsKey_ = 0;
    mutable std::mt19937_64 dice_{20261228};
    double phase_ = 0.0;          // how far the colours had cycled in the window's last picture
    double aspect_ = 16.0 / 9.0;  // and that picture's shape
    mutable Palette palette_;
    mutable std::string paletteKey_;
    VertexShader* whole_ = nullptr;
    PixelShader* dim_ = nullptr;
    ComPtr<ID3D11Buffer> dimConstants_;
    const ShaderLibrary* library_ = nullptr;
    PixelShader* plain_ = nullptr;
    PixelShader* fine_ = nullptr;
};

}  // namespace
}  // namespace uc::modules::magnets

namespace uc::modules {

void register_magnets(ModuleRegistry& registry) {
    registry.add(std::make_unique<magnets::MagnetsModule>());
}

}  // namespace uc::modules
