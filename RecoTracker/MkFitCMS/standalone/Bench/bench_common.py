"""Reading the JSON summaries of mkFit --benchmark-output, for bench-summary.py and bench-plots.py."""
import json
import os
from collections import Counter


def load(paths):
    """The runs of the given JSON files and directories of JSON files, one dict per run.

    build_ms: building time per event without the first event (with --build-mimi the forward search alone);
    loop_ms: event-loop time per event, reading and every step included.
    """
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


def by_host(runs):
    out = {}
    for r in runs:
        out.setdefault(r["host"], []).append(r)
    return dict(sorted(out.items()))


def single_thread(rs):
    """One thread, one event in flight, with the most common event count (the scans' -n)."""
    single = [r for r in rs if r["thr"] == 1 and r["eif"] == 1]
    if not single:
        return []
    nmode = Counter(r["n"] for r in single).most_common(1)[0][0]
    return [r for r in single if r["n"] == nmode]


def thread_scans(rs, builder):
    """{(build, events): runs sorted by threads} for the groups with one event in flight and at least two thread
    counts."""
    out = {}
    for bd, n in sorted({(r["build"], r["n"]) for r in rs if r["builder"] == builder and r["eif"] == 1}):
        sel = sorted((r for r in rs if r["builder"] == builder and r["build"] == bd and r["eif"] == 1 and r["n"] == n),
                     key=lambda r: r["thr"])
        if len({r["thr"] for r in sel}) >= 2:
            out[(bd, n)] = sel
    return out


def meif_scans(rs, builder):
    """{(build, threads, events): runs sorted by events in flight} for the groups with more than one in flight."""
    out = {}
    for bd, t, n in sorted({(r["build"], r["thr"], r["n"]) for r in rs if r["builder"] == builder and r["eif"] > 1}):
        out[(bd, t, n)] = sorted((r for r in rs if r["builder"] == builder and r["build"] == bd and r["thr"] == t
                                  and r["n"] == n), key=lambda r: r["eif"])
    return out
