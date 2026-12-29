// Pictures of any size, drawn a tile at a time.
#include "FieldCheck.h"
#include "Heavy.h"

#include "core/Image.h"
#include "kit/Export.h"

#include <filesystem>
#include <functional>
#include <string>

namespace fs = std::filesystem;

namespace {

struct Exporter {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    explicit Exporter(const char* id = "mandelbrot") {
        uc::registerAllModules(registry);
        module = registry.find(id);
        REQUIRE(module != nullptr);
    }

    uc::Scene scene(double x, double y, double height) const {
        uc::Scene s = module->defaultScene();
        s.view = {x, y, height};
        return s;
    }

    // The scene drawn in one go, the ordinary way.
    uc::Image whole(const uc::Scene& scene, int width, int height) {
        uc::Image image;
        image.width = width;
        image.height = height;
        uc::Texture target = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
        REQUIRE(static_cast<bool>(target));
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = width;
        frame.height = height;
        frame.budgetSeconds = 1.0;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (int i = 0; i < 500 && drawn == uc::Drawn::Unfinished; ++i) drawn = module->render(context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        REQUIRE(graphics.gpu.read(target, image.rgba));
        return image;
    }

    // The scene drawn by the exporter, with tiles of at most `mostSamples` points a side, worked on
    // `slice` seconds at a time.
    uc::Image tiled(const uc::Scene& scene, int width, int height, int samples, int mostSamples, int* tiles = nullptr, double slice = 0.005,
                    int* calls = nullptr, const std::function<void()>& between = nullptr) {
        uc::Image image;
        image.width = width;
        image.height = height;
        uc::TiledExport job;
        REQUIRE(job.begin(*module, scene, width, height, samples, 0.0, uc::Frame::kExportSurface, mostSamples,
                          [&](const uint8_t* rgba, int rows) {
                              image.rgba.insert(image.rgba.end(), rgba, rgba + static_cast<size_t>(rows) * width * 4);
                              return true;
                          }));
        uc::TiledExport::State state = uc::TiledExport::State::Working;
        double last = 0.0;
        int steps = 0;
        for (; steps < 1000000 && state == uc::TiledExport::State::Working; ++steps) {
            state = job.step(context, slice);
            if (between) between();
            CHECK(job.progress() >= last);
            last = job.progress();
        }
        if (calls) *calls = steps;
        CHECK(job.error() == "");
        REQUIRE(state == uc::TiledExport::State::Done);
        CHECK(job.progress() == 1.0);
        REQUIRE(image.rgba.size() == static_cast<size_t>(width) * height * 4);
        if (tiles) *tiles = job.plan().tiles();
        return image;
    }
};

// How many pixels differ by more than `slack` in any colour channel.
int differing(const uc::Image& a, const uc::Image& b, int slack) {
    REQUIRE(a.rgba.size() == b.rgba.size());
    int count = 0;
    for (size_t i = 0; i < a.rgba.size(); i += 4) {
        bool differs = false;
        for (int c = 0; c < 3; ++c) differs = differs || std::abs(int(a.rgba[i + c]) - int(b.rgba[i + c])) > slack;
        count += differs ? 1 : 0;
    }
    return count;
}

// The same, leaving out speckle. At a busy edge every pixel is a different colour from its neighbours,
// and which colour turns on the last digit of where its point is; a tile places its points from its own
// middle, so there it can differ from the whole picture without either being wrong. A pixel counts as
// calm if, in `reference`, it is within 16 of all four neighbours. A seam, a shifted tile or a tile with
// its own iteration limit would change calm pixels by the thousand.
struct Match {
    int calm = 0;
    int differ = 0;
};
Match matchWhereCalm(const uc::Image& reference, const uc::Image& other, int slack) {
    REQUIRE(reference.rgba.size() == other.rgba.size());
    const int width = reference.width, height = reference.height;
    auto at = [&](const uc::Image& image, int x, int y, int c) { return int(image.rgba[(static_cast<size_t>(y) * width + x) * 4 + c]); };
    Match match;
    for (int y = 1; y + 1 < height; ++y) {
        for (int x = 1; x + 1 < width; ++x) {
            bool calm = true, differs = false;
            for (int c = 0; c < 3; ++c) {
                const int v = at(reference, x, y, c);
                calm = calm && std::abs(v - at(reference, x - 1, y, c)) <= 16 && std::abs(v - at(reference, x + 1, y, c)) <= 16 &&
                       std::abs(v - at(reference, x, y - 1, c)) <= 16 && std::abs(v - at(reference, x, y + 1, c)) <= 16;
                differs = differs || std::abs(v - at(other, x, y, c)) > slack;
            }
            if (!calm) continue;
            ++match.calm;
            match.differ += differs ? 1 : 0;
        }
    }
    MESSAGE(match.calm << " of " << width * height << " pixels calm, " << match.differ << " of those differ");
    return match;
}
// Enough of the picture is calm for the comparison to mean something, and next to none of that differs.
void checkMatch(const uc::Image& reference, const uc::Image& other, int slack) {
    const Match match = matchWhereCalm(reference, other, slack);
    CHECK(match.calm > reference.width * reference.height / 3);
    CHECK(match.differ <= match.calm / 2000);
}

fs::path scratchFolder(const char* name) {
    const fs::path folder = uc::programFolder() / "test-scratch" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    return folder;
}

}  // namespace

TEST_CASE("export: the tiles cover the picture and none is too big for the card") {
    for (int samples : {1, 2, 3, 4}) {
        for (int width : {1, 7, 640, 2048, 2049, 2560, 7016, 30000}) {
            for (int height : {1, 5, 480, 1440, 4961, 20000}) {
                const uc::ExportPlan plan = uc::planExport(width, height, samples, 2048);
                REQUIRE(plan.ok());
                CHECK(plan.tileWidth * samples <= 2048);
                CHECK(plan.tileHeight * samples <= 2048);
                CHECK(plan.tileWidth * plan.across >= width);
                CHECK(plan.tileHeight * plan.down >= height);
                // No tile is wholly outside the picture.
                CHECK(plan.tileWidth * (plan.across - 1) < width);
                CHECK(plan.tileHeight * (plan.down - 1) < height);
            }
        }
    }
    // A very wide picture's tiles are shorter, so that one row of them stays a sensible amount of memory.
    for (int samples : {1, 3}) {
        const uc::ExportPlan wide = uc::planExport(100000, 100000, samples, 2048);
        REQUIRE(wide.ok());
        CHECK(static_cast<long long>(wide.width) * wide.tileHeight * 4 <= 200'000'000);
        CHECK(wide.tileHeight * wide.down >= 100000);
        CHECK(wide.tileHeight * (wide.down - 1) < 100000);
        CHECK(wide.tileWidth * samples <= 2048);
    }
    CHECK(uc::planExport(2560, 1440, 1).tiles() == 2);
    CHECK(uc::planExport(1920, 1080, 1).tiles() == 1);  // what --render draws for a bookmark's picture
    CHECK_FALSE(uc::planExport(0, 100, 1).ok());
    CHECK_FALSE(uc::planExport(100, 100, 0).ok());
    CHECK_FALSE(uc::planExport(100, 100, 4, 3).ok());
}

TEST_CASE("export: a tile's view is its own part of the whole picture") {
    const uc::View2D whole{-0.5, 0.25, 2.0};
    const int width = 300, height = 200;
    // The middle of a tile's pixel is the same point of the plane as the middle of the picture's pixel.
    for (int left : {0, 100, 250}) {
        for (int top : {0, 50, 150}) {
            const uc::View2D view = uc::tileView(whole, width, height, left, top, 50, 40);
            for (int px : {0, 17, 49}) {
                for (int py : {0, 9, 39}) {
                    const uc::Point2D fromTile = uc::planeFromPixel(view, 50, 40, px + 0.5, py + 0.5);
                    const uc::Point2D fromWhole = uc::planeFromPixel(whole, width, height, left + px + 0.5, top + py + 0.5);
                    CHECK(fromTile.x == doctest::Approx(fromWhole.x).epsilon(1e-12));
                    CHECK(fromTile.y == doctest::Approx(fromWhole.y).epsilon(1e-12));
                }
            }
            CHECK(view.pixelSize(40) == doctest::Approx(whole.pixelSize(height)).epsilon(1e-14));
        }
    }
    // A tile that is the whole picture has the whole picture's view, exactly.
    CHECK(uc::tileView(whole, width, height, 0, 0, width, height) == whole);

    // A very deep view's tiles are measured from the same exact spot as the view is, each a small
    // step from it: the digits that say where the picture is are not lost on the way to a poster.
    uc::View2D deep{3e-203, -1e-203, 1e-200};
    deep.origin = {uc::BigFixed(-0.75) + uc::BigFixed(1e-150), uc::BigFixed(0.1)};
    CHECK(uc::tileView(deep, width, height, 0, 0, width, height) == deep);
    const uc::View2D corner = uc::tileView(deep, width, height, 250, 150, 50, 40);
    CHECK(corner.origin == deep.origin);
    const double pixel = deep.pixelSize(height);
    CHECK(corner.height == doctest::Approx(40 * pixel).epsilon(1e-12));
    // The tile's middle is where the picture's pixels (250..300, 150..190) have theirs.
    CHECK(corner.x == doctest::Approx(deep.x + (275.0 - width * 0.5) * pixel).epsilon(1e-12));
    CHECK(corner.y == doctest::Approx(deep.y - (170.0 - height * 0.5) * pixel).epsilon(1e-12));
}

TEST_CASE("export: averaging down") {
    SUBCASE("one sample a pixel is a plain copy, cropped") {
        const uint8_t from[] = {1, 2, 3, 255, 4, 5, 6, 255, 7, 8, 9, 255, 10, 11, 12, 255, 13, 14, 15, 255, 16, 17, 18, 255};
        uint8_t to[16] = {};
        uc::averageDown(from, 3, 1, to, 8, 2, 2);
        const uint8_t expected[] = {1, 2, 3, 255, 4, 5, 6, 255, 10, 11, 12, 255, 13, 14, 15, 255};
        for (int i = 0; i < 16; ++i) CHECK(to[i] == expected[i]);
    }
    SUBCASE("a flat colour stays exactly that colour") {
        // (Every value there is: the dark ones and the rest are looked up in different tables.)
        for (int value = 0; value <= 255; ++value) {
            std::vector<uint8_t> from(3 * 3 * 4, static_cast<uint8_t>(value));
            uint8_t to[4] = {};
            uc::averageDown(from.data(), 3, 3, to, 4, 1, 1);
            CHECK(to[0] == value);
            CHECK(to[1] == value);
            CHECK(to[2] == value);
            CHECK(to[3] == 255);
        }
    }
    SUBCASE("half black and half white is the grey that gives off half the light") {
        const uint8_t from[] = {0, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 255};
        uint8_t to[4] = {};
        uc::averageDown(from, 2, 2, to, 4, 1, 1);
        CHECK(to[0] == 188);  // not 128: stored values are not amounts of light
        CHECK(to[1] == 188);
        CHECK(to[2] == 188);
    }
}

TEST_CASE("export: choices the module makes from the view are fixed for every tile") {
    Exporter e;
    uc::Scene scene = e.scene(-0.7453, 0.1127, 0.0065);
    scene.params["iterations"] = 0;
    const double chosen = e.module->effective(scene, "iterations");
    const uc::Scene fixed = uc::withChoicesFixed(*e.module, scene);
    CHECK(fixed.param("iterations", -1.0) == chosen);
    CHECK(chosen > 300.0);
    // A tile's shorter view would otherwise have been given more.
    uc::Scene tile = scene;
    tile.view.height /= 8.0;
    CHECK(e.module->effective(tile, "iterations") > chosen);
    uc::Scene fixedTile = fixed;
    fixedTile.view.height /= 8.0;
    CHECK(e.module->effective(fixedTile, "iterations") == chosen);
    // A setting the user fixed is left alone.
    scene.params["iterations"] = 777;
    CHECK(uc::withChoicesFixed(*e.module, scene).param("iterations", -1.0) == 777.0);
}

TEST_CASE("export: a picture made of tiles is the picture drawn in one go") {
    Exporter e;
    const int width = 600, height = 400;

    SUBCASE("the opening view, single precision") {
        const uc::Scene scene = e.scene(-0.75, 0.0, 2.7);
        const uc::Image whole = e.whole(scene, width, height);
        int tiles = 0;
        const uc::Image tiled = e.tiled(scene, width, height, 1, 128, &tiles);
        CHECK(tiles == 20);
        // Each tile places its points from its own middle, so they can differ in the last digit, which
        // right at the set's edge can change a pixel. Seams or a shifted tile would change thousands.
        const int differ = differing(whole, tiled, 2);
        MESSAGE(differ << " of " << width * height << " pixels differ");
        CHECK(differ < width * height / 500);
        CHECK(uc::compare(whole, tiled).mean < 0.05);
    }
    SUBCASE("a deep view, double precision, automatic iterations") {
        const uc::Scene scene = e.scene(-0.743643887037151, 0.131825904205330, 3e-9);
        checkMatch(e.whole(scene, width, height), e.tiled(scene, width, height, 1, 128), 2);
    }
    SUBCASE("Seahorse Valley, just deep enough for double precision") {
        const uc::Scene scene = e.scene(-0.7453, 0.1127, 0.0065);
        checkMatch(e.whole(scene, width, height), e.tiled(scene, width, height, 1, 100), 2);
    }
    SUBCASE("a size the tiles do not divide: the last column and the last row hang over the edge") {
        const uc::Scene scene = e.scene(-0.7453, 0.1127, 0.0065);
        int tiles = 0;
        const uc::Image tiled = e.tiled(scene, 601, 397, 1, 128, &tiles);
        CHECK(tiles == 20);  // 5 across of 121 (604 in all), 4 down of 100 (400)
        checkMatch(e.whole(scene, 601, 397), tiled, 2);
    }
    SUBCASE("worked on in the smallest turns: bands go out in several slices, tiles are averaged in several goes") {
        const uc::Scene scene = e.scene(-0.7453, 0.1127, 0.0065);
        int calls = 0, callsSmoothed = 0;
        const uc::Image quick = e.tiled(scene, width, height, 1, 2048);
        const uc::Image slow = e.tiled(scene, width, height, 1, 2048, nullptr, 0.0, &calls);
        CHECK(differing(quick, slow, 0) == 0);
        CHECK(calls >= 5);  // 240,000 pixels leave 40,000 at a time
        const uc::Image smoothQuick = e.tiled(scene, width, height, 3, 2048);
        const uc::Image smoothSlow = e.tiled(scene, width, height, 3, 2048, nullptr, 0.0, &callsSmoothed);
        CHECK(differing(smoothQuick, smoothSlow, 0) == 0);
        CHECK(callsSmoothed > calls);  // the averaging took turns of its own
    }
    SUBCASE("lit from one side: a tile's slopes are the whole picture's") {
        uc::Scene scene = e.scene(-0.7453, 0.1127, 0.0065);
        scene.colour.relief = 0.8;
        scene.colour.light = 200.0;
        scene.colour.lightHeight = 25.0;
        const uc::Image whole = e.whole(scene, width, height);
        const uc::Image tiled = e.tiled(scene, width, height, 1, 128);
        const Match match = matchWhereCalm(whole, tiled, 6);
        MESSAGE(match.differ << " of " << match.calm << " calm pixels differ, lit");
        CHECK(match.calm > width * height / 6);
        CHECK(match.differ <= match.calm / 200);
        // (At the busy edge a pixel that differs in the last digit is lit differently too.)
        CHECK(uc::compare(whole, tiled).mean < 1.5);
        // Smoothed, it is the average of the picture drawn larger, light and all.
        const int samples = 2;
        const uc::Image large = e.whole(scene, width * samples, height * samples);
        uc::Image expected;
        expected.width = width;
        expected.height = height;
        expected.rgba.resize(static_cast<size_t>(width) * height * 4);
        uc::averageDown(large.rgba.data(), width * samples, samples, expected.rgba.data(), width * 4, width, height);
        const uc::Image smooth = e.tiled(scene, width, height, samples, 256);
        const Match smoothed = matchWhereCalm(expected, smooth, 6);
        MESSAGE(smoothed.differ << " of " << smoothed.calm << " calm pixels differ, lit and smoothed");
        CHECK(smoothed.differ <= smoothed.calm / 200);
        CHECK(uc::compare(expected, smooth).mean < 1.5);
    }
    SUBCASE("one tile is the very same picture") {
        const uc::Scene scene = e.scene(-0.7453, 0.1127, 0.0065);
        const uc::Image whole = e.whole(scene, width, height);
        int tiles = 0;
        const uc::Image tiled = e.tiled(scene, width, height, 1, 2048, &tiles);
        CHECK(tiles == 1);
        CHECK(differing(whole, tiled, 0) == 0);
    }
    SUBCASE("another formula, and a Julia set") {
        uc::Scene scene = e.scene(0.0, 0.0, 3.0);
        scene.params["formula"] = 3;
        scene.params["roots"] = 5;
        e.module->tidy(scene);
        checkMatch(e.whole(scene, width, height), e.tiled(scene, width, height, 1, 128), 2);
        scene = e.scene(0.0, 0.0, 2.4);
        scene.params["julia"] = 1;
        scene.params["cx"] = -0.7453;
        scene.params["cy"] = 0.1127;
        e.module->tidy(scene);
        checkMatch(e.whole(scene, width, height), e.tiled(scene, width, height, 1, 128), 2);
    }
}

TEST_CASE("export: the comparison used above would notice the faults it is there for") {
    Exporter e;
    const int width = 600, height = 400;
    const uc::Scene scene = e.scene(-0.7453, 0.1127, 0.0065);
    const uc::Image whole = e.whole(scene, width, height);
    // Sixty times what checkMatch lets through.
    SUBCASE("a picture one pixel out of place") {
        uc::Scene shifted = scene;
        shifted.view.x += scene.view.pixelSize(height);
        const Match match = matchWhereCalm(whole, e.whole(shifted, width, height), 2);
        CHECK(match.differ > match.calm / 33);
    }
    SUBCASE("a picture half a pixel out of place") {
        uc::Scene shifted = scene;
        shifted.view.y += scene.view.pixelSize(height) * 0.5;
        const Match match = matchWhereCalm(whole, e.whole(shifted, width, height), 2);
        CHECK(match.differ > match.calm / 100);
    }
    // A tile choosing its own iteration limit is not among them: the automatic limit is generous enough
    // that a tile's higher one changes next to nothing that can be seen. That fault is covered directly,
    // by "choices the module makes from the view are fixed for every tile".
}

TEST_CASE("export: smoothing is the average of a picture drawn larger") {
    Exporter e;
    const int width = 300, height = 200;
    const uc::Scene scene = e.scene(-0.7453, 0.1127, 0.0065);
    for (int samples : {2, 3}) {
        CAPTURE(samples);
        const uc::Image large = e.whole(scene, width * samples, height * samples);
        uc::Image expected;
        expected.width = width;
        expected.height = height;
        expected.rgba.resize(static_cast<size_t>(width) * height * 4);
        uc::averageDown(large.rgba.data(), width * samples, samples, expected.rgba.data(), width * 4, width, height);
        const uc::Image smooth = e.tiled(scene, width, height, samples, 256);
        checkMatch(expected, smooth, 3);
        // And it really is smoother than the plain picture: fewer hard jumps between neighbours.
        const uc::Image plain = e.whole(scene, width, height);
        auto roughness = [&](const uc::Image& image) {
            double sum = 0.0;
            for (int y = 0; y < height; ++y)
                for (int x = 1; x < width; ++x)
                    sum += std::abs(int(image.rgba[(y * width + x) * 4 + 1]) - int(image.rgba[(y * width + x - 1) * 4 + 1]));
            return sum;
        };
        CHECK(roughness(smooth) < roughness(plain) * 0.9);
    }
}

TEST_CASE("export: it stops when the rows cannot be written, and when told to") {
    Exporter e;
    const uc::Scene scene = e.scene(-0.75, 0.0, 2.7);
    SUBCASE("the sink fails") {
        uc::TiledExport job;
        int calls = 0;
        REQUIRE(job.begin(*e.module, scene, 400, 300, 1, 0.0, uc::Frame::kExportSurface, 128, [&](const uint8_t*, int) {
            ++calls;
            return calls < 2;
        }));
        uc::TiledExport::State state = uc::TiledExport::State::Working;
        for (int i = 0; i < 100000 && state == uc::TiledExport::State::Working; ++i) state = job.step(e.context, 0.005);
        CHECK(state == uc::TiledExport::State::Failed);
        CHECK(calls == 2);
        CHECK(job.error() != "");
        CHECK(job.step(e.context, 0.005) == uc::TiledExport::State::Failed);  // and it stays stopped
        CHECK(calls == 2);
    }
    SUBCASE("stop") {
        uc::TiledExport job;
        int rows = 0;
        REQUIRE(job.begin(*e.module, scene, 400, 300, 1, 0.0, uc::Frame::kExportSurface, 64, [&](const uint8_t*, int n) {
            rows += n;
            return true;
        }));
        while (rows == 0) REQUIRE(job.step(e.context, 0.002) == uc::TiledExport::State::Working);
        job.stop();
        const int before = rows;
        CHECK(job.state() == uc::TiledExport::State::Idle);
        CHECK(job.step(e.context, 0.005) == uc::TiledExport::State::Idle);
        CHECK(rows == before);
        CHECK(rows < 300);
    }
    SUBCASE("a size that cannot be drawn is refused") {
        uc::TiledExport job;
        CHECK_FALSE(job.begin(*e.module, scene, 0, 300, 1, 0.0, uc::Frame::kExportSurface, 128, [](const uint8_t*, int) { return true; }));
        CHECK(job.state() == uc::TiledExport::State::Failed);
        CHECK_FALSE(job.begin(*e.module, scene, 400, 300, 1, 0.0, 99, 128, [](const uint8_t*, int) { return true; }));
    }
}

TEST_CASE("export: the window's own picture is not disturbed") {
    // The export uses a surface of its own, so the main picture, once finished, stays finished.
    Exporter e;
    const uc::Scene scene = e.scene(-0.7453, 0.1127, 0.0065);
    const uc::Image before = e.whole(scene, 320, 200);
    uc::Texture target = e.graphics.gpu.createTexture(320, 200, DXGI_FORMAT_R8G8B8A8_UNORM);
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = 320;
    frame.height = 200;
    frame.budgetSeconds = 1e-6;  // far too little to draw it again
    e.tiled(scene, 500, 300, 2, 256);
    CHECK(e.module->render(e.context, scene, frame) == uc::Drawn::Finished);
    uc::Image after;
    after.width = 320;
    after.height = 200;
    REQUIRE(e.graphics.gpu.read(target, after.rgba));
    CHECK(differing(before, after, 0) == 0);
}

TEST_CASE("png writer: rows written a few at a time make the same file as all at once") {
    const fs::path folder = scratchFolder("png-writer");
    uc::Image image;
    image.width = 37;
    image.height = 23;
    image.rgba.resize(static_cast<size_t>(image.width) * image.height * 4);
    for (size_t i = 0; i < image.rgba.size(); ++i) image.rgba[i] = static_cast<uint8_t>((i * 37 + i / 5) & 0xFF);
    for (size_t i = 3; i < image.rgba.size(); i += 4) image.rgba[i] = 255;

    uc::PngWriter writer;
    const fs::path file = folder / "pieces.png";
    REQUIRE(writer.begin(file, image.width, image.height));
    CHECK(writer.open());
    CHECK_FALSE(fs::exists(file));  // not until it is finished
    int row = 0;
    for (int rows : {1, 5, 2, 15}) {
        REQUIRE(writer.write(image.rgba.data() + static_cast<size_t>(row) * image.width * 4, rows));
        row += rows;
        CHECK(writer.rowsWritten() == row);
    }
    REQUIRE(writer.finish());
    CHECK_FALSE(writer.open());
    CHECK(fs::exists(file));
    CHECK_FALSE(fs::exists(folder / "pieces.png.part"));

    uc::Image back;
    REQUIRE(uc::loadPng(file, back));
    CHECK(back.width == image.width);
    CHECK(back.height == image.height);
    CHECK(back.rgba == image.rgba);

    REQUIRE(uc::savePng(folder / "whole.png", image));
    uc::Image whole;
    REQUIRE(uc::loadPng(folder / "whole.png", whole));
    CHECK(whole.rgba == image.rgba);
}

TEST_CASE("png writer: an unfinished picture leaves no file behind") {
    const fs::path folder = scratchFolder("png-unfinished");
    std::vector<uint8_t> rows(10 * 4 * 4, 200);
    SUBCASE("cancelled") {
        uc::PngWriter writer;
        REQUIRE(writer.begin(folder / "a.png", 10, 8));
        REQUIRE(writer.write(rows.data(), 4));
        writer.cancel();
        CHECK_FALSE(writer.open());
    }
    SUBCASE("dropped") {
        uc::PngWriter writer;
        REQUIRE(writer.begin(folder / "a.png", 10, 8));
        REQUIRE(writer.write(rows.data(), 4));
    }
    SUBCASE("finished too soon") {
        uc::PngWriter writer;
        REQUIRE(writer.begin(folder / "a.png", 10, 8));
        REQUIRE(writer.write(rows.data(), 4));
        CHECK_FALSE(writer.finish());
    }
    SUBCASE("too many rows") {
        uc::PngWriter writer;
        REQUIRE(writer.begin(folder / "a.png", 10, 4));
        CHECK_FALSE(writer.write(rows.data(), 5));
        CHECK(writer.write(rows.data(), 4));
        CHECK_FALSE(writer.write(rows.data(), 1));
        writer.cancel();
    }
    CHECK(fs::is_empty(folder));
}

TEST_CASE("png writer: a finished picture replaces an older one of the same name") {
    const fs::path folder = scratchFolder("png-replace");
    uc::Image first, second;
    first.width = second.width = 4;
    first.height = second.height = 4;
    first.rgba.assign(64, 255);
    second.rgba.assign(64, 255);
    second.rgba[0] = 7;
    REQUIRE(uc::savePng(folder / "p.png", first));
    REQUIRE(uc::savePng(folder / "p.png", second));
    uc::Image back;
    REQUIRE(uc::loadPng(folder / "p.png", back));
    CHECK(back.rgba[0] == 7);
    // A cancelled writer leaves the older picture as it was.
    uc::PngWriter writer;
    REQUIRE(writer.begin(folder / "p.png", 4, 4));
    writer.cancel();
    REQUIRE(uc::loadPng(folder / "p.png", back));
    CHECK(back.rgba[0] == 7);
}

TEST_CASE("export: a thing in space comes out the same in tiles as in one piece") {
    // An attractor's tiles all keep the one view and are each told which part of it they are
    // (Frame::crop), where a flat picture's tiles are each given a view of their own.
    Exporter exporter("attractors");
    REQUIRE(exporter.module->viewKind(exporter.module->defaultScene()) == uc::ViewKind::Orbit);
    uc::Scene scene = exporter.module->defaultScene();
    scene.params["points"] = 200.0;
    int tiles = 0;
    const uc::Image whole = exporter.tiled(scene, 600, 400, 1, 4096, &tiles);
    CHECK(tiles == 1);
    const uc::Image pieces = exporter.tiled(scene, 600, 400, 1, 160, &tiles);
    CHECK(tiles >= 12);

    // There is a picture there at all: a good part of it is lit.
    int lit = 0;
    for (size_t i = 0; i < whole.rgba.size(); i += 4) lit += whole.rgba[i] > 60 ? 1 : 0;
    CHECK(lit > 600 * 400 / 20);

    // A line that crosses from one tile to the next is drawn by both from the same sums, so the two
    // pictures agree to within the last digit of where a line's edge falls.
    CHECK(differing(whole, pieces, 24) < 600 * 400 / 500);
    double total = 0.0;
    for (size_t i = 0; i < whole.rgba.size(); ++i) total += std::abs(int(whole.rgba[i]) - int(pieces.rgba[i]));
    CHECK(total / static_cast<double>(whole.rgba.size()) < 0.3);
    // No seams: along the edges between tiles the two agree as well as anywhere else.
    int alongSeams = 0;
    // (Three rows of tiles and four columns: the joins are a third and two thirds of the way down, and
    // every quarter of the way across.)
    const auto apartAt = [&](int x, int y) {
        int most = 0;
        for (int c = 0; c < 3; ++c)
            most = std::max(most, std::abs(int(whole.rgba[(static_cast<size_t>(y) * 600 + x) * 4 + c]) -
                                           int(pieces.rgba[(static_cast<size_t>(y) * 600 + x) * 4 + c])));
        return most;
    };
    for (int x = 0; x < 600; ++x)
        for (int y : {131, 132, 133, 134, 135, 265, 266, 267, 268, 269}) alongSeams += apartAt(x, y) > 24 ? 1 : 0;
    for (int y = 0; y < 400; ++y)
        for (int x : {148, 149, 150, 151, 298, 299, 300, 301, 448, 449, 450, 451}) alongSeams += apartAt(x, y) > 24 ? 1 : 0;
    CHECK(alongSeams < 40);

    // And it is the picture the window shows: the same points, drawn the ordinary way.
    const uc::Image window = exporter.whole(scene, 600, 400);
    CHECK(differing(window, whole, 2) == 0);

    // Smoothed, it is still that picture, only softer.
    const uc::Image smooth = exporter.tiled(scene, 600, 400, 2, 300, &tiles);
    CHECK(tiles >= 12);
    double apart = 0.0;
    for (size_t i = 0; i < whole.rgba.size(); ++i) apart += std::abs(int(whole.rgba[i]) - int(smooth.rgba[i]));
    CHECK(apart / static_cast<double>(whole.rgba.size()) < 6.0);
}

TEST_CASE("attractors: a point that has come to rest is still drawn") {
    // Lorenz heated too gently for chaos: every point spirals in to one of two resting places and
    // stops. A stopped point has no line to draw, but it is still there, as a dot.
    Exporter exporter("attractors");
    uc::Scene scene = exporter.module->defaultScene();
    scene.params["lorenzRho"] = 10.0;
    scene.params["points"] = 50.0;
    scene.params["spin"] = 0.0;
    for (int i = 0; i < 150; ++i) exporter.module->animate(scene, 1.0);  // 120 steps a call: 90 units of time
    const uc::Image picture = exporter.whole(scene, 600, 400);
    int lit = 0, brightest = 0;
    for (size_t i = 0; i < picture.rgba.size(); i += 4) {
        const int level = std::max(picture.rgba[i], std::max(picture.rgba[i + 1], picture.rgba[i + 2]));
        lit += level > 60 ? 1 : 0;
        brightest = std::max(brightest, level);
    }
    CHECK(brightest > 120);
    CHECK(lit >= 2);
    CHECK(lit < 400);  // two dots, not a picture full of lines
}

TEST_CASE("attractors: what the card is sent a few rows at a time matches the whole") {
    // While the points move, only the newest rows of their trails are sent to the card each frame,
    // round and round. After many frames the picture must be the one a fresh start at that age gives.
    Exporter watched("attractors"), fresh("attractors");
    uc::Scene scene = watched.module->defaultScene();
    scene.params["points"] = 50.0;
    scene.params["spin"] = 0.0;
    scene.params["age"] = 0.0;
    uc::Image last;
    for (int i = 0; i < 11; ++i) {  // 1,320 steps: more than twice round the 600 rows kept
        watched.module->animate(scene, 1.0);
        last = watched.whole(scene, 480, 320);
    }
    CHECK(scene.param("age", 0.0) == 1320.0);
    const uc::Image started = fresh.whole(scene, 480, 320);
    CHECK(differing(last, started, 1) == 0);
    int lit = 0;
    for (size_t i = 0; i < last.rgba.size(); i += 4) lit += last.rgba[i] > 60 ? 1 : 0;
    CHECK(lit > 480 * 320 / 40);
}

TEST_CASE("attractors: a saved picture is of one moment, though the points move on meanwhile") {
    Exporter exporter("attractors");
    uc::Scene scene = exporter.module->defaultScene();
    scene.params["points"] = 200.0;
    scene.params["spin"] = 0.0;
    for (int i = 0; i < 5; ++i) exporter.module->animate(scene, 0.5);
    const uc::Image window = exporter.whole(scene, 600, 400);

    // The save is handed the scene as it stood; the one on screen goes on moving between its tiles.
    uc::Scene onScreen = scene;
    int tiles = 0;
    const uc::Image pieces =
        exporter.tiled(scene, 600, 400, 1, 160, &tiles, 1e-7, nullptr, [&] { exporter.module->animate(onScreen, 1.0); });
    CHECK(tiles >= 12);
    CHECK(onScreen.param("age", 0.0) > scene.param("age", 0.0) + 500.0);
    CHECK(differing(window, pieces, 24) < 600 * 400 / 500);

    // The next save is of the points as they are by then, not of the copy kept for the last one.
    const uc::Image later = exporter.tiled(onScreen, 600, 400, 1, 4096);
    const uc::Image laterWindow = exporter.whole(onScreen, 600, 400);
    CHECK(differing(later, laterWindow, 2) == 0);
    CHECK(differing(later, window, 24) > 600 * 400 / 100);
}

TEST_CASE("attractors: the clock, the launch button, bookmarks and the two points' readout") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("attractors");
    REQUIRE(module != nullptr);
    uc::Scene scene = module->defaultScene();
    scene.params["spin"] = 0.0;

