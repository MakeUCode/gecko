#include "gecko/cli.hpp"
#include "gecko/reporter.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

namespace gecko {

namespace {

bool parse_positive_int(const std::string& text, int& out_value) {
    try {
        std::size_t parsed_chars = 0;
        int value = std::stoi(text, &parsed_chars);

        if (parsed_chars != text.size() || value <= 0) {
            return false;
        }

        out_value = value;
        return true;
    } catch (const std::invalid_argument&) {
        return false;
    } catch (const std::out_of_range&) {
        return false;
    }
}

bool parse_duration_seconds(const std::string& text, int& out_seconds) {
    if (text.size() < 2) {
        return false;
    }
    const char unit = text.back();
    long long multiplier = 0;
    if (unit == 's' || unit == 'S') {
        multiplier = 1;
    } else if (unit == 'm' || unit == 'M') {
        multiplier = 60;
    } else {
        return false;
    }

    long long value = 0;
    const long long max_value = std::numeric_limits<int>::max() / multiplier;
    for (std::size_t i = 0; i + 1 < text.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        if (!std::isdigit(ch)) {
            return false;
        }
        const long long digit = ch - '0';
        if (value > (max_value - digit) / 10) {
            return false;
        }
        value = value * 10 + digit;
    }

    if (value <= 0) {
        return false;
    }
    out_seconds = static_cast<int>(value * multiplier);
    return true;
}

std::string to_upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

CliResult make_error(const std::string& message) {
    CliResult result;
    result.action = CliAction::Error;
    result.error_message = message;
    return result;
}

} // namespace

std::string join_auto_url(std::string_view base, std::string_view path) {
    while (base.ends_with('/')) {
        base.remove_suffix(1);
    }
    while (path.starts_with('/')) {
        path.remove_prefix(1);
    }
    std::string url(base);
    url += '/';
    url += path;
    return url;
}

bool is_localhost_url(std::string_view url) {
    const auto scheme_end = url.find("://");
    if (scheme_end == std::string_view::npos) {
        return false;
    }
    const auto scheme = to_upper(std::string(url.substr(0, scheme_end)));
    if (scheme != "HTTP" && scheme != "HTTPS") {
        return false;
    }

    const auto authority_start = scheme_end + 3;
    auto authority = url.substr(authority_start);
    authority = authority.substr(0, authority.find_first_of("/?#"));
    const auto userinfo_end = authority.rfind('@');
    if (userinfo_end != std::string_view::npos) {
        authority.remove_prefix(userinfo_end + 1);
    }
    const auto host = authority.substr(0, authority.find(':'));
    return to_upper(std::string(host)) == "LOCALHOST";
}

CliResult parse_cli(int argc, char* argv[]) {
    if (argc < 2) {
        return make_error("No command provided. Run 'gecko --help' for usage.");
    }

    std::string_view command(argv[1]);

    if (command == "--help" || command == "-h") {
        CliResult result;
        result.action = CliAction::Help;
        return result;
    }

    if (command == "--version" || command == "-v") {
        CliResult result;
        result.action = CliAction::Version;
        return result;
    }

    if (command != "run" && command != "auto") {
        return make_error("Unknown command '" + std::string(command) +
                          "'. Run 'gecko --help' for usage.");
    }

    Config config;
    if (command == "auto") {
        config.auto_mode = true;
        config.requests = 1000;
        config.concurrency = 20;
        config.timeout_seconds = 5;
    }

    bool method_explicitly_set = false;
    bool requests_explicitly_set = false;
    bool duration_explicitly_set = false;
    int start_index = 2;

    if (config.auto_mode && argc > 2 && argv[2][0] != '-') {
        config.url = argv[2];
        start_index = 3;
    }

    for (int i = start_index; i < argc; ++i) {
        std::string_view flag(argv[i]);

        auto next_value = [&](std::string& out) -> bool {
            if (i + 1 >= argc) {
                return false;
            }
            out = argv[++i];
            return true;
        };

        if (flag == "--url" || flag == "-u") {
            if (!next_value(config.url)) {
                return make_error("Missing value for --url.");
            }
        } else if (flag == "--requests" || flag == "-n") {
            std::string raw;
            if (!next_value(raw) || !parse_positive_int(raw, config.requests)) {
                return make_error("--requests must be a positive integer.");
            }
            requests_explicitly_set = true;
        } else if (flag == "--duration" || flag == "-D") {
            std::string raw;
            if (!next_value(raw) || !parse_duration_seconds(raw, config.duration_seconds)) {
                return make_error("--duration must be a positive integer followed by 's' or 'm' (e.g. 15s, 2m).");
            }
            duration_explicitly_set = true;
        } else if (flag == "--concurrency" || flag == "-c") {
            std::string raw;
            if (!next_value(raw) || !parse_positive_int(raw, config.concurrency)) {
                return make_error("--concurrency must be a positive integer.");
            }
        } else if (flag == "--timeout" || flag == "-t") {
            std::string raw;
            if (!next_value(raw) || !parse_positive_int(raw, config.timeout_seconds)) {
                return make_error("--timeout must be a positive integer (seconds).");
            }
        } else if (flag == "--quiet" || flag == "-q") {
            config.quiet = true;
        } else if (flag == "--follow-redirects" || flag == "-L") {
            config.follow_redirects = true;
        } else if (flag == "--method" || flag == "-X") {
            std::string raw;
            if (!next_value(raw)) {
                return make_error("Missing value for --method.");
            }
            config.method = to_upper(raw);
            method_explicitly_set = true;
            if (config.method != "GET" && config.method != "POST") {
                return make_error("--method must be GET or POST.");
            }
        } else if (flag == "--body" || flag == "-d") {
            if (!next_value(config.body)) {
                return make_error("Missing value for --body.");
            }
            if (!method_explicitly_set) {
                config.method = "POST";
            }
        } else if (flag == "--header" || flag == "-H") {
            std::string header;
            if (!next_value(header) || header.find(':') == std::string::npos) {
                return make_error("--header must be formatted as 'Key: Value'.");
            }
            config.headers.push_back(header);
        } else {
            return make_error("Unknown option '" + std::string(flag) + "'.");
        }
    }

    if (requests_explicitly_set && duration_explicitly_set) {
        return make_error("Cannot combine --requests and --duration; specify one mode.");
    }
    if (config.auto_mode && config.url.starts_with('/')) {
        if (config.url.starts_with("//")) {
            return make_error("Auto-detection requires a path starting with a single '/', such as /api/health.");
        }
        config.auto_path = config.url;
        config.url.clear();
    }
    if (!config.auto_mode && config.url.empty()) {
        return make_error("Missing required --url option.");
    }

    CliResult result;
    result.action = CliAction::Run;
    result.config = config;
    return result;
}

void print_help() {
    print_banner();
    std::cout << "Usage:\n"
              << "  gecko --help\n"
              << "  gecko --version\n"
              << "  gecko run --url <URL> [options]\n"
              << "  gecko auto [URL|/path] [options]\n\n"
              << "Commands:\n"
              << "  run                    Run a custom load test against --url\n"
              << "  auto                   Auto-detect local server (optionally with /path), or use URL; preflight, send 1000 requests @ 20 concurrency, and run PASS/FAIL check\n\n"
              << "Options:\n"
              << "  -u, --url <URL>            Target URL to test (required for 'run')\n"
              << "  -n, --requests <N>         Total number of requests (default: 1, or 1000 for 'auto')\n"
              << "  -D, --duration <TIME>      Fixed test duration with 's' or 'm' unit (e.g. 15s, 2m)\n"
              << "  -c, --concurrency <N>      Max concurrent requests in flight (default: 1, or 20 for 'auto')\n"
              << "  -t, --timeout <SECONDS>    Request timeout in seconds (default: 10, or 5 for 'auto')\n"
              << "  -X, --method <GET|POST>    HTTP method (default: GET, or POST if --body set)\n"
              << "  -d, --body <DATA>          HTTP request body payload (e.g. JSON)\n"
              << "  -q, --quiet                Suppress live progress (keep the final report)\n"
              << "  -H, --header <Key:Value>   Custom HTTP header (may be specified multiple times)\n"
              << "  -L, --follow-redirects     Follow HTTP/HTTPS redirects (max 10 hops)\n";
}

void print_version() {
    std::cout << "gecko 0.1.0\n";
}

} // namespace gecko
