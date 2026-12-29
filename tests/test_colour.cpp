// The colour settings, checked on the pictures they make.
#include "FieldCheck.h"

#include "core/Image.h"
#include "kit/Export.h"
#include "kit/FieldCanvas.h"

#include <algorithm>
#include <set>

namespace uc::modules {
void register_template(ModuleRegistry& registry);  // src/modules/_template
}

namespace {

struct Painter {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = nullptr;
    Painter() {
        uc::registerAllModules(registry);
        module = registry.find("mandelbrot");
        REQUIRE(module != nullptr);
    }

    // The finished picture of a scene, 160 x 90.
    uc::Image picture(const uc::Scene& scene, double colourPhase = 0.0) {
        uc::Image image;
        image.width = 160;
        image.height = 90;
        uc::Texture target = graphics.gpu.createTexture(image.width, image.height, DXGI_FORMAT_R8G8B8A8_UNORM);
        REQUIRE(static_cast<bool>(target));
        uc::Frame frame;
        frame.target = target.target.Get();
        frame.width = image.width;
        frame.height = image.height;
        frame.budgetSeconds = 1.0;
        frame.colourPhase = colourPhase;
        uc::Drawn drawn = uc::Drawn::Unfinished;
        for (int i = 0; i < 200 && drawn == uc::Drawn::Unfinished; ++i) drawn = module->render(context, scene, frame);
        REQUIRE(drawn == uc::Drawn::Finished);
        REQUIRE(graphics.shaders.lastError().empty());
        REQUIRE(graphics.gpu.read(target, image.rgba));
        return image;
    }
};

size_t colours(const uc::Image& image) {
    std::set<uint32_t> seen;
    for (size_t i = 0; i < image.rgba.size(); i += 4) seen.insert(image.rgba[i] | image.rgba[i + 1] << 8 | image.rgba[i + 2] << 16);
    return seen.size();
}

}  // namespace

TEST_CASE("colour: sliding the colours a whole loop changes nothing, and cycling is the same slide") {
    Painter painter;
    uc::Scene scene = painter.module->defaultScene();
    const uc::Image plain = painter.picture(scene);

    scene.colour.offset = 0.5;
    const uc::Image half = painter.picture(scene);
    CHECK(uc::compare(plain, half).mean > 5.0);  // half a loop along is a different picture

    CHECK(uc::compare(plain, painter.picture(scene, 0.5)).worst == 0);  // half and half again: back where it started
    CHECK(uc::compare(plain, painter.picture(scene, 3.5)).worst == 0);  // whole loops on top make no difference

    scene.colour.offset = 0.25;
    const uc::Image quarter = painter.picture(scene);
    scene.colour.offset = 0.0;
    CHECK(uc::compare(quarter, painter.picture(scene, 0.25)).worst == 0);   // cycled a quarter = offset a quarter
    CHECK(uc::compare(quarter, painter.picture(scene, -0.75)).worst == 0);  // and backwards three quarters
}

TEST_CASE("colour: every palette paints its own picture, and an unknown one paints the first") {
    Painter painter;
    uc::Scene scene = painter.module->defaultScene();
    std::vector<uc::Image> pictures;
    for (const uc::Palette& palette : uc::palettes()) {
        scene.colour.palette = palette.name;
        pictures.push_back(painter.picture(scene));
    }
    for (size_t i = 0; i < pictures.size(); ++i)
        for (size_t j = 0; j < i; ++j) {
            CAPTURE(uc::palettes()[i].name);
            CAPTURE(uc::palettes()[j].name);
            CHECK(uc::compare(pictures[i], pictures[j]).mean > 2.0);
        }
    scene.colour.palette = "One this version has not got";
    CHECK(uc::compare(pictures[0], painter.picture(scene)).worst == 0);
    scene.colour.palette.clear();
    CHECK(uc::compare(pictures[0], painter.picture(scene)).worst == 0);
    // Going back to an earlier palette really goes back (the palette picture on the card is replaced each time).
    scene.colour.palette = uc::palettes()[1].name;
    CHECK(uc::compare(pictures[1], painter.picture(scene)).worst == 0);
}

