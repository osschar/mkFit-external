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
// TraceFileWriter writes this layout from the standalone. trace_file_events()
// and trace_file_load() read such a file back into TraceStores (in the
// standalone: Events, which AnRun analyses). The layout is CMSSW's: a change
// there must be made here too.
//
// A file holds the records exactly as the hooks left them. A trace from cmsRun
// has no truth (TrHitMatch::mc_match false, TrCandMeta::sim -1,
// TrBkFitUpdate::mc_track_id -2, TrCandMeta::event -1) and no
// TrCandState::search_id (the standalone sets it in
// Event::build_trace_maps_etc(), after the event). The file holds no seed
// tracks, hits or sim tracks.
//
// The records are read through the dictionaries of libMkFitRootDataFormats, so
// the reading build must have the record layout of the writing one: the CMSSW
// trace build has neither MKFIT_TRACE_KALMAN_DEBUG nor MKFIT_TRACE_PROP_COMPARE.

#include "RecoTracker/MkFitCore/interface/TraceStore.h"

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

    // Appends the store's records and an Events entry. The record counts come
    // from the store, and pass is counted here per (run, lumi, event, module), as
    // CMSSW's writer does; ev.n_rec and ev.pass are ignored. Returns the pass.
    int write(const TraceStore &store, const TraceFileEvent &ev);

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

}  // namespace mkfit

#endif
