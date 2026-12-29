# Gecko

[![npm version](https://img.shields.io/npm/v/gecko-mecko?logo=npm&logoColor=white&color=cb3837&label=gecko-mecko)](https://www.npmjs.com/package/gecko-mecko)
[![GitHub release](https://img.shields.io/github/v/release/MakeUCode/gecko?logo=github&color=2e7d32)](https://github.com/MakeUCode/gecko/releases/tag/v0.1.0)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

```text
    ▄▄▄▄
   ▀▀▀▀▀▀▀▄                    ▄▄▄▄▄▄▄
       ▀▀▀▀▄      ▄▄▄▄▄▄▄    ▄▀▀▀▀▀▀▀▀▀▄
         ▀▀▀▀▄▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▄
         ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀       G E C K O   v0.1.0
          ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▄▄▄     Measure what happens when your API gets busy.
          ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
            ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
           ▄▀▀▀   ▀▀▀▀▀▀▀   ▀▀▀
         ▀▀▀▀▀              ▀▀▀▀
         ▀▀▀▀                ▀▀▀
```

**Gecko** is a lightweight, multithreaded C++20 command-line HTTP load-testing utility designed to measure latency distributions, throughput, status code breakdowns, and error rates against HTTP APIs.

---

## Features

- **HTTP `GET` & `POST` Support:** Send concurrent `GET` requests or `POST` requests with JSON payloads (`--body`) and custom headers (`--header`).
- **Multithreaded Worker Pool:** Uses `std::thread`, lock-free `std::atomic` request claiming, and per-worker `libcurl` easy handles (`CURL*`) with RAII cleanup.
- **High-Precision Latency Metrics:** Measures per-request latency with `std::chrono::steady_clock` and calculates Min, Avg, Max, P50 (Median), P95, and P99 using the deterministic nearest-rank percentile method.
- **Visual Terminal Report:** Displays a multi-tone ANSI green gecko banner, visual latency distribution bars, throughput (`req/s`), and categorized failures (transport errors vs. HTTP `>= 400`).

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
gecko auto http://localhost:3000/api/health

# Run 1,000 GET requests with 20 concurrent workers
gecko run --url http://localhost:8000/api/users --requests 1000 --concurrency 20 --timeout 10

# Run 200 POST requests with a JSON body and custom Authorization header
gecko run \
  --url http://localhost:8000/api/orders \
  --method POST \
  --body '{"item":"gecko","qty":1}' \
  --header "Authorization: Bearer secret-token" \
  --requests 200 \
  --concurrency 10
```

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

## Responsible Load Testing

Use Gecko **only** on applications, APIs, and servers that you own or have explicit written authorization to test. Load testing generates concentrated network and CPU load on both the client machine and target service.
