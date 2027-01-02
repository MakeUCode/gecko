#include "gecko/cli.hpp"
#include "gecko/metrics.hpp"
#include "gecko/reporter.hpp"

#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

bool approx_equal(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) < eps;
}

gecko::RequestResult make_ok(long status, double ms, long redirects = 0, std::string effective_url = {}) {
    gecko::RequestResult r;
    r.status_code = status;
    r.redirect_count = redirects;
    r.latency = std::chrono::duration<double, std::milli>(ms);
    r.success = true;
    r.effective_url = std::move(effective_url);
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

gecko::CliResult run_cli(std::vector<std::string> args) {
    std::vector<char*> argv;
    argv.reserve(args.size());
    for (auto& s : args) {
        argv.push_back(s.data());
    }
    return gecko::parse_cli(static_cast<int>(argv.size()), argv.data());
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

void test_cli_parsing() {
    {
        const auto res = run_cli({"gecko", "--help"});
        assert(res.action == gecko::CliAction::Help);
    }
    {
        const auto res = run_cli({"gecko", "--version"});
        assert(res.action == gecko::CliAction::Version);
    }
    {
        const auto res = run_cli({"gecko", "run", "--url", "http://localhost:8000/api",
                                  "--requests", "50", "--concurrency", "5", "--timeout", "15"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.url == "http://localhost:8000/api");
        assert(res.config.method == "GET");
        assert(res.config.requests == 50);
        assert(res.config.concurrency == 5);
        assert(res.config.timeout_seconds == 15);
    }
    {
        const auto res = run_cli({"gecko", "run", "-u", "http://localhost:8000/items",
                                  "-d", "{\"name\":\"gecko\"}",
                                  "-H", "Authorization: Bearer token123"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.method == "POST");
        assert(res.config.body == "{\"name\":\"gecko\"}");
        assert(res.config.headers.size() == 1);
    }
    {
        const auto res = run_cli({"gecko", "run", "--requests", "10"});
        assert(res.action == gecko::CliAction::Error);
    }
    {
        const auto res = run_cli({"gecko", "run", "--url", "http://localhost", "--requests", "-5"});
        assert(res.action == gecko::CliAction::Error);
    }
    {
        const auto res = run_cli({"gecko", "run", "--url", "http://localhost", "--method", "DELETE"});
        assert(res.action == gecko::CliAction::Error);
    }
    {
        const auto res = run_cli({"gecko", "auto"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.auto_mode == true);
        assert(res.config.requests == 1000);
        assert(res.config.concurrency == 20);
        assert(res.config.timeout_seconds == 5);
        assert(res.config.url.empty());
    }
    {
        const auto res = run_cli({"gecko", "auto", "/api/health?ready=yes"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.url.empty());
        assert(res.config.auto_path == "/api/health?ready=yes");
    }
    {
        const auto res = run_cli({"gecko", "auto", "/"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.url.empty());
        assert(res.config.auto_path == "/");
    }
    {
        const auto res = run_cli({"gecko", "auto", "/api/health", "--url",
                                  "http://localhost:8000/other"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.url == "http://localhost:8000/other");
        assert(res.config.auto_path == "/");
    }
    {
        const auto res = run_cli({"gecko", "auto", "//example.org"});
        assert(res.action == gecko::CliAction::Error);
    }
    {
        const auto res = run_cli({"gecko", "auto", "/api/health", "--requests", "2"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.requests == 2);
        assert(res.config.auto_path == "/api/health");
    }
    {
        const auto res = run_cli({"gecko", "auto", "http://localhost:3000/api"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.auto_mode == true);
        assert(res.config.url == "http://localhost:3000/api");
        assert(res.config.requests == 1000);
        assert(res.config.concurrency == 20);
    }
    {
        const auto res = run_cli({"gecko", "run", "-u", "http://localhost:8000", "--duration", "15s"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.duration_seconds == 15);
    }
    {
        const auto res = run_cli({"gecko", "run", "-u", "http://localhost:8000", "-D", "2m"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.duration_seconds == 120);
    }
    {
        const auto res = run_cli({"gecko", "auto", "--duration", "5s"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.auto_mode);
        assert(res.config.duration_seconds == 5);
        assert(res.config.concurrency == 20);
        assert(res.config.timeout_seconds == 5);
    }
    {
        const auto res = run_cli({"gecko", "run", "-u", "http://localhost:8000", "-n", "10", "-D", "5s"});
        assert(res.action == gecko::CliAction::Error);
    }
    {
        const auto res = run_cli({"gecko", "auto", "-n", "10", "--duration", "5s"});
        assert(res.action == gecko::CliAction::Error);
    }
    for (const std::string& bad : {"0s", "0m", "-5s", "+5s", "15", "15ms", "abc", "s", "999999999m"}) {
        const auto res = run_cli({"gecko", "run", "-u", "http://localhost:8000", "--duration", bad});
        assert(res.action == gecko::CliAction::Error);
    }
    {
        const auto res = run_cli({"gecko", "run", "-u", "http://localhost:8000"});
        assert(res.action == gecko::CliAction::Run);
        assert(!res.config.follow_redirects);
    }
    {
        const auto res = run_cli({"gecko", "run", "-u", "http://localhost:8000", "--follow-redirects"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.follow_redirects);
    }
    {
        const auto res = run_cli({"gecko", "auto", "-L"});
        assert(res.action == gecko::CliAction::Run);
        assert(res.config.auto_mode);
        assert(res.config.follow_redirects);
    }
    {
        const std::vector<gecko::RequestResult> redirected = {
            make_ok(200, 15.0, 2, "http://localhost:8000/final"),
            make_ok(200, 25.0, 1, "http://localhost:8000/other"),
        };
        const auto m = gecko::calculate_metrics(redirected, std::chrono::duration<double>(1.0));
        assert(m.total_redirects == 3);
        assert(m.max_redirects == 2);
        assert(m.sample_effective_url == "http://localhost:8000/final");
        assert(m.sample_final_status == 200);
    }
}

void test_auto_url_joining() {
    const std::string base = "http://localhost:3000";
    assert(gecko::join_auto_url(base, "/api/health") == base + "/api/health");
    assert(gecko::join_auto_url(base + "/", "/api/health") == base + "/api/health");
    assert(gecko::join_auto_url(base, "api/health") == base + "/api/health");
    assert(gecko::join_auto_url(base + "/", "api/health") == base + "/api/health");
    assert(gecko::join_auto_url(base, "") == base + "/");
    assert(gecko::join_auto_url(base + "/", "") == base + "/");
    assert(gecko::join_auto_url(base, "/") == base + "/");
    assert(gecko::join_auto_url(base + "/", "/") == base + "/");
    assert(gecko::join_auto_url(base + "///", "///api/health?ready=yes") ==
           base + "/api/health?ready=yes");
}

void test_localhost_url_detection() {
    assert(gecko::is_localhost_url("http://localhost"));
    assert(gecko::is_localhost_url("https://localhost:3000/api"));
    assert(gecko::is_localhost_url("HTTP://LoCaLhOsT/"));
    assert(gecko::is_localhost_url("https://LOCALHOST?q=1"));
    assert(gecko::is_localhost_url("https://localhost#fragment"));
    assert(gecko::is_localhost_url("https://user@LOCALHOST:443/"));
    assert(!gecko::is_localhost_url("http://localhost.example.com/"));
    assert(!gecko::is_localhost_url("http://localhost@example.com/"));
    assert(!gecko::is_localhost_url("http://localhost:password@example.com/"));
    assert(!gecko::is_localhost_url("http://example.com/localhost"));
    assert(!gecko::is_localhost_url("http://127.0.0.1/"));
    assert(!gecko::is_localhost_url("http://[::1]/"));
    assert(!gecko::is_localhost_url("ftp://localhost/"));
    assert(!gecko::is_localhost_url("localhost"));
}

void test_progress_line_formatting() {
    {
        const auto quiet = run_cli({"gecko", "run", "-u", "http://localhost:8000", "--quiet"});
        assert(quiet.action == gecko::CliAction::Run && quiet.config.quiet);
        const auto short_quiet = run_cli({"gecko", "auto", "-q"});
        assert(short_quiet.action == gecko::CliAction::Run && short_quiet.config.quiet);
        assert(!gecko::should_render_live_progress(true));
        const std::array<long long, 3> samples{0, 4, 8};
        assert(gecko::format_latency_sparkline(samples, false) == "158");
        assert(gecko::format_latency_sparkline(samples, true) == "\xE2\x96\x81\xE2\x96\x85\xE2\x96\x88");
        const auto full = gecko::format_progress_line(5, 10, 1, 1, 0, false, 0, 2, 4, samples, 160);
        assert(full.find("2/4 active") != std::string::npos);
        assert(full.find("latency 158") != std::string::npos);
        const auto compact = gecko::format_progress_line(5, 10, 1, 1, 0, false, 0, 2, 4, samples, 80);
        assert(compact.size() < 80 && compact.find("latency 158") != std::string::npos);
        const std::array<long long, 12> window{200, 550, 900, 450, 200, 550, 900, 450, 200, 550, 900, 450};
        for (const int width : {80, 100}) {
            const auto colored = gecko::format_progress_line(500, 1000, 2, 2.5, 0, true, 0, 20, 20, window, width);
            assert(colored.find('\033') != std::string::npos);
            assert(colored.find("\xE2\x96\x88") != std::string::npos);
            assert(colored.find("500/1000 req") != std::string::npos);
            assert(colored.find("latency") != std::string::npos);
            std::size_t cells = 0;
            for (std::size_t i = 0; i < colored.size(); ++i) {
                if (colored[i] == '\033') {
                    i = colored.find('m', i);
                    assert(i != std::string::npos);
                } else if ((static_cast<unsigned char>(colored[i]) & 0xc0U) != 0x80U) {
                    ++cells;
                }
            }
            assert(cells < static_cast<std::size_t>(width));
        }
        const std::array<long long, 3> submillisecond{200, 550, 900};
        assert(gecko::format_latency_sparkline(submillisecond, false) == "358");
        for (int width = 1; width <= 40; ++width) {
            const auto narrow = gecko::format_progress_line(5, 10, 1, 1, 0, true, 0, 2, 4, samples, width);
            assert(narrow.size() < static_cast<std::size_t>(width));
            assert(narrow.find('\033') == std::string::npos);
        }
    }
    {
        const std::string plain = gecko::format_progress_line(500, 1000, 2, 2.5, 0, false);
        assert(plain.find("50.0%") != std::string::npos);
        assert(plain.find("500/1000 req") != std::string::npos);
        assert(plain.find("200.0 req/s") != std::string::npos);
        assert(plain.find("2 err") != std::string::npos);
        assert(plain.find("eta 2.5s") != std::string::npos);
        assert(plain.find("\033[") == std::string::npos);
    }
    {
        const std::string done = gecko::format_progress_line(1000, 1000, 0, 5.0, 3, true);
        assert(done.find("100.0%") != std::string::npos);
        assert(done.find("1000/1000 req") != std::string::npos);
        assert(done.find("0 err") != std::string::npos);
        assert(done.find("eta") == std::string::npos);
        assert(done.find("\033[") != std::string::npos);
    }
    {
        const std::string timed = gecko::format_progress_line(420, 1, 1, 5.0, 0, false, 10);
        assert(timed.find("50.0%") != std::string::npos);
        assert(timed.find("5.0s/10.0s (420 req)") != std::string::npos);
        assert(timed.find("84.0 req/s") != std::string::npos);
        assert(timed.find("rem 5.0s") != std::string::npos);
        const std::array<long long, 12> samples{200, 550, 900, 450, 200, 550, 900, 450, 200, 550, 900, 450};
        for (const int width : {80, 100}) {
            const auto colored = gecko::format_progress_line(420, 1, 1, 5.0, 0, true, 10, 3, 4, samples, width);
            assert(colored.find("\033[") != std::string::npos);
            assert(colored.find("50.0%") != std::string::npos);
            assert(colored.find("5.0s/10.0s (420 req)") != std::string::npos);
            assert(colored.find("latency") != std::string::npos);
            std::size_t cells = 0;
            for (std::size_t i = 0; i < colored.size(); ++i) {
                if (colored[i] == '\033') {
                    i = colored.find('m', i);
                    assert(i != std::string::npos);
                } else if ((static_cast<unsigned char>(colored[i]) & 0xc0U) != 0x80U) {
                    ++cells;
                }
            }
            assert(cells < static_cast<std::size_t>(width));
        }
        const auto finished = gecko::format_progress_line(900, 1, 0, 11.0, 0, false, 10);
        assert(finished.find("100.0%") != std::string::npos);
        assert(finished.find("11.0s/10.0s (900 req)") != std::string::npos);
        assert(finished.find("rem 0.0s") != std::string::npos);
        for (int width = 1; width <= 40; ++width) {
            const auto narrow = gecko::format_progress_line(420, 1, 1, 5.0, 0, true, 10, 3, 4, samples, width);
            assert(narrow.size() < static_cast<std::size_t>(width));
            assert(narrow.find('\033') == std::string::npos);
        }
    }
}


void assert_plain_report_output() {
    const auto m = gecko::calculate_metrics({make_ok(200, 20.0), make_ok(500, 40.0),
        make_transport_err(50.0)}, std::chrono::duration<double>(1.0));
    gecko::Config config;
    config.url = "http://localhost:8000/";
    std::ostringstream captured;
    auto* saved = std::cout.rdbuf(captured.rdbuf());
    gecko::print_report(config, m);
    const bool passed = gecko::print_auto_verdict(m);
    std::cout.rdbuf(saved);
    assert(!passed);
    const auto plain = captured.str();
    assert(plain.find("\033[") == std::string::npos);
    assert(plain.find("\xE2\x96\x80") == std::string::npos);
    assert(plain.find("\xE2\x96\x84") == std::string::npos);
    assert(plain.find("Latency Distribution") != std::string::npos);
    assert(plain.find("Sample Error:    Timed out") != std::string::npos);
    assert(plain.find("[200]") != std::string::npos);
    assert(plain.find("[500]") != std::string::npos);
    assert(plain.find("[FAIL]") != std::string::npos);
}

void test_plain_report_output() {
    // CTest captures stdout, so this covers redirected output with NO_COLOR unset.
    if (!gecko::should_render_live_progress()) {
        assert_plain_report_output();
    }
    // Also enforce the explicit NO_COLOR behavior, without leaking into later tests.
    const char* original = std::getenv("NO_COLOR");
    const std::optional<std::string> saved = original != nullptr
        ? std::optional<std::string>{original}
        : std::nullopt;
#ifdef _WIN32
    const int set_result = _putenv_s("NO_COLOR", "1");
#else
    const int set_result = setenv("NO_COLOR", "1", 1);
#endif
    assert(set_result == 0);
    assert(!gecko::should_render_live_progress());
    assert_plain_report_output();
#ifdef _WIN32
    const int restore_result = _putenv_s("NO_COLOR", saved ? saved->c_str() : "");
#else
    const int restore_result = saved ? setenv("NO_COLOR", saved->c_str(), 1) : unsetenv("NO_COLOR");
#endif
    assert(restore_result == 0);
    const char* restored = std::getenv("NO_COLOR");
    assert(saved ? (restored != nullptr && *saved == restored) : restored == nullptr);
}

} // namespace

int main() {
    test_empty_results();
    test_single_result();
    test_percentiles_nearest_rank();
    test_mixed_errors_and_status_codes();
    test_cli_parsing();
    test_auto_url_joining();
    test_localhost_url_detection();
    test_progress_line_formatting();
    test_plain_report_output();

    std::cout << "All metrics and CLI tests passed.\n";
    return 0;
}
