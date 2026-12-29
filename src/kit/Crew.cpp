#include "kit/Crew.h"

#include "kit/ProcessorField.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace uc {

struct Crew::State {
    std::mutex mutex;
    std::condition_variable wake, done;
    std::vector<std::thread> threads;
    bool closing = false;
    // The round in hand (all under the mutex, but for `next`).
    unsigned round = 0;
    const std::function<void(int, int)>* work = nullptr;
    int items = 0, piece = 1;
    std::atomic<int> next{0};
    int busy = 0;  // threads of the crew still in this round

    // Takes pieces of the round until none are left.
    void take(const std::function<void(int, int)>& job, int count, int size) {
        for (;;) {
            const int from = next.fetch_add(size);
            if (from >= count) return;
            job(from, std::min(from + size, count));
        }
    }

    void serve() {
        unsigned seen = 0;
        std::unique_lock<std::mutex> lock(mutex);
        for (;;) {
            wake.wait(lock, [&] { return closing || round != seen; });
            if (closing) return;
            seen = round;
            const std::function<void(int, int)>* job = work;
            const int count = items, size = piece;
            lock.unlock();
            take(*job, count, size);
            lock.lock();
            if (--busy == 0) done.notify_all();
        }
    }
};

Crew::Crew() : state_(std::make_unique<State>()) {
    const int others = ProcessorField::threads() - 1;
    for (int i = 0; i < others; ++i) state_->threads.emplace_back([state = state_.get()] { state->serve(); });
}

Crew::~Crew() {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->closing = true;
    }
    state_->wake.notify_all();
    for (std::thread& each : state_->threads) each.join();
}

void Crew::run(int items, const std::function<void(int from, int to)>& work) {
    if (items <= 0) return;
    State& s = *state_;
    const int hands = static_cast<int>(s.threads.size()) + 1;
    // (Several pieces a thread, so that one held up elsewhere leaves the others its share of the work.)
    const int size = std::max(1, items / (hands * 4));
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.work = &work;
        s.items = items;
        s.piece = size;
        s.next.store(0);
        s.busy = static_cast<int>(s.threads.size());
        ++s.round;
    }
    s.wake.notify_all();
    s.take(work, items, size);
    std::unique_lock<std::mutex> lock(s.mutex);
    s.done.wait(lock, [&] { return s.busy == 0; });
    s.work = nullptr;
}

}  // namespace uc
