# Cross-language BlueBird benchmark results (expanded)

Dataset: `cross-language-expanded-linux-x86_64`  
Generated: 2026-12-22T08:49:41.861021+00:00  
BlueBird Git commit: `7d822343820699daddc8cd8a394d64b163e23980` on `experiment/cross-language-benchmarks`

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
| startup | 0.478 | 0.447 | 0.371 | 0.750 | 0.486 | 0.757 | 16.504 | 64.241 | 0.667 | 0.590 | 8.207 |
| int_arith (N=250000) | 258.702 | 255.688 | 1.337 | 1.702 | 1.433 | 1.751 | 21.051 | 69.556 | 3.321 | 3.023 | 44.660 |
| int_arith (N=500000) | 520.356 | 513.881 | 2.121 | 2.529 | 2.091 | 2.428 | 21.882 | 72.726 | 5.883 | 4.681 | 80.516 |
| float_arith (N=100000) | 135.410 | 135.184 | 1.028 | 1.341 | 1.171 | 1.423 | 19.225 | 66.881 | 2.191 | 1.151 | 22.052 |
| float_arith (N=200000) | 269.901 | 268.494 | 1.489 | 1.951 | 1.656 | 1.961 | 20.810 | 67.476 | 3.465 | 1.806 | 35.497 |
| iter_fib (REPS=10000) | 268.898 | 267.779 | 0.625 | 1.008 | 0.625 | 0.994 | 20.014 | 66.331 | 3.271 | 0.841 | 37.693 |
| iter_fib (REPS=20000) | 535.812 | 532.534 | 0.653 | 1.123 | 0.623 | 1.118 | 22.528 | 66.644 | 5.760 | 1.027 | 63.712 |
| rec_fib (N=24) | 82.836 | 82.279 | 0.594 | 0.953 | 0.636 | 1.036 | 17.533 | 66.333 | 2.971 | 1.219 | 11.884 |
| rec_fib (N=26) | 216.597 | 215.707 | 0.673 | 1.164 | 0.847 | 1.362 | 18.205 | 66.995 | 6.926 | 1.938 | 17.878 |
| sieve (N=2000) | 15.297 | 15.105 | 0.417 | 0.849 | 0.472 | 0.736 | 16.570 | 64.630 | 0.776 | 0.687 | 8.864 |
| sieve (N=5000) | 183.702 | 183.032 | 0.431 | 0.933 | 0.608 | 0.875 | 16.704 | 65.789 | 0.956 | 0.884 | 9.251 |
| array_ops (ROUNDS=400) | 152.590 | 150.941 | 0.549 | 0.874 | 0.631 | 0.951 | 21.613 | 68.387 | 2.494 | 1.070 | 22.486 |
| array_ops (ROUNDS=800) | 302.840 | 301.936 | 0.596 | 1.050 | 0.628 | 1.009 | 22.128 | 68.584 | 4.145 | 1.293 | 35.190 |
| matmul (N=32) | 47.469 | 47.185 | 0.451 | 0.911 | 0.637 | 0.885 | 17.217 | 68.264 | 1.516 | 0.938 | 12.550 |
| matmul (N=48) | 162.563 | 161.427 | 0.483 | 0.951 | 0.744 | 0.998 | 21.758 | 68.378 | 3.325 | 1.088 | 23.117 |
| call_overhead (N=250000) | 184.167 | 182.786 | 0.607 | 1.075 | 0.771 | 1.075 | 19.408 | 67.493 | 5.755 | 1.222 | 26.656 |
| call_overhead (N=500000) | 364.250 | 363.203 | 0.849 | 1.212 | 0.899 | 1.285 | 19.580 | 66.785 | 11.108 | 1.767 | 42.918 |
| string_build (N=8000) | 16.786 | 16.580 | 0.426 | 0.885 | 0.537 | 0.766 | 28.469 | 66.213 | 1.261 | 0.720 | 10.813 |
| string_build (N=20000) | 47.673 | 47.463 | 0.476 | 0.917 | 0.671 | 0.870 | 30.215 | 66.968 | 2.301 | 0.966 | 18.686 |
| object_alloc (N=100000) | 173.177 | 170.721 | 1.338 | 1.846 | 1.299 | 2.307 | 21.231 | 67.696 | 10.026 | 0.944 | 24.240 |
| object_alloc (N=200000) | 350.694 | 345.692 | 2.130 | 2.901 | 2.021 | 4.263 | 24.126 | 68.521 | 20.804 | 1.042 | 40.476 |
| gc_pressure (N=150000) | 217.778 | 216.311 | 1.356 | 1.685 | 1.721 | 4.042 | 23.432 | 67.027 | 11.540 | 0.961 | 30.611 |
| gc_pressure (N=300000) | 434.680 | 430.737 | 2.156 | 2.429 | 2.816 | 6.500 | 27.071 | 67.784 | 22.643 | 1.059 | 52.689 |
| insertion_sort (N=512) | 117.827 | 117.590 | 0.433 | 0.863 | 0.575 | 0.806 | 17.965 | 67.731 | 1.687 | 0.979 | 15.583 |
| insertion_sort (N=768) | 299.241 | 299.446 | 0.553 | 0.906 | 0.700 | 0.883 | 19.663 | 68.441 | 2.647 | 1.030 | 25.062 |
| collatz (N=2000) | 131.210 | 129.516 | 0.610 | 1.022 | 0.717 | 1.068 | 19.453 | 66.102 | 4.203 | 1.445 | 19.999 |
| collatz (N=4000) | 292.539 | 287.534 | 0.872 | 1.238 | 0.927 | 1.306 | 21.102 | 66.649 | 8.657 | 2.107 | 33.358 |
| nested_loops (N=400) | 110.405 | 110.002 | 0.629 | 1.039 | 0.666 | 1.077 | 19.112 | 66.662 | 2.145 | 0.964 | 18.566 |
| nested_loops (N=600) | 245.147 | 245.414 | 0.710 | 1.202 | 0.859 | 1.156 | 19.477 | 65.850 | 3.679 | 1.233 | 31.358 |
| slot_pressure (N=50000) | 187.583 | 185.054 | 0.803 | 1.103 | 0.825 | 1.181 | 19.941 | 67.325 | 3.695 | 1.275 | 20.413 |
| slot_pressure (N=100000) | 375.684 | 368.625 | 1.070 | 1.478 | 0.900 | 1.427 | 21.802 | 66.852 | 6.613 | 1.724 | 31.894 |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.07x | 1.29x | 0.64x | 0.98x | 0.63x | 0.03x | 0.01x | 0.72x | 0.81x | 0.06x |
| int_arith (N=250000) | 1.00x | 1.01x | 193.56x | 152.04x | 180.57x | 147.73x | 12.29x | 3.72x | 77.90x | 85.57x | 5.79x |
| int_arith (N=500000) | 1.00x | 1.01x | 245.35x | 205.72x | 248.82x | 214.32x | 23.78x | 7.15x | 88.45x | 111.16x | 6.46x |
| float_arith (N=100000) | 1.00x | 1.00x | 131.67x | 101.01x | 115.65x | 95.17x | 7.04x | 2.02x | 61.81x | 117.61x | 6.14x |
| float_arith (N=200000) | 1.00x | 1.01x | 181.29x | 138.35x | 162.99x | 137.62x | 12.97x | 4.00x | 77.89x | 149.43x | 7.60x |
| iter_fib (REPS=10000) | 1.00x | 1.00x | 430.40x | 266.84x | 430.11x | 270.40x | 13.44x | 4.05x | 82.21x | 319.70x | 7.13x |
| iter_fib (REPS=20000) | 1.00x | 1.01x | 820.36x | 477.30x | 859.47x | 479.31x | 23.78x | 8.04x | 93.02x | 521.56x | 8.41x |
| rec_fib (N=24) | 1.00x | 1.01x | 139.35x | 86.90x | 130.24x | 79.92x | 4.72x | 1.25x | 27.88x | 67.93x | 6.97x |
| rec_fib (N=26) | 1.00x | 1.00x | 321.70x | 186.02x | 255.66x | 159.08x | 11.90x | 3.23x | 31.27x | 111.78x | 12.12x |
| sieve (N=2000) | 1.00x | 1.01x | 36.64x | 18.01x | 32.42x | 20.80x | 0.92x | 0.24x | 19.71x | 22.25x | 1.73x |
| sieve (N=5000) | 1.00x | 1.00x | 426.40x | 196.99x | 302.13x | 210.01x | 11.00x | 2.79x | 192.17x | 207.69x | 19.86x |
| array_ops (ROUNDS=400) | 1.00x | 1.01x | 277.86x | 174.65x | 242.00x | 160.39x | 7.06x | 2.23x | 61.18x | 142.64x | 6.79x |
| array_ops (ROUNDS=800) | 1.00x | 1.00x | 507.81x | 288.38x | 482.61x | 300.19x | 13.69x | 4.42x | 73.06x | 234.18x | 8.61x |
| matmul (N=32) | 1.00x | 1.01x | 105.19x | 52.08x | 74.48x | 53.63x | 2.76x | 0.70x | 31.30x | 50.59x | 3.78x |
| matmul (N=48) | 1.00x | 1.01x | 336.63x | 170.87x | 218.37x | 162.96x | 7.47x | 2.38x | 48.89x | 149.40x | 7.03x |
| call_overhead (N=250000) | 1.00x | 1.01x | 303.60x | 171.39x | 238.91x | 171.39x | 9.49x | 2.73x | 32.00x | 150.67x | 6.91x |
| call_overhead (N=500000) | 1.00x | 1.00x | 428.85x | 300.59x | 405.40x | 283.51x | 18.60x | 5.45x | 32.79x | 206.17x | 8.49x |
| string_build (N=8000) | 1.00x | 1.01x | 39.43x | 18.96x | 31.25x | 21.91x | 0.59x | 0.25x | 13.31x | 23.31x | 1.55x |
| string_build (N=20000) | 1.00x | 1.00x | 100.23x | 51.97x | 71.09x | 54.82x | 1.58x | 0.71x | 20.71x | 49.34x | 2.55x |
| object_alloc (N=100000) | 1.00x | 1.01x | 129.45x | 93.83x | 133.27x | 75.07x | 8.16x | 2.56x | 17.27x | 183.37x | 7.14x |
| object_alloc (N=200000) | 1.00x | 1.01x | 164.62x | 120.88x | 173.51x | 82.27x | 14.54x | 5.12x | 16.86x | 336.70x | 8.66x |
| gc_pressure (N=150000) | 1.00x | 1.01x | 160.63x | 129.22x | 126.53x | 53.88x | 9.29x | 3.25x | 18.87x | 226.67x | 7.11x |
| gc_pressure (N=300000) | 1.00x | 1.01x | 201.64x | 178.95x | 154.37x | 66.87x | 16.06x | 6.41x | 19.20x | 410.36x | 8.25x |
| insertion_sort (N=512) | 1.00x | 1.00x | 272.17x | 136.55x | 204.82x | 146.26x | 6.56x | 1.74x | 69.83x | 120.38x | 7.56x |
| insertion_sort (N=768) | 1.00x | 1.00x | 541.12x | 330.27x | 427.57x | 338.91x | 15.22x | 4.37x | 113.06x | 290.66x | 11.94x |
| collatz (N=2000) | 1.00x | 1.01x | 215.02x | 128.44x | 183.01x | 122.84x | 6.74x | 1.98x | 31.22x | 90.77x | 6.56x |
| collatz (N=4000) | 1.00x | 1.02x | 335.30x | 236.28x | 315.70x | 223.97x | 13.86x | 4.39x | 33.79x | 138.83x | 8.77x |
| nested_loops (N=400) | 1.00x | 1.00x | 175.48x | 106.24x | 165.87x | 102.50x | 5.78x | 1.66x | 51.46x | 114.58x | 5.95x |
| nested_loops (N=600) | 1.00x | 1.00x | 345.37x | 203.88x | 285.22x | 212.06x | 12.59x | 3.72x | 66.63x | 198.85x | 7.82x |
| slot_pressure (N=50000) | 1.00x | 1.01x | 233.72x | 170.02x | 227.42x | 158.83x | 9.41x | 2.79x | 50.76x | 147.11x | 9.19x |
| slot_pressure (N=100000) | 1.00x | 1.02x | 351.08x | 254.15x | 417.27x | 263.32x | 17.23x | 5.62x | 56.81x | 217.94x | 11.78x |

