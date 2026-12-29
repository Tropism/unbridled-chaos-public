#include "Bookmarks.h"

#include "core/Paths.h"
#include "kit/Module.h"

#include "doctest.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

// An empty folder of its own for each test.
fs::path freshFolder(const char* name) {
    const fs::path folder = uc::programFolder() / "test-output" / "bookmarks" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    return folder;
}

uc::Scene sceneAt(double x, double height) {
    uc::Scene scene;
    scene.module = "mandelbrot";
    scene.view = {x, 0.125, height};
    scene.params["iterations"] = 1234.0;
    scene.colour.palette = "Ember";
    scene.colour.offset = 0.25;
    scene.colour.stretch = 2.0;
    scene.colour.smoothness = 0.5;
    scene.colour.cycle = -0.125;
    return scene;
}

uc::Image picture(int width, int height, uint8_t red) {
    uc::Image image;
    image.width = width;
    image.height = height;
    image.rgba.assign(static_cast<size_t>(width) * height * 4, 255);
    for (size_t i = 0; i < image.rgba.size(); i += 4) image.rgba[i] = red;
    return image;
}

}  // namespace

TEST_CASE("bookmarks: a bookmark is saved with its scene, colours and picture, and is there after a restart") {
    const fs::path folder = freshFolder("round-trip");
    std::string error;
    {
        BookmarkStore store(folder, BookmarkStore::Order::NewestFirst, false);
        store.reload();  // the folder does not exist yet: that is not an error
        CHECK(store.all().empty());
        const Bookmark* made = store.add("  Seahorse \n valley  ", sceneAt(-0.75, 1e-9), picture(32, 18, 200), error);
        REQUIRE(made != nullptr);
        CHECK(made->name == "Seahorse   valley");  // tidied: no line breaks, no spaces at the ends
        CHECK(fs::exists(made->thumbnail));
    }
    BookmarkStore again(folder, BookmarkStore::Order::NewestFirst, false);
    again.reload();
    REQUIRE(again.all().size() == 1);
    const Bookmark& back = again.all().front();
    CHECK(back.name == "Seahorse   valley");
    CHECK(back.scene == sceneAt(-0.75, 1e-9));  // to the last digit, colours included
    uc::Image thumbnail;
    REQUIRE(uc::loadPng(back.thumbnail, thumbnail));
    CHECK(thumbnail.width == 32);
    CHECK(thumbnail.rgba[0] == 200);

    // The file is an ordinary scene file too, so it can be opened with --scene or drawn with --render.
    uc::Scene plain;
    REQUIRE(uc::loadScene(folder / (back.id + ".json"), plain, error));
    CHECK(plain == back.scene);
}

TEST_CASE("bookmarks: the user's are listed newest first, and get names nobody has used") {
    BookmarkStore store(freshFolder("order"), BookmarkStore::Order::NewestFirst, false);
    std::string error;
    CHECK(store.freshName() == "View 1");
    REQUIRE(store.add("", sceneAt(1.0, 1.0), uc::Image{}, error));
    REQUIRE(store.add("", sceneAt(2.0, 1.0), uc::Image{}, error));  // made in the same instant: still its own id
    REQUIRE(store.add("View 4", sceneAt(3.0, 1.0), uc::Image{}, error));
    REQUIRE(store.all().size() == 3);
    CHECK(store.all()[0].name == "View 4");
    CHECK(store.all()[1].name == "View 2");
    CHECK(store.all()[2].name == "View 1");
    CHECK(store.all()[0].id != store.all()[1].id);
    CHECK(store.all()[1].id != store.all()[2].id);
    CHECK(store.freshName() == "View 3");
    CHECK_FALSE(fs::exists(store.all()[0].thumbnail));  // no picture was given, so none was written

    // The order survives a reload.
    const std::string newest = store.all()[0].id, oldest = store.all()[2].id;
    store.reload();
    REQUIRE(store.all().size() == 3);
    CHECK(store.all()[0].id == newest);
    CHECK(store.all()[2].id == oldest);
}

