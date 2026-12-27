# C runtime streams

These C++20 examples follow three parts of file handling. The descriptor table
model prepares standard handles at startup. The opening model reserves a slot,
parses a mode and checks the descriptor request. The position model calculates
an offset for a separate simulated stream. Each example uses scripted replies
and runs without the original binary or system locks.

## Build and test

Use CMake 3.20 or newer. From the directory containing this guide, run

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
~~~

For the same strict warning checks as CI, add `-DSTREAMS_WARNINGS_AS_ERRORS=ON` to the configure command.

The 14 tests use data from this directory. The large input tables are under `position/fixtures/` and `slots/fixtures/`. To see the position example and its output, run `ctest --test-dir build -C Release -R "^example$" -V`.

## Start here

| Question | Entry point |
| --- | --- |
| Why do 64 inherited files request 128 slots? | [Descriptor table startup](table/README.md) and [boundary tests](table/tests.cpp) |
| Why does a position change after a buffered read? | [Example](position/example.cpp) and [position guide](position/README.md) |
| What does the narrow caller do with an out-of-range value? | [Caller implementation](position/entries.hpp) and [paired inputs](position/tell32.cpp) |
| What happens between checking the arguments and requesting a descriptor? | [Open sequence](opening/open.hpp) and [test cases](opening/README.md) |
| When does a failed open release its descriptor? | [Cleanup sequence](descriptor/README.md) and [implementation](descriptor/descriptor.hpp) |
| Can a failed open leave the next stream unusable? | [Slot initialization and discard](slots/README.md) |
| What if another caller claims a slot first? | [Selection and retry](selector/README.md) |
| Which combinations of mode letters are accepted? | [Parser and command line examples](modes/README.md) |
| Why does a rejected mode retain its encoding flag? | [Encoding rules](modes/README.md#checking-an-encoding) and [boundary tests](modes/encoding_tests.cpp) |

## Two results worth checking

**A return value of −1 has more than one meaning.** Subtracting a single unread byte from position zero can yield −1 with the error state untouched. A positive offset just over 2,147,483,647 also yields −1 after narrowing and marks error 22.

The [device experiment](position/end-query.csv) holds the read buffer constant and varies the position and the reply to a seek to the end of the stream. When that request fails but a restore succeeds, the helper can still calculate an offset. In the two rows below, the device reports system error 5. The 32-bit caller with its own context publishes both error fields.

| Computed offset | Returned value | Runtime error | System error |
| ---: | ---: | ---: | ---: |
| 2,147,483,647 | 2,147,483,647 | 13 | 5 |
| 2,147,483,648 | −1 | 22 | 5 |

The consumed prefix contains a newline, so two bytes in memory represent three on the device. When the end query returns the current position, the unread portion accounts for three bytes. When the query fails and the restore succeeds, the assumed buffer capacity is 512. The offset becomes the original position plus 3 minus 512.

Blank columns in the CSV mean the error field was unchanged. I recorded the CSV with a separate instruction-level model. The portable example tests the narrowing rule and the primary error. It leaves the system error untouched and cannot reproduce the device error mapping in this table.

**An invalid mode may reach the parser only after allocation.** In the opening tests, an empty mode triggers the invalid-argument handler immediately. A nonempty malformed mode such as `r++` first needs a free slot. Table exhaustion returns error 24 before parsing. After a successful allocation, the same malformed mode returns error 22 and releases the slot.

## Scope

The [research inventory](../crt-progress/README.md) covers the position callers
through checkpoint 63. Checkpoints 64 through 67 add eight opening routines,
four slot routines, six adapters and ten mode routines. Checkpoints 68
through 75 add 20 routines, including the four descriptor routines.
Checkpoints 76 and 77 add seven routines for table growth, startup and shutdown.
The examples here use a scripted lower file operation. The inventory also
covers the separate work on option translation, handles and path conversion.

The models assume valid storage and a returning argument handler. Tests use the default ASCII comparison path and deterministic changes to flags. They do not measure actual thread scheduling, exception unwinding or host file behavior. The repository includes the example code and its fixtures.
