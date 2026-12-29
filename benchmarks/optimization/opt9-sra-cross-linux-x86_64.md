# Cross-language BlueBird benchmark results (expanded)

Dataset: `opt9-sra-cross-linux-x86_64`  
Generated: 2026-12-29T02:30:27.894699+00:00  
BlueBird Git commit: `62466c68f4dfe75bb3fd610952e370305388387c` on `optimize`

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
- BlueBird build (user reported, unverified): `gcc -O3 -DNDEBUG`
- Warm-up launches per cell: 2
- Measured launches per cell: 9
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
| startup | 0.734 | 0.703 | 0.455 | 0.927 | 0.733 | 0.966 | 19.819 | 69.795 | 0.919 | 0.935 | 10.189 |
| int_arith (N=250000) | 2.403 | 2.518 | 1.429 | 2.098 | 1.638 | 2.012 | 23.876 | 76.237 | 3.819 | 3.465 | 47.416 |
| int_arith (N=500000) | 4.074 | 4.130 | 2.384 | 3.169 | 2.714 | 2.950 | 25.601 | 79.496 | 6.292 | 5.174 | 85.996 |
| float_arith (N=100000) | 2.261 | 2.661 | 1.255 | 1.736 | 1.618 | 1.917 | 23.710 | 79.138 | 2.721 | 1.849 | 25.516 |
| float_arith (N=200000) | 3.502 | 3.321 | 1.643 | 2.447 | 1.812 | 2.388 | 23.580 | 72.992 | 4.101 | 2.152 | 37.853 |
| iter_fib (REPS=10000) | 3.722 | 3.184 | 0.956 | 1.296 | 0.829 | 1.702 | 25.456 | 76.806 | 3.847 | 1.349 | 43.500 |
| iter_fib (REPS=20000) | 6.412 | 6.321 | 0.955 | 1.647 | 1.147 | 1.624 | 27.012 | 78.255 | 6.862 | 1.762 | 73.185 |
| rec_fib (N=24) | 2.265 | 2.018 | 0.537 | 1.275 | 0.749 | 1.348 | 20.672 | 72.684 | 3.206 | 1.685 | 13.664 |
| rec_fib (N=26) | 4.129 | 4.003 | 0.794 | 1.450 | 1.337 | 1.665 | 21.233 | 72.337 | 7.341 | 2.255 | 19.296 |
| sieve (N=2000) | 0.890 | 0.594 | 0.489 | 0.948 | 0.590 | 1.119 | 19.888 | 69.349 | 1.199 | 1.030 | 10.492 |
| sieve (N=5000) | 1.044 | 0.896 | 0.482 | 1.014 | 0.803 | 1.057 | 19.436 | 70.880 | 1.032 | 0.945 | 11.108 |
| array_ops (ROUNDS=400) | 2.178 | 1.935 | 0.672 | 1.105 | 0.926 | 1.266 | 24.484 | 73.295 | 3.132 | 1.352 | 23.946 |
| array_ops (ROUNDS=800) | 3.367 | 3.335 | 0.769 | 1.293 | 0.823 | 1.240 | 26.072 | 75.523 | 4.608 | 1.969 | 38.469 |
| matmul (N=32) | 1.295 | 1.156 | 0.623 | 1.297 | 0.738 | 1.230 | 20.295 | 74.125 | 1.888 | 1.207 | 15.154 |
| matmul (N=48) | 2.263 | 2.183 | 0.639 | 1.262 | 1.026 | 1.377 | 21.799 | 75.326 | 3.610 | 1.421 | 24.740 |
| call_overhead (N=250000) | 3.633 | 3.131 | 0.716 | 1.322 | 1.119 | 1.386 | 23.995 | 71.540 | 6.162 | 1.650 | 28.141 |
| call_overhead (N=500000) | 6.311 | 5.679 | 0.987 | 1.520 | 1.140 | 1.622 | 22.704 | 70.266 | 11.077 | 2.103 | 44.530 |
| string_build (N=8000) | 0.951 | 0.776 | 0.654 | 1.179 | 0.720 | 1.148 | 33.987 | 75.835 | 2.020 | 1.177 | 13.020 |
| string_build (N=20000) | 1.101 | 0.925 | 0.480 | 1.029 | 0.908 | 0.997 | 34.334 | 70.673 | 2.775 | 1.288 | 20.915 |
| object_alloc (N=100000) | 1.225 | 1.251 | 1.552 | 2.025 | 1.512 | 2.823 | 24.004 | 71.767 | 10.374 | 1.457 | 26.677 |
| object_alloc (N=200000) | 1.503 | 1.749 | 2.261 | 3.173 | 2.341 | 4.631 | 27.848 | 73.069 | 20.526 | 1.496 | 40.719 |
| gc_pressure (N=150000) | 1.951 | 1.709 | 1.524 | 1.872 | 2.290 | 4.405 | 26.770 | 73.325 | 12.306 | 1.679 | 32.497 |
| gc_pressure (N=300000) | 2.860 | 2.688 | 2.317 | 2.895 | 2.978 | 6.819 | 30.418 | 71.398 | 23.205 | 1.527 | 53.798 |
| insertion_sort (N=512) | 1.680 | 1.647 | 0.615 | 1.289 | 0.767 | 1.105 | 21.105 | 74.965 | 1.898 | 1.366 | 17.617 |
| insertion_sort (N=768) | 2.349 | 2.199 | 0.709 | 1.354 | 0.914 | 1.072 | 24.054 | 75.989 | 3.054 | 1.285 | 27.480 |
| collatz (N=2000) | 1.752 | 1.753 | 0.679 | 1.402 | 0.993 | 1.535 | 23.860 | 80.208 | 5.668 | 1.842 | 22.802 |
| collatz (N=4000) | 3.256 | 2.713 | 0.974 | 1.643 | 1.210 | 1.738 | 24.610 | 73.739 | 9.353 | 2.805 | 36.555 |
| nested_loops (N=400) | 1.875 | 1.792 | 0.672 | 1.285 | 0.955 | 1.483 | 22.731 | 74.288 | 2.543 | 1.234 | 21.547 |
| nested_loops (N=600) | 2.945 | 2.608 | 0.829 | 1.349 | 1.319 | 1.473 | 22.288 | 72.848 | 4.449 | 1.689 | 34.453 |
| slot_pressure (N=50000) | 2.109 | 2.011 | 0.882 | 1.242 | 1.081 | 1.322 | 23.844 | 75.361 | 4.193 | 1.856 | 22.325 |
| slot_pressure (N=100000) | 3.859 | 3.673 | 1.378 | 1.978 | 1.329 | 1.795 | 25.180 | 74.931 | 7.147 | 2.222 | 34.817 |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.04x | 1.61x | 0.79x | 1.00x | 0.76x | 0.04x | 0.01x | 0.80x | 0.79x | 0.07x |
| int_arith (N=250000) | 1.00x | 0.95x | 1.68x | 1.14x | 1.47x | 1.19x | 0.10x | 0.03x | 0.63x | 0.69x | 0.05x |
| int_arith (N=500000) | 1.00x | 0.99x | 1.71x | 1.29x | 1.50x | 1.38x | 0.16x | 0.05x | 0.65x | 0.79x | 0.05x |
| float_arith (N=100000) | 1.00x | 0.85x | 1.80x | 1.30x | 1.40x | 1.18x | 0.10x | 0.03x | 0.83x | 1.22x | 0.09x |
| float_arith (N=200000) | 1.00x | 1.05x | 2.13x | 1.43x | 1.93x | 1.47x | 0.15x | 0.05x | 0.85x | 1.63x | 0.09x |
| iter_fib (REPS=10000) | 1.00x | 1.17x | 3.89x | 2.87x | 4.49x | 2.19x | 0.15x | 0.05x | 0.97x | 2.76x | 0.09x |
| iter_fib (REPS=20000) | 1.00x | 1.01x | 6.72x | 3.89x | 5.59x | 3.95x | 0.24x | 0.08x | 0.93x | 3.64x | 0.09x |
| rec_fib (N=24) | 1.00x | 1.12x | 4.22x | 1.78x | 3.02x | 1.68x | 0.11x | 0.03x | 0.71x | 1.34x | 0.17x |
| rec_fib (N=26) | 1.00x | 1.03x | 5.20x | 2.85x | 3.09x | 2.48x | 0.19x | 0.06x | 0.56x | 1.83x | 0.21x |
| sieve (N=2000) | 1.00x | 1.50x | 1.82x | 0.94x | 1.51x | 0.80x | 0.04x | 0.01x | 0.74x | 0.86x | 0.08x |
| sieve (N=5000) | 1.00x | 1.16x | 2.17x | 1.03x | 1.30x | 0.99x | 0.05x | 0.01x | 1.01x | 1.11x | 0.09x |
| array_ops (ROUNDS=400) | 1.00x | 1.13x | 3.24x | 1.97x | 2.35x | 1.72x | 0.09x | 0.03x | 0.70x | 1.61x | 0.09x |
| array_ops (ROUNDS=800) | 1.00x | 1.01x | 4.38x | 2.60x | 4.09x | 2.71x | 0.13x | 0.04x | 0.73x | 1.71x | 0.09x |
| matmul (N=32) | 1.00x | 1.12x | 2.08x | 1.00x | 1.75x | 1.05x | 0.06x | 0.02x | 0.69x | 1.07x | 0.09x |
| matmul (N=48) | 1.00x | 1.04x | 3.54x | 1.79x | 2.20x | 1.64x | 0.10x | 0.03x | 0.63x | 1.59x | 0.09x |
| call_overhead (N=250000) | 1.00x | 1.16x | 5.07x | 2.75x | 3.25x | 2.62x | 0.15x | 0.05x | 0.59x | 2.20x | 0.13x |
| call_overhead (N=500000) | 1.00x | 1.11x | 6.39x | 4.15x | 5.53x | 3.89x | 0.28x | 0.09x | 0.57x | 3.00x | 0.14x |
| string_build (N=8000) | 1.00x | 1.23x | 1.46x | 0.81x | 1.32x | 0.83x | 0.03x | 0.01x | 0.47x | 0.81x | 0.07x |
| string_build (N=20000) | 1.00x | 1.19x | 2.29x | 1.07x | 1.21x | 1.10x | 0.03x | 0.02x | 0.40x | 0.85x | 0.05x |
| object_alloc (N=100000) | 1.00x | 0.98x | 0.79x | 0.60x | 0.81x | 0.43x | 0.05x | 0.02x | 0.12x | 0.84x | 0.05x |
| object_alloc (N=200000) | 1.00x | 0.86x | 0.66x | 0.47x | 0.64x | 0.32x | 0.05x | 0.02x | 0.07x | 1.00x | 0.04x |
| gc_pressure (N=150000) | 1.00x | 1.14x | 1.28x | 1.04x | 0.85x | 0.44x | 0.07x | 0.03x | 0.16x | 1.16x | 0.06x |
| gc_pressure (N=300000) | 1.00x | 1.06x | 1.23x | 0.99x | 0.96x | 0.42x | 0.09x | 0.04x | 0.12x | 1.87x | 0.05x |
| insertion_sort (N=512) | 1.00x | 1.02x | 2.73x | 1.30x | 2.19x | 1.52x | 0.08x | 0.02x | 0.89x | 1.23x | 0.10x |
| insertion_sort (N=768) | 1.00x | 1.07x | 3.31x | 1.74x | 2.57x | 2.19x | 0.10x | 0.03x | 0.77x | 1.83x | 0.09x |
| collatz (N=2000) | 1.00x | 1.00x | 2.58x | 1.25x | 1.77x | 1.14x | 0.07x | 0.02x | 0.31x | 0.95x | 0.08x |
| collatz (N=4000) | 1.00x | 1.20x | 3.34x | 1.98x | 2.69x | 1.87x | 0.13x | 0.04x | 0.35x | 1.16x | 0.09x |
| nested_loops (N=400) | 1.00x | 1.05x | 2.79x | 1.46x | 1.96x | 1.26x | 0.08x | 0.03x | 0.74x | 1.52x | 0.09x |
| nested_loops (N=600) | 1.00x | 1.13x | 3.55x | 2.18x | 2.23x | 2.00x | 0.13x | 0.04x | 0.66x | 1.74x | 0.09x |
| slot_pressure (N=50000) | 1.00x | 1.05x | 2.39x | 1.70x | 1.95x | 1.60x | 0.09x | 0.03x | 0.50x | 1.14x | 0.09x |
| slot_pressure (N=100000) | 1.00x | 1.05x | 2.80x | 1.95x | 2.90x | 2.15x | 0.15x | 0.05x | 0.54x | 1.74x | 0.11x |

