#!/usr/bin/env python3
"""Generate A/B comparison graphs from two benchmark summary CSVs.

Reads two summary CSVs produced by tools/benchmark_suite.py (one per build),
pairs them by (workload, size, implementation), and renders:

  1. a grouped bar chart of median wall time (baseline vs candidate),
  2. a horizontal bar chart of runtime reduction per workload.

SVG output is generated with the standard library only. PNG output uses
Pillow when it is importable and is skipped otherwise. Every plotted value
is read from the input CSVs; nothing is hardcoded. No RNG is used, so
regenerating from the same inputs produces the same figures.

Usage:
    python3 tools/plot_optimization_ab.py \
        --base benchmarks/optimization/opt3-base-linux-x86_64_summary.csv \
        --candidate benchmarks/optimization/opt3-cowown-linux-x86_64_summary.csv \
        --base-label "Optimization 2 baseline (b820439)" \
        --candidate-label "Optimization 3: COW collections + slot fast paths" \
        --output-dir benchmarks/optimization --stem opt3-ab
"""
from __future__ import annotations

import argparse
import csv
import math
import sys
from pathlib import Path
from xml.sax.saxutils import escape

BASE_COLOR = "#4C78A8"
CAND_COLOR = "#F58518"
BBVM_COLOR = "#72B7B2"
GRID_COLOR = "#E5E7EB"
AXIS_COLOR = "#9CA3AF"
TEXT_COLOR = "#374151"
MUTED_COLOR = "#6B7280"
TITLE_COLOR = "#111827"

FONT_CANDIDATES = (
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
    "/usr/share/fonts/dejavu/DejaVuSans.ttf",
)
FONT_BOLD_CANDIDATES = (
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
    "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
)


# --------------------------------------------------------------------------
# Data loading
# --------------------------------------------------------------------------

def load_summary(path):
    """Return {(workload, size, implementation): wall_median_ms} for ok cells."""
    out = {}
    with open(path, newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            if row.get("status") != "ok":
                continue
            try:
                ms = float(row["wall_median_ms"])
            except (KeyError, TypeError, ValueError):
                continue
            out[(row["workload"], row["size"], row["implementation"])] = ms
    return out


def size_key(size):
    try:
        return (0, int(size), "")
    except ValueError:
        return (1, 0, size)


def pair_workloads(base, cand, implementation):
    """Pair base/candidate medians at the largest size per workload.

    Workloads keep their benchmark-suite order (CSV order). The startup
    workload is excluded: it has no size and measures process start, not
    compute.
    """
    by_wl = {}
    for (wl, size, impl), ms in base.items():
        if impl != implementation or wl == "startup" or not size:
            continue
        if (wl, size, implementation) not in cand:
            continue
        by_wl.setdefault(wl, {})[size] = ms
    records = []
    for wl, sizes in by_wl.items():
        size = max(sizes, key=size_key)
        b = sizes[size]
        c = cand[(wl, size, implementation)]
        records.append({
            "workload": wl,
            "size": size,
            "base_ms": b,
            "cand_ms": c,
            "reduction_pct": (b - c) / b * 100.0 if b else 0.0,
        })
    return records


# --------------------------------------------------------------------------
# Drawing primitives and renderers
# --------------------------------------------------------------------------

class Canvas:
    def __init__(self, width, height):
        self.width = width
        self.height = height
        self.prims = []

    def rect(self, x, y, w, h, fill, stroke=None, stroke_width=1.0):
        self.prims.append(("rect", x, y, w, h, fill, stroke, stroke_width))

    def line(self, x1, y1, x2, y2, color, width=1.0, dash=None):
        self.prims.append(("line", x1, y1, x2, y2, color, width, dash))

    def text(self, x, y, s, size, color, anchor="start", bold=False):
        self.prims.append(("text", x, y, s, size, color, anchor, bold))


def render_svg(canvas, path):
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{canvas.width}" '
        f'height="{canvas.height}" viewBox="0 0 {canvas.width} {canvas.height}" '
        f'font-family="DejaVu Sans, Arial, sans-serif">',
        f'<rect width="{canvas.width}" height="{canvas.height}" fill="white"/>',
    ]
    for p in canvas.prims:
        if p[0] == "rect":
            _, x, y, w, h, fill, stroke, sw = p
            s = (f'<rect x="{x:.2f}" y="{y:.2f}" width="{max(w, 0.0):.2f}" '
                 f'height="{max(h, 0.0):.2f}" fill="{fill}"')
            if stroke:
                s += f' stroke="{stroke}" stroke-width="{sw:.2f}"'
            parts.append(s + "/>")
        elif p[0] == "line":
            _, x1, y1, x2, y2, color, width, dash = p
            s = (f'<line x1="{x1:.2f}" y1="{y1:.2f}" x2="{x2:.2f}" y2="{y2:.2f}" '
                 f'stroke="{color}" stroke-width="{width:.2f}"')
            if dash:
                s += f' stroke-dasharray="{dash}"'
            parts.append(s + "/>")
        else:
            _, x, y, s, size, color, anchor, bold = p
            weight = ' font-weight="bold"' if bold else ""
            parts.append(
                f'<text x="{x:.2f}" y="{y:.2f}" font-size="{size}" fill="{color}" '
                f'text-anchor="{anchor}"{weight}>{escape(s)}</text>'
            )
    parts.append("</svg>")
    Path(path).write_text("\n".join(parts), encoding="utf-8")


