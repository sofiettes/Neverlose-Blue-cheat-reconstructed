"""Read the published data without silently discarding headers, keys or cells."""

import csv
import json
import math
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "research-tools" / "offline-results"


def parse_rows(stream):
    """Check the header and row widths before mapping cells to column names."""
    reader = csv.reader(stream, strict=True)
    header = next(reader, None)
    if not header or any(not column.strip() for column in header):
        raise ValueError("CSV requires a header with nonblank column names")
    if len(set(header)) != len(header):
        raise ValueError("duplicate CSV column name")

    rows = []
    for cells in reader:
        if len(cells) != len(header):
            raise ValueError(
                f"CSV line {reader.line_num} has {len(cells)} cells, expected {len(header)}"
            )
        rows.append(dict(zip(header, cells, strict=True)))
    return rows


def read_rows(name):
    with (DATA / name).open(encoding="utf-8", newline="") as stream:
        return parse_rows(stream)


def unique_fields(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON field {key!r}")
        result[key] = value
    return result


def finite_number(token):
    value = float(token)
    if not math.isfinite(value):
        raise ValueError(f"nonfinite JSON number {token!r}")
    return value


def parse_report(text):
    return json.loads(
        text,
        object_pairs_hook=unique_fields,
        parse_constant=finite_number,
        parse_float=finite_number,
    )


def read_report(name):
    return parse_report((DATA / name).read_text(encoding="utf-8"))
