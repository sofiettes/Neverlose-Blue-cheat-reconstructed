use super::*;
use std::path::{Path, PathBuf};

struct Cloud(PathBuf);
impl Cloud {
    fn new() -> Self {
        let parent = std::env::temp_dir();
        let path = parent.join(format!("neverlose-storage-test-{}", uuid::Uuid::new_v4()));
        assert!(path.starts_with(&parent));
        Self(path)
    }
    async fn storage(&self) -> Storage {
        Storage::load_or_init(self.0.clone(), b"fixture-avatar")
            .await
            .unwrap()
    }
    async fn config(&self, storage: &Storage, name: &str) -> LogEntryData {
        tokio::fs::write(
            self.0.join("configs").join(format!("{name}.cfg")),
            b"fixture-content",
        )
        .await
        .unwrap();
        storage
            .scan_new_content()
            .await
            .unwrap()
            .into_iter()
            .find(|e| e.name == name)
            .unwrap()
    }
    async fn state(&self) -> Vec<u8> {
        tokio::fs::read(self.0.join("state.json")).await.unwrap()
    }
}
impl Drop for Cloud {
    fn drop(&mut self) {
        let parent = std::env::temp_dir();
        assert!(self.0.starts_with(parent));
        assert!(
            self.0
                .file_name()
                .unwrap()
                .to_string_lossy()
                .starts_with("neverlose-storage-test-")
        );
        let _ = std::fs::remove_dir_all(&self.0);
    }
}
fn set_old_mtime(path: &Path) {
    let file = std::fs::OpenOptions::new().write(true).open(path).unwrap();
    let ten_days_ago = std::time::SystemTime::now() - std::time::Duration::from_secs(10 * 86400);
    file.set_times(std::fs::FileTimes::new().set_modified(ten_days_ago))
        .unwrap();
}
async fn expire(storage: &Storage, id: i32) {
    let mut state = storage.inner.write().await;
    let mut next = state.clone();
    next.log
        .iter_mut()
        .find(|e| e.entry_id == id)
        .unwrap()
        .deleted_at = Some(util::unix_timestamp() - 8 * 86400);
    storage.commit(&mut state, next).await.unwrap();
}
async fn block_persist(cloud: &Cloud) -> PathBuf {
    let saved = cloud.0.join("state.saved.json");
    tokio::fs::rename(cloud.0.join("state.json"), &saved)
        .await
        .unwrap();
    tokio::fs::create_dir(cloud.0.join("state.json"))
        .await
        .unwrap();
    saved
}
async fn unblock_persist(cloud: &Cloud, saved: PathBuf) {
    tokio::fs::remove_dir(cloud.0.join("state.json"))
        .await
        .unwrap();
    tokio::fs::rename(saved, cloud.0.join("state.json"))
        .await
        .unwrap();
}

#[tokio::test]
async fn old_content_newly_trashed_keeps_its_full_retention_period() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let entry = cloud.config(&storage, "old").await;
    let active = Storage::entry_path(&cloud.0, entry.entry_id, "Config", "old");
    set_old_mtime(&active);
    storage.move_to_trash(entry.entry_id).await.unwrap();
    assert_eq!(storage.cleanup_trash().await.unwrap(), 0);
    assert!(Storage::trash_path(&cloud.0, entry.entry_id, "Config", "old").is_file());
    assert!(
        storage
            .get_log_entry(entry.entry_id)
            .await
            .unwrap()
            .deleted_at
            .is_some()
    );
    assert!(storage.restore_from_trash(entry.entry_id).await.unwrap());
    assert_eq!(
        storage
            .read_entry_content(entry.entry_id)
            .await
            .unwrap()
            .unwrap(),
        "fixture-content"
    );
}

#[tokio::test]
async fn expired_known_trash_is_removed_but_orphans_are_preserved() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let entry = cloud.config(&storage, "expired").await;
    storage.move_to_trash(entry.entry_id).await.unwrap();
    expire(&storage, entry.entry_id).await;
    let orphan = cloud.0.join(".trash/900_orphan.cfg");
    tokio::fs::write(&orphan, b"orphan-content").await.unwrap();
    set_old_mtime(&orphan);
    assert_eq!(storage.cleanup_trash().await.unwrap(), 1);
    assert!(storage.get_log_entry(entry.entry_id).await.is_none());
    assert!(orphan.is_file());
    let imported = storage.scan_new_trash().await.unwrap();
    assert_eq!(imported.len(), 1);
    assert_eq!(imported[0].entry_id, 900);
    assert!(imported[0].deleted_at.unwrap() > util::unix_timestamp() - 60);
    assert_eq!(storage.cleanup_trash().await.unwrap(), 0);
    assert_eq!(tokio::fs::read(&orphan).await.unwrap(), b"orphan-content");
}

