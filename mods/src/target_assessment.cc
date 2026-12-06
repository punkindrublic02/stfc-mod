#include "target_assessment.h"

#include "errormsg.h"
#include "prime/FleetBarViewController.h"
#include "prime/FleetLocalViewController.h"
#include "prime/ScanEngageButtonsWidget.h"
#include "prime/PreScanTargetWidget.h"

#include <algorithm>
#include <mutex>

extern bool GetCurrentTargetShipStats(ShipStats& outStats);
extern bool GetShipStats(void* shipObject, ShipStats& outStats);

namespace {

std::mutex                 g_assessment_mutex;
TargetAssessment::Snapshot g_assessment;

const char* TargetKindName(bool is_armada, int fleet_type)
{
  if (is_armada) {
    return "armada";
  }
  if (fleet_type == static_cast<int>(DeployedFleetType::Marauder)) {
    return "hostile";
  }
  if (fleet_type == static_cast<int>(DeployedFleetType::Player)) {
    return "player";
  }
  return "target";
}

bool GetSelectedShipStats(uint64_t& fleetId, ShipStats& outStats)
{
  auto fleet_bar = ObjectFinder<FleetBarViewController>::Get();
  if (!fleet_bar || !fleet_bar->_fleetPanelController) {
    return false;
  }

  auto fleet = fleet_bar->_fleetPanelController->fleet;
  if (!fleet) {
    return false;
  }

  fleetId         = fleet->Id;
  auto shipObject = fleet->Address;
  if (!shipObject) {
    return false;
  }

  return GetShipStats(shipObject, outStats);
}

void BuildVerdict(TargetAssessment::Snapshot& snap)
{
  if (!snap.has_target) {
    snap.verdict = "No scan target";
    snap.detail  = "Open a hostile or armada pre-scan to compare it against your selected ship.";
    return;
  }

  if (!snap.has_current_stats || snap.current_stats.power <= 0.0f) {
    snap.verdict = "Select a ship";
    snap.detail  = "I can see the target, but not the selected ship power yet.";
    return;
  }

  if (!snap.has_target_stats || snap.target_stats.power <= 0.0f) {
    snap.verdict = "Need target stats";
    snap.detail  = "The target is visible, but the game has not exposed target power to the mod yet.";
    return;
  }

  snap.power_ratio = snap.current_stats.power / std::max(1.0f, snap.target_stats.power);

  if (snap.is_armada) {
    if (snap.power_ratio >= 1.35f) {
      snap.verdict = "Likely solo";
    } else if (snap.power_ratio >= 0.85f) {
      snap.verdict = "Risky solo";
    } else {
      snap.verdict = "Needs help";
    }
    snap.detail = "Armada estimate is power-only; officers, research, mitigation, and group size still matter.";
    return;
  }

  if (snap.power_ratio >= 1.15f) {
    snap.verdict = "Likely kill";
  } else if (snap.power_ratio >= 0.85f) {
    snap.verdict = "Risky";
  } else {
    snap.verdict = "Unlikely";
  }
  snap.detail = "Hostile estimate is power-only; damage triangle, officers, and buffs can swing the result.";
}

} // namespace

namespace TargetAssessment {

void UpdateFromPreScan(PreScanTargetWidget* widget)
{
  Snapshot next;

  auto battle_target = widget ? widget->_battleTargetData : nullptr;
  auto deployed      = battle_target ? battle_target->TargetFleetDeployedData : nullptr;
  if (deployed && deployed->ID > 0) {
    next.has_target      = true;
    next.target_fleet_id = static_cast<uint64_t>(deployed->ID);
    next.fleet_type      = static_cast<int>(deployed->FleetType);
    if (auto hull = deployed->Hull) {
      next.hull_type = static_cast<int>(hull->Type);
      next.is_armada = hull->Type == HullType::ArmadaTarget;
    }
  }

  if (next.has_target) {
    next.has_target_stats = GetCurrentTargetShipStats(next.target_stats);
  }

  next.has_current_stats = GetSelectedShipStats(next.current_fleet_id, next.current_stats);
  BuildVerdict(next);

  {
    std::scoped_lock lock(g_assessment_mutex);
    g_assessment = next;
  }
}

Snapshot GetSnapshot()
{
  std::scoped_lock lock(g_assessment_mutex);
  return g_assessment;
}

} // namespace TargetAssessment