## Steady-state workload time (direct in-process measurement)

Milliseconds per workload invocation after in-process warm-up, amortized across the recorded batch. Lower is faster. Warm-up and measured batches run in the same process; raw batch totals are preserved in JSON/CSV. `—` means not directly measurable (BlueBird source/BBVM) or not available/skipped/failed.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 0.749 | 0.744 | 0.683 | 0.770 | 0.653 | 3.599 | 2.798 | 1.872 | 36.660 |
| int_arith (N=500000) | — | — | 1.532 | 1.546 | 1.378 | 1.535 | 1.389 | 7.352 | 5.583 | 3.716 | 73.225 |
| float_arith (N=100000) | — | — | 0.461 | 0.464 | 0.455 | 0.467 | 0.458 | 0.508 | 1.554 | 0.460 | 13.465 |
| float_arith (N=200000) | — | — | 0.908 | 0.912 | 0.912 | 0.911 | 0.929 | 1.017 | 2.887 | 0.907 | 26.220 |
| iter_fib (REPS=10000) | — | — | 0.122 | 0.116 | 0.020 | 0.128 | 0.033 | 0.270 | 2.698 | 0.163 | 35.143 |
| iter_fib (REPS=20000) | — | — | 0.244 | 0.236 | 0.040 | 0.253 | 0.062 | 0.536 | 5.268 | 0.320 | 58.284 |
| rec_fib (N=24) | — | — | 0.094 | 0.101 | 0.099 | 0.194 | 0.170 | 0.600 | 2.203 | 1.012 | 3.451 |
| rec_fib (N=26) | — | — | 0.242 | 0.256 | 0.251 | 0.504 | 0.419 | 1.549 | 5.677 | 2.619 | 8.799 |
| sieve (N=2000) | — | — | 0.001 | 0.001 | 0.001 | 0.002 | 0.003 | 0.008 | 0.050 | 0.008 | 0.301 |
| sieve (N=5000) | — | — | 0.003 | 0.003 | 0.004 | 0.006 | 0.007 | 0.022 | 0.130 | 0.021 | 0.859 |
| array_ops (ROUNDS=400) | — | — | 0.028 | 0.037 | 0.026 | 0.071 | 0.068 | 0.194 | 1.565 | 0.150 | 11.570 |
| array_ops (ROUNDS=800) | — | — | 0.059 | 0.077 | 0.054 | 0.141 | 0.137 | 0.410 | 3.230 | 0.297 | 27.399 |
| matmul (N=32) | — | — | 0.013 | 0.014 | 0.029 | 0.032 | 0.035 | 0.069 | 0.762 | 0.076 | 3.826 |
| matmul (N=48) | — | — | 0.039 | 0.041 | 0.078 | 0.105 | 0.105 | 0.226 | 2.560 | 0.223 | 12.399 |
| call_overhead (N=250000) | — | — | 0.160 | 0.159 | 0.156 | 0.205 | 0.144 | 0.217 | 4.933 | 0.444 | 15.903 |
| call_overhead (N=500000) | — | — | 0.317 | 0.330 | 0.312 | 0.415 | 0.299 | 0.433 | 10.350 | 0.920 | 34.037 |
| string_build (N=8000) | — | — | 0.005 | 0.026 | 0.008 | 0.011 | 0.025 | 0.077 | 0.587 | 0.044 | 2.448 |
| string_build (N=20000) | — | — | 0.011 | 0.061 | 0.020 | 0.028 | 0.050 | 0.160 | 1.371 | 0.172 | 9.935 |
| object_alloc (N=100000) | — | — | 0.743 | 0.904 | 0.697 | 1.387 | 0.625 | 0.091 | 9.662 | 0.088 | 14.890 |
| object_alloc (N=200000) | — | — | 1.512 | 1.749 | 1.407 | 2.806 | 1.266 | 0.186 | 18.965 | 0.173 | 31.466 |
| gc_pressure (N=150000) | — | — | 0.802 | 0.766 | 1.113 | 2.338 | 1.049 | 0.166 | 10.916 | 0.136 | 21.476 |
| gc_pressure (N=300000) | — | — | 1.596 | 1.536 | 2.214 | 4.727 | 2.099 | 0.334 | 21.843 | 0.271 | 40.462 |
| insertion_sort (N=512) | — | — | 0.021 | 0.022 | 0.028 | 0.023 | 0.053 | 0.059 | 0.976 | 0.124 | 8.935 |
| insertion_sort (N=768) | — | — | 0.043 | 0.044 | 0.059 | 0.044 | 0.068 | 0.120 | 2.097 | 0.266 | 15.867 |
| collatz (N=2000) | — | — | 0.129 | 0.131 | 0.129 | 0.177 | 0.211 | 0.285 | 3.573 | 0.505 | 11.655 |
| collatz (N=4000) | — | — | 0.323 | 0.326 | 0.289 | 0.412 | 0.471 | 0.658 | 8.063 | 1.244 | 26.765 |
| nested_loops (N=400) | — | — | 0.114 | 0.122 | 0.116 | 0.136 | 0.130 | 0.231 | 1.431 | 0.155 | 9.640 |
| nested_loops (N=600) | — | — | 0.246 | 0.248 | 0.231 | 0.281 | 0.271 | 0.416 | 2.999 | 0.340 | 21.684 |
| slot_pressure (N=50000) | — | — | 0.280 | 0.258 | 0.180 | 0.287 | 0.261 | 0.355 | 2.801 | 0.431 | 11.251 |
| slot_pressure (N=100000) | — | — | 0.561 | 0.512 | 0.353 | 0.599 | 0.523 | 0.717 | 5.578 | 0.866 | 22.699 |

