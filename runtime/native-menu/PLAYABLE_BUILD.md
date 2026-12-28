# Playable SuperToss build

The build extends the supplied FemboyLose tree corresponding to commit
`a26a70627e941200cb453ff69d79d56baad62724`. It retains the precompiled core.
The existing menu owner supplies a default-off SuperToss switch under
`Miscellaneous / Main / Movement`. Existing profile data and Lua locations are
not rewritten by this feature.

`native_host.cpp` connects the release solver and snapshot reader to the
existing native command and grenade prediction routines. The command adapter
preserves the original saved-register communication and floating-point state.
An actual change to command angles suppresses the Boolean request to copy
those corrected angles into the player's camera. Unchanged commands retain
the original Boolean result.

Initialization checks the command entry, prediction routine, and installed
client and engine versions. Unsupported player or weapon layouts prevent
correction. A different prediction layout leaves the original line in place
and lets command correction proceed independently.

## Auto Throw

I added a separate **Auto Throw** switch to **Miscellaneous → Main → In-Game**.
It starts off. Enable grenade prediction, hold either throw button or both
to prime a grenade, then aim as usual. The gear has two controls.

- **HE damage** defaults to 30. Exactly 30 meets the initial damage check.
- **Fire radius** defaults to 120 game units for both Molotov and incendiary
  grenades. The predictor only distinguishes targets closer than 175 units.

Set either slider to zero to disable that type. The menu saves these two
preferences in `auto_throw.ini` beside the DLL. The switch uses the current
profile. No Lua is required.

HE uses the estimated damage to one enemy. Fire uses the distance from the
predicted endpoint to an enemy. It cannot guarantee that fire will spread
to that spot or that the enemy will stay there. Without a fresh prediction
and a valid enemy, manual control stays available. Auto Throw releases
only held attack inputs after the throw power settles. It leaves movement,
view angles and all other buttons alone.

The helper's temporary SuperToss override excludes its lineup until the
pin state resets. Leaving SuperToss switched off normally is fine. At startup,
`AutoThrow=1` in the controls log confirms registration. The line
`Auto Throw native prediction results ready` confirms callback setup.
The host tests use simulated results and check that all original display
calls still run. A live test should check both mouse buttons, an HE preview
below and at the threshold, both fire grenades, and helper playback.

### Movement and landing checks

I kept manual aim and the native damage or proximity requirement. A new
preview can release on the first qualifying command when the launch matches
and target velocity is available. The preview must have completed within
32 ms. Its source command must be within one command and 47 ms. I check
the estimated separation on the first simulation tick after 100 ms of
local and target movement. That takes 7 ticks at 64 Hz or 13 at 128 Hz.
The aim can move between previews. The current trace includes its own
bounces, so a change from the previous trace alone does not rule out a new
hit. A target can still escape after the throw leaves the player's hand.

Older previews, missing target velocity and cases requiring extra movement
or launch tolerance use the longer confirmation check. Two predictions
from different commands must agree on the target and landing. In this
fallback a fast target, missing velocity, or bank shot needs a third
sample. Repeated renders cannot supply those confirmations.

The check uses the final path tick and the game's simulation interval to
estimate flight time. It compares the velocity of the displayed launch
with a new, unsmoothed solution at the current SuperToss setting. I forecast
one tick of grenade power toward the held buttons' setting at 1.3 per second.
Both launch vectors already include inherited movement. The check also
covers changes in origin, power, bounce count and the enemy's position
and velocity. An unstable trajectory, a reversal or stale enemy data can
postpone release.

I compare player velocity across commands to measure acceleration. Render
samples can lag a command during a strafe. I still compare the latest
preview to the current launch separately. The usual 24-unit limit for
projected launch error can reach 36 units on fresh paths with known
origins and at most one recorded collision. The landing must move as
expected from the change in origin and launch velocity at the same flight
time, within 5 units. For this extra allowance I count the entire launch
error against the selected threshold before and during both movement
forecasts. Holding longer never forces a release.

