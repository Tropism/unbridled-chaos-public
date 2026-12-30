#pragma once
#include "core/Gpu.h"
#include "core/Shaders.h"
#include "kit/Module.h"
#include "kit/ProcessorField.h"
#include "kit/View.h"

#include <cstdint>
#include <string>
#include <vector>

namespace uc {

// What a module hands the canvas: the view, and the shader that works out its field.
struct FieldJob {
    View2D view;
    int width = 0;  // the picture's size in pixels
    int height = 0;
    // The field shader (see kit/shaders/field_view.hlsli), compiled plain and with UC_DOUBLE.
    // shaderDouble may be null: then single precision is used at every depth.
    PixelShader* shader = nullptr;
    PixelShader* shaderDouble = nullptr;
    // The shader's own constants, given to it in register b1.
    const void* constants = nullptr;
    size_t constantsBytes = 0;
    // A table of numbers for the shader to look things up in, given to it in register t0 (see
    // Gpu::createTable). Null: it has none. `settings` must change whenever what the table holds does.
    ID3D11ShaderResourceView* table = nullptr;
    // Any number that changes whenever the constants do. The canvas starts afresh when it changes.
    uint64_t settings = 0;
    // For a picture the graphics cannot work out (a view too fine for single precision, on graphics
    // without double precision): the field's value at a point of the view, as the shader would
    // give it. When this is set the canvas does the sums on the processor, more slowly, and the
    // shaders and the table are not used. See ProcessorField::At for what it must put up with.
    ProcessorField::At onProcessor;
    // The most work one pixel can take (say, the iteration limit). It sets how small a piece is drawn
    // at a time, so that no single piece can tie the graphics card up for long.
    double costPerPixel = 256.0;
    // Colouring. The scene's own colour settings (pass Scene::colour), and how fast this module's field
    // travels the palette at a stretch of 1: the palette repeats each time the square root of the
    // field's value rises by 1 / colourDensity.
    ColourSettings colour;
    float colourDensity = 0.045f;
    // For fields that sort their points into groups (which root a point ends at) as well as counting
    // steps. The field's value is then group * colourGroupSize + count, with the count below
    // colourGroupSize, and each group's colours start colourGroupShift further round the palette.
    // 0: the value is just a count.
    float colourGroupSize = 0.0f;
    float colourGroupShift = 0.0f;
    // Above 0: a group's colours also darken as the count rises, losing half of what brightness they
    // can lose each time it rises by this much (at a stretch of 1). So a group keeps its own colour
    // and the count shows as shade.
    float colourGroupFade = 0.0f;
};

// Draws a picture in two steps: the module's shader fills a field of numbers, then the field is
// coloured from the palette. Any "one number per pixel" fractal can use it.
//
// While the view moves it draws a rough field at reduced resolution, as coarse as it needs to be to keep
// up. Once the view rests it sharpens the field a piece at a time, centre first, a few each frame.
class FieldCanvas {
public:
    // Draws into frame.target. Unfinished while the sharp picture is still being worked on.
    Drawn render(RenderContext& context, const FieldJob& job, const Frame& frame);
    // Shows the picture it last drew again, in the job's colours, and works out nothing: for a module
    // that cannot draw this job's picture yet (it is waiting for something) and would sooner leave the
    // old one up than show nothing. Always Unfinished (or Failed).
    Drawn showAgain(RenderContext& context, const FieldJob& job, const Frame& frame);

    // The whole field in one go: one number a pixel, rows top to bottom. With a coarseness of 1 it is
    // at full sharpness; above 1 it is the rough field a moving view would be shown, with one number
    // worked out for each block of coarseness x coarseness pixels.
    bool renderField(RenderContext& context, const FieldJob& job, std::vector<float>& field, int coarseness = 1);

