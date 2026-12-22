use std::path::{Path, PathBuf};

use super::Storage;

impl Storage {
    pub(crate) fn entry_path(root: &Path, entry_id: i32, entry_type: &str, name: &str) -> PathBuf {
        let dir = match entry_type {
            "Script" => "scripts",
            "Style" => "styles",
            "Language" => "languages",
            _ => "configs",
        };
        let ext = match entry_type {
            "Script" => ".lua",
            "Style" => ".style",
            "Language" => ".lang",
            _ => ".cfg",
        };
        root.join(dir)
            .join(format!("{}_{}{}", entry_id, sanitize_filename(name), ext))
    }

    pub(crate) fn trash_path(root: &Path, entry_id: i32, entry_type: &str, name: &str) -> PathBuf {
        let ext = match entry_type {
            "Script" => ".lua",
            "Style" => ".style",
            "Language" => ".lang",
            _ => ".cfg",
        };
        root.join(".trash")
            .join(format!("{}_{}{}", entry_id, sanitize_filename(name), ext))
    }

    pub fn parse_entry_filename(fname: &str, ext: &str) -> Option<(i32, String)> {
        let stem = fname.strip_suffix(&format!(".{}", ext))?;
        let pos = stem.find('_')?;
        let id: i32 = stem[..pos].parse().ok()?;
        let name = stem[pos + 1..].to_string();
        Some((id, name))
    }
}

pub(crate) fn sanitize_filename(name: &str) -> String {
    let s: String = name
        .chars()
        .map(|c| match c {
            '<' | '>' | ':' | '"' | '/' | '\\' | '|' | '?' | '*' => '_',
            c if c.is_control() => '_',
            c => c,
        })
        .collect();
    let s = s.trim_end_matches(|c: char| c == '.' || c == ' ' || c.is_control());
    if s.is_empty() {
        "unnamed".to_string()
    } else {
        s.to_string()
    }
}

// Metadata may change only the display casing while Windows resolves both
// spellings to the same file. Do not treat an unrelated existing file as this
// entry merely because its content or file ID happens to match.
pub(super) fn same_file_name(left: &Path, right: &Path) -> bool {
    if left == right {
        return true;
    }
    #[cfg(windows)]
    if left
        .to_string_lossy()
        .eq_ignore_ascii_case(&right.to_string_lossy())
    {
        if let (Ok(left), Ok(right)) = (std::fs::canonicalize(left), std::fs::canonicalize(right)) {
            return left == right;
        }
    }
    false
}
