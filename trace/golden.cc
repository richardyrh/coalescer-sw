#include "cmdline.h"
#include "parser.h"
#include <cxxopts.hpp>
#include <fmt/core.h>

using namespace rad;

struct GoldenCompareSpec {
  std::pair<uint64_t, uint64_t> target_region;
};

static bool compare(const GoldenCompareSpec &spec, RequestTable &rtl_table,
                    const std::vector<uint8_t> &golden_data,
                    bool verbose = false) {
  size_t bytes_compared = 0;
  size_t bytes_failed = 0;

  for (const auto &[seq_id, record] : rtl_table.map_) {
    if (!record.all_answered()) {
      continue;
    }
    if (!record.is_write) {
      continue;
    }

    // if even one of the lanes fall outside of the target range, skip this
    // record
    bool skip = false;
    for (size_t i = 0; i < record.valid.size(); i++) {
      if (record.valid[i] && (record.address[i] < spec.target_region.first ||
                              spec.target_region.second <= record.address[i])) {
        skip = true;
        break;
      }
    }
    if (skip) {
      continue;
    }

    for (size_t i = 0; i < record.address.size(); i++) {
      if (!record.valid[i]) {
        continue;
      }

      auto offset = record.address[i] - spec.target_region.first;
      auto golden_word_ptr =
          reinterpret_cast<const uint32_t *>(golden_data.data() + offset);

      for (size_t bytepos = 0; bytepos < 8 * sizeof(record.byteen[i]);
           bytepos++) {
        if (!(record.byteen[i] & (1UL << bytepos))) {
          continue;
        }
        bytes_compared++;

        uint8_t record_byte = ((record.data[i] >> (8 * bytepos)) & 0xff);
        uint8_t golden_byte = golden_data[offset + bytepos];
        if (record_byte != golden_byte) {
          bytes_failed++;
          fmt::print("match data failed: address {:x}: "
                     "trace word={:x}, golden word={:x}, bytepos={}\n",
                     record.address[i], record.data[i], *golden_word_ptr,
                     bytepos);
        }
      }
    }
  }

  bool success = (bytes_failed == 0) && (bytes_compared == golden_data.size());
  fmt::print("{}: compared {}/{} bytes with {} mismatch\n",
             success ? "SUCCESS" : "FAIL", bytes_compared, golden_data.size(),
             bytes_failed);
  return success;
}

static std::vector<uint8_t> read_golden_file(const std::string &filename) {
  std::ifstream file(filename, std::ios::binary);

  if (!file) {
    fmt::print(stderr, "error: failed to open golden file {}\n", filename);
    exit(EXIT_FAILURE);
  }

  file.seekg(0, std::ios::end);
  std::streampos size = file.tellg();
  file.seekg(0, std::ios::beg);

  std::vector<uint8_t> data;
  data.reserve(size);
  data.assign(std::istreambuf_iterator<char>(file),
              std::istreambuf_iterator<char>());

  file.close();

  return data;
}

int main(int argc, char **argv) {
  cxxopts::Options options{argv[0],
                           "Verification tool that parses memory writes from "
                           "Vortex microarchitecture trace\nand compares the "
                           "values against a golden reference file."};

  int num_cores = 1;
  int num_warps = 4;
  int num_lanes = 4;
  int num_lsu_lanes = 4;

  // clang-format off
  options.add_options()
    ("rtl_trace", "RTL trace file",
     cxxopts::value<std::string>()->default_value("../stimuli/sgemm.vcs.cores1.log"))
    ("golden", "binary file that contains golden reference values for a given memory region",
     cxxopts::value<std::string>()->default_value("unknown"))
    ("c,num-cores", "number of cores",
     cxxopts::value<decltype(num_cores)>()->default_value("1"))
    ("w,num-warps", "number of warps",
     cxxopts::value<decltype(num_warps)>()->default_value("4"))
    ("t,num-lanes", "number of SIMD lanes (threads)",
     cxxopts::value<decltype(num_lanes)>()->default_value("4"))
    ("l,num-lsu-lanes", "number of LSU lanes",
     cxxopts::value<decltype(num_lsu_lanes)>()->default_value("4"))
    ("target", "target memory address region that the golden file maps to\nex: --target=0xc0000000-0xc0004000",
     cxxopts::value<std::vector<std::string>>())
    ("v,verbose", "verbose output",
     cxxopts::value<bool>()->default_value("false"))
    ("h,help", "print usage");
  // clang-format on

  options.show_positional_help();
  options.parse_positional({"rtl_trace", "golden"});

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

  GoldenCompareSpec spec;
  if (!result.count("target")) {
    fmt::print(stderr, "error: --target argument is not given\n");
    exit(EXIT_FAILURE);
  }
  auto strs = result["target"].as<std::vector<std::string>>();
  for (const auto &str : strs) {
    if (!parse_address_region_argument(str, spec.target_region)) {
      fmt::print(stderr, "error: cannot parse --target argument: {}\n", str);
      exit(EXIT_FAILURE);
    }
  }
  fmt::print("target address: start={:x}, end={:x}\n", spec.target_region.first,
             spec.target_region.second);

  auto tracefilename = result["rtl_trace"].as<std::string>();
  auto goldenfilename = result["golden"].as<std::string>();
  fmt::print("RTL trace file: {}\n", tracefilename);
  fmt::print("golden binary file: {}\n", goldenfilename);

  VxRTLTraceParser parser{tracefilename, num_cores, num_warps, num_lanes,
                          num_lsu_lanes};
  if (result["verbose"].as<bool>()) {
    parser.verbose = true;
  }
  auto &table = parser.table();

  auto golden_data = read_golden_file(goldenfilename);
  fmt::print("read {} bytes from golden binary file\n", golden_data.size());
  auto region_size = (spec.target_region.second - spec.target_region.first);
  if (golden_data.size() != region_size) {
    fmt::print(stderr,
               "error: golden binary size ({}) does not match target region "
               "size ({}); did you give correct --target argument?\n",
               golden_data.size(), region_size);
    exit(EXIT_FAILURE);
  }

  size_t counter = 0;
  while (parser.next()) {
    parser.parse();
    if (counter && counter % 100000 == 0) {
      fmt::print("parsed {} records...\n", table.count());
    }
    counter++;
  }

  fmt::print("parsed {} records; comparing against golden...\n", table.count());

  auto success = compare(spec, table, golden_data);

  return success ? 0 : 1;
}
