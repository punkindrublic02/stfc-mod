#pragma once
#include <nlohmann/json.hpp>
#include <optional>
#include <string_view>
std::optional<nlohmann::json> ParsePersonalQuickScan(std::string_view bytes);
