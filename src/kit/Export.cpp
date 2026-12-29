#include "kit/Export.h"

#include "core/Log.h"

#include <algorithm>
#include <cmath>
#include <new>

namespace uc {

namespace {

// Rows are handed on a slice at a time, sized to the time the caller has to spare: packing them into
// a PNG takes a while (very roughly this many pixels a second), and a window that is being flown around
// should not stutter while a wide band is written.
const double kPixelsPackedASecond = 20e6;
const double kFewestPixelsAStep = 40'000, kMostPixelsAStep = 1'500'000;
// A drawn tile is averaged down about this many points at a time, with a look at the clock between.
const int kPointsAveragedAtOnce = 250'000;
// One row of tiles is held in memory before it is written. For a very wide picture the tiles are made
// shorter so that the row stays within this many pixels (4 bytes each).
const long long kMostPixelsInABand = 48'000'000;

double now() {
    static LARGE_INTEGER frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / static_cast<double>(frequency.QuadPart);
}

// A stored colour value (0 to 255, the sRGB curve) as an amount of light (0 to 1), and back.
struct LightTables {
    // The darkest tones, where the stored value changes fastest with the light, have a table of their own.
    static constexpr float kDarkBelow = 0.02f;
    static constexpr int kSteps = 4096;
    float toLight[256];
    uint8_t fromLight[kSteps + 1];
    uint8_t fromDarkLight[kSteps + 1];
    static uint8_t exactly(double light) {
        const double v = light <= 0.0031308 ? light * 12.92 : 1.055 * std::pow(light, 1.0 / 2.4) - 0.055;
        return static_cast<uint8_t>(std::min(255.0, std::max(0.0, std::round(v * 255.0))));
    }
    LightTables() {
        for (int i = 0; i < 256; ++i) {
            const double v = i / 255.0;
            toLight[i] = static_cast<float>(v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4));
        }
        for (int i = 0; i <= kSteps; ++i) {
            fromLight[i] = exactly(static_cast<double>(i) / kSteps);
            fromDarkLight[i] = exactly(static_cast<double>(i) / kSteps * kDarkBelow);
        }
    }
    // Each table has 4096 steps: finer than the stored values can show, the dark one by sixty times
    // even at black, where a step of it is a sixtieth of a stored value. (The dark tones were once
    // worked out exactly, with a power for every pixel: a picture that is mostly dark, as an
    // attractor's is, then took ten times as long to smooth as to draw.)
    uint8_t stored(float light) const {
        if (light <= 0.0f) return 0;
        if (light >= 1.0f) return 255;
        if (light < kDarkBelow) return fromDarkLight[static_cast<int>(light * (kSteps / kDarkBelow) + 0.5f)];
        return fromLight[static_cast<int>(light * static_cast<float>(kSteps) + 0.5f)];
    }
};

const LightTables& lightTables() {
    static const LightTables tables;
    return tables;
}

}  // namespace

ExportPlan planExport(int width, int height, int samples, int mostSamplesASide) {
    ExportPlan plan;
    if (width <= 0 || height <= 0 || samples <= 0 || mostSamplesASide < samples) return plan;
    plan.width = width;
    plan.height = height;
    plan.samples = samples;
    const int most = mostSamplesASide / samples;  // a tile's largest side in finished pixels
    const int mostRows = static_cast<int>(std::min<long long>(most, std::max<long long>(1, kMostPixelsInABand / width)));
    plan.across = (width + most - 1) / most;
    plan.down = (height + mostRows - 1) / mostRows;
    // Equal tiles, as small as still cover the picture: far less is drawn past the edges than with
    // tiles of the largest size.
    plan.tileWidth = (width + plan.across - 1) / plan.across;
    plan.tileHeight = (height + plan.down - 1) / plan.down;
    return plan;
}

View2D tileView(const View2D& whole, int width, int height, int left, int top, int tileWidth, int tileHeight) {
    const double pixel = whole.pixelSize(height);
    View2D view = whole;  // (measured from the same origin, deep or not)
    view.x = whole.x + (left + tileWidth * 0.5 - width * 0.5) * pixel;
    view.y = whole.y - (top + tileHeight * 0.5 - height * 0.5) * pixel;  // rows run down, y runs up
    view.height = tileHeight * pixel;
    return view;
}

