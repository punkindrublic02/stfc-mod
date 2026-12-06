#include "config.h"
#include "discord_relay.h"
#include <chrono>
#include <ctime>
#include <il2cpp/il2cpp-functions.h>
#include <il2cpp/il2cpp_helper.h>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <spud/detour.h>
#include <string>


static void* Resolve(const char* assembly, const char* ns, const char* klass, const char* method, int argc)
{
  auto helper = il2cpp_get_class_helper(assembly, ns, klass);
  if (!helper.isValidHelper()) {
    spdlog::warn("[Auto] Missing class {}.{}", ns, klass);
    return nullptr;
  }

  auto ptr = helper.GetMethod(method, argc);
  if (!ptr) {
    spdlog::warn("[Auto] Missing method {}.{}({})", klass, method, argc);
  }
  return ptr;
}

static std::string UtcTimestamp()
{
  auto        now = std::chrono::system_clock::now();
  std::time_t t   = std::chrono::system_clock::to_time_t(now);
  char        buf[64];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S UTC", std::gmtime(&t));
  return buf;
}

// Hooks
static bool RecallFleet_Hook(bool (*original)(void*), void* fleet)
{
  auto& cfg = Config::Get();

  if (!cfg.installFleetAutomation) {
    return original ? original(fleet) : false;
  }

  spdlog::info("[Auto] RecallFleet invoked");

  nlohmann::json payload = {
      {"type", "event"}, {"player", "Automation"}, {"event", "FleetRecall"}, {"timestamp", UtcTimestamp()}};

  DiscordRelay::Send(payload.dump());

  return original ? original(fleet) : false;
}

static void DailyClick_Hook(void (*original)())
{
  if (original)
    original();

  auto& cfg = Config::Get();
  if (!cfg.installDailyAutomation)
    return;

  spdlog::info("[Auto] Daily clicks automated");

  nlohmann::json payload = {
      {"type", "event"}, {"player", "Automation"}, {"event", "DailyClick"}, {"timestamp", UtcTimestamp()}};
  DiscordRelay::Send(payload.dump());
}

static bool StartMining_Hook(bool (*original)(void*), void* node)
{
  auto& cfg = Config::Get();
  if (!cfg.installMiningAutomation) {
    return original ? original(node) : true;
  }

  spdlog::debug("[Auto] Mining rotation engaged");

  nlohmann::json payload = {
      {"type", "event"}, {"player", "Automation"}, {"event", "MiningStart"}, {"timestamp", UtcTimestamp()}};
  DiscordRelay::Send(payload.dump());

  return original ? original(node) : true;
}



// Installers
void InstallFleetAutomationHooks()
{
  void* target = Resolve("Assembly-CSharp", "GameNamespace", "FleetManager", "RecallFleet", 1);
  if (!target) {
    spdlog::warn("RecallFleet not found");
    return;
  }
  SPUD_STATIC_DETOUR(target, RecallFleet_Hook);
  spdlog::info("Installed FleetAutomationHooks");
}

void InstallDailyAutomationHooks()
{
  void* target = Resolve("Assembly-CSharp", "GameNamespace", "DailyClickManager", "PerformDailyClicks", 0);
  if (!target) {
    spdlog::warn("PerformDailyClicks not found");
    return;
  }
  SPUD_STATIC_DETOUR(target, DailyClick_Hook);
  spdlog::info("Installed DailyAutomationHooks");
}

void InstallMiningAutomationHooks()
{
  void* target = Resolve("Assembly-CSharp", "GameNamespace", "MiningManager", "StartMining", 1);
  if (!target) {
    spdlog::warn("StartMining not found");
    return;
  }
  SPUD_STATIC_DETOUR(target, StartMining_Hook);
  spdlog::info("Installed MiningAutomationHooks");
}
