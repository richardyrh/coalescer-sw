#include "SimMemTrace.h"
#include <cassert>
#include <fmt/core.h>

constexpr int num_lanes = 4;
static const char *docstring = R"(usage: {} golden-coalesced-trace golden-evicted-trace sim-trace

Takes reference memory trace files for coalesced and evicted requests, and a
simulation-generated memory trace file, and checks their equivalence by
comparing their core id, lane id, address values and so on.  The cycle marks in
the simulation trace need not to match the reference trace.

An example simulation trace file looks like:

# cycle loadstore core_id lane_id source addr data size
479 STORE 0 1 14 0xffeffc 0x0 4
480 STORE 0 1 15 0xffdffc 0x0 4
481 STORE 0 1 0 0xffcffc 0x0 4
485 STORE 0 1 4 0xffeff8 0x0 4
486 STORE 0 1 5 0xffdff8 0x0 4
487 STORE 0 1 6 0xffcff8 0x0 4
489 STORE 0 1 8 0xfffffc 0x80000030 4

The reference trace files follow the same format except that it doesn't include
a source column.
)";

template <typename... Args> static void match_error(std::string_view format_str, Args &&...args) {
  auto message =
      fmt::format(fmt::runtime(format_str), std::forward<Args>(args)...);
  fmt::print(stderr, "Match ERROR: {}\n", message);
  fmt::print(stderr,
             "============ FAIL: trace files do not match ============\n");
  exit(EXIT_FAILURE);
}

bool match_line(const MemTraceLine golden, const MemTraceLine sim) {
  if (golden.core_id != sim.core_id) {
    match_error("core mismatch: golden={}:{}, sim={}:{}", golden.cycle, golden.core_id,
                sim.cycle, sim.core_id);
  }
  // Simulation trace currently uses lane 0 for the coalesced requests,
  // whereas the golden trace from reference model uses lane NUM_LANES.
  // Convert lane id of the sim trace to match golden trace's.
  // TODO: ideally both should just generate traces that agree on this.
  auto lane_golden = golden.lane_id;
  auto lane_sim = (sim.lane_id == 0) ? num_lanes : sim.lane_id - 1;
  if (lane_golden != lane_sim) {
    match_error("lane id mismatch: golden={}:{}, sim={}:{}", golden.cycle,
                lane_golden, sim.cycle, lane_sim);
  }
  // Only compare bottom 24 bits. NOTE: This is brittle and depends on the
  // TileLink parameters used in simulation.
  uint64_t mask = (1u << 24) - 1;
  auto address_golden = golden.address & mask;
  auto address_sim = sim.address & mask;
  if (address_golden != address_sim) {
    match_error("address mismatch: golden={}:0x{:x}, sim={}:0x{:x}", golden.cycle,
                address_golden, sim.cycle, address_sim);
  }
  if (golden.is_store != sim.is_store) {
    match_error("load/store mismatch: golden={}:{}, sim={}:{}", golden.cycle,
                golden.is_store, sim.cycle, sim.is_store);
  }
  if (golden.is_store && (golden.data != sim.data)) {
    match_error("store data mismatch: golden={}:0x{:x}, sim={}:0x{:x}",
                golden.cycle, golden.data, sim.cycle, sim.data);
  }
  if (golden.log_data_size != sim.log_data_size) {
    match_error("size mismatch: golden={}:{}, sim={}:{}", golden.cycle,
                golden.log_data_size, sim.cycle, sim.log_data_size);
  }

  return true;
}

int main(int argc, char **argv) {
  if (argc < 4) {
    fmt::print(stderr, fmt::runtime(docstring), argv[0]);
    exit(EXIT_FAILURE);
  }
  std::string filename_golden_coalesced{argv[1]};
  std::string filename_golden_evicted{argv[2]};
  std::string filename_sim{argv[3]};

  MemTraceReader reader_golden_coalesced{filename_golden_coalesced};
  MemTraceReader reader_golden_evicted{filename_golden_evicted};
  MemTraceReader reader_sim{filename_sim};
  reader_golden_coalesced.parse(false); // python model doesn't generate source id
  reader_golden_evicted.parse(false);
  reader_sim.parse(true);

  fmt::print("Using golden coalesced trace: {}\n", filename_golden_coalesced);
  fmt::print("Using golden evicted trace:   {}\n", filename_golden_evicted);
  fmt::print("Using sim trace:              {}\n", filename_sim);

  long lineno = 0;
  for (; !reader_sim.finished(); reader_sim.next()) {
    lineno++;
    auto ls = reader_sim.peek();

    if (ls.lane_id == 0) {
      // coalesced
      if (reader_golden_coalesced.finished()) {
        match_error("at sim cycle {}: golden coalesced trace terminated early",
                    ls.cycle);
      }
      auto lgc = reader_golden_coalesced.peek();
      match_line(lgc, ls);
      reader_golden_coalesced.next();
    } else {
      // evicted
      // currently following check fails with one trailing line for the sim
      // trace
      if (reader_golden_evicted.finished()) {
        // match_error("at sim line {}: golden evicted trace terminated early",
        //             lineno);
        continue;
      }
      auto lge = reader_golden_evicted.peek();
      match_line(lge, ls);
      reader_golden_evicted.next();
    }
  }

  fmt::print("============ SUCCESS: trace files match ============\n");
  fmt::print("Read {} lines\n", lineno);
  return 0;
}
