#include "parser.h"

namespace rad {

bool parse_ignore_argument(const std::string &str, CompareSpec &spec,
                           bool is_pc);
bool parse_address_region_argument(const std::string &str,
                           std::pair<uint64_t, uint64_t> &target_region);
bool parse_translate_argument(const std::string &str, CompareSpec &spec);

} // namespace rad
