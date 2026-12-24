#include "metrics.h"

#include <cstdint>
#include <string_view>

namespace {

struct MetricDefinition {
    std::string_view name;
    std::string_view help;
    TrafficCounters InterfaceStats::*direction;
    std::uint64_t TrafficCounters::*counter;
};

constexpr MetricDefinition kMetrics[] = {
    {"net_telemetry_receive_bytes_total", "Bytes received by the interface.",
     &InterfaceStats::receive, &TrafficCounters::bytes},
    {"net_telemetry_receive_packets_total", "Packets received by the interface.",
     &InterfaceStats::receive, &TrafficCounters::packets},
    {"net_telemetry_receive_errors_total", "Receive errors on the interface.",
     &InterfaceStats::receive, &TrafficCounters::errors},
    {"net_telemetry_receive_drops_total", "Received packets that were dropped.",
     &InterfaceStats::receive, &TrafficCounters::drops},
    {"net_telemetry_transmit_bytes_total", "Bytes sent by the interface.",
     &InterfaceStats::transmit, &TrafficCounters::bytes},
    {"net_telemetry_transmit_packets_total", "Packets sent by the interface.",
     &InterfaceStats::transmit, &TrafficCounters::packets},
    {"net_telemetry_transmit_errors_total", "Transmit errors on the interface.",
     &InterfaceStats::transmit, &TrafficCounters::errors},
    {"net_telemetry_transmit_drops_total", "Outgoing packets that were dropped.",
     &InterfaceStats::transmit, &TrafficCounters::drops},
};

// The format requires these three characters to be escaped in label values.
std::string escape_label(std::string_view value) {
    std::string escaped;
    for (const char c : value) {
        if (c == '\n') {
            escaped += "\\n";
            continue;
        }
        if (c == '\\' || c == '"') {
            escaped += '\\';
        }
        escaped += c;
    }
    return escaped;
}

}  // namespace

std::string format_metrics(const std::vector<InterfaceStats>& interfaces) {
    std::string out;
    for (const auto& metric : kMetrics) {
        out.append("# HELP ").append(metric.name).append(" ").append(metric.help).append("\n");
        out.append("# TYPE ").append(metric.name).append(" counter\n");
        for (const auto& interface : interfaces) {
            const std::uint64_t value = (interface.*metric.direction).*metric.counter;
            out.append(metric.name)
                .append("{interface=\"")
                .append(escape_label(interface.name))
                .append("\"} ")
                .append(std::to_string(value))
                .append("\n");
        }
    }
    return out;
}
