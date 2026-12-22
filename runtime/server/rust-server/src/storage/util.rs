use anyhow::{Context, Result};
use std::path::Path;

use super::types::StateData;

pub(crate) async fn persist_state(path: &Path, state: &StateData) -> Result<()> {
    let json = serde_json::to_vec_pretty(state).context("failed to serialize state")?;
    write_atomic(path, &json, true).await
}

/// A same-directory temporary file keeps readers from observing a truncated JSON
/// or content file. New destinations use no-replace semantics as well.
pub(crate) async fn write_atomic(path: &Path, bytes: &[u8], replace: bool) -> Result<()> {
    use tokio::io::AsyncWriteExt;
    let parent = path.parent().context("output path has no parent")?;
    let tmp = parent.join(format!(".storage-{}.tmp", uuid::Uuid::new_v4()));
    let result = async {
        let mut file = tokio::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&tmp)
            .await
            .with_context(|| format!("create {}", tmp.display()))?;
        file.write_all(bytes).await?;
        file.sync_all().await?;
        drop(file);
        if replace {
            replace_file(&tmp, path)?;
        } else {
            move_no_replace(&tmp, path)?;
        }
        Ok(())
    }
    .await;
    if result.is_err() {
        let _ = tokio::fs::remove_file(&tmp).await;
    }
    result
}

pub(crate) async fn exists(path: &Path) -> Result<bool> {
    tokio::fs::try_exists(path)
        .await
        .with_context(|| format!("inspect {}", path.display()))
}

#[cfg(windows)]
fn move_windows(from: &Path, to: &Path, replace: bool) -> std::io::Result<()> {
    use std::os::windows::ffi::OsStrExt;
    use windows_sys::Win32::Storage::FileSystem::{
        MOVEFILE_REPLACE_EXISTING, MOVEFILE_WRITE_THROUGH, MoveFileExW,
    };
    let from: Vec<u16> = from.as_os_str().encode_wide().chain(Some(0)).collect();
    let to: Vec<u16> = to.as_os_str().encode_wide().chain(Some(0)).collect();
    let flags = MOVEFILE_WRITE_THROUGH
        | if replace {
            MOVEFILE_REPLACE_EXISTING
        } else {
            0
        };
    if unsafe { MoveFileExW(from.as_ptr(), to.as_ptr(), flags) } == 0 {
        Err(std::io::Error::last_os_error())
    } else {
        Ok(())
    }
}

/// Never replace an unrelated destination. The cloud directories normally share
/// one filesystem; unsupported cross-device moves fail without copying/deleting.
pub(crate) fn move_no_replace(from: &Path, to: &Path) -> std::io::Result<()> {
    #[cfg(windows)]
    {
        move_windows(from, to, false)
    }
    #[cfg(not(windows))]
    {
        std::fs::hard_link(from, to)?;
        if let Err(error) = std::fs::remove_file(from) {
            let _ = std::fs::remove_file(to);
            return Err(error);
        }
        Ok(())
    }
}

fn replace_file(from: &Path, to: &Path) -> std::io::Result<()> {
    #[cfg(windows)]
    {
        move_windows(from, to, true)
    }
    #[cfg(not(windows))]
    {
        std::fs::rename(from, to)
    }
}

pub fn now_iso() -> String {
    let dur = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .unwrap_or_default();
    chrono_now(dur)
}

fn chrono_now(dur: std::time::Duration) -> String {
    let secs = dur.as_secs();
    let days_since_epoch = secs / 86400;
    let secs_of_day = secs % 86400;
    let (y, m, d) = days_to_date((days_since_epoch as i64) + 719468);
    format!(
        "{:04}-{:02}-{:02}T{:02}:{:02}:{:02}Z",
        y,
        m,
        d,
        secs_of_day / 3600,
        (secs_of_day % 3600) / 60,
        secs_of_day % 60
    )
}

fn days_to_date(days: i64) -> (i64, i64, i64) {
    let era = if days >= 0 { days } else { days - 146096 } / 146097;
    let doe = days - era * 146097;
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    let y = yoe + era * 400;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = doy - (153 * mp + 2) / 5 + 1;
    let m = if mp < 10 { mp + 3 } else { mp - 9 };
    let y = if m <= 2 { y + 1 } else { y };
    (y, m, d)
}

pub(crate) fn unix_timestamp() -> i32 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .unwrap_or_default()
        .as_secs() as i32
}
