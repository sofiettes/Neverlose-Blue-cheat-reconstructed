"""Check the published offline results using only the standard library."""

import math
import struct
import unittest
from collections import Counter
from io import StringIO
from itertools import product

if __package__:
    from .offline_data import parse_report, parse_rows, read_report, read_rows
else:
    from offline_data import parse_report, parse_rows, read_report, read_rows

UNCHANGED = "00000000 00000000 41A00000"


def binary32(word):
    """Decode the displayed bit pattern independently of host byte order."""
    return struct.unpack(">f", bytes.fromhex(word))[0]


class ReportReaderTests(unittest.TestCase):
    def test_csv_requires_unique_nonblank_column_names(self):
        for header in ("", "\n", "a,\n", "a,  \n", "a,b,a\n"):
            with self.subTest(header=header), self.assertRaises(ValueError):
                parse_rows(StringIO(header))

    def test_csv_rejects_short_and_long_rows(self):
        for row in ("1", "1,2,3"):
            with self.subTest(row=row), self.assertRaisesRegex(ValueError, "CSV line 2"):
                parse_rows(StringIO(f"a,b\n{row}\n"))

    def test_csv_preserves_empty_cells_and_quoted_commas(self):
        rows = parse_rows(StringIO('a,b,c\n,"two, parts",\n'))
        self.assertEqual(rows, [{"a": "", "b": "two, parts", "c": ""}])

    def test_json_rejects_duplicate_fields_at_any_depth(self):
        for text in ('{"a": 1, "a": 2}', '{"outer": {"b": 1, "b": 1}}'):
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, "duplicate JSON"):
                parse_report(text)

    def test_json_rejects_nonfinite_numbers_including_overflow(self):
        for number in ("NaN", "Infinity", "-Infinity", "1e9999", "-1e9999"):
            with self.subTest(number=number), self.assertRaisesRegex(ValueError, "nonfinite"):
                parse_report(f'{{"count": {number}}}')

    def test_json_preserves_integer_and_decimal_types(self):
        count, ratio = parse_report("[2, 0.125]")
        self.assertIs(type(count), int)
        self.assertEqual(ratio, 0.125)


class ResolverResults(unittest.TestCase):
    def test_default_and_extended_outputs(self):
        rows = read_rows("resolver.csv")
        suites = {row["suite"] for row in rows}
        self.assertEqual(len(suites), len(rows))
        self.assertEqual(
            suites,
            {
                "poses",
                "cycle",
                "samples",
                "ranking",
                "ring",
                "entry",
                "apply",
                "engine",
                "motion",
                "activity",
                "studio",
                "trace",
                "fp",
            },
        )
        longer = {"cycle", "ring", "engine", "motion", "activity", "studio", "trace", "fp"}
        digests = []
        for row in rows:
            name = row["suite"]
            with self.subTest(suite=name):
                self.assertEqual(int(row["default_cases"]), 4096)
                digests.append(row["default_output_sha256"])
                if name in longer:
                    expected = 16384 if name == "motion" else 32768
                    self.assertEqual(int(row["extended_cases"]), expected)
                    digests.append(row["extended_output_sha256"])
                else:
                    self.assertEqual(row["extended_cases"], "")
                    self.assertEqual(row["extended_output_sha256"], "")
        for digest in digests:
            self.assertRegex(digest, r"^[a-f0-9]{64}$")
        self.assertEqual(len(set(digests)), len(digests))


