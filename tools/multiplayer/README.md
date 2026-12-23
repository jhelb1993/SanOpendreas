# open.mp multiplayer tests

**Only open.mp servers are supported.** Classic SA:MP servers can respond
to browser queries. The [classic connection tests](#server-compatibility-check)
document why they remain unsupported. References to SA:MP below describe
protocol features, test inputs and the Windows reference client.

## Reliable message delivery

The ordered queue shares its budget across channels. Split messages have
a separate budget until assembled. Payloads allocate on demand. The table
excludes metadata and the temporary contiguous copy during assembly.

| Build | Ordered entries | Ordered payload | Split groups | Per group |
| --- | ---: | ---: | ---: | ---: |
| 3DS, Vita | 128 | 64 KiB | 4 | 16 KiB |
| Low-end, Android, Switch | 256 | 128 KiB | 8 | 32 KiB |
| Default | 512 | 256 KiB | 16 | 64 KiB |

Run `make multiplayer-test` for queue saturation, duplicate handling,
64-piece reassembly, wraparound, channel isolation and timeout checks.
Run `python3 tools/tests/mp_compat.py ~/OmpServer --burst` on Linux to
send four 3,500-character dialogs after spawn. The test drops one incoming
datagram and reverses two more. It checks four deliveries and the final
dialog contents for protocols 4057 and 4062 with legacy and encrypted
open.mp receive modes. The fault injection runs only in the test client.

## Large model lists

Run `make multiplayer-test` to exercise all 39,001 open.mp artwork slots
with synthetic RPC 179 messages. The test also checks growth, holes,
replacements, deletion of slot zero, excess counts and session reset.

For a live Linux check with local game data, run

```sh
make -j4 -f platform/pc/Makefile build/linux/pc_walk_test
python3 tools/tests/mp_custom_models.py ~/OmpServer
```

The valid and broken fixtures register 600 additional objects sharing files,
then a skin and two objects. The test checks rendering and fallback above slot
511. The valid fixture also switches worlds and checks collision and cache
reuse. The stock and invalid collision fixtures keep three records to cover
inline storage. The server and its artwork files are temporary.

After `make multiplayer-test`, run
`python3 tools/tests/mp_custom_models.py ~/OmpServer --full` separately
on the same loopback port. This optional stress test registers every
allowed object and skin ID on open.mp and reuses four local files.
The headless Linux client must reach spawn with 39,001 records and no
server ACK rate warnings. This measures list handling and file reuse.
It does not load 39,001 distinct meshes into memory.

## Custom map collision

The custom object renderer and the packed collision cache have independent
limits. Packed data grows with demand. The byte limit applies to retained
records after a pass and excludes the source DFF, parser scratch and metadata.

| Build | Mesh slots | Collision slots | Packed data | DFF limit per collision pass |
| --- | ---: | ---: | ---: | ---: |
| 3DS | 4 | 16 | 512 KiB | 2 MiB |
| Vita | 8 | 32 | 1 MiB | 4 MiB |
| Low-end, Android, Switch | 24 | 64 | 2 MiB | 16 MiB |
| Default | 24 | 128 | 4 MiB | 16 MiB |

Downloads remain serial with a 128 MiB session transfer limit. Cache hits
must match the advertised size and CRC. Missing, malformed, rejected and
out-of-budget records use the base collision where available. Models outside
their world or time window are hidden. A distant model with a large offset
between its origin and its floor may need to stream in before the client
knows its radius.

The Linux test above adds 200 object IDs sharing a cone asset. It forces
mesh eviction, checks ground contact, then uses SetPlayerPosFindZ on an
elevated object 100 m away. A separate placement checks vehicle prefetch
80 m ahead. This exercises ID pressure with small records. Measure large
unique files and frame times on hardware separately.

## Server corrections for thrown grenades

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

To automate this comparison on Linux, build both clients and run

```sh
make multiplayer-test
make -f platform/pc/Makefile build/linux/pc_walk_test
python3 tools/tests/mp_combat.py ~/OmpServer --tow
```

The test starts an isolated loopback server on a temporary port. It repeats the
drive with no added delay, with 65–105 ms of delay and with the same delay
plus loss of every seventeenth datagram to the observer. The driving client
executes SCM 0676 to switch seats and SCM 07AB before and after detaching
and reattaching. The observer requires actual trailer motion. An attachment
alone cannot satisfy the test. Use `--collision` to compare the final
health and stopping positions of a parked vehicle after impact.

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

Run `make multiplayer-test` for deterministic packet reordering, duplicate
and serial wrap cases. The burst test checks health and recoil time.
The passenger test delivers the firing ray after the seat update.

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

### Server clock and weather

With the pickup fixture, use `/tests` and select **Run clock** for rain at
23:58. **Global hour** broadcasts hour 15 and requests sunny weather.
The running player clock keeps its own time and the weather changes at
the next transition. **Freeze hour** pauses the clock, broadcasts hour 6
and applies fog immediately. The minute stays unchanged. Global hour
changes affect every player on the test server.

The Linux `--pickups` test advances to 23:59 and checks the frozen time
of 06:59, the weather slots, and SCM 00BF and 01BD. The packet test
covers the 30-bit timer and ignores updates while the clock runs.

### Player data and HUD

Run `python3 tools/tests/mp_streaming.py ~/OmpServer --pickups` to check
the HUD in the Linux client. In the pickup fixture, open `/tests` and
select **Player HUD**. The server assigns Driver_ followed by the player
ID, resets the wallet, adds $125 and deducts $200. Expect a red $75 debt,
six stars and a two-line message. **Clear player HUD** resets the wallet
and stars and hides the message. The session name lasts until disconnect.
The score is independent of cash. The client requests another sample
after more than three seconds while the scoreboard is open.

### Server menus and scoreboard

Run `python3 tools/tests/mp_streaming.py ~/OmpServer --menus` for the
two-client Linux test. It checks menu selection, cancellation and two
scoreboard clicks against the open.mp server log.

Hold Tab to view the scoreboard. Click ID to restore local-first order,
Player for alphabetical order or Score for highest first. Backspace
cycles through the same orders. On a controller use the menu delete
button (X on SDL controllers, Y on 3DS). The active heading turns green.
Use Up and Down to select a player and Left and Right to change pages.
Press Enter or double-click a player to notify the server. The server
decides what happens next. NPCs stay in the game but do not appear in
the scoreboard.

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

Types 7 and 8 lower the visible ring as the player passes underneath.
The server checks the original XYZ position. The fixture checks one entry
and one exit for each checkpoint and confirms that the ring shifts without
moving that position. Run `make multiplayer-test` for fixed-step motion,
clock wraparound and unsent pickup contacts across teleports, death and
entry into spectator mode.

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
on the player and SWAT rigs, including interrupted blends. The fixture
checks the stationary and running landing clips separately. **Visual run**
and **Locked run** play the same looping animation with both horizontal
locks off and on respectively. Use **Clear action** to end either run.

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

Run `python3 tools/tests/mp_streaming.py ~/OmpServer --actors` with the
Linux walk harness and the open.mp NPC component. The isolated server
uses UDP 17777 and allows four bots. The fixture checks animation state,
position, facing, damage, health and stream changes while player 0 and
actor 0 coexist. It also creates a moving NPC named Walker23, which
occupies a player slot. The manual NPC buttons require a free bot slot.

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
for packet 204. After 200 ms of inactivity the client repeats pending
slot and target values once to cover a lost update.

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

The **Long bubble** menu item lets a second player check line wrapping
and head tracking during movement. Run `make multiplayer-test` and
`python3 tools/tests/mp_streaming.py ~/OmpServer --hud` to start a temporary
server and both clients. The observer checks the message and range.
Use `--avatars` separately to test attached labels and the avatar renderer.

For a server already running the actor fixture, run `build/multiplayer-test --hud-watch 17949`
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

The Linux client probes the same live list and TextDraw at 400×240,
960×544, 800×600, 1280×720, 1366×749 and 1920×1080. The probes check
both list rows, the nonselectable header, every edge of the selectable
rectangle and the winning ID. They also measure a 24-character name
in the death feed against the loaded font. These are coordinate and
font checks within one window. They do not emulate handheld GPUs.

Run `make multiplayer-test` to check the five-entry death feed, including
player removal and colour retention. Run the streaming command above
with `--death` to exercise RPC 55 during the open.mp respawn sequence.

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
vertical displacement, support through the grounded jump animation, release at takeoff and object recreation.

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
the house, restaurant or police station. The test checks interior change
callbacks, virtual world streaming and vehicle links including shared area
13. It also checks a building removal during class selection, removes
the road on the test client and verifies collision returns on disconnect.
Both fixtures use UDP port 17777.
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

### Attachment order and object editing

The world fixture also provides **Chain root first**, **Chain leaf first**
and **Remove chain** in `/tests`. Each order creates 33 crates along X.
The Linux `--world` check expects 32 visible crates with the final visible
material at X=2511. The same run checks both tint slots on **Wear cone**.

Run `make multiplayer-test` for the ordered packet checks. One test delays
a stop received 250 ms into a move until the original trajectory has ended.
While the preview is active a material changes. Cancelling must restore the
250 ms pose with that material intact. Truncated updates must leave the
editor open.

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
The last pass fills all pools together with 200 players, 700 vehicles,
2,000 objects and 2,000 accessories. It alternates two locations over
50 priority passes and checks active handles, observer targets and
memory reclaimed while a queued object stays live. The reported ranking
time excludes rendering, transport and the test assertions.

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

### Handheld streaming measurements

Create an empty, writable file before starting the game to enable recording.

- Vita uses `ux0:data/sanopendreas/stream-profile.csv`.
- 3DS uses `sdmc:/3ds/sanopendreas/stream-profile.csv`.

Join a busy server and travel between a dense area and an empty area.
The client appends a CSV row every five seconds while playing. Compare
mean and worst frame intervals in microseconds, the highest sampled
`TAG_WORLD` byte count and current managed bytes with the active and
waiting counts at the end of each interval. Frame intervals include
presentation waits and can include the previous write. Managed memory
excludes untracked allocations and GPU memory. Move or remove the file
before the next launch to disable recording. No server or player names
are logged.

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

| Linux server package | Public version rule | Info and player list | Join | Spawn | Dialog 31 |
|---|---|---|---|---|---|
| open.mp 1.6.7.3218 (default) | omp 1.6.7.3218 | Passed | Passed | Passed | Passed |
| SA:MP 0.3.7 R2-1 | 0.3.7-R2 | Passed | Unsupported server authentication | Not reached | Not reached |
| SA:MP 0.3.7 R2-2-1 | 0.3.7-R2 | Passed | Unsupported server authentication | Not reached | Not reached |

The classic builds came from the [sampctl runtime catalog](https://github.com/sampctl/runtimes/blob/master/runtimes.json).
Their version strings are identical. Keep the package identifier with the
test results. The server executables are external test inputs.

Reproduce the 2026-12-23 Linux check with the extracted Linux binaries.

```sh
make multiplayer-test
python3 tools/tests/mp_classic.py ~/OmpServer/qawno /path/to/R2-1/samp03/samp03svr /path/to/R2-2-1/samp03/samp03svr
```

The runner identifies each package by the executable's SHA-256 digest,
compiles the input monitor and starts a temporary loopback server with
announcements disabled. Server callbacks confirm join and spawn separately.
The client confirms dialog 31 after sending `/tests`. The runner exits
nonzero until all supplied builds pass. In both recorded classic runs
the client stopped at packet 12 with `UNSUPPORTED SERVER AUTH` before
`OnPlayerConnect`. No server rejection was observed.

#### open.mp connection variants

From the project root, run the Linux checks with a local open.mp package
containing the server, components and Qawno compiler.

```sh
make multiplayer-test
python3 tools/tests/mp_compat.py ~/OmpServer
```

The script compiles the input monitor into a temporary directory and starts
six loopback servers in sequence with announcements disabled. It uses an
empty model list. Each run checks the public rules and tries both protocols.
For a single local server, use `--compat-dl` instead of `--compat` to test
4062. The probe waits for the download phase to finish before requesting spawn.

Results for the default receive mode on Linux with open.mp 1.6.7.3218 follow. Pass means the client joined,
selected a class, spawned and received dialog 31 from `/tests`.

| Artwork | Allow 037 | Optional OMP encryption | Public query | Advertised clients | 0.3.7 | 0.3.DL |
|---|---|---|---|---|---|---|
| Off | Yes | Off | On | Both | Pass | Pass |
| On | Yes | Off | On | Both | Pass | Pass |
| On | No | Off | On | DL | Version rejected before class selection | Pass |
| Off | No | Off | On | DL | Pass | Pass |
| On | Yes | On | On | Both | Pass | Pass |
| Off | Yes | Off | Off | Unavailable | Pass | Pass |

The browser uses `allowed_clients` and `artwork` for advice only. The fourth
row shows why it still permits a classic join. Selecting 0.3.DL and permitting
public downloads remain separate user choices. The encryption row checks
legacy connections to a server that offers open.mp packet encryption.

The same fixture also runs four required-mode probes. Use
`--compat-omp PORT` for 4057 or `--compat-dl-omp PORT` for 4062.
With artwork and both client versions allowed, both probes reached dialog
31 when `network.use_omp_encryption` was enabled. The client checked its
receive status and the server reported `IsPlayerUsingOmp` for both.
With the setting disabled, both probes stopped before OnPlayerConnect.
This gives 16 expected results across the six configurations. No official
launcher or model files are required. The fixture checks interoperability,
not confidentiality. The client uses the server's negotiated receive
format and does not claim to be the official launcher.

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
