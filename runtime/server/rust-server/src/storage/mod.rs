mod default_style;
mod files;
mod scan;
#[cfg(test)]
mod tests;
mod transaction;
mod trash;
pub mod types;
pub mod util;

pub use self::types::{LogEntryData, ScriptRow, UserData};
pub use self::util::now_iso;

use std::path::{Path, PathBuf};
use std::sync::Arc;

use anyhow::{Context, Result};
use tokio::sync::RwLock;

use self::types::StateData;

pub struct Storage {
    root: PathBuf,
    inner: Arc<RwLock<StateData>>,
}

impl Storage {
    pub async fn load_or_init(root: PathBuf, default_avatar: &[u8]) -> Result<Self> {
        let dirs = [
            root.join("configs"),
            root.join("scripts"),
            root.join("styles"),
            root.join("languages"),
            root.join(".trash"),
        ];
        for dir in &dirs {
            tokio::fs::create_dir_all(dir)
                .await
                .with_context(|| format!("failed to create {}", dir.display()))?;
        }

        let state_path = root.join("state.json");
        let state = if state_path.exists() {
            let json = tokio::fs::read_to_string(&state_path)
                .await
                .with_context(|| format!("failed to read {}", state_path.display()))?;
            serde_json::from_str(&json).with_context(|| "failed to parse state.json")?
        } else {
            let state = StateData {
                username: "astolfo".to_string(),
                type7_blob: None,
                type7_updated_at: None,
                last_loaded_config_id: None,
                last_loaded_style_id: None,
                next_entry_id: 3,
                log: Vec::new(),
                serial: String::new(),
                created_at: util::now_iso(),
            };
            util::persist_state(&state_path, &state).await?;
            state
        };

        let avatar_path = root.join("avatar.png");
        if !avatar_path.exists() {
            tokio::fs::write(&avatar_path, default_avatar)
                .await
                .with_context(|| "failed to write default avatar")?;
        }

        let storage = Storage {
            root,
            inner: Arc::new(RwLock::new(state)),
        };

        {
            let state = storage.inner.write().await;
            storage.recover_operation(&state).await?;
        }
        storage.cleanup_trash().await?;

        Ok(storage)
    }

    pub fn root_dir(&self) -> &Path {
        &self.root
    }

    pub fn avatar_path(&self) -> PathBuf {
        self.root.join("avatar.png")
    }

    pub async fn read_avatar(&self) -> Result<Vec<u8>> {
        if let Some(profile) = self.launcher_profile().await {
            match nl_cloud_profile::read_avatar(&self.root, &profile).await {
                Ok(Some(bytes)) => return Ok(bytes),
                Ok(None) => {}
                Err(error) => {
                    tracing::warn!("launcher avatar unavailable; using legacy avatar: {error}")
                }
            }
        }
        tokio::fs::read(self.avatar_path())
            .await
            .with_context(|| "failed to read avatar")
    }

    pub async fn user_data(&self) -> UserData {
        let username = self.username().await;
        let s = self.inner.read().await;
        UserData {
            username,
            type7_blob: s.type7_blob.clone(),
            type7_updated_at: s.type7_updated_at.clone(),
            last_loaded_config_id: s.last_loaded_config_id,
            last_loaded_style_id: s.last_loaded_style_id,
            serial: s.serial.clone(),
            created_at: s.created_at.clone(),
        }
    }

    pub async fn username(&self) -> String {
        if let Some(profile) = self.launcher_profile().await {
            return profile.username;
        }
        self.inner.read().await.username.clone()
    }

    async fn launcher_profile(&self) -> Option<nl_cloud_profile::Profile> {
        match nl_cloud_profile::load(&self.root).await {
            Ok(profile) => profile,
            Err(error) => {
                tracing::warn!("launcher profile unavailable; using legacy user data: {error}");
                None
            }
        }
    }

    // ── User state ──

    pub async fn update_type7_blob(&self, blob: Option<&str>) -> Result<()> {
        let mut s = self.inner.write().await;
        let mut next = s.clone();
        next.type7_blob = blob.map(String::from);
        next.type7_updated_at = Some(util::now_iso());
        self.commit(&mut s, next).await
    }

    pub async fn set_last_loaded_config(&self, entry_id: Option<i32>) -> Result<()> {
        let mut s = self.inner.write().await;
        let mut next = s.clone();
        next.last_loaded_config_id = entry_id;
        self.commit(&mut s, next).await
    }

    pub async fn set_last_loaded_style(&self, entry_id: Option<i32>) -> Result<()> {
        let mut s = self.inner.write().await;
        let mut next = s.clone();
        next.last_loaded_style_id = entry_id;
        self.commit(&mut s, next).await
    }

    pub async fn update_last_loaded_entry(&self, entry_type: &str, entry_id: i32) -> Result<bool> {
        match entry_type {
            "Config" => {
                self.set_last_loaded_config(Some(entry_id)).await?;
                Ok(true)
            }
            "Style" => {
                self.set_last_loaded_style(Some(entry_id)).await?;
                Ok(true)
            }
            _ => Ok(false),
        }
    }

    // ── Log entries ──

    pub async fn log_entries(&self) -> Vec<LogEntryData> {
        self.inner.read().await.log.clone()
    }

    pub async fn get_log_entry(&self, entry_id: i32) -> Option<LogEntryData> {
        self.inner
            .read()
            .await
            .log
            .iter()
            .find(|e| e.entry_id == entry_id)
            .cloned()
    }

    pub async fn add_log_entry(&self, entry: LogEntryData) -> Result<()> {
        let mut s = self.inner.write().await;
        anyhow::ensure!(
            !s.log.iter().any(|e| e.entry_id == entry.entry_id),
            "entry ID already exists"
        );
        let mut next = s.clone();
        next.log.push(entry);
        self.commit(&mut s, next).await
    }

