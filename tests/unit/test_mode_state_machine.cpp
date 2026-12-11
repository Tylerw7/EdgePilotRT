#include "check.hpp"
#include "mode_state_machine.hpp"

using namespace edgepilot;
using M = ControllerMode;
using R = TransitionReason;

int main() {
    constexpr std::int64_t ms = 1'000'000;
    ModeConfig cfg;
    ModeStateMachine sm(cfg);

    // Startup: nothing received yet -> stopped
    ModeDecision d = sm.update(-1, false, false);
    CHECK(d.mode == M::Startup && d.speed_scale == 0.0);

    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Normal && d.transition == R::FirstCommand && d.speed_scale == 1.0);

    // Aging -> DEGRADED at half speed
    d = sm.update(160 * ms, false, false);
    CHECK(d.mode == M::Degraded && d.transition == R::CommandAging && d.speed_scale == 0.5);

    // Hysteresis: 120 ms is under 150 but not under 100 -> stays DEGRADED
    d = sm.update(120 * ms, true, false);
    CHECK(d.mode == M::Degraded && d.transition == R::None);

    d = sm.update(50 * ms, true, false);
    CHECK(d.mode == M::Normal && d.transition == R::CommandFresh);

    // Stale -> FALLBACK, stopped
    d = sm.update(260 * ms, false, false);
    CHECK(d.mode == M::Fallback && d.transition == R::CommandStale && d.speed_scale == 0.0);

    // Old command without a new arrival never restarts motion
    d = sm.update(270 * ms, false, false);
    CHECK(d.mode == M::Fallback);

    // Fresh command -> RECOVERY at reduced speed; 5 in a row -> NORMAL
    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Recovery && d.transition == R::CommandsResumed && d.speed_scale == 0.5);
    for (int i = 0; i < 3; ++i) {
        d = sm.update(5 * ms, true, false);
        CHECK(d.mode == M::Recovery);
    }
    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Normal && d.transition == R::RecoveryComplete);

    // Recovery interrupted by another stall
    sm.update(300 * ms, false, false);           // -> FALLBACK
    d = sm.update(5 * ms, true, false);          // -> RECOVERY
    CHECK(d.mode == M::Recovery);
    d = sm.update(260 * ms, false, false);
    CHECK(d.mode == M::Fallback && d.transition == R::RecoveryInterrupted);

    // Timing fault: stop for fault_clear_cycles clean cycles
    d = sm.update(5 * ms, true, true);
    CHECK(d.mode == M::Fault && d.transition == R::TimingOverrun && d.speed_scale == 0.0);
    for (int i = 0; i < cfg.fault_clear_cycles - 1; ++i) {
        d = sm.update(5 * ms, true, false);
        CHECK(d.mode == M::Fault);
    }
    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Fallback && d.transition == R::TimingRecovered);
    d = sm.update(5 * ms, true, false);
    CHECK(d.mode == M::Recovery);

    std::puts("mode state machine tests passed");
    return 0;
}
