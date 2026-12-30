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
// The graphics are sent no more at once than they are thought to get through in this long (Windows
// stops a driver at two seconds: this leaves room for a go that turns out several times heavier
// than the last). And the first strip of a go whose weight is not known has this many rows.
const double kLotSeconds = 0.25;
const int kFirstStrip = 16;
const int kStripGrowth = 8;
// Where somebody is watching (a window's frames, which allow a hundredth of a second or so), a go
// that takes longer than this is done in strips of this long, and the window is serviced between
// them. A picture going to a file is not watched.
const double kWatchedLot = 0.05;
const double kUnwatchedSeconds = 0.1;
// A call that begins another rule's picture is allowed this long for the goes that come before
// the counting, whatever the frame allows: a rule changed at every frame (a slider being dragged)
// would otherwise never get as far as a picture.
const double kNewRuleSeconds = 0.25;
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
//
// A go is a million points' work, and for a heavy rule (the Buddhabrot's, whose points each follow
// a run of thousands of goes of their own to find the next) that is seconds of work for slow
// graphics: Windows stops a graphics driver that one lot of drawing keeps busy for two. So where
// how long a go takes is not yet known, or is known to be longer than `lot` seconds, it is done
// in strips of rows, each waited for and timed, each sized by the last to take about `lot`: the
// same go, the same picture. A go in strips that is not done by `deadline` is left part-way
// (PartWay) and carried on at the next call, so that a window goes on answering meanwhile. Where
// a go is known to be quick it is sent whole and not waited for, as many as fit in kLotSeconds
// between one wait and the next.
CountCanvas::Stepped CountCanvas::step(Gpu& gpu, const CountJob& job, bool seeding, double lot, double deadline) {
    const bool carriedOn = row_ > 0;
    if (!carriedOn) turn_ = pass_++;
    StepConstants constants{};
    constants.seeding = seeding ? 1u : 0u;
    constants.turn = turn_;
    constants.side = kSide;
    gpu.setConstants(stepConstants_.Get(), &constants, sizeof(constants));
    gpu.setConstants(ruleConstants_.Get(), rule_.data(), rule_.size());
    ID3D11DeviceContext* device = gpu.context();
    ID3D11Buffer* buffers[2] = {ruleConstants_.Get(), stepConstants_.Get()};
    device->PSSetConstantBuffers(0, 2, buffers);
    ID3D11ShaderResourceView* before = places_[now_].resource.Get();
    ID3D11ShaderResourceView* none = nullptr;
    const int next = 1 - now_;
    // (Putting the points at their starting places is no work at all. Windows' software graphics
    // have nothing watching how long they take.)
    const bool inStrips = carriedOn || (!seeding && !gpu.software() && (rowSeconds_ <= 0.0 || rowSeconds_ * kSide > lot));
    if (!inStrips) {
        device->PSSetShaderResources(0, 1, &before);
        gpu.drawRect(places_[next].target.Get(), {0, 0, kSide, kSide}, job.step->shader.Get());
        owed_ += rowSeconds_ * kSide;
    } else {
        if (!carriedOn) {
            gpu.finish();  // (so that a strip's time is its own)
            if (rowSeconds_ <= 0.0) stripRows_ = kFirstStrip / kStripGrowth;
        }
        while (row_ < kSide && !gpu.lost()) {
            // As many rows as the last strip says take `lot` seconds, and no more than so many
            // times what it had: the rows are not all as heavy as each other.
            int rows = stripRows_ * kStripGrowth;
            if (rowSeconds_ > 0.0) rows = static_cast<int>(std::min<double>(std::max(lot / rowSeconds_, 1.0), rows));
            rows = std::min(std::max(rows, 1), kSide - row_);
            device->PSSetShaderResources(0, 1, &before);
            gpu.drawRect(places_[next].target.Get(), {0, row_, kSide, row_ + rows}, job.step->shader.Get());
            gpu.finish();
            rowSeconds_ = std::max(gpu.lastWait(), 1e-7) / rows;
            stripRows_ = rows;
            row_ += rows;
            if (row_ < kSide && seconds() >= deadline) {
                device->PSSetShaderResources(0, 1, &none);
                device->OMSetRenderTargets(0, nullptr, nullptr);
                return Stepped::PartWay;
            }
        }
        row_ = 0;
        owed_ = 0.0;
    }
    device->PSSetShaderResources(0, 1, &none);
    device->OMSetRenderTargets(0, nullptr, nullptr);  // so that what was just drawn into can be read
    now_ = next;
    if (!inStrips && owed_ > kLotSeconds && !gpu.software()) {
        gpu.finish();
        owed_ = 0.0;
    }
    return inStrips ? Stepped::InStrips : Stepped::Whole;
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
    budget = std::min(std::max(budget, 0.001), 1.0);
    // How long the graphics may be kept busy at a stretch by a go of the rule, and when a go that
    // is being done in strips is left for the next call. (A saved picture's tile is finished in
    // the call that begins it.)
    const double lot = restart || budget >= kUnwatchedSeconds ? kLotSeconds : kWatchedLot;
    // (A picture carried on from the last frame's is a new one at every frame, and has to get as
    // far as being counted in each: nothing of it is left for the next call. Its rule is nearly
    // the last frame's, and a go of it takes as long.)
    const double deadline = restart || carried ? 1e300 : start + (another ? std::max(budget, kNewRuleSeconds) : budget);
    if (another) {
        rule_.assign(static_cast<const uint8_t*>(job.rule), static_cast<const uint8_t*>(job.rule) + job.ruleBytes);
        if (carried) {
            // (A go left part-way is finished under the rule as it now is; goes still owed stay owed.)
            settlingLeft_ = std::max(settlingLeft_, std::min(job.settlingPasses, kCarriedPasses));
        } else {
            rowSeconds_ = 0.0;  // another rule, of a weight not yet known
            row_ = 0;           // (a go of the last rule left part-way is dropped)
            pass_ = 0;
            step(gpu, job, true, lot, deadline);
            settlingLeft_ = job.settlingPasses;
        }
        placed_ = true;
        settledNow = true;
    } else if (again && restart) {
        gpu.context()->CopyResource(places_[now_].texture.Get(), settled_.texture.Get());
        pass_ = settledPass_;  // (a rule that throws dice throws the same ones again)
        row_ = 0;
        settlingLeft_ = 0;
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
    // The goes the points are given before anything is counted. (On slow graphics, under a heavy
    // rule, they can take more calls than one: nothing is counted until they are done.)
    if (settlingLeft_ > 0 || settledNow) {
        while (settlingLeft_ > 0) {
            if (step(gpu, job, false, lot, deadline) == Stepped::PartWay) return !gpu.lost();
            --settlingLeft_;
        }
        gpu.finish();  // so that the time this took is known before any counting is begun
        owed_ = 0.0;
        // A saved picture starts every tile from these same points: kept, so that settling them is
        // paid for once and not at every tile.
        if (restart) {
            if (!settled_) settled_ = gpu.createTexture(kSide, kSide, DXGI_FORMAT_R32G32B32A32_FLOAT);
            if (!settled_) return false;
            gpu.context()->CopyResource(settled_.texture.Get(), places_[now_].texture.Get());
            settledPass_ = pass_;
        }
    }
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
    double took = 0.0;  // how long the last round took: the next is not begun unless there is time for it
    bool partWay = false;
    do {
        const double remaining = (wanted_ - points_) / kPointsAPass;
        int passes = static_cast<int>(std::min<double>(passesAtOnce_, remaining));
        // (No more goes at once than the graphics are thought to get through in kLotSeconds.)
        if (!gpu.software() && rowSeconds_ > 0.0)
            passes = static_cast<int>(std::min<double>(passes, std::max(kLotSeconds / (rowSeconds_ * kSide), 1.0)));
        const double began = seconds();
        bool anyInStrips = false;
        int done = 0;
        for (; done < passes; ++done) {
            const Stepped stepped = step(gpu, job, false, lot, deadline);
            if (stepped != Stepped::Whole) anyInStrips = true;
            if (stepped == Stepped::PartWay) {
                partWay = true;  // the rest of this go, and its counting, at the next call
                break;
            }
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
        owed_ = 0.0;
        points_ += done * kPointsAPass;
        if (done == 0) break;
        // Aim for a few rounds of this in the time allowed, so that it is not overrun by much.
        took = std::max(seconds() - began, 1e-5);
        // How long a go takes, counting and all, for the next round. (Not from a round that was
        // waited for strip by strip: its strips have said.)
        if (!anyInStrips) rowSeconds_ = std::max(gpu.lastWait(), took) / done / kSide;
        const double aim = done * (budget / 4.0) / took;
        passesAtOnce_ = static_cast<int>(std::min(std::max(aim, 1.0), std::min(passesAtOnce_ * 2.0, 256.0)));
    } while (!partWay && points_ < wanted_ && seconds() - start + took < budget && !gpu.lost());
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
    // (Every call gets further, if only by one strip of one go on slow graphics: it ends.)
    for (int i = 0; points_ < wanted_ || i == 0; ++i) {
        if (!count(context.gpu, job, view, width, height, 0.05, i == 0)) return false;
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
