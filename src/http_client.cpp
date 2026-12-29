#include "gecko/http_client.hpp"

#include <curl/curl.h>

#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace gecko {

namespace {

std::size_t discard_response_body(char* /*ptr*/, std::size_t size, std::size_t nmemb, void* /*userdata*/) {
    return size * nmemb;
}

} // namespace

CurlGlobal::CurlGlobal() {
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        throw std::runtime_error("Failed to initialize libcurl globally.");
    }
}

CurlGlobal::~CurlGlobal() {
    curl_global_cleanup();
}

HttpClient::HttpClient() : handle_(curl_easy_init()) {
    if (!handle_) {
        throw std::runtime_error("Failed to create libcurl easy handle.");
    }
}

HttpClient::~HttpClient() {
    if (handle_) {
        curl_easy_cleanup(handle_);
    }
}

HttpClient::HttpClient(HttpClient&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)) {}

HttpClient& HttpClient::operator=(HttpClient&& other) noexcept {
    if (this != &other) {
        if (handle_) {
            curl_easy_cleanup(handle_);
        }
        handle_ = std::exchange(other.handle_, nullptr);
    }
    return *this;
}

RequestResult HttpClient::get(const std::string& url, int timeout_seconds) const {
    RequestResult result;
    if (!handle_) {
        result.error_message = "HTTP client handle is not initialized.";
        return result;
    }

    curl_easy_reset(handle_);
    curl_easy_setopt(handle_, CURLOPT_URL, url.c_str());
    curl_easy_setopt(handle_, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(handle_, CURLOPT_TIMEOUT, static_cast<long>(timeout_seconds));
    curl_easy_setopt(handle_, CURLOPT_CONNECTTIMEOUT, static_cast<long>(timeout_seconds));
    curl_easy_setopt(handle_, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle_, CURLOPT_USERAGENT, "gecko/0.1.0");
    curl_easy_setopt(handle_, CURLOPT_WRITEFUNCTION, discard_response_body);

    const auto start = std::chrono::steady_clock::now();
    const CURLcode code = curl_easy_perform(handle_);
    const auto end = std::chrono::steady_clock::now();

    result.latency = std::chrono::duration<double, std::milli>(end - start);

    if (code == CURLE_OK) {
        long http_code = 0;
        curl_easy_getinfo(handle_, CURLINFO_RESPONSE_CODE, &http_code);
        result.status_code = http_code;
        result.success = true;
    } else {
        result.success = false;
        result.error_message = curl_easy_strerror(code);
    }

    return result;
}

} // namespace gecko
