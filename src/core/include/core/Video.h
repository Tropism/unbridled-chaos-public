#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace uc {

// The sizes a video may be: both sides even (the file format needs it), and within what the encoder
// takes. False, with the reason in `why`, for anything else.
bool videoSizeOk(int width, int height, std::string& why);

// Turns a picture of 4 bytes a pixel (red, green, blue, alpha) into the form video is kept in: a
// brightness for every pixel (`luma`, width x height) and one colour for each block of 2 x 2 pixels
// (`chroma`, two bytes a block, so width bytes a row and height / 2 rows). Width and height must be
// even. The numbers are those of high-definition video (BT.709, 16 to 235).
//
// A block's colour is the average of its four pixels' colours weighted by their brightness, not the
// plain average: a thin bright line on black then keeps its colour, where the plain average would
// wash it half way to grey.
void rgbaToVideo(const uint8_t* rgba, int width, int height, uint8_t* luma, int lumaStride, uint8_t* chroma, int chromaStride);

// Whether this copy of Windows can save videos at all: it needs Media Foundation, which the "N"
// editions come without. False, with what to tell the user in `why`. (UC_PRETEND=no-video makes
// out that it is missing.)
bool videoAvailable(std::string& why);

// Writes an MP4 file (H.264 video, no sound) a frame at a time, through the encoder that comes with
// Windows (Media Foundation). The calling thread must have COM initialised.
//
// The frames go to `<file>.part`, which only becomes `file` when finish() succeeds; anything less (a
// failure, cancel(), or the writer simply going away) removes the part-written file, so a half-made
// video is never left looking like a finished one.
class VideoWriter {
public:
    VideoWriter();
    ~VideoWriter();
    VideoWriter(const VideoWriter&) = delete;
    VideoWriter& operator=(const VideoWriter&) = delete;

    // Starts a video of this size and speed. `megabitsASecond` is how much file each second of it may
    // take on average; 0 chooses from the size and speed (generously: these pictures are all detail).
    // False, with the reason in error(), if it cannot be started.
    bool begin(const std::filesystem::path& file, int width, int height, int framesASecond, double megabitsASecond = 0.0);
    // The next frame: width x height pixels of 4 bytes (red, green, blue, alpha), rows top to bottom.
    bool write(const uint8_t* rgba);
    // Closes the file and gives it its real name. (This waits for the encoder to catch up.)
    bool finish();
    void cancel();

    bool open() const;
    int framesWritten() const;
    const std::string& error() const { return error_; }

    // What begin() chooses when it is left to: megabits a second for a video of this size and speed.
    static double usualMegabits(int width, int height, int framesASecond);

private:
    struct State;
    std::unique_ptr<State> state_;
    std::string error_;
};

}  // namespace uc
