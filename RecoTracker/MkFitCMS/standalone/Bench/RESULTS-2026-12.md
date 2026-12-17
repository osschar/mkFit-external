# Standalone timing, December 2026

Measured on 12 and 13 December 2026 with the scripts of this directory, on the `v2p2-bench-trace` branches
([change log](../../../../CHANGES-v2p2-bench-trace.md)). v2p2 is MkFinderV2p2 (`--build-mimi --build-mimi-v2p2`), V2
the clone engine with V2 hit selection (`--build-mimi`). Sample `ttbar-PU200-D121-C22-100ev.bin`, one iteration,
`--backward-fit --remove-dup`. "Forward search" is what `--build-mimi` times, `FindTracks(IT_FwdSearch)` alone, per
event, without the first event. "Event loop" is the whole loop per event: reading, hit loading, seed cleaning, forward
search, backward fit, backward search and duplicate removal.

Builds without ROOT and without the trace, with the gcc (14.4.1) and TBB of CMSSW_20_1_0_pre6. Geometry: the dump
`CMS-phase2.bin-v8-Run4D121`, which `make` downloaded until 16 December.

| host | CPU | cores, hardware threads | instruction sets | conditions |
|---|---|---|---|---|
| phi3 | 2 x Xeon Gold 6130 (Skylake-SP) | 32, 64 | up to AVX-512 | quiet; turbo on |
| cgpu-1 | 2 x EPYC 7763 (Zen 3) | 128, 256 | up to AVX2 | other jobs running, load 22-45 |
| black | Ryzen 7 2700 (Zen 1) | 8, 16 | up to AVX2, executed as two 128-bit halves | a desktop, load 2-4 |

The phi3 numbers of 13 December are medians of three or five runs; the others are single runs.

## Vector width and instruction set, one thread

Forward search, ms per event:

| | phi3 | cgpu-1 | black |
|---|---|---|---|
| v2p2, `MPT_SIZE` 1 | 527 | 537 | 568 |
| v2p2, native width, intrinsics | 271 (AVX-512, 16) | 278 (AVX2, 8) | 320 (AVX2, 8) |
| V2, `MPT_SIZE` 1 | 615 | 644 | 669 |
| V2, native width, intrinsics | 337 (AVX-512, 16) | 360 (AVX2, 8) | 413 (AVX2, 8) |

- Width 1 to the native width: 1.8-2.0 times faster for v2p2, 1.6-1.8 for V2.
- On phi3: SSE (width 4) 382 ms, AVX (width 8, no FMA) 329, AVX2 291, AVX-512 271 for v2p2; V2 508, 442, 356, 337.
- The intrinsic form of the generated Matriplex products and gcc's vectorisation of their C++ form give the same
  time on all three hosts; the products take under 0.3 % of v2p2's samples.
- `MPT_SIZE` 16 on AVX2 is no faster than 8.

## Threads, one event in flight

Forward search, ms per event, from one thread to all hardware threads:

| | phi3 (AVX-512) | cgpu-1 (AVX2) | black (AVX2) |
|---|---|---|---|
| v2p2 | 272 -> 16.0 at 64 (17.0x) | 278 -> 6.2 at 128 (44.8x) | 320 -> 49.8 at 16 (6.4x) |
| V2 | 337 -> 18.1 at 64 (18.5x) | 360 -> 6.9 at 128 (52.5x) | 413 -> 56.6 at 16 (7.3x) |

v2p2 is faster than V2 at every thread count on every host. On phi3 the five runs of a point spread by 2-6 %, except
at 32 threads (18-28 %), where the kernel sometimes places two threads on one core: four profiled runs used 18 to 30
of the 32 cores, and the one on 30 cores was the fastest.

Standalone builds from before the trace-record change (`aa46d97` with `6356fe7`) counted the v2p2 search's work in
atomics shared by all threads, which capped v2p2's speedup (phi3, 64 threads: 6.6x); their v2p2 thread numbers are
too low.

