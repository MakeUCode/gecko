#include "gecko/load_test.hpp"
#include "gecko/http_client.hpp"
#include "gecko/reporter.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

namespace gecko {

std::optional<std::string> detect_local_server(int timeout_seconds) {
    CurlGlobal curl_global;

    constexpr std::array<int, 6> kPorts{3000, 5173, 8000, 8080, 5000, 4200};
    std::array<bool, 6> alive{};
    std::vector<std::thread> probes;
    probes.reserve(kPorts.size());

    for (std::size_t i = 0; i < kPorts.size(); ++i) {
        probes.emplace_back([&, i]() {
            HttpClient client;
            const std::string candidate = "http://127.0.0.1:" + std::to_string(kPorts[i]) + "/";
            const RequestResult res = client.get(candidate, timeout_seconds);
            alive[i] = res.success;
        });
    }

    for (auto& t : probes) {
        t.join();
    }

    for (std::size_t i = 0; i < kPorts.size(); ++i) {
        if (alive[i]) {
            return "http://127.0.0.1:" + std::to_string(kPorts[i]) + "/";
        }
    }
    return std::nullopt;
}

RequestResult preflight_check(const Config& config) {
    CurlGlobal curl_global;
    HttpClient client;
    return client.send(config);
}

LoadTestOutput run_load_test(const Config& config) {
    CurlGlobal curl_global;

    const bool timed_mode = (config.duration_seconds > 0);
    LoadTestOutput output;
    if (!timed_mode) {
        output.results.reserve(static_cast<std::size_t>(config.requests));
    }

    std::atomic<int> next_request{0};
    std::atomic<int> completed_requests{0};
    std::atomic<int> error_requests{0};
    std::atomic<int> in_flight{0};
    std::atomic<long long> latest_latency_us{0};
    std::atomic<bool> finished{false};
    std::mutex results_mutex;
    std::mutex progress_mutex;
    std::condition_variable progress_cv;

    const bool show_progress = should_render_live_progress(config.quiet);
    if (show_progress) {
        prepare_live_terminal();
    }
    CursorHideGuard cursor_guard(show_progress);

    const int worker_count = timed_mode ? std::max(1, config.concurrency) : std::min(config.concurrency, config.requests);
    std::vector<std::thread> workers;
    workers.reserve(static_cast<std::size_t>(worker_count));

    const auto test_start = std::chrono::steady_clock::now();
    const auto deadline = test_start + std::chrono::seconds(config.duration_seconds);

    std::thread progress_thread;
    if (show_progress) {
        progress_thread = std::thread([&]() {
            std::size_t tick = 0;
            int last_completed = 0;
            std::vector<long long> recent_latency;
            std::unique_lock<std::mutex> lock(progress_mutex);
            while (!finished.load(std::memory_order_acquire)) {
                const auto now = std::chrono::steady_clock::now();
                const double elapsed = std::chrono::duration<double>(now - test_start).count();
                const int done = completed_requests.load(std::memory_order_acquire);
                if (done != last_completed) {
                    if (recent_latency.size() == 12) {
                        recent_latency.erase(recent_latency.begin());
                    }
                    recent_latency.push_back(latest_latency_us.load(std::memory_order_relaxed));
                    last_completed = done;
                }
                const int errs = error_requests.load(std::memory_order_relaxed);
                std::cout << "\r\033[2K"
                          << format_progress_line(done, config.requests, errs, elapsed, tick++, true,
                                                  config.duration_seconds, in_flight.load(std::memory_order_relaxed),
                                                  worker_count, recent_latency, terminal_columns())
                          << std::flush;
                progress_cv.wait_for(lock, std::chrono::milliseconds(80), [&]() {
                    return finished.load(std::memory_order_acquire);
                });
            }
            clear_progress_line();
        });
    }

    for (int w = 0; w < worker_count; ++w) {
        workers.emplace_back([&]() {
            HttpClient client;
            std::vector<RequestResult> local_results;

            while (true) {
                if (timed_mode) {
                    if (std::chrono::steady_clock::now() >= deadline) {
                        break;
                    }
                } else {
                    const int idx = next_request.fetch_add(1, std::memory_order_relaxed);
                    if (idx >= config.requests) {
                        break;
                    }
                }
                if (show_progress) {
                    in_flight.fetch_add(1, std::memory_order_relaxed);
                }
                const RequestResult res = client.send(config);
                if (show_progress) {
                    const auto us = std::chrono::round<std::chrono::microseconds>(res.latency).count();
                    latest_latency_us.store(std::max(0LL, static_cast<long long>(us)), std::memory_order_relaxed);
                    in_flight.fetch_sub(1, std::memory_order_relaxed);
                }
                completed_requests.fetch_add(1, std::memory_order_release);
                if (!res.success || res.status_code >= 400) {
                    error_requests.fetch_add(1, std::memory_order_relaxed);
                }
                local_results.push_back(res);
            }

            std::lock_guard<std::mutex> lock(results_mutex);
            output.results.insert(output.results.end(),
                                  local_results.begin(),
                                  local_results.end());
        });
    }

    for (auto& worker : workers) {
        worker.join();
    }

    if (show_progress) {
        {
            std::lock_guard<std::mutex> lock(progress_mutex);
            finished.store(true, std::memory_order_release);
        }
        progress_cv.notify_all();
        progress_thread.join();
    }

    const auto test_end = std::chrono::steady_clock::now();
    output.total_duration = std::chrono::duration<double>(test_end - test_start);

    return output;
}

} // namespace gecko
