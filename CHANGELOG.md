# Changelog

## Unreleased

- The compiler reuses repeated constants and diagnoses excessive register
  usage during compilation.
- HTTP connections support incremental framing and more specific error
  responses. TLS streams can resume reads after a receive timeout.
- The command-line tools report development build identifiers with
  `--version`.
- Added the `bbpkg` package manager for reproducible dependency installation
  (`bbpkg.toml`, `bbpkg.lock`, deterministic `.bbpkg` ZIP archives, SHA-256
  verification, and HTTP/HTTPS fetching) and `--module-root` source resolution
  in `bluebird`.

The [optimization history](benchmarks/optimization/history.md) records earlier
performance measurements and their build settings.
