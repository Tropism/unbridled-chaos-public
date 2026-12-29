#pragma once
#include "core/Gpu.h"
#include "kit/Module.h"
#include "kit/Scene.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace uc {

// How a big picture is cut up to be drawn: a grid of equal tiles, each small enough for the graphics
// card whatever the picture's size. The last column and row may hang over the picture's edge.
struct ExportPlan {
    int width = 0;  // the finished picture, in pixels
    int height = 0;
    int samples = 1;     // each pixel is the average of samples x samples points
    int tileWidth = 0;   // a tile's size in finished pixels
    int tileHeight = 0;  // (it is drawn samples times larger each way)
    int across = 0;      // how many tiles
    int down = 0;

    int tiles() const { return across * down; }
    bool ok() const { return tiles() > 0; }
};

// `mostSamplesASide` is the largest tile the card is asked for, in points a side.
ExportPlan planExport(int width, int height, int samples, int mostSamplesASide = 2048);

// The view a tile shows: the part of `whole` (a picture of width x height) that starts at column `left`,
// row `top` and is tileWidth x tileHeight pixels.
View2D tileView(const View2D& whole, int width, int height, int left, int top, int tileWidth, int tileHeight);

// A copy of the scene with every "choose for me" setting replaced by the value it stands for. A tile is
// a much smaller view than the whole picture, so a setting chosen from the view (the iteration limit)
// would otherwise come out differently in every tile.
Scene withChoicesFixed(const Module& module, const Scene& scene);

// Shrinks a picture `samples` times each way by averaging, into `to` (width x height, 4 bytes a pixel).
// The averaging is done on the amount of light, not on the stored numbers, which is what keeps a thin
// bright line from coming out too dark. `from` is (width * samples) x (height * samples); only the first
// `width` x `height` finished pixels are made, so `to` may be a crop of what `from` covers.
void averageDown(const uint8_t* from, int fromWidth, int samples, uint8_t* to, int toStride, int width, int height);

// Draws a scene at any size, a tile at a time, and hands the finished rows on from the top down. It
// never holds more than one row of tiles, so the size is limited by the disk and by patience only.
//
// It is worked a little at a time (step), so a window can keep answering while a poster is made.
class TiledExport {
public:
    // Receives the next `rows` finished rows: 4 bytes a pixel (red, green, blue, alpha). False stops the
    // export as failed (the disk is full, say).
    using Sink = std::function<bool(const uint8_t* rgba, int rows)>;

    enum class State { Idle, Working, Done, Failed };

    // The largest tile the card is asked for, in points a side.
    static constexpr int kMostSamplesASide = 2048;

    // `scene.view` is what the whole picture shows. `colourPhase` is as in Frame. `surface` is which of
    // the module's pictures to use: Frame::kExportSurface, so the window's own picture is not started
    // again. False, with error() set, if the size cannot be drawn.
    bool begin(Module& module, const Scene& scene, int width, int height, int samples, double colourPhase, int surface,
               int mostSamplesASide, Sink sink);

    // Works for about `seconds` (it finishes what it has in hand, so it can run over by one piece).
    State step(RenderContext& context, double seconds);

    // Gives up. Nothing more is handed to the sink.
    void stop();

    State state() const { return state_; }
    const ExportPlan& plan() const { return plan_; }
    int tilesDone() const { return tile_; }
    // 0 to 1.
    double progress() const;
    const std::string& error() const { return error_; }

private:
    bool drawTile(RenderContext& context, double seconds);
    void fail(const std::string& why);

    State state_ = State::Idle;
    Module* module_ = nullptr;
    Scene scene_;
    ExportPlan plan_;
    double colourPhase_ = 0.0;
    int surface_ = 0;
    Sink sink_;
    std::string error_;

    Texture target_;                   // where a tile is drawn
    std::vector<uint8_t> tilePixels_;  // a drawn tile, read back
    std::vector<uint8_t> band_;        // one row of tiles, finished pixels
    int tile_ = 0;                     // the next tile to draw, counting across then down
    int averaged_ = -1;                // rows of the tile in hand already averaged into the band; -1: it is still being drawn
    int bandRows_ = 0;                 // rows in the band being filled
    int rowsSent_ = -1;                // rows of a full band already handed on; -1 while it is being filled
};

}  // namespace uc
