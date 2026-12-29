# BlueBird Optimization Log

- Baseline commit: `016100b12acb8d151999c4ae9d9f7fc454a0cd7a`
- Historical benchmark files are left untouched. New measurements are stored under `benchmarks/optimization/`.

Run current tests with `make test-selfhosted` for the BlueBird suite or
`make test` for all suites. The historical counts below refer to retired
test harnesses. All paths are relative to the repository root.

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

## Optimization 3: Copy-on-write collection ownership and slot fast paths

- Goal: stop deep-copying LIST/DICT values on every mutation and every slot store, and remove redundant slot reads/stores in the compiler output.
- Observation: baseline `bb_collection` (list/dict op results) always deep-copied its input, so `append`-style loops were O(n^2) in copying; every slot store of a collection value copied it again even when the slot held the only reference. Profiling showed `bb_copy`/`bb_collection` dominating sieve, insertion_sort and array workloads. Separately, the compiler emitted temp-copy slot reads for INDEX/BINARY operands and routed every collection update through the generic store path.
- Changes (7 files):
  - `src/vm/slots.h`, `src/vm/objects.c`, `src/vm/slots.c`, `src/vm/members.c`: add an exact-after-GC reference count `HeapObject.refs` for LIST/DICT. `bb_retain` increments; `bb_slot_set` increments on store (with a self-assignment guard so COW fast-path results stored back to the same slot do not double-count); GC resets `refs` to 0 and recomputes it by marking globals, frames and pending/container items, so between GCs `refs` is an upper bound on the true reference count and `refs == 1` soundly implies exclusive ownership. `bb_collection` mutates in place when `refs == 1` (list append grows geometrically, `cap = length < 4 ? 4 : length * 2`, capped by `MAX_MEMORY / sizeof(Scalar)`; dict in-place update requires `x.object->count >= 2 && x.length <= x.object->count - 2`), otherwise it copies as before. `bb_ref` boxes a slot 1:1 without changing the count (the direct reference moves from slot to box); overwriting a boxed slot can only overcount, which the next GC recomputes. Dict keys are always STRING (type 15, enforced by `position()`), so unretained key stores are safe. Shared (global) bindings are gated to the copy path via `!shared`; op 0x13 LINK_GLOBAL boxes the entry local and the global holds the BOX.
  - `src/ast/node.h`, `src/compiler/portable.c`: compiler `pure()` analysis; INDEX/BINARY with a non-global READ left operand and pure right operand read the slot directly (no temp copy); `update_collection` emits direct 0x73/0x74 ops for bindings that are neither `addressed` nor `shared`.
  - `src/semantic/resolve.c`: mark bindings `addressed` when ADDRESS_OF is used on them, REF is used (both sides), or they receive a call result (`call_value`) — conservative compiler-level gating; the VM `refs == 1` check remains the actual safety gate.
- Correctness model (audited, no holes found):
  - `refs` is exact after each GC and only incremented between GCs, so it is an upper bound on the true count; `refs == 1` therefore soundly implies exclusive ownership for in-place mutation.
  - All persistent LIST/DICT writes go through `bb_slot_set` (via `assign`/`bb_store_fast`/`bb_store`/direct, including `move` op 0x11); no undercounting path exists.
  - Function-call semantics: `push()` shares LIST/DICT args into the callee frame but `bb_slot_set` increments refs, so the callee sees refs >= 2 and its mutations copy — the caller is unaffected (verified empirically with probes and `tests/programs/insertion_sort.bb`, whose second output is the ORIGINAL unsorted list).
  - `bb_copy`/`clone` only deep-copy instances (type >= 256); LIST/DICT values are shared shallowly everywhere, with `bb_retain` added in `clone` for shared fields.
  - The `item.type < 16` fast-path guard excludes LIST/DICT items from in-place mutation — a conservative performance tradeoff, not a correctness issue.
  - Baseline semantics confirmed: baseline `bb_collection` always copies on mutation, so the in-place fast paths are observationally equivalent when `refs == 1`.
- Correctness validation:
  - New regression test `tests/programs/cow_ownership.bb` (27 print statements, 27 `# out:` expectations) covering: exclusive in-place list append/set, exclusive dict update, aliased list/dict forcing copy, ref-box write-through vs box-local writes, nested collections, function-argument COW, fresh return value, geometric growth, dict growth, copy-then-mutate, snapshot iteration while mutating. Output is byte-identical to a clean-rebuilt baseline (b820439) worktree.
  - `make test`: passed (129 output checks, 150 expected errors, 0 known failures; bytecode conformance 9 valid / 376 malformed vectors / 37 execution cases / 30 heap cases; unit tests; phase-2 10 OK).
- Benchmark artifacts (controlled back-to-back pair, same machine, ~85 s apart, both `-O3 -DNDEBUG`, rounds 5, warmups 2, memory-runs 1, CPU affinity 4):
  - Base (b820439 clean): `benchmarks/optimization/opt3-base-linux-x86_64{.json,.md,_summary.csv,_samples.csv,_memory.csv,_warmup_samples.csv,_steady_samples.csv}`
  - Candidate (b820439 + this change): `benchmarks/optimization/opt3-cowown-linux-x86_64{...}` (same file set)
  - Graphs (generated by `tools/plot_optimization_ab.py`, stdlib-only SVG + Pillow PNG, all values read from the CSVs): `benchmarks/optimization/opt3-ab-median-ms.{svg,png}` and `opt3-ab-reduction.{svg,png}`
  - Historical first-pass WIP artifacts `cowown-linux-x86_64*` are kept for provenance only; the controlled `opt3-*` pair supersedes them for the A/B comparison. Machine state varies ~15-19% between benchmark sessions in absolute times, so relative gains from the controlled pair are the headline.
- Results (controlled pair, BlueBird source, largest size per workload, median ms base -> candidate):
  - sieve 5000: 196.88 -> 5.90 (-97.0%, 33.4x; O(n^2) copying eliminated)
  - insertion_sort 768: 231.29 -> 89.49 (-61.3%, 2.58x)
  - float_arith 200000: 178.71 -> 113.37 (-36.6%, 1.58x)
  - int_arith 500000: 338.30 -> 228.35 (-32.5%, 1.48x)
  - matmul 48: 106.49 -> 71.99 (-32.4%, 1.48x)
  - rec_fib 26: 140.27 -> 98.03 (-30.1%, 1.43x)
  - collatz 4000: 171.08 -> 122.35 (-28.5%, 1.40x)
  - call_overhead 500000: 232.40 -> 177.07 (-23.8%, 1.31x)
  - iter_fib 20000: 332.86 -> 260.13 (-21.9%, 1.28x)
  - nested_loops 600: 147.94 -> 116.48 (-21.3%, 1.27x)
  - slot_pressure 100000: 224.69 -> 179.22 (-20.2%, 1.25x)
  - array_ops 800: 185.18 -> 149.45 (-19.3%, 1.24x)
  - string_build 20000: 36.20 -> 31.53 (-12.9%, 1.15x)
  - object_alloc 200000: 254.01 -> 260.68 (+2.6% slower, 0.97x; the only regression, from `refs` bookkeeping on instance allocation)
  - Across all 60 non-startup cells (both implementations): median runtime reduction 24.0%, mean 28.5%, range -4.6% to 97.1%; geometric-mean speedup 1.56x. BlueBird source: median 24.3%; BBVM: median 23.8%.
  - The ~20-36% gains on pure-scalar workloads (int_arith, rec_fib, float_arith, call_overhead, ...) come from the compiler `pure()`/direct-slot-read fast paths bundled in the same diff, not from COW itself; COW drives the collection workloads (sieve, insertion_sort, array_ops, gc_pressure).
  - Peak RSS versus base: median +28 KB, mean +49 KB, range -348 to +308 KB (the `refs` field plus retained boxes). Startup is noise-level (0.450 -> 0.495 ms BlueBird in this run).
- Notes:
  - The earlier "Adam Duncan" author name on commits 6abac56/b820439 was a mislabel; the required identity is literally `LueWasHere <82827429+LueWasHere@users.noreply.github.com>` (author and committer). Existing commits are not rewritten.
  - Rejected experiment (carried over from Optimization 2): inlining the `bb_read` unbox loop into the dispatch loop regressed several workloads and remains reverted.

## Optimization 4: function-call and frame-management overhead (dead Frame.pc removal)

- Goal: reduce the per-call and per-instruction overhead of the VM call/frame machinery, guided by profiling.
- Profiling method: `perf` is unavailable, so a gprof build (`-O3 -DNDEBUG -pg -fno-inline`) was used for call counts on `call_overhead` and `rec_fib`, plus a standalone calloc/free microbenchmark for the frame-allocation cost. Note `-fno-inline` inflates the apparent self-time of small helpers; call counts are reliable, self-time percentages are not.
- Findings (call counts, `rec_fib` 26 = 392,836 calls):
  - `source()` (operand fetch) 4.13M, `bb_read` 3.73M, `location()` 3.93M, `bb_slot_set` 3.14M, `assign`/`bb_store_fast` 2.75M each, `bb_operation` 0.98M, `bb_constrain` 0.79M, `allocate`/`push`/`pop`/`release_until` ~0.39M each (one frame alloc/free per call).
  - The CLI runs programs via `bb_execute` (not `bb_execute_source`), so `b->source` is NULL at runtime and the per-argument source-map bookkeeping in `push` is just a predictable NULL branch.
  - Only 13 opcodes carry an `L` (link) operand (RET_REF, LINK_GLOBAL, INVOKE, SET, BORROW_FIELD, BORROW_RECEIVER, PUT, APPEND, PUT_REF, APPEND_REF, REF, WRITE, REBIND_REF), so the `bb_target`/`bb_read` link resolution in the dispatch loop runs only for those; scalar workloads mostly skip it.
  - `bb_collect` traces every frame slot (`for i < b->fn[f->fn].slots: mark(f->slots[i])`), so any frame reuse must zero the slots region or GC would trace stale values and the "uninitialized binding" check would be weakened.
