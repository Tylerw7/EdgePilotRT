#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace edgepilot::rt {

// Fixed-size, lock-free queue for ONE producer thread and ONE consumer thread.
// push() never blocks: if the queue is full the item is dropped and counted.
// That is the right trade-off for the control loop: losing a telemetry sample
// is acceptable, waiting for the telemetry thread is not.
//
// Capacity must be a power of two. Create large rings on the heap at startup
// (std::make_unique), never inside the control loop.
template <typename T, std::size_t Capacity>
class SpscRing {
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");

public:
    bool push(const T& item) {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        if (head - tail == Capacity) {
            dropped_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        items_[head & (Capacity - 1)] = item;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    bool pop(T& out) {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t head = head_.load(std::memory_order_acquire);
        if (tail == head) return false;
        out = items_[tail & (Capacity - 1)];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    std::uint64_t dropped() const { return dropped_.load(std::memory_order_relaxed); }

private:
    T items_[Capacity]{};
    std::atomic<std::size_t> head_{0};  // written only by the producer
    std::atomic<std::size_t> tail_{0};  // written only by the consumer
    std::atomic<std::uint64_t> dropped_{0};
};

}  // namespace edgepilot::rt
