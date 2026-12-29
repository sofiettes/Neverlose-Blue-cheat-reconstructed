# Floating-point comparisons

I checked two questions separately. Did the emulated calculations reproduce
their saved reports? How close were the native SSE2 results to the nearest
representable double? The two studies reuse inputs, so I keep their counts
separate.

## Reproducing saved reports

All **35 reports** matched the expected results across **160,641 top-level
cases**. I checked every [study count](math-replays.csv) against the
recorded expectations. I counted each study once and excluded calls made
inside a case. Different studies can use the same input.

| Study group | Reports | Cases |
| --- | ---: | ---: |
| Reporting and time | 3 | 6,672 |
| Rounding and conversion | 5 | 26,338 |
| Scaling and binary32 exponentials | 6 | 18,029 |
| Environment and exceptions | 7 | 68,520 |
| SSE2 functions | 5 | 19,720 |
| x87 functions | 9 | 21,362 |

Matching a report means the observations repeated, including known
differences. For example, of 2,552 finite x87 remainder calculations,
1,652 matched the reference and 900 differed. In 284 of those differences
the emulator lost the sign of negative zero. Some studies also supplied
intermediate results. I excluded these case counts from the
[instruction inventory](../crt-progress/README.md).

## Native SSE2 results

Of **35,180 results**, 35,100 matched the nearest binary64 value from an
independent calculation. The remaining 80 were one representable step
away. Each [function total](math-native.csv) includes both ways of passing
the input, in memory and in a register. The arctangent count includes
both infinite inputs in each form. I excluded NaN results.

The eight exponential differences were all below the nearest value.
The eight arctangent differences were all farther from zero. All 5,656
arctangent results agreed with the host math library, including those
eight. Agreement with the host alone would have missed them.

I measured the effect of changing the rounding direction in a
[separate x87 experiment](ROUNDING.md).

## Checking the tables

From the repository root I run
`python -B -m unittest discover -s Neverlose/tools/tests -p test_math_results.py`.
The [tests](../../tools/tests/test_math_results.py) check for duplicate
studies, reconcile the group totals and compare the two argument forms
with the published counts. Repeating the original measurements requires
the archived inputs.
