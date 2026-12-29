# Cross-language benchmark methodology

This document defines the reproducible protocol behind the expanded Phase II
cross-language benchmark suite in [`benchmarks/cross-language/`](cross-language/)
and the recorded dataset in
[`benchmarks/results/cross-language-expanded-linux-x86_64.*`](results/).
It also records the methodology audit that separates this dataset from the
preserved Phase I dataset and from the older BlueBird-versus-CPython suite.

Three datasets in this repository use different boundaries and must not be
mixed in a single comparison:

| Suite | Files | Modes | Status |
|---|---|---|---|
| Expanded cross-language (Phase II) | `benchmarks/results/cross-language-expanded-linux-x86_64.*` | 11: BlueBird source, BBVM image, C, C++, Rust, Go, Java, Node.js, Lua 5.4, LuaJIT, CPython | Current primary dataset; visualizations and dashboard are generated from it |
| Cross-language baseline (Phase I) | `benchmarks/results/cross-language-linux-x86_64.*` | 7 available modes (Go/Java/Lua/LuaJIT were unavailable) | Preserved unchanged as a historical, methodologically distinct run |
| Legacy BlueBird-versus-CPython | `benchmarks/README.md`, `benchmarks/linux-x86_64.json`, `tools/compare.py` | BlueBird source, BBVM, CPython, CPython `-S` | Preserved unchanged in `benchmarks/README.md` |

## Scope and integrity rules

- BlueBird's compiler, bytecode verifier, VM and garbage collector are not
  modified for benchmarking. No benchmark-specific optimization or language
  semantic change is introduced.
- Every published number comes from an actual successful execution recorded by
  the harness in JSON and CSV. No value is estimated, interpolated, copied from
  another machine or fabricated. If a cell fails or a toolchain is missing it
  is recorded with a status and reason, not silently omitted.
- All workloads are implemented only where BlueBird can execute the same
  algorithm correctly. All 16 workload entries in this suite (the 15
  computation categories plus a startup baseline) pass BlueBird correctness
  checks at every configured size.
- Unfavorable results, including workloads where every other tested language
  is faster than BlueBird, remain in the tables, raw data, graphs and dashboard.
- No competitor is intentionally handicapped. Natural language/runtime
  representations are used; residual compiler/JIT optimizations are disclosed
  below rather than hidden or "fixed" by distorting implementations.
- Every recorded sample is retained. Outliers are displayed with Tukey flags
  in the visualizer but are never silently removed from statistics or plots.

## Phase II methodology audit and changes from Phase I

The Phase I baseline was measured earlier on this machine with seven modes
(BlueBird source, BBVM, C, C++, Rust, Node.js, CPython), logical CPU 2, a
BlueBird build with `-O2 -g`, and fresh-process wall time only. Go, Java, Lua
and LuaJIT toolchains were absent then. Its files remain unchanged under
`cross-language-linux-x86_64.*` and are not comparable cell-for-cell with the
expanded dataset.

Phase II audited the measurement boundary and changed the protocol as follows:

1. **All requested modes covered.** Equivalent Go, Java and Lua 5.4
   implementations were added for all 16 workloads; LuaJIT reuses the same Lua
   sources. Together with the preserved BlueBird, BBVM, C, C++, Rust, Node.js
   and CPython implementations, all 11 execution modes are now measured and
   validated.
2. **Release BlueBird build recorded.** The expanded run used
   `make clean && make CC=cc CFLAGS="-O3 -DNDEBUG"`, with the resulting
   `build/bluebird` and `build/bbvm` binaries. The flags are stored in the
   dataset metadata. No BlueBird source code was changed.
3. **CPU topology and affinity recorded.** The expanded run pinned every
   child process to logical CPU 4, a performance-class P-core (physical core
   8, maximum 4,700,000 kHz) on the 12th Gen Intel Core i7-12700H. The
   complete per-logical-CPU topology and selected class are stored in the JSON
   environment record. This differs from Phase I's CPU 2 pin; absolute values
   from the two runs should not be mixed.
