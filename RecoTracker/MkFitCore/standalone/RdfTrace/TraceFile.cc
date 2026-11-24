#include "RecoTracker/MkFitCore/standalone/RdfTrace/TraceFile.h"

#include "ROOT/RNTupleModel.hxx"
#include "ROOT/RNTupleReader.hxx"
#include "ROOT/RNTupleWriteOptions.hxx"
#include "ROOT/RNTupleWriter.hxx"
#include "TDirectory.h"
#include "TFile.h"

#include <chrono>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <tuple>

namespace mkfit {

  const std::array<const char *, 7> kTraceFileRecordNames{
      {"TrCandMeta", "TrCandStage", "TrCandState", "TrLayerSearch", "TrHitMatch", "TrKalmanUpdate", "TrBkFitUpdate"}};

  namespace {

    constexpr const char *kEventsName = "Events";

    const std::array<const char *, 7> kCountNames{{"n_TrCandMeta",
                                                   "n_TrCandStage",
                                                   "n_TrCandState",
                                                   "n_TrLayerSearch",
                                                   "n_TrHitMatch",
                                                   "n_TrKalmanUpdate",
                                                   "n_TrBkFitUpdate"}};

    using Key = std::tuple<std::uint32_t, std::uint32_t, std::uint64_t, std::string, int>;

    // The key fields every RNTuple of the file starts with: names, types and
    // descriptions as in CMSSW's TraceRNTupleWriter.
    struct KeyFields {
      std::shared_ptr<std::uint32_t> run, lumi;
      std::shared_ptr<std::uint64_t> event;
      std::shared_ptr<std::string> module;
      std::shared_ptr<std::int32_t> pass;

      void make(ROOT::RNTupleModel &m) {
        run = m.MakeField<std::uint32_t>("run");
        lumi = m.MakeField<std::uint32_t>("lumi");
        event = m.MakeField<std::uint64_t>("event");
        module = m.MakeField<std::string>("module", "label of the MkFitProducer");
        pass = m.MakeField<std::int32_t>("pass", "how often this (run, lumi, event, module) was written before");
      }
      void set(const TraceFileEvent &ev, int p) {
        *run = ev.run;
        *lumi = ev.lumi;
        *event = ev.event;
        *module = ev.module;
        *pass = p;
      }
    };

    ROOT::RNTupleWriteOptions write_options() {
      ROOT::RNTupleWriteOptions opt;
      // As CMSSW's writer; the layout of the file does not depend on it.
      opt.SetUseImplicitMT(ROOT::RNTupleWriteOptions::EImplicitMT::kOff);
      return opt;
    }

    template <class R>
    struct RecordTuple {
      KeyFields key;
      std::shared_ptr<R> rec;
      std::unique_ptr<ROOT::RNTupleWriter> writer;

      void open(const char *name, TDirectory &dir) {
        auto model = ROOT::RNTupleModel::Create();
        key.make(*model);
        rec = model->template MakeField<R>("rec");
        writer = ROOT::RNTupleWriter::Append(std::move(model), name, dir, write_options());
      }
      void fill(const TraceFileEvent &ev, int p, const std::vector<R> &v) {
        key.set(ev, p);
        for (const R &r : v) {
          *rec = r;
          writer->Fill();
        }
      }
    };

  }  // namespace

  std::string TraceFileEvent::key_string() const {
    char buf[512];
    std::snprintf(buf, sizeof(buf), "%u:%u:%llu %s pass=%d", run, lumi, (unsigned long long)event, module.c_str(), pass);
    return buf;
  }

  //==============================================================================
  // TraceFileWriter
  //==============================================================================

  struct TraceFileWriter::Impl {
    std::unique_ptr<TFile> file;

    RecordTuple<TrCandMeta> metas;
    RecordTuple<TrCandStage> stages;
    RecordTuple<TrCandState> states;
    RecordTuple<TrLayerSearch> searches;
    RecordTuple<TrHitMatch> hitMatches;
    RecordTuple<TrKalmanUpdate> kalmanUpdates;
    RecordTuple<TrBkFitUpdate> bkFitUpdates;

    KeyFields evKey;
    std::shared_ptr<std::int32_t> nSeedsIn, nSeeds, nTracks;
    std::shared_ptr<std::int32_t> nRec[7];
    std::shared_ptr<std::vector<std::int32_t>> outLabels;
    std::unique_ptr<ROOT::RNTupleWriter> events;

    std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint64_t, std::string>, int> passes;
  };

