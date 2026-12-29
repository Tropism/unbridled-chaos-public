// The palettes there are to choose from: built in, saved by the user, and not saved yet.
#include "PaletteShelf.h"

#include "core/Paths.h"

#include "doctest.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using Stop = uc::Palette::Stop;

namespace {

fs::path freshFolder(const char* name) {
    const fs::path folder = uc::programFolder() / "test-output" / "palettes" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    return folder;
}

const std::vector<Stop> kSunset{{0.0, 20, 10, 60}, {0.4, 250, 120, 40}, {0.7, 255, 240, 200}};

}  // namespace

TEST_CASE("palette shelf: the built-in palettes, in their order, when nothing has been saved") {
    PaletteShelf shelf(freshFolder("empty"));
    shelf.reload();  // the folder does not exist: that is not an error
    REQUIRE(shelf.all().size() == uc::palettes().size());
    for (size_t i = 0; i < shelf.all().size(); ++i) {
        CHECK(shelf.all()[i].name == uc::palettes()[i].name);
        CHECK(shelf.kindOf(i) == PaletteShelf::Kind::BuiltIn);
    }
    uc::ColourSettings colour;
    CHECK(shelf.indexOf(colour) == 0);  // no name: the first
    colour.palette = "One this version has not got";
    CHECK(shelf.indexOf(colour) == 0);
    // Stepping goes round and round, and leaves no stops behind.
    const int count = static_cast<int>(shelf.all().size());
    shelf.choose(-1, colour);
    CHECK(colour.palette == uc::palettes().back().name);
    CHECK(shelf.indexOf(colour) == count - 1);
    shelf.choose(count, colour);
    CHECK(colour.palette == uc::palettes().front().name);
    CHECK(colour.stops.empty());
}

TEST_CASE("palette shelf: a palette is saved by name, is there after a restart, and can be replaced and deleted") {
    const fs::path folder = freshFolder("save");
    std::string error;
    const size_t builtIn = uc::palettes().size();
    {
        PaletteShelf shelf(folder);
        shelf.reload();
        REQUIRE(shelf.save("  Sunset \n over water ", kSunset, error));
        REQUIRE(shelf.all().size() == builtIn + 1);
        CHECK(shelf.all()[builtIn].name == "Sunset   over water");
        CHECK(shelf.kindOf(builtIn) == PaletteShelf::Kind::Saved);
        CHECK(shelf.hasSaved("Sunset   over water"));
    }
    PaletteShelf shelf(folder);
    shelf.reload();
    REQUIRE(shelf.all().size() == builtIn + 1);
    CHECK(shelf.all()[builtIn].stops == kSunset);

    // Choosing it gives the scene its name and its stops, and the shelf knows them again.
    uc::ColourSettings colour;
    shelf.choose(static_cast<int>(builtIn), colour);
    CHECK(colour.palette == "Sunset   over water");
    CHECK(colour.stops == kSunset);
    CHECK(shelf.indexOf(colour) == static_cast<int>(builtIn));
    shelf.choose(static_cast<int>(builtIn) + 1, colour);  // one past the last: round to the first built-in one
    CHECK(colour.stops.empty());

    // Saved again under the same name, it is replaced, not added.
    std::vector<Stop> changed = kSunset;
    changed[1].blue = 200;
    REQUIRE(shelf.save("Sunset   over water", changed, error));
    REQUIRE(shelf.all().size() == builtIn + 1);
    CHECK(shelf.all()[builtIn].stops == changed);
    // A second one goes after it.
    REQUIRE(shelf.save("Another", kSunset, error));
    REQUIRE(shelf.all().size() == builtIn + 2);
    CHECK(shelf.all()[builtIn + 1].name == "Another");

    // What cannot be saved, and why.
    CHECK_FALSE(shelf.save("   ", kSunset, error));
    CHECK(error.find("name") != std::string::npos);
    CHECK_FALSE(shelf.save("Ember", kSunset, error));
    CHECK(error.find("built-in") != std::string::npos);
    CHECK_FALSE(shelf.save("Nothing in it", {}, error));
    CHECK(shelf.all().size() == builtIn + 2);

    CHECK(shelf.freshName() == "My palette 1");
    REQUIRE(shelf.save("My palette 1", kSunset, error));
    CHECK(shelf.freshName() == "My palette 2");

    REQUIRE(shelf.remove("Sunset   over water", false, error));
    CHECK_FALSE(shelf.hasSaved("Sunset   over water"));
    CHECK_FALSE(shelf.remove("Sunset   over water", false, error));
    PaletteShelf after(folder);
    after.reload();
    CHECK(after.all().size() == builtIn + 2);
    CHECK(after.hasSaved("Another"));
}

