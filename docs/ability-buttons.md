# Diagnose Stuck Ship Abilities

The ship ability button repair now accepts expired UI timers that stop at zero or disappear, rather than waiting
for the display timer to reach minus one second. It still requires successful native `CanUseAbility` and
`IsInCooldown` checks, no active ability effect, and a permitted fleet state. It does not activate an ability,
change a timer, modify combat data, or override the game's decision that an ability is unavailable.

In your existing `[ui]` TOML section:

```toml
ability_button_recovery = true
ability_button_diagnostics = true
```

Recovery defaults to `true`, matching the previous always-on repair. Diagnostics default to `false`. This frame
feature uses the existing `[patches] hotkeyhooks` group. No new hook or restart-only switch is added.

Select the affected Athena or GS-31 during Wave Defense and retain the `[AbilityButtons]` debug lines. These
record the fleet/ability IDs, fleet state, native permission, native cooldown, active-effect flag, and remaining
UI timer ticks. Repeated unchanged reasons are not logged every frame. A native denial is reported as a denial,
not relabeled as a confirmed mod bug. Timer absence is not proof of readiness: native permission and no native
cooldown must both be known.

For an isolated comparison, set `ability_button_recovery = false` while leaving diagnostics enabled. This stops
the mod changing button interactability without disabling other hotkeys. Re-enable recovery after testing.
These settings do not affect missing ability panels, server-side activation failures, or abilities the game
does not permit during combat. In-game reproduction is still required to establish the Wave Defense cause.
