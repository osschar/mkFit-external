# Changes on the branches `v2p2-bench-trace`

The branches `v2p2-bench-trace` of trackreco/cmssw and trackreco/mkFit-external started on 2026-12-10 from
trackreco/cmssw#208 (4bd6e69) and trackreco/mkFit-external#16 (038cfed). Below are the commits added on top, oldest
first. Two of them need each other, one in each repository: update both checkouts together.

## trackreco/cmssw

- **ab6e33a** (2026-12-10), duplicate cleaners. Removed the check that skipped pairs of tracks with equal labels from
  all three cleaners. In CMSSW a label is the seed's index and unique, so nothing changes there; in the standalone a
  seed carries its sim track's label, so the cleaners never compared two tracks of one particle.
- **6356fe7** (2026-12-13), MkFinderV2p2. Changed `V2P2_COUNT()` to count into the event's trace record, `TrCompPerf`,
  in trace builds and to do nothing otherwise. The global atomics it counted into before capped v2p2's thread scaling
  in standalone builds. Needs mkFit-external aa46d97.
- **1e77003** (2026-12-14), MkFitCore. Computed three float expressions in float that a double literal had made
  double: the phi wrap of `squashPhiGeneral()`, the straggling term of `applyMaterialEffects()` and the last-bin
  half-posts of `axis_base`. Results can move at rounding level; the README's 20-event totals did not.

## trackreco/mkFit-external

- **cb988ac** (2026-12-10), quality-val. Took each track's seed through a link recorded at the export, among the seeds
  as imported after cleaning and merging, instead of the seed at the track's position, which named another seed for
  most tracks. The shell validates the tracks as exported, before the duplicate cleaner, as mkFit does.
- **e480dd2** (2026-12-10), build. Made `make` fetch the phase-2 geometry in the format this code reads,
  `CMS-phase2.bin-v8-Run4D121`, and fail on an HTTP error.
- **4915991** (2026-12-11), README. Added the section on these branches: the build recipe, the samples, a 20-event
  run and its quality-val totals.
- **89fc791** (2026-12-13), mkFit. Added `--benchmark-output <file>`, a JSON summary of the run: machine, build,
  configuration and times. Needs no ROOT.
- **b12aee7** (2026-12-13), `Bench/`. Added `bench-scan.sh`, which builds the standalone per instruction set and per
  `MPT_SIZE` and runs the scans of vector width, threads and events in flight, and `bench-summary.py`, which
  tabulates them.
- **aa46d97** (2026-12-13), trace. Moved the counters of the v2p2 search from global atomics to `TrCompPerf`, one per
  event in `Event`. mkFit prints their sum at the end of a trace run with `--quality-val`, as before. Needs cmssw
  6356fe7.
- **6b91d72** (2026-12-13), `Bench/`. Added `bench-plots.py`, plots of the scans with matplotlib.
- **1291942** (2026-12-13), `Bench/`. Changed the events-in-flight scan from 64 to 1000 events, looping over the
  sample. Added the option `-r`, repeated runs of each point, and their spread in the summary.
- **7f8830c** (2026-12-13), `Bench/`. Gave each curve its own colour, marker and line style, and drew repeated runs
  with their spread. Added `bench-plots.py --bench-root <file>`, the curves as ROOT graphs, and `--bench-html <file>`,
  a page that draws them with JSROOT.
- **606bc8e** (2026-12-13), `Bench/`. Put the phase into a run's file names: two phases wrote the same file before.
- **30a8a63** (2026-12-14), `Bench/`. Kept runs with seeds per task other than the default 32 apart from the default
  runs in the summary and the plots.
