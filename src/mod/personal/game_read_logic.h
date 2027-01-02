#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace game_read
{
struct Filter {
  std::string            query, system;
  std::optional<int32_t> level;
  int32_t                offset = 0, limit = 12;
};
inline bool Allowed(const std::string& op)
{ return op == "context" || op == "hostiles" || op == "systems" || op == "selected_fleet" || op == "system_details"; }
inline bool Id(const std::string& value)
{
  if (value.empty() || value.size() > 19
      || !std::ranges::all_of(value, [](unsigned char c) { return c >= '0' && c <= '9'; }))
    return false;
  return value.size() < 19 || value <= "9223372036854775807";
}
inline std::optional<Filter> Parse(const std::string& op, const nlohmann::json& args)
{
  if (!Allowed(op) || !args.is_object())
    return {};
  Filter out;
  try {
    for (const auto& [key, value] : args.items()) {
      const bool list = op == "hostiles" || op == "systems";
      if (key == "system_id" && (list || op == "system_details")) {
        if (!value.is_string() || !Id(value.get<std::string>()))
          return {};
        out.system = value.get<std::string>();
      } else if (key == "query" && list) {
        if (!value.is_string() || value.get_ref<const std::string&>().size() > 200)
          return {};
        out.query = value.get<std::string>();
      } else if ((key == "level" || key == "offset" || key == "limit") && list) {
        if (!value.is_number_integer())
          return {};
        const auto n = value.get<int64_t>();
        if (key == "level") {
          if (n < 0 || n > 1000)
            return {};
          out.level = static_cast<int32_t>(n);
        }
        if (key == "offset") {
          if (n < 0 || n > 100000)
            return {};
          out.offset = static_cast<int32_t>(n);
        }
        if (key == "limit") {
          if (n < 1 || n > 50)
            return {};
          out.limit = static_cast<int32_t>(n);
        }
      } else
        return {};
    }
  } catch (const nlohmann::json::exception&) {
    return {};
  }
  if (op == "system_details" && out.system.empty())
    return {};
  return out;
}
inline std::string Lower(std::string value)
{
  for (auto& c : value)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return value;
}
inline bool Matches(const Filter& filter, const nlohmann::json& row)
{
  if (filter.level && row.value("level", -1) != *filter.level)
    return false;
  if (!filter.system.empty() && row.value("system_id", row.value("id", std::string{})) != filter.system)
    return false;
  const auto text  = Lower(row.value("name", std::string{}) + " " + row.value("id", std::string{}));
  const auto query = Lower(filter.query);
  size_t     start = 0;
  while (start < query.size()) {
    const auto end = query.find(' ', start);
    if (text.find(query.substr(start, end == std::string::npos ? end : end - start)) == std::string::npos)
      return false;
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  return true;
}
} // namespace game_read