4. **Direct steady-state measurement added.** Warm-up and measured workload
   invocations now run in the same process for C, C++, Rust, Go, Java, Node.js,
   Lua 5.4, LuaJIT and CPython. This avoids process startup, interpreter
   loading and one-time JIT tier-up in the steady-state metric. BlueBird
   source and BBVM cannot access an in-process clock, argv or environment
   without changing language/VM semantics, so their steady-state cells are
   honestly recorded as `unsupported` rather than estimated by subtraction.
5. **JIT warm-up curves recorded.** Six timed warm-up batch iterations are
   emitted by the same process immediately before the nine measured
   repetitions and are preserved in JSON/CSV. The warm-up curves are plotted
   for Java, Node.js and LuaJIT. Warm-up is never carried across separate
   processes.
6. **Compilation, startup, end-to-end and steady boundaries separated.**
   Compilation (`compile_ns`), process startup (`startup` workload),
   fresh-process end-to-end time, direct in-process steady-state time and peak
   RSS are recorded separately. Subtracting the startup median remains only a
   derived CSV column (`estimated_workload_ms`) and is not treated as a
   steady-state measurement.
7. **Short native-workload noise audited.** Native AOT end-to-end cells are
   often close to their process-startup floor, so their e2e coefficients of
   variation are high. The report treats direct steady-state timings as the
   primary compute comparison where available, keeps raw samples, plots log
   axes, and adds confidence intervals, CV and outlier markings.
8. **Numeric, allocation and GC semantics audited.** C/C++ use
   `-ffp-contract=off` and no fast-math; integer/float ranges and operation
   orders are matched; C/C++/Rust allocation helpers are marked noinline to
   prevent elimination; steady native loops use compiler barriers/volatile
   sinks; Java/Go use volatile/global sinks. Residual optimizations that still
   occur are documented under "Residual language/runtime optimizations".
9. **Independent verification and cross-checks.** Every implementation and
   size is checked against independent Python reference outputs. The
   visualizer validates dataset schema, recomputes statistics and RSS from raw
   samples, and cross-checks the adjacent summary CSV.

## Available toolchains and targets

The harness probes each target language before running:

| Target | Implementation in this suite | Probe | Version in recorded expanded run |
|---|---|---|---|
| BlueBird source | `benchmarks/cross-language/*/*.bb` | `build/bluebird` | self-built release, Git `7d82234` |
| BlueBird portable image | Same `.bb`, built with `--release --strip` | `build/bbvm` | same release build |
| C | `*.c`, GCC C17, `-O3` | `gcc` | GCC 15.2.0 |
| C++ | `*.cpp`, G++, C++17, `-O3` | `g++` | G++ 15.2.0 |
| Rust | `*.rs`, `rustc`, `-C opt-level=3` | `rustc` | rustc 1.100.1 |
| Go | `*.go`, `CGO_ENABLED=0 go build -trimpath -ldflags="-s -w"` | `go` | go1.26.8 linux/amd64 |
| Java | `*.java`, `javac -d CLASSES FILE.java`, default JVM flags | `javac` + `java` | OpenJDK 25.0.5.1 |
| JavaScript | `*.js`, Node.js (V8 JIT) | `node` | v22.22.1 |
| Lua 5.4 | `*.lua` | `lua5.4`/`lua5.3`/`lua` | Lua 5.4.8 |
| LuaJIT | Reuses `*.lua` | `luajit` | LuaJIT 2.1.1761786044 |
| Python | `*.py`, CPython | `python3` / harness interpreter | CPython 3.14.4 (`/usr/bin/python3`) |

All 11 targets were present and measured in the expanded run. The runner
retains toolchain discovery and explicit `skipped`/`unsupported`/`failed`
handling so a future environment with a missing toolchain is recorded rather
than silently dropped. Java runs with the JVM defaults (no custom heap/GC/JIT
flags), and Node.js, Lua, LuaJIT and CPython run with their default
interpreter settings; no system packages were installed by the harness.

## Hardware and software requirements

- Linux x86-64 (or another Linux host; the harness uses `/proc`,
  `os.wait4`, `os.sched_setaffinity` and GNU `time`).
