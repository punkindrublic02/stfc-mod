#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>

namespace preset_refresh
{
// Only display a cached native row when its identity, name and ordered officers match the saved slot.
inline bool Matches(int64_t slot, int32_t order, std::string_view saved_name, std::span<const int64_t> saved,
                    int64_t row_slot, int32_t row_order, std::string_view row_name, std::span<const int64_t> row)
{
  if (slot <= 0 || order < 0 || slot != row_slot || order != row_order || saved_name != row_name || saved.empty()
      || saved.size() != row.size())
    return false;
  return std::ranges::equal(saved, row, [](int64_t a, int64_t b) { return a == b || (a <= 0 && b <= 0); });
}
} // namespace preset_refresh
