#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Counts round-trip times in fixed buckets.
class Histogram {
public:
    // Upper bounds in seconds. The small ones suit a container on the same
    // machine, the large ones a slow internet connection. Keep 0.1 and 0.25:
    // the dashboard changes color at those values.
    static constexpr std::array<double, 20> kBounds = {
        0.00005, 0.0001, 0.00025, 0.0005, 0.001, 0.0025, 0.005, 0.01, 0.025, 0.05,
        0.075,   0.1,    0.11,    0.125,  0.15,  0.25,   0.5,   1.0,  2.0,   5.0};

    void observe(double seconds);

    // Values less than or equal to each bound. As Prometheus expects, each
    // bucket includes the smaller ones. The last entry is the +Inf bucket.
    std::array<std::uint64_t, kBounds.size() + 1> cumulative_counts() const;

    double sum() const { return sum_; }

private:
    std::array<std::uint64_t, kBounds.size() + 1> counts_{};
    double sum_ = 0;
};
