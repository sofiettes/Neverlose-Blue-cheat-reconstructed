# CRT math error helpers

Three ordinary source entries now share the physical x86 ABI and the existing
individual-instruction FP protocol. They have no whole-helper numerical callback.

| Entry | Selected role | Instructions / bytes |
| --- | --- | ---: |
| `4204496F` | Raise selected FP status through arithmetic and stores | 38 / 89 |
| `42044852` | Decompose a binary64 value and write its exponent | 80 / 210 |
| `420447C2` | Rewrite a binary64 exponent field | 17 / 45 |

The disjoint selection contains **135 instructions / 344 bytes**, two calls
from the decomposition entry to the rewrite leaf, and three plain returns.
Each child owns its return; the parent removes its twelve outgoing argument
bytes. The source retains current registers, physical frames, partial register
writes, defined condition bits and the current exponent-output pointer.

The status entry tests CL bits `01`, `08`, `10`, `04`, `20`, in that order.
It performs the actual selected operations, including FISTP32, narrowing stores,
`1 / 0`, and a PI store. It does not synthesize the result by ORing status bits.
The seven separate WAITs and two FNSTSW AX snapshots stay at their source
positions. In particular, the final AX snapshot can precede later exceptions.
Current CW remains authoritative throughout all three helpers.

The decomposition entry preserves the selected implementation's quirks:
negative zero becomes positive zero, and nonfinite inputs follow the literal
exponent-field rewrite. These are not replaced by a host `frexp` policy.
The leaf uses wrapping DWORD arithmetic and a final WORD store; arbitrary
exponents can affect the sign and integer flags. Direct signaling-NaN input
can differ from input already quieted by the parent.

There are 24 computational sites, four FNSTSW AX sites and seven WAIT sites.
Only reached computational sites query the origin provider. WAIT accepts an
optional bundle of supplied metadata; evidence addresses never become runtime
instruction pointers. Stack operands retain SS addressing, while the constant
loads and final exponent-output store retain DS addressing. Checked numerical
stores publish their bytes before committing the prepared FP result or pop.

## Build and scope

The focused helper suite passes **44,433 checks**. Successful authored paths
reach all 135 selected rows; the constructed/failure/current-state union is
an overlapping 133-row subset, adding no rows. Tests cover all 32 active
status masks, unused flag bits, current PC/RC, literal finite/nonfinite values,
wrapping exponents and returned flags, real child frames, live output aliases,
origins, sparse reads, failed publication, stale tickets and pending delivery.

There are **12,760 requested native instructions**: 10,048 through the fmod
fixture, 1,111 through the power fixture and 1,601 through the additional x87
fixture. The power fixture's 40 constructor admissions are counted separately;
two individual instruction effects are supplied constructively. These are
authored helper observations on the fixtures' recorded processor profile,
not execution of the original helpers.

From the `Neverlose` directory with MSVC Win32:

```powershell
cmake -S . -B build/report-math -G "Visual Studio 17 2022" -A Win32 -DBUILD_TESTING=ON
cmake --build build/report-math --config Debug --target fc_runtime_math_error_helpers_tests
ctest --test-dir build/report-math -C Debug --output-on-failure -R '^research\.runtime_math_error_helpers$'
```

Tests use authored data and the previously validated single-instruction
fixtures. Native numerical requests require fully masked supported controls
and PC00/10/11. Pending delivery and unmasked effects remain constructed.
No original core instructions execute. This component does not complete the
reporter algorithms, ENV28 operations, live bindings or standalone DLL, and
does not establish original-runtime parity or native fault continuation.

## Status getter

I reconstructed the separate `4204495F` entry as ordinary source in
`runtime_math_status_native.cpp`: nine instructions and 16 bytes, ending at
`4204496E`. It has no physical formals or child calls. The status reporter at
`420275C9` calls this entry at `420276A3`; that enclosing reporter remains
unreconstructed.

The source preserves the actual PUSH EBP/MOV EBP,ESP/PUSH ECX frame. WAIT at
`42044965` completes before the no-wait FNSTSW at `42044966`. A delivered
pending exception commits its admitted delivery and stops before the store
and epilogue. Optional genuine waiter metadata stays separate from evidence
addresses; there is no computational-origin callback or blanket masked-CW
precondition.

