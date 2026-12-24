#pragma once

#include <string>
#include <vector>

#include "net_dev_parser.h"

// Formats the counters in the Prometheus text exposition format.
std::string format_metrics(const std::vector<InterfaceStats>& interfaces);
