# Requirements: Gecko

**Defined:** 2026-12-29
**Core Value:** Send controlled HTTP traffic to a target API and accurately report how the API behaves under load.

## v0.1 Requirements (All Verified)

### Build & Entry Point
- [x] **BUILD-01**: CMake configures and builds a C++20 `gecko` executable

### CLI & Configuration
- [x] **CLI-01**: `gecko --help` (`-h`) and `gecko --version` (`-v`) print usage/version and exit 0
- [x] **CLI-02**: `gecko run --url <URL> [--requests <N>] [--concurrency <N>] [--timeout <S>] [--method <GET|POST>] [--body <DATA>] [--header <K:V>]` validates inputs and exits non-zero on invalid args
- [x] **CFG-01**: `gecko::Config` stores `url`, `method`, `body`, `headers`, `requests`, `concurrency`, and `timeout_seconds` with safe defaults

### HTTP Client
- [x] **HTTP-01**: RAII `HttpClient`, `CurlGlobal`, and `CurlHeaderList` wrap `libcurl` lifecycle
- [x] **HTTP-02**: Executes HTTP `GET` and `POST` requests with configurable timeout and captures status code + transport errors
- [x] **HTTP-03**: Supports HTTP `POST` with JSON payload and automatic `Content-Type: application/json` header

### Load Execution & Timing
- [x] **EXEC-01**: `RequestResult` records status code, latency (`std::chrono`), success flag, and error message
- [x] **EXEC-02**: Sequential and concurrent execution runs `N` requests across `C` worker threads using `std::atomic` work claiming and thread-safe result collection

### Metrics & Reporting
- [x] **METRIC-01**: `Metrics` engine computes total, successful, failed, min, max, avg, P50, P95, P99 (nearest-rank), throughput, and error rate
- [x] **METRIC-02**: Handles edge cases cleanly (empty dataset, single-element dataset, mixed transport/HTTP errors)
- [x] **REPORT-01**: `Reporter` prints the multi-tone green gecko lizard ASCII banner, visual latency bars, and status code breakdown

### Quality & Testing
- [x] **TEST-01**: Automated `metrics_tests` executable verifies latency, percentile, throughput, error-rate math, and CLI parsing
- [x] **TEST-02**: Live integration verification against a local threaded HTTP server (`GET` 200 and `POST` 201)
