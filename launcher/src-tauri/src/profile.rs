//! Launcher preferences are separate from the server-owned cloud state.
use std::path::Path;

use base64::Engine as _;
use serde::{Deserialize, Serialize};

use crate::error::LauncherError;

#[derive(Debug, Default, Deserialize)]
#[serde(default)]
pub(crate) struct CloudState {
    pub username: String,
    pub type7_blob: Option<String>,
    pub last_loaded_config_id: Option<i32>,
    pub last_loaded_style_id: Option<i32>,
    pub log: Vec<LogEntry>,
}

#[derive(Debug, Deserialize)]
pub(crate) struct LogEntry {
    pub entry_id: i32,
    pub entry_type: String,
    pub name: String,
    #[serde(default)]
    pub deleted_at: Option<i32>,
}

#[derive(Debug, Serialize)]
pub struct LauncherSettings {
    pub username: String,
    pub avatar_data_url: Option<String>,
    pub selected_config_id: Option<i32>,
    pub configs: Vec<ConfigEntry>,
}

#[derive(Debug, Serialize)]
pub struct ConfigEntry {
    pub entry_id: i32,
    pub name: String,
}

fn profile_error(error: nl_cloud_profile::ProfileError) -> LauncherError {
    match error {
        nl_cloud_profile::ProfileError::Validation(message) => {
            LauncherError::Validation(message.into())
        }
        nl_cloud_profile::ProfileError::Json(error) => LauncherError::SerdeJson(error.to_string()),
        other => LauncherError::Io(other.to_string()),
    }
}

pub(crate) async fn read_cloud_state(root: &Path) -> Result<CloudState, LauncherError> {
    let path = root.join("state.json");
    let bytes = match tokio::fs::read(&path).await {
        Ok(bytes) => bytes,
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => {
            return Ok(CloudState::default())
        }
        Err(error) => {
            return Err(LauncherError::Io(format!(
                "failed to read {}: {error}",
                path.display()
            )))
        }
    };
    serde_json::from_slice(&bytes).map_err(|error| {
        LauncherError::SerdeJson(format!("failed to parse {}: {error}", path.display()))
    })
}

fn settings(
    state: CloudState,
    username: String,
    avatar_data_url: Option<String>,
) -> LauncherSettings {
    LauncherSettings {
        username,
        avatar_data_url,
        selected_config_id: state.last_loaded_config_id,
        configs: state
            .log
            .into_iter()
            .filter(|entry| entry.entry_type == "Config" && entry.deleted_at.is_none())
            .map(|entry| ConfigEntry {
                entry_id: entry.entry_id,
                name: entry.name,
            })
            .collect(),
    }
}

pub(crate) async fn read_settings_in(root: &Path) -> Result<LauncherSettings, LauncherError> {
    let state = read_cloud_state(root).await?;
    let profile = nl_cloud_profile::load(root).await.map_err(profile_error)?;
    let username = profile
        .as_ref()
        .map(|profile| profile.username.clone())
        .unwrap_or_else(|| state.username.clone());
    let avatar = load_avatar_data_url(root, profile.as_ref()).await?;
    Ok(settings(state, username, avatar))
}

pub(crate) async fn save_profile_in(
    root: &Path,
    username: String,
    avatar_bytes: Option<Vec<u8>>,
) -> Result<LauncherSettings, LauncherError> {
    // Parse the read-only server snapshot before committing launcher preferences.
    // The returned config list is a snapshot; it is never serialized back.
    let state = read_cloud_state(root).await?;
    let profile = nl_cloud_profile::save_with_avatar(root, &username, avatar_bytes.as_deref())
        .await
        .map_err(profile_error)?;
    let avatar = load_avatar_data_url(root, Some(&profile)).await?;
    Ok(settings(state, profile.username, avatar))
}

async fn load_avatar_data_url(
    root: &Path,
    profile: Option<&nl_cloud_profile::Profile>,
) -> Result<Option<String>, LauncherError> {
    let owned = match profile {
        Some(profile) => nl_cloud_profile::read_avatar(root, profile)
            .await
            .map_err(profile_error)?,
        None => None,
    };
    let bytes = match owned {
        Some(bytes) => bytes,
        None => {
            let path = root.join("avatar.png");
            match tokio::fs::read(&path).await {
                Ok(bytes) => bytes,
                Err(error) if error.kind() == std::io::ErrorKind::NotFound => return Ok(None),
                Err(error) => {
                    return Err(LauncherError::Io(format!(
                        "failed to read {}: {error}",
                        path.display()
                    )))
                }
            }
        }
    };
    let mime = image_mime_type(&bytes).unwrap_or("image/png");
    Ok(Some(format!(
        "data:{mime};base64,{}",
        base64::engine::general_purpose::STANDARD.encode(bytes)
    )))
}

