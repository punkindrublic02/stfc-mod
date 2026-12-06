# STFC Streaming Setup

## Start

From the repo root:

```powershell
.\scripts\start_stream_stack.ps1
```

OBS browser source:

```text
http://127.0.0.1:8088/overlay
```

Health check:

```text
http://127.0.0.1:8088/health
```

Now-playing text file:

```text
S:\stfc-patch\stfc-mod-dev\mods\db\now_playing.txt
```

## Stop

```powershell
.\scripts\stop_stream_stack.ps1
```

## Notes

- The overlay reads fast battle facts from `stfc_battle_quick_facts`.
- Database path precedence is: `-DbPath`, then `STFC_DB_PATH`, then `C:\Database\combatlogs.db`.
- The browser overlay avoids slow views during OBS polling.
- Use `-DbPath` if the DB moves:

```powershell
.\scripts\start_stream_stack.ps1 -DbPath "C:\Database\combatlogs.db"
```