TEST_CASE("colour: colours of the user's own paint the picture, and follow each change") {
    Painter painter;
    uc::Scene scene = painter.module->defaultScene();
    const uc::Image builtIn = painter.picture(scene);
    // A built-in palette's stops, given as the user's own, are the same picture exactly.
    scene.colour.palette = "A copy";
    scene.colour.stops = uc::defaultPalette().stops;
    CHECK(uc::compare(builtIn, painter.picture(scene)).worst == 0);
    // One colour changed is a different picture, though the name is the same...
    scene.colour.stops[2].red = 255;
    scene.colour.stops[2].green = 0;
    scene.colour.stops[2].blue = 255;
    const uc::Image changed = painter.picture(scene);
    CHECK(uc::compare(builtIn, changed).mean > 1.0);
    // ...and changing it back is the first picture again.
    scene.colour.stops = uc::defaultPalette().stops;
    CHECK(uc::compare(builtIn, painter.picture(scene)).worst == 0);
    // Without the stops the name alone means nothing this version knows: the first palette.
    scene.colour.stops.clear();
    CHECK(uc::compare(builtIn, painter.picture(scene)).worst == 0);
}

TEST_CASE("colour: lowering smoothness separates the colours into bands") {
    Painter painter;
    uc::Scene scene = painter.module->defaultScene();
    const uc::Image smooth = painter.picture(scene);
    scene.colour.smoothness = 0.0;
    const uc::Image bands = painter.picture(scene);
    scene.colour.smoothness = 0.5;
    const uc::Image between = painter.picture(scene);

    // One flat colour per whole step: no more colours than there are steps (and black for the inside).
    const double steps = painter.module->effective(scene, "iterations");
    CHECK(colours(bands) <= static_cast<size_t>(steps) + 1);
    CHECK(colours(bands) >= 8);
    CAPTURE(colours(smooth));
    CAPTURE(colours(bands));
    CAPTURE(colours(between));
    CHECK(colours(smooth) > colours(bands) * 2);
    CHECK(colours(between) > colours(bands));
    // Halfway is nearer to each end than the ends are to each other.
    const double ends = uc::compare(smooth, bands).mean;
    CHECK(ends > 0.5);
    CHECK(uc::compare(smooth, between).mean < ends);
    CHECK(uc::compare(bands, between).mean < ends);
}

TEST_CASE("colour: stretch spreads the colours, and numbers out of range act as the nearest allowed") {
    Painter painter;
    uc::Scene scene = painter.module->defaultScene();
    const uc::Image plain = painter.picture(scene);

    // Stretched wide, neighbouring pixels differ less: the same picture in fewer colours.
    scene.colour.stretch = 8.0;
    const uc::Image wide = painter.picture(scene);
    CHECK(uc::compare(plain, wide).mean > 2.0);
    CHECK(colours(wide) < colours(plain));
    scene.colour.stretch = 0.25;
    CHECK(colours(painter.picture(scene)) > colours(wide));

    scene.colour.stretch = uc::ColourSettings::kWidest;
    const uc::Image widest = painter.picture(scene);
    scene.colour.stretch = 1e9;
    CHECK(uc::compare(widest, painter.picture(scene)).worst == 0);
    scene.colour.stretch = 0.0;  // not a division by nought: the narrowest allowed
    const uc::Image narrow = painter.picture(scene);
    scene.colour.stretch = uc::ColourSettings::kNarrowest;
    CHECK(uc::compare(narrow, painter.picture(scene)).worst == 0);
    scene.colour.stretch = std::nan("");
    CHECK(uc::compare(plain, painter.picture(scene)).worst == 0);
}

