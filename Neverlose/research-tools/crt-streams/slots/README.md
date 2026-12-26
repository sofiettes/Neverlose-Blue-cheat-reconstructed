# Stream slots in C++20

This small offline model covers slot initialization, discard and ordinary wide opens. All addresses are virtual 32-bit tokens. A scripted selector supplies a slot, and a scripted opener supplies its result. There are no system file calls or real locks.

[Build all examples and run the tests](../README.md#build-and-test) from the parent directory.

The event list spans the lifetime of a simulated runtime. The optional fields retain the latest open request, header before opening and discarded flags. An argument error adds no open or discard event, so these observations can belong to a prior call.

## What happens to a stream

[The model](slots.hpp) represents the first eight words of a stream explicitly. A helper records each write with its byte offset. The adjacent lock and other bytes remain opaque.

| Action | Return | Changes |
| --- | --- | --- |
| Allocate | Address of the output cell, even when empty | Clears that cell, takes table lock 8, stores the selection and initializes a nonempty slot. Releases table lock 8 before returning. |
| Discard | The observed low register holds the slot address plus 12 | Resets the header, then exchanges the flags at offset 12 with zero. The previous flags remain observable. This routine takes no separate lock. |
| Wide open | Supplied opener result, or zero on rejection | Discards only after a failed open. Unlocks the acquired stream on both success and failure, even if the opener returns a different stream. |

Initialization writes zero at offsets 8, 28, 0 and 4, then all ones at 16. The values at 12, 20 and 24 survive. Discard resets offsets 0, 4 and 8, puts all ones at 16, clears 20, 24 and 28, then exchanges the value at 12. The exchange is one simulated event. No concurrent access is modeled.

The wide path checks the first 16-bit unit of the mode before the path. A missing pointer or an empty mode sets error 22 and signals an invalid argument. An empty path with a valid mode sets 22 alone. An exhausted table sets 24. A successful selection is assumed to arrive with its stream lock held. Slot search, allocation policy, physical opening, recovery and concurrent access remain outside the model.

## Test evidence

[Tests](tests.cpp) compare the order from [saved stores and wide inputs](fixtures/cases.inc) with the model's events. Independent final-state checks cover the output cell, both guards, all eight header fields, the untouched tail and both error slots.

- 512 allocations include 128 empty selections and 384 successful selections followed by discard.
- 96 independent discard pairs start with arbitrary header data. A second discard returns old flags of zero.
- 48 wide examples run with four header seeds and two opener behaviors each. The 384 calls cover missing arguments, empty strings, table exhaustion, failed opens and equal or distinct successful returns.

These are ordinary-return source tests. Register values after discard describe the observed instruction sequence. The interface does not infer a declared return type from those values.
