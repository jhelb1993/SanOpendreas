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

In the vehicle fixture, open `/tests` on two clients. Choose **Motorcycle
driver** on one and **Motorcycle passenger** on the other. Both use the
same NRG-500. Run `python3 tools/tests/mp_combat.py ~/OmpServer --bike`
for a two-client collision, rollout and recovery test with the Linux walk
test executable. The driver uses server placement. The passenger walks
to the occupied bike from five metres away using aim and interact.
The second run delays traffic to the passenger by 65–105 ms.
The third also drops every seventeenth packet after the driver connects.

Run `python3 tools/tests/mp_combat.py ~/OmpServer --seats` to check two
players approaching the same driver seat, a manual takeover and a driver
resisting with the horn. Only a successful takeover should display
“Car Jacked!” for one second. Each case starts a fresh local server. The test
uses the Linux walk test executable and delays traffic to the first client.

Run `python3 tools/tests/mp_combat.py ~/OmpServer --collision` with the
Linux walk test built. Two clients compare the parked car's health and
resting position after an offset impact, first on loopback and then with
jitter and packet loss. The driver also changes seats while coasting.
The fixture positions the observer farther away so open.mp accepts the
driver's unoccupied vehicle updates.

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

Run `python3 tools/tests/mp_streaming.py ~/OmpServer --watch` for a
temporary server, moving target and Linux spectator on loopback port
17777. Build `build/multiplayer-test` and `build/linux/pc_walk_test`
first. The server checks the jump button and both axes in packet 212.
The spectator checks camera modes and injects a local vehicle stream-out
and stream-in before returning to normal play.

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
during the death camera to request another class manually. F4 queues the
same choice before death. Shift+F4 disconnects. **Deny next spawn** forces
class selection and rejects the first confirmation. Confirm again to spawn.

The death hold starts after the landing and animation, with a bounded
fallback for missing data. A normal death reuses the approved class.
The Linux harness checks six deaths, seven spawns including the initial
spawn, and six permission requests including one denial.

```sh
python3 tools/tests/mp_streaming.py ~/OmpServer --death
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
build/multiplayer-test --outbox 17777
PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_CHAT=1 build/linux/pc_walk_test game /tmp/chat
```

The offline network test injects reordered and duplicate messages, an
out-of-order split RPC and stale sequenced updates. The Linux gameplay
test sends `Grüße` and captures the echo. The fixture should log bytes
`71 114 252 223 101`.

The `--outbox` test connects to the local `mp_chat.pwn` fixture and sends
100 distinct RPC 119 map positions in one step. The server confirms only
after all 100 have arrived. The transport unit tests also withhold ACKs,
repeat ACK ranges and verify that movement, damage, death and respawn
continue across multiple windows. The send queue has an 8 KiB budget.
A persistent backlog beyond this limit triggers a reconnect.

### Combat and moving cover

Build the Linux test client and run two local clients against temporary
open.mp servers using the server installation directory as the argument.

```sh
make -j4 multiplayer-test
make -j4 -f platform/pc/Makefile build/linux/pc_walk_test
python3 tools/tests/mp_combat.py ~/OmpServer
```

Run `python3 tools/tests/mp_combat.py ~/OmpServer --lag-modes` for a
separate three-server comparison. Both clients report the mode received
in InitGame. Mode 0 checks local fire replay and zero OnPlayerWeaponShot
callbacks. In modes 1 and 2 the server must see four callbacks, four
GIVE reports and four TAKE reports. The clients also compare head and
crouch hit locations.

Run `python3 tools/tests/mp_combat.py ~/OmpServer --vehicle-shots` to
check a door hit followed by a front tyre hit in each lag mode. Both
clients must converge on 992 vehicle HP and one flat tyre. The driver
must send one tyre update. Only modes 1 and 2 send BulletSync.

In the default suite the first pair waits for mutual streaming, then checks three unarmed
contacts, 84 remaining health and both clients seeing the fall and
get-up clips. The second pair runs the knife menu test, first interrupting
the attacker with damage and then breaking contact by moving away.
Only the final attempt should kill the target.

The remaining trials check a moving crate at a simulated impact age of 225 ms,
vehicle obstruction, standing, running, crouching and jumping targets,
and damage reports with 65–105 ms of variable inbound delay. The last
two trials drop every seventeenth inbound datagram on the receiving client.
The final trial increases the added delay to 100–200 ms. Lost bullets may reduce the
receiver's damage reports. The running shot checks head contact (part 9)
on both sides when all four bullets arrive. The first crouch frame checks
that the clients agree on the limb during the stance change. The receiver also checks the
SCM damage source and weapon. Packet 206 has no shot timestamp. A target
that stays in place can still change pose. The multiplayer unit tests cover
delayed headshots before ducking and standing up in both lag modes. When
the same contact fits several widely separated poses, only stable cover
can be used for validation.

For an isolated check of moving cover and SCM damage history, run

```sh
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy PC_TEST_DRIVE=1 PC_TEST_MP_COVER=1 build/linux/pc_walk_test game
```

