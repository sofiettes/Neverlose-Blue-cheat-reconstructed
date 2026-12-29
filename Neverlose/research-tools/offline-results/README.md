# Offline comparison results

I used synthetic inputs to compare selected calculations and state changes.
The [verification review](VERIFICATION.md) separates these examples from
the saved animation samples, package comparisons and archived report counts.
Live timing, scheduling and missing callbacks remain open.

| Question | Data | Start in the source |
| --- | --- | --- |
| How close were the results to the nearest double? | [Emulated studies and native comparisons](MATH.md) | [Study counts and arithmetic checks](../../tools/tests/test_math_results.py) |
| Did changing the x87 precision affect the results? | [Rounding measurements](ROUNDING.md) | [Integer rounding checks](../../tools/tests/test_rounding_results.py) |
| Which resolver outputs did I compare? | [13 suites and output digests](resolver.csv) | [Resolver interface](../../include/fc/resolver.hpp) and [fixture](../../tests/resolver_tests.cpp) |
| What did the prediction and scoring checks share? | [28 named runs](prediction-scoring.json) | [Prediction fixture](../../tests/prediction_join_tests.cpp) and [point tests](../../tests/point_worker_tests.cpp) |
| How did I count the anti-aim and geometry trials? | [Cases by component](anti-aim.json) | [Owner interface](../../include/fc/antiaim_owner.hpp) and [tests](../../tests/antiaim_owner_tests.cpp) |
| Can rounding change the final row? | [17 paired examples](matrix.csv) | [C++ cases](../../tests/projection_output_cases.hpp) and [preparation tests](../../tests/resolver_preparation_tests.cpp) |
| Can five identical inputs give different rotations? | [256 synthetic comparisons](rotation.csv) | [Angle checks](../../tools/tests/test_offline_results.py) |
| Can addition order alone change a rotation sign? | [Two sets of 576 ordered pairs](VERIFICATION.md#rotation-comparisons) | [Synthetic calculation](../../tools/verify_rotation_sums.py) and [tests](../../tools/tests/test_rotation_sums.py) |
| Which files and report totals agree? | [Package digests](packages.csv) and [aggregate counts](verification.json) | [Consistency checks](../../tools/tests/test_verification_summary.py) |

## Resolver

I compared 4,096 cases in each default suite. Eight suites also have a
longer run. Each longer run **includes the default cases**. The cycle
and ring suites occur in two reports and have the same default digest in
both. I kept one row for each.

Each SHA-256 covers the concatenated reference output in fixture order.
An empty pair of extended columns means I have no extended result for the
suite. The motion suite covered 27,884 trial displacements in the default
run and 111,440 in the 16,384-case run.

The floating-point suite had the following raw differences from the
emulator. I checked each one independently on x87.

| Difference | Default | Extended | Result of the check |
| --- | ---: | ---: | --- |
| Remainder sign at zero | 9 | 9 | The worker and x87 preserved negative zero. |
| Remainder for a large dividend | 2 | 2 | Both agreed with integer arithmetic. |
| Last bit of binary64 inverse cosine | 2 | 38 | Both agreed before rounding. The binary32 results also matched the emulator. |
| **Total** | **13** | **49** | |

I also checked that a missed ray retains its initialized endpoint, including
the sign of zero. The [replay tests](../../tests/resolver_replay_tests.cpp)
use supplied state. Cold caches, live callback order and asynchronous
worker scheduling remain unverified.

## Prediction and scoring

The prediction report recorded 123 passing unit tests and the scoring
report recorded 210. I kept these counts separate. Both reports contain
the same 15 comparison records in `shared_runs`. The scoring report adds
13 in `additional_runs`. A `_cpu_estimate` suffix denotes a second
calculation on related inputs. Summing these runs would count inputs twice.

- The motion run compared 49,152 fields in 4,096 cases and issued 19,049
  sweep requests.
- Each joined run covered 96 passes. Of those, 32 took the direct route,
  32 the second route, 16 a retry and 16 the fallback. The earlier joined
  fixtures supplied the worker and score responses.
- Each scorer run covered 384 passes with 19,013 attempts and 11,318 hits.
  In each 12-pass scene run I counted 10 acceptances, 11 rankings and
  nine pending results. A pass can contribute to several counters.
- All 27 records with an explicit difference count reported zero. The seed
  record gives 5,120 comparisons across 512 cases and omits that field.

In a 64 Hz cache fixture, the final request reused row two after the cache
grew to six rows. I measured the following sequence with spans of two and
four ticks.

| Adjusted request | New ticks | Cached rows | Returned row | X |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 0 | 0 | None | — |
| 5 | 2 | 2 | 2 | 3.75 |
| 6 | 4 | 6 | 6 | 11.25 |
| 5 | 0 | 6 | 2 | 3.75 |

I kept the calculator result and the four policy checks separate. In one
fixture the calculator recorded 100 percent while all four geometry checks
missed. These are serial tests with modeled geometry and supplied inputs.

## Anti-aim and geometry

The Debug and Release reports agreed byte for byte. I counted 6,945 core
cases across nine groups once. The owner group ran its 2,314 cases four
times. Its 9,256 executions are already represented by those cases.

I recorded 156,457 context events across 232 sites and reviewed all 232.
The settings checks cover 27 controls at 64 sites. The 1,037 vectors include
the switch, indexed and two-word groups plus rotation, desync and target
cases. The separate arithmetic checks produced 1,860 client observations
and 1,217 engine observations.

The capsule groups and routes are two ways to partition the same 1,556
cases. I compared 51,348 bytes, including bytes left unchanged. The hull
groups and outcomes likewise describe the same 190 inputs. A count of
brushes or written bytes uses a different unit.

## Matrix output

The CSV uses decimal input coordinates and angles. I recorded each
floating-point output as eight hexadecimal digits for its binary32 word.
Each XYZ row starts at `(0, 0, 20)`. A `clipped` flag records height
limiting. The projection cutoff compares the absolute projection with
three. The two decisions are independent.

| Outcome | Meaning |
| --- | --- |
| `small` | All components stayed within tolerance. The squared length was never evaluated, so its cell is empty. |
| `large` | Squared length reached or exceeded 900. The row stayed unchanged. |
| `stored` | The calculation wrote all three components. |

Six examples disagreed at the projection cutoff. Three disagreed about
whether to write. The final rows differed in 11 examples across 17 words.
In cases 1 and 2, reducing the height from 62 to 61 lets small horizontal
differences through with the vertical update. I picked cases close to
thresholds, so these counts cannot estimate how often a game would show
a difference.

## Rotation near opposite quaternion signs

I compared five identical rows with fixed quaternion signs. The first
four went through a group calculation. The fifth used scalar interpolation.
At weight 0.5, changing the sample's W component by one binary32 step
moved the two results from almost a half turn apart to nearly identical.

| Steps above −1 | Sample W in hex | Orientation difference |
| ---: | --- | ---: |
| 1 | `BF7FFFFF` | 179.96043532° |
| 16 | `BF7FFFF0` | 179.84174142° |
| 17 | `BF7FFFEF` | 0.00000370° |

Each row starts at identity. I used the first 64 binary32 values of W
above −1 and four weights, 0.1, 0.25, 0.5 and 0.75. The sample has
X equal to the square root of `1 − W²`, with Y and Z zero. I rounded
the square before subtracting. I excluded exactly −1 because the
group formula is singular there.

For the first 16 steps the scalar calculation switches to a perpendicular
rotation. The group stays in the XW plane. This accounts for all 64
cases where the results differed by more than 179.72°. The other 192
differences were below 0.003021°.

I recorded each component as eight hexadecimal digits in
[rotation.csv](rotation.csv). The angle compares normalized directions
and treats a quaternion and its negative as the same orientation. The
table contains synthetic outputs from one processor. It describes a
numerical boundary and gives no estimate of how often it occurs.

## Checking the tables

From the repository root, run the following command.

```powershell
python -B -m unittest discover -s Neverlose/tools/tests -v
```

The [tests](../../tools/tests/test_offline_results.py) check the table
relationships, binary32 outcomes and totals. They recalculate the
rotation angles from the stored components. I also check CSV column
names and widths, duplicate JSON keys and nonfinite numbers.
The [Win32 fixtures](../../BUILDING.md#offline-component-tests)
exercise the published models separately. Repeating the original comparisons
also requires external reference inputs and comparison tools. I left those
inputs, raw captures and the standalone prediction and scoring packages
out of this snapshot.
