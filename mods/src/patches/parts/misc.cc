#include "config.h"
#include "errormsg.h"

#include <prime/BundleDataWidget.h>
#include <prime/ClientModifierType.h>
#include <prime/Hub.h>
#include <prime/IList.h>
#include <prime/InventoryForPopup.h>
#include <prime/ShopSummaryDirector.h>

#include <il2cpp/il2cpp_helper.h>

#include <spud/detour.h>
#include <spdlog/spdlog.h>

#if _WIN32
#include <Windows.h>
#endif

#include <algorithm>
#include <prime/ActionQueueManager.h>
#include <prime/InterstitialViewController.h>

int64_t InventoryForPopup_set_MaxItemsToUse(auto original, InventoryForPopup* a1, int64_t a2)
{
  if (a1->IsDonationUse && a2 == 50 && Config::Get().extend_donation_slider) {
    const auto max = Config::Get().extend_donation_max;
    if (max > 0) {
      a2 = max;
    } else {
      return -1;
    }
  }

  int64_t standard = original(a1, a2);
  return standard;
}

void BundleDataWidget_OnActionButtonPressedCallback(auto original, BundleDataWidget* _this)
{
  if (_this->CurrentState & BundleDataWidget::ItemState::CooldownTimerOn) {
    _this->AuxViewButtonPressedHandler();
  } else {
    original(_this);
  }
}

void HideHudPromotionSaleElement(void* hudPromotion, const char* reason)
{
  if (!Config::Get().suppress_sale_popups || hudPromotion == nullptr) {
    return;
  }

  static auto hudPromotionHelper =
      il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.HUD", "HudPromotionLoadAndShow");
  if (!hudPromotionHelper.isValidHelper()) {
    return;
  }

  static auto saleElementField = hudPromotionHelper.GetField("_saleElement");
  static bool warnedMissingField = false;
  if (!saleElementField.isValidHelper()) {
    if (!warnedMissingField) {
      warnedMissingField = true;
      spdlog::warn("[UI] Cannot hide HUD sale element; _saleElement field was not found");
    }
    return;
  }

  auto* saleElement = *(Il2CppObject**)((ptrdiff_t)hudPromotion + saleElementField.offset());
  if (saleElement == nullptr) {
    return;
  }

  auto* saleClass = il2cpp_object_get_class(saleElement);
  if (saleClass == nullptr) {
    return;
  }

  bool hidden = false;

  auto behaviourHelper = IL2CppClassHelper(saleClass).GetParent("Behaviour");
  if (behaviourHelper.isValidHelper()) {
    auto enabledProperty = behaviourHelper.GetProperty("enabled");
    if (enabledProperty.isValidHelper()) {
      bool enabled = false;
      enabledProperty.SetRaw(saleElement, enabled);
      hidden = true;
    }
  }

  if (!hidden) {
    auto widgetHelper = IL2CppClassHelper(saleClass).GetParent("Widget`1");
    if (widgetHelper.isValidHelper()) {
      auto enabledProperty = widgetHelper.GetProperty("enabled");
      if (enabledProperty.isValidHelper()) {
        bool enabled = false;
        enabledProperty.SetRaw(saleElement, enabled);
        hidden = true;
      }
    }
  }

  static uint32_t hideCount = 0;
  ++hideCount;
  if (hidden) {
    if (hideCount == 1 || hideCount % 10 == 0) {
      spdlog::info("[UI] Hid HUD sale element via {} #{}", reason, hideCount);
    }
  } else if (hideCount == 1) {
    spdlog::warn("[UI] Found HUD sale element but could not disable it; class={}", saleClass->name);
  }
}

void HudPromotionLoadAndShow_SetupContext(auto original, void* _this)
{
  original(_this);
  HideHudPromotionSaleElement(_this, "SetupContext");
}

void HudPromotionLoadAndShow_HandleSaleReactiveEvent(auto original, void* _this, int dirtyFlags)
{
  original(_this, dirtyFlags);
  HideHudPromotionSaleElement(_this, "HandleSaleReactiveEvent");
}

void HudPromotionLoadAndShow_OnBundleListChanged(auto original, void* _this)
{
  original(_this);
  HideHudPromotionSaleElement(_this, "OnBundleListChanged");
}

