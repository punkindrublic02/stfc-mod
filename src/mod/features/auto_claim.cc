// [control] auto_claim_free_rewards: serialized native claims for already-earned, zero-cost event rewards.

#include "config.h"
#include "features/auto_claim_logic.h"
#include "features/features.h"
#include "mod.h"

#include "game/rewards.h"

#include <il2cpp/hook.h>
#include <spdlog/spdlog.h>

#include <chrono>

namespace
{
auto_claim::Queue claim_queue;
auto&             claim_callbacks = *new il2cpp::GcHandle;
// Native completion can arrive outside the frame tick. No config or game reads occur in these hooks.
auto_claim::Completion claim_completion; // 0 waiting, 1 confirmed, 2 rejected, 3 local failure
int64_t                claim_pending_id = 0;
Throttle               claim_scan(std::chrono::seconds(5));

void ClaimCallbacks_TriggerSuccess_Hook(auto original, ClaimCallbacks* _this, int64_t value)
{
  claim_completion.Notify(reinterpret_cast<uintptr_t>(_this), 1);
  original(_this, value);
}

void ClaimCallbacks_TriggerError_Hook(auto original, ClaimCallbacks* _this, il2cpp::Object* error)
{
  claim_completion.Notify(reinterpret_cast<uintptr_t>(_this), 2);
  original(_this, error);
}

std::optional<auto_claim::Reward> ReadClaimReward(ClaimEvent* event, ClaimCategory category)
{
  const auto can_claim = event->Flag<"get_CanClaim">();
  const auto available = event->Flag<"get_IsRewardClaimable">();
  if (!can_claim.value_or(false) || !available.value_or(false))
    return std::nullopt;
  const auto actual_category     = event->Category();
  const auto id                  = event->RewardId();
  const auto index               = event->ClaimedIndex();
  const auto registered          = event->Flag<"get_IsRegistered">();
  const auto automatic           = event->Flag<"get_IsAutoReward">();
  const auto premium_pass        = event->Flag<"get_IsPremiumBattlePassSeason">();
  const auto premium_progression = event->Flag<"get_IsPremiumProgressionReward">();
  const auto hidden_premium      = event->Flag<"get_IsHiddenPremiumBattlePassSeason">();
  if (!actual_category || *actual_category != category || !id || !index || !registered || !automatic || !premium_pass
      || !premium_progression || !hidden_premium)
    return std::nullopt;

  auto_claim::Reward reward{
      .id                     = *id,
      .claimed_index          = *index,
      .eligible_category      = true,
      .registered             = *registered,
      .can_claim              = *can_claim,
      .reward_claimable       = *available,
      .cost_verified_empty    = event->EmptyCost<"get_Cost">() && event->EmptyCost<"get_JoinCost">(),
      .premium_verified_false = !*premium_pass && !*premium_progression && !*hidden_premium,
      .automatic              = *automatic,
      .faction_allowed        = DailyRewardAllowed(event),
  };
  return reward;
}

void ResetAutoClaim()
{
  claim_completion.Arm(0);
  claim_callbacks.Reset();
  claim_queue      = {};
  claim_pending_id = 0;
}

void AutoClaimFrame()
{
  const bool enabled = Config::Get().control.auto_claim_free_rewards;
  claim_queue.Enable(enabled);
  if (ModReloading())
    return;
  const auto now = auto_claim::Queue::Clock::now();
  if (claim_queue.Pending()) {
    const auto completion = claim_completion.Status();
    const auto result     = claim_queue.Observe(completion == 1, completion >= 2, now);
    if (result == auto_claim::Queue::Result::kWaiting)
      return;
    claim_completion.Arm(0);
    claim_callbacks.Reset();
    if (result == auto_claim::Queue::Result::kConfirmed)
      spdlog::info("[AutoClaim] Game confirmed free reward for event {}", claim_pending_id);
    else
      spdlog::warn("[AutoClaim] Event {} {}. Paused; toggle auto_claim_free_rewards off/on to resume", claim_pending_id,
                   completion >= 3   ? "could not be submitted"
                   : completion == 2 ? "was rejected"
                                     : "timed out after 30 seconds");
  }
  if (!enabled || !claim_queue.Ready(now) || !claim_scan.Due())
    return;
  auto* manager = ClaimManager::Existing();
  auto* service = manager ? manager->Service() : nullptr;
  if (!service)
    return;
  for (const auto category : ClaimCategory::Supported()) {
    for (auto* event : il2cpp::Items(service->CachedEvents(category))) {
      if (!event)
        continue;
      const auto reward = ReadClaimReward(event, category);
      if (!reward || !auto_claim::Eligible(*reward))
        continue;
      if (!claim_queue.Start(*reward, now))
        continue;
      claim_pending_id = reward->id;
      auto* callbacks  = ClaimCallbacks::New();
      if (!callbacks) {
        claim_queue.Observe(false, true, now);
        spdlog::warn("[AutoClaim] Could not create native callbacks; paused without sending a claim");
        return;
      }
      claim_callbacks = il2cpp::GcHandle::Strong(callbacks);
      if (!claim_callbacks) {
        claim_queue.Observe(false, true, now);
        spdlog::warn("[AutoClaim] Could not retain native callbacks; paused without sending a claim");
        return;
      }
      const auto identity = reinterpret_cast<uintptr_t>(callbacks);
      claim_completion.Arm(identity);
      spdlog::info("[AutoClaim] Claiming earned free reward for event {} (previous reward index {})", reward->id,
                   reward->claimed_index);
      if (!manager->Claim(event, callbacks))
        claim_completion.Notify(identity, 3);
      return;
    }
  }
}

bool InstallAutoClaim()
{
  const auto success = ClaimCallbacks::SuccessMethod();
  const auto error   = ClaimCallbacks::ErrorMethod();
  // Fully shared generics use a different native ABI; do not detour them as ordinary callbacks.
  if ((success && success.Info()->has_full_generic_sharing_signature)
      || (error && error.Info()->has_full_generic_sharing_signature)) {
    spdlog::warn("[AutoClaim] Callback ABI is fully shared; automatic claims are unavailable on this client");
    return false;
  }
  il2cpp::HookSet hooks("AutoClaim");
  IL2CPP_STAGE(hooks, success, ClaimCallbacks_TriggerSuccess_Hook);
  IL2CPP_STAGE(hooks, error, ClaimCallbacks_TriggerError_Hook);
  return hooks.Commit();
}
} // namespace

const Feature kAutoClaim{"AutoClaim", &Config::Patches::autoclaimhooks, InstallAutoClaim, AutoClaimFrame,
                         ResetAutoClaim};
