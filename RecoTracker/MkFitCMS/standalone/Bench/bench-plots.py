#!/usr/bin/env python3
"""Plots of the JSON summaries of mkFit --benchmark-output (bench-scan.sh): PNG and PDF with matplotlib, and on
request the same plots as ROOT graphs and as a page that draws them with JSROOT.

  usage: bench-plots.py [-o <outdir>] [--bench-root <file.root>] [--bench-html <file.html>] <json files or dirs> ...

Per host, in <outdir> (default: the current directory):
  <host>-vector.png   one thread, one event in flight: building time per event against MPT_SIZE (the builds without
                      intrinsics), and the builds of each instruction set at their native width
  <host>-threads.png  one event in flight: building time per event and speedup against threads, with the ideal line
  <host>-meif.png     all threads: event-loop time per event and speedup against events in flight
With several hosts also hosts-threads.png, the thread speedup of every host; and every plot in bench-plots.pdf.
--bench-root writes the curves of every plot as TGraphAsymmErrors, one TMultiGraph per panel, named
<plot>_<panel>. --bench-html writes a page with the same graphs embedded and drawn by JSROOT (from root.cern, or
from --bench-jsroot <url>), with the hosts, builds and dates of the runs and a line of numbers under each plot. Both
need PyROOT.
"Building" is the forward search alone (what --build-mimi times); see bench-summary.py. A point with several runs
(bench-scan.sh -r) is drawn at their median, with a bar from the lowest to the highest run; the speedup bar is that
of the point alone, the reference point's spread is not in it.

Styles: with one scan per builder in a plot the colour is the builder's (v2p2 blue, V2 red); with several hosts or
scans the colour is the host's or the scan's and the builder is the marker and the line style. The marker of a
native-width build in the vector plot is its instruction set's.
"""
import argparse
import html
import json
import os
import sys

sys.dont_write_bytecode = True  # no __pycache__ next to the scripts
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bench_common import by_host, load, meif_scans, single_thread, thread_scans  # noqa: E402

import matplotlib  # noqa: E402

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.backends.backend_pdf import PdfPages  # noqa: E402

JSROOT_URL = "https://root.cern/js/7.12.0/build/jsroot.js"

# ROOT colour indices and their CSS twins, in the order they are given out: kBlue+1, kRed+1, kGreen+2, kMagenta+1,
# kOrange+7, kCyan+2, kViolet+2, kBlack.
PALETTE = [(601, "#0000cc"), (633, "#cc0000"), (418, "#009900"), (617, "#cc00cc"), (807, "#ff6600"),
           (434, "#009999"), (882, "#6600cc"), (1, "#000000")]
GREY = (921, "#999999")
NAMES = {"v2p2": "v2p2", "v2": "V2"}
BUILDER_MARKER = {"v2p2": 20, "v2": 21}  # ROOT markers: full circle, full square
BUILDER_LINE = {"v2p2": 1, "v2": 2}  # ROOT line styles: solid, dashed
OTHER_MARKERS = [22, 23, 33, 34]
ISA_MARKER = {"sse4.2": 23, "sse3": 23, "avx": 22, "avx2": 33, "avx512": 29}
MPL_MARKER = {20: "o", 21: "s", 22: "^", 23: "v", 33: "D", 29: "*", 34: "P"}
MPL_LINE = {1: "-", 2: "--", 3: ":", 4: "-."}


def builders(rs):
    """The builders of the runs, v2p2 and V2 first."""
    order = list(NAMES)
    return sorted({r["builder"] for r in rs}, key=lambda b: (order.index(b) if b in order else len(order), b))


def ident(s):
    return "".join(c if c.isalnum() else "_" for c in s)


# ---------------------------------------------------------------------------------------------------------------------
# What is plotted: a plot is a list of panels, a panel a list of series, from which matplotlib, ROOT and the page draw.

