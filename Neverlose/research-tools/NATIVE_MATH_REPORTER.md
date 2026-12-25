# Ordinary CRT math reporter parent

I reconstructed the `42051423` parent as ordinary source: **110 selected
instructions / 272 bytes**, seven direct CALL sites and one plain RET.
`runtime_math_report_native.hpp` exposes its physical selector, packet pointer
and saved-control-word pointer through the existing shared ABI state.

The source owns the aligned frame, current DS/SS operands, selector/type
branches, local scratch, condition bits and two individual FLD64/FSTP64 sites.
It snapshots callback-backed instruction operands before acquiring them and
retains checked store prefixes. The scratch DWORD at EBP-40h remains genuine
current input; no zero initialization replaces the original read.

Six children enter their existing ordinary source on the same GP/FP/condition
state: result handler `42027286`, control update `42044935`, handler predicate
`42041D25`, dispatch `42041D42`, error-code setter `42027255` and cookie
comparison `41DA7C5C`. Each child owns its actual return. The legacy component
form retains its named `42027506` boundary. The required-source overload now
enters the real frame wrapper and record reporter through that same CALL and
six physical formals; see the joined route below.

## Validation, 2026-12-20

The actual repository target passes **3,500 checks / 136 source invocations**.
Normal inputs run 62 ordinary and 62 observed invocations; constructed mutation
and failure inputs run one ordinary and 11 observed invocations. Exact equality
gates compare successful observations with the literal original selection:
all 110 parent PCs and all seven parent CALL sites.

The finite corpus checks stack alignment, current saved-CW values, changed
post-checker targets, physical argument pointers, scratch changes, selected
checked FSTP64 prefixes, missing input/origin guards, a corrupted cookie,
coordinated opaque failure and physical return validation. It uses 216
individual instruction fixture arms, including control transports, with host
restoration checks. The original module is not executed or read at test time.

The checker/handler FP and GP packets are authored lower outcomes. Their CW
preservation vectors do not establish the real algorithms. The type6/8 setter
paths reach real source but skip deeper context/TLS for those unsupported
error types. This corpus does not prove complete child algorithms, general
unmasked arithmetic, OS continuation or historical runtime equivalence.

