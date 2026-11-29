#pragma once

#include <cstdint>

namespace edgepilot {

// Decides whether an incoming sequence number should be accepted.
//  - Newer than the last accepted one          -> Accept (gaps = lost packets, fine)
//  - Same or older while the stream is live    -> Reject (duplicate / reordered / late)
//  - Same or older after the stream went stale -> Resync (sender probably restarted
//                                                 and began counting from 1 again)
class SequenceFilter {
public:
    enum class Verdict { Accept, Resync, Reject };

    Verdict check(std::uint32_t sequence, bool stream_stale) {
        if (!has_last_ || sequence > last_) {
            has_last_ = true;
            last_ = sequence;
            return Verdict::Accept;
        }
        if (stream_stale) {
            last_ = sequence;
            return Verdict::Resync;
        }
        return Verdict::Reject;
    }

    std::uint32_t last() const { return last_; }

private:
    bool has_last_ = false;
    std::uint32_t last_ = 0;
};

}  // namespace edgepilot
