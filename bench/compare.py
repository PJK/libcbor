#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
# SPDX-License-Identifier: MIT
"""Compares two libcbor_bench result files and prints a Markdown report.

Each input line is "case<TAB>metric<TAB>value". bench/compare.sh produces
them; see bench/README.md for what the metrics mean.
"""

import argparse
import sys

# Instruction count changes, in percent.
INSTRUCTIONS_FAIL = 1.0
INSTRUCTIONS_WARN = 0.3
# Library text size change that is worth a warning, in percent.
SIZE_WARN = 1.0

# Allocation and reallocation counts are exact: any increase is a regression.
COUNT_METRICS = ("allocs", "reallocs")
# Requested and peak bytes are exact too, but small increases are often an
# accepted cost of a struct change. They fail above BYTES_FAIL and warn above
# BYTES_WARN, in percent, so that a few bytes more per load (+0.01%) don't
# bury the changes that matter.
BYTE_METRICS = ("alloc_bytes", "peak_bytes")
BYTES_FAIL = 1.0
BYTES_WARN = 0.1
ALLOC_METRICS = COUNT_METRICS + BYTE_METRICS
# Native stack usage, in bytes rather than percent: what matters is whether it
# still fits the thread's stack, and most cases only use a few hundred bytes.
STACK_FAIL = 1024
STACK_WARN = 128
# Metrics whose changes are reported as differences instead of percentages.
ABSOLUTE_METRICS = COUNT_METRICS + ("stack_bytes",)
# Regressions listed individually; the per-routine tables have all of them.
MAX_LISTED = 15
# Metric order in the report. Unknown metrics follow, in file order.
METRIC_ORDER = ("instructions",) + ALLOC_METRICS + (
    "stack_bytes",
    "ns_min",
    "ns_median",
    "text_bytes",
)

REGRESSION, WARNING, IMPROVEMENT, SAME, INFO = range(5)
SYMBOLS = {
    REGRESSION: "❌",
    WARNING: "⚠️",
    IMPROVEMENT: "✅",
    SAME: "",
    INFO: "",
}


def read(path):
    results = {}
    with open(path, encoding="utf-8") as f:
        for number, line in enumerate(f, 1):
            line = line.rstrip("\n")
            if not line:
                continue
            fields = line.split("\t")
            if len(fields) != 3:
                sys.exit(f"{path}:{number}: expected 3 tab-separated fields")
            case, metric, value = fields
            results[(case, metric)] = float(value)
    return results


def percent(base, head):
    if base == head:
        return 0.0
    if base == 0:
        return float("inf")
    return (head - base) / base * 100


def classify(metric, base, head):
    change = percent(base, head)
    if metric == "instructions":
        if change > INSTRUCTIONS_FAIL:
            return REGRESSION
        if change > INSTRUCTIONS_WARN:
            return WARNING
        if change < -INSTRUCTIONS_WARN:
            return IMPROVEMENT
        return SAME
    if metric in COUNT_METRICS:
        if head > base:
            return REGRESSION
        if head < base:
            return IMPROVEMENT
        return SAME
    if metric in BYTE_METRICS:
        if change > BYTES_FAIL:
            return REGRESSION
        if change > BYTES_WARN:
            return WARNING
        if change < -BYTES_WARN:
            return IMPROVEMENT
        return SAME
    if metric == "stack_bytes":
        if head - base > STACK_FAIL:
            return REGRESSION
        if head - base > STACK_WARN:
            return WARNING
        if head - base < -STACK_WARN:
            return IMPROVEMENT
        return SAME
    if metric == "text_bytes":
        if change > SIZE_WARN:
            return WARNING
        return SAME
    # Wall-clock time is too noisy to judge automatically.
    return INFO


def fmt_value(value):
    if value == int(value):
        return f"{int(value):,}"
    return f"{value:,.1f}"


def fmt_change(metric, base, head):
    if base is None or head is None:
        return "n/a"
    if metric in ABSOLUTE_METRICS:
        return f"{int(head - base):+,}" if head != base else "0"
    change = percent(base, head)
    if change == 0:
        return "0%"
    if change == float("inf"):
        return "new"
    return f"{change:+.1f}%" if abs(change) >= 0.05 else f"{change:+.2f}%"


def markdown_table(header, align, rows):
    lines = [header, align] + rows
    return "\n".join("| " + " | ".join(cells) + " |" for cells in lines)


def matrix_cell(metric, rows):
    """Most severe status in one metric over a routine's cases, how many cases
    have it, and the range of the changes."""
    if not rows:
        return ""
    status = min(r[4] for r in rows)
    flag = ""
    if SYMBOLS[status]:
        flag = f"{SYMBOLS[status]} {sum(1 for r in rows if r[4] == status)}<br>"
    measured = [r for r in rows if r[2] is not None and r[3] is not None]
    if not measured:
        return f"{flag}n/a"
    if all(r[2] == r[3] for r in measured):
        return "="
    if metric in ABSOLUTE_METRICS:
        measured.sort(key=lambda r: r[3] - r[2])
    else:
        measured.sort(key=lambda r: percent(r[2], r[3]))
    low, high = (fmt_change(metric, r[2], r[3]) for r in (measured[0], measured[-1]))
    text = low if low == high else f"{low} … {high}"
    return f"{flag}{text}"


