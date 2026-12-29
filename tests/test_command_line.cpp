#include "core/CommandLine.h"

#include "doctest.h"

#include <string>

using uc::CommandLine;

namespace {

// The tests' text is plain ASCII; as a narrow string a failed check can print it.
std::string narrow(const std::wstring& text) {
    std::string out;
    for (wchar_t c : text) out.push_back(static_cast<char>(c));
    return out;
}

}  // namespace

TEST_CASE("command line: no arguments is fine") {
    CommandLine args({});
    CHECK_FALSE(args.flag(L"--fullscreen"));
    CHECK_FALSE(args.value(L"--log").has_value());
    CHECK(args.ok());
    CHECK(args.problem().empty());
}

TEST_CASE("command line: flags and values are taken in any order") {
    CommandLine args({L"--run-seconds", L"2.5", L"--fullscreen", L"--log", L"C:\\temp\\a.log"});
    CHECK(narrow(args.value(L"--log").value_or(L"")) == "C:\\temp\\a.log");
    CHECK(args.flag(L"--fullscreen"));
    CHECK(args.number(L"--run-seconds").value_or(0.0) == doctest::Approx(2.5));
    CHECK(args.ok());
}

TEST_CASE("command line: an option nobody asked for is reported") {
    CommandLine args({L"--fullscren"});
    CHECK_FALSE(args.flag(L"--fullscreen"));
    CHECK_FALSE(args.ok());
    CHECK(narrow(args.problem()) == "unknown argument: --fullscren");
    CHECK(args.unused().size() == 1);
}

TEST_CASE("command line: a value that is missing is a problem") {
    SUBCASE("at the end") {
        CommandLine args({L"--log"});
        CHECK_FALSE(args.value(L"--log").has_value());
        CHECK(narrow(args.problem()) == "--log needs a value");
    }
    SUBCASE("followed by another option") {
        CommandLine args({L"--log", L"--fullscreen"});
        CHECK_FALSE(args.value(L"--log").has_value());
        CHECK(args.flag(L"--fullscreen"));
        CHECK(narrow(args.problem()) == "--log needs a value");
    }
}

TEST_CASE("command line: numbers") {
    SUBCASE("negative numbers are values, not options") {
        CommandLine args({L"--x", L"-1.5"});
        CHECK(args.number(L"--x").value_or(0.0) == doctest::Approx(-1.5));
        CHECK(args.ok());
    }
    SUBCASE("trailing junk is rejected") {
        CommandLine args({L"--x", L"3abc"});
        CHECK_FALSE(args.number(L"--x").has_value());
        CHECK_FALSE(args.ok());
        CHECK(narrow(args.problem()) == "--x needs a number, not \"3abc\"");
    }
}

TEST_CASE("command line: \"inf\" and \"nan\" are not numbers") {
    for (const wchar_t* bad : {L"inf", L"-inf", L"nan", L"1e999"}) {
        CAPTURE(narrow(bad));
        CommandLine args({L"--x", bad});
        CHECK_FALSE(args.number(L"--x").has_value());
        CHECK_FALSE(args.ok());
    }
}

TEST_CASE("command line: repeated options") {
    SUBCASE("a flag given twice is still just on") {
        CommandLine args({L"--fullscreen", L"--fullscreen"});
        CHECK(args.flag(L"--fullscreen"));
        CHECK(args.ok());
    }
    SUBCASE("an option with a value given twice is reported as such") {
        CommandLine args({L"--log", L"a.log", L"--log", L"b.log"});
        CHECK(narrow(args.value(L"--log").value_or(L"")) == "a.log");
        CHECK_FALSE(args.ok());
        CHECK(narrow(args.problem()) == "given more than once: --log");
    }
}

TEST_CASE("command line: the caller can add a problem of its own") {
    CommandLine args({L"--run-seconds", L"-1"});
    CHECK(args.number(L"--run-seconds").value_or(0.0) == doctest::Approx(-1.0));
    CHECK(args.ok());
    args.fail(L"--run-seconds must be above 0");
    args.fail(L"a later problem");
    CHECK_FALSE(args.ok());
    CHECK(narrow(args.problem()) == "--run-seconds must be above 0");
}

TEST_CASE("command line: sizes") {
    SUBCASE("width x height") {
        CommandLine args({L"--size", L"1280x720"});
        auto size = args.size(L"--size");
        REQUIRE(size.has_value());
        CHECK(size->width == 1280);
        CHECK(size->height == 720);
        CHECK(args.ok());
    }
    SUBCASE("malformed sizes are rejected") {
        for (const wchar_t* bad : {L"1280", L"1280x", L"0x720", L"-5x5", L"1280x720px", L"axb"}) {
            CAPTURE(narrow(bad));
            CommandLine args({L"--size", bad});
            CHECK_FALSE(args.size(L"--size").has_value());
            CHECK_FALSE(args.ok());
        }
    }
}

TEST_CASE("command line: only the first problem is kept") {
    CommandLine args({L"--a", L"x", L"--b", L"y"});
    CHECK_FALSE(args.number(L"--a").has_value());
    CHECK_FALSE(args.number(L"--b").has_value());
    CHECK(narrow(args.problem()) == "--a needs a number, not \"x\"");
}
