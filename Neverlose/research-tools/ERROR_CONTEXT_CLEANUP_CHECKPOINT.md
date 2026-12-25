# Cleanup validation checkpoint

On 2026-12-20, I completed active integration validation for the cleanup extension from the
[archived research snapshot](source/error-context-cleanup/README.md):
346 saved cases, 692 ordinary/observed invocations and 870,851 checks passed.
The active implementation now selects 24 entries and 746 instruction
locations, including the two additional normal cleanup bodies. The archive
retains its historical bytes and earlier validation status.

## Accepted reference results

| Saved result group | Accepted profiles | Constructor/run attempts | Literal checks | Normal outcomes | Guard outcomes |
| --- | ---: | ---: | ---: | ---: | ---: |
| Foundation | 20 | 20 | 286 | 10 | 10 |
| Expanded batch before its first unexpected failure | 28 | 29 | 440 | 22 | 6 |
| Corrected and previously unstarted tail profiles | 5 | 5 | 80 | 0 | 5 |
| Total | 53 | 54 | 806 | 32 | 21 |

I retained the first failure, `C746_FULL029`, and excluded it from the accepted
dataset. Its input omitted a current stack word without selecting the reference
model's supported unavailable-input path. The source and model stayed unchanged.
I declared a distinct corrected replacement, `C746_REPAIR029`, together with two
corrected inputs that had not started and the two remaining unstarted profiles.
Those five profiles passed their separate checks. The stopped expanded batch
does not have a full-suite pass.

The archive's `unevaluated-inputs.json` and `unevaluated-checks.json` remain
historical declarations. The three affected missing-word inputs are superseded
by the corrected declarations described here. The archive's 20-profile status
and hashes describe that earlier snapshot.

## Saved-data audit

I assembled 346 saved cases from 293 retained earlier cases, 20 foundation
results, 28 expanded results and five tail results. Their configurations,
initial states and accepted first reference results were copied without another
reference-model evaluation. The superseded earlier case `C611_0274` and failed
`C746_FULL029` are excluded.

An independent saved-trace audit confirmed the following selected coverage.

| Measure | Covered |
| --- | ---: |
| Instruction locations | 746 |
| Local control-flow edges | 786 |
| Typed source call sites | 78 |
| Actual opaque call sites | 17 |
| Return sites | 28 |
| Return sites with normal saved examples | 28 |

The audit checked 35,347 recorded row visits, 2,366 recorded calls and 1,525
reached return records. It checked the originating call, frame identity and
remaining-frame records while reading saved data.

The dataset originally declared 692 planned ordinary/observed C++ invocations,
comprising 386 expected normal outcomes, 298 expected guards and eight expected
poisoned outcomes. The completed C++ fixture checked and matched those totals.

## Static build and paired C++ validation

The preserved strict MSVC Win32 C++20 paired fixture compiled and linked across 49
translation units. The object/archive audit confirmed 22 ordinary units, 22
observed units, three FP units, one ABI unit and one fixture unit. Four archives
contain 48 matching object members. The 24 ordinary and 24 observed entry
definitions retain their separate call dependencies.

I verified all 128 recorded compiled artifacts and 63 source/metadata records
against their historical fingerprints before running the preserved fixture.
Each recorded fingerprint matched. I also rechecked the 346
saved traces against the archived instruction scope; their coverage matched
all six measures above without evaluating a reference model.

On 2026-12-19, I ran that preserved authored fixture once as a hidden process. It returned exit code zero
after 870,851 checks, observing all 746 selected instruction locations and
matching 1,432 post-source GP queries and 662 virtual FS0 queries. The fixture
checks ordinary and observed source against saved reference results. Its 17
opaque sites consume authored literal packets; their underlying algorithms
and runtime dependencies remain unresolved. These are finite software results,
not evidence of original native execution or complete runtime equivalence.

I then integrated the two source bodies, required child dispatches and test
observers into the current CMake targets. The active fixture separately passed
the same 870,851 checks with the assembled `inputs746.json`, observing
all 746 selected rows. Its JSON values exactly match the earlier full dataset;
no reference model was reevaluated. Historical `inputs.json` remains unchanged.

The current compatibility pass completed 17 programs and 1,919,400 checks.
The selected Win32 Debug closure compiles 112 translation units with testing
enabled and 37 with testing disabled. Both modes build all 17 ordinary
libraries; only the testing-enabled closure builds the 17 fixture programs.
The two focused programs and remaining fifteen compatibility programs were
each run once. These active builds use MSVC 19.44 with the strict options
recorded in the [source validation](ERROR_CONTEXT_COMPOSED_EVIDENCE.md).

The original native core, game and native imported procedures were not executed
for this checkpoint. Full reconstruction, native bindings and game integration
remain unfinished. Whole-binary completion percentage and ETA are unknown.

The [machine-readable checkpoint](ERROR_CONTEXT_CLEANUP_CHECKPOINT.json) contains
the aggregate counts and fingerprints of the saved local reports. The compact
346-case dataset builds from the [baseline](../tests/runtime_math_context_composed/inputs.json)
and the [53 added cases](../tests/runtime_math_context_composed/cleanup_cases.json).
The original report files remain local. The [build commands](../BUILDING.md#connected-error-context-cleanup)
run the active source and saved-data fixture without a private image or model.
The 17 remaining lower-call dependencies and live runtime integration are
unfinished.
