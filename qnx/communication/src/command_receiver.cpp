#include "command_receiver.hpp"

#include "edgepilot/sequence_filter.hpp"
#include "edgepilot/wire.hpp"

namespace edgepilot {

CommandReceiver::CommandReceiver(net::UdpSocket& socket, CommandMailbox& mailbox,
                                 std::chrono::milliseconds stale_after)
    : socket_(socket), mailbox_(mailbox), stale_after_(stale_after) {}

CommandReceiver::~CommandReceiver() { stop(); }

void CommandReceiver::start() {
    if (running_.exchange(true)) return;  // already running
    thread_ = std::thread(&CommandReceiver::run, this);
}

void CommandReceiver::stop() {
    running_ = false;
    if (thread_.joinable()) thread_.join();  // returns within one receive timeout
}

net::Endpoint CommandReceiver::peer() const {
    std::lock_guard<std::mutex> lock(peer_mutex_);
    return peer_;
}

CommandReceiver::Stats CommandReceiver::stats() const {
    return {accepted_.load(), rejected_invalid_.load(), rejected_old_.load(),
            resyncs_.load(), socket_errors_.load()};
}

void CommandReceiver::run() {
    std::uint8_t buffer[wire::kMaxMessageSize];
    SequenceFilter filter;
    MonoClock::time_point last_accept{};
    bool any_accepted = false;

    while (running_) {
        net::Endpoint from;
        const long n = socket_.receive(buffer, sizeof buffer, from);
        if (n == 0) continue;  // timeout: loop around and re-check running_
        if (n < 0) {
            ++socket_errors_;
            continue;
        }

        AICommand cmd;
        if (wire::decode(buffer, static_cast<std::size_t>(n), cmd) != wire::DecodeResult::Ok) {
            ++rejected_invalid_;
            continue;
        }

        const auto now = MonoClock::now();
        const bool stale = !any_accepted || (now - last_accept) > stale_after_;
        const auto verdict = filter.check(cmd.sequence, stale);
        if (verdict == SequenceFilter::Verdict::Reject) {
            ++rejected_old_;
            continue;
        }
        if (verdict == SequenceFilter::Verdict::Resync) ++resyncs_;

        any_accepted = true;
        last_accept = now;
        ++accepted_;
        {
            std::lock_guard<std::mutex> lock(peer_mutex_);
            peer_ = from;
        }
        mailbox_.publish(ReceivedCommand{cmd, now, true});
    }
}

}  // namespace edgepilot
