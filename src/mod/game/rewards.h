#pragma once

// Native event rewards only. Deliberately exposes no shop, purchase, join or unlock methods.
#include "app.h"
#include "missions.h"

#include <il2cpp/il2cpp.h>

#include <array>
#include <optional>

struct ClaimCategory {
  using Class = il2cpp::Class<"Digit.Client.PrimeLib.Runtime", "Digit.PrimePlatform.Models", "EventCategories">;
  int32_t value;
  bool    operator==(const ClaimCategory&) const = default;

  static std::array<ClaimCategory, 8> Supported()
  {
    return {Class::Field<"Standard", ClaimCategory>(),         Class::Field<"Dailygoals", ClaimCategory>(),
            Class::Field<"Dailymilestone", ClaimCategory>(),   Class::Field<"Leaderboard", ClaimCategory>(),
            Class::Field<"BattlePassSeason", ClaimCategory>(), Class::Field<"FieldTraining", ClaimCategory>(),
            Class::Field<"PlcBpSeason", ClaimCategory>(),      Class::Field<"ProgressionReward", ClaimCategory>()};
  }
};

struct ClaimEvent : DailyGoal {
  using Class = il2cpp::Class<"Digit.Client.PrimeLib.Runtime", "Digit.PrimePlatform.Models", "EventModel">;

  template <il2cpp::Name Getter> std::optional<bool> Flag()
  {
    const auto result = TryCall<Getter, bool>();
    return result ? std::optional(result.value) : std::nullopt;
  }
  std::optional<int64_t> RewardId()
  {
    const auto result = TryCall<"get_EventId", int64_t>();
    return result ? std::optional(result.value) : std::nullopt;
  }
  std::optional<int32_t> ClaimedIndex()
  {
    const auto result = TryCall<"get_LastClaimedRewardIndex", int32_t>();
    return result ? std::optional(result.value) : std::nullopt;
  }
  std::optional<ClaimCategory> Category()
  {
    const auto result = TryCall<"get_Category", ClaimCategory>();
    return result ? std::optional(result.value) : std::nullopt;
  }
  template <il2cpp::Name Getter> bool EmptyCost()
  {
    // A throwing or missing getter is not an empty cost. A successful null getter explicitly has no cost list.
    const auto result = TryCall<Getter, il2cpp::List<il2cpp::Object*>*>();
    if (!result)
      return false;
    if (!result.value)
      return true;
    const auto count = result.value->template TryCall<"get_Count", int32_t>();
    return count && count.value == 0;
  }
};

struct ClaimCallbacks : il2cpp::Object {
  static Il2CppClass*   RuntimeClass();
  static il2cpp::Method SuccessMethod()
  {
    return il2cpp::Method(il2cpp::detail::ResolveMethod(RuntimeClass(), "TriggerSuccess",
                                                        il2cpp::detail::SignatureOf<void, int64_t>(), false));
  }
  static il2cpp::Method ErrorMethod()
  {
    return il2cpp::Method(il2cpp::detail::ResolveMethod(RuntimeClass(), "TriggerError",
                                                        il2cpp::detail::SignatureOf<void, il2cpp::Object*>(), false));
  }
  static ClaimCallbacks* New()
  {
    auto* klass = RuntimeClass();
    if (!klass)
      return nullptr;
    auto* callbacks = static_cast<ClaimCallbacks*>(il2cpp_object_new(klass));
    // Use the game's default error-handling mode (2), with no UI delegates or retry handler.
    return callbacks
                   && callbacks->TryCall<".ctor", void(void*, void*, int32_t, void*)>(nullptr, nullptr, int32_t{2},
                                                                                      nullptr)
               ? callbacks
               : nullptr;
  }
};

struct ClaimEventService : il2cpp::Object {
  using Class = il2cpp::Class<"Digit.Client.PrimeLib.Runtime", "Digit.PrimePlatform.Content", "TournamentService">;
  il2cpp::List<ClaimEvent*>* CachedEvents(ClaimCategory category)
  {
    il2cpp::List<ClaimEvent*>* list = nullptr;
    const auto                 result =
        TryCall<"TryGetTournamentsForCategory", bool(ClaimCategory, il2cpp::List<ClaimEvent*>*&)>(category, list);
    return result && result.value ? list : nullptr;
  }
};

struct ClaimManager : MonoSingleton<ClaimManager> {
  using Class = il2cpp::Class<"Assembly-CSharp", "Digit.Prime.Tournaments", "TournamentManager">;
  struct CachedService {
    ClaimEventService* service;
  };

  ClaimEventService* Service()
  {
    return CallOnField<"_tournamentServiceCached", CachedService, "get_HasService", bool>()
               ? Field<"_tournamentServiceCached", CachedService>().service
               : nullptr;
  }
  static il2cpp::Method ClaimMethod()
  { return Class::Method<void(ClaimEvent*, ClaimCallbacks*, bool)>("ClaimRewards"); }
  bool Claim(ClaimEvent* event, ClaimCallbacks* callbacks)
  {
    return static_cast<bool>(TryCall<"ClaimRewards", void(ClaimEvent*, ClaimCallbacks*, bool)>(event, callbacks, true));
  }
};

inline Il2CppClass* ClaimCallbacks::RuntimeClass()
{
  static auto* klass = [] {
    const auto method = ClaimManager::ClaimMethod();
    return method && method.Info()->parameters && method.Info()->parameters_count == 3
               ? il2cpp_class_from_type(method.Info()->parameters[1])
               : nullptr;
  }();
  return klass;
}
