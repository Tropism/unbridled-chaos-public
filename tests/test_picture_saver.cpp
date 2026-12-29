// Saving a wallpaper or a poster: the sizes offered, the view that is saved, and the files that result.
#include "FieldCheck.h"
#include "PictureSaver.h"

#include "core/Image.h"
#include "core/Text.h"
#include "kit/Scene.h"

#include <filesystem>
#include <fstream>
#include <set>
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

struct Saving {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    Saving() {
        uc::registerAllModules(registry);
        module = registry.find("mandelbrot");
        REQUIRE(module != nullptr);
    }
    PictureSaver::Request request(const fs::path& folder, int width, int height, int samples) const {
        PictureSaver::Request r;
        r.scene = module->defaultScene();
        r.scene.view = {-0.7453, 0.1127, 0.0065};
        r.scene.colour.palette = "Ember";
        r.width = width;
        r.height = height;
        r.samples = samples;
        r.folder = folder;
        r.what = "Poster";
        return r;
    }
    void finish(PictureSaver& saver) {
        for (int i = 0; i < 100000 && saver.working(); ++i) saver.step(context, 0.005);
    }
};

size_t filesIn(const fs::path& folder) {
    size_t count = 0;
    for (const auto& entry : fs::directory_iterator(folder)) count += entry.is_regular_file() ? 1 : 0;
    return count;
}

}  // namespace

TEST_CASE("picture saver: Windows says where pictures are kept") {
    const fs::path pictures = uc::picturesFolder();
    REQUIRE(!pictures.empty());
    CHECK(pictures.is_absolute());
    CHECK(fs::is_directory(pictures));
}

TEST_CASE("picture saver: what an interrupted save left behind is cleared away, and nothing else") {
    const fs::path folder = freshFolder("leftovers");
    const auto make = [&](const char* name) {
        const fs::path file = folder / name;
        std::ofstream(file) << "x";
        return file;
    };
    const fs::path part = make("Unbridled Chaos 2026-12-27 05-04-22 2560x1440.png.part");
    const fs::path again = make("Unbridled Chaos 2026-12-27 05-04-22 2560x1440 (2).png.part");
    const fs::path picture = make("Unbridled Chaos 2026-12-27 05-04-22 2560x1440.png");
    const fs::path scene = make("Unbridled Chaos 2026-12-27 05-04-22 2560x1440.json");
    const fs::path other = make("holiday.png.part");
    const fs::path bare = make("Unbridled Chaos .png.part");
    fs::create_directories(folder / "Unbridled Chaos folder.png.part");

    CHECK(removeLeftovers(folder) == 2);
    CHECK_FALSE(fs::exists(part));
    CHECK_FALSE(fs::exists(again));
    CHECK(fs::exists(picture));
    CHECK(fs::exists(scene));
    CHECK(fs::exists(other));
    CHECK(fs::exists(bare));
    CHECK(fs::is_directory(folder / "Unbridled Chaos folder.png.part"));
    CHECK(removeLeftovers(folder) == 0);
    CHECK(removeLeftovers(folder / "no such folder") == 0);
}

TEST_CASE("picture saver: the poster sizes offered") {
    const std::vector<PosterSize>& sizes = posterSizes();
    REQUIRE(sizes.size() >= 8);
    std::set<std::string> names;
    for (const PosterSize& size : sizes) {
        CAPTURE(size.name);
        CHECK(names.insert(size.name).second);
        CHECK(size.width >= size.height);  // lying down; the panel stands it up
        CHECK(size.height >= 2000);
        CHECK(size.width <= kLongestPosterSide);
    }
    auto find = [&](const char* name) {
        for (const PosterSize& size : sizes)
            if (size.name == name) return size;
        FAIL("no size called " << name);
        return PosterSize{};
    };
    // The usual figures for 300 dots an inch.
    CHECK(find("A4 paper").width == 3508);
    CHECK(find("A4 paper").height == 2480);
    CHECK(find("A2 paper").width == 7016);
    CHECK(find("A2 paper").height == 4961);
    CHECK(find("Letter paper").width == 3300);
    CHECK(find("Letter paper").height == 2550);
    CHECK(find("36 x 24 inch poster").width == 10800);
    CHECK(find("Letter paper").note == "11 x 8.5 inches at 300 dots an inch");
    CHECK(find("A3 paper").note == "420 x 297 mm at 300 dots an inch");
}

TEST_CASE("picture saver: the saved picture shows everything the window shows") {
    const uc::View2D window{-0.5, 0.25, 2.0};
    SUBCASE("the same shape: the same view exactly") {
        CHECK(viewForPicture(window, 1600, 900, 2560, 1440) == window);
        CHECK(viewForPicture(window, 2560, 1440, 2560, 1440) == window);
        CHECK(viewForPicture(window, 1600, 900, 7680, 4320) == window);
    }
    SUBCASE("a wider picture keeps the height and shows more at the sides") {
        const uc::View2D view = viewForPicture(window, 1000, 1000, 3000, 1000);
        CHECK(view == window);
    }
    SUBCASE("a narrower picture keeps the width and shows more above and below") {
        const uc::View2D view = viewForPicture(window, 1600, 900, 2480, 3508);  // A4 standing up
        CHECK(view.x == window.x);
        CHECK(view.y == window.y);
        const double windowWidth = window.height * 1600.0 / 900.0;
        CHECK(view.height * 2480.0 / 3508.0 == doctest::Approx(windowWidth));
        CHECK(view.height > window.height);
    }
    SUBCASE("sizes that make no sense leave the view alone") {
        CHECK(viewForPicture(window, 0, 900, 100, 100) == window);
        CHECK(viewForPicture(window, 1600, 900, 100, 0) == window);
    }
}

