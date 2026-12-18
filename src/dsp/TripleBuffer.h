#pragma once

#include <array>
#include <atomic>

namespace fjaru::dsp
{

/** Lock-free single-writer / single-reader "latest value" handoff (UI -> audio thread). The writer
    never waits; the reader always sees a complete value, and only copies when there's a new one. */
template <typename T>
class TripleBuffer
{
public:
    /** Writer: publish a new value. */
    void write (const T& v) noexcept
    {
        buffers[static_cast<size_t> (back)] = v;
        back = state.exchange (back | kFresh, std::memory_order_acq_rel) & kIndex;
    }

    /** Reader: true if a new value arrived since the last call; then `latest()` is it. */
    bool update() noexcept
    {
        if ((state.load (std::memory_order_acquire) & kFresh) == 0)
            return false;
        front = state.exchange (front, std::memory_order_acq_rel) & kIndex;
        return true;
    }

    /** Reader: the latest value taken by update(). */
    const T& latest() const noexcept { return buffers[static_cast<size_t> (front)]; }

private:
    static constexpr int kIndex = 3, kFresh = 4;
    std::array<T, 3> buffers {};
    std::atomic<int> state { 1 }; // the middle buffer's index (+ kFresh when it holds a new value)
    int front = 0, back = 2;
};

} // namespace fjaru::dsp
