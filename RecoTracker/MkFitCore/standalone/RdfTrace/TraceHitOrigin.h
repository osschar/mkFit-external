#ifndef RecoTracker_MkFitCore_standalone_RdfTrace_TraceHitOrigin_h
#define RecoTracker_MkFitCore_standalone_RdfTrace_TraceHitOrigin_h

// The origin of each hit's charge (the trace file's TruthHitOrigin, written by
// CMSSW's MkFitFWFF/Trace module MkFitTraceHitOrigin) against the other truth
// of the same event: the TrackingParticle labels of TruthHits (MkFitTraceTruth,
// "way 1") and, when given, the labels of a standalone sample's event of the
// same physics event (writeMemoryFile's). And what mkFit picked: the accepted
// hit matches of the trace, the backward fit's hits and the output tracks'
// hits, with the reco-to-sim association of the loaded truth.
//
// The classes (TraceFileHitOrigin::cls_all): 1 own (most of the hit's charge
// from a SimTrack's own particle, signal or pileup), 2 secondary (from
// secondaries that are not SimTracks: delta rays, interaction products), 3
// unknown (charge whose sim hit was not found, and the pileup's when the
// cmsRun job did not have the pileup's sim hits), 0 none; "unlisted" is a hit
// without any digi-sim link. For a file without the pileup's fields cls_all is
// cls, the signal's classes, with all pileup charge unknown.

#include <cstdio>

namespace mkfit {

  class Event;
  struct TraceFileExtras;
  struct TraceFileTruth;

  // Writes the report of one loaded traced event into f:
  //   ev        as trace_file_set_event() left it, with the truth of x (possibly changed by a rule,
  //             trace_file_apply_hit_origin_rule());
  //   x         its extras, with the hit origin and the inputs;
  //   truth_w1  the event's truth as the file has it, before any rule;
  //   rule      the rule applied, for the log;
  //   sample    the standalone's Event of the same physics event, its labels by mcHitID (pixel layers: the hit's
  //             index; outer layers: n_hits_pixel + index, as the tracking ntuple numbers them), or null.
  // Sections: 1 the table (classes by detector part, secondary types); 2 way 1's labelled hits by class and by the
  // label's production type; 3 way 1 against the sample (the hits only one of them labels); 4 mkFit's picks on the
  // classes; 5 the reco-to-sim association of the output tracks and the sim-track efficiency (AnRun's MTV
  // selection) under the loaded truth, by AnRun's default rule and by the MTV-like rule; 5b one line per output track
  // (TRK); 5c one line per sim track of that selection (SIM).
  void trace_hit_origin_report(
      FILE *f, Event &ev, const TraceFileExtras &x, const TraceFileTruth &truth_w1, int rule, const Event *sample);

}  // namespace mkfit

#endif
