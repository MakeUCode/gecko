# Gecko

> *Measure what happens when your API gets busy.*

[![npm version](https://img.shields.io/npm/v/gecko-mecko?logo=npm&logoColor=white&color=cb3837&label=gecko-mecko)](https://www.npmjs.com/package/gecko-mecko)
[![GitHub release](https://img.shields.io/github/v/release/MakeUCode/gecko?logo=github&color=2e7d32)](https://github.com/MakeUCode/gecko/releases/latest)
[![CI](https://github.com/MakeUCode/gecko/actions/workflows/ci.yml/badge.svg)](https://github.com/MakeUCode/gecko/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

**Gecko** is a lightweight, multithreaded **C++20** command-line HTTP load-testing utility designed to measure latency distributions, throughput, status code breakdowns, redirect behavior, and error rates against HTTP APIs without heavy runtime dependencies.

---

## Quick Start

Install via npm (automatically fetches the matching prebuilt native binary on first run):

```bash
npm install -g gecko-mecko
gecko auto
```

Or run once without installing globally:

```bash
npx -p gecko-mecko gecko auto http://localhost:3000
```

Prebuilt binaries for **Linux (x64)**, **macOS (arm64)**, and **Windows (x64)** with `SHA256SUMS.txt` are also attached to every [GitHub Release](https://github.com/MakeUCode/gecko/releases/latest).

---

## Demo & Terminal Preview

[![Watch Gecko v0.2.0 Demo on YouTube](docs/gecko-demo-thumbnail.png)](https://youtu.be/9Qk9EeIC788)

*Click above to watch the terminal walkthrough on YouTube (`gecko auto` & `--follow-redirects` in action).*

### Sample Terminal Output

![Gecko CLI preview](docs/gecko-preview.png)

---

## Features

- **Zero-Config Local Benchmarking (`gecko auto`):** Probes common local dev ports (`3000`, `5173`, `8000`, `8080`, `5000`, `4200`), runs a preflight check with connection/timeout hints, fires 1,000 requests at 20 concurrency, and prints a PASS/FAIL health verdict.
- **Request-Count or Fixed-Duration Runs:** Test either a fixed request count (`--requests` / `-n`) or sustained traffic over a time window (`--duration` / `-D`, e.g. `30s`, `2m`).
- **HTTP `GET` & `POST` Support:** Send concurrent `GET` requests or `POST` requests with payloads (`--body` / `-d`) and custom headers (`--header` / `-H`).
- **Opt-In Redirect Following (`--follow-redirects` / `-L`):** Measure raw `3xx` endpoints by default, or follow HTTP/HTTPS redirect chains (up to 10 hops) with redirect count and final URL reporting.
- **Multithreaded Worker Pool:** Uses `std::thread`, lock-free `std::atomic` request claiming, and per-worker `libcurl` easy handles (`CURL*`) with RAII cleanup.
- **High-Precision Latency Metrics:** Measures per-request latency with `std::chrono::steady_clock` and calculates Min, Avg, Max, P50 (Median), P95, and P99 via deterministic nearest-rank percentiles.
- **Clean TTY & Redirected Output:** Shows a responsive live TTY progress bar with active in-flight counts and a rolling latency sparkline (with compact narrow-terminal fallback and `--quiet` / `-q` suppression), and switches cleanly to plain text when piped or when `NO_COLOR` is set.

---

## Usage

### Common Examples

```bash
# Show help and options
gecko --help

# Show version
gecko --version

# Auto mode: detect local dev server (or pass URL / /path), preflight check,
# send 1,000 requests at 20 concurrency, and print a PASS/FAIL health verdict
gecko auto
gecko auto /api/health
gecko auto http://localhost:3000/api/health

# Run 1,000 GET requests with 20 concurrent workers
gecko run --url http://localhost:8000/api/users --requests 1000 --concurrency 20 --timeout 10

# Run for a fixed duration (30 seconds) with 10 concurrent workers
gecko run --url http://localhost:8000/api/users --duration 30s --concurrency 10 --timeout 5

# Same, using short flags and minute units (2 minutes)
gecko run -u http://localhost:8000/api/users -D 2m -c 10 -t 5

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

### CLI Options

| Flag | Short | Description | Default |
|---|---|---|---|
| `--url <URL>` | `-u` | Target HTTP/HTTPS URL (required for `run`) | — |
| `--requests <N>` | `-n` | Total requests to send (mutually exclusive with `--duration`) | `1` (`1000` for `auto`) |
| `--duration <TIME>` | `-D` | Fixed run duration in `s` or `m`, e.g. `30s`, `2m` | — |
| `--concurrency <N>` | `-c` | Maximum in-flight worker threads | `1` (`20` for `auto`) |
| `--timeout <SECONDS>` | `-t` | Per-request timeout in seconds | `10` (`5` for `auto`) |
| `--method <GET\|POST>` | `-X` | HTTP method | `GET` (`POST` if `--body` set) |
| `--body <DATA>` | `-d` | Request body payload (auto-adds `Content-Type: application/json` unless overridden) | empty |
| `--header <Key:Value>` | `-H` | Custom HTTP header (repeatable) | none |
| `--follow-redirects` | `-L` | Follow HTTP/HTTPS redirects up to 10 hops | off |
| `--quiet` | `-q` | Suppress live progress while keeping the final report | off |

Live progress samples the latest completed request latency on each refresh and shows active requests when the terminal is wide enough. Narrow terminals use a compact progress line. Pass `--quiet` (`-q`) to hide live progress without suppressing the final report.

> **Redirect semantics:** Redirect following (`--follow-redirects` / `-L`) is **off by default** so `3xx` endpoints can be measured directly. When enabled, Gecko follows HTTP/HTTPS redirects up to 10 hops, includes the full redirect chain in request latency, preserves `POST` on `307`/`308` while switching `POST` to `GET` on `301`/`302`/`303`, and strips sensitive `Authorization` / `Proxy-Authorization` / `Cookie` headers on cross-origin redirects.

---

## Build from Source

Requires **CMake 3.20+** and a **C++20 compiler** (MSVC, GCC, or Clang). If system `libcurl` is not installed, CMake automatically fetches and builds a minimal HTTP-only `libcurl` via `FetchContent`.

```bash
cmake -S . -B build
cmake --build build --parallel
```

Run the automated unit and loopback HTTP integration tests:

```bash
ctest --test-dir build -C Debug --output-on-failure
```

To install globally from your local source checkout via npm (after building `build/Release/gecko` or `build/Debug/gecko`):

```bash
npm install -g .
```

---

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

## CI, Quality & Releases

- **CI ([ci.yml](.github/workflows/ci.yml)):** Builds `Debug` and `Release`, runs `ctest`, and smoke-tests `gecko` on `ubuntu-latest`, `macos-latest`, and `windows-latest`.
- **Quality & Security ([quality.yml](.github/workflows/quality.yml)):** Enforces `.clang-format`, Node.js syntax checks, YAML/`actionlint` validation, advisory `cppcheck`/`clang-tidy`, `gitleaks` secret scanning, and CodeQL analysis.
- **Deep Review ([review.yml](.github/workflows/review.yml) & [review-publish.yml](.github/workflows/review-publish.yml)):** Deterministic static-analysis review running on PR events and `workflow_dispatch`, publishing summaries and inline comments (including fork PRs via `workflow_run`) with zero external AI API dependency.

Run local formatting and syntax checks before opening a PR:

```bash
clang-format --dry-run --Werror include/gecko/*.hpp src/*.cpp tests/*.cpp
node --check bin/gecko.js
node --check scripts/install_binary.js
```

### Automated Releases

Releases trigger from version tags (`vX.Y.Z`) matching `CMakeLists.txt` and `package.json`:

1. Update the version in `CMakeLists.txt` (`project(gecko VERSION X.Y.Z ...)`) and `package.json` (`"version": "X.Y.Z"`).
2. Merge to `main`, then tag and push (`git tag vX.Y.Z && git push origin vX.Y.Z`).
3. [release.yml](.github/workflows/release.yml) verifies alignment, runs `ctest`, builds Linux/macOS/Windows archives with `SHA256SUMS.txt`, and publishes the GitHub Release; [github-package.yml](.github/workflows/github-package.yml) publishes `@makeucode/gecko-mecko` to GitHub Packages.

---

## Contributing & Security

Contributions are welcome! Please read [CONTRIBUTING.md](CONTRIBUTING.md) and our [Code of Conduct](CODE_OF_CONDUCT.md) before opening a pull request. To report a security issue responsibly, see [SECURITY.md](SECURITY.md).

## Responsible Load Testing

Use Gecko **only** on applications, APIs, and servers that you own or have explicit written authorization to test. Load testing generates concentrated network and CPU load on both the client machine and target service.

## License

Licensed under the [MIT License](LICENSE).
