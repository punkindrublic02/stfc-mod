#include "prime/ChatPreviewController.h"
#include "prime/FullScreenChatViewController.h"
#include "prime/GenericButtonContext.h"

#include "config.h"
#include "errormsg.h"
#include "python_bridge.h"
#include "private_chat_filter.h"

#include <algorithm>
#include <chrono>
#include <codecvt> // Required for proper safe system string conversion
#include <cctype>
#include <deque>
#include <il2cpp/il2cpp-functions.h>
#include <locale>
#include <mutex>
#include <nlohmann/json.hpp>
#include <queue>
#include <spdlog/spdlog.h>
#include <spud/detour.h>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace
{
std::mutex              g_outgoingChatMutex;
const MethodInfo* g_muteUserById = nullptr;

struct OutgoingAllianceChat
{
  std::string message;
  std::string channelId;
};

std::queue<OutgoingAllianceChat> g_outgoingAllianceMessages;

struct RecentAllianceChat
{
  std::string                               key;
  std::chrono::steady_clock::time_point    seenAt;
};

std::mutex                    g_recentAllianceChatMutex;
std::deque<RecentAllianceChat> g_recentAllianceChat;

std::pair<std::string, std::string> FirstConfiguredSyncTargetToken()
{
  for (const auto& [name, target] : Config::Get().sync_targets) {
    if (!target.token.empty())
      return {name, target.token};
  }

  return {};
}

// Securely converts UTF-16 C# string data into standard UTF-8 string literals
std::string Il2CppStringToStd(Il2CppString* str)
{
  if (!str || !str->chars || str->length <= 0)
    return "";

  try {
    const char16_t* start = reinterpret_cast<const char16_t*>(str->chars);
    // Secure conversion that doesn't break multi-byte string/emojis
    std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t> convert;
    return convert.to_bytes(start, start + str->length);
  } catch (...) {
    spdlog::error("[GameChat] String translation error encountered");
    return "";
  }
}

Il2CppString* InvokeStringGetter(void* instance, const char* getter)
{
  if (!instance)
    return nullptr;

  auto klass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(instance));
  if (!klass)
    return nullptr;

  const auto method = il2cpp_class_get_method_from_name(klass, getter, 0);
  if (!method)
    return nullptr;

  Il2CppException* exception = nullptr;
  auto             value     = il2cpp_runtime_invoke(method, instance, nullptr, &exception);
  if (exception)
    return nullptr;

  return reinterpret_cast<Il2CppString*>(value);
}

bool InvokeBoolGetter(void* instance, const char* getter)
{
  if (!instance)
    return false;

  auto klass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(instance));
  if (!klass)
    return false;

  const auto method = il2cpp_class_get_method_from_name(klass, getter, 0);
  if (!method)
    return false;

  Il2CppException* exception = nullptr;
  auto             value     = il2cpp_runtime_invoke(method, instance, nullptr, &exception);
  if (exception || !value)
    return false;

  // Added defensive check against internal Null Pointer returns
  void* unboxed = il2cpp_object_unbox(reinterpret_cast<Il2CppObject*>(value));
  return unboxed ? *reinterpret_cast<bool*>(unboxed) : false;
}

Il2CppObject* InvokeChatMethod(void* instance, const char* name, int count = 0, void** args = nullptr,
                              bool* ok = nullptr)
{
  if (ok) *ok = false;
  if (!instance) return nullptr;
  auto klass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(instance));
  auto method = klass ? il2cpp_class_get_method_from_name(klass, name, count) : nullptr;
  if (!method) return nullptr;
  Il2CppException* exception = nullptr;
  auto result = il2cpp_runtime_invoke(method, instance, args, &exception);
  if (ok) *ok = exception == nullptr;
  return exception ? nullptr : result;
}

template<typename T> T ChatScalar(void* instance, const char* getter)
{
  auto boxed = InvokeChatMethod(instance, getter);
  auto value = boxed ? static_cast<T*>(il2cpp_object_unbox(boxed)) : nullptr;
  return value ? *value : T{};
}

