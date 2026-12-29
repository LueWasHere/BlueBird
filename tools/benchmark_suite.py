#!/usr/bin/env python3
"""Build, validate, measure, and report BlueBird's cross-language benchmark suite.

Run from the repository root after `make`. The harness deliberately keeps
process startup, compilation and execution measurement boundaries explicit.
See benchmarks/METHODOLOGY.md for the scientific protocol and limitations.
"""
from __future__ import annotations

import argparse
import csv
import json
import os
from pathlib import Path
import platform
import random
import re
import shutil
import signal
import math
import select
from importlib import metadata as packages
import statistics
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from datetime import datetime, timezone
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[1]
SUITE = ROOT / "benchmarks" / "cross-language"
TARGET_LANGUAGES = [
    "bluebird", "bbvm", "c", "cpp", "rust", "go", "java",
    "node", "lua", "luajit", "python",
]
COLUMNS = [
    ("bluebird", "BlueBird source"),
    ("bbvm", "BBVM image"),
    ("c", "C"),
    ("cpp", "C++"),
    ("rust", "Rust"),
    ("go", "Go"),
    ("java", "Java"),
    ("node", "Node.js"),
    ("lua", "Lua 5.4"),
    ("luajit", "LuaJIT"),
    ("python", "Python"),
]
FLAGS = {
    "c": ["-O3", "-std=c17", "-ffp-contract=off", "-Wall", "-Wextra"],
    "cpp": ["-O3", "-std=c++17", "-ffp-contract=off", "-Wall", "-Wextra"],
    "rust": ["-C", "opt-level=3", "-C", "debuginfo=0"],
    "go": ["build", "-trimpath", "-ldflags=-s -w"],
    "java": [],
}
STEADY_DIR = SUITE / "steady"
STEADY_UNSUPPORTED_REASON = (
    "BlueBird/BBVM expose no in-process monotonic clock, argv or environment "
    "access; adding one would change language/VM semantics and is out of scope"
)


# ---------------------------------------------------------------------------
# Independent expected-result references (not imported from benchmark code).
# ---------------------------------------------------------------------------
def ref_int_arith(n):
    x = 12345
    total = 0
    for _ in range(n):
        x = (x * 48271) % 2147483647
        total = (total + x) % 1000000007
    return str(total)


def ref_float_arith(n):
    x = 1.0
    total = 0.0
    for i in range(n):
        x = (x * 1.000001 + 0.5) / 1.000001
        total += x / float(i + 1)
    return str(int(total * 1000.0))


def ref_iter_fib(reps):
    total = 0
    for _ in range(reps):
        a, b = 0, 1
        for _ in range(47):
            a, b = b, a + b
        total = (total + a) % 1000000007
    return str(total)


def ref_rec_fib(n):
    def fib(k):
        return k if k < 2 else fib(k - 1) + fib(k - 2)
    return str(fib(n))


def ref_sieve(n):
    flags = [1] * (n + 1)
    i = 2
    while i * i <= n:
        if flags[i] == 1:
            for j in range(i * i, n + 1, i):
                flags[j] = 0
        i += 1
    return str(sum(flags[2:]))


def ref_array_ops(rounds):
    n = 512
    base = [(i * 7919 + 12345) % 100003 for i in range(n)]
    filtered = [v for v in base if v % 2 == 1]
    rev = base[::-1]
    total = 0
    for _ in range(rounds):
        total = (total + sum(filtered) + sum(rev)) % 1000000007
    return str(total)


def ref_matmul(n):
    a = [(i * 3 + j * 5 + 1) % 17 for i in range(n) for j in range(n)]
    b = [(i * 7 + j * 11 + 2) % 13 for i in range(n) for j in range(n)]
    c = []
    for i in range(n):
        for j in range(n):
            s = 0
            for k in range(n):
                s += a[i * n + k] * b[k * n + j]
            c.append(s)
    total = 0
    for v in c:
        total = (total * 131 + v) % 1000000007
    return str(total)


def ref_call_overhead(n):
    def add(a, b):
        return a + b
    total = 0
    for i in range(n):
        total = add(total, i % 13)
    return str(total)


def ref_string_build(n):
    s = "12" * n
    return f"{len(s)} {sum(int(ch) for ch in s)}"


def ref_object_alloc(n):
    total = 0
    for i in range(n):
        total += i + (i + 1)
    return str(total)


def ref_gc_pressure(n):
    total = 0
    for i in range(n):
        t = [i, i + 1, i + 2, i + 3]
        total += t[0] + t[3]
    return str(total)


def ref_insertion_sort(n):
    xs = [(i * 7919 + 12345) % 100000 for i in range(n)]
    for i in range(1, n):
        key = xs[i]
        j = i
        while j > 0 and xs[j - 1] > key:
            xs[j] = xs[j - 1]
            j -= 1
        xs[j] = key
    total = 0
    for v in xs:
        total = (total * 31 + v) % 1000000007
    return str(total)


def ref_collatz(n):
    best = 0
    for start in range(1, n):
        x = start
        steps = 0
        while x != 1:
            x = x // 2 if x % 2 == 0 else 3 * x + 1
            steps += 1
        if steps > best:
            best = steps
    return str(best)


def ref_nested_loops(n):
    total = 0
    for i in range(n):
        for j in range(n):
            total += (i * j) % 7
    return str(total)


def ref_slot_pressure(n):
    a = 12345
    b, c, d, e, f, g, h = (a + k for k in range(1, 8))
    for _ in range(n):
        a = (a * 3 + b) % 1000003
        b = (b * 5 + c) % 1000003
        c = (c * 7 + d) % 1000003
        d = (d * 11 + e) % 1000003
        e = (e * 13 + f) % 1000003
        f = (f * 17 + g) % 1000003
        g = (g * 19 + h) % 1000003
        h = (h * 23 + a) % 1000003
    return str((a + b + c + d + e + f + g + h) % 1000000007)


REFERENCES = {
    "startup": lambda _size: "ready",
    "int_arith": ref_int_arith,
    "float_arith": ref_float_arith,
    "iter_fib": ref_iter_fib,
    "rec_fib": ref_rec_fib,
    "sieve": ref_sieve,
    "array_ops": ref_array_ops,
    "matmul": ref_matmul,
    "call_overhead": ref_call_overhead,
    "string_build": ref_string_build,
    "object_alloc": ref_object_alloc,
    "gc_pressure": ref_gc_pressure,
    "insertion_sort": ref_insertion_sort,
    "collatz": ref_collatz,
    "nested_loops": ref_nested_loops,
    "slot_pressure": ref_slot_pressure,
}


# ---------------------------------------------------------------------------
# Toolchains and environment probes
# ---------------------------------------------------------------------------
def capture_output(command, timeout=20):
    try:
        result = subprocess.run(command, capture_output=True, text=True,
                                timeout=timeout, cwd=ROOT)
        return result.returncode, result.stdout, result.stderr
    except (OSError, subprocess.TimeoutExpired) as exc:
        return -1, "", str(exc)


def which(name):
    return shutil.which(name)


def first_line(text):
    for line in text.splitlines():
        if line.strip():
            return line.strip()
    return ""


def bluebird_git_info():
    code, commit, _ = capture_output(["git", "rev-parse", "HEAD"])
    if code != 0:
        commit = ""
    code, branch, _ = capture_output(["git", "rev-parse", "--abbrev-ref", "HEAD"])
    if code != 0:
        branch = ""
    code, status, _ = capture_output(["git", "status", "--porcelain"])
    dirty = bool(status.strip()) if code == 0 else None
    return commit.strip(), branch.strip(), dirty


