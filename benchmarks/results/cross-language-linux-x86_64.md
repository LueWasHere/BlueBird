# Cross-language BlueBird benchmark results

Generated: 2026-12-22T07:59:55.206992+00:00

See [METHODOLOGY.md](../METHODOLOGY.md) for the protocol, measurement boundaries and known limitations.

## Environment and configuration

- CPU: 12th Gen Intel(R) Core(TM) i7-12700H
- CPU affinity: [2]
- RAM total: 15525792 KiB
- OS: Ubuntu 26.04.1 LTS (7.0.0-48-generic, x86_64)
- BlueBird Git commit: 7d822343820699daddc8cd8a394d64b163e23980 (branch `experiment/cross-language-benchmarks`)
- c: gcc (Ubuntu 15.2.0-16ubuntu1) 15.2.0
- cpp: g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0
- rust: rustc 1.100.1 (20ddd0171 2026-11-25)
- node: v22.22.1
- python_runtime: CPython 3.14.4
- Warm-up launches per cell: 2
- Measured launches per cell: 9
- Child timeout: 120.0 s
- Random seed: 47
- C flags: `-O3 -std=c17 -ffp-contract=off -Wall -Wextra`
- C++ flags: `-O3 -std=c++17 -ffp-contract=off -Wall -Wextra`
- Rust flags: `-C opt-level=3 -C debuginfo=0`
- BlueBird BBVM image build: `build/bluebird build FILE.bb --release --strip -o IMAGE.bbc`
- Timing boundary: fresh process from launch through exit (see methodology).

## Median wall time

Milliseconds per fresh process, including startup and (for BlueBird source) compilation. Lower is faster. `—` means the implementation was skipped or failed; see the failure section.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Node.js | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.486 | 0.412 | 0.379 | 0.719 | 0.524 | 61.776 | 8.080 |
| int_arith (N=250000) | 258.329 | 254.884 | 1.324 | 1.753 | 1.404 | 68.360 | 44.602 |
| int_arith (N=500000) | 520.436 | 515.266 | 2.071 | 2.563 | 2.138 | 72.237 | 79.380 |
| float_arith (N=100000) | 133.968 | 133.355 | 1.022 | 1.414 | 1.137 | 65.513 | 21.400 |
| float_arith (N=200000) | 267.357 | 265.677 | 1.495 | 1.982 | 1.491 | 65.842 | 34.751 |
| iter_fib (REPS=10000) | 267.435 | 267.028 | 0.738 | 1.093 | 0.680 | 66.105 | 36.771 |
| iter_fib (REPS=20000) | 537.664 | 536.711 | 0.918 | 1.202 | 0.708 | 66.532 | 63.648 |
| rec_fib (N=24) | 83.821 | 82.926 | 0.619 | 0.896 | 0.751 | 66.076 | 12.173 |
| rec_fib (N=26) | 218.929 | 215.771 | 0.760 | 1.149 | 0.944 | 66.054 | 17.870 |
| sieve (N=2000) | 14.862 | 14.959 | 0.447 | 0.828 | 0.490 | 64.589 | 8.774 |
| sieve (N=5000) | 178.882 | 185.176 | 0.528 | 0.947 | 0.545 | 64.981 | 9.564 |
| array_ops (ROUNDS=400) | 154.136 | 153.131 | 0.546 | 0.889 | 0.680 | 67.819 | 21.864 |
| array_ops (ROUNDS=800) | 306.815 | 309.677 | 0.616 | 1.038 | 0.736 | 70.200 | 35.098 |
| matmul (N=32) | 47.353 | 47.306 | 0.550 | 1.006 | 0.635 | 69.689 | 13.146 |
| matmul (N=48) | 161.124 | 161.631 | 0.576 | 1.028 | 0.740 | 67.549 | 22.859 |
| call_overhead (N=250000) | 183.803 | 182.629 | 0.580 | 1.100 | 0.784 | 66.673 | 26.350 |
| call_overhead (N=500000) | 368.345 | 365.779 | 0.845 | 1.249 | 0.876 | 67.394 | 43.386 |
| string_build (N=8000) | 16.879 | 16.474 | 0.452 | 0.824 | 0.529 | 66.453 | 11.031 |
| string_build (N=20000) | 47.134 | 47.219 | 0.540 | 1.022 | 0.672 | 66.463 | 18.616 |
| object_alloc (N=100000) | 166.057 | 165.989 | 1.326 | 1.881 | 1.412 | 66.562 | 23.758 |
| object_alloc (N=200000) | 332.283 | 331.759 | 2.042 | 2.851 | 2.182 | 66.890 | 40.227 |
| gc_pressure (N=150000) | 222.162 | 218.799 | 1.361 | 1.716 | 1.793 | 68.787 | 31.291 |
| gc_pressure (N=300000) | 443.889 | 438.193 | 2.134 | 2.534 | 2.850 | 68.357 | 52.464 |
| insertion_sort (N=512) | 118.095 | 116.424 | 0.425 | 0.802 | 0.614 | 67.358 | 15.254 |
| insertion_sort (N=768) | 300.786 | 301.422 | 0.582 | 1.025 | 0.706 | 69.783 | 25.195 |
| collatz (N=2000) | 134.339 | 132.358 | 0.663 | 1.106 | 0.766 | 66.517 | 20.005 |
| collatz (N=4000) | 302.714 | 297.090 | 0.879 | 1.321 | 0.859 | 67.463 | 34.360 |
| nested_loops (N=400) | 112.829 | 111.886 | 0.635 | 1.083 | 0.695 | 67.530 | 18.889 |
| nested_loops (N=600) | 251.025 | 249.533 | 0.791 | 1.168 | 0.842 | 66.537 | 32.240 |
| slot_pressure (N=50000) | 192.071 | 188.531 | 0.801 | 1.226 | 0.843 | 66.693 | 20.812 |
| slot_pressure (N=100000) | 383.956 | 376.865 | 1.079 | 1.596 | 1.065 | 67.825 | 33.276 |

