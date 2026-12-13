#include "RntStructs.h"

#include <cstdio>

namespace {
  constexpr bool isFinite(float x) {
    const unsigned int mask = 0x7f800000;
    union {
      unsigned int l;
      float d;
    } v = {.d = x};
    return (v.l & mask) != mask;
  }

  // nan-guard, in place, return true if nan detected.
  bool ngr(float &f) {
    bool is_bad = !isFinite(f);
    if (is_bad)
      f = -999.0f;
    return is_bad;
  }
  bool ngr(EVec3 &v) {
    bool is_bad = ngr(v.fX);
    is_bad |= ngr(v.fY);
    is_bad |= ngr(v.fZ);
    return is_bad;
  }
  bool ngr(EBiVec3 &s) {
    bool is_bad = ngr(s.pos);
    is_bad |= ngr(s.mom);
    return is_bad;
  }
}  // namespace

bool BinSearch::nan_check() {
  has_nans = ngr(phi);
  has_nans |= ngr(dphi);
  has_nans |= ngr(q);
  has_nans |= ngr(dq);
  return has_nans;
}

void CandInfo::nan_check() {
  has_nans = ngr(ps_min);
  has_nans |= ngr(ps_max);
  has_nans |= bso.nan_check();
  has_nans |= bsn.nan_check();
}

void FailedPropInfo::nan_check() {
  has_nans = ngr(s_prev);
  has_nans |= ngr(s_final);
}

TrCompPerf &TrCompPerf::operator+=(const TrCompPerf &o) {
  n_quadrant_skip += o.n_quadrant_skip;
  n_stop_minpt += o.n_stop_minpt;
  n_stop_looper += o.n_stop_looper;
  n_hole += o.n_hole;
  n_hot_edge += o.n_hot_edge;
  n_hot_gap += o.n_hot_gap;
  n_stop_holes += o.n_stop_holes;
  n_ccand_retired += o.n_ccand_retired;
  n_nodes += o.n_nodes;
  n_nodes_deep += o.n_nodes_deep;
  n_path_taken += o.n_path_taken;
  n_extra_hits += o.n_extra_hits;
  n_sel_entries += o.n_sel_entries;
  n_sel_kept += o.n_sel_kept;
  n_selections += o.n_selections;
  n_same_module_vetoed += o.n_same_module_vetoed;
  n_hole_slot_reserved += o.n_hole_slot_reserved;
  n_best_short_offered += o.n_best_short_offered;
  n_best_short_taken += o.n_best_short_taken;
  n_kalman_calls += o.n_kalman_calls;
  n_kalman_lanes += o.n_kalman_lanes;
  n_kalman_calls_d0 += o.n_kalman_calls_d0;
  n_kalman_lanes_d0 += o.n_kalman_lanes_d0;
  n_late_max_cands += o.n_late_max_cands;
  n_late_max_cands_dropped += o.n_late_max_cands_dropped;
  n_late_max_cands_long += o.n_late_max_cands_long;
  n_sister_hole_dropped += o.n_sister_hole_dropped;
  return *this;
}

void TrCompPerf::print(const char *tag, int nn) const {
  const long deeper_calls = n_kalman_calls - n_kalman_calls_d0;
  printf("MkFinderV2p2 layer policy (%s):\n"
         "  pull-in    : rz-quadrant skip %ld, stop-minPt %ld, stop-looper %ld\n"
         "  no-hit HoT : hole %ld, edge %ld, gap %ld, stop-out-of-holes %ld\n"
         "  retired    : %ld CombCandidates\n"
         "  in-layer   : %ld tree nodes (%ld at depth >= 2), %ld paths taken, %ld extra hits\n"
         "  selection  : %ld of them, %ld competitors -> %ld kept (%.2f -> %.2f per seed)\n"
         "  extra hits : %ld same-module extensions vetoed\n"
         "  hole slots : %ld reserved for an outranked decliner\n"
         "  best-short : %ld stopped cands left the beam, %ld became the seed's best short\n"
         "  Mplex lanes: depth 0 %.2f of %d over %ld calls; deeper %.2f over %ld calls\n"
         "  late max_cands: %ld activations at it, %ld TrackCands dropped, %ld kept wide by a long step\n"
         "  sister hole: %ld holes dropped for a sibling on the sister sensor\n",
         tag,
         n_quadrant_skip, n_stop_minpt, n_stop_looper,
         n_hole, n_hot_edge, n_hot_gap, n_stop_holes,
         n_ccand_retired,
         n_nodes, n_nodes_deep, n_path_taken, n_extra_hits,
         n_selections, n_sel_entries, n_sel_kept,
         n_selections > 0 ? (double)n_sel_entries / n_selections : 0.0,
         n_selections > 0 ? (double)n_sel_kept / n_selections : 0.0,
         n_same_module_vetoed, n_hole_slot_reserved,
         n_best_short_offered, n_best_short_taken,
         n_kalman_calls_d0 > 0 ? (double)n_kalman_lanes_d0 / n_kalman_calls_d0 : 0.0, nn, n_kalman_calls_d0,
         deeper_calls > 0 ? (double)(n_kalman_lanes - n_kalman_lanes_d0) / deeper_calls : 0.0, deeper_calls,
         n_late_max_cands, n_late_max_cands_dropped, n_late_max_cands_long,
         n_sister_hole_dropped);
}
