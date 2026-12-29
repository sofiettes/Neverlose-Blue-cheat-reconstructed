# x87 rounding checks

I measured how rounding affected sine, cosine and integer rounding in two
offline experiments. These observations apply to the inputs and runs I
checked. I kept [the counts](rounding.json) separate from the
[CRT coverage ledger](../crt-progress/README.md) at checkpoint 87.

## Sine and cosine

I used 514 test angles, with one sine and one cosine per angle. Each of the
12 settings produced 1,028 components. Within each rounding mode, the
results agreed at all three x87 precision settings (24, 53 and 64 bits).
I saw four distinct sets of results, one per rounding mode.

I counted each component that differed from round-to-nearest, ties-to-even,
at the same output precision. Every changed extended result moved by one
representable step.

| Rounding direction | Extended | Binary64 | Binary32 |
| --- | ---: | ---: | ---: |
| Down | 500 | 514 | 522 |
| Up | 523 | 514 | 506 |
| Toward zero | 501 | 536 | 548 |

I also tried applying the new rounding direction only when storing the
nearest-even extended result. Compared with changing direction for the
whole calculation, that gave 8 binary64 and 7 binary32 differences for
downward rounding, 4 and 4 for upward rounding, and 12 and 11 toward zero.

Across all 12 settings, separate and paired sine and cosine calculations
agreed in extended precision. Direct binary32 stores also agreed with
stores through binary64.

### Independent reference

I compared the nearest-even results with an independent sine and cosine
calculation using 340 decimal digits of working precision. I rounded the
reference separately for each output format. The second row is a subset
of the first. Its inputs are exactly representable in binary32.

| Inputs | Components | Extended differences | Binary64 differences | Binary32 differences |
| --- | ---: | ---: | ---: | ---: |
| All 514 angles | 1,028 | 131 | 8 | 4 |
| 129 binary32 angles | 258 | 37 | 4 | 0 |

## Control words

I read back 14 requested x87 control words. Three were unchanged. In the
other 11, only bit 6 (`0x0040`) changed from zero to one. For each word
I rounded 33 quarter-step inputs from −4 through 4 to integers. The 462
results formed four distinct sequences.

## Checking the counts

From the repository root I run
`python -B -m unittest discover -s Neverlose/tools/tests -p test_rounding_results.py`.
The [tests](../../tools/tests/test_rounding_results.py) check the published
counts and reconstruct the four integer sequences in Python. They do
not rerun the x87 measurements.
