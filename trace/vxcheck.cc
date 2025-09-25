#include "parser.h"
#include "cmdline.h"
#include <cxxopts.hpp>
#include <fmt/core.h>

using namespace rad;

static void remove_skipped_requests(const CompareSpec &spec,
                                    RequestTable &table) {
  std::vector<size_t> remove_todo;

  for (auto &[seq_id, record] : table.map_) {
    // make sure to not remove skippable requests that are pending, because
    // there may be future responses in a later parsed chunk that need to be
    // matched to them
    if (!record.all_answered()) {
      continue;
    }

    // if any of the SIMD lanes belongs to the skip region, it counts as skip
    bool skip = false;
    for (const auto &region : spec.skip_addresses) {
      for (size_t i = 0; i < record.valid.size(); i++) {
        if (record.valid[i] && region.first <= record.address[i] &&
            record.address[i] < region.second) {
          skip = true;
          break;
        }
      }
    }
    for (const auto &region : spec.skip_pcs) {
      if (region.first <= record.pc && record.pc < region.second) {
        skip = true;
        break;
      }
    }
    if (skip) {
      // can't remove from rtl_table while traversing the table in the loop;
      // save to a todo list, remove later
      remove_todo.push_back(seq_id);
      continue;
    }
  }

  for (const auto seq_id : remove_todo) {
    table.remove(seq_id);
  }
}

void compare(const CompareSpec &spec, RequestTable &rtl_table,
             RequestTable &simx_table, bool verbose = false) {
  std::vector<size_t> remove_todo;

  // remove all skipped requests from the simx table in advance.  this speeds
  // up the N:M matching process
  remove_skipped_requests(spec, rtl_table);
  remove_skipped_requests(spec, simx_table);

  fmt::print("comparing {} rtl records against {} simx records\n",
             rtl_table.count(), simx_table.count());

  for (auto &[seq_id, needle] : rtl_table.map_) {
    if (!needle.all_answered()) {
      continue;
    }

    if (verbose) {
      fmt::print(stderr, "matching needle:\n");
      needle.print(verbose);
    }

    // note: it's confusing which is needle and which is hay between rtl and
    // simx, could be good to have a simple way to fix this
    auto [simx_seq_id, match] = simx_table.match(spec, needle);
    if (match) {
      remove_todo.push_back(seq_id);
      // simx record, being SIMD lane-wide, may have lanes not matched yet
      if (match->all_matched()) {
        simx_table.remove(simx_seq_id);
      }
      if (verbose) {
        fmt::print(stderr, "match succeeded!!\n");
      }
    } else {
      if (verbose) {
        fmt::print(stderr, "match failed for needle:\n");
        needle.print(verbose);
      }
    }
  }

  for (const auto seq_id : remove_todo) {
    rtl_table.remove(seq_id);
  }
}

