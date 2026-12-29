#include "gecko/reporter.hpp"

#include <iomanip>
#include <iostream>

namespace gecko {

void print_banner() {
    std::cout << "\033[32m" << R"(
              _
            .'o'.
           /  _  \        gecko v0.1.0
       ,--/  ( )  \--,    Measure what happens when your API gets busy.
      /  / \     / \  \
     (__/   \   /   \__)
             | |
            /   \
           /  _  \
       ,--/  / \  \--,
      /  /__/   \__\  \
     (__/           \__)
             | |
             \ \
              \ '._
               '---'
)" << "\033[0m\n";
}

void print_report(const Config& config, const Metrics& metrics) {
    print_banner();

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "=== Load Test Configuration ===\n"
              << "  Target URL:      " << config.url << '\n'
              << "  Total Requests:  " << config.requests << '\n'
              << "  Concurrency:     " << config.concurrency << '\n'
              << "  Timeout:         " << config.timeout_seconds << " s\n\n";

    std::cout << "=== Summary ===\n"
              << "  Total Duration:  " << metrics.total_duration_sec << " s\n"
              << "  Throughput:      " << metrics.requests_per_sec << " req/s\n"
              << "  Successful:      " << metrics.successful_requests << '\n'
              << "  Failed:          " << metrics.failed_requests
              << " (transport: " << metrics.transport_errors
              << ", HTTP >=400: " << metrics.http_errors << ")\n"
              << "  Error Rate:      " << metrics.error_rate_percent << " %\n\n";

    std::cout << "=== Latency (ms) ===\n"
              << "  Min:             " << metrics.min_latency_ms << " ms\n"
              << "  Avg:             " << metrics.avg_latency_ms << " ms\n"
              << "  Max:             " << metrics.max_latency_ms << " ms\n"
              << "  P50 (Median):    " << metrics.p50_latency_ms << " ms\n"
              << "  P95:             " << metrics.p95_latency_ms << " ms\n"
              << "  P99:             " << metrics.p99_latency_ms << " ms\n\n";

    if (!metrics.status_counts.empty()) {
        std::cout << "=== HTTP Status Codes ===\n";
        for (const auto& [code, count] : metrics.status_counts) {
            std::cout << "  " << code << ":             " << count << '\n';
        }
        std::cout << '\n';
    }
}

} // namespace gecko
