#include "gecko/http_client.hpp"
#include "gecko/load_test.hpp"
#include "gecko/metrics.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

inline void gecko_check(bool condition, const char* expr, const char* file, int line) {
    if (!condition) {
        std::ostringstream oss;
        oss << "Check failed at " << file << ":" << line << " -> " << expr;
        throw std::runtime_error(oss.str());
    }
}

#define GECKO_CHECK(cond) gecko_check((cond), #cond, __FILE__, __LINE__)

#ifdef _WIN32
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;

void close_socket(SocketHandle sock) noexcept {
    if (sock != kInvalidSocket) {
        closesocket(sock);
    }
}

bool poll_readable(SocketHandle sock, int timeout_ms) noexcept {
    WSAPOLLFD pfd{};
    pfd.fd = sock;
    pfd.events = POLLRDNORM;
    return WSAPoll(&pfd, 1, timeout_ms) > 0 && (pfd.revents & POLLRDNORM) != 0;
}

void set_socket_recv_timeout(SocketHandle sock, int timeout_ms) noexcept {
    const DWORD tv = static_cast<DWORD>(timeout_ms);
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
}

bool send_all(SocketHandle sock, std::string_view data) noexcept {
    std::size_t sent_total = 0;
    while (sent_total < data.size()) {
        const int chunk = static_cast<int>(data.size() - sent_total);
        const int n = send(sock, data.data() + sent_total, chunk, 0);
        if (n <= 0) {
            return false;
        }
        sent_total += static_cast<std::size_t>(n);
    }
    return true;
}

struct WsaGuard {
    WsaGuard() {
        WSADATA wsa_data{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
            throw std::runtime_error("WSAStartup failed");
        }
    }
    ~WsaGuard() { WSACleanup(); }
    WsaGuard(const WsaGuard&) = delete;
    WsaGuard& operator=(const WsaGuard&) = delete;
};
#else
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;

void close_socket(SocketHandle sock) noexcept {
    if (sock != kInvalidSocket) {
        close(sock);
    }
}

bool poll_readable(SocketHandle sock, int timeout_ms) noexcept {
    pollfd pfd{};
    pfd.fd = sock;
    pfd.events = POLLIN;
    return poll(&pfd, 1, timeout_ms) > 0 && (pfd.revents & POLLIN) != 0;
}

