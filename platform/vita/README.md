# PS Vita free roam

Use GTA San Andreas PC 1.0 data for both world conversion and staging.
The root build updates world.vw and stages game data in build/vita/game/.

The Vita build uses the Linux gameplay sources listed in
`platform/pc/sources.mk`. The shared SCM VM starts the PC port's PCDRIVE
script at Grove Street. Server-directed interior changes use the shared SCM area and collision grid.
Story missions, saving and automatic doorway transitions are still
outside the PC free-roam implementation. The Vita uses a 960×544 display,
the PC Low-End population limits and a separate streamed world pack.

## Build and install

From the repository root, use VitaSDK (default `/usr/local/vitasdk`, override
with `VITASDK`), vitaGL, vitaShaRK, SceShaccCgExt, taiHEN stubs, SDL2, zlib
and math-neon. Use a local PC installation under `game/`. The host converter
uses a C compiler, zlib and the PC Low-End cache.

```sh
make -j4 vita
```

Use `make -j4 vita ASSETS=0` for code changes only. Use `make -j4 vita-assets`
to convert the world independently.

1. Install `build/vita/sanopendreas.vpk` (GTASD0001). The shader compiler must
   be available separately at `ur0:/data/libshacccg.suprx`.
2. Copy `build/vita/world.vw` to `ux0:/data/sanopendreas/world.vw`. Regenerate
   the pack when upgrading to VW4 for per-placement interior IDs.
3. Copy the staged directory to `ux0:/data/sanopendreas/game/`. Keep the local
   data private. The VPK contains only the executable and its SFO.

On Linux with Vita3K, the default ux0 path here is
`~/.local/share/Vita3K/Vita3K/ux0`. To skip the duplicate 1.2 GiB copy,
run the staging script with a fresh destination under that directory
and append `--link` on the same filesystem. This mode uses hard links.
Treat both trees as read-only. Changes to a linked file affect both names.
The staging script expects the same path casing as the local installation.

An invalid or absent world index selects the procedural street. With a
valid pack but missing gameplay data the free camera remains available.
Check the log for the loading stage and the result of each job.

## Startup

Use the D-pad to navigate, Cross to confirm or skip and Circle to go back.
Start Game offers Story Mode (regular free roam) and YOLO Mode
(armed free roam). Quit Game exits. Update the staged game directory
alongside the executable. The intro and menu use `movies/Logo.mpg`,
`models/txd/LOADSCS.txd` and `models/fronten2.txd`.

## Controls

Hold L on foot to lock on to a visible target in the aim cone.

| Input | Action |
|---|---|
| Left stick | Move, swim, steer, accelerate or reverse using digital directions |
| Right stick | Rotate camera |
| Cross | Sprint, swim faster or accelerate |
| Square | Jump or handbrake |
| Triangle | Enter or exit a nearby vehicle |
| L | Target on foot or aim an SMG while driving |
| Circle or R | Punch, fire or brake and reverse. Hold L while driving to fire an SMG |
| D-pad left / right | Cycle weapons on foot, horn in a vehicle (left), walk (right) |
| D-pad up on foot | Reload |
| Circle or R while paused on foot | Toggle the offline YOLO loadout |
| D-pad up / down | Pitch an airborne vehicle |
| Start | Pause or resume |
| D-pad while paused | Up/down change effects volume, left/right select 160, 200 or 240 m view distance |
| Square while paused | Toggle sound effects |
| Select | Switch camera offline or open chat online |
| Hold D-pad Up and press Select | Toggle the online scoreboard. Navigate with the D-pad, confirm with Cross or cancel with Circle. |
| Start + Select | Exit |

Free camera uses L/R for height, Cross for speed and Triangle to reset.
Pause settings apply for the current session.

## Verification

Run `make -j4 vita-test` on Linux with a C++17 compiler, SDL2 development
files, offscreen OpenGL and unzip. It checks the VPK, fallback scene,
camera and pause. After conversion, `make -j4 vita-world-test` checks
Grove Street, San Fierro, Las Venturas and the return to Grove Street.
It also moves the camera across Los Santos, checks texture mappings and
the 40 MiB world texture budget each frame, and reopens the world pack.
These tests use a fixed preview counter. They do not measure Vita FPS.

To exercise the shared gameplay against the staged data, build
`make -j4 -f platform/pc/Makefile build/linux/pc_walk_test` and run
`SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 build/linux/pc_walk_test build/vita/game`.
For an installed Vita3K build, run `vita3k --frontend sdl -r GTASD0001`.

## Multiplayer

**Only open.mp servers are supported.** Classic SA:MP servers may appear
online in the browser, but you cannot join them. The 0.3.7 and 0.3.DL
options select the protocol for open.mp.

For an open.mp server with custom models, enable **0.3.DL DOWNLOADS**
in its details before joining. Switching servers resets this option.
The client accepts HTTP from the server IP on its game port or 7777 and
caches files in `ux0:data/sanopendreas/dl`. Rendering supports standard PC DFF/TXD
files up to 4 MiB each. Unsupported meshes and textures fall back to
base models. Nearby objects use embedded COL2–COL4 collision when available
and base collision otherwise. Eligible meshes switch to a reduced triangle
list at a distance. Collision stays at full detail.