With SuperToss at 100%, I allow up to 64 units per second of velocity
change during a strafe if the corrected path stays on course. The usual
limits are 48 between the preview and the command and 42 between
commands. The extra allowance requires a preview no older than one
command and 32 ms, a known target velocity, and no reversal. Forward
and vertical velocity may change by at most 4 units per second each.
The projected sideways and vertical changes must each stay within
6 units. Only full-power throws with no recorded collision can extend
the range discrepancy limit from 36 to 44 units. The same landing
consistency and damage or radius checks still apply.

The fallback uses the same tick delay and checks two cases. In one the
enemy keeps moving through impact. In the other they stop after 180 ms.
An increase in distance reduces the HE estimate using the game's blast
falloff, assuming unchanged cover and armor. Fire checks the extra distance
against the selected radius. These estimates can veto a throw. They never
promote a preview that missed the original threshold. Sudden turns, changes
in cover, bounces and fire spread remain uncertain.

For fire grenades, I also check landing height against the target's feet.
I skip a landing more than 20 units below or at least 128 units above the
target. The configured fire radius and HE damage threshold still apply.

The view check compares the preview with the engine camera. A held
command can carry a different angle. If the camera is unavailable, the
command angle is the fallback. Only a completed matching local preview
can authorize a throw. Old results expire after 90 ms or six
commands, whichever comes first.

After switching away from a grenade, look for `Auto Throw summary` in
`ragebot-status.log`. The counters describe a single hold. Check `enabled`,
`pin`, `previews` and `results` first. `invalid_paths` counts incomplete
or inconsistent path timing or collision data during rendering. The
decision counters count commands. `below_threshold` also covers a fire landing
outside the radius. `confirm` means more samples were needed. `path` and
`launch` count unstable trajectory and launch estimates. `origin`, `age`
and `acceleration` separate origin changes, old previews while moving
and abrupt changes in command velocity. `tracking` covers
unreliable movement updates and `forecast` counts predicted misses.
`release_ticks` counts commands where Auto Throw cleared
attack inputs. `scheduled` counts positive engine throw timers, including
manual throws. Neither counter establishes actual damage.

`pin_ms` measures time from the first primed command with Auto Throw
active to the first automated release. `qualified_ms` starts with the
first preview meeting the native threshold against an eligible target.
That interval includes any later loss of the target or change of aim.
If the throw stays held, `qualified_ms` and `pin_ms` stay at `-1`.
`qualified_wait_ms` measures from the first qualifying preview through
release or the last observed primed command. It stays at `-1` if no
preview qualified.

`eligible_ticks` counts distinct commands with a qualifying native score
and valid enemy. `longest_streak` is the longest consecutive run of those
commands. `first_value` and `last_value` report predicted HE damage or
fire distance at the first and most recent qualifying command. The first
automatic release freezes these readings. `preview_age_ms` is the time
since the corresponding trace finished. The Windows tick clock can put
both samples in the same interval and report zero.

`lateral_speed` and `target_speed` give the magnitude of camera-relative
sideways movement and the estimated horizontal enemy speed in game units
per second. `correction_pct` records the SuperToss setting at that sample.
`speed_source` identifies the release or last eligible preview. If no
preview qualified, `last_primed` gives local movement only. Unavailable
measurements read `-1`. The two peak speeds are independent maxima over
qualifying commands, so they can come from different times. With no
qualifying command, the local peak covers the whole primed period.

## Correction strength

Enable SuperToss in Movement, then click the native cog beside the switch
to open **Correction strength** (0–100%). The menu owns the cog, click
target and popup. The option follows the switch's effective value, including
Nade Helper overrides. The slider scales the angle of the launch correction. The
1.25 velocity factor and the grenade's actual power stay fixed.

Use the default 100% for the straightest direction. A lower value can
retain speed on short underhand throws at the cost of sideways drift. At
0%, the original command and native prediction pass through unchanged.
The held preview follows edits immediately. Once a throw is scheduled its
preview uses the percentage captured by that command. Helper playback
continues to override the main switch independently of the slider.

