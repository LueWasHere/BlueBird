# Cross-language BlueBird benchmark results (expanded)

Dataset: `decode-linux-x86_64`  
Generated: 2026-12-22T10:28:31.100474+00:00  
BlueBird Git commit: `016100b12acb8d151999c4ae9d9f7fc454a0cd7a` on `optimize`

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
| startup | 0.430 | 0.378 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 172.332 | 174.539 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 343.214 | 366.620 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 87.066 | 88.820 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 172.527 | 175.830 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 177.254 | 175.504 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 361.357 | 359.165 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 56.218 | 57.273 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 147.217 | 148.996 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 14.284 | 13.951 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 187.062 | 182.971 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 100.772 | 100.951 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 209.479 | 227.030 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 32.597 | 31.872 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 114.766 | 113.312 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 148.028 | 150.303 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 272.078 | 281.900 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 12.548 | 12.372 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 37.121 | 37.231 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 127.510 | 131.614 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 257.227 | 257.493 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 166.577 | 166.402 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 307.080 | 312.838 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 109.278 | 99.543 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 243.621 | 248.843 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 88.100 | 90.170 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 206.295 | 217.307 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 78.059 | 78.684 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 170.815 | 178.733 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 129.668 | 134.741 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 259.060 | 267.729 | — | — | — | — | — | — | — | — | — |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.14x | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 1.00x | 1.10x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | — |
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
| startup | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 2.26 | 1.75 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 2.12 | 1.59 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 2.13 | 1.75 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 2.14 | 1.75 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 2.26 | 1.75 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 2.14 | 1.75 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 2.12 | 1.75 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 2.12 | 1.75 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.61 | 2.06 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 3.00 | 2.36 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 2.45 | 1.90 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 2.45 | 1.90 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 2.44 | 2.06 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 2.76 | 2.37 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 2.25 | 1.59 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 2.14 | 1.59 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 2.60 | 2.25 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 2.60 | 2.40 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 2.29 | 1.75 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 2.29 | 1.75 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 2.11 | 1.75 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 2.13 | 1.75 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 2.29 | 1.90 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 2.29 | 1.90 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 2.13 | 1.75 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 2.14 | 1.81 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 2.14 | 1.59 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 2.29 | 1.75 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 2.29 | 1.75 | — | — | — | — | — | — | — | — | — |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.711 | 0.524 | — | — | — | — | — |
| int_arith | 0.772 | 0.711 | — | — | — | — | — |
| float_arith | 0.827 | 0.715 | — | — | — | — | — |
| iter_fib | 0.825 | 0.681 | — | — | — | — | — |
| rec_fib | 0.892 | 0.768 | — | — | — | — | — |
| sieve | 0.740 | 0.594 | — | — | — | — | — |
| array_ops | 0.704 | 0.566 | — | — | — | — | — |
| matmul | 2.838 | 0.941 | — | — | — | — | — |
| call_overhead | 0.826 | 0.699 | — | — | — | — | — |
| string_build | 0.699 | 0.606 | — | — | — | — | — |
| object_alloc | 0.767 | 0.623 | — | — | — | — | — |
| gc_pressure | 0.911 | 0.786 | — | — | — | — | — |
| insertion_sort | 0.693 | 0.590 | — | — | — | — | — |
| collatz | 0.785 | 0.652 | — | — | — | — | — |
| nested_loops | 0.820 | 0.719 | — | — | — | — | — |
| slot_pressure | 0.909 | 0.766 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.430 |
| bbvm | 0.378 |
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

- JSON with raw samples, metadata and statuses: `decode-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `decode-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `decode-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `decode-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `decode-linux-x86_64_warmup_samples.csv`
- Summary CSV: `decode-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 62}`
- Steady-state status counts: `{'not_applicable': 2, 'unsupported': 60}`
