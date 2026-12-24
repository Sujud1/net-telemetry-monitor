#include "probe_tracker.h"

#include <algorithm>

std::uint16_t ProbeTracker::start_probe(ProbeClock::time_point now) {
    const std::uint16_t sequence = next_sequence_++;  // wraps from 65535 to 0
    pending_.push_back({sequence, now});
    ++stats_.sent;
    return sequence;
}

bool ProbeTracker::record_reply(std::uint16_t sequence, ProbeClock::time_point now) {
    // Expire first, so a reply after the timeout can never count as received.
    expire(now);
    const auto probe = std::find_if(pending_.begin(), pending_.end(), [&](const PendingProbe& p) {
        return p.sequence == sequence;
    });
    if (probe == pending_.end()) {
        return false;
    }
    ++stats_.replies;
    stats_.rtt.observe(std::chrono::duration<double>(now - probe->sent_at).count());
    pending_.erase(probe);
    return true;
}

void ProbeTracker::expire(ProbeClock::time_point now) {
    while (!pending_.empty() && now - pending_.front().sent_at >= timeout_) {
        pending_.pop_front();
        ++stats_.lost;
    }
}

std::optional<ProbeClock::time_point> ProbeTracker::next_deadline() const {
    if (pending_.empty()) {
        return std::nullopt;
    }
    return pending_.front().sent_at + timeout_;
}
