// Measures how precisely this platform wakes a periodic thread.
// Usage: rt_probe [--fifo PRIORITY] [--period-us N] [--seconds N]
//   without --fifo the thread keeps its default scheduling (baseline).

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <vector>

#include "rt_scheduling.hpp"

namespace {

double us(std::int64_t ns) { return ns / 1000.0; }

std::int64_t percentile(const std::vector<std::int64_t>& sorted, double p) {
    const std::size_t i = std::min(sorted.size() - 1, static_cast<std::size_t>(p * sorted.size()));
    return sorted[i];
}

}  // namespace

int main(int argc, char** argv) {
    int fifo_priority = 0;  // 0 = leave scheduling unchanged
    long period_us = 10000;
    int seconds = 10;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--fifo" && i + 1 < argc) {
            fifo_priority = std::atoi(argv[++i]);
        } else if (arg == "--period-us" && i + 1 < argc) {
            period_us = std::atol(argv[++i]);
        } else if (arg == "--seconds" && i + 1 < argc) {
            seconds = std::atoi(argv[++i]);
        } else {
            std::fprintf(stderr, "Usage: rt_probe [--fifo PRIORITY] [--period-us N] [--seconds N]\n");
            return 2;
        }
    }

    const int mem_err = edgepilot::rt::lock_all_memory();
    if (fifo_priority > 0) {
        const int err = edgepilot::rt::set_current_thread_fifo(fifo_priority);
        if (err != 0) {
            std::fprintf(stderr, "SCHED_FIFO priority %d FAILED: %s\n", fifo_priority, std::strerror(err));
            return 1;
        }
    }
    const auto sched = edgepilot::rt::current_thread_sched();
    std::printf("policy=%s priority=%d period=%ld us duration=%d s mlockall=%s\n",
                edgepilot::rt::policy_name(sched.policy), sched.priority, period_us, seconds,
                mem_err == 0 ? "ok" : std::strerror(mem_err));
    std::fflush(stdout);

    const std::int64_t period = period_us * 1000;
    const std::size_t cycles = static_cast<std::size_t>(seconds) * 1'000'000'000LL / period;
    std::vector<std::int64_t> latency(cycles), jitter(cycles);  // allocated BEFORE the loop

    std::int64_t next = edgepilot::rt::now_ns() + period;
    std::int64_t previous_wake = 0;
    std::size_t misses = 0;

    for (std::size_t i = 0; i < cycles; ++i) {
        edgepilot::rt::sleep_until_ns(next);
        const std::int64_t wake = edgepilot::rt::now_ns();
        latency[i] = wake - next;
        jitter[i] = (i == 0) ? 0 : (wake - previous_wake) - period;
        if (wake - next >= period) ++misses;  // woke after the next cycle should have begun
        previous_wake = wake;
        next += period;
    }

    std::int64_t sum = 0;
    for (auto v : latency) sum += v;
    std::sort(latency.begin(), latency.end());
    std::sort(jitter.begin(), jitter.end());

    std::printf("cycles=%zu  deadline_misses=%zu\n", cycles, misses);
    std::printf("wake latency (us): min=%.1f avg=%.1f p50=%.1f p99=%.1f max=%.1f\n",
                us(latency.front()), us(sum / static_cast<std::int64_t>(cycles)), us(percentile(latency, 0.50)),
                us(percentile(latency, 0.99)), us(latency.back()));
    std::printf("interval jitter (us): min=%+.1f p99=%+.1f max=%+.1f\n",
                us(jitter.front()), us(percentile(jitter, 0.99)), us(jitter.back()));
    return 0;
}
