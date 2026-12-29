# Gecko

## What This Is

Gecko is a lightweight, multithreaded C++20 command-line HTTP load-testing utility ("Measure what happens when your API gets busy."). It lets developers send controlled HTTP traffic to an API and measure latency distributions (min, max, avg, P50, P95, P99), throughput, HTTP status codes, and error rates directly in the terminal.

## Core Value

Send controlled HTTP traffic to a target API and accurately report how the API behaves under load, with a small, understandable, modular C++20 codebase.

## Requirements

### Validated

- ✓ **BUILD-01**: Project builds as a C++20 executable (`gecko`) via CMake — Phase 0–1

### Active

- [ ] **CLI-01**: Support `gecko --help` / `-h` and `gecko --version` / `-v`
- [ ] **CLI-02**: Parse and validate `gecko run --url <URL> [--requests <N>] [--concurrency <N>] [--timeout <SECONDS>]`
- [ ] **HTTP-01**: Send HTTP GET requests via `libcurl` with RAII handle management and configurable timeouts
- [ ] **HTTP-02**: Capture status codes, per-request monotonic latency (`std::chrono`), and transport errors
- [ ] **EXEC-01**: Execute configurable total requests sequentially, then concurrently across worker threads (`std::thread`, `std::atomic`, `std::mutex`)
- [ ] **METRIC-01**: Compute total/success/failed counts, min/max/avg latency, P50/P95/P99 (nearest-rank), throughput (req/s), and error rate
- [ ] **REPORT-01**: Format and print a clean terminal performance report
- [ ] **HTTP-03**: Support HTTP POST requests with JSON body and `Content-Type` header (post-GET milestone)
- [ ] **TEST-01**: Automated unit tests for metrics and CLI, plus integration verification against a local HTTP server

### Out of Scope

- PUT / DELETE / custom arbitrary headers / authentication systems — deferred past v0.1 to keep scope focused
- CSV / JSON export, web dashboards, GUI, distributed load testing — not needed for a lightweight developer CLI
- Stealth, evasion, or DoS/protection-bypass features — Gecko is strictly an authorized developer testing utility

## Context

- Language & standard: C++20 (`CMAKE_CXX_STANDARD 20`, `CMAKE_CXX_EXTENSIONS OFF`)
- HTTP client library: `libcurl` (global init before worker threads, independent easy handle per worker)
- Build system: CMake 3.20+ (Visual Studio / MSBuild on Windows)
- Architecture: Linear pipeline `cli -> config -> load_test -> http_client -> request_result -> metrics -> reporter`

## Constraints

- **Tech stack**: C++20 + C++ Standard Library + `libcurl` + CMake — no heavy frameworks or speculative dependencies
- **Simplicity**: Avoid premature abstractions, unnecessary interfaces, or bloated utility files
- **Scope order**: Implement and verify HTTP GET end-to-end before adding POST support

## Key Decisions

| Decision | Rationale | Outcome |
|----------|-----------|---------|
| Manual CLI parser (`std::string_view` + `std::stoi`) | Avoid third-party CLI dependency for 4 flags | — Pending |
| `libcurl` for HTTP/TLS | Avoid reimplementing HTTP/TLS; focus on concurrency & metrics | — Pending |
| Nearest-rank percentile method | Simple, deterministic, easy to test | — Pending |
| Fixed worker threads + `std::atomic` counter | Simpler and safer than a generic thread pool for v0.1 | — Pending |

---
*Last updated: 2026-12-29 after /gsd-new-project initialization*
