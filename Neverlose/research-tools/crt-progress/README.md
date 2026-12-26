# C runtime research progress

The 26 December 2026 snapshot covers **25,999 distinct instruction starts and 71,148 nonoverlapping bytes** in selected C runtime routines. The [historical public baseline](../RECONSTRUCTION_PROGRESS.md) of 2,428 starts is already included once.

These figures describe the cumulative research inventory. The [source map](../../src/crt_model/README.md) and [validation record](../../VALIDATION.md#offline-crt-publication) describe what this checkout includes. The ledger cannot tell you how much of the original program is complete or when it will be finished. A whole-program percentage would require an audited count of all original instructions and a complete inventory of recovered work.

| Inventory segment | Starts | Bytes | Flagged starts | Flagged bytes |
| --- | ---: | ---: | ---: | ---: |
| Historical public baseline | 2,428 | 6,823 | 9 | 26 |
| Other work before the named checkpoints | 1,531 | 4,113 | 3 | 12 |
| Checkpoints 1 to 39 | 19,069 | 51,992 | 107 | 198 |
| Checkpoints 40 to 50 | 2,971 | 8,220 | 0 | 0 |
| **Total** | **25,999** | **71,148** | **119** | **236** |

## Reading the tables

- [Checkpoints](checkpoints.csv) starts with two opening balances, followed by 50 checkpoints in order. The descriptor reader added 292 starts and 907 bytes. Sum the added columns or use the final cumulative row.
- [Groups](groups.csv) splits the inventory into 76 groups. Four groups each draw from two origins, so the file contains 80 rows. Each row contributes to just one checkpoint.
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
group breakdown. The reader tests check counts, return values, descriptor flags
and requested operations against the documented fixture rules. They use the
published results. They cannot rerun the private model or establish how the original
program behaves for other inputs.
