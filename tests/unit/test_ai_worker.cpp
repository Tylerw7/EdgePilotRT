// Unit tests for the AI worker logic. Uses a tiny CHECK macro instead of
// assert(), because assert() is disabled in Release builds.

#include <chrono>
#include <cstdio>

#include "ai_worker/policy.hpp"
#include "ai_worker/workload.hpp"

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                        \
        }                                                                    \
    } while (0)

using namespace edgepilot;
using namespace edgepilot::ai;

int main() {
    // Profile parsing
    CHECK(parse_profile("fast") == Profile::Fast);
    CHECK(parse_profile("overloaded") == Profile::Overloaded);
    CHECK(!parse_profile("bogus").has_value());

    // Policy: drive straight near the center
    RobotState center{};
    const AICommand c = decide(center, 7);
    CHECK(c.sequence == 7);
    CHECK(c.linear_velocity > 0.0);
    CHECK(c.angular_velocity == 0.0);

    // Policy: turn when far from the center
    RobotState edge{};
    edge.x = 1.5;
    const AICommand e = decide(edge, 8);
    CHECK(e.angular_velocity > 0.0);

    // Workload: "fast" takes at least its 5 ms minimum
    Workload fast(Profile::Fast, false, 1);
    CHECK(fast.run() >= std::chrono::milliseconds(5));

    std::puts("ai_worker tests passed");
    return 0;
}
