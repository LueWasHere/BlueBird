# Cross-language BlueBird benchmark results (expanded)

Dataset: `opt10-compact-linux-x86_64`  
Generated: 2026-12-29T03:18:43.666518+00:00  
BlueBird Git commit: `ed2a4662bc2290db357dde86aa9d60c3558e36ba` on `optimize`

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
| startup | 0.618 | 0.551 | 0.463 | 0.900 | 0.672 | 0.928 | 19.660 | 70.956 | 0.885 | 0.809 | 10.155 |
| int_arith (N=250000) | 2.613 | 2.359 | 1.360 | 2.044 | 1.599 | 2.012 | 24.200 | 76.060 | 4.223 | 3.240 | 48.465 |
| int_arith (N=500000) | 3.803 | 3.705 | 2.294 | 3.272 | 2.298 | 2.940 | 25.578 | 78.602 | 6.453 | 5.206 | 85.594 |
| float_arith (N=100000) | 2.335 | 2.105 | 1.206 | 1.765 | 1.639 | 1.678 | 22.552 | 72.860 | 2.982 | 1.657 | 24.397 |
| float_arith (N=200000) | 3.470 | 3.229 | 1.690 | 2.592 | 2.007 | 2.243 | 24.594 | 72.379 | 3.981 | 2.160 | 38.254 |
| iter_fib (REPS=10000) | 3.285 | 2.972 | 0.731 | 1.337 | 0.728 | 1.364 | 23.731 | 70.847 | 3.932 | 1.105 | 39.326 |
| iter_fib (REPS=20000) | 5.978 | 6.044 | 0.892 | 1.598 | 0.961 | 1.535 | 25.032 | 74.587 | 6.487 | 1.516 | 70.860 |
| rec_fib (N=24) | 2.043 | 1.852 | 0.631 | 1.170 | 0.767 | 1.428 | 21.437 | 73.525 | 3.234 | 1.398 | 13.688 |
| rec_fib (N=26) | 3.792 | 3.696 | 0.831 | 1.574 | 0.983 | 1.858 | 21.351 | 72.143 | 7.418 | 2.151 | 19.945 |
| sieve (N=2000) | 0.797 | 0.618 | 0.541 | 0.973 | 0.624 | 0.959 | 19.405 | 70.147 | 0.983 | 0.874 | 10.493 |
| sieve (N=5000) | 0.781 | 0.836 | 0.464 | 1.054 | 0.699 | 0.971 | 19.773 | 71.058 | 1.227 | 1.070 | 11.223 |
| array_ops (ROUNDS=400) | 2.213 | 2.017 | 0.807 | 1.022 | 0.902 | 1.243 | 23.039 | 76.297 | 2.908 | 1.250 | 24.436 |
| array_ops (ROUNDS=800) | 3.321 | 3.245 | 0.724 | 1.186 | 0.680 | 1.301 | 27.050 | 73.377 | 4.330 | 1.555 | 37.811 |
| matmul (N=32) | 1.208 | 1.047 | 0.609 | 1.271 | 0.692 | 1.191 | 20.257 | 73.036 | 1.763 | 0.990 | 15.562 |
| matmul (N=48) | 1.907 | 1.943 | 0.690 | 1.138 | 1.019 | 1.613 | 22.287 | 76.119 | 3.886 | 1.261 | 25.525 |
| call_overhead (N=250000) | 3.532 | 3.098 | 0.769 | 1.183 | 0.966 | 1.322 | 22.355 | 71.278 | 6.165 | 1.493 | 28.180 |
| call_overhead (N=500000) | 6.153 | 6.093 | 0.956 | 1.489 | 1.240 | 1.556 | 22.928 | 73.328 | 11.805 | 2.218 | 46.995 |
| string_build (N=8000) | 0.984 | 0.722 | 0.518 | 1.027 | 0.666 | 0.984 | 32.153 | 72.987 | 1.768 | 1.022 | 12.706 |
| string_build (N=20000) | 1.120 | 0.927 | 0.471 | 1.011 | 0.809 | 1.016 | 33.588 | 70.816 | 2.714 | 1.067 | 20.709 |
| object_alloc (N=100000) | 1.363 | 1.358 | 1.640 | 2.346 | 1.535 | 2.769 | 24.411 | 72.599 | 10.865 | 1.560 | 26.631 |
| object_alloc (N=200000) | 1.476 | 1.908 | 2.173 | 3.300 | 2.434 | 4.477 | 27.241 | 72.920 | 20.752 | 1.289 | 42.127 |
| gc_pressure (N=150000) | 1.684 | 1.831 | 1.568 | 1.834 | 2.215 | 4.469 | 27.981 | 73.441 | 12.809 | 1.239 | 34.433 |
| gc_pressure (N=300000) | 2.787 | 2.725 | 2.479 | 2.814 | 2.864 | 7.278 | 30.390 | 73.275 | 24.191 | 1.413 | 55.070 |
| insertion_sort (N=512) | 1.378 | 1.477 | 0.527 | 1.277 | 0.777 | 1.119 | 21.313 | 74.857 | 1.881 | 1.233 | 18.245 |
| insertion_sort (N=768) | 2.404 | 2.085 | 0.687 | 1.221 | 0.940 | 1.055 | 22.925 | 75.063 | 3.299 | 1.493 | 27.373 |
| collatz (N=2000) | 1.682 | 1.813 | 0.641 | 1.521 | 0.842 | 1.483 | 23.505 | 73.902 | 5.283 | 1.804 | 21.681 |
| collatz (N=4000) | 3.043 | 2.950 | 0.978 | 1.733 | 1.296 | 1.676 | 24.967 | 74.656 | 9.642 | 2.644 | 36.899 |
| nested_loops (N=400) | 1.649 | 1.727 | 0.687 | 1.408 | 0.855 | 1.246 | 22.392 | 72.850 | 2.537 | 1.087 | 20.864 |
| nested_loops (N=600) | 3.057 | 2.769 | 0.747 | 1.465 | 1.118 | 1.364 | 24.304 | 73.214 | 4.490 | 1.922 | 35.172 |
| slot_pressure (N=50000) | 2.262 | 2.213 | 1.058 | 1.438 | 0.956 | 1.490 | 24.250 | 74.464 | 4.256 | 1.805 | 23.748 |
| slot_pressure (N=100000) | 3.905 | 3.709 | 1.367 | 1.828 | 1.110 | 1.943 | 26.219 | 74.425 | 7.758 | 1.962 | 35.273 |