  TraceFileWriter::TraceFileWriter(const std::string &fname) : m_impl(std::make_unique<Impl>()) {
    TDirectory::TContext context;  // TFile::Open makes the new file gDirectory; restore it on return
    m_impl->file.reset(TFile::Open(fname.c_str(), "RECREATE"));
    if (!m_impl->file || m_impl->file->IsZombie())
      throw std::runtime_error("TraceFileWriter: cannot create " + fname);
    TDirectory &dir = *m_impl->file;

    m_impl->metas.open(kTraceFileRecordNames[0], dir);
    m_impl->stages.open(kTraceFileRecordNames[1], dir);
    m_impl->states.open(kTraceFileRecordNames[2], dir);
    m_impl->searches.open(kTraceFileRecordNames[3], dir);
    m_impl->hitMatches.open(kTraceFileRecordNames[4], dir);
    m_impl->kalmanUpdates.open(kTraceFileRecordNames[5], dir);
    m_impl->bkFitUpdates.open(kTraceFileRecordNames[6], dir);

    auto model = ROOT::RNTupleModel::Create();
    m_impl->evKey.make(*model);
    m_impl->nSeedsIn = model->MakeField<std::int32_t>("n_seeds_in", "seeds given to mkFit");
    m_impl->nSeeds = model->MakeField<std::int32_t>("n_seeds", "seeds after cleaning; TrCandMeta::seed indexes them");
    m_impl->nTracks = model->MakeField<std::int32_t>("n_tracks", "mkFit's output tracks, after the duplicate cleaner");
    for (int i = 0; i < 7; ++i)
      m_impl->nRec[i] = model->MakeField<std::int32_t>(kCountNames[i]);
    m_impl->outLabels =
        model->MakeField<std::vector<std::int32_t>>("out_labels", "labels (input seed indices) of the output tracks");
    m_impl->events = ROOT::RNTupleWriter::Append(std::move(model), kEventsName, dir, write_options());
  }

  TraceFileWriter::~TraceFileWriter() { close(); }

  int TraceFileWriter::write(const TraceStore &s, const TraceFileEvent &ev) {
    if (!m_impl->file)
      throw std::runtime_error("TraceFileWriter::write after close");
    TDirectory::TContext context;
    Impl &I = *m_impl;

    const int p = I.passes[{ev.run, ev.lumi, ev.event, ev.module}]++;

    I.metas.fill(ev, p, s.trCandMetas_);
    I.stages.fill(ev, p, s.trCandStages_);
    I.states.fill(ev, p, s.trCandStates_);
    I.searches.fill(ev, p, s.trLayerSearches_);
    I.hitMatches.fill(ev, p, s.trHitMatches_);
    I.kalmanUpdates.fill(ev, p, s.trKalmanUpdates_);
    I.bkFitUpdates.fill(ev, p, s.trBkFitUpdates_);

    I.evKey.set(ev, p);
    *I.nSeedsIn = ev.n_seeds_in;
    *I.nSeeds = ev.n_seeds;
    *I.nTracks = ev.n_tracks;
    const std::size_t sizes[7] = {s.trCandMetas_.size(),
                                  s.trCandStages_.size(),
                                  s.trCandStates_.size(),
                                  s.trLayerSearches_.size(),
                                  s.trHitMatches_.size(),
                                  s.trKalmanUpdates_.size(),
                                  s.trBkFitUpdates_.size()};
    for (int i = 0; i < 7; ++i)
      *I.nRec[i] = sizes[i];
    I.outLabels->assign(ev.out_labels.begin(), ev.out_labels.end());
    I.events->Fill();
    return p;
  }

  void TraceFileWriter::close() {
    if (!m_impl || !m_impl->file)
      return;
    TDirectory::TContext context;
    Impl &I = *m_impl;
    // Destroying a writer commits its RNTuple into the file.
    I.metas.writer.reset();
    I.stages.writer.reset();
    I.states.writer.reset();
    I.searches.writer.reset();
    I.hitMatches.writer.reset();
    I.kalmanUpdates.writer.reset();
    I.bkFitUpdates.writer.reset();
    I.events.reset();
    I.file->Close();
    I.file.reset();
  }

  //==============================================================================
  // Reading
  //==============================================================================

  std::vector<TraceFileEvent> trace_file_events(const std::string &fname) {
    std::vector<TraceFileEvent> evs;
    auto reader = ROOT::RNTupleReader::Open(kEventsName, fname);
    auto vRun = reader->GetView<std::uint32_t>("run");
    auto vLumi = reader->GetView<std::uint32_t>("lumi");
    auto vEvent = reader->GetView<std::uint64_t>("event");
    auto vModule = reader->GetView<std::string>("module");
    auto vPass = reader->GetView<std::int32_t>("pass");
    auto vSeedsIn = reader->GetView<std::int32_t>("n_seeds_in");
    auto vSeeds = reader->GetView<std::int32_t>("n_seeds");
    auto vTracks = reader->GetView<std::int32_t>("n_tracks");
    std::vector<ROOT::RNTupleView<std::int32_t>> vCount;
    for (int k = 0; k < 7; ++k)
      vCount.push_back(reader->GetView<std::int32_t>(kCountNames[k]));
    auto vOut = reader->GetView<std::vector<std::int32_t>>("out_labels");
    for (auto i : reader->GetEntryRange()) {
      TraceFileEvent ev;
      ev.run = vRun(i);
      ev.lumi = vLumi(i);
      ev.event = vEvent(i);
      ev.module = vModule(i);
      ev.pass = vPass(i);
      ev.n_seeds_in = vSeedsIn(i);
      ev.n_seeds = vSeeds(i);
      ev.n_tracks = vTracks(i);
      for (int k = 0; k < 7; ++k)
        ev.n_rec[k] = vCount[k](i);
      const auto &out = vOut(i);
      ev.out_labels.assign(out.begin(), out.end());
      evs.push_back(std::move(ev));
    }
    return evs;
  }

