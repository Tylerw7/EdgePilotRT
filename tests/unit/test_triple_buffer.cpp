#include <atomic>
#include <cstdint>
#include <cstdio>
#include <thread>

#include "check.hpp"
#include "edgepilot/triple_buffer.hpp"

// Invariant: b == a * 3. A "torn" (half-written) read would break it.
struct Pair {
    std::uint64_t a = 0;
    std::uint64_t b = 0;
};

int main() {
    edgepilot::rt::TripleBuffer<Pair> tb;
    Pair p;
    CHECK(!tb.read(p));
    CHECK(p.a == 0);

    tb.write({1, 3});
    CHECK(tb.read(p));
    CHECK(p.a == 1 && p.b == 3);
    CHECK(!tb.read(p));  // nothing new, but still holds the latest value
    CHECK(p.a == 1);

    tb.write({2, 6});
    tb.write({3, 9});
    CHECK(tb.read(p));
    CHECK(p.a == 3);     // only the newest value matters

    // Concurrent: values must never be torn and never go backwards.
    edgepilot::rt::TripleBuffer<Pair> shared;
    std::atomic<bool> done{false};
    constexpr std::uint64_t kWrites = 200000;
    std::thread writer([&] {
        for (std::uint64_t i = 1; i <= kWrites; ++i) shared.write({i, i * 3});
        done = true;
    });
    std::uint64_t last = 0;
    bool ok = true;
    while (!done.load()) {
        Pair q;
        shared.read(q);
        if (q.b != q.a * 3 || q.a < last) ok = false;
        last = q.a;
    }
    writer.join();
    CHECK(ok);
    Pair final_value;
    shared.read(final_value);
    CHECK(final_value.a == kWrites);

    std::puts("triple buffer tests passed");
    return 0;
}
