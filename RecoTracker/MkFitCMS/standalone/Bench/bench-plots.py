#!/usr/bin/env python3
"""Plots of the JSON summaries of mkFit --benchmark-output (bench-scan.sh), with matplotlib.

  usage: bench-plots.py [-o <outdir>] <json files or directories> ...

Per host, in <outdir> (default: the current directory):
  <host>-vector.png   one thread, one event in flight: building time per event against MPT_SIZE (the builds without
                      intrinsics), and the builds of each instruction set at their native width
  <host>-threads.png  one event in flight: building time per event and speedup against threads, with the ideal line
  <host>-meif.png     all threads: event-loop time per event and speedup against events in flight
With several hosts also hosts-threads.png, the thread speedup of every host; and every plot in bench-plots.pdf.
"Building" is the forward search alone (what --build-mimi times); see bench-summary.py.
"""
import argparse
import os
import sys

sys.dont_write_bytecode = True  # no __pycache__ next to the scripts
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bench_common import by_host, load, meif_scans, single_thread, thread_scans  # noqa: E402

import matplotlib  # noqa: E402

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.backends.backend_pdf import PdfPages  # noqa: E402

COLORS = {"v2p2": "tab:blue", "v2": "tab:orange"}
MARKERS = {"v2p2": "o", "v2": "s"}


GFMT = matplotlib.ticker.FuncFormatter(lambda v, _: "%g" % v)


def log2_axis(ax, values):
    ax.set_xscale("log", base=2)
    ax.set_xticks(sorted(set(values)))
    ax.get_xaxis().set_major_formatter(GFMT)
    ax.get_xaxis().set_minor_locator(matplotlib.ticker.NullLocator())


def log_y_125(ax):
    """A logarithmic y axis labelled at 1, 2, 5 times the powers of ten."""
    ax.set_yscale("log")
    ax.get_yaxis().set_major_locator(matplotlib.ticker.LogLocator(base=10, subs=(1.0, 2.0, 5.0)))
    ax.get_yaxis().set_major_formatter(GFMT)
    ax.get_yaxis().set_minor_locator(matplotlib.ticker.NullLocator())


def log2_y(ax):
    ax.set_yscale("log", base=2)
    ax.get_yaxis().set_major_formatter(GFMT)
    ax.get_yaxis().set_minor_locator(matplotlib.ticker.NullLocator())


def title(fig, host, rs, what):
    fig.suptitle("%s (%s): %s" % (host, rs[0]["cpu"], what), fontsize=10)


def plot_vector(host, rs):
    single = single_thread(rs)
    if not single:
        return None
    fig, ax = plt.subplots(figsize=(7, 4.5))
    xs_all = []
    for bl in sorted({r["builder"] for r in single}):
        sel = [r for r in single if r["builder"] == bl]
        noint = sorted((r for r in sel if not r["intr"] and r["mpt"] >= 1), key=lambda r: r["mpt"])
        # The MPT_SIZE scan: the builds without intrinsics of the most frequent instruction set among them.
        if noint:
            isa = max({r["isa"] for r in noint}, key=lambda i: sum(r["isa"] == i for r in noint))
            scan = [r for r in noint if r["isa"] == isa]
            ax.plot([r["mpt"] for r in scan], [r["build_ms"] for r in scan], marker=MARKERS.get(bl, "o"),
                    color=COLORS.get(bl), label="%s, %s, MPT_SIZE scan, no intrinsics" % (bl, isa))
            xs_all += [r["mpt"] for r in scan]
        native = [r for r in sel if r["intr"] or r["isa"].startswith("sse")]
        for r in native:
            ax.plot([r["mpt"]], [r["build_ms"]], marker="*", markersize=11, linestyle="none", color=COLORS.get(bl))
            ax.annotate(r["isa"], (r["mpt"], r["build_ms"]), textcoords="offset points", xytext=(6, 3), fontsize=8,
                        color=COLORS.get(bl))
            xs_all.append(r["mpt"])
    log2_axis(ax, xs_all)
    ax.set_xlabel("MPT_SIZE (Matriplex width)")
    ax.set_ylabel("forward search, ms per event")
    ax.set_ylim(bottom=0)
    ax.grid(alpha=0.3)
    ax.legend(fontsize=8, title="* = native width of each instruction set, with intrinsics", title_fontsize=8)
    title(fig, host, rs, "vector width, 1 thread")
    fig.tight_layout()
    return fig


