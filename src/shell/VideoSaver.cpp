#include "VideoSaver.h"

#include "PictureSaver.h"

#include "core/Log.h"
#include "core/Text.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace fs = std::filesystem;

namespace {

// ---- How a video is paced. These are the numbers to tune. ----
// A journey's suggested length gives it this pace, in steps a second (kit/Journey.h): at 0.5 the
// picture doubles in size every second on the way in.
const double kJourneyPace = 0.5;
// It gathers speed over this long (a third of the way at most), and slows over as long.
const double kJourneyRamp = 2.0;
// At the end it rests on the last view for this long (a tenth of the video at most).
const double kJourneyHold = 1.0;
// A turn round a thing in space suggests this long.
const double kTurnSeconds = 20.0;
const double kItselfSeconds = 20.0;  // a good length for a picture that just carries on

// Whether the picture moves by itself: whether it is a different one a second from now.
bool movesByItself(const uc::Module& module, const uc::Scene& scene) {
    uc::Scene after = scene;
    module.later(after, 1.0);
    return after.params != scene.params;
}
// The time left is judged from this many of the latest frames.
const size_t kFramesJudgedBy = 48;

double seconds() {
    static LARGE_INTEGER frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / static_cast<double>(frequency.QuadPart);
}

}  // namespace

const std::vector<VideoSize>& videoSizes() {
    static const std::vector<VideoSize> sizes = {
        {"HD (1280 \xC3\x97 720)", 1280, 720},
        {"Full HD (1920 \xC3\x97 1080)", 1920, 1080},
        {"1440p (2560 \xC3\x97 1440)", 2560, 1440},
        {"4K (3840 \xC3\x97 2160)", 3840, 2160},
    };
    return sizes;
}

Film filmOf(const uc::Module& module, const uc::Scene& scene) {
    Film film;
    if (module.viewKind(scene) == uc::ViewKind::Orbit) {
        film.kind = FilmKind::Turn;
        film.what = module.ambientSwing(scene) > 0.0 ? "A look to either side of it and back, moving as it does on screen."
                                                     : "Once round it, moving as it does on screen.";
        film.seconds = kTurnSeconds;
        return film;
    }
    const uc::Journey journey(module.openingView(scene), scene.view);
    if (journey.length() >= 0.2) {
        film.kind = FilmKind::Journey;
        film.what = "The journey from the opening view to the view on screen.";
        film.seconds = std::round(uc::journeySeconds(journey.length(), kJourneyPace, kJourneyRamp) + kJourneyHold);
    } else if (scene.colour.cycle != 0.0) {
        film.kind = FilmKind::Colours;
        film.what = "The colours going once round the palette: a video that can be played over and over without a join.";
        film.seconds = std::round(1.0 / std::fabs(scene.colour.cycle));
    } else if (movesByItself(module, scene)) {
        film.kind = FilmKind::Itself;
        film.what = "The picture as it goes on from here by itself.";
        film.seconds = kItselfSeconds;
    } else {
        film.what =
            "Nothing in this picture moves yet. Zoom in somewhere, and the video is the journey there from the opening "
            "view; or set the colours cycling, and it is the colours going round. A picture that runs by itself is "
            "filmed running, once it is set running.";
        return film;
    }
    film.seconds = std::min(std::max(film.seconds, kShortestVideo * 2.0), kLongestVideo);
    return film;
}

fs::path videoFile(const fs::path& folder, int width, int height) {
    fs::path file = pictureFile(folder, width, height);
    // (pictureFile has made sure no picture of that name is there; a video of that name could be.)
    std::error_code ec;
    for (int n = 1; n < 1000; ++n) {
        fs::path candidate = file;
        candidate.replace_extension();
        if (n > 1) candidate += L" (" + std::to_wstring(n) + L")";
        candidate += L".mp4";
        fs::path part = candidate;
        part += L".part";
        if (!fs::exists(candidate, ec) && !fs::exists(part, ec)) return candidate;
    }
    return file.replace_extension(L".mp4");
}

int VideoSaver::frameCount(const Request& request) {
    return std::max(2, static_cast<int>(std::lround(request.seconds * request.framesASecond)));
}

