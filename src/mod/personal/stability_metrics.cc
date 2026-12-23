#include "stability_metrics.h"

#include <atomic>

namespace
{
std::atomic<uint64_t> tracked_adds{0};
std::atomic<uint64_t> tracked_removes{0};
std::atomic<uint64_t> tracker_duplicates{0};
std::atomic<uint64_t> liveness_passes{0};
std::atomic<uint64_t> liveness_removed{0};
std::atomic<uint64_t> max_liveness_ms{0};

std::atomic<uint64_t> target_reads{0};
std::atomic<uint64_t> target_valid_reads{0};
std::atomic<uint64_t> target_lost_transitions{0};
std::atomic<uint64_t> target_missing_widget{0};
std::atomic<uint64_t> target_missing_battle_target{0};
std::atomic<uint64_t> target_missing_deployed{0};
std::atomic<uint64_t> target_missing_fleet_id{0};
std::atomic<uint64_t> target_pending_fleet_id{0};
std::atomic<uint64_t> last_target_fleet_id{0};
std::atomic<bool>     had_valid_target{false};

void update_max(std::atomic<uint64_t>& target, uint64_t value)
{
  uint64_t current = target.load(std::memory_order_relaxed);
  while (value > current
         && !target.compare_exchange_weak(current, value, std::memory_order_relaxed, std::memory_order_relaxed)) {}
}
} // namespace

namespace StabilityMetrics
{
void SetTrackerTotals(uint64_t adds, uint64_t removes, uint64_t duplicates, uint64_t passes, uint64_t removed,
                      uint64_t max_ms)
{
  tracked_adds.store(adds);
  tracked_removes.store(removes);
  tracker_duplicates.store(duplicates);
  liveness_passes.store(passes);
  liveness_removed.store(removed);
  max_liveness_ms.store(max_ms);
}
void RecordTrackedAdd()
{ tracked_adds.fetch_add(1, std::memory_order_relaxed); }

void RecordTrackedRemove()
{ tracked_removes.fetch_add(1, std::memory_order_relaxed); }

void RecordTrackerDuplicate()
{ tracker_duplicates.fetch_add(1, std::memory_order_relaxed); }

void RecordLivenessPass(uint64_t duration_ms, uint64_t removed_objects)
{
  liveness_passes.fetch_add(1, std::memory_order_relaxed);
  liveness_removed.fetch_add(removed_objects, std::memory_order_relaxed);
  update_max(max_liveness_ms, duration_ms);
}

void RecordTargetSnapshot(bool widget_found, bool battle_target_found, bool deployed_found, uint64_t fleet_id)
{
  target_reads.fetch_add(1, std::memory_order_relaxed);

  const bool valid = widget_found && battle_target_found && deployed_found && fleet_id != 0;
  if (valid) {
    target_valid_reads.fetch_add(1, std::memory_order_relaxed);
    last_target_fleet_id.store(fleet_id, std::memory_order_relaxed);
    target_pending_fleet_id.store(0, std::memory_order_relaxed);
    had_valid_target.store(true, std::memory_order_relaxed);
    return;
  }

  if (!widget_found) {
    target_missing_widget.fetch_add(1, std::memory_order_relaxed);
    target_pending_fleet_id.store(0, std::memory_order_relaxed);
  } else if (!battle_target_found) {
    target_missing_battle_target.fetch_add(1, std::memory_order_relaxed);
    target_pending_fleet_id.store(0, std::memory_order_relaxed);
  } else if (!deployed_found) {
    target_missing_deployed.fetch_add(1, std::memory_order_relaxed);
    target_pending_fleet_id.store(0, std::memory_order_relaxed);
  } else if (fleet_id == 0) {
    target_missing_fleet_id.fetch_add(1, std::memory_order_relaxed);
    target_pending_fleet_id.fetch_add(1, std::memory_order_relaxed);
    return;
  } else {
    target_pending_fleet_id.store(0, std::memory_order_relaxed);
  }

  if (had_valid_target.exchange(false, std::memory_order_relaxed)) {
    target_lost_transitions.fetch_add(1, std::memory_order_relaxed);
  }
}

uint64_t TrackedAdds()
{ return tracked_adds.load(std::memory_order_relaxed); }

uint64_t TrackedRemoves()
{ return tracked_removes.load(std::memory_order_relaxed); }

uint64_t TrackerDuplicates()
{ return tracker_duplicates.load(std::memory_order_relaxed); }

uint64_t LivenessPasses()
{ return liveness_passes.load(std::memory_order_relaxed); }

uint64_t LivenessRemoved()
{ return liveness_removed.load(std::memory_order_relaxed); }

uint64_t MaxLivenessMs()
{ return max_liveness_ms.load(std::memory_order_relaxed); }

uint64_t TargetReads()
{ return target_reads.load(std::memory_order_relaxed); }

uint64_t TargetValidReads()
{ return target_valid_reads.load(std::memory_order_relaxed); }

uint64_t TargetLostTransitions()
{ return target_lost_transitions.load(std::memory_order_relaxed); }

uint64_t TargetMissingWidget()
{ return target_missing_widget.load(std::memory_order_relaxed); }

uint64_t TargetMissingBattleTarget()
{ return target_missing_battle_target.load(std::memory_order_relaxed); }

uint64_t TargetMissingDeployed()
{ return target_missing_deployed.load(std::memory_order_relaxed); }

uint64_t TargetMissingFleetId()
{ return target_missing_fleet_id.load(std::memory_order_relaxed); }

uint64_t TargetPendingFleetId()
{ return target_pending_fleet_id.load(std::memory_order_relaxed); }

uint64_t LastTargetFleetId()
{ return last_target_fleet_id.load(std::memory_order_relaxed); }
} // namespace StabilityMetrics