The test uses a loopback socket. It checks a sliding barrier that turns
through zero degrees, abrupt changes in pose, friendly fire, player ID
999, RPC 138 and restoration of offline damage records. It executes
031D/031E, 051A/051C, 0467 and 054E/054F in the VM.

### Session recovery and protocol coverage

See [TODO_SAMP.md](../../TODO_SAMP.md) for the shared protocol inventory.
Run `python3 tools/multiplayer/check_samp.py` to check receive dispatch and
totals. The optional `--netcode ../open.mp/Shared/NetCode` also checks
message names and IDs. Send directions and parity notes are manually reviewed.
The log prints the first occurrence of each unhandled RPC or packet ID per
connection. The two counters include repeats. IDs 251 and 252 in the
offline test output are synthetic probes.

`make -j4 multiplayer-test` covers cancellation, server changes, retry limits,
rejections, the server clock, legacy vehicle parameters and mode resets.
For the following tests use a dedicated private loopback server with no
password, one spawnable class and no required dialogs. Each command selects
and spawns the player automatically. Replace 18217 with the test port.

* Run `build/multiplayer-test --restart 18217`. After the first spawn,
  enter `gmx` in the test server console. The same socket must reach a
  second spawn. The test uses the non-reconnecting session API.
* Run `build/multiplayer-test --reconnect 18217`. After the first spawn,
  simulate an abrupt outage of that isolated server and restart it on
  the same port. A graceful server disconnect deliberately ends the session.

The frontend retries after 2, 4 and 8 seconds. Back cancels the wait.
Explicit disconnects, bans, invalid passwords and rejected joins end the
attempt. Changing servers clears the previous server's gameplay state.

### Legacy SA:MP menus

Run `tools/tests/mp_visibility.pwn` with `mp_pickups.pwn` and
`mp_test_menu.inc`. Enter `/tests` and choose **Menu tests** at the top left.
The garage menu uses two columns. Nitro is disabled. Move down from Repair
to More options and confirm. Select Back to garage in the one-column menu.
Cancel to receive the server's exit message.

Use the arrows and Enter or Esc on Linux. A left click selects and a
right click cancels. Vita supports front touch and controller input.
3DS uses the D-pad, A and B. The fixture logs selection and exit events.
The Linux walk test accepts `PC_TEST_LEGACY_MENU=1` alongside
`PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_STUNTS=1`.
Use `PC_TEST_800=1` to capture both menus at 800×600.

### Mission music and night lighting

In the visibility fixture choose **Audio tests** from `/tests`. Select a
mission track, reopen the panel to switch tracks or choose **Stop music**.
The four effects below the music controls play once. See the PC README
for the local sound pack. Use **Light camera** in the vehicle fixture
for midnight lighting and **Reset camera** to return to noon.

```sh
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy PC_TEST_DRIVE=1 PC_TEST_AUDIO=1 PC_TEST_MISSION_AUDIO=1 build/linux/pc_walk_test game
```

### TextDraw sprites and model previews

In the visibility fixture, open `/tests` and toggle **TextDraw demo** to
compare the four text styles and skin 0. **Sign text** toggles a crate
with a centred two-line material. The default renderer uses GTA glyphs. To match
specific family names, generate a local pack before staging Vita or 3DS.
Use Python with Pillow and FreeType support. The optional `--system`
flag requires fontconfig and prints the resolved files. Explicit files
override substitutions.

```sh
python3 tools/multiplayer/material_fonts.py --system game/data/mpfonts.bin
python3 tools/multiplayer/material_fonts.py game/data/mpfonts.bin \
    --font "Arial=/path/to/arial.ttf" --bold "Arial=/path/to/arialbd.ttf"
```

Each command writes a complete pack. Use locally licensed fonts. The game
matches ASCII family names without regard to case. Regular faces can supply
synthetic bold. Material text supports CP1252, CR/LF, tabs, `{RRGGBB}`,
`{AARRGGBB}` and GTA colour and newline codes.

The Linux `PC_TEST_MP_STUNTS` run captures both cases before the
camera and bike checks.

Run `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_STUNT_JUMP=1 build/linux/pc_walk_test game /tmp/stjump`
offline to check the 70 stock registrations, speed threshold, camera,
missed landing, replay and final payout.

Load `tools/tests/mp_preview.pwn` alongside `mp_test_menu.inc` on the
loopback server on port 17777. Open `/tests` and choose **Show previews**.
Click the cyan sprite to change its dictionary and texture. Click either
model to close the panel. The Linux test checks click boundaries, sprite
colour, vehicle paint, the texture update and all four font styles.

```sh
make -j4 -f platform/pc/Makefile build/linux/pc_walk_test
PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_PREVIEW=1 build/linux/pc_walk_test game /tmp/preview
```

Refresh staged Vita and 3DS data to include the LD_* sprite dictionaries.
Only models available in the local archives or world pack can be displayed.

### Checkpoints and pickups

