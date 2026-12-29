"""Check this source tree without reading any original reference artifact."""

import argparse
import hashlib
import json
import re
from pathlib import Path

from build_read_logs import check_build_inputs
from research_manifest import validate_research_transformations

parser = argparse.ArgumentParser()
parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
parser.add_argument(
    "--build", type=Path, help="Optional MSVC build directory for read-tlog inspection"
)
args = parser.parse_args()
root = args.root.resolve()
errors = []
checked = 0
candidate_hashes_checked = 0
candidate_eol_normalizations = 0


def check_candidate(path, record, hash_field, extent_field, label):
    """Validate declared Git bytes without requiring Git in a source archive."""
    global candidate_hashes_checked, candidate_eol_normalizations
    if not path.is_file():
        errors.append(f"missing {label}: {path}")
        return
    raw = path.read_bytes()
    policy = record.get("candidate_normalization")
    if policy == "git-text-lf":
        data = raw.replace(b"\r\n", b"\n")
    elif policy == "none":
        data = raw
    else:
        errors.append(f"invalid candidate normalization for {label}: {path}")
        return
    candidate_eol_normalizations += raw != data
    digest = hashlib.sha256(data).hexdigest()
    if digest != record[hash_field]:
        errors.append(f"changed {label}: {path}")
    if len(data) != record.get(extent_field):
        errors.append(f"changed {label} extent: {path}")
    blob = b"blob " + str(len(data)).encode("ascii") + b"\0" + data
    if hashlib.sha1(blob).hexdigest() != record.get("candidate_git_blob_oid"):
        errors.append(f"changed {label} Git blob: {path}")
    prior = record.get("pre_branding_candidate_sha256", "")
    if not re.fullmatch(r"[0-9a-f]{64}", prior):
        errors.append(f"invalid pre-branding candidate pin: {path}")
    if "branding_byte_identical" in record and record["branding_byte_identical"] is not (
        prior == digest
    ):
        errors.append(f"inconsistent canonical branding identity: {path}")
    candidate_hashes_checked += 1


def check_candidate_summary(metadata):
    records = [record for record in metadata["files"] if "candidate_git_blob_oid" in record]
    identical = sum(
        record.get("pre_branding_candidate_sha256")
        == record.get("candidate_sha256", record.get("sha256"))
        for record in records
    )
    summary = metadata.get("canonical_candidate_summary", {})
    expected = {
        "pinned_files": len(records),
        "branding_derived_files": len(records) - identical,
        "unchanged_pre_branding_git_files": identical,
    }
    if any(summary.get(key) != value for key, value in expected.items()):
        errors.append("inconsistent canonical candidate summary")


ABSOLUTE_INCLUDE = re.compile(r'^\s*#\s*include\s*["<](?:[a-zA-Z]:|[/\\])', re.MULTILINE)
BINARY_SUFFIXES = {".bin", ".lib", ".obj", ".dll", ".exe", ".pdb", ".zip"}


for path in root.rglob("*"):
    relative = path.relative_to(root)
    # Only root build/scratch trees are excluded. Nested research output must
    # not disappear merely because a utility called its directory "work".
    if relative.parts[0] in {"build", "work", ".git"} or "__pycache__" in relative.parts:
        continue
    if path.is_symlink():
        errors.append(f"source symlink: {relative}")
    if not path.is_file():
        continue
    checked += 1
    suffix = path.suffix.lower()
    if suffix in BINARY_SUFFIXES:
        errors.append(f"binary input: {relative}")
    if suffix in {".cpp", ".hpp", ".h"} and ABSOLUTE_INCLUDE.search(
        path.read_text(encoding="utf-8")
    ):
        errors.append(f"absolute include: {relative}")


manifest = json.loads((root / "recovered/PROVENANCE.json").read_text(encoding="utf-8"))
check_candidate_summary(manifest)
derived_checked = 0
for record in manifest["files"]:
    path = root / "recovered" / record["path"]
    check_candidate(path, record, "sha256", "bytes", "recovered source")
    if "original_sha256" in record:
        if not re.fullmatch(r"[0-9a-f]{64}", record["original_sha256"]):
            errors.append(f"invalid original recovered pin: {record['path']}")
        identical = record["original_sha256"] == record["sha256"]
        if record.get("byte_identical") is not identical:
            errors.append(f"inconsistent recovered identity claim: {record['path']}")
        if not identical:
            derived_checked += 1
            if record.get("derivation") != "textual-branding-rename":
                errors.append(f"unrecorded recovered derivation: {record['path']}")