def series(name, label, builder, group, xs, rs, key, one=None, line=True):
    """A series of rs[key] against xs; with one, the speedup one / rs[key]. Errors from the spread of repeated runs."""
    if one is None:
        ys = [r[key] for r in rs]
        lo = [r[key] - r.get(key + "_min", r[key]) for r in rs]
        hi = [r.get(key + "_max", r[key]) - r[key] for r in rs]
    else:
        ys = [one / r[key] for r in rs]
        lo = [y - one / r.get(key + "_max", r[key]) for y, r in zip(ys, rs)]
        hi = [one / r.get(key + "_min", r[key]) - y for y, r in zip(ys, rs)]
    return {"name": ident(name), "label": label, "builder": builder, "group": group, "xs": list(xs), "ys": ys,
            "lo": lo, "hi": hi, "line": line, "marker": None}


def ideal(xs):
    v = sorted(set(xs))
    return {"name": "ideal", "label": "ideal", "builder": None, "group": None, "xs": v, "ys": v, "lo": [0] * len(v),
            "hi": [0] * len(v), "line": True, "marker": None, "style": (GREY, 0, 2)}


def panel(xlabel, ylabel, ss, ylog=0, ymin0=False):
    return {"xlabel": xlabel, "ylabel": ylabel, "series": ss, "ylog": ylog, "ymin0": ymin0}


def spec_vector(host, rs):
    single = single_thread(rs)
    if not single:
        return None
    ss = []
    for bl in builders(single):
        sel = [r for r in single if r["builder"] == bl]
        noint = sorted((r for r in sel if not r["intr"] and r["mpt"] >= 1), key=lambda r: r["mpt"])
        # The MPT_SIZE scan: the builds without intrinsics of the most frequent instruction set among them.
        if noint:
            isa = max({r["isa"] for r in noint}, key=lambda i: sum(r["isa"] == i for r in noint))
            scan = [r for r in noint if r["isa"] == isa]
            ss.append(series("%s_mpt_%s" % (bl, isa), "%s, %s, MPT_SIZE scan, no intrinsics" % (NAMES.get(bl, bl), isa),
                             bl, "mpt", [r["mpt"] for r in scan], scan, "build_ms"))
        for r in sorted((r for r in sel if r["intr"] or r["isa"].startswith("sse")), key=lambda r: r["mpt"]):
            s = series("%s_native_%s" % (bl, r["isa"]), "%s, %s at width %d%s" % (
                NAMES.get(bl, bl), r["isa"], r["mpt"], ", intrinsics" if r["intr"] and not r["isa"].startswith("sse") else ""),
                bl, "mpt", [r["mpt"]], [r], "build_ms", line=False)
            s["marker"] = ISA_MARKER.get(r["isa"], 34)
            ss.append(s)
    return {"key": "%s-vector" % host, "title": "%s (%s): vector width, 1 thread" % (host, rs[0]["cpu"]),
            "panels": [panel("MPT_SIZE (Matriplex width)", "forward search, ms per event", ss, ymin0=True)]}


def spec_threads(host, rs):
    t_ss, s_ss = [], []
    for bl in builders(rs):
        for (bd, n), sel in thread_scans(rs, bl).items():
            t = [r["thr"] for r in sel]
            lab = "%s, %s, %d events" % (NAMES.get(bl, bl), bd, n)
            grp = (bd, n)
            name = "%s_%s_n%d" % (bl, bd, n)
            t_ss.append(series(name, lab, bl, grp, t, sel, "build_ms"))
            one = next((r["build_ms"] for r in sel if r["thr"] == 1), None)
            if one:
                s_ss.append(series(name, lab, bl, grp, t, sel, "build_ms", one=one))
    if not t_ss:
        return None
    s_ss.append(ideal([x for s in t_ss for x in s["xs"]]))
    return {"key": "%s-threads" % host, "title": "%s (%s): threads" % (host, rs[0]["cpu"]),
            "panels": [panel("threads (1 event in flight)", "forward search, ms per event", t_ss, ylog=10),
                       panel("threads (1 event in flight)", "speedup against 1 thread", s_ss, ylog=2)]}


