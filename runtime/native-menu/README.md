# Native SuperToss

This component adds a default-off typed native `SuperToss` bool under
`Miscellaneous / Main / Movement`. It uses the actual menu constructors and
value rules supplied with the local FemboyLose project. The switch can gate the
existing `fc::calculate_straight_throw` calculation.

The switch owns a native options collection like Direct Shot. Its only
child is the Correction strength slider. The native menu handles the
cog, popup, focus and placement. The slider and local persistence are in
`strength_ui.hpp`. The command and preview sample an in-memory percentage,
defaulting to 100.

The supplied project's menu lifecycle and playable host now include this
feature. `setup_hooks.cpp` starts the command and held-grenade prediction
adapters before the original core entry point runs. The playable host gives
the native predictor a local copy of the corrected launch angle. The host
leaves the global camera, grenade drawing and collision physics alone.
It leaves commands intact while carrying or priming the grenade and changes
aim only during a scheduled release.

A Win32 Release DLL builds from the supplied FemboyLose tree. Its embedded
`nl.bin` matches the existing installed core. Debug and Release pass the nine
isolated test suites. Live trajectory alignment still requires testing.
See [PLAYABLE_BUILD.md](PLAYABLE_BUILD.md) for the build and runtime details.

`supertoss_callbacks.hpp` supplies the optional command and presentation state
handling described in [CALLBACKS.md](CALLBACKS.md). Its isolated tests cover
immediate release, camera restoration, current mouse input and context changes.
The native predictor and release command share the same range calculation.
It uses horizontal movement samples from commands, so extra render frames
cannot change the result. During alternating strafes the solver makes a
small physical elevation adjustment with fixed throw power. Both held
preview passes follow the same side of an alternating strafe so the arc
and first bounce stay together. The release uses its own movement sample.
See the playable build notes for the limits on underhand correction.

`game_bindings.hpp` adds a snapshot reader for named receive properties and
the supplied weapon-info layout. [GAME_BINDINGS.md](GAME_BINDINGS.md) describes
the runtime functions and verified entity layout that the host must supply.
`native_runtime.cpp` supplies its exported game interfaces and verified layout.
`native_host.cpp` registers the command and prediction callbacks through the
supplied host installer. A missing prediction callback retains the original line.
Valid commands still use the current player and grenade data.

## Source provenance

The following user-supplied headers were copied byte-for-byte from
the supplied project's `FemboyLose-main/neverlose` directory.

| File | SHA-256 |
| --- | --- |
| `supplied/nl_imgui.h` | `193c626abbf07bbe318c3efb460f16eb50d0ee3086c33063b67c108579d7b9a4` |
| `supplied/nl_menu.h` | `e1288d28282fa122b57e45d55979e67a7f461215c9974fe7422469849e624421` |
| `supplied/nl_controls.h` | `11be4d14315655f1556d86ca3a0e27b183b07125277eae77e6c8ac8254da3665` |

Their native addresses and ABI belong to the exact x86 image described by the
supplied `menu-explorer.html`. Source tests substitute the headers' runtime
function pointers. They do not execute the original image.

## Existing host lifecycle

The supplied project's existing `ragebot_controls.cpp` sidebar lifecycle now
includes this component. Each `RootControls` owns a
`nl_supertoss::SuperTossControls` instance. The Visual Studio project compiles
the component from its `supertoss` subdirectory.

1. In `RegisterUnlocked(root)`, after validating the existing native sidebar,
   call `supertoss.Register(root)` while holding the existing exclusive lifetime
   lock. A repeated call for the same owned root succeeds without another row.
   Registration fails when its parent path is absent, belongs to another
   parent, or already contains a setting with the same hash from another owner.
   A failed native constructor registration releases its new allocation.
2. Before native sidebar destruction and in registration rollback,
   call `supertoss.Destroy(root)` under the same lock. Call this from the start
   of the existing `ReleaseUnlocked(root)` so temporary configuration roots
   and failed partial roots receive the same cleanup. Existing movement items
   are retained in order.
3. In the existing localization callback, pass the hash to
   `SuperTossControls::Text(hash)`. A non-null result can use the existing
   native string helper. A null result continues to the original localization
   path.
4. The added `ragebot_controls::SuperToss()` getter reads only the fully
   registered published sidebar under the existing shared lock. Temporary
   configuration sidebars have their own values. The host applies the throw
   calculation to an original command snapshot only when the switch is enabled.

The component does not install another sidebar hook or add interception code.
It leaves synchronization and root publication with the host's existing owner.
Native access faults require the host's existing registration exception
handling. `Destroy(root)` must run while the native root and its parent nodes
are still alive.

## Isolated Win32 tests

From the repository root with Visual Studio CMake on the command path,

```powershell
cmake -S runtime/native-menu -B Neverlose/build/supertoss-menu-x86 -G "Visual Studio 17 2022" -A Win32
cmake --build Neverlose/build/supertoss-menu-x86 --config Release
ctest --test-dir Neverlose/build/supertoss-menu-x86 -C Release --output-on-failure --no-tests=error
```

The tests verify native constructor arguments, default-off state, stored and
override values, independent temporary roots, duplicate registration, conflicts
with another owner, unchanged unrelated items, failure rollback and teardown.
A final test gates the actual throw calculation with the native bool and checks
that stationary lineup and camera values are preserved. Debug and Release pass
187 checks with MSVC 19.44, Win32 and Windows SDK 10.0.26100.0.
