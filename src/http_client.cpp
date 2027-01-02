#include "gecko/http_client.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace gecko {

namespace {

constexpr long kMaxRedirects = 10L;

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

class CurlUrlGuard {
  public:
    CurlUrlGuard() : url_(curl_url()) {}
    ~CurlUrlGuard() {
        if (url_) {
            curl_url_cleanup(url_);
        }
    }

    CurlUrlGuard(const CurlUrlGuard&) = delete;
    CurlUrlGuard& operator=(const CurlUrlGuard&) = delete;

    CURLU* get() const noexcept { return url_; }

  private:
    CURLU* url_ = nullptr;
};

std::string to_lower_ascii(std::string_view input) {
    std::string out(input);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string header_name_lower(std::string_view header) {
    const std::size_t colon = header.find(':');
    std::string_view name = (colon == std::string_view::npos) ? header : header.substr(0, colon);
    while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) {
        name.remove_prefix(1);
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) {
        name.remove_suffix(1);
    }
    return to_lower_ascii(name);
}

bool has_content_type_header(const std::vector<std::string>& headers) {
    for (const auto& h : headers) {
        if (header_name_lower(h) == "content-type") {
            return true;
        }
    }
    return false;
}

bool is_sensitive_header(std::string_view header) {
    const std::string name = header_name_lower(header);
    return name == "authorization" || name == "proxy-authorization" || name == "cookie";
}

bool has_sensitive_headers(const std::vector<std::string>& headers) {
    return std::any_of(headers.begin(), headers.end(), [](const std::string& h) { return is_sensitive_header(h); });
}

std::string get_url_part(CURLU* url, CURLUPart part) {
    char* raw = nullptr;
    if (curl_url_get(url, part, &raw, 0) != CURLUE_OK || !raw) {
        return {};
    }
    std::string out(raw);
    curl_free(raw);
    return out;
}

std::string extract_origin(const std::string& raw_url) {
    CurlUrlGuard guard;
    if (!guard.get() || curl_url_set(guard.get(), CURLUPART_URL, raw_url.c_str(), 0) != CURLUE_OK) {
        return {};
    }
    const std::string scheme = to_lower_ascii(get_url_part(guard.get(), CURLUPART_SCHEME));
    const std::string host = to_lower_ascii(get_url_part(guard.get(), CURLUPART_HOST));
    std::string port = get_url_part(guard.get(), CURLUPART_PORT);
    if (port.empty()) {
        port = (scheme == "https") ? "443" : "80";
    }
    if (scheme.empty() || host.empty()) {
        return {};
    }
    return scheme + "://" + host + ":" + port;
}

bool is_http_or_https_url(const std::string& raw_url) {
    CurlUrlGuard guard;
    if (!guard.get() || curl_url_set(guard.get(), CURLUPART_URL, raw_url.c_str(), 0) != CURLUE_OK) {
        return false;
    }
    const std::string scheme = to_lower_ascii(get_url_part(guard.get(), CURLUPART_SCHEME));
    return scheme == "http" || scheme == "https";
}

void set_curl_error(RequestResult& result, CURLcode code) {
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

void prepare_easy_handle(CURL* handle, const std::string& target_url, const std::string& method, const std::string& body, const std::vector<std::string>& headers, bool strip_sensitive, long timeout_ms, bool follow_natively, CurlHeaderList& header_list) {
    curl_easy_reset(handle);
    curl_easy_setopt(handle, CURLOPT_URL, target_url.c_str());
    curl_easy_setopt(handle, CURLOPT_TIMEOUT_MS, timeout_ms);
    curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT_MS, timeout_ms);
    curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle, CURLOPT_USERAGENT, "gecko/0.1.0");
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, discard_response_body);
    curl_easy_setopt(handle, CURLOPT_UNRESTRICTED_AUTH, 0L);

    if (follow_natively) {
        curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(handle, CURLOPT_MAXREDIRS, kMaxRedirects);
#if LIBCURL_VERSION_NUM >= 0x075500
        curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
        curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif
    } else {
        curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 0L);
    }

    for (const auto& h : headers) {
        if (strip_sensitive && is_sensitive_header(h)) {
            continue;
        }
        header_list.append(h);
    }

    if (method == "POST") {
        curl_easy_setopt(handle, CURLOPT_POST, 1L);
        curl_easy_setopt(handle, CURLOPT_POSTFIELDS, body.c_str());
        curl_easy_setopt(handle, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
        if (!body.empty() && !has_content_type_header(headers)) {
            header_list.append("Content-Type: application/json");
        }
    } else {
        curl_easy_setopt(handle, CURLOPT_HTTPGET, 1L);
    }

    if (header_list.get() != nullptr) {
        curl_easy_setopt(handle, CURLOPT_HTTPHEADER, header_list.get());
    }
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

    const long timeout_ms = static_cast<long>((std::max)(1, config.timeout_seconds)) * 1000L;
    const auto start = std::chrono::steady_clock::now();

    if (config.follow_redirects && has_sensitive_headers(config.headers)) {
        const std::string original_origin = extract_origin(config.url);
        const auto deadline = start + std::chrono::milliseconds(timeout_ms);
        std::string current_url = config.url;
        std::string current_method = config.method;
        long hops = 0;

        while (true) {
            const auto now = std::chrono::steady_clock::now();
            const long remaining_ms = static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
            if (remaining_ms <= 0) {
                set_curl_error(result, CURLE_OPERATION_TIMEDOUT);
                break;
            }

            const std::string current_origin = extract_origin(current_url);
            const bool strip_sensitive = original_origin.empty() || current_origin.empty() || current_origin != original_origin;

            CurlHeaderList header_list;
            prepare_easy_handle(handle_, current_url, current_method, config.body, config.headers, strip_sensitive, remaining_ms, false, header_list);

            const CURLcode code = curl_easy_perform(handle_);
            if (code != CURLE_OK) {
                set_curl_error(result, code);
                break;
            }

            long http_code = 0;
            curl_easy_getinfo(handle_, CURLINFO_RESPONSE_CODE, &http_code);

            char* raw_redirect = nullptr;
            curl_easy_getinfo(handle_, CURLINFO_REDIRECT_URL, &raw_redirect);

            const bool is_redirect = (http_code == 301 || http_code == 302 || http_code == 303 || http_code == 307 || http_code == 308);
            if (is_redirect && raw_redirect != nullptr && raw_redirect[0] != '\0') {
                if (hops >= kMaxRedirects) {
                    set_curl_error(result, CURLE_TOO_MANY_REDIRECTS);
                    break;
                }
                const std::string next_url(raw_redirect);
                if (!is_http_or_https_url(next_url)) {
                    result.success = false;
                    result.error_kind = RequestErrorKind::Other;
                    result.error_message = "Redirect protocol not allowed (only HTTP/HTTPS supported).";
                    break;
                }
                if ((http_code == 301 || http_code == 302 || http_code == 303) && current_method == "POST") {
                    current_method = "GET";
                }
                current_url = next_url;
                ++hops;
                continue;
            }

            result.status_code = http_code;
            result.redirect_count = hops;
            result.effective_url = current_url;
            result.success = true;
            break;
        }

        const auto end = std::chrono::steady_clock::now();
        result.latency = std::chrono::duration<double, std::milli>(end - start);
        return result;
    }

    CurlHeaderList header_list;
    prepare_easy_handle(handle_, config.url, config.method, config.body, config.headers, false, timeout_ms, config.follow_redirects, header_list);

    const CURLcode code = curl_easy_perform(handle_);
    const auto end = std::chrono::steady_clock::now();

    result.latency = std::chrono::duration<double, std::milli>(end - start);

    if (code == CURLE_OK) {
        long http_code = 0;
        long redirect_count = 0;
        char* effective_url = nullptr;
        curl_easy_getinfo(handle_, CURLINFO_RESPONSE_CODE, &http_code);
        curl_easy_getinfo(handle_, CURLINFO_REDIRECT_COUNT, &redirect_count);
        curl_easy_getinfo(handle_, CURLINFO_EFFECTIVE_URL, &effective_url);
        result.status_code = http_code;
        result.redirect_count = redirect_count;
        result.effective_url = (effective_url != nullptr) ? std::string(effective_url) : config.url;
        result.success = true;
    } else {
        set_curl_error(result, code);
    }

    return result;
}

} // namespace gecko