## Relative end-to-end performance against BlueBird source

Ratios are `BlueBird source end-to-end median / implementation end-to-end median`; values above 1 mean the implementation was faster than running BlueBird from source at the same boundary.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.00x | 1.12x | 1.34x | 0.69x | 0.92x | 0.67x | 0.03x | 0.01x | 0.70x | 0.76x | 0.06x |
| int_arith (N=250000) | 1.00x | 1.11x | 1.92x | 1.28x | 1.63x | 1.30x | 0.11x | 0.03x | 0.62x | 0.81x | 0.05x |
| int_arith (N=500000) | 1.00x | 1.03x | 1.66x | 1.16x | 1.65x | 1.29x | 0.15x | 0.05x | 0.59x | 0.73x | 0.04x |
| float_arith (N=100000) | 1.00x | 1.11x | 1.94x | 1.32x | 1.42x | 1.39x | 0.10x | 0.03x | 0.78x | 1.41x | 0.10x |
| float_arith (N=200000) | 1.00x | 1.07x | 2.05x | 1.34x | 1.73x | 1.55x | 0.14x | 0.05x | 0.87x | 1.61x | 0.09x |
| iter_fib (REPS=10000) | 1.00x | 1.11x | 4.49x | 2.46x | 4.51x | 2.41x | 0.14x | 0.05x | 0.84x | 2.97x | 0.08x |
| iter_fib (REPS=20000) | 1.00x | 0.99x | 6.70x | 3.74x | 6.22x | 3.90x | 0.24x | 0.08x | 0.92x | 3.94x | 0.08x |
| rec_fib (N=24) | 1.00x | 1.10x | 3.24x | 1.75x | 2.66x | 1.43x | 0.10x | 0.03x | 0.63x | 1.46x | 0.15x |
| rec_fib (N=26) | 1.00x | 1.03x | 4.56x | 2.41x | 3.86x | 2.04x | 0.18x | 0.05x | 0.51x | 1.76x | 0.19x |
| sieve (N=2000) | 1.00x | 1.29x | 1.47x | 0.82x | 1.28x | 0.83x | 0.04x | 0.01x | 0.81x | 0.91x | 0.08x |
| sieve (N=5000) | 1.00x | 0.93x | 1.68x | 0.74x | 1.12x | 0.80x | 0.04x | 0.01x | 0.64x | 0.73x | 0.07x |
| array_ops (ROUNDS=400) | 1.00x | 1.10x | 2.74x | 2.17x | 2.45x | 1.78x | 0.10x | 0.03x | 0.76x | 1.77x | 0.09x |
| array_ops (ROUNDS=800) | 1.00x | 1.02x | 4.59x | 2.80x | 4.89x | 2.55x | 0.12x | 0.05x | 0.77x | 2.14x | 0.09x |
| matmul (N=32) | 1.00x | 1.15x | 1.98x | 0.95x | 1.75x | 1.01x | 0.06x | 0.02x | 0.69x | 1.22x | 0.08x |
| matmul (N=48) | 1.00x | 0.98x | 2.76x | 1.68x | 1.87x | 1.18x | 0.09x | 0.03x | 0.49x | 1.51x | 0.07x |
| call_overhead (N=250000) | 1.00x | 1.14x | 4.59x | 2.98x | 3.66x | 2.67x | 0.16x | 0.05x | 0.57x | 2.37x | 0.13x |
| call_overhead (N=500000) | 1.00x | 1.01x | 6.44x | 4.13x | 4.96x | 3.95x | 0.27x | 0.08x | 0.52x | 2.77x | 0.13x |
| string_build (N=8000) | 1.00x | 1.36x | 1.90x | 0.96x | 1.48x | 1.00x | 0.03x | 0.01x | 0.56x | 0.96x | 0.08x |
| string_build (N=20000) | 1.00x | 1.21x | 2.38x | 1.11x | 1.38x | 1.10x | 0.03x | 0.02x | 0.41x | 1.05x | 0.05x |
| object_alloc (N=100000) | 1.00x | 1.00x | 0.83x | 0.58x | 0.89x | 0.49x | 0.06x | 0.02x | 0.13x | 0.87x | 0.05x |
| object_alloc (N=200000) | 1.00x | 0.77x | 0.68x | 0.45x | 0.61x | 0.33x | 0.05x | 0.02x | 0.07x | 1.15x | 0.04x |
| gc_pressure (N=150000) | 1.00x | 0.92x | 1.07x | 0.92x | 0.76x | 0.38x | 0.06x | 0.02x | 0.13x | 1.36x | 0.05x |
| gc_pressure (N=300000) | 1.00x | 1.02x | 1.12x | 0.99x | 0.97x | 0.38x | 0.09x | 0.04x | 0.12x | 1.97x | 0.05x |
| insertion_sort (N=512) | 1.00x | 0.93x | 2.62x | 1.08x | 1.77x | 1.23x | 0.06x | 0.02x | 0.73x | 1.12x | 0.08x |
| insertion_sort (N=768) | 1.00x | 1.15x | 3.50x | 1.97x | 2.56x | 2.28x | 0.10x | 0.03x | 0.73x | 1.61x | 0.09x |
| collatz (N=2000) | 1.00x | 0.93x | 2.62x | 1.11x | 2.00x | 1.13x | 0.07x | 0.02x | 0.32x | 0.93x | 0.08x |
| collatz (N=4000) | 1.00x | 1.03x | 3.11x | 1.76x | 2.35x | 1.82x | 0.12x | 0.04x | 0.32x | 1.15x | 0.08x |
| nested_loops (N=400) | 1.00x | 0.96x | 2.40x | 1.17x | 1.93x | 1.32x | 0.07x | 0.02x | 0.65x | 1.52x | 0.08x |
| nested_loops (N=600) | 1.00x | 1.10x | 4.09x | 2.09x | 2.73x | 2.24x | 0.13x | 0.04x | 0.68x | 1.59x | 0.09x |
| slot_pressure (N=50000) | 1.00x | 1.02x | 2.14x | 1.57x | 2.37x | 1.52x | 0.09x | 0.03x | 0.53x | 1.25x | 0.10x |
| slot_pressure (N=100000) | 1.00x | 1.05x | 2.86x | 2.14x | 3.52x | 2.01x | 0.15x | 0.05x | 0.50x | 1.99x | 0.11x |

