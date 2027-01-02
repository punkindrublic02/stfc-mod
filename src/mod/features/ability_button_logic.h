#pragma once

#include <cstdint>
#include <optional>

namespace ability_buttons
{
enum class Reason {
  kReady,
  kFleetState,
  kEffectUnknown,
  kActiveEffect,
  kPermissionUnknown,
  kPermissionDenied,
  kCooldownUnknown,
  kNativeCooldown,
  kVisibleCooldown,
};

struct State {
  bool                   fleet_state_allowed = false;
  std::optional<bool>    active_effect;
  std::optional<bool>    native_allowed;
  std::optional<bool>    native_cooldown;
  std::optional<int64_t> visible_cooldown_ticks;
};

inline Reason Evaluate(const State& state)
{
  if (!state.fleet_state_allowed)
    return Reason::kFleetState;
  if (!state.active_effect)
    return Reason::kEffectUnknown;
  if (*state.active_effect)
    return Reason::kActiveEffect;
  if (!state.native_allowed)
    return Reason::kPermissionUnknown;
  if (!*state.native_allowed)
    return Reason::kPermissionDenied;
  if (!state.native_cooldown)
    return Reason::kCooldownUnknown;
  if (*state.native_cooldown)
    return Reason::kNativeCooldown;
  if (state.visible_cooldown_ticks && *state.visible_cooldown_ticks > 0)
    return Reason::kVisibleCooldown;
  return Reason::kReady;
}

inline const char* Describe(Reason reason)
{
  switch (reason) {
    case Reason::kReady:
      return "native checks ready; button still disabled";
    case Reason::kFleetState:
      return "fleet state does not allow ability activation";
    case Reason::kEffectUnknown:
      return "active-effect state unavailable";
    case Reason::kActiveEffect:
      return "ship has an active ability effect";
    case Reason::kPermissionUnknown:
      return "native ability permission unavailable";
    case Reason::kPermissionDenied:
      return "game reports ability unavailable";
    case Reason::kCooldownUnknown:
      return "native cooldown state unavailable";
    case Reason::kNativeCooldown:
      return "game reports cooldown active";
    case Reason::kVisibleCooldown:
      return "visible cooldown has not expired";
  }
  return "unknown";
}
} // namespace ability_buttons