## Relative steady-state performance against CPython

Lua and LuaJIT measure process CPU time and are excluded from wall-clock ratios.

`CPython steady median / implementation steady median`; values above 1 mean faster than CPython's direct in-process measurement. Only successful, directly measured steady-state cells are shown.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 48.92x | 49.28x | 53.70x | 47.60x | 56.13x | 10.19x | — | — | 1.00x |
| int_arith (N=500000) | — | — | 47.79x | 47.35x | 53.14x | 47.71x | 52.73x | 9.96x | — | — | 1.00x |
| float_arith (N=100000) | — | — | 29.23x | 29.03x | 29.58x | 28.81x | 29.37x | 26.52x | — | — | 1.00x |
| float_arith (N=200000) | — | — | 28.88x | 28.75x | 28.75x | 28.79x | 28.24x | 25.77x | — | — | 1.00x |
| iter_fib (REPS=10000) | — | — | 288.76x | 303.96x | 1780.61x | 274.84x | 1061.00x | 130.30x | — | — | 1.00x |
| iter_fib (REPS=20000) | — | — | 239.35x | 246.50x | 1440.79x | 229.92x | 937.08x | 108.84x | — | — | 1.00x |
| rec_fib (N=24) | — | — | 36.82x | 34.11x | 34.97x | 17.76x | 20.33x | 5.75x | — | — | 1.00x |
| rec_fib (N=26) | — | — | 36.38x | 34.35x | 35.02x | 17.45x | 20.99x | 5.68x | — | — | 1.00x |
| sieve (N=2000) | — | — | 272.45x | 269.36x | 211.19x | 125.99x | 113.99x | 36.99x | — | — | 1.00x |
| sieve (N=5000) | — | — | 307.31x | 306.52x | 239.30x | 144.05x | 128.89x | 38.74x | — | — | 1.00x |
| array_ops (ROUNDS=400) | — | — | 413.10x | 309.59x | 453.43x | 163.44x | 169.58x | 59.66x | — | — | 1.00x |
| array_ops (ROUNDS=800) | — | — | 464.20x | 356.20x | 506.00x | 193.69x | 200.35x | 66.82x | — | — | 1.00x |
| matmul (N=32) | — | — | 284.95x | 277.00x | 133.20x | 118.06x | 109.19x | 55.08x | — | — | 1.00x |
| matmul (N=48) | — | — | 315.05x | 301.63x | 158.29x | 117.85x | 118.30x | 54.81x | — | — | 1.00x |
| call_overhead (N=250000) | — | — | 99.56x | 100.11x | 101.85x | 77.51x | 110.50x | 73.29x | — | — | 1.00x |
| call_overhead (N=500000) | — | — | 107.36x | 103.10x | 109.22x | 81.94x | 113.93x | 78.65x | — | — | 1.00x |
| string_build (N=8000) | — | — | 535.33x | 94.40x | 300.92x | 215.60x | 98.32x | 31.83x | — | — | 1.00x |
| string_build (N=20000) | — | — | 874.09x | 162.93x | 497.10x | 361.03x | 197.21x | 61.91x | — | — | 1.00x |
| object_alloc (N=100000) | — | — | 20.03x | 16.47x | 21.37x | 10.74x | 23.82x | 163.01x | — | — | 1.00x |
| object_alloc (N=200000) | — | — | 20.81x | 17.99x | 22.37x | 11.21x | 24.86x | 168.93x | — | — | 1.00x |
| gc_pressure (N=150000) | — | — | 26.79x | 28.05x | 19.30x | 9.18x | 20.46x | 129.58x | — | — | 1.00x |
| gc_pressure (N=300000) | — | — | 25.35x | 26.34x | 18.28x | 8.56x | 19.28x | 121.26x | — | — | 1.00x |
| insertion_sort (N=512) | — | — | 418.96x | 412.47x | 314.58x | 396.45x | 168.07x | 152.65x | — | — | 1.00x |
| insertion_sort (N=768) | — | — | 367.37x | 363.96x | 267.14x | 356.97x | 231.84x | 131.75x | — | — | 1.00x |
| collatz (N=2000) | — | — | 90.65x | 89.04x | 90.60x | 65.73x | 55.11x | 40.83x | — | — | 1.00x |
| collatz (N=4000) | — | — | 82.89x | 82.17x | 92.59x | 64.89x | 56.79x | 40.69x | — | — | 1.00x |
| nested_loops (N=400) | — | — | 84.57x | 79.08x | 83.42x | 71.11x | 74.41x | 41.75x | — | — | 1.00x |
| nested_loops (N=600) | — | — | 88.10x | 87.27x | 93.73x | 77.05x | 79.98x | 52.11x | — | — | 1.00x |
| slot_pressure (N=50000) | — | — | 40.21x | 43.69x | 62.35x | 39.27x | 43.14x | 31.68x | — | — | 1.00x |
| slot_pressure (N=100000) | — | — | 40.44x | 44.35x | 64.33x | 37.90x | 43.44x | 31.65x | — | — | 1.00x |

