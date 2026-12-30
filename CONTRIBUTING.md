# Contributing to Gecko

Thank you for your interest in contributing to **Gecko**! Please review these guidelines before opening an issue or pull request.

## Code of Conduct

By participating in this project, you agree to abide by our [Code of Conduct](CODE_OF_CONDUCT.md).

## Responsible Testing Scope

Gecko is a developer utility for benchmarking and load-testing services you own or have explicit authorization to test. Do not submit features intended for evasion, protection bypassing, or denial-of-service attacks.

## Development Setup

### Prerequisites

- **CMake** 3.20+
- **C++20 compiler** (MSVC, GCC, or Clang)
- **Node.js** 18+ (for the `gecko-mecko` npm wrapper and review scripts)
- **Quality tools (optional locally, enforced in CI):** `clang-format`, `cppcheck`, `clang-tidy`, `actionlint`

### Build & Run Tests

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build -C Debug --output-on-failure
```

Verify the CLI runs cleanly:

```bash
./build/Debug/gecko --help
```

### Local Quality Checks

Before opening a PR, validate formatting and Node.js wrapper syntax:

```bash
clang-format --dry-run --Werror include/gecko/*.hpp src/*.cpp tests/*.cpp
node --check bin/gecko.js
node --check scripts/install_binary.js
```

## Branch, Commit & PR Conventions

- Branch from `main` using descriptive names: `feat/<topic>`, `fix/<topic>`, `chore/<topic>`, `docs/<topic>`.
- Keep commits focused and descriptive (e.g., `fix: prevent non-TTY ANSI leakage`).
- Reference related issues (`Refs #<id>` or `Closes #<id>` when ready to close).
- Ensure changes under `src/` are accompanied by unit tests in `tests/` when applicable.

## Coding Standards

- Target **standard C++20** (`CMAKE_CXX_EXTENSIONS OFF`) and adhere to `.clang-format`.
- Use **RAII** for all resource ownership (such as `libcurl` handles, header lists, and console state).
- Never put `using namespace std;` in shared headers; include `#pragma once` in every `.hpp`.
- Keep components cleanly separated:
  - `cli` — argument parsing & validation
  - `http_client` — `libcurl` transport wrapper
  - `load_test` — worker execution & timing
  - `metrics` — pure calculation logic (tested independently of networking)
  - `reporter` — terminal formatting & display

## Automated CI & Review Process

Every pull request targeting `main` runs:

1. **CI (`ci.yml`):** Debug & Release builds, CTest, and CLI smoke checks across Linux, macOS, and Windows.
2. **Quality & Security (`quality.yml`):** Strict `clang-format`, Node.js syntax check, YAML & `actionlint` validation, advisory `cppcheck`/`clang-tidy`, `gitleaks` secret detection, and CodeQL analysis.
3. **Deep Review (`review.yml`):** Runs automatically when a PR is opened, reopened, or marked ready for review (or when manually dispatched by a maintainer). It posts workflow annotations, inline diff comments (up to 50 changed files), and a Job Summary using deterministic static checks.
4. **Maintainer Approval:** All merges to `main` require at least 1 approving review from a code owner (`.github/CODEOWNERS`) and passing required status checks.