- GNU Make and a C17 compiler for BlueBird itself.
- Python 3 to run the harness.
- The competing toolchains above, installed separately.
- GNU time (`/usr/bin/time`) for accurate peak-RSS measurement. If it is
  absent, the harness falls back to direct `wait4` `ru_maxrss`; that fallback
  can inherit the Python harness's page footprint as a floor and is labelled
  in the JSON/CSV `method` field. All expanded cells used
  `gnu_time_maxrss_kb`.
- A quiet machine and a fixed logical CPU, e.g. CPU 4, to reduce scheduling
  noise. Close concurrent workloads before recording results. CPU frequency
  scaling and OS scheduling still contribute noise; the harness does not
  change governor or kernel settings.

Recorded expanded environment: Ubuntu 26.04.1 LTS, kernel
`7.0.0-48-generic`, x86-64, Intel Core i7-12700H, 15,525,792 KiB RAM,
logical CPU affinity `[4]` (performance class, physical core 8, max
4,700,000 kHz), GCC/G++ 15.2.0, Rust 1.100.1, Go 1.26.8, OpenJDK 25.0.5.1,
Node.js v22.22.1, Lua 5.4.8, LuaJIT 2.1.1761786044, CPython 3.14.4,
BlueBird commit `7d822343820699daddc8cd8a394d64b163e23980` on local branch
`experiment/cross-language-benchmarks` (working tree dirty because benchmark
additions were uncommitted at measurement time).

## Workloads and sizes

Each workload directory contains equivalent implementations in BlueBird, C,
C++, Rust, Go, Java, Node.js, Lua and Python (LuaJIT reuses `.lua`):
`<workload>.bb/.c/.cpp/.rs/.go/.java/.js/.lua/.py`. Parameterized
non-BlueBird programs accept an optional integer argument (the checked-in
default is the larger size). BlueBird has no program-argument facility, so its
source contains a named top-level constant (`N`, `REPS` or `ROUNDS`) that the
harness substitutes into a temporary source copy for each requested size. The
algorithms, inputs and outputs are otherwise identical.

| Workload | What it measures | Parameter and sizes | Independent expected result |
|---|---|---|---|
| `startup` | Process/interpreter loading and teardown | none | `ready` |
| `int_arith` | 64-bit integer LCG and modular accumulation | `N` = 250,000; 500,000 | runner reference `ref_int_arith` |
| `float_arith` | Dependent IEEE-754 double arithmetic and division | `N` = 100,000; 200,000 | `ref_float_arith` |
| `iter_fib` | Repeated iterative Fibonacci F(47) | `REPS` = 10,000; 20,000 | `ref_iter_fib` |
| `rec_fib` | Naive non-memoized recursive Fibonacci | `N` = 24; 26 | `ref_rec_fib` |
| `sieve` | Sieve of Eratosthenes, prime count through N | `N` = 2,000; 5,000 | `ref_sieve` |
| `array_ops` | Build array, filter odds, reverse copy, traverse | `ROUNDS` = 400; 800 (array length fixed 512) | `ref_array_ops` |
| `matmul` | Flat-array dense square matrix multiply | `N` = 32; 48 | `ref_matmul` |
| `call_overhead` | Loop calling a trivial two-argument function | `N` = 250,000; 500,000 | `ref_call_overhead` |
| `string_build` | Append `"12"` N times, then scan digits | `N` = 8,000; 20,000 | `ref_string_build` |
| `object_alloc` | Allocate two-field objects/aggregates and consume fields | `N` = 100,000; 200,000 | `ref_object_alloc` |
| `gc_pressure` | Allocate/discard four-element lists/arrays (managed GC pressure) | `N` = 150,000; 300,000 | `ref_gc_pressure` |
| `insertion_sort` | Insertion sort of deterministic pseudo-random input | `N` = 512; 768 | `ref_insertion_sort` |
| `collatz` | Collatz step search, branch-heavy | `N` = 2,000; 4,000 (starts 1..N-1) | `ref_collatz` |
| `nested_loops` | N x N nested arithmetic loop | `N` = 400; 600 | `ref_nested_loops` |
| `slot_pressure` | Eight chained locals updated per iteration | `N` = 50,000; 100,000 | `ref_slot_pressure` |

The expected outputs are computed by independent Python reference functions in
`tools/benchmark_suite.py` (not imported from the benchmarked `.py` files).
Every implementation at every size must produce the exact reference bytes on
stdout, empty stderr (except the strict `BENCH_*` lines in steady mode), and
exit status 0 before its measurements are kept.

