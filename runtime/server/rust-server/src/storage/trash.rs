use super::{Storage, types::LogEntryData, util};
use anyhow::{Context, Result, bail};

impl Storage {
    // Resolve only files belonging to this known entry. Unknown trash is never
    // removed by retention. Multiple matches require explicit recovery.
    pub(super) async fn existing_trash_path(
        &self,
        entry: &LogEntryData,
    ) -> Result<Option<std::path::PathBuf>> {
        let expected = Self::trash_path(&self.root, entry.entry_id, &entry.entry_type, &entry.name);
        if util::exists(&expected).await? {
            return Ok(Some(expected));
        }
        let extension = match entry.entry_type.as_str() {
            "Script" => "lua",
            "Style" => "style",
            "Language" => "lang",
            _ => "cfg",
        };
        let mut files = tokio::fs::read_dir(self.root.join(".trash")).await?;
        let mut found = None;
        while let Some(file) = files.next_entry().await? {
            let name = file.file_name();
            let Some(name) = name.to_str() else { continue };
            if Self::parse_entry_filename(name, extension)
                .is_some_and(|(id, _)| id == entry.entry_id)
            {
                if found.is_some() {
                    bail!(
                        "multiple trash files match entry {}; preserving all",
                        entry.entry_id
                    );
                }
                found = Some(file.path());
            }
        }
        Ok(found)
    }

    pub async fn move_to_trash(&self, entry_id: i32) -> Result<bool> {
        let mut state = self.inner.write().await;
        self.recover_operation(&state).await?;
        let mut next = state.clone();
        let Some(entry) = next.log.iter_mut().find(|e| e.entry_id == entry_id) else {
            return Ok(false);
        };
        if entry.deleted_at.is_some() {
            return Ok(false);
        }
        let source = Self::entry_path(&self.root, entry_id, &entry.entry_type, &entry.name);
        let destination = Self::trash_path(&self.root, entry_id, &entry.entry_type, &entry.name);
        entry.deleted_at = Some(util::unix_timestamp());
        self.commit_files(
            &mut state,
            next,
            vec![self.file_move(&source, &destination)?],
        )
        .await?;
        Ok(true)
    }

    pub async fn restore_from_trash(&self, entry_id: i32) -> Result<bool> {
        let mut state = self.inner.write().await;
        self.recover_operation(&state).await?;
        let mut next = state.clone();
        let Some(entry) = next.log.iter_mut().find(|e| e.entry_id == entry_id) else {
            return Ok(false);
        };
        if entry.deleted_at.is_none() {
            return Ok(false);
        }
        let source = self
            .existing_trash_path(entry)
            .await?
            .context("trash content is missing")?;
        let destination = Self::entry_path(&self.root, entry_id, &entry.entry_type, &entry.name);
        entry.deleted_at = None;
        self.commit_files(
            &mut state,
            next,
            vec![self.file_move(&source, &destination)?],
        )
        .await?;
        Ok(true)
    }

    pub async fn delete_from_trash(&self, entry_id: i32) -> Result<bool> {
        let mut state = self.inner.write().await;
        self.recover_operation(&state).await?;
        let Some(entry) = state.log.iter().find(|e| e.entry_id == entry_id) else {
            return Ok(false);
        };
        if entry.deleted_at.is_none() {
            return Ok(false);
        }
        let moves = match self.existing_trash_path(entry).await? {
            Some(path) => vec![self.file_delete(&path)?],
            None => Vec::new(),
        };
        let mut next = state.clone();
        next.log.retain(|e| e.entry_id != entry_id);
        self.commit_files(&mut state, next, moves).await?;
        Ok(true)
    }

    pub async fn sync_removed(&self) -> Result<Vec<LogEntryData>> {
        let mut state = self.inner.write().await;
        self.recover_operation(&state).await?;
        let mut removed = Vec::new();
        for entry in &state.log {
            let present = if entry.deleted_at.is_some() {
                self.existing_trash_path(entry).await?.is_some()
            } else {
                util::exists(&Self::entry_path(
                    &self.root,
                    entry.entry_id,
                    &entry.entry_type,
                    &entry.name,
                ))
                .await?
            };
            if !present {
                removed.push(entry.clone());
            }
        }
        if !removed.is_empty() {
            let mut next = state.clone();
            next.log
                .retain(|e| !removed.iter().any(|r| r.entry_id == e.entry_id));
            self.commit(&mut state, next).await?;
        }
        Ok(removed)
    }

    pub async fn cleanup_trash(&self) -> Result<usize> {
        let mut state = self.inner.write().await;
        self.recover_operation(&state).await?;
        let cutoff = util::unix_timestamp().saturating_sub(7 * 86400);
        let expired: Vec<_> = state
            .log
            .iter()
            .filter(|e| e.deleted_at.is_some_and(|at| at <= cutoff))
            .cloned()
            .collect();
        if expired.is_empty() {
            return Ok(0);
        }
        let mut moves = Vec::new();
        for entry in &expired {
            if let Some(path) = self.existing_trash_path(entry).await? {
                moves.push(self.file_delete(&path)?);
            }
        }
        let mut next = state.clone();
        next.log
            .retain(|e| !expired.iter().any(|old| old.entry_id == e.entry_id));
        self.commit_files(&mut state, next, moves).await?;
        tracing::info!("cleaned {} expired trash entries", expired.len());
        Ok(expired.len())
    }
}
