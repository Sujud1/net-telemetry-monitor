#pragma once

#include <string>
#include <vector>

#include "net_dev_parser.h"
#include "prober.h"

// Both functions return text in the Prometheus exposition format.
std::string format_interface_metrics(const std::vector<InterfaceStats>& interfaces);
std::string format_probe_metrics(const std::vector<TargetStats>& targets);
