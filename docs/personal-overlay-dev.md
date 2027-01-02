# Personal Overlay Development Build

## Local AI Game Search

The Insert overlay's Search tab starts a read-only agent conversation through the website target's
`/ai/mod-agent/start` route. The local OpenVINO model chooses MCP reads, observes responses, and can request follow-ups.
The mod polls only during the conversation, executes allowlisted reads on the game thread, and returns correlated
results. It exposes current context, selected fleet, loaded hostiles, loaded systems and cached system names.
The Search tab shows progress, cancellation, tool trace and expandable observations. `[control] game_search` defaults
to true. `website_sync_target` selects the existing `/submit` target and token; `website_crews` need not be enabled.
Both `personalhooks` and the Windows personal overlay must be installed.

The API, MCP bridge and OpenVINO service need the matching search changes. No game session headers, chat messages,
player fleets, automatic movement or attack requests are sent. System catalog entries are not live spawn evidence;
unloaded galaxies and unseen targets are not searched. Capturing is split across frames and HTTP runs on a worker.
Results from a previous game session are discarded. Catalog searches cover all hostiles with pagination, not a
specific family. The new DLL no longer uses the earlier fixed `/ai/mod-search` pipeline. See the website's
`docs/in-game-search.md` for service setup.

## R6: Upstream v2.0.0

R6 merges upstream `v2.0.0` (`2749a77`) while retaining the personal features and
the R5.5 zero-based native Preset 1 fix. The previous personal branch and build
remain separate for rollback.

Upstream additions include officer-preset and battle-log searches, officer reset
buttons and availability indicators, station/dock labels, ship tech indicators,
queue protection, orbit menus, configurable streamer mode and localization.
The winter Haven theme and its loading-readiness hook remain upstream features;
they do not register the custom login/transition panels or tips, which stay out.

The Insert overlay, live debug console, paced Ctrl-T-click queue, website crew
transfer, JSON battlelog uploads, quick scans, PM filtering, ship-buff observations
and outbound local bridge remain included. No personal TOML, token or database is
part of the source update. Keep the existing personal settings when testing R6.

The upstream preset search only filters the displayed list. Website import still
uses native order 0 for Preset 1, consumes a pending import only after Save, and
requires the game's Apply action. Other presets must remain unchanged.

### In-Game Smoke Check

Offline compilation and tests cannot validate hooks against a running client.
Before making R6 the normal personal build, check:

1. The console opens, Insert toggles the overlay, and native transitions have no mod panel.
2. Ctrl-T-click respects the selected ship's artifact capacity and pacing; cancellation still works.
3. Battlelogs and quick scans reach the existing website/local receiver with the existing token.
4. A website crew replaces native Preset 1 only after Save; Apply equips it, and a different preset is untouched.
5. Officer-preset search, officer reset/filter controls and the battlelog search open normally.
6. The configured PM policy, selected-ship observations and local bridge still report the current account.

## Earlier Personal Fixes

R5.5 maps website Preset 1 to native order 0 and adds native-Save diagnostics.
Windows Debug binaries carry the debug resource flag as well as console logging.

R5.3 shares the battle-log target's HTTP session builder for crew transfer.
The token, proxy and standard authorization headers come from the selected existing
TOML sync target; crew transfer has no independent token setting. The website owns
crews by the authenticated api_clients ID. A native game player ID is checked on
delivery, and existing nonempty player mappings remain enforced.

R5.2 adds rate-limited `[WebsiteCrews]` diagnostics for disabled configuration,
missing targets, player identity, API failures, idle polling and native preset Saves.
Crew transfer settings belong in the existing `[control]` table; duplicate TOML
table headers cause the entire configuration file to fall back to defaults.
The selected `website_sync_target` must name an existing personal sync target
pointing at the same API/database used by the website. No token is logged.

R5.1 fixes a Windows x64 Debug hook crash reproduced from the R5 crash dump.
Clang can overwrite r10 while loading a hook's fifth and later arguments, before
the hook wrapper reads the entry counter. The wrapper now reconstructs the same
counter shard using the original entry stack address. Debug mode and stack protection
remain enabled. The native hook test covers an eight-argument call with null stack arguments.
Install the matching DLL and PDB together; an older PDB will not match this build.

This Windows Debug build includes a console window and matching PDB symbols.
Insert toggles the in-game Alliance Intel overlay. The loading/transition mod panel remains excluded.
Drag the overlay title bar to move it, or drag its edges to resize it.

Target, cargo, tracker, PM protection and observed stronghold information use copied native snapshots.
Unknown or unobserved values are not estimates of server state. Alliance ship buff information
still requires the game to expose that ship's data; the overlay cannot reveal arbitrary players' buffs.
The Network panel records this mod's uploads, not all game traffic.

