// Saving a video: what there is to film, what each frame shows, and the file that results.
#include "FieldCheck.h"
#include "VideoCheck.h"
#include "VideoSaver.h"

#include "core/Text.h"
#include "kit/Orbit.h"
#include "kit/Scene.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

fs::path freshFolder(const char* name) {
    const fs::path folder = uc::programFolder() / "test-scratch" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    return folder;
}

struct Filming {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    Filming() { uc::registerAllModules(registry); }
    uc::Module& module(const char* id) {
        uc::Module* found = registry.find(id);
        REQUIRE(found != nullptr);
        return *found;
    }
    void finish(VideoSaver& saver) {
        for (int i = 0; i < 1000000 && saver.working(); ++i) saver.step(context, 0.01);
    }
    // The scene drawn as a saved picture is.
    uc::Image picture(uc::Module& module, const uc::Scene& scene, int width, int height, int samples) {
        uc::Image image;
        image.width = width;
        image.height = height;
        uc::TiledExport job;
        REQUIRE(job.begin(module, scene, width, height, samples, 0.0, uc::Frame::kExportSurface, uc::TiledExport::kMostSamplesASide,
                          [&](const uint8_t* rgba, int rows) {
                              image.rgba.insert(image.rgba.end(), rgba, rgba + static_cast<size_t>(rows) * width * 4);
                              return true;
                          }));
        uc::TiledExport::State state = uc::TiledExport::State::Working;
        for (int i = 0; i < 100000 && state == uc::TiledExport::State::Working; ++i) state = job.step(context, 0.05);
        REQUIRE(state == uc::TiledExport::State::Done);
        return image;
    }
};

size_t filesIn(const fs::path& folder) {
    size_t count = 0;
    for (const auto& entry : fs::directory_iterator(folder)) count += entry.is_regular_file() ? 1 : 0;
    return count;
}

}  // namespace

