#include "sync/journal.h"

#include <iostream>
#include <stdexcept>

int main()
{
  using nlohmann::json;
  using data_sync::JournalMatchesId;
  const auto check = [](bool ok, const char* message) {
    if (!ok)
      throw std::runtime_error(message);
  };
  try {
    constexpr uint64_t id = 2860000000000000001ULL;
    check(JournalMatchesId(json{{"id", id}}, id), "unsigned journal id matches");
    check(JournalMatchesId(json{{"id", static_cast<int64_t>(id)}}, id), "signed journal id matches");
    check(JournalMatchesId(json{{"id", std::to_string(id)}}, id), "legacy string id matches");
    check(!JournalMatchesId(json{{"id", id + 1}}, id), "another journal must not be published under this id");
    check(!JournalMatchesId(json{{"id", std::to_string(id + 1)}}, id), "different string id is refused");
    check(!JournalMatchesId(json{{"id", static_cast<double>(id)}}, id), "rounded floating-point ids are refused");
    check(!JournalMatchesId(json{{"id", -1}}, UINT64_MAX), "negative ids do not wrap to an unsigned match");
    check(JournalMatchesId(json{{"id", UINT64_MAX}}, UINT64_MAX), "unsigned ids retain their full range");
    check(!JournalMatchesId(json{{"id", 0}}, 0), "zero is not a requested battle");
    check(!JournalMatchesId(json{{"id", true}}, 1), "booleans are not ids");
    check(!JournalMatchesId(json{{"id", nullptr}}, id), "null ids are refused");
    check(!JournalMatchesId(json::object(), id), "missing ids are refused");
    check(!JournalMatchesId(json(), id), "null journals are refused");
    check(!JournalMatchesId(json::array(), id), "array journals are refused");
    std::cout << "Journal response id tests passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
