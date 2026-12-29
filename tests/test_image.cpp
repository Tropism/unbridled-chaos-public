#include "core/Image.h"
#include "core/Paths.h"
#include "kit/Palette.h"

#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <vector>

namespace {

// A picture with something different in every pixel and channel.
uc::Image pattern(int width, int height) {
    uc::Image image;
    image.width = width;
    image.height = height;
    image.rgba.resize(static_cast<size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            uint8_t* p = &image.rgba[(static_cast<size_t>(y) * width + x) * 4];
            p[0] = static_cast<uint8_t>(x * 7 + y);
            p[1] = static_cast<uint8_t>(y * 5 + 3);
            p[2] = static_cast<uint8_t>(x ^ y);
            p[3] = 255;
        }
    }
    return image;
}

}  // namespace

TEST_CASE("png: a saved picture loads back identical") {
    // 300 rows of 5000 pixels is more than one band of the writer, so the seams between bands are covered.
    const std::pair<int, int> sizes[] = {{3, 2}, {257, 131}, {5000, 300}};
    for (const auto& size : sizes) {
        CAPTURE(size.first);
        const uc::Image image = pattern(size.first, size.second);
        const std::filesystem::path file = uc::programFolder() / "test-output" / "round-trip.png";
        REQUIRE(uc::savePng(file, image));
        uc::Image back;
        REQUIRE(uc::loadPng(file, back));
        CHECK(back.width == image.width);
        CHECK(back.height == image.height);
        CHECK(back.rgba == image.rgba);
    }
}

TEST_CASE("png: an empty or mis-sized picture is not written, and a missing file does not load") {
    uc::Image empty;
    CHECK_FALSE(uc::savePng(uc::programFolder() / "test-output" / "empty.png", empty));
    uc::Image wrong = pattern(4, 4);
    wrong.rgba.pop_back();
    CHECK_FALSE(uc::savePng(uc::programFolder() / "test-output" / "wrong.png", wrong));
    uc::Image loaded;
    CHECK_FALSE(uc::loadPng(uc::programFolder() / "test-output" / "no-such-file.png", loaded));
}

TEST_CASE("picture comparison: identical, slightly different, and different sizes") {
    const uc::Image a = pattern(64, 48);
    uc::Image b = a;
    uc::ImageDifference same = uc::compare(a, b);
    CHECK(same.sameSize);
    CHECK(same.mean == 0.0);
    CHECK(same.worst == 0);

    b.rgba[0] = static_cast<uint8_t>(b.rgba[0] + 30);  // one channel of one pixel
    b.rgba[3] = 0;                                     // alpha does not count
    uc::ImageDifference one = uc::compare(a, b);
    CHECK(one.worst == 30);
    CHECK(one.mean == doctest::Approx(30.0 / (64 * 48 * 3)));

    CHECK_FALSE(uc::compare(a, pattern(64, 47)).sameSize);
    CHECK_FALSE(uc::compare(a, pattern(48, 64)).sameSize);  // the same number of pixels, a different shape
}

TEST_CASE("palette: the colour stops are hit exactly, the loop joins up, and nothing between jumps") {
    const uc::Palette& palette = uc::defaultPalette();
    const int width = 1000;
    const std::vector<uint8_t> row = palette.row(width);
    REQUIRE(row.size() == static_cast<size_t>(width) * 4);

    auto channel = [&](int x, int c) { return static_cast<int>(row[static_cast<size_t>(((x % width) + width) % width) * 4 + c]); };
    for (const auto& stop : palette.stops) {
        const int x = static_cast<int>(stop.at * width);  // the pixel that starts at this stop
        CAPTURE(stop.at);
        CHECK(std::abs(channel(x, 0) - stop.red) <= 3);
        CHECK(std::abs(channel(x, 1) - stop.green) <= 3);
        CHECK(std::abs(channel(x, 2) - stop.blue) <= 3);
    }
    for (int x = 0; x < width; ++x) {  // including from the last pixel round to the first
        CAPTURE(x);
        for (int c = 0; c < 3; ++c) CHECK(std::abs(channel(x + 1, c) - channel(x, c)) <= 4);
        CHECK(channel(x, 3) == 255);
    }
}

TEST_CASE("palette: degenerate palettes still give a row") {
    uc::Palette none;
    CHECK(none.row(8).size() == 32);
    CHECK(none.row(0).empty());
    uc::Palette one{"one", {{0.5, 10, 20, 30}}};
    const std::vector<uint8_t> row = one.row(4);
    for (int x = 0; x < 4; ++x) {
        CHECK(row[static_cast<size_t>(x) * 4 + 0] == 10);
        CHECK(row[static_cast<size_t>(x) * 4 + 1] == 20);
        CHECK(row[static_cast<size_t>(x) * 4 + 2] == 30);
    }
}

TEST_CASE("palette: between two stops each colour moves one way only, never past the stops' own values") {
    // Stops chosen so that a careless smooth curve would swing past them: a long flat run, then a jump.
    const uc::Palette palette{"steps", {{0.0, 10, 200, 0}, {0.1, 10, 200, 255}, {0.5, 250, 20, 255}, {0.55, 250, 20, 0}}};
    const int width = 2000;
    const std::vector<uint8_t> row = palette.row(width);
    const int n = static_cast<int>(palette.stops.size());
    for (int i = 0; i < n; ++i) {
        const auto& from = palette.stops[static_cast<size_t>(i)];
        const auto& to = palette.stops[static_cast<size_t>((i + 1) % n)];
        const int first = static_cast<int>(from.at * width);
        const int last = static_cast<int>((i + 1 < n ? to.at : 1.0) * width) - 1;  // the last pair runs to the end of the row
        const int ends[3][2] = {{from.red, to.red}, {from.green, to.green}, {from.blue, to.blue}};
        for (int c = 0; c < 3; ++c) {
            const int low = std::min(ends[c][0], ends[c][1]), high = std::max(ends[c][0], ends[c][1]);
            const int direction = ends[c][1] > ends[c][0] ? 1 : ends[c][1] < ends[c][0] ? -1 : 0;
            for (int x = first; x <= last; ++x) {
                const int value = row[static_cast<size_t>(x) * 4 + c];
                CAPTURE(i);
                CAPTURE(c);
                CAPTURE(x);
                REQUIRE(value >= low);
                REQUIRE(value <= high);
                if (x > first) REQUIRE((value - row[static_cast<size_t>(x - 1) * 4 + c]) * direction >= 0);
            }
        }
    }
}

