# Cross-language BlueBird benchmark results (expanded)

Dataset: `opt12-jit2-linux-x86_64`  
Generated: 2026-12-29T05:26:21.202055+00:00  
BlueBird Git commit: `f16befa3a6c3a2481e7ed2e2b7acdbb90ce0c5a4` on `optimize`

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
| startup | 0.639 | 0.630 | 0.482 | 0.915 | 0.649 | 1.052 | 19.976 | 71.025 | 0.878 | 0.873 | 9.828 |
| int_arith (N=250000) | 1.670 | 1.607 | 1.459 | 2.067 | 1.542 | 2.702 | 24.391 | 75.298 | 3.696 | 3.674 | 47.556 |
| int_arith (N=500000) | 2.721 | 2.562 | 2.416 | 3.186 | 2.498 | 2.850 | 25.961 | 80.387 | 6.270 | 5.352 | 83.169 |
| float_arith (N=100000) | 1.424 | 1.485 | 1.128 | 1.513 | 1.575 | 1.668 | 21.944 | 71.568 | 2.700 | 1.633 | 24.456 |
| float_arith (N=200000) | 2.210 | 2.152 | 1.547 | 2.236 | 1.589 | 2.302 | 24.758 | 73.945 | 3.732 | 2.141 | 36.820 |
| iter_fib (REPS=10000) | 1.324 | 0.966 | 0.687 | 1.244 | 0.717 | 1.191 | 24.891 | 71.591 | 3.761 | 1.154 | 40.715 |
| iter_fib (REPS=20000) | 1.727 | 1.554 | 0.780 | 1.447 | 0.866 | 1.593 | 24.995 | 73.748 | 6.425 | 1.369 | 72.546 |
| rec_fib (N=24) | 1.103 | 0.961 | 0.752 | 1.529 | 0.902 | 1.514 | 21.416 | 73.487 | 3.253 | 1.435 | 13.993 |
| rec_fib (N=26) | 1.503 | 1.299 | 0.844 | 1.432 | 1.031 | 1.953 | 21.703 | 76.402 | 7.734 | 2.055 | 20.904 |
| sieve (N=2000) | 0.809 | 0.623 | 0.544 | 1.108 | 0.583 | 0.964 | 19.233 | 70.022 | 1.008 | 0.829 | 10.560 |
| sieve (N=5000) | 0.873 | 0.798 | 0.576 | 1.142 | 0.697 | 1.059 | 19.788 | 70.818 | 1.158 | 0.908 | 10.843 |
| array_ops (ROUNDS=400) | 1.227 | 0.860 | 0.649 | 1.049 | 0.889 | 1.187 | 24.256 | 75.648 | 2.708 | 1.268 | 24.212 |
| array_ops (ROUNDS=800) | 1.224 | 1.017 | 0.823 | 1.321 | 0.720 | 1.296 | 25.215 | 73.786 | 4.446 | 1.692 | 38.192 |
| matmul (N=32) | 1.029 | 0.889 | 0.589 | 1.333 | 0.689 | 1.286 | 20.300 | 74.999 | 1.960 | 1.026 | 15.021 |
| matmul (N=48) | 1.068 | 0.988 | 0.617 | 1.719 | 1.092 | 1.642 | 22.827 | 75.905 | 3.722 | 1.168 | 25.147 |
| call_overhead (N=250000) | 1.502 | 1.105 | 0.738 | 1.289 | 0.983 | 1.349 | 22.308 | 71.066 | 6.218 | 1.429 | 28.193 |
| call_overhead (N=500000) | 1.679 | 1.323 | 1.039 | 1.680 | 1.295 | 1.504 | 23.810 | 72.236 | 11.768 | 2.175 | 46.306 |
| string_build (N=8000) | 1.137 | 0.690 | 0.518 | 1.036 | 0.646 | 0.959 | 30.914 | 70.833 | 1.481 | 0.896 | 12.747 |
| string_build (N=20000) | 0.979 | 0.956 | 0.539 | 0.991 | 0.782 | 1.030 | 33.731 | 72.265 | 2.845 | 1.104 | 20.396 |
| object_alloc (N=100000) | 0.942 | 1.012 | 1.558 | 2.042 | 1.588 | 2.788 | 24.621 | 72.086 | 10.815 | 1.696 | 26.903 |
| object_alloc (N=200000) | 1.137 | 1.092 | 2.226 | 3.232 | 2.342 | 4.531 | 26.982 | 72.163 | 20.698 | 1.426 | 41.900 |
| gc_pressure (N=150000) | 1.136 | 0.972 | 1.675 | 1.888 | 2.255 | 4.366 | 27.859 | 73.191 | 12.708 | 1.579 | 33.977 |
| gc_pressure (N=300000) | 1.373 | 1.292 | 2.325 | 2.858 | 3.393 | 7.192 | 30.325 | 72.601 | 23.761 | 1.463 | 56.029 |
| insertion_sort (N=512) | 1.015 | 1.080 | 0.543 | 1.333 | 0.724 | 1.036 | 21.616 | 74.191 | 1.881 | 1.297 | 18.083 |
| insertion_sort (N=768) | 1.327 | 0.973 | 0.807 | 1.253 | 0.842 | 1.187 | 22.430 | 75.102 | 3.471 | 1.305 | 26.306 |
| collatz (N=2000) | 1.106 | 1.200 | 0.681 | 1.316 | 0.874 | 1.429 | 23.105 | 72.703 | 5.190 | 1.617 | 22.039 |
| collatz (N=4000) | 1.565 | 1.590 | 0.987 | 1.837 | 1.182 | 1.689 | 24.865 | 73.921 | 9.460 | 2.752 | 37.271 |
| nested_loops (N=400) | 0.924 | 0.898 | 0.612 | 1.564 | 0.896 | 1.446 | 22.445 | 73.255 | 2.888 | 1.110 | 21.421 |
| nested_loops (N=600) | 1.331 | 1.076 | 0.966 | 1.474 | 1.282 | 1.649 | 25.600 | 79.796 | 4.416 | 1.821 | 36.772 |
| slot_pressure (N=50000) | 1.178 | 0.987 | 0.903 | 1.392 | 1.034 | 1.289 | 23.886 | 75.361 | 4.455 | 1.594 | 22.629 |
| slot_pressure (N=100000) | 1.768 | 1.588 | 1.392 | 1.741 | 1.176 | 1.873 | 25.594 | 74.578 | 7.031 | 2.148 | 35.795 |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.01x | 1.33x | 0.70x | 0.99x | 0.61x | 0.03x | 0.01x | 0.73x | 0.73x | 0.07x |
| int_arith (N=250000) | 1.00x | 1.04x | 1.14x | 0.81x | 1.08x | 0.62x | 0.07x | 0.02x | 0.45x | 0.45x | 0.04x |
| int_arith (N=500000) | 1.00x | 1.06x | 1.13x | 0.85x | 1.09x | 0.95x | 0.10x | 0.03x | 0.43x | 0.51x | 0.03x |
| float_arith (N=100000) | 1.00x | 0.96x | 1.26x | 0.94x | 0.90x | 0.85x | 0.06x | 0.02x | 0.53x | 0.87x | 0.06x |
| float_arith (N=200000) | 1.00x | 1.03x | 1.43x | 0.99x | 1.39x | 0.96x | 0.09x | 0.03x | 0.59x | 1.03x | 0.06x |
| iter_fib (REPS=10000) | 1.00x | 1.37x | 1.93x | 1.06x | 1.85x | 1.11x | 0.05x | 0.02x | 0.35x | 1.15x | 0.03x |
| iter_fib (REPS=20000) | 1.00x | 1.11x | 2.21x | 1.19x | 1.99x | 1.08x | 0.07x | 0.02x | 0.27x | 1.26x | 0.02x |
| rec_fib (N=24) | 1.00x | 1.15x | 1.47x | 0.72x | 1.22x | 0.73x | 0.05x | 0.02x | 0.34x | 0.77x | 0.08x |
| rec_fib (N=26) | 1.00x | 1.16x | 1.78x | 1.05x | 1.46x | 0.77x | 0.07x | 0.02x | 0.19x | 0.73x | 0.07x |
| sieve (N=2000) | 1.00x | 1.30x | 1.49x | 0.73x | 1.39x | 0.84x | 0.04x | 0.01x | 0.80x | 0.98x | 0.08x |
| sieve (N=5000) | 1.00x | 1.09x | 1.52x | 0.76x | 1.25x | 0.82x | 0.04x | 0.01x | 0.75x | 0.96x | 0.08x |
| array_ops (ROUNDS=400) | 1.00x | 1.43x | 1.89x | 1.17x | 1.38x | 1.03x | 0.05x | 0.02x | 0.45x | 0.97x | 0.05x |
| array_ops (ROUNDS=800) | 1.00x | 1.20x | 1.49x | 0.93x | 1.70x | 0.94x | 0.05x | 0.02x | 0.28x | 0.72x | 0.03x |
| matmul (N=32) | 1.00x | 1.16x | 1.75x | 0.77x | 1.49x | 0.80x | 0.05x | 0.01x | 0.52x | 1.00x | 0.07x |
| matmul (N=48) | 1.00x | 1.08x | 1.73x | 0.62x | 0.98x | 0.65x | 0.05x | 0.01x | 0.29x | 0.91x | 0.04x |
| call_overhead (N=250000) | 1.00x | 1.36x | 2.03x | 1.16x | 1.53x | 1.11x | 0.07x | 0.02x | 0.24x | 1.05x | 0.05x |
| call_overhead (N=500000) | 1.00x | 1.27x | 1.62x | 1.00x | 1.30x | 1.12x | 0.07x | 0.02x | 0.14x | 0.77x | 0.04x |
| string_build (N=8000) | 1.00x | 1.65x | 2.19x | 1.10x | 1.76x | 1.19x | 0.04x | 0.02x | 0.77x | 1.27x | 0.09x |
| string_build (N=20000) | 1.00x | 1.02x | 1.82x | 0.99x | 1.25x | 0.95x | 0.03x | 0.01x | 0.34x | 0.89x | 0.05x |
| object_alloc (N=100000) | 1.00x | 0.93x | 0.60x | 0.46x | 0.59x | 0.34x | 0.04x | 0.01x | 0.09x | 0.56x | 0.03x |
| object_alloc (N=200000) | 1.00x | 1.04x | 0.51x | 0.35x | 0.49x | 0.25x | 0.04x | 0.02x | 0.05x | 0.80x | 0.03x |
| gc_pressure (N=150000) | 1.00x | 1.17x | 0.68x | 0.60x | 0.50x | 0.26x | 0.04x | 0.02x | 0.09x | 0.72x | 0.03x |
| gc_pressure (N=300000) | 1.00x | 1.06x | 0.59x | 0.48x | 0.40x | 0.19x | 0.05x | 0.02x | 0.06x | 0.94x | 0.02x |
| insertion_sort (N=512) | 1.00x | 0.94x | 1.87x | 0.76x | 1.40x | 0.98x | 0.05x | 0.01x | 0.54x | 0.78x | 0.06x |
| insertion_sort (N=768) | 1.00x | 1.36x | 1.65x | 1.06x | 1.58x | 1.12x | 0.06x | 0.02x | 0.38x | 1.02x | 0.05x |
| collatz (N=2000) | 1.00x | 0.92x | 1.62x | 0.84x | 1.26x | 0.77x | 0.05x | 0.02x | 0.21x | 0.68x | 0.05x |
| collatz (N=4000) | 1.00x | 0.98x | 1.59x | 0.85x | 1.32x | 0.93x | 0.06x | 0.02x | 0.17x | 0.57x | 0.04x |
| nested_loops (N=400) | 1.00x | 1.03x | 1.51x | 0.59x | 1.03x | 0.64x | 0.04x | 0.01x | 0.32x | 0.83x | 0.04x |
| nested_loops (N=600) | 1.00x | 1.24x | 1.38x | 0.90x | 1.04x | 0.81x | 0.05x | 0.02x | 0.30x | 0.73x | 0.04x |
| slot_pressure (N=50000) | 1.00x | 1.19x | 1.30x | 0.85x | 1.14x | 0.91x | 0.05x | 0.02x | 0.26x | 0.74x | 0.05x |
| slot_pressure (N=100000) | 1.00x | 1.11x | 1.27x | 1.02x | 1.50x | 0.94x | 0.07x | 0.02x | 0.25x | 0.82x | 0.05x |

