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
