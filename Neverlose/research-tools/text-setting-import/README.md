# Text settings after the value read

An import can change the stored text even when the document omits the text
field. The control rebuilds its **key bindings**, then restores old values
from active bindings. An unchanged string can still reach a listener.

I checked all 13 baseline file hashes against `d25ac41` before integrating
the [offline model](../../src/text_setting_import.cpp) and
[synthetic replay](reference/README.md). The existing
[value reader](../../recovered/ui-controls/text_setting.hpp) already clears
the incoming override and handles missing, valid and mistyped values.
The [typed interface](../../include/fc/text_setting_import.hpp) takes
bindings in traversal order and continues from that read. I use the
[field reader](FIELDS.md) to check which changes survive up to a failed
conversion in a synthetic JSON document. Both entry points share the same
rebuild and notification logic. The `FCFG/1` reader and export code stay
unchanged.

## Why the intermediate values matter

In `last-busy`, the document supplies `next`. The second child sets an
override, then a binding restores `old`. Looking only at the return value
would miss an early clear of the override. I use the
[recorded phases](reference/phases.txt) to check its lifetime.

| Observation | Stored text | Override |
| --- | --- | --- |
| Entry to child `+74` | `next` | Absent |
| After the binding writes its old value | `old` | `from-child` |
| Before updating the manager | `old` | `from-child` |
| Entry to notification slot `+40` | `old` | `from-child` |
| Before testing suppression | `old` | Absent |

Suppression blocks the listener in this case. The recovered reader clears
overrides as part of a silent assignment, so the model saves and restores
the child's override before recording each binding write. That also preserves
an override containing an empty string. The [import tests](../../tests/text_setting_import_tests.cpp)
check both cases.

## Which text reaches the listener?

Assume the control stores `S`, the default is `D`, the children leave the
control alone and no binding restores text. With a listener present and
suppression off, each successful import calls the listener once. It gets a
reference to the stored string. The default stays `D` and clearing the
override leaves its owner token intact.

| Input | Without an override | With an override | Next step |
| --- | --- | --- | --- |
| Missing | Keep `S` | Clear override, keep `S` | Continue to children |
| Same string | Assign `S` | Clear override, assign `S` | Continue to children |
| New string, including empty | Assign new value | Clear override, assign new value | Continue to children |
| Boolean, integer or null | No control write | Last control write clears `+EC` at `41AC86B4` | Stop at the type error |

On a text type error the previous bindings, manager entries and flags `+7E` and
`+7F` survive up to the throw. A malformed field *inside* a binding can fail
later, after the control has already discarded old records. The
[additional observations](reference/supplement.tsv) stop at the error.
They establish no rollback guarantee.

## How bindings change the result

1. **Call children in order.** The helper checks `+78` and then `+74`.
   Each needs a child pointer and a matching field. Children see the text
   after the read and the previous bindings. A repeated import can already
   have `+7F` set. After both checks, the helper sets `+7F` even if neither
   child ran.
2. **Replace the collection.** Clear the previous records while keeping the
   allocation. An absent or empty collection leaves zero rows. Accept only
   positive signed keys. Remap keys 16, 17 and 18 to 160, 162 and 164
   respectively. Preserve traversal order and duplicate rows.
3. **Restore ranked bindings.** For `N` accepted rows, scan from rank
   `N−1` down to zero. At each rank take the first active row with nonzero
   mode. Its old text becomes the stored value. In `duplicate`, `upper`
   wins first, then `first`. The other row at rank zero remains active.
4. **Restore zero-mode bindings.** Process every active zero-mode row in
   forward order, regardless of rank. In `zero-mode` the document omits
   the value and the stored text goes from `ranked` to `earlier` to
   `last\0text`, which contains an embedded zero byte. Both passes clear
   the consumed row's activity, rank and `+14` flag while retaining its strings.
5. **Update the manager.** Any remaining rows count, including inactive
   ones. Add the control if absent and set manager `+51`. Existing duplicate
   memberships survive. With zero rows, remove every membership for this
   control and its associated manager rows. Other owners keep their rows.
   Clear `+51` when the member list becomes empty.
6. **Enter slot `+40`.** Clear any fresh override, save the stored text,
   process active zero-mode rows again, then restore the saved text.
   The record edits persist. The direct `standalone-40` case visits
   `stored → preexisting0 → stored`. If `+60` suppresses notification,
   the previous dirty bit survives. Otherwise `+58` sets `+7E` even with
   no listener. A listener at `+134` receives the stored string.

## Evidence for the field interpretation

The supplied report identifies the [October 22 image record](../../recovered/PROVENANCE.json)
at base `0x412A0000`, length 55,578,624 bytes and SHA-256
`682ce73b371349f87da6fd9365f8550e240dcdb97951e80445e70286275ad96e`.
The reported static analysis used Capstone 5.0.7. The following addresses
and offsets are hexadecimal. The table at `420E9AE4` associates `+20`
with `41AC8620`, `+40` with `41A92CD0`, `+B4` with `41A98690` and `+B8`
with `41A78450`.