    // Time passes at the Speed set, and the scene is told how far along the points are.
    CHECK(module->animate(scene, 0.1));  // the first frame always has something new to show
    const double age = scene.param("age", 0.0);
    CHECK(age == 812.0);  // 0.1 s of Lorenz at its pace: 12 steps on from the opening 800
    scene.params["speed"] = 0.0;
    CHECK_FALSE(module->animate(scene, 0.1));  // paused and not turning: nothing to draw again
    CHECK(scene.param("age", 0.0) == age);
    scene.params["spin"] = 10.0;
    const double turn = scene.view.x;
    CHECK(module->animate(scene, 0.5));
    CHECK(scene.view.x == doctest::Approx(turn + 5.0));
    scene.params["spin"] = 0.0;
    CHECK(module->readout(scene).lines.empty());

    // A scene from elsewhere (a bookmark) is started as far along as it says.
    uc::Scene bookmark = scene;
    bookmark.params["age"] = 300.0;
    module->animate(bookmark, 0.1);
    CHECK(bookmark.param("age", 0.0) == 300.0);
    scene = bookmark;

    // Launch: every point from one place, from nothing.
    module->pressed(scene, "launchButton");
    CHECK(scene.param("together", 0.0) == 1.0);
    CHECK(scene.param("launch", 0.0) == 1.0);
    CHECK(scene.param("age", -1.0) == 0.0);
    scene.params["speed"] = 1.0;
    module->animate(scene, 0.1);
    CHECK(scene.param("age", 0.0) == 12.0);

