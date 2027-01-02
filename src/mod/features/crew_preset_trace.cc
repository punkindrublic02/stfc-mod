// [control].crew_preset_trace: endpoint-scoped native preset request/response diagnostics; never sends requests.
#include "game/crew_preset_trace.h"
#include "config.h"
#include "features/crew_preset_trace_logic.h"
#include "features/features.h"
#include "file.h"
#include "sync/sync.h"

#include <curl/curl.h>
#include <il2cpp/hook.h>
#include <spdlog/spdlog.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace
{
using CrewTraceClock = std::chrono::steady_clock;
using CrewTraceJson  = nlohmann::json;
std::atomic_bool crew_trace_enabled{false};
struct CrewTracePending {
  il2cpp::GcHandle           request;
  uint64_t                   id;
  CrewTraceClock::time_point started;
  bool                       completed = false;
};
auto&                    crew_trace_mutex    = *new std::mutex;
auto&                    crew_trace_pending  = *new std::unordered_map<crew_trace_binding::Request*, CrewTracePending>;
uint64_t                 crew_trace_sequence = 0;
std::string              crew_trace_connection;
thread_local bool        crew_trace_native_reply = false;
thread_local std::string crew_trace_native_body;

CrewTraceJson CrewTraceBody(std::string_view data, uint64_t id, std::string_view direction = "response")
{
  auto result = crew_preset_trace::Body(data);
  if (result["encoding"] != "non-json")
    return result;
  // Opaque responses stay local, separate from the redacted console log. Never read or change stream Position.
  const auto    path = std::filesystem::path(File::Log()).parent_path()
                       / ("crew-preset-" + std::string(direction) + "-"
                          + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + "-"
                          + std::to_string(id) + ".bin");
  std::ofstream output(path, std::ios::binary | std::ios::out | std::ios::trunc);
  if (output) {
    output.write(data.data(), static_cast<std::streamsize>(data.size()));
    output.close();
    if (output)
      result["body_file"] = path.string();
  }
  return result;
}

std::string CrewTraceOrigin(const std::string& url)
{
  std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> parsed(curl_url(), curl_url_cleanup);
  if (!parsed || curl_url_set(parsed.get(), CURLUPART_URL, url.c_str(), 0) != CURLUE_OK)
    return "unavailable";
  const auto part = [&](CURLUPart which) {
    char*       raw = nullptr;
    std::string value;
    if (curl_url_get(parsed.get(), which, &raw, 0) == CURLUE_OK)
      value = raw;
    curl_free(raw);
    return value;
  };
  const auto scheme = part(CURLUPART_SCHEME), host = part(CURLUPART_HOST), port = part(CURLUPART_PORT);
  return host.empty() || (scheme != "https" && scheme != "http")
             ? "unavailable"
             : scheme + "://" + host + (port.empty() ? "" : ":" + port);
}
CrewTraceJson CrewTraceHeaders(crew_trace_binding::Headers* headers)
{
  auto  result = CrewTraceJson::object();
  auto* keys   = headers ? headers->Keys() : nullptr;
  auto  root   = il2cpp::GcHandle::Strong(keys ? keys->GetEnumerator() : nullptr);
  if (!root)
    return result;
  auto* enumerator = root.Get<il2cpp::Enumerator>();
  while (enumerator->MoveNext()) {
    auto*      key  = reinterpret_cast<Il2CppString*>(enumerator->Current());
    const auto name = il2cpp::ToUtf8(key);
    if (!name.empty())
      result[name] = crew_preset_trace::PublicHeader(name) ? il2cpp::ToUtf8(headers->Value(key)) : "[REDACTED]";
  }
  if (auto* disposable = enumerator->As<il2cpp::Disposable>())
    disposable->Dispose();
  return result;
}
bool CrewTraceMatchesRequest(crew_trace_binding::Request* request)
{
  if (!request)
    return false;
  for (auto* raw : {request->Path(), request->RawPath(), request->Url()}) {
    const auto text = il2cpp::ToUtf8(raw);
    if (crew_preset_trace::MatchesPath(text))
      return true;
    if (text.find("://") == std::string::npos)
      continue;
    std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> url(curl_url(), curl_url_cleanup);
    if (!url || curl_url_set(url.get(), CURLUPART_URL, text.c_str(), 0) != CURLUE_OK)
      continue;
    char*      path = nullptr;
    const bool match =
        curl_url_get(url.get(), CURLUPART_PATH, &path, 0) == CURLUE_OK && crew_preset_trace::MatchesPath(path);
    curl_free(path);
    if (match)
      return true;
  }
  return false;
}
void Client_ExecuteRequest_CrewTraceHook(auto original, crew_trace_binding::Client* _this,
                                         crew_trace_binding::Request* request, il2cpp::Object* callback)
{
  if (crew_trace_enabled.load() && CrewTraceMatchesRequest(request)) {
    auto* post = request->As<crew_trace_binding::Post>();
    auto  weak = il2cpp::GcHandle::Weak(request);
    if (post && weak) {
      uint64_t id;
      {
        std::lock_guard lock(crew_trace_mutex);
        id = ++crew_trace_sequence;
        crew_trace_pending.insert_or_assign(request, CrewTracePending{std::move(weak), id, CrewTraceClock::now()});
      }
      auto record = crew_preset_trace::Body(il2cpp::ToUtf8(post->Body()));
      if (record["encoding"] == "non-json") {
        auto raw_root = il2cpp::GcHandle::Strong(post->RawBody());
        if (auto* raw = raw_root.Get<il2cpp::Array<uint8_t>>()) {
          const auto data = il2cpp::Items(raw);
          record =
              CrewTraceBody(std::string_view(reinterpret_cast<const char*>(data.data()), data.size()), id, "request");
        }
      }
      record["trace_id"] = id;
      record["stage"]    = "native_request_queued";
      record["method"]   = "POST";
      record["origin"]   = CrewTraceOrigin(il2cpp::ToUtf8(request->RootUrl()));
      record["path"]     = "/officer_presets/assign_preset";
      record["headers"]  = CrewTraceHeaders(request->HeaderValues());
      spdlog::info("[CrewPresetTrace] {}", record.dump());
    }
  }
  original(_this, request, callback);
}
void CrewTraceResponse(crew_trace_binding::Response* response, const char* stage, bool allow_untracked,
                       crew_trace_binding::Job* job = nullptr)
{
  if (!crew_trace_enabled.load() || !response)
    return;
  auto* request = response ? response->OriginalRequest() : nullptr;
  if (allow_untracked && !CrewTraceMatchesRequest(request))
    return;
  uint64_t               id = 0;
  std::optional<int64_t> elapsed;
  {
    std::lock_guard lock(crew_trace_mutex);
    const auto      found = crew_trace_pending.find(request);
    if (found != crew_trace_pending.end() && found->second.request.Get() == request) {
      if (found->second.completed)
        return;
      id = found->second.id;
      elapsed =
          std::chrono::duration_cast<std::chrono::milliseconds>(CrewTraceClock::now() - found->second.started).count();
      found->second.completed = true;
    } else if (allow_untracked) {
      auto weak = il2cpp::GcHandle::Weak(request);
      if (!weak)
        return;
      id = ++crew_trace_sequence;
      crew_trace_pending.insert_or_assign(request, CrewTracePending{std::move(weak), id, CrewTraceClock::now(), true});
    }
  }
  if (id && crew_trace_enabled.load()) {
    auto record = CrewTraceJson{{"encoding", "unavailable"}, {"body", nullptr}};
    if (auto* cached = response->CachedBody())
      record = CrewTraceBody(il2cpp::ToUtf8(cached), id);
    else {
      auto* stream     = response->BodyStream();
      auto* memory     = stream ? stream->As<crew_trace_binding::MemoryStream>() : nullptr;
      auto  bytes_root = il2cpp::GcHandle::Strong(memory ? memory->CopyBytes() : nullptr);
      auto* bytes      = bytes_root.Get<il2cpp::Array<uint8_t>>();
      if (!bytes && job) {
        bytes_root = il2cpp::GcHandle::Strong(job->DownloadedBytes());
        bytes      = bytes_root.Get<il2cpp::Array<uint8_t>>();
      }
      if (bytes) {
        const auto data = il2cpp::Items(bytes);
        record          = CrewTraceBody(std::string_view(reinterpret_cast<const char*>(data.data()), data.size()), id);
      }
    }
    const auto status         = response->Status();
    record["trace_id"]        = id;
    record["stage"]           = stage;
    record["http_status"]     = status ? CrewTraceJson(status.value) : CrewTraceJson(nullptr);
    record["elapsed_ms"]      = elapsed ? CrewTraceJson(*elapsed) : CrewTraceJson(nullptr);
    record["origin"]          = CrewTraceOrigin(il2cpp::ToUtf8(request->RootUrl()));
    record["path"]            = "/officer_presets/assign_preset";
    record["request_headers"] = CrewTraceHeaders(request->HeaderValues());
    if (auto* post = request->As<crew_trace_binding::Post>()) {
      record["request_body_at_response"] = crew_preset_trace::Body(il2cpp::ToUtf8(post->Body()));
    }
    record["headers"] = CrewTraceHeaders(response->HeaderValues());
    record["note"]    = "HTTP result only; inspect game error/result fields for application success";
    spdlog::info("[CrewPresetTrace] {}", record.dump());
  }
}
void Client_ProcessBuilt_CrewTraceHook(auto original, crew_trace_binding::Client* _this, crew_trace_binding::Job* job)
{
  auto*      response     = crew_trace_enabled.load() && job ? job->Reply() : nullptr;
  auto*      request      = response ? response->OriginalRequest() : nullptr;
  auto       request_root = il2cpp::GcHandle::Strong(request);
  const bool preset       = CrewTraceMatchesRequest(request);
  if (preset)
    CrewTraceResponse(response, "http_response_built", false, job);
  struct ReplyScope {
    bool        previous = crew_trace_native_reply;
    std::string body     = std::move(crew_trace_native_body);
    ~ReplyScope()
    {
      crew_trace_native_reply = previous;
      crew_trace_native_body  = std::move(body);
    }
  } scope;
  crew_trace_native_reply = preset;
  if (preset)
    if (auto* post = request->As<crew_trace_binding::Post>())
      crew_trace_native_body = il2cpp::ToUtf8(post->Body());
  original(_this, job);
}
void CrewTraceReset()
{
  crew_trace_enabled.store(false);
  std::lock_guard lock(crew_trace_mutex);
  crew_trace_pending.clear();
  crew_trace_connection.clear();
}
void CrewTraceFrame()
{
  const bool enabled = Config::Get().control.crew_preset_trace;
  if (crew_trace_enabled.exchange(enabled) != enabled)
    spdlog::info("[CrewPresetTrace] {}",
                 enabled ? "Enabled for officer_presets/assign_preset only; manually save a preset to capture it"
                         : "Disabled");
  static Throttle throttle(std::chrono::seconds(1));
  if (!throttle.Due())
    return;
  if (enabled) {
    const auto session = data_sync::Session();
    const auto origin  = CrewTraceOrigin(session.server_url);
    if (origin != "unavailable") {
      CrewTraceJson connection = {{"stage", "sync_game_connection"},
                                  {"origin", origin},
                                  {"preset_path", "/officer_presets/assign_preset"},
                                  {"game_session_present", !session.session_id.empty()},
                                  {"headers_from_sync_transport",
                                   {{"X-AUTH-SESSION-ID", "[REDACTED]"},
                                    {"X-PRIME-VERSION", session.version},
                                    {"X-Instance-ID", std::format("{:03}", session.instance_id)},
                                    {"X-TRANSACTION-ID", "<generated UUID>"},
                                    {"Content-Type", "application/json"},
                                    {"Accept", "application/json"},
                                    {"X-PRIME-SYNC", "0"}}}};
      const auto    encoded    = connection.dump();
      if (encoded != crew_trace_connection) {
        crew_trace_connection = encoded;
        spdlog::info("[CrewPresetTrace] {}", encoded);
      }
    }
  }
  std::lock_guard lock(crew_trace_mutex);
  const auto      now = CrewTraceClock::now();
  std::erase_if(crew_trace_pending, [&](const auto& entry) {
    if (!enabled || !entry.second.request.Get())
      return true;
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - entry.second.started).count();
    if (elapsed < 30000)
      return false;
    if (entry.second.completed)
      return true;
    spdlog::warn("[CrewPresetTrace] trace_id={} no response observed after {} ms; outcome unknown", entry.second.id,
                 elapsed);
    return true;
  });
}
bool InstallCrewPresetTrace()
{
  il2cpp::HookSet hooks("CrewPresetTrace");
  IL2CPP_STAGE(
      hooks,
      crew_trace_binding::Client::Class::Method<void(crew_trace_binding::Request*, il2cpp::Object*)>("ExecuteRequest"),
      Client_ExecuteRequest_CrewTraceHook);
  IL2CPP_STAGE(hooks, crew_trace_binding::Client::Class::Method<void(crew_trace_binding::Job*)>("ProcessBuilt"),
               Client_ProcessBuilt_CrewTraceHook);
  return hooks.Commit();
}
} // namespace