- Rejected: frame pooling / free-list to avoid the per-call `calloc`+`free`. A microbenchmark mimicking the frame allocation pattern (240-byte block, touch header+slots, free, repeat 2M times) measured calloc+free at ~14.5-15.5 ns/call and pooled reuse+memset at ~9 ns/call — a saving of only ~6 ns/call. glibc tcache already makes small calloc/free cheap, so for rec_fib (392K calls) that is ~2.4 ms of 98 ms (~2.4%) and for call_overhead (500K calls) ~1.7% — not worth the complexity and the MAX_MEMORY-accounting/free-list risk. Dropped.
- Accepted change: remove the dead `Frame.pc` field. `frame->pc` is written in five places (dispatch loop line computing the next-instruction pc every instruction, the two jump cases, `propagate` handler entry, and `construct`) but is never read anywhere in the tree — execution resumes from `frame->ip`, error reporting uses `frame->site`, and tracebacks use `TraceSite.pc` copied from `frame->site`. The dispatch-loop write is a second instruction fetch (`f->ins[cur_ip+1].pc`) plus a bounds check plus a store on every single instruction. Removing the field and all five writes eliminates that per-instruction work and shrinks `Frame` by 8 bytes. This is pure dead-code elimination; semantics are unchanged.
- Correctness validation:
  - `make test`: passed (129 output checks, 150 expected errors, 0 known failures; bytecode conformance, unit tests, phase-2 all OK).
  - GC stress: `BBVM_GC_STRESS=1` on `tests/programs/cow_ownership.bb` and `benchmarks/cross-language/rec_fib/rec_fib.bb`, both exit 0.
  - Byte-identical output vs the clean-rebuilt baseline (8265027) worktree across 82 test programs + 16 benchmark programs, 0 diffs. The change is pure dead-store elimination, so observable behavior is unchanged by construction.
- Benchmark artifacts (two measurement methods, same machine, both `-O3 -DNDEBUG`):
  - Controlled sequential harness pair (base 18:29:42 -> cand 18:30:32 UTC, zero gap, rounds 5, warmups 2, memory-runs 1, CPU affinity 4): `benchmarks/optimization/opt4-base-linux-x86_64{.json,.md,_summary.csv,_samples.csv,_memory.csv,_warmup_samples.csv,_steady_samples.csv}` and `opt4-pcremove-linux-x86_64{...}` (62 cells each, all status ok).
  - Alternating A/B (the reliable method for a ~1% effect; see below): `benchmarks/optimization/opt4-alternating-base_summary.csv` and `opt4-alternating-cand_summary.csv` (31 bluebird cells, median of 21 interleaved base/cand runs, 3 warmups, `taskset -c 4`).
  - Graphs (generated by `tools/plot_optimization_ab.py` from the alternating CSVs, stdlib-only SVG + Pillow PNG, all values read from the CSVs): `benchmarks/optimization/opt4-alternating-median-ms.{svg,png}` and `opt4-alternating-reduction.{svg,png}`.
- Measurement-method note: the sequential controlled harness runs base and candidate in separate ~50 s blocks with only 5 rounds, so block-to-block machine drift (~1-2%) swamps a ~1.3% effect; it reported median +0.18%, mean -0.14%, geomean 0.9987x, 14/31 cells regressing (range -3.6% to +3.9%) — i.e. noise. The alternating A/B interleaves base and candidate round-by-round (cancelling slow drift) with 21 rounds and is the authoritative measurement here. The controlled-harness CSVs are kept for provenance; the alternating pair is the headline.
- Results (alternating A/B, 31 cells, median of 21 interleaved runs, largest size per workload, base -> candidate median ms):
  - float_arith 200000: 101.27 -> 99.18 (-2.06%, 1.021x)
  - array_ops 800: 130.83 -> 128.09 (-2.09%, 1.021x)
  - slot_pressure 100000: 160.49 -> 157.80 (-1.67%, 1.017x)
  - insertion_sort 768: 78.01 -> 76.51 (-1.92%, 1.020x)
  - call_overhead 500000: 159.64 -> 157.10 (-1.59%, 1.016x)
  - int_arith 500000: 202.64 -> 199.45 (-1.57%, 1.016x)
  - gc_pressure 300000: 179.69 -> 177.00 (-1.50%, 1.015x)
  - iter_fib 20000: 235.44 -> 231.33 (-1.74%, 1.018x)
  - rec_fib 26: 89.66 -> 89.33 (-0.37%, 1.004x)
  - matmul 48: 61.41 -> 60.69 (-1.17%, 1.012x)
  - collatz 4000: 109.61 -> 108.25 (-1.24%, 1.013x)
  - nested_loops 600: 104.79 -> 103.74 (-1.00%, 1.010x)
  - string_build 20000: 29.11 -> 28.88 (-0.80%, 1.008x)
  - object_alloc 200000: 214.88 -> 211.81 (-1.43%, 1.015x)
  - sieve 5000: 5.52 -> 5.50 (-0.33%, 1.003x)
  - Across all 31 cells: median runtime reduction +1.39%, mean +1.24%, geometric-mean speedup 1.0126x, range -2.56% to +2.32%. 30/31 cells faster; the only negative is `startup` (-2.56%, 0.94 -> 0.96 ms), which measures process launch rather than VM compute and is excluded from the graphs. Every one of the 15 workloads shows a positive reduction at its largest size (0.3% to 2.1%).
  - The gain is small but consistent and broad-based, exactly as expected from removing one bounds-checked instruction fetch + store per dispatched instruction; it is largest on instruction-dense scalar/loop workloads (float_arith, array_ops, slot_pressure, insertion_sort) and smallest on the few workloads dominated by allocation or collection work.
- Notes:
  - `Function.nins` is now only written at verify time (its only read was the removed dispatch-loop line); harmless, zero runtime cost, left in place to keep the diff focused. `Handler.target` is still used by the verifier/disassembler, so it is not orphaned.
  - Per-instruction error-context bookkeeping (`location()`/`b->offset`/`b->trace`) cannot be deferred: `b->current` is read at runtime by `src/vm/members.c` for access-control checks (private constructor/method), and `b->offset`/`b->trace` feed error reporting. Investigated and rejected as unsafe.
  - Frame pooling was rejected earlier in this section with microbenchmark data (glibc tcache already makes small calloc/free cheap; only ~6 ns/call saving).

## Optimization 5: dispatch-loop overhead investigation (no committed change)

- Goal: after Optimization 4, find and implement a measurable win in the remaining per-instruction dispatch/operand/store overhead, working from the existing disassembly rather than broad re-profiling or revisiting trace/error bookkeeping.
- Profiling method: `perf` is unavailable (`perf_event_paranoid=4`), but `valgrind --tool=callgrind` works and `callgrind_annotate` is available, so callgrind replaced gprof as the profiler. Profiled a clean release build (`make clean && make -j8 CFLAGS="-O3 -DNDEBUG"`) on rec_fib, int_arith, object_alloc, and startup.
- Findings (callgrind self-time, clean release build):
  - rec_fib: `run_frames` 39.71%, `source` 16.61%, `assign` 14.87%, `bb_operation` 7.92%, `bb_read` 5.88%, `push` 5.00%, `calloc` ~3.9%, `bb_constrain` 1.59%, `allocate` 1.50%.
  - int_arith: `run_frames` 42.53%, `source` 20.14%.
  - object_alloc: `run_frames` 26.37%, `source` 9.80%, `assign` 7.91%, malloc/free ~10%, `bb_copy` 5.05%, `bb_field` 4.23%, `bb_read` 3.89%, `bb_store` 2.60%.
  - The per-instruction dispatch/operand/store cycle (`run_frames` + `source` + `assign` + `bb_read`) is the largest remaining measurable bottleneck.
  - Startup is a dead end: dominated by the dynamic linker (`ld-linux`, ~30%+) and libc `memset` (~30.8%); only ~5% is BlueBird code. Not worth targeting.