def detect_toolchains():
    info = {}
    bb_bin = ROOT / "build" / "bluebird"
    vm_bin = ROOT / "build" / "bbvm"
    info["bluebird"] = {
        "available": bb_bin.is_file() and os.access(bb_bin, os.X_OK),
        "path": str(bb_bin),
        "reason": None if bb_bin.is_file() else "build/bluebird not found; run make",
    }
    info["bbvm"] = {
        "available": bb_bin.is_file() and vm_bin.is_file()
        and os.access(vm_bin, os.X_OK),
        "path": str(vm_bin),
        "reason": None if vm_bin.is_file() else "build/bbvm not found; run make",
    }
    for lang, cmd in (("c", "gcc"), ("cpp", "g++"), ("rust", "rustc"),
                      ("node", "node"), ("python", "python3")):
        path = which(cmd)
        if lang == "python":
            path = sys.executable
        info[lang] = {"available": bool(path), "path": path,
                      "reason": None if path else f"toolchain not found: {cmd}"}
    # Languages we probe and explicitly report when unavailable.
    go = which("go")
    info["go"] = {"available": bool(go), "path": go,
                  "reason": None if go else "toolchain not found: go"}
    javac = which("javac")
    java = which("java")
    info["java"] = {"available": bool(javac and java),
                    "path": java,
                    "reason": None if (javac and java) else "toolchain not found: javac/java"}
    lua = next((which(c) for c in ("lua5.4", "lua5.3", "lua") if which(c)), None)
    info["lua"] = {"available": bool(lua), "path": lua,
                   "reason": None if lua else "toolchain not found: lua"}
    luajit = which("luajit")
    info["luajit"] = {"available": bool(luajit), "path": luajit,
                      "reason": None if luajit else "toolchain not found: luajit"}
    info["node"]["path"] = which("node")
    info["c"]["path"] = which("gcc")
    info["cpp"]["path"] = which("g++")
    info["rust"]["path"] = which("rustc")

    git_commit, git_branch, git_dirty = bluebird_git_info()
    versions = {
        "bluebird_git_commit": git_commit,
        "bluebird_git_branch": git_branch,
        "bluebird_git_dirty_before_run": git_dirty,
    }
    for lang, cmd in (
        ("c", [info["c"]["path"], "--version"] if info["c"]["path"] else None),
        ("cpp", [info["cpp"]["path"], "--version"] if info["cpp"]["path"] else None),
        ("rust", [info["rust"]["path"], "--version"] if info["rust"]["path"] else None),
        ("node", [info["node"]["path"], "--version"] if info["node"]["path"] else None),
        ("python", [info["python"]["path"], "--version"] if info["python"]["path"] else None),
        ("go", [info["go"]["path"], "version"] if info["go"]["path"] else None),
        ("java", [info["java"]["path"], "-version"] if info["java"]["path"] else None),
        ("lua", [info["lua"]["path"], "-v"] if info["lua"]["path"] else None),
        ("luajit", [info["luajit"]["path"], "-v"] if info["luajit"]["path"] else None),
    ):
        if cmd:
            _, out, err = capture_output(cmd)
            versions[lang] = first_line(out) or first_line(err)
        else:
            versions[lang] = None
    versions["python_runtime"] = platform.python_implementation() + " " + platform.python_version()
    versions["python_executable"] = sys.executable
    if info["java"]["available"]:
        _, out, err = capture_output([which("javac"), "-version"])
        versions["javac"] = first_line(out) or first_line(err)
    return info, versions


def cpu_topology_details():
    """Record per-logical-CPU max frequency and physical core ids when exposed."""
    details = {}
    for cpu_dir in sorted(Path("/sys/devices/system/cpu").glob("cpu[0-9]*"),
                          key=lambda p: int(p.name[3:])):
        cpu = int(cpu_dir.name[3:])
        max_khz = None
        try:
            max_khz = int((cpu_dir / "cpufreq" / "cpuinfo_max_freq").read_text().strip())
        except (OSError, ValueError):
            pass
        core_id = None
        try:
            core_id = int((cpu_dir / "topology" / "core_id").read_text().strip())
        except (OSError, ValueError):
            pass
        details[str(cpu)] = {"max_khz": max_khz, "core_id": core_id}
    maxes = [v["max_khz"] for v in details.values() if v["max_khz"]]
    top = max(maxes) if maxes else None
    for info in details.values():
        if info["max_khz"] is not None and top:
            info["class"] = "performance" if info["max_khz"] >= 0.9 * top else "efficiency"
    return details


def environment_metadata():
    cpu = ""
    try:
        for line in Path("/proc/cpuinfo").read_text().splitlines():
            if line.startswith("model name"):
                cpu = line.split(":", 1)[1].strip()
                break
    except OSError:
        pass
    mem_kb = None
    try:
        for line in Path("/proc/meminfo").read_text().splitlines():
            if line.startswith("MemTotal:"):
                mem_kb = int(line.split()[1])
                break
    except OSError:
        pass
    try:
        os_name = platform.freedesktop_os_release().get("PRETTY_NAME", platform.platform())
    except (OSError, AttributeError):
        os_name = platform.platform()
    affinity = sorted(os.sched_getaffinity(0))
    topology = cpu_topology_details()
    affinity_details = {str(cpu_id): topology.get(str(cpu_id), {}) for cpu_id in affinity}
    return {
        "cpu": cpu or platform.processor() or platform.machine(),
        "ram_total_kb": mem_kb,
        "os": os_name,
        "kernel": platform.release(),
        "machine": platform.machine(),
        "affinity": affinity,
        "affinity_details": affinity_details,
        "cpu_max_mhz": topology.get(str(affinity[0]), {}).get("max_khz") if len(affinity) == 1 else None,
        "cpu_class": topology.get(str(affinity[0]), {}).get("class") if len(affinity) == 1 else None,
        "cpu_topology": topology,
    }


# ---------------------------------------------------------------------------
# Measurement primitive with per-child peak RSS and timeout handling.
# ---------------------------------------------------------------------------
@dataclass
class RunResult:
    exit_code: int | None
    elapsed_ns: int
    maxrss_kb: int | None
    stdout: bytes
    stderr: bytes
    timed_out: bool = False
    error: str | None = None


def visualization_versions():
    versions = {}
    for name in ("matplotlib", "numpy", "plotly"):
        try:
            versions[name] = packages.version(name)
        except packages.PackageNotFoundError:
            versions[name] = None
    return versions


def run_once(command, timeout, expected=None):
    """Run one child process, returning wall nanoseconds and ru_maxrss."""
    out_file = tempfile.TemporaryFile()
    err_file = tempfile.TemporaryFile()
    start = perf_counter_ns()
    try:
        proc = subprocess.Popen(
            [str(part) for part in command], cwd=ROOT,
            stdin=subprocess.DEVNULL, stdout=out_file, stderr=err_file,
            start_new_session=True,
        )
    except OSError as exc:
        out_file.close()
        err_file.close()
        return RunResult(None, perf_counter_ns() - start, None, b"", b"",
                         error=str(exc))
    # Wait for readiness without reaping. Only wait4 consumes the child
    # status, so a timeout cannot interrupt the handoff of resource usage.
    timed_out = False
    try:
        fd = os.pidfd_open(proc.pid)
        try:
            poller = select.poll()
            poller.register(fd, select.POLLIN)
            remaining = max(0, timeout - (perf_counter_ns() - start) / 1e9)
            timed_out = not poller.poll(math.ceil(remaining * 1000))
        finally:
            os.close(fd)
        if timed_out:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        _, status, rusage = os.wait4(proc.pid, 0)
        elapsed = perf_counter_ns() - start
        proc.returncode = os.waitstatus_to_exitcode(status)
        exit_code = None if timed_out else proc.returncode
    except BaseException:
        if proc.returncode is None:
            proc.kill()
            proc.wait()
        raise
    out_file.seek(0)
    err_file.seek(0)
    stdout = out_file.read()
    stderr = err_file.read()
    out_file.close()
    err_file.close()
    maxrss = getattr(rusage, "ru_maxrss", None) if rusage is not None else None
    return RunResult(exit_code, elapsed, maxrss, stdout, stderr, timed_out)


def check_success(result, expected_bytes):
    if result.timed_out:
        return False, "timeout"
    if result.error:
        return False, f"launch error: {result.error}"
    if result.exit_code != 0:
        snippet = result.stderr[:300].decode("utf-8", "replace")
        return False, f"exit status {result.exit_code}: {snippet}"
    if result.stdout != expected_bytes:
        got = result.stdout[:200].decode("utf-8", "replace")
        want = expected_bytes[:200].decode("utf-8", "replace")
        return False, f"output mismatch: got {got!r}, expected {want!r}"
    if result.stderr:
        snippet = result.stderr[:200].decode("utf-8", "replace")
        return False, f"unexpected stderr: {snippet!r}"
    return True, None


def measure_memory(command, timeout, expected_bytes):
    """Measure child peak RSS without inheriting the Python harness's RSS floor.

    GNU time is a tiny wrapper: the grandchild inherits only the wrapper's
    small address space before exec, so wait4's ru_maxrss is meaningful.
    Returns (ok, reason, rss_kb, method).
    """
    time_bin = shutil.which("time") or ("/usr/bin/time" if Path("/usr/bin/time").is_file() else None)
    if time_bin and Path(time_bin).is_file():
        fd, rss_path = tempfile.mkstemp(prefix="bluebird-rss-")
        os.close(fd)
        try:
            wrapped = [time_bin, "-f", "%M", "-o", rss_path, *command]
            result = run_once(wrapped, timeout)
            ok, reason = check_success(result, expected_bytes)
            if not ok:
                return False, reason, None, "gnu_time_maxrss_kb"
            text = Path(rss_path).read_text().strip()
            if not text:
                return False, "GNU time produced no maxrss", None, "gnu_time_maxrss_kb"
            try:
                rss = int(text.splitlines()[-1].strip())
            except ValueError:
                return False, f"unparseable GNU time maxrss: {text!r}", None, "gnu_time_maxrss_kb"
            return True, None, rss, "gnu_time_maxrss_kb"
        finally:
            try:
                os.unlink(rss_path)
            except OSError:
                pass
    result = run_once(command, timeout)
    ok, reason = check_success(result, expected_bytes)
    if not ok:
        return False, reason, None, "direct_wait4_ru_maxrss_parent_floor"
    return True, None, result.maxrss_kb, "direct_wait4_ru_maxrss_parent_floor"