    // Dragging Points does not start the trails afresh at every value it passes: only once it stops.
    for (int i = 0; i < 4; ++i) module->animate(scene, 1.0);
    const double before = scene.param("age", 0.0);
    CHECK(before == 492.0);
    scene.params["points"] = 3000.0;
    module->animate(scene, 0.05);
    CHECK(scene.param("age", 0.0) == before + 6.0);  // still the old points, moving on
    scene.params["points"] = 3600.0;
    module->animate(scene, 0.15);
    CHECK(scene.param("age", 0.0) == before + 24.0);  // the wait began again at the new value
    module->animate(scene, 0.25);
    // Started afresh, as far along as 3,600 points can be run in a blink (200 steps), and on from there.
    CHECK(scene.param("age", 0.0) == 230.0);

    // Launched longer ago than can be run again: by now they are all over the attractor, and say so.
    uc::Scene old = module->defaultScene();
    old.params["together"] = 1.0;
    old.params["launch"] = 3.0;
    old.params["age"] = 50000.0;
    old.params["speed"] = 0.0;
    module->animate(old, 0.1);
    CHECK(old.param("together", 1.0) == 0.0);

    // Two points: the readout says how far apart they are, with the graph of it.
    scene = module->defaultScene();
    scene.params["pair"] = 1.0;
    scene.params["spin"] = 0.0;
    for (int i = 0; i < 10; ++i) module->animate(scene, 1.0);
    const uc::Readout readout = module->readout(scene);
    REQUIRE(readout.lines.size() == 2);
    CHECK(readout.lines[0].find("a millionth") != std::string::npos);
    CHECK(readout.graph.size() > 100);
    CHECK_FALSE(readout.graphCaption.empty());
    // In pair mode Launch starts the two again and does not turn them into a crowd.
    module->pressed(scene, "launchButton");
    CHECK(scene.param("together", 0.0) == 0.0);
    CHECK(scene.param("age", -1.0) == 0.0);
}

