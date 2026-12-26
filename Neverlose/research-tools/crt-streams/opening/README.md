# Opening a simulated C stream

This C++20 example connects the byte and 16-bit stream wrappers to a slot selector and a mode parser. The test fixture passes each valid mode to the [descriptor model](../descriptor/README.md), which checks the request and cleans up after a scripted reply. All state belongs to the test process. The model performs no host file operations.

[Build all examples and run the tests](../README.md#build-and-test) from the parent directory.

## Follow a failed open

Start at [open_stream](open.hpp). An empty filename with a nonempty mode sets error 22 before taking any lock. A malformed but nonempty mode such as `r++` reaches the parser only after the wrapper reserves a slot. If none is available, the call reports error 24 first.

The [selector](../selector/selector.hpp) skips three reserved table entries and tests bit 13. A successful claim keeps the stream locked after table lock 8 is released. The [parser](../modes/modes.hpp) returns separate descriptor and stream flags. The six routines around the two parsers forward the path, flags, share mode, permissions and an extra argument to the descriptor service. Success updates the open counter and header. Failure clears the header and releases the reservation.

In the [test fixture](tests.cpp), a failed operation supplies descriptor 66 and sets error 19. Cleanup clears the low flag bit in the descriptor table and releases 66 before restoring the invalid value. The stream then discards its slot and unlocks it. The descriptor flag and the stream header belong to different tables.

[The test](tests.cpp) retries each failed descriptor request and each rejected mode with `r` against the same table. The new open succeeds while retaining the prior error value. The counter starts at its largest 32-bit value to exercise wraparound on success.

## What if another caller claims the same stream?

Eight additional cases simulate a claim while acquiring the lock or during a retry. The losing caller must release the candidate while it still holds the table lock. It then either opens the next stream or reports error 24 if the table is exhausted. Both input widths follow the same rules. The tests preserve the competing reservation and an unrelated flag changed on retry.

## Reading the test output

The eight contention checks are silent. Each line before a summary uses pipes to separate field values. It lists unit width, mode, original share input, table layout, descriptor failure request, retry marker, service sequence, error, counter, success, flags, descriptor and six buffer fields. Retry rows retain the original input label and use `r` and share value 64.

| Service marker | Meaning |
| --- | --- |
| T / t | Enter / leave the table lock |
| L / U | Acquire / release a stream |
| A / I | Allocate / initialize a new slot |
| O | Request a descriptor |
| X | Notify the invalid-argument handler |

Layouts 0 through 4 cover reuse, allocation, allocation failure, occupied slots and a table with only reserved entries. Layouts 5 through 9 cover null and empty arguments.

The model covers ordinary returns with valid storage, a built-in ASCII comparison path and simulated lock operations. It omits locale-specific comparisons, exception unwinding and actual concurrent execution. The C++ objects represent logical fields. They do not specify a host ABI.
