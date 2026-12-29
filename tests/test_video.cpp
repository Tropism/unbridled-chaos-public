#include "VideoCheck.h"

#include "Environment.h"
#include "core/Image.h"
#include "core/Paths.h"
#include "core/Video.h"

#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

fs::path scratch(const wchar_t* name) {
    const fs::path folder = uc::programFolder() / "test-scratch" / "video";
    std::error_code ec;
    fs::create_directories(folder, ec);
    return folder / name;
}

// A picture with smooth colour and fine detail both, that moves a little with `frame`.
uc::Image picture(int width, int height, int frame) {
    uc::Image image;
    image.width = width;
    image.height = height;
    image.rgba.resize(static_cast<size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            uint8_t* p = &image.rgba[(static_cast<size_t>(y) * width + x) * 4];
            const double u = (x + frame * 2.0) / width, v = static_cast<double>(y) / height;
            p[0] = static_cast<uint8_t>(127.5 + 127.5 * std::sin(u * 9.0));
            p[1] = static_cast<uint8_t>(127.5 + 127.5 * std::sin(v * 7.0 + u * 3.0));
            p[2] = static_cast<uint8_t>(127.5 + 127.5 * std::cos((u + v) * 5.0));
            p[3] = 255;
        }
    }
    return image;
}

}  // namespace

TEST_CASE("video: colours are turned into video's brightness and colour as the standard says") {
    // Four pixels of one colour: a block. (Grey has no colour: both colour numbers sit at 128.)
    const auto block = [](int r, int g, int b, uint8_t luma[4], uint8_t chroma[2]) {
        uint8_t rgba[16];
        for (int i = 0; i < 4; ++i) {
            rgba[i * 4] = static_cast<uint8_t>(r);
            rgba[i * 4 + 1] = static_cast<uint8_t>(g);
            rgba[i * 4 + 2] = static_cast<uint8_t>(b);
            rgba[i * 4 + 3] = 255;
        }
        uc::rgbaToVideo(rgba, 2, 2, luma, 2, chroma, 2);
    };
    uint8_t luma[4], chroma[2];
    block(0, 0, 0, luma, chroma);
    CHECK(luma[0] == 16);
    CHECK(chroma[0] == 128);
    CHECK(chroma[1] == 128);
    block(255, 255, 255, luma, chroma);
    CHECK(luma[3] == 235);
    CHECK(chroma[0] == 128);
    CHECK(chroma[1] == 128);
    block(128, 128, 128, luma, chroma);
    CHECK(luma[1] == 126);
    block(255, 0, 0, luma, chroma);
    CHECK(luma[0] == 63);     // 16 + 219 x 0.2126
    CHECK(chroma[0] == 102);  // 128 - 224 x 0.1146
    CHECK(chroma[1] == 240);  // 128 + 224 x 0.5
    block(0, 0, 255, luma, chroma);
    CHECK(luma[0] == 32);  // 16 + 219 x 0.0722
    CHECK(chroma[0] == 240);
    CHECK(chroma[1] == 118);  // 128 - 224 x 0.0458

    // One bright red pixel among three black ones keeps most of its colour. (A plain average of the
    // four would leave it a quarter: 156 where red is 240.)
    uint8_t rgba[16] = {255, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255};
    uc::rgbaToVideo(rgba, 2, 2, luma, 2, chroma, 2);
    CHECK(luma[0] == 63);
    CHECK(luma[1] == 16);
    CHECK(chroma[1] > 200);
}

TEST_CASE("video: a file written a frame at a time plays back as the same pictures") {
    if (!canSaveVideos()) return;
    const fs::path file = scratch(L"clip.mp4");
    fs::path part = file;
    part += L".part";
    std::error_code ec;
    fs::remove(file, ec);

    const int width = 640, height = 368, rate = 30, frames = 45;
    uc::VideoWriter writer;
    REQUIRE(writer.begin(file, width, height, rate));
    CHECK(writer.open());
    for (int i = 0; i < frames; ++i) REQUIRE(writer.write(picture(width, height, i).rgba.data()));
    CHECK(writer.framesWritten() == frames);
    // Until it is finished the file is not there under its own name.
    CHECK(!fs::exists(file));
    CHECK(fs::exists(part));
    REQUIRE(writer.finish());
    CHECK(!writer.open());
    CHECK(fs::exists(file));
    CHECK(!fs::exists(part));

    const int looked = 20;
    const Played played = play(file, looked);
    REQUIRE(played.ok);
    CHECK(played.width == width);
    CHECK(played.height == height);
    CHECK(played.frames == frames);
    // (Windows' encoder starts the clock one frame late, to leave room for frames it stores out of order.)
    CHECK(played.seconds >= 1.5 - 0.001);
    CHECK(played.seconds <= 1.5 + 1.0 / rate + 0.001);
    // The frame that comes back is the one that went in, near enough: video keeps colour at half
    // sharpness and squeezes the rest, but this picture is smooth and the file generous.
    REQUIRE(played.frame.width == width);
    const uc::ImageDifference same = uc::compare(played.frame, picture(width, height, looked));
    const uc::ImageDifference other = uc::compare(played.frame, picture(width, height, looked + 8));
    CHECK(same.mean < 3.0);
    CHECK(other.mean > same.mean * 4.0);  // and it is that frame, not another
    fs::remove(file, ec);
}