TEST_CASE("export: a count of points comes out the same in tiles as in one piece") {
    if (leftToAGraphicsCard()) return;
    // Every tile of an attractor picture starts from the same scattering of points and throws the same
    // number of them, so each pixel's count is the same whichever tile it is in.
    Exporter exporter("density");
    REQUIRE(exporter.module->smoothsItself());
    const uc::Scene scene = exporter.module->defaultScene();
    int tiles = 0;
    const uc::Image whole = exporter.tiled(scene, 600, 400, 1, 4096, &tiles);
    CHECK(tiles == 1);
    const uc::Image pieces = exporter.tiled(scene, 600, 400, 1, 160, &tiles);
    CHECK(tiles >= 12);
    // (All but exactly: the card places each point to the nearest 256th of a pixel, so a point on the
    // very edge of a pixel can be counted next door in one and not the other.)
    CHECK(differing(whole, pieces, 6) == 0);
    CHECK(differing(whole, pieces, 2) < 600 * 400 / 200);

    // There is a picture there: a good part of it is lit, and not all of it.
    int lit = 0;
    for (size_t i = 0; i < whole.rgba.size(); i += 4) lit += whole.rgba[i] > 60 ? 1 : 0;
    CHECK(lit > 600 * 400 / 20);
    CHECK(lit < 600 * 400 * 9 / 10);

    // Asking for smoothing changes nothing: the picture is not drawn larger and averaged.
    const uc::Image smoothed = exporter.tiled(scene, 600, 400, 3, 2048, &tiles);
    CHECK(tiles == 1);
    CHECK(differing(whole, smoothed, 1) == 0);

    // And it is the picture the window shows once it has finished building up.
    const uc::Image window = exporter.whole(scene, 600, 400);
    CHECK(differing(window, whole, 1) == 0);
}

