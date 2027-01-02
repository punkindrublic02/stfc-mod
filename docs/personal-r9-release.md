# Personal Mod R9 Preview - Local Battle Log Export

Windows x64 preview of the personal fork. This is not an official STFC-Mod release or a full upstream v2.0.2 merge.
It includes the accumulated personal changes since R8, selected v2.0.2 fixes, and the local export from
[upstream PR #536](https://github.com/STFC-Mod/mod/pull/536) at commit
`1fc3a8eef8e4eb18b71cb16c3cca8eee45988b3b`.

## Downloads And Installation

Use the Windows x64 ZIP for normal play. It contains an optimized DLL without the development console.
The separate symbols ZIP is for debugging, not required to run the mod.

Close the game, back up your working DLL, then replace `version.dll` in the same personal mod setup you already use.
Keep your existing settings TOML. The download does not contain your personal settings, tokens, database or Python
installation. Optional website, AI/MCP and desktop services still need their existing separate setup.
No new macOS binary is included in this preview.

## Local Battle Files

Enable Mod Settings > Exports > Save battle logs, or add this section once to your settings:

```toml
[local_export]
battlelogs = true
battle_limit = 5000
folder = ""
```

The feature is off by default. Blank uses `exports` beside the settings file; zero limit keeps all battles.
Files appear under `<folder>/<account>/battles/<battle id>.json`. The Exports page shows the saved count and estimated
space and has a button to open the folder.

For a Windows path use single quotes, for example `folder = 'D:\STFC-Battle-Exports'`. Double-quoted backslashes
need escaping; an invalid escape rejects the TOML reload and leaves the previous settings active.

Export and website uploads share the journal queue. The existing website sync payload and target tokens are unchanged.
Local files instead use `schema_version: 4`, `journal_format: "pb-json-1"`, protobuf JSON field names and string-valued
64-bit IDs. Import these through a compatible file importer, not the older sync-payload parser. See
[BATTLE_LOG_FORMAT.md](BATTLE_LOG_FORMAT.md).

Only files listed in `saved_by_mod.txt` count toward retention. Older files are removed gradually, at most two per new
battle. Chest contents may be added later when the inventory exposes them; reimport an updated file if needed.

## Other Included Changes

- Below-deck cloned-widget stability and officer-preset search refresh fixes, preserving website Slot 1 imports.
- Save now, unsaved-settings counts and improved numeric setting controls.
- Faction reputation ordering, optional plain system backgrounds and optional filter defaults.
- Personal crew-transfer confirmation and diagnostics, read-only AI/MCP game search, and TC mining observations.
- Optional free-completed-reward claiming, restricted to eligible free rewards; disabled by default.
- Ability-button recovery and diagnostics, plus the existing hostile queue, mining indicators, OPC recall and navigation.

Loading/transition mod panels remain disabled. The unsupported upstream broadcast-button hook is not included.

## Validation And Preview Status

Windows build, native mod/sync/IL2CPP tests and DLL checks passed before publication. Tests cover protobuf JSON,
64-bit IDs, export-only operation, late chest contents, retention, unrelated files and unwritable folders.
The protobuf field-table generator was checked with Zig 0.16 and 0.17.

This is a preview because live-game export and end-to-end website file import still need confirmation. Neither the
website/database nor the official game installation is changed by this download. The internal mod version remains
2.0.0; the release tag and build identity distinguish R9.
