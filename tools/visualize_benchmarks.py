#!/usr/bin/env python3
"""Generate benchmark graphs and a self-contained offline Plotly dashboard.

The input is a recorded benchmark dataset produced by tools/benchmark_suite.py
(JSON with raw samples, optionally accompanied by the summary CSV).  Every
plotted value is read or calculated from that dataset; no measured values are
hardcoded here.  Usage:

    python3 tools/visualize_benchmarks.py \
        --input benchmarks/results/cross-language-expanded-linux-x86_64.json \
        --output-dir benchmarks/results/graphs \
        --dashboard benchmarks/results/dashboard.html

Run with matplotlib, numpy and plotly.  Missing,
skipped, unsupported and failed cells are retained in the dashboard table and
are excluded only from plots that require a successful measurement.  No RNG
is used, so regenerating from the same input produces the same figures.
"""
from __future__ import annotations

import argparse
import csv
import html
import json
import math
import statistics
import sys
from pathlib import Path
from typing import Any

try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    import numpy as np
    from matplotlib.colors import LogNorm, TwoSlopeNorm
    from matplotlib.patches import Patch
except ImportError as exc:  # pragma: no cover - operator guidance
    raise SystemExit(
        "visualize_benchmarks.py requires matplotlib and numpy; run it with "
        "python3. Missing: " + str(exc)
    ) from exc

try:
    import plotly  # noqa: F401 - used to locate the bundled plotly.min.js
except ImportError:  # pragma: no cover
    plotly = None


ROOT = Path(__file__).resolve().parent.parent
DEFAULT_INPUT = ROOT / "benchmarks" / "results" / "cross-language-expanded-linux-x86_64.json"
DEFAULT_OUTPUT_DIR = ROOT / "benchmarks" / "results" / "graphs"
DEFAULT_DASHBOARD = ROOT / "benchmarks" / "results" / "dashboard.html"

CANONICAL_LANGUAGES = [
    "bluebird", "bbvm", "c", "cpp", "rust", "go", "java",
    "node", "lua", "luajit", "python",
]
LABELS = {
    "bluebird": "BlueBird source",
    "bbvm": "BBVM image",
    "c": "C",
    "cpp": "C++",
    "rust": "Rust",
    "go": "Go",
    "java": "Java",
    "node": "Node.js",
    "lua": "Lua 5.4",
    "luajit": "LuaJIT",
    "python": "Python",
}
SHORT_LABELS = {
    "bluebird": "BB source",
    "bbvm": "BBVM",
    "c": "C",
    "cpp": "C++",
    "rust": "Rust",
    "go": "Go",
    "java": "Java",
    "node": "Node",
    "lua": "Lua 5.4",
    "luajit": "LuaJIT",
    "python": "Python",
}
# Colour-blind-friendly palette (Okabe-Ito derived, with distinct BlueBird blue
# and a related violet for BBVM).  Every chart, including the dashboard, uses
# this same mapping.
COLORS = {
    "bluebird": "#1F6FEB",
    "bbvm": "#7C3AED",
    "c": "#009E73",
    "cpp": "#E69F00",
    "rust": "#CC79A7",
    "go": "#56B4E9",
    "java": "#D55E00",
    "node": "#5C8D00",
    "lua": "#A07800",
    "luajit": "#8C564B",
    "python": "#4D4D4D",
}
JIT_LANGUAGES = ["java", "node", "luajit"]
COMPILE_LANGUAGES = ["bluebird", "bbvm", "c", "cpp", "rust", "go", "java"]
STATUS_ORDER = ["ok", "failed", "skipped", "unsupported"]
STATUS_COLORS = {
    "ok": "#009E73",
    "failed": "#D55E00",
    "skipped": "#9E9E9E",
    "unsupported": "#CC79A7",
}
T_CRIT_95 = {
    1: 12.706, 2: 4.303, 3: 3.182, 4: 2.776, 5: 2.571,
    6: 2.447, 7: 2.365, 8: 2.306, 9: 2.262, 10: 2.228,
    11: 2.201, 12: 2.179, 13: 2.160, 14: 2.145, 15: 2.131,
    16: 2.120, 17: 2.110, 18: 2.101, 19: 2.093, 20: 2.086,
    21: 2.080, 22: 2.074, 23: 2.069, 24: 2.064, 25: 2.060,
    26: 2.056, 27: 2.052, 28: 2.048, 29: 2.045, 30: 2.042,
}


def format_number(value: float | None, digits: int = 3) -> str:
    if value is None or not math.isfinite(value):
        return "—"
    av = abs(value)
    if av != 0 and (av >= 1e5 or av < 1e-3):
        return f"{value:.2e}"
    return f"{value:.{digits}f}"


def format_speedup(value: float | None) -> str:
    if value is None or not math.isfinite(value):
        return "—"
    if value >= 1000 or (0 < value < 0.01):
        return f"{value:.2e}×"
    return f"{value:.2f}×"


def geomean(values: list[float]) -> float | None:
    vals = [v for v in values if v is not None and math.isfinite(v) and v > 0]
    if not vals:
        return None
    return math.exp(sum(math.log(v) for v in vals) / len(vals))


def ci95_mean(samples: list[float]) -> tuple[float, float, float] | None:
    n = len(samples)
    if n < 2:
        return None
    mean = statistics.fmean(samples)
    stdev = statistics.stdev(samples)
    tcrit = T_CRIT_95.get(n - 1, 1.96)
    half = tcrit * stdev / math.sqrt(n)
    return mean, mean - half, mean + half


def tukey_flags(samples: list[float]) -> list[bool]:
    """Return Tukey 1.5xIQR outlier flags without removing any sample."""
    if len(samples) < 4:
        return [False] * len(samples)
    arr = np.asarray(samples, dtype=float)
    q1, q3 = np.percentile(arr, [25, 75])
    iqr = q3 - q1
    if iqr == 0:
        return [False] * len(samples)
    lo, hi = q1 - 1.5 * iqr, q3 + 1.5 * iqr
    return [bool(x < lo or x > hi) for x in arr]


