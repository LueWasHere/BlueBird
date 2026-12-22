# BlueBird and CPython on Linux

These programs measure **wall time from process launch through exit**, including
loading, verification or compilation, execution, and captured output. The
[repository overview](../README.md#performance) reports the medians from
[the recorded run](linux-x86_64.json). Short programs spend much of their
time starting the interpreter. This experiment does not isolate VM throughput.

## Reproduce the comparison

Run from the repository root with a normal C17 build and CPython 3.10+.
Use a quiet machine and choose an available logical CPU. The recorded run
used CPU 2. Omit the `taskset -c 2` prefix if affinity is unavailable.

```sh
make clean
make CC=cc CFLAGS="-O2 -g"
taskset -c 2 python3 tools/compare.py --json build/timings.json
```

The [harness](../tools/compare.py) launches four commands per workload.
It runs both Python variants with the interpreter that launched the harness.

| Mode | Command |
|---|---|
| BlueBird source | `build/bluebird benchmarks/NAME.bb` |
| BBVM | `build/bbvm NAME.bbc`, compiled once with `--release --strip` outside the timer |
| CPython | `python3 benchmarks/NAME.py` |
| CPython without site initialization | `python3 -S benchmarks/NAME.py` |

For each program and mode, three unrecorded launches warm file caches.
The next 24 launches use a fresh process each time. The harness shuffles
the four modes with a fixed seed every four rounds, then rotates their
order so each runs first equally often. It uses `perf_counter_ns()`,
captures stdout and stderr through pipes, and checks the exit status and
every output byte. Expected answers are independent of both timed programs.
A mismatch aborts the run. No sample is discarded after warmup.

## Workloads

| Task | BlueBird | Python | Expected result |
|---|---|---|---|
| Hello World | [hello.bb](hello.bb) | [hello.py](hello.py) | `hello, world` |
| Iterative Fibonacci | [fib.bb](fib.bb) | [fib.py](fib.py) | F(47) = 2,971,215,073 |
| FizzBuzz | [fizzbuzz.bb](fizzbuzz.bb) | [fizzbuzz.py](fizzbuzz.py) | All 100 lines, including six multiples of 15 |
| ISBN-13 | [isbn.bb](isbn.bb) | [isbn.py](isbn.py) | Two valid check digits out of four fixed inputs |
| Recursive Fibonacci | [recursive.bb](recursive.bb) | [recursive.py](recursive.py) | F(22) = 17,711 without memoization |
| Sum of squares | [squares.bb](squares.bb) | [squares.py](squares.py) | 333,338,333,350,000 for 1 through 100,000 |
| Euclidean GCD | [gcd.bb](gcd.bb) | [gcd.py](gcd.py) | Sum of gcd(n, 12345) for 1 through 10,000 = 53,010 |
| Trial division | [primes.bb](primes.bb) | [primes.py](primes.py) | 1,229 primes through 10,000 |

Both languages use the same algorithm and inputs. The measured GCD programs
use Euclid's algorithm directly. The harness uses Python's `math.gcd` only
to compute the expected answer before timing. The ISBN inputs are already
13 decimal digits. The task checks their final digit.

## Recorded environment

- Compiler and VM from [a6107f0](https://github.com/LueWasHere/BlueBird/commit/a6107f09b6e5efa8822ac9ce3b7c422fc6e92eac), built with GCC 15.2.0, `-O2 -g -std=c17 -Wall -Wextra -Wpedantic`.
- Ubuntu 26.04.1 LTS, x86-64, Intel Core i7-12700H, logical CPU 2, CPython 3.14.4.
- 768 recorded timings. The JSON contains individual nanosecond samples in run order within each mode. Results vary with processor, system load and Python installation.

For the original ten-launch Fibonacci smoke check, run `sh tools/measure.sh`
after `make`. Its output includes interpreter startup and is useful for
checking the local build.

## Next experiments

- Scale ISBN validation from four records to thousands to find where loop costs dominate startup.
- Run a fixed list of nested arithmetic expressions through a calculator to exercise parsing and function calls.
- Render a small Mandelbrot image and compare the pixel counts to measure floating-point loops.
- After file I/O lands, count words and aggregate CSV records from identical inputs.