TEST_CASE("export: the chaos game comes out the same in tiles as in one piece") {
    if (leftToAGraphicsCard()) return;
    // Every tile starts from the same points and throws the same dice for them, so each pixel's count
    // is the same whichever tile it is in. (Were the dice different for each tile, the grain would
    // change at the joins.)
    Exporter exporter("chaosgame");
    REQUIRE(exporter.module->smoothsItself());
    for (int game : {0, 1}) {
        CAPTURE(game);
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["game"] = game;
        scene.params["colourBy"] = game == 0 ? 2.0 : 0.0;
        exporter.module->tidy(scene);
        scene.view = exporter.module->openingView(scene);
        int tiles = 0;
        const uc::Image whole = exporter.tiled(scene, 600, 400, 1, 4096, &tiles);
        CHECK(tiles == 1);
        const uc::Image pieces = exporter.tiled(scene, 600, 400, 1, 160, &tiles);
        CHECK(tiles >= 12);
        // (All but exactly, as for the attractor pictures: a point on the very edge of a pixel can be
        // counted next door in one and not the other. Here that shows more, in the odd pixel at the
        // picture's rim that only a point or two land in: the game's pictures are lifted further.)
        CHECK(differing(whole, pieces, 6) < 600 * 400 / 20000);
        CHECK(differing(whole, pieces, 24) == 0);
        CHECK(differing(whole, pieces, 2) < 600 * 400 / 200);

        // There is a picture there: some of it is lit, and most of it is not.
        int lit = 0;
        for (size_t i = 0; i < whole.rgba.size(); i += 4)
            lit += std::max({whole.rgba[i], whole.rgba[i + 1], whole.rgba[i + 2]}) > 60 ? 1 : 0;
        CHECK(lit > 600 * 400 / 100);
        CHECK(lit < 600 * 400 / 2);

        // And it is the picture the window shows once it has finished building up. (The window's
        // points are fresh here, as a saved picture's always are: this is its first picture of this game.)
        const uc::Image window = exporter.whole(scene, 600, 400);
        CHECK(differing(window, whole, 1) == 0);

        // Brightness does something over the whole of its slider.
        const auto light = [](const uc::Image& image) {
            double sum = 0.0;
            for (size_t i = 0; i < image.rgba.size(); i += 4) sum += image.rgba[i] + image.rgba[i + 1] + image.rgba[i + 2];
            return sum;
        };
        double last = 0.0;
        for (double brightness : {0.1, 0.5, 1.0, 3.0, 6.0, 10.0}) {
            CAPTURE(brightness);
            uc::Scene lit2 = scene;
            lit2.params["brightness"] = brightness;
            const double now = light(exporter.tiled(lit2, 600, 400, 1, 4096, &tiles));
            CHECK(now > last);  // (a little, at the top: most of what is lit is as bright as it gets by then)
            last = now;
        }

        // With the picture hidden there is only the dark in the window; a picture going to a file is
        // still the picture.
        scene.params["picture"] = 0.0;
        const uc::Image saved = exporter.tiled(scene, 600, 400, 1, 4096, &tiles);
        CHECK(differing(saved, whole, 1) == 0);
        const uc::Image dark = exporter.whole(scene, 600, 400);
        int litDark = 0;
        for (size_t i = 0; i < dark.rgba.size(); i += 4)
            litDark += std::max({dark.rgba[i], dark.rgba[i + 1], dark.rgba[i + 2]}) > 30 ? 1 : 0;
        CHECK(litDark == 0);
    }
}

