#!/bin/bash
# Timing scans of the standalone mkFit: instruction set, Matriplex width, threads, events in flight.
# Each run writes a JSON summary (mkFit --benchmark-output) to <outdir>/json; bench-summary.py tabulates them.
#
#   usage: bench-scan.sh -s <src> -i <sample.bin> -o <outdir> [options]
#     -s <src>      source root for configure: RecoTracker/MkFitCore, RecoTracker/MkFitCMS and FWCore/Utilities,
#                   without their standalone/ directories (a CMSSW src as in the README, or a standalone-src)
#     -i <sample>   a .bin sample written against the geometry the build fetches (CMS-phase2.bin)
#     -o <outdir>   build directories <outdir>/build-<tag>, JSON <outdir>/json, logs <outdir>/log; a run's files are
#                   named <host>-<phase>-<tag>-<builder>-t<threads>-e<in flight>-n<events>[-r<run>]
#     -n <events>   events per run in the isa, mpt and thr scans (def 20)
#     -m <events>   events per run in the meif scan (def 1000)
#     -r <runs>     runs of each point, interleaved: the whole phase is repeated (def 1)
#     -b <builders> "v2p2 v2" (def): MkFinderV2p2, and the clone engine with V2 hit selection
#     -p <phases>   "isa mpt thr meif" (def)
#                     isa:  one build per instruction set the CPU has (sse = x86-64-v2, avx, avx2 = x86-64-v3,
#                           avx512 = x86-64-v4), native Matriplex width, intrinsics; 1 thread
#                     mpt:  the best instruction set with MPT_SIZE 1 2 4 8 16, no intrinsics; 1 thread
#                     thr:  the best build, threads 1 2 4 ... up to the physical cores, and all hardware threads;
#                           1 event in flight
#                     meif: the best build, all hardware threads, events in flight 1 2 4 ... up to 64
#     -j <jobs>     make jobs (def: hardware threads)
#
# Run it in the environment the builds should use: after cmsenv of a CMSSW area (compiler and TBB from the
# release), or with a system TBB. The builds have no ROOT and no trace. Every run has --loop-over-file: a run of
# more events than the sample has starts over at its first event. The sample is read before each run, so that the
# run reads it from the page cache. A build directory that exists keeps its Makefile.config and is brought up to
# date by make. Turbo and the governor are not set (that needs root); each JSON records them and the load.
set -e

EXT=$(cd "$(dirname "$0")/../../../.." && pwd)
SRC= SAMPLE= OUT= N=20 NM=1000 R=1 BUILDERS="v2p2 v2" PHASES="isa mpt thr meif" JOBS=$(nproc)
while getopts "s:i:o:n:m:r:b:p:j:" opt; do
  case $opt in
    s) SRC=$(cd "$OPTARG" && pwd) ;;
    i) SAMPLE=$(readlink -f "$OPTARG") ;;
    o) OUT=$OPTARG ;;
    n) N=$OPTARG ;;
    m) NM=$OPTARG ;;
    r) R=$OPTARG ;;
    b) BUILDERS=$OPTARG ;;
    p) PHASES=$OPTARG ;;
    j) JOBS=$OPTARG ;;
    *) sed -n '2,28p' "$0"; exit 1 ;;
  esac
done
if [ -z "$SRC" ] || [ -z "$SAMPLE" ] || [ -z "$OUT" ] || [ ! -f "$SAMPLE" ]; then
  sed -n '2,28p' "$0"
  exit 1
fi
mkdir -p "$OUT/json" "$OUT/log"
OUT=$(cd "$OUT" && pwd)
exec 9> "$OUT/.lock"
flock -n 9 || { echo "bench-scan: another scan is using $OUT"; exit 1; }

# The instruction sets of this CPU, in increasing order; the last is the best.
FLAGS=" $(grep -m1 '^flags' /proc/cpuinfo | cut -d: -f2) "
has() { [[ "$FLAGS" == *" $1 "* ]]; }
ISAS=(sse)
has avx && ISAS+=(avx)
has avx2 && has fma && ISAS+=(avx2)
has avx512f && ISAS+=(avx512)
BEST=${ISAS[-1]}
HW=$(nproc)
CORES=$(lscpu -p=core,socket | grep -v '^#' | sort -u | wc -l)
echo "bench-scan: $(hostname -s), $HW hardware threads, $CORES cores, instruction sets: ${ISAS[*]}; load $(cut -d' ' -f1-3 /proc/loadavg)"

