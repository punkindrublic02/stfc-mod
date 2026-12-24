#include "features/website_crew_logic.h"
#include <cassert>
#include <iostream>

int main()
{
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
