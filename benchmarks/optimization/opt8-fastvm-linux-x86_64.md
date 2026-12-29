# Cross-language BlueBird benchmark results (expanded)

Dataset: `opt8-fastvm-linux-x86_64`  
Generated: 2026-12-29T01:10:35.704032+00:00  
BlueBird Git commit: `2ba37c12cdf0d725f2e6d21da1fd8fea8d48daf5` on `optimize`

See [METHODOLOGY.md](../METHODOLOGY.md) for the protocol, measurement boundaries and known limitations. This expanded dataset is methodologically distinct from the preserved Phase I dataset in `cross-language-linux-x86_64.*`.

## Environment and configuration

- CPU: 12th Gen Intel(R) Core(TM) i7-12700H
- CPU affinity: [4] (selected CPU class: performance, max 4700000 kHz)
- RAM total: 15525768 KiB
- OS: Ubuntu 26.04.1 LTS (7.0.0-56-generic, x86_64)
- c: gcc (Ubuntu 15.2.0-16ubuntu1) 15.2.0
- cpp: g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0
- rust: rustc 1.100.1 (20ddd0171 2026-11-25)
- go: go version go1.26.8 linux/amd64
- java: openjdk version "25.0.5.1" 2026-11-17
- node: v22.22.1
- lua: Lua 5.4.8  Copyright (C) 1994-2025 Lua.org, PUC-Rio
- luajit: LuaJIT 2.1.1761786044 -- Copyright (C) 2005-2025 Mike Pall. https://luajit.org/
- python_runtime: CPython 3.14.4
- python_executable: /usr/bin/python3
- BlueBird build (user reported, unverified): `unknown -O2 -DNDEBUG`
- Warm-up launches per cell: 2
- Measured launches per cell: 5
- Child timeout: 120.0 s
- Random seed: 47
- C flags: `-O3 -std=c17 -ffp-contract=off -Wall -Wextra`
- C++ flags: `-O3 -std=c++17 -ffp-contract=off -Wall -Wextra`
- Rust flags: `-C opt-level=3 -C debuginfo=0`
- Go build: `env CGO_ENABLED=0 go build -trimpath -ldflags="-s -w" -o BIN FILE.go`
- Java build: `javac -d CLASSES FILE.java`; run with default JVM flags
- BlueBird BBVM image build: `build/bluebird build FILE.bb --release --strip -o IMAGE.bbc`
- End-to-end timing boundary: fresh process from launch through exit including runtime init/compilation and output capture; ahead-of-time compilation measured separately.
- Steady-state protocol: in-process warm-up and measured repetitions with batch-normalized timings; BlueBird source and BBVM cannot expose an in-process clock/argv without changing language/VM semantics and are reported as unsupported for steady-state only.

## Median end-to-end wall time

