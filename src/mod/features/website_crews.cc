// [control].website_crews and website_sync_target: account-scoped website crews, consumed only by native Save.

#include "config.h"
#include "features/features.h"
#include "features/website_crew_logic.h"
#include "game/fleet.h"
#include "game/officers.h"
#include "game/server.h"
#include "sync/http.h"
#include "sync/sync.h"

#include <cpr/cpr.h>
#include <curl/curl.h>
#include <il2cpp/hook.h>
#include <spdlog/spdlog.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace
{
using WebsiteJson = nlohmann::json;
struct WebsiteConnection {
  std::string base, token, player, proxy;
  bool        operator==(const WebsiteConnection&) const = default;
};
using SaveClock = std::chrono::steady_clock;
struct SaveCheck {
  website_crew::Request request;
  int64_t               slot;
  SaveClock::time_point started;
  uint64_t              session_generation;
};

static std::optional<bool> SavedCrewMatches(OfficerManager* manager, int64_t slot, const website_crew::Request& request)
{
  if (!manager || !unity::Alive(manager) || slot <= 0)
    return {};
  for (auto* entry : il2cpp::Items(manager->PresetSlots())) {
    if (!entry || entry->Id() != slot)
      continue;
    auto* preset = entry->OfficerPresetSlotParams();
    if (!preset)
      return {};
    auto* list = preset->OfficerIds();
    auto* name = preset->Name();
    if (!list || !name)
      return {};
    std::vector<int64_t> ids;
    for (auto id : il2cpp::Items(list))
      ids.push_back(id);
    if (ids.empty())
      return {};
    return website_crew::MatchesPreset(request, il2cpp::ToUtf8(name), ids);
  }
  return {};
}

struct WebsiteCrewState {
  std::mutex                           mutex;
  std::condition_variable              wake;
  std::optional<WebsiteConnection>     connection;
  std::optional<website_crew::Request> pending;
  std::deque<WebsiteJson>              reports;
  std::optional<SaveCheck>             check;
  uint64_t                             generation = 0;
};
// Process lifetime, like the sync workers. Reload only invalidates session state; it never joins a network thread.
WebsiteCrewState& WebsiteState()
{
  static auto* state = new WebsiteCrewState;
  return *state;
}
int64_t WebsiteNow()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
      .count();
}
std::string WebsitePlayer()
{
  auto* manager = UserProfileManager::Instance();
  auto* profile = manager ? manager->GetLocalUserProfile() : nullptr;
  return profile ? il2cpp::ToUtf8(profile->UserId()) : std::string{};
}

std::optional<std::string> WebsiteBase(const std::string& url)
{
  std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> parsed(curl_url(), curl_url_cleanup);
  if (!parsed || curl_url_set(parsed.get(), CURLUPART_URL, url.c_str(), 0) != CURLUE_OK)
    return {};
  const auto part = [&](CURLUPart key) {
    char*       raw = nullptr;
    std::string result;
    if (curl_url_get(parsed.get(), key, &raw, 0) == CURLUE_OK)
      result = raw;
    curl_free(raw);
    return result;
  };
  const auto scheme = part(CURLUPART_SCHEME), host = part(CURLUPART_HOST), path = part(CURLUPART_PATH);
  const bool local = host == "127.0.0.1" || host == "localhost" || host == "[::1]";
  if (host.empty() || (scheme != "https" && !(scheme == "http" && local)) || path != "/submit"
      || !part(CURLUPART_USER).empty() || !part(CURLUPART_PASSWORD).empty() || !part(CURLUPART_QUERY).empty()
      || !part(CURLUPART_FRAGMENT).empty())
    return {};
  curl_url_set(parsed.get(), CURLUPART_PATH, "/", 0);
  auto base = part(CURLUPART_URL);
  if (base.ends_with('/'))
    base.pop_back();
  return base;
}

void ResetWebsiteCrews()
{
  auto&           state = WebsiteState();
  std::lock_guard lock(state.mutex);
  ++state.generation;
  state.connection.reset();
  state.pending.reset();
  state.reports.clear();
  state.check.reset();
  state.wake.notify_all();
}

