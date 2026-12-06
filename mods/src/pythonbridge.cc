#include "il2cpp_includes.h"
#include "officer_preset_bridge.h"
#include "python_bridge.h"
#include <string>
#include <Python.h>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <functional>
#include <il2cpp/il2cpp-functions.h>
#include <mutex>
#include <nlohmann/json.hpp>
#include <queue>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <string>
#include <thread>
#include <vector>

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")



// ============================================================
// Globals
// ============================================================
static std::queue<std::string> g_pythonQueue;
static std::mutex              g_queueMutex;
static std::condition_variable g_queueCv;
static bool                    g_keepRunning = true;
static std::atomic_bool        g_bridgeConnected = false;

const std::string MOD_SCRIPT_PATH = "S:\\stfc-patch\\stfc-mod-dev\\mods\\db";

typedef Il2CppArray* (*GetNativeData_t)(void* self);
static GetNativeData_t original_GetNativeData = nullptr;
template <typename T> static T* il2cpp_array_data_ptr(Il2CppArray* arr)
{
  if (!arr)
    return nullptr;

  return reinterpret_cast<T*>(reinterpret_cast<unsigned char*>(arr) + sizeof(Il2CppArray));
}
// ============================================================
// Helpers
// ============================================================
std::string il2cpp_to_std_string(Il2CppString* str)
{
  if (!str || !str->chars)
    return "";

  std::u16string u16(reinterpret_cast<const char16_t*>(str->chars), str->length);
  return std::string(u16.begin(), u16.end());
}

bool SendAll(SOCKET sock, const char* data, int totalLen)
{
  int sentTotal = 0;
  while (sentTotal < totalLen) {
    int sent = send(sock, data + sentTotal, totalLen - sentTotal, 0);
    if (sent <= 0) {
      return false;
    }
    sentTotal += sent;
  }
  return true;
}

void EnqueueForPython(const std::string& msg)
{
  {
    std::lock_guard<std::mutex> lock(g_queueMutex);
    g_pythonQueue.push(msg);
  }
  g_queueCv.notify_one();
}

bool IsPythonBridgeConnected()
{
  return g_bridgeConnected.load();
}

void EmitModEvent(const std::string& type, nlohmann::json payload);

void HandleOfficerPresetUpdateRequest(const nlohmann::json& frame)
{
  auto payload = nlohmann::json::object();
  if (frame.contains("payload") && frame["payload"].is_object()) {
    payload = frame["payload"];
  } else {
    payload = frame;
  }

  std::vector<int64_t> officerIds;
  auto collect_ids = [&officerIds](const nlohmann::json& ids) {
    if (!ids.is_array())
      return;

    for (const auto& id : ids) {
      int64_t value = 0;
      if (id.is_number_integer()) {
        value = id.get<int64_t>();
      } else if (id.is_string()) {
        try {
          value = std::stoll(id.get<std::string>());
        } catch (...) {
          value = 0;
        }
      }

      if (value > 0) {
        officerIds.push_back(value);
      }
    }
  };

  if (payload.contains("officer_ids")) {
    collect_ids(payload["officer_ids"]);
  }
  if (officerIds.empty() && payload.contains("crew") && payload["crew"].is_object()
      && payload["crew"].contains("officer_ids")) {
    collect_ids(payload["crew"]["officer_ids"]);
  }

  const int         requestedSlot = payload.value("slot_order", 1);
  const std::string presetName    = payload.value("preset_name", std::string("MPC Slot 1"));
  const std::string source        = payload.value("source", frame.value("source", std::string("website")));
  const std::string requestId     = payload.value("request_id", std::string(""));

  if (officerIds.size() < 3) {
    spdlog::warn("[OfficerPreset] Rejected preset update request from {}: only {} officer id(s)",
                 source, officerIds.size());
    nlohmann::json rejectedPayload = {{"ok", false},
                                      {"slot_order", 1},
                                      {"requested_slot_order", requestedSlot},
                                      {"preset_name", presetName},
                                      {"reason", "at least captain and two bridge officer ids are required"}};
    if (!requestId.empty()) {
      rejectedPayload["request_id"] = requestId;
    }
    EmitModEvent("officer_preset_update_status", std::move(rejectedPayload));
    return;
  }

  nlohmann::json safePayload = payload;
  safePayload["slot_order"]           = 1;
  safePayload["requested_slot_order"] = requestedSlot;
  safePayload["officer_ids"]          = officerIds;
  safePayload["status"]               = "received";
  safePayload["ok"]                   = true;

  StorePendingOfficerPresetRequest(PendingOfficerPresetRequest{.request_id  = requestId,
                                                               .source      = source,
                                                               .preset_name = presetName,
                                                               .slot_order  = 1,
                                                               .officer_ids = officerIds});

  spdlog::info("[OfficerPreset] Received Slot 1 preset request from {} name='{}' officers={}",
               source, presetName, officerIds.size());
  EmitModEvent("officer_preset_update_request", std::move(safePayload));

  nlohmann::json pendingPayload = {{"ok", true},
                                   {"status", "pending_game_slot"},
                                   {"slot_order", 1},
                                   {"requested_slot_order", requestedSlot},
                                   {"preset_name", presetName},
                                   {"officer_count", officerIds.size()},
                                   {"message", "Preset received by mod; waiting for game Slot 1 data to apply"}};
  if (!requestId.empty()) {
    pendingPayload["request_id"] = requestId;
  }
  EmitModEvent("officer_preset_update_status", std::move(pendingPayload));
}

