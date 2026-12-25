# Changelog

All notable changes to this project are documented in this file.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project
uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added
- Repository setup: license, contributing guide, security policy, issue and pull request templates, formatting rules.
- Requirements, architecture, decision records and backlog.
- CMake build with presets for MSVC, GCC and Clang (Debug and Release), warnings as errors, a `dataflow` library and a `dataflow` command-line program with `--help` and `--version`.
- GoogleTest 1.18.0 (pinned, SHA-256 checked) with CTest test presets, first unit tests and command-line smoke tests.
- GitHub Actions CI: Debug and Release builds and tests on Windows (MSVC), Linux GCC and Linux Clang for every pull request and push to `main`.
- Data model: `Value` (null, bool, int, double, string), `Schema` with forced column types, `Record`, `Chunk`, and `Result<T>` for per-record errors.
- Type inference and forced-type conversion with documented rules (docs/DATA_MODEL.md).
- Strict RFC 4180 CSV reader and writer: quoted fields with delimiters, quotes and line breaks, LF and CRLF, configurable delimiter, UTF-8 BOM removal, errors with line and column, and recovery at the next line (docs/FORMATS.md).
- Chunk reader: reads input in blocks and cuts it into chunks on record boundaries, following the CSV reader's own state machine so that quoted line breaks and malformed records never shift a cut; bounded by a maximum chunk size.
- Expression language syntax: lexer and recursive-descent parser for comparisons, `&&`, `||`, `!`, arithmetic, `contains` and `starts_with`, with errors that point at the column, a caret display, and limits on nesting and length against hostile input (docs/EXPRESSIONS.md).
- Expression type checking and evaluation: `CompiledExpression` resolves fields and checks operator types against the schema before any data is read (unknown fields with a "did you mean" suggestion), then evaluates per record without allocating. Defined semantics for `null` (three-valued logic; a filter keeps only `true`), short-circuit `&&`/`||`, exact int/double comparison, `/` always giving a double, and per-record errors for division by zero, integer overflow and non-finite results.