# ---------------------------------------------------------------------------
# Source generation and builds
# ---------------------------------------------------------------------------
def expected_output(workload, size):
    return REFERENCES[workload](size) + "\n"


def make_bluebird_source(workload, size, manifest_entry, directory):
    source = (SUITE / workload / f"{workload}.bb").read_text()
    param = manifest_entry.get("param")
    if param is not None:
        pattern = re.compile(rf"(?m)^{re.escape(param)} = \d+$")
        replaced, count = pattern.subn(f"{param} = {size}", source, count=1)
        if count != 1:
            raise RuntimeError(
                f"BlueBird source for {workload} has no unique '{param}' constant line"
            )
        source = replaced
    path = directory / f"{workload}_{size if size is not None else 'default'}.bb"
    path.write_text(source)
    return path


def timed_compile(command, env=None):
    start = perf_counter_ns()
    proc_env = None
    if env:
        proc_env = dict(os.environ)
        proc_env.update(env)
    result = subprocess.run([str(part) for part in command], cwd=ROOT,
                            capture_output=True, env=proc_env)
    elapsed = perf_counter_ns() - start
    return elapsed, result.returncode, result.stderr.decode("utf-8", "replace")


def build_shared_artifacts(workload, sizes, languages, toolchains, tmp):
    """Build ahead-of-time artifacts once per workload."""
    builds = {}
    if "c" in languages and toolchains["c"]["available"]:
        source = SUITE / workload / f"{workload}.c"
        output = tmp / f"{workload}_c"
        command = [toolchains["c"]["path"], *FLAGS["c"], "-o", output, source]
        compile_ns, code, err = timed_compile(command)
        builds["c"] = ({"status": "ok", "path": output, "compile_ns": compile_ns,
                        "command": [str(x) for x in command]} if code == 0 else
                       {"status": "failed", "reason": f"compile failed: {err[:500]}",
                        "compile_ns": compile_ns, "command": [str(x) for x in command]})
    if "cpp" in languages and toolchains["cpp"]["available"]:
        source = SUITE / workload / f"{workload}.cpp"
        output = tmp / f"{workload}_cpp"
        command = [toolchains["cpp"]["path"], *FLAGS["cpp"], "-o", output, source]
        compile_ns, code, err = timed_compile(command)
        builds["cpp"] = ({"status": "ok", "path": output, "compile_ns": compile_ns,
                          "command": [str(x) for x in command]} if code == 0 else
                         {"status": "failed", "reason": f"compile failed: {err[:500]}",
                          "compile_ns": compile_ns, "command": [str(x) for x in command]})
    if "rust" in languages and toolchains["rust"]["available"]:
        source = SUITE / workload / f"{workload}.rs"
        output = tmp / f"{workload}_rust"
        command = [toolchains["rust"]["path"], *FLAGS["rust"], "-o", output, source]
        compile_ns, code, err = timed_compile(command)
        builds["rust"] = ({"status": "ok", "path": output, "compile_ns": compile_ns,
                           "command": [str(x) for x in command]} if code == 0 else
                          {"status": "failed", "reason": f"compile failed: {err[:500]}",
                           "compile_ns": compile_ns, "command": [str(x) for x in command]})
    if "go" in languages and toolchains["go"]["available"]:
        source = SUITE / workload / f"{workload}.go"
        output = tmp / f"{workload}_go"
        command = [toolchains["go"]["path"], *FLAGS["go"], "-o", output, source]
        compile_ns, code, err = timed_compile(command, env={"CGO_ENABLED": "0"})
        builds["go"] = ({"status": "ok", "path": output, "compile_ns": compile_ns,
                         "command": ["env", "CGO_ENABLED=0", *[str(x) for x in command]]}
                        if code == 0 else
                        {"status": "failed", "reason": f"compile failed: {err[:500]}",
                         "compile_ns": compile_ns,
                         "command": ["env", "CGO_ENABLED=0", *[str(x) for x in command]]})
    if "java" in languages and toolchains["java"]["available"]:
        source = SUITE / workload / f"{workload}.java"
        classdir = tmp / f"{workload}_java"
        classdir.mkdir(parents=True, exist_ok=True)
        command = [which("javac"), "-d", classdir, source]
        compile_ns, code, err = timed_compile(command)
        builds["java"] = ({"status": "ok", "path": classdir, "compile_ns": compile_ns,
                           "command": [str(x) for x in command]} if code == 0 else
                          {"status": "failed", "reason": f"compile failed: {err[:500]}",
                           "compile_ns": compile_ns, "command": [str(x) for x in command]})
    return builds


def command_for_shared(workload, lang, build, size, manifest_entry, toolchains):
    source = SUITE / workload / {
        "c": f"{workload}.c", "cpp": f"{workload}.cpp", "rust": f"{workload}.rs",
        "go": f"{workload}.go", "java": f"{workload}.java",
        "node": f"{workload}.js", "lua": f"{workload}.lua",
        "luajit": f"{workload}.lua", "python": f"{workload}.py",
    }[lang]
    if lang in ("c", "cpp", "rust", "go"):
        cmd = [str(build["path"])]
    elif lang == "java":
        cmd = [toolchains["java"]["path"], "-cp", str(build["path"]), workload]
    elif lang == "node":
        cmd = [toolchains["node"]["path"], str(source)]
    elif lang in ("lua", "luajit"):
        cmd = [toolchains[lang]["path"], str(source)]
    else:
        cmd = [toolchains["python"]["path"], str(source)]
    if manifest_entry.get("param") is not None and size is not None:
        cmd.append(str(size))
    return cmd


def steady_command_for(workload, lang, end_to_end_command, size, manifest_entry,
                       toolchains, warmup, reps, batch):
    """Build a command that runs warm-up and measured workload calls in one process."""
    size_arg = str(size) if manifest_entry.get("param") is not None and size is not None else "-"
    if lang in ("c", "cpp", "rust", "go", "java"):
        return [*end_to_end_command, "--steady", str(warmup), str(reps), str(batch)]
    wrapper = STEADY_DIR / {
        "node": "steady.js", "python": "steady.py", "lua": "steady.lua",
        "luajit": "steady.lua",
    }[lang]
    source = SUITE / workload / {
        "node": f"{workload}.js", "python": f"{workload}.py",
        "lua": f"{workload}.lua", "luajit": f"{workload}.lua",
    }[lang]
    interpreter = {
        "node": toolchains["node"]["path"],
        "python": toolchains["python"]["path"],
        "lua": toolchains["lua"]["path"],
        "luajit": toolchains["luajit"]["path"],
    }[lang]
    return [interpreter, str(wrapper), str(source), size_arg,
            str(warmup), str(reps), str(batch)]


def parse_steady_stderr(stderr_bytes, warmup_count, reps_count):
    """Parse the strict BENCH_* timing protocol from a steady-state run."""
    text = stderr_bytes.decode("utf-8", "replace")
    lines = text.splitlines()
    expected = warmup_count + reps_count
    if len(lines) != expected:
        return False, (f"expected {expected} BENCH lines on stderr, "
                       f"got {len(lines)}: {text[:300]!r}"), [], []
    warmup = []
    reps = []
    for index, line in enumerate(lines):
        prefix = "BENCH_WARMUP_NS " if index < warmup_count else "BENCH_REP_NS "
        if not line.startswith(prefix):
            return False, f"unexpected steady stderr line {index}: {line[:200]!r}", [], []
        value_text = line[len(prefix):].strip()
        try:
            value = int(value_text)
        except ValueError:
            return False, f"non-integer steady timing line: {line[:200]!r}", [], []
        if value < 0:
            return False, f"negative steady timing line: {line[:200]!r}", [], []
        (warmup if index < warmup_count else reps).append(value)
    return True, None, warmup, reps


def check_steady_result(result, expected_bytes, warmup_count, reps_count):
    if result.timed_out:
        return False, "timeout", [], []
    if result.error:
        return False, f"launch error: {result.error}", [], []
    if result.exit_code != 0:
        snippet = result.stderr[:300].decode("utf-8", "replace")
        return False, f"exit status {result.exit_code}: {snippet}", [], []
    if result.stdout != expected_bytes:
        got = result.stdout[:200].decode("utf-8", "replace")
        want = expected_bytes[:200].decode("utf-8", "replace")
        return False, f"output mismatch: got {got!r}, expected {want!r}", [], []
    ok, reason, warmup, reps = parse_steady_stderr(
        result.stderr, warmup_count, reps_count
    )
    return ok, reason, warmup, reps


def summarize_steady(raw_samples_ns, batch, warmup_raw_ns):
    """Normalize batch timings per workload call and summarize measured reps."""
    if not raw_samples_ns or batch < 1:
        return None
    times = [x / batch / 1e6 for x in raw_samples_ns]
    return {
        "n": len(times),
        "batch": batch,
        "unit": "workload invocation (batch-normalized)",
        "median_ms": statistics.median(times),
        "mean_ms": statistics.fmean(times),
        "min_ms": min(times),
        "max_ms": max(times),
        "stdev_ms": statistics.stdev(times) if len(times) > 1 else 0.0,
        "warmup_n": len(warmup_raw_ns),
        "warmup_median_ms": (statistics.median([x / batch / 1e6 for x in warmup_raw_ns])
                             if warmup_raw_ns else None),
    }


