# Contributing to Gecko

Thank you for your interest in contributing to **Gecko**! Please take a moment to review these guidelines before opening an issue or pull request.

## Code of Conduct

By participating in this project, you agree to abide by our [Code of Conduct](CODE_OF_CONDUCT.md).

## Responsible Testing Scope

Gecko is a developer utility for benchmarking and load-testing services you own or have explicit authorization to test. Do not submit features intended for evasion, protection bypassing, or denial-of-service attacks.

## Development Setup

### Prerequisites

- **CMake** 3.20+
- **C++20 compiler** (MSVC, GCC, or Clang)
- **Node.js** 18+ (only needed if working on the `gecko-mecko` npm wrapper)

### Build & Run Tests

```bash
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build -C Debug --output-on-failure
```

Verify the CLI runs cleanly:

```bash
./build/Debug/gecko --help
```

## Coding Standards

- Target **standard C++20** (`CMAKE_CXX_EXTENSIONS OFF`).
- Use **RAII** for all resource ownership (such as `libcurl` handles and header lists).
- Avoid `using namespace std;` in headers.
- Keep components cleanly separated:
  - `cli` — argument parsing & validation
  - `http_client` — `libcurl` transport wrapper
  - `load_test` — worker execution & timing
  - `metrics` — pure calculation logic (tested independently of networking)
  - `reporter` — terminal formatting & display
- Add or update unit tests in `tests/` for any bug fix or new feature.

## Submitting a Pull Request

1. Fork the repository and create a branch from `main` (e.g., `feat/put-support` or `fix/timeout-edge-case`).
2. Keep changes focused and well-scoped.
3. Ensure `cmake --build build` and `ctest --test-dir build --output-on-failure` pass with no errors.
4. Open a pull request describing **what** changed, **why**, and how you tested it.
