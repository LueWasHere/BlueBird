#!/bin/sh
set -eu
python3 - <<'PY'
import subprocess
import time

for _ in range(10):
    start = time.perf_counter_ns()
    result = subprocess.check_output(["build/bluebird", "benchmarks/fib.bb"])
    elapsed = time.perf_counter_ns() - start
    if result != b"2971215073\n":
        raise SystemExit("unexpected Fibonacci result")
    print(elapsed, "ns")
PY
