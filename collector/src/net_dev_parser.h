#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Counters for one direction (receive or transmit) of one interface.
struct TrafficCounters {
    std::uint64_t bytes = 0;
    std::uint64_t packets = 0;
    std::uint64_t errors = 0;
    std::uint64_t drops = 0;
};

struct InterfaceStats {
    std::string name;
    TrafficCounters receive;
    TrafficCounters transmit;
};

struct ParseResult {
    std::vector<InterfaceStats> interfaces;
    std::size_t malformed_lines = 0;
};

// Parses text in the format of /proc/net/dev. It does no I/O.
// A malformed line is skipped and counted, so one bad line does not hide
// the other interfaces.
ParseResult parse_net_dev(std::string_view text);
