# Selected v2.0.2 Updates

This personal build selectively ports STFC-Mod/mod v2.0.2 (`96d14005bae104e11a66c9b6c2c19d68abbf76d1`). It is not a
replacement of the personal fork with the upstream tree. The existing personal version number remains unchanged;
the Windows build identity uses `personal-v202-ports-r1`.

## Fixes

- Copied below-deck tiles do not subscribe to reactive game updates. Officer level/rank changes rebuild the row.
- Saving a searched officer preset refreshes the source list as well as the filtered view.
- For website Slot 1 saves, the refresh uses a cached native row only when its slot ID, order, name and ordered
  officers match the saved slot. It never assumes the imported crew is the ship's current crew. Native Save and
  Apply are still required; this display fix does not change request authentication or server confirmation.
- Mod Settings includes Save now, unsaved-change counts, and clearer editable slider values. Save now explicitly
  writes tracked session changes once, even with automatic saving off. Conflicting/unwritable values stay unsaved.

The upstream commits are #497 (`457d81a`), #514 (`717d4dc`), #523 (`000cbe3`), #518 (`6f8c952`), #520 (`d8569b2`),
#508 (`bbbc52e`), and #525 (`78075b7`). The empty #516 commit adds no separate patch.

## Optional Settings

In the existing sections of your settings file:

```toml
[graphics]
plain_system_background = false

[ui]
sort_faction_reputation = true
artifact_hide_max_default_on = false
officer_hide_max_default_on = false
ship_can_build_default_on = false
```

These settings also have native Mod Settings controls. Personal defaults retain the existing background, unticked
filters. Side-chat controls are unchanged. Faction sorting defaults on and has a separate restart-only
`[patches] factionreputationhooks = true` install switch.

## Preserved

The custom Galaxy/Veil/Systems/Home navigation, hostile selection queue, website battlelogs, website crew transport,
Insert overlay, AI/MCP search, mining indicators and manual recall button, free reward auto-claim, ability recovery,
Python/desktop/chat protections, and disabled mod loading/transition panels remain in place. No personal token,
runtime settings, database, published release or official game installation is changed by this source update.

The upstream navigation replacement, experimental gating changes, generated example-settings workflow and deletion
of the legacy macOS launcher are not imported. Existing personal macOS packaging is retained. The optional broadcast
button change is omitted because its hook is absent from the available client dump; the existing chat hook set stays
intact.

Native tests cover settings save/reload, source-row identity and officer ordering, faction ordering, existing
personal logic, IL2CPP boundaries, and sync delivery. In-game tests are still needed for copied-tile lifecycle,
searched preset Save/Apply after website import, and background restoration when moving between system and galaxy.
