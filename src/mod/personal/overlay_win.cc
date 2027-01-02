#if _WIN32
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <d3d11.h>
#include <dxgi.h>
#include <iomanip>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>
#include <wininet.h>

#include "config.h"
#include "fleet_state.h"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "overlaylog.h"
#include "personal/private_chat_filter.h"
#include "personal/game_search.h"
#include "translations.h"
#include "personal/stronghold_readiness.h"
#include "stability_metrics.h"
#include "target_assessment.h"

#include <nlohmann/json.hpp>

#include <il2cpp/hook.h>
#include <spdlog/spdlog.h>

#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "d3d11.lib")

// --- Forward Declarations ---
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// --- Global State ---
static bool                 g_ShowMenu         = false;
static bool                 g_imGuiInitialized = false;
static std::atomic_bool     g_OverlayRefreshing{false};
static std::atomic_uint64_t g_PresentCalls{0};

static ID3D11Device*           g_pd3dDevice           = nullptr;
static ID3D11DeviceContext*    g_pd3dDeviceContext    = nullptr;
static ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;
static WNDPROC                 g_OriginalWndProc      = nullptr;
static HWND                    g_hWindow              = nullptr;
static bool                    g_InsertWasDown        = false;

struct OverlayApiState {
  nlohmann::json health;
  nlohmann::json quick_scans;
  nlohmann::json alliance_activity;
  nlohmann::json events;
  nlohmann::json alerts;
  nlohmann::json recommendations;
  nlohmann::json crew_recommendations;
  nlohmann::json tc_zero_node_alerts;
  nlohmann::json intel;
  std::string    last_refresh;
  std::string    last_error;
};

static OverlayApiState g_OverlayApi;
static std::mutex      g_OverlayApiMutex;
static int             g_OverlayRefreshSeconds = 5;
static int64_t         g_LastRefreshMs         = 0;
enum class OverlayView { Native, Overview, Scans, Intel, Alliance, Crew, Mining, Events, Network };
static OverlayView g_OverlayView = OverlayView::Native;

static void SelectOverlayView(OverlayView view)
{
  if (g_OverlayView != view) {
    g_OverlayView   = view;
    g_LastRefreshMs = 0;
  }
}

static std::recursive_mutex overlay_render_mutex;
static HWND                 OverlayGameWindow();

// --- Helpers ---
static std::string NowTimeString()
{
  auto    now = std::chrono::system_clock::now();
  auto    t   = std::chrono::system_clock::to_time_t(now);
  std::tm tm{};
  localtime_s(&tm, &t);
  std::ostringstream oss;
  oss << std::put_time(&tm, "%H:%M:%S");
  return oss.str();
}

static int64_t NowMs()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