def spec_meif(host, rs):
    t_ss, s_ss = [], []
    for bl in builders(rs):
        for (bd, t, n), sel in meif_scans(rs, bl).items():
            e = [r["eif"] for r in sel]
            lab = "%s, %s, %d threads, %d events" % (NAMES.get(bl, bl), bd, t, n)
            grp = (bd, t, n)
            name = "%s_%s_t%d_n%d" % (bl, bd, t, n)
            t_ss.append(series(name, lab, bl, grp, e, sel, "loop_ms"))
            one = next((r["loop_ms"] for r in sel if r["eif"] == 1), None)
            if one:
                s_ss.append(series(name, lab, bl, grp, e, sel, "loop_ms", one=one))
    if not t_ss:
        return None
    return {"key": "%s-meif" % host, "title": "%s (%s): events in flight" % (host, rs[0]["cpu"]),
            "panels": [panel("events in flight", "event loop, ms per event", t_ss, ymin0=True),
                       panel("events in flight", "speedup against 1 event in flight", s_ss, ymin0=True)]}


def spec_hosts(hosts):
    ss = []
    for host, rs in hosts.items():
        for bl in builders(rs):
            groups = thread_scans(rs, bl)
            if not groups:
                continue
            # The longest thread scan of this builder on this host.
            (bd, n), sel = max(groups.items(), key=lambda kv: len(kv[1]))
            one = next((r["build_ms"] for r in sel if r["thr"] == 1), None)
            if one:
                ss.append(series("%s_%s_%s" % (host, bl, bd), "%s %s (%s)" % (host, NAMES.get(bl, bl), bd), bl, host,
                                 [r["thr"] for r in sel], sel, "build_ms", one=one))
    if not ss:
        return None
    ss.append(ideal([x for s in ss for x in s["xs"]]))
    return {"key": "hosts-threads", "title": "Thread scaling of the forward search, all hosts",
            "panels": [panel("threads (1 event in flight)", "forward search speedup against 1 thread", ss, ylog=2)]}


def assign_styles(spec):
    """Gives each series of a plot its (colour, marker, line style): unique per builder and host or scan."""
    ss = [s for p in spec["panels"] for s in p["series"] if "style" not in s]
    groups = []
    for s in ss:
        if s["group"] not in groups:
            groups.append(s["group"])
    bls = []
    for s in ss:
        if s["builder"] not in bls:
            bls.append(s["builder"])
    for s in ss:
        bi = bls.index(s["builder"])
        marker = s["marker"] or BUILDER_MARKER.get(s["builder"], OTHER_MARKERS[bi % len(OTHER_MARKERS)])
        if len(groups) == 1:
            colour, line = PALETTE[bi % len(PALETTE)], 1
        else:
            colour = PALETTE[groups.index(s["group"]) % len(PALETTE)]
            line = BUILDER_LINE.get(s["builder"], 3)
        s["style"] = (colour, marker, line if s["line"] else 0)


# ---------------------------------------------------------------------------------------------------------------------
# matplotlib

GFMT = matplotlib.ticker.FuncFormatter(lambda v, _: "%g" % v)