TEST_CASE("export: the magnets' map comes out the same in tiles as in one piece") {
    if (leftToAGraphicsCard()) return;
    Exporter exporter("magnets");
    const int width = 600, height = 400;
    SUBCASE("the opening view, single precision") {
        const uc::Scene scene = exporter.module->defaultScene();
        int tiles = 0;
        const uc::Image tiled = exporter.tiled(scene, width, height, 1, 128, &tiles);
        CHECK(tiles == 20);
        checkMatch(exporter.whole(scene, width, height), tiled, 2);
    }
    SUBCASE("close in, double precision: every tile is worked out the way the whole picture is") {
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["friction"] = 0.1;
        scene.view = {1.2, 0.9, 0.03};  // stripes of all three colours
        checkMatch(exporter.whole(scene, width, height), exporter.tiled(scene, width, height, 1, 128), 2);
    }
    SUBCASE("smoothed, with a magnet that pushes") {
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["middle"] = 2;
        scene.params["magnets"] = 4;
        checkMatch(exporter.tiled(scene, width, height, 2, 2048), exporter.tiled(scene, width, height, 2, 160), 2);
    }
}

TEST_CASE("export: a turtle's drawing comes out the same in tiles as in one piece") {
    // Each tile is handed its own view, and draws every line that reaches into it.
    Exporter exporter("lsystems");
    REQUIRE(exporter.module->smoothsItself());
    struct Case {
        const char* generations;
        double system, count;
        uc::View2D view;
    };
    // A bush close to (broad lines, crossing from tile to tile), a Hilbert curve whose lines are
    // finer than the pixels, and a plant in its opening view.
    const Case cases[] = {{"bushGenerations", 8.0, 4.0, {0.1, -0.5, 0.6}},
                          {"hilbertGenerations", 5.0, 8.0, {0.0, 0.0, 2.3}},
                          {"plantGenerations", 7.0, 6.0, {0.0, 0.0, 2.3}}};
    for (const Case& c : cases) {
        CAPTURE(c.generations);
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["system"] = c.system;
        scene.params[c.generations] = c.count;
        scene.view = c.view;
        exporter.module->tidy(scene);
        int tiles = 0;
        const uc::Image whole = exporter.tiled(scene, 600, 400, 1, 4096, &tiles);
        CHECK(tiles == 1);
        const uc::Image pieces = exporter.tiled(scene, 600, 400, 1, 160, &tiles);
        CHECK(tiles >= 12);
        // (All but exactly: a tile works out where its lines are from its own middle, so the last
        // digit of a line's place can differ.)
        CHECK(differing(whole, pieces, 6) == 0);
        CHECK(differing(whole, pieces, 1) < 600 * 400 / 200);

        // There is a picture there: some of it is lit, and not all of it.
        int lit = 0;
        for (size_t i = 0; i < whole.rgba.size(); i += 4)
            lit += std::max({whole.rgba[i], whole.rgba[i + 1], whole.rgba[i + 2]}) > 60 ? 1 : 0;
        CHECK(lit > 600 * 400 / 200);
        CHECK(lit < 600 * 400 * 9 / 10);

        // And it is the picture the window shows.
        const uc::Image window = exporter.whole(scene, 600, 400);
        CHECK(differing(window, whole, 1) == 0);
    }
}

TEST_CASE("export: the Buddhabrot comes out the same in tiles as in one piece") {
    if (leftToAGraphicsCard()) return;
    // Every tile starts from the same points at the same go, and a point picks its numbers by its
    // own number and the go: so the very same runs light every tile.
    Exporter exporter("buddhabrot");
    REQUIRE(exporter.module->smoothsItself());
    for (int runs : {0, 1}) {
        CAPTURE(runs);
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["runs"] = runs;
        scene.params["longest"] = 300.0;
        scene.params["shortest"] = 5.0;
        scene.params["colourBy"] = runs == 0 ? 1.0 : 0.0;
        exporter.module->tidy(scene);
        int tiles = 0;
        const uc::Image whole = exporter.tiled(scene, 600, 400, 1, 4096, &tiles);
        CHECK(tiles == 1);
        const uc::Image pieces = exporter.tiled(scene, 600, 400, 1, 160, &tiles);
        CHECK(tiles >= 12);
        // (All but exactly, as for the attractor pictures: a place on the very edge of a pixel can
        // be counted next door in one and not the other.)
        CHECK(differing(whole, pieces, 24) == 0);
        CHECK(differing(whole, pieces, 6) < 600 * 400 / 2000);
        CHECK(differing(whole, pieces, 2) < 600 * 400 / 100);

        // There is a picture there: some of it is lit, and not all of it.
        int lit = 0;
        for (size_t i = 0; i < whole.rgba.size(); i += 4)
            lit += std::max({whole.rgba[i], whole.rgba[i + 1], whole.rgba[i + 2]}) > 60 ? 1 : 0;
        CHECK(lit > 600 * 400 / 100);
        CHECK(lit < 600 * 400 * 9 / 10);

        // And it is the picture the window shows once it has finished building up.
        const uc::Image window = exporter.whole(scene, 600, 400);
        CHECK(differing(window, whole, 2) < 600 * 400 / 100);
    }
}

TEST_CASE("export: a Lyapunov fractal comes out the same in tiles as in one piece") {
    if (leftToAGraphicsCard()) return;
    // In chaos no two workings-out of a point agree to the last digit, a tile's and the whole
    // picture's included: the exponent measured over a few hundred goes differs by a few
    // hundredths, which is a few levels of colour. So these pictures are measured for long
    // enough (20,000 goes) that what is left of that is below one level, and then a tile must
    // match the whole as closely as any other module's.
    Exporter exporter("lyapunov");
    const int width = 600, height = 400;
    SUBCASE("the opening view, single precision") {
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["goes"] = 20000.0;
        int tiles = 0;
        const uc::Image tiled = exporter.tiled(scene, width, height, 1, 128, &tiles);
        CHECK(tiles == 20);
        checkMatch(exporter.whole(scene, width, height), tiled, 2);
    }
    SUBCASE("close in, double precision") {
        uc::Scene scene = exporter.module->defaultScene();
        scene.view = {3.8455, 3.8475, 0.006};  // a band of order with small swallows beside it
        scene.params["goes"] = 20000.0;
        checkMatch(exporter.whole(scene, width, height), exporter.tiled(scene, width, height, 1, 128), 2);
    }
    SUBCASE("smoothed, another sequence") {
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["sequence"] = 3.0;
        scene.params["goes"] = 20000.0;
        checkMatch(exporter.tiled(scene, width, height, 2, 2048), exporter.tiled(scene, width, height, 2, 160), 2);
    }
    SUBCASE("the goes chosen for the whole view are every tile's") {
        uc::Scene scene = exporter.module->defaultScene();
        scene.view = {3.8455, 3.8475, 0.006};
        const double chosen = exporter.module->effective(scene, "goes");
        CHECK(chosen > 600.0);
        const uc::Scene fixed = uc::withChoicesFixed(*exporter.module, scene);
        CHECK(fixed.param("goes", -1.0) == chosen);
        // A tile's shorter view would otherwise have been given more.
        uc::Scene tile = scene, fixedTile = fixed;
        tile.view.height /= 8.0;
        fixedTile.view.height /= 8.0;
        CHECK(exporter.module->effective(tile, "goes") > chosen);
        CHECK(exporter.module->effective(fixedTile, "goes") == chosen);
    }
}

