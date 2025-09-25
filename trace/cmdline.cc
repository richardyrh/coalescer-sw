#ifndef _CMDLINE_H_
#define _CMDLINE_H_

#include "cmdline.h"
#include <fmt/core.h>

namespace rad {

bool parse_address_region_argument(const std::string &str,
                           std::pair<uint64_t, uint64_t> &target_region) {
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

  target_region = {start_addr, end_addr};

  return true;
}

bool parse_ignore_argument(const std::string &str, CompareSpec &spec,
                           bool is_pc) {
  std::pair<uint64_t, uint64_t> region;
  if (!parse_address_region_argument(str, region)) {
    return false;
  }

  if (is_pc) {
    spec.skip_pcs.push_back(region);
    fmt::print("ignore PC: start={:x}, end={:x}\n", region.first,
               region.second);
  } else {
    spec.skip_addresses.push_back(region);
    fmt::print("ignore address: start={:x}, end={:x}\n", region.first,
               region.second);
  }

  return true;
}

bool parse_translate_argument(const std::string &str, CompareSpec &spec) {
  std::string_view view{str};

  uint64_t source_start = 0;
  uint64_t source_end = 0;
  uint64_t target_start = 0;
  uint64_t target_end = 0;

  // source region
  {
    auto result = parse_hex_0x(view);
    if (!result) {
      return false;
    }
    source_start = result.value;
    view = result.view;
  }

  if (!(!view.empty() && view[0] == '-')) {
    return false;
  }
  view = view.substr(1);

  {
    auto result = parse_hex_0x(view);
    if (!result) {
      return false;
    }
    source_end = result.value;
    view = result.view;
  }

  if (!(!view.empty() && view[0] == ':')) {
    return false;
  }
  view = view.substr(1);

  // target region
  {
    auto result = parse_hex_0x(view);
    if (!result) {
      return false;
    }
    target_start = result.value;
    view = result.view;
  }

  if (!(!view.empty() && view[0] == '-')) {
    return false;
  }
  view = view.substr(1);

  {
    auto result = parse_hex_0x(view);
    if (!result) {
      return false;
    }
    target_end = result.value;
    view = result.view;
  }

  if (source_start >= source_end || target_start >= target_end) {
    return false;
  }
  // source and target regions must have the same span
  if (source_end - source_start != target_end - target_start) {
    return false;
  }
  spec.translate_regions.push_back(
      {{source_start, source_end}, {target_start, target_end}});
  fmt::print("translate address: source={:x}-{:x}, target={:x}-{:x}\n",
             source_start, source_end, target_start, target_end);

  return true;
}

} // namespace rad

#endif
