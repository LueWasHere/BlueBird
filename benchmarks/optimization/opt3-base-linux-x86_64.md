# Cross-language BlueBird benchmark results (expanded)

Dataset: `full_base`  
Generated: 2026-12-22T14:30:17.842048+00:00  
BlueBird Git commit: `b820439f8fc65af349419eb15be7dd343ecc717b` on `HEAD`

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
| startup | 0.450 | 0.398 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 160.938 | 166.218 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 338.302 | 341.127 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 83.870 | 86.359 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 178.713 | 171.962 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 169.135 | 170.723 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 332.860 | 327.761 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 52.620 | 53.309 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 140.267 | 141.285 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 15.573 | 15.271 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 196.884 | 199.972 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 93.506 | 92.896 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 185.176 | 184.873 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 30.525 | 30.228 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 106.486 | 105.464 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 115.901 | 116.027 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 232.397 | 233.371 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 11.764 | 11.718 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 36.197 | 36.054 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 126.746 | 126.722 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 254.014 | 251.503 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 135.078 | 138.032 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 268.381 | 274.029 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 85.526 | 86.008 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 231.289 | 232.897 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 77.354 | 79.744 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 171.077 | 178.913 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 68.254 | 68.038 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 147.942 | 149.761 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 113.907 | 114.854 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 224.692 | 230.354 | — | — | — | — | — | — | — | — | — |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.13x | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 1.00x | 1.04x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |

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
| startup | 1.91 | 1.39 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 2.12 | 1.57 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 2.12 | 1.72 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 2.12 | 1.79 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 2.01 | 1.72 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 2.12 | 1.72 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 2.12 | 1.72 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 2.12 | 1.57 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 2.01 | 1.57 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.47 | 2.02 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 2.88 | 2.34 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 2.43 | 1.88 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 2.37 | 1.88 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 2.44 | 2.04 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 2.54 | 2.35 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 2.12 | 1.63 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 2.01 | 1.57 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 2.59 | 2.22 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 2.59 | 2.38 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 2.28 | 1.72 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 2.28 | 1.72 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 2.12 | 1.79 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 2.01 | 1.72 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 2.28 | 1.71 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 2.28 | 1.88 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 2.12 | 1.72 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 2.06 | 1.72 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 2.12 | 1.63 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 2.12 | 1.72 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 2.16 | 1.72 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 2.28 | 1.72 | — | — | — | — | — | — | — | — | — |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.887 | 0.684 | — | — | — | — | — |
| int_arith | 1.049 | 0.886 | — | — | — | — | — |
| float_arith | 1.009 | 0.864 | — | — | — | — | — |
| iter_fib | 1.028 | 0.903 | — | — | — | — | — |
| rec_fib | 0.889 | 0.745 | — | — | — | — | — |
| sieve | 0.793 | 0.665 | — | — | — | — | — |
| array_ops | 0.795 | 0.711 | — | — | — | — | — |
| matmul | 0.848 | 0.782 | — | — | — | — | — |
| call_overhead | 0.951 | 0.781 | — | — | — | — | — |
| string_build | 0.795 | 0.620 | — | — | — | — | — |
| object_alloc | 1.039 | 0.845 | — | — | — | — | — |
| gc_pressure | 0.981 | 0.808 | — | — | — | — | — |
| insertion_sort | 1.174 | 1.264 | — | — | — | — | — |
| collatz | 0.894 | 0.755 | — | — | — | — | — |
| nested_loops | 0.893 | 0.767 | — | — | — | — | — |
| slot_pressure | 1.024 | 0.852 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.450 |
| bbvm | 0.398 |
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

- JSON with raw samples, metadata and statuses: `full_base.json`
- Per-launch end-to-end samples CSV: `full_base_samples.csv`
- Per-launch peak RSS CSV: `full_base_memory.csv`
- Raw steady-state batch samples CSV: `full_base_steady_samples.csv`
- Raw warm-up iteration samples CSV: `full_base_warmup_samples.csv`
- Summary CSV: `full_base_summary.csv`

- End-to-end status counts: `{'ok': 62}`
- Steady-state status counts: `{'not_applicable': 2, 'unsupported': 60}`
