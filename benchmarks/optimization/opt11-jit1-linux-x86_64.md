# Cross-language BlueBird benchmark results (expanded)

Dataset: `opt11-jit1-linux-x86_64`  
Generated: 2026-12-29T04:41:51.492144+00:00  
BlueBird Git commit: `4b563282faab5e5689998c29b644607bb36e8304` on `optimize`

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
| startup | 0.664 | 0.648 | 0.461 | 0.955 | 0.661 | 0.992 | 20.172 | 72.763 | 1.052 | 0.900 | 10.243 |
| int_arith (N=250000) | 1.693 | 1.950 | 1.445 | 2.120 | 1.674 | 2.110 | 24.282 | 78.680 | 4.060 | 3.421 | 50.039 |
| int_arith (N=500000) | 2.553 | 2.405 | 2.357 | 3.254 | 2.474 | 2.900 | 25.495 | 82.372 | 6.452 | 5.341 | 87.850 |
| float_arith (N=100000) | 1.808 | 2.157 | 1.280 | 1.690 | 1.679 | 1.835 | 23.435 | 76.017 | 2.828 | 1.545 | 26.046 |
| float_arith (N=200000) | 2.923 | 2.651 | 1.628 | 2.396 | 1.831 | 2.410 | 23.866 | 74.362 | 4.046 | 2.186 | 37.929 |
| iter_fib (REPS=10000) | 2.188 | 1.868 | 0.737 | 1.391 | 0.686 | 1.442 | 24.888 | 73.379 | 4.126 | 1.299 | 41.041 |
| iter_fib (REPS=20000) | 3.242 | 3.068 | 0.891 | 1.311 | 0.963 | 1.370 | 24.400 | 72.935 | 6.517 | 1.711 | 66.569 |
| rec_fib (N=24) | 1.493 | 1.406 | 0.623 | 1.350 | 0.754 | 1.420 | 21.333 | 74.838 | 3.282 | 1.562 | 13.693 |
| rec_fib (N=26) | 2.771 | 2.724 | 0.833 | 1.593 | 1.135 | 1.807 | 21.336 | 73.033 | 6.934 | 2.180 | 19.768 |
| sieve (N=2000) | 0.879 | 0.685 | 0.606 | 1.106 | 0.614 | 1.030 | 20.738 | 71.831 | 1.033 | 0.882 | 11.271 |
| sieve (N=5000) | 0.811 | 0.869 | 0.502 | 1.146 | 0.807 | 1.033 | 20.806 | 75.738 | 1.139 | 0.983 | 12.004 |
| array_ops (ROUNDS=400) | 1.495 | 1.399 | 0.694 | 1.188 | 0.954 | 1.348 | 24.580 | 78.252 | 3.220 | 1.352 | 25.602 |
| array_ops (ROUNDS=800) | 2.000 | 1.825 | 0.753 | 1.269 | 0.789 | 1.232 | 27.517 | 78.333 | 4.609 | 1.879 | 40.069 |
| matmul (N=32) | 1.073 | 0.989 | 0.628 | 1.398 | 0.703 | 1.382 | 21.451 | 79.521 | 2.050 | 1.131 | 16.483 |
| matmul (N=48) | 1.302 | 1.261 | 0.680 | 1.306 | 0.804 | 1.306 | 23.081 | 78.053 | 3.648 | 1.279 | 26.295 |
| call_overhead (N=250000) | 2.507 | 2.117 | 0.867 | 1.353 | 1.164 | 1.349 | 23.199 | 73.997 | 6.606 | 1.750 | 29.857 |
| call_overhead (N=500000) | 3.880 | 3.571 | 1.091 | 1.575 | 1.129 | 1.762 | 23.827 | 75.304 | 12.005 | 2.229 | 47.098 |
| string_build (N=8000) | 1.162 | 0.689 | 0.529 | 1.294 | 0.816 | 1.167 | 32.548 | 72.990 | 1.790 | 1.092 | 12.883 |
| string_build (N=20000) | 0.948 | 0.890 | 0.499 | 1.047 | 0.928 | 1.123 | 34.036 | 72.387 | 2.830 | 1.322 | 20.709 |
| object_alloc (N=100000) | 1.150 | 1.161 | 1.673 | 2.265 | 1.638 | 2.883 | 25.537 | 75.333 | 11.079 | 1.392 | 27.605 |
| object_alloc (N=200000) | 1.133 | 1.206 | 2.390 | 3.243 | 2.301 | 4.770 | 28.184 | 76.613 | 21.279 | 1.546 | 45.264 |
| gc_pressure (N=150000) | 1.624 | 1.254 | 1.635 | 1.927 | 2.125 | 4.769 | 27.651 | 78.020 | 13.264 | 1.508 | 34.663 |
| gc_pressure (N=300000) | 1.812 | 1.706 | 2.708 | 3.312 | 3.219 | 7.970 | 32.965 | 83.427 | 26.869 | 1.742 | 62.017 |
| insertion_sort (N=512) | 1.251 | 1.197 | 0.609 | 1.301 | 0.797 | 1.164 | 23.481 | 82.175 | 1.972 | 1.285 | 19.248 |
| insertion_sort (N=768) | 1.639 | 1.358 | 0.692 | 1.284 | 0.899 | 1.161 | 25.558 | 80.958 | 3.374 | 1.306 | 29.752 |
| collatz (N=2000) | 1.302 | 1.168 | 0.763 | 1.464 | 0.926 | 1.517 | 24.833 | 80.008 | 5.612 | 1.857 | 24.146 |
| collatz (N=4000) | 1.929 | 1.960 | 1.117 | 1.902 | 1.255 | 1.909 | 27.224 | 81.704 | 10.898 | 2.764 | 40.059 |
| nested_loops (N=400) | 1.144 | 1.051 | 0.657 | 1.497 | 0.957 | 1.537 | 24.373 | 79.837 | 2.810 | 1.047 | 22.871 |
| nested_loops (N=600) | 1.882 | 1.453 | 0.806 | 1.368 | 1.190 | 1.482 | 25.461 | 78.872 | 4.438 | 1.577 | 37.499 |
| slot_pressure (N=50000) | 1.565 | 1.347 | 0.951 | 1.412 | 1.101 | 1.531 | 26.125 | 83.102 | 4.578 | 1.696 | 25.044 |
| slot_pressure (N=100000) | 2.429 | 1.992 | 1.406 | 1.956 | 1.352 | 1.967 | 27.152 | 82.718 | 7.553 | 2.061 | 39.840 |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.02x | 1.44x | 0.70x | 1.00x | 0.67x | 0.03x | 0.01x | 0.63x | 0.74x | 0.06x |
| int_arith (N=250000) | 1.00x | 0.87x | 1.17x | 0.80x | 1.01x | 0.80x | 0.07x | 0.02x | 0.42x | 0.49x | 0.03x |
| int_arith (N=500000) | 1.00x | 1.06x | 1.08x | 0.78x | 1.03x | 0.88x | 0.10x | 0.03x | 0.40x | 0.48x | 0.03x |
| float_arith (N=100000) | 1.00x | 0.84x | 1.41x | 1.07x | 1.08x | 0.99x | 0.08x | 0.02x | 0.64x | 1.17x | 0.07x |
| float_arith (N=200000) | 1.00x | 1.10x | 1.79x | 1.22x | 1.60x | 1.21x | 0.12x | 0.04x | 0.72x | 1.34x | 0.08x |
| iter_fib (REPS=10000) | 1.00x | 1.17x | 2.97x | 1.57x | 3.19x | 1.52x | 0.09x | 0.03x | 0.53x | 1.68x | 0.05x |
| iter_fib (REPS=20000) | 1.00x | 1.06x | 3.64x | 2.47x | 3.37x | 2.37x | 0.13x | 0.04x | 0.50x | 1.89x | 0.05x |
| rec_fib (N=24) | 1.00x | 1.06x | 2.40x | 1.11x | 1.98x | 1.05x | 0.07x | 0.02x | 0.45x | 0.96x | 0.11x |
| rec_fib (N=26) | 1.00x | 1.02x | 3.33x | 1.74x | 2.44x | 1.53x | 0.13x | 0.04x | 0.40x | 1.27x | 0.14x |
| sieve (N=2000) | 1.00x | 1.28x | 1.45x | 0.80x | 1.43x | 0.85x | 0.04x | 0.01x | 0.85x | 1.00x | 0.08x |
| sieve (N=5000) | 1.00x | 0.93x | 1.62x | 0.71x | 1.01x | 0.79x | 0.04x | 0.01x | 0.71x | 0.83x | 0.07x |
| array_ops (ROUNDS=400) | 1.00x | 1.07x | 2.15x | 1.26x | 1.57x | 1.11x | 0.06x | 0.02x | 0.46x | 1.11x | 0.06x |
| array_ops (ROUNDS=800) | 1.00x | 1.10x | 2.66x | 1.58x | 2.54x | 1.62x | 0.07x | 0.03x | 0.43x | 1.06x | 0.05x |
| matmul (N=32) | 1.00x | 1.08x | 1.71x | 0.77x | 1.53x | 0.78x | 0.05x | 0.01x | 0.52x | 0.95x | 0.07x |
| matmul (N=48) | 1.00x | 1.03x | 1.91x | 1.00x | 1.62x | 1.00x | 0.06x | 0.02x | 0.36x | 1.02x | 0.05x |
| call_overhead (N=250000) | 1.00x | 1.18x | 2.89x | 1.85x | 2.15x | 1.86x | 0.11x | 0.03x | 0.38x | 1.43x | 0.08x |
| call_overhead (N=500000) | 1.00x | 1.09x | 3.56x | 2.46x | 3.44x | 2.20x | 0.16x | 0.05x | 0.32x | 1.74x | 0.08x |
| string_build (N=8000) | 1.00x | 1.69x | 2.20x | 0.90x | 1.42x | 1.00x | 0.04x | 0.02x | 0.65x | 1.06x | 0.09x |
| string_build (N=20000) | 1.00x | 1.06x | 1.90x | 0.91x | 1.02x | 0.84x | 0.03x | 0.01x | 0.33x | 0.72x | 0.05x |
| object_alloc (N=100000) | 1.00x | 0.99x | 0.69x | 0.51x | 0.70x | 0.40x | 0.05x | 0.02x | 0.10x | 0.83x | 0.04x |
| object_alloc (N=200000) | 1.00x | 0.94x | 0.47x | 0.35x | 0.49x | 0.24x | 0.04x | 0.01x | 0.05x | 0.73x | 0.03x |
| gc_pressure (N=150000) | 1.00x | 1.29x | 0.99x | 0.84x | 0.76x | 0.34x | 0.06x | 0.02x | 0.12x | 1.08x | 0.05x |
| gc_pressure (N=300000) | 1.00x | 1.06x | 0.67x | 0.55x | 0.56x | 0.23x | 0.05x | 0.02x | 0.07x | 1.04x | 0.03x |
| insertion_sort (N=512) | 1.00x | 1.05x | 2.06x | 0.96x | 1.57x | 1.08x | 0.05x | 0.02x | 0.63x | 0.97x | 0.07x |
| insertion_sort (N=768) | 1.00x | 1.21x | 2.37x | 1.28x | 1.82x | 1.41x | 0.06x | 0.02x | 0.49x | 1.26x | 0.06x |
| collatz (N=2000) | 1.00x | 1.11x | 1.71x | 0.89x | 1.41x | 0.86x | 0.05x | 0.02x | 0.23x | 0.70x | 0.05x |
| collatz (N=4000) | 1.00x | 0.98x | 1.73x | 1.01x | 1.54x | 1.01x | 0.07x | 0.02x | 0.18x | 0.70x | 0.05x |
| nested_loops (N=400) | 1.00x | 1.09x | 1.74x | 0.76x | 1.20x | 0.74x | 0.05x | 0.01x | 0.41x | 1.09x | 0.05x |
| nested_loops (N=600) | 1.00x | 1.30x | 2.34x | 1.38x | 1.58x | 1.27x | 0.07x | 0.02x | 0.42x | 1.19x | 0.05x |
| slot_pressure (N=50000) | 1.00x | 1.16x | 1.65x | 1.11x | 1.42x | 1.02x | 0.06x | 0.02x | 0.34x | 0.92x | 0.06x |
| slot_pressure (N=100000) | 1.00x | 1.22x | 1.73x | 1.24x | 1.80x | 1.23x | 0.09x | 0.03x | 0.32x | 1.18x | 0.06x |