void HandleBackendFrame(const std::string& line)
{
  if (line.empty())
    return;

  try {
    auto frame = nlohmann::json::parse(line);
    const auto type = frame.value("type", "");
    if (type == "officer_preset_update_request") {
      HandleOfficerPresetUpdateRequest(frame);
      return;
    }

    if (type != "game_chat_send") {
      return;
    }

    std::string message;
    std::string source;
    std::string channelId;
    if (frame.contains("payload") && frame["payload"].is_object()) {
      message   = frame["payload"].value("message", "");
      source    = frame["payload"].value("source", "");
      channelId = frame["payload"].value("channel_id", "");
    } else {
      message   = frame.value("message", "");
      source    = frame.value("source", "");
      channelId = frame.value("channel_id", "");
    }

    if (message.empty()) {
      spdlog::warn("[Bridge] game_chat_send frame had no message text");
      return;
    }

    spdlog::info("[Bridge] Queuing alliance chat send from backend source={} channel={} text={}",
                 source.empty() ? "(unknown)" : source, channelId.empty() ? "(alliance fallback)" : channelId,
                 message.substr(0, 100));
    EnqueueAllianceChatReply(message, channelId);
  } catch (const std::exception& ex) {
    spdlog::warn("[Bridge] Ignoring invalid backend frame: {}", ex.what());
  }
}

void BackendReceiverThread(SOCKET sock, std::atomic_bool& socketAlive)
{
  std::string buffer;
  char        chunk[4096]{};

  while (g_keepRunning && socketAlive.load()) {
    const int received = recv(sock, chunk, sizeof(chunk), 0);
    if (received <= 0) {
      break;
    }

    buffer.append(chunk, chunk + received);

    size_t newline = std::string::npos;
    while ((newline = buffer.find('\n')) != std::string::npos) {
      auto line = buffer.substr(0, newline);
      buffer.erase(0, newline + 1);

      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      HandleBackendFrame(line);
    }
  }

  socketAlive.store(false);
  shutdown(sock, SD_BOTH);
  g_queueCv.notify_all();
}

static std::string IsoTimestamp()
{
  using namespace std::chrono;

  const auto now  = system_clock::now();
  const auto secs = time_point_cast<seconds>(now);
  const auto ms   = duration_cast<milliseconds>(now - secs).count();
  std::time_t t   = system_clock::to_time_t(now);

  std::tm utc{};
  gmtime_s(&utc, &t);

  char buffer[32]{};
  std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &utc);

  char with_ms[40]{};
  std::snprintf(with_ms, sizeof(with_ms), "%s.%03lldZ", buffer, static_cast<long long>(ms));
  return with_ms;
}

void EmitModEvent(const std::string& type, nlohmann::json payload)
{
  if (!payload.is_object()) {
    payload = nlohmann::json::object({{"value", payload}});
  }

  if (!payload.contains("captured_at")) {
    payload["captured_at"] = IsoTimestamp();
  }

  nlohmann::json event;
  event["type"]        = type;
  event["captured_at"] = payload["captured_at"];
  event["source"]      = "stfc-community-patch";
  event["payload"]     = std::move(payload);

  EnqueueForPython(event.dump());
}