class PredictionAndScoringResults(unittest.TestCase):
    def setUp(self):
        self.report = read_report("prediction-scoring.json")
        self.shared = self.report["shared_runs"]
        self.additional = self.report["additional_runs"]

    def test_report_overlap(self):
        for suite, passed in (("prediction_tests", 123), ("scoring_tests", 210)):
            self.assertEqual(self.report[suite], {"passed": passed, "skipped": 0, "failed": 0})
        self.assertEqual(len(self.shared), 15)
        self.assertEqual(len(self.additional), 13)
        self.assertTrue(self.shared.keys().isdisjoint(self.additional))
        for name, run in (self.shared | self.additional).items():
            with self.subTest(run=name):
                for value in run.values():
                    self.assertIs(type(value), int)
                    self.assertGreaterEqual(value, 0)
                if name == "seed":
                    self.assertNotIn("differences", run)
                    self.assertEqual(run["comparisons"], 5120)
                else:
                    self.assertEqual(run["differences"], 0)

    def test_each_estimate_variant_has_its_own_denominator(self):
        for suffix in ("", "_cpu_estimate"):
            with self.subTest(variant=suffix):
                joined = self.shared["joined" + suffix]
                routes = ("direct", "second", "retry", "fallback")
                self.assertEqual(sum(joined[key] for key in routes), joined["owner_passes"])
                self.assertEqual(joined["owner_passes"], 96)
                scorer = self.additional["scorer" + suffix]
                self.assertEqual(
                    (scorer["passes"], scorer["attempts"], scorer["hits"]), (384, 19013, 11318)
                )
                scenes = self.additional["scenes" + suffix]
                self.assertEqual(scenes["passes"], 12)
                self.assertEqual(
                    [scenes[key] for key in ("accepted", "rankings", "pending")], [10, 11, 9]
                )

    def test_motion_fields(self):
        run = self.shared["motion_emulated"]
        self.assertEqual(run["cases"], 4096)
        self.assertEqual(run["fields"], 12 * run["cases"])
        self.assertEqual(run["sweep_requests"], 19049)


class AntiAimResults(unittest.TestCase):
    def setUp(self):
        self.report = read_report("anti-aim.json")

    def test_cases_and_executions(self):
        groups = self.report["core_cases"]
        self.assertEqual(len(groups), 9)
        self.assertEqual(sum(groups.values()), self.report["authored_vectors"])
        self.assertEqual(sum(groups.values()), 6945)
        self.assertEqual(4 * groups["owner"], self.report["owner_runs"])
        coverage = self.report["coverage"]
        self.assertEqual(coverage["context_sites"], coverage["audited_sites"])

    def test_settings_and_arithmetic(self):
        settings = self.report["settings"]
        extra = sum(settings[key] for key in ("rotation", "desync", "target"))
        self.assertEqual(sum(settings["cases"].values()) + extra, settings["vectors"])
        self.assertEqual(settings["vectors"], 1037)
        arithmetic = self.report["local_game_arithmetic"]
        for name, expected in (("client", 1860), ("engine", 1217)):
            group = arithmetic[name]
            self.assertEqual(sum(group["cases"].values()), group["observations"])
            self.assertEqual(group["observations"], expected)

    def test_partition_totals(self):
        capsule = self.report["capsule"]
        self.assertEqual(capsule["vectors"], 1556)
        for group in ("cases", "routes", "rows_by_written_bytes"):
            self.assertEqual(sum(capsule[group].values()), capsule["vectors"])
        self.assertEqual(capsule["compared_bytes"], 33 * capsule["vectors"])
        hull = self.report["hull"]
        self.assertEqual(hull["vectors"], 190)
        for group in ("groups", "outcomes"):
            self.assertEqual(sum(hull[group].values()), hull["vectors"])
        rays = self.report["target_rays"]
        self.assertEqual(rays["calls"], 2 * rays["cases"]["opposing"])