TEST_CASE("bookmarks: renaming and deleting") {
    const fs::path folder = freshFolder("edit");
    BookmarkStore store(folder, BookmarkStore::Order::NewestFirst, false);
    std::string error;
    const Bookmark* made = store.add("First", sceneAt(1.0, 1.0), picture(8, 8, 9), error);
    REQUIRE(made != nullptr);
    const std::string id = made->id;
    const fs::path thumbnail = made->thumbnail;
    const int before = store.version();

    CHECK(store.rename(id, "  Second  ", error));
    CHECK(store.find(id)->name == "Second");
    CHECK(store.version() > before);  // whoever shows the list knows to look again
    CHECK_FALSE(store.rename(id, "   ", error));
    CHECK(error == "a bookmark needs a name");
    CHECK(store.find(id)->name == "Second");
    CHECK_FALSE(store.rename("no-such", "x", error));

    store.reload();
    REQUIRE(store.find(id) != nullptr);
    CHECK(store.find(id)->name == "Second");  // the new name was written to the file
    CHECK(store.find(id)->scene == sceneAt(1.0, 1.0));

    CHECK_FALSE(store.remove("no-such", false, error));
    CHECK(store.remove(id, false, error));
    CHECK(store.all().empty());
    CHECK_FALSE(fs::exists(folder / (id + ".json")));
    CHECK_FALSE(fs::exists(thumbnail));
    store.reload();
    CHECK(store.all().empty());
}

TEST_CASE("bookmarks: built-in places are read in file-name order and cannot be changed") {
    const fs::path folder = freshFolder("places");
    {
        BookmarkStore writer(folder, BookmarkStore::Order::NewestFirst, false);
        std::string error;
        REQUIRE(writer.add("One", sceneAt(1.0, 1.0), uc::Image{}, error));
    }
    // Files as they would sit in a module's folder: named for their order, one of them broken.
    const fs::path made = *fs::directory_iterator(folder);
    fs::copy_file(made, folder / "02-second.json");
    fs::rename(made, folder / "01-first.json");
    std::ofstream(folder / "03-broken.json") << "{ not json";
    std::ofstream(folder / "notes.txt") << "not a bookmark";

    BookmarkStore places(folder, BookmarkStore::Order::ByFileName, true);
    places.reload();
    REQUIRE(places.all().size() == 2);  // the broken file and the text file are skipped
    CHECK(places.all()[0].id == "01-first");
    CHECK(places.all()[1].id == "02-second");

    std::string error;
    CHECK(places.add("x", sceneAt(1.0, 1.0), uc::Image{}, error) == nullptr);
    CHECK_FALSE(places.rename("01-first", "x", error));
    CHECK_FALSE(places.remove("01-first", false, error));
    CHECK(fs::exists(folder / "01-first.json"));
}

TEST_CASE("bookmarks: a file with no name is called after its file; long names are cut at a whole character") {
    const fs::path folder = freshFolder("names");
    fs::create_directories(folder);
    std::ofstream(folder / "plain-scene.json") << R"({ "module": "mandelbrot", "view": { "x": 0, "y": 0, "height": 2 } })";
    BookmarkStore store(folder, BookmarkStore::Order::ByFileName, true);
    store.reload();
    REQUIRE(store.all().size() == 1);
    CHECK(store.all()[0].name == "plain-scene");

    CHECK(BookmarkStore::tidyName("") == "");
    CHECK(BookmarkStore::tidyName(" \t\n ") == "");
    CHECK(BookmarkStore::tidyName(std::string(100, 'a')).size() == 60);
    // 70 e-acutes, two bytes each: 60 characters are kept, which is 120 bytes, none cut in half.
    std::string accented;
    for (int i = 0; i < 70; ++i) accented += "\xC3\xA9";
    CHECK(BookmarkStore::tidyName(accented).size() == 120);
}

