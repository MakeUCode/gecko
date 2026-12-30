#pragma once

#include "gecko/config.hpp"
#include <string>
#include <string_view>

namespace gecko {

enum class CliAction {
    Run,
    Help,
    Version,
    Error
};

struct CliResult {
    CliAction action = CliAction::Error;
    Config config;
    std::string error_message;
};

CliResult parse_cli(int argc, char* argv[]);

std::string join_auto_url(std::string_view base, std::string_view path);
bool is_localhost_url(std::string_view url);

void print_help();

void print_version();

} // namespace gecko
