#pragma once
#include "kit/Module.h"

#include <string>
#include <vector>

namespace uc {

// For modules whose picture is a count: a rule moves a point about the plane, millions of times, and
// each pixel is as bright as the number of times it was landed in. The picture builds up over many
// frames, like a long exposure.
//
// The module writes one small shader, the rule (see kit/shaders/count_step.hlsli), and hands it to a
// CountCanvas with a few facts about the picture. The canvas keeps about a million points on the
// graphics card, moves them all on by the rule time after time, throws them at the picture, and
// turns the counts into colours with the scene's palette. It does what fits in the frame's budget
// and answers Unfinished until the picture has enough points.
//
// A module keeps one canvas for each of Frame's surfaces. src/modules/density is the example.
struct CountJob {
    PixelShader* step = nullptr;  // the rule
    // The rule's own numbers, which the shader reads as its constant buffer b0. Two jobs whose bytes
    // here are the same are counts of the same thing; any difference starts the count again.
    const void* rule = nullptr;
    size_t ruleBytes = 0;
    // Newly placed points are moved on this many times before any is counted, to bring them on to
    // whatever the rule draws them to.
    int settlingPasses = 80;
    // The area of the box the finished shape fits in: brightness is measured against the points
    // being spread evenly over this, so the picture keeps its brightness as it builds up and
    // whatever its size.
    double boxArea = 1.0;
    // The points' third number counts as 1 at this value, when the colours go by it.
    double tagUnit = 1.0;
    // Above 0: the third number is counted by its logarithm, this value as 0 and tagUnit as 1.
    // For a number that ranges over many times its smallest (how long a run lasted, say).
    double tagLowest = 0.0;
    // How bright the seldom visited places are (1: as designed; the busiest are bright whatever this is).
    double brightness = 1.0;
    // The colours go by the average third number of the points that landed in a pixel, and not by how many.
    bool colourByTag = false;
    // Nothing is shown but the background, though the counting goes on behind it: for a module that
    // has something to show first (the game being played by hand, a few jumps at a time).
    bool hidden = false;
    // The rule is the last one changed a little (a picture that moves by itself, a frame at a
    // time): the points are near where the new rule wants them already, so in the window they are
    // moved on from where they are, a few times, and not placed afresh and settled. (More of each
    // frame's time is then left for counting.) A picture going to a file is always made from fresh points.
    bool carriesOn = false;
};

class CountCanvas {
public:
    // Draws the job's picture for this view into the frame's target, counting more points first if
    // it has not enough. The colours are `colour`'s.
    Drawn render(RenderContext& context, const CountJob& job, const View2D& view, const ColourSettings& colour, const Frame& frame);

    // For the tests: the finished picture as numbers, one a pixel, rows top to bottom: how busy each
    // pixel is against an even spread of the points over the job's box. False if it failed.
    bool field(RenderContext& context, const CountJob& job, const View2D& view, int width, int height, std::vector<float>& field);

    // How many points have been thrown at the picture so far, and how many it takes. Both 0 before
    // anything has been counted.
    double points() const { return counting_ ? points_ : 0.0; }
    double wanted() const { return counting_ ? wanted_ : 0.0; }

    // The narrowest a pixel of such a picture should be, for a shape about `size` across: closer than
    // this, too few of the points land in the picture for it to be more than specks, or the points
    // themselves (ordinary floats) are not far from showing as stripes. `dimension` says how thin
    // the shape is: 2 for one that fills its box, 1 for a plain line, between for a fractal. The
    // thinner it is, the more of its points a close view of it keeps, and the closer it can be seen.
    static double smallestPixel(double size, double dimension = 2.0);

private:
    bool ready(RenderContext& context, const CountJob& job);
    enum class Stepped { Whole, InStrips, PartWay };
    Stepped step(Gpu& gpu, const CountJob& job, bool seeding, double lot, double deadline);
    bool count(Gpu& gpu, const CountJob& job, const View2D& view, int width, int height, double budget, bool restart);
    double perBin(const View2D& view, int height) const;

    Texture places_[2];  // the points: where they are now, and room for where they go next
    int now_ = 0;
    bool placed_ = false;
    std::vector<uint8_t> rule_;  // what they are points of
    uint32_t pass_ = 0;          // how many goes of the rule they have had
    double boxArea_ = 1.0;
    Texture hits_;  // the count so far
    bool counting_ = false;
    View2D view_;          // what it is a count of
    double points_ = 0.0;  // how many have been thrown at it
    double wanted_ = 0.0;  // how many it takes
    int passesAtOnce_ = 2;
    // How long one row of the points takes to move on by a go of this rule, as last measured, in
    // seconds (0: not known), and about how much work has been sent since the graphics were last
    // waited for. A go of a heavy rule is more than slow graphics can be sent at once.
    double rowSeconds_ = 0.0;
    double owed_ = 0.0;
    // A go being done in strips: how many rows of it are done (0: none is under way), how many
    // the last strip had, and which go it is. It is carried on at the next call.
    int row_ = 0;
    int stripRows_ = 0;
    uint32_t turn_ = 0;
    int settlingLeft_ = 0;  // goes still owed before the counting begins
    Texture palette_;       // the colours' palette as a row of colours
    std::string paletteName_;
    Texture settled_;  // the points as they were once placed and settled, for starting again from
    uint32_t settledPass_ = 0;
    Texture shown_;  // the last picture that had enough points to be worth keeping, for showing through the next
    bool hasShown_ = false;
    View2D shownView_;

    ComPtr<ID3D11Buffer> ruleConstants_, stepConstants_, viewConstants_, toneConstants_;
    size_t ruleRoom_ = 0;
    const ShaderLibrary* library_ = nullptr;
    VertexShader* vertex_ = nullptr;
    PixelShader* pixel_ = nullptr;
    PixelShader* tone_ = nullptr;
};

}  // namespace uc
