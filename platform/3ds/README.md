# Nintendo 3DS free roam

Build from the repository root with devkitARM, libctru, Citro3D, picasso,
3dsxtools, Python 3.8+, a host C++17 compiler, host zlib and 3ds-zlib.
Alternatively set ZLIB_ARCHIVE to a local zlib source tarball for the target.

Staging reads GTA San Andreas PC 1.0 from SOURCE (default game) and
builds collision data under build/3ds/collision. An explicit DS_DATA can
supply a matching data/world.dwld. The root Makefile automatically
generates build/vita/world.vw unless you supply an existing WORLD.
No Vita runtime or VitaSDK is needed.

| Command | Result |
| --- | --- |
| `make -j4 3ds` | Build and prepare the SD tree in build/3ds/sd/ |
| `make -j4 3ds ASSETS=0` | Build build/3ds/sanopendreas.3dsx only |
| `make -j4 3ds-assets` | Convert the world to build/3ds/world-64.ctr |
| `make -j4 3ds-test` | Test the frustum and unpack the executable with 3dsxdump |
| `make -j4 3ds-stage` | Prepare build/3ds/sd/ for copying to the SD root |
| `make -j4 3ds-stage CTR_TEX=128` | Stage the higher resolution world |
| `make -j4 3ds-run` | Launch Azahar with an isolated profile under build/3ds/azahar |

Regenerate older packs for CTR3. Each placement now includes its interior ID.
Both profiles install the selected file as /3ds/sanopendreas/world.ctr.
The old world.vw on the 3DS SD card is unused. Keep the host copy for
conversion. Only world textures change resolution. The converter filters
with alpha-weighted RGB, shares identical payloads and writes GPU-ready
RGBA4 tiles. Mesh data stays at full resolution. HUD, actors and vehicles
use the same staged game assets in both profiles.

For saved outfits, rerun `make -j4 3ds-stage` and update
`/3ds/sanopendreas/game/models/player.img` on the SD card. This replaces
the default-only archive with the full player archive (about 64 MiB).
Only the selected parts are loaded into memory.

Set AZAHAR to the emulator executable if it is outside PATH. On Linux the
launcher defaults to Mesa software OpenGL for older Intel GPUs. Set
LIBGL_ALWAYS_SOFTWARE=0 to try hardware rendering. Audio requires NDSP.

## Rendering and benchmarking

NPC poses update every frame through 22 m, every second frame through
45 m and every third frame beyond that when the same actor still owns
the mesh. The NPC and car shadow cutoffs are 28 m and 42 m. These limits
affect drawing only. The simulation and the SCM clock keep running.

The lower screen shows FPS, CPU time for simulation and command generation
(excluding ctr::begin and FrameEnd), and Citro3D drawing time. These
measurements can overlap. An emulator may report constant GPU timings.

Run `make -j4 3ds-benchmark` and launch build/3ds/sanopendreas-benchmark.3dsx
with the same SD files as the regular executable. Leave the Circle Pad
centered. The test uses 1/30 second simulation steps, warms up for 40
frames, holds the camera for 60 and pans right for 80. It replaces
/3ds/sanopendreas/benchmark.txt on SD. Compare rows 100 and 180.

The initial culling comparison predates indexed rendering. One Azahar run per build with Mesa software rendering, three llvmpipe
threads and CTR_TEX=64 yielded the following results. Hardware performance
has not been measured.

| Grove Street | Before FPS | After FPS | Before CPU ms | After CPU ms |
| --- | ---: | ---: | ---: | ---: |
| Fixed view | 6.62 | 9.54 | 144.23 | 99.26 |
| Pan right | 6.27 | 12.73 | 151.71 | 69.00 |

### Indexed rendering

The 3DS caches static vehicle vertices and material indices during loading.
Actors reuse index buffers and share one vertex per mesh vertex within
each instance. At distances over 48 m, intact parked and traffic vehicles
can use the DFF chassis_vlo. The player vehicle, entry and exit animations,
open doors, damaged panels, burst tyres and burning cars keep full geometry.

A fresh comparison with the same benchmark and settings measured the
following in guest time. Both builds already include frustum culling.

| Grove Street | Before FPS | Indexed FPS | Before CPU ms | Indexed CPU ms |
| --- | ---: | ---: | ---: | ---: |
| Fixed view | 8.67 | 50.56 | 99.62 | 15.23 |
| Pan right | 12.80 | 38.92 | 69.09 | 19.00 |

The host observed 60 frames in 2.43 s and 80 frames in 3.18 s for
the indexed build, approximately 25 game frames per wall-clock second
in both phases. Host timings use the benchmark file update times.
Azahar reported 0.25 ms GPU time throughout. These figures do not
predict real console performance.

## Startup

Use the D-pad to navigate, A to confirm or skip and B to go back.
Start Game offers Story Mode (regular free roam) and YOLO Mode
(armed free roam). Quit Game exits. Update the staged game directory
alongside the executable. The intro and menu use `movies/Logo.mpg`,
`models/txd/LOADSCS.txd` and `models/fronten2.txd`.

## Controls

Hold R on foot to lock on to a visible target in the aim cone.

Circle Pad moves, D-pad looks around, L walks, B sprints, Y jumps,
R aims and A attacks. X enters or exits a vehicle. Use B for gas, A
for braking, Y for the handbrake and L + R for the horn. Hold R and press A to fire a carried SMG while driving. L plus D-pad Up
or Down controls airborne pitch with the throttle released. Touch
switches to the free camera offline. L and R adjust flight altitude.

