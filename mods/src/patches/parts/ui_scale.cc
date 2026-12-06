#include "errormsg.h"
#include <config.h>

#include <il2cpp/il2cpp_helper.h>

#include <prime/CanvasScaler.h>
#include <prime/ScreenManager.h>
#include <prime/Transform.h>

#include <spdlog/spdlog.h>
#include <spud/detour.h>

#include <prime/Vector3.h>
#include <str_utils.h>

bool TryScaleObjectViewerCanvas(CanvasController* controller, float ui_scale_viewer)
{
  if (controller == nullptr || ui_scale_viewer == 0.0f) {
    return true;
  }

#if _WIN32
  __try {
#endif
    auto name = controller->name;
    constexpr int targetLength = 27;
    const wchar_t* targetName = L"ObjectViewerTemplate_Canvas";
    if (name == nullptr || name->length != targetLength) {
      return true;
    }

    for (int i = 0; i < targetLength; ++i) {
      if (name->chars[i] != targetName[i]) {
        return true;
      }
    }

    auto transform = controller->transform;
    if (transform == nullptr) {
      return true;
    }

    Vector3 localScale{ui_scale_viewer, ui_scale_viewer, ui_scale_viewer};
    transform->localScale = &localScale;
    return true;
#if _WIN32
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
#endif
}

void ScreenManager_UpdateCanvasRootScaleFactor_Hook(auto original, ScreenManager* _this)
{
  original(_this);

  #if _WIN32
  static auto cursor = LoadCursor(NULL, IDC_ARROW);
  if (!Config::Get().allow_cursor) {
    SetCursor(cursor);
    ClipCursor(nullptr); // free cursor from any Unity clipping
  }
  #endif

  if (Config::Get().ui_scale != 0.0f) {
    static auto get_height_method = il2cpp_resolve_icall_typed<int()>("UnityEngine.Screen::get_height()");
    static auto get_width_method  = il2cpp_resolve_icall_typed<int()>("UnityEngine.Screen::get_width()");

    static auto ref_height = 1080;
    static auto ref_width  = 1920;

    auto scr_height = (float)get_height_method();
    auto scr_width  = (float)get_width_method();
    auto dpi        = Config::GetDPI();

    auto adjustedFactor = scr_height / (float)ref_height;

    if (!Config::Get().adjust_scale_res) {
      adjustedFactor = 1.0f;
    }

    auto n = (Config::Get().ui_scale * adjustedFactor * dpi);
    if (isnan(n)) {
      n = 1.0f;
    }
    n = std::clamp(n, 0.1f, 5.0f);

    _this->m_canvasRootScaler->scaleFactor = n;
  }
}

void CanvasController_Show(auto original, CanvasController* _this, int desiredEntryPoint, bool instant)
{
  original(_this, desiredEntryPoint, instant);

  static bool warned = false;
  if (!TryScaleObjectViewerCanvas(_this, Config::Get().ui_scale_viewer) && !warned) {
    warned = true;
    spdlog::warn("[UI] Skipped object viewer scaling after an unsafe CanvasController object");
  }
}

void InstallUiScaleHooks()
{
  auto screen_manager_helper = il2cpp_get_class_helper("Assembly-CSharp", "Digit.Client.UI", "ScreenManager");
  if (!screen_manager_helper.isValidHelper()) {
    ErrorMsg::MissingHelper("UI", "ScreenManager");
  } else {
    auto ptr_update_scale = screen_manager_helper.GetMethod("UpdateCanvasRootScaleFactor");
    if (ptr_update_scale == nullptr) {
      ErrorMsg::MissingMethod("ScreenManager", "UpdateCanvasRootScaleFactor");
    } else {
      SPUD_STATIC_DETOUR(ptr_update_scale, ScreenManager_UpdateCanvasRootScaleFactor_Hook);
    }
  }

  spdlog::info("[UI] Object viewer scale hook disabled; CanvasController.Show detour is unsafe on this game build");

  Config::RefreshDPI();
}
