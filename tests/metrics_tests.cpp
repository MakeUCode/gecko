#include "gecko/metrics.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>

namespace {

bool approx_equal(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) < eps;
}

gecko::RequestResult make_ok(long status, double ms) {
    gecko::RequestResult r;
    r.status_code = status;
    r.latency = std::chrono::duration<double, std::milli>(ms);
    r.success = true;
    return r;
}

gecko::RequestResult make_transport_err(double ms) {
    gecko::RequestResult r;
    r.status_code = 0;
    r.latency = std::chrono::duration<double, std::milli>(ms);
    r.success = false;
    r.error_message = "Timed out";
    return r;
}

void test_empty_results() {
    const std::vector<gecko::RequestResult> results;
    const auto m = gecko::calculate_metrics(results, std::chrono::duration<double>(1.0));

    assert(m.total_requests == 0);
    assert(m.successful_requests == 0);
    assert(m.failed_requests == 0);
    assert(approx_equal(m.min_latency_ms, 0.0));
    assert(approx_equal(m.max_latency_ms, 0.0));
    assert(approx_equal(m.avg_latency_ms, 0.0));
    assert(approx_equal(m.p50_latency_ms, 0.0));
    assert(approx_equal(m.requests_per_sec, 0.0));
    assert(approx_equal(m.error_rate_percent, 0.0));
}

void test_single_result() {
    const std::vector<gecko::RequestResult> results = {make_ok(200, 42.5)};
    const auto m = gecko::calculate_metrics(results, std::chrono::duration<double>(0.5));

    assert(m.total_requests == 1);
    assert(m.successful_requests == 1);
    assert(m.failed_requests == 0);
    assert(approx_equal(m.min_latency_ms, 42.5));
    assert(approx_equal(m.max_latency_ms, 42.5));
    assert(approx_equal(m.avg_latency_ms, 42.5));
    assert(approx_equal(m.p50_latency_ms, 42.5));
    assert(approx_equal(m.p95_latency_ms, 42.5));
    assert(approx_equal(m.p99_latency_ms, 42.5));
    assert(approx_equal(m.requests_per_sec, 2.0));
    assert(m.status_counts.at(200) == 1);
}

void test_percentiles_nearest_rank() {
    std::vector<gecko::RequestResult> results;
    for (int i = 10; i >= 1; --i) {
        results.push_back(make_ok(200, static_cast<double>(i * 10)));
    }

    const auto m = gecko::calculate_metrics(results, std::chrono::duration<double>(2.0));

    assert(m.total_requests == 10);
    assert(approx_equal(m.min_latency_ms, 10.0));
    assert(approx_equal(m.max_latency_ms, 100.0));
    assert(approx_equal(m.avg_latency_ms, 55.0));
    assert(approx_equal(m.p50_latency_ms, 50.0));
    assert(approx_equal(m.p95_latency_ms, 100.0));
    assert(approx_equal(m.p99_latency_ms, 100.0));
    assert(approx_equal(m.requests_per_sec, 5.0));
}

void test_mixed_errors_and_status_codes() {
    const std::vector<gecko::RequestResult> results = {
        make_ok(200, 10.0),
        make_ok(201, 20.0),
        make_ok(500, 30.0),
        make_transport_err(40.0),
    };

    const auto m = gecko::calculate_metrics(results, std::chrono::duration<double>(2.0));

    assert(m.total_requests == 4);
    assert(m.successful_requests == 2);
    assert(m.failed_requests == 2);
    assert(m.http_errors == 1);
    assert(m.transport_errors == 1);
    assert(approx_equal(m.error_rate_percent, 50.0));
    assert(m.status_counts.at(200) == 1);
    assert(m.status_counts.at(201) == 1);
    assert(m.status_counts.at(500) == 1);
}

} // namespace

int main() {
    test_empty_results();
    test_single_result();
    test_percentiles_nearest_rank();
    test_mixed_errors_and_status_codes();

    std::cout << "All metrics_tests passed.\n";
    return 0;
}
