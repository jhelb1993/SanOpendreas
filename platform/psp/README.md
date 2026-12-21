# PSP free roam

Start on Grove Street with a Greenwood to the right, a BMX ahead on the
left and an NRG-500 behind on the left. Walk up to a car and press
Triangle to approach the door, open it and get in. Press Triangle again to get out.
At low speed the vehicle brakes before the player exits. Press Triangle
again while braking to cancel. Jumping out requires about 57 to 127 km/h
in a car or at least 48 km/h on a bike. A clean rollout costs no health. Crashes can still injure the rider. Approach the driver side of a stopped civilian traffic car to
pull its driver out. Drivers may flee or fight back. If a wall blocks the driver door, the player
tries the other side. Up to six pedestrians
and four civilian cars share the streets. The player, controlled vehicle and camera
use the shared collision solver for exterior terrain and buildings.
The player stops at unsupported ledges. Full vehicle physics, interiors,
radio, speech, the SCM VM and multiplayer are still pending.

## Comparison with San Andreas PC 1.0

| System | Shared data or behaviour | PSP limitations |
|---|---|---|
| Movement | Player animation clips and terrain collision | Baked poses, no interiors or swimming |
| Vehicles | PC gear ratios, steering response, brake bias and wheel pivots | Planar chassis, six vehicle models |
| Bike stunts | PC balance and recovery with BMX and NRG-500 handling data | Approximate pitch dynamics, no rider skill progression |
| Combat | Weapon magazine sizes, damage and firing intervals | 13 m trace limit and two drive-by weapons |
| Police | CWanted star thresholds and second car eligibility | Two patrols at most and one officer per car |
| World | Exterior map, roads and pedestrian paths | Fixed daylight, limited traffic and pedestrian pools |
| Scripts | Local stunt timers and distance rewards | No SCM execution or story missions |

## Build and run

Use a local GTA San Andreas PC 1.0 installation in `game/`, a C++17 host
compiler, C11 compiler, zlib, GNU Make, Python 3 and PSPDEV with PSPSDK and PSP zlib.
Set `PSPDEV` if the toolchain lives outside `~/pspdev`.

```sh
make -j4 doctor TARGET=psp
make -j4 psp
```

Copy the contents of `build/psp/PSP/` into the Memory Stick's `PSP/`
folder. Keep `EBOOT.PBP`, `world.spw`, `world.dwld` and `actors.spa` together in
`PSP/GAME/SanOpendreas/`. Use a 64 MiB PSP or PPSSPP in PSP-2000/3000 mode.

On Linux, `make -j4 psp-run` builds, copies all four files to the PPSSPP
Memory Stick and launches the installed executable. PPSSPP resolves
`ms0:/PSP/GAME/` against its own storage. Use `psp-install` to skip launch.
The default root is `~/.config/ppsspp` or `$XDG_CONFIG_HOME/ppsspp`.
Override it with `PSP_MEMSTICK=/path/to/memstick` and choose an emulator
with `PPSSPP=/path/to/ppsspp`.

## Controls

| Input | Action |
|---|---|
| Analog stick | Walk at partial tilt, run at full tilt, steer while driving |
| Cross | Sprint on foot or accelerate or pedal |
| Square | Jump on foot or brake then reverse |
| Triangle | Enter, take a stopped car, dismount or bail out at speed |
| Square + stick up | Stoppie on the BMX or NRG-500 |
| Circle | Punch or fire on foot, fire during a drive-by, bunny hop on the BMX |
| Cross + stick down | Wheelie on the BMX or NRG-500 |
| D-pad down on foot | Toggle crouch. Aiming, attacking, reloading, sprinting or jumping returns to standing |
| R + D-pad down | Tap down while holding R for free aim with the stick. Release R to exit |
| R | Lock onto a nearby pedestrian on foot or apply the handbrake or rear brake |
| D-pad left / right | Cycle weapons on foot, aim left or right while driving |
| D-pad up / down | Aim forward on the NRG-500 / end drive-by aim |
| L | Tap to centre the camera, hold with the stick to look around |
| L + R | Look behind |
| Select | Cycle three camera distances |
| Start | Pause or resume |
| Hold Select and press Start | Exit |
| L + Select | Toggle debug free camera |
| L + R + Select | Reset the street scene |

Approach either side of a bike and press Triangle. Hold Cross to pedal or
accelerate. Bikes lean into turns and straighten when you slow down. Stop
and press Triangle to dismount. Dismounting uses the mount clip in reverse.
For a wheelie, build speed, hold Cross and pull the stick back. Release
the stick to lower the front wheel. For a stoppie, build speed on a clear
stretch, release Cross, push forward and hold Square. Ease the stick back to
about two thirds of its travel once the wheel lifts. Steering and low
speed bring the wheel down. Holding full tilt can throw the rider off
and cancel the bonus. The HUD shows the
stunt, elapsed minutes and seconds, and distance in metres. Land cleanly
after five seconds on the rear wheel or two seconds on the front wheel
to earn a distance bonus. Tap Circle on the BMX to hop.
Hard crashes can throw you off and cost health. The rider gets back up
automatically after a nonfatal fall. Hops follow the local road height
and cannot cross gaps in the streamed terrain.

