# Cross-language benchmark workloads

Each subdirectory is one workload from [`manifest.json`](manifest.json).
Equivalent implementations are named `<workload>.bb`, `.c`, `.cpp`, `.rs`,
`.go`, `.java`, `.js`, `.lua`, and `.py` (16 workloads × 9 source files = 144
workload implementations; LuaJIT reuses the `.lua` files). BlueBird `.bb`
files declare a top-level size constant (`N`, `REPS` or `ROUNDS`); the runner
substitutes it into a temporary copy for each requested size. Other languages
accept an optional integer argument and default to the larger configured size,
so every file can also be run directly for a quick check.

The `steady/` directory contains shared in-process steady-state wrappers for
Node.js, CPython and Lua/LuaJIT (`steady.js`, `steady.py`, `steady.lua`).
C, C++, Rust, Go and Java accept an optional
`SIZE --steady WARMUP REPS BATCH` protocol directly in their source programs;
their default no-argument/no-steady execution and output are unchanged. The
wrapper/protocol executes warm-up and measured batch repetitions in the same
process and emits `BENCH_WARMUP_NS`/`BENCH_REP_NS` raw batch totals on stderr.
BlueBird source and BBVM have no steady-state mode because adding an
in-process clock/argv/environment access would change language/VM semantics.
See [`../METHODOLOGY.md`](../METHODOLOGY.md) for the full protocol and
limitations, including residual compiler/JIT optimizations.

Run the complete expanded, validated measurement suite from the repository
root after building release BlueBird (`make clean && make CC=cc
CFLAGS="-O3 -DNDEBUG"`):

```sh
python3 tools/benchmark_suite.py --cpu 4 --rounds 9 --warmups 2 --memory-runs 3 \
  --steady-warmups 6 --steady-reps 9 --steady-target-ms 30 \
  --output-prefix benchmarks/results/cross-language-expanded-linux-x86_64
```

Use `python3 tools/benchmark_suite.py --list` to see workloads, sizes and
detected toolchains. Select subsets with `--workloads`, `--languages`, and
`--size WORKLOAD=VALUE`; `--skip-steady` runs only end-to-end measurements.
The expanded dataset covers all 11 execution modes: BlueBird source, BBVM
image, C, C++, Rust, Go, Java, Node.js, Lua 5.4, LuaJIT and CPython.

Generate the static graphs and offline dashboard from the recorded JSON with
Python with matplotlib, numpy and plotly installed:

```sh
python3 tools/visualize_benchmarks.py \
  --input benchmarks/results/cross-language-expanded-linux-x86_64.json \
  --output-dir benchmarks/results/graphs \
  --dashboard benchmarks/results/dashboard.html
```

Recorded results and methodology:

- [`../METHODOLOGY.md`](../METHODOLOGY.md)
- [`../results/cross-language-expanded-linux-x86_64.md`](../results/cross-language-expanded-linux-x86_64.md)

The harness validates exact output against independent reference functions,
records raw timing/RSS/steady/warm-up samples, and reports `ok`, `failed`,
`skipped` (missing toolchain) and `unsupported`/`not_applicable` cells with
explicit reasons. The preserved Phase I dataset is methodologically distinct
and remains under `../results/cross-language-linux-x86_64.*`. No unexecuted
implementation or result is claimed.
