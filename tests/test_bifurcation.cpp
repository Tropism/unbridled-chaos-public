// The bifurcation diagram: the rules' sums, the landmarks the notes pages speak of (worked out here,
// not taken on trust), the picture the graphics card counts against the same thing counted on the
// processor, and how the module looks after its two pictures and their views.
#include "FieldCheck.h"
#include "Heavy.h"
#include "bifurcation/Maps.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace uc::modules::bifurcation;

namespace {

uc::Module* bifurcation(uc::ModuleRegistry& registry) {
    uc::registerAllModules(registry);
    uc::Module* module = registry.find("bifurcation");
    REQUIRE(module != nullptr);
    return module;
}

// The rule applied n times to its turning point, less the turning point: zero at a setting where
// the turning point is on a cycle of n (a "superstable" setting, the easiest kind to pin down).
double comesBack(int map, double p, int n) {
    double x = 0.5;
    for (int i = 0; i < n; ++i) x = apply(map, p, x);
    return x - 0.5;
}

// The first such setting above `from`.
double superstable(int map, int n, double from, double to) {
    const int steps = 200000;
    double a = from, fa = comesBack(map, a, n);
    for (int i = 1; i <= steps; ++i) {
        double b = from + (to - from) * i / steps;
        const double fb = comesBack(map, b, n);
        if (fa * fb < 0.0) {
            for (int k = 0; k < 80; ++k) {
                const double middle = 0.5 * (a + b), fm = comesBack(map, middle, n);
                if (fa * fm <= 0.0) {
                    b = middle;
                } else {
                    a = middle;
                    fa = fm;
                }
            }
            return 0.5 * (a + b);
        }
        a = b;
        fa = fb;
    }
    return 0.0;
}

// A picture drawn the ordinary way, as the window does: asked again until it says it is finished.
std::vector<uint8_t> drawn(uc::Module& module, uc::RenderContext& context, const uc::Texture& target, const uc::Scene& scene,
                           bool moving = false, uc::Drawn* answer = nullptr) {
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = target.width;
    frame.height = target.height;
    frame.budgetSeconds = moving ? 0.004 : 1.0;
    frame.moving = moving;
    uc::Drawn result = uc::Drawn::Unfinished;
    for (int i = 0; i < (moving ? 1 : 500) && result == uc::Drawn::Unfinished; ++i) result = module.render(context, scene, frame);
    if (answer) *answer = result;
    std::vector<uint8_t> rgba;
    REQUIRE(context.gpu.read(target, rgba));
    return rgba;
}

int lit(const std::vector<uint8_t>& rgba) {
    int count = 0;
    for (size_t i = 0; i < rgba.size(); i += 4) count += rgba[i] > 60 ? 1 : 0;
    return count;
}

int differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int by) {
    REQUIRE(a.size() == b.size());
    int count = 0;
    for (size_t i = 0; i < a.size(); i += 4)
        if (std::abs(a[i] - b[i]) > by || std::abs(a[i + 1] - b[i + 1]) > by || std::abs(a[i + 2] - b[i + 2]) > by) ++count;
    return count;
}

}  // namespace

TEST_CASE("bifurcation: each rule's sum, at a value worked out by hand") {
    CHECK(apply(kLogistic, 3.2, 0.25) == doctest::Approx(0.6));                    // 3.2 x 0.25 x 0.75
    CHECK(apply(kSine, 0.9, 0.25) == doctest::Approx(0.9 * std::sqrt(0.5)));       // 0.9 sin(pi / 4)
    CHECK(apply(kTent, 1.5, 0.25) == doctest::Approx(0.375));                      // below a half: 1.5 x 0.25
    CHECK(apply(kTent, 1.5, 0.75) == doctest::Approx(0.375));                      // above: 1.5 x (1 - 0.75)
    CHECK(apply(kQuadratic, -1.0, 0.5) == doctest::Approx(-0.75));                 // 0.25 - 1
    CHECK(apply(kCubic, 2.0, 0.5) == doctest::Approx(0.75));                       // 2 x 0.5 x (1 - 0.25)
    CHECK(apply(kCubic, 2.0, -0.5) == doctest::Approx(-apply(kCubic, 2.0, 0.5)));  // the cubic rule is its own mirror image

    // The sine is a sum of powers (as it has to be on the card): good to the last digit or two.
    double worst = 0.0;
    for (int i = 0; i <= 1000; ++i) worst = std::max(worst, std::fabs(sinPi(i / 1000.0) - std::sin(kPi * i / 1000.0)));
    CHECK(worst < 2e-15);

    // Outside the settings a rule is followed for, and once a value has flown off, there is nothing.
    for (int map = 0; map < kMaps; ++map) {
        CAPTURE(map);
        const MapInfo& info = mapInfo(map);
        CHECK(apply(map, info.most + 0.01, 0.3) == kAway);
        CHECK(apply(map, info.least - 0.01, 0.3) == kAway);
        CHECK(apply(map, info.example, kAway) == kAway);
        CHECK(apply(map, info.example, std::nan("")) == kAway);
        // The slope is the slope: against the rule itself a little to either side.
        for (const double x : {0.13, 0.31, 0.72}) {
            const double h = 1e-6, measured = (apply(map, info.example, x + h) - apply(map, info.example, x - h)) / (2.0 * h);
            CHECK(slope(map, info.example, x) == doctest::Approx(measured).epsilon(1e-6));
        }
        // The diagram opens on settings the rule is followed for, and runs started anywhere they may
        // start stay in the values the opening view shows.
        CHECK(info.low >= info.least);
        CHECK(info.high <= info.most + 0.01);
        CHECK(shareWithin(map, info.low, info.high, info.bottom, info.top) == 1.0);
        CHECK((info.example >= info.least && info.example <= info.most));
    }
}

