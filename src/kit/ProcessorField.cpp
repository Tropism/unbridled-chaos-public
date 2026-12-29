#include "kit/ProcessorField.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

namespace uc {

struct ProcessorField::State {
    Work work;
    std::unique_ptr<std::atomic<float>[]> values;  // width x height
    std::atomic<bool> dropped{false};
    // For each pass: the next row of blocks to hand out, and how many are done.
    std::unique_ptr<std::atomic<int>[]> nextRow;
    std::unique_ptr<std::atomic<int>[]> rowsDone;
    std::atomic<int> passesDone{0};
    std::vector<std::thread> workers;
    // What take() last handed over.
    int takenPasses = 0;
    int takenRows = 0;

    int rowsIn(int pass) const {
        const int block = work.blocks[static_cast<size_t>(pass)];
        return (work.height + block - 1) / block;
    }

    // The rows nearest the middle first: the 0th is the middle one, then one below, one above...
    static int fromMiddle(int index, int rows) {
        const int middle = rows / 2;
        const int step = (index + 1) / 2;
        int row = index % 2 ? middle + step : middle - step;
        // (Past one end, what is left lies all on the other side.)
        if (row < 0) row = index;
        if (row >= rows) row = rows - 1 - index;
        return row;
    }

    void run() {
        const int passes = static_cast<int>(work.blocks.size());
        for (int pass = 0; pass < passes; ++pass) {
            const int block = work.blocks[static_cast<size_t>(pass)];
            const int rows = rowsIn(pass);
            for (;;) {
                const int index = nextRow[pass].fetch_add(1);
                if (index >= rows) break;
                const int row = fromMiddle(index, rows);
                const int top = row * block, bottom = std::min(top + block, work.height);
                // (As the shaders have it: the middle of a block, in pixels from the picture's middle.)
                const double y = work.centreY - ((row + 0.5) * block - 0.5 * work.height) * work.pixelSize;
                for (int left = 0; left < work.width; left += block) {
                    if (dropped.load(std::memory_order_relaxed)) return;
                    const double x = work.centreX + ((left / block + 0.5) * block - 0.5 * work.width) * work.pixelSize;
                    const float value = work.at(x, y);
                    const int right = std::min(left + block, work.width);
                    for (int py = top; py < bottom; ++py)
                        for (int px = left; px < right; ++px)
                            values[static_cast<size_t>(py) * work.width + px].store(value, std::memory_order_relaxed);
                }
                rowsDone[pass].fetch_add(1);
            }
            // The next pass writes over this one: nobody begins it while a row of this is being written.
            while (rowsDone[pass].load() < rows) {
                if (dropped.load(std::memory_order_relaxed)) return;
                std::this_thread::yield();
            }
            int done = passesDone.load();
            while (done < pass + 1 && !passesDone.compare_exchange_weak(done, pass + 1)) {
            }
        }
    }
};

ProcessorField::ProcessorField() = default;
ProcessorField::ProcessorField(ProcessorField&&) noexcept = default;

ProcessorField& ProcessorField::operator=(ProcessorField&& other) noexcept {
    if (this != &other) {
        stop();
        state_ = std::move(other.state_);
    }
    return *this;
}

ProcessorField::~ProcessorField() {
    stop();
}

int ProcessorField::threads() {
    // One left for the window, and no more than eight. UC_PROCESSOR_THREADS in the environment
    // asks for fewer (the tests do, since several of them run at once).
    const int cores = static_cast<int>(std::thread::hardware_concurrency());
    int most = 8;
    wchar_t asked[16] = {};
    const DWORD length = GetEnvironmentVariableW(L"UC_PROCESSOR_THREADS", asked, 16);
    if (length > 0 && length < 16) most = std::clamp(_wtoi(asked), 1, 8);
    return std::min(most, std::max(1, cores - 1));
}

void ProcessorField::stop() {
    if (!state_) return;
    state_->dropped.store(true);
    for (std::thread& worker : state_->workers)
        if (worker.joinable()) worker.join();
    state_.reset();
}

void ProcessorField::start(Work work) {
    stop();
    if (work.width <= 0 || work.height <= 0 || !work.at) return;
    if (work.blocks.empty()) work.blocks = {1};
    for (int& block : work.blocks) block = std::max(block, 1);
    auto state = std::make_shared<State>();
    state->work = std::move(work);
    const size_t pixels = static_cast<size_t>(state->work.width) * state->work.height;
    state->values = std::make_unique<std::atomic<float>[]>(pixels);
    for (size_t i = 0; i < pixels; ++i) state->values[i].store(-1.0f, std::memory_order_relaxed);
    const size_t passes = state->work.blocks.size();
    state->nextRow = std::make_unique<std::atomic<int>[]>(passes);
    state->rowsDone = std::make_unique<std::atomic<int>[]>(passes);
    for (size_t i = 0; i < passes; ++i) {
        state->nextRow[i].store(0);
        state->rowsDone[i].store(0);
    }
    state_ = state;
    const int count = threads();
    for (int i = 0; i < count; ++i) state->workers.emplace_back([state]() { state->run(); });
}

bool ProcessorField::finished() const {
    return state_ && state_->passesDone.load() >= static_cast<int>(state_->work.blocks.size());
}

bool ProcessorField::wait(double seconds) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(std::max(seconds, 0.0));
    while (state_ && !finished()) {
        if (std::chrono::steady_clock::now() >= until) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return finished();
}

bool ProcessorField::waitForFirst(double seconds) {
    // (Not by sleeping: Windows may not wake a sleeper for 15 thousandths of a second.)
    const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(std::max(seconds, 0.0));
    while (state_ && state_->passesDone.load() < 1) {
        if (std::chrono::steady_clock::now() >= until) return false;
        std::this_thread::yield();
    }
    return state_ != nullptr;
}

bool ProcessorField::take(std::vector<float>& field, int& blocks) {
    if (!state_) return false;
    State& s = *state_;
    const int passes = static_cast<int>(s.work.blocks.size());
    const int done = s.passesDone.load();
    if (done < 1) return false;
    // (Rows of the pass under way count only when it is the last: a coarser one in the middle of
    // writing over a finer picture is not worth showing.)
    const int rows = done == passes - 1 ? s.rowsDone[done].load() : 0;
    if (done == s.takenPasses && rows == s.takenRows) return false;
    s.takenPasses = done;
    s.takenRows = rows;
    const size_t pixels = static_cast<size_t>(s.work.width) * s.work.height;
    field.resize(pixels);
    for (size_t i = 0; i < pixels; ++i) field[i] = s.values[i].load(std::memory_order_relaxed);
    blocks = s.work.blocks[static_cast<size_t>(done - 1)];
    return true;
}

}  // namespace uc