void WebsiteWorker()
{
  auto&       state = WebsiteState();
  std::string last_status;
  int64_t     last_status_at = 0;
  const auto  status         = [&](const std::string& message, bool warning = false) {
    const auto now = WebsiteNow();
    if (message == last_status && now - last_status_at < 60000)
      return;
    last_status    = message;
    last_status_at = now;
    if (warning)
      spdlog::warn("[WebsiteCrews] {}", message);
    else
      spdlog::info("[WebsiteCrews] {}", message);
  };
  for (;;) {
    std::unique_lock lock(state.mutex);
    state.wake.wait_for(lock, std::chrono::seconds(3));
    if (!state.connection)
      continue;
    const auto connection = *state.connection;
    const auto generation = state.generation;
    const bool reporting  = !state.reports.empty();
    if (!reporting && (state.pending || state.check))
      continue;
    const auto body = reporting ? state.reports.front() : WebsiteJson{{"player_id", connection.player}};
    lock.unlock();
    try {
      SyncTargetConfig target;
      target.token = connection.token;
      target.proxy = connection.proxy;
      target.url   = connection.base + (reporting ? "/mod/crew-requests/status" : "/mod/crew-requests/claim");
      auto http    = data_sync::NewTargetSession(target);
      http->SetRedirect(cpr::Redirect{0, false});
      http->SetBody(cpr::Body{body.dump()});
      const auto response = http->Post();
      lock.lock();
      if (generation != state.generation || !state.connection || *state.connection != connection)
        continue;
      if (response.status_code < 200 || response.status_code >= 300) {
        status(std::format(
                   "{} failed: HTTP {}, transport error {}. Check API availability and configured upload target/token",
                   reporting ? "Status report" : "Crew claim", response.status_code,
                   static_cast<int>(response.error.code)),
               true);
      }
      if (reporting) {
        if (response.status_code == 400 && body.value("status", std::string{}) == "unconfirmed") {
          status("API does not accept the unconfirmed status yet; update the website API. Save remains unverified",
                 true);
          state.reports.pop_front();
          continue;
        }
        if ((response.status_code >= 200 && response.status_code < 300) || response.status_code == 409)
          state.reports.pop_front();
        continue;
      }
      if (response.status_code != 200)
        continue;
      if (response.text.size() > 16384) {
        status("Crew claim response exceeded size limit; ignored", true);
        continue;
      }
      const auto json = WebsiteJson::parse(response.text, nullptr, false);
      if (!json.is_object() || !json.contains("request")) {
        status("Crew claim response was not the expected JSON; check the configured API endpoint", true);
        continue;
      }
      if (json["request"].is_null()) {
        status("Connected; no queued crew for this personal token and player");
        continue;
      }
      auto request = website_crew::Parse(json["request"], connection.player, WebsiteNow());
      if (!request) {
        status("Crew request rejected: expired, wrong player, or invalid officer layout", true);
        continue;
      }
      state.pending = std::move(request);
      spdlog::info("[WebsiteCrews] Received {} officers; awaiting native Slot 1 Save", state.pending->officers.size());
    } catch (const std::exception&) {
      // Retry transport/status only. Delivered crews are never automatically submitted to the game or replayed.
      status("Crew request processing failed; waiting for next poll", true);
    }
  }
}

void WebsiteCrewFrame()
{
  static Throttle throttle(std::chrono::seconds(1));
  if (!throttle.Due())
    return;
  const auto&        control = Config::Get().control;
  static std::string last_configuration;
  const auto         configuration = [&](const std::string& message) {
    if (last_configuration != message) {
      last_configuration = message;
      spdlog::info("[WebsiteCrews] {}", message);
    }
  };
  if (!control.website_crews) {
    configuration("Disabled: set website_crews = true in the existing [control] table");
    ResetWebsiteCrews();
    return;
  }
  const auto sync   = Config::Sync::Get();
  const auto target = sync->targets.find(control.website_sync_target);
  if (target == sync->targets.end() || target->second.token.empty() || !target->second.verify_ssl) {
    configuration("Configured target is missing, has no token, or disables TLS verification");
    ResetWebsiteCrews();
    return;
  }
  const auto base   = WebsiteBase(target->second.url);
  const auto player = WebsitePlayer();
  if (!base || player.empty()) {
    configuration(!base ? "Target must use a supported /submit URL" : "Waiting for local game player identity");
    ResetWebsiteCrews();
    return;
  }
  WebsiteConnection connection{*base, target->second.token, player, target->second.proxy};
  configuration(std::format("Polling {} for the current player via target '{}'", *base, control.website_sync_target));
  auto&            state = WebsiteState();
  std::unique_lock lock(state.mutex);
  if (!state.connection || *state.connection != connection) {
    ++state.generation;
    state.pending.reset();
    state.reports.clear();
    state.check.reset();
    state.connection = std::move(connection);
    state.wake.notify_all();
  }
  if (state.pending && state.pending->expires <= WebsiteNow()) {
    spdlog::warn("[WebsiteCrews] Pending crew expired without a matching preset Save");
    state.pending.reset();
  }
  if (!state.check)
    return;
  const auto check      = *state.check;
  const auto generation = state.generation;
  lock.unlock();
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(SaveClock::now() - check.started).count();
  lock.lock();
  if (generation != state.generation || !state.check || state.check->started != check.started)
    return;
  if (elapsed >= 30000) {
    spdlog::warn("[WebsiteCrews] Slot 1 save unconfirmed after {} ms", elapsed);
    state.reports.push_back(
        {{"request_id", check.request.id},
         {"player_id", check.request.player},
         {"status", "unconfirmed"},
         {"reason", "No matching server preset-slot readback within 30 seconds; save was not retried"}});
  } else {
    return;
  }
  state.check.reset();
  state.wake.notify_all();
}

