#pragma once

#include <chrono>
#include <string>

namespace gecko {

struct RequestResult {
    long status_code = 0;
    std::chrono::duration<double, std::milli> latency{0.0};
    bool success = false;
    std::string error_message;
};

} // namespace gecko