Scene withChoicesFixed(const Module& module, const Scene& scene) {
    Scene fixed = scene;
    for (const ParamSpec& spec : module.params())
        if (spec.automatic && !spec.suitsPicture) fixed.params[spec.id] = module.effective(scene, spec.id);
    return fixed;
}

void averageDown(const uint8_t* from, int fromWidth, int samples, uint8_t* to, int toStride, int width, int height) {
    if (samples <= 1) {
        for (int y = 0; y < height; ++y)
            std::copy(from + static_cast<size_t>(y) * fromWidth * 4, from + (static_cast<size_t>(y) * fromWidth + width) * 4,
                      to + static_cast<size_t>(y) * toStride);
        return;
    }
    const LightTables& tables = lightTables();
    const float share = 1.0f / static_cast<float>(samples * samples);
    for (int y = 0; y < height; ++y) {
        uint8_t* out = to + static_cast<size_t>(y) * toStride;
        for (int x = 0; x < width; ++x) {
            float r = 0.0f, g = 0.0f, b = 0.0f;
            for (int sy = 0; sy < samples; ++sy) {
                const uint8_t* in = from + ((static_cast<size_t>(y) * samples + sy) * fromWidth + static_cast<size_t>(x) * samples) * 4;
                for (int sx = 0; sx < samples; ++sx, in += 4) {
                    r += tables.toLight[in[0]];
                    g += tables.toLight[in[1]];
                    b += tables.toLight[in[2]];
                }
            }
            out[x * 4 + 0] = tables.stored(r * share);
            out[x * 4 + 1] = tables.stored(g * share);
            out[x * 4 + 2] = tables.stored(b * share);
            out[x * 4 + 3] = 255;
        }
    }
}

bool TiledExport::begin(Module& module, const Scene& scene, int width, int height, int samples, double colourPhase, int surface,
                        int mostSamplesASide, Sink sink) {
    stop();
    if (module.smoothsItself()) samples = 1;
    plan_ = planExport(width, height, samples, mostSamplesASide);
    error_.clear();
    if (!plan_.ok() || !sink || surface < 0 || surface >= Frame::kSurfaces) {
        error_ = "the picture's size is not usable";
        state_ = State::Failed;
        return false;
    }
    module_ = &module;
    scene_ = withChoicesFixed(module, scene);
    colourPhase_ = colourPhase;
    surface_ = surface;
    sink_ = std::move(sink);
    tile_ = 0;
    bandRows_ = 0;
    rowsSent_ = -1;
    averaged_ = -1;
    try {
        band_.assign(static_cast<size_t>(plan_.width) * plan_.tileHeight * 4, 0);
    } catch (const std::bad_alloc&) {
        fail("there is not enough memory for a picture this wide");
        return false;
    }
    state_ = State::Working;
    return true;
}

void TiledExport::stop() {
    state_ = State::Idle;
    module_ = nullptr;
    sink_ = nullptr;
    target_ = Texture{};
    tilePixels_ = {};
    band_ = {};
}

void TiledExport::fail(const std::string& why) {
    stop();
    error_ = why;
    state_ = State::Failed;
    log::error("export: %s", why.c_str());
}

double TiledExport::progress() const {
    if (state_ == State::Done) return 1.0;
    if (!plan_.ok()) return 0.0;
    return std::min(1.0, static_cast<double>(tile_) / plan_.tiles());
}

