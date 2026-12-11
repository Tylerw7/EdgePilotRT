#include "telemetry.hpp"

#include <algorithm>
#include <chrono>

#include "command_receiver.hpp"
#include "mode_state_machine.hpp"
#include "motor_transmitter.hpp"
#include "rt_scheduling.hpp"

namespace edgepilot {

namespace {

constexpr std::int64_t kNsPerSec = 1'000'000'000;

double ms(std::int64_t ns) { return ns / 1e6; }
double us(std::int64_t ns) { return ns / 1e3; }
unsigned long long u(std::uint64_t v) { return static_cast<unsigned long long>(v); }
long long ll(std::int64_t v) { return static_cast<long long>(v); }

// Modes in which the AI is considered active (used for honest command-age stats).
bool ai_active(ControllerMode m) {
    return m == ControllerMode::Normal || m == ControllerMode::Degraded || m == ControllerMode::Recovery;
}

struct Stats {
    std::size_t n = 0;
    std::int64_t min = 0, p50 = 0, p99 = 0, max = 0;
    double avg = 0.0;
};

Stats compute(std::vector<std::int64_t> v) {
    Stats s;
    if (v.empty()) return s;
    std::sort(v.begin(), v.end());
    auto at = [&](double p) { return v[std::min(v.size() - 1, static_cast<std::size_t>(p * v.size()))]; };
    long double sum = 0;
    for (auto x : v) sum += x;
    s.n = v.size();
    s.min = v.front();
    s.max = v.back();
    s.p50 = at(0.50);
    s.p99 = at(0.99);
    s.avg = static_cast<double>(sum / v.size());
    return s;
}

}  // namespace

Telemetry::Telemetry(const TelemetryConfig& config, SampleRing& ring, const CommandReceiver& receiver,
                     const MotorTransmitter& transmitter, TelemetryOut& reports)
    : config_(config), ring_(ring), receiver_(receiver), transmitter_(transmitter), reports_(reports) {
    all_.reserve(100 * 60 * 30);  // 30 minutes at 100 Hz, allocated up front
}

Telemetry::~Telemetry() { stop(); }

void Telemetry::start() {
    if (!config_.csv_path.empty()) {
        csv_ = std::fopen(config_.csv_path.c_str(), "w");
        if (csv_) {
            std::fprintf(csv_, "cycle,scheduled_ns,wake_latency_ns,interval_ns,exec_ns,command_age_ns,"
                               "skipped_periods,mode,deadline_miss,transition\n");
        } else {
            std::perror("could not open CSV file");
        }
    }
    running_ = true;
    thread_ = std::thread(&Telemetry::run, this);
}

void Telemetry::stop() {
    if (!running_.exchange(false)) return;
    if (thread_.joinable()) thread_.join();
    print_summary();
    if (csv_) {
        std::fclose(csv_);
        csv_ = nullptr;
        std::printf("samples written to %s\n", config_.csv_path.c_str());
    }
}

void Telemetry::run() {
    rt::configure_current_thread("telemetry", config_.fifo_priority);
    while (running_) {
        drain();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    drain();
}

void Telemetry::drain() {
    CycleSample s, last;
    std::size_t n = 0, intervals = 0;
    std::int64_t interval_sum = 0, jitter_max = 0, exec_max = 0, wake_max = 0;
    while (ring_.pop(s)) {
        consume(s);
        last = s;
        ++n;
        if (s.interval_ns > 0) {
            const std::int64_t j = s.interval_ns - config_.period_ns;
            ++intervals;
            interval_sum += s.interval_ns;
            jitter_max = std::max(jitter_max, j < 0 ? -j : j);
        }
        exec_max = std::max(exec_max, s.exec_ns);
        wake_max = std::max(wake_max, s.wake_latency_ns);
    }
    if (n == 0) return;

    // Health summary of the samples just processed (about 100 ms worth),
    // handed wait-free to the transmit thread for the dashboard.
    TelemetryReport r;
    r.sequence = ++report_sequence_;
    r.mode = last.mode;
    r.command_age_ms = last.command_age_ns < 0 ? -1.0 : ms(last.command_age_ns);
    r.loop_period_ms = intervals ? ms(interval_sum / static_cast<std::int64_t>(intervals)) : 0.0;
    r.jitter_max_us = us(jitter_max);
    r.exec_max_us = us(exec_max);
    r.wake_latency_max_us = us(wake_max);
    r.deadline_misses = static_cast<std::uint32_t>(total_misses_);
    r.commands_accepted = static_cast<std::uint32_t>(receiver_.stats().accepted);
    reports_.write(r);
}

void Telemetry::consume(const CycleSample& s) {
    all_.push_back(s);

    if (csv_) {
        std::fprintf(csv_, "%llu,%lld,%lld,%lld,%lld,%lld,%u,%s,%d,%s\n", u(s.cycle), ll(s.scheduled_ns),
                     ll(s.wake_latency_ns), ll(s.interval_ns), ll(s.exec_ns), ll(s.command_age_ns),
                     s.skipped_periods, mode_name(s.mode), s.deadline_miss ? 1 : 0, reason_name(s.transition));
    }

    if (has_mode_ && s.mode != previous_mode_) {
        char age[32];
        if (s.command_age_ns < 0) {
            std::snprintf(age, sizeof age, "none");
        } else {
            std::snprintf(age, sizeof age, "%.0f ms", ms(s.command_age_ns));
        }
        std::printf("mode %-8s -> %-8s at %7.2f s  (%s, command age %s)\n", mode_name(previous_mode_),
                    mode_name(s.mode), s.scheduled_ns / 1e9, reason_name(s.transition), age);
        std::fflush(stdout);
    }
    previous_mode_ = s.mode;
    has_mode_ = true;

    if (window_start_ns_ < 0) window_start_ns_ = s.scheduled_ns;
    Window& w = window_;
    ++w.cycles;
    if (s.interval_ns > 0) {
        const std::int64_t jitter = s.interval_ns - config_.period_ns;
        ++w.intervals;
        w.interval_sum += s.interval_ns;
        w.jitter_min = std::min(w.jitter_min, jitter);
        w.jitter_max = std::max(w.jitter_max, jitter);
    }
    w.wake_max = std::max(w.wake_max, s.wake_latency_ns);
    w.exec_sum += s.exec_ns;
    w.exec_max = std::max(w.exec_max, s.exec_ns);
    if (s.deadline_miss) {
        ++w.misses;
        ++total_misses_;
    }
    w.last_age = s.command_age_ns;
    w.mode = s.mode;

    if (s.scheduled_ns - window_start_ns_ >= kNsPerSec - config_.period_ns) {
        print_window(s.scheduled_ns);
        window_ = Window{};
        window_start_ns_ = s.scheduled_ns + config_.period_ns;
    }
}

void Telemetry::print_window(std::int64_t at_ns) {
    const Window& w = window_;
    const auto rx = receiver_.stats();
    char age[32];
    if (w.last_age < 0) {
        std::snprintf(age, sizeof age, "-");
    } else {
        std::snprintf(age, sizeof age, "%.0f ms", ms(w.last_age));
    }
    std::printf("[%3llds] %-8s int=%.3f ms jit=%+.3f/%+.3f ms wake_max=%.3f ms exec avg=%.1f max=%.1f us "
                "miss=%llu age=%s | rx ok=%llu bad=%llu old=%llu state=%llu | tx=%llu drop=%llu\n",
                ll(at_ns / kNsPerSec + 1), mode_name(w.mode),
                w.intervals ? ms(w.interval_sum / static_cast<std::int64_t>(w.intervals)) : 0.0,
                w.intervals ? ms(w.jitter_min) : 0.0, w.intervals ? ms(w.jitter_max) : 0.0, ms(w.wake_max),
                w.cycles ? us(w.exec_sum / static_cast<std::int64_t>(w.cycles)) : 0.0, us(w.exec_max),
                u(w.misses), age, u(rx.accepted), u(rx.rejected_invalid), u(rx.rejected_old),
                u(rx.states), u(transmitter_.sent()), u(ring_.dropped()));
    std::fflush(stdout);
}

void Telemetry::print_summary() {
    std::printf("\n--- summary ---\n");
    if (all_.empty()) {
        std::printf("no cycles recorded\n");
        return;
    }

    std::vector<std::int64_t> wake, jitter, jitter_abs, exec, age;
    std::uint64_t misses = 0, skipped = 0, transitions = 0;
    std::uint64_t mode_cycles[6] = {0, 0, 0, 0, 0, 0};
    for (const auto& s : all_) {
        wake.push_back(s.wake_latency_ns);
        if (s.interval_ns > 0) {
            const std::int64_t j = s.interval_ns - config_.period_ns;
            jitter.push_back(j);
            jitter_abs.push_back(j < 0 ? -j : j);
        }
        exec.push_back(s.exec_ns);
        if (s.command_age_ns >= 0 && ai_active(s.mode)) age.push_back(s.command_age_ns);
        if (s.deadline_miss) ++misses;
        if (s.transition != TransitionReason::None) ++transitions;
        skipped += s.skipped_periods;
        const auto m = static_cast<std::size_t>(s.mode);
        if (m < 6) ++mode_cycles[m];
    }
    const Stats w = compute(wake), j = compute(jitter), ja = compute(jitter_abs), e = compute(exec),
                a = compute(age);
    const auto rx = receiver_.stats();
    const double sec = config_.period_ns / 1e9;

    std::printf("cycles=%zu (%.1f s)  deadline_misses=%llu  skipped_periods=%llu  samples_dropped=%llu\n",
                all_.size(), all_.size() * sec, u(misses), u(skipped), u(ring_.dropped()));
    std::printf("wake latency (us):     min=%.1f avg=%.1f p50=%.1f p99=%.1f max=%.1f\n", us(w.min), w.avg / 1e3,
                us(w.p50), us(w.p99), us(w.max));
    std::printf("interval jitter (us):  min=%+.1f max=%+.1f  |jitter| p50=%.1f p99=%.1f\n", us(j.min), us(j.max),
                us(ja.p50), us(ja.p99));
    std::printf("execution time (us):   avg=%.1f p99=%.1f max=%.1f\n", e.avg / 1e3, us(e.p99), us(e.max));
    if (a.n > 0) {
        std::printf("command age while AI active (ms): p50=%.1f p99=%.1f max=%.1f\n", ms(a.p50), ms(a.p99),
                    ms(a.max));
    }
    std::printf("time in mode (s): STARTUP=%.1f NORMAL=%.1f DEGRADED=%.1f RECOVERY=%.1f FALLBACK=%.1f FAULT=%.1f"
                "  (%llu transitions)\n",
                mode_cycles[0] * sec, mode_cycles[1] * sec, mode_cycles[2] * sec, mode_cycles[5] * sec,
                mode_cycles[3] * sec, mode_cycles[4] * sec, u(transitions));
    std::printf("network: rx accepted=%llu bad=%llu old=%llu resyncs=%llu errors=%llu states=%llu | tx sent=%llu failures=%llu\n",
                u(rx.accepted), u(rx.rejected_invalid), u(rx.rejected_old), u(rx.resyncs), u(rx.socket_errors),
                u(rx.states), u(transmitter_.sent()), u(transmitter_.failures()));
    std::fflush(stdout);
}

}  // namespace edgepilot