fn image_mime_type(bytes: &[u8]) -> Option<&'static str> {
    if bytes.starts_with(&[0x89, b'P', b'N', b'G', 0x0D, 0x0A, 0x1A, 0x0A]) {
        return Some("image/png");
    }
    if bytes.starts_with(&[0xFF, 0xD8, 0xFF]) {
        return Some("image/jpeg");
    }
    if bytes.starts_with(b"GIF87a") || bytes.starts_with(b"GIF89a") {
        return Some("image/gif");
    }
    if bytes.len() >= 12 && bytes.starts_with(b"RIFF") && &bytes[8..12] == b"WEBP" {
        return Some("image/webp");
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::path::PathBuf;
    use std::sync::atomic::{AtomicU64, Ordering};
    static NEXT_ROOT: AtomicU64 = AtomicU64::new(0);

    struct TestRoot(PathBuf);
    impl TestRoot {
        fn new() -> Self {
            let path = std::env::temp_dir().join(format!(
                "nl-launcher-profile-test-{}-{}-{}",
                std::process::id(),
                std::time::SystemTime::now()
                    .duration_since(std::time::UNIX_EPOCH)
                    .unwrap()
                    .as_nanos(),
                NEXT_ROOT.fetch_add(1, Ordering::Relaxed)
            ));
            std::fs::create_dir(&path).unwrap();
            Self(path)
        }
        fn path(&self) -> &Path {
            &self.0
        }
    }
    impl Drop for TestRoot {
        fn drop(&mut self) {
            assert!(self.0.starts_with(std::env::temp_dir()));
            assert!(self
                .0
                .file_name()
                .unwrap()
                .to_string_lossy()
                .starts_with("nl-launcher-profile-test-"));
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }

    async fn legacy_state(root: &Path) -> Vec<u8> {
        let bytes = br#"{"username":"a legacy name longer than thirty-two characters is preserved","last_loaded_config_id":7,"last_loaded_style_id":2,"next_entry_id":100,"serial":"keep","unknown":{"keep":true},"log":[{"entry_id":7,"entry_type":"Config","name":"My config"}]}"#.to_vec();
        tokio::fs::write(root.join("state.json"), &bytes)
            .await
            .unwrap();
        bytes
    }

    #[tokio::test]
    async fn missing_sidecar_reads_legacy_username_and_jpeg_without_migrating_server_state() {
        let root = TestRoot::new();
        let before = legacy_state(root.path()).await;
        let jpeg = [0xFF, 0xD8, 0xFF, 0xD9];
        tokio::fs::write(root.path().join("avatar.png"), jpeg)
            .await
            .unwrap();
        let result = read_settings_in(root.path()).await.unwrap();
        assert_eq!(
            result.username,
            "a legacy name longer than thirty-two characters is preserved"
        );
        assert!(result
            .avatar_data_url
            .unwrap()
            .starts_with("data:image/jpeg;base64,"));
        assert_eq!(result.selected_config_id, Some(7));
        assert_eq!(result.configs[0].name, "My config");
        assert!(!root.path().join(nl_cloud_profile::PROFILE_FILE).exists());
        assert_eq!(
            tokio::fs::read(root.path().join("state.json"))
                .await
                .unwrap(),
            before
        );
    }

    #[tokio::test]
    async fn profile_edit_creates_only_sidecar_and_keeps_all_server_metadata() {
        let root = TestRoot::new();
        let before = legacy_state(root.path()).await;
        let png_header = [0x89, b'P', b'N', b'G', 13, 10, 26, 10];
        tokio::fs::write(root.path().join("avatar.png"), png_header)
            .await
            .unwrap();
        let result = save_profile_in(root.path(), "  Changed  ".into(), None)
            .await
            .unwrap();
        assert_eq!(result.username, "Changed");
        assert!(result
            .avatar_data_url
            .unwrap()
            .starts_with("data:image/png;base64,"));
        assert_eq!(
            tokio::fs::read(root.path().join("state.json"))
                .await
                .unwrap(),
            before
        );
        assert_eq!(
            tokio::fs::read(root.path().join("avatar.png"))
                .await
                .unwrap(),
            png_header
        );
        assert_eq!(
            read_settings_in(root.path()).await.unwrap().username,
            "Changed"
        );
    }

    #[tokio::test]
    async fn invalid_new_avatar_cannot_partially_commit_username() {
        let root = TestRoot::new();
        let state = legacy_state(root.path()).await;
        nl_cloud_profile::save(root.path(), &nl_cloud_profile::Profile::new("Original"))
            .await
            .unwrap();
        let path = root.path().join(nl_cloud_profile::PROFILE_FILE);
        let before = tokio::fs::read(&path).await.unwrap();
        assert!(save_profile_in(root.path(), "Changed".into(), Some(vec![]))
            .await
            .is_err());
        assert!(
            save_profile_in(root.path(), "Changed".into(), Some(b"not a PNG".to_vec()))
                .await
                .is_err()
        );
        assert_eq!(tokio::fs::read(&path).await.unwrap(), before);
        assert_eq!(
            tokio::fs::read(root.path().join("state.json"))
                .await
                .unwrap(),
            state
        );
        assert!(!root.path().join("launcher-avatars").exists());
    }

    #[tokio::test]
    async fn first_profile_save_does_not_create_server_state() {
        let root = TestRoot::new();
        let result = save_profile_in(root.path(), "First".into(), None)
            .await
            .unwrap();
        assert_eq!(result.username, "First");
        assert_eq!(result.configs.len(), 0);
        assert!(!root.path().join("state.json").exists());
    }
}
