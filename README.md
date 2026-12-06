# Star Trek Fleet Command - Custom Alliance Intel Mod

<p align="center">
    <img src="https://repository-images.githubusercontent.com/693298224/6a87716f-3dbb-48a5-80e0-709e0a1ad133" alt="STFC Community Mod">
    <img src="https://img.shields.io/badge/License-GPLv3-blue.svg" alt="License: GPLv3">  
    A custom Windows-focused fork of the STFC Community Mod for <b>Star Trek Fleet Command&#8482;</b>.
</p>

## About This Fork

This is [punkindrublic02/stfc-mod](https://github.com/punkindrublic02/stfc-mod),
based on the [upstream Community Mod](https://github.com/STFC-Mod/mod).
The custom source snapshot is on the
[`custom-mod-20261206` branch](https://github.com/punkindrublic02/stfc-mod/tree/custom-mod-20261206);
the default `main` branch was not replaced.

This branch publishes source, not a new tested binary release. Its main custom additions are:

- Battle-journal compatibility with game protobuf responses, converted into the
  existing JSON upload format for configured sync services.
- An in-game overlay toggled with **Insert**. Some views require a separate
  local service and available game data.
- Private-message approval and quarantine controls, with optional game blocking.
- Local bridge integration, scan collection, and target/tracker diagnostics.

The separate Python/dashboard workspace under `mods/db`, personal settings,
tokens, databases, model downloads, game binaries, and compiled DLLs are not
included. This source snapshot alone does not install the local service.
See [snapshot scope and requirements](docs/CUSTOM_BUILD.md).

### Battle Log Sync

The data path is **game protobuf -> decoded journal -> JSON upload**. Remote
services receive JSON, not raw protobuf. Each destination needs its own valid
URL and service-issued token; do not assume a token works across services.

Configure named targets in your local settings file:

```toml
[sync]
battlelogs = true

[sync.targets.my_service]
url = "https://your-service.example/submit"
token = "YOUR_SERVICE_TOKEN"
battlelogs = true
```

Do not repeat `[sync.targets]` headers or put credentials in this repository.
The generated `community_patch_runtime.vars` describes applied settings; edit
`community_patch_settings.toml`, not the generated file.

An upload response of HTTP 200/202 indicates HTTP success, not proof that a
battle was stored and displayed. Confirm processing at the destination.
See [journal compatibility and tests](docs/journal-protobuf-sync.md).

### Private Message Protection

Use **Insert -> PM Protection** to manage approved senders and filtered messages.
Automatic game blocking is optional and disabled by default. Protection is local
to the running modded client; same-server approval is not implemented.
See [behavior, limitations, and configuration](docs/private-chat-protection.md).

## Contributing / Development

If you wish to contribute to the project, or simply compile the DLL yourself, please see [CONTRIBUTING.md](CONTRIBUTING.md)

The custom Windows build uses xmake and Python 3.12 development files. Set
`PYTHON_ROOT` if Python is not installed at `C:/Python312`. The build also uses
the checked-in `mods/src/il2cpp/GameAssembly.lib` import library; the game DLL is
not distributed here.

```powershell
xmake f -p windows -a x64 -m releasedbg -y
xmake -y
xmake build journal-decoder-tests
xmake run journal-decoder-tests
xmake build private-chat-tests
xmake run private-chat-tests
```

No new build or game session was validated for this source publication.

## Inherited Features

The list below describes inherited Community Mod controls. Availability depends
on the current game client, installed hooks, and configuration. The keyboard
tables list defaults, not a guarantee that every shortcut is enabled.

- Set system UI scale + adjustment factor
- Set viewer UI scale
- Set system zoom
  - default
  - maximum
  - keyboard speed
  - presets (1-5)
- Set transition time
- Disable various toast banners
- Disable galaxy chat
- Enable/Disable hotkeys (community mod or scopely)
- Enable extended donation slider (alliance)
- Show alternative cargo screens for:
  - default
  - player
  - station
  - hostile
  - armada
- Press ESCAPE to remove pre-scan viewers
- Skip reveal sections when opening chests
- Exit section when collecting gifts
- Create default toml file settings file if none exists
- Create parsed toml file to show what settings have been applied
- Customise your keyboard shortcuts

## Installing

Please see the [INSTALL.md](INSTALL.md) instructions which has steps on how to use this mod with Star Trek Fleet Command.

For this custom build, close the game before replacing its local `version.dll`.
Keep a backup of the working DLL and settings. No compiled DLL is supplied by
this source snapshot; the installer scripts require an existing staged build.

macOS source is retained from upstream, but this custom overlay/build has not
been validated on macOS. Do not assume platform compatibility.

## Keyboard shortcuts

Most keyboard shortcuts can be modified by updated your TOML file. If your
file is empty, see the VARS file which has all the runtime settings that have
been applied. Valid values for any short can be found in [KEYMAPPING.md](KEYMAPPING.md)

### UI shortcuts

|          Key | Shortcut                         |
| -----------: | -------------------------------- |
|        F1-F5 | Zoom presets                     |
|            Q | Zoom Out                         |
|            E | Zoom In                          |
|        MINUS | Zoom (min)                       |
|       EQUALS | Zoom (default)                   |
|    BACKSPACE | Zoom (max)                       |
|            C | Open/Focus Chat - Full Screen    |
|        Alt-C | Open/Focus Chat - Side of Screen |
|            ` | Open/Focus Chat - Side of Screen |
|         PGUP | UI Scale Up                      |
|       PGDOWN | UI Scale Down                    |
|   SHIFT-PGUP | UI Viewer Scale Up               |
| SHIFT-PGDOWN | UI Viewer Scale Down             |

### Combat/Navigation shorcuts

|             Key | Shortcut                                                                   |
| --------------: | -------------------------------------------------------------------------- |
| SPACE or MOUSE1 | Perform default action (MOUSE1 = right mouse click)                        |
| SPACE or MOUSE1 | Add to Kir'Shara queue (if owned) and already attacking                    |
|             1-8 | Ship select/focus                                                          |
|               R | When ship selected, recall ship                                            |
|               R | When clicking on mine/player/enemy, perform non-default action (eg, scan)  |
|               V | When clicking on mine/player/enemy, toggle view of cargo or default screen |
|          CTRL-Q | Enable/Disable Kir'Shara queue (if owned)                                  |
|          CTRL-C | Clear Kir'Shara queue (if owned)                                           |

NOTE: There are some common changes made to allow both mouse and keyboard to
action items such as:

- set action_queue, action_primary and action_recall_cancel to `SPACE|MOUSE1`
  allowing both right mouse click and spacebar to action attacks on (or
  queuing of) hostiles or cancel a warp.

- set action_recall to `R|MOUSE3` to allow recalling using
  both spacebar and the side mouse button

### Section shortcuts

|     Key | Shortcut         |
| ------: | ---------------- |
|       T | Events           |
|       G | Galaxy           |
|       H | System           |
| Shift-G | Exterior View    |
| Shift-H | Interior View    |
|       B | Bookmarks        |
|       F | Factions         |
| Shift-F | Refinery         |
| Shift-I | Artifact Gallery |
|       U | Research         |
|       Y | Scrap Yard       |
|       I | Inventory        |
|       M | Active Missions  |
|       O | Command Center   |
| Shift-O | Officers         |
| Shift-Q | Q-Trials         |
| Shift-T | Away Teams       |
|       X | ExoComp          |
|       Z | Daily Missions   |

## Support

Report custom-fork issues in [this fork's issue tracker](https://github.com/punkindrublic02/stfc-mod/issues).
Include the game version, branch/commit, and relevant log excerpts with tokens
and private message contents removed.

Upstream Community Mod support and releases are maintained separately at
[STFC-Mod/mod](https://github.com/STFC-Mod/mod). Upstream maintainers are not
responsible for this fork's custom changes.

## Disclaimer

This is an unofficial custom fork, not a Scopely product. No claim is made that
its custom features are approved by Scopely or exempt from account action.
Use at your own risk.

Game updates can invalidate native hooks and cause crashes or missing data.
Keep backups and disable affected features when compatibility changes.
Review configured sync destinations before enabling uploads: battle records,
participant names, and other selected data may be sent to those services.

The project retains upstream authorship and license notices.

## License

- GPLv3
