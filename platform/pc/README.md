# PC backend (experimental)

Only GTA San Andreas PC 1.0 data is supported. Use a separate installation
for other editions. Keep the matching data/script/main.scm and script.img
together. Rebuild converted packs when switching installations. The native
ports can use data-only folders without gta_sa.exe or samp.dll.

`./build.sh build linux|windows --source game` compiles the native PC runtime
to `build/linux/sanopendreas` or `build/windows/sanopendreas.exe`. It reads IDE/IPL and
streaming IPL placements, IMG archives, DFF meshes and TXD textures directly
from the original installation. The converter leaves that installation untouched.
Run it with the original game directory as the first argument, for example
`build/linux/sanopendreas game`. Linux requires SDL2, OpenGL and zlib. Windows uses Win32
and OpenGL.

### Quick builds

Run `make -j4 run-linux` to build and launch the native Linux client.
The shortcuts `make -j4 linux-lowend` and `make -j4 rpi` also prepare
`build/pc-lowend.pak`. Use `gmake -j4 openbsd` on OpenBSD.
Pass `ASSETS=0` for a code-only build or `SOURCE="/path/to/game"` to
select a different PC installation.

### Unix installation

Run `make -j4 install` on Linux or `gmake -j4 install` on OpenBSD.
The default is `PREFIX=/usr/local` with `BINDIR=$(PREFIX)/bin`.
Set `PREFIX="$HOME/.local"` for a user installation. Add the bin directory to
your PATH to run `sanopendreas` from any directory.

The install target builds only the client and requires no game data.
It selects the native profile, including i686 and AArch64 on Linux.
Override it with `TARGET=linux`, `linux-lowend`, `rpi` or `openbsd`.
The same cross compiler and sysroot options apply as for a direct build.
To prepare a package tree without installing on the host, use
`make -j4 install DESTDIR="$PWD/package" PREFIX=/usr`.
The executable lands in `package/usr/bin/sanopendreas`.
Run `make uninstall` with the same directory options to remove only that file.

At launch the first argument overrides `SANOPENDREAS_GAME`. If neither is
set the client looks for `game/` in its working directory. To use a converted
Low-End pack from any directory, set `SANOPENDREAS_PC_PACK` to its absolute path.

### Direct GNU Make builds

From the repository root, choose the target for your machine. Each executable
lands in `build/<target>/sanopendreas`. The PC Makefile uses the host toolchain
directly and does not invoke Docker.

```sh
make -j4 -f platform/pc/Makefile linux
make -j4 -f platform/pc/Makefile linux-x86-lowend
make -j4 -f platform/pc/Makefile linux-aarch64-rpi
```

For direct Make builds, generate the optional shared pack separately with
`make -j4 -f platform/pc/Makefile pc-assets PC_SOURCE=game`.
Run the native build with `./build/linux/sanopendreas game`. Use F1 to switch
the 64-bit build to Low-End.

### SDL2 targets

| Build command | Target | Default graphics |
|---|---|---|
| `./build.sh linux` | Native Linux, including x86_64 | Standard |
| `./build.sh linux-x86-lowend` | Linux i686 with 32-bit SDL2, GL and multilib | Low-End |
| `./build.sh linux-aarch64-rpi` | 64-bit Raspberry Pi OS or ARM64 Linux | Low-End |
| `./build.sh openbsd` | Native OpenBSD, untested | Standard |

Run `build/<profile>/sanopendreas game`. All SDL builds require desktop OpenGL 2.1
compatibility support. An OpenGL ES-only driver cannot run this renderer.
For OpenBSD use GNU Make (`gmake`), pkg-config, SDL2, X11 and OpenGL headers.
The harness selects gmake on OpenBSD. Native OpenBSD compilation and gameplay
remain unverified.

Build the Pi target on an AArch64 machine or supply an ARM64 Linux sysroot
with SDL2 and GL development packages via `RPI_SYSROOT`. Cross builds use
`aarch64-linux-gnu-gcc` and `aarch64-linux-gnu-g++` by default. Override
`RPI_CC`, `RPI_CXX` and `RPI_LDFLAGS` for another toolchain. The harness
itself always needs a host compiler. Set `SDL_PKG_CONFIG` if the i686 build
requires a separate pkg-config wrapper.

F1 opens Graphics Settings. Standard uses a 1280×720 window, 350 m range,
512 model slots, 2048 texture slots and up to 16 mesh reads per frame.
Low-End uses 960×540, 200 m, 256 models, 1024 textures and 8 reads.
The window remains resizable. Cache limits count entries, so memory use
depends on the loaded assets. SDL stores `graphics-<profile>.cfg` in the
user preference directory for sanopendreas.

### Optional Low-End data

The i686 and Raspberry Pi `./build.sh` commands automatically create or reuse
`build/pc-lowend.pak`. On native Linux or OpenBSD run `./build.sh assets linux`
or `./build.sh assets openbsd` once. The host needs a C compiler and zlib
development headers. A cross build also needs the target zlib library.

