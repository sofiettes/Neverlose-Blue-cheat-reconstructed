# Changelog

## 2.0.2

**I updated the 2.0.2 DLL.** If you downloaded the earlier build, download the
ZIP again and replace only `neverlose.dll`. SuperToss and Auto Throw are out of WIP.

- **SuperToss** — I fixed the split preview when strafing with W or S on the
  ground or in the air. Both preview passes now follow one arc. I also adjusted
  underhand throw distance. The throw still uses your movement at release.
- **Auto Throw** — I updated release timing and throw power prediction for HE and fire
  grenades. Molotovs and incendiaries now also check landing height against the
  target. Your damage and radius settings stay the same.

### Updating from 2.0.1

I packaged the updated DLL in `Neverlose-2.0.2-Windows-Update.zip`. Close the game and
tools, back up your current DLL, then replace only `neverlose.dll`. Keep your existing
server, injector, profiles and settings.

All 10 grenade and native menu suites passed in Win32 Debug and Release using
simulated gameplay.

## 2.0.1

I packaged the supplied Windows software as `Neverlose-2.0.1-Windows.zip`:
the DLL, injector and local server, with licenses and source information.
I left out saved configs, extra Lua scripts, certificates, logs and backups.
Extract the folder, start `neverlose-server.exe`, then run `injector.exe`.
Keep existing profiles when updating an installation.

### Grenades

- **SuperToss:** I added a correction strength slider from 0% to 100%, updated
  the held trajectory preview and smoothed underhand throws while strafing.
  Holding or priming a grenade preserves movement and manual aim.
- **Auto Throw (WIP):** I added separate HE damage and fire radius controls,
  checks for fresh qualifying predictions, and diagnostics for delayed or
  skipped releases. It starts off. Release timing still needs live testing;
  a grenade can remain primed while the checks wait for a suitable prediction.

### Scoreboard

- **Equipment:** I added category filters, icon scale, color and opacity
  controls, an active-item highlight, and a layout that fits long loadouts.
- **Inventory history:** Purchases, pickups, equips and drops update last-known
  gear. Death, respawn, disconnect and round changes clear stale history.
  Missing game events can still leave an incomplete display.
- **Shared Features:** I added NL badges controlled independently of equipment.
  Disabling the feature restores the original XP icons.

The native grenade and equipment switches start off. These features require
no additional Lua scripts.

### Source and validation

I included the native menu and scoreboard components, the standalone throw
solver, and the integration patch for the separately supplied FemboyLose host.
See [component build instructions](https://github.com/sofiettes/Neverlose-Blue-cheat-reconstructed/blob/v2.0.1-neverlose/runtime/BUILDING.md#native-201-components)
and [host details](runtime/native-menu/PLAYABLE_BUILD.md).

All 18 isolated component test groups passed in both Debug and Release with
MSVC Win32: nine native menu/grenade groups and nine scoreboard groups. They
use simulated runtime data. I haven't verified this build in a live match.
The complete reconstructed core remains unfinished.
