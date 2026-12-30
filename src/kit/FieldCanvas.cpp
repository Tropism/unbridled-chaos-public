#include "kit/FieldCanvas.h"

#include "core/Log.h"
#include "kit/Palette.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace uc {

namespace {

// While the view moves, the field should take about this long to draw, so motion stays smooth. It has
// to leave room in a frame for the colouring and for the screen: a 164 Hz screen allows 6.1 ms in all.
const double kSmoothSeconds = 0.004;
// How long a moving frame waits for the processor's first rough pass of a picture.
const double kMovingWait = 0.004;
// While moving, a full-sharpness picture is given this long. If it is not done by then, the view has
// become too heavy for full sharpness and a rough picture is drawn in its place.
const double kSharpTryLimit = 0.010;
// A rough picture never takes longer than this, however heavy the view.
const double kMovingLimit = 0.05;
// A view that moves slowly by itself (Frame::unhurried) is given this many times as long for each of
// the three: nobody's hand is on it, so sixty sharper frames a second look better than a hundred and
// sixty rougher ones.
const double kUnhurried = 4.0;
// How much work goes into one piece (pixels x cost per pixel). A piece is one draw and cannot be
// interrupted, so its size bounds how long the graphics card is tied up by one draw (Windows treats
// 2 seconds as a hang).
const double kPieceWork = 1e8;
// The smallest piece, in pixels a side: it comes into play above about 100,000 iterations, where a
// piece then holds more than kPieceWork (ten times as much at the limit of a million iterations).
// Smaller pieces would not be quicker draws: a draw takes at least as long as its slowest pixel
// (about half a second at a million iterations on a fast graphics card of 2024, 0.8 s by the deep method),
// and a thousand pixels side by side add nothing to that on any card of the last ten years.
const double kSmallestPiece = 32.0;
// Pieces go to the card several at a time (a "lot"), and the card works on them side by side: one
// small piece alone leaves most of a modern card idle, since what it takes is set by how long one
// pixel's sums are and not by how many pixels there are. (Measured on a fast graphics card of 2024 at 20,000
// iterations: a picture in 24 x 24 pieces took 7.8 s one piece at a time and 0.4 s in lots.) A lot is
// sized to take about the time the caller allows, judged by how fast the last ones went, and never
// holds more than this much work. Each piece is still a draw of its own.
//
// The speed is judged in pixels x cost, and pixels that leave early cost far less than that: a lot
// sized on quick pixels can land on slow ones (the inside of the set, where every pixel runs to the
// limit). This cap is what bounds such a lot: about 0.1 s on a fast graphics card of 2024 (0.2 s by the deep
// method), and the lots after it are sized by how long it took. A caller that allows a tenth of a
// second or more at a time is not drawing a window's frames (it is a picture going to a file), and
// is given lots of up to kLotWorkUnwatched.
const double kLotWork = 4e9;
const double kLotWorkUnwatched = 1e10;
// Those two are what a fast card gets through in a tenth to half a second. The graphics built into
// a processor get through a twentieth as much (measured: 2.8 against 50 thousand million goes of
// Gpu's loop a second), and four pieces of a deep view sent to them at once kept them busy for
// seconds: Windows stopped the driver. So a lot is also never more than these graphics can do in
// kLotSeconds with every pixel in it running to its limit, by their own measured speed. A unit of
// a field's work takes about as long as this many goes of that loop (measured on the fast card:
// 4e9 units in 0.1 s, 0.2 s by the deep method, where the loop does 5e10 goes a second). A picture
// going to a file is given twice the time, as it is twice the work on a fast card.
const double kLotSeconds = 0.25;
const double kGoesAUnit = 2.5;
// A pixel by itself is slower than its share of many: a unit of its work takes about as long as
// this many goes of the loop in one pixel (measured: a million iterations take half a second, 0.8 s
// by the deep method at two units an iteration, where a go takes 60 thousand-millionths). A picture
// whose heaviest pixel would take longer than kLongestPixel is not sent to the graphics at all.
// (That is well short of Windows' two seconds, and well clear of the heaviest picture a fast card
// has always drawn for itself, at 0.84 s by this reckoning: the speed is measured once in a run,
// and a measure a fifth out must not change who draws that.)
const double kLoneGoesAUnit = 7.0;
const double kLongestPixel = 1.25;
// The smallest piece there is, where even kSmallestPiece holds more than may be sent at once.
const double kTiniestPiece = 4.0;
const double kUnwatchedSeconds = 0.1;
// A lot aims to take no less than this (shorter and the card is mostly waiting to be asked) and no
// more than this (so that a picture being saved can still be cancelled promptly). It cannot take less
// than one pixel's sums do, though, and at hundreds of thousands of iterations those alone take
// longer than either: then a lot is as large as it can be without taking much longer than that.
const double kShortestLot = 0.004;
const double kLongestLot = 0.25;
// The first lot, before anything is known of the card's speed, holds about this many pixels.
const double kFirstLotPixels = 4096.0;
// After this many lots, a piece is sent by itself, to see how long one takes.
const int kAloneEvery = 16;
// A view at rest that will take longer than this to sharpen is given a rough picture first.
const double kWorthARoughPicture = 1.0;
// How long the rough picture of a view at rest may take. It is nearly always over in a few
// thousandths of a second; the limit is for views at hundreds of thousands of iterations, where one
// lot alone takes most of a second. It is long enough for those to be finished: a rough picture
// cut short leaves part of the window black for as long as the sharp one takes, which there is minutes.
const double kStillRoughLimit = 2.5;
// The coarsest rough picture: one number for every 16 x 16 pixels.
const int kCoarsest = 16;
const int kPaletteWidth = 1024;

// Must match the FieldView buffer in kit/shaders/field_view.hlsli.
struct ViewConstants {
    double centre[2];
    double pixelSize;
    double spare0;
    float centreF[2];
    float pixelSizeF;
    float pixelScale;
    float halfSize[2];
    float spare1[2];
};
static_assert(sizeof(ViewConstants) == 64, "must match field_view.hlsli");

struct PassConstants {
    float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f;
    float e = 0.0f, f = 0.0f, g = 0.0f, h = 0.0f;
    float i = 0.0f, j = 0.0f, k = 0.0f, l = 0.0f;
    float m = 0.0f, n = 0.0f, o = 0.0f, p = 0.0f;
};

// How steep a lit picture's ground is taken to be: a rise of one loop of the palette over the
// whole picture's height is a slope of this much. (Chosen by eye: enough that the ground of an
// ordinary view stands up, not so much that everything is a cliff.)
const double kReliefSteepness = 0.2;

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

// `most` is the most work these graphics may be sent at once: a piece holds no more than that,
// though it is smaller than the smallest piece a fast card is given.
int pieceSide(double costPerPixel, double most) {
    const double cost = std::max(costPerPixel, 1.0);
    const double side = std::max(std::sqrt(kPieceWork / cost), kSmallestPiece);
    const double fits = std::max(std::floor(std::sqrt(most / cost)), kTiniestPiece);
    return static_cast<int>(std::min(std::min(side, fits), 4096.0));
}

// The most pixels there can be in one piece of a job's picture.
double piecePixels(const FieldJob& job, int side) {
    return static_cast<double>(std::min(side, job.width)) * std::min(side, job.height);
}

// Cuts a picture into pieces, ordered so that the piece nearest the centre is last (they are drawn
// from the back of the list).
void makePieces(int width, int height, int side, std::vector<PixelRect>& pieces) {
    pieces.clear();
    for (int y = 0; y < height; y += side)
        for (int x = 0; x < width; x += side) pieces.push_back({x, y, std::min(x + side, width), std::min(y + side, height)});
    auto distance = [&](const PixelRect& r) {
        const double dx = (r.left + r.right) * 0.5 - width * 0.5, dy = (r.top + r.bottom) * 0.5 - height * 0.5;
        return dx * dx + dy * dy;
    };
    std::sort(pieces.begin(), pieces.end(), [&](const PixelRect& a, const PixelRect& b) { return distance(a) > distance(b); });
}

void clear(Gpu& gpu, const Texture& texture, float value) {
    const float colour[4] = {value, value, value, value};
    gpu.context()->ClearRenderTargetView(texture.target.Get(), colour);
}

void unbindTextures(Gpu& gpu) {
    ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
    gpu.context()->PSSetShaderResources(0, 2, none);
}

}  // namespace