class Dataset:
    """Validated in-memory view of a recorded benchmark dataset."""

    def __init__(self, path: Path):
        self.path = path
        self.raw_available = False
        self.csv_only = False
        self.data: dict[str, Any] = {}
        self.cells: list[dict[str, Any]] = []
        self.workloads: list[str] = []
        self.languages: list[str] = []
        self.manifest: dict[str, Any] = {}
        self.metadata: dict[str, Any] = {}
        self.validation_notes: list[str] = []

    # -- loading and validation -------------------------------------------------
    def load(self) -> None:
        path = self.path
        if path.is_dir():
            for name in ("cross-language-expanded-linux-x86_64.json",
                         "cross-language-linux-x86_64.json"):
                candidate = path / name
                if candidate.exists():
                    path = candidate
                    break
            else:
                raise ValueError(f"no benchmark JSON found in directory {path}")
        if path.suffix == ".csv":
            prefix = path.with_name(path.name[:-len("_summary.csv")]) if path.name.endswith("_summary.csv") else None
            sibling = None
            if prefix is not None:
                candidate = prefix.with_suffix(".json")
                if candidate.exists():
                    sibling = candidate
            if sibling is not None:
                self._load_json(sibling)
                self._validate_adjacent_csv(self.path)
                return
            self._load_summary_csv(path)
            return
        if not path.suffix:
            candidate = path.with_suffix(".json")
            if candidate.exists():
                path = candidate
            else:
                raise ValueError(f"input prefix {path} has no .json file")
        if path.suffix.lower() != ".json":
            raise ValueError("--input must be a dataset .json, a summary .csv, or a prefix")
        self._load_json(path)
        prefix = path.with_suffix("")
        summary_csv = prefix.with_name(prefix.name + "_summary.csv")
        if summary_csv.exists():
            self._validate_adjacent_csv(summary_csv)
        else:
            self.validation_notes.append(
                f"Adjacent summary CSV not found for {path.name}; JSON was validated directly"
            )

    def _load_json(self, path: Path) -> None:
        try:
            data = json.loads(path.read_text())
        except (OSError, json.JSONDecodeError) as exc:
            raise ValueError(f"cannot read JSON dataset {path}: {exc}") from exc
        if not isinstance(data, dict):
            raise ValueError("dataset JSON top level must be an object")
        results = data.get("results")
        if not isinstance(results, list) or not results:
            raise ValueError("dataset JSON must contain a non-empty results list")
        manifest = data.get("manifest")
        if not isinstance(manifest, dict):
            manifest = {}
        self.data = data
        self.path = path
        self.manifest = manifest
        self.raw_available = True
        self.metadata = {
            "schema": data.get("schema"),
            "dataset_id": data.get("dataset_id") or path.stem,
            "methodology_version": data.get("methodology_version"),
            "timestamp_utc": data.get("timestamp_utc"),
            "completed_timestamp_utc": data.get("completed_timestamp_utc"),
            "environment": data.get("environment") or {},
            "versions": data.get("versions") or {},
            "toolchains": data.get("toolchains") or {},
            "build": data.get("build") or {},
            "methodology": data.get("methodology") or {},
            "counts": data.get("counts") or {},
        }
        discovered: list[str] = []
        seen_workloads: list[str] = []
        for task_index, task in enumerate(results):
            if not isinstance(task, dict) or "workload" not in task or "implementations" not in task:
                raise ValueError(f"invalid task at results[{task_index}]")
            workload = task["workload"]
            size = task.get("size")
            if workload not in seen_workloads:
                seen_workloads.append(workload)
            impls = task["implementations"]
            if not isinstance(impls, dict) or not impls:
                raise ValueError(f"task {workload} size={size} has no implementations")
            for lang, entry in impls.items():
                if lang not in discovered:
                    discovered.append(lang)
                status = entry.get("status")
                if status not in ("ok", "failed", "skipped", "unsupported"):
                    raise ValueError(f"invalid end-to-end status {status!r} for {workload}/{size}/{lang}")
                expected = self._expected_output_available(workload)
                if status != "ok" and not entry.get("reason"):
                    self.validation_notes.append(
                        f"{workload}/{size}/{lang}: non-ok status {status} without reason"
                    )
                if status == "ok":
                    self._validate_ok_entry(workload, size, lang, entry)
                steady = entry.get("steady")
                if isinstance(steady, dict):
                    sstatus = steady.get("status")
                    if sstatus not in ("ok", "failed", "skipped", "unsupported",
                                       "not_run", "not_applicable"):
                        raise ValueError(
                            f"invalid steady status {sstatus!r} for {workload}/{size}/{lang}"
                        )
                    if sstatus == "pending":
                        raise ValueError(f"pending steady cell in {workload}/{size}/{lang}")
                    if sstatus == "ok":
                        self._validate_steady_entry(workload, size, lang, steady)
        self.workloads = list(self.manifest.keys()) if self.manifest else seen_workloads
        for w in seen_workloads:
            if w not in self.workloads:
                self.workloads.append(w)
        order = [lang for lang in CANONICAL_LANGUAGES if lang in discovered]
        order.extend(sorted(lang for lang in discovered if lang not in order))
        self.languages = order
        self._build_cells(results)
        self.validation_notes.append(
            f"Validated {len(results)} workload/size tasks and {len(self.cells)} implementation cells"
        )

    @staticmethod
    def _expected_output_available(_workload: str) -> bool:
        return True

    def _validate_ok_entry(self, workload: str, size: Any, lang: str, entry: dict[str, Any]) -> None:
        stats = entry.get("stats")
        samples = entry.get("samples_ns")
        if not isinstance(stats, dict) or not isinstance(samples, list) or not samples:
            raise ValueError(f"ok cell {workload}/{size}/{lang} lacks stats or raw samples_ns")
        if any(not isinstance(x, (int, float)) or x < 0 for x in samples):
            raise ValueError(f"negative/non-numeric sample in {workload}/{size}/{lang}")
        times = [x / 1e6 for x in samples]
        expected = {
            "median_ms": statistics.median(times),
            "mean_ms": statistics.fmean(times),
            "min_ms": min(times),
            "max_ms": max(times),
            "stdev_ms": statistics.stdev(times) if len(times) > 1 else 0.0,
        }
        for key, calc in expected.items():
            got = stats.get(key)
            if got is None or not math.isclose(float(got), calc, rel_tol=2e-6, abs_tol=2e-6):
                raise ValueError(
                    f"raw-vs-stats mismatch {workload}/{size}/{lang} {key}: "
                    f"reported={got!r} recomputed={calc!r}"
                )
        rss = entry.get("rss_kb") or []
        if rss:
            if any(not isinstance(x, (int, float)) or x < 0 for x in rss):
                raise ValueError(f"invalid RSS sample in {workload}/{size}/{lang}")
            if stats.get("rss_peak_kb") is not None:
                if float(stats["rss_peak_kb"]) != float(max(rss)):
                    raise ValueError(f"RSS peak mismatch in {workload}/{size}/{lang}")
            if stats.get("rss_median_kb") is not None:
                if not math.isclose(float(stats["rss_median_kb"]), statistics.median(rss),
                                    rel_tol=1e-9, abs_tol=1e-9):
                    raise ValueError(f"RSS median mismatch in {workload}/{size}/{lang}")
        if stats.get("n") is not None and int(stats["n"]) != len(samples):
            raise ValueError(f"sample count mismatch in {workload}/{size}/{lang}")

    def _validate_steady_entry(self, workload: str, size: Any, lang: str, steady: dict[str, Any]) -> None:
        batch = steady.get("batch")
        samples = steady.get("samples_ns")
        stats = steady.get("stats")
        if not isinstance(batch, int) or batch < 1:
            raise ValueError(f"steady cell {workload}/{size}/{lang} has invalid batch {batch!r}")
        if not isinstance(samples, list) or not samples or not isinstance(stats, dict):
            raise ValueError(f"steady ok cell {workload}/{size}/{lang} lacks raw samples or stats")
        if any(not isinstance(x, (int, float)) or x < 0 for x in samples):
            raise ValueError(f"steady non-numeric sample in {workload}/{size}/{lang}")
        times = [x / batch / 1e6 for x in samples]
        expected = {
            "median_ms": statistics.median(times),
            "mean_ms": statistics.fmean(times),
            "min_ms": min(times),
            "max_ms": max(times),
            "stdev_ms": statistics.stdev(times) if len(times) > 1 else 0.0,
        }
        for key, calc in expected.items():
            got = stats.get(key)
            if got is None or not math.isclose(float(got), calc, rel_tol=2e-6, abs_tol=2e-6):
                raise ValueError(
                    f"steady raw-vs-stats mismatch {workload}/{size}/{lang} {key}: "
                    f"reported={got!r} recomputed={calc!r}"
                )
        warm = steady.get("warmup_samples_ns")
        if warm is not None:
            if not isinstance(warm, list) or any(not isinstance(x, (int, float)) or x < 0 for x in warm):
                raise ValueError(f"invalid steady warmup samples in {workload}/{size}/{lang}")
            if stats.get("warmup_n") is not None and int(stats["warmup_n"]) != len(warm):
                raise ValueError(f"warmup count mismatch in {workload}/{size}/{lang}")
            if warm and stats.get("warmup_median_ms") is not None:
                calc = statistics.median([x / batch / 1e6 for x in warm])
                if not math.isclose(float(stats["warmup_median_ms"]), calc,
                                    rel_tol=2e-6, abs_tol=2e-6):
                    raise ValueError(f"warmup median mismatch in {workload}/{size}/{lang}")

    def _validate_adjacent_csv(self, csv_path: Path) -> None:
        try:
            with csv_path.open(newline="") as handle:
                rows = list(csv.DictReader(handle))
        except OSError as exc:
            raise ValueError(f"cannot read summary CSV {csv_path}: {exc}") from exc
        by_key = {}
        for row in rows:
            key = (row.get("workload"), row.get("size") or "", row.get("implementation"))
            by_key[key] = row
        mismatches = 0
        for cell in self.cells:
            row = by_key.get((cell["workload"], cell["size_key"], cell["implementation"]))
            if row is None:
                mismatches += 1
                continue
            if row.get("status") != cell["status"]:
                mismatches += 1
                continue
            if cell["status"] == "ok" and cell["wall_median_ms"] is not None:
                try:
                    csv_median = float(row.get("wall_median_ms", ""))
                except ValueError:
                    mismatches += 1
                    continue
                if not math.isclose(csv_median, cell["wall_median_ms"], rel_tol=1e-5, abs_tol=1e-5):
                    mismatches += 1
            if cell["steady_status"] == "ok" and cell["steady_median_ms"] is not None:
                try:
                    csv_steady = float(row.get("steady_median_ms", ""))
                except (TypeError, ValueError):
                    mismatches += 1
                    continue
                if not math.isclose(csv_steady, cell["steady_median_ms"], rel_tol=1e-5, abs_tol=1e-5):
                    mismatches += 1
        if mismatches:
            raise ValueError(
                f"summary CSV {csv_path.name} disagrees with JSON in {mismatches} checked field(s)"
            )
        self.validation_notes.append(
            f"Cross-checked {len(self.cells)} cells against {csv_path.name}"
        )

    def _load_summary_csv(self, path: Path) -> None:
        try:
            with path.open(newline="") as handle:
                rows = list(csv.DictReader(handle))
        except OSError as exc:
            raise ValueError(f"cannot read summary CSV {path}: {exc}") from exc
        if not rows:
            raise ValueError("summary CSV is empty")
        self.csv_only = True
        self.raw_available = False
        self.path = path
        self.metadata = {
            "schema": None, "dataset_id": path.stem, "methodology_version": None,
            "timestamp_utc": None, "completed_timestamp_utc": None,
            "environment": {}, "versions": {}, "toolchains": {}, "build": {},
            "methodology": {}, "counts": {},
        }
        by_task: dict[tuple[str, str], dict[str, Any]] = {}
        workloads_seen: list[str] = []
        langs_seen: list[str] = []
        for row in rows:
            w = row.get("workload", "")
            size_text = row.get("size", "") or ""
            try:
                size = int(size_text) if size_text else None
            except ValueError:
                size = size_text

            def num(name: str) -> float | None:
                text = row.get(name, "")
                if text in ("", None):
                    return None
                try:
                    return float(text)
                except ValueError:
                    return None

            lang = row.get("implementation", "")
            if lang not in langs_seen:
                langs_seen.append(lang)
            if w not in workloads_seen:
                workloads_seen.append(w)
            key = (w, size_text)
            task = by_task.setdefault(key, {"workload": w, "size": size, "implementations": {}})
            status = row.get("status", "failed")
            wall_median = num("wall_median_ms")
            wall_mean = num("wall_mean_ms")
            wall_min = num("wall_min_ms")
            wall_max = num("wall_max_ms")
            wall_stdev = num("wall_stdev_ms")
            stats = None
            if status == "ok" and wall_median is not None:
                rounds = int(num("rounds") or 0)
                stats = {
                    "n": rounds, "median_ms": wall_median,
                    "mean_ms": wall_mean if wall_mean is not None else wall_median,
                    "min_ms": wall_min if wall_min is not None else wall_median,
                    "max_ms": wall_max if wall_max is not None else wall_median,
                    "stdev_ms": wall_stdev if wall_stdev is not None else 0.0,
                    "rss_peak_kb": num("rss_peak_kb"),
                    "rss_median_kb": num("rss_median_kb"),
                }
            steady_status = row.get("steady_status") or "not_recorded"
            steady = {"status": steady_status, "reason": row.get("steady_reason") or None}
            steady_median = num("steady_median_ms")
            if steady_status == "ok" and steady_median is not None:
                reps = int(num("steady_reps") or 0)
                steady.update({
                    "batch": int(num("steady_batch") or 0) or None,
                    "warmup_iterations": int(num("steady_warmup_iterations") or 0) or None,
                    "reps": reps,
                    "stats": {
                        "n": reps,
                        "median_ms": steady_median,
                        "mean_ms": num("steady_mean_ms") if num("steady_mean_ms") is not None else steady_median,
                        "min_ms": num("steady_min_ms") if num("steady_min_ms") is not None else steady_median,
                        "max_ms": num("steady_max_ms") if num("steady_max_ms") is not None else steady_median,
                        "stdev_ms": num("steady_stdev_ms") if num("steady_stdev_ms") is not None else 0.0,
                    },
                })
            compile_ms = num("compile_ms")
            task["implementations"][lang] = {
                "status": status,
                "reason": row.get("reason") or None,
                "compile_ns": compile_ms * 1e6 if compile_ms is not None else None,
                "command": None,
                "samples_ns": [],
                "rss_kb": [],
                "stats": stats,
                "steady": steady,
            }
        self.data = {"results": list(by_task.values()), "manifest": {}}
        self.manifest = {}
        self.languages = [x for x in CANONICAL_LANGUAGES if x in langs_seen] + sorted(
            x for x in langs_seen if x not in CANONICAL_LANGUAGES
        )
        self.workloads = workloads_seen
        self._build_cells(list(by_task.values()))
        self.validation_notes.append(
            f"Loaded summary CSV only ({len(rows)} rows); raw sample-based plots will be skipped"
        )

    def _build_cells(self, results: list[dict[str, Any]]) -> None:
        cells: list[dict[str, Any]] = []
        for task in results:
            w = task["workload"]
            size = task.get("size")
            size_key = "" if size is None else str(size)
            for lang, entry in task.get("implementations", {}).items():
                status = entry.get("status", "failed")
                stats = entry.get("stats") if status == "ok" else None
                wall_median = stats.get("median_ms") if stats else None
                samples_ns = entry.get("samples_ns") or []
                wall_samples_ms = [x / 1e6 for x in samples_ns]
                rss_samples = entry.get("rss_kb") or []
                rss_peak = stats.get("rss_peak_kb") if stats else None
                if rss_peak is None and rss_samples:
                    rss_peak = max(rss_samples)
                steady = entry.get("steady")
                if isinstance(steady, dict):
                    steady_status = steady.get("status")
                    steady_reason = steady.get("reason")
                    batch = steady.get("batch")
                    sstats = steady.get("stats") if steady_status == "ok" else None
                    steady_median = sstats.get("median_ms") if sstats else None
                    steady_samples_ms = []
                    warmup_samples_ms = []
                    if steady_status == "ok" and batch:
                        steady_samples_ms = [x / batch / 1e6 for x in (steady.get("samples_ns") or [])]
                        warmup_samples_ms = [x / batch / 1e6 for x in (steady.get("warmup_samples_ns") or [])]
                    steady_reps = steady.get("reps") if steady_status == "ok" else None
                else:
                    steady_status = "not_recorded"
                    steady_reason = "steady-state measurements are not present in this dataset"
                    batch = None
                    sstats = None
                    steady_median = None
                    steady_samples_ms = []
                    warmup_samples_ms = []
                    steady_reps = None
                compile_ns = entry.get("compile_ns")
                cells.append({
                    "workload": w,
                    "size": size,
                    "size_key": size_key,
                    "implementation": lang,
                    "status": status,
                    "reason": entry.get("reason"),
                    "wall_median_ms": wall_median,
                    "wall_stats": stats,
                    "wall_samples_ms": wall_samples_ms,
                    "wall_samples_ns": list(samples_ns),
                    "rss_peak_kb": rss_peak,
                    "rss_median_kb": stats.get("rss_median_kb") if stats else None,
                    "rss_samples_kb": list(rss_samples),
                    "compile_ms": (compile_ns / 1e6) if compile_ns is not None else None,
                    "steady_status": steady_status,
                    "steady_reason": steady_reason,
                    "steady_median_ms": steady_median,
                    "steady_stats": sstats,
                    "steady_samples_ms": steady_samples_ms,
                    "warmup_samples_ms": warmup_samples_ms,
                    "steady_batch": batch,
                    "steady_warmup_iterations": (steady.get("warmup_iterations")
                                                if isinstance(steady, dict) else None),
                    "steady_reps": steady_reps,
                    "correctness_ok": entry.get("correctness_ok"),
                })
        cells.sort(key=lambda c: (
            self.workloads.index(c["workload"]) if c["workload"] in self.workloads else 999,
            -1 if c["size"] is None else c["size"],
            self.languages.index(c["implementation"]) if c["implementation"] in self.languages else 999,
        ))
        self.cells = cells

    # -- lookups ----------------------------------------------------------------
    def label(self, lang: str) -> str:
        return LABELS.get(lang, lang)

    def short(self, lang: str) -> str:
        return SHORT_LABELS.get(lang, lang)

    def color(self, lang: str) -> str:
        return COLORS.get(lang, "#777777")

    def param_name(self, workload: str) -> str | None:
        entry = self.manifest.get(workload)
        if isinstance(entry, dict):
            return entry.get("param")
        for cell in self.cells:
            if cell["workload"] == workload and cell["size"] is not None:
                return "N"
        return None

    def task_label(self, workload: str, size: Any) -> str:
        if size is None:
            return workload
        param = self.param_name(workload)
        return f"{workload} ({param}={size})" if param else f"{workload} (size={size})"

    def available_sizes(self, workload: str) -> list[Any]:
        sizes: list[Any] = []
        for cell in self.cells:
            if cell["workload"] == workload and cell["size"] not in sizes:
                sizes.append(cell["size"])
        numeric = sorted(s for s in sizes if isinstance(s, (int, float)))
        others = [s for s in sizes if not isinstance(s, (int, float))]
        return numeric + others

    def preferred_size(self, workload: str, which: str = "large") -> Any:
        sizes = self.available_sizes(workload)
        numeric = [s for s in sizes if isinstance(s, (int, float))]
        if numeric:
            return max(numeric) if which == "large" else min(numeric)
        return sizes[0] if sizes else None

    def cells_filtered(self, *, workload: str | None = None, size: Any = "any",
                       languages: list[str] | None = None, status: str | None = "ok",
                       steady: bool = False) -> list[dict[str, Any]]:
        result = []
        for cell in self.cells:
            if workload is not None and cell["workload"] != workload:
                continue
            if size != "any" and cell["size"] != size:
                continue
            if languages is not None and cell["implementation"] not in languages:
                continue
            if steady:
                if cell["steady_status"] != "ok":
                    continue
            elif status is not None and cell["status"] != status:
                continue
            result.append(cell)
        return result

    def compute_workloads(self) -> list[str]:
        return [w for w in self.workloads if w != "startup" and any(
            c["workload"] == w and c["size"] is not None for c in self.cells)]

    def has_steady(self) -> bool:
        return any(c["steady_status"] == "ok" for c in self.cells)


