# Changelog

## 2.0.1 (draft)

I'm preparing this release. No Windows download is attached to the draft yet;
1.1.6 remains the latest published portable bundle. The launcher retains its
1.1.6 component version.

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
See [component build instructions](runtime/BUILDING.md#native-201-components)
and [host details](runtime/native-menu/PLAYABLE_BUILD.md).

All 18 isolated component test groups passed in both Debug and Release with
MSVC Win32: nine native menu/grenade groups and nine scoreboard groups. They
use simulated runtime data. I haven't verified this build in a live match.
The complete reconstructed core remains unfinished.