- Inlining status (`gcc -fopt-info-inline`): `location` IS inlined into `run_frames`; `source` and `assign` are separate non-inlined functions (cross-TU calls); `bb_read` is a cross-TU call.
- Dispatch structure (`objdump -d run_frames`): the `switch (op)` compiles to a single indirect jump (jump table, O(1) dispatch), so dispatch itself is not the bottleneck. Each iteration zeroes ~96-128 bytes (`movaps`) for `Scalar x/y/link/target = {0}`. Arithmetic opcodes (ADD/SUB/MUL/DIV/MOD, layout "DSS") carry no `has_link`, so the link/target resolution work is conditional; only 13 opcodes carry an `L` operand.
- Rejected: LTO (`-flto`). Built an `-flto` variant to quantify cross-TU call overhead. Interleaved A/B (15 rounds, `taskset -c 4`) showed LTO is a clear regression — geomean speedup 0.8180x (rec_fib -22.73%, int_arith -26.38%, object_alloc -12.91%, float_arith -25.35%, array_ops -22.63%, insertion_sort -23.98%). Cross-TU call overhead is NOT the bottleneck; LTO is not acceptable and was dropped.
- Rejected: frame pooling / free-list (carried over from Optimization 4; microbenchmark showed only ~6 ns/call saving over glibc tcache calloc/free, not worth the complexity and MAX_MEMORY-accounting risk).
- Candidate 1 (implemented, validated, measured, REJECTED): hoist the invariant `b->sections[6].pos` load out of the dispatch loop.
  - Confirmed `b->sections[6].pos` (the code-section base) is written only once at image-load time — `src/bytecode/image.c:185` (`b->sections[id] = (Reader){pos, pos + size}` in the directory-parsing loop) — and never during execution, so it is genuinely loop-invariant.
  - Inlined the per-instruction `location()` update in `run_frames` using a hoisted `const size_t code_base = b->sections[6].pos;` (left `location()` in place for the `pop`/`propagate` callers). Semantics unchanged: `b->offset = code_base + f->start + frame->site` is identical to `location(b, frame->fn, frame->site)` (same left-associative order; `f == &b->fn[frame->fn]`).
  - Disassembly confirmed the hot loop head now reads the hoisted value from a stack slot (`add 0x30(%rsp),%rax`) instead of reloading `0x68(%r15)` every instruction.
  - Validation: `make test` passed (129 output checks, 150 expected errors, 0 known failures); byte-identical output + exit code vs `ba54347` on all 269 programs (245 test + 24 benchmark), 0 diffs; ASan+UBSan build with `BBVM_GC_STRESS=1` on rec_fib/int_arith/object_alloc/sieve/insertion_sort/gc_pressure, all clean (no sanitizer reports).
  - Measured (interleaved A/B, 25 rounds, 31 cells, `taskset -c 4`, vs `ba54347`): geomean speedup 0.9995x, median reduction -0.20%, mean -0.05%, 20/31 cells regressed (range -1.47% to +2.20%). The instruction-dense workloads the dispatch loop affects are consistently neutral-to-negative: int_arith -0.20%, float_arith -0.63%/-0.23%, object_alloc -0.63%/-0.76%, gc_pressure -0.23%/-0.94%, rec_fib -0.28%/+0.33%. The only positive is `startup` (+2.20%), which measures process launch, not VM compute — noise.
  - Interpretation: the `sections[6].pos` load was already cheap (the `BBImage` struct is hot in L1), so moving it to a stack slot buys nothing and may cost a hair. This is a useful negative result: it rules out the per-instruction location-update load as a bottleneck.
  - Action: reverted; not committed (per "commit only if validated and beneficial"). Working tree clean at `ba54347`; `build/bluebird` rebuilt from the clean tree is the `ba54347` release build. Raw per-round samples and the saved baseline binary were transient (kept under `/tmp`) and were not preserved; the aggregate results above are the record.
- Candidate 2 (not yet attempted): narrow the redundant per-instruction `Scalar x/y/link/target = {0}` zeroing (~96-128 bytes `movaps`/instruction) only where initialization is guaranteed. Pending decision.
- Conclusion: Optimization 5 has no committed change. The dispatch-loop micro-optimizations tried so far (LTO, the `sections[6].pos` hoist) yield no win. The remaining cost is concentrated in the cross-TU calls (`source`/`assign`/`bb_read`) and the actual dispatch/operand/store work; reducing that further would require a larger restructuring that is out of scope (no stack-VM rewrite, no JIT).

## Optimization 6: right-operand direct-read in binary operations

