#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <tuple>

namespace personal_mining
{
class ZeroNodeWatch
{
public:
  bool Observe(int64_t node, int64_t slot, int64_t fleet, std::optional<int64_t> amount, bool allied, int64_t now)
  {
    const auto key = std::tuple{node, slot, fleet};
    if (node <= 0 || slot <= 0 || fleet <= 0 || !allied || !amount)
      return false;
    if (*amount != 0) {
      sent_.erase(key);
      return false;
    }
    const auto old = sent_.find(key);
    if (old != sent_.end() && now >= old->second && now - old->second < 60)
      return false;
    sent_[key] = now;
    return true;
  }
  void Clear()
  { sent_.clear(); }

private:
  std::map<std::tuple<int64_t, int64_t, int64_t>, int64_t> sent_;
};
} // namespace personal_mining