The percentage is shared across profiles. The menu saves it beside the
DLL in `supertoss.ini` on release, disable or menu teardown. Missing or invalid
values default to 100. The `correction_pct` log field records the current
setting when the host writes totals.

## Movement and release timing

The host keeps computing the preview while a grenade is equipped or primed.
It only writes a command when the grenade's `m_fThrowTime` is finite and
positive and the solution changes the aim. Carrying, aiming, jumping and
holding either attack button leave the entire input command unchanged.
Once the timer clears the next command immediately passes through.

During release, pitch-only corrections leave both horizontal axes alone.
If the yaw changes, the solver rotates forward and side input into the
new frame to preserve the intended map direction. It leaves vertical input
and buttons alone. The movement regression tests compare all bytes for 768
held commands and independently project 7,500 release cases onto map axes
at four speed limits. Another 130 underhand cases pair a held command with
its release at 160–164 units/s in both strafe directions. They check jump
and strafe input, projected movement, and matching preview and release angles.
These checks use simulated commands.

If a command comes back with the same number, tick, player, weapon, throw
timer and already-corrected angles and movement, the host keeps the first
result. Fresh raw input is still eligible. A prediction that already carries
the current scheduled correction passes through without a second turn.

## Held-grenade prediction

The host supplies a private copy of the corrected direction where the
native predictor reads the camera angle. This precedes the host's
`grenade_override_view` event, release trace and velocity calculation.
No frame or camera override is needed.

During a scheduled throw, identical inputs return the exact release angles.
While holding, the preview eases small changes in speed along the current
trajectory over a 7 ms time constant. It projects the adjusted result back to
the grenade's actual launch speed. The adjustment is capped at 2.5 units/s
and 4% of resultant speed, with a tighter cap for direction accuracy.
New grenades, changes in strength, abrupt turns or movement changes, and long
frame gaps clear the smoothing. The release command never reads this display
state. The native view retains its original roll. The host checks for a
command within 200 ms and a matching player and weapon. Stale input, a different player,
an unavailable snapshot, a disabled switch and stationary lineups all pass
through unchanged.

While airborne, alternating horizontal velocity can make the held line
switch between two arcs. Once two opposite steps nearly cancel, I isolate
the alternating part and follow changes in its size by 20% per movement
update. This keeps the preview centered as I accelerate. Repeated renders
of the same sample keep the same correction. The current view, vertical
velocity and throw power remain live. Landing, reversing direction, switching
grenades or scheduling a throw clears the filter.

The preview uses this velocity for both the correction and the 1.25
movement contribution. The host checks the original launch against the
expected result before adjusting the local preview vector. A mismatch of
0.125 units/s or more, or a proposed change over 40 units/s, leaves the
native output alone. The native release trace and bounces still run as usual.
Auto Throw compares the displayed launch to the fresh command forecast.

