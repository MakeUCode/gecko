#include "gecko/reporter.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace gecko {

namespace {

void enable_ansi_colors() {
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(out, &mode)) {
            SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
    SetConsoleOutputCP(CP_UTF8);
#endif
}

std::string make_bar(double value, double max_value, int width = 24) {
    if (max_value <= 0.0 || value <= 0.0) {
        return std::string(static_cast<std::size_t>(width), '.');
    }
    int filled = static_cast<int>((value / max_value) * static_cast<double>(width) + 0.5);
    filled = std::clamp(filled, 1, width);
    return "\033[38;5;46m" + std::string(static_cast<std::size_t>(filled), '#') +
           "\033[38;5;240m" + std::string(static_cast<std::size_t>(width - filled), '.') +
           "\033[0m";
}

} // namespace

void print_banner() {
    enable_ansi_colors();

    const char* claw   = "\033[38;5;34m";
    const char* body   = "\033[38;5;46m";
    const char* scale  = "\033[38;5;118m";
    const char* eye    = "\033[1;93m";
    const char* title  = "\033[1;38;5;46m";
    const char* sub    = "\033[38;5;250m";
    const char* reset  = "\033[0m";

    std::cout << '\n'
              << "                          " << claw << ")/_" << reset << '\n'
              << "                " << body << "_.--..---\"-," << claw << "--c_" << reset << '\n'
              << "           " << claw << "\\L..'" << scale << "  .::.::.  " << body << "._" << eye << "O" << body << "__)_" << reset
              << "        " << title << "G E C K O" << reset << "  " << sub << "v0.1.0" << reset << '\n'
              << "   " << body << ",-.     _.+  _  \\..--(" << claw << " /" << reset
              << "               " << sub << "Measure what happens when your API gets busy." << reset << '\n'
              << "     " << body << "`\\.-''__.-' \\ (" << claw << "     \\_" << reset << '\n'
              << "       " << body << "`'''       " << claw << "`\\__   /\\" << reset << '\n'
              << "                   " << claw << "')" << reset << "\n\n";
}

void print_report(const Config& config, const Metrics& metrics) {
    print_banner();

    const char* green  = "\033[38;5;46m";
    const char* yellow = "\033[38;5;220m";
    const char* red    = "\033[38;5;196m";
    const char* cyan   = "\033[38;5;81m";
    const char* bold   = "\033[1m";
    const char* reset  = "\033[0m";

    std::cout << std::fixed << std::setprecision(2);
    std::cout << bold << "=== Load Test Configuration ===" << reset << '\n'
              << "  Target URL:      " << cyan << config.url << reset << '\n'
              << "  HTTP Method:     " << config.method << '\n'
              << "  Total Requests:  " << config.requests << '\n'
              << "  Concurrency:     " << config.concurrency << '\n'
              << "  Timeout:         " << config.timeout_seconds << " s\n\n";

    const char* err_color = (metrics.failed_requests == 0) ? green : red;

    std::cout << bold << "=== Execution Summary ===" << reset << '\n'
              << "  Total Duration:  " << metrics.total_duration_sec << " s\n"
              << "  Throughput:      " << green << metrics.requests_per_sec << " req/s" << reset << '\n'
              << "  Successful:      " << green << metrics.successful_requests << reset << '\n'
              << "  Failed:          " << err_color << metrics.failed_requests << reset
              << " (transport: " << metrics.transport_errors
              << ", HTTP >=400: " << metrics.http_errors << ")\n"
              << "  Error Rate:      " << err_color << metrics.error_rate_percent << " %" << reset << "\n\n";

    const double max_lat = metrics.max_latency_ms;
    std::cout << bold << "=== Latency Distribution (ms) ===" << reset << '\n'
              << "  Min:          " << std::setw(8) << metrics.min_latency_ms << " ms  [" << make_bar(metrics.min_latency_ms, max_lat) << "]\n"
              << "  Avg:          " << std::setw(8) << metrics.avg_latency_ms << " ms  [" << make_bar(metrics.avg_latency_ms, max_lat) << "]\n"
              << "  P50 (Median): " << std::setw(8) << metrics.p50_latency_ms << " ms  [" << make_bar(metrics.p50_latency_ms, max_lat) << "]\n"
              << "  P95:          " << std::setw(8) << metrics.p95_latency_ms << " ms  [" << make_bar(metrics.p95_latency_ms, max_lat) << "]\n"
              << "  P99:          " << std::setw(8) << metrics.p99_latency_ms << " ms  [" << make_bar(metrics.p99_latency_ms, max_lat) << "]\n"
              << "  Max:          " << std::setw(8) << metrics.max_latency_ms << " ms  [" << make_bar(metrics.max_latency_ms, max_lat) << "]\n\n";

    if (!metrics.status_counts.empty()) {
        std::cout << bold << "=== HTTP Status Codes ===" << reset << '\n';
        for (const auto& [code, count] : metrics.status_counts) {
            const char* status_color = (code >= 200 && code < 300) ? green
                                     : (code >= 300 && code < 400) ? yellow
                                                                   : red;
            std::cout << "  [" << status_color << code << reset << "]            " << count << " responses\n";
        }
        std::cout << '\n';
    }
}

} // namespace gecko