Run from the project root, or copy the pack beside the executable. Set
`SANOPENDREAS_PC_PACK` to select a different path. Keep the original game directory
available for map placement, player clothes, text, weather and fallback data.
The pack is shared across little-endian SDL targets. It contains exterior and interior
world geometry grouped by material, RGBA world textures up to 256×256,
collision records and the full key data from `anim/ped.ifp`.

F1 replaces world mesh and texture caches immediately. The window title
shows whether Low-End found a matching pack. Collision and animation data
use the preset at initialization. Restart after changing presets to switch
these as well. An absent, mismatched or truncated pack falls back to the
original files. The source check samples the model archives and reads
`ped.ifp` and `gta.dat`. After modding loose files, changing an unsampled
archive region or repairing corrupted data, run `build/pc_lowend game --force`.

Linux starts on foot in Grove Street. The loading jobs read collision,
clothing and animations. If one fails,
the window stays in free camera mode and stderr reports the failed stage.
Windows currently starts in the explorer.

| SDL controls | Action |
|---|---|
| WASD | Move relative to the camera or swim breaststroke |
| Left Shift / Left Alt | Sprint or swim crawl / walk |
| Space | Jump on foot or apply the handbrake. Tap while turning at speed, release and countersteer to catch the slide. |
| E | Enter near either front door or exit when nearly stopped |
| W / S in car | Accelerate / brake and reverse |
| A / D in car | Steer left / right |
| W + K on a bike | Accelerate and lean back for a wheelie |
| S + I on a moving bike | Brake and lean forward for a stoppie |
| A / D airborne | Release the accelerator to roll left / right |
| Space + A / D airborne | Turn the nose left / right |
| I / K or keypad 8 / 2 airborne | Release the accelerator to pitch the nose down / up |
| W + S at rest | Spin the rear tyres in rear-wheel-drive cars |
| Move mouse or use arrow keys | Rotate camera |
| Hold right mouse button | Aim freely through the centre reticle |
| Left mouse button | Fire or punch, hold for a three-hit combo when unarmed |
| H | Hold the vehicle horn |
| F1 | Open Graphics Settings |
| F3 | Mute or restore sound effects |
| Minus / Equals | Lower or raise sound effects volume |
| F2 | Toggle free camera and return to the player |
| Space / Left Ctrl in free camera | Rise / descend |
| Escape | Exit |

SDL opens the first mapped gamepad and looks for a replacement on disconnect.
In the startup menu, use the D-pad with A to select or B to go back.
On foot, use the left stick to move and the right stick to look around.
Hold LT to lock on to a visible target, press RT to fire or punch,
use LB/RB to cycle weapons and B to reload. A sprints, X jumps and Y
enters or leaves a car. In a car RT accelerates, LT brakes or reverses,
X applies the handbrake and the left stick button sounds the horn.

Right mouse aiming always takes priority over LT. A connected gamepad
can still control movement during mouse aiming. Set `PC_TEST_AIM=1`
with `PC_TEST_DRIVE=1` in the Linux walk test to exercise both modes.

The gameplay HUD shows the clock, cash, health and any armour at the top right.
Vehicle and neighbourhood names fade in when entering a car or changing zones.
Free roam starts with no armour. Scripts can award it and specify which damage
it absorbs.
The radar at the bottom left rotates with the camera and zooms out with
speed. N marks north and the arrow shows which way the player faces.
F2 hides the HUD in free camera mode. Both graphics presets read the
radar and font from the original game files. Nearby shop and service
entrances appear with their map icons. These markers show locations even
when the corresponding service is still unavailable on desktop.
A light blue square tracks the pursuing police car. It turns red and
follows the officer on foot. Script objectives outside the radar range
stay at the edge of the disc.

A green Greenwood is parked straight ahead in Grove Street. Walk up to a
front door and press E. The window title shows speed in km/h. The car uses
the original model, handling and vehicle textures in both graphics modes.
The automatic gearbox uses the gear count, acceleration, drive layout and
engine inertia from handling.cfg. Gear changes follow speed along the
car's forward axis on slopes. Traffic shifts one gear per simulation tick.
SCM scripts can switch the engine on or off (0918), disable it until
repaired (081D), and adjust air resistance (088B). A moving car can coast
with its engine off. NPC nitrous (09E9) increases acceleration for up to
one second, subject to traffic speed limits.
Road material and rain affect tyre grip. On sand the wheels sink and
the car slows down. Wet grass loses more grip than gravel. With fewer
than three wheels down for half a second, steering shifts the centre of
mass and helps balance the car. Cars left upside down after the player
gets out take damage unless protected by a script.
The player car has independent suspension travel at each wheel. Spring
compression changes grip as the body pitches and rolls. Dampers slow the
body motion. Braking
loads the front tyres and accelerating shifts load to the rear. Each tyre
follows the local road slope. Wheel probes tilt with the car. If one axle
bottoms out first, the other end keeps moving until it touches down.
The body rotates around its centre of mass. Traffic within 10 metres
uses the same springs. Distant drivers follow the road graph.
Cars can jump, roll over and land on their roofs. Embedded DFF collision
spheres cover the sides, roof and underbody during impacts with the map
and other vehicles. Repeated hard impacts can loosen doors, the bonnet
and the boot, then tear them off. Bumpers can also detach. Only separate
model parts can fly off. Debris is cosmetic. Water physics is still missing.
On bikes, start either stunt above 3 m/s. On Vita use Cross + D-pad
Down for a wheelie and Circle + D-pad Up for a stoppie. On 3DS hold
L with B + D-pad Down or A + D-pad Up respectively. Release the lean
input to bring the raised wheel down. Hard collisions can throw riders
off the bike. SCM 08C6 can keep a rider seated.

