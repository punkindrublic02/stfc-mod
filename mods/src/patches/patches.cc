#if _WIN32
  // WIN32_LEAN_AND_MEAN prevents Windows.h from including old winsock.h
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <Windows.h>
  #pragma comment(lib, "ws2_32.lib")
#endif

#include "patches.h"
#include "EnumDumper.h"
#include "automation.h"
#include "file.h"
#include "python_bridge.h"
#include "str_utils.h"
#include "version.h"
#include <Python.h>
#include <il2cpp/il2cpp-functions.h>
#include <il2cpp/il2cpp_helper.h>
#include <iostream>
#include <algorithm>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <spud/detour.h>
#include <chrono>
#include <thread>

// Forward declarations for patch installers
void InstallUiScaleHooks();
void InstallZoomHooks();
void InstallBuffFixHooks();
#if _WIN32
void InstallFreeResizeHooks();
#endif
void InstallToastBannerHooks();
void InstallPanHooks();
void InstallImproveResponsivenessHooks();
void InstallHotkeyHooks();
void InstallGiftsBulkClaimHooks();
void InstallFocusSearchHooks();
void InstallTestPatches();
void InstallMiscPatches();
void InstallChatPatches();
void InstallResolutionListFix();
void InstallTempCrashFixes();
void InstallSyncPatches();
void InstallObjectTrackers();
bool InstallSystemScanHooks();
bool InstallOverlayHook();
void InstallFleetAutomationHooks();
void InstallMiningAutomationHooks();
void InstallDailyAutomationHooks();

static void InstallOverlayHooks()
{
  if (!InstallOverlayHook()) {
    spdlog::warn("Overlay hook was not installed");
  }
}

// External function from python_bridge.cc
void PythonSenderThread(SOCKET sock);

// --- Bridge Initialization Logic ---
void StartPythonBridge()
{
  std::thread([]() {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
      spdlog::error("[Bridge] WSAStartup failed.");
      return;
    }

    sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(8094); // Node.js TCP Port
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    int retry_seconds = 1;
    while (true) {
      SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
      if (sock == INVALID_SOCKET) {
        spdlog::error("[Bridge] Socket creation failed: {}", WSAGetLastError());
        std::this_thread::sleep_for(std::chrono::seconds(retry_seconds));
        retry_seconds = std::min(retry_seconds * 2, 30);
        continue;
      }

      spdlog::info("[Bridge] Connecting to backend at 127.0.0.1:8094...");
      if (connect(sock, (sockaddr*)&addr, sizeof(addr)) == 0) {
        spdlog::info("[Bridge] Connected. Starting sender thread.");
        retry_seconds = 1;
        PythonSenderThread(sock);
        spdlog::warn("[Bridge] Sender stopped. Reconnecting in {} second(s).", retry_seconds);
      } else {
        spdlog::warn("[Bridge] Connection failed: {}. Retrying in {} second(s).", WSAGetLastError(), retry_seconds);
      }

      closesocket(sock);
      std::this_thread::sleep_for(std::chrono::seconds(retry_seconds));
      retry_seconds = std::min(retry_seconds * 2, 30);
    }
  }).detach();
}

// Helper to create the debug console window
void CreateConsole()
{
#if _WIN32
  if (AllocConsole()) {
    FILE* fp;
    freopen_s(&fp, "CONOUT$", "w", stdout);
    freopen_s(&fp, "CONOUT$", "w", stderr);
    freopen_s(&fp, "CONIN$", "r", stdin);
    SetConsoleTitleA("STFC Community Patch - Debug Console");
    printf("DEBUG CONSOLE INITIALIZED\n");
  }
#endif
}

struct PatchEntry {
  const char* name;
  void (*install)();
  bool* enabled;
};

