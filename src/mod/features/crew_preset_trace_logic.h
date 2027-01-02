#pragma once

#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace crew_preset_trace
{
inline bool MatchesPath(std::string_view path)
{
  path = path.substr(0, path.find_first_of("?#"));
  while (path.starts_with('/'))
    path.remove_prefix(1);
  while (path.ends_with('/'))
    path.remove_suffix(1);
  return path == "officer_presets/assign_preset";
}
inline std::string Lower(std::string value)
{
  std::ranges::transform(value, value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value;
}
inline bool PublicHeader(const std::string& name)
{
  const auto key = Lower(name);
  return key == "content-type" || key == "accept" || key == "content-encoding" || key == "user-agent"
         || key == "x-prime-version" || key == "x-instance-id" || key == "x-prime-sync" || key == "x-unity-version";
}
inline void Redact(nlohmann::json& value)
{
  if (value.is_object()) {
    for (auto& [key, item] : value.items()) {
      const auto name = Lower(key);
      if (name.find("token") != std::string::npos || name.find("session") != std::string::npos
          || name.find("password") != std::string::npos || name.find("authorization") != std::string::npos
          || name.find("cookie") != std::string::npos || name.find("secret") != std::string::npos)
        item = "[REDACTED]";
      else
        Redact(item);
    }
  } else if (value.is_array()) {
    for (auto& item : value)
      Redact(item);
  }
}
inline nlohmann::json Body(std::string_view text)
{
  auto parsed = nlohmann::json::parse(text, nullptr, false);
  if (!parsed.is_discarded()) {
    Redact(parsed);
    return {{"encoding", "json"}, {"body", std::move(parsed)}};
  }
  // Do not put opaque binary or free-form server text in the console: its contents cannot be redacted reliably.
  return {{"encoding", "non-json"}, {"bytes", text.size()}, {"body", nullptr}};
}
} // namespace crew_preset_trace