Run `python3 tools/tests/mp_streaming.py ~/OmpServer --pickups` after
building the Linux walk harness to start an isolated fixture. In the
standalone pickup menu, **Next checkpoint** cycles through race types
0–8. Look north for a regular checkpoint, a race gate and a green
world marker in map slot 99. The race direction points uphill.
**Clear** removes both checkpoints, the map icon and the pickups.

Run `tools/tests/mp_pickups.pwn` with `mp_test_menu.inc`. Open `/tests`
and select **3D pickups**. The menu closes and four collectible items
appear north of the player. The fixture starts the player with 50 health
and no armour. Each contact removes just that pickup and the server
restores health, fills armour, pays $100 or gives an M4 with 120 rounds.
Use `/tests` again to recreate the row or choose another test.
**Contact test** places a scripted type 1 money pickup at the player. The server confirms RPC 131
and removes the pickup without awarding money. **Clear** removes the row.

In the standalone pickup fixture, **Pool stress** creates 160 display
pickups and 260 radar zones. The last four zones flash. Use **Clear** to
remove both sets. Add `PC_TEST_MP_POOLS=1` to the online pickup check
below to verify the counts and the 128-item rendering budget. The
transport test fills all 4096 pickup slots and 1024 zone slots, checks
reuse and reset, and drives through a pickup with the send window full.

With the fixture on loopback port 17777, run the network and offline
checks separately.

```sh
make -j4 -f platform/pc/Makefile build/linux/pc_walk_test
PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_PICKUPS=1 build/linux/pc_walk_test game /tmp/pickups
PC_TEST_DRIVE=1 PC_TEST_RULES=1 PC_TEST_PICKUPS=1 build/linux/pc_walk_test game
```

### Server-controlled spawn

Run `tools/tests/mp_spawn.pwn` as the main script on a local open.mp
server at 127.0.0.1 port 18330. The first class is reserved. Confirm the
message and press Right to select the second class. Request a spawn,
confirm the server prompt and choose **Release** or **Force spawn**.
After spawning, `/tests` reopens the spectator choice.

To test both paths on Linux, keep the server running and execute

```sh
for mode in release force; do
    SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_SPAWN="$mode" build/linux/pc_walk_test game "/tmp/spawn-$mode" || break
done
```

Each run waits eleven seconds in the first dialog, verifies the camera,
uses SAMPFUNCS 0BD0 to request a spawn and checks 0B61 before, during
and after spectating. Expect one `SPAWN CONFIRMED 23` per run and the
new position from RPC 68. The transport tests also exercise stale
approvals, manual retries and timeouts when the server stops responding.

### Roleplay login and character selection

Run both local roleplay fixtures from the repository root on Linux.

```sh
make -j4 -f platform/pc/Makefile build/linux/pc_walk_test
python3 tools/tests/mp_account.py ~/OmpServer
```

The runner expects the game files in `game/` and a Linux open.mp installation
with qawno and the databases component. It binds temporary servers to
127.0.0.1 on ports 18329 and 18332. The first checks the dialog opcodes
described below. The second registers a test account, selects Chris Hill
and grants $155 via `/tests`. After a server restart it rejects a wrong
password, accepts the public test string and presents the characters
in reverse order with different dialog IDs. The client checks skin 23,
the spawn position and $275. The runner checks that Max West still has $90.

The temporary database holds the nickname and two balances. It is deleted
on exit. The fixture uses a shared public test string and is only suitable
for local testing. Real servers control their own registration and storage.

Run `tools/tests/mp_roleplay.pwn` as the main script on a private open.mp
server. The login is a UI test with a public dummy password. Never enter
a real password. Enter `demo`, select **Max West** to read the rules,
go back, select **Chris Hill** and click **Enter the city** before spawning.
Use `/tests` to reopen the flow. Up and Down scroll by one row. Left and
Right move by eight rows. SDL also accepts Page Up and Page Down.
Vita uses SELECT for the system keyboard and 3DS uses the touch keyboard.

For the automated test bind the server to 127.0.0.1 port 18329 and run

```sh
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_RP=1 build/linux/pc_walk_test game /tmp/rp
```

The test retries a rejected password, verifies masking and a cleared
draft, sends literal colour-like input, navigates a ten-row table and
returns from a long message. It checks SAMPFUNCS 0B47–0B49, 0B4C–0B4E
and 0B54 in the live session. The server accepts the spawn only after
the pre-spawn TextDraw click. Look for `ROLEPLAY CONFIRMED` in its log.

### Avatar actions

After building the Linux walk test and multiplayer test, run
`python3 tools/tests/mp_streaming.py ~/OmpServer --avatars`. The fixture
starts an isolated server on 127.0.0.1 port 17779 with UsePlayerPedAnims.
A second client checks movement, drinks, smoking, the phone release and
the switch to carrying. The rendered client checks the outgoing leg pose
on the player and SWAT rigs.

