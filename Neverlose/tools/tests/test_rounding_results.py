"""Check published counts and reconstruct the integer rounding sequences."""

import unittest
from math import ceil, floor, trunc

if __package__:
    from .offline_data import read_report
else:
    from offline_data import read_report


class RoundingResults(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        data = read_report("rounding.json")
        cls.trig = data["trigonometry"]
        cls.words = data["control_words"]

    def test_components_and_settings(self):
        data = self.trig
        self.assertEqual(data["angles"], 514)
        self.assertEqual(data["components_per_setting"], 2 * data["angles"])
        self.assertEqual(data["precision_bits"], [24, 53, 64])
        modes = 1 + len(data["changes_from_nearest_even"])
        self.assertEqual(data["settings"], modes * len(data["precision_bits"]))
        self.assertEqual(data["distinct_result_sets"], modes)
        self.assertEqual(data["differences_within_each_rounding_mode"], 0)
        self.assertEqual(data["separate_vs_paired_extended_differences"], 0)
        self.assertEqual(data["binary32_double_rounding_differences"], 0)

    def test_rounding_directions(self):
        changes = self.trig["changes_from_nearest_even"]
        stores = self.trig["store_only_differences"]
        expected = {
            "down": (500, 514, 522, 8, 7),
            "up": (523, 514, 506, 4, 4),
            "toward_zero": (501, 536, 548, 12, 11),
        }
        self.assertEqual(self.trig["largest_extended_change_in_steps"], 1)
        self.assertEqual(changes.keys(), expected.keys())
        self.assertEqual(stores.keys(), expected.keys())
        for direction, (extended, double, single, store64, store32) in expected.items():
            with self.subTest(direction=direction):
                self.assertEqual(
                    changes[direction],
                    {"extended": extended, "binary64": double, "binary32": single},
                )
                self.assertEqual(stores[direction], {"binary64": store64, "binary32": store32})

    def test_reference_differences_by_input_precision(self):
        differences = self.trig["nearest_even_reference_differences"]
        self.assertEqual(self.trig["binary32_angles"], 129)
        subset = differences["binary32_angles"]
        self.assertEqual(subset, {"extended": 37, "binary64": 4, "binary32": 0})
        others = {key: count - subset[key] for key, count in differences["all_angles"].items()}
        self.assertEqual(others, {"extended": 94, "binary64": 4, "binary32": 4})

    def test_control_word_readbacks_and_integer_rounding(self):
        data = self.words
        self.assertEqual(data["requested"], 14)
        self.assertEqual(data["unchanged"], 3)
        self.assertEqual(data["unchanged"] + data["only_bit_6_changed"], data["requested"])
        inputs = [quarter / 4 for quarter in range(-16, 17)]
        sequences = {tuple(map(mode, inputs)) for mode in (round, floor, ceil, trunc)}
        self.assertEqual(data["inputs_per_word"], len(inputs))
        self.assertEqual(data["results"], data["requested"] * len(inputs))
        self.assertEqual(data["distinct_result_sets"], len(sequences))


if __name__ == "__main__":
    unittest.main()
