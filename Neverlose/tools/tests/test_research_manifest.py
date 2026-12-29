"""Provenance contract tests with disposable authored files only."""

import copy
import hashlib
import importlib.util
import tempfile
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location(
    "research_manifest", Path(__file__).resolve().parents[1] / "research_manifest.py"
)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class ResearchManifestTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.path = self.root / "source" / "authored.py"
        self.path.parent.mkdir()
        self.data = b"print('authored fixture')\n"
        self.path.write_bytes(self.data)
        self.record = {
            "disposition": "staged_source_only",
            "source_sha256": "a" * 64,
            "staged_path": "source/authored.py",
            "staged_sha256": hashlib.sha256(self.data).hexdigest(),
        }
        self.metadata = {
            "source_count": 1,
            "counts": {"staged_source_only": 1},
            "staged_normalization": "git-text-lf",
            "files": [self.record],
        }

    def validate(self):
        return module.validate_research_transformations(self.root, self.metadata)

    def test_canonical_file_passes_without_changing_original_identity(self):
        before = copy.deepcopy(self.metadata)
        result = self.validate()
        self.assertEqual(result["errors"], [])
        self.assertEqual(result["checked"], 1)
        self.assertEqual(self.metadata, before)

    def test_crlf_checkout_has_same_canonical_identity(self):
        self.path.write_bytes(self.data.replace(b"\n", b"\r\n"))
        result = self.validate()
        self.assertEqual(result["errors"], [])
        self.assertEqual(result["normalized"], 1)

    def test_changed_content_fails(self):
        self.path.write_bytes(b"print('changed')\n")
        self.assertIn(
            "changed staged research source: source/authored.py", self.validate()["errors"]
        )

    def test_missing_source_fails(self):
        self.path.unlink()
        self.assertIn(
            "missing staged research source: source/authored.py", self.validate()["errors"]
        )

    def test_parent_path_is_rejected_before_reading(self):
        self.record["staged_path"] = "source/../../outside.py"
        result = self.validate()
        self.assertEqual(result["checked"], 0)
        self.assertTrue(any("escaped" in error for error in result["errors"]))

    def test_windows_drive_path_is_rejected(self):
        self.record["staged_path"] = "C:/outside.py"
        self.assertTrue(any("escaped" in error for error in self.validate()["errors"]))

    def test_non_source_path_is_rejected(self):
        self.record["staged_path"] = "README.md"
        self.assertTrue(any("escaped" in error for error in self.validate()["errors"]))

    def test_duplicate_paths_fail(self):
        self.metadata["files"].append(copy.deepcopy(self.record))
        self.metadata["source_count"] = 2
        self.metadata["counts"]["staged_source_only"] = 2
        self.assertTrue(any("duplicate" in error for error in self.validate()["errors"]))

    def test_missing_normalization_fails(self):
        self.metadata.pop("staged_normalization")
        self.assertTrue(any("normalization" in error for error in self.validate()["errors"]))

    def test_bad_original_pin_fails(self):
        self.record["source_sha256"] = "not-a-hash"
        self.assertIn("invalid original research source pin", self.validate()["errors"])

    def test_bad_staged_pin_fails(self):
        self.record["staged_sha256"] = "not-a-hash"
        self.assertTrue(any("invalid staged" in error for error in self.validate()["errors"]))

    def test_summary_drift_fails(self):
        self.metadata["source_count"] = 2
        self.metadata["counts"]["staged_source_only"] = 2
        self.assertEqual(len(self.validate()["errors"]), 2)

    def test_malformed_record_list_fails(self):
        self.metadata["files"] = ["not-an-object"]
        self.assertEqual(self.validate()["checked"], 0)
        self.assertTrue(self.validate()["errors"])

    def test_malformed_metadata_fails_without_reading_files(self):
        result = module.validate_research_transformations(self.root, [])
        self.assertEqual(result["checked"], 0)
        self.assertTrue(result["errors"])

    def test_unhashable_disposition_fails_as_metadata(self):
        self.record["disposition"] = []
        self.assertEqual(self.validate()["checked"], 0)
        self.assertTrue(self.validate()["errors"])

    def test_held_source_is_not_required_on_disk(self):
        self.record["disposition"] = "hold_instruction_proof"
        self.metadata["counts"] = {"hold_instruction_proof": 1}
        self.path.unlink()
        result = self.validate()
        self.assertEqual(result["errors"], [])
        self.assertEqual(result["checked"], 0)


if __name__ == "__main__":
    unittest.main()
