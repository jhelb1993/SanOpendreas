# PC backend (experimental)

`./build.sh build linux|windows --source game` compiles the native PC runtime
to `build/linux/gtasa` or `build/windows/gtasa.exe`. It reads IDE/IPL and
streaming IPL placements, IMG archives, DFF meshes and TXD textures directly
from the original installation. The converter leaves that installation untouched.
Run it with the original game directory as the first argument, for example
`build/linux/gtasa game`. Linux requires SDL2, OpenGL and zlib. Windows uses Win32
and OpenGL.

### Direct GNU Make builds

From the repository root, choose the target for your machine. Each executable
lands in `build/<target>/gtasa`. The PC Makefile uses the host toolchain
directly and does not invoke Docker.

```sh
make -j4 -f platform/pc/Makefile linux
make -j4 -f platform/pc/Makefile linux-x86-lowend
make -j4 -f platform/pc/Makefile linux-aarch64-rpi
```

For direct Make builds, generate the optional shared pack separately with
`make -j4 -f platform/pc/Makefile pc-assets PC_SOURCE=game`.
Run the native build with `./build/linux/gtasa game`. Use F1 to switch
the 64-bit build to Low-End.

### SDL2 targets

| Build command | Target | Default graphics |
|---|---|---|
| `./build.sh linux` | Native Linux, including x86_64 | Standard |
| `./build.sh linux-x86-lowend` | Linux i686 with 32-bit SDL2, GL and multilib | Low-End |
| `./build.sh linux-aarch64-rpi` | 64-bit Raspberry Pi OS or ARM64 Linux | Low-End |
| `./build.sh openbsd` | Native OpenBSD, untested | Standard |

Run `build/<profile>/gtasa game`. All SDL builds require desktop OpenGL 2.1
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
user preference directory for SARewrite/gtasa.

### Optional Low-End data

The i686 and Raspberry Pi `./build.sh` commands automatically create or reuse
`build/pc-lowend.pak`. On native Linux or OpenBSD run `./build.sh assets linux`
or `./build.sh assets openbsd` once. The host needs a C compiler and zlib
development headers. A cross build also needs the target zlib library.

Run from the project root, or copy the pack beside the executable. Set
`GTASADS_PC_PACK` to select a different path. Keep the original game directory
available for map placement, player clothes, text, weather and fallback data.
The pack is shared across little-endian SDL targets. It contains exterior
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
| A / D airborne | Release the accelerator to roll left / right |
| Space + A / D airborne | Turn the nose left / right |
| I / K or keypad 8 / 2 airborne | Release the accelerator to pitch the nose down / up |
| W + S at rest | Spin the rear tyres in rear-wheel-drive cars |
| Move mouse or use arrow keys | Rotate camera |
| Hold right mouse button | Face a nearby pedestrian in front of the camera |
| Left mouse button | Punch once or hold for a three-hit combo |
| H | Hold the vehicle horn |
| F1 | Open Graphics Settings |
| F3 | Mute or restore sound effects |
| Minus / Equals | Lower or raise sound effects volume |
| F2 | Toggle free camera and return to the player |
| Space / Left Ctrl in free camera | Rise / descend |
| Escape | Exit |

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
and other vehicles. Water physics is still missing.
To slide the rear out, start a turn at speed, briefly press Space, release
it and steer into the slide. Full opposite lock becomes available when
the car slides sideways faster than 2.5 m/s against the steering input.
Straighten the wheels as the car settles.
Steering during a rear-wheel burnout also turns the car. Script command
0423 adjusts traction for AI drivers only.

Tyres leave fading tracks on asphalt, sand and mud. Sliding and spinning
wheels can emit smoke and squeal. Opcode 07EE forces tracks alone.

### Sound effects

The SDL targets read the original game directory's audio/CONFIG and
audio/sfx files, including in Low-End mode. No conversion is needed.
The stereo mix includes player and traffic engines, horns, police sirens,
doors, impacts, tyre sounds, surface footsteps, landings, melee, weather
and city ambience. F3 and the volume keys apply to this session. Losing
focus or entering free camera pauses playback. Without a working audio
device or banks the game can still run silently.

On nearby open roads, Greenwood, Premier and Bravura drivers follow the
original path network. Standard targets eight traffic cars and Low-End five.
Drivers observe signal phases and can pass parked or slow cars on long,
clear road segments. Collision damage depends on impulse, vehicle mass,
handling data and player involvement. Hard impacts damage body panels and may crack the
windscreen. A strong side impact can puncture a tyre, slowing the car
and pulling it toward the damaged side. Repeated severe impacts can tear
off a door or bumper. Below 250 health, a car that can take fire damage
burns for five seconds before losing power. The wreck burns for another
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
actors share the pedestrian limit. Nearby members of the same gang can
join a fistfight if they see you hit one of their own. Changing a territory
through SCM affects new spawns while existing pedestrians keep their identity.
A hit interrupts conversations. Some civilians flee. Others follow you
and keep fighting even after you stop attacking. Run more than 25 m
away, board a vehicle or go swimming to end a civilian pursuit. The mouse is released in settings and on focus loss.

Defeated civilians drop $5–50. Walk over the spinning bundle to collect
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
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_RULES=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_RADAR=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_DRIVE=1 PC_TEST_POLICE=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_MELEE=1 build/linux/pc_walk_test game
SDL_VIDEODRIVER=offscreen PC_TEST_LOWEND=fallback GTASADS_PC_PACK=/dev/null build/linux/pc_walk_test game
```

Both tests require OpenGL. Omit the SDL override to use a desktop display.
The environment test checks LOD links, texture cache warm-up and midnight.
An optional second argument is a daytime PPM output path. The walk test uses
the stock Grove Street layout to check collision, animation loading, movement,
jumping, landing, a three-metre fall, sprinting into a wall and camera
clearance. It also swims to the beach near the pier and checks recovery
from both a fall outside the map and the open sea boundary. Its optional second argument is a filename prefix for PPM captures.

### Gameplay status

The SDL builds support walking, swimming, fist fights, driving and ambient traffic.
The melee test exercises targeting, hit timing, health, civilian reactions,
knockout, cash collection, pickup expiry and wanted stars through the shared SCM VM.
A small SCM thread uses the shared VM to create the car and query its live
state. The driving test checks its script handle, speed and heading, entry,
steering, braking, reverse and re-entry. The steering test reads SCM headings
after 100 and 300 ms in both directions, checks countersteering and
recentering, and covers reversing, high-speed cornering, gear shifts,
burnouts, forward and reverse wheelspin, and rear-axle slip during
handbrake turns. The rules test drops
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
side. Distant drivers use simple silhouettes. The full player
state machine, diving, interiors,
vehicle recovery, zone-specific population, original campaign scripts, missions,
menus, mission markers, subtitles, streamed music, dialogue and saves remain pending. The window title uses the
shared GXT and zone readers. See [the roadmap](../../LINUX-TODO.md).