// Draws (or carries on drawing) the next tile. True when it is finished and in the band.
bool TiledExport::drawTile(RenderContext& context, double seconds) {
    const double start = now();
    const int samples = plan_.samples;
    const int sampleWidth = plan_.tileWidth * samples, sampleHeight = plan_.tileHeight * samples;
    if (!target_ || target_.width != sampleWidth || target_.height != sampleHeight) {
        target_ = context.gpu.createTexture(sampleWidth, sampleHeight, DXGI_FORMAT_R8G8B8A8_UNORM);
        if (!target_) {
            fail("the graphics card could not make room for a piece of the picture");
            return false;
        }
    }
    const int column = tile_ % plan_.across, row = tile_ / plan_.across;
    const int left = column * plan_.tileWidth, top = row * plan_.tileHeight;

    if (averaged_ < 0) {
        // A flat picture's tile gets a view of its own. A picture of a thing in space keeps the one
        // view, and is told which part of it this tile is.
        Scene scene = scene_;
        if (module_->viewKind(scene_) == ViewKind::Plane)
            scene.view = tileView(scene_.view, plan_.width, plan_.height, left, top, plan_.tileWidth, plan_.tileHeight);
        Frame frame;
        frame.crop.left = static_cast<double>(left) / plan_.width;
        frame.crop.top = static_cast<double>(top) / plan_.height;
        frame.crop.width = static_cast<double>(plan_.tileWidth) / plan_.width;
        frame.crop.height = static_cast<double>(plan_.tileHeight) / plan_.height;
        frame.target = target_.target.Get();
        frame.width = sampleWidth;
        frame.height = sampleHeight;
        frame.budgetSeconds = std::max(seconds, 0.001);
        frame.colourPhase = colourPhase_;
        frame.surface = surface_;
        frame.sharpOnly = true;
        const Drawn drawn = module_->render(context, scene, frame);
        if (drawn == Drawn::Failed) {
            fail(context.gpu.lost() ? "the graphics device was lost part-way" : "a piece of the picture could not be drawn (see the log)");
            return false;
        }
        if (drawn == Drawn::Unfinished) return false;

        if (!context.gpu.read(target_, tilePixels_) || tilePixels_.size() != static_cast<size_t>(sampleWidth) * sampleHeight * 4) {
            fail("a piece of the picture could not be read back from the graphics card");
            return false;
        }
        averaged_ = 0;
    }
    // The tile is drawn and read back. Averaging it down into the band is work for the processor, done
    // some rows at a time so that a large tile does not hold a frame up.
    // The last column and row may hang over the edge: only what is inside the picture is kept.
    const int keepWidth = std::min(plan_.tileWidth, plan_.width - left);
    const int keepHeight = std::min(plan_.tileHeight, plan_.height - top);
    const int rowsAtOnce = std::max(1, kPointsAveragedAtOnce / (keepWidth * samples * samples));
    while (averaged_ < keepHeight) {
        const int rows = std::min(rowsAtOnce, keepHeight - averaged_);
        averageDown(tilePixels_.data() + static_cast<size_t>(averaged_) * samples * sampleWidth * 4, sampleWidth, samples,
                    band_.data() + (static_cast<size_t>(averaged_) * plan_.width + static_cast<size_t>(left)) * 4, plan_.width * 4,
                    keepWidth, rows);
        averaged_ += rows;
        if (averaged_ < keepHeight && now() - start >= seconds) return false;
    }
    averaged_ = -1;
    bandRows_ = keepHeight;
    return true;
}

TiledExport::State TiledExport::step(RenderContext& context, double seconds) {
    if (state_ != State::Working) return state_;
    const double start = now();
    do {
        if (rowsSent_ >= 0) {
            // A finished band is on its way out, a slice at a time.
            const double pixels = std::min(std::max(seconds * kPixelsPackedASecond, kFewestPixelsAStep), kMostPixelsAStep);
            const int slice = std::max(1, static_cast<int>(pixels / plan_.width));
            const int rows = std::min(slice, bandRows_ - rowsSent_);
            if (!sink_(band_.data() + static_cast<size_t>(rowsSent_) * plan_.width * 4, rows)) {
                fail("the picture could not be written (is the disk full?)");
                return state_;
            }
            rowsSent_ += rows;
            if (rowsSent_ >= bandRows_) {
                rowsSent_ = -1;
                if (tile_ >= plan_.tiles()) {
                    stop();
                    state_ = State::Done;
                    return state_;
                }
            }
        } else {
            const double left = seconds - (now() - start);
            if (!drawTile(context, left)) {
                if (state_ != State::Working) return state_;
            } else {
                ++tile_;
                if (tile_ % plan_.across == 0) rowsSent_ = 0;  // that was the band's last tile
            }
        }
    } while (now() - start < seconds);
    return state_;
}

}  // namespace uc
