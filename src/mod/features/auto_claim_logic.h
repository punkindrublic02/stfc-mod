#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <set>
#include <utility>

namespace auto_claim
{
// A delayed callback from another claim/session cannot complete the currently armed request.
class Completion
{
public:
  void Arm(uintptr_t identity)
  {
    const std::lock_guard lock(mutex_);
    identity_ = identity;
    status_   = 0;
  }
  void Notify(uintptr_t identity, int32_t status)
  {
    const std::lock_guard lock(mutex_);
    if (identity_ && identity_ == identity && (status_ == 0 || status >= 2))
      status_ = status;
  }
  int32_t Status()
  {
    const std::lock_guard lock(mutex_);
    return status_;
  }

private:
  std::mutex mutex_;
  uintptr_t  identity_ = 0;
  int32_t    status_   = 0;
};

struct Reward {
  int64_t id                     = 0;
  int32_t claimed_index          = -1;
  bool    eligible_category      = false;
  bool    registered             = false;
  bool    can_claim              = false;
  bool    reward_claimable       = false;
  bool    cost_verified_empty    = false;
  bool    premium_verified_false = false;
  bool    automatic              = true;
  bool    faction_allowed        = false;
};

inline bool Eligible(const Reward& reward)
{
  return reward.id > 0 && reward.eligible_category && reward.registered && reward.can_claim && reward.reward_claimable
         && reward.cost_verified_empty && reward.premium_verified_false && !reward.automatic && reward.faction_allowed;
}

// Reserve before calling native code. An identical event/reward state is never retried this session.
class Queue
{
public:
  using Clock = std::chrono::steady_clock;
  using Time  = Clock::time_point;
  enum class Result { kWaiting, kConfirmed, kPaused };

  void Enable(bool enabled)
  {
    if (enabled && !enabled_ && !pending_)
      paused_ = false;
    enabled_ = enabled;
  }
  bool Ready(Time now) const
  { return enabled_ && !paused_ && !pending_ && now >= next_; }
  bool Start(const Reward& reward, Time now)
  {
    const auto key = std::pair(reward.id, reward.claimed_index);
    if (!Ready(now) || !Eligible(reward) || attempted_.contains(key))
      return false;
    attempted_.insert(key);
    pending_  = true;
    deadline_ = now + std::chrono::seconds(30);
    return true;
  }
  Result Observe(bool confirmed, bool rejected, Time now)
  {
    if (!pending_)
      return Result::kWaiting;
    if (rejected || now >= deadline_) {
      pending_ = false;
      paused_  = true;
      return Result::kPaused;
    }
    if (confirmed) {
      pending_ = false;
      next_    = now + std::chrono::seconds(2);
      return Result::kConfirmed;
    }
    return Result::kWaiting;
  }
  bool Pending() const
  { return pending_; }

private:
  bool                                  enabled_ = false;
  bool                                  paused_  = false;
  bool                                  pending_ = false;
  Time                                  next_{};
  Time                                  deadline_{};
  std::set<std::pair<int64_t, int32_t>> attempted_;
};
} // namespace auto_claim
