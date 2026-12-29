#pragma once
#include "core/Video.h"
#include "kit/Export.h"
#include "kit/Journey.h"
#include "kit/Module.h"
#include "kit/Scene.h"

#include <filesystem>
#include <string>
#include <vector>

// Saving a video of the picture: a journey into it, a turn round it, or its colours going round. No
// interface code here; Ui draws the card and App carries out what it asks.

// What a video is of.
enum class FilmKind {
    None,     // nothing in the picture moves: there is nothing to film
    Journey,  // a flat picture: from the opening view to the view on screen
    Turn,     // a thing in space: once round it (or a look to either side of it), as it moves
    Colours,  // a flat picture seen from where it opens, its colours cycling: once round the palette
    Itself,   // a flat picture seen from where it opens, that moves by itself: as it goes on from here
};

// A size offered for videos.
struct VideoSize {
    std::string name;  // "Full HD"
    int width = 0;
    int height = 0;
};
const std::vector<VideoSize>& videoSizes();

// What a video of this scene would be, and how long suits it.
struct Film {
    FilmKind kind = FilmKind::None;
    std::string what;      // in words, for the card: "The journey from the opening view to the view on screen."
    double seconds = 0.0;  // a good length for it
};
Film filmOf(const uc::Module& module, const uc::Scene& scene);

// The shortest and longest a video may be, in seconds.
constexpr double kShortestVideo = 2.0, kLongestVideo = 1800.0;

// "Unbridled Chaos 2026-12-27 05-12-33 1920x1080.mp4" in `folder`, as pictureFile names pictures.
std::filesystem::path videoFile(const std::filesystem::path& folder, int width, int height);

// One video on its way to a file. Each frame is drawn as a saved picture is (in tiles, smoothed), so a
// video takes far longer to make than to watch; it is worked a little at a time, like a poster.
class VideoSaver {
public:
    enum class State { Idle, Working, Done, Failed };

    struct Request {
        // The picture as the video ends: its settings and colours are every frame's, and its view is
        // what the last frame shows (a journey), or every frame (colours), or the first (a turn).
        uc::Scene scene;
        FilmKind kind = FilmKind::None;
        uc::View2D from;  // a journey: what the first frame shows
        int width = 0;
        int height = 0;
        int framesASecond = 60;
        double seconds = 10.0;
        int samples = 2;           // smoothing: each pixel the average of samples x samples points
        double colourPhase = 0.0;  // how far the colours had cycled when it was asked for, as in uc::Frame
        std::filesystem::path folder;
        // The file to write, for a video asked for by name (the command line). Empty: one is named
        // in `folder`, as videoFile names them.
        std::filesystem::path file;
    };

    // How many frames a request comes to.
    static int frameCount(const Request& request);
    // The scene frame `index` shows (of frameCount), and how far its colours have cycled. For a
    // journey, `journey` is the one from request.from to request.scene.view.
    static uc::Scene frameScene(const uc::Module& module, const Request& request, const uc::Journey& journey, int index,
                                double& colourPhase);

    // Starts it. False, with the reason in error(), if it cannot be started.
    bool start(uc::Module& module, const Request& request);
    // Works for about `seconds`.
    void step(uc::RenderContext& context, double seconds);
    // Gives up and removes the part-made file.
    void cancel();
    // Forgets a finished or failed video, so its message can be cleared.
    void dismiss();

    State state() const { return state_; }
    bool working() const { return state_ == State::Working; }
    double progress() const;
    double elapsed() const;
    // A guess at the seconds still to go; below 0 while there is too little to go on. It goes by how
    // long the last few frames took, not all of them: a journey's frames take longer the deeper it
    // gets, so the guess grows on the way in, and is still too low until the last stretch.
    double remaining() const;
    const std::filesystem::path& file() const { return file_; }
    int width() const { return request_.width; }
    int height() const { return request_.height; }
    int frame() const { return frame_; }  // frames finished
    int frames() const { return frames_; }
    const std::string& error() const { return error_; }

private:
    void fail(const std::string& why);

    State state_ = State::Idle;
    uc::Module* module_ = nullptr;
    Request request_;
    uc::Journey journey_;
    uc::TiledExport job_;
    uc::VideoWriter writer_;
    std::vector<uint8_t> pixels_;  // the frame being drawn
    int rows_ = 0;                 // rows of it filled so far
    int frame_ = 0, frames_ = 0;
    std::filesystem::path file_;
    std::string error_;
    double started_ = 0.0;
    double took_ = 0.0;
    std::vector<double> finishedAt_;  // when each of the last few frames was finished, oldest first
};
