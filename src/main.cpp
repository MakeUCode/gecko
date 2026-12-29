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
                        // The detected base URL ends in '/', and auto_path starts with '/'.
                        cfg.url = *found + cfg.auto_path.substr(1);
                        std::cout << "Detected server at " << cfg.url << '\n';
                    }

                    const gecko::RequestResult pre = gecko::preflight_check(cfg);
                    if (!pre.success) {
                        std::cerr << "Preflight check failed for " << cfg.url << ": "
                                  << pre.error_message << '\n';
                        if (pre.error_kind == gecko::RequestErrorKind::Timeout) {
                            std::cerr << "Hint: the request timed out; check that the server responds and consider a longer --timeout.\n";
                        } else if (pre.error_kind == gecko::RequestErrorKind::Connection) {
                            std::cerr << "Hint: could not connect; check that the server is running and listening on the requested host and port.\n";
                        }
                        if ((pre.error_kind == gecko::RequestErrorKind::Timeout ||
                             pre.error_kind == gecko::RequestErrorKind::Connection) &&
                            (cfg.url.starts_with("http://localhost:") ||
                             cfg.url.starts_with("http://localhost/") ||
                             cfg.url == "http://localhost" ||
                             cfg.url.starts_with("https://localhost:") ||
                             cfg.url.starts_with("https://localhost/") ||
                             cfg.url == "https://localhost")) {
                            std::cerr << "Hint: if the local server only listens on IPv4, try 127.0.0.1 rather than localhost.\n";
                        }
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
