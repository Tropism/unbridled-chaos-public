#pragma once
#include <functional>
#include <memory>

namespace uc {

// A few threads kept waiting, for work on the processor that comes round after round and divides
// into parts that have nothing to do with each other (the columns of a picture, say): starting
// threads afresh every round would cost more than a short round's work. As many threads as
// ProcessorField::threads() says, counting the one that asks.
class Crew {
public:
    Crew();
    ~Crew();
    Crew(const Crew&) = delete;
    Crew& operator=(const Crew&) = delete;

    // Does work(from, to) for the whole of 0..items, in pieces, on the crew's threads and the
    // caller's, and comes back when all of it is done. `work` is called from several threads at
    // once, each call with a stretch of its own. One call of run at a time.
    void run(int items, const std::function<void(int from, int to)>& work);

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace uc
