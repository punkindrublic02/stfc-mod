# Local Battle Export Test Build

Ports [upstream PR #536](https://github.com/STFC-Mod/mod/pull/536), commit
`1fc3a8eef8e4eb18b71cb16c3cca8eee45988b3b`, onto the personal mod with its existing features retained.
Build channel: `personal-battle-export-r1`. This is a Windows development build with the live debug console.

## Enable Export

In the mod's settings TOML, add or update this section once:

```toml
[local_export]
battlelogs = true
battle_limit = 5000
folder = ""
```

Alternatively use Mod Settings > Exports. Changes apply without restarting; use Save now to keep in-game edits.
Export is off by default. No additional website token or sync target is required for local files.

An empty folder uses `exports` beside the settings file. For a custom Windows folder use a TOML literal string,
for example `folder = 'D:\STFC-Battle-Exports'`. The mod creates account-specific subfolders.

## Test Website Import

1. Run this DLL using the same personal game setup and settings as your working build.
2. Enable export, then complete a battle. Recent headers available at login may also be exported.
3. Open Mod Settings > Exports > Saved battle logs > OPEN.
4. Import a JSON file from `<folder>/<account>/battles/` using the website's new file-import option.
5. Check the battle ID, result, participants, rounds and any chest contents against the in-game report.
6. Leave your existing website sync target enabled to verify that normal uploads still work too.

Files use `schema_version: 4` and `journal_format: "pb-json-1"`. The journal has protobuf JSON field names
and string-valued 64-bit IDs. This is not the older snake_case sync payload. See
[BATTLE_LOG_FORMAT.md](BATTLE_LOG_FORMAT.md) for the full contract. Late inventory chest data may rewrite the same file;
an earlier website import will not automatically receive that update.

## Retention And Scope

The default limit is 5,000; zero keeps everything. Only files recorded in `saved_by_mod.txt` count toward retention.
Do not remove that manifest if you want retention to continue tracking previously exported files.
The export and website upload paths share the existing journal queue. Website upload JSON is unchanged.

This test package does not install itself, change your private settings, or touch the official game folder.
The website and database are not changed by this port. In-game export and end-to-end website import need a live test;
macOS is not validated by this Windows build.