#[tokio::test]
async fn rename_failure_does_not_change_metadata_or_overwrite_destination() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let entry = cloud.config(&storage, "before").await;
    let before = cloud.state().await;
    let destination = Storage::entry_path(&cloud.0, entry.entry_id, "Config", "after");
    tokio::fs::write(&destination, b"unrelated").await.unwrap();
    assert!(
        storage
            .update_log_entry_name(entry.entry_id, "after")
            .await
            .is_err()
    );
    assert_eq!(
        storage.get_log_entry(entry.entry_id).await.unwrap().name,
        "before"
    );
    assert_eq!(cloud.state().await, before);
    assert_eq!(tokio::fs::read(destination).await.unwrap(), b"unrelated");
    assert_eq!(
        storage
            .read_entry_content(entry.entry_id)
            .await
            .unwrap()
            .unwrap(),
        "fixture-content"
    );
}

#[tokio::test]
async fn trash_and_restore_failures_leave_the_previous_state_intact() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let entry = cloud.config(&storage, "keep").await;
    let active = Storage::entry_path(&cloud.0, entry.entry_id, "Config", "keep");
    let trash = Storage::trash_path(&cloud.0, entry.entry_id, "Config", "keep");
    tokio::fs::write(&trash, b"existing-trash").await.unwrap();
    let before = cloud.state().await;
    assert!(storage.move_to_trash(entry.entry_id).await.is_err());
    assert_eq!(cloud.state().await, before);
    assert!(
        storage
            .get_log_entry(entry.entry_id)
            .await
            .unwrap()
            .deleted_at
            .is_none()
    );
    assert_eq!(tokio::fs::read(&trash).await.unwrap(), b"existing-trash");
    tokio::fs::remove_file(&trash).await.unwrap();
    storage.move_to_trash(entry.entry_id).await.unwrap();
    tokio::fs::write(&active, b"existing-active").await.unwrap();
    let before = cloud.state().await;
    assert!(storage.restore_from_trash(entry.entry_id).await.is_err());
    assert_eq!(cloud.state().await, before);
    assert!(
        storage
            .get_log_entry(entry.entry_id)
            .await
            .unwrap()
            .deleted_at
            .is_some()
    );
    assert_eq!(tokio::fs::read(active).await.unwrap(), b"existing-active");
    assert_eq!(tokio::fs::read(trash).await.unwrap(), b"fixture-content");
}

#[tokio::test]
async fn persistence_failure_rolls_back_rename_trash_restore_and_delete() {
    for operation in ["rename", "trash", "restore", "delete"] {
        let cloud = Cloud::new();
        let storage = cloud.storage().await;
        let entry = cloud.config(&storage, "before").await;
        if ["restore", "delete"].contains(&operation) {
            storage.move_to_trash(entry.entry_id).await.unwrap();
        }
        let before = cloud.state().await;
        let metadata = storage.get_log_entry(entry.entry_id).await.unwrap();
        let saved = block_persist(&cloud).await;
        let result = match operation {
            "rename" => storage.update_log_entry_name(entry.entry_id, "after").await,
            "trash" => storage.move_to_trash(entry.entry_id).await,
            "restore" => storage.restore_from_trash(entry.entry_id).await,
            _ => storage.delete_from_trash(entry.entry_id).await,
        };
        assert!(result.is_err(), "{operation}");
        assert_eq!(
            storage.get_log_entry(entry.entry_id).await.unwrap(),
            metadata,
            "{operation}"
        );
        assert_eq!(tokio::fs::read(&saved).await.unwrap(), before);
        assert!(!cloud.0.join(".storage-operation.json").exists());
        let source = if metadata.deleted_at.is_some() {
            Storage::trash_path(&cloud.0, entry.entry_id, "Config", "before")
        } else {
            Storage::entry_path(&cloud.0, entry.entry_id, "Config", "before")
        };
        assert_eq!(
            tokio::fs::read(source).await.unwrap(),
            b"fixture-content",
            "{operation}"
        );
        unblock_persist(&cloud, saved).await;
    }
}