TEST_CASE("bifurcation: the logistic map's landmarks, as the notes give them") {
    // One value up to r = 3...
    const Fate one = fateOf(kLogistic, 2.8, 0.3);
    CHECK(one.period == 1);
    REQUIRE(one.cycle.size() == 1);
    CHECK(one.cycle[0] == doctest::Approx(1.0 - 1.0 / 2.8));
    CHECK(one.lyapunov == doctest::Approx(std::log(0.8)).epsilon(0.001));  // the slope there is 2 - r
    CHECK(fateOf(kLogistic, 2.99, 0.3).period == 1);
    // ...two from there to 1 + the square root of 6 (3.44949)...
    CHECK(fateOf(kLogistic, 3.01, 0.3).period == 2);
    const Fate two = fateOf(kLogistic, 3.2, 0.3);
    REQUIRE(two.cycle.size() == 2);
    CHECK(two.cycle[0] == doctest::Approx((4.2 - std::sqrt(0.2 * 4.2)) / 6.4));
    CHECK(two.cycle[1] == doctest::Approx((4.2 + std::sqrt(0.2 * 4.2)) / 6.4));
    CHECK(1.0 + std::sqrt(6.0) == doctest::Approx(3.44949).epsilon(1e-6));
    CHECK(fateOf(kLogistic, 3.449, 0.3).period == 2);
    CHECK(fateOf(kLogistic, 3.45, 0.3).period == 4);
    // ...then four, eight, sixteen, faster and faster...
    CHECK(fateOf(kLogistic, 3.5, 0.3).period == 4);
    CHECK(fateOf(kLogistic, 3.55, 0.3).period == 8);
    CHECK(fateOf(kLogistic, 3.566, 0.3).period == 16);
    // ...and chaos beyond about 3.56995.
    CHECK(fateOf(kLogistic, 3.6, 0.3).period == 0);
    CHECK(fateOf(kLogistic, 3.6, 0.3).lyapunov > 0.1);
    CHECK(fateOf(kLogistic, 3.9, 0.3).lyapunov > 0.4);
    // The window of three opens at 1 + the square root of 8 (3.82843): chaos just below, a cycle of three above.
    CHECK(1.0 + std::sqrt(8.0) == doctest::Approx(3.82843).epsilon(1e-6));
    CHECK(fateOf(kLogistic, 3.828, 0.3).lyapunov > 0.1);
    CHECK(fateOf(kLogistic, 3.8285, 0.3).period == 3);
    CHECK(fateOf(kLogistic, 3.83, 0.3).period == 3);
    // At r = 4 the Lyapunov exponent is the logarithm of 2: nearby runs part twice as far each go.
    CHECK(fateOf(kLogistic, 4.0, 0.3).lyapunov == doctest::Approx(std::log(2.0)).epsilon(0.01));
    // Below r = 1 the value dies away to nothing; beyond 4 it flies off.
    const Fate none = fateOf(kLogistic, 0.5, 0.3);
    CHECK(none.period == 1);
    CHECK(none.cycle[0] == doctest::Approx(0.0));
    CHECK(apply(kLogistic, 4.01, 0.5) == kAway);
}

TEST_CASE("bifurcation: Feigenbaum's number comes out of the logistic map and the sine map alike") {
    // The settings at which the turning point is on a cycle of 1, 2, 4, 8, ... crowd together, each gap
    // the same number of times smaller than the last: 4.669201609..., whichever of the two rules it is.
    const double delta = 4.669201609;
    for (const int map : {kLogistic, kSine}) {
        CAPTURE(map);
        const double low = map == kLogistic ? 1.9 : 0.45, high = map == kLogistic ? 3.57 : 0.8656;
        double at[7], from = low;
        for (int k = 0; k < 7; ++k) {
            at[k] = superstable(map, 1 << k, from, high);
            REQUIRE(at[k] > from);
            from = at[k] + 1e-7;
        }
        CHECK((at[4] - at[3]) / (at[5] - at[4]) == doctest::Approx(delta).epsilon(0.002));
        CHECK((at[5] - at[4]) / (at[6] - at[5]) == doctest::Approx(delta).epsilon(0.001));
        if (map == kLogistic) {
            CHECK(at[0] == doctest::Approx(2.0));
            CHECK(at[1] == doctest::Approx(1.0 + std::sqrt(5.0)));
        }
        // His second number, how fast the forks shrink upwards: at each of those settings, how far
        // the nearest value of the cycle is from the turning point (it is half way round).
        double gap[7] = {};
        for (int k = 1; k <= 6; ++k) gap[k] = std::fabs(comesBack(map, at[k], 1 << (k - 1)));
        CHECK(gap[4] / gap[5] == doctest::Approx(2.5029).epsilon(0.004));
        CHECK(gap[5] / gap[6] == doctest::Approx(2.5029).epsilon(0.002));
    }
}