The initial source target built with testing enabled and disabled using MSVC
19.44 Win32 C++20 and the existing strict flags. That reporter test closure had
14 ordinary libraries and 38 translation units: 34 ordinary units and four
test/observer/instruction-fixture units. See [build commands](../BUILDING.md#crt-math-reporter-parent).

## Individual FNCLEX contract

The additive `Fnclex = 73` instruction contract preserves the previous opcode
values. Its dedicated retained snapshot does not take the waiting path or
acquire old CW/low-status bytes. One status WORD write clears low8 and B,
retains TOP and admits supplied undefined C0/C1/C2/C3 bits. Other FP fields,
environment metadata and integer conditions remain unchanged. These status
rules follow the [Intel instruction reference, pp. 3-320–321](https://cdrdv2-public.intel.com/929353/253666-093-sdm-vol-2a.pdf#page=438).

The software-only suite passes **6,628 checks** covering all eight TOP values,
16 supplied C-bit choices, no-wait pending states, sparse inputs, exact packet
roles, rejected deltas and lifetime/generation guards. It executes no native
instruction. The existing FP-state and status-getter suites pass another 379
and 1,232 checks respectively. These four suites total 11,739 checks.

The separate [nine-row status capture/clear source](NATIVE_REPORT_MATH_HELPERS.md#status-capture-and-clear)
now passes another 1,391 software checks. It returns the signed saved status
WORD after the independent live clear, with no WAIT. The five selected suites
total 13,130 checks; this source entry also builds with testing disabled.

## Ordinary frame wrapper

I reconstructed the separate `42027506` wrapper as **14 instructions / 35
bytes**, with one actual CALL and plain RET. It forwards six current stack
DWORDs and a seventh literal zero to the required `420275C9` boundary. The
source uses instruction-entry captures for PUSH and CALL, then consumes the
actual returned ESP for ADD ESP,1Ch, current POP EBP and checked RET0. ADD
defines its full arithmetic flags; no cleanup or saved-register convention
supplies the returned state.

The actual repository suite passes **2,072 checks / 109 invocation attempts**:
49 normal invocations (25 ordinary / 24 observed) and 60 constructed attempts
(two ordinary / 58 observed). Exact equality gates cover all 14 normal PCs,
13 conditional-normal-return edges and the one CALL site. Literal vectors
cover all 16 stack residues, wrap/signed-overflow flags, redirected returned
stacks, current saved words, captured operands, six formal-input guards, all
four failure prefixes of nine writes, lower-call failure and supported LIFO
guards. The initial unrun data corrections remain separate private records.

This is a software virtual-ABI corpus with an explicit 32-bit stack envelope
and declared lower outcomes. It executes no native numerical fixture or
original code and proves no native address validity or arbitrary reentry.
The initial standalone target built with testing on/off: three source-built
libraries, seven testing-on translation units and five testing-off units.
The six selected reporter/status suites now total 15,202 checks; the earlier
five were not repeated for this isolated wrapper addition. See [build commands](../BUILDING.md#crt-frame-reporter-wrapper).

## Ordinary record reporter

I reconstructed the separate `420275C9` entry as **269 instructions / 753
bytes**, with two ordinary status children, one unresolved indirect CALL and
plain RET. Its seven physical DWORD formals supply record P, mutable control
cell W, flags, selector, operand pointer A, result pointer B and scalar mode.
Mode zero selects qword transfers; nonzero selects dword transfers.

The source preserves current DS/SS operands, record holes, repeated aliases,
exception priority, the genuine reserved-PC01 field bits and the literal
`FFFFF3FF` mask reused during restoration. It reacquires the final scalar mode
after the import. Getter `4204495F` and capture/clear `42044924` enter their
ordinary source and own their returns. The twelve reached scalar transfers
use the existing individual FLD32/64 and FSTP32/64 contracts.

CALL6 at `420277F6` captures the current DWORD at DS:`421B8F14` and current
ESP before writing its return cell. The fourth physical argument is the
address of the current formal-P cell, not P itself. Its typed boundary retains
actual returned GP/FP/stack data; no SDK identity, cleanup convention or
preserved register is inferred.

The actual repository suite passes **8,926 checks / 142 invocation attempts**:
54 ordinary and 54 observed normal invocations, plus two ordinary and 32
observed constructed attempts. Exact gates cover all 269 original PCs and
the three CALL sites. Normal observations cover 297 of 299 recorded edges.
The unobserved `42027700 -> 4202772B` and `42027848 -> 42027872` fallbacks
cannot be selected after their exhaustive masks/comparisons on stable normal
inputs; the fixture prints the actual missing pair without forcing flags.

The finite corpus covers PC/RC encoding, flags/status maps, post-import
decoding, changed current pointers/mode, forward aliases, checked scalar
store prefixes, pending WAIT, missing phase inputs, import failure/poisoning
and physical RET validation. It executes 759 qualified individual native
numeric arms, checking host restoration after each, plus 404 software
WAIT/FNSTSW arms and 127 authored software FNCLEX outcomes. Original code
and imported procedures are never executed.

Both strict Win32 Debug build modes pass: five source-built libraries, eleven
testing-on translation units and seven testing-off units. The earlier six
reporter/status suites were not repeated for this isolated addition; the seven
selected suites total 24,128 checks. The finite virtual SS envelope and masked
canonical numeric profiles prove no native pointer validity, arbitrary reentry,
general flat DS/SS aliasing or native exception continuation. See [build commands](../BUILDING.md#crt-record-reporter).

## Joined frame and record source route

I connected the required source route:
`42051423 -> 42027506 -> 420275C9 -> {4204495F,42044924}`.
The parent accepts `RuntimeMathReportFrameSourceNativeComponents`, and the
wrapper overload accepts the required record-reporter components directly.
These forms need no legacy frame or record callback object. Existing component
layouts, binding interfaces and legacy overloads retain their prior behavior.

Each source CALL is issued once on the same GP/FP/condition state. Typed source
routes are selected before constructing an old opaque joint; each child owns
its physical RET. All 110 parent and 14 wrapper instruction bodies and their
non-call helpers remain unchanged. The connection adds two source edges and
zero original instruction locations.

The actual repository join suite passes **2,046 checks / 24 invocations**:
six ordinary and six observed normal cases, plus four ordinary and eight
observed constructed cases. Its normal observations cover 104 parent PCs,
all 14 wrapper PCs and 170 lower PCs. Original-set identity gates and the
three-layer observer chain retain that finite scope. The separate legacy
parent and wrapper regressions still pass 3,500 and 2,072 checks: **7,618
checks across the three affected programs**.

The corpus checks physical formals and returns, current stack-resident record
and W cells, changed P/W/B/frame/mode, alternate returned stacks, pending WAIT,
checked FP output prefixes and import-failure poisoning. The type1 handler
route then checks three actual opaque phases: import, checker and callback.
Checker/callback entries receive the real parent-updated CW027F; constructed
cases reacquire a changed target, retain callback-return CW0C7F without later
FP work, and preserve a checker-throw prefix without inventing higher returns.

The join executes 120 individual native scalar arms and 18 native FLDCW
transports, checking host restoration after each. Two bypass transports load
CW0040 without subsequent arithmetic; the other 16 load CW027F. The lower
backend supplies 61 software WAIT/FNSTSW requests and 18 authored FNCLEX
outcomes; the parent has another 18 software WAIT and 18 FNSTCW requests.
No original module or captured import/checker/callback target is executed.

Fresh strict testing-on/off builds pass. The affected closure has 18 ordinary
libraries and 38 ordinary translation units; the three test programs together
compile 51 units. The new join alone has 45 units. The eight distinct selected
reporter/status suites now account for 26,174 checks; the other five suites
were not rerun for this source-route change. See [build commands](../BUILDING.md#crt-reporter-source-join).

## Ordinary selector reporter

I recovered the 147-row ordinary source entry `420454D7`. Its four physical
DWORD formals are three independent pointers and a signed selector value.
The 16 supported selectors and 20 default anchors retain the optional current
decoder prefix, current DS/SS access and physical stack/RET behavior. Defaults
acquire no own numerical CW, origin or FP operand. The no-memory FLD1 retains
absent memory-token/data-selector metadata.

The required components retain captured current decoder/checker/callback
targets. A reached actual `42041D42` target enters its known source before an
opaque joint is constructed; the two error paths enter the real composed
`42026FB4` source. Existing typed lower context/checker/callback boundaries
remain unresolved; no SDK identity or calling convention is inferred.

The selected source-tree suite passes **24,332 checks / 346 attempts**:
41 ordinary and 41 observed normal cases, plus 132 ordinary and 132 observed
constructed attempts. Exact gates cover all 147 PCs, 167 edges and 23 own
numerical sites. Qualified individual native requests total 690 FLD64,
708 FSTP64 and 22 FLD1, with 40 separate lazy admission instructions and host
restoration audits. No original module or captured external target executes.

The source target is `fc_runtime_math_sse_report_native`; its selected suite
is `research.runtime_math_sse_report_native`. Fresh public testing-on/off builds
pass with eight source-built libraries, 28 ordinary translation units and 36
testing-on units. Both source-boundary checks pass. Existing power/fmod consumers
retain their current reporter bindings; caller adoption remains separate.

## Remaining source and integration

The required route retains the actual lower IAT boundary and other existing
handler/context boundaries. The finite virtual stack/FP profiles prove no
general native address validity, arbitrary reentry, native exception
continuation or complete external algorithms. The selector reporter has a
finite standalone corpus; caller adoption remains separate. Power/fmod consumers retain their existing
reporter contracts; they have not adopted this new required-source entry.

## Ordinary exception reporter

I recovered the 56-instruction ordinary source entry `42027529`. Its nine
physical DWORD formals carry the report code, selector, two binary64 arguments,
binary64 result and control value. The source reads each reached current key
from the 29-row DS table and separately reads the first matched payload. It
keeps the original read-before-write behavior on the unmatched path; it does
not replace these accesses with a host lookup.

The short path enters the real control helper and error-slot source, then loads
the current incoming result. The nonnull path copies the eight-DWORD local
record in original order, enters the real control helper and handler dispatcher,
and loads the current local result. Checker, callback and selected context
outcomes retain distinct current GP/FP/stack packets. Each source child owns
its physical RET; no calling-convention preservation fallback is inferred.

The selected public suite passes **24,976 checks / 318 attempts**: 54 ordinary and 54
observed normal cases, eight ordinary and eight observed constructed successes,
and 97 failure profiles in each variant. Exact normal-set gates cover all 56
PCs, 58 edges, five CALL sites, two RET sites and two own FLD64 sites. Individual
native instructions total 198 FLDCW and 130 FLD64 arms, with host restoration
checked after each. Separate request totals are 200 FLDCW and 138 FLD64; the
fixture also supplies 214 software WAIT and 210 FNSTCW outcomes. There are no
constructor admission instructions, original-module runs or actual imported,
checker or callback target runs.

The first private run exposed an incorrectly supplied tag word in a negative
test. The preserved correction omits that value only from the final callback
packet and asserts an actual current-phase tag-byte read. The candidate source,
profile matrix, literal expectations and instruction totals did not change.

The source target is `fc_runtime_math_exception_report_native`; its selected
suite is `research.runtime_math_exception_report_native`. Fresh strict testing-on
and testing-off builds use nine source-built libraries, with 37 and 29
translation units respectively. Both source-boundary checks pass. These are
standalone closures; the existing shared-dependency suites were not rerun for
this addition. The JSON test
dependency is pinned inside this source tree; unused private-path provenance
constants are omitted from the public fixture while semantic tables are retained.

The public tests use an authored selector table. The image data stays private.
The larger result reporter at `42027064`,
caller adoption, other context/handler algorithms and live runtime bindings
remain separate work. Finite virtual stack and canonical masked FP cases do not
prove arbitrary native memory validity, reentry or exception continuation.
