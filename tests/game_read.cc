#include "personal/game_read_logic.h"
#include <cassert>
#include <iostream>

int main()
{
  using nlohmann::json;
  assert(game_read::Parse("context", json::object()));
  assert(!game_read::Parse("attack", json::object()));
  assert(!game_read::Parse("context", {{"url", "https://example.com"}}));
  assert(!game_read::Parse("hostiles", {{"limit", 51}}));
  assert(!game_read::Parse("hostiles", {{"level", true}}));
  assert(!game_read::Parse("system_details", {{"system_id", "9223372036854775808"}}));
  assert(!game_read::Parse("system_details", json::object()));
  const auto detail = game_read::Parse("system_details", {{"system_id", "9007199254740993"}});
  assert(detail && detail->system == "9007199254740993");
  const auto filter =
      game_read::Parse("hostiles", {{"query", "Klingon Prototype"}, {"level", 72}, {"offset", 5000}, {"limit", 20}});
  assert(filter && filter->offset == 5000 && filter->limit == 20);
  assert(game_read::Matches(*filter, {{"name", "KLINGON POLARON PROTOTYPE"}, {"level", 72}}));
  assert(!game_read::Matches(*filter, {{"name", "Klingon Prototype"}, {"level", 71}}));
  std::cout << "Read-only mod agent validation, IDs and filters passed\n";
}
