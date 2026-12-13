#!/usr/bin/env python3
"""Tabulate the JSON summaries of mkFit --benchmark-output (bench-scan.sh) per host.

  usage: bench-summary.py <json files or directories> ...

"Building" is the forward search alone (what --build-mimi times), per event, without the first event (warm-up); the
event-loop time per event is the whole loop, reading the event and every step included, divided by the number of
events.
  - vector units: one thread, one event in flight, every build; speedup against the MPT_SIZE 1 build, else against
    the first row
  - threads: one event in flight; speedup against one thread, efficiency = speedup / threads, and the parallel
    fraction p by Amdahl's law, p = (1 - 1/S) / (1 - 1/N)
  - events in flight: the same number of threads; event-loop time per event and its speedup against one event in
    flight
"""
import os
import sys

sys.dont_write_bytecode = True  # no __pycache__ next to the scripts
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bench_common import by_host, load, meif_scans, single_thread, thread_scans  # noqa: E402


def table(title, header, rows):
    print("\n" + title)
    print("| " + " | ".join(header) + " |")
    print("|" + "|".join("---" for _ in header) + "|")
    for r in rows:
        print("| " + " | ".join(str(x) for x in r) + " |")


def main():
    for host, rs in by_host(load(sys.argv[1:] or ["."])).items():
        print("\n## %s (%s), %d runs" % (host, rs[0]["cpu"], len(rs)))
        builders = sorted({r["builder"] for r in rs})

        single = single_thread(rs)
        rows = []
        for bl in builders:
            sel = sorted((r for r in single if r["builder"] == bl), key=lambda r: (r["isa"], not r["intr"], r["mpt"]))
            for r in sel:
                ref = next((x for x in sel if x["mpt"] == 1), sel[0])
                rows.append([bl, r["build"], "%.1f" % r["build_ms"], "%.2f" % (ref["build_ms"] / r["build_ms"]),
                             "%.1f" % r["loop_ms"], r["load"]])
        if rows:
            table("Vector units (1 thread, 1 event in flight)",
                  ["builder", "build (isa/MPT_SIZE)", "build ms/ev", "speedup", "loop ms/ev", "load"], rows)

        rows = []
        for bl in builders:
            for (bd, n), sel in thread_scans(rs, bl).items():
                one = next((x for x in sel if x["thr"] == 1), None)
                for r in sel:
                    s = one["build_ms"] / r["build_ms"] if one else float("nan")
                    p = (1 - 1 / s) / (1 - 1 / r["thr"]) if one and r["thr"] > 1 else float("nan")
                    rows.append([bl, bd, n, r["thr"], "%.1f" % r["build_ms"], "%.2f" % s, "%.2f" % (s / r["thr"]),
                                 "%.3f" % p if r["thr"] > 1 else "", r["load"]])
        if rows:
            table("Threads (1 event in flight)",
                  ["builder", "build", "events", "threads", "build ms/ev", "speedup", "efficiency", "Amdahl p", "load"],
                  rows)

        rows = []
        for bl in builders:
            for (bd, t, n), sel in meif_scans(rs, bl).items():
                one = next((x for x in sel if x["eif"] == 1), None)
                for r in sel:
                    s = one["loop_ms"] / r["loop_ms"] if one else float("nan")
                    rows.append([bl, bd, t, r["eif"], r["n"], "%.1f" % r["loop_ms"], "%.2f" % s, r["load"]])
        if rows:
            table("Events in flight",
                  ["builder", "build", "threads", "in flight", "events", "loop ms/ev", "speedup", "load"], rows)


if __name__ == "__main__":
    main()