## Steady-state workload time (direct in-process measurement)

Milliseconds per workload invocation after in-process warm-up, amortized across the recorded batch. Lower is faster. Warm-up and measured batches run in the same process; raw batch totals are preserved in JSON/CSV. `—` means not directly measurable (BlueBird source/BBVM) or not available/skipped/failed.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 0.744 | 0.747 | 0.685 | 0.755 | 0.656 | 3.602 | 2.782 | 1.845 | 34.769 |
| int_arith (N=500000) | — | — | 1.505 | 1.476 | 1.359 | 1.525 | 1.331 | 7.275 | 5.481 | 3.722 | 72.658 |
| float_arith (N=100000) | — | — | 0.452 | 0.454 | 0.453 | 0.454 | 0.455 | 0.507 | 1.427 | 0.455 | 12.532 |
| float_arith (N=200000) | — | — | 0.908 | 0.906 | 0.916 | 0.903 | 0.913 | 1.037 | 2.992 | 0.911 | 24.982 |
| iter_fib (REPS=10000) | — | — | 0.118 | 0.114 | 0.019 | 0.122 | 0.030 | 0.245 | 2.533 | 0.154 | 26.165 |
| iter_fib (REPS=20000) | — | — | 0.238 | 0.227 | 0.039 | 0.242 | 0.059 | 0.504 | 5.429 | 0.332 | 56.418 |
| rec_fib (N=24) | — | — | 0.095 | 0.099 | 0.095 | 0.196 | 0.164 | 0.592 | 2.211 | 1.014 | 3.443 |
| rec_fib (N=26) | — | — | 0.242 | 0.261 | 0.271 | 0.513 | 0.454 | 1.657 | 5.809 | 2.663 | 8.939 |
| sieve (N=2000) | — | — | 0.001 | 0.001 | 0.001 | 0.002 | 0.003 | 0.008 | 0.051 | 0.008 | 0.318 |
| sieve (N=5000) | — | — | 0.003 | 0.003 | 0.004 | 0.006 | 0.007 | 0.021 | 0.128 | 0.020 | 0.884 |
| array_ops (ROUNDS=400) | — | — | 0.028 | 0.037 | 0.026 | 0.071 | 0.072 | 0.196 | 1.665 | 0.150 | 11.597 |
| array_ops (ROUNDS=800) | — | — | 0.056 | 0.074 | 0.051 | 0.141 | 0.132 | 0.396 | 3.332 | 0.295 | 23.163 |
| matmul (N=32) | — | — | 0.014 | 0.014 | 0.030 | 0.034 | 0.036 | 0.074 | 0.780 | 0.076 | 3.924 |
| matmul (N=48) | — | — | 0.039 | 0.041 | 0.078 | 0.103 | 0.092 | 0.228 | 2.492 | 0.224 | 13.056 |
| call_overhead (N=250000) | — | — | 0.158 | 0.157 | 0.156 | 0.207 | 0.153 | 0.216 | 5.063 | 0.445 | 17.041 |
| call_overhead (N=500000) | — | — | 0.317 | 0.319 | 0.307 | 0.416 | 0.286 | 0.437 | 10.218 | 0.931 | 33.301 |
| string_build (N=8000) | — | — | 0.005 | 0.024 | 0.008 | 0.011 | 0.023 | 0.070 | 0.547 | 0.041 | 2.444 |
| string_build (N=20000) | — | — | 0.011 | 0.064 | 0.020 | 0.028 | 0.050 | 0.169 | 1.384 | 0.170 | 9.510 |
| object_alloc (N=100000) | — | — | 0.744 | 0.872 | 0.710 | 1.451 | 0.615 | 0.092 | 9.650 | 0.087 | 16.041 |
| object_alloc (N=200000) | — | — | 1.539 | 1.752 | 1.412 | 2.852 | 1.309 | 0.185 | 19.298 | 0.174 | 32.584 |
| gc_pressure (N=150000) | — | — | 0.815 | 0.770 | 1.149 | 2.417 | 1.099 | 0.166 | 11.117 | 0.138 | 24.030 |
| gc_pressure (N=300000) | — | — | 1.612 | 1.597 | 2.361 | 5.113 | 2.254 | 0.328 | 22.969 | 0.270 | 45.072 |
| insertion_sort (N=512) | — | — | 0.021 | 0.021 | 0.028 | 0.022 | 0.047 | 0.057 | 0.945 | 0.120 | 6.477 |
| insertion_sort (N=768) | — | — | 0.043 | 0.043 | 0.058 | 0.044 | 0.030 | 0.120 | 2.158 | 0.263 | 15.471 |
| collatz (N=2000) | — | — | 0.130 | 0.133 | 0.126 | 0.173 | 0.212 | 0.281 | 3.783 | 0.508 | 10.688 |
| collatz (N=4000) | — | — | 0.316 | 0.327 | 0.282 | 0.410 | 0.464 | 0.657 | 8.337 | 1.330 | 24.730 |
| nested_loops (N=400) | — | — | 0.112 | 0.111 | 0.103 | 0.127 | 0.121 | 0.185 | 1.371 | 0.161 | 9.445 |
| nested_loops (N=600) | — | — | 0.257 | 0.268 | 0.249 | 0.286 | 0.269 | 0.430 | 3.129 | 0.352 | 22.567 |
| slot_pressure (N=50000) | — | — | 0.292 | 0.265 | 0.189 | 0.291 | 0.263 | 0.370 | 2.887 | 0.431 | 12.003 |
| slot_pressure (N=100000) | — | — | 0.596 | 0.532 | 0.364 | 0.568 | 0.525 | 0.716 | 5.679 | 0.865 | 23.589 |

