# Changelog

## Unreleased

- The compiler reuses repeated constants and diagnoses excessive register
  usage during compilation.
- HTTP connections support incremental framing and more specific error
  responses. TLS streams can resume reads after a receive timeout.
- The command-line tools report development build identifiers with
  `--version`.

The [optimization history](benchmarks/optimization/history.md) records earlier
performance measurements and their build settings.
