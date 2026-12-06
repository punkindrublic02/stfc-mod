#pragma once
#include <cstdint>
#include <string_view>
#include <nlohmann/json.hpp>

// Returns the legacy {journal: ...} upload shape, or throws on invalid/mismatched data.
nlohmann::json DecodeJournalResponse(std::string_view bytes, uint64_t expected_id);
nlohmann::json DecodeProfileResponse(std::string_view bytes, bool alliance);
