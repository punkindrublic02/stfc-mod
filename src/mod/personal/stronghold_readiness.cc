#include "stronghold_readiness.h"

#include <algorithm>
#include <array>
#include <map>
#include <mutex>
#include <set>

namespace {
// entities/raw_json from the local catalog, 2026-12-06. Each amplifier lasts 600s.
constexpr std::array<int64_t, 30> amplifier_ids = {
    51364806, 77387058, 199475811, 203039085, 667284369, 810534961,
    1015748123, 1168834081, 1241662699, 1293548638, 1703560322, 2052064255,
    2094153952, 2248058859, 2386261204, 2469432040, 2506118809, 2568807913,
    2586638873, 2663561780, 2673430459, 3256305550, 3367297219, 3368332439,
    3543064465, 3747009341, 3851400607, 3937352501, 4160784207, 4255576675};
std::mutex mutex;
std::string account;
int64_t alliance_id = 0;
std::set<std::string> roster;
std::map<std::string, StrongholdPlayer> players;
std::vector<StrongholdBuff> pending_buffs;
int64_t pending_at = 0, pending_artifact_at = 0;
int pending_artifact_level = -1;

void Observe(const std::string& id, const std::vector<StrongholdBuff>& buffs,
             int64_t at, const std::string& source)
{
  if (id.empty() || at <= 0 || (players.size() >= 2000 && !players.contains(id))) return;
  auto& row = players[id];
  row.id = id;
  if (at < row.observed_at) return;
  row.buffs.clear();
  std::map<int64_t, StrongholdBuff> distinct;
  for (const auto& buff : buffs) {
    if (IsStrongholdAmplifier(buff.id)) {
      auto [it, inserted] = distinct.emplace(buff.id, buff);
      // Fleet snapshots can repeat a player-wide buff. Keep the conservative expiry.
      if (!inserted) {
        it->second.expiry = std::min(it->second.expiry, buff.expiry);
        it->second.percent = std::min(it->second.percent, buff.percent);
      }
    }
    if (buff.id == 3911748181 && buff.artifact_level >= 1 && buff.artifact_level <= 12
        && at >= row.artifact_at) {
      row.artifact_level = buff.artifact_level;
      row.artifact_at = at;
    }
  }
  for (const auto& [buff_id, buff] : distinct) row.buffs.push_back(buff);
  row.buffs_known = true;
  row.observed_at = at;
  row.source = source;
}
}

bool IsStrongholdAmplifier(int64_t id)
{
  return std::binary_search(amplifier_ids.begin(), amplifier_ids.end(), id);
}

void SetStrongholdIdentity(const std::string& id, int64_t alliance)
{
  std::lock_guard lock(mutex);
  const bool first_identity = account.empty() && !id.empty();
  if (account != id || alliance_id != alliance) {
    players.clear();
    roster.clear();
  }
  account = id;
  alliance_id = alliance;
  if (!id.empty()) {
    players[id].id = id;
    players[id].self = true;
    if (first_identity) {
      if (pending_at > 0) Observe(id, pending_buffs, pending_at, "Own active buffs");
      if (pending_artifact_at > 0) {
        players[id].artifact_level = pending_artifact_level;
        players[id].artifact_at = pending_artifact_at;
      }
    }
  }
  pending_buffs.clear();
  pending_at = pending_artifact_at = 0;
  pending_artifact_level = -1;
}

void SetStrongholdRoster(int64_t alliance, const std::vector<std::string>& ids)
{
  std::lock_guard lock(mutex);
  if (alliance <= 0 || alliance != alliance_id || ids.empty() || ids.size() > 2000) return;
  roster = std::set<std::string>(ids.begin(), ids.end());
  roster.erase("");
  for (const auto& id : roster) players[id].id = id;
}

void SetStrongholdProfile(const std::string& id, const std::string& name, int64_t alliance)
{
  std::lock_guard lock(mutex);
  if (id.empty() || (players.size() >= 2000 && !players.contains(id))) return;
  if (alliance > 0 && alliance == alliance_id) roster.insert(id);
  auto& row = players[id];
  row.id = id;
  if (!name.empty()) row.name = name;
}

void ObserveStrongholdBuffs(const std::string& id, const std::vector<StrongholdBuff>& buffs,
                           int64_t at, const std::string& source)
{
  std::lock_guard lock(mutex);
  Observe(id, buffs, at, source);
}

void ObserveLocalStrongholdBuffs(const std::vector<StrongholdBuff>& buffs, int64_t at)
{
  std::lock_guard lock(mutex);
  if (account.empty()) {
    if (at > pending_at) { pending_buffs = buffs; pending_at = at; }
    return;
  }
  Observe(account, buffs, at, "Own active buffs");
}

void ObserveLocalStrongholdArtifact(int level, int64_t at)
{
  std::lock_guard lock(mutex);
  if (level < 0 || level > 12 || at <= 0) return;
  if (account.empty()) {
    if (at >= pending_artifact_at) { pending_artifact_level = level; pending_artifact_at = at; }
    return;
  }
  auto& row = players[account];
  if (at < row.artifact_at) return;
  row.artifact_level = level;
  row.artifact_at = at;
}

std::vector<StrongholdPlayer> GetStrongholdPlayers()
{
  std::lock_guard lock(mutex);
  std::vector<StrongholdPlayer> rows;
  for (const auto& [id, row] : players) {
    if (id == account || roster.contains(id)) rows.push_back(row);
  }
  return rows;
}

StrongholdEstimate EstimateStronghold(const StrongholdPlayer& row, int64_t now,
                                     int launch_seconds, int stale_seconds)
{
  StrongholdEstimate out;
  out.fresh = row.buffs_known && row.observed_at > 0 && row.observed_at <= now
      && now - row.observed_at <= std::max(0, stale_seconds);
  out.artifact_known = row.artifact_level >= 0 && row.artifact_level <= 12;
  if (out.artifact_known) out.percent = row.artifact_level;
  const auto launch = now + std::max(0, launch_seconds);
  for (const auto& buff : row.buffs) {
    if (!IsStrongholdAmplifier(buff.id)) continue;
    if (buff.expiry <= 0) { ++out.unknown_expiries; continue; }
    if (buff.expiry > now && (out.next_expiry == 0 || buff.expiry < out.next_expiry)) out.next_expiry = buff.expiry;
    if (buff.expiry <= launch) continue;
    if (out.fresh && buff.percent > 0 && buff.percent <= 4) { ++out.stacks; out.percent += buff.percent; }
  }
  return out;
}
