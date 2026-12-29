"""Use synthetic MSVC logs to test the optional source boundary check."""

import importlib.util
import tempfile
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location(
    "build_read_logs", Path(__file__).resolve().parents[1] / "build_read_logs.py"
)
logs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(logs)


class BuildReadLogTests(unittest.TestCase):
    def test_binary_at_end_of_line_or_file(self):
        for encoding in ("utf-8", "utf-16", "utf-16-le", "utf-16-be"):
            for ending in ("\n", "\r\n", ""):
                with self.subTest(encoding=encoding, ending=ending):
                    data = ("^source.cpp\r\nassets/LOOKUP.BIN" + ending).encode(encoding)
                    if encoding == "utf-16-be":
                        data = b"\xfe\xff" + data
                    self.assertTrue(logs.contains_reference_input(data))

    def test_reference_directories_ignore_case_and_slash_style(self):
        roots = ("/Neverlose/tH/", "/Neverlose/BINS/", "/endless-loader-research/")
        for root in (*roots, *logs.HISTORICAL_ROOTS):
            with self.subTest(root=root):
                data = f"C:/fixture{root}header.hpp".encode("utf-16")
                self.assertTrue(logs.contains_reference_input(data))

    def test_similar_names_are_allowed(self):
        data = b"^src/module.cpp\r\nC:/SDK/bin/input.h\r\nsrc/input.bin.hpp\n"
        self.assertFalse(logs.contains_reference_input(data))

    def test_only_read_logs_count(self):
        with tempfile.TemporaryDirectory() as folder:
            build = Path(folder)
            nested = build / "Debug" / "project.tlog"
            nested.mkdir(parents=True)
            (nested / "CL.write.1.tlog").write_bytes(b"output.bin\n")
            count, errors = logs.check_build_inputs(build)
            self.assertEqual(count, 0)
            self.assertEqual(errors, ["no compiler/link read logs found"])

            (nested / "CL.read.1.tlog").write_bytes(b"include/common.hpp\n")
            link = nested / "link.read.1.tlog"
            link.write_bytes(b"input.bin\r\n")
            count, errors = logs.check_build_inputs(build)
            self.assertEqual(count, 2)
            self.assertEqual(errors, [f"reference input in build read log: {link}"])


if __name__ == "__main__":
    unittest.main()
