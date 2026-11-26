#ifndef RecoTracker_MkFitCore_standalone_RdfTrace_TraceTruthCompare_h
#define RecoTracker_MkFitCore_standalone_RdfTrace_TraceTruthCompare_h

// Compares the truth of a traced event loaded from a cmsRun trace file (one
// truth source of the file, RdfTrace/TraceFile.h) with the truth a standalone
// sample has for the same physics event (writeMemoryFile's, from the tracking
// ntuple):
//
// - A: the extras of the traced event as trace_file_load_extras() read them,
//   the truth tables as the file has them (before any filtering). A hit is
//   (layer, cluster index).
// - B: the sample's Event as Event::read_in() leaves it (Shell::GoToEvent()),
//   before ProcessEventStd() filters its sim tracks: simHitsInfo_, simTracks_,
//   seedTracks_ (the input seeds, labelled by writeMemoryFile), simHitStates_
//   (with --read-sim-hit-states). A hit is (layer, index in the layer); its
//   mcHitID is the tracking ntuple's hit index, pixels first, so mcHitID
//   (pixel) and mcHitID - n_pixel (outer tracker) are the cluster indices
//   (RdfTrace/TraceCompare.h); that is the hit map.
//
// Sections of <prefix>-truth.txt: 1 the hit map; 2 the label of every hit,
// A against B; 3 the sim tracks, matched by index (both number the
// TrackingParticles of the same collection in its order) and checked by their
// charge, production type, state, chi2 (writeMemoryFile: the layers of the
// first matched CMSSW track) and hit lists; 4 the seed labels, seeds matched by
// their hits; 5 the sim hit states at the hits where both have one. Every hit
// whose label differs goes to <prefix>-labels.txt (layer, cluster index, pixel,
// A's label, B's label, A's sim hit index and state, B's state), every sim
// track whose hits differ to <prefix>-simtracks.txt, every matched seed whose
// label differs to <prefix>-seeds.txt.

#include <string>

namespace mkfit {

  class Event;
  struct TraceFileExtras;

  struct TraceTruthCompareOptions {
    std::string prefix = "truth-compare";
    std::string a_name = "A", b_name = "B";
    int n_examples = 10;  // examples printed per class of difference
  };

  void trace_truth_compare_sample(const TraceFileExtras &xa, const Event &B, const TraceTruthCompareOptions &opt);

}  // namespace mkfit

#endif
