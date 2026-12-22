//! File transitions and state publication share the Storage write lock. A
//! durable journal lets startup recover a crash or a failed rollback without
//! guessing which filename contains the user's bytes.
use super::{Storage, types::StateData, util};
use anyhow::{Context, Result, bail};
use serde::{Deserialize, Serialize};
use std::path::{Component, Path, PathBuf};

const JOURNAL: &str = ".storage-operation.json";

#[derive(Debug, Clone, Serialize, Deserialize)]
pub(super) struct FileMove {
    from: PathBuf,
    to: PathBuf,
    purge_after_commit: bool,
    #[serde(default)]
    discard_on_rollback: bool,
}

#[derive(Serialize, Deserialize)]
struct Operation {
    version: u8,
    before: StateData,
    after: StateData,
    moves: Vec<FileMove>,
}

fn owned_relative(root: &Path, path: &Path) -> Result<PathBuf> {
    let relative = path
        .strip_prefix(root)
        .context("file transition escaped cloud root")?;
    validate_relative(relative)?;
    Ok(relative.to_path_buf())
}

fn validate_relative(path: &Path) -> Result<()> {
    let mut components = path.components();
    let Some(Component::Normal(first)) = components.next() else {
        bail!("invalid cloud-relative path")
    };
    if !["configs", "scripts", "styles", "languages", ".trash"]
        .iter()
        .any(|name| first == *name)
    {
        bail!("file transition has an unsupported cloud directory");
    }
    let Some(Component::Normal(_)) = components.next() else {
        bail!("file transition needs a filename")
    };
    if components.next().is_some() {
        bail!("nested file transition is not supported");
    }
    Ok(())
}

impl Storage {
    pub(super) fn file_move(&self, from: &Path, to: &Path) -> Result<FileMove> {
        Ok(FileMove {
            from: owned_relative(&self.root, from)?,
            to: owned_relative(&self.root, to)?,
            purge_after_commit: false,
            discard_on_rollback: false,
        })
    }

    pub(super) fn file_delete(&self, from: &Path) -> Result<FileMove> {
        Ok(FileMove {
            from: owned_relative(&self.root, from)?,
            to: PathBuf::from(".trash").join(format!(".pending-delete-{}", uuid::Uuid::new_v4())),
            purge_after_commit: true,
            discard_on_rollback: false,
        })
    }

    /// The initial file and its metadata become visible while holding the same
    /// write lock. A crash before publication removes only this owned staging
    /// file; an existing destination is never adopted or overwritten.
    pub(super) async fn commit_creation(
        &self,
        state: &mut StateData,
        next: StateData,
        destination: &Path,
        content: &[u8],
    ) -> Result<()> {
        self.recover_operation(state).await?;
        anyhow::ensure!(
            !util::exists(destination).await?,
            "destination already exists: {}",
            destination.display()
        );
        let parent = destination.parent().context("new entry has no directory")?;
        let staging = parent.join(format!(".pending-create-{}", uuid::Uuid::new_v4()));
        let movement = FileMove {
            from: owned_relative(&self.root, &staging)?,
            to: owned_relative(&self.root, destination)?,
            purge_after_commit: false,
            discard_on_rollback: true,
        };
        util::write_atomic(&staging, content, false).await?;
        let result = self.commit_files(state, next, vec![movement]).await;
        if result.is_err() && matches!(util::exists(&self.root.join(JOURNAL)).await, Ok(false)) {
            // Preflight or journal creation can fail before the transaction
            // owns the staging file. Once a journal exists, recovery owns it.
            if let Err(cleanup) = tokio::fs::remove_file(&staging).await {
                if cleanup.kind() != std::io::ErrorKind::NotFound {
                    return result.context(format!(
                        "remove uncommitted entry staging file {}: {cleanup}",
                        staging.display()
                    ));
                }
            }
        }
        result
    }

