"""Check the aggregate snapshot and reject inconsistent public progress data."""

import importlib.util
from pathlib import Path
import unittest


spec = importlib.util.spec_from_file_location(
    "check_crt_progress", Path(__file__).resolve().parents[1] / "check_crt_progress.py"
)
progress = importlib.util.module_from_spec(spec)
spec.loader.exec_module(progress)


class CrtProgressTests(unittest.TestCase):
    def setUp(self):
        # Each case edits a fresh in-memory copy of the public tables.
        self.tables = progress.read_tables(progress.ROOT)
        self.groups = self.tables["groups.csv"]
        self.origins = self.tables["origins.csv"]
        self.history = self.tables["checkpoints.csv"]

    def reject(self, reason):
        with self.assertRaisesRegex(ValueError, reason):
            progress.validate(self.tables)

    def test_snapshot_reconciles(self):
        total = progress.validate(self.tables)
        self.assertEqual(total, (29812, 81165, 125, 249))
        self.assertEqual(len(self.history), 69)
        self.assertEqual(self.history[0][5:], ["2428", "6823", "9", "26"])
        self.assertEqual(self.history[-1][:5], ["File mode parsing", "567", "1449", "0", "0"])

    def checkpoint(self, number):
        # The CSV starts with the public baseline and the earlier work.
        return self.history[len(progress.OPENING_ROWS) + number - 1]

    def additions(self, first, last):
        rows = [self.checkpoint(i) for i in range(first, last + 1)]
        return [sum(int(row[i]) for row in rows) for i in range(1, 5)]

    def test_prior_snapshots_remain_unchanged(self):
        self.assertEqual(self.checkpoint(39)[0], "Stream buffer exhaustion")
        self.assertEqual(self.checkpoint(39)[5:], ["23028", "62928", "119", "236"])
        self.assertEqual(self.additions(40, 50), [2971, 8220, 0, 0])
        self.assertEqual(self.checkpoint(50)[0], "Descriptor reads")
        self.assertEqual(self.checkpoint(50)[5:], ["25999", "71148", "119", "236"])

        self.assertEqual(self.checkpoint(63)[0], "Stream position in 32 bits")
        self.assertEqual(self.checkpoint(63)[5:], ["28811", "78586", "122", "242"])

    def test_opening_wrappers_contribute_once(self):
        rows = [row for row in self.groups if row[0] == self.checkpoint(64)[0]]
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0][2:], ["New reconstruction", "151", "427", "0", "0"])
        self.assertEqual(self.additions(51, 64), [2963, 7865, 3, 6])
        self.assertEqual(self.checkpoint(64)[5:], ["28962", "79013", "122", "242"])

    def test_slot_selection_preserves_the_flagged_subset(self):
        slots = self.checkpoint(65)
        rows = [row for row in self.groups if row[0] == slots[0]]
        self.assertEqual(rows, [[slots[0], slots[0], "New reconstruction", "139", "355", "3", "7"]])
        # Ordinary openings reach 136 starts in 348 bytes. Only the scripted
        # lost-claim path adds the remaining three starts and seven bytes.
        starts, size, flagged, flagged_size = self.additions(65, 65)
        self.assertEqual((starts - flagged, size - flagged_size), (136, 348))
        self.assertEqual(self.additions(51, 65), [3102, 8220, 6, 13])

    def test_adapters_and_mode_helpers_extend_the_opening_inventory_once(self):
        self.assertEqual(self.checkpoint(65)[5:], ["29101", "79368", "125", "249"])
        self.assertEqual(self.checkpoint(66)[:5], ["Stream opening adapters", "144", "348", "0", "0"])
        self.assertEqual(self.checkpoint(66)[5:], ["29245", "79716", "125", "249"])
        self.assertEqual(self.additions(66, 67), [711, 1797, 0, 0])
        self.assertEqual(self.additions(64, 67), [1001, 2579, 3, 7])
        # Linked requests and direct parser tests exercise many of the same instructions.
        for number in (66, 67):
            label = self.checkpoint(number)[0]
            self.assertEqual([row[:3] for row in self.groups if row[0] == label],
                             [[label, label, "New reconstruction"]])

    def test_block_writer_flags_through_checkpoint_64(self):
        self.assertEqual(self.additions(51, 63), [2812, 7438, 3, 6])
        writer = self.checkpoint(56)
        self.assertEqual(writer[:5], ["Buffered block output", "227", "528", "3", "6"])
        self.assertEqual(self.additions(51, 55)[2:], [0, 0])
        self.assertEqual(self.additions(57, 64)[2:], [0, 0])

    def test_incomplete_update_leaves_a_missing_checkpoint(self):
        self.history.pop()
        self.reject("out-of-order checkpoint")

    def test_moving_a_group_between_checkpoints_is_rejected(self):
        self.groups[-1][1] = self.groups[-2][1]
        self.reject("repeats or moves a group")

    def test_duplicate_group_is_not_an_addition(self):
        self.groups.append(self.groups[0].copy())
        self.reject("repeats or moves a group")

    def test_baseline_cannot_reappear_under_a_new_name(self):
        self.groups.append(["Earlier work", "Additional group", "Public baseline", "1", "1", "0", "0"])
        self.reject("misplaced baseline")

    def test_checkpoint_order_is_significant(self):
        self.history[2], self.history[3] = self.history[3], self.history[2]
        self.reject("out-of-order checkpoint")

    def test_missing_origin(self):
        self.origins.pop()
        self.reject("Missing, repeated or out-of-order origin")

    def test_inconsistent_origin_subtotal(self):
        self.origins[0][1] = "2429"
        self.reject("origin subtotal")

    def test_stale_checkpoint_addition(self):
        self.history[-1][2] = str(int(self.history[-1][2]) - 1)
        self.reject("Incorrect addition")

    def test_midpoint_drift_with_unchanged_final_total(self):
        self.history[2][5] = "4836"
        self.reject("running total")

    def test_changed_only_is_a_subset(self):
        self.groups[0][5] = "205"
        self.reject("inconsistent instruction counts")

    def test_changed_bytes_without_changed_instructions(self):
        self.groups[0][-1] = "1"
        self.reject("inconsistent byte counts")

    def test_impossible_instruction_width(self):
        self.groups[0][4] = "3061"
        self.reject("inconsistent byte counts")

    def test_missing_column(self):
        self.groups[0].pop()
        self.reject("wrong column count")

    def test_reject_paths_and_formula_labels(self):
        for label in ("../unrelated", "=1+2", "group/extra"):
            with self.subTest(label=label):
                self.groups[0][1] = label
                self.reject("plain group")

    def test_reject_noncanonical_counts(self):
        for bad in ("-1", "2.5", "0204", "2e2", "", " 204"):
            with self.subTest(value=bad):
                self.groups[0][3] = bad
                self.reject("unsigned decimal")

    def test_balanced_reallocation_still_changes_the_snapshot(self):
        # The same checkpoint and origin lose and gain one byte.
        self.groups[0][4] = "523"
        self.groups[1][4] = "637"
        self.reject("Group breakdown differs")


if __name__ == "__main__":
    unittest.main()