TEST_CASE("export: a toy universe comes out the same in tiles as in one piece, at the same generation") {
    if (leftToAGraphicsCard()) return;
    Exporter exporter("universes");
    REQUIRE(exporter.module->smoothsItself());
    const int width = 600, height = 400;
    for (int family = 0; family < 3; ++family) {
        CAPTURE(family);
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["family"] = family;
        exporter.module->tidy(scene);
        scene.params["generation"] = 700.0;  // (more than one call's worth: the first tile is asked for again)
        // (Not a whole number of pixels to a cell, and off to one side: cell edges fall anywhere.)
        scene.view = {33.3, -12.7, 97.0};
        int tiles = 0;
        const uc::Image tiled = exporter.tiled(scene, width, height, 1, 128, &tiles);
        CHECK(tiles == 20);
        const uc::Image whole = exporter.whole(scene, width, height);
        // A cell's edge can fall a hair differently in a tile, which shows as a shade's difference
        // in the pixels along it: nowhere more.
        CHECK(differing(whole, tiled, 40) == 0);
        CHECK(differing(whole, tiled, 3) < width * height / 100);
        // There is a picture there.
        int brightest = 0, darkest = 765;
        for (size_t i = 0; i < whole.rgba.size(); i += 4) {
            const int sum = whole.rgba[i] + whole.rgba[i + 1] + whole.rgba[i + 2];
            brightest = std::max(brightest, sum);
            darkest = std::min(darkest, sum);
        }
        CHECK(brightest - darkest > 150);
    }
}

TEST_CASE("export: the bifurcation diagram comes out the same in tiles as in one piece") {
    if (leftToAGraphicsCard()) return;
    // A tile's runs are the very runs the whole picture would have had in those columns (they go by
    // their column in the whole picture), counted for as many goes and drawn as bright.
    Exporter exporter("bifurcation");
    REQUIRE(exporter.module->smoothsItself());
    const int width = 600, height = 400;
    for (int which = 0; which < 3; ++which) {
        CAPTURE(which);
        uc::Scene scene = exporter.module->defaultScene();
        // The opening view; a closer one, off to one side, coloured for order and chaos; a widened one.
        if (which == 1) {
            scene.view = {3.72, 0.31, 0.21};
            scene.params["colourBy"] = 1.0;
        } else if (which == 2) {
            scene.params["widen"] = 6.0;
            scene.view = {3.845 * 6.0, 0.39, 0.12};
            scene.params["viewWiden"] = 6.0;
        }
        exporter.module->tidy(scene);
        int tiles = 0;
        const uc::Image whole = exporter.tiled(scene, width, height, 1, 4096, &tiles);
        CHECK(tiles == 1);
        const uc::Image pieces = exporter.tiled(scene, width, height, 1, 160, &tiles);
        CHECK(tiles >= 12);
        // (All but exactly: a value on the very edge of a pixel can be counted next door in one and
        // not the other, since a tile works out where its own middle is.)
        CHECK(differing(whole, pieces, 8) < 6);
        CHECK(differing(whole, pieces, 2) < width * height / 200);
        int lit = 0;
        for (size_t i = 0; i < whole.rgba.size(); i += 4) lit += whole.rgba[i] > 60 ? 1 : 0;
        CHECK(lit > width * height / 20);
        CHECK(lit < width * height * 9 / 10);
        // And it is the picture the window shows once it has finished.
        const uc::Image window = exporter.whole(scene, width, height);
        CHECK(differing(window, whole, 1) == 0);
    }

    SUBCASE("a cobweb's lines are as thick in a tile as in the whole") {
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["show"] = 1.0;
        scene.params["logisticAt"] = 3.9;
        exporter.module->tidy(scene);
        int tiles = 0;
        const uc::Image pieces = exporter.tiled(scene, width, height, 1, 160, &tiles);
        CHECK(tiles >= 12);
        const uc::Image whole = exporter.whole(scene, width, height);
        CHECK(differing(whole, pieces, 3) == 0);
        int lit = 0;
        for (size_t i = 0; i < whole.rgba.size(); i += 4) lit += whole.rgba[i] > 60 ? 1 : 0;
        CHECK(lit > width * height / 100);
        CHECK(lit < width * height / 3);
    }
}

TEST_CASE("export: the forgeries come out the same in tiles as in one piece") {
    if (leftToAGraphicsCard()) return;
    Exporter exporter("forgeries");
    const int width = 600, height = 400;
    SUBCASE("each of the four pictures, as it opens") {
        const char* names[4] = {"the landscape", "the map", "the planet", "clouds"};
        for (int kind = 0; kind < 4; ++kind) {
            CAPTURE(names[kind]);
            uc::Scene scene = exporter.module->defaultScene();
            scene.params["kind"] = kind;
            exporter.module->tidy(scene);
            scene.view = exporter.module->openingView(scene);
            int tiles = 0;
            const uc::Image tiled = exporter.tiled(scene, width, height, 1, 128, &tiles);
            CHECK(tiles == 20);
            checkMatch(exporter.whole(scene, width, height), tiled, 3);
        }
    }
    SUBCASE("a small piece of the map: the colours are spread to suit the whole picture, not the tile") {
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["kind"] = 1;
        exporter.module->tidy(scene);
        scene.view = {1.0330425978498088, -0.42, 1e-6};
        checkMatch(exporter.whole(scene, width, height), exporter.tiled(scene, width, height, 1, 128), 3);
    }
    SUBCASE("a landscape of a small piece, smoothed") {
        uc::Scene scene = exporter.module->defaultScene();
        scene.params["patchX"] = 0.31;
        scene.params["patchY"] = -0.42;
        scene.params["patchSize"] = 0.01;
        checkMatch(exporter.tiled(scene, width, height, 2, 2048), exporter.tiled(scene, width, height, 2, 160), 3);
    }
}

TEST_CASE("export: a fractal flame comes out the same in tiles as in one piece") {
    if (leftToAGraphicsCard()) return;
    // As for the chaos game: every tile starts from the same points and throws the same dice.
    Exporter exporter("flames");
    REQUIRE(exporter.module->smoothsItself());
    for (int way : {0, 1}) {
        CAPTURE(way);
        uc::Scene scene = exporter.module->defaultScene();
        if (way == 1) {
            // Another flame, with arms, coloured by how often and not by the moves.
            exporter.module->pressed(scene, "surprise");
            scene.params["symmetry"] = 3.0;
            scene.params["colourBy"] = 1.0;
        }
        exporter.module->tidy(scene);
        scene.view = exporter.module->openingView(scene);
        int tiles = 0;
        const uc::Image whole = exporter.tiled(scene, 600, 400, 1, 4096, &tiles);
        CHECK(tiles == 1);
        const uc::Image pieces = exporter.tiled(scene, 600, 400, 1, 160, &tiles);
        CHECK(tiles >= 12);
        // (All but exactly: a point on the very edge of a pixel can be counted next door in one and
        // not the other, which shows in the faintest wisps, where a pixel has a point or two.)
        CHECK(differing(whole, pieces, 6) < 600 * 400 / 5000);
        CHECK(differing(whole, pieces, 24) == 0);

        // There is a picture there: some of it is lit, and most of it is not.
        int lit = 0;
        for (size_t i = 0; i < whole.rgba.size(); i += 4)
            lit += std::max({whole.rgba[i], whole.rgba[i + 1], whole.rgba[i + 2]}) > 60 ? 1 : 0;
        CHECK(lit > 600 * 400 / 100);
        CHECK(lit < 600 * 400 / 2);

        // And it is the picture the window shows once it has finished building up.
        const uc::Image window = exporter.whole(scene, 600, 400);
        CHECK(differing(window, whole, 1) == 0);

        // Brightness does something over the whole of its slider.
        const auto light = [](const uc::Image& image) {
            double sum = 0.0;
            for (size_t i = 0; i < image.rgba.size(); i += 4) sum += image.rgba[i] + image.rgba[i + 1] + image.rgba[i + 2];
            return sum;
        };
        double last = 0.0;
        for (double brightness : {0.1, 0.5, 1.0, 3.0, 10.0}) {
            CAPTURE(brightness);
            uc::Scene lit2 = scene;
            lit2.params["brightness"] = brightness;
            const double now = light(exporter.tiled(lit2, 600, 400, 1, 4096, &tiles));
            CHECK(now > last);
            last = now;
        }

        // Kept turning, the window carries its points on from the last frame's flame to this one's,
        // and does not place them afresh. What it then builds up is still the picture fresh points
        // make (which a saved picture's always are): not the same points, so not the same grain,
        // but the same light in every part of it.
        uc::Scene turning = scene;
        turning.params["turning"] = 1.0;
        turning.params["turn"] = 10.0;
        exporter.whole(turning, 600, 400);
        turning.params["turn"] = 11.0;
        const uc::Image carried = exporter.whole(turning, 600, 400);
        const uc::Image fresh = exporter.tiled(turning, 600, 400, 1, 4096, &tiles);
        CHECK(differing(carried, fresh, 0) > 0);
        double apart = 0.0, total = 0.0;
        for (int by = 0; by < 400; by += 20) {
            for (int bx = 0; bx < 600; bx += 20) {
                double one = 0.0, other = 0.0;
                for (int y = by; y < by + 20; ++y) {
                    for (int x = bx; x < bx + 20; ++x) {
                        const size_t at = (static_cast<size_t>(y) * 600 + x) * 4;
                        one += carried.rgba[at] + carried.rgba[at + 1] + carried.rgba[at + 2];
                        other += fresh.rgba[at] + fresh.rgba[at + 1] + fresh.rgba[at + 2];
                    }
                }
                apart += std::fabs(one - other);
                total += other;
            }
        }
        CAPTURE(apart / total);
        CHECK(apart < total * 0.01);
        MESSAGE("carried on against fresh: light apart by " << apart / total << " of the whole");
        // A saved picture of a turning flame is the same whatever the window was showing.
        CHECK(differing(exporter.tiled(turning, 600, 400, 1, 4096, &tiles), fresh, 0) == 0);
    }
}

