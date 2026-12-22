#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct StrongholdBuff {
  int64_t id = 0;
  int64_t expiry = 0;
  int artifact_level = 0;
  double percent = 4;
};

struct StrongholdPlayer {
  std::string id, name, source;
  bool self = false;
  int64_t observed_at = 0;
  bool buffs_known = false;
  int artifact_level = -1;
  int64_t artifact_at = 0;
  std::vector<StrongholdBuff> buffs;
};

struct StrongholdEstimate {
  int stacks = 0;
  int unknown_expiries = 0;
  int64_t next_expiry = 0;
  double percent = 0;
  bool fresh = false;
  bool artifact_known = false;
};

bool IsStrongholdAmplifier(int64_t id);
void SetStrongholdIdentity(const std::string& id, int64_t alliance);
void SetStrongholdRoster(int64_t alliance, const std::vector<std::string>& ids);
void SetStrongholdProfile(const std::string& id, const std::string& name, int64_t alliance);
void ObserveStrongholdBuffs(const std::string& id, const std::vector<StrongholdBuff>& buffs,
                           int64_t observed_at, const std::string& source);
void ObserveLocalStrongholdBuffs(const std::vector<StrongholdBuff>& buffs, int64_t observed_at);
void ObserveLocalStrongholdArtifact(int level, int64_t observed_at);
std::vector<StrongholdPlayer> GetStrongholdPlayers();
StrongholdEstimate EstimateStronghold(const StrongholdPlayer& player, int64_t now,
                                     int launch_seconds, int stale_seconds);
// Called only on the game thread; never retains a managed pointer.
void ObserveSelectedStrongholdShip(void* deployed_fleet);
