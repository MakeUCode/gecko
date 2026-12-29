#include "gecko/load_test.hpp"
#include "gecko/http_client.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

namespace gecko {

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
                local_results.push_back(client.get(config.url, config.timeout_seconds));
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