def draw_mpl(spec):
    n = len(spec["panels"])
    fig, axes = plt.subplots(1, n, figsize=(7 if n == 1 else 11, 4.5))
    axes = [axes] if n == 1 else list(axes)
    for ax, p in zip(axes, spec["panels"]):
        xs = []
        for s in p["series"]:
            (_, css), marker, line = s["style"]
            kw = dict(color=css, label=s["label"], linestyle=MPL_LINE.get(line, "none"),
                      marker=MPL_MARKER.get(marker) if marker else None,
                      markersize=11 if marker == 29 else 6, linewidth=0.8 if s["name"] == "ideal" else 1.5)
            if any(s["lo"]) or any(s["hi"]):
                ax.errorbar(s["xs"], s["ys"], yerr=[s["lo"], s["hi"]], capsize=3, **kw)
            else:
                ax.plot(s["xs"], s["ys"], **kw)
            xs += s["xs"]
        ax.set_xscale("log", base=2)
        ax.set_xticks(sorted(set(xs)))
        ax.get_xaxis().set_major_formatter(GFMT)
        ax.get_xaxis().set_minor_locator(matplotlib.ticker.NullLocator())
        if p["ylog"] == 10:
            ax.set_yscale("log")
            ax.get_yaxis().set_major_locator(matplotlib.ticker.LogLocator(base=10, subs=(1.0, 2.0, 5.0)))
        elif p["ylog"] == 2:
            ax.set_yscale("log", base=2)
        if p["ylog"]:
            ax.get_yaxis().set_major_formatter(GFMT)
            ax.get_yaxis().set_minor_locator(matplotlib.ticker.NullLocator())
        if p["ymin0"]:
            ax.set_ylim(bottom=0)
        ax.set_xlabel(p["xlabel"])
        ax.set_ylabel(p["ylabel"])
        ax.grid(alpha=0.3)
    axes[-1].legend(fontsize=8)
    fig.suptitle(spec["title"], fontsize=10)
    fig.tight_layout()
    return fig


# ---------------------------------------------------------------------------------------------------------------------
# ROOT and JSROOT

def root_multigraphs(ROOT, spec):
    """One TMultiGraph per panel, named <plot>_<panel>, with a TGraphAsymmErrors per series; and the panel's y log
    base (0, 10 or 2)."""
    out = []
    for i, p in enumerate(spec["panels"]):
        mg = ROOT.TMultiGraph(ident("%s_%d" % (spec["key"], i)), "%s;%s;%s" % (spec["title"], p["xlabel"], p["ylabel"]))
        for s in p["series"]:
            n = len(s["xs"])
            g = ROOT.TGraphAsymmErrors(n)
            g.SetName(ident("%s_%d_%s" % (spec["key"], i, s["name"])))
            g.SetTitle(s["label"])
            for k in range(n):
                g.SetPoint(k, s["xs"][k], s["ys"][k])
                g.SetPointError(k, 0, 0, s["lo"][k], s["hi"][k])
            (col, _), marker, line = s["style"]
            g.SetLineColor(col)
            g.SetMarkerColor(col)
            g.SetLineWidth(1 if s["name"] == "ideal" else 2)
            if line:
                g.SetLineStyle(line)
            if marker:
                g.SetMarkerStyle(marker)
                g.SetMarkerSize(1.8 if marker == 29 else 1.1)
            mg.Add(g, ("L" if line else "") + ("P" if marker else ""))
        # Explicit ranges: ROOT's default margins put the low edge of a logarithmic axis at or below zero.
        xs = [x for s in p["series"] for x in s["xs"]]
        ylo = [y - e for s in p["series"] for y, e in zip(s["ys"], s["lo"])]
        yhi = [y + e for s in p["series"] for y, e in zip(s["ys"], s["hi"])]
        mg.GetXaxis().SetLimits(min(xs) / 1.3, max(xs) * 1.3)
        if p["ylog"]:
            mg.SetMinimum(min(ylo) / 1.3)
            mg.SetMaximum(max(yhi) * 1.3)
        elif p["ymin0"]:
            mg.SetMinimum(0)
            mg.SetMaximum(max(yhi) * 1.08)
        for ax in (mg.GetXaxis(), mg.GetYaxis()):
            ax.SetNoExponent(True)
            ax.SetMoreLogLabels(True)
        out.append((mg, p["ylog"]))
    return out