TEST_CASE("colour: lit from one side, the slopes that face the light are the bright ones") {
    Painter painter;
    REQUIRE(painter.module->canBeLit());
    uc::Scene scene = painter.module->defaultScene();
    const uc::Image plain = painter.picture(scene);
    // How bright a band of the picture's columns is, all told.
    const auto brightness = [](const uc::Image& image, int from, int to) {
        long sum = 0;
        for (int y = 0; y < image.height; ++y)
            for (int x = from; x < to; ++x)
                for (int c = 0; c < 3; ++c) sum += image.rgba[(static_cast<size_t>(y) * image.width + x) * 4 + c];
        return sum;
    };

    // Unlit, where the light stands makes no difference at all.
    scene.colour.light = 10.0;
    scene.colour.lightHeight = 20.0;
    CHECK(uc::compare(plain, painter.picture(scene)).worst == 0);

    // The ground rises towards the set from every side. West of the set (the picture's left
    // edge) it therefore faces west: light from the left brightens it, light from the right
    // darkens it; east of the set, the other way about.
    scene.colour.relief = 0.8;
    scene.colour.lightHeight = 30.0;
    scene.colour.light = 180.0;
    const uc::Image fromLeft = painter.picture(scene);
    scene.colour.light = 0.0;
    const uc::Image fromRight = painter.picture(scene);
    CHECK(uc::compare(plain, fromLeft).mean > 1.0);
    CHECK(uc::compare(fromLeft, fromRight).mean > 1.0);
    const int width = plain.width;
    CHECK(brightness(fromLeft, 0, 24) > brightness(plain, 0, 24));
    CHECK(brightness(fromRight, 0, 24) < brightness(plain, 0, 24));
    CHECK(brightness(fromRight, width - 24, width) > brightness(plain, width - 24, width));
    CHECK(brightness(fromLeft, width - 24, width) < brightness(plain, width - 24, width));
    // Likewise up and down: the top rows face up.
    const auto rows = [](const uc::Image& image, int from, int to) {
        long sum = 0;
        for (int y = from; y < to; ++y)
            for (int x = 0; x < image.width; ++x)
                for (int c = 0; c < 3; ++c) sum += image.rgba[(static_cast<size_t>(y) * image.width + x) * 4 + c];
        return sum;
    };
    scene.colour.light = 90.0;
    const uc::Image fromAbove = painter.picture(scene);
    scene.colour.light = 270.0;
    const uc::Image fromBelow = painter.picture(scene);
    CHECK(rows(fromAbove, 0, 12) > rows(plain, 0, 12));
    CHECK(rows(fromBelow, 0, 12) < rows(plain, 0, 12));
    CHECK(rows(fromBelow, plain.height - 12, plain.height) > rows(plain, plain.height - 12, plain.height));

    // The set itself has no height to light: what was black is black.
    size_t black = 0;
    for (size_t i = 0; i < plain.rgba.size(); i += 4) {
        if (plain.rgba[i] + plain.rgba[i + 1] + plain.rgba[i + 2] != 0) continue;
        ++black;
        CHECK(fromLeft.rgba[i] + fromLeft.rgba[i + 1] + fromLeft.rgba[i + 2] == 0);
    }
    CHECK(black > 500);

    // A light less strong changes the picture less. Under a light nearly overhead, which side
    // it is on matters little. A whole turn of the light is no turn; numbers out of range act
    // as the nearest allowed.
    scene.colour.light = 180.0;
    scene.colour.relief = 0.2;
    CHECK(uc::compare(plain, painter.picture(scene)).mean < uc::compare(plain, fromLeft).mean * 0.5);
    scene.colour.relief = 0.8;
    scene.colour.lightHeight = uc::ColourSettings::kHighestLight;
    const uc::Image highLeft = painter.picture(scene);
    scene.colour.light = 0.0;
    CHECK(uc::compare(highLeft, painter.picture(scene)).mean < uc::compare(fromLeft, fromRight).mean * 0.5);
    scene.colour.light = 180.0;
    scene.colour.lightHeight = 30.0;
    scene.colour.light = 180.0 + 360.0;
    CHECK(uc::compare(fromLeft, painter.picture(scene)).worst == 0);
    scene.colour.light = 180.0;
    scene.colour.relief = 7.0;
    const uc::Image most = painter.picture(scene);
    scene.colour.relief = 1.0;
    CHECK(uc::compare(most, painter.picture(scene)).worst == 0);
    scene.colour.relief = std::nan("");
    CHECK(uc::compare(plain, painter.picture(scene)).worst == 0);
    scene.colour.relief = 0.8;
    scene.colour.lightHeight = -40.0;
    const uc::Image lowest = painter.picture(scene);
    scene.colour.lightHeight = uc::ColourSettings::kLowestLight;
    CHECK(uc::compare(lowest, painter.picture(scene)).worst == 0);

    // A module whose picture is not a number per pixel is not lit, and says so.
    CHECK_FALSE(painter.registry.find("attractors")->canBeLit());
    CHECK(painter.registry.find("roots")->canBeLit());
    CHECK(painter.registry.find("lyapunov")->canBeLit());
}

