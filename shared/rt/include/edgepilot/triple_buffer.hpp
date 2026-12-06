#pragma once

#include <atomic>
#include <cstdint>

namespace edgepilot::rt {

// Wait-free "latest value" hand-over between exactly ONE writer thread and
// ONE reader thread. Neither side ever blocks or waits for the other.
//
// There are three slots: the writer owns one, the reader owns one, and one
// sits "in the middle". write() fills the writer's slot and atomically swaps
// it into the middle. read() atomically swaps the middle out if it is new.
// The reader therefore always sees a complete value, never a half-written one.
template <typename T>
class TripleBuffer {
public:
    void write(const T& value) {
        slots_[back_] = value;
        const std::uint8_t previous =
            middle_.exchange(static_cast<std::uint8_t>(back_ | kNewBit), std::memory_order_acq_rel);
        back_ = static_cast<std::uint8_t>(previous & kIndexMask);
    }

    // Copies the newest published value into `out`.
    // Returns true if it is new since the previous read().
    bool read(T& out) {
        bool fresh = false;
        if (middle_.load(std::memory_order_acquire) & kNewBit) {
            const std::uint8_t previous = middle_.exchange(front_, std::memory_order_acq_rel);
            front_ = static_cast<std::uint8_t>(previous & kIndexMask);
            fresh = true;
        }
        out = slots_[front_];
        return fresh;
    }

private:
    static constexpr std::uint8_t kIndexMask = 0x3;
    static constexpr std::uint8_t kNewBit = 0x4;

    T slots_[3]{};
    std::atomic<std::uint8_t> middle_{1};
    std::uint8_t back_ = 0;   // touched only by the writer
    std::uint8_t front_ = 2;  // touched only by the reader
};

}  // namespace edgepilot::rt