int main(int argc, char **argv) {
  cxxopts::Options options{
      argv[0], "memory access verification tool using Vortex core traces"};

  int num_cores = 1;
  int num_warps = 4;
  int num_lanes = 4;
  int num_lsu_lanes = 4;

  // clang-format off
  options.add_options()
    ("rtl_trace", "RTL trace file",
     cxxopts::value<std::string>()->default_value("../stimuli/sgemm.vcs.cores1.log"))
    ("simx_trace", "simx trace file",
     cxxopts::value<std::string>()->default_value("../stimuli/sgemm.simx.cores1.log"))
    ("f,golden", "binary that contains golden reference values for a given memory region",
     cxxopts::value<std::string>()->default_value("unknown"))
    ("c,num-cores", "number of cores",
     cxxopts::value<decltype(num_cores)>()->default_value("1"))
    ("w,num-warps", "number of warps",
     cxxopts::value<decltype(num_warps)>()->default_value("4"))
    ("t,num-lanes", "number of SIMD lanes (threads)",
     cxxopts::value<decltype(num_lanes)>()->default_value("4"))
    ("l,num-lsu-lanes", "number of LSU lanes",
     cxxopts::value<decltype(num_lanes)>()->default_value("4"))
    ("ignore", "memory address regions to skip cross-verifying\nex: --ignore=0x0000-0x4000",
     cxxopts::value<std::vector<std::string>>())
    ("ignore-pc", "PC regions to skip cross-verifying; range is half-open.\n"
                  "Ex: --ignore-pc=0x80000b00-0x80000d00 skips PCs in b00..cfc",
     cxxopts::value<std::vector<std::string>>())
    ("translate", "memory address regions to skip cross-verifying\n"
     "ex: --translate=0x20000-0x28000:0x101000-0x102000: "
     "translate 0x20000-0x28000 of RTL log to 0x101000-0x102000 of simx log",
     cxxopts::value<std::vector<std::string>>())
    ("v,verbose", "Verbose output",
     cxxopts::value<bool>()->default_value("false"))
    ("h,help", "Print usage");
  // clang-format on

  options.show_positional_help();
  options.parse_positional({"rtl_trace", "simx_trace"});

  auto result = options.parse(argc, argv);
  if (result.count("help")) {
    fmt::print("{}", options.help());
    exit(EXIT_SUCCESS);
  }

  if (result.count("golden")) {
    auto golden = result["golden"].as<std::string>();
  }

  if (result.count("num-cores")) {
    num_cores = result["num-warps"].as<decltype(num_cores)>();
  }
  if (result.count("num-warps")) {
    num_warps = result["num-warps"].as<decltype(num_warps)>();
  }
  if (result.count("num-lanes")) {
    num_lanes = result["num-lanes"].as<decltype(num_lanes)>();
  }
  if (result.count("num-lsu-lanes")) {
    num_lsu_lanes = result["num-lsu-lanes"].as<decltype(num_lsu_lanes)>();
  }

  CompareSpec spec;
  if (result.count("ignore")) {
    auto strs = result["ignore"].as<std::vector<std::string>>();
    for (const auto &str : strs) {
      if (!parse_ignore_argument(str, spec, false)) {
        fmt::print(stderr, "error: cannot parse --ignore argument: {}\n", str);
        exit(EXIT_FAILURE);
      }
    }
  }

  if (result.count("ignore-pc")) {
    auto strs = result["ignore-pc"].as<std::vector<std::string>>();
    for (const auto &str : strs) {
      if (!parse_ignore_argument(str, spec, true)) {
        fmt::print(stderr, "error: cannot parse --ignore argument: {}\n", str);
        exit(EXIT_FAILURE);
      }
    }
  }

  if (result.count("translate")) {
    auto strs = result["translate"].as<std::vector<std::string>>();
    for (const auto &str : strs) {
      if (!parse_translate_argument(str, spec)) {
        fmt::print(stderr, "error: cannot parse --translate argument: {}\n",
                   str);
        exit(EXIT_FAILURE);
      }
    }
  }

  auto tracefile_rtl = result["rtl_trace"].as<std::string>();
  auto tracefile_simx = result["simx_trace"].as<std::string>();
  fmt::print("RTL trace file: {}\n", tracefile_rtl);
  fmt::print("simx trace file: {}\n", tracefile_simx);

  VxRTLTraceParser rtl_parser{tracefile_rtl, num_cores, num_warps,
                              num_lanes, num_lsu_lanes};
  if (result["verbose"].as<bool>()) {
    rtl_parser.verbose = true;
  }

  VxSimxTraceParser simx_parser{tracefile_simx, num_cores, num_warps, num_lanes};
  if (result["verbose"].as<bool>()) {
    simx_parser.verbose = true;
  }

  auto &rtl_table = rtl_parser.table();
  auto &simx_table = simx_parser.table();

  while (true) {
    bool rtl_next = false;
    bool simx_next = false;

    // parse both files by chunks of this size
    constexpr int interval = 10000;

    fmt::print("parsing rtl log.......\n");
    for (int i = 0; i < interval; i++) {
      if (!(rtl_next = rtl_parser.next())) {
        break;
      }
      rtl_parser.parse();
    }

    fmt::print("parsing simx log.......\n");
    for (int i = 0; i < interval; i++) {
      if (!(simx_next = simx_parser.next())) {
        break;
      }
      simx_parser.parse();
    }

    fmt::print("finished parsing: {} rtl records, {} simx records\n",
               rtl_table.count(), simx_table.count());

    fmt::print("comparing requests.......\n");
    compare(spec, rtl_table, simx_table);

    fmt::print("unmatched rtl requests: {} (reserve: {})\n",
               rtl_table.count(), rtl_table.map_.size());
    fmt::print("unmatched simx requests: {} (reserve: {})\n",
               simx_table.count(), simx_table.map_.size());

    if (!rtl_next && !simx_next) {
      break;
    }
  }

  if (rtl_table.count() > 0) {
    fmt::print(
        "contents of rtl_table: =====================================\n");
    rtl_table.print();
  }
  if (simx_table.count() > 0) {
    fmt::print(
        "contents of simx_table: =====================================\n");
    simx_table.print();
  }

  bool success = false;
  if (rtl_table.count() > 0) {
    fmt::print("FAIL: {} unmatched requests in rtl table\n",
               rtl_table.count());
  }
  if (simx_table.count() > 0) {
    fmt::print("FAIL: {} unmatched requests in simx table\n",
               simx_table.count());
  }
  if (rtl_table.count() == 0 && simx_table.count() == 0) {
    fmt::print("SUCCESS: all requests matched between rtl and simx\n");
    success = true;
  }

  return success ? 0 : 1;
}
