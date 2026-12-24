#pragma once

#include <optional>
#include <string>

// Returns the whole file, or std::nullopt if it cannot be read.
std::optional<std::string> read_file(const std::string& path);
