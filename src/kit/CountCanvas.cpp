// See CountCanvas.h. The points are kept as a square picture (the module's shader moves them all on
// by one go), thrown at the picture as single dots that each add one to a pixel's count
// (shaders/count_points.hlsl), and the counts are turned into colours (shaders/count_tone.hlsl).
#include "kit/CountCanvas.h"

#include "kit/Palette.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace uc {
namespace {

// The points are a square this many a side: about a million of them.
const int kSide = 1024;
const double kPointsAPass = static_cast<double>(kSide) * kSide;
// A picture is finished when a pixel would have this many points in it, were they spread evenly over
// the shape's box. (The busy places have many times more, the faint ones fewer: this sets how grainy
// the faint ones are left.)
const double kEnough = 150.0;
// ...or when this many points have been thrown at it, whichever comes first: zoomed far in, few of
// them land in the picture, and it would take all day.
const double kMostPoints = 6.0e10;
// The closer the view, the fewer of the points land in it. A view is close enough when kMostPoints
// would leave an evenly busy pixel this many, and any closer would be a picture of specks...
const double kFewestInAPixel = 60.0;
// ...and a pixel is never narrower than this share of the shape's size, whatever the shape: the
// points are kept as ordinary floats, about a ten-millionth of the shape's size apart, and nearer
// than this they would start to show as stripes.
const double kSmallestPixelShare = 3.0e-6;
// While a new count has fewer than this many points to a pixel (were they spread evenly), the last
// good picture is shown through it, so that moving the view does not flash to nothing.
const double kSolid = 25.0;
// Points carried on from a rule that has changed a little (CountJob::carriesOn) are moved on this
// many times before they are counted again.
const int kCarriedPasses = 3;
// The longest a frame spends counting while the view is moving.
const double kMovingSeconds = 0.004;
// The density (against an even spread) that is shown as brightest, at a brightness of 1.
const double kBrightest = 60.0;
// How much of the palette the range from faintest to busiest is spread over, at a Stretch of 1. The
// palettes are loops, brightest about three quarters of the way round and dark again after: so the
// busiest places get the brightest colours and not the dark ones that follow.
const double kPaletteSpan = 0.75;
const int kPaletteWidth = 1024;

// Must match the buffers in count_step.hlsli, count_points.hlsl and count_tone.hlsl.
struct StepConstants {
    uint32_t seeding;
    uint32_t turn;
    uint32_t side;
    uint32_t spare;
};
struct ViewConstants {
    float middle[2];
    float middleRest[2];
    float reach[2];
    uint32_t side;
    float tagUnit;
    float tagLowest;
    float tagSpan;
    float spare[2];
};
struct ToneConstants {
    float perBin;
    float gain;
    float top;
    float colourOffset;
    float colourSpan;
    uint32_t colourBy;
    float fresh;
    float backdropScale;
    float backdropShift[2];
    float size[2];
    float background[3];
    float spare;
};

double seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

double CountCanvas::smallestPixel(double size, double dimension) {
    // Of the points thrown, the share that lands in a view goes as the view's size to the power of
    // the shape's dimension; so does the number of pixels of a picture that the shape crosses. A
    // pixel that is `share` of the shape's size therefore gets about (points) x share^dimension.
    const double thin = std::min(std::max(dimension, 1.0), 2.0);
    const double share = std::pow(kFewestInAPixel / kMostPoints, 1.0 / thin);
    return std::max(size, 0.0) * std::max(share, kSmallestPixelShare);
}

// How many points a pixel of this picture would have had by now, were they spread evenly.
double CountCanvas::perBin(const View2D& view, int height) const {
    const double pixel = view.height / std::max(height, 1);
    return points_ * pixel * pixel / boxArea_;
}

bool CountCanvas::ready(RenderContext& context, const CountJob& job) {
    if (library_ != &context.shaders) {  // first use: fetch the shaders
        library_ = &context.shaders;
        vertex_ = context.shaders.vertex("kit/shaders/count_points.hlsl", "vertex");
        pixel_ = context.shaders.pixel("kit/shaders/count_points.hlsl", "pixel");
        tone_ = context.shaders.pixel("kit/shaders/count_tone.hlsl");
        // (Another device, if there was one before: nothing made on the old one is of use.)
        for (Texture& places : places_) places = Texture{};
        hits_ = palette_ = settled_ = shown_ = Texture{};
        placed_ = counting_ = hasShown_ = false;
        paletteName_.clear();
        stepConstants_ = context.gpu.createConstants(sizeof(StepConstants));
        viewConstants_ = context.gpu.createConstants(sizeof(ViewConstants));
        toneConstants_ = context.gpu.createConstants(sizeof(ToneConstants));
        ruleConstants_.Reset();
        ruleRoom_ = 0;
    }
    if (!job.step || !job.rule || job.ruleBytes == 0) return false;
    if (!ruleConstants_ || ruleRoom_ < job.ruleBytes) {
        ruleConstants_ = context.gpu.createConstants(job.ruleBytes);
        ruleRoom_ = job.ruleBytes;
    }
    return job.step->ok() && vertex_->ok() && pixel_->ok() && tone_->ok() && ruleConstants_ && stepConstants_ && viewConstants_ &&
           toneConstants_;
}

// Moves every point on by one go of the rule (or puts them at their starting places).
void CountCanvas::step(Gpu& gpu, const CountJob& job, bool seeding) {
    StepConstants constants{};
    constants.seeding = seeding ? 1u : 0u;
    constants.turn = pass_++;
    constants.side = kSide;
    gpu.setConstants(stepConstants_.Get(), &constants, sizeof(constants));
    gpu.setConstants(ruleConstants_.Get(), rule_.data(), rule_.size());
    ID3D11DeviceContext* device = gpu.context();
    ID3D11Buffer* buffers[2] = {ruleConstants_.Get(), stepConstants_.Get()};
    device->PSSetConstantBuffers(0, 2, buffers);
    ID3D11ShaderResourceView* before = places_[now_].resource.Get();
    device->PSSetShaderResources(0, 1, &before);
    const int next = 1 - now_;
    gpu.drawRect(places_[next].target.Get(), {0, 0, kSide, kSide}, job.step->shader.Get());
    ID3D11ShaderResourceView* none = nullptr;
    device->PSSetShaderResources(0, 1, &none);
    device->OMSetRenderTargets(0, nullptr, nullptr);  // so that what was just drawn into can be read
    now_ = next;
}

// Brings the count into line with the job and the view, and carries it on for about `budget`
// seconds. `restart` places the points afresh if the count has to start again.
bool CountCanvas::count(Gpu& gpu, const CountJob& job, const View2D& view, int width, int height, double budget, bool restart) {
    for (Texture& places : places_) {
        if (!places) {
            places = gpu.createTexture(kSide, kSide, DXGI_FORMAT_R32G32B32A32_FLOAT);
            placed_ = false;
            if (!places) return false;
        }
    }
    if (!hits_ || hits_.width != width || hits_.height != height) {
        // Two numbers a pixel (the count, and the third numbers' total) where the card can add into
        // that; otherwise four, with two unused.
        hits_ = gpu.createTexture(width, height,
                                  gpu.addsInto(DXGI_FORMAT_R32G32_FLOAT) ? DXGI_FORMAT_R32G32_FLOAT : DXGI_FORMAT_R32G32B32A32_FLOAT);
        counting_ = false;
        if (!hits_) return false;
    }
    // The clock starts here: placing the points is paid for out of the same allowance as the counting.
    const double start = seconds();
    bool settledNow = false;
    const bool sameRule = rule_.size() == job.ruleBytes && std::memcmp(rule_.data(), job.rule, job.ruleBytes) == 0;
    const bool another = !placed_ || !sameRule || (restart && !settled_);
    const bool again = another || !counting_ || view_ != view;
    boxArea_ = job.boxArea > 0.0 ? job.boxArea : 1.0;
    if (another) hasShown_ = false;  // the last picture kept was of something else
    const bool carried = another && job.carriesOn && placed_ && !restart;
    if (another) {
        rule_.assign(static_cast<const uint8_t*>(job.rule), static_cast<const uint8_t*>(job.rule) + job.ruleBytes);
        if (!carried) {
            pass_ = 0;
            step(gpu, job, true);
        }
        const int settling = carried ? std::min(job.settlingPasses, kCarriedPasses) : job.settlingPasses;
        for (int i = 0; i < settling; ++i) step(gpu, job, false);
        gpu.finish();  // so that the time this took is known before any counting is begun
        placed_ = true;
        settledNow = true;
        // A saved picture starts every tile from these same points: kept, so that settling them is
        // paid for once and not at every tile.
        if (restart) {
            if (!settled_) settled_ = gpu.createTexture(kSide, kSide, DXGI_FORMAT_R32G32B32A32_FLOAT);
            if (!settled_) return false;
            gpu.context()->CopyResource(settled_.texture.Get(), places_[now_].texture.Get());
            settledPass_ = pass_;
        }
    } else if (again && restart) {
        gpu.context()->CopyResource(places_[now_].texture.Get(), settled_.texture.Get());
        pass_ = settledPass_;  // (a rule that throws dice throws the same ones again)
    }
    if (again) {
        const float nothing[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        gpu.context()->ClearRenderTargetView(hits_.target.Get(), nothing);
        view_ = view;
        points_ = 0.0;
        counting_ = true;
        // How long a pass takes goes by how many of the points land in the picture, which has just
        // changed: feel the way again from a few passes at once. (Not when the points were carried
        // on: the picture is nearly the one before, and a pass takes as long as it did.)
        if (!carried) passesAtOnce_ = std::min(passesAtOnce_, settledNow ? 1 : 4);
    }
    // How many points it takes: enough for kEnough in a pixel, were they spread evenly.
    const double pixel = view.height / height;
    const double wanted = std::min(kEnough * boxArea_ / (pixel * pixel), kMostPoints);
    wanted_ = std::ceil(std::max(wanted, kPointsAPass) / kPointsAPass) * kPointsAPass;
    if (points_ >= wanted_) return !gpu.lost();

    ViewConstants constants{};
    const double middle[2] = {view.x, view.y};
    for (int i = 0; i < 2; ++i) {
        constants.middle[i] = static_cast<float>(middle[i]);
        constants.middleRest[i] = static_cast<float>(middle[i] - static_cast<double>(constants.middle[i]));
    }
    constants.reach[0] = static_cast<float>(view.height * 0.5 * width / height);
    constants.reach[1] = static_cast<float>(view.height * 0.5);
    constants.side = kSide;
    constants.tagUnit = static_cast<float>(job.tagUnit > 0.0 ? job.tagUnit : 1.0);
    if (job.tagLowest > 0.0 && constants.tagUnit > job.tagLowest * 1.0001) {
        constants.tagLowest = static_cast<float>(job.tagLowest);
        constants.tagSpan = static_cast<float>(1.0 / std::log(constants.tagUnit / job.tagLowest));
    }
    gpu.setConstants(viewConstants_.Get(), &constants, sizeof(constants));

    ID3D11DeviceContext* device = gpu.context();
    budget = std::min(std::max(budget, 0.001), 1.0);
    double took = 0.0;  // how long the last round took: the next is not begun unless there is time for it
    do {
        const double remaining = (wanted_ - points_) / kPointsAPass;
        const int passes = static_cast<int>(std::min<double>(passesAtOnce_, remaining));
        const double began = seconds();
        for (int i = 0; i < passes; ++i) {
            step(gpu, job, false);
            ID3D11Buffer* buffer = viewConstants_.Get();
            device->VSSetConstantBuffers(0, 1, &buffer);
            ID3D11ShaderResourceView* places = places_[now_].resource.Get();
            device->VSSetShaderResources(0, 1, &places);
            gpu.drawAdded(hits_.target.Get(), width, height, vertex_->shader.Get(), pixel_->shader.Get(), kSide * kSide,
                          Gpu::Shapes::Points);
            ID3D11ShaderResourceView* none = nullptr;
            device->VSSetShaderResources(0, 1, &none);
        }
        gpu.finish();
        points_ += passes * kPointsAPass;
        // Aim for a few rounds of this in the time allowed, so that it is not overrun by much.
        took = std::max(seconds() - began, 1e-5);
        const double aim = passes * (budget / 4.0) / took;
        passesAtOnce_ = static_cast<int>(std::min(std::max(aim, 1.0), std::min(passesAtOnce_ * 2.0, 256.0)));
    } while (points_ < wanted_ && seconds() - start + took < budget && !gpu.lost());
    return !gpu.lost();
}

Drawn CountCanvas::render(RenderContext& context, const CountJob& job, const View2D& view, const ColourSettings& colours,
                          const Frame& frame) {
    if (!frame.target || frame.width <= 0 || frame.height <= 0) return Drawn::Failed;
    if (!ready(context, job)) return Drawn::Failed;
    Gpu& gpu = context.gpu;
    // A picture going to a file starts each of its tiles from the same points, so that every tile is
    // a count of the very same ones and they join without a seam.
    const bool saving = frame.surface == Frame::kExportSurface;
    // While the view is moving every frame starts its count again, and the last good picture shows
    // through it: a short count keeps the motion smooth on a fast screen.
    const double budget = frame.moving ? std::min(frame.budgetSeconds, kMovingSeconds) : frame.budgetSeconds;
    if (!count(gpu, job, view, frame.width, frame.height, budget, saving)) return Drawn::Failed;

    // ---- The counts, as a picture ----
    const std::string paletteKeyNow = paletteKey(colours);
    if (!palette_ || paletteName_ != paletteKeyNow) {
        palette_ = gpu.createTexture(kPaletteWidth, 1, paletteFor(colours).row(kPaletteWidth));
        paletteName_ = paletteKeyNow;
        if (!palette_) return Drawn::Failed;
    }
    const ColourSettings colour = tidied(colours);
    const double offset = colour.offset + frame.colourPhase;
    const double brightness = std::min(std::max(job.brightness, 0.05), 200.0);
    ToneConstants tone{};
    tone.perBin = static_cast<float>(perBin(view, frame.height));
    tone.gain = job.hidden ? 0.0f : static_cast<float>(4.0 * brightness);
    tone.top = static_cast<float>(1.0 / std::log(1.0 + 4.0 * kBrightest));
    tone.colourOffset = static_cast<float>(offset - std::floor(offset));
    tone.colourSpan = static_cast<float>(kPaletteSpan / colour.stretch);
    tone.colourBy = job.colourByTag ? 1u : 0u;
    tone.background[0] = 0.0012f;
    tone.background[1] = 0.0016f;
    tone.background[2] = 0.0035f;
    tone.size[0] = static_cast<float>(frame.width);
    tone.size[1] = static_cast<float>(frame.height);
    tone.fresh = 1.0f;
    // A picture on screen that is still thin is shown over the last good one, which is kept as it
    // was drawn and moved to where its part of the plane now is.
    // (A picture as close in as the view goes may finish with fewer than kSolid to a pixel: it is
    // measured against what it will finish with, so that the old picture is gone by then.)
    const double done = wanted_ > 0.0 ? points_ / wanted_ : 1.0;
    const double solidAt = done > 0.0 ? std::min(kSolid, tone.perBin / done) : kSolid;
    const double solid = done >= 1.0 ? 1.0 : std::min(tone.perBin / std::max(solidAt, 1e-30), 1.0);
    const bool keeps = !saving && !job.hidden;
    if (job.hidden) hasShown_ = false;  // (nor is the picture from before it was hidden shown through)
    if (shown_ && (shown_.width != frame.width || shown_.height != frame.height)) hasShown_ = false;
    const bool through = keeps && hasShown_ && solid < 1.0;
    if (through) {
        const double pixel = view.height / frame.height, old = shownView_.height / frame.height;
        tone.fresh = static_cast<float>(solid);
        tone.backdropScale = static_cast<float>(pixel / old);
        tone.backdropShift[0] = static_cast<float>((view.x - shownView_.x) / old);
        tone.backdropShift[1] = static_cast<float>((shownView_.y - view.y) / old);
    }
    ID3D11DeviceContext* device = gpu.context();
    const auto draw = [&](ID3D11RenderTargetView* target) {
        gpu.setConstants(toneConstants_.Get(), &tone, sizeof(tone));
        ID3D11Buffer* buffer = toneConstants_.Get();
        device->PSSetConstantBuffers(0, 1, &buffer);
        ID3D11ShaderResourceView* read[3] = {hits_.resource.Get(), palette_.resource.Get(),
                                             tone.fresh < 1.0f ? shown_.resource.Get() : nullptr};
        device->PSSetShaderResources(0, 3, read);
        ID3D11SamplerState* sampler = gpu.linearWrapSampler();
        device->PSSetSamplers(0, 1, &sampler);
        gpu.drawRect(target, {0, 0, frame.width, frame.height}, tone_->shader.Get());
        ID3D11ShaderResourceView* none[3] = {nullptr, nullptr, nullptr};
        device->PSSetShaderResources(0, 3, none);
        device->OMSetRenderTargets(0, nullptr, nullptr);
    };
    draw(frame.target);
    if (keeps && solid >= 1.0) {
        // Good enough to keep: drawn once more, for showing through whatever comes next.
        if (!shown_ || shown_.width != frame.width || shown_.height != frame.height)
            shown_ = gpu.createTexture(frame.width, frame.height, DXGI_FORMAT_R8G8B8A8_UNORM);
        if (shown_) {
            draw(shown_.target.Get());
            shownView_ = view;
            hasShown_ = true;
        }
    }
    if (gpu.lost()) return Drawn::Failed;
    return points_ >= wanted_ ? Drawn::Finished : Drawn::Unfinished;
}

bool CountCanvas::field(RenderContext& context, const CountJob& job, const View2D& view, int width, int height, std::vector<float>& field) {
    if (width <= 0 || height <= 0 || !ready(context, job)) return false;
    for (int i = 0; i < 100000; ++i) {
        if (!count(context.gpu, job, view, width, height, 0.05, i == 0)) return false;
        if (points_ >= wanted_) break;
    }
    std::vector<uint8_t> bytes;
    const size_t pixels = static_cast<size_t>(width) * height;
    if (!context.gpu.read(hits_, bytes) || bytes.size() % pixels != 0 || bytes.size() / pixels < sizeof(float)) return false;
    const size_t stride = bytes.size() / pixels;
    const double each = perBin(view, height);
    field.resize(pixels);
    for (size_t i = 0; i < field.size(); ++i) {
        float hit = 0.0f;
        std::memcpy(&hit, bytes.data() + i * stride, sizeof(hit));
        field[i] = static_cast<float>(hit / each);
    }
    return true;
}

}  // namespace uc
