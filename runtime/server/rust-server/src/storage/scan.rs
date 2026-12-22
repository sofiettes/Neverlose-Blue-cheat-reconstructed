use super::{Storage, types::LogEntryData, util};
use anyhow::{Context, Result};

impl Storage {
    pub async fn entry_exists(&self, entry_id: i32) -> bool {
        let state = self.inner.read().await;
        let Some(entry) = state
            .log
            .iter()
            .find(|e| e.entry_id == entry_id && e.deleted_at.is_none())
        else {
            return false;
        };
        util::exists(&Self::entry_path(
            &self.root,
            entry_id,
            &entry.entry_type,
            &entry.name,
        ))
        .await
        .unwrap_or(false)
    }

    pub async fn scan_new_content(&self) -> Result<Vec<LogEntryData>> {
        self.scan_for_new(false).await
    }
    pub async fn scan_new_trash(&self) -> Result<Vec<LogEntryData>> {
        self.scan_for_new(true).await
    }

    async fn scan_for_new(&self, trash: bool) -> Result<Vec<LogEntryData>> {
        struct Found {
            path: std::path::PathBuf,
            kind: String,
            id: Option<i32>,
            name: String,
        }
        let author = self.username().await;
        // Scan under the same lock as rename/trash/restore. A scan must never
        // apply paths captured before a managed file transition completed.
        let mut state = self.inner.write().await;
        self.recover_operation(&state).await?;
        let mut found = Vec::new();
        let dirs: Vec<_> = if trash {
            vec![(".trash", "", "")]
        } else {
            vec![
                ("configs", "Config", "cfg"),
                ("scripts", "Script", "lua"),
                ("styles", "Style", "style"),
                ("languages", "Language", "lang"),
            ]
        };
        for (dir, kind, extension) in dirs {
            let mut files = tokio::fs::read_dir(self.root.join(dir)).await?;
            while let Some(file) = files.next_entry().await? {
                if !file.file_type().await?.is_file() {
                    continue;
                }
                let path = file.path();
                let ext = path
                    .extension()
                    .and_then(|e| e.to_str())
                    .unwrap_or("")
                    .to_ascii_lowercase();
                let kind = if trash {
                    match ext.as_str() {
                        "cfg" => "Config",
                        "lua" => "Script",
                        "style" => "Style",
                        "lang" => "Language",
                        _ => continue,
                    }
                } else {
                    if ext != extension {
                        continue;
                    }
                    kind
                };
                let Some(name) = path.file_name().and_then(|n| n.to_str()) else {
                    continue;
                };
                // The recognized extension can differ in case on Windows.
                let stem = &name[..name.len() - ext.len() - 1];
                let (id, name) = match stem.split_once('_') {
                    Some((id, name)) => match id.parse::<i32>() {
                        Ok(id) if id >= 0 => (Some(id), name.to_string()),
                        _ => (None, stem.to_string()),
                    },
                    None => (None, stem.to_string()),
                };
                if trash && id.is_none() {
                    continue;
                }
                found.push(Found {
                    path,
                    kind: kind.to_string(),
                    id,
                    name,
                });
            }
        }
        let mut next = state.clone();
        // Reserve explicitly named IDs before assigning IDs to plain filenames;
        // filesystem enumeration order must not create destination collisions.
        if let Some(maximum) = found.iter().filter_map(|item| item.id).max() {
            if maximum >= next.next_entry_id {
                next.next_entry_id = maximum.checked_add(1).context("entry IDs exhausted")?;
            }
        }
        let mut moves = Vec::new();
        let mut added = Vec::new();
        for item in found {
            if !util::exists(&item.path).await? {
                continue;
            }
            if trash
                && item
                    .id
                    .is_some_and(|id| next.log.iter().any(|e| e.entry_id == id))
            {
                continue;
            }
            let existing = item.id.and_then(|id| {
                next.log
                    .iter()
                    .position(|e| e.entry_id == id && e.entry_type == item.kind)
            });
            if let Some(position) = existing {
                let entry = &next.log[position];
                if trash {
                    continue;
                } // Preserve unknown duplicate trash bytes.
                let expected =
                    Self::entry_path(&self.root, entry.entry_id, &entry.entry_type, &entry.name);
                if entry.deleted_at.is_none() && super::files::same_file_name(&expected, &item.path)
                {
                    continue;
                }
                let old_present = if entry.deleted_at.is_some() {
                    self.existing_trash_path(entry).await?.is_some()
                } else {
                    util::exists(&expected).await?
                };
                if !old_present {
                    // A real external rename/restore keeps its published entry ID.
                    let mut changed = entry.clone();
                    changed.name =
                        unique_name(&next.log, &item.kind, &item.name, Some(changed.entry_id));
                    changed.deleted_at = None;
                    let desired = Self::entry_path(
                        &self.root,
                        changed.entry_id,
                        &changed.entry_type,
                        &changed.name,
                    );
                    if !super::files::same_file_name(&item.path, &desired) {
                        moves.push(self.file_move(&item.path, &desired)?);
                    }
                    next.log[position] = changed.clone();
                    added.push(changed);
                    continue;
                }
            }
            let name = unique_name(&next.log, &item.kind, &item.name, None);
            let mut id = item
                .id
                .filter(|id| !next.log.iter().any(|e| e.entry_id == *id))
                .unwrap_or(next.next_entry_id.max(3));
            while next.log.iter().any(|e| e.entry_id == id) {
                id = id.checked_add(1).context("entry IDs exhausted")?;
            }
            let entry = LogEntryData {
                entry_id: id,
                timestamp: util::unix_timestamp(),
                entry_type: item.kind,
                author: author.clone(),
                name,
                created_at: util::now_iso(),
                deleted_at: trash.then(util::unix_timestamp),
            };
            if !trash {
                let desired = Self::entry_path(&self.root, id, &entry.entry_type, &entry.name);
                if !super::files::same_file_name(&item.path, &desired) {
                    moves.push(self.file_move(&item.path, &desired)?);
                }
            } else {
                let desired = Self::trash_path(&self.root, id, &entry.entry_type, &entry.name);
                if !super::files::same_file_name(&item.path, &desired) {
                    moves.push(self.file_move(&item.path, &desired)?);
                }
            }
            if id >= next.next_entry_id {
                next.next_entry_id = id.checked_add(1).context("entry IDs exhausted")?;
            }
            next.log.push(entry.clone());
            added.push(entry);
        }
        if !added.is_empty() {
            self.commit_files(&mut state, next, moves).await?;
        }
        Ok(added)
    }
}

fn unique_name(log: &[LogEntryData], kind: &str, name: &str, except: Option<i32>) -> String {
    let mut chosen = name.to_string();
    let mut suffix = 2;
    while log
        .iter()
        .any(|e| e.entry_type == kind && e.name == chosen && Some(e.entry_id) != except)
    {
        chosen = format!("{name} ({suffix})");
        suffix += 1;
    }
    chosen
}