def _load_font(size, bold):
    from PIL import ImageFont
    candidates = FONT_BOLD_CANDIDATES if bold else FONT_CANDIDATES
    for path in candidates:
        if Path(path).exists():
            return ImageFont.truetype(path, size)
    return ImageFont.load_default(size)


def _dashed_line(d, x1, y1, x2, y2, color, width, dash, scale):
    seg = [float(t) * scale for t in dash.split(",") if t.strip()]
    total = sum(seg)
    dx, dy = x2 - x1, y2 - y1
    length = math.hypot(dx, dy)
    if length == 0 or total <= 0:
        d.line([x1 * scale, y1 * scale, x2 * scale, y2 * scale],
               fill=color, width=max(1, int(width * scale)))
        return
    ux, uy = dx / length, dy / length
    t = 0.0
    drawing = True
    i = 0
    while t < length:
        seglen = seg[i % len(seg)]
        end = min(t + seglen, length)
        if drawing and seglen > 0:
            d.line([(x1 + ux * t) * scale, (y1 + uy * t) * scale,
                    (x1 + ux * end) * scale, (y1 + uy * end) * scale],
                   fill=color, width=max(1, int(width * scale)))
        t += seglen
        drawing = not drawing
        i += 1


def render_png(canvas, path, scale=2):
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        print("warning: Pillow not available; skipping PNG output",
              file=sys.stderr)
        return False
    img = Image.new("RGB", (canvas.width * scale, canvas.height * scale),
                    "white")
    d = ImageDraw.Draw(img)
    anchors = {"start": "ls", "middle": "ms", "end": "rs"}
    for p in canvas.prims:
        if p[0] == "rect":
            _, x, y, w, h, fill, stroke, sw = p
            d.rectangle([x * scale, y * scale,
                         (x + max(w, 0.0)) * scale, (y + max(h, 0.0)) * scale],
                        fill=fill, outline=stroke,
                        width=max(1, int(sw * scale)) if stroke else 0)
        elif p[0] == "line":
            _, x1, y1, x2, y2, color, width, dash = p
            if dash:
                _dashed_line(d, x1, y1, x2, y2, color, width, dash, scale)
            else:
                d.line([x1 * scale, y1 * scale, x2 * scale, y2 * scale],
                       fill=color, width=max(1, int(width * scale)))
        else:
            _, x, y, s, size, color, anchor, bold = p
            font = _load_font(int(round(size * scale)), bold)
            d.text((x * scale, y * scale), s, font=font, fill=color,
                   anchor=anchors[anchor])
    img.save(path)
    return True


def text_width(s, size):
    """Approximate rendered text width for layout (DejaVu Sans average)."""
    return len(s) * size * 0.58