## Steady-state workload time (direct in-process measurement)

Milliseconds per workload invocation after in-process warm-up, amortized across the recorded batch. Lower is faster. Warm-up and measured batches run in the same process; raw batch totals are preserved in JSON/CSV. `—` means not directly measurable (BlueBird source/BBVM) or not available/skipped/failed.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 0.783 | 0.743 | 0.684 | 0.761 | 0.696 | 3.752 | 2.922 | 1.895 | 37.595 |
| int_arith (N=500000) | — | — | 1.502 | 1.479 | 1.360 | 1.559 | 1.357 | 7.411 | 5.823 | 3.681 | 74.526 |
| float_arith (N=100000) | — | — | 0.499 | 0.468 | 0.465 | 0.467 | 0.465 | 0.540 | 1.561 | 0.455 | 13.469 |
| float_arith (N=200000) | — | — | 0.910 | 0.926 | 0.915 | 0.922 | 0.919 | 1.005 | 2.937 | 0.913 | 26.189 |
| iter_fib (REPS=10000) | — | — | 0.120 | 0.117 | 0.020 | 0.124 | 0.032 | 0.267 | 2.674 | 0.159 | 29.095 |
| iter_fib (REPS=20000) | — | — | 0.241 | 0.234 | 0.040 | 0.250 | 0.057 | 0.487 | 5.033 | 0.315 | 65.858 |
| rec_fib (N=24) | — | — | 0.095 | 0.101 | 0.101 | 0.208 | 0.171 | 0.610 | 2.213 | 1.015 | 3.683 |
| rec_fib (N=26) | — | — | 0.256 | 0.274 | 0.268 | 0.514 | 0.430 | 1.589 | 6.217 | 2.753 | 9.054 |
| sieve (N=2000) | — | — | 0.001 | 0.001 | 0.002 | 0.003 | 0.003 | 0.009 | 0.055 | 0.009 | 0.396 |
| sieve (N=5000) | — | — | 0.003 | 0.003 | 0.004 | 0.006 | 0.007 | 0.023 | 0.138 | 0.021 | 1.003 |
| array_ops (ROUNDS=400) | — | — | 0.029 | 0.038 | 0.028 | 0.073 | 0.077 | 0.203 | 1.608 | 0.152 | 12.987 |
| array_ops (ROUNDS=800) | — | — | 0.059 | 0.077 | 0.054 | 0.145 | 0.134 | 0.390 | 3.215 | 0.309 | 27.973 |
| matmul (N=32) | — | — | 0.014 | 0.014 | 0.031 | 0.035 | 0.037 | 0.075 | 0.800 | 0.078 | 4.211 |
| matmul (N=48) | — | — | 0.041 | 0.042 | 0.084 | 0.109 | 0.131 | 0.247 | 2.638 | 0.226 | 13.879 |
| call_overhead (N=250000) | — | — | 0.167 | 0.165 | 0.156 | 0.207 | 0.150 | 0.217 | 5.431 | 0.460 | 17.233 |
| call_overhead (N=500000) | — | — | 0.322 | 0.319 | 0.308 | 0.432 | 0.303 | 0.465 | 10.729 | 0.923 | 34.701 |
| string_build (N=8000) | — | — | 0.005 | 0.030 | 0.009 | 0.012 | 0.025 | 0.075 | 0.612 | 0.045 | 2.830 |
| string_build (N=20000) | — | — | 0.012 | 0.068 | 0.022 | 0.028 | 0.054 | 0.180 | 1.470 | 0.170 | 10.703 |
| object_alloc (N=100000) | — | — | 0.767 | 0.885 | 0.741 | 1.546 | 0.655 | 0.093 | 10.813 | 0.090 | 17.922 |
| object_alloc (N=200000) | — | — | 1.589 | 1.782 | 1.474 | 2.979 | 1.351 | 0.187 | 20.346 | 0.184 | 34.972 |
| gc_pressure (N=150000) | — | — | 0.828 | 0.856 | 1.242 | 2.606 | 1.089 | 0.186 | 12.476 | 0.154 | 26.055 |
| gc_pressure (N=300000) | — | — | 1.788 | 1.749 | 2.638 | 5.416 | 2.285 | 0.346 | 24.238 | 0.297 | 47.862 |
| insertion_sort (N=512) | — | — | 0.022 | 0.022 | 0.030 | 0.025 | 0.021 | 0.068 | 1.040 | 0.128 | 7.183 |
| insertion_sort (N=768) | — | — | 0.045 | 0.045 | 0.062 | 0.049 | 0.034 | 0.132 | 2.301 | 0.278 | 18.107 |
| collatz (N=2000) | — | — | 0.147 | 0.143 | 0.130 | 0.180 | 0.225 | 0.304 | 4.147 | 0.649 | 14.556 |
| collatz (N=4000) | — | — | 0.320 | 0.329 | 0.307 | 0.444 | 0.528 | 0.709 | 8.876 | 1.417 | 28.401 |
| nested_loops (N=400) | — | — | 0.122 | 0.118 | 0.112 | 0.139 | 0.136 | 0.199 | 1.498 | 0.165 | 11.096 |
| nested_loops (N=600) | — | — | 0.260 | 0.271 | 0.251 | 0.322 | 0.296 | 0.449 | 3.416 | 0.371 | 25.425 |
| slot_pressure (N=50000) | — | — | 0.317 | 0.272 | 0.195 | 0.311 | 0.269 | 0.400 | 3.112 | 0.454 | 12.802 |
| slot_pressure (N=100000) | — | — | 0.645 | 0.562 | 0.384 | 0.607 | 0.541 | 0.792 | 6.484 | 0.913 | 25.580 |