void RefreshPrivateChatRoster(void* service)
{
  static auto last = std::chrono::steady_clock::time_point{};
  const auto now = std::chrono::steady_clock::now();
  if (now - last < std::chrono::seconds(5)) return;
  last = now;
  auto local = InvokeChatMethod(service, "get__localUserProfileData");
  const auto id = Il2CppStringToStd(InvokeStringGetter(service, "get__localUserId"));
  if (id.empty() || !local) return;
  const auto alliance = ChatScalar<int64_t>(local, "get_AllianceId");
  SetPrivateChatIdentity(id, alliance);
  if (alliance <= 0) return;

  auto alliances = InvokeChatMethod(service, "get_AllianceServerService");
  Il2CppObject* profile = nullptr;
  void* args[] = {&profile};
  bool ok = false;
  auto found = InvokeChatMethod(alliances, "TryGetLocalAllianceProfile", 1, args, &ok);
  if (!ok || !found || !*static_cast<bool*>(il2cpp_object_unbox(found)) || !profile) return;
  if (ChatScalar<int64_t>(profile, "get_Id") != alliance) return;
  auto members = InvokeChatMethod(profile, "get_Members");
  const auto count = ChatScalar<int32_t>(members, "get_Count");
  // An empty/unfetched roster must not replace the last successful snapshot.
  if (count <= 0 || count > 2000) return;
  auto keys = InvokeChatMethod(members, "get_Keys");
  auto strings = il2cpp_class_from_name(il2cpp_get_corlib(), "System", "String");
  if (!keys || !strings) return;
  auto array = il2cpp_array_new(strings, count);
  int32_t offset = 0;
  void* copy_args[] = {array, &offset};
  InvokeChatMethod(keys, "CopyTo", 2, copy_args, &ok);
  if (!ok) return;
  std::vector<std::string> ids;
  ids.reserve(count);
  for (int i = 0; i < count; ++i) {
    auto value = *reinterpret_cast<Il2CppString**>(il2cpp_array_addr_with_size(array, i, sizeof(void*)));
    auto member = Il2CppStringToStd(value);
    if (!member.empty()) ids.push_back(std::move(member));
  }
  if (ids.size() == static_cast<size_t>(count)) SetPrivateChatRoster(alliance, ids);
}

bool QuarantinePrivateMessage(void* message)
{
  if (!message || !InvokeBoolGetter(message, "get_IsPrivate")) return false;
  auto text = Il2CppStringToStd(InvokeStringGetter(message, "get_RawText"));
  return FilterPrivateChatMessage(true, InvokeBoolGetter(message, "get_IsAdmin"),
      Il2CppStringToStd(InvokeStringGetter(message, "get_SenderId")),
      Il2CppStringToStd(InvokeStringGetter(message, "get_SenderName")),
      Il2CppStringToStd(InvokeStringGetter(message, "get_MessageId")), text);
}

void DrainPrivateChatBlocks()
{
  if (!g_muteUserById) return;
  auto id = TakePrivateChatBlock();
  if (id.empty()) return;
  auto manager = ChatManager::Instance();
  if (!manager) {
    SetPrivateChatActionStatus("Block unavailable: chat not ready");
    return;
  }
  auto user = il2cpp_string_new(id.c_str());
  void* args[] = {user};
  Il2CppException* exception = nullptr;
  il2cpp_runtime_invoke(g_muteUserById, manager, args, &exception);
  SetPrivateChatActionStatus(exception ? "Block request failed" : "Block requested through game");
}

