# Native interface adapter

`NativeRuntime` supplies the `GameRuntime` used by `GameBindings`. It acquires
the exported `VClient018`, `VEngineClient014` and `VClientEntityList003`
interfaces from modules already loaded in the current process. It does not
load a game, install callbacks, change virtual tables or modify native code.
The host serializes access on the game thread and owns callback lifetime.

## Supported module layout

The adapter checks the 32-bit module headers and the relevant interface
function addresses before using the bindings. These are compatibility checks
for the supplied build, without a claim about module trust or authenticity.

| Module | Timestamp | SizeOfImage | Static file SHA-256 |
| --- | --- | --- | --- |
| `client.dll` | `65272025` | `05509000` | `183d42fac8a4ecc24dc02edf5f09122f37fe9e7533ca093a867718b25cfdeb03` |
| `engine.dll` | `64ee7e86` | `039C0000` | `bcca98731eab8b72d1ef34fa5fe420f26ac98e8dd1d91698171d0ecd9935faa6` |

The following ordinary interface entries were identified through the modules'
static type metadata and bounded inspection of their normal interface code.
Their containing modules supply the load base for each RVA.

| Interface | Slot | Function RVA | Binding |
| --- | --- | --- | --- |
| `VClient018` | 8 | `00260A50` | Class-list getter |
| `VEngineClient014` | 12 | `000B6800` | Local-player index getter |
| `VEngineClient014` | 18 | `000B6940` | Camera getter |
| `VEngineClient014` | 19 | `000B69A0` | Camera setter |
| `VClientEntityList003` | 3 | `0026D970` | Entity by index |
| `VClientEntityList003` | 4 | `0026DA50` | Entity by complete handle |
| `CInput` | 32 | `002F8940` | Third-person state for local split-screen slot 0 |

The entity-list calling convention agrees with the
[CS:GO SDK entity interface](https://raw.githubusercontent.com/alliedmodders/hl2sdk/csgo/public/icliententitylist.h).
The camera methods use a three-float angle reference. Their standard native
calls and validation remain intact. The getter seeds its output with NaNs and
requires every component to be written and finite. The setter verifies a normal
getter readback within 0.001 degrees, allowing equivalent wrapped yaw. A failed
call returns failure. The adapter does not spoof its caller or bypass native
checks.

## Additional supplied bindings

The supplied `events_extended.lua` describes the input and client-mode
acquisition expressions. The actual plain client entries agree with those
expressions. Client slot 16 starts with an absolute `A1` operand that identifies
the input object. Client slot 10 contains the absolute pointer-cell operand
for client mode. Both function addresses and instruction prefixes are checked.

The third-person getter takes one integer split-screen argument and cleans
that argument from its stack. This installed-client convention differs from
older Source SDK declarations that omit the argument.

Ordinary initialized data-map descriptors establish movement type as a byte
at `0x25C` and absolute velocity as a vector at `0x94`. The latter also matches
the original supplied Straight Throw script. These offsets are used only with
the supported client layout. Remaining receive properties are resolved by name
through `GameBindings`.

Weapon-system acquisition checks the pattern supplied by `csgo_weapons.lua`
and the receiving object at each call site. All seven matches in the supported
client pass the address of the weapon system directly. Its first word is the
virtual table. The first SuperToss test build treated that table as another
object and failed initialization. The corrected lookup requires the same
receiver throughout, a valid table and a slot 2 getter in the client module.
Missing or conflicting data returns a distinct error for the host log.

## Failure and verification

The host must check `Initialize`, `Ready` and `Failure`. An unsupported or
unloaded module, unavailable interface or missing receive property leaves the
adapter inactive. Interface objects are not exposed through its accessors
until initialization succeeds. Native memory reads and interface calls contain
access faults and report failure.

The playable prediction adapter needs no temporary camera writes. A host
using the optional model adapter handles a failed camera write by consuming
`CancelPresentation()` without a new camera observation. That returns the
saved camera instead of subtracting an offset that may never have been applied.

MSVC Win32 compilation passes with warnings treated as errors. The isolated
`native_runtime_tests.cpp` checks the direct receiver, duplicate and conflicting
references, invalid metadata, unavailable modules and unchanged output on
failure without loading or executing original modules. The host test also
supports checking the native prediction layout against a supplied core data
file. Live prediction and callback installation remain integration checks.