def draw_legend(c, x, y, items, size=12):
    cx = x
    for color, label in items:
        c.rect(cx, y, 14, 14, color)
        c.text(cx + 20, y + 11.5, label, size, TEXT_COLOR)
        cx += 20 + text_width(label, size) + 28


def nice_step(target):
    for s in (1, 2, 5, 10, 20, 25, 50, 100, 200, 250, 500, 1000, 2000,
              2500, 5000, 10000):
        if target / s <= 9:
            return s
    return 20000


# --------------------------------------------------------------------------
# Chart 1: grouped bar chart of median wall time
# --------------------------------------------------------------------------

def build_time_chart(records, base_label, cand_label, title, subtitle):
    w, h = 1600, 640
    left, right, top, bottom = 90, 30, 96, 90
    plot_w = w - left - right
    plot_h = h - top - bottom
    c = Canvas(w, h)
    c.text(w / 2, 36, title, 20, TITLE_COLOR, "middle", bold=True)
    c.text(w / 2, 60, subtitle, 13, MUTED_COLOR, "middle")
    draw_legend(c, left, 72, [(BASE_COLOR, base_label),
                              (CAND_COLOR, cand_label)])

    vmax = max(max(r["base_ms"], r["cand_ms"]) for r in records)
    step = nice_step(vmax * 1.1)
    ymax = math.ceil(vmax * 1.1 / step) * step

    def y(v):
        return top + plot_h * (1.0 - v / ymax)

    y0 = y(0.0)
    v = 0.0
    while v <= ymax + 1e-9:
        c.line(left, y(v), left + plot_w, y(v), GRID_COLOR, 1.0)
        c.text(left - 10, y(v) + 4, f"{v:.0f}", 11, MUTED_COLOR, "end")
        v += step
    c.line(left, y0, left + plot_w, y0, AXIS_COLOR, 1.5)
    c.line(left, top, left, y0, AXIS_COLOR, 1.0)
    c.text(left - 10, top - 14, "ms", 11, MUTED_COLOR, "end")

    n = len(records)
    group_w = plot_w / n
    bar_w = group_w * 0.34
    gap = group_w * 0.08
    pair_w = 2 * bar_w + gap
    for i, r in enumerate(records):
        gx = left + i * group_w
        bx = gx + (group_w - pair_w) / 2
        cx = bx + bar_w + gap
        yb, yc = y(r["base_ms"]), y(r["cand_ms"])
        c.rect(bx, yb, bar_w, y0 - yb, BASE_COLOR)
        c.rect(cx, yc, bar_w, y0 - yc, CAND_COLOR)
        c.text(bx + bar_w / 2, yb - 6, f"{r['base_ms']:.1f}", 10,
               TEXT_COLOR, "middle")
        c.text(cx + bar_w / 2, yc - 6, f"{r['cand_ms']:.1f}", 10,
               TEXT_COLOR, "middle")
        c.text(gx + group_w / 2, y0 + 22, r["workload"], 11, TEXT_COLOR,
               "middle")
        c.text(gx + group_w / 2, y0 + 38, r["size"], 10, MUTED_COLOR,
               "middle")
    return c


# --------------------------------------------------------------------------
# Chart 2: horizontal bar chart of runtime reduction
# --------------------------------------------------------------------------

