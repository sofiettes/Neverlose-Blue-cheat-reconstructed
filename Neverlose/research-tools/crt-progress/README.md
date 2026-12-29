# C runtime research progress

At checkpoint 87 on 27 December 2026, I counted **33,008 distinct
instruction starts in 89,807 nonoverlapping bytes** across selected
C runtime routines. I included the 2,428 starts in the
[historical public baseline](../RECONSTRUCTION_PROGRESS.md) once.

These figures describe the cumulative research inventory. The
[source map](../../src/crt_model/README.md) and
[validation record](../../VALIDATION.md#offline-crt-publication)
describe what this checkout includes. A whole-program percentage
would require an audited count of all original instructions and a
complete inventory of recovered work.

| Inventory segment | Starts | Bytes | Flagged starts | Flagged bytes |
| --- | ---: | ---: | ---: | ---: |
| Historical public baseline | 2,428 | 6,823 | 9 | 26 |
| Other work before the named checkpoints | 1,531 | 4,113 | 3 | 12 |
| Checkpoints 1 to 39 | 19,069 | 51,992 | 107 | 198 |
| Checkpoints 40 to 50 | 2,971 | 8,220 | 0 | 0 |
| Checkpoints 51 to 63 | 2,812 | 7,438 | 3 | 6 |
| Checkpoint 64 | 151 | 427 | 0 | 0 |
| Checkpoint 65 | 139 | 355 | 3 | 7 |
| Checkpoint 66 | 144 | 348 | 0 | 0 |
| Checkpoint 67 | 567 | 1,449 | 0 | 0 |
| Checkpoints 68 to 75 | 1,073 | 2,982 | 0 | 0 |
| Checkpoints 76 and 77 | 235 | 650 | 0 | 0 |
| Checkpoint 78 | 452 | 1,198 | 3 | 14 |
| Checkpoint 79 | 195 | 507 | 0 | 0 |
| Checkpoint 80 | 87 | 263 | 0 | 0 |
| Checkpoint 81 | 97 | 286 | 0 | 0 |
| Checkpoint 82 | 138 | 443 | 9 | 26 |
| Checkpoint 83 | 228 | 617 | 0 | 0 |
| Checkpoint 84 | 112 | 239 | 0 | 0 |
| Checkpoint 85 | 50 | 129 | 0 | 0 |
| Checkpoint 86 | 330 | 780 | 0 | 0 |
| Checkpoint 87 | 199 | 548 | 0 | 0 |
| **Total** | **33,008** | **89,807** | **137** | **289** |

## Single-precision exponential and scaling

The 3,456 offline traces at checkpoint 87 covered 814 distinct
instruction starts across the caller and its helpers. I counted
only the 199 new starts in the caller. The other 615 already
belonged to earlier groups. The 137 starts flagged for evidence
from changed inputs still cover 289 bytes.

I compared the saved reports from two Debug builds and one Release
build. All three reports were byte-for-byte identical. Each covered
the 3,456 traces and a separate numerical comparison of 185,304
inputs across 23 fields. The fixtures used masked exceptions and
rounding to nearest with ties to even.

This update publishes the inventory totals. The checkpoint 87
model and its original inputs remain outside this checkout.

## Floating-point status and error reporting

At checkpoint 86 I traced how eight routines combine a request with the
existing floating-point status. The runtime keeps the x87 and SSE flags
separate. A request for overflow or underflow also sets the inexact flag.

**The error code depends on which exceptions were requested together.**
An invalid operation takes priority and writes 33 to the error slot.
Otherwise, division by zero, overflow or underflow writes 34. A request
for a denormal operand alone leaves the slot unchanged. On the paths
that write an error, the reporter returns the address of the slot.

| Operation | Starts | Bytes | Direct cases per build |
| --- | ---: | ---: | ---: |
| Report an exception request | 14 | 33 | 2,312 |
| Read masked flags | 24 | 49 | 2,304 |
| Merge requested and saved flags | 46 | 120 | 2,304 |
| Expand a mask into three fields | 12 | 26 | 2,304 |
| Apply the mask and check active flags | 45 | 98 | 10,816 |
| Pack x87 and SSE status | 71 | 170 | 2,304 |
| Restore the saved fields | 103 | 252 | 2,304 |
| Read selected low bits | 15 | 32 | 2,304 |
| **Total** | **330** | **780** | **26,952** |

Both error paths call the same [error slot getter](../../src/runtime_math_error_slot_native.cpp).
Its seven instructions already count toward the public baseline. The
[validation notes](../../VALIDATION.md#floating-point-status-at-checkpoint-86)
describe the offline traces and the limits of the hardware comparisons.

## Scaling, classification and conversion

At checkpoint 83 I traced how the runtime scales a single-precision value
by a power of two. For the smallest positive subnormal, dividing by two
rounds to zero. Starting from three times that value instead gives twice
the minimum subnormal. Both results follow the rule for ties to even.

At checkpoint 84 I checked six entries that classify a single or double,
forward an argument or read the sign. The classifier groups both signs
of zero together. It returns separate codes for subnormal numbers,
normal numbers, infinity and NaN. The sign routine distinguishes
positive zero from negative zero.

At checkpoint 85 I followed two entries that convert an extended-precision
value to a signed 32-bit integer. The return value alone can be ambiguous.
Both a valid conversion of −2,147,483,648 and an invalid conversion produce
the same bits. The floating-point invalid flag distinguishes them when
the flag starts clear.

These ten entries add 390 locations in 985 bytes. All 50 conversion
locations appeared with canonical inputs. I left out 11 bytes of padding
between the two entries. The [validation notes](../../VALIDATION.md#floating-point-checks-at-checkpoints-83-through-85)
cover the separate checks for unsupported inputs and unreadable bytes.

## Rounding down to an integer

At checkpoint 82 I traced how `floor` chooses between SSE2 and x87 for a
double-precision input. For example, truncating −1.25 gives −1. The SSE2
path subtracts one to get −2. The x87 path temporarily changes the rounding
mode and restores the caller's control word.

| Routine | Starts | Bytes | Flagged starts | Flagged bytes |
| --- | ---: | ---: | ---: | ---: |
| Dispatcher | 15 | 64 | 0 | 0 |
| SSE2 | 44 | 189 | 0 | 0 |
| x87 | 79 | 190 | 9 | 26 |

Ordinary inputs reached 129 locations in 417 bytes. To reach the remaining
nine I changed a temporary value in two tests so the classifier would see a
signaling NaN. Those nine locations are included once in the x87 row. The
four helpers already in the inventory keep their original entries.

The [validation notes](../../VALIDATION.md#binary64-floor-at-checkpoint-82)
explain why 42 of the 105,230 cases stopped at a pending exception.

## Attaching a descriptor and reading a byte

I tested each request through the wrapper and directly through the
routine it calls. Both routes agreed on the results and stream updates.
The [validation notes](../../VALIDATION.md#descriptor-conversion-and-byte-reads-at-checkpoints-80-and-81)
describe the independent checks and the remaining uncertainty about locks.

| Checkpoint | Responsibility | Routines | Requests | Cases | Starts | Bytes |
| ---: | --- | ---: | ---: | ---: | ---: | ---: |
| 80 | Attach a file descriptor to a stream | 3 | 1,404 | 2,808 | 87 | 263 |
| 81 | Read a byte under the stream lock | 3 | 1,481 | 2,962 | 97 | 286 |

**The order of the checks matters.** A missing mode pointer triggers
error 22 before the conversion routine examines the descriptor.
An empty string reaches the parser only after the descriptor passes
validation. If the table is full or allocation fails, the routine reports
error 24.

**A cached byte of 255 stays 255.** I checked every byte value and
confirmed that the reader returns a separate 32-bit error value of
0xFFFFFFFF. The decremented count determines whether the reader takes
the next cached byte or asks for a refill. The [earlier single-byte
sample](#reading-a-single-byte) exercises a different set of inputs.

## Closing streams and replacing buffers

I traced 23 routines across two checkpoints. The [validation notes](../../VALIDATION.md#stream-shutdown-and-buffer-checks-at-checkpoints-78-and-79)
describe how I checked the results and which cases share inputs.

| Checkpoint | Responsibility | Routines | Cases | Starts | Bytes |
| ---: | --- | ---: | ---: | ---: | ---: |
| 78 | Close descriptors and streams and sweep stream tables | 17 | 961 | 452 | 1,198 |
| 79 | Validate and install stream buffers | 6 | 1,806 | 195 | 507 |

**The close routine checks the descriptor twice.** I simulated the open
bit clearing between the first check and the check under the lock.
The routine set error 9, skipped the underlying close, released the
lock and returned −1. Only these cases reached the three flagged instructions in
checkpoint 78.

**A failed flush can leave a new buffer installed.** The worker attempts
the flush, releases the old buffer if it owns it and then tries to install
the replacement. Of the 114 simulated flush failures in the inner tests,
94 still installed a new buffer. Allocation failed in the other 20.
The outer function preserves the worker's return value while publishing
pending errors, so I check the return value, error fields and installed
buffer pointer separately.

## How checkpoints 76 and 77 manage the descriptor table

I traced how the runtime grows the table, imports inherited files and
prepares standard input, output and error. The seven routines added 306
cases to the instruction-level tests. Ordinary inputs reached every new
instruction in the inventory. The [standalone example](../crt-streams/table/README.md)
reproduces the page boundaries and standard handle rules with scripted replies.

| Checkpoint | Responsibility | Routines | Cases | Starts | Bytes |
| ---: | --- | ---: | ---: | ---: | ---: |
| 76 | Grow the table and release its lock | 2 | 48 | 51 | 155 |
| 77 | Initialize the table, import handles and release pages at shutdown | 5 | 258 | 184 | 495 |

**A count can request an extra page.** Each page holds 64 records. The
importer passes the inherited count to a helper that expects a zero-based
index. A count of 64 therefore requests the second page. With space for
128 pages, a count of 8,191 can bring capacity to 8,192. An index of 8,192
triggers error 9 before growth. When the simulated error handler returned,
the importer could still examine the first 64 slots.

**Startup can succeed with a partial table.** Failure on the first page
stopped initialization. Once that page was available, startup succeeded
even in six cases where a later allocation failed and two where the index
was invalid. The importer used the capacity available after each request.
At shutdown the runtime cleared each occupied page pointer and left the
published capacity unchanged.

## How checkpoints 68 through 75 open files

I followed the request from the [stream wrapper](../crt-streams/opening/README.md)
through path conversion, descriptor reservation and cleanup. The 20 routines
below added 11,680 returning cases to the separate instruction-level tests.
The portable examples cover selected steps with simulated services.

| Checkpoint | Responsibility | Routines | Starts | Bytes |
| ---: | --- | ---: | ---: | ---: |
| 68 | Validate arguments and release acquired descriptors | 4 | 146 | 426 |
| 69 | Translate sharing, access and file creation options | 2 | 165 | 456 |
| 70 | Publish, detach or discard a file handle | 4 | 193 | 499 |
| 71 | Reserve a descriptor and initialize a page of records | 4 | 167 | 448 |
| 72 | Open a wide path and forward the request | 2 | 288 | 847 |
| 73 | Convert a narrow path and release the temporary buffer | 1 | 42 | 110 |
| 74 | Initialize locks and read the application type | 2 | 28 | 81 |
| 75 | Compare the three bytes of the `ccs` tag | 1 | 44 | 115 |

**Cleanup order matters.** A failed request can still own a descriptor.
The [caller](../crt-streams/descriptor/descriptor.hpp) keeps its number
until release, then resets the output. The temporary path has its own
ownership flag. In 48 trials a failed buffer release set the thread error
to 87. The caller still returned its earlier result, success in 40 cases
and error 22 in eight.

**A mask rules out six instructions.** In checkpoint 69 the
creation helper applies a mask before choosing a branch. All eight possible
masked values skip the same six instructions. I excluded those 21 bytes
from the inventory.

**The parser only needs equality.** The [encoding checks](../crt-streams/modes/README.md#checking-an-encoding)
cover the exact tag and three names in two character widths. Across 2,328
calls, 939 wide comparisons produced a difference greater than one in
magnitude. Returning only the sign had hidden that distinction in the old
fixture. With all eight comparison sites connected, the 3,196
parser cases and 320 modifier cases kept their earlier results.

In a separate experiment, 36 opening requests each used twelve encoding
spellings. Of 432 calls, 168 succeeded, 84 reached a simulated descriptor
failure and 180 stopped at the parser. The extra comparisons and openings
add no locations to the ledger.

## How checkpoints 66 and 67 handle file modes

I connected six [opening adapters](../crt-streams/opening/README.md), two
[mode parsers](../crt-streams/modes/README.md) and eight modifier helpers.
These 16 routines added 711 instruction locations in 1,797 bytes. By
checkpoint 67 the inventory covered 28 of the 32 opening candidates.
Checkpoint 68 added the four remaining
[descriptor routines](../crt-streams/descriptor/README.md).

Of the 288 opening requests, 168 stopped before parsing. The other 120
split evenly between the byte and wide parsers. The parsers rejected 24
requests, each of which invoked the invalid-argument handler once. The
scripted descriptor service returned success 72 times and failure 24 times.
The caller's return value and error code matched checkpoint 66 in all 288 cases.

The descriptor responses limit what the test proves. In a separate check
of the next layer, 16 requests supplied `0x80000041` for sharing. That layer
rejected all 16 before descriptor reservation. The scripted replies had
allowed 12 of them to succeed. I left the descriptor layer outside this
checkpoint so the comparison isolates the parser change.

| Instruction-level tests | Cases | Distinct starts | Local transitions |
| --- | ---: | ---: | ---: |
| Opening adapters in checkpoint 66 | 288 | 144 | 142 |
| Parsers reached through the adapters | 120 | 226 | 232 |
| Direct parser inputs | 3,196 | 567 | 628 |
| Direct modifier inputs | 320 | 130 | 123 |
| Direct tests combined, counting each instruction once | 3,516 | 567 | 629 |

The opening and direct tests overlap. I replaced the same 288 opening cases at each checkpoint
and added 3,516 direct tests. Four of the modifier tests exercised a branch
the parser never takes. If the update bit is already set and the helper has
yet to see `+`, it marks the character as used before rejecting it. Clearing
the bit alone cannot make a second attempt succeed.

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

At this checkpoint the 288 opening requests replaced the earlier set.
Only the seven selector trials increased the case count.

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

- [Checkpoints](checkpoints.csv) starts with two opening balances, followed by 87 checkpoints in order. Sum the added columns or use the final cumulative row.
- [Groups](groups.csv) splits the inventory into 113 groups. Four groups each draw from two origins, so the file contains 117 data rows. Each row contributes to just one checkpoint.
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
