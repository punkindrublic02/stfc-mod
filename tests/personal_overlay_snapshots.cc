#include "personal/fleet_state.h"
#include "personal/target_assessment.h"
#include "personal/stability_metrics.h"
#include <cassert>
#include <iostream>
int main()
{
  constexpr int64_t id = 1136354831100099221LL;
  UpdateFleetCargo(id, 1000.25, 4000.0);
  const auto rows = GetFleetCargoSnapshots(85);
  assert(rows.size() == 1 && rows[0].fleet_id == id && rows[0].cargo_current == 1000.25);
  assert(rows[0].fill_pct > 25 && !rows[0].warning);
  TargetAssessment::Snapshot target;
  target.has_target = target.has_target_stats = target.has_current_stats = true;
  target.target_fleet_id = id; target.current_stats.power = 12000; target.target_stats.power = 9000;
  TargetAssessment::StoreSnapshot(target);
  assert(TargetAssessment::GetSnapshot().power_ratio > 1.3f);
  TargetAssessment::StoreSnapshot({});
  assert(!TargetAssessment::GetSnapshot().has_target && TargetAssessment::GetSnapshot().power_ratio == 0);
  StabilityMetrics::RecordTargetSnapshot(true, true, true, id);
  assert(StabilityMetrics::LastTargetFleetId() == static_cast<uint64_t>(id));
  StabilityMetrics::SetTrackerTotals(8, 3, 2, 9, 1, 4);
  assert(StabilityMetrics::TrackedAdds() == 8 && StabilityMetrics::TrackedRemoves() == 3);
  assert(StabilityMetrics::MaxLivenessMs() == 4);
  std::cout << "Personal overlay snapshots, 64-bit fleet IDs, target reset and tracker totals passed\n";
}
