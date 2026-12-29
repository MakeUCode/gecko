#pragma once

#include "gecko/config.hpp"
#include <string>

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

void print_help();

void print_version();

} // namespace gecko
