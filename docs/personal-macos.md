# Personal Mod For macOS - Preview

This is an unofficial preview of the personal fork, not a verified in-game Mac
release. It builds the mod, native loader and launcher for both Apple Silicon
and Intel. macOS 14.6 or later is required by this source. Python is not required
to load the mod or use its core features.

## Install

1. Quit the game. Back up existing mod settings before testing.
2. Open stfc-personal-macos-preview-universal.dmg and drag STFC Personal Mod
   Preview to Applications. The app has a distinct name and bundle identifier;
   it does not replace the official Community Mod launcher app.
3. Start the game through STFC Personal Mod Preview, not the official game
   launcher. The launcher retains upstream's existing loader/entitlement setup.
4. The mod uses the existing settings directory:
   ~/Library/Preferences/com.stfcmod.startrekpatch
   Keep existing community_patch_settings.toml and tokens. New users can use
   the blank community_patch_settings.example.toml, renamed to
   community_patch_settings.toml in that directory.

The preview app is ad-hoc signed, not Developer-ID notarized. Follow the current
upstream Mac installation guidance if macOS asks for approval. Do not disable
Gatekeeper globally. A universal app ZIP is also supplied as an alternative to
the DMG; both contain the same launcher, loader and mod.

## Features To Test

- Galaxy opens the home galaxy; Veil opens the game's regional galaxy.
- Systems lists Home and deployed-ship systems, with grouped dock letters.
- OPC Recall appears only above protected capacity and remains a manual action
  with native game confirmations. It never automatically recalls ships.
- Ctrl-T plus left click selects one finite native hostile queue, paced and
  limited by the selected ship's artifact queue capacity.
- Battlelogs upload decoded JSON to configured targets. Website crew transfers
  use that same individual TOML token and the website's api_clients mapping:
  Save native Officer Preset 1, then Apply. Other presets remain unchanged.
- PM filtering, quick scans and observed ship-buff readiness remain available
  when the current Mac client exposes the required bindings.

The Windows DirectX/Insert overlay and legacy outbound Python TCP bridge are
not included on macOS. Missing native hooks are reported in community_patch.log;
a successful build does not prove that every hook matches the current Mac game.

## Optional Browser Companion

The game mod does not need Node.js. Only the separate browser companion needs
Node.js 20 or later.

1. Extract stfc-personal-browser-companion.zip.
2. From that folder run: bash scripts/start-desktop-companion.sh
3. Open http://127.0.0.1:8788 and leave the terminal running.
4. Set [desktop] enabled = true in the mod's existing TOML to send live snapshots.

Snapshots and PM controls use the local companion. Scans, battles and event views
also require the existing compatible backend on port 8787; it is not bundled.
Control-C stops the companion. The source checkout can use the same startup script.

## Validation And Feedback

GitHub Actions builds both architectures on Intel Mac runners to avoid Apple
Silicon runner shortages. Intel tests run natively; ARM test programs are
compiled but not executed. It verifies portable library linkage, merges and
verifies universal binaries, and checks the assembled app signature. These are
build checks, not an in-game certification or native Apple Silicon test results.
Test launch, Galaxy/Veil/Systems, OPC Recall, one short hostile queue, a battlelog
upload and Preset 1 import before recommending the preview to other users.

Include Mac architecture, macOS version, game version and relevant log lines in
feedback. Remove tokens and private data before sharing logs. The Windows R7
release and personal Windows game folder are unchanged by this Mac preview.