FNSTSW publishes two checked bytes to current SS:`[EBP-4]` before committing
the instruction. MOVSX independently reloads that current memory WORD and
defines all of EAX, including its sign extension. LEAVE and RET use the current
physical frame. The source preserves integer conditions, unused register
metadata and the x87 environment. Partial stores and stale prepared tickets
retain their completed memory prefixes.

This entry uses the existing WAIT/FNSTSW instruction contract. The separate
`42044924` source below uses the new no-wait FNCLEX contract. Reporter policy,
imported exception delivery, native fault continuation and live adoption
remain unfinished.

The focused Win32 suite passes **1,232 checks**. Successful observed source
reaches all nine instruction locations; constructed mutation and failure
cases reach an overlapping nine-row subset. Cases cover all 16 stack
residues, sparse inputs, unchanged FP fields and condition knowledge, current
frame redirects, fresh signed-WORD reloads, write-only status publication,
both failed store prefixes, stale commits, pending WAIT delivery and checked
returns. Negative reload values and external frame/status changes are
explicitly constructed cases. The adapter enters no native numerical arm.
The existing FP-state suite also passes its 379 checks. Testing-enabled and
testing-disabled strict source builds pass. See [build commands](../BUILDING.md#crt-status-getter).

## Status capture and clear

I reconstructed the separate `42044924` entry: nine instructions / 17 bytes,
with no formals and plain RET. `runtime_math_status_clear_native.hpp` takes the
shared ABI/FP/condition state and an individual-instruction backend. It has no
WAIT, computational-origin provider or control-word preflight.

The source publishes FNSTSW's current status WORD to checked SS:`[EBP-4]`
before committing that instruction. FNCLEX then clears the live exception
status through its independent validated effect. MOVSX reloads the current
local WORD after the clear and returns full signed EAX. The normally returned
pre-clear value is separate from the live post-clear SW; later local or frame
mutations remain visible. FNCLEX's raw undefined C bits come from the backend.

The strict Win32 suite passes **1,391 checks / 77 source invocation attempts**:
43 normal invocations (22 ordinary / 21 observed) and 34 constructed
invocations (11 ordinary / 23 observed). Successful observations equal all nine
original PCs. The backend is entirely software-only and requests no CW or
unrelated FP state. Pending negative pre-status values are normal no-wait
inputs, rather than a constructed shortcut around WAIT.

Checks distinguish the saved signed WORD from cleared live status, cover all
16 stack residues, sparse inputs, current frame/local/RET reloads, captured
PUSH operands, both failed WORD-store prefixes and stale tickets. A failed
preceding store never clears status; failures after a completed FNCLEX retain
the clear. Source, testing-on and testing-off builds passed; no original or
native instructions were executed for this suite. See the [FNCLEX contract](NATIVE_MATH_REPORTER.md#individual-fnclex-contract)
and [build commands](../BUILDING.md#crt-status-capture-and-clear).
## Ordinary report-code mapping

I reconstructed `42027221` as ordinary source in `runtime_math_report_code_native.cpp`: 29 selected instructions, 52 bytes and three plain RET sites. One physical DWORD supplies flags; the original low-byte test order selects code 5, 1, 2, 3, then 0 or 4. The full DWORD read, INC carry behavior and current saved/PUSH/POP/return words remain part of the checked contract.

The focused strict Win32 suite passes **2,024 checks across 213 source-entry attempts**. Normal observations equal the original 29 PC, 30 edge and 3 RET sets. The finite corpus covers 32 literal flag vectors, ignored bits, all 16 stack residues, current word changes, checked DWORD extents, incomplete PUSH prefixes and call/RET identity failures. The helper uses condition ownership only; no FP state/backend/origin, native FP admission, original module or imported target is executed.

The ordinary target is `fc_runtime_math_report_code_native`, with public dependency `fc_candidate_native_fp_state`. `BUILD_TESTING` gates `fc_runtime_math_report_code_native_tests` and CTest `research.runtime_math_report_code_native`. Selected testing-on/off source builds and source-boundary checks pass with 6/5 translation units and 3 source-built libraries. This remains a separate helper. The [ordinary exception reporter](NATIVE_MATH_REPORTER.md#ordinary-exception-reporter) at `42027529` has separate standalone source and finite validation; the larger `42027064` reporter and caller adoption remain unfinished.