# ---------------------------------------------------------------------------
# Matplotlib helpers
# ---------------------------------------------------------------------------
def setup_matplotlib() -> None:
    plt.rcParams.update({
        "font.family": "DejaVu Sans",
        "font.size": 9,
        "axes.titlesize": 11,
        "axes.labelsize": 9,
        "xtick.labelsize": 8,
        "ytick.labelsize": 8,
        "legend.fontsize": 8,
        "figure.titlesize": 14,
        "axes.spines.top": False,
        "axes.spines.right": False,
        "axes.grid": True,
        "grid.alpha": 0.25,
        "grid.linestyle": "--",
        "svg.hashsalt": "bluebird-benchmark-visualizer",
        "savefig.facecolor": "white",
    })


class Plotter:
    def __init__(self, ds: Dataset, outdir: Path, dpi: int = 180):
        self.ds = ds
        self.outdir = outdir
        self.dpi = dpi
        self.generated: list[str] = []
        self.skipped: list[tuple[str, str]] = []
        outdir.mkdir(parents=True, exist_ok=True)

    def save(self, fig: plt.Figure, stem: str) -> None:
        png = self.outdir / f"{stem}.png"
        svg = self.outdir / f"{stem}.svg"
        fig.savefig(png, dpi=self.dpi, bbox_inches="tight",
                    metadata={"Software": "bluebird-visualize-benchmarks"})
        fig.savefig(svg, bbox_inches="tight", metadata={"Date": None})
        plt.close(fig)
        self.generated.append(stem)
        print(f"  wrote {png.name} / {svg.name}")

    def skip(self, stem: str, reason: str) -> None:
        self.skipped.append((stem, reason))
        print(f"  skipped {stem}: {reason}")

    def _annotate_heatmap(self, ax, matrix: np.ndarray, cmap, norm, fmt, fontsize=7):
        rows, cols = matrix.shape
        for i in range(rows):
            for j in range(cols):
                value = matrix[i, j]
                if not np.isfinite(value):
                    ax.text(j, i, "—", ha="center", va="center", fontsize=fontsize,
                            color="#555555")
                    continue
                try:
                    norm_val = norm(value)
                    rgba = cmap(norm_val)
                    lum = 0.2126 * rgba[0] + 0.7152 * rgba[1] + 0.0722 * rgba[2]
                    color = "white" if lum < 0.5 else "#111111"
                except Exception:  # noqa: BLE001
                    color = "#111111"
                ax.text(j, i, fmt(value), ha="center", va="center",
                        fontsize=fontsize, color=color)

    def _heatmap(self, ax, row_labels, col_labels, matrix, *, fmt, cmap_name="viridis",
                 log_norm=True, title="", cbar_label="", annotate=True,
                 fontsize=7, norm=None, vmin=None, vmax=None, center=None,
                 cbar=True, fig=None, rotate=30):
        matrix = np.asarray(matrix, dtype=float)
        cmap = plt.get_cmap(cmap_name).copy()
        cmap.set_bad("#D9D9D9")
        if norm is None:
            finite = matrix[np.isfinite(matrix)]
            if finite.size == 0:
                ax.text(0.5, 0.5, "No successful data", ha="center", va="center",
                        transform=ax.transAxes)
                ax.set_axis_off()
                return None
            if log_norm and float(finite.min()) > 0:
                lo = float(finite.min())
                hi = float(finite.max())
                if hi <= lo:
                    hi = lo * 1.01
                norm = LogNorm(vmin=vmin if vmin is not None else lo,
                               vmax=vmax if vmax is not None else hi)
            elif center is not None:
                lo = float(finite.min())
                hi = float(finite.max())
                norm = TwoSlopeNorm(vmin=min(lo, center * 0.9), vcenter=center,
                                    vmax=max(hi, center * 1.1))
            else:
                norm = matplotlib.colors.Normalize(
                    vmin=vmin if vmin is not None else float(finite.min()),
                    vmax=vmax if vmax is not None else float(finite.max()),
                )
        masked = np.ma.masked_invalid(matrix)
        im = ax.imshow(masked, aspect="auto", cmap=cmap, norm=norm, interpolation="nearest")
        ax.grid(False)
        ax.set_xticks(range(len(col_labels)))
        ax.set_xticklabels(col_labels, rotation=rotate, ha="right")
        ax.set_yticks(range(len(row_labels)))
        ax.set_yticklabels(row_labels)
        ax.tick_params(length=0)
        if title:
            ax.set_title(title, pad=8)
        if annotate:
            self._annotate_heatmap(ax, matrix, cmap, norm, fmt, fontsize=fontsize)
        if cbar and fig is not None:
            cb = fig.colorbar(im, ax=ax, fraction=0.035, pad=0.02)
            if cbar_label:
                cb.set_label(cbar_label)
            cb.outline.set_visible(False)
        return im

    # -- 01 execution small multiples ------------------------------------------
    def plot_execution_small_multiples(self):
        stem = "01_execution_end_to_end_small_multiples"
        workloads = self.ds.compute_workloads()
        if not workloads:
            return self.skip(stem, "no computational workloads")
        ncols = 3
        nrows = math.ceil(len(workloads) / ncols)
        fig, axes = plt.subplots(nrows, ncols, figsize=(17, max(4, 3.3 * nrows)))
        axes = np.atleast_1d(axes).ravel()
        for ax, workload in zip(axes, workloads):
            size = self.ds.preferred_size(workload, "large")
            cells = self.ds.cells_filtered(workload=workload, size=size)
            cells = [c for c in cells if c["wall_median_ms"] is not None]
            cells.sort(key=lambda c: c["wall_median_ms"])
            if not cells:
                ax.text(0.5, 0.5, "no successful data", ha="center", va="center",
                        transform=ax.transAxes)
                ax.set_axis_off()
                continue
            y = np.arange(len(cells))
            values = [c["wall_median_ms"] for c in cells]
            ax.barh(y, values, color=[self.ds.color(c["implementation"]) for c in cells],
                    edgecolor="#222222", linewidth=0.35, height=0.72)
            ax.set_yticks(y)
            ax.set_yticklabels([self.ds.short(c["implementation"]) for c in cells], fontsize=7)
            ax.set_xscale("log")
            ax.set_xlabel("median end-to-end ms (log)", fontsize=7)
            ax.set_title(self.ds.task_label(workload, size), fontsize=9)
            ax.grid(axis="x", alpha=0.25)
            ax.set_axisbelow(True)
            for yi, value in zip(y, values):
                ax.text(value * 1.08, yi, format_number(value, 3), va="center",
                        fontsize=6.3, color="#111111")
            lo = min(values)
            hi = max(values)
            ax.set_xlim(max(lo / 5, 1e-4), hi * 6)
        for ax in axes[len(workloads):]:
            ax.set_axis_off()
        handles = [Patch(facecolor=self.ds.color(lang), edgecolor="#222222",
                         label=self.ds.label(lang))
                   for lang in self.ds.languages]
        fig.legend(handles=handles, loc="lower center", ncol=min(len(handles), 6),
                   frameon=False, bbox_to_anchor=(0.5, -0.01))
        fig.suptitle("End-to-end median wall time by workload (larger size; lower is faster)",
                     y=1.002)
        fig.tight_layout(rect=(0, 0.055, 1, 0.985))
        self.save(fig, stem)

    # -- 02 execution heatmap ---------------------------------------------------
    def plot_execution_heatmap(self):
        stem = "02_execution_end_to_end_heatmap"
        rows = self.ds.workloads
        cols = self.ds.languages
        matrix = np.full((len(rows), len(cols)), np.nan)
        for i, w in enumerate(rows):
            size = None if w == "startup" else self.ds.preferred_size(w, "large")
            for j, lang in enumerate(cols):
                cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                if cells and cells[0]["wall_median_ms"] is not None:
                    matrix[i, j] = cells[0]["wall_median_ms"]
        if not np.isfinite(matrix).any():
            return self.skip(stem, "no successful end-to-end medians")
        fig, ax = plt.subplots(figsize=(13, max(6, 0.48 * len(rows) + 2)))
        self._heatmap(
            ax, [self.ds.task_label(w, None if w == "startup" else self.ds.preferred_size(w, "large"))
                 for w in rows],
            [self.ds.label(c) for c in cols], matrix,
            fmt=lambda v: format_number(v, 3), cmap_name="viridis", log_norm=True,
            title="Median end-to-end wall time (ms, larger size; log colour scale)",
            cbar_label="median wall time (ms, log scale)", fontsize=7, fig=fig,
            rotate=32,
        )
        fig.tight_layout()
        self.save(fig, stem)

    # -- 03 BlueBird-relative heatmap ------------------------------------------
    def plot_bluebird_relative(self):
        stem = "03_bluebird_relative_heatmap"
        rows = []
        values = []
        langs = self.ds.languages
        for w in self.ds.workloads:
            size = None if w == "startup" else self.ds.preferred_size(w, "large")
            bb = self.ds.cells_filtered(workload=w, size=size, languages=["bluebird"])
            if not bb or bb[0]["wall_median_ms"] is None:
                continue
            bb_ms = bb[0]["wall_median_ms"]
            row = []
            ok = False
            for lang in langs:
                cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                if cells and cells[0]["wall_median_ms"]:
                    ratio = bb_ms / cells[0]["wall_median_ms"]
                    row.append(ratio)
                    ok = True
                else:
                    row.append(np.nan)
            if ok:
                rows.append(self.ds.task_label(w, size))
                values.append(row)
        if not rows:
            return self.skip(stem, "no BlueBird source cells with matching implementations")
        matrix = np.asarray(values, dtype=float)
        finite = matrix[np.isfinite(matrix) & (matrix > 0)]
        if finite.size == 0:
            return self.skip(stem, "no finite relative values")
        norm = LogNorm(vmin=float(finite.min()), vmax=max(float(finite.max()),
                                                         float(finite.min()) * 1.01))
        fig, ax = plt.subplots(figsize=(13, max(6, 0.48 * len(rows) + 2)))
        self._heatmap(
            ax, rows, [self.ds.label(c) for c in langs], matrix,
            fmt=format_speedup, cmap_name="viridis", norm=norm,
            title="End-to-end speedup relative to BlueBird source (>1 = faster than BlueBird source)",
            cbar_label="ratio BlueBird source / implementation (log scale)",
            fontsize=7, fig=fig, rotate=32,
        )
        fig.tight_layout()
        self.save(fig, stem)

    # -- 04 CPython-relative heatmap -------------------------------------------
    def plot_cpython_relative(self):
        stem = "04_cpython_relative_heatmap"
        has_steady = self.ds.has_steady()
        rows_e2e, mat_e2e = [], []
        rows_steady, mat_steady = [], []
        langs = self.ds.languages
        for w in self.ds.workloads:
            size = None if w == "startup" else self.ds.preferred_size(w, "large")
            # end-to-end
            py = self.ds.cells_filtered(workload=w, size=size, languages=["python"])
            if py and py[0]["wall_median_ms"]:
                py_ms = py[0]["wall_median_ms"]
                row = []
                ok = False
                for lang in langs:
                    cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                    if cells and cells[0]["wall_median_ms"]:
                        row.append(py_ms / cells[0]["wall_median_ms"])
                        ok = True
                    else:
                        row.append(np.nan)
                if ok:
                    rows_e2e.append(self.ds.task_label(w, size))
                    mat_e2e.append(row)
            # steady
            py_s = self.ds.cells_filtered(workload=w, size=size, languages=["python"], steady=True)
            if py_s and py_s[0]["steady_median_ms"]:
                py_ms = py_s[0]["steady_median_ms"]
                row = []
                ok = False
                for lang in langs:
                    cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang], steady=True)
                    if cells and cells[0]["steady_median_ms"]:
                        row.append(py_ms / cells[0]["steady_median_ms"])
                        ok = True
                    else:
                        row.append(np.nan)
                if ok:
                    rows_steady.append(self.ds.task_label(w, size))
                    mat_steady.append(row)
        if not rows_e2e and not rows_steady:
            return self.skip(stem, "no CPython cells with matching implementations")
        panels = [("End-to-end speedup vs CPython", rows_e2e, mat_e2e)]
        if has_steady and rows_steady:
            panels.append(("Steady-state speedup vs CPython", rows_steady, mat_steady))
        fig, axes = plt.subplots(1, len(panels), figsize=(11.5 * len(panels), max(5, 0.46 * len(rows_e2e) + 2.2)))
        axes = np.atleast_1d(axes)
        for ax, (title, rows, values) in zip(axes, panels):
            matrix = np.asarray(values, dtype=float)
            if matrix.size == 0:
                ax.set_axis_off()
                continue
            finite = matrix[np.isfinite(matrix) & (matrix > 0)]
            if finite.size == 0:
                ax.set_axis_off()
                continue
            norm = LogNorm(vmin=float(finite.min()),
                           vmax=max(float(finite.max()), float(finite.min()) * 1.01))
            self._heatmap(
                ax, rows, [self.ds.label(c) for c in langs], matrix,
                fmt=format_speedup, cmap_name="viridis", norm=norm,
                title=title + " (>1 = faster than CPython)",
                cbar_label="ratio CPython / implementation (log scale)",
                fontsize=6.8, fig=fig, rotate=35,
            )
        fig.tight_layout()
        self.save(fig, stem)

    # -- 05 geometric mean speedups --------------------------------------------
    def plot_geomean_speedups(self):
        stem = "05_geomean_speedups"
        langs = self.ds.languages
        compute = set(self.ds.compute_workloads())
        metrics = []
        # vs BlueBird source, end-to-end, all computational cells
        vals = {}
        for lang in langs:
            ratios = []
            for w in compute:
                for size in self.ds.available_sizes(w):
                    bb = self.ds.cells_filtered(workload=w, size=size, languages=["bluebird"])
                    cell = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                    if (bb and cell and bb[0]["wall_median_ms"] and cell[0]["wall_median_ms"]):
                        ratios.append(bb[0]["wall_median_ms"] / cell[0]["wall_median_ms"])
            gm = geomean(ratios)
            if gm is not None:
                vals[lang] = gm
        metrics.append(("End-to-end vs BlueBird source", vals))
        # vs CPython end-to-end
        vals = {}
        for lang in langs:
            ratios = []
            for w in compute:
                for size in self.ds.available_sizes(w):
                    py = self.ds.cells_filtered(workload=w, size=size, languages=["python"])
                    cell = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                    if (py and cell and py[0]["wall_median_ms"] and cell[0]["wall_median_ms"]):
                        ratios.append(py[0]["wall_median_ms"] / cell[0]["wall_median_ms"])
            gm = geomean(ratios)
            if gm is not None:
                vals[lang] = gm
        if vals:
            metrics.append(("End-to-end vs CPython", vals))
        # vs CPython steady
        if self.ds.has_steady():
            vals = {}
            for lang in langs:
                ratios = []
                for w in compute:
                    for size in self.ds.available_sizes(w):
                        py = self.ds.cells_filtered(workload=w, size=size, languages=["python"], steady=True)
                        cell = self.ds.cells_filtered(workload=w, size=size, languages=[lang], steady=True)
                        if (py and cell and py[0]["steady_median_ms"] and cell[0]["steady_median_ms"]):
                            ratios.append(py[0]["steady_median_ms"] / cell[0]["steady_median_ms"])
                gm = geomean(ratios)
                if gm is not None:
                    vals[lang] = gm
            if vals:
                metrics.append(("Steady-state vs CPython", vals))
        if not metrics or all(not m[1] for m in metrics):
            return self.skip(stem, "no matching cells to compute geometric means")
        fig, axes = plt.subplots(1, len(metrics), figsize=(5.6 * len(metrics), 6.2))
        axes = np.atleast_1d(axes)
        for ax, (title, vals) in zip(axes, metrics):
            items = sorted(vals.items(), key=lambda kv: kv[1])
            if not items:
                ax.set_axis_off()
                continue
            y = np.arange(len(items))
            x = [v for _, v in items]
            ax.barh(y, x, color=[self.ds.color(k) for k, _ in items],
                    edgecolor="#222222", linewidth=0.35, height=0.7)
            ax.axvline(1.0, color="#555555", linewidth=1, linestyle=":")
            ax.set_xscale("log")
            ax.set_yticks(y)
            ax.set_yticklabels([self.ds.label(k) for k, _ in items], fontsize=8)
            for yi, value in zip(y, x):
                ax.text(value * 1.1, yi, format_speedup(value), va="center", fontsize=7)
            ax.set_xlim(min(x) / 2, max(x) * 4)
            ax.set_title(title, fontsize=10)
            ax.set_xlabel("geometric mean speedup (log scale)")
            ax.grid(axis="x", alpha=0.25)
            ax.set_axisbelow(True)
        fig.suptitle("Geometric mean speedups across computational workload/size cells", y=0.995)
        fig.tight_layout(rect=(0, 0, 1, 0.96))
        self.save(fig, stem)

    # -- 06 per-workload rankings ----------------------------------------------
    def plot_rankings(self):
        stem = "06_per_workload_rankings"
        compute = self.ds.compute_workloads()
        if not compute:
            return self.skip(stem, "no computational workloads")
        langs = self.ds.languages

        def build(metric: str):
            rows, mat = [], []
            for w in compute:
                size = self.ds.preferred_size(w, "large")
                cells = self.ds.cells_filtered(
                    workload=w, size=size,
                    steady=(metric == "steady"),
                )
                vals = {}
                for c in cells:
                    value = c["steady_median_ms"] if metric == "steady" else c["wall_median_ms"]
                    if value is not None:
                        vals[c["implementation"]] = value
                if not vals:
                    continue
                ordered = sorted(vals.items(), key=lambda kv: kv[1])
                ranks = {lang: rank + 1 for rank, (lang, _) in enumerate(ordered)}
                row = [ranks.get(lang, np.nan) for lang in langs]
                rows.append(self.ds.task_label(w, size))
                mat.append(row)
            return rows, np.asarray(mat, dtype=float)

        panels = [("End-to-end rank (1 = fastest)", "viridis_r", *build("e2e"))]
        if self.ds.has_steady():
            r, m = build("steady")
            if r:
                panels.append(("Steady-state rank (1 = fastest)", "viridis_r", r, m))
        if not any(p[2] for p in panels):
            return self.skip(stem, "no successful cells for rankings")
        fig, axes = plt.subplots(1, len(panels), figsize=(12.5 * len(panels), max(5.5, 0.45 * len(compute) + 2)))
        axes = np.atleast_1d(axes)
        for ax, (title, cmap, rows, matrix) in zip(axes, panels):
            if matrix.size == 0:
                ax.set_axis_off()
                continue
            norm = matplotlib.colors.Normalize(vmin=1, vmax=len(langs))
            self._heatmap(
                ax, rows, [self.ds.label(c) for c in langs], matrix,
                fmt=lambda v: f"{int(v)}", cmap_name=cmap, norm=norm,
                title=title, cbar_label="rank (lower is faster)", fontsize=7,
                fig=fig, rotate=35,
            )
        fig.tight_layout()
        self.save(fig, stem)

    # -- 07 throughput ----------------------------------------------------------
    def plot_throughput(self):
        stem = "07_throughput"
        compute = self.ds.compute_workloads()
        if not compute:
            return self.skip(stem, "no computational workloads")
        langs = self.ds.languages
        panels = [("End-to-end workload throughput", False)]
        if self.ds.has_steady():
            panels.append(("Steady-state workload throughput", True))
        rows = []
        mats: dict[bool, list[list[float]]] = {steady: [] for _, steady in panels}
        for w in compute:
            size = self.ds.preferred_size(w, "large")
            if not isinstance(size, (int, float)) or size <= 0:
                continue
            row_added = False
            row_values: dict[bool, list[float]] = {}
            for steady in mats:
                row = []
                for lang in langs:
                    cells = self.ds.cells_filtered(
                        workload=w, size=size, languages=[lang], steady=steady
                    )
                    if not cells:
                        row.append(np.nan)
                        continue
                    value = cells[0]["steady_median_ms"] if steady else cells[0]["wall_median_ms"]
                    if value and value > 0:
                        row.append(size / (value / 1000.0))
                        row_added = True
                    else:
                        row.append(np.nan)
                row_values[steady] = row
            if row_added:
                rows.append(self.ds.task_label(w, size))
                for steady in mats:
                    mats[steady].append(row_values[steady])
        if not rows:
            return self.skip(stem, "no parameterized successful cells")
        fig, axes = plt.subplots(1, len(panels), figsize=(12.5 * len(panels), max(5.5, 0.45 * len(rows) + 2)))
        axes = np.atleast_1d(axes)
        for ax, (title, steady) in zip(axes, panels):
            matrix = np.asarray(mats[steady], dtype=float)
            finite = matrix[np.isfinite(matrix) & (matrix > 0)]
            if finite.size == 0:
                ax.text(0.5, 0.5, "No steady-state throughput data", ha="center",
                        va="center", transform=ax.transAxes)
                ax.set_axis_off()
                continue
            norm = LogNorm(vmin=float(finite.min()),
                           vmax=max(float(finite.max()), float(finite.min()) * 1.01))
            self._heatmap(
                ax, rows, [self.ds.label(c) for c in langs], matrix,
                fmt=lambda v: f"{v:.2e}", cmap_name="viridis", norm=norm,
                title=title + " (parameter units per second)",
                cbar_label="throughput (units/s, log scale)", fontsize=6.8,
                fig=fig, rotate=35,
            )
        fig.tight_layout()
        self.save(fig, stem)

    # -- 08 scaling -------------------------------------------------------------
    def plot_scaling(self):
        stem = "08_scaling_small_to_large"
        workloads = []
        for w in self.ds.compute_workloads():
            sizes = [s for s in self.ds.available_sizes(w) if isinstance(s, (int, float))]
            if len(sizes) >= 2:
                workloads.append(w)
        if not workloads:
            return self.skip(stem, "no workloads with two numeric sizes")
        langs = self.ds.languages
        panels = [("End-to-end scaling ratio", False)]
        if self.ds.has_steady():
            panels.append(("Steady-state scaling ratio", True))
        mats: dict[bool, list[list[float]]] = {steady: [] for _, steady in panels}
        rows = []
        for w in workloads:
            sizes = sorted(s for s in self.ds.available_sizes(w) if isinstance(s, (int, float)))
            small, large = sizes[0], sizes[-1]
            row_added = False
            row_values = {}
            for steady in mats:
                row = []
                for lang in langs:
                    cs_small = self.ds.cells_filtered(
                        workload=w, size=small, languages=[lang], steady=steady)
                    cs_large = self.ds.cells_filtered(
                        workload=w, size=large, languages=[lang], steady=steady)
                    if cs_small and cs_large:
                        v1 = cs_small[0]["steady_median_ms"] if steady else cs_small[0]["wall_median_ms"]
                        v2 = cs_large[0]["steady_median_ms"] if steady else cs_large[0]["wall_median_ms"]
                        if v1 and v2 and v1 > 0:
                            row.append(v2 / v1)
                            row_added = True
                            continue
                    row.append(np.nan)
                row_values[steady] = row
            if row_added:
                rows.append(f"{w} ({small}→{large})")
                for steady in mats:
                    mats[steady].append(row_values[steady])
        if not rows:
            return self.skip(stem, "no matching small/large steady or end-to-end cells")
        fig, axes = plt.subplots(1, len(panels), figsize=(12.5 * len(panels), max(5.5, 0.45 * len(rows) + 2)))
        axes = np.atleast_1d(axes)
        for ax, (title, steady) in zip(axes, panels):
            matrix = np.asarray(mats[steady], dtype=float)
            finite = matrix[np.isfinite(matrix) & (matrix > 0)]
            if finite.size == 0:
                ax.text(0.5, 0.5, "No steady-state scaling data", ha="center",
                        va="center", transform=ax.transAxes)
                ax.set_axis_off()
                continue
            norm = LogNorm(vmin=float(finite.min()),
                           vmax=max(float(finite.max()), float(finite.min()) * 1.01))
            self._heatmap(
                ax, rows, [self.ds.label(c) for c in langs], matrix,
                fmt=lambda v: f"{v:.2f}×", cmap_name="viridis", norm=norm,
                title=title + " (large median / small median)",
                cbar_label="time ratio (log scale)", fontsize=6.8,
                fig=fig, rotate=35,
            )
        fig.tight_layout()
        self.save(fig, stem)

    # -- 09 call / GC / allocation comparisons --------------------------------
    def plot_call_gc_alloc(self):
        stem = "09_call_gc_alloc_comparisons"
        focus = [w for w in ("call_overhead", "object_alloc", "gc_pressure",
                             "string_build", "array_ops", "slot_pressure")
                 if w in self.ds.workloads]
        if not focus:
            return self.skip(stem, "none of the call/GC/allocation workloads present")
        has_steady = self.ds.has_steady()
        ncols = 2 if has_steady else 1
        nrows = len(focus)
        fig, axes = plt.subplots(nrows, ncols, figsize=(7.2 * ncols, 2.55 * nrows),
                                 squeeze=False)
        for i, w in enumerate(focus):
            size = self.ds.preferred_size(w, "large")
            for j in range(ncols):
                ax = axes[i, j]
                steady = (j == 1)
                cells = self.ds.cells_filtered(
                    workload=w, size=size,
                    steady=steady,
                )
                vals = []
                for c in cells:
                    value = c["steady_median_ms"] if steady else c["wall_median_ms"]
                    if value is not None:
                        vals.append((c, value))
                vals.sort(key=lambda cv: cv[1])
                if not vals:
                    ax.text(0.5, 0.5, "No steady-state data" if steady else "No data",
                            ha="center", va="center", transform=ax.transAxes)
                    ax.set_axis_off()
                    continue
                y = np.arange(len(vals))
                x = [v for _, v in vals]
                ax.barh(y, x, color=[self.ds.color(c["implementation"]) for c, _ in vals],
                        edgecolor="#222222", linewidth=0.3, height=0.72)
                ax.set_xscale("log")
                ax.set_yticks(y)
                ax.set_yticklabels([self.ds.short(c["implementation"]) for c, _ in vals], fontsize=7)
                metric = "steady median" if steady else "end-to-end median"
                ax.set_title(f"{w} ({self.ds.param_name(w) or 'N'}={size}) — {metric} ms",
                             fontsize=9)
                ax.set_xlabel("ms (log scale)", fontsize=7)
                ax.grid(axis="x", alpha=0.25)
                ax.set_axisbelow(True)
                for yi, value in zip(y, x):
                    ax.text(value * 1.08, yi, format_number(value, 3), va="center", fontsize=6.3)
                ax.set_xlim(min(x) / 4, max(x) * 6)
        fig.suptitle("Call overhead, allocation/GC and collection-oriented workloads (larger sizes)",
                     y=0.998, fontsize=12)
        fig.tight_layout(rect=(0, 0, 1, 0.99))
        self.save(fig, stem)

    # -- 10 startup baseline ----------------------------------------------------
    def plot_startup(self):
        stem = "10_startup_baseline"
        cells = self.ds.cells_filtered(workload="startup", size=None)
        cells = [c for c in cells if c["wall_median_ms"] is not None]
        if not cells:
            return self.skip(stem, "no startup workload data")
        cells.sort(key=lambda c: c["wall_median_ms"])
        fig, ax = plt.subplots(figsize=(10.5, max(4.2, 0.55 * len(cells) + 1.8)))
        y = np.arange(len(cells))
        values = [c["wall_median_ms"] for c in cells]
        lows = [max(0.0, (c["wall_median_ms"] or 0) -
                     (c["wall_stats"].get("min_ms") if c["wall_stats"] else c["wall_median_ms"]))
                for c in cells]
        highs = [(c["wall_stats"].get("max_ms") if c["wall_stats"] else c["wall_median_ms"]) -
                 (c["wall_median_ms"] or 0) for c in cells]
        colors = [self.ds.color(c["implementation"]) for c in cells]
        bars = ax.barh(y, values, color=colors, edgecolor="#222222", linewidth=0.4, height=0.68)
        for bar, c in zip(bars, cells):
            if c["implementation"] == "bbvm":
                bar.set_hatch("//")
                bar.set_edgecolor("#2d1a75")
        ax.errorbar(values, y, xerr=[lows, highs], fmt="none", ecolor="#333333",
                    elinewidth=0.8, capsize=2.5)
        ax.set_xscale("log")
        ax.set_yticks(y)
        ax.set_yticklabels([self.ds.label(c["implementation"]) for c in cells])
        ax.set_xlabel("median startup wall time (ms, log scale); whiskers = observed min/max")
        ax.set_title("Process / interpreter startup and teardown baseline (lower is faster)")
        for yi, value in zip(y, values):
            ax.text(value * 1.06, yi, format_number(value, 3), va="center", fontsize=8)
        ax.set_xlim(min(values) / 2.5, max(values) * 3.5)
        ax.grid(axis="x", alpha=0.25)
        ax.set_axisbelow(True)
        note = ("BBVM uses a hatched bar. "
                f"n={len(cells[0]['wall_samples_ms'])} launches in this dataset."
                if cells[0]["wall_samples_ms"] else "CSV-only dataset: no individual launch samples.")
        ax.text(0.99, 0.02, note, transform=ax.transAxes, ha="right", va="bottom",
                fontsize=7.5, color="#444444")
        fig.tight_layout()
        self.save(fig, stem)

    # -- 11 compile time --------------------------------------------------------
    def plot_compile_time(self):
        stem = "11_compile_time"
        rows = []
        comp_langs = [l for l in COMPILE_LANGUAGES if any(
            c["implementation"] == l and c["compile_ms"] is not None for c in self.ds.cells)]
        if not comp_langs:
            return self.skip(stem, "no compile-time measurements present")
        matrix = []
        for w in self.ds.workloads:
            size = None if w == "startup" else self.ds.preferred_size(w, "large")
            row = []
            ok = False
            for lang in comp_langs:
                cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang],
                                               status=None)
                if cells and cells[0]["compile_ms"] is not None:
                    row.append(cells[0]["compile_ms"])
                    ok = True
                else:
                    row.append(np.nan)
            if ok:
                rows.append(self.ds.task_label(w, size))
                matrix.append(row)
        if not rows:
            return self.skip(stem, "no compile-time cells for selected workloads")
        arr = np.asarray(matrix, dtype=float)
        finite = arr[np.isfinite(arr) & (arr > 0)]
        if finite.size == 0:
            return self.skip(stem, "all compile times are zero or missing")
        norm = LogNorm(vmin=float(finite.min()), vmax=max(float(finite.max()), float(finite.min()) * 1.01))
        fig, ax = plt.subplots(figsize=(10.5, max(5.5, 0.46 * len(rows) + 2)))
        labels = [self.ds.label(l) for l in comp_langs]
        labels = ["BlueBird check" if l == "BlueBird source" else
                  ("BBVM build" if l == "BBVM image" else l) for l in labels]
        self._heatmap(
            ax, rows, labels, arr, fmt=lambda v: format_number(v, 3),
            cmap_name="viridis", norm=norm,
            title="Ahead-of-time compilation time outside timed workload runs (ms, larger size)",
            cbar_label="compile time (ms, log scale)", fontsize=7, fig=fig, rotate=30,
        )
        fig.text(0.5, 0.005,
                 "Script runtimes (Node.js, Lua, LuaJIT, CPython) have no separate compilation step and are omitted.",
                 ha="center", fontsize=7.5, color="#444444")
        fig.tight_layout(rect=(0, 0.025, 1, 1))
        self.save(fig, stem)

    # -- 12 cold vs steady ------------------------------------------------------
    def plot_cold_vs_steady(self):
        stem = "12_cold_process_vs_steady_state"
        pairs = []
        for c in self.ds.cells:
            if c["wall_median_ms"] and c["steady_median_ms"]:
                pairs.append(c)
        if not pairs:
            return self.skip(stem, "no cells with both end-to-end and steady median")
        fig, axes = plt.subplots(1, 2, figsize=(14, 5.6),
                                 gridspec_kw={"width_ratios": [1.35, 1]})
        ax = axes[0]
        for lang in self.ds.languages:
            items = [c for c in pairs if c["implementation"] == lang]
            if not items:
                continue
            ax.scatter([c["steady_median_ms"] for c in items],
                       [c["wall_median_ms"] for c in items],
                       s=34, color=self.ds.color(lang), edgecolor="#222222",
                       linewidth=0.35, alpha=0.85, label=self.ds.label(lang))
        allv = [c["steady_median_ms"] for c in pairs] + [c["wall_median_ms"] for c in pairs]
        lo, hi = min(allv) / 1.5, max(allv) * 1.5
        ax.plot([lo, hi], [lo, hi], color="#555555", linestyle="--", linewidth=1,
                label="equal time")
        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_xlim(lo, hi)
        ax.set_ylim(lo, hi)
        ax.set_xlabel("direct steady-state median ms (log)")
        ax.set_ylabel("fresh-process end-to-end median ms (log)")
        ax.set_title("Cold-process vs steady-state workload time (all cells)")
        ax.legend(ncol=2, fontsize=7, loc="upper left", frameon=False)
        # ratio panel
        ax2 = axes[1]
        medians = []
        for lang in self.ds.languages:
            ratios = [c["wall_median_ms"] / c["steady_median_ms"]
                      for c in pairs if c["implementation"] == lang
                      and c["steady_median_ms"] and c["steady_median_ms"] > 0]
            if ratios:
                medians.append((lang, statistics.median(ratios)))
        medians.sort(key=lambda kv: kv[1])
        y = np.arange(len(medians))
        vals = [v for _, v in medians]
        ax2.barh(y, vals, color=[self.ds.color(l) for l, _ in medians],
                 edgecolor="#222222", linewidth=0.35, height=0.7)
        ax2.set_xscale("log")
        ax2.set_yticks(y)
        ax2.set_yticklabels([self.ds.label(l) for l, _ in medians], fontsize=8)
        ax2.axvline(1.0, color="#555555", linestyle=":", linewidth=1)
        ax2.set_xlabel("end-to-end / steady-state time (log ratio)")
        ax2.set_title("Median ratio (cold / steady); >1 = startup/compile overhead")
        for yi, value in zip(y, vals):
            ax2.text(value * 1.08, yi, f"{value:.2f}×", va="center", fontsize=7.5)
        ax2.set_xlim(min(vals) / 2, max(vals) * 4)
        ax2.grid(axis="x", alpha=0.25)
        ax2.set_axisbelow(True)
        fig.suptitle("Steady-state measurements avoid process startup, interpretation and JIT warm-up",
                     y=1.01)
        fig.tight_layout()
        self.save(fig, stem)

    # -- 13 JIT warm-up curves --------------------------------------------------
    def plot_warmup_curves(self):
        stem = "13_jit_warmup_curves"
        workloads = self.ds.compute_workloads()
        available = [l for l in JIT_LANGUAGES if any(
            c["implementation"] == l and c["steady_status"] == "ok" and c["warmup_samples_ms"]
            for c in self.ds.cells)]
        if not workloads or not available:
            return self.skip(stem, "no JIT warm-up samples present")
        ncols = 3
        nrows = math.ceil(len(workloads) / ncols)
        fig, axes = plt.subplots(nrows, ncols, figsize=(16, max(4, 3.0 * nrows)))
        axes = np.atleast_1d(axes).ravel()
        for ax, w in zip(axes, workloads):
            size = self.ds.preferred_size(w, "large")
            plotted = False
            for lang in available:
                cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang], steady=True)
                if not cells or not cells[0]["warmup_samples_ms"]:
                    continue
                ys = cells[0]["warmup_samples_ms"]
                xs = np.arange(1, len(ys) + 1)
                ax.plot(xs, ys, marker="o", markersize=3.2, linewidth=1.4,
                        color=self.ds.color(lang), label=self.ds.label(lang))
                plotted = True
            if not plotted:
                ax.text(0.5, 0.5, "no warm-up curves", ha="center", va="center",
                        transform=ax.transAxes)
                ax.set_axis_off()
                continue
            ax.set_yscale("log")
            ax.set_xlabel("timed warm-up iteration", fontsize=7)
            ax.set_ylabel("batch-normalized ms (log)", fontsize=7)
            ax.set_title(self.ds.task_label(w, size), fontsize=9)
            ax.grid(alpha=0.25)
            ax.set_axisbelow(True)
        for ax in axes[len(workloads):]:
            ax.set_axis_off()
        handles = [plt.Line2D([], [], color=self.ds.color(l), marker="o", markersize=3.5,
                              label=self.ds.label(l)) for l in available]
        fig.legend(handles=handles, loc="lower center", ncol=len(handles),
                   frameon=False, bbox_to_anchor=(0.5, -0.01))
        fig.suptitle("In-process JIT warm-up curves (larger size; same process as steady state)",
                     y=1.002)
        fig.tight_layout(rect=(0, 0.045, 1, 0.985))
        self.save(fig, stem)

    # -- 14 peak memory heatmap -------------------------------------------------
    def plot_memory(self):
        stem = "14_peak_memory"
        rows = []
        matrix = []
        for w in self.ds.workloads:
            size = None if w == "startup" else self.ds.preferred_size(w, "large")
            row = []
            ok = False
            for lang in self.ds.languages:
                cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                if cells and cells[0]["rss_peak_kb"] is not None:
                    row.append(cells[0]["rss_peak_kb"] / 1024.0)
                    ok = True
                else:
                    row.append(np.nan)
            if ok:
                rows.append(self.ds.task_label(w, size))
                matrix.append(row)
        if not rows:
            return self.skip(stem, "no peak RSS measurements present")
        arr = np.asarray(matrix, dtype=float)
        finite = arr[np.isfinite(arr) & (arr > 0)]
        norm = LogNorm(vmin=float(finite.min()), vmax=max(float(finite.max()), float(finite.min()) * 1.01))
        fig, ax = plt.subplots(figsize=(13, max(6, 0.48 * len(rows) + 2)))
        self._heatmap(
            ax, rows, [self.ds.label(c) for c in self.ds.languages], arr,
            fmt=lambda v: f"{v:.2f}", cmap_name="viridis", norm=norm,
            title="Peak resident memory (MiB, larger size; log colour scale)",
            cbar_label="peak RSS (MiB, log scale)", fontsize=7, fig=fig, rotate=32,
        )
        fig.tight_layout()
        self.save(fig, stem)

    # -- 15 memory vs performance scatter --------------------------------------
    def plot_memory_vs_performance(self):
        stem = "15_memory_vs_performance"
        has_steady = self.ds.has_steady()
        panels = [("End-to-end median", False)]
        if has_steady:
            panels.append(("Steady-state median", True))
        fig, axes = plt.subplots(1, len(panels), figsize=(7.4 * len(panels), 6.0))
        axes = np.atleast_1d(axes)
        any_data = False
        for ax, (title, steady) in zip(axes, panels):
            plotted = False
            for lang in self.ds.languages:
                xs, ys = [], []
                for w in self.ds.workloads:
                    size = None if w == "startup" else self.ds.preferred_size(w, "large")
                    cells = self.ds.cells_filtered(
                        workload=w, size=size, languages=[lang], steady=steady)
                    if not cells:
                        continue
                    c = cells[0]
                    value = c["steady_median_ms"] if steady else c["wall_median_ms"]
                    if value and c["rss_peak_kb"]:
                        xs.append(value)
                        ys.append(c["rss_peak_kb"] / 1024.0)
                        plotted = True
                        any_data = True
                if xs:
                    ax.scatter(xs, ys, s=36, color=self.ds.color(lang),
                               edgecolor="#222222", linewidth=0.35, alpha=0.85,
                               label=self.ds.label(lang))
            if not plotted:
                ax.text(0.5, 0.5, "No overlapping memory and steady data" if steady else "No data",
                        ha="center", va="center", transform=ax.transAxes)
                ax.set_axis_off()
                continue
            ax.set_xscale("log")
            ax.set_yscale("log")
            ax.set_xlabel(f"{title} workload time (ms, log)")
            ax.set_ylabel("peak RSS (MiB, log)")
            ax.set_title(f"Peak memory vs {title.lower()} performance (larger size)")
            ax.grid(alpha=0.25)
            ax.set_axisbelow(True)
        if not any_data:
            plt.close(fig)
            return self.skip(stem, "no overlapping memory/performance cells")
        handles, labels = axes[0].get_legend_handles_labels()
        if not handles and len(axes) > 1:
            handles, labels = axes[1].get_legend_handles_labels()
        fig.legend(handles, labels, loc="lower center", ncol=min(len(labels), 6),
                   frameon=False, bbox_to_anchor=(0.5, -0.02))
        fig.suptitle("Memory footprint vs workload speed (log axes; missing steady data omitted)",
                     y=1.01)
        fig.tight_layout(rect=(0, 0.07, 1, 0.98))
        self.save(fig, stem)

    # -- 16 box plots of raw end-to-end samples --------------------------------
    def plot_boxplots(self):
        stem = "16_boxplots_raw_samples"
        workloads = self.ds.compute_workloads()
        if not workloads or not self.ds.raw_available:
            return self.skip(stem, "raw launch samples not available")
        ncols = 3
        nrows = math.ceil(len(workloads) / ncols)
        fig, axes = plt.subplots(nrows, ncols, figsize=(18, max(4, 3.8 * nrows)))
        axes = np.atleast_1d(axes).ravel()
        plotted_any = False
        for ax, w in zip(axes, workloads):
            size = self.ds.preferred_size(w, "large")
            data, labels, colors = [], [], []
            for lang in self.ds.languages:
                cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                if cells and cells[0]["wall_samples_ms"]:
                    data.append(cells[0]["wall_samples_ms"])
                    labels.append(self.ds.short(lang))
                    colors.append(self.ds.color(lang))
            if not data:
                ax.text(0.5, 0.5, "no raw samples", ha="center", va="center",
                        transform=ax.transAxes)
                ax.set_axis_off()
                continue
            plotted_any = True
            positions = np.arange(1, len(data) + 1)
            bp = ax.boxplot(data, positions=positions, widths=0.58, patch_artist=True,
                            showfliers=True, flierprops={"marker": "D", "markersize": 3.5,
                                                         "markerfacecolor": "#D55E00",
                                                         "markeredgecolor": "#222222",
                                                         "linestyle": "none"},
                            medianprops={"color": "#111111", "linewidth": 1.1},
                            whiskerprops={"color": "#333333"}, capprops={"color": "#333333"})
            for patch, color in zip(bp["boxes"], colors):
                patch.set_facecolor(color)
                patch.set_alpha(0.8)
                patch.set_edgecolor("#222222")
                patch.set_linewidth(0.4)
            ax.set_yscale("log")
            ax.set_xticks(positions)
            ax.set_xticklabels(labels, rotation=55, ha="right", fontsize=6.5)
            ax.set_ylabel("raw end-to-end ms (log)", fontsize=7)
            ax.set_title(self.ds.task_label(w, size), fontsize=9)
            ax.grid(axis="y", alpha=0.25)
            ax.set_axisbelow(True)
        for ax in axes[len(workloads):]:
            ax.set_axis_off()
        if not plotted_any:
            plt.close(fig)
            return self.skip(stem, "no raw samples for any workload")
        fig.suptitle("Raw end-to-end launch samples by workload and implementation (larger size; outliers shown, none removed)",
                     y=1.002)
        fig.tight_layout(rect=(0, 0, 1, 0.985))
        self.save(fig, stem)

    # -- 17 variability / CV ----------------------------------------------------
    def plot_variability(self):
        stem = "17_variability_cv"
        rows = []
        matrix = []
        for w in self.ds.workloads:
            size = None if w == "startup" else self.ds.preferred_size(w, "large")
            row = []
            ok = False
            for lang in self.ds.languages:
                cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                if cells and cells[0]["wall_stats"]:
                    stats = cells[0]["wall_stats"]
                    mean = stats.get("mean_ms")
                    stdev = stats.get("stdev_ms")
                    if mean and mean > 0:
                        row.append(100.0 * stdev / mean)
                        ok = True
                        continue
                row.append(np.nan)
            if ok:
                rows.append(self.ds.task_label(w, size))
                matrix.append(row)
        if not rows:
            return self.skip(stem, "no successful samples for CV calculation")
        arr = np.asarray(matrix, dtype=float)
        finite = arr[np.isfinite(arr) & (arr >= 0)]
        fig, axes = plt.subplots(1, 2, figsize=(16, max(5.5, 0.46 * len(rows) + 2)),
                                 gridspec_kw={"width_ratios": [3.2, 1]})
        vmax = max(float(finite.max()), 1e-6)
        norm = matplotlib.colors.Normalize(vmin=0, vmax=vmax)
        self._heatmap(
            axes[0], rows, [self.ds.label(c) for c in self.ds.languages], arr,
            fmt=lambda v: f"{v:.1f}%", cmap_name="magma_r", norm=norm,
            title="Coefficient of variation (stdev / mean) of end-to-end samples",
            cbar_label="CV (%)", fontsize=6.8, fig=fig, rotate=32,
        )
        medians = []
        for lang in self.ds.languages:
            vals = []
            for w in self.ds.workloads:
                size = None if w == "startup" else self.ds.preferred_size(w, "large")
                cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                if cells and cells[0]["wall_stats"]:
                    stats = cells[0]["wall_stats"]
                    mean = stats.get("mean_ms")
                    stdev = stats.get("stdev_ms")
                    if mean and mean > 0:
                        vals.append(100.0 * stdev / mean)
            if vals:
                medians.append((lang, statistics.median(vals)))
        medians.sort(key=lambda kv: kv[1])
        y = np.arange(len(medians))
        vals = [v for _, v in medians]
        axes[1].barh(y, vals, color=[self.ds.color(l) for l, _ in medians],
                     edgecolor="#222222", linewidth=0.35, height=0.7)
        axes[1].set_yticks(y)
        axes[1].set_yticklabels([self.ds.label(l) for l, _ in medians], fontsize=8)
        axes[1].set_xlabel("median CV across workloads (%)")
        axes[1].set_title("Median CV by implementation", fontsize=10)
        for yi, value in zip(y, vals):
            axes[1].text(value + vmax * 0.015, yi, f"{value:.1f}%", va="center", fontsize=7)
        axes[1].grid(axis="x", alpha=0.25)
        axes[1].set_axisbelow(True)
        fig.suptitle("Measurement variability across fresh-process launches (lower is more stable)",
                     y=0.995)
        fig.tight_layout(rect=(0, 0, 1, 0.97))
        self.save(fig, stem)

    # -- 18 raw samples normalized ----------------------------------------------
    def plot_raw_samples(self):
        stem = "18_raw_samples"
        if not self.ds.raw_available:
            return self.skip(stem, "raw launch samples not available")
        ratios_by_lang: dict[str, list[tuple[float, bool, str]]] = {}
        for c in self.ds.cells:
            if c["status"] != "ok" or not c["wall_samples_ms"] or not c["wall_median_ms"]:
                continue
            median = c["wall_median_ms"]
            flags = tukey_flags(c["wall_samples_ms"])
            for sample, flag in zip(c["wall_samples_ms"], flags):
                if median > 0:
                    ratios_by_lang.setdefault(c["implementation"], []).append(
                        (sample / median, flag, f"{c['workload']} ({c['size']})")
                    )
        if not ratios_by_lang:
            return self.skip(stem, "no raw samples to display")
        langs = [l for l in self.ds.languages if l in ratios_by_lang]
        fig, ax = plt.subplots(figsize=(13, 6.6))
        for idx, lang in enumerate(langs):
            entries = ratios_by_lang[lang]
            n = len(entries)
            xs = idx + 0.28 * np.sin(np.arange(n) * 1.7) * 0.7
            ys = [e[0] for e in entries]
            flags = [e[1] for e in entries]
            colors = ["#D55E00" if f else self.ds.color(lang) for f in flags]
            markers = ["D" if f else "o" for f in flags]
            for x, y, col, mark, flag in zip(xs, ys, colors, markers, flags):
                ax.scatter(x, y, s=17 if not flag else 23, color=col, marker=mark,
                           edgecolor="#222222" if not flag else "#7f1d1d",
                           linewidth=0.3, alpha=0.55 if not flag else 0.9)
        ax.set_yscale("log")
        ax.set_xticks(range(len(langs)))
        ax.set_xticklabels([self.ds.label(l) for l in langs], rotation=30, ha="right")
        ax.axhline(1.0, color="#555555", linestyle="--", linewidth=1)
        ax.set_ylabel("individual sample / cell median (log scale)")
        ax.set_title("Every raw end-to-end sample, normalized to its cell median (red diamonds = Tukey 1.5×IQR flags; none removed)")
        ax.grid(axis="y", alpha=0.25)
        ax.set_axisbelow(True)
        fig.tight_layout()
        self.save(fig, stem)

    # -- 19 outlier marking -----------------------------------------------------
    def plot_outliers(self):
        stem = "19_outlier_marking"
        if not self.ds.raw_available:
            return self.skip(stem, "raw samples not available")
        has_steady = self.ds.has_steady()
        panels = [("End-to-end raw samples", False)]
        if has_steady:
            panels.append(("Steady-state raw batch samples", True))
        fig, axes = plt.subplots(1, len(panels), figsize=(7.5 * len(panels), 6.2))
        axes = np.atleast_1d(axes)
        any_data = False
        for ax, (title, steady) in zip(axes, panels):
            grouped: dict[str, list[tuple[float, bool, str]]] = {}
            flagged_total = 0
            sample_total = 0
            for c in self.ds.cells:
                samples = c["steady_samples_ms"] if steady else c["wall_samples_ms"]
                if steady and c["steady_status"] != "ok":
                    continue
                if not samples:
                    continue
                median = (c["steady_median_ms"] if steady else c["wall_median_ms"])
                if not median:
                    median = statistics.median(samples)
                if median <= 0:
                    continue
                flags = tukey_flags(samples)
                for sample, flag in zip(samples, flags):
                    grouped.setdefault(c["implementation"], []).append(
                        (sample / median, flag, c["workload"])
                    )
                    flagged_total += int(flag)
                    sample_total += 1
            if not grouped:
                ax.text(0.5, 0.5, "No sample data", ha="center", va="center",
                        transform=ax.transAxes)
                ax.set_axis_off()
                continue
            any_data = True
            langs = [l for l in self.ds.languages if l in grouped]
            for idx, lang in enumerate(langs):
                entries = grouped[lang]
                ratios = [e[0] for e in entries]
                flags = [e[1] for e in entries]
                xs = idx + 0.24 * np.sin(np.arange(len(entries)) * 1.3)
                normal_x = [x for x, f in zip(xs, flags) if not f]
                normal_y = [y for y, f in zip(ratios, flags) if not f]
                flag_x = [x for x, f in zip(xs, flags) if f]
                flag_y = [y for y, f in zip(ratios, flags) if f]
                ax.scatter(normal_x, normal_y, s=9, color=self.ds.color(lang),
                           alpha=0.25, edgecolor="none")
                if flag_x:
                    ax.scatter(flag_x, flag_y, s=34, color="#D55E00", marker="D",
                               edgecolor="#7f1d1d", linewidth=0.4, zorder=4)
                bp = ax.boxplot([r for r, _ in zip(ratios, [False])] if False else
                                [[e[0] for e in entries]], positions=[idx],
                                widths=0.5, patch_artist=True, showfliers=False,
                                medianprops={"color": "#111111", "linewidth": 1.2},
                                whiskerprops={"color": "#333333"},
                                capprops={"color": "#333333"})
                bp["boxes"][0].set_facecolor("none")
                bp["boxes"][0].set_edgecolor(self.ds.color(lang))
                bp["boxes"][0].set_linewidth(0.8)
            ax.set_yscale("log")
            ax.axhline(1.0, color="#666666", linestyle=":", linewidth=1)
            ax.set_xticks(range(len(langs)))
            ax.set_xticklabels([self.ds.label(l) for l in langs], rotation=30, ha="right")
            ax.set_ylabel("sample / cell median (log scale)")
            ax.set_title(f"{title}\n{flagged_total} of {sample_total} samples flagged (Tukey 1.5×IQR); all retained")
            ax.grid(axis="y", alpha=0.25)
            ax.set_axisbelow(True)
        if not any_data:
            plt.close(fig)
            return self.skip(stem, "no raw samples for outlier inspection")
        fig.suptitle("Outlier inspection without silent removal", y=1.01)
        fig.tight_layout()
        self.save(fig, stem)

    # -- 20 confidence intervals -------------------------------------------------
    def plot_confidence_intervals(self):
        stem = "20_confidence_intervals"
        langs = self.ds.languages
        workloads = self.ds.compute_workloads()
        if not workloads or not self.ds.raw_available:
            return self.skip(stem, "raw samples or workloads unavailable")
        ncols = 4
        nrows = math.ceil(len(langs) / ncols)
        fig, axes = plt.subplots(nrows, ncols, figsize=(20, max(3.2 * nrows, 7)),
                                 sharex=False)
        axes = np.atleast_1d(axes).ravel()
        plotted_any = False
        for idx, lang in enumerate(langs):
            ax = axes[idx]
            xs, medians, means, err_lo, err_hi = [], [], [], [], []
            labels = []
            for wi, w in enumerate(workloads):
                size = self.ds.preferred_size(w, "large")
                cells = self.ds.cells_filtered(workload=w, size=size, languages=[lang])
                if not cells or not cells[0]["wall_samples_ms"]:
                    continue
                samples = cells[0]["wall_samples_ms"]
                ci = ci95_mean(samples)
                if ci is None:
                    continue
                mean, lo, hi = ci
                xs.append(len(xs))
                labels.append(w)
                medians.append(statistics.median(samples))
                means.append(mean)
                err_lo.append(max(0.0, mean - lo))
                err_hi.append(max(0.0, hi - mean))
            if not xs:
                ax.text(0.5, 0.5, "no samples", ha="center", va="center", transform=ax.transAxes)
                ax.set_axis_off()
                continue
            plotted_any = True
            ax.errorbar(xs, means, yerr=[err_lo, err_hi], fmt="o", markersize=3.5,
                        color=self.ds.color(lang), ecolor=self.ds.color(lang),
                        elinewidth=1.0, capsize=2, label="mean ± 95% CI")
            ax.scatter(xs, medians, marker="s", s=16, color="#111111",
                       zorder=3, label="median")
            ax.set_yscale("log")
            ax.set_xticks(xs)
            ax.set_xticklabels(labels, rotation=60, ha="right", fontsize=6.5)
            ax.set_ylabel("ms (log)", fontsize=7)
            ax.set_title(self.ds.label(lang), fontsize=9)
            ax.grid(axis="y", alpha=0.25)
            ax.set_axisbelow(True)
            if idx == 0:
                ax.legend(fontsize=6.5, frameon=False, loc="upper left")
        for ax in axes[len(langs):]:
            ax.set_axis_off()
        if not plotted_any:
            plt.close(fig)
            return self.skip(stem, "no cells with at least two samples for CI")
        fig.suptitle("End-to-end medians with 95% mean confidence intervals (t-based, larger size; n is dataset rounds)",
                     y=1.002)
        fig.tight_layout(rect=(0, 0, 1, 0.985))
        self.save(fig, stem)

    # -- 21 summary comparison ---------------------------------------------------
    def plot_summary_comparison(self):
        stem = "21_summary_comparison"
        langs = self.ds.languages
        compute = set(self.ds.compute_workloads())

        def gm_vs_baseline(base_lang: str, steady: bool = False) -> dict[str, float]:
            result = {}
            for lang in langs:
                ratios = []
                for w in compute:
                    for size in self.ds.available_sizes(w):
                        b = self.ds.cells_filtered(workload=w, size=size,
                                                   languages=[base_lang], steady=steady)
                        c = self.ds.cells_filtered(workload=w, size=size,
                                                   languages=[lang], steady=steady)
                        if b and c:
                            bv = b[0]["steady_median_ms"] if steady else b[0]["wall_median_ms"]
                            cv = c[0]["steady_median_ms"] if steady else c[0]["wall_median_ms"]
                            if bv and cv:
                                ratios.append(bv / cv)
                gm = geomean(ratios)
                if gm is not None:
                    result[lang] = gm
            return result

        def median_metric(getter) -> dict[str, float]:
            out = {}
            for lang in langs:
                vals = []
                for c in self.ds.cells:
                    if c["implementation"] != lang:
                        continue
                    v = getter(c)
                    if v is not None and math.isfinite(v):
                        vals.append(v)
                if vals:
                    out[lang] = statistics.median(vals)
            return out

        panels = [
            ("Geo. mean end-to-end speedup vs BlueBird source",
             gm_vs_baseline("bluebird", False), "geometric mean ratio"),
            ("Geo. mean steady speedup vs CPython",
             gm_vs_baseline("python", True), "geometric mean ratio"),
            ("Median peak RSS (MiB)",
             median_metric(lambda c: (c["rss_peak_kb"] / 1024.0) if c["rss_peak_kb"] else None),
             "MiB (median across successful cells)"),
            ("Median end-to-end CV (%)",
             median_metric(lambda c: (100.0 * c["wall_stats"]["stdev_ms"] /
                                      c["wall_stats"]["mean_ms"])
                           if c["wall_stats"] and c["wall_stats"].get("mean_ms") else None),
             "CV (%)"),
            ("Median compile time (ms)",
             median_metric(lambda c: c["compile_ms"]), "ms (median across cells)"),
        ]
        if not any(panels[i][1] for i in range(len(panels))):
            return self.skip(stem, "no summary metrics available")
        fig, axes = plt.subplots(2, 3, figsize=(18, 10))
        axes = axes.ravel()
        for ax, (title, vals, xlabel) in zip(axes, panels):
            if not vals:
                ax.text(0.5, 0.5, "No data", ha="center", va="center",
                        transform=ax.transAxes)
                ax.set_axis_off()
                continue
            items = sorted(vals.items(), key=lambda kv: kv[1])
            y = np.arange(len(items))
            x = [v for _, v in items]
            ax.barh(y, x, color=[self.ds.color(l) for l, _ in items],
                    edgecolor="#222222", linewidth=0.35, height=0.7)
            ax.set_yticks(y)
            ax.set_yticklabels([self.ds.label(l) for l, _ in items], fontsize=7.5)
            ax.set_xlabel(xlabel, fontsize=8)
            ax.set_title(title, fontsize=9.5)
            if "ratio" in xlabel or "CV" in xlabel:
                ax.set_xscale("log")
                ax.set_xlim(min(x) / 2, max(x) * 4)
            else:
                ax.set_xlim(0, max(x) * 1.25)
            for yi, value in zip(y, x):
                if "ratio" in xlabel:
                    label = format_speedup(value)
                elif "CV" in xlabel:
                    label = f"{value:.1f}%"
                elif "compile" in title.lower():
                    label = format_number(value, 2)
                else:
                    label = f"{value:.2f}"
                ax.text(value * (1.06 if ax.get_xscale() == "log" else 1.0) +
                        (0 if ax.get_xscale() == "log" else max(x) * 0.015),
                        yi, label, va="center", fontsize=6.8)
            ax.grid(axis="x", alpha=0.25)
            ax.set_axisbelow(True)
        # status counts panel
        ax = axes[len(panels)]
        status_counts: dict[str, dict[str, int]] = {}
        for c in self.ds.cells:
            status_counts.setdefault(c["implementation"], {})
            status_counts[c["implementation"]][c["status"]] = \
                status_counts[c["implementation"]].get(c["status"], 0) + 1
        statuses = [s for s in STATUS_ORDER if any(
            status_counts.get(lang, {}).get(s, 0) for lang in langs)]
        left = np.zeros(len(langs))
        y = np.arange(len(langs))
        for status in statuses:
            vals = [status_counts.get(lang, {}).get(status, 0) for lang in langs]
            ax.barh(y, vals, left=left, color=STATUS_COLORS.get(status, "#888888"),
                    edgecolor="white", linewidth=0.4, height=0.72, label=status)
            left += np.asarray(vals, dtype=float)
        ax.set_yticks(y)
        ax.set_yticklabels([self.ds.label(l) for l in langs], fontsize=7.5)
        ax.set_xlabel("end-to-end cells")
        ax.set_title("Cell status counts (all workload/size cells)", fontsize=9.5)
        ax.legend(fontsize=7, frameon=False, loc="lower right")
        ax.grid(axis="x", alpha=0.25)
        ax.set_axisbelow(True)
        if not statuses:
            ax.text(0.5, 0.5, "No status records", ha="center", va="center",
                    transform=ax.transAxes)
        for ax in axes[len(panels) + 1:]:
            ax.set_axis_off()
        fig.suptitle("Summary comparison across implementations (computed from recorded data)",
                     y=1.002)
        fig.tight_layout(rect=(0, 0, 1, 0.98))
        self.save(fig, stem)

    # -- 22 BlueBird source vs BBVM ---------------------------------------------
    def plot_bluebird_vs_bbvm(self):
        stem = "22_bluebird_vs_bbvm"
        pairs = []
        both_langs = {"bluebird", "bbvm"}
        if not both_langs.issubset(set(self.ds.languages)):
            return self.skip(stem, "BlueBird source or BBVM data absent")
        for w in self.ds.workloads:
            for size in self.ds.available_sizes(w):
                bb = self.ds.cells_filtered(workload=w, size=size, languages=["bluebird"])
                vm = self.ds.cells_filtered(workload=w, size=size, languages=["bbvm"])
                if bb and vm and bb[0]["wall_median_ms"] and vm[0]["wall_median_ms"]:
                    pairs.append((w, size, bb[0], vm[0]))
        if not pairs:
            return self.skip(stem, "no cells with both BlueBird source and BBVM medians")
        fig, axes = plt.subplots(1, 2, figsize=(14, 6.0),
                                 gridspec_kw={"width_ratios": [1, 1.25]})
        ax = axes[0]
        xs = [vm["wall_median_ms"] for _, _, _, vm in pairs]
        ys = [bb["wall_median_ms"] for _, _, bb, _ in pairs]
        ax.scatter(xs, ys, s=48, color=self.ds.color("bluebird"),
                   edgecolor=self.ds.color("bbvm"), linewidth=0.9, alpha=0.9)
        for w, size, bb, vm in pairs:
            if w == "startup":
                ax.annotate("startup", (vm["wall_median_ms"], bb["wall_median_ms"]),
                            textcoords="offset points", xytext=(8, 5), fontsize=7.5)
        lo = min(xs + ys) / 1.5
        hi = max(xs + ys) * 1.5
        ax.plot([lo, hi], [lo, hi], color="#555555", linestyle="--", linewidth=1)
        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_xlim(lo, hi)
        ax.set_ylim(lo, hi)
        ax.set_xlabel("BBVM image median end-to-end ms (log)")
        ax.set_ylabel("BlueBird source median end-to-end ms (log)")
        ax.set_title("BlueBird source vs prebuilt BBVM image (all cells)")
        ratios = [bb["wall_median_ms"] / vm["wall_median_ms"]
                  for _, _, bb, vm in pairs if vm["wall_median_ms"]]
        gm = geomean(ratios)
        ax.text(0.03, 0.97,
                f"n={len(pairs)} workload/size cells\ngeomean source/image = {format_speedup(gm)}",
                transform=ax.transAxes, va="top", fontsize=8,
                bbox={"facecolor": "white", "alpha": 0.85, "edgecolor": "#cccccc"})
        ax.grid(alpha=0.25)
        ax.set_axisbelow(True)
        # ratio per workload (larger/preferred variant, or startup)
        ax2 = axes[1]
        per_workload = []
        for w in self.ds.workloads:
            size = None if w == "startup" else self.ds.preferred_size(w, "large")
            found = next(((bb, vm) for ww, ss, bb, vm in pairs if ww == w and ss == size), None)
            if found is None:
                found = next(((bb, vm) for ww, ss, bb, vm in pairs if ww == w), None)
            if found:
                bb, vm = found
                per_workload.append((w, bb["wall_median_ms"] / vm["wall_median_ms"]))
        per_workload.sort(key=lambda kv: kv[1])
        y = np.arange(len(per_workload))
        vals = [v for _, v in per_workload]
        colors = [self.ds.color("bbvm") if v >= 1 else self.ds.color("bluebird")
                  for v in vals]
        ax2.barh(y, vals, color=colors, edgecolor="#222222", linewidth=0.35, height=0.7)
        ax2.axvline(1.0, color="#555555", linestyle=":", linewidth=1)
        ax2.set_xscale("log")
        ax2.set_yticks(y)
        ax2.set_yticklabels([w for w, _ in per_workload], fontsize=7.5)
        ax2.set_xlabel("source median / image median (log; >1 = BBVM faster)")
        ax2.set_title("Source vs BBVM ratio by workload")
        for yi, value in zip(y, vals):
            ax2.text(value * 1.08, yi, f"{value:.2f}×", va="center", fontsize=6.8)
        ax2.set_xlim(min(vals) / 1.5, max(vals) * 2.5)
        ax2.grid(axis="x", alpha=0.25)
        ax2.set_axisbelow(True)
        fig.suptitle("BlueBird source execution vs prebuilt BBVM image", y=1.01)
        fig.tight_layout()
        self.save(fig, stem)

    # -- run all static figures -------------------------------------------------
    def run_all(self):
        self.plot_execution_small_multiples()
        self.plot_execution_heatmap()
        self.plot_bluebird_relative()
        self.plot_cpython_relative()
        self.plot_geomean_speedups()
        self.plot_rankings()
        self.plot_throughput()
        self.plot_scaling()
        self.plot_call_gc_alloc()
        self.plot_startup()
        self.plot_compile_time()
        self.plot_cold_vs_steady()
        self.plot_warmup_curves()
        self.plot_memory()
        self.plot_memory_vs_performance()
        self.plot_boxplots()
        self.plot_variability()
        self.plot_raw_samples()
        self.plot_outliers()
        self.plot_confidence_intervals()
        self.plot_summary_comparison()
        self.plot_bluebird_vs_bbvm()


