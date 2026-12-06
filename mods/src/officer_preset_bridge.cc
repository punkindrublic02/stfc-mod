#include "officer_preset_bridge.h"

#include <mutex>

namespace
{
std::mutex                                      pending_officer_preset_mtx;
std::optional<PendingOfficerPresetRequest>     pending_officer_preset;
}

void StorePendingOfficerPresetRequest(PendingOfficerPresetRequest request)
{
  std::scoped_lock lk(pending_officer_preset_mtx);
  pending_officer_preset = std::move(request);
}

std::optional<PendingOfficerPresetRequest> GetPendingOfficerPresetRequest()
{
  std::scoped_lock lk(pending_officer_preset_mtx);
  return pending_officer_preset;
}

void ClearPendingOfficerPresetRequest(const std::string& request_id)
{
  std::scoped_lock lk(pending_officer_preset_mtx);
  if (!pending_officer_preset.has_value()) {
    return;
  }

  if (request_id.empty() || pending_officer_preset->request_id == request_id) {
    pending_officer_preset.reset();
  }
}