TEST_CASE("places to visit: every one a module ships opens, belongs to that module, and has its picture") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    const fs::path root = uc::shaderRoot();
    REQUIRE_FALSE(root.empty());
    size_t found = 0;
    for (const auto& module : registry.modules()) {
        CAPTURE(module->info().id);
        const fs::path folder = root / "modules" / module->info().id / "places";
        std::error_code ec;
        if (!fs::exists(folder, ec)) continue;
        size_t files = 0;
        for (const auto& entry : fs::directory_iterator(folder))
            if (entry.path().extension() == ".json") ++files;
        BookmarkStore places(folder, BookmarkStore::Order::ByFileName, true);
        places.reload();
        CHECK(places.all().size() == files);  // none was skipped as unreadable
        for (const Bookmark& place : places.all()) {
            CAPTURE(place.id);
            CHECK(place.scene.module == module->info().id);
            CHECK_FALSE(place.name.empty());
            CHECK(place.name != place.id);                                                          // it was given a name of its own
            CHECK(uc::findPalette(place.scene.colour.palette).name == place.scene.colour.palette);  // its palette exists
            for (const uc::ParamSpec& spec : module->params()) {
                CAPTURE(spec.id);
                CHECK(uc::clamped(spec, place.scene.param(spec.id, spec.start)) == place.scene.param(spec.id, spec.start));
            }
            uc::Image picture;
            REQUIRE(uc::loadPng(place.thumbnail, picture));
            CHECK(picture.width == 320);
            CHECK(picture.height == 180);
            ++found;
        }
    }
    CHECK(found >= 6);  // the Mandelbrot set's own
}

TEST_CASE("bookmarks: awkward names and folders survive the trip to disk and back") {
    // A folder and a name with accents, quotes, a backslash and characters outside the basic plane.
    const fs::path folder = freshFolder("awkward") / fs::u8path("caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC");
    const std::string name = "The \"needle\" at C:\\zoom \xE2\x80\x94 caf\xC3\xA9 \xF0\x9F\x8C\x80";
    std::string error;
    {
        BookmarkStore store(folder, BookmarkStore::Order::NewestFirst, false);
        const Bookmark* made = store.add(name, sceneAt(0.5, 2.0), picture(8, 8, 77), error);
        REQUIRE(made != nullptr);
        CHECK(made->name == name);
    }
    BookmarkStore again(folder, BookmarkStore::Order::NewestFirst, false);
    again.reload();
    REQUIRE(again.all().size() == 1);
    CHECK(again.all()[0].name == name);
    CHECK(again.all()[0].scene == sceneAt(0.5, 2.0));
    uc::Image thumbnail;
    CHECK(uc::loadPng(again.all()[0].thumbnail, thumbnail));
}

TEST_CASE("bookmarks: one whose file has already gone can still be taken off the list") {
    const fs::path folder = freshFolder("gone");
    BookmarkStore store(folder, BookmarkStore::Order::NewestFirst, false);
    std::string error;
    const Bookmark* made = store.add("Here", sceneAt(1.0, 1.0), picture(8, 8, 9), error);
    REQUIRE(made != nullptr);
    const std::string id = made->id;
    fs::remove(folder / (id + ".json"));  // as if deleted in Explorer while the app ran
    CHECK(store.remove(id, false, error));
    CHECK(store.all().empty());
    CHECK_FALSE(fs::exists(folder / (id + ".png")));
}

TEST_CASE("bookmarks: a file far too big to be a bookmark is skipped unread") {
    const fs::path folder = freshFolder("huge");
    fs::create_directories(folder);
    {
        std::ofstream big(folder / "big.json", std::ios::binary);
        const std::string block(64 * 1024, ' ');
        for (int i = 0; i < 20; ++i) big << block;                                        // 1.25 MB of spaces...
        big << R"({ "module": "mandelbrot", "view": { "x": 0, "y": 0, "height": 2 } })";  // ...then a perfectly good scene
    }
    BookmarkStore store(folder, BookmarkStore::Order::ByFileName, true);
    store.reload();
    CHECK(store.all().empty());
}