def build_reduction_chart(series, title, subtitle):
    """series: list of (label, color, records sorted by reduction desc)."""
    w, h = 1200, 800
    left, right, top, bottom = 175, 100, 104, 56
    plot_w = w - left - right
    plot_h = h - top - bottom
    c = Canvas(w, h)
    c.text(w / 2, 36, title, 20, TITLE_COLOR, "middle", bold=True)
    c.text(w / 2, 60, subtitle, 13, MUTED_COLOR, "middle")
    draw_legend(c, left, 74, [(color, label) for label, color, _ in series])

    all_vals = [r["reduction_pct"] for _, _, recs in series for r in recs]
    xmin = math.floor(min(all_vals) / 10) * 10
    if xmin > -10:
        xmin = -10
    xmax = math.ceil(max(all_vals) / 10) * 10
    if xmax < 100:
        xmax = 100

    def x(v):
        return left + plot_w * (v - xmin) / (xmax - xmin)

    records = series[0][2]
    n = len(records)
    row_h = plot_h / n
    bar_h = row_h * 0.30
    gap = 3.0

    v = float(math.ceil(xmin / 20) * 20)
    while v <= xmax + 1e-9:
        if abs(v) > 1e-9:
            c.line(x(v), top, x(v), top + plot_h, GRID_COLOR, 1.0)
        c.text(x(v), top + plot_h + 22, f"{v:.0f}%", 11, MUTED_COLOR,
               "middle")
        v += 20
    c.line(x(0), top, x(0), top + plot_h, AXIS_COLOR, 1.5, dash="6,4")
    c.line(left, top + plot_h, left + plot_w, top + plot_h, AXIS_COLOR, 1.5)

    for i, r in enumerate(records):
        row_c = top + i * row_h + row_h / 2
        c.text(left - 12, row_c + 4, f"{r['workload']} {r['size']}", 12,
               TEXT_COLOR, "end")
        for j, (_, color, recs) in enumerate(series):
            val = recs[i]["reduction_pct"]
            by = row_c - (len(series) * bar_h + (len(series) - 1) * gap) / 2 \
                + j * (bar_h + gap)
            x0, x1 = x(0.0), x(val)
            bx, bw = min(x0, x1), abs(x1 - x0)
            c.rect(bx, by, bw, bar_h, color)
            if val >= 0:
                c.text(x1 + 6, by + bar_h - 2.5, f"{val:.1f}%", 11,
                       TEXT_COLOR, "start")
            else:
                c.text(x1 - 6, by + bar_h - 2.5, f"{val:.1f}%", 11,
                       TEXT_COLOR, "end")
    return c


# --------------------------------------------------------------------------
# Main
# --------------------------------------------------------------------------

def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--base", required=True,
                    help="baseline summary CSV (tools/benchmark_suite.py output)")
    ap.add_argument("--candidate", required=True,
                    help="candidate summary CSV")
    ap.add_argument("--base-label", default="baseline")
    ap.add_argument("--candidate-label", default="candidate")
    ap.add_argument("--output-dir", required=True)
    ap.add_argument("--stem", default="ab")
    ap.add_argument("--title", default=None,
                    help="chart title prefix (default: derived from labels)")
    args = ap.parse_args(argv)

    base = load_summary(args.base)
    cand = load_summary(args.candidate)
    bb = pair_workloads(base, cand, "bluebird")
    vm = pair_workloads(base, cand, "bbvm")
    if not bb:
        raise SystemExit("no paired bluebird cells found")

    out = Path(args.output_dir)
    out.mkdir(parents=True, exist_ok=True)
    title = args.title or "Baseline vs candidate"
    subtitle = ("median wall time, largest size per workload, "
                "5 rounds, CPU affinity 4")

    charts = [
        (f"{args.stem}-median-ms",
         build_time_chart(bb, args.base_label, args.candidate_label,
                          title, subtitle)),
        (f"{args.stem}-reduction",
         build_reduction_chart(
             [(label, color, sorted(recs, key=lambda r: -r["reduction_pct"]))
              for label, color, recs in (
                  ("BlueBird source", BASE_COLOR, bb),
                  ("BBVM", BBVM_COLOR, vm))
              if recs],
             f"Runtime reduction vs {args.base_label}",
             "positive = faster; median wall time, largest size per workload")),
    ]

    for stem, canvas in charts:
        svg_path = out / f"{stem}.svg"
        render_svg(canvas, svg_path)
        png_path = out / f"{stem}.png"
        ok = render_png(canvas, png_path)
        print(f"wrote {svg_path}" + (f" and {png_path}" if ok else ""))

    print()
    print(f"{'workload':<16}{'size':>8}{'base ms':>10}{'cand ms':>10}"
          f"{'reduction':>11}{'speedup':>9}")
    for r in bb:
        speedup = r["base_ms"] / r["cand_ms"] if r["cand_ms"] else float("inf")
        print(f"{r['workload']:<16}{r['size']:>8}{r['base_ms']:>10.2f}"
              f"{r['cand_ms']:>10.2f}{r['reduction_pct']:>10.1f}%"
              f"{speedup:>8.2f}x")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())