## Steady-state workload time (direct in-process measurement)

Milliseconds per workload invocation after in-process warm-up, amortized across the recorded batch. Lower is faster. Warm-up and measured batches run in the same process; raw batch totals are preserved in JSON/CSV. `—` means not directly measurable (BlueBird source/BBVM) or not available/skipped/failed.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 0.808 | 0.745 | 0.722 | 0.787 | 0.658 | 3.890 | 2.823 | 1.929 | 35.024 |
| int_arith (N=500000) | — | — | 1.518 | 1.507 | 1.371 | 1.532 | 1.386 | 7.171 | 5.521 | 3.705 | 74.832 |
| float_arith (N=100000) | — | — | 0.456 | 0.455 | 0.455 | 0.456 | 0.460 | 0.506 | 1.448 | 0.457 | 15.570 |
| float_arith (N=200000) | — | — | 0.918 | 0.913 | 0.911 | 0.918 | 0.912 | 1.013 | 2.907 | 0.912 | 24.852 |
| iter_fib (REPS=10000) | — | — | 0.118 | 0.115 | 0.020 | 0.121 | 0.030 | 0.241 | 2.536 | 0.156 | 29.559 |
| iter_fib (REPS=20000) | — | — | 0.241 | 0.233 | 0.040 | 0.246 | 0.060 | 0.487 | 5.030 | 0.308 | 53.220 |
| rec_fib (N=24) | — | — | 0.094 | 0.098 | 0.096 | 0.194 | 0.174 | 0.622 | 2.339 | 1.045 | 3.600 |
| rec_fib (N=26) | — | — | 0.245 | 0.261 | 0.248 | 0.505 | 0.425 | 1.585 | 5.856 | 2.658 | 9.007 |
| sieve (N=2000) | — | — | 0.001 | 0.001 | 0.001 | 0.002 | 0.003 | 0.008 | 0.053 | 0.008 | 0.320 |
| sieve (N=5000) | — | — | 0.003 | 0.003 | 0.004 | 0.006 | 0.007 | 0.022 | 0.140 | 0.022 | 0.873 |
| array_ops (ROUNDS=400) | — | — | 0.028 | 0.038 | 0.027 | 0.071 | 0.073 | 0.195 | 1.580 | 0.151 | 12.274 |
| array_ops (ROUNDS=800) | — | — | 0.055 | 0.075 | 0.052 | 0.142 | 0.130 | 0.385 | 3.179 | 0.296 | 29.571 |
| matmul (N=32) | — | — | 0.014 | 0.015 | 0.031 | 0.034 | 0.038 | 0.078 | 0.796 | 0.077 | 4.300 |
| matmul (N=48) | — | — | 0.041 | 0.041 | 0.080 | 0.104 | 0.093 | 0.223 | 2.520 | 0.234 | 13.525 |
| call_overhead (N=250000) | — | — | 0.161 | 0.159 | 0.157 | 0.210 | 0.151 | 0.216 | 5.348 | 0.462 | 17.750 |
| call_overhead (N=500000) | — | — | 0.317 | 0.323 | 0.327 | 0.417 | 0.303 | 0.435 | 10.198 | 0.893 | 35.504 |
| string_build (N=8000) | — | — | 0.005 | 0.026 | 0.008 | 0.011 | 0.025 | 0.068 | 0.567 | 0.042 | 2.376 |
| string_build (N=20000) | — | — | 0.011 | 0.062 | 0.020 | 0.028 | 0.050 | 0.169 | 1.450 | 0.168 | 10.062 |
| object_alloc (N=100000) | — | — | 0.759 | 0.873 | 0.713 | 1.448 | 0.665 | 0.092 | 9.826 | 0.088 | 15.778 |
| object_alloc (N=200000) | — | — | 1.509 | 1.762 | 1.475 | 2.865 | 1.302 | 0.189 | 19.904 | 0.174 | 30.514 |
| gc_pressure (N=150000) | — | — | 0.816 | 0.785 | 1.172 | 2.418 | 1.088 | 0.165 | 11.845 | 0.139 | 21.276 |
| gc_pressure (N=300000) | — | — | 1.645 | 1.609 | 2.314 | 4.878 | 2.166 | 0.348 | 23.346 | 0.273 | 43.731 |
| insertion_sort (N=512) | — | — | 0.022 | 0.022 | 0.028 | 0.022 | 0.050 | 0.058 | 0.970 | 0.121 | 6.579 |
| insertion_sort (N=768) | — | — | 0.043 | 0.043 | 0.058 | 0.044 | 0.030 | 0.120 | 2.118 | 0.273 | 15.154 |
| collatz (N=2000) | — | — | 0.131 | 0.136 | 0.127 | 0.175 | 0.210 | 0.277 | 3.673 | 0.512 | 11.672 |
| collatz (N=4000) | — | — | 0.339 | 0.323 | 0.288 | 0.405 | 0.477 | 0.684 | 8.430 | 1.235 | 25.048 |
| nested_loops (N=400) | — | — | 0.113 | 0.112 | 0.105 | 0.128 | 0.125 | 0.187 | 1.392 | 0.164 | 10.243 |
| nested_loops (N=600) | — | — | 0.255 | 0.255 | 0.232 | 0.299 | 0.280 | 0.417 | 3.139 | 0.345 | 22.529 |
| slot_pressure (N=50000) | — | — | 0.286 | 0.262 | 0.187 | 0.291 | 0.272 | 0.374 | 2.997 | 0.436 | 11.997 |
| slot_pressure (N=100000) | — | — | 0.602 | 0.531 | 0.388 | 0.602 | 0.536 | 0.721 | 5.763 | 0.921 | 24.975 |

