# Opening a simulated C stream

This C++20 example connects the byte and 16-bit stream wrappers to a slot selector and a mode parser. The test fixture passes each valid mode to the [descriptor model](../descriptor/README.md), which checks the request and cleans up after a scripted reply. All state belongs to the test process. The model performs no host file operations.

[Build all examples and run the tests](../README.md#build-and-test) from the parent directory.

## Follow a failed open

Start at [open_stream](open.hpp). An empty filename with a nonempty mode sets error 22 before taking any lock. A malformed but nonempty mode such as `r++` reaches the parser only after the wrapper reserves a slot. If none is available, the call reports error 24 first.

The [selector](../selector/selector.hpp) skips three reserved table entries and tests bit 13. A successful claim keeps the stream locked after table lock 8 is released. The [parser](../modes/modes.hpp) returns separate descriptor and stream flags. The six routines around the two parsers forward the path, flags, share mode, permissions and an extra argument to the descriptor service. Success updates the open counter and header. Failure clears the header and releases the reservation.

The [test fixture](tests.cpp) checks that the original sharing value reaches
the descriptor service. It supplies the lower operation's result. Even
`0x80000041` can receive a success reply here, although the separate
[sharing check](../../crt-progress/README.md) rejects that value.

A failed operation supplies descriptor 66 and sets error 19. Cleanup clears the low flag bit in the descriptor table and releases 66 before restoring the invalid value. The stream then discards its slot and unlocks it. The descriptor flag and the stream header belong to different tables.

[The test](tests.cpp) retries each failed descriptor request and each rejected mode with `r` against the same table. The new open succeeds while retaining the prior error value. The counter starts at its largest 32-bit value to exercise wraparound on success.

## Which encoding flags reach the descriptor?

The [encoding tests](tests.cpp) exercise twelve spellings in both widths.
For each width, seven valid modes try both success and failure. Five invalid
modes stop before the descriptor request. These 38 silent checks cover the
flags passed down, the stream header left behind and the release of the slot.

For example, `w+, ccs = uTf-8` passes `0x40302` to the descriptor service
and sets the update bit in the stream after success. The [parser](../modes/README.md#checking-an-encoding)
records the encoding bit for `r,ccs=UTF-8X` before rejecting the extra letter.
That path discards the slot and reports error 22 without using a descriptor.

## What if the flags change during selection?

Twelve cases simulate a competing reservation at lock acquisition, during the first comparison or during a retry. The losing caller releases the candidate while it still holds the table lock. It then opens the next stream or reports error 24 if the table is exhausted. The tests check that the competing reservation and descriptor survive both outcomes for both input widths.

Eight more cases change unrelated flags while leaving the slot available. The first change sets bit 6. The optional second change clears bit 5. A successful read open preserves the latest flags, giving `0x80002061` after one retry and `0x80002041` after two. If the descriptor request fails, the caller clears the slot, reports error 19 and leaves the open count unchanged. Both input widths follow the same rules.

## Reading the test output

The tests check the parsed flags and validity separately for 17 modes in
each width. They also try an initial byte of `0xff` and a 16-bit unit of
`0x0200`. With a slot available both produce error 22. With the table full,
both produce error 24 before parsing. These checks and the 20 selection checks
are silent.

Each line before a summary uses pipes to separate field values. It lists unit width, mode, original share input, table layout, descriptor failure request, retry marker, service sequence, error, counter, success, flags, descriptor and six buffer fields. The retry marker means the test issued another open request with `r` and share value 64. These rows retain the original input label.

| Service marker | Meaning |
| --- | --- |
| T / t | Enter / leave the table lock |
| L / U | Acquire / release a stream |
| A / I | Allocate / initialize a new slot |
| O | Request a descriptor |
| X | Notify the invalid-argument handler |

Layouts 0 through 4 cover reuse, allocation, allocation failure, occupied slots and a table with only reserved entries. Layouts 5 through 9 cover null and empty arguments.

The model covers ordinary returns with valid storage, a built-in ASCII comparison path and simulated lock operations. It omits locale-specific comparisons, exception unwinding and actual concurrent execution. The C++ objects represent logical fields. They do not specify a host ABI.
