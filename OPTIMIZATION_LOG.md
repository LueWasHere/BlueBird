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

## Optimization 2: Scalar store and constraint fast paths

- Goal: reduce per-instruction helper overhead in the dispatch loop.
- Observation: the optimized profile showed millions of calls to `bb_subclass`, `bb_constrain`, `bb_copy`, and `bb_store` even for plain same-type scalar assignments. Every `MOV`/store paid for `bb_subclass` checks and a `bb_copy` call although primitive/non-instance values are never cloned, and branch instructions constrained already-boolean values.
- Changes:
  - `src/vm/scalar.c`: check `!type`, exact type, and error-base cases before `bb_subclass`, and only attempt `bb_subclass` when both types are in the instance namespace.
  - `src/vm/slots.h`, `src/vm/slots.c`, `src/vm/members.c`: add an inline `bb_store_fast` path for the common case where the destination is not boxed, the value is not an instance/error type, no type conversion is needed, and the binding is not immutable. All conversion, cloning, boxing, equality/error, and immutable-binding cases still go through canonical `bb_store`.
  - `src/vm/objects.c`: only call `bb_copy` for values with type >= 256 (the only possible instance/error namespace); values below 256 are never cloned by `bb_copy`.
  - `src/vm/slots.c`: skip `bb_constrain` for conditional branches whose operand is already boolean.
- Correctness:
  - `make test`: passed (128 output checks, 150 expected errors, 0 failures; bytecode conformance compile and VM modes, unit tests, phase-2 passed).
  - `make sanitize`: passed under ASan + UBSan (expected sanitizer-only phase-2 skip).
  - Validated bit-for-byte store semantics for boxing, aliases, immutable bindings, typed conversions, instances, and errors through the canonical slow path; full conformance suite passes.
- Rejected experiment: inlining the `bb_read` unbox loop directly into `source()` / the dispatch loop was benchmarked and consistently regressed several workloads (e.g. int_arith 500000 331 -> 426 ms, call_overhead 245 -> 299 ms, array_ops 195 -> 244 ms in A/B tests). Keeping the existing out-of-line `bb_read` call produced much better generated code, so that experiment was reverted and is not part of the committed change.
- Benchmark artifacts:
  - `benchmarks/optimization/faststore-linux-x86_64.json`
  - `benchmarks/optimization/faststore-linux-x86_64.md`
  - `benchmarks/optimization/faststore-linux-x86_64_summary.csv` and per-workload CSV files
- Results:
  - Versus Optimization 1 (`decode`): all 60 non-startup cells improved, median 17.3% faster, mean 17.2%, range 1.6% to 28.8% faster; geometric-mean speedup 21.1%.
  - Versus baseline: median 44.8% faster, mean 41.8%, range 3.0% to 56.9%; geometric-mean speedup 74.1% across all 60 timed cells.
  - Representative medians (BlueBird source / BBVM, ms; decode -> faststore):
    - int_arith 500000: 343.21 -> 283.57 / 366.62 -> 287.11 (~17% / ~22% faster)
    - float_arith 200000: 172.53 -> 143.36 / 175.83 -> 146.34 (~17% / ~17% faster)
    - rec_fib 26: 147.22 -> 121.58 / 149.00 -> 124.87 (~17% / ~16% faster)
    - array_ops 800: 209.48 -> 171.71 / 227.03 -> 171.53 (~18% / ~24% faster)
    - call_overhead 500000: 272.08 -> 214.30 / 281.90 -> 215.70 (~21% / ~24% faster)
    - gc_pressure 300000: 307.08 -> 250.19 / 312.84 -> 256.99 (~19% / ~18% faster)
    - nested_loops 600: 170.82 -> 141.29 / 178.73 -> 141.83 (~17% / ~21% faster)
    - slot_pressure 100000: 259.06 -> 207.91 / 267.73 -> 213.30 (~20% / ~20% faster)
    - sieve 5000: 187.06 -> 175.72 / 182.97 -> 180.02 (~6% / ~2% faster; collection copying still dominates)
  - Peak RSS versus decode: median 0 KB, range -160 to +156 KB. Startup remains noise-level (0.413 / 0.354 ms in this run).
