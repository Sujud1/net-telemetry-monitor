#include "metrics.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"

namespace {

std::size_t count(const std::string& text, const std::string& part) {
    std::size_t found = 0;
    for (auto at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) {
        ++found;
    }
    return found;
}

// The whole line must match, so a wrong value or a missing label fails.
void check_has_line(const std::string& text, const std::string& line) {
    if (count("\n" + text, "\n" + line + "\n") != 1) {
        std::cerr << "expected exactly once: " << line << "\nin:\n" << text;
        ++failed_checks;
    }
}

// Every value is different, so exporting the wrong counter fails the test.
InterfaceStats example_interface(const std::string& name) {
    InterfaceStats interface;
    interface.name = name;
    interface.receive = {101, 102, 103, 104};
    interface.transmit = {201, 202, 203, 204};
    return interface;
}

void each_interface_counter_has_its_own_metric() {
    const auto text = format_interface_metrics({example_interface("eth0")});
    check_has_line(text, "net_telemetry_receive_bytes_total{interface=\"eth0\"} 101");
    check_has_line(text, "net_telemetry_receive_packets_total{interface=\"eth0\"} 102");
    check_has_line(text, "net_telemetry_receive_errors_total{interface=\"eth0\"} 103");
    check_has_line(text, "net_telemetry_receive_drops_total{interface=\"eth0\"} 104");
    check_has_line(text, "net_telemetry_transmit_bytes_total{interface=\"eth0\"} 201");
    check_has_line(text, "net_telemetry_transmit_packets_total{interface=\"eth0\"} 202");
    check_has_line(text, "net_telemetry_transmit_errors_total{interface=\"eth0\"} 203");
    check_has_line(text, "net_telemetry_transmit_drops_total{interface=\"eth0\"} 204");
}

// Prometheus rejects the whole page if a metric has two TYPE lines.
void several_interfaces_share_one_header() {
    const auto text = format_interface_metrics({example_interface("lo"), example_interface("eth0")});
    CHECK_EQUAL(count(text, "# HELP "), std::size_t{8});
    CHECK_EQUAL(count(text, "# TYPE "), std::size_t{8});
    const std::string expected_start =
        "# HELP net_telemetry_receive_bytes_total Bytes received by the interface.\n"
        "# TYPE net_telemetry_receive_bytes_total counter\n"
        "net_telemetry_receive_bytes_total{interface=\"lo\"} 101\n"
        "net_telemetry_receive_bytes_total{interface=\"eth0\"} 101\n"
        "# HELP ";
    CHECK_EQUAL(text.substr(0, expected_start.size()), expected_start);
}

void largest_counter_is_not_rounded() {
    auto interface = example_interface("eth0");
    interface.receive.bytes = 18446744073709551615U;
    check_has_line(format_interface_metrics({interface}),
                   "net_telemetry_receive_bytes_total{interface=\"eth0\"} 18446744073709551615");
}

// Linux allows quotes and backslashes in interface names.
void special_characters_in_labels_are_escaped() {
    const auto text = format_interface_metrics({example_interface("a\"b\\c\nd")});
    check_has_line(text, "net_telemetry_receive_bytes_total{interface=\"a\\\"b\\\\c\\nd\"} 101");
}

void probe_counters_belong_to_their_target() {
    TargetStats first{"cloudflare", {}};
    first.stats.sent = 10;
    first.stats.replies = 7;
    first.stats.lost = 2;
    TargetStats second{"lab", {}};
    second.stats.sent = 20;
    const auto text = format_probe_metrics({first, second});
    check_has_line(text, "net_telemetry_probes_sent_total{target=\"cloudflare\"} 10");
    check_has_line(text, "net_telemetry_probe_replies_total{target=\"cloudflare\"} 7");
    check_has_line(text, "net_telemetry_probes_lost_total{target=\"cloudflare\"} 2");
    check_has_line(text, "net_telemetry_probes_sent_total{target=\"lab\"} 20");
    check_has_line(text, "net_telemetry_probes_lost_total{target=\"lab\"} 0");
    CHECK_EQUAL(count(text, "# TYPE "), std::size_t{4});
}

void histogram_has_buckets_sum_and_count() {
    TargetStats target{"lab", {}};
    target.stats.rtt.observe(0.0625);  // exact in binary, so the sum is exact too
    target.stats.rtt.observe(0.125);
    target.stats.rtt.observe(8.0);  // above the last bound
    const auto text = format_probe_metrics({target});
    const std::string name = "net_telemetry_probe_rtt_seconds";
    check_has_line(text, "# TYPE " + name + " histogram");
    // 20 bounds and +Inf
    CHECK_EQUAL(count(text, name + "_bucket{"), std::size_t{21});
    check_has_line(text, name + "_bucket{target=\"lab\",le=\"0.05\"} 0");
    check_has_line(text, name + "_bucket{target=\"lab\",le=\"0.075\"} 1");
    check_has_line(text, name + "_bucket{target=\"lab\",le=\"0.125\"} 2");
    check_has_line(text, name + "_bucket{target=\"lab\",le=\"5\"} 2");
    check_has_line(text, name + "_bucket{target=\"lab\",le=\"+Inf\"} 3");
    check_has_line(text, name + "_sum{target=\"lab\"} 8.1875");
    check_has_line(text, name + "_count{target=\"lab\"} 3");
}

void no_data_gives_headers_without_samples() {
    for (const auto& text : {format_interface_metrics({}), format_probe_metrics({})}) {
        CHECK_EQUAL(count(text, "# TYPE ") > 0, true);
        CHECK_EQUAL(count(text, "{"), std::size_t{0});
        CHECK_EQUAL(text.back(), '\n');
    }
}

}  // namespace

int main() {
    RUN_TEST(each_interface_counter_has_its_own_metric);
    RUN_TEST(several_interfaces_share_one_header);
    RUN_TEST(largest_counter_is_not_rounded);
    RUN_TEST(special_characters_in_labels_are_escaped);
    RUN_TEST(probe_counters_belong_to_their_target);
    RUN_TEST(histogram_has_buckets_sum_and_count);
    RUN_TEST(no_data_gives_headers_without_samples);
    return failed_checks == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