void set_socket_recv_timeout(SocketHandle sock, int timeout_ms) noexcept {
    timeval tv{};
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = static_cast<decltype(tv.tv_usec)>(timeout_ms % 1000) * static_cast<decltype(tv.tv_usec)>(1000);
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

bool send_all(SocketHandle sock, std::string_view data) noexcept {
    std::size_t sent_total = 0;
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags = MSG_NOSIGNAL;
#endif
    while (sent_total < data.size()) {
        const ssize_t n = send(sock, data.data() + sent_total, data.size() - sent_total, flags);
        if (n <= 0) {
            return false;
        }
        sent_total += static_cast<std::size_t>(n);
    }
    return true;
}
#endif

class SocketGuard {
  public:
    explicit SocketGuard(SocketHandle sock = kInvalidSocket) noexcept : sock_(sock) {}
    ~SocketGuard() { close_socket(sock_); }

    SocketGuard(const SocketGuard&) = delete;
    SocketGuard& operator=(const SocketGuard&) = delete;

    SocketGuard(SocketGuard&& other) noexcept : sock_(other.sock_) {
        other.sock_ = kInvalidSocket;
    }

    SocketGuard& operator=(SocketGuard&& other) noexcept {
        if (this != &other) {
            close_socket(sock_);
            sock_ = other.sock_;
            other.sock_ = kInvalidSocket;
        }
        return *this;
    }

    SocketHandle get() const noexcept { return sock_; }

  private:
    SocketHandle sock_ = kInvalidSocket;
};

std::string to_lower_ascii(std::string_view input) {
    std::string out(input);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string trim_ascii(std::string_view input) {
    std::size_t start = 0;
    while (start < input.size() && (input[start] == ' ' || input[start] == '\t' || input[start] == '\r')) {
        ++start;
    }
    std::size_t end = input.size();
    while (end > start && (input[end - 1] == ' ' || input[end - 1] == '\t' || input[end - 1] == '\r')) {
        --end;
    }
    return std::string(input.substr(start, end - start));
}

struct RecordedRequest {
    std::string method;
    std::string path;
    std::map<std::string, std::string> headers;
    std::string body;
};

class LocalHttpServer {
  public:
    LocalHttpServer() {
        SocketGuard sock(socket(AF_INET, SOCK_STREAM, 0));
        if (sock.get() == kInvalidSocket) {
            throw std::runtime_error("Failed to create server socket");
        }

        const int opt = 1;
        setsockopt(sock.get(), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;

        if (bind(sock.get(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
            throw std::runtime_error("Failed to bind loopback server socket");
        }

        if (listen(sock.get(), 128) != 0) {
            throw std::runtime_error("Failed to listen on loopback server socket");
        }

        sockaddr_in bound{};
        socklen_t len = sizeof(bound);
        if (getsockname(sock.get(), reinterpret_cast<sockaddr*>(&bound), &len) != 0) {
            throw std::runtime_error("Failed to inspect bound loopback port");
        }

        port_ = ntohs(bound.sin_port);
        listen_sock_ = std::move(sock);
        accept_thread_ = std::thread(&LocalHttpServer::accept_loop, this);
    }

    ~LocalHttpServer() {
        stop();
    }

    LocalHttpServer(const LocalHttpServer&) = delete;
    LocalHttpServer& operator=(const LocalHttpServer&) = delete;

    std::uint16_t port() const noexcept { return port_; }

    std::string url(std::string_view path) const {
        return "http://127.0.0.1:" + std::to_string(port_) + std::string(path);
    }

    int ok_hits() const noexcept { return ok_hits_.load(std::memory_order_acquire); }
    int echo_hits() const noexcept { return echo_hits_.load(std::memory_order_acquire); }
    int error_hits() const noexcept { return error_hits_.load(std::memory_order_acquire); }
    int slow_hits() const noexcept { return slow_hits_.load(std::memory_order_acquire); }

    std::vector<RecordedRequest> recorded_echoes() const {
        std::lock_guard<std::mutex> lock(records_mutex_);
        return recorded_echoes_;
    }

    void stop() {
        bool expected = false;
        if (!stop_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return;
        }
        if (accept_thread_.joinable()) {
            accept_thread_.join();
        }
        std::vector<std::thread> to_join;
        {
            std::lock_guard<std::mutex> lock(workers_mutex_);
            to_join.swap(workers_);
        }
        for (auto& t : to_join) {
            if (t.joinable()) {
                t.join();
            }
        }
    }

  private:
    void accept_loop() {
        while (!stop_.load(std::memory_order_acquire)) {
            if (!poll_readable(listen_sock_.get(), 25)) {
                continue;
            }
            sockaddr_in client_addr{};
            socklen_t client_len = sizeof(client_addr);
            SocketHandle client = accept(listen_sock_.get(), reinterpret_cast<sockaddr*>(&client_addr), &client_len);
            if (client == kInvalidSocket) {
                continue;
            }
            std::lock_guard<std::mutex> lock(workers_mutex_);
            workers_.emplace_back([this, client]() { handle_client(SocketGuard(client)); });
        }
    }

    void handle_client(SocketGuard client) {
        set_socket_recv_timeout(client.get(), 5000);

        std::string raw;
        std::array<char, 4096> buf{};
        std::size_t header_end = std::string::npos;

        while (header_end == std::string::npos) {
            const int n = static_cast<int>(recv(client.get(), buf.data(), static_cast<int>(buf.size()), 0));
            if (n <= 0) {
                return;
            }
            raw.append(buf.data(), static_cast<std::size_t>(n));
            header_end = raw.find("\r\n\r\n");
            if (raw.size() > 65536) {
                return;
            }
        }

        const std::string header_block = raw.substr(0, header_end);
        std::string body = raw.substr(header_end + 4);

        std::istringstream stream(header_block);
        std::string request_line;
        if (!std::getline(stream, request_line)) {
            return;
        }
        if (!request_line.empty() && request_line.back() == '\r') {
            request_line.pop_back();
        }

        std::istringstream req_parts(request_line);
        std::string method;
        std::string path;
        req_parts >> method >> path;

        std::map<std::string, std::string> headers;
        std::string line;
        while (std::getline(stream, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) {
                const std::string key = to_lower_ascii(trim_ascii(std::string_view(line).substr(0, colon)));
                const std::string val = trim_ascii(std::string_view(line).substr(colon + 1));
                headers[key] = val;
            }
        }

        const auto expect_it = headers.find("expect");
        if (expect_it != headers.end() && to_lower_ascii(expect_it->second) == "100-continue") {
            if (!send_all(client.get(), "HTTP/1.1 100 Continue\r\n\r\n")) {
                return;
            }
        }

        std::size_t content_length = 0;
        const auto len_it = headers.find("content-length");
        if (len_it != headers.end()) {
            try {
                content_length = static_cast<std::size_t>(std::stoul(len_it->second));
            } catch (...) {
                return;
            }
        }

        while (body.size() < content_length) {
            const int n = static_cast<int>(recv(client.get(), buf.data(), static_cast<int>(buf.size()), 0));
            if (n <= 0) {
                return;
            }
            body.append(buf.data(), static_cast<std::size_t>(n));
        }
        if (body.size() > content_length) {
            body.resize(content_length);
        }

        int status_code = 404;
        std::string status_text = "Not Found";
        std::string resp_body = "not found";
        std::string content_type = "text/plain";
        std::string location_header;

        if (path == "/ok") {
            ok_hits_.fetch_add(1, std::memory_order_acq_rel);
            status_code = 200;
            status_text = "OK";
            resp_body = R"({"status":"ok"})";
            content_type = "application/json";
        } else if (path == "/echo") {
            echo_hits_.fetch_add(1, std::memory_order_acq_rel);
            {
                std::lock_guard<std::mutex> lock(records_mutex_);
                recorded_echoes_.push_back(RecordedRequest{method, path, headers, body});
            }
            status_code = 201;
            status_text = "Created";
            resp_body = body;
            content_type = "application/json";
        } else if (path == "/error") {
            error_hits_.fetch_add(1, std::memory_order_acq_rel);
            status_code = 503;
            status_text = "Service Unavailable";
            resp_body = "upstream unavailable";
        } else if (path == "/slow") {
            slow_hits_.fetch_add(1, std::memory_order_acq_rel);
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2500);
            while (!stop_.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            }
            status_code = 200;
            status_text = "OK";
            resp_body = "delayed";
        } else if (path == "/redir-rel") {
            status_code = 302;
            status_text = "Found";
            resp_body = "redirecting";
            location_header = "/ok";
        } else if (path == "/redir-abs") {
            status_code = 302;
            status_text = "Found";
            resp_body = "redirecting";
            location_header = url("/ok");
        } else if (path == "/redir-post-302") {
            status_code = 302;
            status_text = "Found";
            resp_body = "redirecting";
            location_header = "/echo";
        } else if (path == "/redir-post-307") {
            status_code = 307;
            status_text = "Temporary Redirect";
            resp_body = "redirecting";
            location_header = "/echo";
        } else if (path == "/redir-loop") {
            status_code = 302;
            status_text = "Found";
            resp_body = "loop";
            location_header = "/redir-loop";
        } else if (path == "/redir-to-error") {
            status_code = 302;
            status_text = "Found";
            resp_body = "redirecting";
            location_header = "/error";
        } else if (path == "/redir-same-auth") {
            status_code = 302;
            status_text = "Found";
            resp_body = "redirecting";
            location_header = "/echo";
        } else if (path.starts_with("/redir-cross-host?target=")) {
            status_code = 302;
            status_text = "Found";
            resp_body = "redirecting";
            location_header = path.substr(std::string_view("/redir-cross-host?target=").size());
        }

        std::ostringstream resp;
        resp << "HTTP/1.1 " << status_code << ' ' << status_text << "\r\n"
             << "Content-Type: " << content_type << "\r\n";
        if (!location_header.empty()) {
            resp << "Location: " << location_header << "\r\n";
        }
        resp << "Content-Length: " << resp_body.size() << "\r\n"
             << "Connection: close\r\n\r\n"
             << resp_body;
        send_all(client.get(), resp.str());
    }

    SocketGuard listen_sock_;
    std::uint16_t port_ = 0;
    std::atomic<bool> stop_{false};
    std::thread accept_thread_;
    std::mutex workers_mutex_;
    std::vector<std::thread> workers_;

    std::atomic<int> ok_hits_{0};
    std::atomic<int> echo_hits_{0};
    std::atomic<int> error_hits_{0};
    std::atomic<int> slow_hits_{0};
    mutable std::mutex records_mutex_;
    std::vector<RecordedRequest> recorded_echoes_;
};

std::string make_closed_loopback_url() {
    SocketGuard sock(socket(AF_INET, SOCK_STREAM, 0));
    GECKO_CHECK(sock.get() != kInvalidSocket);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;

    GECKO_CHECK(bind(sock.get(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0);

    sockaddr_in bound{};
    socklen_t len = sizeof(bound);
    GECKO_CHECK(getsockname(sock.get(), reinterpret_cast<sockaddr*>(&bound), &len) == 0);

    const std::uint16_t port = ntohs(bound.sin_port);
    return "http://127.0.0.1:" + std::to_string(port) + "/";
}

void test_concurrent_exact_request_count(const LocalHttpServer& server) {
    gecko::Config cfg;
    cfg.url = server.url("/ok");
    cfg.method = "GET";
    cfg.requests = 50;
    cfg.concurrency = 8;
    cfg.timeout_seconds = 5;

    const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
    const gecko::Metrics metrics = gecko::calculate_metrics(output.results, output.total_duration);

    GECKO_CHECK(server.ok_hits() == 50);
    GECKO_CHECK(output.results.size() == 50);
    GECKO_CHECK(metrics.total_requests == 50);
    GECKO_CHECK(metrics.successful_requests == 50);
    GECKO_CHECK(metrics.failed_requests == 0);
    GECKO_CHECK(metrics.transport_errors == 0);
    GECKO_CHECK(metrics.http_errors == 0);
    GECKO_CHECK(metrics.status_counts.at(200) == 50);
    GECKO_CHECK(metrics.requests_per_sec > 0.0);
    GECKO_CHECK(metrics.min_latency_ms >= 0.0);
    GECKO_CHECK(metrics.max_latency_ms >= metrics.min_latency_ms);
}

void test_post_json_and_custom_headers(const LocalHttpServer& server) {
    {
        gecko::Config cfg;
        cfg.url = server.url("/echo");
        cfg.method = "POST";
        cfg.body = R"({"hello":"gecko","count":42})";
        cfg.headers = {"X-Gecko-Token: secret-123", "X-Custom: alpha"};
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        const gecko::Metrics metrics = gecko::calculate_metrics(output.results, output.total_duration);

        GECKO_CHECK(metrics.total_requests == 1);
        GECKO_CHECK(metrics.successful_requests == 1);
        GECKO_CHECK(metrics.status_counts.at(201) == 1);
    }

    {
        gecko::Config cfg;
        cfg.url = server.url("/echo");
        cfg.method = "POST";
        cfg.body = "plain-payload";
        cfg.headers = {"Content-Type: text/plain"};
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        GECKO_CHECK(output.results.size() == 1);
        GECKO_CHECK(output.results[0].success);
        GECKO_CHECK(output.results[0].status_code == 201);
    }

    GECKO_CHECK(server.echo_hits() == 2);
    const auto echoes = server.recorded_echoes();
    GECKO_CHECK(echoes.size() == 2);

    GECKO_CHECK(echoes[0].method == "POST");
    GECKO_CHECK(echoes[0].path == "/echo");
    GECKO_CHECK(echoes[0].body == R"({"hello":"gecko","count":42})");
    GECKO_CHECK(echoes[0].headers.at("x-gecko-token") == "secret-123");
    GECKO_CHECK(echoes[0].headers.at("x-custom") == "alpha");
    GECKO_CHECK(echoes[0].headers.at("content-type") == "application/json");

    GECKO_CHECK(echoes[1].method == "POST");
    GECKO_CHECK(echoes[1].body == "plain-payload");
    GECKO_CHECK(echoes[1].headers.at("content-type") == "text/plain");
}

void test_http_5xx_counted_as_http_errors(const LocalHttpServer& server) {
    gecko::Config cfg;
    cfg.url = server.url("/error");
    cfg.method = "GET";
    cfg.requests = 6;
    cfg.concurrency = 3;
    cfg.timeout_seconds = 5;

    const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
    const gecko::Metrics metrics = gecko::calculate_metrics(output.results, output.total_duration);

    GECKO_CHECK(server.error_hits() == 6);
    GECKO_CHECK(metrics.total_requests == 6);
    GECKO_CHECK(metrics.successful_requests == 0);
    GECKO_CHECK(metrics.failed_requests == 6);
    GECKO_CHECK(metrics.http_errors == 6);
    GECKO_CHECK(metrics.transport_errors == 0);
    GECKO_CHECK(metrics.status_counts.at(503) == 6);
}

void test_timeout_enforcement(const LocalHttpServer& server) {
    gecko::Config cfg;
    cfg.url = server.url("/slow");
    cfg.method = "GET";
    cfg.requests = 2;
    cfg.concurrency = 2;
    cfg.timeout_seconds = 1;

    const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
    const gecko::Metrics metrics = gecko::calculate_metrics(output.results, output.total_duration);

    GECKO_CHECK(server.slow_hits() == 2);
    GECKO_CHECK(output.results.size() == 2);
    GECKO_CHECK(metrics.total_requests == 2);
    GECKO_CHECK(metrics.successful_requests == 0);
    GECKO_CHECK(metrics.failed_requests == 2);
    GECKO_CHECK(metrics.transport_errors == 2);
    GECKO_CHECK(metrics.http_errors == 0);
    GECKO_CHECK(output.total_duration.count() < 2.2);

    for (const auto& res : output.results) {
        GECKO_CHECK(!res.success);
        GECKO_CHECK(res.error_kind == gecko::RequestErrorKind::Timeout);
    }
}

void test_preflight_diagnostics(const LocalHttpServer& server) {
    {
        gecko::Config cfg;
        cfg.url = server.url("/ok");
        cfg.timeout_seconds = 3;
        const gecko::RequestResult ok = gecko::preflight_check(cfg);
        GECKO_CHECK(ok.success);
        GECKO_CHECK(ok.status_code == 200);
        GECKO_CHECK(ok.error_kind == gecko::RequestErrorKind::None);
    }

    {
        gecko::Config cfg;
        cfg.url = make_closed_loopback_url();
        cfg.timeout_seconds = 3;
        const gecko::RequestResult refused = gecko::preflight_check(cfg);
        GECKO_CHECK(!refused.success);
        GECKO_CHECK(refused.error_kind == gecko::RequestErrorKind::Connection);
    }
}

void test_duration_mode_load_test(const LocalHttpServer& server) {
    gecko::Config cfg;
    cfg.url = server.url("/ok");
    cfg.method = "GET";
    cfg.duration_seconds = 1;
    cfg.concurrency = 4;
    cfg.timeout_seconds = 5;

    const int before_hits = server.ok_hits();
    const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
    const gecko::Metrics metrics = gecko::calculate_metrics(output.results, output.total_duration);
    const int delta_hits = server.ok_hits() - before_hits;

    GECKO_CHECK(delta_hits > 0);
    GECKO_CHECK(metrics.total_requests == delta_hits);
    GECKO_CHECK(metrics.successful_requests == delta_hits);
    GECKO_CHECK(metrics.failed_requests == 0);
    GECKO_CHECK(metrics.status_counts.at(200) == delta_hits);
    GECKO_CHECK(output.total_duration.count() >= 0.9);
}

void test_redirect_following(const LocalHttpServer& server) {
    {
        gecko::Config cfg;
        cfg.url = server.url("/redir-rel");
        cfg.requests = 2;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;
        cfg.follow_redirects = false;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        GECKO_CHECK(output.results.size() == 2);
        for (const auto& res : output.results) {
            GECKO_CHECK(res.success);
            GECKO_CHECK(res.status_code == 302);
            GECKO_CHECK(res.redirect_count == 0);
        }
    }

    {
        gecko::Config cfg;
        cfg.url = server.url("/redir-rel");
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;
        cfg.follow_redirects = true;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        GECKO_CHECK(output.results.size() == 1);
        GECKO_CHECK(output.results[0].success);
        GECKO_CHECK(output.results[0].status_code == 200);
        GECKO_CHECK(output.results[0].redirect_count == 1);
        GECKO_CHECK(output.results[0].effective_url == server.url("/ok"));
    }

    {
        gecko::Config cfg;
        cfg.url = server.url("/redir-abs");
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;
        cfg.follow_redirects = true;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        GECKO_CHECK(output.results.size() == 1);
        GECKO_CHECK(output.results[0].success);
        GECKO_CHECK(output.results[0].status_code == 200);
        GECKO_CHECK(output.results[0].redirect_count == 1);
        GECKO_CHECK(output.results[0].effective_url == server.url("/ok"));
    }

    {
        const std::size_t before = server.recorded_echoes().size();
        gecko::Config cfg;
        cfg.url = server.url("/redir-post-302");
        cfg.method = "POST";
        cfg.body = R"({"step":"302"})";
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;
        cfg.follow_redirects = true;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        GECKO_CHECK(output.results.size() == 1);
        GECKO_CHECK(output.results[0].success);
        GECKO_CHECK(output.results[0].status_code == 201);
        GECKO_CHECK(output.results[0].redirect_count == 1);

        const auto echoes = server.recorded_echoes();
        GECKO_CHECK(echoes.size() == before + 1);
        GECKO_CHECK(echoes.back().method == "GET");
    }

    {
        const std::size_t before = server.recorded_echoes().size();
        gecko::Config cfg;
        cfg.url = server.url("/redir-post-307");
        cfg.method = "POST";
        cfg.body = R"({"step":"307"})";
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;
        cfg.follow_redirects = true;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        GECKO_CHECK(output.results.size() == 1);
        GECKO_CHECK(output.results[0].success);
        GECKO_CHECK(output.results[0].status_code == 201);
        GECKO_CHECK(output.results[0].redirect_count == 1);

        const auto echoes = server.recorded_echoes();
        GECKO_CHECK(echoes.size() == before + 1);
        GECKO_CHECK(echoes.back().method == "POST");
        GECKO_CHECK(echoes.back().body == R"({"step":"307"})");
    }

    {
        gecko::Config cfg;
        cfg.url = server.url("/redir-loop");
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;
        cfg.follow_redirects = true;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        const gecko::Metrics metrics = gecko::calculate_metrics(output.results, output.total_duration);
        GECKO_CHECK(output.results.size() == 1);
        GECKO_CHECK(!output.results[0].success);
        GECKO_CHECK(metrics.transport_errors == 1);
    }

    {
        gecko::Config cfg;
        cfg.url = server.url("/redir-to-error");
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;
        cfg.follow_redirects = true;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        const gecko::Metrics metrics = gecko::calculate_metrics(output.results, output.total_duration);
        GECKO_CHECK(output.results.size() == 1);
        GECKO_CHECK(output.results[0].success);
        GECKO_CHECK(output.results[0].status_code == 503);
        GECKO_CHECK(metrics.http_errors == 1);
        GECKO_CHECK(metrics.transport_errors == 0);
    }

    {
        const std::size_t before = server.recorded_echoes().size();
        gecko::Config cfg;
        cfg.url = server.url("/redir-same-auth");
        cfg.headers = {"Authorization: Bearer same-origin-secret"};
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;
        cfg.follow_redirects = true;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        GECKO_CHECK(output.results.size() == 1);
        GECKO_CHECK(output.results[0].success);
        GECKO_CHECK(output.results[0].status_code == 201);
        GECKO_CHECK(output.results[0].redirect_count == 1);

        const auto echoes = server.recorded_echoes();
        GECKO_CHECK(echoes.size() == before + 1);
        GECKO_CHECK(echoes.back().headers.at("authorization") == "Bearer same-origin-secret");
    }

    {
        LocalHttpServer target_server;
        gecko::Config cfg;
        cfg.url = server.url("/redir-cross-host?target=" + target_server.url("/echo"));
        cfg.headers = {"Authorization: Bearer cross-origin-secret", "X-Trace: ok"};
        cfg.requests = 1;
        cfg.concurrency = 1;
        cfg.timeout_seconds = 5;
        cfg.follow_redirects = true;

        const gecko::LoadTestOutput output = gecko::run_load_test(cfg);
        GECKO_CHECK(output.results.size() == 1);
        GECKO_CHECK(output.results[0].success);
        GECKO_CHECK(output.results[0].status_code == 201);
        GECKO_CHECK(output.results[0].redirect_count == 1);
        GECKO_CHECK(output.results[0].effective_url == target_server.url("/echo"));

        const auto echoes = target_server.recorded_echoes();
        GECKO_CHECK(echoes.size() == 1);
        GECKO_CHECK(echoes[0].headers.find("authorization") == echoes[0].headers.end());
        GECKO_CHECK(echoes[0].headers.at("x-trace") == "ok");
    }
}

} // namespace

int main() {
    try {
#ifndef _WIN32
        std::signal(SIGPIPE, SIG_IGN);
#else
        WsaGuard wsa_guard;
#endif
        gecko::CurlGlobal curl_global;

        LocalHttpServer server;
        test_concurrent_exact_request_count(server);
        test_post_json_and_custom_headers(server);
        test_http_5xx_counted_as_http_errors(server);
        test_timeout_enforcement(server);
        test_preflight_diagnostics(server);
        test_duration_mode_load_test(server);
        test_redirect_following(server);
        server.stop();

        std::cout << "All Gecko integration tests passed.\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Integration test failure: " << ex.what() << '\n';
        return 1;
    }
}