  namespace {

    // Reads the RNTuple of record type R into the vector vec of the stores. The
    // records of one event are contiguous in a file of CMSSW's writer, so the key
    // is looked up only when it changes; any order would load correctly.
    template <class R>
    void load_records(const std::string &fname,
                      int k,
                      std::vector<R> TraceStore::*vec,
                      const std::vector<TraceFileEvent> &events,
                      const std::map<Key, int> &index,
                      const std::vector<TraceStore *> &stores,
                      TraceFileLoadInfo &info) {
      for (std::size_t e = 0; e < stores.size(); ++e) {
        auto &v = stores[e]->*vec;
        v.clear();
        v.reserve(events[e].n_rec[k]);
      }
      auto reader = ROOT::RNTupleReader::Open(kTraceFileRecordNames[k], fname);
      auto vRun = reader->GetView<std::uint32_t>("run");
      auto vLumi = reader->GetView<std::uint32_t>("lumi");
      auto vEvent = reader->GetView<std::uint64_t>("event");
      auto vModule = reader->GetView<std::string>("module");
      auto vPass = reader->GetView<std::int32_t>("pass");
      auto vRec = reader->GetView<R>("rec");

      int idx = -1;
      for (auto i : reader->GetEntryRange()) {
        const std::uint32_t run = vRun(i), lumi = vLumi(i);
        const std::uint64_t event = vEvent(i);
        const int pass = vPass(i);
        const std::string &module = vModule(i);
        if (idx < 0 || run != events[idx].run || lumi != events[idx].lumi || event != events[idx].event ||
            pass != events[idx].pass || module != events[idx].module) {
          auto it = index.find(Key{run, lumi, event, module, pass});
          if (it == index.end())
            throw std::runtime_error(std::string("trace_file_load: a record in ") + kTraceFileRecordNames[k] +
                                     " has no entry in Events");
          idx = it->second;
        }
        auto &v = stores[idx]->*vec;
        const R &r = vRec(i);
        if (r.id != (int)v.size())
          ++info.n_id_misplaced;
        v.push_back(r);
      }
      info.n_records += reader->GetNEntries();

      for (std::size_t e = 0; e < stores.size(); ++e) {
        if ((long long)(stores[e]->*vec).size() != events[e].n_rec[k])
          throw std::runtime_error(std::string("trace_file_load: ") + kTraceFileRecordNames[k] + " of " +
                                   events[e].key_string() + ": " + std::to_string((stores[e]->*vec).size()) +
                                   " records, Events says " + std::to_string(events[e].n_rec[k]));
      }
    }

  }  // namespace

  TraceFileLoadInfo trace_file_load(const std::string &fname,
                                    const std::vector<TraceFileEvent> &events,
                                    const std::function<TraceStore *(int)> &store_for) {
    const auto t0 = std::chrono::steady_clock::now();
    TraceFileLoadInfo info;

    std::map<Key, int> index;
    std::vector<TraceStore *> stores;
    for (int e = 0; e < (int)events.size(); ++e) {
      const TraceFileEvent &ev = events[e];
      if (!index.emplace(Key{ev.run, ev.lumi, ev.event, ev.module, ev.pass}, e).second)
        throw std::runtime_error("trace_file_load: " + ev.key_string() + " appears twice in Events");
      stores.push_back(store_for(e));
      if (stores.back() == nullptr)
        throw std::runtime_error("trace_file_load: no store for " + ev.key_string());
    }

    load_records(fname, 0, &TraceStore::trCandMetas_, events, index, stores, info);
    load_records(fname, 1, &TraceStore::trCandStages_, events, index, stores, info);
    load_records(fname, 2, &TraceStore::trCandStates_, events, index, stores, info);
    load_records(fname, 3, &TraceStore::trLayerSearches_, events, index, stores, info);
    load_records(fname, 4, &TraceStore::trHitMatches_, events, index, stores, info);
    load_records(fname, 5, &TraceStore::trKalmanUpdates_, events, index, stores, info);
    load_records(fname, 6, &TraceStore::trBkFitUpdates_, events, index, stores, info);

    info.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return info;
  }

}  // namespace mkfit
