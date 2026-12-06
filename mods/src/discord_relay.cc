// discord_relay.cpp
#include "discord_relay.h"
#include "config.h"
#include <nlohmann/json.hpp>
#include <curl/curl.h>
#include <spdlog/spdlog.h>

// Very minimal webhook sender; replace with your existing HTTP client if available
namespace DiscordRelay
{
static std::string Webhook()
{
  return Config::Get().discordWebhook;
} // read from cfg

void Send(const std::string& msg)
{
  const auto url = Webhook();
  if (url.empty())
    return;

  CURL* curl = curl_easy_init();
  if (!curl)
    return;

  const std::string payload = nlohmann::json{{"content", msg}}.dump();

  struct curl_slist* headers = nullptr;
  headers                    = curl_slist_append(headers, "Content-Type: application/json");

  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);

  auto res = curl_easy_perform(curl);
  if (res != CURLE_OK) {
    spdlog::debug("Discord webhook error: {}", curl_easy_strerror(res));
  }

  curl_slist_free_all(headers);
  curl_easy_cleanup(curl);
}
} // namespace DiscordRelay