### Numeric and algorithmic equivalence

- Integer workloads use signed 64-bit values where the language has fixed
  widths. Inputs and intermediate values stay below 2^53 on the JavaScript
  path so that `Number` arithmetic is integer-exact. Python uses arbitrary
  precision but its inputs stay in the same range. BlueBird's default integer
  type is checked signed 64-bit; no workload overflows it. Go and Java use
  explicit 64-bit types; Lua/LuaJIT implementations are validated against the
  same exact reference outputs.
- Floating-point workloads use binary64 values and the same operation order in
  every language. C and C++ use `-ffp-contract=off` and no fast-math so the
  compiler does not fuse or reassociate operations. Output is a truncated
  integer so locale/formatting differences in decimal printing do not affect
  comparison.
- C, C++, Rust, Go, Java, Node.js, Lua and Python prevent result dead-code
  elimination by printing a checksum derived from the computation.
  `call_overhead` and its recursive counterpart mark the callee no-inline
  where the language supports it (`__attribute__((noinline))`,
  `#[inline(never)]`, Go `//go:noinline`); V8 may still inline in JavaScript,
  which is a documented limitation. Java relies on call sites being
  non-trivial and on a volatile sink; JIT inlining remains a documented
  limitation.
- Object and allocation workloads in C, C++, Rust and Go allocate through
  noinline helpers returning heap objects/arrays (`malloc`/`new`/`Box`/
  `Vec`), preventing compiler elimination of the allocation while keeping the
  algorithm equivalent to BlueBird's GC objects, Python/JavaScript heap
  objects and Java's `new Point`/`new long[]` (partly kept alive by a volatile
  blackhole reference).
- BlueBird collections are value-semantic and collection writes copy/replace
  backing storage; its strings are immutable and concatenated by allocation.
  Those are real costs of the current BlueBird runtime and are not bypassed or
  optimized away. C/C++/Rust/Python/JavaScript/Lua/Java/Go use their natural
  string and collection representations; Python's `object_alloc` uses a
  field-only class with `__slots__`, avoiding a per-instance `__dict__` and
  matching the fixed fields of the other implementations. Consequently this is
  a comparison of the languages and runtimes as implemented, not a claim that
  every operation has identical constant factors.
- No BlueBird feature beyond the verified executable subset in
  `docs/language/README.md` is assumed. All source files were executed and their
  outputs checked against the independent references in both end-to-end and
  steady-state modes.

## Residual language/runtime optimizations

The harness does not handicap any compiler or JIT. Outputs are preserved, and
optimizations that survive the safeguards are documented:

- **Rust `iter_fib`:** the fixed 47-step iterative Fibonacci inner recurrence
  is constant-folded by LLVM at `-C opt-level=3` into a constant (F(47) =
  2,971,215,073), as confirmed by disassembly during verification. Its steady
  time therefore measures the repeated accumulation/modulo loop rather than
  the 47-step recurrence, making Rust much faster than C/C++/Go in that
  specific steady cell. The source algorithm was not changed.
- **Node.js and LuaJIT allocation workloads:** the natural non-escaping
  object/table allocations in `object_alloc` and `gc_pressure` are consistent
  with V8 escape analysis/allocation elimination and LuaJIT allocation sinking.
  Their steady times are far below C/C++/Rust/Go/Java/CPython for those cells.
  No source-level removal of allocations was introduced to handicap or favor
  them.
- **Java JIT:** HotSpot optimizes loops and allocation paths (for example fast
  TLAB allocation and loop reductions); Java `object_alloc` and
  `gc_pressure` keep objects reachable through a static volatile `blackhole`
  field so whole-object elimination is not the explanation there. JIT
  optimization still affects other steady cells and contributes to the
  warm-up curves and occasional late-compilation spikes noted below.
- **V8 inlining:** Node.js may inline the `call_overhead` helper; its
  steady-state call timing is correspondingly optimized.
