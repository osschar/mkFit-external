#include "RecoTracker/MkFitCore/standalone/RdfTrace/TraceFile.h"

#include "RecoTracker/MkFitCore/standalone/Event.h"

#include "ROOT/RNTupleModel.hxx"
#include "ROOT/RNTupleReader.hxx"
#include "ROOT/RNTupleWriteOptions.hxx"
#include "ROOT/RNTupleWriter.hxx"
#include "TDirectory.h"
#include "TFile.h"
#include "TKey.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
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

    // Seeds, Tracks, SimTracks: one entry per track. Names, types and descriptions
    // as in CMSSW's TraceRNTupleWriter.
    struct TrackTuple {
      KeyFields key;
      std::shared_ptr<std::int32_t> idx, label, n_found;
      std::shared_ptr<TrackState> state;
      std::shared_ptr<float> chi2, score;
      std::shared_ptr<std::uint32_t> status;
      std::shared_ptr<std::vector<std::int32_t>> hit_lyr, hit_idx;
      std::unique_ptr<ROOT::RNTupleWriter> writer;

      void open(const char *name, const char *what, TDirectory &dir) {
        auto model = ROOT::RNTupleModel::Create();
        key.make(*model);
        idx = model->MakeField<std::int32_t>("idx", what);
        label = model->MakeField<std::int32_t>("label");
        state = model->MakeField<TrackState>("state");
        chi2 = model->MakeField<float>("chi2");
        score = model->MakeField<float>("score");
        status = model->MakeField<std::uint32_t>("status", "mkfit::Track::Status as its 32 bits");
        n_found = model->MakeField<std::int32_t>("n_found", "found hits, as Track::nFoundHits()");
        hit_lyr = model->MakeField<std::vector<std::int32_t>>("hit_lyr",
                                                              "HitOnTrack::layer of the hits on the track, in order");
        hit_idx = model->MakeField<std::vector<std::int32_t>>("hit_idx",
                                                              "HitOnTrack::index of the hits on the track, in order");
        writer = ROOT::RNTupleWriter::Append(std::move(model), name, dir, write_options());
      }
      void fill(const TraceFileEvent &ev, int p, const TrackVec &v) {
        static_assert(sizeof(Track::Status) == sizeof(std::uint32_t));
        key.set(ev, p);
        for (int i = 0; i < (int)v.size(); ++i) {
          const Track &t = v[i];
          *idx = i;
          *label = t.label();
          *state = t.state();
          *chi2 = t.chi2();
          *score = t.score();
          const Track::Status st = t.getStatus();
          std::memcpy(status.get(), &st, sizeof(std::uint32_t));
          *n_found = t.nFoundHits();
          const int n = t.nTotalHits();
          hit_lyr->resize(n);
          hit_idx->resize(n);
          for (int h = 0; h < n; ++h) {
            const HitOnTrack hot = t.getHitOnTrack(h);
            (*hit_lyr)[h] = hot.layer;
            (*hit_idx)[h] = hot.index;
          }
          writer->Fill();
        }
      }
    };

    struct TruthHitsTuple {
      KeyFields key;
      std::shared_ptr<std::int32_t> layer, n_hits;
      std::shared_ptr<std::vector<std::int32_t>> hit, sim;
      std::unique_ptr<ROOT::RNTupleWriter> writer;

      void open(TDirectory &dir) {
        auto model = ROOT::RNTupleModel::Create();
        key.make(*model);
        layer = model->MakeField<std::int32_t>("layer");
        n_hits = model->MakeField<std::int32_t>("n_hits", "1 + the largest index of a hit in the layer");
        hit = model->MakeField<std::vector<std::int32_t>>("hit", "indices of the hits that have a sim track");
        sim = model->MakeField<std::vector<std::int32_t>>("sim", "their sim track, an index into SimTracks");
        writer = ROOT::RNTupleWriter::Append(std::move(model), "TruthHits", dir, write_options());
      }
      void fill(const TraceFileEvent &ev, int p, const std::vector<TraceFileTruth::LayerHits> &v) {
        key.set(ev, p);
        for (const auto &l : v) {
          *layer = l.layer;
          *n_hits = l.n_hits;
          hit->assign(l.hit.begin(), l.hit.end());
          sim->assign(l.sim.begin(), l.sim.end());
          writer->Fill();
        }
      }
    };

    struct TruthSeedsTuple {
      KeyFields key;
      std::shared_ptr<std::int32_t> seed, sim, best_sim;
      std::shared_ptr<float> sim_frac, best_frac;
      std::unique_ptr<ROOT::RNTupleWriter> writer;

      void open(TDirectory &dir) {
        auto model = ROOT::RNTupleModel::Create();
        key.make(*model);
        seed = model->MakeField<std::int32_t>("seed", "index in the input seed collection, the mkFit seed's label");
        sim = model->MakeField<std::int32_t>("sim", "best sim track of the seed-to-TrackingParticle association, -1 none");
        sim_frac = model->MakeField<float>("sim_frac", "its quality, the shared fraction");
        best_sim =
            model->MakeField<std::int32_t>("best_sim", "sim track with most of the seed's clusters, at least 3; -1 none");
        best_frac = model->MakeField<float>("best_frac", "the fraction of the seed's clusters it has");
        writer = ROOT::RNTupleWriter::Append(std::move(model), "TruthSeeds", dir, write_options());
      }
      void fill(const TraceFileEvent &ev, int p, const std::vector<TraceFileTruth::SeedSim> &v) {
        key.set(ev, p);
        for (const auto &t : v) {
          *seed = t.seed;
          *sim = t.sim;
          *sim_frac = t.sim_frac;
          *best_sim = t.best_sim;
          *best_frac = t.best_frac;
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

    TrackTuple seeds, tracks, simTracks;
    TruthHitsTuple truthHits;
    TruthSeedsTuple truthSeeds;

    std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint64_t, std::string>, int> passes, truthPasses;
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

    m_impl->seeds.open("Seeds", "the seed's index after mkFit's seed cleaning, TrCandMeta::seed", dir);
    m_impl->tracks.open("Tracks", "the track's index in mkFit's output", dir);
    m_impl->truthHits.open(dir);
    m_impl->simTracks.open("SimTracks", "the sim track's index, also its label", dir);
    m_impl->truthSeeds.open(dir);
  }

  TraceFileWriter::~TraceFileWriter() { close(); }

  int TraceFileWriter::write(const TraceStore &s, const TraceFileEvent &ev, const TraceFileExtras *x) {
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

    if (x && x->has_seeds)
      I.seeds.fill(ev, p, x->seeds);
    if (x && x->has_tracks)
      I.tracks.fill(ev, p, x->tracks);
    if (x && x->has_truth) {
      const int tp = I.truthPasses[{ev.run, ev.lumi, ev.event, ev.module}]++;
      I.truthHits.fill(ev, tp, x->truth.layers);
      I.simTracks.fill(ev, tp, x->truth.simTracks);
      I.truthSeeds.fill(ev, tp, x->truth.seeds);
    }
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
    I.seeds.writer.reset();
    I.tracks.writer.reset();
    I.truthHits.writer.reset();
    I.simTracks.writer.reset();
    I.truthSeeds.writer.reset();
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

  //==============================================================================
  // Seeds, Tracks and the truth
  //==============================================================================

  namespace {

    bool file_has_rntuple(TFile &f, const char *name) {
      const TKey *k = f.GetKey(name);
      return k && std::strcmp(k->GetClassName(), "ROOT::RNTuple") == 0;
    }

    // A track from its row of Seeds, Tracks or SimTracks.
    Track make_track(int label,
                     const TrackState &state,
                     float chi2,
                     float score,
                     std::uint32_t status,
                     int n_found,
                     const std::vector<std::int32_t> &lyr,
                     const std::vector<std::int32_t> &idx) {
      Track t(state, chi2, label, 0, nullptr);
      const int n = lyr.size();
      t.resizeHits(n, n_found);
      for (int h = 0; h < n; ++h)
        t.setHitIdxAtPos(h, HitOnTrack(idx[h], lyr[h]));
      t.setScore(score);
      Track::Status st;
      std::memcpy(static_cast<void *>(&st), &status, sizeof(std::uint32_t));
      t.setStatus(st);
      return t;
    }

    // Calls row(event index, entry) for every entry of the RNTuple name, the event found by the entry's key; entries
    // whose key has no event are counted in n_orphans, or throw when orphans_throw.
    template <class F>
    void for_each_row(ROOT::RNTupleReader &reader,
                      const char *name,
                      const std::map<Key, int> &index,
                      bool orphans_throw,
                      long long &n_orphans,
                      F &&row) {
      auto vRun = reader.GetView<std::uint32_t>("run");
      auto vLumi = reader.GetView<std::uint32_t>("lumi");
      auto vEvent = reader.GetView<std::uint64_t>("event");
      auto vModule = reader.GetView<std::string>("module");
      auto vPass = reader.GetView<std::int32_t>("pass");
      Key last;
      int idx = -2;
      for (auto i : reader.GetEntryRange()) {
        Key k{vRun(i), vLumi(i), vEvent(i), vModule(i), vPass(i)};
        if (idx == -2 || k != last) {
          auto it = index.find(k);
          idx = it == index.end() ? -1 : it->second;
          last = k;
        }
        if (idx < 0) {
          if (orphans_throw)
            throw std::runtime_error(std::string("trace_file_load_extras: an entry of ") + name +
                                     " has no entry in Events");
          ++n_orphans;
          continue;
        }
        row(idx, i);
      }
    }

    // Reads Seeds, Tracks or SimTracks into (extras[e].*member)(...) via get(e).
    template <class G>
    void load_tracks(const std::string &fname,
                     const char *name,
                     const std::map<Key, int> &index,
                     bool orphans_throw,
                     long long &n_orphans,
                     G &&get) {
      auto reader = ROOT::RNTupleReader::Open(name, fname);
      auto vIdx = reader->GetView<std::int32_t>("idx");
      auto vLabel = reader->GetView<std::int32_t>("label");
      auto vState = reader->GetView<TrackState>("state");
      auto vChi2 = reader->GetView<float>("chi2");
      auto vScore = reader->GetView<float>("score");
      auto vStatus = reader->GetView<std::uint32_t>("status");
      auto vNFound = reader->GetView<std::int32_t>("n_found");
      auto vLyr = reader->GetView<std::vector<std::int32_t>>("hit_lyr");
      auto vHit = reader->GetView<std::vector<std::int32_t>>("hit_idx");
      for_each_row(*reader, name, index, orphans_throw, n_orphans, [&](int e, ROOT::NTupleSize_t i) {
        TrackVec &v = get(e);
        if (vIdx(i) != (int)v.size())
          throw std::runtime_error(std::string("trace_file_load_extras: ") + name + " entry " + std::to_string(i) +
                                   " has idx " + std::to_string(vIdx(i)) + ", expected " + std::to_string(v.size()));
        v.push_back(make_track(vLabel(i), vState(i), vChi2(i), vScore(i), vStatus(i), vNFound(i), vLyr(i), vHit(i)));
      });
    }

  }  // namespace

  TraceFileExtrasInfo trace_file_load_extras(const std::string &fname,
                                             const std::vector<TraceFileEvent> &events,
                                             std::vector<TraceFileExtras> &extras) {
    const auto t0 = std::chrono::steady_clock::now();
    TraceFileExtrasInfo info;
    extras.clear();
    extras.resize(events.size());

    std::map<Key, int> index;
    for (int e = 0; e < (int)events.size(); ++e)
      index.emplace(Key{events[e].run, events[e].lumi, events[e].event, events[e].module, events[e].pass}, e);

    std::unique_ptr<TFile> f(TFile::Open(fname.c_str(), "READ"));
    if (!f || f->IsZombie())
      throw std::runtime_error("trace_file_load_extras: cannot open " + fname);

    info.file_has_tracks = file_has_rntuple(*f, "Seeds") && file_has_rntuple(*f, "Tracks");
    info.file_has_truth =
        file_has_rntuple(*f, "TruthHits") && file_has_rntuple(*f, "SimTracks") && file_has_rntuple(*f, "TruthSeeds");

    if (info.file_has_tracks) {
      long long none = 0;
      load_tracks(fname, "Seeds", index, true, none, [&](int e) -> TrackVec & { return extras[e].seeds; });
      load_tracks(fname, "Tracks", index, true, none, [&](int e) -> TrackVec & { return extras[e].tracks; });
      for (int e = 0; e < (int)events.size(); ++e) {
        TraceFileExtras &x = extras[e];
        if ((int)x.seeds.size() != events[e].n_seeds || (int)x.tracks.size() != events[e].n_tracks)
          throw std::runtime_error("trace_file_load_extras: " + events[e].key_string() + ": " +
                                   std::to_string(x.seeds.size()) + " seeds and " + std::to_string(x.tracks.size()) +
                                   " tracks, Events says " + std::to_string(events[e].n_seeds) + " and " +
                                   std::to_string(events[e].n_tracks));
        x.has_seeds = x.has_tracks = true;
        ++info.n_with_seeds;
        ++info.n_with_tracks;
      }
    }

    if (info.file_has_truth) {
      // The truth's passes are its own; an event takes the truth of the same pass.
      load_tracks(fname, "SimTracks", index, false, info.n_orphans, [&](int e) -> TrackVec & {
        extras[e].has_truth = true;
        return extras[e].truth.simTracks;
      });
      {
        auto reader = ROOT::RNTupleReader::Open("TruthHits", fname);
        auto vLayer = reader->GetView<std::int32_t>("layer");
        auto vNHits = reader->GetView<std::int32_t>("n_hits");
        auto vHit = reader->GetView<std::vector<std::int32_t>>("hit");
        auto vSim = reader->GetView<std::vector<std::int32_t>>("sim");
        for_each_row(*reader, "TruthHits", index, false, info.n_orphans, [&](int e, ROOT::NTupleSize_t i) {
          extras[e].has_truth = true;
          TraceFileTruth::LayerHits &l = extras[e].truth.layers.emplace_back();
          l.layer = vLayer(i);
          l.n_hits = vNHits(i);
          const auto &h = vHit(i);
          const auto &sm = vSim(i);
          l.hit.assign(h.begin(), h.end());
          l.sim.assign(sm.begin(), sm.end());
        });
      }
      {
        auto reader = ROOT::RNTupleReader::Open("TruthSeeds", fname);
        auto vSeed = reader->GetView<std::int32_t>("seed");
        auto vSim = reader->GetView<std::int32_t>("sim");
        auto vSimFrac = reader->GetView<float>("sim_frac");
        auto vBest = reader->GetView<std::int32_t>("best_sim");
        auto vBestFrac = reader->GetView<float>("best_frac");
        for_each_row(*reader, "TruthSeeds", index, false, info.n_orphans, [&](int e, ROOT::NTupleSize_t i) {
          TraceFileTruth::SeedSim &t = extras[e].truth.seeds.emplace_back();
          t.seed = vSeed(i);
          t.sim = vSim(i);
          t.sim_frac = vSimFrac(i);
          t.best_sim = vBest(i);
          t.best_frac = vBestFrac(i);
        });
      }
      for (const TraceFileExtras &x : extras)
        info.n_with_truth += x.has_truth;
    }

    info.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return info;
  }

  void trace_file_set_event(Event &ev, TraceFileExtras &x, int n_layers) {
    ev.seedTracks_ = x.seeds;
    ev.candidateTracks_ = x.tracks;
    if (!x.has_truth) {
      ev.trSeeds_ = ev.seedTracks_;
      ev.build_trace_maps();
      return;
    }

    // The index space of each layer: what the truth says, enlarged to every hit index a track or a record holds.
    std::vector<int> size(n_layers, 0);
    auto need = [&](int lyr, int idx) {
      if (lyr >= 0 && lyr < n_layers && idx >= 0)
        size[lyr] = std::max(size[lyr], idx + 1);
    };
    for (const auto &l : x.truth.layers)
      if (l.layer >= 0 && l.layer < n_layers)
        size[l.layer] = std::max(size[l.layer], l.n_hits);
    for (const TrackVec *tv : {&x.seeds, &x.tracks, &x.truth.simTracks})
      for (const Track &t : *tv)
        for (int h = 0; h < t.nTotalHits(); ++h)
          need(t.getHitLyr(h), t.getHitIdx(h));
    for (const TrHitMatch &m : ev.trHitMatches_)
      need(m.layer, m.hit);
    for (const TrBkFitUpdate &u : ev.trBkFitUpdates_)
      need(u.layer, u.hit);

    // A hit without a sim track points at one shared entry with mcTrackID -1; a hit with one at its own entry.
    ev.simHitsInfo_.clear();
    ev.simHitsInfo_.emplace_back(-1, -1, -1, 0);
    ev.layerHits_.assign(n_layers, HitVec());
    for (int l = 0; l < n_layers; ++l)
      ev.layerHits_[l].assign(size[l], Hit(SVector3(), SMatrixSym33(), 0));
    for (const auto &l : x.truth.layers) {
      if (l.layer < 0 || l.layer >= n_layers)
        continue;
      for (std::size_t k = 0; k < l.hit.size(); ++k) {
        const int id = ev.simHitsInfo_.size();
        ev.simHitsInfo_.emplace_back(l.sim[k], l.layer, l.hit[k], id);
        ev.layerHits_[l.layer][l.hit[k]] = Hit(SVector3(), SMatrixSym33(), id);
      }
    }
    ev.simTracks_ = x.truth.simTracks;

    // As Shell::ProcessEventStd() leaves the Event.
    ev.filterOutMislabeledHitsInSimTracks();
    ev.setCurrentSeedTracks(ev.seedTracks_);
    apply_trace_truth(ev, ev);
    ev.build_trace_maps_etc();
  }

  TraceFileExtras trace_file_extras_of(const Event &ev) {
    TraceFileExtras x;
    x.has_seeds = x.has_tracks = true;
    x.seeds = ev.trSeeds_;
    x.tracks = ev.candidateTracks_;
    x.has_truth = !ev.simTracks_.empty();
    if (!x.has_truth)
      return x;
    TraceFileTruth &t = x.truth;
    for (int l = 0; l < (int)ev.layerHits_.size(); ++l) {
      TraceFileTruth::LayerHits &lh = t.layers.emplace_back();
      lh.layer = l;
      lh.n_hits = ev.layerHits_[l].size();
      for (int h = 0; h < lh.n_hits; ++h) {
        const int mc = ev.layerHits_[l][h].mcHitID();
        const int sim = mc >= 0 && mc < (int)ev.simHitsInfo_.size() ? ev.simHitsInfo_[mc].mcTrackID() : -1;
        if (sim >= 0) {
          lh.hit.push_back(h);
          lh.sim.push_back(sim);
        }
      }
    }
    t.simTracks = ev.simTracks_;
    for (int i = 0; i < (int)ev.seedTracks_.size(); ++i) {
      TraceFileTruth::SeedSim &s = t.seeds.emplace_back();
      s.seed = i;
      s.sim = ev.seedTracks_[i].label();
    }
    return x;
  }

}  // namespace mkfit
