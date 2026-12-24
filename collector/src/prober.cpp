#include "prober.h"

#include <poll.h>
#include <sys/eventfd.h>

#include <algorithm>
#include <cerrno>
#include <system_error>

Prober::Prober(const std::vector<Target>& targets, std::chrono::milliseconds interval,
               std::chrono::milliseconds timeout)
    : interval_(interval), stop_event_(eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)) {
    if (stop_event_.get() < 0) {
        throw std::system_error(errno, std::generic_category(), "eventfd");
    }
    const auto start = ProbeClock::now();
    for (const auto& target : targets) {
        probes_.emplace_back(target, timeout, start);
    }
    thread_ = std::thread(&Prober::run, this);
}

Prober::~Prober() {
    eventfd_write(stop_event_.get(), 1);  // wakes up poll() in run()
    thread_.join();
}

std::vector<TargetStats> Prober::snapshot() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    std::vector<TargetStats> result;
    for (const auto& probe : probes_) {
        result.push_back({probe.name, probe.tracker.stats()});
    }
    return result;
}

void Prober::run() {
    std::vector<pollfd> items;
    for (const auto& probe : probes_) {
        items.push_back({probe.socket.fd(), POLLIN, 0});
    }
    items.push_back({stop_event_.get(), POLLIN, 0});

    while (true) {
        if (poll(items.data(), items.size(), milliseconds_until_next_event()) < 0 &&
            errno != EINTR) {
            // Not recoverable. Leaving a thread this way ends the program, and
            // Docker then restarts the container.
            throw std::system_error(errno, std::generic_category(), "poll");
        }
        if (items.back().revents != 0) {
            return;
        }
        for (auto& probe : probes_) {
            receive_replies(probe);
            send_if_due(probe);
        }
    }
}

void Prober::receive_replies(Probe& probe) {
    while (const auto sequence = probe.socket.receive_reply()) {
        const auto now = ProbeClock::now();
        const std::lock_guard<std::mutex> lock(mutex_);
        probe.tracker.record_reply(*sequence, now);
    }
    const std::lock_guard<std::mutex> lock(mutex_);
    probe.tracker.expire(ProbeClock::now());
}

void Prober::send_if_due(Probe& probe) {
    const auto now = ProbeClock::now();
    if (now < probe.next_send) {
        return;
    }
    // Keep a steady rhythm, but do not send a burst to catch up after a pause.
    probe.next_send += interval_;
    if (probe.next_send <= now) {
        probe.next_send = now + interval_;
    }
    std::uint16_t sequence = 0;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        sequence = probe.tracker.start_probe(ProbeClock::now());
    }
    // If sending fails (for example, no route), no reply will come and the
    // probe is counted as lost after its timeout, like any other.
    probe.socket.send_request(sequence);
}

// Only the prober thread changes the trackers, so it can read them unlocked.
int Prober::milliseconds_until_next_event() const {
    auto next = ProbeClock::time_point::max();
    for (const auto& probe : probes_) {
        next = std::min(next, probe.next_send);
        if (const auto deadline = probe.tracker.next_deadline()) {
            next = std::min(next, *deadline);
        }
    }
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(next - ProbeClock::now());
    return static_cast<int>(std::max<std::chrono::milliseconds::rep>(left.count(), 0));
}
