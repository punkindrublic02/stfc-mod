#pragma once
#include <string>

struct DbEvent {
  int64_t     ts_unix = 0;
  std::string type;
  std::string dedupe_key;   // optional
  std::string payload_json; // required
};

namespace DbWriter
{
void init(const std::string& sqlite_path);
void shutdown();
void enqueue(DbEvent&& ev);
} // namespace DbWriter