TEST_CASE("bifurcation: the other rules' characters") {
    // The tent map never settles into a cycle above 1: its slope is r everywhere, so its Lyapunov
    // exponent is the logarithm of r, and that is above 0.
    for (const double r : {1.2, 1.5, 2.0}) {
        const Fate fate = fateOf(kTent, r, 0.3);
        CHECK(fate.period == 0);
        CHECK(fate.lyapunov == doctest::Approx(std::log(r)).epsilon(0.001));
    }
    CHECK(fateOf(kTent, 0.5, 0.3).period == 1);
    // Its values keep to bands, which join in pairs as r grows: the last two into one at the square root of 2.
    const auto bands = [](double r) {
        // (Bins fine enough for the narrowest gap: at r = 1.07 the eight bands all lie between 0.497 and 0.535.)
        const double bins = 400000.0;
        std::vector<bool> visited(static_cast<size_t>(bins), false);
        double x = 0.3;
        for (int i = 0; i < 5000; ++i) x = apply(kTent, r, x);
        for (int i = 0; i < 20000000; ++i) {
            x = apply(kTent, r, x);
            visited[static_cast<size_t>(std::min(std::max(x, 0.0), 0.999999) * bins)] = true;
        }
        int count = 0;
        for (size_t i = 0; i < visited.size(); ++i) count += visited[i] && (i == 0 || !visited[i - 1]) ? 1 : 0;
        return count;
    };
    CHECK(bands(1.5) == 1);
    CHECK(bands(1.42) == 1);
    CHECK(bands(1.40) == 2);
    CHECK(bands(1.25) == 2);
    CHECK(bands(1.15) == 4);
    CHECK(bands(1.07) == 8);
    // (And the logistic map's forks have piled up by r = 3.56995, which is c = -1.401 in Mandelbrot's rule.)
    CHECK(3.569946 / 2.0 - 3.569946 * 3.569946 / 4.0 == doctest::Approx(-1.401155).epsilon(1e-5));

    // Mandelbrot's rule on the real line is the logistic map in other clothes: with z = r (1/2 - x)
    // and c = r/2 - r r/4, a go of one is a go of the other.
    for (const double r : {1.0, 2.7, 3.2, 3.83, 4.0}) {
        const double c = r / 2.0 - r * r / 4.0;
        double x = 0.3, z = r * (0.5 - x);
        for (int i = 0; i < 20; ++i) {
            x = apply(kLogistic, r, x);
            z = apply(kQuadratic, c, z);
            CHECK(z == doctest::Approx(r * (0.5 - x)).epsilon(1e-6));
        }
    }
    CHECK(4.0 / 2.0 - 16.0 / 4.0 == -2.0);  // r = 4 is c = -2: the tip of the Mandelbrot set
    CHECK(3.0 / 2.0 - 9.0 / 4.0 == -0.75);  // r = 3 is c = -3/4: where the big disc meets the heart
    CHECK(fateOf(kQuadratic, -0.5, 0.1).period == 1);
    CHECK(fateOf(kQuadratic, -1.0, 0.1).period == 2);
    CHECK(fateOf(kQuadratic, -1.3, 0.1).period == 4);
    CHECK(fateOf(kQuadratic, -1.76, 0.1).period == 3);  // the small copy of the set on the spike
    CHECK(fateOf(kQuadratic, -2.0, 0.1).lyapunov == doctest::Approx(std::log(2.0)).epsilon(0.01));
    CHECK(fateOf(kQuadratic, 0.3, 0.1).away);

    // The cubic map has two answers, mirror images, and which a run gets goes by where it starts.
    const Fate above = fateOf(kCubic, 1.5, 0.3), below = fateOf(kCubic, 1.5, -0.3);
    REQUIRE(above.cycle.size() == 1);
    REQUIRE(below.cycle.size() == 1);
    CHECK(above.cycle[0] == doctest::Approx(std::sqrt(1.0 - 1.0 / 1.5)));
    CHECK(below.cycle[0] == doctest::Approx(-above.cycle[0]));
    CHECK(fateOf(kCubic, 0.5, 0.3).cycle[0] == doctest::Approx(0.0));  // below r = 1 there is one answer, nothing
    CHECK(fateOf(kCubic, 2.1, 0.3).period == 2);                       // each then doubles on its own
    CHECK(fateOf(kCubic, 2.25, 0.3).period == 4);
    CHECK(fateOf(kCubic, 2.4, 0.3).lyapunov > 0.1);
    CHECK(fateOf(kCubic, 2.7, 0.3).away);
    CHECK(mapInfo(kCubic).most == doctest::Approx(1.5 * std::sqrt(3.0)).epsilon(1e-4));  // where the two meet, and the rule gives out

    // The sine map: one value, then doubling, then chaos, in the same order as the logistic map.
    CHECK(fateOf(kSine, 0.7, 0.3).period == 1);
    CHECK(fateOf(kSine, 0.75, 0.3).period == 2);
    CHECK(fateOf(kSine, 0.84, 0.3).period == 4);
    CHECK(fateOf(kSine, 0.86, 0.3).period == 8);
    CHECK(fateOf(kSine, 0.9, 0.3).lyapunov > 0.1);
    CHECK(fateOf(kSine, 0.94, 0.3).period == 3);
}

