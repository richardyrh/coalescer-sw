#include "parser.h"
#include <cassert>
#include <charconv>
#include <fmt/core.h>
#include <optional>

namespace rad {

void vlog(bool verbose, fmt::string_view format, fmt::format_args args) {
  if (verbose) {
    fmt::print("[DEBUG] ");
  }
  fmt::vprint(format, args);
}

template <typename... Args>
void log(bool verbose, fmt::format_string<Args...> format, Args &&...args) {
  vlog(verbose, format, fmt::make_format_args(args...));
}

void ReqRecord::print(bool verbose) const {
  log(verbose, "record uuid #{}\n", uuid);
  log(verbose, "timestamp={}\n", timestamp);
  log(verbose, "PC=0x{:x}\n", pc);
  log(verbose, "warp={}\n", warp_id);
  log(verbose, "is_write={}\n", is_write);
  log(verbose, "valid=");
  for (size_t i = 0; i < valid.size(); i++) {
    fmt::print("{}", valid[i] ? '1' : '0');
  }
  fmt::print("\n");
  for (size_t i = 0; i < valid.size(); i++) {
    if (!valid[i]) {
      continue;
    }
    log(verbose, "address[{}]=0x{:x} byteen[{}]=0x{:x} (answered: {})\n", i,
        address[i], i, byteen[i], answered[i]);
  }
  for (size_t i = 0; i < valid.size(); i++) {
    if (!valid[i]) {
      continue;
    }
    log(verbose, "data[{}]=0x{:x}\n", i, data[i]);
  }
  log(verbose, "tag_only=0x{}\n", tag);
}

void RequestTable::add(const ReqRecord &record) {
  map_.insert({sequence_id++, record});
}

void RequestTable::remove(const size_t sequence_id) { map_.erase(sequence_id); }

ReqRecord *RequestTable::find_by_uuid(ReqRecord::UUIDType uuid) {
  for (auto &[_, record] : map_) {
    if (record.uuid == uuid) {
      return &record;
    }
  }
  return nullptr;
}

ReqRecord *RequestTable::find_by_uuid_and_tag(ReqRecord::UUIDType uuid, std::string tag) {
  // need to traverse backwards because we're searching for the most recent
  // match; map_ maintains chronological order
  for (auto it = map_.end(); it != map_.begin(); it--) {
    auto it_ = it;
    it_--;
    auto &record = it_->second;
    // @perf: string match is slooow
    if (record.uuid == uuid && record.tag == tag) {
      return &record;
    }
  }
  return nullptr;
}

static uint64_t apply_byteen(uint64_t data, uint64_t byteen) {
  // first, take the byte-enabled part of data byte-by-byte
  uint64_t result = 0;
  size_t shift = 0;
  uint64_t be = byteen;
  for (size_t i = 0; i < 8 * sizeof(byteen); i++) {
    if (be & 0x1) {
      result += ((data & 0xff) << shift);
    }
    data >>= 8;
    be >>= 1;
    shift += 8;
  }

  // then, shift the result by the trailing zeros in byteen to align with data
  // FIXME: this doesn't work well for PutPartial like size=2, byteen=0x2; only
  // works for PutFull
  size_t trailing_zeros = 0;
  be = byteen;
  for (size_t i = 0; i < 8 * sizeof(byteen); i++) {
    if ((be & 0x1) == 0x0) {
      trailing_zeros++;
    } else {
      break;
    }
    be >>= 1;
  }
  result >>= (8 * trailing_zeros);

  return result;
}

static uint64_t translate_address(const CompareSpec &spec,
                                  const uint64_t source_address) {
  uint64_t result = source_address;

  for (const auto &t : spec.translate_regions) {
    bool applies = (t.source_region.first <= source_address) &&
                   (source_address < t.source_region.second);
    if (!applies) {
      continue;
    }
    result = source_address + (t.target_region.first - t.source_region.first);
  }

  return result;
}

std::pair<size_t, const ReqRecord *>
RequestTable::match(const CompareSpec &spec, ReqRecord &needle) {
  for (auto &[seq_id, hay] : map_) {
    size_t first_match_lane_in_needle = -1;
    size_t first_match_lane_in_hay = -1;

    if (!hay.all_answered()) {
      goto match_fail;
    }

    // match read-write
    if (needle.is_write != hay.is_write) {
      goto match_fail;
    }

    // match address
    //
    // Requests in rtlsim log are LSU-lanes-wide, whereas simx log's are
    // SIMD-lanes-wide.  Therefore we need to do a fuzzy search between the
    // lanes of the two logs using address and data values.

    // for now, the logic assumes that the needle has narrower width, i.e.
    // needle is rtl, hay is simx
    assert(needle.address.size() <= hay.address.size());

    for (size_t i = 0; i < needle.address.size(); i++) {
      if (!needle.valid[i]) {
        continue;
      }
      auto needle_address = translate_address(spec, needle.address[i]);

      for (size_t j = 0; j < hay.address.size(); j++) {
        if (hay.valid[j] && needle_address == hay.address[j]) {
          first_match_lane_in_needle = i;
          first_match_lane_in_hay = j;
          // fmt::print("first match found: needle_uuid={}, needle_lane={},
          // needle_address={:x}, "
          //            "hay_uuid={}, hay_lane={}, hay_address={:x}\n",
          //            needle.uuid, i, needle_address, hay.uuid, j,
          //            hay.address[j]);
          goto match_address_success;
        }
      }
    }
    if (first_match_lane_in_hay == static_cast<size_t>(-1)) {
      goto match_fail;
    }
  match_address_success:

    // match data, starting from the leftmost address-matching lane pair
    for (size_t i = first_match_lane_in_needle, j = first_match_lane_in_hay;
         i < needle.data.size() && j < hay.data.size(); i++, j++) {
      // Assumes valid is contiguous across neighboring lanes in the needle.
      // Since needle has strictly fewer lanes, the hay should always have
      // strictly more number of contiguous valid lanes.
      if (!needle.valid[i]) {
        // exhausted the lanes in needle without failure; should be success
        break;
      } else if (!hay.valid[i]) {
        fmt::print("match address failed: needle_uuid={}, needle_lane={}, "
                   "needle_address={:x}, needle_tag={}, "
                   "hay_uuid={}, hay_lane={}, hay_address={:x}, "
                   "first_needle_lane={}, first_hay_lane={}\n",
                   needle.uuid, i, needle.address[i], needle.tag, hay.uuid, j,
                   hay.address[j], first_match_lane_in_needle,
                   first_match_lane_in_hay);
        fmt::print("needle:\n");
        needle.print(true);
        fmt::print("hay:\n");
        hay.print(true);
        goto match_fail;
      }
      uint64_t needle_data = needle.data[i];
      // hay.data is already byteen-applied
      uint64_t hay_data = hay.data[j];
      if (hay.byteen[j] != ((1U << needle.data.size()) - 1)) {
        if (needle.is_write) {
          needle_data = apply_byteen(needle_data, needle.byteen[i]);
        } else {
          // mem reads in RTL log do not record byteen; for those, respect simx
          // log's byteen info
          needle_data = apply_byteen(needle_data, hay.byteen[j]);
        }
      }
      if (needle_data != hay_data) {
        fmt::print("match data failed: needle_uuid={}, needle_lane={}, "
                   "needle_address={:x}, needle_data={:x}, needle_tag={}, "
                   "hay_uuid={}, hay_lane={}, hay_address={:x}, hay_data={:x}, "
                   "first_needle_lane={}, first_hay_lane={}\n",
                   needle.uuid, i, needle.address[i], needle_data, needle.tag,
                   hay.uuid, j, hay.address[j], hay_data,
                   first_match_lane_in_needle, first_match_lane_in_hay);
        fmt::print("needle:\n");
        needle.print(true);
        fmt::print("hay:\n");
        hay.print(true);
        goto match_fail;
      }
    }

    // match succeeded if reached here; mark so
    for (size_t i = 0; i < needle.data.size(); i++) {
      needle.matched[i] = true;
      assert(first_match_lane_in_hay + i < hay.matched.size());
      hay.matched[first_match_lane_in_hay + i] = true;
    }
    fmt::print("match succeeded! needle_uuid={}, hay_uuid={}\n",
               needle.uuid, hay.uuid);
    // fmt::print("needle:\n");
    // needle.print(true);
    // fmt::print("hay:\n");
    // hay.print(true);
    return {seq_id, &hay};

  match_fail:;
  }
  return {0, nullptr};
}

void RequestTable::print() const {
  for (const auto &[seq_id, record] : map_) {
    fmt::print(stderr, "-------- record seq_id {} --------\n", seq_id);
    record.print(false);
  }
}

// Read the next valid line
bool VxRTLTraceParser::next() {
  if (infile_.eof()) {
    return false;
  }
  std::getline(infile_, line_);
  return true;
}

// Read the next valid line
bool VxSimxTraceParser::next() {
  while (!infile_.eof()) {
    std::getline(infile_, line_);
    if (line_.find("DEBUG Fetch") != std::string::npos ||
        line_.find("DEBUG Mem") != std::string::npos) {
      return true;
    }
  }
  return false;
}

// Parses 012 form.
ParseResult<uint64_t> parse_dec(std::string_view view) {
  uint64_t value;
  auto [ptr, ec] = std::from_chars(view.begin(), view.end(), value, 10);
  if (ec != std::errc()) {
    return {};
  }

  return {value, view.substr(ptr - view.begin())};
}

// Parse AAA form
ParseResult<uint64_t> parse_hex(std::string_view view) {
  uint64_t value;
  auto [ptr, ec] = std::from_chars(view.begin(), view.end(), value, 16);
  if (ec != std::errc()) {
    return {};
  }

  return {value, view.substr(ptr - view.begin())};
}

// Parses 0xAAAAA form.
ParseResult<uint64_t> parse_hex_0x(std::string_view view) {
  std::string::size_type pos{0};
  pos = view.find("0x", pos);
  if (pos == std::string::npos) {
    // TODO: use proper error type
    return {};
  }
  pos += 2;
  view = view.substr(pos);

  return parse_hex(view);
}

bool VxRTLTraceParser::parse() {
  if (verbose) {
    log(verbose, "parsing {}\n", line_);
  }

  bool success = false;
  if (line_.find("-decode:") != std::string::npos) {
    success = parse_decode();
  } else if (line_.find("-issue:") != std::string::npos) {
    success = parse_issue();
  } else if (line_.find("lsu-memsched-core-req-rd") != std::string::npos) {
    success = parse_request(false);
  } else if (line_.find("lsu-memsched-core-req-wr") != std::string::npos) {
    success = parse_request(true);
  } else if (line_.find("lsu-memsched-rsp") != std::string::npos) {
    success = parse_response();
  } else {
    // skip mem-reqs and mem-rsps without doing anything
    success = false;
  }

  if (verbose) {
    // req_table_.print();
    if (success) {
      log(verbose, "parsed something\n");
    }
  }
  return success;
}

bool VxSimxTraceParser::parse() {
  if (verbose) {
    log(verbose, "parsing {}\n", line_);
  }

  if (line_.find("Fetch") != std::string::npos) {
    return parse_fetch();
  }
  if (line_.find("Mem") != std::string::npos) {
    return parse_mem();
  }
  return false;
}

static ParseResult<uint64_t> parse_timestamp(std::string_view view) {
  // trim leading whitespace
  auto start = view.cbegin();
  while (isspace(*start)) {
    start++;
  }

  uint64_t timestamp = 0;
  auto [ptr, ec] = std::from_chars(start, view.end(), timestamp);
  if (ec != std::errc()) {
    return {};
  }
  return {timestamp, view.substr(ptr - view.begin())};
}

ParseResult<std::vector<bool>>
VxRTLTraceParser::parse_valid(std::string_view view) {
  auto pos = view.find("valid=");
  if (pos == std::string::npos) {
    return {};
  }
  pos += std::strlen("valid=");
  view = view.substr(pos);

  std::vector<bool> valid(num_lsu_lanes_);
  for (size_t i = 0; i < valid.size(); i++) {
    const auto i_rev = valid.size() - 1 - i;
    if (view[i_rev] == '1') {
      valid[i] = true;
    } else if (view[i_rev] == '0') {
      valid[i] = false;
    } else {
      return {};
    }
  }
  return {valid, view};
}

// Parse {0xxxx, 0xxxx, 0xxxx, 0xxxx} on only valid fields.
// Invalid fields get parsed as 0.
static ParseResult<std::vector<uint64_t>>
parse_brace_list(std::string_view view, const std::vector<bool> &tmask) {
  std::vector<uint64_t> value(tmask.size(), 0);

  auto pos = view.find("{");
  if (pos == std::string::npos) {
    return {};
  }
  pos += 1;
  view = view.substr(pos);

  for (size_t i = 0; i < tmask.size(); i++) {
    const auto i_rec = tmask.size() - 1 - i;
    if (tmask[i_rec]) {
      auto result = parse_hex_0x(view);
      UNWRAP_WITH(value[i_rec], view, result);
    }

    // skip to next element
    const auto marker = (i == tmask.size() - 1) ? '}' : ',';
    pos = view.find(marker);
    if (pos == std::string::npos) {
      return {};
    }
    pos += 1;
    view = view.substr(pos);
  }

  return {value, view};
}

ParseResult<std::vector<uint64_t>>
VxRTLTraceParser::parse_address(std::string_view view,
                                const std::vector<bool> &tmask) {
  auto pos = view.find("addr=");
  if (pos == std::string::npos) {
    return {};
  }
  pos += std::strlen("addr=");
  view = view.substr(pos);

  auto result = parse_brace_list(view, tmask);
  UNWRAP(result);

  // RTL log reports shifted-right-by-2 addresses; correct it here
  for (size_t i = 0; i < tmask.size(); i++) {
    result.value[i] = result.value[i] << 2;
  }

  return result;
}

ParseResult<std::vector<uint64_t>>
VxRTLTraceParser::parse_byteen(std::string_view view,
                               const std::vector<bool> &tmask) {
  auto pos = view.find("byteen=");
  if (pos == std::string::npos) {
    return {};
  }
  pos += std::strlen("byteen=");
  view = view.substr(pos);

  return parse_brace_list(view, tmask);
}

ParseResult<std::vector<uint64_t>>
VxRTLTraceParser::parse_data(std::string_view view,
                             const std::vector<bool> &tmask) {
  auto pos = view.find("data=");
  if (pos == std::string::npos) {
    return {};
  }
  pos += std::strlen("data=");
  view = view.substr(pos);

  return parse_brace_list(view, tmask);
}

static ParseResult<std::string> parse_tag(std::string_view view) {
  auto pos = view.find("tag_only=0x");
  if (pos == std::string::npos) {
    return {};
  }
  pos += std::strlen("tag_only=0x");
  view = view.substr(pos);

  // tag is delimited by a space
  pos = view.find(" ");
  if (pos == std::string::npos) {
    return {};
  }
  std::string tag{view.substr(0, pos)};
  return {tag, view};
}

static ParseResult<ReqRecord::UUIDType> parse_uuid(std::string_view view) {
  auto pos = view.find("(#");
  if (pos == std::string::npos) {
    return {};
  }
  pos += std::strlen("(#");
  view = view.substr(pos);

  uint64_t uuid;
  auto [_, ec] = std::from_chars(view.begin(), view.end(), uuid);
  if (ec != std::errc()) {
    return {};
  }
  return {uuid, view};
}

// Find a substring potentially contained in `view` and return a new view that
// starts right after the end of the substring.
std::optional<std::string_view> find_substring(std::string_view view,
                                               std::string_view substr) {
  auto pos = view.find(substr);
  if (pos == std::string::npos) {
    return {};
  }
  pos += substr.length();
  return {view.substr(pos)};
}

bool VxSimxTraceParser::parse_fetch() {
  auto view = line();

  // set up next_record in the anticipation that a number of "DEBUG Mem" lines
  // will follow after this "DEBUG Fetch" line
  for (size_t i = 0; i < next_record.valid.size(); i++) {
    next_record.answered[i] = false;
  }

  auto f = find_substring(view, "cid=");
  if (!f) {
    return false;
  }
  view = f.value();
  {
    auto result = parse_dec(view);
    UNWRAP_WITH(next_record.core_id, view, result);
  }

  f = find_substring(view, "wid=");
  if (!f) {
    return false;
  }
  view = f.value();
  {
    auto result = parse_hex(view);
    UNWRAP_WITH(next_record.warp_id, view, result);
  }

  f = find_substring(view, "tmask=");
  if (!f) {
    return false;
  }
  view = f.value();
  auto tmask_str = view.substr(0, next_record.valid.size());
  for (size_t i = 0; i < next_record.valid.size(); i++) {
    next_record.valid[i] = (tmask_str[i] == '1') ? true : false;
  }
  view = view.substr(tmask_str.length());

  f = find_substring(view, "PC=");
  if (!f) {
    return false;
  }
  view = f.value();
  {
    auto result = parse_hex_0x(view);
    UNWRAP_WITH(next_record.pc, view, result);
  }

  {
    auto result = parse_uuid(view);
    UNWRAP_WITH(next_record.uuid, view, result);
  }

  next_record.timestamp = next_timestamp++;

  Instruction inst{.pc = next_record.pc,
                   .core_id = next_record.core_id,
                   .warp_id = next_record.warp_id,
                   .uuid = next_record.uuid};
  if (static_cast<size_t>(next_record.warp_id) >= fetched_insts[0].size()) {
    fmt::print(stderr,
               "error: parsed warp id {} is out-of-range of specified warps "
               "{}; did you use the right -w option?\n",
               next_record.warp_id, fetched_insts.size());
    exit(EXIT_FAILURE);
  }
  fetched_insts.at(next_record.core_id).at(next_record.warp_id).push_back(inst);

  return true;
}

bool VxSimxTraceParser::parse_mem() {
  auto view = line();

  bool is_write = false;
  if (view.find("Read") != std::string::npos) {
    is_write = false;
  } else if (view.find("Write") != std::string::npos) {
    is_write = true;
  } else {
    return false;
  }
  next_record.is_write = is_write;

  int leftmost = -1;
  for (size_t i = 0; i < next_record.valid.size(); i++) {
    if (next_record.valid[i] && !next_record.answered[i]) {
      leftmost = i;
      break;
    }
  }
  if (leftmost == -1) {
    fmt::print(
        stderr,
        "error: found unexpected mem request where tmask was all-zero\n");
    exit(EXIT_FAILURE);
  }

  if (verbose) {
    log(verbose, "for lane {}\n", leftmost);
  }
  next_record.answered[leftmost] = true;

  auto pos = view.find("addr=");
  if (pos == std::string::npos) {
    return false;
  }
  pos += std::strlen("addr=");
  view = view.substr(pos);
  auto result = parse_hex_0x(view);
  uint64_t unaligned_address;
  UNWRAP_WITH(unaligned_address, view, result);

  pos = view.find("data=");
  if (pos == std::string::npos) {
    return false;
  }
  pos += std::strlen("data=");
  view = view.substr(pos);
  result = parse_hex_0x(view);
  UNWRAP_WITH(next_record.data[leftmost], view, result);

  pos = view.find("size=");
  if (pos == std::string::npos) {
    return false;
  }
  pos += std::strlen("size=");
  view = view.substr(pos);
  result = parse_dec(view);
  UNWRAP(result);

  // calculate byteen
  if (result.value == 4) {
    next_record.byteen[leftmost] = 0xf;
  } else if (result.value == 2) {
    const auto shift = (unaligned_address % 4);
    next_record.byteen[leftmost] = (0x3 << shift);
  } else if (result.value == 1) {
    const auto shift = (unaligned_address % 4);
    next_record.byteen[leftmost] = (0x1 << shift);
  } else {
    fmt::print(stderr, "error: unexpected size {} for Mem Write\n",
               result.value);
    exit(EXIT_FAILURE);
  }

  // store 4-byte-aligned address to match RTL log
  next_record.address[leftmost] = unaligned_address - (unaligned_address % 4);

  // if this is the last lane of the current Fetch, add record to the table
  if (next_record.all_answered()) {
    req_table_.add(next_record);

    if (verbose) {
      log(verbose, "last lane, adding to table\n");
      next_record.print(verbose);
    }
  }

  return true;
}

bool VxRTLTraceParser::parse_decode() {
  // Only constructs Instruction and not a ReqRecord

  Instruction inst;
  auto view = line();

  // 1000: coreX-decode
  auto f = find_substring(view, ": core");
  if (!f) {
    return false;
  }
  view = f.value();
  auto result = parse_dec(view);
  UNWRAP_WITH(inst.core_id, view, result);

  f = find_substring(view, "wid=");
  if (!f) {
    return false;
  }
  view = f.value();
  result = parse_dec(view);
  UNWRAP_WITH(inst.warp_id, view, result);

  f = find_substring(view, "PC=");
  if (!f) {
    return false;
  }
  view = f.value();
  result = parse_hex_0x(view);
  UNWRAP_WITH(inst.pc, view, result);

  if (static_cast<size_t>(inst.warp_id) >= decoded_insts[0].size()) {
    fmt::print(stderr,
               "error: parsed warp id {} is out-of-range of specified warps "
               "{}; did you use the right -w option?\n",
               inst.warp_id, decoded_insts.size());
    exit(EXIT_FAILURE);
  }
  decoded_insts.at(inst.core_id).at(inst.warp_id).push_back(inst);

  return true;
}

bool VxRTLTraceParser::parse_issue() {
  Instruction inst;
  auto view = line();

  auto pos = view.find("PC=");
  if (pos == std::string::npos) {
    return false;
  }
  pos += std::strlen("PC=");
  view = view.substr(pos);
  {
    auto result = parse_hex_0x(view);
    UNWRAP_WITH(inst.pc, view, result);
  }

  // only filter out LSU instructions, assuming every LSU instruction will fire
  // a memory request
  pos = view.find("ex=LSU");
  if (pos == std::string::npos) {
    return false;
  }

  {
    auto result = parse_uuid(view);
    UNWRAP_WITH(inst.uuid, view, result);
  }

  issued_insts.insert({inst.uuid, inst});

  return true;
}

bool VxRTLTraceParser::parse_request(bool is_write) {
  ReqRecord record(num_lsu_lanes_);
  record.is_write = is_write;
  auto view = line();

  {
    auto result = parse_timestamp(view);
    UNWRAP_WITH(record.timestamp, view, result);
  }
  {
    auto result = parse_valid(view);
    UNWRAP_WITH(record.valid, view, result);
  }
  {
    auto result = parse_address(view, record.valid);
    UNWRAP_WITH(record.address, view, result);
  }

  if (is_write) {
    {
      auto result = parse_byteen(view, record.valid);
      UNWRAP_WITH(record.byteen, view, result);
    }
    {
      auto result = parse_data(view, record.valid);
      UNWRAP_WITH(record.data, view, result);
    }

    // write requests don't require responses, so consider all answered
    for (size_t i = 0; i < record.answered.size(); i++) {
      record.answered[i] = true;
    }
  } else {
    for (size_t i = 0; i < record.answered.size(); i++) {
      // default to 4-byte reads
      record.byteen[i] = ((1UL << record.answered.size()) - 1);
    }
  }

  {
    auto result = parse_tag(view);
    UNWRAP_WITH(record.tag, view, result);
  }
  {
    auto result = parse_uuid(view);
    UNWRAP_WITH(record.uuid, view, result);
  }

  // find this record in the current set of partially-parsed (e.g. decoded but
  // not yet issued) records using UUID
  if (issued_insts.count(record.uuid) != 1) {
    fmt::print(stderr,
               "error: couldn't find a previous matching instruction issue to "
               "a request (uuid={}, count={})\n",
               record.uuid, issued_insts.count(record.uuid));
    exit(EXIT_FAILURE);
  }
  const auto &matched_inst = issued_insts[record.uuid];
  record.pc = matched_inst.pc;

  // at this point the record might not be all_answered(); parsing subsequent
  // responses will mark it answered
  req_table_.add(record);

  // debug print
  if (verbose) {
    record.print(verbose);
  }

  return true;
}

bool VxRTLTraceParser::parse_response() {
  ReqRecord record(num_lsu_lanes_);
  auto view = line();

  {
    auto result = parse_timestamp(view);
    UNWRAP_WITH(record.timestamp, view, result);
  }
  {
    auto result = parse_valid(view);
    UNWRAP_WITH(record.valid, view, result);
  }
  {
    auto result = parse_data(view, record.valid);
    UNWRAP_WITH(record.data, view, result);
  }
  {
    auto result = parse_tag(view);
    UNWRAP_WITH(record.tag, view, result);
  }
  {
    auto result = parse_uuid(view);
    UNWRAP_WITH(record.uuid, view, result);
  }

  // match response with pending request
  auto pending_req = req_table_.find_by_uuid_and_tag(record.uuid, record.tag);
  if (!pending_req) {
    fmt::print(stderr,
               "error: couldn't find a matching pending request to a response "
               "(tag_only={}, uuid={})\n",
               record.tag, record.uuid);
    exit(EXIT_FAILURE);
  }
  if (verbose) {
    log(verbose, "found matching request: uuid={}, tag={}\n", pending_req->uuid,
        pending_req->tag);
  }
  for (size_t i = 0; i < record.valid.size(); i++) {
    if (record.valid[i]) {
      pending_req->data[i] = record.data[i];
      assert(!pending_req->answered[i] && "doubly answering a request!");
      pending_req->answered[i] = true;
      if (verbose) {
        log(verbose, "answered lane {} with data 0x{:x}\n", i, record.data[i]);
      }
    }
  }
  if (pending_req->all_answered()) {
    pending_req->timestamp_answered = record.timestamp;
  }
  return true;
}

} // namespace rad
