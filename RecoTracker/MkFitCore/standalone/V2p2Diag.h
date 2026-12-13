#ifndef RecoTracker_MkFitCore_standalone_V2p2Diag_h
#define RecoTracker_MkFitCore_standalone_V2p2Diag_h

// Standalone diagnostics of the v2p2 finder. The core sources keep only the calls,
// under MKFIT_STANDALONE; the definitions are in V2p2Diag.cc.

namespace mkfit {

  class Event;
  class EventOfCombCandidates;

  // Diag::final_beam_purity: each seed's beam at the end of the v2p2 forward search,
  // against truth. Called from MkFinderV2p2 (bg_record) and from
  // MkBuilder::findTracksStandardv2p2() (diag), single-threaded accumulation.
  // layer_sec: the second sub-layer of the plan entry, or -1.
  void v2p2_final_beam_bg_record(int seed, int layer, int layer_sec, float n_bg);
  class CombCandidate;
  void v2p2_final_pick_record(const CombCandidate &cc);
  void v2p2_final_beam_diag(const Event *ev, const EventOfCombCandidates &eoccs);
  void v2p2_final_beam_diag_reset();
  void v2p2_final_beam_diag_report();

}  // namespace mkfit

#endif
