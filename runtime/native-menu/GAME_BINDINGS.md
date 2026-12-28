# Source snapshot bindings

`GameBindings` reads a `StraightThrowInput` snapshot through a host-supplied
`GameRuntime`. It resolves player life state, health, active weapon, item
definition, grenade strength and scheduled throw time by property name. Nested
table offsets are accumulated. The weapon handle, including its serial bits,
is retained as the snapshot's weapon identity.

Weapon information is read through the host's information getter. The weapon
type at `+0xC8` and throw velocity at `+0x114` come from the supplied
`csgo_weapons.lua` definition of `CCSWeaponInfo_t`. Type 9 identifies a grenade.
The reader does not replace missing weapon data with a constant throw speed.
The host reads `DT_BaseCSGrenade.m_fThrowTime` as a finite float. A zero
timer permits prediction while leaving the movement command unchanged.
Only a positive timer enables the release correction.

The held preview uses `m_fFlags` to detect airborne movement. Missing or
unreadable flags disable air smoothing for that snapshot. The release
calculation remains available.

The metadata declarations describe the x86 receive-table layout in the
[CS:GO SDK receive-property header](https://raw.githubusercontent.com/alliedmodders/hl2sdk/csgo/public/dt_recv.h)
and [client-class header](https://raw.githubusercontent.com/alliedmodders/hl2sdk/csgo/public/client_class.h).
Compile-time checks cover their size and relevant field positions.

## Host requirements

The host must supply its established class-list, local-player, entity lookup,
weapon-info, memory-read and camera functions. There is no `nativeDefault`
resolver or live callback registration in this component. It does not choose
virtual indices, scan code, create hooks or attach to a game process.

`EntityLayout` must supply established movement-type and absolute-velocity
offsets for that host. Missing layout fields prevent initialization. The
component does not derive movement type from an adjacent receive property.
Native camera and third-person readers are required. An unavailable reader
returns failure and leaves output arguments untouched. Snapshot acquisition
does not write camera angles.

The reader expects the host's interface calls to execute on the game thread
while their objects and metadata remain alive. The memory-read callback must
contain native access faults and report failure. The reader bounds metadata
traversal and rejects missing properties, invalid counts, negative offsets and
inaccessible memory. `Reset()` discards all cached offsets and callbacks.

The installed host requests a command-only snapshot for the throw calculation.
It uses the original command angles as the neutral camera and skips both
presentation getters. A trajectory request uses the same read mode with the
predictor's raw input angles. The host checks player and weapon identity
against the command before modifying the prediction. Both initialization and
snapshot reads can return a failure reason, which is cleared on success.

## Verification

`native_bindings.supertoss` passes 122 checks in Win32 Debug and Release with
MSVC warnings treated as errors. Tests cover nested metadata, actual sampled
weapon speed, snapshot identity, stationary camera reads, dead/noclip states,
invalid or stale weapons, missing third-person state, unreadable memory,
throw scheduling and clearing, nonfinite values, metadata cycles,
initialization recovery and reset.