void EmitBridgeSelfTest()
{
  nlohmann::json status;
  status["bridge_connected"] = true;
  status["backend_host"]     = "127.0.0.1";
  status["backend_port"]     = 8094;
  EmitModEvent("mod_status", std::move(status));

  nlohmann::json payload;
  payload["id"]                  = "bridge-self-test";
  payload["target_type"]         = 0;
  payload["owner_user_id"]       = "self-test";
  payload["owner_id"]            = "self-test";
  payload["owner_name"]          = "Bridge Self Test";
  payload["owner_level"]         = 1;
  payload["owner_alliance_id"]   = nullptr;
  payload["num_drydocks"]        = 0;
  payload["shield_id"]           = nullptr;
  payload["shield_target"]       = nullptr;
  payload["shield_triggered_on"] = nullptr;
  payload["shield_expiry_time"]  = nullptr;
  payload["shield_resource_id"]  = nullptr;
  payload["ceasefire_broken_at"] = nullptr;

  EmitModEvent("quick_scan_results", std::move(payload));
}

// ============================================================
// Unity URL extraction
// ============================================================
std::string GetUrlFromRequest(void* downloadHandler)
{
  if (!downloadHandler)
    return "";

  static FieldInfo* field_m_WebRequest = nullptr;
  if (!field_m_WebRequest) {
    auto klass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(downloadHandler));
    if (klass) {
      field_m_WebRequest = il2cpp_class_get_field_from_name(klass, "m_WebRequest");
    }
  }

  if (!field_m_WebRequest)
    return "";

  void* webRequest = nullptr;
  il2cpp_field_get_value(reinterpret_cast<Il2CppObject*>(downloadHandler), field_m_WebRequest, &webRequest);

  if (!webRequest)
    return "";

  static const MethodInfo* method_get_url = nullptr;
  if (!method_get_url) {
    auto wrKlass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(webRequest));
    if (wrKlass) {
      method_get_url = il2cpp_class_get_method_from_name(wrKlass, "get_url", 0);
    }
  }

  if (!method_get_url)
    return "";

  Il2CppString* urlStr =
      reinterpret_cast<Il2CppString*>(il2cpp_runtime_invoke(method_get_url, webRequest, nullptr, nullptr));

  return il2cpp_to_std_string(urlStr);
}

// ============================================================
// Hook
// ============================================================
Il2CppArray* hook_GetNativeData(void* self)
{
  Il2CppArray* bytes = original_GetNativeData(self);

  if (!bytes || bytes->max_length == 0)
    return bytes;

  std::string url = GetUrlFromRequest(self);
  if (url.empty())
    return bytes;

  if (url.find("/sync") != std::string::npos || url.find("/game") != std::string::npos) {
    uint32_t len = static_cast<uint32_t>(bytes->max_length);

    uint8_t* rawData = il2cpp_array_data_ptr<uint8_t>(bytes);
    if (!rawData || len == 0)
      return bytes;

    nlohmann::json j;
    j["type"]          = "network_packet";
    j["url"]           = url;
    j["payload_bytes"] = std::vector<uint8_t>(rawData, rawData + len);

    EnqueueForPython(j.dump());
    spdlog::info("[NetworkHook] Caught potential match: {}", url); // Change to info so you see it
  }

  return bytes;
}

// ============================================================
// Python sender thread
// ============================================================
void PythonSenderThread(SOCKET sock)
{
  g_bridgeConnected.store(true);
  std::atomic_bool socketAlive = true;
  std::thread      receiver(BackendReceiverThread, sock, std::ref(socketAlive));

  while (g_keepRunning && socketAlive.load()) {
    std::unique_lock<std::mutex> lock(g_queueMutex);
    g_queueCv.wait(lock, [&socketAlive] { return !g_pythonQueue.empty() || !g_keepRunning || !socketAlive.load(); });

    if (!g_keepRunning || !socketAlive.load())
      break;

    std::string msg = std::move(g_pythonQueue.front());
    g_pythonQueue.pop();
    lock.unlock();

    msg.push_back('\n');

    if (!SendAll(sock, msg.c_str(), static_cast<int>(msg.size()))) {
      spdlog::error("PythonSenderThread: send() failed {}", WSAGetLastError());
      socketAlive.store(false);
      break;
    }
  }

  socketAlive.store(false);
  shutdown(sock, SD_BOTH);
  if (receiver.joinable()) {
    receiver.join();
  }
  g_bridgeConnected.store(false);
}
