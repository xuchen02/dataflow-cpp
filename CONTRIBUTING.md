# Contributing

DataFlow is an individual portfolio project. This guide documents the workflow it follows,
which mirrors a professional team process.

## Workflow

1. Every change starts from a GitHub issue assigned to a milestone.
2. Create a branch from `main`: `feature/…`, `fix/…`, `refactor/…`, `test/…`, `docs/…`, `perf/…` or `ci/…`.
3. Commit using [Conventional Commits](https://www.conventionalcommits.org/), e.g. `feat(csv): parse quoted fields`.
4. Open a pull request using the template; link the issue with `Closes #<n>`.
5. CI must pass on every platform. The PR is self-reviewed before squash-merging into `main`.

## Code standards

- C++20. RAII for every resource; `std::unique_ptr` by default; no owning raw pointers and no `new`/`delete` in project code.
- Warnings are errors on every compiler. Code is formatted with `.clang-format`.
- Shared state is protected by a mutex or is atomic, and concurrent code comes with a stress test that runs under ThreadSanitizer.
- New behavior comes with tests; bug fixes come with a test reproducing the bug.
- Performance claims come with a benchmark.
- Third-party code only with a compatible license, pinned to a version.
