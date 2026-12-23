# Personal Overlay Development Build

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