TEST_CASE("video saver: what there is to film in a picture") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* mandelbrot = registry.find("mandelbrot");
    uc::Module* attractors = registry.find("attractors");
    REQUIRE(mandelbrot != nullptr);
    REQUIRE(attractors != nullptr);

    // The opening view, standing still: nothing moves.
    uc::Scene scene = mandelbrot->defaultScene();
    Film film = filmOf(*mandelbrot, scene);
    CHECK(film.kind == FilmKind::None);
    CHECK(!film.what.empty());

    // ...unless its colours are cycling: then once round the palette, at the speed they go.
    scene.colour.cycle = -0.05;
    film = filmOf(*mandelbrot, scene);
    CHECK(film.kind == FilmKind::Colours);
    CHECK(film.seconds == doctest::Approx(20.0));

    // Somewhere else: the journey there. The deeper, the longer; and never an absurd length.
    scene.view = {-0.7453, 0.1127, 0.0065};
    film = filmOf(*mandelbrot, scene);
    CHECK(film.kind == FilmKind::Journey);
    const double shallow = film.seconds;
    CHECK(shallow > 6.0);
    CHECK(shallow < 30.0);
    scene.view.height = 1e-12;
    CHECK(filmOf(*mandelbrot, scene).seconds > shallow * 2.0);
    scene.view.height = 1e-290;
    CHECK(filmOf(*mandelbrot, scene).seconds <= kLongestVideo);

    // A thing in space: a turn round it.
    film = filmOf(*attractors, attractors->defaultScene());
    CHECK(film.kind == FilmKind::Turn);
    CHECK(film.seconds > 5.0);

    // A flat picture that moves by itself, seen from where it opens: as it goes on. Paused, there is
    // nothing to film; zoomed in, it is the journey there (during which it goes on moving).
    uc::Module* universes = registry.find("universes");
    REQUIRE(universes != nullptr);
    uc::Scene world = universes->defaultScene();
    film = filmOf(*universes, world);
    CHECK(film.kind == FilmKind::Itself);
    CHECK(film.seconds >= 10.0);
    CHECK(!film.what.empty());
    world.params["running"] = 0.0;
    CHECK(filmOf(*universes, world).kind == FilmKind::None);
    world.params["running"] = 1.0;
    world.view.height /= 8.0;
    CHECK(filmOf(*universes, world).kind == FilmKind::Journey);

    // A flame kept turning changes size as it goes, but its opening view does not: so wherever
    // round it is, the film of it seen from there is of the flame turning, not of a journey.
    uc::Module* flames = registry.find("flames");
    REQUIRE(flames != nullptr);
    uc::Scene flame = flames->defaultScene();
    CHECK(filmOf(*flames, flame).kind == FilmKind::None);
    flame.params["turning"] = 1.0;
    flame.view = flames->openingView(flame);
    for (double turn : {0.0, 45.0, 90.0, 200.0, 300.0}) {
        CAPTURE(turn);
        flame.params["turn"] = turn;
        CHECK(filmOf(*flames, flame).kind == FilmKind::Itself);
    }

    // A thing in space that is not to be taken all the way round (the Mandelbulb, when the view
    // circles a place on its surface: round the back is the inside) is filmed swung to either
    // side and back, which joins up when played over just as a whole turn does.
    uc::Module* bulb = registry.find("mandelbulb");
    REQUIRE(bulb != nullptr);
    uc::Scene whole = bulb->defaultScene();
    CHECK(filmOf(*bulb, whole).kind == FilmKind::Turn);
    CHECK(filmOf(*bulb, whole).what.find("Once round") != std::string::npos);
    uc::Scene surface = whole;
    bulb->pressed(surface, "circle");
    bulb->tidy(surface);
    surface.view = bulb->firstView(surface);
    REQUIRE(bulb->ambientSwing(surface) > 0.0);
    CHECK(filmOf(*bulb, surface).kind == FilmKind::Turn);
    CHECK(filmOf(*bulb, surface).what.find("either side") != std::string::npos);
    VideoSaver::Request swung;
    swung.scene = surface;
    swung.kind = FilmKind::Turn;
    swung.framesASecond = 30;
    swung.seconds = 8.0;
    const int swungFrames = VideoSaver::frameCount(swung);
    double swungPhase = 0.0;
    const double swing = bulb->ambientSwing(surface);
    const auto turnAt = [&](int index) {
        return VideoSaver::frameScene(*bulb, swung, uc::Journey(), index, swungPhase).view.x - surface.view.x;
    };
    CHECK(turnAt(0) == doctest::Approx(0.0));
    CHECK(turnAt(swungFrames / 4) == doctest::Approx(swing));
    CHECK(std::fabs(turnAt(swungFrames / 2)) < 1e-9);
    CHECK(turnAt(3 * swungFrames / 4) == doctest::Approx(-swing));
    // The last frame is one step short of the first, as for a whole turn: no join.
    CHECK(std::fabs(turnAt(swungFrames - 1)) < swing * 0.03);
    CHECK(turnAt(swungFrames - 1) < 0.0);
    for (int i = 0; i < swungFrames; ++i) CHECK(std::fabs(turnAt(i)) <= swing + 1e-9);
    // The whole bulb still goes once round.
    swung.scene = whole;
    CHECK(VideoSaver::frameScene(*bulb, swung, uc::Journey(), swungFrames / 2, swungPhase).view.x - whole.view.x == doctest::Approx(180.0));

    // The sizes offered are all ones a video can be.
    for (const VideoSize& size : videoSizes()) {
        std::string why;
        CHECK(uc::videoSizeOk(size.width, size.height, why));
        CHECK(!size.name.empty());
    }
}

