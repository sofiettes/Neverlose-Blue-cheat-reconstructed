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

The 2,046 printed traces cover all combinations of up to four skipped entries, followed by exhaustion, a successful claim with zero, one or three retries, or either allocation outcome. Each case checks the returned cell, retained lock, untouched entries and flags.

## What a successful comparison tells you

A successful comparison means the expected word matched the current word. If the word already contained bit 13, another caller owns the slot. The selector must release the stream before advancing to the next entry.

Seven silent cases in [`check_retries`](tests.cpp) check the expected, observed and proposed flag words on every attempt.

| First candidate | Expected outcome | Cases |
| --- | --- | ---: |
| No change, one change or two changes to unrelated bits | Keep the lock and preserve the latest flags. | 3 |
| Already claimed when the lock is acquired | Release the stream, then report exhaustion or select the next entry. | 2 |
| Claimed during the first comparison | Retry with the updated flags, then release the stream and check for another entry. | 2 |

The fixture supplies flag words in one thread. It models only the two stream fields needed for selection. It does not exercise OS locks, thread scheduling, malformed tables or exception unwinding.