bool FieldCanvas::prepare(RenderContext& context, const FieldJob& job) {
    Gpu& gpu = context.gpu;
    if (job.width <= 0 || job.height <= 0 || !job.shader) return false;

    if (!upscale_) upscale_ = context.shaders.pixel("kit/shaders/field_upscale.hlsl");
    if (!colour_) colour_ = context.shaders.pixel("kit/shaders/field_colour.hlsl");
    if (!viewConstants_) viewConstants_ = gpu.createConstants(sizeof(ViewConstants));
    if (!passConstants_) passConstants_ = gpu.createConstants(sizeof(PassConstants));
    if (!jobConstants_ || jobConstantsBytes_ != job.constantsBytes) {
        jobConstants_ = gpu.createConstants(std::max<size_t>(job.constantsBytes, 16));
        jobConstantsBytes_ = job.constantsBytes;
    }
    const std::string paletteKeyNow = paletteKey(job.colour);
    if (!palette_ || paletteName_ != paletteKeyNow) {
        palette_ = gpu.createTexture(kPaletteWidth, 1, paletteFor(job.colour).row(kPaletteWidth));
        paletteName_ = paletteKeyNow;
    }
    if (!field_ || field_.width != job.width || field_.height != job.height) {
        field_ = gpu.createTexture(job.width, job.height, DXGI_FORMAT_R32_FLOAT);
        if (field_) clear(gpu, field_, -1.0f);
        draft_ = Texture{};
        haveKey_ = false;
    }

    // A view too deep for single precision is drawn in double. If the double shader is there but broken,
    // that is a failure: single precision would draw the wrong picture, not a rougher one.
    const bool doubles = job.shaderDouble && gpu.doubles() && job.view.pixelSize(job.height) < kSingleFinest;
    active_ = doubles ? job.shaderDouble : job.shader;
    const bool fieldReady = job.onProcessor ? true : active_ && active_->ok();
    // How much these graphics may be sent in one lot. (Windows' software graphics have nothing
    // watching how long they take; graphics whose speed could not be measured are taken to be fast.)
    const double goes = gpu.software() ? 0.0 : gpu.goesASecond();
    most_ = goes > 0.0 ? goes * kLotSeconds / kGoesAUnit : 1e30;
    return field_ && palette_ && viewConstants_ && passConstants_ && jobConstants_ && fieldReady && upscale_->ok() && colour_->ok();
}