To slide the rear out, start a turn at speed, briefly press Space, release
it and steer into the slide. Full opposite lock becomes available when
the car slides sideways faster than 2.5 m/s against the steering input.
Straighten the wheels as the car settles.
The forklift steers with its rear wheels. On the Monster, hold the
handbrake while turning to steer the rear wheels opposite the front.
These axle angles also appear on other drivers in multiplayer.
Steering during a rear-wheel burnout also turns the car. Script command
0423 adjusts traction for AI drivers only.

Tyres leave fading tracks on asphalt, sand and mud. Sliding and spinning
wheels can emit smoke and squeal. Opcode 07EE forces tracks alone.

### Sound effects

The SDL targets read the original game directory's audio/CONFIG and
audio/sfx files, including in Low-End mode. Keep audio/sfx/SCRIPT for
mission samples. Original SPC_EA, SPC_FA, SPC_GA, SPC_NA and SPC_PA
archives are optional for mapped speech contexts. The handheld staging
scripts omit these large speech archives. Use left and right to choose
a conversation response.

Prepare the optional cutscene audio, 16 kHz music packs and beat markers before staging
the handheld data.

```sh
make -j4 -f tools/portable/Makefile build/asset_build
build/asset_build --source game --output build/mission-audio --section audio_streams
streams=build/mission-audio/audio/streams
cp "$streams/ambience.dsst" "$streams/aa.dsst" "$streams/beats.dsst" "$streams/cutscene.dsst" "$streams"/*.dbet game/audio/streams/
```

The same files from an existing `nitrofs/audio/streams/` also work.
The 11.025 kHz cutscene pack provides the dialogue and phone ring as part
of the original mix. Missing tracks leave the scene silent.
AA supplies the mission success tunes. BEATS uses markers 175 through 184.
The external MP3 stream has a separate playback channel.

The stereo mix includes player and traffic engines, horns, police sirens,
doors, impacts, tyre sounds, surface footsteps, landings, melee, weather
and city ambience. F3 and the volume keys apply to this session. Losing
focus or entering free camera pauses playback. Without a working audio
device or banks the game can still run silently.

On Linux i686, a 64-bit ALSA PulseAudio plugin cannot serve a 32-bit
client. When automatic SDL audio setup fails, builds compiled with
`pulse/simple.h` try the 32-bit `libpulse-simple.so.0` directly for both
the intro and gameplay. The library is optional at runtime. Leave
`SDL_AUDIODRIVER` unset to allow this fallback. The log reports
`Audio: PulseAudio` when it succeeds.

To check the i686 path, run the audio test with the regular desktop
sound server active.

```sh
make -j4 -f platform/pc/Makefile SDL_PROFILE=linux-x86-lowend build/linux-x86-lowend/pc_walk_test
SDL_VIDEODRIVER=offscreen PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_AUDIO=1 build/linux-x86-lowend/pc_walk_test game
```

On nearby open roads, Greenwood, Premier and Bravura drivers follow the
original path network. Standard targets eight traffic cars and Low-End five.
Drivers observe signal phases and can pass parked or slow cars on long,
clear road segments. Collision damage depends on impulse, vehicle mass,
handling data and player involvement. Hard impacts damage body panels and may crack the
windscreen. Punching a car produces a metal thump. Repeated punches dent
doors and bumpers. A shot to a wheel or a strong side impact can puncture
a tyre, slowing the car
and pulling it toward the damaged side. Repeated severe impacts can tear
off a door or bumper. Below 250 health, a car that can take fire damage
burns for five seconds before exploding. Get out and
move at least nine metres away. The blast can kill occupants even with
full armour and set nearby vehicles on fire. The wreck burns for another
20 seconds. A disabled car loses propulsion but can still slide or be
pushed. Glancing impacts transfer sideways momentum and turn both cars.
Bumpers, doors, hoods and trunk lids can shift inward on impact. Repairs
restore their positions. SCM 01EC doubles collision mass against other
cars while 06A3 reports the base handling mass. With 099A collisions off,
a car follows its current velocity and spin without gravity or steering.
At sufficient speed, loose crates,
boxes and selected street furniture give way. Scenery built into a larger
building remains solid.
Stand near the front door of a stopped or slow car and press E to take it.
The player walks to the door and opens it. From the passenger side the
player slides across an empty car or walks around an occupied one to
pull out the driver. Wait for the door to close before driving. Press E
again at a stop to get out. An unsafe exit is refused. Use F2
to pause driving and explore with the free camera.