std::string TryReadChannelIdField(void* message)
{
  if (!message)
    return "";

  auto klass = il2cpp_object_get_class(reinterpret_cast<Il2CppObject*>(message));
  if (!klass)
    return "";

  void* iter = nullptr;
  while (auto field = il2cpp_class_get_fields(klass, &iter)) {
    const auto name = il2cpp_field_get_name(field);
    if (!name)
      continue;

    std::string_view fieldName(name);
    const bool       looksLikeChannel = fieldName == "ChannelID" || fieldName == "ChannelId" || fieldName == "channelID"
                                  || fieldName == "channelId" || fieldName == "_channelID" || fieldName == "_channelId"
                                  || fieldName == "<ChannelID>k__BackingField"
                                  || fieldName == "<ChannelId>k__BackingField";
    if (!looksLikeChannel)
      continue;

    Il2CppString* channel = nullptr;
    il2cpp_field_get_value(reinterpret_cast<Il2CppObject*>(message), field, &channel);
    return Il2CppStringToStd(channel);
  }

  return "";
}

std::string LowerCopy(std::string value)
{
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  return value;
}

bool StartsWith(const std::string& value, std::string_view prefix)
{
  return value.rfind(prefix, 0) == 0;
}

bool IsLikelyBackendChatEcho(const std::string& text)
{
  const auto lowered = LowerCopy(text);
  return StartsWith(lowered, "swatbot ") || StartsWith(lowered, "swatbot:") || StartsWith(lowered, "[swat]")
      || StartsWith(lowered, "tc reminder:") || StartsWith(lowered, "territory reminder:")
      || StartsWith(lowered, "alliance reminder:");
}

bool RememberAllianceChatMessage(const std::string& messageId, const std::string& senderId,
                                 const std::string& senderName, const std::string& channelId,
                                 const std::string& text)
{
  using clock = std::chrono::steady_clock;
  const auto now = clock::now();
  const auto key = !messageId.empty() ? "id:" + messageId
                                      : "body:" + channelId + "|" + senderId + "|" + senderName + "|" + text;

  std::lock_guard<std::mutex> lock(g_recentAllianceChatMutex);
  while (!g_recentAllianceChat.empty()
         && now - g_recentAllianceChat.front().seenAt > std::chrono::seconds(60)) {
    g_recentAllianceChat.pop_front();
  }

  const auto duplicate = std::any_of(g_recentAllianceChat.begin(), g_recentAllianceChat.end(),
                                     [&](const RecentAllianceChat& item) { return item.key == key; });
  if (duplicate)
    return false;

  g_recentAllianceChat.push_back({key, now});
  while (g_recentAllianceChat.size() > 256) {
    g_recentAllianceChat.pop_front();
  }
  return true;
}

void DrainOutgoingAllianceMessages()
{
  std::queue<OutgoingAllianceChat> pending;
  {
    std::lock_guard<std::mutex> lock(g_outgoingChatMutex);
    if (g_outgoingAllianceMessages.empty())
      return; // Early bailout to minimize allocation overhead
    std::swap(pending, g_outgoingAllianceMessages);
  }

  while (!pending.empty()) {
    auto outgoing = std::move(pending.front());
    pending.pop();

    auto message = std::move(outgoing.message);
    if (message.empty())
      continue;

    // Fixed safe string clipping boundaries
    if (message.size() > 450) {
      message = message.substr(0, 447) + "...";
    }

    if (auto chat_manager = ChatManager::Instance(); chat_manager) {
      const bool sent = outgoing.channelId.empty() ? chat_manager->SendAllianceMessage(message)
                                                   : chat_manager->SendMessage(outgoing.channelId, message);
      if (sent) {
        spdlog::info("[GameChat] Sent alliance chat reply channel={}",
                     outgoing.channelId.empty() ? "(alliance fallback)" : outgoing.channelId);
      } else {
        spdlog::warn("[GameChat] Failed to send alliance chat reply");
      }
    } else {
      spdlog::warn("[GameChat] ChatManager instance unavailable; dropping reply");
    }
  }
}
} // namespace

void EnqueueAllianceChatReply(const std::string& message, const std::string& channelId)
{
  std::lock_guard<std::mutex> lock(g_outgoingChatMutex);
  g_outgoingAllianceMessages.push({message, channelId});
}

