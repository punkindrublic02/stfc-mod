#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace system_picker
{
struct Address {
  int32_t     instance                                   = -1;
  int64_t     galaxy                                     = -1;
  int64_t     system                                     = -1;
  friend bool operator==(const Address&, const Address&) = default;
};

inline bool Valid(Address address)
{ return address.instance >= 0 && address.galaxy >= 0 && address.system > 0; }

struct Entry {
  Address              address;
  std::string          name;
  bool                 home = false;
  std::vector<int32_t> docks;
  friend bool          operator==(const Entry&, const Entry&) = default;
};

inline bool Add(std::vector<Entry>& entries, Address address, bool home, int32_t dock = -1)
{
  if (!Valid(address))
    return false;
  auto found = std::ranges::find(entries, address, &Entry::address);
  if (found == entries.end()) {
    entries.push_back({address, {}, home, {}});
    found = entries.end() - 1;
  }
  found->home = found->home || home;
  if (dock >= 0 && !std::ranges::contains(found->docks, dock))
    found->docks.push_back(dock);
  return true;
}

constexpr size_t kPageSize = 5;
inline size_t    Pages(size_t count)
{ return count / kPageSize + (count % kPageSize != 0); }
inline size_t ClampPage(size_t page, size_t count)
{ return count ? std::min(page, Pages(count) - 1) : 0; }
inline bool CurrentSelection(uint64_t rendered, uint64_t clicked, size_t row, size_t page, size_t count)
{ return rendered == clicked && row < kPageSize && page == ClampPage(page, count) && page * kPageSize + row < count; }
struct Placement {
  float x, y, scale;
};

inline std::optional<Placement> Fit(float left, float bottom, float right, float top, float width, float height)
{
  if (!std::isfinite(left) || !std::isfinite(bottom) || !std::isfinite(right) || !std::isfinite(top)
      || !std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0)
    return std::nullopt;
  const auto scale = std::min({1.0f, (right - left - 16.0f) / width, (top - bottom - 16.0f) / height});
  if (scale <= 0)
    return std::nullopt;
  const float half_width  = width * scale * 0.5f;
  const float half_height = height * scale * 0.5f;
  const float min_x       = left + half_width + 8.0f;
  const float min_y       = bottom + half_height + 8.0f;
  return Placement{std::clamp(-half_width - 15.0f, min_x, std::max(min_x, right - half_width - 8.0f)),
                   std::clamp(half_height + 85.0f, min_y, std::max(min_y, top - half_height - 8.0f)), scale};
}
} // namespace system_picker
