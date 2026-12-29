#include "core/Log.h"

#include "Environment.h"
#include "doctest.h"

#include <process.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;

namespace {
std::string contents(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
}  // namespace

TEST_CASE("log: starting again keeps what the run before wrote, under another name") {
    // (A program that stopped for a fault is started again before anyone thinks of its log.)
    const fs::path folder = fs::temp_directory_path() / ("uc-log-test-" + std::to_string(_getpid()));
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder);
    const fs::path file = folder / "Some Program.log";
    CHECK(uc::log::previous(file) == folder / "Some Program.previous.log");

    REQUIRE(uc::log::init(file));
    CHECK(uc::log::file() == file);
    uc::log::info("the first run");
    uc::log::shutdown();
    CHECK_FALSE(fs::exists(uc::log::previous(file)));

    REQUIRE(uc::log::init(file));
    uc::log::info("the second run");
    uc::log::shutdown();
    CHECK(contents(file).find("the second run") != std::string::npos);
    CHECK(contents(file).find("the first run") == std::string::npos);
    CHECK(contents(uc::log::previous(file)).find("the first run") != std::string::npos);

    // A run that carries another's log on (after the graphics driver gave out) adds to it and moves nothing.
    REQUIRE(uc::log::init(file, true));
    uc::log::info("the second run, carried on");
    uc::log::shutdown();
    CHECK(contents(file).find("the second run") != std::string::npos);
    CHECK(contents(file).find("carried on") != std::string::npos);
    CHECK(contents(uc::log::previous(file)).find("the first run") != std::string::npos);

    // A third start: the one before is the second now.
    REQUIRE(uc::log::init(file));
    uc::log::shutdown();
    CHECK(contents(uc::log::previous(file)).find("carried on") != std::string::npos);

    // A place that cannot be written to: no log, and no file to show for one.
    CHECK_FALSE(uc::log::init(folder / "no such folder" / "x.log"));
    CHECK(uc::log::file().empty());
    uc::log::shutdown();
    fs::remove_all(folder, ec);
}

TEST_CASE("log: the user's own folder is not written down, however it is spelt") {
    // (A log is attached to a report anyone can read, and C:\\Users\\<name> is usually the person's name.)
    const fs::path folder = fs::temp_directory_path() / ("uc-log-test-home-" + std::to_string(_getpid()));
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder);
    const fs::path file = folder / "home.log";
    {
        Environment home(L"USERPROFILE", L"C:\\Users\\Ann Example\\");
        REQUIRE(uc::log::init(file));
        uc::log::info("bookmarks: 3 in C:\\Users\\Ann Example\\Documents\\Unbridled Chaos\\Bookmarks");
        uc::log::info("saved c:/users/ANN EXAMPLE/Pictures/a.png, then \"C:\\Users\\Ann Example\"");
        uc::log::info("another person's is left: C:\\Users\\Ann Examples\\x and C:\\Users\\Ann");
        uc::log::shutdown();
    }
    const std::string text = contents(file);
    CHECK(text.find("bookmarks: 3 in %USERPROFILE%\\Documents\\Unbridled Chaos\\Bookmarks") != std::string::npos);
    CHECK(text.find("saved %USERPROFILE%/Pictures/a.png, then \"%USERPROFILE%\"") != std::string::npos);
    CHECK(text.find("C:\\Users\\Ann Examples\\x and C:\\Users\\Ann") != std::string::npos);
    CHECK(text.find("Ann Example\\") == std::string::npos);
    CHECK(text.find("ANN EXAMPLE") == std::string::npos);
    // (Put right again for the tests after this one.)
    REQUIRE(uc::log::init(folder / "after.log"));
    uc::log::shutdown();
    fs::remove_all(folder, ec);
}