In `mp_avatars.pwn`, select **Sit down** or **Urinate** from `/tests`,
wait for the loop and select **Clear action** to see the exit. **Phone**
also plays the exit when cleared. SAMPFUNCS 0AFD selects a local action
through the same handler as RPC 88. 0B62 queries a player ID. An unknown
player returns zero and a false condition.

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
ground collision and shop closure on leaving the interior. The Tuning
driver entry puts the player in a Sultan. The automated Linux test
syncs the driver, enters and leaves the shop with SCM 0AFC and
runs SCM 0229, 06ED and 06E7 inside. The server reports
paint 1, colours 45 and 120 and component 1010 through three callbacks.
The test checks the combined cash reward and echoed vehicle state to
detect missing or duplicate submissions. **Manual aim** places a target
off centre for the controller free-aim check. The harness also casts a
ray at the rendered actor and checks the first intersection distance. **Animation test** plays
timed player and actor animations. **Fishing idle** requires the optional
local SAMP archive. Set `PC_TEST_MP_FISH=1` to include it and
`PC_TEST_MP_CLIPS=1` to check every indexed animation through the loader.
The same menu
tests SetPlayerPosFindZ, LinkVehicleToInterior, food and weapon purchases
and OnPlayerClickMap. The shop opens on the server request and uses
local stock and prices. Clerk animations and counter triggers are absent.
Server scripts can override cash, health or weapons.

Press M on Unix or hold D-pad Down and press Back (controller) or Select
(Vita/3DS). Move with the D-pad or arrows and confirm, or click the map
on Unix or tap it on Vita. Back cancels. The callback reports X/Y with
local ground height where loaded and zero elsewhere. No client warp occurs.

### Police radio, plates and statistics

In the same fixture, choose **Police radio** for a report on the local
player. **Plate camera** and **Change plate** set two different plates on
the same Infernus. Use **Reset camera** afterwards. Open the scoreboard
to see local packet totals. Set `PC_TEST_AUDIO=1` alongside the interior
test to check the scanner banks and mixer voice with the Linux dummy audio
driver. Both the scanner SCRIPT archive and vehicle.txd are part of the
existing game data.

`make -j4 multiplayer-test` exercises legacy owner removal and server
statistics using synthetic frames. Stock open.mp does not need either
legacy message. The client never substitutes local totals for server data.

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
The automated test also switches the peer's team, pauses movement
updates for 4.1 seconds and checks that the AFK status clears on resume.
The pause is specific to the test peer. Normal clients can use **Change team**
in the menu to test the new colour without interrupting movement.

Run `python3 tools/tests/mp_streaming.py ~/OmpServer --targets` to launch
both clients and a temporary local server. **Arm pistol** disables
camera reporting. **Reset camera** enables it again. Aim at the actor or the second player and use **Weapon
targets** to check the weapon IDs. Release aim to clear both to 65535.
The local open.mp build reads the weapon player ID in
`GetPlayerCameraTargetPlayer`. The fixture therefore checks the camera
player ID on the client for RPC 168 and reads weapon IDs on the server
for packet 204.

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

Local SCM scripts can use 0AF9 to send chat and slash commands through
the same four-line queue as keyboard input. Each line allows 128 bytes.
Incoming RPC 50 text is displayed without executing commands.

`PlayerPlaySound` uses one replaceable mission voice for IDs 2000 and up.
ID 0 stops the voice and ambience. ID 1 mutes interior ambience and IDs
2–999 request tracks from the local ambience pack. Script effects use
the same handler as SCM 018C.

### Server radio

`PlayAudioStreamForPlayer` accepts direct HTTP(S) MP3, Ogg Vorbis and PCM WAV URLs.
WAV supports 8/16-bit mono or stereo from 8 to 96 kHz. Unix clients
need the `curl` executable on PATH. Vita and 3DS use their system HTTP
services. The client follows up to five redirects and selects the first
M3U entry, PLS File1 or HLS variant. Playlists are limited to 16 KiB
and resolved URLs to 255 bytes. Live and finite HLS playlists support
packed MP3 or ADTS AAC and MPEG-TS audio PES packets. Encrypted segments,
byte ranges and fragmented MP4 are unsupported. Transport errors and
temporary HTTP failures trigger up to three retries with increasing delays.
A partially consumed HLS segment is never replayed automatically.

Enable ADTS AAC with `MP_AAC=1` on each make invocation for Unix, Vita
or 3DS. The first build downloads and verifies FAAD2 2.11.2 into
`build/faad2-2.11.2`. The decoder is GPLv2 or later. See its COPYING file.
Code from FAAD2 is copyright (c) Nero AG, www.nero.com

The first request prompts for permission to contact the displayed origin.
Changing host, scheme or port asks again, including on redirects and playlist entries. Declining blocks streams until disconnect.
`StopAudioStreamForPlayer` stops playback without changing permission.

Run `python3 tools/tests/mp_radio.py` with ffmpeg and lame installed alongside
the `mp_visibility.pwn` test mode. On the same machine open `/tests` and
select **Audio tests > PCM WAV stream** for a one-second clip or
**Audio tests > Ogg Vorbis stream** for a two-second clip. Select
**Play radio** for a 24-second synthetic clip, **3D radio** for a
source near the Infernus with a 22-unit radius, or **Stop radio**. Reopen
`/tests` between actions. The fixture listens on 127.0.0.1:17932. For
another device, serve an MP3 at a reachable address and change the URL
in the test mode before compiling it.

