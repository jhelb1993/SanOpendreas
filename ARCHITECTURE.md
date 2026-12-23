# SanOpendreas architecture

Reference map of the code base so work can start without re-reading every file.
Build/run/test commands and working rules live in `AGENTS.md`; this file is the
"what is where and how does it work" part. Keep it current when a system changes.

## 1. Big picture

All ports target the GTA San Andreas PC 1.0 data layout. Keep the local
installation in game/. Source validation checks the stock sizes of
data/script/main.scm (3,079,599 bytes) and script.img (581,632 bytes).
This detects incompatible layouts without requiring a Windows executable.
It does not authenticate file contents. Standalone section tools allow
absent scripts for partial inputs. New 3DS folders stage both scripts. Older folders may lack script.img.
The root Makefile includes tools/targets.mk for one-command platform builds.
Unix install and uninstall use PREFIX, BINDIR and a staging-only DESTDIR.
They manage just the executable. The SDL client resolves the game directory
from its first argument, then SANOPENDREAS_GAME, then the relative game/ path.
tools/build_support.py checks the game layout, probes dependencies and
cleans known outputs. tools/pack_world.py tracks input paths, sizes and
nanosecond timestamps plus converter hashes. A changed input rebuilds its
whole pack. PC Low-End and Pi share the first pack. Vita and 3DS also
share world.vw, with per-device staging through tools/stage_files.py.
The nds and dsi shortcuts share a source stamp and prepare NitroFS once
before packaging. ASSETS=0 bypasses preparation for code iteration.
3DS staging generates its own collision pack unless DS_DATA is specified.

The experimental PSP free-roam target uses the host side of the Vita pipeline.
platform/psp/convert.cpp reads world.vw and writes SPW1 with the same
one-based IDs, a checksummed directory, daytime exterior placements,
GU-ready UV/XYZ vertices and indexed batches. Textures are at most 64
pixels per axis, alpha-weighted and swizzled in 16-byte by 8-row blocks
for GU_PSM_4444. platform/psp/world.cpp selects nearby geometry through
a 128-unit grid and uses an 8 MiB cache. Cache compaction runs between
synchronized frames. The PSP backend in main.cpp submits GU lists while
the Linux test substitutes a draw validator. The PSP requests 64 MiB mode
with MEMSIZE=1 in PARAM.SFO and reserves an 11 MiB heap. terrain.cpp
reads the sector grid, placements and collision directory of world.dwld
generated from the selected PC source. It converts transform rows to
the PC basis and passes exterior sectors to src/game/collision.cpp. The
shared solver streams COL records independently of rendering with a
4 MiB cache, 48 m streaming range and 14 m near list. Ground, wall and
camera probes map PSP (x,y,z) to SA (x,-z,y). Movement advances in
steps of at most 0.22 m. The player uses the PC body spheres and the
controlled vehicle uses three longitudinal spheres. Horizontal motion
waits for pending near records or missing ground. The driver tries both
sides before exiting. Scripted IPLs and destructible props are excluded.
clip.h clips nearby
triangles against the near plane and four projected guard planes before
GE submission. A 12,288-vertex scratch buffer survives until GU sync.
Unmodified batches and overflow retain the original indexed path.
With a stationary camera and all requested records resident, drawWorld
replays up to 1,200 cached submissions, leaving both the arena and clipped
vertices untouched. A camera change invalidates the list before compaction.
Rotating views load up to six records per frame, other views up to sixteen.
The runtime requests 333 MHz CPU and 166 MHz bus clocks. Vehicle batches
share a draw when they use the same texture and component pivot.

platform/psp/actors_convert.cpp uses the portable IMG, DFF, TXD, IFP and
path parsers to build SPA revision O (actors.spa). It bakes the player outfit and
three pedestrian skins, applies the shared shoulder correction, and
stores indexed vehicle meshes with baked vertex lighting. Road and foot
links are one-based within each graph. actors.cpp validates the packet
and keeps it in a 22 MiB buffer. Player input shares pedmove_core with Linux. The PSP blends
twelve samples per idle, walk, run and sprint cycle using PED clip durations,
preserving phase across gait changes. The foot camera casts from a 1.15 m
pivot to a 4.3 m boom and hides the player below 0.65 m clearance. Six civilian walkers and four civilian
cars use bounded pools and steer between path nodes. The converter reuses 21 redundant frames from three static mounted poses for
a right-foot launch, standing landing and stationary and moving crouch.
Use samples() and actionStart() for the variable clip layout. Deploy actors.spa
and EBOOT.PBP together. The world packs are unchanged. CAR clips retain translation
relative to the door. Seat, hinge and wheel pivots come from DFF frames.
The door state machine checks both exits against terrain and nearby cars.
Each civilian traffic slot has a seated driver and a separate pedestrian slot
for a displaced driver. CAR_pullout_LHS and CAR_jackedLHS share the door
timer. PC and PSP use vehicle_interaction.h to advance the manual door
tasks. They check the driver again before taking the seat. The PSP reserves
the seat through Leave even after control transfers to the door animation.
A moving exit rolls the player along the street while the unoccupied
vehicle coasts. The converter centres rollout poses to avoid duplicating travel.
The displaced driver follows the original door-relative root track,
then blends into getup at the landing point. Manual exits use the
CVehicle::CanPedJumpOutCar squared horizontal speed limits converted
from 50 Hz units. The car keeps moving through tick 5, or tick 22 for a
bike, with landing clearance checked again at release. Clean rollouts have
no flat health penalty. Slower vehicles brake before the door opens. Normal and damaged DFF parts share hinges. On foot, R plus D-pad down
latches free aim until R is released. Each shot follows the camera ray
and checks the path from the player for cover. Tyre hits use wheel pivots.
The upper body and wrist pitch together when aiming manually. Flat tyres
reduce grip and create asymmetric drag.
Revision N adds the gear speed ceiling, handling flags and axle biases.
The PSP builds one gear table per rig at load time and uses the selected
gear for engine audio. The SDL, Android touch, Vita and 3DS frontends pass the horizontal
stick through pc_actions::steering_x after dead-zone adjustment. Positive
X means right on the pad and in multiplayer. The driver negates X for the
left-positive physics frame. Keyboard steering uses the full range.
For BMX and motorcycles, bike_steering.h applies the signed square from
CBike::ProcessControlInputs (SA 1.0, 0x6BE310). CBike::ProcessControl
(0x6BAA88) caps lock using tarmac adhesion, traction multiplier, speed
steer and squared forward speed. Loose and sandy surfaces use slip steer.
Countersteering doubles the cap up to the model lock. The shared bikeContacts
solver combines each pair of DS suspension lines into a single contact at
the front or rear hub. Lateral slip includes the angular velocity at the hub.
Surface grip, wetness, flats and previous sliding limit the impulse. A locked
rear brake reduces lateral grip. The impulses update yaw directly and the
velocity rotates into the new body frame to preserve world momentum.
Maximum lean limits the filtered rider pose independently of yaw.
Remote bikes use the reported axis and speed with an assumed road contact.
Forks, handlebars and front wheels inherit steering once per frame chain.
PC_TEST_BIKE and PC_TEST_STEER measure left and right displacement at
quarter, half and full input. PC and PSP share vehicle_handling.h for the 50 Hz
unit conversion, cTransmission ratios, shifting, steering, brake distribution
and bike balance. Opposing pedal input brakes at 0.5 m/s regardless of
pressure. Released steering decays continuously. DS converts the same gear constants to Q8.24 and keeps
its ARM9 shift routine. PSP approximates locked tyres by axle and caps yaw
using lateral grip and front tyre scrub on dry tarmac.
The PSP converter reads the rubber-to-tarmac adhesion value from
surface.dat and surfinfo.dat. Automobile steering applies the signed
square stick response and the speed limit from CAutomobile::ProcessControl.
Reverse, countersteering during a slide and handbrake turns retain full
lock. The planar solver caps yaw by combined tyre grip. Bikes retain
their separate steering limit. Driving uses handling.cfg via vehparse and
substeps up to 1/60 s. SPA adds mass, traction loss and damage multiplier
to the six vehicle rigs. Two additional parked slots hold a BMX and
NRG-500 near the start. They share the vehicle controller with narrower
collision probes, separate wheel radii and speed-dependent lean. Forks,
wheels and the rider inherit chassis roll. The BMX and BIKES animation
packages supply seated and riding poses and left/right mount clips.
Dismount reverses the mount clip. The player and controlled vehicle
bypass distance culling because the stored on-foot position can be far
from the current seat. The rear axle anchors wheelies and the front axle anchors stoppies.
The converter reads both angle limits from handling.cfg and bakes
forward and backward poses. The CBike approximation integrates pitch
rate using the two stability multipliers from handling.cfg. Speed,
steering and stick pressure determine lift. Crossing the balance limit
cancels the run and triggers the rider fall. Pitch reduces steering authority. PSP
tracks time and ground distance locally using the bike criteria of
04FC, 07F1 and 07F2. The HUD shows the run after 200 ms. On landing
the WHEEL rules pay one dollar per five metres after five seconds on
the rear wheel or per two metres after two seconds on the front wheel.
Hops, impacts and dismounts cancel the attempt.
BMX hops integrate height above streamed ground with gravity, raised
terrain probes and a ceiling ray. Hard impacts detach the rider after
the physics substep. The rider slides against terrain and vehicles
while BIKE_fall_off plays, then uses getup if still alive. The BMX has no engine or fuel fire.
The NRG uses idle and rev samples from GENRL bank 124. Lateral speed persists across yaw changes.
The handbrake lowers grip during turns. Three discs per vehicle resolve
driver contacts with mass-weighted impulses. Traffic moves under recoil
for 0.65 seconds before returning to its path. Wall push normals distinguish
crashes from terrain stalls. Impacts and bullets deplete 1000 condition
points per car. Low condition reduces acceleration and zero disables power.
Smoke starts below 600 health. Below 250 a five-second countdown
leads to a single car explosion. SPA stores the GENRL fire loop and
two explosion layers from bank 52. The PSP uses the PC nine-metre
radius, distance falloff and collision ray to evaluate blast damage.
Both offline solvers advance fires before applying new blasts, so secondary
fires age on subsequent simulation steps. The shared damage helpers gate
tyre events on new punctures and keep the final engine health point until
detonation. DS uses the same tyre mask and five-second threshold in ms. The driver dies
if still seated. Wrecks keep collision for 20 seconds, with a longer
lifetime for patrols whose deployed officer is still nearby. The PSP
draws a darkened shell with the front doors removed and depth-tested
camera-facing smoke, flame and blast particles.
Jump height offsets the body and collision spheres
above the terrain probe. The analog stick controls movement or camera with
L held. Triangle enters and exits, Cross sprints or accelerates, Square
jumps or brakes and R applies the handbrake. No gameplay VM is linked.

Drive-by mode uses the SMG slot, two seated PED clips and three BIKES
clips. The D-pad selects a side or the NRG forward view. Circle fires
from the seat and the trace excludes the occupied vehicle. Cancelling
restores the previous weapon. The BMX keeps its hop.

Revision O reallocates twelve player frames from the left and right door
open and close clips to FightA_3 and FightA_G. Each door clip retains five
interpolated samples. The player and PC clients use melee.h hit and chain
ticks. A surviving finisher victim falls, stays down for one second and
recovers using reversed fall poses. A ground kick rechecks the target
and extends the hold. The PSP keeps the same 22 MiB actor allocation.

src/game/combat_rules.h defines standard stats for weapon IDs 22 through
40, magazine refill, reload ticks and pellet damage. DS uses four weighted
rays for shotgun hits on pedestrians. The PC clients and PSP share fire
restrictions and ground attack reach. Online aim always bypasses lock-on.

On foot, Circle attacks and R selects visible pedestrians. SPA includes
three punch clips, a ground kick, Colt fire and reload over the idle base, and pedestrian
hit and fall poses. The converter stores one static mesh per gun,
muzzle offsets from the gunflash frames and the right wrist (bone 24)
for each player and armed NPC pose. The runtime interpolates the wrist
with the same weights as the body. Ten firearms use standard skill magazine
sizes, damage and loop intervals. The converter bakes the RIFLE, SHOTGUN
and BUDDY firing loops, reload poses and GRENADE throw. The sawn-off
shares the BUDDY poses with the SPAS. Shotguns trace 15 pellets (four for
the SPAS) and accumulate damage per pedestrian before resolving hits.
Three independent grenade slots advance at up to 1/60 s per step. After
2.5 seconds each uses the vehicle blast damage and occlusion checks
within nine metres, even after a weapon swap. A six-entry
impact pool draws depth-tested dust, sparks and hit particles. Muzzle
flashes follow the transformed barrel except on the silenced pistol. Shots use the local COL segment query and oriented vehicle
boxes within 13 m. Melee contacts resolve during the swing. Dead peds
stop blocking movement and release their pool slot after eight seconds.
The GU overlay displays health, cash, magazine, reserve and lock or hit feedback.
SPA includes a linear 768 by 768 radar atlas from the 144 exterior tiles,
swizzled weapon icons and a font1 digit sheet. The HUD inverse-rotates
a 64 by 64 circular sample around the player or driver each frame.
One simulated second advances the clock by one minute. PSP uses the shared
wanted rules below and looks up the region at the suspect’s position. SPA adds lapd1, copcarla, an independent police wrist track and
a BUSTED glyph sheet. Two extra car and pedestrian slots serve dispatch.
CWanted permits the second patrol from two stars. Higher levels still
share this two-car PSP pool. veh::Dispatch schedules the first car after
six seconds and backup after nine seconds of eligible pursuit. A failed
road search retries after a second. Stolen vehicles retain their slot.
A bounded search visits up to 64 linked road nodes around the projected
intercept. Local steering and ground probes take over within 14 m.
traffic_route.h checks lane clearance and ignores cars on other decks.
A blocked patrol can retire behind the camera after eight seconds beyond
30 m. Active cars retire behind the camera beyond 72 m or beyond 90 m in
any direction, unless occupied or still supporting a nearby officer.
Officers dismount within the local terrain window. arrest::Hold requires
45 uninterrupted ticks on foot or 120 ticks at the driver door. Switching
modes, moving away or breaking sight interrupts the attempt.
A 2.8 second freeze precedes the Grove Street reset. No lighting cycle yet.
The PSP converter bakes fear, temper and fighting rates from pedstats.dat
for the four resident profiles. Each pedestrian can flee, approach, swing
or return pistol fire. A hit cancels the pending retaliation. Gang members use the shared Colt mesh. The twelve reward slots
hold rotating cash and Colt meshes for 30 seconds independently of corpse
lifetime. Death resets the street after three seconds and preserves cash
and ammunition. The PSP free-roam loop runs without an SCM host.

The SPA converter reads BankLkup.dat and extracts 34 mono PCM16 samples
from FEET and GENRL into the existing checksummed blob. actors.cpp checks
rates and offsets before handing the resident table to platform/psp/sound.cpp.
Gameplay sends sample triggers, pitch and stereo gains through a fixed
single-producer queue. A PSP worker mixes 512 stereo frames per block at
44.1 kHz on one sceAudio channel with linear interpolation. Six fixed
loop voices cover player idle and revs, skids, the nearest moving vehicle
a patrol siren and the nearest vehicle fire. Ten rotating voices play footsteps, weapon layers,
doors, engine start, impacts and explosions. Pause and free camera mute playback
without advancing sample positions. Host tests invoke the same mixer directly.

Android builds the shared SDL client as libmain.so for ARM64. The launcher
imports PC files into the app's external files/game directory or reuses the
ADB-staged copy. SDLActivity passes that path to SDL_main. GL4ES translates
rendering calls to GLES 2. platform/android/touch.cpp owns finger IDs until
release, maps the virtual pad to engine/input_bits.h and sends camera deltas
through the mouse path. In vehicles the touch fire button also holds aim,
leaving targeting manual. The overlay uses a 540-unit virtual height. Frontend
taps select rows through the SCM menu. Multiplayer UI uses SDL pointer clicks
and requests the software keyboard only for text input.

The experimental PortMaster target shares the Pi ARM64 toolchain settings
and compiles the SDL client into build/portmaster/ with PC_PORTMASTER.
SDL creates a fullscreen ES 2 context. The launch script selects the
firmware GL4ES configuration for desktop GL calls. Switch and PortMaster
present a loading screen between startup jobs. platform/portmaster/package.py
checks the GL4ES download, stages the executable and creates a ZIP from an
explicit file list. The SD tree additionally receives the Vita staging
script's subset of original data and the matching PC Low-End pack.
User settings live under sanopendreas/conf on the card.

The experimental Switch target builds the SDL client from platform/pc/sources.mk
with devkitA64 and libnx. Its default data root is sdmc:/switch/sanopendreas/game.
Settings and the dl cache live alongside game/. platform/switch/runtime.c
initializes sockets, loads Mesa desktop GL entry points through SDL after
context creation, and drives the libnx keyboard. The inline keyboard keeps
multiplayer ticks running. Passwords use the modal password preset.
platform/pc/handheld_http.h runs HTTP/1.0 GETs for the server list and radio on
their existing workers. HTTPS shares the model downloader's verified TLS
transport. Redirect approval stays in radio_http.inc. Transfer-encoded
responses are unsupported. Gameplay, SCM and multiplayer use the PC code.
Switch presents a loading label per startup stage and skips world rendering
between loading jobs. Dynamic meshes use the bounded client arrays in
platform/pc/mesh_draw.h to avoid distorted immediate-mode geometry in Ruzu.

```
PC install --C asset_build sync--> game/ --C asset_build convert--> nitrofs/ --ndstool--> build/fat-sanopendreas.{nds,dsi}
                                                                         |                 build/sanopendreas.{nds,dsi} + build/sanopendreas/ (SD)
ARM9 runtime (src/ + platform/nds/): boot -> intro movies -> title -> frontend menu -> loading jobs -> INGAME loop
PC install --engine/original_world.c--> platform/pc/ OpenGL runtime (SDL on foot and driving, Windows explorer)
```

- [Nintendo 3DS](platform/3ds/README.md) uses devkitARM, libctru and
  Citro3D. The build imports platform/pc/sources.mk for the PC free-roam
  loop, SCM bridge, actor, vehicles, traffic, pedestrians, HUD and audio.
  platform/3ds/game.cpp runs staged loading and feeds the shared action
  system. collision.cpp pages world.dwld, entities.cpp adapts the drawing
  calls to PICA, sound.cpp uses NDSP and multiplayer uses SOC.
  During loading, collision.cpp matches the CTR2 placement positions to
  exterior DWLD instances in Q12 coordinates. Each DWLD model slot gets
  the original IDE id and uproot limit. The collision index supplies the
  maximum per-sector reach. platform/pc/roadside.h shares impact thresholds,
  the 64-entry debris pool, fall poses and restoration with Linux and Vita.
  traffic.cpp marks junctions from the CTR2 matrices on 3DS. The renderer
  draws the shared lamp phase only while the pole is upright.
  gpu.cpp uses the PC timecycle light and horizon colors. The PICA vertex
  shader supplies the sky gradient and depth fade to texture stage 1, which
  is disabled before the HUD. START pauses offline for view range and
  effects volume settings. SELECT toggles the multiplayer panel.
  stage.py selects the local runtime files. tools/portable/ctr_world.cpp
  converts world.vw to CTR2 with raw meshes, deduplicated 8x8 Morton-tiled
  RGBA4 textures and per-model bounds. CTR_TEX limits each world texture
  dimension to 64 by default or 128 on request. platform/vita/world.cpp
  culls model spheres before SD reads and loads the tiled data directly
  into Citro3D textures. Mesh and texture caches each have a 6 MiB budget.
  platform/3ds/visibility.h computes the frustum once per frame for the
  map, cars and pedestrians. The side planes track the projection used by
  normal, zoomed and server-controlled cameras. Within a model, successive
  batches reuse the PICA texture binding and stage 0 configuration when
  the resolved texture and tint permit it. Vehicle culling includes seated occupants.
  The player's car always renders. Off-screen pedestrians skip sampling,
  skinning and drawing. Distant actors reuse the last deformed mesh for
  up to two intervening frames, invalidated by a change of actor, motion
  or clip restart. Simulation, animation clocks and SCM continue normally.
  platform/3ds/indexed.h and entities.cpp prepare PICA index buffers
  during model loading. Car geometries keep static float vertices and
  UVs in linear memory. Each actor instance writes its deformed vertices
  once into the frame arena. Batches share a transform and vertex binding
  across materials. Compatible adjacent batches share one draw. A 4 MiB
  linear memory reserve and the immediate path cover allocation failures.
  car_model.cpp selects the existing chassis_vlo beyond 48 m on 3DS.
  In multiplayer the desktop and Vita renderer uses platform/pc/entity_view.h
  to cull vehicle and on-foot avatar bounds before submitting geometry.
  world_view.c supplies the final camera after fixed views, sway and zoom.
  The normal online switch distance is 42 m (32 m with low_end). Zoom
  extends it and the return threshold is 88% of the switch distance.
  Only intact, untuned road cars with closed doors and no occupants or
  seat transitions use the simplified chassis. A per-frame seat map
  skips the peer scan for empty vehicles. Off-screen headlights can still
  illuminate the road. Render decisions never release active slots or
  change the geometry used by collision, bullet tests and SCM queries.
  Actor parts allocate inverse matrices for the actual DFF bone count.
  The CPU skinning buffer holds output vertices and pre-scaled float weights.
  DFF weights originate as floats, so converting the parser's doubles back
  after scaling by 1/4096 preserves the original runtime multiplier.
  NPC and network skins size bind data and the idle pose to their rig.
  They release the source hierarchy, inverse matrices, normals and colors
  after conversion. Equal texture names within one skin share a GL handle.
  Different dictionaries and downloaded skins remain isolated.
  Online skin slots also build an optional reduced index list at load time.
  Short edges with matching first bone indices can collapse in the bind
  pose. The list must retain all materials and save at least 10% of triangles.
  Remote on-foot skins use it beyond the camera LOD range (28 m on 3DS),
  skipping contact shadows there. CJ parts keep their original topology.
  All meshes keep the original rig. A stamp on each part permits vertex
  reuse only when the final bone matrices match byte for byte. Hit and
  attachment transforms remain per avatar. Desktop and Vita use indexed
  triangles for online skins, with a bounded fallback for large Vita meshes.
  Name tags reserve screen rectangles in distance order, with server IDs
  breaking ties. Chat bubbles keep their own visibility and range checks.
  platform/3ds/metrics.h tracks CPU work and Citro3D drawing time for the
  bottom screen and the separate 3ds-benchmark executable.
- [Multiplayer](MULTIPLAYER-TODO.md) is opt-in on Linux, Vita and 3DS.
  `src/multiplayer/client.cpp` validates settings and parses public UDP info
  replies. After the info reply the editor sends one optional rules query
  per selected endpoint. It times out independently after 1500 ms.
  The parser publishes version, allowed_clients and artwork together after
  validating the entire reply. Unknown or duplicate capability values give
  no hint. The Join Game hints never block a connection, change protocols
  or enable downloads. Disconnect clears the displayed rules. The editor
  and Config validation use the default PlayerPool alphabet in nickname.h.
  A connected datagram socket in `platform/{pc,vita}/udp.cpp`
  selects the peer. `platform/pc/multiplayer.cpp` handles shared editing,
  persistence and drawing through the HUD. F4 on Linux and Start then
  Triangle on Vita pause gameplay. The Internet tab in DirectoryPanel
  reads api.open.mp/servers through platform/pc/directory.cpp on a background
  thread (curl on Unix, HTTP:C on 3DS, and native sockets with the shared
  mbedTLS client on Switch and Vita). Switch looks up public hostnames
  without Nintendo service discovery and uses zero send flags for Ruzu.
  Both handheld clients verify the hostname against the bundled CA roots.
  The directory parser accepts up
  to 2048 rows in a 512 KiB reply. A completed snapshot can be reused from
  servers.json in the settings directory. Filtering and sorting use row
  indices. Only a highlighted address receives an info query after 250 ms.
  tools/tests/mp_classic.py distinguishes the two classic Linux 0.3.7-R2
  packages by executable digest. It records query results, server-side join
  and spawn callbacks and client dialog receipt independently.
  LAN broadcasts info queries on the configured port and 7777, and pins
  loopback first. Favorites and 16 unique recent joins use F and H records.
  History is updated on entering Playing. Direct Connect checks 127.0.0.1 first
  using the last local port when selected, otherwise 7777. For a saved
  LAN or remote endpoint the loopback check gets up to 350 ms before
  querying the saved address. The initial check never changes the join
  target. The info query retries twice at one-second intervals and refreshes five seconds
  after each valid reply. Join Game closes the query and starts a separate
  4057 or 4062 session on the same transport. The optional c query reads
  up to 100 names and signed scores separately from the online roster.
  The browser stores up to 32 unique address and port pairs. Endpoint
  accepts IPv4, localhost and ASCII DNS names, including a pasted port.
  ServerLookup uses a dedicated IPv4Resolver worker with an eight-second
  polling deadline. The worker owns its buffer even after cancellation.
  Queries and joins pass a numeric Config to the transport. History and
  favorites retain the entered name and match it case-insensitively.
  After the original three config fields, CP stores the browser-wide
  code page. Each favorite has one line starting with F, a host
  and a port. Only opted-in entries append a space and the cleartext
  password. Session packet 11 appends a terminated password only for
  protected joins. SAMPFUNCS 0B39 returns the address and numeric port,
  0B3A the InitGame hostname at bit 395, using 16-byte SCM text labels.
  `src/multiplayer/session.cpp`
  handles framing, session negotiation, class selection, spawn RPCs and
  outgoing on-foot snapshots. SDL, 3DS and Vita feed pc_sample_pad before
  movement. VehicleHost reads the same sample for SCM 00E1, 00E2 and 0494.
  Session queues up to eight key or direction changes between snapshots,
  retaining the newest stick magnitude per change. Overflow starts a fresh
  queue with current input. Packets 207, 200 and 211 carry two signed axes,
  the button mask and one additional key in the top two weapon bits.
  Seat changes discard old samples. Chat and modal UI send neutral controls.
  The shared frontend calls Session::service
  for up to three retries (2, 4 and 8 s) after transient failures in a
  joined session. Retry uses the selected endpoint and the browser's
  current password. Leaving cancels retries. Session::update alone never
  reconnects. RPC 40 resets game state while retaining the roster, chat,
  socket and delivery windows. RPC 139 starts class selection again.
  RPC 128 with a false selection flag enters ClassDenied. Retain the
  previous RPC 68 spawn data, hide the class actor and keep server UI and
  camera controls active. Confirm retries the class request. Left and
  Right select another class. Neither path requests a spawn until a valid
  class is selected. An active server dialog, menu, TextDraw selection
  or spectator camera extends the pending setup deadline while traffic
  continues. Ten seconds of network silence still ends the connection.
  RPC 129 decisions 0 and 1 apply only to an outstanding spawn request.
  Spectator takeover cancels that request. Decision 2 forces a spawn with
  the latest spawn information. SAMPFUNCS 0B61 tests whether the player is
  alive and spawned outside spectator mode. 0BD0 sends a normal request
  from class selection with no modal open and waits for approval.
  InitGame decodes the unaligned server settings and 212 vehicle flags.
  Aim sync uses the advertised interval (10 to 1000 ms, otherwise 50 ms).
  Packet 203 has an independent sequence window. Accept vertical aim
  without losing yaw, reject nonfinite camera data and retain camera mode,
  zoom, aspect and AimZ. Weapon state 3 starts one upper-body reload per
  transition. Repeated aim packets keep the pose alive without restarting it.
  Both edges of reload bypass the normal outgoing aim interval.
  Remote shots latch their weapon animation duration when they arrive.
  A weapon switch or newer reload cancels the visual recoil while preserving
  the bullet serial for duplicate detection. Ordinary remote crouch transitions
  use the local 140 ms PED blend. Scripted clips keep their own blend rates.
  Foot, driver and passenger sync use 15 ms on LAN. Otherwise the
  advertised interval grows by one millisecond per streamed peer,
  including deferred peers regardless of server ID. Changed pad axes,
  buttons and selectors bypass the interval on foot and as driver.
  Passengers consume queued edges on the vehicle clock. Session compares
  serialized movement and aim separately and refreshes unchanged data
  on the first eligible tick after 500 ms. Fire and critical vehicle
  damage bypass duplicate suppression. After a manual entry or seat
  switch, packets 200 and 211 can confirm the current seat at the next
  two vehicle intervals even at rest. Each confirmation samples current
  controls and position. On foot, the idle camera sends
  every second. Active aim uses the advertised aim interval in wire lag
  mode 0 and 100 ms in modes 1 and 2. Shots retain immediate aim updates.
  The 0.3.7 client reads the multiplier without applying it to these rates.
  Two spare vehicle requests can preload models flagged by InitGame.
  Live vehicles take precedence. Disabled lag compensation suppresses BulletSync.
  Mode 0 sends the firing ray through AimSync (203). A remote fire bit
  in 207, 200 or 211 uses at most one shot per aim sample, limited by
  the shared 60 Hz weapon interval. Require movement within 150 ms and
  aim within 200 ms. Reject reloads, handcuffs and distant aim origins.
  Trace the current local pose in the foot or seat frame, falling back
  to head and torso capsules if the skeleton is stale. Clip the ray to
  the nearest visible vehicle or player using pc_weapons::traceVehicle
  for wheel cylinders, chassis spheres and seat windows. Check map and
  dynamic cover before reporting TAKE via RPC 115 or applying a car hit.
  Only the driver commits remote vehicle damage before the next drive
  update (health in 200, changed tyre bits in RPC 106). The shooter
  handles empty vehicles. No historical pose
  matching occurs in this mode, so moving targets can leave the ray.
  For modes 1 and 2, reject self hits, unknown bullet target types and
  entity offsets outside ±300 m per axis before playing the shot.
  Mode 1 encodes impacts in the target's local axes using HitFrame in
  `src/multiplayer/hit.h`. Mode 2 subtracts position only. RPC 115
  uses the last rendered HAnim pose for players and actors. The manual
  shot ray intersects capped limb cylinders and the head sphere in model
  space. Start the intersection calculation 25 cm before the nearest
  projected joint for long rays to preserve precision at limb edges.
  A world obstruction still caps the ray. The seat dummy defines
  the occupant origin. Apply the side-facing van rotation to the bones and
  the live car basis to the ray. Hidden seats provide no manual target.
  Live traces use fallback zones for missing or stale poses (over 150 ms).
  For on-foot and seated hits, HitHistory keeps the last 16 local rendered
  poses sampled at least 25 ms apart. BulletSync lacks a shot timestamp.
  Match the reported impact and original offset to the nearest pose
  within 0.55 m and 400 ms, preferring the newest on ties. For gaps up to
  75 ms, project the impact onto the path between consecutive samples.
  Interpolate the centre, orientation and shared joints at that fraction.
  The minimum projected travel is 1 cm for player poses and 10 cm for
  vehicle poses. This includes slow steps during stance transitions.
  Skip large displacements and rotations. Vehicle hits use the same
  projection before transforming wheel offsets. Mode 1 rotates
  the offset to world space for comparison. Mode 2 transforms the offset
  to the historical local axes for limb classification. Without a match
  use the live pose and fallback zones. Clear history on session start,
  relocation, vehicle or seat change, correction, spectating, death and
  respawn. A seated pose uses the seat dummy as its origin. VehicleHistory
  samples the same time window independently of occupant rendering. Mode 2
  matches the reported centre (point minus wire offset) to recover local
  wheel coordinates before rotating the impact onto the live vehicle.
  History never rewinds the simulation or changes the damage amount.
  Recheck the original ray against loaded map geometry and resident solid
  server objects and vehicles. Skip the shooter and target cars. In both
  lag modes, use the matched local player or vehicle sample to date the
  impact. Near ties spanning more than 50 ms make the time ambiguous.
  For an ambiguous player position, a second match compares the reported
  contact against historical limb and head surfaces. Require at most 5 cm
  of root error and 3.5 cm of surface error. A unique interval can distinguish
  a head hit before a stationary player ducked from a later torso hit.
  Repeated matches spanning more than 50 ms leave the impact time unknown.
  Still use the best surface contact for the limb report. This keeps a
  standing shin hit from becoming a torso hit during a crouch transition.
  With a usable time, trace third-party vehicles at their recorded position,
  heading, pitch and roll. Keep 64 rings of 16 resolved solid prop poses,
  keyed by scene slot and generation, including moving parent objects.
  Exclude accessories carried by vehicles or players. Require a cover
  transform at the inferred time. Interpolate between bracketing samples
  up to 75 ms apart, rejecting jumps beyond 0.15 m plus 90 m/s of travel
  and large rotations. Vehicles follow the shortest yaw and roll arcs.
  Props interpolate normalized quaternions on the short arc to retain
  rigid collision axes. Otherwise use a sample within 25 ms or a transform
  known to have held since then. Without timing evidence, require 400 ms of stability.
  Missing models and discarded tracks cannot reconstruct moving cover.
  Blocked shots consume their serial before returning, so retransmission
  after cover moves cannot cause damage. When a newer sync snapshot
  overtakes packet 203 or 206, dispatch within 16 indices of the next
  expected channel index without moving that index. Per-player serial
  checks reject stale aim. A 16-bit mask tracks the preceding 16 bullet
  serials across wrap. For 150 ms after the newest shot, unseen older
  rounds can still hit once without restarting recoil or changing aim.
  Multiplayer keeps fractional health and armour corrections. Weapon damage
  retains its existing point accumulator until spawn or a server correction.
  SCM integer queries continue to truncate values. InitGame instagib applies to peer firearm hits after team checks.
  Aim and bullet sequence checks preserve newer aim and reload state across
  reordering. On foot, outgoing offsets use the displayed peer transform.
  Incoming damage checks the original ray against loaded static map geometry
  before applying damage to the local player or driven vehicle. The shooter
  traces live cover and the receiver checks available history. SCM 06BD and weapons share the
  vehicle sphere trace including pitch and roll, and use fresh peer poses.
  Manual exits from moving road vehicles check door access and landing
  clearance. CVehicle::CanPedJumpOutCar speed limits are converted from
  50 Hz units to m/s. Cars use squared speeds 250–1250 and bikes start
  at 175. Stage::JumpOut keeps driving until CTaskSimpleCarJumpOut's
  release threshold (70 ms for cars, 350 ms for bikes and quads).
  On a forward manual BMX or motorcycle jump, check the ground and
  clearance behind the moving rear tyre at input and on each exit tick.
  A short arc moves the rider back relative to the saddle. The driverless
  bike coasts upright until it slows below 4 m/s or leans past 0.85 rad.
  These limits and the arc approximate the motion. Impact ejections and
  scripted bailouts keep their side exits. PC_TEST_DRIVE with PC_TEST_RULES
  and PC_TEST_BIKE covers rear clearance and coast on models 481 and 522.
  The walker keeps the PED rollout cursor (1052/1053) and applies both IFP
  root axes plus the initial speed shift, decayed by 0.96 per 50 Hz tick
  through 450 ms or 733 ms respectively. Getup uses GETUP_FRONT (1156).
  A clean exit has no fixed damage charge. Hard landings use the normal
  fall rules. Tests check forward travel in each quarter. Drivers leave
  their vehicle coasting. Online exits use RPC 154 and on-foot sync.
  PC_TEST_DRIVE=1 PC_TEST_ROLLOUT=1 exercises the offline exit in pc_walk_test.
  Run `python3 tools/tests/mp_combat.py ~/OmpServer` after building the Linux
  walk test for two-client cover, damage, hit reactions and exit checks.
  Fire once each at a standing, moving, crouching and jumping target.
  After 80 cm of lateral movement the test aims at head height and checks
  RPC 115 body part 9, SCM weapon damage and attacker attribution. The second
  trial delays server traffic to the target by 65–105 ms and requires all
  four damage reports on both clients. The third adds packet loss by dropping
  every seventeenth server datagram during play. Lost BulletSync can reduce TAKE reports.
  Local chat radius filters RPC 101 when both positions are known. Server
  messages and commands stay independent of proximity.
  The online HUD respects zone visibility and weapon input checks the
  interior weapon flag. RPC 50 displays incoming commands as server text.
  ChatControls in platform/pc/multiplayer.cpp consumes interactive
  client commands before network queuing. SCM 0AF9 and dialog replies
  bypass this dispatch. Session stamps 100 incoming lines at receipt.
  The editor recalls 16 recent messages and local commands. Server
  commands are excluded to avoid recalling credentials. Only numeric
  preferences go to multiplayer.cfg.chat. Platform frame loops apply
  the online FPS cap and request numbered BMPs beside multiplayer.cfg
  using GL readback on Unix/Vita and the rotated 3DS top framebuffer.
  Local input and SCM 0AF9 share a four-line FIFO. Each service tick
  can submit one line of up to 128 bytes via RPC 50 (slash) or 101 (chat).
  Invalid formats skip through PARAM_END to preserve VM alignment.
  Allow 60 s for a live mode reload, with the normal 10 s silence limit.
  RPC 60 follows CGame::SetTimer. With the HUD clock stopped, the low
  30 bits anchor the radar zone flash phase and GET_GAME_TIMER (01BD).
  A running HUD clock ignores new samples. WAIT, physics and network
  timeouts use local time. Leaving multiplayer removes the VM offset. Legacy RPC 161 sets the objective on a
  nonzero flag and always applies the lock. RPC 24 replaces both flags.
  TODO_SAMP.md tracks game packet and RPC IDs. The diagnostic mask only
  controls logging. Unknown IDs log once per connection, without payloads.
  `src/game/entity_limits.h` sets the remote
  player, vehicle and object capacities to 128/64/768 on desktop,
  96/32/640 on x86 LowEnd and Pi builds,
  48/20/384 on Vita and 40/16/320 on 3DS. DS keeps 12 vehicle handles.
  VehicleMask covers all vehicle slots for SCM links, hoists and
  packet 210 trailer ownership. Desktop uses 64 bits while smaller
  profiles retain 32-bit links and DS retains 16-bit hoist masks.
  Server IDs index one-based slot maps, with zero meaning absent.
  The shared mp_render_plan filters server placements and pickups by
  camera range once per draw. It links visible entries in eight-metre
  bands (248 m and farther share the last band) for near-first stock mesh
  reads. Rendering retains the original order. The world keeps a quarter
  of the mesh read budget rounded down, plus unused object reads.
  Spectator mode also uses the camera for custom model streaming.
  Deferred extends the active pools to 200 players, 700 vehicles and
  2000 ordinary objects and 2000 attached player accessories. Objects
  and accessories share active draw slots and have separate admission
  counts. Each queue stores its first 32
  overflow slots inline and allocates further pages of 32 on demand
  through TAG_WORLD. On insertion of the 33rd waiting entity, each queue
  allocates a chained ID index (four bytes per possible deferred slot).
  Links refer to stable slots independently of FIFO order. Priority swaps
  rekey the deferred entry, including forced vehicle assignments. Allocation
  failure preserves linear lookup. Deferred tracks the occupancy of each
  page in one byte. An empty overflow page is freed immediately without
  moving surviving entries. The free tail of the FIFO supplies resident
  holes before a discarded page is reallocated. The ID index is released
  when the queue shrinks to 16 entries and rebuilt at 33. Disconnect
  releases all overflow storage. Incoming
  updates can reach queued state while gameplay sees only active handles.
  Stream-out cancels queued entries or promotes the oldest waiting entry
  to the freed slot. Every 100 ms each saturated pool may also exchange
  up to four players, four vehicles and eight objects on desktop and
  LowEnd builds. Vita and 3DS exchange up to two, two and four respectively.
  Rank each pool once and preserve queue order on ties. Require a 20%
  distance advantage from the player or spectator camera for ordinary
  swaps. Protect riding, boarding, surf, attachment and edit targets.
  Rank nested attachments by their active root, including its player
  or vehicle. Camera, edit and surf chains give their root entity priority
  in the player and vehicle pools too. Missing or cyclic chains do not
  reserve parent slots. A successful RPC 44 replacement or RPC 47 removal
  clears camera bindings and rider links for active and deferred peers.
  RPC 70 promotes its vehicle immediately. Camera and editor requests
  (81, 116, 117) promote deferred objects and their parent chains up
  to 32 levels, rejecting cycles. Interior and position RPCs reset
  the 100 ms timer. For SetPlayerPosFindZ the destination gets priority
  before the first ground query. The server controls virtual world
  membership by sending object creation and removal events.
  On Vita and 3DS, mp::StreamProfile checks for a writable
  stream-profile.csv beside the world pack on the first playing frame.
  When enabled it appends five-second samples of frame intervals, peak
  tagged world bytes, tracked allocations and active/queued counts.
  The profiling path never changes pool limits or session traffic.
  Online positions use the open.mp readPosVEC3 limits in
  `src/multiplayer/coordinates.h` (absolute X/Y below 20000, Z strictly
  between -1000 and 200000). RPC 17 limits exterior player movement
  independently of object streaming. On crossing a limit the walker or
  local driver clamps to the edge, rises 0.04 m and receives 10 m/s
  inward and 5 m/s upward if moving across the edge. Preserve tangential
  velocity. The warning occupies GameText style 5 for one second.
  On foot the 01B9 host selects fists without removing weapons and the
  083C launch path applies the impulse. Passengers and spectators follow
  their targets. For RPC 13, gather the destination
  column even when the previous player position lies outside the sector
  range. Filter the shared online sector by individual instance bounds.
  Long online ground probes in pc_scm::groundZ (02CE, 0819) skip empty
  space using those bounds and trace overlapping 512 m segments to keep
  the fixed-point transforms and hit fractions within range.
  Resolve handles by server ID
  after exchanges. If both pools fill,
  a new stream-in is required for additional entities. Disconnect clears
  the queues. The client tracks remote players
  using RPC 32, 163, 138, 153 and 166. Packet 207 updates position,
  quaternion heading, health, armour, speed and weapon. Discard stale
  message numbers and interpolate for the negotiated foot interval
  (15 ms on LAN, capped at 150 ms). After a gap longer than two intervals
  and at most 500 ms, allow a double interval capped at 150 ms for the
  first correction. For sustained, aligned travel, use the projected
  distance and packet speed to adjust the blend instead. For small timing
  errors use a 190 ms correction window. Reduce it to 115 ms as the
  backlog grows, keeping at least two negotiated intervals. Cap the
  resulting aligned blend at 240 ms and the rate factor at 2.6. Bridge gaps of
  501–750 ms only when the next position agrees with prior velocity
  within one metre horizontally and vertically and travel continues.
  Following CRemotePlayer::UpdateOnfootSpeedAndPosition, snap when the
  error exceeds 2 m on either horizontal axis or 1 m vertically. During
  verified continuous motion only, allow the horizontal error to reach
  8 m per axis while recovering from lost packets. Snap on support changes.
  For axes with negligible speed, start corrections at 0.1 times the
  residual per 50 Hz tick and ease into the next snapshot. Moving axes
  keep the adaptive interval to avoid a second acceleration after loss.
  Packet 207 uses the full compressed quaternion. Decay the shortest
  rotation error by 25 percent per 1/30 s with SLERP, including on moving
  supports. Upright turns use the equivalent scalar yaw calculation.
  Apply pitch and roll about the ped centre before sampling hit zones
  and attachments. Heading stays in the outer character transform.
  FootSync preserves the animation flags except for queued markers with
  bit 31 set, which CRemotePlayer::UpdateOnfoot discards. Without an
  explicit animation, use the walk and sprint controls and horizontal
  speed to select the skin or player gait. A jump with positive vertical
  velocity can start a launch, glide and landing sequence. Keep inferred
  clips separate from the received animation ID. Vertical velocity still
  affects position prediction but does not set stride speed.
  Explicit loop, freeze and blend settings apply to network clips.
  RPC 86 retains its own timing.
  FootSync decodes the compressed velocity in metres per second. After
  the interpolation period, predict at most 100 ms or 1 m of extra
  movement. Hold that position until the next update. If the next sample
  trails the rendered point by less than half a metre, suppress movement
  against its velocity until it catches up. Keep the original packet position.
  Compare movement and bullet serials before replacing the equipped weapon.
  A delayed shot still supplies its own sound and hit event. Only the matching
  weapon plays recoil. Reset movement prediction on teleports,
  long gaps and vehicle exits. Riders on moving objects or vehicles use
  the support transform instead of a second velocity prediction.
  Online players have separate animation cursors. Skin 0 uses the local
  player rig. Other IDs use resident pedestrians or an on-demand pool
  (8 extra skins on 3DS, 16 on Vita, 147 on LowEnd and 179 on desktop for one
  local player, all active peers and 50 actors). Load one missing model per tick,
  local player first, followed by a spectated player. When demand exceeds
  capacity, shared models take priority, with distance breaking ties.
  Retry failed loads after 300 streaming ticks. Pending, missing or excess
  models use a stable substitute of the same pedestrian type when possible.
  Every update resolves the requested skin again so a newly loaded model
  replaces its substitute without a new server event.
  src/multiplayer/skins.inc maps IDs absent from peds.ide, including
  smokev (149), and optional multiplayer skins. PC_TEST_SKINS checks
  the 311 assigned IDs and fills the desktop pool with distinct models.
  It then checks that clearing the pool restores the baseline TAG_MODEL
  allocation, invalidates skin lookups and permits a fresh load.
  The weapon loading job indexes the optional local SAMP/SAMP.img in a
  separate archive so multiplayer names cannot shadow base models.
  IDs 300–302 share the stock police dictionaries. IDs 303–311 use
  multiplayer textures. Restage the 3DS game directory for the gta3.img
  subset, full anim/anim.img and filtered SAMP/SAMP.img. Vita staging
  copies the optional archive. Linux reads it from the game directory.
  The animation loader resolves only samp.ifp from that optional archive
  for FishingIdle, including the filtered 3DS copy. It caches one directory
  entry and invalidates it on game root changes. Player and actor clips
  resume at the current animation time after a delayed library load.
  RPCs 86/87 apply and clear named IFP clips, RPC 88 changes the local
  special action. Packet 207 carries special actions and animation indices.
  ClearPlayerTasks (87) clears the remote clip, flags and inferred gait.
  Compare the RPC message number with the last received movement so a
  delayed packet cannot restart a cancelled pose. Hang-up (13) only
  cancels a phone call (11). Report zero during PHONE_OUT. Ignore phone,
  prop and urination starts in vehicles. Enter/exit input also cancels
  dances, hands-up and urination. Duplicate prop grants keep the current
  use clip. Remote cuffs and carry survive transition codes 3 and 4.
  The PC, Vita and 3DS builds share `tools/omp.mk` and `tools/omp_protocol.py`.
  An explicit OMP_RAKNET path or a sibling open.mp checkout takes priority.
  Otherwise the generator checks the SHA-256 hashes of SAMPRakNet.cpp,
  Source/StringCompressor.cpp and SDK/include/anim.hpp in build/mp/open.mp/.
  It fetches missing or corrupt files from pinned GitHub commits unless
  OMP_DOWNLOAD=0. Failed transfers allow a query-only build with a warning.
  A downloaded checksum mismatch stops the build. Atomic replacements
  keep the cache and build/mp/protocol.h safe across concurrent targets.
  tools/omp_protocol.py reads the optional SDK/include/anim.hpp table.
  Walking, running and sprinting use PED IDs 1266, 1231 and 1246 in
  packet 207. A jump starts with JUMP_LAUNCH (1197), advances to
  JUMP_GLIDE (1195) while airborne and uses JUMP_LAND (1196) on contact.
  Collision physics controls the trajectory. The launch and landing clips
  play once and the network avatar follows the local playback time.
  On foot, the PC, Vita and 3DS ports use the same 60 Hz movement
  controller. A jump probes a ledge with COL wall, landing and clearance
  tests before launching. The controller anchors motion to the lip and
  selects a reach above 2.02 m, a pull above 1.45 m, then a stand and
  finish or a vault with a gravity-driven landing for thin obstacles.
  Each climb caches two world-space wrist targets from COL. Local skins
  use a two-link arm solve after pose blending, with limited clavicle
  motion and independent release times. Remote players use the network
  clip without applying the local player's contacts.
  SCM 078F starts the same sequence and 0A29 queries it. Local foot IK
  uses one COL probe per supporting ankle and adjusts the rendered pelvis,
  knees and foot angles without moving the physics body. The landing
  controller chooses JUMP_land while running and FALL_land at rest.
  Falls above 12 m/s use the DS impact curve, bypass armour and record
  cause 54 for 031D, respecting collision proof 02AB. Above 20 m/s,
  KO_skid_back leads to a 700 ms hold and GETUP. 0818 clears on landing.
  The multiplayer client sends the PED animation IDs and self damage using cause 54.
  Diving uses the attack edge, pitch steers
  vertical movement, and breath runs down at 10 units/s and recovers at
  18 units/s. The HUD shows breath while depleted. Drowning uses damage
  type 53 and bypasses armour. The SCM host exposes player swim, climb,
  jump and crouch state to the existing handlers. NPC movement tasks
  still have separate support limits.
  The multiplayer client sends the PED and SWIM clip indices via packet 207 and reports
  crouching as special action 1. Server animations take priority and
  RPC 15 controls local input. The server needs no custom RPCs.
  Packet 207 carries unarmed stance 1142 and punch IDs 1136–1138.
  Network avatars play the PED clips independently of hit reports.
  Story and YOLO use CJ's walk and run. Multiplayer reads UsePlayerPedAnims
  from InitGame bit 2 (one-based). Skin 0 and servers enabling the flag
  use the player group. Otherwise the sixth field in data/peds.ide selects
  the walkcycle in data/animgrp.dat. During pedestrian loading, resolve
  walk, run, sprint and idle against the open.mp animation table and load
  one unique clip per step from ped.ifp or skate.ifp. Missing clips fall
  back to the player set. Packet 207 and SCM 0611/0613/061A use the actual
  clip. Walk and sprint keys follow the motion even if two states share
  a clip, as they do for skaters. Skins 300–311 use the SAMP.ide groups
  embedded in the alias setup. The R5 alias overrides select fatman
  for Big Bear (5), woman for Kendl (65) and man for Claude (299).
  Ordinary cycles retain their authored rate. Local and remote gait
  changes map the current foot phase, including fractional ticks, to the
  new clip duration. FootSync carries the clip ID, so each receiver keeps
  its own clock. Phone and held-item overlays keep a separate leg cursor.
  Jump takeoff uses the weighted walk/run/sprint phase plus 0.367 cycles
  to pick JUMP_launch (1197) or JUMP_launch_R (1198) once per launch.
  SCM 0393/0612/0614 control speed, pause and seek on the active named
  player clip. Changing clips resets speed and pause. Scripted animations
  retain their own playback state. Ambient NPC tasks still have limited
  playback controls. Releasing sprint into idle selects RUN_STOP or RUN_STOPR
  by foot phase. Movement interrupts the stop. Duck and gun strides track
  actual travel. Explicit server clips retain their rate.
  On foot, Story, YOLO and multiplayer share the upper-body gun overlay and
  27-tick firing stance after a tap. Ordinary aiming raises the weapon
  over 250 ms. A shot immediately reaches full pose weight. On release,
  lower the arms over ten simulation ticks without extending the aim flag.
  Remote avatars use elapsed session time for the same transition. The
  upper-body clip and joint rotations share this weight. Guide the elbows
  outward, tilt the chest for long guns, direct the neck toward the shot,
  align the wrist with the DFF barrel (+X) and sights (+Z), then update
  CJ's shoulders. Reloads retain their IFP pose.
  SA:MP RPC 34 selects single or twin guns per player, including peers
  outside streaming range. Skill 999 or higher enables two Colt 45s,
  sawed-off shotguns, Micro Uzis or TEC-9s. The last two share skill 6.
  The second model uses the left wrist (34). Session stores all eleven
  RPC 34 levels in 14 bytes per player, including peers outside streaming
  range. Quit and restart clear skill overrides before IDs are reused.
  Offline 081A sets the tier directly (default standard).
  The shared client reads weapon.dat during loading. Skill thresholds
  select movement speed and separate move-aim and move-fire flags.
  Offline lock-on uses the tier's target range (column C) for pedestrians
  on foot. Models 357 and 358 map to weapon IDs 33 and 34, leaving
  the TEC-9 record (372) intact. Projectile reach stays independent.
  Inside the camera cone, CPlayerPed::EvaluateTarget ranks pedestrians
  by 0770 priority, horizontal angle and the fourth root of distance.
  Combat poses and pursuit state approximate the kill and arrest tasks.
  Online aiming remains manual.
  The same rows supply standing and ducked loop start, end and fire
  frames. weapon_pose.h converts 30 Hz markers to 60 Hz sampling ticks.
  Both local and remote upper bodies select the corresponding standing,
  crouched, poor-skill or dual-wield clips from the existing IFP blocks.
  Missing variants fall back to the base clip. The on-foot shot clock
  keeps the pose for at least 27 ticks and through the fire-to-end
  interval of longer loops, independently of cooldown. Drive-by poses
  retain the shorter 27-tick window.
  Reload clips blend over up to seven ticks at either end, reducing arm
  IK by the same weight. Only the upper body receives the reload layer.
  PC_TEST_WEAPONS captures reload entry, midpoint and return. PC_TEST_GRIPS
  covers 17 poses and the loop and recoil timing helpers.
  Sprinting suppresses aim and fire while weapon timers keep advancing.
  Standing gun movement uses PED GunMove clips 1160–1163 and sends
  travel velocity independently of facing. Cache each clip's mean speed
  from its horizontal root displacement and duration at load time.
  CTaskSimpleUseGun::ControlGunMove limits each local axis by 0.07
  per 50 Hz unit. Keep fractional commands below the 0.1 threshold.
  Blend directional speeds by absolute axis weight and use the weapon
  playback multiplier except for bAimWithArm. Local and network playback
  follow measured displacement. For diagonals, sample the perpendicular
  PED clip at the same phase and blend rotations and root height before
  the upper body weapon layer. Packet 207 carries the travel axes for
  peers to reconstruct this blend.
  CTaskSimpleDuck uses GunCrouchFwd/Bwd stride lengths with a 0.6
  minimum playback rate. Untargeted crouch turns into the input direction
  and uses the same forward stride as aimed movement. Full lateral aim input starts one Crouch_Roll
  per press (1069/1070). Apply its XY root delta through walking collision
  and suppress firing until the last key. PC_TEST_AIM checks acceleration,
  four directions, diagonal travel, both rolls, ammo and sprint suppression.
  Online fallback poses accumulate fractional ticks between frames.
  Local combat clips blend over 125 ms, with the previous pose weight
  normalized by the selected transition length. The recoil timer runs
  independently of the post-shot stance, including drive-by shots.
  Crouching peers use the lower two hit spheres for weapon traces.
  Minigun rendering draws the body and the minigun2 child separately.
  The child's inverse rest rotation aligns the barrel to the wrist, and
  each player tracks spin speed and angle using 50 Hz time units.
  The paired knife attack uses animation 747 for 160 ticks. A stationary
  victim can play 745 during the approach. The attacker's fire edge at
  tick 134 triggers a fresh distance, facing and line-of-sight check.
  Both clients infer the nearest eligible player from streamed poses.
  The target can move away before contact. Only a validated finisher
  bypasses team protection and armour. Local death plays 746. Ordinary
  melee damage triggers HIT_front (1175) when the victim survives.
  The receiving client keeps the contact animation from packet 207
  alongside the release position. CTaskSimpleFight hit types 1 and 2
  start CTaskComplexFallAndGetUp on a grounded unarmed hit. The victim
  sends KO_skid_back (1208) or KO_skid_front (1209), holds the final
  pose for 700 ms and sends getup_front (1156) or getup (1155).
  Incoming damage interrupts a knife attack before contact. The fall
  and recovery do not send extra damage reports.
  For local locomotion and combat, 0611, 0613 and 061A read the active clip,
  normalized phase and duration in milliseconds from the actor controller.
  Scripted multiplayer actions keep their own animation cursor. The roll
  test toggles crouch with 04EB, reads 0597, checks both animation
  timelines and verifies 02E0 and the 041A ammo count during each roll.
  PC_TEST_MP_POSE switches pistol and Desert Eagle skills via the
  open.mp vehicle fixture. In /tests, Cycle Deagle skill rotates through
  0, 200 and 999. Check movement both before and during each shot.
  The 3DS staging script includes data/weapon.dat. If unavailable,
  the shared client uses the unscaled PED cycle speed.
  The Micro Uzi uses the one-handed Colt clip. Silenced pistols and
  Desert Eagles brace the firing hand. Long guns, launchers and heavy
  weapons place the support wrist in the firing hand's coordinate frame
  before rotating the fingers inward. PC_TEST_GRIPS captures three angles
  per weapon in the Linux walk harness. Scoped views hide the player.
  Local pitch follows the firing camera. Remote pitch comes from aim or
  bullet sync. PC_TEST_AIM checks offline follow-through. PC_TEST_MP_POSE with PC_TEST_MP_CAR checks firing and the
  0613 run/sprint phase on a nonzero skin using the vehicle fixture.
  Local playback follows the combat controller phase. The Linux avatar
  test checks 0611/0613 on a SWAT skin and the observer checks all four IDs.
  Online SCM actors share the clip cursor for 0605, 0611–0614, 061A
  and 0393. 0665 reads the current model. Each avatar snapshots the
  previous local pose before releasing its clip, then blends it with
  the new clip using the association delta. Locked horizontal root
  displacement moves the local player, unlocked displacement only
  offsets the pose. Server snapshots supply remote positions.
  On interruption, snapshotTransition folds the previous blend and the
  moving leg layer into the outgoing pose before releasing its clip.
  Unlocked XY offsets fade with the pose. Locked axes affect the local
  simulation once per tick. Phone, sitting and urination exits advance
  on their own clock even when packet 207 carries a looping walk clip.
  A held item preserves the transmitted walking or running cycle between
  uses. Ignore mismatched drink and cigarette gestures on item changes.
  The shared renderer binds phone, drinks, cigarette, cuffs and jetpack
  to animated bones. Special actions 20–23 hold an item until the player
  uses the enter/exit key or switches action. Fire consumes the input
  before weapons and starts a single BAR drink or GANGS smoke clip.
  Model the 0812 standing drink as a full-body task. While the clip
  plays, discard directional movement and jump input but keep gravity,
  collisions and camera input. Resume held movement as soon as the clip
  ends. Holding the item alone and smoking do not lock movement.
  Repeated use requires 3500 ms. Packet 207 sends the held action and
  the temporary animation index separately. Remote clients start the
  clip on an index change. Item transforms use 070A right-hand offsets.
  The legacy fixture uses 1543 for beer, 1486 for wine, 1546 for Sprunk
  and 1485 for cigarettes. Beer and wine add 1250 points each, capped
  at 50000. One point decays per gameplay frame. Above 2000, camera
  sway is applied at draw time and moving cars can drift under driver
  control. Offline sway reads 052C. Online RPC 35 sets the level and
  packet 205 reports it with the balance from RPCs 18 and 20. Cuffs use an
  iterative wrist constraint with the chain centred between wrists.
  Cuffs and carry also work on skin 0. Phone, park sitting and urination
  play an entry, a loop and an exit. Exit poses never extend the action
  reported in packet 207. Walking while crouched without aiming selects
  the sneak cycle online. SAMPFUNCS 0AFD feeds the RPC 88 handler and
  0B62 reads local or streamed player actions with a validity condition.
  Moving upper-body actions sample pelvis and legs from locomotion.
  Snapshot those same bones on blend-out. Transfer the stride phase
  between locomotion and the leg track when a moving actor starts or
  ends a phone, item or carry clip. Prop placement and transition timing
  still need original-client comparisons. On PC, Vita and 3DS, offline task 07A7
  (also started by pickup 370) and online action 2 select the same
  local flight controller. 0A0C checks the active player task.
  The pedestrian step integrates thrust and drag, tests walls,
  ceilings and floors, and keeps the pack above water. Packet 207
  carries vertical velocity in game units per 1/50 second. The
  jetball frames emit exhaust and the local audio mixer uses GENRL
  loops 138/26 and 143/10. A second spatial emitter follows the nearest
  other pack within 32 m. Player firing uses the current skill tier's
  bAimWithArm flag from weapon.dat. Prefer a loaded Micro Uzi or
  Tec-9, then a pistol or sawn-off shotgun. Restore the old weapon
  unless a script changed the selection. Grounded, stationary players can
  drop the pack. Offline, this creates model 370 with pickup type 5
  and a short collection delay. Online pickups belong to the server.
  CTaskSimpleJetPack::ProcessPed only reads player controls. Pedestrians
  and officers use nominal thrust (80 percent of gravity) until grounded.
  The task owns their pose and suspends their usual decisions. 062E
  reports the live task until replacement, cancellation or death.
  The PC, Vita and 3DS walking solver switches to freefall on an aircraft
  bailout or a sustained drop. Weapon 46 enables deployment with jump or
  fire. Offline bailouts supply it automatically. Online the server grants
  it. Deployment slows the fall progressively, so a late opening can still
  cause impact damage. Landing or entering water consumes the open chute.
  The actor renderer uses parachute.ifp and generates the canopy and lines
  from the opening phase and bank. On-foot sync carries the animation ID
  and vertical speed for peers. SCM 0818 checks player movement or nearby
  ped clearance and excludes swimming and vehicle seats. 0819 queries the
  loaded collision column below the actor and returns zero clearance when
  no ground is available.
  RPCs 36/58 use 3D label IDs 0–1023 for global labels and 1024–2047
  for player-specific labels. Session::TextLabels maps each wire ID to a
  dense index in 64-entry HUD pages. Only received strings allocate text
  storage. Decode before replacing a label. Removal frees its string
  and moves the final entry into the hole. GMX and leave free all strings
  and overflow pages. Draw only live entries and look up attached owners
  by peerSlot or carSlot, checking the current render ID after swaps. Resolve
  player and vehicle offsets each frame. Check range from the local
  player centre to the label or its owner before adding offsets. During
  spectating use the camera for attached owners. Use the rendered seat
  basis and HAnim head sample (tag 5) from captureBones. After 150 ms
  or a posture mismatch use a seated, crouching or standing fallback.
  Add player offsets in world axes and lift by 5% of camera distance.
  Vehicle offsets rotate in all three axes. Project through the active
  camera and apply the server LOS flag at the final label position.
  The local vehicle (17777), world (17778) and avatar (17779) fixtures
  expose /tests as the common demo entry point. Keep mp_test_menu.inc
  beside each Pawn source when compiling. Register future demo actions
  in TestActions so the same handler serves clicks and automated chat
  commands. The menu uses selectable TextDraws in two side columns.
  The visibility fixture opens audio dialog 815 from the right header.
  For gun poses the head's bind-space +X axis is transformed through the
  skin matrix before aiming. The crouched neck offset is preserved.
  Close or cancel restores normal controls.
  To test on Linux, host tools/tests/mp_avatars.pwn on 127.0.0.1 port
  17779. Start build/multiplayer-test --avatars just before running
  PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_AVATARS=1 build/linux/pc_walk_test game /tmp/avatars.
  Set PC_TEST_MP_EXTRAS=1 with the optional archive to check the twelve
  extra models and capture the prop actions. Use --props instead of
  --avatars for the matching observer checks.
  Online weapon slots are separate from the offline loadout. Class gear
  and RPCs 21/22/67/145 feed the SCM inventory and the host operations
  behind 048F, 0555, 01B2, 017B and 01B9. Packet 204 reports ammo changes.
  The shared firearm trace tests streamed peers and map collision. Aim
  (203), bullets (206), on-foot keys and damage reports (115) drive remote
  weapon poses and hits. Visible peers within 55 m get names and bars.
  RPCs 14 and 66 preserve floating-point health and armour in the
  0–255 sync range. A positive fractional health value produces at least
  one in the outgoing health byte. Death checks use the actual health.
  Local bullet damage follows the armour-first rule of 0851, with the
  existing point accumulator and float balance. If a mode sends a lethal health correction within 1.2 s
  of a hit, RPC 53 attributes it to that shooter. A positive correction,
  disconnect or spawn clears attribution. RPC 55 adds server death notices.
  The local death state retains the online scene and chat, clears seats and
  equipment, stops gameplay sync, and plays PC_DOWN under a rising camera.
  RPC 68 stages the next spawn separately from live position and skin changes.
  The three-second hold begins when the death clip finishes on the ground.
  A 2500 ms fallback bounds the animation wait for missing clips, absent
  collision or a headless client. An approved class respawns through RPC 52
  with the staged inventory. F4 during play, jump while dead or RPC 74
  requests class selection after death. A new class needs RPC 128 followed
  by RPC 129 approval. Denial leaves selection active. Server-forced spawn
  can override the hold. Under RPC 124, only player input supplies secondary
  attack in packet 212 and the server controls spectator release.
  Online death never charges an offline hospital fee.
- Interior changes on Unix, Vita and 3DS use one active area in the PC
  SCM host. RPC 156 updates it even during class selection. RPC 118
  reports each change once. Disconnect restores the offline area.
  In 0.3.7 the server controls virtual worlds through stream-in and
  stream-out events. The client has no numeric world ID in that mode.
  In 0.3.DL RPC 48 also selects the world for model downloads and local
  cash drops. Interior changes and explicit world changes invalidate
  movement history, pending contacts, projectile effects and hit tests.
  Repeated assignments preserve the current spatial state. SCM 04BB,
  077E, 0860 and 09E8 use the same area state. 0972 and 088C place
  actors and vehicles by centre. Player placement resets the collision
  gather and walking waits for nearby collision. A blocked arrival
  camera checks alternate angles once, unless the user turns first.
  RPC 12 preserves the supplied centre. RPC 13 waits up to two seconds
  for destination collision in the active area before the SCM 02CE trace.
  It tries the requested height first, then a high trace, retaining the
  supplied height on a miss. RPC 164 supplies the initial vehicle interior
  at byte offset 28. RPC 65 updates it while the vehicle stays streamed.
  Vehicles outside the active area are excluded from rendering, physics,
  boarding, bullet hits and cover tests.
  The local occupied car stays active during an area transition.
  RPC 33 selects restaurant or Ammu-Nation stock through the VM's 075E,
  075F, 0760, 07B0 and 087C data path. Purchases use the local inventory,
  money and health sync. Leaving online play restores the offline shop.
  RPC 119 reports a point picked on the north-up radar atlas. Only the
  server can teleport the player. Unloaded map points send zero altitude.
  VW4 and CTR3 store 96-byte placements with the IPL area at offset 92.
  Both renderers and the collision grids retain area 13 as shared scenery.
  Rebuild both packs together. The 3DS still uses DWLD for collision.
- Server actors have an independent 50-slot stream pool. RPCs 171/172
  create and hide actors, 173/174 apply and clear animation, 175/176
  set direction and position and 178 sets health. IDs 0 through 999 map
  to handles 3000 through 3999. A new stream revision discards old pose
  state even if an ID is reused between simulation ticks. Virtual worlds
  are filtered by the server. Living, vulnerable actors take local hit
  reports via RPC 177, with health updates controlled by the server.
  Actor creation sets NoCritical (0446) independently of damage proofs
  (02AB). Actor animation RPC 173 reports task 0812 through 062E. A
  zero-health actor discards animation requests until revived by RPC 178.
  Server NPCs use the player pool and the NPC flag in RPC 137. Each
  WorldPlayerAdd starts a new stream revision, including when an NPC
  returns with its previous ID and skin between rendering ticks.
  Actors share the player skin cache, animation dictionaries and draw
  path. Requested models are sorted by distance after the local player.
- The PC SCM host reserves civilian slots for 009A until 009B or release,
  retaining the patrol pool for police. Script actors use the same skin
  queue during offline gameplay. 02AB gates damage by cause. 04D7 and
  0575 hold position without stopping script poses. 0575 additionally
  suspends player collision gathering or the held NPC's ground probes.
  0605 uses the shared avatar animation player and releases its clip
  on task cancellation, deletion or shutdown.
- The shared client reads tag distance, line of sight, global tag
  visibility and marker mode from InitGame. RPC 80 gates individual
  nameplates and health bars independently of chat bubbles. After movement
  sync stops, nameplates show [AFK] after 1.5 seconds for moving players
  or 3 seconds for stationary players and passengers. Packet 208 is
  validated before updating the listed roster IDs. In global mode the
  radar follows interpolated peers and falls back to signed coordinates
  outside the avatar pool. An explicit hide or zero colour alpha wins.
  Streamed mode draws current peers only. RPC 138 releases radar state
  and vehicle driver and damage references before player ID reuse.
- RPC 81 uses the resolved scene pose for the camera eye after movement
  and parent attachment. Look-at interpolation remains independent.
  RPC 170 enables camera targeting. The active view ray uses weapon
  body tests and resident object COL in local coordinates. Changes send
  RPC 168 with object, vehicle, player and actor IDs in that order.
  Packet 204 independently reports the manually aimed player or actor
  from the weapon trace. Releasing aim clears both IDs to 65535. The
  local open.mp checkout reads GetPlayerCameraTargetPlayer from the
  weapon field, so verify camera-only player targets on RPC 168.
  Session::retireTarget clears matching reports on stream-out, quit or
  validated ID replacement. Moving an entity between resident and deferred
  pools preserves its identity. Camera and weapon targets clear independently.
  CLocalPlayer::UpdateWeapons checks 13 inventory slots after 100 ms
  since the last send or on a selection or target change. Packet 204
  sends changes, including emptied slots. After 200 ms without a send,
  repeat pending slots and targets once with their current values.
  Packet 205 reports balance and drunk level after more
  than 1000 ms even when both values are unchanged.
  DL RPC 92 drives the SCM 052C camera effect without changing packet 205.
  RPC 35 returns the effect to the reported level. DL RPC 150 and SCM 03FD
  use separate instances of scm::SteeringDelay. Each samples the lateral
  driving axis at physics ticks with up to nine prior samples. Control locks
  clear history. Death, spawn and disconnect reset both DL effects.
  The optional SampSourceClone check in tools/multiplayer/check_samp.py
  compares client registrations with the extra DL table in TODO_SAMP.md.
  RPCs 64 and 125 consume isolated payloads without gameplay side effects.
- RPC 27 selects a streamed scene instance by its projected origin or
  controller focus. The server resolves global vs player ownership from
  ID and model. RPC 117 supplies the scope bit for object edits. The
  editor previews a transform in the scene, snapshots the original for
  cancel and sends updates plus a final or cancel response. RPC 116
  edits local bone slots with offset, rotation and scale, returning only
  a final or cancel response. RPC 28 and server replacement clear the
  preview. SAMPFUNCS 0BCD and 0BCE use the same response encoders.
- The multiplayer scoreboard uses join/quit (137/138), name and colour
  changes (11/72) and signed score plus ping pairs (155). Its roster
  holds 1000 IDs independently of the streamed actor pool. Only the
  scoreboard and stat queries request updates. The first sample is
  immediate. CNetGame::UpdatePlayersInfo waits over 3000 ms between
  requests. Missing samples display a dash and return zero to scripts.
  RPC 11 commits a name only on success (1). The session name appears
  in the joining panel and roster without changing the saved nickname.
  ScoreList rebuilds on roster and score changes or a sort request.
  The default order puts the local player first and skips NPCs. The
  other orders compare names bytewise or signed scores descending.
  A join serial distinguishes reused slots even within one frame.
  A double click must target the same player and the same connection.
  RPC 23 sends a confirmed player selection with source 0 on reliable
  ordered channel 0. The send index survives mode changes and resets
  on a new connection. Server dialogs and TextDraw selection take priority over this local panel.
  SAMPFUNCS 0B2A/0B65 read ping/score, 0BD5/0BD6 query and change
  visibility. RPC 18 applies a signed delta to a 32-bit wallet and
  RPC 20 clears it. The HUD and STORE_SCORE (010B) read the resulting
  signed balance. RPC 133 sets the HUD stars read by 01C0 without
  starting a local police chase.
  For a two-client test, run multiplayer-test --spectated PORT first
  against mp_pickups.pwn and enable PC_TEST_MP_SCORES alongside
  PC_TEST_MP_PICKUPS for the Linux walk test.
- Server physics uses InitGame gravity and stunt settings plus RPCs
  17, 90, 91, 104, 146 and 167. Convert per-tick velocities to metres
  or radians per second using the 50 Hz SA clock. Apply commands after
  seat and position corrections, then consume them once. A driver command
  carries its current vehicle ID so it cannot launch a different car.
  The 60 Hz simulation clamps exterior movement to the server rectangle.
  Ghost mode skips car pairs while keeping world and pedestrian contacts.
  Eligible landings can award a local jump bonus based on height, range
  and yaw. At 60 Hz, pc_scm::sampleStunt remaps tyre order, roll and speed
  to the VM's StuntStats for 04FC/07F1/07F2. A wheelie, stoppie or two-wheel
  run pays once on a controlled landing when bonuses are enabled.
  CPlayerInfo::Process in SA 1.0 qualifies wheelies after 5 s, stoppies
  and two-wheel driving after 2 s. The main.scm WHEEL thread (04FC at
  byte 159922) truncates metres and seconds before integer division.
  Wheelies pay metres / 5, stoppies metres / 2, two-wheel driving
  (metres + seconds) / 2. The server can replace the balance. Offline, the desktop host reads
  70 ADD_STUNT_JUMP records from the SA 1.0 main.scm at byte 206815.
  Opcode 0814 registers additional zones in the same WorldEvents table.
  CStuntJumpManager logic in scm_vehicle.cpp checks driver, ground contact
  and 20 m/s at takeoff. It tracks the car from the scripted camera at
  0.3x movement speed, records airborne target crossings and waits 300 ms
  after landing. Vehicle contacts and support approximate collision state.
  Stats 144/145 and one-time rewards last for the current game. Completing
  the last zone awards $10000. Online bonuses remain server-controlled.
- Object creation RPC 44 carries the no-camera flag in byte 34. A per-instance
  array accompanies the online collision sector. The near list copies the
  bit so col::castCamera skips just those instances. Ground, weapon and
  line-of-sight tests retain the original geometry. Offline fixed shots
  use the same cast for 09EC and the VM camera position readback.
- The shared walk controller handles 083C/083D and network launches.
  Offline pedestrian and police impulses override their stride until
  landing. 07DA/07DB and RPC 91 convert world angular rates to the
  heading-relative axes used by the suspension and contact solver.
- Server explosion RPC 79 uses the heavy weapon effect pool. A server
  blast applies self damage locally and avoids claiming hits on remote
  players. SCM 020C, 0565 and 0948 share type-specific blast radii,
  with audio and camera shake controlled separately. The effect renderer
  still shares a burst mesh across types.
- Server map icons use 100 independent slots (56/144). The radar shares
  its sprite table and clipping with 018A. Styles 2 and 3 also draw a
  world marker. Chat bubbles (59) live on streamed peers and use their
  own range and expiry independently of nameplates. CChatBubble::Draw
  disables occlusion. src/multiplayer/world_text.h wraps up to 144 bytes
  at 36 bytes with a 12-byte word margin, preserves colour escapes and
  computes head clearance from camera distance and line count.
  ScrDisplayGametext (73) accepts 1–200 bytes. CGame::DisplayGameText
  clears previous multiplayer prints (00BE) before displaying the new
  timed text in one of seven styles. Zero duration clears the display.
  Colours carry across ~n~ and ~N~. Server TextDraws, bubbles and the
  single-player PRINT_BIG (00BA) GXT queue remain independent.
- PlayerPlaySound (16), ADD_ONE_OFF_SOUND (018C) and positional reports
  (097A) share ScriptEvent mappings and the PC audio bank queue. Events
  1800–1829 prefetch SCRIPT banks within a 4 MiB allowance. The last
  keypad or Uncle Sam bank request selects the beep for 1028 until reset.
  The PC audio backends read signed EventVol.dat levels through ID 1190.
  Frontend and garage commands use the corresponding destination levels.
  The mixer divides world distance by 1 for resident samples, 2 for
  mission samples, 2.5 for cranes and 3 for events 1079–1082. Zero and
  (-1000,-1000,-1000) select the listener. Mission samples also accept
  (-1,0,0) and (1,0,0) for stereo, used together by the air horn.
  Up to 48 pending voices (16 layered events) wait for PCM. Single-instance
  checks include pending and playing sounds. Script voices stop on leave.
  PC_TEST_MISSION_AUDIO with PC_TEST_DRIVE and PC_TEST_AUDIO covers
  script cues, attenuation and ambience. The visibility fixture exposes
  listening tests under /tests > Audio tests.
  RPC 16 replaces its mission voice for IDs from 2000, including pending
  samples. Zero stops that voice and ambience, one mutes interior ambience
  and 2–999 select an available DSST track. Script events 1000/1001 gate
  helicopter emitters. The optional game/audio/sfx/SCRIPT archive supplies
  mission samples.
  ScriptEvent track commands feed MissionStream independently of HTTP
  radio. The game thread decodes 16 kHz mono IMA ADPCM from the optional
  audio/streams/ambience.dsst pack. SDL consumes the 8192-sample ring
  at 48 kHz and 3DS queues four 1024-sample blocks on NDSP channel 15.
  A negative command stops only its matching track. Disconnect stops
  all script music and clears crane and queued sound state.
- RPC 112 queues up to four police reports. The shared PC, Vita and 3DS
  mixer plays the scanner click (GENRL 59) and SCRIPT banks 147–152 in
  sequence. `platform/pc/scanner.inc` maps the GXT district key, model and
  colour to sample numbers. Missing clips are skipped. A report does not
  change wanted stars, start a pursuit or touch the offline police AI.
- RPC 123 sets the plate on a live or queued network vehicle. The shared
  renderer samples eight cells from vehicle.txd's platecharset and binds
  the result only on carplate materials. Each vehicle slot caches at most
  one 64×16 RGBA texture. The three plateback textures are shared. SCM
  0674 and 0771 keep one-shot requests by model for the PC host. The DS
  continues to skip these operands. The PC generator path 09E2 is separate.
- The scoreboard shows local UDP TX and RX counts. A legacy RPC 102
  snapshot supplies separate server totals for 15 seconds. Only the legacy
  196/200-byte layouts with 32-bit counters are interpreted. A one-byte
  death creates a legacy display drop with an owner, removed by RPC 97 or DL RPC 151.
  RPC 166 also uses the InitGame death amount for local money drops
  (32 entries, 30 seconds, same interior and known virtual world). They never send RPC 131 or
  consume server pickup IDs. Regular server pickups use RPC 63 for removal.
- SA:MP audio RPCs 41 and 42 set or clear a single stream in `mp::Session`.
  The client asks before contacting a new HTTP(S) origin. Disconnect clears
  consent and playback. `platform/pc/audio_stream.cpp` uses a worker with
  curl on Unix, sceHttp on Vita and httpc on 3DS. Redirects, M3U/PLS
  entries and HLS segments reuse the RPC URL validator in `stream_url.h`.
  Each origin change pauses the worker for approval on the main thread.
  Four response buffers each hold at most 16 KiB of playlist text.
  HLS tracks media sequence numbers and accepts packed audio or MPEG-TS
  audio PES packets. MP3, Vorbis and PCM WAV are built in. ADTS AAC uses
  optional FAAD2 (`MP_AAC=1`). After underruns the mixer waits for
  6,144 frames or EOF before restarting. The bundled stb_vorbis push decoder has a fixed
  256 KiB arena. All formats feed a 16,384-frame stereo ring at 48 kHz. SDL mixes it
  with effects on Unix and Vita. 3DS uses NDSP channel 14. Positional audio
  uses camera-relative panning, distance attenuation and master volume.
- The open.mp server UI uses RPC 61/62 for dialogs, 134/135/105 and 83 for
  TextDraws, 107/37 and 38/39 for normal and race checkpoints, and
  95/63/131 for pickups. These messages have their own online IDs and
  lifecycle. They leave offline SCM pools and inventory rewards alone.
  tools/omp_protocol.py generates the compressed string decoder from the
  local open.mp RakNet frequency table. The session reassembles two split
  RPCs of up to 4608 bytes, with 16 pieces and a five-second expiry each.
  One dialog, 2048 global and 256 player TextDraws share the online HUD.
  Server dialogs and selectable TextDraws work during class selection.
  A single nonempty button label centres in the footer and receives
  pointer clicks across its full width. Two labels split the footer.
  The server controls account state, character order and spawn data.
  tools/tests/mp_account.py checks the dialog opcodes and a second
  login after restarting open.mp with the same temporary SQLite database.
  RPCs 83 and 134 update TextDraw focus separately from dialog selection.
  The HUD measures up to four tab columns across all rows. For non-list
  styles it wraps text to the viewport and stores eight visible spans.
  List replies use the zero-based visible row, omitting empty item lines.
  Tab lists send the first cell without colour tags. Plain lists retain
  tabs in their reply. Input and password replies retain literal braces
  and include the current draft on cancellation when the platform supplies it.
  CDialog::Close sends RPC 62 on reliable ordered channel 0. Replacing
  or closing the dialog invalidates the input revision and clears the draft.
  SAMPFUNCS 0B47–0B49, 0B4C–0B4E and 0B54 route through the PC host to
  that same dialog on Linux, Vita and 3DS. They expose selection and
  metadata only. The script button path uses normal RPC 62 submission.
  TextDraw storage grows in pages of 96 through TAG_HUD.
  Selection, previews and pointer tests traverse the allocated pages.
  TextDraws load replacement spacing from fonts.dat. Model snapshots use
  a 0.5 view window and model-specific zoom. The DFF body parser retains
  the COL2/3 bounding sphere in memory. Without it the preview estimates
  a radius from mesh bounds. No asset format changes are required.
  RPC 88 uses the right wrist for drinks, cigarettes and the phone.
  The cuff mesh spans both wrists. Action 68 emits during the loop only.
  RPC 76 caches up to 128 legacy menus per session (about 115 KiB).
  RPC 77 reopens a cached menu and 78 hides only the matching ID.
  Session::Menu stores literal 32-byte labels separately from GXT keys.
  It shares ScriptMenu::nextRow with the SCM panel controls, including
  the disabled rows used by 08D9. The first column bounds valid replies.
  The frontend prioritizes dialogs over menus and menus over TextDraw
  selection. Confirm sends RPC 132 with the zero-based row. Back sends
  RPC 140 without a payload. Mode and connection resets clear the cache.
  Styles 0–3 share textdraw.h layout and hit testing. The HUD uses
  fonts.dat metrics and both fonts.txd atlases. Line breaks and outline
  advances use 640 by 448 units before scaling. Words wider than the
  available area wrap at glyph boundaries. Centered selections swap
  the TextSize axes. Material text looks up CP1252 masks and advances in
  optional data/mpfonts.bin, generated by tools/multiplayer/material_fonts.py.
  A sign cache miss loads one 24 by 24 pixel face into scratch memory.
  Missing families try local aliases before the GTA atlases. Opcode 0BCA sends the same RPC 83
  as a pointer selection. Skin 0 thumbnails use the loaded outfit with
  four retained 48 by 48 RGBA textures and a separate idle pose.
  Styles 4 and 5 use TextSize as width and height in 640 by 448 units.
  The shared PC, Vita and 3DS preview renderer resolves local TXD entries
  and bakes perspective thumbnails with rotation, zoom and vehicle colours.
  Camera distance uses the unrotated model bounds. Clip against the near
  plane before dividing by depth, preserving UVs. The rasterizer interpolates
  reciprocal depth and texture coordinates and shades in camera space.
  It loads at most one new image per tick and retains up to 24 distinct
  images of at most 128 by 128 pixels. Handheld map objects can also use
  validated world.vw geometry and RGBA4 textures. Disconnect releases the
  cache. Handheld staging includes the local LD_* dictionaries.
  Normal and racing checkpoints use independent slots and red radar blips.
  The shared backends draw their geometry with platform/pc/checkpoint_render.h.
  Types 0–2 draw an arrow, a finish flag or an empty tube. Types 3–8
  orient the ring from the full XYZ vector towards the next checkpoint.
  Types 7 and 8 update a visual height offset in 40 ms steps, capped at
  eight steps per update. The ring descends when the player is within
  its horizontal radius and returns to the anchor before bobbing again.
  Both RPC 38 and SCM gates use Checkpoint::animate. The server position,
  radius and direction remain unchanged. Rendering never advances time.
  The script host owns 32 independent generation-checked handles for
  06D5/06D6, 07F3 and 0996. One-frame LOCATE markers (including 00FE)
  use 16 separate slots. Neither pool occupies a server slot. The server
  receives movement sync and determines checkpoint entry and exit.
  SlotPages stores up to 4096
  pickups (including legacy weapon drops) and 1024 radar zones. Allocate
  TAG_WORLD pages of 128 pickups or 64 zones on demand, reuse deleted
  slots and free overflow on session or game mode reset. Both equipment
  and map rendering select the nearest 128 visible pickups within 90 m
  of the camera using a bounded max heap. The radar clips nearby zones
  and uses the server clock for flashing.
  Contact checks cover all active pickups independently of rendering.
  Test a 1.5 m radius along each plausible motion segment up to 250 ms.
  Ignore the previous position on spawn, relocation, area or vehicle
  changes and for newly streamed items. Keep one pending RPC 131 per
  pickup if the reliable window is full. A replacement or deletion
  cancels pending contact. Session::resetPickupContacts also clears
  unsent reports and segment history on death, spawn, spectating, player
  relocation, server seat placement and occupied vehicle relocation.
  Keep the stream slots and duplicate suppression timers intact.
  CPickupPool::SendNotification suppresses
  duplicate contacts for 15 pickup updates except on the vehicle path.
  Offline 0213 and 032B resolve sentinel Z coordinates from ground collision.
  The server grants online rewards and controls
  removal. The Linux SDL event handler keeps text input
  active through character keydowns. During dialog or TextDraw selection
  SDL releases relative mouse capture. Clicks use the same HUD scale and
  layout as rendering. Draw TextDraws in ascending wire ID order regardless
  of slot reuse. The highest selectable ID under the pointer receives
  RPC 83 on SDL left-button release. Touch and controller confirmation
  use the same hit test or focused ID.
  A single click selects a list row, a double click confirms the row,
  the mouse wheel navigates and a right click cancels.
  Dialog captions and button labels use the same colour parser and glyph
  advances as table cells. Each button label is centered in its hit area.
  The frontend uses a 540-unit height for both input and rendering.
  In-game pointers use the HUD scale. The chat spacing calculation in
  platform/pc/mp_ui.h reserves the full 1.55-size glyph quad and shadow.
  RPC 55 snapshots both names and RGB values plus the cause in a five-row
  FIFO. The newest entry stays at the bottom until another notice arrives.
  The feed fits names independently on either side of a text cause, with
  unknown weapon IDs shown numerically. Disconnect clears the history.
  Chat and dialog editors use one cursor position per code-page byte.
  SDL uses Left, Right, Home, End, Delete and Backspace. The 3DS uses
  its touch keyboard and D-pad Left/Right. Vita uses SELECT to open
  the system IME, including its password mode. Measure the masked text
  for the password caret. RPC 101 samples the sender's RGB at receipt
  and resets the message body to white before inline colour changes.
  Run python3 tools/tests/mp_streaming.py ~/OmpServer --interface for
  the isolated Linux protocol and SDL tests.
  Run tools/tests/mp_interface.pwn locally on port 17777 with
  build/multiplayer-test --interface and the Linux walk test using
  PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_UI=1.
- Multiplayer world edits live in mp::Scene. RPCs 44/45/46/47/99/122
  share the object pool with player accessories (RPC 113). RPC 99 advances position
  at the specified speed. CObject::Move enables rotation only when all
  three angles exceed -999 degrees. Build the target in Z-X-Y order and
  interpolate unit quaternions along the shortest arc by the fraction
  of distance travelled. Convert the result to the shared Z-Y-X pose
  used by rendering, attachments and collision. RPCs 45 and 46 restart
  the remaining path from the corrected pose at the same linear speed.
  RPCs 45, 46, 75, 99 and 122 use the original receive tick for packets held
  behind an ordered-channel gap. Clamp reordered edits to the preceding
  move start. A completed trajectory remains available for a delayed stop,
  pose correction or replacement move until the next motion edit.
  The object editor holds the previous trajectory separately from its
  frozen preview. RPC 122 stops that trajectory at its receive tick even
  during editing. Cancel restores the stopped pose and the latest materials.
  RPCs 44, 47, 75, 99 and 113 interrupt edits only after validation. Editor
  replies and rollback check both the object ID and the slot generation.
  RPC 122 carries only the 16-bit object ID. Servers using the optional
  tools/multiplayer/stop_object.inc send the final position and rotation
  immediately afterwards via standard RPCs 45 and 46.
  Newly promoted objects are sampled after the network queue drains so
  queued platforms enter the collision grid at their current pose.
  platform/pc/multiplayer.cpp builds render matrices and a Q12 collision
  sector from the same scm::ObjectPose rotation as SCM 0453. Network IDs
  stay outside the mission object pool. The sector is invalidated on
  motion, removal and disconnect. RPC 43 filters static IPL rendering
  and collision from class preview through disconnect. Scene stores up
  to 8192 model-specific or wildcard spheres, 64 inline and the rest in
  pages of 64. Repeated requests for one model and centre retain the
  largest radius. Interior and virtual world switches keep these filters.
  RPC 65 uses world::visibleInArea for linked vehicles and their train
  coaches, including shared area 13. The occupied vehicle stays available
  during separate player and vehicle interior updates.
  RPC 44 carries object and vehicle parents, RPC 75 attaches to a player
  and RPC 113 maps ten accessory slots per player to HAnim bones. Pose
  composition uses scm::ObjectPose with a 32-level limit and cycle checks.
  Scene::activeRoot validates the whole chain before resolving an uncached
  pose. This keeps the same 32-object limit for rendering, collision and
  streaming regardless of slot order. Missing parents hide children. Actor rendering supplies the last sampled
  bone pose. Carried subtrees stay out of the solid grid.
  DL RPC 169 sets the no-camera-collision bit on an existing streamed
  or queued object. Rebuild the collision sector for an active change.
  A replacement takes its own flag from RPC 44.
  RPC 84 and inline RPC 44 materials share a paged pool. Each object
  carries 16 one-based handles through queue exchanges. Accessories
  can supply two colours each. Pages hold 32 records in TAG_WORLD
  after the first inline page. Reserve capacity before replacing an
  object. Released slots join a free list and empty scene rebuilds
  return excess pages after dropping old renderer pointers. A session
  reset also releases these pages. Texture names resolve against local dictionaries.
  Strip a trailing .txd extension on all targets. If the supplied dictionary
  misses, try the source model dictionary. After mesh deduplication, the
  converter stores a case-insensitive dictionary hash prefix in each mesh
  key and marks catalog key zero with VW_TXD_PREFIXES. CTR3 copies the
  catalog unchanged. Legacy packs with key zero unset retain direct lookup.
  Texture records still store full keys. No geometry or directory size changes.
  Text uses the game font, up to 256 bytes and a 16-entry texture cache.
  Linux uses original IDE meshes or PC cache v3. Batches retain the source
  material index. VW4 and CTR3 append a CRC-covered model ID and texture
  key catalog after placements and optional CTR bounds. Conversion includes
  unplaced IDE meshes. Regenerate via make -j4 vita-assets followed by
  make -j4 3ds-stage. Custom server downloads are outside this catalog.
  3DS collision slots still depend on matched DWLD map placements.
  RPCs 108/120/121/85 show, hide, flash and stop flashing up to 256
  gang zones. Clip the radar circle to each zone in world space before
  applying the same heading transform as radar markers. The local
  tools/tests/mp_world.pwn fixture uses port 17778 with PC_TEST_DRIVE=1,
  PC_TEST_JOIN=1 and PC_TEST_MP_WORLD=1 in the Linux walk test.
- Linux, Vita and 3DS share pc_fight in platform/pc/fight.h. The actor
  loading job opens fight_b through fight_e from anim.img. The gym combos
  use the same melee.dat tables as DS. KICK_STD and PISTOL_WHIP supply
  styles 15 and 16. Offline 07FE selects the style and three-bit moves
  mask for the player or scripted pedestrians. The network session keeps
  its style separate from story progress. RPC 32 supplies the initial
  remote style and RPC 89 updates the local player or a streamed peer.
  On-foot sync carries the specific strike animation. Server animations
  take priority. Online fist contact still uses the existing 5.28 damage.
- Multiplayer melee uses the walk controller's contact frames. Knife
  attacks use the three KNIFE combo clips and melee.dat contact and
  chaining times. The actor job opens knife.ifp and grenade.ifp once.
  Packet 207 carries the native animation IDs 749–751, 758 and 644–645
  for other players and the selected local skin uses the same clips.
  A throw consumes one round from slot 8 at tick 24. The sender repeats
  the fire bit for 150 ms. The receiver latches one release, retains its
  position and waits up to 100 ms for reordered aim (203). Each of 16
  projectiles advances at 60 Hz from the release time for 150 steps.
  Rockets, satchels and the detonator repeat the fire key and initial
  aim for 250 ms. A 350 ms guard rejects duplicate releases caused by
  reordered neutral packets. Detonation clears the stuck flag so that
  the blast expires after 18 ticks and frees its projectile slot.
  The receiver waits up to 100 ms for aim and replays those elapsed
  60 Hz ticks with collision checks. The release position uses the
  transmitted muzzle if close to the player, otherwise the standing
  or crouching muzzle height. Packet 207 has no projectile timestamp,
  so this recovers local waiting time only.
  Stock servers use client collision prediction. The optional open.mp
  [GTG1 side script](tools/multiplayer/README.md) integrates the throw on
  the server using camera direction and the rising fire edge. RPC 93 on
  reserved colour 0x47545000 advertises support. Subscribed clients reconcile
  centimetre positions and velocities by owner, sequence and simulation tick.
  Tick 150 sets the blast position. Prediction resumes after a 350 ms grace
  period if the final sample is missing. Damage and line of sight still run
  on clients and RPC 115 reports hits.
- Multiplayer teams come from class and spawn data, peer streaming and
  SetPlayerTeam (RPC 69). Team 255 disables team protection. Team 0 is
  valid. Target selection and damage checks share Session::teammate.
  InitGame controls whether players may damage a teammate's vehicle.
- Online vehicle fires advance at 60 Hz in syncCars because ambient traffic
  is disabled. Only the driver or last local driver after exit reports
  vehicle death (RPC 136). A new remote driver or stream invalidates that
  claim. Passengers follow the driver's health. Session::expireWrecks
  retires active and deferred vehicles after 15 seconds at zero health
  through the same cleanup as RPC 165. A positive health correction
  cancels expiry. Driver damage sync starts with a local baseline and
  reports changed panels, doors, lights and tyres via RPC 106. An empty
  damage mask after RPC 147 at full health repairs the physical car even
  when those two messages are consumed in separate frames.
  A lethal bullet leaves one health point for the five-second fuse.
  Publish zero health (200 for drivers, 209 for loose vehicles) before
  clearing the seat. A live-to-wreck transition applies blast damage to
  the local player once, including 200 damage inside the source vehicle.
  A newly streamed wreck does not replay the explosion. PC_TEST_MP_CAR_FIRE
  selects driver or passenger in the vehicle fixture.
  A repair or a new vehicle stream resets the report flag. pc_car::waterState
  samples nine points across the rotated COL2/3 bounding box, falling back
  to collision sphere extents for missing bounds. SCM 02BF detects contact.
  For drowning, normalize immersed volume by handling.cfg percent submerged
  and apply the SA mass correction above 100 percent. Cars use a ratio
  of at least 1, or above 0.6 with incomplete tyre contact. Bikes use
  above 0.8 or above 0.4 respectively. Boats, upright player hovercraft
  and amphibious helicopters have separate exemptions. In water, capsized
  boats and boats below 250 HP lose displacement over four seconds
  (two for wrecks). Flooding cuts power at 65 percent. A fully flooded
  hull remains a sinking boat. The online sunk-vehicle notification
  excludes boats and applies only within 200 metres of the player.
  Repair clears flooding. Water levels still come from static water.dat.
  pc_car::explode also handles SCM 020B.
- Vehicle tuning uses the SCM component table in `scm_car_mods.inc`.
  RPC 164 carries fourteen one-based component bytes and a one-based
  paintjob, followed by two 32-bit colour overrides. RPC 96 carries
  zero-based paintjobs, component model IDs or colours. RPC 57 removes
  individual components. Convert IDs to the 17 SCM slots before applying
  changes. Preserve the remaining nitrous charge on unrelated updates.
  Before network service the driver compares SCM 0229, 06ED and 06E7
  changes against the previous syncCars snapshot. Outgoing RPC 96 puts
  the event type last. Server broadcasts have a different field order.
  SCM 0AFC sends explicit driver events. Event 4 moves passengers into
  the shop and blocks their input until exit or loss of the vehicle.
  Restore the previous area without overriding server control permissions.
  RPC 24 and SCM 095E use the same handling.cfg hinge angles for buses,
  vans, reversed bonnets, hanging boots and tailgates.
  `pc_car::streamTuning` reads the VM request mask and fitted parts, loads
  at most one upgrade mesh or paint dictionary per frame, and shares
  remaps by vehicle model and job. Draw both sides of paired parts,
  replace stock bumpers and rims, and honour the next matching 0506
  extra selection through the DFF parent chain. The 3DS staging script
  selects the local upgrade DFFs and numbered vehicle TXDs.
  At 60 Hz, each boosted forward step uses one charge tick and doubles
  drive thrust before tyre grip. Hydraulics shift both suspension limits
  per wheel. Driver sync carries key presses and the resulting car pose,
  without a separate authoritative charge counter or wheel-height packet.
- Vehicle RPCs 164/165 populate the shared vehicle slots. The bridge saves the
  offline car pool and restores it on disconnect. Four traffic models
  stay resident. The online cache uses a direct model ID to slot map for
  IDs 400–611. At most two unreferenced completed models stay warm for
  60 streaming ticks. New requests reclaim those slots immediately if needed.
  Prioritize occupied or boarding vehicles, the spectated vehicle, then
  surf support and towed vehicles. Rank the rest by 3D distance from the
  player or spectator camera. Only one model advances per tick. A shared
  buffer holds the current primary TXD up to 512 KiB during texture loading.
  Dictionaries up to 128 KiB allow a second upload on a cache hit. Missing textures
  use the normal archive, loose file, parent and generic lookup paths.
  Each vehicle borrows texture names from its DFF materials until unload.
  Only the final vehicle.txd fallback shares GPU textures across models.
  Its 32 slots count references and free each texture on the last release.
  Extra names use private handles. Concurrent loads share one source
  dictionary until the last reader finishes or cancels.
  Use the original TXD and carcols.dat palette. The Greenwood
  is a temporary fallback during loading or missing data. Online bikes,
  boats, planes and helicopters use pc_car::specialStep with class rows
  (!, %, $) from handling.cfg. Bikes probe two contact patches, boats
  sample water.dat for buoyancy, rotorcraft control climb and pitch, and
  planes use speed-dependent lift and banked turns. I/K or pad up/down
  controls pitch on Linux. SCM 09D0 checks both bike contacts and excludes
  boats. 01F3 checks online airborne vehicles even without a local driver.
  The Linux PC_TEST_MODELS test cycles through IDs 400–611 and checks
  dynamics for 446, 487, 522 and 593.
  Aircraft and boats continue through specialStep after the driver leaves.
  Helicopters probe four radial segments from the static_rotor DFF hub
  against world collision. Rotor strikes reduce RPM and health with a
  half-second cooldown. Lift scales with squared RPM and the RPM ceiling
  falls from 650 to 250 HP. Remote clients estimate RPM from health and
  engine state. Driver sync carries position, orientation and velocity.
  SCM 0825 spins up aircraft and 0742 sets unattended plane throttle.
  Planes lose lift and gain drag as the angle between pitch and flight
  path grows. Hard landings feed the chassis damage solver.
  PC_TEST_RULES with PC_TEST_IMMERSION covers both opcodes, sinking,
  rotor failure, blade contact, repairs and high-incidence stalls.
  Bikes use wheel_front and wheel_rear transformed through the fork hierarchy
  for axle spacing and rotating wheels. The centre rises around the supporting
  axle during wheelies and stoppies. Front lift limits steering authority.
  Braking while leaning forward progressively feathers the front brake
  between 2 and 6 m/s. Sustained lift beyond the handling angle queues
  the local rider release unless SCM 08C6 protects the rider.
  The contact mask feeds SCM 04FC, 07F1, 07F2 and 09D0. A leading wheel
  segment checks walls and COL spheres feed the vehicle impulse solver.
  CBike::DamageKnockOffRider weights the impulse by mass, direction, model
  and player skill (stat 229 via 0629 and 0652). 08C6 protects individual
  riders. A local driver releases after the contact solver, shares the
  existing rollout and get-up sequence and sends the normal SA:MP exit.
  A horizontal velocity change above 8 m/s with health loss sends an
  immediate driver snapshot. With a rear rider, the driver coasts for
  150–250 ms based on the negotiated sync interval before RPC 154.
  This gives the server time to relay packet 200 before
  switching to on-foot sync. Packet 211 has no collision impulse, so a
  local motorcycle passenger infers it from the velocity change between
  consecutive damaged and pre-impact states (200, or the first 209 from
  the same owner). Reject corrections, changes of driver, teleports and
  gaps over 250 ms. Apply the passenger's own 08C6 setting and bike
  skill. The passenger rolls from the rear seat without simulating the
  bike or sending driver updates. Rollout clips 1052/1053 supersede the
  remote door exit task. Missing impact snapshots can prevent detection.
  Offline NPCs use the pedestrian launch and recovery path. Remote seats
  remain server-controlled. PC_TEST_RULES with PC_TEST_BIKE checks BMX
  and NRG-500 handling and repeats an impact with rider protection toggled.
  During gameplay, RPC 157 and 158 override the render camera only.
  RPC 162 releases the override. Position and look target are independent.
  Look-at changes are cuts, including requests for a smooth move.
  Fixed shots use the vertical span of a 70-degree horizontal 4:3 camera.
  Widescreen extends the sides. The renderer restores the chase view before
  input processing. Name tags and world labels reapply the server view
  and use the same focal length as the 3D pass.
  The vehicle fixture uses these RPCs for repeatable side and overhead views.
  RPC 24 updates engine, lamps, alarm, locks, six hinges, the per-client
  yellow objective arrow and four windows. A zero window byte hides the
  glass pass below the corresponding door dummy. Closed and unset bytes
  keep the original mesh. Windows do not hide the opaque door or windscreen.
  Car alarms pulse the horn every 750 ms even with ignition off. Siren
  takes precedence. The alarm toggles lights every 256 ms.
  RPC 139 selects manual ignition and lighting. SCM 020A/09B3 use the
  same lock state as manual boarding. 0918 controls ignition, 067F/0919
  control lamp overrides and 0A37 suppresses lights globally. Lamp glows use
  DFF dummy positions. Nearby headlights project the twin or single
  mask from particle.txd according to lamp spacing and damage. Each lamp
  uses up to six ground samples and a separate obstacle ray. A wall cuts
  the beam short without rescaling the texture. Wet roads boost reflections.
  The portable meshes omit night vertex colors, so the exterior light tint
  follows the day/night blend and weather outside lightning flashes.
  On 3DS, untextured blended fans encode vertex alpha in the U coordinate
  of a 16 by 8 RGBA4 ramp to preserve fades with a single material color.
  timecyc.dat controls beam intensity and ground shadow opacity. Rear
  light pools follow the ground normal. Driver keys supply remote brake
  state for 350 ms. Reverse lights use signed longitudinal speed.
  Online civilian vehicles can sound a siren without a roof beacon.
  This approximates the footprint without per-pixel lighting or shadows. SCM 0397 and the horn
  on emergency or siren-equipped vehicles control the packet 200 siren bit.
  Stream-in and RPCs 106/98 populate damage. Only the driver reports
  changes via RPC 106. Preserve untouched panel and door severity when
  translating between local damage and the wire masks. The four damage
  bytes cover bonnet, boot and front doors. Rear door angles travel via
  RPC 24 but rear door damage has no separate byte. Combine PC_TEST_MP_CAR
  and PC_TEST_MP_PARAMS with PC_TEST_DRIVE, PC_TEST_JOIN and PC_TEST_FRONTEND
  against mp_vehicle.pwn for the Linux vehicle control regression.
  RPC 70 places the local player immediately (036A/0430), superseding
  earlier exit and ground-search tasks. Reject destroyed vehicles and
  occupied driver seats. RPC 71 requests the shared 05CD exit task.
  Keep the current seat through the door animation until the release
  frame sends RPC 154. Models 538 and 570 ignore the request. If both
  doors are blocked, release above the roof. A newer player teleport
  (12/13) drops seat state, support links and queued velocity before
  placing the walker. RPC 15 clears input edges and freezes the walker
  via the same branch as 04D7. Vehicle physics continues with no input.
  RPC 90 applies to the free walker. Only the driver applies linear and
  angular RPC 91 updates, scoped to the current seat and vehicle.
  Pending vehicle velocity waits up to two seconds for the matching
  occupied chassis. Seat replacement discards it. The shared angular
  solver still bounds exceptionally large turn rates.
  RPC 159 preserves road vehicle orientation. For train engines (449, 537,
  538), RailPose uses the SCM 07C7 nearest-track search and samples the
  same two bogies as mission trains. The local driver steps at 60 Hz.
  Packet 200 carries signed track speed in 50 Hz units. Remote engines
  follow the track until a horizontal axis differs by more than ten metres
  or a server teleport arrives. Without track data, ordinary sync applies.
  open.mp reserves the next three IDs after 537 or 538 for coaches.
  Session creates them on RPC 164 and removes only still-owned coaches on
  replacement or stream-out. Each coach samples the track at its own
  offset after model streaming, independent of its pool slot.
  RPC 160
  and SCM 0175 share pc_car::setWorldHeading in vehicle_velocity.h, which
  reprojects velocity into the new chassis axes. Turning a local car leaves
  its current position intact. Both RPCs retain the driver, passenger seats
  and trailer link. Packets 200, 209 and 210 share the vehicle's 16-bit
  sequence check with these corrections. Its two-second expiry uses a
  separate timestamp so a yaw change cannot extend the prediction window.
  RPC 147 preserves fractional vehicle HP through the network pool and
  physical chassis. Outgoing driver and unoccupied health fields retain
  floats. Incoming compressed driver sync still has integer precision. Manual car entry sends RPC 26 at the
  start of the approach. Passenger input searches within eight metres
  of vehicle centres and routes directly to a free passenger seat, even
  on an occupied motorcycle. Successful requests holster weapon 46.
  Remote door tasks reserve a seat for up to six
  seconds. A passenger request carries only a flag, so estimate the first
  free passenger seat until packet 211 supplies the actual index. Both
  manual boarding and seat cycling respect these reservations.
  Overlapping attempts favour the lower player ID. For the first 500 ms
  after a local seat change, conflicting 200/211 updates use that same
  tie-break. The losing client restores its previous seat if available,
  otherwise it exits. A server placement via RPC 70 overrides this rule.
  These are client-side decisions without a new network message.
  Keep packet 207 active until the local door
  task finishes and the requested seat is rechecked. RPC 154 releases
  the seat when the player steps out, before closing the door.
  Its RakNet message number also rejects older driver and passenger
  snapshots, even when the first seat update is still in flight. A newer
  seat assignment takes precedence over delayed exit messages.
  Each peer keeps the last door RPC serial for six seconds independently
  of on-foot updates. Conflicting remote 211 snapshots use the newer
  server message number to recover a seat after a missing exit.
  Seat searches include deferred players until the server streams them
  out, even if the renderer gives another player their active slot.
  For manual entry into an occupied standard car, remember the driver's
  peer ID during the approach. Only this reservation tolerates that
  occupant. The driver requires RPC 26 followed by a recent on-foot
  CAR_PULLOUT_LHS (1047) at a clear left door. Honking, a locked door,
  movement above 1.5 m/s or SCM driver protection prevents release.
  The owner sends RPC 154 and CAR_JACKEDLHS (1033), displays the
  one-second style 5 carjacking message, then gets up.
  The entrant rechecks the empty seat before entering and at completion.
  No forced ejection or private packet is sent to an incompatible peer.
  PC_TEST_MP_JACK=driver and shooter use the vehicle fixture with
  PC_TEST_MP_CAR. Set PC_TEST_MP_RESIST=1 for both to test resistance.
  Reuse the offline CAR clips, hinge timing and checked exit positions.
  Seat changes and forced placement skip the door sequence. Manual
  passengers use the same task for every valid seat. Bus and coach use
  the front right door and hide seated passengers as in
  CTaskSimpleCarSetPedInAsPassenger. CPed::GetSeatPositionInVehicle
  maps extra slots to the front dummy. Group 13 vans turn rear occupants
  sideways and offset the left seat by 0.6 m. The bus, coach and van
  clips come from anim.img. Their last left entry root key, seat dummy
  and handling seat offset determine the door approach point.
  Incoming 26/154 events drive remote vehicle-space clips and temporary
  hinge overrides. The initial passenger seat is estimated until 211
  supplies the index. Stream-out, death, seat sync and timeout clear
  stale tasks. Bikes and BMX use jump-on and get-off clips. Boats reuse
  Vortex entry and exit with Drive_boat at the helm. Planes use the
  Rustler, Nevada or Shamal library, and helicopters use the hinged
  car sequence. Align clip endpoints with each model's seat dummy.
  PC_TEST_MP_ENTRY exercises the four class entries on mp_vehicle.pwn.
  The driver uses pc_car suspension and input at 60 Hz. Packets 200
  and 211 carry driver and passenger updates at the negotiated rate.
  Send the passenger seat position, falling back to the car centre while
  the dummy is unavailable. Remote occupants track the live seat between
  packets. The cuffed flag suppresses drive-by fire. While seated, aim and fire use the slot 4
  Micro Uzi, MP5 or TEC-9 without changing the on-foot selection. The
  vehicle loop uses the offline 60 Hz fire/reload timers and checks 0501.
  The muzzle follows the seat offset and traces exclude the shooter's
  car occupants. Eight drivebys.ifp clips select the upper body by seat
  and direction. The shared drive_aim.h helper transforms the world ray
  into the pitched and banked vehicle frame, then accounts for side-facing
  van benches. Local, remote and SCM 0713 shooters use this direction for
  the clip and arm IK. NPC firing arcs and muzzle origins also follow the
  vehicle frame. If AimSync and BulletSync are both stale, the driver look
  keys provide a coarse side for the pose. A seated reload uses the
  upper-body reload clip. During drive-by aim only an actual shot sets
  the fire bit shared with nitro. Shot rays
  use the vehicle rotation and seat and roof bounds to approximate window
  openings if a chassis sphere would otherwise hide a seated player.
  pc_car::traceTyre intersects finite cylinders at the wheel dummies,
  accounting for steering and suspension. Packet 206 carries the impact
  offset. The driver classifies that point and sends tyre status via
  RPC 106. Empty cars retain local tyre damage until server correction.
  For non-wheel hits, intersect the shot with the loaded DFF in atomic
  space once per bullet. The shared frame chain applies dents and filters
  hidden panels. Store eight local marks per vehicle and a short spark
  timer. Front glass uses the windscreen panel in RPC 106. Side glass
  and bullet marks are local effects reconstructed from observed shots,
  cleared by repair or replacement and absent for late joiners. Road
  vehicles below 600 HP emit smoke until the existing fire takes over.
  PC_TEST_MP_TYRE=driver and shooter check tyre and body hits with two clients.
  The first wheel shot crosses the parked Infernus in mp_vehicle.pwn.
  The shooter then moves clear and repeats the shot. Both clients require
  the same single flat tyre, 1000 HP and a subsequent body mark.
  Each role also needs PC_TEST_MP_CAR with the vehicle fixture.
  Send aim (203), bullets (206), ammunition (204), the driver look keys
  in 200 and passenger drive-by flag 0x40 in 211. When a bullet starts
  outside the normal origin radius, an aiming passenger can also match
  a newer driver position (150 ms maximum age, at most 4 m horizontally
  and 3 m vertically). Reject stale seats over 500 ms old, cuffed players,
  corrections, unoccupied cars and unsupported drive-by weapons.
  The vehicle fixture
  offers Drive-by Uzi in /tests. PC_TEST_MP_DRIVEBY with PC_TEST_MP_CAR
  checks both seats, 0470, 041A and 02E0. Run multiplayer-test --driveby
  PORT alongside it to check the relayed state on a second client.
  Remote avatars and the spectator camera share footPosition after
  streaming. Recheck the vehicle slot and network ID before applying
  a support transform. Keep the ped's own rotation and fall back to
  the network position after 500 ms without a new sample.
  On-foot sync (207) carries a vehicle ID and a vehicle-local
  ped centre when standing on a streamed vehicle. The walker projects
  support patches from collision spheres and keeps the contact point in
  vehicle space across movement and rotation. Jumping, walking off, a
  destroyed vehicle or a stream-out releases the contact. This does not
  create an SCM mount. The Vehicle surfing button in /tests places the
  player over a car. Run PC_TEST_MP_SURF with multiplayer-test --surf PORT
  for two-client movement, fire and jump checks. PC_TEST_RULES with
  PC_TEST_SURF checks free contact and fixed SCM mounts separately.
- Object surfing uses the same packet with support ID 2000 + object ID.
  A 1-based online scene slot travels from SectorView through Near to the
  ground hit on Linux, Vita and 3DS. The walker records its foot position
  in the object's basis and transforms it after scene movement each tick.
  A generation counter prevents a reused slot or ID from carrying a rider.
  Packet 207 uses the ped centre in support-local axes. Remote players
  transform that offset each frame with the object's current collision pose
  or the vehicle's physics frame. Each component must be finite and within
  ±100 units. Vehicle support takes precedence. Attachments carried by players or vehicles have no independent
  collision support. No SCM attachment is created by standing on a platform.
  Unix, Vita and 3DS compile the gameplay files listed in platform/pc/sources.mk.
  The Unix and Vita world renderer and the 3DS draw loop call mp_fixed_view
  before drawing and restore the gameplay view afterwards. RPCs 157, 158
  and 162 set or restore the server camera. RPC 82 interpolates the eye
  and look point independently using the cosine easing of GTA's vector
  camera commands. Ignore RPC 82 durations outside 1..INT32_MAX ms.
  RPCs 124, 126 and 127 enable spectating
  and select a player or vehicle. Normal and side views follow the target,
  fixed mode holds the eye still, and missing targets retain the last view.
  Prioritize remote models and network entities around the watched target
  or scripted eye. Pin the vehicle of a watched passenger or driver too.
  After a stream gap, moving cameras cut to the reacquired transform.
  Fixed cameras preserve their eye. Check the vehicle ID before sampling
  the local render slot. While watching, the client sends spectator sync
  (212) every 50 ms with signed pad axes, button edges and camera position,
  clears queued controls on entry and respawn,
  hides the local actor and gameplay HUD, and keeps chat and menus usable.
  Leaving spectator mode goes through the spawn path (RPC 52). A release
  (124 off) waits until the end of the receive batch so an accompanying
  SpawnPlayer (129 with value 2) produces only one spawn acknowledgement.
  Driver and loose-body motion share the server connection's 16-bit
  sequence space. Ignore duplicate or older transforms across ownership
  changes for two seconds after a sample. A new driver clears a previous
  driver still occupying the seat after a lost exit and invalidates the
  old trailer sample. On takeover the displaced driver inherits the
  sequence boundary so a late passenger packet cannot reclaim another
  seat. A new driver or hitch also advances the trailer's sequence floor
  without refreshing the trailer pose. An exit, foot update or switch to
  another seat releases driver control at the last predicted pose. Packet
  211 never supplies the vehicle position. The motorcycle passenger keeps
  the pre-impact velocity for at most 250 ms across the exit so a following
  packet 209 from the same rider can still report the collision.
  Driver sync carries WXYZ orientation and
  3D velocity. Remote vehicles interpolate heading, pitch and roll.
  Extrapolate remote driving and loose vehicle positions for up to
  150 ms or 6 m. Consecutive driver snapshots 15–200 ms apart supply
  yaw, pitch and roll rates. Steering input controls remote front wheels.
  Preserve the landing gear bit and the shared Hydra thrust/train speed
  word. The train sender projects velocity onto the forward axis. Integrate horizontal velocity
  along the turn for moving vehicles. Discard the rate on driver
  changes, stops, large corrections and unoccupied sync. Also discard
  inferred spin when horizontal speeds change by over 45 m/s² or the
  normalized direction dot product falls to 0.85 or below. These are
  prediction heuristics. Explicit turn speeds in 209 and 210 still apply.
  For aligned horizontal velocities from the same driver 30–200 ms
  apart, estimate acceleration within -16 to +10 m/s². Integrate the
  turning velocity with Simpson’s rule and stop braking at zero speed.
  On aligned vehicle paths above 5 m/s estimate time from displacement
  and mean velocity when it agrees with the arrival gap within 80 ms.
  Compare horizontal errors per axis. Snap driven vehicles above 8 m
  except for aligned motion from the same driver. The vertical limit is
  0.5 m on roads and 2 m for boats, planes and helicopters. Packets
  209 and 210 use 6 m horizontally per axis and 3 m vertically.
  VehicleFollow smooths along-track corrections over 85–160 ms
  according to the backlog, limiting extra catch-up to 1.65 times
  the reported speed. For gaps above 150 ms through 750 ms the same
  driver may bridge a large correction if the wire displacement agrees
  with velocity within 3 m horizontally and 1 m vertically. Require
  aligned forward motion, reset on stream-in, loose motion or explicit
  correction. The 150 ms prediction horizon remains unchanged.
  The Linux multiplayer-test decodes 20 Hz packets at six simulated
  round-trip delays with burst and scattered drops. A separate 700 ms
  recovery test exercises clock wrap and driver changes at 20–120 Hz. Lateral and explicit server
  corrections retain their original timing.
  Remote collision velocity and wheel rates use the predicted tangent.
  Freeze motion after the prediction limit. Remote wheels use separate
  IDE axle diameters and powered helicopter rotors turn even in a hover.
  VehicleFollow advances the shared collision and display position by
  the predicted velocity, then smooths the remaining position error.
  Ignore small backwards corrections along the direction of travel
  while preserving lateral corrections, braking and reversals. Limit
  forward steps to the remaining prediction window to avoid snapping
  back at the end of a packet gap. After a local collision with a remote
  driver, retain up to 12 m/s of horizontal velocity change for at most
  100 ms. A new driver sample, ownership change, stream-in or explicit
  correction discards this response. No extra packets are sent.
  Freeze the target during longer gaps. Ease large position errors over
  a longer interval after subtracting normal travel at the predicted
  speed. The horizontal snap distance starts at 8 m and adds up to
  16 m of travel at the predicted speed over 300 ms. Vertical errors
  over 8 m still snap. Apply explicit
  server corrections immediately and keep the local driver authoritative.
  A vehicle hit in packet 206 carries type 2 and the server vehicle ID.
  The driver reports updated health via 200. Empty cars use 209 from
  the shooter subject to server ownership checks. Reject duplicate shots
  and record the weapon and attacker for SCM damage queries.
  Use local car handles 1..Host::CarSlots and streamed actor handles 1001 + player ID
  for SCM queries. 046C addresses the driver and 0431/0432 use passenger
  zero-based indices up to the model-specific passenger capacity. The
  shared PC, Vita and 3DS host implements 07D5 with world-space force
  and lever arm about the centre of mass. It converts 50 Hz increments
  to per-second velocity and uses handling mass and turn mass. Parked
  cars wake up, while a remote driver retains control. The Linux rules
  test reads the resulting vector through 06A2 and checks torque.
  The offline and online SCM hosts share Vehicle::capacity for all 212
  stock models. 01EA returns passenger capacity and 01E9 counts
  occupied passenger slots. Aim plus
  interact cycles through available seats while seated. Task 0676 can
  request a local seat change. Cuffs, loss of control and passenger shop
  menus prevent manual changes. Changing seats clears queued fire and
  lets the next aim update through immediately. A new 200 or 211 carries the seat to the
  server. Vehicle meshes supply front and rear seat anchors where present.
  RPC 148/149 and the trailer ID in packet 200 feed the SCM host links
  behind 0893, 07AB and 07AC. Preserve offline car links across sessions.
  The cab driver sends packet 210 with trailer position, orientation and
  velocities. Repeated cab packets from the same driver preserve the
  last trailer sample. Deferred tractors keep their hitch links, so a
  visible trailer still rejects packet 209 until it is detached.
  VehicleHost::placeLinked keeps the SCM link but defers to packet 210
  for 350 ms, then resumes the hitch solver. The hitch skips collisions
  between the two linked bodies.
  Camera distance grows with the length of the combination.
  Cars displaced by impacts coast locally at 60 Hz. Packet 209 sends
  the right and forward axes, position, velocity, turn rate and health
  at the negotiated interval. Update the local damage snapshot on every
  step, including throttled frames. Send a stop immediately and repeat
  it twice at the negotiated interval while the same car remains at rest.
  A switch from driver to passenger preserves coasting until a new driver
  takes over or the server corrects the car. Packets 209 and 210
  encode angular velocity in world axes per simulation tick. Convert
  between the road solver or specialized vehicle rates and world axes.
  Integrate rotation about that vector between updates. The server
  arbitrates ownership.
  Incoming updates validate source, serial number, orientation and bounds.
  Run tools/tests/mp_vehicle.pwn on port 17777, build/multiplayer-test
  --traffic and the Linux walk test with PC_TEST_DRIVE=1 PC_TEST_JOIN=1
  PC_TEST_MP_CAR=1 PC_TEST_MP_TOW=1 to check both network directions.
  Local armour RPC 66 retains server values above the ordinary 035F limit up to the wire maximum. Offline 09C7 switches
  resident models for unarmed locomotion. 07DE checks loaded ped models only.
  See the roadmap for the optional build tables.
- The shared open.mp receiver tracks 32 ordered and 32 sequenced channels
  separately with 16-bit wraparound. For both 4057 and 4062,
  `src/multiplayer/receive_window.h` holds ordered gaps in per-channel
  lists with shared entry and byte limits. In-order unsplit messages
  use the datagram directly. Queued messages retain arrival times for
  motion updates. Each split group holds up to 64 pieces allocated on
  demand through TAG_WORLD. Keep one group available for a missing
  predecessor when admitting later ordered messages. See the
  [platform limits](tools/multiplayer/README.md#reliable-message-delivery).
  RPCs 61 and 155 accept envelopes up to 10,000 bytes. Individual decoded
  field limits still apply.
  ACK reliable data after storage or acceptance for immediate delivery.
  On pressure, withhold the ACK and retain already accepted fragments
  so the sender can retry. Expire stalled groups after five retransmission
  intervals (5–15 seconds, at least 8 seconds for ordered gaps).
  Discard expired unreliable groups and close on stalled reliable data.
- Outgoing reliable
  messages have 17 in-flight slots. When full, an 8 KiB FIFO stores
  unsent payloads with their exact bit lengths. Assign serials at send
  time. Movement bypasses the FIFO. Drain it after processing incoming
  ACKs and before admitting chat. ACKs for frames sent only once update
  the smoothed RTT and variation. Retry after RTT plus four variations,
  clamped to 600–2500 ms. Keep at most 16 retries per frame. Exhausted
  retries or FIFO overflow trigger the bounded reconnect path. A mode
  restart drops unsent events and preserves the live reliability window.
  Leaving or changing server clears all queued data and timing estimates.
- ClientCheck RPC 103 accepts nine-byte requests from the join phase.
  Types 2 and 72 put a 32-bit value in the address field with a zero
  result byte. Type 72 returns platform uptime in ms modulo 2^32.
  Type 2 samples CPhysical flags through the active gameplay backend.
  Drivers and passengers use the occupied car after its network ID and
  runtime slot agree. On foot the source is the local player. Spectator
  mode and incomplete spawns yield no report. Map gravity, contacts,
  water, collision and the damage rules used by 02AB/02AC. Flags with
  no equivalent in the native solver stay clear.
  Never dereference network addresses. Types 5 and 69 require GTA and
  SA-MP process memory. Types 70 and 71 refer to live CBaseModelInfo and
  CColModel objects, including runtime fields absent from the asset files.
  The mp_chat.pwn test menu exposes Check uptime. Use Physical flags in
  mp_vehicle.pwn or PC_TEST_MP_CAR with PC_TEST_MP_FLAGS to check type
  2 on foot, as driver and as passenger with SCM proofs toggled.
- Chat uses RPC 101 for player text, 50 for commands and 93 for server
  messages. Player names from 137 persist across stream-out until 138.
  Four pending lines can wait for a reliable send slot. The exact
  /rcon token selects reliable packet 201 with a little-endian 32-bit
  length and the command alone. The shared editor masks login passwords.
  On Vita submit /rcon login alone to open a separate password IME.
  Console credentials never enter the server browser or saved favourites.
  The legacy connection provides no transport confidentiality.
  The HUD wraps up to 100 stored messages by measured glyph width.
  It shows 10 to 20 rows, with a fixed endpoint when scrolled back.
  A hidden chat reappears temporarily while typing. PC_TEST_CLIENT_CHAT
  in the Linux join test checks local settings, draft recall and quit.
  Chat and dialogs retain single-byte offsets for CP1250, CP1251 or
  CP1252 (default). SDL UTF-8, Vita IME and 3DS touch keys share the
  converter in src/multiplayer/codepage.h. tools/multiplayer/chat_font.py
  generates its tables and 2-bit DejaVu masks. The multiplayer HUD uploads
  the extra glyphs into a 256x256 texture and uses their measured widths.
  The 3DS touch keyboard draws the same masks into the bottom console.
  Inline {RRGGBB} tags become colour changes at visible character offsets
  before wrapping. New rows inherit the last active colour.
  The shared font loader measures
  visible ink from font1 for menu alignment, edit cursors and chat.
  SDL uses T or F6. Select opens the nonblocking Vita IME or the 3DS
  touch keyboard. Online Start disconnects on both handhelds. While
  editing, the world keeps rendering and mp_tick services the session.
  After spawn, `mp_tick` saves the offline player and hides local traffic
  and pedestrians. `pc_play_move` runs movement, combat and driving, bypassing PCDRIVE.
  Shift+F4 or Start leaves, resets nearby collision and restores the player and
  draw callbacks. The PC/Vita SCM host implements actor position and
  heading setters for 00A1, 0972, 08C7, 09BC and 0173. Network spawn
  uses the same centre-to-feet conversion and health setter. Group warps
  remain incomplete on the desktop host.
- [PS Vita free roam](platform/vita/README.md) builds separately with `make -j4 vita`.
  `platform/vita/main.cpp` owns the native vitaGL loop and FPS sampling.
  `input.cpp` maps the pad to shared input bits. `gameplay.cpp` runs the
  same collision, actor, spawn, vehicle, pedestrian and HUD jobs as Linux.
  `platform/pc/sources.mk` shares the source lists, including SDL2 audio,
  PCDRIVE and the SCM VM. `stage.sh` stages the required local PC files
  under `ux0:data/sanopendreas/game`. The Vita build uses the Low-End population
  limits, a 144 MiB newlib heap and session controls for audio and distance.
  `make -j4 vita-assets` reuses the PC Low-End cache. `tools/portable/vita_world.c`
  exports exterior transforms, original IPL indices, time ranges, LOD links, meshes and
  RGBA4444 textures into a separate `build/vita/world.vw` (layout in
  `platform/vita/world_pack.h`). `world.cpp` validates the directory and bins
  placements into 128 m cells. It streams up to six meshes and eight textures
  per frame into a 16 MiB mesh arena and a 1024-slot texture cache.
  Both handhelds restrict the near-detail pass to cells within 110 m of
  the camera. A circle-to-cell test skips corners of the search square.
  Border cells remain unbounded because they also contain outlying anchors.
  Vita uses 64 KiB of compressed input staging. Larger records inflate
  directly into their reserved arena range in chunks with an exact output
  length check. Both handhelds omit the desktop mesh and texture caches.
  Vita also skips the desktop IPL render list while retaining the original
  instances for collision, signals and destructible props.
  Packed mesh IDs and texture slot indices fit in 16 bits. The visible
  placement list uses zero-based offsets so all 65,536 placements fit.
  Reset draw flags only for the previous frame's list. Check slot and
  byte budgets before texture I/O. A cursor tracks the first possible
  free slot and rewinds on eviction, including when an upload fails.
  Vita measures each mesh from its local origin during validation. A
  rounded-up radius occupies the high byte beside the 24-bit arena offset.
  The value 255 bypasses culling for large models. The free camera uses
  its own projection. Gameplay uses the shared view after shake and zoom.
  Consecutive static batches reuse the last texture binding. Server objects
  and signal draws invalidate that state.
  World textures allocate on demand up to 40 MiB of live RGBA8 texels,
  excluding driver overhead, deferred GPU frees and other render passes.
  Under pressure, at most 12 least recently used textures can be deleted
  per frame. Entries used in this frame or the preceding three stay mapped.
  If no entry qualifies, remaining misses wait until the next frame. RGBA8
  uploads avoid black textures on Vita3K with unsupported Vulkan RGBA4444.
  The PC renderer calls the Vita map callback between environment and
  dynamic passes. On Vita, offline characters, vehicles, weapons and custom multiplayer
  meshes use client arrays in batches of at most 512 triangles per material
  (`platform/pc/mesh_draw.h`). This keeps dense meshes out of vitaGL's fixed
  immediate-mode pool. The host test checks 98,307 vertices in one batch sequence.
  IPL indices connect fallen objects and traffic signals to
  the simulation. `renderer.cpp` supplies the free camera, pause overlay and
  procedural fallback. Version 3 of world.vw includes the multiplayer model catalog.
- Top screen = main engine, 3D (`render/`). Bottom screen = sub engine, 2D: either the
  software-rendered GTA HUD (`game/hud/`) or the text debug console (`hud/debugui`), SELECT toggles.
- `make build` produces four ROMs: `fat-` embeds NitroFS, unprefixed ROMs use
  `build/sanopendreas/` on SD. `.nds` is DS, `.dsi` boots DSi mode (16 MB RAM,
  134 MHz ARM9). `build/asset_run` creates isolated melonDS profiles per variant,
  with separate SD roots containing only `sanopendreas/` (not the asset cache);
  DSi emulation reads DSi BIOS, firmware and NAND dumps from
  `firmware/` or the local melonDS configuration. Both modes use the built-in DS BIOS unless
  biosnds9.bin, biosnds7.bin and dsfirmware.bin are all present in that directory. melonDS needs
  DSi SD emulation enabled even for the embedded NitroFS DSi ROM (`run`); that
  profile has an empty SD root, and its assets still come from the ROM.
- Code is a port of gta-reversed (`third_party/gta-reversed/source/game_sa/`, reference only,
  never compiled). Same class/function names in comments (`CTimeCycle::CalcColoursForPoint`) so
  the original can be found by grep. RenderWare calls are replaced by our GX code + DS formats.
- BlocksDS v1.24.0 is the sole toolchain: the root `Makefile` uses a local SDK
  or the pinned Docker image and `Makefile.blocksds` builds DS/DSi, NitroFS/SD.
  The ARM7 core is `arm7_minimal.elf`, audio uses BlocksDS/libnds channels,
  filesystem access uses a `device_io_t` device named `game:` to route
  read-only asset paths to NitroFS, DSi SD or DLDI FAT, and picolibc keeps
  its own heap above STREAM TLSF. All four ROM variants compile without
  warnings; DSi release SD and embedded reach the game in melonDS 1.1,
  while DEBUG DSi SD marker writes hang due to its SD/MMC emulation bug.
  For FAT lookup caches, `fs::initLookupCache` strips the `game:` device bits
  from `fileno()` and maps to the underlying FAT descriptor before calling
  BlocksDS `fatInitLookupCache`; passing the wrapper descriptor directly
  fails. An unavailable cache falls back to normal reads.

### Target harness

- `build.sh` / `build.cmd` compile `tools/portable/harness.c` as a native C
  launcher (`build/harness`), which reads the strict flat `profiles/*.conf`.
  `./build.sh list` lists targets; `./build.sh nds` is shorthand for build.
  `./build.sh build nds|dsi --source game` writes
  `build/{nds,dsi}/sanopendreas.{nds,dsi}` and the respective
  `build/{nds,dsi}/sanopendreas/` SD asset trees. `assets TARGET` runs only asset
  preparation. The profile's `artifact` names the output; `package` describes
  web distribution, not a CLI ZIP action. Existing `make` targets still write
  the legacy paths under `build/` and `nitrofs/`.
- PC profiles require the original game directory. The i686 and Raspberry Pi
  profiles automatically run the host converter `tools/portable/pc_lowend.c`.
  Native Linux and OpenBSD can request the same pack via `assets TARGET`.
  The PC-only SAPK v2 file at `build/pc-lowend.pak` has a CRC-checked sorted
  directory and independently zlib-compressed records. Its fixed-width
  little-endian layout is defined in `platform/pc/assets/lowend.h`.
  The converter reuses the native DFF/TXD, worldcol and IFP converters.
  The SDL renderer submits material batches with float vertices and 16-bit
  indices and uploads world textures capped at 256×256. The Low-End startup
  path pages precomputed collision models through the shared collision cache
  and reads DANM keys for pedestrian animations. The original game directory
  supplies the map index, player model and missing render assets. Switching
  graphics clears render caches. Desktop world texture lookup uses 4096
  hash buckets with one-based slot chains. It compares both dictionary
  and texture names, including for cached misses. Slots fill sequentially.
  A full cache evicts the oldest entry outside the current frame and
  unlinks it before reuse. The Linux environment test checks the chains
  across quality changes and under a forced 16-slot limit.
  The original DFF render cache converts vertex axes once at load time.
  Each material submits indexed triangles in groups of up to 512. Desktop
  and Vita reject off-screen static instances after LOD resolution and
  before texture lookup. Fallen props, signals and multiplayer objects bypass
  this test. The collision and animation readers keep
  their startup data until shutdown. No DS wire format changes are involved.
- Both PC renderers use the low byte of IPL area fields, following
  `worldplan`. Upper placement flags on beaches and other exterior objects
  must survive area filtering as exterior geometry. SAPK v2 invalidates
  older packs that skipped these placements.
- `platform/pc/water.cpp` reads visible exterior polygons from
  `data/water.dat` using the portable vehicle parser. It feeds the shared
  `src/game/waterlevel.cpp` queries, excludes high interior pools outside the
  signed centimetre range, and draws translucent water after opaque geometry
  with time-cycle colour and scrolling procedural ripples. The physical
  surface remains flat. The SDL player can tread water, swim and walk
  ashore. Dry ground is recorded every 30 stable simulation steps for
  recovery from voids and excursions beyond the playable map.
- SDL2 builds share `platform/pc/main_sdl.c` and use separate object directories
  under `build/<profile>/`. Native `linux` and experimental native `openbsd`
  start with Standard graphics. `linux-x86-lowend` (i686) and `linux-aarch64-rpi`
  (ARMv8-A) default to Low-End. F1 saves the preset per profile via SDL's
  preferences directory. Lowering the cache limits frees surplus meshes and
  GL textures between frames and invalidates lookup hints. The Windows
  explorer uses a separate Win32 entry point.
  It loads original gta.dat/IDE/IPL/IMG/DFF/TXD files at runtime, with SDL2 +
  OpenGL on Linux and OpenBSD (untested) and Win32 + OpenGL on Windows. The executable currently
  supports world exploration, the shared clock, weather, time cycle and
  linked exterior LODs. Linux starts on foot in Grove Street and retains
  free camera on F2. Windows currently runs the explorer only.
  Missions, streamed music and saves are still DS-only. Additional console profiles can be listed
  before a backend exists, but unsupported platforms refuse CLI builds and
  are withheld from the browser selector.
- SDL audio shares AESoundManager, the vehicle, pedestrian and weather
  entities and twin loops with the DS build. The shared event and surface
  tables use the platform file layer. During vehicle loading,
  `platform/pc/audio_banks.cpp` reads PakFiles.dat and BankLkup.dat and
  opens the original FEET, GENRL and PAIN_A archives. It queues individual
  PCM16 sounds and services them on the game thread with a 1.5 ms loading
  budget and 0.8 ms during play. Up to 512 samples and 16 MiB stay resident
  until the audio device closes. Preload fist, blade and other melee swipes
  before the first swing. Missing audio leaves gameplay available.
  `platform/pc/audio.cpp` follows the camera and assigns the player and
  nearest vehicles to the shared eight vehicle entities. The shared
  manager prioritizes 32 virtual voices across 14 output channels. SDL
  mixes 48 kHz stereo float samples, using linear interpolation, original
  loop points, playback rates, gain, panning and a final output clamp.
  `platform/pc/sdl_output.h` opens SDL output for the intro and gameplay.
  On Linux i686 with PulseAudio headers, failed automatic SDL device
  selection can fall back to a dynamically loaded libpulse-simple.so.0.
  An SDL worker feeds stereo float PCM from the intro queue or game
  callback. The worker releases the channel lock before blocking writes
  and joins before sample storage is freed. SDL_AUDIODRIVER overrides
  bypass this fallback.
  The mixer callback never allocates or reads files. A device lock guards
  channel updates. During network play mp_tick services the same audio
  manager once per frame after peer updates, including chat and dialog
  frames. Driver controls feed the next mix. Remote drivers activate
  engine audio on their synced vehicles. 3DS keeps NDSP active in play.
  Free camera and focus loss pause output. F3 mutes
  effects and minus/equals adjust volume for the current session.
  For the Linux online audio regression, host mp_vehicle.pwn on port
  17777 and run PC_TEST_JOIN=1 PC_TEST_DRIVE=1 PC_TEST_MP_CAR=1
  PC_TEST_AUDIO=1 build/linux/pc_walk_test game. SDL_AUDIODRIVER=disk
  and SDL_DISKAUDIOFILE=/tmp/online.raw capture 48 kHz stereo float PCM.
  Vehicle events include gear sweeps, horn (H), pursuit sirens, skidding,
  doors, engine start, impacts and fire. Surface footsteps fire when the
  active gait crosses 1/15 and 17/30 of its cycle. Landings, swings, contact, player pain and weather use the
  same event tables. The SDL port has no streaming music or dialogue yet.
- The SDL HUD in `platform/pc/hud.cpp` loads font1 from models/fonts.txd
  and decodes one of the 144 radar TXDs in gta3.img per loading step.
  A 1536×1536 atlas spans 6000 world units, with the northwest tile at
  the top left. A textured disc rotates with camera yaw and follows the
  player's position. Its radius eases from 180 to 350 m with speed.
  The player arrow uses heading relative to the camera. Pricedown digits
  show the view clock and player money above the health bar. The gameplay
  pass runs after water, preserves OpenGL state and hides in free camera.
  Desktop SCM time, money and player health callbacks use those same fields.
- The SDL host in platform/pc/scm_vehicle.cpp implements weather forcing
  and release (01B5–01B7), regional weather at spawn (0915), clock snapshots
  (0253/0254), time queries (00BF/00C1) and calendar advance (088E). Clock restore keeps elapsed
  minutes and the days-passed stat independent of the saved date.
  The SDL environment bridge passes the 04F9/04FA extra colour index and
  one-second transition weight into CTimeCycle. Linux, Vita and 3DS share
  platform/pc/atmosphere.cpp. The loader decodes four particle.txd sprites
  before context creation and uploads them on the first sky pass. The sky
  projects celestial bodies, stars and clouds using the active camera.
  Rain, lightning, sand and two weighted timecyc.dat colour layers draw
  after the world and before the HUD. Low-end profiles reduce stars, cloud
  layers and rain streaks. This does not implement framebuffer bloom.
  SA:MP InitGame reads the unaligned time and weather after marker mode.
  RPC 29 sets both hour and minute (00C0). RPC 30 controls clock
  progression and visibility. ScrToggleClock snapshots the running
  time on pause. RPC 94 changes only the held hour, preserving minutes.
  GET_TIME_OF_DAY (00BF) reads the active view clock. RPC 152 records
  the clock mode at receipt, even for multiple updates per frame.
  A stopped clock sets old, new and forced weather immediately (01B6).
  A running clock sets the forced target for the next transition (01B5). RPC 133 sets the
  local wanted readout (0–6) for the HUD and SCM queries 01C0/010F.
  Only the server changes this online value. Offline crime and dispatch
  stay suspended. RPC 111 and offline SCM 02A3 select the same letterbox
  pass, hiding the game HUD but keeping server UI and chat accessible.
  Test with PC_TEST_MP_PICKUPS and mp_pickups.pwn via /tests.
  Save the offline clock and weather during class selection
  and restore them on leave. Use PC_TEST_MP_WEATHER with the vehicle
  fixture to check the six presets in the /tests menu.
  The shared rules for 01EB/03DE scale traffic and pedestrian budgets.
  0732–0734 filter new vehicles, 06D0 gates pursuit and 0975 classifies
  emergency models. 01B4 and 09E7 share the input lock, with sprint, door
  and jump controls from 06AF, 07CC and 0901.
- 0223, 0226 and 0184 share the live NPC and player health values. 08AF
  clamps current health and subsequent healing for civilians, officers
  and CJ. 035F and 04DD affect NPC and player armour. 055E, 055F and 0945
  handle player limits. Damage follows the 0851 armour flag. 02A9 and 02AB
  distinguish local player melee from counters and direct script damage.
  Other damage sources still need separate checks. The SDL HUD
  uses 0826 and 03E7 to show or flash supported elements. 09B9 and 09BA
  control vehicle and zone names from GXT. Both backends use the same
  fade logic in src/game/hud_names.h. The PC_TEST_RULES regression runs
  small SCM programs against the desktop host in place of PCDRIVE.
- Desktop radar uses the shared 64-slot scm::ScriptRadar in the PCDRIVE
  host. Globals 72–108 hold ten patrol blips. Global 112 holds the objective.
  0186 and 0187 track live vehicle and character positions after VM updates.
  Each patrol changes from light blue to red when the officer dismounts
  (0165). 0164 removes old traces. Entity removal and slot reuse detach
  traces before another entity can inherit the handle. pc_radar::objective
  queues a world coordinate (018A) or a sprite (02A8). Distant objectives
  stay on the rim. Short-range traces, flash and zoom use the VM flags.
  075C queries live handles. 07E0 changes threat tint and 0168 scales
  plain radar traces. 018B selects neither, world, radar or both via the
  shared display bits. pc_draw_world_blips draws the DS-style translucent
  ring after water with depth writes disabled, independently of the HUD.
  Exterior landmarks use a separate list of up to 256 entrance positions
  from enex_parse during text IPL loading. The HUD decodes at most one
  icon from models/hud.txd per radar tile job. Missing sprites use the
  outlined trace fallback. No radar texture reads happen while driving.
- The SDL civilian loading job in `platform/pc/pedestrians.cpp` samples
  up to 32 distinct civilian models (20 at Low-End startup) from the
  21 urban groups in pedgrp.dat using peds.ide. The loading job shuffles
  candidates independently of path selection and loads one original model
  or NODES area per step. Walkers and civilian drivers share the same pool
  across the map. Cars retain their driver's skin until the driver leaves.
  Two further jobs in `platform/pc/population.cpp` read the 480 popcycle.dat
  rows and scan main.scm with the DPED converter's pedscm_scan. The mutable
  SCM zone table uses the indices of info.zon. The smallest XY zone sets
  the population type, with type 5 as fallback. The clock selects the
  weekday or weekend row in two-hour slots. DS and SDL share the weekend
  boundaries and city group mapping in `src/game/popcycle.h`.
  Spawn weights the available urban groups by that row among the least
  used skins, selecting the oldest assignment within each group. If no
  weighted group is available, the oldest least-used model wins. The
  row's pedestrian limit is capped by the graphics profile before SCM
  density (03DE). 0767 updates zone types, 08D3 reads the current type
  and 09B7 blocks new patrol dispatches without removing existing officers.
  08CA restores the zone defaults saved during loading.
  Pedestrian node indices include each area's vehicle prefix. Compact links
  retain the source area and node numbers for cross-area walks.
  Up to 15 pedestrians (seven in Low-End) wander, pause, avoid the player,
  take turns chatting in pairs and run sideways from approaching vehicles.
  The 60 Hz step uses path heights outside the local collision window.
  SCM character queries read handles 2–16. Handle 1 remains the player.
- Offline SCM vehicle orders on desktop, Vita and 3DS live on the
  controlled Car. VehicleHost validates the driver and binds 05F1–05F4,
  07F8 and road missions from 06E1 and 00AF. Positive targets identify
  cars, negative targets track actors and zero uses the player for pursuit.
  trafficStep updates these cars before ambient traffic at 60 Hz, including
  slot zero. CCarCtrl escort and pursuit goals use shared scm_traffic.h
  calculations. Distant goals use short road links refreshed every 30
  ticks. Vehicle and actor release invalidate references before slot reuse.
  09B2 samples the three permanent and up to six ready street models
  using vehicles.ide classes and frequencies, without starting a load.
  PC_TEST_DRIVE=1 PC_TEST_CONVOY=1 exercises these paths in pc_walk_test.
- Offline gang wars on desktop, Vita and 3DS reuse Vm::gangCasualty
  and Vm::advanceGangWar. The PC host connects lethal player hits,
  gangOpposition and timed HUD notices. A dedicated gangDefense hook
  allows local counterattacks without enabling unrelated DS map brains.
  The YOLO loadout enables wars and restores the previous Story switch
  when toggled off. Story scripts control the switch with 0879.
  The VM checks mission gating (08A3), training (08AC, 08B3) and
  zone restrictions (090C, 090D). 087A includes the approach and breaks.
  0A03 requires an active wave. See the DS rules below for timing.
  Recruitment prefers existing ambient rivals within 35 m. Fill one
  vacant slot per poll from the street paths. When the pool fills, prefer
  recycling the farthest unprotected dead ambient actor beyond 10 m
  before retiring a distant off-camera pedestrian. A wave member can pursue
  up to 50 m and is exempt from ordinary population trimming. Only the
  living-to-dead transition advances the wave counter. The offline
  radar clips live zone rectangles to the same disc as multiplayer
  zones and marks the encounter and its opponents. Training hides
  this overlay. Control persists only in the current game.
  PC_TEST_TURF exercises PCDRIVE damage in YOLO. PC_TEST_GANG covers
  all eight commands, training, capture and a failed defence.
- Ambient gangs use the same actor slots and paths. The SDL loading job
  reserves three skins per gang (two at Low-End startup) from pedgrp.dat
  groups 42–49, separate from drivers and ordinary walkers. The two unused
  aliases of the Aztecas do not get separate slots. The zone strengths,
  popcycle gang percentage and SCM flags 08EA and 0983 affect new arrivals.
  Regular spawns prefer distinct models and stop at the available skins.
  Gang-only mode permits repeats. With gang wars enabled Ballas and
  Vagos can also reuse a skin to reach three opponents on Low-End.
  076C and 076D modify and read the same
  strengths used by 08E2. 089F reports the live actor type.
  CGangs::GetRandomWeapon uses the DS gang table or the three 0237
  choices on a one-in-three roll per spawn. An empty choice leaves the
  actor unarmed. Guns start with one magazine or six rounds, whichever
  is larger. Unsupported weapon types still use unarmed combat.
  CEventAcquaintancePedHate scans are staggered over 30 ticks. Only Hate
  initiates a fight within 14 m. 077A–077C change directional attitudes
  per resident pedestrian, overriding 0746/0747 type defaults. Removing
  hostility interrupts passive attacks. Direct retaliation and 05E2 orders
  keep their target. Nearby allies within 12 m of a victim join against
  the actual attacker if they can see them. Aiming checks other actors
  and vehicles before committing ammunition.
  Rival damage uses the host armour and health rules without charging CJ
  for crimes. Lethal hits reuse the cash pickup thread. DamageHistory
  reserves 25 additional street handles outside ARM9 for 031D, 0467 and
  051A. Removing a pedestrian clears damage links and combat targets.
  PC_TEST_GANG exercises weapons, relationships, territory and retaliation.
- Offline Linux, Vita and 3DS share tactical combat in pc_ped. Each shooter
  can reserve a protected position behind a stationary vehicle enabled by
  0957. Ground and shot traces validate the crouch and firing positions.
  Neighbours delay exposure so both actors can alternate bursts. This
  uses local movement and does not plan paths around arbitrary buildings.
  PC_TEST_TACTICS checks staggered shots, duck controls and vehicle fire.
- The shared PC, Vita and 3DS SCM host uses 036A/072A for direct driver
  placement and 0430/072B for direct passenger placement. 05CB/05CA
  reserve the driver or passenger seat through the timed door approach.
  05CD holds the seat through the exit motion. 0676 reserves the right
  seat of the same row until the shuffle finishes. The dedicated patrol
  controller keeps its own assignment and dismount path. Remote players
  follow network events. 0431 checks reservations while 0432 and 046C
  report seated actors. Passenger index -1 selects a free seat on entry.
  Rendering uses the model's rear anchor when present. PC_TEST_TACTICS
  exercises these commands through SCM bytecode. An ambient gang
  passenger may spawn in one moving offscreen traffic car. 0713 targets
  actors, cars or coordinates using range, fire rate and vehicle-relative
  firing arcs. Rotate target offsets, end the order after leaving the
  acquired abort radius and hold aim at zero fire rate. The nine styles
  approximate CTaskSimpleGangDriveBy, including its burst timer.
  Fist contact uses two short body traces limited by world geometry and
  the nearest melee target. EV_BODY_HIT uses collision bank 39, sample 65.
  SCM melee proof and hidden damage are respected. Three hits on one
  component select its damaged variant without detaching it. Online,
  melee edges use the same collision path and vehicle ownership rules.
  If no stationary car provides cover, actors probe adjacent wall ends
  for a clear firing position. The common shot trace
  excludes the shooter's vehicle. 0501 gates driver fire with an SMG
  from slot four while preserving the selected on-foot weapon.
- SDL captures relative mouse movement for camera rotation and releases it
  while settings are open or focus is lost. The shared pad maps left click
  to attack and right click to targeting. The 60 Hz walking loop buffers
  taps and checks range, facing, height and map occlusion at each contact.
  Short PCMELEE threads share the PCDRIVE interpreter. Each hit, counter,
  wallet and pickup event uses its own SCM locals so simultaneous events
  cannot overwrite one another.
  Opcode 0851 updates health. Civilian fear and temper in pedstats.dat
  influence the choice between 05DD (flee) and 05E2 (fight). A fighter
  follows the player between swings and rechecks sight and reach at
  contact. A surviving hit interrupts any pending contact and plays
  HIT_front through its full duration. CTaskSimpleFightingControl supplies
  the random attack interval at 60 Hz using pedstats.dat field J or
  the SCM 07DD override. Rate 40 selects field J for ambient pedestrians
  even when explicitly set. The default first punch uses six damage
  points from the melee table. The first counter waits for recovery before
  counting down. Later intervals include the swing itself. The melee
  random stream is independent of pedestrian spawns and path choices.
  Each swing renews pursuit for twelve seconds. The task ends
  beyond 25 m, on a large height change, or if the player dies, enters
  a vehicle or swims.
  Offline standard fist contacts use UNARMED_1 damage (6, 9, 15) from
  game/melee.h. The PCMELEE thread tests 0118 after 0851 and runs 05BB
  on surviving knockdown hits before issuing the fight or flee order.
  Street NPCs and foot patrols finish the fall, wait for the requested
  ground interval, then get up. A negative interval holds the pose until
  cancellation. Player handle 1 shares the fall and recovery controller
  with online melee. 062E reports 05BB until the get-up clip finishes.
  Clearing tasks releases an indefinite hold. A separate offline FightA_G
  checks the target handle,
  forward reach, height and line of sight again at tick 21. A surviving
  floor hit plays FLOOR_hit or FLOOR_hit_f and extends recovery. Multiplayer
  keeps its own hit reporting and does not run the offline fall task.
  A fatal hit suppresses both responses and holds the final fall pose
  for up to ten seconds. Vehicle initialization failure leaves a direct
  host fallback for on-foot damage and reactions.
- Desktop free roam assigns $5–50 via 03FE on civilian spawn. PCMELEE checks
  0118 before and after damage, then creates a cash pickup with 02E1 at
  the fallen civilian's coordinates. The shared temporary pickup pool uses
  60 Hz timestamps. After 45 ticks a living player within 1.25 m can
  collect cash through 0214, 0109 and 0215. Unclaimed cash expires after
  45 seconds. Permanent 02E1 pickups persist until collected or removed.
  Desktop, Vita and 3DS stream pickup objects such as money (1212), health
  (1240) and armour (1242) through the map renderer without adding collisions.
  Weapons use the equipment mesh pool. The 3DS staging list also includes
  the default.ide weapon models in pickup_meshes.inc. Online type 1 stays
  visible and reports continued contact every three seconds. Type 14 requires
  a vehicle. Bribes also work in vehicles. Only the server grants online rewards.
  Offline 0213 and 032B items use the shared pickup pool. Walking over an
  eligible item restores health or armour, removes one wanted star, grants
  money or gives the weapon with explicit or default ammunition. Street
  types 2 and 15 can regenerate after the player moves away. The desktop
  host detaches 03DC radar markers on collection, expiry or 0215 removal.
  Shop, mine and special pickup behaviour remains incomplete.
- Desktop WASD input applies the selected walk, run or sprint speed on
  the first movement tick. Turning while moving still uses pedmove::turn.
  The idle-to-run and idle-to-sprint animation transitions take 50 ms.
- ARM9 and the shared PC single-player host use `game/sprint_energy.h`
  at 60 Hz. The DS estimate for stat 22 gives five seconds at stamina
  zero and eight at 100. Exhaustion blocks sprinting until the reserve
  exceeds 40 percent. Running restores 15 percent of the drain rate.
  Walking and resting restore 50 percent. These capacity and restart
  values are port choices because the reference delegates those functions.
  0330 bypasses exhaustion for player zero without refilling the reserve.
  06AF still disables sprinting. PC filters input before weapon handling
  and locomotion. Actual movement drives energy use and fitness training.
  Non-BMX vehicles recover energy. Spawn and respawn refill it, while
  teleports preserve it. Multiplayer movement bypasses offline fatigue.
- On the shared PC host, SWITCH_WORLD_PROCESSING keeps the script clock
  running while suppressing movement and scene drawing. Script FX read
  live slots directly. The HUD draws the night tint before UI elements and
  scrolls CRED labels on the VM clock. SET_MUSIC_DOES_FADE scales the
  mission stream independently of SFX and multiplayer streams.
- Aim + Right accepts a script trip offer. The host services destination
  prefetch under the fade and checks collision before moving the selected
  vehicle. A failed probe restores the original collision window. For
  script-controlled trips, 0A36 consumes the ready flag before DO_FADE.
  The offline chase camera uses the same zoom factors as the DS host.
  Closing the in-game server browser triggers 09FA for one VM tick.
- Offline kills and wrecks feed CDarkel frenzy events at the same
  transitions that update model totals. The damage log supplies the
  weapon ID. Repeated damage to a corpse or wreck adds no credit.
- Offline Linux, Vita and 3DS use pc_street for gunshot reactions and
  crime reports. PC-family and DS use `ped_reaction.h` for
  CEventGunShot's 45 m ambient radius and CPedIntelligence's 15 m
  default perception (40 m for gangs). For scripted listeners a positive
  098A overrides perception for shots only. Zero restores the default.
  Gunshot checks use 3D distance. A silenced pistol requires a forward
  view and line of sight. Civilian witnesses break
  conversations and flee. Hostile gang members can engage the shooter.
  PC direct aim checks use the crosshair target every eight simulation
  ticks. Group members ignore one another's aim and gunshot events.
  Police witnesses must share the player's area. PC ally alerts prefer
  nearby eligible friends within 15 m, up to three by default. 074E
  changes the radius and count. This approximates the original scanner
  and still requires visibility of the aggressor. Script orders, seated
  actors and ongoing fights take priority.
  Before the AI step, the player vehicle sweeps its body spheres against
  standing or crouched actors, including stationary shooters. Collision
  proofs and the 0851 damage path apply to hit-and-run injuries.
- `src/game/wanted_rules.h` owns CCrime scoring, CWanted thresholds, caps,
  presets, detection floors, decay and the report queue for the PC family,
  PSP and DS/DSi. Each backend owns its clock, entity keys, police queries
  and script state. DS uses 60 Hz ticks and the other clients use milliseconds.
  Player-caused wrecks score 70 within a 30 m detection radius. Planes
  and helicopters score 400 with a 60 m detection radius, except the RC
  Baron, Raider and Goblin. DS and PC report once on transition to wreck.
  Each queue holds 16 reports (192 bytes on ARM9) without heap allocations.
  The PSP uses the six-star cap and default multiplier. On PC-family clients
  multiplayer bypasses local reports, decay and star writes.
- PCDRIVE sets the six-star cap via 01F0. The host keeps 16 CWanted
  reports keyed by crime type and victim. Unwitnessed reports mature
  after 500 ms. Theft and weapon discharge require witnesses. Suppress
  repeats for ten seconds. Police within 14 m
  react immediately, extending to 30 m for wrecks and 60 m for explosions.
  An assault adds 5 points, a gunshot injury 30 and an officer assault 45.
  Gang victims count at one third before truncation. 03C7 scales new reports.
  Stars start at 50, 180, 550, 1200, 2400 and 4600 points. Outside an
  18 m police radius, one point fades per second. Default and desert
  weather regions and interiors double this rate, except above one star in a law
  enforcement vehicle or aircraft. Crime detection and decay use the same
  3D range check for living officers (including scripted cops) and active
  police vehicles. Parked, wrecked and player-driven vehicles do not count.
  Observation holds at most one pending decay tick. 010D and 0110 reset pending reports. 010E only raises
  the level. 01C0 reads the live level and 010F gates patrol dispatch.
- 099E controls a single ambient officer on the pedestrian graph.
  Select an off-camera path node 23–44 m away outside no-cop zones.
  The officer joins a pursuit in place and counts against its budget.
  01F7 and 03BF suppress pursuit. Online sessions use server actors.
- Offline Unix, Vita and 3DS patrols share ten officer slots with SCM
  handles 17–26. The resident LAPD officer (280) and cruiser (596)
  cover missing assets. car_model.cpp streams one stage per frame into
  six slots after the online cache, retaining occupied or parked models.
  Police skins share the script actor cache.
  CStreaming::StreamCopModels alternates city bike shifts below three
  stars (072C, HPV1000 523 with officer 284). CCarCtrl::ChoosePoliceCarModel
  selects an Enforcer (427) one time in three at four stars, an FBI
  Rancher (490) at five, and a Barracks or Rhino (433/432) at six.
  Enforcers and Ranchers carry up to four officers. CCopPed equipment
  for skins 285–287 includes a Micro-Uzi, MP5 or M4 and 50/100/100 armour.
  CWanted::NumOfHelisRequired requests one Police Maverick (497) at
  three stars and two above that. 096A controls dispatch and withdrawal.
  Aircraft share the car pool and use separate 12/18 second response
  clocks, orbital follow targets and line-tested bursts from four stars.
  These flight paths, weapons timing and obstacle checks are local
  approximations. There is no tank cannon or helicopter rappel task.
  The [CWanted pursuit limits](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Wanted.cpp#L90-L126)
  allow 1/3/4/6/8/10 officers and 1/2/2/2/3/3 cars for stars 1–6.
  The PC family counts live pursuit members, including passengers. When a
  limit drops, the nearest officers retain pursuit, with drivers taking
  priority over passengers at equal distance. Surplus units leave pursuit
  without despawning on screen and can rejoin when capacity opens. Dead
  officers keep their pool slots during the death animation. Dispatch
  requires a free slot. The desktop scheduler waits six seconds before the first dispatch and
  10/7/5 seconds between reinforcements at stars 1–2/3–4/5–6 respectively.
  Nearby unoccupied cruisers still count against the car budget within
  65 m. Each officer owns their arrest timer, pose and pursuit state.
  CCarAI::AddPoliceCarOccupants pairs a driver with a front passenger
  from two stars if the officer budget permits. Above two stars the
  driver and then the partner get successive 25% shotgun rolls, with
  at most one shotgun per pair. Use one radar trace for the car and
  individual traces after dismounting through 05CD and 06E4.
  traffic.cpp selects an approaching lane 60–120 m away with an onward
  link, outside restricted zones and at least 38 m from other cruisers.
  Rank lanes against up to two seconds (45 m) of vehicle motion and
  penalize repeated approaches from the same direction. Both the spawn
  and a point eight metres down the lane must be outside the view.
  Above two stars, a reinforcement can deploy across an off-screen
  lane ahead of a moving vehicle if another unit is already chasing.
  Use CWanted weights 12/18/24/30 per hundred at stars 3–6, sampled
  once per eligible dispatch. Keep the lane route so the barrier car
  can resume driving on a diversion, impact or eight-second timeout.
  Scripted roadblock lines (04C0/04C1) are a separate system.
  Placement and dispatch timing are local approximations. The reference
  CCarCtrl::GenerateOneRandomCar delegates to the original executable.
  src/game/pursuit.h shares CCarAI mission weights, cruise speeds,
  MellowOutChaseSpeed, intercept lead and approach braking between the
  PC backend and PSP. DS converts 50 Hz velocity units for the same
  intercept and confirmed-stop decisions while retaining local steering.
  The PC police_chase.h exposes the original mission names to SCM 00AF.
  Change from road links to a clear intercept at 20 m (40 m head-on)
  and back at 50 m (60 m on foot) or when obstructed. A clear approach
  to a stationary vehicle or pedestrian straight ahead can start at 50 m.
  For pedestrians behind the patrol, turn back within 50 m on a clear
  street. Otherwise reconsider the next link at each junction, allowing
  the return lane when the pedestrian is well behind the junction.
  Limit speed by remaining braking distance and hold heading inside 9 m
  of a stopped car or 7 m of a pedestrian to allow dismounts without
  repeated U-turns. PC-family, PSP and DS patrols share CCarAI cruise
  limits based on flat speed from three stars up. MellowOutChaseSpeed
  uses 3D distance. At one or two stars a pedestrian within 20 m sets
  a limit of 5 AI units (4.17 m/s). PC and PSP use planar distance
  for the final stop, which can only reduce this limit. Plan
  at 12 m/s² with up to 15 m/s² available at normal grip. Civilian and
  moving-target braking stay unchanged. Officers confirm a slow player
  vehicle for 12 ticks (0.2 s), including time on approach. They exit
  below 2 m/s within 10 m, or after 24 ticks blocked within 25 m.
  Clear the exit retry delay as soon as 05CD succeeds.
  When pursuit ends, nearby cruisers lose their siren and resume lane
  following. Offline dispatch is disabled during multiplayer.
  The camera check uses the current view pose and rendered aspect ratio
  with extra clearance at the edges. Foot backup requires an off-camera
  floor hit 14–24 m away and a player on foot. SCM creates and directs
  the patrol via 00A5, 0175, 0129, 00AD, 00AE and 00AF. An officer can
  spawn on foot via 009A when no patrol car can be placed. 05CD and 06E4
  handle dismount and pursuit. The arrest hold requires a stationary
  target for 0.75 s on foot or 2 s at the driver door. 0741, 0110 and
  00BA handle arrest, clearing stars and the three-second BUSTED banner.
  Desktop and DS share restart coordinates in game/police_stations.h.
- CRunningScript::DoDeathArrestCheck runs before the mission thread wakes.
  With a declared active mission flag and 0111 enabled, death or arrest
  cancels a pending scene wait and returns to the outermost GOSUB caller.
  The VM clears the flag and records the result for 0112. A thread without
  a return address cannot unwind.
- Desktop death handling in platform/pc/scm_vehicle.cpp starts PCDEATH
  on zero health (including 0970). It checks 0118, clears wanted status
  via 0110 and posts WASTED via 00BA. During the three-second hold,
  pc_play_move blocks movement and keeps the down or seated animation.
  The shared CRestart state resolves the next override (016E), mission
  override, nearby extra hospital (08DF) or registered station (016C).
  Free roam allows all cities and falls back to the eight DS locations
  in src/game/hospitals.h until scripts supply stations. Restart applies
  0414/08DD fee rules, advances the clock and calendar by twelve hours,
  releases the car and resets the camera, collision scene and dry
  recovery point. The same transition works without the optional car job.
- `platform/pc/actor.cpp` shares the HAnim hierarchy and skinning code
  between player parts and civilian models. Civilian foot height comes from
  the skinned idle pose. IDLE_chat overlays rotations on that pose so the
  unkeyed legs and root stay upright. Both PC and DS apply
  `game/shoulders.h` to player bones 301 and 302 after pose blending.
- The SDL vehicle loading job in `platform/pc/car_model.cpp` reads the
  Greenwood, Premier and Bravura definitions and handling through vehparse, resolves the original
  DFF frame hierarchy, wheel dummies and front seat, and uploads one model
  or generic TXD texture at a time. Paint uses the clean carcols colour
  without the vehiclegrunge256 dirt overlay. The vehicle renderer transforms
  the sun, world up and camera direction to each reflective atomic's frame.
  Vertex normals drive a sky-coloured highlight on paint and intact generic
  glass. This approximates an environment map and does not reflect nearby
  geometry. Indexed 3DS draws average up to eight samples per material.
  Road shadows use wheel spacing and project car, bike or helicopter
  masks onto the local collision plane, including parked network cars
  without wheel contacts. Characters use the pedestrian mask. Missing
  textures fall back to geometric footprints. Sun direction offsets the footprint and height fades it out.
  `platform/pc/car.cpp` shares the player
  and collision grid with the walking controller. Four ground probes sample
  the road below the rotated DFF wheel dummies. The mesh loader reads
  up to 32 COL2/COL3 spheres from the vehicle's DFF clump extension in
  the same pass. A missing or invalid body uses eight fallback spheres.
  The transformed spheres check world geometry and other cars in 3D.
  The in-memory DFF body holds up to 128 spheres (bus 34, Marquis 117).
  Each model caches the enclosing radius of its collision spheres about
  the model origin. The pair test rejects disjoint bounds before testing
  individual spheres, including long vehicles such as buses.
  Overlap-only queries return on the first usable contact. Impulse queries
  still accumulate all contacts. The wheel solver shares chassis axes across
  a physics step and reuses each fully compressed wheel's effective inverse
  mass across iterations. It reads updated velocities after every impulse.
  Pair contacts weight the normals and contact points by squared penetration.
  CPhysical::ApplyCollision and ApplyCollisionAlt use mass and turn mass
  to transfer linear and angular momentum at the contact point. The SDL player car uses a 60 Hz adaptation of
  CAutomobile::ProcessControlInputs, ProcessCarWheelPair and
  CVehicle::ProcessWheel (gta-reversed 7beed6d0). Steering filters the
  keyboard axis and squares its magnitude. Countersteering into a slide
  and the handbrake bypass the normal speed-dependent steering limit.
  The limiter uses the dry tarmac coefficient and forward speed along
  the chassis. Opposite lock requires lateral chassis speed above 2.5 m/s
  against the steering input. Rear slip alone does not lift the limit.
  Handling flag 0x10 disables the handbrake. Flag 0x20 steers the rear
  axle alone. Flag 0x40 uses the handbrake for opposite rear steering
  with gradual release. Wheel rendering uses both axle angles, including
  SA:MP driver sync (packet 200) with separate handbrake input.
  cTransmission gear thresholds and acceleration are cached per model.
  Pedal direction, gear selection and engine inertia use velocity projected
  onto the pitched forward axis, including the vertical part of SCM 04BA.
  The player transmission can cross multiple thresholds after a speed
  change. Traffic uses CalculateGearForSimpleCar and changes one gear per
  tick. 0918 overrides automatic ignition for a vehicle. 081D blocks
  restarts while broken. FIX_CAR restores automatic ignition. The same
  engine state gates traction, traffic acceleration and engine audio.
  Player nitrous doubles thrust and halves engine inertia except during
  a gear change. With nitrous fitted, tyre heat adds no rear grip.
  Traffic spends 09E9 charge only when accelerating above 2.5 m/s. It
  doubles the acceleration limit for up to 60 ticks without bypassing
  route speed targets. This approximates nitrous on the path controller.
  ApplyAirResistance scales all three velocity components using total
  speed and the shared 088B per-car multiplier (0 to 8).
  The per-frame coasting impulse uses the reference 30 Hz frame limit.
  The vehicle load job reads the rubber row of surface.dat and the wet
  grip coefficients and adhesion groups from surfinfo.dat. Missing tables
  default to dry road. CAutomobile::DoBurstAndSoftGroundRatios reduces
  intact wheel compression on sand by a fraction of tyre radius. Speed,
  wet roads and off-road flags reduce sink. DoSoftGroundResistance slows
  motion parallel to the chassis once per tick with any sand contact.
  Grass and gravel use their own wet coefficients in the loose group.
  The two off-road flags increase loose-surface grip by 15% or 40%.
  Each tyre combines braking or drive force with lateral demand, limited
  by surface grip, rain, tyre damage, axle bias and previous slip. Wheel
  forces use the steered forward and lateral axes tangent to each road
  surface. A burst tyre retains half its adhesion. A locked wheel carries
  traction loss into the next tick even when its demand is below the grip
  limit. Reverse wheelspin is cleared after resolving the contact impulse.
  Anti-dive uses the actual brake or drive state of each wheel.
  Suspension and tyres use the 3D velocity and moment arm at each patch.
  SCM 01EC scales spring support by 0.75 and doubles damping before
  the damping cap. Below 7.5 m/s hydraulics cap the damping coefficient
  at 0.1 and hydraulic geometry increases spring force by 50%.
  A 0.1 degree/s yaw dead zone applies only with straight steering and
  four intact, rolling tyres without slip.
  On conventional cars the handbrake locks the rear wheels. Simultaneous gas and brake can
  spin driven rear wheels from rest. Steering during a rear burnout
  generates yaw based on axle position and turn mass. Hot rear tyres
  do not boost grip while the handbrake is engaged. Independent wheel rates
  decay in the air, respond to throttle on driven wheels and drop to zero
  under lock. Slip at the patch feeds the vehicle's original skid loop and
  `platform/pc/tyre_effects.cpp`. The renderer draws shared CSkidmarks
  strips and up to 48 short-lived smoke billboards. Low-End halves smoke
  emission frequency. SCM 07EE enables forced marks on moving, grounded
  tyres, including nearby traffic, without adding smoke or sound.
  CAutomobile::SetupSuspensionLines sets static ride height from wheel
  radius, suspension limits and spring strength. During player driving,
  ProcessSuspension integrates vertical velocity, pitch and roll under
  gravity, road-normal forces, damping and wheel torque. All four dampers
  sample the same chassis motion before their reactions are applied.
  ProcessCarWheelPair scales grip by eight times the product of spring
  compression fraction, spring strength and axle bias, capped at two.
  Dampers influence chassis motion separately. Spring compression controls
  rendered hub height. Each CAutomobile suspension line runs along the
  chassis up axis from the upper stop to full extension plus tyre radius.
  The hit fraction determines spring travel. The COL hit point supplies the
  torque arm and tyre trail location. At full compression a desktop contact
  solver applies nonnegative impulses along each road normal. It alternates
  wheel order for up to twelve passes and stops early once the largest
  impulse change divided by chassis mass falls below 0.0001 m/s. Vertical
  overlap correction uses the road slope. A single axle landing retains
  pitch and vertical momentum. Unsupported wheels contribute no tyre
  impulse. 06A2 and 02E3 include vertical speed. 09D0
  checks the contact mask. 01F3 accounts for clearance and body support
  so an overturned car resting on its roof does not count as airborne.
  With fewer than three wheel contacts for over 500 ms, steering changes
  the local centre of mass height. The effect grows for one second and
  resets at three contacts. Frame uses the top of the COL spheres as an
  estimate of the original bounding box height. 01F4 tests chassis up Z
  below -0.5. 0190 and 0191 manage the shared 018F timer (> 2000 ms).
  Inverted cars without the player lose 200 health per second unless
  protected by 03ED or the damage rules. The last point is reserved for
  the fire timer. 03ED also suppresses inverted non-player impacts.
  With neither wheel nor body support, CAutomobile::ProcessAI applies
  driver torque about the chassis axes. A/D rolls the chassis, Space
  redirects that input to yaw, and I/K or keypad 8/2 controls pitch.
  Throttle blocks pitch and roll. The 1 rad/s limit only restricts input
  that would increase spin. Impact momentum is preserved and drivers can
  counterrotate. This uses a neutral driving skill multiplier. SCM control
  locks and forced braking disable aerial input. Without driven wheel
  contact, cTransmission free-revs under throttle using engine inertia
  and resets the drive response to 0.1 for touchdown.
  Gravity continues past full suspension travel. A longer ground query
  tracks the landing surface and limits falls into unloaded geometry.
  Pitch and roll wrap through full turns. Motion uses up to 32 collision
  substeps per tick based on linear speed and angular travel about the
  centre of mass. CVehicle::SpecialEntityCalcCollisionSteps informs the
  0.2 m player-car and 0.15 m player-bike spacing. The solver also limits
  spacing using the smaller body spheres. The remaining time is divided
  again after a change in velocity, including retry after a glancing hit.
  An extreme scripted impulse can exhaust the step budget and discard
  the remaining time in that tick. ApplyTurnSpeed
  rotates the entire basis about the centre of mass using Rodrigues'
  formula. The renderer and camera use the closest equivalent Euler heading.
  Specialized vehicles check the interpolated body pose along their
  proposed translation and rotation against other vehicles. The sweep
  retains world-space velocity and angular velocity and stops at the
  first centre ray world hit. It is limited to 32 samples. Existing
  wheel, nose and ground probes remain responsible for terrain contact.
  02F8 and 02F9 use the horizontal components of the pitched forward axis.
  Resting bodies probe one extra COL unit below the hull to bridge rounding
  gaps. Sphere contacts approximate the body. Buoyancy is unsupported.
  Inside 10 m, traffic uses the same springs with acceleration and cornering
  from the path controller. Distant cars use route elevation and slope.
  Local coasting vehicles retain their vertical and angular motion after
  collisions. Parked cars use a static fit when spawned.
  The renderer measures the DFF wheel radius in the YZ plane once and
  scales each axle to the IDE diameter.
  The player can enter at the nearest unobstructed front door below 1.5 m/s
  and exit at low speed onto clear ground. An overturned car uses a checked
  landing without the upright door animation. The player approaches the door,
  opens it, pulls out an eligible driver, enters, closes the door and takes control.
  Offline entry rechecks driver protection (039E and 0526) after opening.
  SCM drivers keep their actor handles and inventory. Passengers without
  stay or exit restrictions get a leave task. Ambient drivers use pedestrian
  temperament to flee or pursue the car for up to six seconds after recovery.
  A pursuer can force a checked player exit at low speed and resume traffic
  with the original skin through the driver entry task (05CB). Theft requires
  a nearby officer with line of sight. Multiplayer keeps server-controlled seats
  and wanted levels.
  Entering an empty car from the right adds the seat shuffle. Approaching
  an occupied car on the right tries a path around the rear or front.
  Each animation advances at 60 Hz. During the door clips the car renderer
  positions the player relative to ped_frontseat using unextracted ped.ifp
  root motion. The door angle is applied at the matching door dummy in the
  DFF hierarchy for opaque and glass passes. Steering, throttle and repeat
  interaction are ignored until the transition ends.
- `platform/pc/traffic.cpp` loads one original NODES file per job step
  through pedpath_parse, keeping vehicle nodes with area-local indices and
  cross-area links. Closed, roadblock and water nodes are excluded from routes.
  SCM 0423 scales AI acceleration and braking per vehicle from 0 to 8.
  Steering authority saturates at 2. The factor defaults to 1 and has
  no effect on player driving, including after a carjacking.
  The ambient driver loop runs at 60 Hz and shares veh::TrafficRoute lane
  offsets, projected heights and bend lookahead with ARM9. Drivers brake for
  cars and the player. Near the player they also probe the collision grid.
  Pedestrians reject cars outside a conservative 1.5-second travel bound
  before projecting onto the lane, including when a car reverses. A separate
  3.39 m radius encloses the rotated pedestrian exclusion box. Traffic light
  fans reuse one ring of offsets in pole-local coordinates.
  Story and YOLO share three resident civilian models and a shuffled pool
  of 70 additional road vehicles. The offline loader in car_model.cpp
  advances one stage per frame across six slots (three on Low-End).
  Spawn selection favours the least represented available model and
  honours SCM suppression. Live cars and detached parts pin their models
  until the last reference disappears. SCM can resolve ready models by ID.
  These slots are independent of police and multiplayer streaming.
  Standard targets eight cars and Low-End five. Traffic spawns 32–125 m
  away and retires beyond 160 m. Missing roads leave the parked car usable.
  Near drivers use a seated civilian rig. Beyond 22 m or without a
  civilian model the renderer uses a silhouette. Pulling out a driver
  transfers the same model to the pedestrian pool for CAR_jackedLHS,
  recovery, escape and a return to the nearest connected footpath.
  A seated traffic driver does not yet have a pedestrian handle.
- `platform/pc/road_rules.h` shares the ARM9 light phases and passing
  windows in `game/traffic_route.h`. At road load time, exterior signal
  heads within 20 m horizontally and 1–9 m above a junction mark it as
  controlled. The SDL world draw pass lights the loaded pole using the same
  60 Hz clock as traffic. A car committed on green clears the junction.
  For node-based driving, SCM 00AE styles 2, 3 and 4 ignore signals.
  Styles 0, 1, 5 and 6 obey them. Ambulances responding to a call and
  direct pursuits bypass the normal stop. Drivers account for perpendicular
  traffic within 11 m, including a moving player and cars already committed.
  At uncontrolled junctions the lower pool index resolves simultaneous
  approaches to the same node. Cars light their brakes during deceleration
  and while waiting at a signal. A junction hold cancels passing.
  On long segments drivers check the left lane for other vehicles before
  passing a parked or slow car. They steer back after 7 m of clearance.
- Desktop vehicle contacts project relative velocity onto the collision
  normal. Mass, turn mass and contact offsets determine the linear and
  angular impulses. One broad phase retains up to four overlapping
  chassis contacts, ranked by initial closing speed. After the first
  impulse the solver updates the closing speeds of the remaining pairs
  and resolves each approaching pair once. Separating pairs are skipped.
  Repeated sphere contacts within one pair are averaged as before.
  Automobile restitution is 0.05 and tapers below 3 m/s for car pairs.
  SCM 01EC doubles the effective linear and angular mass in vehicle pairs.
  06A3 still returns the handling mass in kilograms. 099A disables body,
  wheel and pedestrian contacts. With collision disabled, the car integrates
  scripted velocity and angular motion without gravity or driver input.
  CPhysical::ApplyFriction uses the relative
  velocity of the contact points after impact, including spin. Opposing
  tangential impulses are capped by the impulse needed to cancel slip
  and by a material-dependent fraction of the normal impulse. Chassis
  pairs use the 25% baseline calibrated for HARD/HARD. Map contacts
  scale that baseline by the original surface.dat adhesion matrix for
  CAR (HARD) against the hit surface, bounded to 0.8. The body sphere
  representation does not retain individual material IDs. Held vehicles
  contribute zero inverse mass to the friction calculation, like an
  immovable surface. The normalization retains the previous solver scale. A blocked substep retries once with the
  outgoing velocity to preserve travel along the other body.
  Parked cars coast after a hit and traffic temporarily
  suspends route steering. Above 3 m/s, CAutomobile::VehicleDamage converts
  normal impulse to 50 Hz units, subtracts a mass-dependent threshold and
  scales health loss by handling.cfg and player involvement. The PC family,
  PSP and DS use src/game/vehicle_damage.h. CAutomobile::VehicleDamage
  applies the Securicar, RC and Rhino multipliers where model IDs are
  available. A fatal collision leaves one health point for the fire timer
  except when a Rhino destroys another non-player vehicle offline. The impact direction in body
  space selects bumpers, doors, wings, hood, windscreen or trunk. Roof and
  underbody contacts do not damage bumpers.
  CDamageManager::ApplyDamage gates each component on a single strike
  above 150 weighted units. The PSP uses a simplified panel mask. Zero
  health disables propulsion. On the PC family, CBike::DamageKnockOffRider
  checks 08C6 for both seats before throwing either rider. Offline falls
  bypass armour, observe collision immunity and record the bike and cause
  54 for 051B and 031D. NPCs receive event 8. The PSP uses horizontal
  impact components and the unskilled player damage factor. DS retains
  its separate rider impulse threshold and scripted bailout.
  The desktop SCM host exposes health,
  visible damage and repair. Repairs restore intact meshes and 1000 health.
- Desktop vehicle damage uses SCM door order (hood, trunk, LF, RF, LR, RR)
  and seven independent panel bits. Removed components stay absent until
  repaired. DFF frames are classified during loading and all child meshes
  inherit the hinge or removal of their parent. Only separately modelled
  parts can detach. The PC renderer offsets damaged bumper, door, hood and
  trunk components in body space according to accumulated impulse. Each
  component stores a bounded displacement in centimetres. Local and full
  repairs clear it. Shared DFF geometry and collision spheres stay intact.
  A 12-entry cosmetic fragment pool reuses the original
  meshes for 150 ticks. Hard side impacts can puncture a tyre. Repeated
  severe impacts remove bumpers and progress doors, bonnet and boot
  from damaged to loose. Each further severe hit on a loose hinge has
  a one-in-eight chance to tear it off (CDamageManager::ProgressDoorDamage).
  Collision, SCM and multiplayer share removePart. The online clock advances
  hinges and fragments independently of offline traffic and fire damage.
  RPC 106 spawns debris only on removal of an attached, loaded component.
  Stream-in snapshots and duplicate updates do not generate fragments.
  SA:MP damage bytes cover the bonnet, boot and two front doors only.
  SCM tyre masks are
  shared in scm_rules.h. Wheel rendering remaps FL/RL/FR/RR to FL/FR/RL/RR.
  Flats reduce grip and acceleration, add drag and pull toward the flat side.
  NPC traffic also lowers cruise speed. The shared carBurning rule drives
  0495 and visual effects. Offline bullets, flames and secondary car blasts
  leave at least one health point so further hits cannot skip the five-second
  fire countdown. Direct explosive hits can destroy the car immediately.
  Fire expiry and 020B produce one type 4 explosion (0356), with a 9 m
  radius and line-of-sight attenuation by distance. The player, scripted
  occupants and police in that vehicle take lethal 51 damage through the
  normal proof and armour checks. Nearby vehicles can catch fire without
  a recursive chain of explosions. Online blast authority stays with the
  server. The wreck burns for 20 seconds. Full repair clears both timers.
  PC_TEST_RULES with PC_TEST_CAR_FIRE covers repairs and occupant damage.
  PC_TEST_PARTS checks the VM and draws the damage stages. PC_TEST_STEER
  compares flat and intact handling.
- The desktop collision source uses the shared roadprops thresholds plus
  standalone crates and box stacks from dynamic2.ide. A successful impact
  retires the individual COL placement. Up to 64 loose or toppled props
  animate in the original and packed render paths. Their motion is cosmetic
  and the original placement returns after 20 s once over 110 m away.
- The PC host shares the GMIS codec with ARM9. The boot frontend reads
  slot summaries on entry to Load Game. A selected snapshot survives
  PCMENU teardown. The final HUD loading step applies it after PCDRIVE,
  the actor, pickups and garage pools are ready. PCDRIVE keeps its own
  transient handles. Legacy sparse globals survive a free-roam resave.
- `platform/pc/campaign_save.inc` wraps a v14 payload in a GMIS v16
  campaign record. The wrapper CRC covers the inner checksum, the MAIN
  fingerprint, 43,800 bytes of globals after the initial GOTO, stats,
  script clock, mission flag, last pass key, up to 31 MAIN scripts and
  100 raw tag alpha bytes. The v15 reader checks the shorter CRC span
  and initializes missing tag bytes to zero.
  Each script stores its name, instruction pointer, return stack, wake
  time, comparison state and inline locals. A single static buffer keeps
  this record off handheld stacks. On load, start PCDRIVE first, check
  the MAIN fingerprint and address bounds before restoring script state,
  and reload the stunt jump definitions without replaying INITIAL.
  A mismatch falls back to player state with saving disabled.
  Streamed threads, transient entities and in-flight missions are excluded.
- MOB_LA1 requests model 330 before TASK_USE_MOBILE_PHONE. Resolve it
  through the existing cellphone prop in `platform/pc/weapons.cpp`.
  The PED_ANSWER_PHONE prompt maps to SCM pad button 4. Android reuses
  the offline save button while the prompt is active.
- In the stock INTRO2 mission, `platform/pc/scm_vehicle.cpp` checks the
  linked Ganton entrance and consumes Interact near the barber chair or
  pizza counter. Stream 62 (BARB) sets up the barber in private globals.
  The shared VM allows that service while Ryder runs. The same haircut
  and meal purchases as on DS signal completion to MAIN via byte offset
  2704 for the haircut or 2712–2720 and 352 for the pizza. INTRO2 handles
  the robbery, return trip and mission rewards.
- SWEET1 uses the original mission 13. The player and TASK_SHOOT_AT_COORD
  (0668) both trace the spray can (weapon 41, model 365) to the first
  obstruction and advance the nearest tag along the spray ray. A pulse
  adds eight alpha units up to 255. For 0702 and 08E1 the first
  completed value is 229. A fresh tag crosses that threshold on pulse
  29 and saturates on pulse 32. The crossing shows TAG_ONE or TAG_ALL
  for five seconds outside script widescreen. The six-tick cadence and
  hit radius are approximations. The can uses spraycan_fire and a green mist instead of
  the firearm hit path. The offline host switches from material 0 to 1
  at completion for model 1490 and models 1524–1531. The original DFF,
  packed PC, Vita and 3DS renderers apply the same material selection.
  Online play cannot change offline tag progress.
- PC-family offline movement uses SprintEnergy for crawl fatigue.
  CTaskSimpleSwim::ProcessControlInput restores half the resting amount
  during breaststroke, equivalent to 0.125 units per 60 Hz step.
- `platform/pc/checkpoints.inc` owns the offline save menu. 03D8 opens
  it and the first draw acknowledges 03D9. Closing queues 09FA once.
  Manual saves require a living player on foot. Autosave checks for a
  mission count increase or five minutes of play and waits for a quiet
  moment on foot. A temporary file must pass readback before rename.
  The VM keeps all 18 outfit key pairs. BUILD_PLAYER_MODEL, outfit
  restoration and checkpoint loading queue one changed body part per
  loading step or actor tick. The renderer matches DFF and TXD stems
  in player.img for torso, head, legs and shoes. It keeps the current
  mesh and texture until both replacements are ready. The 3DS staging
  job copies the full player.img for key lookup and reads entries on demand.
- Linux, Vita and 3DS share `platform/pc/frontend.cpp`. At boot the
  bundled PL_MPEG decoder streams movies/Logo.mpg into a reusable RGBA
  texture and queues its sound on SDL or NDSP. Skip and natural EOF close
  the temporary audio device before the game mixer starts. The two-second
  title uses title_pc_US in LOADSCS.txd. The main menu uses fronten2/back8
  and reuses the HUD font. PCMENU temporarily owns the shared VM and
  drives a one-column panel via 08D4, 08DB, 090E, 08D7, 08D8 and 08DA.
  The open.mp menu entry opens the server browser. Only open.mp servers
  are supported. Classic SA:MP servers can answer browser queries without
  supporting a join. The 0.3.7 and 0.3.DL options select wire protocols.
  The internal SAMP menu key and protocol identifiers stay unchanged. Queries run
  immediately. Join Game defers the handshake until the first gameplay
  tick so loading time does not consume the connection timeout.
  The editor stores OMP_REQUIRED in multiplayer.cfg independently of
  download settings. Endpoint resolution and reconnect preserve the policy.
  Session::receiveWire uses the open.mp 0.1.4 receive format negotiated by
  SAMPRakNet::ReplyToOmpClientAccessRequest. A three-byte opening reply
  may arrive before the server's session key. Only a validated framed
  reply activates the receive status. The packet checksum is checked in
  the UDP scratch buffer before RakNet sees any message or acknowledgement.
  A mode restart retains this state. Leave and failure clear it. A required
  connection fails before sending credentials if the server replies in
  legacy mode. Client sends retain their normal framing and RPC 25 omits
  the official-client version field. Browser queries remain public.
  The editor defaults to protocol 4057. Its optional 0.3.DL switch
  selects 4062 for the join and challenge response. Switching endpoints
  clears the option. DL skin RPCs 32/68/128/153/171 preserve registered custom IDs.
  In `src/multiplayer/download.inc`, RPC 179 accepts up to 39,001 records
  (10,000 skin IDs and 29,001 object IDs from open.mp SDK values.hpp).
  Four records fit inline. Larger lists grow on demand, with 32 bytes of
  metadata and 12 bytes of index links per allocated slot. Model IDs and
  DFF/TXD checksums have separate bucket chains. Always compare the full
  key after lookup. Growth preserves wire indices but invalidates pointers.
  Session reset releases both arrays. Linux requests a 4 MiB receive
  buffer subject to kernel limits. While lists over 2000 records are
  incomplete, the session budgets 2500 reliable acknowledgements per
  second against the open.mp default of 3000. It finishes each datagram
  and banks at most 100 acknowledgements across frames. Setup gets an
  extra millisecond per two announced records. Silence still times out
  at ten seconds. The skin streamer uses dense skin IDs
  independent of wire slots. Mesh, collision and transfer budgets stay fixed.
  DL RPC 180 deletes record zero. Other indices remain stable, and a
  deleted slot counts as resolved while waiting for the complete manifest.
  Transfers for other records continue. The model revision invalidates
  renderer bindings without deleting verified files or changing worlds.
  RPC 48 selects global and current-world objects after a 100 ms debounce.
  Skins apply in all worlds. Keep inactive registered objects in the scene
  and resolve their base again for drawing and collision on world changes.
  Identical RPC 179 records preserve in-flight transfers. Replacements
  retain verified files by type, CRC32 and size. Entries sharing a file
  reuse its verification in the same session. Reads still check the bytes.
  The shared session requests DFF and TXD by CRC32 (181/182) and pumps
  one nonblocking HTTP or HTTPS transfer at a time. By default RPC 183 links must
  match the selected IPv4 address and game port or 7777. The optional
  Public HTTP(S) mode adds public IPv4 addresses on ports 80, 8080 and
  7777 for HTTP and 443, 8443 and 7777 for HTTPS.
  A detached resolver holds no session pointers. The client checks the
  resolved address and connects to those exact bytes. Each 301, 302,
  303, 307 or 308 response repeats URL validation. Relative references
  inherit the last authority. Limit each file to five redirects.
  Never downgrade an HTTPS request. `src/multiplayer/tls.cpp` runs
  Mbed TLS on the connected socket with required peer verification
  against the original URL host. Unix reads the local CA bundle and
  handhelds embed the pinned Mozilla bundle generated by
  `tools/multiplayer/tls_source.py`. Close the TLS context before the
  TCP socket on redirect, cancellation and completion. Run
  `python3 tools/tests/mp_https.py` after `make -j4 multiplayer-test`
  for a disposable loopback TLS server and certificate checks.
  No cookies or game credentials are included. Files are limited
  to 32 MiB each and requests to 128 MiB per session. Size and CRC32
  are checked on download and reuse in `~/.sanopendreas-dl` or the
  handheld data directory's `dl` folder. RPC 184 reports completion and
  RPC 185 releases manual spawn. The cache is untrusted. The shared
  loader in `platform/pc/custom_models.inc` rechecks both files and uses
  a bounded DFF parser before uploading private TXD textures. Custom
  skins share the existing HAnim pool and inherit gait from their base.
  Scene RPCs 44 and 113 and pickup RPC 95 retain negative model IDs.
  A separate pool streams one nearby object model per tick and honours
  time windows. The pool holds 24 models on desktop, 8 on Vita and 4
  on 3DS. File limits for rendering are 16, 4 and 2 MiB respectively.
  Rank distinct models by distance with a retention margin for resident
  objects. Each graphics tick handles one DFF, one TXD upload
  or one geometry reduction. For eligible meshes the renderer selects the
  reduced index list beyond 42 m or six bounding radii, whichever is larger.
  Use the base mesh during streaming. Rejected objects select the SA:MP
  NoModelFile placeholder (18631) when present in the catalog, with the
  base as fallback in packs without it. SetObjectMaterial uses a signed
  16-bit source model for negative DL IDs. Look up its registered TXD
  by model and texture name without requiring a resident source mesh.
  A draw miss queues one private texture for a later streaming tick.
  The independent override cache has the same slot count as the mesh
  pool and clears on world, manifest and session changes. Stock sources
  use the world texture cache. The 3DS renderer borrows its C3D texture
  directly for the primitive. Missing names preserve the mesh texture.
  The independent collision cache reads the CRC-checked DFF and packs its
  embedded COL2–COL4 chunk (up to 512 KiB) without loading a mesh or TXD.
  See [profile budgets](tools/multiplayer/README.md#custom-map-collision).
  Rank distinct models along a one-second vehicle sweep capped at 48 m,
  favouring nearby supports and retaining loaded models by bounding radius.
  Only scene placements participate. A normal pass reads one file. Spawn
  and teleport passes can read four within the same aggregate file limit.
  For RPC 13, prioritise the destination column before resolveGround.
  Wait at most two seconds for nearby records and world streaming.
  Rebuild the scene after slot changes before querying ground. A graphics
  eviction alone leaves the packed collision bound. Missing or invalid COL falls back
  to the base collision. Server slots borrow records outside the world LRU
  and discard near references before eviction. Time windows and virtual
  worlds also control collision. The SDL host checks buildings and online
  objects separately for SCM 06BD, plus vehicle, character and effect
  volumes. Ground queries use the same full-detail records at either LOD.
  `python3 tools/tests/mp_custom_models.py ~/OmpServer` exercises valid
  and malformed files on Linux using a temporary loopback server on
  port 18317 and local GTA data. The valid fixture switches worlds from
  0 to 7 and back, checking visibility, collision and download budget.
  Build the Linux pc_walk_test first.
  Join Game shows Grove Street from above while loading and connecting.
  RPC 128 selects the class skin for the 3D preview. Selection tracks
  RPCs 12/13 and 19 separately from spawn coordinates. RPCs 157/158 set
  the camera and target. RPC 162 restores automatic framing. Without a server
  camera the client frames the idle model from the front. The renderer
  temporarily overrides the camera and hides offline entities and HUD
  elements. Connection lines reflect the
  session phase. Class selection uses the existing left/right and accept
  inputs. Failed joins return to the server editor with the network error.
  Only these boot pages have a renderer. Arbitrary in-game script panels
  still need display and input integration. Closing the menu releases
  its host before gameplay starts. Only a new Story Mode selection requests
  MAIN. Load Game restores a free-roam checkpoint. YOLO applies the weapon
  loadout after spawn.
  The 3DS benchmark bypasses the menu.
- `platform/pc/controller_sdl.h` maps one SDL gamepad to the shared input
  bits. Offline play defaults to lock-on for Vita and 3DS.
  Multiplayer forces free aim for all inputs, including vehicle fire.
  Online melee does not lock and launcher 36 does not home. SDL sets
  `pc_actions.free_aim` per frame based on the triggers and mouse buttons.
  Right mouse aiming takes priority over LT. Free aim projects a ray
  through the centre of the shoulder camera, then checks the line from
  the weapon to the hit point for intervening cover. Assisted aim uses
  the original target cone and projects the reticle onto the shot line.
  When no actor locks, use the centre ray for controller shots too.
  Aim up to 80 degrees on foot or 60 degrees during a drive-by. These
  are local tuning values. Shorten the shoulder boom on steep shots
  and limit the vertical drop of the chase camera to clear the road.
  PC_TEST_POLICE with PC_TEST_AIR_AIM fires at a helicopter collision
  sphere in both modes. Add PC_TEST_PAD for controller aiming.
- Linux, Vita and 3DS share offline firearms in `platform/pc/weapons.cpp`.
  The vehicle loading job prepares one original DFF/TXD and animation pair
  per step. Attach the weapon to bone 24 (34 for the second hand).
  Use the gunflash frame or the forward mesh extent to position a short
  additive flash. The original flash atomic stays hidden.
  `platform/pc/heavy.cpp` keeps 32 cosmetic rounds separate from explosive
  projectiles. Each holds a tracer, impact and optional casing with gravity
  and one bounce at 60 Hz. Shotgun pellets share one ejection. Local and
  NPC fire use the hit ray. Accepted SA:MP BulletSync packets feed the same
  effects through Session::shotEffect without sending damage back.
  The mixer uses GENRL bank 27 for ped, car, wood, dirt, water, metal and
  wall impacts. The primary pellet requests one voice even with particles
  disabled. Camera and gun arm share a weapon-specific 4–16 tick recoil
  curve with a reduced peak when crouching. Sniper shots also request
  a decaying 200 ms camera shake that preserves stronger shakes. The barrel lifts and elbow retracts
  while gaze stays on target. Drive-by clips use the same barrel lift.
  The camera and wrist offsets never feed AimSync or the shot ray.
  Weapon strengths are local tuning values. SCM 0003 uses
  CamShakeNoPos decay and keeps a stronger active shake.
  Remote hit capsules expire on posture changes. Local and remote skins
  rotate the struck HAnim subtree for 230 ms using the reported body part.
  A visual reaction never changes a peer's health. FootSync 207 distinguishes
  combo clips after a lost neutral snapshot. Recheck the stealth target
  until contact and resolve the nearest visible melee target on both sides.
  Disabling particles does not disable hit detection. SCM 058A draws the
  VM flash puffs. 06BC traces to the first obstruction and applies offline
  damage subject to entity proofs. PC_TEST_RULES with PC_TEST_ROUNDS
  exercises both commands, pool capacity and expiry.
  The 3DS staging script includes the firing set, pickup meshes and anim.img.
  Walk updates run the magazine, aim and reload timers at 60 Hz. Shots
  test map geometry, actors and car spheres in distance order. Offline
  NPCs use the same 17-joint HitPose capsules as multiplayer. Nearby
  ray candidates sample animation on demand, sharing one local pose per
  simulation tick across camera, muzzle and shotgun pellet traces.
  CPedDamageResponseCalculator::ComputeWillForceDeath makes NPC head
  hits lethal with free aim, rifle 33/34 or an exposed vehicle occupant.
  Other eligible gun hits to the head have a one-in-eight chance. SCM
  0446 can disable forced death. Bullet immunity still blocks all damage.
  PCMELEE passes an armour flag for ordinary shots to 0851. Critical
  hits deduct the normal armour amount first and pass remaining health
  to 0851 without a second armour deduction. The damage log records
  the weapon ID and player attacker. Up to 16 drops can trigger PCGUN
  (01B2 and 01B9). Each actor owns an SCM inventory. Offline YOLO keeps
  a separate snapshot and parks alternate guns outside occupied slots.
  The parked value encodes total ammo plus one so empty weapons remain
  selectable. SCM grants, selection, ammo writes and removal include
  parked guns. Each gun retains its own magazine across switches.
  Types 22 through 34 and 38 use standard-skill weapon.dat values.
  Offline NPC bullets hitting the player use the 0.33 multiplier from
  CPedDamageResponseCalculator::AccountForPedDamageStats before armour.
  VehicleHost carries fractional damage in hundredths until the next hit
  and clears it on death or script startup. Explicit SCM 0851 amounts,
  vehicle damage and SA:MP damage retain their original units.
  Offline bullet hits on NPCs use the victim model's pedstats.dat defence
  multiplier before rounding to whole points. Hits from the player on
  recruited group members deal 10% damage, capped at 12.5 before rounding.
  AccountForPedArmour also covers unarmed hits. Fall and drowning bypass
  armour. PCMELEE and PCCOUNTR pass that choice to 0851 independently
  of the original cause stored in the damage history.
  NPC fire checks the intended line before aiming, then traces the fired
  round with an approximate angular spread. 02E2 overrides the default
  accuracy of 60 (68 for SWAT, 76 for FBI and 84 for soldiers). A clear
  shot can miss or strike intervening geometry without refunding ammo.
  CWeapon::Reload caps the clip by total ammo. CWeapon::FireInstantHit
  supplies the reference pellet counts (15 for pump and sawn-off, four
  for SPAS-12). Offline NPCs and the player trace the entire blast before
  applying one damage event per ped or vehicle part. Each blast consumes
  one shell. Cadence, reload timing and spread are approximations.
  The sniper sight moves to the firing origin and narrows the projection
  by 3x. The minigun uses GENRL stereo samples 11 and 12 with a short
  release timer.
- Linux, Vita and 3DS share heavy weapons in platform/pc/heavy.cpp.
  Reuse pickup meshes for 35–37 and 39–40. The 60 Hz simulation has 48
  slots for projectiles and short-lived effects. At most 32 are charges.
  Rockets sweep collision segments against the map, ped spheres and
  vehicle bodies. Type 36 acquires a visible car within 55 metres and
  steers towards its centre. Type 37 checks a short cone and line of sight
  for each damage pulse. Fire and explosion proof flags are checked at
  contact before passing armour absorption to 0851.
  Granting 39 also equips slot 12 with a detonator. Planted charges store
  an offset relative to vehicle heading. Weapon 40 and 09D9 trigger the
  player's charges. Explosions enter the SCM 0356 history for 400 ms.
  The PC host renders 020C, 0565 and 0948 with one shared blast radius,
  respecting the silent variant. 06AB hides held models on the player,
  street pedestrians and officers while preserving weapon selection.
  In multiplayer, sync 207 supplies fire and weapon and 203 supplies aim.
  Each peer predicts projectiles locally. RPC 115 reports damage and the
  driver or local shooter reports vehicle health. Divergent collision,
  streaming or lost fire events can produce different results on peers.
- 02D6 and 02E0 read per-character shot flags across all simulation
  steps of a frame. 02D6 checks the shooter's XY position and can draw
  four ground markers through drawAreaCorner. The desktop host draws up
  to 16 corners within 60 m for one script update. 0457 and 068C use
  the melee lock or weapon ray against actors and vehicles. 0568 excludes
  protected actors from targeting. Script object locks (0458) remain pending.
  Armed enemies on foot and pursuing officers from two stars can fire at
  the player from 2.5 to 20 m. They check for cover and bystanders, raise
  their weapons for 36 ticks, consume ammunition and apply damage through
  0851 with armour enabled. NPC cadence and damage are simplified to one
  traced hit per shot. Close combat and arrests still run at short range.
  Linux regression coverage uses PC_TEST_DRIVE with PC_TEST_WEAPONS
  for gameplay and PC_TEST_RULES for script round trips.
- `src/game/scm_player_rules.h` shares ADD_SCORE saturation, integer health
  and armour reads, limit changes, the no-drop wanted check and inventory
  selection between DsHost and VehicleHost. DS player selection, presentation,
  parked weapons and crime reporting stay with their respective hosts.
  The VM rejects malformed operands before calling either host for
  0109, 010B, 010D, 010E, 0110, 01B2 and 01B9.
- `node tools/scm_partial_list.mjs --audit` compares the stock dispatch
  with the Host contract and both sets of overrides. The static reuse
  estimates in TODO_OPCODES.md are independent of manual platform reviews.
  PSP still needs a VM integration. Use `--write` after dispatch changes
  and `--check` to detect stale inventory or handler links.
- `make -j4 scm-verify` runs synthetic bytecode through the shared VM with
  no Host or game assets. `tools/tests/scm_core.cpp` checks values, branch
  targets, timing and local/global storage. The stock ID list must match
  the reviewed ranges in `tools/scm_partial_list.mjs`. After review,
  `make -j4 scm-review-core` promotes only unverified PC entries with
  dedicated handlers and no detected host dependency. DS ratings stay
  independent. Both targets require a native C++17 compiler and Node.
  Timed float commands 0078–0083 use the same 50 Hz step as object movement,
  capped at 100 ms per update. Integer arithmetic wraps at 32 bits.
- `make -j4 scm-verify-host` runs PC_TEST_HOST_PORT against the Linux
  gameplay host with SDL and the local game files. The coverage tool
  checks its trace against `tools/scm_host_review.mjs`. VehicleHost owns
  343 integer and 256 float session stats, cleared on script startup.
  Body and fitness stats use live player fields. Jump counters use the
  stunt state. MissionHud presents non-silent changes. Vehicle queries
  read the IDE class and explicit paint indices. CREATE_CHAR_AS_PASSENGER
  requires a valid vehicle position before allocating an actor.
  PC buffer scripts can use archive indices when data/script/script.img
  exists under the game root. Converted packages can omit the archive.
  The same fixture covers location and area predicates with on-foot
  actors, passengers, vehicles and objects. Seated NPCs read the car
  position immediately. Stopped checks use the DS threshold of 0.2 m/s
  on three velocity components. Player jumps, landings and climbing
  prevent a stopped result. This approximates CTheScripts::IsPedStopped
  and IsVehicleStopped, which use animation state and frame displacement.
- Offline script objects use 16 slots in the shared gameplay host.
  `platform/pc/scm_vehicle.cpp` sends positive model IDs to the placement
  renderer and samples loaded animation clips. Visibility and solidity
  are independent. 0107 lifts the origin by the model's lower bound when
  collision data is resident. 029B preserves the supplied origin.
  PC and 3DS collision grids include static and frozen props through
  `pc_scm::objectSectors`. Moving objects use swept probes in steps of up
  to 20 ms, capped at 100 ms per update. Moving body contacts and damage
  effects remain approximate. Breaking removes both mesh and collision.
  Offline pickups accrue revenue by elapsed game minutes before 094A
  reads the balance. Collection requires leaving and re-entering the pickup.
- `platform/pc/scm_cars.inc` contains VehicleHost methods for the shared
  desktop and handheld runtime. The vehicle loading job reads the IDE,
  handling prices and paint combinations, then scans at most one IPL per
  step from gta.dat for named garages. Missing optional files leave the
  corresponding services unavailable. Garage doors have timed script
  states only. The world meshes and door colliders stay static. The shared
  CGarage quote checks the target, spray permission and cash before a
  repair. 0A15 consumes a successful service notification once.
- CVehicleRecording uses the same `carrec::Bank` and `Track` as the DS.
  The host resolves data/paths/carrec.img below the game root and services
  the bank once per offline update. Playback owns the car transform until
  stopped. Freezing also holds the playback clock. Releasing a pool slot
  drops clip references, generator ownership and garage targets.
  The 32 script generators use resident vehicle models. 09E2 passes the
  script plate through to the parked car on non-ARM9 builds.
- Script drivers use the existing road follower with per-car route seeds,
  lane preferences and distinct arrival radii. Temporary actions use
  `scm::TempDrive` at 60 Hz. Grade checks approximate level transitions.
  The collision-pending flag refers to the near grid around the player.
  08A4 and 098D share normalized travel without component mesh animation.
- The offline vehicle host steps mission trains and aircraft and boat orders
  at 60 Hz in `scm_trains.inc` and `scm_flight.inc`. Script motion pauses
  ordinary traffic simulation. The VM receives the vehicle kind from the
  model so shared winch logic can recognise helicopters and attach loads.
  Aircraft use `PlaneOrder` and track landing gear travel over 90 ticks.
  Direct flight and water courses do not plan around obstacles.
- `script_rails.h` loads one optional track per loading step from
  `data/Paths/tracks.dat` through `tracks4.dat`. The 3DS staging script
  copies the complete `data/Paths` directory. Each train needs resident vehicle models
  and one pool slot per carriage. Two samples per body follow the track.
  DS and the PC host use `game/train_stations.h` for stock main-line stops
  and city unlocks. Derailment releases the consist to ordinary physics.
- `platform/pc/scm_characters.inc` connects character commands to VehicleHost.
  Seat queries use actual occupants. 0811 also reports a pending vehicle
  entry, which 09DE tracks separately. 0362 and 09C9 detach the character
  immediately. 09C9 preserves the seat position and 0362 applies the warp.
  Collision checks use the shared capsule tests and oriented model bounds.
  Collision streaming still follows the player.
- The loading job reads up to 512 entrance records alongside garages.
  The 3DS stager extracts ENEX and GRGE sections in GTA.DAT order into
  `data/script_placements.ipl` for packages without the full IPL list.
  The actor stores a one-based entrance index. 08AD selects the closest
  entrance and destination area. 094B and 094C describe the source.
- Desktop pedestrian handles 2–16 and patrol handles 17–26 have independent
  speech flags. Recycling a handle clears speech and conversation ownership.
  The shared PedEvent priority window tracks damage and nearby threats.
  Look tasks drive a separate head rotation after pose blending.
  The facial talk clip still uses the body animation slot.
- The PC host dispatches resident NPC tasks through `scm_characters.inc`
  and `script_tasks.h`. Each resident owns a movement goal. `ped_tasks.inc`
  uses the shared footprint trail, offset and car approach helpers. Path
  tasks search up to 64 connected nodes per waypoint and fall back to
  direct walking if no closer edge is available. No route heap is needed.
  A leave-and-flee order keeps its destination through the door animation.
  The VM tracks route legs through the driver's active coordinate order.
  Temporary driving actions have an independent timer and clear with the task.
  The host services one requested animation archive per update and exposes
  script pose task IDs to the VM for paired gestures and cancellation.
- `scm_world.inc` handles ambient cleanup, parking requests, responder
  dispatch, fire counts and audio zones. 0994 resolves a permanent mark
  against pedestrian nodes near the player, ignoring temporary closures.
  Only wandering and spawning consult these marks. 06D9 preserves released
  trains while 06DB removes complete consists regardless of ownership.
  The desktop and 3DS collision grids use the same nearest and smashed-only
  comparison in `placement_query.h`. Scripted entry history remains distinct
  from the entrance locks used by radar markers.
- The PC metadata job reads box and sphere zones from `data/maps/audiozon.ipl`.
  The 3DS stager resolves the source file case-insensitively and copies it
  alongside the compact placements. 0917 changes all matching names.
  `src/audio/zone_track.h` shares the ambience track IDs with the DS mixer.
- The shared PC host tracks object blips and resolves entry-linked radar
  positions without moving the underlying target. The VM tracks searchlights.
  Reverse doors use matching IPL names when explicit source areas are absent.
  Mission text uses the GXT table selected by 054C. The HUD reads titles and
  subtitles directly from the VM queues so expiration and clears need no
  second timer. Offline script sprites use a separate cache for the 65
  one-based bindings. The HUD services 038F requests even on frames with
  no draws. Duplicate dictionary and texture pairs share an upload.
  It prioritizes visible requests and uploads at most one texture per
  frame. Rebinding or 0391 releases unused textures on the next HUD pass.
  The 24 TextDraw preview entries remain available for multiplayer.
  The renderer draws centred quads on either side of the fade pass.
  `PC_TEST_SCM_MENU=1` checks title, subtitle and sprite pixels on Linux.
- `platform/pc/scm_audio.inc` connects the VM dialogue channel, four
  mission slots and two event voices to the shared sound manager. SCRIPT
  and available speech archives use a 64-entry cache within the existing
  16 MiB PCM limit. Loading runs in the bank service. Slot references,
  physical channels and active virtual voices prevent eviction. Dialogue
  answers use left and right while the question is visible.
- `MissionStream` loops ambient tracks and plays AA and BEATS once.
  The service reads DSST data while SDL or NDSP consumes buffered PCM.
  Beat offsets use DBET rows and the playback cursor. The optional packs
  are listed in `platform/pc/README.md`. Add `PC_TEST_MISSION_STREAMS=1`
  to the Linux host review for real stream decoding, pause and end checks.
- The PC streaming host reads vehicle subtypes from IDE records. Named
  special characters share the skin cache. Replacing a name retires the
  old cache entry until its last live actor leaves.
- `scm_scene.inc` schedules up to 12 destination meshes and 12 collision
  models using the original or packed placement grid. Directional requests
  also score a point 32 metres ahead. A VM ticket suspends the requesting
  thread until completion, area change or a 120-update timeout. Terminating
  that thread cancels its request. Independent XY collision requests run
  without suspending the script or replacing the local physics window.
- PC scripted entrances resolve matching IPL names across source areas with
  opposite flag 4, following `enex_pack`. The map loading job passes resident
  IPL placements to `enex_parse` for source areas. The offline host checks
  the rotated trigger rectangle, height, hours and runtime flags after VM
  updates. 07FB, 08E7 and 09B4 gate automatic transfers and yellow door
  markers. 08AD still records scripted transfers independently. Walking
  through a door restarts the walker and collision window at the paired
  exit without a fade. A latch prevents repeated entry until the trigger
  is clear. Shared interiors remember the actual exterior branch and direct
  destinations get a temporary exit at the arrival point. 08DC projects
  both map and world markers onto the source door without changing the
  original target. PC_TEST_HOST_PORT exercises both Idlewood shops and
  display filtering across area changes. Group warps check both ends of
  the link. Returning to the exterior brings indoor followers back.
  Mission cleanup restores original flags and releases named skin requests.
- Garage service and SCM 09D4 suspend pursuit for 20 seconds. The HUD flashes
  the suspended stars independently of live police dispatch. A new crime
  restores at least the suspended score subject to the current wanted cap.
- `game_state_bridge.cpp` reads optional `game:/display.cfg` preferences.
  The active GXT path also supplies mission text. SCM language queries use
  the loaded language, including English fallback. Dialogue captions use
  the subtitle preference and answer choices stay visible independently.
- `platform/pc/scm_cutscene.h` reads the VER2 directory in batches of 128
  and parses up to 64 CUT or DAT lines per script update. It allocates the
  four camera tracks individually with TAG_ANIM. Eye, target, horizontal
  FOV and roll use the original timestamps and cubic control points.
  `pc_scm::cameraView` gives active shots priority over gameplay views.
  The player input path advances the VM and audio while blocking movement
  during the shot. A fresh skip press after 200 ms ends the shot.
  Missing data releases the waiting script without setting the skip flag.
  The shared HUD looks up timed caption keys in the loaded GXT table.
  Character staging, IFP animation and synchronized speech remain pending.
- `tools/stage_archive.py` filters original VER2 archives for handhelds.
  Vita and 3DS staging copy only CUT and DAT entries from anim/cuts.img.
  Linux uses the original archive. Run PC_TEST_HOST_PORT with PC_TEST_DRIVE
  and PC_TEST_RULES for the PROLOG1 camera, timing and interruption checks.
- The PC vehicle host tracks script remote control separately from the
  horn input. It uses the active vehicle for driving and the camera, hides
  the driver, and saves the on-foot pose for release. Removing a borrowed
  car from remote control leaves it in the pool. Explicit release deletes
  a temporary car, while explosions retain the wreck for blast processing.
- Offline object targeting uses the weapon ray and the nearest collision
  hit. Only visible targetable props in the current area qualify. Only
  fired player shots record static model indices for 0A3A and 0A3B.
  The mouse setting in display.cfg drives SDL vertical motion and 0A4C.
- The PC host draws 03BC markers as red cylinders using the checkpoint
  renderer and a 2048 ms pulse. The 16 slots belong to their creation
  area. Handles encode the generation above six slot bits. Checkpoints
  occupy slots 0–31 and cylinders 32–47. Removal checks the full handle.
  Stopping the script runtime clears the cylinders.
- Shop metadata comes from the shared VM stock and price tables. The
  Linux host tests cover overrides, GXT labels, clothing metadata and
  the lifetime of named background threads started by 004F and 00D7.
- For 04ED, 04EE and 04EF the host uses the shared animation store.
  The script tick services pending IFP requests. Removing a library
  cancels pending work or detaches referenced clips until their owners
  release them. The Linux host fixture exercises DANCING and bd_clap.
- The shared PC host draws area-matched script fires in `heavy.cpp`.
  In `scm_world.inc`, eligible fires get a 1 in 128 spread chance per
  20 ms of simulated time using a random stream separate from SCM.
  Each horizontal axis samples a value from -1 to 1 with a shared scale
  of 2 to 3 metres. A candidate needs dry ground and a clear path.
  A parent may spawn several children. Each child consumes one generation
  along its own branch. Spread requires six free slots out of 16 before
  allocation. The remaining five are available for direct ignition.
  A newly created child first rolls on the next simulation step. After a
  stall the host processes at most 50 spread steps and ages the full interval.
  On a 1 in 16 merge roll, an eligible ground fire samples one pool slot.
  It can absorb a nearby ordinary ground fire of strength one or less within
  3.5 m in the same area. Script-owned and attached targets are protected.
  Each merge adds one strength level up to three and ensures at least seven
  seconds of burn time. Ordinary children start with 20 to 26 seconds.
  On-foot player contact within 1.2 squared metres creates
  one seven-second burn. 055D protects against ignition, burn damage and
  weapon causes 18 and 37. Damage uses elapsed milliseconds and carries
  fractional points across frames. Armour absorbs damage first. The default
  rates are 25 HP/s for NPCs and 8.25 for the player. NPC damage scales
  with the model's defence weakness from `peds.ide` and `pedstats.dat`.
  0325 and 06F5 use the transformed automobile headlight position plus
  0.15 m in world Z. Other vehicles and missing dummies use the vehicle
  position. Script-owned fire does not damage the engine until released. Released fires cost 60 HP/s
  for their remaining lifetime. Engine damage can still trigger the normal
  fuse. 0980 stops vehicle fires without reviving wrecks. Flame visibility
  does not affect damage. These host rules stay outside multiplayer.
- The PC host feeds 0297, 0298 and 0806 from player damage events.
  CDarkel uses the same 800 signed 16-bit model counts for pedestrian
  deaths and destroyed vehicles. The VM maintains their sum on each hit
  that earns credit. The living-to-dead transition and vehicle wreck
  guard prevent duplicate credit. A reset clears both counts and sum.
  Only the built-in PCDRIVE program receives local damage event threads.
  Other scripts can read the counters without inheriting player credit
  for arbitrary DAMAGE_CHAR instructions.
- The offline PC damage path checks 054A before reporting a bullet hit
  on an occupant. Ramming and run-over events store the vehicle as the
  damage source for 051B. The shared 051A query resolves the current
  occupant from that vehicle. Drive-by shots retain the shooter as source.
- `node tools/scm_partial_list.mjs --priorities` groups remaining PC
  reviews with known limitations by gameplay area. Host fixtures for
  these commands declare their expected dispatch kind explicitly. A PC
  review leaves the dispatch audit and NDS/DSi results unchanged.
- `node tools/scm_partial_list.mjs --adapters` groups unverified PC
  adapter candidates by service. The last two TSV columns identify
  inherited virtuals and all detected host calls. Inspect the active
  branch before treating inherited methods as missing behaviour.
- `make -j4 scm-verify-gameplay` checks the 7.3b review against the
  instrumented VM and the fixtures in `tools/tests/scm_vm_test.cpp`.
  It requires game data in `game/`. Only this test build defines
  SCM_TEST_COVERAGE. Execution alone cannot promote a command. The PC
  gameplay decisions and remaining limitations live in
  `tools/scm_gameplay.mjs`. 08AB requires a resident script slot even
  when the script archive is missing. 0926 counts active instances.
- PC traffic and pedestrians query `scm::PathSwitches` against original graph
  flags when selecting nodes. Vehicle recovery follows road links and requires
  a supported landing point. Script roadblocks use vehicle slots tagged with
  the line, side and generation, releasing ownership on entry. Set pieces
  share the police pool and run through the VM event tick when registered.
- PC pedestrian orders retain the originating opcode until the waypoint
  completes. The VM owns route snapshots and weighted decision tables.
  Ambient crime uses a separate timer from scripted warrants. Foot patrols
  can pursue suspects while the player is not wanted. Linux regression
  coverage uses PC_TEST_DRIVE, PC_TEST_RULES and PC_TEST_SCM_PORT together.
- The PC pedestrian pool reads membership and orders from `scm::Groups`.
  Y calls followers and recruits a visible friendly Grove member within
  10 metres in front of the camera. N orders a wait. Press N again while
  facing a recruit to dismiss them. SDL controllers use D-pad right/left.
  Vita and 3DS use aim plus D-pad up/down. Online play ignores these orders.
  Stat 64 and mission respect determine the recruitment limit. YOLO defaults
  to 1000 respect until a script sets the stat. Formation movement uses
  local collision checks and the existing passenger tasks. 0940 controls
  boarding as on DS. Long-range pathfinding and interior warps are separate.
  Run PC_TEST_GROUPS with PC_TEST_DRIVE and PC_TEST_RULES on Linux.
- Offline SCM model requests (0247–0249) share the VM's 16 owner-tracked
  slots. `platform/pc/script_stream.h` exposes accepted IDs to the pedestrian
  and vehicle caches and the original and packed world renderers. 038B
  yields its caller until the queue drains. Failed requests and the VM's
  180-poll timeout leave 0248 false. 03AF pauses new ambient map mesh
  reads, street population and patrol spawns while script requests and
  collision continue. Online streaming uses the server's entity set.
  06D0 controls police response without clearing wanted stars. Automatic
  ambulance and fire dispatch remain DS-specific. Run PC_TEST_STREAM_PORT
  with PC_TEST_DRIVE and PC_TEST_RULES on Linux.
- The offline HUD in `platform/pc/hud.cpp` reads per-frame text and both
  panels from the shared SCM VM. Script text uses a centred 640x480 canvas
  and full glyph heights. SA:MP TextDraws retain their 640x448 canvas.
  Panels share the DS layout, resolve GXT keys at draw time and read the
  same carcols palette as the vehicle renderer. The top interactive panel
  uses VM pad edges while gameplay receives neutral controls. Use the
  movement keys or arrows and Enter on SDL, the stick or D-pad and Cross
  on Vita, or the Circle Pad or D-pad and A on 3DS. Scripts handle back.
  The offline HUD draws the live mission timer, four counter slots,
  percentage bars and GXT help messages. Full-screen fades cover the
  viewport before script text and panels. Test with PC_TEST_SCM_MENU,
  PC_TEST_DRIVE and PC_TEST_RULES on Linux. Add PC_TEST_800 for 800x600.
  Police release consults the VM restart pool including overrides and
  extra station radii before using the nearest stock station. The Linux
  PC_TEST_STREAM_PORT fixture checks both ordinary and extra points.
  PC_TEST_800 selects the 800x600 framebuffer for the same pixel checks.
- `mp_render_view` in `platform/pc/multiplayer.cpp` samples the active
  SCM camera for the shared GL and 3DS renderers. The host converts normal
  gameplay zoom to horizontal FOV at 4:3. The renderer converts the sampled
  angle back to vertical half-height, preserving vertical framing on wide
  screens. Roll affects the sky, modelview and visibility tests. Camera
  shake and bump use the script clock and affect only the render angles.
  `mp_fixed_view` keeps unperturbed coordinates for queries and networking.
  Online fixed views retain the SA:MP projection. Run PC_TEST_CAMERA with
  PC_TEST_DRIVE and PC_TEST_RULES for the Linux camera regression.
- `platform/pc/scm_vehicle.cpp` connects a desktop `scm::Host` to the same
  `src/game/scm_vm.cpp` interpreter as ARM9. The resident PCDRIVE thread
  starts from a small in-memory SCM buffer. It creates and orients model
  492, then reads model, position, heading, speed, occupancy, health (0227)
  and world velocity (06A2) each tick. 00AA/00AB and 0174/0175 read
  and set position and heading. 02E3 includes lateral speed, while 04BA
  replaces velocity along the forward axis. 0221 holds the service brakes
  without selecting reverse. Impact history retains the vehicle
  and player driver for 051C/051D. Collision proof and visual damage rules
  apply independently of the physical impulse.
  The window title and vehicle tests consume these SCM results.
  Handles 1 through Host::CarSlots address the shared vehicle pool.
  Hoist masks cover every handle, including slots above 16 on Vita and PC. Taking a traffic car stops
  its AI and redirects the SCM queries without changing its handle.
- SCM sequence and task status (0618, 062E) use the same VM on ARM9 and the
  shared desktop/handheld host. Direct task slot zero belongs to the player.
  Host::firstScriptPed maps the remaining slots from handle 100 on DS and 2
  on the desktop host. CLEAR_LOOK_AT (-1) is recorded in sequence order.
  ScriptPose releases task ownership when a held, non-looping clip reaches
  its last frame. Normal clearing (0687) retains the outgoing pose for the
  Avatar transition. Immediate clearing (0792) discards it synchronously.
  On-foot residents use the 0668 point for the weapon ray and arm pitch.
  PC_TEST_HOST_PORT covers a nested walk/shoot/stand sequence and both clears.
- For 070A and 09A0, Object stores the ped node and flags alongside its hand
  slot. Host::composeHeld maps the local offset through the animated bone
  when bit 0x10 is set. Otherwise the bone supplies the origin and the actor
  supplies the axes. The PC host samples the active script or native rig
  independently of rendering. Hosts without a rig use a fixed hand offset.
  The attachment pass resolves 069A children after the held object, and 070B
  samples one last time before releasing the prop to physics.
- PC script animation queries (0611, 0613) follow the actual clip cursor
  regardless of the originating task. Native NPC queries match the live
  clip against animstore by name. During 0812, competing body clips remain
  dormant without spending the dictionary loading timeout. Explicit clears
  release the lock. PC_TEST_HOST_PORT checks the INTRO2 thresholds for
  SMOKE_RYD and EAT_VOMIT_P using the original SHOP and FOOD blocks.
- New Story Mode runs stock 1.0 MAIN from the paged file after PCDRIVE's
  setup tick. INITIAL and INITIL2 run as mission threads. INITIAL's 0814
  calls replace the free-roam jump scan. LOAD_SCENE yields to rendering
  and collision streaming. INTRO starts through 0417. The VM opens
  script.img when available. The VM matches MAIN declarations by name and
  reads only their declared length. Standalone buffers use archive order.
  Four streamed code slots share the 32-thread pool. A release waits for
  the last instance, and a new request cancels that release. Linux tests
  cover startup of 78 scripts plus one metadata entry, pool exhaustion
  and archive replacement. The INTRO and INTRO1 completion tests are described below.
- In this mode the VM borrows the resident PCDRIVE bytecode and a private
  scalar bank from the PC host. Slot -2 is reserved for these events.
  Their IPs and blips never index MAIN's globals or use script.img slots.
  The VM marks the current event for local damage attribution.
  tools/scm_world_data.py generates the negative SCM index to IDE ID
  mapping for 0247/0248/0249. For duplicate IDE names the generator searches
  forward from the previous model hit, then backwards, as in CModelInfo.
  VehicleHost normalizes aliases before the VM assigns per-thread ownership.
  The final owner releases the shared request.
  PC_TEST_MAIN in the Linux walk test checks the menu through INTRO's
  stadium request with real rendering, model streaming and player ticks.
- Offline bike placement through 00A5 and 00AB checks the road surface
  and applies the model ride height before the first mount. A slot mask
  retries parked bikes near the player as collision streams in. Exact
  placement through 088C cancels the retry. A blocked mounting point
  allows a second approach with the same clearance checks on the other side.
- The shared host keeps Story startup covered until the first camera starts
  (with a timeout for missing data). During this wait the script and audio
  advance without simulating falls or landing sounds at the hidden spawn.
  PROLOG1 and PROLOG3 parse the .cut
  model list and load one cast member per tick before playback. prologue.inc
  drives CJ, skinned actors and rigid DFF hierarchies from the same 60 Hz
  timeline as the camera. Untagged vehicle tracks match DFF frames by name.
  The renderer blends adjacent 60 Hz poses at fractional camera times.
  Script vehicles with one carcols livery use both specified colours.
  Vehicle paint uses the original cutscene material RGB and the same
  sky reflections as gameplay (vehicle_light.h). Animated frame transforms
  position the reflections and the glass pass follows opaque passengers.
  The taxi takes its missing textures from the normal taxi and shared TXDs.
  Long IFP sequences interpolate translation using the same key pair as
  rotation even when the byte-sized seek hint wraps. Cast resources are
  released on clear. The mission stream plays the converted cutscene mix
  at its declared sample rate and returns to ambience on stop or skip.
  tools/stage_archive.py trims both IMG archives for the handheld targets.
- In the recorded INTRO drive, 0622 starts a moving seat exit and hands
  the player to the on-foot rollout. The car stays on its recording.
  05D3 drives the player's normal movement solver while manual controls
  are locked. Untimed orders release after four seconds without progress,
  as in the DS host. During beat track 184 the shared PC host compares
  elapsed PCM samples with script time and bounds drift correction to 25%
  per tick. A missing stream leaves the simulation clock alone.
- 0871/0872 branch to the supplied end label on an unmatched switch without
  a default. MAIN uses this to bypass the arcade missions after INTRO,
  allowing the CJ contact to appear on the radar. The shared renderer draws
  a cone over the BMX and a red cylinder at the house. PC_TEST_INTRO_RIDE
  and PC_TEST_INTRO_BMX exercise the full and skipped ride paths, pedalling
  hints and the house marker. The test moves the player to Ganton for INTROST.
- The original INTRO1 mission controls Johnson House (INTRO1A, area 3,
  stream 703) and the cemetery (INTRO1B, exterior, stream 704). Both use
  the same staged cast loader as the prologue. 05D1 can direct the player
  as driver while controls are locked. The traffic solver owns steering
  until the order ends or control returns. 0248 checks the equipment pool
  for weapon meshes, including models 346 and 352 after the cemetery.
  PC_TEST_BIG_SMOKE checks the transition through the next BMX prompt.
  PC_TEST_ESCAPE follows the mission cyclists in an accelerated test.
  Together with PC_TEST_DRIVE, PC_TEST_MAIN, PC_TEST_INTRO_BMX and
  PC_TEST_BIG_SMOKE, it checks the $350 handoff, the INTRO_1 pass,
  three mission respect points and one progress point. The test moves the
  rider beside the leader, protects the player during that leg and shortens
  speech playback. PC_TEST_INTRO_RIDE plays the ride instead of skipping it.
- REGISTER_MISSION_PASSED (0318) stores the last eight-byte GXT key and
  increments stat 147, also used by the PC checkpoint service. Respect
  and progress are separate commands. MISSION_HAS_FINISHED (00D8)
  lets the current result title and respect notification finish while
  clearing mission timers and prompts. Direct PC mission spawns take
  ownership flags on their live car and actor slots. Cleanup releases
  owned cars and deletes owned actors. DONT_REMOVE_CHAR (01C5) removes
  an actor from cleanup. Slot replacement resets ownership. The mission
  thread flag is scoped to VM execution so a concurrent ambient script
  does not acquire mission ownership just because a mission is active.
- The road host ranks open nodes by 3D distance for 02C1, 03D3, 04D3
  and 06F8 and derives headings from connected roads. Script cyclists
  mount from either side and use bike wheel contact for road height.
  Nonlethal hits keep seated mission actors on their current driving task.
  Script cyclists detect stalls from displacement even with residual
  wheel speed and can walk their bikes out of an existing overlap.
  Each step requires ground, must move away from all remaining contacts
  and cannot create a new vehicle contact.
- Pedal cycles skip the ignition event. PC_SEATED selects BMX_still,
  BMX_Ride or BMX_pedal from bmx.ifp according to motion and pedal input.
  The crank follows the player's 0613 animation phase and the pedal frames
  compensate for crank pitch. Rider impacts below 5 m/s are ignored on
  bicycles. A moving vehicle can still dislodge a stationary cyclist.
  PC_TEST_RULES with PC_TEST_BIKE covers the impact threshold, wheelies,
  stoppies and script protection. PC_TEST_INTRO_BMX checks pedal playback.
- `build/harness export-web` generates `web/profiles.json` from the same
  profiles for the browser target selector. The installer retains its DS/DSi
  conversion + SD ZIP path and adds original-only PC ZIP64 exports
  (paths normalised to lowercase). ZIP export is a web workflow; these PC
  archives have no executable. Those require a streaming file-save browser;
  the original files stay local.
  CLI conversion, profile dispatch, TOML manifest export, emulation setup and
  release ROM verification now run in C; browser I/O/ZIP intentionally uses JS.
  Legacy Node tools remain for optional diagnostics and browser parity tests,
  not production builds.

## 2. Source layout (`src/`, `engine/`, `platform/nds/`, `platform/pc/`)

`Makefile.blocksds` auto-discovers C++ sources under `src/` and
`platform/nds/`. Hardware-specific entry point, filesystem, GX render,
DS-native asset readers, sub-screen HUD, audio I/O and memory allocator
live in `platform/nds/`. The remaining `src/game/` code is not all generic
yet: world streaming, entity draw and other systems still combine game
rules with GX or converted DS formats and need extraction before reuse on
PC. `engine/types.h` isolates common integer types; `src/platform/input.h`
defines logical buttons shared by game code and backends. `src/game/pad.cpp`
and `src/game/pedmove_core.cpp` are compiled on PC and NDS: both targets use
the same input mapping and stick-to-heading/turn/blend calculations. PSP also uses pedmove_core. PC and PSP share gait speeds, blend times and
steering. DS keeps root motion and stamina. CPed::PlayFootSteps contact marks
use IFP ticks on PC and normalized phases on PSP and DS, with a 0.2 s crouch
offset. CTaskSimpleJump selects the launch foot by stride phase. The launch
clip precedes flight with a vertical impulse of 8.5 / 70 game units at 50 Hz.
PC and DS check collisions during flight. PSP samples the arc above terrain.
The world update loops remain separate. `game/trig.h` and
`game/fx.h` delegate inline operations to `platform/{nds,pc}/backend/math.h`,
keeping hardware-accelerated math calls outside `src/`. `engine/clock.h` is
linked into the DS game and PC explorer. Natural midnight follows
CClock::Update and rolls over when the incremented day reaches the month
length. Scripted day advancement follows CClock::OffsetClockByADay and
includes the final day. `engine/original_world.c` uses the
shared portable C parsers to read original PC game files without an
asset-conversion step.
The fixed-point animation sampler and LRU cache in `src/game/anim.*` and
`animstore.*` now use neutral skeletons and opaque clips. DANM directory
decoding lives in `platform/nds/assets/anim_source.cpp`, and inlined DS
track accessors retain zero-copy playback. PC links the same evaluator/cache
with a reader for original ANP3/ANPK IFP files and `anim/anim.img` entries;
it builds track descriptors in memory, not converted assets on disk. The
Linux player uses that sampler for idle, walking, running, sprinting and jumping.
The full shared player/world frame loop remains pending.
`src/platform/files.h` resolves logical `game:/` reads per backend; shared
GXT loading and `info.zon` zone queries now run on both targets. The PC
explorer uses those same data readers for its current-zone window title,
while NDS retains the registered NitroFS/SD device.
`src/game/peddata.*` and `vehicledata.*` now declare logical population,
road-graph and handling records and keep their selection/query rules shared.
The DPED/DVEH file readers and table caching live in
`platform/nds/game/{peddata,vehicledata}_source.cpp`; their fixed-size
records are checked against DS wire layouts. Water level/intersection math
remains in `src/game/waterlevel.cpp` while GX water drawing is in
`platform/nds/render/water.cpp`. `src/game/pedanim.cpp` uses the neutral
animation skeleton and is linked by both targets. The Linux avatar renderer
uses the neutral animation sampler directly.
`src/game/skidmarks.cpp` keeps registration, trail geometry and fading state;
`platform/nds/render/skidmarks.cpp` owns GX drawing and the debug option.
The shared state reads elapsed milliseconds through `src/platform/uptime.h`.
PC supplies a monotonic millisecond/frame-clock adapter; NDS uses vblank ticks.
PC window loops submit logical button state to `platform/pc/platform/input.cpp`;
the existing explorer uses this same `input::State` as shared `pad.cpp`.
`src/game/entryexits.cpp` now owns the transition state machine and marker/fade
decisions, with DENX loading in `platform/nds/game/entry_source.cpp`, GX marker
and sub-screen fade in `platform/nds/render/entryexits.cpp`. PC still needs
an entry/exit data reader and interior streaming support.
Collision BVH traversal, near-instance streaming, ground/cast/sphere queries
and statistics now live in `src/game/collision.cpp`, using compact logical
records (`collision_types.h`), compile-time math/perf backends, and a
`collision_source` reader. DWLD offsets and wire layout checks live in
`platform/nds/game/collision_source.cpp`; all GX registers for collision
debug drawing are in `platform/nds/render/collision_debug.cpp`.

Linux startup advances archive, clothing and spawn jobs between SDL event
polls. `platform/pc/collision_source.cpp` reads COL archives from gta3.img
and gta_int.img using the portable worldcol parser. Model records stay in
host RAM. The exterior grid uses 128 m cells and supplies nearby placements
as `world::SectorView` records to the shared collision cache. Script objects,
vehicle damage, destructible props and interior collisions are pending.
`col::shutdown` releases the shared cache before the PC discards its index.

`platform/pc/actor.cpp` reads five player.img clothing parts, composes the
torso texture, reconstructs HAnim bone parents and bind matrices, and skins
vertices on the CPU using the fixed-point animation evaluator. The Linux
on-foot loop in `platform/pc/walk.cpp` steps at 60 Hz and uses shared collision
rays and ped spheres for walking, jumping and the chase camera. A wall that
forces the camera into the body hides the local mesh until the camera clears.
F2 suspends movement while the explorer camera is active. Failed startup
jobs report the failing stage and leave the explorer usable.

DWLD raw offsets are now exposed only by `platform/nds/game/world_file.h`,
not the shared world contract; world loading/rendering still need separation.

| Path | What |
|---|---|
| `platform/nds/main.cpp` | DS AppState machine (TITLE/MENU/LOADING/INGAME), per-frame order (see 3.) |
| `platform/nds/platform/video.*` | screen/VRAM setup, projection constants (`FOV_Y`, `NEAR_PLANE`, `FAR_PLANE`, `TAN_HALF_FOV_*`), per-frame render environment (fog, clear colour, manual translucent sort) applied in vblank, `depth15()` z-buffer helpers, DEBUG `requestCapture()` screenshots |
| `src/platform/input.h`, `platform/nds/platform/input.cpp` | shared logical buttons and DS key/touch polling/edges (`consumeEdges`) |
| `platform/pc/platform/input.cpp` | PC logical button/edge adapter fed by the window loop |
| `src/platform/save.h`, `platform/nds/platform/save.cpp` | neutral mission progress contract and DS-only SD paths. `src/platform/save_codec.h` handles the shared binary records |
| `src/platform/scripts.h`, `platform/nds/platform/scripts.cpp` | prologue availability query; SCM binary validation outside shared missions |
| `src/platform/files.h`, `platform/{nds,pc}/platform/files.cpp` | logical game resource open; DS device or PC original directory |
| `platform/nds/platform/fs.*` | Native `device_io_t` registered as `game:`; forwards reads to NitroFS or SD/DLDI, debug `fsok` marker |
| `platform/nds/platform/timing.*` | timers 0+1, `vblanks()`, `ticks()`, `usSince()`, per-section CPU (`SEC_3D/SIM/HUD`) |
| `src/mem/`, `platform/nds/mem/` | shared allocator interface/TLSF and DS memory regions/allocator |
| `platform/nds/assets/ds_formats.h` | every DS binary layout (mirrors the portable C writers, static_asserts) |
| `platform/nds/assets/pack.*` | DSPK reader (sorted FNV-1a TOC) |
| `platform/nds/assets/texture.*` | DTEX -> VRAM, `tex::Group` (FRONTEND / GAME / WORLD) for bulk unloads |
| `platform/nds/assets/txdfile.*` | loose DTXD read per entry into scratch (never whole) |
| `platform/nds/assets/model.*` | DMDL parsed view (`mdl::Model`, geometries, skin) |
| `platform/nds/assets/anim_source.cpp` | DANM directory and clip reader for shared animation cache |
| `platform/nds/game/peddata_source.cpp`, `platform/nds/game/vehicledata_source.cpp` | DS DPED/DVEH binary readers, streaming tables and cache |
| `platform/nds/game/entry_source.cpp`, `platform/nds/render/entryexits.cpp` | DENX deserialization and GX entry marker/fade |
| `platform/nds/game/collision_source.cpp`, `platform/nds/render/collision_debug.cpp` | DWLD COL wire reader and GX debug visualization; simulation is shared |
| `platform/nds/game/intro.*` | DS-only DVID playback with DMA audio, GX textures and vblank waits |
| `platform/nds/render/water.cpp` | water GX draw; level queries remain in shared game code |
| `platform/nds/render/skidmarks.cpp` | GX trail drawing; registration/fading remain in shared game code |
| `platform/nds/render/renderer.*` | top-screen frame: chase camera, sky, CJ, streamed map (`world::draw`), placeholder ground/boxes (only without world.dwld or REND toggle), weather FX |
| `platform/nds/render/sky.*` | sky polys, sun/moon/stars/clouds/rainbow/flares, fog setup, rain/sand streaks |
| `platform/nds/render/gxlist.*` | packed GX display list builder + DMA `callList` |
| `platform/nds/render/sprite2d.*` | 2D quads on the 3D engine (frontend, loading screen), virtual 640x480 |
| `platform/nds/render/overlay.*` | debug geometry on top of everything with a 1-px dark outline (skeleton, collision), section 6c |
| `game/player.*` | player state snapshot + CClock + controls glue, chase camera, weapon cycling, jump/fight/crouch/combat-roll/swim/underwater-dive/wall-climb/parachute/moving-vehicle-bailout, auto-lock-on + sniper zoom, `CWanted` + `BUSTED`/`WASTED` nearest hospital & police station respawns (`CRestart`) |
| `game/weaponmodel.*` | streamed 3D equipped weapon model (`gta3.dspk`) attached to CJ's `BONE_R_HAND`, visible 3D bullet tracer ribbons, muzzle flashes, physical projectiles (grenade/molotov/RPG rocket + explosions & fire pools), spray/flame cones, lock-on 3D diamond reticle and 3D parachute canopy |
| `game/pedmove.*` | locomotion (PlayerControlZelda, SetRealMoveAnim-style blends), reusable for AI |
| `game/pedmove_core.*` | shared gait, heading, crouch, jump, landing and foot contacts for PC, PSP and DS |
| `game/pad.*` | CPad-lite (PC keyboard mode mapping) |
| `game/cj.*` | CJ assembly (CClothesBuilder), GX skinning, anim slots, ped light tint |
| `game/anim.*`, `game/animstore.*` | skeleton sampling/blending; target-provided clip streaming and shared LRU |
| `game/timecycle.*` | CTimeCycle/CColourSet port (timecyc.dat) |
| `game/weather.*` | CWeather port |
| `game/streaming.*` | open packs (`g_models` gta3, `g_player`, `g_anim`) |
| `game/world.*` | streamed map: DWLD sector window, map model/texture streaming, GX list compile, culling + draw (section 6b) |
| `game/entryexits.*` | IPL entry/exit table (DENX v3), marker, session-only unlock bit and area transitions with fade/preload |
| `game/missions.*` | Limited translation of stock SCM mission IDs 2 (`INTRO`) and 11 (`INTRO1`), objective radar blip, authored house gate, versioned SD progress |
| `game/scm_vm.*`, `game/scm_host.*`, `game/scm_opcodes_table.inc` | Partial GTA SA SCM bytecode VM (6-chunk `main.scm` + `VER2` `script.img` streamed scripts, 44 KB lazy globals, 16/32 KB LRU page cache, 32 threads, all 20 SA param/array/string types, 230+ core opcodes + 5.2 KB ROM parameter table for opcode IDs `0x0000..0x0A4E`) and DS runtime host bridge (peds, vehicles, objects, collectible pickups, red 3D mission spheres, entry-exits, stats, cutscenes, blips, GXT/Mission Passed) |
| `game/cutscene.*` | In-game cinematic timeline: bounded camera shots, fades, captions, skipping and simulation/audio pause; callable from missions |
| `game/vehicledata.*`, `game/vehiclemodel.*`, `game/vehicle.*`, `game/vehphys.cpp`, `game/vehicleint.h`, `game/fx.*` | vehicles (section 6d): logical handling/selection, still-DS-specific model streaming + lit GX lists, shared-intent fixed-point physics, damage / fire / explosion / debris / lights |
| `game/peddata.*`, `game/pedmodel.*`, `game/pedanim.*`, `game/peds.*` | random peds (section 6e): logical zone/path lookup and anim slots, still-DS-specific model streaming, CPopulation / CPopCycle / ped tasks / interactions |
| `game/waterlevel.*`, `game/skidmarks.*` | CWaterLevel (water.dat polygons, level query, flat surfaces), CSkidmarks |
| `game/collision.*` | map collision: per-model COL records streamed from world.dwld, near list, segment cast / ground probe / sphere push, debug overlay (section 6c) |
| `game/loadscreen.*` | CLoadingScreen + resumable init jobs |
| `game/zones.*` | info.zon -> zone GXT names |
| `game/sfx.*`, `game/intro.*` | frontend audio entity (menu beeps, whoosh, loading tune) on `src/audio`; DVID movie player |
| `audio/` | audio engine (section 8b): hardware channels, bank/sound cache, sound manager, stream channel, ped / weapon / weather / vehicle entities, ambience tracks, audio zones |
| `game/menu/` | CMenuManager port (PC screens table minus Quit in title/pause) |
| `game/text/` | CText (GXT), CFont |
| `platform/nds/game/hud/` | CHud/CRadar ports on a CPU framebuffer (`subfb`), `hudtex`, `hudfont` |
| `game/debugopts.*` | `dbg::opts` runtime switches edited from the debug UI |
| `platform/nds/hud/hud.*` | bottom-screen owner: GAME (chud) vs DEBUG (console), log ring, DEBUG hudok marker |
| `platform/nds/hud/debugui.*` | touch tabs LOG / PERF / MEM / GAME / REND / SKY / CHTS |
| `platform/pc/` | original-format world reader, Linux SDL2/GL and Windows Win32/GL frontends, Linux on-foot loop, animated player and free camera |

Other dirs: `tools/` (C/WASM asset pipeline, C target launcher, `hosthud/` host HUD harness, `dldi/`, `dsshot.mjs` optional DEBUG screenshot -> PNG), `profiles/` (build/asset modes), `platform/` (native backends), `game/` (gitignored PC
files), `nitrofs/` (gitignored output), `build/` (ROMs, SD directory, `tmp/` per-variant objects,
isolated emulator profiles, `assets_cache/`, reports, previews).

## 3. DS frame loop (`platform/nds/main.cpp`)

```
timing::frameStart; input::poll
state transitions (title -> menu -> loading -> ingame), SELECT = toggle bottom screen, START = pause menu
video::beginFrame()                 // resets render env: no fog, default clear, auto sort
  menu | loadscreen::draw | renderer::draw (+ cutscene overlay)      -> SEC_3D
INGAME && !menu: cutscene::update; col::update; player::update (60 Hz steps: on foot / car task, veh::step);
                 weather::update; timecycle::update; world::update; veh::update      -> SEC_SIM
                 (while a cutscene plays, only timeline, streaming, weather and timecycle advance)
hud::draw()  (CPU framebuffer in RAM / debug console)                  -> SEC_HUD
timing::frameEnd
video::endFrame()   // glFlush(manual sort?) ; swiWaitForVBlank ; apply fog/clear registers
world::vblank()     // staged map textures -> VRAM while the 3D engine is idle (any state)
vehmdl::vblank()    // staged vehicle textures (asks world::evictTexture when VRAM is full)
hud::present()      // DMA bottom framebuffer to VRAM C inside vblank
```
Frameskip gates only the top-screen drawing and presentation path. A repeat
keeps the previous polygon list, fog, clear colour and texture contents by
omitting beginFrame, drawing, glFlush and 3D texture uploads. The loop still
waits for VBlank and presents the bottom HUD. Input, simulation, streaming,
SCM and audio run on every iteration. The FPS counter counts new submissions.
Menus, loading, cutscenes, door transitions, mission warps, trip transitions,
script fades and captures reset the cadence and force a fresh frame.
SCM 0434 starts the bottom-screen credits using 561 local GXT keys. Only visible
rows are looked up. 0435 stops the scroll and 0436 tests completion. Timing and
typography are DS-specific. Script props flagged by 0418 draw after all other
map tiers, subject to depth testing and the polygon budget. 0654 darkens light
0 for one prop and restores the world colour immediately after submission.
09B8 shares the eight smoke slots for up to three moving sprites and a ground
mark per request. It ignores the source actor and respects the particle setting.
0971 needs no state because DS water has no simulated waves.

SCM 045C unwinds the mission's outermost GOSUB to run its scripted cleanup.
Flat missions use the 00D8 cleanup path directly. 0414 waives the next hospital
fee without changing arrest or inventory penalties. 088E shares the midnight
calendar rollover with the normal clock and advances elapsed game minutes by
1440 while preserving the time of day. The DS host keeps integer stats through
342 for race records and story flags. 042E and 0582 retain the lowest positive
result, including float time slots 48 and 49. 0998 updates mission respect
(stat 224). 0595 records the last odd-job thread name and increments stat 147.
These values are session state. 0424 derives units from the frontend language,
with feet for American English and metres for Spanish.

SCM 0835 reads the in-game calendar day and month. 09A9 shares the
uppercase CRC32 implementation with GXT, including the uncomplemented
result. 00C3 and 00C4 enable and disable per-thread opcode logging,
limited to one entry per active thread per VM tick. 0445 records vehicle
actions from the DS cheat panel until the threads are reset.

SCM 0A4A uses the raw touch displacement between two consecutive polls
during gameplay. 0A4C reads the vertical inversion setting used for touch
camera control. 015B drives edge-triggered Slot-2 rumble on pad zero and
varies pulse density on binary hardware. No accessory means no output.
057E substitutes a grey stadium disc for the streamed map while retaining
the player arrow and script blips. The pause map remains independent.

SCM math uses the VM's 15-bit RNG for 0098 and the game clock for 00C1.
04B0 through 04B7 compare signed integers in bytecode order. 05A4 returns
the smaller angle between vectors. 0604 and 0656 wrap degrees to [0, 360).
05A5 treats rectangle positions as centres and sizes as full extents.
05B0 tests finite segments and writes -1000000 to both outputs on a miss.
07C7 places the mission train and its coaches at the nearest point on a 3D rail segment
using the same carriage spacing as station skips.

SCM `03D8` queues the save slot screen for the next gameplay frame outside
cutscenes and doorway transitions. Opening it skips menu input for that frame.
After HUD presentation the VM clears the request for `03D9`. Saving and cancelling
both resume scripts through the usual pause menu flow. Script widescreen gates
START via `0A48`, independently of the frontend preference queried by `0A2B`.
The DS pad maps D-pad directions to signed left-stick values and digital buttons.
Holding the HUD clock displays respect, stamina, muscle and fat when `0960`
permits it. The DS host has no separate debug camera, so `05A0` is false and
`0454` and `0463` use the active script or gameplay camera.

Rendering happens before the simulation step, so draw uses last frame's sim/timecycle state.
Simulation is fixed-step 60 Hz (one `updateMove` per elapsed vblank, max 4).

## 4. Render engine (top screen)

### Coordinates and ranges
- SA world: x east, y north, z up, metres. GL: x east, y up, z south -> `GL = (x, z, -y)`.
- DS matrices are s20.12 and `v16` vertices are 4.12 (+-8). Never emit absolute SA coords:
  everything is drawn in **player-local** space (origin = player x,y at ground z). Larger things
  use a scale matrix (ground cells: `glScalef(8)`, weather FX: `glScalef(4)`).
- Chase camera (`renderer::draw`): yaw 0 looks north, eye south of CJ on a sphere of
  `player::camDist()` (= `dbg::opts.camDist` shortened by the camera collision) around
  `viewZ() + CAM_LOOK_H`; pitch > 0 looks down. View = `Rx(pitch) Ry(-yaw) T(-eye)`.
  The GL origin is (player x, y, `player::viewZ()`): CJ's feet z, smoothed.
  Camera basis in GL world space: right `(cos y,0,-sin y)`, up `(-sin p sin y, cos p, -sin p cos y)`,
  forward `(-cos p sin y, -sin p, -cos p cos y)` (see `sky::draw`).
- Projection: `gluPerspective(60, 4:3, 0.1, 200)` (`video::` constants; `sprite2d::endFrame`
  restores it). Z-buffering (not W): depth15 = z/w * 0x4000 + 0x3FFF, very non-linear.

### Draw order in `renderer::draw`
1. `sky::draw(view)` - latches fog/clear/manual sort, draws sky polys + sprites with
   constant-depth projections (see 5.), restores the projection.
2. world light (`timecycle::worldLight`, darkened by `WetRoads`) for map/placeholder geometry,
   ped light (`timecycle::pedLight`) -> `cj::setLight`.
3. view matrix, `cj::draw` (first, so the polygon budget never drops CJ; skeleton overlay inside;
   `cj::drawBasis` with the car matrix while CJ is attached to a car), `veh::draw` (own light0),
   `col::drawDebug` (REND collision overlay, before the map so the map budget yields to it),
   light0 = world light, `world::draw` (section 6b), placeholder ground grid + boxes only if there
   is no world, then `sky::drawWeatherFx`.
   The pedestrian reservation and draw passes share one sorted list of visible
   pedestrians and up to two driver indices on the renderer stack. The map
   draw between those passes does not update the population.
   Clouds share a tint and use one reciprocal distance for size and direction.
   Vehicle light and smoke sprites reuse one set of billboard corners per view.

### GX display lists (CJ)
- Each CJ part is compiled once (`cj.cpp buildPart`) into a packed list: POLY_ATTR, COLOR,
  BEGIN, then per vertex MTX_RESTORE (when the bone slot changes), TEXCOORD and a full or short vertex.
- `render/strips.h` builds triangle strips for opaque CJ materials during
  loading. Temporary directed edge lists use the original indices to preserve
  UV and bone seams. Strip parity determines which edge to follow. Isolated
  triangles, translucent materials and allocation failures use triangle lists.
  `tools/tests/gx_strips_test.cpp` checks winding and face multiplicity.
- Matrix stack slots: bones from slot 30 down (max 16 per part), entity matrix in slot 14,
  `glPushMatrix` uses the bottom. Per frame the CPU only computes `entity*world*invBone` per bone
  and stores it; the list is DMA'd (`gx::callList`, FIFO DMA, waits for other DMA channels).
- `gx::ListBuilder::words()` gives the index of the last parameter -> lists can be patched in place
  (CJ material colours for lighting: `colorAt[]`, then `DC_FlushRange` of the word).
- Skinning = one dominant bone per vertex. After the pose blend, `shoulderBoneRotation` is applied.
  Normalized matrix components and half-angle identities recover the shoulder
  twist without a round trip through Euler angles.
- CJ (and the map) are CCW-front like RW (checked on the dffs): `POLY_CULL_BACK`, which halved CJ
  from ~1200 to ~450 drawn polys. Sky/sprites stay `CULL_NONE`.
- Vehicles: slot 11 = view, slot 10 = car body (section 6d).
- Matrix slot 13 holds the view while the map draws (`MATRIX_RESTORE` + `MATRIX_MULT4x3` per
  instance), slot 12 while the collision overlay draws; CJ uses 14..30.
- Lists that write `TEXIMAGE_PARAM`/`PLTT_BASE` themselves (map) must leave both registers at 0 and
  call `glBindTexture(0, 0)` afterwards: libnds caches the bound texture and skips redundant binds.

### Translucency / hardware rules worth remembering
- Polygons with alpha 1..30 or an A3I5/A5I3 texture are translucent: drawn after opaque, do not
  write depth (POLY_ATTR bit 11 off), and a translucent pixel is NOT drawn over a translucent pixel
  with the same polygon ID -> give overlapping sprites different `POLY_ID`s.
- The world pass requests alpha blending every frame through `video::setBlend`.
  This keeps translucent map shadows stable across searchlight creation and deletion.
- Default translucent order is hardware Y-sort; `video::setManualSort(true)` (renderer does it)
  makes it submission order.
- DISP3DCNT (fog enable), fog table/colour/offset and clear colour are read while the engine
  renders the previous flush -> never toggle them mid-frame; use `video::setFog/setClearColor`
  (written right after the vblank in `endFrame`).
- Fog needs `POLY_FOG` per polygon (ground, boxes, CJ lists have it; sky/sprites do not).
- No additive blending on DS. PC additive sprites are converted by the pipeline
  (`texture.additive`: alpha = max(r,g,b), colour normalised) and drawn with polygon alpha =
  max channel and normalised vertex colour (`sky.cpp additive()`), ~ dst + c over dark skies.
- A triangle with a repeated vertex renders as a 1-px line (skeleton overlay, rain, streaks);
  polygon alpha 0 = wireframe (collision overlay: one polygon per outlined triangle/quad).
- Palettes: `tex::load` pads every palette to 8 colours (4 for PAL4) = the 16 B / 8 B palette
  alignment. libnds 2.0 `vramBlock_examineSpecial` underflows on a free gap smaller than the
  alignment padding and returns an address on top of a live palette (streamed map textures then
  overwrite each other's colours). A texture whose palette can't be allocated fails to load.
  On ARM9, `platform/nds/backend/palette.S` sets bit 15 on sixteen aligned
  RGB555 colours per iteration with LDMIA, eight ORRs against 0x80008000
  and STMIA. A final group of eight uses four word operations.
  Halfword-only alignment and tails use scalar code. Padding stays transparent.
- Budget: 2048 polys / 6144 verts per frame. Grove Street spawn: sky ~100 + CJ ~450, map up to
  `dbg::opts.worldPolys` (1800 total), weather FX after it.

## 5. Time cycle, weather and sky

The shared CWeather and CTimeCycle code reads the clock, sky overrides and
weather effects through `src/platform/environment.h`. The NDS adapter uses
the player, ENEX, SCM presentation state, debug options and thunder audio.
The PC bridge uses the explorer clock and original timecyc.dat. PC audio and
scripted colour overrides remain pending. The ARM9 colour blend keeps its
assembly routine. Linux uses the portable path. Head rotation also uses
the selected math backend for fixed-point trigonometry and multiplication.

The PC explorer resolves file-local LOD references in both text and streamed
IPLs. It caches IDE pointers at startup, selects nearby meshes before distant
ones, and retains a loaded parent while linked children are pending. Each
frame allows 16 new mesh reads. The 350 m search radius and 512 mesh and
2,048 texture slots are PC limits. Actual bytes depend on the original files.
The desktop renderer bins placements in a 64 by 64 grid of 128 m cells
using the same parent anchor as the exact distance test. When the camera's
cell window changes, a temporary bit per placement restores IPL order for
the nearby list. All three streaming passes and drawing reuse that list.
Exact distance, area, time, server removals and LOD coverage are evaluated
each frame, even when the cell window stays fixed.
The PC renderer applies the time cycle to sky, fog and material lighting
and checks timed IDE visibility. See [LINUX-TODO.md](LINUX-TODO.md).

- **Clock** (`player.cpp`, CClock): 60 vblanks = 1 game minute at `dbg::opts.clockRate` 1
  (0 = frozen, 10, 60). `player::clockSeconds()` (0..59), `minutesToday()` (fractional),
  `setClock(h, m)`. New game 12:00, day 1/1.
- **CWeather** (`game/weather.*`): state in `weather::g`. Region from position every 16 clock ticks
  (LA/SF/LV/DESERT/DEFAULT, `findRegion` = original boxes); 64-entry lists per region (bytes,
  verbatim from `Data/Weather.def.h`). `interpolation = (sec/60 + min)/60`; when it wraps (new
  hour) old = new and new = forced type or the next list entry. Derived each frame: rain,
  sandstorm (step_to with time-varying intensity), cloudCoverage, foggyness(SF), extraSunnyness,
  rainbow, sunGlare, heatHaze, wetRoads, wind/windClipped/windDir (gust tables), lightning
  bursts (rainy old+new), traffic light brightness, rain particle strength.
  Traffic light brightness takes the maximum of the time ramp, road wetness,
  fog and rain. Rendering the illuminated lamps is backend-specific.
  API: `forceWeather` (next hour), `forceWeatherNow`, `releaseWeather`, `debugFlash`.
- PC-family and DS share the time and weather checks from
  `CVehicle::GetVehicleLightsStatus` in `game/vehicle_environment.h`.
  A stable 15-bit value per pool slot staggers the 20:00 and 06:00
  transitions and the wet-road and fog thresholds. Automatic headlights
  stay on from 21:00 through 05:59 with a running engine. Scripted light
  controls and blackout take precedence. Driver gang and tunnel exceptions
  remain outside this approximation.
- Player wheel contact uses the surface's signed wet-grip percentage
  times WetRoads. Tarmac retains 75% of its dry adhesion in full rain.
  The steering limiter still uses dry tarmac. In the DS wheel-pair path,
  NPC wheels skip the wet and off-road multipliers. Both backends share
  the 1.15 and 1.40 off-road factors for groups above ROAD.
- **CTimeCycle** (`game/timecycle.*`): `timecyc.dat` = 23 weathers x 8 samples
  (0,5,6,7,12,19,20,22 h), 52 columns, parsed by a loading job (one weather per slice, PERM
  ~10 KB, parsed once per boot; short lines keep the previous values like the original).
  `Colours` is a flat byte struct + s16 farClip/fogStart so blends are an 8-bit integer loop:
  time blend per weather -> LA smog fades into the clear type with camera altitude -> weather
  blend. Also `vectorToSun()` (one turn per day), below-horizon grey, `dayNightBalance()`,
  `pedLight()` (GetLightingFromCol: avg ambient + street surface light day 15/night 5, times
  amb_obj + 0.75*illumination), `worldLight()`. Lightning flash -> white horizon/fog, full ped light.
  SCM 04F9 and 04FA blend one of 16 extra samples over the current weather and
  ENEX colours immediately or over one second. 09D7 uses ambient object colour
  for a player-only interior fill. Night and infrared vision take precedence.
  Timecycle boxes, underwater and tunnel sets and post-FX remain open.
- **Sky** (`render/sky.*`):
  - `backend/camera_math.S` expands libnds Q12 yaw and pitch samples for
    the renderer and builds right, up and forward vectors using exact Q24
    products. Sky sprites and weather use the final render angles in GL
    axes, including scripted effects. The listener uses chase angles in SA
    axes. Player-relative GL translation truncates to signed 20.12.
  - Constant-depth projection trick: z row = -k * z_eye, w = -z_eye, so every vertex has
    z/w = k (4095/4096 for sky polys, 4094/4096 for sprites): behind all world geometry
    (anything nearer than ~160 m), in front of the clear plane, never far-clipped. Geometry is
    placed 2 units from the eye (sizes in v16 range), perspective makes distance irrelevant.
  - `renderSkyPolys` = CClouds::RenderSkyPolys (top->horizon gradient, horizon band, below-horizon
    grey, ceiling, floor) oriented by the camera heading.
  - Sprites (coronastar/coronamoon/lunar/cloud1 from `models/particle.txd`, ~3 KB VRAM):
    moon (00:00-07:20, phase via the lunar mask drawn in sky colour), R* logo stars (22-06),
    12 low clouds, rainbow, shooting star (0-5 AM, extra sunny), sun core + corona (sizes from
    timecyc x10 values / (farClip*0.95)) and the 26-sprite sun lens flare. Sizes convert from
    CSprite::CalcScreenCoors units with `SPRITE_K = 2*tan(hfov/2)*dist`.
    Scripted cameras decode the x10 sun size and draw just the core to avoid
    large unoccluded flares in low-angle sunrise shots.
  - Fog: linear fogStart..farClip scaled to the DS view distance `dbg::opts.fogView` (default
    140 m), colour = sky bottom, 32-entry table built in depth15 space only when inputs change.
  - Weather FX: fixed-point (1/256 m) world-space drops in a box wrapping around the camera,
    gravity + wind, motion streaks, ground splashes; sandstorm dust uses the same loop.
    One BEGIN, one polygon ID, <= 72 lines + splashes.
- **Debug SKY tab**: clock (+/-h, rate || x1 x10 x60), weather old>new %, region, forced, pick +
  next hour/now/auto, presets (sun/cld/rain/fog/sand), live weather values, sky colours, fog view
  +/-, ped light, toggles sky/sprites/fog/weather fx/ped light, lightning test.

## 6. Player, camera, animation

- `player::update`: pad -> fixed 60 Hz steps of `updateMove` (aim, PlayerControlZelda via
  `pedmove::control`, sprint energy, weapons, `updateAction` for jump/punch/land state machine,
  root motion from `cj::rootDelta` rotated by heading) + `collide()` (section 6c), then `viewZ`
  smoothing and the camera collision, clock tick, stats, zone lookup. `g.z` = CJ's feet (the
  ped origin of the original is 1 m higher: the old SPAWN_Z 13.5 is the feet at 12.35).
- Camera (keyboard mode): touch drag orbits (yaw/pitch). `followCam` (beta speed spring) swings
  behind CJ while he moves, but only when `camFollows()`: with stick input, only if the stick has
  no backward component (walkUD >= 0); with no input, if |heading - camYaw| < 1.9 rad. Stick back
  makes CJ turn and walk at the camera, which does not spin. Never decide this from CJ's heading
  while the stick is held: the stick is camera-relative, so a turning camera drags the target
  heading and CJ walks in circles (feedback loop).
- Locomotion details: `pedmove.*` (blend = |stick|/60, idle/walk/run/sprint weights,
  phase-synced cycles, run_stop/R). Anim clips: `animstore` streams per clip from DANM v2
  blocks, refcounted, LRU over `budget::ANIM_CACHE_BYTES`; 29 on-foot clips are pinned, including FightA_G for low-memory ground attacks.
- ARM9 `backend/ped_movement.S` applies the shortest-arc turn limit and
  advances the seven clip weights for CJ and NPCs. Equal weights skip
  soft-float arithmetic. The returned mask retains the 0.01 clip threshold.
  The first maximum of walk, run and sprint leads synchronization when its
  weight exceeds 0.05 and another cycle is active. PC uses scalar arithmetic.
- CJ assembly follows CClothesBuilder: torso clothing dff is the whole torso (+arms/neck),
  textured with player_torso + clothing composite (PlaceTextureOnTopOfTexture); hands share it.
  Outfit presets `cj::setOutfit`, fat/muscle scale bones and pick the motion group.

## 6a. Script mission translation (`game/missions.*`)

- The single-player VM distinguishes player index 0 from character handle 1.
  0053 returns 0 and 01F5 maps it to 1. Creating player two returns -1
  without moving the primary actor. 06DF logically removes the primary
  player from play, control and drawing until recreation or rules reset.
  The native player allocation remains resident. Removing player two only
  clears the cooperative settings. 06E0, 06F1, 06F2, 06F3, 06FA and 0A3F
  store mission-scoped flags and distance without simulating a second player.
- 09F8 copies supported inventory slots and the current selection into the
  mission-scoped cooperative state. Deleting player two clears the copy.
  There is no second playable actor. 0A4E increments a VM statistics counter.
- 09C7 accepts the default player model or an available pedestrian model.
  The requested ID is visible to 0665 and 02F2 immediately. The renderer
  uses the normal player mesh until the referenced pedmodel slot is ready.
  A 64-byte mapping pairs HAnim bone IDs with the player pose. Missing
  bones follow a mapped parent. Cutscenes keep their original model.
  Resetting the model releases its reference. 09EB disables both vision
  filters immediately without a separate goggles mesh or removal clip.
- The loading job checks the SA mission table and names at IDs 2 (`INTRO`),
  11 (`INTRO1`) and 12 (`INTRO2`). `jobScm` opens main.scm and script.img before
  `jobMissions`. The native prologue hands off at a mission boundary. Completing
  Big Smoke or loading a post-prologue save establishes the player handle,
  the INITIAL car coordinates and story stage, then clears the running mission
  flag and transient handles. MAIN remains available for diagnostics. Its
  new-game setup would reposition CJ and reset the clock.
  `scm_host::update()` runs outside cutscenes with a limit of 128 commands per thread.
  Ambient threads have 34 inline words including the two timers. Each active
  mission gets its own zeroed local array sized by the script file info chunk
  (964 words / 3,856 bytes here, capped at 1,024). MAIN starts overlapping
  initialization scripts. Their arrays are freed on termination or reset.
  Each thread keeps its own switch value, remaining cases and default across
  instruction budgets. SWITCH_START and SWITCH_CONTINUED always consume 18
  parameters. Streamed threads pin their archive slot during calls into MAIN.
  Positive targets address MAIN, negative offsets address the local script.
  Each return address has one bit recording the caller's code source.
- SCM 00C2, 02CB and 02CC test spheres against the last submitted camera
  including roll and zoom. 0364 checks range and line of sight using pose-dependent
  eye and target heights. Vehicles can block sight except those carrying
  either participant. 09ED also requires a 120-degree horizontal field of
  view. 0480 scans resident dead peds by type. For 06BD
  the collision query filters buildings and script objects before finding
  the closest hit. Cars use oriented boxes, characters and active script
  effects use spheres. Geometry beyond the collision cache can be missed.
- Camera shutter input and 0A1E mark subjects whose centres are in frame
  for 04C5 and 0833. A ray checks buildings and, for characters, script
  objects. Flags accumulate until slot removal or mission reset. 0A1E
  also requests the next 3D frame without screen overlays. Its unnamed
  boolean currently has no effect. The DS writes sanopendreas_photoNNN.dscr
  to writable SD or FAT storage. Capture pauses rendering, temporarily
  unmaps texture bank D and swaps its first 96 KiB with a TAG_TEMP buffer
  before remapping it. Textures in that bank may be missing in the image.
  Without storage or scratch space the mission flags still work.
- SCM 015D uses a Q8 multiplier from 1/16 to 2 for game time. Player,
  vehicle timers, ped tasks and script updates accumulate fractional ticks
  separately. Existing step caps still apply. Streaming and audio keep real
  time. 03FD buffers up to 32 steering samples. 052C adds camera sway.
  032A selects one of four on-foot distances. 09EF and 09F0 override and
  reset chase distance, target height and pitch for one vehicle model.
  0A39 reads the current 09AD mode, defaulting to 2. With 09EC enabled,
  the chase camera stays behind CJ in exterior garage volumes. Fixed and
  moving script eyes cast from the target against resident COL with 15 cm
  clearance. The renderer and 068D share the same clipping code. 0834 adds
  a bump. 099C uses four DS shake profiles sampled from elapsed milliseconds
  with independent axes, decay and optional roll, without advancing the
  gameplay random number generator.
  Cutscenes retain control of the camera.
- SCM 08B1 and 08B2 select mutually exclusive lighting and screen tints.
  Night vision raises green lighting. Infrared uses warm lighting on
  characters and cool lighting on the map. 099D queries night vision.
  08FD applies a small pitch oscillation weighted by exterior heat haze.
  DEBUG QUICKTEST with SANOPENDREAS_SCMPRESENTTEST records the zoom, active
  effect, shake timer, audio zone and heap status in `scmpresent.txt`.
  `night.dscr` and `thermal.dscr` are DS top-screen captures.
- SCM 018C shares two positional event slots with mission sounds. 0855
  estimates a 0–100 level from the strongest playing spatial source within
  3 m of the requested coordinates, attenuated to the character's position.
  0917 switches named audio zones. A reload restores the IPL defaults.
  043C links game mixer levels to the screen fade. 051E returns the vehicle
  station in SCM numbering or 12 for off. 0A26 uses stat 326, derived from
  session listening time unless a script sets it. The menu station is the
  fallback when there is no history. Full station playback requires SD audio.
- 0395 clears ambient pedestrians and traffic within a sphere in the
  current area. Mission actors, group members, the player's vehicles and
  special traffic such as trains remain. The particle flag clears local
  puffs and stops particle emitters while retaining script handles and fires.
  DEBUG QUICKTEST with `SANOPENDREAS_SCMSCENETEST` records mission entity
  retention, animation protection and mission sample playback in
  `scene15.txt` at frame 150. Frame 155 moves the player to the parking
  garage and frame 255 appends the number of generated cars. Run with sound enabled.
- 018B uses bit 0 for the world marker, including pickups, and bit 1 for
  radar visibility. Area and contact visibility still apply.
- `game/scm_camera.h` stores the per-VM script camera. 015F stages the eye
  and an up-vector offset. 0160 projects this offset into camera roll and
  selects a fixed target. A smooth transition starts from the previously
  displayed eye even when both commands run in one tick. A new shot clears
  position and target tracks. 0936, 0920 and 0922 override
  eye, target and horizontal FOV independently after the base shot blend.
  Replacing one channel leaves the others and their timers running.
  Invalid floating-point endpoints leave the current tracks intact.
  Each uses elapsed VM time
  in milliseconds and linear or smoothstep interpolation. A completed
  track reports stopped and shows its endpoint for one frame. Persistence
  keeps that value until replacement or reset. 0925 clears interpolation
  and persistence while retaining the fixed shot. 015A blends to the live
  chase camera over 500 ms by default. 0460 configures the next smooth
  point, rig or return transition in milliseconds with a final deceleration
  fraction. Values above one are treated as percentages. Zero duration cuts
  immediately. 02EB, mission cleanup and VM reset release it
  immediately. 0373 and 03C8 also orient the chase camera relative to CJ.
  068D, 068E and 0801 sample the composed view in SA coordinates and degrees.
  The DS renderer gives cutscenes priority. It converts script FOV from
  horizontal (1–170 degrees) to vertical at 4:3 and passes the projection
  width to map culling. The sector scan cache includes both frustum tangents.
  The sector window still follows the player.
  0679–067E mount the camera on a car or character. A rig stores typed
  script handles, a local eye offset, a direction or target and a roll angle.
  Vehicle offsets use the full vehicle basis. Characters use an upright
  heading and a look point one metre above the actor origin. The VM resolves
  a rig at bind time, on view queries and just before rendering after ped
  updates. Deleting or releasing either handle clears the rig before reuse.
  0158 and 0159 use a staged fixed eye for mode 15 and approximate other
  modes with a chase offset. 0944 places the eye in front of a character.
  On Unix, Vita and 3DS, 0A25 sets the vertical and horizontal orbit angles
  in radians. The DS fallback sets local XY offsets relative to the target
  or CJ. Binding a rig
  replaces move and track and retains zoom. Style 1 blends for 500 ms by default,
  other styles cut immediately. Fixed up-vector offsets, exact SA mode
  selection, roll conventions, easing and transition timing need verification.
- SCM prop physics. 035C projects a one-time offset along the vehicle's
  right, forward and up axes. 050E stores one excluded car per prop until
  replacement, release or deletion. Door tests, touch queries and vehicle
  wheel and body collision honour it. 07C3/07C4 convert the SA row basis
  to and from normalised XYZW rotations. 05A7 adds a local velocity vector.
  0815 preserves rotation and estimates velocity from displacement over the
  VM step capped at 100 ms. 0723 keeps the smashed handle and emits three to six
  tumbling triangles according to intensity. They use free particle slots and
  gravity. Disabling particles suppresses only the visual effect. 08D2 scales the render matrix and
  culling radius up to the signed 4.12 limit. The collision basis stays unit
  length so its transpose is still its inverse.
- 0906–0909 use per-instance mass and turn mass. `tools/scm_world_data.py`
  maps the stock negative indices from main.scm to 352 matching object.dat
  records, storing one byte per index and a shared float pair table.
  Unknown models and unmatched script layouts use unit defaults. Dynamic
  free props surviving a blast receive a linear impulse and an approximate
  torque at a contact point half a metre below the centre. Settled 0392 objects
  can wake on blast or vehicle contact. Disabling 0392 clears both velocities.
  0381/038C set or add linear velocity. 05A2/05A1 set or add angular velocity.
  Both reject non-finite vectors and leave attached objects under parent control.
- 075A binds a loaded IFP clip to a script prop. 0836/0837/0839/083A use
  the clip name, a signed speed limited to 16x and a normalised playhead.
  The rigid pose uses the first sequence and composes it with the base pose
  during world sync. SCM positions stay in the base frame. Hold and loop are
  supported, with immediate binding and no skeletal blend. Replacing or
  deleting the prop releases the clip.
- 03B6 and 088D search loaded placements using the negative SCM model
  mapping. Up to 16 edits persist across sector reloads by original model,
  position, area and IPL. Resetting IPLs restores the original placements.
  Swaps retain the original LOD links and sector bounds. 088D compares
  the closest script prop against the closest matching map placement.
- 0339 filters nearby building bounds, live vehicle and character pools,
  script props and effects by category. 09FC checks actors, other solid
  props and three interior line segments against nearby building collision.
  095B retains the last 0392 toggle even after a prop comes to rest.
  0905 holds a script door or allows one quarter-turn on contact.
  080A transforms the gate models' numbered 2DFX points from their
  placement pose. Other models and missing points use the creation anchor.
- 03B7 gates normal world drawing while cutscene actors continue to draw.
  0A19 sends a GXT override to the zone name fade for five seconds.
  07DF clears named oil puddle effects in the active area, without
  affecting blood stains, smoke or unrelated particle handles.
- `game/scm_objects.h` holds 16 script props. A mission owns its new handles
  until cleanup, release (01C4, reusable when full) or retention (01C7).
  Released props outside the active area or beyond 40 m expire after
  five continuous seconds off camera. Returning to range or retaining
  the prop resets the timer. Map owners, attachments and members of a
  still-owned LOD pair are protected from reclamation. Under pool pressure
  the longest unused eligible prop is reused first.
  Object blips follow their handles and are removed before slot reuse.
  The portable world converter includes IDE models named in the optional
  `main.scm` object table even without an IPL placement. Regenerate the world section when updating older asset sets.
  During world loading a temporary name hash resolves SCM indices -1 through
  -511 to DWLD entries. Only the 16-bit mapping stays resident. Positive
  IDE IDs use the cached world.dids mapping where available.
  `world::syncObjects` converts changed bases to 4.12 once after VM execution.
  Props bypass the sector visibility cache and share model streaming and
  polygon budgets. Stationary solid props join the COL gather independently
  of visibility. 0382 drops recorded contacts immediately when disabled.
  Segment and sphere tests check the live collision flag even before the
  next near-list rebuild. Gate rendering stays independent of collision.
  Dynamic props sweep the face centres and corners of their scaled, oriented
  resident COL bounds, with a 25 cm lower-point fallback. The adaptive substeps
  target 30 cm of translational and rotational tip travel, bounded by 20 ms
  per ordinary step and 32 steps per frame. A vertical margin covers shallow
  floor overlap and COL quantisation. The earliest contact limits both
  translation and rotation. Coplanar, simultaneous probe hits form a contact
  centroid, so a flat landing does not arbitrarily choose a corner. Normal
  and tangential impulses use contact velocity (linear speed plus angular speed
  cross lever arm) and inverse effective mass from SCM mass/turn mass.
  Restitution is 0.25 above 0.5 m/s closing speed and zero below that threshold.
  Tangential impulse is limited by the normalized surface.dat adhesion matrix
  and the post-normal slip speed. The world uses its actual COL hit material;
  props use the representative material from their resident COL record (first
  triangle, box or sphere, with HARD fallback). Slow floor contacts settle
  only once angular tip travel is also small. Damage uses contact-point closing
  speed. Solid SCM props
  that move by script or animation can carry CJ using a local foot anchor in
  the same basis used for their collision placement. The anchor is cleared on
  removal, loss of support, excessive displacement or movement reset. Before
  a local VM tick, nearby pedestrians and vehicles record their contact with
  a solid SCM prop. Cars require the same object under every contacting tyre.
  After the tick, the saved local anchor and heading are transformed with the
  updated pose. A deleted/reused support, independently moved rider, frozen
  entity or excessive displacement cancels the transfer. Car ground height
  and the occupied player's position follow the transferred chassis. The
  collision window refreshes after transfer. Dynamic props remain outside the
  solid world COL list and advance on a shared, bounded time axis. Each pair
  is checked once per substep using a swept separating-axis test over their
  oriented bounds, with the end orientation held over the short interval.
  The first translational contact limits travel. Facing support features
  supply an approximate common contact point for the same effective-mass and
  friction solver, with equal and opposite linear impulses and torque about
  each object's origin. Existing overlaps are separated by inverse mass. Two
  bounded velocity-only passes revisit active pairs after the initial impulses
  without additional restitution or duplicate damage within the substep.
  Actual mesh contact manifolds, object-specific elasticity, exact reference
  friction time-step scaling and complex stack behavior still need comparison.
  Collision recording
  latches until reset. Health zero hides the prop and drops collision while
  retaining its handle for queries. 0716 compares the nearest matching script prop,
  streamed placement and retained fallen street prop before testing the requested
  flags. 07F0 accepts any smashed match in range. Fallen exterior placements count
  as both damaged and smashed until the streaming focus leaves the district.
  04D9 enables or resets the 04DA latch for body, wheel and moving prop contacts.
  07F7 gates collision damage independently of recording. Vehicle body contacts
  use closing speed once per prop per car step and respect player-only damage.
  Sector views pass the script handle through the nearby collision list
  and segment hit, so identical models can take separate direct hits.
  Direct player hits and radial explosions update prop health and the
  last damage ID (08FF). 0900 clears only that ID. 0875 restricts damage
  to the player independently of the five 09CA protection flags. Blast
  falloff uses prop origins and does not test intervening geometry.
  034D and 034E advance on each script call using the elapsed frame time
  in 50 Hz units, capped at five steps. Rotation assumes target heading
  and angular step. The two observed starts both pass 90 and 90, so the
  argument interpretation still needs validation. Optional obstruction
  checks compare the proposed COL box with nearby actor and vehicle
  centres plus a margin. They do not sweep the whole path.
  0681, 069A and 069B compose local offsets and rotations with the
  vehicle or prop basis or an upright character heading. The 16-slot pool
  resolves parents before children using a bit mask and rejects cycles.
  Attached props skip gravity and the solid COL list. Queries refresh
  child poses within a tick. Parent removal breaks links before reuse.
  0682 approximates release with pitch, yaw, speed and optional yaw spin.
  0685 tests whether the link is live.
- SCM actor attachments share the prop dependency walk. A second bit mask
  covers 17 actor slots. Mixed actor and prop cycles are rejected before
  replacing a live link. 0464, 06A7 and 04F4 apply a local offset in the
  car, bike or object basis. Actors remain upright. Facing is interpreted
  as quarter turns from forward. 0887 resets the local yaw and bounds
  subsequent scripted turns. The PC host applies the same yaw limits to
  player aim after target acquisition. On PC, Vita and 3DS, 0464 and
  06A7 pass the weapon to VehicleHost::armMount. The host borrows the
  weapon slot, adds 30,000 rounds for guns, and restores the displaced
  weapon, ammo and player magazine on detach or replacement. The bike
  pitch range is in degrees. Player and NPC shots use the limited angles
  and ignore their own mount. The DS host still handles positioning and
  scripted turns only. 0A32 and 0A33 report direct car or bike links only. Attached actors skip normal movement while clips advance.
  0465 releases the actor at the latest pose. 06A5 also starts EV_dive
  along the current heading and waits for recovery. A nearby released NPC
  can fall to collision up to 30 m below the release point. The host
  restores any independent freeze flag. Deletion, handle recycling and
  mission cleanup release links.
- `game/scm_rules.h` holds per-VM population, traffic, wanted and damage
  settings. Multipliers are bounded to 0–10. Civilian spawns scale from five
  cars and the current popcycle row within existing pool limits. Lowering a
  target leaves existing entities in place. Wanted scaling applies to new crimes.
  Mission cleanup resets temporary world and player settings. The campaign
  wanted cap (01F0, 050F) survives mission cleanup and returns to six on
  VM reset. CWanted clamps both explicit changes and accumulated chaos.
  01F7 and 03BF independently suppress police or all pedestrian reactions
  to the player, including active pursuit. Each officer times ambient
  arrests separately. On foot, the officer must stay within 1.45 m for
  45 simulation ticks while the wanted player is lying down. Starting
  to get up cancels the attempt. In a vehicle the officer must stay within
  1 m of the driver entry point for 120 ticks while speed stays below
  0.35 m/s. Leaving the vehicle, losing sight or exceeding the distance
  or height tolerance cancels progress. Scripted arrests remain separate.
  0741 reports BUSTED for the player or detention for a living script NPC.
  06E4 follows an on-foot suspect in the same area and requires 750 ms
  within 1.8 m, less than 1.25 m vertical separation and a clear segment
  past buildings, objects and vehicles. Moving out of reach restarts the
  hold. Two seconds of continuous obstruction at close range ends the
  task without detention. Police ignore rules cancel attempts on CJ. Both scripted and
  ambient arrests clear the script suspect's wanted flag and hold them
  with hands raised until task clear. There is no transport to a station.
  099E controls random patrols. Wanted dispatch remains separate.
  `game/dispatch.h` counts scaled vehicle simulation ticks. Automatic police
  cars and foot patrols become eligible after six seconds of outdoor
  pursuit, plus three seconds per active unit of their own type. Automatic
  roadblocks wait at least nine seconds. Existing units and scripted set
  pieces can react immediately. Random traffic and pedestrian selection
  cannot spawn extra cops during a wanted episode. Losing the wanted level
  or leaving active outdoor play clears the pursuit timers.
  In Story and YOLO modes the DS targets one pursuit vehicle at one star,
  two at two or three stars and three at four or more. Reinforcements
  share a vehicle model to fit the four model slots. At the traffic cap
  a successful dispatch replaces a distant off-screen ambient driver.
  If all candidates are visible or protected, the first patrol can exceed
  the density target by one while leaving two vehicle slots free.
  The foot patrol target is one officer per star up to four. The regional
  police mesh gets priority when pursuit starts. A ready officer with a
  valid spawn point can replace a distant off-screen ambient walker.
  Officers deployed by stopped patrols count toward the same target.
  When STREAM is fragmented, one officer mesh up to 16 KiB may use a
  scratch tail reservation until compilation finishes. During a wanted
  level police model views, skeletons and display lists may displace
  distant visible map models through `world::releaseRam`.
  Both targets remain subject to density, visibility and pool limits. 09B7
  prevents ambient police spawns in a named zone, including officers
  leaving pursuit vehicles. The live zone uses one reserved DPED byte,
  cleared on load and zone reset. Existing police and scripted spawns remain.
  056C and 09C3 use police model IDs for occupants and exterior vehicle
  centres in an inclusive 3D box, excluding ambulances and fire engines.
  01EB scales both the civilian traffic target (five at 1.0) and the
  spawn attempt rate (once per 24 frames at 1.0). The vehicle pool reserves
  two slots. Excess civilians retire out of view beyond 22 m. Pursuit cars
  keep their own quota and cadence even at zero civilian density.
  0168 stores a 16-bit trace size, initially 1. The DS radar limits the
  outlined square to a 34-pixel inner radius and keeps it inside the disc.
  Pause maps use radius 1 without changing the live trace.
  02AC replaces all five vehicle proofs. Vehicle traces select the damage
  class from the cause. Standing melee misses can contact the vehicle body.
  Seated peds are excluded from the fist target list. Accepted body hits
  play a metal impact. Repeated melee hits on cars build up damage on
  the struck bumper or door and can select a damaged model variant.
  They never detach a part or burst a tyre. 0852 blocks new cosmetic
  damage, including debris and scripted part removal. Existing damage
  remains until repair. Hidden hits add no panel wear. Health loss and
  damage history are independent of this setting. 03F5 blocks ordinary
  damage including player hits, while 02AA restricts it to the player,
  including collisions caused by the player driving. Direct scripted
  health changes and forced destruction remain separate commands.
  Engine fire, audio, visuals and SCM queries share the same fire policy.
  A player-only vehicle can burn following accepted player damage.
  DEBUG QUICKTEST with `SANOPENDREAS_SCMCAUSETEST` writes the contact, protection,
  cause, panel wear and repair checks to `fat:/scmcause.txt` at frame 85.
  Script actors retain a 16-bit mask while off-world and copy it to the live ped
  on spawn. Vehicles store their own mask. Proofs, player-only damage and
  global vehicle protection are checked before applying damage. 02AB replaces
  the five proof bits together, keeping other actor flags. CJ and script actors
  distinguish fire and spray from ordinary bullets even when they share a
  trace. Rejected hits do not cause bleeding effects, hit audio or damage
  records. Drowning uses its own 04D8 flag. 02A9 also
  filters unattributed DAMAGE_CHAR before armour loss and guards the player
  damage path. Rejected vehicle hits leave the ped hit cooldown available.
  Explicit health assignment and scripted death bypass this filter.
- 05B9 uses the VM clock for both direct and sequenced pauses. It leaves
  body animations and seats alone. 05BA holds on-foot actors in a standing
  pose using the same VM clock for movement and status, including sequence
  steps. It suppresses player input on foot for the duration.
  08AF stores the cap in ActorState so restored models, health writes and
  the target indicator share it. Raising the cap does not heal an actor.
  03DE scales the DS population target after applying the exterior pool or
  two-person indoor limit. Mission actors and group members do not consume
  the ambient quota. Distant idle walkers can retire out of sight. Wanted
  officers use their own quota and still share the physical pool.
- SCM 051A–051D read one immediate damage source per victim. The VM uses
  separate keys for 12 cars, 16 script peds and the player on ARM9 (60 bytes for
  both arrays including the empty key). An additional byte per car stores
  the driver at collision time for 051C. This allows 051D to match the
  vehicle even after the driver leaves. An untracked player vehicle still
  identifies CJ. Driver removal invalidates the actor reference and 054F
  clears both references. Untracked actors clear the source.
  For character victims, 051A also matches the queried actor's current car,
  including passengers. Ambient cars use the source byte's high bit plus a
  physical slot, cleared on removal. 051D also resolves this slot when a
  traffic car acquired its SCM handle after the crash. Blasts identify the exploding car. The
  original instigator of a collision chain is not reconstructed. 054E/F
  clear the selected victim's record. Releasing a handle also invalidates
  references to it. 0547 checks recorded pedestrian contacts and then a
  standing or prone capsule against the oriented vehicle body, with 1 cm
  tolerance. The test includes the full segment between capsule endpoints.
  On PC, Vita and 3DS, 16-bit source entries also hold SA:MP player
  handles 1001–2000 without allocating victim slots for the roster.
  Accepted incoming damage supplies the local player's weapon and source
  for 031D and 051A. RPC 138 invalidates references to the departing
  shooter on players and vehicles. Online play saves and restores the
  offline damage history. ARM9 keeps byte-sized source entries.
- `contact_log.h` collects resolved vehicle, pedestrian and script prop
  contacts in a 128-byte bit matrix indexed by physical pool slot. The
  player has slot zero. Each body has a mask for all 16 prop handles.
  The log accumulates across physics substeps and clears after each SCM
  update. The next ped pass contributes to the following update. Removal,
  teleportation and scene resets invalidate affected contacts. Querying
  a contact does not consume it. 0619 gates character contact queries,
  wall pushes and body separation. Ground and water handling remain active.
- SCM 031D/031E compare the latest recorded damage type by exact ID
  or by class. The DS treats 56 as melee (0–15) and 57 as any weapon
  (0–46 or 52), excluding collisions and other environmental causes.
  Each slot stores ID + 1 to distinguish an unarmed hit from no record.
  0467/0468 clear only the type. Source removal preserves the type, while
  victim removal clears both. A later explosion replaces a direct impact
  with the blast ID. Vehicle collisions, run-overs, drowning and bailouts
  have separate codes. Projectile trail particles have no damage callback.
- SCM 05F6–0601, 08E3–08E4 and 072D–072E use the same angled rectangle.
  Following [AngledRect](https://github.com/gta-reversed/gta-reversed/blob/master/source/extensions/Shapes/AngledRect.hpp),
  the two XY points specify one edge. The parameter called `angle` in
  `sa.json` is a signed width, positive to the left of that edge. Dot and
  cross products test inclusive bounds without trigonometry. A zero-length
  edge fails. 3D checks accept either Z order. Character variants reuse the
  occupancy and stopped checks. Flame tests use active script fires, flame
  emitter origins, ground fires and burning vehicles in the current area.
  With drawSphere enabled the four corners share the transient location
  pool and use ground height within 60 m of the player.
- SCM LOCATE compares inclusive per-axis radii in 2D or 3D. IN_AREA
  accepts corners in either order. Actor-to-actor, car and object tests
  apply the travel mode to the first actor. Attached targets refresh before
  same-tick reads. Car offsets use the full vehicle basis, character offsets
  use heading. Stopped vehicles and their occupants use a 0.2 m/s threshold
  including sideways and vertical velocity. On foot, the host checks player
  speed or NPC locomotion, freeze and boarding state. 0449 tests occupancy,
  044B tests on-foot state. Up to four transient drawSphere rings per tick
  share the mission renderer without taking permanent checkpoint handles.
  Coordinate-only 2D markers use the querying entity's height. Wheel contact and
  pickup existence query live pools. Checkpoints share the eight mission rings
  with spheres and have separate deletion checks. 07F3 moves a live checkpoint.
  0996 updates its heading in degrees. The DS renderer uses one triangle for
  direction and still shares a single shape across types. 0867 compares the
  requested nonzero area with the active area, without tracking furnishing.
  GET_GAME_TIMER reads elapsed VM milliseconds.
  Mission attempts and numeric records use the host's session stat arrays.
- 059D and 059E share a VM-wide card shoe. Each of 52 counters tracks
  the copies remaining across 1–255 decks. Draws use the script RNG without
  replacement and refill on exhaustion. 040C checks the language ID. DS
  builds report false for PC, Xbox, Australian and Japanese release checks.
- `scm_pickups.h` reserves 150 collectible IDs, 32 properties and 32 temporary
  script slots. The native story skips INITIAL, so a loading job reads the stock
  placement blocks at byte offsets 240465 and 194924 from main.scm with 3500
  bytes of scratch space. A layout mismatch discards the index. Script creation
  still works independently. The first 182 collected flags occupy 23 bytes
  in the v6 save extension. Temporary pickups and revenue balances are session-only.
  The host refreshes a nearby list every 12 vblanks and on area changes or creation.
  Walk over gold horseshoes or blue oysters. Aim the camera at purple snapshot
  rings and press A. Photos use a view cone without an occlusion test.
  Press Y on foot at green property markers to buy. Red markers are locked.
  Ownership does not yet unlock an interior. Income accrues at the scripted
  daily rate up to the cap. Temporary cash expires after 30 game minutes.
  DEBUG QUICKTEST with `SANOPENDREAS_SCMPICKTEST` moves one horseshoe to the player
  and checks the purchase threshold in `fat:/scmpick.txt`.
- `scm_events.h` stores the stock trigger coordinates in eighths of a metre.
  The loading job reads 11 batches with 2 KiB scratch space. It checks fixed
  declarations starting at offsets 58527 (brain bindings), 206815 (70 jumps)
  and 220755 (209 set pieces). A layout mismatch falls back to runtime opcodes.
  A road vehicle must be airborne in the start box, reach the end box and
  land within 15 seconds in the same vehicle. Save v7 adds nine bytes of flags
  and three padding bytes before the outer CRC. Camera coordinates are stored
  for later use.
- SCM 04F8 registers 209 police encounters in stock MAIN. The VM checks
  locations every 150 ms. Each successful dispatch starts a four-second
  cooldown for that location, stored in the former padding byte in tenths
  of a second. See [CSetPiece::Update](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/SetPiece.cpp).
  All eight types require a wanted level on DS. Types 1 and 8 send a slow
  or medium-speed pair of patrol cars when CJ is on foot. Types 4 and 5
  send one or two officers on foot. Types 2/3 and 6/7 send one or two
  cars when CJ drives toward the spawn with at least two stars. Each unit
  approaches its own target for up to four seconds before normal pursuit.
  Types 2 and 6 briefly stop at the target. Dispatch respects police-free
  zones and pool limits, reserves a vehicle slot and can redirect existing
  units in place. A pair can dispatch just one unit if space or valid
  spawn points are scarce.
- SCM 05C7 and 06B0 look up loaded street furniture within 2.5 m.
  The host normalizes each bench model's backrest direction. A pedestrian
  reserves the front edge, approaches it and turns before playing ATM
  or sitting. Without a matching placement the clip plays in place.
  06B0 chains SEAT_down,
  SEAT_idle and SEAT_up on the body track. Only the loop consumes the
  requested sitting time. A negative duration keeps it running until
  interrupted. 05C2 uses RIOT_ANGRY. Four slots cover asynchronous RIOT and GANGS
  requests and paired tasks. 0823 allows two seconds for loading and eight
  seconds total to reach a partner. Every 250 ms the walker can retarget
  if the partner moved over 0.5 m. Style C has paired handshake clips.
  Other styles reuse the initiator's clip. 0677 alternates speaking and
  listening gestures after 1.8 s and ends after 3.6 s. The lead flag sets
  the first speaker. The fourth argument is reserved. CJ remains playable
  as a chat partner. Danger, separation or blocked sight can end the pair.
  DEBUG QUICKTEST with SANOPENDREAS_SCMPAIRTEST writes pair.txt to SD at frame
  450 with sight, chat, greeting, interruption and walking checks.
  The events bitmask checks alert radius, nearest ally, continued response,
  expiry, zero count, quiet footsteps and a night sighting (all pass = 127).
  0A1B combines recorded separation contacts with a capsule test.
  It accounts for fallen actors and shared area 13 and excludes occupants.
- The VM supports 16 scripted attractors with one reservation each. A point
  retains its sequence after CLEAR_SEQUENCE_TASK. ADD_ATTRACTOR normalizes heading and
  uses a one-metre arrival radius. The unknown fifth field is ignored.
  CREATE_CHAR_AT_ATTRACTOR can start at a matching command in the point
  sequence, or start a standalone ATM or seat activity. Other standalone
  overrides fail without spawning. 0642 checks ownership, area, health,
  on-foot state, vertical distance and sight, including on the spawn tick.
  08A0 and 091C support live script objects and named BENCH, SEAT and ATM
  placements. Static searches use loaded sectors and ready models only.
  During free roam the VM polls every two seconds and can borrow one
  civilian for up to 15 seconds. The player has priority. No placement
  or animation data is added to the ROM. SANOPENDREAS_SCMFURNITURETEST uses a
  park bench near Pershing Square and writes furniture.txt on debug SD.
  Brain registrations
  use separate code and attractor name tables. Live script objects, idle
  street peds, vending machines and food carts in loaded sectors can start an ambient
  stream. One stream gets the owner handle in local zero. A mission takes
  precedence. Paired gates use a second thread for the same stream. Object
  brain groups gate new launches and player range tests. Static shops
  compete by enabled binding priority, then distance, within 70 metres.
  A free pedestrian within six metres can visit for up to eight seconds.
  The reservation ends when the player approaches within 2.5 metres,
  the object disappears or the brain exits. 09C5 checks arrival, object
  health, area, visibility, attractor state and the actor's current position.
- CARPARK1 (stream 70) supplies 57 original 03C5 placements across ten
  Las Venturas parking decks. The VM checks the deck twice a second,
  validates the script and runs only that deck's three or six parking
  commands. The existing car generator budget applies. Deck changes
  discard the lot's pending requests and nearby unclaimed cars. Player
  vehicles and unrelated generators survive. The SCMSCENETEST debug
  probe checks shop audio and generated cars on the ground floor.
- The stock `VENDING_MACHINE` stream (ID 8, 2 KiB) binds to seven models
  (-14 through -20). Once per second the host checks loaded placements
  within six metres. It copies the nearest pose into a temporary object
  handle. The sector retains the mesh and collision. No pointer survives
  a sector update. Map scripts use spare local words 10–26 for their
  scalar globals, including CJ's handle. This avoids starting MAIN, allocating
  its pages or changing saved mission variables. The script requests the
  VENDING animation, shows SLOT_04 or SLOT_05 and reads Y (pad button 15).
  Mission starts, area changes and owner loss interrupt the interaction.
  DEBUG QUICKTEST with `-DSANOPENDREAS_VENDINGTEST` visits an East Los Santos vending
  machine, presses Y once at the prompt and leaves at frame 180. Inspect
  `fat:/vending.txt` for the balance, health, handle and control state.
- The stock `FOOD_VENDOR` stream (ID 9, `FODVEND`) runs on ice cream,
  chili dog and noodle carts (-21 through -23) within 70 m. The script checks
  that the seller position is free and off screen. Model 168 streams before
  the actor gets a handle. The cart owns its seller until shutdown, including
  mission preemption and save reload. The seller never joins street traffic.
  CJ's on-foot position uses his body centre for the 3D sale check. The script
  charges $1, adds up to 50 health and requires both a cooldown and leaving
  the marker before another purchase. The DS runs one ambient stream at a time.
  DEBUG QUICKTEST with `-DSANOPENDREAS_FOODTEST` visits a chili dog cart, walks
  through the sale check and logs the seller and transaction to `fat:/food.txt`.
- `GATES_SCRIPT` (stream 10, `GATEOS`) uses two threads in one archive
  slot for the stock gate pair. Both placements must be loaded within 80 m.
  The threads share the opening counter at global offset 2836 in private
  local word 30 of the first thread. They keep independent slide targets and
  return positions. Mission preemption or losing either leaf releases both.
  The static placements are excluded from rendering and collision while the
  two script props own the moving geometry. Switching invalidates the cached
  sector view and the collision list. `tools/scm_world_data.py` reads type 8
  points by ID from the two DFF files into `gatePoints1024`. No DWLD change
  is required. DEBUG QUICKTEST with `-DSANOPENDREAS_GATETEST` approaches from
  the east, walks through, then returns from the west after the gates
  close. It logs positions and a collision ray in `fat:/gates.txt`.
- Entering a barber after Ryder matches the exterior door name and interior
  area (BARBERS/2, BARBER2/3, BARBER3/12). During Ryder only the mission
  entrance in Idlewood starts the visit. CStreamedScripts runs the stock
  BARBER stream (62, 10 KiB) through SET_CHAR_HEADING. A hash of its first
  1,858 bytes guards the private global layout (PC 1.0 FNV-1a 0x31574801). The thread uses 77 extra
  words after the timers and keeps both shop labels out of saved MAIN data.
  BARB selects the barber model and computes the chair and actor positions.
  Model loading retries asynchronously for up to five seconds. Setup releases
  its code and local bank, leaving just the actor and visit state. Exit, a
  mission start or a load cancels setup and releases the actor. During
  the barber door fade, release the outgoing ambient population and unused
  ped models before preloading the destination. Preserve script actors and
  followers. Re-entering after an aborted exit can restart BARB setup.
  The DS controller handles Y at the chair and uses CShopping prices, stock,
  clothes and spending stats. Only HIGHFAD ($150 at BARBERS) and HEAD
  ($50 at all three branches) have DS textures. Free roam requires a live
  barber and offers the other style once per visit if stocked. The stock
  menu, chair sequences, camera and voice playback are still pending.
- **Restaurants after Ryder**. Match the exterior door and area together
  (FDPIZA/5, FDCHICK/9, FDBURG/10). The gym shares area 5 with the pizzeria.
  `Vm::visitRestaurant` verifies the first 597 bytes of FOODBRAINS (stream 29)
  and runs the six local assignments for the selected PSHOP branch and
  the 061D reservation for the cashier. Leaving frees the spot. The
  register position and vendor model come from the local archive.
  The visit requests a vendor asynchronously and marks a point two metres
  south of the register. The marker hides in ordering range. The DS controller handles ordering in place of
  JFUD's camera, tray choreography and ambient queue.
  Press Y at the counter to open a four-row interactive SCM panel. D-pad
  selects, A buys and B closes. The lower screen shows GXT meal labels,
  effective prices, HP, fat, cash and time since the last meal. The same
  CShopping purchase path as 0790 charges the player and records spending.
  The healthy item gives 40 HP without adding fat. Meals reset hunger, and
  holding the HUD clock shows remaining fullness over the 48-hour interval.
  On the eleventh purchase in one visit CJ vomits, returns to the starting
  fat value and loses 10 HP relative to the first order, with a 10 HP floor.
  Changing area, mission preemption and loading release the vendor, marker,
  borrowed animation block and panel. The Ryder stop retains its one-button
  healthy meal with sponsorship if funds are short.
  `SANOPENDREAS_DININGTEST` with a post-Ryder QUICKTEST SD profile logs the
  three restaurant visits and purchase results to `sanopendreas_dining.txt`.
- **Ammu-Nation after Ryder**. The existing map points cover eleven exterior
  doors. Match AMMUN1–5 against areas 1, 4, 6, 7 and 6, respectively. The
  stock map has no exterior for AMMUN4. Read and hash-check the setup window
  [0x20D, 0x58C) of AMMU (stream 60 in script.img). Decode the clerk model,
  counter, clerk position and branch translations without touching MAIN's
  global variables. Missing or incompatible script data closes the counter.
  Restaurants and Ammu-Nation share vendor loading, marker and panel cleanup.
  Y opens an interactive panel. Up/down selects a row, left/right switches
  pages, A buys and B closes. Both pages use the branch's shopping.dat
  stock, GXT labels and current SCM prices. The 0790 purchase path updates
  inventory, money and spending. Full inventory or armour, rejected grants
  and insufficient funds leave cash unchanged. All 16 items are available
  after Ryder until later story unlocks are integrated. A side view frames
  CJ and the clerk while the menu is open. Limit chase distance at the exit
  until CJ walks away from the recessed doorway. The DS menu omits the
  original tray and camera sequences and shooting challenges.
  DEBUG QUICKTEST with SANOPENDREAS_AMMUTEST and a post-Ryder save visits the
  Market store and writes the transaction to fat:/sanopendreas_ammu.txt.
- Named map points share the 16 slots and bind to a visible, live script
  object in the same area. One actor reserves the object and becomes its
  user on arrival within 1.5 units. Disabling the point releases its user.
  Static IPL effects and per-model interaction offsets are still missing.
  Decision tasks can run in sequences. Shared templates use independent
  copies. 074F tests the active response (the DS treats -1 as any
  response). 080E returns its event ID or -1. PedEvent gives damage a
  60-tick priority window, imminent collisions 45 ticks and other events
  30 ticks. PedEvent uses CEvent subclass priorities. Source-specific
  exceptions and event lifetimes remain approximate. PC-family gunshots
  report 15 and aimed guns 31. An approaching vehicle reports 12 and
  respects 0688. The pedestrian chooses the earliest projected crossing
  from longitudinal and lateral velocity. Both DS and PC exclude boats
  from this threat scan. Lower priorities cannot interrupt during the
  priority window. Linked
  tasks remain queryable until replaced. Timers advance for passengers too. DEBUG QUICKTEST with `SANOPENDREAS_SCMEVENTTEST` checks
  counts, named lookups and synthetic jump coordinates in `fat:/scmevent.txt`.
  The same test exercises a synthetic street assault, police retargeting
  and interrupted arrest holds. It also revokes and reapplies a scripted
  wanted flag with ambient crime off (`crime=511 detention=31`). It checks that
  zero stars suppress dispatch, then requests
  two patrol cars and foot officers at two stars. It records how many cars
  moved over a metre, whether any officer responded and heap health.
- The zone loading job also reads up to 16 level boxes from `data/map.zon`.
  City lookups test all three axes. Outside the boxes the level is zero.
  SCM 0154 checks character coordinates against an info.zon label. 0583
  checks the active player against all boxes sharing a GXT key. Both use
  inclusive XYZ bounds at source precision, as does the 02DD ped filter.
  0843 returns the GXT key and 08F1 the SCM label of the enclosing box
  with the smallest XY area. A miss clears all eight output bytes. The
  HUD still uses XY only. Each in-memory zone occupies 40 bytes.
  Run `tools/tests/scm_zones_test.cpp` with `src/game/zones.cpp` and
  `-Isrc -Iplatform/pc` from the repo root to test the local zone data.
  08E2 counts live DPED zones where Grove strength
  exceeds both rivals combined, ignoring unresolved rival ties. The VM
  reads the live weekday, language (English 0, Spanish 4) and population type.
  Riot mode currently makes nearby civilians flee in the LA population region.
  Timer bar mode forces numeric counters to render as percentage bars.
- CONNECT_LODS pairs script props. The host prefers the detail model within
  its draw distance and retains a visible fallback while the other model
  streams. Only the detail model is solid. Closest-object visibility is
  limited to the script pool. Static objects still lack individual SCM handles.
- `scm_clothes.h` holds 18 texture and model key pairs plus a saved copy.
  CJ can mix torso, trouser and shoe parts from the packed presets and switch
  the two supported face textures. Other keys round-trip through SCM without
  a visual replacement. Model animation associations queue an animation
  block with the next model request or immediately for a resident model.
- 0707 arms a per-thread skip label. The skip input can interrupt WAIT,
  unwinds calls made inside the block and jumps to the script's 0701.
  08F9 and 08FA compare long text labels byte for byte.
- 0376 and 0561 draw civilians from ready model slots. 02DD and 073F
  adopt idle ambient actors using zone or 3D sphere and type filters.
  Group and individual decision makers share the 16 handles and 32 event
  responses. Group assignment temporarily overrides individual reactions.
  The DS uses simplified reaction presets and supported task mappings.
- The world converter packs standalone binary IPLs CRACK, TRUTHSFARM,
  BARRIERS1, BARRIERS2 and CARTER using the bits in `game/scm_ipl.h`.
  DWLD v7 uses the final two bytes of each placement for its mask.
  Worlds without optional placements retain v6. Both versions load.
  Native free roam enables CRACK on reset. Requests (0776) and removals
  (0777) invalidate affected sectors on the next streaming pass, including
  cells whose optional objects were all filtered out. 0778 waits until
  the last affected sector leaves the window. The same filter covers COL.
  DEBUG QUICKTEST with `SANOPENDREAS_SCMIPLTEST` records CARTER counts
  (0, 2, 2, 0), 60 CRACK placements and heap status in `fat:/scmipl.txt`.
- `scm_effects.h` tracks 16 fires and 16 stationary or attached particle systems in the VM.
  0669–066E transform offsets and optional emission directions after parent updates.
  0883 uses body-relative anchors for the head, hands and feet. Other bones use the
  actor origin. Deleting a parent releases its FX even during one-shot playback.
  095C uses eight moving smoke slots with normalized RGBA and up to five seconds
  of lifetime. 024F fades eight glows in submission order. 09E5 shares the 04D5
  queue. 016F queues up to four ground sprites per frame. The PC, Vita
  and 3DS renderers use the six particle.txd masks, rotation in radians,
  RGB and intensity on a local ground plane. Run PC_TEST_GROUND with
  PC_TEST_DRIVE and PC_TEST_RULES to exercise all six masks and expiry. These draws share
  the 32-quad limit. 03A1 uses the separate location ring queue at half diameter.
  Handles include a serial to protect reused slots. Zero signals allocation failure.
  An extinguished script fire retains its position and handle until removal.
  ARM9 attempts one child per generation after 1.5 seconds at the
  parent's height. 02CF snapshots its generation count capped by 0828 at ignition.
  Re-igniting a target invalidates the old handle and restarts its timer.
  0986 drops script ownership. Released fires survive 031A. The default
  release timer is three seconds. PC ground fires retain any longer running
  timer and lose one strength level at expiry, then another every seven
  seconds. PC children inherit script ownership separately from handles,
  so 031A removes them until release. One-shot particles age independently.
  Mission finish and thread-pool reset discard all slots. Effects are transient.
  `weaponmodel.cpp` draws up to 32 area-filtered quads using the existing glow
  and puff textures. FX names select flame, smoke, water, spark or generic dust.
  The extinguisher and 0980 affect these fires. 0325 and 0326 bind a slot to
  a vehicle or actor until extinguished, removed or dead. The VM samples positions
  before script dispatch. On ARM9, NPCs lose five health every 500 ms and susceptible cars
  explode after five seconds. CJ uses the existing proximity check with 055D immunity.
  Sphere and box queries (06C3, 0786) include active script fires, ground fires
  and burning vehicles in the current area, counting attached vehicle fires once.
  04D5 queues up to eight RGB glow sprites per VM frame within 25 m. Corona and
  lens flare styles share the DS glow texture.
  `SANOPENDREAS_SCMFXTEST` logs draw counts before and after extinguishing in `scmfx.txt`.
- The VM advances a single top-screen fade with script time. SET_FADING_COLOUR
  takes RGB bytes, DO_FADE interpolates from the current alpha to 0 or 31, and
  GET_FADING_STATUS follows the timer. Native cutscenes own their overlay.
  Stopping all threads clears the script overlay before native mission handoff.
- `USE_TEXT_COMMANDS` enables a per-tick list of up to 16 positioned GXT
  draws. 033E discards empty keys, invisible styles and coordinates outside
  the renderer bounds before allocating a line. Colour codes ignore case,
  ~s~ restores the original colour and ~h~ brightens the active colour. `scm_text.h` stores the style, key and up to two numbers per draw.
  The list clears at the next update. Disabling text or stopping all threads
  also restores the default style. The DS resolves each key against the live
  mission and main tables and uses the existing bottom-screen coverage fonts.
  033F stores independent horizontal and vertical scales for each line.
  Measurement, alignment and wrapping use 640×480 script units. Both axes
  convert to DS pixels at 0.4. Nonpositive scales suppress the line and
  a 32×20 glyph is bounded to one screen. Oversized title glyphs expand
  by row in the existing cache-miss buffers, including the outline.
  Shadow and edge remain limited to two pixels. Before-fade text follows
  the inverse fade alpha. The INTRO card keeps its extra line spacing.
  HUD, radar and zone visibility follow separate VM flags, restored on reset.
  The next normal HUD frame invalidates the cached regions under script text.
  CLEAR_THIS_PRINT removes all matching subtitle entries by GXT key,
  promotes the next queued line and clears a matching host message.
  Big titles and help text remain independent.
- 0937 queues up to four windows per tick, sorted by layer on the lower
  screen below script labels. 09FD measures the longest explicit GXT line
  using the active HUD font and returns virtual 640-wide units. 0912 sets
  a horizontal centre and width for script instructions. 0989 changes the
  help box width. 0A2D lets the large script title fade with the scene.
- 041D changes the projection near plane and invalidates the fog depth table.
  The DS accepts 0.05 to 10 m and restores 0.1 m for invalid distances.
  0924 draws a dark overlay before the script fade. 0A2F moves the eye to
  first person for supported on-foot camera modes. 09AD selects one of four
  chase distances. 0915 uses the current player region's weather list.
- 02C0 searches the resident pedestrian graph within 100 m. A miss returns
  false and echoes the supplied coordinates. 0994 retains up to 24 distinct
  positions across mission cleanup. Each exterior tick resolves at most one
  nearby request to a stable node index, including temporarily closed nodes.
  Duplicate marks coalesce. Wanderers exclude marked nodes at spawn and
  when choosing their next link. Explicit routes are unaffected.
  0995 clears both pending and resolved marks.
- 04B9 searches loaded road links for a low-grade segment. 0428 uses city
  boundaries to approximate level transitions. 085A searches open links at
  the nearest eight loaded road nodes for an unoccupied spawn and sends
  an emergency vehicle toward the requested position. 06D0 gates automatic
  calls separately from explicit 085A requests. Every 15 frames the DS
  rechecks the incident. Automatic fire engines wait eight seconds and
  ambulances ten seconds before dispatch. A change of incident restarts
  the wait. Removing the target cancels the report before slot reuse.
  The unit still needs a free spawn location and time to travel.
  Automatic ambulances require at least 3600 VBlanks between successful
  dispatches and no other NPC-driven ambulance on the road. This cooldown
  does not gate fire engines or scripted requests. Models 416 and 407 are excluded
  from random vehicle groups and low-memory civilian mesh reuse, including
  after its response ends. Explicit model selections remain available.
  Script actors and script vehicles are excluded from automatic treatment.
  The crew streams after vehicle placement, using the same temporary
  scratch mechanism as police. One vehicle slot stays available for missions.
  A responder appears beside the stopped vehicle when resources permit.
  Medics prefer a clear path from the nearest end of the ambulance,
  fall back to a side exit and can steer around parked vehicles. After
  15 ticks without animation displacement they use the same movement
  fallback as scripted walkers, before collision resolution. They seek
  living ambient patients with at most 60 HP. Healing
  restores 100 HP after 45 consecutive ticks within two metres and clear
  sight of the same patient. A change of target, loss of sight or moving
  out of range resets progress. The ambulance slows within ten metres
  and stays parked for 540 ticks after deployment. Idle or wandering
  casualties wait during the medic's approach. Reactions can still
  interrupt either actor. Fire engines
  suppress nearby vehicle and wreck fires within 12 m. A burning vehicle
  receives only the 250 HP needed to stop the fire. Wrecks stay wrecks.
  0495, rendering and dispatch share veh::onFire, including the 20 s
  wreck timer. 0495 also recognises attached script fires. Ambient road
  drivers abandon burning vehicles after 450 ms. Seated mission actors
  use their normal exit task unless held or marked NeverLeave. Group
  members skip burning cars. Smoke changes shade and opacity below 600
  and 400 HP and during fire, using one sprite independently of flames.
  DEBUG QUICKTEST with `SANOPENDREAS_SCMSERVICETEST` writes dispatch, crew,
  siren, bike, roadblock and heap checks to `fat:/service.txt`. The test
  reports `damagePass=255` when collision strength, global protection,
  tyre protection and bursting, cumulative door damage, detachment,
  repair and both fire states pass. It also records fireWait and
  medicalWait in simulation ticks and firstPatrol for
  a fresh two-star pursuit. The test allows the medic's full 480-tick
  task window from deployment. Check health=100 and treatedAt between 1
  and 480 for the original 45 HP patient. A zero treatedAt means the
  test never observed a completed treatment.
  `medicalChecks=4` covers random selection, cooldown timing, occupied
  roads and a repeat call after the first ambulance despawns.
  09BF overrides random civilian models.
  09B0 controls player entry. 095D intersects the vertical interval 15 to
  65 cm above the feet with the oriented body of a car or bike. This is a
  geometric trapping test and does not measure how long an actor is stuck.
  0878 blends dirt into paint colours using 16 levels.
- 084D enables up to two ambient civilians in the current interior, using
  resident civilian models and collision checks every 30 frames. Scripted
  actors are independent of this limit.
- `game/scm_dialogue.h` holds one eight-node conversation and seven audio
  slots. Slot 0 handles dialogue, slots 1–4 handle mission audio and slots 5–6
  handle one-shot events. 05C1, 0947, 09AB, 09D5 and 09D6 share those
  two event slots. Important lines may replace ordinary speech without
  evicting dialogue or mission audio. Speech follows its actor unless
  routed to the front end. 09AB scans occupied passenger seats from a
  random start until it finds a mapped line. 0947 and 09D5 return the
  selected bank-local sample index when queued, or -1 if unavailable.
  The index does not guarantee playback. 094D checks actual playback.
  05C1 sequence steps wait for loading and playback. Removing the actor
  cancels its speech before handle reuse. 09D6 interprets its flags like
  09D5 and supports SCRIPT IDs and known event aliases. 0A09 reserves an
  actor for scripted speech. It stops ambient lines, suppresses new context
  requests (including forced ones) and prevents spontaneous pain and panic
  calls. Scripted dialogue and 09D6 retain their slots. Releasing the actor
  clears the reservation. Other mute flags remain independent.
  03CF queues a sample or a whole mission bank. Events 1800–1829 use
  the CAEAudioUtility mapping, including five aliases of the null bank.
  The host queues sample zero first to bring in the offset table and keeps
  up to eleven cache references per slot. Each load, timeout or reset
  releases the previous references, including partially loaded banks.
  A bank has no default sample for 03D1. Matching one-shot events link to
  its slot for 03D2 and 040D. 03D2 waits for the sample to finish playing,
  including replays, or for the bank to load and all linked voices to end.
  Cleared, unavailable and timed-out slots let the script continue.
  SANOPENDREAS_SCMSCENETEST checks bank 226, a gym sound, actor damage
  protection, standing and animation queries in scene15.txt.
  03D0 distinguishes a cleared slot from a ready slot. With audio disabled
  or after a two-second timeout it allows the script to continue. 03D1
  accepts playback while loading and ignores duplicate calls during play.
  040D, replacement and cleanup stop playback and release the reference.
  03D7 places a sound in world space. 0949, 097C and
  0A16 attach a slot to an actor, object or car. The VM refreshes positions
  during playback and retains the last position on entity removal. Loading a
  new clip clears the binding. 097A, 097B, 09F1 and 09F7 share the same sources.
  VoiceClip::event maps 56 AudioEvents.txt aliases to SCRIPT samples. 1000 and
  1001 toggle all helicopter engine loops. 0A1C controls one helicopter.
  ScriptEvent handles the additional 097A frontend, arcade, door and
  world events. A zero position plays at the frontend. Nonzero positions
  stay spatial except for frontend cues. Loop stops also cancel pending
  reads. The DS uses one sample for stereo pairs and layered impacts.
  Nine start/stop pairs request mission tracks through aeambience. A stop
  only clears its matching track. VM reset restores normal zone selection.
  Freefall events 1037 and 1038 are silent as in CAEScriptAudioEntity.
  Unmapped events and excess simultaneous effects are skipped.
  `Vm::advanceDialogue` checks both actors on foot within 4 m, accepts a
  touch on the lower HUD and keeps the selected GXT branch queryable after
  playback. Questions stay readable even when answer subtitles are off.
  GFMEET checks proximity before enabling the conversation and queries the
  first node in the same tick. For GFMEET and DEAL, `VoiceClip::speech` maps
  model and speech context to the first matching variant, including CJ's
  VOICE_PLY_CR replies. Unmapped contexts use timed text. Native and browser
  SFX conversion use `track_ids` as global BankLkup.dat indices, preserving
  sample numbers. Fourteen SPC_FA and four SPC_GA banks occupy about
  15.1 MiB at 8 kHz ADPCM. Ten shop voices use model-specific ranges
  for contexts 322–333. Restaurants and Ammu-Nation request greetings
  and transaction feedback through the same speech slots as 0947. SPC_PA is already included. Scripted events use the SCRIPT
  bank range in `banks.dsbl` starting at bank 147, with 200 event IDs per
  bank from ID 2000. The DS host queues samples through `aebank::find`
  and tracks mixer voices by client identity. Missing audio times out
  after two seconds so scripts can leave their polling loops.
- SCM 0950, 09AF, 09E0 and 0A35 offer a trip skip for up to 35 seconds.
  Hold L and press Right while driving an eligible vehicle. 09AF survives
  mission cleanup and also accepts swimming. During the blackout the main
  loop pauses ordinary simulation and advances world and collision loading
  at the destination. Failure after 180 frames starts a bounded reload of
  the source window. Successful trips preserve the driver and reset the
  suspension and camera. 0A36 consumes the scripted fade-in signal once.
  0951 clears the offer. 09FA is true throughout the first VM tick after
  the in-game frontend closes.
- SCM 075E, 075F, 0760, 0783, 07B0 and 087C use a read-only shop index.
  Regenerate it from local data with
  `python3 tools/scm_shops.py game > src/game/scm_shops.inc`. The index
  preserves shopping.dat order across 25 shops and 626 entries referencing
  532 distinct records. 075D selects one of six precompiled price sections
  spanning 544 records without replacing the current shop. 08C8 and 08C9
  maintain up to 16 item price overrides through shop changes until removal
  or mission cleanup. Price queries, affordability checks, debits and spending
  statistics use the same effective price. Car parts
  use IDE IDs. Other entries use uppercase name keys. 0783 follows CShopping::GetExtraInfo and
  the ItemPrice union in [Shopping.h](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Shopping.h).
  Flags 0 and 1 return the model key and clothing type for clothes and hair,
  or the body slot and uppercase hash of the fourth token for tattoos
  (including the literal dash). WARDROBE and CLOTHES filter by flag 1,
  TATTOO by flag 0. Inventory exposes its quantity through flag 0. The DS
  returns zero for unused fields, unknown items and invalid flags. Food
  calories and upgrade pairings remain separate gameplay data.
  Unknown stores clear the selection. 0761 and 078C return the loaded
  item's price and eight-byte GXT key. Unknown IDs yield zero and an empty
  label. 0790 checks cash and applies the item before recording the debit
  and category spending. Car parts share the 06E7 compatibility check.
  Meals reset hunger and restore health. Calorie items also increase fat
  by the listed amount. Clothing, haircuts and tattoos use the existing
  18 slots and replace the previous purchase bonus for that slot. Appearance
  still depends on packed presets. Purchase bonuses are session state.
  DEBUG QUICKTEST with SANOPENDREAS_SCMPURCHASETEST buys HIGHFAD and PIZLOW
  with $152, tries another meal at $0 and writes `scmpurchase.txt`.
- SCM 08D4, 08D6–08DB, 08EE, 08EF, 090E, 0964, 09DB, 0A22 and 0A23
  share two lazily allocated script panels with rotating handles. Each text
  panel has up to three weighted columns, 12 rows and two numeric GXT
  substitutions per cell. The DS scales 640×480 coordinates to the lower
  screen. Interactive panels with a background temporarily cover the HUD.
  The latest interactive panel owns the D-pad, A and touch input.
  Hit testing shares the rendered geometry in `scm_menu.h`. Selection skips
  empty and disabled rows. Confirmation lasts one VM tick. Colour grids
  expose 127 carcols entries in a 16×8 layout with the last cell unused.
  Slots 0 and 1 control primary and secondary paint. Mission cleanup releases panels and clears the shop.
  DEBUG QUICKTEST with SANOPENDREAS_SCMPANELTEST writes `scmpanel.txt`,
  `list.dscr` and `grid.dscr` on the emulated SD card.
- `game/scm_hud.h` holds one live millisecond timer, four numbered or
  percentage counters, one stat notice and separate small, big and help
  messages per VM. 014E and 03C3 bind a script variable. Direction zero
  counts down, writes zero and removes the clock at expiry. 0396 freezes
  the clock. 0890 uses the DS confirmation sound on countdown boundaries.
  03C4 uses slot zero and 04F7 selects slots 0–3. Variable addresses are
  resolved at registration, read with memcpy and unbound before local
  storage is freed or reused. Clear commands compare addresses. Stopping
  all threads or finishing a mission resets the entire script HUD.
  The DS draws active meters from the lower right and invalidates covered
  regions when the overlay changes. 09EE keeps meters during big messages.
  08F8 gates three-second notices using localized STATnnn keys. Silent
  increments do not post notices. Help takes priority over stat notices.
  Timed GXT messages accept six integer substitutions or one nested GXT key.
  0A08 measures a number after substitution using the active DS font style
  and a 256-byte buffer. 098B and 098C read both operands before writing
  a zero-padded 16- or 8-byte result, including in-place concatenation.
  Subtitles and big titles each have three pending slots. A full queue
  drops the newest request. NOW replaces the current subtitle, while 0217
  waits for the active title. Clearing by key or style filters pending
  messages too. 0512 and 0513 persist until cleared or replaced.
  09C1 controls history for the next subtitle, including queued messages.
  When displayed, it is copied as plain text for the pause menu Brief page.
  The newest three entries (159 bytes each) survive mission table changes
  and are cleared when the VM stops all threads.
  03D6 and 0A0E remove matching big messages by key and style. Script reward
  banners have separate ownership so clearing them preserves native banners.
- 030C and 030D update float stats 0 and 1. 058C divides the accumulated
  progress by the positive script total or defaults to 187 points, with
  the result clamped to 0–100 percent. These stats are session-local.
  010A compares the live cash balance strictly against the script value.
- Before the VM runs, the DS host samples wheel contacts on the driven
  vehicle. 07F1 and 07F2 require a single grounded axle on a bike, matching
  pitch above 0.12 in magnitude and speed above 1 m/s. Cars use same-side
  contacts and roll. 04FC keeps the latest attempt for each category in
  script milliseconds and horizontal metres. Samples use consecutive
  world positions, with a speed estimate for the first frame on a vehicle.
  Teleports reset the attempt. Reverse bike motion, playback, frozen vehicles,
  water and disabled collision cannot score. A bike stunt lasting 200 ms
  displays time and distance on the lower screen until 1.5 seconds after
  landing. SCM conditions end immediately. Subtitles, active missions and
  side jobs take precedence over the readout.
- SCM 03E7 uses the HudObject IDs from the Sanny Builder SA enums.
  The lower HUD alternates the selected item every 250 ms for two seconds.
  A negative ID cancels the flash. 0A2C applies SCM fade opacity to subtitles
  on the lower display while keeping interactive questions readable. 09A3
  draws a centred crosshair before the upper screen fade.
- 0888 tracks the actor with a radar blip and a 3D ring. 08DC keeps the
  target coordinates intact and draws the entrance on its source level,
  including blips created before the interior loads. Inside, only the matching
  branch shows the target when multiple shops share a room. A failed lookup
  removes a stale entrance binding. 07BF retains a detached blip at its
  last coordinates and permits short-range blips at the disc edge during
  scripted zoom. 04CE and 0570 mark short-range coordinates and contacts.
  0A40 and 0A41 allocate and release eight area-specific coloured rings
  with serial handles. 08A8 extends the draw range of user and entity
  markers from 45 to 120 metres. Mission cleanup clears these user markers
  and HUD effects.
- Mission HUD sprites use `scm_sprites.h` and the DS backend in
  `platform/nds/render/scriptsprites.cpp`. 0390 selects a lowercase dictionary
  under `game:/models/txd/`. 038F binds a case-insensitive texture name to one
  of 65 one-based slots (VIDPOK binds BACKCYAN to 65). Each binding keeps
  its dictionary across switches. Repeating the same name with a different
  case leaves the existing texture resident.
  0391 clears the bindings and queue. 038D and 038E queue up to 64 centred
  640×480 quads per tick on the top screen. Signed dimensions mirror sprites.
  074B rotates signed corners around the centre in virtual screen space
  with DS fixed-point sine and cosine before conversion to NDC.
  03E3 selects the layer for the next quad. Both layers and the SCM fade
  share an ordered pass with separate depth steps and translucent polygon IDs.
  Native transition fades remain in front of that pass.
  After simulation the DS stages one DTXD entry per rendered frame.
  DRAW_SPRITE requests have priority over background LOAD_SPRITE reads.
  Background reads never evict textures. VBlank uploads the staged entry
  before the world texture queue. Skipped frames do not retire textures.
  The sprite cache uses at most 64 KiB of texture and palette VRAM, with
  up to 32 KiB of texels per sprite. It can evict idle bindings, retries
  failed uploads and defers retirement of textures used by submitted geometry.
  A one-shot sprite can wait up to eight ticks in the existing draw array
  for a skipped frame or a pending upload. A fresh draw of the same slot,
  a rebind or a dictionary unload cancels stale pending coordinates. New
  commands have priority when the array fills.
- Script animation requests share permanent blocks and queue up to eight extra
  DANM directories outside the native block slots. The DS host opens at most
  one per gameplay update. HAS_ANIMATION_LOADED checks directory readiness.
  REMOVE_ANIMATION cancels a pending request or closes the reader and directory.
  Referenced clip bytes survive until their last release. Missing files and
  excess requests remain unavailable.
- Four pending 0804/0829 tasks interpolate a straight slide before turning
  and playing, or wait for a named clip to finish before applying death.
  Slides bypass pathfinding and collision. 088A protects non-interruptible
  body tracks when force is disabled and optionally locks root Z.
  0822 places the view ahead of the vehicle bounding box along its forward
  axis. Original cutscenes, crane views and scripted rigs take precedence.
- `game/scriptanim.*` gives CJ and each resident script ped one body
  association plus independent upper-body and facial tracks.
  TASK_PLAY_ANIM and its non-interruptible variant acquire a clip
  from a ready block. Only active tracks allocate a player (TAG_ANIM). The
  renderer blends the pose over normal movement and skips the base samples
  at full weight. X and Y locks affect the root bone, without moving the actor.
  Looping, timed completion, hold, pause, speed and phase use the 60 Hz clock.
  A held pose stays queryable after task completion. GET_SCRIPT_TASK_STATUS
  reports 1 for a running matching animation command and 7 otherwise.
  0613 reads the normalized phase from the face, upper or body track in
  that order. Scripted seeks and phase queries retain 1/256-tick fractions.
  Only a missing association falls back to a visible CJ or NPC movement
  clip. Full-weight body poses hide locomotion. An absent clip returns zero.
  SANOPENDREAS_SCMSTYLETEST writes phase and text bounds to fat:/scmstyle.txt.
  TASK_PLAY_ANIM_SECONDARY masks the clip to
  the spine subtree (bone 2) at bind time. Only rotations blend in, preserving
  root translation and leg motion. The upper layer takes precedence for
  name queries if both layers use the same clip. Direct secondary tasks
  leave the active sequence running.
  TASK_USE_MOBILE_PHONE plays phone_in, loops phone_talk and lowers the
  arm with phone_out. Sequences wait only for the raise or lower clip.
  TASK_CHAT_WITH_CHAR faces the partner and offsets the listener by half
  a cycle. TASK_HAND_GESTURE uses endchat_01. These three tasks replace
  only keyed bone rotations in the sampled poses. START_CHAR_FACIAL_TALK
  overlays factalk last until timeout or STOP_CHAR_FACIAL_TALK.
  TASK_HANDS_UP keeps the final pose until the requested timeout.
  TASK_TOGGLE_PED_THREAT_SCANNER stores three flags per script ped.
  Ambient scans on foot select the normal or scripted flag. Seated peds
  skip ambient scans regardless of the stored in-car flag.
- TASK_FALL_AND_GET_UP and TASK_DIVE_AND_GET_UP reuse the knockdown and
  recovery states for CJ and resident NPCs on foot. The fall flag selects
  face down or face up. A dive faces the supplied XY direction, extracts
  EV_dive movement and ends face down. The requested floor timer starts
  after the clip ends. Negative durations wait for cancellation. Sequences
  and GET_SCRIPT_TASK_STATUS include the getup or getup_front animation.
- SCM TASK_JUMP uses the player launch state for CJ. Resident NPCs run
  JUMP_launch, JUMP_glide and JUMP_land in TASK_JUMP. Airborne motion uses
  ped gravity and collision with the launch height as a fallback when no
  ground is available. IS_CHAR_IN_AIR excludes launch and landing while
  task sequences wait for landing to finish. The jump flag is ignored.
  TASK_TOGGLE_DUCK (04EB) uses CJ's crouch controller or a secondary
  stance on the script actor. It preserves primary tasks and sequences.
  NPCs use WEAPON_crouch at rest and GunCrouchFwd with root motion while
  walking. Boarding and task cleanup release the stance. 062E reports
  secondary status independently of the primary task. TASK_DUCK and
  TASK_TIRED use timed PED clips. TASK_COWER
  and TASK_SCRATCH_HEAD play once. TASK_DIE uses the NPC fall state and
  TASK_DEAD seeks the final pose. Both use normal WASTED handling for CJ.
- SCM TASK_LOOK_AT_CHAR, VEHICLE, OBJECT and COORD use up to 17 independent
  look targets. The VM refreshes horizontal directions before advancing
  sequences. CLEAR_LOOK_AT, task cleanup, target removal or a timeout
  releases the look. A direct look preserves a running movement sequence.
  The DS host clamps yaw to 70 degrees either side of the actor's heading.
  05BF also tracks estimated eye height for standing, seated and prone
  actors in a shared area, with pitch limited to 35 degrees up or down.
  After pose composition, Track::turnHead rotates bone 5 and its children
  about the head pivot using fixed-point math. This preserves facial clips
  and body motion. Smooth turns remain open.
- Scripted movement uses the four pending animation slots for plain slides,
  NPC ledge climbs and swimming at a requested depth. Slides use units per second and
  turn on arrival. CJ uses the player climb state machine. NPCs probe the
  same wall, top and headroom, then interpolate up and across the ledge.
  The climb flag is ignored. Swimming requires water at the start and at
  each step. 07E1 approaches the target XY and depth at up to 2 m/s per
  component by default, with a ceiling 1.1 m below the water surface.
  It finishes when both targets are reached or water ends. 0A28 scales
  movement and stroke speed. Zero pauses travel while treading water.
  The swim block is requested asynchronously and pending poses retry.
  Player swimming uses the same Q8 multiplier (0 to 4) for horizontal and
  dive movement and moving strokes. Treading water and breath use real ticks.
  These moves have no path search. Scripted poses require a ready clip.
  0816 and 085B reuse the combat position hold. They do not set a patrol
  radius. 0856 gates scripted duck requests and manual crouching separately
  from the input switch. 09BC sets the actor centre without moving followers.
  03A3 checks the model ped type with the script type as fallback. 03FE
  sets player cash or a script ped's 16-bit death pickup amount.
- CTaskComplexSequence uses up to 24 on-demand definitions with eight tasks
  each and 17 independent actor cursors. OPEN records tasks addressed to -1
  on the issuing thread. CLOSE seals captured values and clip names. PERFORM
  starts immediately. SET_GROUP_SEQUENCE starts a separate cursor for each
  current living member, excluding the leader. CLEAR invalidates the handle while active users retain
  the definition. The last user releases it after completion or cancellation.
  Repeating sequences advance at most once per actor per VM tick. Progress
  is zero-based and returns -1 when idle. A recorded PERFORM on actor -1
  retains a closed child definition. Each actor has up to eight cursor levels.
  A child can be reused by multiple parents. Releasing the last parent drops
  its references. GET_SEQUENCE_PROGRESS_RECURSIVE returns the root and first
  child indices, with -1 for an absent child.
  0618 keeps its cursor while 0605 or 0812 waits for a requested animation
  block, an actor model or the end of an uninterruptible clip. Four pending
  slots are shared with other movement tasks. Pending requests expire after
  two seconds. 062E reports queued (0), performing (1), dormant behind
  a protected animation (2), group sequence (4), attractor (5), secondary
  animation (6) and finished (7). Vacant (3) is internal. A query for -1
  checks the sequence, the last primary order and concurrent layers.
  Timed pause and stand orders expire on the VM clock. Task cancellation
  and actor removal also invalidate the recorded primary command.
  The scheduler waits for script animations, pauses, passenger transitions
  and walk goals. Resident peds use root motion and collision to reach the
  target within 0.4 m by default. Actors without a resident model use estimated
  movement until their model is ready. 0639 and 06BA turn on-foot actors
  gradually, tracking a moving target for 0639. CJ uses the normal movement
  controller for scripted walks. An untimed walk releases CJ's controls if
  he stays within half a metre for four seconds. Sequences wait through
  turns, boarding, driving and the final walk of TASK_GO_TO_COORD_ANY_MEANS.
  Unsupported task opcodes still use metadata defaults and add no step.
- TASK_FOLLOW_PATH_NODES_TO_COORD uses `game/pedroute.h` to search at most
  64 resident nodes by link count, avoiding switched-off nodes. Each ped
  stores at most 24 node IDs. At 0.75 m it advances to the next waypoint.
  Long paths continue in sections. Missing or disconnected paths use
  direct steering with retries every 30 ticks. NPCs can take a clear
  final leg within 8 m and steer around nearby vehicle sides. 05D3
  always heads straight to its goal. Route searches perform no file I/O. GET_SCRIPT_TASK_STATUS
  checks active walks by command. Timeouts apply to standalone walks too.
  0638 suppresses voluntary root motion and persists in ActorState across
  model reloads. A missing model enters the normal actor retry queue.
  Releasing a stay resumes wandering without shortening
  separate scripted waits. Explicit walk and wander tasks replace a stay.
  0611 checks body, upper-body and facial tracks by name. CJ and NPC
  locomotion clips remain queryable under partial overlays until a
  full-weight body animation replaces the base pose.
- The VM keeps 16 character decision handles. Load, copy and assignment map
  the eight shared profiles and five additional mission profiles to
  375 weighted rows compiled by `python3 tools/scm_decisions.py` from
  `game/data/Decision/Allowed`. Regenerate `src/game/scm_decisions.inc`
  after changing those tables. 060B accepts a template, a live handle
  or -1 to restore normal reactions. Copies retain the profile. Explicit
  script event rules take priority. 0708 marks cleared stock events in
  three words per handle so clearing a profile leaves all 32 slots free
  for 0709. Copies keep their own masks. The DS scanner handles damage,
  death witnesses, approaching vehicles, nearby shots, targeting and
  hostile sightings. It also checks dislike, forced car exits, footsteps
  and poorly lit sightings. M_Steal turns towards footsteps (3/7/10 m
  depending on gait) and distant silhouettes (outdoors, 21:00–06:00,
  beyond 5 m). These are DS approximations. Profile tasks use the available DS actions, including
  group alerts, evasive steps and turning towards an event. 02E2 stores
  a clamped accuracy override including zero, separate from the default.
  Assignment retains the
  base policy and a handle for live changes. A pool of 32 weighted response
  records supports clear, add, independent copies and deletion. Four relationship
  columns and vehicle/on-foot filters select a response. Car escape,
  investigation and stealth actions use simplified movement. Other event
  types and full group decision trees remain open.
- `scm_groups.h` stores the player group at handle zero and three script
  groups. Each has one leader and seven stable member slots. The VM clears
  membership and recruitment overrides at mission cleanup and thread reset.
  On foot, hold R and tap Y facing a friendly Grove member within 6 m to
  recruit or dismiss them. Recruitment reuses the live ped and one script
  handle. Manual recruitment and 0x0956 use the smaller of the script cap
  and the CStats::FindMaxNumberOfGroupMembers tiers. Below 10 respect CJ
  cannot recruit. At 10, 60, 160, 330, 540 and 800 he can recruit two
  through seven members respectively. The greater of SCM stat 64 and ten times
  native story respect supplies the score. Mission assignments bypass
  the manual limit. 0x09DD releases ordinary recruits to make space,
  preserving mission actors and members protected by 0x087F. A positive
  0x06F0 range drops unprotected members beyond the leader's 3D radius.
  Followers walk in pairs behind CJ or a resident NPC leader. Animations, explicit
  walks, waits and reactions take priority. On foot with a group, hold R
  and tap L to toggle wait/follow. 0x0A20 and 0x0A31 lock this order.
  0x07CB lets a member ignore manual orders. A forced stop still applies.
  Hold the HUD clock or aim on foot to view the group count, limit and
  order in the instruction box. Tap it while aiming to switch orders.
  Subtitles, dialogue and active odd jobs have priority. Last-member removal
  clears a manual wait. 0x087F also protects against targeted dismissal.
  An idle recruit within 18 m who can see the NPC that hit CJ will defend
  him unless waiting or occupied. Friendly hits do not trigger retaliation.
  SANOPENDREAS_GROUPTEST exercises this response, recruitment, orders, paired
  boarding, separation, interior travel and dismissal in sanopendreas_group.txt.
- Group members within 18 m can board a stopped car or monster truck driven
  by CJ or a seated script leader. 0x0940 gates vehicle following separately
  from walking. Street cars borrow a free script handle without changing
  ownership. Door tasks share the script seat reservations, with priority
  for explicitly assigned seats. Default approaches use a minimum walk or
  run speed once facing the waypoint, before collision and vehicle pushout.
  Automatic passengers leave when the leader
  gets out and the car is slow enough. Vehicle removal clears reservations
  before the physical slot can be reused. Bikes and boats are excluded.
- 0x08F5 hides current player group members from simulation and drawing.
  0x08F6 places them near CJ. If cutscene suspension freed the world ped,
  the host retains the script handle and requests the model asynchronously
  before restoring health, rules and walk cycle. Transient tasks and seat
  reservations are not replayed.
- 0x0860 and 0x09E8 set and query the area of CJ or a script actor. CJ uses
  the streamed world area (0 to 18). Area 13 makes an entity visible across
  areas, including on the radar. Changing a script actor's area preserves
  its position, clears the previous entrance and detaches the actor if its
  seat is in an incompatible area. When CJ drives into another area, the
  vehicle and seated passengers follow if the vehicle would become hidden.
- 0x08AD associates a character with the closest DENX entrance within an XY
  radius. Its linked destination supplies the area and, for CJ, the extra
  timecycle sky colours. 0x094B and 0x094C read the source marker's eight
  name bytes, XYZ and entrance angle in degrees. Missing associations return
  zeros. Scripted arrivals disarm the door until CJ moves away. Single-ended
  entrances get a return marker at their destination. A shared interior
  routes the return trip through the branch that links to the exit marker.
  Followers inherit CJ's source marker on entry and clear it on return.
- 09E6 exposes burglary entrances with DENX flag 4096 during their opening
  hours. Explicit door overrides and the return path retain priority.
- 07A7 uses the task queue. CJ flies with the D-pad, X to climb, A to descend
  and Y to exit. NPCs hover two metres above their starting point. This uses
  existing poses and has no dedicated jetpack model or flight dynamics.
- On ARM9, 0297 clears the per-model counts (0298) and total (0806) of
  pedestrian deaths attributed to the player by the resident ped damage
  path. The total keeps growing after the first 16 distinct model IDs fill
  the table.
- 0457, 0458 and 068C read the same lock as the aiming marker. The player
  stores a resident ped slot or a script object handle. Removing the target
  clears the lock. Ambient peds qualify for 068C without a script handle.
  0A0C reads the player jetpack task. 055E and 055F raise the selected limit
  and refill that stat. 0945 reads the current armour limit.
- 06A2 converts all three vehicle velocity components from 50 Hz steps to m/s.
  06AC uses the vehicle velocity magnitude for occupants or displacement
  over the last simulation step for pedestrians, including skipped AI ticks.
  NPC door transitions report zero. 092E samples the base water mesh for
  both wave settings and returns zero when there is no water.
- 02D6 samples the actor firing flag and current XY position, ignoring the
  optional area marker. 02EE tests live projectile positions in a 3D box.
  0433 relaxes hostility checks during normal NPC scans. 0A24 disables the
  four-star trigger in REST and an approximate carrier box in Easter Basin.
- 01F9, 01FA and 09C2 share one CDarkel-style rampage state. Player
  events from peds and wrecked cars check four model IDs and the damage
  cause. The first model also accepts the ped, vehicle and bike wildcards.
  The VM keeps one interrupted inventory slot and the previous selection.
  Completion, timeout, arrest, death and mission cleanup restore the slot.
  Special damage categories, two-player scoring and the original HUD and
  sounds remain incomplete. The host displays the initial GXT message.
- 0503 uses four timed descents with a 30 m cap. Each freezes a script
  actor during descent and shares the hoist renderer without its hook.
  0237 overrides the three equipment choices for new gang spawns.
  098A adjusts hearing for civilians in the LA riot population and 099F
  changes NPC range checks. 09A8 reads a fatal critical-hit flag without
  changing the skinned model.
- 0A3D reverses one $10 transaction after a five-second stop with a scripted
  passenger of type PT_PROSTITUTE. 0A43 cancels pending boarding and
  requests an exit from the player's car. Group rides are excluded.
  Ambient invitations and the original interaction sequence remain open.
- 070E, 0724 and 08A2 use the existing scripted flight slots with a player
  target and timed damage events. 08A2 requests minimum terrain clearance.
  0841 maps zero and nonzero selections to two scripted attack variants.
  07A8 and 09E4 enable independent exterior zone checks for airborne player
  vehicles. They start disabled, share a 2.5 s cooldown and respect 0A24.
  The zones apply damage directly without simulating separate projectiles.
- 084E opts vehicles into ordinary lock selection after ped and object
  checks. 08F2 controls the vehicle-only HS lock. Disabling 084E blocks
  both. Vehicle removal clears the marker before the slot can be reused.
  0A3A compares the last static map hit from on-foot or drive-by shots
  with a resolved SCM model index. 0A3B clears it. Only negative model
  references in the packed name table can currently resolve.
- 0727 chases a moving target at up to 22 m/s with 16 m vertical separation.
  0726 follows at up to 12 m/s and 10 m separation. 07BB applies up to
  100% extra thrust or scripted speed. 0564 spins the aircraft down with
  residual horizontal momentum until contact with geometry or water.
  Outside the loaded collision window it falls back to a 25 m drop.
  0A21 tightens NPC steering. 08F3 enables one bonus on manual driver entry
  for selected taxis, emergency vehicles and police cars. Patrol cars (596–599)
  start with the bonus enabled outside cutscenes. On manual driver entry CJ
  gets a shotgun with five rounds or five more rounds for the existing
  shotgun variant. Scripted seat changes do not consume it. Releasing a
  script handle preserves the vehicle's bonus state.
- **Vigilante** (`src/game/vigilante.cpp`). Tap the mission panel while driving
  a patrol car outside an active story mission. Tap again to cancel. The job
  borrows one loaded civilian traffic driver at a time. Radar slot 14 tracks
  the suspect while slot 15 keeps the story destination. Offscreen cleanup
  and dispatch replacement skip this car. Removal invalidates the slot before
  reuse. Hold the target stationary within 9 m for two seconds to detain the
  driver. Each of 12 levels pays $100 times the level and allows four fewer
  seconds, starting at 90 s including the traffic search. The last level raises
  armour capacity to at least 150. Leaving the patrol car, losing the target
  beyond 110 m, arrest, death or timeout ends the run. YOLO keeps session
  records only. Story saves retain records and rewards, never an active chase.
- **Taxi** (`src/game/taxi.cpp`). Tap the mission panel in a Taxi (420) or
  Cabbie (438) to start or cancel. Poll for an idle civilian 12–55 m away
  twice a second. Borrow the taxi through `carUsing(1)` and use the SCM
  passenger tasks for boarding and exit. Radar slot 13 marks the customer
  in green and a loaded road node 65–180 m away in yellow. Keep coordinates
  across page changes. Stop within 9 m for pickup and 11 m for drop-off.
  After exit, pay $50 plus $1 per remaining second of the 90-second ride,
  then search again. At 50 fares, the free taxi boost works independently
  of opcode 0572. YOLO clears progress on restart.
- 0830 defines one area-local table for dynamic script balls (2995–3003,
  3100–3106). Rails reflect XY motion with damping and keep ball height fixed.
  Pockets and contacts between balls are pending.
- 0541 and 06BC share a script trace in DsHost. It checks the resident map,
  script props, vehicle boxes and actor spheres and applies damage to the
  first contact. Helicopters use a forward trace with fixed range and damage.
  058A uses two short-lived sprites when particle slots are available.
  Disabling particles suppresses visual feedback without suppressing damage.
- 09D9 and manual use share four deferred WorldEffects slots. Each stores
  a player position or a locked vehicle slot and an area. The command
  consumes matching entries once in the current area. Vehicle removal
  invalidates references. Mission cleanup resets the pool. Placement and
  vehicle attachment are simplified.
- WorldEffects retains eight explosion events for 400 ms, scoped by area.
  Script blasts use the existing damage path with a shared radius and separate
  sound and shake controls. Vehicle blasts use type 3 and player blasts type 0.
  Rendering switches leave area queries active. Sparks and birds share eight
  particle slots. Birds use a single sprite style and a four-second flight.
- Nearby actor queries adopt eligible exterior peds in pool order. The buyer
  filter reads bit 0 of the DPED model flags. Each actor can ignore one
  script object for movement and floor checks until re-enabled or removed.
  BUY_ITEM records successful purchases in a VM-local bitset indexed by shop
  row. Closing the shop keeps the bits. Reloading the VM clears them.
- The model and slot lookup in game/scm_inventory.h covers the 47 stock
  weapon.dat types for 0781 and 0782. 04B8 reads all three values from the
  requested slot. 041A reads the requested type even when unequipped.
  0114 and 017B change owned items only. Counts cap at 99,999 for the
  player and 65,535 for an NPC. The player still uses native HUD slots,
  while each script actor retains 13 compact slots across model streaming.
  Transient projectile types and the two vision devices are metadata only.
  0555 and 048F remove one or all items. 0331 advances the player reload
  timer at four times its normal rate. 0563 sets slot four's count, using
  type 28 if the slot is empty and the requested count is positive.
- 0321
  uses immediate death without a separate mesh. 0332 uses periodic effects.
  087E normally shares the body money collection check and grants one
  ammo unit. With 0A27 enabled, a resident script NPC instead places its
  selected item in the temporary pickup pool on death. Collection reclaims
  that slot. If all 32 slots are busy the body remains the fallback.
  This is independent of player respawn penalties.
  0946 plays ordinary hit reactions on the spine subtree while preserving
  locomotion and the scripted body track. A running 0A1A secondary animation
  has priority. If a directional clip is unavailable, the opening recoil
  from the resident fall supplies a short upper-body animation. Movement
  continues even if there is no memory for the overlay. Death and
  knockdowns still use full-body reactions. 09B5 uses a short idle pose
  after an NPC defeats another pedestrian. 035D enables object lock-on when
  no pedestrian is selected, using object origins and a forward cone.
- 0957 allows nearby NPCs to seek marked vehicles during cooldown. 09C4
  uses a low-health body hit approximation because models lack a tank node.
- 096A controls ambient police helicopters. At three or more stars the
  exterior pursuit can dispatch one model 497 after twelve seconds if emergency traffic,
  player visibility to police and model suppression rules permit it.
  Dispatch retries after 1.5 s when vehicle or model slots are exhausted.
  The aircraft follows CJ or his current vehicle. From 20:00 to 07:00 it
  uses a dedicated clipped searchlight, leaving four SCM lights available.
  The aircraft climbs away for four seconds when pursuit ends. Unloading
  the vehicle clears the light and delays replacement by five seconds.
  SANOPENDREAS_POLICEFLIGHTTEST records dispatch, pursuit, lighting, departure,
  scripted flight, landing, crash and wall clearance to fat:/heli.txt.
- 0879 enables CGangWars. YOLO enables it on entry, while Story relies on
  script activation or a saved unlock. 08A3 permits starts during missions,
  including native side jobs. Three player-caused casualties of the same rival
  gang (Ballas or Vagos) in one eligible info zone within 30 seconds start
  an encounter (087A). 0A03 reports fighting only, excluding the three-second
  breaks. The DS waves require one, two and three defeats respectively.
  Twice per second the host recruits nearby rivals or adds one from a streamed
  path node. Active rivals can use the same mesh loading reserve as responders.
  Only tagged deaths count. Streaming removals allow replacements, and a
  sustained lack of opponents cancels the encounter without changing ownership.
  Death, arrest, entering an interior, leaving a 100 m radius or taking over
  three minutes loses the encounter. Successful attacks transfer the zone to
  Grove for population selection, the green radar and pause overlays, and the
  live 08E2 percentage. After a three-minute cooldown the former owners can
  counterattack in a captured zone occupied by the player. A lost defence
  restores the rival. Training never transfers ownership.
  A DEBUG QUICKTEST build with SANOPENDREAS_SCMTURFTEST stages a local rival
  zone, injects the three triggering casualties and defeats each full wave
  via normal ped damage. Check fat:/turf.txt at frame 600 for mask=7,
  peak=3, captured=1 and heap=1.
  090C resolves each label once when adding it to a 512-bit info.zon mask.
  Case variants share a bit and unknown labels are ignored. Zone indices
  remain independent of regional DPED filtering. 08B3 selects one exclusive
  training zone. 090D removes both restrictions. 08AC suppresses the
  encounter ring on the radar and pause maps.
  08EA gates random gang models and new street spawns. With gangs enabled,
  0983 selects only gang members for new ambient peds. Outside gang turf
  this uses the Ballas and Grove model groups. Existing actors are retained.
  08E5 adopts the nearest eligible idle street ped within a 3D sphere.
  Script-owned peds, including active brain owners, are excluded. 046D
  counts living followers of a script group leader.
- 0x08E7 suspends markers and new transitions without cancelling an active fade.
  0x098E matches names case-insensitively and 0x09B4 selects a single nearest
  marker. The unused DENX float holds a writable 16-bit flag word after
  loading. Reset restores the original IPL flags. Enabled (16384) shares
  the 0x07FB access overrides. Saves retain overrides for the first 512
  records. DisableFoot (128) and DisableExit (2048) block activation on foot.
  FoodDate (512) skips the door animation and group admission. Burglary
  (4096) gates house access. Other bits are stored for future consumers.
- 0x0864 toggles WarpGroup (256) on the nearest marker in the XY radius.
  Either end of the linked transition can admit followers.
  Once the destination floor is verified, the main loop passes the source
  area to the group before fade-in, even while the VM is paused. Followers
  move with CJ, waiting members stay outside, and the return trip brings
  indoor members back even when the marker has been disabled. A failed
  preload discards the move. The indoor loop steps the admitted group and
  filters exterior actors from drawing, collisions and AI.
- Directed attitudes use a 512-byte table for 32 ped types and a 16-byte
  override per script actor. Empty entries inherit the native defaults based
  on ped.dat and the prologue. An explicit clear suppresses the matching
  default. The scanner uses these rules for friendship and hostility.
  077A/077B/077C refresh the affected actor's scan on a change. Script
  actors also scan in interiors. If the requested model is still loading,
  the streaming tick retries actor creation even without a walk task. A visible
  player explicitly hated by an NPC can trigger a response without the
  random gang roll. A changed attitude can end an acquaintance attack
  while preserving explicit mission orders and retaliation. The debug
  flag SANOPENDREAS_SCMDUCKTEST writes the walking, stance and relationship
  regression results to fat:/scmduck.txt.
  Save files omit groups and relationship overrides.
- Info zones retain the eight-byte SCM label alongside the HUD key. The DS host
  matches DPED records by index and bounds, falling back to bounds in regional
  packs. The PED loading job keeps 13 bytes per zone for resetting population,
  race, dealer and gang fields on runtime reset. Saves omit these overrides.
- The VM substitutes output and condition defaults for metadata-only commands.
  Run the host test with `--audit` to sample each executable entry independently.
  It skips the eight-byte AAA archive record. Use `node tools/scm_coverage.mjs
  sa.json audit.log` to compare the stock metadata with the local Sanny Builder
  library and list handlers, fallbacks and optional extensions as TSV. A dedicated
  handler can still be incomplete. Startup traces do not verify mission completion.
- New games start from the original `INTRO` police drop at Jefferson (2239,-1262)
  at 06:30 with $350, and spawn its BMX at (2246,-1263). The authored Johnson house
  destination advances the prologue. `INTRO1` (Big Smoke) starts at the Johnson house,
  runs the house and funeral scenes before loading the bicycle start at (970,-1108),
  and uses the script's actual bike route via East LS (1644,-1051), Idlewood (1891,-1348),
  back to Grove Street (2494,-1670). Bike destruction/death fails and permits retry;
  after completion, CJ's IPL house and its map icon unlock, as in `INTRO1_18188`.
  With scenes disabled, the CARLS entrance opens for the Big Smoke visit.
  CJ can leave or press Y inside to continue to the funeral. If the entrance
  cannot load, the prompt is available at the exterior door. The cemetery
  fade waits for collision and one placed mission BMX. DEBUG QUICKTEST with
  `SANOPENDREAS_HOUSETEST` checks the interior wait and the Y transition in
  `fat:/house.txt` (houseOK=1).
  The bicycle route still lacks the companions and pursuit.
  `QUICKTEST=1` keeps the Grove spawn for performance tests.
- **Ryder**. Walk to the marker at (2459.55, -1687.75). The native controller
  starts mission 12 in an idle VM. The original script runs through INTRO2A,
  spawning the Picador and boarding Ryder. Once the host confirms the passenger
  and player control, the controller stops this isolated script and runs the
  route with radar blips, world markers and six timed INTRO2 GXT lines.
  Visit the Idlewood barber and pizzeria in order. Press Y within 1.5 m of
  each service marker and leave through the linked door. Only that branch
  advances the objective. HIGHFAD costs $150 and switches the head texture
  preloaded by CJ's loading job. PIZHEAL costs $10, restores up to 40 health
  and resets hunger. An existing fade gets a free touch-up. If CJ cannot
  afford a service, it is free for this mission. Each purchase counts once
  per stage. The Idlewood service remains available at the stock chair if
  BARB or the actor cannot load. SANOPENDREAS_CAMPAIGNTEST logs the barber
  handle, payment, control and heap checks before and after the Y press.
  Return to the Picador and drive home. Shop scenes, the remaining
  conversation and full free-roam shopping menus are pending.
  Death, arrest, loss of the actor or vehicle and script startup failure restore
  control and clear mission targets. The marker returns after 180 vblanks.
  The return awards three story respect points, enables the shop entrances
  and reveals Sweet's marker. Mission 13 is pending. Story respect is derived
  from completed stages (0, 1, 2, 5) on load and contributes to the recruitment cap.
- `SET_PLAYER_CONTROL` (0x01B4) selects live or neutral gameplay input.
  Script button queries, pause, scene skipping and the simulation still run.
  09E7 reads this master switch. WorldRules stores separate action gates for vehicle
  entry/exit, duck, jump, fire, weapon cycling and sprint, plus unlimited stamina.
  Mission cleanup and VM reset restore defaults. Player action dispatch checks each
  gate separately so shared buttons still work for other actions (X and R + X).
  Input polling preserves press edges in frameDown for 08D0 after simulation steps
  consume down. 056A remembers an actual scene skip until the next scene or reset.
  03EE checks control, player state, scene and teleport transitions. 04AD samples
  exterior water at the feet or inside the occupied vehicle. 0965 checks
  CJ's swim action and NPC immersion (over 1 m on foot), excluding dead,
  frozen, attached and seated NPCs from automatic detection.
  Script-owned cars are exempt from distance removal until released.
- SCM 06FF scans CJ and resident peds in the current area, excluding the
  queried actor. 0819 uses the streamed floor under the feet and returns
  zero without a hit. 089F reads the script ped type. 0966 follows CJ's
  surface stroke, dive, underwater, ascent and initial entry states. 07E1
  reports its active stroke for both CJ and NPCs. Other NPCs use depth
  and speed estimates. Idle and out of water both return zero.
- 083C applies a ground impulse with drag or launches an on-foot actor via
  existing fall physics. Each component is limited to 200 m/s. 083D reads
  the last collision-corrected displacement divided by the step duration,
  or vehicle velocity for seated actors. 083E rotates the rendered body
  around its origin. Navigation and collision still only use yaw.
- 08C7 reuses the single-actor teleport path. 0972 and 09BC convert the
  body centre to feet using the model's bind-pose lift. CJ waits for the
  collision window without requiring a floor at the target height. NPCs
  discard old movement and path state. Seated actors move with their
  vehicle using its origin, including ambient cars without a script handle.
  0972 brings eligible on-foot followers in the same area into formation.
  09BC leaves followers behind. Ordinary physics resumes after placement.
  0889 reports the body centre or the vehicle origin when seated.
- SCM 0519 locks vehicle motion independently of the collision request.
  Freezing clears linear and angular motion, driver inputs and wheel spin.
  A repeated toggle with the same value leaves the car alone. Scripts can
  still place it explicitly. Frozen road vehicles retain their requested
  height while the model streams. During vehicle contacts the free body
  takes the full separation and velocity correction. Both bodies retain
  damage and contact reporting. Pending collision loads, disabled collision,
  direct playback and linked vehicles remain excluded from pair response.
  SANOPENDREAS_FREEZETEST checks both pool orders, impact, placement and release
  in fat:/freeze.txt.
- SCM 0587/0588 toggle collision loading for vehicles and characters.
  0574/0575 freeze and skip loading, then re-enable loading on release.
  04F0/04F1 report loading independently of explicit freezes. CJ uses his
  teleport wait, including re-enabling collision before the first gather.
  Script NPCs and vehicles use the local gather within 14 m. A vehicle with
  resident ground can finish early. Outside that radius they share one
  collision-only DWLD search with a 16-bit ticket per owner. Points within
  one metre on all three axes share a ticket. Remote scans use collision
  radii and the same 14 m reach in XYZ. Other destinations retry in their
  update until the cursor becomes free. Scene loads take priority, then
  entity scans alternate with 04E4. Each scan uses the same 12-model limit
  and 120-step budget as scene prefetch. It rechecks residency before
  completion and retries evicted records within that budget. Scans without
  owners stop after three updates. The live physics window stays on CJ.
  Under pressure the request can reclaim speculative collision records
  outside the near list. To obtain contiguous memory it can also displace
  one display list per attempt. The visible fallback excludes pinned
  models and SURFACE, FRONT and TERMINAL geometry.
  Holds end on completion, cancellation, leaving the active area or
  after 240 entity updates including queue time. Moving an entity through
  SCM restarts its request at the new position. These flags leave physical
  collision enabled.
- CRestart (`src/game/scm_restart.h`) holds up to ten hospital and ten police
  points per VM. 016C/016D register points with a minimum cities-unlocked
  stat (181). The selected destination is captured when arrest or death
  starts so mission cleanup during the banner cannot change it. Priority
  is a one-shot override (016E, cancelled by 01F6), the current mission
  point (09FF, keeps heading), a matching extra radius (08DF/08E0), then
  the nearest eligible point in XY. Built-in coordinates cover native
  starts without SCM registrations. 00D8 and thread shutdown clear the
  mission point. Full VM reload clears all registrations and overrides.
  08DD/08DE toggle the death/arrest fines and inventory loss independently.
  0970 enters the normal death flow. 0974 restores health and breath and
  clears the wanted level and recovery banner without charging or moving CJ.
  These runtime settings are outside the save format.
- The garage loading job reads the last 4 KiB of each of 20 stock text
  IPLs under `game:/data/maps`, one file per slice. The DS host stores up
  to 56 oriented garage volumes in eighths of a metre, including duplicate
  names. The local pack has 52 records, 11 initially of type 5. Custom
  IPLs outside that list or with earlier grge sections need loader changes.
  SCM controls activation, type, target vehicle, price and door commands.
  Vehicle updates move shutters over 48 scaled ticks. Both endpoint queries
  are false in transit. Stock shutters are matched to the nearest IPL volume.
  The renderer raises their matrices and hides them at full travel. Collision
  clears at three quarters, and only threshold changes invalidate caches.
  Vehicles crossing a bay edge and pedestrians at the threshold interrupt
  closing. Mission bays track the assigned vehicle and close once it is
  parked inside and CJ leaves. Unmapped models retain logical door motion.
  Six automatic tuning bays use their IPL names while the original type
  is active and no delivery target is assigned. BODLAWN, MODGLAS, VECMOD
  and MDSSFSE use TransFender stock. MODLAST serves lowriders at Loco Low
  Co. and MDS1SFS serves tuners at Wheel Arch Angels. The latter takes
  precedence over its type 5 respray classification. The Temple shutter
  has an explicit association because the adjacent spray bay is closer.
  Stop fully inside an open bay to browse. `veh::Workshop` filters CARMOD1,
  CARMOD2 or CARMOD3 by model into at most 40 unique parts without changing
  the script shop. The upper camera orbits the held car. Tap or use up/down
  to preview, left/right to page, A to select or buy and B to back out.
  Leave the bay before starting another visit. A local snapshot tracks the
  last paid configuration independently of SCM 096B. Paint colours cost
  $150 and paintjobs $500 on DS. Parts use the effective SCM price. The
  DEBUG QUICKTEST flag SANOPENDREAS_SCMWORKSHOPTEST writes `workshop.txt` after
  testing affordability, preview rollback, purchases and re-entry at MODGLAS.
  Automatic respray doors open within 24 m. Active resprays appear
  on the radar, pause maps and legends using radar_spray and LG_34.
  Stop with all four vehicle corners in the bay. The door closes, the vehicle
  holds still for 60 ticks and eligibility is rechecked before charging. Service
  costs $100 once per visit for damage, engine failure, burst tyres or wanted
  stars, subject to SCM free flags and target restrictions. Bicycles, remote
  vehicles, police and emergency models are refused. Repair uses veh::repair.
  Paint comes from DVEH colour pairs unless locked. CWanted::Suspend makes
  the old stars flash for 20 seconds. Another offence restores the old chaos
  as a lower bound on the new total. The first 0A15 read consumes the event
  before the next vehicle update.
  Hideouts open within 15 m, subject to script locks and nearby unsold
  properties. CJ's home (cjsafe) needs no purchase. One parked player-owned
  car or bike per stock hideout is kept as a snapshot. The pool slot is
  released behind the closed door and restored when approaching an empty
  bay. Script-owned cars are excluded. SANOPENDREAS_SCMGARAGETEST checks the
  Idlewood transaction, parole, mission delivery, storage, re-entry and
  obstruction in fat:/scmgarage.txt using an isolated test card with slot
  8 empty. The final line should contain checks=11 and heap=1.
- SCM 04D8 controls drowning for CJ and script peds. CJ shares his diving
  breath meter with driving. Script peds get ten seconds of air and then
  lose 3 HP per quarter second (cause 53). Dry or protected samples reset
  their timer. Exterior checks sample the water mesh at 4 Hz for script
  peds and driven vehicles, using estimated heights of 1.6 m on foot and
  a head point transformed from the seat when seated. 039C protects the
  cabin and engine. 02BF tests the rotated hull bottom independently.
  Flooded cars release ambient drivers and eligible seated script actors
  unless their orders forbid leaving. Nearby swimmers probe eight directions
  twice per second for shore and require a shallow collision floor to land.
  This is a local search, so swimmers can remain offshore at steep banks.
  03AB selects the reduced CAutomobile collision health loss divisor
  (6 for the player vehicle, 12 for other vehicles). Visible component
  thresholds are independent of this flag. EntityRules reuses
  type-specific bits so each mask still fits in 16 bits.
- SCM 0674 and 0771 are intentional DS compatibility handlers. They consume
  the model and text or design operands without storing plate state.
  Vehicle rendering uses the baked model only, with no custom plate quads.
- 0327, 053E, 073E and 09C0 sample loaded ambient vehicles in the current
  area using the VM random stream. Model -1 accepts any model. Searches
  exclude wrecks, hidden, player-owned and mission-owned vehicles. A miss
  returns -1. No-save searches reuse a borrowed handle until release or
  vehicle removal, independently of temporary passenger ride handles.
  0327 and 0763 set script ownership. Mission cleanup releases that ownership.
  08EC uses the IDE class index. 0969 reads model flag 0x8 and 096E/096F
  read handling flags 0x02000000/0x04000000. 09E1 uses the loaded model
  or reads its cached DVEH handling record by model ID.
- 03C5 queues one random parked car through the generator pool. Removal or
  mission cleanup frees its slot. 0810 picks the in-box generator nearest
  the box centre, then tries resident open road nodes if no generator fits.
  The DS graph lacks a parking flag. A miss returns three zeroes.
- 014B and 09E2 share 64 parked vehicle generator slots. 09E2 skips
  the plate label before returning the handle. Model -1 uses the local
  traffic population. 014C sets a successful spawn count (101 unlimited).
  Every 32 vblanks the host can create one car within 6–38 m of CJ.
  Removal releases the generator and starts a random delay interpreted
  as milliseconds. Forced generators reserve one free slot instead of two.
  Colour overrides and lock/alarm chances apply per spawn. An armed alarm
  pulses the horn for 15 seconds when the player takes the driver's seat.
- 0A17 updates generator ownership for current and future cars. The
  first manual entry into an unowned generated car reports 15 base points
  if a live cop is within 14 m and police attention is enabled. Immediate
  detection raises a clean player to the one-star preset of 70.
  This flag is independent of the player-owned streaming exemption.
  09D4 suspends chaos for an estimated 20 seconds. A new crime restores
  it during this window. Explicit wanted changes cancel the suspension.
- 0397 arms the parked alarm or toggles an emergency vehicle's roof
  lights and siren. 0338 hides the vehicle and its lights and
  shadow, preserving physics. 02CA requires a placed, visible, ready
  model and tests its bounding sphere against the camera frustum.
- SCM 0606 replaces one rectangular path load request. CPathFind marks
  intersecting regions as mission-required in the PC streaming pass. On DS,
  the path reader prioritises matching road and pedestrian cells in the
  existing 5 by 5 window after the centre cells. 0607 clears the request.
  Neither changes road access. 03AF pauses automatic sector updates, driving
  prediction, draw-generated model requests and background population and
  traffic spawns. Cutscenes, explicit model pins and destination requests
  still run. Collision queries continue to protect the current player.
- Run `python3 tools/scm_world_data.py` from the repository root to regenerate
  the tag coordinates and vehicle bounds from the local PC files. 0703
  clears an area with 0 and marks it finished with 1 as used by SWEET1.
  The VM also accepts values from 2 to 100 for existing percentage scripts.
  0702 computes the fraction of completed tags in the rectangle. 08E1
  counts completed tags across all 100 IPL positions until the VM resets. 07A6 compares squared 3D distances against
  the 100 IPL positions quantized to 1/8 m, including completed tags.
  07E4 uses
  vehicle bounds, negative SCM model references into DWLD collision headers,
  or estimated pedestrian dimensions. Unknown models return a zero box.
  038A uses world-aligned boxes for script vehicles and approximate sizes for
  actors and objects. 0500 compares the current clothing model in a body slot.
  0293 reports the classic controller layout.
- 0506 selects optional car parts for one matching spawn. 08E6 controls
  landing gear travel on planes. 0923 gates a distant sky flyby.
  04A2 and 0726 share the helicopter controller with police pursuit.
  It probes resident collision above and along the next flight segment.
  A blocking wall slows forward travel while the helicopter climbs.
  This local response cannot plan a route around unloaded geometry.
  The ARM9 routines vehHeliRange2 and vehHeliAdvance in heli_motion.S
  use Q12 displacements, the hardware square root and a Q16 step fraction.
- SCM 06D7 enables or disables new ambient trains. A loading job reads
  the four track loops (15,624 bytes in the current pack). The generator
  checks up to 32 nodes per frame near the player and leaves two vehicle
  slots free. A locomotive approaches with one coach when capacity allows.
  Main-loop trains stop at stations and accelerate back to 14 m/s.
  Taking the controls ends automatic driving. Disabling generation leaves
  existing trains alone. Script and debug spawns bypass this switch.
- SCM 06D9/06DA and 07BD/07BE delete or release script-owned trains,
  including linked coaches. 06DE returns the last instantiated coach or
  the engine alone. 09E3 uses signed travel along the loop. 0A45 scales
  drag while coasting. 09CF, 0A06 and 0A07 use six verified station
  indices from the stock 926-node main loop and the unlocked cities stat
  (181) for missions. Alternate loops have no marked stations. The speed
  limit on approach follows a 3 m/s² braking curve, with a 120 tick stop.
  0981 reads a latched derailment flag. Above 22 m/s, four consecutive
  steps with estimated lateral acceleration above 6 m/s² trigger a slide
  along each carriage's tangent. Roll and slide decay independently.
  Nearby cars use ground height when available. This is a bounded DS
  simulation without independent bogie or coupler physics. 07C7 restores
  the full consist to the rails and clears the flag.
- SCM 02D3/02DB steer boats toward XY with a default speed of 10 m/s
  and a configurable 0–20 m/s limit. Heading error and remaining distance
  reduce the target speed. Near boats use propeller physics, distant boats
  advance on water with bounded yaw and acceleration. 02D4 cancels travel
  and cuts power. 0323 locks the hull during steering and pair collisions
  without discarding the destination. DEBUG QUICKTEST SANOPENDREAS_SCMSWIMTEST
  writes boat, swimming and cabin checks to scmswim.txt at frame 375.
  DEBUG QUICKTEST with `SANOPENDREAS_SCMRAILBOATTEST` writes train handles,
  station access, boat displacement and heap health to `scmrailboat.txt`.
- 06D8 uses the 16 model sequences from the local PC game. Automatic
  assembly keeps two vehicle slots free after spawning the locomotive.
  078A can allocate a missing valid coach on demand. A full pool or model
  cache can still shorten a train. 06DC assigns signed speed immediately
  and 06DD sets the cruise target. Script speeds are in metres per second.
  Commands on a coach resolve its locomotive. Coaches advance after the
  head in the same tick. Coupler offsets use model bounds with a 19 m
  fallback while streaming. Bogie positions determine the centre and axes.
  The ARM9 routines vehRailSegment and vehRailLerp in train_track.S search
  the distance table and interpolate packed eighth-metre coordinates.
  SANOPENDREAS_SCMWORLDOPSTEST logs spacing and handles. SANOPENDREAS_SCMTRAINTEST
  in a DEBUG QUICKTEST SD build records braking, departure, slow and fast
  curves, rerailing, reverse travel and pool exhaustion in scmtrain.txt.
- SCM 06E2 and 07C9 track up to eight concurrent walks to script props.
  The VM checks area, timeout and arrival before advancing task sequences.
  06E2 follows moving objects in three axes, checks sight on arrival and
  turns the actor towards the object. Both 06E2 and 074C use the resident
  path graph and vehicle avoidance. 07C9 starts 070A at a 1.2 m horizontal
  distance. The player can pick up a nearby object but does not auto-walk.
  070A and 09A0 use independent hand slots on the existing prop links.
  0737 checks both, excluding ordinary attachments. 070B and 09A1 release
  the requested slot, optionally throwing forward at a fixed speed.
  08E9 and 0866 use a 3D nearest search over the 16 script props in the
  current or shared area. Held and disappearing objects are excluded.
  09A2 disables collision and scales the rendered prop down over 400 ms
  before deleting it. 0984 returns the script model token, including
  negative SCM model references.
- SCM 0179, 023B and 0897 use recorded body contacts and scaled local
  prop bounds from resident COL. A 1 m cube is used until COL arrives.
  `contact_geometry.h` tests a pedestrian capsule or all 15 separating
  axes of oriented vehicle and prop boxes. The box test uses Q12 rotations
  and Q8 world-space distances. 0179 uses the occupied
  vehicle for riders. 023B excludes occupants. Disabled collisions and
  ignored pairs are filtered before reading contacts. 04E7 samples water
  at the prop origin.
  059F and 05A8 report linear velocity and speed in metres per second.
  05A1, 05A2 and 05A6 use world angular rates in degrees per second.
  Dynamic props rotate on all three axes until rest. 05A3 checks static
  or frozen state and excludes attachments. DEBUG QUICKTEST with
  SANOPENDREAS_SCMCARRYTEST logs pickup, throw, rotation and removal to
  `scmcarry.txt`.
- SCM 0788, 0789, 078B and 0796–0799 share three helicopter or prop ropes.
  The fourth slot is reserved for the player crane (079D, 079E, 07F9,
  07FA, exit 079F). Each hook is a parent in the attachment graph.
  The closest eligible script car or prop within 2.5 m attaches to it.
  08A5 and 0916 set eligibility bits, which clear on handle deletion.
  If no marked load is in range, scripted ropes and helicopter magnets
  can take a visible, unattached script pedestrian on foot within 1 m of
  the hook at upper-body height. 078B returns actor, car, object and 0798
  swaps the first two outputs. Unused outputs are -1. backend/hoist.S
  advances a damped Q12 pendulum and compares squared pickup distances.
  The vertical projection preserves rope length. Teleports reset swing.
  Released cars and props inherit hook velocity, with an 800 ms delay
  before the next pickup.
  All four cranes currently operate relative to the player. The D-pad
  moves the hook horizontally. Primary raises, secondary lowers and jump
  releases, subject to 0898. A script camera overrides the hook view.
  070A records an optional animation and attaches a prop using a fixed
  hand offset in actor space. DEBUG QUICKTEST with SANOPENDREAS_SCMHOISTTEST
  logs the winch, tow truck, forklift and heap checks to `scmhoist.txt`
  at frame 600 (all nine checks = 511).
- L + Up/Down raises or lowers the Leviathan winch, Towtruck arm or
  Forklift forks. L + X toggles the load. The manual magnet requires
  an unoccupied non-mission car near the hook. The Forklift takes loose
  or explicitly liftable script props near the forks. Back the Towtruck
  up to a stationary car or a 403/514/515 tractor to a trailer before
  coupling. Leaving the driver seat releases manual loads. L + Up/Down
  also moves the Dumper, Packer, Dozer and Andromada components.
- SCM 0683 and 0939 compose local vehicle offsets and rotations with car or
  prop poses. Vehicle links use a third bit mask in the attachment walk,
  sharing cycle checks and cleanup with props and actors. 0684 releases
  with a bounded impulse and optional yaw from its direction in vehicle
  space. 0893 uses collision bounds to place a hitch and limits drawbar
  yaw to 75 degrees either side of the cab. Towtruck arm travel raises
  the front of the towed car. 07AB and 07AC check the specific pair. 0686 tests any active
  vehicle link. Linked vehicles skip independent
  placement and physics. They inherit the towing vehicle's velocity.
  096D returns the fitted upgrade model or -1 for an empty or invalid slot.
- SCM 06B1–06B7, 06BF and 06C1 use four searchlights with rotating handles.
  Fixed and vehicle-mounted sources share a tapered beam test and an
  eight-quad translucent DS mesh. 06C1 takes the target radius first.
  Sweeps and tracking move the aim point at a constant speed in metres per
  second. A zero speed snaps to the target. 06B7 and 06C0 test the
  actor or vehicle origin. 07A9 sets the comparison flag and returns the first
  matching light or -1. 0941 clips the mesh and detection depth to one
  centreline hit against resident collision. 0A02 draws an eight-triangle
  spot aligned to the surface. 06CA uses the tower basis and bulb position
  and rotates the housing and bulb. 06C4 radar markers retain a 16-bit
  light handle. Removing the source car releases the light. Removing
  its target holds the last aim point. DEBUG QUICKTEST with
  `SANOPENDREAS_SCMLINKSTEST` logs coupling and beam lifetime to `scmlinks.txt`.
- 04D2, 070F and 0710 share the helicopter target slots and cleanup paths.
  Fixed-wing orders bank into turns. 0710 uses target velocity to predict
  the approach, reduces speed near the target and turns around slow targets.
  Terrain clearance uses resident collision, then water or the last surface
  sample (initially sea level). A forward segment and roof probe raise
  the nose and limit travel at a wall. Unloaded obstacles are not visible.
  Point orders release control within 3 m horizontally and vertically.
  0742 requests 10–35 m/s on autopilot. Horizontal speed changes by up to
  +6 or -9 m/s per second. Unpiloted physics uses throttle as thrust.
  0745 clears stale contacts and angular velocity, levels the aircraft,
  retracts the gear and starts the engine at a minimum of 25 m/s.
  08E6 changes the gear target. 091F returns travel from 0 (down) to 1
  (up) over 90 simulation ticks. Reversals start at the current position.
  Shared wheels translate into the fuselage and lose contact at half travel.
  Separate gear struts, dedicated wheels and middle wheel meshes move in model space
  and hide at full retraction. Wheels baked into body geometry cannot move
  separately. After a failed plane model load, retries can reclaim map
  memory using the same policy as dispatched vehicles.
  DEBUG QUICKTEST with SANOPENDREAS_SCMPLANETEST writes scmplane.txt after
  400 frames. Its ten checks cover airborne start, intermediate and final
  gear positions, throttle changes, banking, waypoint and follow orders,
  manual gear control, low-speed descent and a belly landing (mask 1023).
- 0594 applies a script alpha value immediately. Zero skips the vehicle
  draw. Each compiled part stores one offset and original opacity per
  material plus a terminator after the GX command payload. A translucent
  draw scales those values to DS alpha and restores the shared list once
  FIFO DMA completes. Separate lights and shadows only honor full hiding.
  08A4/098D set and read normalized travel. The misc_a frame translates
  on the Forklift and rotates on the Dumper, Packer, Dozer, Towtruck and
  Andromada. Other models retain the value without visual movement.
  0988 reports the applied carcols paint index or -1 for an unmodified car.
- 04D0 locks helicopter heading in degrees and 04D1 resumes gradual turns
  toward the target. 04DF suppresses scripted banking and damps manual
  pitch and roll. 0853 sets the horizontal arrival radius. 0743 approaches
  within the specified height band and slows its descent near touchdown.
  0780 tracks the target with 8 m horizontal separation and the midpoint
  of the requested height range. Initial placement preserves flight poses.
  01F3 checks wheel and supporting body contacts, including roof landings.
  Its downward probe uses the world Z extent of the rotated model box.
  Missing collision data is insufficient evidence of flight. DEBUG QUICKTEST with
  `SANOPENDREAS_SCMBEAMSTEST` logs clipping, heading and landing to `scmbeams.txt`.
  0858 turns a mounted player relative to the parent at 180 degrees per
  second. 0861 checks completion while the mount is still active.
- SCM 00AF changes the current vehicle mission. 06E1 can also board
  a script driver, supply a target car, speed and traffic style, and
  participate in task sequences. DsHost::carMission dispatches the named
  eCarMission values 0–68. Neither command carries coordinates or a
  recording ID. Coordinate and parking orders reuse the active destination
  or sample the supplied target car. Parking aligns at the final stop.
  Recording mode resumes an existing track. Road missions use local
  pursuit, intercept and formation steering. Actor pursuit tracks the
  target driver, the current passenger task target or CJ. Aircraft use
  the existing Flight controller for points, headings, follow, view,
  landing, pursuit, departure and crash orders. Boats use approach and
  orbit steering. These are DS approximations. Aircraft combat, parking
  manoeuvres and boat behaviour do not reproduce the full PC simulation.
  Incompatible vehicle types and unresolved required targets are rejected.
  04BD adjusts following speed for pairs of marked vehicles. Desired
  spacing is 8 m plus half a second of travel. A stop takes precedence.
  072C controls police bike spawns and active pursuit. The HPV1000 leads
  moving targets, slows in turns and closes to 5.5 m. On severe bike impacts the next
  script update ejects unprotected riders. 08C6 treats nonzero stay modes
  as protected, including mode 3 used in heist4. CJ uses the moving bailout
  even after an abrupt stop. NPC riders inherit velocity and roll before
  getting up. Driver and passenger protection are checked separately.
- 04C0 queues up to eight roadblock lines. Every 12 frames the vehicle
  streamer can place one parked police vehicle within 40 m. Lines at
  least 11 m long support a pair spaced 6 m apart. Each can deploy an
  officer when the model and a ped slot are available. At three stars or
  higher a driving pursuit can also place a single roadblock on the road
  ahead when no scripted lines are queued. 04C1 changes the generation so the next
  update removes unclaimed vehicles. Player and script ownership survive.
  A DEBUG QUICKTEST build with `SANOPENDREAS_SCMTRAFFICMODSTEST` logs driver,
  distance, speed, roadblock count and heap status in `scmtrafficmods.txt`.
- Run `python3 tools/scm_car_mods.py` to regenerate `scm_car_mods.inc`
  from vehicles.ide, veh_mods.ide, carmods.dat and the gta3.img directory.
  06EC reads per-model counts of numbered paintjob TXDs from the generated
  table without scanning the archive at runtime. The current data has
  194 upgrades and 77 compatible models. 06E5/06E6 query the first matching
  part and slot. Negative SCM references resolve through the used-object
  names, including NTO_B_S in steal2. The generated pair table links both
  sides of skirts and bonnet vents. 06E9/06EA/06EB pin and poll the
  actual display lists, including the paired model. Installed upgrades
  keep their own references. The 16-entry cache loads one small DMDL or
  remap dictionary per vehicle update and drops unused lists. 06E7/06E8
  install and remove compatible parts, returning a car/slot handle on
  installation. DS uses untextured lit upgrade meshes, vehicle dummies,
  replacement bumpers and spinning wheels within 24 m when GX has room.
  The local pack contains 193 of 194 DMDLs. The missing spl_c_u_b uses
  spl_a_u_b on the Uranus. Hydraulic and stereo slots have no visible mesh.
  06ED and 0988 select and report a valid paint index. The local pack
  supplies 36 numbered 128x128 remaps on 13 models. Shared vehicle lists
  keep texture and palette offsets in the alpha metadata. Patch them
  between draws after DMA completion. Base paint remains visible while
  the texture is pending. 096B/096C preserve parts, body colours, remap,
  hydraulics and charge on live script vehicles. SANOPENDREAS_SCMTUNINGTEST
  exercises Elegy parts and remap release/restore, followed by the garage
  regression. Check scmtuning.txt (9) and scmgarage.txt (11) with heap=1.
  Nitrous adds a third to
  positive acceleration above 2.5 m/s at full player throttle or above 25%
  AI throttle. 09E9 grants a non-player vehicle at least 60 boost ticks.
  0572 gives Taxi and Cabbie free boost while preserving installed charge.
  0216 draws an amber roof glow when vehicle lighting is available.
- 07FF and 0803 share upgrade slot 9 with model 1087. 07F5 maps four
  normalized wheel levels (FL, RL, FR, RR) to up to 255/1024 m of extra
  ray length in CAutomobile suspension and wheel rendering. 09FE lowers
  all wheels to neutral without uninstalling the part. 096B/096C include
  wheel levels. Cars with hydraulic geometry or factory hydraulics spawn
  equipped unless handling explicitly forbids the part. L + D-pad selects
  an axle, a side or a single corner on diagonals. L + R extends all four
  wheels and triggers one hop with both axles supported. Release returns
  to the scripted targets. L alone remains the horn. The ARM9 routine
  vehHydraulicStep in hydraulics.S advances each wheel by up to 32 units
  per step (85 for a hop) and reports raised and moving wheels.
  SANOPENDREAS_HYDRAULICTEST drives a Voodoo through these controls and checks
  forced skidmarks, hop height and heap integrity in fat:/hydro.txt.
  07EE requests skidmarks on moving ground contacts including sideways
  movement. Drift marks and forced marks leave the audio slip test alone. 081D inhibits normal engine restarts.
  088B scales air drag by 0–8 in Q8 steps. Scripted kinematic movement and
  recording playback do not simulate all these forces.
- 0A11/0A12 store the third and fourth palette indices per vehicle. Models
  with extra paint markers patch their shared display lists on colour changes.
  The DS asset format supplies only the first two factory colours. Extra
  indices default to zero. The cyan marker occurs on Camper, Cement and
  Squalo. The magenta fourth marker still needs a matching model test.
- SCM vehicle checks use one fixed slot per script car. 03CC/03CE measure
  elapsed time inside a 3D radius from a saved position. Crossing the
  radius starts a new interval. 018F requires 0190 and more than 2000 ms
  continuously upside down. 072F has independent recovery triggers for
  displacement, inversion and water. 02BF checks the rotated hull against
  the exterior water surface. Recovery considers up to eight loaded road
  nodes within 60 m, checks nearby traffic, the player and available wall
  collision, then restores the vehicle upright with zero velocity. Failed
  attempts retry after one second. For displacement checks lasting at
  least two seconds, halfway through the interval a stalled local script
  driver can try reversing for 550 ms after testing the rear corridor for
  walls, CJ and vehicles. Recovery clears the temporary action and replans
  the next leg. Frozen vehicles, recordings and wrecks
  cannot be moved by recovery. Handle release and mission cleanup clear
  the checks.
- SCM 05F1–05F4 use a persistent escort trip for a seated mission driver.
  Each script update projects the desired position onto the target's
  right and forward axes (4 m sideways or nominally 10 m fore/aft).
  Rear spacing grows with speed. Lateral error shortens look-ahead.
  Tracking uses the live goal near the target and resident road links
  beyond 24 m (04E0 overrides this). Searches are limited to one per
  500 ms per driver. A stationary blocker may trigger a short lateral
  waypoint after testing both sides for nearby vehicles and walls.
  A blocked route can still require waiting. Releasing or wrecking the
  lead car, hiding it or changing to an incompatible area ends the trip.
- SCM 00A8 reuses the 05D2 road task for an existing script driver.
  048B seeds a per-car generator for subsequent junction choices and
  invalidates both cached links and steering lookahead. Single exits do not
  consume random choices. Unseeded cars keep the population RNG.
  0423 scales AI wheel grip in fixed point (0–8) during full physics.
  Distant AI approximates grip by scaling acceleration and braking,
  with turn rate scaling capped at twice normal. 039F uses
  the same heading convention as SET_CAR_HEADING. 04BA sets signed
  forward velocity in both physics and public state (±250 m/s limit).
  0221 applies brakes after pedal decoding to avoid engaging reverse.
- SCM vehicle access (020A/09B3) is checked at selection and again while
  approaching or opening a door. Warps bypass the check. Modes 0/1 allow
  entry, 3 excludes only the player, and 2/4/5/7 block normal entry.
  Mode 4 also blocks normal player exit. Mode 6 shuts the side doors but
  allows subsequent entry. Only 0/1/7 allow collision damage to side doors.
  Explicit scripted damage and vehicle body damage remain independent.
- Vehicle lamp priority is global blackout (0A37), per-vehicle override
  (067F), manual state (0919), then engine and time of day. Clearing a
  forced mode restores the previous manual state. Brake lights remain
  independent of the headlights. Blackout also suppresses brake glows and
  emergency beacons. Wrecks and BMX bikes cannot light their lamps.
- SCM door and panel indices map to the vehicle model's component slots in
  `DsHost`. Individual repairs clear the selected damage accumulator and
  reset the corresponding hinge or windscreen sound state. Removed doors
  count as fully open and ignore angle changes until repaired. 095E maps
  CarDoorState 0–4 to intact, loose, damaged, damaged and loose, or
  missing. The freeDoors mask is independent of vehicle access locks.
  Travel and body tilt move loose hinges until the door shuts. Repairs,
  removal and ordinary closure clear the bit. Script tyre selectors 0–3 use FL/RL/FR/RR, 4–5 map to
  paired bike contacts and 6 selects all four (any burst for queries).
  The latter three mappings still need verification against stock scripts.
- SCM 07DE checks DFF availability. A resumable loading job reads up to
  12 DVEH records per step and checks the DSPK directory. It then reads
  32 vehicles.ide lines per step for the class and frequency. Each four-byte
  index entry holds the model ID, subtype, archive bit, class and a seven-bit
  frequency. Stock IDs use direct lookup with a scan for reordered records.
  Ped and negative SCM object names use pack lookups on demand. 09CC
  compares the model stored on a live script object, including negative IDs.
- SCM 0247 records up to 16 distinct requests with a bit per owning thread.
  The VM starts at most one acquisition per tick and retries busy pools in
  rotation. 0249, thread termination, mission cleanup and reset release
  ownership. The last owner drops the reference. 038B yields the caller
  while the normal loaders advance. Failed reads and requests still pending
  after 180 service ticks leave the queue. Excess requests cannot reserve
  a slot. None of these cases forces a successful 0248 result.
  0248 checks residency. 0488 checks model registration independently of
  both residency and archive presence. The PC handler at 0x48AC93 in the
  local modded backup tests the pointer in CModelInfo::ms_modelInfoPtrs
  (0xA9B0C8). DS uses the ped and vehicle indices, DWLD bindings for negative
  SCM names, and DIDS entries for positive object IDs. CJ is registered and
  resident without a single DFF.
- The native world post-pass writes optional `data/world.dids` v2 from
  staged IDEs and DWLD names. Regenerate just that index with
  `build/world_gx nitrofs --ids-only` and verify it with
  `python3 tools/tests/world_ids_check.py nitrofs`. The four-byte IDE entries
  store a one-based DWLD index and a truncated name hash, or a reference
  to a loose name. The DS caches 16 recent lookups. Positive object IDs
  require this file. Negative SCM names still work without it. World
  requests enter the regular visibility queue even outside the frustum.
  Up to four loose DMDLs can be held in STREAM, read in 2 KiB chunks per
  model per tick. They are source blobs, independent of texture uploads.
- 081E–0820 and 0A01 use IDE types independently of physics. The Skimmer
  counts as a plane. Fake aircraft and monster trucks have separate types.
  SCM 09B2 builds the appropriate loaded-car group on demand from four DS
  model slots, the current two-hour population row and local gang strengths.
  Only ready street models participate. Boats have their own group and
  cutscene variants are excluded. Normal-only accepts classes 0, 1, 2 and 8.
  The VM samples IDE frequencies with its 15-bit RNG. Suppressed models and
  unreferenced cache entries eligible for eviction consume a draw and trigger
  a retry, up to ten draws total. An empty group consumes no RNG. Empty or
  exhausted selections write -1 for both model and class. See
  [CLoadedCarGroup](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/LoadedCarGroup.cpp)
  and [CStreaming](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Streaming.cpp).
- SCM vehicle queries use the live vehicle model, physics class, forward vector,
  colours and up axis. The player can occupy ambient vehicles without script
  handles. NPCs use the passenger seat through door closure. Fire detection
  follows the damage threshold and fire protection check before an explosion.
  DISPLAY_CAR_NAMES feeds the existing vehicle name fade state machine.
- SET_MINIGAME_IN_PROGRESS assigns help text to the calling thread until
  disabled, terminated or reset. Other threads can still query its state and
  0A44 lets them print or clear help. 0494 reads the raw D-pad as the left
  stick and maps touch around (128, 96) to the right stick, with down positive.
  STORE_CLOCK and RESTORE_CLOCK preserve the calendar, weekday and seconds
  without rewinding the elapsed game minutes used for pickup timers.
- `sd:/sanopendreas_missions.dat` (autosave slot 0) and `sd:/sanopendreas_slot1.dat`..`sanopendreas_slot8.dat`
  (pause-menu slots 1..8) store a CRC32-checksummed version-13 snapshot (mission progress, haircut,
  cash, player position/heading/area, clock, health/armour, wanted level, all 13 weapon
  slots + equipped slot, up to 256 non-zero SCM global words, 182 pickup flags and 70 stunt jump flags) with
  backwards-compatible v2 through v12 reading. Later records include fitness,
  territory, parked vehicles and tuning. PC free roam writes v14 for custom outfits,
  debt or ammunition over 32767. The extended record contains a v13-shaped
  prefix with version 14, 18 pairs of clothing keys, 13 unsigned ammo
  counters, a presence flag and a final CRC. ARM9 reads the common fields
  and continues to write v13. The DS backend owns SD/FAT paths.
  Pause-menu Save and Load screens call
  `missions::saveSlot(slot)` / `missions::loadSlot(slot)` directly.
  Saving during Ryder records a restart point near the marker with pre-mission
  door flags. No active actors or threads are serialized. Outside Ryder the
  mission flag at byte offset `0x0664` has priority. Remaining slots take
  non-zero words in ascending offset order, skipping the two SCM header words.
  Older v4 records containing the header remain readable. Unsaved words reset
  to zero before the campaign globals above are restored. The record does not contain script stacks,
  instruction pointers or the full set of active world entities.

- **Special actors**. `0x023C` binds the ten SPECIAL slots (IDE IDs
  290..299) to named models and textures in the main pack. Keep the IDE
  metadata for the actor. The cache key includes the assigned name so a
  later mission can reuse the same slot. LOAD_SPECIAL_CHARACTER starts an
  asynchronous request and holds one reference per slot. If the pool is full,
  the population can release a cache-only reference. 0x023D retries unavailable
  slots and checks STATE_READY. 0x0296, mission cleanup and save loads release
  the slot reference without invalidating live actors. A missing asset still
  leaves the readiness condition false.
- **Intro commands**. Script NPCs remember named walk cycles from animgrp.dat
  and optional health caps across delayed spawns. SET_NEXT_DESIRED_MOVE_STATE
  stores a per-thread override consumed by the next driver or passenger entry
  task. Sequences retain this value on each task. Radar friendliness overlays
  green on the stored colour. SET_RADIO_CHANNEL maps zero-based stations to
  the current car, with User Tracks treated as off. Visible damage protection
  prevents new collision panel damage while preserving health changes.
  09D2 enables short unarmed assaults by wandering gang members on nearby
  civilians. The staggered scan reuses the existing ped pool and leaves
  scripted actors and conversations alone. The DS allows 15 seconds at
  startup and 20–40 seconds between incidents. Attacks and ambient gunfire
  mark the offender for 15 seconds without adding stars to CJ. Switching
  ambient crime off clears these marks independently of 09B6.
- **SCM scene streaming**. 04E4 queues an asynchronous XY collision request.
  Repeated requests for the same point share a scan. A new point replaces
  the previous collision request. 03CB and 0A0B serialize scene loads and
  suspend only the calling thread until its ticket clears. Skip, thread
  cleanup and area resets cancel pending scene waits. The old directional
  hint remains available for trip skips.
  `src/game/scene_search.h` reads the target sector and eight neighbours
  directly from DWLD, one batch of up to 32 placements per world update.
  The current area, IPL mask, placement edits and detail settings apply.
  The 12 closest distinct model bounds are ranked in XYZ for scenes and
  XY for collision. 0A0B also considers a point 32 m along the heading.
  Scene jobs take priority over collision-only jobs. Each service step
  requests at most one collision record and adds up to two model requests
  to the regular streaming queue. After three unsuccessful attempts a
  collision record is left to the local gather on arrival. Once the collision
  pass ends, 24 updates without a new high in ready models release the
  waiting script. The absolute limit is 120 service steps. The live sector
  window and collision list follow the player. On arrival within 48 m during
  the next 30 updates, a long teleport retains matching ready model slots
  and referenced textures even when the load reached its time limit.
  This warms a bounded set of assets and cannot guarantee full residency.
- **Recorded vehicles**. `src/game/carrec.h` reads VER2 directory entries
  from `game:/data/paths/carrec.img` in batches of 16. Each service step reads
  at most one 2 KiB data sector. The 16 slots share a 96 KiB allocation cap,
  with a 32 KiB limit per clip. The local archive contains 426 paths.
  The parser checks timestamps and position bounds and strips sector padding.
  07C0 coalesces duplicate requests. New requests join the running directory
  scan and wrap once if needed. Clips wait for budget and retry failed
  allocations after 15 service ticks. A request needs a free slot.
  07C1 reports readiness. 05EB can queue a start for a requested clip
  before it loads. The vehicle retains the ID, pause state and speed until
  frame zero is applied. 060E reports active playback only. Stop, removal
  and vehicle deletion cancel queued starts. Removing an active clip defers
  the free until all vehicles using it have stopped.
  One track per script vehicle interpolates 32-byte RRR frames using elapsed
  game milliseconds. 0706 skips by signed XY distance. Speeds are clamped to
  ±16. Normal playback owns position, orientation, velocity and wheel travel.
  Pausing keeps the assignment. 0519 freezes the car and its playback clock
  independently of pause. Direct playback skips physics and pair collisions.
  AI playback instead feeds a short look-ahead target to the
  existing script driver on eligible mission vehicles. The recording clock
  still determines the end of the route. Direct playback applies recorded
  steering, signed throttle, braking and handbrake state at each sample.
  Pause clears the analog inputs and applies the handbrake. Removal,
  mission cleanup and VM reset release tracks. SANOPENDREAS_CARRECTEST checks
  queued starts, cancellation, controls, pause, freeze, skip, looping and
  release in fat:/sanopendreas_carrec.txt.
- 04DD reads armour and 0851 applies direct script damage with optional
  armour absorption. 093B preserves locomotion on nonfatal bullet hits.
  0982 keeps dead passengers seated until detached or the car is destroyed.
  0770 halves the lock score for eligible priority targets. 074E limits
  damage and profile alerts by radius and count. The nearest eligible
  allies and respected types are notified first. Frozen, seated and passive
  actors are skipped. Alerts do not propagate recursively.
  09B6 lets ambient officers spot and pursue marked NPCs on foot even
  when 01F7 excludes CJ. Withdrawing the mark stops that pursuit. The
  officer needs 45 ticks of uninterrupted contact within 1.45 m and
  clear sight. Ambient suspects raise their hands for ten seconds before
  resuming their routine. Script suspects use the 0741 state above. 09A7 adds
  periodic steering drift on foot. 04E3 times a small pitch/speed variation
  on CJ's ambient replies because the DS bank lacks mood-specific variants.
- ScriptPed owns an ActorState for armour, sense range, visibility, retention
  and retirement. The live ped borrows it while bound. 035F absorbs damage
  before health. 060F overrides sight and hearing for one actor or the current
  script pool. 0337 hides the model independently of group disappearance.
  036A checks seat reservations, vehicle status and area before clearing
  the previous task, route and gaze. A driver can warp into a new vehicle
  before the model finishes uploading. 034F releases group membership
  and removes seated or offscreen actors immediately. Visible actors fade over
  500 ms. The renderer temporarily patches up to eight material alpha words
  and restores them after synchronous FIFO DMA. 01C5 exempts a ped from
  mission cleanup until explicit removal or runtime reset. 042B clears
  ambient pedestrians in a normalized XYZ box in the current area.
- 06A8 tracks a moving offset in the target actor's heading frame and supports
  task sequences. 07B3 uses single-file following for allocator 1 and the
  existing paired formation otherwise. These are DS approximations.
- 02A7 keeps a long-range marker and world ring together. The radar uses
  the generic marker for the supplied sprite ID. Mission threads and the
  declared mission flag hide both displays. Mission cleanup keeps contacts.
- 0840 assigns a vehicle area for rendering, radar, boarding and collision.
  Script vehicles start in the current area. Area changes clear old contacts,
  refresh collision requests and carry seated passengers and a local player
  driver along. Incompatible boarding attempts are cancelled. Interior updates
  stream and place vehicles and resume physics once nearby collision is ready.
  Street traffic stays outside.
  0825 sets the physics rotor speed and its visual value. 06DB removes all
  train pool entries via veh::remove. 06ED approximates remaps with carcols
  pairs and restores the original colours for -1 or 3.
- 04E0 sets the distance for switching from local road waypoints to direct
  steering. At each waypoint the driver chooses a loaded forward
  link that reduces destination distance. Dead ends use direct steering.
- 0350 suppresses actor root motion during attack, flight, hit and dive
  reactions. Stationary actors can turn without blending into a run.
  Explicit walking tasks still move the actor. 0961 retains a living script
  actor through one mission cleanup. It does not retain mission vehicles,
  shared task sequences or animation resources.
- 0466 and 0714 choose narrower or wider offsets on loaded road links,
  including ambient traffic. Policy changes invalidate the script driver's
  current road leg. 073B permits passing on the opposite side when an
  avoidance style detects a slower vehicle and the adjacent corridor is
  clear. It no longer mirrors every link. 0428 filters links and recovery
  nodes by city and prevents a direct fallback across the boundary.
  The DS graph has centre lines without per-lane direction metadata.
  Direct point-to-point steering does not consult lane preferences.
- **Script drivers**. The host reserves the left front seat separately
  from the three passenger indices. TASK_ENTER_CAR_AS_DRIVER uses the same
  door stages as passenger entry. Driver creation and warps seat the actor
  immediately. Before allocating an actor, 0129/0560 reject vehicles with
  an existing driver or a pending driver reservation. The actor inherits
  the vehicle area. Failed seating removes the new actor and returns zero.
  An instant driver warp claims a borrowed car once the seat is assigned.
  GET_DRIVER_OF_CAR returns the seated actor or CJ.
  TASK_GO_TO_COORD_ANY_MEANS uses a specified car or the current driver's car.
  For trips over 18 m it can select the nearest available script car,
  monster truck, quad or bike within 15 m, excluding player-owned cars and pending driver
  reservations, locked or hidden cars and cars in other areas. Passengers
  finish exiting before walking. NPCs without a suitable car walk to the
  destination. CJ only supports the on-foot case of 0603.
  02C1, 03D3, 04D3 and 06F8 query up to the 16th nearest open vehicle
  node in resident road cells within 160 m. Ranking uses 3D distance with
  rank one as nearest. Missing nodes return false and zero coordinates.
  Heading follows the first usable loaded link, defaulting to zero.
  05D6/05D7 and 0754/0755 build separate point and patrol paths of up to
  eight points. Each thread owns its point builder until flush or thread
  exit. Other threads and snapshots held by active followers and recorded
  sequences survive a flush. Patrols keep a separate shared builder.
  Plain route snapshots use 100 bytes. Only patrols store
  the additional 384 bytes of animation and block names. Actors and
  recorded tasks share snapshots until a builder changes. Eight followers can advance one leg per tick. 05D8 and 0817
  support one-way, return, back-and-forth and loop modes (0–3). Patrols
  can play a named animation at each stop. 06BB and 07E7 reuse driver
  boarding and trip control for each leg. An explicit waypoint height must
  match the driven vehicle within 4 m to avoid advancing on another deck.
  07E7 and 05D1 preserve drive
  mode and traffic style separately. An explicit car takes precedence,
  then the current car, then a matching available script vehicle within
  15 m when a model is requested. 07E7 keeps the selected car across legs.
  For 00A7, 02C2, 0704 and drive tasks, vehicle.cpp uses traffic steering
  and gap checks. Normal, accurate and racing modes use local road links
  outside 18 m unless 04E0 specifies another cutoff. Straightline skips
  road links. The final XY steering thresholds are 2 m for normal and
  straightline, 0.6 m for accurate and 3 m for racing. Racing also reduces
  slowdown on approach and through bends. These are brake thresholds,
  not guaranteed final positions. SANOPENDREAS_SCMDRIVEMODETEST logs the
  approaches, wandering and idle state in drive.txt with DEBUG QUICKTEST.
  Script drivers keep their own ped and never join ambient traffic recycling.
  Within collision range they use normal controls. Farther out they move
  kinematically. 00AD limits target speed to the lower of the request and
  the DS cap of 20 m/s. A zero limit suspends progress checks. Nearby cars
  taper throttle as they approach an explicit speed limit. 00AE adjusts
  following speed by closing rate, clearance and driving style. The ARM9
  trafficTarget routine respects cruise limits even in the crawl band.
  Mode 6 also checks for pedestrians ahead. Scripted trips use local
  steering. Signal handling applies to ambient drivers.
  TASK_CAR_DRIVE_WANDER (05D2) joins a loaded road segment within 72 m,
  preferring a target ahead. It uses lane offsets and chooses another link
  at each node. If the graph is unavailable it brakes and retries every
  500 ms. CAR_SET_IDLE (00A9) cancels script trips and recording playback,
  leaving the script driver seated.
  After six seconds without 0.5 m of progress, wandering drivers retry
  with a fresh nearby segment. An explicit drive ends with the actor seated.
  An any-means trip stops about 5 m short, exits and walks to the target.
- 01EC doubles effective mass for vehicle pairs and breakable props.
  03AB reduces collision health loss. Qualifying panel hits accumulate and detachment
  resets the hinge and door sound state. 03F4 also gates ambient tyre
  bursts. 053F protects against new flats and still allows repairs.
  Grounded flats add rolling drag and front flats pull the steering
  towards the damaged side. 081D cuts the engine before physics and
  prevents traffic following from restoring cruise speed.
- 03ED suppresses rollover health loss outside player control. Removing
  protection wakes the vehicle. 09F6 controls
  whether a seated script actor tries to exit a flipped car before it burns.
  When CJ takes a script driver's place, 0526 keeps a willing driver in a
  free passenger seat if possible. Other seated mission passengers try to
  leave unless marked to stay. Group rides use their own boarding rules.
- **Script movement tasks**. TASK_LOOK_ABOUT (05C9) turns the standing
  actor up to 30 degrees either side of the initial heading. SMART_FLEE_CHAR
  (05DD) updates the threat position for the existing flee AI. The host
  checks horizontal distance, timeout and handle lifetime. Off-world actors
  move directly away. FREEZE_CHAR_POSITION (04D7) suspends on-foot movement
  and NPC goal timers while script animations continue. It pauses door
  transitions and makes other pedestrians and CJ take the full separation
  distance when they bump into a frozen actor. Seated actors still
  follow the car. GET_SCRIPT_TASK_STATUS and sequence runners wait on the
  matching look, flee or driving task.
- **Moving pedestrian targets**. 05D9 and 06A8 approach a character or
  heading-relative offset. 0772 runs to a vehicle, using its local bounds
  to find a reachable stopping point when the requested radius is small.
  Arrival checks shared area, height and nearby world obstructions. 0850
  records up to eight positions per script actor in eighths of a metre,
  discarding the trail after a target jump over 16 m. 0859 chooses the
  nearer clear side, checks again every 350 ms and falls behind the leader
  in narrow spaces. Pace depends on leader speed and separation.
  Both tasks wait when close and resume when the target moves.
  Streamed actors steer via the resident pedestrian graph and vehicle
  avoidance. Retargeting preserves the current node queue between searches.
  Actors awaiting a model use logical movement without local pathfinding.
  DEBUG QUICKTEST with SANOPENDREAS_SCMFOLLOWTEST writes scmfollow.txt after
  exercising all five orders with a resident pedestrian model.
- **Escape tasks**. 05DA and 05DB sprint directly away from a point or
  a moving character. 05DC and 05DD share the ambient pedestrian route
  selector. It ranks up to 12 resident links by heading and threat direction
  and checks up to six outgoing links per candidate for dead ends. The two
  best candidates get line-of-sight checks near CJ. A blocked path or a
  threat crossing ahead can trigger a new choice every 30 simulation ticks.
  Without a usable link, the actor steers away locally. Nearby vehicle
  avoidance uses the ARM9 agentInBox filter before testing model bounds.
  Pedestrians reacting to CJ keep updating his position during flight.
  0751 uses the same movement and periodically searches for a ride within
  the requested radius. It prefers an available script vehicle, then a
  parked or slow ambient car. A temporary Ride handle reserves the car.
  An NPC ejects the traffic driver at the transition from Open to GetIn
  without charging CJ for the event. Interrupted entry resumes foot escape.
  The time limit includes approach and boarding. On foot, armed actors can
  alternate the script's firing and cooldown intervals (up to 65535 ms each).
  Seated drivers steer toward a point 25 m away from the threat.
- 0633 resolves the ride when the task starts.
  It cancels pending entry or waits for the exit animation. CJ can exit
  ambient vehicles without a script handle. A scripted exit gives the
  driver up to 180 steps to brake before the moving exit takes over.
  0648 overrides perception range for scripted walking, separate from 060F.
  09F4 removes the height penalty for pedestrian route endpoint selection.
  0A2E uses the resident pedestrian graph and an XY arrival radius of at least
  0.05 m. Task sequences and 062E follow the active command and exit stages.
- **SCM seat queries and transitions**. 01EA reads the streamed vehicle's
  passenger capacity, returning zero before the seat layout is ready. 0431
  excludes reserved seats during entry. 01E9 and 0432 count seated passengers
  through exit door closure and exclude the driver. 0811 includes pending
  entries and can borrow a temporary handle for CJ's ambient vehicle.
  0430 and queued 072B use the existing mission NPC warp path. 0362 cancels
  pending entry and places the actor on foot. 0676 reserves both seats while a
  driver or left rear passenger moves right. CAR_shuffle_RHS and its low
  variant run in place while the seat anchor interpolates between model
  dummies. The original seat remains occupied until the clip finishes.
  Actors without a resident model still switch immediately.
  05CF waits for door closure before sprinting to the supplied coordinates
  using the pedestrian route and vehicle avoidance logic. 068B cancels
  boarding and requests door exits for all seated actors, including CJ.
  Ambient drivers borrow a script actor for the exit when capacity allows.
  DEBUG QUICKTEST with SANOPENDREAS_SCMSEATSTEST writes reservations, transfer,
  group exit, takeover, bailout and escape results to fat:/scmseats.txt.
- **Script passengers**. The SCM host tracks one car handle and seat per
  mission NPC. The SCM host reserves seats for `0x05CA` during approach.
  Its timeout spans vehicle and actor streaming, walking and boarding.
  A negative timeout waits indefinitely. `0x01C8` still creates a passenger
  directly in the seat. For exterior cars and monster trucks, `peds::stepPassenger`
  walks around the body toward the moving door target, then drives
  `veh::setDoor` and its sounds from the matching left/right CAR clips.
  Get-in, close and get-out use the low variants when appropriate. While
  playing the clips, the ped uses the door origin plus animation root motion.
  The seated pose uses the model dummy. `0x05CD` reverses the transition.
  05CB allows NPCs to take slow, unlocked cars from traffic and eligible
  script drivers. The incumbent keeps the seat until the door opens.
  Existing reservations, player vehicles and protected drivers block takeover.
  0622 releases the seat immediately. Moving cars and bikes pass momentum
  to a rolling NPC using the appropriate left or right clip and a get-up
  task. CJ uses the normal moving exit. 0362 still warps without a tumble.
  OPEN_CAR_DOOR (0657) maps bonnet, boot and
  the four doors to model hinges and the vehicle sound path.
  The script sees the actor inside from the end of boarding through exit
  door closure. Cancellation, timeout and cleanup close the door and free
  the reservation. Non-car and off-world assignments remain immediate.
  Seat -1 picks the first free position. 0430 and 072B keep the previous
  seat while the target model streams and commit after seat selection.
  072A and 072B share sequence completion and task status handling.
  09C9 transforms the selected seat into world space before releasing
  the passenger. 0560 uses the VM random stream and resident civilian
  models, returning zero if the seat or the model is unavailable.
  The loader reads `ped_frontseat`
  and `ped_backseat` from the DMDL frame hierarchy. An off-centre driver
  gets a mirrored passenger seat (0) and a rear dummy adds left (1) and
  right (2) positions. For centred drivers (within 5 cm), only a rear
  dummy provides a passenger position (0). This covers up to three
  passengers, without special layouts for buses or other large vehicles.
  `0x00DB` checks the requested car for either CJ or an NPC. An off-world
  passenger can participate in the script while their model streams.
  Resident passengers use the vehicle transform and the existing ped
  polygon budget. Walking AI, separation and collision pause while seated.
  Releasing a car clears its seats. Mission cleanup deletes script peds.

## 6aa. In-game cinematics (`game/cutscene.*`)

- `cutscene::start` accepts a caller-owned, static array of at most 16 timed
  camera shots (eye, look-at, caption). The bounded timeline interpolates
  both camera vectors per frame and exposes `view()` to `renderer::draw`;
  it uses player-local GL coordinates so world-space SA positions cannot
  overflow DS geometry registers. Top-screen letterbox bars and short fades
  use `sprite2d`; bottom-screen captions use `hudfont` on the RAM framebuffer.
- While active, `main.cpp` advances the timeline but suspends player, vehicle,
  population and mission simulation. World streaming continues.
  INTRO1A and INTRO1B use authored camera and actor tracks, so collision
  loading pauses until the scene releases the player. Ambient game audio
  pauses during playback. A/B/START skips after
  a short guard period without triggering the pause menu. The normal chase
  camera, HUD and controls return automatically when the shots finish or skip.
  Skipping PROLOG1 also resets the world from interior area 14 to exterior area
  0 before streaming resumes at CJ's restored spawn; otherwise the exterior
  remains invisible after the skip.
  Big Smoke queues INTRO1A and INTRO1B before streaming the cemetery.
  Before loading each player clip, release the previous population, unused
  ped models, unreferenced animations and the old collision cache.
  Scene teardown releases CJ's slot-zero clip immediately. Retaining the outgoing
  pose for a gameplay blend would pin the 260,464-byte house clip through
  the funeral preload. The radar discards decoded tiles while keeping blips.
  A queued transition holds mission updates until the loader finishes.
  If a scene fails to load, the loader clears the chain and restores the
  previous area. On completion, skip, disabled scenes or failure, the mission
  explicitly selects exterior area 0 and starts its own arrival timeout.
  It keeps the fade until nearby models, collision and a ground hit are ready,
  then aligns the camera and attempts to spawn the BMX in the same update.
- This is a reusable scene controller, **not** the full `CCutsceneMgr` or
  an SCM VM. On a new game, `jobCutscene` places CJ in the airport interior
  (area 14) and preloads the original `PROLOG1` camera, `csplay` animation,
  cast and taxi. The airport streams one model at a time, prioritizing
  `airport_front` and `airport_int2`. Lists exceeding scratch compile in
  8 KiB chunks. While the radar is hidden, these lists can borrow unused
  radar tiles before allocating from STREAM. Radar prefetch is deferred
  and area teardown returns the tiles on both skip and normal completion.
  Natural completion returns CJ to the saved spawn, then a
  separate short black loading job changes to exterior area 0, preloads
  cast and vehicles before world and collision caches, then starts
  `PROLOG3` (~80 s). On a new game, natural completion queues the native
  police ride (~70 s) through the same loading jobs. The ride borrows
  recordings 706 and 707 from the SCM recording bank, holds at the crossing
  for 13 seconds, stages a short train and rolls CJ out in Jefferson. It
  combines car-relative views with roadside shots adapted from INTRO.
  Position, target, zoom, train shake and obstruction checks share the
  script camera helpers. The ride uses a generic driver and 24 timed
  INTRO1 GXT cues without a separate voice track. The car streams ahead using recorded
  velocity. Missing recordings or a missing patrol car restore the saved
  spawn. A skip ends the whole prologue, releases cast, cars and paths,
  and restores the saved CJ spawn, HUD, audio and population. Without the optional original
  resources, the new game falls back to PROLOG3 or starts gameplay.
- The eye/target camera tracks (up to 128 keys each) plus horizontal FOV (converted
  to 4:3 vertical FOV) and roll tracks and timed captions come from the original
  `.dat` and `.cut`; GXT captions use the original `INTRO1` mission table in
  `american.gxt`. Camera positions, FOV and roll interpolate with the original cubic
  spline handles, falling back to linear interpolation at invalid/discontinuous
  handles. Following `CCutsceneMgr::SetupCutsceneToStart` (`ms_cutsceneOffset.z += 1.f`),
  all cutscene objects (`csplay`, cast, props and vehicles) share the `+1.0 m` Z offset
  relative to the camera origin without per-ped `lift` bias, and `csplay` evaluates its
  full root track without `IDLE_stance` crossfade drift while the GL/streaming anchor
  follows the active shot target. `PROLOG1` loads the cutscene-specific `csstew`,
  `csbogman` and two `cssuitcase` instances from `models/cutscene.dspk`; `PROLOG3` plays
  Tenpenny, Hernandez and Pulaski using the smaller converted cutscene meshes
  (stock ped fallback for missing files). The loader retains the validated
  `csplay` clip until CJ takes his playback reference. During `PROLOG3`, `INTRO1A`
  and `INTRO1B`, long actor tracks use the empty radar tile pools as
  contiguous buffers, bypassing the animation cache. Normal cached loading remains available if a pool is
  busy. Actor teardown returns both buffers before radar streaming resumes.
  CJ's animation advances while the taxi
  hides him in the first two shots. His mesh is submitted from the overhead cut
  at camera key 6 to leave room for the street. The scene also uses the original `cs9mm`,
  `cshandcuff`, `csmoneystck` and `csgizmo` prop meshes. Rigid props are converted to
  skinned HAnim nodes offline, with their nameless ANPK bone tracks assigned in original
  node order. Actors outside the active camera FOV cone are not posed/submitted, leaving
  DS polygons for the scene backdrop. The original `cstaxi92` and `cscopcarla92` DFF/TXD
  models render through the vehicle model streamer with full 3D root orientation and
  the wheel meshes at their individual frame transforms. The two cars retain
  normals and up to 210 target triangles per geometry. Wheel, door and body
  animation sub-tracks are not applied. `SANOPENDREAS_CUTTEST` sets 06:30 and records
  `prolog3_street` and `prolog3_arrival` in `sanopendreas_cuttest.txt` to check that
  both shots draw map geometry before polygon RAM fills. Large interior/facade
  shells (`airport_int2`, `airport_front`) use segmented GX list compilation
  when exceeding the 128 KB scratch cap and remain eligible to draw when the camera sits
  inside their bounding sphere.
- `tools/portable/ifp.c` converts CUTS.IMG ANPK into streamed DANM. For tracks
  whose root travels farther than the older +/-32 m format, DANM v3 stores
  a per-sequence `transShift`; v2 remains readable. `make sync`
  extracts selected `.cut/.dat/.ifp` from `anim/cuts.img` and the selected
  DFF/TXD files from `models/cutscene.img`, keeping PC binaries out of git.
  SCM stages lowercase scene names on LOAD and schedules the existing loading
  jobs on START. The VM waits through the transition and playback. Missing
  scene files are logged and skipped so scripts can finish their polling loops.
  INTRO1A and INTRO1B include the scene-specific Smoke, Kendl and Sweet meshes
  and the bat, frame, chair and flower props. The flower clip maps unnamed
  tracks to the two node indices. Rebuild both `cutscene_models` and
  `cutscene_files` when upgrading older packs. INTRO2A uses area 2 and the
  scene-specific Ryder model. Run `node --test tools/tests/cutscene.test.mjs`
  after conversion to verify the local INTRO1 models, textures, clips and
  flower bone tags.
  Audio for INTRO1A, INTRO1B and INTRO2A (tracks 703–705), PROLOG1 (706)
  and PROLOG3 (708) becomes mono ADPCM in `cutscene.dsst`. The converter
  checks the OGG header and realigns offsets when the source CUTSCENE pack
  differs from `TrakLkup.dat`. Tracks start with their respective scene,
  and stop on skip/completion. Current assets occupy ~389 MB / 448 MB.
- SCM 08F0 appends up to four model/clip pairs to the next original cast
  within the existing actor and car limits. 08D1 reads the raw CUT offset
  during staging and playback. 070C and 08CB wreck a script vehicle without
  propagating blast damage. 093D alternates two collision-tested vehicle shots
  when no script rig, crane or original cutscene owns the camera.
- Remaining fidelity gaps: prop-to-hand attachments (for later cutscenes that
  use `attach`), cutscene-exclusive cop body meshes, and secondary vehicle/face
  animations are not drawn. Scripted dialogue/actions following PROLOG3 and
  INTRO1a/b are not executed by an SCM VM yet. No complete original campaign is implied.

## 6b. Streamed map (`game/world.*`)

CWorld + CStreaming + CRenderer, heavily reduced. CFileLoader runs offline (section 10): the
runtime only reads `data/world.dwld` (DWLD, `ds_formats.h`).
- **Data in RAM**: header, 8 B/model (draw distance, radius, tobj hours, seven
  detail flags and a nine-bit slot index), the WorldTxd table (name + txdp parent).
  Slot 511 means never loaded and 510 means evicted. Both map to NONE for lookups.
  Keeping the index in ModelLite saves two bytes per model and preserves reload counts.
  Model names are read (36 B) when a model loads.
- **Sector window**: 50 m sectors within `fogView + 40` m of the current sector's centre
  (re-evaluated only when the player crosses a sector edge, <= 2 sector reads/frame, innermost
  rings first). Instances are 40 B (DWLD v6 area, v7 area and IPL mask), rotation rows pre-converted to GL axes on load;
  each sector keeps a bounding sphere. Only a genuine jump by more than a window radius
  discards the obsolete model/texture cache. Crossing a sector while STREAM memory is tight
  never clears the whole world: old slots are evicted gradually, and smaller DMDLs can still
  load even if the largest free block is below 64 KB.
- **Scan** (in `draw`, ~1.7 ms for ~700 instances): sector sphere vs range/frustum, then per
  instance: tobj hour, distance (`d - radius < view && d < drawDist + radius`), linked HD/LOD
  switch at 100 m (linked HD can draw up to the switch even when its IDE draw distance is
  shorter; LOD remains a fallback until the HD actually draws), sphere vs frustum
  (fixed point, 1/16 m), slot state. ARM9 projects range-checked sector and instance
  centers with signed halfword DSP instructions. `worldNextVisibleSector` walks the
  occupied nonempty sectors in order, using a stride of one for normal scans and
  four for predictive scans. It checks distance and the 40 m close-range exemption
  before projecting the sector sphere. Sector deltas are bounded by
  0x4000 and instance deltas by 0x6000 before the squared distance calculation.
  `worldInstanceTest` in `world_math.S` combines the hour, range, linked draw
  distance and coarse frustum checks in ITCM. It squares only the smaller of
  the view reach and model reach, then applies the same plane tests as
  `worldInFrustum`. It returns UINT32_MAX for rejection or
  squared distance with bit 31 set for off-screen candidates. Cached and moving
  scans still evaluate linked model readiness against the live slot table.
  The sector iterator in `world_visibility.S` calls this test until the next
  surviving instance, returning its address and tagged distance in r0/r1.
  The filter excludes moving gates, counts hidden details and optionally
  skips resident slots for prefetch. Garage door position checks stay in C++.
  The same file computes the admission key and sort band and maintains the
  bounded visible array, retaining the earlier candidate on equal scores.
  `world_prefetch.S` projects Q4 motion for the turn-around margin, future
  distance and travel corridor. Its slot iterator counts reads on the way
  to each pending load. The caller counts that load after processing it.
  Each camera axis occupies four halfwords
  so the first two components load as one word. Shifted model centers use 32-bit
  products because their offsets can exceed the signed halfword range.
  `worldSphereCenter` accumulates each transformed model offset in 64 bits
  and negates GL Z before shifting to the SA Y coordinate.
  When the visible array is full, its least important
  entry is replaced instead of discarding subsequently scanned nearby instances. Not-loaded
  models in the camera frustum go to an 8-entry nearest-first want list.
  A linked LOD gets a 48 m penalty if its HD drew at the same position last
  frame inside the switch distance, or if the center is within 48 m and HD
  is still needed and has not failed. Other linked LODs move up by up to
  32 m without overtaking foreground requests inside 32 m. Beyond the
  switch, resident HD stays eligible until the LOD is ready. A new distant
  HD load starts only if the LOD failed. Drawn instances and those
  visible within 64 m are protected from LRU. The off-screen margin is 40 m.
- **Driving lookahead**: the sector center leads the vehicle by 0.6 s (35 m cap).
  Steering biases the model search toward the turn. Outside the first 32 m,
  approaching models get priority based on their projected surface distance.
  Behind a moving vehicle the off-screen protection radius shrinks to 24 m.
  The model predictor checks one quarter of the loaded sectors
  per eligible frame from a camera projected 1.5 times that distance ahead.
  It reuses the normal time, detail, frustum and LOD filters. Visible requests
  run first. With over 850 us left in the streaming budget, the predictor can
  look up one model or read up to 4 KiB from an existing prediction. A single
  DMDL or cached GX record of at most 24 KiB can occupy the scratch tail. It takes no world slot,
  texture VRAM or list space until the regular queue requests the model.
  On a hit the slot takes ownership and resumes reading from the cached byte
  count. Predictions expire on stop,
  reversal, suspension, read failure or after 36 frames. The GX builder can
  discard an unused prediction to reclaim scratch space.
- **Visibility cache**: the first scan of a new view uses the direct ITCM path.
  A repeated view builds an ordered list of up to 384 instance pointers with squared
  distance and the coarse frustum result (3 KiB on DS). Overflow uses a full scan
  until the view changes. The key compares eye coordinates at 1/16 m, all nine Q12
  basis components, view distance, hour and detail filter. Preloads bypass reuse.
  Sector loads and frees invalidate the view before storage changes, including area
  transitions. Each replay rechecks linked model readiness, tighter bounds, stream
  requests, LRU activity, previous-frame visibility and priority.
- **Urban detail**: `dbg::opts.worldWires` and `worldClutter` default off (overhead
  wire-only models and decorative clutter). Interactive props such as cartons,
  wooden boxes and bins remain enabled with clutter off. `worldPoles` defaults on for
  telegraph poles. REND exposes all three toggles and the skipped-instance counts.
  Filtering happens before model requests, and switching a category off releases
  cached model lists and texture references on the next update; unreferenced
  textures remain in the VRAM LRU cache until space is needed. The collision
  near list rebuilds on a toggle and ignores hidden props so they cannot block CJ invisibly; sector
  placements and collision data on disk are unchanged. Names with mixed geometry
  (`scumwires`, `induswire`, `lawnwires`) and structural fences/pylons stay visible.
  In DS SD DEBUG `-O2` A/B runs at a fixed camera, turning off seven wire
  instances in San Fierro reduced map draw from ~9.3 ms to ~8.0 ms and
  resident lists from 516 to 435 KB; in Ganton one filtered wire had no
  measurable effect, while clutter saved ~0.17 ms and poles ~0.24 ms
  additional map draw time in their respective phases. Both scenes stayed
  at ~30 FPS: hardware polygon limits and changing peds/traffic complicate
  comparisons, so these are indicative per-frame timings, not an FPS gain.
- **Model streaming** (`world::update`, ~3 ms budget, 2 starts/frame, including the
  short post-suspend boost): driving allows one start and 1.5 ms by default.
  With pending requests and less than 14 ms spent on 3D, the driving budget
  grows by the unused portion of that time, up to 3 ms before adjustments.
  Exterior gameplay uses the last rendered CPU time to budget visible work.
  Below 30 ms a repeated view without travel lead can borrow up to 750 us,
  or up to 1500 us if collision triangles covered missing ground. A repeated
  display frame or a CPU time above 32 ms limits ordinary work to 1.5 ms.
  The post-suspend boost, interiors and scripted camera hints keep their own
  budgets. Nearby ready slots get three ticks of protection in a steady view.
  While driving with missing near collision, one in four updates with queued
  requests may start a new model. Existing jobs keep progressing.
  Prediction yields to missing collision, temporary ground, and slow frames.
  A repeated frame can advance an existing prediction. New predictions use
  a fresh draw and favour the travel direction beyond 12 m of lead.
  `startLoad` allocates the source in STREAM or the scratch tail for a cached list or a priority road,
  then reads at most two 16 KiB chunks per update in nearest-visible
  order (READING -> LOADING); a finished read is parsed in that frame only if the budget allows,
  otherwise it stays pending for the next update. Parsing starts with the highest-priority
  completed read. It then queues textures, found in the model TXD
  or its txdp parents
  (4-entry TXD directory cache). At most eight DMDLs may be reading or waiting for textures; each update
  reads up to two queued textures in nearest-visible-instance order. Reads, uploads
  and cancellations maintain a staged byte count so empty VBlanks skip the texture table.
  RAM staging targets 32 KiB and uploads target 24 KiB per VBlank. Each allows one
  oversized texture alone to ensure progress. Failed allocations can defer a load.
  `world::vblank` preserves slot order and rechecks VCOUNT after eviction before
  retrying. Uploads start only while `video::textureUploadWindow()` (VCOUNT 192..201: libnds maps the
  banks to LCD during the copy, the 3D engine starts the next frame at ~214; the rest waits a
  vblank), evicting unreferenced textures LRU over `WORLD_TEX_VRAM` (or stale model slots when
  all texture entries are referenced), and records
  TEXIMAGE_PARAM (+repeat) / PLTT_BASE. Once all textures are in, `compile()` builds one GX list
  or `prepareGx()` expands a precomputed one.
- **Offline display lists**. Native Make builds run the C++17 post-pass in `tools/world_gx.cpp`
  after the normal converters. `make -j4 world-gx` regenerates just `data/world.dgx` in
  `ASSET_OUT` (default `nitrofs`). Regenerate it whenever the DWLD or model packs change.
  The standalone asset CLI and browser can still supply a complete game without this file.
  `ASSETS=0` uses the existing files. The post-pass keeps 2 MiB below the asset cap and
  considers frequently placed exterior models first. Skinned meshes, unresolved textures,
  more than 12 textures, and records or expanded lists over 16 KiB use the DMDL path.
  The host computes frame transforms, bounds, triangle strips, UV repeat origins, lighting
  colours and GX commands. Time-of-day lighting and texture placement remain dynamic.
  DGXL v2 has a 12-byte disk index entry per DWLD model. Each record stores bounds,
  scale, door flag, triangle count, texture names and dimensions, patch offsets, a local
  dictionary of FIFO words, packed indices and a model-seeded checksum. Each packed word
  contains four 8-bit, three 10-bit or two 16-bit indices, depending on dictionary size.
  In `world_gx.S`, `worldGxChecksum` reads eight words at a time and folds each rotate
  into the XOR. `worldExpandGx` validates all indices in each full group before loading
  dictionary words and writing them together. The scalar tail ignores padding. Output goes
  to the resident list or the existing scratch and segmented DMA path. For texture lookup,
  `worldTextureIndex` scans four hashes per group and checks dictionary ID and slot state
  in order on a candidate hit. The loader patches texture and palette
  addresses after upload. Missing entries use DMDL. A bad record disables new cache lookups
  for the session and releases the failed slot for retry. The DEBUG HUD marker reports
  completed and rejected cached lists. Run `python tools/tests/world_gx_check.py nitrofs`
  to decode each cached list and compare its triangles with the source DMDLs.
- World model slots use 72 bytes each. File offsets, size, read progress
  and texture dictionary ID share storage with the bounds computed after
  parsing or the retry threshold after failure. The DS table uses 13,824
  bytes for 192 slots. This changes only runtime memory. `world_slots.S`
  selects free slots, pending reads, complete reads, queued textures and
  eviction candidates. Equal priorities preserve table order. Eviction
  protects the last submitted view and recently used nearby models while
  the view is steady.
- **compile()**: walks atomics rather than unique geometries (shared meshes may be instanced
  more than once), bakes each atomic's parented DFF frame transform into the display-list
  vertices (a 128-entry per-atomic position cache avoids transforming shared triangle vertices
  repeatedly). Each 8-byte entry holds packed GX XY, Z and a vertex index
  (1 KiB of entries plus 24 bytes of context on the stack). The ARM9
  routine `gxCachedLitVertex` forwards hits directly to `gxLitVertex`.
  Only positions are shared. Each corner supplies its own lighting and UV.
  The compiler resets tags on each atomic and resume, keeping the previous
  GX vertex in the job for short vertex commands. The bounds pass determines a single
  scale before caching. Each miss transforms at full precision before the
  final shift. Index 65535 is reserved for an empty entry because DMDL
  stores the vertex count in 16 bits.
  The active job caches the last frame index, matrix and translation-only flag
  across yields and passes. The first local transform copies directly from DMDL.
  `platform/nds/backend/world_math.S` implements parent composition, vertex
  transforms, triangle strip matching, UV scaling and the bounded camera
  frustum test. The UV gather returns both signed minima. After checking
  that adjacent triangles share a repeat origin, the compiler packs three
  or four coordinates in place, reusing the U array. C++
  checks the geometry and camera offsets at compile time. The vertex and
  frustum routines run from ITCM. Each ancestor transforms the four rows
  in place using signed 64-bit ARM9 dot products. Each row retains its
  original XYZ until all three outputs are computed.
  The ARM9 ITCM helper skips rotation for exact identity rotations. Other transforms
  use SMULL/SMLAL with one Q12 shift per axis after the signed 64-bit sum.
  The list buffer remains in SCRATCH/STREAM for DMA.
  Map and vehicle lists start with a full VTX_16. When one coordinate
  repeats, VTX_XY, VTX_XZ or VTX_YZ transmits only the other two. For three
  changed coordinates the encoder uses VTX_10 when all three are multiples
  of 64 in GX units, then tries VTX_DIFF for signed deltas in [-512, 511].
  Both preserve the exact position. All other cases use VTX_16. The last
  position survives compiler yields and split DMA transfers within a list.
  Map, vehicle and skinned vertices share the ITCM encoder `gxSkinEncode`.
  Each state stores packed XY and zero-extended Z in eight bytes. Z starts
  at 65536 to force a complete first vertex. `gx_lit.S` packs the optional
  UV, lighting and position together. Vehicles always emit a normal. Map
  vertices emit ambient colour and the constant normal only on a colour
  change. Each map compile job remembers colour, polygon alpha and the pinned
  texture entry across material boundaries and DMA blocks. The first material
  always establishes polygon and texture state, including an untextured start.
  The group needs at most one new command header. A capacity failure
  leaves the list data and last colour untouched and marks the list invalid.
  Power-of-two texture sizes allow masking to the whole repeat origin even
  for negative UVs. ARM9 SMULWB/SMULWT scale both signed coordinates
  of an aligned UV pair using material scales derived from the texture
  dimensions and DMDL exponent (0..12). The high product avoids overflow
  before converting to 12.4 texels.
  Model-wide s16 positions (scale 2^e folded into the instance matrix), per
  material POLY_ATTR (alpha, cull back, fog, light0) + texture registers. Adjacent
  triangles within one material start a strip when their shared edge runs in
  opposite directions and both faces use the same UV repeat origin.
  `worldStripNext` checks the alternating directed edge against each following
  face. A match with the same repeat origin emits just the new vertex. The
  strip stops at a mismatch, a chunk limit or the next compile budget check.
  The compiler preserves face order, winding and polygon accounting. Other faces
  use triangle lists. Both paths use TEXCOORD (shifted per triangle by whole repeats so 12.4 texcoords stay in range) and the
  lighting trick: vertex colour (prelit * material colour) as AMBIENT + constant NORMAL with
  diffuse/specular/emission 0 -> GE outputs prelit * light0, light0 = world light per frame (no
  per-vertex CPU pass for the time of day). Emitted only when the colour changes.
  White material or vertex colour preserves the other RGB555 input directly. VertexState::emitPrelit checks
  capacity once for the whole vertex, including a possible additional command
  header and the second VTX_16 argument. ~2.5 KB/model.
  One active job holds the builder, bounds and material cursors across frames. It checks
  the remaining streaming budget every 64 vertices during bounds calculation and every
  16 face groups during emission. Final storage checks the budget before each
  copy and cache flush of up to 4 KiB. It reserves 24 to 120 us depending
  on the size of the next copy. The deadline is soft because allocation and
  eviction times vary. The next streaming step resumes an interrupted
  copy before file reads so other models can use the builder sooner.
  After the HUD, `world::finishFrame()` can resume an unfinished GX list for
  up to 3 ms without file I/O. It starts only before scanline 136 and targets
  line 144, leaving 48 lines before VBlank for completion and the GX flush.
  The buffer reserves the high end of SCRATCH across frames, leaving the low end available
  to scoped allocations. Up to two aligned reservations (model source and
  list builder) can coexist. Releasing either keeps the lower live bound
  intact. Oversized buffers fall back to STREAM. Slot eviction cancels the job.
  The compiler frees the source before allocating the final STREAM list. If fragmented,
  it can chain blocks of up to 4 KiB and send consecutive DMA transfers to the GX FIFO.
  Partial lists count against the list budget and stay in LOADING until
  the last flush. Cancellation releases the entire partial list. A commit
  can evict at most two LRU slots across all frames. Failed source allocations defer retries for
  up to eight frames unless a large enough block becomes available. The eight
  retry entries match full model IDs and replace the oldest on overflow.
  Separately, failed model slots normally wait 120 frames before a retry.
  With active travel prediction, visible road surfaces within 64 m of the
  camera can retry after 16 frames. A free block of at least 1 KiB and
  enough total free STREAM space allow a segmented GX list attempt even
  when the full request exceeds the largest free block.
  Sector instances, nearby model reads, texture staging and optional actor
  requests share a limit of three stale slot evictions per streaming step.
  Normal LRU eviction also preserves ready slots used by the most recent map
  draw across skipped renders. Simulation ticks alone cannot age out that view.
  Critical collision, script and cutscene allocations may still evict visible
  slots. Once stale slots run out, prefer a list whose release can satisfy the
  request in one eviction, with the usual distance and surface priority as
  tie breakers. TLSF counts the payload and free physical neighbours. Chained
  lists are checked per block outside the airport scene with borrowed tiles.
  Models with negative queue priority can retry immediately and use an idle
  scratch tail for up to 24 KiB of source data. The same ownership rules
  apply as for a prediction hit.
  Vehicle blobs and lists request map evictions for the actual allocation size.
  The parsed vehicle view can request memory separately. World model vertices
  also produce a tighter model-space sphere for frustum culling once the list is ready (used
  only when the original origin-centred radius overestimates the bound by more than 8 m).
- **Culling**: `scan` runs in ITCM, reuses the original squared distance unless
  the tighter bound changes the center, and uses the hardware divider for the
  apparent-size term below its saturation threshold. A rejected resident model
  can still get its LRU protection when close to the camera.
- **Road coverage**: at load time, model names identify likely roads, bridges
  and supporting terrain. This is a heuristic. Linked LODs use the HD name
  even when their own names are abbreviated. Requests within 80 m of queue
  distance move up by 48 m. The draw pass gives both variants a shared
  foreground band when the HD sphere comes within 32 m of the camera.
  Ordinary props then compete for the remaining polygon budget.
  For up to 12 nearby road instances missing both forms, `drawGround`
  borrows resident collision geometry for this frame. It draws up to 80
  upward-facing triangles in a local box extending 24 m per axis from the draw origin,
  using a neutral shade modulated by world light. It does no disk I/O.
  The triangles count against the map budget and disappear as soon as
  HD or LOD is ready. Missing collision data cannot provide a fallback.
- **Draw**: visible instances sorted by foreground distance bands (surface distance
  0-32 m, 32-80 m, 80-120 m, then background), then continuous surface distance,
  recent visibility and projected size. HD models get a small priority over LODs
  within each band; each band draws HD first, then draws LOD only if its matching
  instance was not drawn (e.g. the HD was skipped by the polygon budget).
  `worldVisibilityRank` packs the 18-bit priority and four-bit distance
  band (including the HD/LOD pass) before admission. The three instance flags
  occupy bits 29..31. When full, admission compares only bits 0..17.
  `worldSortVisible` in `world_render.S` ignores the flags and moves both
  words of each entry together during the in-place Shell sort. Ground has
  its own leading band and draw-last script props have the final band.
  Equal priorities have no guaranteed order. `worldPolygonLimit` computes
  the inclusive polygon count limit for both the hardware read and admission.
  Previously drawn instances retain an extra 8 m of band
  hysteresis. When ready pedestrians or NPC drivers are on screen, the map's
  polygon budget yields up to 320 estimated polygons so they can draw after it;
  no reserve is made when there are no eligible actors. A model is skipped when the hardware polygon count +
  tris/2 passes `dbg::opts.worldPolys` (+ `NEW_MARGIN` 192 for instances not drawn last frame,
  reduced to 48 for linked LODs of up to 96 triangles and to 96 for larger
  LODs backing up a ready but undrawn HD model);
  a separate worst-case full-triangle check reserves 64 of the hardware's 2048 polygon
  slots so a model cannot overflow the GX polygon RAM when backface culling removes few faces.
  Between polygon RAM reads the renderer adds the full submitted triangle
  counts as an upper bound. It reads the hardware count when that bound could
  reject the next instance and after the last outstanding submission.
  The budget drops what looks smallest and the drawn set has hysteresis; movement can
  still drop a previously drawn instance when the fixed 2048-polygon hardware limit is
  reached. The map draws before peds so a changing ped count does not change its
  polygon allowance. Peds use the remaining polygon RAM. The scan copies
  previous visibility from a 512-entry pointer table into each 8-byte Vis
  entry. Draw then clears and repopulates the table. At most 384 entries
  are inserted, so linear probing always finds an empty slot on a miss.
  The 384 visible entries use 3072 bytes on DS. Only ready instances enter
  the array and no streaming runs between selection and submission, so draw
  resolves the slot from the model index. A separate generation-tagged
  hash retains the exact HD model and XYZ for LOD coverage.
  `world_lod.S` keeps the pointer lookup and insertion routines in ITCM.
  `worldSubmitMatrix` sends 12 words to MATRIX_MULT4x3 for static instances
  and fallback road patches. `model_transform.S` applies hinge rotation before
  scaling moving doors and computes wide sphere distances with signed 64-bit
  accumulation. `gx_submission.S` selects the first world block and submits
  pedestrian segments in palette/list order, including remapped skeletons.
  `gxSubmitLists` in `gx_pack.S` handles contiguous and segmented lists.
  A segmented stream uses one ARM call for the chain. Each nonempty block
  waits for all four DMA channels to be idle, then for DMA0 to complete
  before advancing to the next block. The geometry engine still limits throughput.
- **Eviction**: slots LRU (`WORLD_MODEL_SLOTS`, `WORLD_LIST_BYTES`), textures refcounted + LRU.
  DSi holds up to 320 map models and 2 MiB of compiled lists (DS: 192 and 720 KiB);
  DS still needs some model eviction and reloading during longer walks. No preemptive
  eviction just because the largest free STREAM block is below a fixed threshold:
  smaller models can still fit in fragmented memory.
  If texture VRAM cannot make space, upload waits briefly while stale models are evicted;
  after 20 frames it falls back to an untextured model rather than blocking geometry forever.
  An unallocatable GX list releases its source DMDL/texture refs and leaves a failed slot,
  instead of recompiling for ~45 ms every frame. Failed models can be retried after 120 frames
  once STREAM has a contiguous free block large enough for the attempted list.
  `world::suspend()` drops all lists/textures when the pause menu opens (VRAM; the fonts alone are 128 KB and need
  contiguous blocks, partial eviction emptied the map anyway); they stream back with a 3x budget for 90 frames.
  The frontend only uploads the arrow + fonts (the DS layout draws nothing else on the top screen).
- **Near readiness**: `world::nearSectorsPending()` = a sector of the 3x3 block around the player is missing;
  `col::nearPending()` adds the near list (rebuilt as soon as a sector arrives). The teleport hold, the fall hold
  and vehicle placement use it instead of the whole ~180 m window (`col::pending()`), which froze CJ after warps.
- LOD fallback: drawn HDs with a LOD go into a per-frame (model, position) hash, so a LOD checks its HD in O(1).
- **Preload** (loading job): sectors + every model in range around the player, no frustum, until
  idle or 10 s.
- Stats: PERF tab rows 15-18 (collision 19-20), `world:` / `col:` lines in hudok
  (including model reloads, evictions and budget pops), REND tab toggle + poly budget.
  DEBUG flicker logs also record per-frame sector-window, model-read, model-parse/TXD lookup,
  texture-read, list-compile, model-start and vblank-upload times in microseconds, with separate
  FAT seek/data times for the model and texture reads. The world update/draw/scan counters are
  32-bit so frames longer than 65 ms do not wrap.
  The ASMTEST driving CSV counts in-frustum instance requests without a ready
  model (`missing`) and the subset within 64 m of the model surface (`missingNear`).
  These counts can include instances covered by an alternate LOD. The ASMTEST
  summary also counts pedestrians within range and in view before checking
  model readiness and polygon limits, so changes in scene load can be identified.
  Adding `-DSANOPENDREAS_GROVESHOT` alongside `-DSANOPENDREAS_FLICKERTEST` holds CJ at
  `(2495,-1664)` and captures `sanopendreas_grove_west.dscr` at frame 180 and
  `sanopendreas_grove_east.dscr` at frame 290 to check the houses behind Grove Street's fence.
  A DS SD DEBUG run over frames 100-850 measured peaks of 43 ms for `world::update`:
  GX list compile 41 ms, model parse/TXD lookup 20 ms, model chunk reads 16 ms,
  sector loads 12 ms, texture reads 8 ms and texture uploads 0.6 ms.
  These phases are synchronous and can each exceed the nominal 3 ms stream budget;
  the texture upload is not the main source of the stalls. STREAM's largest
  free block reached 7 KiB, so simply increasing cache budgets is unsafe on DS.
  BlocksDS's FAT lookup cache is enabled as separate loading jobs for the large gta3/interior
  packs and world.dwld (up to 16/8/8 KiB respectively; NitroFS needs no FAT cache). With
  melonDS DS SD DEBUG, a 751-frame walking test showed model-seek p95 falling from ~25 ms
  to ~0.27 ms, model-read p95 from ~26 ms to ~3 ms, and more ready/drawn models; world
  update still has synchronous GX compilation peaks. Ped-update peaks also fell from ~80 ms
  to ~14 ms in these runs, consistent with fewer blocking model-pack seeks. The paths cover different in-game
  distances due to frame pacing, and melonDS timings are not a hardware benchmark.
  Faster model loading also increases memory churn; the post-suspend burst now starts at most
  two models per frame, and DS reserves 192 KiB (rather than 256 KiB) for picolibc, adding
  64 KiB to STREAM. In a DS DEBUG four-city travel test with a 24 KiB pressure allocation,
  `kept=1 pressure=1 heapok=1`; this is not a guarantee that every model fits or that the
  2048-polygon budget never drops details. Walk-test reloads/evictions are still high (262/290
  by frame 850 in one run); further eviction/fragmentation improvements need hardware
  profiling and checks for missing foreground models.
  `SANOPENDREAS_WORLDTEST` also reserves 24 KB and crosses a nearby sector at frame 1022; its
  `boundary: ... kept=1 pressure=1` line checks that resident models survive the crossing.
- Grove Street numbers: ~110 models / 600 instances in the window, ~70 drawn, ~1600 polys,
  lists ~850 KB, map textures ~200 KB VRAM; draw ~8 ms (scan 1.2) -> 30 fps with the 8 ms HUD.

## 6c. Collision (`game/collision.*`, `render/overlay.*`)

CCollision / CColStore / CWorld::ProcessLineOfSight reduced to an on-foot player + camera.
- **Data** (offline, `tools/portable/worldbuild.c`): the COL of every DWLD model (first definition in the gta3.img
  `.col` archives), model space, 1/128 m s16 ("cu"). Faces re-wound to CCW-front
  (`(c-a)x(b-a)` in COL), unit normal 4.12 per face, degenerate ones dropped, then a BVH (median
  split, <= 6 faces per leaf, 16 B nodes); boxes + spheres kept as they are; per-model radius in
  the index. Full exterior: 6,026 COL models, ~1 million faces, ~28 MB on disk.
  Layout `ds::WorldCol*` (DWLD v6 and v7).
- **Runtime**: index resident (12 B/model). `col::update` (before `player::update`) rebuilds a
  near list every 8 frames / 2 m moved / cache change: instances within `GATHER_M` 14 m, their
  transform copied (sectors may be freed by world::update) + a world AABB of the record bbox.
  Records within `STREAM_M` 48 m stream in nearest first (1.5 ms/frame, anything within 14 m
  even past the budget), LRU over `COL_CACHE_BYTES` 192 KB. On DS while
  driving, the collision center already leads the vehicle by up to 10 m.
  Use a 32 m streaming radius and pause speculative reads once 128 KiB is
  resident. The 14 m near window keeps the full budget. Explicit scene
  preloads, on-foot play and DSi retain the 48 m radius.
  The runtime index links resident records through its existing padding
  word so eviction scans only cached entries. Urgent allocations may
  reclaim records outside the most recent gather before displacing map
  models. Shared requests move up the queue when a nearer instance is
  found. ARM9 uses SMLABB for bounded squared distances and skips
  square roots for rejected sectors and cached distant records. Outside cutscenes, only requests
  within 14 m may displace recently drawn models, with roads evicted later. `pending()` = something near still
  missing or the sector window still loading: the player must not start falling then.
- **Queries** (integer, model space, entry AABB -> model bbox -> BVH -> face bbox): `castSegment`
  (single sided: hits faces it crosses from the front, boxes by slabs, spheres in float),
  `groundAt` (vertical cast), `pushSphere` (faces with |n.z| < 0.6 + boxes + spheres, closest
  point, push out horizontally, Gauss-Seidel per contact). 64-bit divides go through the
  hardware divider (`div64`, libgcc's takes ~1000 cycles). ~0.4 ms/frame for 2 sim steps.
  ARM9 `colRayPlane` shares the vertex and normal between both endpoints, evaluating only Z
  for horizontal faces. It accepts a positive start and a nonpositive end before the existing
  fraction and triangle tests. `colSphereNear` scans contiguous instances and `colSphereFocus`
  scans the vehicle's pointer list. Both stop at the first overlapping box so the next search
  uses the centre after push-out and preserves contact order.
  ARM9 `collision_gather.S` filters sector instances in order using the
  model index and Q4 distance before checking detail visibility and gates.
  It rejects missing records and distances at or beyond the streaming radius.
  For resident models it converts GL basis rows to SA coordinates and builds
  the world AABB from the rotated centre and absolute half extents. Signed
  box midpoints round toward zero. Inside a box the first nearest face wins
  ties, testing the negative side before the positive side on each axis.
  ARM9 `collision_batch.S` forms inclusive segment bounds, skips non-overlapping
  runs of 16-byte boxes and 12-byte spheres, and filters building-only queries
  and focused vehicle rays. The skip count stops at the first candidate so
  narrow-phase contacts still run in model order. A single focused instance
  uses the existing direct overlap test.
- **Player** (`player.cpp collide()` after every step): the three ms_colModelPed1 spheres
  (0.35 m at feet + 0.8/1.2/1.6) push CJ out of walls; feet follow the highest floor from
  `STEP_UP` 0.5 above down to `SNAP_DOWN` 0.4 below (steps up eased); deeper = fall
  (ACT_GLIDE with FALL_fall, lands on the first floor crossed, FALL_collapse past 12 m/s); no
  floor at all = probe from 60 m above (under the map after a teleport). The floor face's
  tColLighting feeds `timecycle::setSurfaceLight` (pedLight contact brightness). Camera: cast
  from CJ's head to the eye (+0.3 m margin), pulled in at once, eases out. REND `physics` off =
  the old flat SPAWN_Z ground.
- **Overlay** (`render/overlay`): the emitter runs 5x under projections with a constant near
  depth (z row = -k * z_eye, the sky trick at the near end): 4 black passes shifted 1 px, then
  the colour pass nearer still -> on top of the scene with a dark outline. Skeleton (CJ bones)
  and `col::drawDebug` (wireframe faces: green floor / orange wall / magenta ceiling, cyan
  boxes, blue spheres, purple ped spheres, white ground hit) use it; REND: colls, outline,
  range, poly budget (`colPolys`, 5x per face with the outline).

## 6d. Vehicles (`game/vehicledata.*`, `game/vehiclemodel.*`, `game/vehicle.*`, `game/vehphys.cpp`, `audio/aevehicleaudio.*`)

CVehicleModelInfo / cHandlingDataMgr / CAutomobile / CBike / CBoat / CHeli / CPlane / CTrain / CPhysical /
CDamageManager / CAEVehicleAudioEntity, reduced; every IDE type spawns, pool of 8 (`veh::MAX`).
- SCM 0477 and sequence task 06C7 temporarily override driver controls
  with the Sanny Builder TempAction IDs. The countdown uses 60 Hz steps.
  Negative durations wait for cancellation. Held vehicles pause the timer.
  Distant temporary actions use trafficSignedAdvance in traffic_ai.S
  for signed acceleration through zero, with reverse steering and a
  50/60 conversion per simulation step. Swerves include countersteering.
  Plane actions 15–18 temporarily override the current flight heading or
  altitude. Driver changes and handle release clear the override.
  DEBUG QUICKTEST with SANOPENDREAS_SCMPOLICYTEST writes policy.txt on SD
  through frame 720, including speed changes, remote actions, recovery,
  plane altitude, heading, driver and heap checks.
  0704 uses the existing 10 m/s trip limit with obstacle avoidance. 07F8
  reuses rear escort steering with a gap of 3 to 120 m. Both require a
  mission driver. 0987 borrows a handle for the nearest vehicle in the
  forward lane within 12 m, ignoring vertical gaps over 3 m. Steering
  and 0987 share the same filter for hidden, unplaced and non-colliding
  vehicles. Long crossing vehicles extend the lane test by projected
  half-length.
- 03BA removes ambient cars inside an area without clearing player-owned,
  scripted, linked, recorded or rail vehicles. 03A2 maps compatible status
  values to DS physics, abandonment, wrecks, train cruise and player input
  suppression. It cannot transfer player control or create playback.
  09C9 releases the seat at the current actor position before collision
  resumes. 09CB reads recorded impacts before retrying the body sphere or
  train contact test with 4 cm tolerance. 07D5 applies a
  mass-scaled world impulse and torque about the centre of mass, clamping
  the lever arm to 12 m per axis and spin to 0.5 radians per 50 Hz unit.
- **SCM vehicle physics** uses the live vehicle basis. 07C5/07C6 use normalized
  x,y,z,w quaternions. 06BE/0731 measure and change signed roll about forward.
  077D reads signed pitch in degrees and 083F reads the up vector's Z component.
  07DA/07DB transform local spin to world axes and assume radians per second,
  clamped to ±0.5 radians per component per 50 Hz unit after addition.
  020D checks the live up axis against a 60 degree tilt limit. At vertical
  pitch the roll reference is world X, so setting the same roll twice
  preserves orientation. Scripted orientation changes invalidate wheel
  contacts and cached ground planes. 07D5 uses the handling mass ratio
  from spawn, even before the model finishes streaming.
- **Fast vehicle rotation** uses vehSpinAxes in vehicle_motion.S when any
  component of the angular step exceeds 0.04 radians. This Q8.24 implicit
  midpoint update compensates the origin by the change in the centre of
  mass offset. Slow turns retain the cheaper linear update. Car impacts
  resolve tangential slip at the contact after the normal impulse, with
  friction capped at a quarter of that impulse. SANOPENDREAS_STUNTTEST in a
  DEBUG QUICKTEST SD build logs jumps, landings, spin, an oblique impact
  and an inverted drop to fat:/stunt.txt.
- 06A3 returns handling mass. 01EC doubles effective mass for vehicle pairs only.
  088C and seated 0972 share veh::teleportExact. This synchronizes fixed
  and float positions, resets suspension contacts, cached wheel planes,
  skid trails and water state, and refreshes the driver seat immediately.
  Pending model setup skips ground placement. Explicit collision requests
  restart at the destination. Orientation and velocity are retained.
  099A disables gravity, body and wheel contacts, vehicle pairs and ped pushes.
  This clears wheel contact timers and skips physical ray hits while
  retaining visibility. Free motion integrates existing velocities without drive forces. Trains retain
  track control. Linked, recorded and scripted flight poses keep their own updates.
- **Data** (offline, `tools/portable/vehbuild.c`, section `[vehicles]` -> `data/vehicles.dveh` v2, `ds::Veh*`):
  vehicles.ide (parsed like sscanf: commas or blanks, "dodo		dodo" has no comma) + handling.cfg through
  ConvertDataToGameUnits (speeds per 1/50 s step) + the `!` bike / `%` boat / `$` flying lines (VehInfo `ext[15]`,
  `fly[21]`, `extKind`, `hasFlying`) + carcols pairs + surface adhesion (surface.dat / surfinfo.dat) + the water.dat
  polygons (`WaterPoly`, 307) + the 4 tracks*.dat loops (`TrackInfo` / `TrackNode`, 1949 nodes, cumulative length).
  Runtime keeps a 4 B index per vehicle + colour/surface tables; a 380 B VehInfo is read on demand.
- **Classes** (`veh::Class` from the IDE type): AUTOMOBILE (car, mtruck, quad, kart, trailer, RC), BIKE (bike, bmx),
  BOAT (boats + the Skimmer: plane type with boat handling), HELI, PLANE, TRAIN.
- **Models** (`vehmdl`, 4 slots, refcounted; a DMDL read that finds no STREAM block retries every 15 frames, 40
  times, instead of failing the vehicle - same in `pedmodel`; first `world::releaseRam` frees map models not drawn
  this / last frame, also used by collision record loads): vehicle DFFs keep `*_dam` frames (`drop_damage = false` rule,
  ratio 0.20, target 24–300 triangles per geometry). The `rigid` simplifier welds positions
  and penalises moving open edges away from their lines. Each triangle corner retains
  its own UVs and normals. Parts that cannot reach the target safely fall back to
  clustering. Thin double-sided door panels use clustering at 1.25 times the configured
  ratio to keep the two surfaces aligned. Streamed like map models: DMDL read + textures staged (model TXD, then
  `models/generic/vehicle.txd` as txd parent, 64-entry shared cache), uploaded in `vehmdl::vblank`, then one GX
  list per atomic. If STREAM cannot hold a contiguous DMDL, one vehicle
  can borrow up to 40 KiB from the scratch tail through texture upload.
  The loader stages all lists in scratch, releases the DMDL and parsed
  view, then allocates the largest lists first while keeping
  the original draw order. If any part fails, it releases the partial lists
  and texture references and retries through the bounded request queue.
  On a retry, player and script vehicles can reclaim a fitting non-surface
  map slot for the source blob. Their parsed models and GX lists get the
  critical eviction policy so passengers can use the seats and doors.
  Only complete models reach READY. Lighting uses DIF_AMB per material
  (diffuse = colour, ambient 5/8), NORMAL per vertex, light0 = sun
  direction in the ped-light colour (dark for wrecks). Body colour placeholders (60,255,0 / 255,0,175) and the
  four light slots are DIF_AMB words patched in place (`setColours`, only on change). Atomics are classified by
  frame name: chassis, wheel (one geometry drawn at the 4 wheel dummies, scaled to the IDE wheel size, left
  side turned 180 deg), components with `_ok/_dam` under their `*_dummy` hinge (doors, bonnet, boot, bumpers,
  windscreen, wings); children follow their parent. **Animated frames** (`vehmdl::Anim`, up to two per part:
  outer model matrix `animM[m1]` x rotation x inner chain `animM[m2]` x rotation x `below`): forks_front /
  handlebars (steer), wheel_front / wheel_rear (bike wheel spin), moving/static_rotor(2) (heli; moving_* shown
  above 60% rotor speed, static_* below), moving/static_prop(2), rudder, elevator(_l/_r), aileron_l/r. Rotors and
  props are left out of the body bounds. Dummies: wheels (bikes: wheel_front / wheel_rear frames), ped_frontseat
  (driver = mirrored x), ped_backseat, engine, exhaust, headlights / taillights / boat_lights (corona positions).
- **Physics** (`game/vehphys.cpp`, fixed point `game/fx.h`: Q8.24 `fx::q` for velocities / axes / offsets /
  coefficients, world positions Q24 in s64; `normalise` divides per component (1/len overflows for force vectors);
  sin/cos Taylor, asin A&S, ln/exp for the flying resistance powers; hardware divider / sqrt). Every force is per
  unit mass (`kTurn` = mass / turnMass); `publish()` writes the float `veh::Vehicle` view after every step, `pull()`
  imports it after a debug edit or a traffic update. ARM9 `vehImportMotion` converts the position, basis and
  velocity together, with a scalar fallback outside the supported exponent range. Vector normalization skips
  division for unit lengths and zero components. Vehicle pairs pass the box and radius tests before checking
  simulation range around CJ. One `col::focus()` broad phase per step (the swept box) restricts the wheel line
  casts (`col::castSegmentCu`) and body spheres (`col::sphereContactCu`) to the near instances under the vehicle.
  On DS, focus stores up to 48 pointers (192 bytes of DTCM) into the stable near array
  until unfocus. Local segment casts, triangle containment, the common physics step,
  wheel and suspension routines run from ITCM. Aircraft, boat and train helpers stay
  out of line to keep the ITCM footprint within 32 KiB. Cached wheel-plane fractions use the hardware divider when
  the denominator fits signed 32 bits. Slow vehicles rotate only the selected body
  spheres unless a contact triggers the full pass. Straight wheels skip the steering
  angle correction and identity rotation.
  `vehWheelRay` in `vehicle_motion.S` rotates both suspension endpoints
  together. They share the local X and Y set by wheel setup. Hydraulics
  and burst tyres adjust only the lower Z. Both Z products round separately
  in Q24. The routine retains both rotated endpoints for interpolation and
  converts each to collision units with a signed 64-bit position addition.
  `vehRotateMany` rotates the second vehicle's sphere centres in one call
  for both contact queries and pair resolution. It shares the unrolled
  Q24 rotation kernel with `vehRotate`.
  `vehicle_wheels.S` runs three contact calculations in ITCM.
  `vehSpringImpulse` orients the normal and returns the spring limit used
  by the separate damping pass. `vehTyreGrip` applies the suspension load
  cap, burst tyre loss, axle bias and timestep in Q24 order. Each axle
  shares its brake and spring coefficients. `vehWheelDemand` projects
  contact velocity onto both wheel axes, distributes it across the active
  contacts and clamps drive or braking forces. Division by two or four
  uses sign-corrected shifts. Division by three uses a signed high product
  corrected toward zero. The C++ solver handles skid history, slip and
  the resulting linear and angular impulses.
  - AUTOMOBILE: ProcessControlInputs, ApplyGravity, 4 suspension lines, ApplySpringCollisionAlt + Dampening,
    ProcessCarWheelPair / ProcessWheel (surface adhesion, wet roads, traction bias, handbrake, burst tyre grip x0.4
    and the line raised by 0.4 r), cTransmission gears + CalculateDriveAcceleration, air resistance, Apply{Move,Turn}Speed,
    body spheres vs the map (e=0.05 + friction), vehicle vs vehicle sphere pairs.
    Player-driven cars and monster trucks use a linear D-pad ramp in
    `controlInputs`. Full steering takes eight 60 Hz steps up to 45 km/h,
    with a slower ramp at higher speeds and faster centring and reversal.
    The model's steering lock gains up to 20% at low speed, tapering to its
    original value by 90 km/h. Front grip increases with steering input
    by up to 20%, tapering from 72 to 117 km/h. The original speed limiter,
    surface grip, suspension load and burst tyre factors still apply.
    AI drivers and other vehicle types keep their original input curve.
    `vehicle_drive.S` runs the player car ramp and lock boost in
    `vehCarSteer`, returning raw input and angle in the two result registers.
    `vehSteerAxes` rotates the wheel basis with separate Q24 rounding for
    each product. At setup `initGears` stores seven scaled acceleration
    values and the first/reverse speed offset (32 bytes per car slot).
    `vehSelectGear` follows the up/down thresholds for up to 16 shifts.
    Bit 8 of its result suppresses acceleration on guard exhaustion.
    C++ computes the signed ratio with the DS divider. `vehDriveAcceleration`
    applies throttle and the inertia filter. Airborne driven wheels leave
    the filter history unchanged. The linked ARM tests cover steering
    transitions, wheel axes, reverse, gear thresholds and inertia updates.
    Cabin sphere diameters are capped at roof height minus the chassis underside.
    A width-only fit can lift the tyres off the road on low cars such as the Fortune (526).
  - BIKE: the same wheel code on two line pairs 0.22 m either side of the centre line, the lock shrinks with speed
    (SpeedSteer), a roll stabiliser keeps the body upright; the lean (MaxLean x steer x speed) is visual only: body,
    rider (`attachMatrix`) rotate about the ground line.
    Upright bicycles (IDE type `bmx`) also test both wheels and the middle of
    the frame against the car's continuous side and bumper bounds in car space.
    Resolve the deepest contact with the shared pair impulse and immediately
    expose corrected positions and velocities to CJ and the camera. Outside
    the body height or at large tilt angles the normal 3D spheres still apply.
    The host regression uses the PC divider and the fixed-point game solver.

    ```sh
    g++ -std=c++17 -O2 -Wall -Wextra -ffunction-sections -fdata-sections -Wl,--gc-sections \
        -DITCM_CODE= -Ddiv64=math_backend::divide64 -DGL_TEXTURE_TYPE_ENUM=int \
        -Itools/hosthud -I. -Isrc -Iplatform/pc -Iplatform/nds tools/tests/bike_car_test.cpp \
        src/game/fx.cpp src/game/vehphys.cpp -o /tmp/bike_car_test && /tmp/bike_car_test
    ```
  - BOAT: 6 hull samples vs `water::levelCu` (buoyancy so the hull floats at percentSubmerged), keel / move / turn
    resistance from the boat handling, ProcessBoatControl thrust + rudder at the prop point, aquaplane lift; on land
    the body spheres carry it. Cars in deep water sink and stall.
  - HELI / PLANE (+ Skimmer): wheels / skids roll free (no drive), rotor / prop spin-up (`v.rotor` 0..1), then
    CVehicle::FlyingControl FLIGHTMODEL_HELI / PLANE ported term by term (thrust + fall-off, side slip, yaw/roll/pitch
    + stabilisers, attack / form lift, hover compensation, ceiling 800 m, turn / speed resistance, speed caps).
    backend/plane_motion.S limits Q24 lift at low forward airspeed and high
    incidence and bounds Q12 bank and speed changes on autopilot. D-pad
    roll authority tapers as the wings approach vertical. Stalls
    pitch the nose down. Gear-up hull contacts add a speed-dependent skid
    impulse to the collision damage path, with a 45-tick cooldown.
  - Trains follow the nearest tracks.dat loop until a curve causes derailment.
    CPhysical tests the other vehicle's body spheres against the train's oriented
    bounds along its entire length. The deepest contact separates the road vehicle
    and transfers relative speed at the contact point. The train keeps its rail pose
    and speed. SCM contact queries use the same hull. The host test above covers
    sustained side contact, a moving train hitting a parked car and vertical clearance.
  Vehicles > 10 m from the player are frozen (outside the collision near list), resting undriven ones sleep.
  Host harness used while porting: compile `vehphys.cpp` + `fx.cpp` with stubbed col / vehdata / water (flat
  ground or sea), see git history of this section; it reproduced 0-100 km/h ~4.5 s (Greenwood), heli hover/climb,
  Dodo take-off ~130 km/h, Speeder ~180 km/h.
- **Destructible street furniture**. During DWLD loading, `road_props.h` binds a subset of
  object.dat names to compact model IDs. `collideWorld` supplies horizontal Q12 velocity and
  vehicle mass to the body sphere queries. Only a closing, sufficiently strong contact with an
  exterior placement can uproot it. Small barriers share a minimum limit and broad fence panels
  use half their listed limit. A break costs 6% of horizontal speed (12% for heavy panels).
  Each contact rolls back only its own push and retires the near bounds in place so other
  spheres, rays and pedestrians can pass immediately. Script objects keep their own damage rules.
  The 16-entry pool stores model, position, pivot, direction and start tick independently of
  streamed instances. Tall props tip over in 36 VBlanks. Up to eight lightweight props
  use independent bodies with a swept foot, gravity and spin for 180 VBlanks.
  Further impacts use the tipping animation. Vehicle and gameplay blasts apply
  distance-based impulses to nearby placements. All fallen meshes hide after 180
  VBlanks. The ARM9 routines in `prop_motion.S` integrate Q12 positions and Q8
  velocities and resolve contact normals for loose and scripted objects.
  Broken placements are excluded from new collision gathers and traffic light scans. They
  return when the streaming focus moves 128 m away on either axis or the IPL state resets.
  `SANOPENDREAS_PROPTEST` tests a slow and fast sphere against a Jefferson lamp, the focused list,
  the next gather, a second lamp, SCM proximity queries, a return visit and damage
  recording on a script-owned lamp. It also checks a blasted carton and a falling
  script box that settles and wakes (`fat:/props.txt`, checks=131071, heap=1).

- Vehicle pairs resolve after world damage. The pair pass tracks the
  strongest impulse and opposite vehicle for each participant, publishes
  the updated pose and applies collision damage once per affected car.
  Player-only protection checks the actual driver of the source car.
- **Damage**: impulse above mass/1500*25 -> health loss (collisionDamageMult*0.6) + the component at the impact
  point (front: bumper -> bonnet -> windscreen, rear: bumper -> boot, sides: doors, top: windscreen): > 150 =
  `_dam` mesh, accumulated > 2500 = falls off (debris pool). Flipped and still -> health drains. Health < 250:
  engine fire, 5 s burn timer -> BlowUpCar (wreck, panels fly, fireball/smoke, blast on CJ / nearby vehicles).
  Bullets (`veh::bulletHit` from player::fireOne, along the aim, stopped by the map): a wheel sphere in the way
  bursts the tyre (CAutomobile::BurstTyre: pop sound, squashed wheel, less grip), the body loses health.
- **Lights / marks**: at night (20-7 h, engine on) head + tail coronas (glow sprites at the light dummies, mirrored),
  brake lights brighter, a glow pool on the road ahead (CShadows car light, cars / bikes); `dbg::opts.vehLights`.
  Pedal bicycles (`VEH_BMX`, models 481, 509 and 510) use `engineOn` for pedalling.
  They skip lamp materials, headlight pools and brake light glows. Motorcycles keep their lights.
  Skidmarks (`game/skidmarks`, CSkidmarks: 24 marks x 16 parts, new part every 100 ms, fade 2.5..20 s, colour by
  surface type, <= 140 polys/frame, `dbg::opts.skidmarks`) registered by locked tyres, wheelspin
  or wheels sliding while the body actually moves sideways (>0.08 game units/step). Ordinary
  steering without a sideways drift no longer triggers the skid sound or marks.
- **Water** (`game/waterlevel`): GetWaterLevel over the water.dat polygons (bilinear quads, flat triangles, last-hit
  cache, z = 0 outside the map square), one translucent timecyc-water-coloured quad per polygon clipped to the view
  square (`dbg::opts.water`). In the Grove box there is only a pond at (2310, -1416); the debug spawn moves CJ to
  the nearest water / track.
- **Player** (`player.cpp`, `chooseStyle`): cars: Y -> walk to door -> CAR_open/[pullout if occupied]/getin/closedoor -> CAR_sit + Drive_L/R
  (IS_LOW = L variants), exit with getout/close. Bikes / BMX / quads: the IDE anim group's block is opened
  (`cj::setVehicleBlock`, bikes/bikev/bikeh/biked/bmx/choppa/mtb/wayfarer/quad.ifp), jumponL / getoffLHS (quad
  geton_LHS / getoff_LHS) with the root extracted while the origin slides side point <-> seat.
  Motorcycles and quads blend `<P>Ride` with Left/Right. Bicycles blend Ride and pedal over
  eight simulation ticks. Steering leans the rider through `attachMatrix` and leaves the
  pedal cycle uninterrupted. Boats / aircraft / trains: walk next to the hull and
  sit at once (Drive_boat(_L/_R) or CAR_sit); exit steps off on a side with ground above the water. RC toys
  (`veh::isRemote`) hide CJ while driving (`player::hiddenInVehicle`).
  046E creates a temporary vehicle and 0715 borrows an existing one. 0484 can
  read the handle while DsHost waits for the streamed model. 04DB restores CJ's
  position and heading and removes only a temporary vehicle. 048A enables X
  and 04D6 uses RC Bandit body contact with an automobile as a wheel contact
  approximation. DEBUG QUICKTEST with `SANOPENDREAS_SCMRCFXTEST` writes the RC
  lifecycle and heap checks to `fat:/scmrcfx.txt`.
  Controls: cars/bikes/boats d-pad L/R
  steer, UP/A gas, DOWN/B brake/reverse, R handbrake, L horn; helis/planes A throttle, B descend/brake, d-pad up/down
  pitch (up = nose down), left/right roll, L/R yaw. L + X toggles plane landing gear. Camera: Process_FollowCar-ish, aircraft further back + pitch.
- **Bike balance**. On bicycles and motorcycles, hold A + Down for a wheelie
  or B + Up for a stoppie while moving forward. Single-button controls
  are unchanged. The stoppie chord feathers the brake and prevents reverse.
  CBike balance applies a bounded Q24 angular correction about the right axis
  when the supporting tyre touches the road. The target is relative to its
  contact normal and uses WheelieAng and StoppieAng from handling.cfg.
  Lift fades below 4.625 m/s and stops below 1.5 m/s. Releasing the chord
  leaves suspension and gravity to settle the bike. DEBUG QUICKTEST with
  `SANOPENDREAS_BIKESTUNTTEST` writes four NRG-500 and BMX attempts to
  `fat:/bike-stunts.txt` through frame 449.
- **Audio** (`aeveh`, settings table `audio/aevehiclesettings.inc` from gVehicleAudioSettings): cars get the player
  engine (ID / AC / CRZ sweeps), every other type (bikes, boats, aircraft by rotor speed, trains) the dummy engine
  loops of its banks. Bicycles (audio type 2) skip engine, horn and motor vehicle skid sounds.
  Active police pursuits and scripted sirens use the GENRL bank 74 wail (sample 10)
  at its original pitch. It takes priority over the horn in the same audio slot
  and can run with the engine off at roadblocks. Civilian alarms pulse the model horn.
  0397 also controls the emergency lights and traffic response. Ambient
  drivers check for an approaching unit every four frames, slow down and
  steer aside when the adjacent lane is clear.
  Other effects include surface-specific skids, doors, engine start, crash thumps, ped hit, windscreen,
  part off, tyre burst, explosion, fire loop.
- **Spawn / placement**: `veh::spawnInFront` (debug UI) tries distances / angles in front of CJ for a floor near his
  level under both body ends, no wall / box at body height (`col::pushSphere`) and no vehicle within 5 m; boats / trains
  use `spawnPoint`. A ready model is placed once `groundReady` (floor in the near list) or `!col::nearPending()`;
  `physPlace` probes from 1 m above first (3 m put spawns on shelters / fences). `SANOPENDREAS_VEHSPAWNTEST` = car + bike in
  four directions, get in, drive (`sanopendreas_vehspawn.txt`, `moved` > 0).
- **Debug**: GAME tab rows 15-23: pick within a type `<` `>`, `type<` `type>` (car, bike, bmx, quad, boat, heli,
  plane, train, trailer, rc), spawn / rnd, model id `-10 - + +10 go` (400..611), enter (any type), del all, repair,
  boom, flip, hp250, tyre (burst all), skid on/off, state / susp / damage+burst+lean+rotor / perf rows.
  `SANOPENDREAS_VEHTEST` (AGENTS.md; the log line has gas / brake / handbrake / skid and the frame sections).
- **Street traffic**: `peds.dped` v5 also carries compact vehicle path nodes/links from `data/Paths/nodes*.dat`
  within the world bounds + 60 m (`tools/portable/pedbuild.c`, `peddata::roadNode/roadLink`). Water nodes
  are excluded; switched-off and roadblock nodes from the PC file are retained in the graph but excluded
  from random traffic spawn/routes by default. Script switches can change
  the switched-off bit independently for road and pedestrian nodes. Up to
  24 ordered XYZ boxes in `scm_traffic.h` use the graph's 1/8 m units. The
  last matching box wins, including restoration of the original bit. A
  revision change updates resident cells once. Adjacent compatible boxes
  merge when the union remains rectangular and ordering is preserved.
  ARM9 `trafficApplyPaths` scans boxes newest first for each node, with
  original flags as the baseline for both graphs. New pages apply the same
  rules at load time and keep original flags in a runtime padding byte.
  Roadblocks and water flags are preserved. The 0732–0734 bitset excludes
  stock vehicle IDs 400–611 from script car generators. 06D0 gates new
  ambient emergency traffic, including pursuit spawns, without removing
  existing vehicles. 0975 checks emergency models and active pursuits.
  `cargrp.dat` groups (18 civilian, 10 gang, dealers)
  are resolved against `vehicles.ide` at build time; each traffic spawn samples its own `info.zon` zone,
  gang strength and the weekday/time `popcycle.dat` row. Only cars/trucks are eligible (no bike riders yet).
  Every 24 frames outdoors, `veh::update` samples up to 24 distinct road nodes from
  nearby cells (72 m search). Spawns must be 22..65 m away, at least 9 m from other
  vehicles and at least 48 m away if in view. Candidates rank by projected visibility
  20 m along the lane, approach toward the player and offscreen start, in that order.
  Up to five traffic cars share the pool, always leaving two vehicle slots free at spawn.
  Civilian traffic reuses ready models with independent colour choices once it has two
  models or three of the four model slots are referenced and a civilian model is available.
  Distant traffic starts at road height without waiting for the player's collision window.
  Vehicle and character shadows use the DS sine table, two mirrored corner
  pairs and the ARM9 `gxSpriteQuad` submission routine.
  Removing a traffic car clears its NPC driver flag so freed slots cannot
  permanently block future spawns. `veh::step` steers each
  NPC driver along connected links in the normal fixed-point physics inside the 10 m collision range;
  outside it moves along the route kinematically. Traffic starts with the model's
  static ride height and preloaded wheel travel. Distant cars project XY onto
  the current link to interpolate road Z, adding one 1/8 m path step for the
  typical pavement offset. A short ground probe checks for a loaded road
  near that height before switching to suspension physics, avoiding a drop
  to a lower deck. Drivers look ahead to the next link and slow before
  bends and vehicles ahead. The lateral braking threshold narrows from 3.2 m to
  2.3 m for oncoming vehicles so opposite lanes 2.7 m apart can pass. Each car stores lane targets and look-ahead geometry in
  `game/traffic_route.h` (48 bytes). The cache compares XY coordinates on every
  step so road paging cannot leave stale pointers. A missing next node disables
  look-ahead. Drivers brake and retain their seats when a current link is
  unavailable, retrying the route as roads stream back in. Only distances from 3 to 12 m need the blend calculation.
  ARM9 `vehicle_route.S` checks squared link length and grade in eighths
  of a metre with a 64-bit accumulator. It also expands Q3 node coordinates
  and inserts distance/index pairs in stable order. `traffic_ai.S` uses
  the finite binary32 representation to compare magnitudes, clamp steering
  and limit speed changes. Its gap thresholds assume stops at 3, 4, 6 or
  7 metres. Keep the thresholds and the CCarCtrl driving modes in sync.
  NPC skid audio requires actual wheel slip, not merely a transient wheel state. A driver car
  despawns after 120 frames offscreen and >48 m away (or beyond 80 m); unseen
  new spawns beyond 22 m are recycled after 180 frames outside the view. Empty, unclaimed cars
  despawn only when both offscreen and >45 m away; any car entered by
  CJ is marked player-owned and never distance-despawned. `peds::initStep` retains an already resident
  civilian ped model and samples `CAR_sit` / `CAR_Lsit` once during loading. `peds::draw` draws that skinned
  model at the vehicle's `ped_frontseat` dummy with `veh::attachMatrix` for up to two visible drivers within
  20 m, charged against the ped polygon budget. No pose evaluation or new model streaming occurs per frame.
  `vehicle_render.S` writes body matrices directly to MATRIX_MULT4x3 for
  full vehicles, traffic LODs and debris. It converts the published binary32
  axes to Q12 and subtracts the view origin before truncating translations.
  Car wheels use packed Q12 sine/cosine pairs and the runtime model's Q24
  scale (0.5 to 2). A negative scale argument selects the burst tyre's 3/4
  vertical scale. Products truncate once at GX precision, so a coefficient
  can differ by one Q12 unit from intermediate binary32 rounding. Wheel
  translations still use the suspension, hydraulic lift and cutscene paths.
  `gxVehicleParts` filters up to 40 parts into a temporary byte-index
  array in model order. It selects optional parts, rotor speed variants
  and damage meshes before matrix submission. The wheel mesh still follows
  the separate wheel path. Mirrored lamp pairs reuse all nine transform
  products and preserve the addition order of the individual transforms.
  Beyond 20 m from the camera, ambient traffic uses 15 untextured quads derived from
  vehicle bounds, wheel positions and paint colour. The asset pack omits `*_vlo`.
  This leaves polygon RAM for the map. Player, scripted and cutscene cars keep their full models.
  During the approach the targeted traffic car brakes and ignores its last steering and throttle
  commands. After the door opens, the driver leaves the seat and CJ plays the matching pullout
  animation. The ambient driver reuses a resident model. A seated mission driver keeps
  the original actor and releases the SCM seat before entry. NoDrag and StayWhenJacked
  retain their scripted behaviour. CAR_jacked root motion moves the actor from the seat
  through the door before normal vehicle separation resumes. The renderer reserves
  polygons for that actor ahead of seated traffic. After getting up, ambient drivers
  flee or react to CJ. A full pool can recycle the farthest ambient ped.
  If all slots are reserved by scripts or no driver model is ready, the seat still clears.
  Closing the door hands control to CJ. Direct entry clears the seat immediately.
  A quarter of ordinary traffic spawns attempt to add a front passenger.
  Up to two cars share the existing actor and ped pools for this, keeping
  two free slots in each pool. Ambient passengers use the same SCM seat
  reservations as mission actors. Displacing either type of driver requests
  passenger exits unless held, travelling with the group or protected by
  0526 or NeverLeave. Traffic passengers return to ambient AI and flee
  after exit. Removing their car while seated frees the borrowed actors.
  DEBUG QUICKTEST with SANOPENDREAS_SCMSEATTEST writes fat:/seats.txt.
  A rideMask of 8191 covers door states, random driver creation, occupied
  seats, protected passengers, seat coordinates, bike falls, full capacity,
  exit and flight from a hijacked traffic car. Check heap=1 as well.
  The DEBUG hudok markers include a `veh:` line with active/traffic/spawned/removed counts
  and `peds:` reports `drivers`.
- **Traffic signals and junctions**. World initialization identifies six signal
  models by name. Every 16 frames the exterior sector window supplies up to
  24 lamp positions in road-node units (1/8 m). No mesh is pinned and no
  extra file reads are needed. Up to eight visible loaded lamps use glow
  sprites. Head offsets approximate the primary light on each model.
  CTrafficLights::LightForCars1/2 uses a 32.768 s cycle on DS and the
  PC family. Each axis gets 10 s green and 2 s amber, followed after
  both turns by 8.768 s all-red. The 60 Hz conversion preserves the
  fractional tick across cycles. Approaching cars stop on amber unless
  committed. On DS and the offline PC family, SCM 06C8 applies
  CGameLogic::LaRiotsActiveHere to the player coordinates. Inside the
  two LA rectangles up to 950 m, lamps alternate amber and off every
  1024 ms. Drivers treat the junction as uncontrolled. DS blackout
  disables lights. DPED has no
  signal-to-lane associations. ARM9 `trafficSignalNear` matches a node with
  at least three links to a head within 20 m and 1–9 m above the road.
  The dominant approach axis determines the phase. This can misclassify
  diagonal streets, staggered junctions and adjacent decks.
  Ambient cars slow to a stop about 7 m from the node and clear a committed
  crossing before obeying another red. At unsignalled nodes the lower pool
  index wins simultaneous conflicting approaches. Occupied centres take priority.
  Checks apply to both local suspension and distant movement. Pursuit, call
  response and scripted driving keep their own steering.
  Drivers allow extra following distance at speed and check pedestrians every
  four physics steps. The pedestrian threat filter covers ordinary cruising
  speeds, ignores other decks and prioritizes the earliest predicted impact.
  Ambient styles vary cruising speed and patience. Drivers can sound one
  short horn after 100, 135 or 180 blocked steps. A junction hold also
  suppresses the following driver's queue timer. After 90 blocked steps
  a driver may pass a stationary obstacle. Selected styles can also pass
  slow traffic on links with over 45 m left. Both require clearance checks.
  Unavailable links can be replaced
  from the loaded road graph. Full city-wide CCarCtrl routing is still absent.
  DEBUG QUICKTEST with `SANOPENDREAS_TRAFFICTEST` checks streamed signals in Ganton
  and exercises red, green, clearance and unsignalled priority. At frame 360
  check `fat:/traffic.txt` for positive heads and matches, probe=127, heap=1
  and trafficAI16=7 (horn, junction hold and repeatable route choice).
  `SANOPENDREAS_SCMTRAFFICTEST` checks both graph switches, restoration and
  scripted traffic control in `fat:/scmtraffic.txt` including traffic16=1
  for explicit reopening.
- **Cost** (DEBUG -Og, melonDS, Greenwood + a second awake car): `veh::step` ~2 ms per call (was 3.5 ms in soft
  float), ~1 ms of it collision queries (`step=..us(qN)` in the vehtest log). Still 15-25 fps while driving: see the
  roadmap in AGENTS.md.
- Not done: see AGENTS.md roadmap (vehicles).

## 6e. Peds (`game/peddata.*`, `game/pedmodel.*`, `game/pedanim.*`, `game/peds.*`)

CPopulation / CPopCycle / the ped part of CStreaming / CPed + street tasks, reduced; pool of `budget::MAX_PEDS` 12.
- **Data** (offline, `tools/portable/pedbuild.c`, section `[peds]` -> `data/peds.dped` v5, `ds::Ped*`): peds.ide (12 B
  resident record per model, names read on demand), pedstats, pedgrp.dat (57 ePopcyclePedGroup lines), popcycle.dat
  rows (read on demand), the walkcycle groups of animgrp.dat (index 0 = man; missing clips fall back to it at
  runtime), info.zon zones touching the exterior world with main.scm's new-game zone setup (SET_ZONE_POPULATION_TYPE /
  GANG_STRENGTH / DEALER_STRENGTH / POPULATION_RACE found by scanning the script for the opcodes with an inline label,
  first dense run only = the start-up thread; Ganton = GANGLAND + Grove 25). The global
  paths have 37,650 ped nodes / 80,686 links and 30,587 road nodes / 62,936 links, sorted by
  50 m cells. Node `firstLink` is 32 bits; node IDs still fit 16 bits, but ped tasks keep
  their IDs in signed 32-bit fields. A 5x5-cell window for each graph performs at most one
  file read per frame (also one per resumable loading-screen step), splitting metadata,
  nodes and links across frames; all other nodes/links stay on disk. Empty or not-yet-loaded
  cells yield no spawn candidates. Road spawns iterate local
  cells rather than the entire graph. No global node/link arrays are resident.
- **Models** (`pedmodel`, 6 slots, refcounted, LRU reuse): DMDL (wedge decimation to ~270 tris: clustering averaged
  UVs across islands, qem stalls at ~700). Each `pedmodel::update` advances one stage.
  Read the DMDL in chunks of up to 6 KiB into its STREAM allocation and parse on the last
  chunk. Cutscene actors read the whole mesh during preload. Stage the TXD in a separate
  update, then measure the foot offset using the source skeleton. Textures upload in
  `peds::vblank` (map textures evicted when VRAM is full). Once uploads finish, compact
  the skeleton and compile lists of <= 24 dominant bones each (`SEG_BONES`, usually 1 segment); per draw a segment stores
  entity * world * invBone per bone in slots 30-k (entity 6, view 5) and DMAs its list. Texture registers in the list
  (+ repeat: RW UVs pass 1.0), COLOR words tinted by the ped light (patched on change). Only a compact skeleton stays.
  The compiler checks distinct new bones only when fewer than three slots remain.
  `gx::ListBuilder::texturedVertex` emits a texture coordinate and vertex together,
  preserving packed command order across header boundaries.
  The feet lift is the lowest skinned vertex in IDLE_stance: a ped DFF's bind pose is neither upright nor
  pelvis-relative like CJ's parts (raw vertices gave 0.46 m instead of 0.97 and sank the legs).
- **Anim** (`pedanim`): cj.cpp's association rules per ped (4 slots keyed by name hash, blend-out, root extraction),
  driven by `pedmove::setRealMoveAnim` through a bound PoseApi. Poses are evaluated only for drawn peds (every frame
  < 10 m, every 2nd/3rd/4th further), cached per ped (40 bones). `anim::blendWorld` has a one-slot path and a Newton
  normalise (~0.9 ms per 32-bone pose in DEBUG; CJ got faster too).
- **Population** (`peds.cpp`): CPopCycle::Update every second (zone from `peddata::zoneAt`, weekday/weekend, 2 h slot,
  UpdatePercentages -> civ / gang / cop / dealer counts, `dbg::opts.pedDensity`), CStreaming::StreamZoneModels every
  1.5 s (the zone's two strongest gangs, a cop while one may spawn, civilians via PickPedMIToStreamInForCurrentZone,
  one civ swapped every 20 s), FindNewPedType + AddToPopulation every 6 frames (random point on a path link: on screen
  27.5..33 m, off screen 10..16.5 m = PC distances x0.65; spawn points with a different population/race/gang
  zone are rejected; gangs spawn 2-3 with followers), ManagePed (off screen past
  35.5 m, not needed 4 s outside 16 m and off screen, dead after 30 s offscreen). Visible peds are retained
  even at longer distances; the camera-frustum check is shared with vehicle population. `jobPedData` loads tables and
  initial path pages and reserves the actor pool. After collision preload,
  `peds::initStep` requests up to two initial models in sequence, preferring
  a zone-appropriate civilian when allowed. It allows up to 24 VBlanks for
  texture uploads and hands memory retries to gameplay streaming. It then
  runs GeneratePedsAtStartOfGame. Population requests wait for the previous
  retained mesh to finish or fail before queuing more. Gang followers share
  the same population cap as individual pedestrians.
- **Drawing**: before the map is submitted, visible ready pedestrian models and
  up to two visible NPC drivers reserve their estimated GX polygons (capped at
  320 and the configured ped budget). Seated drivers leave space for the first
  visible pedestrian. Ped draw then chooses the nearest models
  that fit; a large model that does not fit no longer blocks smaller peds behind it.
- SCM 05DE uses the pedestrian graph with a forward preference. It keeps
  the task active across short pauses and retries missing paths after
  90 ticks as path cells stream in.
- Ambient civilian witnesses use R_Norm, R_Tough or R_Weak for deaths
  and nearby shots based on temper and fear. Unscripted road drivers
  within 18 m use the R_Norm in-car response. A flee response raises
  cruise speed for 120 simulation steps while preserving obstacle braking,
  lane following and scripted speed limits.
- **Ambient encounters** (`peds.cpp`). Every 24 simulation ticks while idle,
  one nearby civilian walker checks for another within 0.9–2.4 m and
  less than 0.55 m of vertical separation. At least one walker must face the other.
  The pair checks sight at selection and every 15 ticks. Friendly walkers
  within 1.35 m request GANGS in a spare animation slot and can shake
  hands after 30 ticks. Missions can adopt or reclaim this slot. One shared timer runs a 5.2 s exchange with
  alternating gestures and a goodbye, or a 3.2 s argument whose probability
  rises with temper. A lone walker can pause to look around for 2.5 s.
  These are silent PED animations. IDLE_chat, endchat_01, endchat_02
  and the argument gesture animate only upper-body bones. On each side
  of a conversation, pedanim keeps the walker's own idle clip underneath
  these rotations, including during blend-out. A lone road-crossing
  animation has its own root and remains a full-body clip. Scripted
  animations with no root track also keep the underlying pose.
  DEBUG QUICKTEST with `SANOPENDREAS_CHATTEST` compares the root, pelvis,
  leg and hand matrices for both idle sets in `fat:/chat-test.txt`.
  Walkers keep their path targets and
  continue to scan for threats. Task changes and pool removal release both
  participants immediately. The next scan waits four seconds. Interior,
  scripted and grouped actors are excluded. No SCM opcode is required.
- **Tasks**: wander (path graph, lane offset, pauses, side-steps peds / CJ), follow (gang formation), flee (panic sprint
  along nearby links selected away from the threat, walls near CJ), attack (melee FightA_1..3 combo + FIGHTIDLE,
  or gang / cop guns: Gun_stand, aim chance by distance,
  map line of sight), HIT_* reactions, KO_* knock-downs + getup / getup_front, death (KO_shot_* / KO_skid_* / KO_spin_*),
  EV_dive / EV_step out of a car's way, DUCK_cower, handsup. Vehicle impacts use
  a 30-simulation-tick timer independent of attack timing. Collision proofs
  still apply. The SANOPENDREAS_TRAFFICTEST marker reports impact=7 for a hit
  during an attack delay, a suppressed duplicate and a subsequent normal hit.
  Events: CJ's gunshots (civilians flee / cower, hostile gangs
  kill-or-flee as a group, a cop nearby gives a star), aimed at (hands up / flee; hostile gangs kill-or-flee),
  acquaintances (only hostile rivals fight on sight within 10 m, cops chase while
  wanted), damage response by ped type + temper/fear, gang mates join, witnesses of a death flee. AI LOD: peds off
  screen and away from CJ think every 2nd / 4th frame. ARM9 `agentThinkPeriod` uses Q6 XY deltas and
  falls back to float within four Q6 units of 13 or 25 m, or outside its coordinate range.
  Avoidance computes heading vectors only after a candidate passes the box test. Locomotion reads the
  leading cycle's phase for synchronization only when another cycle contributes to the blend.
  For ordinary melee victims the DS CEventDamage approximation starts at
  50 + temper - fear percent, adds 20 when struck while fleeing, subtracts
  30 below 25 health and clamps to 5..95%. A healthy victim committed to
  fighting the same attacker keeps that decision through a combo and get-up.
  Scripted reactions, ignore-player flags and decision makers take precedence.
  These checks only run on damage and do not change sight-based hostility.
- SCM 0634, 0637, 0667, 0672, 06C2, 0713, 074D, 07A3 and 07A5 store
  a decoded AimOrder in the existing sequence union. Each ScriptPed has one
  live order. Foot orders reuse the goal timer and direct walking. 0713
  runs alongside a seated actor’s existing trip. Target removal invalidates
  the order before handles can be reused. Task status and sequence waiting
  use walkActive. 06E3 uses the PED Crouch_Roll_L/R animation track.
  Moving and seated actors retain their ordinary poses. Standing actors use
  the aim or crouch clip. NPC shots share the existing hit and occlusion
  checks. Vehicle hits use fixed damage. The two movement radii, action
  flags and seat-specific drive-by variants are not fully simulated.
- SCM 0635 and 0668 share the foot goal timer, task status and sequence
  scheduler. Script NPCs track an actor or face a fixed point while standing.
  Point shots consume script ammo and generate sound and tracers with map
  occlusion. They do not apply actor damage. 02E0 checks an emitted shot
  during the current simulation frame. 06AB hides the held model without
  changing inventory. 054A gates seated bullet damage. 02E2 and 07DD
  adjust NPC hit probability and delay. 081A affects NPC timing and the local player’s twin-gun stance. 07FE applies the low three move bits to every standing combo
  link for both CJ and NPCs. Zero selects all three. Ground kicks remain
  separate, and style blocks load asynchronously with FightA as fallback.
  0501 lets scripts enable X in a player-driven automobile with a supported
  SMG equipped. Right selects the right side, otherwise the left is used.
  DEBUG QUICKTEST with `SANOPENDREAS_SCMCOMBATTEST` logs task progress,
  ammo use, timeout, cancellation and heap health to `scmcombat.txt`.
- **Los Santos gang relationships**. The native opening mirrors MAIN's 0746
  block at 0xdb5d. Grove likes CJ. Ballas, Vagos and Aztecas dislike him.
  Only the Ballas/Grove and Vagos/Aztecas pairs start at Hate among these
  gangs. Dislike does not initiate a sight attack, but damage still alerts
  nearby allies. Scripted attitudes take precedence. SWEET_4 (Drive-By)
  sets Ballas to Hate toward CJ at 0x90a01. Mission cleanup and save loading
  restore that change from Sweet progress (global 0x710 >= 5).
- **Acquaintance scanner / group decisions** (CPedIntelligence seeing range, GangMbr.ped + RANDOM.grp from
  `data/Decision`): every 2..4 s (`scanT`) a group leader checks CJ within the seeing range (gangs 40 m x0.65 = 26 m,
  others 10 m, cops 30 m), in front and in line of sight (collision cast when near). The group answers the hate event
  with TASK_NONE 500 : KILL_THREATS_BASIC 200 (`ignoreT` holds the whole group until the next scan), gunshots /
  aiming 50:50 kill / flee (`respondAsGroup`). An attacker whose target stays out of sight for 5 s (`lostT`), is
  > 40 m away or has chased 50 s (CTaskComplexSeekEntity) gives up and ignores CJ for 15-30 s; cops are excluded.
  At most two peds strike CJ in melee at once (the others square up in FIGHTIDLE), an AI combo chains to the next
  move with 40%, 60% or 75% odds according to temper minus fear. A recovering
  ambient fighter may guard a frontal punch and counter after 15 ticks if
  confident. Timid civilians below 25 health flee after melee damage. CJ gets up after a non-fatal knockdown. Floor kicks no longer reset the down timer (240 steps cap)
  and a non-fatal hit does not abort the getup. `SANOPENDREAS_PEDTEST` ends with an escape run (the attacker loses CJ).
- **Scripted recovery and threat scanning**. 05BB and 0673 start the hold
  timer when the fall or dive finishes. Negative holds require cancellation.
  Nonfatal ordinary hits preserve a script NPC's recovery task. A directed
  dive covers 2 m in 32 ticks before collision correction. An evasive
  step covers 1.6 m in 20 ticks. Both use the chosen direction even
  when root keys are unavailable. Script actors wait up to 240 ticks
  for a streaming model before dropping a pending fall or dive.
  0688 selects the seated, scripted or
  on-foot scanner flag for each check, including footsteps and nearby shots.
  Re-enabling detection clears the scan delay. Ambient pedestrians check
  predicted vehicle positions before choosing an escape side.
  DEBUG QUICKTEST with `SANOPENDREAS_SCMFALLTEST` logs CJ and NPC recovery,
  task cancellation, secondary animation status, dive displacement and
  the 0946 overlay (recoveryOK=1 on success) in
  `fat:/scmfall.txt`.
- **Player death**. `dieNow` stops CJ's script animation, starts WASTED and plays a directional fall
  with the resident `KO_skid_front` as fallback. Dead players reject new script animations and hold
  the final pose until respawn. `SANOPENDREAS_WASTEDTEST` logs direct health loss, an attempted idle
  override, fatal melee and both hospital restarts to `fat:/wasted.txt`.
- **Fitness and saves**. `player::Fitness` counts active running, sprinting, cycling and swimming
  in 60 Hz ticks. Each 600 active seconds adds 20 to stat 24 (569..1000, 100..176 base HP).
  Changes preserve mission bonuses and missing HP. Stamina uses separate activity intervals.
  The DS conditioning model trades 15 fat for up to 10 muscle per 300 weighted seconds
  (run/cycle 1, swim 2, sprint 3). Hunger consumes fat, then muscle, then HP.
  SCM stats 21..24 use the same values as the HUD and simulation. GMIS v8 appends
  `ds::FitnessProgress` before the outer CRC for training, hunger, body stats, both
  health and armour limits, style and move mask. v2..7 use defaults with caps raised
  to cover saved HP and armour. GMIS v9 uses one former padding byte for the three learned
  styles. Loading v8 retains the previously equipped style. GMIS v10 uses two
  reserved 16-bit fields in RecordV4 for the highest completed Vigilante level
  and cumulative stops. Bits 1–6 of the flags byte store taxi fares up to 50.
  Earlier saves start all three counters at zero. GMIS v11 appends a
  136-byte TurfProgress record with the gang war switch, a hash of ordered
  DPED bounds and two bits per zone (up to 512). Ownership only applies to
  matching layouts. GMIS v12 adds 16 eight-byte GarageProgress records
  before the outer CRC, keyed by stock hideout type. Model, health, heading
  and both paint indices persist. Earlier versions load empty garages.
  GMIS v13 appends 16 GarageTuning records of 22 bytes each for the
  17 upgrade slots, paint index plus one, extra colours and boost charge.
  V12 cars retain their base colours and have no saved upgrades.
  Pool IDs, door motion and active encounters are transient. YOLO does not save.
- **Gyms**. After Ryder, GYM1/2/3 in areas 5/6/7 offer Boxing, Kung Fu and Kickboxing.
  Check both the exterior door name and the area because other shops share the same areas.
  `missions::updateGym` runs a DS circuit at a single marker in each room. Press Y on each
  ready prompt for three reps per set. Walking away cancels the current set. Leaving the
  room, loading or starting a mission clears the visit, animation request and temporary prop.
  Completed sets update stats immediately. Only completed lessons grant styles.
  `Vm::gymReward` reads small windows from GYMDUMB, GYMTREAD, GYMBENCH and GYMBIKE
  in `script.img`. It checks each instruction before running the level-one load, stat gain,
  fat read and conditional fat loss via the regular opcode handlers. The last shadowboxing
  set runs the local gym's 07FE from `main.scm`. The temporary thread maps three globals
  to private locals and borrows an empty stream slot for the duration of the call.
  Changed layouts or a full stream pool leave the set available for retry. The DS sequence
  replaces the PC menus, difficulty levels, daily limit and trainer fight.
  Use `SANOPENDREAS_GYMTEST` with a post-Ryder QUICKTEST SD profile to trace the LS entrance,
  Y presses, stats, style mask and heap in `sanopendreas_gym.txt`.
- **Fighting styles**. R + tap the fist icon cycles Street and learned styles.
  R + B guards against frontal melee
  while standing. The style name appears under the icon while aiming. CJ and scripted peds
  select melee.dat UNARMED_1..4 via 07FE. The animation store requests fight_b/c/d asynchronously
  and uses FightA until ready. A combo keeps its style once started. Muscle adds up to 50%
  to CJ's fist damage (DS approximation). The damage path applies the player factor (0.33),
  NPC defence and reduced friendly damage before armour. Falls and drowning bypass armour.
  The DS landing model scales fall damage with downward speed above 12 units/s.
- **Melee** (`game/melee.h`, default street style): FightA_1/2/3 (+ FightA_G on a body on the
  floor). Each attack press queues at most one follow-up. After applying damage at the hit frame,
  check for a prone target at the chain frame or clip end. This lets a press during the third punch
  queue a floor kick and a press during that kick queue another. The hit frame checks reach again.
  Forward punch motion stops 75 cm from a solid pedestrian and floor kicks stay planted.
  A prone target within 35 cm can overlap CJ's feet after a lunge. Standing hits still require
  a forward target. DEBUG QUICKTEST with `SANOPENDREAS_STOMPTEST` sends five presses and logs the
  combo and health changes to `fat:/stomp.txt`. Base damage
  6/9/15/25 (peds x attackStrength). Victims (peds and CJ, CTaskSimpleBeHit): HitA_n of the attacker's move from the
  front, HIT_L/back/R otherwise, the 3rd move knocks down (KO_skid_* + getup / getup_front), FLOOR_hit(_f) when kicked
  down, KO_* death. NPC hit reactions discard horizontal root travel while preserving
  vertical movement. The animation slot keeps this rule through fade-out, so its remaining
  motion cannot carry over into locomotion. If a nonfatal fall clip cannot load, the NPC first
  tries the smaller FLOOR_hit variant. The resident FIGHTIDLE stance covers missing
  nonfatal reactions. Lethal falls use the resident KO_skid_front (~4 KiB) if the
  requested clip is unavailable. A grounded victim skips to its last frame in that case.
  `finishDeath` clears any remaining blend and invalidates the cached pose so the
  next visible draw samples the landing even if the renderer skipped the fall. CJ: `player::meleeHitBy` (ACT_BEHIT / ACT_DOWN / ACT_GETUP / ACT_DEAD, controls locked) with his
  PAIN_A_CARL generic low / high / death voice; `player::isDown()` makes peds kick.
- **On-foot hand models and poses**. Vehicle exit resyncs the selected
  inventory item. `weaponmodel::update` builds its display list before
  world streaming and retries a failed load after 15 updates. Only a
  completed list is drawn. A reusable 20 KiB STREAM allocation covers
  stock hand models, with an exact-size fallback. YOLO retains the
  buffer when cycling through fists and releases it on session reset.
  Free fire uses the resident standing or moving aim pose for 15 simulation
  ticks after each shot without engaging R lock-on. Crouch and full-body
  actions keep their own clips.
- **Unarmed lock-on**. Hold R on foot to mark a pedestrian in the camera
  cone within 6 m and 1.2 m of CJ's elevation. Occupants and pedestrians
  flagged NoTarget are excluded. Once acquired, the target can move outside
  the initial cone while remaining in the forward half of the camera view
  and within range. A uses the usual strike range and checks the
  marked pedestrian only. Releasing R restores untargeted attacks.
  DEBUG QUICKTEST with `SANOPENDREAS_FISTTEST` logs the target, heading, animation,
  health and release to `fat:/fisttest.txt`.
- **Interactions**: `player.cpp` calls `peds::meleeHit` at each move's hit frame (`peds::downedInFront` picks the kick),
  `peds::bulletHit` before `veh::bulletHit` (headshots x3), `peds::gunShot`, `peds::pushPlayer` in collide();
  `veh::pushPed(.., skip, &hit)` per ped (CPed::KillPedWithCar by speed), `peds::explosion` from BlowUpCar. CJ takes ped
  damage through `player::takeDamage` (armour first); CWanted chaos (`player::registerCrime`, ReportCrimeNow multipliers,
  shared thresholds and regional decay, cleared on WASTED). CPed::CreateDeadPedMoney
  and CreateDeadPedWeaponPickups use separate Item records in the existing
  CPickups pool once a body lands. Green cash bundles and gold equipment icons
  use up to four camera-facing quads each. Walk within 1 m to collect on foot
  after 45 VBlanks. Street drops survive ped removal and expire after 2700
  VBlanks. Ambient firearms give 12 rounds. Script actors honour 087E, their
  inventory count and 0A27 persistent drops. Street drops occupy at most 12
  slots and leave eight slots for scripts. Unplaced rewards remain collectible
  at the body. Test the response curve, expiry, slot reuse and limits with
  `g++ -std=c++17 -Wall -Wextra -Isrc tools/tests/ped_reaction_test.cpp -o /tmp/ped_reaction_test && /tmp/ped_reaction_test`.
  Ped voices PAIN_A_MALE / FEMALE (generic, death, panic), punch / bullet impact sounds, footsteps
  for peds within 13 m.
- **Debug**: REND rows 15-22 (on/off, density, ped poly budget `dbg::opts.pedPolys` 500, spawn, kill all, zone/models,
  drawn/posed, nearest ped task), `peds:` line in hudok, `SANOPENDREAS_PEDTEST` (AGENTS.md). Screenshots show peds flat:
  their textures land in VRAM D, which the capture borrows during that very frame.
- **Cost** (DEBUG -Og, Ganton noon, 8-9 peds): update ~1.6-2 ms, draw ~0.8 ms + ~0.9 ms per pose; 27-29 fps at the spawn.
  `SANOPENDREAS_WORLDTEST` checks paths and traffic after SF -> LV -> northern LV -> countryside teleports:
  each populated test area recovered with visible geometry and nearby graph nodes; peds and traffic
  spawned in all four. The path streamer peaked at 8.5 ms for one SD read, then ~0.2 ms idle;
  heap validation passed. During a teleport the new path cells and ped models take several frames
  to arrive; sparse countryside without pedestrian nodes only spawns road traffic.

## 7. Bottom screen

- `game/hud/subfb.*`: 96 KB RAM backbuffer DMA'd to sub BG3 (B16 bitmap, VRAM C) in vblank.
  Each group of four scanlines tracks one dirty horizontal span aligned to pixel pairs.
  During VBlank, flush and copy each affected row, merging adjacent full-width bands.
  Direct writers use `frame(x, y, w, h)` to mark their bounds. Unbounded `frame()`, clears
  and display initialization request a full copy on the next presentation.
  CPU never writes VRAM mid-frame (no tearing). Debug console printf is the only exception.
- `chud.*` (CHud): clock, money, wanted stars, weapon icon/ammo, bars, zone/vehicle names.
  HUD initialization reserves one 3 KiB RGB15 and alpha buffer for the active
  32×32 inventory icon. Switching items reuses it even after time spent unarmed.
  The fist is only drawn when no icon is specified. Failed reads retry after
  30 frames and the icon area stays blank until the sprite is available.
  Dirty-region drawing: the radar repaints when `radar::signature()` changes (0.5 m position, ~0.35 deg heading,
  range, blips, tile loads, fps once per second; `radar::update()` eases the range and streams tiles every frame),
  and when a changing zone or vehicle name overlaps the radar. Names retain their GXT
  pointer, left anchor and opacity. Both fade timers advance every frame. A radar repaint
  also redraws labels crossing its edge, including their two-pixel outline. The legend
  repaints when either the names or the mission panel clears its pixels.
  The clock and money use independent dirty regions. Clock changes repaint only rows 0–29
  of the stats column. Money changes also invalidate the bars because the amount sets their
  width. The bar and wanted region overlaps the mission panel, so clearing it triggers a
  mission repaint. `subfb::present()` skips DMA when nothing drew (HUD standing still
  ~0.1 ms instead of ~8.7 ms). The frontend bottom screen (`CMenuManager::drawBottom`) is cached the same way by screen /
  map position / tile loads; `invalidateBottom()` when the menu takes the framebuffer back.
  `tools/tests/hud_clock_test.cpp` checks incremental stat drawing against full redraws using the converted fonts.
- `scm::ScriptRadar` holds 64 plain script markers independently of the
  16 sprite slots and the route marker. The host updates attached positions
  after the VM tick. Changes to integer position, area, appearance or size
  invalidate the radar via the marker version. Release and pickup collection
  clear dependent handles. Display bits select a world ring and/or radar
  square. 07E0 toggles the friendly bit. CRadar resolves colour 7 (the
  default for car and character blips) to HUD blue for friends and red
  otherwise. Explicit 0165 palette indices and packed RGBA values remain
  intact. The radar, pause maps and 3D rings share the colour lookup.
  0168 clamps the fill radius to 1–5 pixels. 08FB applies only to
  coordinate markers. 09A6 overrides the area filter. The zoomed and full
  pause maps share the markers and obey 09AC separately from gameplay.
  075B eases toward a 50–900 m range with zero restoring speed-based zoom.
  0904 returns four 8-bit channels from the script HUD palette.
- `radar.*` (CRadar): pre-baked RGB15 tiles from `models/radar.dsrt`, two pools around the player,
  max 12 KB reads/frame. The minimap uses 51 compile-time half-widths for
  its symmetric disc. Each row advances in Q12 texel space with a specialized
  loop for each mip level and looks up a new tile only at a tile boundary.
  ARM9 uses `platform/nds/backend/radar_row.S` in ITCM. Both routines read
  a 12×12 pointer table with RGB15 texels at offset zero in each tile.
  Unsigned local coordinates detect tile exits in either direction. Missing
  tiles use the sea color. Host builds and `SANOPENDREAS_RADAR_CPP` use C++.
  `radar_transform.S` computes the 101 row origins and dispatches the ITCM
  row routines with Q12 coordinates. It scans packed six-byte MapPoint
  records before visiting dynamic garages. Visible map icons use a Q8
  centre and Q16 scaled axes, so an icon can round to the adjacent pixel
  at a boundary. Blips and the north arrow share one heading calculation.
  The affine radar experiment models a
  128×128 sub BG2 in the unused 32 KiB after the visible BG3 rows. A single
  matrix changes sampling at tile and color boundaries. The game keeps BG3
  as the sole HUD bitmap and blends icons over the map in RAM.
  For the optional ROM benchmark add `-DSANOPENDREAS_RADAR_BG2` to the
  `SANOPENDREAS_ASMTEST` flags. This variant clears the BG3 disc to transparent
  and enables a 128×128 B16 BG2 at base 6. It stages a new bitmap on tile
  loads, mip changes or motion beyond four texels from the cached center.
  During VBlank, `hud::present` submits the affine matrix after BG3 and
  defers pending bitmap DMA past line 238. The `bg2` log line counts enabled
  frames, copies, presentation µs, deferrals and overruns per window.
- `hudtex`, `hudfont` (CFont on the framebuffer). `tools/hosthud/` compiles the HUD sources on the
  host with an nds.h stub (`shim.cpp`) and dumps PPMs (`./hosthud [frames] [out.ppm]`,
  `./hosthud shots <prefix>`). Glyph quads are 32*sw wide but advance prop*sw: right-anchored text
  must account for the overhang (`hudfont::print RIGHT`).
  `hud_font.S` packs the single-colour 256×256 A3I5 atlases into two 32 KiB
  maps at load time. Each nibble stores the original three-bit alpha index.
  An eight-byte table per font applies the same integer luminance and alpha
  rounding during glyph sampling. Other texture formats use the full coverage
  decoder. A separable max filter expands outlines using a 32-byte stack row.
  `hud_pixels.S` fills, blends and stamps clipped spans on the RAM framebuffer.
  The 256-pixel stride is fixed. VRAM presentation still runs in VBlank.
  `texture_decode.S` selects a loop for each DTEX format and skips alpha
  writes when only colour is requested. The host HUD keeps scalar paths.
- The mission title/objective and cutscene captions use `STYLE_GOTHIC` (`font1`, also used
  by the main menu's bottom-screen text). Mission lines shrink to fit the 128 px
  right-hand HUD column; captions wrap into up to four bottom-aligned lines
  above the skip prompt.
- `chud::initStep()` is a loading job; `hud::setGameActive()` gates drawing to INGAME;
  `chud::invalidate()` forces a full repaint. `hud::log` keeps a 32-line ring (14 replayed when
  the console is re-initialised on switching back to DEBUG).
- `hud/debugui.*`: tabs LOG PRF MEM GME RND SKY CHT (3 letters + gap, active in yellow): LOG, PRF (fps/cpu/
  sections/polys/loco/map/col/audio/ped/vehicle cost), MEM (regions, tags, VRAM, caches, vehicle/ped models), GME
  (read-only CJ / current vehicle / population state), RND (`dbg::opts` render/sim switches, poly budgets), SKY
  (section 5 state + sky switches). Every action lives in CHT only (no duplicates across tabs). Pages are composed
  into a RAM text buffer every 3rd frame (or on a tap / tab change) and only changed cells are printed: the old
  direct printing blanked and reprinted rows every frame (flicker) and left another tab's text in rows a page
  skipped. `SANOPENDREAS_DBGUITEST` dumps every tab / category to `sanopendreas_dbgui.txt`.
- CHT: bottom category selector CJ / VEH / PEDS / TIME / WRLD / WARP; each category is one list filling rows
  1..21 (`item()` assigns rows; the page arrows on row 22 appear only when a list overflows), touch actions (vehicle picker by type/model, wanted 0..5, money, movement speed, weather,
  clock, population, simulation switches). WARP lists 14 direct-tap exterior locations across
  Los Santos, San Fierro, Las Venturas, countryside and desert; coordinates were checked against
  the baked world collision. `player::teleport` detaches CJ from vehicles, resets motion and camera
  position, then holds simulation until the collision around CJ (`col::nearPending`) has streamed and the
  ground can be probed (300-frame fallback). `dbg::opts.playerSpeedQ` scales CJ's on-foot root displacement
  in quarters (default 4 = x1), without changing vehicle or ped motion.

## 8. Frontend, loading, intro, audio

- Frontend = CMenuManager port (`game/menu/`), PC `aScreens` minus Quit in title/pause, virtual 640x480 through
  sprite2d. Menu textures are GROUP_FRONTEND, freed on Start Game, reloaded on pause.
  The frontend requests A3I5 alpha blending via video::setBlend at VBlank. Glyphs snap to
  DS pixels at the native 16x20 atlas size. Labels and values share a horizontal fit
  when space runs out, and confirmation prompts wrap above the scrolling list.
  Bottom captions use the software font renderer with a direct copy for native cells.
- **New Game modes**. Start Game → New Game uses SCREEN_SELECT_GAME. Story
  Mode keeps the existing story startup and autosave behavior. YOLO Mode
  starts free roam at the Grove Street spawn, bypassing the prologue, story
  objectives and save reads. Pause-menu starts still require confirmation.
  YOLO hides Save and rejects manual and automatic writes. Loading an existing
  story slot exits YOLO. The mode is session-only.
  On a restart, the loading screen releases old actor and vehicle models,
  decoded radar tiles, world sectors, collision records and path pages.
  The static indices stay resident. World, collision and road preloads run
  again at the new spawn, even when both sessions use exterior area 0.
  Direct street starts load the intro BMX when applicable and seed traffic
  before map display lists fragment STREAM. After a prologue, traffic gets
  its first attempt on the first exterior update. Under memory pressure
  civilian cars share an already loaded model.
  After audio initialization, `player::initYoloInventory` fills the native
  categories and equips only the initial selection. Cycling or tapping the
  HUD icon walks the full `k_weps` table, replacing same-slot variants on
  demand. Newly selected variants and empty slots receive 500 rounds where
  applicable. Death and arrest restore the loadout. Story mode keeps the
  usual owned-slot cycle and restart penalties.
- DS frontend draws large, scrollable options on the top screen; the bottom software framebuffer
  shows the panorama/title/control hints on black at boot and a north-up regional map around CJ
  (4 m/pixel, using the existing streamed radar.dsrt tile pool, no global-map allocation) with a small control strip
  while paused. The map submenu supports D-pad/touch panning, L/R legend pages with radar icon sprites
  on the top screen, and X for a full overview read in 4 KB slices into a temporary ~66 KB paletted image.
  `map_points` extracts all exterior IPL entrances (service icons or a generic property icon) to
  `data/map_points.dpoi` v2 (s16 x/y + icon type); radar loads these during HUD init and draws
  them on both map views. The legend lists only types present in the current view, with labels
  resolved from the active GXT (`LG_*` keys from CRadar::GetBlipName), never fixed translations.
  IPL service and generic property icons are hidden until the CHTS WORLD unlock-all-interiors switch.
  `data/entry_exits.denx` v3 contains 376 IPL `enex` records (`tools/portable/enexbuild.c`,
  64 B per record); the loading job reads it into STREAM once per boot. The current
  area is separate from the `enex` destination area, with reciprocal named links and
  an origin record for returning from reused interior layouts. Unpaired area-changing
  or distant warps get a session-only reverse marker at the destination. The entry/exit marker
  uses the original oriented rectangle and height; on arrival, the destination marker
  remains hidden until CJ moves 3.5 m away (0.75 m for Ryder’s shop visits and barber interiors). CJ turns toward a nearby hinged door,
  walks and plays `Walk_DoorPartial`; separate doors rotate around the verified hinge
  on the world-up axis, away from CJ, synchronized with his partial-door clip.
  The `DOOR_LHinge_O` clip animates a door bone, not CJ's skeleton. A door without
  a separate hinged object uses CJ's clip and no object rotation. On hinged
  doors the eye stays on the approach side while CJ turns. The camera
  tests the loaded collision again before fade-in because the normal player
  update pauses during the transition. Indoors the minimum distance is 0.12 m
  and CJ is hidden below 1.35 m to leave a clear view.
  In the area 2 barber, four shaded quads behind the translucent
  `barbersmir1` glass cover the mirror opening in `int_barberA12`.
  This is a static surface without a second scene render.
  The scene then fades
  to black while the area, sectors, display lists, textures and COL records are switched
  and preloaded before fading back in. For up to 150 transition ticks,
  exterior exits prioritize untimed models whose collision bounds lie within
  6 m of the arrival point. The regular readiness test then takes over.
  The ground query also returns the model ID. While its bounding sphere
  contains the camera, the exit floor gets first choice in the ground pass,
  including pavements baked into storefronts. Suspending the world clears
  that preference. If destination streaming/collision/ground cannot
  become ready, the transition returns CJ to the source under black instead of
  dropping him into an unloaded scene. `world::setArea` filters instances to the active
  area plus area 13, and map models/TXDs/COL come from both gta3 and gta_int packs.
  SCM 0x07FB toggles named doors. Exterior doors honor opening hours,
  including overnight ranges. The linked exit stays usable after closing.
  Saves retain named door overrides and the exterior origin. Ryder uses a
  temporary per-branch override. Creating new enex records at runtime is pending.
  The overview is freed on exiting the map; resuming invalidates the dirty-region HUD before it draws again.
  The top screen has no background art or control footer. Spaces in both font
  renderers advance the cursor without drawing the atlas's nonblank space cell. Menu art is
  decoded from fronten2.txd only at boot and released on game start; pause forces
  the bottom screen to GAME mode (SELECT is disabled until the menu closes).
- DS settings only expose D-pad camera follow and touch-look sensitivity in Controls
  (joypad buttons are fixed), music and SFX volume in Audio,
  software screen brightness, minimap legend and subtitles in Display, and
  a session-wide Sounds switch in Performancesettings. Obsolete PC
  settings screens keep empty enum slots to preserve frontend screen IDs. Brightness
  uses libnds `setBrightness(3, level)` for both engines in vblank (−8..+8; this
  changes pixels, not the console's backlight). The SFX slider feeds
  `aesound::setEffectsVolume` via `audio::service` and its preview sound is unpausable.
  The in-game minimap draws the extracted service icons and, when the legend is on,
  shows nearby icon names from GXT in a compact panel next to the radar; its pages
  cycle automatically because L/R are gameplay controls (the pause map still uses
  manual L/R pagination).
- Loading screen (`loadscreen.cpp`): resumable jobs with a 10 ms/frame budget, order:
  free frontend, splash, loading tune, open gta3 + sparse TOC index, player/anim packs, ped anim
  block, CJ (part per slice), player init, weather init, timecyc (weather per slice), sky
  textures (+ first timecycle update), HUD init, zones, script and mission setup, radar prefetch,
  gameplay audio, world index, collision index and model references,
  pedestrian tables and path pages, vehicle data and tracks, nearby world
  models, nearby collision records, ground placement outside cutscenes,
  then the first crowd. Loading path pages before map display lists keeps
  the RYDER2 model request from waiting on a failed pedestrian database. The two resident collision tables need contiguous
  STREAM blocks (~150 and 100 KiB). Reserve them before display lists fragment
  the heap so skipping PROLOG1 retains exterior collision in Jefferson.
  At fade-out, release the splash and loading tune before the final jobs.
  Direct gameplay starts (including disabled cutscenes and YOLO) use the
  freed stereo sample blocks for the first street models. Original scenes
  prepare the driver pose before fade-out and use the freed space for
  the cast and taxi instead. Uploads continue during this
  phase. The memory report runs after the last job.
  Before requesting the cast, suspend the ambient population and discard
  unreferenced pedestrian models. Scene-only actor and car models leave
  the cache when their last instance releases them. Cutscene cars inherit
  the active world area at spawn so the airport taxi passes interior culling.
  `SANOPENDREAS_CUTTEST` logs ready/expected actor and vehicle counts separately
  from the number of vehicles visible in each camera shot.
  **New heavy init work must be a job.**
- Intro: DVID (pal8 256x256 @10 fps + PCM16) runs before GX textures are loaded.
  VRAM A holds two 64 KiB BG3 pages. DMA fills the hidden page, then VBlank switches
  the bitmap base. The affine background scales 256 rows to 192. On exit or skip the
  player restores bank A to texture slot 0 and the previous main display mode.
  The player primes two PCM blocks in a 64 KiB ring before
  `soundPlaySample` at the first picture swap. Absolute frame deadlines follow the
  rounded ARM7 sample timer, so file reads do not accumulate as playback drift.
  Frontend SFX: `game/sfx` on the engine below.

## 8b. Audio (`src/audio/`, CAudioEngine & co)

- **Hardware** (`aehardware`, CAEAudioHardware): BlocksDS/libnds `soundPlaySampleChannel`
  and `soundCaptureStart` over the native ARM7 core. Channels 0..13 = sound
  manager, 14 = stream; channel lifetime is tracked from the sample duration
  because BlocksDS doesn't expose calico's `soundGetActiveChannels`. DSND
  IMA-ADPCM plays natively; loops restart at `1 + loopStart/8` words (the mixer saves the ADPCM
  state there). Volumes use the hardware 7-bit scale converted from the
  engine's linear 11-bit volume (`aesound::volumeFromDb`, quarter-dB table).
  The DS DEBUG audio test captured a 1.25-second stereo WAV with peaks near
  -15 dBFS and no clipped samples; capture halves its requested length if
  STREAM cannot hold both stereo buffers after the world has loaded.
- **Bank loader** (`aebankloader`, CAEBankLoader): per *sound*, not per bank slot. `banks.dsbl`
  + pak bank tables resident (PERM), pak files stay open, bank offset tables in a 16-entry LRU.
  `find(bank, id)` = resident handle or -1 + a queued read (EnsureSoundBankIsLoaded returning
  false); `service()` reads the queue under a time budget. LRU over `AUDIO_CACHE_BYTES` 256 KB,
  entries played by a channel (refs) or pinned never go. In game ~55-140 KB.
  After pinned effects and the stream ring, the loader reserves 64 KiB of
  tagged STREAM memory before world preload. A TLSF heap inside that block
  lets transient samples reuse contiguous space even after map streaming
  fragments the shared heap. It falls back to 32 KiB, 16 KiB, then shared
  STREAM alone. Pinned samples and offset tables prefer shared STREAM.
  The reserve counts toward the audio RAM tag and its samples count toward
  the existing cache limit. `SANOPENDREAS_AUDTEST` logs both heap checks, failed
  bank IDs and reserve usage before disabling audio, while off and 30 frames
  after re-enabling it.
  Under pressure it can reclaim stale map slots outside cutscenes within the
  shared read budget. A sound blocked by a sample or offset table allocation
  can be queued again on demand after 60 VBlanks. Invalid IDs and read errors
  stay failed. Player gear sweeps are requested only by the player car engine.
- **Performancesettings** is available in both title and pause Options.
  Frameskip defaults to Off at boot. A or Right cycles Off, Auto, 1, 2.
  Left cycles backwards. Auto repeats once if the previous rendered gameplay
  iteration took at least three VBlanks. Fixed modes repeat each submitted
  frame for one or two simulation iterations. This trades visual smoothness
  for more CPU time between draws. Test the policy with
  `tools/tests/frameskip_test.cpp` and the pause controls with
  `SANOPENDREAS_PERFMENUTEST`.
  Particles and Flames are independent session switches, both on at boot.
  Particles controls smoke, dust, sparks, spray, splashes and blood. Flames controls
  fire sprites and explosion flashes. Vehicle lights, mission markers, fire damage,
  script handles and timers remain active with either switch off.
  Sounds defaults to On each boot. A toggles it, Left disables it and Right
  enables it. Off stops the mixer and streams, frees sample buffers, the
  empty cache reserve and the stream ring, and skips audio service and vehicle
  sound updates. Bank metadata and volume preferences survive. On restores
  the ring and reserve in game and queues menu and gameplay effects again.
  Stream playback can retry ring allocation on demand. Boot movie playback
  precedes the menu and has its own audio path.
  Cutscenes uses the same controls and defaults to On each boot. Off skips
  prologue loading and mission chains. SCM START reports a skipped, finished
  scene without suspending the VM for a transition. The first original scene
  opens the model pack during loading, including after re-enabling in pause.
  DEBUG QUICKTEST with
  `SANOPENDREAS_PERFMENUTEST` exercises the pause menu and writes `perfmenu.txt`.
- **Sound manager** (`aesoundmanager`, CAESoundManager/CAESound): 32 virtual sounds (`Params` =
  tSoundPlayParams: bank, id, pos, dB, rolloff, speed, variance, flags, owner, event, update
  callback). Per frame: owner `update(sound, playPosMs)` (REQUEST_UPDATES; -1 once at the end),
  CalculateVolume (volume - headroom + `gSoundDistAttenuationTable` (`aeattenuation.inc`) +
  directional mike), pan from the camera basis (FRONT_END: x -1..1). Channels go to the loudest
  (uncancellable keep theirs, frontend beeps first); a lost loop restarts later, a one-shot can only
  start within 100 ms (ADPCM can't be entered mid-stream). START_PERCENTAGE on loops = a start
  delay. Pool full -> the quietest one-shot is stolen. Mix: effects fader (menu SFX volume) +
  `MIX_GAIN_DB` 12 + a sum-of-gains limiter (gun fire). Paused (pause menu): non-UNPAUSABLE
  sounds go silent.
  `backend/audio_mix.S` builds free and stop masks for the 14 hardware channels,
  clamps pan, accumulates the quarter-dB table gains in playback order and
  counts active and physical voices. The temporary 11-bit gains occupy 28
  bytes. The C++ service still applies the limiter and updates hardware.
  The effects and music faders recalculate dB only when their integer
  levels change, including scripted fades.
- **Listener**: `audio::service` builds it from the chase camera (SA axes) every frame;
  GetPositionRelativeToCamera's 0.5 m forward offset.
- **Entities**: `aepedaudio` (HandleFootstepEvent by surface from `data/surfaud.dat` -> FEET
  banks, landing / collapse, punch swing, CJ pain PAIN_A_CARL boxing / high fall), `aeweaponaudio`
  (PlayGunSounds table per gun, reload A/B), `aeweatheraudio` (city noise L/R, wind gusts, rain
  twin loops `aetwinloop` + drops, thunder after CWeather's WhenToPlayLightningSound). Raised from
  `player.cpp` (PlayFootSteps: lead cycle phase crossing 1/15 and 1/2+1/15 with > 0.5 cycle weight;
  ACT_LAND; ACT_PUNCH phase 0.2; fireOne / reload) and `weather.cpp`.
- GET_BEAT_PROXIMITY (07B1) uses the active track's `<id>.dbet` sidecar.
  The CLI and browser preserve up to 1000 pairs of signed milliseconds and
  beat type from the decrypted BEATS header after an 8-byte DBET v1 header.
  Only one table is resident. Offsets -10 through 9 select markers relative
  to the next beat. Results are signed time remaining, type and zero-based
  index, with (0,0,-1) for an unavailable marker. Rebuild audio_streams
  for installations predating the marker files.
- **Mission beats** (0952–0955, 0991) map 14 script IDs to ten tracks in
  `beats.dsst` (175–184). PRELOAD reads directory and duration, PLAY primes the
  shared stream and suspends ambience until completion. Status goes
  directly through stopped (0), loaded (2) and playing (3). Empty tracks stop
  on PLAY. A script or menu pause stops the mixer and rotates the PCM ring on
  resume, preserving the decoder. Muting during a beat keeps time silently
  through the end of that track. Scene transitions and mission cleanup release it.
- **Stream** (`aestream`, CAEStreamingChannel): one mono track from `audio/streams/*.dsst`,
  software IMA-ADPCM into a 16 KB PCM16 ring (the mixer's ADPCM can't loop a ring); play position
  from the CPU timer and the channel timer. The predicted rate applies the same 1000..65000 Hz clamp as `aehw::setFreq`
  to prevent drift on pause. The loader reserves the shared 16 KB PCM ring
  for ambience, cutscenes and mission music. The last ambience track resumes
  from its saved decoder state.
- **Ambience** (`aeambience`, CAEAmbienceTrackManager): sandstorm -> track 167, else the active
  audio zone's track (`audiozones`, `data/maps/audiozon.ipl`, all interiors so far); fades
  -0.4 dB/frame out, starts at -34 dB, +1 dB/frame in.
- **Vehicle audio**. The DS runtime skips station playback, previews, station
  selection and SD radio pack discovery. Holding L still sounds the horn.
  SCM station commands retain per-vehicle state for readback only. Stat 326
  uses the integer stat table. No listening time is accumulated.
  The optional offline radio converters remain available separately.
  `stage-sd` no longer copies their output.
- Loading job `jobAudio` (`audio::initGameStep`: surfaud, audio zones, preload). `EventVol.dat`
  (`[audio_config]` copy section) gives GetDefaultVolume per event.
- Cost: ~0.4 ms/frame idle (4 ambient loops), ~0.6 rain, ~0.9 under M4 fire; soft-float bound.
- Debug: PERF rows 21-22, MEM rows 17-18, `aud:` line in hudok / coltest; `SANOPENDREAS_AUDTEST`
  (AGENTS.md) records the mixer with the capture units to WAVs (`tools/audwav.mjs`).

## 9. Memory (`src/mem/`)

- Regions carved once from the heap (`budget.h`): SYS (picolibc malloc/new), SCRATCH (LIFO
  `mem::Scratch` RAII, spills to STREAM), PERM (bump, never freed), STREAM (TLSF, everything else).
- Every allocation is tagged (`mem::alloc(n, TAG_x)`): sys text model tex anim audio radar hud
  pack world col ped temp. `mem::summary/stats/check`. `mem::Pool<T>` (CPool port) for fixed-count objects.
- Temp file reads go to scratch. Packed font coverage reduces the PERM
  reservation from 256 to 192 KiB. STREAM receives the remaining heap after
  code, static data and reservations. DSi adds 12 MiB.
- For DS builds using `-O2`, Makefile.blocksds compiles only `scm_vm.cpp`
  and `scm_host.cpp` as Thumb with `-Os`. The other ARM9 objects, DSi and
  default `-Og` debug builds keep their normal flags. The private target
  flags keep the shared build signature independent of prerequisite order.
  In the DS SD detail benchmark, STREAM grew from 1828 to 2045 KiB.
  At frame 120 in Ganton, ready models rose from 43 to 60 and cumulative
  model reloads fell from 88 to 0. Extra residency changes traffic and
  polygon load, so compare FPS alongside scene counts.
- PERM is never freed: allocate there only once per boot (guard with a pointer, e.g. timecycle).
- `mem::init` uses BlocksDS `reduceHeapSize()` to reserve SCRATCH, PERM and STREAM,
  leaving a separate 192 KB picolibc heap for stdio/FAT/libstdc++. `tlsf.cpp`
  is portable. If TLSF finds no fit in the rounded class or above, ordinary
  allocations check up to four blocks in the original class before failing.
  `tools/tests/tlsf_fit_test.cpp` covers a fit behind an undersized block
  and 100,000 randomized operations, including aligned allocations.
- Pool budgets for peds/vehicles/objects are already declared in `budget.h`, plus the world ones
  (`WORLD_*`: 192 model slots, 720 KB lists, 320 texture entries, 280 KB map VRAM (rest: vehicles), 96 sectors),
  collision `COL_CACHE_BYTES` 192 KB / `COL_NEAR_MAX` 48 (tag `col`).
- `tex::` slots: 384 (PERM), most of them map textures.

## 10. Asset pipeline (`tools/`)

- `make assets` and `make build` use `build/asset_build`, compiled from
  `tools/portable/asset_build.c` and the same portable C converters as WASM.
  `resources.toml` defines conversion rules; `build/asset_manifest` exports
  a path-free, byte-compatible `web/resources.json` for both CLI and browser.
  The Makefiles and CLI regenerate it when the source changes.
  `make sync SOURCE=/path/to/GTA` stages originals under `game/`, or
  `make assets SOURCE=/path/to/GTA` builds directly from the original install.
  CLI builds produce ROM and asset directories rather than ZIPs; the browser
  exports the SD ZIP. `make sync` stages selected original cutscene IMG entries
  as loose files while the direct build can extract them without staging.
  The independent `radio_streams` section is SD-only.
  C reads large IMG and audio files by range, accepts linked radio files,
  and converts every enabled non-radio section without a scripting-language converter.
  A local full game install produced 391 outputs (~389 MiB) and a validated
  392-entry ROM/SD ZIP, with the SD-only radio stations excluded. The generated
  assets, staged with the code-only DS ROM in an isolated melonDS SD profile,
  booted through the menu and intro to controllable CJ in gameplay.
  The Node browser smoke test also completed a local synthetic original-folder
  conversion and SD ZIP in headless Chromium; an actual Windows selection
  still needs user confirmation. Native C/WASM and the existing output agree
  byte-for-byte for
  world, peds, vehicles, entrances, radar, loose assets, text and all IMG
  entries, including seven DFFs checked against frozen reference conversions.
  MPEG and audio have decoder differences: native Vorbis output matches
  size/structure but differs slightly from browser/WASM bytes for full tracks.
  The C orchestration has a section-level stat-based cache and enforces
  `global.budget_mb` from `resources.toml`; `--force` bypasses the cache.
  It does not prune obsolete outputs or provide per-entry caching. The
  optional legacy Node CLI still supports `list`, `info` and `preview` using
  the same IMG/TXD/DFF/COL C parsers and
  native TXD decoder; PNG previews are written under `build/preview/`.
  The Node suite under `tools/tests/` checks frozen reference outputs and
  native/WASM/browser equivalence. No Makefile asset build, browser
  conversion or Pages deployment invokes the retired tooling. `build/asset_run`
  launches isolated emulator profiles from Makefiles.
  `tools/portable/` contains the C11 conversion core (`make -f tools/portable/Makefile native|wasm`);
  `build/libsanopendreas_assets.so` exposes the same functions to native callers.
  `build/assets_data_cli` is an incremental native orchestration entry point:
  `build/assets_data_cli GTA_FOLDER OUTPUT_DIR [world|peds|vehicles|entry_exits|map_points ...]`
  writes the five generated `data/` assets using the same C conversions as WASM,
  without overwriting existing outputs. It accepts `--bounds X0 Y0 X1 Y1`,
  `--sector N`, and `--no-lods`; the caller supplies the destination directory.
  With no sections it generates all five. `build/asset_build` now handles
  the remaining CLI sections; the browser still uses JS for ZIP export. The data-only native
  binary does not read `web/resources.json`. Its five outputs match
  the current locally built assets byte for byte on the real game directory.
  The native core covers DSPK, DTEX/TXD, IMG indexing, radar, ADPCM, map points, COL, IFP, DFF/DMDL conversion
  (cluster, QEM, wedge and rigid decimation), IDE and IPL text/binary
  records. Browser `img_worker.mjs` reads original IMG entries by range, resolves the
  same `resources.json` rules, runs TXD/DFF/COL/IFP conversion through the unified
  WASM module, and writes the same DSPK format via C callbacks. A mixed
  real-entry sample package matched frozen reference bytes. The pipeline also covers
  native ENEX-to-DENX parsing/packing (`build/enex_cli` for explicit IPL
  paths), autonomous `enexbuild.c` from gta.dat/IPLs
  (`build/enexbuild_cli` and `entrance_worker.mjs`), and
  DENX-to-DPOI map points. A real DENX/DPOI matched native C/WASM and reference bytes.
  The native core also parses COL archives for DWLD collision BVHs, IPL instance planning
  (LOD links, bounds and model filtering), gta.dat section parsing, main/interior IMG
  source lookup, model/TXD parent-table planning, sector bucketing and DWLD binary packing.
  `worldbuild.c` now orchestrates those readers and writers from original files,
  including all COL archives and both IMG files. The autonomous
  `build/worldbuild_cli` accepts the original folder; the browser uses synchronous
  range callbacks in `web/world_worker.mjs` so it need not load the entire
  IMG archives. The complete 35,708,100-byte DWLD matched the frozen reference;
  a bounded real world also matched native C and WASM byte for byte.
  The core also covers
  audio name/lookup tables, Ogg/Vorbis stream metadata and portable
  stb_vorbis v1.22 decoding (`vendor/stb_vorbis.c`, pinned to
  `1ee679ca2ef753a528db5ba6801e1067b40481b8`, locally patched to
  validate stream offsets before pointer arithmetic; vendored SHA-256
  `54fd6a64c05e7267e8950178b9bbe30f4387c921c1bc45f456be5389a698c54e`).
  Native CLI and browser share C encrypted-stream decryption,
  stb_vorbis decoding, stereo-to-mono conversion and DSND encoding. Small PCM
  differences from `ffmpeg` are accepted in media reference tests.
  The C core uses an integer 48-tap/512-phase windowed-sinc FIR kernel
  (`tools/generate_resample_table.mjs` produces its lookup table) to downsample
  to the DS rate without browser-dependent resampling. MPEG-1/MP2 decoding
  uses MIT-licensed `pl_mpeg.h` (pinned to
  `c871f2be022ece7ef4f64230b4fb8e1fb9eb6023`, SHA-256
  `3a8cb30c83c2a1147719c30fe0c8b93da2987aa43140077c575b39aaa75fc2c9`)
  for native/WASM movie conversion. The C route scales YUV frames, builds a
  median-cut 256-colour palette, downsamples decoded audio with the shared FIR
  and packs DVID; comparison with `ffmpeg` allows codec rounding differences.
  The core also covers DSND/DSBK/DSST/DSFX/DSBL audio packing (including native
  `build/audio_pack_cli` for DSFX) and
  encrypted-stream decryption, plus DVEH IDE/handling/special/colour/surface/water/train
  parsing and serialization (`build/veh_cli` from explicit source paths).
  `vehbuild.c` also assembles DVEH from an original folder through
  case-insensitive file callbacks; `build/vehbuild_cli` and browser
  `vehicle_worker.mjs` both use it. A real DVEH matched native/WASM
  byte for byte. The core also contains
  DPED IDE/stats/animation-group/ped+car group/zone/path parsing and graph packing, SCM zone
  population setup, popcycle text parsing and rescaling, model/stat/group tables and
  binary packing. `pedbuild.c` assembles DPED autonomously from the original
  installation; `build/pedbuild_cli` and browser `ped_worker.mjs`
  use this same path. The full 1,543,790-byte DPED matches
  frozen reference bytes, and a bounded real-world DPED matches native C/WASM byte
  for byte. Tests retain frozen hashes for matching non-multimedia formats.
  The CLI and browser both stream DSPK through the portable C writer.
  DFF sphere radii also use the portable reader during DWLD generation.
  `web/` hosts browser-side WASM integration, a streaming ZIP32/ZIP64 writer
  (ZIP64 for original-only PC exports),
  a path-free `resources.json` exported from `resources.toml` by native C, browser
  section/rule resolution checked against frozen rule selections, source-rate Web Audio
  PCM16 rounding/mixing checked against a real `ffmpeg` decode, and
  `web/streams.mjs` for C/WASM decryption, Vorbis decoding, FIR/ADPCM and DSND
  encoding (with browser-local Web Audio as a fallback), and `web/movies.mjs` for native/WASM
  MPEG-to-DVID conversion. The installer can now create the ZIP from the
  original GTA SA folder alone: `index.html`/`style.css` center the folder
  selector and ZIP action, with manual options collapsed, a current-task
  progress bar (indeterminate when no item count is available), and a second
  bar for the overall conversion stages and streamed ZIP entries. If a Windows
  directory picker omits `data/handling.cfg`, `folder.mjs` queries that file
  handle directly; a manual file picker is offered only when it remains missing.
  Workers read IMG archives by range, convert
  world, peds, vehicles, ENEX/DPOI, radar, loose assets and intro movies;
  SFX banks and encrypted Vorbis tracks are read by range and packed by the
  same C/WASM core. Existing `sanopendreas/` files may be combined with locally
  generated missing sections. `showSaveFilePicker` opens on the initial
  click, before asynchronous conversion, and ZIP output is streamed. A
  synthetic original-folder-only install produced a 30-entry ROM/SD ZIP in
  Chromium. Real-source SFX, loose TXD and radar were compared byte for byte
  against native conversion; Vorbis track structures and sizes agree, but
  native/WASM decoder rounding yields small byte differences. A complete local
  game folder also ran through the installer in Chromium: 16,172 gta3
  entries, SFX, streams, cutscene audio, models, world, movies and copied data
  yielded 392 ZIP entries and 408,640,138 bytes with a local SD ROM. That
  verification discarded ZIP writes after checking their sizes and central
  directory names; it did not persist game-derived files or upload them.
  Browser modules export these functions. `build/asset_mirror` verifies the
  latest release's code-only ROM SHA-256 and stages same-origin copies in
  `web/roms/` so a browser can read them; direct GitHub asset URLs do not
  allow cross-origin reads. Neither ROM mirror nor ZIP may include original
  GTA assets. `.github/workflows/pages.yml` builds the browser converters
  with a pinned Emscripten toolchain and deploys `web/` as a Pages artifact on
  main updates or manual dispatches from main after publishing a release
  (`gh workflow run pages.yml --ref main`). When a code-only ROM release exists,
  the workflow verifies its SHA-256 digest and mirrors it into the artifact;
  without a release the installer accepts a local SD ROM instead. Generated
  `.wasm`, module wrappers and mirrored ROMs are ignored by Git and cannot
  be served by a source-branch-only Pages deployment.
- `resources.toml`: `[global]`, `[defaults.<handler>]`, sections (`kind` = img/files/copy/sfx/
  streams/...) with `[[section.rule]]` (`match`, `match_ide`, `match_texture`, `remove`, handler
  overrides). Resolution: defaults -> section -> rules -> global multipliers.
- Readers/converters (`tools/portable/`): IMG, TXD (D3D8/9, DXT, PAL8...), DFF,
  COL, IFP (ANP3/ANPK), audio, video, world, peds and vehicles. `texture.c`/`dtex.c`
  implement mip selection, median-cut palettes and DS texture formats;
  `dmdl.c`/`cluster.c`/`qem.c` implement s16 mesh packing/decimation.
  `web/` orchestrates those same native C functions through WASM, and
  CLI builds call the shared C implementations directly via `build/asset_build`.
- Output formats (details in `ds_formats.h`): DSPK packs (`models/gta3.dspk`, `gta_int.dspk`,
  `player.dspk`, `anim/anim.dspk`) with original entry names; loose files keep lowercased paths;
  `data/**` and `text/*.gxt` verbatim (runtime must lowercase paths read from data files),
  `data/world.dwld` (map placement + collision, sections 6b / 6c);
  `audio/sfx/*.dsfx` + `banks.dsbl`, `audio/streams/*.dsst` (DSND, IMA-ADPCM).
- DSPK: entry names are the original ones (`infernus.dff`), payload in DS format (DMDL, DTXD,
  DCOL, DANM); `.ipl/.dat` inside IMGs copied raw. TOC sorted by FNV-1a(lowercase name),
  16 B/entry in RAM (gta3 = 256 KB, hence the sparse index). DSND = DS IMA-ADPCM (4-byte header,
  nibbles low first) or PCM8/16. `banks.dsbl` maps global bank id -> pak/index.
- World (`kind = "world"`, `tools/portable/worldbuild.c`): gta.dat -> IDE objs/tobj/anim/txdp, IPL inst
  + binary `<ipl>_stream<N>.ipl` from gta3.img and gta_int.img (lod indices point into the text IPL),
  all IPL areas retained, LODs retained (`lods = true`, 100 m linked HD/LOD switching), no `bounds` crop
  (all exterior San Andreas + IPL interiors); only sectors around the player are resident. Ped/traffic
  paths also cover the exterior through a separate streamed DPED v5 graph (section 6e).
  50,935 instances, 13,126 models, ~14,280 sectors and ~34 MB DWLD v7; quaternion
  negated + CMatrix::SetRotate like LoadObjectInstance; model radius from the dff spheres; the
  models' COL records (section 6c) appended after the instances. Render radii include
  each atomic's transformed geometry sphere, including its parent frame chain.
  Not cached per entry (~50 s for the full world; a dff parse per referenced model).
- Map models (rule `match_ide = "data/maps/**/*.ide"`): ratio 0.25 clustering with `min_area 0.85`
  (target grows until 85% of the surface survives) and `max_shift 0.5` m (grow the target
  rather than moving building corners too far, but stop at the existing `max_tris`/area
  output so the polygon budget is not raised without bound); mostly-horizontal geometry (`is_flat`,
  ground/roads/bridge decks) uses `decimate_wedge` instead (`ground_qem`): quadric half-edge
  collapses on the welded mesh, borders locked, seams only collapse wedge-to-wedge, folds rejected
  -> no holes/cracks (clustering kept the area with folded tris and showed the sky through).
  Textures 32 px, ground-ish names (`*road*`, `*pave*`, ...) 64 px. `match_ide` accepts globs.
- Decimation: vertex clustering by default (fast, moves seam verts); `model.decimate = "qem"`
  (player_img) = quadric half-edge collapses with open-edge/UV-seam verts locked and same-bone
  collapses only, so runtime-assembled CJ parts stay crack-free.
- CJ shoulders: after the pose blend `CPed::ShoulderBoneRotation` (bones 301/302 are the deltoids:
  upper-arm matrix with half the twist vs the clavicle). Skipping it = boxy shoulders.
- Intro converter note: ffmpeg's rawvideo pal8 output appends a 1024 B palette per frame; the
  converter detects the stride (slicing at W*H drifts 4 rows/frame).
- `tex4x4` is not used yet.
- Pipeline outputs: `build/assets_cache/` (safe to delete), `build/assets_report.json` (per-entry
  errors), `build/assets_manifest.json` (stale outputs pruned on full builds), `build/preview/`.
- Changing a binary layout: edit the writer AND `ds_formats.h`, bump that format's version.
- Known gaps: 2dfx, night vertex colours, second UV set, material effects, COL face groups and
  shadow meshes, IFP beats; GXT/FXP/SCM copied raw; no tex4x4; DSPK ignores hash collisions;
  `las.ifp` (ANPK) unsupported. Disabled by default: speech paks; the DS runtime omits radio stations.
- The source install is modded: `data/timecyc.dat` is a modded timecycle (both it and
  `_timecyc.dat` differ from stock); runtime uses `timecyc.dat` like the game.

## 11. Optimisation strategies used everywhere

- Fixed point in hot paths (4.12 / 20.12 libnds types); floats remain in gameplay, camera
  and audio. Positive distance roots in player/peds/audio use BlocksDS `hw_sqrtf` (not in IRQ
  handlers), and movement/camera angles use the libnds 4.12 sine/cosine table. A DS emulator
  microbenchmark found ~9x faster roots with no difference across 256 nonnegative inputs and
  ~12x faster trigonometry with at most 0.00027 absolute error over 1024 angles; measure on
  hardware before treating either ratio as definitive. Frequent movement/vehicle headings use
  `trig::atan2` (BlocksDS `atan2_f32`, falling back to `atan2f` if nonzero inputs quantize
  to zero); CJ's Euler extraction retains float precision and pedestrian AI retains its
  more accurate polynomial. Byte-array integer lerps blend tables.
- On ARM9, `anim::matMul` calls the ITCM routine in
  `platform/nds/backend/anim_matmul.S` for bone composition and skin matrices.
  It holds each local row in registers and shifts every signed 64-bit product
  separately by 12 before summing, preserving the C++ result for negative
  fractions. Output must be distinct from both inputs. PC keeps the C++ path.
- `ped_skinning.S` handles the general ARM9 multi-clip blend. It uses the
  first positive-weight quaternion as the reference, accumulates signed
  64-bit translations, and applies the shared reciprocal with a 36-bit
  shift. Single clips and normalized pairs retain the faster pose path.
  The same file resolves pedestrian list addresses for light colour patches.
- Both paths in `anim::blendWorld` use `platform/nds/backend/anim_rotation.S`
  on ARM9. The ITCM routine keeps a quaternion in registers from the two
  Newton steps through the rotation matrix. It checks that all four inputs
  fit signed halfwords before using SMULBB. The Newton path requires the sum
  of individually shifted squares to be in (3277, 5120). Wider inputs and
  lengths outside this interval use `animRotationCpp`, also used on PC.
- On ARM9, `anim::seqRot` clamps the time fraction before using the DS divider
  for intermediate values. The ITCM routine `platform/nds/backend/anim_lerp.S`
  copies the first key at zero weight. Otherwise it uses the dot product sign
  to select the shortest path and computes each component as
  `(a * (4096 - f) + b * signed_f) >> 12`. Halfword loads support both 10-byte
  and 16-byte key strides. PC keeps the C++ interpolation.
- Model read-ahead test: use `DEBUG=1 QUICKTEST=1 OPT="-O2 -DSANOPENDREAS_ASMTEST -DSANOPENDREAS_PREDICTTEST"`.
  This replaces the final ASMTEST timing window and math checks with a 280-frame
  drive. At frame 890 read `sanopendreas_prediction.txt` from the profile's SD root.
  For occupied entry, place an empty `sanopendreas_carjack.txt` in the profile instead of the bike
  marker. Both tests release world models at frame 331. The Greenwood starts with
  a driver and a pending steering and throttle command. CJ starts beside its door
  for the Y press at frame 420. Check that `inReach=1` selects this car.
  Positive `pullFrames` and `driverDraws` confirm that CJ played a pullout clip
  and the renderer submitted the driver during the matching CAR_jacked clip.
  Check that `cleared` and `fallen` are positive and precede `drivingAt`, with `player=1 npc=0`
  and displacement after acceleration. The driving counter requires actual control of the car.
  Place an empty `sanopendreas_bike.txt` in a separate SD profile to ride model
  522 for 500 frames. This bypasses the entry animation and writes at frame
  1110. Check that the bike actually moved.
  `textureState=1` indicates that staged bytes and live VRAM match the texture table.
  The texture report counts cache hits, reuse of unreferenced entries, evictions,
  retries and failed uploads. It records total and peak upload time per VBlank in µs.
  `colMissing` counts frames with missing near collision records,
  `colPending` includes outstanding prefetch requests and `colUs` measures
  average collision update time in microseconds. `empty` counts
  frames with zero map instances and `sparse` counts frames with fewer than
  ten. `patches` counts frames with temporary road triangles. The roads line
  restricts the LOD counters to classified surfaces. A temporary triangle
  does not count as a submitted HD or LOD model.
  Inspect the road in screenshots too, since a frame can contain street
  furniture even when the ground is missing.
  For the control, use the same ROM in a separate profile containing an empty
  `sanopendreas_no_prediction.txt` at its SD root. Check `enabled`, `driving`, `pos`
  and `heap` before comparing totals. `used` counts predictions claimed by the
  visible queue. `ready` counts complete DMDL reads at that point. Model parsing,
  texture loading and GX compilation can still be pending.
  To compare LOD policies, keep prediction enabled in both profiles and place
  an empty `sanopendreas_legacy_lod.txt` in the control SD root. Check `legacy` and
  verify `overflow=0`. Each linked LOD in the coarse frustum contributes one
  sample per frame. Divide `missingBoth` (neither model ready) and `gaps`
  (neither instance submitted) by `samples`. The latter includes tighter
  culling and polygon budget skips, so it can overstate visible holes.
  The GX storage counters report the longest storage call (`storePeak`, us),
  total calls including resumptions, budget yields, maximum additional time
  beyond the streaming budget (`overrun`, us) and failed list commits.
  The render line reports mean times in us and peak 3D time (`worst`).
  `scan` is included in `map`. `reserve` covers pedestrian visibility and sorting.
  Compare models, polygons, vertices and streaming counters alongside timings
  because CPU cost and traffic can change the distance covered in 280 frames.
  In melonDS DS SD, the 280-frame drive before and after the renderer changes
  took 597 and 571 VBlanks. Mean 3D time fell from 15.12 to 12.28 ms with
  39 and 40 map instances drawn per frame. At frame 120 the stationary view
  drew 60 map instances in both runs and used 349 and 324 KiB of map lists.
  Peak world update time rose from 4.53 to 9.46 ms and failed list commits
  rose from one to two. These emulator measurements include debug probes.
- `Makefile.blocksds` links standalone ARM routines from `platform/nds/backend/*.S`.
  Run `python3 tools/tests/arm9_backend_check.py` after an embedded DS build
  with Python Unicorn 2.1+ installed. It executes the linked ARM946E-S
  instructions, checks preserved registers and compares pixels, glyphs,
  textures, matrices and culling with scalar results using the local fonts.
  It also checks streaming audio, pose blends, menu scaling, clothing,
  timecycle colours and the address, width and order of GX register writes.
  The two Q24 candidates in `vector_test.S` are debug-only.
- `water.S` scans signed 16-bit polygon bounds in metres. Comparisons
  expand to 1/128 m and include both edges. This saves 8 bytes per polygon
  in the resident table without changing DVEH. Only rendering filters on
  visibility. Triangle tests use signed 64-bit cross products and quads
  retain both Q12 rounding steps. Flat quads bypass interpolation.
- `weather.S` moves precipitation in 1/256 m units, emits streaks and
  updates splash crowns. C++ still handles vertical wrapping and random
  respawns in drop order. The GX tests check every colour and vertex write.
- `world_camera.S` builds the Q12 camera basis and compares the view cache
  key, ignoring unused vector lanes. C++ checks validity, frustum mode and
  the detail filter. The pause map shares the 64-pixel radar tile routine
  with the rotating HUD, using a constant V coordinate per scanline.
- `texture_cache.S` searches dictionary names with ASCII folding, resolves
  model-local texture indices, selects unreferenced world textures by age
  and checks queued uploads. Vehicle lookup remembers the first free slot
  while searching for a model or generic dictionary hit. The world table
  uses 28 bytes per entry (320 entries on DS). STAGED owns the DTEX buffer
  and READY owns the uploaded texture in the same pointer slot. The source
  offset and size become the GX parameter and palette words after upload.
  Ped and vehicle entries reuse the same pointer slot and occupy 20 and
  24 bytes respectively. These layouts are RAM-only. Standard ASMTEST
  checks `textureState=1` after each window against staged bytes, upload
  bits and VRAM. The MSB-first bitset takes 40 bytes on DS. Reads set a
  bit on staging and both cancellation and upload clear it. During VBlank
  `worldNextUpload` skips empty words with CLZ and visits textures in
  ascending slot order under the original time and byte limits.
- `lighting.S` patches RGB555 actor tints and vehicle DIF_AMB words.
  Each batch returns a bit mask so the caller flushes changed words before
  list DMA. Smoke, flames and light sprites use `gxSpriteQuad`.
  Ground shadows and headlight pools use `gxGroundQuad`, which takes two
  packed XZ corners and generates the opposite two directly in registers.
  Both emit one texture coordinate and two vertex words per corner.
  The linked tests compare colour channels, changed-word masks and the
  exact sequence of register writes, including halfword-aligned vertices.
- `gx_pack.S` writes one- and two-parameter commands and paired
  TEXCOORD/vertex commands into the RAM display list. CJ and ped meshes
  use XY, XZ or YZ when the omitted coordinate matches the last vertex,
  saving one word per match. Each primitive and each matrix change starts
  with VTX_16. Full and short textured pairs share the capacity check
  and header-split logic. The builder checks capacity
  before writing any part of a command or pair. The ARM9 test simulates
  occupied DMA channels and checks source, destination and control writes
  for single lists, linked blocks and empty blocks. `gxMultiply43` loads
  three words at a time for vehicle and passenger matrices. `gxAxisRotation`
  emits nine words directly to the GX port for the selected vehicle axis.
  `skin_build.S` collects part palettes in first-use order, gathers inverse
  binds, computes bind and standing lifts, decodes packed coordinates, and
  stably sorts ped triangles by bone using 64 halfword counters. CJ uses a
  temporary 256-byte slot lookup during part compilation.
- `peddata::PathScan` walks resident PathChunks in cell order and returns
  masks for up to 32 nodes at a time. Ped and road queries share the walker.
  `ped_paths.S` includes isolated nodes for pedestrian proximity queries,
  requires links for spawning and preserves the first zone on area ties.
  Nearest-ped-node and radius-limited road queries use `pedNearMask`
  to reject candidates outside the XY box before soft-float scoring. The box includes an extra eighth
  of a metre on each side for truncation. Spawn sampling bypasses that
  box so the random sample order stays unchanged. The pedestrian route
  search uses `pedRouteSeen` to check four 16-bit IDs at a time in its
  aligned 64-entry queue, followed by up to three single comparisons.
- `agent_proximity.S` filters pedestrian avoidance and player contacts
  with signed XY coordinates in eighths of a metre. Ped separation builds
  a slot-ordered list and packed coordinates on the stack (96 bytes for
  12 peds). A move across a cell boundary refreshes the remaining pair
  mask. Traffic steering and blocking-car queries use Q6 deltas and Q10
  axes to reject distant lateral and rear candidates. Out-of-range inputs
  pass through to `scm::inLane`. The original float tests determine all
  contact responses and lane membership. The ASM test compares 66 pairs
  from 12 synthetic positions for both scans.
  `pedVehicleCandidate` projects XYZ deltas onto the vehicle right and
  forward axes with two metres of padding for rounding and ped radius.
  Radii above one metre and out-of-range components defer to `toLocal`.
  Both script contact queries and physical pushes retain the original
  float bounds, height checks and response order.
  `agentRangeXY` classifies NPC sensing, traffic spawn clearance and
  vehicle physics activation with Q6 deltas and a four-unit margin.
  Inside results carry the deltas for `agentFacing` against the Q12
  libnds heading. Borderline results use the original float comparisons
  to preserve inclusive sight and strict proximity checks. Obstacle
  raycasts still run after a positive facing test. `pedThreatCandidate`
  uses Q14 velocity to skip slow vehicles and conservative dot and cross
  product bounds before pedestrian evasive movement. The ASM test checks
  the masks for radius, facing and evasion over eleven synthetic targets.
- `pedCameraAxes` in `agent_proximity.S` packs nine Q12 coefficients per
  camera update. `pedCull` projects Q6 deltas onto those axes. The original
  float tests decide visibility within half a metre of the nearest plane,
  for radii outside [0, 8) and when any displacement exceeds 128 m.
  `ped_render.S` sorts squared distances stably and compares them with
  100, 400 and 900 square metres to schedule poses without a square root.
  Dragged actors retain zero priority distance. Driver distance rejection
  precedes the frustum test, and passenger seats are checked before pose
  evaluation. For upright pedestrians `gxPedMatrix` combines heading,
  the fixed -90 degree X rotation and translation in a single 4x3 upload.
  Scripted tilts still run between heading and the X rotation.
  `animCopyBindRun` in `ped_skinning.S` copies contiguous runs of missing
  tracks from the bind quaternions and local translations. It stops at the
  first animated node or the end of the skeleton. `pedAnimWeights`
  scans four slots in order, packs active Q12 weights and returns the
  slot mask and count. Ped pose evaluation allocates one scratch Local
  array per active slot (28 bytes per bone per clip). A full-weight
  scripted pose continues to bypass the base clip allocation.
- `vehicle_motion.S` runs the Q8.24 vehicle transforms, contact speed,
  impulses, integration and rest checks in ITCM. The forward transform
  rounds each product, the inverse transform rounds each complete dot
  product, and the position integrator uses signed 64-bit additions.
- `vehicle_collision.S` builds the swept bounds from the Q24 body radius,
  absolute motion components and one metre of padding. It keeps 64-bit
  carries until conversion to collision units. The body response applies
  90% of each displacement to the world position before testing the next
  sphere and returns the relative contact point for impulse calculations.
- `vehicle_contacts.S` checks signed 64-bit position deltas, cached
  wheel planes and Q16 wheel intersections. For each vehicle pair the
  second car's rotated sphere centres occupy up to 120 bytes on the stack.
  The inner loop reuses these centres and recomputes the relative position
  after each response. `vehPairBounds` rejects physical pairs outside
  the smaller of the axis limit and combined radius before testing the
  squared distance. The sphere scans reject separated X/Y intervals
  before computing Q48 distances. Script queries include tangency and
  physical response requires overlap. Mass ratios and rotated centres of
  mass are computed once on first contact. `vehPairSeparate` rounds
  each Q24 displacement separately and updates both world positions
  and their delta before continuing the scan. `collision_math.S`
  also projects sphere centres onto triangle planes and computes full
  64-bit squared distances for edge selection and push-out.
- `stream_queue.S` maintains the stable eight-entry request queues for
  world and collision models. Its two traffic masks filter up to 32
  contiguous resident road nodes at once. Spawn selection also checks
  probability. Both scans visit accepted nodes in ascending index order.
  On a dirty streaming window, `worldSectorRows` maps the 96 sector slots
  into 32 rows of bits on the stack and counts resident sectors and instances.
  `worldSectorNextRow` skips occupied rows and returns missing columns on the
  current ring in ascending bit order. Once the read budget runs out, the first
  valid gap determines whether the inner 3×3 still needs data. Failed loads
  leave budget for later candidates. Windows wider than 32 sectors use linear lookup.
  `worldSectorInstances` counts enabled instances and collects IPL bits,
  then copies the matching records into the exact allocation in file order.
  It converts the basis to GX coordinates, sums the signed heights for the
  sector centre and clears legacy v6 IPL fields.
  C++ applies any active script edits before computing sector bounds.
  The geometry bounds pass keeps the 64-vertex budget checkpoints.
  Translated models reuse packed XYZ extrema from `modelBounds16`.
  Rotated models use `worldRotatedBounds` to merge transformed vertices
  directly into the running bounds. The final extrema determine GX scale.
  The linked ARM checks cover queue order, both road masks, rotated
  bounds, vehicle motion, impulses and rest thresholds.
- `collision_math.S` handles segment transforms, sphere and box bounds,
  triangle rejection, plane distances, edge tests and contact interpolation.
  The paired transform shares the instance matrix across both endpoints.
  The CCW test evaluates (normal × edge) · (hit − vertex) with a 64-bit
  accumulator and the original max-axis edge tolerance. The overlap,
  face bounds, plane and CCW tests run in ITCM. The C++ path remains
  available on non-ARM9 targets. `colRayCu` converts both segment endpoints
  to 1/128 m and reuses equal components on vertical rays. `colNearMask`
  scans up to 32 near instances per call for fixed query boxes and vehicle
  focus, preserving slot order. Sphere push-out retests each instance as
  the centre moves. `colNextLeaf` resumes depth-first BVH traversal from a
  48-entry stack and returns the next overlapping face range. Ground
  patches use `gxGroundFace` to send three halfword-aligned vertices to
  VTX_16 and end traversal once the polygon budget is spent.
  Vehicle geometry scans take extrema of
  packed XYZ halfwords before applying the per-mesh exponent and offset.
  Vehicle display-list compilation uses the same direct-mapped position cache
  as world geometry with 32 entries per part (280 bytes including context
  on the stack). `vehicleTriangleUV` in `gx_cache.S` scales three signed
  pairs with SMULWB/SMULWT, subtracts the shared whole-repeat origin and
  saturates positive coordinates at 32767 before packing. This avoids
  overflowing a 32-bit intermediate at high UV exponents.
  The linked ARM test covers inclusive bounds, edge tolerances, degenerate
  projections, Q16 interpolation and signed coordinate extremes.
- `anim_tracks.S` finds adjacent 10- or 16-byte DANM keys, rejects
  invalid duplicate-time tail keys and matches track tags to skeleton
  nodes. Rotation and translation share a key pair for tracks up to
  256 frames. Longer tracks retain the byte cursor for translation.
  Replacement skins map missing tags to the nearest mapped parent.
- `anim_world.S` walks parent-first poses for one clip, two normalized
  weights or bind matrices, calling the same rotation and matrix kernels.
  It also computes the inverse-bind times world palette. Three or more
  layers and arbitrary weight sums still use the general C++ blend.
- `anim_pose.S` handles translation keys, overlays, bone scaling and
  two positive clip weights summing to 4096. Other blends retain the
  general weighted path. Parent-first composition now uses one local
  matrix on the stack, freeing the old 3072-byte static pose buffer.
  `skin_matrices.S` uploads packed part, indexed ped and remapped ped
  matrices. Each bone restores the entity, sends 24 words to the same
  MATRIX_MULT4x3 port and stores the result in slot 30 minus the bone slot.
- `audio_stream.S` reads each IMA byte once per chunk, handling a leading
  high nibble and a trailing low nibble.
  `audioDecodeIma` accepts a null destination to advance from a seek point
  without a 512-byte discard buffer. The streamer maintains the half-byte
  cursor and flushes the finished ring range for DMA.
  `audioCandidates` scores up to 32 sounds in sixteenths of a dB.
  `audioSelect` retains the original selection swaps on ties and returns
  a bit mask of the winning sounds. Byte IDs save 96 bytes of temporary
  storage. A second mask tracks available channels during assignment,
  respecting the channel reservations for audio capture. The ARM7 still
  mixes the physical voices.
- `timecycle.S` interpolates
  pairs of byte channels with Q8 weights before C++ blends the two
  signed distances.
- `image_rows.S` composites clothing and samples the pause map and
  bottom menu art. The latter caches only the top 128 rows (64 KiB
  instead of 96 KiB) and decodes matching images directly into the cache.
- One melonDS ASMTEST comparison against `df69abd` measured 1385 to
  1178 µs for 128 frame transforms and 39398 to 34982 ticks for 128
  palettes. The walking window drew 2142 then 3755 model instances over
  60 frames. Mean frame time increased from 30.365 to 34.544 ms.
  The crowd window stayed at 33.430 ms. The driving window had
  `inCar=0` in both runs and cannot establish driving performance.
  These runs used different visible sets and provide no hardware FPS measurement.
- DS SD benchmark: build and run with `DEBUG=1 QUICKTEST=1 OPT="-O2 -DSANOPENDREAS_ASMTEST"`.
  Add `-DSANOPENDREAS_ANIM_CPP` or `-DSANOPENDREAS_RADAR_CPP` to OPT to select the C++
  animation or radar path independently. Standard ASMTEST releases the
  visible set before spawning model 492 and attempts direct driver entry
  from frame 420 through 609 while the model and collision data stream in.
  Verify `inCar=60`, a positive entry frame and positive `movedCm` for the
  drive window. This measures planar displacement from frame 610 to 690.
  PREDICTTEST keeps its existing entry sequence. The view test records
  whether the final frame left a valid key, checks that state, then
  primes a cacheable view for the key and invalidation tests. Sector
  streaming can legitimately invalidate the last view during a drive.
  After frame 690,
  interrupt melonDS with SIGINT and inspect `sanopendreas_matrix.txt` and
  `sanopendreas_asm.txt` in the profile's SD root. The former compares 1024 matrices
  and 2053 quaternion cases and times 128 calls (best of eight batches).
  It also checks 1024 ARM radar rows against a per-pixel reference, including
  guard pixels, missing tiles and negative steps. It compares 4156 frustum
  decisions and 8193 quaternion interpolations against C++. The worldXYZ check
  compares 3072 transformed coordinates against the scalar reference for translated
  and rotated frames. The same suite compares 256 frame chains with the scalar
  matrix implementation and 1536 prelit encodings with individual GX commands,
  including short buffers. matrixUs and vertexUs report reference/optimized
  times for 128 transforms and 256 vertices. `cacheUs` compares the previous
  vehicle and world paths with the ARM9 cache including initialization and
  command packing. Each result takes the best of four batches of eight
  parts with 48 corners and 18 distinct positions per part. UV input is
  precomputed. `match=1` indicates matching nonzero display-list hashes.
  Palette tests cover counts 0 through
  256 with both halfword offsets on input and output (1028 comparisons).
  `ticks128` compares scalar and ARM9 timings for 128 full 256-colour palettes
  using the best of eight runs. PREDICTTEST also includes these
  checks in sanopendreas_prediction.txt after recording the route metrics.
  The ASMTEST matrix report also includes `motion ticks128` for one wheel
  segment and eight sphere centres. It compares separate calls with the
  combined ARM9 routines over 128 iterations, taking the best of eight
  batches. `match=1` requires byte-identical endpoints, collision units
  and sphere centres. These timings exclude collision queries and response.
  `wheel3` and `wheel4` time 128 iterations of spring impulse, tyre grip and
  braking demand for a single wheel with three or four active contacts.
  Both C++ and ARM9 kernels run in ITCM. The same 120 comparisons cover
  drive, braking, flipped normals, burst tyres and zero to four contacts.
  The linked ARM tests also check the exact wheel-lock speed threshold.
  Material checks cover 1024 RGB555 channel pairs and 1456 signed UV coordinates. The interpolation
  timings include the fraction calculation at time 3 between keys at 0 and 7.
  The dot and cross tests compare 4132 Q8.24 vector pairs per operation,
  including extreme signed components. Each timing uses the same fixed pair
  in separately compiled C++ and ARM functions with inlining disabled at
  the call boundary. All checks run after the driving window. The rotation benchmark uses one near-unit quaternion, with C++ copy
  plus normalization and conversion timed separately as well as together.
  The latter file records three
  60-frame windows (walking, eight attempted NPC spawns, driving). Frame and
  CPU times are means, pose time and counts are totals. Frame intervals run
  between returns from `swiWaitForVBlank`. The pacing line gives mean time
  in that wait, longest frame and CPU times, frames spanning more than two
  refreshes (`late`) and total refreshes beyond that budget (`extraVBlanks`).
  Compare drawn counts
  and verify `inCar=60` before interpreting differences. Vehicle counters cover
  all fixed steps in each window. `awake` counts simulated vehicles summed across
  steps. `step`, `query` (wheel casts and body contacts) and `pair` (vehicle pair
  loop) are means per step in microseconds. Both subtimings are part of `step`.
  The same run buffers 60 driving samples (frames 630–689) and writes
  `fat:/sanopendreas_drive.csv` at frame 690. The interval begins at the previous
  VBlank return, so it includes the previous HUD transfer, the current CPU
  work and the wait ending this frame. The HUD callback records live counters
  first and fills in latched times on the next callback. The `game:` device
  times read and seek calls during the window, including cached calls.
  Run `python3 tools/drive_profile.py path/to/sanopendreas_drive.csv` for
  nearest-rank p95, late-frame comparisons and the slowest intervals.
  Times overlap. World drawing includes scanning, world updates include GX
  compilation, player time includes vehicle steps, and game I/O can occur
  inside any section. HUD text timers cover the stats and mission blocks.
  The cache line gives hits and misses per window. A build counts as a miss.
  For validation add `-DSANOPENDREAS_CACHECHECK` to the ASMTEST flags. This recomputes
  each hit and compares ordered instances, squared distances, frustum flags and
  hidden detail counts. Check cumulative errors and sector invalidations in
  `sanopendreas_asm.txt` and the final `view` line in `sanopendreas_matrix.txt`. Use a
  separate run without CACHECHECK for timings.
  The traffic line totals driver calls, calls with nearby physics enabled and
  microseconds inside `driveTraffic` for each window.
  The HUD line totals presentations with DMA, bytes copied, upload time in µs and
  uploads ending on a visible scanline (`overruns`) per window.
  The render line reports mean scan and world draw times per frame, including
  scan in draw, plus mean radar map time per actual repaint (all in µs).
  Model, candidate, frustum rejection and repaint counts are window totals.
  Finish all builds before launching a ROM test and wait for melonDS to exit
  and sync the SD image before running `make` again.
- Build once, replay many: GX display lists DMA'd per frame; CPU only touches matrices.
- Patch instead of rebuild: change a few list words (CJ colours) only when the value changes.
- Recompute on change: fog table, HUD blocks (hash), radar only region every frame.
- Never block a frame: loading jobs with a time budget; streaming reads capped per frame.
- Small resident sets: sparse TOC indexes + page LRU, per-entry TXD reads, pinned clip sets.
- Hardware tricks instead of CPU work: constant-depth sky projection, GE lines, hardware fog,
  manual translucent sort, vblank-latched registers.
- Measure: PERF tab (cpu, sections, polys), DEBUG `hudok` marker for headless numbers.

## 12. Porting map (gta-reversed `source/game_sa/`)

Streaming.cpp/StreamingInfo (model streaming), FileLoader.cpp (gta.dat, IDE, IPL), IplStore,
TxdStore, Models/ (ModelInfo), Collision/ (incl. ColourSet), Animation/ (AnimManager),
Audio/ (AEBankLoader, AESoundManager, AEPed/Weapon/WeatherAudioEntity, AmbienceTrackManager,
AudioZones), Renderer.cpp, World.cpp, Entity/, Pools/, Camera.cpp,
Hud.cpp, Radar.cpp, TimeCycle.cpp, Weather.cpp, Clouds.cpp, Coronas.cpp, Clock.cpp, Skidmarks.cpp, WaterLevel.cpp,
`app/app_light.cpp` (lighting setup), Scripts/ (SCM VM), Core/. Vehicles: Automobile.cpp, Bike.cpp, Boat.cpp, Heli.cpp, Plane.cpp, Train.cpp, Vehicle.cpp (ProcessWheel, FlyingControl, ProcessBoatControl), Physical.cpp, cTransmission.cpp, cHandlingDataMgr.cpp,
Audio/Entities/AEVehicleAudioEntity.cpp (section 6d). Ported so far: Clock (in player),
TimeCycle, Weather, Clouds (sky polys + Render), Coronas (sun only), Hud, Radar, MenuManager,
LoadingScreen, Text/Font, ClothesBuilder (CJ), parts of Ped/PlayerPed control, FileLoader
(LoadObjectTypes/LoadObjectInstance/LoadCollisionFile, offline in `worldbuild.c`), a CStreaming/CRenderer
subset (world.cpp), CCollision line/sphere tests + CTempColModels ped spheres (collision.cpp), CPopulation /
CPopCycle / ped tasks / CWanted chaos (section 6e: Population.cpp, PopCycle.cpp, PathFind.cpp, Tasks/TaskTypes/*, Wanted.cpp).