    /// Call while holding inner.write(). No mutation may advance past an
    /// unfinished journal. Ambiguity is an error, never a reason to overwrite.
    pub(super) async fn recover_operation(&self, state: &StateData) -> Result<()> {
        let path = self.root.join(JOURNAL);
        if !util::exists(&path).await? {
            return Ok(());
        }
        let bytes = tokio::fs::read(&path).await?;
        let operation: Operation =
            serde_json::from_slice(&bytes).context("read storage recovery journal")?;
        if operation.version != 1 {
            bail!("unsupported storage recovery journal version");
        }
        for movement in &operation.moves {
            validate_relative(&movement.from)?;
            validate_relative(&movement.to)?;
            if movement.purge_after_commit
                && (movement.to.parent() != Some(Path::new(".trash"))
                    || !movement
                        .to
                        .file_name()
                        .unwrap()
                        .to_string_lossy()
                        .starts_with(".pending-delete-"))
            {
                bail!("invalid storage deletion recovery destination");
            }
            if movement.discard_on_rollback {
                let filename = movement.from.file_name().unwrap().to_string_lossy();
                let owned_uuid = filename
                    .strip_prefix(".pending-create-")
                    .and_then(|value| uuid::Uuid::parse_str(value).ok());
                if movement.purge_after_commit
                    || owned_uuid.is_none()
                    || movement.from.parent() != movement.to.parent()
                {
                    bail!("invalid storage creation recovery source");
                }
            }
        }
        if state == &operation.before {
            self.rollback_moves(&operation.moves).await?;
        } else if state == &operation.after {
            for movement in &operation.moves {
                let from = self.root.join(&movement.from);
                let to = self.root.join(&movement.to);
                let src = util::exists(&from).await?;
                let dst = util::exists(&to).await?;
                if src && dst {
                    bail!("recovery found both source and destination; preserving both");
                }
                if movement.purge_after_commit {
                    if src {
                        bail!("committed deletion still has its original path; recovery required");
                    }
                    if dst {
                        tokio::fs::remove_file(&to).await?;
                    }
                } else if src && !dst {
                    util::move_no_replace(&from, &to)?;
                } else if !dst {
                    bail!("recovery cannot find committed file");
                }
            }
        } else {
            bail!("storage state differs from recovery journal; preserving all files");
        }
        tokio::fs::remove_file(path)
            .await
            .context("remove completed storage recovery journal")
    }

    async fn rollback_moves(&self, moves: &[FileMove]) -> Result<()> {
        for movement in moves.iter().rev() {
            let from = self.root.join(&movement.from);
            let to = self.root.join(&movement.to);
            match (util::exists(&from).await?, util::exists(&to).await?) {
                (true, false) => {}
                (false, true) => util::move_no_replace(&to, &from)
                    .with_context(|| format!("rollback {} -> {}", to.display(), from.display()))?,
                (true, true) => bail!("rollback found both paths; preserving both for recovery"),
                (false, false) if movement.discard_on_rollback => {}
                (false, false) => {
                    bail!("rollback cannot find either file; recovery journal retained")
                }
            }
            if movement.discard_on_rollback && util::exists(&from).await? {
                tokio::fs::remove_file(&from)
                    .await
                    .context("remove rolled-back new entry staging file")?;
            }
        }
        Ok(())
    }

    pub(super) async fn commit(&self, state: &mut StateData, next: StateData) -> Result<()> {
        self.recover_operation(state).await?;
        self.persist(&next).await?;
        *state = next;
        Ok(())
    }

    pub(super) async fn commit_files(
        &self,
        state: &mut StateData,
        next: StateData,
        moves: Vec<FileMove>,
    ) -> Result<()> {
        self.recover_operation(state).await?;
        if moves.is_empty() {
            return self.commit(state, next).await;
        }
        for movement in &moves {
            let from = self.root.join(&movement.from);
            let to = self.root.join(&movement.to);
            if !tokio::fs::metadata(&from)
                .await
                .with_context(|| format!("read {}", from.display()))?
                .is_file()
            {
                bail!("source is not a regular file: {}", from.display());
            }
            if util::exists(&to).await? {
                bail!("destination already exists: {}", to.display());
            }
        }
        let operation = Operation {
            version: 1,
            before: state.clone(),
            after: next.clone(),
            moves,
        };
        let path = self.root.join(JOURNAL);
        util::write_atomic(&path, &serde_json::to_vec_pretty(&operation)?, false).await?;
        let result = async {
            for movement in &operation.moves {
                util::move_no_replace(
                    &self.root.join(&movement.from),
                    &self.root.join(&movement.to),
                )?;
            }
            self.persist(&next).await
        }
        .await;
        if let Err(error) = result {
            if let Err(rollback) = self.rollback_moves(&operation.moves).await {
                return Err(error).context(format!(
                    "rollback needs recovery (journal retained): {rollback:#}"
                ));
            }
            tokio::fs::remove_file(&path)
                .await
                .context("remove rolled-back storage journal")?;
            return Err(error);
        }
        *state = next;
        // After the metadata commits, deletion failures retain the journal and
        // staged bytes. Startup completes that deletion; no source is overwritten.
        self.recover_operation(state).await
    }
}