# ---------------------------------------------------------------------------
# Dashboard payload and offline HTML writer
# ---------------------------------------------------------------------------
def clean_number(value: Any) -> Any:
    if value is None:
        return None
    if isinstance(value, bool):
        return value
    if isinstance(value, (int, float)):
        if not math.isfinite(float(value)):
            return None
        return value
    return value


def build_dashboard_payload(ds: Dataset) -> dict[str, Any]:
    cells = []
    for c in ds.cells:
        wstats = c.get("wall_stats") or {}
        sstats = c.get("steady_stats") or {}
        wall_samples = [clean_number(x) for x in c.get("wall_samples_ms", [])]
        steady_samples = [clean_number(x) for x in c.get("steady_samples_ms", [])]
        warmup_samples = [clean_number(x) for x in c.get("warmup_samples_ms", [])]
        cell = {
            "workload": c["workload"],
            "size": clean_number(c["size"]),
            "sizeKey": c["size_key"],
            "implementation": c["implementation"],
            "implLabel": ds.label(c["implementation"]),
            "shortLabel": ds.short(c["implementation"]),
            "status": c["status"],
            "reason": c.get("reason") or "",
            "wall_median_ms": clean_number(c.get("wall_median_ms")),
            "wall_mean_ms": clean_number(wstats.get("mean_ms")),
            "wall_min_ms": clean_number(wstats.get("min_ms")),
            "wall_max_ms": clean_number(wstats.get("max_ms")),
            "wall_stdev_ms": clean_number(wstats.get("stdev_ms")),
            "wall_samples_ms": wall_samples,
            "wall_n": wstats.get("n", len(wall_samples)),
            "rss_peak_kb": clean_number(c.get("rss_peak_kb")),
            "rss_median_kb": clean_number(c.get("rss_median_kb")),
            "rss_samples_kb": [clean_number(x) for x in c.get("rss_samples_kb", [])],
            "compile_ms": clean_number(c.get("compile_ms")),
            "steady_status": c["steady_status"],
            "steady_reason": c.get("steady_reason") or "",
            "steady_median_ms": clean_number(c.get("steady_median_ms")),
            "steady_mean_ms": clean_number(sstats.get("mean_ms")),
            "steady_min_ms": clean_number(sstats.get("min_ms")),
            "steady_max_ms": clean_number(sstats.get("max_ms")),
            "steady_stdev_ms": clean_number(sstats.get("stdev_ms")),
            "steady_samples_ms": steady_samples,
            "steady_n": sstats.get("n", len(steady_samples)),
            "steady_batch": c.get("steady_batch"),
            "steady_warmup_iterations": c.get("steady_warmup_iterations"),
            "steady_reps": c.get("steady_reps"),
            "warmup_samples_ms": warmup_samples,
            "correctness_ok": c.get("correctness_ok"),
            "param": ds.param_name(c["workload"]) if c["size"] is not None else None,
            "taskLabel": ds.task_label(c["workload"], c["size"]),
        }
        cells.append(cell)
    end_counts: dict[str, int] = {}
    steady_counts: dict[str, int] = {}
    for c in ds.cells:
        end_counts[c["status"]] = end_counts.get(c["status"], 0) + 1
        steady_counts[c["steady_status"]] = steady_counts.get(c["steady_status"], 0) + 1
    metadata = dict(ds.metadata)
    metadata["dataset_id"] = ds.metadata.get("dataset_id") or ds.path.stem
    metadata["status_counts"] = {"end_to_end": end_counts, "steady": steady_counts}
    metadata["legacy_phase1_preserved"] = (
        "benchmarks/results/cross-language-linux-x86_64.json"
        if Path(ROOT / "benchmarks/results/cross-language-linux-x86_64.json").exists() else None
    )
    return {
        "schema": 1,
        "metadata": metadata,
        "manifest": ds.manifest,
        "workloads": ds.workloads,
        "languages": ds.languages,
        "labels": {lang: ds.label(lang) for lang in ds.languages},
        "shortLabels": {lang: ds.short(lang) for lang in ds.languages},
        "colors": {lang: ds.color(lang) for lang in ds.languages},
        "cells": cells,
        "raw_available": ds.raw_available,
        "has_steady": ds.has_steady(),
    }


