#include "histogram.h"

#include <algorithm>
#include <numeric>

void Histogram::observe(double seconds) {
    // The first bound that is >= the value. Past the end means +Inf.
    const auto bound = std::lower_bound(kBounds.begin(), kBounds.end(), seconds);
    ++counts_[static_cast<std::size_t>(bound - kBounds.begin())];
    sum_ += seconds;
}

std::array<std::uint64_t, Histogram::kBounds.size() + 1> Histogram::cumulative_counts() const {
    auto cumulative = counts_;
    std::partial_sum(counts_.begin(), counts_.end(), cumulative.begin());
    return cumulative;
}
