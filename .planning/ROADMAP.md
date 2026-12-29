# Roadmap: Gecko

## Overview

Incremental build of Gecko from a minimal C++20 CMake executable to a tested, multithreaded HTTP load-testing CLI.

## Phases

- [x] **Phase 0: Repository Preparation** — Directory skeleton, `.gitignore`, CMake setup
- [x] **Phase 1: Entry Point** — Minimal `main.cpp` compiling and running as C++20
- [x] **Phase 2: CLI Parsing** — `cli.hpp` / `cli.cpp` for `--help`, `--version`, `run` flags & validation
- [x] **Phase 3: Configuration** — `config.hpp` (`gecko::Config`) wired into `main.cpp`
- [x] **Phase 4: First HTTP GET Request** — `libcurl` integration, RAII `HttpClient`, `RequestResult`, timeouts
- [x] **Phase 5: Request Timing & Sequential Execution** — `std::chrono` timing, `load_test`, `std::vector<RequestResult>`
- [x] **Phase 6: Metrics Engine** — `metrics.hpp` / `metrics.cpp` + `tests/metrics_tests.cpp`
- [x] **Phase 7: Multithreading & Concurrency** — `std::thread` workers, `std::atomic` counter, `std::mutex` result collection
- [x] **Phase 8: Terminal Reporting** — `reporter.hpp` / `reporter.cpp` with Gecko ASCII art banner
- [ ] **Phase 9: POST Support (v0.2)** — HTTP POST with JSON payload and `Content-Type` header
- [ ] **Phase 10: Quality & Release** — Build/test verification by user, integration test against local HTTP server

## Progress

| Phase | Status | Notes |
|-------|--------|-------|
| 0. Repository Preparation | Complete | Skeleton & CMake ready |
| 1. Entry Point | Complete | `gecko.exe` built and ran |
| 2. CLI Parsing | Complete | Verified `--help`, `--version`, `run`, and invalid args |
| 3. Configuration | Complete | `gecko::Config` wired into `main.cpp` |
| 4. First HTTP GET Request | Code Written | `http_client.hpp/.cpp`, `CMakeLists.txt` FetchContent fallback |
| 5. Request Timing & Sequential Execution | Code Written | `std::chrono::steady_clock` + `LoadTestOutput` |
| 6. Metrics Engine | Code Written | `metrics.hpp/.cpp` + `tests/metrics_tests.cpp` |
| 7. Multithreading & Concurrency | Code Written | `std::thread`, `std::atomic<int>`, `std::mutex` |
| 8. Terminal Reporting | Code Written | `reporter.hpp/.cpp` + ASCII banner |
| 9. POST Support | Pending | Post-GET milestone |
| 10. Quality & Release | In Progress | `README.md`, `LICENSE` added; awaiting build & test run |
