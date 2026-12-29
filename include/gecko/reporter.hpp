#pragma once

#include "gecko/config.hpp"
#include "gecko/metrics.hpp"

namespace gecko {

void print_banner();

void print_report(const Config& config, const Metrics& metrics);

bool print_auto_verdict(const Metrics& metrics);

} // namespace gecko
