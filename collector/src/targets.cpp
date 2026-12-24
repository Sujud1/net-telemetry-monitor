#include "targets.h"

#include <arpa/inet.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace {

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

bool is_valid_name(std::string_view name) {
    constexpr std::string_view allowed =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-";
    return !name.empty() && name.find_first_not_of(allowed) == std::string_view::npos;
}

// 0.x.x.x means "no address"; 224.0.0.0 and above are multicast or reserved.
bool is_single_host(in_addr address) {
    const auto first_byte = ntohl(address.s_addr) >> 24;
    return first_byte != 0 && first_byte < 224;
}

Target parse_target(std::string_view entry) {
    const std::string quoted = "target \"" + std::string(entry) + "\": ";
    const auto equals = entry.find('=');
    if (equals == std::string_view::npos) {
        throw std::invalid_argument(quoted + "expected name=address");
    }
    Target target;
    target.name = trim(entry.substr(0, equals));
    if (!is_valid_name(target.name)) {
        throw std::invalid_argument(quoted +
                                    "the name may only contain letters, digits, '_', '-' and '.'");
    }
    const std::string address(trim(entry.substr(equals + 1)));
    if (inet_pton(AF_INET, address.c_str(), &target.address) != 1 ||
        !is_single_host(target.address)) {
        throw std::invalid_argument(quoted + "\"" + address +
                                    "\" is not a usable IPv4 address (host names are not supported)");
    }
    return target;
}

}  // namespace

std::vector<Target> parse_targets(std::string_view text) {
    if (trim(text).empty()) {
        throw std::invalid_argument("the target list is empty");
    }
    std::vector<Target> targets;
    while (true) {
        const auto comma = text.find(',');
        Target target = parse_target(trim(text.substr(0, comma)));
        const bool duplicate = std::any_of(targets.begin(), targets.end(), [&](const Target& other) {
            return other.name == target.name;
        });
        if (duplicate) {
            throw std::invalid_argument("target name \"" + target.name + "\" is used twice");
        }
        targets.push_back(std::move(target));
        if (comma == std::string_view::npos) {
            return targets;
        }
        text.remove_prefix(comma + 1);
    }
}
