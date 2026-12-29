#pragma once
#include "core/Image.h"
#include "kit/Export.h"
#include "kit/Module.h"
#include "kit/Scene.h"

#include <filesystem>
#include <string>
#include <vector>

// Saving the picture to a file: a wallpaper for the screen, or a poster of any size. No interface code
// here; Ui draws the panel and App carries out what it asks.

// A size offered for posters. Always given lying down (width the longer side); the panel can stand it up.
struct PosterSize {
    std::string name;  // "A2 paper"
    int width = 0;     // in pixels
    int height = 0;
    std::string note;  // "594 x 420 mm at 300 dots an inch"; empty for sizes that are not for print
};
const std::vector<PosterSize>& posterSizes();

// The longest side a poster may be asked for, in pixels. Nothing in how a poster is made needs a limit
// (it is drawn and written a strip at a time); this is only to catch a slip of the finger. At 300 dots
// an inch it is a print over 8 metres long.
constexpr int kLongestPosterSide = 100000;

// The view a saved picture shows, given the view in a window of windowWidth x windowHeight: everything
// the window shows, plus more at the sides (or above and below) where the picture's shape leaves room.
uc::View2D viewForPicture(const uc::View2D& window, int windowWidth, int windowHeight, int width, int height);

// "Unbridled Chaos 2026-12-27 05-12-33 2560x1440.png" in `folder`, for the local time now, with " (2)"
// and so on added if that name is taken.
std::filesystem::path pictureFile(const std::filesystem::path& folder, int width, int height);

// Removes what a save that never finished left in `folder` (the program was shut with the PC, or
// crashed, part-way): files named as pictureFile names them (or videoFile, for videos), with ".part"
// on the end. Returns how many.
int removeLeftovers(const std::filesystem::path& folder);

// A picture's size in words: "35 megapixels", "3.7 megapixels".
std::string megapixels(int width, int height);

// One picture on its way to a file.
class PictureSaver {
public:
    enum class State { Idle, Working, Done, Failed };

    struct Request {
        uc::Scene scene;  // its view is what the whole picture shows
        int width = 0;
        int height = 0;
        int samples = 1;           // smoothing: each pixel the average of samples x samples points
        double colourPhase = 0.0;  // how far the colours had cycled, as in uc::Frame
        std::filesystem::path folder;
        std::string what;  // "Wallpaper" or "Poster", for messages
    };

    // Starts it. False, with the reason in error(), if it cannot be started (no room on the disk, say).
    bool start(uc::Module& module, const Request& request);
    // Works for about `seconds`.
    void step(uc::RenderContext& context, double seconds);
    // Gives up and removes the part-made file.
    void cancel();
    // Forgets a finished or failed picture, so its message can be cleared.
    void dismiss();

    State state() const { return state_; }
    bool working() const { return state_ == State::Working; }
    double progress() const { return job_.progress(); }
    // Seconds since it started (or how long it took, once done).
    double elapsed() const;
    // A guess at the seconds still to go; below 0 while there is too little to go on.
    double remaining() const;
    const std::filesystem::path& file() const { return file_; }
    const std::string& what() const { return request_.what; }
    int width() const { return request_.width; }
    int height() const { return request_.height; }
    const std::string& error() const { return error_; }

private:
    void fail(const std::string& why);

    State state_ = State::Idle;
    Request request_;
    uc::TiledExport job_;
    uc::PngWriter writer_;
    std::filesystem::path file_;
    std::string error_;
    double started_ = 0.0;
    double took_ = 0.0;
};