With the loopback fixture running, check stereo balance, distance and mute
using `make -j4 -f platform/pc/Makefile build/linux/mp_radio_test` followed
by `build/linux/mp_radio_test`. Alternatively, `python3 tools/tests/mp_radio.py --test`
starts isolated HTTP and HTTPS servers, runs the Linux test binary and
stops both servers. It needs OpenSSL to issue a temporary loopback certificate.
Build the test with `MP_AAC=1` for the AAC and MPEG-TS cases. The audio
test menu includes M3U redirects, PLS, AAC and HLS examples.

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

## Fighting styles

With `mp_visibility.pwn`, open `/tests` and select **Fighting style**.
Choose Normal, Boxing, Kung Fu, Kneehead, Grabkick or Elbow. Applying a
style equips fists. Hold attack to chain the available strikes. The test
server only changes the requesting player. Normal restores the base combo.

For the Linux walk test use `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1` with
`PC_TEST_JOIN=1 PC_TEST_MP_STUNTS=1 PC_TEST_MP_FIGHT=1` to exercise the
dialog and all six styles. Use `PC_TEST_RULES=1 PC_TEST_FIGHT_RULES=1`
instead for offline opcode 07FE and move masks.

## Dialog and TextDraw test

Run `python3 tools/tests/mp_streaming.py ~/OmpServer --interface` with
`build/multiplayer-test` and `build/linux/pc_walk_test` built. The temporary
server on loopback port 17777 checks the selected row and the name
`Tester`. Two overlapping TextDraws appear in reverse ID order. Release
the left mouse button on **Select me** to finish. The automated run also
checks editing inside a line in all three supported code pages.

## Object surfing

In the visibility fixture, open `/tests` and select **Object surfing**.
The crate waits 1.2 seconds before rising, moving north and rotating 90
degrees. Jump off or walk over the edge to detach. Select the button again
to delete the crate.

For an automated two-client test on Linux, build `build/multiplayer-test`
and `build/linux/pc_walk_test`, then run
`python3 tools/tests/mp_streaming.py ~/OmpServer --platform`.
It starts a temporary open.mp server on loopback port 17777, joins with
a rider and an observer, and closes both clients and the server afterwards.

For a manual two-client check, start `build/multiplayer-test --object-surf PORT`
on the fixture port. Set the Linux client nickname to `LocalDrive` and
use the same server with `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_JOIN=1
PC_TEST_MP_STUNTS=1 PC_TEST_MP_PLATFORM=1` in the walk test. The observer
checks the object ID, constant local offset, world rotation and release. The rider also checks
the vertical displacement and object recreation.

## Stunts and camera collision

In `mp_visibility.pwn`, select **Camera crate** from `/tests` at spawn.
Rotate the camera behind the crate. Select the action again to toggle
camera passage while the crate stays solid for movement and shots.
**Stunt bike** puts the driver on an NRG-500 and enables stunt bonuses.
Accelerate and lean back (K or D-pad down) for a wheelie. Brake and
lean forward (I or D-pad up) for a stoppie. **Bonus off** disables payouts.
Land cleanly after 5 seconds for wheelies or 2 seconds for stoppies and
two-wheel driving. With whole metres and seconds, the respective payouts
are metres / 5, metres / 2 and (metres + seconds) / 2, rounded down.
Use `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_STUNTS=1`
with the Linux walk harness against this fixture. The standalone
`PC_TEST_STUNT_JUMP=1` drive test checks the offline jump camera and reward.

## Vehicle comparisons

Run the Linux walk harness with `PC_TEST_FRONTEND=1 PC_TEST_DRIVE=1`.
Use `PC_TEST_RULES=1 PC_TEST_IMMERSION=1` for SCM 02BF and the Greenwood,
NRG-500, Dinghy, Vortex and Sea Sparrow water checks. Compare the Greenwood
lines from `PC_TEST_ROAD=1` and the online physics test below. Both use
identical model 492 pairs at 2, 12 and 21 m/s against a stationary vehicle.
Use `PC_TEST_STEER=1` separately for steering and throttle checks.

## Server physics

Run `tools/tests/mp_physics.pwn` with the shared `mp_test_menu.inc` and
open `/tests`. Select **Low gravity**, **Limit area** and **Launch player**
to test the eastern boundary. Expect an inward bounce, a one-second
warning and a switch to fists with ammunition preserved. **Clear limits**
removes the restriction.
Select **Enter car** before testing **Launch car** and **Spin car**.
**Ghost cars** disables vehicle pair collisions and keeps map collisions.
**Reset** restores the fixture defaults.

