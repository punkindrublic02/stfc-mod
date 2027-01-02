# Automatically Claim Free Rewards

In the existing `[control]` section of your TOML, set:

```toml
auto_claim_free_rewards = true
```

The default is `false`. The restart-only `[patches] autoclaimhooks` switch defaults to `true` and installs the
native confirmation observers; the control setting can be changed while playing.

The mod checks already-cached daily goals, daily milestones, regular event rewards, leaderboards, field training,
and free battle-pass/progression lanes every five seconds. It only submits events the game marks registered,
claimable and reward-ready, with no event/join costs and no premium flags. Daily faction choices still follow
`[ui] daily_bulk_claim_factions`. An empty result or unavailable metadata never authorizes a claim.

Claims use `TournamentManager.ClaimRewards`, the native earned-reward path. No shop, purchase, event-entry,
donation, premium-unlock or reward-selection action is exposed. Shop gifts/chests, treasury, alliance-game tasks,
museum loops, story missions and other special categories remain manual. The mod does not claim unseen rewards
by inventing IDs or issue extra refresh requests to discover them.

One claim may be in flight at a time, with a two-second minimum interval after a confirmed result. Identical
event/reward states are not sent again in the same session. Native rejection or no confirmation within 30 seconds
pauses the queue; toggle the setting off then on to resume other rewards. An uncertain claim is not retried.
Disabling the setting stops new requests but cannot cancel a claim already sent to the game server.

The log uses `[AutoClaim]` for submissions, native confirmations and pauses. A submission alone is not success.
After a game update, unsupported callback signatures leave the feature uninstalled rather than guessing the ABI.
