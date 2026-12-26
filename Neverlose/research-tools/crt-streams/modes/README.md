# Parsing file modes in C++20

[The header](modes.hpp) parses a span of unsigned 8-bit or 16-bit code units. The first zero ends the mode. Reaching the end of the span has the same effect. The code only computes flags and records validation outcomes. It opens no files.

[Build all examples and run the tests](../README.md#build-and-test) from the parent directory.

## Running the parser

Run [mode_cli](main.cpp) with one decimal input per line. The first three fields are the width in bytes, default stream flags and initial error. Any further fields are individual code units. Supply unsigned 32-bit words. Width must be 1 or 2, and each unit must fit that width.

~~~text
1 2048 7 114 43 98
2 2048 7 119 120 120
1 2048 7 114 98 116
2 2048 7
~~~

The output fields are open flags, stream flags, validity, invalid-argument event and final error. Boolean values are 0 or 1.

~~~text
32770 4 1 0 7
1793 2 1 0 7
32768 1 0 1 22
0 2048 0 1 22
~~~

The first row means r+b. The second repeats x in a write mode. The third requests both binary and text and retains the binary bit on rejection. The last row has no mode units, so the supplied default stream flags survive. A malformed input record stops the program with status 2. A rejected file mode produces a normal output row.

## What happens when a modifier fails?

For `rbt`, the parser accepts the binary flag and then rejects the conflicting
text flag. The result still holds open flags `0x8000` and stream flags `0x01`. Check `valid`
before using the returned flags. The [opening tests](../opening/tests.cpp)
check partially parsed modes in both widths.

The update helper records the first `+` before it checks whether the update
bit is already set. Calling it directly with that bit set rejects the request
and consumes the first attempt. The [self-test](main.cpp) clears the bit and
checks that the helper still rejects a retry. Normal mode strings cannot
supply this combination of initial flags and a fresh helper.

## Interpreting the flags

The model skips ordinary spaces. A leading r, w or a assigns the base flags and overwrites the initial stream setting. A plus sign changes the stream to update mode. The option families below apply in input order.

| Options | Effect and repetition |
| --- | --- |
| b or t | Binary or text. Only one member may occur once. |
| c or n | Sets or clears stream bit 0x800. The pair shares one occurrence. |
| S or R | Sequential or random access. The pair shares one occurrence. |
| D and T | Independent bits 0x40 and 0x1000. Each may occur once. |
| N | Sets 0x80. Repetition is accepted. |
| x | Requires the 0x200 bit set by the `w` mode. Repetition is accepted. |

## Checking an encoding

The parser reads a comma, the lowercase tag `ccs`, an equals sign and a name.
Spaces can separate the parts. The tag must match exactly. For names, the
parser folds ASCII letters to uppercase and keeps other units intact.

| Token | Code units | Open flag |
| --- | ---: | ---: |
| `ccs` | 3 | None |
| `UTF-8` | 5 | `0x40000` |
| `UTF-16LE` | 8 | `0x20000` |
| `UNICODE` | 7 | `0x10000` |

For `r,ccs=UTF-8X`, the parser recognizes the five units of `UTF-8`
and sets `0x40000`. It then rejects the trailing `X` with error 22.
The [opening tests](../opening/tests.cpp) check that this mode never
reaches the descriptor service. A zero in place of the `X` ends the mode
successfully, even when other data follows.

The [encoding tests](encoding_tests.cpp) cover all 168 capitalization
variants in both widths, every shorter prefix of the names and every possible
single trailing byte or 16-bit unit after `UNICODE`. Only zero and ordinary
space are accepted there. A wide `0x0100` still counts as data.

The portable parser checks equality within the supplied span. It does
not reproduce the instruction-level helper's wider reads or the signed
difference returned by a wide comparison.

The model covers ordinary returns and the default ASCII comparison behavior. Alternate locale mappings, null pointers, invalid memory, callback side effects and non-returning error handlers are outside its scope.
