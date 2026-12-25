# Personal Latest-Release Build

Based on upstream `v2.0.0` (`2749a77`), with the paced hostile queue and
website-to-Preset-1 import. The mod's custom login/transition screens and tips
are not registered; native game screens remain. Upstream settings remain available.

## Personal Features

- Browser companion: run `scripts/start-desktop-companion.ps1` with Node.js 20+.
  It serves only `http://127.0.0.1:8788`. The Windows personal build also keeps
  its optional Insert-key overlay and live development console.
- PM protection: existing account-scoped approvals, bounded quarantine, alliance
  roster allowances, and optional native block requests. `auto_block` defaults
  off. Unknown admin/private metadata fails open; missing hooks are reported.
- Stronghold readiness: selected alliance ships supply observed active buffs.
  Missing or stale data is not proof a player has no buffs. This is not a base scan.
- Python/local backend: `[python] bridge_enabled = true` forwards canonical sync
  records as newline JSON to an already-running local listener on port 8094.
  This retains the external data connection, not an embedded Python interpreter.
  No Python SDK, `Python.h`, scripts, databases or private credentials are bundled.
  The queue is bounded and best effort. Raw session/auth packets are not forwarded.
  Remote commands from that socket are intentionally not executed. Crew import
  uses the authenticated website flow, never the old shared socket command path.

The browser's scans/battles/events tabs still need your existing service on port
8787; this package does not migrate or rewrite that database. Companion PM review
is local memory only. The public sync targets do not receive quarantined PM text.

## Crew Library

Deploy the matching API and website source changes together. Save crew stores
captain, two bridge officers and up to seven below-deck officers under a personal
token using the website's existing `api_clients` mapping. The mod uses that same
token from its selected TOML sync target. The folder icon opens saved crews. Confirm a
transfer, then press Save on native Preset 1 in-game and use the game's Apply.
Other presets are unchanged. A queued transfer expires after five minutes;
the saved library entry remains. Native save submission is not server confirmation.
Unlocked seats, ownership and normal game restrictions still apply.

## Galaxy Views And Cargo Recall

The Views menu separates Galaxy (your home galaxy) from Veil (the regional
instance supplied by the game). Galaxy no longer restores a saved Veil view.
Veil is unavailable until the game supplies its regional destination; arena
and server-clash instances are not substituted. These buttons only change
the view, not the ship's location. The Galaxy shortcut also uses the home galaxy.

Systems opens a compact list rather than restoring the last viewed system.
Home is always first and uses the base's current system, even with no ships
docked. Other entries group deployed ships by system and show their dock letters.
The list refreshes while open, has five entries per page, and rechecks the
destination on selection. Missing location data disables Home; ships without a
known deployed system are omitted. Selecting a system never sends a ship there.

`[ui] fleet_hud_opc_recall = true` adds a manual Recall button at the bottom of
an over-protected-cargo ship's fleet-bar tile. It is independent of the OPC
highlight and mining timer. The button rechecks the ship, cargo and recallable
state on click and uses the game's normal Recall action and confirmations.
It never automatically recalls ships. Turn the setting off to hide the button.

## Validation Boundary

Offline tests cover settings, sync, queue selection, PM policy, stronghold math,
and website/library ownership and expiry. Desktop/mobile browser tests cover the
crew library and transfer confirmation. Native chat, ship-buff and preset hooks
must still be smoke-tested in the current game client before broad distribution.
Galaxy/Veil routing and the OPC button's placement and native confirmation also
require an in-game check; offline tests cannot validate the live UI hierarchy.
This is an unofficial personal build based on an upstream release, not an official release.
The older repaired XMake project remains separate and unchanged by this upgrade.