TEST_CASE("picture saver: megapixels in words") {
    CHECK(megapixels(2560, 1440) == "3.7 megapixels");
    CHECK(megapixels(7016, 4961) == "35 megapixels");
    CHECK(megapixels(30000, 20000) == "600 megapixels");
}

TEST_CASE("picture saver: file names say when and how big, and never repeat") {
    const fs::path folder = freshFolder("picture-names");
    const fs::path first = pictureFile(folder, 2560, 1440);
    const std::string name = uc::pathUtf8(first.filename());
    CHECK(name.rfind("Unbridled Chaos 20", 0) == 0);
    CHECK(name.find(" 2560x1440") != std::string::npos);
    CHECK(first.extension() == ".png");
    CHECK(first.parent_path() == folder);
    // Taken, whether finished or still being written: the next one gets another name.
    uc::Image dot;
    dot.width = dot.height = 1;
    dot.rgba = {1, 2, 3, 255};
    std::set<fs::path> seen;
    for (int i = 0; i < 4; ++i) {
        const fs::path file = pictureFile(folder, 2560, 1440);
        CHECK(seen.insert(file).second);
        if (i % 2 == 0) {
            REQUIRE(uc::savePng(file, dot));
        } else {
            fs::path part = file;
            part += ".part";
            REQUIRE(uc::savePng(part, dot));
        }
    }
}

TEST_CASE("picture saver: a picture and its scene end up in the folder") {
    Saving s;
    const fs::path folder = freshFolder("picture-saved");
    PictureSaver saver;
    CHECK(saver.state() == PictureSaver::State::Idle);
    const PictureSaver::Request request = s.request(folder, 420, 300, 2);
    REQUIRE(saver.start(*s.module, request));
    CHECK(saver.working());
    CHECK(saver.remaining() < 0.0);  // too soon to guess
    CHECK_FALSE(fs::exists(saver.file()));
    s.finish(saver);
    CHECK(saver.error() == "");
    REQUIRE(saver.state() == PictureSaver::State::Done);
    CHECK(saver.progress() == 1.0);
    CHECK(saver.elapsed() > 0.0);

    // The picture, at the size asked for.
    uc::Image saved;
    REQUIRE(uc::loadPng(saver.file(), saved));
    CHECK(saved.width == 420);
    CHECK(saved.height == 300);
    // The scene beside it, which opens as the scene that was saved.
    fs::path sceneFile = saver.file();
    sceneFile.replace_extension(".json");
    uc::Scene back;
    std::string error;
    REQUIRE(uc::loadScene(sceneFile, back, error));
    CHECK(back == request.scene);
    // Nothing else: no part-written file left over.
    CHECK(filesIn(folder) == 2);

    // It is the picture the scene gives: the same thing drawn again matches.
    PictureSaver again;
    REQUIRE(again.start(*s.module, request));
    s.finish(again);
    REQUIRE(again.state() == PictureSaver::State::Done);
    CHECK(again.file() != saver.file());
    uc::Image second;
    REQUIRE(uc::loadPng(again.file(), second));
    CHECK(uc::compare(saved, second).worst == 0);
    // And it is in the scene's colours (Ember is red and black; the default palette is blue).
    double red = 0.0, blue = 0.0;
    for (size_t i = 0; i < saved.rgba.size(); i += 4) {
        red += saved.rgba[i];
        blue += saved.rgba[i + 2];
    }
    CHECK(red > blue * 1.5);

    saver.dismiss();
    CHECK(saver.state() == PictureSaver::State::Idle);
}

TEST_CASE("picture saver: cancelling leaves nothing behind") {
    Saving s;
    const fs::path folder = freshFolder("picture-cancelled");
    PictureSaver saver;
    REQUIRE(saver.start(*s.module, s.request(folder, 3000, 2000, 2)));
    for (int i = 0; i < 3; ++i) saver.step(s.context, 0.002);
    REQUIRE(saver.working());
    CHECK(filesIn(folder) == 1);  // the part-written picture
    saver.cancel();
    CHECK(saver.state() == PictureSaver::State::Idle);
    CHECK(filesIn(folder) == 0);
    saver.step(s.context, 0.002);
    CHECK(filesIn(folder) == 0);
    // Starting another while one is under way drops the first.
    REQUIRE(saver.start(*s.module, s.request(folder, 3000, 2000, 2)));
    REQUIRE(saver.start(*s.module, s.request(folder, 200, 100, 1)));
    s.finish(saver);
    CHECK(saver.state() == PictureSaver::State::Done);
    CHECK(filesIn(folder) == 2);
}

TEST_CASE("picture saver: sizes that cannot be made are refused with a reason") {
    Saving s;
    const fs::path folder = freshFolder("picture-refused");
    PictureSaver saver;
    CHECK_FALSE(saver.start(*s.module, s.request(folder, 0, 100, 1)));
    CHECK(saver.state() == PictureSaver::State::Failed);
    CHECK(saver.error() != "");
    CHECK_FALSE(saver.start(*s.module, s.request(folder, kLongestPosterSide + 1, 100, 1)));
    CHECK_FALSE(saver.start(*s.module, s.request(folder, 100, 100, 0)));
    CHECK_FALSE(saver.start(*s.module, s.request(folder, 100, 100, 9)));
    CHECK(filesIn(folder) == 0);
    saver.dismiss();
    CHECK(saver.state() == PictureSaver::State::Idle);
}
