# Cross-language BlueBird benchmark results (expanded)

Dataset: `baseline-linux-x86_64`  
Generated: 2026-12-22T10:14:10.439147+00:00  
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
| startup | 0.430 | 0.376 | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 265.501 | 262.378 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 530.153 | 522.432 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 142.108 | 139.804 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 281.971 | 280.062 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 286.044 | 278.658 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 546.133 | 541.727 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 84.338 | 84.117 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 223.093 | 216.671 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 15.333 | 15.277 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 189.284 | 185.558 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 154.641 | 152.841 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 306.275 | 303.446 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 47.615 | 47.448 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 164.586 | 162.973 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 186.155 | 184.105 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 377.239 | 370.235 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 19.136 | 19.184 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 49.729 | 49.549 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 174.296 | 174.174 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 361.166 | 354.566 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 226.709 | 223.007 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 462.501 | 457.036 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 121.499 | 120.162 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 307.482 | 305.379 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 136.629 | 134.458 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 353.483 | 341.284 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 128.332 | 129.723 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 281.552 | 281.770 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 215.755 | 207.412 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 452.478 | 495.446 | — | — | — | — | — | — | — | — | — |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.14x | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 1.00x | 1.03x | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 1.00x | 1.03x | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 1.00x | 1.02x | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 1.00x | 1.04x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 1.00x | 1.04x | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 1.00x | 0.91x | — | — | — | — | — | — | — | — | — |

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
| int_arith (N=250000) | 2.25 | 1.59 | — | — | — | — | — | — | — | — | — |
| int_arith (N=500000) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| float_arith (N=100000) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| float_arith (N=200000) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=10000) | 2.26 | 1.59 | — | — | — | — | — | — | — | — | — |
| iter_fib (REPS=20000) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=24) | 2.25 | 1.59 | — | — | — | — | — | — | — | — | — |
| rec_fib (N=26) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| sieve (N=2000) | 2.51 | 2.06 | — | — | — | — | — | — | — | — | — |
| sieve (N=5000) | 2.99 | 2.34 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=400) | 2.41 | 1.90 | — | — | — | — | — | — | — | — | — |
| array_ops (ROUNDS=800) | 2.29 | 1.90 | — | — | — | — | — | — | — | — | — |
| matmul (N=32) | 2.44 | 2.06 | — | — | — | — | — | — | — | — | — |
| matmul (N=48) | 2.75 | 2.37 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=250000) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| call_overhead (N=500000) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| string_build (N=8000) | 2.60 | 2.25 | — | — | — | — | — | — | — | — | — |
| string_build (N=20000) | 2.60 | 2.40 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=100000) | 2.29 | 1.75 | — | — | — | — | — | — | — | — | — |
| object_alloc (N=200000) | 2.29 | 1.75 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=150000) | 2.13 | 1.75 | — | — | — | — | — | — | — | — | — |
| gc_pressure (N=300000) | 2.26 | 1.75 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=512) | 2.28 | 1.75 | — | — | — | — | — | — | — | — | — |
| insertion_sort (N=768) | 2.29 | 1.90 | — | — | — | — | — | — | — | — | — |
| collatz (N=2000) | 2.13 | 1.59 | — | — | — | — | — | — | — | — | — |
| collatz (N=4000) | 2.12 | 1.75 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=400) | 2.12 | 1.59 | — | — | — | — | — | — | — | — | — |
| nested_loops (N=600) | 2.10 | 1.59 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=50000) | 2.11 | 1.75 | — | — | — | — | — | — | — | — | — |
| slot_pressure (N=100000) | 2.11 | 1.75 | — | — | — | — | — | — | — | — | — |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.562 | 0.524 | — | — | — | — | — |
| int_arith | 0.845 | 0.701 | — | — | — | — | — |
| float_arith | 0.871 | 0.746 | — | — | — | — | — |
| iter_fib | 0.774 | 0.659 | — | — | — | — | — |
| rec_fib | 0.759 | 0.621 | — | — | — | — | — |
| sieve | 0.730 | 0.598 | — | — | — | — | — |
| array_ops | 0.754 | 0.599 | — | — | — | — | — |
| matmul | 0.728 | 0.603 | — | — | — | — | — |
| call_overhead | 0.842 | 0.657 | — | — | — | — | — |
| string_build | 0.729 | 0.592 | — | — | — | — | — |
| object_alloc | 0.867 | 0.686 | — | — | — | — | — |
| gc_pressure | 0.839 | 0.717 | — | — | — | — | — |
| insertion_sort | 1.772 | 0.674 | — | — | — | — | — |
| collatz | 0.747 | 0.632 | — | — | — | — | — |
| nested_loops | 0.883 | 0.719 | — | — | — | — | — |
| slot_pressure | 0.964 | 0.868 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.430 |
| bbvm | 0.376 |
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

- JSON with raw samples, metadata and statuses: `baseline-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `baseline-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `baseline-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `baseline-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `baseline-linux-x86_64_warmup_samples.csv`
- Summary CSV: `baseline-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 62}`
- Steady-state status counts: `{'not_applicable': 2, 'unsupported': 60}`
