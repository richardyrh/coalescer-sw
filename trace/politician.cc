#include "parser.h"
#include <cassert>
#include <cxxopts.hpp>
#include <fmt/core.h>

using namespace rad;

bool compare(const CompareSpec &spec,
             const PerCoreWarpInsts &insts_rtl,
             const PerCoreWarpInsts &insts_simx,
             bool verbose = false) {
  size_t core_id = 0;
  int warps = insts_rtl[core_id].size();
  assert(insts_rtl[core_id].size() == insts_simx[core_id].size());

  for (int warp = 0; warp < warps; warp++) {
    if (insts_rtl[core_id][warp].empty() || insts_rtl[core_id][warp].empty()) {
      fmt::print(stderr, "FAIL: no parsed instruction for trace\n");
      return false;
    }

    // FIXME:: core_id

    size_t cursor_rtl = 0;
    size_t cursor_simx = 0;
    for (;;) {
      auto &inst_rtl = insts_rtl[core_id][warp][cursor_rtl];
      auto &inst_simx = insts_simx[core_id][warp][cursor_simx];
      if (verbose) {
        fmt::print("PC: core={}, warp={}, RTL=0x{:x}, simX=0x{:x}\n", core_id,
                   warp, inst_rtl.pc, inst_simx.pc);
      }

      for (const auto &region : spec.skip_pcs) {
        if (region.first <= inst_rtl.pc && inst_rtl.pc < region.second) {
          cursor_rtl++;
          goto skip_inst;
        }
        if (region.first <= inst_simx.pc && inst_simx.pc < region.second) {
          cursor_simx++;
          goto skip_inst;
        }
      }

      if (inst_rtl.pc != inst_simx.pc) {
        fmt::print("FAIL: PC mismatch in warp {}: RTL=0x{:x}, simX=0x{:x}\n",
                   warp, inst_rtl.pc, inst_simx.pc);
        return false;
      }

      cursor_rtl++;
      cursor_simx++;

      if (cursor_rtl == insts_rtl[core_id][warp].size() ||
          cursor_simx == insts_simx[core_id][warp].size()) {
        break;
      }
skip_inst:;
    }
  }

  return true;
}

static bool parse_ignore_argument(const std::string &str, CompareSpec &spec, bool is_pc) {
  std::string_view view{str};

  auto result_start = parse_hex_0x(view);
  if (!result_start.success()) {
    return false;
  }
  auto start_addr = result_start.value;
  view = result_start.view;

  if (!(!view.empty() && view[0] == '-')) {
    return false;
  }
  view = view.substr(1);

  auto result_end = parse_hex_0x(view);
  if (!result_end.success()) {
    return false;
  }
  auto end_addr = result_end.value;
  view = result_end.view;

  if (start_addr >= end_addr) {
    return false;
  }

  if (is_pc) {
    spec.skip_pcs.push_back({start_addr, end_addr});
    fmt::print(stderr, "ignore PC: start={:x}, end={:x}\n", start_addr, end_addr);
  } else {
    spec.skip_addresses.push_back({start_addr, end_addr});
    fmt::print(stderr, "ignore address: start={:x}, end={:x}\n", start_addr, end_addr);
  }

  return true;
}

int main(int argc, char **argv) {
  cxxopts::Options options{
      argv[0], "PC verification tool using Vortex core traces"};

  int num_cores = 1;
  int num_warps = 4;
  int num_lanes = 4;

  // clang-format off
  options.add_options()
    ("rtl_trace", "RTL trace file",
     cxxopts::value<std::string>()->default_value("../stimuli/sgemm.vcs.cores1.log"))
    ("simx_trace", "simx trace file",
     cxxopts::value<std::string>()->default_value("../stimuli/sgemm.simx.cores1.log"))
    ("c,num-cores", "number of cores",
     cxxopts::value<decltype(num_cores)>()->default_value("1"))
    ("w,num-warps", "number of warps",
     cxxopts::value<decltype(num_warps)>()->default_value("4"))
    ("t,num-lanes", "number of SIMD lanes (threads)",
     cxxopts::value<decltype(num_lanes)>()->default_value("4"))
    ("ignore-pc", "PC regions to skip cross-verifying; range is half-open.\n"
                  "Ex: --ignore-pc=0x80000b00-0x80000d00 skips PCs in b00..cfc",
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

  if (result.count("num-cores")) {
    num_cores = result["num-cores"].as<decltype(num_cores)>();
  }
  if (result.count("num-warps")) {
    num_warps = result["num-warps"].as<decltype(num_warps)>();
  }
  if (result.count("num-lanes")) {
    num_lanes = result["num-lanes"].as<decltype(num_lanes)>();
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

  auto tracefile_rtl = result["rtl_trace"].as<std::string>();
  auto tracefile_simx = result["simx_trace"].as<std::string>();
  fmt::print("RTL trace file: {}\n", tracefile_rtl);
  fmt::print("simx trace file: {}\n", tracefile_simx);

  VxRTLTraceParser rtl_parser{tracefile_rtl, num_cores, num_warps, num_lanes,
                              4 /* FIXME hardcoded lsu_lanes */};
  VxSimxTraceParser simx_parser{tracefile_simx, num_cores, num_warps, num_lanes};

  bool verbose = false;
  if (result["verbose"].as<bool>()) {
    verbose = true;
    rtl_parser.verbose = true;
    simx_parser.verbose = true;
  }

  fmt::print("parsing rtl log.......\n");
  while (rtl_parser.next()) {
    rtl_parser.parse();
  }
  fmt::print("parsing simx log.......\n");
  while (simx_parser.next()) {
    simx_parser.parse();
  }

  // FIXME: only warp 0 counted
  fmt::print("finished parsing: {} instructions in rtl, {} instructions in simx\n",
             rtl_parser.instructions()[0][0].size(), simx_parser.instructions()[0][0].size());

  fmt::print("comparing requests.......\n");
  if (!compare(spec, rtl_parser.instructions(), simx_parser.instructions(), verbose)) {
    return 1;
  }

  fmt::print("SUCCESS: PC all match!\n");
  return 0;
}