void HudPromotionLoadAndShow_OnBundlesStateChanged(auto original, void* _this, void* bundles)
{
  original(_this, bundles);
  HideHudPromotionSaleElement(_this, "OnBundlesStateChanged");
}

void InstallMiscPatches()
{
  auto h = il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.Inventories", "InventoryForPopup");
  if (!h.isValidHelper()) {
    ErrorMsg::MissingHelper("Digit.Prime.Inventories", "InventoryForPopup");
  } else {
    auto ptr = h.GetMethod("set_MaxItemsToUse");
    if (!ptr) {
      ErrorMsg::MissingMethod("InventoryForPopup", "set_MaxItemsToUse");
    } else {
      SPUD_STATIC_DETOUR(ptr, InventoryForPopup_set_MaxItemsToUse);
    }
  }

  auto bundle_data_widget = il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.Shop", "BundleDataWidget");
  if (!bundle_data_widget.isValidHelper()) {
    ErrorMsg::MissingHelper("Digit.Prime.Shop", "BundleDataWidget");
  } else {
    auto ptr = bundle_data_widget.GetMethod("OnActionButtonPressedCallback");
    if (!ptr) {
      ErrorMsg::MissingMethod("BundleDataWidget", "OnActionButtonPressedCallback");
    } else
      SPUD_STATIC_DETOUR(ptr, BundleDataWidget_OnActionButtonPressedCallback);
  }

  auto hud_promotion = il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.HUD", "HudPromotionLoadAndShow");
  if (!hud_promotion.isValidHelper()) {
    spdlog::debug("Optional hook helper not found: Digit.Prime.HUD.HudPromotionLoadAndShow");
  } else {
    auto setup_context = hud_promotion.GetMethod("SetupContext");
    if (!setup_context) {
      spdlog::debug("Optional hook method not found: HudPromotionLoadAndShow->SetupContext");
    } else {
      SPUD_STATIC_DETOUR(setup_context, HudPromotionLoadAndShow_SetupContext);
      spdlog::info("[UI] HUD sale element hider installed on SetupContext");
    }

    auto handle_sale = hud_promotion.GetMethod("HandleSaleReactiveEvent");
    if (!handle_sale) {
      spdlog::debug("Optional hook method not found: HudPromotionLoadAndShow->HandleSaleReactiveEvent");
    } else {
      SPUD_STATIC_DETOUR(handle_sale, HudPromotionLoadAndShow_HandleSaleReactiveEvent);
      spdlog::info("[UI] HUD sale element hider installed on HandleSaleReactiveEvent");
    }

    auto bundle_list_changed = hud_promotion.GetMethod("OnBundleListChanged");
    if (!bundle_list_changed) {
      spdlog::debug("Optional hook method not found: HudPromotionLoadAndShow->OnBundleListChanged");
    } else {
      SPUD_STATIC_DETOUR(bundle_list_changed, HudPromotionLoadAndShow_OnBundleListChanged);
      spdlog::info("[UI] HUD sale element hider installed on OnBundleListChanged");
    }

    auto bundles_state_changed = hud_promotion.GetMethod("OnBundlesStateChanged");
    if (!bundles_state_changed) {
      spdlog::debug("Optional hook method not found: HudPromotionLoadAndShow->OnBundlesStateChanged");
    } else {
      SPUD_STATIC_DETOUR(bundles_state_changed, HudPromotionLoadAndShow_OnBundlesStateChanged);
      spdlog::info("[UI] HUD sale element hider installed on OnBundlesStateChanged");
    }
  }
}

struct Resolution {
  int m_Width;
  int m_Height;
  int m_RefreshRate;

  bool operator==(const Resolution& other) const
  {
    return this->m_Height == other.m_Height && this->m_Width == other.m_Width;
  }
};

struct ResolutionArray {
  Il2CppObject obj;
  void*        bounds;
  size_t       maxlength;
  Resolution   data[1];
};