## Relative steady-state performance against CPython

Lua and LuaJIT measure process CPU time and are excluded from wall-clock ratios.

`CPython steady median / implementation steady median`; values above 1 mean faster than CPython's direct in-process measurement. Only successful, directly measured steady-state cells are shown.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | — | — | — | — | — | — | — | — | — | — | — |
| int_arith (N=250000) | — | — | 43.36x | 47.00x | 48.54x | 44.52x | 53.23x | 9.00x | — | — | 1.00x |
| int_arith (N=500000) | — | — | 49.29x | 49.67x | 54.60x | 48.85x | 53.98x | 10.44x | — | — | 1.00x |
| float_arith (N=100000) | — | — | 34.17x | 34.25x | 34.21x | 34.11x | 33.85x | 30.77x | — | — | 1.00x |
| float_arith (N=200000) | — | — | 27.08x | 27.22x | 27.29x | 27.07x | 27.26x | 24.53x | — | — | 1.00x |
| iter_fib (REPS=10000) | — | — | 250.26x | 256.99x | 1500.67x | 243.51x | 973.53x | 122.55x | — | — | 1.00x |
| iter_fib (REPS=20000) | — | — | 221.13x | 228.70x | 1329.21x | 216.68x | 889.47x | 109.32x | — | — | 1.00x |
| rec_fib (N=24) | — | — | 38.29x | 36.58x | 37.49x | 18.56x | 20.65x | 5.79x | — | — | 1.00x |
| rec_fib (N=26) | — | — | 36.77x | 34.48x | 36.28x | 17.82x | 21.22x | 5.68x | — | — | 1.00x |
| sieve (N=2000) | — | — | 296.53x | 278.22x | 217.02x | 130.13x | 113.42x | 37.78x | — | — | 1.00x |
| sieve (N=5000) | — | — | 312.77x | 310.98x | 242.90x | 143.78x | 128.11x | 39.10x | — | — | 1.00x |
| array_ops (ROUNDS=400) | — | — | 438.95x | 327.05x | 462.09x | 174.08x | 168.75x | 63.06x | — | — | 1.00x |
| array_ops (ROUNDS=800) | — | — | 532.87x | 394.42x | 568.73x | 207.56x | 227.77x | 76.82x | — | — | 1.00x |
| matmul (N=32) | — | — | 304.43x | 279.69x | 136.86x | 127.34x | 113.02x | 54.95x | — | — | 1.00x |
| matmul (N=48) | — | — | 333.39x | 332.41x | 169.26x | 130.34x | 144.66x | 60.74x | — | — | 1.00x |
| call_overhead (N=250000) | — | — | 110.44x | 111.52x | 113.35x | 84.36x | 117.52x | 82.26x | — | — | 1.00x |
| call_overhead (N=500000) | — | — | 112.14x | 109.81x | 108.55x | 85.18x | 117.29x | 81.54x | — | — | 1.00x |
| string_build (N=8000) | — | — | 523.34x | 91.11x | 297.04x | 214.85x | 93.97x | 35.19x | — | — | 1.00x |
| string_build (N=20000) | — | — | 887.58x | 161.60x | 496.54x | 359.78x | 202.66x | 59.46x | — | — | 1.00x |
| object_alloc (N=100000) | — | — | 20.79x | 18.07x | 22.12x | 10.90x | 23.71x | 172.30x | — | — | 1.00x |
| object_alloc (N=200000) | — | — | 20.22x | 17.32x | 20.69x | 10.65x | 23.44x | 161.49x | — | — | 1.00x |
| gc_pressure (N=150000) | — | — | 26.06x | 27.11x | 18.16x | 8.80x | 19.56x | 128.78x | — | — | 1.00x |
| gc_pressure (N=300000) | — | — | 26.58x | 27.18x | 18.90x | 8.96x | 20.19x | 125.54x | — | — | 1.00x |
| insertion_sort (N=512) | — | — | 301.85x | 303.62x | 238.67x | 302.57x | 132.04x | 113.52x | — | — | 1.00x |
| insertion_sort (N=768) | — | — | 350.57x | 353.92x | 259.24x | 341.79x | 503.70x | 126.18x | — | — | 1.00x |
| collatz (N=2000) | — | — | 89.42x | 85.88x | 91.72x | 66.87x | 55.52x | 42.21x | — | — | 1.00x |
| collatz (N=4000) | — | — | 73.87x | 77.57x | 87.02x | 61.92x | 52.47x | 36.61x | — | — | 1.00x |
| nested_loops (N=400) | — | — | 90.72x | 91.82x | 97.24x | 79.79x | 82.24x | 54.90x | — | — | 1.00x |
| nested_loops (N=600) | — | — | 88.22x | 88.27x | 97.24x | 75.28x | 80.40x | 53.99x | — | — | 1.00x |
| slot_pressure (N=50000) | — | — | 42.01x | 45.77x | 64.06x | 41.29x | 44.12x | 32.05x | — | — | 1.00x |
| slot_pressure (N=100000) | — | — | 41.46x | 47.01x | 64.37x | 41.52x | 46.56x | 34.65x | — | — | 1.00x |

