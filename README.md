# Gecko

```text
              _
            .'o'.
           /  _  \        gecko v0.1.0
       ,--/  ( )  \--,    Measure what happens when your API gets busy.
      /  / \     / \  \
     (__/   \   /   \__)
             | |
            /   \
           /  _  \
       ,--/  / \  \--,
      /  /__/   \__\  \
     (__/           \__)
             | |
             \ \
              \ '._
               '---'
```

Gecko is a lightweight, multithreaded C++20 command-line HTTP load-testing utility.

## Build

Requires CMake 3.20+ and a C++20 compiler. `CMakeLists.txt` uses a system `libcurl` if available, or fetches and builds `libcurl` automatically via CMake `FetchContent`.

```bash
cmake -S . -B build
cmake --build build
```

Run unit tests:

```bash
ctest --test-dir build --output-on-failure
```

## Usage

```bash
gecko --help
gecko --version
gecko run --url http://localhost:8000/api/users --requests 1000 --concurrency 20 --timeout 10
```

## Metrics Reported

- **Throughput:** Completed requests per second (`total_requests / total_duration`).
- **Latency:** Min, Avg, Max, P50, P95, and P99 in milliseconds using the nearest-rank percentile method.
- **Reliability:** Successful vs. failed requests (split into transport errors and HTTP `>= 400` responses) and error rate percentage.

## Responsible Testing

Use Gecko **only** against systems you own or have explicit authorization to test. High request counts and concurrency consume local CPU, sockets, and target server resources.