Pedestrians follow original footpaths. They can stop to chat in pairs,
avoid the player and dodge approaching cars. At startup, pedestrians and
civilian drivers share a randomized selection of up to 32 models (20 on
Low-End) from 21 urban groups across the map. New arrivals use a different
model from nearby civilians whenever a free model is available.
The original zone settings and two-hour weekday/weekend schedules adjust
the number of walkers and the mix of urban groups within this selection.
Standard allows up to 15 pedestrians and Low-End up to seven at normal
script density. Zone-specific specialist models are still pending.
Eight gangs can appear according to the original territory strengths.
The game loads up to 24 gang models on Standard and 16 on Low-End. These
actors share the pedestrian limit. Gang members can carry different
guns, fight rival groups and defend nearby allies. They hold fire when
another pedestrian or a car blocks the shot. Rival fights do not raise
your wanted level. Changing territory or gang weapons through SCM affects
new spawns. Individual relationship changes affect existing pedestrians.
Run `PC_TEST_DRIVE=1 PC_TEST_GANG=1 build/linux/pc_walk_test game`
to test these encounters.

YOLO enables gang wars. Story requires a script to enable them with
0879. On the radar, green marks Grove, purple marks Ballas and yellow
marks Vagos. Defeat three members of the same rival gang in one eligible
district within 30 seconds to trigger a war. The orange marker turns red
when fighting starts. Small red markers show the wave opponents.
Defeat one, two and three attackers in successive waves to take the
district. Stay within 100 metres and finish within three minutes.
The former owners can attack again after three minutes while you are
in the captured district. Ownership lasts for this game session.
Run `PC_TEST_DRIVE=1 PC_TEST_TURF=1 build/linux/pc_walk_test game`
to check the YOLO trigger and wave transition.

The convoy test runs SCM bytecode with a scripted driver. It checks the
four escort positions, braking and restarting behind a lead car, mission
changes, driver removal, target slot reuse and a loaded traffic model
query. Add `PC_TEST_LOWEND=packed` to use converted assets.

Armed pedestrians can crouch behind parked cars and take turns stepping
out to fire. A gang passenger can engage rivals from passing traffic.
The offline driver can fire an SMG while aiming. Hold the right mouse
button and fire with the left, or hold LB and fire with RB on a gamepad.
You can aim up to 80 degrees on foot and 60 degrees during a drive-by.
For high targets like helicopters, use the centre crosshair when there
is no lock. Weapon range still applies.
Your previous weapon stays selected for use on foot. Run
`PC_TEST_DRIVE=1 PC_TEST_TACTICS=1 build/linux/pc_walk_test game`
to check cover, passenger tasks and the driver fire restriction.
A hit interrupts conversations. Some civilians flee. Others follow you
and keep fighting even after you stop attacking. Run more than 25 m
away, board a vehicle or go swimming to end a civilian pursuit. The mouse is released in settings and on focus loss.

In offline play, a standard three-punch combo deals 6, 9 and 15 damage.
The third hit knocks a surviving opponent down. Face them at close range
and press or hold attack to stomp for 25 damage. If you stop attacking,
they can get back up and resume fighting or flee.

Civilians drop $5–50 on death. Walk over the spinning bundle to collect
it before it disappears after 45 seconds.

WASD starts running immediately. Hold Left Shift to sprint or Left Alt to walk.
Melee damage builds up wanted points. At default settings a civilian
hit adds 5 points, a knockout blow adds 25 and an officer hit adds 45.
The first three stars appear at 50, 180 and 550 points. When you earn
your first star the score holds for at least 15 seconds. Points then
fade at one per second when all officers are out of range.

The first patrol can set out after six seconds. Cruisers approach from
off-screen lanes 60–120 m away. One star allows one car, two to four stars
allow two cars and higher levels allow three. Nearby empty patrol cars
still count toward this limit. Backup waits at least ten seconds at one
or two stars, seven at three or four, and five at five or six.
In Story and YOLO, cruisers approach from different roads when possible
and try to cut across your path. At two stars or more, a second officer
can ride up front. Both officers share one radar marker until they get
out. At three stars or more, watch for an extra cruiser parked across
the road ahead. A brief stop no longer makes the crew abandon a vehicle pursuit.
City patrols can arrive on motorcycles at one or two stars. Expect one
police helicopter at three stars and up to two from four stars. SWAT can
arrive in an Enforcer at four stars, the FBI in a Rancher at five, and
the army in a Barracks or Rhino at six. The Rhino has no working cannon.
Keep moving to break an arrest attempt.
After BUSTED, play resumes at the nearest police station.

At zero health, WASTED appears for three seconds. Play resumes on foot
at the nearest hospital with full health and no wanted stars. Treatment
costs up to $100 and advances the game clock by twelve hours. Scripts
can override the destination or waive the charge.

Entering deep water starts surface swimming. Release movement keys to tread
water. Move toward a sloping beach to walk ashore. These animations use
`swim.ifp` from the original animation archive. The game returns the player
to the last stable dry location after a fall below −100 m or crossing
±3200 m on either horizontal axis. Diving and climbing vertical banks
remain pending.