void FieldCanvas::startAfresh(const FieldJob& job) {
    complete_ = false;
    needDraft_ = true;
    untouched_ = true;
    sharpenSeconds_ = 0.0;
    makePieces(job.width, job.height, pieceSide(job.costPerPixel, most_), pieces_);
}

bool FieldCanvas::tooHeavy(RenderContext& context, double costPerPixel) {
    if (context.gpu.software()) return false;
    return costPerPixel * kLoneGoesAUnit * context.gpu.secondsAGo() > kLongestPixel;
}

void FieldCanvas::setViewConstants(RenderContext& context, const FieldJob& job, int divisor) {
    ViewConstants c{};
    const Point2D centre = centreOf(job.view);
    c.centre[0] = centre.x;
    c.centre[1] = centre.y;
    c.pixelSize = job.view.pixelSize(job.height);
    c.centreF[0] = static_cast<float>(centre.x);
    c.centreF[1] = static_cast<float>(centre.y);
    c.pixelSizeF = static_cast<float>(c.pixelSize);
    c.pixelScale = static_cast<float>(divisor);
    c.halfSize[0] = job.width * 0.5f;
    c.halfSize[1] = job.height * 0.5f;
    context.gpu.setConstants(viewConstants_.Get(), &c, sizeof(c));
    ID3D11Buffer* buffers[2] = {viewConstants_.Get(), jobConstants_.Get()};
    context.gpu.context()->PSSetConstantBuffers(0, 2, buffers);
    ID3D11ShaderResourceView* table = job.table;
    context.gpu.context()->PSSetShaderResources(0, 1, &table);
}

