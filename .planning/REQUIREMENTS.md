# Requirements: Gecko

**Defined:** 2026-12-29
**Core Value:** Send controlled HTTP traffic to a target API and accurately report how the API behaves under load.

## v0.1 Requirements

### Build & Entry Point
- [x] **BUILD-01**: CMake configures and builds a C++20 `gecko` executable

### CLI & Configuration
- [ ] **CLI-01**: `gecko --help` (`-h`) and `gecko --version` (`-v`) print usage/version and exit 0
- [ ] **CLI-02**: `gecko run --url <URL> [--requests <N>] [--concurrency <N>] [--timeout <S>]` validates inputs and exits non-zero on invalid args
- [ ] **CFG-01**: `gecko::Config` stores `url`, `requests`, `concurrency`, and `timeout_seconds` with safe defaults

### HTTP Client
- [ ] **HTTP-01**: RAII `HttpClient` wraps `libcurl` easy handle lifecycle and global init/cleanup
- [ ] **HTTP-02**: Executes HTTP GET requests with configurable timeout and captures status code + transport errors

### Load Execution & Timing
- [ ] **EXEC-01**: `RequestResult` records status code, latency (`std::chrono`), success flag, and error message
- [ ] **EXEC-02**: Sequential execution runs `N` requests and measures total elapsed wall-clock time
- [ ] **EXEC-03**: Concurrent execution runs `N` requests across `C` worker threads using `std::atomic` work claiming and thread-safe result collection

### Metrics & Reporting
- [ ] **METRIC-01**: `Metrics` engine computes total, successful, failed, min, max, avg, P50, P95, P99 (nearest-rank), throughput, and error rate
- [ ] **METRIC-02**: Handles edge cases cleanly (empty dataset, single-element dataset, all-failed requests)
- [ ] **REPORT-01**: `Reporter` prints a readable summary report to the terminal

### Quality & Testing
- [ ] **TEST-01**: Automated `metrics_tests` executable verifies latency, percentile, throughput, and error-rate math
- [ ] **TEST-02**: Integration verification against a local HTTP server confirms request count, concurrency, timeouts, and error handling

## v0.2 Requirements (Post-GET Milestone)

- **HTTP-03**: Support HTTP POST with JSON payload and `Content-Type: application/json` header

## Out of Scope

| Feature | Reason |
|---------|--------|
| PUT / DELETE / custom auth | Deferred beyond v0.1 MVP |
| CSV / JSON export | Terminal output is sufficient for v0.1 |
| Web UI / Dashboard / DB | Keep Gecko a lightweight CLI utility |
| Stealth / DoS bypass | Authorized developer testing tool only |

## Traceability

| Requirement | Phase | Status |
|-------------|-------|--------|
| BUILD-01 | Phase 0–1 | Complete |
| CLI-01, CLI-02, CFG-01 | Phase 2–3 | In Progress |
| HTTP-01, HTTP-02 | Phase 4 | Pending |
| EXEC-01, EXEC-02 | Phase 5 | Pending |
| METRIC-01, METRIC-02, TEST-01 | Phase 6 | Pending |
| EXEC-03 | Phase 7 | Pending |
| REPORT-01 | Phase 8 | Pending |
| HTTP-03 | Phase 9 | Pending (v0.2) |
| TEST-02 | Phase 10 | Pending |

---
*Requirements defined: 2026-12-29*
*Last updated: 2026-12-29 after /gsd-new-project initialization*
