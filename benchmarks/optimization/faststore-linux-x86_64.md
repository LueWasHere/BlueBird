# Cross-language BlueBird benchmark results (expanded)

Dataset: `faststore-linux-x86_64`  
Generated: 2026-12-22T10:37:37.865000+00:00  
BlueBird Git commit: `6abac563795c55ecb36a55b363943831e52de805` on `optimize`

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
| startup | 0.413 | 0.354 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 142.004 | 143.797 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 283.570 | 287.113 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 71.994 | 73.242 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 143.362 | 146.338 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 150.566 | 149.301 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 297.041 | 298.324 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 47.318 | 48.112 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 121.582 | 124.875 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 13.262 | 13.085 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 175.718 | 180.023 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 85.041 | 84.715 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 171.712 | 171.527 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 27.393 | 26.667 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 97.383 | 95.986 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 105.887 | 107.074 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 214.297 | 215.696 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 10.482 | 10.376 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 32.454 | 32.595 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 117.591 | 120.824 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 228.843 | 230.362 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 124.806 | 126.493 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 250.186 | 256.985 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 78.567 | 79.677 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 212.210 | 212.725 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 71.098 | 73.662 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 159.471 | 167.030 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 62.331 | 63.942 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 141.287 | 141.834 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 101.351 | 104.594 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 207.915 | 213.299 | — | — | — | — | — | — | — | — | — |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.17x | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 1.00x | 1.03x | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |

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
| startup | 2.14 | 1.59 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 2.14 | 1.59 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 2.14 | 1.74 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 2.14 | 1.75 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 2.14 | 1.75 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 2.26 | 1.75 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 2.13 | 1.75 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 2.26 | 1.59 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 2.14 | 1.59 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.61 | 2.06 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 3.02 | 2.36 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 2.45 | 1.90 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 2.57 | 1.90 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 2.45 | 2.06 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 2.76 | 2.37 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 2.14 | 1.59 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 2.73 | 2.25 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 2.61 | 2.40 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 2.42 | 1.75 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 2.42 | 1.75 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 2.14 | 1.75 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 2.14 | 1.74 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 2.42 | 1.90 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 2.29 | 1.90 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 2.14 | 1.75 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 2.14 | 1.75 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 2.14 | 1.59 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 2.26 | 1.59 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 2.29 | 1.75 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 2.29 | 1.74 | — | — | — | — | — | — | — | — | — |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.537 | 0.498 | — | — | — | — | — |
| int_arith | 0.673 | 0.612 | — | — | — | — | — |
| float_arith | 0.754 | 0.621 | — | — | — | — | — |
| iter_fib | 0.761 | 0.656 | — | — | — | — | — |
| rec_fib | 0.748 | 0.615 | — | — | — | — | — |
| sieve | 0.687 | 0.573 | — | — | — | — | — |
| array_ops | 0.765 | 0.614 | — | — | — | — | — |
| matmul | 0.751 | 0.610 | — | — | — | — | — |
| call_overhead | 0.702 | 0.554 | — | — | — | — | — |
| string_build | 0.690 | 0.580 | — | — | — | — | — |
| object_alloc | 0.675 | 0.614 | — | — | — | — | — |
| gc_pressure | 0.793 | 0.665 | — | — | — | — | — |
| insertion_sort | 0.808 | 0.620 | — | — | — | — | — |
| collatz | 0.741 | 0.608 | — | — | — | — | — |
| nested_loops | 0.795 | 0.746 | — | — | — | — | — |
| slot_pressure | 0.840 | 0.695 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.413 |
| bbvm | 0.354 |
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

- JSON with raw samples, metadata and statuses: `faststore-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `faststore-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `faststore-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `faststore-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `faststore-linux-x86_64_warmup_samples.csv`
- Summary CSV: `faststore-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 62}`
- Steady-state status counts: `{'not_applicable': 2, 'unsupported': 60}`