TEST_CASE("colour: a picture drawn twice as large is lit the same") {
    // Slopes go by the whole picture, not by the pixel. Shown on rings round the origin (the
    // template module's field: a cone, smooth all over), where the larger picture averaged down
    // is the smaller one but for the light, if the light is wrong.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::modules::register_template(registry);
    uc::Module* module = registry.find("template");
    REQUIRE(module != nullptr);
    REQUIRE(module->canBeLit());
    uc::Scene scene = module->defaultScene();
    scene.params["ringSpacing"] = 0.01;
    scene.colour.stretch = 0.25;
    module->tidy(scene);
    const auto drawn = [&](int width, int height) {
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
        uc::Drawn result = uc::Drawn::Unfinished;
        for (int i = 0; i < 200 && result == uc::Drawn::Unfinished; ++i) result = module->render(context, scene, frame);
        REQUIRE(result == uc::Drawn::Finished);
        REQUIRE(graphics.gpu.read(target, image.rgba));
        return image;
    };
    const auto halved = [](const uc::Image& large) {
        uc::Image down;
        down.width = large.width / 2;
        down.height = large.height / 2;
        down.rgba.resize(static_cast<size_t>(down.width) * down.height * 4);
        uc::averageDown(large.rgba.data(), large.width, 2, down.rgba.data(), down.width * 4, down.width, down.height);
        return down;
    };
    const uc::Image plain = drawn(160, 90), plainLarge = halved(drawn(320, 180));
    scene.colour.relief = 0.8;
    scene.colour.light = 180.0;
    scene.colour.lightHeight = 30.0;
    const uc::Image lit = drawn(160, 90), litLarge = halved(drawn(320, 180));
    // The light is a large part of this picture...
    const double light = uc::compare(plain, lit).mean;
    CHECK(light > 12.0);
    // ...and the two sizes agree on it as nearly as they agree with no light at all.
    const double plainApart = uc::compare(plain, plainLarge).mean, litApart = uc::compare(lit, litLarge).mean;
    MESSAGE("the light changes the picture by " << light << "; two sizes apart " << plainApart << " plain, " << litApart << " lit");
    CHECK(litApart < plainApart + light * 0.04);
}

