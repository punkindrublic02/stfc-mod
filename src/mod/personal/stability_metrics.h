#pragma once

#include <cstdint>

namespace StabilityMetrics
{
void SetTrackerTotals(uint64_t adds, uint64_t removes, uint64_t duplicates, uint64_t passes, uint64_t removed, uint64_t max_ms);
void RecordTrackedAdd();
void RecordTrackedRemove();
void RecordTrackerDuplicate();
void RecordLivenessPass(uint64_t duration_ms, uint64_t removed_objects);

void RecordTargetSnapshot(bool widget_found, bool battle_target_found, bool deployed_found, uint64_t fleet_id);

uint64_t TrackedAdds();
uint64_t TrackedRemoves();
uint64_t TrackerDuplicates();
uint64_t LivenessPasses();
uint64_t LivenessRemoved();
uint64_t MaxLivenessMs();
uint64_t TargetReads();
uint64_t TargetValidReads();
uint64_t TargetLostTransitions();
uint64_t TargetMissingWidget();
uint64_t TargetMissingBattleTarget();
uint64_t TargetMissingDeployed();
uint64_t TargetMissingFleetId();
uint64_t TargetPendingFleetId();
uint64_t LastTargetFleetId();
} // namespace StabilityMetrics
