#pragma once

#include <string>

namespace gecko {

struct Config {
    std::string url;
    int requests = 1;
    int concurrency = 1;
    int timeout_seconds = 10;
};

} // namespace gecko