Milliseconds per fresh process, including startup and (for BlueBird source) in-process compilation. Lower is faster. `—` means skipped, unsupported or failed; see JSON and the failure section.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.643 | 0.597 | — | — | — | — | — | — | — | — | 10.179 |
| int_arith (N=250000) | 2.967 | 2.241 | — | — | — | — | — | — | — | — | 45.906 |
| int_arith (N=500000) | 4.202 | 3.769 | — | — | — | — | — | — | — | — | 87.895 |
| float_arith (N=100000) | 2.563 | 2.543 | — | — | — | — | — | — | — | — | 25.052 |
| float_arith (N=200000) | 3.895 | 4.104 | — | — | — | — | — | — | — | — | 37.893 |
| iter_fib (REPS=10000) | 3.991 | 3.877 | — | — | — | — | — | — | — | — | 40.153 |
| iter_fib (REPS=20000) | 6.585 | 6.307 | — | — | — | — | — | — | — | — | 67.815 |
| rec_fib (N=24) | 2.426 | 2.043 | — | — | — | — | — | — | — | — | 14.530 |
| rec_fib (N=26) | 4.918 | 4.439 | — | — | — | — | — | — | — | — | 20.660 |
| sieve (N=2000) | 0.995 | 0.869 | — | — | — | — | — | — | — | — | 11.037 |
| sieve (N=5000) | 1.146 | 1.175 | — | — | — | — | — | — | — | — | 11.112 |
| array_ops (ROUNDS=400) | 2.930 | 2.320 | — | — | — | — | — | — | — | — | 25.454 |
| array_ops (ROUNDS=800) | 3.829 | 3.857 | — | — | — | — | — | — | — | — | 35.746 |
| matmul (N=32) | 1.650 | 1.545 | — | — | — | — | — | — | — | — | 15.543 |
| matmul (N=48) | 3.048 | 2.543 | — | — | — | — | — | — | — | — | 26.817 |
| call_overhead (N=250000) | 4.059 | 3.863 | — | — | — | — | — | — | — | — | 28.842 |
| call_overhead (N=500000) | 6.779 | 6.824 | — | — | — | — | — | — | — | — | 46.708 |
| string_build (N=8000) | 1.144 | 1.045 | — | — | — | — | — | — | — | — | 13.024 |
| string_build (N=20000) | 1.801 | 1.326 | — | — | — | — | — | — | — | — | 21.415 |
| object_alloc (N=100000) | 2.654 | 2.794 | — | — | — | — | — | — | — | — | 26.065 |
| object_alloc (N=200000) | 4.620 | 4.349 | — | — | — | — | — | — | — | — | 42.201 |
| gc_pressure (N=150000) | 3.729 | 3.858 | — | — | — | — | — | — | — | — | 33.874 |
| gc_pressure (N=300000) | 6.911 | 6.672 | — | — | — | — | — | — | — | — | 57.968 |
| insertion_sort (N=512) | 1.566 | 1.367 | — | — | — | — | — | — | — | — | 16.293 |
| insertion_sort (N=768) | 2.915 | 2.741 | — | — | — | — | — | — | — | — | 28.320 |
| collatz (N=2000) | 2.429 | 2.133 | — | — | — | — | — | — | — | — | 23.029 |
| collatz (N=4000) | 3.728 | 3.507 | — | — | — | — | — | — | — | — | 42.985 |
| nested_loops (N=400) | 2.244 | 2.052 | — | — | — | — | — | — | — | — | 22.411 |
| nested_loops (N=600) | 3.631 | 3.420 | — | — | — | — | — | — | — | — | 34.958 |
| slot_pressure (N=50000) | 3.354 | 2.590 | — | — | — | — | — | — | — | — | 27.012 |
| slot_pressure (N=100000) | 4.014 | 3.828 | — | — | — | — | — | — | — | — | 34.733 |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.08x | — | — | — | — | — | — | — | — | 0.06x |
| int_arith (N=250000) | 1.00x | 1.32x | — | — | — | — | — | — | — | — | 0.06x |
| int_arith (N=500000) | 1.00x | 1.11x | — | — | — | — | — | — | — | — | 0.05x |
| float_arith (N=100000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | 0.10x |
| float_arith (N=200000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | 0.10x |
| iter_fib (REPS=10000) | 1.00x | 1.03x | — | — | — | — | — | — | — | — | 0.10x |
| iter_fib (REPS=20000) | 1.00x | 1.04x | — | — | — | — | — | — | — | — | 0.10x |
| rec_fib (N=24) | 1.00x | 1.19x | — | — | — | — | — | — | — | — | 0.17x |
| rec_fib (N=26) | 1.00x | 1.11x | — | — | — | — | — | — | — | — | 0.24x |
| sieve (N=2000) | 1.00x | 1.14x | — | — | — | — | — | — | — | — | 0.09x |
| sieve (N=5000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | 0.10x |
| array_ops (ROUNDS=400) | 1.00x | 1.26x | — | — | — | — | — | — | — | — | 0.12x |
| array_ops (ROUNDS=800) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | 0.11x |
| matmul (N=32) | 1.00x | 1.07x | — | — | — | — | — | — | — | — | 0.11x |
| matmul (N=48) | 1.00x | 1.20x | — | — | — | — | — | — | — | — | 0.11x |
| call_overhead (N=250000) | 1.00x | 1.05x | — | — | — | — | — | — | — | — | 0.14x |
| call_overhead (N=500000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | 0.15x |
| string_build (N=8000) | 1.00x | 1.09x | — | — | — | — | — | — | — | — | 0.09x |
| string_build (N=20000) | 1.00x | 1.36x | — | — | — | — | — | — | — | — | 0.08x |
| object_alloc (N=100000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | 0.10x |
| object_alloc (N=200000) | 1.00x | 1.06x | — | — | — | — | — | — | — | — | 0.11x |
| gc_pressure (N=150000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | 0.11x |
| gc_pressure (N=300000) | 1.00x | 1.04x | — | — | — | — | — | — | — | — | 0.12x |
| insertion_sort (N=512) | 1.00x | 1.15x | — | — | — | — | — | — | — | — | 0.10x |
| insertion_sort (N=768) | 1.00x | 1.06x | — | — | — | — | — | — | — | — | 0.10x |
| collatz (N=2000) | 1.00x | 1.14x | — | — | — | — | — | — | — | — | 0.11x |
| collatz (N=4000) | 1.00x | 1.06x | — | — | — | — | — | — | — | — | 0.09x |
| nested_loops (N=400) | 1.00x | 1.09x | — | — | — | — | — | — | — | — | 0.10x |
| nested_loops (N=600) | 1.00x | 1.06x | — | — | — | — | — | — | — | — | 0.10x |
| slot_pressure (N=50000) | 1.00x | 1.29x | — | — | — | — | — | — | — | — | 0.12x |
| slot_pressure (N=100000) | 1.00x | 1.05x | — | — | — | — | — | — | — | — | 0.12x |

## Steady-state workload time (direct in-process measurement)

Milliseconds per workload invocation after in-process warm-up, amortized across the recorded batch. Lower is faster. Warm-up and measured batches run in the same process; raw batch totals are preserved in JSON/CSV. `—` means not directly measurable (BlueBird source/BBVM) or not available/skipped/failed.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | — | — | — | — | — | — | — | — | 37.678 |
| int_arith (N=500000) | — | — | — | — | — | — | — | — | — | — | 76.945 |
| float_arith (N=100000) | — | — | — | — | — | — | — | — | — | — | 13.794 |
| float_arith (N=200000) | — | — | — | — | — | — | — | — | — | — | 27.333 |
| iter_fib (REPS=10000) | — | — | — | — | — | — | — | — | — | — | 30.350 |
| iter_fib (REPS=20000) | — | — | — | — | — | — | — | — | — | — | 54.802 |
| rec_fib (N=24) | — | — | — | — | — | — | — | — | — | — | 3.672 |
| rec_fib (N=26) | — | — | — | — | — | — | — | — | — | — | 9.549 |
| sieve (N=2000) | — | — | — | — | — | — | — | — | — | — | 0.360 |
| sieve (N=5000) | — | — | — | — | — | — | — | — | — | — | 1.042 |
| array_ops (ROUNDS=400) | — | — | — | — | — | — | — | — | — | — | 12.482 |
| array_ops (ROUNDS=800) | — | — | — | — | — | — | — | — | — | — | 23.684 |
| matmul (N=32) | — | — | — | — | — | — | — | — | — | — | 4.106 |
| matmul (N=48) | — | — | — | — | — | — | — | — | — | — | 13.846 |
| call_overhead (N=250000) | — | — | — | — | — | — | — | — | — | — | 17.561 |
| call_overhead (N=500000) | — | — | — | — | — | — | — | — | — | — | 35.364 |
| string_build (N=8000) | — | — | — | — | — | — | — | — | — | — | 2.504 |
| string_build (N=20000) | — | — | — | — | — | — | — | — | — | — | 10.600 |
| object_alloc (N=100000) | — | — | — | — | — | — | — | — | — | — | 16.597 |
| object_alloc (N=200000) | — | — | — | — | — | — | — | — | — | — | 36.952 |
| gc_pressure (N=150000) | — | — | — | — | — | — | — | — | — | — | 22.788 |
| gc_pressure (N=300000) | — | — | — | — | — | — | — | — | — | — | 45.519 |
| insertion_sort (N=512) | — | — | — | — | — | — | — | — | — | — | 7.070 |
| insertion_sort (N=768) | — | — | — | — | — | — | — | — | — | — | 17.214 |
| collatz (N=2000) | — | — | — | — | — | — | — | — | — | — | 12.243 |
| collatz (N=4000) | — | — | — | — | — | — | — | — | — | — | 29.045 |
| nested_loops (N=400) | — | — | — | — | — | — | — | — | — | — | 10.797 |
| nested_loops (N=600) | — | — | — | — | — | — | — | — | — | — | 27.845 |
| slot_pressure (N=50000) | — | — | — | — | — | — | — | — | — | — | 12.577 |
| slot_pressure (N=100000) | — | — | — | — | — | — | — | — | — | — | 26.013 |

## Relative steady-state performance against CPython

Lua and LuaJIT measure process CPU time and are excluded from wall-clock ratios.

`CPython steady median / implementation steady median`; values above 1 mean faster than CPython's direct in-process measurement. Only successful, directly measured steady-state cells are shown.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| int_arith (N=500000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| float_arith (N=100000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| float_arith (N=200000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| iter_fib (REPS=10000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| iter_fib (REPS=20000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| rec_fib (N=24) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| rec_fib (N=26) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| sieve (N=2000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| sieve (N=5000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| array_ops (ROUNDS=400) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| array_ops (ROUNDS=800) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| matmul (N=32) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| matmul (N=48) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| call_overhead (N=250000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| call_overhead (N=500000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| string_build (N=8000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| string_build (N=20000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| object_alloc (N=100000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| object_alloc (N=200000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| gc_pressure (N=150000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| gc_pressure (N=300000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| insertion_sort (N=512) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| insertion_sort (N=768) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| collatz (N=2000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| collatz (N=4000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| nested_loops (N=400) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| nested_loops (N=600) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| slot_pressure (N=50000) | — | — | — | — | — | — | — | — | — | — | 1.00x |
| slot_pressure (N=100000) | — | — | — | — | — | — | — | — | — | — | 1.00x |

## Peak resident memory

Maximum observed GNU-time `ru_maxrss` in MiB across validated end-to-end memory launches. Includes each runtime's own loading/data structures and (for BlueBird source) compiler memory.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.74 | 1.71 | — | — | — | — | — | — | — | — | 9.46 |
| int_arith (N=250000) | 2.29 | 1.94 | — | — | — | — | — | — | — | — | 9.54 |
| int_arith (N=500000) | 2.29 | 1.88 | — | — | — | — | — | — | — | — | 9.32 |
| float_arith (N=100000) | 2.29 | 1.88 | — | — | — | — | — | — | — | — | 9.71 |
| float_arith (N=200000) | 2.29 | 1.94 | — | — | — | — | — | — | — | — | 9.64 |
| iter_fib (REPS=10000) | 2.29 | 1.94 | — | — | — | — | — | — | — | — | 9.39 |
| iter_fib (REPS=20000) | 2.29 | 1.94 | — | — | — | — | — | — | — | — | 9.34 |
| rec_fib (N=24) | 2.29 | 1.82 | — | — | — | — | — | — | — | — | 9.46 |
| rec_fib (N=26) | 2.23 | 1.82 | — | — | — | — | — | — | — | — | 9.35 |
| sieve (N=2000) | 2.22 | 2.04 | — | — | — | — | — | — | — | — | 9.34 |
| sieve (N=5000) | 2.70 | 2.23 | — | — | — | — | — | — | — | — | 9.42 |
| array_ops (ROUNDS=400) | 2.29 | 1.88 | — | — | — | — | — | — | — | — | 9.50 |
| array_ops (ROUNDS=800) | 2.29 | 1.82 | — | — | — | — | — | — | — | — | 9.39 |
| matmul (N=32) | 2.38 | 2.04 | — | — | — | — | — | — | — | — | 9.44 |
| matmul (N=48) | 2.73 | 2.35 | — | — | — | — | — | — | — | — | 9.62 |
| call_overhead (N=250000) | 2.29 | 1.88 | — | — | — | — | — | — | — | — | 9.38 |
| call_overhead (N=500000) | 2.29 | 1.88 | — | — | — | — | — | — | — | — | 9.39 |
| string_build (N=8000) | 2.23 | 1.94 | — | — | — | — | — | — | — | — | 9.34 |
| string_build (N=20000) | 2.23 | 1.94 | — | — | — | — | — | — | — | — | 9.65 |
| object_alloc (N=100000) | 2.23 | 1.94 | — | — | — | — | — | — | — | — | 9.39 |
| object_alloc (N=200000) | 2.29 | 1.88 | — | — | — | — | — | — | — | — | 9.43 |
| gc_pressure (N=150000) | 2.23 | 1.94 | — | — | — | — | — | — | — | — | 9.38 |
| gc_pressure (N=300000) | 2.23 | 1.94 | — | — | — | — | — | — | — | — | 9.39 |
| insertion_sort (N=512) | 2.23 | 1.82 | — | — | — | — | — | — | — | — | 9.38 |
| insertion_sort (N=768) | 2.22 | 1.94 | — | — | — | — | — | — | — | — | 9.34 |
| collatz (N=2000) | 2.29 | 1.94 | — | — | — | — | — | — | — | — | 9.48 |
| collatz (N=4000) | 2.29 | 1.82 | — | — | — | — | — | — | — | — | 9.34 |
| nested_loops (N=400) | 2.29 | 1.82 | — | — | — | — | — | — | — | — | 9.38 |
| nested_loops (N=600) | 2.23 | 1.82 | — | — | — | — | — | — | — | — | 9.34 |
| slot_pressure (N=50000) | 2.29 | 1.88 | — | — | — | — | — | — | — | — | 9.35 |
| slot_pressure (N=100000) | 2.29 | 1.94 | — | — | — | — | — | — | — | — | 9.42 |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.877 | 0.798 | — | — | — | — | — |
| int_arith | 1.533 | 1.551 | — | — | — | — | — |
| float_arith | 1.232 | 1.258 | — | — | — | — | — |
| iter_fib | 1.791 | 1.484 | — | — | — | — | — |
| rec_fib | 1.115 | 0.933 | — | — | — | — | — |
| sieve | 1.161 | 0.931 | — | — | — | — | — |
| array_ops | 1.086 | 0.929 | — | — | — | — | — |
| matmul | 1.402 | 1.197 | — | — | — | — | — |
| call_overhead | 0.989 | 0.883 | — | — | — | — | — |
| string_build | 1.096 | 0.917 | — | — | — | — | — |
| object_alloc | 1.218 | 0.969 | — | — | — | — | — |
| gc_pressure | 1.059 | 0.930 | — | — | — | — | — |
| insertion_sort | 1.094 | 1.032 | — | — | — | — | — |
| collatz | 1.083 | 0.911 | — | — | — | — | — |
| nested_loops | 1.792 | 1.204 | — | — | — | — | — |
| slot_pressure | 1.132 | 0.995 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.643 |
| bbvm | 0.597 |
| c | — |
| cpp | — |
| rust | — |
| go | — |
| java | — |
| node | — |
| lua | — |
| luajit | — |
| python | 10.179 |

## Skipped, unsupported and failed cells

No benchmark end-to-end cell failed during this run.

No steady-state measurement cell failed during this run.

Skipped/unsupported rows are preserved in the JSON and summary CSV with explicit status and reason strings.

## Raw data and status counts

- JSON with raw samples, metadata and statuses: `opt8-fastvm-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `opt8-fastvm-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `opt8-fastvm-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `opt8-fastvm-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `opt8-fastvm-linux-x86_64_warmup_samples.csv`
- Summary CSV: `opt8-fastvm-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 93}`
- Steady-state status counts: `{'not_applicable': 3, 'unsupported': 60, 'ok': 30}`
