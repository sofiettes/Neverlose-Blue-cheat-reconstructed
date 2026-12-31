# Candidate builder

`fc_candidate_builder` implements the enclosing builder at `0x41493C80` for
the supplied October 22 package after successful wrapper setup. It connects
the recovered storage, eligibility, collection, constructor, population and
dispatcher implementations through their actual baseline routes.

The static raw proof covers 651 ordinary instructions. A separate effective
view contains 684 resident or symbolic nodes, with 19 raw instructions affected
by startup writes. The source retains checksum reads and the surviving
`79A719` local store, then follows the wrapper's forced continuation. The
CPUID guard remains and consumes the actual fixed emulator outputs. Entity-list
operand `0x414940A3` requires the resolved runtime token. See
[wrapper baseline scope](WRAPPER_BASELINE.md).

## Construction, dispatch and compaction

The seven live DWORD arguments supply two scalars, reference XYZ, candidate
and pointer descriptors, the output byte pointer and raw mode. Enumeration,
metadata checks, optional actor queries and record-update decisions stay in
source. The actual constructor argument cells and working frame remain live
across nested calls and aliases.

The working frame contains a real typed dispatch descriptor. Cursor accesses
use its actual aligned unsigned object through `atomic_ref`. Both main and
scheduled claims reach the real baseline worker, with required operand inputs
and real joins before compaction.

Compaction retains native admission order, output-byte accumulation, fresh
entry/object/status reads, real moves/destruction and end publication. The
return preserves the final end-token high 24 bits and the observed AL result.
Earlier stores, claimed work and allocations remain visible if a dependency
fails. The model leaves exception cleanup to the caller.

## From construction to selection

I use [`build_and_select_candidates_ordinary`](../src/candidate_selection_corridor.cpp)
to test what the caller does between the builder and the
[final selector](TARGET_SELECTION.md#checking-the-returned-token). Both
paths use the existing algorithms and share the same live candidate records.

The [static review](worker-selection/builder-selection.json) covers two
ranges in the [October 22 image](../recovered/PROVENANCE.json). Each spans
33 instructions in 147 bytes. The ranges end immediately before
the active continuation. Addresses and frame offsets are hexadecimal.

| Range start | Builder call | Selector call | Result slot | Builder rejected | Null or inactive | Active |
| --- | --- | --- | --- | --- | --- | --- |
| `4147B9DB` | `4147BA0C` | `4147BA45` | `+D0` | `4147C9FD` | `4147E4D7` | `4147BA6E` |
| `4147FFCB` | `4147FFFC` | `41480035` | `+E0` | `41480FC1` | `41483C2A` | `4148005E` |

1. The caller clears the marker at `+8F` and writes the seven arguments in
   push order. It starts with mode zero, then passes addresses for the marker,
   pointer descriptor (`+19C`), candidate descriptor (`+190`) and reference
   position (`+110`). It reads each scalar at `+104` and `+100` immediately
   before writing its argument. Earlier writes can affect these reads.
2. After compaction, a nonzero marker makes the caller read the owner at
   `+11C` and copy the DWORD at `+15C` to `owner+30`. This happens even when
   all candidates were removed. The caller then checks AL. Zero skips the
   selector even if the upper bits of EAX are nonzero.
3. On success the caller copies the timestamp from `424F4B7C` to `42505850`.
   The selector argument overwrites the builder's seventh DWORD, 24 bytes
   from the argument base. The caller then binds the eight bytes at `+190`.
   Changes to the descriptor contents remain visible. Replacing the address
   in an earlier builder argument cannot redirect this lookup.
4. The caller stores the selector result in the path's result slot, reloads
   it and checks the token and its active byte. The
   [result type](../include/fc/candidate_selection_corridor.hpp) records the
   next instruction for each outcome. Later firing decisions remain outside
   these two paths.

## Validation and remaining work

The [caller tests](../tests/candidate_builder_tests.cpp) run separately as
`research.candidate_selection_corridor`. I verified **35 cases and 1,934
checks** in each Win32 configuration, Debug and Release. The cases cover
empty and compacted ranges, overlapping arguments, changes made by helpers,
retained `+C8` and `+C9` flags, result reloads and writes visible after a
failure. One case follows enumeration through population, dispatch, the
[worker](POINT_WORKER.md), filter construction and tracing before selection.
See the [build and test commands](../BUILDING.md#worker-and-selection-tests).

The first draft missed the write to the seventh DWORD. The
[regression test](worker-selection/selection-regression.json) failed after
41 checks. Restoring the write between the timestamp copy and the descriptor
lookup let all four initial cases pass. The expanded suite retains this check.

The standalone builder suite already passed **24,883 checks** before this
caller work. An earlier MSVC x86 run recorded 23,680. Independent review
covers the source, header, fixtures and exact compiled inputs. Cases include
raw mode/pointer/frame aliases, formatting, compaction tables, storage failures,
and missing runtime bindings.

The composed fixture runs enumeration, record updates, the real default
collector and baseline constructor, then reaches the actual population window,
dispatcher, default worker probe and separate outer trace. A job running during
submission performs real worker work; queued cases also verify retained claim
bindings and handle cleanup. Actual named calls drive the tested mutations.
The fixture supplies an explicit history-preparation callee contract and checks
its live candidate, parent frame and outgoing argument bytes. The worker suite
separately exercises that call's real default history implementation.

Other named worker/engine dependencies retain their explicit contracts. These
tests cover selected ordinary paths with supplied inputs. Native acquisition,
ABI/SEH/unwind, cold initialization, complete FP status/payload parity and full
resolver, firing and anti-aim integration remain unfinished. Tests execute
authored source and do not run the original core or game.