TEST_CASE("colour: a rough picture is lit block by block, and as the sharp one is") {
    // The canvas itself, with the template's rings: a rough field as a moving view gets it,
    // then coloured.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    struct {
        float ringSpacing = 0.01f;
        float spare[3] = {0.0f, 0.0f, 0.0f};
    } constants;
    const int width = 160, height = 96;
    uc::FieldJob job;
    job.view = {0.3, 0.2, 3.0};
    job.width = width;
    job.height = height;
    job.shader = graphics.shaders.pixel("modules/_template/field.hlsl");
    job.constants = &constants;
    job.constantsBytes = sizeof(constants);
    job.settings = 1;
    job.costPerPixel = 1.0;
    job.colour.stretch = 0.25;
    uc::Texture target = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(static_cast<bool>(target));
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = width;
    frame.height = height;
    frame.budgetSeconds = 5.0;
    uc::FieldCanvas canvas;
    const auto shown = [&]() {
        uc::Image image;
        image.width = width;
        image.height = height;
        REQUIRE(canvas.showAgain(context, job, frame) == uc::Drawn::Unfinished);
        REQUIRE(graphics.gpu.read(target, image.rgba));
        return image;
    };
    const auto sharp = [&]() {
        uc::Image image;
        image.width = width;
        image.height = height;
        uc::Drawn result = uc::Drawn::Unfinished;
        for (int i = 0; i < 200 && result == uc::Drawn::Unfinished; ++i) result = canvas.render(context, job, frame);
        REQUIRE(result == uc::Drawn::Finished);
        REQUIRE(graphics.gpu.read(target, image.rgba));
        return image;
    };
    // How many blocks of the picture are not one colour all over.
    const auto mottled = [&](const uc::Image& image, int block) {
        int count = 0;
        for (int by = 0; by < height; by += block)
            for (int bx = 0; bx < width; bx += block) {
                bool same = true;
                const uint8_t* first = &image.rgba[(static_cast<size_t>(by) * width + bx) * 4];
                for (int y = by; y < by + block && same; ++y)
                    for (int x = bx; x < bx + block && same; ++x)
                        same = std::equal(first, first + 3, &image.rgba[(static_cast<size_t>(y) * width + x) * 4]);
                if (!same) ++count;
            }
        return count;
    };
    job.colour.light = 180.0;
    job.colour.lightHeight = 30.0;
    const uc::Image sharpPlain = sharp();
    job.colour.relief = 0.8;
    const uc::Image sharpLit = sharp();
    REQUIRE(uc::compare(sharpPlain, sharpLit).mean > 12.0);
    CHECK(mottled(sharpLit, 4) > width * height / 16 / 2);

    // Rough pictures of several coarsenesses, one after another (the canvas's own choice of
    // the next coarseness has nothing to do with the blocks that lie in the field).
    std::vector<float> field;
    for (const int block : {4, 2, 8}) {
        CAPTURE(block);
        job.colour.relief = 0.0;
        REQUIRE(canvas.renderField(context, job, field, block));
        const uc::Image roughPlain = shown();
        job.colour.relief = 0.8;
        const uc::Image roughLit = shown();
        // Every block is one colour: lit whole, not edged.
        CHECK(mottled(roughPlain, block) == 0);
        CHECK(mottled(roughLit, block) == 0);
        // And the light on it is the sharp picture's: the rough picture is no further from the
        // sharp one lit than it is unlit, give or take.
        const double plainApart = uc::compare(roughPlain, sharpPlain).mean, litApart = uc::compare(roughLit, sharpLit).mean;
        MESSAGE("blocks of " << block << ": rough and sharp apart " << plainApart << " plain, " << litApart << " lit");
        CHECK(uc::compare(roughPlain, roughLit).mean > 8.0);
        CHECK(litApart < plainApart * 1.5 + 2.0);
    }
    // Sharp again, it is the sharp picture again.
    CHECK(uc::compare(sharp(), sharpLit).worst == 0);
}

