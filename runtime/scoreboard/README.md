# Scoreboard

## Shared Features

I tied the NL badges to **Miscellaneous → Main → In-Game → Shared Features**.
The existing switch controls the badges independently of Scoreboard Equipment.
Leave the Cheat Revealer Lua unloaded. The DLL includes its own renderer.

My row gets the local badge. For other rows I use the client's existing
`is_nl` flag. Players who haven't produced a positive marker stay unmarked.
The display uses no name or clan tag guesses. It reads no voice contents.
The connection ID and account ID stay in memory to match the right row.
Silence leaves a confirmed badge in place. A different occupant of the slot
needs a fresh marker. Switching Shared Features off clears saved matches.

On the standard scoreboard the icon occupies the rank cell between ping and
the avatar. Disabling Shared Features restores the XP image. If the local
`nl_client_icons/neverlose.png` asset is unavailable, the initials remain.
The startup log in `ragebot-status.log` reports whether the matching native
callback was available. An incompatible core leaves remote rows unmarked.

## Scoreboard Equipment

I added a native switch under **Miscellaneous → Main → In-Game**. It starts
off. When enabled, it shows equipment for everyone, including me.

- **Show** starts on **All**. Pick a category to show it alone, then select
  any combination of Primary, Pistol, Grenades, Zeus, C4, Armor and Defuse kit.
  Selecting All or clearing the last category restores everything.
- **Scale** ranges from 10% to 100% and defaults to 50%.
- **Color** opens the color and opacity picker. It defaults to white at 140/255 opacity.

The host saves the main switch with the menu profile. The three options use
`scoreboard.ini` beside the DLL. Existing scale and color settings carry over.
Leave the old Lua disabled to avoid two sets of icons.

The selected color controls the active icon. When the held item has an
icon, the rest of the kit uses 62% of that opacity. When no item can be
highlighted, all equipment uses the selected opacity. The scale slider
sets the preferred size. Long loadouts shrink to fit a 180-pixel layout
budget. Equipment icons allow clicks through to the native player row.

I combine read-only inventory snapshots with the game's
[equipment events](https://wiki.alliedmods.net/Counter-Strike:_Global_Offensive_Events)
through the [CS:GO event listener interface](https://github.com/alliedmodders/hl2sdk/blob/csgo/public/igameevents.h).
Purchases, pickups and equips can populate the row before a full inventory
arrives. Item removals and drops update it even while the player is distant.
Repeated stale snapshots do not undo those changes. A fresh complete
inventory replaces the previous loadout. The Show filter applies to the
combined result.

The HUD keeps confirmed items in memory for the current player and life.
Death, respawn, team change, disconnect, slot reuse, round and map changes,
and disabling the display clear the relevant history. If lifecycle events
are unavailable, the fallback covers brief inventory gaps of up to 1.5
seconds after a complete snapshot. The client can only display items it
has learned about. Missing events can leave last-known gear out of date
until the next complete snapshot. Account and connection IDs are used
locally to match rows and are never logged or sent elsewhere.

The client uses the [Source scoreboard input flag](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/game/shared/in_buttons.h)
and the [legacy Panorama panel interface](https://github.com/s0daa/CSGO-HVH-LUAS/blob/main/Primordial/lua/include/Panorama.lua).
The UI code is embedded as a fixed resource in the DLL. It uses local
equipment SVGs. A missing HUD is retried and a replacement HUD receives
the renderer again. Opening the scoreboard refreshes the UI function and
disabling it allows up to three cleanup attempts while the HUD rebuilds.
Updates are limited to ten per second while held and
two per second otherwise. Identical inventories are periodically refreshed
to cover rebuilt panels. Only icons owned by this feature are removed.

## Input review

I reviewed the source and embedded JavaScript in `Scoreboard_Equipment__18.lua`
with SHA-256 `ee1cb9c7f00e4f3ac2899243cffaf28c0cb19730b7069b5d9e7bb1f447374e05`.
The original calls `panorama.loadstring` on a fixed, embedded HUD function.
I found no external downloads, shell commands, filesystem writes, credential
access or network calls in that file. This is a static review of one file.
It does not establish that the surrounding client or other plugins are safe.

The old cache ignored settings and HUD changes. Its invalid-ID check used
an always-true condition, and its empty player list could lead to invalid
index arithmetic. The new implementation tests these conditions and keeps
the M4A1-S icon separate from the M4A4.

## Verification

Build this directory with CMake, MSVC Win32 and Node.js. Run CTest in
Debug and Release. The tests use artificial receive tables, menu and panel
fixtures. The shared event fixture forwards synthetic notifications to a
stub subscriber and checks the frame passed to Panorama. Pass the local
`bins/nl.bin` path to `shared_event_tests.exe` to validate the supported
layout as data. Node tests execute the C++ frames with both renderer
sources. Live panel layout and game behavior require an in-game check.

For badges, enable Shared Features with Scoreboard Equipment off, open
the scoreboard and check the local row and a known sharing player. Turn
equipment on, then turn sharing off. Equipment should remain and XP should
return. Enabling sharing again starts a fresh set of remote matches.

For a live check, restart the client, enable the switch and open the
scoreboard. Select Primary, add Grenades and restore All. Check every
player row. Change scale and tint without switching weapons. Verify the
active highlight, a pickup, a death, a map change and removal on disable.
The existing controls registration log records
`Equipment=1` when the entire options group is present.