    /// Create metadata and initial content together. Ordinary entries use the
    /// current profile author; duplicates can retain their source author.
    pub async fn create_entry(
        &self,
        entry_type: &str,
        name: &str,
        content: &str,
        source_author: Option<&str>,
    ) -> Result<LogEntryData> {
        let author = match source_author {
            Some(author) => author.to_string(),
            None => self.username().await,
        };
        let mut state = self.inner.write().await;
        self.recover_operation(&state).await?;
        let mut next = state.clone();
        let mut entry_id = next.next_entry_id.max(3);
        while next.log.iter().any(|entry| entry.entry_id == entry_id) {
            entry_id = entry_id.checked_add(1).context("entry IDs exhausted")?;
        }
        next.next_entry_id = entry_id.checked_add(1).context("entry IDs exhausted")?;
        let entry = LogEntryData {
            entry_id,
            timestamp: util::unix_timestamp(),
            entry_type: entry_type.to_string(),
            author,
            name: name.to_string(),
            created_at: util::now_iso(),
            deleted_at: None,
        };
        let path = Self::entry_path(&self.root, entry_id, entry_type, name);
        next.log.push(entry.clone());
        self.commit_creation(&mut state, next, &path, content.as_bytes())
            .await?;
        Ok(entry)
    }

    pub async fn update_log_entry_name(&self, entry_id: i32, new_name: &str) -> Result<bool> {
        let mut s = self.inner.write().await;
        self.recover_operation(&s).await?;
        let mut next = s.clone();
        let Some(entry) = next.log.iter_mut().find(|e| e.entry_id == entry_id) else {
            return Ok(false);
        };
        let old_path = if entry.deleted_at.is_some() {
            self.existing_trash_path(entry)
                .await?
                .context("trash content is missing")?
        } else {
            Self::entry_path(&self.root, entry_id, &entry.entry_type, &entry.name)
        };
        anyhow::ensure!(util::exists(&old_path).await?, "entry content is missing");
        entry.name = new_name.to_string();
        let new_path = if entry.deleted_at.is_some() {
            Self::trash_path(&self.root, entry_id, &entry.entry_type, &entry.name)
        } else {
            Self::entry_path(&self.root, entry_id, &entry.entry_type, &entry.name)
        };
        let moves = if files::same_file_name(&old_path, &new_path) {
            Vec::new()
        } else {
            vec![self.file_move(&old_path, &new_path)?]
        };
        self.commit_files(&mut s, next, moves).await?;
        Ok(true)
    }

    pub async fn update_log_entry_timestamp(&self, entry_id: i32, timestamp: i32) -> Result<bool> {
        let mut s = self.inner.write().await;
        let mut next = s.clone();
        let Some(entry) = next.log.iter_mut().find(|e| e.entry_id == entry_id) else {
            return Ok(false);
        };
        entry.timestamp = timestamp;
        self.commit(&mut s, next).await?;
        Ok(true)
    }

    pub async fn next_entry_id(&self) -> Result<i32> {
        let mut s = self.inner.write().await;
        let next = s.next_entry_id;
        let mut state = s.clone();
        state.next_entry_id = next.checked_add(1).context("entry IDs exhausted")?;
        self.commit(&mut s, state).await?;
        Ok(next)
    }

    // ── Entry content (files) ──

    pub async fn read_entry_content(&self, entry_id: i32) -> Result<Option<String>> {
        let s = self.inner.read().await;
        let path = s
            .log
            .iter()
            .find(|e| e.entry_id == entry_id && e.deleted_at.is_none())
            .map(|e| Self::entry_path(&self.root, entry_id, &e.entry_type, &e.name));
        let Some(path) = path else {
            return Ok(None);
        };
        if !util::exists(&path).await? {
            return Ok(None);
        }
        tokio::fs::read_to_string(&path)
            .await
            .with_context(|| format!("failed to read {}", path.display()))
            .map(Some)
    }

    pub async fn write_entry_content(&self, entry_id: i32, content: &str) -> Result<()> {
        let s = self.inner.write().await;
        self.recover_operation(&s).await?;
        let path = s
            .log
            .iter()
            .find(|e| e.entry_id == entry_id && e.deleted_at.is_none())
            .map(|e| Self::entry_path(&self.root, entry_id, &e.entry_type, &e.name));
        let Some(path) = path else {
            anyhow::bail!("no log entry for entry_id {entry_id}")
        };
        if let Some(parent) = path.parent() {
            tokio::fs::create_dir_all(parent).await?;
        }
        util::write_atomic(&path, content.as_bytes(), true).await
    }

    pub async fn get_script_by_name(&self, name: &str) -> Result<Option<ScriptRow>> {
        let s = self.inner.read().await;
        let Some(entry) = s
            .log
            .iter()
            .find(|e| e.entry_type == "Script" && e.name == name && e.deleted_at.is_none())
        else {
            return Ok(None);
        };
        let path = Self::entry_path(&self.root, entry.entry_id, "Script", &entry.name);
        let entry_id = entry.entry_id;
        let entry_name = entry.name.clone();
        let content = if util::exists(&path).await? {
            tokio::fs::read_to_string(&path)
                .await
                .with_context(|| format!("failed to read {}", path.display()))?
        } else {
            String::new()
        };
        Ok(Some(ScriptRow {
            entry_id,
            name: entry_name,
            content,
        }))
    }

    pub(crate) async fn persist(&self, state: &StateData) -> Result<()> {
        let state_path = self.root.join("state.json");
        util::persist_state(&state_path, state).await
    }
}

impl Clone for Storage {
    fn clone(&self) -> Self {
        Storage {
            root: self.root.clone(),
            inner: Arc::clone(&self.inner),
        }
    }
}