## Why 64 threads give 17 times, not 64 (phi3)

From `perf record` of the forward search (user space, cycles and reference cycles read at each sample, 20 events, no
backward fit), v2p2 AVX-512:

| threads | forward search | clock | instructions per cycle | instructions per event | thread time used |
|---|---|---|---|---|---|
| 1 | 278 ms | 3.45 GHz | 1.88 | 1.76 G | 0.98 |
| 16 | 33.6 ms | 1.95 GHz | 1.83 | 1.76 G | 0.92 |
| 64 | 17.4 ms | 1.91 GHz | 1.19 | 1.75 G | 0.70 |

- No extra work and no spinning: the instructions per event do not change, and TBB's own code takes under 1 % of
  the busy time.
- The speedup is the product of three factors: 64 x 0.55 (clock) x 0.64 (cycles per event: two threads share each of
  the 32 cores) x 0.71 (thread time used) = 16. V2 and the AVX2 build follow the same product within 2 %.
- The unused thread time is a tail: the number of active threads, by tenth of the search, is 55 56 58 58 59 59 57 45
  23 7. The last 30 % of each search runs on fewer and fewer threads while the last seed blocks finish. Stretches with
  at most four active threads are 4 % of the time.
- Smaller seed blocks (`--seeds-per-task` 8 and 4, against the default 32) shorten the tail: the thread time used rises
  from 0.70 to 0.75 and 0.79. But the forward search then runs 6 % and 12 % more instructions per event, for v2p2 and
  V2 alike, and its time does not change (v2p2 17.2-17.4 ms, V2 19.6-20.7 ms in the profiles; 15-16 and 17-19 ms in
  three timed runs of each block size, measured while another job used one to six cores of phi3).

## Events in flight (phi3, 64 threads)

Event loop, ms per event, 1000 events per point (the sample ten times over):

| in flight | 1 | 2 | 4 | 8 | 16 | 32 | 64 |
|---|---|---|---|---|---|---|---|
| v2p2 | 178.9 | 101.4 | 58.5 | 37.3 | 26.9 | 23.6 | 22.6 |
| V2 | 183.1 | 102.2 | 61.7 | 38.6 | 29.2 | 25.0 | 24.6 |

With one event in flight the forward search is 16 of the 179 ms. Measured over 64 events, 64 in flight looked slower
than 32, because each event slot processed one event; the 1000-event scan does not show it.

All cores busy against one thread (v2p2, AVX2, 64 threads and 64 in flight against one thread): the clock falls to
0.64, the cycles per event rise 1.6 times (two threads per core), and the threads are busy 85 % of the time, so 64
threads process about 22 times as many events per second as one.

## AVX-512 against AVX2 (phi3)

| | v2p2 AVX-512 | v2p2 AVX2 | V2 AVX-512 | V2 AVX2 |
|---|---|---|---|---|
| forward search, 1 thread | 271-277 ms | 290-292 | 337-344 | 356-361 |
| forward search, 64 threads | 15.5-17.0 ms | 14.1-14.4 | 17.8-18.7 | 15.8-16.2 |
| clock, 1 thread | 3.41 GHz | 3.59 | 3.49 | 3.59 |
| clock, all cores busy | 1.94 GHz | 2.30 | 1.93 | 2.33 |
| event loop per event, all cores busy | 24.3 ms | 22.7 | 26.4 | 24.1 |

AVX-512 runs 8 % fewer instructions at the same instructions per cycle, but its clock is 5 % lower on one busy core
and 16-17 % lower with all cores busy. On one thread AVX-512 is 5-7 % faster in the forward search and 2-4 % in the
event loop; at full load it is 7-9 % slower.

## Caveats

- One sample, the first 100 events of one ttbar PU200 file; the runs of 1000 events loop over it.
- Turbo was on, so one thread runs at a higher clock than many.
- cgpu-1 and black were shared; their multi-thread points depend on the other jobs.