## Relative steady-state performance against CPython

Lua and LuaJIT measure process CPU time and are excluded from wall-clock ratios.

`CPython steady median / implementation steady median`; values above 1 mean faster than CPython's direct in-process measurement. Only successful, directly measured steady-state cells are shown.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 46.71x | 46.57x | 50.78x | 46.02x | 52.99x | 9.65x | — | — | 1.00x |
| int_arith (N=500000) | — | — | 48.28x | 49.23x | 53.45x | 47.63x | 54.60x | 9.99x | — | — | 1.00x |
| float_arith (N=100000) | — | — | 27.75x | 27.58x | 27.63x | 27.61x | 27.55x | 24.70x | — | — | 1.00x |
| float_arith (N=200000) | — | — | 27.52x | 27.56x | 27.28x | 27.67x | 27.35x | 24.09x | — | — | 1.00x |
| iter_fib (REPS=10000) | — | — | 221.86x | 228.66x | 1345.08x | 214.93x | 863.30x | 106.67x | — | — | 1.00x |
| iter_fib (REPS=20000) | — | — | 236.85x | 248.50x | 1431.11x | 233.46x | 960.74x | 112.01x | — | — | 1.00x |
| rec_fib (N=24) | — | — | 36.07x | 34.78x | 36.38x | 17.58x | 21.03x | 5.82x | — | — | 1.00x |
| rec_fib (N=26) | — | — | 36.91x | 34.30x | 32.97x | 17.41x | 19.69x | 5.40x | — | — | 1.00x |
| sieve (N=2000) | — | — | 286.91x | 286.08x | 223.19x | 130.72x | 117.82x | 38.78x | — | — | 1.00x |
| sieve (N=5000) | — | — | 318.95x | 318.61x | 247.83x | 149.58x | 129.34x | 41.17x | — | — | 1.00x |
| array_ops (ROUNDS=400) | — | — | 410.98x | 310.61x | 444.58x | 163.62x | 161.85x | 59.27x | — | — | 1.00x |
| array_ops (ROUNDS=800) | — | — | 414.63x | 311.93x | 451.75x | 163.76x | 174.97x | 58.46x | — | — | 1.00x |
| matmul (N=32) | — | — | 281.56x | 277.45x | 128.85x | 114.25x | 110.17x | 53.08x | — | — | 1.00x |
| matmul (N=48) | — | — | 336.66x | 319.85x | 167.29x | 127.04x | 141.57x | 57.27x | — | — | 1.00x |
| call_overhead (N=250000) | — | — | 108.09x | 108.48x | 109.44x | 82.32x | 111.34x | 78.86x | — | — | 1.00x |
| call_overhead (N=500000) | — | — | 105.19x | 104.25x | 108.64x | 80.07x | 116.25x | 76.24x | — | — | 1.00x |
| string_build (N=8000) | — | — | 540.48x | 100.02x | 305.84x | 218.71x | 104.29x | 34.88x | — | — | 1.00x |
| string_build (N=20000) | — | — | 853.95x | 149.48x | 480.09x | 344.49x | 190.58x | 56.38x | — | — | 1.00x |
| object_alloc (N=100000) | — | — | 21.56x | 18.39x | 22.59x | 11.05x | 26.09x | 174.10x | — | — | 1.00x |
| object_alloc (N=200000) | — | — | 21.17x | 18.60x | 23.08x | 11.42x | 24.90x | 176.24x | — | — | 1.00x |
| gc_pressure (N=150000) | — | — | 29.50x | 31.21x | 20.91x | 9.94x | 21.87x | 144.98x | — | — | 1.00x |
| gc_pressure (N=300000) | — | — | 27.97x | 28.23x | 19.09x | 8.82x | 20.00x | 137.44x | — | — | 1.00x |
| insertion_sort (N=512) | — | — | 307.25x | 306.85x | 233.96x | 297.56x | 136.41x | 112.65x | — | — | 1.00x |
| insertion_sort (N=768) | — | — | 361.21x | 361.60x | 265.21x | 350.04x | 520.48x | 129.28x | — | — | 1.00x |
| collatz (N=2000) | — | — | 82.21x | 80.10x | 84.82x | 61.83x | 50.37x | 37.99x | — | — | 1.00x |
| collatz (N=4000) | — | — | 78.34x | 75.62x | 87.67x | 60.28x | 53.25x | 37.66x | — | — | 1.00x |
| nested_loops (N=400) | — | — | 84.01x | 85.23x | 91.62x | 74.09x | 78.20x | 51.17x | — | — | 1.00x |
| nested_loops (N=600) | — | — | 87.94x | 84.29x | 90.52x | 78.83x | 83.87x | 52.48x | — | — | 1.00x |
| slot_pressure (N=50000) | — | — | 41.11x | 45.35x | 63.63x | 41.22x | 45.57x | 32.44x | — | — | 1.00x |
| slot_pressure (N=100000) | — | — | 39.58x | 44.31x | 64.85x | 41.54x | 44.95x | 32.96x | — | — | 1.00x |