## Relative performance against BlueBird source

Ratios are `BlueBird source median / implementation median`; values above 1 mean the implementation is faster than running BlueBird from source. This ratio includes startup/compilation at the same measurement boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Node.js | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.18x | 1.28x | 0.68x | 0.93x | 0.01x | 0.06x |
| int_arith (N=250000) | 1.00x | 1.01x | 195.17x | 147.36x | 183.96x | 3.78x | 5.79x |
| int_arith (N=500000) | 1.00x | 1.01x | 251.34x | 203.05x | 243.45x | 7.20x | 6.56x |
| float_arith (N=100000) | 1.00x | 1.00x | 131.02x | 94.72x | 117.81x | 2.04x | 6.26x |
| float_arith (N=200000) | 1.00x | 1.01x | 178.78x | 134.91x | 179.35x | 4.06x | 7.69x |
| iter_fib (REPS=10000) | 1.00x | 1.00x | 362.56x | 244.69x | 393.51x | 4.05x | 7.27x |
| iter_fib (REPS=20000) | 1.00x | 1.00x | 585.61x | 447.47x | 758.96x | 8.08x | 8.45x |
| rec_fib (N=24) | 1.00x | 1.01x | 135.43x | 93.52x | 111.62x | 1.27x | 6.89x |
| rec_fib (N=26) | 1.00x | 1.01x | 288.13x | 190.60x | 231.93x | 3.31x | 12.25x |
| sieve (N=2000) | 1.00x | 0.99x | 33.22x | 17.95x | 30.30x | 0.23x | 1.69x |
| sieve (N=5000) | 1.00x | 0.97x | 338.92x | 188.84x | 328.37x | 2.75x | 18.70x |
| array_ops (ROUNDS=400) | 1.00x | 1.01x | 282.49x | 173.44x | 226.67x | 2.27x | 7.05x |
| array_ops (ROUNDS=800) | 1.00x | 0.99x | 497.90x | 295.69x | 417.14x | 4.37x | 8.74x |
| matmul (N=32) | 1.00x | 1.00x | 86.10x | 47.08x | 74.52x | 0.68x | 3.60x |
| matmul (N=48) | 1.00x | 1.00x | 279.82x | 156.72x | 217.62x | 2.39x | 7.05x |
| call_overhead (N=250000) | 1.00x | 1.01x | 316.65x | 167.08x | 234.38x | 2.76x | 6.98x |
| call_overhead (N=500000) | 1.00x | 1.01x | 435.97x | 294.83x | 420.42x | 5.47x | 8.49x |
| string_build (N=8000) | 1.00x | 1.02x | 37.32x | 20.48x | 31.91x | 0.25x | 1.53x |
| string_build (N=20000) | 1.00x | 1.00x | 87.28x | 46.13x | 70.10x | 0.71x | 2.53x |
| object_alloc (N=100000) | 1.00x | 1.00x | 125.19x | 88.26x | 117.58x | 2.49x | 6.99x |
| object_alloc (N=200000) | 1.00x | 1.00x | 162.75x | 116.54x | 152.30x | 4.97x | 8.26x |
| gc_pressure (N=150000) | 1.00x | 1.02x | 163.19x | 129.44x | 123.92x | 3.23x | 7.10x |
| gc_pressure (N=300000) | 1.00x | 1.01x | 207.97x | 175.16x | 155.74x | 6.49x | 8.46x |
| insertion_sort (N=512) | 1.00x | 1.01x | 277.81x | 147.23x | 192.44x | 1.75x | 7.74x |
| insertion_sort (N=768) | 1.00x | 1.00x | 516.38x | 293.55x | 426.21x | 4.31x | 11.94x |
| collatz (N=2000) | 1.00x | 1.01x | 202.73x | 121.46x | 175.28x | 2.02x | 6.72x |
| collatz (N=4000) | 1.00x | 1.02x | 344.52x | 229.15x | 352.44x | 4.49x | 8.81x |
| nested_loops (N=400) | 1.00x | 1.01x | 177.64x | 104.14x | 162.40x | 1.67x | 5.97x |
| nested_loops (N=600) | 1.00x | 1.01x | 317.36x | 214.86x | 298.20x | 3.77x | 7.79x |
| slot_pressure (N=50000) | 1.00x | 1.02x | 239.83x | 156.64x | 227.87x | 2.88x | 9.23x |
| slot_pressure (N=100000) | 1.00x | 1.02x | 355.96x | 240.51x | 360.40x | 5.66x | 11.54x |

