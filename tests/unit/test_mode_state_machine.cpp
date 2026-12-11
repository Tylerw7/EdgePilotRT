#include "check.hpp"
#include "mode_state_machine.hpp"

using namespace edgepilot;
using M = ControllerMode;
using R = TransitionReason;

int main() {
    constexpr std::int64_t ms = 1'000'000;
    ModeConfig cfg;
    ModeStateMachine sm(cfg);
    ModeDecision d;

    // STARTUP: nothing yet -> stopped; first fresh command -> NORMAL
    d = sm.update(-1, false, false);
    CHECK(d.mode == M::Startup && d.speed_scale == 0.0);
    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Normal && d.transition == R::FirstCommand && d.speed_scale == 1.0);

    // Step DOWN immediately: aging -> DEGRADED at half speed
    d = sm.update(160 * ms, false, false);
    CHECK(d.mode == M::Degraded && d.transition == R::CommandAging && d.speed_scale == 0.5);

    // Step UP only on evidence: one or two fresh commands are not enough
    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Degraded);
    d = sm.update(20 * ms, true, false);
    CHECK(d.mode == M::Degraded);
    d = sm.update(20 * ms, true, false);  // third in a healthy streak
    CHECK(d.mode == M::Normal && d.transition == R::CommandFresh);

    // A long gap breaks the streak
    sm.update(160 * ms, false, false);    // -> DEGRADED
    sm.update(5 * ms, true, false);       // streak 1
    sm.update(120 * ms, false, false);    // gap > 100 ms: streak reset
    d = sm.update(5 * ms, true, false);   // streak 1 again
    CHECK(d.mode == M::Degraded);

    // Stale -> FALLBACK, stopped
    d = sm.update(260 * ms, false, false);
    CHECK(d.mode == M::Fallback && d.transition == R::CommandStale && d.speed_scale == 0.0);

    // Overloaded AI pattern (fresh command, then a 200 ms gap) never restarts motion
    for (int i = 0; i < 10; ++i) {
        d = sm.update(5 * ms, true, false);
        CHECK(d.mode == M::Fallback);
        d = sm.update(200 * ms, false, false);
        CHECK(d.mode == M::Fallback);
    }

    // Healthy stream: 3 in a row -> RECOVERY (half speed), then 5 more -> NORMAL
    sm.update(5 * ms, true, false);
    sm.update(5 * ms, true, false);
    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Recovery && d.transition == R::CommandsResumed && d.speed_scale == 0.5);
    for (int i = 0; i < 4; ++i) {
        d = sm.update(5 * ms, true, false);
        CHECK(d.mode == M::Recovery);
    }
    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Normal && d.transition == R::RecoveryComplete);

    // Recovery interrupted by another stall
    sm.update(300 * ms, false, false);  // -> FALLBACK
    for (int i = 0; i < 3; ++i) d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Recovery);
    d = sm.update(260 * ms, false, false);
    CHECK(d.mode == M::Fallback && d.transition == R::RecoveryInterrupted);

    // Timing fault: stopped for fault_clear_cycles clean cycles
    d = sm.update(5 * ms, true, true);
    CHECK(d.mode == M::Fault && d.transition == R::TimingOverrun && d.speed_scale == 0.0);
    for (int i = 0; i < cfg.fault_clear_cycles - 1; ++i) {
        d = sm.update(5 * ms, true, false);
        CHECK(d.mode == M::Fault);
    }
    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Fallback && d.transition == R::TimingRecovered);
    d = sm.update(5 * ms, true, false);  // healthy streak continued through the fault
    CHECK(d.mode == M::Recovery);

    std::puts("mode state machine tests passed");
    return 0;
}
