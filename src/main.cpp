#include "gecko/cli.hpp"
#include "gecko/load_test.hpp"
#include "gecko/metrics.hpp"
#include "gecko/reporter.hpp"

#include <exception>
#include <iostream>

int main(int argc, char* argv[]) {
    const gecko::CliResult cli = gecko::parse_cli(argc, argv);

    switch (cli.action) {
        case gecko::CliAction::Help:
            gecko::print_help();
            return 0;

        case gecko::CliAction::Version:
            gecko::print_version();
            return 0;

        case gecko::CliAction::Error:
            std::cerr << "Error: " << cli.error_message << '\n';
            return 1;

        case gecko::CliAction::Run:
            try {
                const gecko::LoadTestOutput output = gecko::run_load_test(cli.config);
                const gecko::Metrics metrics =
                    gecko::calculate_metrics(output.results, output.total_duration);
                gecko::print_report(cli.config, metrics);
                return 0;
            } catch (const std::exception& ex) {
                std::cerr << "Fatal error: " << ex.what() << '\n';
                return 1;
            }
    }

    return 1;
}
