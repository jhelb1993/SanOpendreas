# Server corrections for thrown grenades

This optional open.mp side script runs the grenade simulation for the
Linux, Vita and 3DS clients. A stock server keeps local prediction.

## Installation on a test server

Copy `gt_projectiles.pwn` to the server's `filterscripts` folder.
From the open.mp server directory on Linux, run

```sh
LD_LIBRARY_PATH="$PWD/qawno" ./qawno/pawncc filterscripts/gt_projectiles.pwn \
  -iqawno/include -ofilterscripts/gt_projectiles.amx
```

Append `"filterscripts/gt_projectiles"` to `pawn.side_scripts` in
`config.json`, preserving existing entries. Restart the test server.
The script advertises itself on spawn and compatible clients subscribe
with `/gtprojectiles`. Reserve that command and message colour
`0x47545000` for this script. Other clients receive the announcement
and no trajectory traffic.

## Collision and authority

The standalone build uses a horizontal surface at the thrower's feet.
For sloped terrain and walls, install a compatible ColAndreas plugin and
include, then define `USE_COLANDREAS` before compiling. The script
initializes ColAndreas on load. Dynamic entities and moving platforms
are outside this collision model. Verify the plugin in the target map
before using the script on a public server.

The server reads on-foot fire edges and normalized camera vectors.
It advances up to 32 throws at 60 Hz and sends corrections roughly every
100 ms to subscribed players within 120 metres in the same interior and
virtual world. It sends the final position at 2.5 seconds. Each client
tracks 16 throws, handles visibility and reports damage. Modes that apply
their own explosion damage need to avoid charging twice.

For a loopback regression use `tools/tests/mp_vehicle.pwn` as the main
mode on port 17777 and launch `PC_TEST_CORRECTIONS=1 build/multiplayer-test --observe`
alongside the Linux walk test with `PC_TEST_JOIN=1 PC_TEST_DRIVE=1
PC_TEST_MP_CAR=1 PC_TEST_MP_HITS=1`. The observer expects two distinct
completed grenade trajectories.


## Vehicle sync demo

Run the vehicle fixture on 127.0.0.1 port 17777. Use /sedan for a four-seat
car, /tow for the truck and trailer, then /detach and /attach. Hold aim
and press interact to board as a passenger or cycle through free seats.
On Linux use right mouse plus E, on Vita L plus Triangle, on 3DS R plus X.
Interact alone exits when stopped with an available door.

For a two-client Linux test, start a fresh fixture, launch
`build/multiplayer-test --traffic` and immediately run
`PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_CAR=1 PC_TEST_MP_TOW=1 build/linux/pc_walk_test game /tmp/drive`.
The observer checks all four sedan seats and packets 209 and 210.

Open `/tests` and choose **Bus passengers**, **Coach passengers** or
**Van rear seats**. Board with aim and interact. Cycle seats with the same
combination and exit with interact alone. The bus and coach keep passengers
hidden once seated. The driver remains visible. Set `PC_TEST_MP_BUS=1`
alongside `PC_TEST_MP_CAR=1` to exercise these cases and check the SCM
seat queries on Linux.

For a vehicle hit regression, run `build/multiplayer-test --car-driver 17777`
and then `build/multiplayer-test --car-shooter 17777` within a second on a
fresh fixture. The driver delays outgoing updates by 10 or 25 ms and drops
every fifth datagram during driving. Both clients must observe 992 HP
after one pistol hit. The test leaves the shooter's bullet packet intact.

### Spectator cameras

Run the vehicle fixture on localhost port 17777. Start a moving peer with
`build/multiplayer-test --spectated 17777` before joining. Open `/tests`
and choose **Watch player**, **Watch Infernus**, **Fixed camera**,
**Side camera** or **Camera path**. **Stop watching** respawns the player
and closes the menu.

Run the Linux regression with the same fixture and peer.

```sh
PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_WATCH=1 build/linux/pc_walk_test game /tmp/watch
```

### Death and respawn

Load `tools/tests/mp_death.pwn` with the shared `mp_test_menu.inc` on the
local open.mp fixture at port 17777. Use `/tests` to die in a car, change
the next spawn, force class selection or deny the next spawn. Each action
waits 650 ms before applying lethal damage. Close the menu and press jump
during the three-second death camera to request another class manually.

```sh
PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_DEATH=1 build/linux/pc_walk_test game /tmp/death
PC_TEST_DRIVE=1 PC_TEST_RULES=1 PC_TEST_DEATH=1 build/linux/pc_walk_test game
```

For the two-client Gun Game test, run `build/multiplayer-test --target`
and `build/multiplayer-test --shooter` against an isolated loopback server.
Set `PC_TEST_COMBAT_PORT` for both processes if the port differs from 7777.

### Chat and network ordering

Run `tools/tests/mp_chat.pwn` with `mp_test_menu.inc` on the loopback server
on port 17777. Open `/tests` to check accent rendering, inline colours,
wrapping and a burst of 16 messages. The fixture echoes typed messages.

```sh
make -j4 build/multiplayer-test
build/multiplayer-test
build/multiplayer-test --chat 17777
PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_CHAT=1 build/linux/pc_walk_test game /tmp/chat
```