TEST_CASE("palette shelf: colours that are not saved keep a place of their own") {
    PaletteShelf shelf(freshFolder("unsaved"));
    shelf.reload();
    const size_t builtIn = uc::palettes().size();
    uc::ColourSettings colour;
    colour.palette = "My palette 1";
    colour.stops = kSunset;
    CHECK(shelf.indexOf(colour) == -1);
    shelf.notice(colour);
    REQUIRE(shelf.all().size() == builtIn + 1);
    CHECK(shelf.kindOf(builtIn) == PaletteShelf::Kind::Unsaved);
    CHECK(shelf.indexOf(colour) == static_cast<int>(builtIn));

    // Stepping on and coming back finds them again.
    uc::ColourSettings stepped = colour;
    shelf.choose(shelf.indexOf(stepped) + 1, stepped);
    CHECK(stepped.stops.empty());
    shelf.notice(stepped);  // a built-in palette on screen changes nothing on the shelf
    CHECK(shelf.all().size() == builtIn + 1);
    shelf.choose(shelf.indexOf(stepped) - 1, stepped);
    CHECK(stepped.stops == kSunset);
    CHECK(stepped.palette == "My palette 1");

    // Changed by hand, the new colours take the place of the ones they were made from.
    shelf.notice(colour);
    colour.stops[0].red = 99;
    shelf.notice(colour, true);
    CHECK(shelf.all().size() == builtIn + 1);
    CHECK(shelf.all()[builtIn].stops == colour.stops);
    // A new name for them is the same colours renamed.
    colour.palette = "Dusk over water";
    shelf.notice(colour, true);
    REQUIRE(shelf.all().size() == builtIn + 1);
    CHECK(shelf.all()[builtIn].name == "Dusk over water");
    colour.palette = "My palette 1";
    shelf.notice(colour, true);

    // Colours that arrive from elsewhere (a bookmark opened) do not push them out: both are kept.
    uc::ColourSettings arrived;
    arrived.palette = "From a bookmark";
    arrived.stops = kSunset;
    arrived.stops[1].green = 1;
    shelf.notice(arrived);
    REQUIRE(shelf.all().size() == builtIn + 2);
    CHECK(shelf.indexOf(colour) == static_cast<int>(builtIn));
    CHECK(shelf.indexOf(arrived) == static_cast<int>(builtIn) + 1);
    // Changed by hand back into a built-in palette (the editor's "Undo changes"), they leave no copy behind.
    shelf.notice(uc::ColourSettings{}, true);
    REQUIRE(shelf.all().size() == builtIn + 1);
    CHECK(shelf.indexOf(arrived) == -1);
    CHECK(shelf.indexOf(colour) == static_cast<int>(builtIn));
    shelf.notice(colour);

    // Saved, they are a saved palette and the place for unsaved colours is empty again.
    std::string error;
    REQUIRE(shelf.save("My palette 1", colour.stops, error));
    REQUIRE(shelf.all().size() == builtIn + 1);
    CHECK(shelf.kindOf(builtIn) == PaletteShelf::Kind::Saved);
    CHECK(shelf.indexOf(colour) == static_cast<int>(builtIn));

    // A saved palette changed on screen is unsaved colours under the same name, beside the saved ones.
    colour.stops[0].red = 7;
    shelf.notice(colour);
    REQUIRE(shelf.all().size() == builtIn + 2);
    CHECK(shelf.kindOf(builtIn + 1) == PaletteShelf::Kind::Unsaved);
    CHECK(shelf.indexOf(colour) == static_cast<int>(builtIn) + 1);
}

TEST_CASE("palette shelf: only the last few unsaved colours are kept") {
    PaletteShelf shelf(freshFolder("many"));
    shelf.reload();
    const size_t builtIn = uc::palettes().size();
    std::vector<uc::ColourSettings> made;
    for (size_t i = 0; i < PaletteShelf::kMostUnsaved + 2; ++i) {
        uc::ColourSettings colour;
        colour.palette = "Bookmark " + std::to_string(i);
        colour.stops = kSunset;
        colour.stops[0].blue = static_cast<uint8_t>(100 + i);
        shelf.notice(colour);
        made.push_back(colour);
    }
    CHECK(shelf.all().size() == builtIn + PaletteShelf::kMostUnsaved);
    CHECK(shelf.indexOf(made[0]) == -1);  // the oldest went first
    CHECK(shelf.indexOf(made[1]) == -1);
    CHECK(shelf.indexOf(made[2]) == static_cast<int>(builtIn));
    CHECK(shelf.indexOf(made.back()) == static_cast<int>(builtIn + PaletteShelf::kMostUnsaved) - 1);
}

TEST_CASE("palette shelf: files that are not palettes are passed over") {
    const fs::path folder = freshFolder("bad-files");
    fs::create_directories(folder);
    auto write = [&](const char* name, const char* text) { std::ofstream(folder / name, std::ios::binary) << text; };
    write("1-good.json", R"({ "name": "Good", "stops": ["0 #000000", "0.5 #ffffff"] })");
    write("2-not-json.json", "this is not JSON");
    write("3-no-stops.json", R"({ "name": "Empty", "stops": [] })");
    write("4-bad-stop.json", R"({ "name": "Bad", "stops": ["0 #000000", "half way, red"] })");
    write("5-no-name.json", R"({ "stops": ["0 #000000"] })");
    write("6-built-in-name.json", R"({ "name": "Ember", "stops": ["0 #000000"] })");
    write("7-same-name.json", R"({ "name": "Good", "stops": ["0 #ff0000"] })");
    write("notes.txt", "not a palette at all");
    PaletteShelf shelf(folder);
    shelf.reload();
    const size_t builtIn = uc::palettes().size();
    REQUIRE(shelf.all().size() == builtIn + 1);
    CHECK(shelf.all()[builtIn].name == "Good");
    CHECK(shelf.all()[builtIn].stops.size() == 2);  // the first file of that name
}