static std::string HttpGetLocal(const char* path)
{
  std::string result;
  HINTERNET   hSession = InternetOpenA("STFC_OVERLAY", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
  if (!hSession)
    return result;

  HINTERNET hConnect = InternetConnectA(hSession, "127.0.0.1", 8787, NULL, NULL, INTERNET_SERVICE_HTTP, 0, 0);
  if (!hConnect) {
    InternetCloseHandle(hSession);
    return result;
  }

  const char* acceptTypes[] = {"application/json", NULL};
  HINTERNET   hRequest      = HttpOpenRequestA(hConnect, "GET", path, NULL, NULL, acceptTypes, 0, 0);
  if (hRequest) {
    DWORD timeout = 4000;
    InternetSetOptionA(hRequest, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(hRequest, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
    if (HttpSendRequestA(hRequest, NULL, 0, NULL, 0)) {
      char  buffer[4096];
      DWORD bytesRead = 0;
      while (InternetReadFile(hRequest, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        if (result.size() + bytesRead > 4 * 1024 * 1024) {
          result.clear();
          break;
        }
        result.append(buffer, buffer + bytesRead);
        bytesRead = 0;
      }
    }
    InternetCloseHandle(hRequest);
  }

  InternetCloseHandle(hConnect);
  InternetCloseHandle(hSession);
  return result;
}

static nlohmann::json ParseJsonOrNull(const std::string& text)
{
  if (text.empty())
    return nullptr;
  try {
    return nlohmann::json::parse(text);
  } catch (...) {
    return nullptr;
  }
}

static void DrawStrongholdTab()
{
  static int                   launch_seconds = 60;
  static int                   stale_seconds  = 600;
  static std::set<std::string> selected;
  const auto                   now  = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  const auto                   rows = GetStrongholdPlayers();
  ImGui::SetNextItemWidth(180);
  ImGui::SliderInt("Battle starts in (sec)", &launch_seconds, 0, 600);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(180);
  ImGui::SliderInt("Max data age (sec)", &stale_seconds, 30, 600);
  double total = 0;
  int    count = 0, incomplete = 0;
  for (const auto& row : rows) {
    if (!selected.contains(row.id))
      continue;
    const auto value = EstimateStronghold(row, now, launch_seconds, stale_seconds);
    total += value.percent;
    ++count;
    if (!value.fresh || !value.artifact_known || value.unknown_expiries)
      ++incomplete;
  }
  ImGui::Text("Selected: %d   Known contribution at start: %.0f%%   Incomplete: %d", count, total, incomplete);
  ImGui::ProgressBar(static_cast<float>(std::min(total / 100.0, 1.0)), ImVec2(-1, 0), "100% decay target");
  ImGui::TextDisabled("First round only | Artifact: last observed level | Missing data is not zero");
  if (rows.empty()) {
    ImGui::TextUnformatted("Waiting for player identity and alliance roster");
    return;
  }
  const auto flags =
      ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;
  if (ImGui::BeginTable("stronghold_players", 7, flags, ImVec2(0, 330))) {
    ImGui::TableSetupColumn("Group", ImGuiTableColumnFlags_WidthFixed, 50);
    ImGui::TableSetupColumn("Player");
    ImGui::TableSetupColumn("Artifact");
    ImGui::TableSetupColumn("Stacks at start");
    ImGui::TableSetupColumn("Next expiry");
    ImGui::TableSetupColumn("Known decay");
    ImGui::TableSetupColumn("Observation");
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    for (const auto& row : rows) {
      const auto value = EstimateStronghold(row, now, launch_seconds, stale_seconds);
      ImGui::PushID(row.id.c_str());
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      bool enabled = selected.contains(row.id);
      if (ImGui::Checkbox("##selected", &enabled)) {
        if (enabled)
          selected.insert(row.id);
        else
          selected.erase(row.id);
      }
      ImGui::TableSetColumnIndex(1);
      const auto label = row.name.empty() ? (row.self ? std::string("You") : row.id) : row.name;
      ImGui::TextWrapped("%s", label.c_str());
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", row.id.c_str());
      ImGui::TableSetColumnIndex(2);
      if (value.artifact_known)
        ImGui::Text("%d%%", row.artifact_level);
      else
        ImGui::TextDisabled("Unknown");
      ImGui::TableSetColumnIndex(3);
      if (value.fresh)
        ImGui::Text("%d", value.stacks);
      else
        ImGui::TextDisabled(row.buffs_known ? "Stale" : "Unknown");
      ImGui::TableSetColumnIndex(4);
      if (value.next_expiry > now) {
        const auto left = value.next_expiry - now;
        ImGui::Text("%lld:%02lld", static_cast<long long>(left / 60), static_cast<long long>(left % 60));
      } else
        ImGui::TextDisabled(value.unknown_expiries ? "Unknown" : "-");
      ImGui::TableSetColumnIndex(5);
      ImGui::Text("%.0f%%%s", value.percent,
                  !value.fresh || !value.artifact_known || value.unknown_expiries ? " + ?" : "");
      ImGui::TableSetColumnIndex(6);
      if (row.observed_at > 0) {
        ImGui::TextWrapped("%s / %llds ago", row.source.c_str(),
                           static_cast<long long>(std::max<int64_t>(0, now - row.observed_at)));
      } else
        ImGui::TextDisabled("No buff snapshot");
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

static void RefreshOverlayApiAsync()
{
  if (g_OverlayView == OverlayView::Native)
    return;
  if (g_OverlayRefreshing.exchange(true))
    return;

  const auto view = g_OverlayView;
  std::thread([view]() {
    OverlayApiState next;
    {
      std::lock_guard lock(g_OverlayApiMutex);
      next = g_OverlayApi;
    }
    next.last_error.clear();
    try {
      auto fetch = [&](nlohmann::json& destination, const char* path) {
        auto response = ParseJsonOrNull(HttpGetLocal(path));
        if (response.is_array() || (response.is_object() && !response.contains("error")))
          destination = std::move(response);
        else
          next.last_error = "Local data unavailable; retaining last received data.";
      };
      switch (view) {
        case OverlayView::Overview:
          fetch(next.health, "/mod-overlay/health");
          fetch(next.tc_zero_node_alerts, "/mod-overlay/territory/zero-node-alerts?limit=20");
          break;
        case OverlayView::Scans:
          fetch(next.quick_scans, "/mod-overlay/quick-scans?limit=20");
          break;
        case OverlayView::Intel:
        case OverlayView::Network:
          fetch(next.intel, "/mod-overlay/overlay-intel?limit=20&packet_limit=20");
          break;
        case OverlayView::Alliance:
          fetch(next.alliance_activity, "/mod-overlay/alliance-activity?limit=20");
          break;
        case OverlayView::Crew:
          fetch(next.crew_recommendations, "/mod-overlay/crew-recommendations?limit=12");
          break;
        case OverlayView::Mining:
          fetch(next.tc_zero_node_alerts, "/mod-overlay/territory/zero-node-alerts?limit=25");
          break;
        case OverlayView::Events:
          fetch(next.events, "/mod-overlay/event-tracking?limit=20");
          fetch(next.alerts, "/mod-overlay/alerts?status=open&limit=20");
          break;
        case OverlayView::Native:
          break;
      }
      next.last_refresh = NowTimeString();
    } catch (const std::exception& e) {
      next.last_error   = e.what();
      next.last_refresh = NowTimeString();
    } catch (...) {
      next.last_error   = "unknown refresh error";
      next.last_refresh = NowTimeString();
    }

    {
      std::lock_guard<std::mutex> lock(g_OverlayApiMutex);
      g_OverlayApi = std::move(next);
    }
    g_OverlayRefreshing.store(false);
  }).detach();
}

static void ReleaseOverlayRenderTarget()
{
  if (g_mainRenderTargetView) {
    g_mainRenderTargetView->Release();
    g_mainRenderTargetView = nullptr;
  }
}

static bool CreateOverlayRenderTarget(IDXGISwapChain* pSwapChain)
{
  ReleaseOverlayRenderTarget();

  ID3D11Texture2D* backBuffer = nullptr;
  HRESULT          hr = pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer));
  if (FAILED(hr) || !backBuffer) {
    spdlog::warn("[Overlay] Could not get D3D11 backbuffer: 0x{:08X}", static_cast<unsigned>(hr));
    return false;
  }

  hr = g_pd3dDevice->CreateRenderTargetView(backBuffer, nullptr, &g_mainRenderTargetView);
  backBuffer->Release();

  if (FAILED(hr) || !g_mainRenderTargetView) {
    spdlog::warn("[Overlay] Could not create render target view: 0x{:08X}", static_cast<unsigned>(hr));
    return false;
  }

  spdlog::info("[Overlay] D3D11 render target ready");
  return true;
}

static void PollOverlayHotkey()
{
  bool insertDown = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
  if (insertDown && !g_InsertWasDown) {
    g_ShowMenu = !g_ShowMenu;
    spdlog::info("[Overlay] Toggle via async Insert: {}", g_ShowMenu ? "visible" : "hidden");
  }
  g_InsertWasDown = insertDown;
}

static std::string JsonText(const nlohmann::json& value, const char* key, const char* fallback = "")
{
  if (!value.is_object() || !value.contains(key) || value[key].is_null())
    return fallback;
  if (value[key].is_string())
    return value[key].get<std::string>();
  if (value[key].is_number_integer())
    return std::to_string(value[key].get<int64_t>());
  if (value[key].is_number_float())
    return std::to_string(value[key].get<double>());
  if (value[key].is_boolean())
    return value[key].get<bool>() ? "true" : "false";
  return fallback;
}

static int64_t JsonInt(const nlohmann::json& value, const char* key, int64_t fallback = 0)
{
  if (!value.is_object() || !value.contains(key) || value[key].is_null())
    return fallback;
  if (value[key].is_number_integer())
    return value[key].get<int64_t>();
  if (value[key].is_number_float())
    return static_cast<int64_t>(value[key].get<double>());
  return fallback;
}

static const nlohmann::json& JsonArrayOrEmpty(const nlohmann::json& value, const char* key)
{
  static const nlohmann::json empty = nlohmann::json::array();
  if (value.is_object() && value.contains(key) && value[key].is_array())
    return value[key];
  return empty;
}

static const nlohmann::json& JsonObjectOrEmpty(const nlohmann::json& value, const char* key)
{
  static const nlohmann::json empty = nlohmann::json::object();
  if (value.is_object() && value.contains(key) && value[key].is_object())
    return value[key];
  return empty;
}

static std::string JsonValueLabel(const nlohmann::json& value)
{
  if (value.is_string())
    return value.get<std::string>();
  if (value.is_number_integer())
    return std::to_string(value.get<int64_t>());
  if (value.is_number_unsigned())
    return std::to_string(value.get<uint64_t>());
  if (value.is_number_float()) {
    std::ostringstream oss;
    const auto         number = value.get<double>();
    oss << std::fixed << std::setprecision(number >= 100.0 ? 0 : 1) << number;
    return oss.str();
  }
  if (value.is_object()) {
    for (const auto* key : {"name", "label", "officer_name", "officer_id", "id"}) {
      if (value.contains(key) && !value[key].is_null())
        return JsonValueLabel(value[key]);
    }
  }
  return "";
}

static std::string JsonListLabel(const nlohmann::json& value)
{
  if (!value.is_array())
    return JsonValueLabel(value);

  std::ostringstream oss;
  bool               first = true;
  for (const auto& item : value) {
    auto label = JsonValueLabel(item);
    if (label.empty())
      continue;
    if (!first)
      oss << ", ";
    first = false;
    oss << label;
  }
  return oss.str();
}

static std::string CrewPresetSlotLabel(const nlohmann::json& row)
{
  const auto slotName = JsonText(row, "slot_name", "");
  const auto slotId   = JsonText(row, "slot_id", "");
  auto       order    = JsonText(row, "slot_order", "");
  if (order.empty())
    order = JsonText(row, "order", "");
  const auto target = JsonText(row, "target_slot", "");

  if (!slotName.empty() && !order.empty())
    return slotName + " (slot " + order + ")";
  if (!slotName.empty())
    return slotName;
  if (!target.empty())
    return target;
  if (!order.empty())
    return "Slot " + order;
  if (!slotId.empty())
    return "Slot id " + slotId;
  return "Not selected";
}

static std::string CrewOverrideLabel(const nlohmann::json& row)
{
  const auto currentName = JsonText(row, "current_preset_name", "");
  const auto slotLabel   = CrewPresetSlotLabel(row);
  auto       status      = JsonText(row, "preset_status", "");
  if (status.empty())
    status = JsonText(row, "status", "");

  if (!currentName.empty()) {
    return "Will override " + slotLabel + ": " + currentName;
  }
  if (status == "outdated" || status == "override" || status == "stale") {
    return "Will override " + slotLabel;
  }
  if (status == "empty" || status == "new") {
    return "Will save into " + slotLabel;
  }
  return status.empty() ? "Recommendation" : status;
}

static std::string CrewShareText(const nlohmann::json& row, const std::string& captain, const std::string& bridge,
                                 const std::string& belowDeck)
{
  std::ostringstream text;
  const auto         useCase = JsonText(row, "use_case", JsonText(row, "target_type", "general").c_str());
  const auto         ship    = JsonText(row, "ship", JsonText(row, "ship_name", "-").c_str());
  text << "[Crew] " << useCase;
  if (!ship.empty() && ship != "-")
    text << " - " << ship;
  if (!captain.empty() && captain != "-")
    text << " | Captain: " << captain;
  if (!bridge.empty() && bridge != "-")
    text << " | Bridge: " << bridge;
  if (!belowDeck.empty() && belowDeck != "-")
    text << " | Below: " << belowDeck;

  const auto source = JsonText(row, "source", JsonText(row, "source_name", "").c_str());
  if (!source.empty())
    text << " | Source: " << source;

  const auto override = CrewOverrideLabel(row);
  if (!override.empty())
    text << " | " << override;

  return text.str();
}

static ImVec4 SeverityColor(int64_t severity)
{
  if (severity >= 5)
    return ImVec4(1.0f, 0.25f, 0.20f, 1.0f);
  if (severity >= 3)
    return ImVec4(1.0f, 0.55f, 0.15f, 1.0f);
  if (severity >= 1)
    return ImVec4(1.0f, 0.82f, 0.25f, 1.0f);
  return ImVec4(0.35f, 1.0f, 0.45f, 1.0f);
}

static void DrawMetric(const char* label, const std::string& value)
{
  ImGui::BeginGroup();
  ImGui::TextDisabled("%s", label);
  ImGui::TextWrapped("%s", value.c_str());
  ImGui::EndGroup();
}

static std::string FormatFloat(float value)
{
  std::ostringstream oss;
  oss << std::fixed << std::setprecision(value >= 100.0f ? 0 : 1) << value;
  return oss.str();
}

static std::string FormatNumber(double value)
{
  std::ostringstream oss;
  if (value >= 1000000000.0)
    oss << std::fixed << std::setprecision(1) << (value / 1000000000.0) << "B";
  else if (value >= 1000000.0)
    oss << std::fixed << std::setprecision(1) << (value / 1000000.0) << "M";
  else if (value >= 1000.0)
    oss << std::fixed << std::setprecision(1) << (value / 1000.0) << "K";
  else
    oss << std::fixed << std::setprecision(0) << value;
  return oss.str();
}

static const nlohmann::json& ZeroNodeRows(const OverlayApiState& api)
{
  static const nlohmann::json empty = nlohmann::json::array();

  if (api.tc_zero_node_alerts.is_array())
    return api.tc_zero_node_alerts;
  if (api.tc_zero_node_alerts.is_object() && api.tc_zero_node_alerts.contains("alerts")
      && api.tc_zero_node_alerts["alerts"].is_array())
    return api.tc_zero_node_alerts["alerts"];
  if (api.intel.is_object()) {
    if (api.intel.contains("tc_zero_node_alerts") && api.intel["tc_zero_node_alerts"].is_array())
      return api.intel["tc_zero_node_alerts"];
    if (api.intel.contains("zero_node_alerts") && api.intel["zero_node_alerts"].is_array())
      return api.intel["zero_node_alerts"];
  }

  return empty;
}

static ImVec4 VerdictColor(const std::string& verdict)
{
  if (verdict == "Likely kill" || verdict == "Likely solo") {
    return ImVec4(0.35f, 1.0f, 0.45f, 1.0f);
  }
  if (verdict == "Risky" || verdict == "Risky solo") {
    return ImVec4(1.0f, 0.78f, 0.25f, 1.0f);
  }
  if (verdict == "Unlikely" || verdict == "Needs help") {
    return ImVec4(1.0f, 0.35f, 0.25f, 1.0f);
  }
  return ImVec4(0.65f, 0.75f, 0.95f, 1.0f);
}

static const char* HullTypeLabel(int hullType)
{
  switch (hullType) {
    case 0:
      return "Destroyer";
    case 1:
      return "Survey";
    case 2:
      return "Explorer";
    case 3:
      return "Battleship";
    case 4:
      return "Defense";
    case 5:
      return "Armada";
    default:
      return "Unknown";
  }
}

static void DrawTargetAssessmentPanel(bool compact)
{
  const auto snapshot = TargetAssessment::GetSnapshot();
  ImGui::Text("Target Check");
  ImGui::SameLine();
  ImGui::TextColored(VerdictColor(snapshot.verdict), "%s",
                     snapshot.verdict.empty() ? "Waiting" : snapshot.verdict.c_str());

  if (!snapshot.has_target) {
    ImGui::TextDisabled("Scan or select a hostile/armada to compare it against your selected ship.");
    return;
  }

  ImGui::TextDisabled("Target %llu  %s", static_cast<unsigned long long>(snapshot.target_fleet_id),
                      HullTypeLabel(snapshot.hull_type));
  if (snapshot.has_current_stats) {
    ImGui::Text("Your ship: %s power", FormatFloat(snapshot.current_stats.power).c_str());
  } else {
    ImGui::TextDisabled("Your ship: not readable yet");
  }

  if (snapshot.has_target_stats) {
    ImGui::Text("Target: %s power", FormatFloat(snapshot.target_stats.power).c_str());
  } else {
    ImGui::TextDisabled("Target stats: not readable yet");
  }

  if (snapshot.power_ratio > 0.0f) {
    ImGui::Text("Power ratio: %s x", FormatFloat(snapshot.power_ratio).c_str());
  }

  if (!snapshot.detail.empty() && !compact) {
    ImGui::TextWrapped("%s", snapshot.detail.c_str());
  }
}

static void DrawHealthSummary(const OverlayApiState& api)
{
  const auto& intelHealth = JsonObjectOrEmpty(api.intel, "mod_health");
  const auto& health      = !intelHealth.empty() ? intelHealth : JsonObjectOrEmpty(api.health, "mod_health");
  if (health.empty()) {
    ImGui::TextDisabled("Mod health has not been reported yet.");
    return;
  }

  const auto status = JsonText(health, "status", "unknown");
  const auto color  = status == "good" ? SeverityColor(0) : (status == "broken" ? SeverityColor(5) : SeverityColor(3));
  ImGui::Text("Mod Health");
  ImGui::SameLine();
  ImGui::TextColored(color, "%s", status.c_str());
  ImGui::SameLine();
  ImGui::TextDisabled("score %lld", JsonInt(health, "score"));
  ImGui::TextWrapped("%s", JsonText(health, "summary", "").c_str());

  const auto& checks = JsonArrayOrEmpty(health, "checks");
  if (checks.empty())
    return;

  if (ImGui::BeginTable("mod_health_table", 4,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Check");
    ImGui::TableSetupColumn("State");
    ImGui::TableSetupColumn("Severity");
    ImGui::TableSetupColumn("Message");
    ImGui::TableHeadersRow();
    for (const auto& check : checks) {
      const auto severity = JsonInt(check, "severity");
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(check, "name", "unknown").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::TextColored(SeverityColor(severity), "%s", JsonText(check, "ok", "false").c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", severity);
      ImGui::TableSetColumnIndex(3);
      ImGui::TextWrapped("%s", JsonText(check, "message", "").c_str());
    }
    ImGui::EndTable();
  }
}

static void DrawActionCards(const OverlayApiState& api, int maxCards)
{
  const auto& cards = JsonArrayOrEmpty(api.intel, "action_cards");
  ImGui::Text("Action Cards");
  if (cards.empty()) {
    ImGui::TextDisabled("No action cards yet.");
    return;
  }

  int shown = 0;
  for (const auto& card : cards) {
    if (shown++ >= maxCards)
      break;
    const auto severity = JsonInt(card, "severity");
    ImGui::PushStyleColor(ImGuiCol_Text, SeverityColor(severity));
    ImGui::BulletText("[%lld] %s", severity, JsonText(card, "title", "Untitled").c_str());
    ImGui::PopStyleColor();
    const auto detail = JsonText(card, "detail", "");
    if (!detail.empty())
      ImGui::TextWrapped("  %s", detail.c_str());
    const auto action = JsonText(card, "action", "");
    if (!action.empty())
      ImGui::TextDisabled("  %s", action.c_str());
    const auto dueAt = JsonText(card, "due_at", "");
    if (!dueAt.empty())
      ImGui::TextDisabled("  Due: %s", dueAt.c_str());
    ImGui::Spacing();
  }
}

static void DrawLatestScansCompact(const OverlayApiState& api, int maxRows)
{
  ImGui::Text("Latest Base Scans");
  if (!api.quick_scans.is_array() || api.quick_scans.empty()) {
    ImGui::TextDisabled("No base scans stored yet.");
    return;
  }

  if (ImGui::BeginTable("home_quick_scans", 4,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Seen");
    ImGui::TableSetupColumn("Player");
    ImGui::TableSetupColumn("Level");
    ImGui::TableSetupColumn("Shield");
    ImGui::TableHeadersRow();
    int shown = 0;
    for (const auto& row : api.quick_scans) {
      if (shown++ >= maxRows)
        break;
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "captured_at", "-").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::TextWrapped("%s", JsonText(row, "owner_name", JsonText(row, "owner_id", "unknown").c_str()).c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", JsonInt(row, "owner_level"));
      ImGui::TableSetColumnIndex(3);
      ImGui::TextWrapped("%s", JsonText(row, "shield_expiry_time", "-").c_str());
    }
    ImGui::EndTable();
  }
}

static void DrawShieldWatchCompact(const OverlayApiState& api, int maxRows)
{
  const auto& shields = JsonArrayOrEmpty(api.intel, "shield_watch");
  ImGui::Text("Next Known Shields");
  if (shields.empty()) {
    ImGui::TextDisabled("No shield timers stored.");
    return;
  }

  if (ImGui::BeginTable("home_shield_watch", 4,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Expires");
    ImGui::TableSetupColumn("Player");
    ImGui::TableSetupColumn("Level");
    ImGui::TableSetupColumn("Drydocks");
    ImGui::TableHeadersRow();
    int shown = 0;
    for (const auto& row : shields) {
      if (shown++ >= maxRows)
        break;
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "shield_expiry_time", "-").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::TextWrapped("%s", JsonText(row, "owner_name", JsonText(row, "owner_id", "unknown").c_str()).c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", JsonInt(row, "owner_level"));
      ImGui::TableSetColumnIndex(3);
      ImGui::Text("%lld", JsonInt(row, "num_drydocks"));
    }
    ImGui::EndTable();
  }
}

static void DrawEventsCompact(const OverlayApiState& api, int maxRows)
{
  ImGui::Text("Alliance Events");
  if (!api.events.is_array() || api.events.empty()) {
    ImGui::TextDisabled("No alliance event progress stored.");
    return;
  }

  if (ImGui::BeginTable("home_events", 5,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Event");
    ImGui::TableSetupColumn("Members");
    ImGui::TableSetupColumn("Total");
    ImGui::TableSetupColumn("Top");
    ImGui::TableSetupColumn("Updated");
    ImGui::TableHeadersRow();
    int shown = 0;
    for (const auto& row : api.events) {
      if (shown++ >= maxRows)
        break;
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "name", "unknown").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::Text("%lld", JsonInt(row, "member_count"));
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", JsonInt(row, "total_score"));
      ImGui::TableSetColumnIndex(3);
      ImGui::Text("%lld", JsonInt(row, "top_score"));
      ImGui::TableSetColumnIndex(4);
      ImGui::TextWrapped("%s", JsonText(row, "last_progress_at", "-").c_str());
    }
    ImGui::EndTable();
  }
}

static void DrawAlertsCompact(const OverlayApiState& api, int maxRows)
{
  ImGui::Text("Open Alerts");
  if (!api.alerts.is_array() || api.alerts.empty()) {
    ImGui::TextDisabled("No open alliance alerts.");
    return;
  }

  int shown = 0;
  for (const auto& alert : api.alerts) {
    if (shown++ >= maxRows)
      break;
    const auto severity = JsonInt(alert, "severity");
    ImGui::PushStyleColor(ImGuiCol_Text, SeverityColor(severity));
    ImGui::BulletText("[%lld] %s", severity, JsonText(alert, "message", "Alert").c_str());
    ImGui::PopStyleColor();
    const auto dueAt = JsonText(alert, "due_at", "");
    if (!dueAt.empty())
      ImGui::TextDisabled("  Due: %s", dueAt.c_str());
  }
}

static void DrawAllianceActivityCompact(const OverlayApiState& api, int maxRows)
{
  ImGui::Text("Alliance Activity");
  if (!api.alliance_activity.is_array() || api.alliance_activity.empty()) {
    ImGui::TextDisabled("No alliance activity snapshots stored.");
    return;
  }

  if (ImGui::BeginTable("home_alliance_activity", 5,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Alliance");
    ImGui::TableSetupColumn("Known");
    ImGui::TableSetupColumn("24h");
    ImGui::TableSetupColumn("7d");
    ImGui::TableSetupColumn("Last Seen");
    ImGui::TableHeadersRow();
    int shown = 0;
    for (const auto& row : api.alliance_activity) {
      if (shown++ >= maxRows)
        break;
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped(
          "%s", JsonText(row, "alliance_tag",
                         JsonText(row, "alliance_name", JsonText(row, "alliance_key", "unknown").c_str()).c_str())
                    .c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::Text("%lld", JsonInt(row, "known_members"));
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", JsonInt(row, "seen_24h"));
      ImGui::TableSetColumnIndex(3);
      ImGui::Text("%lld", JsonInt(row, "seen_7d"));
      ImGui::TableSetColumnIndex(4);
      ImGui::TextWrapped("%s", JsonText(row, "last_seen_at", "-").c_str());
    }
    ImGui::EndTable();
  }
}

static void DrawCargoGuardPanel(bool compact)
{
  const auto snapshots = GetFleetCargoSnapshots(85);
  ImGui::Text("Cargo Guard");
  ImGui::SameLine();
  ImGui::TextDisabled("warning-only");

  if (snapshots.empty()) {
    ImGui::TextDisabled("No cargo observations yet. This will populate when a cargo update is captured.");
    return;
  }

  const int maxRows = compact ? 4 : 12;
  if (ImGui::BeginTable(compact ? "cargo_guard_compact" : "cargo_guard_table", 5,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Fleet");
    ImGui::TableSetupColumn("Cargo");
    ImGui::TableSetupColumn("Fill");
    ImGui::TableSetupColumn("Age");
    ImGui::TableSetupColumn("Action");
    ImGui::TableHeadersRow();

    int shown = 0;
    for (const auto& row : snapshots) {
      if (shown++ >= maxRows)
        break;

      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::Text("%lld", static_cast<long long>(row.fleet_id));
      ImGui::TableSetColumnIndex(1);
      ImGui::Text("%s / %s", FormatNumber(row.cargo_current).c_str(), FormatNumber(row.cargo_max).c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::TextColored(row.warning ? SeverityColor(3) : SeverityColor(0), "%.0f%%", row.fill_pct);
      ImGui::TableSetColumnIndex(3);
      ImGui::Text("%llds", static_cast<long long>(row.age_ms / 1000));
      ImGui::TableSetColumnIndex(4);
      ImGui::TextWrapped("%s", row.warning ? "Recall soon (manual hotkey)" : "OK");
    }

    ImGui::EndTable();
  }

  if (!compact) {
    ImGui::TextDisabled(
        "The mod does not auto-recall. Use your normal recall key/action when a fleet is near protected cargo.");
  }
}

static void DrawTcZeroNodePanel(const OverlayApiState& api, bool compact)
{
  const auto& rows = ZeroNodeRows(api);
  ImGui::Text("TC Zero-Node Miners");

  if (rows.empty()) {
    ImGui::TextDisabled("No TC zero-node alerts captured yet.");
    return;
  }

  const int maxRows = compact ? 5 : 25;
  if (ImGui::BeginTable(compact ? "tc_zero_node_compact" : "tc_zero_node_table", 6,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Seen");
    ImGui::TableSetupColumn("Player");
    ImGui::TableSetupColumn("System");
    ImGui::TableSetupColumn("Territory");
    ImGui::TableSetupColumn("Node");
    ImGui::TableSetupColumn("Sent");
    ImGui::TableHeadersRow();

    int shown = 0;
    for (const auto& row : rows) {
      if (shown++ >= maxRows)
        break;
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "last_seen_at", JsonText(row, "first_seen_at", "-").c_str()).c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::TextWrapped("%s", JsonText(row, "player_name", JsonText(row, "player_id", "unknown").c_str()).c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::TextWrapped("%s", JsonText(row, "system_name", JsonText(row, "system_id", "-").c_str()).c_str());
      ImGui::TableSetColumnIndex(3);
      ImGui::TextWrapped("%s", JsonText(row, "territory_name", "-").c_str());
      ImGui::TableSetColumnIndex(4);
      ImGui::TextWrapped("%s", JsonText(row, "node_amount", "-").c_str());
      ImGui::TableSetColumnIndex(5);
      ImGui::Text("%lld", JsonInt(row, "announce_count"));
    }

    ImGui::EndTable();
  }
}

static void DrawOverviewTab(const OverlayApiState& api)
{
  const auto& h = api.health;
  ImGui::Columns(4, nullptr, false);
  DrawMetric("Quick Scans", std::to_string(JsonInt(h, "quick_scan_count")));
  ImGui::NextColumn();
  DrawMetric("Tracked Players", std::to_string(JsonInt(h, "player_count")));
  ImGui::NextColumn();
  DrawMetric("Alliance Activity", std::to_string(JsonInt(h, "alliance_activity_member_count")));
  ImGui::NextColumn();
  DrawMetric("Network Packets", std::to_string(JsonInt(h, "network_packet_count")));
  ImGui::Columns(1);

  ImGui::Separator();
  ImGui::Text("Last refresh: %s", api.last_refresh.empty() ? "never" : api.last_refresh.c_str());
  if (!api.last_error.empty())
    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.25f, 1.0f), "%s", api.last_error.c_str());
  else
    ImGui::TextColored(ImVec4(0.35f, 1.0f, 0.45f, 1.0f), "Backend API connected");

  ImGui::Separator();
  DrawTargetAssessmentPanel(true);

  ImGui::Separator();
  ImGui::Columns(2, nullptr, false);
  DrawCargoGuardPanel(true);
  ImGui::NextColumn();
  DrawTcZeroNodePanel(api, true);
  ImGui::Columns(1);

  ImGui::Separator();
  ImGui::Columns(2, nullptr, false);
  DrawLatestScansCompact(api, 6);
  ImGui::NextColumn();
  DrawShieldWatchCompact(api, 6);
  ImGui::Columns(1);

  ImGui::Separator();
  ImGui::Columns(2, nullptr, false);
  DrawEventsCompact(api, 5);
  ImGui::NextColumn();
  DrawAlertsCompact(api, 5);
  ImGui::Columns(1);

  ImGui::Separator();
  DrawAllianceActivityCompact(api, 5);
}

static void DrawMiningTab(const OverlayApiState& api)
{
  DrawCargoGuardPanel(false);
  ImGui::Separator();
  DrawTcZeroNodePanel(api, false);
}

static void DrawQuickScanTab(const OverlayApiState& api)
{
  if (!api.quick_scans.is_array() || api.quick_scans.empty()) {
    ImGui::TextDisabled("No quick scans stored yet.");
    return;
  }

  if (ImGui::BeginTable("quickscan_table", 5,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Seen");
    ImGui::TableSetupColumn("Owner");
    ImGui::TableSetupColumn("Level");
    ImGui::TableSetupColumn("Drydocks");
    ImGui::TableSetupColumn("Shield");
    ImGui::TableHeadersRow();
    for (const auto& row : api.quick_scans) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "captured_at").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::TextWrapped("%s", JsonText(row, "owner_name", JsonText(row, "owner_id", "unknown").c_str()).c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", JsonInt(row, "owner_level"));
      ImGui::TableSetColumnIndex(3);
      ImGui::Text("%lld", JsonInt(row, "num_drydocks"));
      ImGui::TableSetColumnIndex(4);
      ImGui::TextWrapped("%s", JsonText(row, "shield_expiry_time", "-").c_str());
    }
    ImGui::EndTable();
  }
}

static void DrawTargetTab()
{ DrawTargetAssessmentPanel(false); }

static void DrawIntelTab(const OverlayApiState& api)
{
  const auto& intel = api.intel;
  if (!intel.is_object()) {
    ImGui::TextDisabled("No overlay intel returned yet.");
    return;
  }

  const auto& targets = JsonArrayOrEmpty(intel, "recent_targets");
  ImGui::Text("Recent Targets");
  if (targets.empty()) {
    ImGui::TextDisabled("No tracked targets yet.");
  } else if (ImGui::BeginTable("recent_targets_table", 6,
                               ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Seen");
    ImGui::TableSetupColumn("Player");
    ImGui::TableSetupColumn("Level");
    ImGui::TableSetupColumn("Alliance");
    ImGui::TableSetupColumn("Shield");
    ImGui::TableSetupColumn("Hits");
    ImGui::TableHeadersRow();
    for (const auto& row : targets) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "last_seen_at").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::TextWrapped("%s", JsonText(row, "owner_name", JsonText(row, "owner_id", "unknown").c_str()).c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", JsonInt(row, "owner_level"));
      ImGui::TableSetColumnIndex(3);
      ImGui::TextWrapped("%s", JsonText(row, "owner_alliance_id", "-").c_str());
      ImGui::TableSetColumnIndex(4);
      ImGui::TextWrapped("%s", JsonText(row, "shield_expiry_time", "-").c_str());
      ImGui::TableSetColumnIndex(5);
      ImGui::Text("%lld", JsonInt(row, "sightings"));
    }
    ImGui::EndTable();
  }

  ImGui::Separator();
  const auto& shields = JsonArrayOrEmpty(intel, "shield_watch");
  ImGui::Text("Shield Watch");
  if (shields.empty()) {
    ImGui::TextDisabled("No shield timers stored.");
  } else if (ImGui::BeginTable("shield_watch_table", 4,
                               ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Expires");
    ImGui::TableSetupColumn("Owner");
    ImGui::TableSetupColumn("Level");
    ImGui::TableSetupColumn("Drydocks");
    ImGui::TableHeadersRow();
    for (const auto& row : shields) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "shield_expiry_time").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::TextWrapped("%s", JsonText(row, "owner_name", JsonText(row, "owner_id", "unknown").c_str()).c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", JsonInt(row, "owner_level"));
      ImGui::TableSetColumnIndex(3);
      ImGui::Text("%lld", JsonInt(row, "num_drydocks"));
    }
    ImGui::EndTable();
  }

  ImGui::Separator();
  const auto& battles = JsonArrayOrEmpty(intel, "battle_summary");
  ImGui::Text("Battle Summary");
  if (battles.empty()) {
    ImGui::TextDisabled("No battle summaries stored.");
  } else if (ImGui::BeginTable("battle_summary_table", 5,
                               ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Last");
    ImGui::TableSetupColumn("Attacker");
    ImGui::TableSetupColumn("Defender");
    ImGui::TableSetupColumn("Battles");
    ImGui::TableSetupColumn("Mining");
    ImGui::TableHeadersRow();
    for (const auto& row : battles) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "last_battle_at").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::TextWrapped("%s", JsonText(row, "attacker", "unknown").c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::TextWrapped("%s", JsonText(row, "defender", "unknown").c_str());
      ImGui::TableSetColumnIndex(3);
      ImGui::Text("%lld", JsonInt(row, "battles"));
      ImGui::TableSetColumnIndex(4);
      ImGui::Text("%lld", JsonInt(row, "mining_hits"));
    }
    ImGui::EndTable();
  }
}

static void DrawAllianceTab(const OverlayApiState& api)
{
  if (!api.alliance_activity.is_array() || api.alliance_activity.empty()) {
    ImGui::TextDisabled("No alliance activity captured yet.");
    ImGui::TextWrapped(
        "Open alliance member/starbase views in game. Protobuf captures will appear as snapshots until decoded.");
    return;
  }

  if (ImGui::BeginTable("alliance_activity_table", 6,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Alliance");
    ImGui::TableSetupColumn("Known");
    ImGui::TableSetupColumn("24h");
    ImGui::TableSetupColumn("3d");
    ImGui::TableSetupColumn("7d");
    ImGui::TableSetupColumn("Last Seen");
    ImGui::TableHeadersRow();
    for (const auto& row : api.alliance_activity) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped(
          "%s", JsonText(row, "alliance_tag",
                         JsonText(row, "alliance_name", JsonText(row, "alliance_key", "unknown").c_str()).c_str())
                    .c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::Text("%lld", JsonInt(row, "known_members"));
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", JsonInt(row, "seen_24h"));
      ImGui::TableSetColumnIndex(3);
      ImGui::Text("%lld", JsonInt(row, "seen_3d"));
      ImGui::TableSetColumnIndex(4);
      ImGui::Text("%lld", JsonInt(row, "seen_7d"));
      ImGui::TableSetColumnIndex(5);
      ImGui::TextWrapped("%s", JsonText(row, "last_seen_at", "-").c_str());
    }
    ImGui::EndTable();
  }
}

static const nlohmann::json& CrewRecommendationRows(const OverlayApiState& api)
{
  static const nlohmann::json empty = nlohmann::json::array();

  if (api.crew_recommendations.is_array())
    return api.crew_recommendations;
  if (api.crew_recommendations.is_object()) {
    if (api.crew_recommendations.contains("recommendations") && api.crew_recommendations["recommendations"].is_array())
      return api.crew_recommendations["recommendations"];
    if (api.crew_recommendations.contains("crews") && api.crew_recommendations["crews"].is_array())
      return api.crew_recommendations["crews"];
  }

  if (api.intel.is_object()) {
    if (api.intel.contains("crew_recommendations") && api.intel["crew_recommendations"].is_array())
      return api.intel["crew_recommendations"];
    if (api.intel.contains("crews") && api.intel["crews"].is_array())
      return api.intel["crews"];
  }

  return empty;
}

static void DrawCrewTab(const OverlayApiState& api)
{
  const auto& rows = CrewRecommendationRows(api);
  ImGui::Text("Crew Recommendations");
  ImGui::TextDisabled("MPC or battle-log crews can show here before we wire a safe preset-save call.");

  if (rows.empty()) {
    ImGui::Separator();
    ImGui::TextDisabled("No crew recommendations returned yet.");
    ImGui::TextWrapped(
        "Expected local API: /crew-recommendations returning an array, or an object with recommendations/crews.");
    return;
  }

  if (ImGui::BeginTable("crew_recommendations_table", 8,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Use");
    ImGui::TableSetupColumn("Ship");
    ImGui::TableSetupColumn("Captain");
    ImGui::TableSetupColumn("Bridge");
    ImGui::TableSetupColumn("Below Deck");
    ImGui::TableSetupColumn("Source");
    ImGui::TableSetupColumn("Slot");
    ImGui::TableSetupColumn("Actions");
    ImGui::TableHeadersRow();

    int rowIndex = 0;
    for (const auto& row : rows) {
      const auto captain       = row.contains("captain")
                                     ? JsonValueLabel(row["captain"])
                                     : JsonText(row, "captain_name", JsonText(row, "captain_id", "-").c_str());
      const auto bridge        = row.contains("bridge")            ? JsonListLabel(row["bridge"])
                                 : row.contains("bridge_officers") ? JsonListLabel(row["bridge_officers"])
                                                                   : JsonText(row, "bridge_text", "-");
      const auto belowDeck     = row.contains("below_deck")  ? JsonListLabel(row["below_deck"])
                                 : row.contains("belowDeck") ? JsonListLabel(row["belowDeck"])
                                                             : JsonText(row, "below_deck_text", "-");
      const auto overrideLabel = CrewOverrideLabel(row);
      const auto shareText     = CrewShareText(row, captain, bridge, belowDeck);

      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "use_case", JsonText(row, "target_type", "general").c_str()).c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::TextWrapped("%s", JsonText(row, "ship", JsonText(row, "ship_name", "-").c_str()).c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::TextWrapped("%s", captain.empty() ? "-" : captain.c_str());
      ImGui::TableSetColumnIndex(3);
      ImGui::TextWrapped("%s", bridge.empty() ? "-" : bridge.c_str());
      ImGui::TableSetColumnIndex(4);
      ImGui::TextWrapped("%s", belowDeck.empty() ? "-" : belowDeck.c_str());
      ImGui::TableSetColumnIndex(5);
      ImGui::TextWrapped("%s", JsonText(row, "source", JsonText(row, "source_name", "MPC").c_str()).c_str());
      ImGui::TableSetColumnIndex(6);
      ImGui::TextWrapped("%s", overrideLabel.c_str());
      ImGui::TableSetColumnIndex(7);
      ImGui::PushID(rowIndex++);
      if (ImGui::Button("Copy")) {
        ImGui::SetClipboardText(shareText.c_str());
        spdlog::info("[Overlay] Copied crew recommendation to clipboard");
      }
      ImGui::SameLine();
      if (ImGui::Button("JSON")) {
        const auto jsonText = row.dump();
        ImGui::SetClipboardText(jsonText.c_str());
        spdlog::info("[Overlay] Copied crew recommendation JSON to clipboard");
      }
      ImGui::PopID();
    }

    ImGui::EndTable();
  }
}

static void DrawEventsTab(const OverlayApiState& api)
{
  if (api.recommendations.is_object() && api.recommendations.contains("recommendations")
      && api.recommendations["recommendations"].is_array()) {
    ImGui::Text("Today");
    for (const auto& rec : api.recommendations["recommendations"]) {
      ImGui::BulletText("%s: %s", JsonText(rec, "title").c_str(), JsonText(rec, "reason").c_str());
    }
    ImGui::Separator();
  }

  ImGui::Text("Open Alerts");
  if (api.alerts.is_array() && !api.alerts.empty()) {
    for (const auto& alert : api.alerts) {
      ImGui::BulletText("[%lld] %s", JsonInt(alert, "severity"), JsonText(alert, "message").c_str());
    }
  } else {
    ImGui::TextDisabled("No open alerts.");
  }

  ImGui::Separator();
  ImGui::Text("Event Tracking");
  if (api.events.is_array() && ImGui::BeginTable("event_table", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders)) {
    ImGui::TableSetupColumn("Event");
    ImGui::TableSetupColumn("Members");
    ImGui::TableSetupColumn("Total");
    ImGui::TableSetupColumn("Top");
    ImGui::TableSetupColumn("Updated");
    ImGui::TableHeadersRow();
    for (const auto& row : api.events) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "name").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::Text("%lld", JsonInt(row, "member_count"));
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%lld", JsonInt(row, "total_score"));
      ImGui::TableSetColumnIndex(3);
      ImGui::Text("%lld", JsonInt(row, "top_score"));
      ImGui::TableSetColumnIndex(4);
      ImGui::TextWrapped("%s", JsonText(row, "last_progress_at", "-").c_str());
    }
    ImGui::EndTable();
  }
}

static void DrawNetworkTab(const OverlayApiState& api)
{
  const auto& packets = JsonArrayOrEmpty(api.intel, "network_packets");
  ImGui::Text("Stored Network Packets");
  if (packets.empty()) {
    ImGui::TextDisabled("No stored network packets yet.");
  } else if (ImGui::BeginTable("stored_network_table", 4,
                               ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Captured");
    ImGui::TableSetupColumn("Bytes");
    ImGui::TableSetupColumn("URL");
    ImGui::TableSetupColumn("Preview");
    ImGui::TableHeadersRow();
    for (const auto& row : packets) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextWrapped("%s", JsonText(row, "captured_at").c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::Text("%lld", JsonInt(row, "byte_len"));
      ImGui::TableSetColumnIndex(2);
      ImGui::TextWrapped("%s", JsonText(row, "url", "-").c_str());
      ImGui::TableSetColumnIndex(3);
      ImGui::TextWrapped("%s", JsonText(row, "payload_preview", "").c_str());
    }
    ImGui::EndTable();
  }

  ImGui::Separator();
  ImGui::Text("This Session - Mod Uploads");
  std::lock_guard<std::mutex> lock(g_NetworkHistoryMutex);
  if (g_NetworkHistory.empty()) {
    ImGui::TextDisabled("No in-process network history captured in this session.");
    return;
  }

  if (ImGui::BeginTable("network_table", 4,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupColumn("Time");
    ImGui::TableSetupColumn("Method");
    ImGui::TableSetupColumn("Status");
    ImGui::TableSetupColumn("URL");
    ImGui::TableHeadersRow();
    for (auto it = g_NetworkHistory.rbegin(); it != g_NetworkHistory.rend(); ++it) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::Text("%s", it->time.c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::Text("%s", it->method.c_str());
      ImGui::TableSetColumnIndex(2);
      ImGui::Text("%d", it->status);
      ImGui::TableSetColumnIndex(3);
      ImGui::TextWrapped("%s", it->url.c_str());
    }
    ImGui::EndTable();
  }
}

static void DrawStabilityTab(const OverlayApiState& api)
{
  ImGui::Columns(3, nullptr, false);
  DrawMetric("Target Reads", std::to_string(StabilityMetrics::TargetReads()));
  ImGui::NextColumn();
  DrawMetric("Valid Targets", std::to_string(StabilityMetrics::TargetValidReads()));
  ImGui::NextColumn();
  DrawMetric("Lost Targets", std::to_string(StabilityMetrics::TargetLostTransitions()));
  ImGui::NextColumn();
  DrawMetric("No Fleet ID", std::to_string(StabilityMetrics::TargetMissingFleetId()));
  ImGui::NextColumn();
  DrawMetric("Pending Fleet ID", std::to_string(StabilityMetrics::TargetPendingFleetId()));
  ImGui::NextColumn();
  DrawMetric("Last Target", std::to_string(StabilityMetrics::LastTargetFleetId()));
  ImGui::NextColumn();
  DrawMetric("Tracked Adds", std::to_string(StabilityMetrics::TrackedAdds()));
  ImGui::NextColumn();
  DrawMetric("Tracked Removes", std::to_string(StabilityMetrics::TrackedRemoves()));
  ImGui::NextColumn();
  DrawMetric("Liveness Max Ms", std::to_string(StabilityMetrics::MaxLivenessMs()));
  ImGui::Columns(1);

  ImGui::Separator();
  DrawHealthSummary(api);
}

static void DrawPrivateChatTab()
{
  const auto state = GetPrivateChatStatus();
  if (!state.dispatch_hook)
    ImGui::TextColored(ImVec4(1, 0.6f, 0.25f, 1), "PM protection incomplete: dispatch hook unavailable");
  if (state.account_id.empty())
    ImGui::TextUnformatted("Waiting for player account");
  if (state.storage_error)
    ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "Approval file could not be loaded or saved");
  ImGui::BeginDisabled(state.account_id.empty());
  bool enabled  = state.enabled;
  bool alliance = state.allow_alliance;
  bool block    = state.auto_block;
  bool changed  = ImGui::Checkbox("Filter private messages", &enabled);
  if (ImGui::RadioButton("Alliance + approved", alliance)) {
    alliance = true;
    changed  = true;
  }
  ImGui::SameLine();
  if (ImGui::RadioButton("Approved only", !alliance)) {
    alliance = false;
    changed  = true;
  }
  ImGui::BeginDisabled(!block && (!state.block_available || !enabled || (alliance && !state.roster_ready)));
  changed |= ImGui::Checkbox("Also block unapproved senders in game", &block);
  ImGui::EndDisabled();
  if (changed)
    SetPrivateChatOptions(enabled, alliance, block);
  if (!state.block_available)
    ImGui::TextDisabled("Game blocking unavailable");
  if (alliance) {
    if (state.roster_ready)
      ImGui::Text("Alliance members: %zu", state.member_count);
    else
      ImGui::TextColored(ImVec4(1, 0.7f, 0.25f, 1), "Alliance roster unavailable; only approved players are allowed");
  }
  if (!state.last_action.empty())
    ImGui::TextWrapped("%s", state.last_action.c_str());
  ImGui::Separator();
  static char player_id[257] = {};
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 110);
  ImGui::InputTextWithHint("##approved_player_id", "Player ID", player_id, sizeof(player_id));
  ImGui::SameLine();
  if (ImGui::Button("Approve player") && player_id[0]) {
    ApprovePrivateChatSender(player_id);
    player_id[0] = 0;
  }
  if (ImGui::TreeNode("Approved players")) {
    for (const auto& id : state.approved) {
      ImGui::PushID(id.c_str());
      if (ImGui::SmallButton("Remove"))
        RemovePrivateChatApproval(id);
      ImGui::SameLine();
      ImGui::TextWrapped("%s", id.c_str());
      ImGui::PopID();
    }
    ImGui::TreePop();
  }
  ImGui::EndDisabled();
  ImGui::Separator();
  ImGui::Text("Filtered messages (%zu)", state.filtered.size());
  ImGui::SameLine();
  if (ImGui::SmallButton("Clear review list"))
    ClearFilteredPrivateChat();
  if (ImGui::BeginTable("private_chat_review", 3,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY
                            | ImGuiTableFlags_Resizable,
                        ImVec2(0, ImGui::GetContentRegionAvail().y))) {
    ImGui::TableSetupColumn("Sender", ImGuiTableColumnFlags_WidthFixed, 190);
    ImGui::TableSetupColumn("Message", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed, 120);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    for (auto it = state.filtered.rbegin(); it != state.filtered.rend(); ++it) {
      const auto& entry = *it;
      ImGui::PushID(static_cast<int>(entry.sequence));
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextWrapped("%s", entry.sender_name.empty() ? "Unknown sender" : entry.sender_name.c_str());
      ImGui::TextWrapped("%s", entry.sender_id.c_str());
      ImGui::TableNextColumn();
      ImGui::TextWrapped("%s", entry.text.c_str());
      ImGui::TableNextColumn();
      const bool approved =
          std::find(state.approved.begin(), state.approved.end(), entry.sender_id) != state.approved.end();
      ImGui::BeginDisabled(entry.sender_id.empty() || approved || state.account_id.empty());
      if (ImGui::SmallButton("Approve"))
        ApprovePrivateChatSender(entry.sender_id);
      ImGui::BeginDisabled(!state.block_available || !state.enabled || (state.allow_alliance && !state.roster_ready));
      if (ImGui::SmallButton("Block in game"))
        QueuePrivateChatBlock(entry.sender_id);
      ImGui::EndDisabled();
      ImGui::EndDisabled();
      if (approved)
        ImGui::TextDisabled("Approved");
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

static void DrawOverlayWindow()
{
  OverlayApiState api;
  {
    std::lock_guard<std::mutex> lock(g_OverlayApiMutex);
    api = g_OverlayApi;
  }
  const auto now      = NowMs();
  const auto interval = api.last_error.empty() ? g_OverlayRefreshSeconds : std::max(30, g_OverlayRefreshSeconds);
  if (g_LastRefreshMs == 0 || now - g_LastRefreshMs > static_cast<int64_t>(interval) * 1000) {
    g_LastRefreshMs = now;
    RefreshOverlayApiAsync();
  }

  const auto display = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowSize(ImVec2(std::min(920.0f, display.x - 32), std::min(560.0f, display.y - 32)),
                           ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
  ImGui::Begin("STFC Alliance Intel", &g_ShowMenu, ImGuiWindowFlags_NoCollapse);
  ImGui::TextDisabled("Insert toggles this overlay. Data refreshes from 127.0.0.1:8787.");
  ImGui::SameLine();
  if (ImGui::Button("Refresh")) {
    g_LastRefreshMs = 0;
    RefreshOverlayApiAsync();
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(120);
  ImGui::SliderInt("Refresh sec", &g_OverlayRefreshSeconds, 2, 30);
  if (g_OverlayView != OverlayView::Native && !api.last_error.empty())
    ImGui::TextWrapped("%s", api.last_error.c_str());
  ImGui::Separator();

  if (ImGui::BeginTabBar("stfc_overlay_tabs")) {
    if (ImGui::BeginTabItem(std::string(Translate("Search")).c_str())) {
      SelectOverlayView(OverlayView::Native);
      static char question[501] = "";
      const auto search = GetGameSearchStatus();
      ImGui::BeginDisabled(search.busy);
      ImGui::SetNextItemWidth(-90.0f);
      const bool enter = ImGui::InputText("##game_search", question, sizeof(question), ImGuiInputTextFlags_EnterReturnsTrue);
      ImGui::SameLine();
      if ((ImGui::Button(std::string(Translate("Search")).c_str()) || enter) && question[0])
        RequestGameSearch(question);
      ImGui::EndDisabled();
      if (search.busy) {
        ImGui::TextWrapped("%s", search.progress.c_str());
        if (ImGui::Button(std::string(Translate("Cancel")).c_str()))
          CancelGameSearch();
      }
      if (!search.error.empty())
        ImGui::TextWrapped("%s", search.error.c_str());
      if (search.response.is_object()) {
        const auto answer = search.response.value("answer", std::string{});
        ImGui::TextWrapped("%s", answer.c_str());
        if (search.response.contains("tool_trace") && search.response["tool_trace"].is_array()) {
          ImGui::Separator();
          for (const auto& step : search.response["tool_trace"])
            if (step.is_object()) {
              const auto tool = step.value("tool", std::string{}), status = step.value("status", std::string{});
              ImGui::Text("%s: %s", tool.c_str(), status.c_str());
            }
        }
        if (search.response.contains("evidence") && ImGui::TreeNode(std::string(Translate("Observations")).c_str())) {
          const auto observations = search.response["evidence"].dump(2);
          ImGui::TextWrapped("%s", observations.c_str());
          ImGui::TreePop();
        }
      }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Strongholds")) {
      SelectOverlayView(OverlayView::Native);
      DrawStrongholdTab();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("PM Protection")) {
      SelectOverlayView(OverlayView::Native);
      DrawPrivateChatTab();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Overview")) {
      SelectOverlayView(OverlayView::Overview);
      DrawOverviewTab(api);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Quick Scans")) {
      SelectOverlayView(OverlayView::Scans);
      DrawQuickScanTab(api);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Target")) {
      SelectOverlayView(OverlayView::Native);
      DrawTargetTab();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Intel")) {
      SelectOverlayView(OverlayView::Intel);
      DrawIntelTab(api);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Alliance")) {
      SelectOverlayView(OverlayView::Alliance);
      DrawAllianceTab(api);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Crew")) {
      SelectOverlayView(OverlayView::Crew);
      DrawCrewTab(api);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Mining")) {
      SelectOverlayView(OverlayView::Mining);
      DrawMiningTab(api);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Events")) {
      SelectOverlayView(OverlayView::Events);
      DrawEventsTab(api);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Network")) {
      SelectOverlayView(OverlayView::Network);
      DrawNetworkTab(api);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Stability")) {
      SelectOverlayView(OverlayView::Native);
      DrawStabilityTab(api);
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }

  ImGui::End();
}

// --- Rendering & UI ---

LRESULT CALLBACK hkWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
  std::unique_lock lock(overlay_render_mutex);
  if (msg == WM_KEYDOWN && wParam == VK_INSERT) {
    if (!g_InsertWasDown) {
      g_ShowMenu = !g_ShowMenu;
      spdlog::info("[Overlay] Toggle via WndProc Insert: {}", g_ShowMenu ? "visible" : "hidden");
    }
    g_InsertWasDown = true;
    return 0;
  }
  if (msg == WM_KEYUP && wParam == VK_INSERT) {
    g_InsertWasDown = false;
    return 0;
  }
  if (g_ShowMenu && g_imGuiInitialized) {
    ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
    const auto& io       = ImGui::GetIO();
    const bool  mouse    = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST;
    const bool  keyboard = msg >= WM_KEYFIRST && msg <= WM_KEYLAST;
    if ((mouse && io.WantCaptureMouse) || (keyboard && io.WantCaptureKeyboard))
      return 0;
  }

  lock.unlock();
  if (g_OriginalWndProc)
    return CallWindowProc(g_OriginalWndProc, hWnd, msg, wParam, lParam);
  return DefWindowProc(hWnd, msg, wParam, lParam);
}

static void RenderPersonalOverlay(IDXGISwapChain* pSwapChain)
{
  {
    std::lock_guard      lock(overlay_render_mutex);
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(pSwapChain->GetDesc(&desc)) || desc.OutputWindow != g_hWindow)
      return;
    static bool initialization_failed = false;
    if (initialization_failed)
      return;
    if (!g_imGuiInitialized) {
      if (FAILED(pSwapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_pd3dDevice))))
        return;
      g_pd3dDevice->GetImmediateContext(&g_pd3dDeviceContext);
      ImGui::CreateContext();
      const bool win32 = ImGui_ImplWin32_Init(g_hWindow);
      const bool dx11  = ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);
      if (!win32 || !dx11) {
        initialization_failed = true;
        if (dx11)
          ImGui_ImplDX11_Shutdown();
        if (win32)
          ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        spdlog::error("[Overlay] Renderer initialization failed; no retries this session");
        return;
      }
      SetLastError(0);
      g_OriginalWndProc =
          reinterpret_cast<WNDPROC>(SetWindowLongPtr(g_hWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(hkWndProc)));
      if (!g_OriginalWndProc && GetLastError() != 0) {
        initialization_failed = true;
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        spdlog::error("[Overlay] Window input hook failed; no retries this session");
        return;
      }
      g_imGuiInitialized = true;
      spdlog::info("[Overlay] ImGui ready; Insert toggles the personal overlay");
    }
    PollOverlayHotkey();
    if (g_ShowMenu) {
      if (!g_mainRenderTargetView)
        CreateOverlayRenderTarget(pSwapChain);
      if (g_mainRenderTargetView) {
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        DrawOverlayWindow();
        ImGui::Render();
        ID3D11RenderTargetView* previous = nullptr;
        ID3D11DepthStencilView* depth    = nullptr;
        g_pd3dDeviceContext->OMGetRenderTargets(1, &previous, &depth);
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_pd3dDeviceContext->OMSetRenderTargets(1, &previous, depth);
        if (previous)
          previous->Release();
        if (depth)
          depth->Release();
      }
    }
  }
  return;
}
HRESULT STDMETHODCALLTYPE hkPresent(auto next, IDXGISwapChain* swap, UINT interval, UINT flags)
{
  RenderPersonalOverlay(swap);
  return next(swap, interval, flags);
}
HRESULT STDMETHODCALLTYPE hkResize(auto next, IDXGISwapChain* swap, UINT count, UINT width, UINT height,
                                   DXGI_FORMAT format, UINT flags)
{
  std::lock_guard      lock(overlay_render_mutex);
  DXGI_SWAP_CHAIN_DESC desc{};
  if (SUCCEEDED(swap->GetDesc(&desc)) && desc.OutputWindow == g_hWindow && g_mainRenderTargetView) {
    g_mainRenderTargetView->Release();
    g_mainRenderTargetView = nullptr;
  }
  return next(swap, count, width, height, format, flags);
}

bool InstallOverlayHook()
{
  HWND targetWindow = OverlayGameWindow();
  if (!targetWindow) {
    spdlog::warn("[Overlay] Could not find game window; overlay hook skipped");
    return false;
  }

  DXGI_SWAP_CHAIN_DESC sd{};
  sd.BufferCount       = 1;
  sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.BufferUsage       = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.OutputWindow      = targetWindow;
  sd.SampleDesc.Count  = 1;
  sd.Windowed          = TRUE;
  sd.SwapEffect        = DXGI_SWAP_EFFECT_DISCARD;

  ID3D11Device*     pDevice = nullptr;
  IDXGISwapChain*   pSwap   = nullptr;
  D3D_FEATURE_LEVEL fl{};

  HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                             D3D11_SDK_VERSION, &sd, &pSwap, &pDevice, &fl, nullptr);

  if (FAILED(hr)) {
    spdlog::warn("[Overlay] D3D11CreateDeviceAndSwapChain failed: 0x{:08X}", static_cast<unsigned>(hr));
    return false;
  }

  void** vtable = *reinterpret_cast<void***>(pSwap);

  void* pPresentTarget = vtable[8];
  void* pResizeTarget  = vtable[13];
  g_hWindow            = targetWindow;

  if (pSwap)
    pSwap->Release();
  if (pDevice)
    pDevice->Release();

  il2cpp::HookSet hooks("PersonalOverlay");
  IL2CPP_STAGE_AT(hooks, pPresentTarget, hkPresent);
  IL2CPP_STAGE_AT(hooks, pResizeTarget, hkResize);
  const bool installed = hooks.Commit();
  if (installed)
    spdlog::info("[Overlay] Present/resize hooks installed; Insert toggles personal tabs");
  return installed;
}

static HWND OverlayGameWindow()
{
  const auto process = GetCurrentProcessId();
  for (auto hwnd = GetTopWindow(nullptr); hwnd; hwnd = GetNextWindow(hwnd, GW_HWNDNEXT)) {
    DWORD owner = 0;
    GetWindowThreadProcessId(hwnd, &owner);
    if (owner == process && !GetWindow(hwnd, GW_OWNER) && IsWindowVisible(hwnd)) {
      char class_name[128]{};
      GetClassNameA(hwnd, class_name, sizeof(class_name));
      if (std::string_view(class_name) == "UnityWndClass")
        return hwnd;
    }
  }
  return nullptr;
}

void PersonalOverlayFrame()
{
  static bool attempted = false;
  if (attempted || !OverlayGameWindow())
    return;
  attempted = true;
  InstallOverlayHook();
}
#endif