def legend_html(spec):
    """The legend of a plot as HTML: a swatch per series, drawn with the series' own colour, marker and line."""
    shapes = {20: '<circle cx="14" cy="6" r="4"/>', 21: '<rect x="10" y="2" width="8" height="8"/>',
              22: '<path d="M14 1 L19 10 L9 10 Z"/>', 23: '<path d="M14 11 L19 2 L9 2 Z"/>',
              33: '<path d="M14 0 L19 6 L14 12 L9 6 Z"/>',
              29: '<path d="M14 0 L15.8 4.5 L20.5 4.7 L16.8 7.6 L18 12 L14 9.4 L10 12 L11.2 7.6 L7.5 4.7 L12.2 4.5 Z"/>',
              34: '<path d="M12 1 H16 V4 H19 V8 H16 V11 H12 V8 H9 V4 H12 Z"/>'}
    dash = {1: "", 2: ' stroke-dasharray="5 3"', 3: ' stroke-dasharray="1.5 2"', 4: ' stroke-dasharray="5 2 1.5 2"'}
    seen, items = set(), []
    for p in spec["panels"]:
        for s in p["series"]:
            if s["label"] in seen:
                continue
            seen.add(s["label"])
            (_, css), marker, line = s["style"]
            svg = '<svg width="28" height="12" viewBox="0 0 28 12">'
            if line:
                svg += '<line x1="0" y1="6" x2="28" y2="6" stroke="%s" stroke-width="2"%s/>' % (css, dash.get(line, ""))
            if marker:
                svg += '<g fill="%s">%s</g>' % (css, shapes.get(marker, shapes[20]))
            items.append('<span class="e">%s</svg>%s</span>' % (svg, html.escape(s["label"])))
    return "".join(items)


def fmt(x):
    return "%.1f" % x if x < 100 else "%.0f" % x


def caption_vector(rs):
    single = single_thread(rs)
    parts = []
    for bl in builders(single):
        sel = [r for r in single if r["builder"] == bl]
        m1 = next((r for r in sel if r["mpt"] == 1 and not r["intr"]), None)
        nat = [r for r in sel if r["intr"] or r["isa"].startswith("sse")]
        best = min(nat, key=lambda r: r["build_ms"]) if nat else None
        if m1 and best:
            parts.append("%s %s ms at MPT_SIZE 1, %s ms with %s at width %d (%.2fx)" % (
                NAMES.get(bl, bl), fmt(m1["build_ms"]), fmt(best["build_ms"]), best["isa"], best["mpt"],
                m1["build_ms"] / best["build_ms"]))
        elif best:
            parts.append("%s %s ms with %s at width %d" % (NAMES.get(bl, bl), fmt(best["build_ms"]), best["isa"],
                                                            best["mpt"]))
    return "One thread, forward search per event: " + "; ".join(parts) + "." if parts else ""


def caption_threads(rs):
    parts = []
    for bl in builders(rs):
        groups = thread_scans(rs, bl)
        if not groups:
            continue
        (bd, n), sel = max(groups.items(), key=lambda kv: len(kv[1]))
        one = next((r for r in sel if r["thr"] == 1), None)
        best = min(sel, key=lambda r: r["build_ms"])
        if one:
            parts.append("%s %s ms at 1 thread, %s ms at %d (%.1fx)" % (
                NAMES.get(bl, bl), fmt(one["build_ms"]), fmt(best["build_ms"]), best["thr"],
                one["build_ms"] / best["build_ms"]))
    return "One event in flight, forward search per event: " + "; ".join(parts) + "." if parts else ""


def caption_meif(rs):
    parts = []
    for bl in builders(rs):
        for (bd, t, n), sel in meif_scans(rs, bl).items():
            one = next((r for r in sel if r["eif"] == 1), None)
            best = min(sel, key=lambda r: r["loop_ms"])
            if one:
                parts.append("%s on %d threads, %d events: %s ms at 1 in flight, %s ms at %d" % (
                    NAMES.get(bl, bl), t, n, fmt(one["loop_ms"]), fmt(best["loop_ms"]), best["eif"]))
    return "Event loop per event (reading, hit loading and every step): " + "; ".join(parts) + "." if parts else ""


