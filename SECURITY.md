# Security Policy

## Supported versions

DataFlow is in early development. Only the latest commit on `main` receives fixes.

## Reporting a vulnerability

Please **do not open a public issue** for security problems. Use GitHub's
[private vulnerability reporting](../../security/advisories/new) for this repository instead.
Include the input that triggers the problem and the command line. You can expect an initial
response within 7 days.

## Security practices in this project

- Input files are untrusted: parsers must never read out of bounds, whatever the input. AddressSanitizer and UndefinedBehaviorSanitizer run in CI.
- Memory use is bounded by configuration, not by input size.
- Third-party libraries are pinned to reviewed versions with known licenses.
