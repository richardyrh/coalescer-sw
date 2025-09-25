#ifndef _PARSE_H_
#define _PARSE_H_

#include <cassert>
#include <cstdint>
#include <fstream>
#include <map>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace rad {

#define UNWRAP(result)                                                         \
  if (!(result)) {                                                             \
    return {};                                                                 \
  }

#define UNWRAP_WITH(lvalue, view, result)                                      \
  if (!(result)) {                                                             \
    return {};                                                                 \
  }                                                                            \
  lvalue = (result).value;                                                     \
  view = (result).view;

template <typename T> struct ParseResult {
  ParseResult(const T &value, std::string_view view)
      : value(value), view(view), error(false) {}
  ParseResult() : error(true) {}
  bool success() const { return !error; }
  operator bool() const { return success(); }

  T value;
  std::string_view view;
  bool error;
  bool unwrapped = false;
};

struct ReqRecord {
  using UUIDType = uint64_t;
  using PCType = uint64_t;

  ReqRecord(size_t n_lanes)
      : valid(n_lanes, false), address(n_lanes, 0), data(n_lanes, 0),
        byteen(n_lanes, 0), answered(n_lanes, false), matched(n_lanes, false) {}
  bool all_answered() const {
    for (size_t i = 0; i < valid.size(); i++) {
      if (valid[i] && !answered[i]) {
        return false;
      }
    }
    return true;
  }
  bool all_matched() const {
    for (size_t i = 0; i < valid.size(); i++) {
      if (valid[i] && !matched[i]) {
        return false;
      }
    }
    return true;
  }
  void print(bool verbose) const;

  // Example: for the line
  //     623139: core0-lsu-memsched-mem-rsp: valid=0010, data={0x3f38bd0a, 0x3f38bd0a, 0x3e7e5d33, 0x3db5d09b}, ibuf_idx=0, batch_idx=0 (#339302547633)
  //
  // timestamp: 623139
  // uuid: #339302547633
  // sequence_id: unique counter given in this program, i.e. 1
  std::vector<bool> valid;
  size_t timestamp = 0;
  size_t timestamp_answered = 0;
  UUIDType uuid = 0;
  std::string tag;
  int core_id = 0;
  int warp_id = 0;
  PCType pc = 0;
  bool is_write = false;
  std::vector<uint64_t> address;
  std::vector<uint64_t> data;
  std::vector<uint64_t> byteen;
  std::vector<bool> answered;
  std::vector<bool> matched;
};

struct Instruction {
  ReqRecord::PCType pc;
  int core_id;
  int warp_id;
  ReqRecord::UUIDType uuid;
};

using PerCoreWarpInsts = std::vector<std::vector<std::vector<Instruction>>>;

struct CompareSpec {
  struct TranslatePair {
    std::pair<uint64_t, uint64_t> source_region;
    std::pair<uint64_t, uint64_t> target_region;
  };

  std::vector<std::pair<uint64_t, uint64_t>> skip_addresses;
  std::vector<std::pair<ReqRecord::PCType, ReqRecord::PCType>> skip_pcs;
  std::vector<TranslatePair> translate_regions;
};

class RequestTable {
public:
  void add(const ReqRecord &record);
  void remove(const size_t sequence_id);
  ReqRecord *find_by_uuid(ReqRecord::UUIDType uuid);
  ReqRecord *find_by_uuid_and_tag(ReqRecord::UUIDType uuid, std::string tag);
  // match record heuristically by address, data, tmask, etc.
  std::pair<size_t, const ReqRecord *> match(const CompareSpec &spec,
                                             ReqRecord &needle);
  size_t count() const { return map_.size(); }
  void print() const;

  // We need the ordered property of std::map, because we linearly compare
  // requests from the oldest one chronogically in order to preserve the program
  // order of memory requests.  We use sequence ID as the key which preserves
  // this chronogical order.
  std::map<size_t /*sequence id*/, ReqRecord> map_;
  size_t sequence_id = 0;
};

class TraceParser {
  virtual bool next() = 0;
  virtual bool parse() = 0;
};

class VxRTLTraceParser : TraceParser {
public:
  VxRTLTraceParser(const std::string &filename, int n_cores, int n_warps,
                   int n_lanes, int n_lsu_lanes)
      : num_lsu_lanes_(n_lsu_lanes) {
    decoded_insts.resize(n_cores);
    assert(n_cores > 0);
    for (auto &per_core : decoded_insts) {
      per_core.resize(n_warps);
    }
    infile_.open(filename);
    if (infile_.fail()) {
      fprintf(stderr, "error: failed to open file %s\n", filename.c_str());
      exit(EXIT_FAILURE);
    }
  }
  ~VxRTLTraceParser() { infile_.close(); }

  bool next();
  bool parse();
  bool parse_decode();
  bool parse_issue();
  bool parse_request(bool is_write);
  bool parse_response();
  RequestTable &table() { return req_table_; }
  PerCoreWarpInsts &instructions() { return decoded_insts; }
  void print_table();
  std::string_view line() { return {line_}; }

  bool verbose = false;

private:
  ParseResult<ReqRecord::PCType> parse_pc(std::string_view view);
  ParseResult<std::vector<bool>> parse_valid(std::string_view view);
  ParseResult<std::vector<uint64_t>>
  parse_address(std::string_view view, const std::vector<bool> &tmask);
  ParseResult<std::vector<uint64_t>>
  parse_byteen(std::string_view view, const std::vector<bool> &tmask);
  ParseResult<std::vector<uint64_t>> parse_data(std::string_view view,
                                                const std::vector<bool> &tmask);

  int num_lsu_lanes_;
  std::string line_;
  std::ifstream infile_;
  RequestTable req_table_;

  // parser states
  PerCoreWarpInsts decoded_insts;
  std::unordered_map<ReqRecord::UUIDType, Instruction> issued_insts;
};

class VxSimxTraceParser : TraceParser {
public:
  VxSimxTraceParser(const std::string &filename, int n_cores, int n_warps,
                    int n_lanes)
      : next_record(n_lanes) {
    fetched_insts.resize(n_cores);
    assert(n_cores > 0);
    for (auto &per_core : fetched_insts) {
      per_core.resize(n_warps);
    }
    infile_.open(filename);
    if (infile_.fail()) {
      fprintf(stderr, "error: failed to open file %s\n", filename.c_str());
      exit(EXIT_FAILURE);
    }
  }
  ~VxSimxTraceParser() { infile_.close(); }

  bool next();
  bool parse();
  bool parse_fetch();
  bool parse_mem();
  std::string_view line() { return {line_}; }
  RequestTable &table() { return req_table_; }
  // 3-D: per-core, per-warp instruction stream
  PerCoreWarpInsts &instructions() { return fetched_insts; }

  bool verbose = false;

private:
  std::string line_;
  std::ifstream infile_;

  // parser states
  RequestTable req_table_;
  PerCoreWarpInsts fetched_insts;
  // a single record is constructed over parsing of multiple lines
  ReqRecord next_record;
  // simx doesn't contain timestamp in log
  size_t next_timestamp = 0;
};

ParseResult<uint64_t> parse_hex_0x(std::string_view view);

} // namespace rad

#endif
