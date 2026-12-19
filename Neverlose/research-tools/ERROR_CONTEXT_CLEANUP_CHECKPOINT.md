# Cleanup validation checkpoint

I completed a follow-up reference-validation checkpoint for the cleanup draft in
the [archived research snapshot](source/error-context-cleanup/README.md). The
active implementation remains the previously validated 611-instruction graph.
The draft selects 24 entries and 746 instruction locations, including the two
additional normal cleanup bodies recorded in the archive.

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

The dataset declares 692 planned ordinary/observed C++ invocations, comprising
386 expected normal outcomes, 298 expected guards and eight expected poisoned
outcomes. These counters remain execution expectations.

## Static build and pending work

The strict MSVC Win32 C++20 paired fixture compiled and linked across 49
translation units. The object/archive audit confirmed 22 ordinary units, 22
observed units, three FP units, one ABI unit and one fixture unit. Four archives
contain 48 matching object members. The 24 ordinary and 24 observed entry
definitions retain their separate call dependencies.

The compiled fixture has not run. Full C++ behavior validation, integration into
the active source targets, testing-enabled and testing-disabled repository
builds, and compatibility checks for this extension remain pending. The 17
opaque sites retain their unresolved algorithm or runtime dependencies.

The original native core, game and native imported procedures were not executed
for this checkpoint. Full reconstruction, native bindings and game integration
remain unfinished. Whole-binary completion percentage and ETA are unknown.

The [machine-readable checkpoint](ERROR_CONTEXT_CLEANUP_CHECKPOINT.json) contains
the aggregate counts and fingerprints of the saved local reports. Those report
files and the combined dataset remain local. The fingerprints support later
comparison when the reports are available. They do not provide a standalone
reproduction command. This documentation update adds no executable code or
runtime integration.
