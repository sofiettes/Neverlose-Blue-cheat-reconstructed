"""Compare the offline C++ transcript with frozen synthetic reference observations."""

import argparse
from collections import Counter
import hashlib
from pathlib import Path
import subprocess
import sys


HERE = Path(__file__).resolve().parent
N = 570
INPUT_SHA256 = "8087df65252e7b53448e5bd97f0922f430a941a46c09cd2efa277a444ebf4f3f"
EXPECTED_SHA256 = "95962168b7ae2b0cf672ae3cc9be7fc03b2115b4024bd3d8fa388038a83bffe6"
PHASES_SHA256 = "6db2572287e70ab64277ff923acf5688bb09c97e66e724c743b5b12ebd63c282"
EVENTS_SHA256 = "213eb163609a9bc257f9472778863eba0e9f15b4cec740d431722ee4f79d8d01"


def canonical(data, source, rows=N):
    data = data.replace(b"\r\n", b"\n")
    if b"\r" in data or not data.endswith(b"\n") or data.count(b"\n") != rows:
        raise ValueError(f"{source}: expected {rows} LF-terminated rows")
    return data


def fixture(name, digest, rows=N):
    data = canonical((HERE / name).read_bytes(), name, rows)
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"{name}: SHA-256 mismatch")
    return data


def inspect_events(inputs, phases):
    """Reconcile the frozen landmarks with the phase rows, not live lock behavior."""
    events = fixture("events.tsv", EVENTS_SHA256, N + 1).splitlines()[1:]
    labels = {b"rank": b"ranked", b"zero": b"zero", b"sync": b"sync",
              b"entry40": b"slot40", b"zero40": b"zero40", b"gate": b"gate"}
    totals = Counter()
    checkpoints = 0
    for row, steps, event in zip(inputs.splitlines(), phases.splitlines(), events):
        case, landmarks, _, _, _, _ = event.split(b"\t")
        tokens = steps.split()
        markers = landmarks.split(b",")
        sequence = [labels[m] for m in markers if m in labels]
        if (row.split()[0] != case or tokens[0] != case or len(tokens) != 1 + 3 * len(sequence)
                or tokens[1::3] != sequence):
            raise ValueError(f"events.tsv: misaligned checkpoints at {case!r}")
        checkpoints += len(sequence)
        totals.update(markers)
    print(f"Frozen evidence: {totals[b'return']} parent returns, {totals[b'exception']} errors, "
          f"{totals[b'entry40'] - totals[b'slot40']} direct +40; {checkpoints} checkpoints")


def compare(actual, expected, source):
    for n, (a, e) in enumerate(zip(actual.splitlines(), expected.splitlines()), start=1):
        if a == e:
            continue
        name = e.split(b" ", 1)[0].decode("ascii")
        offset = next((i for i, (x, y) in enumerate(zip(a, e)) if x != y), min(len(a), len(e)))
        raise ValueError(
            f"{source}: row {n} ({name}), byte {offset}: "
            f"got {a[offset:offset + 40]!r}, expected {e[offset:offset + 40]!r}"
        )
    if actual != expected:
        raise ValueError(f"{source}: output record boundaries differ")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path, help="compiled replay executable")
    args = parser.parse_args()
    inputs = fixture("inputs.txt", INPUT_SHA256)
    phases = fixture("phases.txt", PHASES_SHA256)
    inspect_events(inputs, phases)
    observations = fixture("expect.txt", EXPECTED_SHA256)
    if [r.split()[0] for r in inputs.splitlines()] != [r.split()[0] for r in observations.splitlines()]:
        raise ValueError("expect.txt: case IDs do not match inputs")
    driver = str(args.driver.resolve(strict=True))
    for name, expected, flags in (
        ("expect.txt", observations, []),
        ("phases.txt", phases, ["--phases"]),
    ):
        result = subprocess.run(
            [driver, *flags], input=inputs, stdout=subprocess.PIPE, check=True, timeout=60
        )
        actual = canonical(result.stdout, "driver")
        compare(actual, expected, name)
        print(f"{name}: {N}/{N} synthetic rows matched; SHA-256 {hashlib.sha256(actual).hexdigest()}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(f"replay failed: {error}")
