// fleet_state.h
#pragma once
#include <chrono>
#include <map>
#include <mutex>
#include <vector>

struct TrackedFleetState {
  uint64_t              fleet_id = 0;
  std::map<int, double> attributes;
  int                   state = 0;
  int                   type = 0;
  double                cargo_current = 0.0;
  double                cargo_max = 0.0;
  std::chrono::steady_clock::time_point updated_at{};
};

struct FleetCargoSnapshot {
  int64_t fleet_id = 0;
  double  cargo_current = 0.0;
  double  cargo_max = 0.0;
  double  fill_pct = 0.0;
  bool    warning = false;
  int     state = 0;
  int     type = 0;
  int64_t age_ms = 0;
};

extern std::map<int64_t, TrackedFleetState> g_fleetStates;
extern std::mutex                g_fleetMutex;

void UpdateFleetCargo(int64_t fleetId, double current, double max);
bool IsCargoAboveThreshold(int64_t fleetId, int thresholdPct);
std::vector<FleetCargoSnapshot> GetFleetCargoSnapshots(int warningThresholdPct = 85);