TEST_CASE("colour: lit in bands, and in groups") {
    // In bands the ground is a staircase: level treads, which the light leaves as they were,
    // and risers, which it does not.
    Painter painter;
    uc::Scene scene = painter.module->defaultScene();
    scene.colour.smoothness = 0.0;
    const uc::Image bands = painter.picture(scene);
    scene.colour.relief = 0.8;
    scene.colour.light = 180.0;
    scene.colour.lightHeight = 30.0;
    const uc::Image litBands = painter.picture(scene);
    size_t changed = 0, coloured = 0;
    for (size_t i = 0; i < bands.rgba.size(); i += 4) {
        if (bands.rgba[i] + bands.rgba[i + 1] + bands.rgba[i + 2] != 0) ++coloured;
        if (!std::equal(&bands.rgba[i], &bands.rgba[i] + 3, &litBands.rgba[i])) ++changed;
    }
    CAPTURE(changed);
    CAPTURE(coloured);
    CHECK(changed > coloured / 50);
    CHECK(changed < coloured * 3 / 4);

    // A field in groups (Newton's roots: which root, and how many steps) is lit within each
    // group. Where two groups meet their numbers are far apart, which is no cliff: a pixel
    // there is not made black or white by it.
    uc::Module* roots = painter.registry.find("roots");
    REQUIRE(roots != nullptr);
    painter.module = roots;
    uc::Scene basins = roots->defaultScene();
    const uc::Image plain = painter.picture(basins);
    basins.colour.relief = 0.8;
    basins.colour.light = 180.0;
    basins.colour.lightHeight = 30.0;
    const uc::Image lit = painter.picture(basins);
    basins.colour.light = 0.0;
    const uc::Image litFromRight = painter.picture(basins);
    CHECK(uc::compare(plain, lit).mean > 1.0);
    CHECK(uc::compare(lit, litFromRight).mean > 1.0);
    const auto brightnessAt = [](const uc::Image& image, size_t i) { return image.rgba[i] + image.rgba[i + 1] + image.rgba[i + 2]; };
    size_t extremes = 0, plainExtremes = 0;
    for (size_t i = 0; i < plain.rgba.size(); i += 4) {
        if (brightnessAt(plain, i) < 12 || brightnessAt(plain, i) > 3 * 250) ++plainExtremes;
        if (brightnessAt(lit, i) < 12 || brightnessAt(lit, i) > 3 * 250) ++extremes;
    }
    CAPTURE(extremes);
    CAPTURE(plainExtremes);
    CHECK(extremes <= plainExtremes + plain.rgba.size() / 4 / 100);
}

TEST_CASE("colour: the light is tidied, compared and mixed like the other colour settings") {
    uc::ColourSettings a;
    CHECK(a.relief == 0.0);
    uc::ColourSettings b = a;
    b.relief = 0.5;
    CHECK(a != b);
    b = a;
    b.light = 90.0;
    CHECK(a != b);
    uc::ColourSettings wild;
    wild.relief = -3.0;
    wild.light = -90.0;
    wild.lightHeight = 500.0;
    const uc::ColourSettings tidy = uc::tidied(wild);
    CHECK(tidy.relief == 0.0);
    CHECK(tidy.light == 270.0);
    CHECK(tidy.lightHeight == uc::ColourSettings::kHighestLight);
    wild.light = std::nan("");
    wild.lightHeight = std::nan("");
    CHECK(uc::tidied(wild).light == 135.0);
    CHECK(uc::tidied(wild).lightHeight == 40.0);

    // Mixed: the light swings the short way round (350 to 10 degrees by way of 0), and a
    // picture that is not lit takes the lit one's light as it fades in.
    uc::ColourSettings from, to;
    from.relief = 0.4, from.light = 350.0, from.lightHeight = 20.0;
    to.relief = 0.8, to.light = 10.0, to.lightHeight = 60.0;
    uc::ColourSettings half = uc::blended(from, to, 0.5);
    CHECK(half.relief == doctest::Approx(0.6));
    CHECK((half.light < 1e-9 || half.light > 360.0 - 1e-9));
    CHECK(half.lightHeight == doctest::Approx(40.0));
    CHECK(uc::blended(from, to, 0.25).light == doctest::Approx(355.0));
    CHECK(uc::blended(from, to, 0.0) == from);
    CHECK(uc::blended(from, to, 1.0) == to);
    from.relief = 0.0;
    half = uc::blended(from, to, 0.5);
    CHECK(half.relief == doctest::Approx(0.4));
    CHECK(half.light == doctest::Approx(10.0));
    CHECK(half.lightHeight == doctest::Approx(60.0));
    from.relief = 0.4;
    to.relief = 0.0;
    half = uc::blended(from, to, 0.5);
    CHECK(half.relief == doctest::Approx(0.2));
    CHECK(half.light == doctest::Approx(350.0));
}
