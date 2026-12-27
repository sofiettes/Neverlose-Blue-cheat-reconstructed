"""Check the frozen seek experiment independently of the C++ stream examples."""

import csv
from itertools import product
from pathlib import Path
import unittest


TABLE = (
    Path(__file__).resolve().parents[2]
    / "research-tools"
    / "crt-streams"
    / "position"
    / "end-query.csv"
)
FIELDS = [
    "position",
    "end_reply",
    "caller",
    "wide_result",
    "result",
    "pending_primary",
    "pending_system",
    "published_primary",
    "published_system",
]
POSITIONS = [
    500,
    508,
    509,
    510,
    2147484155,
    2147484156,
    2147484157,
    4294967295,
    4294967301,
    4294967804,
    4294967805,
]
CALLERS = ("position-forward", "narrow-owned", "narrow-borrowed")


class PositionTableTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with TABLE.open(encoding="ascii", newline="") as stream:
            reader = csv.DictReader(stream, strict=True)
            cls.header = reader.fieldnames
            cls.rows = list(reader)

    def test_every_combination_appears_once(self):
        self.assertEqual(self.header, FIELDS)
        for row in self.rows:
            self.assertEqual(list(row), FIELDS)
            self.assertNotIn(None, row.values())
        keys = [(row["position"], row["end_reply"], row["caller"]) for row in self.rows]
        self.assertCountEqual(keys, product(map(str, POSITIONS), ("same", "error 5"), CALLERS))

    def test_position_and_error_publication(self):
        for row in self.rows:
            with self.subTest(row=row):
                failed = row["end_reply"] == "error 5"
                # At EOF the unread suffix takes three device bytes. A failed
                # query with a successful restore uses the 512-byte buffer.
                position = int(row["position"])
                wide = position + 3 - 512 if failed else position - 3
                overflow = row["caller"] != "position-forward" and wide > 2147483647
                self.assertEqual(row["wide_result"], str(wide))
                self.assertEqual(row["result"], "-1" if overflow else str(wide))

                primary = "13" if failed else ""
                if overflow:
                    primary = "22"
                pending = (primary, "5" if failed else "")
                published = pending if row["caller"] == "narrow-owned" else ("", "")
                self.assertEqual((row["pending_primary"], row["pending_system"]), pending)
                self.assertEqual((row["published_primary"], row["published_system"]), published)


if __name__ == "__main__":
    unittest.main()
