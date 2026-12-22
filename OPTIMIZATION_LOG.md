# BlueBird Optimization Log

## Repository, environment, and safety constraints

- Repository: `LueWasHere/BlueBird`
- Working clone: `/home/lue/Desktop/bluebird_optimizations/BlueBird`
- Target branch: `optimize` (never push to `dev`, `master`, `main`, Codex, or any other ref)
- Baseline commit: `016100b12acb8d151999c4ae9d9f7fc454a0cd7a`
- Push command when publishing: `git push origin HEAD:refs/heads/optimize`
- The clone has a repository-local `.git/hooks/pre-push` safeguard that rejects pushes to every ref other than `refs/heads/optimize`.
- Commit identity: `Adam Duncan <82827429+LueWasHere@users.noreply.github.com>` (`LueWasHere`), with no agent co-author trailers.
- No force pushes, PRs, merges, ruleset changes (ruleset `30206691`), or edits to the read-only reference repository `/home/lue/Desktop/bb_imma_deving_oml/BlueBird/benchmarks`.
- Historical benchmark files are left untouched. New measurements are stored under `benchmarks/optimization/`.

### Environment

- Linux x86-64 (Ubuntu 26.04.1 LTS)
- Intel Core i7-12700H, 16 GB RAM, benchmark CPU affinity `4`
- GCC 15.2.0, GNU Make 4.4.1, Python 3.14.4
- `perf` is unavailable (`perf_event_paranoid=4`); profiling used `gprof` and targeted timing/instrumentation.

### Measurement protocol

Correctness is checked with `make test` (bytecode conformance in compiler and VM modes, unit tests, strict source/error tests, and phase-2 tests) and `make sanitize` (ASan + UBSan). Performance is measured on a clean release build:

```sh
make clean && make -j8 CFLAGS="-O3 -DNDEBUG"
python3 tools/benchmark_suite.py --languages bluebird,bbvm --rounds 5 --warmups 2 \
  --memory-runs 1 --skip-steady --cpu 4 --bluebird-cflags "-O3 -DNDEBUG" \
  --output-prefix benchmarks/optimization/<name>-linux-x86_64
```

The benchmark suite was not modified and workloads were not changed.

## Baseline

- Commit: `016100b12acb8d151999c4ae9d9f7fc454a0cd7a`
- Fresh release correctness: `make test` passed (128 output checks, 150 expected errors, 0 known failures; bytecode conformance 9 valid / 376 malformed vectors / 37 execution cases / 30 heap cases; phase-2 passed).
- Fresh release benchmark artifacts:
  - `benchmarks/optimization/baseline-linux-x86_64.json`
  - `benchmarks/optimization/baseline-linux-x86_64.md`
  - `benchmarks/optimization/baseline-linux-x86_64_summary.csv` and per-workload CSV files
- Representative baseline medians (BlueBird source / BBVM, ms): startup 0.430 / 0.376; int_arith 500000 530.15 / 522.43; float_arith 200000 281.97 / 280.06; rec_fib 26 223.09 / 216.67; sieve 5000 189.28 / 185.56; array_ops 800 306.27 / 303.45; matmul 48 164.59 / 162.97; call_overhead 500000 377.24 / 370.23; gc_pressure 300000 462.50 / 457.04; slot_pressure 100000 452.48 / 495.45 (noisy).

## Optimization 1: Verified-instruction cache and constant cache

- Goal: remove per-executed-instruction bytecode decoding from the VM dispatch loop.
- Observation: the dispatch loop re-read each instruction's opcode, mode byte, layout characters, and operands with `read_le`, used `strchr` for operand classes, re-parsed binding/source modes every execution, and decoded constant-pool scalars on every read. Profiling showed `read_le`, `bb_constrain`, and related decode paths executed hundreds of thousands of times on short benchmarks.
- Changes:
  - `src/bytecode/verify.c`, `src/bytecode/internal.h`: during verification, store a `DecodedIns` array per function containing resolved fields, source operands/modes, binding link/mode, and branch targets as instruction indices. Handlers store the resolved target instruction index.
  - `src/vm/slots.c`, `src/vm/slots.h`: track the instruction index (`ip`) in `Frame` and execute decoded instructions directly. Branch, handler, and constructor-resume paths use instruction indices. Verified operand evaluation order and bindings are preserved.
  - `src/vm/scalar.c`, `src/bytecode/internal.h`, `src/bytecode/image.c`: predecode constant-pool scalars once at image load and return cached values from `bb_constant`; free instruction arrays in `bb_free`.
- Correctness:
  - `make test`: passed (128 output checks, 150 expected errors, 0 failures; conformance compiler and VM modes passed; unit tests and phase-2 passed).
  - `make sanitize`: passed under ASan + UBSan (phase-2 skipped the same one sanitizer-incompatible case as expected).
- Benchmark artifacts:
  - `benchmarks/optimization/decode-linux-x86_64.json`
  - `benchmarks/optimization/decode-linux-x86_64.md`
  - `benchmarks/optimization/decode-linux-x86_64_summary.csv` and per-workload CSV files
- Results versus fresh baseline:
  - Startup unchanged within noise (BlueBird 0.430 -> 0.430 ms; BBVM 0.376 -> 0.378 ms).
  - Across all 60 non-startup cells: median wall-time reduction 32.9%, mean 29.9%, range 1.2% to 46.0% (geometric-mean speedup 43.8%).
  - Examples (BlueBird source / BBVM median ms, baseline -> optimized):
    - int_arith 500000: 530.15 -> 343.21 / 522.43 -> 366.62 (~35% / ~30% faster)
    - float_arith 200000: 281.97 -> 172.53 / 280.06 -> 175.83 (~39% / ~37% faster)
    - rec_fib 26: 223.09 -> 147.22 / 216.67 -> 149.00 (~34% / ~31% faster)
    - array_ops 800: 306.27 -> 209.48 / 303.45 -> 227.03 (~32% / ~25% faster)
    - matmul 48: 164.59 -> 114.77 / 162.97 -> 113.31 (~30% / ~30% faster)
    - nested_loops 600: 281.55 -> 170.82 / 281.77 -> 178.73 (~39% / ~37% faster)
    - slot_pressure 100000: 452.48 -> 259.06 / 495.45 -> 267.73 (~43% / ~46% faster)
    - sieve 5000: 189.28 -> 187.06 / 185.56 -> 182.97 (~1% faster; dominated by collection/GC work, targeted next)
  - Peak RSS effects were small: median +2 KB, min -132 KB, max +188 KB.
- Rejected/not-taken alternatives: caching only opcode/layout pointers per PC was considered, but would still require scanning layouts, extracting modes, and resolving branch targets each execution. Caching the full decoded form gives larger gains with modest metadata memory and keeps verification as the single validation point.
