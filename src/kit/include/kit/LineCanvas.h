#pragma once
#include "kit/Module.h"

#include <string>

namespace uc {

// For modules whose picture is plain lines: worked out on the processor, sent to the graphics
// card once and drawn there as strips with soft edges (shaders/lines.hlsl), their cover of each
// pixel kept and then made into the picture (shaders/lines_resolve.hlsl). Broad lines lie over
// what was drawn before them, as ink does; lines finer than a pixel are drawn a pixel wide and
// fainter, and add up as glow, so that total light is length times width whatever the zoom.
//
// The module makes the lines and hands them over in a LineJob each frame; the canvas keeps what
// the card needs for each of Frame's surfaces. src/modules/lsystems is the example.
struct LineJob {
    // Eight numbers a line: where it starts and ends (x, y, x, y, in the picture's own units), how
    // far along the drawing it comes (0 to 1), how deep the branch it is on (0 to 1), which way it
    // points (0 to 1 for once round), and half its width in the picture's units.
    const float* points = nullptr;
    size_t lines = 0;
    // Which drawing the points are. The card's copy is made again when either of these is not
    // what it was for the surface in hand: give each drawing kept an address of its own, and
    // raise its serial each time it is made again.
    const void* from = nullptr;
    int serial = 0;
    size_t shown = 0;        // how many of the lines are drawn, counted from the first
    float thickness = 1.0f;  // every width is multiplied by this
    int colourBy = 0;        // a line's place in the palette goes by: 0 how far along, 1 how deep, 2 which way it points
    // ...and is `colourStart` + `colourSpan` x that number (the palette goes round from 0 to 1).
    float colourStart = 0.0f;
    float colourSpan = 1.0f;
    float brightness = 1.0f;  // how much of a pixel a line that covers it is taken to cover
};

class LineCanvas {
public:
    // Draws the job's lines for this view into the frame's target, in `colour`'s palette.
    Drawn render(RenderContext& context, const LineJob& job, const View2D& view, const ColourSettings& colour, const Frame& frame);

private:
    // What the card holds for one of a module's pictures.
    struct Kept {
        Texture added;
        PointBuffer lines;
        int serial = -1;  // of the drawing the card's copy was made from
        const void* from = nullptr;
    };
    Kept kept_[Frame::kSurfaces];
    Texture palette_;
    std::string paletteName_;
    ComPtr<ID3D11Buffer> lineConstants_, resolveConstants_;
    const ShaderLibrary* library_ = nullptr;
    VertexShader* vertex_ = nullptr;
    PixelShader* pixel_ = nullptr;
    PixelShader* resolve_ = nullptr;
};

}  // namespace uc