#[tokio::test]
async fn failed_metadata_and_content_import_persistence_does_not_publish_memory_changes() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let original = storage.user_data().await.last_loaded_config_id;
    let before = cloud.state().await;
    let saved = block_persist(&cloud).await;
    assert!(storage.set_last_loaded_config(Some(999)).await.is_err());
    assert_eq!(storage.user_data().await.last_loaded_config_id, original);
    tokio::fs::write(cloud.0.join("configs/new.cfg"), b"new-data")
        .await
        .unwrap();
    assert!(storage.scan_new_content().await.is_err());
    assert!(storage.log_entries().await.is_empty());
    assert_eq!(
        tokio::fs::read(cloud.0.join("configs/new.cfg"))
            .await
            .unwrap(),
        b"new-data"
    );
    assert_eq!(tokio::fs::read(&saved).await.unwrap(), before);
    unblock_persist(&cloud, saved).await;
}

async fn leave_move_journal(storage: &Storage, from: &Path, to: &Path, after: &types::StateData) {
    let before = storage.inner.read().await.clone();
    let operation = serde_json::json!({"version":1,"before":before,"after":after,"moves":[{
        "from":from.strip_prefix(&storage.root).unwrap(),"to":to.strip_prefix(&storage.root).unwrap(),"purge_after_commit":false}]});
    tokio::fs::write(
        storage.root.join(".storage-operation.json"),
        serde_json::to_vec(&operation).unwrap(),
    )
    .await
    .unwrap();
}

#[tokio::test]
async fn startup_recovers_a_crash_before_or_after_metadata_commit() {
    for committed in [false, true] {
        let cloud = Cloud::new();
        let storage = cloud.storage().await;
        let entry = cloud.config(&storage, "before").await;
        let from = Storage::entry_path(&cloud.0, entry.entry_id, "Config", "before");
        let to = Storage::entry_path(&cloud.0, entry.entry_id, "Config", "after");
        let mut after = storage.inner.read().await.clone();
        after.log[0].name = "after".to_string();
        leave_move_journal(&storage, &from, &to, &after).await;
        util::move_no_replace(&from, &to).unwrap();
        if committed {
            storage.persist(&after).await.unwrap();
        }
        drop(storage);
        let reopened = cloud.storage().await;
        let expected = if committed { "after" } else { "before" };
        assert_eq!(
            reopened.get_log_entry(entry.entry_id).await.unwrap().name,
            expected
        );
        assert_eq!(
            reopened
                .read_entry_content(entry.entry_id)
                .await
                .unwrap()
                .unwrap(),
            "fixture-content"
        );
        assert!(!cloud.0.join(".storage-operation.json").exists());
    }
}

#[tokio::test]
async fn ambiguous_recovery_preserves_both_files_and_blocks_reconciliation() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let entry = cloud.config(&storage, "before").await;
    let from = Storage::entry_path(&cloud.0, entry.entry_id, "Config", "before");
    let to = Storage::entry_path(&cloud.0, entry.entry_id, "Config", "after");
    let mut after = storage.inner.read().await.clone();
    after.log[0].name = "after".to_string();
    leave_move_journal(&storage, &from, &to, &after).await;
    tokio::fs::write(&to, b"unrelated").await.unwrap();
    assert!(storage.sync_removed().await.is_err());
    assert_eq!(
        storage.get_log_entry(entry.entry_id).await.unwrap().name,
        "before"
    );
    assert_eq!(tokio::fs::read(from).await.unwrap(), b"fixture-content");
    assert_eq!(tokio::fs::read(to).await.unwrap(), b"unrelated");
    drop(storage);
    assert!(
        Storage::load_or_init(cloud.0.clone(), b"fixture-avatar")
            .await
            .is_err()
    );
    assert!(cloud.0.join(".storage-operation.json").exists());
}

#[tokio::test]
async fn concurrent_watcher_scans_do_not_reimport_managed_rename_paths() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let entry = cloud.config(&storage, "before").await;
    let watcher = storage.clone();
    let scans = tokio::spawn(async move {
        for _ in 0..20 {
            watcher.scan_new_content().await.unwrap();
            watcher.scan_new_trash().await.unwrap();
            watcher.sync_removed().await.unwrap();
        }
    });
    storage
        .update_log_entry_name(entry.entry_id, "after")
        .await
        .unwrap();
    storage.move_to_trash(entry.entry_id).await.unwrap();
    storage.restore_from_trash(entry.entry_id).await.unwrap();
    scans.await.unwrap();
    let log = storage.log_entries().await;
    assert_eq!(log.len(), 1);
    assert_eq!(log[0].entry_id, entry.entry_id);
    assert_eq!(log[0].name, "after");
    assert_eq!(
        storage
            .read_entry_content(entry.entry_id)
            .await
            .unwrap()
            .unwrap(),
        "fixture-content"
    );
}

