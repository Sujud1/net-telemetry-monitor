#pragma once

#include <chrono>
#include <cstdint>
#include <vector>

#include "targets.h"

struct Config {
    std::uint16_t port = 0;
    std::vector<Target> targets;
    std::chrono::milliseconds probe_interval{};
    std::chrono::milliseconds probe_timeout{};
};

// Reads the settings from environment variables and uses defaults for the ones
// that are not set. Throws std::runtime_error if a value is invalid.
Config load_config();
