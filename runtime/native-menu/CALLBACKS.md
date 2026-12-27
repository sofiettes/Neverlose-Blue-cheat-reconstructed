# SuperToss callback state

This document covers the optional model preview. The current playable build
passes launch angles directly to native grenade prediction. See
[PLAYABLE_BUILD.md](PLAYABLE_BUILD.md) for its lifecycle and verification.

`SuperTossCallbacks` supplies source-level command and presentation behavior.
It uses the actual throw solver and preview filter. It has no process access,
game hooks, native entity reader or binary installation behavior. Connecting
these methods to a particular native game callback remains the host's work.

The host serializes all access. `CallbackContext` contains the enabled switch
and stable session, player and weapon identities. Any identity change resets
presentation smoothing. Invalid snapshots and disabling reset it as well.
Third person retains immediate command correction and has no model preview.

Before a new original command callback, snapshot read or identity transition,
the host consumes `CancelPresentation` and restores any camera it returns.
This must happen before the next original command could use a temporary model
angle as player input. Once restored, `Command(input, context)` returns the
stateless solver result immediately. The host applies its command and movement
once to that original input. Rendering never delays release.

For presentation, restore any pending camera first, read the current player
camera, then call `BeginPresentation`. A returned patch contains a temporary
model orientation relative to that current camera. Mouse turns remain
immediate. The host applies the model orientation and subsequently consumes
`FinishPresentation` after the original view callback. Its returned view removes
only the model offset, preserving native recoil and other additive view effects.
The returned camera ends the temporary model orientation. Repeated timestamps
do not advance the filter.

If the original view callback is skipped, consume `CancelPresentation` before
the next command or frame. In the same context, passing the current engine
camera preserves any fresh mouse changes by removing only the known model
offset. If no current observation is available, the no-argument call returns
the original saved camera. `Reset` also returns any outstanding restoration.
No method silently drops that obligation.

Restoring before a context transition is essential. The host knows when it
replaced the old camera with a new native camera. The callback state cannot
infer that provenance from numeric angles. If a changed context is observed
while a prior patch is still outstanding, old view adjustment is disarmed and
the saved-camera restoration remains available. The host must choose the
restoration appropriate to the camera it still owns.

The isolated tests exercise 30–240 FPS presentation, immediate command and
movement results, fresh mouse input, repeated timestamps, native view effects,
skipped overrides, disabling with a pending camera, session/player/weapon
changes, third person, invalid inputs, stationary lineups, pitch limits and yaw
wrapping. MSVC Win32 Debug and Release pass 3,357 callback checks. These tests
do not establish the ABI or timing of a particular native game callback.
