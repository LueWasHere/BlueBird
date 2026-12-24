# Cross-language BlueBird benchmark results (expanded)

Dataset: `full_wip`  
Generated: 2026-12-22T14:32:05.302038+00:00  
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
| startup | 0.495 | 0.429 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 111.656 | 119.046 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 228.352 | 247.185 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 57.527 | 60.455 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 113.371 | 116.864 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 133.137 | 134.835 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 260.129 | 258.556 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 37.789 | 39.456 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 98.033 | 103.719 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.719 | 2.766 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 5.898 | 5.880 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 73.206 | 73.232 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 149.450 | 152.367 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 22.825 | 22.662 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 71.993 | 72.548 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 94.108 | 96.140 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 177.066 | 177.072 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 9.899 | 10.010 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 31.533 | 31.565 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 127.040 | 132.574 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 260.679 | 262.472 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 104.951 | 109.417 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 212.331 | 219.740 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 40.224 | 42.245 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 89.490 | 92.879 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 55.011 | 59.966 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 122.350 | 129.687 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 51.330 | 52.016 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 116.478 | 116.583 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 87.916 | 95.899 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 179.219 | 191.085 | — | — | — | — | — | — | — | — | — |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.15x | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | — |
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
| startup | 2.07 | 1.54 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 2.28 | 1.59 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 2.28 | 1.75 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 2.16 | 1.75 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 2.16 | 1.75 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 2.28 | 1.75 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 2.28 | 1.74 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 2.28 | 1.59 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 2.28 | 1.87 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.43 | 1.87 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 2.54 | 2.06 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 2.43 | 1.87 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 2.44 | 1.75 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 2.32 | 1.75 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 2.75 | 2.18 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 2.16 | 1.59 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 2.28 | 1.71 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 2.63 | 2.24 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 2.75 | 2.40 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 2.44 | 1.75 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 2.44 | 1.75 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 2.28 | 1.75 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 2.28 | 1.75 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 2.16 | 1.75 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 2.44 | 1.75 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 2.28 | 1.75 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 2.28 | 1.75 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 2.16 | 1.59 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 2.16 | 1.59 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 2.43 | 1.87 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 2.43 | 1.75 | — | — | — | — | — | — | — | — | — |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.070 | 0.717 | — | — | — | — | — |
| int_arith | 1.062 | 0.870 | — | — | — | — | — |
| float_arith | 1.050 | 0.824 | — | — | — | — | — |
| iter_fib | 1.016 | 0.935 | — | — | — | — | — |
| rec_fib | 0.954 | 0.819 | — | — | — | — | — |
| sieve | 0.980 | 0.795 | — | — | — | — | — |
| array_ops | 0.927 | 0.793 | — | — | — | — | — |
| matmul | 1.027 | 0.763 | — | — | — | — | — |
| call_overhead | 1.134 | 0.811 | — | — | — | — | — |
| string_build | 0.810 | 0.665 | — | — | — | — | — |
| object_alloc | 1.085 | 0.724 | — | — | — | — | — |
| gc_pressure | 1.151 | 0.912 | — | — | — | — | — |
| insertion_sort | 1.366 | 1.177 | — | — | — | — | — |
| collatz | 0.922 | 0.756 | — | — | — | — | — |
| nested_loops | 0.888 | 0.713 | — | — | — | — | — |
| slot_pressure | 1.180 | 1.022 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.495 |
| bbvm | 0.429 |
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

- JSON with raw samples, metadata and statuses: `full_wip.json`
- Per-launch end-to-end samples CSV: `full_wip_samples.csv`
- Per-launch peak RSS CSV: `full_wip_memory.csv`
- Raw steady-state batch samples CSV: `full_wip_steady_samples.csv`
- Raw warm-up iteration samples CSV: `full_wip_warmup_samples.csv`
- Summary CSV: `full_wip_summary.csv`

- End-to-end status counts: `{'ok': 62}`
- Steady-state status counts: `{'not_applicable': 2, 'unsupported': 60}`
