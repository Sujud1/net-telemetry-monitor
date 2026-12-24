#pragma once

#include <netinet/in.h>

#include <string>
#include <string_view>
#include <vector>

struct Target {
    std::string name;
    in_addr address{};
};

// Parses a list such as "cloudflare=1.1.1.1,google=8.8.8.8".
// Throws std::invalid_argument with a clear message if any entry is wrong.
std::vector<Target> parse_targets(std::string_view text);