uc::Scene VideoSaver::frameScene(const uc::Module& module, const Request& request, const uc::Journey& journey, int index,
                                 double& colourPhase) {
    const int frames = frameCount(request);
    index = std::min(std::max(index, 0), frames - 1);
    const double t = static_cast<double>(index) / request.framesASecond;
    // The whole length, measured to the last frame: that one is the end exactly.
    const double all = static_cast<double>(frames - 1) / request.framesASecond;
    uc::Scene scene = request.scene;
    colourPhase = request.colourPhase + scene.colour.cycle * t;
    switch (request.kind) {
    case FilmKind::Journey: {
        const double travel = all - std::min(kJourneyHold, all * 0.1);
        scene.view = journey.at(uc::journeyAlong(journey.length(), travel, std::min(kJourneyRamp, travel / 3.0), t));
        break;
    }
    case FilmKind::Turn: {
        // One whole turn, the last frame one step short of where the first was: played over, it goes on round.
        // (Or, for a thing not to be taken all the way round, to one side, to the other and back: the
        // same join.)
        const double swing = module.ambientSwing(scene);
        if (swing > 0.0)
            scene.view.x += swing * std::sin(2.0 * 3.14159265358979 * index / frames);
        else
            scene.view.x += 360.0 * index / frames;
        break;
    }
    case FilmKind::Colours:
        // Once round the palette whatever the length, the way they were cycling; the last frame one
        // step short of the first, so that played over it has no join.
        colourPhase = request.colourPhase + (scene.colour.cycle < 0.0 ? -1.0 : 1.0) * index / frames;
        break;
    case FilmKind::Itself:  // (the view stays; `later` below is the whole of it)
    case FilmKind::None:
        break;
    }
    module.later(scene, t);
    return uc::withChoicesFixed(module, scene);
}

bool VideoSaver::start(uc::Module& module, const Request& request) {
    cancel();
    request_ = request;
    module_ = &module;
    error_.clear();
    file_.clear();
    started_ = seconds();
    took_ = 0.0;
    frame_ = 0;
    frames_ = frameCount(request);
    finishedAt_.clear();

    std::string why;
    if (request.kind == FilmKind::None) {
        fail("nothing in this picture moves");
        return false;
    }
    if (!uc::videoSizeOk(request.width, request.height, why)) {
        fail(why);
        return false;
    }
    if (request.framesASecond < 1 || request.framesASecond > 240 || !(request.seconds >= kShortestVideo) ||
        !(request.seconds <= kLongestVideo) || request.samples < 1 || request.samples > 8) {
        fail("a video that long or that fast cannot be made");
        return false;
    }
    std::error_code ec;
    fs::path folder = request.file.empty() ? request.folder : request.file.parent_path();
    if (folder.empty()) folder = fs::current_path(ec);  // a bare file name: where the program was started
    if (!folder.empty()) fs::create_directories(folder, ec);
    if (!folder.empty() && !fs::is_directory(folder, ec)) {
        fail("the folder " + uc::pathUtf8(folder) + " could not be made");
        return false;
    }
    // Room is asked for before starting, not found to be missing an hour in: half as much again as
    // the file is meant to come to.
    ULARGE_INTEGER room{};
    const double needed =
        uc::VideoWriter::usualMegabits(request.width, request.height, request.framesASecond) * 1e6 / 8.0 * request.seconds * 1.5;
    if (!folder.empty() && GetDiskFreeSpaceExW(folder.c_str(), &room, nullptr, nullptr) && static_cast<double>(room.QuadPart) < needed) {
        char text[160];
        snprintf(text, sizeof(text), "the disk may not have room: this video can take %.1f GB and %.1f GB are free", needed / 1e9,
                 static_cast<double>(room.QuadPart) / 1e9);
        fail(text);
        return false;
    }
    journey_ = request.kind == FilmKind::Journey ? uc::Journey(request.from, request.scene.view) : uc::Journey();
    try {
        pixels_.assign(static_cast<size_t>(request.width) * request.height * 4, 0);
    } catch (const std::bad_alloc&) {
        fail("there is not enough memory for a video that size");
        return false;
    }
    file_ = request.file.empty() ? videoFile(request.folder, request.width, request.height) : request.file;
    if (!writer_.begin(file_, request.width, request.height, request.framesASecond)) {
        fail(writer_.error());
        return false;
    }
    state_ = State::Working;
    uc::log::info("saving: video, %dx%d, %d frames at %d a second, %dx%d points a pixel, to %s", request.width, request.height, frames_,
                  request.framesASecond, request.samples, request.samples, uc::pathUtf8(file_).c_str());
    return true;
}