## Steady-state workload time (direct in-process measurement)

Milliseconds per workload invocation after in-process warm-up, amortized across the recorded batch. Lower is faster. Warm-up and measured batches run in the same process; raw batch totals are preserved in JSON/CSV. `—` means not directly measurable (BlueBird source/BBVM) or not available/skipped/failed.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 0.741 | 0.740 | 0.689 | 0.768 | 0.660 | 3.566 | 2.806 | 1.890 | 34.064 |
| int_arith (N=500000) | — | — | 1.478 | 1.481 | 1.362 | 1.510 | 1.297 | 7.102 | 5.660 | 3.666 | 69.294 |
| float_arith (N=100000) | — | — | 0.456 | 0.456 | 0.455 | 0.460 | 0.454 | 0.505 | 1.461 | 0.455 | 13.510 |
| float_arith (N=200000) | — | — | 0.905 | 0.913 | 0.910 | 0.909 | 0.903 | 1.008 | 2.878 | 0.906 | 25.046 |
| iter_fib (REPS=10000) | — | — | 0.117 | 0.112 | 0.019 | 0.118 | 0.031 | 0.240 | 2.516 | 0.152 | 30.828 |
| iter_fib (REPS=20000) | — | — | 0.233 | 0.222 | 0.039 | 0.237 | 0.058 | 0.480 | 4.977 | 0.305 | 51.027 |
| rec_fib (N=24) | — | — | 0.093 | 0.097 | 0.095 | 0.194 | 0.171 | 0.596 | 2.192 | 1.003 | 3.416 |
| rec_fib (N=26) | — | — | 0.241 | 0.254 | 0.250 | 0.510 | 0.423 | 1.567 | 5.772 | 2.630 | 8.928 |
| sieve (N=2000) | — | — | 0.001 | 0.001 | 0.001 | 0.002 | 0.003 | 0.008 | 0.051 | 0.008 | 0.309 |
| sieve (N=5000) | — | — | 0.003 | 0.003 | 0.004 | 0.006 | 0.007 | 0.020 | 0.128 | 0.020 | 0.819 |
| array_ops (ROUNDS=400) | — | — | 0.028 | 0.037 | 0.025 | 0.069 | 0.112 | 0.193 | 1.590 | 0.152 | 11.701 |
| array_ops (ROUNDS=800) | — | — | 0.055 | 0.073 | 0.048 | 0.138 | 0.126 | 0.384 | 3.160 | 0.289 | 23.793 |
| matmul (N=32) | — | — | 0.013 | 0.014 | 0.029 | 0.033 | 0.034 | 0.071 | 0.778 | 0.076 | 4.036 |
| matmul (N=48) | — | — | 0.039 | 0.041 | 0.077 | 0.104 | 0.093 | 0.223 | 2.546 | 0.225 | 12.738 |
| call_overhead (N=250000) | — | — | 0.158 | 0.157 | 0.156 | 0.204 | 0.146 | 0.214 | 4.979 | 0.441 | 17.338 |
| call_overhead (N=500000) | — | — | 0.317 | 0.317 | 0.311 | 0.409 | 0.296 | 0.426 | 10.096 | 0.914 | 32.416 |
| string_build (N=8000) | — | — | 0.004 | 0.025 | 0.008 | 0.011 | 0.023 | 0.067 | 0.554 | 0.041 | 2.335 |
| string_build (N=20000) | — | — | 0.011 | 0.061 | 0.020 | 0.027 | 0.049 | 0.165 | 1.407 | 0.167 | 10.013 |
| object_alloc (N=100000) | — | — | 0.742 | 0.856 | 0.708 | 1.393 | 0.621 | 0.091 | 9.785 | 0.087 | 16.533 |
| object_alloc (N=200000) | — | — | 1.488 | 1.744 | 1.418 | 2.776 | 1.292 | 0.187 | 19.729 | 0.173 | 34.246 |
| gc_pressure (N=150000) | — | — | 0.796 | 0.763 | 1.183 | 2.379 | 1.015 | 0.162 | 10.888 | 0.133 | 23.718 |
| gc_pressure (N=300000) | — | — | 1.605 | 1.535 | 2.332 | 4.749 | 2.128 | 0.327 | 21.677 | 0.265 | 43.173 |
| insertion_sort (N=512) | — | — | 0.020 | 0.021 | 0.027 | 0.022 | 0.015 | 0.058 | 0.929 | 0.121 | 6.195 |
| insertion_sort (N=768) | — | — | 0.042 | 0.041 | 0.057 | 0.043 | 0.029 | 0.117 | 2.035 | 0.261 | 14.445 |
| collatz (N=2000) | — | — | 0.125 | 0.134 | 0.127 | 0.172 | 0.209 | 0.280 | 3.624 | 0.575 | 10.892 |
| collatz (N=4000) | — | — | 0.315 | 0.310 | 0.284 | 0.396 | 0.456 | 0.654 | 8.075 | 1.198 | 22.600 |
| nested_loops (N=400) | — | — | 0.108 | 0.112 | 0.103 | 0.125 | 0.118 | 0.180 | 1.347 | 0.151 | 9.871 |
| nested_loops (N=600) | — | — | 0.253 | 0.244 | 0.227 | 0.283 | 0.266 | 0.414 | 3.025 | 0.338 | 20.835 |
| slot_pressure (N=50000) | — | — | 0.269 | 0.257 | 0.182 | 0.285 | 0.265 | 0.351 | 2.826 | 0.439 | 11.285 |
| slot_pressure (N=100000) | — | — | 0.550 | 0.504 | 0.353 | 0.561 | 0.510 | 0.699 | 5.595 | 0.856 | 22.275 |