ResolutionArray* GetResolutions_Hook(auto original)
{
  auto resolutions = original();

#if _WIN32
  // Modify
  auto screenWidth  = GetSystemMetrics(SM_CXSCREEN);
  auto screenHeight = GetSystemMetrics(SM_CYSCREEN);

  int targetRefreshRate = 0;
  for (int i = 0; i < resolutions->maxlength; ++i) {
    auto ores = resolutions->data[i];
    if (ores.m_Width == screenWidth && ores.m_Height == screenHeight) {
      targetRefreshRate = std::max(ores.m_RefreshRate, targetRefreshRate);
    }
  }

  std::vector<Resolution> res;
  for (int i = 0; i < resolutions->maxlength; ++i) {
    if (Config::Get().show_all_resolutions)
      resolutions->data[i].m_RefreshRate = targetRefreshRate;

    auto ores = resolutions->data[i];
    if (Config::Get().show_all_resolutions || (ores.m_RefreshRate == targetRefreshRate || targetRefreshRate == 0)) {
      res.push_back(ores);
    }
  }

  res.erase(unique(res.begin(), res.end()), res.end());

  int i = 0;
  for (const auto& resultRes : res) {
    resolutions->data[i] = resultRes;
    ++i;
  }
  resolutions->maxlength = res.size();
#endif

  return resolutions;
}

void InstallResolutionListFix()
{
  return;
}

IList* ExtractBuffsOfType_Hook(auto original, ClientModifierType modifier, IList* list)
{
  if (list) {
    for (int i = 0; i < list->Count; ++i) {
      auto item = list->Get(i);
      if (item == 0) {
        return nullptr;
      }
    }
  }
  return original(modifier, list);
}

bool ShouldShowRevealHook(auto original, void* _this, bool ignore)
{
  auto result = original(_this, ignore);
  if (Config::Get().always_skip_reveal_sequence) {
    return false;
  }
  return result;
}

struct ShopCategory {
public:
  __declspec(property(get = __get__flagValue)) int Value;

private:
  static IL2CppClassHelper& get_class_helper()
  {
    static auto class_helper =
        il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.Prime.Shop", "ShopCategory");
    return class_helper;
  }

public:
  int __get__flagValue()
  {
    static auto field = get_class_helper().GetProperty("Value");
    return *field.GetUnboxedSelf<int>(this);
  }
};

struct CurrencyType {
public:
  __declspec(property(get = __get__flagValue)) int Value;
  //

private:
  static IL2CppClassHelper& get_class_helper()
  {
    static auto class_helper =
        il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.PrimePlatform.Content", "CurrencyType");
    return class_helper;
  }

public:
  int __get__flagValue()
  {
    static auto field = get_class_helper().GetProperty("Value");
    return *field.GetUnboxedSelf<int>(this);
  }
};

struct BundleGroupConfig {
public:
  __declspec(property(get = __get__category)) int _category;
  __declspec(property(get = __get__currency)) int _currency;

private:
  static IL2CppClassHelper& get_class_helper()
  {
    static auto class_helper = il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.Shop", "BundleGroupConfig");
    return class_helper;
  }

public:
  int __get__category()
  {
    static auto field = get_class_helper().GetField("_category");
    return *(int*)((ptrdiff_t)this + field.offset());
  }

  int __get__currency()
  {
    static auto field = get_class_helper().GetField("_currency");
    return *(int*)((ptrdiff_t)this + field.offset());
  }
};

class ShopSectionContext
{
public:
  __declspec(property(get = __get__bundleConfig)) BundleGroupConfig* _bundleConfig;

private:
  static IL2CppClassHelper& get_class_helper()
  {
    static auto class_helper = il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.Shop", "ShopSectionContext");
    return class_helper;
  }

public:
  BundleGroupConfig* __get__bundleConfig()
  {
    static auto field = get_class_helper().GetProperty("BundleGroup");
    return field.GetRaw<BundleGroupConfig>(this);
  }
};

bool isFirstInterstitial = true;

bool IsSafeGameplaySectionForSaleInterstitialSuppression()
{
  auto* section_manager = Hub::get_SectionManager();
  if (section_manager == nullptr) {
    return false;
  }

  const auto current_section = section_manager->CurrentSection;
  return current_section == SectionID::Navigation_Galaxy || current_section == SectionID::Navigation_System
         || current_section == SectionID::Starbase_Interior || current_section == SectionID::Starbase_Exterior
         || current_section == SectionID::OnScreen_Station || current_section == SectionID::OnScreen_Self
         || current_section == SectionID::Shop || current_section == SectionID::Shop_Bundle_List
         || current_section == SectionID::Shop_List || current_section == SectionID::Shop_Showcase
         || current_section == SectionID::Shop_Summary || current_section == SectionID::Interstitial;
}

