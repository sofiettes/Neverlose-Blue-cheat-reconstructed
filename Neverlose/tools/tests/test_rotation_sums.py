"""Addition order and sign checks on synthetic four-component vectors."""

import sys
import unittest
from collections import Counter
from fractions import Fraction
from itertools import permutations, product
from pathlib import Path
from unittest.mock import patch

with (
    patch.dict(sys.modules),
    patch.object(sys, "path", [str(Path(__file__).resolve().parents[1]), *sys.path]),
):
    import verify_rotation_sums as sums


def canonical(tree):
    """Ignore left/right swaps at each addition."""
    if isinstance(tree, int):
        return str(tree)
    left, right = sorted(map(canonical, tree))
    return f"({left}+{right})"


class RotationSumTests(unittest.TestCase):
    def test_halfway_values_round_to_the_even_neighbor(self):
        half_step = Fraction(1, 2**24)
        for sign in (-1, 1):
            self.assertEqual(sums.rounded(sign * (1 + half_step)), sign)
            self.assertEqual(sums.rounded(sign * (1 + 3 * half_step)), sign * (1 + 4 * half_step))

    def test_all_permutations_and_groupings(self):
        expected = set()
        for a, b, c, d in permutations(range(4)):
            shapes = [
                (((a, b), c), d),
                ((a, (b, c)), d),
                ((a, b), (c, d)),
                (a, ((b, c), d)),
                (a, (b, (c, d))),
            ]
            expected.update(map(canonical, shapes))
        self.assertEqual(len(sums.TREES), 15)
        self.assertEqual(set(map(canonical, sums.TREES)), expected)
        self.assertEqual(sums.TREES[0], (((0, 1), 2), 3))

    def test_cube_inputs(self):
        direct = list(sums.cube_rotations())
        after = list(sums.cube_rotations(round_trip=True))
        self.assertEqual(len(set(direct)), 24)
        self.assertEqual(len(set(after)), 24)
        changed = [(a, b) for a, b in zip(direct, after, strict=True) if a != b]
        self.assertEqual(len(changed), 6)
        h = Fraction.from_float(float.fromhex("0x1.6a09e6p-1"))
        for a, b in changed:
            self.assertEqual(a[3], h)
            self.assertEqual(b[3], h)
            self.assertEqual(sorted(map(abs, a[:3])), [0, 0, h])
            self.assertEqual(sorted(map(abs, b[:3])), [0, 0, h - Fraction(1, 2**24)])
            self.assertEqual(sum(abs(x - y) for x, y in zip(a, b)), Fraction(1, 2**24))

    def test_exact_tie_broken_in_two_sums(self):
        h = Fraction(11863283, 2**24)
        result = sums.compare((h, 0, 0, h), (-0.5, 0.5, 0.5, 0.5))
        self.assertEqual(result.exact_dot, 0)
        self.assertEqual(result.minus[0], 2 + Fraction(1, 2**22))
        self.assertEqual(result.plus[0], 2)
        self.assertEqual(sum(result.sign_choices()), 2)
        self.assertFalse(result.strictly_separated())

    def test_cube_totals(self):
        for repeated, zeros, varying, both, xyzw in (
            (False, 216, 192, 96, 16),
            (True, 162, 216, 48, 0),
        ):
            with self.subTest(round_trip=repeated):
                counts = sums.cube_summary(round_trip=repeated)
                self.assertEqual(counts["ordered_pairs"], 576)
                self.assertEqual(counts["exact_zero_dot"], zeros)
                self.assertEqual(counts["pairs_with_varying_distances"], varying)
                self.assertEqual(counts["pairs_with_both_choices"], both)
                self.assertEqual(counts["xyzw_negations_at_zero_dot"], xyzw)
                self.assertEqual(counts["strictly_separated"], 576 - zeros)
                ties = Counter()
                for a, b in product(sums.cube_rotations(round_trip=repeated), repeat=2):
                    result = sums.compare(a, b)
                    if not result.exact_dot:
                        ties[sum(result.sign_choices())] += 1
                self.assertEqual(ties, {0: zeros - both, 2: both})

    def test_threshold_covers_worst_case_rounding(self):
        u = Fraction(1, 2**24)
        lower, upper = (1 - u) ** 6, (1 + u) ** 6
        self.assertLess((upper - lower) / (upper + lower), sums.GAP_THRESHOLD)
        self.assertEqual(sums.GAP_THRESHOLD, 6 * u)
        for sign in (-1, 1):
            result = sums.compare((1, 0, 0, 0), (sign * 2**-20, 1, 0, 0))
            self.assertGreater(result.relative_gap, sums.GAP_THRESHOLD)
            self.assertTrue(result.strictly_separated())
            self.assertEqual(set(result.sign_choices()), {sign < 0})

    def test_small_negative_dot_can_round_to_a_tie(self):
        result = sums.compare((1, 0, 0, 0), (-(2**-26), 1, 0, 0))
        self.assertLess(result.exact_dot, 0)
        self.assertLess(result.relative_gap, sums.GAP_THRESHOLD)
        self.assertEqual(result.minus, result.plus)
        self.assertFalse(result.strictly_separated())
        self.assertFalse(any(result.sign_choices()))

    def test_matched_orders_can_hide_a_tie(self):
        u = Fraction(1, 2**24)
        half = Fraction(1, 2)
        a = (1, 0, 0, 1)
        b = (-half + u, half - 2 * u, half - u, half - 2 * u)
        result = sums.compare(a, b)
        self.assertEqual(result.exact_dot, -u)
        self.assertTrue(all(result.sign_choices()))
        # The smallest minus and largest plus occur in different orders.
        self.assertEqual(min(result.minus), 3 - 4 * u)
        self.assertEqual(max(result.plus), 3 - 4 * u)
        self.assertFalse(result.strictly_separated())
        self.assertFalse(sums.compare(a, tuple(-x for x in b)).strictly_separated())

    def test_reject_unsupported_inputs_and_intermediates(self):
        for row in [
            (1, 0, 0),
            (0, 0, 0, 0),
            (Fraction(1, 3), 0, 0, 0),
            (0, 2**-64, 0, 0),  # Subnormal square.
            (0, 2**64, 0, 0),  # Overflowing square.
        ]:
            with self.subTest(row=row), self.assertRaises(ValueError):
                sums.compare((1, 0, 0, 0), row)


if __name__ == "__main__":
    unittest.main()
