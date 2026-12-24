#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <optional>

#include "histogram.h"

// A monotonic clock: it never jumps when the system time is changed.
using ProbeClock = std::chrono::steady_clock;

// sent = replies + lost + probes that are still waiting.
struct ProbeStats {
    std::uint64_t sent = 0;
    std::uint64_t replies = 0;
    std::uint64_t lost = 0;
    Histogram rtt;
};

// Decides whether each probe to one target was answered or lost. It does no
// I/O and never reads the clock: the caller passes the time in, so the tests
// can control it.
class ProbeTracker {
public:
    explicit ProbeTracker(ProbeClock::duration timeout) : timeout_(timeout) {}

    // Records a new probe and returns its sequence number.
    std::uint16_t start_probe(ProbeClock::time_point now);

    // Records a reply. Returns false if no probe is waiting for it, which means
    // it is late, a duplicate or unknown. Such a reply changes no counters.
    bool record_reply(std::uint16_t sequence, ProbeClock::time_point now);

    // Counts every probe that has reached its timeout as lost.
    void expire(ProbeClock::time_point now);

    // When the oldest waiting probe times out, if there is one.
    std::optional<ProbeClock::time_point> next_deadline() const;

    const ProbeStats& stats() const { return stats_; }

private:
    struct PendingProbe {
        std::uint16_t sequence;
        ProbeClock::time_point sent_at;
    };

    ProbeClock::duration timeout_;
    std::uint16_t next_sequence_ = 0;
    std::deque<PendingProbe> pending_;  // oldest first
    ProbeStats stats_;
};