## Peak resident memory

Maximum observed GNU-time `ru_maxrss` in MiB across validated end-to-end memory launches. Includes each runtime's own loading/data structures and (for BlueBird source) compiler memory.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 2.05 | 1.80 | 1.45 | 3.78 | 1.98 | 1.78 | 40.04 | 54.79 | 2.61 | 2.63 | 9.35 |
| int_arith (N=250000) | 2.29 | 2.08 | 1.76 | 3.90 | 1.94 | 1.96 | 40.70 | 60.64 | 2.90 | 2.83 | 9.50 |
| int_arith (N=500000) | 2.29 | 2.08 | 1.76 | 3.81 | 1.92 | 1.96 | 40.74 | 60.66 | 2.91 | 2.72 | 9.38 |
| float_arith (N=100000) | 2.32 | 2.08 | 1.76 | 3.81 | 1.94 | 1.96 | 40.01 | 60.85 | 2.88 | 2.89 | 9.85 |
| float_arith (N=200000) | 2.45 | 2.08 | 1.76 | 3.89 | 1.93 | 1.96 | 40.70 | 60.86 | 2.91 | 2.91 | 9.78 |
| iter_fib (REPS=10000) | 2.45 | 2.08 | 1.76 | 3.89 | 1.93 | 1.96 | 40.98 | 60.86 | 2.90 | 2.71 | 9.46 |
| iter_fib (REPS=20000) | 2.45 | 2.08 | 1.76 | 3.89 | 1.94 | 1.96 | 41.01 | 60.86 | 2.83 | 2.83 | 9.55 |
| rec_fib (N=24) | 2.29 | 2.08 | 1.76 | 3.81 | 1.92 | 1.96 | 40.52 | 60.70 | 2.90 | 2.80 | 9.55 |
| rec_fib (N=26) | 2.29 | 1.98 | 1.76 | 3.81 | 1.95 | 1.96 | 40.56 | 60.71 | 2.91 | 2.83 | 9.41 |
| sieve (N=2000) | 2.45 | 2.08 | 1.76 | 3.93 | 1.95 | 1.96 | 40.00 | 54.81 | 2.86 | 2.72 | 9.47 |
| sieve (N=5000) | 2.45 | 2.02 | 1.76 | 3.81 | 1.95 | 1.96 | 40.00 | 54.82 | 3.02 | 2.83 | 9.55 |
| array_ops (ROUNDS=400) | 2.45 | 2.08 | 1.76 | 3.93 | 1.93 | 1.96 | 40.78 | 62.31 | 2.85 | 2.70 | 9.41 |
| array_ops (ROUNDS=800) | 2.45 | 2.08 | 1.76 | 3.81 | 1.94 | 1.96 | 41.67 | 62.30 | 2.82 | 2.83 | 9.39 |
| matmul (N=32) | 2.45 | 2.08 | 1.76 | 3.93 | 1.93 | 1.96 | 40.04 | 61.27 | 2.80 | 2.83 | 9.66 |
| matmul (N=48) | 2.61 | 2.08 | 1.76 | 3.93 | 2.09 | 1.96 | 40.94 | 61.08 | 3.07 | 2.85 | 9.62 |
| call_overhead (N=250000) | 2.45 | 2.08 | 1.76 | 3.80 | 1.94 | 1.96 | 40.55 | 60.87 | 2.80 | 2.83 | 9.41 |
| call_overhead (N=500000) | 2.45 | 2.08 | 1.76 | 3.93 | 1.93 | 1.96 | 40.73 | 60.83 | 2.77 | 2.80 | 9.55 |
| string_build (N=8000) | 2.45 | 2.08 | 1.76 | 3.93 | 1.95 | 1.96 | 41.73 | 60.94 | 3.04 | 2.82 | 9.55 |
| string_build (N=20000) | 2.45 | 2.08 | 1.76 | 3.95 | 2.08 | 1.96 | 41.79 | 60.83 | 3.32 | 3.03 | 9.70 |
| object_alloc (N=100000) | 2.45 | 2.08 | 1.76 | 3.90 | 1.93 | 3.53 | 43.31 | 61.14 | 2.84 | 2.65 | 9.49 |
| object_alloc (N=200000) | 2.33 | 2.08 | 1.76 | 3.81 | 1.91 | 5.09 | 46.95 | 61.21 | 2.85 | 2.76 | 9.41 |
| gc_pressure (N=150000) | 2.29 | 2.08 | 1.76 | 3.81 | 1.92 | 6.03 | 47.74 | 62.07 | 2.91 | 2.62 | 9.47 |
| gc_pressure (N=300000) | 2.29 | 2.08 | 1.76 | 3.86 | 2.02 | 6.65 | 54.62 | 61.80 | 2.86 | 2.73 | 9.47 |
| insertion_sort (N=512) | 2.45 | 2.08 | 1.76 | 3.79 | 1.92 | 1.96 | 40.06 | 61.25 | 2.82 | 2.80 | 9.41 |
| insertion_sort (N=768) | 2.45 | 2.08 | 1.76 | 3.93 | 1.93 | 1.96 | 40.05 | 61.40 | 2.88 | 2.71 | 9.50 |
| collatz (N=2000) | 2.29 | 2.08 | 1.76 | 3.81 | 1.91 | 1.96 | 40.03 | 60.79 | 2.82 | 2.73 | 9.55 |
| collatz (N=4000) | 2.29 | 2.08 | 1.76 | 3.85 | 1.93 | 1.96 | 40.71 | 60.69 | 2.79 | 2.66 | 9.52 |
| nested_loops (N=400) | 2.17 | 2.08 | 1.76 | 3.81 | 1.94 | 1.96 | 40.66 | 60.71 | 2.72 | 2.83 | 9.34 |
| nested_loops (N=600) | 2.45 | 2.08 | 1.76 | 3.93 | 1.91 | 1.96 | 40.54 | 60.83 | 2.77 | 2.82 | 9.46 |
| slot_pressure (N=50000) | 2.45 | 2.08 | 1.76 | 3.93 | 1.94 | 1.98 | 40.02 | 61.31 | 2.80 | 2.62 | 9.56 |
| slot_pressure (N=100000) | 2.45 | 2.08 | 1.76 | 3.93 | 1.95 | 1.96 | 40.00 | 61.14 | 2.91 | 2.82 | 9.55 |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.354 | 0.984 | 29.424 | 214.288 | 76.880 | 105.731 | 547.927 |
| int_arith | 1.531 | 1.380 | 50.905 | 272.410 | 162.159 | 98.871 | 643.796 |
| float_arith | 0.999 | 1.058 | 48.479 | 266.225 | 162.324 | 110.149 | 620.786 |
| iter_fib | 1.277 | 1.189 | 48.074 | 268.383 | 164.108 | 109.907 | 634.478 |
| rec_fib | 1.232 | 0.955 | 60.002 | 286.521 | 166.903 | 116.967 | 674.847 |
| sieve | 1.071 | 0.770 | 61.418 | 278.627 | 166.506 | 97.808 | 637.814 |
| array_ops | 1.278 | 0.906 | 62.381 | 319.364 | 184.518 | 112.723 | 644.123 |
| matmul | 1.063 | 0.937 | 68.107 | 307.843 | 175.169 | 111.976 | 648.232 |
| call_overhead | 1.588 | 1.194 | 47.370 | 260.922 | 162.664 | 112.127 | 651.476 |
| string_build | 1.500 | 1.046 | 72.500 | 285.539 | 167.840 | 106.102 | 663.215 |
| object_alloc | 1.701 | 1.259 | 51.603 | 264.156 | 163.877 | 104.403 | 638.197 |
| gc_pressure | 1.144 | 0.950 | 49.322 | 265.435 | 161.532 | 102.181 | 641.564 |
| insertion_sort | 1.090 | 0.908 | 56.751 | 291.810 | 175.734 | 110.525 | 641.566 |
| collatz | 1.261 | 0.954 | 53.283 | 267.980 | 160.277 | 107.243 | 635.726 |
| nested_loops | 1.358 | 1.263 | 50.524 | 275.329 | 169.087 | 113.289 | 639.174 |
| slot_pressure | 1.516 | 1.337 | 54.424 | 292.118 | 175.606 | 116.396 | 708.100 |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.639 |
| bbvm | 0.630 |
| c | 0.482 |
| cpp | 0.915 |
| rust | 0.649 |
| go | 1.052 |
| java | 19.976 |
| node | 71.025 |
| lua | 0.878 |
| luajit | 0.873 |
| python | 9.828 |

## Skipped, unsupported and failed cells

No benchmark end-to-end cell failed during this run.

No steady-state measurement cell failed during this run.

Skipped/unsupported rows are preserved in the JSON and summary CSV with explicit status and reason strings.

## Raw data and status counts

- JSON with raw samples, metadata and statuses: `opt12-jit2-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `opt12-jit2-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `opt12-jit2-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `opt12-jit2-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `opt12-jit2-linux-x86_64_warmup_samples.csv`
- Summary CSV: `opt12-jit2-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 341}`
- Steady-state status counts: `{'not_applicable': 11, 'unsupported': 60, 'ok': 270}`
