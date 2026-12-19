#ifndef RecoTracker_MkFitCore_standalone_RdfTrace_TraceCompare_h
#define RecoTracker_MkFitCore_standalone_RdfTrace_TraceCompare_h

// Compares the v2p2 trace of one physics event from two runs that index the
// hits differently:
//
// - A, a traced event loaded from a trace file of cmsRun (RdfTrace/TraceFile.h,
//   with its seeds, tracks and truth). A hit index there is the cluster's index
//   in its whole collection, the pixel or the outer-tracker one.
// - B, the standalone's traced search of the same event from a .bin sample
//   (Shell::ProcessEventStd()). A hit index there is the hit's position in its
//   layer's hit vector; Hit::mcHitID() is the tracking ntuple's hit index as
//   writeMemoryFile numbers it: the pixel hits first, in ntuple order, then the
//   outer-tracker hits. The ntuple stores the hits of each kind in cluster-index
//   order, so mcHitID (pixel) and mcHitID - n_pixel (outer tracker) are the
//   cluster indices of the ntuple's own reconstruction.
//
// The hit map takes B's cluster index as the key of the hit in A. It is a
// hypothesis about two reconstructions of the same RAW event; the comparison
// checks it against what the file has: the layer of every hit A references, the
// largest index per layer, the hits' truth, and the hit positions that A's hit
// matches give back (the state on the module plane minus the residual, in the
// module frame of the mapped hit).
//
// When the file has A's hits (the Hits RNTuple of MkFitJuiceInputs), the map is
// built from them instead: each A hit goes to the nearest B hit of the same
// layer and module (detIDinLayer), within 10 um. That map is used for the rest
// of the comparison, and is compared with the mcHitID map above, hit by hit;
// the positions, covariances and packed data of the mapped hits are compared
// directly, and so are the beam spot, the dead bins and the geometry (A's md5
// against this run's).
//
// Then the seeds (matched by their mapped hits; starting states), the search of
// each matched seed (stages, states, layer searches, hit matches by mapped hit,
// Kalman and backward-fit updates; the first difference), the output tracks, and
// the sim-track efficiency of both runs with B's truth.
//
// Output: <prefix>-summary.txt and the per-item tables <prefix>-seeds.txt,
// <prefix>-search.txt, <prefix>-tracks.txt, <prefix>-simeff.txt.

#include "RecoTracker/MkFitCore/interface/Track.h"

#include <string>

namespace mkfit {

  class Event;
  struct TraceFileExtras;

  struct TraceCompareOptions {
    std::string prefix = "trace-compare";  // output files <prefix>-*.txt
    std::string a_name = "A";              // names of the two sides in the output
    std::string b_name = "B";
    int n_detail = 10;  // seed pairs whose first difference is printed in full
  };

  // A as trace_file_set_event() leaves it (seedTracks_ the cleaned seeds, an
  // iteration record with them and the output tracks, truth applied), xa its
  // extras; B as Shell::ProcessEventStd() leaves it (its iteration record), with
  // its current seeds set to trSeeds_.
  void trace_compare_same_event(const Event &A, const TraceFileExtras &xa, const Event &B,
                                const TraceCompareOptions &opt);

  // in, tracks with A's hit indices (the cluster index), as tracks of B: each hit
  // index replaced by the index of B's hit with that key in the same layer, or -1
  // when B has none. With xa that has A's hits, by the map from them (above);
  // else by B's mcHitID. Returns the number of tracks with such a hit.
  int trace_compare_map_tracks_to_b(const TrackVec &in, const Event &B, TrackVec &out,
                                    const TraceFileExtras *xa = nullptr);

}  // namespace mkfit

#endif
