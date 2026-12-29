#include "PictureSaver.h"

#include "core/Log.h"
#include "core/Text.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fs = std::filesystem;

namespace {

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

// Print sizes are at 300 dots an inch, the usual figure for a print looked at up close.
int dots(double millimetres) {
    return static_cast<int>(std::lround(millimetres / 25.4 * 300.0));
}

PosterSize paper(const char* name, int longMm, int shortMm) {
    char note[96];
    snprintf(note, sizeof(note), "%d x %d mm at 300 dots an inch", longMm, shortMm);
    return {name, dots(longMm), dots(shortMm), note};
}

PosterSize inches(const char* name, double longIn, double shortIn) {
    char note[96];
    snprintf(note, sizeof(note), "%g x %g inches at 300 dots an inch", longIn, shortIn);
    return {name, static_cast<int>(std::lround(longIn * 300.0)), static_cast<int>(std::lround(shortIn * 300.0)), note};
}

}  // namespace

const std::vector<PosterSize>& posterSizes() {
    static const std::vector<PosterSize> sizes = {
        {"4K screen", 3840, 2160, ""},        {"8K screen", 7680, 4320, ""},         paper("A4 paper", 297, 210),
        paper("A3 paper", 420, 297),          paper("A2 paper", 594, 420),           paper("A1 paper", 841, 594),
        paper("A0 paper", 1189, 841),         inches("Letter paper", 11, 8.5),       inches("Tabloid paper", 17, 11),
        inches("18 x 12 inch print", 18, 12), inches("24 x 18 inch poster", 24, 18), inches("36 x 24 inch poster", 36, 24),
    };
    return sizes;
}

uc::View2D viewForPicture(const uc::View2D& window, int windowWidth, int windowHeight, int width, int height) {
    uc::View2D view = window;
    if (windowWidth <= 0 || windowHeight <= 0 || width <= 0 || height <= 0) return view;
    // Compared by cross-multiplying, so that the same shape is found to be the same exactly.
    const double windowShape = static_cast<double>(windowWidth) * height;
    const double pictureShape = static_cast<double>(width) * windowHeight;
    // A picture that is narrower than the window keeps the window's width and grows taller.
    if (pictureShape < windowShape) view.height = window.height * windowShape / pictureShape;
    return view;
}

int removeLeftovers(const fs::path& folder) {
    int removed = 0;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::wstring name = it->path().filename().wstring();
        // (A picture's, or a video's.)
        const std::wstring start = L"Unbridled Chaos ";
        bool leftover = false;
        for (const std::wstring finish : {L".png.part", L".mp4.part"})
            if (name.size() > start.size() + finish.size() && name.compare(0, start.size(), start) == 0 &&
                name.compare(name.size() - finish.size(), finish.size(), finish) == 0)
                leftover = true;
        if (!leftover) continue;
        std::error_code failed;
        if (it->is_regular_file(failed) && fs::remove(it->path(), failed)) ++removed;
    }
    return removed;
}

fs::path pictureFile(const fs::path& folder, int width, int height) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t stem[128];
    swprintf_s(stem, L"Unbridled Chaos %04d-%02d-%02d %02d-%02d-%02d %dx%d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
               width, height);
    std::error_code ec;
    for (int n = 1; n < 1000; ++n) {
        std::wstring name = stem;
        if (n > 1) name += L" (" + std::to_wstring(n) + L")";
        const fs::path file = folder / (name + L".png");
        fs::path part = file;
        part += L".part";
        if (!fs::exists(file, ec) && !fs::exists(part, ec)) return file;
    }
    return folder / (std::wstring(stem) + L".png");
}

std::string megapixels(int width, int height) {
    const double millions = static_cast<double>(width) * height / 1e6;
    char text[64];
    if (millions < 10.0)
        snprintf(text, sizeof(text), "%.1f megapixels", millions);
    else
        snprintf(text, sizeof(text), "%.0f megapixels", millions);
    return text;
}