- **JIT warm-up stability:** the same-process protocol records six timed
  warm-up batch iterations before nine measured repetitions. Warm-up curves
  show first-iteration slowdowns for Java/Node.js/LuaJIT on several workloads.
  In a few very short cells, late JIT compilation/deoptimization still appears
  inside measured repetitions (e.g. Java `insertion_sort` N=512 has one
  measured repetition at 0.366 ms against a 0.0148 ms median; Node.js `sieve`
  N=2000 has two ~0.015–0.018 ms repetitions against a 0.0076 ms median). All
  samples are retained, outliers are marked, the median is reported, and
  this remains a documented limitation of a fixed six-iteration warm-up.
- **C/C++ binary-size / auto-vectorization:** allowed under `-O3`; no
  hand-written vectorization or language-specific shortcuts are added.

## Measurement boundaries

The harness keeps the following quantities distinct:

1. **Compilation time (`compile_ns` / `compile_ms`).** Ahead-of-time
   artifacts are built once outside the timed runs: C (`gcc -O3 -std=c17
   -ffp-contract=off -Wall -Wextra`), C++ (`g++ -O3 -std=c++17
   -ffp-contract=off -Wall -Wextra`), Rust (`rustc -C opt-level=3 -C
   debuginfo=0`), Go (`env CGO_ENABLED=0 go build -trimpath
   -ldflags="-s -w" -o BIN FILE.go`), Java (`javac -d CLASSES FILE.java`,
   default JVM flags at run time) and the BlueBird BBVM image
   (`build/bluebird build FILE.bb --release --strip -o IMAGE.bbc`). For
   BlueBird source mode the harness separately times
   `build/bluebird check FILE.bb` (front end + verifier) and records it as
   compile time; the source run itself also compiles and verifies in-process.
   Script runtimes (Node.js, Lua, LuaJIT, CPython) have no separate compilation
   step.
2. **Process startup latency (`startup` workload).** A minimal program prints
   a fixed token; median fresh-process time is the startup baseline for that
   implementation. It is reported separately and used only in the CSV's
   derived `estimated_workload_ms`.
3. **End-to-end execution time (`wall_median_ms`).** Each measured sample
   launches a fresh child process and starts a monotonic nanosecond timer
   immediately before process creation, stopping after the child exits. It
   includes process spawn, dynamic loader/runtime initialization, interpreter
   compilation/JIT warm-up, BlueBird source compilation when applicable,
   workload execution, output write and teardown. The child's stdout and
   stderr go to temporary files, captured after exit, and both exit status and
   every output byte are checked. This is intentionally the user-visible
   command latency boundary, not isolated VM throughput.
4. **Direct steady-state workload time (`steady_median_ms`).** For every
   capable implementation, a single process runs warm-up iterations and then
   measured repetitions of the workload call. A separate one-call calibration
   process (1 warm-up, 1 repetition, batch=1) estimates per-call duration only
   to choose the batch size:
   `batch = ceil(30 ms / calibration_per_call_ns)`, clamped to `[1, 100000]`.
   The actual measured process is then launched with
   `WARMUP=6, REPS=9, BATCH=batch`; all six warm-up batch iterations and all
   nine measured batch repetitions execute in that **same** process, emit
   `BENCH_WARMUP_NS` / `BENCH_REP_NS` raw batch totals on stderr, and are
   validated (exact stdout, line count/prefix/integers, exit status 0). The
   reported per-workload steady time is `raw_batch_ns / batch / 1e6` ms; raw
   batch totals and warm-up samples are preserved in JSON/CSV. The calibration
   process is not used for timing. Subtracting the separate startup median is
   **not** a substitute for this direct measurement.
   - Clocks: C `clock_gettime(CLOCK_MONOTONIC)`, C++
     `std::chrono::steady_clock`, Rust `std::time::Instant`, Go
     `time.Now()/time.Since`, Java `System.nanoTime()`, Node.js
     `process.hrtime.bigint()`, CPython `time.perf_counter_ns()`; Lua 5.4 and
     LuaJIT use `os.clock()`, which is process CPU time rather than wall
     monotonic time. All workloads are single-threaded CPU-bound compute, but
     this clock-source difference is a documented limitation.
   - BlueBird source and BBVM **cannot** be measured steadily here: they have
     no in-process monotonic clock, argv or environment access, and adding any
     would change language/VM semantics and is prohibited for benchmarking.
     Their steady status is `unsupported` with that explicit reason; the
     `startup` workload's steady status is `not_applicable` because it has no
     in-process compute phase.