TEST_CASE("video: a video given up, or never finished, leaves no file") {
    if (!canSaveVideos()) return;
    const fs::path file = scratch(L"given-up.mp4");
    fs::path part = file;
    part += L".part";
    std::error_code ec;
    fs::remove(file, ec);
    {
        uc::VideoWriter writer;
        REQUIRE(writer.begin(file, 320, 240, 30));
        REQUIRE(writer.write(picture(320, 240, 0).rgba.data()));
        CHECK(fs::exists(part));
        writer.cancel();
        CHECK(!writer.open());
        CHECK(!fs::exists(part));
        CHECK(!fs::exists(file));
        // One with no frames cannot be finished.
        REQUIRE(writer.begin(file, 320, 240, 30));
        CHECK(!writer.finish());
        CHECK(!fs::exists(part));
        CHECK(!fs::exists(file));
        // And one that simply goes away is cleared up after.
        REQUIRE(writer.begin(file, 320, 240, 30));
        REQUIRE(writer.write(picture(320, 240, 0).rgba.data()));
    }
    CHECK(!fs::exists(part));
    CHECK(!fs::exists(file));
}

TEST_CASE("video: a Windows that cannot save videos is told so in plain words, and nothing is written") {
    // (The "N" editions of Windows come without Media Foundation. The program is linked to look
    // for it only when a video is begun, and asks first; UC_PRETEND makes this PC out to be one.)
    const fs::path file = fs::temp_directory_path() / "uc-video-none.mp4";
    std::error_code ec;
    fs::remove(file, ec);
    {
        Environment pretend(L"UC_PRETEND", L"no-doubles,No-Video");
        std::string why;
        CHECK_FALSE(uc::videoAvailable(why));
        CHECK(why.find("Media Feature Pack") != std::string::npos);
        CHECK(why.find("Everything else works") != std::string::npos);
        uc::VideoWriter writer;
        CHECK_FALSE(writer.begin(file, 64, 64, 30));
        CHECK(writer.error() == why);
        CHECK_FALSE(writer.open());
    }
    CHECK_FALSE(fs::exists(file));
    CHECK_FALSE(fs::exists(fs::path(file) += L".part"));
    Environment plain(L"UC_PRETEND", nullptr);
    // (Not pretending, the answer is this Windows' own, found here another way, and the reason is
    // given exactly when it is no.)
    std::string why;
    CHECK(uc::videoAvailable(why) == windowsHasMediaFoundation());
    CHECK(windowsHasMediaFoundation() == why.empty());
}

TEST_CASE("video: sizes that cannot be made are refused, with the reason") {
    std::string why;
    CHECK(uc::videoSizeOk(1920, 1080, why));
    CHECK(why.empty());
    CHECK(!uc::videoSizeOk(1921, 1080, why));
    CHECK(why.find("even") != std::string::npos);
    CHECK(!uc::videoSizeOk(1920, 1081, why));
    CHECK(!uc::videoSizeOk(32, 32, why));
    CHECK(!uc::videoSizeOk(8000, 4000, why));
    CHECK(why.find("at most") != std::string::npos);

    uc::VideoWriter writer;
    CHECK(!writer.begin(scratch(L"odd.mp4"), 641, 360, 30));
    CHECK(!writer.error().empty());
    CHECK(!writer.open());
    CHECK(!writer.begin(scratch(L"odd.mp4"), 640, 360, 0));
    CHECK(!writer.write(nullptr));
    CHECK(!writer.finish());

    // More pixels and more frames a second are given more room in the file.
    CHECK(uc::VideoWriter::usualMegabits(1920, 1080, 60) == doctest::Approx(40.0).epsilon(0.05));
    CHECK(uc::VideoWriter::usualMegabits(3840, 2160, 60) > uc::VideoWriter::usualMegabits(1920, 1080, 60) * 3.0);
    CHECK(uc::VideoWriter::usualMegabits(1920, 1080, 30) < uc::VideoWriter::usualMegabits(1920, 1080, 60));
    CHECK(uc::VideoWriter::usualMegabits(1920, 1080, 30) > uc::VideoWriter::usualMegabits(1920, 1080, 60) * 0.5);
}

TEST_CASE("video: every size the program offers can be written") {
    if (!canSaveVideos()) return;
    const int sizes[][3] = {{1280, 720, 30}, {1920, 1080, 60}, {2560, 1440, 60}, {3840, 2160, 60}};
    for (const auto& size : sizes) {
        CAPTURE(size[0]);
        const fs::path file = scratch(L"sizes.mp4");
        uc::VideoWriter writer;
        REQUIRE(writer.begin(file, size[0], size[1], size[2]));
        for (int i = 0; i < 3; ++i) REQUIRE(writer.write(picture(size[0], size[1], i).rgba.data()));
        REQUIRE(writer.finish());
        const Played played = play(file, 1);
        CHECK(played.ok);
        CHECK(played.width == size[0]);
        CHECK(played.height == size[1]);
        CHECK(played.frames == 3);
        CHECK(uc::compare(played.frame, picture(size[0], size[1], 1)).mean < 3.0);
        std::error_code ec;
        fs::remove(file, ec);
    }
}
