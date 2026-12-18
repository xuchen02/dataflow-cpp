# DataFlow — Milestones and Issue Backlog

Each item becomes a GitHub issue in its milestone, developed on its own branch and merged by pull request.

## M1 — Project setup
1. Repository files: README, LICENSE (MIT), .gitignore, .editorconfig, .clang-format, CONTRIBUTING, SECURITY, CHANGELOG, issue and PR templates
2. CMake skeleton with presets (MSVC, GCC, Clang), warnings as errors, library + CLI + test targets
3. GoogleTest via FetchContent, first tests
4. GitHub Actions: build and test on Windows MSVC, Ubuntu GCC, Ubuntu Clang

## M2 — Core and CSV
5. Value model, Schema and Record, with type inference
6. RFC 4180 CSV parser and writer
7. Chunk reader that splits at record boundaries (quotes and newlines across block edges)

## M3 — Expressions, transforms and JSON
8. Expression lexer and recursive-descent parser with error positions
9. Type checking and evaluation against a schema
10. Transform steps: select, drop, rename, derive, cast
11. JSON Lines reading (flattening) and writing

## M4 — Concurrency
12. BoundedQueue with stop_token and close semantics
13. ThreadPool on std::jthread
14. Parallel pipeline: reader, workers, ordered writer, back-pressure

## M5 — Errors, statistics and CLI
15. Error policies (skip with limit, fail) and exception propagation from workers
16. Statistics: counters, per-stage timing, `--stats-json`
17. CLI: `run` and `generate` commands, Ctrl+C cancellation, exit codes

## M6 — Quality
18. Sanitizer jobs in CI: ASan + UBSan, TSan, with concurrency stress tests
19. clang-tidy in CI
20. Coverage report in CI
21. End-to-end tests of the CLI on generated data

## M7 — Performance
22. Google Benchmark suite: parsing, filtering, pipeline, thread scaling
23. Profiling and optimization pass, with before/after numbers

## M8 — Documentation and release
24. README with architecture, usage and benchmark results; LEARNING.md
25. Release v1.0.0 with Windows and Linux binaries
