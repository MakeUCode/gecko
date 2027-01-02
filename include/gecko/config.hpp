#pragma once

#include <string>
#include <vector>

namespace gecko {

struct Config {
    std::string url;
    std::string method = "GET";
    std::string body;
    std::vector<std::string> headers;
    int requests = 1;
    int duration_seconds = 0;
    int concurrency = 1;
    int timeout_seconds = 10;
    bool auto_mode = false;
    bool quiet = false;
    bool follow_redirects = false;
    std::string auto_path = "/";
};

} // namespace gecko