The shared `src/game/pad.cpp` and `src/game/pedmove_core.cpp` handle input,
movement direction and turn speed. Linux uses the shared animation sampler
and collision queries with a desktop on-foot loop.

The explorer shares the DS weather and time cycle simulation. OpenGL uses
the resulting sky gradient, distance fog and world lighting. Text and streamed
IPLs share LOD links. The PC caches hold up to 512 meshes and 2,048 textures
within a 350 m search radius. Mesh reads are limited to 16 per frame.

### Linux regression test

Run from the repository root with the original game directory available.

```sh
make -j4 -f platform/pc/Makefile linux build/linux/pc_environment_test build/linux/pc_walk_test
SDL_VIDEODRIVER=offscreen build/linux/pc_environment_test game
SDL_VIDEODRIVER=offscreen build/linux/pc_walk_test game
./build.sh assets linux
SDL_VIDEODRIVER=offscreen PC_TEST_LOWEND=packed build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_HUD=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_STEER=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_ROAD=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_PARTS=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_CRATE=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_ROUTE=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_TRAFFIC=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_PEDS=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_WASTED=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_CONVOY=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_RULES=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_RADAR=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_POLICE=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_MELEE=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_STOMP=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_LOWEND=fallback SANOPENDREAS_PC_PACK=/dev/null build/linux/pc_walk_test game
```

Both tests require OpenGL. Omit the SDL override to use a desktop display.
The environment test checks LOD links, texture cache warm-up and midnight.
An optional second argument is a daytime PPM output path. The walk test uses
the stock Grove Street layout to check collision, animation loading, movement,
jumping, landing, a three-metre fall, sprinting into a wall and camera
clearance. It also swims to the beach near the pier and checks recovery
from both a fall outside the map and the open sea boundary. Its optional second argument is a filename prefix for PPM captures.

### Startup

Enter or Space skips the current logo or title and confirms a choice.
Use Up/Down, W/S or the mouse wheel to navigate. Escape goes back or
highlights Quit Game. Start Game offers Story Mode and YOLO Mode (armed free roam).
A new Story game starts the original 1.0 MAIN script and its introductory
mission. Later missions are experimental. If MAIN cannot be opened the
host logs a warning and falls back to free roam. YOLO, multiplayer and
legacy free-roam checkpoints skip MAIN.

Run the Linux startup check with
`PC_TEST_DRIVE=1 PC_TEST_MAIN=1 build/linux/pc_walk_test game /tmp/story-test`.
It selects Story Mode and captures the airport and police scenes in INTRO.
Add `PC_TEST_INTRO_BMX=1` to skip the scripted drive, check the bicycle
height in Jefferson, walk to the bicycle and test mounting through
the normal interaction input.
Use `PC_TEST_INTRO_RIDE=1` instead to play the entire drive. The test
checks the rollout, scripted walk and handover position before mounting.
Add `PC_TEST_BIG_SMOKE=1` to either run to enter the Johnson House marker
and check the ride, cemetery and next bicycle prompt. The test skips the
middle of the trip to Ganton, walks into the marker and advances dialogue
by decoded sample duration. The BMX variant skips both INTRO1 cutscenes.
Add `PC_TEST_ESCAPE=1` to follow the mission riders through the return to
Grove Street and check the mission completion flag. The test positions
the player's bicycle automatically, disables its collisions and restores
player health during the ride. It skips speech to accelerate the simulation.
Add `PC_TEST_CAMPAIGN_SAVE=/tmp/story` with an existing empty directory
to dismount, change the shirt and haircut and write slot 1. In a new
process run `PC_TEST_DRIVE=1 PC_TEST_CAMPAIGN_LOAD=/tmp/story build/linux/pc_walk_test game`
to check the restored story and write slot 2.
Add `PC_TEST_RYDER=1` to the load command to continue through INTRO2.
The test answers Sweet’s call, resets the haircut, shortens travel by moving the player and
Picador between objectives, skips dialogue and checks the barber, pizza
counter, return to Ganton and mission rewards. In normal play, use the
vehicle entry button near the chair and at the pizza counter.
Answer a call with left Alt on keyboard, D-pad right on SDL controllers
and Vita, L on 3DS or the Phone button on Android.
Add `PC_TEST_SWEET1=1` alongside `PC_TEST_RYDER=1` to continue into
Tagging Up Turf. The test follows the MAIN marker, moves the Greenwood,
checks Sweet’s demonstration, places the player beside each of the five
remaining tags and fires the spray can through the weapon simulation.
It checks the mission pass, $200 and three respect points. Travel, the
rooftop climb and the gang encounter are accelerated or skipped.
Individual tags currently reset when reloading a saved game.
Use `PC_TEST_DRIVE=1 PC_TEST_RULES=1 PC_TEST_BIKE=1` separately to
test rider impacts, wheelies and stoppies.
Set `PC_TEST_MISSION_STREAMS=1` with audio enabled to check both track
selections and the voice and ringtone windows. The prologue reads camera
and animation data from `anim/cuts.img` and models from `models/cutscene.img`.
Refresh existing handheld data packs after updating the client.