TEST_CASE("bifurcation: the picture the card counts is the one the processor counts") {
    // The card keeps 64 runs for every pixel across, in double precision, by step.hlsl's copy of each
    // rule; here the same columns are followed by Maps.h. Chaos means no two such runs take the same
    // values in the same order, but both fill in the same picture: the share of the values that each
    // part of it gets must agree.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = bifurcation(registry);
    const int width = 96, height = 54;
    for (int map = 0; map < kMaps; ++map) {
        CAPTURE(map);
        const MapInfo& info = mapInfo(map);
        uc::Scene scene = module->defaultScene();
        scene.params["map"] = map;
        module->tidy(scene);
        CHECK(scene.view == module->openingView(scene));
        // (A third of a pixel up from the opening view: in that, the cubic map's dying away to
        // nothing lies exactly along the join of two rows of pixels, and which row gets it is chance.)
        scene.view.y += scene.view.height / height * 0.37;
        std::vector<float> field;
        REQUIRE(module->renderField(context, scene, width, height, field, 1));
        REQUIRE(field.size() == static_cast<size_t>(width) * height);

        const double scale = plainScale(map), tall = scene.view.height, wide = tall * width / height;
        const double left = scene.view.x - wide * 0.5, perColumn = wide / width;
        CHECK(left == doctest::Approx(info.low));
        CHECK(left + wide == doctest::Approx(info.high));
        // Every value lands in the opening view, so each column's pixels add up to one column's worth.
        double total = 0.0;
        for (float v : field) total += v;
        CHECK(total / (static_cast<double>(width) * height) == doctest::Approx(1.0).epsilon(0.005));

        std::vector<double> counted(field.size(), 0.0);
        double inside = 0.0, all = 0.0;
        for (int column = 0; column < width; ++column) {
            for (int run = 0; run < 8; ++run) {
                const double p = left + (column + (run + 0.5) / 8.0) * perColumn;
                double x = info.seedLow + (info.seedHigh - info.seedLow) * (run * 5 % 8 + 0.5) / 8.0;
                for (int i = 0; i < 3000; ++i) x = apply(map, p, x);
                for (int i = 0; i < 2000; ++i) {
                    x = apply(map, p, x);
                    if (x == kAway) break;  // (the cubic map's picture runs a hair past where the rule gives out)
                    all += 1.0;
                    const int row = static_cast<int>(std::floor((0.5 - (x * scale - scene.view.y) / tall) * height));
                    if (row < 0 || row >= height) continue;
                    counted[static_cast<size_t>(row) * width + column] += 1.0;
                    inside += 1.0;
                }
            }
        }
        CHECK(inside == all);
        // In blocks of four pixels by three, to keep the grain of a count out of it.
        double apart = 0.0, busiest = 0.0;
        for (int top = 0; top < height; top += 3) {
            for (int from = 0; from < width; from += 4) {
                double card = 0.0, processor = 0.0;
                for (int y = top; y < top + 3; ++y)
                    for (int x = from; x < from + 4; ++x) {
                        card += field[static_cast<size_t>(y) * width + x];
                        processor += counted[static_cast<size_t>(y) * width + x];
                    }
                apart += std::fabs(card / total - processor / inside);
                busiest = std::max(busiest, processor / inside);
            }
        }
        CAPTURE(apart);
        CHECK(apart < 0.05);   // the shares differ by under 5% of the whole, all told
        CHECK(busiest < 0.1);  // and it is a picture, not everything in one place
        MESSAGE(info.name << ": shares apart by " << apart << " in all");
    }
}

TEST_CASE("bifurcation: a value that settles is counted in the one pixel it settles in") {
    // Between r = 2.55 and 2.95 the logistic map settles on 1 - 1/r. That makes a sharp check of
    // where the card puts a value: a column's whole count belongs in the pixel that value is in, and
    // a picture turned over, slid or scaled by even one pixel would put it elsewhere.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = bifurcation(registry);
    const int width = 160, height = 90;
    uc::Scene scene = module->defaultScene();
    scene.view = {2.75, 0.63 * plainScale(kLogistic), 0.07};  // (not the opening view: off to one side, and closer)
    std::vector<float> field;
    REQUIRE(module->renderField(context, scene, width, height, field, 1));
    const double tall = scene.view.height, wide = tall * width / height, left = scene.view.x - wide * 0.5;
    int checked = 0;
    for (int column = 0; column < width; ++column) {
        // (The column is a pixel wide, and so is a short stretch of the curve: both its ends.)
        double rows[2];
        for (int end = 0; end < 2; ++end) {
            const double r = left + (column + end) * wide / width;
            rows[end] = (0.5 - ((1.0 - 1.0 / r) * plainScale(kLogistic) - scene.view.y) / tall) * height;
        }
        const int first = static_cast<int>(std::floor(std::min(rows[0], rows[1]))),
                  last = static_cast<int>(std::floor(std::max(rows[0], rows[1])));
        if (first < 1 || last >= height - 1) continue;
        double within = 0.0, all = 0.0;
        for (int row = 0; row < height; ++row) {
            const double v = field[static_cast<size_t>(row) * width + column];
            all += v;
            if (row >= first && row <= last) within += v;
        }
        CAPTURE(column);
        REQUIRE(all > 0.0);
        CHECK(within == doctest::Approx(all));
        ++checked;
    }
    CHECK(checked > width / 2);
}

