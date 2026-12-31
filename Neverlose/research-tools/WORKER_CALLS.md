# Four calls from the point worker

The [baseline worker](../src/point_worker.cpp) now sets up four calls and
uses the results from three existing helpers. The [raw worker](POINT_WORKER.md)
keeps the original callbacks. Both paths operate on a single candidate.

The [leaf](worker-selection/worker-leaves.json) and
[filter](worker-selection/worker-filters.json) records list the addresses
and hashes of the reviewed ranges in the
[October 22 reference](../recovered/PROVENANCE.json). Each CALL occupies
five bytes. The continuation is the return address that the caller writes
on the stack. Addresses and field offsets are hexadecimal.

| Path | CALL | Helper | Continuation | What the worker uses |
| --- | --- | --- | --- | --- |
| Reference probe | `414A6466` | `41B7FCA0` | `414A646B` | Filter at frame `+1F8` |
| Movement condition | `414A72EE` | `414F2240` | `414A72F3` | Low byte AL |
| Movement reference | `414A768A` | `41B7FCA0` | `414A768F` | Filter at frame `+1F8` |
| Actor member | `414A8061` | `41B70930` | `414A8066` | Full EAX pointer |

## What the caller supplies

The [effects interface](../include/fc/point_worker.hpp) requests ABI state
only on a branch that reaches the call. Each request includes the current
worker frame, its stack address, the original candidate and the candidate
identified by frame `+C`. That last address must resolve when the context is
built, even for the condition helper with no explicit arguments.

The provider must share the live frame, candidate and stack bytes with
the worker. An earlier preparation can leave different arguments or
registers. The default methods throw `UnsupportedPointWorkerPath` if
the requested provider is missing. Consumers of the extended C++ virtual
interface need a rebuild.

## Two different tests of EAX

`leaf_inputs` supplies the current aligned ESP and the data needed by the
[condition and member getter](../src/candidate_worker_leaves_native.cpp).
For the condition, only AL affects the branch. Unknown upper bits are
valid, and a nonzero EAX with a zero low byte still means false.

For the getter, the worker puts the captured actor in ECX. The helper
loads the 32-bit pointer at `ECX+9960`. A pointer with a zero low byte can
still be valid. If the pointer is nonzero, the worker checks the byte
at offset `+109`. The Boolean goes into **worker frame `+84`**. The
candidate record has a separate field at that offset.

Let `S` be the aligned worker ESP. Each helper reads the current return
word at `S−4` on return. One test places the getter's operand at this
same address. The getter sees `414A8066` because the CALL has already
written it. If an operand read fails after the CALL, the stack pointer
remains at `S−4`. A failed CALL write stops before the helper runs.

## A filter shared with the next probe

`filter_inputs` supplies ESP and ESI, both equal to `S` on these paths.
The reference probe computes `EBX = ESI + 0x1F8` and copies EBX into
ECX. The movement path computes ECX directly and leaves EBX untouched.

| Stack location | Write in execution order |
| --- | --- |
| `S−0x04` | Push zero |
| `S−0x08` | Push mode 8 |
| `S−0x0C` | Push the captured actor |
| `S−0x10` | CALL writes the continuation |
| `S−0x14` | Constructor saves ESI |

The [filter constructor](../src/candidate_filter_native.cpp) reads the three
argument words before its first output store. It writes the table address
`4206D2C4`, actor, mode and zero directly into `S+0x1F8` through `S+0x207`.
The next probe or trace sees these 16 bytes. The constructor pops ESI
and returns with `RET 12`, restoring ESP to `S` on normal return.

The earlier [history call](POINT_WORKER.md#history-call-frames-and-current-stack-bytes)
exposes only the top eight bytes below `S`. Those bytes must share
storage with the filter's full 20-byte stack window. The
[builder](../tests/candidate_builder_tests.cpp) and
[dispatcher](../tests/candidate_dispatch_tests.cpp) fixtures now supply
this storage and check the constructor arguments at its first output write.

## Offline checks

The [worker tests](../tests/point_worker_tests.cpp) start at the parent
entry. The [build guide](../BUILDING.md#worker-and-selection-tests) shows
how to run each suite.

| CTest | Cases | Checks in the original run |
| --- | ---: | ---: |
| [`research.point_worker_leaf_join`](../tests/point_worker_leaf_join.cpp) | 24 | 556 |
| [`research.point_worker_filter_join`](../tests/point_worker_filter_join.cpp) | 49 | 1,176 |

The first suite covers five condition returns, fresh actor reads, member
pointer and byte combinations, the return-word alias and failure boundaries.
The second covers both filter calls in one invocation, changed argument words,
short reads, incorrect registers and the bytes visible to downstream code.
It tests partial writes at nine stages and failed reads at five stages for
each site. Both suites exercise skipped calls, missing providers, changed
return words and the raw entry.

The earlier standalone tests for the two leaf helpers (1,708 checks) and
constructor (445 checks) remain separate. These fixtures use synthetic
state. The recorded static ranges identify the calls and their immediate
consumers. The checks leave native input acquisition, exception unwinding,
the complete worker and live gameplay unverified.

## Shifted capsule result

The supplied Win32 runs passed both focused suites in Debug and Release.
The regular `research.point_worker` test failed after 53,525 checks on the
starting source and again with the new calls. The run that included
the leaf suite passed six of seven tests. The run with both worker suites
passed eight of nine. CTest returned 8 for both selections.

The preceding comparison with the expected addition order passed. The
separate check that the shifted capsule distinguishes two orders expected
binary32 results `41770604` and `41770606`. Both orders produced `41770606`
in that run. The recorded X coordinates for center 0, edge 2 and edge 5
were `41700000`, `4178674C` and `417CAAC2`.

I retained the assertion. During integration the regular worker test
passed in both Win32 configurations with Visual Studio 2022. The
[earlier GitHub runs](../VALIDATION.md#github-checks-at-9565aab) also
show mixed results. The generator uses reciprocal and reciprocal
square-root estimates. The cause of the variation remains unconfirmed.
