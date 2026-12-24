# Cross-language BlueBird benchmark results (expanded)

Dataset: `opt4-base-linux-x86_64`  
Generated: 2026-12-22T18:29:42.598378+00:00  
BlueBird Git commit: `826502724bb667d8950603dd9b66bbedf9399446` on `HEAD`

See [METHODOLOGY.md](../METHODOLOGY.md) for the protocol, measurement boundaries and known limitations. This expanded dataset is methodologically distinct from the preserved Phase I dataset in `cross-language-linux-x86_64.*`.

## Environment and configuration

- CPU: 12th Gen Intel(R) Core(TM) i7-12700H
- CPU affinity: [4] (selected CPU class: performance, max 4700000 kHz)
- RAM total: 15525792 KiB
- OS: Ubuntu 26.04.1 LTS (7.0.0-48-generic, x86_64)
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
- BlueBird self-build: `cc -O3 -DNDEBUG`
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
| startup | 0.418 | 0.360 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 98.313 | 104.404 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 199.022 | 210.105 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 50.163 | 52.221 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 99.629 | 102.943 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 117.474 | 114.501 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 232.832 | 232.940 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 33.910 | 35.578 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 88.578 | 92.179 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.089 | 2.066 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 4.765 | 4.965 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 64.299 | 64.390 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 126.193 | 128.441 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 18.473 | 18.401 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 60.323 | 59.978 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 78.999 | 80.722 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 157.057 | 161.816 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 9.015 | 8.944 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 27.788 | 27.843 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 105.894 | 106.563 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 211.423 | 212.742 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 88.134 | 91.841 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 175.438 | 186.459 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 34.140 | 35.868 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 75.980 | 78.902 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 48.148 | 52.135 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 107.476 | 116.709 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 45.538 | 46.331 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 101.782 | 104.307 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 81.451 | 83.555 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 158.600 | 170.058 | — | — | — | — | — | — | — | — | — |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.16x | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 1.00x | 1.03x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 1.00x | 0.93x | — | — | — | — | — | — | — | — | — |

## Steady-state workload time (direct in-process measurement)

Milliseconds per workload invocation after in-process warm-up, amortized across the recorded batch. Lower is faster. Warm-up and measured batches run in the same process; raw batch totals are preserved in JSON/CSV. `—` means not directly measurable (BlueBird source/BBVM) or not available/skipped/failed.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | — | — | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | — | — | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | — | — | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | — | — | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | — | — | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | — | — | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | — | — | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | — | — | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | — | — | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | — | — | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | — | — | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | — | — | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | — | — | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | — | — | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | — | — | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | — | — | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | — | — | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | — | — | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | — | — | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | — | — | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | — | — | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | — | — | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | — | — | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | — | — | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | — | — | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | — | — | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | — | — | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | — | — | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | — | — | — | — | — | — | — | — | — | — | — |

## Relative steady-state performance against CPython

`CPython steady median / implementation steady median`; values above 1 mean faster than CPython's direct in-process measurement. Only successful, directly measured steady-state cells are shown.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | — | — | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | — | — | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | — | — | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | — | — | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | — | — | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | — | — | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | — | — | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | — | — | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | — | — | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | — | — | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | — | — | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | — | — | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | — | — | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | — | — | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | — | — | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | — | — | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | — | — | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | — | — | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | — | — | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | — | — | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | — | — | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | — | — | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | — | — | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | — | — | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | — | — | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | — | — | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | — | — | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | — | — | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | — | — | — | — | — | — | — | — | — | — | — |

## Peak resident memory

Maximum observed GNU-time `ru_maxrss` in MiB across validated end-to-end memory launches. Includes each runtime's own loading/data structures and (for BlueBird source) compiler memory.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 2.08 | 1.40 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 2.28 | 1.57 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 2.25 | 1.57 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 2.25 | 1.73 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 2.27 | 1.73 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 2.25 | 1.73 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 2.29 | 1.73 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 2.25 | 1.57 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 2.25 | 1.57 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.40 | 1.73 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 2.53 | 2.04 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 2.40 | 1.73 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 2.44 | 1.73 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 2.34 | 1.73 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 2.75 | 2.04 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 2.25 | 1.57 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 2.24 | 1.57 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 2.71 | 2.17 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 2.76 | 2.39 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 2.45 | 1.73 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 2.41 | 1.73 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 2.24 | 1.73 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 2.21 | 1.73 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 2.29 | 1.73 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 2.45 | 1.73 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 2.29 | 1.73 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 2.29 | 1.73 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 2.25 | 1.57 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 2.21 | 1.57 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 2.40 | 1.73 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 2.40 | 1.73 | — | — | — | — | — | — | — | — | — |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.666 | 0.561 | — | — | — | — | — |
| int_arith | 0.624 | 0.628 | — | — | — | — | — |
| float_arith | 0.876 | 0.787 | — | — | — | — | — |
| iter_fib | 0.961 | 0.757 | — | — | — | — | — |
| rec_fib | 0.845 | 0.747 | — | — | — | — | — |
| sieve | 0.806 | 0.654 | — | — | — | — | — |
| array_ops | 0.609 | 0.591 | — | — | — | — | — |
| matmul | 0.763 | 0.662 | — | — | — | — | — |
| call_overhead | 0.727 | 0.693 | — | — | — | — | — |
| string_build | 0.768 | 0.618 | — | — | — | — | — |
| object_alloc | 0.659 | 0.636 | — | — | — | — | — |
| gc_pressure | 0.945 | 0.745 | — | — | — | — | — |
| insertion_sort | 0.810 | 0.731 | — | — | — | — | — |
| collatz | 0.840 | 0.694 | — | — | — | — | — |
| nested_loops | 0.854 | 0.753 | — | — | — | — | — |
| slot_pressure | 0.860 | 0.774 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.418 |
| bbvm | 0.360 |
| c | — |
| cpp | — |
| rust | — |
| go | — |
| java | — |
| node | — |
| lua | — |
| luajit | — |
| python | — |

## Skipped, unsupported and failed cells

No benchmark end-to-end cell failed during this run.

No steady-state measurement cell failed during this run.

Skipped/unsupported rows are preserved in the JSON and summary CSV with explicit status and reason strings.

## Raw data and status counts

- JSON with raw samples, metadata and statuses: `opt4-base-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `opt4-base-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `opt4-base-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `opt4-base-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `opt4-base-linux-x86_64_warmup_samples.csv`
- Summary CSV: `opt4-base-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 62}`
- Steady-state status counts: `{'not_applicable': 2, 'unsupported': 60}`
