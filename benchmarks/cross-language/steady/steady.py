"""Shared in-process steady-state wrapper for CPython benchmarks.

Usage: python3 steady.py workload.py SIZE WARMUP REPS BATCH
"""
import sys
import time

script, size_arg, warmup_arg, reps_arg, batch_arg = sys.argv[1:6]
warmup = int(warmup_arg)
reps = int(reps_arg)
batch = int(batch_arg)
with open(script, encoding="utf-8") as handle:
    source = handle.read()
code = compile(source, script, "exec")

output_box = [""]


def capture_print(*args, sep=" ", end="\n", file=None, flush=False):
    output_box[0] += sep.join(str(arg) for arg in args) + end


def invoke():
    output_box[0] = ""
    sys.argv = [script] if size_arg == "-" else [script, size_arg]
    namespace = {
        "__name__": "__main__",
        "__file__": script,
        "print": capture_print,
    }
    exec(code, namespace)
    return output_box[0]


for _ in range(warmup):
    t0 = time.perf_counter_ns()
    for _ in range(batch):
        result = invoke()
    elapsed = time.perf_counter_ns() - t0
    sys.stderr.write(f"BENCH_WARMUP_NS {elapsed}\n")

for _ in range(reps):
    t0 = time.perf_counter_ns()
    for _ in range(batch):
        result = invoke()
    elapsed = time.perf_counter_ns() - t0
    sys.stderr.write(f"BENCH_REP_NS {elapsed}\n")

sys.stdout.write(result)
