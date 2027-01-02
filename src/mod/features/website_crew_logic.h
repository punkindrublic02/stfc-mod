#pragma once

#include <charconv>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace website_crew
{
// The website labels the first preset Slot 1; the native Save API uses zero-based order.
inline constexpr bool IsPresetOneSave(int32_t native_order)
{ return native_order == 0; }

struct Request {
  std::string          id, player, name;
  int64_t              expires = 0;
  std::vector<int64_t> officers;
};

// Require a change in the saved slot, not just a matching pre-existing preset.
inline bool MatchesPreset(const Request& request, const std::string& name, const std::vector<int64_t>& ids)
{
  if (request.name != name || ids.size() < request.officers.size())
    return false;
  for (size_t i = 0; i < ids.size(); ++i)
    if (ids[i] != (i < request.officers.size() ? request.officers[i] : 0))
      return false;
  return true;
}

inline bool MatchesNativeSave(const Request& request, int64_t slot, const nlohmann::json& body)
{
  try {
    return body.at("slot_id") == slot && body.at("order") == 0
           && MatchesPreset(request, body.at("name").get<std::string>(),
                            body.at("officer_ids").get<std::vector<int64_t>>());
  } catch (const nlohmann::json::exception&) {
    return false;
  }
}
inline bool MatchesServerSlot(const Request& request, int64_t slot, const nlohmann::json& record)
{
  try {
    if (!record.is_object() || record.at("sid") != slot || record.at("slot_type") != 2)
      return false;
    const auto& params = record.at("params");
    return params.at("order") == 0
           && MatchesPreset(request, params.at("name").get<std::string>(),
                            params.at("officer_ids").get<std::vector<int64_t>>());
  } catch (const nlohmann::json::exception&) {
    return false;
  }
}

inline std::optional<Request> Parse(const nlohmann::json& value, const std::string& player, int64_t now)
{
  try {
    if (!value.is_object() || value.at("version") != 1 || value.at("slot_order") != 1
        || value.at("player_id").get<std::string>() != player || value.at("status") != "delivered")
      return {};
    if (!value.at("remaining_ms").is_number_integer())
      return {};
    const auto remaining = value.at("remaining_ms").get<int64_t>();
    if (remaining <= 0 || remaining > 300000 || now < 0 || now > std::numeric_limits<int64_t>::max() - remaining)
      return {};
    // Use remaining lifetime so the hosted API and PC do not need identical wall clocks.
    Request request{value.at("request_id").get<std::string>(),
                    player,
                    value.at("preset_name").get<std::string>(),
                    now + remaining,
                    {}};
    if (player.empty() || request.id.empty() || request.id.size() > 80 || request.name.empty()
        || request.name.size() > 320 || request.expires <= now || request.expires - now > 300000)
      return {};
    for (char c : request.name)
      if (static_cast<unsigned char>(c) < 32)
        return {};
    const auto& crew = value.at("crew");
    if (!crew.at("bridge").is_array() || crew.at("bridge").size() != 2 || !crew.at("below_deck").is_array()
        || crew.at("below_deck").size() > 7 || !crew.at("officer_ids").is_array())
      return {};
    auto ordered = nlohmann::json::array({crew.at("captain"), crew.at("bridge")[0], crew.at("bridge")[1]});
    for (const auto& id : crew.at("below_deck"))
      ordered.push_back(id);
    if (ordered != crew.at("officer_ids"))
      return {};
    std::unordered_set<int64_t> seen;
    for (const auto& item : ordered) {
      const auto text         = item.get<std::string>();
      int64_t    id           = 0;
      const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), id);
      if (text.empty() || text.front() == '0' || error != std::errc{} || end != text.data() + text.size() || id <= 0
          || !seen.insert(id).second)
        return {};
      request.officers.push_back(id);
    }
    return request;
  } catch (const nlohmann::json::exception&) {
    return {};
  }
}
} // namespace website_crew
