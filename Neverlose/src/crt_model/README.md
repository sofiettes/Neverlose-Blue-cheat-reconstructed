# Offline C runtime model

I use this model to test how individual C runtime operations change registers,
flags, memory and the caller's stack. Inputs come from a fixture. The model
treats addresses as 32-bit identifiers in that fixture. It never jumps to a
recorded address or opens a real file for the simulated stream.

## Follow one write

1. [The synthetic test](../../tests/crt_model_tests.cpp) creates one stream,
   a guarded buffer and a caller stack. Its external service methods throw if
   the model requests an unexpected operation.
2. [The dispatcher](locale/names.cpp) maps the entry identifier to
   `stream_byte` or `stream_unit`. The latter handles a two-byte unit.
3. [Buffered output](streams/streamout.cpp) updates the remaining count before
   testing its sign. An exact fit leaves zero and writes successfully. A
   negative count transfers control to the [exhaustion path](streams/streamflush.cpp).
4. The exhaustion path checks the stream mode. A stream without output or
   update permission records error 9. A full string stream records error 34.
   The fixture verifies the error bit, cursor and guard bytes, then checks the
   return register, caller arguments and restored frame.

The test covers ten byte and wide cases, including count wraparound. It does
not simulate a successful external device write.

## Source map

| Area | Start here | What to look for |
| --- | --- | --- |
| Execution state | [integer.hpp](include/integer.hpp), [names.hpp](include/names.hpp) | Checked register and memory access, source selection and call boundaries |
| Context | [context](context/) | Storage lifetime, cleanup and nested call dispatch |
| Locales | [locale](locale/) | Names, category changes, expansion, lookup and legacy callbacks |
| String operations | [text](text/), [encoding](encoding/) | Comparisons, scanning, Unicode and multibyte conversion |
| Environment | [environment](environment/) | Table construction, copying and updates |
| Memory | [storage](storage/) | Move, fill and resize operations |
| Numeric conversion | [numbers](numbers/) | Integer parsing, division and formatting |
| Calendar | [time](time/) | Local and UTC conversion, daylight transitions and time zone state |
| Streams | [streams](streams/) | Input, pushback, output and buffer exhaustion |

## Build and evidence

Use the [Win32 commands](../../BUILDING.md#offline-crt-tests) to build
`fc_crt_model_tests`. The model and the separate math reporter tests share
the context operations. Each supplies its own dispatcher, so the two tests
link separate executables. The [build file](CMakeLists.txt) lists the sources
explicitly. Two observer adapters include their implementation locally to
keep trace callbacks confined to the calling translation unit.

The [progress tables](../../research-tools/crt-progress/README.md) count
locations across the broader research inventory. The [validation notes](../../VALIDATION.md#offline-crt-publication)
distinguish the tests in this checkout from a larger local comparison. Missing
service implementations remain explicit dependencies. Passing a finite case
does not establish native integration or complete runtime compatibility.