class MatrixResults(unittest.TestCase):
    def setUp(self):
        self.rows = read_rows("matrix.csv")

    def test_rejection_order_and_retained_words(self):
        self.assertEqual([int(row["case_id"]) for row in self.rows], list(range(1, 18)))
        for row in self.rows:
            for side in ("core", "client"):
                with self.subTest(case=row["case_id"], side=side):
                    outcome = row[side + "_outcome"]
                    xyz = row[side + "_row"]
                    self.assertRegex(xyz, r"^[0-9A-F]{8}( [0-9A-F]{8}){2}$")
                    self.assertIn(row[side + "_clipped"], {"0", "1"})
                    self.assertTrue(math.isfinite(binary32(row[side + "_projection"])))
                    squared = row[side + "_squared"]
                    if outcome == "small":
                        self.assertEqual(squared, "")
                    else:
                        distance = binary32(squared)
                        self.assertTrue(math.isfinite(distance))
                        self.assertGreaterEqual(distance, 0)
                        self.assertEqual(outcome, "large" if distance >= 900 else "stored")
                    self.assertEqual(xyz == UNCHANGED, outcome != "stored")

    def test_distinct_decisions_and_output_words(self):
        outcomes = Counter((row["core_outcome"], row["client_outcome"]) for row in self.rows)
        self.assertEqual(
            outcomes,
            {
                ("small", "small"): 4,
                ("large", "large"): 2,
                ("stored", "stored"): 8,
                ("small", "stored"): 1,
                ("large", "stored"): 1,
                ("stored", "large"): 1,
            },
        )
        cutoff_changes = write_changes = row_changes = word_changes = 0
        for row in self.rows:
            left = abs(binary32(row["core_projection"])) > 3
            right = abs(binary32(row["client_projection"])) > 3
            cutoff_changes += left != right
            write_changes += (row["core_outcome"] == "stored") != (
                row["client_outcome"] == "stored"
            )
            row_changes += row["core_row"] != row["client_row"]
            words = zip(row["core_row"].split(), row["client_row"].split(), strict=True)
            word_changes += sum(a != b for a, b in words)
        self.assertEqual((cutoff_changes, write_changes), (6, 3))
        self.assertEqual((row_changes, word_changes), (11, 17))


class RotationResults(unittest.TestCase):
    """Check the recorded directions independently of the interpolation code."""

    def setUp(self):
        self.rows = read_rows("rotation.csv")

    def test_sample_grid(self):
        expected = product(range(1, 65), ("0.1", "0.25", "0.5", "0.75"))
        pairs = [(int(row["steps_above_minus_one"]), row["weight"]) for row in self.rows]
        self.assertCountEqual(pairs, expected)

        for row in self.rows:
            step = int(row["steps_above_minus_one"])
            with self.subTest(step=step, weight=row["weight"]):
                self.assertEqual(row["sample_w"], f"{0xBF800000 - step:08X}")
                w = binary32(row["sample_w"])
                # Round the square before subtracting it from one.
                square = struct.unpack(">f", struct.pack(">f", w * w))[0]
                x = math.sqrt(1.0 - square)
                self.assertEqual(row["sample_x"], struct.pack(">f", x).hex().upper())

    def unit_quaternion(self, words):
        self.assertRegex(words, r"^[0-9A-F]{8}( [0-9A-F]{8}){3}$")
        q = [binary32(word) for word in words.split()]
        length = math.hypot(*q)
        self.assertTrue(math.isfinite(length) and length > 0)
        return [v / length for v in q]

    def test_orientation_differences(self):
        for row in self.rows:
            step = int(row["steps_above_minus_one"])
            with self.subTest(step=step, weight=row["weight"]):
                group = self.unit_quaternion(row["group_xyzw"])
                tail = self.unit_quaternion(row["remainder_xyzw"])

                # Either sign describes the same orientation. The shorter
                # chord belongs in the numerator even at a near half turn.
                opposite = [-v for v in tail]
                short, long = sorted((math.dist(group, tail), math.dist(group, opposite)))
                angle = math.degrees(4 * math.atan2(short, long))
                self.assertAlmostEqual(angle, float(row["angle_degrees"]), delta=5.1e-9)

                self.assertEqual(group[1:3], [0, 0])
                if step <= 16:
                    self.assertLess(tail[2], 0)
                    self.assertEqual(tail[3], 0)
                    self.assertGreater(angle, 179.72)
                else:
                    self.assertEqual(tail[1:3], [0, 0])
                    self.assertLess(angle, 0.003021)


if __name__ == "__main__":
    unittest.main()