bool FieldCanvas::drawPieces(RenderContext& context, ID3D11RenderTargetView* target, std::vector<PixelRect>& pieces, double seconds,
                             double piecePixels, double costPerPixel, Pace& pace) {
    const double start = now();
    const double cost = std::max(costPerPixel, 1.0);
    const double work = std::max(piecePixels, 1.0) * cost;
    // With a different amount of work in each pixel (another iteration limit, say), what was learnt
    // about how long a lot takes no longer holds.
    if (cost > pace.cost * 1.25 || cost < pace.cost * 0.8) pace = Pace{};
    pace.cost = cost;
    const double aim = std::min(std::max(seconds, kShortestLot), kLongestLot);
    // The most that may go at once, whatever has been learnt: what suits a fast card, or what
    // these graphics can do in the time, whichever is less.
    const bool unwatched = seconds >= kUnwatchedSeconds;
    const double most = std::min(unwatched ? kLotWorkUnwatched : kLotWork, (unwatched ? 2.0 : 1.0) * most_);
    while (!pieces.empty()) {
        int lot = 1;
        if (pace.best <= 0.0) {
            // Nothing known yet. (More to begin with where time is allowed for it: at the heaviest
            // settings a lot of four pieces takes no longer than a lot of one on a fast card.)
            lot = static_cast<int>(std::min((unwatched ? 4.0 : 1.0) * kFirstLotPixels / std::max(piecePixels, 1.0), most / work));
        } else if (pace.sinceAlone < kAloneEvery) {
            // As much as the card has been seen to get through in the time allowed. That time is never
            // less than a piece takes all by itself, which no lot can beat: when that is the longer,
            // the lot is sized to take only a little longer than it, and the card is kept busy.
            const double within = std::max(aim, 1.3 * pace.aloneSeconds);
            // (A small lot says little about how fast a large one would go: no more than double at a time.)
            const double lotWork = std::min(std::min(pace.best * within, 2.0 * pace.lastWork), most);
            lot = static_cast<int>(std::ceil(lotWork / work));
        }
        // (Otherwise it is time for a piece to go by itself again, to see how long that takes.)
        lot = std::max(lot, 1);
        const double allowed = std::max(aim, 1.3 * pace.aloneSeconds);
        const double before = now();
        int drawn = 0;
        for (; drawn < lot && !pieces.empty(); ++drawn) {
            const PixelRect piece = pieces.back();
            pieces.pop_back();
            context.gpu.drawRect(target, piece, active_->shader.Get());
        }
        context.gpu.finish();
        if (context.gpu.lost()) {
            pieces.clear();
            break;
        }
        const double finished = now();
        const double took = std::max(finished - before, 1e-6);
        pace.lastWork = drawn * work;
        // The best speed seen lately. A lot that took far longer than it was sized to has met heavier
        // going than the lots before it: the next is sized by that lot alone.
        if (drawn > 1 && took > 2.0 * allowed)
            pace.best = pace.lastWork / took;
        else
            pace.best = std::max(0.7 * pace.best, pace.lastWork / took);
        if (drawn == 1) {
            // (One quick piece among slow ones does not halve the answer at a stroke.)
            pace.aloneSeconds = std::max(took, 0.5 * pace.aloneSeconds);
            pace.sinceAlone = 0;
        } else {
            ++pace.sinceAlone;
        }
        if (finished - start >= seconds) break;
    }
    return pieces.empty();
}

void FieldCanvas::chooseDivisor(double fullPictureSeconds, bool oneStepOnly) {
    // The time goes with the number of pixels, so a divisor of d makes it d x d times quicker.
    const double smooth = kSmoothSeconds * ease_;
    const int wanted = static_cast<int>(std::min<double>(kCoarsest, std::max(1.0, std::ceil(std::sqrt(fullPictureSeconds / smooth)))));
    if (wanted > divisor_) {
        divisor_ = oneStepOnly ? divisor_ + 1 : wanted;
    } else if (wanted < divisor_) {
        if (!oneStepOnly) {
            divisor_ = wanted;
        } else {
            // Sharper only when there is clear room for it, so it does not flip back and forth.
            const double sharper = fullPictureSeconds / ((divisor_ - 1.0) * (divisor_ - 1.0));
            if (sharper <= smooth * 0.75) --divisor_;
        }
    }
}