def write_dashboard(ds: Dataset, path: Path) -> Path:
    if plotly is None:
        raise ValueError("plotly is required to embed the offline Plotly.js asset")
    plotly_js_path = Path(plotly.__file__).resolve().parent / "package_data" / "plotly.min.js"
    if not plotly_js_path.is_file():
        raise ValueError(f"bundled plotly.min.js not found at {plotly_js_path}")
    plotly_js = plotly_js_path.read_text(encoding="utf-8")
    if "</script" in plotly_js.lower():
        plotly_js = plotly_js.replace("</script", "<\\/script")
    template_path = Path(__file__).resolve().with_name("dashboard_template.html")
    if not template_path.is_file():
        raise ValueError(f"dashboard template not found: {template_path}")
    template = template_path.read_text(encoding="utf-8")
    payload = build_dashboard_payload(ds)
    data_json = json.dumps(payload, ensure_ascii=False, separators=(",", ":"), allow_nan=False)
    data_json = data_json.replace("</", "<\\/")
    html_text = template.replace("__PLOTLY_JS__", plotly_js).replace("__DATA_JSON__", data_json)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(html_text, encoding="utf-8")
    print(f"  wrote {path}")
    return path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, default=DEFAULT_INPUT,
                        help="recorded dataset JSON, summary CSV, or path prefix "
                             f"(default: {DEFAULT_INPUT.relative_to(ROOT)})")
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUTPUT_DIR,
                        help="directory for PNG/SVG graphs")
    parser.add_argument("--dashboard", type=Path, default=DEFAULT_DASHBOARD,
                        help="output path for the self-contained offline dashboard HTML")
    parser.add_argument("--skip-dashboard", action="store_true",
                        help="only generate static PNG/SVG figures")
    parser.add_argument("--dpi", type=int, default=180, help="PNG resolution in DPI")
    parser.add_argument("--dry-run-validation", action="store_true",
                        help="validate input and exit without writing files")
    args = parser.parse_args()

    setup_matplotlib()
    print(f"Loading and validating {args.input} ...")
    ds = Dataset(args.input)
    try:
        ds.load()
    except ValueError as exc:
        print(f"VALIDATION ERROR: {exc}", file=sys.stderr)
        return 2

    print(f"  dataset: {ds.metadata.get('dataset_id')} ({ds.path})")
    print(f"  workloads: {len(ds.workloads)}, languages: {len(ds.languages)} "
          f"({', '.join(ds.languages)}), cells: {len(ds.cells)}")
    for note in ds.validation_notes:
        print(f"  validation: {note}")
    if args.dry_run_validation:
        return 0

    plotter = Plotter(ds, args.output_dir, dpi=args.dpi)
    plotter.run_all()

    if not args.skip_dashboard:
        print("Generating offline dashboard ...")
        try:
            write_dashboard(ds, args.dashboard)
        except ValueError as exc:
            print(f"DASHBOARD ERROR: {exc}", file=sys.stderr)
            return 3

    print(f"Generated {len(plotter.generated)} graphs in {args.output_dir} "
          f"({len(plotter.skipped)} skipped).")
    if plotter.skipped:
        for stem, reason in plotter.skipped:
            print(f"  skipped {stem}: {reason}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

