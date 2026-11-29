#pragma once

#include <chrono>
#include <optional>
#include <random>
#include <string_view>

namespace edgepilot::ai {

enum class Profile { Fast, Normal, Slow, Overloaded, Unavailable };

std::optional<Profile> parse_profile(std::string_view name);
const char* profile_name(Profile profile);

// Simulates the unpredictable execution time of one AI inference step.
class Workload {
public:
    Workload(Profile profile, bool burn_cpu, unsigned seed);

    // Performs one simulated inference and returns how long it actually took.
    std::chrono::microseconds run();

    Profile profile() const { return profile_; }

private:
    std::chrono::milliseconds pick_duration();

    Profile profile_;
    bool burn_cpu_;      // true: busy-loop the CPU; false: sleep
    std::mt19937 rng_;   // random number generator (seeded = repeatable)
};

}  // namespace edgepilot::ai
