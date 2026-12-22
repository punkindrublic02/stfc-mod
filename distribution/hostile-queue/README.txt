STFC Community Mod - Personal Latest-Release Build
==========================================

Independent personal test build based on v1.1.11.beta.2 (e9b49d6).
Not an official upstream release. The port needs a live game smoke test before
being distributed broadly. Native logic tests cannot validate game hooks.

Included
--------
Normal upstream dev features plus Ctrl + T + left-click hostile queue selection.
The mod's loading/transition customization is removed from feature registration;
the game's original loading screens and tips remain.

Includes your local outbound Python/backend bridge, browser companion,
account-scoped PM approvals and selected-alliance-ship stronghold readiness.
No ImGui overlay, private database, private scripts, tokens or automatic chat bot
is bundled. The outbound bridge does not execute incoming socket commands.
Upstream's normal in-game settings page and configurable sync support remain.
See docs/personal-build.md for personal settings and compatibility boundaries.
The supplied settings enable website battlelog upload after you add your own
personal token to sync.targets.alliance. The included token is blank.

Website Battlelogs and Crew Transfer
-----------------------------------
Website API: https://battleapi.punkndrublic.us
Use a personal website token linked to your alphanumeric game player ID.
Battlelogs use the existing protobuf-to-JSON decoder and POST /submit with the
stfc-sync-token header. No raw game session credentials go to the website.

Deploy the matching website changes before enabling crew transfer. The mod
polls that same authenticated target every three seconds, on a background thread.
Only HTTPS or loopback HTTP is supported; SSL verification must remain on.

Crew Finder and saved Ship Comparison builds have a Send crew to mod control.
Confirm the replacement of preset Slot 1 on the website, then open the game's
native officer presets and press Save on Slot 1 within five minutes. The native
save request receives captain, two bridge officers and up to seven below-deck
officers, preserving that role order. Native preset Apply recrews your ship.
This does NOT automatically assign a fleet from a website command.

Ambiguous names, unknown IDs, duplicate officers and mismatched player accounts
are rejected. Below-deck preset slots must be unlocked. Ownership, availability
and ship restrictions remain subject to the game's normal validation.
If a website crew fails local validation, the normal native Save stays unchanged.

Requests are private to the token's player/client, expire after five minutes and
are delivered once. Session reload drops any pending request; send a fresh one
after expiry if needed. Only one request may be pending at a time.
Submitted means the native Save was called, NOT that the game server accepted it.
Wait for the game's own confirmation before applying the preset.

To disable crew transfer: [control] website_crews = false. Uploads are separate.
To disable uploads: [sync.targets.alliance] battlelogs = false, or blank its token.

Use
---
Select your deployed ship in a system. Hold Ctrl first, then T, and left-click
and release on an ordinary hostile. Keep the keys held until mouse release.
The native combat preview supplies that ship's artifact queue capacity.
The clicked target is first, then nearest eligible hostiles of the SAME hull and
level in the same system and instance, up to the remaining native queue slots.

The batch adds one target every 750 ms, including the first target. No burst,
automatic refill, replacement search, retry, or unlimited farming loop is used.
The game's normal queue subsequently engages targets as usual. This is not
only a visual highlight tool: adding targets can lead to normal queued combat.

Right-click, Escape, a completed new Ctrl-T-click request, ship change, leaving system view, native queue
clear, session reload, or a stale frame gap cancels remaining additions.
Already-added native queue entries are NOT removed by the mod's cancellation.
Ordinary left clicks do not cancel the remaining additions.
Use the game's normal clear-queue control to remove those entries.

The feature rejects players, armadas, invalid/busy/destroyed/blocked targets,
UI clicks, drags, mismatched previews, unavailable queues, and full queues.
If it cannot establish a valid preview within 1.5 seconds, click again normally;
it will not silently use a previous target. A snapshot over 100 ms is abandoned.

Install / Roll Back
-------------------
Close the game. Back up your existing version.dll and
community_patch_settings.toml outside the game folder first.
Put this package's version.dll beside prime.exe, then use the included TOML
for a clean test. No separate Python installation is required by this build.
Do not distribute your existing settings, runtime vars, logs, tokens or database.

To disable selection: [control] hostile_queue_t_click = false.
To prevent its hooks installing: [patches] hostilequeueselectionhooks = false,
then restart. To roll back, close the game and restore your backed-up files.

Smoke Test
----------
Check normal left click, plain T, chat typing, Ctrl-T-click, and different ships'
native queue limits. Check Escape cancellation, native clear queue and reconnect.
Review [HostileQueueSelection] lines in community_patch.log.
Stop testing and restore your previous DLL if disconnects or crashes recur.

Game authorization / account risk
--------------------------------
This is an unofficial mod. Staying within an artifact limit does not establish
permission under the game's terms or guarantee account safety.

Source and Attribution
----------------------
Upstream: https://github.com/STFC-Mod/mod/releases/tag/v1.1.11.beta.2
The source archive and changes.patch accompany this build. Upstream LICENSE and
docs/THIRD_PARTY.md are included; preserve their notices when sharing.
Build with Zig 0.17 and a compatible Windows SDK/MSVC toolchain:
  zig build install test-mod test-il2cpp test-sync test-spud -Dtarget=x86_64-windows-msvc -Doptimize=ReleaseFast -Dstrip=true
The DLL must remain named version.dll for the normal Windows proxy loader.
