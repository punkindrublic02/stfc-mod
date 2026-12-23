#pragma once

#include "config.h"
#include <cpr/session.h>
#include <memory>

namespace data_sync
{
// Shared target transport: the token, proxy and standard headers come from TOML.
std::unique_ptr<cpr::Session> NewTargetSession(const SyncTargetConfig& config);
} // namespace data_sync
