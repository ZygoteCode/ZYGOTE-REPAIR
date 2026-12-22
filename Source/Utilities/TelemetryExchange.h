#pragma once

#include <array>
#include <atomic>

namespace zygote
{
/** Lock-free triple buffer: one writer (the audio thread) publishes complete values, one reader
    (the message thread) takes the latest complete value. Neither side ever waits; a value is never
    read while it is being written (each slot is owned by exactly one side at a time). */
template <typename T>
class TripleBuffer
{
public:
    /** Writer: fill back() then publish(). */
    T& back() noexcept { return slots[(std::size_t) writeIndex]; }
    void publish() noexcept
    {
        // Swap the written slot with the middle one and flag it as fresh.
        const int previous = middle.exchange (writeIndex | kFresh, std::memory_order_acq_rel);
        writeIndex = previous & kIndexMask;
    }

    /** Reader: returns true and the latest value if a new one was published since the last call. */
    bool read (T& out) noexcept
    {
        if ((middle.load (std::memory_order_acquire) & kFresh) == 0)
            return false;
        const int previous = middle.exchange (readIndex, std::memory_order_acq_rel);
        readIndex = previous & kIndexMask;
        out = slots[(std::size_t) readIndex];
        return true;
    }

private:
    static constexpr int kFresh = 4, kIndexMask = 3;
    std::array<T, 3> slots {};
    int writeIndex = 0, readIndex = 1;
    std::atomic<int> middle { 2 };
};

} // namespace zygote
