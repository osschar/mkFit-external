"""Reading the JSON summaries of mkFit --benchmark-output, for bench-summary.py and bench-plots.py."""
import json
import os
import statistics
from collections import Counter


def load(paths, combine=True):
    """The runs of the given JSON files and directories of JSON files, one dict per point.

    build_ms: building time per event without the first event (with --build-mimi the forward search alone);
    loop_ms: event-loop time per event, reading and every step included.
    With combine, the runs of one point (bench-scan.sh -r: same host, build, builder, threads, events in flight and
    events) become one dict: build_ms and loop_ms are their medians, <key>_min and <key>_max their extremes, nrun
    their number and load the highest load among them.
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
                # The build's label, and the seeds per task when not the default 32 (they set how the work is split).
                "build": "%s/%d%s%s" % (b["isa"], b["mpt_size"], "" if b["intrinsics"] else "/noint",
                                        "" if r["seeds_per_task"] == 32 else "/spt%d" % r["seeds_per_task"]),
                "isa": b["isa"], "mpt": b["mpt_size"], "intr": b["intrinsics"],
                "builder": {"mimi-v2p2": "v2p2", "mimi": "v2"}.get(r["builder"], r["builder"]),
                "thr": r["threads"], "eif": r["events_in_flight"], "n": n,
                "build_ms": 1000 * res["build_s_after_first_event"] / max(n - 1, 1),
                "loop_ms": 1000 * res["event_loop_s_per_event"],
                "load": j["host"]["loadavg_start"].split()[0],
                "date": j["date"],
                "compiler": j["build"]["compiler"],
                "hw": j["host"]["hardware_threads"],
                "loop_over_file": j["run"].get("loop_over_file", False),
                "file": os.path.basename(f),
            })
    return combine_runs(runs) if combine else runs


def combine_runs(runs):
    """One dict per point; see load()."""
    groups = {}
    for r in runs:
        groups.setdefault((r["host"], r["build"], r["builder"], r["thr"], r["eif"], r["n"]), []).append(r)
    out = []
    for rs in groups.values():
        c = dict(rs[0])
        c["nrun"] = len(rs)
        for k in ("build_ms", "loop_ms"):
            v = sorted(x[k] for x in rs)
            c[k] = statistics.median(v)
            c[k + "_min"], c[k + "_max"] = v[0], v[-1]
        c["load"] = max((x["load"] for x in rs), key=float)
        out.append(c)
    return out


def spread(r, key):
    """(max - min) / median of a combined point, in percent; None for a single run."""
    if r.get("nrun", 1) < 2:
        return None
    return 100 * (r[key + "_max"] - r[key + "_min"]) / r[key]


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