TEST_CASE("palette: the default palette has no crease at its stops") {
    // The step from one pixel to the next should change gradually across a stop, not jump.
    const uc::Palette& palette = uc::defaultPalette();
    const int width = 4000;
    const std::vector<uint8_t> row = palette.row(width);
    auto value = [&](int x, int c) { return static_cast<int>(row[static_cast<size_t>(((x % width) + width) % width) * 4 + c]); };
    for (const auto& stop : palette.stops) {
        const int x = static_cast<int>(stop.at * width);
        for (int c = 0; c < 3; ++c) {
            // Slopes over the 40 pixels either side of the stop, in colour levels per pixel.
            const double before = (value(x, c) - value(x - 40, c)) / 40.0, after = (value(x + 40, c) - value(x, c)) / 40.0;
            CAPTURE(stop.at);
            CAPTURE(c);
            CHECK(std::fabs(after - before) < 0.12);
        }
    }
}

TEST_CASE("palettes: every built-in palette has a name of its own and stops in order") {
    const std::vector<uc::Palette>& all = uc::palettes();
    REQUIRE(all.size() >= 8);
    CHECK(&uc::defaultPalette() == &all.front());
    for (size_t i = 0; i < all.size(); ++i) {
        CAPTURE(all[i].name);
        CHECK_FALSE(all[i].name.empty());
        CHECK(&uc::findPalette(all[i].name) == &all[i]);
        for (size_t j = 0; j < i; ++j) CHECK(all[j].name != all[i].name);
        REQUIRE(all[i].stops.size() >= 2);
        CHECK(all[i].stops.front().at >= 0.0);
        CHECK(all[i].stops.back().at < 1.0);
        for (size_t s = 1; s < all[i].stops.size(); ++s) CHECK(all[i].stops[s].at > all[i].stops[s - 1].at);
        CHECK(all[i].row(64).size() == 64 * 4);
    }
    CHECK(&uc::findPalette("no such palette") == &uc::defaultPalette());
    CHECK(&uc::findPalette("") == &uc::defaultPalette());
}

TEST_CASE("thumbnail: the middle of the picture, shrunk by averaging") {
    // A wide picture: left third red, middle third green, right third blue, 90 x 30.
    uc::Image wide;
    wide.width = 90;
    wide.height = 30;
    wide.rgba.assign(90 * 30 * 4, 255);
    for (int y = 0; y < 30; ++y)
        for (int x = 0; x < 90; ++x) {
            uint8_t* p = &wide.rgba[(static_cast<size_t>(y) * 90 + x) * 4];
            p[0] = x < 30 ? 255 : 0;
            p[1] = x >= 30 && x < 60 ? 255 : 0;
            p[2] = x >= 60 ? 255 : 0;
        }
    // A square thumbnail takes the middle 30 x 30, which is all green.
    const uc::Image square = uc::thumbnail(wide, 4, 4);
    REQUIRE(square.width == 4);
    REQUIRE(square.height == 4);
    for (size_t i = 0; i < square.rgba.size(); i += 4) {
        CHECK(square.rgba[i] == 0);
        CHECK(square.rgba[i + 1] == 255);
        CHECK(square.rgba[i + 2] == 0);
        CHECK(square.rgba[i + 3] == 255);
    }
    // At the picture's own shape nothing is cut off: three pixels, one of each colour.
    const uc::Image strip = uc::thumbnail(wide, 3, 1);
    REQUIRE(strip.rgba.size() == 12);
    CHECK(strip.rgba[0] == 255);
    CHECK(strip.rgba[5] == 255);
    CHECK(strip.rgba[10] == 255);
    // Two pixels, twice as wide as tall: the middle 60 x 30, so each is half green and half red or blue.
    const uc::Image two = uc::thumbnail(wide, 2, 1);
    REQUIRE(two.rgba.size() == 8);
    CHECK(two.rgba[0] == 128);
    CHECK(two.rgba[1] == 128);
    CHECK(two.rgba[2] == 0);
    CHECK(two.rgba[4] == 0);
    CHECK(two.rgba[5] == 128);
    CHECK(two.rgba[6] == 128);

    // Checkerboard detail averages to grey, not to speckle.
    uc::Image checks;
    checks.width = checks.height = 64;
    checks.rgba.assign(64 * 64 * 4, 255);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            for (int c = 0; c < 3; ++c) checks.rgba[(static_cast<size_t>(y) * 64 + x) * 4 + c] = (x + y) % 2 ? 255 : 0;
    const uc::Image grey = uc::thumbnail(checks, 8, 8);
    for (size_t i = 0; i < grey.rgba.size(); i += 4) CHECK(grey.rgba[i] == 128);

    CHECK(uc::thumbnail(uc::Image{}, 8, 8).rgba.empty());
    CHECK(uc::thumbnail(wide, 0, 8).rgba.empty());
}