void FieldCanvas::drawDraft(RenderContext& context, const FieldJob& job, double limit, bool adapt) {
    Gpu& gpu = context.gpu;
    const int divisor = divisor_;
    const int width = (job.width + divisor - 1) / divisor, height = (job.height + divisor - 1) / divisor;
    if (!draft_ || draft_.width != width || draft_.height != height || draftDivisor_ != divisor) {
        draft_ = gpu.createTexture(width, height, DXGI_FORMAT_R32_FLOAT);
        draftDivisor_ = divisor;
        if (!draft_) return;
    }
    // What the draft held was another view. Anything this pass does not reach before its time is up
    // must show as "not drawn" (black), never as a piece of that other view.
    clear(gpu, draft_, -1.0f);

    setViewConstants(context, job, divisor);
    std::vector<PixelRect> pieces;
    const int side = pieceSide(job.costPerPixel, most_);
    makePieces(width, height, side, pieces);
    const size_t total = pieces.size();
    const double start = now();
    const bool finished = drawPieces(context, draft_.target.Get(), pieces, limit, piecePixels(job, side), job.costPerPixel, draftPace_);
    const double spent = now() - start;
    if (adapt) {
        // What a full-resolution picture would have taken, judged from this one.
        const double done = finished ? 1.0 : std::max(0.05, 1.0 - static_cast<double>(pieces.size()) / static_cast<double>(total));
        chooseDivisor(spent / done * divisor * divisor, finished);
    }

    PassConstants pass;
    pass.a = static_cast<float>(divisor);
    gpu.setConstants(passConstants_.Get(), &pass, sizeof(pass));
    ID3D11Buffer* buffer = passConstants_.Get();
    gpu.context()->PSSetConstantBuffers(0, 1, &buffer);
    ID3D11ShaderResourceView* source = draft_.resource.Get();
    gpu.context()->PSSetShaderResources(0, 1, &source);
    gpu.drawRect(field_.target.Get(), {0, 0, job.width, job.height}, upscale_->shader.Get());
    unbindTextures(gpu);
    fieldBlocks_ = divisor;
}

void FieldCanvas::colour(RenderContext& context, const FieldJob& job, const Frame& frame) {
    Gpu& gpu = context.gpu;
    const ColourSettings settings = tidied(job.colour);
    // Worked out in double, so a cycle that has run for hours still moves smoothly.
    const double offset = settings.offset + frame.colourPhase;
    PassConstants pass;
    pass.a = static_cast<float>(job.colourDensity / settings.stretch);
    pass.b = static_cast<float>(offset - std::floor(offset));
    pass.c = static_cast<float>(settings.smoothness);
    pass.d = job.colourGroupSize;
    pass.e = job.colourGroupShift;
    pass.f = static_cast<float>(job.colourGroupFade * settings.stretch);
    if (settings.relief > 0.0) {
        const double kDegrees = 3.14159265358979323846 / 180.0;
        const double round = settings.light * kDegrees, above = settings.lightHeight * kDegrees;
        pass.g = static_cast<float>(settings.relief);
        // A rough picture is in blocks: heights are compared a block apart, not a pixel. (The
        // blocks that lie in the field now: `divisor_` is already the next rough picture's.)
        pass.h = static_cast<float>(std::max(fieldBlocks_, 1));
        pass.i = static_cast<float>(std::cos(round) * std::cos(above));
        pass.j = static_cast<float>(std::sin(round) * std::cos(above));
        pass.k = static_cast<float>(std::sin(above));
        // Slopes go by the whole picture's height, of which a poster's tile is a part.
        const double part = frame.crop.height > 0.0 && frame.crop.height <= 1.0 ? frame.crop.height : 1.0;
        pass.l = static_cast<float>(frame.height / part * kReliefSteepness);
        pass.m = static_cast<float>(job.width);
        pass.n = static_cast<float>(job.height);
    }
    gpu.setConstants(passConstants_.Get(), &pass, sizeof(pass));
    ID3D11Buffer* buffer = passConstants_.Get();
    gpu.context()->PSSetConstantBuffers(0, 1, &buffer);
    ID3D11ShaderResourceView* sources[2] = {field_.resource.Get(), palette_.resource.Get()};
    gpu.context()->PSSetShaderResources(0, 2, sources);
    ID3D11SamplerState* sampler = gpu.linearWrapSampler();
    gpu.context()->PSSetSamplers(0, 1, &sampler);
    gpu.drawRect(frame.target, {0, 0, frame.width, frame.height}, colour_->shader.Get());
    unbindTextures(gpu);
}