## Peak resident memory

Maximum observed `ru_maxrss` in MiB across measured runs. Includes each runtime's own loading and data structures, and for BlueBird source includes compiler memory.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Node.js | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 2.12 | 1.57 | 1.51 | 3.75 | 2.00 | 56.39 | 9.59 |
| int_arith (N=250000) | 2.18 | 1.64 | 1.82 | 3.94 | 1.97 | 62.57 | 9.67 |
| int_arith (N=500000) | 2.25 | 1.64 | 1.76 | 3.91 | 2.00 | 62.57 | 9.62 |
| float_arith (N=100000) | 2.25 | 1.64 | 1.82 | 3.95 | 2.01 | 62.56 | 10.04 |
| float_arith (N=200000) | 2.25 | 1.64 | 1.76 | 3.95 | 2.00 | 62.57 | 9.97 |
| iter_fib (REPS=10000) | 2.25 | 1.64 | 1.76 | 3.93 | 2.01 | 62.48 | 9.55 |
| iter_fib (REPS=20000) | 2.25 | 1.64 | 1.76 | 3.95 | 2.00 | 62.61 | 9.60 |
| rec_fib (N=24) | 2.25 | 1.64 | 1.76 | 3.93 | 1.98 | 62.36 | 9.67 |
| rec_fib (N=26) | 2.12 | 1.64 | 1.76 | 3.91 | 1.98 | 62.38 | 9.67 |
| sieve (N=2000) | 2.59 | 2.11 | 1.82 | 3.93 | 1.98 | 56.50 | 9.60 |
| sieve (N=5000) | 2.98 | 2.39 | 1.76 | 3.93 | 2.00 | 56.46 | 9.71 |
| array_ops (ROUNDS=400) | 2.50 | 1.95 | 1.82 | 3.95 | 2.00 | 63.96 | 9.55 |
| array_ops (ROUNDS=800) | 2.28 | 1.95 | 1.82 | 3.95 | 2.01 | 63.96 | 9.60 |
| matmul (N=32) | 2.50 | 2.11 | 1.76 | 3.93 | 1.98 | 63.06 | 9.82 |
| matmul (N=48) | 2.81 | 2.42 | 1.98 | 3.95 | 2.14 | 62.78 | 9.72 |
| call_overhead (N=250000) | 2.18 | 1.64 | 1.82 | 3.90 | 1.98 | 62.63 | 9.59 |
| call_overhead (N=500000) | 2.25 | 1.64 | 1.76 | 3.95 | 1.98 | 62.55 | 9.60 |
| string_build (N=8000) | 2.66 | 2.29 | 1.82 | 3.95 | 2.00 | 62.54 | 9.67 |
| string_build (N=20000) | 2.72 | 2.45 | 1.76 | 4.08 | 2.16 | 62.61 | 9.75 |
| object_alloc (N=100000) | 2.28 | 1.79 | 1.76 | 3.94 | 2.01 | 62.91 | 9.59 |
| object_alloc (N=200000) | 2.41 | 1.79 | 1.76 | 3.94 | 2.01 | 62.92 | 9.64 |
| gc_pressure (N=150000) | 2.18 | 1.79 | 1.82 | 3.89 | 2.01 | 63.51 | 9.67 |
| gc_pressure (N=300000) | 2.25 | 1.79 | 1.76 | 3.95 | 1.99 | 64.49 | 9.59 |
| insertion_sort (N=512) | 2.28 | 1.79 | 1.76 | 3.95 | 2.00 | 63.05 | 9.60 |
| insertion_sort (N=768) | 2.40 | 2.01 | 1.76 | 3.93 | 1.99 | 63.24 | 9.55 |
| collatz (N=2000) | 2.18 | 1.64 | 1.76 | 3.93 | 1.99 | 62.24 | 9.60 |
| collatz (N=4000) | 2.25 | 1.64 | 1.76 | 3.93 | 2.01 | 62.30 | 9.60 |
| nested_loops (N=400) | 2.19 | 1.64 | 1.82 | 3.93 | 1.98 | 62.29 | 9.64 |
| nested_loops (N=600) | 2.12 | 1.64 | 1.82 | 3.95 | 2.00 | 62.29 | 9.64 |
| slot_pressure (N=50000) | 2.12 | 1.79 | 1.76 | 3.93 | 1.99 | 62.82 | 9.67 |
| slot_pressure (N=100000) | 2.25 | 1.79 | 1.76 | 3.95 | 1.98 | 62.86 | 9.60 |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes and Node.js have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird source check | BBVM image build | C | C++ | Rust |
|:--|--:|--:|--:|--:|--:|
| startup | 0.613 | 0.540 | 20.471 | 168.807 | 57.097 |
| int_arith | 0.781 | 0.649 | 25.986 | 174.648 | 90.194 |
| float_arith | 0.798 | 0.692 | 25.634 | 178.350 | 91.141 |
| iter_fib | 0.759 | 0.648 | 26.912 | 179.653 | 93.420 |
| rec_fib | 0.748 | 0.583 | 26.023 | 180.371 | 91.444 |
| sieve | 0.663 | 0.569 | 39.852 | 214.334 | 97.250 |
| array_ops | 0.772 | 0.590 | 34.992 | 239.833 | 111.645 |
| matmul | 0.714 | 0.682 | 40.863 | 238.959 | 114.518 |
| call_overhead | 0.776 | 0.668 | 26.831 | 178.665 | 90.318 |
| string_build | 0.682 | 0.559 | 45.269 | 192.902 | 101.422 |
| object_alloc | 0.901 | 0.812 | 28.122 | 193.405 | 92.965 |
| gc_pressure | 0.840 | 0.720 | 27.522 | 179.296 | 94.531 |
| insertion_sort | 0.708 | 0.583 | 33.153 | 214.461 | 110.095 |
| collatz | 0.804 | 0.668 | 30.583 | 193.012 | 99.248 |
| nested_loops | 0.804 | 0.698 | 27.412 | 184.018 | 93.026 |
| slot_pressure | 0.852 | 0.712 | 29.899 | 186.722 | 95.202 |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token. Its median is shown below; subtracting it from a workload's wall median gives the `estimated_workload_ms` column in the CSV. That subtraction is a derived estimate, noisy when the workload time is near the process-startup floor, and is not used as the primary metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.486 |
| bbvm | 0.412 |
| c | 0.379 |
| cpp | 0.719 |
| rust | 0.524 |
| node | 61.776 |
| python | 8.080 |

## Failed and skipped cells

### Unavailable target toolchains

- `go`: toolchain not found: go
- `java`: toolchain not found: javac/java
- `lua`: toolchain not found: lua
- `luajit`: toolchain not found: luajit

No benchmark cell failed during this run.

Skipped rows are preserved in the JSON and summary CSV with `status=skipped` and the missing-toolchain reason.

## Raw data

- JSON with raw nanosecond samples and RSS: `cross-language-linux-x86_64.json`
- Per-launch timing samples CSV: `cross-language-linux-x86_64_samples.csv`
- Per-cell peak RSS samples CSV: `cross-language-linux-x86_64_memory.csv`
- Summary CSV: `cross-language-linux-x86_64_summary.csv`