Cars use dry asphalt grip on all surfaces. To slide, steer at speed and hold R briefly. Release R to regain traction.
The gold bar below the weapon icon shows vehicle condition. Collisions
and gunfire can damage a car. Below 60% the engine smokes. Below 25%
it loses power and catches fire. Stop, press Triangle and run clear within
five seconds. Explosions can injure pedestrians and ignite other cars
within nine metres. Anyone still behind the wheel dies. Burnt cars
block the road and cannot be entered. The physics model is planar.
Front doors, the bonnet and the windscreen use the original damaged
meshes. Aim the reticle directly at a tyre and press Circle to puncture it.
A flat tyre reduces grip and pulls the car toward the damaged side.
Suspension and continuous body deformation are pending.

Start with fists selected. Hold Circle to chain three punches. The third
knocks an opponent down. Press Circle near a downed opponent to kick
before they stand up. Release sprint to fire while moving the stick.

The weapon cycle includes the Colt 45, silenced
pistol, Desert Eagle, Micro Uzi, Tec-9, pump shotgun, sawn-off,
SPAS-12, AK-47, M4 and five grenades. Hold R to aim a throw at a visible
pedestrian or release R to throw forward. Grenades bounce and detonate
2.5 seconds after release. The blast can hurt the player within nine
metres. Each firearm keeps its magazine and
reserve when switched. Hold Circle for repeated shots. The silenced pistol
has no flash and does not alert bystanders. Reloading is automatic. The reticle turns green on lock
and red on a hit. Aiming and attacking stop movement. Shots are limited
to 13 metres within the streamed collision area. Vehicles block shots.
Tap a direction to aim from a car or the NRG-500. Drive-by fire uses
the Micro Uzi or Tec-9. Tap down or leave the vehicle to restore the
previous weapon. The BMX has no drive-by mode.

Pedestrians can flee or fight back. Some gang members carry a pistol.
Walk over a fallen pedestrian’s cash or pistol to collect money or Colt rounds
(up to 99 in reserve). Drops expire after 30 seconds. The green number
shows cash and the red bar shows health. After death the street resets
and the player returns to Grove Street with full health after three seconds.
Cash and ammunition carry over until you reset the scene or quit.

The radar rotates with the camera and zooms out when driving. The arrow
shows your heading. The clock starts at noon and advances one minute per
second. The weapon icon shows the current selection, with reserve rounds
on the left and magazine rounds on the right. Hits on pedestrians raise
the wanted meter. Stars fade outside police observation and clear on death.
At one star, a patrol responds after six seconds if a suitable road is
available. At two stars officers can use pistols and a second patrol
can respond after nine seconds. An officer must stay within reach for
0.75 seconds on foot or two seconds at the stopped vehicle’s driver door.
Moving away or breaking line of sight resets the attempt. The PSP supports two cars with one officer each.
Officers appear beside a free door without an exit animation.

Stay out of reach for the full arrest attempt to escape. BUSTED returns
you to Grove Street six game hours later, clears ammunition and deducts
up to $100. Patrol sirens stop when officers leave their cars. No helicopters or roadblocks yet.

In debug free camera mode,
use the stick to move, face buttons to look and L / R to change altitude.

## Conversion and tests

`make -j4 psp-assets` builds the shared PC and Vita intermediate packs
and converts the exterior geometry and textures. The host converter also reads the
original player and GTA3 archives, pedestrian animations and shared
vehicle textures, anim/anim.img, pedstats.dat, handling.cfg, surface.dat, surfinfo.dat, hud.txd and fonts.txd.
Copy the new `actors.spa` together with `EBOOT.PBP` when upgrading from revision N.
Revision O of `actors.spa` also needs `audio/CONFIG/BankLkup.dat`,
`audio/sfx/FEET` and `audio/sfx/GENRL` during conversion. Only 34 selected
effects go into the pack. The player engine, nearest moving car and nearest
active siren share the stereo mix with footsteps, gunfire, punches, skids,
doors, collisions, fire and explosions. Pause and free camera mute the sound.
Replace the old actor pack together with the executable. VitaSDK is unnecessary.
The world converter also builds the 34 MiB collision file `world.dwld`.
Only the final PSP folder goes on the Memory Stick. Use
`make -j4 psp ASSETS=0` for code-only builds.

`make -j4 psp-test` checks audio samples, stereo panning, pause, looping, streaming and draw submissions on the host
in three cities and back at the spawn. It checks near-plane clipping,
steep camera angles, walking, running, sprinting,
jumping, carjacking, moving exits, tyre hits, panel selection, vehicle entry, moving doors and wheels, steering, handbrake slides, front and side impacts, braking, reversing, vehicle fires, chain reactions, driver escape, a passenger-side exit, an incline and wall contacts in Ganton. It also checks melee contact timing, target lock, magazine changes, weapon selection, firing and impact effects, pedestrian deaths, cover behind cars and walls, retaliation, flight, pickups, police dispatch, backup, arrest, escape and respawn. Hardware performance requires
a separate test on a physical PSP.