## Relative steady-state performance against CPython

`CPython steady median / implementation steady median`; values above 1 mean faster than CPython's direct in-process measurement. Only successful, directly measured steady-state cells are shown.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 46.00x | 46.00x | 49.45x | 44.35x | 51.61x | 9.55x | 12.14x | 18.02x | 1.00x |
| int_arith (N=500000) | — | — | 46.89x | 46.79x | 50.87x | 45.88x | 53.42x | 9.76x | 12.24x | 18.90x | 1.00x |
| float_arith (N=100000) | — | — | 29.61x | 29.63x | 29.69x | 29.36x | 29.77x | 26.74x | 9.25x | 29.68x | 1.00x |
| float_arith (N=200000) | — | — | 27.69x | 27.42x | 27.53x | 27.57x | 27.74x | 24.85x | 8.70x | 27.65x | 1.00x |
| iter_fib (REPS=10000) | — | — | 264.03x | 274.52x | 1589.44x | 260.80x | 996.82x | 128.27x | 12.25x | 202.48x | 1.00x |
| iter_fib (REPS=20000) | — | — | 219.01x | 229.43x | 1311.86x | 215.73x | 883.48x | 106.22x | 10.25x | 167.52x | 1.00x |
| rec_fib (N=24) | — | — | 36.78x | 35.33x | 35.97x | 17.61x | 20.01x | 5.73x | 1.56x | 3.40x | 1.00x |
| rec_fib (N=26) | — | — | 37.05x | 35.19x | 35.69x | 17.50x | 21.13x | 5.70x | 1.55x | 3.40x | 1.00x |
| sieve (N=2000) | — | — | 282.99x | 284.97x | 218.60x | 127.14x | 116.39x | 40.40x | 6.07x | 38.71x | 1.00x |
| sieve (N=5000) | — | — | 300.99x | 296.89x | 229.85x | 140.31x | 124.71x | 41.22x | 6.39x | 41.10x | 1.00x |
| array_ops (ROUNDS=400) | — | — | 421.17x | 316.54x | 471.23x | 168.76x | 104.32x | 60.71x | 7.36x | 77.14x | 1.00x |
| array_ops (ROUNDS=800) | — | — | 432.16x | 325.54x | 492.69x | 172.73x | 188.38x | 61.99x | 7.53x | 82.40x | 1.00x |
| matmul (N=32) | — | — | 300.14x | 297.39x | 140.28x | 122.41x | 117.54x | 56.90x | 5.19x | 52.76x | 1.00x |
| matmul (N=48) | — | — | 325.27x | 312.98x | 166.41x | 122.18x | 137.62x | 57.05x | 5.00x | 56.60x | 1.00x |
| call_overhead (N=250000) | — | — | 110.05x | 110.77x | 111.22x | 85.12x | 118.47x | 81.00x | 3.48x | 39.28x | 1.00x |
| call_overhead (N=500000) | — | — | 102.26x | 102.19x | 104.09x | 79.30x | 109.52x | 76.15x | 3.21x | 35.45x | 1.00x |
| string_build (N=8000) | — | — | 525.57x | 94.01x | 297.23x | 211.68x | 100.07x | 34.94x | 4.22x | 56.46x | 1.00x |
| string_build (N=20000) | — | — | 918.80x | 164.59x | 511.05x | 364.28x | 206.41x | 60.53x | 7.12x | 59.97x | 1.00x |
| object_alloc (N=100000) | — | — | 22.29x | 19.32x | 23.35x | 11.87x | 26.61x | 181.67x | 1.69x | 189.97x | 1.00x |
| object_alloc (N=200000) | — | — | 23.01x | 19.64x | 24.14x | 12.33x | 26.50x | 182.68x | 1.74x | 197.63x | 1.00x |
| gc_pressure (N=150000) | — | — | 29.79x | 31.08x | 20.05x | 9.97x | 23.38x | 146.05x | 2.18x | 178.70x | 1.00x |
| gc_pressure (N=300000) | — | — | 26.90x | 28.12x | 18.51x | 9.09x | 20.29x | 132.14x | 1.99x | 163.04x | 1.00x |
| insertion_sort (N=512) | — | — | 303.27x | 297.00x | 229.23x | 286.77x | 419.12x | 106.53x | 6.67x | 51.27x | 1.00x |
| insertion_sort (N=768) | — | — | 343.89x | 349.68x | 251.73x | 333.78x | 502.10x | 123.08x | 7.10x | 55.31x | 1.00x |
| collatz (N=2000) | — | — | 86.80x | 81.28x | 85.68x | 63.30x | 52.00x | 38.96x | 3.01x | 18.94x | 1.00x |
| collatz (N=4000) | — | — | 71.71x | 72.97x | 79.49x | 57.02x | 49.56x | 34.57x | 2.80x | 18.87x | 1.00x |
| nested_loops (N=400) | — | — | 91.00x | 88.01x | 96.24x | 78.74x | 83.53x | 54.82x | 7.33x | 65.43x | 1.00x |
| nested_loops (N=600) | — | — | 82.36x | 85.28x | 91.76x | 73.73x | 78.26x | 50.33x | 6.89x | 61.63x | 1.00x |
| slot_pressure (N=50000) | — | — | 42.02x | 43.86x | 61.94x | 39.59x | 42.63x | 32.16x | 3.99x | 25.73x | 1.00x |
| slot_pressure (N=100000) | — | — | 40.47x | 44.15x | 63.15x | 39.70x | 43.67x | 31.85x | 3.98x | 26.02x | 1.00x |

