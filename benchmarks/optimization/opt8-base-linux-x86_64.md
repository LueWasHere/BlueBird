# Cross-language BlueBird benchmark results (expanded)

Dataset: `opt8-base-linux-x86_64`  
Generated: 2026-12-29T01:11:08.553030+00:00  
BlueBird Git commit: `95f569d2eca41b10264f5ded6047715c0ad398c7` on `HEAD`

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
| startup | 0.801 | 0.656 | — | — | — | — | — | — | — | — | 10.754 |
| int_arith (N=250000) | 97.276 | 104.244 | — | — | — | — | — | — | — | — | 50.591 |
| int_arith (N=500000) | 195.706 | 208.595 | — | — | — | — | — | — | — | — | 91.724 |
| float_arith (N=100000) | 58.894 | 58.483 | — | — | — | — | — | — | — | — | 27.923 |
| float_arith (N=200000) | 103.439 | 105.470 | — | — | — | — | — | — | — | — | 39.447 |
| iter_fib (REPS=10000) | 99.634 | 101.591 | — | — | — | — | — | — | — | — | 41.381 |
| iter_fib (REPS=20000) | 203.257 | 221.222 | — | — | — | — | — | — | — | — | 79.320 |
| rec_fib (N=24) | 40.025 | 42.064 | — | — | — | — | — | — | — | — | 16.516 |
| rec_fib (N=26) | 96.886 | 98.635 | — | — | — | — | — | — | — | — | 19.531 |
| sieve (N=2000) | 2.395 | 2.318 | — | — | — | — | — | — | — | — | 10.067 |
| sieve (N=5000) | 4.749 | 4.896 | — | — | — | — | — | — | — | — | 10.453 |
| array_ops (ROUNDS=400) | 63.333 | 62.830 | — | — | — | — | — | — | — | — | 25.122 |
| array_ops (ROUNDS=800) | 124.229 | 124.130 | — | — | — | — | — | — | — | — | 36.652 |
| matmul (N=32) | 18.531 | 20.429 | — | — | — | — | — | — | — | — | 14.885 |
| matmul (N=48) | 56.388 | 57.527 | — | — | — | — | — | — | — | — | 25.541 |
| call_overhead (N=250000) | 92.827 | 92.346 | — | — | — | — | — | — | — | — | 35.379 |
| call_overhead (N=500000) | 168.381 | 162.434 | — | — | — | — | — | — | — | — | 49.590 |
| string_build (N=8000) | 11.074 | 14.681 | — | — | — | — | — | — | — | — | 15.133 |
| string_build (N=20000) | 33.331 | 32.195 | — | — | — | — | — | — | — | — | 25.779 |
| object_alloc (N=100000) | 104.319 | 104.550 | — | — | — | — | — | — | — | — | 28.305 |
| object_alloc (N=200000) | 204.472 | 208.094 | — | — | — | — | — | — | — | — | 45.652 |
| gc_pressure (N=150000) | 95.588 | 101.156 | — | — | — | — | — | — | — | — | 34.301 |
| gc_pressure (N=300000) | 198.396 | 207.305 | — | — | — | — | — | — | — | — | 59.930 |
| insertion_sort (N=512) | 39.423 | 39.708 | — | — | — | — | — | — | — | — | 19.180 |
| insertion_sort (N=768) | 83.933 | 88.495 | — | — | — | — | — | — | — | — | 28.534 |
| collatz (N=2000) | 52.812 | 57.761 | — | — | — | — | — | — | — | — | 23.069 |
| collatz (N=4000) | 122.123 | 129.094 | — | — | — | — | — | — | — | — | 40.683 |
| nested_loops (N=400) | 46.498 | 47.942 | — | — | — | — | — | — | — | — | 21.028 |
| nested_loops (N=600) | 103.853 | 104.824 | — | — | — | — | — | — | — | — | 35.730 |
| slot_pressure (N=50000) | 77.844 | 84.534 | — | — | — | — | — | — | — | — | 24.245 |
| slot_pressure (N=100000) | 152.375 | 162.380 | — | — | — | — | — | — | — | — | 37.226 |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.22x | — | — | — | — | — | — | — | — | 0.07x |
| int_arith (N=250000) | 1.00x | 0.93x | — | — | — | — | — | — | — | — | 1.92x |
| int_arith (N=500000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | 2.13x |
| float_arith (N=100000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | 2.11x |
| float_arith (N=200000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | 2.62x |
| iter_fib (REPS=10000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | 2.41x |
| iter_fib (REPS=20000) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | 2.56x |
| rec_fib (N=24) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | 2.42x |
| rec_fib (N=26) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | 4.96x |
| sieve (N=2000) | 1.00x | 1.03x | — | — | — | — | — | — | — | — | 0.24x |
| sieve (N=5000) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | 0.45x |
| array_ops (ROUNDS=400) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | 2.52x |
| array_ops (ROUNDS=800) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | 3.39x |
| matmul (N=32) | 1.00x | 0.91x | — | — | — | — | — | — | — | — | 1.24x |
| matmul (N=48) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | 2.21x |
| call_overhead (N=250000) | 1.00x | 1.01x | — | — | — | — | — | — | — | — | 2.62x |
| call_overhead (N=500000) | 1.00x | 1.04x | — | — | — | — | — | — | — | — | 3.40x |
| string_build (N=8000) | 1.00x | 0.75x | — | — | — | — | — | — | — | — | 0.73x |
| string_build (N=20000) | 1.00x | 1.04x | — | — | — | — | — | — | — | — | 1.29x |
| object_alloc (N=100000) | 1.00x | 1.00x | — | — | — | — | — | — | — | — | 3.69x |
| object_alloc (N=200000) | 1.00x | 0.98x | — | — | — | — | — | — | — | — | 4.48x |
| gc_pressure (N=150000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | 2.79x |
| gc_pressure (N=300000) | 1.00x | 0.96x | — | — | — | — | — | — | — | — | 3.31x |
| insertion_sort (N=512) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | 2.06x |
| insertion_sort (N=768) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | 2.94x |
| collatz (N=2000) | 1.00x | 0.91x | — | — | — | — | — | — | — | — | 2.29x |
| collatz (N=4000) | 1.00x | 0.95x | — | — | — | — | — | — | — | — | 3.00x |
| nested_loops (N=400) | 1.00x | 0.97x | — | — | — | — | — | — | — | — | 2.21x |
| nested_loops (N=600) | 1.00x | 0.99x | — | — | — | — | — | — | — | — | 2.91x |
| slot_pressure (N=50000) | 1.00x | 0.92x | — | — | — | — | — | — | — | — | 3.21x |
| slot_pressure (N=100000) | 1.00x | 0.94x | — | — | — | — | — | — | — | — | 4.09x |

## Steady-state workload time (direct in-process measurement)

Milliseconds per workload invocation after in-process warm-up, amortized across the recorded batch. Lower is faster. Warm-up and measured batches run in the same process; raw batch totals are preserved in JSON/CSV. `—` means not directly measurable (BlueBird source/BBVM) or not available/skipped/failed.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | — | — | — | — | — | — | — | — | 36.600 |
| int_arith (N=500000) | — | — | — | — | — | — | — | — | — | — | 74.163 |
| float_arith (N=100000) | — | — | — | — | — | — | — | — | — | — | 12.979 |
| float_arith (N=200000) | — | — | — | — | — | — | — | — | — | — | 26.676 |
| iter_fib (REPS=10000) | — | — | — | — | — | — | — | — | — | — | 61.008 |
| iter_fib (REPS=20000) | — | — | — | — | — | — | — | — | — | — | 59.906 |
| rec_fib (N=24) | — | — | — | — | — | — | — | — | — | — | 3.731 |
| rec_fib (N=26) | — | — | — | — | — | — | — | — | — | — | 8.984 |
| sieve (N=2000) | — | — | — | — | — | — | — | — | — | — | 0.325 |
| sieve (N=5000) | — | — | — | — | — | — | — | — | — | — | 0.932 |
| array_ops (ROUNDS=400) | — | — | — | — | — | — | — | — | — | — | 11.582 |
| array_ops (ROUNDS=800) | — | — | — | — | — | — | — | — | — | — | 24.095 |
| matmul (N=32) | — | — | — | — | — | — | — | — | — | — | 4.179 |
| matmul (N=48) | — | — | — | — | — | — | — | — | — | — | 12.778 |
| call_overhead (N=250000) | — | — | — | — | — | — | — | — | — | — | 19.294 |
| call_overhead (N=500000) | — | — | — | — | — | — | — | — | — | — | 75.997 |
| string_build (N=8000) | — | — | — | — | — | — | — | — | — | — | 5.620 |
| string_build (N=20000) | — | — | — | — | — | — | — | — | — | — | 10.469 |
| object_alloc (N=100000) | — | — | — | — | — | — | — | — | — | — | 17.370 |
| object_alloc (N=200000) | — | — | — | — | — | — | — | — | — | — | 30.880 |
| gc_pressure (N=150000) | — | — | — | — | — | — | — | — | — | — | 24.191 |
| gc_pressure (N=300000) | — | — | — | — | — | — | — | — | — | — | 45.480 |
| insertion_sort (N=512) | — | — | — | — | — | — | — | — | — | — | 7.348 |
| insertion_sort (N=768) | — | — | — | — | — | — | — | — | — | — | 16.588 |
| collatz (N=2000) | — | — | — | — | — | — | — | — | — | — | 11.721 |
| collatz (N=4000) | — | — | — | — | — | — | — | — | — | — | 26.191 |
| nested_loops (N=400) | — | — | — | — | — | — | — | — | — | — | 9.778 |
| nested_loops (N=600) | — | — | — | — | — | — | — | — | — | — | 24.287 |
| slot_pressure (N=50000) | — | — | — | — | — | — | — | — | — | — | 11.910 |
| slot_pressure (N=100000) | — | — | — | — | — | — | — | — | — | — | 23.919 |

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
| startup | 1.78 | 1.63 | — | — | — | — | — | — | — | — | 9.28 |
| int_arith (N=250000) | 2.13 | 1.77 | — | — | — | — | — | — | — | — | 9.39 |
| int_arith (N=500000) | 2.13 | 1.77 | — | — | — | — | — | — | — | — | 9.50 |
| float_arith (N=100000) | 2.10 | 1.76 | — | — | — | — | — | — | — | — | 9.81 |
| float_arith (N=200000) | 2.11 | 1.82 | — | — | — | — | — | — | — | — | 9.69 |
| iter_fib (REPS=10000) | 2.19 | 1.82 | — | — | — | — | — | — | — | — | 9.46 |
| iter_fib (REPS=20000) | 2.17 | 1.77 | — | — | — | — | — | — | — | — | 9.39 |
| rec_fib (N=24) | 2.14 | 1.77 | — | — | — | — | — | — | — | — | 9.34 |
| rec_fib (N=26) | 2.13 | 1.77 | — | — | — | — | — | — | — | — | 9.52 |
| sieve (N=2000) | 2.13 | 2.04 | — | — | — | — | — | — | — | — | 9.39 |
| sieve (N=5000) | 2.44 | 2.08 | — | — | — | — | — | — | — | — | 9.34 |
| array_ops (ROUNDS=400) | 2.19 | 1.77 | — | — | — | — | — | — | — | — | 9.34 |
| array_ops (ROUNDS=800) | 2.15 | 1.77 | — | — | — | — | — | — | — | — | 9.39 |
| matmul (N=32) | 2.28 | 1.92 | — | — | — | — | — | — | — | — | 9.62 |
| matmul (N=48) | 2.57 | 2.23 | — | — | — | — | — | — | — | — | 9.55 |
| call_overhead (N=250000) | 2.17 | 1.77 | — | — | — | — | — | — | — | — | 9.29 |
| call_overhead (N=500000) | 2.11 | 1.77 | — | — | — | — | — | — | — | — | 9.55 |
| string_build (N=8000) | 2.48 | 2.32 | — | — | — | — | — | — | — | — | 9.38 |
| string_build (N=20000) | 2.59 | 2.42 | — | — | — | — | — | — | — | — | 9.62 |
| object_alloc (N=100000) | 2.07 | 1.89 | — | — | — | — | — | — | — | — | 9.39 |
| object_alloc (N=200000) | 2.12 | 1.77 | — | — | — | — | — | — | — | — | 9.41 |
| gc_pressure (N=150000) | 2.07 | 1.82 | — | — | — | — | — | — | — | — | 9.39 |
| gc_pressure (N=300000) | 2.11 | 1.77 | — | — | — | — | — | — | — | — | 9.54 |
| insertion_sort (N=512) | 2.12 | 1.77 | — | — | — | — | — | — | — | — | 9.34 |
| insertion_sort (N=768) | 2.11 | 1.82 | — | — | — | — | — | — | — | — | 9.34 |
| collatz (N=2000) | 2.12 | 1.77 | — | — | — | — | — | — | — | — | 9.50 |
| collatz (N=4000) | 2.15 | 1.76 | — | — | — | — | — | — | — | — | 9.28 |
| nested_loops (N=400) | 2.12 | 1.77 | — | — | — | — | — | — | — | — | 9.39 |
| nested_loops (N=600) | 2.21 | 1.82 | — | — | — | — | — | — | — | — | 9.34 |
| slot_pressure (N=50000) | 2.13 | 1.76 | — | — | — | — | — | — | — | — | 9.34 |
| slot_pressure (N=100000) | 2.13 | 1.77 | — | — | — | — | — | — | — | — | 9.39 |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.012 | 0.861 | — | — | — | — | — |
| int_arith | 1.332 | 1.107 | — | — | — | — | — |
| float_arith | 1.412 | 1.089 | — | — | — | — | — |
| iter_fib | 1.098 | 1.207 | — | — | — | — | — |
| rec_fib | 1.123 | 2.192 | — | — | — | — | — |
| sieve | 1.182 | 1.006 | — | — | — | — | — |
| array_ops | 1.440 | 0.849 | — | — | — | — | — |
| matmul | 1.286 | 1.040 | — | — | — | — | — |
| call_overhead | 1.267 | 0.805 | — | — | — | — | — |
| string_build | 1.455 | 1.327 | — | — | — | — | — |
| object_alloc | 0.926 | 0.868 | — | — | — | — | — |
| gc_pressure | 1.355 | 1.091 | — | — | — | — | — |
| insertion_sort | 1.324 | 0.890 | — | — | — | — | — |
| collatz | 1.095 | 0.817 | — | — | — | — | — |
| nested_loops | 1.129 | 0.872 | — | — | — | — | — |
| slot_pressure | 1.294 | 0.903 | — | — | — | — | — |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.801 |
| bbvm | 0.656 |
| c | — |
| cpp | — |
| rust | — |
| go | — |
| java | — |
| node | — |
| lua | — |
| luajit | — |
| python | 10.754 |

## Skipped, unsupported and failed cells

No benchmark end-to-end cell failed during this run.

No steady-state measurement cell failed during this run.

Skipped/unsupported rows are preserved in the JSON and summary CSV with explicit status and reason strings.

## Raw data and status counts

- JSON with raw samples, metadata and statuses: `opt8-base-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `opt8-base-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `opt8-base-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `opt8-base-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `opt8-base-linux-x86_64_warmup_samples.csv`
- Summary CSV: `opt8-base-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 93}`
- Steady-state status counts: `{'not_applicable': 3, 'unsupported': 60, 'ok': 30}`