    // The finest pixel size at which a view centred within a few units of the origin still has enough
    // digits, with and without double precision.
    static double finestPixel(bool doubles) { return doubles ? 4e-16 : 5e-7; }
    // Views with pixels finer than this are drawn in double precision (when there is a double shader).
    static constexpr double kSingleFinest = 2e-5;
    // Whether a picture with this much work in its heaviest pixel is more than these graphics can
    // be given: one pixel's sums are one draw's least, which cannot be cut smaller, and Windows
    // stops a graphics driver that one draw keeps busy for two seconds. Such a picture is the
    // processor's to work out (FieldJob::onProcessor). Never, on Windows' software graphics.
    static bool tooHeavy(RenderContext& context, double costPerPixel);

private:
    struct Key {
        View2D view;
        int width = 0, height = 0;
        uint64_t settings = 0;
        bool doubles = false;
        int shaders = 0;         // ShaderLibrary::generation: an edited shader starts the picture afresh
        bool processor = false;  // worked out on the processor
        bool operator==(const Key& o) const {
            return view == o.view && width == o.width && height == o.height && settings == o.settings && doubles == o.doubles &&
                   shaders == o.shaders && processor == o.processor;
        }
    };

    bool prepare(RenderContext& context, const FieldJob& job);
    void startAfresh(const FieldJob& job);
    void setViewConstants(RenderContext& context, const FieldJob& job, int divisor);
    // How fast pieces have been going, from which the number to hand the card at once is judged.
    struct Pace {
        double cost = 0.0;          // the work in each pixel when these were measured
        double best = 0.0;          // the most work a second the card has got through lately (0: nothing drawn yet)
        double lastWork = 0.0;      // how much work the last lot held
        double aloneSeconds = 0.0;  // how long a piece sent by itself took (0: none has been)
        int sinceAlone = 0;         // lots since then
    };
    // Draws queued pieces until `seconds` have passed (at least one lot). True when none are left.
    // `piecePixels` is the most pixels in one piece, `costPerPixel` the work in each.
    bool drawPieces(RenderContext& context, ID3D11RenderTargetView* target, std::vector<PixelRect>& pieces, double seconds,
                    double piecePixels, double costPerPixel, Pace& pace);
    // Draws the rough field at the current divisor and stretches it over field_. It stops after `limit`
    // seconds, leaving what it did not reach marked as not drawn. `adapt` lets it pick the next divisor.
    void drawDraft(RenderContext& context, const FieldJob& job, double limit, bool adapt);
    void chooseDivisor(double fullPictureSeconds, bool oneStepOnly);
    void colour(RenderContext& context, const FieldJob& job, const Frame& frame);
    // render() for a job that is worked out on the processor.
    Drawn renderOnProcessor(RenderContext& context, const FieldJob& job, const Frame& frame);
    ProcessorField::Work processorWork(const FieldJob& job) const;

    Texture field_;  // full resolution
    Texture draft_;  // field_ divided by draftDivisor_
    Texture palette_;
    std::string paletteName_;  // the palette palette_ was made from
    int draftDivisor_ = 0;     // the divisor draft_ was made for
    // How many pixels across the blocks of the rough picture lying in field_ are (1: it holds
    // none, or holds what it held before this view). The light goes by it.
    int fieldBlocks_ = 1;
    ComPtr<ID3D11Buffer> viewConstants_;
    ComPtr<ID3D11Buffer> jobConstants_;
    size_t jobConstantsBytes_ = 0;
    ComPtr<ID3D11Buffer> passConstants_;  // for the upscale and colour passes
    PixelShader* upscale_ = nullptr;
    PixelShader* colour_ = nullptr;

    Key key_;
    bool haveKey_ = false;
    bool complete_ = false;          // field_ is sharp all over
    bool needDraft_ = false;         // a new view has had no rough picture yet
    bool untouched_ = false;         // nor any of its sharp one
    std::vector<PixelRect> pieces_;  // parts of field_ still to sharpen, nearest the centre last (drawn from the back)
    double sharpenSeconds_ = 0.0;    // time spent sharpening this view so far
    int divisor_ = 1;                // how coarse the next rough picture will be
    double ease_ = 1.0;              // how many times longer than usual this frame's moving picture may take
    Pace sharpPace_, draftPace_;     // how fast the sharp picture's pieces and the rough one's have been going
    double most_ = 1e30;             // the most work these graphics may be sent in one lot (a window's; a saved picture's is twice it)
    PixelShader* active_ = nullptr;  // the field shader for this view's precision
    ProcessorField processor_;       // the work, for a picture the processor is working out
    bool processorShown_ = false;    // something of that work has been shown
    std::vector<float> processorField_;
};

}  // namespace uc