void TraceCrewPresetSyncResponse(void* response)
{
  if (crew_trace_enabled.load())
    CrewTraceResponse(crew_trace_binding::RegistryResponse(response), "sync_registry_response", true);
}
void TraceCrewPresetParsedResponse(void* context, ServiceResponse* response)
{
  if (!crew_trace_enabled.load() || !response)
    return;
  auto* http = !crew_trace_native_reply && context ? crew_trace_binding::RegistryResponse(context) : nullptr;
  if (!crew_trace_native_reply && (!http || !CrewTraceMatchesRequest(http->OriginalRequest())))
    return;
  auto*               error  = response->Error();
  const auto          code   = error ? error->Code() : il2cpp::CallResult<int32_t>{};
  const auto          type   = error ? il2cpp::ToUtf8(error->Type()) : "";
  const CrewTraceJson result = {{"stage", "game_service_result"},
                                {"has_error", error != nullptr},
                                {"game_error_code", code ? CrewTraceJson(code.value) : CrewTraceJson(nullptr)},
                                {"game_error_type", type}};
  spdlog::info("[CrewPresetTrace] {}", result.dump());
  if (code && code.value != 0) {
    auto body = crew_trace_native_body;
    if (!crew_trace_native_reply && http)
      if (auto* post = http->OriginalRequest()->As<crew_trace_binding::Post>())
        body = il2cpp::ToUtf8(post->Body());
    ObserveWebsiteCrewGameError(body, code.value, type);
  }
}
void TraceCrewPresetNativeSave(Il2CppString* name, int32_t order, int64_t slot, il2cpp::List<int64_t>* officers)
{
  if (!Config::Get().control.crew_preset_trace)
    return;
  CrewTraceJson ids = CrewTraceJson::array();
  for (const auto id : il2cpp::Items(officers))
    ids.push_back(id);
  const CrewTraceJson record = {
      {"stage", "native_save_arguments"},
      {"note", "Native arguments, not a captured HTTP body"},
      {"body", {{"name", il2cpp::ToUtf8(name)}, {"order", order}, {"slot_id", slot}, {"officer_ids", std::move(ids)}}}};
  spdlog::info("[CrewPresetTrace] {}", record.dump());
}

const Feature kCrewPresetTrace{"CrewPresetTrace", &Config::Patches::websitecrewhooks, InstallCrewPresetTrace,
                               CrewTraceFrame, CrewTraceReset};
