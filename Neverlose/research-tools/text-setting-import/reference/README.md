# Replaying text setting imports

I checked 570 synthetic cases in two passes. The first compares what
children and listeners see and the state at return or error. The second
checks 2,082 intermediate values.
Both passes use the same cases. There are 569 distinct typed inputs because
`empty-array` and `empty-object` both become an empty binding list.

## Run the replay

From the repository root in PowerShell, use a Win32 build with Python
available. The CMake project builds the [driver](replay.cpp) against the
same [library](../../../src/text_setting_import.cpp) as the unit tests.

```powershell
$b = "Neverlose/build/text-x86"
cmake -S Neverlose -B $b -G "Visual Studio 17 2022" -A Win32 -DBUILD_TESTING=ON -DFC_BUILD_FULL_CORE=OFF
cmake --build $b --config Release --target fc_text_setting_replay
ctest --test-dir $b -C Release -R '^research\.text_setting_replay$' --no-tests=error -V
```

The replay also runs under the `offline` label. See the [build guide](../../../BUILDING.md#text-setting-import)
to run the typed import, field reader, replay, value and foundation tests in
Debug and Release. The tests need no game, private profile or reference image.

[verify.py](verify.py) checks row counts, case IDs and the SHA-256 digests of
the four input and reference files after normalizing CRLF to LF. It checks
phase labels against the recorded events, then runs the driver with and
without `--phases`. Each transcript must match its reference byte for byte
after the same newline normalization. Both comparisons should report
`570/570`. On a difference, the verifier identifies the row, case and
zero-based byte offset.

## What to look for

Start with `last-busy` to see when a child override disappears. Compare
`duplicate` and `zero-mode` to see how multiple bindings compete. In
`standalone-40` the notification runs independently of the import.

```powershell
$ref = "Neverlose/research-tools/text-setting-import/reference"
Select-String -Path "$ref/inputs.txt","$ref/phases.txt","$ref/events.tsv" -Pattern '^last-busy\s'
```

| Group | Cases | What varies |
| --- | ---: | --- |
| `value-*` | 18 | Missing, equal, changed, empty, embedded NUL, 600 bytes, Boolean, integer and null, each with and without an override |
| `child-*` | 16 | Four pointer masks crossed with four field masks |
| `gate-*` | 8 | Suppression, listener presence and initial dirty state while a child sets an override |
| Named edge cases | 16 | Duplicate ranks, filtered keys, collection order and growth, direct notification and previous state |
| `pair-000` through `pair-511` | 512 | Two modes, two activity states and four ranks (−1, 0, 1, 2) for each of two bindings, with and without an override |

The saved reference contains 472 child and listener snapshots. The
intermediate observations include 131 ranked writes, 262 zero-mode writes,
562 manager updates, 563 entries to `+40`, one temporary zero-mode write
inside `+40` and 563 suppression checks. The [evidence report](../README.md)
explains the original isolated capture and the limits of this comparison.

## Reading the files

Every row starts with a case ID. Strings start with `s` followed by pairs
of lowercase hex digits. A bare `s` means empty, while `-` means the
override is absent. Lists start with `i` and use `1` for this control and
`2` for a peer. A bare `i` is an empty list. The initial text is `stored`,
the default is `default` and the owner token is 77. An entry override
contains `override-heap-test`.

- [inputs.txt](inputs.txt) uses
  `id value over children fields suppressed listener dirty imported prior members owners direct reoverride count`
  followed by `count` groups of `key mode show active old new rank`.
  Values can also be `missing`, `null`, `bool` (true) or `num` (42).
  Bits 1 and 2 select `+78` and `+74`. `prior` seeds old records, `direct`
  enters `+40` alone and `reoverride` makes the `+74` child install
  `from-child` after its own snapshot. Rows are in traversal order with
  defaults filled in for missing fields.
- [expect.txt](expect.txt) contains child (`78`, `74`) and listener (`notify`)
  snapshots, then an `ok` or `error` snapshot. Each uses
  `tag stored default override owner imported dirty count members owners flag51`.
  Final binding records use `B key mode show active rank flag14 field18_bits new old`.
  Mode and rank are unsigned 32-bit patterns.
- [phases.txt](phases.txt) stores `stage stored override` triples. `ranked`
  and `zero` mark writes before clearing record flags. `sync` precedes the
  manager update. `slot40` marks entry, `zero40` a temporary write and
  `gate` the point after restoring the snapshot. A failed value conversion
  leaves only the case ID.
- [events.tsv](events.tsv) records the original landmarks, lock calls,
  remaining capacity, error ID and last observed control write as
  `VA:offset:width-in-bytes`. Here `slot40` marks the call site and
  `entry40` marks entry. `return` means a parent return. `throw302`
  identifies the string conversion error site.

## Ten additional observations

[supplement.tsv](supplement.tsv) records separate probes outside the 570
replays. A null collection returned with zero rows. A scalar string in its
place raised error 305 after clearing the previous rows. A string key in
the second row raised 302 after the first row had been appended. A Boolean
new-text field raised 302 after its row had been added. None of the three
errors reached the manager update.

The other six probes cover duplicate membership, long old strings in both
passes, a child override at the manager update, a suppressed direct call
with two temporary writes and identical stored, default, input and old
text. The verifier only compares the main set.
