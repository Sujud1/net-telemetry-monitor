#include "net_dev_parser.h"

#include <array>
#include <charconv>
#include <optional>
#include <system_error>
#include <utility>

namespace {

constexpr std::string_view kWhitespace = " \t\r";
constexpr std::size_t kHeaderLines = 2;

// Each line has 8 receive fields followed by 8 transmit fields. Both groups
// start with: bytes, packets, errs, drop.
constexpr std::size_t kFieldCount = 16;
constexpr std::size_t kTransmitOffset = 8;

using Fields = std::array<std::uint64_t, kFieldCount>;

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(kWhitespace);
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(kWhitespace);
    return text.substr(first, last - first + 1);
}

// Fails on text that is not a number, on negative numbers and on overflow.
std::optional<std::uint64_t> parse_number(std::string_view text) {
    std::uint64_t value = 0;
    const char* end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || stop != end) {
        return std::nullopt;
    }
    return value;
}

std::optional<Fields> parse_fields(std::string_view text) {
    Fields fields{};
    std::size_t count = 0;
    text = trim(text);
    while (!text.empty()) {
        const auto token = text.substr(0, text.find_first_of(kWhitespace));
        const auto value = parse_number(token);
        if (!value || count == kFieldCount) {
            return std::nullopt;
        }
        fields[count++] = *value;
        text = trim(text.substr(token.size()));
    }
    if (count != kFieldCount) {
        return std::nullopt;
    }
    return fields;
}

TrafficCounters make_counters(const Fields& fields, std::size_t offset) {
    return {fields[offset], fields[offset + 1], fields[offset + 2], fields[offset + 3]};
}

std::optional<InterfaceStats> parse_line(std::string_view line) {
    // The counters never contain ':', so the last one always ends the name.
    const auto colon = line.rfind(':');
    if (colon == std::string_view::npos) {
        return std::nullopt;
    }
    const auto name = trim(line.substr(0, colon));
    const auto fields = parse_fields(line.substr(colon + 1));
    if (name.empty() || !fields) {
        return std::nullopt;
    }
    return InterfaceStats{std::string(name), make_counters(*fields, 0),
                          make_counters(*fields, kTransmitOffset)};
}

}  // namespace

ParseResult parse_net_dev(std::string_view text) {
    ParseResult result;
    std::size_t line_number = 0;
    while (!text.empty()) {
        const auto newline = text.find('\n');
        const auto line = text.substr(0, newline);
        text = newline == std::string_view::npos ? std::string_view{} : text.substr(newline + 1);
        ++line_number;

        const bool is_header =
            line_number <= kHeaderLines && line.find('|') != std::string_view::npos;
        if (is_header || trim(line).empty()) {
            continue;
        }
        if (auto stats = parse_line(line)) {
            result.interfaces.push_back(std::move(*stats));
        } else {
            ++result.malformed_lines;
        }
    }
    return result;
}