Drawn FieldCanvas::render(RenderContext& context, const FieldJob& job, const Frame& frame) {
    if (!frame.target || frame.width != job.width || frame.height != job.height) return Drawn::Failed;
    if (!prepare(context, job)) {
        haveKey_ = false;  // whatever the field holds, it is not this view's picture
        return Drawn::Failed;
    }
    Gpu& gpu = context.gpu;
    if (job.onProcessor) return renderOnProcessor(context, job, frame);
    processor_.stop();

    const Key key{job.view, job.width, job.height, job.settings, active_ == job.shaderDouble, context.shaders.generation(), false};
    if (!haveKey_ || !(key == key_)) {
        key_ = key;
        haveKey_ = true;
        startAfresh(job);
        fieldBlocks_ = 1;
    }
    if (job.constantsBytes) gpu.setConstants(jobConstants_.Get(), job.constants, job.constantsBytes);
    ease_ = frame.moving && frame.unhurried ? kUnhurried : 1.0;

    if (!complete_) {
        bool rough = false;
        if (needDraft_) {
            needDraft_ = false;
            if (divisor_ > 1 && !frame.sharpOnly) {
                drawDraft(context, job, frame.moving ? kMovingLimit * ease_ : kStillRoughLimit, true);
                rough = true;
            }
        }
        // A moving view that has just had its rough picture is done for this frame. Otherwise sharpen:
        // for as long as the frame allows when still, or (when rough pictures are not needed, because
        // the full picture is quick enough) the whole thing at once while moving.
        if (!(frame.moving && rough)) {
            setViewConstants(context, job, 1);
            const size_t before = pieces_.size();
            const bool first = untouched_;
            untouched_ = false;
            const double start = now();
            const bool finished =
                drawPieces(context, field_.target.Get(), pieces_, frame.moving ? kSharpTryLimit * ease_ : frame.budgetSeconds,
                           piecePixels(job, pieceSide(job.costPerPixel, most_)), job.costPerPixel, sharpPace_);
            const double spent = now() - start;
            sharpenSeconds_ += spent;
            const double done = before > 0 ? 1.0 - static_cast<double>(pieces_.size()) / static_cast<double>(before) : 1.0;
            if (finished) {
                complete_ = true;
                fieldBlocks_ = 1;
                chooseDivisor(sharpenSeconds_, frame.moving);
            } else if (frame.moving && before > 0) {
                // Could not keep up at full sharpness. The field is now part this view and part the last
                // one, which must not be shown: go coarser, and draw this frame's picture rough at once.
                chooseDivisor(spent / std::max(0.05, done), false);
                if (divisor_ < 2) divisor_ = 2;
                drawDraft(context, job, kMovingLimit * ease_, true);
                startAfresh(job);
                needDraft_ = false;
            } else if (first && !rough && !frame.sharpOnly && before > 0 && spent / std::max(0.001, done) > kWorthARoughPicture) {
                // A view at rest, begun with no rough picture, that turns out to be a long job: rather
                // than leave the window part this view and part nothing while it sharpens, give it a
                // rough picture now and begin the sharp one again over that.
                chooseDivisor(spent / std::max(0.001, done), false);
                if (divisor_ < 2) divisor_ = 2;
                drawDraft(context, job, kStillRoughLimit, true);
                startAfresh(job);
                needDraft_ = false;
                untouched_ = false;
            }
        }
    }

    colour(context, job, frame);
    if (gpu.lost()) {
        haveKey_ = false;
        return Drawn::Failed;
    }
    return complete_ ? Drawn::Finished : Drawn::Unfinished;
}

ProcessorField::Work FieldCanvas::processorWork(const FieldJob& job) const {
    ProcessorField::Work work;
    work.width = job.width;
    work.height = job.height;
    const Point2D centre = centreOf(job.view);
    work.centreX = centre.x;
    work.centreY = centre.y;
    work.pixelSize = job.view.pixelSize(job.height);
    work.at = job.onProcessor;
    return work;
}

