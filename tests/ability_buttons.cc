#include "features/ability_button_logic.h"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
void Check(bool value, const char* message)
{
  if (!value)
    throw std::runtime_error(message);
}
} // namespace

int main()
{
  try {
    using namespace ability_buttons;
    State ready{true, false, true, false, 0};
    Check(Evaluate(ready) == Reason::kReady, "zero-clamped expired timer must recover");
    ready.visible_cooldown_ticks = -1;
    Check(Evaluate(ready) == Reason::kReady, "expiry does not require an extra negative second");
    ready.visible_cooldown_ticks = std::numeric_limits<int64_t>::min();
    Check(Evaluate(ready) == Reason::kReady, "negative ticks are compared without arithmetic overflow");
    ready.visible_cooldown_ticks.reset();
    Check(Evaluate(ready) == Reason::kReady,
          "removed UI timer is safe only with native permission and no native cooldown");
    auto state            = ready;
    state.native_cooldown = true;
    Check(Evaluate(state) == Reason::kNativeCooldown, "never bypass native cooldown");
    state.visible_cooldown_ticks = 0;
    Check(Evaluate(state) == Reason::kNativeCooldown, "UI zero does not override native cooldown");
    state = ready;
    state.native_cooldown.reset();
    Check(Evaluate(state) == Reason::kCooldownUnknown, "missing native cooldown data is not ready");
    state                = ready;
    state.native_allowed = false;
    Check(Evaluate(state) == Reason::kPermissionDenied, "native rejection stays disabled");
    state.native_allowed.reset();
    Check(Evaluate(state) == Reason::kPermissionUnknown, "throwing or missing permission check is not ready");
    state               = ready;
    state.active_effect = true;
    Check(Evaluate(state) == Reason::kActiveEffect, "do not override active effect restrictions");
    state.active_effect.reset();
    Check(Evaluate(state) == Reason::kEffectUnknown, "unknown effect state is not ready");
    state                     = ready;
    state.fleet_state_allowed = false;
    Check(Evaluate(state) == Reason::kFleetState, "combat or other disallowed fleet states are not overridden");
    state                        = ready;
    state.visible_cooldown_ticks = 1;
    Check(Evaluate(state) == Reason::kVisibleCooldown, "positive UI timer still waits");
    Check(Evaluate({}) != Reason::kReady, "no evidence cannot re-enable a button");
    std::cout << "Ability recovery: zero/removed timers, native cooldowns, permissions and active effects passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
