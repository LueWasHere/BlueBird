"""Compare the same benchmark sources on two builds on one runner."""
import os
from pathlib import Path
from statistics import median
from subprocess import run
import sys
from tempfile import TemporaryDirectory
from time import perf_counter

builds = [Path(sys.argv[1]) / "build", Path("build")]
rows = ["| Benchmark | Base ms | PR ms | Change |", "|---|---:|---:|---:|"]


def measure(command, expected):
    start = perf_counter()
    p = run(command, capture_output=True, timeout=15, check=True)
    elapsed = 1000 * (perf_counter() - start)
    if p.stdout != f"{expected}\n".encode() or p.stderr:
        raise AssertionError(p)
    return elapsed


def compare(label, commands, expected):
    samples = [[], []]
    for i in range(9):
        for side in (i % 2, 1 - i % 2):
            elapsed = measure(commands[side], expected)
            if i:  # discard warmup
                samples[side].append(elapsed)
    base, head = map(median, samples)
    delta = head / base - 1
    rows.append(f"| {label} | {base:.2f} | {head:.2f} | {delta:+.1%} |")
    if delta > 0.25:
        print(f"::warning::{label} slowed by {delta:.1%}. Confirm on a second run.")


with TemporaryDirectory() as temp:
    for name, expected in [("gcd", 53010), ("primes", 1229), ("squares", 333338333350000)]:
        src = Path("benchmarks") / (name + ".bb")
        images = [Path(temp) / f"{i}.bbc" for i in range(2)]
        for build, image in zip(builds, images):
            run([build / "bluebird", "build", src, "--release", "--strip", "-o", image],
                check=True, timeout=15)
        compare(name + " source", [[b / "bluebird", src] for b in builds], expected)
        compare(name + " VM", [[b / "bbvm", img] for b, img in zip(builds, images)], expected)

report = "### Median wall time including startup (8 samples)\n\n" + "\n".join(rows)
print(report)
if "GITHUB_STEP_SUMMARY" in os.environ:
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
        print(report, file=summary)
