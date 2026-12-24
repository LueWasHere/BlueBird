# Cross-language BlueBird benchmark results (expanded)

Dataset: `opt4-pcremove-linux-x86_64`  
Generated: 2026-12-22T18:30:32.843190+00:00  
BlueBird Git commit: `826502724bb667d8950603dd9b66bbedf9399446` on `optimize`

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
| startup | 0.432 | 0.379 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 98.113 | 105.251 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 196.251 | 209.539 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 49.848 | 50.423 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 100.057 | 100.809 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 116.821 | 114.782 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 231.422 | 230.585 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 34.942 | 36.426 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 89.411 | 93.851 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.080 | 2.054 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 4.938 | 4.898 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 63.753 | 64.059 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 128.097 | 126.352 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 18.801 | 18.785 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 59.721 | 58.911 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 80.254 | 80.325 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 156.775 | 158.588 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 8.664 | 8.535 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 27.720 | 27.930 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 106.372 | 107.595 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 210.708 | 211.308 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 88.115 | 93.090 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 177.469 | 186.914 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 34.440 | 35.929 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 75.504 | 79.124 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 48.167 | 52.570 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 107.917 | 114.582 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 45.325 | 45.990 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 102.342 | 102.386 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 78.685 | 84.716 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 158.168 | 168.349 | — | — | — | — | — | — | — | — | — |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.14x | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 1.00x | 0.93x | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 1.00x | 0.93x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |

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
| startup | 2.14 | 1.60 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 2.24 | 1.72 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 2.29 | 1.66 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 2.29 | 1.75 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 2.28 | 1.75 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 2.29 | 1.75 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 2.28 | 1.88 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 2.16 | 1.60 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 2.12 | 1.60 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.44 | 1.75 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 2.53 | 2.07 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 2.40 | 1.75 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 2.42 | 1.75 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 2.40 | 1.75 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 2.76 | 2.07 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 2.28 | 1.59 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 2.25 | 1.60 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 2.73 | 2.25 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 2.71 | 2.41 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 2.40 | 1.75 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 2.43 | 1.75 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 2.45 | 1.88 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 2.40 | 1.75 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 2.29 | 1.88 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 2.40 | 1.88 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 2.25 | 1.75 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 2.16 | 1.88 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 2.14 | 1.75 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 2.27 | 1.75 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 2.43 | 1.75 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 2.40 | 1.75 | — | — | — | — | — | — | — | — | — |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.552 | 0.510 | — | — | — | — | — |
| int_arith | 0.918 | 0.746 | — | — | — | — | — |
| float_arith | 0.818 | 0.674 | — | — | — | — | — |
| iter_fib | 0.825 | 0.645 | — | — | — | — | — |
| rec_fib | 0.788 | 0.646 | — | — | — | — | — |
| sieve | 0.766 | 0.657 | — | — | — | — | — |
| array_ops | 0.770 | 0.631 | — | — | — | — | — |
| matmul | 0.834 | 0.663 | — | — | — | — | — |
| call_overhead | 0.898 | 0.808 | — | — | — | — | — |
| string_build | 0.779 | 0.625 | — | — | — | — | — |
| object_alloc | 0.813 | 0.677 | — | — | — | — | — |
| gc_pressure | 0.854 | 0.703 | — | — | — | — | — |
| insertion_sort | 0.821 | 0.617 | — | — | — | — | — |
| collatz | 0.866 | 0.721 | — | — | — | — | — |
| nested_loops | 0.811 | 0.662 | — | — | — | — | — |
| slot_pressure | 1.029 | 0.908 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.432 |
| bbvm | 0.379 |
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

- JSON with raw samples, metadata and statuses: `opt4-pcremove-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `opt4-pcremove-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `opt4-pcremove-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `opt4-pcremove-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `opt4-pcremove-linux-x86_64_warmup_samples.csv`
- Summary CSV: `opt4-pcremove-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 62}`
- Steady-state status counts: `{'not_applicable': 2, 'unsupported': 60}`
