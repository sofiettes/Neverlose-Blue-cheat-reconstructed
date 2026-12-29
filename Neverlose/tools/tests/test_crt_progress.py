"""Check the aggregate snapshot and reject inconsistent public progress data."""

import importlib.util
import unittest
from pathlib import Path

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
        self.assertEqual(total, (33008, 89807, 137, 289))
        self.assertEqual(len(self.history), 89)
        self.assertEqual(len(self.groups), 117)
        self.assertEqual(len({row[1] for row in self.groups}), 113)
        self.assertEqual(self.history[0][5:], ["2428", "6823", "9", "26"])
        self.assertEqual(self.origins[-1], ["New reconstruction", "30161", "81834", "125", "251"])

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
        self.assertEqual(self.checkpoint(67)[:5], ["File mode parsing", "567", "1449", "0", "0"])
        self.assertEqual(self.checkpoint(67)[5:], ["29812", "81165", "125", "249"])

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
        self.assertEqual(
            self.checkpoint(66)[:5], ["Stream opening adapters", "144", "348", "0", "0"]
        )
        self.assertEqual(self.checkpoint(66)[5:], ["29245", "79716", "125", "249"])
        self.assertEqual(self.additions(66, 67), [711, 1797, 0, 0])
        self.assertEqual(self.additions(64, 67), [1001, 2579, 3, 7])
        # Linked requests and direct parser tests exercise many of the same instructions.
        for number in (66, 67):
            label = self.checkpoint(number)[0]
            self.assertEqual(
                [row[:3] for row in self.groups if row[0] == label],
                [[label, label, "New reconstruction"]],
            )

    def test_file_operations_and_comparison_add_each_group_once(self):
        expected = (
            ("Descriptor opening checks", 146, 426),
            ("File creation options", 165, 456),
            ("File handle management", 193, 499),
            ("Descriptor reservation", 167, 448),
            ("Wide file opening", 288, 847),
            ("Narrow path conversion", 42, 110),
            ("Lock initialization and application type", 28, 81),
            ("Bounded byte comparison", 44, 115),
        )
        for number, (label, starts, size) in enumerate(expected, 68):
            with self.subTest(checkpoint=number):
                counts = [str(starts), str(size), "0", "0"]
                self.assertEqual(self.checkpoint(number)[:5], [label, *counts])
                self.assertEqual(self.checkpoint(number)[7:], ["125", "249"])
                rows = [row for row in self.groups if row[0] == label]
                self.assertEqual(rows, [[label, label, "New reconstruction", *counts]])
        self.assertEqual(self.additions(68, 75), [1073, 2982, 0, 0])

    def test_descriptor_table_growth_and_startup_preserve_prior_counts(self):
        self.assertEqual(self.checkpoint(75)[5:], ["30885", "84147", "125", "249"])
        expected = (
            (76, "Descriptor table capacity", 51, 155, 30936, 84302),
            (77, "Descriptor table startup and shutdown", 184, 495, 31120, 84797),
        )
        for number, name, starts, size, total, extent in expected:
            with self.subTest(checkpoint=number):
                added = [str(starts), str(size), "0", "0"]
                running = [str(total), str(extent), "125", "249"]
                self.assertEqual(self.checkpoint(number), [name, *added, *running])
                rows = [row for row in self.groups if row[0] == name]
                self.assertEqual(rows, [[name, name, "New reconstruction", *added]])
        self.assertEqual(self.additions(76, 77), [235, 650, 0, 0])

    def test_stream_checkpoints_preserve_the_flagged_subset(self):
        expected = (
            (78, "Descriptor and stream shutdown", [452, 1198, 3, 14], [31572, 85995, 128, 263]),
            (79, "Stream buffer configuration", [195, 507, 0, 0], [31767, 86502, 128, 263]),
            (80, "Descriptor to stream conversion", [87, 263, 0, 0], [31854, 86765, 128, 263]),
            (81, "Locked byte reader", [97, 286, 0, 0], [31951, 87051, 128, 263]),
        )
        for number, name, added, total in expected:
            with self.subTest(checkpoint=number):
                self.assertEqual(self.checkpoint(number), [name, *map(str, added + total)])
                rows = [row for row in self.groups if row[0] == name]
                self.assertEqual(rows, [[name, name, "New reconstruction", *map(str, added)]])
        self.assertEqual(self.additions(68, 79), [1955, 5337, 3, 14])
        self.assertEqual(self.additions(80, 81), [184, 549, 0, 0])
        self.assertEqual(self.additions(68, 81), [2139, 5886, 3, 14])

    def test_floor_counts_changed_inputs_once(self):
        name = "Binary64 floor"
        added = ["138", "443", "9", "26"]
        rows = [row for row in self.groups if row[0] == name]
        self.assertEqual(rows, [[name, name, "New reconstruction", *added]])
        self.assertEqual(self.checkpoint(82), [name, *added, "32089", "87494", "137", "289"])
        starts, size, flagged, flagged_size = self.additions(82, 82)
        self.assertEqual((starts - flagged, size - flagged_size), (129, 417))

    def test_scaling_classification_and_conversion(self):
        cases = (
            (83, "Binary32 scaling and normalization", 228, 617, 32317, 88111),
            (84, "Floating-point classification and sign", 112, 239, 32429, 88350),
            (85, "Binary80 to signed integer conversion", 50, 129, 32479, 88479),
        )
        for number, name, starts, size, total, byte_count in cases:
            with self.subTest(checkpoint=number):
                added = [str(starts), str(size), "0", "0"]
                rows = [row for row in self.groups if row[0] == name]
                self.assertEqual(rows, [[name, name, "New reconstruction", *added]])
                self.assertEqual(
                    self.checkpoint(number),
                    [
                        name,
                        *added,
                        str(total),
                        str(byte_count),
                        "137",
                        "289",
                    ],
                )
        self.assertEqual(self.additions(83, 85), [390, 985, 0, 0])

    def test_status_reporting_preserves_the_flagged_subset(self):
        name = "Floating-point status and error reporting"
        added = ["330", "780", "0", "0"]
        rows = [row for row in self.groups if row[0] == name]
        self.assertEqual(rows, [[name, name, "New reconstruction", *added]])
        self.assertEqual(self.checkpoint(86), [name, *added, "32809", "89259", "137", "289"])
        self.assertEqual(self.additions(83, 86), [720, 1765, 0, 0])

    def test_exponential_adds_only_the_new_caller(self):
        name = "Single-precision exponential and scaling"
        added = ["199", "548", "0", "0"]
        rows = [row for row in self.groups if row[0] == name]
        self.assertEqual(rows, [[name, name, "New reconstruction", *added]])
        self.assertEqual(self.checkpoint(87), [name, *added, "33008", "89807", "137", "289"])
        self.assertEqual(self.additions(83, 87), [919, 2313, 0, 0])

    def test_masked_creation_paths_are_excluded(self):
        # Six instructions spanning 21 bytes are unreachable after masking.
        self.assertEqual(self.additions(69, 69), [171 - 6, 477 - 21, 0, 0])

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

    def test_late_group_cannot_reopen_an_earlier_checkpoint(self):
        # Move one of the baseline groups, leaving every subtotal unchanged.
        self.groups.append(self.groups.pop(1))
        self.reject("reopens checkpoint")

    def inflate_checkpoint(self, number, starts, size):
        # Keep all three tables consistent to exercise the independent total.
        checkpoint = self.checkpoint(number)
        (group,) = (row for row in self.groups if row[0] == checkpoint[0])
        origin = next(row for row in self.origins if row[0] == group[2])
        changes = [(group, 3), (origin, 1), (checkpoint, 1)]
        changes.extend((row, 5) for row in self.history[self.history.index(checkpoint) :])
        for row, column in changes:
            row[column] = str(int(row[column]) + starts)
            row[column + 1] = str(int(row[column + 1]) + size)

    def test_repeated_comparison_visits_are_not_new_instructions(self):
        self.inflate_checkpoint(75, 38, 95)
        self.reject("final research total")

    def test_status_reporting_cannot_recount_the_error_slot_getter(self):
        # Both call sites use the same seven instructions in the public context baseline.
        self.inflate_checkpoint(86, 7, 19)
        self.reject("final research total")

    def test_startup_cannot_double_count_shutdown(self):
        self.inflate_checkpoint(77, 452, 1198)
        self.reject("final research total")

    def test_buffer_configuration_cannot_double_count_descriptor_conversion(self):
        self.inflate_checkpoint(79, 87, 263)
        self.reject("final research total")

    def test_descriptor_conversion_cannot_double_count_the_byte_reader(self):
        self.inflate_checkpoint(80, 97, 286)
        self.reject("final research total")

    def test_baseline_cannot_reappear_under_a_new_name(self):
        self.groups.append(
            ["Earlier work", "Additional group", "Public baseline", "1", "1", "0", "0"]
        )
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

    def test_reject_paths_formulas_and_ambiguous_labels(self):
        for label in ("../unrelated", "=1+2", "group/extra", "Group ", "File  opening"):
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