## Peak resident memory

Maximum observed GNU-time `ru_maxrss` in MiB across validated end-to-end memory launches. Includes each runtime's own loading/data structures and (for BlueBird source) compiler memory.

| Workload | BlueBird source | BBVM image | C | C++ | Rust | Go | Java | Node.js | Lua 5.4 | LuaJIT | Python |
|:--|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| startup | 1.94 | 1.70 | 1.45 | 3.61 | 1.97 | 1.78 | 39.97 | 56.31 | 2.70 | 2.58 | 9.42 |
| int_arith (N=250000) | 2.18 | 1.91 | 1.76 | 3.86 | 1.93 | 1.96 | 40.74 | 62.42 | 2.81 | 2.83 | 9.51 |
| int_arith (N=500000) | 2.12 | 1.91 | 1.76 | 3.81 | 1.93 | 1.96 | 40.71 | 62.23 | 2.83 | 2.80 | 9.46 |
| float_arith (N=100000) | 2.18 | 1.91 | 1.76 | 3.93 | 1.95 | 1.98 | 40.00 | 62.52 | 2.90 | 2.79 | 9.84 |
| float_arith (N=200000) | 2.12 | 1.97 | 1.76 | 3.90 | 1.93 | 1.96 | 40.70 | 62.51 | 2.91 | 2.91 | 9.93 |
| iter_fib (REPS=10000) | 2.12 | 1.97 | 1.76 | 3.85 | 1.94 | 1.96 | 40.99 | 62.42 | 2.77 | 2.83 | 9.55 |
| iter_fib (REPS=20000) | 2.12 | 1.91 | 1.76 | 3.93 | 1.94 | 1.96 | 41.00 | 62.41 | 2.82 | 2.83 | 9.39 |
| rec_fib (N=24) | 2.12 | 1.97 | 1.76 | 3.85 | 1.93 | 1.96 | 40.54 | 62.24 | 2.78 | 2.73 | 9.39 |
| rec_fib (N=26) | 2.12 | 1.91 | 1.76 | 3.93 | 1.93 | 1.96 | 40.55 | 62.22 | 2.84 | 2.82 | 9.38 |
| sieve (N=2000) | 2.28 | 1.91 | 1.76 | 3.86 | 1.94 | 1.98 | 40.05 | 56.39 | 2.87 | 2.71 | 9.35 |
| sieve (N=5000) | 2.28 | 1.97 | 1.76 | 3.80 | 1.93 | 1.96 | 40.09 | 56.43 | 2.92 | 2.83 | 9.55 |
| array_ops (ROUNDS=400) | 2.34 | 1.97 | 1.76 | 3.82 | 1.94 | 1.96 | 40.84 | 63.96 | 2.83 | 2.83 | 9.46 |
| array_ops (ROUNDS=800) | 2.28 | 1.97 | 1.76 | 3.80 | 1.93 | 1.96 | 41.71 | 64.02 | 2.76 | 2.72 | 9.50 |
| matmul (N=32) | 2.28 | 1.91 | 1.76 | 3.93 | 1.94 | 1.96 | 40.00 | 62.83 | 2.81 | 2.72 | 9.71 |
| matmul (N=48) | 2.28 | 1.91 | 1.76 | 3.82 | 2.09 | 1.96 | 40.99 | 62.78 | 2.98 | 2.80 | 9.62 |
| call_overhead (N=250000) | 2.12 | 1.91 | 1.76 | 3.81 | 1.89 | 1.98 | 40.54 | 62.32 | 2.82 | 2.79 | 9.54 |
| call_overhead (N=500000) | 2.12 | 1.91 | 1.76 | 3.81 | 1.91 | 1.96 | 40.71 | 62.38 | 2.79 | 2.71 | 9.38 |
| string_build (N=8000) | 2.28 | 1.91 | 1.76 | 3.81 | 1.93 | 1.96 | 41.70 | 62.58 | 2.97 | 2.80 | 9.50 |
| string_build (N=20000) | 2.28 | 1.96 | 1.76 | 4.08 | 2.09 | 1.96 | 41.74 | 62.58 | 3.21 | 2.96 | 9.54 |
| object_alloc (N=100000) | 2.12 | 1.97 | 1.70 | 3.85 | 1.94 | 3.54 | 43.32 | 62.87 | 2.84 | 2.79 | 9.39 |
| object_alloc (N=200000) | 2.22 | 1.97 | 1.76 | 3.81 | 1.95 | 5.09 | 46.96 | 63.51 | 2.77 | 2.65 | 9.41 |
| gc_pressure (N=150000) | 2.12 | 1.91 | 1.76 | 3.81 | 1.91 | 6.03 | 47.77 | 63.78 | 2.87 | 2.66 | 9.42 |
| gc_pressure (N=300000) | 2.12 | 1.91 | 1.76 | 3.81 | 1.95 | 6.81 | 54.66 | 63.77 | 2.83 | 2.83 | 9.48 |
| insertion_sort (N=512) | 2.28 | 1.91 | 1.76 | 3.93 | 1.94 | 1.96 | 40.02 | 62.94 | 2.83 | 2.83 | 9.41 |
| insertion_sort (N=768) | 2.28 | 1.97 | 1.76 | 3.93 | 1.91 | 1.98 | 41.16 | 62.91 | 2.77 | 2.82 | 9.42 |
| collatz (N=2000) | 2.12 | 1.91 | 1.76 | 3.81 | 1.91 | 1.96 | 40.46 | 62.38 | 2.87 | 2.71 | 9.54 |
| collatz (N=4000) | 2.12 | 1.97 | 1.76 | 3.93 | 1.91 | 1.96 | 40.74 | 62.36 | 2.80 | 2.71 | 9.46 |
| nested_loops (N=400) | 2.18 | 1.91 | 1.76 | 3.85 | 1.90 | 1.96 | 39.98 | 62.44 | 2.84 | 2.63 | 9.46 |
| nested_loops (N=600) | 2.18 | 1.97 | 1.76 | 3.93 | 1.95 | 1.96 | 40.71 | 62.43 | 2.84 | 2.82 | 9.34 |
| slot_pressure (N=50000) | 2.28 | 1.91 | 1.76 | 3.80 | 1.93 | 1.96 | 40.00 | 62.81 | 2.80 | 2.83 | 9.50 |
| slot_pressure (N=100000) | 2.28 | 1.91 | 1.76 | 3.93 | 1.93 | 1.96 | 39.98 | 62.78 | 2.83 | 2.83 | 9.62 |