Run the Linux walk harness against a temporary loopback server with
`python3 tools/tests/mp_streaming.py ~/OmpServer --physics`. This checks
the boundary on foot and in a car, gravity, explosion damage, vehicle
collisions and stunt bonuses. It also checks a scripted exit, mid-air
freeze and release, and a ground-seeking teleport out of the car. Run `python3 tools/tests/mp_streaming.py
~/OmpServer --interiors` to check that exterior boundaries do not affect
the house, restaurant or police station. Both fixtures use UDP port 17777.
Run them one at a time.

## Entity streaming

| Client | Remote players | Vehicles | Objects | Extra skin models |
| --- | ---: | ---: | ---: | ---: |
| Desktop | 128 | 64 | 768 | 179 |
| Linux x86 LowEnd and Raspberry Pi | 96 | 32 | 640 | 147 |
| PS Vita | 48 | 20 | 384 | 16 |
| 3DS | 40 | 16 | 320 | 8 |

Objects include attached accessories. Players can share models. When a skin
is unavailable the renderer uses a substitute. Overflow queues preserve incoming updates for up to 200 players, 700
vehicles, 2,000 objects and 2,000 player accessories including active
slots. Each object retains up to 16 material overrides. Additional IDs need
another server stream-in. Every 100 ms the client promotes nearby entries
in batches while keeping the current vehicle and surf support active.
Overflow memory is released when each queue drains.

### Object and material stress test

Run on Linux with the path to an open.mp installation containing qawno.

```sh
make -j4 multiplayer-test
python3 tools/tests/mp_streaming.py ~/OmpServer
```

The runner starts a temporary server at 127.0.0.1 on port 18333 and
uses the shared protocol client. The server enables DL and disables
classic clients to allow object ID 1000. No custom assets are required.
The client uses the same `/tests` menu available in `mp_streaming.pwn`.
Run it with one client on an isolated server. The menu loads 500 global
and 500 personal objects in batches. Each has a texture and a text
material. The client checks both active and deferred entries, then
prioritizes the nearest object. The second action changes virtual world
and interior, replaces the nearest personal object and assigns text to
slot 15. The last action clears both pools and returns outside.
The server explicitly controls replacement and removal across worlds.

The separate synthetic test fills 2,000 objects with all 32,000
overrides and checks camera attachment, editor cancellation and reset.
These counts measure retained client state. Active draw limits still
apply. The fixture extends beyond the original map to X=4493.
RPC 17 restricts exterior movement independently of streamed objects.

With the Linux pc_walk_test built and game data installed, run
`python3 tools/tests/mp_streaming.py ~/OmpServer --world` on loopback
port 17778. In mp_world.pwn the same destinations are available under
`/tests` as **High platform**, **Underground** and **Return to Grove**.
The client checks the destination floor, player height after landing,
material changes and reset of server bounds. **Turn 270 degrees** and
**Shift mid-move** check that a position and rotation correction during
travel keeps the destination and the collision follows the crate.
**Stop crate** compares the final position and rotation with the server
and verifies that the crate stays solid at its stopped position.

### Stopping moving objects

RPC 122 transmits only the object ID. The client uses the original receipt
time even if a missing ordered packet delays processing. Different network
delays for the move and stop packets can still affect the final pose.

Server owners can copy `tools/multiplayer/stop_object.inc` into the Pawn
include directory and use the matching helper in place of the native stop.

```pawn
#include <open.mp>
#include <stop_object.inc>

// Global object
StopObjectSynced(objectid);

// Player object
StopPlayerObjectSynced(playerid, objectid);
```

Each helper stops the object, reads its current server pose, and sends
the final position and rotation with standard RPCs 45 and 46. This also
works with clients that only understand the standard protocol.

On the visibility test server, open `/tests` and click **Streaming test**
to add 24 actors, 63 vehicles and 36 crates. Click again to remove them. These entities
are visible to other clients and disappear when the owner disconnects.
Set `PC_TEST_MP_STREAM=1` with `PC_TEST_MP_STUNTS=1` in the Linux join
test to exercise two cycles. Each sample warms up for 12 frames and averages
40 frames at 640×360, including world rendering, HUD and GPU completion.
The log includes the process RSS high-water mark, session size and exact
actor skin count. Vehicle counters separate full meshes, low-detail
meshes and culled cars. After the first sample the camera looks across
the vehicle rows and then away. Check the `vehicle-lod` capture for the
transition and the log for both detail levels. The second cycle checks
slot reuse. The test also limits the Linux skin cache to eight slots
to verify shared model priority and recovery. The multiplayer unit test
separately fills the player, vehicle and object pools and checks deferred
updates, removal and slot reuse.

### Synthetic crowd checks on Linux

Run these from the repository root with the legacy protocol tables available.

```sh
make -j4 HOST_CXX_MP="c++ -O2" build/multiplayer-test
build/multiplayer-test --crowd
make -j4 -f platform/pc/Makefile build/linux/pc_walk_test
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy PC_TEST_DRIVE=1 PC_TEST_MP_CROWD=1 build/linux/pc_walk_test game
```

The first test times 200 update sweeps at 50, 100 and 200 remote players,
with 175, 350 and 700 vehicles and 250, 500 and 1,000 objects respectively.
It sends player skin and vehicle health RPCs through the datagram decoder
and calls the scene handler for object positions. It then drains the queues
and checks the final state of every entity and the release of world memory.

