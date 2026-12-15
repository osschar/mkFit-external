# Changes on the branches `v2p2-bench-trace`

The branches `v2p2-bench-trace` of trackreco/cmssw and trackreco/mkFit-external go together: always update both. The
[README](README.md#the-branches-v2p2-bench-trace) has the build recipe and the timing scans.

## History

- **10 December.** Started from trackreco/cmssw#208 and trackreco/mkFit-external#16 (v2p2 with curvilinear track
  errors).
  - The duplicate cleaners compare tracks of the same simulated particle. In the standalone they never did, so it
    reported more duplicates than CMSSW.
  - quality-val matches each track to its own seed. Before, it used another track's seed for most tracks.
  - `make` downloads the geometry file this code reads.
- **13 December.** Added the timing tools: `mkFit --benchmark-output` and `Bench/`. Fixed v2p2's thread scaling in
  standalone builds: debugging counters that all threads shared capped it at about 6 times on 64 threads; it is 17
  times now. v2p2 thread numbers from earlier standalone builds are not valid.
- **14 December.** Three calculations in MkFitCore were done in double precision by mistake; they are float now,
  with the same results. The build recipe is simpler: no `git cms-merge-topic`, and updates with `git pull`.

## Commits

trackreco/cmssw, on top of #208 (4bd6e69):
- ab6e33a duplicate cleaners compare tracks whatever their labels
- 6356fe7 v2p2's counters go into the per-event trace record (needs mkFit-external aa46d97)
- 1e77003 three float expressions computed in float

trackreco/mkFit-external, on top of #16 (038cfed):
- cb988ac quality-val finds each track's seed through a link recorded at the export
- e480dd2 `make` fetches the format-5 phase-2 geometry
- 4915991 README section on these branches
- 89fc791 `mkFit --benchmark-output`
- b12aee7 `Bench/`: `bench-scan.sh`, `bench-summary.py`
- aa46d97 the counters as a per-event trace record (needs cmssw 6356fe7)
- 6b91d72 `bench-plots.py`
- 1291942 events in flight over 1000 events, repeated runs
- 7f8830c plot styles, `--bench-root`, `--bench-html`
- 606bc8e the phase in a run's file names
- 30a8a63 runs with other seeds per task kept apart
- 409e253 README: simpler recipe, a change log, the results of December 2026
