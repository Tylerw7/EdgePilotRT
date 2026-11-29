#include "ai_worker/workload.hpp"

#include <thread>

namespace edgepilot::ai {

namespace {

struct RangeMs {
    int min;
    int max;
};

RangeMs range_for(Profile profile) {
    switch (profile) {
        case Profile::Fast:        return {5, 15};
        case Profile::Normal:      return {20, 60};
        case Profile::Slow:        return {80, 150};
        case Profile::Overloaded:  return {150, 300};
        case Profile::Unavailable: return {0, 0};
    }
    return {0, 0};
}

}  // namespace

std::optional<Profile> parse_profile(std::string_view name) {
    if (name == "fast")        return Profile::Fast;
    if (name == "normal")      return Profile::Normal;
    if (name == "slow")        return Profile::Slow;
    if (name == "overloaded")  return Profile::Overloaded;
    if (name == "unavailable") return Profile::Unavailable;
    return std::nullopt;  // "no value": the name was not recognized
}

const char* profile_name(Profile profile) {
    switch (profile) {
        case Profile::Fast:        return "fast";
        case Profile::Normal:      return "normal";
        case Profile::Slow:        return "slow";
        case Profile::Overloaded:  return "overloaded";
        case Profile::Unavailable: return "unavailable";
    }
    return "unknown";
}

Workload::Workload(Profile profile, bool burn_cpu, unsigned seed)
    : profile_(profile), burn_cpu_(burn_cpu), rng_(seed) {}

std::chrono::milliseconds Workload::pick_duration() {
    const RangeMs range = range_for(profile_);
    std::uniform_int_distribution<int> dist(range.min, range.max);
    return std::chrono::milliseconds(dist(rng_));
}

std::chrono::microseconds Workload::run() {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const auto target = pick_duration();

    if (burn_cpu_) {
        // Keep a CPU core 100% busy, like a heavy model would.
        volatile double sink = 0.0;
        while (Clock::now() - start < target) {
            sink = sink + 1.0;
        }
    } else {
        std::this_thread::sleep_for(target);
    }
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start);
}

}  // namespace edgepilot::ai
