"""Validate file identity metadata; never import or execute research sources."""

from collections import Counter
import hashlib
from pathlib import Path, PurePosixPath, PureWindowsPath
import re


def validate_research_transformations(research_root, metadata):
    """Return bounded errors/counts for the manifest's staged-file subset."""
    root = Path(research_root).resolve()
    source_root = (root / "source").resolve()
    errors = []
    checked = normalized = 0
    if not isinstance(metadata, dict):
        return {
            "errors": ["research transformations metadata must be an object"],
            "checked": 0,
            "normalized": 0,
            "source_records": 0,
        }
    files = metadata.get("files")
    if not isinstance(files, list) or not all(isinstance(item, dict) for item in files):
        return {
            "errors": ["research transformations files must be an object list"],
            "checked": 0,
            "normalized": 0,
            "source_records": 0,
        }
    if not all(isinstance(item.get("disposition"), str) for item in files):
        return {
            "errors": ["research transformations dispositions must be strings"],
            "checked": 0,
            "normalized": 0,
            "source_records": len(files),
        }
    if metadata.get("source_count") != len(files):
        errors.append("research transformations source_count does not match its records")
    counts = dict(Counter(item.get("disposition") for item in files))
    if metadata.get("counts") != counts:
        errors.append("research transformations disposition counts do not match its records")
    if metadata.get("staged_normalization") != "git-text-lf":
        errors.append("research transformations must declare git-text-lf normalization")
    paths = set()
    for item in files:
        if not re.fullmatch(r"[0-9a-f]{64}", str(item.get("source_sha256", ""))):
            errors.append("invalid original research source pin")
        if item.get("disposition") != "staged_source_only":
            continue
        name = item.get("staged_path")
        if not isinstance(name, str) or not name or "\\" in name:
            errors.append("invalid staged research path")
            continue
        relative = PurePosixPath(name)
        if relative.is_absolute() or PureWindowsPath(name).drive or ".." in relative.parts:
            errors.append(f"staged research path escaped its source root: {name}")
            continue
        path = (root / name).resolve()
        if not path.is_relative_to(source_root):
            errors.append(f"staged research path escaped its source root: {name}")
            continue
        if path in paths:
            errors.append(f"duplicate staged research path: {name}")
            continue
        paths.add(path)
        expected = item.get("staged_sha256", "")
        if not re.fullmatch(r"[0-9a-f]{64}", str(expected)):
            errors.append(f"invalid staged research pin: {name}")
            continue
        if not path.is_file():
            errors.append(f"missing staged research source: {name}")
            continue
        raw = path.read_bytes()
        canonical = raw.replace(b"\r\n", b"\n")
        normalized += raw != canonical
        if hashlib.sha256(canonical).hexdigest() != expected:
            errors.append(f"changed staged research source: {name}")
        checked += 1
    return {
        "errors": errors,
        "checked": checked,
        "normalized": normalized,
        "source_records": len(files),
    }
