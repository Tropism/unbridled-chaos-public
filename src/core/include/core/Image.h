#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace uc {

// A picture in memory: 4 bytes a pixel (red, green, blue, alpha), rows top to bottom, no padding.
struct Image {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
};

// PNG files, through Windows' own codecs. The calling thread must have COM initialised.
// Alpha is not saved: pictures are written fully opaque.
bool savePng(const std::filesystem::path& file, const Image& image);
bool loadPng(const std::filesystem::path& file, Image& image);

// Writes a PNG a few rows at a time, top to bottom, so a picture far too big for memory can be saved
// (a poster). The rows go to `<file>.part`, which only becomes `file` when finish() succeeds; anything
// less (a failure, cancel(), or the writer simply going away) removes the part-written file, so a
// half-made picture is never left looking like a finished one.
class PngWriter {
public:
    PngWriter();
    ~PngWriter();
    PngWriter(const PngWriter&) = delete;
    PngWriter& operator=(const PngWriter&) = delete;

    // Starts a picture of this size. False (with a line in the log) if the file cannot be made.
    bool begin(const std::filesystem::path& file, int width, int height);
    // The next `rows` rows: 4 bytes a pixel (red, green, blue, alpha), no padding. Alpha is not saved.
    bool write(const uint8_t* rgba, int rows);
    // Every row must have been written. Closes the file and gives it its real name.
    bool finish();
    void cancel();

    bool open() const;
    int rowsWritten() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

// A small version of a picture, exactly `width` x `height`: the largest part of the middle that has that
// shape, shrunk by averaging (so fine detail turns into its average colour, not into speckle).
// An empty image if the source or the size is empty.
Image thumbnail(const Image& source, int width, int height);

// How far apart two pictures of the same size are, channel by channel (0 to 255).
struct ImageDifference {
    bool sameSize = false;
    double mean = 0.0;  // average difference over every colour channel
    int worst = 0;      // the largest single difference
};
ImageDifference compare(const Image& a, const Image& b);

}  // namespace uc