The offline network test injects reordered and duplicate messages, an
out-of-order split RPC and stale sequenced updates. The Linux gameplay
test sends `Grüße` and captures the echo. The fixture should log bytes
`71 114 252 223 101`.

### TextDraw sprites and model previews

In the visibility fixture, open `/tests` and toggle **TextDraw demo** to
compare the four text styles and skin 0. **Sign text** toggles a crate
with a centred two-line material. Local font families approximate desktop
fonts. The Linux `PC_TEST_MP_STUNTS` run captures both cases before the
camera and bike checks.

Run `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_STUNT_JUMP=1 build/linux/pc_walk_test game /tmp/stjump`
offline to check the 70 stock registrations, speed threshold, camera,
missed landing, replay and final payout.

Load `tools/tests/mp_preview.pwn` alongside `mp_test_menu.inc` on the
loopback server on port 17777. Open `/tests` and choose **Show previews**.
Click the cyan sprite to change its dictionary and texture. Click either
model to close the panel. The Linux test checks click boundaries, sprite
colour, vehicle paint and the texture update.

```sh
make -j4 -f platform/pc/Makefile build/linux/pc_walk_test
PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_PREVIEW=1 build/linux/pc_walk_test game /tmp/preview
```

Refresh staged Vita and 3DS data to include the LD_* sprite dictionaries.
Only models available in the local archives or world pack can be displayed.

### Pickups

Run `tools/tests/mp_pickups.pwn` with `mp_test_menu.inc`. Open `/tests`
and select **3D pickups**. The menu closes and four collectible items
appear north of the player. The fixture starts the player with 50 health
and no armour. Each contact removes just that pickup and the server
restores health, fills armour, pays $100 or gives an M4 with 120 rounds.
Use `/tests` again to recreate the row or choose another test.
**Contact test** places money at the player. The server confirms RPC 131
and removes the pickup without awarding money. **Clear** removes the row.

With the fixture on loopback port 17777, run the network and offline
checks separately.

```sh
make -j4 -f platform/pc/Makefile build/linux/pc_walk_test
PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_PICKUPS=1 build/linux/pc_walk_test game /tmp/pickups
PC_TEST_DRIVE=1 PC_TEST_RULES=1 PC_TEST_PICKUPS=1 build/linux/pc_walk_test game
```

### Jetpack flight

With the `mp_avatars.pwn` fixture, open `/tests` and click **Jetpack**.
The menu closes so you can steer immediately. Release the controls to
hover. The server logs the start of each ascent from on-foot sync.

| Platform | Rise | Descend | Drop |
|---|---|---|---|
| Linux keyboard | Space | Left Shift | E |
| Vita | Square | Cross | Triangle |
| 3DS | Y | B | X |

Land and stop moving before dropping the pack. Weapons with the
current skill tier's `bAimWithArm` flag can fire in flight. The mixer
plays the local pack and the nearest other pack within 32 metres.

### Parachuting

In the avatar fixture, open `/tests` and select **Parachute**. The server
equips weapon 46 and moves you above Grove Street. Once in freefall, press
jump or fire to deploy. Steer left or right, push forward for a faster
descent or pull back to slow down. Leave room to decelerate before landing.

To check on-foot sync, connect `build/multiplayer-test --parachute PORT`
to the local fixture first and run the menu test from a second client.
Turn right after reaching steady glide. The observer expects freefall,
opening, descent and a right turn within 25 seconds.

### Heavy weapons

Open `/tests` in the avatar fixture. Select **Rocket launcher** for a
straight shot, **Heat seeker** to track a vehicle near the crosshair or
**Flamethrower** for short bursts. **Satchel + remote** supplies charges
and a detonator. Throw one onto a parked car, move away, select the
detonator and fire. Each player can trigger only their own charges.

Run `build/multiplayer-test --heavy PORT` on Linux before the
`PC_TEST_MP_HEAVY=1` walk test to check receipt of the five fire actions.
The observer checks the weapon IDs on a second connection. Projectile
flight and collision use local prediction. The optional grenade script
does not correct these weapons.

## Interior round trips

Run `tools/tests/mp_interiors.pwn` with `mp_test_menu.inc` on a local
open.mp server. Use `/tests` to visit the Johnson house, Burger Shot,
the police station and Grove Street. The fixture sends position and
interior in both orders. For the Linux walk harness set
`PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_INTERIORS=1`
and configure the client for that server. It checks area IDs, position,
ground collision and disconnect from inside the house.

## Server actors

Run `tools/tests/mp_actors.pwn` with `mp_test_menu.inc` on a private
open.mp server. Enter `/tests` for creation, movement, facing, animation,
damage protection, health, virtual world and destruction controls.
The fixture applies reported damage in OnPlayerGiveDamageActor. Other
servers decide their own health rules.

For the Linux walk harness use `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1
PC_TEST_JOIN=1 PC_TEST_MP_ACTORS=1` and a client configuration pointing at
the fixture. Start with an empty server so player 0 and actor 0 coexist.
The test checks animation state, position, angle, damage and stream changes.