auto GetChatTabIndices()
{
  if (const auto chat_manager = ChatManager::Instance(); chat_manager) {
    const auto hasCadetChat = chat_manager->CanSeeNewbieChat();
    const auto hasVeilChat  = chat_manager->CanSeeRegionalChat();

    const auto galaxyChatIndex   = 0 + (hasCadetChat ? 1 : 0);
    const auto veilChatIndex     = galaxyChatIndex + 1;
    const auto allianceChatIndex = (hasCadetChat ? 1 : 0) + 1 + (hasVeilChat ? 1 : 0);

    return std::make_tuple(hasCadetChat ? 0 : -1, galaxyChatIndex, hasVeilChat ? veilChatIndex : -1, allianceChatIndex);
  }

  return std::make_tuple(-1, 0, -1, 1);
}

void DisableButtons(FullScreenChatViewController* _this)
{
  const auto disableGalaxyChat = Config::Get().disable_galaxy_chat;
  const auto disableVeilChat   = Config::Get().disable_veil_chat;

  if (!(disableGalaxyChat || disableVeilChat))
    return;

  const auto [cadetChatIdx, galaxyChatIdx, veilChatIdx, allianceChatIdx] = GetChatTabIndices();
  const auto viewController                                              = _this->_categoriesTabBarViewController;
  if (!viewController)
    return;

  const auto tabBar = viewController->_tabBar;
  if (!tabBar)
    return;

  const auto list     = tabBar->_listContainer;
  const auto listData = tabBar->_data;
  if (!list || !listData)
    return;

  if (disableGalaxyChat) {
    if (const auto elm = listData->Get(galaxyChatIdx)) {
      const auto button    = reinterpret_cast<GenericButtonContext*>(elm);
      button->Interactable = false;
    }
  }

  if (disableVeilChat && veilChatIdx != -1) {
    if (const auto elm = listData->Get(veilChatIdx)) {
      const auto button    = reinterpret_cast<GenericButtonContext*>(elm);
      button->Interactable = false;
    }
  }
}

void FullScreenChatViewController_AboutToShow(auto original, FullScreenChatViewController* _this,
                                            const MethodInfo* method)
{
  original(_this, method);
  DisableButtons(_this);
}

void FullScreenChatViewController_OnDidChangeSelectedTab(auto original, FullScreenChatViewController* _this,
                                                         int32_t tabIdx, void* tab, const MethodInfo* method)
{
  const auto [cadetChatIdx, galaxyChatIdx, veilChatIdx, allianceChatIdx] = GetChatTabIndices();

  if ((tabIdx == galaxyChatIdx && Config::Get().disable_galaxy_chat)
      || (tabIdx == veilChatIdx && Config::Get().disable_veil_chat)) {
    return;
  }

  original(_this, tabIdx, tab, method);
}

void EmitAllianceChatMessage(void* message, const char* source)
{
  if (!message)
    return;

  const bool isAlliance = InvokeBoolGetter(message, "get_IsAlliance");
  if (!isAlliance) {
    spdlog::debug("[GameChat] Ignored non-alliance chat message from {}", source);
    return;
  }

  const auto senderName = Il2CppStringToStd(InvokeStringGetter(message, "get_SenderName"));
  const auto senderId   = Il2CppStringToStd(InvokeStringGetter(message, "get_SenderId"));

  // HARDGUARD: Replace with your actual bot account name or ID in the game
  // This completely cuts off the feedback loop before it touches your bridge
  if (senderName == "1193665811311771688" || senderId == "123456789_BotID") {
    spdlog::debug("[GameChat] Ignored bot echo from {}", source);
    return;
  }

  const auto rawText   = Il2CppStringToStd(InvokeStringGetter(message, "get_RawText"));
  const auto text      = rawText.empty() ? Il2CppStringToStd(InvokeStringGetter(message, "get_Text")) : rawText;
  const auto messageId = Il2CppStringToStd(InvokeStringGetter(message, "get_MessageId"));

  if (text.empty()) {
    spdlog::debug("[GameChat] Ignored empty alliance chat message from {}", source);
    return;
  }

  const auto channelId = TryReadChannelIdField(message);
  if (IsLikelyBackendChatEcho(text)) {
    spdlog::debug("[GameChat] Ignored backend echo from {} text={}", source, text.substr(0, 100));
    return;
  }

  if (!RememberAllianceChatMessage(messageId, senderId, senderName, channelId, text)) {
    spdlog::debug("[GameChat] Ignored duplicate alliance chat message from {} via {}", senderName.empty() ? "(unknown)" : senderName, source);
    return;
  }

  nlohmann::json payload;
  payload["message_id"]  = messageId;
  payload["sender_id"]   = senderId;
  payload["sender_name"] = senderName;
  payload["text"]        = text;
  payload["raw_text"]    = rawText;
  payload["is_alliance"] = true;
  payload["channel_id"]  = channelId;

  const auto [syncTarget, syncToken] = FirstConfiguredSyncTargetToken();
  if (!syncToken.empty()) {
    payload["sync_target"]     = syncTarget;
    payload["stfc_sync_token"] = syncToken;
  } else {
    spdlog::warn("[GameChat] Forwarding alliance chat without a sync token; local-sync may reject the frame");
  }

  spdlog::info("[GameChat] Forwarding alliance chat message from {} via {} id={} text={}",
               senderName.empty() ? "(unknown)" : senderName, source, messageId.empty() ? "(none)" : messageId,
               text.substr(0, 100));
  EmitModEvent("game_chat_message", std::move(payload));
}

