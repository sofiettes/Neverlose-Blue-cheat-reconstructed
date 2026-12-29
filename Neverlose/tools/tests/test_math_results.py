"""Reconcile the published numerical studies without running the original software."""

import unittest
from collections import Counter

if __package__:
    from .offline_data import read_rows
else:
    from offline_data import read_rows


class MathResults(unittest.TestCase):
    def test_one_row_per_replay(self):
        counts = Counter()
        totals = Counter()
        studies = set()
        for row in read_rows("math-replays.csv"):
            group = row["group"]
            study = row["study"].strip()
            self.assertTrue(study)
            self.assertNotIn((group, study), studies)
            studies.add((group, study))
            cases = int(row["cases"])
            self.assertGreater(cases, 0)
            counts[group] += 1
            totals[group] += cases

        self.assertEqual(len(studies), 35)
        self.assertEqual(sum(totals.values()), 160641)
        self.assertEqual(
            {group: (counts[group], totals[group]) for group in counts},
            {
                "Reporting and time": (3, 6672),
                "Rounding and conversion": (5, 26338),
                "Scaling and binary32 exponentials": (6, 18029),
                "Environment and exceptions": (7, 68520),
                "SSE2 functions": (5, 19720),
                "x87 functions": (9, 21362),
            },
        )

    def test_native_results_include_both_argument_forms(self):
        # Each pair gives the nearest and adjacent counts for one argument form.
        per_form = {
            "ln": (574, 0),
            "log10": (572, 2),
            "exp": (724, 4),
            "atan": (2824, 4),
            "acos": (3294, 6),
            "asin": (3286, 14),
            "cos": (2352, 2),
            "sin": (2354, 0),
            "tan": (1570, 8),
        }
        rows = read_rows("math-native.csv")
        self.assertCountEqual([row["function"] for row in rows], list(per_form))
        for row in rows:
            function = row["function"]
            with self.subTest(function=function):
                nearest, adjacent = per_form[function]
                self.assertEqual(int(row["nearest_binary64"]), 2 * nearest)
                self.assertEqual(int(row["one_step_away"]), 2 * adjacent)
                self.assertEqual(int(row["results"]), 2 * (nearest + adjacent))
        self.assertEqual(sum(int(row["results"]) for row in rows), 35180)
        self.assertEqual(sum(int(row["one_step_away"]) for row in rows), 80)