- Round 6 baseline `b656e2e` (= `origin/optimize` = `origin/dev`, merge of PR #18). Reproduced the external audit's leads on this commit before changing code: sustained `fib_par_100k` 2.42 s (audit ~2.45 s, confirmed); parallel fib loop 11 instr / 5 MOV (confirmed); sequential fib loop 14 instr / 7 MOV (audit said 13/7, close); empty 10M loop 2.98 s (audit said 1.38 s on a different config); single fib call ~0.9 ms (audit's 3 ms was a different machine/method). Callgrind fib_par_10k: `run_frames` 46.6%, `source` 17.3%, `assign` 15.7%, `bb_operation` 10.4% (`bb_read` is inlined, so the audit's "bb_read/assign/source = 62%" does not map directly).
- Goal: remove provably-unobservable redundant temporary moves in the compiler's binary-operation lowering.
- Change (`src/compiler/portable.c`, `expression()` BINARY case): the left operand already had a direct-read fast path (pass the variable's slot straight to the operation when the left is a plain local read, the right is pure, and the slot type is untyped or a fixed-width numeric type 2-13). The right operand was always copied into a temporary via `evaluate()`. Mirrored the same conditions for the right operand: when the right is a plain local read (`form == READ`, not global), the left is pure, and the right slot's type is untyped or 2-13, pass the right variable's slot directly instead of copying it. Removes one `MOV` per such operation.
- Safety: the operation consumes the right operand after the left has settled, so a pure local read needs no temporary. The opcode is still chosen from the AST by `binary()`; only the operand encoding changes (temp slot -> variable slot), so parallel-assignment snapshots, operand evaluation order, and verifier type checks are unaffected. Dropped the related "skip ADD_DYNAMIC coercion for already-unsigned operands" idea: `bb_operation`'s string check short-circuits via `&&` (for two numbers it is ~1 type compare + 1 cheap `is_error`), and `bb_operation` is only ~10% of CPU, so the risk is not worth it.
- Regression test: `tests/programs/binary_local_rhs.bb` (parallel assignment, sequential equivalence, chained additions/grouping, side-effect ordering, string concat, mixed-width numeric operands).
- Disassembly: the parallel fib loop body drops `MOV @10, @2` and reads `@2` directly (`ADD_DYNAMIC @9, @1, @2`); loop body 11 -> 10 instructions.
- Validation: `make test` green (130 output checks, 150 expected errors, 0 known failures); ASan+UBSan `make sanitize` clean (exit 0); source = embedded = standalone bbvm output agreement on the fib workloads.
- Measurement (interleaved A/B, `taskset -c 4`, baseline `b656e2e` vs candidate `d69c496`, both `-O2 -DNDEBUG`, every run's stdout verified):
  - Source execution: fib_par_100k 2557.5 -> 2330.4 ms (+8.88%), fib_seq_100k 2975.9 -> 2762.4 ms (+7.17%), empty_loop_1m 311.6 -> 288.4 ms (+7.45%); geomean speedup 1.0486x (excl. trivial). Single-call fib workloads are startup-dominated (within noise).
  - Standalone bbvm: fib_par_100k 2640.1 -> 2439.2 ms (+7.61%), fib_seq_100k 2960.6 -> 2730.9 ms (+7.76%), empty_loop_1m 308.0 -> 285.1 ms (+7.45%); geomean speedup 1.0417x.

## Optimization 7: skip per-iteration reset/copy of dead loop iterators

- Goal: remove the audit's "unused loop-binding work" — the per-iteration `RESET` + `MOV` of the loop iterator slot when the iterator is never used.
- Change (`src/compiler/portable.c`, `repeat()`): for `LOOP`-form ranges (`for _ in a..b`), the compiler emits `RESET @slot` (zero the iterator slot) and `MOV @slot, @index` (copy the counter) at the top of every iteration. Added a `binding_referenced()` AST walk and a `dead` condition: the iterator slot setup is skipped when the loop is `LOOP` form, the loop node is neither `addressed` nor `shared` (no `ref` taken, no closure capture), and no node in the body references the iterator binding. `WHILE`/`EACH` forms are untouched (their iterator slots carry live state).
- Safety: `RESET` (0x10) is a plain `frame->slots[d] = (Scalar){0}` with no GC work; frame slots are zero-initialized, and a `LOOP`-form iterator only ever holds a number, so skipping the reset/copy leaves an unobservable slot. Closure capture would set `shared` on the loop node via `global_binding()`; `addressed` covers `ref`. BlueBird rejects function declarations inside loops/functions ("invalid function declaration"), so closures cannot capture an iterator in practice — the checks are a safety net. The counter `ADD`/`JMP`/`LT` sequence is unchanged, so iteration count and `break`/`continue` behavior are identical.
- Regression test: `tests/programs/loop_dead_iterator.bb` (plain counter, parallel-assignment fib body, `break`, `continue`, nested loops with dead outer + used inner iterator, dead iterator with a `ref` to a different local).
- Disassembly: `for _ in 1..5` body drops `RESET @1` + `MOV @1, @3`; function 17 -> 15 instructions.
- Validation: `make test` green (131 output checks, 150 expected errors, 0 known failures, includes the bytecode-conformance corpus: every `tests/**/*.bb` run through source, default/`--strip`/`--release`/`--release --strip` builds, and both CLI and standalone bbvm); ASan+UBSan `make sanitize` clean (exit 0); source = embedded = standalone bbvm agreement on the new test.
- Measurement (interleaved A/B, `taskset -c 4`, baseline `609521a` vs candidate `ca19e94`, both `-O2 -DNDEBUG`, every run's stdout verified):
  - Source execution: fib_par_100k 2273.5 -> 2022.2 ms (+11.05%), fib_seq_100k 2728.0 -> 2469.0 ms (+9.49%), empty_loop_1m 285.8 -> 256.4 ms (+10.28%); geomean speedup 1.0712x (excl. trivial). Single-call workloads startup-dominated (within noise).
  - Standalone bbvm: fib_par_100k 2317.2 -> 2077.4 ms (+10.35%), fib_seq_100k 2738.2 -> 2495.3 ms (+8.87%), empty_loop_1m 283.9 -> 257.1 ms (+9.44%); geomean speedup 1.0633x.
- Action: committed as `ca19e94` (author/committer `LueWasHere <82827429+LueWasHere@users.noreply.github.com>`). Pushed to `origin/optimize` (fast-forward `b656e2e..57a1ac5`, includes `d69c496`, `609521a`, `ca19e94`, `57a1ac5`).

## Round 6 reproduction: remaining audit leads (no committed change)

Completed the audit-reproduction items that were not covered by Optimizations 6-7. All measurements on the round-6 candidate tree (`57a1ac5`), `-O2 -DNDEBUG`, `taskset -c 4`, outputs verified.

- **Default vs `--release` bytecode (confirmed).** `--release` changes only integer-constant encoding: default emits constant-pool references (`MOV @1, %0` with `.const %0 int64 = 93`), release inlines the value as an immediate (`MOV @1, #93`). Instruction count is identical (26 for `fib_par_one`); the constant pool shrinks (12 -> 8 entries) and the image is smaller (1130 -> 1094 bytes). No instruction-selection or operand-encoding difference beyond integer immediates. The conformance corpus already builds and runs every program under default/`--strip`/`--release`/`--release --strip` and compares stdout to direct source execution, so this equivalence is continuously tested.
- **ADD vs ADD_DYNAMIC (NOT reproduced).** The audit claimed ADD is slower than ADD_DYNAMIC in a single run. Isolated the two opcodes with single-operation 1M-iteration workloads (`x = x + 1` -> `ADD_DYNAMIC`, `y = 1 + y` -> `ADD`), alternating 21 rounds: ADD_DYNAMIC 176.0 ms (sd 2.1), ADD 175.0 ms (sd 2.1). ADD is ever-so-slightly faster (-0.58%), well within noise. The two opcodes are effectively equal in cost on this machine; the audit's claim does not hold here. No action.
- **Build flags one at a time (confirmed directionally; keep `-O2`).** The audit claimed `-O3 -march=native -flto` is ~28% slower than `-O2`. Testing each flag individually against the `-O2 -DNDEBUG` baseline (same tree, alternating, medians):
  - `-O3`: fib_par_100k -1.28%, empty_loop_1m -1.16% (slightly slower, near noise but consistently negative).
  - `-march=native`: fib_par_100k -3.82%, empty_loop_1m -3.36% (consistently slower).
  - `-flto`: fib_par_100k -12.04%, empty_loop_1m -15.59% (clearly slower; consistent with the Optimization 5 LTO rejection at geomean 0.8180x).
  - None of the three flags helps; `-flto` is the worst. The portable default `-O2` (Makefile `CFLAGS ?= -O2 -g`) is the right choice and is kept. The audit's combined ~28% figure is plausible as the cumulative effect, but no individual flag is a win.
- Conclusion: the remaining audit leads are either already addressed (Optimizations 6-7), not reproducible on this machine (ADD vs ADD_DYNAMIC), or confirm the existing portable defaults (build flags). No further code change is warranted from these leads.


## Optimization 8: Compiler lowering, compact threaded VM, superinstructions, slab allocators, and string COW

- Baseline commit (after catching `optimize` up to `dev`): `95f569d2eca41b10264f5ded6047715c0ad398c7`
- Candidate commit: `2ba37c12cdf0d725f2e6d21da1fd8fea8d48daf5`
- Goal: overhaul both bytecode lowering and the portable C17 slot VM execution engine to achieve well over 10x speedup across workloads and exceed CPython performance across the cross-language suite while preserving full BBVM wire compatibility, diagnostics, GC semantics, and C extension ABI.
- Changes:
  - **Compiler lowering (`src/compiler/portable.c`, `src/semantic/resolve.c`, `src/ast/node.h`)**:
    - Direct literal (mode 2/3) and local-slot (mode 0) operands across `BINARY`, `INDEX`, `MEMBER`, `UNARY`, `LENGTH`, `CAST`, `RETURN`, `FIELD_SET`, `UPDATE`, `APPEND`, and branch conditions, preserving verifier type checks and expression diagnostic locations.
    - Direct assignment destinations for single-output atomic expressions, eliminating redundant `MOV` temporaries and accidental deep instance clones on construction (`p = Point(...)`) and field reads (`p.x`, `this.x`).
    - Short-circuit boolean control flow (`branch_false` / `branch_true`) for `if`, `while`, and conditional expressions, plus skipping double-`NOT` coercion on already-boolean `and`/`or` right operands.
    - Direct unmutated `for` range iterator slots (eliminating per-iteration `RESET` + `MOV`), skipping `RESET` on plain unaddressed `for .. in` bindings, eliminating `MOV @d, @d` after direct calls that statically cannot return a reference (`returns_ref`), omitting dead `JMP` after terminating `if` arms, emitting `BB_OP_ADD` when either operand is statically numeric, and optimizing plain parallel swap/add assignments.
  - **Compact Fast IR & Superinstruction Lowering (`src/bytecode/verify.c`, `src/bytecode/internal.h`)**:
    - Compiles verified functions at load time into a compact 16-byte `FastIns` stream (with wire PCs in a parallel cold `fast_pc` array) supporting inline 64-bit integer and `float64` immediates in both source (`bluebird`) and release (`bbvm`) modes, without changing the `.bbc` wire format or verifier rules.
    - Precomputes class metadata (`defaults_fn`, `init_fn`, `defaults_empty`, and `inline_init` for plain constructors), function fast-call/no-alloc flags (`FN_FAST_CALL`, `FN_PLAIN_RESULT`, `FN_NO_ALLOC`), and exact Barrett/magic multipliers for positive constant modulo.
    - Liveness-checked superinstruction fusion across basic-block barriers: compare-and-branch (`LT`/`LE`/`GT`/`GE`/`EQ`/`NE` + `JF`), loop backedges (`INC_LT_JMP`, `INC_LE_JMP`, `ADD_LT_JMP`, `ADD_LE_JMP`, `DEC_GT0_JMP`), `MOD2_EQ_JF`, `DIV2_S`, `MOD2_S`, `MOD_POS_CONST`, `MUL_MOD_CONST`, `ADD_MOD_CONST`, `MADD_SSS`, `MUL_SI_ADD_S`, `MUL_SI_ADD_I`, `SUB_CALL_1`, `ADD_RET_FAST`, commutative constant-on-left normalization, and monomorphic field inline caches (`GET_IC`, `SET_IC`).
  - **Threaded Portable C17 VM, Slab Call Stack & Lazy Error Sync (`src/vm/slots.c`, `src/vm/slots.h`, `src/bytecode/image.c`, `src/extensions/runtime.c`)**:
    - Computed-goto threaded dispatch under GCC/Clang with portable `switch` fallback; pointer-based (`const Scalar *`) fast paths and `noinline`/`cold` slow-path helpers eliminate 32-byte per-operand stack copies and shrink `run_frames` stack/code footprint into L1 I-cache.
    - Contiguous 128 KiB chunked `FrameSlab` call-frame stack replacing per-call `calloc`/`free`, with `Frame.func` and `Frame.dest_kind` caching for fast `CALL`/`RET`.
    - Lazy error/trace synchronization (`bb_sync_frame`) materializes `b->current`, `b->offset`, `frame->site`, and `b->trace` only on faults, throws, and native transitions while preserving exact diagnostics and native stack frames.
    - GC checks narrowed to allocating ops and `FOP_FALLBACK`.
  - **Fast Slab Pool Allocator, String COW, Fast Numeric Parsing & Field IC (`src/vm/objects.c`, `src/vm/scalar.c`, `src/vm/members.c`)**:
    - Per-`BBImage` 64 KiB `PoolSlab` and size-class free lists (`count = 0..8, bytes = 0`) with `bb_object_raw` and inline fast pop in `LIST`/`NEW`, recycled on sweep and freed on shutdown collection/`bb_free`.
    - Copy-on-write geometric growth for string/bytes concatenation (`bb_concat_cow`) tracked via `HeapObject.refs`, plus a static 256-byte `bb_byte_table` for zero-retention 1-byte string indexing.
    - Fast stack-buffered decimal integer parser in `parse_number` avoiding `allocate`/`calloc` for short strings.
    - `bb_field_ic` populates monomorphic field caches on miss while preserving inheritance, private-access, readonly, and immutability checks.
- Correctness validation:
  - Added regression test `tests/programs/vm_fastpath_semantics.bb` covering short-circuit boolean side effects, string COW aliasing/self-concat/slicing, negative modulo/div2, polymorphic field IC, inline constructors vs subclasses/readonly instances, and fused loop/call paths.
  - `make test`: 28/28 selftest suites and 6/6 C unit test binaries passed.
  - `make sanitize` (ASan + UBSan): 28/28 selftest suites and 6/6 C unit test binaries passed with zero sanitizer findings or leaks.
  - GCC/Clang cross-compiler parity (`make test-cross-compiler`): all 336 programs matched across GCC 15.2.0 and Clang in all 4 build profiles (`default`, `--strip`, `--release`, `--release --strip`), zero new warnings.
  - `BBVM_GC_STRESS=1`: passed on `vm_fastpath_semantics.bb`, `cow_ownership.bb`, and `rec_fib.bb`.
- Benchmark artifacts (controlled back-to-back clean-tree pair on the same machine, GCC 15.2.0, `CFLAGS="-O2 -DNDEBUG"`, CPU affinity `4`, 5 rounds + 2 warmups + 1 memory run, CPython 3.14.4 steady-state 6 warmups + 9 reps):
  - Baseline (`95f569d`): `benchmarks/optimization/opt8-base-linux-x86_64{.json,.md,_summary.csv,_samples.csv,_memory.csv,_steady_samples.csv,_warmup_samples.csv}`
  - Candidate (`2ba37c1`): `benchmarks/optimization/opt8-fastvm-linux-x86_64{.json,.md,_summary.csv,_samples.csv,_memory.csv,_steady_samples.csv,_warmup_samples.csv}`
- Results (controlled pair, median ms; baseline -> candidate, largest size per workload, plus CPython 3.14.4 e2e / steady):
  - `startup`: BlueBird `0.80 -> 0.64` (1.25x) / BBVM `0.66 -> 0.60` (1.10x) | CPython e2e `10.18`
  - `int_arith (500000)`: BlueBird `195.71 -> 4.20` (46.57x) / BBVM `208.59 -> 3.77` (55.34x) | CPython `87.90` / steady `76.95` (BBVM 20.42x faster than CPython steady)
  - `float_arith (200000)`: BlueBird `103.44 -> 3.89` (26.56x) / BBVM `105.47 -> 4.10` (25.70x) | CPython `37.89` / steady `27.33` (BB source 7.02x / BBVM 6.66x faster than CPython steady)
  - `iter_fib (20000)`: BlueBird `203.26 -> 6.59` (30.87x) / BBVM `221.22 -> 6.31` (35.07x) | CPython `67.82` / steady `54.80` (BBVM 8.69x faster than CPython steady)
  - `rec_fib (26)`: BlueBird `96.89 -> 4.92` (19.70x) / BBVM `98.63 -> 4.44` (22.22x) | CPython `20.66` / steady `9.55` (BB source 1.94x / BBVM 2.15x faster than CPython steady)
  - `sieve (5000)`: BlueBird `4.75 -> 1.15` (4.14x) / BBVM `4.90 -> 1.17` (4.17x) | CPython `11.11` / steady `1.04` (startup-floor bound; BBVM 9.5x faster than CPython e2e)
  - `array_ops (800)`: BlueBird `124.23 -> 3.83` (32.44x) / BBVM `124.13 -> 3.86` (32.19x) | CPython `35.75` / steady `23.68` (BB source 6.18x faster than CPython steady)
  - `matmul (48)`: BlueBird `56.39 -> 3.05` (18.50x) / BBVM `57.53 -> 2.54` (22.62x) | CPython `26.82` / steady `13.85` (BBVM 5.44x faster than CPython steady)
  - `call_overhead (500000)`: BlueBird `168.38 -> 6.78` (24.84x) / BBVM `162.43 -> 6.82` (23.80x) | CPython `46.71` / steady `35.36` (BB source 5.22x faster than CPython steady)
  - `string_build (20000)`: BlueBird `33.33 -> 1.80` (18.50x) / BBVM `32.19 -> 1.33` (24.28x) | CPython `21.41` / steady `10.60` (BBVM 7.99x faster than CPython steady)
  - `object_alloc (200000)`: BlueBird `204.47 -> 4.62` (44.26x) / BBVM `208.09 -> 4.35` (47.85x) | CPython `42.20` / steady `36.95` (BBVM 8.50x faster than CPython steady)
  - `gc_pressure (300000)`: BlueBird `198.40 -> 6.91` (28.71x) / BBVM `207.31 -> 6.67` (31.07x) | CPython `57.97` / steady `45.52` (BBVM 6.82x faster than CPython steady)
  - `insertion_sort (768)`: BlueBird `83.93 -> 2.91` (28.80x) / BBVM `88.50 -> 2.74` (32.28x) | CPython `28.32` / steady `17.21` (BBVM 6.28x faster than CPython steady)
  - `collatz (4000)`: BlueBird `122.12 -> 3.73` (32.76x) / BBVM `129.09 -> 3.51` (36.81x) | CPython `42.98` / steady `29.05` (BBVM 8.28x faster than CPython steady)
  - `nested_loops (600)`: BlueBird `103.85 -> 3.63` (28.60x) / BBVM `104.82 -> 3.42` (30.65x) | CPython `34.96` / steady `27.84` (BBVM 8.14x faster than CPython steady)
  - `slot_pressure (100000)`: BlueBird `152.38 -> 4.01` (37.97x) / BBVM `162.38 -> 3.83` (42.42x) | CPython `34.73` / steady `26.01` (BBVM 6.80x faster than CPython steady)
  - Aggregate across all 60 non-startup cells vs baseline (`95f569d`): geomean speedup **23.05x** (median **25.67x**, range **2.41x to 55.34x**, zero regressions). BlueBird source (30 cells): geomean **21.67x** (median 24.90x). Standalone BBVM (30 cells): geomean **24.52x** (median 26.65x).
  - Aggregate vs CPython 3.14.4 across all 30 non-startup cells: BlueBird source is **9.47x faster** end-to-end (geomean; range 4.20x–20.92x) and **4.62x faster** than CPython in-process steady-state (geomean); standalone BBVM is **10.32x faster** end-to-end (geomean; range 4.65x–23.32x) and **5.03x faster** than CPython in-process steady-state (geomean).
  - Peak RSS delta vs baseline: median `+120 KB`, range `-488 KB` to `+260 KB`.

## Optimization 9: Escape analysis SRA, inline string append, lean startup/exit, and fusion

- Baseline commit (Optimization 8): `afbc181c7c16b7ca1987747ba021b33a7d999843`
- Candidate commit: `62466c68f4dfe75bb3fd610952e370305388387c`
- Goal: implement general-purpose startup/memory hygiene (#1) and intraprocedural escape analysis with scalar replacement of aggregates (#2) to reduce heap allocation pressure, string concatenation overhead, and process footprint across all workloads, and beat `rustc -O3` on compute workloads without changing benchmark implementations or `.bbc` wire format.
- Changes:
  - **Lean image loading, startup footprint & CLI fast exit (`src/bytecode/image.c`, `src/bytecode/internal.h`, `src/cli/image.c`, `src/vm/slots.c`, `src/vm/files.c`, `src/extensions/runtime.c`)**:
    - Replaced stdio `fopen`/`realloc`/`fread` in `bb_load` with direct POSIX `open`/`fstat`/exact-sized `read` (with streaming fallback for non-regular files).
    - Moved `TraceSite trace[MAX_DEPTH]` (48 KiB) to the tail of `BBImage` and zeroed only `offsetof(BBImage, trace)` in `bb_load_owned`, eliminating 12 eager page faults per launch while preserving OOM-safe stack tracing.
    - Shrunk initial `FrameSlab` from 128 KiB to 4 KiB (`FRAME_SLAB_INIT_BYTES`), expanding to 128 KiB slabs only when deeper call stacks need them.
    - Tracked active file/native finalizers (`BBImage.has_finalizers`) so successful CLI runs (`bb_file`) with zero finalizers, no native providers, and no GC tracing/stress/sanitizers skip redundant exit-time mark-and-sweep and per-block `free()` before OS process exit (library API and sanitizer builds continue to perform full teardown).
  - **Inline COW string append (`src/vm/slots.c`)**:
    - Added inline unique-owner capacity fast paths directly in `FOP_ADD_DYN_STR_S` and `FOP_ADD_DYN_SS`, avoiding `COLD_NOINLINE` helper calls and cross-TU `bb_concat_cow` dispatch when capacity is already available.
  - **Intraprocedural Escape Analysis + Scalar Replacement of Aggregates (SRA) & General Fusion (`src/bytecode/verify.c`, `src/vm/slots.c`, `src/vm/objects.c`, `src/bytecode/internal.h`)**:
    - Added basic-block-local intraprocedural escape analysis during `FastIns` lowering for non-escaping `NEW` instances (with `inline_init`) and fixed-size `LIST` literals (1–8 elements) in handler-free functions, replacing heap allocations with dedicated frame slots (`Function.fast_slots`, GC-traced in `bb_collect`) via `FOP_SRA_NEW` / `FOP_SRA_LIST`.
    - For single-def read-only SRA aggregates with zero intervening heap mutations/calls before their reads, aliased reads directly to initializer slots, eliding the aggregate copy and dead argument `MOV`s / `CLASS` loads.
    - Added general peephole copy-forwarding from scalar-replaced `GET`/`INDEX` into subsequent binary ops, 3-term addition chain fusion (`FOP_ADD3_SSS`, preserving left-to-right overflow and float finiteness checks), and indexed equality-branch fusion (`FOP_INDEX_EQ_SI_JF`).
- Build-flag note: tested `-flto=auto` vs plain `-O3 -DNDEBUG`; consistent with Optimizations 5 and 7, GCC LTO degraded computed-goto dispatch loops (e.g., `float_arith`, `iter_fib`, `array_ops`, `slot_pressure`), so the recorded benchmark uses plain `gcc -O3 -DNDEBUG` matching `cross-language-expanded`.
- Correctness validation:
  - Extended `tests/programs/vm_fastpath_semantics.bb` with SRA point/list loops, nested value-copy and COW isolation checks, escaping return/`@ref`/`append`/dynamic-index fallbacks, and multi-growth string COW aliasing checks.
  - `make test`: 28/28 selftest suites and 6/6 C unit tests passed.
  - `make sanitize` (ASan + UBSan): 28/28 selftest suites and 6/6 C unit tests passed with zero errors or leaks.
  - `make test-cross-compiler`: 336/336 programs matched across GCC 15.2.0 and Clang in all 4 build profiles.
  - `BBVM_GC_STRESS=1`: passed on `vm_fastpath_semantics.bb`.
- Benchmark artifacts (full 11-language suite, GCC 15.2.0 `-O3 -DNDEBUG`, CPU affinity `4`, 9 rounds + 2 warmups + 3 memory runs, steady-state 6 warmups + 9 reps):
  - `benchmarks/optimization/opt9-sra-cross-linux-x86_64{.json,.md,_summary.csv,_samples.csv,_memory.csv,_steady_samples.csv,_warmup_samples.csv}`
- Results:
  - Versus Optimization 8 (same `gcc -O3 -DNDEBUG` flags, 30 compute cells): standalone BBVM geomean **1.13x** faster (**1.16x** on large 15, up to **2.53x** on `object_alloc(200000)` and **2.28x** on `gc_pressure(300000)`); BlueBird source geomean **1.14x** faster (**1.18x** on large 15, up to **2.83x** on `object_alloc(200000)`).
  - Cumulative versus Dec 22 cross-language baseline (`7d82234`): BBVM geomean **78.89x** across all 30 compute cells and **99.18x** across the 15 large workloads (max **204.23x**); BlueBird source **73.97x** / **94.13x** (max **233.34x**).
  - Full 11-language E2E standings (all 30 compute cells geomean, ms): C `0.916`, Rust `1.168`, C++ `1.532`, LuaJIT `1.687`, Go `1.704`, **BBVM `2.154`** (#6 overall, #1 non-JIT interpreter), **BlueBird source `2.315`**, Lua 5.4 `4.533`, Java 25 `24.263`, CPython 3.14 `27.760`, Node.js 22 `74.172`.
  - Direct E2E wins for BBVM: **2/30 compute cells vs C** (`object_alloc` 100k & 200k), **4/30 compute cells + startup vs Rust** (`object_alloc` 100k/200k, `gc_pressure` 150k/300k, `startup`; BlueBird source also wins all 4 compute cells and ranks #1/11 overall on `object_alloc(100000)` at `1.225 ms`), **9/30 vs C++**, **9/30 vs Go** (plus 4/30 vs Go steady-state), **10/30 vs LuaJIT**, **30/30 vs Lua 5.4** (`2.10x` E2E / `1.45x` vs large-15 steady), **30/30 vs Java/CPython/Node.js** (`12.89x` vs CPython E2E / `7.25x` vs large-15 steady).
  - Peak RSS: BBVM median dropped from `1,956 KB` to **`1,800 KB`** (matching C's `1,800 KB` and lighter than Rust's `1,964 KB` and Go's `2,012 KB`); BlueBird source dropped from `2,332 KB` to **`2,176 KB`**.

## Optimization 10: Compact 16-byte Scalar, unboxed primitive lists, and segregated bitmap slab GC

- Baseline commit (Optimization 9): `3b721dd54cc847b5e3e81f0a7c31546ae46bafc0`
- Candidate commit: `ed2a4662bc2290db357dde86aa9d60c3558e36ba`
- Goal: halve VM value footprint (32 B -> 16 B `Scalar`), eliminate boxed `Scalar` overhead in homogeneous `int64`/`float64` lists while preserving transparent COW and mixed-type promotion, and replace the global heap linked-list sweep with a fast non-moving segregated slab + out-of-band mark-bitmap allocator underneath the existing non-moving mark-and-sweep GC.
- Changes:
  - **Compact 16-byte `Scalar` & 16-byte aligned `Frame.slots` (`src/vm/slots.h`, `src/vm/slots.c`, `src/vm/objects.c`, `src/vm/scalar.c`, `src/vm/members.c`, `src/vm/files.c`, `src/extensions/runtime.c`, `tests/unit/heap.c`, `tests/unit/extensions.c`)**:
    - Packed `struct Scalar` into 16 bytes (`_Static_assert(sizeof(struct Scalar) == 16)`): full 32-bit `Id type`, 32-bit bitfield (`length : 30`, `readonly : 1`, `owned : 1`), and unified 8-byte payload union (`i`, `u`, `real`, `text`, `object`), with inline `bb_bytes()` / `bb_text()` accessors and simplified `bb_retain()`.
    - Packed `Frame.stage` into `uint16_t` alongside `dest_kind` so `Frame.slots[]` is 16-byte aligned (`offsetof(Frame, slots) == 80`), `calloc`-initialized `FrameSlab` chunks, and cleared only the 8-byte slot header in `zero_slots()` so GCC `-O3` avoids `rep stosq` microcode overhead on small recursive call frames.
  - **Unboxed homogeneous primitive lists (`src/vm/slots.h`, `src/vm/objects.c`, `src/vm/slots.c`, `src/vm/scalar.c`, `src/vm/files.c`)**:
    - Added `HeapObject.elem_kind` (`ELEM_SCALAR`, `ELEM_I64`, `ELEM_F64`, `ELEM_EMPTY`) and `cap` (unioned with `trace_depth` in the 48-byte `HeapObject`), storing homogeneous `int64`/`float64` lists as contiguous 8-byte arrays with `count = 0` (zero GC element tracing).
    - Added inline unboxed fast paths for `FOP_INDEX_SS`, `FOP_INDEX_SI`, `FOP_INDEX_EQ_SI_JF`, `FOP_PUT_SS`, `FOP_PUT_SI`, `FOP_APPEND_S`, `FOP_APPEND_I`, and `FOP_LIST_FAST`, plus geometric COW growth (`ELEM_EMPTY -> ELEM_I64/ELEM_F64`), transparent promotion back to `ELEM_SCALAR` on mixed-type writes, and `bb_list_get()` for formatting, `bytes()`, and file I/O.
  - **Non-moving segregated slab + out-of-band mark-bitmap GC (`src/bytecode/internal.h`, `src/vm/slots.h`, `src/vm/objects.c`, `src/vm/slots.c`, `src/vm/files.c`, `src/extensions/runtime.c`)**:
    - Shrunk `HeapObject` to 48 bytes (`_Static_assert(sizeof(HeapObject) == 48)`) and added 10 segregated 32 KiB non-moving `PoolSlab` size classes (`64, 80, 96, 112, 128, 160, 192, 256, 384, 512` bytes) indexed via an O(1) lookup table `bb_size_class`, covering small instances, boxed/unboxed lists, strings, bytes, open files, and native resources without moving objects or changing handle stability.
    - Implemented inline bump-pointer allocation (`bb_alloc_pooled_fast`) with monotonic bitmap-word recycling (`alloc_bits` / `scan_word`), out-of-band `mark_bits` marking, O(1) whole-slab bulk reclamation for empty finalizer-free slabs, 64-at-a-time bitwise word sweeping (`alloc_bits[w] & ~mark_bits[w]` with portable C17 `ctz64`/`popcount64`), and per-slab `has_finalizer` tracking via `bb_set_finalizer()`.
- Correctness validation:
  - Extended `tests/programs/vm_fastpath_semantics.bb` with unboxed `ELEM_EMPTY -> ELEM_I64/ELEM_F64` growth, COW aliasing, mixed-type promotion via `PUT`/`APPEND`, `bytes(int_list)`, and formatting checks.
  - `make test`: 28/28 selftest suites and 6/6 C unit tests passed (`unwind.bb`: 106 GC collections, 1,056 peak live bytes after sweep).
  - `make sanitize` (ASan + UBSan): 28/28 selftest suites and 6/6 C unit tests passed with zero errors or leaks.
  - `make test-cross-compiler`: 336/336 programs matched across GCC 15.2.0 and Clang in all 4 build profiles.
  - `BBVM_GC_STRESS=1`: passed on `vm_fastpath_semantics.bb` and `cow_ownership.bb`.
- Benchmark artifacts (full 11-language suite, GCC 15.2.0 `-O3 -DNDEBUG`, CPU affinity `4`, 9 rounds + 2 warmups + 3 memory runs, steady-state 6 warmups + 9 reps):
  - `benchmarks/optimization/opt10-compact-linux-x86_64{.json,.md,_summary.csv,_samples.csv,_memory.csv,_steady_samples.csv,_warmup_samples.csv}`
- Results:
  - Versus Optimization 9 (same `gcc -O3 -DNDEBUG` flags, 30 compute cells): standalone BBVM geomean **1.021x** faster (`1.27x` `startup`, `1.26x` `float_arith(100000)`, `1.12x` `matmul(48)` & `insertion_sort(512)`, `1.11x` `int_arith(500000)`, `1.09x` `rec_fib(24)`, `1.08x` `rec_fib(26)` & `string_build(8000)`); BlueBird source geomean **1.046x** all-30 / **1.052x** large-15 (`1.34x` `sieve(5000)`, `1.22x` `insertion_sort(512)`, `1.19x` `matmul(48)` & `startup`).
  - Real escaping-heap GC workloads (outside SRA): **1.83x** faster on 200k escaping objects + survivor retention (`57.72 -> 31.58 ms`) and **1.69x** faster on `tests/stress/unwind.bb` (`11.36 -> 6.73 ms`).
  - Cumulative versus Dec 22 cross-language baseline (`7d82234`): standalone BBVM geomean **80.54x** across all 30 compute cells and **100.52x** across the 15 large workloads (max **218.94x**); BlueBird source **77.41x** / **98.99x** (max **237.53x**).
  - Full 11-language E2E standings (all 30 compute cells geomean, ms): C `0.909`, Rust `1.094`, C++ `1.531`, LuaJIT `1.556`, Go `1.664`, **BBVM `2.109`** (#6 overall, #1 non-JIT interpreter), **BlueBird source `2.212`**, Lua 5.4 `4.562`, Java 25 `24.165`, CPython 3.14 `27.893`, Node.js 22 `73.482`.
  - Direct E2E wins for BBVM: **2/30 compute cells vs C** (`object_alloc` 100k & 200k; BlueBird source `1.476 ms` also beats C steady-state `1.509 ms` on `object_alloc(200000)`), **5/30 compute cells + startup vs Rust** (`sieve(2000)`, `object_alloc` 100k/200k, `gc_pressure` 150k/300k, `startup` `0.551 vs 0.672 ms`; BlueBird source wins 4/30 + `startup`), **9/30 vs C++**, **9/30 vs Go** (plus 4/30 vs Go steady-state), **7/30 vs LuaJIT**, **30/30 vs Lua 5.4** (`2.16x` E2E / `1.50x` vs large-15 steady), **30/30 vs Java/CPython/Node.js** (`13.23x` vs CPython E2E / `7.45x` vs large-15 steady).
  - Peak RSS: BBVM max RSS across all 31 workloads dropped from `2,440 KB` to **`1,956 KB`** (`-484 KB` on `sieve(5000)`, `-480 KB` on `matmul(48)`), lighter than Rust (`2,132 KB` max), LuaJIT (`3,008 KB`), Lua (`3,280 KB`), C++ (`4,060 KB`), and Go (`6,812 KB`); BlueBird source max RSS dropped from `2,816 KB` to **`2,332 KB`**.

## Optimization 11: Phase 1 minimal x86-64 baseline JIT with loop OSR and call tiering

- Baseline commit (Optimization 10): `5d2dcfa3f5ac5b1f2f6a8da4886ada035b8c667e`
- Candidate commit: `4b563282faab5e5689998c29b644607bb36e8304`
- Goal: eliminate interpreter dispatch overhead on hot loops and call trees via a zero-dependency, single-pass Linux x86-64 baseline JIT over `FastIns` with loop-backedge OSR, native JIT-to-JIT calls, strictly monotonic W^X executable pages, and exact deoptimization back to the portable C17 interpreter.
- Changes:
  - **Minimal x86-64 emitter & W^X arena (`src/vm/jit.h`, `src/vm/jit_x86_64.c`, `Makefile`)**:
    - Implemented a self-contained C17 x86-64 code emitter compiling `FastIns` directly into page-aligned `mmap(PROT_READ|PROT_WRITE)` buffers finalized via `mprotect(PROT_READ|PROT_EXEC)` (never `RWX`), freed cleanly in `bb_jit_free()` during `bb_free()`.
    - Pinned `slots`, `BBImage *`, `Frame *`, and `JitCtx *` in System V AMD64 callee-saved registers (`RBX`, `R12`, `R13`, `R14`) behind a shared C-to-JIT trampoline; emitted deduplicated 10-byte per-instruction deopt stubs that unwind `RSP` in O(1) and return `resume_pc` to `run_frames()` with the entire BlueBird `FrameSlab` call stack intact.
    - Emitted native x86-64 for integer/float arithmetic (with `jo` overflow and IEEE-754 finiteness guards), inline Barrett positive-constant modulo, NaN-safe float and integer comparisons/branches, fused loop counters, unboxed `ELEM_I64`/`ELEM_F64`/`ELEM_SCALAR` list indexing/mutation/in-place append, inline unique-owner string append, `CAST_I64`/`CAST_F64`, `LEN_S`, `SRA_NEW`/`SRA_LIST`, `GET_IC`/`SET_IC`, and inline `FrameSlab` push/pop + direct hardware `call`/`ret` for `CALL_FAST_1/2`, `SUB_CALL_1`, `RET_FAST`, `ADD_RET_FAST`, and `RET_NONE_FAST`.
    - Used paired 8-byte GPR moves (`copy_scalar_16`) instead of 16-byte `movdqu` to avoid x86-64 store-forwarding stalls after 8B+8B slot writes, and elided redundant `BOX`/header writes on in-place accumulator updates (`pc->a == pc->b`).
    - Gated behind `defined(__x86_64__) && defined(__linux__) && !defined(BB_NO_JIT)` with runtime opt-out `BBVM_NO_JIT=1`, leaving non-x86-64 targets (including ARM64 CI) on the portable C17 interpreter.
  - **Loop-backedge OSR & call-count tiering (`src/vm/slots.c`, `src/vm/slots.h`, `src/bytecode/internal.h`, `src/bytecode/image.c`)**:
    - Added `COLD_NOINLINE` `jit_try_enter()` hooks on loop backedges (`JIT_LOOP_THRESHOLD = 64`) and fast calls (`JIT_CALL_THRESHOLD = 16`), re-entering already-compiled functions immediately on the next backedge after temporary slow-path deopts.
- Correctness validation:
  - Extended `tests/programs/vm_fastpath_semantics.bb` with OSR (>64 iterations), recursive call tiering (>16 calls), mid-loop mixed-type list deopt, and `throw`/`catch` unwinding from JITted code.
  - `make test` (JIT enabled by default): 28/28 selftest suites and 6/6 C unit tests passed.
  - Differential parity (`build/bluebird` vs `BBVM_NO_JIT=1 build/bluebird`): **89/89** programs in `tests/programs/*.bb` matched bit-for-bit on stdout, stderr, and exit code.
  - `BBVM_GC_STRESS=1` (with JIT active) and `-DBB_NO_JIT` build: passed cleanly with zero warnings.
  - `make sanitize` (ASan + UBSan with JIT active): 28/28 selftest suites and 6/6 C unit tests passed with zero errors or leaks.
  - `make test-cross-compiler`: 336/336 programs matched across GCC 15.2.0 and Clang in all 4 build profiles.
- Benchmark artifacts (full 11-language suite, GCC 15.2.0 `-O3 -DNDEBUG`, CPU affinity `4`, 9 rounds + 2 warmups + 3 memory runs, steady-state 6 warmups + 9 reps):
  - `benchmarks/optimization/opt11-jit1-linux-x86_64{.json,.md,_summary.csv,_samples.csv,_memory.csv,_steady_samples.csv,_warmup_samples.csv}`
- Results:
  - Versus Optimization 10 (same `gcc -O3 -DNDEBUG` flags, 30 compute cells): standalone BBVM geomean **1.396x** faster all-30 and **1.511x** faster on large-15 (`1.97x` `iter_fib(20000)`, `1.91x` `nested_loops(600)`, `1.86x` `slot_pressure(100000)`, `1.78x` `array_ops(800)`, `1.71x` `call_overhead(500000)`, `1.60x` `gc_pressure(300000)`, `1.58x` `object_alloc(200000)`, `1.54x` `int_arith(500000)` / `matmul(48)` / `insertion_sort(768)`); BlueBird source geomean **1.339x** all-30 / **1.440x** large-15.
  - Cumulative versus Dec 22 cross-language baseline (`7d82234`): standalone BBVM geomean **112.47x** across all 30 compute cells and **151.85x** across the 15 large workloads (max **286.54x**); BlueBird source **103.65x** / **142.52x** (max **309.48x**).
  - Full 11-language E2E standings (all 30 compute cells geomean, ms): C `0.945`, Rust `1.143`, **BBVM `1.511` (#3 overall — ahead of C++, LuaJIT, and Go)**, C++ `1.601`, LuaJIT `1.631`, **BlueBird source `1.652` (#6 overall — ahead of Go)**, Go `1.749`, Lua 5.4 `4.696`, Java 25 `25.112`, CPython 3.14 `29.208`, Node.js 22 `77.413`.
  - Direct E2E wins for BBVM: **4/30 vs C** (`object_alloc` 100k/200k, `gc_pressure` 150k/300k, plus **2/30 vs C steady-state**), **7/30 + startup vs Rust** (`int_arith(500000)` `2.405 vs 2.474 ms`, `string_build` 8k/20k, `object_alloc` 100k/200k, `gc_pressure` 150k/300k, `startup` `0.648 vs 0.661 ms`, plus **2/30 vs Rust steady-state**), **16/30 + startup vs C++**, **17/30 + startup vs Go** (plus 4/30 steady), **20/30 + startup vs LuaJIT** (plus 2/30 steady), **30/30 vs Lua 5.4** (`3.11x` E2E / `2.37x` vs large-15 steady, 24/30 steady wins), **30/30 vs Java/CPython/Node.js** (`19.33x` vs CPython E2E / `12.10x` vs large-15 steady, 29/30 steady wins).
  - Peak RSS: BBVM max RSS across all 31 workloads is **`1,984 KB`** (`+28 KB` over Opt 10, still lighter than Rust `2,124 KB`, LuaJIT `3,032 KB`, Lua `3,332 KB`, C++ `4,064 KB`, Go `6,812 KB`); BlueBird source max RSS is `2,496 KB`.

## Optimization 12: Phase 2 x86-64 JIT loop specialization and register-passed numeric calls

- Baseline commit (Optimization 11): `a0ba056338564147ef6972b72d016a468b439278`
- Candidate commit: `f16befa`
- Goal: eliminate per-iteration slot tagging, memory slot traffic, repeated list header checks, SSE partial-register stalls, and `FrameSlab` push/pop overhead in hot loops and pure `int64` call trees without compromising exact overflow/finiteness/bounds/COW/exception semantics or portable non-x86 fallback.
- Changes:
  - **Pillar A — Loop preheader specialization & unboxed register cache (`src/vm/jit_x86_64.c`)**:
    - Added `find_fast_loops()`, `analyze_fast_loop()`, and `emit_fast_loop()` supporting both innermost and nested loops (up to 64 `FastIns`, weighted 16× for inner-loop uses).
    - Computed exact function-wide CFG backward liveness (`live_in` at loop header `L` and `live_out` across all exit targets) and forward acyclic/full `must_def`/`may_def` masks so only live, unambiguously initialized slots are register-cached and exit/deopt spill stubs materialize exact pre-op VM state.
    - Expanded `.fast_body_L` register allocation up to 12 GPRs (`R8..R11, RBP`, plus `RDI, R15` without calls, `RSI`/`RDX` when not clobbered by div/mod, and `R12..R14` saved once on entry and restored in exit/deopt stubs) plus `XMM2..XMM7` for `float64` variables and `XMM8..XMM15` for hoisted loop-invariant `float64` immediates.
    - Hoisted unboxed `ELEM_I64`/`ELEM_F64` list `items` pointer and `length` into pinned GPRs with `refs == 1` COW guards for mutated lists, falling back on preheader guard failure to the Phase 1 `.generic_L` native loop body (zero deopt ping-pong).
    - Replaced partial-update `movsd xmm, xmm` with zero-dependency `movapd` and emitted `xorpd` before `cvtsi2sd` to eliminate Alder Lake SSE false dependency chains; added full `XMM0..XMM15` REX encoding across SSE helpers.
  - **Pillar B — Pure `int64` register-passed fast calls (`src/bytecode/internal.h`, `src/vm/jit_x86_64.c`)**:
    - Added `Function.jit_i64_entry` (`can_compile_i64()` / `emit_i64_fast()`) using a zero-`FrameSlab` register ABI (`RDI`/`RSI` -> `RAX`, remaining call depth budget in `R15D`, `CF=1` abort on overflow/depth exhaustion for exact interpreter replay), with early base-case shortcut before stack frame allocation, straight-line `RAX`/`RDI` value forwarding to kill stack store-forwarding stalls, direct `call rel32` self-recursion, and preheader callee-pointer hoisting in hot loops.
  - **Collection iteration fast paths (`src/bytecode/internal.h`, `src/bytecode/verify.c`, `src/vm/slots.c`, `src/vm/jit_x86_64.c`)**:
    - Added `FOP_SNAPSHOT_SELF` for `BB_OP_SNAPSHOT` on `LIST`/`BYTES` and a fast `LIST` copy path in JIT `FOP_MOV_SS`, eliminating deopts in nested `for v in xs` loops.
- Correctness validation:
  - Extended `tests/programs/vm_fastpath_semantics.bb` with Phase 2 regression tests (hoisted `ELEM_I64`/`ELEM_F64` loops, COW alias fallback, float constant hoisting & casts, 10+ live-variable nested loops, `jit_i64_entry` loop/recursive calls, mid-loop `throw`/`catch` spill accuracy, and `for-in` snapshot/dict fallback).
  - `make test` (JIT enabled): 28/28 selftest suites and 6/6 C unit tests passed.
  - Differential parity (`build/bluebird` vs `BBVM_NO_JIT=1 build/bluebird`): **89/89** programs in `tests/programs/*.bb` matched bit-for-bit on stdout, stderr, and exit code, plus 5/5 exact stderr/exit-code parity checks on uncatchable mid-loop overflow, hoisted list OOB, float division-by-zero, `jit_i64_entry` overflow, and `MAX_DEPTH` aborts.
  - `BBVM_GC_STRESS=1` (JIT active) and `-DBB_NO_JIT` portable build: passed cleanly with zero warnings.
  - `make sanitize` (ASan + UBSan with JIT active): 28/28 selftest suites and 6/6 C unit tests passed with zero errors or leaks.
  - `make test-cross-compiler`: 336/336 programs matched across GCC 15.2.0 and Clang in all 4 build profiles.
- Benchmark artifacts (full 11-language suite, GCC 15.2.0 `-O3 -DNDEBUG`, CPU affinity `4`, 9 rounds + 2 warmups + 3 memory runs, steady-state 6 warmups + 9 reps):
  - `benchmarks/optimization/opt12-jit2-linux-x86_64{.json,.md,_summary.csv,_samples.csv,_memory.csv,_steady_samples.csv,_warmup_samples.csv}`
- Results:
  - Versus Optimization 11 (same `gcc -O3 -DNDEBUG` flags, 30 compute cells): standalone BBVM geomean **1.34x** faster all-30 (`1.511 -> 1.129 ms`) and **1.38x** faster on large-15 (`1.773 -> 1.283 ms`); estimated workload time (pure compute) sped up **`4.22x`** on `call_overhead(500000)` (`2.923 -> 0.693 ms`), **`3.10x`** on `rec_fib(26)` (`2.076 -> 0.669 ms`), **`3.04x`** on `array_ops(800)` (`1.176 -> 0.387 ms`), **`2.62x`** on `iter_fib(20000)` (`2.420 -> 0.924 ms`), **`2.07x`** on `insertion_sort(768)` (`0.709 -> 0.343 ms`), **`1.80x`** on `nested_loops(600)`, **`1.71x`** on `matmul(48)`, **`1.60x`** on `gc_pressure(300000)`, **`1.40x`** on `slot_pressure(100000)`, **`1.37x`** on `collatz(4000)`, and **`1.32x`** on `float_arith(200000)` & `sieve(5000)`; BlueBird source geomean **1.29x** all-30 (`1.652 -> 1.283 ms`) / **1.33x** large-15 (`1.902 -> 1.434 ms`).
  - Cumulative versus Dec 22 cross-language baseline (`7d82234`): standalone BBVM geomean **150.46x** across all 30 compute cells and **209.82x** across the 15 large workloads (max **342.66x** on `iter_fib(20000)`); BlueBird source **133.44x** / **189.06x** (max **316.68x** on `gc_pressure(300000)`).
  - Full 11-language E2E standings (all 30 compute cells geomean, ms): C `0.920`, Rust `1.100`, **BBVM `1.129` (#3 overall — within 2.6% of Rust)**, **BlueBird source `1.283` (#4 overall — ahead of LuaJIT, C++, and Go)**, LuaJIT `1.554`, C++ `1.561`, Go `1.695`, Lua 5.4 `4.497`, Java 25 `24.199`, CPython 3.14 `27.860`, Node.js 22 `73.728`.
  - Direct E2E wins for BBVM: **4/30 vs C** (`object_alloc` 100k/200k, `gc_pressure` 150k/300k, plus **2/30 wall < steady / 5/30 est < steady**), **9/30 + startup vs Rust** (`array_ops(400)`, `float_arith(100000)`, `matmul(48)` `0.988 vs 1.092 ms`, `nested_loops(600)` `1.076 vs 1.282 ms`, `slot_pressure(50000)`, `object_alloc` 100k/200k, `gc_pressure` 150k/300k, `startup` `0.630 vs 0.649 ms`, plus **3/30 wall < steady / 5/30 est < steady**), **28/30 + startup vs LuaJIT** (`8/30` est < steady, including `4.0x` faster on `rec_fib(26)`), **29/30 + startup vs C++**, **29/30 + startup vs Go**, **30/30 vs Lua 5.4** (`3.98x` E2E / `3.12x` vs large-15 steady, `29/30` est < steady), **30/30 vs Java/CPython/Node.js** (`24.67x` vs CPython all-30 E2E / `27.20x` large-15 E2E / `15.23x` vs large-15 steady, `30/30` est < steady).
  - Peak RSS: BBVM max RSS across all 31 workloads is **`2,132 KB`** (still lighter than Rust `2,136 KB`, LuaJIT `3,104 KB`, Lua `3,400 KB`, C++ `4,044 KB`, Go `6,812 KB`); BlueBird source max RSS is `2,668 KB`.