The second test injects a static crowd with one car per five players and
five objects per player. Outgoing traffic stays on a temporary loopback
socket. Each stage renders 20 warm-up and 40 timed frames at 640×360,
including the HUD and GPU completion. The log reports active counts,
mean FPS, 95th percentile frame time and process peak RSS across stages.
The test counts reused poses and suppressed
name tags and checks a distant view for reduced triangle counts. Pass a
file prefix after `game` for PPM captures at each stage. The shared skin
and vehicle model keep asset variation low. These figures
depend on the host GL driver and exclude live server latency.

### Vehicle and object streaming priority

Run the same Linux walk test with `PC_TEST_MP_PRIORITY=1` in place of
`PC_TEST_MP_CROWD=1`. It requests eight car and bike models twice each,
measures the first and last ready ticks, and cycles the Infernus out of
range four times. Re-entry after eight ticks must need no loader work.
After 61 unused ticks the model must be gone. The test checks that cars
share generic textures, re-entry keeps reference counts stable and
clearing the online fleet restores the original counts. Run with
`PC_TEST_MODELS=1` separately to load all 212 vehicles and check that
shutdown releases every generic texture and dictionary reader.

The second phase creates
eight stock objects from farthest to nearest with two mesh reads per
frame. It checks that the closest model loads on frame one, the read
limit holds, and the scene slots and draw order stay stable.

## Sultan tuning

On the visibility test server open `/tests` and choose **Sultan tuning**.
Successive clicks spawn a Sultan with eight upgrades, switch its colours
and paintjob, restore the stock car, then remove it. Disconnecting cleans
up the test car. The kit includes side skirts, exhaust, rims, spoiler,
both bumpers, nitrous and hydraulics.

| Input | Nitrous while accelerating | Toggle height | Tilt |
| --- | --- | --- | --- |
| Linux | W + left mouse | H | I / K |
| Controller | RT + LB + RB | Left stick click | D-pad up / down |
| Vita | Cross + L + R | D-pad left | D-pad up / down |
| 3DS | B + R + A | L + R | L + D-pad up / down |

Use `PC_TEST_MP_TUNING=1` with the Linux join and stunt test flags to
verify the four clicks. The offline driving test uses `PC_TEST_RULES=1`
and `PC_TEST_TUNING=1` to exercise SCM requests, fitting, paint snapshots,
model extras, charge consumption and actual chassis movement.

### Teams and vehicle death

Run the visibility fixture and open `/tests`. **Change team** cycles
through blue (0), red (1) and no team (255). With two players, compare
gunfire on the same team and on different teams. **Vehicle death**
creates a Landstalker with 125 HP. Wait five seconds for the explosion.
As an observer you should see no death callback. Within 15 seconds, select
the same button again to repair the car and take the wheel. Select it a
third time to leave the car and start another fire. Expect one server
callback after the second explosion. A fourth click clears the vehicle.
Run this sequence with `python3 tools/tests/mp_streaming.py ~/OmpServer --wreck`.

The Linux multiplayer test accepts `--team-target PORT` and
`--team-shooter PORT` on two clients. For the driver and shooter test,
compile the fixture with `TEST_TEAM_FF` set to 0 or 1 and set
`PC_TEST_TEAM_FF` to the same value on both clients. The offline walk
test uses `PC_TEST_WRECK` with drive and rules enabled. The online
walk test uses `PC_TEST_MP_WRECK` with the stunts fixture enabled.

### Paired knife attack

Use two clients on the visibility server. In `/tests`, one player picks
**Knife target** and stays still. The other picks **Knife attacker**,
aims at the target's back and attacks. Both are on team 0 with 50 armour.
The server should log one knife kill. Ordinary attacks remain subject to
team protection. The clients identify the victim independently, so
crowded scenes and delayed snapshots can disagree.

For the Linux walk test use two separate configuration directories and
nicknames, with `PC_TEST_FRONTEND=1 PC_TEST_JOIN=1 PC_TEST_DRIVE=1
PC_TEST_MP_STUNTS=1`. Start `PC_TEST_MP_KNIFE=target` first, then
`PC_TEST_MP_KNIFE=attacker`. The test selects both menu entries, checks
the local clip name, phase and duration through the SCM host, and
verifies the victim's reaction, death pose and weapon ID.

### Motion and projectile regression tests

Run `build/multiplayer-test` for synthetic foot and driver snapshots.
The `--car-driver` and `--car-shooter` clients also test decoded velocities
against the visibility fixture. The driver skips every fifth datagram
and alternates 10 and 25 ms of extra send delay.

