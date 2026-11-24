#ifndef RecoTracker_MkFitCore_standalone_RdfTrace_TraceFile_h
#define RecoTracker_MkFitCore_standalone_RdfTrace_TraceFile_h

// Trace files: the v2p2 trace of several events in one ROOT file, in the layout
// of CMSSW's MkFitFWFF/Trace (TraceRNTupleWriter, written by the cmsRun service
// MkFitTraceWriter):
//
// - one RNTuple per record type, named as the record (TrCandMeta, TrCandStage,
//   TrCandState, TrLayerSearch, TrHitMatch, TrKalmanUpdate, TrBkFitUpdate), one
//   entry per record in store order. Fields: run, lumi, event, module, pass, and
//   the record itself as the class field "rec".
// - the RNTuple "Events", one entry per traced event: the same five key fields,
//   n_seeds_in, n_seeds, n_tracks, n_TrCandMeta ... n_TrBkFitUpdate (the record
//   counts) and out_labels.
//
// - the RNTuples Seeds and Tracks, one entry per seed after mkFit's cleaning
//   (TrCandMeta::seed indexes them) and per output track: the five key fields,
//   idx, label, state, chi2, score, status (Track::Status as 32 bits), n_found,
//   hit_lyr and hit_idx.
// - the truth, when the writing job had it (cmsRun: the module MkFitTraceTruth),
//   keyed like the records, with passes of its own: TruthHits (one entry per
//   layer: layer, n_hits, hit, sim: the hits that have a sim track and that
//   track), SimTracks (the fields of Seeds; a sim track's label is its index)
//   and TruthSeeds (one entry per input seed: seed, sim, sim_frac, best_sim,
//   best_frac). CMSSW's MkFitFWFF/Trace/interface/TraceRNTupleWriter.h says
//   how cmsRun makes them.
//
// TraceFileWriter writes this layout from the standalone. trace_file_events()
// and trace_file_load() read such a file back into TraceStores (in the
// standalone: Events, which AnRun analyses); trace_file_load_extras() reads
// the tracks and the truth, and trace_file_set_event() gives them to a loaded
// Event. The layout is CMSSW's: a change there must be made here too. A file
// without the tracks or the truth RNTuples (written before they existed) still
// loads; its events have neither.
//
// A file holds the records exactly as the hooks left them. A trace from cmsRun
// has no truth in its records (TrHitMatch::mc_match false, TrCandMeta::sim -1,
// TrBkFitUpdate::mc_track_id -2, TrCandMeta::event -1) and no
// TrCandState::search_id (the standalone sets it in
// Event::build_trace_maps_etc(), after the event). trace_file_set_event()
// gives the records their truth from the truth tables (apply_trace_truth() of
// MkFitCore) and then builds the maps, as the standalone does.
//
// The records are read through the dictionaries of libMkFitRootDataFormats, so
// the reading build must have the record layout of the writing one: the CMSSW
// trace build has neither MKFIT_TRACE_KALMAN_DEBUG nor MKFIT_TRACE_PROP_COMPARE.