## Relative steady-state performance against CPython

Lua and LuaJIT measure process CPU time and are excluded from wall-clock ratios.

`CPython steady median / implementation steady median`; values above 1 mean faster than CPython's direct in-process measurement. Only successful, directly measured steady-state cells are shown.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 48.01x | 50.63x | 54.93x | 49.38x | 54.00x | 10.02x | — | — | 1.00x |
| int_arith (N=500000) | — | — | 49.61x | 50.40x | 54.81x | 47.81x | 54.90x | 10.06x | — | — | 1.00x |
| float_arith (N=100000) | — | — | 27.01x | 28.79x | 28.98x | 28.87x | 28.95x | 24.93x | — | — | 1.00x |
| float_arith (N=200000) | — | — | 28.79x | 28.27x | 28.62x | 28.39x | 28.51x | 26.07x | — | — | 1.00x |
| iter_fib (REPS=10000) | — | — | 242.31x | 249.50x | 1491.72x | 235.27x | 897.72x | 108.94x | — | — | 1.00x |
| iter_fib (REPS=20000) | — | — | 273.29x | 281.64x | 1664.57x | 263.94x | 1148.02x | 135.32x | — | — | 1.00x |
| rec_fib (N=24) | — | — | 38.87x | 36.53x | 36.64x | 17.75x | 21.56x | 6.04x | — | — | 1.00x |
| rec_fib (N=26) | — | — | 35.30x | 33.01x | 33.74x | 17.60x | 21.06x | 5.70x | — | — | 1.00x |
| sieve (N=2000) | — | — | 356.23x | 351.15x | 254.82x | 149.70x | 137.05x | 43.83x | — | — | 1.00x |
| sieve (N=5000) | — | — | 319.71x | 350.49x | 260.70x | 164.01x | 148.46x | 43.15x | — | — | 1.00x |
| array_ops (ROUNDS=400) | — | — | 452.42x | 339.06x | 471.61x | 178.58x | 168.10x | 63.87x | — | — | 1.00x |
| array_ops (ROUNDS=800) | — | — | 476.33x | 361.13x | 520.99x | 193.31x | 209.15x | 71.66x | — | — | 1.00x |
| matmul (N=32) | — | — | 305.86x | 302.65x | 133.99x | 121.08x | 113.56x | 56.46x | — | — | 1.00x |
| matmul (N=48) | — | — | 340.23x | 332.60x | 165.55x | 127.78x | 105.65x | 56.22x | — | — | 1.00x |
| call_overhead (N=250000) | — | — | 103.41x | 104.17x | 110.17x | 83.44x | 115.14x | 79.39x | — | — | 1.00x |
| call_overhead (N=500000) | — | — | 107.92x | 108.95x | 112.61x | 80.25x | 114.55x | 74.66x | — | — | 1.00x |
| string_build (N=8000) | — | — | 600.25x | 93.03x | 318.81x | 241.33x | 113.94x | 37.74x | — | — | 1.00x |
| string_build (N=20000) | — | — | 906.90x | 156.58x | 490.90x | 375.68x | 199.98x | 59.34x | — | — | 1.00x |
| object_alloc (N=100000) | — | — | 23.36x | 20.24x | 24.18x | 11.59x | 27.35x | 192.89x | — | — | 1.00x |
| object_alloc (N=200000) | — | — | 22.01x | 19.63x | 23.73x | 11.74x | 25.88x | 186.77x | — | — | 1.00x |
| gc_pressure (N=150000) | — | — | 31.48x | 30.43x | 20.98x | 10.00x | 23.92x | 139.84x | — | — | 1.00x |
| gc_pressure (N=300000) | — | — | 26.78x | 27.37x | 18.14x | 8.84x | 20.94x | 138.40x | — | — | 1.00x |
| insertion_sort (N=512) | — | — | 327.31x | 330.77x | 237.65x | 292.71x | 346.85x | 105.94x | — | — | 1.00x |
| insertion_sort (N=768) | — | — | 401.33x | 403.01x | 289.98x | 369.55x | 535.94x | 136.81x | — | — | 1.00x |
| collatz (N=2000) | — | — | 99.05x | 102.02x | 111.69x | 80.89x | 64.71x | 47.87x | — | — | 1.00x |
| collatz (N=4000) | — | — | 88.67x | 86.29x | 92.50x | 63.91x | 53.78x | 40.04x | — | — | 1.00x |
| nested_loops (N=400) | — | — | 90.58x | 93.91x | 99.26x | 79.78x | 81.74x | 55.63x | — | — | 1.00x |
| nested_loops (N=600) | — | — | 97.84x | 93.67x | 101.38x | 78.92x | 85.79x | 56.67x | — | — | 1.00x |
| slot_pressure (N=50000) | — | — | 40.35x | 47.01x | 65.49x | 41.20x | 47.58x | 32.04x | — | — | 1.00x |
| slot_pressure (N=100000) | — | — | 39.67x | 45.50x | 66.65x | 42.17x | 47.29x | 32.30x | — | — | 1.00x |

