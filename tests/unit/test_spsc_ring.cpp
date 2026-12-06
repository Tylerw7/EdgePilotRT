#include <cstdint>
#include <cstdio>
#include <memory>
#include <thread>

#include "check.hpp"
#include "edgepilot/spsc_ring.hpp"

int main() {
    edgepilot::rt::SpscRing<int, 4> ring;
    for (int i = 1; i <= 4; ++i) CHECK(ring.push(i));
    CHECK(!ring.push(5));        // full: dropped, not blocked
    CHECK(ring.dropped() == 1);
    for (int i = 1; i <= 4; ++i) {
        int v = 0;
        CHECK(ring.pop(v));
        CHECK(v == i);           // first in, first out
    }
    int v = 0;
    CHECK(!ring.pop(v));         // empty

    // Concurrent: every item arrives exactly once, in order.
    auto shared = std::make_unique<edgepilot::rt::SpscRing<std::uint64_t, 1024>>();
    constexpr std::uint64_t kItems = 200000;
    std::thread producer([&] {
        for (std::uint64_t i = 1; i <= kItems; ++i) {
            while (!shared->push(i)) std::this_thread::yield();  // test only: retry when full
        }
    });
    std::uint64_t expected = 1;
    bool ok = true;
    while (expected <= kItems) {
        std::uint64_t item = 0;
        if (shared->pop(item)) {
            if (item != expected) ok = false;
            ++expected;
        }
    }
    producer.join();
    CHECK(ok);

    std::puts("spsc ring tests passed");
    return 0;
}
