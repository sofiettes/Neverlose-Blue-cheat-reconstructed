# Stream position in C++20

The same position can fit the wide result and fail the narrow query. This portable example follows both calls through a simulated C runtime with scripted reads and seeks. It has no dependency on a host stream, runtime image or external test data.

[Build all examples and run the tests](../README.md#build-and-test) from the parent directory.

## Try both return widths

The first call reports 97 because three bytes remain unread at position 100. The second device reply is 4,294,967,301. Forwarding preserves the full value. Narrowing returns all ones and marks error 22 in the supplied context. The thread still holds 7 until the next call creates and finishes its own context. The secondary slot remains 9. CTest runs this exact [example](example.cpp).

## Four related routines

The interface in [entries.hpp](entries.hpp) accepts a stream pointer and uses an explicit device and pair of thread error slots. A null pointer represents a missing stream. The latest observation records the caller's steps, the saved word and pending error at unlock, and the context at finish.

| Routine | Owns an error context | Lock behavior | Result |
| --- | --- | --- | --- |
| `tell_stream` | Yes. It publishes only a newly marked primary error. | Calls the locked path and finishes after release. | 32 bits |
| `tell_locked` | Borrows the supplied context. | Acquires a valid stream, runs the narrow adapter, saves the result and releases. | 32 bits |
| `release` | No. This helper is private. | Checks stream identity and releases once. | The caller retains its saved word. |
| `forward_position` | Borrows the supplied context. | Transfers directly to the wide worker. | 64 bits |

A null narrow call marks the argument error and skips the lock and worker. The owned path obtains the primary slot during validation and reuses it at finish. A null forward still reaches the worker, which performs its own validation. Every narrow return is a raw unsigned bit pattern. Only a positive value above 2,147,483,647 causes a new range error. A negative result retains its low 32 bits.

## What the tests compare

[The caller tests](tell32.cpp) replay [1,349 matched pairs](fixtures/pairs.inc) against the shared [fixtures](fixtures.hpp). There are 1,328 distinct inputs. Matching preserves duplicate occurrences. Each pair drives one wide forward, one owned narrow call and one borrowed narrow call. The expected service names preserve the observed order of the caller, locking and publication operations. Separate checks cover worker calls, seek arguments, bytes, remaining count and return bits.

| Prior wide result | Pairs | Owned narrow publication |
| --- | ---: | --- |
| In range | 314 | None |
| All ones with a clean context | 344 | None |
| Other negative result | 77 | None |
| Positive overflow | 485 | New range error |
| Prior error | 129 | 128 worker errors and one null stream |

In total, the 4,047 calls contain 2,696 lock and release pairs and 614 publications. Checking the context matters because the 344 clean all-ones results have the same bits as a failure. Another 24 six-call sequences reuse the same thread to check stale errors, pre-marked contexts, changing stream identity and return values across calls.

## Read the model

| File | What to look for |
| --- | --- |
| [position.hpp](position.hpp) | Validation, error-context ownership, lock release and the two words stored by a save. |
| [worker.hpp](worker.hpp) | The worker chooses among unbuffered arithmetic, prefix expansion, the read helper and the translated-text helper. The narrow adapter rejects positive signed overflow. |
| [buffered.hpp](buffered.hpp) | Aligned newline counting, signed division, the 512-byte default buffer rule and conversion between translated units and raw device bytes. |
| [device.hpp](device.hpp) | Seek origins and offsets, scripted replies, the consumed prefix and the unread suffix. |

## Why the restoration checks differ

A translated read seeks to the beginning of a buffered region, reads up to 4,096 bytes, then restores the previous position. A failed read returns immediately and skips that second seek. With a successful read, any negative 64-bit restoration reply fails.

The buffered-read helper can seek to the end and back. On this route it treats only the all-ones value as a restoration failure. Of 12 identical replies, five are rejected by the text route and one by the buffered route. See [guards.cpp](guards.cpp) and [restores.inc](fixtures/restores.inc).

## Other suites

- [joined.cpp](joined.cpp) uses [joined.inc](fixtures/joined.inc) for 3,324 worker, narrow adapter and helper examples. The 1,348 eligible saves also go through the full caller. Of these, 876 succeed and 472 fail. The finishing service publishes an error in 128 cases.
- The boundary tests cover 100 full-size translated reads, 80 buffer sizes and modes, 35 worker positions, 81 signed sums, every scan count from 1 to 4,096 and four invalid model inputs.
- [arithmetic.cpp](arithmetic.cpp) retains the earlier isolated worker replay and 626 device comparisons. A direct example can supply an offset of three while the worker computes two from its prefix. In 140 of the 626 examples, the direct and complete results differ. Both have separate expectations.
- [replay.cpp](replay.cpp) retains the 32 earlier wrapper examples, 2,579 extra position pairs and 60 invalid-argument or error combinations. These suites reuse inputs, so their counts overlap.

## Bounds

The model covers ordinary returns. Wide prefixes contain complete 16-bit units. The supplied table models selected multibyte sequences. A final lead can advance the displacement past the supplied bytes without reading beyond them. The guards in the portable model diagnose invalid inputs. They make no claim about native behavior on invalid buffers. Locks, device operations and error publication are simulated. No additional instruction coverage is claimed.