The logo plays from `movies/Logo.mpg` with its embedded audio. The
title and menu use `models/txd/LOADSCS.txd` and `models/fronten2.txd`.
Missing art or video is skipped. Without the HUD font, normal play
starts automatically. Set `PC_TEST_FRONTEND=1` on the Linux walk test
to exercise the boot sequence and both start choices.

### Offline checkpoints

Choose **Load Game** in the main menu for the autosave and eight manual
slots. Save on foot in Story Mode. Press F5 on a keyboard, left shoulder
and Start on a controller, L and Start on Vita or 3DS, or Save on Android.
Select an occupied slot twice to replace it. Back cancels the confirmation.
Autosave waits until you are on foot without a wanted level, after five
minutes of play or an increase in the mission counter. YOLO and multiplayer
do not write checkpoints.

On Linux the default directory is `$XDG_DATA_HOME/sanopendreas`, normally
`~/.local/share/sanopendreas`. Other SDL targets use SDL's preference
directory. Vita uses `ux0:data/sanopendreas`, 3DS uses
`sdmc:/3ds/sanopendreas`, and Switch uses `sdmc:/switch/sanopendreas`.
The files are `sanopendreas_missions.dat` and `sanopendreas_slot1.dat`
through `sanopendreas_slot8.dat`.

New Story checkpoints use GMIS v16 and save partially sprayed tags.
GMIS v15 campaigns resume with an empty tag table. Load with the same 1.0 main.scm
to resume MAIN between missions. A different script loads the player in
free roam and disables saving for that session. Active missions, streamed
script threads and traffic vehicles are excluded. Checkpoints through v14
restore free roam. Keep v15 and v16 files separate from DS saves.

The renderer uses the saved torso, head, trousers and shoe keys when
matching models and textures are available in player.img. All 18 slots
are stored. Accessories, tattoos and body morphs are still pending.

### Gameplay status

The SDL builds support walking, swimming, combat, driving and ambient traffic.
Offline on foot, press F6 to toggle the YOLO loadout. It gives 500 rounds
per firearm (weapon IDs 22–34 and 38). These include three pistols,
three shotguns, three SMGs, the AK-47, M4, country rifle, sniper rifle
and minigun. Each keeps its own magazine and reserve. Toggle it off to
restore the previous inventory. Cycle with the wheel or Q, reload with R,
hold the right mouse button to aim and fire with the left button.
Aiming with the sniper rifle gives 3x zoom. Empty magazines reload
automatically when reserve ammo is available. EMPTY means both are depleted.
The regular inventory can collect dropped guns by walking over them.
Run `PC_TEST_DRIVE=1 PC_TEST_WEAPONS=1 build/linux/pc_walk_test game`
for the gunplay test. Use `PC_TEST_HEAD=1` to check aimed head and torso
hits against armour and bullet immunity. Use `PC_TEST_RULES=1 PC_TEST_CRITICAL_RULES=1`
to check the 0446 critical hit toggle. Use PC_TEST_SHOOTING for NPC fire, armour and
SCM area conditions, or PC_TEST_AIM for mouse and controller targeting.
Armed enemies and police at two or more stars can now fire on foot.
Vehicles, walls and other pedestrians can block their line of fire.
Offline player damage from NPC bullets is 33% of the weapon value before
armour. With 100 health and no armour, the 13th normal pistol hit is lethal.
Use `PC_TEST_POLICE=1 PC_TEST_BULLETS=1` for damage and dispersion and
`PC_TEST_RULES=1 PC_TEST_ACCURACY_RULES=1` for 02E2 and 0851.
The melee test exercises targeting, hit timing, health, civilian reactions,
knockout, cash collection, pickup expiry and wanted stars through the shared SCM VM.
A small SCM thread uses the shared VM to create the car and query its live
state. The driving test checks its script handle, speed and heading, entry,
steering, braking, reverse and re-entry. The steering test reads SCM headings
after 100 and 300 ms in both directions, checks countersteering and
recentering, and covers reversing, high-speed cornering, gear shifts,
burnouts, forward and reverse wheelspin, and rear-axle slip during
handbrake turns. It also tests forklift and Monster steering, nitrous
during acceleration and shifts, braking distance and contact between
two buses more than seven metres apart. The rules test drops
the car from 85 cm and 6 m and checks wheel contact, vertical speed,
compression and recovery via the desktop SCM host. It checks nose-first
and tail-first impacts at 6 m/s and verifies that both axles settle.
It also checks a full
roll, compound spins, vertical pitch, SCM forward vectors, a roof landing,
an exit from an overturned car and traffic suspension.
The audio test runs with `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=offscreen
PC_TEST_DRIVE=1 PC_TEST_AUDIO=1 build/linux/pc_walk_test game`. It checks
original samples, engine and horn playback, skids and mixer shutdown.
The road test checks vertical and lateral momentum transfer, energy loss,
sliding along a bumper and competing contacts in a three-car collision.
The route test measures
the first 145 m west along Grove Street. The traffic test checks independent handles, route movement,
taking a stopped car, driver recovery and contact with another car.
Add `PC_TEST_OPPOSITE=1` to the traffic test to approach the passenger
side. Use `PC_TEST_RECLAIM=1` with the traffic test to wait for the owner
to take the car back. Use `PC_TEST_RULES=1 PC_TEST_JACK=1` with the driving
test to check scripted driver protection and passenger retention.
Distant drivers use simple silhouettes. The full player
state machine, diving, automatic doorway transitions,
vehicle recovery, zone-specific population, full campaign progression,
mission markers, subtitles, streamed music and dialogue still need work. The window title uses the
shared GXT and zone readers. See [the roadmap](../../LINUX-TODO.md).

