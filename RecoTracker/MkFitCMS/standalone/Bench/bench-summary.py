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
import json
import os
import sys
from collections import defaultdict


def load(paths):
    runs = []
    for p in paths:
        files = [os.path.join(p, f) for f in sorted(os.listdir(p)) if f.endswith(".json")] if os.path.isdir(p) else [p]
        for f in files:
            with open(f) as fh:
                j = json.load(fh)
            if j.get("format") != "mkfit-benchmark-1":
                continue
            r, b, res = j["run"], j["build"], j["result"]
            n = r["events"]
            runs.append({
                "host": j["host"]["name"].split(".")[0],
                "cpu": j["host"]["cpu"],
                "build": "%s/%d%s" % (b["isa"], b["mpt_size"], "" if b["intrinsics"] else "/noint"),
                "isa": b["isa"], "mpt": b["mpt_size"], "intr": b["intrinsics"],
                "builder": {"mimi-v2p2": "v2p2", "mimi": "v2"}.get(r["builder"], r["builder"]),
                "thr": r["threads"], "eif": r["events_in_flight"], "n": n,
                "build_ms": 1000 * res["build_s_after_first_event"] / max(n - 1, 1),
                "loop_ms": 1000 * res["event_loop_s_per_event"],
                "load": j["host"]["loadavg_start"].split()[0],
                "file": os.path.basename(f),
            })
    return runs


def table(title, header, rows):
    print("\n" + title)
    print("| " + " | ".join(header) + " |")
    print("|" + "|".join("---" for _ in header) + "|")
    for r in rows:
        print("| " + " | ".join(str(x) for x in r) + " |")


def main():
    runs = load(sys.argv[1:] or ["."])
    by_host = defaultdict(list)
    for r in runs:
        by_host[r["host"]].append(r)
    for host, rs in sorted(by_host.items()):
        print("\n## %s (%s), %d runs" % (host, rs[0]["cpu"], len(rs)))
        builders = sorted({r["builder"] for r in rs})

        # Vector units: one thread, one event in flight.
        # Of each build, the runs with the most common event count (the scans' -n).
        single = [r for r in rs if r["thr"] == 1 and r["eif"] == 1]
        if single:
            nmode = max({r["n"] for r in single}, key=lambda n: sum(r["n"] == n for r in single))
            single = [r for r in single if r["n"] == nmode]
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

        # Threads: one event in flight, the same build.
        rows = []
        for bl in builders:
            for bd, n in sorted({(r["build"], r["n"]) for r in rs if r["builder"] == bl and r["eif"] == 1}):
                sel = sorted((r for r in rs if r["builder"] == bl and r["build"] == bd and r["eif"] == 1 and r["n"] == n),
                             key=lambda r: r["thr"])
                if len({r["thr"] for r in sel}) < 2:
                    continue
                one = next((x for x in sel if x["thr"] == 1), None)
                for r in sel:
                    s = one["build_ms"] / r["build_ms"] if one else float("nan")
                    p = (1 - 1 / s) / (1 - 1 / r["thr"]) if one and r["thr"] > 1 else float("nan")
                    rows.append([bl, bd, n, r["thr"], "%.1f" % r["build_ms"], "%.2f" % s, "%.2f" % (s / r["thr"]),
                                 "%.3f" % p if r["thr"] > 1 else "", r["load"]])
        if rows:
            table("Threads (1 event in flight)",
                  ["builder", "build", "events", "threads", "build ms/ev", "speedup", "efficiency", "Amdahl p", "load"], rows)

        # Events in flight: the same build and threads.
        rows = []
        for bl in builders:
            keys = {(r["build"], r["thr"], r["n"]) for r in rs if r["builder"] == bl and r["eif"] > 1}
            for bd, t, n in sorted(keys):
                sel = sorted((r for r in rs if r["builder"] == bl and r["build"] == bd and r["thr"] == t and r["n"] == n),
                             key=lambda r: r["eif"])
                one = next((x for x in sel if x["eif"] == 1), None)
                for r in sel:
                    s = one["loop_ms"] / r["loop_ms"] if one else float("nan")
                    rows.append([bl, bd, t, r["eif"], r["n"], "%.1f" % r["loop_ms"], "%.2f" % s, r["load"]])
        if rows:
            table("Events in flight",
                  ["builder", "build", "threads", "in flight", "events", "loop ms/ev", "speedup", "load"], rows)


if __name__ == "__main__":
    main()
