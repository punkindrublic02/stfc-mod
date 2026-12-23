// Managed reads stay on the game thread; the D3D renderer reads value-only snapshots.
#include "features/features.h"
#include "game/personal.h"
#include "game/viewers.h"
#include "personal/fleet_state.h"
#include "personal/stability_metrics.h"
#include "personal/target_assessment.h"
#include <cmath>
#include <limits>
#include <mutex>
#include <unity/tracker.h>

namespace
{
il2cpp::GcHandle overlay_target_widget;
float            FleetStat(FleetPlayerData* fleet, int32_t id)
{
  const auto result = reinterpret_cast<PersonalPlayerFleet*>(fleet)->Stat(id);
  if (!result || !result.value)
    return 0;
  const auto value = result.value->CurrentValue();
  return std::isfinite(value) && value >= 0 && value <= std::numeric_limits<float>::max() ? static_cast<float>(value)
                                                                                          : 0;
}
} // namespace
void CapturePersonalOverlayTarget(PreScanTargetWidget* widget)
{ overlay_target_widget = il2cpp::GcHandle::Weak(widget); }

void RefreshPersonalOverlayData()
{
  const auto tracking = unity::detail::Stats();
  StabilityMetrics::SetTrackerTotals(tracking.adds, tracking.removes, tracking.duplicates, tracking.liveness_passes,
                                     tracking.liveness_removed, tracking.max_liveness_ms);
  auto*                      panel    = FleetBarViewController::NewestPanel();
  auto*                      selected = panel ? panel->fleet() : nullptr;
  TargetAssessment::Snapshot snapshot;
  if (selected) {
    snapshot.current_fleet_id     = selected->Id();
    snapshot.current_stats.power  = FleetStat(selected, 1798651783);
    snapshot.current_stats.hull   = FleetStat(selected, 1840135020);
    snapshot.current_stats.shield = FleetStat(selected, -1261778922);
    snapshot.current_stats.level  = static_cast<int>(selected->Level());
    snapshot.has_current_stats    = snapshot.current_stats.power > 0;
  }
  auto  owner  = il2cpp::GcHandle::Strong(overlay_target_widget.Get());
  auto* widget = owner.Get<PreScanTargetWidget>();
  auto* battle = widget ? widget->battleTargetData() : nullptr;
  auto* target = battle ? battle->TargetFleetDeployedData() : nullptr;
  if (target && target->Id() > 0) {
    snapshot.has_target      = true;
    snapshot.target_fleet_id = target->Id();
    snapshot.fleet_type      = static_cast<int>(target->FleetType());
    if (auto* hull = target->Hull()) {
      snapshot.hull_type = static_cast<int>(hull->Type());
      snapshot.is_armada = hull->Type() == HullType::ArmadaTarget;
    }
    snapshot.target_stats.power = static_cast<float>(reinterpret_cast<PersonalFleet*>(target)->Strength());
    snapshot.target_stats.level = target->Level();
    snapshot.has_target_stats   = snapshot.target_stats.power > 0;
  }
  StabilityMetrics::RecordTargetSnapshot(widget != nullptr, battle != nullptr, target != nullptr,
                                         snapshot.target_fleet_id);
  TargetAssessment::StoreSnapshot(std::move(snapshot));
  auto* bar     = unity::Newest<FleetBarViewController>();
  auto* context = bar ? bar->CanvasContext() : nullptr;
  auto* fleets  = context ? context->FleetData() : nullptr;
  if (!fleets)
    return;
  for (auto* fleet : *fleets) {
    if (!fleet || !fleet->HasShip() || fleet->Id() <= 0)
      continue;
    auto* cargo    = fleet->CargoHoldData();
    auto* progress = cargo ? cargo->CurrentCargo() : nullptr;
    if (!progress)
      continue;
    const auto current = progress->CurrentValue(), maximum = progress->MaxValue();
    if (!std::isfinite(current) || !std::isfinite(maximum) || current < 0 || maximum <= 0)
      continue;
    UpdateFleetCargo(fleet->Id(), current, maximum);
    std::lock_guard lock(g_fleetMutex);
    auto&           row = g_fleetStates[fleet->Id()];
    row.state           = static_cast<int>(fleet->CurrentState());
    row.type            = static_cast<int>(DeployedFleetType::Player);
  }
}
void ResetPersonalOverlayData()
{
  overlay_target_widget.Reset();
  TargetAssessment::StoreSnapshot({});
  std::lock_guard lock(g_fleetMutex);
  g_fleetStates.clear();
}