void ChatEvents_TriggerNewMessageStateEvent(auto original, void* message, const MethodInfo* method)
{
  if (QuarantinePrivateMessage(message)) return;
  original(message, method);
  EmitAllianceChatMessage(message, "ChatEvents.TriggerNewMessageStateEvent");
}

void ChatPreviewController_OnAllianceMessageReceived(auto original, void* _this, void* message, const MethodInfo* method)
{
  original(_this, message, method);
  EmitAllianceChatMessage(message, "ChatPreviewController.OnAllianceMessageReceived");
}

void ChatService_Tick(auto original, void* _this, const MethodInfo* method)
{
  RefreshPrivateChatRoster(_this);
  original(_this, method);
  DrainPrivateChatBlocks();
  DrainOutgoingAllianceMessages();
}

void ChatService_DispatchMessage(auto original, void* _this, void* message, const MethodInfo* method)
{
  RefreshPrivateChatRoster(_this);
  if (QuarantinePrivateMessage(message)) return;
  original(_this, message, method);
}

void ServerContext_Tick(auto original, void* _this, const MethodInfo* method)
{
  original(_this, method);
  DrainOutgoingAllianceMessages();
}

void InstallChatPatches()
{
  // Resolve the string overload explicitly; the UserProfile overload has the same arity.
  auto manager_class = ChatManager::get_class_helper().get_cls();
  auto string_class = il2cpp_class_from_name(il2cpp_get_corlib(), "System", "String");
  if (manager_class && string_class) {
    void* iterator = nullptr;
    while (auto method = il2cpp_class_get_methods(manager_class, &iterator)) {
      if (std::string_view(il2cpp_method_get_name(method)) == "MuteUser"
          && il2cpp_method_get_param_count(method) == 1
          && il2cpp_class_from_type(il2cpp_method_get_param(method, 0)) == string_class
          && method->methodPointer) {
        g_muteUserById = method;
        break;
      }
    }
  }
  SetPrivateChatHookStatus(false, g_muteUserById != nullptr);
  // Hide-tab hooks are unnecessary when neither channel is hidden.
  if (auto fullscreen_controller =
          il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.Chat", "FullScreenChatViewController");
      !fullscreen_controller.isValidHelper()) {
    ErrorMsg::MissingHelper("Chat", "FullScreenChatViewController");
  } else if (Config::Get().disable_galaxy_chat || Config::Get().disable_veil_chat) {
    if (const auto ptr = fullscreen_controller.GetMethod("AboutToShow", 0); ptr == nullptr) {
      ErrorMsg::MissingMethod("FullScreenChatViewController", "AboutToShow");
    } else {
      SPUD_STATIC_DETOUR(ptr, FullScreenChatViewController_AboutToShow);
    }

    if (const auto ptr = fullscreen_controller.GetMethod("OnDidChangeSelectedTab", 2); ptr == nullptr) {
      ErrorMsg::MissingMethod("FullScreenChatViewController", "OnDidChangeSelectedTab");
    } else {
      SPUD_STATIC_DETOUR(ptr, FullScreenChatViewController_OnDidChangeSelectedTab);
    }
  }

  if (auto preview_controller = il2cpp_get_class_helper("Assembly-CSharp", "Digit.Prime.Chat", "ChatPreviewController");
      !preview_controller.isValidHelper()) {
    ErrorMsg::MissingHelper("Chat", "ChatPreviewController");
  } else {
    // AboutToShow's original trampoline crashed on the current client. Do not detour
    // this lifecycle method or the small private-preview forwarding stub.
    spdlog::info("[GameChat] Preview lifecycle and private-preview detours disabled");

    if (const auto ptr = preview_controller.GetMethod("OnAllianceMessageReceived", 1); ptr == nullptr) {
      ErrorMsg::MissingMethod("ChatPreviewController", "OnAllianceMessageReceived");
    } else {
      SPUD_STATIC_DETOUR(ptr, ChatPreviewController_OnAllianceMessageReceived);
      spdlog::info("[GameChat] Alliance preview chat receive hook installed");
    }
  }

  if (auto chat_events =
          il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.PrimeServer.Events", "ChatEvents");
      !chat_events.isValidHelper()) {
    ErrorMsg::MissingHelper("Digit.PrimeServer.Events", "ChatEvents");
  } else {
    if (const auto ptr = chat_events.GetMethod("TriggerNewMessageStateEvent", 1); ptr == nullptr) {
      ErrorMsg::MissingMethod("ChatEvents", "TriggerNewMessageStateEvent");
    } else {
      SPUD_STATIC_DETOUR(ptr, ChatEvents_TriggerNewMessageStateEvent);
      spdlog::info("[GameChat] Incoming alliance chat hook installed");
    }
  }

  if (auto chat_service =
          il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.PrimePlatform.Services", "ChatService");
      !chat_service.isValidHelper()) {
    ErrorMsg::MissingHelper("Digit.PrimePlatform.Services", "ChatService");
  } else {
    auto dispatch = il2cpp_class_get_method_from_name(chat_service.get_cls(), "ParseAndSendMessageToListeners", 1);
    if (auto ptr = dispatch ? reinterpret_cast<void*>(dispatch->methodPointer) : nullptr;
        ptr && dispatch->klass == chat_service.get_cls()) {
      SPUD_STATIC_DETOUR(ptr, ChatService_DispatchMessage);
      SetPrivateChatHookStatus(true, g_muteUserById != nullptr);
      spdlog::info("[PM Filter] Private-message dispatch filter installed; game block method {}",
                    g_muteUserById ? "available" : "unavailable");
    } else {
      spdlog::warn("[PM Filter] Message dispatch hook unavailable; PM protection is incomplete");
    }
    if (const auto ptr = chat_service.GetMethod("Tick", 0); ptr == nullptr) {
      ErrorMsg::MissingMethod("ChatService", "Tick");
    } else {
      SPUD_STATIC_DETOUR(ptr, ChatService_Tick);
      spdlog::info("[GameChat] Outgoing alliance chat drain hook installed");
    }
  }

  if (auto server_context =
          il2cpp_get_class_helper("Digit.Client.PrimeLib.Runtime", "Digit.Networking.Core", "ServerContext");
      !server_context.isValidHelper()) {
    ErrorMsg::MissingHelper("Digit.Networking.Core", "ServerContext");
  } else {
    if (const auto ptr = server_context.GetMethod("Tick", 0); ptr == nullptr) {
      ErrorMsg::MissingMethod("ServerContext", "Tick");
    } else {
      SPUD_STATIC_DETOUR(ptr, ServerContext_Tick);
      spdlog::info("[GameChat] Outgoing alliance chat drain fallback installed");
    }
  }

}