#[tokio::test]
async fn external_rename_and_explicit_import_ids_keep_content_and_identity() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    tokio::fs::write(cloud.0.join("configs/plain.cfg"), b"plain")
        .await
        .unwrap();
    tokio::fs::write(cloud.0.join("configs/100_explicit.cfg"), b"explicit")
        .await
        .unwrap();
    let imported = storage.scan_new_content().await.unwrap();
    assert_eq!(imported.len(), 2);
    let entry = imported.iter().find(|e| e.entry_id == 100).unwrap();
    let from = Storage::entry_path(&cloud.0, 100, "Config", &entry.name);
    let to = cloud.0.join("configs/100_renamed.cfg");
    tokio::fs::rename(from, &to).await.unwrap();
    storage.scan_new_content().await.unwrap();
    storage.sync_removed().await.unwrap();
    assert_eq!(storage.log_entries().await.len(), 2);
    assert_eq!(storage.get_log_entry(100).await.unwrap().name, "renamed");
    assert_eq!(
        storage.read_entry_content(100).await.unwrap().unwrap(),
        "explicit"
    );
}

#[tokio::test]
async fn profile_sidecar_refreshes_names_and_authors_without_replacing_server_state() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let entry = cloud.config(&storage, "existing").await;
    storage
        .set_last_loaded_config(Some(entry.entry_id))
        .await
        .unwrap();
    let before = cloud.state().await;
    nl_cloud_profile::save(&cloud.0, &nl_cloud_profile::Profile::new("new profile"))
        .await
        .unwrap();
    assert_eq!(storage.username().await, "new profile");
    assert_eq!(storage.user_data().await.username, "new profile");
    assert_eq!(cloud.state().await, before);
    let second = cloud.config(&storage, "second").await;
    assert_eq!(second.author, "new profile");
    storage.set_last_loaded_style(Some(2)).await.unwrap();
    assert_eq!(
        storage.user_data().await.last_loaded_config_id,
        Some(entry.entry_id)
    );
    assert_eq!(storage.username().await, "new profile");
}

#[tokio::test]
async fn creation_and_duplicates_remain_complete_during_watcher_scans() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    nl_cloud_profile::save(&cloud.0, &nl_cloud_profile::Profile::new("current author"))
        .await
        .unwrap();
    let watcher = storage.clone();
    let scans = tokio::spawn(async move {
        for _ in 0..30 {
            watcher.scan_new_content().await.unwrap();
            watcher.scan_new_trash().await.unwrap();
            watcher.sync_removed().await.unwrap();
        }
    });
    let mut created = Vec::new();
    for index in 0..12 {
        let content = format!("content-{index}");
        let entry = storage
            .create_entry("Config", &format!("entry-{index}"), &content, None)
            .await
            .unwrap();
        assert_eq!(entry.author, "current author");
        created.push((entry.entry_id, content));
    }
    let duplicate = storage
        .create_entry(
            "Config",
            "duplicate",
            "source bytes",
            Some("original author"),
        )
        .await
        .unwrap();
    assert_eq!(duplicate.author, "original author");
    created.push((duplicate.entry_id, "source bytes".to_string()));
    scans.await.unwrap();
    assert_eq!(storage.log_entries().await.len(), created.len());
    for (id, content) in created {
        assert_eq!(storage.read_entry_content(id).await.unwrap(), Some(content));
    }
    drop(storage);
    let reopened = cloud.storage().await;
    assert_eq!(reopened.log_entries().await.len(), 13);
    assert_eq!(
        reopened
            .get_log_entry(duplicate.entry_id)
            .await
            .unwrap()
            .author,
        "original author"
    );
}

#[tokio::test]
async fn failed_creation_does_not_consume_an_id_or_overwrite_any_file() {
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let before = cloud.state().await;
    let collision = Storage::entry_path(&cloud.0, 3, "Config", "new");
    tokio::fs::write(&collision, b"unrelated").await.unwrap();
    assert!(
        storage
            .create_entry("Config", "new", "new bytes", None)
            .await
            .is_err()
    );
    assert_eq!(cloud.state().await, before);
    assert_eq!(tokio::fs::read(&collision).await.unwrap(), b"unrelated");
    assert!(storage.log_entries().await.is_empty());
    tokio::fs::remove_file(collision).await.unwrap();
    let saved = block_persist(&cloud).await;
    assert!(
        storage
            .create_entry("Config", "new", "new bytes", None)
            .await
            .is_err()
    );
    assert!(storage.log_entries().await.is_empty());
    assert_eq!(tokio::fs::read(&saved).await.unwrap(), before);
    assert!(!cloud.0.join(".storage-operation.json").exists());
    assert!(
        tokio::fs::read_dir(cloud.0.join("configs"))
            .await
            .unwrap()
            .next_entry()
            .await
            .unwrap()
            .is_none()
    );
    unblock_persist(&cloud, saved).await;
    let created = storage
        .create_entry("Config", "new", "new bytes", None)
        .await
        .unwrap();
    assert_eq!(created.entry_id, 3);
}

