#include "command_receiver.hpp"

#include "edgepilot/sequence_filter.hpp"
#include "edgepilot/wire.hpp"
#include "rt_scheduling.hpp"

namespace edgepilot {

CommandReceiver::CommandReceiver(net::UdpSocket& socket, CommandMailbox& commands, StateMailbox& states,
                                 std::int64_t stale_after_ns, int fifo_priority)
    : socket_(socket), commands_(commands), states_(states), stale_after_ns_(stale_after_ns),
      fifo_priority_(fifo_priority) {}

CommandReceiver::~CommandReceiver() { stop(); }

void CommandReceiver::start() {
    if (running_.exchange(true)) return;
    thread_ = std::thread(&CommandReceiver::run, this);
}

void CommandReceiver::stop() {
    running_ = false;
    if (thread_.joinable()) thread_.join();
}

CommandReceiver::Stats CommandReceiver::stats() const {
    return {accepted_.load(), rejected_invalid_.load(), rejected_old_.load(), resyncs_.load(),
            socket_errors_.load(), state_count_.load()};
}

void CommandReceiver::run() {
    rt::configure_current_thread("receive", fifo_priority_);

    std::uint8_t buffer[wire::kMaxMessageSize];
    SequenceFilter filter;
    std::int64_t last_accept_ns = 0;
    bool any_accepted = false;

    while (running_) {
        net::Endpoint from;
        const long n = socket_.receive(buffer, sizeof buffer, from);
        if (n == 0) continue;  // timeout: re-check running_
        if (n < 0) {
            ++socket_errors_;
            continue;
        }
        const auto length = static_cast<std::size_t>(n);

        wire::MessageType type{};
        if (wire::peek_type(buffer, length, type) != wire::DecodeResult::Ok) {
            ++rejected_invalid_;
            continue;
        }

        // Robot state from the Webots bridge: keep the newest, remember the sender.
        if (type == wire::MessageType::RobotState) {
            RobotState state;
            if (wire::decode(buffer, length, state) != wire::DecodeResult::Ok) {
                ++rejected_invalid_;
                continue;
            }
            ++state_count_;
            states_.publish(ReceivedState{state, rt::now_ns(), from, true});
            continue;
        }

        if (type != wire::MessageType::AICommand) {
            ++rejected_invalid_;
            continue;
        }

        AICommand cmd;
        if (wire::decode(buffer, length, cmd) != wire::DecodeResult::Ok) {
            ++rejected_invalid_;
            continue;
        }

        const std::int64_t now = rt::now_ns();
        const bool stale = !any_accepted || (now - last_accept_ns) > stale_after_ns_;
        const auto verdict = filter.check(cmd.sequence, stale);
        if (verdict == SequenceFilter::Verdict::Reject) {
            ++rejected_old_;
            continue;
        }
        if (verdict == SequenceFilter::Verdict::Resync) ++resyncs_;

        any_accepted = true;
        last_accept_ns = now;
        ++accepted_;
        commands_.publish(ReceivedCommand{cmd, now, from, true});
    }
}

}  // namespace edgepilot
