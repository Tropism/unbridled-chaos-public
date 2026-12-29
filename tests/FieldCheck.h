#pragma once
// Shared by the tests that run a module's shader on the graphics card and check it against the same
// formula on the processor.
#include "core/Gpu.h"
#include "core/Paths.h"
#include "core/Shaders.h"
#include "kit/Module.h"

#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <vector>

// A graphics device with no window. A PC that can build this project has one, so its absence is a
// failure, not a reason to skip: a skipped test would report "passed" with nothing checked.
struct Graphics {
    uc::Gpu gpu;
    uc::ShaderLibrary shaders;
    Graphics() {
        REQUIRE(gpu.create(nullptr, false));
        REQUIRE_FALSE(uc::shaderRoot().empty());
        shaders.init(gpu.device(), uc::shaderRoot(), gpu.doubles(), gpu.extendedDoubles());
    }
};

struct Agreement {
    int pixels = 0;
    int steady = 0;     // pixels whose value can be pinned down (see below)
    int different = 0;  // of those, how many the graphics card got wrong
    // Of the different ones, how many are a disagreement about inside and outside, and not about a value.
    // Where a formula lets points wander for hundreds of steps before they leave, whether one leaves
    // within the limit can turn on the last digit at every step, which nudging the starting point does
    // not find out. A test may allow a few of these in a thousand; plain Mandelbrot views have none.
    int undecided = 0;
    int inside = 0;       // steady pixels the processor says are inside (value below 0)
    double lowest = 0.0;  // the range of the processor's values over the steady outside pixels
    double highest = 0.0;
    double worst = 0.0;  // the largest difference between card and processor over the steady outside pixels
};

const double kSingleGrain = 2.4e-7;   // the spacing of single-precision numbers near 2
const double kDoubleGrain = 4.5e-16;  // and of double-precision ones

// Compares the field the graphics card draws with the same field worked out on the processor.
//
// Right at a fractal's edge, the answer depends on the last digit of the arithmetic: nudge a point by
// the smallest amount the numbers can hold and its value can change by dozens. The card and the
// processor round differently (and single precision differently again), so such pixels cannot be
// expected to match and are left out. A pixel counts as "steady" if nudging its point by 16 times
// `grain` (the spacing of the numbers in use) in each direction moves the processor's answer by under
// an eighth of `allowed`. Steady pixels must then match to within `allowed`.
//
// With a coarseness above 1 it checks the rough field a moving view is shown: every pixel of a block
// of coarseness x coarseness must hold the value at that block's own middle.
inline Agreement compareField(uc::Module& module, uc::RenderContext& context, const uc::Scene& scene, int width, int height, double grain,
                              float allowed, int coarseness = 1) {
    Agreement result;
    std::vector<float> field;
    REQUIRE(module.renderField(context, scene, width, height, field, coarseness));
    REQUIRE(context.shaders.lastError().empty());
    REQUIRE(field.size() == static_cast<size_t>(width) * height);
    result.pixels = width * height;
    const double nudge = 16.0 * grain;
    bool first = true;
    for (int py = 0; py < height; ++py) {
        for (int px = 0; px < width; ++px) {
            // The pixel whose value this one should hold: itself, or the middle of its block.
            const double sampleX = coarseness > 1 ? (px / coarseness + 0.5) * coarseness : px + 0.5;
            const double sampleY = coarseness > 1 ? (py / coarseness + 0.5) * coarseness : py + 0.5;
            const uc::Point2D p = uc::planeFromPixel(scene.view, width, height, sampleX, sampleY);
            double expected = 0.0;
            REQUIRE(module.evaluate(scene, p.x, p.y, expected));
            bool steady = true;
            const double nudges[4][2] = {{nudge, 0.0}, {-nudge, 0.0}, {0.0, nudge}, {0.0, -nudge}};
            for (const auto& n : nudges) {
                double nearby = 0.0;
                module.evaluate(scene, p.x + n[0], p.y + n[1], nearby);
                if ((nearby < 0.0) != (expected < 0.0) || std::fabs(nearby - expected) > allowed / 8.0) steady = false;
            }
            if (!steady) continue;
            ++result.steady;
            if (expected < 0.0) {
                ++result.inside;
            } else {
                result.lowest = first ? expected : std::min(result.lowest, expected);
                result.highest = first ? expected : std::max(result.highest, expected);
                first = false;
            }
            const float got = field[static_cast<size_t>(py) * width + px];
            if ((got < 0.0f) != (expected < 0.0) || std::fabs(got - static_cast<float>(expected)) > allowed) ++result.different;
            if ((got < 0.0f) != (expected < 0.0)) ++result.undecided;
            if (got >= 0.0f && expected >= 0.0)
                result.worst = std::max(result.worst, static_cast<double>(std::fabs(got - static_cast<float>(expected))));
        }
    }
    MESSAGE("view height " << scene.view.height << (coarseness > 1 ? " (rough)" : "") << ": " << result.steady << " of " << result.pixels
                           << " pixels steady, " << result.inside << " inside, outside values " << result.lowest << " to " << result.highest
                           << ", " << result.different << " differ (" << result.undecided << " about inside or outside), worst "
                           << result.worst);
    return result;
}