# ---------------------------------------------------------------------------
# Statistical summaries and CSV/Markdown export
# ---------------------------------------------------------------------------
def summarize(samples_ns, rss_kb):
    if not samples_ns:
        return None
    times = [x / 1e6 for x in samples_ns]
    rss = [x for x in rss_kb if x is not None]
    return {
        "n": len(times),
        "median_ms": statistics.median(times),
        "mean_ms": statistics.fmean(times),
        "min_ms": min(times),
        "max_ms": max(times),
        "stdev_ms": statistics.stdev(times) if len(times) > 1 else 0.0,
        "rss_peak_kb": max(rss) if rss else None,
        "rss_median_kb": statistics.median(rss) if rss else None,
    }


def fmt(value, digits=6):
    if value is None:
        return ""
    if isinstance(value, float):
        return f"{value:.{digits}f}"
    return str(value)


def result_label(workload, size, manifest):
    if manifest[workload].get("param") is None:
        return workload
    return f"{workload} ({manifest[workload]['param']}={size})"


def generate_summary_rows(results, manifest, languages):
    startup_ms = {}
    for task in results:
        if task["workload"] == "startup":
            for lang, entry in task["implementations"].items():
                if entry.get("status") == "ok" and entry.get("stats"):
                    startup_ms[lang] = entry["stats"]["median_ms"]
    rows = []
    for task in results:
        workload = task["workload"]
        size = task["size"]
        entry_def = manifest[workload]
        baseline = None
        if task["implementations"].get("bluebird", {}).get("status") == "ok":
            stats = task["implementations"]["bluebird"].get("stats")
            if stats:
                baseline = stats["median_ms"]
        cpython_baseline = None
        if task["implementations"].get("python", {}).get("status") == "ok":
            stats = task["implementations"]["python"].get("stats")
            if stats:
                cpython_baseline = stats["median_ms"]
        cpython_steady = None
        py_steady = task["implementations"].get("python", {}).get("steady") or {}
        if (py_steady.get("status") == "ok" and py_steady.get("stats")
                and py_steady["stats"].get("median_ms")):
            cpython_steady = py_steady["stats"]["median_ms"]
        for lang in languages:
            entry = task["implementations"].get(lang, {
                "status": "skipped", "reason": "no implementation",
            })
            status = entry.get("status", "failed")
            stats = entry.get("stats") if status == "ok" else None
            startup = startup_ms.get(lang)
            if stats and workload != "startup" and startup is not None:
                estimated = max(0.0, stats["median_ms"] - startup)
            elif stats and workload == "startup":
                estimated = 0.0
            else:
                estimated = None
            relative = None
            if stats and baseline and stats["median_ms"] > 0:
                relative = baseline / stats["median_ms"]
            rel_cpython = None
            if stats and cpython_baseline and stats["median_ms"] > 0:
                rel_cpython = cpython_baseline / stats["median_ms"]
            param = entry_def.get("param")
            param_value = size if param is not None else None
            per_wall = (param_value / (stats["median_ms"] / 1000.0)
                        if stats and param_value and stats["median_ms"] > 0 else None)
            per_net = (param_value / (estimated / 1000.0)
                       if stats and param_value and estimated and estimated > 0 else None)
            steady = entry.get("steady") or {}
            steady_status = steady.get("status")
            if not steady_status:
                steady_status = ("skipped" if status == "skipped" else
                                 "unsupported" if status == "unsupported" else
                                 "not_run")
            sstats = steady.get("stats") if steady_status == "ok" else None
            steady_relative_cpython = None
            if (lang not in ("lua", "luajit") and sstats and cpython_steady and sstats.get("median_ms")
                    and sstats["median_ms"] > 0):
                steady_relative_cpython = cpython_steady / sstats["median_ms"]
            steady_per_param = None
            if (sstats and param_value and sstats.get("median_ms")
                    and sstats["median_ms"] > 0):
                steady_per_param = param_value / (sstats["median_ms"] / 1000.0)
            rows.append({
                "workload": workload,
                "size": "" if size is None else size,
                "implementation": lang,
                "status": status,
                "reason": entry.get("reason") or "",
                "rounds": len(entry.get("samples_ns", [])) if stats else 0,
                "wall_median_ms": stats["median_ms"] if stats else None,
                "wall_mean_ms": stats["mean_ms"] if stats else None,
                "wall_min_ms": stats["min_ms"] if stats else None,
                "wall_max_ms": stats["max_ms"] if stats else None,
                "wall_stdev_ms": stats["stdev_ms"] if stats else None,
                "rss_peak_kb": stats["rss_peak_kb"] if stats else None,
                "rss_median_kb": stats["rss_median_kb"] if stats else None,
                "startup_median_ms": startup if stats else None,
                "estimated_workload_ms": estimated,
                "relative_to_bluebird_source": relative,
                "relative_to_cpython": rel_cpython,
                "param_per_wall_sec": per_wall,
                "param_per_workload_sec": per_net,
                "compile_ms": (entry["compile_ns"] / 1e6
                               if entry.get("compile_ns") is not None else None),
                "steady_status": steady_status,
                "steady_reason": steady.get("reason") or "",
                "steady_batch": steady.get("batch"),
                "steady_warmup_iterations": steady.get("warmup_iterations"),
                "steady_reps": steady.get("reps"),
                "steady_median_ms": sstats["median_ms"] if sstats else None,
                "steady_mean_ms": sstats["mean_ms"] if sstats else None,
                "steady_min_ms": sstats["min_ms"] if sstats else None,
                "steady_max_ms": sstats["max_ms"] if sstats else None,
                "steady_stdev_ms": sstats["stdev_ms"] if sstats else None,
                "steady_relative_to_cpython": steady_relative_cpython,
                "steady_param_per_sec": steady_per_param,
            })
    return rows, startup_ms


SUMMARY_FIELDS = [
    "workload", "size", "implementation", "status", "reason", "rounds",
    "wall_median_ms", "wall_mean_ms", "wall_min_ms", "wall_max_ms",
    "wall_stdev_ms", "rss_peak_kb", "rss_median_kb", "startup_median_ms",
    "estimated_workload_ms", "relative_to_bluebird_source",
    "relative_to_cpython", "param_per_wall_sec", "param_per_workload_sec",
    "compile_ms", "steady_status", "steady_reason", "steady_batch",
    "steady_warmup_iterations", "steady_reps", "steady_median_ms",
    "steady_mean_ms", "steady_min_ms", "steady_max_ms", "steady_stdev_ms",
    "steady_relative_to_cpython", "steady_param_per_sec",
]
NUMERIC_FIELDS = {
    "wall_median_ms", "wall_mean_ms", "wall_min_ms", "wall_max_ms",
    "wall_stdev_ms", "startup_median_ms", "estimated_workload_ms",
    "relative_to_bluebird_source", "relative_to_cpython",
    "param_per_wall_sec", "param_per_workload_sec", "compile_ms",
    "steady_median_ms", "steady_mean_ms", "steady_min_ms", "steady_max_ms",
    "steady_stdev_ms", "steady_relative_to_cpython", "steady_param_per_sec",
}


def write_csvs(prefix, results, summary_rows):
    sample_path = prefix.with_name(prefix.name + "_samples.csv")
    with sample_path.open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["workload", "size", "implementation", "run_index",
                         "time_ns", "status"])
        for task in results:
            for lang, entry in task["implementations"].items():
                if entry.get("status") != "ok":
                    continue
                for i, value in enumerate(entry.get("samples_ns", [])):
                    writer.writerow([
                        task["workload"],
                        "" if task["size"] is None else task["size"],
                        lang, i, value, "ok",
                    ])
    memory_path = prefix.with_name(prefix.name + "_memory.csv")
    with memory_path.open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["workload", "size", "implementation", "run_index",
                         "rss_kb", "method"])
        for task in results:
            for lang, entry in task["implementations"].items():
                if entry.get("status") != "ok":
                    continue
                method = entry.get("memory_method", "")
                for i, value in enumerate(entry.get("rss_kb", [])):
                    writer.writerow([
                        task["workload"],
                        "" if task["size"] is None else task["size"],
                        lang, i, value, method,
                    ])
    steady_path = prefix.with_name(prefix.name + "_steady_samples.csv")
    with steady_path.open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["workload", "size", "implementation", "run_index",
                         "batch", "raw_batch_ns", "per_workload_ns"])
        for task in results:
            for lang, entry in task["implementations"].items():
                steady = entry.get("steady") or {}
                if steady.get("status") != "ok":
                    continue
                batch = steady["batch"]
                for i, value in enumerate(steady.get("samples_ns", [])):
                    writer.writerow([
                        task["workload"],
                        "" if task["size"] is None else task["size"],
                        lang, i, batch, value, f"{value / batch:.6f}",
                    ])
    warmup_path = prefix.with_name(prefix.name + "_warmup_samples.csv")
    with warmup_path.open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["workload", "size", "implementation", "iteration",
                         "batch", "raw_batch_ns", "per_workload_ns"])
        for task in results:
            for lang, entry in task["implementations"].items():
                steady = entry.get("steady") or {}
                if steady.get("status") != "ok":
                    continue
                batch = steady["batch"]
                for i, value in enumerate(steady.get("warmup_samples_ns", [])):
                    writer.writerow([
                        task["workload"],
                        "" if task["size"] is None else task["size"],
                        lang, i, batch, value, f"{value / batch:.6f}",
                    ])
    summary_path = prefix.with_name(prefix.name + "_summary.csv")
    with summary_path.open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=SUMMARY_FIELDS)
        writer.writeheader()
        for row in summary_rows:
            out = {}
            for key in SUMMARY_FIELDS:
                value = row.get(key)
                if key in NUMERIC_FIELDS:
                    out[key] = fmt(value, 6)
                elif key in ("rss_peak_kb", "rss_median_kb"):
                    out[key] = fmt(value, 3)
                elif value is None:
                    out[key] = ""
                else:
                    out[key] = value
            writer.writerow(out)
    return sample_path, memory_path, summary_path, steady_path, warmup_path


