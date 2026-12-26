# Selecting a stream slot

The table starts with three reserved entries. The selector begins at index 3 while its caller holds the table lock. When it succeeds, it writes a pointer into the output cell and leaves the stream locked for its caller. The return value always points at the output cell. Dereference it to distinguish success from exhaustion.

[Build all examples and run the tests](../README.md#build-and-test) from the parent directory.

## Reading the code

[selector.hpp](selector.hpp) implements the scan. [tests.cpp](tests.cpp) injects deterministic replies and verifies the state of every entry and the order of service calls. Each printed row lists the inputs on the left and the branch names on the right. For example, two consecutive `compare` entries show a retry.

| Input | Effect |
| --- | --- |
| `busy` | Skip a stream whose flag word already has bit 13 set. |
| `won:1` | A writer changes an unrelated flag once before the compare succeeds. Preserve that change and return the reserved slot. |
| `lost:0` | Another caller reserves the slot between the first check and the locked read. Release it and continue. |
| `lost:2` | The compare fails twice. The retry sees a reservation, releases the slot and continues. |
| `new` | An empty entry receives storage. Initialize it, reserve it, acquire its lock and return it. |
| `failed` | An empty entry stays empty after the allocation calls. Stop the scan with an empty result. |

The tests cover all combinations of up to four skipped entries, followed by exhaustion, a successful claim with zero, one or three retries, or either allocation outcome. Each case checks the returned cell, retained lock, untouched entries and flags. The example uses explicit state changes in a single thread. It makes no claim about scheduling, OS lock behavior, malformed tables or exception unwinding. The implementation models only the two stream fields needed for selection.