TEST_CASE("export: a flame's colours go by the moves the point took") {
    // Three plain moves, each halving the plane towards a corner of a triangle (corners (0, 0),
    // (1, 0) and (0, 1)), with colours at the palette's start, middle and end; the palette runs
    // from red to blue. Every move pulls the point's colour half-way to its own. So in the half of
    // the triangle at the first corner (the last move was the red one) nothing is bluer than
    // half-way, and in the half at the third corner nothing is redder; and inside the first half,
    // the quarter the point reached from the blue corner is bluer than the quarter it reached
    // from the red one: the move before last counts too, for half as much.
    Exporter exporter("flames");
    uc::Scene scene = exporter.module->defaultScene();
    const double corners[3][2] = {{0.0, 0.0}, {1.0, 0.0}, {0.0, 1.0}};
    for (int i = 0; i < 5; ++i) {
        const std::string m = "m" + std::to_string(i + 1);
        scene.params[m + "a"] = 0.5;
        scene.params[m + "b"] = 0.0;
        scene.params[m + "c"] = 0.0;
        scene.params[m + "d"] = 0.5;
        scene.params[m + "e"] = i < 3 ? 0.5 * corners[i][0] : 0.0;
        scene.params[m + "f"] = i < 3 ? 0.5 * corners[i][1] : 0.0;
        scene.params[m + "chance"] = i < 3 ? 1.0 : 0.0;
        scene.params[m + "colour"] = i < 3 ? i / 2.0 : 0.0;
        scene.params[m + "first"] = 3.0;  // (a swirl, of which none is used)
        scene.params[m + "mix"] = 0.0;
    }
    scene.params["bend"] = 0.0;
    scene.colour.stops = {{0.0, 255, 40, 40}, {1.0, 40, 40, 255}};
    scene.colour.offset = 0.1;  // (clear of the join, where a palette goes round to its start)
    exporter.module->tidy(scene);
    scene.view = exporter.module->openingView(scene);
    const int width = 640, height = 360;
    const uc::Image image = exporter.whole(scene, width, height);

    // How blue the lit pixels are, on average, in the part of the plane a test picks out (0: red
    // as can be; 1: blue), and the bluest and reddest of them.
    struct Blue {
        double mean = 0.0, least = 1.0, most = 0.0;
        int lit = 0;
    };
    const auto blue = [&](const std::function<bool(double, double)>& part) {
        Blue found;
        for (int py = 0; py < height; ++py) {
            for (int px = 0; px < width; ++px) {
                const uc::Point2D at = uc::planeFromPixel(scene.view, width, height, px + 0.5, py + 0.5);
                if (!part(at.x, at.y)) continue;
                const size_t i = (static_cast<size_t>(py) * width + px) * 4;
                const double red = image.rgba[i], other = image.rgba[i + 2];
                if (red + other < 120.0) continue;  // not lit enough to say
                const double share = other / (red + other);
                found.mean += share;
                found.least = std::min(found.least, share);
                found.most = std::max(found.most, share);
                ++found.lit;
            }
        }
        if (found.lit > 0) found.mean /= found.lit;
        return found;
    };
    // (Each part is kept a little inside its edges, clear of pixels that straddle two parts.)
    const Blue redHalf = blue([](double x, double y) { return x > 0.01 && y > 0.01 && x + y < 0.47; });
    const Blue blueHalf = blue([](double x, double y) { return x > 0.01 && y > 0.53 && x + y < 0.99; });
    const Blue middleHalf = blue([](double x, double y) { return x > 0.53 && y > 0.01 && x + y < 0.99; });
    const Blue fromRed = blue([](double x, double y) { return x > 0.01 && y > 0.01 && x + y < 0.22; });
    const Blue fromBlue = blue([](double x, double y) { return x > 0.01 && y > 0.28 && x + y < 0.47; });
    REQUIRE(redHalf.lit > 500);
    REQUIRE(blueHalf.lit > 500);
    REQUIRE(fromRed.lit > 100);
    REQUIRE(fromBlue.lit > 100);
    CHECK(redHalf.most < 0.56);
    CHECK(blueHalf.least > 0.44);
    CHECK(redHalf.mean < middleHalf.mean - 0.1);
    CHECK(middleHalf.mean < blueHalf.mean - 0.1);
    CHECK(fromRed.mean < fromBlue.mean - 0.1);
    CHECK(fromRed.most < fromBlue.least + 0.05);
    MESSAGE("blue share: red corner's half " << redHalf.mean << ", middle " << middleHalf.mean << ", blue corner's " << blueHalf.mean
                                             << "; in the red half, reached from red " << fromRed.mean << ", from blue " << fromBlue.mean);
}

TEST_CASE("export: the Mandelbulb comes out the same in tiles as in one piece") {
    if (leftToAGraphicsCard()) return;
    // Its tiles all keep the one view and are each told which part of it they are (Frame::crop);
    // every pixel's line of sight is followed from the same camera, so a tile's pixels are the
    // whole picture's but for the last digit of where a line just catches or just misses an edge.
    Exporter exporter("mandelbulb");
    const int width = 600, height = 400;
    SUBCASE("the whole bulb") {
        const uc::Scene scene = exporter.module->defaultScene();
        int tiles = 0;
        const uc::Image tiled = exporter.tiled(scene, width, height, 1, 128, &tiles);
        CHECK(tiles == 20);
        const uc::Image whole = exporter.whole(scene, width, height);
        checkMatch(whole, tiled, 3);
        // There is a picture there: a good part of it is lit, and the corners are the backdrop.
        int lit = 0;
        for (size_t i = 0; i < whole.rgba.size(); i += 4) lit += whole.rgba[i] > 90 ? 1 : 0;
        CHECK(lit > width * height / 40);
        CHECK(whole.rgba[0] < 40);
    }
    SUBCASE("close to the surface, from a place the view circles") {
        uc::Scene scene = exporter.module->defaultScene();
        exporter.module->pressed(scene, "circle");
        exporter.module->tidy(scene);
        scene.view = exporter.module->firstView(scene);
        scene.view.height /= 12.0;
        scene.view.x += 20.0;
        checkMatch(exporter.whole(scene, width, height), exporter.tiled(scene, width, height, 1, 128), 3);
    }
    SUBCASE("smoothed, every tile is given the same goes") {
        // (Goes left to the program go by the picture's size, not the tile's, so that no tile
        // disagrees with its neighbour about how fine the surface is.)
        const uc::Scene scene = exporter.module->defaultScene();
        checkMatch(exporter.tiled(scene, width, height, 2, 2048), exporter.tiled(scene, width, height, 2, 160), 3);
    }
}
