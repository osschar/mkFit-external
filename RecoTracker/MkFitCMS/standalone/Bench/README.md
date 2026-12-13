# Timing scans of the standalone

`mkFit --benchmark-output <file>` writes a JSON summary of a run: the machine (CPU, hardware threads, governor,
turbo or boost state, load at start and end), the build (compiler, instruction set, `MPT_SIZE`, intrinsics, ROOT,
serial TBB loops, trace), the configuration (command line, events, threads, events in flight, builder) and the times
(event loop, building, building without the first event, building per event). It needs no ROOT.

`bench-scan.sh` builds the standalone in several configurations and runs the scans, each run writing such a file;
`bench-summary.py` tabulates them per host and `bench-plots.py` plots them (both read the files through
`bench_common.py`). They replace the timing part of the suite removed in December 2026
([`../../../MkFitCore/standalone/README_benchmark_suite_removed.md`](../../../MkFitCore/standalone/README_benchmark_suite_removed.md)).
[RESULTS-2026-12.md](RESULTS-2026-12.md) has the results of the scans of December 2026 on phi3, cgpu-1 and black.

## The scans

| phase | builds | runs |
|---|---|---|
| `isa` | one per instruction set the CPU has: sse (`SSE3`, x86-64-v2), avx (`AVX`), avx2 (the default, x86-64-v3), avx512 (`AVX_512`, x86-64-v4); native Matriplex width, intrinsics | 1 thread, 1 event in flight |
| `mpt` | the best instruction set with `MPT_SIZE` 1, 2, 4, 8, 16, without intrinsics | 1 thread, 1 event in flight |
| `thr` | the best instruction set, native width | threads 1, 2, 4, ... up to the physical cores, and all hardware threads; 1 event in flight |
| `meif` | the same | all hardware threads; events in flight 1, 2, 4, ... up to 64 |

Each run is done for MkFinderV2p2 (`--build-mimi --build-mimi-v2p2`) and for the clone engine with V2 hit selection
(`--build-mimi`), with `--backward-fit --remove-dup`, one iteration. Defaults: 20 events in `isa`, `mpt` and `thr`,
1000 in `meif`. Every run has `--loop-over-file`, so a run of more events than the sample has starts over at the
sample's first event: with 64 events in flight each event slot then gets about 16 events, where 64 events would give
each slot one.

The builds have no ROOT and no trace: `TBB_DEBUG`, which the trace turns on, makes the loops serial. A build
directory that exists keeps its `Makefile.config` and is brought up to date by `make`.

## Running

From the environment the builds should use, e.g. after `cmsenv` in the CMSSW area of the main README:

    Bench/bench-scan.sh -s $CMSSW_BASE/src -i <sample.bin> -o <outdir>
    Bench/bench-summary.py <outdir>/json
    Bench/bench-plots.py -o <outdir>/plots --bench-html <outdir>/plots/bench.html <outdir>/json

`-s` is the source root `configure` takes (no `standalone/` directories in it). Options: `-n`, `-m` (events), `-r`
(runs of each point: the phase is repeated, so the runs of one point are spread over the scan), `-b` (builders,
`"v2p2 v2"`), `-p` (phases, `"isa mpt thr meif"`), `-j` (make jobs). The sample is read before each run, so that the
run reads it from the page cache.

The summary and the plots take any number of JSON files and directories, from several hosts too. The plots, with
matplotlib (in the CMSSW environment and in most Python installations), are per host: the forward search time against
MPT_SIZE and instruction set (`<host>-vector.png`), the forward search time and speedup against threads
(`<host>-threads.png`), the event-loop time and speedup against events in flight (`<host>-meif.png`); with several
hosts also the thread speedup of all of them (`hosts-threads.png`); and all of them in `bench-plots.pdf`. With PyROOT,
`--bench-root <file>` writes the same plots as ROOT graphs, one `TGraphAsymmErrors` per curve and one `TMultiGraph`
per panel, and `--bench-html <file>` writes a page that draws them with JSROOT (zoom, a tooltip on each point), with
the CPU, compiler, dates and load of each host's runs and a line of numbers under each plot. The page loads JSROOT
from root.cern (7.12.0) unless `--bench-jsroot <url>` names another copy.

With several runs of a point (`-r`), the summary gives their median and two more columns, the number of runs and
their spread, (max - min) / median; the plots draw the median with a bar from the lowest to the highest run. In a
plot with one scan per builder the colour is the builder's (v2p2 blue, V2 red); with several hosts or scans the colour
is the host's or the scan's, and the builder is the marker and the line style.

## Reading the numbers

- "Building" is the time of the forward search alone: with `--build-mimi` mkFit times only
  `(builder.*FindTracks)(SteeringParams::IT_FwdSearch)` (`buildtestMPlex.cc`), not the seed cleaning, the backward fit
  and search or the duplicate cleaner. Its time per event leaves out the first event. The event-loop time per event is
  the whole loop, reading the event and every step included, divided by the number of events.
- Speedup is against the first point of the scan; efficiency is speedup over threads; Amdahl's parallel fraction is
  p = (1 - 1/S) / (1 - 1/N).
- Turbo and the frequency governor are not set (that needs root access); each JSON records them, and the load at
  start and end. Other users' jobs skew the multi-thread points: read the load column.