For an end-to-end RPG comparison, run `tools/tests/mp_avatars.pwn` on an
empty local server bound to 127.0.0.1. Build the Linux walk test, then
run `python3 tools/tests/mp_trajectory.py PORT` from the repository root.
The harness uses the same port on 127.0.0.2 and 127.0.0.3 for the observer, creates
temporary profiles and selects **Rocket launcher** from `/tests`.
Use `--weapon 36` for the heat seeker on the same fixed line of fire
or `--weapon 39` for a satchel charge followed by its detonator.
After a baseline run, the relay delays server traffic to the observer
by 65–105 ms and drops every seventeenth datagram during the second run.
It compares positions at matching projectile ages and the final blast
positions within 10 cm. This measures spatial agreement for one fixed
shot. It does not measure how long a remote client takes to see the shot.

### Timing regression tests

Run `make -j4 multiplayer-test` with the open.mp protocol tables available.
The fake transport feeds encoded on-foot and driver packets at 20 Hz with
simulated round trips of 50, 100, 150, 200, 250 and 300 ms. Each run drops
a burst of 1, 5 or 10 out of 100 snapshots and delivers some packets out
of order. The test checks accepted message numbers, forward foot travel,
vehicle catch-up and final positions at 100 Hz. On the straight course
it also rejects backwards steps larger than 1 mm. A separate constant
30 m/s run measures the display offset from the predicted target at
10, 20, 30, 60 and 120 Hz. This excludes network delay. Collision tests
cover capped residual velocity, new driver samples and ownership changes.
Separate cases cover
reordered bullets, seat updates and exit events, and hit matching across
clock wrap, teleports and gaps in pose history. These are deterministic
simulations. They do not measure public server latency.

### Input monitor

Compile `tools/tests/mp_keys.pwn` as a standalone open.mp game mode.
Join and type `/tests` to switch between on foot, driver and passenger or
toggle the chat display. The server prints key changes and signed axes.
For the automated test, bind that mode to 127.0.0.1 on port 18331 and run

```sh
PC_TEST_DRIVE=1 PC_TEST_JOIN=1 PC_TEST_MP_KEYS=1 build/linux/pc_walk_test game /tmp/keys
```

The Linux test checks the three SCM input queries and requires a press
and release echoed by the server in each role.

### Server compatibility check

Run the input monitor above as the main mode on a local server with the
query service enabled. Run `build/multiplayer-test --compat 18331` once
per server, replacing the port as needed. This test targets loopback only.
It reports the optional version rule and player list, then makes a single
join attempt. Success requires a class, spawn and the input monitor's
response to `/tests`. No game assets or graphical client are required.

| Linux server package | Public version rule | Info and player list | Join result |
|---|---|---|---|
| open.mp 1.6.7.3218 | omp 1.6.7.3218 | Passed | Spawn and dialog confirmed |
| SA:MP 0.3.7 R2-1 | 0.3.7-R2 | Passed | Unsupported server authentication |
| SA:MP 0.3.7 R2-2-1 | 0.3.7-R2 | Passed | Unsupported server authentication |

The classic builds came from the [sampctl runtime catalog](https://github.com/sampctl/runtimes/blob/master/runtimes.json).
Their version strings are identical. Keep the package identifier with the
test results. The server executables are external test inputs.

### Motion regression

Build the Linux walk test and run the paired gait checks with original
game files in `game/`. Each run starts an isolated server on 127.0.0.1
port 17779 and two clients. The first uses skin 285's movement group.
The second enables `UsePlayerPedAnims` for both clients.

```sh
make -j4 -f platform/pc/Makefile build/linux/pc_walk_test
python3 tools/tests/mp_streaming.py ~/OmpServer --gait swat
python3 tools/tests/mp_streaming.py ~/OmpServer --gait player
```

The tests read local and remote animation times through the SCM host.
They check phase continuity across walk, run and sprint changes, left
and right jump launches and the return to idle. Local free movement
uses 2.6, 4.5 and 7.4 m/s before input scaling. The reconstructed client
uses the game's ped simulation, so these local rates have not been
verified against an original Windows session.

Run `make -j4 multiplayer-test` on Linux. The synthetic test sends 100
snapshots at 20 Hz for a runner at 5 m/s and a car at 40 m/s. It varies
simulated RTT from 50 to 300 ms in 50 ms steps, adds jitter and reordering,
and drops one contiguous burst of 1, 5 or 10 snapshots. It samples motion
at 100 Hz. Each loss row pools six runs. The position reference subtracts
nominal one-way delay plus the 50 ms interpolation interval for the runner.
The speed column measures root mean square error against the scripted speed.

| Burst loss | Runner speed error (m/s) | Car speed error (m/s) | Runner mean position error (m) | Car mean position error (m) |
|---|---|---|---|---|
| 1% | 2.095 → 1.378 | 13.078 → 6.598 | 0.080 → 0.063 | 0.549 → 0.435 |
| 5% | 2.424 → 2.031 | 16.592 → 11.770 | 0.100 → 0.109 | 0.689 → 0.617 |
| 10% | 10.540 → 3.032 | 26.123 → 20.049 | 0.173 → 0.250 | 1.523 → 1.604 |

These are Linux results before and after adaptive interpolation. Smoother
recovery after the longest burst costs some tracking accuracy. The packet
simulation excludes rendering, physical Wi-Fi and server processing.
