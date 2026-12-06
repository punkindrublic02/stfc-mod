#pragma once

#include "ShipStats.h"

#include <cstdint>
#include <string>

struct PreScanTargetWidget;

namespace TargetAssessment {

struct Snapshot {
  bool        has_target        = false;
  bool        has_target_stats  = false;
  bool        has_current_stats = false;
  bool        is_armada         = false;
  uint64_t    target_fleet_id   = 0;
  uint64_t    current_fleet_id  = 0;
  int         fleet_type        = 0;
  int         hull_type         = -1;
  ShipStats   target_stats;
  ShipStats   current_stats;
  float       power_ratio       = 0.0f;
  std::string verdict;
  std::string detail;
};

void     UpdateFromPreScan(PreScanTargetWidget* widget);
Snapshot GetSnapshot();

} // namespace TargetAssessment
