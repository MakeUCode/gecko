# Gecko

[![npm version](https://img.shields.io/npm/v/gecko-mecko?logo=npm&logoColor=white&color=cb3837&label=gecko-mecko)](https://www.npmjs.com/package/gecko-mecko)
[![GitHub release](https://img.shields.io/github/v/release/MakeUCode/gecko?logo=github&color=2e7d32)](https://github.com/MakeUCode/gecko/releases/tag/v0.1.0)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

![Gecko CLI preview](docs/gecko-preview.png)

**Gecko** is a lightweight, multithreaded C++20 command-line HTTP load-testing utility designed to measure latency distributions, throughput, status code breakdowns, and error rates against HTTP APIs.

---

## Features

- **HTTP `GET` & `POST` Support:** Send concurrent `GET` requests or `POST` requests with JSON payloads (`--body`) and custom headers (`--header`).
- **Multithreaded Worker Pool:** Uses `std::thread`, lock-free `std::atomic` request claiming, and per-worker `libcurl` easy handles (`CURL*`) with RAII cleanup.
- **High-Precision Latency Metrics:** Measures per-request latency with `std::chrono::steady_clock` and calculates Min, Avg, Max, P50 (Median), P95, and P99 using the deterministic nearest-rank percentile method.
- **Visual Terminal Report:** Displays a multi-tone ANSI green gecko banner, visual latency distribution bars, throughput (`req/s`), and categorized failures (transport errors vs. HTTP `>= 400`). Output is plain text when redirected or when `NO_COLOR` is set.

---

## Build Instructions

Requires **CMake 3.20+** and a **C++20 compiler** (MSVC, GCC, or Clang). If a system `libcurl` is not installed, CMake automatically fetches and builds a minimal HTTP-only `libcurl` via `FetchContent`.

```bash
cmake -S . -B build
cmake --build build --parallel
```

Run the automated test suite:

```bash
ctest --test-dir build -C Debug --output-on-failure
```

---

## Usage

```bash
# Show help and options
gecko --help

# Show version
gecko --version

# Auto mode: auto-detect running local dev server (or pass URL), preflight check,
# send 1,000 requests at 20 concurrency, and print a PASS/FAIL health verdict
gecko auto
gecko auto /api/health
gecko auto http://localhost:3000/api/health

# Run 1,000 GET requests with 20 concurrent workers
gecko run --url http://localhost:8000/api/users --requests 1000 --concurrency 20 --timeout 10

# Run for a fixed duration (30 seconds) with 10 concurrent workers
gecko run --url http://localhost:8000/api/users --duration 30s --concurrency 10 --timeout 5

# Same, using the short flag and minute units (2 minutes)
gecko run --url http://localhost:8000/api/users -D 2m -c 10 -t 5

# Run 200 POST requests with a JSON body and custom Authorization header
gecko run \
  --url http://localhost:8000/api/orders \
  --method POST \
  --body '{"item":"gecko","qty":1}' \
  --header "Authorization: Bearer secret-token" \
  --requests 200 \
  --concurrency 10

# Follow HTTP/HTTPS redirects (max 10 hops) and measure full-chain latency
gecko run --url http://localhost:3000/api/download --requests 10 --concurrency 2 --follow-redirects
```

Live progress samples the latest completed request latency on each refresh and
shows active requests when the terminal is wide enough. Narrow terminals use a
compact progress line. Pass `--quiet` (`-q`) to hide live progress without
suppressing the final report.

> **Redirect semantics:** Redirect following (`--follow-redirects` / `-L`) is **off by default** so `3xx` endpoints can be measured directly. When enabled, Gecko follows HTTP/HTTPS redirects up to 10 hops, includes the full redirect chain in request latency, preserves `POST` on `307`/`308` while switching `POST` to `GET` on `301`/`302`/`303`, and strips sensitive `Authorization` / `Proxy-Authorization` / `Cookie` headers on cross-origin redirects.

## Global / npm Installation

Install globally from source using npm (requires a CMake build first during local development, or a published GitHub Release once tagged):

```bash
npm install -g .
```

Or once `v0.1.0` is published on npm:

```bash
npm install -g gecko-mecko
# or run without installing globally:
npx -p gecko-mecko gecko auto http://localhost:3000
```

---

## CI, Quality Checks & Deep Review

- **CI ([ci.yml](.github/workflows/ci.yml)):** Builds `Debug` and `Release`, runs `ctest`, and smoke-tests `gecko` on `ubuntu-latest`, `macos-latest`, and `windows-latest`.
- **Quality & Security ([quality.yml](.github/workflows/quality.yml)):** Enforces `.clang-format`, Node.js syntax checks, YAML/`actionlint` validation, advisory `cppcheck`/`clang-tidy`, `gitleaks` secret scanning, and CodeQL analysis.
- **Deep Review ([review.yml](.github/workflows/review.yml)):** Deterministic static-analysis review running on PR creation (`opened`, `reopened`, `ready_for_review`) or manual `workflow_dispatch` (with an optional `pr_number` input). Emits workflow annotations, inline PR comments, and a Job Summary without external AI API dependencies.

Run local formatting and syntax checks:

```bash
clang-format --dry-run --Werror include/gecko/*.hpp src/*.cpp tests/*.cpp
node --check bin/gecko.js
node --check scripts/install_binary.js
```

## Releases

Releases are automated from version tags (`vX.Y.Z`) matching `CMakeLists.txt` and `package.json`:

1. Update the version in `CMakeLists.txt` (`project(gecko VERSION X.Y.Z ...)`) and `package.json` (`"version": "X.Y.Z"`).
2. Merge to `main`, then tag and push:
   ```bash
   git tag vX.Y.Z
   git push origin vX.Y.Z
   ```
3. [release.yml](.github/workflows/release.yml) validates the version alignment, runs `ctest`, builds release binaries for Linux, macOS, and Windows with `SHA256SUMS.txt`, and publishes the GitHub Release; [github-package.yml](.github/workflows/github-package.yml) publishes `@makeucode/gecko-mecko` to GitHub Packages.

## Architecture

```text
CLI Parser (cli) ─▶ Config (config) ─▶ Load Test Controller (load_test)
                                                │
                                                ▼
Reporter (reporter) ◀─ Metrics (metrics) ◀─ HTTP Client (http_client)
                                                │
                                                ▼
                                         RequestResult (request_result)
```

---

## Measurement Notes & Limitations

- **Timing & Percentiles:** Each request's latency is timed around `curl_easy_perform()` using `std::chrono::steady_clock` (`src/http_client.cpp`). All `RequestResult` entries for the run are kept in memory, and `P50`, `P95`, and `P99` are computed with deterministic nearest-rank percentiles (`ceil((p / 100.0) * N)`) over the sorted latencies (`src/metrics.cpp`). Throughput (`req/s`) divides total completed requests by the worker pool's total wall-clock duration.
- **Execution Model:** Each run spawns `min(concurrency, requests)` worker threads, and each worker owns a single synchronous `libcurl` easy handle (`CURL*`) with RAII cleanup (`src/load_test.cpp`). Workers claim request indices via lock-free `std::atomic::fetch_add` in a closed loop, so `--concurrency` caps active in-flight synchronous requests rather than enforcing a fixed arrival rate. Response bodies are discarded as they arrive (`discard_response_body`). When `--duration` / `-D` is set, the run spawns `max(1, concurrency)` workers that keep sending requests until a `std::chrono::steady_clock` deadline, and requests already in flight when the deadline is reached are not cut off: they complete normally within the per-request `--timeout`.
- **Live Progress Sampling:** When rendered on a TTY, the live progress line refreshes every 80 ms from atomic `completed_requests` and `error_requests` counters without adding a lock on worker threads. In `--duration` mode it reports elapsed time against the target duration (plus remaining time) instead of completed/total requests.
- **Error Classification:** Both transport errors (such as timeouts or connection failures) and HTTP responses with status `>= 400` count toward total failed requests and error rate.
- **Host & OS Bounds:** Single-machine loopback runs share client and server CPU as well as OS ephemeral TCP ports (`TIME_WAIT`). Prefer `127.0.0.1` over `localhost` on Windows to avoid IPv6 (`::1`) fallback delays (`gecko auto` probes `127.0.0.1`). Passing local loopback tests does not establish production readiness under real network, TLS, or database contention.
- **Current CLI Scope:** Two run modes are implemented (`src/cli.cpp`, `src/load_test.cpp`): a fixed request count via `--requests` / `-n` (default: 1, or 1,000 for `auto`), and a fixed duration via `--duration` / `-D` as a positive integer with an `s` or `m` unit (e.g. `30s`, `2m`). The two are mutually exclusive: passing both `--requests` and `--duration` is rejected at argument parsing.

---

## Responsible Load Testing

Use Gecko **only** on applications, APIs, and servers that you own or have explicit written authorization to test. Load testing generates concentrated network and CPU load on both the client machine and target service.