def md_escape(text):
    return str(text).replace("|", "\\|").replace("\n", " ")


def _table_rows(results, summary_rows, key_fn, metadata, note_fn=None):
    by_key = {}
    for row in summary_rows:
        by_key[(row["workload"], row["size"], row["implementation"])] = row
    lines = []
    lines.append("| Workload | " + " | ".join(label for _, label in COLUMNS) + " |")
    lines.append("|:--|" + "|".join("--:" for _ in COLUMNS) + "|")
    for task in results:
        w, s = task["workload"], task["size"]
        label = result_label(w, s, metadata["manifest"])
        s_key = "" if s is None else s
        cells = []
        for lang, _ in COLUMNS:
            row = by_key.get((w, s_key, lang))
            if not row:
                cells.append("—")
            else:
                cell = key_fn(row)
                cells.append("—" if cell is None else cell)
        lines.append(f"| {label} | " + " | ".join(cells) + " |")
    return lines


def generate_markdown(prefix, results, summary_rows, metadata, startup_ms):
    lines = []
    lines.append("# Cross-language BlueBird benchmark results (expanded)")
    lines.append("")
    lines.append(f"Dataset: `{metadata['dataset_id']}`  ")
    lines.append(f"Generated: {metadata['timestamp_utc']}  ")
    lines.append(f"BlueBird Git commit: `{metadata['versions']['bluebird_git_commit']}` "
                 f"on `{metadata['versions']['bluebird_git_branch']}`")
    lines.append("")
    lines.append("See [METHODOLOGY.md](../METHODOLOGY.md) for the protocol, "
                 "measurement boundaries and known limitations. This expanded "
                 "dataset is methodologically distinct from the preserved "
                 "Phase I dataset in `cross-language-linux-x86_64.*`.")
    lines.append("")
    lines.append("## Environment and configuration")
    lines.append("")
    env = metadata["environment"]
    lines.append(f"- CPU: {env['cpu']}")
    lines.append(f"- CPU affinity: {env['affinity']} (selected CPU class: "
                 f"{env.get('cpu_class')}, max {env.get('cpu_max_mhz')} kHz)")
    lines.append(f"- RAM total: {env['ram_total_kb']} KiB")
    lines.append(f"- OS: {env['os']} ({env['kernel']}, {env['machine']})")
    for key in ("c", "cpp", "rust", "go", "java", "node", "lua", "luajit",
                "python_runtime", "python_executable"):
        value = metadata["versions"].get(key)
        if value:
            lines.append(f"- {key}: {value}")
    build = metadata.get("build", {})
    lines.append(f"- BlueBird build (user reported, unverified): `{build.get('bluebird_cc') or 'unknown'} "
                 f"{build.get('bluebird_cflags') or 'unknown'}`")
    lines.append(f"- Warm-up launches per cell: {metadata['methodology']['warmups']}")
    lines.append(f"- Measured launches per cell: {metadata['methodology']['rounds']}")
    lines.append(f"- Child timeout: {metadata['methodology']['timeout_seconds']} s")
    lines.append(f"- Random seed: {metadata['methodology']['seed']}")
    lines.append(f"- C flags: `{' '.join(FLAGS['c'])}`")
    lines.append(f"- C++ flags: `{' '.join(FLAGS['cpp'])}`")
    lines.append(f"- Rust flags: `{' '.join(FLAGS['rust'])}`")
    lines.append("- Go build: `env CGO_ENABLED=0 go build -trimpath -ldflags=\"-s -w\" -o BIN FILE.go`")
    lines.append("- Java build: `javac -d CLASSES FILE.java`; run with default JVM flags")
    lines.append("- BlueBird BBVM image build: `build/bluebird build FILE.bb --release --strip -o IMAGE.bbc`")
    lines.append("- End-to-end timing boundary: fresh process from launch through exit "
                 "including runtime init/compilation and output capture; ahead-of-time "
                 "compilation measured separately.")
    lines.append("- Steady-state protocol: in-process warm-up and measured repetitions "
                 "with batch-normalized timings; BlueBird source and BBVM cannot expose "
                 "an in-process clock/argv without changing language/VM semantics and are "
                 "reported as unsupported for steady-state only.")
    lines.append("")

    # End-to-end median wall time table
    lines.append("## Median end-to-end wall time")
    lines.append("")
    lines.append("Milliseconds per fresh process, including startup and (for "
                 "BlueBird source) in-process compilation. Lower is faster. "
                 "`—` means skipped, unsupported or failed; see JSON and the "
                 "failure section.")
    lines.append("")

    def wall_cell(row):
        return f"{row['wall_median_ms']:.3f}" if row["status"] == "ok" else None

    lines.extend(_table_rows(results, summary_rows, wall_cell, metadata))
    lines.append("")

    # Relative end-to-end
    lines.append("## Relative end-to-end performance against BlueBird source")
    lines.append("")
    lines.append("Ratios are `BlueBird source end-to-end median / implementation "
                 "end-to-end median`; values above 1 mean the implementation was "
                 "faster than running BlueBird from source at the same boundary.")
    lines.append("")

    def rel_cell(row):
        if (row["status"] == "ok"
                and row["relative_to_bluebird_source"] is not None):
            return f"{row['relative_to_bluebird_source']:.2f}x"
        return None

    lines.extend(_table_rows(results, summary_rows, rel_cell, metadata))
    lines.append("")

    # Steady table
    lines.append("## Steady-state workload time (direct in-process measurement)")
    lines.append("")
    lines.append("Milliseconds per workload invocation after in-process warm-up, "
                 "amortized across the recorded batch. Lower is faster. Warm-up "
                 "and measured batches run in the same process; raw batch totals "
                 "are preserved in JSON/CSV. `—` means not directly measurable "
                 "(BlueBird source/BBVM) or not available/skipped/failed.")
    lines.append("")

    def steady_cell(row):
        if row.get("steady_status") == "ok" and row.get("steady_median_ms") is not None:
            return f"{row['steady_median_ms']:.3f}"
        return None

    lines.extend(_table_rows(results, summary_rows, steady_cell, metadata))
    lines.append("")

    # Steady relative to CPython
    lines.append("## Relative steady-state performance against CPython")
    lines.append("")
    lines.append("Lua and LuaJIT measure process CPU time and are excluded from wall-clock ratios.")
    lines.append("")
    lines.append("`CPython steady median / implementation steady median`; "
                 "values above 1 mean faster than CPython's direct in-process "
                 "measurement. Only successful, directly measured steady-state "
                 "cells are shown.")
    lines.append("")

    def rel_steady_cell(row):
        if (row.get("steady_status") == "ok"
                and row.get("steady_relative_to_cpython") is not None):
            return f"{row['steady_relative_to_cpython']:.2f}x"
        return None

    lines.extend(_table_rows(results, summary_rows, rel_steady_cell, metadata))
    lines.append("")

    # Peak RSS
    lines.append("## Peak resident memory")
    lines.append("")
    lines.append("Maximum observed GNU-time `ru_maxrss` in MiB across validated "
                 "end-to-end memory launches. Includes each runtime's own "
                 "loading/data structures and (for BlueBird source) compiler "
                 "memory.")
    lines.append("")

    def rss_cell(row):
        if row["status"] == "ok" and row["rss_peak_kb"] is not None:
            return f"{row['rss_peak_kb'] / 1024.0:.2f}"
        return None

    lines.extend(_table_rows(results, summary_rows, rss_cell, metadata))
    lines.append("")

    # Compilation
    lines.append("## Compilation time")
    lines.append("")
    lines.append("Milliseconds spent building release artifacts outside the "
                 "timed workload runs. Script runtimes, Node.js, Lua and LuaJIT "
                 "have no separate compilation step (`—`). BlueBird source "
                 "compile time is the separate `bluebird check` front-end/"
                 "verifier pass; the source run itself also includes compilation.")
    lines.append("")
    compile_langs = ["bluebird", "bbvm", "c", "cpp", "rust", "go", "java"]
    compile_labels = {"bluebird": "BlueBird check", "bbvm": "BBVM build",
                      "c": "C", "cpp": "C++", "rust": "Rust", "go": "Go",
                      "java": "Java"}
    lines.append("| Workload | " + " | ".join(compile_labels[x] for x in compile_langs) + " |")
    lines.append("|:--|" + "|".join("--:" for _ in compile_langs) + "|")
    seen = set()
    for row in summary_rows:
        w = row["workload"]
        if w in seen:
            continue
        seen.add(w)
        cells = []
        for lang in compile_langs:
            r = next((x for x in summary_rows
                      if x["workload"] == w and x["implementation"] == lang), None)
            if r and r.get("compile_ms") is not None:
                cells.append(f"{r['compile_ms']:.3f}")
            else:
                cells.append("—")
        lines.append(f"| {w} | " + " | ".join(cells) + " |")
    lines.append("")

    # Startup baseline
    lines.append("## Startup baseline and derived workload time")
    lines.append("")
    lines.append("The `startup` workload prints a fixed token and measures full "
                 "process/interpreter startup and teardown. Subtracting its median "
                 "from an end-to-end workload median gives the legacy "
                 "`estimated_workload_ms` column in CSV; that subtraction is a "
                 "derived estimate only and is not used as the steady-state metric.")
    lines.append("")
    lines.append("| Implementation | Startup median (ms) |")
    lines.append("|:--|--:|")
    for lang, _ in COLUMNS:
        if lang in startup_ms:
            lines.append(f"| {lang} | {startup_ms[lang]:.3f} |")
        else:
            lines.append(f"| {lang} | — |")
    lines.append("")

    # Skipped / failures
    lines.append("## Skipped, unsupported and failed cells")
    lines.append("")
    skipped_toolchains = []
    for lang, info in metadata["toolchains"].items():
        if lang in TARGET_LANGUAGES and not info["available"]:
            skipped_toolchains.append(f"- `{lang}`: {info['reason'] or 'not available'}")
    if skipped_toolchains:
        lines.append("### Unavailable target toolchains")
        lines.append("")
        lines.extend(skipped_toolchains)
        lines.append("")
    failed = [row for row in summary_rows if row["status"] == "failed"]
    if failed:
        lines.append("### Failed end-to-end cells")
        lines.append("")
        lines.append("| Workload | Size | Implementation | Reason |")
        lines.append("|:--|--:|:--|:--|")
        for row in failed:
            lines.append(f"| {row['workload']} | {row['size']} | "
                         f"{row['implementation']} | {md_escape(row['reason'])} |")
        lines.append("")
    else:
        lines.append("No benchmark end-to-end cell failed during this run.")
        lines.append("")
    steady_failed = [row for row in summary_rows
                     if row.get("steady_status") == "failed"]
    if steady_failed:
        lines.append("### Failed steady-state cells")
        lines.append("")
        lines.append("| Workload | Size | Implementation | Reason |")
        lines.append("|:--|--:|:--|:--|")
        for row in steady_failed:
            lines.append(f"| {row['workload']} | {row['size']} | "
                         f"{row['implementation']} | {md_escape(row['steady_reason'])} |")
        lines.append("")
    else:
        lines.append("No steady-state measurement cell failed during this run.")
        lines.append("")
    lines.append("Skipped/unsupported rows are preserved in the JSON and summary "
                 "CSV with explicit status and reason strings.")
    lines.append("")

    lines.append("## Raw data and status counts")
    lines.append("")
    lines.append(f"- JSON with raw samples, metadata and statuses: `{prefix.with_suffix('.json').name}`")
    lines.append(f"- Per-launch end-to-end samples CSV: `{prefix.name}_samples.csv`")
    lines.append(f"- Per-launch peak RSS CSV: `{prefix.name}_memory.csv`")
    lines.append(f"- Raw steady-state batch samples CSV: `{prefix.name}_steady_samples.csv`")
    lines.append(f"- Raw warm-up iteration samples CSV: `{prefix.name}_warmup_samples.csv`")
    lines.append(f"- Summary CSV: `{prefix.name}_summary.csv`")
    lines.append("")
    counts = metadata.get("counts", {})
    lines.append(f"- End-to-end status counts: `{counts.get('end_to_end', {})}`")
    lines.append(f"- Steady-state status counts: `{counts.get('steady', {})}`")
    lines.append("")
    path = prefix.with_suffix(".md")
    path.write_text("\n".join(lines))
    return path


