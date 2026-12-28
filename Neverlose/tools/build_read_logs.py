"""Inspect MSVC compiler and linker input logs without opening the inputs."""

from pathlib import Path


# Keep the previous checkout name out of displayed diagnostics.
HISTORICAL_ROOTS = tuple(
    bytes.fromhex(value).decode("utf-8")
    for value in ("5c66656d626f7963756d5c74685c", "5c66656d626f7963756d5c62696e735c")
)
REFERENCE_ROOTS = (
    "\\neverlose\\th\\",
    "\\endless-loader-research\\",
    "\\neverlose\\bins\\",
    *HISTORICAL_ROOTS,
)


def contains_reference_input(data: bytes) -> bool:
    """Check each logged path, including a final line without a newline."""
    if data.startswith((b"\xff\xfe", b"\xfe\xff")):
        encoding = "utf-16"
    elif b"\0" in data[:64]:
        encoding = "utf-16-le"
    else:
        encoding = "utf-8"

    text = data.decode(encoding, errors="replace").lower().replace("/", "\\")
    if any(root in text for root in REFERENCE_ROOTS):
        return True
    return any(line.endswith(".bin") for line in text.splitlines())


def check_build_inputs(build: Path) -> tuple[int, list[str]]:
    """Return the number of read logs inspected and any source boundary errors."""
    errors = []
    count = 0
    for path in build.rglob("*.read.*.tlog"):
        count += 1
        if contains_reference_input(path.read_bytes()):
            errors.append(f"reference input in build read log: {path}")
    if not count:
        errors.append("no compiler/link read logs found")
    return count, errors
