# Private Message Protection

Open the in-game overlay with Insert and select **PM Protection**.

If the game was running during the build, the DLL is staged at `build/windows/x64/pm-protection/version.dll`.
Close the game and run `scripts/install-pm-protection.ps1`. The installer keeps a backup of the existing DLL
and verifies the installed file. It will not close the game for you.

- **Alliance + approved** allows your current alliance roster and explicitly approved player IDs.
- **Approved only** allows only explicitly approved player IDs.
- Unapproved incoming PMs are quarantined before the normal live message dispatch and notification paths.
- Your own outgoing messages, game admin messages and other chat channels are allowed.
- The filter waits until the logged-in player identity is available. The overlay shows this state.
- Same-server approval is not implemented: channel server information is not reliable proof of a sender's home server.

The review list holds the most recent 200 filtered messages in memory. **Approve** allows future messages
from that player ID, even if they rename themselves. It does not replay old messages into game chat.
**Clear review list** deletes the local review entries. Private message text is not saved or uploaded by this feature.

Approvals and overlay settings are saved per player account beside the mod configuration, in
`community_patch_settings.toml.private-chat.json` (or the corresponding custom configuration filename).
Membership snapshots are refreshed from the game's loaded local alliance profile, not from sender names or tags.
Open the alliance member view if the roster is unavailable. A failed refresh retains the last successful
in-session snapshot; changing alliance or player account clears that snapshot.

## Optional Game Blocking

**Also block unapproved senders in game** uses the game's `ChatManager.MuteUser(string)` method,
resolved by parameter type. Requests run on the game thread, at most one every five seconds.
Blocking is disabled by default. If the method is unavailable, quarantine still works and the overlay
disables game-blocking controls. A requested block is not confirmation of server acceptance.
In alliance approval mode, game-block requests pause until the alliance roster is available.

Game blocking can affect that player's messages outside private chat and across devices. Approving someone
locally does not undo an existing game block; remove that block from the game's blocked-player list.

## Initial Settings

```toml
[private_chat]
enabled = true
allow_alliance = true
auto_block = false
approved_player_ids = "player-id-one,player-id-two"
```

Saved per-account overlay settings take precedence on later launches. Initial IDs apply to accounts
without saved approvals. Turn **Filter private messages** off in the overlay to disable filtering.
`patches.chatpatches` must also be enabled. Protection applies to the running modded PC client;
cached message history and notifications outside that client are not retroactively removed.

## Verification

Run `xmake build private-chat-tests` and `xmake run private-chat-tests` for policy and persistence checks.
After installing the rebuilt DLL and restarting the game, check for
`[PM Filter] Private-message dispatch filter installed` in the mod log. Verify with a permitted test account:
unapproved PMs appear in the review list, approved PMs appear in game, and alliance chat remains unchanged.
