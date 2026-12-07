#pragma once

// Battle journals from POST /journals/get. Since 2026-11-19 the game server answers with protobuf
// (ServiceResponse, entity group TYPE_BATTLEREPORT, JournalResponse) instead of JSON. The converter rebuilds the
// journal object the JSON server sent as response["journal"]: same keys, nesting and JSON types, with keys the wire
// no longer carries left out rather than invented, and "journal_src":"pb1" added. It uses only the generated
// protobuf code, nlohmann::json and the standard library, so the sync tests link it without the game.

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace data_sync
{
// True when the first non-whitespace byte is '{': a server that still answers with JSON.
bool IsJsonBody(std::string_view body);

// Match the response to the requested battle without converting 64-bit ids through a floating-point value.
inline bool JournalMatchesId(const nlohmann::json& journal, uint64_t expected_id)
{
  if (expected_id == 0 || !journal.is_object())
    return false;
  const auto id = journal.find("id");
  if (id == journal.end())
    return false;
  if (id->is_number_unsigned())
    return id->get<uint64_t>() == expected_id;
  if (id->is_number_integer()) {
    const auto value = id->get<int64_t>();
    return value > 0 && static_cast<uint64_t>(value) == expected_id;
  }
  return id->is_string() && id->get_ref<const std::string&>() == std::to_string(expected_id);
}

// The journal object for a protobuf /journals/get body, or nullopt with a short reason in `error`. Never throws.
std::optional<nlohmann::json> JournalFromProtobuf(std::string_view body, std::string* error = nullptr);
} // namespace data_sync