## Peak resident memory

Maximum observed GNU-time `ru_maxrss` in MiB across validated end-to-end memory launches. Includes each runtime's own loading/data structures and (for BlueBird source) compiler memory.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.94 | 1.76 | 1.45 | 3.69 | 1.94 | 1.78 | 39.97 | 54.62 | 2.66 | 2.66 | 9.41 |
| int_arith (N=250000) | 2.25 | 1.94 | 1.76 | 3.86 | 1.91 | 1.96 | 40.76 | 60.64 | 2.91 | 2.82 | 9.54 |
| int_arith (N=500000) | 2.25 | 1.94 | 1.76 | 3.86 | 1.94 | 1.96 | 40.65 | 60.74 | 2.85 | 2.83 | 9.39 |
| float_arith (N=100000) | 2.40 | 1.98 | 1.76 | 3.93 | 1.95 | 1.96 | 40.02 | 60.82 | 2.85 | 2.85 | 9.84 |
| float_arith (N=200000) | 2.40 | 1.94 | 1.76 | 3.81 | 1.96 | 1.96 | 40.71 | 60.86 | 2.96 | 2.84 | 9.79 |
| iter_fib (REPS=10000) | 2.28 | 1.94 | 1.76 | 3.93 | 1.92 | 1.96 | 40.86 | 60.82 | 2.85 | 2.71 | 9.39 |
| iter_fib (REPS=20000) | 2.40 | 1.94 | 1.76 | 3.86 | 1.95 | 1.96 | 41.00 | 60.89 | 2.81 | 2.83 | 9.39 |
| rec_fib (N=24) | 2.25 | 1.94 | 1.76 | 3.93 | 1.94 | 1.96 | 40.52 | 60.61 | 2.88 | 2.82 | 9.42 |
| rec_fib (N=26) | 2.25 | 1.94 | 1.75 | 3.93 | 1.94 | 1.96 | 40.58 | 60.72 | 2.86 | 2.79 | 9.41 |
| sieve (N=2000) | 2.40 | 1.94 | 1.76 | 3.93 | 1.93 | 1.96 | 39.99 | 54.84 | 2.85 | 2.73 | 9.46 |
| sieve (N=5000) | 2.28 | 1.94 | 1.76 | 3.89 | 1.90 | 1.96 | 40.01 | 54.66 | 2.99 | 2.80 | 9.62 |
| array_ops (ROUNDS=400) | 2.28 | 1.94 | 1.76 | 3.93 | 1.94 | 1.96 | 40.78 | 62.35 | 2.82 | 2.71 | 9.39 |
| array_ops (ROUNDS=800) | 2.28 | 1.94 | 1.76 | 3.80 | 1.94 | 1.96 | 41.66 | 62.26 | 2.85 | 2.82 | 9.42 |
| matmul (N=32) | 2.40 | 1.94 | 1.76 | 3.93 | 1.92 | 1.96 | 39.98 | 61.28 | 2.85 | 2.71 | 9.58 |
| matmul (N=48) | 2.44 | 1.94 | 1.76 | 3.81 | 2.08 | 1.96 | 40.99 | 61.05 | 2.95 | 2.74 | 9.58 |
| call_overhead (N=250000) | 2.40 | 1.94 | 1.76 | 3.86 | 1.95 | 1.96 | 40.68 | 60.86 | 2.84 | 2.80 | 9.41 |
| call_overhead (N=500000) | 2.28 | 1.94 | 1.76 | 3.81 | 1.93 | 1.96 | 40.71 | 60.88 | 2.86 | 2.71 | 9.39 |
| string_build (N=8000) | 2.40 | 1.94 | 1.76 | 3.93 | 1.93 | 1.96 | 41.73 | 60.90 | 3.05 | 2.80 | 9.55 |
| string_build (N=20000) | 2.40 | 1.94 | 1.76 | 3.97 | 2.10 | 1.96 | 41.79 | 60.89 | 3.29 | 2.96 | 9.55 |
| object_alloc (N=100000) | 2.40 | 1.94 | 1.76 | 3.93 | 1.94 | 3.53 | 43.32 | 61.16 | 2.81 | 2.68 | 9.47 |
| object_alloc (N=200000) | 2.40 | 1.94 | 1.76 | 3.86 | 1.94 | 5.09 | 46.96 | 61.88 | 2.85 | 2.80 | 9.42 |
| gc_pressure (N=150000) | 2.12 | 1.94 | 1.76 | 3.84 | 1.94 | 6.03 | 47.75 | 62.26 | 2.87 | 2.83 | 9.46 |
| gc_pressure (N=300000) | 2.12 | 1.94 | 1.76 | 3.86 | 1.95 | 6.81 | 54.65 | 62.14 | 2.79 | 2.73 | 9.42 |
| insertion_sort (N=512) | 2.28 | 1.94 | 1.76 | 3.81 | 1.93 | 1.96 | 40.01 | 61.28 | 2.85 | 2.65 | 9.42 |
| insertion_sort (N=768) | 2.40 | 1.94 | 1.76 | 3.81 | 1.91 | 1.96 | 39.99 | 61.41 | 2.79 | 2.71 | 9.50 |
| collatz (N=2000) | 2.12 | 2.04 | 1.76 | 3.93 | 1.93 | 1.98 | 40.00 | 60.75 | 2.82 | 2.65 | 9.55 |
| collatz (N=4000) | 2.25 | 1.94 | 1.76 | 3.93 | 1.94 | 1.96 | 40.65 | 60.73 | 2.85 | 2.82 | 9.42 |
| nested_loops (N=400) | 2.12 | 1.94 | 1.76 | 3.86 | 1.93 | 1.96 | 40.02 | 60.80 | 2.86 | 2.64 | 9.39 |
| nested_loops (N=600) | 2.28 | 1.94 | 1.76 | 3.93 | 1.93 | 1.96 | 40.64 | 60.82 | 2.85 | 2.80 | 9.54 |
| slot_pressure (N=50000) | 2.28 | 1.94 | 1.76 | 3.90 | 1.93 | 1.96 | 40.06 | 61.29 | 2.77 | 2.70 | 9.55 |
| slot_pressure (N=100000) | 2.40 | 1.94 | 1.76 | 3.84 | 1.93 | 1.96 | 40.00 | 61.14 | 2.85 | 2.73 | 9.62 |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.065 | 0.705 | 28.069 | 233.252 | 81.149 | 198.138 | 630.733 |
| int_arith | 1.399 | 1.010 | 52.377 | 319.542 | 179.375 | 136.135 | 721.411 |
| float_arith | 1.177 | 1.139 | 53.125 | 274.495 | 171.271 | 121.017 | 711.683 |
| iter_fib | 1.071 | 1.160 | 53.516 | 277.994 | 171.063 | 120.112 | 647.676 |
| rec_fib | 1.103 | 0.965 | 53.724 | 271.847 | 163.004 | 118.806 | 645.514 |
| sieve | 1.020 | 0.941 | 87.640 | 288.083 | 168.980 | 110.987 | 649.032 |
| array_ops | 1.432 | 0.788 | 64.338 | 319.200 | 182.731 | 110.394 | 648.651 |
| matmul | 1.679 | 1.364 | 69.790 | 324.795 | 180.052 | 119.482 | 652.264 |
| call_overhead | 1.469 | 1.343 | 54.791 | 276.270 | 168.170 | 117.999 | 689.142 |
| string_build | 1.177 | 0.763 | 75.422 | 288.920 | 170.913 | 111.580 | 692.476 |
| object_alloc | 1.343 | 1.088 | 54.482 | 281.658 | 177.132 | 136.054 | 693.711 |
| gc_pressure | 1.635 | 1.242 | 54.782 | 270.760 | 167.668 | 106.265 | 634.179 |
| insertion_sort | 1.132 | 1.044 | 66.507 | 319.985 | 197.211 | 131.743 | 712.814 |
| collatz | 1.224 | 1.061 | 56.637 | 290.560 | 181.376 | 122.841 | 698.016 |
| nested_loops | 1.239 | 0.926 | 56.290 | 293.973 | 186.697 | 117.360 | 693.527 |
| slot_pressure | 1.650 | 1.232 | 60.395 | 297.998 | 183.129 | 126.930 | 707.257 |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.664 |
| bbvm | 0.648 |
| c | 0.461 |
| cpp | 0.955 |
| rust | 0.661 |
| go | 0.992 |
| java | 20.172 |
| node | 72.763 |
| lua | 1.052 |
| luajit | 0.900 |
| python | 10.243 |

## Skipped, unsupported and failed cells

No benchmark end-to-end cell failed during this run.

No steady-state measurement cell failed during this run.

Skipped/unsupported rows are preserved in the JSON and summary CSV with explicit status and reason strings.

## Raw data and status counts

- JSON with raw samples, metadata and statuses: `opt11-jit1-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `opt11-jit1-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `opt11-jit1-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `opt11-jit1-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `opt11-jit1-linux-x86_64_warmup_samples.csv`
- Summary CSV: `opt11-jit1-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 341}`
- Steady-state status counts: `{'not_applicable': 11, 'unsupported': 60, 'ok': 270}`
