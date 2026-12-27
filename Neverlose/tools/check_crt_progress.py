"""Reconcile the published CRT aggregate tables using only this source tree."""

import csv
from hashlib import sha256
from pathlib import Path
import re
import sys
from typing import NamedTuple


ROOT = Path(__file__).resolve().parents[1] / "research-tools" / "crt-progress"
BASELINE = "Public baseline"
ORIGINS = (BASELINE, "Earlier extension", "Integrated draft", "Imported work", "New reconstruction")
OPENING_ROWS = (BASELINE, "Earlier work")
CHECKPOINT_COUNT = 81
GROUP_COUNT = 107

# Pin only the normalized public group table. This catches transfers between
# groups that leave both the checkpoint and origin subtotals unchanged.
GROUP_SHA256 = "21c5ba1da7275282e3b00df56bbd8954b035bfb98a32279a7af2e03159e974f2"


class Counts(NamedTuple):
    starts: int
    bytes: int
    changed_only_starts: int
    changed_only_bytes: int

    def plus(self, other):
        return Counts(*(a + b for a, b in zip(self, other)))


ZERO = Counts(0, 0, 0, 0)
PUBLIC = Counts(2428, 6823, 9, 26)
TOTAL = Counts(31951, 87051, 128, 263)
COLUMNS = list(Counts._fields)
HEADERS = {
    "groups.csv": ["checkpoint", "group", "origin"] + COLUMNS,
    "origins.csv": ["origin"] + COLUMNS,
    "checkpoints.csv": ["checkpoint"] + [prefix + key for prefix in ("added_", "total_")
                                        for key in COLUMNS],
}


def counts(fields, where):
    if not all(re.fullmatch(r"0|[1-9][0-9]{0,8}", value) for value in fields):
        raise ValueError(f"{where} requires plain unsigned decimal counts")
    result = Counts(*map(int, fields))
    total, size, flagged, flagged_size = result
    if not total or flagged > total:
        raise ValueError(f"{where} has inconsistent instruction counts")
    # Both disjoint subsets must be representable by 1 to 15 byte instructions.
    for starts, extent in ((flagged, flagged_size), (total - flagged, size - flagged_size)):
        if not starts <= extent <= 15 * starts:
            raise ValueError(f"{where} has inconsistent byte counts")
    return result


def read_tables(root):
    tables = {}
    for filename, header in HEADERS.items():
        with (root / filename).open(encoding="ascii", newline="") as source:
            rows = csv.reader(source, strict=True)
            if next(rows, []) != header:
                raise ValueError(f"{filename} has the wrong header")
            tables[filename] = list(rows)
    return tables


def aggregate_groups(groups):
    """Count each group once, allowing its evidence to span several origins."""
    by_stage, by_origin, owners = {}, {}, {}
    pairs = set()
    previous_stage = None
    for i, row in enumerate(groups, 2):
        where = f"groups.csv row {i}"
        if len(row) != 7:
            raise ValueError(f"{where} has the wrong column count")
        stage, group, origin = row[:3]
        if not all(re.fullmatch(r"[A-Za-z][A-Za-z0-9]*(?:[ -][A-Za-z0-9]+)*", s) for s in (stage, group)):
            raise ValueError(f"{where} requires a plain group and checkpoint name")
        if origin not in ORIGINS or (origin == BASELINE) != (stage == BASELINE):
            raise ValueError(f"{where} has an invalid origin or misplaced baseline")
        if (group, origin) in pairs or owners.setdefault(group, stage) != stage:
            raise ValueError(f"{where} repeats or moves a group")
        # A late row can silently change a closed checkpoint's subtotal.
        if stage != previous_stage and stage in by_stage:
            raise ValueError(f"{where} reopens checkpoint {stage}")
        previous_stage = stage
        pairs.add((group, origin))
        amount = counts(row[3:], where)
        by_stage[stage] = by_stage.get(stage, ZERO).plus(amount)
        by_origin[origin] = by_origin.get(origin, ZERO).plus(amount)

    if by_stage.get(BASELINE) != PUBLIC or tuple(by_stage)[:len(OPENING_ROWS)] != OPENING_ROWS:
        raise ValueError("The opening baseline must contribute 2,428 starts exactly once")
    if len(owners) != GROUP_COUNT or len(by_stage) != len(OPENING_ROWS) + CHECKPOINT_COUNT:
        raise ValueError(f"Expected {GROUP_COUNT} groups and {CHECKPOINT_COUNT} checkpoints")
    return by_stage, by_origin


def check_origins(origins, by_origin):
    if [row[:1] for row in origins] != [[name] for name in ORIGINS]:
        raise ValueError("Missing, repeated or out-of-order origin")
    for row in origins:
        if len(row) != 5 or counts(row[1:], row[0]) != by_origin.get(row[0]):
            raise ValueError(f"Incorrect origin subtotal for {row[0]}")


def check_history(history, by_stage):
    """Rebuild the cumulative inventory from independent group totals."""
    if [row[:1] for row in history] != [[name] for name in by_stage]:
        raise ValueError("Missing, repeated or out-of-order checkpoint")
    running = ZERO
    for row in history:
        name = row[0]
        if len(row) != 9 or counts(row[1:5], name) != by_stage[name]:
            raise ValueError(f"Incorrect addition for {name}")
        running = running.plus(by_stage[name])
        if counts(row[5:], name) != running:
            raise ValueError(f"Incorrect running total for {name}")
    if running != TOTAL:
        raise ValueError("The final research total differs from the recorded checkpoint")
    return running


def validate(tables):
    groups = tables["groups.csv"]
    by_stage, by_origin = aggregate_groups(groups)
    check_origins(tables["origins.csv"], by_origin)
    total = check_history(tables["checkpoints.csv"], by_stage)

    canonical = "".join(",".join(row) + "\n" for row in [HEADERS["groups.csv"], *groups])
    if sha256(canonical.encode("ascii")).hexdigest() != GROUP_SHA256:
        raise ValueError("Group breakdown differs from the recorded snapshot")
    return total


def main():
    try:
        total = validate(read_tables(ROOT))
    except (OSError, ValueError, csv.Error) as exc:
        print(f"CRT progress check failed. {exc}", file=sys.stderr)
        return 1
    print(f"CRT totals agree across {CHECKPOINT_COUNT} checkpoints, "
          f"{GROUP_COUNT} groups and {len(ORIGINS)} origins. "
          f"{total.starts:,} starts cover {total.bytes:,} bytes. "
          f"{total.changed_only_starts} starts and {total.changed_only_bytes} bytes carry the input flag.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
