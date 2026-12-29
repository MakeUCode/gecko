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
- [x] **Phase 8: Terminal Reporting** — `reporter.hpp` / `reporter.cpp` with multi-tone green gecko lizard ASCII banner
- [x] **Phase 9: POST Support** — HTTP POST with JSON payload (`--body`) and custom headers (`--header`)
- [x] **Phase 10: Quality & Release** — Unit tests, integration verification, `README.md`, `LICENSE`

## Progress

| Phase | Status | Notes |
|-------|--------|-------|
| 0. Repository Preparation | Complete | Skeleton & CMake ready |
| 1. Entry Point | Complete | `gecko.exe` built and ran |
| 2. CLI Parsing | Complete | Verified `--help`, `--version`, `run`, and invalid args |
| 3. Configuration | Complete | `gecko::Config` supports GET/POST, body, headers |
| 4. First HTTP GET Request | Complete | `http_client.hpp/.cpp`, RAII `CurlGlobal` & `HttpClient` |
| 5. Request Timing & Sequential Execution | Complete | `std::chrono::steady_clock` + `LoadTestOutput` |
| 6. Metrics Engine | Complete | `metrics.hpp/.cpp` + `tests/metrics_tests.cpp` |
| 7. Multithreading & Concurrency | Complete | `std::thread`, `std::atomic<int>`, `std::mutex` |
| 8. Terminal Reporting | Complete | Multi-tone ANSI green gecko lizard + latency bars |
| 9. POST Support | Complete | `--method POST`, `--body`, `--header` (`CurlHeaderList` RAII) |
| 10. Quality & Release | Complete | Unit & integration tests, `README.md`, `LICENSE` |
