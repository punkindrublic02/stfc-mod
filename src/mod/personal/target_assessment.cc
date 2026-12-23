#include "target_assessment.h"
#include <algorithm>
#include <mutex>

namespace
{
std::mutex                 assessment_mutex;
TargetAssessment::Snapshot assessment;
} // namespace
namespace TargetAssessment
{
void StoreSnapshot(Snapshot snapshot)
{
  if (!snapshot.has_target)
    snapshot.verdict = "No scan target";
  else if (!snapshot.has_current_stats)
    snapshot.verdict = "Select a ship";
  else if (!snapshot.has_target_stats)
    snapshot.verdict = "Need target stats";
  else {
    snapshot.power_ratio = snapshot.current_stats.power / std::max(1.0f, snapshot.target_stats.power);
    snapshot.verdict     = snapshot.power_ratio >= 1.15f   ? "Higher power"
                           : snapshot.power_ratio >= 0.85f ? "Similar power"
                                                           : "Lower power";
  }
  snapshot.detail = "Power-only comparison; officers, research, buffs, damage triangle and group size still matter.";
  std::lock_guard lock(assessment_mutex);
  assessment = std::move(snapshot);
}
Snapshot GetSnapshot()
{
  std::lock_guard lock(assessment_mutex);
  return assessment;
}
} // namespace TargetAssessment
