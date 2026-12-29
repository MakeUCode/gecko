#pragma once

#include "gecko/config.hpp"
#include "gecko/request_result.hpp"

#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace gecko {

struct LoadTestOutput {
    std::vector<RequestResult> results;
    std::chrono::duration<double> total_duration{0.0};
};

std::optional<std::string> detect_local_server(int timeout_seconds = 1);

RequestResult preflight_check(const Config& config);

LoadTestOutput run_load_test(const Config& config);

} // namespace gecko