void InterstitialViewController_AboutToShow(auto original, InterstitialViewController* _this)
{
  auto& config = Config::Get();
  if (_this == nullptr) {
    original(_this);
    return;
  }

  static uint32_t interstitialCount = 0;
  ++interstitialCount;

  const bool firstInterstitial = isFirstInterstitial;
  isFirstInterstitial          = false;

  if (config.disable_first_popup && firstInterstitial) {
    isFirstInterstitial = false;
    spdlog::info("[UI] Suppressed first interstitial popup");
    _this->CloseWhenReady();
    return;
  }

  if (config.suppress_sale_popups && !firstInterstitial && IsSafeGameplaySectionForSaleInterstitialSuppression()) {
    spdlog::info("[UI] Suppressed sale/shop interstitial popup #{}", interstitialCount);
    _this->CloseWhenReady();
    return;
  }

  int currentSection = 0;
  if (auto* section_manager = Hub::get_SectionManager(); section_manager != nullptr) {
    currentSection = static_cast<int>(section_manager->CurrentSection);
  }
  spdlog::debug("[UI] Allowing interstitial popup #{} section={}", interstitialCount, currentSection);
  original(_this);
}

void ActionQueueManager_AddActionToQueue(auto original, ActionQueueManager* _this, long fleet_id)
{
  spdlog::warn("ActionQueueManager_AddActionToQueue({})", fleet_id);
  original(_this, fleet_id);
}

//   const auto section_data = Hub::get_SectionManager()->_sectionStorage->GetState(sectionID);

void InstallTempCrashFixes()
{
  auto BuffService_helper =
      il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.PrimeServer.Services", "BuffService");
  if (!BuffService_helper.isValidHelper()) {
    ErrorMsg::MissingHelper("Services", "BuffService");
  } else {
    auto ptr_extract_buffs_of_type = BuffService_helper.GetMethod("ExtractBuffsOfType");
    if (ptr_extract_buffs_of_type == nullptr) {
      ErrorMsg::MissingMethod("BuffService", "ExtractBuffsOfType");
    } else {
      SPUD_STATIC_DETOUR(ptr_extract_buffs_of_type, ExtractBuffsOfType_Hook);
    }
  }

  auto shop_scene_manager = il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.Shop", "ShopSceneManager");
  if (!shop_scene_manager.isValidHelper()) {
    ErrorMsg::MissingHelper("Shop", "ShopSceneManager");
  } else {
    auto reveal_show = shop_scene_manager.GetMethod("ShouldShowRevealSequence");
    if (reveal_show == nullptr) {
      ErrorMsg::MissingMethod("ShopSceneManager", "ShouldShowRevealSequence");
    } else {
      SPUD_STATIC_DETOUR(reveal_show, ShouldShowRevealHook);
    }
  }

  static auto interstitial_controller =
      il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.Interstitial", "InterstitialViewController");
  if (!interstitial_controller.isValidHelper()) {
    ErrorMsg::MissingHelper("Interstitial", "InterstitialViewController");
  } else {
    auto interstitial_show = interstitial_controller.GetMethod("AboutToShow");
    if (interstitial_show == nullptr) {
      ErrorMsg::MissingMethod("InterstitialViewController", "AboutToShow");
    } else {
      SPUD_STATIC_DETOUR(interstitial_show, InterstitialViewController_AboutToShow);
    }
  }

  static auto actionqueue_manager =
      il2cpp_get_class_helper("Assembly-CSharp", "Prime.ActionQueue", "ActionQueueManager");
  if (!actionqueue_manager.isValidHelper()) {
    ErrorMsg::MissingHelper("ActionQueue", "ActionQueueMaanger");
  } else {
    auto addtoqueue_method = actionqueue_manager.GetMethod("AddActionToQueue");
    if (addtoqueue_method == nullptr) {
      ErrorMsg::MissingMethod("ActionQueueManager", "AddActionToQueue");
    } else {
      // SPUD_STATIC_DETOUR(addtoqueue_method, ActionQueueManager_AddActionToQueue);
    }
  }
}