void VideoSaver::step(uc::RenderContext& context, double budget) {
    if (state_ != State::Working) return;
    const double began = seconds();
    do {
        if (job_.state() != uc::TiledExport::State::Working) {
            // The next frame begins.
            double colourPhase = 0.0;
            const uc::Scene scene = frameScene(*module_, request_, journey_, frame_, colourPhase);
            rows_ = 0;
            const bool begun =
                job_.begin(*module_, scene, request_.width, request_.height, request_.samples, colourPhase, uc::Frame::kExportSurface,
                           uc::TiledExport::kMostSamplesASide, [this](const uint8_t* rgba, int rows) {
                               if (rows <= 0 || rows_ + rows > request_.height) return false;
                               const size_t row = static_cast<size_t>(request_.width) * 4;
                               std::memcpy(pixels_.data() + row * static_cast<size_t>(rows_), rgba, row * static_cast<size_t>(rows));
                               rows_ += rows;
                               return true;
                           });
            if (!begun) {
                fail(job_.error());
                return;
            }
        }
        const uc::TiledExport::State state = job_.step(context, std::max(budget - (seconds() - began), 0.001));
        if (state == uc::TiledExport::State::Failed) {
            fail(job_.error());
            return;
        }
        if (state == uc::TiledExport::State::Done) {
            if (rows_ != request_.height || !writer_.write(pixels_.data())) {
                fail(writer_.error().empty() ? "a frame came out the wrong size" : writer_.error());
                return;
            }
            job_.stop();
            if (finishedAt_.size() >= kFramesJudgedBy) finishedAt_.erase(finishedAt_.begin());
            finishedAt_.push_back(seconds());
            if (++frame_ >= frames_) {
                if (!writer_.finish()) {
                    fail(writer_.error());
                    return;
                }
                // The scene goes beside the video: the place it ends at, in the last frame's colours,
                // to open and go on from. (Not beside a video whose name was given: a file of that
                // name may be there already, the very scene the video was made from.)
                if (request_.file.empty()) {
                    fs::path sceneFile = file_;
                    sceneFile.replace_extension(L".json");
                    double phase = 0.0;
                    frameScene(*module_, request_, journey_, frames_ - 1, phase);
                    uc::Scene last = request_.scene;
                    // (As late as the last frame, where the picture moves by itself.)
                    module_->later(last, static_cast<double>(frames_ - 1) / request_.framesASecond);
                    last.colour.offset += phase;
                    last.colour.offset -= std::floor(last.colour.offset);
                    last.colour.cycle = 0.0;
                    if (!uc::saveScene(sceneFile, last))
                        uc::log::warn("saving: the scene file %s was not written", uc::pathUtf8(sceneFile).c_str());
                }
                took_ = seconds() - started_;
                state_ = State::Done;
                uc::log::info("saved: %s, %d frames, in %.1f s", uc::pathUtf8(file_).c_str(), frames_, took_);
                return;
            }
        }
    } while (seconds() - began < budget);
}

void VideoSaver::cancel() {
    if (state_ == State::Working) uc::log::info("saving: video cancelled at frame %d of %d", frame_, frames_);
    job_.stop();
    writer_.cancel();
    state_ = State::Idle;
}

void VideoSaver::dismiss() {
    if (state_ == State::Done || state_ == State::Failed) state_ = State::Idle;
}

void VideoSaver::fail(const std::string& why) {
    job_.stop();
    writer_.cancel();
    error_ = why;
    took_ = seconds() - started_;
    state_ = State::Failed;
    uc::log::error("saving: video: %s", why.c_str());
}

double VideoSaver::progress() const {
    if (state_ == State::Done) return 1.0;
    if (frames_ <= 0) return 0.0;
    const double within = job_.state() == uc::TiledExport::State::Working ? job_.progress() : 0.0;
    return std::min((frame_ + within) / frames_, 1.0);
}

double VideoSaver::elapsed() const {
    return state_ == State::Working ? seconds() - started_ : took_;
}

double VideoSaver::remaining() const {
    if (state_ != State::Working || finishedAt_.size() < 8 || elapsed() < 2.0) return -1.0;
    const double each = (finishedAt_.back() - finishedAt_.front()) / static_cast<double>(finishedAt_.size() - 1);
    return each * (frames_ - frame_);
}
