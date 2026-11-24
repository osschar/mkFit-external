#ifndef RecoTracker_MkFitCore_standalone_DataFormats_RntConversions_h
#define RecoTracker_MkFitCore_standalone_DataFormats_RntConversions_h

#include "RecoTracker/MkFitCore/standalone/DataFormats/RntStructs.h"
#include "RecoTracker/MkFitCore/standalone/Event.h"

// The conversions the trace hooks use (state2bivec3(), hits_hash(), fill_*(),
// make_hitmatch(), ...) are in MkFitCore, next to the hooks.
#include "RecoTracker/MkFitCore/src/TraceConversions.h"

namespace mkfit {
  inline SimSeedInfo evsi2ssinfo(const Event *ev, int seed_idx) {
    SimSeedInfo ssi;
    Event::SimInfoFromHits sifh = ev->simInfoForCurrentSeed(seed_idx);
    if (sifh.is_set()) {
      ssi.s_sim = track2bivec3(ev->simTracks_[sifh.label]);
      ssi.sim_lbl = sifh.label;
      ssi.n_hits = sifh.n_hits;
      ssi.n_match = sifh.n_match;
      ssi.has_sim = true;
    }
    auto seed = ev->currentSeed(seed_idx);
    ssi.s_seed = track2bivec3(seed);
    ssi.seed_lbl = seed.label();
    ssi.seed_idx = seed_idx;
    return ssi;
  }
}  // namespace mkfit

#endif
