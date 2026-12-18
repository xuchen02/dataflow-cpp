# DataFlow — Requirements

## Purpose

DataFlow is a command-line data processing engine and C++20 library. It reads event records from
CSV or JSON Lines files, filters and transforms them, and writes the result. Work is spread over a
pool of threads, and the run ends with processing statistics. It is a portfolio project focused on
modern C++, correct concurrency, error handling and measurable performance.

Typical use:

```bash
dataflow run --input events.csv \
  --filter "status == 'error' && latency_ms > 200" \
  --select timestamp,service,latency_ms \
  --derive "latency_s = latency_ms / 1000" \
  --output slow-errors.jsonl --threads 8
```

## Users and scenarios

- **An engineer investigating logs** filters millions of exported events down to the interesting ones, without loading them into a database.
- **A data pipeline** converts a CSV export into JSON Lines (or back) with renamed, derived and dropped columns.
- **A reviewer of this portfolio** runs the benchmarks and reads how throughput scales with threads.

## Functional requirements

| ID | Requirement |
|----|-------------|
| FR-1 | Read CSV following RFC 4180: header row, quoted fields, escaped quotes, embedded commas and newlines, configurable delimiter. |
| FR-2 | Read JSON Lines (one JSON object per line). Nested objects are flattened to dotted names (`user.id`); arrays are kept as JSON text. |
| FR-3 | Infer field types (null, boolean, integer, floating point, string) per value; an optional schema can force a column's type. |
| FR-4 | **Filter** records with an expression language: comparisons (`== != < <= > >=`), `&& || !`, parentheses, string, number, boolean and `null` literals, `contains`, `starts_with`. Invalid expressions are rejected before any data is read, with the position of the error. |
| FR-5 | **Transform** records: select and reorder columns, drop and rename columns, derive new fields with arithmetic (`+ - * /`) over fields and literals, cast types. |
| FR-6 | Write CSV or JSON Lines, to a file or standard output. The output format does not depend on the input format. |
| FR-7 | **Parallel processing:** records are processed in chunks by a configurable number of worker threads through a bounded task queue. Output order matches input order by default; `--unordered` trades order for throughput. |
| FR-8 | **Error handling:** a record that fails to parse, convert or evaluate is reported with file, line and reason. Policy: `skip` (default, with a limit on reported errors), or `fail` (stop at the first one). I/O errors always stop the run with a clear message and a non-zero exit code. |
| FR-9 | **Statistics** at the end (and as JSON with `--stats-json`): records read, filtered out, transformed, written and failed; bytes read; time per stage; throughput in records/s and MB/s; worker count. |
| FR-10 | **Cancellation:** Ctrl+C stops the workers cleanly, flushes what was already processed and reports partial statistics. |
| FR-11 | **Benchmarks** for parsing, filtering, the whole pipeline and scaling from 1 to N threads, on generated data of a chosen size. |
| FR-12 | A data generator (`dataflow generate`) creates reproducible test files of a given size and seed. |

## Non-functional requirements

| ID | Requirement |
|----|-------------|
| NFR-1 | **C++20**, standard library first. Third-party code only with a compatible license, fetched by CMake at a pinned version. |
| NFR-2 | **Builds and passes all tests on Windows (MSVC) and Linux (GCC and Clang)** in CI. |
| NFR-3 | **Memory safety:** RAII for every resource, no raw `new`/`delete` in project code, smart pointers where ownership is shared or transferred. Clean under AddressSanitizer and UndefinedBehaviorSanitizer. |
| NFR-4 | **Thread safety:** shared state is protected by mutexes and condition variables or atomics; clean under ThreadSanitizer. No data races, no deadlocks on shutdown or error. |
| NFR-5 | **Bounded memory:** memory use depends on chunk size, queue capacity and thread count, not on input size. A 10 GB input must not need 10 GB of RAM. |
| NFR-6 | **Warnings as errors** at a high warning level on every compiler; clang-tidy in CI. |
| NFR-7 | **Tests:** GoogleTest unit tests for every component, end-to-end tests of the command line, and concurrency stress tests. Coverage measured in CI. |
| NFR-8 | **Performance target** (to be measured, not assumed): a single thread filters at least 1 million simple CSV records per second on a GitHub-hosted runner, and throughput grows with threads until I/O bound. The benchmarks report the real numbers. |
| NFR-9 | **Usability:** `--help` for every command, clear error messages, documented exit codes. |

## Out of scope for v1

- Databases, network sources, Kafka or other message brokers.
- Joins between files, group-by aggregation and windowing (candidate for v2).
- A graphical interface.
- Formats other than CSV and JSON Lines (Parquet, Avro).