// Hook for il2cpp_init
__int64 il2cpp_init_hook(auto original, const char* domain_name)
{
  File::Init();
  static auto& cfg = Config::Get();

#if _WIN32
  if (File::hasDebug() || File::hasTrace()) {
    CreateConsole();
  }
#endif

  auto file_logger  = spdlog::basic_logger_mt("default", File::Log(), true);
  auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
  file_logger->sinks().push_back(console_sink);
  spdlog::set_default_logger(file_logger);
  spdlog::flush_on(spdlog::level::info);

  spdlog::set_level(File::hasTrace() ? spdlog::level::trace
                                     : (File::hasDebug() ? spdlog::level::debug : spdlog::level::info));

  spdlog::info("====================================================");
  spdlog::info("Initializing STFC Community Patch Bridge");
  spdlog::info("====================================================");

  // 5. Call the original game init
  auto r = original(domain_name);

  // --- Start the Data Bridge ---
  StartPythonBridge();

  // 6. Apply Patches
  const PatchEntry patches[] = {
      {"UiScaleHooks", InstallUiScaleHooks, &cfg.installUiScaleHooks},
      {"ZoomHooks", InstallZoomHooks, &cfg.installZoomHooks},
      {"BuffFixHooks", InstallBuffFixHooks, &cfg.installBuffFixHooks},
      {"ToastBannerHooks", InstallToastBannerHooks, &cfg.installToastBannerHooks},
      {"PanHooks", InstallPanHooks, &cfg.installPanHooks},
      {"ImproveResponsivenessHooks", InstallImproveResponsivenessHooks, &cfg.installImproveResponsivenessHooks},
      {"HotkeyHooks", InstallHotkeyHooks, &cfg.installHotkeyHooks},
      {"GiftsBulkClaimHooks", InstallGiftsBulkClaimHooks, &cfg.installGiftsBulkClaimHooks},
      {"FocusSearchHooks", InstallFocusSearchHooks, &cfg.installFocusSearchHooks},
#if _WIN32
      {"FreeResizeHooks", InstallFreeResizeHooks, &cfg.installFreeResizeHooks},
#endif
      {"TempCrashFixes", InstallTempCrashFixes, &cfg.installTempCrashFixes},
      {"MiscPatches", InstallMiscPatches, &cfg.installMiscPatches},
      {"ChatPatches", InstallChatPatches, &cfg.installChatPatches},
      {"SyncPatches", InstallSyncPatches, &cfg.installSyncPatches},
      {"ObjectTracker", InstallObjectTrackers, &cfg.installObjectTracker},
      {"OverlayHooks", InstallOverlayHooks, &cfg.installOverlayHooks},
      {"FleetAutomation", InstallFleetAutomationHooks, &cfg.installFleetAutomation},
      {"MiningAutomation", InstallMiningAutomationHooks, &cfg.installMiningAutomation},
      {"DailyAutomation", InstallDailyAutomationHooks, &cfg.installDailyAutomation}};

  int    patch_count = 0;
  size_t patch_total = sizeof(patches) / sizeof(patches[0]);

  for (const auto& patch : patches) {
    patch_count++;
    bool enabled = (patch.enabled == nullptr) || *patch.enabled;
    if (enabled) {
      spdlog::info("[{}/{}] Patching: {}", patch_count, patch_total, patch.name);
      spdlog::default_logger()->flush();
      patch.install();
      spdlog::info("[{}/{}] Installed: {}", patch_count, patch_total, patch.name);
    } else {
      spdlog::info("[{}/{}] Skipping disabled patch: {}", patch_count, patch_total, patch.name);
    }
  }

  spdlog::info("Initialization Complete.");
  return r;
}

void ApplyPatches()
{

#ifdef _WIN32
  HMODULE assembly = GetModuleHandleA("GameAssembly.dll");
  if (!assembly)
    assembly = LoadLibraryA("GameAssembly.dll");

  if (!assembly) {
    // If this fails, the game hasn't loaded its core DLL yet
    return;
  }

  auto n = GetProcAddress(assembly, "il2cpp_init");

  // --- ADD THIS SAFETY CHECK ---
  if (n == nullptr) {
    // This would cause the 0xFF...FF crash if passed to SPUD
    return;
  }



  spdlog::info("[System] Found il2cpp_init at {:p}", (void*)n);
  spdlog::info("Installing GameServerModelRegistry_ProcessResultInternal");
  spdlog::info("Installing GameServerModelRegistry_ParseBinaryObjectsHelper");
  spdlog::info("Installing GetResolutions_Hook");
  spdlog::info("Installing SetActive_hook");
  SPUD_STATIC_DETOUR(n, il2cpp_init_hook);

#endif
}