## Peak resident memory

Maximum observed GNU-time `ru_maxrss` in MiB across validated end-to-end memory launches. Includes each runtime's own loading/data structures and (for BlueBird source) compiler memory.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.94 | 1.64 | 1.45 | 3.66 | 1.93 | 1.78 | 39.96 | 56.37 | 2.63 | 2.72 | 9.39 |
| int_arith (N=250000) | 2.12 | 1.76 | 1.76 | 3.89 | 1.95 | 1.96 | 40.72 | 62.39 | 2.86 | 2.82 | 9.39 |
| int_arith (N=500000) | 2.12 | 1.76 | 1.76 | 3.93 | 1.90 | 1.96 | 40.72 | 62.41 | 2.84 | 2.82 | 9.46 |
| float_arith (N=100000) | 2.12 | 1.76 | 1.76 | 3.86 | 1.92 | 1.96 | 40.00 | 62.53 | 2.83 | 2.83 | 9.84 |
| float_arith (N=200000) | 2.12 | 1.76 | 1.76 | 3.85 | 1.94 | 1.96 | 40.68 | 62.50 | 2.82 | 2.84 | 9.82 |
| iter_fib (REPS=10000) | 2.12 | 1.76 | 1.76 | 3.81 | 1.94 | 1.96 | 40.99 | 62.39 | 2.84 | 2.83 | 9.39 |
| iter_fib (REPS=20000) | 2.12 | 1.91 | 1.76 | 3.93 | 1.93 | 1.96 | 40.99 | 62.44 | 2.78 | 2.73 | 9.35 |
| rec_fib (N=24) | 2.12 | 1.91 | 1.76 | 3.81 | 1.93 | 1.96 | 40.52 | 62.27 | 2.86 | 2.82 | 9.46 |
| rec_fib (N=26) | 2.12 | 1.76 | 1.76 | 3.81 | 1.93 | 1.96 | 40.52 | 62.19 | 2.84 | 2.84 | 9.38 |
| sieve (N=2000) | 2.28 | 1.91 | 1.76 | 3.81 | 1.95 | 1.96 | 40.01 | 56.41 | 2.84 | 2.69 | 9.46 |
| sieve (N=5000) | 2.75 | 2.45 | 1.76 | 3.89 | 1.94 | 1.96 | 40.01 | 56.45 | 3.03 | 2.65 | 9.63 |
| array_ops (ROUNDS=400) | 2.28 | 1.91 | 1.76 | 3.93 | 1.93 | 1.96 | 40.77 | 64.96 | 2.84 | 2.68 | 9.46 |
| array_ops (ROUNDS=800) | 2.28 | 1.98 | 1.76 | 3.80 | 1.92 | 1.96 | 40.78 | 65.24 | 2.78 | 2.82 | 9.37 |
| matmul (N=32) | 2.44 | 1.91 | 1.76 | 3.80 | 1.93 | 1.96 | 40.06 | 62.94 | 2.84 | 2.76 | 9.67 |
| matmul (N=48) | 2.75 | 2.38 | 1.76 | 3.93 | 2.09 | 1.96 | 40.14 | 62.67 | 3.06 | 2.88 | 9.68 |
| call_overhead (N=250000) | 2.12 | 1.91 | 1.76 | 3.81 | 1.93 | 1.96 | 40.72 | 62.37 | 2.87 | 2.80 | 9.46 |
| call_overhead (N=500000) | 2.12 | 1.91 | 1.76 | 3.93 | 1.94 | 1.96 | 40.71 | 62.32 | 2.89 | 2.80 | 9.39 |
| string_build (N=8000) | 2.28 | 1.91 | 1.76 | 3.79 | 1.92 | 1.96 | 41.79 | 62.57 | 3.00 | 2.66 | 9.55 |
| string_build (N=20000) | 2.28 | 1.98 | 1.76 | 3.96 | 2.10 | 1.96 | 41.73 | 62.58 | 3.22 | 2.96 | 9.55 |
| object_alloc (N=100000) | 2.12 | 1.91 | 1.76 | 3.89 | 1.93 | 3.53 | 43.32 | 62.88 | 2.84 | 2.66 | 9.46 |
| object_alloc (N=200000) | 2.12 | 1.88 | 1.76 | 3.81 | 1.93 | 5.09 | 46.95 | 62.86 | 2.78 | 2.65 | 9.46 |
| gc_pressure (N=150000) | 2.12 | 1.91 | 1.76 | 3.85 | 1.90 | 6.03 | 47.66 | 63.52 | 2.81 | 2.83 | 9.46 |
| gc_pressure (N=300000) | 2.12 | 1.91 | 1.76 | 3.80 | 1.93 | 6.81 | 54.60 | 63.46 | 2.79 | 2.66 | 9.55 |
| insertion_sort (N=512) | 2.28 | 1.91 | 1.76 | 3.81 | 1.94 | 1.96 | 40.03 | 62.93 | 2.79 | 2.82 | 9.42 |
| insertion_sort (N=768) | 2.34 | 1.91 | 1.76 | 3.82 | 1.93 | 1.96 | 41.04 | 62.91 | 2.84 | 2.74 | 9.41 |
| collatz (N=2000) | 2.12 | 1.82 | 1.76 | 3.85 | 1.95 | 1.96 | 40.82 | 62.41 | 2.81 | 2.70 | 9.46 |
| collatz (N=4000) | 2.12 | 1.76 | 1.76 | 3.89 | 1.94 | 1.96 | 40.82 | 62.38 | 2.83 | 2.65 | 9.46 |
| nested_loops (N=400) | 2.12 | 1.82 | 1.76 | 3.90 | 1.95 | 1.98 | 40.72 | 62.43 | 2.79 | 2.71 | 9.48 |
| nested_loops (N=600) | 2.12 | 1.76 | 1.76 | 3.81 | 1.94 | 1.96 | 40.71 | 62.44 | 2.84 | 2.79 | 9.41 |
| slot_pressure (N=50000) | 2.28 | 1.91 | 1.76 | 3.81 | 1.93 | 1.96 | 40.00 | 62.83 | 2.78 | 2.81 | 9.37 |
| slot_pressure (N=100000) | 2.28 | 1.91 | 1.76 | 3.81 | 1.95 | 1.98 | 40.00 | 62.74 | 2.84 | 2.83 | 9.46 |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.156 | 1.092 | 28.868 | 208.538 | 71.837 | 102.653 | 557.802 |
| int_arith | 1.370 | 0.950 | 49.990 | 270.935 | 160.010 | 98.079 | 643.461 |
| float_arith | 1.540 | 1.299 | 53.392 | 282.527 | 168.535 | 110.860 | 634.202 |
| iter_fib | 1.328 | 1.116 | 50.848 | 271.392 | 235.699 | 117.411 | 643.231 |
| rec_fib | 1.474 | 0.969 | 50.218 | 263.707 | 159.872 | 100.315 | 676.971 |
| sieve | 1.326 | 0.868 | 62.861 | 287.190 | 168.527 | 108.706 | 647.720 |
| array_ops | 1.084 | 1.081 | 68.049 | 321.324 | 183.692 | 113.009 | 661.163 |
| matmul | 1.318 | 0.840 | 66.054 | 334.243 | 188.936 | 113.526 | 652.446 |
| call_overhead | 1.560 | 0.916 | 54.719 | 261.386 | 163.640 | 113.041 | 657.315 |
| string_build | 1.624 | 0.903 | 79.132 | 297.142 | 179.137 | 118.031 | 714.071 |
| object_alloc | 1.234 | 1.018 | 53.648 | 268.714 | 157.715 | 100.708 | 630.473 |
| gc_pressure | 1.564 | 1.113 | 52.732 | 260.776 | 164.301 | 107.000 | 621.689 |
| insertion_sort | 1.657 | 1.086 | 59.105 | 282.420 | 180.639 | 109.579 | 648.768 |
| collatz | 1.590 | 1.017 | 55.969 | 275.801 | 159.919 | 104.486 | 643.428 |
| nested_loops | 1.472 | 1.401 | 54.175 | 279.436 | 163.211 | 115.066 | 655.442 |
| slot_pressure | 1.263 | 1.627 | 55.435 | 271.302 | 166.711 | 107.050 | 632.063 |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.734 |
| bbvm | 0.703 |
| c | 0.455 |
| cpp | 0.927 |
| rust | 0.733 |
| go | 0.966 |
| java | 19.819 |
| node | 69.795 |
| lua | 0.919 |
| luajit | 0.935 |
| python | 10.189 |

## Skipped, unsupported and failed cells

No benchmark end-to-end cell failed during this run.

No steady-state measurement cell failed during this run.

Skipped/unsupported rows are preserved in the JSON and summary CSV with explicit status and reason strings.

## Raw data and status counts

- JSON with raw samples, metadata and statuses: `opt9-sra-cross-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `opt9-sra-cross-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `opt9-sra-cross-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `opt9-sra-cross-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `opt9-sra-cross-linux-x86_64_warmup_samples.csv`
- Summary CSV: `opt9-sra-cross-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 341}`
- Steady-state status counts: `{'not_applicable': 11, 'unsupported': 60, 'ok': 270}`
