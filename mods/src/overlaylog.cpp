#include "overlaylog.h"

#include <chrono>
#include <iomanip>
#include <sstream>
#include <utility>

std::vector<NetworkRequest> g_NetworkHistory;
std::mutex                  g_NetworkHistoryMutex;

static std::string NowTimeString()
{
  auto    now = std::chrono::system_clock::now();
  auto    t   = std::chrono::system_clock::to_time_t(now);
  std::tm tm{};
#if _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  std::ostringstream oss;
  oss << std::put_time(&tm, "%H:%M:%S");
  return oss.str();
}

void AddNetworkRequest(const std::string& url, const std::string& method, int status, int latency_ms,
                       const std::string& requestBody, const std::string& responseBody)
{
  NetworkRequest req;
  req.time         = NowTimeString();
  req.url          = url;
  req.method       = method;
  req.status       = status;
  req.latency      = latency_ms;
  req.requestBody  = requestBody;
  req.responseBody = responseBody;

  std::lock_guard<std::mutex> lock(g_NetworkHistoryMutex);
  g_NetworkHistory.push_back(std::move(req));
  if (g_NetworkHistory.size() > 50) {
    g_NetworkHistory.erase(g_NetworkHistory.begin());
  }
}

void AddNetworkRequest(const std::string& url, const std::string& method, int status, double dur_ms)
{
  AddNetworkRequest(url, method, status, static_cast<int>(dur_ms), {}, {});
}
