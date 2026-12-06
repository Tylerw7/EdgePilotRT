#include "rt_scheduling.hpp"

#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <time.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

namespace edgepilot::rt {

namespace {
constexpr std::int64_t kNsPerSec = 1'000'000'000;
}

std::int64_t now_ns() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::int64_t>(ts.tv_sec) * kNsPerSec + ts.tv_nsec;
}

void sleep_until_ns(std::int64_t deadline_ns) {
    timespec ts{};
    ts.tv_sec = static_cast<time_t>(deadline_ns / kNsPerSec);
    ts.tv_nsec = static_cast<long>(deadline_ns % kNsPerSec);
    // clock_nanosleep returns an error number directly; retry if a signal interrupts it.
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {
    }
}

int set_current_thread_fifo(int priority) {
    sched_param param{};
    param.sched_priority = priority;
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
}

SchedInfo current_thread_sched() {
    int policy = 0;
    sched_param param{};
    pthread_getschedparam(pthread_self(), &policy, &param);
    return {policy, param.sched_priority};
}

const char* policy_name(int policy) {
    if (policy == SCHED_FIFO) return "SCHED_FIFO";
    if (policy == SCHED_RR) return "SCHED_RR";
    if (policy == SCHED_OTHER) return "SCHED_OTHER";
    return "other";
}

bool configure_current_thread(const char* name, int fifo_priority) {
    const int err = fifo_priority > 0 ? set_current_thread_fifo(fifo_priority) : 0;
    const SchedInfo applied = current_thread_sched();
    if (err != 0) {
        std::fprintf(stderr, "[sched] %-9s requested SCHED_FIFO %d FAILED (%s); running as %s %d\n", name,
                     fifo_priority, std::strerror(err), policy_name(applied.policy), applied.priority);
        return false;
    }
    std::printf("[sched] %-9s %s priority %d%s\n", name, policy_name(applied.policy), applied.priority,
                fifo_priority > 0 ? "" : " (OS default)");
    std::fflush(stdout);
    return true;
}

int lock_all_memory() {
    return mlockall(MCL_CURRENT | MCL_FUTURE) == 0 ? 0 : errno;
}

}  // namespace edgepilot::rt