TEST_CASE("video saver: a journey's frames go from the opening view to the view asked for, and rest there") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("mandelbrot");
    REQUIRE(module != nullptr);
    VideoSaver::Request request;
    request.scene = module->defaultScene();
    request.scene.view = {-0.7453, 0.1127, 0.0065};
    request.scene.colour.cycle = 0.1;
    request.kind = FilmKind::Journey;
    request.from = module->openingView(request.scene);
    request.framesASecond = 30;
    request.seconds = 12.0;
    request.colourPhase = 0.25;
    const int frames = VideoSaver::frameCount(request);
    CHECK(frames == 360);
    const uc::Journey journey(request.from, request.scene.view);

    double phase = 0.0;
    const uc::Scene first = VideoSaver::frameScene(*module, request, journey, 0, phase);
    CHECK(first.view == request.from);
    CHECK(phase == doctest::Approx(0.25));
    const uc::Scene last = VideoSaver::frameScene(*module, request, journey, frames - 1, phase);
    CHECK(last.view == request.scene.view);
    CHECK(phase == doctest::Approx(0.25 + 0.1 * (frames - 1) / 30.0));  // the colours cycle on as they were
    // The last second is spent on the view arrived at.
    CHECK(VideoSaver::frameScene(*module, request, journey, frames - 20, phase).view == request.scene.view);
    CHECK(VideoSaver::frameScene(*module, request, journey, frames - 45, phase).view != request.scene.view);
    // On the way the view only gets closer, a little at a time, and each frame's count of iterations
    // is settled for that frame (it is chosen from the view, and must not differ from tile to tile).
    double before = request.from.height * 1.0001;
    for (int i = 0; i < frames; ++i) {
        const uc::Scene scene = VideoSaver::frameScene(*module, request, journey, i, phase);
        CHECK(scene.view.height <= before);
        CHECK(scene.view.height > before * 0.9);
        CHECK(scene.param("iterations", 0.0) > 0.0);
        before = scene.view.height;
    }
    // A frame number out of range is the nearest frame there is.
    CHECK(VideoSaver::frameScene(*module, request, journey, 100000, phase).view == request.scene.view);
    CHECK(VideoSaver::frameScene(*module, request, journey, -5, phase).view == request.from);
}

TEST_CASE("video saver: a turn goes once round, the points moving, and the colours once round the palette") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* attractors = registry.find("attractors");
    uc::Module* mandelbrot = registry.find("mandelbrot");
    REQUIRE(attractors != nullptr);
    REQUIRE(mandelbrot != nullptr);

    VideoSaver::Request turn;
    turn.scene = attractors->defaultScene();
    turn.kind = FilmKind::Turn;
    turn.framesASecond = 30;
    turn.seconds = 10.0;
    const int frames = VideoSaver::frameCount(turn);
    double phase = 0.0;
    const uc::Scene first = VideoSaver::frameScene(*attractors, turn, uc::Journey(), 0, phase);
    const uc::Scene half = VideoSaver::frameScene(*attractors, turn, uc::Journey(), frames / 2, phase);
    const uc::Scene last = VideoSaver::frameScene(*attractors, turn, uc::Journey(), frames - 1, phase);
    CHECK(first.view == turn.scene.view);
    CHECK(half.view.x - first.view.x == doctest::Approx(180.0));
    CHECK(last.view.x - first.view.x == doctest::Approx(360.0 - 360.0 / frames));  // one step short: it joins up
    CHECK(half.view.y == first.view.y);
    CHECK(half.view.height == first.view.height);
    // The points are older in each frame than in the one before, by the same amount each time.
    const double age0 = first.param("age", 0.0),
                 age1 = VideoSaver::frameScene(*attractors, turn, uc::Journey(), 30, phase).param("age", 0.0);
    const double age2 = VideoSaver::frameScene(*attractors, turn, uc::Journey(), 60, phase).param("age", 0.0);
    CHECK(age0 == turn.scene.param("age", 0.0));
    CHECK(age1 > age0);
    CHECK(age2 - age1 == doctest::Approx(age1 - age0).epsilon(0.02));

    VideoSaver::Request colours;
    colours.scene = mandelbrot->defaultScene();
    colours.scene.colour.cycle = -0.3;
    colours.kind = FilmKind::Colours;
    colours.framesASecond = 25;
    colours.seconds = 8.0;
    colours.colourPhase = 0.5;
    const int count = VideoSaver::frameCount(colours);
    VideoSaver::frameScene(*mandelbrot, colours, uc::Journey(), 0, phase);
    CHECK(phase == doctest::Approx(0.5));
    const uc::Scene quarter = VideoSaver::frameScene(*mandelbrot, colours, uc::Journey(), count / 4, phase);
    CHECK(phase == doctest::Approx(0.25));  // the way they were going, whatever the length
    CHECK(quarter.view == colours.scene.view);
    VideoSaver::frameScene(*mandelbrot, colours, uc::Journey(), count - 1, phase);
    CHECK(phase == doctest::Approx(0.5 - 1.0 + 1.0 / count));
}