### Multiplayer

**Only open.mp servers are supported.** Classic SA:MP servers may appear
online in the browser, but you cannot join them. The 0.3.7 and 0.3.DL
options select the protocol for open.mp.

For an open.mp server with custom models, enable **0.3.DL DOWNLOADS**
in its details before joining. Switching servers resets this option.
The client accepts HTTP and HTTPS from the server IP on its game port
or 7777. **PUBLIC HTTP(S)** enables external public hosts. HTTPS uses
the system CA bundle or `SSL_CERT_FILE` and rejects redirects to HTTP.
The client caches files in `~/.sanopendreas-dl`. Rendering supports standard PC DFF/TXD
files up to 16 MiB each. Unsupported meshes and textures fall back to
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
multiplayer.cfg when HTTPS is unavailable. Install curl for live updates.
Click a tab or tool, single-click to highlight a server and double-click
to open its details. Page Up/Down move eight rows. Home/End jump to
the first or last entry. Backspace clears a filter or removes an entry
from Favorites or History. Ping is measured for the highlighted row.
**Player List** requests names and scores before joining, when available.
Enter up to 32 printable ASCII characters in **Password**. **Remember
Password** is off by default. Enabling it saves the password in plain
text in multiplayer.cfg for that address and port. Disable it or remove
the favorite to delete the saved password.

Hold Tab or toggle Back on the controller to view the online roster.
Use Up/Down or the wheel to move, Left/Right to page, and Enter or
a double click to select a player. The server decides how to respond.

After loading, press F4. Select a field with Up/Down and press Enter to edit.
Typing replaces its contents. Enter accepts and Escape cancels. Select
**Check server** to query the address. Escape or F4 closes the panel and
stops refreshes. Settings are stored in `multiplayer.cfg` under SDL's
sanopendreas preference directory. Only **Join Game** sends the nickname.