bool PictureSaver::start(uc::Module& module, const Request& request) {
    cancel();
    request_ = request;
    error_.clear();
    file_.clear();
    started_ = seconds();
    took_ = 0.0;

    if (request.width <= 0 || request.height <= 0 || request.width > kLongestPosterSide || request.height > kLongestPosterSide ||
        request.samples < 1 || request.samples > 8) {
        fail("that size cannot be made");
        return false;
    }
    std::error_code ec;
    fs::create_directories(request.folder, ec);
    if (!fs::is_directory(request.folder, ec)) {
        fail("the folder " + uc::pathUtf8(request.folder) + " could not be made");
        return false;
    }
    // A PNG of a fractal can be nearly as big as the bare pixels (3 bytes each), so that much room is
    // asked for before starting, not found to be missing an hour in.
    ULARGE_INTEGER room{};
    const double needed = static_cast<double>(request.width) * request.height * 3.0;
    if (GetDiskFreeSpaceExW(request.folder.c_str(), &room, nullptr, nullptr) && static_cast<double>(room.QuadPart) < needed) {
        char text[160];
        snprintf(text, sizeof(text), "the disk may not have room: this picture can take %.1f GB and %.1f GB are free", needed / 1e9,
                 static_cast<double>(room.QuadPart) / 1e9);
        fail(text);
        return false;
    }
    file_ = pictureFile(request.folder, request.width, request.height);
    if (!writer_.begin(file_, request.width, request.height)) {
        fail(uc::pathUtf8(file_) + " could not be started (the log says why)");
        return false;
    }
    const bool begun =
        job_.begin(module, request.scene, request.width, request.height, request.samples, request.colourPhase, uc::Frame::kExportSurface,
                   uc::TiledExport::kMostSamplesASide, [this](const uint8_t* rgba, int rows) { return writer_.write(rgba, rows); });
    if (!begun) {
        fail(job_.error());
        return false;
    }
    state_ = State::Working;
    uc::log::info("saving: %s, %dx%d, %dx%d points a pixel, to %s", request.what.c_str(), request.width, request.height, request.samples,
                  request.samples, uc::pathUtf8(file_).c_str());
    return true;
}

void PictureSaver::step(uc::RenderContext& context, double budget) {
    if (state_ != State::Working) return;
    const uc::TiledExport::State state = job_.step(context, budget);
    if (state == uc::TiledExport::State::Failed) {
        fail(job_.error());
    } else if (state == uc::TiledExport::State::Done) {
        if (!writer_.finish()) {
            // Either the last of it could not be written, or it is all there and only its name could
            // not be changed (PngWriter leaves it under its working name then).
            fs::path part = file_;
            part += L".part";
            std::error_code ec;
            if (fs::exists(part, ec))
                fail("the picture is complete but could not be given its name. It is " + uc::pathUtf8(part) +
                     ": rename it to end in .png to keep it");
            else
                fail(uc::pathUtf8(file_) + " could not be finished (is the disk full?)");
            return;
        }
        // The scene goes beside the picture, so the picture can be opened and drawn again at any size.
        fs::path sceneFile = file_;
        sceneFile.replace_extension(L".json");
        if (!uc::saveScene(sceneFile, request_.scene))
            uc::log::warn("saving: the scene file %s was not written", uc::pathUtf8(sceneFile).c_str());
        took_ = seconds() - started_;
        state_ = State::Done;
        uc::log::info("saved: %s in %.1f s", uc::pathUtf8(file_).c_str(), took_);
    }
}

void PictureSaver::cancel() {
    if (state_ == State::Working) uc::log::info("saving: cancelled at %.0f%%", job_.progress() * 100.0);
    job_.stop();
    writer_.cancel();
    state_ = State::Idle;
}

void PictureSaver::dismiss() {
    if (state_ == State::Done || state_ == State::Failed) state_ = State::Idle;
}

void PictureSaver::fail(const std::string& why) {
    job_.stop();
    writer_.cancel();
    error_ = why;
    took_ = seconds() - started_;
    state_ = State::Failed;
    uc::log::error("saving: %s", why.c_str());
}

double PictureSaver::elapsed() const {
    return state_ == State::Working ? seconds() - started_ : took_;
}

double PictureSaver::remaining() const {
    const double done = job_.progress();
    const double spent = elapsed();
    if (state_ != State::Working || done < 0.03 || spent < 1.0) return -1.0;
    return spent * (1.0 - done) / done;
}
