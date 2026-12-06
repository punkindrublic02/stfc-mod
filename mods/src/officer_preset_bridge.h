#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct PendingOfficerPresetRequest {
  std::string          request_id;
  std::string          source;
  std::string          preset_name;
  int                  slot_order = 1;
  std::vector<int64_t> officer_ids;
};

void StorePendingOfficerPresetRequest(PendingOfficerPresetRequest request);
std::optional<PendingOfficerPresetRequest> GetPendingOfficerPresetRequest();
void ClearPendingOfficerPresetRequest(const std::string& request_id);
