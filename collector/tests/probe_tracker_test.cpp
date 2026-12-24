#include "probe_tracker.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>

#include "check.h"

namespace {

using std::chrono::milliseconds;

constexpr milliseconds kTimeout{1000};
const ProbeClock::time_point kStart{};

// sent, replies, lost
void check_stats(const ProbeTracker& tracker, std::uint64_t sent, std::uint64_t replies,
                 std::uint64_t lost) {
    CHECK_EQUAL(tracker.stats().sent, sent);
    CHECK_EQUAL(tracker.stats().replies, replies);
    CHECK_EQUAL(tracker.stats().lost, lost);
    // Every reply adds exactly one value to the histogram.
    CHECK_EQUAL(tracker.stats().rtt.cumulative_counts().back(), replies);
}

void reply_is_matched_by_sequence() {
    ProbeTracker tracker(kTimeout);
    const auto first = tracker.start_probe(kStart);
    const auto second = tracker.start_probe(kStart + milliseconds(100));
    // Out of order: the second probe is answered first, after 150 ms.
    CHECK_EQUAL(tracker.record_reply(second, kStart + milliseconds(250)), true);
    CHECK_EQUAL(tracker.stats().rtt.sum(), 0.15);
    check_stats(tracker, 2, 1, 0);
    // The first probe is answered after 500 ms.
    CHECK_EQUAL(tracker.record_reply(first, kStart + milliseconds(500)), true);
    CHECK_EQUAL(tracker.stats().rtt.sum(), 0.65);
    check_stats(tracker, 2, 2, 0);
}

void probe_is_lost_only_after_timeout() {
    ProbeTracker tracker(kTimeout);
    tracker.start_probe(kStart);
    tracker.expire(kStart + kTimeout - milliseconds(1));
    check_stats(tracker, 1, 0, 0);
    tracker.expire(kStart + kTimeout);
    check_stats(tracker, 1, 0, 1);
    tracker.expire(kStart + kTimeout * 2);
    check_stats(tracker, 1, 0, 1);
}

void only_old_probes_expire() {
    ProbeTracker tracker(kTimeout);
    tracker.start_probe(kStart);
    const auto recent = tracker.start_probe(kStart + milliseconds(600));
    tracker.expire(kStart + milliseconds(1100));
    check_stats(tracker, 2, 0, 1);
    CHECK_EQUAL(tracker.record_reply(recent, kStart + milliseconds(1200)), true);
    check_stats(tracker, 2, 1, 1);
}

void late_reply_is_ignored() {
    ProbeTracker tracker(kTimeout);
    const auto sequence = tracker.start_probe(kStart);
    tracker.expire(kStart + kTimeout);
    CHECK_EQUAL(tracker.record_reply(sequence, kStart + milliseconds(1500)), false);
    check_stats(tracker, 1, 0, 1);
}

// The reply arrives late, but before expire() has had a chance to run.
void late_reply_before_expire_counts_as_lost() {
    ProbeTracker tracker(kTimeout);
    const auto sequence = tracker.start_probe(kStart);
    CHECK_EQUAL(tracker.record_reply(sequence, kStart + milliseconds(1500)), false);
    check_stats(tracker, 1, 0, 1);
}

void duplicate_reply_is_ignored() {
    ProbeTracker tracker(kTimeout);
    const auto sequence = tracker.start_probe(kStart);
    CHECK_EQUAL(tracker.record_reply(sequence, kStart + milliseconds(10)), true);
    CHECK_EQUAL(tracker.record_reply(sequence, kStart + milliseconds(20)), false);
    tracker.expire(kStart + kTimeout * 2);
    check_stats(tracker, 1, 1, 0);
}

void unknown_reply_is_ignored() {
    ProbeTracker tracker(kTimeout);
    const auto sequence = tracker.start_probe(kStart);
    const auto unknown = static_cast<std::uint16_t>(sequence + 1);
    CHECK_EQUAL(tracker.record_reply(unknown, kStart + milliseconds(10)), false);
    check_stats(tracker, 1, 0, 0);
}

void sequence_number_wraps() {
    ProbeTracker tracker(kTimeout);
    constexpr std::uint64_t kProbes = 70000;  // more than 65536
    for (std::uint64_t i = 0; i < kProbes; ++i) {
        const auto now = kStart + milliseconds(10) * i;
        const auto sequence = tracker.start_probe(now);
        CHECK_EQUAL(tracker.record_reply(sequence, now + milliseconds(1)), true);
    }
    check_stats(tracker, kProbes, kProbes, 0);
}

void next_deadline_is_the_oldest_probe() {
    ProbeTracker tracker(kTimeout);
    CHECK_EQUAL(tracker.next_deadline().has_value(), false);
    const auto first = tracker.start_probe(kStart);
    tracker.start_probe(kStart + milliseconds(300));
    CHECK_EQUAL(tracker.next_deadline() == kStart + kTimeout, true);
    tracker.record_reply(first, kStart + milliseconds(400));
    CHECK_EQUAL(tracker.next_deadline() == kStart + milliseconds(1300), true);
}

}  // namespace

int main() {
    RUN_TEST(reply_is_matched_by_sequence);
    RUN_TEST(probe_is_lost_only_after_timeout);
    RUN_TEST(only_old_probes_expire);
    RUN_TEST(late_reply_is_ignored);
    RUN_TEST(late_reply_before_expire_counts_as_lost);
    RUN_TEST(duplicate_reply_is_ignored);
    RUN_TEST(unknown_reply_is_ignored);
    RUN_TEST(sequence_number_wraps);
    RUN_TEST(next_deadline_is_the_oldest_probe);
    return failed_checks == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