def plot_threads(host, rs):
    scans = {bl: thread_scans(rs, bl) for bl in sorted({r["builder"] for r in rs})}
    if not any(scans.values()):
        return None
    fig, (a1, a2) = plt.subplots(1, 2, figsize=(11, 4.5))
    xs = []
    for bl, groups in scans.items():
        for (bd, n), sel in groups.items():
            t = [r["thr"] for r in sel]
            ms = [r["build_ms"] for r in sel]
            one = next((r["build_ms"] for r in sel if r["thr"] == 1), None)
            lab = "%s, %s, %d events" % (bl, bd, n)
            a1.plot(t, ms, marker=MARKERS.get(bl, "o"), color=COLORS.get(bl), label=lab)
            if one:
                a2.plot(t, [one / m for m in ms], marker=MARKERS.get(bl, "o"), color=COLORS.get(bl), label=lab)
            xs += t
    for a in (a1, a2):
        log2_axis(a, xs)
        a.set_xlabel("threads (1 event in flight)")
        a.grid(alpha=0.3)
    log_y_125(a1)
    a1.set_ylabel("forward search, ms per event")
    a2.plot(sorted(set(xs)), sorted(set(xs)), linestyle="--", color="grey", label="ideal")
    log2_y(a2)
    a2.set_ylabel("speedup against 1 thread")
    a2.legend(fontsize=8)
    title(fig, host, rs, "threads")
    fig.tight_layout()
    return fig


def plot_meif(host, rs):
    scans = {bl: meif_scans(rs, bl) for bl in sorted({r["builder"] for r in rs})}
    if not any(scans.values()):
        return None
    fig, (a1, a2) = plt.subplots(1, 2, figsize=(11, 4.5))
    xs = []
    for bl, groups in scans.items():
        for (bd, t, n), sel in groups.items():
            e = [r["eif"] for r in sel]
            ms = [r["loop_ms"] for r in sel]
            one = next((r["loop_ms"] for r in sel if r["eif"] == 1), None)
            lab = "%s, %s, %d threads, %d events" % (bl, bd, t, n)
            a1.plot(e, ms, marker=MARKERS.get(bl, "o"), color=COLORS.get(bl), label=lab)
            if one:
                a2.plot(e, [one / m for m in ms], marker=MARKERS.get(bl, "o"), color=COLORS.get(bl), label=lab)
            xs += e
    for a in (a1, a2):
        log2_axis(a, xs)
        a.set_xlabel("events in flight")
        a.grid(alpha=0.3)
    a1.set_ylabel("event loop, ms per event")
    a1.set_ylim(bottom=0)
    a2.set_ylabel("speedup against 1 event in flight")
    a2.set_ylim(bottom=0)
    a2.legend(fontsize=8)
    title(fig, host, rs, "events in flight")
    fig.tight_layout()
    return fig


def plot_hosts(hosts):
    fig, ax = plt.subplots(figsize=(8, 5))
    xs = []
    styles = ["-", "--", ":", "-."]
    for k, (host, rs) in enumerate(hosts.items()):
        for bl in sorted({r["builder"] for r in rs}):
            groups = thread_scans(rs, bl)
            if not groups:
                continue
            # The longest thread scan of this builder on this host.
            (bd, n), sel = max(groups.items(), key=lambda kv: len(kv[1]))
            one = next((r["build_ms"] for r in sel if r["thr"] == 1), None)
            if not one:
                continue
            t = [r["thr"] for r in sel]
            ax.plot(t, [one / r["build_ms"] for r in sel], marker=MARKERS.get(bl, "o"), color=COLORS.get(bl),
                    linestyle=styles[k % len(styles)], label="%s %s (%s)" % (host, bl, bd))
            xs += t
    if not xs:
        plt.close(fig)
        return None
    log2_axis(ax, xs)
    ax.plot(sorted(set(xs)), sorted(set(xs)), color="grey", linestyle="--", linewidth=0.8, label="ideal")
    log2_y(ax)
    ax.set_xlabel("threads (1 event in flight)")
    ax.set_ylabel("forward search speedup against 1 thread")
    ax.grid(alpha=0.3)
    ax.legend(fontsize=8)
    fig.suptitle("Thread scaling of the forward search, all hosts", fontsize=10)
    fig.tight_layout()
    return fig


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--outdir", default=".")
    ap.add_argument("paths", nargs="+")
    args = ap.parse_args()
    os.makedirs(args.outdir, exist_ok=True)
    hosts = by_host(load(args.paths))
    figs = []
    for host, rs in hosts.items():
        for what, f in (("vector", plot_vector), ("threads", plot_threads), ("meif", plot_meif)):
            fig = f(host, rs)
            if fig is not None:
                figs.append(("%s-%s.png" % (host, what), fig))
    if len(hosts) > 1:
        fig = plot_hosts(hosts)
        if fig is not None:
            figs.append(("hosts-threads.png", fig))
    with PdfPages(os.path.join(args.outdir, "bench-plots.pdf")) as pdf:
        for name, fig in figs:
            fig.savefig(os.path.join(args.outdir, name), dpi=110)
            pdf.savefig(fig)
            plt.close(fig)
    print("bench-plots: %d plots in %s (PNG files and bench-plots.pdf)" % (len(figs), args.outdir))


if __name__ == "__main__":
    main()
