# Journal Protobuf Compatibility

The November 2026 client returns `/journals/get` as `application/x-protobuf`.
`journal_decoder.cc` supports direct journal messages, battle-report entity groups (221), JSON entity
groups (42), and the original JSON response. It checks the journal ID before uploading a result.

The journal field numbers/types were extracted from the installed November 12 client metadata using
Il2CppDumper. The newly extracted `JournalResponse` and related fields are in
`mods/src/prime/proto/Digit.PrimeServer.Models.proto`; no speculative wire-field matching is used.

The output remains `{type: "battlelog", names: ..., journal: ...}` for local-sync and website targets.
The converter preserves numeric IDs, parses numeric battle-log strings as numeric tokens, restores
legacy fleet map/HP/component shapes and officer slot ordering, and retains cargo/context information.
Profile enrichment accepts JSON and protobuf. An enrichment failure does not discard the journal.
Unknown future fields require schema updates; this is not a lossless archive of all game metadata.

Failed journal downloads or decodes no longer enter the persisted sent-ID cache. Successful enqueueing
for upload does not prove that the remote endpoint committed the battle to its database.

## Installation

Close the game, then run `scripts/install-journal-sync.ps1`. It backs up the previous DLL and verifies
the replacement. The staged build is `build/windows/x64/journal-protobuf/version.dll`.

Older mod builds cached IDs before decoding their journals. To recover that recent backlog, use
`scripts/install-journal-sync.ps1 -ReplayRecent`, then open battle history. This archives the old
cache and permits recent IDs to be fetched again, including some already uploaded battles.

## Verification

Run `xmake build journal-decoder-tests` followed by `xmake run journal-decoder-tests`.
After a real game request, look for `[Sync] Decoded journal ... for JSON upload`, followed by upload
responses. Verify the battle in the destination database; an HTTP 200 download alone is insufficient.
