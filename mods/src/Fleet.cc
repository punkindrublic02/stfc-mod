#include "ShipStats.h"
#include "il2cpp/il2cpp_helper.h"
#include "stability_metrics.h"
#include <cstdint>
#include <mutex>

// Debug info for overlay/diagnostics
struct FleetDebugInfo {
  bool clsPreScan       = false;
  bool clsBattleTarget  = false;
  bool clsFleetDeployed = false;
  bool clsFleetsManager = false;
  bool clsFleetPlayer   = false;

  bool off_battleTarget = false;
  bool off_deployed     = false;
  bool off_id           = false;
  bool off_address      = false;

  bool method_GetInstance        = false;
  bool method_GetFleetPlayerData = false;

  bool widgetFound       = false;
  bool battleTargetFound = false;
  bool deployedFound     = false;
  bool fleetIdValid      = false;
  bool fleetsValid       = false;
  bool fleetPlayerValid  = false;
  bool shipObjectValid   = false;
  bool statsSuccess      = false;
};

FleetDebugInfo g_fleetDebug;

// tracked_objects is assumed to exist elsewhere in your IL2CPP helper system:
//   extern std::unordered_map<Il2CppClass*, std::vector<uintptr_t>> tracked_objects;
extern bool GetShipStats(void* shipObject, ShipStats& outStats);
extern std::mutex tracked_objects_mutex;

bool GetCurrentTargetShipStats(ShipStats& outStats)
{
  g_fleetDebug = {}; // reset every call

  // 1. Classes
  static auto clsPreScan =
      il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.Prime.Combat", "PreScanTargetWidget");
  static auto clsBattleTarget =
      il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.Prime.Combat", "BattleTargetData");
  static auto clsFleetDeployed =
      il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.PrimeServer.Models", "FleetDeployedData");
  static auto clsFleetsManager =
      il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.Prime.Fleets", "FleetsManager");
  static auto clsFleetPlayer =
      il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.PrimeServer.Models", "FleetPlayerData");

  g_fleetDebug.clsPreScan       = clsPreScan.isValidHelper();
  g_fleetDebug.clsBattleTarget  = clsBattleTarget.isValidHelper();
  g_fleetDebug.clsFleetDeployed = clsFleetDeployed.isValidHelper();
  g_fleetDebug.clsFleetsManager = clsFleetsManager.isValidHelper();
  g_fleetDebug.clsFleetPlayer   = clsFleetPlayer.isValidHelper();

  if (!g_fleetDebug.clsPreScan || !g_fleetDebug.clsFleetsManager) {
    StabilityMetrics::RecordTargetSnapshot(false, false, false, 0);
    return false;
  }

  // 2. Field offsets (cached)
  static ptrdiff_t off_battleTarget = clsPreScan.GetField("_battleTargetData").offset();
  static ptrdiff_t off_deployed     = clsBattleTarget.GetField("TargetFleetDeployedData").offset();
  static ptrdiff_t off_id           = clsFleetDeployed.GetField("ID").offset();
  static ptrdiff_t off_address      = clsFleetPlayer.GetField("Address").offset();

  g_fleetDebug.off_battleTarget = true;
  g_fleetDebug.off_deployed     = true;
  g_fleetDebug.off_id           = true;
  g_fleetDebug.off_address      = true;

  // 3. Methods (cached)
  static void* pGetInstance        = clsFleetsManager.GetMethod("GetInstance", 0);
  static void* pGetFleetPlayerData = clsFleetsManager.GetMethod("GetFleetPlayerData", 1);

  g_fleetDebug.method_GetInstance        = pGetInstance != nullptr;
  g_fleetDebug.method_GetFleetPlayerData = pGetFleetPlayerData != nullptr;

  if (!pGetInstance || !pGetFleetPlayerData) {
    StabilityMetrics::RecordTargetSnapshot(false, false, false, 0);
    return false;
  }

  // 4. PreScanTargetWidget instance
  void* widget = nullptr;
  {
    std::scoped_lock lk{tracked_objects_mutex};
    auto             it = tracked_objects.find(clsPreScan.get_cls());
    if (it != tracked_objects.end() && !it->second.empty())
      widget = reinterpret_cast<void*>(it->second.back());
  }

  g_fleetDebug.widgetFound = widget != nullptr;
  if (!widget) {
    StabilityMetrics::RecordTargetSnapshot(false, false, false, 0);
    return false;
  }

  auto read_ptr = [](void* base, ptrdiff_t offset) -> void* {
    if (!base)
      return nullptr;
    return *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(base) + offset);
  };

  // 5. widget -> _battleTargetData -> TargetFleetDeployedData
  void* battleTarget             = read_ptr(widget, off_battleTarget);
  g_fleetDebug.battleTargetFound = battleTarget != nullptr;

  void* deployed             = read_ptr(battleTarget, off_deployed);
  g_fleetDebug.deployedFound = deployed != nullptr;

  if (!deployed) {
    StabilityMetrics::RecordTargetSnapshot(g_fleetDebug.widgetFound, g_fleetDebug.battleTargetFound, false, 0);
    return false;
  }

  // 6. FleetDeployedData.ID -> fleetId
  uint64_t fleetId          = *reinterpret_cast<uint64_t*>(reinterpret_cast<uintptr_t>(deployed) + off_id);
  g_fleetDebug.fleetIdValid = fleetId != 0;
  StabilityMetrics::RecordTargetSnapshot(g_fleetDebug.widgetFound, g_fleetDebug.battleTargetFound,
                                         g_fleetDebug.deployedFound, fleetId);
  if (!fleetId)
    return false;

  // 7. FleetsManager.GetInstance()
  void* fleets             = reinterpret_cast<void* (*)()>(pGetInstance)();
  g_fleetDebug.fleetsValid = fleets != nullptr;
  if (!fleets)
    return false;

  // 8. GetFleetPlayerData(fleetId)
  void* fleetPlayer             = reinterpret_cast<void* (*)(void*, uint64_t)>(pGetFleetPlayerData)(fleets, fleetId);
  g_fleetDebug.fleetPlayerValid = fleetPlayer != nullptr;
  if (!fleetPlayer)
    return false;

  // 9. FleetPlayerData.Address -> ship object
  void* shipObject             = read_ptr(fleetPlayer, off_address);
  g_fleetDebug.shipObjectValid = shipObject != nullptr;
  if (!shipObject)
    return false;

  // 10. Ship stats
  bool ok                   = GetShipStats(shipObject, outStats);
  g_fleetDebug.statsSuccess = ok;
  return ok;
}
