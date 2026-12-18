#pragma once

#include <atomic>
#include <cstddef>
#include <vector>

namespace fjaru::dsp
{

/** Lock-free single-producer / single-consumer ring (audio thread -> UI). The producer never
    blocks: when the ring is full, new items are dropped (the UI just misses a few points). */
template <typename T>
class SpscRing
{
public:
    explicit SpscRing (size_t capacityPow2 = 16384) : items (capacityPow2), mask (capacityPow2 - 1) {}

    /** Producer only. Returns false if full. */
    bool push (const T& v) noexcept
    {
        const size_t w = write.load (std::memory_order_relaxed);
        if (w - read.load (std::memory_order_acquire) > mask)
            return false;
        items[w & mask] = v;
        write.store (w + 1, std::memory_order_release);
        return true;
    }

    /** Consumer only: calls fn(item) for everything available. */
    template <typename Fn>
    void popAll (Fn&& fn)
    {
        size_t r = read.load (std::memory_order_relaxed);
        const size_t w = write.load (std::memory_order_acquire);
        for (; r != w; ++r)
            fn (items[r & mask]);
        read.store (r, std::memory_order_release);
    }

private:
    std::vector<T> items;
    size_t mask;
    std::atomic<size_t> write { 0 }, read { 0 };
};

} // namespace fjaru::dsp
