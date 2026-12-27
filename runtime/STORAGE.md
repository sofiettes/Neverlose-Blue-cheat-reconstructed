# Local storage

The launcher and local server share a cloud directory, normally `nl_cloud`.
Each application owns a separate set of files.

| File | Writer | Readers |
| --- | --- | --- |
| `state.json` | Server | Server and launcher |
| `launcher-profile.json` | Launcher | Launcher and server |
| `launcher-avatars/avatar-*.png` | Launcher, on upload | Launcher and server |
| Config, script, style and language files, including `.trash` | Server and filesystem watcher | Server |

The launcher reads server metadata to display configurations, but never saves
that snapshot back to `state.json`. Both applications must be rebuilt together
to use the separate profile file. With no profile file, the legacy username in
`state.json` and the existing `avatar.png` remain readable without migration.
Existing JPEG, GIF and WebP avatars keep their legacy read support.
New uploads use the PNG produced by the launcher's existing crop control.

Profile saves write a new avatar asset before atomically replacing its JSON
reference. A failed save keeps the previous profile and image. Older assets are
retained so readers can finish using a profile snapshot during a save.
A username-only edit checks the current PNG. If that image is damaged, a
new upload can replace the reference while preserving the original file.

## Server file operations

Managed file moves and metadata publication hold the same storage write lock
used by the watcher. JSON and content writes use temporary files and atomic
replacement. Moves never replace an existing destination.

The server records file transitions in `.storage-operation.json` before moving
files. Recovery completes a committed transition or rolls back an uncommitted
one. If both filenames exist or metadata cannot be matched to the journal,
recovery returns an error and preserves the files. Preserve the journal and
both copies when investigating that error. Deleting either can discard the
information needed to recover.

A crash before a creation journal exists can leave an unindexed hidden
`.pending-create-UUID` staging file. The watcher ignores it and preserves its
bytes. Recovery does not guess whether an unjournaled file can be deleted.

Trash expires seven days after its recorded `deleted_at`, independent of the
file's modification time. Cleanup removes only known expired entries. The
watcher can import an unindexed trash file with a recognized entry ID and
extension. It receives a fresh deletion time and the full retention period.
Other unindexed files are preserved.

## Following a change through the code

| Question | Where to start | What to follow |
| --- | --- | --- |
| When does a new avatar become visible? | [Shared profile library](../shared/cloud-profile/src/lib.rs) | `save_with_avatar` writes the PNG with `create_synced`, then `persist` replaces the profile JSON. |
| Which username does the server use? | [Storage entry points](server/rust-server/src/storage/mod.rs) | `username` reads the launcher profile first and falls back to the server state. |
| Why did an external rename keep its ID? | [Directory scans](server/rust-server/src/storage/scan.rs) | `scan_for_new` checks the previous file before reusing an existing ID. |
| How does the server recover after a crash? | [Transactions](server/rust-server/src/storage/transaction.rs) | `recover_operation` compares the saved state with the journal before deciding which moves to finish or undo. |
| Which files can expire? | [Trash retention](server/rust-server/src/storage/trash.rs) | `cleanup_trash` uses the recorded deletion time and `existing_trash_path` resolves the file. |

## Checks

Run these commands from the repository root. They use generated fixtures in
temporary directories without starting the server or requiring runtime assets.

```powershell
cargo test --manifest-path shared/cloud-profile/Cargo.toml --locked
cargo test --manifest-path runtime/server/rust-server/Cargo.toml --lib --locked
```

The tests cover retention, failed saves, filename collisions, interrupted
transitions, watcher concurrency and profile ownership. They do not establish
gameplay correctness or recovery from every hardware/filesystem failure.
