# Cross-language BlueBird benchmark results (expanded)

Dataset: `cowown-linux-x86_64`  
Generated: 2026-12-22T14:18:12.457929+00:00  
BlueBird Git commit: `b820439f8fc65af349419eb15be7dd343ecc717b` on `optimize`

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
| startup | 0.422 | 0.366 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 98.836 | 106.744 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 198.984 | 213.876 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 50.502 | 51.701 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 100.362 | 102.136 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 118.046 | 115.430 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 233.383 | 231.253 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 35.049 | 37.250 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 89.345 | 94.589 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.117 | 2.116 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 4.865 | 4.889 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 65.961 | 65.058 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 127.992 | 126.969 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 19.158 | 18.925 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 60.277 | 59.828 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 80.317 | 81.597 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 156.657 | 162.258 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 8.602 | 8.531 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 28.851 | 28.918 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 106.620 | 106.389 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 227.296 | 228.478 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 92.253 | 96.722 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 189.559 | 202.045 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 35.831 | 37.583 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 78.869 | 81.589 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 49.943 | 53.766 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 109.417 | 118.629 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 46.857 | 46.745 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 103.564 | 106.378 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 80.504 | 85.835 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 158.867 | 168.534 | — | — | — | — | — | — | — | — | — |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.15x | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 1.00x | 0.93x | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 1.00x | 0.93x | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 1.00x | 0.93x | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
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
| startup | 2.09 | 1.55 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 2.30 | 1.73 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 2.30 | 1.73 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 2.24 | 1.89 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 2.30 | 1.73 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.46 | 1.89 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 2.56 | 2.03 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 2.46 | 1.89 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 2.46 | 1.89 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 2.46 | 1.89 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 2.77 | 2.05 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 2.18 | 1.73 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 2.30 | 1.73 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 2.77 | 2.20 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 2.77 | 2.36 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 2.46 | 1.89 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 2.46 | 1.89 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 2.46 | 1.89 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 2.30 | 1.89 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 2.30 | 1.73 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 2.46 | 1.89 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 2.46 | 1.89 | — | — | — | — | — | — | — | — | — |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.591 | 0.513 | — | — | — | — | — |
| int_arith | 0.700 | 0.660 | — | — | — | — | — |
| float_arith | 0.858 | 0.720 | — | — | — | — | — |
| iter_fib | 0.939 | 0.727 | — | — | — | — | — |
| rec_fib | 0.968 | 0.787 | — | — | — | — | — |
| sieve | 0.887 | 0.657 | — | — | — | — | — |
| array_ops | 0.648 | 0.569 | — | — | — | — | — |
| matmul | 0.754 | 0.627 | — | — | — | — | — |
| call_overhead | 0.818 | 0.682 | — | — | — | — | — |
| string_build | 0.750 | 0.648 | — | — | — | — | — |
| object_alloc | 0.949 | 0.708 | — | — | — | — | — |
| gc_pressure | 0.984 | 0.845 | — | — | — | — | — |
| insertion_sort | 0.848 | 0.717 | — | — | — | — | — |
| collatz | 0.824 | 0.718 | — | — | — | — | — |
| nested_loops | 0.799 | 0.672 | — | — | — | — | — |
| slot_pressure | 0.969 | 0.811 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.422 |
| bbvm | 0.366 |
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

- JSON with raw samples, metadata and statuses: `cowown-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `cowown-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `cowown-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `cowown-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `cowown-linux-x86_64_warmup_samples.csv`
- Summary CSV: `cowown-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 62}`
- Steady-state status counts: `{'not_applicable': 2, 'unsupported': 60}`
