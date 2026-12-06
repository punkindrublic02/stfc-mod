# Custom Mod Source Snapshot

This branch contains the native custom mod source snapshot from 2026-12-06.
It preserves the existing fork history rather than replacing the default branch.

Included: native mod source, protobuf schemas, journal decoder tests, overlay,
chat protection, installer scripts, build files, and bundled source dependencies.

Excluded: personal configuration and tokens, game binaries, build output, logs,
databases, certificates, model downloads, and the separate local Python/dashboard
workspace under `mods/db`. Existing local sidecar services are not distributed
by this snapshot.

The journal sync path decodes game protobuf responses and uploads the existing
JSON battle-log format. See `journal-protobuf-sync.md` for details.

This is a source publication, not a newly validated binary release. The custom
Windows build uses Python 3.12 development files (`PYTHON_ROOT`, default
`C:/Python312`) and the import library in `mods/src/il2cpp/GameAssembly.lib`.
No new game session or cross-platform build was validated for this publication.
