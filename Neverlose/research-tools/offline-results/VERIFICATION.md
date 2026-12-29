# What the archived results establish

I reviewed the saved reports and package records on 29 December 2026.
The [aggregate counts](verification.json) and [package digests](packages.csv)
are the inputs to the [public consistency checks](../../tools/tests/test_verification_summary.py).
The archived inputs and original binaries stay outside this repository.

| Question | Finding |
| --- | --- |
| [Which packages did I compare?](#package-identity) | Four local DLLs contain the same reference image. One local ZIP matches the corresponding GitHub ZIP. |
| [What do the replay results mean?](#replay-results) | The largest set has 47 scenes. I found no synchronized evidence of a live shot. |
| [Can addition order change the result?](#rotation-comparisons) | It changed some synthetic sign choices and none of the 319,224 saved choices. |
| [How much evidence repeats?](#counting-records-once) | The 19 bundles contain 783 entries and 125 distinct identifiers. |
| [Which counts are estimates?](#limits-of-the-historical-counts) | The totals allow 93 possible ways to divide a reported overlap between two groups. |

## Package identity

I found exactly one complete copy of the same 55,578,624-byte reference
image inside each local DLL. The DLLs have four different SHA-256 digests.
All 26 core comparison reports and all 11 distinct replay reports cite the
same reference image. That digest alone cannot identify a package.

I checked each local ZIP against the SHA-256 digest GitHub reported for
the release asset on the review date. The [CSV](packages.csv) includes
both digests, the asset update time in UTC and the file sizes in bytes.

| Version | Local ZIP | GitHub ZIP | Same ZIP digest | Local DLL |
| --- | ---: | ---: | :---: | ---: |
| 1.1.5 | 32,181,085 | 32,143,467 | No | 55,730,176 |
| 1.1.6 | 32,061,802 | 32,143,076 | No | 55,730,688 |
| 2.0.1 | 31,104,645 | 31,104,645 | Yes | 55,951,872 |
| 2.0.2 update | 27,426,486 | 27,240,804 | No | 55,954,944 |

**Only the 2.0.1 ZIP matched.** A ZIP can change when its contents or
packaging change. For the other three versions I cannot infer whether
the DLL on GitHub contains the same image. I compared the local archives
in memory without running any of their contents. An identity check
cannot establish that a package is safe to run.

## Replay results

I found **one new report** and no new scene sets. Its 457 unit tests
passed with none skipped. It detected all 16 negative controls. The new
report added 19 distinct counter records and no new output digests.

I grouped 32 files by purpose and compared their contents byte for byte.

| JSON files | Files checked | Distinct contents |
| --- | ---: | ---: |
| Reports | 14 | 11 |
| Examples | 10 | 2 |
| Scene results | 8 | 3 |

All 11 distinct reports say the fields compared passed. Nine explicitly
leave external equivalence unverified and two omit the field. Eight
leave the historical module pairing unverified and three omit it.

The scene sets below overlap. The 14 names recur in the set of 26,
and those 26 recur in the set of 47. The six largest files are identical.

| Scenes | Files | Numeric result | Accepted | Published | Changed values in alternate output |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 14 | 1 | 12 | 12 | 11 | No output digest |
| 26 | 1 | 19 | 17 | 16 | 12 |
| 47 | 6 | 32 | 30 | 29 | 17 |

Each set has one accepted result that was never marked published.
In the largest set I found 42 distinct result records. Including the
per-scene counters raised that to 44. Three pairs remained indistinguishable
even with both sources, leaving 41 scenes that I could identify uniquely.

### Why a name or flag can mislead

For the scene named `miss`, the acceptance and publication flags are
false in each example set and true in all three scene result sets.
I searched JSON keys
and string values for five event names, ignoring case. None appeared.
Other spellings could go undetected. A name shared across studies
cannot establish identical starting conditions.

Seven reports contain 18 counter tables. Four tables have distinct
contents. I compared each scene name and its complete counter record
across tables. The 804 entries reduce to **116 distinct records**, up
from 97. Counting each table only once would still overcount records
shared by different tables.

| Counter field and corresponding result | Entries | Distinct records |
| --- | ---: | ---: |
| `pending` equals one, published | 496 | 66 |
| `pending` absent, unpublished | 308 | 50 |

Every counter omits `published` itself. I read that flag from the
matching scene result. These offline comparisons cannot establish a
count of shots fired or notifications delivered.

### Alternate output digests

The control records 17 numerical differences in 47 scenes. Each value
is one representable binary32 step lower in the alternate output.
Twelve affected scenes also appear in the 26-scene set. I substituted
only the matching values in memory and reproduced the second output
digest for both sizes. All acceptance and publication flags stayed
unchanged. The seven reports with digests still contain just two output
digests per set, one for each version of the output.

### Overlap between archive inventories

I checked two separate inventories of archived reports. Six of the
seven reports in each inventory had identical file digests across
both. The earlier inventory listed 2,178 ranges and the later one
listed 2,186. They shared 1,929 ranges, leaving 249 only in the first
and 257 only in the second. Together the eight distinct reports list
2,435 ranges. I found no synchronized capture or proof that these
files were used together historically.

## Rotation comparisons

I checked a different question from the [256 interpolation examples](README.md#rotation-near-opposite-quaternion-signs).
For each pair of four-component vectors I compared the squared distances
to the second vector and its negative. A tie keeps the second vector.
There are 12 sequential sums and three balanced sums when swapping
the two inputs of a single addition counts as the same operation.

| Input | Ordered pairs | Exact dot of zero | Distance changed | Sign changed |
| --- | ---: | ---: | ---: | ---: |
| Cube rotations | 576 | 216 | 192 | 96 |
| Cube rotations after a matrix round trip | 576 | 162 | 216 | 48 |
| Distinct saved animation pairs | 1,370 | 0 | 1,285 | 0 |

I used the same addition order on both sides for this table. Every
synthetic pair that changed sign had an exact dot product of zero.
Two of the 15 orders negated the second vector in each such pair.
The [standalone calculation](../../tools/verify_rotation_sums.py)
repeats both cube tests. It uses exact fractions between roundings.

The saved animation pairs occurred 319,224 times. A rounded distance
changed in 302,263 of those comparisons. The sign stayed fixed even
when the two sides used different orders, giving 225 combinations.
The [tests](../../tools/tests/test_rotation_sums.py) include a synthetic
case where using the same order on both sides hides a tie.

For stored vectors A and B the relative gap is
`2|A·B| / (‖A‖² + ‖B‖²)`. Each component rounding enters twice when
squared. Rounding the product and up to three sums gives at most six
rounding factors. With `u = 2⁻²⁴`, the relative gap exceeded `6u` by
a factor of at least 940 in every saved pair. That suffices to keep
the distances ordered for these separate binary32 operations with
nearest-even rounding, excluding subnormals and overflow.

## Counting records once

The 19 analysis bundles contain 783 entries and 125 distinct record
identifiers. I compared all fields when an identifier recurred. Among
the 171 bundle pairs, 97 have one set of identifiers strictly inside
the other and 74 have no shared identifiers. All 19 capture lists
were empty. Four of the six file identities match the 12-file profile.

| Evidence | Occurrences | Distinct identifiers |
| --- | ---: | ---: |
| Procedure listings | 671 | 117 |
| Export inspections | 70 | 5 |
| Derived views | 42 | 3 |

I kept client listings separate from core reports. Fourteen client
studies describe 73 ranges with 16,083 reported starts. The saved
listings contain 16,082 lines at 10,523 distinct addresses. One study
counted two padding bytes as one instruction in a separate pass.
The listing omitted those bytes.

The [C runtime inventory](../crt-progress/README.md) has its own scope.
Of 30,486 starts in 92 graphs, 141 were excluded. The remaining
30,345 and another 2,663 outside those graphs account for all
33,008 starts at checkpoint 87. This grouping measures graph
membership. The [origins table](../crt-progress/origins.csv) groups
the same inventory by how each start entered it. The inventory
includes work outside the published source tree.

## Limits of the historical counts

The 26 core comparisons report 41,078 start occurrences across 267
groups. Twenty of the 63 recurring group names have different counts.
The number of distinct starts across those comparisons remains unknown.
In one report 3,619 starts and 376 separate checks describe different
measurements. Fifteen groups omit the check count entirely.

The exports cover 86,231 distinct offsets. Four comparisons identify
five exports by digest. Their 12,954 offsets share 1,142 with the
74,419 in the remaining exports. Offsets can occur inside an instruction.
The export count cannot measure completed functions.

I checked 43 separate selection files against both handoff copies.
Forty-two were identical. In one, only directory references changed.
The 33 files with an image digest have 16,091 rows at 13,962 distinct
starts. I kept the 3,126 rows without an image digest separate.

### What the overlap permits

If each cumulative graph preserved the earlier entries and their
classifications, `49,918 + 185 + 99 − 50,100 = 102` starts were shared.
I inferred 5,745 earlier direct transfers from the group counts.
That gives `5,745 + 32 + 16 − 5,784 = 9` shared direct transfers.
The other 93 shared starts include at least ten from the first group
because the second group has room for only 83.

I enumerated 840 assignments across the two categories. They give 93
possible splits of the 102 starts. The historical split of 50 and 52
fits, but the earlier membership list is missing. Even that split
allows ten ways to divide the nine direct transfers.

## Repeating the public checks

From the repository root, I use Python's standard library.

```powershell
python -B -m unittest discover -s Neverlose/tools/tests
python -B Neverlose/tools/verify_rotation_sums.py
python -B Neverlose/tools/check_crt_progress.py
```

These commands check the published arithmetic, table relationships,
synthetic rotations and checkpoint totals. Repeating the archive
comparisons requires the original files. The checks do not download
packages or run the original software.
