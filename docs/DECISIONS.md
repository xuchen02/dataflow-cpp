# DataFlow — Architecture Decision Records

Status: **Accepted** (approved with the requirements and architecture on 2026-12-18) unless noted.

## ADR-001 C++20 with the standard library first

- **Context:** the project brief asks for modern C++20 that builds on Windows and Linux.
- **Decision:** C++20 on MSVC, GCC and Clang. The standard library is used wherever it covers the need (`std::variant`, `std::jthread`, `std::stop_token`, `std::format`, `<charconv>`). `std::expected` is C++23, so a small `Result<T>` with the same shape takes its place and can be swapped later.
- **Alternatives:** C++23 (`std::expected`, `std::print`), but the brief asks for C++20; Boost, which is a large dependency for what the standard library already offers.
- **Consequences:** a little code that C++23 would provide, written and tested here.

## ADR-002 Reader, workers and an ordered writer connected by bounded queues

- **Context:** inputs can be far larger than memory, and output must be deterministic so it can be tested and compared.
- **Decision:** one reader thread cuts the input into chunks, N workers parse, filter and transform them, and one writer restores input order with a reorder buffer (unless `--unordered`). Both queues are bounded, which gives back-pressure and bounded memory.
- **Alternatives:** one thread pool running every stage as separate tasks (more scheduling overhead, harder to bound memory); `std::execution` parallel algorithms (they need the whole input in memory).
- **Consequences:** a slow stage throttles the others instead of filling memory. The single reader and writer can become the bottleneck at high thread counts; the benchmarks will show where.

## ADR-003 Own CSV parser and expression language; libraries for JSON, CLI, tests and benchmarks

- **Context:** a portfolio should spend its effort where the engineering is interesting, and use solid libraries elsewhere.
- **Decision:** write the RFC 4180 CSV parser (including chunk splitting across quoted newlines), the expression language, the queue and the thread pool. Use nlohmann/json (MIT), CLI11 (BSD-3-Clause), GoogleTest (BSD-3-Clause) and Google Benchmark (Apache-2.0), fetched by CMake at pinned versions.
- **Alternatives:** a CSV library such as fast-cpp-csv-parser (it would hide the most interesting part); simdjson for JSON (faster, but harder to use for flattening objects, and JSON speed is not the focus).
- **Consequences:** CSV and expression parsing need thorough tests, including malformed input.

## ADR-004 Per-record errors are values; configuration and I/O errors are exceptions

- **Context:** a bad row is expected and frequent, so it must be cheap to handle; a missing file or an invalid filter must stop the run clearly.
- **Decision:** parsing, conversion and evaluation return `Result<T>` with `{ line, column, message }`. Configuration and I/O problems throw at the boundary and map to documented exit codes. An exception in a worker is captured as `std::exception_ptr`, stops the pipeline and is rethrown on the main thread.
- **Alternatives:** exceptions everywhere (expensive on the per-record path, and easy to lose across threads); error codes everywhere (verbose for configuration errors that always end the run).
- **Consequences:** two error styles with a clear rule for which one applies.

## ADR-005 An own typed expression language instead of an embedded scripting language

- **Context:** filters and derived fields need expressions such as `status == 'error' && latency_ms > 200`.
- **Decision:** a small language with a recursive-descent parser, type checking against the input schema before any data is read, and a tree-walking evaluator.
- **Alternatives:** embedding Lua or a JavaScript engine (much more power than needed, a large dependency, and errors found only while processing data).
- **Consequences:** the language stays deliberately small; new operators need parser, checker and evaluator changes with tests.