**Direct Connect** accepts IPv4, localhost and DNS names. You can enter
the port separately or paste `play.example.org:7777`. Favorites and history
retain the name. The client queries and joins over IPv4.

The browser opens on **Internet** and downloads the [open.mp list](https://api.open.mp/servers).
Use Left/Right for Internet, LAN, Favorites, History and Direct Connect.
Press Up on the first row for search, sorting and refresh. Confirm a server
to open its details, add a favorite or join. LAN lists 127.0.0.1 first
and broadcasts on 7777 and the configured port. History stores the last
16 successful joins. The browser falls back to servers.json next to
multiplayer.cfg when HTTPS is unavailable.
**Player List** requests names and scores before joining, when available.
Enter up to 32 printable ASCII characters in **Password**. **Remember
Password** is off by default. Enabling it saves the password in plain
text in multiplayer.cfg for that address and port. Disable it or remove
the favorite to delete the saved password.

During gameplay press Start, then Triangle. Use the D-pad to select a row.
Cross edits a field or activates **Check server**. In the editor, Left/Right
move the cursor, Up/Down change a character, Square deletes, Cross accepts
and Circle cancels. Circle closes the panel and returns to pause. Press
Start again to resume. Settings live at `ux0:data/sanopendreas/multiplayer.cfg`.
On a physical Vita use the server's LAN address. Loopback targets the Vita itself.
On foot, choose **Join Game** below **Check server** and press Cross.
Use Left/Right to pick a class and Cross to spawn. Start leaves the server.
Joining requires the [open.mp protocol tables](../../README.md#openmp-setup),
which the build downloads automatically when needed. Choose **open.mp** from the main menu to edit the
server, check its status or join. Back returns to the main menu before
joining. Up to 48 remote players can appear on foot. Skins load on demand.
Global objects, player objects and accessories share 384 slots.
When holding a drink or cigarette, use Circle or R to use it and Triangle to drop it.
Close the test menu before using the item. Repeated use requires 3.5 seconds.
The built-in client can join open.mp servers without installing the
Windows SA:MP client. The extra skins 300–311, handcuff model and
`SAMP:FishingIdle` require the optional local `SAMP/SAMP.img`.
Online play always uses manual aim, including controller input and rockets.
Refresh the staged game directory to include the optional archive. Missing skins use a fallback. Online play supports on-foot firearms, ammo,
aim, hit reports, armour, death and respawn. Nearby players in view have
name and health bars. Leaving restores the offline loadout. Cycle to fists, a knife or
grenades when available and use attack. Interact enters or exits a car.
Hold aim while interacting to board as a passenger or change seats.
The vehicle fixture's `/tests` menu includes Bus passengers, Coach passengers
and Van rear seats. Bus passengers enter through the front right door
and disappear from view while seated. Both buses support eight passengers.
The 20 vehicle slots stream original meshes, textures and colours by model ID.
Server upgrades include rims, body parts and numbered paintjobs.
Hold Cross + L + R for nitrous. D-pad left toggles the raised suspension. D-pad up and down control tilt.
A fallback car may appear while loading. Bikes, boats and aircraft still
use generic driving physics. Knife combos and throws use the original
animation clips. Grenades use a fixed 60 Hz simulation on each client.
Network delay and differences in local map collision can affect impacts.

Press Select online to open the Vita system keyboard. Use Enter to send or cancel to discard the draft. Start disconnects outside the keyboard.
Messages and slash commands accept up to 128 bytes. Set **Text Encoding**
in the browser to match the server. CP1252 (Western) is the default.
CP1250 supports Central European languages and CP1251 supports Cyrillic.
The setting applies to all servers. Input outside the selected encoding
becomes a question mark. Server messages can
switch colours within a line using `{RRGGBB}`.
Chat lines stay visible until newer messages push them off the screen.

Hold D-pad Left and press Select to prefill the system keyboard with
the previous entry. Cancel and repeat for older entries. Opening Select
alone resets recall. Hold D-pad Right and press Select to toggle chat.
Hold Square and press Select for a screenshot.

The client keeps 100 incoming messages and the last 16 local entries
in memory. Server commands and dialog answers are excluded from recall.
Use `/timestamp` for local receipt times, `/pagesize 10` for 10 to 20
visible rows, `/fontsize 0` for a size adjustment from -3 to 5 and
`/fpslimit 50` for an online cap from 20 to 90 FPS. The display refresh
rate still applies. These preferences are saved in `multiplayer.cfg.chat`.
Use `/pageup`, `/pagedown`, `/togglechat` and `/screenshot` for local
controls. Numbered BMP files are saved next to `multiplayer.cfg`.
`/q` or `/quit` exits the application.

For servers you administer, use the in-game RCON console.
Submit `/rcon login` alone to open the masked Vita password keyboard.
Typing the entire command in the normal keyboard shows the password.
Wait for the server to confirm login before using `/rcon players`.
The legacy connection is unencrypted. Use a trusted network. RCON
passwords are separate from saved server passwords and are never saved.

ClientCheck type 2 reports native physics flags for the player on foot or
the occupied vehicle. Type 72 reports system uptime in milliseconds.
Servers requiring Windows memory or runtime model checksums may refuse
the connection.
