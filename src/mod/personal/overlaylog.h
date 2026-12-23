#pragma once
#include <mutex>
#include <string>
#include <vector>

struct NetworkRequest {
  std::string method;
  std::string url;
  int         status = 0;
  std::string time;        // e.g. "12:34:56.789"
  int         latency = 0; // ms
  std::string requestBody;
  std::string responseBody;
};

extern std::vector<NetworkRequest> g_NetworkHistory;
extern std::mutex g_NetworkHistoryMutex;

// Minimal + full overloads
void AddNetworkRequest(const std::string& url, const std::string& method, int status, int latency_ms,
                       const std::string& requestBody, const std::string& responseBody);

void AddNetworkRequest(const std::string& url, const std::string& method, int status,
                       double dur_ms); // convenience
