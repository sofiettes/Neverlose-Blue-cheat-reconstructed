# C runtime research progress

The 24 December 2026 snapshot covers **23,028 distinct instruction starts and 62,928 nonoverlapping bytes** in selected C runtime routines. The [historical public baseline](../RECONSTRUCTION_PROGRESS.md) of 2,428 starts is already included once.

These figures describe the cumulative research inventory. The [source map](../../src/crt_model/README.md) and [validation record](../../VALIDATION.md#offline-crt-publication) describe what this checkout includes. The ledger cannot tell you how much of the original program is complete or when it will be finished. A whole-program percentage would require an audited count of all original instructions and a complete inventory of recovered work.

| Inventory segment | Starts | Bytes | Flagged starts | Flagged bytes |
| --- | ---: | ---: | ---: | ---: |
| Historical public baseline | 2,428 | 6,823 | 9 | 26 |
| Other work before the named checkpoints | 1,531 | 4,113 | 3 | 12 |
| 39 named checkpoints | 19,069 | 51,992 | 107 | 198 |
| **Total** | **23,028** | **62,928** | **119** | **236** |

## Reading the tables

- [Checkpoints](checkpoints.csv) starts with two opening balances, followed by 39 checkpoints in order. The latest one, stream buffer exhaustion, added 265 starts and 651 bytes. Sum the added columns or use the final cumulative row.
- [Groups](groups.csv) splits the inventory into 65 groups. Four groups each draw from two origins, so the file contains 69 rows. Each row contributes to just one checkpoint.
- [Origins](origins.csv) separates the public baseline, earlier extensions, integrated drafts, imported work and new reconstruction. These are five ways a start entered the ledger. All three tables describe the same inventory.

A start counts once regardless of how often a test reaches it. Bytes are instruction lengths. The `changed_only` columns preserve the inventory flag for evidence tied to changing inputs. These counts are subsets of the totals. A flag alone cannot establish execution under ordinary inputs. The baseline includes nine locations absent from its historical test traces.

## Checking the snapshot

From the repository root, run the [validator](../../tools/check_crt_progress.py) and [tests](../../tools/tests/test_crt_progress.py) with Python.

```text
python -B Neverlose/tools/check_crt_progress.py
python -B -m unittest discover -s Neverlose/tools/tests -p test_crt_progress.py
```

The validator reconciles the three tables and checks a fingerprint of the public group breakdown. The aggregate files omit instruction addresses and original bytes, so they cannot independently establish coverage of the underlying program.
