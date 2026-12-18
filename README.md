# DataFlow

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
| [Decisions](docs/DECISIONS.md) | Architecture Decision Records |
| [Backlog](docs/BACKLOG.md) | Milestones and issues |

## Building

Build instructions come with the CMake skeleton (issue #2). Planned toolchains: Visual Studio 2022
(MSVC) with CMake and Ninja on Windows; GCC or Clang with CMake on Linux.

## License

[MIT](LICENSE)
