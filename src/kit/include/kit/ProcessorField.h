#pragma once
#include <functional>
#include <memory>
#include <vector>

namespace uc {

// A field of numbers, one a pixel, worked out on the processor: for pictures the graphics cannot
// work out themselves (a view too fine for single precision, on graphics without double
// precision). Several threads share the work. The picture comes rough first, in blocks, then
// sharp, the rows nearest the middle first.
class ProcessorField {
public:
    // The field's value at a point. Called from several threads at once, and for as long as the
    // work lasts: it must own everything it uses.
    using At = std::function<float(double x, double y)>;

    // What to work out: a picture of width x height pixels whose middle is at (centreX, centreY)
    // and whose pixels are pixelSize apart, y growing upwards as the pixel rows go down (as the
    // shaders' fieldPoint has it).
    struct Work {
        int width = 0;
        int height = 0;
        double centreX = 0.0;
        double centreY = 0.0;
        double pixelSize = 1.0;
        At at;
        // The passes to make, coarsest first: each a block size in pixels, every pixel of a block
        // given the value at the block's middle. {1}: the sharp picture and nothing before it.
        std::vector<int> blocks = {16, 4, 1};
    };

    ProcessorField();
    ~ProcessorField();
    ProcessorField(ProcessorField&&) noexcept;
    ProcessorField& operator=(ProcessorField&&) noexcept;

    // Begins this work, dropping whatever was under way.
    void start(Work work);
    // Drops whatever is under way.
    void stop();
    // Whether work was started and its last pass has finished.
    bool finished() const;
    // Waits, at most this long, for the work to finish. True if it has.
    bool wait(double seconds);
    // Waits, for a few thousandths of a second at most and without sleeping, until the first
    // pass is in (true) or the time is up.
    bool waitForFirst(double seconds);
    // The field as it stands, rows top to bottom, if there is more to show than at the last
    // call: a whole pass finished since, or (in the last pass) more rows. `blocks` comes back as
    // the block size of the last whole pass. False, and nothing touched, if there is nothing new
    // or no pass has finished yet.
    bool take(std::vector<float>& field, int& blocks);

    // How many threads share the work.
    static int threads();

private:
    struct State;
    std::shared_ptr<State> state_;
};

}  // namespace uc