TEST_CASE("bifurcation: the colours for order and chaos go by the runs' Lyapunov exponents") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = bifurcation(registry);
    const int width = 96, height = 54;
    uc::Scene scene = module->defaultScene();
    scene.params["colourBy"] = 1.0;
    std::vector<float> field;
    REQUIRE(module->renderField(context, scene, width, height, field, 1));
    const double wide = scene.view.height * width / height, left = scene.view.x - wide * 0.5;
    // What a column's pixels say, averaged over the pixels that have anything in them.
    const auto said = [&](int column) {
        double sum = 0.0;
        int pixels = 0;
        for (int row = 0; row < height; ++row) {
            const float v = field[static_cast<size_t>(row) * width + column];
            if (v > 0.0f) sum += v, ++pixels;
        }
        REQUIRE(pixels > 0);
        return sum / pixels;
    };
    const auto expected = [&](int column) {
        const double lyapunov = fateOf(kLogistic, left + (column + 0.5) * wide / width, 0.3).lyapunov;
        return std::min(std::max(0.5 + lyapunov / 1.4, 0.0), 1.0);
    };
    // Settling fast (r near 2.6), settling slowly (near 2.95), a cycle of two (near 3.1): below a half.
    for (const int column : {6, 28, 38}) {
        CAPTURE(column);
        CHECK(said(column) == doctest::Approx(expected(column)).epsilon(0.08));
        CHECK(said(column) < 0.5);
    }
    CHECK(said(6) < said(28));
    // Chaos (near 3.7, and near 4): well above.
    for (const int column : {77, 95}) {
        CAPTURE(column);
        CHECK(said(column) > 0.6);
        CHECK(said(column) == doctest::Approx(expected(column)).epsilon(0.15));
    }
}

TEST_CASE("bifurcation: the goes before counting are goes the runs are given to settle") {
    // At r = 2.8 the logistic map settles on one value, slowly enough to see. Counted after one
    // go, a column's runs are still spread up and down it; counted after 3,000, they are all in
    // one place. And the first go is the start itself, so a setting of 1 counts from the very
    // first values the rule gives.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = bifurcation(registry);
    const int width = 160, height = 90;
    uc::Scene scene = module->defaultScene();
    scene.view = {2.8, 0.5 * plainScale(kLogistic), 1.08 * plainScale(kLogistic)};
    const auto rowsLit = [&](double settle) {
        scene.params["settle"] = settle;
        std::vector<float> field;
        REQUIRE(module->renderField(context, scene, width, height, field, 1));
        int rows = 0;
        for (int row = 0; row < height; ++row) rows += field[static_cast<size_t>(row) * width + width / 2] > 0.0f ? 1 : 0;
        return rows;
    };
    const int settled = rowsLit(3000.0), atOnce = rowsLit(1.0), soon = rowsLit(4.0);
    CAPTURE(settled);
    CAPTURE(atOnce);
    CAPTURE(soon);
    CHECK(settled <= 2);
    CHECK(atOnce > 20);
    CHECK(soon < atOnce);
    CHECK(soon > settled);
    // The first values the rule gives are from r x (1 - x), which is never above r / 4: with one
    // go before counting, nothing has been counted above that (the starts themselves would be).
    scene.params["settle"] = 1.0;
    std::vector<float> field;
    REQUIRE(module->renderField(context, scene, width, height, field, 1));
    const double top = 0.5 + 1.08 * 0.5;  // the value at the top of the picture
    const int rowOfMost = static_cast<int>(std::floor((top - 2.8 / 4.0) / 1.08 * height));
    for (int row = 0; row < rowOfMost - 1; ++row) CHECK(field[static_cast<size_t>(row) * width + width / 2] == 0.0f);
}

