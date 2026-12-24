#include "histogram.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "check.h"

namespace {

constexpr std::size_t kInfinity = Histogram::kBounds.size();

void bounds_are_increasing() {
    for (std::size_t i = 1; i < Histogram::kBounds.size(); ++i) {
        CHECK_EQUAL(Histogram::kBounds[i - 1] < Histogram::kBounds[i], true);
    }
}

// The dashboard's latency colors change at 100 ms and 250 ms. They are only
// reliable while both values are bucket bounds.
void dashboard_thresholds_are_bounds() {
    for (const double threshold : {0.1, 0.25}) {
        const auto& bounds = Histogram::kBounds;
        CHECK_EQUAL(std::count(bounds.begin(), bounds.end(), threshold), 1);
    }
}

void value_on_a_bound_belongs_to_that_bucket() {
    for (std::size_t i = 0; i < Histogram::kBounds.size(); ++i) {
        Histogram histogram;
        histogram.observe(Histogram::kBounds[i]);
        const auto counts = histogram.cumulative_counts();
        CHECK_EQUAL(counts[i], std::uint64_t{1});
        if (i > 0) {
            CHECK_EQUAL(counts[i - 1], std::uint64_t{0});
        }
    }
}

void buckets_are_cumulative() {
    Histogram histogram;
    histogram.observe(0.00001);  // below the first bound
    histogram.observe(0.0003);
    histogram.observe(0.12);
    histogram.observe(100.0);  // above the last bound
    const auto counts = histogram.cumulative_counts();
    for (std::size_t i = 0; i < Histogram::kBounds.size(); ++i) {
        const double bound = Histogram::kBounds[i];
        const std::uint64_t expected = bound < 0.0003 ? 1 : bound < 0.12 ? 2 : 3;
        CHECK_EQUAL(counts[i], expected);
    }
    CHECK_EQUAL(counts[kInfinity], std::uint64_t{4});
}

void sum_adds_all_values() {
    Histogram histogram;
    histogram.observe(0.5);
    histogram.observe(0.25);
    CHECK_EQUAL(histogram.sum(), 0.75);
}

}  // namespace

int main() {
    RUN_TEST(bounds_are_increasing);
    RUN_TEST(dashboard_thresholds_are_bounds);
    RUN_TEST(value_on_a_bound_belongs_to_that_bucket);
    RUN_TEST(buckets_are_cumulative);
    RUN_TEST(sum_adds_all_values);
    return failed_checks == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
