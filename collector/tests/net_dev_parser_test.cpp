#include "net_dev_parser.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "check.h"

namespace {

const std::string kHeader =
    "Inter-|   Receive                                                |  Transmit\n"
    " face |bytes    packets errs drop fifo frame compressed multicast|bytes    packets errs drop "
    "fifo colls carrier compressed\n";

// Every value is different, so reading the wrong column fails the test.
const std::string kEth0 = "  eth0: 101 102 103 104 105 106 107 108 201 202 203 204 205 206 207 208\n";
const std::string kLoopback = "    lo: 11 12 13 14 15 16 17 18 21 22 23 24 25 26 27 28\n";

void check_only_eth0(const ParseResult& result) {
    CHECK_EQUAL(result.interfaces.size(), std::size_t{1});
    if (result.interfaces.size() == 1) {
        CHECK_EQUAL(result.interfaces[0].name, "eth0");
    }
}

void normal_input() {
    const auto result = parse_net_dev(kHeader + kEth0);
    CHECK_EQUAL(result.malformed_lines, std::size_t{0});
    check_only_eth0(result);
    if (result.interfaces.empty()) {
        return;
    }
    const auto& eth0 = result.interfaces[0];
    CHECK_EQUAL(eth0.receive.bytes, std::uint64_t{101});
    CHECK_EQUAL(eth0.receive.packets, std::uint64_t{102});
    CHECK_EQUAL(eth0.receive.errors, std::uint64_t{103});
    CHECK_EQUAL(eth0.receive.drops, std::uint64_t{104});
    CHECK_EQUAL(eth0.transmit.bytes, std::uint64_t{201});
    CHECK_EQUAL(eth0.transmit.packets, std::uint64_t{202});
    CHECK_EQUAL(eth0.transmit.errors, std::uint64_t{203});
    CHECK_EQUAL(eth0.transmit.drops, std::uint64_t{204});
}

void empty_input() {
    for (const auto& text : {std::string{}, kHeader}) {
        const auto result = parse_net_dev(text);
        CHECK_EQUAL(result.interfaces.size(), std::size_t{0});
        CHECK_EQUAL(result.malformed_lines, std::size_t{0});
    }
}

void malformed_line_is_skipped() {
    const std::string bad_lines[] = {
        "no colon here\n",
        "  bad: 1 2 3\n",                                     // too few fields
        "  bad: 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17\n",  // too many fields
        "  bad: 1 2 x 4 5 6 7 8 9 10 11 12 13 14 15 16\n",     // not a number
        "  bad: -1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16\n",    // negative
        "  bad: 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16abc\n",  // text after a number
        "     : 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16\n",     // no name
    };
    for (const auto& bad : bad_lines) {
        const auto result = parse_net_dev(kHeader + bad + kEth0);
        CHECK_EQUAL(result.malformed_lines, std::size_t{1});
        check_only_eth0(result);
    }
}

void several_interfaces() {
    const auto result = parse_net_dev(kHeader + kLoopback + kEth0);
    CHECK_EQUAL(result.interfaces.size(), std::size_t{2});
    if (result.interfaces.size() != 2) {
        return;
    }
    CHECK_EQUAL(result.interfaces[0].name, "lo");
    CHECK_EQUAL(result.interfaces[0].receive.bytes, std::uint64_t{11});
    CHECK_EQUAL(result.interfaces[1].name, "eth0");
    CHECK_EQUAL(result.interfaces[1].transmit.bytes, std::uint64_t{201});
}

void values_larger_than_32_bits() {
    // 2^32 + 1, and the largest 64-bit value.
    const auto result = parse_net_dev(
        kHeader + "eth0: 4294967297 0 0 0 0 0 0 0 18446744073709551615 0 0 0 0 0 0 0\n");
    check_only_eth0(result);
    if (result.interfaces.empty()) {
        return;
    }
    CHECK_EQUAL(result.interfaces[0].receive.bytes, std::uint64_t{4294967297});
    CHECK_EQUAL(result.interfaces[0].transmit.bytes, std::uint64_t{18446744073709551615U});
}

void value_larger_than_64_bits_is_malformed() {
    const auto result =
        parse_net_dev(kHeader + "eth0: 18446744073709551616 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n");
    CHECK_EQUAL(result.interfaces.size(), std::size_t{0});
    CHECK_EQUAL(result.malformed_lines, std::size_t{1});
}

void no_space_after_colon_and_no_final_newline() {
    const auto result = parse_net_dev(kHeader + "eth0:1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16");
    CHECK_EQUAL(result.malformed_lines, std::size_t{0});
    check_only_eth0(result);
}

}  // namespace

int main() {
    RUN_TEST(normal_input);
    RUN_TEST(empty_input);
    RUN_TEST(malformed_line_is_skipped);
    RUN_TEST(several_interfaces);
    RUN_TEST(values_larger_than_32_bits);
    RUN_TEST(value_larger_than_64_bits_is_malformed);
    RUN_TEST(no_space_after_colon_and_no_final_newline);
    return failed_checks == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
