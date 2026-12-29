#include "Headless.h"

#include "Console.h"
#include "VideoSaver.h"

#include "core/Gpu.h"
#include "core/Image.h"
#include "core/Paths.h"
#include "core/Shaders.h"
#include "core/Text.h"
#include "kit/Export.h"
#include "kit/Module.h"

#include <chrono>
#include <cstdio>
#include <string>

namespace fs = std::filesystem;

namespace {

std::string format(const char* fmt, double a, double b = 0.0) {
    char text[256];
    snprintf(text, sizeof(text), fmt, a, b);
    return text;
}

}  // namespace

int renderSceneToFile(const fs::path& sceneFile, const fs::path& pngFile, int width, int height, int thumbnailWidth, int thumbnailHeight,
                      int samples) {
    uc::Scene scene;
    std::string error;
    if (!uc::loadScene(sceneFile, scene, error)) {
        say("render: " + error);
        return 2;
    }
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find(scene.module);
    if (!module) {
        say("render: " + uc::pathUtf8(sceneFile) + " is for a module this program does not have: \"" + scene.module + "\"");
        return 2;
    }

    uc::Gpu gpu;
    if (!gpu.create(nullptr, false)) {
        say("render: " + gpu.failure());
        return 1;
    }
    const fs::path root = uc::shaderRoot();
    if (root.empty()) {
        say("render: the shader files were not found");
        return 1;
    }
    uc::ShaderLibrary shaders;
    shaders.init(gpu.device(), root, gpu.doubles(), gpu.extendedDoubles());
    uc::RenderContext context{gpu, shaders};
    if (const std::string why = module->cannotDraw(context); !why.empty()) {
        say("render: " + why);
        return 1;
    }

    module->tidy(scene);
    // As in the app: a flat picture is not drawn closer than its module can draw it.
    if (module->viewKind(scene) == uc::ViewKind::Plane) {
        const double shortest = module->shortestView(context, scene, height);
        if (scene.view.height < shortest) {
            scene.view.height = shortest;
            say("render: the scene's view is closer than this picture can be drawn; it is drawn as close as that goes");
        }
    }
    if (samples > 1 && module->smoothsItself()) say("render: this picture is smooth as it is; --samples makes no difference to it");

    // A thumbnail needs the whole picture in memory to shrink it; anything else goes to the file as it
    // is drawn.
    const bool shrinking = thumbnailWidth > 0 && thumbnailHeight > 0;
    uc::Image image;
    uc::PngWriter writer;
    if (shrinking) {
        image.width = width;
        image.height = height;
    } else if (!writer.begin(pngFile, width, height)) {
        say("render: " + uc::pathUtf8(pngFile) + " could not be written (see the log)");
        return 1;
    }
    const auto start = std::chrono::steady_clock::now();
    auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
    uc::TiledExport job;
    const bool begun = job.begin(*module, scene, width, height, samples, 0.0, uc::Frame::kExportSurface, uc::TiledExport::kMostSamplesASide,
                                 [&](const uint8_t* rgba, int rows) {
                                     if (!shrinking) return writer.write(rgba, rows);
                                     image.rgba.insert(image.rgba.end(), rgba, rgba + static_cast<size_t>(rows) * width * 4);
                                     return true;
                                 });
    if (!begun) {
        say("render: " + job.error());
        return 1;
    }
    // A long job says how far it has got, every few seconds.
    double told = 0.0;
    uc::TiledExport::State state = uc::TiledExport::State::Working;
    while (state == uc::TiledExport::State::Working) {
        state = job.step(context, 0.25);
        if (state == uc::TiledExport::State::Working && elapsed() - told >= 5.0) {
            told = elapsed();
            say(format("render: %.0f%% after %.0f s", job.progress() * 100.0, told));
        }
    }
    const bool drawn = state == uc::TiledExport::State::Done;
    gpu.drainDebugMessages();
    // Checked in this order so the message names the cause, not a symptom.
    if (!shaders.lastError().empty()) {
        say("render: a shader did not compile:\n" + shaders.lastError());
        return 1;
    }
    if (gpu.lost()) {
        say("render: the graphics device was lost part-way");
        return 1;
    }
    if (!drawn) {
        say("render: " + job.error());
        return 1;
    }

    bool saved = false;
    if (shrinking) {
        image = uc::thumbnail(image, thumbnailWidth, thumbnailHeight);
        saved = !image.rgba.empty() && uc::savePng(pngFile, image);
        width = thumbnailWidth;
        height = thumbnailHeight;
    } else {
        saved = writer.finish();
    }
    if (!saved) {
        say("render: " + uc::pathUtf8(pngFile) + " could not be written (see the log)");
        return 1;
    }
    say("render: " + uc::pathUtf8(pngFile) + format(" (%.0fx%.0f)", width, height) + format(" in %.2f s", elapsed()));
    return 0;
}

