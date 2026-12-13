#include "RecoTracker/MkFitCMS/standalone/BenchmarkOutput.h"

#include "RecoTracker/MkFitCore/interface/Config.h"
#include "RecoTracker/MkFitCore/standalone/ConfigStandalone.h"
#include "RecoTracker/MkFitCore/src/Matrix.h"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <thread>
#include <unistd.h>

namespace {
  std::string read_first_line(const char* path) {
    std::ifstream f(path);
    std::string s;
    if (f)
      std::getline(f, s);
    return s;
  }

  std::string cpu_model_name() {
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
      if (line.rfind("model name", 0) == 0) {
        auto p = line.find(':');
        if (p != std::string::npos && p + 2 <= line.size())
          return line.substr(p + 2);
      }
    }
    return "";
  }

  // The instruction set the compiler targeted, from its predefined macros.
  const char* build_isa() {
#if defined(__AVX512F__)
    return "avx512";
#elif defined(__AVX2__)
    return "avx2";
#elif defined(__AVX__)
    return "avx";
#elif defined(__SSE4_2__)
    return "sse4.2";
#elif defined(__SSE3__)
    return "sse3";
#else
    return "none";
#endif
  }

  constexpr bool k_fma =
#if defined(__FMA__)
      true;
#else
      false;
#endif
  constexpr bool k_intrinsics =
#if defined(MPLEX_USE_INTRINSICS)
      true;
#else
      false;
#endif
  constexpr bool k_with_root =
#if defined(MKFIT_WITH_ROOT)
      true;
#else
      false;
#endif
  constexpr bool k_tbb_serial =
#if defined(TBB_DEBUG)
      true;
#else
      false;
#endif
  constexpr bool k_trace =
#if defined(MKFIT_TRACE)
      true;
#else
      false;
#endif
}  // namespace

namespace mkfit {

  std::string benchmark_loadavg() { return read_first_line("/proc/loadavg"); }

  void write_benchmark_json(const std::string& fname, BenchmarkRun run) {
    char host[256] = {0};
    gethostname(host, sizeof(host) - 1);
    char date[64] = {0};
    std::time_t now = std::time(nullptr);
    std::strftime(date, sizeof(date), "%FT%T%z", std::localtime(&now));

    std::sort(run.events.begin(), run.events.end(), [](const BenchmarkEvent& a, const BenchmarkEvent& b) {
      return a.event < b.event;
    });
    nlohmann::ordered_json ev = nlohmann::ordered_json::array();
    for (const auto& e : run.events)
      ev.push_back({{"event", e.event}, {"build_s", e.build_s}});

    nlohmann::ordered_json j;
    j["format"] = "mkfit-benchmark-1";
    j["date"] = date;
    j["host"] = {{"name", host},
                 {"cpu", cpu_model_name()},
                 {"hardware_threads", std::thread::hardware_concurrency()},
                 {"governor", read_first_line("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor")},
                 {"intel_no_turbo", read_first_line("/sys/devices/system/cpu/intel_pstate/no_turbo")},
                 {"cpufreq_boost", read_first_line("/sys/devices/system/cpu/cpufreq/boost")},
                 {"loadavg_start", run.loadavg_start},
                 {"loadavg_end", benchmark_loadavg()}};
    j["build"] = {{"compiler", __VERSION__},
                  {"isa", build_isa()},
                  {"fma", k_fma},
                  {"mpt_size", MPT_SIZE},
                  {"intrinsics", k_intrinsics},
                  {"with_root", k_with_root},
                  {"tbb_serial", k_tbb_serial},
                  {"trace", k_trace}};
    j["run"] = {{"command_line", run.command_line},
                {"input_file", run.input_file},
                {"geom", Config::geomPlugin},
                {"events", Config::nEvents},
                {"loop_over_file", Config::loopOverFile},
                {"threads", Config::numThreadsFinder},
                {"events_in_flight", Config::numThreadsEvents},
                {"seeds_per_task", Config::numSeedsPerTask},
                {"best_out_of", Config::finderReportBestOutOfN},
                {"builder", run.builder},
                {"iterations", Config::nItersCMSSW},
                {"backward_fit", Config::backwardFit},
                {"remove_duplicates", Config::removeDuplicates}};
    j["result"] = {{"event_loop_s", run.event_loop_s},
                   {"event_loop_s_per_event", Config::nEvents > 0 ? run.event_loop_s / Config::nEvents : 0.0},
                   {"build_s", run.build_s},
                   {"build_s_after_first_event", run.build_s_after_first_event},
                   {"sim_tracks", run.n_sim_tracks},
                   {"seed_tracks", run.n_seed_tracks},
                   {"per_event", ev}};

    std::ofstream out(fname);
    if (!out) {
      fprintf(stderr, "--benchmark-output: cannot write %s\n", fname.c_str());
      return;
    }
    out << j.dump(1) << "\n";
    printf("Benchmark summary written to %s\n", fname.c_str());
  }

}  // namespace mkfit
