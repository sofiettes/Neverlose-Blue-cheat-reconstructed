"""Rebuild the frozen 346-case context fixture from the existing suite and its additions."""

from hashlib import sha256
import json
from pathlib import Path
import sys


HERE = Path(__file__).resolve().parent
EXPECTED_SHA256 = "6f515d0329fc42cbe4c35224f9424b42bb18855843bd1744cc672bf23506df92"
ERROR_TABLE_ADDRESS = 0x42165198


def read_json(name):
    return json.loads((HERE / name).read_bytes())


def assemble():
    baseline = read_json("inputs.json")
    extension = read_json("cleanup_cases.json")
    retained = [case for case in baseline["cases"] if case["id"] != extension["superseded"]]
    if len(retained) != 293 or len(extension["cases"]) != 53:
        raise ValueError("Expected 293 retained cases and 53 cleanup cases")

    # Reuse the baseline error mapping in its original block position.
    # Both block order and object key order are significant for the frozen hash.
    blocks = retained[0]["initial"]["memory_blocks"]
    (table,) = (block for block in blocks if block["address"] == ERROR_TABLE_ADDRESS)
    for case in extension["cases"]:
        memory = case["initial"]["memory_blocks"]
        memory[memory.index("baseline_error_table")] = table

    data = {
        "version": baseline["version"],
        "expected": extension["expected"],
        "cases": retained + extension["cases"],
    }
    encoded = (json.dumps(data, separators=(",", ":")) + "\n").encode("ascii")
    if sha256(encoded).hexdigest() != EXPECTED_SHA256:
        raise ValueError("The assembled context cases differ from the validated fixture")
    return encoded


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: assemble_inputs.py OUTPUT_DIRECTORY")
    output = Path(sys.argv[1]) / "inputs746.json"
    data = assemble()
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(data)


if __name__ == "__main__":
    main()