static_tools_checked = 0
for metadata, base, field in (
    (root / "tools/static-analysis/SOURCE_PROVENANCE.json", root / "tools/static-analysis", "file"),
    (
        root / "tools/static-analysis/legacy-static/SOURCE_DECISIONS.json",
        root / "tools/static-analysis/legacy-static",
        "file",
    ),
):
    tool_manifest = json.loads(metadata.read_text(encoding="utf-8"))
    check_candidate_summary(tool_manifest)
    for record in tool_manifest["files"]:
        if "candidate_sha256" not in record:
            continue
        path = base / record[field]
        check_candidate(path, record, "candidate_sha256", "candidate_bytes", "pinned static tool")
        static_tools_checked += 1
runtime_imports_checked = 0
runtime_manifest = root.parent / "runtime/IMPORT_MANIFEST.json"
if runtime_manifest.is_file():
    runtime_root = (root.parent / "runtime").resolve()
    runtime_metadata = json.loads(runtime_manifest.read_text(encoding="utf-8"))
    check_candidate_summary(runtime_metadata)
    for record in runtime_metadata["files"]:
        if "candidate_sha256" not in record:
            continue
        path = (root.parent / record["path"]).resolve()
        if not path.is_relative_to(runtime_root):
            errors.append(f"runtime import path escaped its root: {record['path']}")
            continue
        check_candidate(
            path, record, "candidate_sha256", "candidate_bytes", "imported runtime source"
        )
        if not re.fullmatch(r"[0-9a-f]{64}", record.get("source_sha256", "")):
            errors.append(f"invalid original runtime source pin: {record['path']}")
        if record.get("candidate_matches_original_raw_sha256") is not (
            record.get("source_sha256") == record["candidate_sha256"]
        ):
            errors.append(f"inconsistent original/candidate runtime identity: {record['path']}")
        runtime_imports_checked += 1
research_root = root / "research-tools"
research_metadata = json.loads((research_root / "TRANSFORMATIONS.json").read_text(encoding="utf-8"))
research_validation = validate_research_transformations(research_root, research_metadata)
errors.extend(research_validation["errors"])
candidate_eol_normalizations += research_validation["normalized"]

third_party_checked = 0
for pin in root.glob("third_party/*/SOURCE_MANIFEST.json"):
    vendor_root = pin.parent.resolve()
    vendor = json.loads(pin.read_text(encoding="utf-8"))
    for record in vendor["files"]:
        path = (vendor_root / record["path"]).resolve()
        if not path.is_relative_to(vendor_root):
            errors.append(f"third-party path escaped its source root: {record['path']}")
            continue
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != record["sha256"]:
            errors.append(f"changed or missing pinned third-party source: {record['path']}")
        third_party_checked += 1

read_logs_checked = 0
if args.build:
    read_logs_checked, log_errors = check_build_inputs(args.build)
    errors.extend(log_errors)

result = {
    "passed": not errors,
    "source_files_checked": checked,
    "recovered_hashes_checked": len(manifest["files"]),
    "recovered_original_hashes_retained": sum(
        "original_sha256" in record for record in manifest["files"]
    ),
    "recovered_branding_derivations_checked": derived_checked,
    "static_tool_hashes_checked": static_tools_checked,
    "runtime_import_hashes_checked": runtime_imports_checked,
    "research_transformation_hashes_checked": research_validation["checked"],
    "research_transformation_source_records": research_validation["source_records"],
    "canonical_candidate_hashes_checked": candidate_hashes_checked,
    "working_copy_eol_normalizations": candidate_eol_normalizations,
    "third_party_source_hashes_checked": third_party_checked,
    "build_read_logs_checked": read_logs_checked,
    "errors": errors,
    "scope": "Bounded source/input check; not a compatibility or license attestation",
}
print(json.dumps(result, indent=2))
raise SystemExit(bool(errors))