void OfficerManager_SaveOfficerPreset_WebsiteHook(auto original, OfficerManager* _this, Il2CppString* name,
                                                  int32_t order, int64_t slot, il2cpp::List<int64_t>* officers,
                                                  il2cpp::Object* callbacks)
{
  spdlog::info("[WebsiteCrews] Native officer preset Save: order={}, slot={}", order, slot);
  std::optional<website_crew::Request> request;
  const char*                          unchanged          = "Website crew transfer is disabled";
  uint64_t                             request_generation = 0;
  auto&                                state              = WebsiteState();
  if (Config::Get().control.website_crews && !website_crew::IsPresetOneSave(order))
    unchanged = "This is not Preset 1 (native order 0); pending crew was not consumed";
  if (website_crew::IsPresetOneSave(order) && Config::Get().control.website_crews) {
    const auto player = WebsitePlayer();
    const auto sync   = Config::Sync::Get();
    const auto target = sync->targets.find(Config::Get().control.website_sync_target);
    const auto base   = target != sync->targets.end() ? WebsiteBase(target->second.url) : std::optional<std::string>{};
    std::lock_guard lock(state.mutex);
    // A second manual save supersedes any outstanding observation of this slot.
    if (state.check) {
      state.reports.push_back({{"request_id", state.check->request.id},
                               {"player_id", state.check->request.player},
                               {"status", "unconfirmed"},
                               {"reason", "Another manual Save superseded this pending readback"}});
      state.wake.notify_all();
    }
    state.check.reset();
    unchanged = !state.pending ? "No pending website crew; send a new transfer before saving Preset 1"
                : state.pending->expires <= WebsiteNow()
                    ? "Pending website crew expired; send a new transfer"
                    : "Configured session or player no longer matches the pending crew";
    if (base && state.connection && state.connection->base == *base && state.connection->player == player
        && target->second.verify_ssl && state.connection->token == target->second.token
        && state.connection->proxy == target->second.proxy && state.pending && state.pending->player == player
        && state.pending->expires > WebsiteNow()) {
      request            = std::move(state.pending);
      request_generation = state.generation;
      state.pending.reset();
    }
  }
  if (!request) {
    spdlog::info("[WebsiteCrews] Native preset Save unchanged: {}", unchanged);
    TraceCrewPresetNativeSave(name, order, slot, officers);
    original(_this, name, order, slot, officers, callbacks);
    return;
  }
  // Clone rather than alter the UI's live list. This hook only runs after the user's native Save action.
  spdlog::info("[WebsiteCrews] Native Save supplied {} officer entries; imported crew contains {}",
               officers ? officers->Count() : 0, request->officers.size());
  auto*      replacement = officers ? officers->GetRange(0, 0) : nullptr;
  const bool unlocked    = replacement && (request->officers.size() <= 3 || _this->AreBelowDeckPresetSlotsUnlocked());
  bool       valid       = unlocked;
  if (valid) {
    for (const auto id : request->officers)
      replacement->Add(id);
    valid = replacement->Count() == static_cast<int32_t>(request->officers.size());
    for (int32_t i = 0; valid && i < replacement->Count(); ++i)
      valid = (*replacement)[i] == request->officers[static_cast<size_t>(i)];
  }
  const auto  before  = valid ? SavedCrewMatches(_this, slot, *request) : std::optional<bool>{};
  const auto  started = SaveClock::now();
  const auto& ids     = request->officers;
  std::string below;
  for (size_t i = 3; i < ids.size(); ++i)
    below += (i == 3 ? "" : ",") + std::to_string(ids[i]);
  spdlog::info("[WebsiteCrews] Slot 1 captain={} bridge=[{},{}] below=[{}] validated={}", ids[0], ids[1], ids[2], below,
               valid);
  if (valid) {
    spdlog::info("[WebsiteCrews] Replacing Preset 1 save data: 3 bridge officers and {} below-deck officers",
                 request->officers.size() - 3);
    TraceCrewPresetNativeSave(il2cpp::NewString(request->name), order, slot, replacement);
    {
      std::lock_guard lock(state.mutex);
      if (state.generation == request_generation) {
        state.check = SaveCheck{*request, slot, started, data_sync::SessionGeneration()};
        state.reports.push_back({{"request_id", request->id},
                                 {"player_id", request->player},
                                 {"status", "submitted"},
                                 {"reason", "Native save initiated; awaiting exact server preset-slot readback"}});
      }
    }
    original(_this, il2cpp::NewString(request->name), order, slot, replacement, callbacks);
  } else {
    TraceCrewPresetNativeSave(name, order, slot, officers);
    original(_this, name, order, slot, officers, callbacks);
  }
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(SaveClock::now() - started).count();
  if (valid)
    spdlog::info("[WebsiteCrews] Native save returned in {} ms; {}", elapsed,
                 !before   ? "prior preset unreadable; unconfirmed"
                 : *before ? "preset already matched; unconfirmed"
                           : "watching Slot 1 for a matching save");
  {
    std::lock_guard lock(state.mutex);
    if (state.generation != request_generation)
      return;
    if (!valid)
      state.reports.push_back({{"request_id", request->id},
                               {"player_id", request->player},
                               {"status", valid ? "submitted" : "rejected"},
                               {"reason", valid ? "Native preset save submitted; server confirmation is not yet known"
                                                : "Website crew not applied; native Save left unchanged (list "
                                                  "unavailable or below-deck presets locked)"}});
  }
  state.wake.notify_all();
  if (!valid) {
    const char* reason = !replacement ? "officer list unavailable"
                         : !unlocked  ? "below-deck preset slots locked"
                                      : "officer list validation failed";
    spdlog::warn("[WebsiteCrews] Website crew rejected: {}; native Save left unchanged", reason);
  }
}

