# Math and context baseline, 2026-12-20

The [December 24 inventory](crt-progress/README.md) includes all 2,428 locations
from this baseline. The paths, hashes and adoption notes here describe the
December 20 checkpoint. See [current validation](../VALIDATION.md#offline-crt-publication)
for the reorganized source and repeatable public tests.

I track available binary data, recovered source, finite validation, source
adoption and runtime integration separately. **The whole-core completion
percentage and ETA remain unknown.** There is no audited original code/function
denominator or deduplicated repository-wide recovered-source total.

The pinned mapped core contains 55,578,624 bytes. That includes code and data;
its size does not measure source recovery. Existing point, candidate, storage,
history, feedback and math milestones remain recorded in [validation](../VALIDATION.md).
They have not all been imported into one canonical coverage ledger.

## Exact recent subset

The following nine CRT groups have pairwise disjoint original address sets:

| Source scope | Selected instruction locations | Current adoption |
| --- | ---: | --- |
| [Context graph, 24 entries](ERROR_CONTEXT_CLEANUP_CHECKPOINT.md) | 746 | Active source graph; 17 lower sites remain |
| [Reporter parent](NATIVE_MATH_REPORTER.md) | 110 | Required wrapper-source overload available; legacy binding retained |
| [Frame wrapper](NATIVE_MATH_REPORTER.md#ordinary-frame-wrapper) | 14 | Required lower-source overload available; legacy binding retained |
| [Status getter](NATIVE_REPORT_MATH_HELPERS.md#status-getter) | 9 | Ordinary source child |
| [Status capture/clear](NATIVE_REPORT_MATH_HELPERS.md#status-capture-and-clear) | 9 | Ordinary source child |
| [Record reporter](NATIVE_MATH_REPORTER.md#ordinary-record-reporter) | 269 | Required parent/wrapper source route available; both status children enter real source |
| [Selector reporter](NATIVE_MATH_REPORTER.md#ordinary-selector-reporter) | 147 | Standalone; known handler and composed error-slot children enter real source |
| [Report-code helper](NATIVE_REPORT_MATH_HELPERS.md#ordinary-report-code-mapping) | 29 | Standalone pure integer helper; broader reporters remain separate |
| [Exception reporter](NATIVE_MATH_REPORTER.md#ordinary-exception-reporter) | 56 | Standalone; real control, error-slot and handler/context source children |
| Recent subset union | **1,389** | **32 selected entry scopes** |

This is only the named recent subset. It excludes substantial older recovered
source and is not a whole-binary numerator or function count. The
[machine-readable ledger](RECONSTRUCTION_PROGRESS.json) contains the exact
original PC sets and keeps all whole-core totals and percentages null.

The record reporter passes 8,926 checks across 142 attempts, with all 269 PCs,
three CALL sites and 297 of 299 recorded edges. The two missing stable-normal
edges are exhaustive-decode fallbacks. Its testing-on/off builds pass, while
the public required-source overloads connect the parent, wrapper and lower
reporter as detailed below. Assertion totals
describe finite validation and do not measure binary completion.

## Older accepted work now accounted for

I imported fifteen older math/CRT entry records after checking their existing
acceptance receipts, exact stored PC sets and current owned source/test pins.
This is accounting for earlier reconstruction, not newly reversed code.

| Older scope | Selected source locations | Stored finite trace locations |
| --- | ---: | ---: |
| Standalone fmod | 251 | 251 |
| Three CRT error helpers | 135 | 135 |
| Five CRT control helpers | 204 | 204 |
| CRT result handler | 232 | 232 |
| Existing Math217 | 217 | 208 |
| Older subset union | **1,039** | **1,030** |

The older sets are pairwise disjoint and share no original locations with the
recent subset. The named fourteen-cohort selection now contains **2,428 selected
source locations across 47 entry scopes**, with a separate **2,419-location
stored finite trace union**. The four fully traced older cohorts plus the
recent subset contain **2,211 locations**; that figure excludes the partial
Math217 cohort. These figures are named subsets, not whole-repository totals,
completed-function counts or percentage numerators.

Fmod coverage includes explicitly synthetic returned-phase scenarios. Math217
retains its historical 208-location trace through the accepted current-revision
mapping and inverse proof. Its nine source-only code8 locations remain
unvisited: `42048A52`, `42048A55`, `42048A5B`, `42048A5C`, `42048A5F`,
`42048A61`, `42048A65`, `42048A68` and `42048A6A`. Their presence in source
does not establish dynamic acceptance. The ordinary classifier, rounding and
control-word exports reuse existing Math217 locations and add no rows.

The machine ledger records exact per-owner source and observed sets, relative
source/test paths and hashes, and archived proof basenames and hashes. The older
import reused stored validation. The 147-, 29- and 56-instruction entries have fresh finite
validation; the older shared-dependency suites were not rerun for these imports.

## Validated source adoption and remaining behavior work

The standalone 147-instruction reporter passes **24,332 checks / 346 attempts**
with exact original 147 PC, 167 edge and 23 numeric-site sets. Its 1,420 qualified
individual FP operations comprise 690 FLD64, 708 FSTP64 and 22 FLD1 instructions.
One lazy backend constructor performs 40 separately counted admission
instructions. Host restoration is audited. The known handler and composed
error-slot/context children enter real source; other reached lower outcomes
remain declared packets. Caller adoption remains separate.

The pure report-code helper at `42027221` passes **2,024 checks / 213 attempts**
with exact 29 PC, 30 edge and 3 RET sets. It uses no FP state, backend, origin or
FP admission. The larger `42027064` reporter and caller adoption remain
unfinished. The previously imported 147- and 29-instruction groups add
**176 selected and finitely observed instruction locations** to this named
math/CRT subset. Public build and source-boundary acceptance is recorded in
the machine ledger through the final proof import. The observed sets use exact
normal-set equality gates; no raw observer sequence export is implied.

The standalone exception reporter at `42027529` passes **24,976 checks / 318
attempts**, covering all 56 original PCs, 58 edges, five CALL sites, two RET sites
and two own FLD64 sites. It enters real control, error-slot and handler/context
source with separate current lower-phase packets. Its 328 qualified individual
native instructions comprise 198 FLDCW and 130 FLD64 operations, with restoration
audits and no admission instructions. This independently disjoint entry adds
**56 selected and finitely observed locations**; consumer adoption remains
separate. The first private negative-fixture failure and its callback-packet
correction are preserved. Candidate source and literal predictions did not change.

The private 81-instruction result reporter has compile/link, static source and
reviewed source-blind behavior-plan evidence only. Its behavior remains
unvalidated and it adds zero locations to this accepted accounting.

I added public required-source overloads connecting the reporter parent to the
frame wrapper and record reporter. Legacy component layouts, overloads and
explicit binding routes remain available. The actual public join passes
**2,046 checks / 24 invocations**, including distinct current import, checker
and callback GP/FP/stack phases, changed callback targets and checked return
ownership. These are finite input scenarios; lower algorithms and live runtime
bindings remain explicit dependencies.

The recorded parent/wrapper/join validation has 18 ordinary libraries: 51 translation
units across the three testing-on programs and 38 ordinary units with testing
off. The join closure has 45 units. The unchanged legacy parent and wrapper
counts are 3,500 and 2,072 checks, giving **7,618 checks across the three
affected programs**. Per-program build closures overlap and are not added
together. This source adoption connects already counted bodies and adds
**zero original instruction locations**. These historical join programs were
not rerun for the standalone exception-reporter addition. The build configuration has since moved to a dedicated CMake module.

Independent source targets build, but the complete reconstructed Core/DLL is
still blocked by the excluded `uniform_random_exp_tables.inc`. Native bindings
and complete runtime integration also remain unfinished; the portable wrapper
continues to require the original compiled core.

I will continue importing existing acceptance manifests by core and revision,
retain exact PC ownership where known, and track source, finite validation,
adoption and runtime binding separately. All whole-core totals, denominator,
completion percentage and ETA remain unknown.