5. **Peak RSS (`rss_peak_kb`, `rss_median_kb`).** Measured in three separate
   validated launches wrapped with GNU `time -f %M`, which reports the
   child's maximum RSS in KiB without the Python harness's own RSS polluting
   the child floor. Each value is preserved in JSON and `_memory.csv`; the
   summary reports max and median. Memory includes runtime/loading overhead
   and, for BlueBird source, compiler memory. For BlueBird BBVM it includes
   only the standalone runtime. It is resident peak, not virtual memory or
   allocator arenas.
6. **Throughput.** Derived in CSV, visualizer and dashboard from measured
   boundaries: workload parameter units per fresh-process wall second
   (`param_per_wall_sec`), per derived net workload second
   (`param_per_workload_sec`, using `estimated_workload_ms`), and per direct
   steady-state second (`steady_param_per_sec`, only when steady status is
   `ok`). Workload units are defined in `manifest.json` and the table above.

### Warm-up, ordering, and repetitions

For each workload-size cell, every available implementation gets:

- one dedicated correctness run (output, stderr and exit status checked),
- two unrecorded end-to-end warm-up launches (also validated),
- three unrecorded GNU-time-wrapped memory launches (also validated),
- nine measured fresh-process launches in randomized per-round order
  (`random.Random(47)` seed),
- one separate steady calibration process (where applicable),
- one steady-state process with six warm-up iterations and nine measured
  repetitions in the same process (where applicable).

End-to-end warm-up launches warm operating-system file caches; because each
timed sample is a fresh process, they do **not** carry warmed JIT state across
samples. For V8/Node.js, Java JIT and LuaJIT, JIT tier-up inside each measured
fresh process is therefore included in the cold-process wall time. The direct
steady-state process provides the in-process warmed measurement separately.

All launches run sequentially under the pinned CPU affinity (`--cpu 4` in the
recorded expanded run; no concurrent benchmark processes are started by the
harness). Each measurement has a 120-second timeout; timeout, crash, non-empty
stderr (outside the steady protocol), or any output mismatch fails that cell
and preserves the reason in the raw JSON and summary CSV.

## Statistics, visualizations and offline dashboard

For each successful cell the harness reports:

- median, mean, minimum, maximum and sample standard deviation of wall time in
  milliseconds (raw nanosecond samples retained), and the same statistics for
  batch-normalized steady-state time where measured,
- peak (`max`) and median observed `ru_maxrss` in KiB across the memory runs,
- compilation time in milliseconds where applicable,
- process startup median from the `startup` workload and derived
  `estimated_workload_ms`,
- relative performance against BlueBird source
  (`bluebird_source_median_ms / implementation_median_ms`; greater than 1
  means faster than BlueBird source at the same boundary) and against CPython
  in end-to-end and steady-state modes where available,
- throughput as workload parameter units per wall second, per derived
  workload second, and per steady-state second where measured.

Medians are the primary reported statistic in the generated Markdown tables.
No outlier is removed; the CSV and JSON let an independent reviewer recalculate
every summary.

The reusable visualizer and dashboard generator
([`../tools/visualize_benchmarks.py`](../tools/visualize_benchmarks.py),
run with dependencies installed via `python3 -m pip install -r tools/requirements.txt`) reads actual
recorded JSON or summary CSV, validates schema 2, recomputes raw-vs-statistics
consistency and cross-checks the adjacent summary CSV, and never hardcodes
measured values. It generates 22 deterministic PNG + SVG static figures under
`benchmarks/results/graphs/` and a single self-contained
offline `benchmarks/results/dashboard.html`:

- execution comparisons, BlueBird/CPython-relative heatmaps, throughput,
  scaling, work categories, geometric-mean speedups, per-workload rankings,
  BlueBird-vs-BBVM, startup, compile time, cold-vs-steady scatter, JIT
  warm-up curves, memory heatmap/scatter, box plots, variability/CV, raw
  samples, outlier marking, confidence intervals and summary comparisons;