def matrix(routines, metrics, by_cell):
    return markdown_table(
        ["Routine", "Cases"] + metrics,
        ["---", "--:"] + ["---"] * len(metrics),
        [
            [f"`{routine}`", str(len(cases))]
            + [
                matrix_cell(m, [by_cell[c, m] for c in cases if (c, m) in by_cell])
                for m in metrics
            ]
            for routine, cases in routines.items()
        ],
    )


def routine_table(cases, metrics, by_cell):
    """All results of one routine: the head value, and the change if any."""
    rows = []
    for case in cases:
        cells = [f"`{case.split('/', 1)[-1]}`"]
        for metric in metrics:
            row = by_cell.get((case, metric))
            if row is None:
                cells.append("")
                continue
            _, _, base, head, status = row
            text = fmt_value(head) if head is not None else "—"
            if base != head:
                text += f" ({fmt_change(metric, base, head)}) {SYMBOLS[status]}"
            cells.append(text.strip())
        rows.append(cells)
    return markdown_table(
        ["Input"] + metrics, ["---"] + ["--:"] * len(metrics), rows
    )


def listed(rows):
    return markdown_table(
        ["Case", "Metric", "Base", "Head", "Change", ""],
        ["---", "---", "--:", "--:", "--:", ":-:"],
        [
            [
                f"`{case}`",
                metric,
                fmt_value(base) if base is not None else "—",
                fmt_value(head) if head is not None else "—",
                fmt_change(metric, base, head),
                SYMBOLS[status],
            ]
            for case, metric, base, head, status in rows
        ],
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base")
    parser.add_argument("head")
    parser.add_argument("--base-label", default="base")
    parser.add_argument("--head-label", default="head")
    parser.add_argument("--config", default="")
    parser.add_argument(
        "--fail",
        action="store_true",
        help="exit with status 1 if there is a regression",
    )
    args = parser.parse_args()

    base = read(args.base)
    head = read(args.head)
    keys = list(base) + [k for k in head if k not in base]
    metrics = sorted(
        {m for _, m in keys},
        key=lambda m: (METRIC_ORDER.index(m) if m in METRIC_ORDER else 99, m),
    )

    rows = []
    for metric in metrics:
        for case, m in keys:
            if m != metric:
                continue
            b = base.get((case, m))
            h = head.get((case, m))
            if b is None or h is None:
                status = WARNING
            else:
                status = classify(m, b, h)
            rows.append((case, m, b, h, status))

    counts = {s: sum(1 for r in rows if r[4] == s) for s in SYMBOLS}
    cases = len({r[0] for r in rows})
    print("## libcbor benchmark comparison\n")
    print(f"- Base: {args.base_label}")
    print(f"- Head: {args.head_label}")
    if args.config:
        print(f"- Configuration: {args.config}")
    print(
        f"- Thresholds: instructions ❌ above +{INSTRUCTIONS_FAIL}%, "
        f"⚠️ above +{INSTRUCTIONS_WARN}%; allocation counts ❌ on any increase; "
        f"allocated bytes ❌ above +{BYTES_FAIL}%, ⚠️ above +{BYTES_WARN}%; "
        f"stack ❌ above +{STACK_FAIL} bytes, ⚠️ above +{STACK_WARN}; "
        f"library size ⚠️ above +{SIZE_WARN}%; wall-clock time is not judged"
    )
    print()
    print(
        f"**{counts[REGRESSION]} regressions, {counts[WARNING]} warnings, "
        f"{counts[IMPROVEMENT]} improvements** across {cases} cases.\n"
    )

    library = [r for r in rows if r[0] == "library"]
    by_cell = {(r[0], r[1]): r for r in rows if r[0] != "library"}
    metrics = [m for m in metrics if any(key[1] == m for key in by_cell)]
    routines = {}
    for case in dict.fromkeys(case for case, _ in by_cell):
        routines.setdefault(case.split("/", 1)[0], []).append(case)

    print(matrix(routines, metrics, by_cell))
    print(
        "\nEach cell has the most severe status, the number of cases with it, "
        "and the smallest … largest change over all of the routine's cases. "
        "`=` means that nothing changed. Allocation counts and stack bytes are "
        "differences, the rest percentages.\n"
    )
    for _, metric, b, h, status in library:
        print(
            f"Library `{metric}`: {fmt_value(b) if b is not None else '—'} → "
            f"{fmt_value(h) if h is not None else '—'} "
            f"({fmt_change(metric, b, h)}) {SYMBOLS[status]}\n"
        )

    regressions = [r for r in rows if r[4] == REGRESSION]
    if regressions:
        # Largest first within each metric, in the order of the columns.
        regressions.sort(
            key=lambda r: (metrics.index(r[1]), -percent(r[2], r[3]))
        )
        shown = regressions[:MAX_LISTED]
        title = "Regressions"
        if len(shown) < len(regressions):
            title = f"First {len(shown)} of {len(regressions)} regressions"
        print(f"### {title}\n\n{listed(shown)}\n")

    print("### All results\n")
    for routine, cases in routines.items():
        cells = [by_cell[c, m] for c in cases for m in metrics if (c, m) in by_cell]
        tally = ", ".join(
            f"{n} {SYMBOLS[s]}"
            for s in (REGRESSION, WARNING, IMPROVEMENT)
            if (n := sum(1 for r in cells if r[4] == s))
        )
        print(
            f"<details><summary><code>{routine}</code>: "
            f"{tally or 'no changes above the thresholds'}</summary>\n"
        )
        print(routine_table(cases, metrics, by_cell))
        print("\n</details>\n")

    if args.fail and counts[REGRESSION]:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
