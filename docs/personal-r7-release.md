# Personal Mod R7 - Upstream v2.0.0

Windows x64 release build of the personal fork. This is not an official STFC-Mod
release. Built with ReleaseFast optimization and diagnostic mode disabled; it
does not open the live development console. Python is not required for the mod DLL.

## Changes Since R6

- Separate Galaxy and Veil view buttons. Galaxy opens the home galaxy; Veil uses
  the game's regional instance. Neither button moves a ship.
- Systems opens a compact, live list of deployed-ship systems, grouped by system
  with dock letters. Home opens the base's current system, even with no docked
  ships. Five entries per page keep the list small.
- OPC-only manual Recall buttons on fleet tiles, with a larger background and
  visible white RECALL text. Buttons stay within the screen, recheck the fleet
  and cargo when clicked, and use native action confirmations. No auto-recall.
- Safe reads of unbound fleet-bar and navigation view contexts during transitions.
- Fixed Systems Back/page buttons using separate text children; diagnostic
  failures identify the component that could not be built without repeating
  identical warnings on every attempt.

## Existing Personal Features Kept

Paced Ctrl-T-click hostile queue selection, protobuf-to-JSON battlelog upload,
website crew library and native Preset 1 Save/Apply imports, Insert-key overlay,
optional desktop companion and external local bridge, private-message filtering,
quick scans and observed alliance-ship buff readiness. Custom mod login screens,
transition screens and loading tips remain disabled.

## Install

1. Close the game. Back up the current mod DLL and personal settings.
2. Extract the runtime ZIP and replace only the mod's version.dll in the folder
   used to launch that copy of the game.
3. Keep the existing community_patch_settings.toml and runtime vars. The supplied
   examples contain no tokens and are not replacements for personal settings.
4. Start the game. The existing orbit menu settings enable Views > Systems,
   Galaxy and Veil. The OPC Recall button is enabled by default and can be hidden
   with [ui] fleet_hud_opc_recall = false.

Website uploads and crew transfers use each user's existing TOML sync token,
mapped by the website's api_clients table. This release does not generate tokens,
change website authentication, or include a website API/database.

The symbols ZIP is optional and must match this DLL when investigating crashes.
Do not mix the release DLL with symbols from the development builds.

## Validation

The development version was tested in-game by the user. Offline checks cover
settings, sync, queue behavior, crew transfer validation, OPC eligibility and
button bounds, system grouping, pagination, stale selections, and popup bounds.
The optimized release is built and checked separately; offline checks do not
replace an in-game test on every supported client version. Windows proxy exports,
static CRT linkage and build provenance are verified before packaging.