# ---------------------------------------------------------------------------
# Main orchestration
# ---------------------------------------------------------------------------
def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workloads", default="all",
                        help="comma-separated workload names, or all")
    parser.add_argument("--languages", default="all",
                        help="comma-separated target languages, or all")
    parser.add_argument("--size", action="append", default=[],
                        metavar="WORKLOAD=SIZE",
                        help="override workload size(s); may be repeated")
    parser.add_argument("--rounds", type=int, default=21,
                        help="measured fresh-process launches per cell (default 21)")
    parser.add_argument("--warmups", type=int, default=2,
                        help="unmeasured end-to-end warm-up launches per cell (default 2)")
    parser.add_argument("--timeout", type=float, default=120.0,
                        help="per-process timeout in seconds (default 120)")
    parser.add_argument("--memory-runs", type=int, default=3,
                        help="separate GNU-time-wrapped runs per cell for peak RSS (default 3)")
    parser.add_argument("--seed", type=int, default=47,
                        help="fixed randomization seed (default 47)")
    parser.add_argument("--cpu", type=int, default=None,
                        help="optional logical CPU affinity for the harness and children")
    parser.add_argument("--steady-warmups", type=int, default=6,
                        help="in-process timed warm-up iterations per steady cell (default 6)")
    parser.add_argument("--steady-reps", type=int, default=21,
                        help="in-process measured repetitions per steady cell (default 9)")
    parser.add_argument("--steady-target-ms", type=float, default=30.0,
                        help="target amortized duration per steady batch in ms (default 30)")
    parser.add_argument("--steady-batch-cap", type=int, default=100000,
                        help="maximum workload calls per steady batch (default 100000)")
    parser.add_argument("--skip-steady", action="store_true",
                        help="skip direct steady-state measurements")
    parser.add_argument("--bluebird-cc", default=None,
                        help="user-reported BlueBird compiler (unverified)")
    parser.add_argument("--bluebird-cflags", default=None,
                        help="user-reported BlueBird flags (unverified)")
    parser.add_argument("--output-prefix", type=Path,
                        default=ROOT / "build" / "benchmarks" /
                        "cross-language-expanded-linux-x86_64",
                        help="output path prefix for JSON/CSV/Markdown")
    parser.add_argument("--list", action="store_true",
                        help="list workloads/toolchains and exit")
    args = parser.parse_args()

    manifest_data = json.loads((SUITE / "manifest.json").read_text())
    manifest = manifest_data["workloads"]

    if args.languages == "all":
        languages = list(TARGET_LANGUAGES)
    else:
        languages = [x.strip() for x in args.languages.split(",") if x.strip()]
        unknown = [x for x in languages if x not in TARGET_LANGUAGES]
        if unknown:
            parser.error(f"unknown language(s): {', '.join(unknown)}")
    if args.workloads == "all":
        workloads = list(manifest.keys())
    else:
        workloads = [x.strip() for x in args.workloads.split(",") if x.strip()]
        unknown = [x for x in workloads if x not in manifest]
        if unknown:
            parser.error(f"unknown workload(s): {', '.join(unknown)}")

    size_overrides = {}
    for item in args.size:
        if "=" not in item:
            parser.error("--size expects WORKLOAD=SIZE")
        w, value = item.split("=", 1)
        if w not in manifest:
            parser.error(f"unknown workload in --size: {w}")
        try:
            size_overrides[w] = int(value)
        except ValueError:
            parser.error(f"invalid size for {w}: {value}")
    if args.rounds < 1:
        parser.error("--rounds must be at least 1")
    if args.warmups < 0:
        parser.error("--warmups must be non-negative")
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    if args.memory_runs < 0:
        parser.error("--memory-runs must be non-negative")
    if args.steady_warmups < 0:
        parser.error("--steady-warmups must be non-negative")
    if args.steady_reps < 1:
        parser.error("--steady-reps must be at least 1")
    if args.steady_target_ms <= 0:
        parser.error("--steady-target-ms must be positive")
    if args.steady_batch_cap < 1:
        parser.error("--steady-batch-cap must be at least 1")

    if args.cpu is not None:
        try:
            os.sched_setaffinity(0, {args.cpu})
        except (OSError, AttributeError) as exc:
            parser.error(f"cannot set CPU affinity to {args.cpu}: {exc}")

    toolchains, versions = detect_toolchains()
    environment = environment_metadata()
    if args.list:
        print("Workloads:")
        for name, entry in manifest.items():
            print(f"  {name}: sizes={entry['sizes']} param={entry.get('param')} "
                  f"({entry['description']})")
        print("Toolchains:")
        for lang in TARGET_LANGUAGES:
            info = toolchains[lang]
            print(f"  {lang}: {'available' if info['available'] else 'MISSING'} "
                  f"{info.get('path') or ''} {info.get('reason') or ''}".rstrip())
        print("Steady-state mode: in-process for c/cpp/rust/go/java/node/lua/luajit/python; "
              "not directly measurable for bluebird/bbvm.")
        return 0

    if args.output_prefix.suffix == ".json":
        prefix = args.output_prefix.with_suffix("")
    else:
        prefix = args.output_prefix
    _, _, dirty = bluebird_git_info()
    if dirty is not False and ROOT.resolve() in prefix.resolve().parents:
        parser.error("in-tree results require a clean Git checkout; use an external output prefix for experiments")
    prefix.parent.mkdir(parents=True, exist_ok=True)
    json_path = prefix.with_suffix(".json")

    missing_reason = {}
    for lang in languages:
        info = toolchains[lang]
        if not info["available"]:
            missing_reason[lang] = info["reason"] or "toolchain unavailable"

    results = []
    rng = random.Random(args.seed)
    timestamp = datetime.now(timezone.utc).isoformat()
    print(f"BlueBird cross-language benchmark suite (expanded): "
          f"{len(workloads)} workload(s), {args.rounds} rounds + {args.warmups} "
          f"warmups, steady={not args.skip_steady}, seed={args.seed}")
    for lang in languages:
        if lang in missing_reason:
            print(f"  {lang}: skipped ({missing_reason[lang]})")
    print(f"  environment: {environment['cpu']} | affinity {environment['affinity']} "
          f"({environment.get('cpu_class')}, {environment.get('cpu_max_mhz')} kHz) | "
          f"{environment['os']}")

    with tempfile.TemporaryDirectory(prefix="bluebird-benchmark-") as tmp_name:
        tmp = Path(tmp_name)
        for workload in workloads:
            entry_def = manifest[workload]
            if workload in size_overrides:
                sizes = [size_overrides[workload]]
                if entry_def.get("param") is None:
                    sizes = [None]
            else:
                sizes = list(entry_def["sizes"])
            shared_builds = build_shared_artifacts(
                workload, sizes, languages, toolchains, tmp
            )
            for size in sizes:
                expected = expected_output(workload, size).encode()
                task = {"workload": workload, "size": size, "implementations": {}}

                def record_skip(lang, reason, status="skipped"):
                    task["implementations"][lang] = {
                        "status": status, "reason": reason,
                        "compile_ns": None, "compile_command": None,
                        "command": None, "samples_ns": [], "rss_kb": [],
                        "stats": None, "steady": None,
                    }

                for lang in languages:
                    if lang in missing_reason:
                        record_skip(lang, missing_reason[lang])
                        continue
                    if lang in ("bluebird", "bbvm"):
                        try:
                            bb_source = make_bluebird_source(workload, size, entry_def, tmp)
                        except Exception as exc:  # noqa: BLE001
                            task["implementations"][lang] = {
                                "status": "failed",
                                "reason": f"source generation failed: {exc}",
                                "compile_ns": None, "compile_command": None,
                                "command": None, "samples_ns": [], "rss_kb": [],
                                "stats": None, "steady": None,
                            }
                            continue
                        if lang == "bluebird":
                            check_cmd = [toolchains["bluebird"]["path"], "check", bb_source]
                            compile_ns, code, err = timed_compile(check_cmd)
                            if code != 0:
                                task["implementations"][lang] = {
                                    "status": "failed",
                                    "reason": f"BlueBird check failed: {err[:500]}",
                                    "compile_ns": compile_ns, "compile_command": None,
                                    "command": None, "samples_ns": [], "rss_kb": [],
                                    "stats": None, "steady": None,
                                }
                                continue
                            command = [toolchains["bluebird"]["path"], bb_source]
                            compile_command = [str(x) for x in check_cmd]
                        else:
                            image = tmp / f"{workload}_{size}_{lang}.bbc"
                            build_cmd = [toolchains["bluebird"]["path"], "build",
                                         bb_source, "--release", "--strip",
                                         "-o", image]
                            compile_ns, code, err = timed_compile(build_cmd)
                            if code != 0:
                                task["implementations"][lang] = {
                                    "status": "failed",
                                    "reason": f"BlueBird image build failed: {err[:500]}",
                                    "compile_ns": compile_ns, "compile_command": None,
                                    "command": None, "samples_ns": [], "rss_kb": [],
                                    "stats": None, "steady": None,
                                }
                                continue
                            command = [toolchains["bbvm"]["path"], image]
                            compile_command = [str(x) for x in build_cmd]
                        task["implementations"][lang] = {
                            "status": "pending", "reason": None,
                            "compile_ns": compile_ns,
                            "compile_command": compile_command,
                            "command": [str(x) for x in command],
                            "samples_ns": [], "rss_kb": [], "stats": None,
                            "steady": None,
                        }
                    else:
                        ext = {
                            "c": "c", "cpp": "cpp", "rust": "rs", "go": "go",
                            "java": "java", "node": "js", "lua": "lua",
                            "luajit": "lua", "python": "py",
                        }[lang]
                        src = SUITE / workload / f"{workload}.{ext}"
                        if not src.exists():
                            record_skip(lang, f"source file not found: "
                                        f"{src.relative_to(ROOT)}", status="unsupported")
                            continue
                        if lang in ("c", "cpp", "rust", "go", "java"):
                            build = shared_builds.get(lang)
                            if not build or build["status"] != "ok":
                                reason = (build or {}).get("reason", "not built")
                                task["implementations"][lang] = {
                                    "status": "failed", "reason": reason,
                                    "compile_ns": (build or {}).get("compile_ns"),
                                    "compile_command": (build or {}).get("command"),
                                    "command": None, "samples_ns": [],
                                    "rss_kb": [], "stats": None, "steady": None,
                                }
                                continue
                            command = command_for_shared(workload, lang, build, size,
                                                         entry_def, toolchains)
                            compile_ns = build["compile_ns"]
                            compile_command = build["command"]
                        else:
                            command = command_for_shared(workload, lang,
                                                         {"path": None}, size,
                                                         entry_def, toolchains)
                            compile_ns = None
                            compile_command = None
                        task["implementations"][lang] = {
                            "status": "pending", "reason": None,
                            "compile_ns": compile_ns,
                            "compile_command": compile_command,
                            "command": [str(x) for x in command],
                            "samples_ns": [], "rss_kb": [], "stats": None,
                            "steady": None,
                        }

                # Correctness check, warmups, then randomized measured rounds.
                active = []
                for lang, item in task["implementations"].items():
                    if item["status"] in ("skipped", "unsupported", "failed"):
                        continue
                    result = run_once(item["command"], args.timeout)
                    ok, reason = check_success(result, expected)
                    if not ok:
                        item["status"] = "failed"
                        item["reason"] = f"correctness check failed: {reason}"
                        continue
                    item["correctness_ok"] = True
                    item["status"] = "ok"
                    active.append(lang)
                for _ in range(args.warmups):
                    for lang in list(active):
                        item = task["implementations"][lang]
                        result = run_once(item["command"], args.timeout)
                        ok, reason = check_success(result, expected)
                        if not ok:
                            item["status"] = "failed"
                            item["reason"] = f"warm-up failed: {reason}"
                            active.remove(lang)
                for lang in list(active):
                    item = task["implementations"][lang]
                    for memory_index in range(args.memory_runs):
                        ok, reason, rss, method = measure_memory(
                            item["command"], args.timeout, expected
                        )
                        if not ok:
                            item["status"] = "failed"
                            item["reason"] = (f"memory run {memory_index} failed: "
                                              f"{reason}")
                            active.remove(lang)
                            break
                        item["rss_kb"].append(rss)
                        item["memory_method"] = method
                for round_index in range(args.rounds):
                    order = list(active)
                    rng.shuffle(order)
                    for lang in order:
                        item = task["implementations"][lang]
                        result = run_once(item["command"], args.timeout)
                        ok, reason = check_success(result, expected)
                        if not ok:
                            item["status"] = "failed"
                            item["reason"] = (f"measured run {round_index} failed: "
                                              f"{reason}")
                            active.remove(lang)
                            continue
                        item["samples_ns"].append(result.elapsed_ns)
                for lang in active:
                    item = task["implementations"][lang]
                    if item["status"] == "ok":
                        item["stats"] = summarize(item["samples_ns"], item["rss_kb"])

                # Establish explicit steady-state statuses before measuring.
                for lang, item in task["implementations"].items():
                    status = item.get("status")
                    if workload == "startup" and status in ("ok", "failed"):
                        item["steady"] = {
                            "status": "not_applicable",
                            "reason": "startup workload has no in-process compute phase",
                        }
                    elif status == "skipped":
                        item["steady"] = {"status": "skipped",
                                          "reason": item.get("reason") or "skipped"}
                    elif status == "unsupported":
                        item["steady"] = {"status": "unsupported",
                                          "reason": item.get("reason") or "unsupported"}
                    elif status == "failed":
                        item["steady"] = {"status": "not_run",
                                          "reason": "end-to-end failed"}
                    elif lang in ("bluebird", "bbvm"):
                        item["steady"] = {
                            "status": "unsupported",
                            "reason": STEADY_UNSUPPORTED_REASON,
                        }
                    elif args.skip_steady:
                        item["steady"] = {
                            "status": "not_run",
                            "reason": "steady-state measurement skipped by --skip-steady",
                        }
                    else:
                        item["steady"] = {"status": "pending", "reason": None}

                if not args.skip_steady:
                    target_ns = max(1, int(args.steady_target_ms * 1_000_000))
                    for lang, item in list(task["implementations"].items()):
                        steady = item.get("steady") or {}
                        if steady.get("status") != "pending":
                            continue
                        if item.get("status") != "ok":
                            item["steady"] = {"status": "not_run",
                                              "reason": "end-to-end failed"}
                            continue
                        try:
                            cal_cmd = steady_command_for(
                                workload, lang, item["command"], size, entry_def,
                                toolchains, 1, 1, 1,
                            )
                            cal_res = run_once(cal_cmd, args.timeout)
                            ok, reason, cal_warm, cal_reps = check_steady_result(
                                cal_res, expected, 1, 1
                            )
                            if not ok:
                                item["steady"] = {
                                    "status": "failed",
                                    "reason": f"steady calibration failed: {reason}",
                                    "command": [str(x) for x in cal_cmd],
                                }
                                continue
                            per_call_ns = max(1, cal_reps[0])
                            batch = (target_ns + per_call_ns - 1) // per_call_ns
                            batch = max(1, min(args.steady_batch_cap, batch))
                            steady_cmd = steady_command_for(
                                workload, lang, item["command"], size, entry_def,
                                toolchains, args.steady_warmups,
                                args.steady_reps, batch,
                            )
                            res = run_once(steady_cmd, args.timeout)
                            ok, reason, warm_samples, samples = check_steady_result(
                                res, expected, args.steady_warmups, args.steady_reps
                            )
                            if not ok:
                                item["steady"] = {
                                    "status": "failed",
                                    "reason": f"steady run failed: {reason}",
                                    "command": [str(x) for x in steady_cmd],
                                    "batch": batch,
                                }
                                continue
                            stats = summarize_steady(samples, batch, warm_samples)
                            item["steady"] = {
                                "status": "ok",
                                "reason": None,
                                "command": [str(x) for x in steady_cmd],
                                "batch": batch,
                                "warmup_iterations": args.steady_warmups,
                                "reps": args.steady_reps,
                                "warmup_samples_ns": warm_samples,
                                "samples_ns": samples,
                                "unit": ("raw batch totals in nanoseconds; "
                                         "divide by batch for per-workload time"),
                                "calibration_warmup_ns": cal_warm[0],
                                "calibration_rep_ns": cal_reps[0],
                                "stats": stats,
                            }
                        except Exception as exc:  # noqa: BLE001
                            item["steady"] = {
                                "status": "failed",
                                "reason": f"steady measurement exception: {exc}",
                            }
                results.append(task)

                summary_bits = []
                for lang in languages:
                    item = task["implementations"].get(lang, {})
                    if item.get("status") == "ok" and item.get("stats"):
                        bit = f"{lang}={item['stats']['median_ms']:.3f}ms"
                        steady = item.get("steady") or {}
                        if steady.get("status") == "ok" and steady.get("stats"):
                            bit += f"/steady={steady['stats']['median_ms']:.3f}ms"
                        summary_bits.append(bit)
                    elif item.get("status") == "failed":
                        summary_bits.append(f"{lang}=FAILED")
                print(f"[{workload} size={size}] " + " ".join(summary_bits), flush=True)

    end_counts = {}
    steady_counts = {}
    for task in results:
        for item in task["implementations"].values():
            status = item.get("status", "failed")
            end_counts[status] = end_counts.get(status, 0) + 1
            steady = item.get("steady") or {}
            steady_status = steady.get("status", "not_run")
            steady_counts[steady_status] = steady_counts.get(steady_status, 0) + 1

    metadata = {
        "visualization_packages": visualization_versions(),
        "schema": 2,
        "dataset_id": prefix.name,
        "methodology_version": "phase2-in-process-steady-v1",
        "timestamp_utc": timestamp,
        "environment": environment,
        "versions": versions,
        "toolchains": toolchains,
        "build": {
            "bluebird_build_verified": False,
            "bluebird_cc": args.bluebird_cc,
            "bluebird_cflags": args.bluebird_cflags,
            "c_flags": FLAGS["c"],
            "cpp_flags": FLAGS["cpp"],
            "rust_flags": FLAGS["rust"],
            "go_build": "env CGO_ENABLED=0 go build -trimpath -ldflags=\"-s -w\" -o BIN FILE.go",
            "java_build": "javac -d CLASSES FILE.java; run java -cp CLASSES CLASS",
            "bluebird_bbvm_build": "build/bluebird build FILE.bb --release --strip -o IMAGE.bbc",
        },
        "methodology": {
            "warmups": args.warmups,
            "rounds": args.rounds,
            "memory_runs": args.memory_runs,
            "timeout_seconds": args.timeout,
            "seed": args.seed,
            "memory_measurement": ("GNU time -f %M on separate validated "
                                   "end-to-end launches; fallback direct wait4"),
            "language_order_randomized_per_round": True,
            "c_flags": FLAGS["c"],
            "cpp_flags": FLAGS["cpp"],
            "rust_flags": FLAGS["rust"],
            "bluebird_bbvm_build": "build/bluebird build FILE.bb --release --strip -o IMAGE.bbc",
            "timing_boundary": ("fresh child process from launch through exit, "
                                "including runtime init/compilation and output "
                                "capture; ahead-of-time compilation measured separately"),
            "steady_state": {
                "enabled": not args.skip_steady,
                "protocol": ("warm-up iterations and measured batch repetitions "
                             "execute inside one process; warm-up and each measured "
                             "repetition emit BENCH_WARMUP_NS/BENCH_REP_NS on stderr"),
                "warmup_iterations": args.steady_warmups,
                "measured_reps": args.steady_reps,
                "target_batch_ms": args.steady_target_ms,
                "batch_cap": args.steady_batch_cap,
                "warmup_same_process": True,
                "batch_normalization": ("reported steady-state time is raw batch "
                                        "duration divided by batch size; raw batch "
                                        "totals are preserved in JSON/CSV"),
                "clock_sources": {
                    "c": "clock_gettime(CLOCK_MONOTONIC)",
                    "cpp": "std::chrono::steady_clock",
                    "rust": "std::time::Instant",
                    "go": "time.Now()/time.Since",
                    "java": "System.nanoTime()",
                    "node": "process.hrtime.bigint()",
                    "lua": "os.clock() (process CPU time)",
                    "luajit": "os.clock() (process CPU time)",
                    "python": "time.perf_counter_ns()",
                },
                "unsupported": {
                    "bluebird": STEADY_UNSUPPORTED_REASON,
                    "bbvm": STEADY_UNSUPPORTED_REASON,
                },
            },
            "statistics": {
                "central_tendency": "median",
                "dispersion": "sample standard deviation (n-1); min/max preserved",
                "outliers": "none removed; all raw samples retained",
                "confidence_intervals": "not computed in runner; see methodology",
            },
            "old_dataset_preserved": "benchmarks/results/cross-language-linux-x86_64.json (Phase I; methodologically distinct)",
        },
        "counts": {"end_to_end": end_counts, "steady": steady_counts},
        "manifest": manifest,
        "results": results,
        "completed_timestamp_utc": datetime.now(timezone.utc).isoformat(),
    }
    summary_rows, startup_ms = generate_summary_rows(results, manifest, languages)
    json_path.write_text(json.dumps(metadata, indent=2) + "\n")
    (sample_path, memory_path, summary_path,
     steady_path, warmup_path) = write_csvs(prefix, results, summary_rows)
    md_path = generate_markdown(prefix, results, summary_rows, metadata, startup_ms)

    # Publish portable paths consistently across raw results and derived reports.
    for artifact in (json_path, sample_path, memory_path, summary_path,
                     steady_path, warmup_path, md_path):
        content = artifact.read_text()
        for directory, label in ((str(ROOT), "<repo>"), (tmp_name, "<build>"),
                                 (str(Path.home()), "<home>")):
            if directory != "/":
                content = content.replace(directory + "/", label + "/")
        artifact.write_text(content)

    def display(path):
        try:
            return str(path.relative_to(ROOT))
        except ValueError:
            return str(path)

    print(f"Wrote {display(json_path)}")
    print(f"Wrote {display(summary_path)}")
    print(f"Wrote {display(sample_path)}")
    print(f"Wrote {display(memory_path)}")
    print(f"Wrote {display(steady_path)}")
    print(f"Wrote {display(warmup_path)}")
    print(f"Wrote {display(md_path)}")
    failed = sum(1 for row in summary_rows if row["status"] == "failed")
    if failed:
        print(f"{failed} failed end-to-end measurement cell(s); see JSON/Markdown",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