# build <tag> <isa> <mpt: 0 = native> <intrinsics: 1/0>; returns non-zero if the build fails. An existing build
# directory keeps its Makefile.config and is only brought up to date by make.
build() {
  local d=$OUT/build-$1
  if [ -f "$d/Makefile" ]; then
    (cd "$d" && make -j "$JOBS" > build-update.log 2>&1) || { echo "bench-scan: update of $1 FAILED, skipped: $d/build-update.log"; return 1; }
    return 0
  fi
  mkdir -p "$d"
  (cd "$d" && "$EXT/configure" "$SRC" > configure.log 2>&1) || { echo "bench-scan: configure $1 failed: $d/configure.log"; return 1; }
  local c=$d/Makefile.config
  case $2 in
    avx512) sed -i 's/^#AVX_512 := 1/AVX_512 := 1/' "$c"; grep -q '^AVX_512 := 1' "$c" ;;
    avx)    sed -i 's/^#AVX     := 1/AVX     := 1/' "$c"; grep -q '^AVX     := 1' "$c" ;;
    sse)    sed -i 's/^#SSE3 := 1/SSE3 := 1/' "$c"; grep -q '^SSE3 := 1' "$c" ;;
  esac || { echo "bench-scan: build $1: cannot set $2 in $c"; return 1; }
  if [ "$3" -gt 0 ]; then
    sed -i "s/^USE_INTRINSICS := .*/USE_INTRINSICS := -DMPT_SIZE=$3/" "$c"
  elif [ "$4" = 0 ]; then
    sed -i "s/^USE_INTRINSICS := .*/USE_INTRINSICS :=/" "$c"
  fi
  # As Makefile.config says: with MPT_SIZE 1, gcc reports out-of-bounds subscripts in the packers.
  [ "$3" = 1 ] && sed -i 's/^  CXXFLAGS += -Werror=array-bounds/  # CXXFLAGS += -Werror=array-bounds/' "$c"
  echo "bench-scan: building $1"
  (cd "$d" && make -j "$JOBS" > build.log 2>&1) || { echo "bench-scan: build $1 FAILED, skipped: $d/build.log"; return 1; }
}

# run <tag> <builder> <threads> <events in flight> <events> <run number>; the run number is in the file name if -r > 1
run() {
  local name=$(hostname -s)-$p-$1-$2-t$3-e$4-n$5  # $p: the phase, so that two phases never write one file
  [ "$R" -gt 1 ] && name+=-r$6
  local args=(--geom CMS-phase2 --seed-input cmssw --num-iters-cmssw 1 --input-file "$SAMPLE" --loop-over-file
              --build-mimi --backward-fit --remove-dup --silent
              --num-events "$5" --num-thr "$3" --num-thr-ev "$4" --benchmark-output "$OUT/json/$name.json")
  [ "$2" = v2p2 ] && args+=(--build-mimi-v2p2)
  # The event loop reads the events: read the sample first, so that the run reads it from the page cache (a build
  # can push it out).
  cat "$SAMPLE" > /dev/null
  echo "bench-scan: $name (load $(cut -d' ' -f1 /proc/loadavg))"
  (cd "$OUT/build-$1" && LD_LIBRARY_PATH=.:${LD_LIBRARY_PATH} ./mkFit "${args[@]}" > "$OUT/log/$name.log" 2>&1) ||
    echo "bench-scan: $name FAILED, see $OUT/log/$name.log"
}

pow2_upto() { local i=1; while [ $i -le "$1" ]; do echo $i; i=$((i * 2)); done; }


# Each phase builds what it needs, then runs all its points -r times over.
for p in $PHASES; do
  case $p in
    isa)
      tags=()
      for i in "${ISAS[@]}"; do build "$i" "$i" 0 1 && tags+=("$i"); done
      for k in $(seq "$R"); do
        for i in "${tags[@]}"; do
          for b in $BUILDERS; do run "$i" "$b" 1 1 "$N" "$k"; done
        done
      done ;;
    mpt)
      tags=()
      for m in 1 2 4 8 16; do build "$BEST-mpt$m" "$BEST" "$m" 0 && tags+=("$BEST-mpt$m"); done
      for k in $(seq "$R"); do
        for t in "${tags[@]}"; do
          for b in $BUILDERS; do run "$t" "$b" 1 1 "$N" "$k"; done
        done
      done ;;
    thr)
      build "$BEST" "$BEST" 0 1 || continue
      for k in $(seq "$R"); do
        for t in $( (pow2_upto "$CORES"; echo "$CORES"; echo "$HW") | sort -nu); do
          for b in $BUILDERS; do run "$BEST" "$b" "$t" 1 "$N" "$k"; done
        done
      done ;;
    meif)
      build "$BEST" "$BEST" 0 1 || continue
      for k in $(seq "$R"); do
        for e in $(pow2_upto $((HW < 64 ? HW : 64))); do
          for b in $BUILDERS; do run "$BEST" "$b" "$HW" "$e" "$NM" "$k"; done
        done
      done ;;
    *) echo "bench-scan: unknown phase $p"; exit 1 ;;
  esac
done
echo "bench-scan: done; python3 $(dirname "$0")/bench-summary.py $OUT/json"
