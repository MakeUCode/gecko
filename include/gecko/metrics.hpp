#pragma once

#include "gecko/request_result.hpp"

#include <chrono>
#include <map>
#include <string>
#include <vector>

namespace gecko {

struct Metrics {
    int total_requests = 0;
    int successful_requests = 0;
    int failed_requests = 0;
    int transport_errors = 0;
    int http_errors = 0;

    double min_latency_ms = 0.0;
    double max_latency_ms = 0.0;
    double avg_latency_ms = 0.0;
    double p50_latency_ms = 0.0;
    double p95_latency_ms = 0.0;
    double p99_latency_ms = 0.0;

    double total_duration_sec = 0.0;
    double requests_per_sec = 0.0;
    double error_rate_percent = 0.0;

    std::string sample_error;
    long total_redirects = 0;
    long max_redirects = 0;
    std::string sample_effective_url;
    long sample_final_status = 0;
    std::map<long, int> status_counts;
};

Metrics calculate_metrics(const std::vector<RequestResult>& results,
                          std::chrono::duration<double> total_duration);

} // namespace gecko
