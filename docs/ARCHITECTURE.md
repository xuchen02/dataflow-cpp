# DataFlow — Architecture

## Overview

```mermaid
flowchart LR
    In[(CSV / JSON Lines)] --> R[Reader thread<br/>splits input into chunks]
    R -->|bounded queue| W1[Worker 1]
    R -->|bounded queue| W2[Worker 2]
    R -->|bounded queue| WN[Worker N]
    W1 & W2 & WN -->|results by sequence number| O[Writer thread<br/>reorders, formats, writes]
    O --> Out[(CSV / JSON Lines)]
    W1 & W2 & WN -.-> S[Statistics<br/>atomics + per-stage timers]
```

- **One reader** reads the file in large blocks and cuts them into chunks at record boundaries. A CSV quoted field may contain a newline, so the cut must follow quote state.
- **N workers** take chunks from a bounded queue. For each chunk they parse records, apply the filter, apply the transforms and format the output text.
- **One writer** receives finished chunks, puts them back in input order with a small reorder buffer (unless `--unordered`), and writes them.
- **Back-pressure:** both queues are bounded. A slow writer blocks the workers, and busy workers block the reader, so memory stays bounded (NFR-5).

## Components (one CMake library, a CLI on top)

| Component | Responsibility | Key types |
|-----------|----------------|-----------|
| `core` | Value model and records | `Value` (`std::variant` of null, bool, int64, double, string), `Schema` (name → index), `Record`, `Chunk` |
| `io` | Reading blocks, splitting chunks, CSV and JSON Lines parsing and writing | `ChunkReader`, `CsvReader`, `JsonLinesReader`, `CsvWriter`, `JsonLinesWriter` |
| `expr` | Expression language: lexer, recursive-descent parser, type checking against the schema, evaluation | `tokenize`, `parse_expression`, `Expression` (AST), `CompiledExpression`, `TypeSet` |
| `transform` | Select, drop, rename, derive, cast | `TransformStep`, `TransformPlan` |
| `concurrency` | Bounded blocking queue, thread pool, cancellation | `BoundedQueue<T>`, `ThreadPool`, `std::jthread`, `std::stop_token` |
| `pipeline` | Wires reader, workers and writer; applies the error policy; collects statistics | `Pipeline`, `PipelineConfig`, `ErrorPolicy`, `Statistics` |
| `cli` | Argument parsing, commands `run`, `generate`, `--help`, exit codes, Ctrl+C handling | `main.cpp`, `Commands` |

Dependencies point downward: `cli → pipeline → (io, expr, transform, concurrency) → core`. The
library has no dependency on the command line, so it can be tested and benchmarked directly.

## Splitting the input into chunks

`ChunkReader` reads the input in blocks (1 MiB by default) and cuts it into chunks of about the
target size (1 MiB), each ending on a record boundary, so that workers can parse chunks
independently.

The simple way to find a boundary is to count quotes and cut at a line break after an even count.
That fails on malformed input: a stray quote in `ab"c` flips the count, and every later cut in the
file is then wrong. So the chunk reader runs **the same state machine as `CsvReader`**, including
the reader's recovery (after a malformed record it resumes at the next line break), and a cut is
always exactly where the reader would start a record. The tests check the resulting property
directly: for every block size from 1 byte up, reading chunk by chunk gives the same records and
errors, with the same lines and columns, as reading the whole text at once.

Memory stays bounded (NFR-5): if no boundary appears within the maximum chunk size (64 MiB by
default), usually because a quote is never closed, reading stops with an error instead of
buffering the rest of the file.

## Concurrency design

- `BoundedQueue<T>`: a `std::deque` with one `std::mutex` and two `std::condition_variable`s (not full, not empty). `push` and `pop` wait with a `std::stop_token`, so cancellation wakes every waiting thread. `close()` lets consumers drain what is left and then stop.
- `ThreadPool`: owns its `std::jthread`s (RAII: joined on destruction, also during an exception).
- **Shutdown is a tested path:** normal end, the first error under `--on-error fail`, Ctrl+C, and an exception in a worker must all stop every thread, with no deadlock and no lost chunk. These cases have their own stress tests, run under ThreadSanitizer.
- Statistics use `std::atomic` counters. Per-thread timings are merged at the end, so the hot path takes no lock.

## Error handling

- **Per-record problems** (a malformed field, a type mismatch, division by zero) are values, not exceptions: `Result<T>` holding either the value or an `Error { line, column, message }`. They're frequent and expected, so they must be cheap.
- **Configuration and I/O problems** (a bad expression, an unreadable file, a disk full) throw at the boundary and end the run with a clear message and a documented exit code.
- A worker's exception is captured and handed to the main thread (`std::exception_ptr`), which stops the pipeline and rethrows.

## Build, quality and portability

- CMake 3.28+ with presets: `windows-msvc`, `linux-gcc`, `linux-clang`, plus `asan`, `tsan` and `coverage` variants.
- Warnings as errors: `/W4 /WX /permissive-` (MSVC), `-Wall -Wextra -Wpedantic -Wconversion -Werror` (GCC, Clang).
- CI matrix on GitHub Actions: Windows MSVC, Ubuntu GCC, Ubuntu Clang; ASan + UBSan and TSan jobs; clang-tidy; coverage with gcovr; benchmarks reported (not gated: shared runners are too noisy for a pass/fail threshold).
- No platform-specific code outside `io` (file reading) and `cli` (Ctrl+C), each with a small Windows and POSIX implementation.

## Third-party dependencies (fetched by CMake at pinned versions)

| Library | Use | License |
|---------|-----|---------|
| GoogleTest 1.18.0 | Unit and integration tests | BSD-3-Clause |
| Google Benchmark | Benchmarks | Apache-2.0 |
| nlohmann/json | JSON Lines parsing and writing | MIT |
| CLI11 | Command-line parsing | BSD-3-Clause |

Everything else (CSV parser, expression language, queue, thread pool) is written in the project,
because those are the parts worth showing.

## Decisions

The main choices and their alternatives are recorded in [DECISIONS.md](DECISIONS.md) (ADR-001 to ADR-005).

## Compiling an expression

An expression goes through three stages, each with its own data structure:

1. **Syntax tree** (`parse_expression`): `unique_ptr` nodes that mirror the grammar, with the
   source span of every node and operator.
2. **Compiled form** (`CompiledExpression::compile`): one `std::vector` of nodes, children before
   parents, linked by index. Field names are resolved to column indices and each node gets the
   set of types it may produce (`TypeSet`, a 5-bit mask), from one operator table that the
   evaluator uses too. Unknown fields and impossible operator types fail here, before reading data.
3. **Evaluation** (`evaluate`, `matches`): a walk over the compiled nodes for one record. The
   intermediate values hold strings as `std::string_view` into the literal or the field, which is
   possible because no operator creates a string, so a filter allocates nothing per record. The
   compiled expression is immutable, so all worker threads share one instance without locking.
