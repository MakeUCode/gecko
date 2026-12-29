#include "gecko/load_test.hpp"
#include "gecko/http_client.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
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

    LoadTestOutput output;
    output.results.reserve(static_cast<std::size_t>(config.requests));

    std::atomic<int> next_request{0};
    std::mutex results_mutex;

    const int worker_count = std::min(config.concurrency, config.requests);
    std::vector<std::thread> workers;
    workers.reserve(static_cast<std::size_t>(worker_count));

    const auto test_start = std::chrono::steady_clock::now();

    for (int w = 0; w < worker_count; ++w) {
        workers.emplace_back([&]() {
            HttpClient client;
            std::vector<RequestResult> local_results;

            while (true) {
                const int idx = next_request.fetch_add(1, std::memory_order_relaxed);
                if (idx >= config.requests) {
                    break;
                }
                local_results.push_back(client.send(config));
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

    const auto test_end = std::chrono::steady_clock::now();
    output.total_duration = std::chrono::duration<double>(test_end - test_start);

    return output;
}

} // namespace gecko
