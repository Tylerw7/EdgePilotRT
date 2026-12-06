// Keeps every CPU busy at the DEFAULT priority, to test whether a periodic
// thread keeps its timing under heavy load.
// Usage: cpu_hog [--threads N] [--seconds N]

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    unsigned threads = std::thread::hardware_concurrency();
    if (threads == 0) threads = 1;
    int seconds = 30;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--threads" && i + 1 < argc) {
            threads = static_cast<unsigned>(std::atoi(argv[++i]));
        } else if (arg == "--seconds" && i + 1 < argc) {
            seconds = std::atoi(argv[++i]);
        } else {
            std::fprintf(stderr, "Usage: cpu_hog [--threads N] [--seconds N]\n");
            return 2;
        }
    }
    std::printf("cpu_hog: %u busy threads for %d s at default priority\n", threads, seconds);
    std::fflush(stdout);

    std::atomic<bool> stop{false};
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t) {
        pool.emplace_back([&stop] {
            volatile unsigned long counter = 0;
            while (!stop.load(std::memory_order_relaxed)) counter = counter + 1;
        });
    }
    std::this_thread::sleep_for(std::chrono::seconds(seconds));
    stop = true;
    for (auto& t : pool) t.join();
    return 0;
}
