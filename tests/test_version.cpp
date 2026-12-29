#include "core/Version.h"

#include "doctest.h"

#include <cctype>
#include <string>

TEST_CASE("version: the program is called a beta with a number, and reports go to a web address on GitHub") {
    const std::string version = UC_VERSION;
    REQUIRE(version.rfind("Beta-", 0) == 0);
    REQUIRE(version.size() > 5);
    for (size_t i = 5; i < version.size(); ++i) CHECK(std::isdigit(static_cast<unsigned char>(version[i])) != 0);
    // (It names the zip, so it must do as part of a file's name.)
    CHECK(version.find_first_of(" \\/:*?\"<>|") == std::string::npos);
    const std::string report = UC_REPORT_URL;
    CHECK(report.rfind("https://github.com/", 0) == 0);  // (opened in the browser: never anything but a web page)
    CHECK(report.find_first_of(" \"&|<>^") == std::string::npos);
}
