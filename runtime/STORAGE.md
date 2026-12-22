# Local storage

The launcher and local server share a cloud directory, normally `nl_cloud`.
They own different files:

| File | Writer | Readers |
| --- | --- | --- |
| `state.json` | Server | Server and launcher |
| `launcher-profile.json` | Launcher | Launcher and server |
| `launcher-avatars/avatar-*.png` | Launcher, on upload | Launcher and server |
| Config, script, style and language files; `.trash` | Server and filesystem watcher | Server |

The launcher reads server metadata to display configurations, but never saves
that snapshot back to `state.json`. Both applications must be rebuilt together
to use the separate profile file. With no profile file, the legacy username in
`state.json` and the existing `avatar.png` remain readable; no migration is
required. Existing JPEG, GIF and WebP avatars keep their legacy read support.
New uploads use the PNG produced by the launcher's existing crop control.

Profile saves write a new avatar asset before atomically replacing its JSON
reference. A failed save keeps the previous profile and image. Older assets are
retained so readers can finish using a profile snapshot during a save.

## Server file operations

Managed file moves and metadata publication hold the same storage write lock
used by the watcher. JSON and content writes use temporary files and atomic
replacement. Moves never replace an existing destination.

The server records file transitions in `.storage-operation.json` before moving
files. Recovery completes a committed transition or rolls back an uncommitted
one. If both filenames exist or metadata cannot be matched to the journal,
recovery returns an error and preserves the files. Preserve the journal and
both copies when investigating that error; deleting either can discard the
information needed to recover.

A crash before a creation journal exists can leave an unindexed hidden
`.pending-create-UUID` staging file. The watcher ignores it and preserves its
bytes. Recovery does not guess whether an unjournaled file can be deleted.

Trash expires seven days after its recorded `deleted_at`, independent of the
file's modification time. Cleanup removes only known expired entries. The
watcher can import an unindexed trash file with a recognized entry ID and
extension; it receives a fresh deletion time and the full retention period.
Other unindexed files are preserved.

## Checks

These commands use generated fixtures in temporary directories, without
starting the server or requiring the original runtime assets:

```powershell
cargo test --manifest-path shared/cloud-profile/Cargo.toml --locked
cargo test --manifest-path runtime/server/rust-server/Cargo.toml --lib --locked
```

The tests cover retention, failed saves, filename collisions, interrupted
transitions, watcher concurrency and profile ownership. They do not establish
gameplay correctness or recovery from every hardware/filesystem failure.
