"""Measure matched CLI workloads on Linux. Run after make at the repo root."""
import argparse
import json
import math
import os
from pathlib import Path
import platform
import random
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns


def fizz(n):
    return ("Fizz" * (n % 3 == 0) + "Buzz" * (n % 5 == 0)) or str(n)


ANSWERS = {
    "hello": "hello, world",
    "fib": "2971215073",
    "fizzbuzz": "\n".join(map(fizz, range(1, 101))),
    "isbn": "9780306406157\n9780131103627",
    "recursive": "17711",
    "squares": str(100000 * 100001 * 200001 // 6),
    "gcd": str(sum(math.gcd(n, 12345) for n in range(1, 10001))),
    "primes": "1229",
}
ROOT = Path(__file__).resolve().parents[1]
MODES = ("bluebird", "bbvm", "python", "python-S")
WARMUPS = 3
ROUNDS = 24


def measure(command, expected):
    start = perf_counter_ns()
    result = subprocess.run(command, capture_output=True, cwd=ROOT, check=True)
    elapsed = perf_counter_ns() - start
    if result.stdout != expected or result.stderr:
        raise SystemExit(f"Incorrect result from {command}: {result}")
    return elapsed


def benchmark(name, directory):
    src = f"benchmarks/{name}"
    image = Path(directory) / (name + ".bbc")
    subprocess.run(["build/bluebird", "build", src + ".bb", "--release",
                    "--strip", "-o", image], cwd=ROOT, check=True)
    commands = {
        "bluebird": ["build/bluebird", src + ".bb"],
        "bbvm": ["build/bbvm", image],
        "python": [sys.executable, src + ".py"],
        "python-S": [sys.executable, "-S", src + ".py"],
    }
    expected = (ANSWERS[name] + "\n").encode()
    for _ in range(WARMUPS):
        for command in commands.values():
            measure(command, expected)
    samples = {mode: [] for mode in MODES}
    order = list(MODES)
    rng = random.Random(47)
    for i in range(ROUNDS):
        if i % len(order) == 0:
            rng.shuffle(order)
        for mode in order:
            samples[mode].append(measure(commands[mode], expected))
        order.append(order.pop(0))
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", type=Path, help="write raw nanosecond samples")
    args = parser.parse_args()
    cpu = next((line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
                if line.startswith("model name")), platform.machine())
    results = {
        "cpu": cpu, "affinity": sorted(os.sched_getaffinity(0)),
        "os": platform.freedesktop_os_release()["PRETTY_NAME"],
        "python": platform.python_implementation() + " " + platform.python_version(),
        "warmups": WARMUPS, "rounds": ROUNDS, "samples_ns": {},
    }
    print("Median milliseconds", *MODES, sep="\t")
    with TemporaryDirectory() as directory:
        for name in ANSWERS:
            samples = benchmark(name, directory)
            results["samples_ns"][name] = samples
            print(name, *(f"{median(samples[m]) / 1e6:.3f}" for m in MODES), sep="\t", flush=True)
    if args.json:
        args.json.write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
