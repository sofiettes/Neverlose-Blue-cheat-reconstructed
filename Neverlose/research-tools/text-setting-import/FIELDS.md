# Where text setting imports stop

A binding can be visible before the reader finishes decoding it. A bad key
stops the reader before it adds a row. A bad new string stops it just after
it adds the row, while the key is still zero. Both conversions report 302.

I use [`import_fields`](../../include/fc/text_setting_fields.hpp) to check
these intermediate states with synthetic JSON. The [typed import](README.md)
already receives decoded bindings. Both use the same code to clear the
old collection, normalize keys, restore text and notify listeners.

## Reading a partial result

[`FieldResult`](../../include/fc/text_setting_fields.hpp) reports the stop
reason, field, zero-based element index and number of completed bindings.
The index counts skipped elements too. Outside the collection it is absent.
`Control::bindings.size()` counts all visible rows, including a partial row
or old bindings left intact by an early failure.

In these [reference cases](../../tests/text_setting_fields.jsonl), the
first binding completes and the second fails. All three have element index 1
and one completed binding.

| Case | Visible rows | State of the second binding at the error |
| --- | ---: | --- |
| `second-key` | 1 | No second row |
| `second-new_value` | 2 | Empty strings, key zero and `+18` still zero |
| `second-rank` | 2 | Raw key 16, active, old text `previous` and `+18` set to 1.0 |

The first binding still holds `unconsumed`. The stored text remains `next`
and the child override remains `from-child`. The error stops the import
before it restores binding values, updates the manager or enters `+40`.

## Conversion order

The [reader](../../src/text_setting_fields.cpp) takes a JSON object whose
member names are unsigned decimal strings. The tables use hexadecimal
identifiers and offsets to match the [reference image](../../recovered/PROVENANCE.json).
Keep the input document immutable during callbacks.

1. Read the text field `108D5742`. A present non-string stops with 302
   before either child runs. The previous bindings survive. If an override
   was present, the last control write clears `+EC` at `41AC86B4`.
2. Call child `+78` with `F16D73E6`, then child `+74` with `0F3D3244`.
   Each needs a field and a callback. The first child can change which
   callbacks run next. Set `+7F` after both checks at `41BBA2D1`.
3. Clear old bindings before looking up `0F27D695`. A missing, null or
   empty collection yields zero rows. Arrays follow index order. Object
   values follow key order, so `"10"` precedes `"2"` in `object-order`.
4. A non-object element stops with 305. Convert key `0B88878E` first.
   A wrong type stops with 302. A signed key of zero or less skips the
   rest of that element. For a positive key, append a zeroed row with
   empty strings before entering the reader at `41AC3410`.

| Site | Operation in the new row |
| --- | --- |
| `41AC3476` | Read new string `0B7E3EB1` into `+1C`. |
| `41AC3532–3540` | Store the raw key in `+00`. The model reuses the value from the immutable document. |
| `41AC35AE–35BC` | Read integer mode `7C9ABA4A` into `+08`. |
| `41AC362D–3639` | Read Boolean display flag `C51DDBCB` into `+0C`. |
| `41AC3677` | Set `+18` to 1.0. |
| `41AC37B0–37B9` | Read optional Boolean activity flag `551B59DC` into `+04`. |
| `41AC38EA` | Read optional old string `6774C646` into `+34`. |
| `41AC3A25–3A30` | Read optional integer rank `8F049009` into `+10`. |
| `41AC3A35` | Map keys 16, 17 and 18 to 160, 162 and 164 respectively. Count the row as complete. |

The integer reader converts Booleans to 0 or 1, keeps the low 32 bits of
integer inputs and truncates floating-point inputs toward zero. It uses
`INT32_MIN` for out-of-range results under the captured masked x86 behavior.
Boolean fields require a Boolean. A present null fails conversion even
when omitting that optional field would succeed.

The model returns `unsupported` for a non-object root or a missing required
field. The observations do not establish a native error code for those
cases. After every row succeeds, the reader follows the
[ordinary completion sequence](README.md#how-bindings-change-the-result).

## Reference cases

Run the [text setting tests](../../BUILDING.md#text-setting-import) to
compare the [C++ fixture](../../tests/text_setting_fields_tests.cpp)
against 60 distinct pairs of starting states and input documents. The
saved results include 18 returns, 34 type errors (302) and 8 non-object
elements (305). Of the
42 errors, six occur in the main text, 12 at the element or key, and 24
after insertion. The fixture checks the stop details, control and manager
state, visible rows, 107 callback snapshots and 65 intermediate observations.

The [event table](reference/field-events.tsv) records the same 60 cases.
It includes the parent exception state at the throw, the row reader state
at conversion, growth calls and the last observed control write. Dashes
indicate absent or unsampled values. Fifteen cases entered the growth
helper, including 13 that stopped at an error. The
[Python checks](../../tools/tests/test_text_setting_fields.py) verify the
file digests, reject duplicate inputs and compare each row with the recorded
stop, binding counts and callback and checkpoint order.

Ten additional C++ cases check unsupported inputs, exceptions from
callbacks, child field presence and changes to callback registrations.
The [570-case typed replay](reference/README.md) remains separate.

## Evidence limits

The reference run used Unicorn 2.1.4 with synthetic objects, memory services,
locks, callbacks and exception construction. Codes 302 and 305 identify
arguments to exception construction. The capture ends at the throw call.
It leaves the state after unwinding unknown.

The parent unwind map at `4221AF6C` points to temporary string cleanup
and release of the `+8C` lock. The row reader map at `4221AB14` also
describes temporary string cleanup. The inspected entries show no restoration
of prior bindings. An outstanding lock at the throw does not establish a leak.

Export, reset and teardown use both child pointers. The listener at `+134`
can be absent. When present it receives the address of the stored string
after the dirty flag is set. The exact child types, listener implementation
and any Lua dispatch remain unverified.