On foot, press F4, Down, Enter to join. Use Left/Right to choose a class
and Enter to spawn. During play, F4 requests another class after death.
Shift+F4 leaves and restores the offline player. The multiplayer
client requires the [open.mp protocol tables](../../README.md#openmp-setup),
which the build downloads automatically when needed. Choose **open.mp** from the main menu to edit the
server, check its status or join. Back returns to the main menu before
joining. Desktop builds support 128 active remote players and 768 shared
slots for global objects, player objects and accessories. Linux x86 LowEnd
and Raspberry Pi builds use 96 players and 640 objects. Skins load on demand.
On foot, use WASD to run, hold Left Shift to sprint or Left Alt to walk,
and press Space to jump. Other players receive the movement animations.
Jump facing a ledge to climb it. Toggle crouch with C or the left stick
button on a controller. Vita uses D-pad Down and 3DS uses L + D-pad Down.
Move while crouching to stay low, hold Walk to sneak, or sprint to stand.
At the water surface, tap Attack to dive and tap it again to surface.
Look up or down while swimming underwater to change depth. The blue
breath bar refills at the surface. Swim faster with Sprint.
When holding a drink or cigarette, use left click to use it and E to drop it.
Close the test menu before using the item. Repeated use requires 3.5 seconds.
The built-in client can join open.mp servers without installing the
Windows SA:MP client. The extra skins 300–311, handcuff model and
`SAMP:FishingIdle` require the optional local `SAMP/SAMP.img`.
Online play always uses manual aim, including controller input and rockets.
Place it under the game directory. Missing skins use a fallback.
Run `PC_TEST_DRIVE=1 PC_TEST_SKINS=1 build/linux/pc_walk_test game`
with the archive installed to check every assigned ID and the desktop cache.

Online play supports on-foot firearms, ammo,
aim, hit reports, armour, death and respawn. Nearby players in view have
name and health bars. Leaving restores the offline loadout. Cycle to fists, a knife or
grenades when available and use attack. Interact enters or exits a car.
Hold aim while interacting to board as a passenger or change seats.
The vehicle fixture's `/tests` menu includes Bus passengers, Coach passengers
and Van rear seats. Bus passengers enter through the front right door
and disappear from view while seated. Both buses support eight passengers.
The client streams original meshes, textures and colours by model ID for
64 active vehicles on desktop or 32 on x86 LowEnd and Raspberry Pi.
Server upgrades include rims, body parts and numbered paintjobs.
Hold W and the left mouse button for nitrous. H toggles the raised suspension. I and K tilt the car. On a controller use RT with both shoulder buttons for nitrous, click the left stick for hydraulics and use the D-pad for tilt.
A fallback car may appear while loading. Manual entry and exit animate
for local and streamed players. Server seat assignments take effect
immediately. The vehicle test server's /tests menu has separate motorcycle,
boat, plane and helicopter entry locations. Select one, close the menu
and press E to board. Stop before leaving. The same menu controls locks,
engine, lights, siren, alarm, doors, windows, objective marker, damage
and repairs for your current vehicle
or the first test car when on foot. Start the engine from the menu if
the server has turned it off. Tap the horn on an emergency vehicle or
one with a server-enabled siren to toggle it.

To test a carjacking with two clients, have the driver choose Drive
Infernus in `/tests`. The other player uses the normal enter key at the
driver's door. Hold the horn during the pull to resist, or drive away
before the pull starts. This horn control is specific to SanOpendreas.
Both clients must support the seat handoff. A server warp skips the
manual sequence. Choose Engine smoke to lower the Infernus to 350 HP.

For a side-by-side vehicle check, run tools/tests/mp_vehicle.pwn on a fresh
open.mp server. Stay on foot at spawn and use /tests. Choose Window camera,
then Mark for me, Remove marker, Open windows and Close windows. Choose
Light camera, Engine on, Signals off and Lights on. Reset camera restores
the chase view. Repeat with the other client on a fresh server so neither
client inherits the other run's vehicle state. Compare the same aspect
ratio. The camera jumps immediately even for smooth look-at requests.

For weather checks, use the same /tests menu. Sunset, Rain, Fog,
Sandstorm and Moonlight move the camera above Grove Street. Clear noon
restores the chase view. Run clock and Pause clock control the progression
of game time. Add `PC_TEST_MP_WEATHER=1` to the network vehicle test to
exercise these controls and verify that leaving restores offline time
and weather. Rain and dust build up gradually.

The shared sky uses models/particle.txd. Refresh the staged 3DS game
directory with `make -j4 -f platform/3ds/Makefile 3ds-stage`. The Vita
staging script already includes the texture dictionary.

Knife combos and throws use the original
animation clips. Grenades use a fixed 60 Hz simulation on each client.
Network delay and differences in local map collision can affect impacts.

Press T or F6 to type. Press Enter to send or Escape to cancel.
Messages and slash commands accept up to 128 bytes. Set **Text Encoding**
in the browser to match the server. CP1252 (Western) is the default.
CP1250 supports Central European languages and CP1251 supports Cyrillic.
The setting applies to all servers. Input outside the selected encoding
becomes a question mark. Server messages can
switch colours within a line using `{RRGGBB}`.
Chat lines stay visible until newer messages push them off the screen.

Use Up and Down while typing to recall input and restore the draft.
Page Up and Page Down scroll the chat. F7 toggles chat visibility.
Press F8 outside the editor for a screenshot.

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


Run `make -j4 multiplayer-test` for offline checks. The test replays
20 Hz foot and driver packets with simulated round-trip delays of
50–300 ms, arrival jitter, reordering and up to 10% lost packets.
It reports speed and position errors separately for burst and scattered
loss. The 700 ms outage test checks recovery at 20, 30, 60 and 120 Hz.

The offline label test fills both 1024-entry 3D label pools. For the live
test, run `tools/tests/mp_avatars.pwn` on 127.0.0.1 port 17779. Choose
**160 labels** in `/tests` at spawn. Only the last of the 160 additional
labels should be in range. Select it again to remove the group.

Run `tools/tests/mp_world.pwn` on 127.0.0.1 port 17778 for custom maps.
In `/tests`, choose **Reset position**, **Turn 270 degrees** and then
**Shift mid-move** within two seconds. The crate should keep moving to its
destination with its attached box. Add `PC_TEST_MP_WORLD=1` to the Linux
join test below for automated movement, collision and material checks.

Run `tools/tests/mp_interiors.pwn` on 127.0.0.1 port 17777 to check
interiors and virtual worlds. Open `/tests` and switch between **World 1**
and **World 0**. A Turismo and an actor appear in world 1. Returning to
world 0 replaces the Turismo with an Infernus at the same position and
removes the actor. For automated checks, add `PC_TEST_MP_INTERIORS=1`
to the Linux join test below.

With a local server listening at 127.0.0.1 on UDP port 7777, run
`build/multiplayer-test --localhost` for a live information query.

For a live join and return test on the local server, build
`make -j4 -f platform/pc/Makefile build/linux/pc_walk_test` and run
`SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy PC_TEST_DRIVE=1 PC_TEST_JOIN=1 build/linux/pc_walk_test game /tmp/join`.
This logs in as Player and leaves after spawning.


### Script language and subtitles

Place an optional `display.cfg` in the game data root alongside the `text`
directory. The defaults are English and visible dialogue subtitles.

```ini
language=0
subtitles=1
invert_mouse_y=0
```

Set `invert_mouse_y=1` to reverse vertical mouse movement on desktop.
Controller sticks and touch controls retain their usual direction.

Language IDs 0 through 4 select American English, French, German, Italian
and Spanish respectively. A missing language file falls back to
`text/american.gxt`. On devices with staged data, copy the matching GXT
from your game into `text/` to use another language. Set `subtitles=0`
to hide conversation captions. Answer choices remain visible.
