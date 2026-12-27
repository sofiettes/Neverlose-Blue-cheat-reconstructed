//! Launcher-owned preferences. The server's state.json is never modified here.
//!
//! An avatar is written to a new immutable asset first. Replacing the profile
//! JSON then commits its username and avatar reference together. Existing assets
//! are retained so readers of an earlier profile can finish safely.

use std::fmt;
use std::io;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};

use serde::{Deserialize, Serialize};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::sync::Mutex;

pub const PROFILE_FILE: &str = "launcher-profile.json";
const AVATAR_DIR: &str = "launcher-avatars";
const MAX_AVATAR_BYTES: usize = 8 * 1024 * 1024;
const MAX_DECODED_BYTES: usize = 64 * 1024 * 1024;
const MAX_AVATAR_DIMENSION: u32 = 4096;
static NEXT_FILE: AtomicU64 = AtomicU64::new(0);
static SAVE_LOCK: Mutex<()> = Mutex::const_new(());

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Profile {
    pub username: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub avatar: Option<String>,
}

impl Profile {
    pub fn new(username: impl Into<String>) -> Self {
        Self {
            username: username.into(),
            avatar: None,
        }
    }
}

#[derive(Debug)]
pub enum ProfileError {
    Io {
        operation: &'static str,
        path: PathBuf,
        source: io::Error,
    },
    Json(serde_json::Error),
    Validation(&'static str),
}

impl fmt::Display for ProfileError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::Io {
                operation,
                path,
                source,
            } => write!(f, "failed to {operation} {}: {source}", path.display()),
            Self::Json(error) => write!(f, "invalid launcher profile JSON: {error}"),
            Self::Validation(message) => f.write_str(message),
        }
    }
}

impl std::error::Error for ProfileError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            Self::Io { source, .. } => Some(source),
            Self::Json(source) => Some(source),
            Self::Validation(_) => None,
        }
    }
}

pub type Result<T> = std::result::Result<T, ProfileError>;

fn io_error(operation: &'static str, path: &Path, source: io::Error) -> ProfileError {
    ProfileError::Io {
        operation,
        path: path.to_owned(),
        source,
    }
}

pub fn validate_username(username: &str) -> Result<String> {
    let username = username.trim();
    if username.is_empty() {
        return Err(ProfileError::Validation("profile name cannot be empty"));
    }
    Ok(username.to_owned())
}

fn validate_avatar_reference(reference: &str) -> Result<()> {
    let Some(name) = reference.strip_prefix("launcher-avatars/avatar-") else {
        return Err(ProfileError::Validation(
            "profile avatar is not an owned relative asset",
        ));
    };
    let Some(token) = name.strip_suffix(".png") else {
        return Err(ProfileError::Validation(
            "profile avatar is not an owned PNG asset",
        ));
    };
    if token.is_empty()
        || token.len() > 96
        || !token.bytes().all(|c| c.is_ascii_digit() || c == b'-')
    {
        return Err(ProfileError::Validation(
            "profile avatar has an invalid asset name",
        ));
    }
    Ok(())
}

fn normalized(mut profile: Profile) -> Result<Profile> {
    profile.username = validate_username(&profile.username)?;
    if let Some(reference) = &profile.avatar {
        validate_avatar_reference(reference)?;
    }
    Ok(profile)
}

/// Missing sidecar means callers should retain their legacy state.json fallback.
/// Invalid sidecars return an error and are never silently rewritten.
pub async fn load(root: &Path) -> Result<Option<Profile>> {
    let path = root.join(PROFILE_FILE);
    let bytes = match tokio::fs::read(&path).await {
        Ok(bytes) => bytes,
        Err(error) if error.kind() == io::ErrorKind::NotFound => return Ok(None),
        Err(error) => return Err(io_error("read", &path, error)),
    };
    let profile = serde_json::from_slice(&bytes).map_err(ProfileError::Json)?;
    normalized(profile).map(Some)
}