TEST_CASE("video saver: a journey ends up as a video file whose frames are the journey") {
    if (!canSaveVideos()) return;
    Filming filming;
    uc::Module& module = filming.module("mandelbrot");
    const fs::path folder = freshFolder("video-journey");

    VideoSaver::Request request;
    request.scene = module.defaultScene();
    request.scene.view = {-0.7453, 0.1127, 0.0065};
    request.scene.colour.palette = "Ember";
    request.kind = FilmKind::Journey;
    request.from = module.openingView(request.scene);
    request.width = 320;
    request.height = 180;
    request.framesASecond = 24;
    request.seconds = 2.0;
    request.samples = 2;
    request.folder = folder;

    VideoSaver saver;
    REQUIRE(saver.start(module, request));
    CHECK(saver.working());
    CHECK(saver.frames() == 48);
    CHECK(saver.progress() == 0.0);
    saver.step(filming.context, 0.01);
    CHECK(saver.elapsed() > 0.0);
    filming.finish(saver);
    REQUIRE(saver.state() == VideoSaver::State::Done);
    CHECK(saver.progress() == 1.0);
    CHECK(saver.frame() == 48);
    CHECK(saver.error().empty());

    // The video, and the scene it ends at beside it; nothing part-made.
    const fs::path file = saver.file();
    CHECK(file.extension() == ".mp4");
    CHECK(file.parent_path() == folder);
    CHECK(fs::exists(file));
    CHECK(filesIn(folder) == 2);
    fs::path sceneFile = file;
    sceneFile.replace_extension(".json");
    uc::Scene kept;
    std::string error;
    REQUIRE(uc::loadScene(sceneFile, kept, error));
    CHECK(kept.view == request.scene.view);
    CHECK(kept.colour.palette == "Ember");
    CHECK(kept.colour.cycle == 0.0);

    // Its first frame is the opening view and its last the view asked for, drawn as a saved picture is.
    const Played start = play(file, 0), end = play(file, 47);
    REQUIRE(start.ok);
    CHECK(start.width == 320);
    CHECK(start.height == 180);
    CHECK(start.frames == 48);
    uc::Scene opening = request.scene;
    opening.view = request.from;
    const uc::Image wantStart = filming.picture(module, opening, 320, 180, 2),
                    wantEnd = filming.picture(module, request.scene, 320, 180, 2);
    REQUIRE(start.frame.width == 320);
    REQUIRE(end.frame.width == 320);
    CHECK(brightnessApart(start.frame, wantStart) < 4.0);
    CHECK(brightnessApart(end.frame, wantEnd) < 4.0);
    CHECK(brightnessApart(start.frame, wantEnd) > 20.0);  // (and they are not the same picture)

    // A second one made the same second gets a name of its own.
    VideoSaver again;
    REQUIRE(again.start(module, request));
    CHECK(again.file() != file);
    again.cancel();
}

