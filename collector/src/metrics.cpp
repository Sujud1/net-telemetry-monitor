#include "metrics.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

struct InterfaceMetric {
    std::string_view name;
    std::string_view help;
    TrafficCounters InterfaceStats::*direction;
    std::uint64_t TrafficCounters::*counter;
};

constexpr InterfaceMetric kInterfaceMetrics[] = {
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

struct ProbeMetric {
    std::string_view name;
    std::string_view help;
    std::uint64_t ProbeStats::*counter;
};

constexpr ProbeMetric kProbeMetrics[] = {
    {"net_telemetry_probes_sent_total", "ICMP echo probes sent to the target.", &ProbeStats::sent},
    {"net_telemetry_probe_replies_total", "Probes answered before the timeout.",
     &ProbeStats::replies},
    {"net_telemetry_probes_lost_total", "Probes not answered before the timeout.",
     &ProbeStats::lost},
};

constexpr std::string_view kRttName = "net_telemetry_probe_rtt_seconds";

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

// The shortest text that reads back as exactly the same number.
std::string format_double(double value) {
    char buffer[32];
    const auto result = std::to_chars(buffer, buffer + sizeof buffer, value);
    return std::string(buffer, result.ptr);
}

void append_header(std::string& out, std::string_view name, std::string_view help,
                   std::string_view type) {
    out.append("# HELP ").append(name).append(" ").append(help).append("\n");
    out.append("# TYPE ").append(name).append(" ").append(type).append("\n");
}

std::string label(std::string_view name, std::string_view value) {
    return std::string(name) + "=\"" + escape_label(value) + "\"";
}

void append_sample(std::string& out, std::string_view name, std::string_view labels,
                   std::string_view value) {
    out.append(name).append("{").append(labels).append("} ").append(value).append("\n");
}

void append_rtt_histogram(std::string& out, const TargetStats& target) {
    const std::string name(kRttName);
    const std::string target_label = label("target", target.target);
    const auto counts = target.stats.rtt.cumulative_counts();
    for (std::size_t i = 0; i < counts.size(); ++i) {
        const std::string bound =
            i < Histogram::kBounds.size() ? format_double(Histogram::kBounds[i]) : "+Inf";
        append_sample(out, name + "_bucket", target_label + "," + label("le", bound),
                      std::to_string(counts[i]));
    }
    append_sample(out, name + "_sum", target_label, format_double(target.stats.rtt.sum()));
    append_sample(out, name + "_count", target_label, std::to_string(counts.back()));
}

}  // namespace

std::string format_interface_metrics(const std::vector<InterfaceStats>& interfaces) {
    std::string out;
    for (const auto& metric : kInterfaceMetrics) {
        append_header(out, metric.name, metric.help, "counter");
        for (const auto& interface : interfaces) {
            append_sample(out, metric.name, label("interface", interface.name),
                          std::to_string((interface.*metric.direction).*metric.counter));
        }
    }
    return out;
}

std::string format_probe_metrics(const std::vector<TargetStats>& targets) {
    std::string out;
    for (const auto& metric : kProbeMetrics) {
        append_header(out, metric.name, metric.help, "counter");
        for (const auto& target : targets) {
            append_sample(out, metric.name, label("target", target.target),
                          std::to_string(target.stats.*metric.counter));
        }
    }
    append_header(out, kRttName, "Round-trip time of answered probes in seconds.", "histogram");
    for (const auto& target : targets) {
        append_rtt_histogram(out, target);
    }
    return out;
}
