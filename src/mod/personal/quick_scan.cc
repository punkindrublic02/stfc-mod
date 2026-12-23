#include "quick_scan.h"
#include <stfc.sync.pb.h>

namespace
{
bool IsOwner(const std::string& value)
{
  if (value.empty() || value.size() > 128)
    return false;
  for (unsigned char c : value)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'
          || c == '.'))
      return false;
  return true;
}
std::optional<nlohmann::json> BuildScan(const Digit::PrimeServer::Models::PersonalStarbaseScan& scan, const char* shape)
{
  using nlohmann::json;
  const bool uid = IsOwner(scan.owner_user_id()), owner = IsOwner(scan.owner_id());
  if (!uid && !owner)
    return {};
  const auto id = owner ? scan.owner_id() : scan.owner_user_id();
  json       result{{"target_type", 57},
                    {"scan_type", "starbase_detailed_scan"},
                    {"parse_shape", shape},
                    {"owner_user_id", uid ? json(scan.owner_user_id()) : json(nullptr)},
                    {"owner_id", id},
                    {"owner_name", nullptr},
                    {"owner_level", nullptr},
                    {"owner_alliance_id", nullptr},
                    {"num_drydocks", scan.num_drydocks()},
                    {"num_defence_platforms", scan.num_defence_platforms()},
                    {"current_shield_hp", scan.current_shield_hp()},
                    {"max_shield_hp", scan.max_shield_hp()},
                    {"current_hp", scan.current_hp()},
                    {"max_hp", scan.max_hp()},
                    {"shield_id", nullptr},
                    {"shield_target", nullptr},
                    {"shield_resource_id", nullptr},
                    {"shield_triggered_on", nullptr},
                    {"shield_expiry_time", nullptr},
                    {"ceasefire_broken_at", nullptr}};
  if (scan.has_player_shield()) {
    const auto& shield           = scan.player_shield();
    result["shield_id"]          = shield.id();
    result["shield_target"]      = shield.target();
    result["shield_resource_id"] = shield.peaceshieldresourceid();
    if (shield.has_triggeredon())
      result["shield_triggered_on"] = shield.triggeredon().seconds();
    if (shield.has_expirytime())
      result["shield_expiry_time"] = shield.expirytime().seconds();
  }
  if (scan.has_ceasefire_broken_at())
    result["ceasefire_broken_at"] = scan.ceasefire_broken_at().seconds();
  result["resources"] = json::object();
  for (const auto& [rid, amount] : scan.resources())
    result["resources"][std::to_string(rid)] = amount;
  return result;
}
} // namespace
std::optional<nlohmann::json> ParsePersonalQuickScan(std::string_view bytes)
{
  if (bytes.empty() || bytes.size() > 8 * 1024 * 1024)
    return {};
  Digit::PrimeServer::Models::PersonalStarbaseScanResponse response;
  if (response.ParseFromArray(bytes.data(), static_cast<int>(bytes.size())) && response.has_scan())
    if (auto result = BuildScan(response.scan(), "response"))
      return result;
  Digit::PrimeServer::Models::PersonalStarbaseScan scan;
  if (scan.ParseFromArray(bytes.data(), static_cast<int>(bytes.size())))
    return BuildScan(scan, "direct");
  return {};
}