Database-backed tabs require the existing website API at 127.0.0.1:8787.
They refresh only when selected and preserve previous data after a failed request.
The local outbound Python bridge requires `[python] bridge_enabled = true` and its existing
receiver at port 8094. Quick-scan records are forwarded to that receiver without enabling
the custom quick_scan stream on third-party upload targets.

The Mining tab also fetches TC zero-node alerts from the local API. The mod observes
alliance occupants in the game's already-loaded mining cache and forwards confirmed
zero amounts through that same port 8094 bridge. Unknown amounts and unknown alliance
membership are skipped. Repeated observations are limited to once per minute per
node, slot and fleet; the API keeps its existing announcement cooldown and determines
which systems belong to TC using its territory tables. Open the system to load its
mining data; this does not inspect miners in unseen systems. The bridge name does
not require a Python installation when the existing Node receiver handles port 8094.

Enable `[patches] overlayhooks = true`. The provided settings are a blank-token example:
merge the required settings into existing settings rather than replacing credentials.

Build with the repository's pinned Zig toolchain:

```powershell
zig build install test-mod test-sync test-il2cpp test-spud -Dtarget=x86_64-windows-msvc -Doptimize=Debug -Dmoddbg=true -Dstrip=false --prefix build/personal-overlay-dev
```

Close the game before installing version.dll beside prime.exe. Keep version.pdb beside it
for debugging. Back up the previous DLL and settings first. The DLL is not installed automatically.
Successful compilation and tests do not verify live rendering or game-client hook compatibility.
This build does not restore the obsolete unauthenticated inbound socket command executor.

## Native Preset HTTP Trace

In the existing `[control]` table, set `crew_preset_trace = true`, then manually save
an officer preset. Disable it after collecting the test. `[patches] websitecrewhooks`
must be enabled at launch. The trace works for native saves with or without a pending
website crew; it does not submit or replay a request itself.

Look for `[CrewPresetTrace]` in the live console and `community_patch.log`:

- `sync_game_connection`: the sanitized game-server origin, active-session presence,
  version and instance already held by sync. Header names and public values mirror
  sync's game-server transport; session credentials remain redacted. This appears
  when the connection is ready, without requiring a preset Save.
- `native_save_arguments`: the actual arguments passed through the existing native
  Save hook, explicitly distinguished from captured serialized HTTP bytes.

- `native_request_queued`: actual game request JSON, sanitized server origin, path
  and request header names. `name`, `order`, `slot_id` and `officer_ids` come from
  the game's serialized body, not a reconstructed website payload. Native order
  zero is Preset 1; officer order is captain, two bridge seats, then below decks.
- `http_response_built`: the same trace ID, HTTP status, elapsed queue/request time,
  response headers and JSON response with sensitive fields redacted. HTTP success
  alone is not proof that the application accepted the preset.
- `sync_registry_response`: a response observed through sync's existing model-registry
  hook. The bridge accepts only a metadata-verified managed reference: either
  HttpResponse itself or a parsing context containing a declared HttpResponse field.
  Value-type/by-reference contexts are not guessed. It does not change that hook's signature. A response captured
  at both points is logged once. If its request was not observed at enqueue time,
  elapsed time is unknown rather than fabricated.
- Non-JSON response bytes are saved beside the log as `crew-preset-response-*.bin`.
  A binary request body, if the client uses one instead of JSON, is saved as
  `crew-preset-request-*.bin` rather than presented as guessed JSON.
  These files are private, unredacted account data; do not publish them. The trace
  copies a MemoryStream without consuming it. An unsupported stream is reported
  as unavailable rather than read destructively.
- If no response is observed within 30 seconds, the outcome is logged as unknown,
  not rejected. The native request continues unchanged.

The supplied game metadata names `officer_presets/assign_preset` and a JSON model
with `name`, `officer_ids`, `order` and `slot_id`. The existing game-server transport
uses the active game session, including `X-AUTH-SESSION-ID`, game version and instance
headers. That session is separate from the website's TOML token. The capture does
not establish that a standalone caller can authenticate or that replay is supported;
use a real observed request/response to verify the current client's behavior.
Header values other than the small public protocol allowlist are always redacted.
URLs omit credentials, query strings and fragments. No login or unrelated endpoint
is captured, and no saved credentials are exported.

Crew-transfer confirmation uses the parsed server `EntitySlots`/`EntitySlotsData`
records already handled by sync, not just the Officer Manager's local cache.
The exact slot, native order, name and officer IDs must match in the same game
session. HTTP 200 and delivery to the mod are not confirmation. A 30-second
readback timeout reports `unconfirmed`; a correlated game error reports `rejected`.
Neither automatically retries the Save. Confirmation means the preset was read
back, not that it was applied to a ship; native Apply remains a separate action.