Drawn FieldCanvas::renderOnProcessor(RenderContext& context, const FieldJob& job, const Frame& frame) {
    Gpu& gpu = context.gpu;
    const Key key{job.view, job.width, job.height, job.settings, false, 0, true};
    const bool changed = !haveKey_ || !(key == key_);
    // A view on the move is another view every frame. Work begun for an earlier frame is let run
    // until its first rough pass has been shown, and only then dropped for the view as it now
    // is: begun afresh every frame, it would show nothing at all until the view came to rest.
    // (So the picture follows a moving view a pass behind, as often as the processor manages.)
    const bool letRun = changed && haveKey_ && key_.processor && key_.width == key.width && key_.height == key.height && frame.moving &&
                        !frame.sharpOnly && !processorShown_;
    if (changed && !letRun) {
        key_ = key;
        haveKey_ = true;
        complete_ = false;
        processorShown_ = false;
        ProcessorField::Work work = processorWork(job);
        if (frame.sharpOnly) work.blocks = {1};
        processor_.start(std::move(work));
    }
    if (!complete_) {
        // A view at rest is given what the frame can spare, as the card would be. A moving one
        // is given a moment, which is all a rough pass of a light picture needs.
        if (frame.moving)
            processor_.waitForFirst(kMovingWait);
        else
            processor_.wait(frame.budgetSeconds);
        const bool finished = processor_.finished();
        int blocks = 1;
        if (processor_.take(processorField_, blocks) && gpu.write(field_, processorField_.data())) {
            fieldBlocks_ = finished ? 1 : blocks;
            processorShown_ = true;
        }
        complete_ = finished;
    }
    colour(context, job, frame);
    if (gpu.lost()) {
        haveKey_ = false;
        return Drawn::Failed;
    }
    // (What is up is an earlier view's picture while that is let run: never finished.)
    return complete_ && !letRun ? Drawn::Finished : Drawn::Unfinished;
}

Drawn FieldCanvas::showAgain(RenderContext& context, const FieldJob& job, const Frame& frame) {
    if (!frame.target || frame.width != job.width || frame.height != job.height) return Drawn::Failed;
    if (!prepare(context, job)) {
        haveKey_ = false;
        return Drawn::Failed;
    }
    // (The field is whatever was drawn last, or "nothing drawn" all over if it has just been made.)
    // Work the processor had in hand is for a picture no longer asked for: it is dropped, and
    // begun afresh should that picture be asked for again.
    if (key_.processor && !complete_) {
        processor_.stop();
        haveKey_ = false;
    }
    colour(context, job, frame);
    if (context.gpu.lost()) {
        haveKey_ = false;
        return Drawn::Failed;
    }
    return Drawn::Unfinished;
}

bool FieldCanvas::renderField(RenderContext& context, const FieldJob& job, std::vector<float>& field, int coarseness) {
    if (!prepare(context, job)) return false;
    Gpu& gpu = context.gpu;
    if (job.onProcessor) {
        // Worked out here and handed straight back. The next render() starts afresh.
        ProcessorField::Work work = processorWork(job);
        work.blocks = {coarseness > 1 ? std::min(coarseness, kCoarsest) : 1};
        processor_.start(std::move(work));
        int blocks = 1;
        const bool done = processor_.wait(1e8) && processor_.take(field, blocks);
        processor_.stop();
        haveKey_ = false;
        return done;
    }
    const double noLimit = std::numeric_limits<double>::infinity();
    if (job.constantsBytes) gpu.setConstants(jobConstants_.Get(), job.constants, job.constantsBytes);
    if (coarseness > 1) {
        // The rough field, exactly as a moving view gets it. The next render() starts afresh.
        const int divisorBefore = divisor_;
        divisor_ = std::min(coarseness, kCoarsest);
        drawDraft(context, job, noLimit, false);
        divisor_ = divisorBefore;
        haveKey_ = false;
    } else {
        key_ = Key{job.view, job.width, job.height, job.settings, active_ == job.shaderDouble, context.shaders.generation(), false};
        haveKey_ = true;
        startAfresh(job);
        needDraft_ = false;
        setViewConstants(context, job, 1);
        drawPieces(context, field_.target.Get(), pieces_, noLimit, piecePixels(job, pieceSide(job.costPerPixel, most_)), job.costPerPixel,
                   sharpPace_);
        complete_ = true;
        fieldBlocks_ = 1;
    }
    if (gpu.lost()) return false;

    std::vector<uint8_t> bytes;
    if (!gpu.read(field_, bytes)) return false;
    field.resize(bytes.size() / sizeof(float));
    std::memcpy(field.data(), bytes.data(), field.size() * sizeof(float));
    return true;
}

}  // namespace uc