#[tokio::test]
async fn startup_recovers_creation_before_moving_before_commit_and_after_commit() {
    for (moved, committed) in [(false, false), (true, false), (true, true)] {
        let cloud = Cloud::new();
        let storage = cloud.storage().await;
        let staging = cloud
            .0
            .join("configs")
            .join(format!(".pending-create-{}", uuid::Uuid::new_v4()));
        let destination = Storage::entry_path(&cloud.0, 3, "Config", "new");
        tokio::fs::write(&staging, b"new bytes").await.unwrap();
        let before = storage.inner.read().await.clone();
        let mut after = before.clone();
        after.next_entry_id = 4;
        after.log.push(LogEntryData {
            entry_id: 3,
            timestamp: util::unix_timestamp(),
            entry_type: "Config".to_string(),
            author: "author".to_string(),
            name: "new".to_string(),
            created_at: util::now_iso(),
            deleted_at: None,
        });
        let operation = serde_json::json!({"version":1,"before":before,"after":after,"moves":[{
            "from":staging.strip_prefix(&cloud.0).unwrap(),
            "to":destination.strip_prefix(&cloud.0).unwrap(),
            "purge_after_commit":false,"discard_on_rollback":true}]});
        tokio::fs::write(
            cloud.0.join(".storage-operation.json"),
            serde_json::to_vec(&operation).unwrap(),
        )
        .await
        .unwrap();
        if moved {
            util::move_no_replace(&staging, &destination).unwrap();
        }
        if committed {
            storage.persist(&after).await.unwrap();
        }
        drop(storage);
        let reopened = cloud.storage().await;
        assert!(!staging.exists());
        assert!(!cloud.0.join(".storage-operation.json").exists());
        if committed {
            assert_eq!(
                reopened.read_entry_content(3).await.unwrap().as_deref(),
                Some("new bytes")
            );
        } else {
            assert!(reopened.log_entries().await.is_empty());
            assert!(!destination.exists());
            assert_eq!(*reopened.inner.read().await, before);
        }
    }
}

#[cfg(windows)]
#[tokio::test]
async fn a_second_file_move_failure_rolls_back_the_first_file() {
    use std::os::windows::fs::OpenOptionsExt;
    use windows_sys::Win32::Storage::FileSystem::{FILE_SHARE_READ, FILE_SHARE_WRITE};
    let cloud = Cloud::new();
    let storage = cloud.storage().await;
    let first = cloud.config(&storage, "first").await;
    let second = cloud.config(&storage, "second").await;
    let first_from = Storage::entry_path(&cloud.0, first.entry_id, "Config", "first");
    let second_from = Storage::entry_path(&cloud.0, second.entry_id, "Config", "second");
    let first_to = Storage::entry_path(&cloud.0, first.entry_id, "Config", "first-new");
    let second_to = Storage::entry_path(&cloud.0, second.entry_id, "Config", "second-new");
    let _locked = std::fs::OpenOptions::new()
        .read(true)
        .share_mode(FILE_SHARE_READ | FILE_SHARE_WRITE)
        .open(&second_from)
        .unwrap();
    let before = cloud.state().await;
    let mut state = storage.inner.write().await;
    let original = state.clone();
    let mut next = original.clone();
    next.log
        .iter_mut()
        .find(|entry| entry.entry_id == first.entry_id)
        .unwrap()
        .name = "first-new".to_string();
    next.log
        .iter_mut()
        .find(|entry| entry.entry_id == second.entry_id)
        .unwrap()
        .name = "second-new".to_string();
    let moves = vec![
        storage.file_move(&first_from, &first_to).unwrap(),
        storage.file_move(&second_from, &second_to).unwrap(),
    ];
    assert!(storage.commit_files(&mut state, next, moves).await.is_err());
    assert_eq!(*state, original);
    assert_eq!(cloud.state().await, before);
    assert_eq!(
        tokio::fs::read(first_from).await.unwrap(),
        b"fixture-content"
    );
    assert_eq!(
        tokio::fs::read(second_from).await.unwrap(),
        b"fixture-content"
    );
    assert!(!first_to.exists());
    assert!(!second_to.exists());
    assert!(!cloud.0.join(".storage-operation.json").exists());
}
