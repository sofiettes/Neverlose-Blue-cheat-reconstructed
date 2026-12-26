"""Cross-check the published virtual read results without a binary or device."""

import csv
from pathlib import Path
import unittest


TABLE = Path(__file__).resolve().parents[2] / "research-tools" / "crt-progress" / "reader.csv"
# Mode names refer to the fixtures documented beside reader.csv.
INITIAL_FLAGS = {
    "binary": 0x01,
    "text": 0x81,
    "pipe": 0x89,
    "device": 0xC1,
    "wide": 0x81,
    "wide-device": 0xC1,
    "console": 0xC1,
    "trailing": 0x81,
}
COLUMNS = ["mode", "input", "cases", "return_value", "final_flags", "lookahead", "resize"]
INPUTS = {"ordinary": 253, "LF": 1, "CR": 1, "Ctrl-Z": 1}
WIDE = {"wide", "wide-device", "console"}
EOF_MODES = {"text", "pipe", "wide", "console", "trailing"}


class ReaderTableTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with TABLE.open(encoding="ascii", newline="") as stream:
            reader = csv.DictReader(stream, strict=True)
            cls.header = reader.fieldnames
            cls.rows = list(reader)

    def test_reader_table_shape(self):
        self.assertEqual(self.header, COLUMNS)
        for index, row in enumerate(self.rows, 2):
            self.assertNotIn(None, row, f"Extra field in row {index}")
            self.assertNotIn(None, row.values(), f"Missing field in row {index}")

    def test_expected_input_counts_by_mode(self):
        expected = [(mode, kind) for mode in INITIAL_FLAGS for kind in INPUTS]
        self.assertCountEqual([(r["mode"], r["input"]) for r in self.rows], expected)
        for row in self.rows:
            self.assertEqual(row["cases"], str(INPUTS[row["input"]]))

    def test_reader_results_and_trailing_caller_status(self):
        for row in self.rows:
            mode, kind = row["mode"], row["input"]
            with self.subTest(mode=mode, kind=kind):
                at_eof = kind == "Ctrl-Z" and mode in EOF_MODES
                width = 2 if mode in WIDE else 1
                read_count = 0 if at_eof else width
                # For trailing, the recorded return is the caller's success status.
                expected = 0 if mode == "trailing" else read_count
                self.assertEqual(row["return_value"], str(expected))
                resize = mode == "trailing" and at_eof
                self.assertEqual(row["resize"], "1" if resize else "0")

    def test_flags_after_translation_and_rewind(self):
        for row in self.rows:
            mode, kind = row["mode"], row["input"]
            with self.subTest(mode=mode, kind=kind):
                flags = INITIAL_FLAGS[mode]
                translate_lines = mode not in {"binary", "console"}
                if kind == "LF" and translate_lines:
                    flags |= 0x04
                # Rewinding the trailing caller clears EOF before the final sample.
                if kind == "Ctrl-Z" and mode in EOF_MODES and mode != "trailing":
                    flags |= 0x02
                self.assertEqual(row["final_flags"], f"0x{flags:02X}")
                lookahead = translate_lines and kind == "CR"
                self.assertEqual(row["lookahead"], "1" if lookahead else "0")


if __name__ == "__main__":
    unittest.main()
