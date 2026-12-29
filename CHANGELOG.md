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
- Heavily optimized the compiler and VM (Optimizations 8–12): compact 16-byte
  `FastIns` lowering with superinstructions and computed-goto dispatch,
  basic-block escape analysis (SRA), compact 16-byte `Scalar` slots, unboxed
  `int64`/`float64` primitive lists, a non-moving segregated 32 KiB slab +
  mark-bitmap GC, and a minimal zero-dependency Linux x86-64 JIT with loop
  preheader specialization, register-passed pure `int64` calls, W^X executable
  pages, `BBVM_NO_JIT=1` runtime opt-out, and `-DBB_NO_JIT` portable fallback
  (150.46× all-30 / 209.82× large-15 E2E speedup over the Dec 22 baseline).

The [optimization history](benchmarks/optimization/history.md) records earlier
performance measurements and their build settings.
