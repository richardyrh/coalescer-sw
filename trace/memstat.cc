#include "parser.h"
#include <cxxopts.hpp>
#include <fmt/core.h>

using namespace rad;

void analyze(RequestTable &table, bool verbose = false) {
  long total_latency = 0;
  long total_read_reqs = 0;

  for (auto &[seq_id, record] : table.map_) {
    if (!record.all_answered()) {
      continue;
    }

    if (record.is_write) {
      continue;
    }

    long latency =
        static_cast<long>(record.timestamp_answered) - record.timestamp;
    if (latency < 0) {
      fmt::print(stderr,
                 "error: negative latency of {} found for record uuid #{}\n",
                 latency, record.uuid);
      exit(EXIT_FAILURE);
    }
    // FIXME: this is an arbitrary criterion
    if (latency > 1000) {
      fmt::print(stderr,
                 "long latency: uuid=#{}, latency={}, timestamp={}, "
                 "timestamp_answered={}\n",
                 record.uuid, latency, record.timestamp,
                 record.timestamp_answered);
      continue;
    }
    total_latency += latency;
    total_read_reqs += 1;
  }

  if (total_read_reqs == 0) {
    fmt::print(stderr, "error: no memory read requests parsed from trace!\n");
    exit(EXIT_FAILURE);
  }
  float average_latency =
      static_cast<float>(total_latency) / static_cast<float>(total_read_reqs);
  fmt::print("total read requests: {}\n", total_read_reqs);
  fmt::print("average latency: {}\n", average_latency);
}

int main(int argc, char **argv) {
  cxxopts::Options options{
      argv[0], "memory access statistics tool"};

  // clang-format off
  options.add_options()
    ("trace", "RTL trace file",
     cxxopts::value<std::string>()->default_value("../stimuli/sgemm.vcs.cores1.log"))
    ("v,verbose", "Verbose output",
     cxxopts::value<bool>()->default_value("false"))
    ("h,help", "Print usage");
  // clang-format on

  options.show_positional_help();
  options.parse_positional({"trace"});

  auto result = options.parse(argc, argv);
  if (result.count("help")) {
    fmt::print("{}", options.help());
    exit(EXIT_SUCCESS);
  }

  auto filename = result["trace"].as<std::string>();
  fmt::print("RTL trace file: {}\n", filename);

  VxRTLTraceParser parser{filename, 1, 4, 4, 4 /* FIXME */};
  if (result["verbose"].as<bool>()) {
    parser.verbose = true;
  }

  auto &table = parser.table();

  fmt::print(stderr, "parsing trace...\n");
  size_t counter = 0;
  while (parser.next()) {
    if (!parser.parse()) {
      fmt::print(stderr, "error: failed to parse line:\n[{}]\n", parser.line());
      return EXIT_FAILURE;
    }
    if (counter % 10000 == 0) {
      fmt::print(stderr, "{} records\n", table.count());
    }
    counter++;
  }
  analyze(table);
}
