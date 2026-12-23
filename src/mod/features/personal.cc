// [desktop], [python], [private_chat]: personal browser companion, outbound local bridge, PM approvals and ship buffs.
#include "game/personal.h"
#include "config.h"
#include "features/features.h"
#include "file.h"
#include "game/viewers.h"
#include "personal/private_chat_filter.h"
#include "personal/stronghold_readiness.h"
#include "personal/transport.h"
#include "personal/overlaylog.h"
#include "sync/sync.h"
#include "text.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <il2cpp/hook.h>
#include <mutex>
#include <optional>
#include <spdlog/spdlog.h>

namespace
{
std::mutex                      personal_service_mutex;
il2cpp::GcHandle                personal_chat_service;
std::optional<Config::Personal> personal_settings;
std::atomic_bool                personal_filter_enabled = false;

void PersonalNetwork(std::string_view url, int status, double elapsed)
{
  std::string safe(url.substr(0, url.find_first_of("?#")));
  const auto scheme = safe.find("://");
  const auto at = safe.find('@', scheme == std::string::npos ? 0 : scheme + 3);
  if (at != std::string::npos && scheme != std::string::npos) safe.erase(scheme + 3, at - scheme - 2);
  AddNetworkRequest(safe, "POST", status, elapsed);
}

void PersonalRecords(data_sync::Stream stream, const data_sync::RecordSet& records, uint64_t generation)
{
  const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  if (stream == data_sync::Stream::kBuffs) {
    std::vector<StrongholdBuff> buffs;
    for (const auto& [key, row] : records) {
      const auto& expiry = row.at("expiry_time");
      const auto expires = expiry.is_number_integer() ? expiry.get<int64_t>()
          : expiry.is_string() ? ParseUtcTimestamp(expiry.get<std::string>()).value_or(0) : 0;
      buffs.push_back({row.at("bid").get<int64_t>(), expires, 0});
    }
    ObserveLocalStrongholdBuffs(buffs, now);
  }
  if (stream == data_sync::Stream::kResearch)
    for (const auto& [key, row] : records)
      if (row.value("rid", int64_t{}) == 3295558333LL) ObserveLocalStrongholdArtifact(row.value("level", 0), now);
  const char* type = "sync_record";
  using Stream     = data_sync::Stream;
  switch (stream) {
    case Stream::kQuickScans:
      type = "quick_scan_results";
      break;
    case Stream::kBattles:
      type = "battlelog";
      break;
    case Stream::kBuffs:
      type = "buff";
      break;
    case Stream::kResearch:
      type = "research";
      break;
    case Stream::kOfficers:
      type = "officer";
      break;
    case Stream::kEvents:
      type = "event";
      break;
    case Stream::kTerritories:
      type = "territory";
      break;
    case Stream::kFleets:
      type = "fleet";
      break;
    default:
      break;
  }
  for (const auto& [key, record] : records)
    PublishPersonalEvent({{"type", type}, {"source", "stfc-community-patch"}, {"payload", record}}, generation);
}

void RefreshPersonalRoster(PersonalChatService* service)
{
  auto*      profile = service->LocalProfile();
  const auto id      = il2cpp::ToUtf8(service->LocalId());
  if (!profile || id.empty())
    return;
  auto*      details  = reinterpret_cast<PersonalProfile*>(profile);
  const auto alliance = details->AllianceId();
  SetPrivateChatIdentity(id, alliance);
  SetStrongholdIdentity(id, alliance);
  SetStrongholdProfile(id, il2cpp::ToUtf8(details->Name()), alliance);
  auto*                    alliances = service->Alliances();
  PersonalAllianceProfile* own       = nullptr;
  if (!alliances || !alliances->LocalProfile(own) || !own || own->Id() != alliance)
    return;
  auto* members = own->Members();
  if (!members || members->Count() <= 0)
    return;
  auto* keys       = members->Keys();
  auto  enumerator = il2cpp::GcHandle::Strong(keys ? keys->GetEnumerator() : nullptr);
  if (!enumerator)
    return;
  std::vector<std::string> ids;
  while (enumerator.Get<il2cpp::Enumerator>()->MoveNext()) {
    auto*      value  = reinterpret_cast<Il2CppString*>(enumerator.Get<il2cpp::Enumerator>()->Current());
    const auto member = il2cpp::ToUtf8(value);
    if (!member.empty())
      ids.push_back(member);
  }
  if (ids.size() == static_cast<size_t>(members->Count())) {
    SetPrivateChatRoster(alliance, ids);
    SetStrongholdRoster(alliance, ids);
  }
}

void PersonalMessage_Hook(auto original, PersonalChatService* _this, PersonalMessage* message)
{
  {
    std::lock_guard lock(personal_service_mutex);
    personal_chat_service = il2cpp::GcHandle::Weak(_this);
  }
  if (message && personal_filter_enabled.load()) {
    const auto private_message = message->Private(), admin = message->Admin();
    // Unknown metadata fails open rather than hiding administrative or non-private chat.
    if (private_message && admin && private_message.value
        && FilterPrivateChatMessage(true, admin.value, il2cpp::ToUtf8(message->Sender()),
                                    il2cpp::ToUtf8(message->SenderName()), il2cpp::ToUtf8(message->MessageId()),
                                    il2cpp::ToUtf8(message->Text())))
      return;
  }
  original(_this, message);
}

void PersonalFrame()
{
  static Throttle throttle(std::chrono::seconds(2));
  if (!throttle.Due())
    return;
  const auto settings = Config::Get().personal;
  if (Config::Get().patches.overlayhooks) RefreshPersonalOverlayData();
  if (!personal_settings || *personal_settings != settings) {
    ConfigurePrivateChatFilter(settings.enabled, settings.allow_alliance, settings.auto_block,
                               settings.approved_player_ids, File::Config() + ".private-chat.json");
    personal_settings = settings;
  }
  personal_filter_enabled.store(true);
  auto* manager = UserProfileManager::Existing();
  auto* own     = manager ? manager->GetLocalUserProfile() : nullptr;
  if (own) {
    auto*      details = reinterpret_cast<PersonalProfile*>(own);
    const auto id      = il2cpp::ToUtf8(own->UserId());
    SetPrivateChatIdentity(id, details->AllianceId());
    SetStrongholdIdentity(id, details->AllianceId());
    SetStrongholdProfile(id, il2cpp::ToUtf8(details->Name()), details->AllianceId());
  }
  il2cpp::GcHandle service;
  {
    std::lock_guard lock(personal_service_mutex);
    service = il2cpp::GcHandle::Strong(personal_chat_service.Get());
  }
  if (service)
    RefreshPersonalRoster(service.Get<PersonalChatService>());
  const auto pm = GetPrivateChatStatus();
  ConfigurePersonalTransport(settings.desktop_enabled, settings.python_bridge, data_sync::SessionGeneration());
  data_sync::SetRecordObserver(PersonalRecords);
  data_sync::SetNetworkObserver(Config::Get().patches.overlayhooks ? PersonalNetwork : nullptr);
  nlohmann::json players = nlohmann::json::array(), review = nlohmann::json::array();
  for (const auto& row : GetStrongholdPlayers()) {
    nlohmann::json buffs = nlohmann::json::array();
    for (const auto& buff : row.buffs)
      buffs.push_back({{"id", std::to_string(buff.id)}, {"expiry", buff.expiry}, {"percent", buff.percent}});
    players.push_back({{"id", row.id},
                       {"name", row.name},
                       {"self", row.self},
                       {"source", row.source},
                       {"observed_at", row.observed_at},
                       {"buffs_known", row.buffs_known},
                       {"artifact_level", row.artifact_level},
                       {"artifact_at", row.artifact_at},
                       {"buffs", std::move(buffs)}});
  }
  for (size_t i = pm.filtered.size() > 50 ? pm.filtered.size() - 50 : 0; i < pm.filtered.size(); ++i) {
    const auto& entry = pm.filtered[i];
    review.push_back({{"sender_id", entry.sender_id}, {"sender_name", entry.sender_name}, {"text", entry.text}});
  }
  PublishPersonalSnapshot({{"version", 1},
                           {"players", std::move(players)},
                           {"pm",
                            {{"enabled", pm.enabled},
                             {"allow_alliance", pm.allow_alliance},
                             {"auto_block", pm.auto_block},
                             {"roster_ready", pm.roster_ready},
                             {"dispatch_hook", pm.dispatch_hook},
                             {"block_available", pm.block_available},
                             {"account_id", pm.account_id},
                             {"member_count", pm.member_count},
                             {"approved", pm.approved},
                             {"review", std::move(review)},
                             {"last_action", pm.last_action}}}});
  for (const auto& command : TakePersonalCommands()) {
    try {
      const auto action = command.value("action", std::string{}), id = command.value("player_id", std::string{});
      if (action == "approve")
        ApprovePrivateChatSender(id);
      else if (action == "remove")
        RemovePrivateChatApproval(id);
      else if (action == "clear")
        ClearFilteredPrivateChat();
      else if (action == "options")
        SetPrivateChatOptions(command.value("enabled", pm.enabled), command.value("allow_alliance", pm.allow_alliance),
                              command.value("auto_block", pm.auto_block));
    } catch (const nlohmann::json::exception&) {
    }
  }
  const auto block        = TakePrivateChatBlock();
  auto*      chat_manager = block.empty() ? nullptr : ChatManager::Existing();
  if (chat_manager) {
    const auto result = chat_manager->TryCall<"MuteUser", void(Il2CppString*)>(il2cpp::NewString(block));
    SetPrivateChatActionStatus(result ? "Block requested through game" : "Game block unavailable");
    SetPrivateChatHookStatus(true, static_cast<bool>(result));
  }
}

void ResetPersonal()
{
  personal_filter_enabled.store(false);
  std::lock_guard lock(personal_service_mutex);
  personal_chat_service.Reset();
  personal_settings.reset();
  ResetPrivateChatSession();
  ResetPersonalOverlayData();
  SetStrongholdIdentity("", 0);
  ConfigurePersonalTransport(false, false, 0);
  data_sync::SetRecordObserver(nullptr);
  data_sync::SetNetworkObserver(nullptr);
}

bool InstallPersonal()
{
  il2cpp::HookSet hooks("PersonalPrivateChat");
  IL2CPP_STAGE(hooks, PersonalChatService::Class::Method<void(PersonalMessage*)>("ParseAndSendMessageToListeners"),
               PersonalMessage_Hook);
  const bool ready = hooks.Commit();
  SetPrivateChatHookStatus(ready, false);
  return ready;
}

void PersonalShip_Hook(auto original, PreScanTargetWidget* _this, il2cpp::Object* fleet)
{
  original(_this, fleet);
  CapturePersonalOverlayTarget(_this);
  const auto& settings = Config::Get().personal;
  if (!settings.desktop_enabled)
    return;
  auto* target   = _this->battleTargetData();
  auto* deployed = target ? target->TargetFleetDeployedData() : nullptr;
  if (!deployed)
    return;
  auto*      ship = reinterpret_cast<PersonalFleet*>(deployed);
  const auto uid  = il2cpp::ToUtf8(ship->UserId());
  const auto rows = GetStrongholdPlayers();
  if (std::none_of(rows.begin(), rows.end(), [&](const auto& row) { return row.id == uid; }))
    return;
  auto* user = ship->User();
  SetStrongholdProfile(uid, user ? il2cpp::ToUtf8(user->Name()) : "", 0);
  auto* active = ship->Buffs();
  if (!active || active->Count() <= 0)
    return;
  std::vector<StrongholdBuff> buffs;
  for (int32_t i = 0; i < active->Count(); ++i) {
    auto* buff = reinterpret_cast<PersonalBuff*>((*active)[i]);
    if (!buff)
      continue;
    const auto id = buff->Id();
    if (!IsStrongholdAmplifier(id) && id != 3911748181)
      continue;
    const auto percent = buff->Value() * 100;
    if (!std::isfinite(percent))
      return;
    if (id == 3911748181) {
      const auto level = static_cast<int>(std::lround(percent));
      if (level >= 1 && level <= 12 && std::abs(percent - level) < 0.000001)
        buffs.push_back({id, 0, level, 0});
    } else {
      if (percent < 0 || percent > 4.000001)
        return;
      const auto expires = buff->ExpiresAt();
      buffs.push_back({id, expires.has_value ? expires.value.UnixSeconds().value_or(0) : 0, 0, std::min(4.0, percent)});
    }
  }
  ObserveStrongholdBuffs(uid, buffs, std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()),
                         "Selected ship");
}
bool InstallPersonalShip()
{
  il2cpp::HookSet hooks("PersonalShipObservation");
  IL2CPP_STAGE(hooks, PreScanTargetWidget::Class::Method<void(il2cpp::Object*)>("ShowWithFleet"), PersonalShip_Hook);
  return hooks.Commit();
}
} // namespace

const Feature kPersonalCompanion{"PersonalCompanion", &Config::Patches::personalhooks, nullptr, PersonalFrame,
                                 ResetPersonal};
const Feature kPersonalPrivateChat{"PersonalPrivateChat", &Config::Patches::personalhooks, InstallPersonal};
const Feature kPersonalShipObservation{"PersonalShipObservation", &Config::Patches::personalhooks, InstallPersonalShip};