On foot offline, use L with D-pad Left or Right to cycle weapons and
L with Up to reload. R aims and A fires. Press START and then A on foot
to toggle the YOLO loadout. Refresh the staged SD game directory when
upgrading so both gta3.img and anim.img include the firearm assets.

START opens Performance Settings offline and pauses the simulation.
Left and Right change the view range from 90 to 240 m in 30 m steps.
Up and Down adjust effects volume. Y toggles mute. The panel shows N/A
when the audio device is unavailable. START or B resumes and X exits
from this menu. Settings last for the session. START exits directly
during loading, in multiplayer and when the game data is unavailable.

## Multiplayer

**Only open.mp servers are supported.** Classic SA:MP servers may appear
online in the browser, but you cannot join them. The 0.3.7 and 0.3.DL
options select the protocol for open.mp.

For an open.mp server with custom models, enable **0.3.DL DOWNLOADS**
in its details before joining. Switching servers resets this option.
The client accepts HTTP from the server IP on its game port or 7777 and
caches files in `sdmc:/3ds/sanopendreas/dl`. Rendering supports standard PC DFF/TXD
files up to 2 MiB each. Unsupported meshes and textures fall back to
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

Offline, Select opens or closes multiplayer. Use the D-pad to navigate, A
to confirm, B to go back and Y to delete. The default is Player at
127.0.0.1 port 7777. On hardware put the server LAN IPv4 address, port
and nickname on separate lines in /3ds/sanopendreas/multiplayer.cfg on SD.
The Azahar SD root is build/3ds/azahar/data/azahar-emu/sdmc/.

The build automatically fetches the [open.mp tables](../../README.md#openmp-setup)
needed to join servers. Without them only server queries are available. Choose **open.mp** from the main menu to edit the
server, check its status or join. Back returns to the main menu before
joining. Up to 40 remote players can appear on foot. Skins load on demand.
Global objects, player objects and accessories share 320 slots.
When holding a drink or cigarette, use A to use it and X to drop it.
Close the test menu before using the item. Repeated use requires 3.5 seconds.
Skin-specific movement requires `game/data/animgrp.dat`. Older SD installs
can copy this file from the PC game or run `make -j4 3ds-stage` again.
The built-in client can join open.mp servers without installing the
Windows SA:MP client. The extra skins 300–311, handcuff model and
`SAMP:FishingIdle` require the optional local `SAMP/SAMP.img`.
Online play always uses manual aim, including controller input and rockets.
Run `make -j4 3ds-stage` and recopy the staged game directory to the SD
card to include smokev (149), the filtered multiplayer archive and prop models.
Missing skins use a fallback. Online play supports on-foot firearms, ammo,
aim, hit reports, armour, death and respawn. Nearby players in view have
name and health bars. Leaving restores the offline loadout. Cycle to fists, a knife or
grenades when available and use attack. Interact enters or exits a car.
Hold aim while interacting to board as a passenger or change seats.
The vehicle fixture's `/tests` menu includes Bus passengers, Coach passengers
and Van rear seats. Bus passengers enter through the front right door
and disappear from view while seated. Both buses support eight passengers.
The 16 vehicle slots stream original meshes, textures and colours by model ID.
Server upgrades include rims, body parts and numbered paintjobs.
Hold B + R + A for nitrous. L + R toggles the raised suspension. Hold L and press D-pad up or down to tilt. Refresh the staged game archive to include upgrade meshes and paintjobs.
A fallback car may appear while loading. Bikes, boats and aircraft still
use generic driving physics. Knife combos and throws use the original
animation clips. Grenades use a fixed 60 Hz simulation on each client.
Network delay and differences in local map collision can affect impacts.
Refresh the SD data with `make -j4 -f platform/3ds/Makefile 3ds-stage`.
Copy the updated game folder as well as the executable. The old archive
omits the two animation blocks and most vehicle models.

Hold D-pad Up and press Select online to open the scoreboard. Use Up/Down
to select a player, Left/Right to page, A to confirm or B to close.

Press Select online to open the lower-screen touch keyboard. Tap SEND or press A to send, Y to delete, B or Select to cancel. Start disconnects.
Press X to cycle through extra character pages on the touch keyboard.
CP1252 also has a shortcut row for umlauts, sharp S and braces.
Messages and slash commands accept up to 128 bytes. Set **Text Encoding**
in the browser to match the server. CP1252 (Western) is the default.
CP1250 supports Central European languages and CP1251 supports Cyrillic.
The setting applies to all servers. Input outside the selected encoding
becomes a question mark. Server messages can
switch colours within a line using `{RRGGBB}`.
Chat lines stay visible until newer messages push them off the screen.

On the touch keyboard, use D-pad Up and Down to recall input and L/R
to scroll chat. Outside the keyboard, hold D-pad Left and press Select
to toggle chat or hold D-pad Right and press Select for a top-screen
screenshot.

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
Type `/rcon login <password>` in chat. The editor masks the password.
Wait for the server to confirm login before using `/rcon players`.
The legacy connection is unencrypted. Use a trusted network. RCON
passwords are separate from saved server passwords and are never saved.

ClientCheck type 2 reports native physics flags for the player on foot or
the occupied vehicle. Type 72 reports system uptime in milliseconds.
Servers requiring Windows memory or runtime model checksums may refuse
the connection.

The port uses the PC free-roam SCM bridge. Traffic observes the shared
junction phases. Loose crates move and poles fall when hit hard enough.
Fallen objects return after at least 20 simulation seconds once the player
is at least 110 m away. The collision grid uses the staged DWLD data.
Full story playback and general SCM-created object collisions are pending
across the three free-roam ports.