bool InstallWebsiteCrews()
{
  il2cpp::HookSet hooks("WebsiteCrews");
  IL2CPP_STAGE(
      hooks,
      OfficerManager::Class::Method<void(Il2CppString*, int32_t, int64_t, il2cpp::List<int64_t>*, il2cpp::Object*)>(
          "SaveOfficerPreset"),
      OfficerManager_SaveOfficerPreset_WebsiteHook);
  if (!hooks.Commit())
    return false;
  spdlog::info("[WebsiteCrews] Website Preset 1 maps to native order 0; imported crew requires Save then Apply");
  std::thread(WebsiteWorker).detach();
  return true;
}
} // namespace

bool WebsiteCrewSavePending()
{
  auto&           state = WebsiteState();
  std::lock_guard lock(state.mutex);
  return state.check.has_value();
}
std::optional<std::string> WebsiteApiBase(const std::string& url)
{ return WebsiteBase(url); }
void ObserveWebsiteCrewGameError(const std::string& request_body, int32_t code, const std::string& type)
{
  const auto      body  = WebsiteJson::parse(request_body, nullptr, false);
  auto&           state = WebsiteState();
  std::lock_guard lock(state.mutex);
  if (!state.check)
    return;
  if (!website_crew::MatchesNativeSave(state.check->request, state.check->slot, body))
    return;
  const auto reason = std::format("Game rejected preset save: code {} ({})", code, type);
  spdlog::warn("[WebsiteCrews] {}", reason);
  state.reports.push_back({{"request_id", state.check->request.id},
                           {"player_id", state.check->request.player},
                           {"status", "rejected"},
                           {"reason", reason}});
  state.check.reset();
  state.wake.notify_all();
}
void ObserveWebsiteCrewSavedSlot(const std::string& encoded, uint64_t generation)
{
  const auto      record = WebsiteJson::parse(encoded, nullptr, false);
  auto&           state  = WebsiteState();
  std::lock_guard lock(state.mutex);
  if (generation != data_sync::SessionGeneration() || !state.check || generation != state.check->session_generation
      || !state.connection || state.connection->player != state.check->request.player)
    return;
  const auto elapsed =
      std::chrono::duration_cast<std::chrono::milliseconds>(SaveClock::now() - state.check->started).count();
  if (elapsed < 0 || elapsed >= 30000
      || !website_crew::MatchesServerSlot(state.check->request, state.check->slot, record))
    return;
  spdlog::info("[WebsiteCrews] Server preset Slot 1 readback matched after {} ms; Apply is still required", elapsed);
  state.reports.push_back({{"request_id", state.check->request.id},
                           {"player_id", state.check->request.player},
                           {"status", "confirmed"},
                           {"elapsed_ms", elapsed}});
  state.check.reset();
  state.wake.notify_all();
}

const Feature kWebsiteCrews{"WebsiteCrews", &Config::Patches::websitecrewhooks, InstallWebsiteCrews, WebsiteCrewFrame,
                            ResetWebsiteCrews};