#include "RecoTracker/MkFitCore/interface/TraceStore.h"
#include "RecoTracker/MkFitCore/interface/Track.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mkfit {

  // One entry of the Events RNTuple.
  struct TraceFileEvent {
    std::uint32_t run = 0;
    std::uint32_t lumi = 0;
    std::uint64_t event = 0;
    std::string module;
    int pass = 0;        // how often this (run, lumi, event, module) was written before, in the writing job
    int n_seeds_in = 0;  // seeds given to mkFit
    int n_seeds = 0;     // seeds after cleaning; TrCandMeta::seed indexes them
    int n_tracks = 0;    // output tracks
    std::array<int, 7> n_rec{};  // record counts, in TraceStore order (trCandMetas_ ... trBkFitUpdates_)
    std::vector<int> out_labels;  // labels of the output tracks

    // "<run>:<lumi>:<event> <module> pass=<pass>", as in the MKFITTRACE lines.
    std::string key_string() const;
  };

  // The record RNTuple names, in TraceStore order.
  extern const std::array<const char *, 7> kTraceFileRecordNames;

  class Event;

  // The truth of one traced event: TruthHits, SimTracks and TruthSeeds.
  struct TraceFileTruth {
    struct LayerHits {
      int layer = -1;
      int n_hits = 0;        // 1 + the largest index of a hit in the layer
      std::vector<int> hit;  // indices of the hits that have a sim track
      std::vector<int> sim;  // their sim track, an index into simTracks
    };
    struct SeedSim {
      int seed = -1;  // index in the input seed collection (cmsRun: the mkFit seed's label)
      int sim = -1;   // the seed's sim track as the writer's association gives it, -1 none
      float sim_frac = 0;
      int best_sim = -1;  // the sim track with most of the seed's clusters (at least 3), -1 none
      float best_frac = 0;
    };
    std::vector<LayerHits> layers;
    TrackVec simTracks;
    std::vector<SeedSim> seeds;
  };

  // What a traced event has in the file beyond its records.
  struct TraceFileExtras {
    bool has_seeds = false;   // an entry of Seeds with this key, or n_seeds == 0
    bool has_tracks = false;  // likewise for Tracks and n_tracks
    bool has_truth = false;   // TruthHits or SimTracks entries with this key
    TrackVec seeds;           // after cleaning: TrCandMeta::seed indexes them
    TrackVec tracks;          // mkFit's output
    TraceFileTruth truth;
  };

  //==============================================================================
  // TraceFileWriter -- the layout of CMSSW's TraceRNTupleWriter, from the standalone
  //==============================================================================

  class TraceFileWriter {
  public:
    // Creates (recreates) the file; throws std::runtime_error if it cannot.
    explicit TraceFileWriter(const std::string &fname);
    ~TraceFileWriter();

    TraceFileWriter(const TraceFileWriter &) = delete;
    TraceFileWriter &operator=(const TraceFileWriter &) = delete;

    // Appends the store's records and an Events entry, and with extras the
    // seeds and tracks (has_seeds, has_tracks) and the truth (has_truth). The
    // record counts come from the store, and pass is counted here per (run, lumi,
    // event, module), as CMSSW's writer does, for the records and the truth
    // apart; ev.n_rec and ev.pass are ignored. Returns the records' pass.
    int write(const TraceStore &store, const TraceFileEvent &ev, const TraceFileExtras *extras = nullptr);

    // Commits the RNTuples and closes the file. The destructor calls it.
    void close();

  private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
  };

  //==============================================================================
  // Reading
  //==============================================================================

  // The entries of the Events RNTuple, in file order. Throws std::runtime_error
  // if the file or the RNTuple cannot be opened.
  std::vector<TraceFileEvent> trace_file_events(const std::string &fname);

  struct TraceFileLoadInfo {
    long long n_records = 0;     // records read, all types
    long long n_id_misplaced = 0;  // records whose id is not their index in their vector
    double seconds = 0;
  };

  // Fills store_for(i) with the records of events[i], for every i: each record
  // vector is cleared, then filled in file order. events must be what
  // trace_file_events() returned for the same file. Throws std::runtime_error
  // when a record's key has no entry in events, or when an event's record count
  // differs from the one in Events.
  TraceFileLoadInfo trace_file_load(const std::string &fname,
                                    const std::vector<TraceFileEvent> &events,
                                    const std::function<TraceStore *(int)> &store_for);

  struct TraceFileExtrasInfo {
    bool file_has_tracks = false;  // the file has the Seeds and Tracks RNTuples
    bool file_has_truth = false;   // the file has the three truth RNTuples
    int n_with_seeds = 0, n_with_tracks = 0, n_with_truth = 0;  // events
    long long n_orphans = 0;  // truth entries whose key has no event in events
    double seconds = 0;
  };

  // Reads Seeds, Tracks, TruthHits, SimTracks and TruthSeeds, as far as the
  // file has them, into extras[i] for events[i] (resized to events). The truth
  // is matched to the events by its key, its pass counted apart from the
  // records'. Throws std::runtime_error when a seed or track entry has no event,
  // or when an event's numbers of seeds or tracks differ from Events.
  TraceFileExtrasInfo trace_file_load_extras(const std::string &fname,
                                             const std::vector<TraceFileEvent> &events,
                                             std::vector<TraceFileExtras> &extras);

  // Gives a loaded Event what the file has beyond the records. Seeds go into
  // seedTracks_ (the cleaned seeds: a file has no other) and become the current
  // seeds; tracks into candidateTracks_. With truth: layerHits_ get one Hit per
  // index of the layer (no position) whose mcHitID points at an entry of
  // simHitsInfo_ with the hit's sim track, simTracks_ get the sim tracks, and
  // the Event is then left as Shell::ProcessEventStd() leaves it:
  // filterOutMislabeledHitsInSimTracks(), the current seeds,
  // apply_trace_truth() with the Event as the source, build_trace_maps_etc().
  // Without truth: trSeeds_ get the seeds and build_trace_maps() runs; the
  // records stay as loaded. n_layers: the tracker's.
  void trace_file_set_event(Event &ev, TraceFileExtras &extras, int n_layers);

  // The extras of a standalone Event for TraceFileWriter, after the traced
  // search (Shell::ProcessEventStd()): its trace seeds (trSeeds_), its
  // candidateTracks_ and its truth. TruthSeeds gets the input seeds (seedTracks_)
  // with their labels as sim, as the sample gives a seed its sim track
  // (writeMemoryFile); best_sim stays -1.
  TraceFileExtras trace_file_extras_of(const Event &ev);

}  // namespace mkfit

#endif
