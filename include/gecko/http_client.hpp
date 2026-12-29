#pragma once

#include "gecko/config.hpp"
#include "gecko/request_result.hpp"

#include <string>

typedef void CURL;

namespace gecko {

class CurlGlobal {
public:
    CurlGlobal();
    ~CurlGlobal();

    CurlGlobal(const CurlGlobal&) = delete;
    CurlGlobal& operator=(const CurlGlobal&) = delete;
};

class HttpClient {
public:
    HttpClient();
    ~HttpClient();

    HttpClient(const HttpClient&) = delete;
    HttpClient& operator=(const HttpClient&) = delete;

    HttpClient(HttpClient&& other) noexcept;
    HttpClient& operator=(HttpClient&& other) noexcept;

    RequestResult get(const std::string& url, int timeout_seconds) const;
    RequestResult send(const Config& config) const;

private:
    CURL* handle_ = nullptr;
};

} // namespace gecko