/// Returns only the profile-owned avatar, or None for legacy avatar.png fallback.
pub async fn read_avatar(root: &Path, profile: &Profile) -> Result<Option<Vec<u8>>> {
    let Some(reference) = &profile.avatar else {
        return Ok(None);
    };
    validate_avatar_reference(reference)?;
    let path = root.join(reference);
    let file = tokio::fs::File::open(&path)
        .await
        .map_err(|error| io_error("read", &path, error))?;
    let mut bytes = Vec::new();
    file.take((MAX_AVATAR_BYTES + 1) as u64)
        .read_to_end(&mut bytes)
        .await
        .map_err(|error| io_error("read", &path, error))?;
    validated_png(bytes).await.map(Some)
}

fn validate_png(bytes: &[u8]) -> Result<()> {
    if bytes.is_empty() || bytes.len() > MAX_AVATAR_BYTES {
        return Err(ProfileError::Validation(
            "profile PNG must contain between 1 byte and 8 MiB",
        ));
    }
    let decoder = png::Decoder::new_with_limits(
        bytes,
        png::Limits {
            bytes: MAX_DECODED_BYTES,
        },
    );
    let mut reader = decoder
        .read_info()
        .map_err(|_| ProfileError::Validation("profile image was not a complete PNG"))?;
    let info = reader.info();
    if info.width == 0
        || info.height == 0
        || info.width > MAX_AVATAR_DIMENSION
        || info.height > MAX_AVATAR_DIMENSION
    {
        return Err(ProfileError::Validation(
            "profile PNG dimensions exceed the supported limit",
        ));
    }
    let size = reader.output_buffer_size();
    if size > MAX_DECODED_BYTES {
        return Err(ProfileError::Validation(
            "profile PNG decoded size exceeds the supported limit",
        ));
    }
    let mut output = vec![0; size];
    reader
        .next_frame(&mut output)
        .map_err(|_| ProfileError::Validation("profile image was not a complete PNG"))?;
    // Reading the final chunks verifies the PNG terminator and trailing CRCs too.
    reader
        .finish()
        .map_err(|_| ProfileError::Validation("profile image was not a complete PNG"))?;
    Ok(())
}

async fn validated_png(bytes: Vec<u8>) -> Result<Vec<u8>> {
    tokio::task::spawn_blocking(move || {
        validate_png(&bytes)?;
        Ok(bytes)
    })
    .await
    .map_err(|_| ProfileError::Validation("profile PNG validation could not finish"))?
}

fn unique_token() -> String {
    format!(
        "{}-{}-{}",
        std::process::id(),
        SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap_or_default()
            .as_nanos(),
        NEXT_FILE.fetch_add(1, Ordering::Relaxed)
    )
}

async fn create_unique(
    directory: &Path,
    prefix: &str,
    suffix: &str,
) -> Result<(PathBuf, tokio::fs::File)> {
    for _ in 0..16 {
        let path = directory.join(format!("{prefix}{}{suffix}", unique_token()));
        match tokio::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&path)
            .await
        {
            Ok(file) => return Ok((path, file)),
            Err(error) if error.kind() == io::ErrorKind::AlreadyExists => continue,
            Err(error) => return Err(io_error("create", &path, error)),
        }
    }
    Err(ProfileError::Validation(
        "could not allocate a unique profile staging file",
    ))
}

/// Close the file before a caller renames it or we clean up a failed write.
async fn create_synced(
    directory: &Path,
    prefix: &str,
    suffix: &str,
    bytes: &[u8],
) -> Result<PathBuf> {
    let (path, mut file) = create_unique(directory, prefix, suffix).await?;
    let result = match file.write_all(bytes).await {
        Ok(()) => file
            .sync_all()
            .await
            .map_err(|error| io_error("sync", &path, error)),
        Err(error) => Err(io_error("write", &path, error)),
    };
    drop(file);
    if let Err(error) = result {
        let _ = tokio::fs::remove_file(&path).await;
        return Err(error);
    }
    Ok(path)
}