I adapted the [velocity smoothing](https://github.com/makavtoJJ1/Skeet-hook-source/blob/972cbaf4312a6cd0fb3f359adb8db446a76c6748/src/esp/grenade_live_hud.cpp#L66-L70),
[release timing and power](https://github.com/makavtoJJ1/Skeet-hook-source/blob/972cbaf4312a6cd0fb3f359adb8db446a76c6748/src/misc/grenade_command.cpp#L164-L244)
and [fire height check](https://github.com/makavtoJJ1/Skeet-hook-source/blob/972cbaf4312a6cd0fb3f359adb8db446a76c6748/src/esp/grenade_auxiliary.cpp#L283-L323)
to the existing native predictor. This build uses its HE and fire results.
It has no equivalent result for flash exposure or smoke extinguishing.

## Saved lineups

`lua/grenade_helper.lua` temporarily overrides SuperToss and the optional
Throw assist switch during saved grenade throws and recorded grenade movement.
Selecting a marker alone leaves manual throws alone. A pending launch on the
same weapon keeps the override after a recording or hotkey ends. A one-second
timeout handles stalled throw timers. Cleanup restores prior overrides.

`lua/throw-assist-compat.patch` contains the changes to the installed
`4_ls.lua`. Its separate Throw assist yields to active or overridden native
SuperToss and leaves the player's walk input alone. No preset or location
data changes are needed.

## Underhand throws

The solver aims along the stationary lineup whenever that direction is
reachable with enough speed. At low strength it rounds the transition near
cancellation and tapers the extra margin away by half strength. This uses
only the current snapshot, so release never waits for a filtered preview.

At 100% correction with weapon throw velocity 750 and zero throw power, the launch speed is
202.5 units/s. A purely sideways strafe at 162 units/s would use the entire
launch to cancel drift. At this point the solver accepts about 2.92° of
direction error to retain about 20.6 units/s of launch speed. Beyond the
transition it chooses the closest physically reachable direction. A faster
strafe can still produce substantial sideways travel.

In the horizontal strafe test from 0 to 250 units/s in steps of 1 unit/s,
the largest change in underhand launch direction was 3.44° with this build
and 21.18° with the previous build. This measures the initial direction.
Actual range, bounces and landing still need an in-game check.

The native project builds as MSVC Win32 Release using the available v143
toolchain. The build contains the same embedded core as the previous DLL.
Its SHA-256 is
`682ce73b371349f87da6fd9365f8550e240dcdb97951e80445e70286275ad96e`.

The nine isolated suites cover menu ownership, snapshot acquisition, camera
handling, native ABI preservation, weapon lookup, Auto Throw and the native
host callbacks with a simulated runtime. They pass in Debug and Release.
When passed the original `nl.bin` as its sole argument, the host test reads
the layout as data and rejects five modified copies in memory. It never
executes that file. The native host library also compiles with
warnings treated as errors. These checks do not replace testing inside the
running game.

## Verifying a session

Use the latest process ID in `ragebot-status.log`. Earlier sessions remain
in the file. The menu's `SuperToss=1` line records registration. The first
valid command checks the published switch and logs its observed state.
The installation line confirms acceptance of the prediction layout. The
following milestones establish what actually ran.

| Log text | Meaning |
| --- | --- |
| `valid player command received` | A numbered command reached the host. |
| `switch observed ON` | Gameplay read the enabled control. |
| `held grenade, original movement and angles preserved` | The preview is available and the input command passed through. |
| `grenade release scheduled` | The weapon reported a positive throw timer. |
| `movement correction applied` | The host changed a grenade command. |
| `native grenade prediction entered` | Neverlose requested a path. |
| `corrected launch angle supplied to native trajectory` | The adapter supplied a changed angle. |
| `native trajectory returned after angle correction` | The original predictor finished the call. |

Enable SuperToss and the native Grenade Prediction option, then hold a
grenade while strafing. Compare the predicted first bounce with the actual
throw in each direction. Repeat from rest. Jump while holding W+A, then
W+D, and watch the line through the apex. Check that the line follows a
mouse turn immediately and that the scheduled throw uses the live movement.

The host queues one-time milestones in memory during grenade handling.
Switch to a non-grenade weapon or disable
the feature to flush them. Periodic totals also wait for a safe command.
When jumping with a grenade held,
`held_unchanged` should increase while `scheduled` and `corrected` stay
constant. The `corrected` total may never exceed `scheduled`.
The `trajectory_updates` total counts
changed angles and equals `matched_commands` plus `refreshed`. These counts
do not establish the final landing position or visual smoothness.
`no_change` counts scheduled commands that already had the right angles.
`underhand` counts scheduled ticks with strength at or below 0.05, and
`underhand_strafe` counts those with more than 1 unit/s of lateral speed.
`smoothed` counts adjusted held previews. `repeats` and `solved_previews`
count avoided duplicate corrections. A single grenade can span multiple ticks.