def host_line(rs):
    dates = sorted(r["date"][:16].replace("T", " ") for r in rs)
    loads = sorted(float(r["load"]) for r in rs)
    return "%s, %d hardware threads. %d runs from %s to %s, compiler %s; load at the start of a run %g to %g." % (
        rs[0]["cpu"], rs[0]["hw"], sum(r["nrun"] for r in rs), dates[0], dates[-1],
        ", ".join(sorted({r["compiler"] for r in rs})), loads[0], loads[-1])


PAGE = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="light">
<title>mkFit timing scans</title>
<style>
body { background: #f4f6f9; color: #1b2330; font: 15px/1.5 system-ui, "Segoe UI", sans-serif; margin: 0;
       padding: 24px 16px 48px; }
main { max-width: 1180px; margin: 0 auto; display: flex; flex-direction: column; gap: 28px; }
h1 { font-size: 1.6rem; margin: 0; }
h2 { font: 600 1.2rem ui-monospace, Menlo, monospace; margin: 0; }
h3 { font-size: 1rem; font-weight: 600; margin: 0; }
p { margin: 0; max-width: 95ch; }
.muted { color: #5a6575; }
section { display: flex; flex-direction: column; gap: 12px; padding-top: 18px; border-top: 1px solid #d9dfe8; }
figure { margin: 0; display: flex; flex-direction: column; gap: 6px; }
.leg { display: flex; flex-wrap: wrap; gap: 4px 16px; font-size: 0.85rem; }
.e { display: inline-flex; align-items: center; gap: 6px; white-space: nowrap; }
.panels { display: flex; flex-wrap: wrap; gap: 10px; }
.pad { flex: 1 1 420px; min-width: 300px; height: 380px; background: #fff; border: 1px solid #d9dfe8; border-radius: 6px; }
figcaption { font-size: 0.92rem; color: #5a6575; max-width: 95ch; }
nav { display: flex; flex-wrap: wrap; gap: 8px; }
nav a { font: 0.85rem ui-monospace, Menlo, monospace; color: #1b2330; text-decoration: none; border: 1px solid #d9dfe8;
        background: #fff; padding: 2px 10px; border-radius: 4px; }
</style>
</head>
<body>
<main>
<div>
<h1>mkFit timing scans</h1>
<p class="muted">Standalone mkFit, mkFit --benchmark-output summaries of bench-scan.sh: v2p2 (MkFinderV2p2) and V2
(the clone engine with V2 hit selection). Building is the forward search alone, per event, without the first event; the
event loop is the whole loop per event. A point with several runs is drawn at their median, with a bar from the lowest
to the highest run. The plots are JSROOT's: zoom with the mouse, a tooltip on each point.</p>
</div>
<nav>@@NAV@@</nav>
@@SECTIONS@@
</main>
<script src="@@JSROOT@@"></script>
<script>
JSROOT.settings.DarkMode = false;
JSROOT.gStyle.fOptTitle = 0;  // the page has the titles
const PANELS = @@PANELS@@;
// The x axes are logarithmic in base 2. JSROOT up to 7.12 ignores LOG2X when it draws a TMultiGraph, so the pad's flags
// are set after the first drawing and the pad is redrawn.
for (const [id, p] of Object.entries(PANELS)) {
  const dom = document.getElementById(id);
  JSROOT.draw(dom, JSROOT.parse(p.json), p.ylog === 10 ? "A;GRIDXY;LOGY" : "A;GRIDXY").then(painter => {
    const pp = painter.getPadPainter(), pad = pp.getRootPad();
    pad.fLogx = 2;
    if (p.ylog === 2) pad.fLogy = 2;
    return pp.redraw();
  }).then(() => new ResizeObserver(() => JSROOT.resize(dom)).observe(dom));
}
</script>
</body>
</html>
"""


def write_root_and_html(specs, hosts, root_path, html_path, jsroot_url):
    try:
        import ROOT
    except ImportError:
        sys.exit("bench-plots: --bench-root and --bench-html need PyROOT (import ROOT failed)")
    ROOT.gROOT.SetBatch(True)
    made = {spec["key"]: root_multigraphs(ROOT, spec) for spec in specs}
    if root_path:
        f = ROOT.TFile(root_path, "RECREATE")
        for mgs in made.values():
            for mg, _ in mgs:
                mg.Write()
        f.Close()
    if not html_path:
        return
    panels, sections, nav = {}, [], []

    def figure(spec, caption):
        ids = []
        for i, (mg, ylog) in enumerate(made[spec["key"]]):
            pid = "p_" + mg.GetName()
            panels[pid] = {"json": str(ROOT.TBufferJSON.ToJSON(mg).Data()), "ylog": ylog}
            ids.append('<div class="pad" id="%s"></div>' % pid)
        return '<figure><h3>%s</h3><div class="leg">%s</div><div class="panels">%s</div>%s</figure>\n' % (
            html.escape(spec["title"]), legend_html(spec), "".join(ids),
            "<figcaption>%s</figcaption>" % html.escape(caption) if caption else "")

    by_key = {s["key"]: s for s in specs}
    if "hosts-threads" in by_key:
        nav.append('<a href="#all-hosts">all hosts</a>')
        sections.append('<section id="all-hosts"><h2>all hosts</h2>\n' + figure(
            by_key["hosts-threads"], "Forward search speedup against one thread, one event in flight, the longest "
            "thread scan of each builder on each host.") + "</section>")
    for host, rs in hosts.items():
        nav.append('<a href="#%s">%s</a>' % (html.escape(host), html.escape(host)))
        body = ""
        for what, cap in (("threads", caption_threads), ("meif", caption_meif), ("vector", caption_vector)):
            spec = by_key.get("%s-%s" % (host, what))
            if spec:
                body += figure(spec, cap(rs))
        sections.append('<section id="%s"><h2>%s</h2>\n<p class="muted">%s</p>\n%s</section>' % (
            html.escape(host), html.escape(host), html.escape(host_line(rs)), body))
    page = PAGE.replace("@@NAV@@", "".join(nav)).replace("@@SECTIONS@@", "\n".join(sections))
    page = page.replace("@@JSROOT@@", html.escape(jsroot_url)).replace("@@PANELS@@", json.dumps(panels))
    with open(html_path, "w") as f:
        f.write(page)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--outdir", default=".", help="directory of the PNG files and bench-plots.pdf")
    ap.add_argument("--bench-root", metavar="FILE", help="also write the graphs of every plot to this ROOT file")
    ap.add_argument("--bench-html", metavar="FILE", help="also write a page that draws them with JSROOT")
    ap.add_argument("--bench-jsroot", metavar="URL", default=JSROOT_URL, help="JSROOT for that page (def: %(default)s)")
    ap.add_argument("paths", nargs="+")
    args = ap.parse_args()
    os.makedirs(args.outdir, exist_ok=True)
    hosts = by_host(load(args.paths))
    specs = []
    for host, rs in hosts.items():
        for f in (spec_vector, spec_threads, spec_meif):
            spec = f(host, rs)
            if spec is not None:
                specs.append(spec)
    if len(hosts) > 1:
        spec = spec_hosts(hosts)
        if spec is not None:
            specs.append(spec)
    for spec in specs:
        assign_styles(spec)
    with PdfPages(os.path.join(args.outdir, "bench-plots.pdf")) as pdf:
        for spec in specs:
            fig = draw_mpl(spec)
            fig.savefig(os.path.join(args.outdir, spec["key"] + ".png"), dpi=110)
            pdf.savefig(fig)
            plt.close(fig)
    if args.bench_root or args.bench_html:
        write_root_and_html(specs, hosts, args.bench_root, args.bench_html, args.bench_jsroot)
    print("bench-plots: %d plots in %s (PNG files, bench-plots.pdf)%s%s" % (
        len(specs), args.outdir, ", " + args.bench_root if args.bench_root else "",
        ", " + args.bench_html if args.bench_html else ""))


if __name__ == "__main__":
    main()
