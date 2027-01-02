#include "features/crew_preset_trace_logic.h"
#include "features/website_crew_logic.h"
#include <cassert>
#include <iostream>

int main()
{
  assert(crew_preset_trace::MatchesPath("/officer_presets/assign_preset"));
  assert(crew_preset_trace::MatchesPath("officer_presets/assign_preset"));
  assert(crew_preset_trace::MatchesPath("//officer_presets/assign_preset/"));
  assert(crew_preset_trace::MatchesPath("/officer_presets/assign_preset?x=1"));
  assert(!crew_preset_trace::MatchesPath("/officer_presets/assign_preset_extra"));
  assert(!crew_preset_trace::MatchesPath("/auth/login"));
  assert(!crew_preset_trace::PublicHeader("X-AUTH-SESSION-ID"));
  assert(!crew_preset_trace::PublicHeader("Authorization"));
  assert(!crew_preset_trace::PublicHeader("Set-Cookie"));
  assert(crew_preset_trace::PublicHeader("Content-Type"));
  const auto trace =
      crew_preset_trace::Body(R"({"order":0,"officer_ids":[9007199254740993],"nested":{"session_id":"hidden"}})");
  assert(trace["body"]["officer_ids"][0] == 9007199254740993LL);
  assert(trace["body"]["nested"]["session_id"] == "[REDACTED]");
  assert(crew_preset_trace::Body("binary")["encoding"] == "non-json");
  static_assert(website_crew::IsPresetOneSave(0));
  static_assert(!website_crew::IsPresetOneSave(1));
  static_assert(!website_crew::IsPresetOneSave(-1));
  static_assert(!website_crew::IsPresetOneSave(31));
  using nlohmann::json;
  json       request{{"version", 1},
                     {"slot_order", 1},
                     {"request_id", "request-1"},
                     {"player_id", "player-a"},
                     {"preset_name", "Saved crew"},
                     {"expires_at", 4000},
                     {"remaining_ms", 3000},
                     {"status", "delivered"},
                     {"crew",
                      {{"captain", "9007199254740993"},
                       {"bridge", {"2", "3"}},
                       {"below_deck", {"4", "5"}},
                       {"officer_ids", {"9007199254740993", "2", "3", "4", "5"}}}}};
  const auto valid = website_crew::Parse(request, "player-a", 1000);
  assert(valid && valid->officers.size() == 5 && valid->officers[0] == 9007199254740993LL && valid->expires == 4000);
  assert(website_crew::MatchesPreset(*valid, "Saved crew", valid->officers));
  json saved{{"sid", 1931516794494080385LL},
             {"slot_type", 2},
             {"params", {{"name", "Saved crew"}, {"order", 0}, {"officer_ids", valid->officers}}}};
  assert(website_crew::MatchesServerSlot(*valid, 1931516794494080385LL, saved));
  const json saveBody{
      {"slot_id", 1931516794494080385LL}, {"name", "Saved crew"}, {"order", 0}, {"officer_ids", valid->officers}};
  assert(website_crew::MatchesNativeSave(*valid, 1931516794494080385LL, saveBody));
  assert(!website_crew::MatchesNativeSave(*valid, 123, saveBody));
  assert(!website_crew::MatchesNativeSave(*valid, 1931516794494080385LL, json::object()));
  assert(!website_crew::MatchesServerSlot(*valid, 1931516794494080384LL, saved));
  saved["params"]["officer_ids"][0] = 42;
  assert(!website_crew::MatchesServerSlot(*valid, 1931516794494080385LL, saved));
  assert(!website_crew::MatchesServerSlot(*valid, 1931516794494080385LL, json::object()));
  assert(website_crew::MatchesPreset(*valid, "Saved crew", {9007199254740993LL, 2, 3, 4, 5, 0}));
  assert(!website_crew::MatchesPreset(*valid, "Other", valid->officers));
  assert(!website_crew::MatchesPreset(*valid, "Saved crew", {9007199254740993LL, 3, 2, 4, 5}));
  assert(!website_crew::MatchesPreset(*valid, "Saved crew", {9007199254740993LL, 2, 3, 4, 5, 6}));
  assert(!website_crew::MatchesPreset(*valid, "Saved crew", {9007199254740993LL, 2, 3}));
  assert(!website_crew::Parse(request, "player-b", 1000));
  auto expired            = request;
  expired["remaining_ms"] = 0;
  assert(!website_crew::Parse(expired, "player-a", 1000));
  assert(!website_crew::Parse(request, "player-a", -400000));
  auto bad          = request;
  bad["slot_order"] = 2;
  assert(!website_crew::Parse(bad, "player-a", 1000));
  bad           = request;
  bad["status"] = "submitted";
  assert(!website_crew::Parse(bad, "player-a", 1000));
  bad                           = request;
  bad["crew"]["officer_ids"][0] = "2";
  assert(!website_crew::Parse(bad, "player-a", 1000));
  bad                           = request;
  bad["crew"]["captain"]        = "9223372036854775808";
  bad["crew"]["officer_ids"][0] = "9223372036854775808";
  assert(!website_crew::Parse(bad, "player-a", 1000));
  bad                           = request;
  bad["crew"]["captain"]        = "12junk";
  bad["crew"]["officer_ids"][0] = "12junk";
  assert(!website_crew::Parse(bad, "player-a", 1000));
  bad                           = request;
  bad["crew"]["captain"]        = 12;
  bad["crew"]["officer_ids"][0] = 12;
  assert(!website_crew::Parse(bad, "player-a", 1000));
  bad                        = request;
  bad["crew"]["below_deck"]  = {"2"};
  bad["crew"]["officer_ids"] = {"9007199254740993", "2", "3", "2"};
  assert(!website_crew::Parse(bad, "player-a", 1000));
  bad                = request;
  bad["preset_name"] = "bad\nname";
  assert(!website_crew::Parse(bad, "player-a", 1000));
  bad                       = request;
  bad["crew"]["below_deck"] = {"4", "5", "6", "7", "8", "9", "10", "11"};
  assert(!website_crew::Parse(bad, "player-a", 1000));
  assert(!website_crew::Parse(json{}, "player-a", 1000));
  std::cout << "Website crew validation and native zero-based preset selection tests passed\n";
}
