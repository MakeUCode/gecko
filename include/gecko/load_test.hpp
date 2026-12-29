#pragma once

#include "gecko/config.hpp"
#include "gecko/request_result.hpp"

#include <chrono>
#include <vector>

namespace gecko {

struct LoadTestOutput {
    std::vector<RequestResult> results;
    std::chrono::duration<double> total_duration{0.0};
};

LoadTestOutput run_load_test(const Config& config);

} // namespace gecko