## Compilation time

Milliseconds spent building release artifacts outside the timed workload runs. Script runtimes, Node.js, Lua and LuaJIT have no separate compilation step (`—`). BlueBird source compile time is the separate `bluebird check` front-end/verifier pass; the source run itself also includes compilation.

| Workload | BlueBird check | BBVM build | C | C++ | Rust | Go | Java |
|:--|--:|--:|--:|--:|--:|--:|--:|
| startup | 0.806 | 0.732 | 29.733 | 251.356 | 80.266 | 111.999 | 565.608 |
| int_arith | 1.292 | 1.062 | 49.486 | 273.029 | 164.319 | 103.297 | 633.774 |
| float_arith | 1.724 | 1.452 | 49.893 | 265.969 | 162.167 | 104.879 | 638.983 |
| iter_fib | 1.417 | 0.799 | 49.915 | 264.467 | 165.191 | 111.551 | 631.138 |
| rec_fib | 1.387 | 1.163 | 50.478 | 272.845 | 162.770 | 97.459 | 643.236 |
| sieve | 0.991 | 0.749 | 66.791 | 296.017 | 168.752 | 102.140 | 635.835 |
| array_ops | 0.982 | 0.741 | 60.354 | 309.528 | 187.546 | 109.444 | 669.935 |
| matmul | 1.094 | 0.789 | 61.411 | 310.954 | 179.109 | 109.847 | 635.752 |
| call_overhead | 1.182 | 0.828 | 49.561 | 272.530 | 163.348 | 106.097 | 658.450 |
| string_build | 1.089 | 0.983 | 69.240 | 278.188 | 163.353 | 104.598 | 667.551 |
| object_alloc | 1.452 | 0.977 | 51.621 | 347.929 | 167.455 | 108.411 | 644.450 |
| gc_pressure | 1.457 | 1.140 | 53.361 | 267.841 | 164.989 | 109.421 | 628.467 |
| insertion_sort | 1.329 | 1.124 | 59.309 | 302.370 | 176.986 | 108.131 | 645.347 |
| collatz | 1.084 | 0.874 | 54.200 | 272.686 | 164.658 | 104.842 | 644.687 |
| nested_loops | 1.151 | 0.968 | 49.392 | 263.524 | 163.619 | 101.508 | 638.818 |
| slot_pressure | 1.263 | 0.963 | 56.359 | 268.114 | 166.524 | 106.017 | 656.427 |