- log axes where ratios/spans require them; CVD-safe consistent colors
  (BlueBird blue `#1F6FEB`, related violet `#7C3AED` + hatching for BBVM,
  distinct per-language colors); light/dark readability for the dashboard;
- dashboard controls for timing metric (end-to-end/steady), workload, size,
  baseline, implementation selection, theme toggle, table search/sort/filter,
  row detail inspection and tooltips. Plotly.js and the dataset are embedded
  inline; there are no CDNs, external scripts/fonts or network asset
  requests;
- statistics panels compute 95% mean confidence intervals (Student-t) and
  Tukey 1.5×IQR outlier flags in addition to medians; Tukey flags are visual
  marks only and never remove samples;
- geometric mean ratios aggregate speedups across the 30 computational
  workload/size cells (15 workloads × 2 sizes; `startup` excluded) and are
  labelled with their cell count; missing/unsupported/failed cells are
  excluded only from plots needing successful measurements and remain visible
  in the data table.

Regenerate deterministic outputs from the repository root:

```sh
python3 tools/visualize_benchmarks.py \
  --input benchmarks/results/cross-language-expanded-linux-x86_64.json \
  --output-dir benchmarks/results/graphs \
  --dashboard benchmarks/results/dashboard.html
```

Other dataset paths (including the preserved Phase I JSON, or a summary CSV
without raw samples) are accepted via `--input`; missing/unsupported cells are
handled gracefully, and missing raw samples cause only raw-sample plots to be
skipped. The generator uses no RNG and fixes matplotlib SVG metadata/hashsalt
so repeated runs produce identical files. Open
`benchmarks/results/dashboard.html` directly in a browser; it requires no
server or network connection.

## Exported files

For expanded prefix `PREFIX = benchmarks/results/cross-language-expanded-linux-x86_64`:

- `PREFIX.json`: schema-2 environment, topology/affinity, versions, toolchains,
  BlueBird release build flags, methodology, manifest, per-implementation
  statuses/reasons, raw end-to-end `samples_ns`, `rss_kb`, steady raw
  `warmup_samples_ns`/`samples_ns`/`batch`, calibration values and computed
  statistics.
- `PREFIX_summary.csv`: one row per workload/size/implementation with status,
  reason, end-to-end stats, RSS, startup/derived time, relative ratios,
  throughput, compile time, steady status/batch/warmups/reps/stats and
  steady ratios/throughput.
- `PREFIX_samples.csv`: one row per measured end-to-end launch.
- `PREFIX_memory.csv`: one row per memory measurement launch and method.
- `PREFIX_steady_samples.csv`: one row per measured steady batch repetition
  with raw batch ns and per-workload ns.
- `PREFIX_warmup_samples.csv`: one row per timed steady warm-up iteration.
- `PREFIX.md`: generated tables and status counts.
- `PREFIX.log`: console log of the expanded run.
- Preserved Phase I files: `cross-language-linux-x86_64.{json,md,log}` and
  `_summary.csv`, `_samples.csv`, `_memory.csv`. Preserved legacy files:
  `benchmarks/linux-x86_64.json`, `benchmarks/*.bb`, `benchmarks/*.py`,
  `tools/compare.py`, `tools/measure.sh`.

## Reproducing the recorded expanded run

From the repository root, with the toolchains installed and the BlueBird release
build in place:

```sh
make clean
make CC=cc CFLAGS="-O3 -DNDEBUG"
python3 tools/benchmark_suite.py --list
python3 tools/benchmark_suite.py --cpu 4 --rounds 9 --warmups 2 --memory-runs 3 \
  --steady-warmups 6 --steady-reps 9 --steady-target-ms 30 \
  --output-prefix benchmarks/results/cross-language-expanded-linux-x86_64
```

Then regenerate graphs and dashboard with the command in the previous section.
If CPU 4 is unavailable or busy, choose another fixed performance-class CPU
and record the resulting topology/affinity from the JSON. To reproduce a
smaller subset or a custom size:

```sh
python3 tools/benchmark_suite.py --workloads int_arith,matmul \
  --languages bluebird,bbvm,c,cpp,rust,go,java,node,lua,luajit,python \
  --rounds 5 --warmups 2 --memory-runs 1 \
  --output-prefix /tmp/bluebird-subset

python3 tools/benchmark_suite.py --workloads int_arith \
  --size int_arith=100000 --languages all --rounds 3 --warmups 1 --memory-runs 1 \
  --output-prefix /tmp/bluebird-size-check

python3 tools/benchmark_suite.py --workloads int_arith,matmul \
  --languages all --rounds 1 --warmups 0 --memory-runs 0 --skip-steady \
  --output-prefix /tmp/bluebird-smoke
```

To re-run repository tests and the preserved legacy comparison:

```sh
make CC=cc CFLAGS="-O3 -DNDEBUG" test
taskset -c 4 python3 tools/compare.py --json build/timings.json
sh tools/measure.sh
```

## Interpretation and limitations

- **Boundaries are not interchangeable.** End-to-end medians describe
  user-visible fresh-process latency including startup/compile/JIT tier-up;
  steady-state medians describe an in-process warmed compute invocation.
  BlueBird source/BBVM steady-state values cannot be measured under the
  current language/VM semantics and must not be inferred by subtracting
  startup from end-to-end medians.
- **Single recorded run, single machine.** All expanded numbers come from one
  local run pinned to one P-core of one i7-12700H on one Linux installation.
  CPU frequency scaling, scheduling interruption, thermal state, kernel and
  toolchain versions affect results; this is not a cross-machine or universal
  ranking.
- **Short native/AOT cells and noise.** C/C++/Rust/Go end-to-end times are
  often near the 0.37–0.76 ms process-startup floor. Their e2e CVs are
  correspondingly high and small e2e differences among them are not reliable
  throughput signals. Direct steady-state timings are the better compute
  comparison, while still subject to batch calibration limits and timer
  resolution at microsecond scale.
- **JIT behavior.** Java, Node.js and LuaJIT warm-up curves are included.
  Six warm-up iterations do not eliminate every late tier-up or deoptimization
  spike in very short cells (see residual optimizations above); median
  summaries and raw samples let readers inspect this. Default JVM/Node/LuaJIT
  flags are used, so JIT compilation, GC selection and tiering defaults are
  part of each runtime's measured behavior.
- **Lua clock boundary.** Lua 5.4 and LuaJIT steady timings use `os.clock()`
  (process CPU time), unlike the monotonic wall clocks of the other steady
  modes. For these CPU-bound single-threaded loops the distinction is small
  but it is not an identical clock source.
- **Representation and language semantics differ.** BlueBird uses
  value-semantic collections, immutable strings and a nonmoving mark-and-sweep
  GC; C/C++/Rust/Go use native/manual representations; Python/JavaScript/Lua/
  Java use managed objects/arrays/tables; Python `object_alloc` uses
  `__slots__`; Java keeps its allocations reachable through a volatile
  blackhole field. The suite
  compares the languages/runtimes as implemented, not identical
  micro-operations with equal constant factors.
- **Memory.** Peak RSS includes runtime/compiler loading overhead and (for
  Java/Go/Node) heap reservation expansion; it is not a measure of live heap
  bytes or allocation throughput. Java/Node baseline RSS is tens of MiB, while
  BlueBird/BBVM/C/C++/Rust/Lua/LuaJIT remain a few MiB in these workloads.
- **Preserved Phase I is not merged into Phase II.** Phase I used different
  flags, CPU pinning and available modes and did not directly measure steady
  state. Its numbers remain available for history only; final conclusions use
  the expanded dataset.

## Collecting new results

Use a clean checkout for repository output. The runner checks Git status before
creating the output directory. For local experiments, set an external
`--output-prefix` and retain the dirty flag in the JSON. Keep the generated
JSON, CSV and report together and regenerate them as a set when inputs change.
The historical tables above describe their original runs. New defaults use
21 launches, 21 steady samples and three RSS runs. Lua and LuaJIT steady
samples measure CPU time, so the report omits their wall-time ratios to Python.

Before publication the harness substitutes `<repo>/`, `<build>/` and
`<home>/` for checkout, temporary compilation and home directory prefixes in
the JSON, CSV files and Markdown. These placeholders describe the original
run environment and can be replaced with local paths when replaying commands.