#[cfg(windows)]
async fn replace(from: &Path, to: &Path) -> io::Result<()> {
    use std::os::windows::ffi::OsStrExt;
    use windows_sys::Win32::Storage::FileSystem::{
        MoveFileExW, MOVEFILE_REPLACE_EXISTING, MOVEFILE_WRITE_THROUGH,
    };
    let from: Vec<u16> = from.as_os_str().encode_wide().chain(Some(0)).collect();
    let to: Vec<u16> = to.as_os_str().encode_wide().chain(Some(0)).collect();
    tokio::task::spawn_blocking(move || {
        // Both paths are generated in the same directory; COPY_ALLOWED is absent.
        // Windows readers/scanners can briefly hold a destination without delete
        // sharing. Retry the rename itself; never remove the previous profile.
        for attempt in 0..50 {
            if unsafe {
                MoveFileExW(
                    from.as_ptr(),
                    to.as_ptr(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH,
                )
            } != 0
            {
                return Ok(());
            }
            let error = io::Error::last_os_error();
            if !matches!(error.raw_os_error(), Some(5) | Some(32)) || attempt == 49 {
                return Err(error);
            }
            std::thread::sleep(std::time::Duration::from_millis(10));
        }
        unreachable!("bounded rename loop always returns")
    })
    .await
    .map_err(io::Error::other)?
}

#[cfg(not(windows))]
async fn replace(from: &Path, to: &Path) -> io::Result<()> {
    tokio::fs::rename(from, to).await
}

async fn persist(root: &Path, profile: &Profile) -> Result<()> {
    let mut bytes = serde_json::to_vec_pretty(profile).map_err(ProfileError::Json)?;
    bytes.push(b'\n');
    tokio::fs::create_dir_all(root)
        .await
        .map_err(|error| io_error("create", root, error))?;
    let path = root.join(PROFILE_FILE);
    let temporary = create_synced(root, ".launcher-profile-", ".tmp", &bytes).await?;
    if let Err(error) = replace(&temporary, &path).await {
        let _ = tokio::fs::remove_file(&temporary).await;
        return Err(io_error("replace", &path, error));
    }
    Ok(())
}

/// Replace a complete profile. Avatar references must already name valid owned PNGs.
pub async fn save(root: &Path, profile: &Profile) -> Result<()> {
    let profile = normalized(profile.clone())?;
    let _guard = SAVE_LOCK.lock().await;
    let _ = read_avatar(root, &profile).await?;
    persist(root, &profile).await
}

/// A username edit retains the current avatar. A new PNG becomes visible
/// when the profile replacement succeeds. Earlier readers keep their image.
pub async fn save_with_avatar(
    root: &Path,
    username: &str,
    avatar: Option<&[u8]>,
) -> Result<Profile> {
    let username = validate_username(username)?;
    let avatar = match avatar {
        Some(bytes) => Some(validated_png(bytes.to_vec()).await?),
        None => None,
    };
    let _guard = SAVE_LOCK.lock().await;
    let mut profile = load(root).await?.unwrap_or_else(|| Profile::new(&username));
    profile.username = username;
    let new_asset = if let Some(bytes) = avatar.as_deref() {
        let directory = root.join(AVATAR_DIR);
        tokio::fs::create_dir_all(&directory)
            .await
            .map_err(|error| io_error("create", &directory, error))?;
        let path = create_synced(&directory, "avatar-", ".png", bytes).await?;
        let name = path
            .file_name()
            .and_then(|name| name.to_str())
            .expect("generated ASCII asset name");
        profile.avatar = Some(format!("{AVATAR_DIR}/{name}"));
        Some(path)
    } else {
        // Check the retained asset before publishing a username-only edit.
        let _ = read_avatar(root, &profile).await?;
        None
    };

    if let Err(error) = persist(root, &profile).await {
        if let Some(path) = new_asset {
            let _ = tokio::fs::remove_file(path).await;
        }
        return Err(error);
    }
    Ok(profile)
}

#[cfg(test)]
mod tests;
