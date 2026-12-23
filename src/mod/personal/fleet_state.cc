#include "fleet_state.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <mutex>

std::map<int64_t, TrackedFleetState> g_fleetStates;
std::mutex                g_fleetMutex;

void UpdateFleetCargo(int64_t id, double cargo, double cargoMax)
{
  std::lock_guard<std::mutex> lock(g_fleetMutex);

  auto& state = g_fleetStates[id];
  state.fleet_id = static_cast<uint64_t>(id);
  state.cargo_current = std::max(0.0, cargo);
  state.cargo_max = std::max(0.0, cargoMax);
  state.attributes[-8] = state.cargo_current;
  state.attributes[-9] = state.cargo_max;
  state.updated_at = std::chrono::steady_clock::now();
}

bool IsCargoAboveThreshold(int64_t fleetId, int thresholdPct)
{
  std::lock_guard<std::mutex> lock(g_fleetMutex);
  const auto it = g_fleetStates.find(fleetId);
  if (it == g_fleetStates.end() || it->second.cargo_max <= 0.0)
    return false;

  const auto fillPct = (it->second.cargo_current / it->second.cargo_max) * 100.0;
  return fillPct >= static_cast<double>(thresholdPct);
}

std::vector<FleetCargoSnapshot> GetFleetCargoSnapshots(int warningThresholdPct)
{
  std::vector<FleetCargoSnapshot> snapshots;
  const auto now = std::chrono::steady_clock::now();

  std::lock_guard<std::mutex> lock(g_fleetMutex);
  snapshots.reserve(g_fleetStates.size());
  for (const auto& [internalId, state] : g_fleetStates) {
    FleetCargoSnapshot snapshot;
    snapshot.fleet_id = internalId;
    snapshot.cargo_current = state.cargo_current;
    snapshot.cargo_max = state.cargo_max;
    snapshot.fill_pct = state.cargo_max > 0.0 ? (state.cargo_current / state.cargo_max) * 100.0 : 0.0;
    snapshot.warning = state.cargo_max > 0.0 && snapshot.fill_pct >= static_cast<double>(warningThresholdPct);
    snapshot.state = state.state;
    snapshot.type = state.type;
    if (state.updated_at.time_since_epoch().count() != 0) {
      snapshot.age_ms =
          std::chrono::duration_cast<std::chrono::milliseconds>(now - state.updated_at).count();
    }
    snapshots.push_back(snapshot);
  }

  std::sort(snapshots.begin(), snapshots.end(), [](const auto& lhs, const auto& rhs) {
    if (lhs.warning != rhs.warning)
      return lhs.warning > rhs.warning;
    return lhs.fill_pct > rhs.fill_pct;
  });

  return snapshots;
}
