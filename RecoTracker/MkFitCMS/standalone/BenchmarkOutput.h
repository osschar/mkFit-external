#ifndef RecoTracker_MkFitCMS_standalone_BenchmarkOutput_h
#define RecoTracker_MkFitCMS_standalone_BenchmarkOutput_h

// mkFit --benchmark-output <file>: a JSON summary of the run (machine, build, configuration, times) for the timing
// scans of Bench/. With --build-mimi the building time is that of the forward search alone.

#include <string>
#include <vector>

namespace mkfit {

  struct BenchmarkEvent {
    int event;
    double build_s;
  };

  struct BenchmarkRun {
    std::string command_line;
    std::string input_file;
    std::string builder;        // "mimi-v2p2", "mimi", "ce" or "default"
    std::string loadavg_start;  // benchmark_loadavg() at the start of the event loop
    double event_loop_s = 0;
    double build_s = 0;
    double build_s_after_first_event = 0;
    int n_sim_tracks = 0;
    int n_seed_tracks = 0;
    std::vector<BenchmarkEvent> events;
  };

  // The first line of /proc/loadavg.
  std::string benchmark_loadavg();

  void write_benchmark_json(const std::string &fname, BenchmarkRun run);

}  // namespace mkfit

#endif
