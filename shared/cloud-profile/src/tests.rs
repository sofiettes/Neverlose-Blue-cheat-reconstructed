use super::*;

struct TestRoot(PathBuf);
impl TestRoot {
    fn new() -> Self {
        let path = std::env::temp_dir().join(format!("nl-cloud-profile-test-{}", unique_token()));
        std::fs::create_dir(&path).unwrap();
        Self(path)
    }
    fn path(&self) -> &Path {
        &self.0
    }
    fn asset_count(&self) -> usize {
        std::fs::read_dir(self.0.join(AVATAR_DIR))
            .map(|entries| entries.count())
            .unwrap_or(0)
    }
}
impl Drop for TestRoot {
    fn drop(&mut self) {
        // This path is created exclusively by TestRoot::new under the test temp directory.
        assert!(self.0.starts_with(std::env::temp_dir()));
        assert!(self
            .0
            .file_name()
            .unwrap()
            .to_string_lossy()
            .starts_with("nl-cloud-profile-test-"));
        let _ = std::fs::remove_dir_all(&self.0);
    }
}

fn png_bytes(color: u8) -> Vec<u8> {
    let mut bytes = Vec::new();
    {
        let mut encoder = png::Encoder::new(&mut bytes, 1, 1);
        encoder.set_color(png::ColorType::Rgba);
        encoder.set_depth(png::BitDepth::Eight);
        let mut writer = encoder.write_header().unwrap();
        writer.write_image_data(&[color, 1, 2, 255]).unwrap();
    }
    bytes
}

#[tokio::test]
async fn sidecar_save_never_rewrites_legacy_server_metadata_or_avatar() {
    let root = TestRoot::new();
    let legacy =
        br#"{"username":"old","serial":"keep","next_entry_id":78,"unknown":{"value":true}}"#;
    let avatar = b"legacy avatar bytes";
    tokio::fs::write(root.path().join("state.json"), legacy)
        .await
        .unwrap();
    tokio::fs::write(root.path().join("avatar.png"), avatar)
        .await
        .unwrap();
    assert_eq!(load(root.path()).await.unwrap(), None);
    save(
        root.path(),
        &Profile::new("  a long existing name is still accepted without a new cap  "),
    )
    .await
    .unwrap();
    let profile = load(root.path()).await.unwrap().unwrap();
    assert_eq!(
        profile.username,
        "a long existing name is still accepted without a new cap"
    );
    assert_eq!(profile.avatar, None);
    assert_eq!(
        tokio::fs::read(root.path().join("state.json"))
            .await
            .unwrap(),
        legacy
    );
    assert_eq!(
        tokio::fs::read(root.path().join("avatar.png"))
            .await
            .unwrap(),
        avatar
    );
    assert_eq!(read_avatar(root.path(), &profile).await.unwrap(), None);
}

#[tokio::test]
async fn avatar_reference_commit_and_username_only_edit_retain_old_assets() {
    let root = TestRoot::new();
    let legacy_jpeg = [0xFF, 0xD8, 0xFF, 0xD9];
    tokio::fs::write(root.path().join("avatar.png"), legacy_jpeg)
        .await
        .unwrap();
    let first_bytes = png_bytes(40);
    let first = save_with_avatar(root.path(), "First", Some(&first_bytes))
        .await
        .unwrap();
    assert_eq!(
        read_avatar(root.path(), &first).await.unwrap(),
        Some(first_bytes.clone())
    );
    let renamed = save_with_avatar(root.path(), "Renamed", None)
        .await
        .unwrap();
    assert_eq!(renamed.avatar, first.avatar);
    let second_bytes = png_bytes(90);
    let second = save_with_avatar(root.path(), "Second", Some(&second_bytes))
        .await
        .unwrap();
    assert_ne!(second.avatar, first.avatar);
    assert_eq!(load(root.path()).await.unwrap(), Some(second.clone()));
    assert_eq!(
        read_avatar(root.path(), &second).await.unwrap(),
        Some(second_bytes)
    );
    assert_eq!(
        read_avatar(root.path(), &first).await.unwrap(),
        Some(first_bytes)
    );
    assert_eq!(root.asset_count(), 2);
    assert_eq!(
        tokio::fs::read(root.path().join("avatar.png"))
            .await
            .unwrap(),
        legacy_jpeg
    );
}

#[tokio::test]
async fn username_edit_checks_the_retained_avatar_but_a_new_upload_can_replace_it() {
    let root = TestRoot::new();
    let first = save_with_avatar(root.path(), "First", Some(&png_bytes(40)))
        .await
        .unwrap();
    let path = root.path().join(first.avatar.as_ref().unwrap());
    tokio::fs::write(&path, b"incomplete image").await.unwrap();

    let rename = save_with_avatar(root.path(), "Renamed", None).await;
    assert!(matches!(rename, Err(ProfileError::Validation(_))));
    assert_eq!(load(root.path()).await.unwrap().as_ref(), Some(&first));

    let replacement = png_bytes(90);
    let updated = save_with_avatar(root.path(), "Renamed", Some(&replacement))
        .await
        .unwrap();
    assert_eq!(updated.username, "Renamed");
    assert_ne!(updated.avatar, first.avatar);
    assert_eq!(
        read_avatar(root.path(), &updated).await.unwrap(),
        Some(replacement)
    );
    assert_eq!(tokio::fs::read(path).await.unwrap(), b"incomplete image");
}

