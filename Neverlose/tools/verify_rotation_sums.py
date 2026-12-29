"""Check addition order in the squared distances between synthetic rotations.

The inputs are zero or normal binary32 numbers. Arithmetic is exact
between roundings. The check excludes subnormal results and overflow.
The two controls differ only in the six quarter-turns.
"""

import json
from collections import Counter
from fractions import Fraction
from functools import lru_cache
from itertools import combinations, product
from typing import NamedTuple

UNIT_ROUNDOFF = Fraction(1, 2**24)
GAP_THRESHOLD = 6 * UNIT_ROUNDOFF


@lru_cache(maxsize=16384)
def rounded(value: Fraction) -> Fraction:
    """Round a rational to 24 significant bits, with ties going to even."""
    value = Fraction(value)
    if not value:
        return value
    magnitude = abs(value)
    exponent = magnitude.numerator.bit_length() - magnitude.denominator.bit_length()
    if magnitude < Fraction(2) ** exponent:
        exponent -= 1
    if not -126 <= exponent <= 127:
        raise ValueError("outside the normal binary32 range")
    step = Fraction(2) ** (exponent - 23)
    units = value / step
    result = round(units) * step
    if abs(result) >= 2**128:
        raise ValueError("binary32 overflow")
    return result


def addition_trees():
    """Yield the 12 sequential and 3 balanced sums, starting with XYZW."""
    for i, j in combinations(range(4), 2):
        k, m = sorted({0, 1, 2, 3} - {i, j})
        yield (((i, j), k), m)
        yield (((i, j), m), k)
        # A balanced split appears twice unless the first pair contains X.
        if i == 0:
            yield ((i, j), (k, m))


TREES = tuple(addition_trees())


def rounded_sum(tree, terms):
    if isinstance(tree, int):
        return terms[tree]
    left, right = tree
    return rounded(rounded_sum(left, terms) + rounded_sum(right, terms))


def distances(a, b, sign):
    terms = [rounded(rounded(x + sign * y) ** 2) for x, y in zip(a, b, strict=True)]
    return tuple(rounded_sum(tree, terms) for tree in TREES)


class Comparison(NamedTuple):
    exact_dot: Fraction
    relative_gap: Fraction
    minus: tuple[Fraction, ...]
    plus: tuple[Fraction, ...]

    def strictly_separated(self):
        """Check even when each side uses a different addition tree."""
        if self.exact_dot < 0:
            return min(self.minus) > max(self.plus)
        if self.exact_dot > 0:
            return max(self.minus) < min(self.plus)
        return False

    def sign_choices(self):
        """Use the same addition tree on each side. Equality keeps the input."""
        return tuple(x > y for x, y in zip(self.minus, self.plus, strict=True))

    def distances_vary(self):
        return len(set(self.minus)) > 1 or len(set(self.plus)) > 1


def compare(first, second) -> Comparison:
    """Compare squared distances to the second vector and its negative."""
    a, b = tuple(map(Fraction, first)), tuple(map(Fraction, second))
    for row in (a, b):
        if len(row) != 4 or not any(row) or any(x != rounded(x) for x in row):
            raise ValueError("expected four binary32 components and a nonzero norm")
    dot = sum(x * y for x, y in zip(a, b, strict=True))
    norm_sum = sum(x * x for x in a + b)
    gap = 2 * abs(dot) / norm_sum
    result = Comparison(dot, gap, distances(a, b, -1), distances(a, b, 1))
    # Each subtraction or addition error enters its square twice. The square
    # itself and at most three later additions bring the total to six factors.
    if gap > GAP_THRESHOLD and not result.strictly_separated():
        raise ArithmeticError("separation contradicts the roundoff bound")
    return result


def cube_rotations(*, round_trip=False):
    """Group the rotations by axis. Only the six quarter-turns change."""
    h = Fraction(11863283, 2**24)  # nearest binary32 value to 1 / sqrt(2)
    axis = h - UNIT_ROUNDOFF if round_trip else h
    half = Fraction(1, 2)
    # Three axial half-turns and the identity.
    for i in range(4):
        yield tuple(int(j == i) for j in range(4))
    for i, sign in product(range(3), (-1, 1)):
        yield tuple(sign * axis if j == i else 0 for j in range(3)) + (h,)
    # The last tied axis has a positive component.
    for i, j in combinations(range(3), 2):
        for sign in (-1, 1):
            row = [0] * 4
            row[i], row[j] = sign * h, h
            yield tuple(row)
    for x, y, w in product((-half, half), repeat=3):
        yield x, y, half, w


def cube_summary(*, round_trip=False):
    counts = Counter()
    rotations = tuple(cube_rotations(round_trip=round_trip))
    for a, b in product(rotations, repeat=2):
        result = compare(a, b)
        choices = result.sign_choices()
        counts["ordered_pairs"] += 1
        counts["exact_zero_dot"] += result.exact_dot == 0
        counts["pairs_with_varying_distances"] += result.distances_vary()
        counts["pairs_with_both_choices"] += len(set(choices)) > 1
        counts["strictly_separated"] += result.strictly_separated()
        counts["xyzw_negations_at_zero_dot"] += result.exact_dot == 0 and choices[0]
    return dict(counts)


if __name__ == "__main__":
    print(
        json.dumps({"cube": cube_summary(), "round_trip": cube_summary(round_trip=True)}, indent=2)
    )