TEST_CASE("video saver: a video given a name goes there, and leaves a scene file of that name alone") {
    if (!canSaveVideos()) return;
    Filming filming;
    uc::Module& module = filming.module("mandelbrot");
    const fs::path folder = freshFolder("video-named");
    // (As when a video is made of a scene file and named after it.)
    const fs::path sceneFile = folder / "place.json";
    {
        std::ofstream out(sceneFile);
        out << "{ \"name\": \"A place\", \"module\": \"mandelbrot\" }";
    }
    const auto sceneSize = fs::file_size(sceneFile);

    VideoSaver::Request request;
    request.scene = module.defaultScene();
    request.scene.colour.cycle = 0.5;
    request.kind = FilmKind::Colours;
    request.width = 320;
    request.height = 180;
    request.framesASecond = 24;
    request.seconds = 2.0;
    request.samples = 1;
    request.file = folder / "place.mp4";
    VideoSaver saver;
    REQUIRE(saver.start(module, request));
    CHECK(saver.file() == request.file);
    filming.finish(saver);
    REQUIRE(saver.state() == VideoSaver::State::Done);
    CHECK(fs::exists(request.file));
    CHECK(fs::file_size(sceneFile) == sceneSize);
    CHECK(filesIn(folder) == 2);

    // Made again, it takes the first one's place.
    REQUIRE(saver.start(module, request));
    filming.finish(saver);
    REQUIRE(saver.state() == VideoSaver::State::Done);
    CHECK(filesIn(folder) == 2);
    CHECK(play(request.file, 0).frames == 48);
}

TEST_CASE("video saver: cancelling leaves nothing behind, and what cannot be made is refused with a reason") {
    if (!canSaveVideos()) return;
    Filming filming;
    uc::Module& module = filming.module("mandelbrot");
    const fs::path folder = freshFolder("video-cancel");

    VideoSaver::Request request;
    request.scene = module.defaultScene();
    request.scene.view = {-0.7453, 0.1127, 0.0065};
    request.kind = FilmKind::Journey;
    request.from = module.openingView(request.scene);
    request.width = 320;
    request.height = 180;
    request.framesASecond = 30;
    request.seconds = 60.0;
    request.folder = folder;

    VideoSaver saver;
    REQUIRE(saver.start(module, request));
    for (int i = 0; i < 20; ++i) saver.step(filming.context, 0.01);
    CHECK(saver.working());
    CHECK(saver.frame() > 0);
    CHECK(saver.progress() > 0.0);
    CHECK(saver.progress() < 1.0);
    saver.cancel();
    CHECK(saver.state() == VideoSaver::State::Idle);
    CHECK(filesIn(folder) == 0);

    VideoSaver::Request odd = request;
    odd.width = 321;
    CHECK(!saver.start(module, odd));
    CHECK(saver.state() == VideoSaver::State::Failed);
    CHECK(saver.error().find("even") != std::string::npos);
    VideoSaver::Request still = request;
    still.kind = FilmKind::None;
    CHECK(!saver.start(module, still));
    CHECK(!saver.error().empty());
    VideoSaver::Request endless = request;
    endless.seconds = 1e6;
    CHECK(!saver.start(module, endless));
    saver.dismiss();
    CHECK(saver.state() == VideoSaver::State::Idle);
    CHECK(filesIn(folder) == 0);
}

TEST_CASE("video saver: a thing in space is filmed with its points moving") {
    if (!canSaveVideos()) return;
    Filming filming;
    uc::Module& module = filming.module("attractors");
    const fs::path folder = freshFolder("video-turn");

    VideoSaver::Request request;
    request.scene = module.defaultScene();
    request.kind = FilmKind::Turn;
    request.width = 320;
    request.height = 180;
    request.framesASecond = 24;
    request.seconds = 2.0;
    request.samples = 1;
    request.folder = folder;
    VideoSaver saver;
    REQUIRE(saver.start(module, request));
    filming.finish(saver);
    REQUIRE(saver.state() == VideoSaver::State::Done);

    // Frame 24 is half a turn on from frame 0: drawn directly, those two scenes give those two frames.
    double phase = 0.0;
    const Played first = play(saver.file(), 0), middle = play(saver.file(), 24);
    REQUIRE(first.ok);
    CHECK(first.frames == 48);
    REQUIRE(first.frame.width == 320);
    REQUIRE(middle.frame.width == 320);
    const uc::Image wantFirst = filming.picture(module, VideoSaver::frameScene(module, request, uc::Journey(), 0, phase), 320, 180, 1);
    CHECK(brightnessApart(first.frame, wantFirst) < 4.0);
    // The picture moved: the two frames differ far more than a frame differs from itself.
    CHECK(brightnessApart(first.frame, middle.frame) > brightnessApart(first.frame, wantFirst) * 1.5);
}