#[tokio::test]
async fn invalid_new_uploads_preserve_the_entire_previous_profile_and_image() {
    let root = TestRoot::new();
    let image = png_bytes(70);
    let first = save_with_avatar(root.path(), "Original", Some(&image))
        .await
        .unwrap();
    let original = tokio::fs::read(root.path().join(PROFILE_FILE))
        .await
        .unwrap();
    let bad = vec![
        vec![],
        b"not PNG".to_vec(),
        image[..8].to_vec(),
        image[..image.len() - 5].to_vec(),
        vec![0; MAX_AVATAR_BYTES + 1],
    ];
    for bytes in bad {
        assert!(save_with_avatar(root.path(), "Changed", Some(&bytes))
            .await
            .is_err());
        assert_eq!(
            tokio::fs::read(root.path().join(PROFILE_FILE))
                .await
                .unwrap(),
            original
        );
        assert_eq!(
            read_avatar(root.path(), &first).await.unwrap(),
            Some(image.clone())
        );
        assert_eq!(root.asset_count(), 1);
    }
    assert!(save_with_avatar(root.path(), " \n\t ", Some(&image))
        .await
        .is_err());
    assert_eq!(
        tokio::fs::read(root.path().join(PROFILE_FILE))
            .await
            .unwrap(),
        original
    );
    assert_eq!(root.asset_count(), 1);
}

#[tokio::test]
async fn malformed_profile_is_reported_and_not_silently_overwritten() {
    let root = TestRoot::new();
    let broken = b"{broken json";
    tokio::fs::write(root.path().join(PROFILE_FILE), broken)
        .await
        .unwrap();
    assert!(load(root.path()).await.is_err());
    assert!(
        save_with_avatar(root.path(), "New name", Some(&png_bytes(10)))
            .await
            .is_err()
    );
    assert_eq!(
        tokio::fs::read(root.path().join(PROFILE_FILE))
            .await
            .unwrap(),
        broken
    );
    assert_eq!(root.asset_count(), 0);
}

#[tokio::test]
async fn avatar_references_cannot_escape_the_owned_asset_namespace() {
    let root = TestRoot::new();
    for reference in [
        "../avatar.png",
        "C:/outside.png",
        "launcher-avatars/../avatar.png",
        "launcher-avatars/avatar-1\\..\\outside.png",
        "launcher-avatars/avatar-1/2.png",
        "launcher-avatars/avatar-a.png",
    ] {
        let profile = Profile {
            username: "Name".into(),
            avatar: Some(reference.into()),
        };
        assert!(save(root.path(), &profile).await.is_err(), "{reference}");
        let data = serde_json::to_vec(&profile).unwrap();
        tokio::fs::write(root.path().join(PROFILE_FILE), data)
            .await
            .unwrap();
        assert!(load(root.path()).await.is_err(), "{reference}");
    }
}

#[tokio::test(flavor = "multi_thread", worker_threads = 2)]
async fn concurrent_readers_see_complete_profile_avatar_pairs_and_server_metadata_survives() {
    let root = TestRoot::new();
    let path = root.path().to_owned();
    save_with_avatar(&path, "Writer-0", Some(&png_bytes(0)))
        .await
        .unwrap();
    let state_path = path.join("state.json");
    let server = tokio::spawn(async move {
        for sequence in 0..80 {
            tokio::fs::write(
                &state_path,
                format!("{{\"serial\":{sequence},\"unrelated\":\"keep\"}}"),
            )
            .await
            .unwrap();
        }
    });
    let reader_root = path.clone();
    let reader = tokio::spawn(async move {
        for _ in 0..150 {
            let profile = load(&reader_root)
                .await
                .unwrap()
                .expect("existing profile remains present");
            let index: u8 = profile
                .username
                .strip_prefix("Writer-")
                .unwrap()
                .parse()
                .unwrap();
            assert_eq!(
                read_avatar(&reader_root, &profile).await.unwrap(),
                Some(png_bytes(index))
            );
        }
    });
    let mut writers = Vec::new();
    for index in 1..=12_u8 {
        let root = path.clone();
        writers.push(tokio::spawn(async move {
            save_with_avatar(&root, &format!("Writer-{index}"), Some(&png_bytes(index)))
                .await
                .unwrap()
        }));
    }
    for writer in writers {
        writer.await.unwrap();
    }
    server.await.unwrap();
    reader.await.unwrap();
    let state: serde_json::Value =
        serde_json::from_slice(&tokio::fs::read(path.join("state.json")).await.unwrap()).unwrap();
    assert_eq!(state["serial"], 79);
    assert_eq!(state["unrelated"], "keep");
    assert_eq!(root.asset_count(), 13);
    assert!(!std::fs::read_dir(&path).unwrap().any(|entry| entry
        .unwrap()
        .file_name()
        .to_string_lossy()
        .ends_with(".tmp")));
}

#[cfg(windows)]
#[tokio::test]
async fn failed_reference_commit_keeps_old_avatar_and_cleans_the_new_asset() {
    use std::os::windows::fs::OpenOptionsExt;
    let root = TestRoot::new();
    let first_bytes = png_bytes(10);
    let first = save_with_avatar(root.path(), "Original", Some(&first_bytes))
        .await
        .unwrap();
    let path = root.path().join(PROFILE_FILE);
    let original = std::fs::read(&path).unwrap();
    // Permit normal reads/writes but not delete/replace while this handle is held.
    let held = std::fs::OpenOptions::new()
        .read(true)
        .share_mode(1 | 2)
        .open(&path)
        .unwrap();
    assert!(
        save_with_avatar(root.path(), "Changed", Some(&png_bytes(20)))
            .await
            .is_err()
    );
    assert_eq!(std::fs::read(&path).unwrap(), original);
    assert_eq!(
        read_avatar(root.path(), &first).await.unwrap(),
        Some(first_bytes)
    );
    assert_eq!(root.asset_count(), 1);
    assert!(!std::fs::read_dir(root.path()).unwrap().any(|entry| entry
        .unwrap()
        .file_name()
        .to_string_lossy()
        .ends_with(".tmp")));
    drop(held);
}
