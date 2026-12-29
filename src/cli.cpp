#include "gecko/cli.hpp"

#include <cstddef>
#include <iostream>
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

CliResult make_error(const std::string& message) {
    CliResult result;
    result.action = CliAction::Error;
    result.error_message = message;
    return result;
}

} // namespace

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

    if (command != "run") {
        return make_error("Unknown command '" + std::string(command) +
                          "'. Run 'gecko --help' for usage.");
    }

    Config config;
    for (int i = 2; i < argc; ++i) {
        std::string_view flag(argv[i]);

        auto next_value = [&](std::string& out) -> bool {
            if (i + 1 >= argc) {
                return false;
            }
            out = argv[++i];
            return true;
        };

        if (flag == "--url") {
            if (!next_value(config.url)) {
                return make_error("Missing value for --url.");
            }
        } else if (flag == "--requests") {
            std::string raw;
            if (!next_value(raw) || !parse_positive_int(raw, config.requests)) {
                return make_error("--requests must be a positive integer.");
            }
        } else if (flag == "--concurrency") {
            std::string raw;
            if (!next_value(raw) || !parse_positive_int(raw, config.concurrency)) {
                return make_error("--concurrency must be a positive integer.");
            }
        } else if (flag == "--timeout") {
            std::string raw;
            if (!next_value(raw) || !parse_positive_int(raw, config.timeout_seconds)) {
                return make_error("--timeout must be a positive integer (seconds).");
            }
        } else {
            return make_error("Unknown option '" + std::string(flag) + "'.");
        }
    }

    if (config.url.empty()) {
        return make_error("Missing required --url option.");
    }

    CliResult result;
    result.action = CliAction::Run;
    result.config = config;
    return result;
}

void print_help() {
    std::cout << "Gecko - Lightweight HTTP Load Testing CLI\n\n"
              << "Usage:\n"
              << "  gecko --help\n"
              << "  gecko --version\n"
              << "  gecko run --url <URL> [options]\n\n"
              << "Options:\n"
              << "  --url <URL>            Target URL to test (required)\n"
              << "  --requests <N>         Total number of requests (default: 1)\n"
              << "  --concurrency <N>      Max concurrent requests (default: 1)\n"
              << "  --timeout <SECONDS>    Request timeout in seconds (default: 10)\n";
}

void print_version() {
    std::cout << "gecko 0.1.0\n";
}

} // namespace gecko
