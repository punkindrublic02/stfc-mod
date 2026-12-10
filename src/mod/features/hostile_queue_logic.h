#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_set>
#include <utility>
#include <vector>

namespace hostile_queue
{
inline bool CancelForInput(bool escapeHeld, bool rightMousePressed)
{ return escapeHeld || rightMousePressed; }

inline bool IsSelectionGesture(bool tHeld, bool leftCtrlHeld, bool rightCtrlHeld, bool mouseClick)
{ return tHeld && (leftCtrlHeld || rightCtrlHeld) && mouseClick; }

class MouseGesture
{
  bool   armed  = false;
  double startX = 0, startY = 0;

public:
  bool Update(bool down, bool up, bool chord, bool allowed, double x, double y)
  {
    if (!chord || !allowed || !std::isfinite(x) || !std::isfinite(y)) {
      armed = false;
      return false;
    }
    if (down) {
      armed  = true;
      startX = x;
      startY = y;
    }
    if (!up) {
      if (armed && std::hypot(x - startX, y - startY) > 6)
        armed = false;
      return false;
    }
    const bool clicked = armed && std::hypot(x - startX, y - startY) <= 6;
    armed              = false;
    return clicked;
  }
};

class ClickSelection
{
  bool active = false;

public:
  void Begin()
  { active = true; }
  void End()
  { active = false; }
  bool Active() const
  { return active; }
  bool Take(int64_t id, bool fleet)
  {
    const bool accepted = active && fleet && id > 0;
    active              = false;
    return accepted;
  }
};

struct PendingSelection {
  int64_t target = 0, player = 0, expires = 0;
  void    Start(int64_t targetId, int64_t playerId, int64_t now)
  {
    target  = targetId;
    player  = playerId;
    expires = now + 1500;
  }
  void Cancel()
  {
    target  = 0;
    player  = 0;
    expires = 0;
  }
  bool Active() const
  { return target > 0 && player > 0; }
  bool IsCurrent(int64_t playerId, int64_t now)
  {
    if (!Active() || playerId != player || now >= expires) {
      Cancel();
      return false;
    }
    return true;
  }
  int64_t Take()
  {
    const auto result = Active() ? target : 0;
    Cancel();
    return result;
  }
};

struct Target {
  int64_t id = 0, hull = 0, galaxy = 0, system = 0;
  int     level = 0, instance = 0;
  double  x = 0, y = 0, z = 0;
  bool    eligible = false;
};

enum class BatchTick { kInactive, kWaiting, kReady, kExpired };

struct PacedBatch {
  static constexpr int64_t IntervalMs = 750;
  int64_t                  player = 0, nextAt = 0, lastTick = 0, expires = 0;
  Target                   seed;
  int                      capacity = 0, existing = 0;
  size_t                   cursor = 0;
  std::vector<int64_t>     ids;

  bool Active() const
  { return player > 0 && cursor < ids.size(); }
  void Cancel()
  {
    player = 0;
    ids.clear();
    cursor = 0;
  }
  bool Start(int64_t playerId, const Target& target, std::vector<int64_t> targets, int limit, int count, int64_t now)
  {
    if (Active() || playerId <= 0 || limit <= 0 || count < 0 || count >= limit || targets.empty()
        || targets.size() > static_cast<size_t>(limit - count))
      return false;
    player   = playerId;
    seed     = target;
    ids      = std::move(targets);
    capacity = limit;
    existing = count;
    cursor   = 0;
    nextAt   = now + IntervalMs;
    lastTick = now;
    expires  = now + IntervalMs * ids.size() + 3000;
    return true;
  }
  BatchTick Tick(int64_t now)
  {
    if (!Active())
      return BatchTick::kInactive;
    if (now < lastTick || now - lastTick > 2000 || now >= expires) {
      Cancel();
      return BatchTick::kExpired;
    }
    lastTick = now;
    return now >= nextAt ? BatchTick::kReady : BatchTick::kWaiting;
  }
  int64_t Next() const
  { return Active() ? ids[cursor] : 0; }
  void Confirm(int64_t now)
  {
    if (!Active())
      return;
    ++cursor;
    nextAt = now + IntervalMs;
  }
};

inline bool Eligible(const Target& target)
{
  return target.eligible && target.id > 0 && target.hull > 0 && target.level > 0 && target.system > 0
         && std::isfinite(target.x) && std::isfinite(target.y) && std::isfinite(target.z);
}

inline std::vector<int64_t> Select(const Target& clicked, const std::vector<Target>& candidates, int capacity,
                                   int count)
{
  if (!Eligible(clicked) || capacity <= 0 || count < 0 || count >= capacity)
    return {};
  std::vector<Target>         matching;
  std::unordered_set<int64_t> seen{clicked.id};
  for (const auto& target : candidates) {
    if (Eligible(target) && target.hull == clicked.hull && target.level == clicked.level
        && target.galaxy == clicked.galaxy && target.system == clicked.system && target.instance == clicked.instance
        && seen.insert(target.id).second)
      matching.push_back(target);
  }
  const auto distance = [&clicked](const Target& target) {
    return std::hypot(target.x - clicked.x, target.y - clicked.y, target.z - clicked.z);
  };
  std::sort(matching.begin(), matching.end(), [&](const auto& a, const auto& b) {
    const auto da = distance(a), db = distance(b);
    return da == db ? a.id < b.id : da < db;
  });
  std::vector<int64_t> result{clicked.id};
  for (const auto& target : matching) {
    if (result.size() >= static_cast<size_t>(capacity - count))
      break;
    result.push_back(target.id);
  }
  return result;
}
} // namespace hostile_queue