TEST_CASE("bifurcation: a canvas used for other sizes and settings between gives the same picture again") {
    if (leftToAGraphicsCard()) return;
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = bifurcation(registry);
    uc::Texture large = graphics.gpu.createTexture(320, 180, DXGI_FORMAT_R8G8B8A8_UNORM);
    uc::Texture little = graphics.gpu.createTexture(200, 120, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(static_cast<bool>(large));
    REQUIRE(static_cast<bool>(little));
    const uc::Scene scene = module->defaultScene();
    const std::vector<uint8_t> first = drawn(*module, context, large, scene);
    const std::vector<uint8_t> firstLittle = drawn(*module, context, little, scene);
    CHECK(lit(firstLittle) > 200 * 120 / 20);
    CHECK(differing(first, drawn(*module, context, large, scene), 1) == 0);
    // Other settings, and back.
    uc::Scene other = scene;
    other.params["settle"] = 40.0;
    other.params["colourBy"] = 1.0;
    const std::vector<uint8_t> changed = drawn(*module, context, large, other);
    CHECK(differing(first, changed, 8) > 320 * 180 / 50);
    CHECK(differing(first, drawn(*module, context, large, scene), 1) == 0);
    // The small picture and the main one, turn about, as the window draws them: each keeps its own.
    uc::Scene sine = scene;
    sine.params["map"] = static_cast<double>(kSine);
    module->tidy(sine);
    uc::Frame main, corner;
    main.target = large.target.Get();
    main.width = 320;
    main.height = 180;
    main.budgetSeconds = 0.004;
    corner.target = little.target.Get();
    corner.width = 200;
    corner.height = 120;
    corner.budgetSeconds = 0.004;
    corner.surface = 1;
    uc::Drawn a = uc::Drawn::Unfinished, b = uc::Drawn::Unfinished;
    for (int i = 0; i < 2000 && (a == uc::Drawn::Unfinished || b == uc::Drawn::Unfinished); ++i) {
        a = module->render(context, scene, main);
        b = module->render(context, sine, corner);
    }
    CHECK(a == uc::Drawn::Finished);
    CHECK(b == uc::Drawn::Finished);
    std::vector<uint8_t> mainPicture, cornerPicture;
    REQUIRE(graphics.gpu.read(large, mainPicture));
    REQUIRE(graphics.gpu.read(little, cornerPicture));
    CHECK(differing(first, mainPicture, 1) == 0);
    uc::ModuleRegistry another;
    uc::Module* fresh = bifurcation(another);
    CHECK(differing(cornerPicture, drawn(*fresh, context, little, sine), 1) == 0);
}

TEST_CASE("bifurcation: a picture at rest is the same however the view came to it") {
    if (leftToAGraphicsCard()) return;
    // While the view moves, the runs are kept from frame to frame and counted at once; at rest they
    // are started afresh. So the finished picture owes nothing to what was looked at before.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::Module* module = bifurcation(registry);
    const int width = 320, height = 180;
    uc::Texture target = graphics.gpu.createTexture(width, height, DXGI_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(static_cast<bool>(target));
    const uc::Scene scene = module->defaultScene();
    uc::Drawn answer = uc::Drawn::Failed;
    const std::vector<uint8_t> first = drawn(*module, context, target, scene, false, &answer);
    CHECK(answer == uc::Drawn::Finished);
    CHECK(lit(first) > width * height / 20);
    CHECK(lit(first) < width * height / 2);

    // A drag across to the dull end (where every run dies away to nothing) and back.
    uc::Scene moved = scene;
    for (int i = 1; i <= 12; ++i) {
        moved.view.x = scene.view.x - 0.25 * (i <= 6 ? i : 12 - i) - (i == 6 ? 2.0 : 0.0);
        const std::vector<uint8_t> quick = drawn(*module, context, target, moved, true, &answer);
        CHECK(answer == uc::Drawn::Unfinished);               // a moving picture is never the last word
        if (i == 1) CHECK(lit(quick) > width * height / 40);  // ...but it is a picture
    }
    CHECK(moved.view == scene.view);
    const std::vector<uint8_t> again = drawn(*module, context, target, moved, false, &answer);
    CHECK(answer == uc::Drawn::Finished);
    CHECK(differing(first, again, 1) == 0);

    // A jump to another view is shown at once, roughly, and then made properly.
    uc::Scene elsewhere = scene;
    elsewhere.view = {3.6, 0.5 * plainScale(kLogistic), 0.3};
    uc::Frame frame;
    frame.target = target.target.Get();
    frame.width = width;
    frame.height = height;
    frame.budgetSeconds = 0.002;
    CHECK(module->render(context, elsewhere, frame) == uc::Drawn::Unfinished);
    std::vector<uint8_t> rough;
    REQUIRE(graphics.gpu.read(target, rough));
    CHECK(lit(rough) > width * height / 40);
    const std::vector<uint8_t> proper = drawn(*module, context, target, elsewhere, false, &answer);
    CHECK(answer == uc::Drawn::Finished);
    // ...and that is the picture a module that had never drawn anything else makes of it.
    uc::ModuleRegistry other;
    uc::Module* fresh = bifurcation(other);
    CHECK(differing(proper, drawn(*fresh, context, target, elsewhere), 1) == 0);
}

TEST_CASE("bifurcation: the module's settings, its two pictures and their views") {
    uc::ModuleRegistry registry;
    uc::Module* module = bifurcation(registry);
    CHECK(module->smoothsItself());
    CHECK_FALSE(module->coloursInBands());
    const uc::Scene home = module->defaultScene();
    CHECK(module->viewKind(home) == uc::ViewKind::Plane);
    CHECK(module->note(home) == "logistic-map");

    // The opening view shows r from 2.5 to 4 across a picture 16 by 9, and x from 0 to 1 with room to spare.
    const uc::View2D opening = module->openingView(home);
    CHECK(opening.x - opening.height * 8.0 / 9.0 == doctest::Approx(2.5));
    CHECK(opening.x + opening.height * 8.0 / 9.0 == doctest::Approx(4.0));
    CHECK((opening.y - opening.height * 0.5) / plainScale(kLogistic) < 0.0);
    CHECK((opening.y + opening.height * 0.5) / plainScale(kLogistic) > 1.0);
    CHECK((opening.y + opening.height * 0.5) / plainScale(kLogistic) < 1.1);

    // Tidying a scene that is in order changes nothing, and neither does a scene from before the
    // hidden marks (a place written by hand): it keeps its view.
    uc::Scene same = home;
    module->tidy(same);
    CHECK(same == home);
    uc::Scene byHand;
    byHand.module = "bifurcation";
    byHand.params["map"] = kTent;
    byHand.view = {1.7, 0.3, 0.2};
    module->tidy(byHand);
    CHECK(byHand.view == uc::View2D{1.7, 0.3, 0.2});
    CHECK(byHand.param("viewOf", -1.0) == kTent * 2);

    SUBCASE("another rule starts at its own opening view, not widened") {
        uc::Scene scene = home;
        scene.view = {3.8, 0.4, 0.05};
        scene.params["widen"] = 4.0;
        module->tidy(scene);
        scene.params["map"] = kQuadratic;
        module->tidy(scene);
        CHECK(scene.param("widen", 0.0) == 1.0);
        CHECK(scene.view == module->openingView(scene));
        CHECK(module->firstView(scene) == scene.view);
        CHECK(scene.view.x == doctest::Approx(-0.875));
        CHECK_FALSE(module->samePicture(home, scene));
        CHECK(module->note(scene) == "quadratic-map");
    }

    SUBCASE("widening keeps the middle of the view where it was") {
        uc::Scene scene = home;
        scene.view = {3.84, 0.39, 0.02};
        module->tidy(scene);
        scene.params["widen"] = 5.0;
        module->tidy(scene);
        CHECK(scene.view.x == doctest::Approx(3.84 * 5.0));
        CHECK(scene.view.y == doctest::Approx(0.39));
        CHECK(scene.view.height == doctest::Approx(0.02));
        CHECK(module->firstView(scene) == scene.view);
        CHECK_FALSE(module->samePicture(home, scene));  // (the view does not glide between the two)
        scene.params["widen"] = 1.0;
        module->tidy(scene);
        CHECK(scene.view.x == doctest::Approx(3.84));
        // Colours, brightness and how long the runs settle do not make it another picture.
        uc::Scene brighter = home;
        brighter.params["brightness"] = 3.0;
        brighter.params["colourBy"] = 1.0;
        brighter.params["settle"] = 10.0;
        module->tidy(brighter);
        CHECK(module->samePicture(home, brighter));
        CHECK(brighter.view == home.view);
    }

    SUBCASE("the diagram gives way to a cobweb and comes back where it was left") {
        uc::Scene scene = home;
        scene.view = {3.7, 0.5, 0.1};
        module->tidy(scene);
        scene.params["show"] = 1.0;
        module->tidy(scene);
        CHECK(scene.view == module->openingView(scene));
        CHECK(scene.view.x == doctest::Approx(0.5));
        CHECK(scene.view.height > 1.0);
        CHECK_FALSE(module->samePicture(home, scene));
        // A cobweb's own settings leave its view alone.
        uc::Scene other = scene;
        other.params["logisticAt"] = 3.9;
        other.params["skip"] = 200.0;
        module->tidy(other);
        CHECK(other.view == scene.view);
        CHECK(module->samePicture(scene, other));
        other.params["show"] = 0.0;
        module->tidy(other);
        CHECK(other.view == uc::View2D{3.7, 0.5, 0.1});
        // A scene that never had a diagram to come back to gets the opening one.
        uc::Scene never = home;
        never.params["show"] = 1.0;
        never.params["viewOf"] = 1.0;
        module->tidy(never);
        never.params["show"] = 0.0;
        module->tidy(never);
        CHECK(never.view == module->openingView(home));
    }

    SUBCASE("the place under the pointer: its cobweb, its cycle, and the way back") {
        uc::Scene scene = home;
        scene.params["widen"] = 2.0;
        module->tidy(scene);
        const double scale = plainScale(kLogistic);
        uc::Probe probe;
        probe.x = 3.2 * 2.0;  // r = 3.2, in a picture widened twice
        probe.y = 0.3;
        uc::Companion companion;
        REQUIRE(module->companion(scene, probe, companion));
        CHECK(companion.scene.param("show", 0.0) == 1.0);
        CHECK(companion.scene.param("logisticAt", 0.0) == doctest::Approx(3.2));
        CHECK(companion.title.find("3.2") != std::string::npos);
        CHECK(companion.title.find("cycle of 2") != std::string::npos);
        // Swapped in, it is in order as it stands: tidying leaves its view alone.
        uc::Scene swapped = companion.scene;
        module->tidy(swapped);
        CHECK(swapped == companion.scene);
        // Its own companion is the diagram as it was, with the cobweb's setting held.
        uc::Companion back;
        REQUIRE(module->companion(swapped, uc::Probe{}, back));
        CHECK(back.scene.param("show", 1.0) == 0.0);
        CHECK(back.scene.view == scene.view);
        CHECK(back.hasProbe);
        CHECK(back.probe.held);
        CHECK(back.probe.x == doctest::Approx(6.4));
        uc::Scene returned = back.scene;
        module->tidy(returned);
        CHECK(returned == back.scene);

        // Over the diagram: the cycle's two values ringed, at the pointer's own place across.
        uc::Overlay overlay;
        module->overlay(scene, probe, overlay);
        REQUIRE(overlay.marks.size() == 2);
        CHECK(overlay.marks[0].x == doctest::Approx(6.4));
        CHECK(overlay.marks[0].y == doctest::Approx((4.2 - std::sqrt(0.84)) / 6.4 * scale));
        CHECK(overlay.marks[1].y == doctest::Approx((4.2 + std::sqrt(0.84)) / 6.4 * scale));
        // In chaos: a couple of hundred of the values it wanders through, as dots.
        probe.x = 3.9 * 2.0;
        overlay = uc::Overlay{};
        module->overlay(scene, probe, overlay);
        CHECK(overlay.marks.empty());
        CHECK(overlay.dots.size() == 200);
        // Where the rule is not followed there is nothing to show, and no cobweb.
        probe.x = 4.5 * 2.0;
        overlay = uc::Overlay{};
        module->overlay(scene, probe, overlay);
        CHECK(overlay.marks.empty());
        CHECK(overlay.dots.empty());
        CHECK_FALSE(module->companion(scene, probe, companion));
        CHECK(module->probeTools(scene).plainPlaces);
        CHECK_FALSE(module->probeTools(scene).overlay.empty());
        CHECK(module->probeTools(swapped).overlay.empty());
    }

    SUBCASE("the cubic map's two answers are both marked") {
        uc::Scene scene = module->defaultScene();
        scene.params["map"] = static_cast<double>(kCubic);
        module->tidy(scene);
        const double scale = plainScale(kCubic);
        uc::Probe probe;
        // At r = 1.5 a run settles on the square root of a third, above zero or below.
        probe.x = 1.5;
        uc::Overlay overlay;
        module->overlay(scene, probe, overlay);
        REQUIRE(overlay.marks.size() == 2);
        CHECK(std::fabs(overlay.marks[0].y) == doctest::Approx(std::sqrt(1.0 / 3.0) * scale));
        CHECK(overlay.marks[1].y == doctest::Approx(-overlay.marks[0].y));
        // At 2.1 each twin is a cycle of two: four marks, two above and two below.
        probe.x = 2.1;
        overlay = uc::Overlay{};
        module->overlay(scene, probe, overlay);
        REQUIRE(overlay.marks.size() == 4);
        int above = 0;
        for (const auto& mark : overlay.marks) above += mark.y > 0.0 ? 1 : 0;
        CHECK(above == 2);
        // Below r = 1 the one answer is nothing, which is its own mirror image: one mark.
        probe.x = 0.9;
        overlay = uc::Overlay{};
        module->overlay(scene, probe, overlay);
        CHECK(overlay.marks.size() == 1);
        // In chaos, dots both sides.
        probe.x = 2.35;
        overlay = uc::Overlay{};
        module->overlay(scene, probe, overlay);
        int dotsAbove = 0;
        for (const auto& dot : overlay.dots) dotsAbove += dot.y > 0.0 ? 1 : 0;
        CHECK(overlay.dots.size() == 200);
        CHECK(dotsAbove > 50);
        CHECK(dotsAbove < 150);
    }

    SUBCASE("the tent map's cobweb is still a run at the end of its slider") {
        // At r = 2 exactly a run in binary arithmetic is at nothing within 55 goes: the slider
        // stops short of it, and so does a scene that asks for 2.
        uc::Scene scene = module->defaultScene();
        scene.params["map"] = static_cast<double>(kTent);
        scene.params["show"] = 1.0;
        scene.params["tentAt"] = 2.0;
        module->tidy(scene);
        double highest = 0.0;
        for (const auto& spec : module->params())
            if (spec.id == "tentAt") highest = spec.highest;
        CHECK(highest < 2.0);
        CHECK(highest > 1.999);
        const uc::Readout readout = module->readout(scene);
        REQUIRE(readout.graph.size() == 160);
        int alive = 0;
        for (size_t i = 100; i < readout.graph.size(); ++i) alive += readout.graph[i] > 1e-3f ? 1 : 0;
        CHECK(alive > 50);
        // (And single precision, which the picture is drawn in, keeps a run going as well.)
        float x = 0.3f;
        const float r = static_cast<float>(highest);
        int aliveInFloat = 0;
        for (int i = 0; i < 300; ++i) {
            x = x < 0.5f ? r * x : r * (1.0f - x);
            aliveInFloat += i >= 200 && x > 1e-3f ? 1 : 0;
        }
        CHECK(aliveInFloat > 80);
    }

    SUBCASE("what the panel is told about a cobweb") {
        uc::Scene scene = home;
        scene.params["show"] = 1.0;
        module->tidy(scene);
        uc::Readout readout = module->readout(scene);
        REQUIRE(readout.lines.size() == 3);
        CHECK(readout.lines[0] == "r = 3.5");
        CHECK(readout.lines[1].find("cycle of 4") != std::string::npos);
        CHECK(readout.lines[2].find("-0.87") != std::string::npos);
        REQUIRE(readout.graph.size() == 160);
        CHECK(readout.graph[0] == doctest::Approx(0.05 + 0.9 * 0.3));  // where the run starts
        CHECK(readout.graph[1] == doctest::Approx(apply(kLogistic, 3.5, 0.05 + 0.9 * 0.3)));
        scene.params["logisticAt"] = 3.9;
        scene.params["skip"] = 10.0;
        readout = module->readout(scene);
        CHECK(readout.lines[1].find("Chaos") != std::string::npos);
        double x = 0.05 + 0.9 * 0.3;
        for (int i = 0; i < 10; ++i) x = apply(kLogistic, 3.9, x);
        CHECK(readout.graph[0] == doctest::Approx(x));  // the goes left out are left out of the graph too
    }

    // A taller picture has finer pixels, so it cannot be zoomed as far; a widened one neither.
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    CHECK(module->shortestView(context, home, 1440) == doctest::Approx(1440e-12));
    uc::Scene wide = home;
    wide.params["widen"] = 10.0;
    CHECK(module->shortestView(context, wide, 1440) == doctest::Approx(1440e-11));
}
