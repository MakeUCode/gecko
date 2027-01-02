#pragma once

#include "gecko/config.hpp"
#include "gecko/metrics.hpp"

#include <cstddef>
#include <span>
#include <string>

namespace gecko {

class CursorHideGuard {
public:
    explicit CursorHideGuard(bool enabled);
    ~CursorHideGuard();

    CursorHideGuard(const CursorHideGuard&) = delete;
    CursorHideGuard& operator=(const CursorHideGuard&) = delete;

private:
    bool enabled_ = false;
};

bool should_render_live_progress(bool quiet = false);

int terminal_columns();

std::string format_latency_sparkline(std::span<const long long> samples, bool unicode = true);

void prepare_live_terminal();

std::string format_progress_line(int completed,
                                 int total,
                                 int errors,
                                 double elapsed_sec,
                                 std::size_t tick,
                                 bool use_color = true,
                                 int duration_seconds = 0,
                                 int in_flight = 0,
                                 int concurrency = 0,
                                 std::span<const long long> latency_samples = {},
                                 int columns = 0);

void clear_progress_line();

void print_banner();

void print_report(const Config& config, const Metrics& metrics);

bool print_auto_verdict(const Metrics& metrics);

} // namespace gecko
