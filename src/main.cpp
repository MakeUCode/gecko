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
                gecko::Config cfg = cli.config;

                if (cfg.auto_mode) {
                    if (cfg.url.empty()) {
                        std::cout << "Probing local dev ports (3000, 5173, 8000, 8080, 5000, 4200)...\n";
                        const auto found = gecko::detect_local_server(1);
                        if (!found.has_value()) {
                            std::cerr << "Error: No running local server found. Start your server (e.g. npm run dev) or pass a URL: gecko auto http://localhost:3000\n";
                            return 1;
                        }
                        cfg.url = *found;
                        std::cout << "Detected server at " << cfg.url << '\n';
                    }

                    const gecko::RequestResult pre = gecko::preflight_check(cfg);
                    if (!pre.success) {
                        std::cerr << "Preflight check failed for " << cfg.url << ": "
                                  << pre.error_message << '\n';
                        return 1;
                    }
                }

                const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
                const gecko::Metrics metrics =
                    gecko::calculate_metrics(output.results, output.total_duration);
                gecko::print_report(cfg, metrics);

                if (cfg.auto_mode) {
                    return gecko::print_auto_verdict(metrics) ? 0 : 1;
                }
                return 0;
            } catch (const std::exception& ex) {
                std::cerr << "Fatal error: " << ex.what() << '\n';
                return 1;
            }
    }

    return 1;
}