## Peak resident memory

Maximum observed GNU-time `ru_maxrss` in MiB across validated end-to-end memory launches. Includes each runtime's own loading/data structures and (for BlueBird source) compiler memory.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 2.15 | 1.59 | 1.51 | 3.75 | 1.98 | 1.78 | 40.02 | 56.27 | 2.65 | 2.64 | 9.62 |
| int_arith (N=250000) | 2.15 | 1.59 | 1.76 | 3.93 | 2.00 | 1.98 | 40.60 | 62.41 | 2.89 | 2.89 | 9.62 |
| int_arith (N=500000) | 2.16 | 1.59 | 1.82 | 3.94 | 1.98 | 1.98 | 40.77 | 62.48 | 2.88 | 2.87 | 9.66 |
| float_arith (N=100000) | 2.15 | 1.59 | 1.76 | 3.96 | 2.00 | 1.98 | 40.04 | 62.64 | 3.02 | 2.87 | 10.05 |
| float_arith (N=200000) | 2.27 | 1.59 | 1.82 | 3.96 | 1.99 | 1.98 | 40.77 | 62.73 | 3.02 | 2.87 | 9.98 |
| iter_fib (REPS=10000) | 2.14 | 1.59 | 1.76 | 3.93 | 1.97 | 1.98 | 41.07 | 62.52 | 2.89 | 2.71 | 9.61 |
| iter_fib (REPS=20000) | 2.14 | 1.59 | 1.76 | 3.95 | 2.00 | 1.98 | 41.07 | 62.50 | 2.89 | 2.87 | 9.63 |
| rec_fib (N=24) | 2.27 | 1.75 | 1.76 | 3.95 | 2.00 | 1.98 | 40.59 | 62.48 | 2.87 | 2.82 | 9.62 |
| rec_fib (N=26) | 2.16 | 1.59 | 1.76 | 3.93 | 1.99 | 1.98 | 40.57 | 62.46 | 2.92 | 2.84 | 9.61 |
| sieve (N=2000) | 2.62 | 2.06 | 1.76 | 3.95 | 1.97 | 1.98 | 40.05 | 56.47 | 2.84 | 2.87 | 9.63 |
| sieve (N=5000) | 3.01 | 2.34 | 1.82 | 3.95 | 2.00 | 1.98 | 40.05 | 56.46 | 3.03 | 2.82 | 9.61 |
| array_ops (ROUNDS=400) | 2.59 | 1.90 | 1.76 | 3.95 | 2.00 | 1.98 | 41.66 | 64.07 | 2.93 | 2.82 | 9.66 |
| array_ops (ROUNDS=800) | 2.47 | 1.90 | 1.76 | 3.80 | 2.00 | 1.98 | 41.88 | 64.05 | 2.85 | 2.90 | 9.61 |
| matmul (N=32) | 2.57 | 2.06 | 1.82 | 3.95 | 1.99 | 1.98 | 40.04 | 63.01 | 2.88 | 2.83 | 9.72 |
| matmul (N=48) | 2.75 | 2.37 | 1.76 | 3.94 | 2.16 | 1.98 | 41.00 | 63.17 | 3.07 | 2.89 | 9.77 |
| call_overhead (N=250000) | 2.28 | 1.59 | 1.76 | 3.95 | 2.00 | 1.98 | 40.77 | 62.64 | 2.91 | 2.86 | 9.62 |
| call_overhead (N=500000) | 2.28 | 1.59 | 1.82 | 3.94 | 2.01 | 1.98 | 40.75 | 62.63 | 2.93 | 2.84 | 9.61 |
| string_build (N=8000) | 2.62 | 2.25 | 1.76 | 3.95 | 2.00 | 1.98 | 41.77 | 62.63 | 3.07 | 2.87 | 9.66 |
| string_build (N=20000) | 2.75 | 2.40 | 1.76 | 4.10 | 2.15 | 1.98 | 41.79 | 62.66 | 3.43 | 3.03 | 9.78 |
| object_alloc (N=100000) | 2.31 | 1.75 | 1.82 | 3.95 | 2.00 | 3.54 | 43.36 | 62.96 | 2.93 | 2.81 | 9.62 |
| object_alloc (N=200000) | 2.30 | 1.75 | 1.76 | 3.95 | 1.99 | 5.10 | 47.02 | 62.94 | 2.89 | 2.84 | 9.61 |
| gc_pressure (N=150000) | 2.28 | 1.75 | 1.82 | 3.93 | 2.00 | 6.04 | 47.80 | 63.82 | 2.93 | 2.82 | 9.61 |
| gc_pressure (N=300000) | 2.28 | 1.75 | 1.76 | 3.96 | 2.00 | 6.82 | 54.66 | 63.90 | 2.85 | 2.90 | 9.66 |
| insertion_sort (N=512) | 2.44 | 1.75 | 1.82 | 3.94 | 1.99 | 1.98 | 40.03 | 63.23 | 2.92 | 2.82 | 9.61 |
| insertion_sort (N=768) | 2.44 | 1.90 | 1.76 | 3.91 | 1.99 | 1.98 | 41.21 | 63.12 | 2.88 | 2.75 | 9.66 |
| collatz (N=2000) | 2.16 | 1.75 | 1.76 | 3.95 | 1.99 | 1.98 | 40.68 | 62.46 | 2.90 | 2.83 | 9.57 |
| collatz (N=4000) | 2.28 | 1.75 | 1.76 | 3.94 | 1.99 | 1.98 | 40.90 | 62.50 | 2.89 | 2.87 | 9.62 |
| nested_loops (N=400) | 2.16 | 1.59 | 1.76 | 3.95 | 2.01 | 1.98 | 40.58 | 62.47 | 2.89 | 2.86 | 9.62 |
| nested_loops (N=600) | 2.16 | 1.59 | 1.82 | 3.96 | 2.00 | 1.98 | 40.75 | 62.49 | 2.84 | 2.89 | 9.62 |
| slot_pressure (N=50000) | 2.16 | 1.75 | 1.76 | 3.94 | 2.01 | 1.98 | 40.00 | 62.87 | 2.92 | 2.89 | 9.61 |
| slot_pressure (N=100000) | 2.27 | 1.75 | 1.76 | 3.91 | 2.01 | 1.98 | 40.04 | 62.85 | 2.90 | 2.80 | 9.63 |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.648 | 0.536 | 20.358 | 173.550 | 57.147 | 67.203 | 528.684 |
| int_arith | 0.837 | 0.649 | 39.012 | 226.749 | 144.844 | 71.779 | 604.503 |
| float_arith | 0.747 | 0.621 | 38.661 | 228.703 | 145.511 | 70.061 | 614.185 |
| iter_fib | 0.793 | 0.677 | 38.718 | 226.666 | 143.525 | 70.545 | 602.072 |
| rec_fib | 0.740 | 0.647 | 38.558 | 225.956 | 143.344 | 70.461 | 599.054 |
| sieve | 0.704 | 0.564 | 52.115 | 250.401 | 152.007 | 70.460 | 601.851 |
| array_ops | 0.735 | 0.597 | 46.617 | 265.379 | 160.799 | 69.695 | 610.617 |
| matmul | 0.718 | 0.610 | 52.487 | 269.771 | 160.795 | 71.417 | 615.926 |
| call_overhead | 0.783 | 0.647 | 38.540 | 227.706 | 143.218 | 71.547 | 602.373 |
| string_build | 0.713 | 0.582 | 58.074 | 240.727 | 148.568 | 69.910 | 617.410 |
| object_alloc | 0.744 | 0.642 | 40.722 | 230.039 | 144.644 | 72.916 | 603.174 |
| gc_pressure | 0.786 | 0.672 | 41.120 | 226.859 | 152.237 | 66.281 | 600.789 |
| insertion_sort | 0.702 | 0.588 | 43.771 | 244.668 | 158.339 | 70.039 | 593.402 |
| collatz | 0.751 | 0.640 | 39.554 | 228.132 | 151.830 | 71.082 | 598.021 |
| nested_loops | 0.768 | 0.637 | 38.236 | 223.675 | 143.726 | 70.275 | 590.945 |
| slot_pressure | 0.897 | 0.756 | 42.869 | 230.924 | 147.670 | 72.037 | 606.605 |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.478 |
| bbvm | 0.447 |
| c | 0.371 |
| cpp | 0.750 |
| rust | 0.486 |
| go | 0.757 |
| java | 16.504 |
| node | 64.241 |
| lua | 0.667 |
| luajit | 0.590 |
| python | 8.207 |

## Skipped, unsupported and failed cells

No benchmark end-to-end cell failed during this run.

No steady-state measurement cell failed during this run.

Skipped/unsupported rows are preserved in the JSON and summary CSV with explicit status and reason strings.

## Raw data and status counts

- JSON with raw samples, metadata and statuses: `cross-language-expanded-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `cross-language-expanded-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `cross-language-expanded-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `cross-language-expanded-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `cross-language-expanded-linux-x86_64_warmup_samples.csv`
- Summary CSV: `cross-language-expanded-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 341}`
- Steady-state status counts: `{'not_applicable': 11, 'unsupported': 60, 'ok': 270}`