## Startup baseline and derived workload time

The `startup` workload prints a fixed token and measures full process/interpreter startup and teardown. Subtracting its median from an end-to-end workload median gives the legacy `estimated_workload_ms` column in CSV; that subtraction is a derived estimate only and is not used as the steady-state metric.

| Implementation | Startup median (ms) |
|:--|--:|
| bluebird | 0.618 |
| bbvm | 0.551 |
| c | 0.463 |
| cpp | 0.900 |
| rust | 0.672 |
| go | 0.928 |
| java | 19.660 |
| node | 70.956 |
| lua | 0.885 |
| luajit | 0.809 |
| python | 10.155 |

## Skipped, unsupported and failed cells

No benchmark end-to-end cell failed during this run.

No steady-state measurement cell failed during this run.

Skipped/unsupported rows are preserved in the JSON and summary CSV with explicit status and reason strings.

## Raw data and status counts

- JSON with raw samples, metadata and statuses: `opt10-compact-linux-x86_64.json`
- Per-launch end-to-end samples CSV: `opt10-compact-linux-x86_64_samples.csv`
- Per-launch peak RSS CSV: `opt10-compact-linux-x86_64_memory.csv`
- Raw steady-state batch samples CSV: `opt10-compact-linux-x86_64_steady_samples.csv`
- Raw warm-up iteration samples CSV: `opt10-compact-linux-x86_64_warmup_samples.csv`
- Summary CSV: `opt10-compact-linux-x86_64_summary.csv`

- End-to-end status counts: `{'ok': 341}`
- Steady-state status counts: `{'not_applicable': 11, 'unsupported': 60, 'ok': 270}`
