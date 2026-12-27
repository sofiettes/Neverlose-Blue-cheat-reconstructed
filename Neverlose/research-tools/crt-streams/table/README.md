# Descriptor table startup

Why does a process with 64 inherited files ask for 128 slots? The importer
passes the file count to a helper that takes a zero-based index. Slot 64
is the first entry on the second page.

The [C++ model](table.hpp) uses 128 pages of 64 records each. Run the
[tests](tests.cpp) with `ctest --test-dir build -C Release -R "^table_tests$" -V`
after [building the examples](../README.md#build-and-test).

## What happens at a page boundary

Startup reserves slot zero first. If that request fails, it returns false
before checking inherited files or standard handles. Otherwise, startup
finishes with the space available after the second request.

| Inherited count | Available pages | Final capacity | Error | Startup succeeds |
| ---: | ---: | ---: | ---: | :--- |
| 0 | 0 | 0 | 12 | No |
| 63 | 1 | 64 | 0 | Yes |
| 64 | 1 | 64 | 12 | Yes |
| 64 | 2 | 128 | 0 | Yes |
| 129 | 2 | 128 | 12 | Yes |
| 8,191 | 128 | 8,192 | 0 | Yes |
| 8,192 | 128 | 64 | 9 | Yes |
| 8,193 | 128 | 64 | 9 | Yes |

The last two rows request index 8,192 because the importer caps the count
there. The highest valid index is 8,191. The argument handler returns in
these tests, so the first page remains available for import.

An absent block skips the second request. A present block with no entries
still requests index zero. The lock counters distinguish the two paths.
A failed allocation leaves earlier pages in place. Retrying can succeed
while the error field still holds 12.

## Which handles survive

- An inherited entry needs the open bit. Handles −1 and −2 are skipped.
  A pipe skips the type query. Other handles, including zero, need a
  nonzero type reply.
- Slots 0, 1 and 2 retain accepted handles and gain the text bit. For an
  empty slot, the fallback rejects −1 and zero before asking for the file
  type. A zero type fails. Otherwise the low byte selects device (2),
  pipe (3) or ordinary file.
- A failed fallback leaves handle −2 and flags `0xc1`. It also writes −2
  to the corresponding stream descriptor when the stream objects exist.

## Shutdown and scope

Shutdown scans the entire directory, frees occupied pages and clears their
pointers. The published capacity stays unchanged. After shutdown the model
returns no records from `lookup` and guards against reuse. That guard is
part of the example.

I used scripted allocation budgets, handles and type replies. The model
starts with decoded entries, counts lock operations in one thread and
makes no system file calls. The [validation notes](../../../VALIDATION.md#offline-crt-publication)
describe how I checked it against the separately reconstructed routines.
