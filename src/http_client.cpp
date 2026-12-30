#include "gecko/http_client.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

namespace gecko {

namespace {

std::size_t discard_response_body(char* /*ptr*/, std::size_t size, std::size_t nmemb, void* /*userdata*/) {
    return size * nmemb;
}

class CurlHeaderList {
public:
    CurlHeaderList() = default;
    ~CurlHeaderList() {
        if (list_) {
            curl_slist_free_all(list_);
        }
    }

    CurlHeaderList(const CurlHeaderList&) = delete;
    CurlHeaderList& operator=(const CurlHeaderList&) = delete;

    void append(const std::string& header) {
        curl_slist* updated = curl_slist_append(list_, header.c_str());
        if (!updated) {
            throw std::runtime_error("Failed to append HTTP header.");
        }
        list_ = updated;
    }

    curl_slist* get() const noexcept { return list_; }

private:
    curl_slist* list_ = nullptr;
};

bool has_content_type_header(const std::vector<std::string>& headers) {
    for (const auto& h : headers) {
        std::string lower = h.substr(0, h.find(':'));
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower == "content-type") {
            return true;
        }
    }
    return false;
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
    Config cfg;
    cfg.url = url;
    cfg.method = "GET";
    cfg.timeout_seconds = timeout_seconds;
    return send(cfg);
}

RequestResult HttpClient::send(const Config& config) const {
    RequestResult result;
    if (!handle_) {
        result.error_message = "HTTP client handle is not initialized.";
        result.error_kind = RequestErrorKind::Other;
        return result;
    }

    curl_easy_reset(handle_);
    curl_easy_setopt(handle_, CURLOPT_URL, config.url.c_str());
    curl_easy_setopt(handle_, CURLOPT_TIMEOUT, static_cast<long>(config.timeout_seconds));
    curl_easy_setopt(handle_, CURLOPT_CONNECTTIMEOUT, static_cast<long>(config.timeout_seconds));
    curl_easy_setopt(handle_, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle_, CURLOPT_USERAGENT, "gecko/0.1.0");
    curl_easy_setopt(handle_, CURLOPT_WRITEFUNCTION, discard_response_body);

    CurlHeaderList header_list;
    for (const auto& h : config.headers) {
        header_list.append(h);
    }

    if (config.method == "POST") {
        curl_easy_setopt(handle_, CURLOPT_POST, 1L);
        curl_easy_setopt(handle_, CURLOPT_POSTFIELDS, config.body.c_str());
        curl_easy_setopt(handle_, CURLOPT_POSTFIELDSIZE, static_cast<long>(config.body.size()));
        if (!config.body.empty() && !has_content_type_header(config.headers)) {
            header_list.append("Content-Type: application/json");
        }
    } else {
        curl_easy_setopt(handle_, CURLOPT_HTTPGET, 1L);
    }

    if (header_list.get() != nullptr) {
        curl_easy_setopt(handle_, CURLOPT_HTTPHEADER, header_list.get());
    }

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
        switch (code) {
            case CURLE_OPERATION_TIMEDOUT:
                result.error_kind = RequestErrorKind::Timeout;
                break;
            case CURLE_COULDNT_CONNECT:
                result.error_kind = RequestErrorKind::Connection;
                break;
            default:
                result.error_kind = RequestErrorKind::Other;
                break;
        }
    }

    return result;
}

} // namespace gecko
