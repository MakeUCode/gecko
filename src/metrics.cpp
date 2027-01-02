#include "gecko/metrics.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace gecko {

namespace {

double nearest_rank_percentile(const std::vector<double>& sorted_values, double percentile) {
    if (sorted_values.empty()) {
        return 0.0;
    }

    const double rank = std::ceil((percentile / 100.0) * static_cast<double>(sorted_values.size()));
    std::size_t index = static_cast<std::size_t>(rank);
    if (index > 0) {
        --index;
    }
    if (index >= sorted_values.size()) {
        index = sorted_values.size() - 1;
    }
    return sorted_values[index];
}

} // namespace

Metrics calculate_metrics(const std::vector<RequestResult>& results,
                          std::chrono::duration<double> total_duration) {
    Metrics metrics;
    metrics.total_requests = static_cast<int>(results.size());
    metrics.total_duration_sec = total_duration.count();

    if (results.empty()) {
        return metrics;
    }

    std::vector<double> latencies;
    latencies.reserve(results.size());

    for (const auto& r : results) {
        latencies.push_back(r.latency.count());
        metrics.total_redirects += r.redirect_count;
        metrics.max_redirects = std::max(metrics.max_redirects, r.redirect_count);

        if (!r.success) {
            ++metrics.transport_errors;
            ++metrics.failed_requests;
            if (metrics.sample_error.empty() && !r.error_message.empty()) {
                metrics.sample_error = r.error_message;
            }
        } else {
            ++metrics.status_counts[r.status_code];
            if (metrics.sample_effective_url.empty() && !r.effective_url.empty()) {
                metrics.sample_effective_url = r.effective_url;
                metrics.sample_final_status = r.status_code;
            }
            if (r.status_code >= 400) {
                ++metrics.http_errors;
                ++metrics.failed_requests;
            } else {
                ++metrics.successful_requests;
            }
        }
    }

    std::sort(latencies.begin(), latencies.end());

    metrics.min_latency_ms = latencies.front();
    metrics.max_latency_ms = latencies.back();

    const double total_latency_ms = std::accumulate(latencies.begin(), latencies.end(), 0.0);
    metrics.avg_latency_ms = total_latency_ms / static_cast<double>(latencies.size());

    metrics.p50_latency_ms = nearest_rank_percentile(latencies, 50.0);
    metrics.p95_latency_ms = nearest_rank_percentile(latencies, 95.0);
    metrics.p99_latency_ms = nearest_rank_percentile(latencies, 99.0);

    if (metrics.total_duration_sec > 0.0) {
        metrics.requests_per_sec =
            static_cast<double>(metrics.total_requests) / metrics.total_duration_sec;
    }

    metrics.error_rate_percent =
        (static_cast<double>(metrics.failed_requests) / static_cast<double>(metrics.total_requests)) * 100.0;

    return metrics;
}

} // namespace gecko
