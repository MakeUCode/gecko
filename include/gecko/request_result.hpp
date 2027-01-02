#pragma once

#include <chrono>
#include <string>

namespace gecko {

enum class RequestErrorKind {
    None,
    Timeout,
    Connection,
    Other,
};

struct RequestResult {
    long status_code = 0;
    long redirect_count = 0;
    std::chrono::duration<double, std::milli> latency{0.0};
    bool success = false;
    std::string effective_url;
    std::string error_message;
    RequestErrorKind error_kind = RequestErrorKind::None;
};

} // namespace gecko
