# C runtime research progress

The 26 December 2026 snapshot covers **29,101 distinct instruction starts and 79,368 nonoverlapping bytes** in selected C runtime routines. The [historical public baseline](../RECONSTRUCTION_PROGRESS.md) of 2,428 starts is already included once.

These figures describe the cumulative research inventory. The [source map](../../src/crt_model/README.md) and [validation record](../../VALIDATION.md#offline-crt-publication) describe what this checkout includes. The ledger cannot tell you how much of the original program is complete or when it will be finished. A whole-program percentage would require an audited count of all original instructions and a complete inventory of recovered work.

| Inventory segment | Starts | Bytes | Flagged starts | Flagged bytes |
| --- | ---: | ---: | ---: | ---: |
| Historical public baseline | 2,428 | 6,823 | 9 | 26 |
| Other work before the named checkpoints | 1,531 | 4,113 | 3 | 12 |
| Checkpoints 1 to 39 | 19,069 | 51,992 | 107 | 198 |
| Checkpoints 40 to 50 | 2,971 | 8,220 | 0 | 0 |
| Checkpoints 51 to 63 | 2,812 | 7,438 | 3 | 6 |
| Checkpoint 64 | 151 | 427 | 0 | 0 |
| Checkpoint 65 | 139 | 355 | 3 | 7 |
| **Total** | **29,101** | **79,368** | **125** | **249** |

## How checkpoint 65 handles competing claims

I connected four routines for allocating, selecting, releasing and discarding
stream slots. A caller can see a free slot, acquire its lock and find that
another caller has already reserved it. Even if the comparison succeeds,
the selector must check the previous reservation bit before keeping the slot.

| Instruction-level inputs | Cases | Distinct starts | Bytes | Local transitions |
| --- | ---: | ---: | ---: | ---: |
| Opening requests | 288 | 136 | 348 | 137 |
| Selector control and six changed inputs | 7 | 53 | 123 | 55 |
| Combined, counting overlaps once | 295 | 139 | 355 | 142 |

Four selector trials released a lost candidate. Two ran out of entries and
two selected a later stream. The release path accounts for the three new
flagged starts. The [standalone selector](../crt-streams/selector/README.md)
shows the words used for the comparison and how the retry works.

The opening requests replace the 288 earlier cases. Only the seven selector
trials increase the case count. After checkpoints 64 and 65, 12 of the
32 opening candidates are in the inventory. The other 20 include the mode
parser and [descriptor callers](../crt-streams/descriptor/README.md).

## What checkpoint 64 added

I checked the byte and wide stream-opening wrappers against 288 simulated
requests. The eight routines cover default and explicit sharing, argument
validation, opening and cleanup. All 151 new instruction locations were
observed with ordinary inputs. None needed a changed-input flag.

The [opening example](../crt-streams/opening/README.md) shows why the order
matters. On a full table, a nonempty malformed mode can return error 24
before the parser runs. With a free slot, the same mode reaches the parser
and returns error 22. In both cases the descriptor service stays idle.

## Checkpoints 51 through 63

I added stream input, block output, flushing, descriptor commit and position
queries. The three new flags come from checkpoint 56. A simulated writer
reported seven bytes for a six-byte request. That reply reached three
instructions that cap the count. Bounded replies covered the other 224
instructions in the block writer and its flush helper.

## Why a return value of -1 is ambiguous

The [position tests](../crt-streams/position/tell32.cpp) compare three calls
on each of 1,349 paired inputs. In 344 cases, narrowing returned all ones
without touching the error state. In 485 other cases, the wide position
exceeded 2,147,483,647. Narrowing returned the same bits and set error 22.

The [seek experiment](../crt-streams/position/end-query.csv) covers 11 positions,
two device replies and three callers. A failed end query followed by a successful
restore left system error 5 pending. On five of the eleven failed queries, the
caller with its own context replaced runtime error 13 with 22 while preserving
system error 5. The [table tests](../../tools/tests/test_crt_position.py) check
all 66 rows. The example uses simulated devices and ordinary returns.

## Reading the tables

- [Checkpoints](checkpoints.csv) starts with two opening balances, followed by 65 checkpoints in order. Sum the added columns or use the final cumulative row.
- [Groups](groups.csv) splits the inventory into 91 groups. Four groups each draw from two origins, so the file contains 95 data rows. Each row contributes to just one checkpoint.
- [Origins](origins.csv) separates the public baseline, earlier extensions, integrated drafts, imported work and new reconstruction. These are five ways a start entered the ledger. All three tables describe the same inventory.

A start counts once regardless of how often a test reaches it. Bytes are instruction lengths. The `changed_only` columns preserve the inventory flag for evidence tied to changing inputs. These counts are subsets of the totals. A flag alone cannot establish execution under ordinary inputs. The baseline includes nine locations absent from its historical test traces.

## Reading a single byte

I ran the offline Win32 reader with all 256 byte values in eight configurations.
Each run supplied a single unit. Wide units had a zero high byte. When the model
asked for a second unit after a carriage return, the scripted read succeeded
with no more data. No live file or console was involved.

In the text-file case, supplying Ctrl-Z (0x1A) left the byte in the buffer and
returned zero. The trailing-byte caller checked both the return value and the
word in its cleared buffer. Only Ctrl-Z led to a virtual resize. Rewinding then
cleared the end-of-file flag. Both functions returned zero. For the reader,
zero meant no bytes were delivered. For the caller, zero meant success.

| Fixture | Ctrl-Z result | End-of-file flag at exit | Extra read after CR |
| --- | ---: | --- | --- |
| Binary | 1 byte | Clear | No |
| Text file or pipe | 0 bytes | Set | Yes |
| Byte device | 1 byte | Clear | Yes |
| Wide text file | 0 bytes | Set | Yes |
| Wide device | 2 bytes | Clear | Yes |
| Wide console | 0 bytes | Set | No |
| Trailing-byte caller | Success (0) | Clear after rewind | Yes |

The [reader table](reader.csv) groups all 2,048 runs by mode and input.
Each mode has a row for LF (0x0A), CR (0x0D), Ctrl-Z and the other 253 values.
The 32 rows describe outcomes across 28 execution paths. They add no instruction
locations to the inventory.

- `return_value` counts bytes for direct reads. For `trailing` it records the caller's status.
- `final_flags` is the descriptor byte. The bits used here are open (0x01), end of file
  (0x02), leading LF (0x04), pipe (0x08), device (0x40) and text (0x80).
- `lookahead` and `resize` record whether the model requested those operations.

## Checking the snapshot

From the repository root, run the [validator](../../tools/check_crt_progress.py), [inventory tests](../../tools/tests/test_crt_progress.py) and [reader tests](../../tools/tests/test_crt_reader.py) with Python.

```text
python -B Neverlose/tools/check_crt_progress.py
python -B -m unittest discover -s Neverlose/tools/tests -p "test_crt_*.py"
```

The validator reconciles the three inventory tables and checks a fingerprint of the
group breakdown. The Python tests check both the reader and position
tables against the documented fixture rules. They use the published results.
To run the C++ models directly, follow the [build guide](../crt-streams/README.md#build-and-test).
The tests cover the supplied inputs and simulated devices.
