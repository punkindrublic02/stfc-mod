#pragma once
#include <cstdint>
#include <string>

struct TargetStats {
  bool valid = false;

  uint64_t fleetId  = 0;
  uint64_t playerId = 0; // optional, fill if/when you map it

  float hull    = 0.0f;
  float hullMax = 0.0f;

  float shield    = 0.0f;
  float shieldMax = 0.0f;

  float cargo    = 0.0f;
  float cargoMax = 0.0f;

  float power = 0.0f;

  int shipLevel = 0;
  int shipTier  = 0; // optional

  std::string name;  // target ship/fleet name, if you wire it
  std::string owner; // owner name, if you wire it
};

// Global current target snapshot, updated by ScanningService hooks
extern TargetStats g_currentTarget;
