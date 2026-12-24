#include "config.h"

#include <charconv>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace {

// docker-compose.yml adds the "lab" target, which exists only there.
constexpr const char* kDefaultTargets = "cloudflare=1.1.1.1,google=8.8.8.8";

int read_number(const char* variable, int default_value, int min, int max) {
    const char* value = std::getenv(variable);
    if (value == nullptr) {
        return default_value;
    }
    const std::string_view text(value);
    const char* end = text.data() + text.size();
    int number = 0;
    const auto [stop, error] = std::from_chars(text.data(), end, number);
    if (error != std::errc{} || stop != end || number < min || number > max) {
        throw std::runtime_error(std::string(variable) + " must be a number from " +
                                 std::to_string(min) + " to " + std::to_string(max) + ", got \"" +
                                 value + "\"");
    }
    return number;
}

std::vector<Target> read_targets(const char* variable) {
    const char* value = std::getenv(variable);
    try {
        return parse_targets(value == nullptr ? kDefaultTargets : value);
    } catch (const std::invalid_argument& error) {
        throw std::runtime_error(std::string(variable) + ": " + error.what());
    }
}

}  // namespace

Config load_config() {
    Config config;
    config.port = static_cast<std::uint16_t>(read_number("COLLECTOR_PORT", 9200, 1, 65535));
    config.targets = read_targets("PROBE_TARGETS");
    // With these limits at most 6000 probes per target wait at the same time,
    // so the 16-bit sequence numbers of waiting probes are always different.
    config.probe_interval =
        std::chrono::milliseconds(read_number("PROBE_INTERVAL_MS", 1000, 10, 3600000));
    config.probe_timeout =
        std::chrono::milliseconds(read_number("PROBE_TIMEOUT_MS", 2000, 1, 60000));
    return config;
}