| Address or call | Observed operation |
| --- | --- |
| `41AC8652–86B4` | Test the override at `+EC`. If present, release storage as needed, reset the length, capacity (15) and first byte, then clear the presence byte. Owner `+F0` survives. |
| `41AC86C3 → +B8` | `41A78598 → 412CA600` requires tag 3 at `412CA630`. A mismatch passes error 302 at `412CA687` and throws at `412CA69E`. |
| `41AC86C9 / 41AC86CC → 41BBA080` | For object fields `F16D73E6` and `0F3D3244`, dispatch the corresponding child at `41BBA1B6` and `41BBA2CE`. Set `+7F` at `41BBA2D1`. |
| `41AC86DB / 41AC8711–8726` | Lock at `+8C`. Walk `[+80,+84)` by `4C`. `41AA8380` destroys each pair of strings. Reset the end pointer and keep the allocation limit `+88`. |
| `41AC8740 / 41AC884A / 41AC8A1B` | Look up `0F27D695` after clearing. Traverse array elements or object values. Missing and empty paths join at `41AC885B`. |
| `41AC8BC4 / 41AC8C0A–0C / 41AC8CAC` | Convert and filter the key, append in place at `41AC8C79–7C` or grow at `41AC8C9B`, then call `41AC3410` to fill the row. |
| `41AC885B / 41AC88DC / 41AC897F` | The two passes copy row `+34` to control `+BC` and clear row fields `+04/+10/+14`. |
| `41AC89E8 / 41AC89F9 → 412BA020` | Release the rebuild lock. Reacquire it briefly to check collection size, release it and select `41B93450` for registration or `41B93130` for removal. |
| `41AC8A02 → 41A92CD0` | Snapshot at `41A92D68`, lock at `41A92E1D`, process zero-mode rows, unlock at `41A92EFB` and restore the snapshot at `41A92F03–61`. |
| `41A92F75 → 41BBBE50` | Check `+60`. If clear, `41BBBE59` dispatches `+58 → 41ACA2D0`. |
| `41ACA2D2 / 41ACA2E8 / 41AC8A18` | Set `+7E` and call the optional listener's `+08` with `this+BC`. The parent returns with `ret 4`. |

The old header refers to history. The paired export path supports interpreting
these `0x4C` rows as **key bindings**. After calling `+B4` at `41A9F05E`,
it uses the same range, stride (`41A9F120`) and field (`41A9F136`) and
passes a row to `41A7BA60` at `41A9F16A`. The reader and writer agree on
the following fields. The modifier mapping at `41AC3A35 → 41BBB010` is
consistent with left Shift, Ctrl and Alt.

| Row offset | Meaning in the model |
| --- | --- |
| `+00 / +04 / +08 / +0C` | Key, active flag, mode, display flag |
| `+10 / +14 / +18` | Rank, byte reset to zero, float initialized to 1.0 |
| `+1C / +34` | New and old text |

The manager's member list occupies `+14/+18/+1C`. Its separate `0x5C` rows
identify owners at `+18`. Text slot `+44 → 412A5C10` returns true, enabling
row removal. Default capture at `+A8 → 41AA0C40` updates `+F4` separately.
Export reads the stored value at `41A9875F`.

`412BC730` produces unsigned decimal field strings. Candidate names match
these constants under additive DJB2 with seed 5381 and 32-bit wrap.

| Candidate | Constant | Candidate | Constant |
| --- | --- | --- | --- |
| `value` | `108D5742` | `binds` | `0F27D695` |
| `key` | `0B88878E` | `mode` | `7C9ABA4A` |
| `show_in_binds` | `C51DDBCB` | `is_active` | `551B59DC` |
| `new_val` | `0B7E3EB1` | `old_val` | `6774C646` |
| `color` | `0F3D3244` | | |

Original names and child types remain uncertain. I use `rank` (`8F049009`),
`imported`, `dirty` and `suppressed` as descriptive labels. The meaning of
`F16D73E6` and the listener's implementation remain open.

## What I verified

I ran the [typed import, replay, value and foundation tests](../../BUILDING.md#text-setting-import)
in Win32 Debug and Release with Visual Studio 2022. Each configuration
passed 289 import checks, 30 original value checks and 145 configuration
and lifecycle checks, including 100 mock lifecycles. The library also built
in Release with testing disabled.

The [replay](reference/README.md) matched all 570 cases and 2,082 intermediate
observations in each build. Both runs use the same inputs.

| Reference outcome | Cases | Breakdown |
| --- | ---: | --- |
| Ordinary return | 562 | 521 took the registration path and 41 took the removal path. The gate suppressed 261 notifications, marked 130 controls without a listener and called 171 listeners. |
| Value type error | 7 | Four cleared an override. Three made no control write. |
| Direct `+40` | 1 | One listener call outside the parent import. |

The original capture used Unicorn 2.1.4 on selected 32-bit
x86 paths using synthetic controls and records. The fixture supplied
allocation, memory operations, locks, child and listener callbacks and
exception construction. All 562 ordinary returns recorded paired locks in
the order control, control, manager, control. Children and listeners ran
outside those simulated locks.

I compared the C++ output with the saved observations. I did not repeat the
original capture. These checks cover values and ordering at selected points.
The [field tests](FIELDS.md#reference-cases) cover malformed bindings
separately. Native object layout, locking, callback reentrancy and exception
cleanup remain unverified. The model stays separate from the playable runtime.