int renderVideoToFile(const fs::path& sceneFile, const fs::path& videoFile, int width, int height, int samples, double seconds,
                      int framesASecond) {
    uc::Scene scene;
    std::string error;
    if (!uc::loadScene(sceneFile, scene, error)) {
        say("video: " + error);
        return 2;
    }
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find(scene.module);
    if (!module) {
        say("video: " + uc::pathUtf8(sceneFile) + " is for a module this program does not have: \"" + scene.module + "\"");
        return 2;
    }
    uc::Gpu gpu;
    if (!gpu.create(nullptr, false)) {
        say("video: " + gpu.failure());
        return 1;
    }
    const fs::path root = uc::shaderRoot();
    if (root.empty()) {
        say("video: the shader files were not found");
        return 1;
    }
    uc::ShaderLibrary shaders;
    shaders.init(gpu.device(), root, gpu.doubles(), gpu.extendedDoubles());
    uc::RenderContext context{gpu, shaders};
    if (const std::string why = module->cannotDraw(context); !why.empty()) {
        say("video: " + why);
        return 1;
    }
    module->tidy(scene);
    // As in the app: a flat picture is not drawn closer than its module can draw it, and a deep one
    // is smoothed only as far as there is detail to smooth.
    if (module->viewKind(scene) == uc::ViewKind::Plane) {
        const double shortest = module->shortestView(context, scene, height);
        if (scene.view.height < shortest) {
            scene.view.height = shortest;
            say("video: the scene's view is closer than this picture can be drawn; the video ends as close as that goes");
        }
        const int asked = samples;
        const auto tooFine = [&](int n) { return scene.view.height < module->shortestView(context, scene, height * n); };
        while (samples > 1 && tooFine(samples)) --samples;
        if (samples < asked) say(format("video: this deep, the picture can only be smoothed %.0f x %.0f", samples, samples));
    }

    const Film film = filmOf(*module, scene);
    if (film.kind == FilmKind::None) {
        say("video: nothing in this scene moves: its view is the opening view, its colours are not cycling and it does not move by itself");
        return 2;
    }
    VideoSaver::Request request;
    request.scene = scene;
    request.kind = film.kind;
    request.from = module->openingView(scene);
    request.width = width;
    request.height = height;
    request.framesASecond = framesASecond;
    request.seconds = seconds > 0.0 ? seconds : film.seconds;
    request.samples = samples;
    request.file = videoFile;
    VideoSaver saver;
    if (!saver.start(*module, request)) {
        say("video: " + saver.error());
        return 1;
    }
    say(format("video: %.0f frames, %.0f a second", saver.frames(), framesASecond));
    // A long job says how far it has got, every few seconds.
    double told = 0.0;
    while (saver.working()) {
        saver.step(context, 0.25);
        if (saver.working() && saver.elapsed() - told >= 5.0) {
            told = saver.elapsed();
            say(format("video: frame %.0f after %.0f s", saver.frame(), told));
        }
    }
    gpu.drainDebugMessages();
    if (!shaders.lastError().empty()) {
        say("video: a shader did not compile:\n" + shaders.lastError());
        return 1;
    }
    if (saver.state() != VideoSaver::State::Done) {
        say("video: " + saver.error());
        return 1;
    }
    say("video: " + uc::pathUtf8(videoFile) + format(" (%.0fx%.0f)", width, height) +
        format(", %.0f frames in %.1f s", saver.frames(), saver.elapsed()));
    return 0;
}

int comparePictures(const fs::path& a, const fs::path& b, double tolerance) {
    uc::Image first, second;
    if (!uc::loadPng(a, first)) {
        say("compare: can't read " + uc::pathUtf8(a));
        return 2;
    }
    if (!uc::loadPng(b, second)) {
        say("compare: can't read " + uc::pathUtf8(b));
        return 2;
    }
    const uc::ImageDifference d = uc::compare(first, second);
    if (!d.sameSize) {
        say("compare: DIFFERENT, the pictures are not the same size (" + format("%.0fx%.0f", first.width, first.height) + " and " +
            format("%.0fx%.0f", second.width, second.height) + ")");
        return 1;
    }
    const bool same = d.mean <= tolerance;
    say(std::string("compare: ") + (same ? "same" : "DIFFERENT") + format(", average difference %.3f, largest %.0f", d.mean, d.worst) +
        format(" (allowed average %.3f)", tolerance));
    return same ? 0 : 1;
}
