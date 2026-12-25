# DataFlow

[![CI](https://github.com/xuchen02/dataflow-cpp/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/xuchen02/dataflow-cpp/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

A modern C++20 data processing engine: read CSV or JSON Lines, filter and transform records with a
small expression language, and write the result, spread over a pool of threads with bounded memory
and processing statistics at the end.

> **Status:** project setup (milestone M1). Nothing is implemented yet; the plan is below.

```bash
# The goal for v1 (not implemented yet):
dataflow run --input events.csv \
  --filter "status == 'error' && latency_ms > 200" \
  --select timestamp,service,latency_ms \
  --output slow-errors.jsonl --threads 8
```

## What it will show

- **Modern C++:** RAII, smart pointers, `std::variant`, `std::jthread` and `std::stop_token`, standard library first.
- **Concurrency done carefully:** a reader, a pool of workers and an ordered writer connected by bounded queues (mutexes and condition variables), with clean shutdown on errors and Ctrl+C, checked by ThreadSanitizer.
- **Own parsers:** an RFC 4180 CSV parser that splits large files into chunks across threads, and a typed expression language with a recursive-descent parser.
- **Portability:** Windows (MSVC) and Linux (GCC, Clang) in CI, warnings as errors, sanitizers and clang-tidy.
- **Measured performance:** Google Benchmark results, including thread scaling, reported as measured.

## Documentation

| Document | Content |
|----------|---------|
| [Requirements](docs/REQUIREMENTS.md) | What DataFlow does and the quality bar it must meet |
| [Architecture](docs/ARCHITECTURE.md) | Threads, queues, components, error handling, build |
| [Data model](docs/DATA_MODEL.md) | Value types, schema, and which type each input text becomes |
| [Formats](docs/FORMATS.md) | How CSV is read and written, and which input is an error |
| [Expressions](docs/EXPRESSIONS.md) | The filter and derive language: syntax, types, `null`, checking, errors |
| [Decisions](docs/DECISIONS.md) | Architecture Decision Records |
| [Backlog](docs/BACKLOG.md) | Milestones and issues |

## Building

Requirements: CMake 3.28 or newer, Ninja, and a C++20 compiler: Visual Studio 2022 or newer (MSVC)
on Windows, GCC 13+ or Clang 18+ on Linux. Each compiler has a Debug and a Release preset.

CI builds and tests both presets on every pull request with Visual Studio 2026 (MSVC 19.52) on
Windows Server 2025, and GCC 13.3 and Clang 18.1 on Ubuntu 24.04.

```bash
# Linux
cmake --preset gcc-debug            # or clang-debug, gcc-release, clang-release
cmake --build --preset gcc-debug
ctest --preset gcc-debug            # run the tests
./build/gcc-debug/bin/dataflow --version
```

```powershell
# Windows, from a "Developer PowerShell" for Visual Studio (it puts cl and Ninja on the PATH)
cmake --preset msvc-debug           # or msvc-release
cmake --build --preset msvc-debug
ctest --preset msvc-debug           # run the tests
.\build\msvc-debug\bin\dataflow.exe --version
```

Warnings are errors on every compiler. While experimenting locally you can turn that off for one
build with `cmake --preset <name> --compile-no-warning-as-error`; CI always keeps it on.

The first configure downloads GoogleTest (pinned version, checked against a SHA-256 hash). To build
without tests, add `-DDATAFLOW_BUILD_TESTS=OFF`.

## Project layout

```text
include/dataflow/   public headers of the library
src/                the dataflow library
apps/dataflow/      the command-line program
tests/              GoogleTest unit tests and command-line smoke tests
cmake/              shared compiler settings and pinned third-party dependencies
docs/               requirements, architecture, decisions, backlog
```

## License

[MIT](LICENSE)