## Player visibility and camera targets

Run `tools/tests/mp_visibility.pwn` with `mp_test_menu.inc` and `mp_pickups.pwn`
in the same directory. This combined menu also includes pickups, HUD and
scoreboard tests. Start with an empty
open.mp server. Join with two clients and enter `/tests` on player 0.
Toggle the second player's name and radar marker separately. Track the
moving camera, reset it, then use the four look buttons and **Read targets**
to inspect the server's current IDs. Objects need resident collision data.
The target ray extends 100 metres from the active camera.

For the Linux walk harness set `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1
PC_TEST_JOIN=1 PC_TEST_MP_VISIBILITY=1`. Start
`build/multiplayer-test --visibility-peer PORT` on localhost after
LocalDrive joins. The peer stands at the player test position.

### Object editor

In the same fixture, open `/tests` and choose **Select object** or
**Edit crate**. **Personal crate** creates a player object and **Edit
headwear** edits attachment slot 0. **Cancel in 2s** tests a server reset.
Click a highlighted origin or cycle with left/right and confirm. The
selection packet carries the network ID, model and resolved position.
open.mp resolves object ownership. The shared create message does not
specify scope, so selection defaults to global on the wire.

Use up/down for the active coordinate and left/right to change it.
Backspace switches step size. Enter saves and Escape restores the
original transform. The controller uses the menu directions, delete,
confirm and back. The Vita front touchscreen and mouse use the bottom
toolbar. The 3DS bottom screen has a separate touch grid.
Only accessories offer scale. Object edits send intermediate updates,
while accessory edits report once on save or cancel.

Set `PC_TEST_MP_EDITOR=1` instead of `PC_TEST_MP_VISIBILITY` for the
single-client Linux walk test. It also sends 0BCD and 0BCE from SCM
and checks the server responses in chat.

## Audio streams

`PlayAudioStreamForPlayer` accepts direct HTTP(S) MP3 URLs. Unix clients
need the `curl` executable on PATH. Vita and 3DS use their system HTTP
services. Use the final URL without redirects, playlists, HLS or AAC.
The first request prompts for permission to contact the displayed origin.
Switching origins asks again. Declining blocks streams until disconnect.
`StopAudioStreamForPlayer` stops playback without changing permission.

Run `python3 tools/tests/mp_radio.py` with ffmpeg and lame installed alongside
the `mp_visibility.pwn` test mode. On the same machine open `/tests` and
select **Play radio** for a 24-second synthetic clip, **3D radio** for a
source near the Infernus with a 22-unit radius, or **Stop radio**. Reopen
`/tests` between actions. The fixture listens on 127.0.0.1:17932. For
another device, serve an MP3 at a reachable address and change the URL
in the test mode before compiling it.

With the loopback fixture running, check stereo balance, distance and mute
using `make -j4 -f platform/pc/Makefile build/linux/mp_radio_test` followed
by `build/linux/mp_radio_test`.

## Server HUD and sound

The actor fixture also provides the following buttons under `/tests`.

- **HUD and sound** places a save icon with a world marker and a local
  green dot, shows a two-line countdown and plays sound 1057.
- **Clear icons** removes both slots. **3D sound** plays event 1131
  at the actor spawn.
- **Bubble (2 players)** shows a five-second message to nearby peers.

For a two-client wire test, run `build/multiplayer-test --hud-watch 17949`
and `build/multiplayer-test --hud-send 17949` concurrently. Replace 17949
with the local fixture port. Both clients disconnect automatically.

The shared client loads the optional `audio/sfx/SCRIPT` archive under the
game directory. Copy it separately on Vita and 3DS for mission samples.
The fixture uses GENRL only. Streaming music is separate from sound effects.

## Stunts and camera collision

In `mp_visibility.pwn`, select **Camera crate** from `/tests` at spawn.
Rotate the camera behind the crate. Select the action again to toggle
camera passage while the crate stays solid for movement and shots.
**Stunt bike** puts the driver on an NRG-500 and enables stunt bonuses.
Accelerate and lean back (K or D-pad down) for a wheelie. Brake and
lean forward (I or D-pad up) for a stoppie. **Bonus off** disables payouts.
The local estimate needs 2 seconds and 5 metres followed by a clean landing.
Use `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_STUNTS=1`
with the Linux walk harness against this fixture. The standalone
`PC_TEST_STUNT_JUMP=1` drive test checks the offline jump camera and reward.

## Server physics

Run `tools/tests/mp_physics.pwn` with the shared `mp_test_menu.inc` and
open `/tests`. Select **Low gravity**, **Limit area** and **Launch player**
to test the eastern boundary. **Clear limits** removes the restriction.
Select **Enter car** before testing **Launch car** and **Spin car**.
**Ghost cars** disables vehicle pair collisions and keeps map collisions.
**Reset** restores the fixture defaults.

The Linux walk harness uses `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1
PC_TEST_JOIN=1 PC_TEST_MP_PHYSICS=1` with the client pointed at this
fixture. Use an empty local server with default gravity and no spawn
protection. The test includes a damaging explosion and two car jumps.
