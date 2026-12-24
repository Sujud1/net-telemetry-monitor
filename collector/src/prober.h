#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "file_descriptor.h"
#include "icmp_socket.h"
#include "probe_tracker.h"
#include "targets.h"

struct TargetStats {
    std::string target;
    ProbeStats stats;
};

// Probes all targets from one background thread. It waits for all sockets at
// once with poll(), so a target that never answers delays nothing else.
class Prober {
public:
    // Opens the sockets and starts probing. Throws std::system_error on failure.
    Prober(const std::vector<Target>& targets, std::chrono::milliseconds interval,
           std::chrono::milliseconds timeout);

    // Stops the thread and waits for it to finish.
    ~Prober();
    Prober(const Prober&) = delete;
    Prober& operator=(const Prober&) = delete;

    // Returns a copy of the current counters. Safe to call from any thread.
    std::vector<TargetStats> snapshot() const;

private:
    struct Probe {
        Probe(const Target& target, ProbeClock::duration timeout, ProbeClock::time_point start)
            : name(target.name), socket(target.address), tracker(timeout), next_send(start) {}

        std::string name;
        IcmpSocket socket;
        ProbeTracker tracker;  // protected by mutex_
        ProbeClock::time_point next_send;
    };

    void run();
    void receive_replies(Probe& probe);
    void send_if_due(Probe& probe);
    int milliseconds_until_next_event() const;

    std::chrono::milliseconds interval_;
    std::deque<Probe> probes_;  // a deque, because a Probe cannot be moved
    mutable std::mutex mutex_;
    FileDescriptor stop_event_;
    std::thread thread_;  // last, so everything it uses is ready when it starts
};
