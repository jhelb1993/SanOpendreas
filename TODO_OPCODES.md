# SCM opcode status by platform

All **3738 entries** from Sanny Builder 1.70 ([sa.json](sa.json)) are listed below. They use **3695 distinct hexadecimal IDs**. The same ID can mean different things in different libraries.

| Library scope | Entries |
|---|---:|
| [Functional stock commands](#zone-queries) | 1629 |
| [Stock no-ops](#stock-no-ops) | 341 |
| [Unsupported stock commands](#unsupported-stock-commands) | 667 |
| **Stock total** | **2637** |
| [Extension commands](#extensions) | 1101 |
| **All entries** | **3738** |

## Platform progress

These counts cover the **1629 functional stock commands**. PC refers to the SDL backend. A dedicated VM handler alone does not establish platform support. [Shared VM overview](#shared-vm-overview) tracks dispatch separately.

| Status | PC | NDS/DSi | Meaning |
|---|---:|---:|---|
| Done | 89 | 384 | Implemented for the platform's supported gameplay. Documented shortcuts still apply. |
| Partial | 24 | 533 | Some behaviour is missing or simplified, including placeholder handlers. |
| Open | 12 | 0 | The required platform behaviour is missing. |
| Unverified | 1504 | 712 | Platform support has not been reviewed. |

Edit the platform cells as support changes. Run `node tools/scm_partial_list.mjs --write` to refresh the inventory and handler links. Use `--check` to verify it without writing. Stock no-ops and unsupported commands carry N/A on both platforms.

## Zone queries

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0154`](src/game/scm_vm.cpp#L7459) | `IS_CHAR_IN_ZONE` | Done | Done |
| [`0583`](src/game/scm_vm.cpp#L7460) | `IS_PLAYER_IN_INFO_ZONE` | Done | Done |
| [`0843`](src/game/scm_vm.cpp#L9154) | `GET_NAME_OF_ZONE` | Done | Done |
| [`08F1`](src/game/scm_vm.cpp#L9155) | `GET_NAME_OF_INFO_ZONE` | Done | Done |
| [`07EF`](src/game/scm_vm.cpp#L7444) | `GET_CITY_FROM_COORDS` | Done | Done |
| [`0842`](src/game/scm_vm.cpp#L7445) | `GET_CITY_PLAYER_IS_IN` | Done | Done |
| [`0767`](src/game/scm_vm.cpp#L9176) | `SET_ZONE_POPULATION_TYPE` | Done | Done |
| [`08D3`](src/game/scm_vm.cpp#L7446) | `GET_CURRENT_POPULATION_ZONE_TYPE` | Done | Done |
| [`09B7`](src/game/scm_vm.cpp#L9175) | `SET_ZONE_NO_COPS` | Done | Done |
| [`00C0`](src/game/scm_vm.cpp#L9132) | `SET_TIME_OF_DAY` | Done | Done |

## Vehicle model queries

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`081F`](src/game/scm_vm.cpp#L9339) | `IS_THIS_MODEL_A_PLANE` | Unverified | Done |
| [`0820`](src/game/scm_vm.cpp#L9340) | `IS_THIS_MODEL_A_HELI` | Unverified | Done |
| [`09B2`](src/game/scm_vm.cpp#L9325) | `GET_RANDOM_CAR_MODEL_IN_MEMORY` | Open | Done |
| [`0A01`](src/game/scm_vm.cpp#L9341) | `IS_THIS_MODEL_A_CAR` | Unverified | Done |

## Model streaming commands

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0247`](src/game/scm_vm.cpp#L9359) | `REQUEST_MODEL` | Unverified | Done |
| [`0248`](src/game/scm_vm.cpp#L9364) | `HAS_MODEL_LOADED` | Unverified | Done |
| [`0249`](src/game/scm_vm.cpp#L9370) | `MARK_MODEL_AS_NO_LONGER_NEEDED` | Unverified | Done |
| [`038B`](src/game/scm_vm.cpp#L9375) | `LOAD_ALL_MODELS_NOW` | Unverified | Done |
| [`0488`](src/game/scm_vm.cpp#L9337) | `IS_MODEL_AVAILABLE` | Unverified | Done |
| [`07DE`](src/game/scm_vm.cpp#L9336) | `IS_MODEL_IN_CDIMAGE` | Unverified | Done |

## Scene streaming commands

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`03AF`](src/game/scm_vm.cpp#L6600) | `SWITCH_STREAMING` | Unverified | Done |
| [`03CB`](src/game/scm_vm.cpp#L9387) | `LOAD_SCENE` | Unverified | Done |
| [`04E4`](src/game/scm_vm.cpp#L9381) | `REQUEST_COLLISION` | Unverified | Done |
| [`0A0B`](src/game/scm_vm.cpp#L9388) | `LOAD_SCENE_IN_DIRECTION` | Unverified | Done |

## Collision loading commands

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`04F0`](src/game/scm_vm.cpp#L7973) | `IS_CHAR_WAITING_FOR_WORLD_COLLISION` | Unverified | Done |
| [`04F1`](src/game/scm_vm.cpp#L7974) | `IS_CAR_WAITING_FOR_WORLD_COLLISION` | Unverified | Done |
| [`0574`](src/game/scm_vm.cpp#L7980) | `FREEZE_CAR_POSITION_AND_DONT_LOAD_COLLISION` | Unverified | Done |
| [`0575`](src/game/scm_vm.cpp#L7982) | `FREEZE_CHAR_POSITION_AND_DONT_LOAD_COLLISION` | Unverified | Done |
| [`0587`](src/game/scm_vm.cpp#L7981) | `SET_LOAD_COLLISION_FOR_CAR_FLAG` | Unverified | Done |
| [`0588`](src/game/scm_vm.cpp#L7983) | `SET_LOAD_COLLISION_FOR_CHAR_FLAG` | Unverified | Done |

## Coordinate commands

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0972`](src/game/scm_vm.cpp#L6367) | `SET_CHAR_COORDINATES_NO_OFFSET` | Unverified | Done |
| [`088C`](src/game/scm_vm.cpp#L8834) | `SET_CAR_COORDINATES_NO_OFFSET` | Unverified | Done |

## Area commands

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0860`](src/game/scm_vm.cpp#L9204) | `SET_CHAR_AREA_VISIBLE` | Unverified | Done |
| [`0840`](src/game/scm_vm.cpp#L6441) | `SET_VEHICLE_AREA_VISIBLE` | Unverified | Done |

## Entry and exit commands

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`08AD`](src/game/scm_vm.cpp#L9214) | `SET_CHAR_HAS_USED_ENTRY_EXIT` | Unverified | Done |
| [`094C`](src/game/scm_vm.cpp#L9220) | `GET_POSITION_OF_ENTRY_EXIT_CHAR_USED` | Unverified | Done |
| [`08DC`](src/game/scm_vm.cpp#L12401) | `SET_BLIP_ENTRY_EXIT` | Unverified | Done |
| [`0864`](src/game/scm_vm.cpp#L9468) | `ENABLE_ENTRY_EXIT_PLAYER_GROUP_WARPING` | Unverified | Done |
| [`098E`](src/game/scm_vm.cpp#L9238) | `SET_NAMED_ENTRY_EXIT_FLAG` | Unverified | Done |
| [`09B4`](src/game/scm_vm.cpp#L9246) | `SET_CLOSEST_ENTRY_EXIT_FLAG` | Unverified | Done |

## Contact queries

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0547`](src/game/scm_vm.cpp#L9729) | `IS_CHAR_TOUCHING_VEHICLE` | Unverified | Done |
| [`0A1B`](src/game/scm_vm.cpp#L6274) | `IS_CHAR_TOUCHING_CHAR` | Unverified | Done |
| [`095D`](src/game/scm_vm.cpp#L6544) | `IS_CHAR_STUCK_UNDER_CAR` | Unverified | Done |
| [`09CB`](src/game/scm_vm.cpp#L7816) | `IS_CAR_TOUCHING_CAR` | Unverified | Done |
| [`0897`](src/game/scm_vm.cpp#L9932) | `IS_VEHICLE_TOUCHING_OBJECT` | Unverified | Done |
| [`0179`](src/game/scm_vm.cpp#L9932) | `IS_CHAR_TOUCHING_OBJECT` | Unverified | Done |
| [`023B`](src/game/scm_vm.cpp#L9932) | `IS_CHAR_TOUCHING_OBJECT_ON_FOOT` | Unverified | Done |

## Movement commands

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05D3`](src/game/scm_vm.cpp#L8325) | `TASK_GO_STRAIGHT_TO_COORD` | Unverified | Done |
| [`05F5`](src/game/scm_vm.cpp#L8325) | `TASK_FOLLOW_PATH_NODES_TO_COORD` | Unverified | Done |
| [`0639`](src/game/scm_vm.cpp#L8327) | `TASK_TURN_CHAR_TO_FACE_CHAR` | Unverified | Done |
| [`06BA`](src/game/scm_vm.cpp#L8327) | `TASK_TURN_CHAR_TO_FACE_COORD` | Unverified | Done |
| [`0A2E`](src/game/scm_vm.cpp#L8368) | `TASK_FOLLOW_PATH_NODES_TO_COORD_WITH_RADIUS` | Unverified | Done |

## Vehicle driving commands

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`00A7`](src/game/scm_vm.cpp#L7852) | `CAR_GOTO_COORDINATES` | Unverified | Done |
| [`00A8`](src/game/scm_vm.cpp#L7902) | `CAR_WANDER_RANDOMLY` | Unverified | Done |
| [`02C2`](src/game/scm_vm.cpp#L7852) | `CAR_GOTO_COORDINATES_ACCURATE` | Unverified | Done |
| [`05D1`](src/game/scm_vm.cpp#L8324) | `TASK_CAR_DRIVE_TO_COORD` | Unverified | Done |
| [`05D2`](src/game/scm_vm.cpp#L8315) | `TASK_CAR_DRIVE_WANDER` | Unverified | Done |
| [`0704`](src/game/scm_vm.cpp#L7812) | `CAR_GOTO_COORDINATES_RACING` | Unverified | Done |
| [`07E7`](src/game/scm_vm.cpp#L8430) | `TASK_DRIVE_POINT_ROUTE_ADVANCED` | Unverified | Done |

## Vehicle pursuit and formation handlers

00AF and 06E1 dispatch the named mission IDs 0–68. The DS uses local
roads and existing flight and boat controllers. Verify each mission
against its script before assuming PC parity. Parking uses final heading
alignment. Boat encounters and aerial combat use simplified behaviours.
A coordinate or recording mission needs an existing destination or track
unless a target vehicle supplies the destination.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`00AF`](src/game/scm_vm.cpp#L6606) | `SET_CAR_MISSION` | Partial | Done |
| [`05F1`](src/game/scm_vm.cpp#L7893) | `SET_CAR_ESCORT_CAR_LEFT` | Open | Done |
| [`05F2`](src/game/scm_vm.cpp#L7894) | `SET_CAR_ESCORT_CAR_RIGHT` | Open | Done |
| [`05F3`](src/game/scm_vm.cpp#L7895) | `SET_CAR_ESCORT_CAR_REAR` | Open | Done |
| [`05F4`](src/game/scm_vm.cpp#L7896) | `SET_CAR_ESCORT_CAR_FRONT` | Open | Done |
| [`06E1`](src/game/scm_vm.cpp#L8314) | `TASK_CAR_MISSION` | Open | Done |
| [`07F8`](src/game/scm_vm.cpp#L7813) | `SET_CAR_FOLLOW_CAR` | Open | Done |
| [`0987`](src/game/scm_vm.cpp#L7814) | `GET_CAR_BLOCKING_CAR` | Unverified | Done |

## Driving policy and recovery handlers

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`00AD`](src/game/scm_vm.cpp#L6483) | `SET_CAR_CRUISE_SPEED` | Partial | Done |
| [`0428`](src/game/scm_vm.cpp#L6466) | `SET_CAR_AVOID_LEVEL_TRANSITIONS` | Unverified | Done |
| [`0466`](src/game/scm_vm.cpp#L6468) | `SET_CAR_STAY_IN_FAST_LANE` | Unverified | Done |
| [`0477`](src/game/scm_vm.cpp#L7811) | `SET_CAR_TEMP_ACTION` | Unverified | Done |
| [`04BD`](src/game/scm_vm.cpp#L6607) | `MARK_CAR_AS_CONVOY_CAR` | Unverified | Done |
| [`04E0`](src/game/scm_vm.cpp#L6442) | `SET_CAR_STRAIGHT_LINE_DISTANCE` | Unverified | Done |
| [`06C7`](src/game/scm_vm.cpp#L8358) | `TASK_CAR_TEMP_ACTION` | Unverified | Done |
| [`0714`](src/game/scm_vm.cpp#L6469) | `SET_CAR_STAY_IN_SLOW_LANE` | Unverified | Done |
| [`072F`](src/game/scm_vm.cpp#L9735) | `ADD_STUCK_CAR_CHECK_WITH_WARP` | Unverified | Done |
| [`073B`](src/game/scm_vm.cpp#L6470) | `SET_CAR_CAN_GO_AGAINST_TRAFFIC` | Unverified | Done |

## Frequently used mission commands

The regression suite covers all 15 commands. Profile rules currently
cover six event types. The task pool keeps vacant status 3 internal.
Animation requests share four slots and time out after two seconds.
Mission banks use the DS sound cache and missing audio allows progress.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0618`](src/game/scm_vm.cpp#L10479) | `PERFORM_SEQUENCE_TASK` | Unverified | Done |
| [`040D`](src/game/scm_vm.cpp#L10803) | `CLEAR_MISSION_AUDIO` | Unverified | Done |
| [`0605`](src/game/scm_vm.cpp#L10543) | `TASK_PLAY_ANIM` | Unverified | Done |
| [`015F`](src/game/scm_vm.cpp#L12072) | `SET_FIXED_CAMERA_POSITION` | Unverified | Done |
| [`0395`](src/game/scm_vm.cpp#L11779) | `CLEAR_AREA` | Unverified | Done |
| [`0160`](src/game/scm_vm.cpp#L12092) | `POINT_CAMERA_AT_POINT` | Unverified | Done |
| [`03D0`](src/game/scm_vm.cpp#L10800) | `HAS_MISSION_AUDIO_LOADED` | Unverified | Done |
| [`02E2`](src/game/scm_vm.cpp#L8185) | `SET_CHAR_ACCURACY` | Unverified | Done |
| [`03D1`](src/game/scm_vm.cpp#L10801) | `PLAY_MISSION_AUDIO` | Unverified | Done |
| [`03D5`](src/game/scm_vm.cpp#L10987) | `CLEAR_THIS_PRINT` | Unverified | Done |
| [`018B`](src/game/scm_vm.cpp#L12421) | `CHANGE_BLIP_DISPLAY` | Done | Done |
| [`0812`](src/game/scm_vm.cpp#L10544) | `TASK_PLAY_ANIM_NON_INTERRUPTABLE` | Unverified | Done |
| [`060B`](src/game/scm_vm.cpp#L11947) | `SET_CHAR_DECISION_MAKER` | Unverified | Done |
| [`062E`](src/game/scm_vm.cpp#L10614) | `GET_SCRIPT_TASK_STATUS` | Unverified | Done |
| [`03CF`](src/game/scm_vm.cpp#L10799) | `LOAD_MISSION_AUDIO` | Unverified | Done |

## Mission audio, actor behaviour and text

Mission sample completion includes replays. A stay request survives actor
streaming. Animation queries include visible locomotion and facial clips.
Player-only damage also filters unattributed damage before armour loss.
The bottom screen supports up to 16 script text lines per tick.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`03D2`](src/game/scm_vm.cpp#L10802) | `HAS_MISSION_AUDIO_FINISHED` | Unverified | Done |
| [`0638`](src/game/scm_vm.cpp#L8326) | `TASK_STAY_IN_SAME_PLACE` | Unverified | Done |
| [`0611`](src/game/scm_vm.cpp#L10594) | `IS_CHAR_PLAYING_ANIM` | Unverified | Done |
| [`02A9`](src/game/scm_vm.cpp#L7154) | `SET_CHAR_ONLY_DAMAGED_BY_PLAYER` | Partial | Done |
| [`033E`](src/game/scm_vm.cpp#L10914) | `DISPLAY_TEXT` | Unverified | Done |

## Point routes, mission sound events and speech

Point routes store eight positions without patrol labels. Mission events
use two shared effect slots and one ambience stream. Stereo pairs and
layered impacts use a single sample. The speech reservation blocks
ambient speech while allowing scripted dialogue.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05D7`](src/game/scm_vm.cpp#L8413) | `EXTEND_ROUTE` | Unverified | Done |
| [`097A`](src/game/scm_vm.cpp#L10733) | `REPORT_MISSION_AUDIO_EVENT_AT_POSITION` | Unverified | Done |
| [`0A09`](src/game/scm_vm.cpp#L10702) | `SHUT_CHAR_UP_FOR_SCRIPTED_SPEECH` | Unverified | Done |

## Free roam parking, shoppers and voice contexts

CARPARK1 supplies per-deck parking requests. Map attractor queries check
arrival and live object state. A nearby pedestrian can visit an idle shop
and gives way when the player approaches.

Three related handlers still need work. Static object brains (0929) run
only for validated map scripts. FOODBRAINS now registers its cashier with
061D, but the fifth argument is still undocumented. Speech (0947) covers
ten more shop voices and dealer greetings. Other voices remain unmapped.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`03C5`](src/game/scm_vm.cpp#L8541) | `CREATE_RANDOM_CAR_FOR_CAR_PARK` | Unverified | Done |
| [`09C5`](src/game/scm_vm.cpp#L11599) | `IS_CHAR_USING_MAP_ATTRACTOR` | Unverified | Done |

## Bike stunts

Bicycles and motorcycles support wheelies and stoppies. The VM checks
grounded axles, pitch and forward travel. Each category retains the latest
duration and distance. A short HUD timer leaves the result visible on landing.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`04FC`](src/game/scm_vm.cpp#L7236) | `GET_WHEELIE_STATS` | Unverified | Done |
| [`07F1`](src/game/scm_vm.cpp#L7237) | `IS_PLAYER_PERFORMING_WHEELIE` | Unverified | Done |
| [`07F2`](src/game/scm_vm.cpp#L7238) | `IS_PLAYER_PERFORMING_STOPPIE` | Unverified | Done |

## Mission sprites

Sprite loads warm the texture cache before the first draw. One-shot draws
can wait for an upload or a skipped frame. VIDPOK uses slot 65 for BACKCYAN.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`038F`](src/game/scm_vm.cpp#L9253) | `LOAD_SPRITE` | Unverified | Done |
| [`038D`](src/game/scm_vm.cpp#L9297) | `DRAW_SPRITE` | Unverified | Done |

## Friendly blips and character proofs

Friendly threat markers switch from red to blue without replacing custom
colours. Character proofs filter bullet, fire, explosion, collision and
melee damage independently for the player and script actors.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`07E0`](src/game/scm_vm.cpp#L9614) | `SET_BLIP_AS_FRIENDLY` | Done | Done |
| [`02AB`](src/game/scm_vm.cpp#L7152) | `SET_CHAR_PROOFS` | Partial | Done |

## Licence plates (completed DS dummies)

The DS handlers consume the script operands and intentionally skip custom
plate text and designs. 09E2 still creates the parked vehicle generator.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0674`](src/game/scm_vm.cpp#L6917) | `CUSTOM_PLATE_FOR_NEXT_CAR` | Unverified | Done |
| [`0771`](src/game/scm_vm.cpp#L6830) | `CUSTOM_PLATE_DESIGN_FOR_NEXT_CAR` | Unverified | Done |
| [`09E2`](src/game/scm_vm.cpp#L10423) | `CREATE_CAR_GENERATOR_WITH_PLATE` | Unverified | Done |

## Vehicle locks and driver creation

Door locks control normal entry, exit and side-door damage. Driver creation checks reservations before spawning an actor and returns zero if the seat cannot be assigned.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`020A`](src/game/scm_vm.cpp#L9071) | `LOCK_CAR_DOORS` | Open | Done |
| [`0129`](src/game/scm_vm.cpp#L7730) | `CREATE_CHAR_INSIDE_CAR` | Partial | Done |

## NPC crouching and relationships

Crouching preserves movement and primary tasks. Individual relationship changes refresh the actor's threat scan and can end hostility toward a former target without cancelling explicit orders.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`04EB`](src/game/scm_vm.cpp#L8296) | `TASK_TOGGLE_DUCK` | Unverified | Done |
| [`077A`](src/game/scm_vm.cpp#L9557) | `SET_CHAR_RELATIONSHIP` | Unverified | Done |

## Recorded vehicle playback

Recording requests share the archive scan and retry temporary allocation failures. A start issued during loading waits for the requested recording. Direct playback restores steering, throttle, brakes and handbrake state.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`07C0`](src/game/scm_vm.cpp#L8756) | `REQUEST_CAR_RECORDING` | Unverified | Done |
| [`05EB`](src/game/scm_vm.cpp#L8779) | `START_PLAYBACK_RECORDED_CAR` | Unverified | Done |

## Vehicle position freeze

Frozen vehicles block moving cars and still receive impact damage. The freeze is independent of collision loading and playback pause. Scripts can reposition a frozen car and release it without accumulated impulses.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0519`](src/game/scm_vm.cpp#L8784) | `FREEZE_CAR_POSITION` | Unverified | Done |

## Animation phase and HUD text scale

Animation queries cover scripted layers and visible base motion. Text measurement and rendering share independent horizontal and vertical scales, with a one-screen limit per glyph.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0613`](src/game/scm_vm.cpp#L10596) | `GET_CHAR_ANIM_CURRENT_TIME` | Unverified | Done |
| [`033F`](src/game/scm_vm.cpp#L10886) | `SET_TEXT_SCALE` | Unverified | Done |

## Vehicle protection, traffic density and radar scale

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`02AC`](src/game/scm_vm.cpp#L7153) | `SET_CAR_PROOFS` | Unverified | Done |
| [`01EB`](src/game/scm_vm.cpp#L7130) | `SET_CAR_DENSITY_MULTIPLIER` | Done | Done |
| [`0168`](src/game/scm_vm.cpp#L12419) | `CHANGE_BLIP_SCALE` | Done | Done |

## NPC pauses, health, damage sources and population

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05B9`](src/game/scm_vm.cpp#L8319) | `TASK_PAUSE` | Unverified | Done |
| [`08AF`](src/game/scm_vm.cpp#L9623) | `SET_CHAR_MAX_HEALTH` | Done | Done |
| [`051A`](src/game/scm_vm.cpp#L9709) | `HAS_CHAR_BEEN_DAMAGED_BY_CHAR` | Unverified | Done |
| [`03DE`](src/game/scm_vm.cpp#L7131) | `SET_PED_DENSITY_MULTIPLIER` | Done | Done |

## Object lifetime, collision, routes and driver seats

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`01C4`](src/game/scm_vm.cpp#L10290) | `MARK_OBJECT_AS_NO_LONGER_NEEDED` | Unverified | Done |
| [`034F`](src/game/scm_vm.cpp#L6408) | `REMOVE_CHAR_ELEGANTLY` | Unverified | Done |
| [`0382`](src/game/scm_vm.cpp#L10353) | `SET_OBJECT_COLLISION` | Unverified | Done |
| [`05D6`](src/game/scm_vm.cpp#L8408) | `FLUSH_ROUTE` | Unverified | Done |
| [`036A`](src/game/scm_vm.cpp#L8618) | `WARP_CHAR_INTO_CAR` | Unverified | Done |

## NPC movement, gaze and vehicle exits

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05BF`](src/game/scm_vm.cpp#L8292) | `TASK_LOOK_AT_CHAR` | Unverified | Done |
| [`0633`](src/game/scm_vm.cpp#L8363) | `TASK_LEAVE_ANY_CAR` | Unverified | Done |
| [`04D7`](src/game/scm_vm.cpp#L7984) | `FREEZE_CHAR_POSITION` | Unverified | Done |
| [`0350`](src/game/scm_vm.cpp#L6464) | `SET_CHAR_STAY_IN_SAME_PLACE` | Unverified | Done |
| [`05BA`](src/game/scm_vm.cpp#L8319) | `TASK_STAND_STILL` | Unverified | Done |

## Pedestrian escape tasks

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05DA`](src/game/scm_vm.cpp#L8360) | `TASK_FLEE_POINT` | Unverified | Done |
| [`05DB`](src/game/scm_vm.cpp#L8361) | `TASK_FLEE_CHAR` | Unverified | Done |
| [`05DC`](src/game/scm_vm.cpp#L8362) | `TASK_SMART_FLEE_POINT` | Unverified | Done |
| [`05DD`](src/game/scm_vm.cpp#L8317) | `TASK_SMART_FLEE_CHAR` | Partial | Done |
| [`0751`](src/game/scm_vm.cpp#L8364) | `TASK_FLEE_CHAR_ANY_MEANS` | Unverified | Done |

## Vehicle entry, seat changes and exits

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05CB`](src/game/scm_vm.cpp#L8323) | `TASK_ENTER_CAR_AS_DRIVER` | Unverified | Done |
| [`05CF`](src/game/scm_vm.cpp#L8320) | `TASK_LEAVE_CAR_AND_FLEE` | Unverified | Done |
| [`0622`](src/game/scm_vm.cpp#L8318) | `TASK_LEAVE_CAR_IMMEDIATELY` | Unverified | Done |
| [`0676`](src/game/scm_vm.cpp#L8321) | `TASK_SHUFFLE_TO_NEXT_CAR_SEAT` | Unverified | Done |
| [`068B`](src/game/scm_vm.cpp#L7778) | `TASK_EVERYONE_LEAVE_CAR` | Unverified | Done |

## Pedestrian interactions and sight

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05DE`](src/game/scm_vm.cpp#L8326) | `TASK_WANDER_STANDARD` | Unverified | Done |
| [`0677`](src/game/scm_vm.cpp#L8293) | `TASK_CHAT_WITH_CHAR` | Unverified | Done |
| [`0823`](src/game/scm_vm.cpp#L8357) | `TASK_GREET_PARTNER` | Unverified | Done |
| [`0364`](src/game/scm_vm.cpp#L9026) | `HAS_CHAR_SPOTTED_CHAR` | Unverified | Done |
| [`09ED`](src/game/scm_vm.cpp#L9027) | `HAS_CHAR_SPOTTED_CHAR_IN_FRONT` | Unverified | Done |

## Pedestrian decisions, alerts and event priority

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`060A`](src/game/scm_vm.cpp#L11903) | `LOAD_CHAR_DECISION_MAKER` | Unverified | Done |
| [`0708`](src/game/scm_vm.cpp#L11869) | `CLEAR_CHAR_DECISION_MAKER_EVENT_RESPONSE` | Unverified | Done |
| [`0709`](src/game/scm_vm.cpp#L11870) | `ADD_CHAR_DECISION_MAKER_EVENT_RESPONSE` | Unverified | Done |
| [`074E`](src/game/scm_vm.cpp#L8173) | `SET_INFORM_RESPECTED_FRIENDS` | Unverified | Done |
| [`074F`](src/game/scm_vm.cpp#L11574) | `IS_CHAR_RESPONDING_TO_EVENT` | Unverified | Done |
| [`080E`](src/game/scm_vm.cpp#L11575) | `GET_CHAR_HIGHEST_PRIORITY_EVENT` | Unverified | Done |

## Vehicle damage, attribution and visible panels

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`02AA`](src/game/scm_vm.cpp#L7155) | `SET_CAR_ONLY_DAMAGED_BY_PLAYER` | Partial | Done |
| [`031E`](src/game/scm_vm.cpp#L9697) | `HAS_CAR_BEEN_DAMAGED_BY_WEAPON` | Partial | Done |
| [`03F5`](src/game/scm_vm.cpp#L7156) | `SET_CAR_CAN_BE_DAMAGED` | Done | Done |
| [`051C`](src/game/scm_vm.cpp#L9711) | `HAS_CAR_BEEN_DAMAGED_BY_CHAR` | Done | Done |
| [`0852`](src/game/scm_vm.cpp#L9618) | `SET_CAR_CAN_BE_VISIBLY_DAMAGED` | Done | Done |

## Police set pieces

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`04F8`](src/game/scm_vm.cpp#L11733) | `ADD_SET_PIECE` | Unverified | Done |

## Ambient crime and arrests

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`09D2`](src/game/scm_vm.cpp#L9627) | `ENABLE_AMBIENT_CRIME` | Unverified | Done |
| [`09B6`](src/game/scm_vm.cpp#L8179) | `SET_CHAR_WANTED_BY_POLICE` | Unverified | Done |
| [`06E4`](src/game/scm_vm.cpp#L8328) | `TASK_CHAR_ARREST_CHAR` | Partial | Done |
| [`0741`](src/game/scm_vm.cpp#L7292) | `HAS_CHAR_BEEN_ARRESTED` | Done | Done |
| [`01F7`](src/game/scm_vm.cpp#L7297) | `SET_POLICE_IGNORE_PLAYER` | Unverified | Done |

## Roadblocks and emergency services

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`04C0`](src/game/scm_vm.cpp#L6626) | `CREATE_SCRIPT_ROADBLOCK` | Unverified | Done |
| [`072C`](src/game/scm_vm.cpp#L6621) | `SWITCH_COPS_ON_BIKES` | Unverified | Done |
| [`0397`](src/game/scm_vm.cpp#L9059) | `SWITCH_CAR_SIREN` | Unverified | Done |
| [`085A`](src/game/scm_vm.cpp#L6534) | `CREATE_EMERGENCY_SERVICES_CAR` | Unverified | Done |
| [`06D0`](src/game/scm_vm.cpp#L6568) | `SWITCH_EMERGENCY_SERVICES` | Unverified | Done |

## Gang wars and territory

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0879`](src/game/scm_vm.cpp#L11833) | `SET_GANG_WARS_ACTIVE` | Partial | Done |
| [`087A`](src/game/scm_vm.cpp#L11808) | `IS_GANG_WAR_GOING_ON` | Open | Done |
| [`0A03`](src/game/scm_vm.cpp#L11809) | `IS_GANG_WAR_FIGHTING_GOING_ON` | Open | Done |
| [`08E2`](src/game/scm_vm.cpp#L9163) | `GET_TERRITORY_UNDER_CONTROL_PERCENTAGE` | Done | Done |
| [`08A3`](src/game/scm_vm.cpp#L11834) | `CAN_TRIGGER_GANG_WAR_WHEN_ON_A_MISSION` | Partial | Done |
| [`090C`](src/game/scm_vm.cpp#L11814) | `SET_SPECIFIC_ZONE_TO_TRIGGER_GANG_WAR` | Partial | Done |
| [`076C`](src/game/scm_vm.cpp#L9178) | `SET_ZONE_GANG_STRENGTH` | Done | Done |
| [`076D`](src/game/scm_vm.cpp#L9178) | `GET_ZONE_GANG_STRENGTH` | Done | Done |

## Destructible scenery and object contacts

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0716`](src/game/scm_vm.cpp#L10402) | `IS_CLOSEST_OBJECT_OF_TYPE_SMASHED_OR_DAMAGED` | Unverified | Done |
| [`07F0`](src/game/scm_vm.cpp#L10401) | `HAS_OBJECT_OF_TYPE_BEEN_SMASHED` | Unverified | Done |
| [`0723`](src/game/scm_vm.cpp#L9804) | `BREAK_OBJECT` | Unverified | Done |
| [`07F7`](src/game/scm_vm.cpp#L10357) | `SET_OBJECT_COLLISION_DAMAGE_EFFECT` | Unverified | Done |
| [`04DA`](src/game/scm_vm.cpp#L10394) | `HAS_OBJECT_COLLIDED_WITH_ANYTHING` | Unverified | Done |

## Dynamic object physics

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0381`](src/game/scm_vm.cpp#L10315) | `SET_OBJECT_VELOCITY` | Unverified | Done |
| [`038C`](src/game/scm_vm.cpp#L10317) | `ADD_TO_OBJECT_VELOCITY` | Unverified | Done |
| [`0392`](src/game/scm_vm.cpp#L10355) | `SET_OBJECT_DYNAMIC` | Unverified | Done |
| [`05A1`](src/game/scm_vm.cpp#L9977) | `ADD_TO_OBJECT_ROTATION_VELOCITY` | Unverified | Done |
| [`05A2`](src/game/scm_vm.cpp#L9977) | `SET_OBJECT_ROTATION_VELOCITY` | Unverified | Done |

## Lowrider hydraulics, traction and skidmarks

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`07FF`](src/game/scm_vm.cpp#L6643) | `SET_CAR_HYDRAULICS` | Unverified | Done |
| [`07F5`](src/game/scm_vm.cpp#L6642) | `CONTROL_CAR_HYDRAULICS` | Unverified | Done |
| [`0803`](src/game/scm_vm.cpp#L6644) | `DOES_CAR_HAVE_HYDRAULICS` | Unverified | Done |
| [`09FE`](src/game/scm_vm.cpp#L6648) | `RESET_VEHICLE_HYDRAULICS` | Unverified | Done |
| [`0423`](src/game/scm_vm.cpp#L7880) | `SET_CAR_TRACTION` | Done | Done |
| [`07EE`](src/game/scm_vm.cpp#L6641) | `SET_CAR_ALWAYS_CREATE_SKIDS` | Done | Done |

## Vehicle rotation, impulses and airborne checks

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`01F3`](src/game/scm_vm.cpp#L10069) | `IS_CAR_IN_AIR_PROPER` | Partial | Done |
| [`020D`](src/game/scm_vm.cpp#L8581) | `IS_CAR_UPRIGHT` | Unverified | Done |
| [`06BE`](src/game/scm_vm.cpp#L8858) | `GET_CAR_ROLL` | Unverified | Done |
| [`0731`](src/game/scm_vm.cpp#L8859) | `SET_CAR_ROLL` | Unverified | Done |
| [`077D`](src/game/scm_vm.cpp#L8860) | `GET_CAR_PITCH` | Unverified | Done |
| [`07D5`](src/game/scm_vm.cpp#L7836) | `APPLY_FORCE_TO_CAR` | Unverified | Done |
| [`07DA`](src/game/scm_vm.cpp#L8835) | `ADD_TO_CAR_ROTATION_VELOCITY` | Unverified | Done |
| [`07DB`](src/game/scm_vm.cpp#L8836) | `SET_CAR_ROTATION_VELOCITY` | Unverified | Done |

## Mission trains, stations and derailments

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`06D8`](src/game/scm_vm.cpp#L6974) | `CREATE_MISSION_TRAIN` | Unverified | Done |
| [`06DC`](src/game/scm_vm.cpp#L6986) | `SET_TRAIN_SPEED` | Unverified | Done |
| [`06DD`](src/game/scm_vm.cpp#L6987) | `SET_TRAIN_CRUISE_SPEED` | Unverified | Done |
| [`06DE`](src/game/scm_vm.cpp#L6931) | `GET_TRAIN_CABOOSE` | Unverified | Done |
| [`078A`](src/game/scm_vm.cpp#L6832) | `GET_TRAIN_CARRIAGE` | Unverified | Done |
| [`07C7`](src/game/scm_vm.cpp#L6980) | `SET_MISSION_TRAIN_COORDINATES` | Unverified | Done |
| [`0981`](src/game/scm_vm.cpp#L6932) | `HAS_TRAIN_DERAILED` | Unverified | Done |
| [`09CF`](src/game/scm_vm.cpp#L6966) | `SET_TRAIN_FORCED_TO_SLOW_DOWN` | Unverified | Done |
| [`0A06`](src/game/scm_vm.cpp#L6934) | `IS_NEXT_STATION_ALLOWED` | Unverified | Done |
| [`0A07`](src/game/scm_vm.cpp#L6935) | `SKIP_TO_NEXT_ALLOWED_STATION` | Unverified | Done |

## Police helicopters and scripted flight

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`096A`](src/game/scm_vm.cpp#L11835) | `SWITCH_POLICE_HELIS` | Unverified | Done |
| [`0727`](src/game/scm_vm.cpp#L6907) | `POLICE_HELI_CHASE_ENTITY` | Unverified | Done |
| [`0726`](src/game/scm_vm.cpp#L6908) | `HELI_FOLLOW_ENTITY` | Unverified | Done |
| [`0780`](src/game/scm_vm.cpp#L10107) | `HELI_KEEP_ENTITY_IN_VIEW` | Unverified | Done |
| [`04A2`](src/game/scm_vm.cpp#L6906) | `HELI_GOTO_COORDS` | Unverified | Done |
| [`04D0`](src/game/scm_vm.cpp#L10096) | `SET_HELI_ORIENTATION` | Unverified | Done |
| [`04D1`](src/game/scm_vm.cpp#L10097) | `CLEAR_HELI_ORIENTATION` | Unverified | Done |
| [`04DF`](src/game/scm_vm.cpp#L10098) | `SET_HELI_STABILISER` | Unverified | Done |
| [`0853`](src/game/scm_vm.cpp#L10099) | `SET_HELI_REACHED_TARGET_DISTANCE` | Unverified | Done |
| [`0743`](src/game/scm_vm.cpp#L10106) | `HELI_LAND_AT_COORDS` | Unverified | Done |
| [`0564`](src/game/scm_vm.cpp#L10090) | `MAKE_HELI_COME_CRASHING_DOWN` | Unverified | Done |
| [`07BB`](src/game/scm_vm.cpp#L10095) | `ACTIVATE_HELI_SPEED_CHEAT` | Unverified | Done |

## Winches, lifting equipment and towing

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0788`](src/game/scm_vm.cpp#L10040) | `ATTACH_WINCH_TO_HELI` | Unverified | Done |
| [`078B`](src/game/scm_vm.cpp#L10040) | `GRAB_ENTITY_ON_WINCH` | Unverified | Done |
| [`0796`](src/game/scm_vm.cpp#L10041) | `GET_ROPE_HEIGHT_FOR_OBJECT` | Unverified | Done |
| [`0797`](src/game/scm_vm.cpp#L10041) | `SET_ROPE_HEIGHT_FOR_OBJECT` | Unverified | Done |
| [`0798`](src/game/scm_vm.cpp#L10041) | `GRAB_ENTITY_ON_ROPE_FOR_OBJECT` | Unverified | Done |
| [`08A5`](src/game/scm_vm.cpp#L10035) | `WINCH_CAN_PICK_VEHICLE_UP` | Unverified | Done |
| [`0916`](src/game/scm_vm.cpp#L10035) | `WINCH_CAN_PICK_OBJECT_UP` | Unverified | Done |
| [`0683`](src/game/scm_vm.cpp#L10163) | `ATTACH_CAR_TO_CAR` | Unverified | Done |
| [`0684`](src/game/scm_vm.cpp#L10177) | `DETACH_CAR` | Unverified | Done |
| [`0893`](src/game/scm_vm.cpp#L10183) | `ATTACH_TRAILER_TO_CAB` | Unverified | Done |
| [`08A4`](src/game/scm_vm.cpp#L6867) | `CONTROL_MOVABLE_VEHICLE_PART` | Unverified | Done |
| [`098D`](src/game/scm_vm.cpp#L6888) | `GET_CAR_MOVING_COMPONENT_OFFSET` | Unverified | Done |

## Swimming, water contact and boat control

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`04AD`](src/game/scm_vm.cpp#L6205) | `IS_CHAR_IN_WATER` | Unverified | Done |
| [`0965`](src/game/scm_vm.cpp#L6206) | `IS_CHAR_SWIMMING` | Unverified | Done |
| [`0966`](src/game/scm_vm.cpp#L6289) | `GET_CHAR_SWIM_STATE` | Unverified | Done |
| [`0A28`](src/game/scm_vm.cpp#L5727) | `SET_SWIM_SPEED` | Unverified | Done |
| [`07E1`](src/game/scm_vm.cpp#L8298) | `TASK_SWIM_TO_COORD` | Unverified | Done |
| [`04D8`](src/game/scm_vm.cpp#L7146) | `SET_CHAR_DROWNS_IN_WATER` | Unverified | Done |
| [`02BF`](src/game/scm_vm.cpp#L9756) | `IS_CAR_IN_WATER` | Unverified | Done |
| [`039C`](src/game/scm_vm.cpp#L7147) | `SET_CAR_WATERTIGHT` | Unverified | Done |
| [`02D3`](src/game/scm_vm.cpp#L6958) | `BOAT_GOTO_COORDS` | Unverified | Done |
| [`02DB`](src/game/scm_vm.cpp#L6964) | `SET_BOAT_CRUISE_SPEED` | Unverified | Done |
| [`0323`](src/game/scm_vm.cpp#L6965) | `ANCHOR_BOAT` | Unverified | Done |

## Fixed-wing flight and landing gear

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`04D2`](src/game/scm_vm.cpp#L6841) | `PLANE_GOTO_COORDS` | Unverified | Done |
| [`070F`](src/game/scm_vm.cpp#L6842) | `PLANE_FLY_IN_DIRECTION` | Unverified | Done |
| [`0710`](src/game/scm_vm.cpp#L6843) | `PLANE_FOLLOW_ENTITY` | Unverified | Done |
| [`0742`](src/game/scm_vm.cpp#L6866) | `SET_PLANE_THROTTLE` | Unverified | Done |
| [`0745`](src/game/scm_vm.cpp#L6885) | `PLANE_STARTS_IN_AIR` | Unverified | Done |
| [`08E6`](src/game/scm_vm.cpp#L6833) | `SET_PLANE_UNDERCARRIAGE_UP` | Unverified | Done |
| [`091F`](src/game/scm_vm.cpp#L6886) | `GET_PLANE_UNDERCARRIAGE_POSITION` | Unverified | Done |

## Garage doors, mission deliveries and resprays

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`021B`](src/game/scm_vm.cpp#L8935) | `SET_TARGET_CAR_FOR_MISSION_GARAGE` | Unverified | Done |
| [`0299`](src/game/scm_vm.cpp#L8936) | `ACTIVATE_GARAGE` | Unverified | Done |
| [`02B9`](src/game/scm_vm.cpp#L8937) | `DEACTIVATE_GARAGE` | Unverified | Done |
| [`02FA`](src/game/scm_vm.cpp#L8938) | `CHANGE_GARAGE_TYPE` | Unverified | Done |
| [`0360`](src/game/scm_vm.cpp#L8939) | `OPEN_GARAGE` | Unverified | Done |
| [`0361`](src/game/scm_vm.cpp#L8940) | `CLOSE_GARAGE` | Unverified | Done |
| [`03B0`](src/game/scm_vm.cpp#L8941) | `IS_GARAGE_OPEN` | Unverified | Done |
| [`03B1`](src/game/scm_vm.cpp#L8942) | `IS_GARAGE_CLOSED` | Unverified | Done |
| [`09D4`](src/game/scm_vm.cpp#L7263) | `CLEAR_WANTED_LEVEL_IN_GARAGE` | Unverified | Done |

## Vehicle upgrades and paintjobs

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`06E5`](src/game/scm_vm.cpp#L6717) | `GET_AVAILABLE_VEHICLE_MOD` | Unverified | Done |
| [`06E6`](src/game/scm_vm.cpp#L6718) | `GET_VEHICLE_MOD_TYPE` | Unverified | Done |
| [`06E7`](src/game/scm_vm.cpp#L6719) | `ADD_VEHICLE_MOD` | Unverified | Done |
| [`06E8`](src/game/scm_vm.cpp#L6720) | `REMOVE_VEHICLE_MOD` | Unverified | Done |
| [`06E9`](src/game/scm_vm.cpp#L6721) | `REQUEST_VEHICLE_MOD` | Unverified | Done |
| [`06EA`](src/game/scm_vm.cpp#L6722) | `HAS_VEHICLE_MOD_LOADED` | Unverified | Done |
| [`06EB`](src/game/scm_vm.cpp#L6723) | `MARK_VEHICLE_MOD_AS_NO_LONGER_NEEDED` | Unverified | Done |
| [`06ED`](src/game/scm_vm.cpp#L6443) | `GIVE_VEHICLE_PAINTJOB` | Unverified | Done |
| [`0988`](src/game/scm_vm.cpp#L6887) | `GET_CURRENT_VEHICLE_PAINTJOB` | Unverified | Done |
| [`096B`](src/game/scm_vm.cpp#L6707) | `STORE_CAR_MOD_STATE` | Unverified | Done |
| [`096C`](src/game/scm_vm.cpp#L6708) | `RESTORE_CAR_MOD_STATE` | Unverified | Done |

## Mod shops and touch menus

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`075E`](src/game/scm_vm.cpp#L11392) | `LOAD_SHOP` | Unverified | Done |
| [`0760`](src/game/scm_vm.cpp#L11406) | `GET_ITEM_IN_SHOP` | Unverified | Done |
| [`0783`](src/game/scm_vm.cpp#L11426) | `GET_SHOPPING_EXTRA_INFO` | Unverified | Done |
| [`08D4`](src/game/scm_vm.cpp#L11462) | `CREATE_MENU` | Unverified | Done |
| [`08D6`](src/game/scm_vm.cpp#L11527) | `SET_MENU_COLUMN_ORIENTATION` | Unverified | Done |
| [`08D8`](src/game/scm_vm.cpp#L11483) | `GET_MENU_ITEM_ACCEPTED` | Unverified | Done |
| [`08DB`](src/game/scm_vm.cpp#L11491) | `SET_MENU_COLUMN` | Unverified | Done |
| [`08EE`](src/game/scm_vm.cpp#L11510) | `SET_MENU_ITEM_WITH_NUMBER` | Unverified | Done |
| [`08EF`](src/game/scm_vm.cpp#L11510) | `SET_MENU_ITEM_WITH_2_NUMBERS` | Unverified | Done |
| [`0964`](src/game/scm_vm.cpp#L11462) | `CREATE_MENU_GRID` | Unverified | Done |
| [`09DB`](src/game/scm_vm.cpp#L11527) | `SET_MENU_COLUMN_WIDTH` | Unverified | Done |
| [`0A22`](src/game/scm_vm.cpp#L11529) | `CHANGE_CAR_COLOUR_FROM_MENU` | Unverified | Done |
| [`0A23`](src/game/scm_vm.cpp#L11528) | `HIGHLIGHT_MENU_ITEM` | Unverified | Done |

## Gang recruitment and group orders

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`07B4`](src/game/scm_vm.cpp#L9492) | `SET_PLAYER_GROUP_RECRUITMENT` | Unverified | Done |
| [`0956`](src/game/scm_vm.cpp#L9451) | `FIND_MAX_NUMBER_OF_GROUP_MEMBERS` | Unverified | Done |
| [`08F4`](src/game/scm_vm.cpp#L9496) | `SET_SCRIPT_LIMIT_TO_GANG_SIZE` | Unverified | Done |
| [`046D`](src/game/scm_vm.cpp#L9401) | `GET_NUMBER_OF_FOLLOWERS` | Unverified | Done |
| [`07CB`](src/game/scm_vm.cpp#L9486) | `LISTEN_TO_PLAYER_GROUP_COMMANDS` | Unverified | Done |
| [`0940`](src/game/scm_vm.cpp#L9474) | `SET_GROUP_FOLLOW_STATUS` | Unverified | Done |
| [`0A20`](src/game/scm_vm.cpp#L9480) | `SET_PLAYER_GROUP_TO_FOLLOW_ALWAYS` | Unverified | Done |
| [`0A31`](src/game/scm_vm.cpp#L9481) | `SET_PLAYER_GROUP_TO_FOLLOW_NEVER` | Unverified | Done |
| [`06F0`](src/game/scm_vm.cpp#L9438) | `SET_GROUP_SEPARATION_RANGE` | Unverified | Done |
| [`087F`](src/game/scm_vm.cpp#L9445) | `SET_CHAR_NEVER_LEAVES_GROUP` | Unverified | Done |
| [`09DD`](src/game/scm_vm.cpp#L9454) | `MAKE_ROOM_IN_PLAYER_GANG_FOR_MISSION_PEDS` | Unverified | Done |

## Vehicle damage and collisions

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`01EC`](src/game/scm_vm.cpp#L8820) | `SET_CAR_HEAVY` | Done | Done |
| [`03AB`](src/game/scm_vm.cpp#L7148) | `SET_CAR_STRONG` | Unverified | Done |
| [`03ED`](src/game/scm_vm.cpp#L7151) | `SET_UPSIDEDOWN_CAR_NOT_DAMAGED` | Done | Done |
| [`03F4`](src/game/scm_vm.cpp#L7142) | `SET_ALL_CARS_CAN_BE_DAMAGED` | Done | Done |
| [`0495`](src/game/scm_vm.cpp#L8582) | `IS_CAR_ON_FIRE` | Done | Done |
| [`051D`](src/game/scm_vm.cpp#L9712) | `HAS_CAR_BEEN_DAMAGED_BY_CAR` | Done | Done |
| [`053F`](src/game/scm_vm.cpp#L7159) | `SET_CAN_BURST_CAR_TYRES` | Done | Done |
| [`081D`](src/game/scm_vm.cpp#L6645) | `SET_CAR_ENGINE_BROKEN` | Done | Done |
| [`099A`](src/game/scm_vm.cpp#L8821) | `SET_CAR_COLLISION` | Done | Done |
| [`0496`](src/game/scm_vm.cpp#L7916) | `IS_CAR_TYRE_BURST` | Done | Done |
| [`04FE`](src/game/scm_vm.cpp#L7917) | `BURST_CAR_TYRE` | Done | Done |
| [`0699`](src/game/scm_vm.cpp#L7918) | `FIX_CAR_TYRE` | Done | Done |
| [`0689`](src/game/scm_vm.cpp#L7925) | `POP_CAR_DOOR` | Done | Done |
| [`068A`](src/game/scm_vm.cpp#L7926) | `FIX_CAR_DOOR` | Done | Done |
| [`0697`](src/game/scm_vm.cpp#L7927) | `POP_CAR_PANEL` | Done | Done |
| [`0698`](src/game/scm_vm.cpp#L7928) | `FIX_CAR_PANEL` | Done | Done |
| [`0730`](src/game/scm_vm.cpp#L7929) | `DAMAGE_CAR_PANEL` | Done | Done |
| [`073C`](src/game/scm_vm.cpp#L7930) | `DAMAGE_CAR_DOOR` | Done | Done |
| [`09BB`](src/game/scm_vm.cpp#L7959) | `IS_CAR_DOOR_DAMAGED` | Done | Done |
| [`0224`](src/game/scm_vm.cpp#L8927) | `SET_CAR_HEALTH` | Done | Done |
| [`0A30`](src/game/scm_vm.cpp#L8993) | `FIX_CAR` | Done | Done |
| [`03C9`](src/game/scm_vm.cpp#L7911) | `IS_CAR_VISIBLY_DAMAGED` | Done | Done |

## Vehicle occupants and door control

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0430`](src/game/scm_vm.cpp#L7757) | `WARP_CHAR_INTO_CAR_AS_PASSENGER` | Open | Done |
| [`0526`](src/game/scm_vm.cpp#L7149) | `SET_CHAR_STAY_IN_CAR_WHEN_JACKED` | Unverified | Done |
| [`0560`](src/game/scm_vm.cpp#L7729) | `CREATE_RANDOM_CHAR_AS_DRIVER` | Unverified | Done |
| [`072A`](src/game/scm_vm.cpp#L8323) | `TASK_WARP_CHAR_INTO_CAR_AS_DRIVER` | Unverified | Done |
| [`072B`](src/game/scm_vm.cpp#L8322) | `TASK_WARP_CHAR_INTO_CAR_AS_PASSENGER` | Open | Done |
| [`08C6`](src/game/scm_vm.cpp#L6608) | `SET_CHAR_CAN_BE_KNOCKED_OFF_BIKE` | Unverified | Done |
| [`095E`](src/game/scm_vm.cpp#L7948) | `CONTROL_CAR_DOOR` | Done | Done |
| [`09C9`](src/game/scm_vm.cpp#L7815) | `REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION` | Unverified | Done |
| [`04E1`](src/game/scm_vm.cpp#L7940) | `POP_CAR_BOOT` | Done | Done |
| [`0508`](src/game/scm_vm.cpp#L7941) | `CLOSE_ALL_CAR_DOORS` | Done | Done |
| [`095F`](src/game/scm_vm.cpp#L7960) | `GET_DOOR_ANGLE_RATIO` | Done | Done |
| [`08A6`](src/game/scm_vm.cpp#L7949) | `OPEN_CAR_DOOR_A_BIT` | Done | Done |
| [`08A7`](src/game/scm_vm.cpp#L7958) | `IS_CAR_DOOR_FULLY_OPEN` | Done | Done |
| [`0657`](src/game/scm_vm.cpp#L7968) | `OPEN_CAR_DOOR` | Done | Done |

## Traffic behaviour and path switches

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`00AE`](src/game/scm_vm.cpp#L6484) | `SET_CAR_DRIVING_STYLE` | Partial | Done |
| [`048B`](src/game/scm_vm.cpp#L7881) | `SET_CAR_RANDOM_ROUTE_SEED` | Unverified | Done |
| [`06BB`](src/game/scm_vm.cpp#L8429) | `TASK_DRIVE_POINT_ROUTE` | Unverified | Done |
| [`01E7`](src/game/scm_vm.cpp#L6584) | `SWITCH_ROADS_ON` | Unverified | Done |
| [`01E8`](src/game/scm_vm.cpp#L6584) | `SWITCH_ROADS_OFF` | Unverified | Done |
| [`022A`](src/game/scm_vm.cpp#L6585) | `SWITCH_PED_ROADS_ON` | Unverified | Done |
| [`022B`](src/game/scm_vm.cpp#L6585) | `SWITCH_PED_ROADS_OFF` | Unverified | Done |
| [`091D`](src/game/scm_vm.cpp#L6586) | `SWITCH_ROADS_BACK_TO_ORIGINAL` | Unverified | Done |
| [`091E`](src/game/scm_vm.cpp#L6586) | `SWITCH_PED_ROADS_BACK_TO_ORIGINAL` | Unverified | Done |
| [`0994`](src/game/scm_vm.cpp#L6996) | `MARK_ROAD_NODE_AS_DONT_WANDER` | Unverified | Done |

## Melee, recovery and threat scanning

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`07FE`](src/game/scm_vm.cpp#L8189) | `GIVE_MELEE_ATTACK_TO_CHAR` | Unverified | Done |
| [`05BB`](src/game/scm_vm.cpp#L8297) | `TASK_FALL_AND_GET_UP` | Unverified | Done |
| [`0673`](src/game/scm_vm.cpp#L8297) | `TASK_DIVE_AND_GET_UP` | Unverified | Done |
| [`0946`](src/game/scm_vm.cpp#L8183) | `SET_CHAR_USES_UPPERBODY_DAMAGE_ANIMS_ONLY` | Unverified | Done |
| [`0688`](src/game/scm_vm.cpp#L8295) | `TASK_TOGGLE_PED_THREAT_SCANNER` | Unverified | Done |

## Script camera channels and collision

The DS uses four deterministic shake profiles and resolves obstructions against resident collision geometry.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0920`](src/game/scm_vm.cpp#L12105) | `CAMERA_SET_VECTOR_TRACK` | Unverified | Done |
| [`0936`](src/game/scm_vm.cpp#L12106) | `CAMERA_SET_VECTOR_MOVE` | Unverified | Done |
| [`0922`](src/game/scm_vm.cpp#L12118) | `CAMERA_SET_LERP_FOV` | Unverified | Done |
| [`099C`](src/game/scm_vm.cpp#L7094) | `CAMERA_SET_SHAKE_SIMULATION_SIMPLE` | Unverified | Done |
| [`09EC`](src/game/scm_vm.cpp#L7042) | `ALLOW_FIXED_CAMERA_COLLISION` | Unverified | Done |

## NPC approaches and following

Streamed NPCs use resident path nodes. Footstep tracking retains eight positions per actor.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05D9`](src/game/scm_vm.cpp#L8359) | `TASK_GOTO_CHAR` | Unverified | Done |
| [`06A8`](src/game/scm_vm.cpp#L8316) | `TASK_GOTO_CHAR_OFFSET` | Unverified | Done |
| [`0772`](src/game/scm_vm.cpp#L8365) | `TASK_GOTO_CAR` | Unverified | Done |
| [`0850`](src/game/scm_vm.cpp#L8366) | `TASK_FOLLOW_FOOTSTEPS` | Unverified | Done |
| [`0859`](src/game/scm_vm.cpp#L8367) | `TASK_WALK_ALONGSIDE_CHAR` | Unverified | Done |

## Street furniture and scripted attractors

The DS uses loaded street furniture and existing PED clips. Three related
commands remain partial. The fifth field of 061D is undocumented. 0621
supports matching sequence commands and standalone ATM or seating tasks.
08A0 recognizes BENCH, SEAT and ATM placements alongside script objects.
Other static map attractor types still need placement data.

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05C7`](src/game/scm_vm.cpp#L8303) | `TASK_USE_ATM` | Unverified | Done |
| [`06B0`](src/game/scm_vm.cpp#L8304) | `TASK_SIT_DOWN` | Unverified | Done |
| [`06E2`](src/game/scm_vm.cpp#L10492) | `TASK_GO_TO_OBJECT` | Unverified | Done |
| [`074C`](src/game/scm_vm.cpp#L8313) | `TASK_USE_ATTRACTOR` | Unverified | Done |
| [`0642`](src/game/scm_vm.cpp#L11711) | `IS_CHAR_AT_SCRIPTED_ATTRACTOR` | Unverified | Done |

## Shared VM overview

The [dispatch audit](tools/scm_coverage.mjs) classifies **1096 dedicated handlers**, **533 known partial handlers** and **0 functional fallbacks**. The topic sections above retain the existing reviews. [Additional dedicated handlers](#additional-dedicated-handlers) lists the remaining dedicated commands.

### Known partial handlers

| Category | Opcodes |
|---|---:|
| [Characters and groups](#bereich-1) | 96 |
| [NPC tasks](#bereich-2) | 41 |
| [Player and controls](#bereich-3) | 34 |
| [Vehicles and garages](#bereich-4) | 40 |
| [Aircraft, trains, boats and trailers](#bereich-5) | 5 |
| [World and paths](#bereich-6) | 57 |
| [Objects and pickups](#bereich-7) | 44 |
| [Camera and cutscenes](#bereich-8) | 33 |
| [Lighting and effects](#bereich-9) | 38 |
| [HUD, radar and text](#bereich-10) | 53 |
| [Audio and conversations](#bereich-11) | 16 |
| [Streaming and scripts](#bereich-12) | 10 |
| [Gameplay and statistics](#bereich-13) | 60 |
| [Shops and menus](#bereich-14) | 4 |
| [Math](#bereich-15) | 1 |
| [Other commands](#bereich-17) | 1 |
| **Total** | **533** |

<a id="bereich-1"></a>
### Characters and groups (96)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0114`](src/game/scm_vm.cpp#L7339) | `ADD_AMMO_TO_CHAR` | Unverified | Partial |
| [`017B`](src/game/scm_vm.cpp#L7340) | `SET_CHAR_AMMO` | Unverified | Partial |
| [`01C5`](src/game/scm_vm.cpp#L6407) | `DONT_REMOVE_CHAR` | Unverified | Partial |
| [`0237`](src/game/scm_vm.cpp#L7477) | `SET_GANG_WEAPONS` | Unverified | Partial |
| [`0245`](src/game/scm_vm.cpp#L9575) | `SET_ANIM_GROUP_FOR_CHAR` | Unverified | Partial |
| [`02CB`](src/game/scm_vm.cpp#L9038) | `IS_CHAR_ON_SCREEN` | Unverified | Partial |
| [`02D6`](src/game/scm_vm.cpp#L8023) | `IS_CHAR_SHOOTING_IN_AREA` | Unverified | Partial |
| [`031D`](src/game/scm_vm.cpp#L9696) | `HAS_CHAR_BEEN_DAMAGED_BY_WEAPON` | Unverified | Partial |
| [`0321`](src/game/scm_vm.cpp#L8143) | `EXPLODE_CHAR_HEAD` | Unverified | Partial |
| [`0332`](src/game/scm_vm.cpp#L8180) | `SET_CHAR_BLEEDING` | Unverified | Partial |
| [`0337`](src/game/scm_vm.cpp#L6438) | `SET_CHAR_VISIBLE` | Unverified | Partial |
| [`0376`](src/game/scm_vm.cpp#L7680) | `CREATE_RANDOM_CHAR` | Unverified | Partial |
| [`0393`](src/game/scm_vm.cpp#L10593) | `SET_CHAR_ANIM_SPEED` | Unverified | Partial |
| [`039E`](src/game/scm_vm.cpp#L7162) | `SET_CHAR_CANT_BE_DRAGGED_OUT` | Unverified | Partial |
| [`03A3`](src/game/scm_vm.cpp#L6347) | `IS_CHAR_MALE` | Unverified | Partial |
| [`03FE`](src/game/scm_vm.cpp#L6352) | `SET_CHAR_MONEY` | Unverified | Partial |
| [`0433`](src/game/scm_vm.cpp#L8177) | `SET_CHAR_IS_CHRIS_CRIMINAL` | Unverified | Partial |
| [`0446`](src/game/scm_vm.cpp#L7160) | `SET_CHAR_SUFFERS_CRITICAL_HITS` | Unverified | Partial |
| [`0464`](src/game/scm_vm.cpp#L6236) | `ATTACH_CHAR_TO_CAR` | Unverified | Partial |
| [`0480`](src/game/scm_vm.cpp#L9028) | `CAN_CHAR_SEE_DEAD_CHAR` | Unverified | Partial |
| [`0489`](src/game/scm_vm.cpp#L10701) | `SHUT_CHAR_UP` | Unverified | Partial |
| [`0491`](src/game/scm_vm.cpp#L7380) | `HAS_CHAR_GOT_WEAPON` | Unverified | Partial |
| [`04B8`](src/game/scm_vm.cpp#L7327) | `GET_CHAR_WEAPON_IN_SLOT` | Unverified | Partial |
| [`04C5`](src/game/scm_vm.cpp#L9040) | `HAS_CHAR_BEEN_PHOTOGRAPHED` | Unverified | Partial |
| [`04F4`](src/game/scm_vm.cpp#L6236) | `ATTACH_CHAR_TO_OBJECT` | Unverified | Partial |
| [`0503`](src/game/scm_vm.cpp#L9639) | `CREATE_SWAT_ROPE` | Unverified | Partial |
| [`051B`](src/game/scm_vm.cpp#L9710) | `HAS_CHAR_BEEN_DAMAGED_BY_CAR` | Unverified | Partial |
| [`054A`](src/game/scm_vm.cpp#L8186) | `SET_CHAR_CAN_BE_SHOT_IN_VEHICLE` | Unverified | Partial |
| [`0561`](src/game/scm_vm.cpp#L7685) | `CREATE_RANDOM_CHAR_AS_PASSENGER` | Unverified | Partial |
| [`0568`](src/game/scm_vm.cpp#L7161) | `SET_CHAR_NEVER_TARGETTED` | Unverified | Partial |
| [`0597`](src/game/scm_vm.cpp#L8019) | `IS_CHAR_DUCKING` | Unverified | Partial |
| [`060F`](src/game/scm_vm.cpp#L6440) | `SET_SENSE_RANGE` | Unverified | Partial |
| [`0612`](src/game/scm_vm.cpp#L10595) | `SET_CHAR_ANIM_PLAYING_FLAG` | Unverified | Partial |
| [`0614`](src/game/scm_vm.cpp#L10597) | `SET_CHAR_ANIM_CURRENT_TIME` | Unverified | Partial |
| [`0619`](src/game/scm_vm.cpp#L11767) | `SET_CHAR_COLLISION` | Unverified | Partial |
| [`061A`](src/game/scm_vm.cpp#L10598) | `GET_CHAR_ANIM_TOTAL_TIME` | Unverified | Partial |
| [`061D`](src/game/scm_vm.cpp#L11642) | `ADD_ATTRACTOR` | Unverified | Partial |
| [`061E`](src/game/scm_vm.cpp#L11671) | `CLEAR_ATTRACTOR` | Unverified | Partial |
| [`0621`](src/game/scm_vm.cpp#L11680) | `CREATE_CHAR_AT_ATTRACTOR` | Unverified | Partial |
| [`062F`](src/game/scm_vm.cpp#L9416) | `CREATE_GROUP` | Unverified | Partial |
| [`0630`](src/game/scm_vm.cpp#L9502) | `SET_GROUP_LEADER` | Unverified | Partial |
| [`0631`](src/game/scm_vm.cpp#L9503) | `SET_GROUP_MEMBER` | Unverified | Partial |
| [`0648`](src/game/scm_vm.cpp#L8348) | `SET_FOLLOW_NODE_THRESHOLD_DISTANCE` | Unverified | Partial |
| [`065C`](src/game/scm_vm.cpp#L11957) | `REMOVE_DECISION_MAKER` | Unverified | Partial |
| [`0680`](src/game/scm_vm.cpp#L11672) | `ADD_PEDTYPE_AS_ATTRACTOR_USER` | Unverified | Partial |
| [`06A7`](src/game/scm_vm.cpp#L6236) | `ATTACH_CHAR_TO_BIKE` | Unverified | Partial |
| [`06AC`](src/game/scm_vm.cpp#L8129) | `GET_CHAR_SPEED` | Unverified | Partial |
| [`06AD`](src/game/scm_vm.cpp#L11939) | `SET_GROUP_DECISION_MAKER` | Unverified | Partial |
| [`06AE`](src/game/scm_vm.cpp#L11900) | `LOAD_GROUP_DECISION_MAKER` | Unverified | Partial |
| [`06FF`](src/game/scm_vm.cpp#L6279) | `ARE_ANY_CHARS_NEAR_CHAR` | Unverified | Partial |
| [`070B`](src/game/scm_vm.cpp#L10505) | `DROP_OBJECT` | Unverified | Partial |
| [`0749`](src/game/scm_vm.cpp#L11867) | `CLEAR_GROUP_DECISION_MAKER_EVENT_RESPONSE` | Unverified | Partial |
| [`074A`](src/game/scm_vm.cpp#L11868) | `ADD_GROUP_DECISION_MAKER_EVENT_RESPONSE` | Unverified | Partial |
| [`0770`](src/game/scm_vm.cpp#L8174) | `SET_CHAR_IS_TARGET_PRIORITY` | Unverified | Partial |
| [`077B`](src/game/scm_vm.cpp#L9558) | `CLEAR_CHAR_RELATIONSHIP` | Unverified | Partial |
| [`077C`](src/game/scm_vm.cpp#L9559) | `CLEAR_ALL_CHAR_RELATIONSHIPS` | Unverified | Partial |
| [`07A0`](src/game/scm_vm.cpp#L10479) | `PERFORM_SEQUENCE_TASK_FROM_PROGRESS` | Unverified | Partial |
| [`07A1`](src/game/scm_vm.cpp#L9608) | `SET_NEXT_DESIRED_MOVE_STATE` | Unverified | Partial |
| [`07A9`](src/game/scm_vm.cpp#L10116) | `IS_CHAR_IN_ANY_SEARCHLIGHT` | Unverified | Partial |
| [`07B3`](src/game/scm_vm.cpp#L9425) | `SET_GROUP_DEFAULT_TASK_ALLOCATOR` | Unverified | Partial |
| [`07DD`](src/game/scm_vm.cpp#L8188) | `SET_CHAR_SHOOT_RATE` | Unverified | Partial |
| [`07E5`](src/game/scm_vm.cpp#L11904) | `COPY_CHAR_DECISION_MAKER` | Unverified | Partial |
| [`07E6`](src/game/scm_vm.cpp#L11901) | `COPY_GROUP_DECISION_MAKER` | Unverified | Partial |
| [`0816`](src/game/scm_vm.cpp#L6463) | `SET_CHAR_KINDA_STAY_IN_SAME_PLACE` | Unverified | Partial |
| [`0818`](src/game/scm_vm.cpp#L8015) | `IS_CHAR_IN_AIR` | Unverified | Partial |
| [`0819`](src/game/scm_vm.cpp#L6287) | `GET_CHAR_HEIGHT_ABOVE_GROUND` | Unverified | Partial |
| [`081A`](src/game/scm_vm.cpp#L8190) | `SET_CHAR_WEAPON_SKILL` | Unverified | Partial |
| [`083C`](src/game/scm_vm.cpp#L6307) | `SET_CHAR_VELOCITY` | Unverified | Partial |
| [`083D`](src/game/scm_vm.cpp#L6325) | `GET_CHAR_VELOCITY` | Unverified | Partial |
| [`083E`](src/game/scm_vm.cpp#L6308) | `SET_CHAR_ROTATION` | Unverified | Partial |
| [`0856`](src/game/scm_vm.cpp#L6353) | `SET_CHAR_ALLOWED_TO_DUCK` | Unverified | Partial |
| [`087D`](src/game/scm_vm.cpp#L10470) | `SET_GROUP_SEQUENCE` | Unverified | Partial |
| [`087E`](src/game/scm_vm.cpp#L8182) | `SET_CHAR_DROPS_WEAPONS_WHEN_DEAD` | Unverified | Partial |
| [`0887`](src/game/scm_vm.cpp#L6252) | `SET_HEADING_LIMIT_FOR_ATTACHED_CHAR` | Unverified | Partial |
| [`0889`](src/game/scm_vm.cpp#L6326) | `GET_DEAD_CHAR_COORDINATES` | Unverified | Partial |
| [`089F`](src/game/scm_vm.cpp#L6288) | `GET_PED_TYPE` | Partial | Partial |
| [`08C7`](src/game/scm_vm.cpp#L6366) | `SET_CHAR_COORDINATES_DONT_WARP_GANG` | Unverified | Partial |
| [`093B`](src/game/scm_vm.cpp#L8175) | `SET_CHAR_BULLETPROOF_VEST` | Unverified | Partial |
| [`0947`](src/game/scm_vm.cpp#L10674) | `SET_CHAR_SAY_CONTEXT` | Unverified | Partial |
| [`094D`](src/game/scm_vm.cpp#L10720) | `IS_CHAR_TALKING` | Unverified | Partial |
| [`094E`](src/game/scm_vm.cpp#L10703) | `DISABLE_CHAR_SPEECH` | Unverified | Partial |
| [`094F`](src/game/scm_vm.cpp#L10704) | `ENABLE_CHAR_SPEECH` | Unverified | Partial |
| [`0961`](src/game/scm_vm.cpp#L6465) | `SET_CHAR_KEEP_TASK` | Unverified | Partial |
| [`0978`](src/game/scm_vm.cpp#L11902) | `COPY_SHARED_CHAR_DECISION_MAKER` | Unverified | Partial |
| [`0982`](src/game/scm_vm.cpp#L8176) | `SET_CHAR_FORCE_DIE_IN_CAR` | Unverified | Partial |
| [`09A1`](src/game/scm_vm.cpp#L10505) | `DROP_SECOND_OBJECT` | Unverified | Partial |
| [`09A7`](src/game/scm_vm.cpp#L8178) | `SET_CHAR_DRUGGED_UP` | Unverified | Partial |
| [`09A8`](src/game/scm_vm.cpp#L8074) | `IS_CHAR_HEAD_MISSING` | Unverified | Partial |
| [`09B5`](src/game/scm_vm.cpp#L8184) | `SET_CHAR_SIGNAL_AFTER_KILL` | Unverified | Partial |
| [`09BC`](src/game/scm_vm.cpp#L6365) | `SET_CHAR_COORDINATES_DONT_WARP_GANG_NO_OFFSET` | Unverified | Partial |
| [`09D5`](src/game/scm_vm.cpp#L10675) | `SET_CHAR_SAY_CONTEXT_IMPORTANT` | Unverified | Partial |
| [`09D6`](src/game/scm_vm.cpp#L10676) | `SET_CHAR_SAY_SCRIPT` | Unverified | Partial |
| [`09F2`](src/game/scm_vm.cpp#L11964) | `DOES_DECISION_MAKER_EXIST` | Unverified | Partial |
| [`09F4`](src/game/scm_vm.cpp#L8349) | `IGNORE_HEIGHT_DIFFERENCE_FOLLOWING_NODES` | Unverified | Partial |
| [`09F6`](src/game/scm_vm.cpp#L7150) | `SET_CHAR_GET_OUT_UPSIDE_DOWN_CAR` | Unverified | Partial |
| [`0A27`](src/game/scm_vm.cpp#L8181) | `SET_DEATH_WEAPONS_PERSIST` | Unverified | Partial |

<a id="bereich-2"></a>
### NPC tasks (41)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05BC`](src/game/scm_vm.cpp#L8299) | `TASK_JUMP` | Unverified | Partial |
| [`05BE`](src/game/scm_vm.cpp#L8301) | `TASK_DIE` | Unverified | Partial |
| [`05C0`](src/game/scm_vm.cpp#L8292) | `TASK_LOOK_AT_VEHICLE` | Unverified | Partial |
| [`05C1`](src/game/scm_vm.cpp#L8302) | `TASK_SAY` | Unverified | Partial |
| [`05C2`](src/game/scm_vm.cpp#L8303) | `TASK_SHAKE_FIST` | Unverified | Partial |
| [`05C9`](src/game/scm_vm.cpp#L8310) | `TASK_LOOK_ABOUT` | Unverified | Partial |
| [`05D8`](src/game/scm_vm.cpp#L8427) | `TASK_FOLLOW_POINT_ROUTE` | Unverified | Partial |
| [`0603`](src/game/scm_vm.cpp#L8325) | `TASK_GO_TO_COORD_ANY_MEANS` | Unverified | Partial |
| [`0634`](src/game/scm_vm.cpp#L8240) | `TASK_KILL_CHAR_ON_FOOT_WHILE_DUCKING` | Unverified | Partial |
| [`0635`](src/game/scm_vm.cpp#L8308) | `TASK_AIM_GUN_AT_CHAR` | Unverified | Partial |
| [`0637`](src/game/scm_vm.cpp#L8241) | `TASK_GO_TO_COORD_WHILE_SHOOTING` | Unverified | Partial |
| [`0655`](src/game/scm_vm.cpp#L8292) | `TASK_LOOK_AT_OBJECT` | Unverified | Partial |
| [`0667`](src/game/scm_vm.cpp#L8242) | `TASK_AIM_GUN_AT_COORD` | Unverified | Partial |
| [`0668`](src/game/scm_vm.cpp#L8309) | `TASK_SHOOT_AT_COORD` | Unverified | Partial |
| [`0672`](src/game/scm_vm.cpp#L8243) | `TASK_DESTROY_CAR` | Unverified | Partial |
| [`06A5`](src/game/scm_vm.cpp#L8297) | `TASK_DIVE_FROM_ATTACHMENT_AND_GET_UP` | Unverified | Partial |
| [`06A9`](src/game/scm_vm.cpp#L8292) | `TASK_LOOK_AT_COORD` | Unverified | Partial |
| [`06C2`](src/game/scm_vm.cpp#L8244) | `TASK_GO_TO_COORD_WHILE_AIMING` | Unverified | Partial |
| [`06E3`](src/game/scm_vm.cpp#L8230) | `TASK_WEAPON_ROLL` | Unverified | Partial |
| [`070A`](src/game/scm_vm.cpp#L10518) | `TASK_PICK_UP_OBJECT` | Unverified | Partial |
| [`0713`](src/game/scm_vm.cpp#L8245) | `TASK_DRIVE_BY` | Unverified | Partial |
| [`0729`](src/game/scm_vm.cpp#L8294) | `TASK_USE_MOBILE_PHONE` | Unverified | Partial |
| [`074D`](src/game/scm_vm.cpp#L8246) | `TASK_SHOOT_AT_CHAR` | Unverified | Partial |
| [`0762`](src/game/scm_vm.cpp#L8301) | `TASK_DEAD` | Unverified | Partial |
| [`078F`](src/game/scm_vm.cpp#L8298) | `TASK_CLIMB` | Unverified | Partial |
| [`07A3`](src/game/scm_vm.cpp#L8247) | `TASK_GOTO_CHAR_AIMING` | Unverified | Partial |
| [`07A5`](src/game/scm_vm.cpp#L8248) | `TASK_KILL_CHAR_ON_FOOT_TIMED` | Unverified | Partial |
| [`07A7`](src/game/scm_vm.cpp#L8300) | `TASK_JETPACK` | Unverified | Partial |
| [`07BC`](src/game/scm_vm.cpp#L8312) | `TASK_SET_CHAR_DECISION_MAKER` | Unverified | Partial |
| [`07C9`](src/game/scm_vm.cpp#L10493) | `TASK_COMPLEX_PICKUP_OBJECT` | Unverified | Partial |
| [`07CD`](src/game/scm_vm.cpp#L10538) | `TASK_CHAR_SLIDE_TO_COORD` | Unverified | Partial |
| [`0804`](src/game/scm_vm.cpp#L10539) | `TASK_CHAR_SLIDE_TO_COORD_AND_PLAY_ANIM` | Unverified | Partial |
| [`0817`](src/game/scm_vm.cpp#L8428) | `TASK_FOLLOW_PATROL_ROUTE` | Unverified | Partial |
| [`0829`](src/game/scm_vm.cpp#L10540) | `TASK_DIE_NAMED_ANIM` | Unverified | Partial |
| [`085B`](src/game/scm_vm.cpp#L8298) | `TASK_KINDA_STAY_IN_SAME_PLACE` | Unverified | Partial |
| [`088A`](src/game/scm_vm.cpp#L10541) | `TASK_PLAY_ANIM_WITH_FLAGS` | Unverified | Partial |
| [`08A0`](src/game/scm_vm.cpp#L11584) | `TASK_USE_CLOSEST_MAP_ATTRACTOR` | Unverified | Partial |
| [`099F`](src/game/scm_vm.cpp#L8311) | `TASK_SET_IGNORE_WEAPON_RANGE_FLAG` | Unverified | Partial |
| [`09A0`](src/game/scm_vm.cpp#L10517) | `TASK_PICK_UP_SECOND_OBJECT` | Unverified | Partial |
| [`0A1A`](src/game/scm_vm.cpp#L10542) | `TASK_PLAY_ANIM_SECONDARY` | Unverified | Partial |
| [`0A1D`](src/game/scm_vm.cpp#L8307) | `TASK_HAND_GESTURE` | Unverified | Partial |

<a id="bereich-3"></a>
### Player and controls (34)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`00E2`](src/game/scm_vm.cpp#L8628) | `GET_PAD_STATE` | Unverified | Partial |
| [`015B`](src/game/scm_vm.cpp#L5098) | `SHAKE_PAD` | Unverified | Partial |
| [`0293`](src/game/scm_vm.cpp#L6597) | `GET_CONTROLLER_MODE` | Unverified | Partial |
| [`0297`](src/game/scm_vm.cpp#L8139) | `RESET_NUM_OF_MODELS_KILLED_BY_PLAYER` | Unverified | Partial |
| [`0298`](src/game/scm_vm.cpp#L8081) | `GET_NUM_OF_MODELS_KILLED_BY_PLAYER` | Unverified | Partial |
| [`03EE`](src/game/scm_vm.cpp#L6204) | `CAN_PLAYER_START_MISSION` | Unverified | Partial |
| [`03EF`](src/game/scm_vm.cpp#L11848) | `MAKE_PLAYER_SAFE_FOR_CUTSCENE` | Unverified | Partial |
| [`03FD`](src/game/scm_vm.cpp#L7079) | `SET_DRUNK_INPUT_DELAY` | Unverified | Partial |
| [`0494`](src/game/scm_vm.cpp#L8609) | `GET_POSITION_OF_ANALOGUE_STICKS` | Unverified | Partial |
| [`04E3`](src/game/scm_vm.cpp#L8165) | `SET_PLAYER_MOOD` | Unverified | Partial |
| [`0501`](src/game/scm_vm.cpp#L5791) | `SET_PLAYER_CAN_DO_DRIVE_BY` | Unverified | Partial |
| [`052C`](src/game/scm_vm.cpp#L7079) | `SET_PLAYER_DRUNKENNESS` | Unverified | Partial |
| [`0563`](src/game/scm_vm.cpp#L7360) | `ENSURE_PLAYER_HAS_DRIVE_BY_WEAPON` | Unverified | Partial |
| [`06DF`](src/game/scm_vm.cpp#L5753) | `DELETE_PLAYER` | Unverified | Partial |
| [`070D`](src/game/scm_vm.cpp#L7613) | `BUILD_PLAYER_MODEL` | Unverified | Partial |
| [`0784`](src/game/scm_vm.cpp#L7609) | `GIVE_PLAYER_CLOTHES` | Unverified | Partial |
| [`0793`](src/game/scm_vm.cpp#L7611) | `STORE_CLOTHES_STATE` | Unverified | Partial |
| [`0794`](src/game/scm_vm.cpp#L7612) | `RESTORE_CLOTHES_STATE` | Unverified | Partial |
| [`0806`](src/game/scm_vm.cpp#L8082) | `GET_TOTAL_NUMBER_OF_PEDS_KILLED_BY_PLAYER` | Unverified | Partial |
| [`0858`](src/game/scm_vm.cpp#L10077) | `SET_HEADING_FOR_ATTACHED_PLAYER` | Unverified | Partial |
| [`0861`](src/game/scm_vm.cpp#L10078) | `IS_ATTACHED_PLAYER_HEADING_ACHIEVED` | Unverified | Partial |
| [`087B`](src/game/scm_vm.cpp#L7608) | `GIVE_PLAYER_CLOTHES_OUTSIDE_SHOP` | Unverified | Partial |
| [`08D0`](src/game/scm_vm.cpp#L6199) | `IS_SKIP_CUTSCENE_BUTTON_PRESSED` | Unverified | Partial |
| [`08F5`](src/game/scm_vm.cpp#L9434) | `MAKE_PLAYER_GANG_DISAPPEAR` | Unverified | Partial |
| [`08F6`](src/game/scm_vm.cpp#L9435) | `MAKE_PLAYER_GANG_REAPPEAR` | Unverified | Partial |
| [`08F7`](src/game/scm_vm.cpp#L7610) | `GET_CLOTHES_ITEM` | Unverified | Partial |
| [`0960`](src/game/scm_vm.cpp#L8642) | `SET_PLAYER_DISPLAY_VITAL_STATS_BUTTON` | Unverified | Partial |
| [`09C7`](src/game/scm_vm.cpp#L5743) | `SET_PLAYER_MODEL` | Unverified | Partial |
| [`09D7`](src/game/scm_vm.cpp#L7032) | `FORCE_INTERIOR_LIGHTING_FOR_PLAYER` | Unverified | Partial |
| [`09D9`](src/game/scm_vm.cpp#L5899) | `USE_DETONATOR` | Unverified | Partial |
| [`09EB`](src/game/scm_vm.cpp#L5742) | `PLAYER_TAKE_OFF_GOGGLES` | Unverified | Partial |
| [`09FF`](src/game/scm_vm.cpp#L5226) | `SET_RESPAWN_POINT_FOR_DURATION_OF_MISSION` | Unverified | Partial |
| [`0A3A`](src/game/scm_vm.cpp#L8088) | `IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER` | Unverified | Partial |
| [`0A4A`](src/game/scm_vm.cpp#L5106) | `GET_PC_MOUSE_MOVEMENT` | Unverified | Partial |

<a id="bereich-4"></a>
### Vehicles and garages (40)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`01EA`](src/game/scm_vm.cpp#L7739) | `GET_MAXIMUM_NUMBER_OF_PASSENGERS` | Unverified | Partial |
| [`0216`](src/game/scm_vm.cpp#L6640) | `SET_TAXI_LIGHTS` | Unverified | Partial |
| [`02CA`](src/game/scm_vm.cpp#L9053) | `IS_CAR_ON_SCREEN` | Unverified | Partial |
| [`0338`](src/game/scm_vm.cpp#L9058) | `SET_CAR_VISIBLE` | Unverified | Partial |
| [`03A2`](src/game/scm_vm.cpp#L7810) | `SET_CAR_STATUS` | Unverified | Partial |
| [`046E`](src/game/scm_vm.cpp#L5820) | `GIVE_REMOTE_CONTROLLED_MODEL_TO_PLAYER` | Unverified | Partial |
| [`048A`](src/game/scm_vm.cpp#L5846) | `SET_ENABLE_RC_DETONATE` | Unverified | Partial |
| [`04D6`](src/game/scm_vm.cpp#L5847) | `SET_ENABLE_RC_DETONATE_ON_CONTACT` | Unverified | Partial |
| [`04DB`](src/game/scm_vm.cpp#L5843) | `REMOVE_RC_BUGGY` | Unverified | Partial |
| [`0506`](src/game/scm_vm.cpp#L6825) | `SET_CAR_MODEL_COMPONENTS` | Unverified | Partial |
| [`0594`](src/game/scm_vm.cpp#L6865) | `SET_VEHICLE_TO_FADE_IN` | Unverified | Partial |
| [`06FD`](src/game/scm_vm.cpp#L8782) | `SET_PLAYBACK_SPEED` | Unverified | Partial |
| [`0705`](src/game/scm_vm.cpp#L8780) | `START_PLAYBACK_RECORDED_CAR_USING_AI` | Unverified | Partial |
| [`0706`](src/game/scm_vm.cpp#L8783) | `SKIP_IN_PLAYBACK_RECORDED_CAR` | Unverified | Partial |
| [`070C`](src/game/scm_vm.cpp#L12199) | `EXPLODE_CAR_IN_CUTSCENE` | Unverified | Partial |
| [`0715`](src/game/scm_vm.cpp#L5832) | `TAKE_REMOTE_CONTROL_OF_CAR` | Unverified | Partial |
| [`0763`](src/game/scm_vm.cpp#L8536) | `SET_CAR_AS_MISSION_CAR` | Unverified | Partial |
| [`079D`](src/game/scm_vm.cpp#L10025) | `PLAYER_ENTERED_DOCK_CRANE` | Unverified | Partial |
| [`079E`](src/game/scm_vm.cpp#L10025) | `PLAYER_ENTERED_BUILDINGSITE_CRANE` | Unverified | Partial |
| [`07F9`](src/game/scm_vm.cpp#L10025) | `PLAYER_ENTERED_QUARRY_CRANE` | Unverified | Partial |
| [`07FA`](src/game/scm_vm.cpp#L10025) | `PLAYER_ENTERED_LAS_VEGAS_CRANE` | Unverified | Partial |
| [`0841`](src/game/scm_vm.cpp#L6458) | `SELECT_WEAPONS_FOR_VEHICLE` | Unverified | Partial |
| [`084E`](src/game/scm_vm.cpp#L6471) | `SET_VEHICLE_CAN_BE_TARGETTED` | Unverified | Partial |
| [`085E`](src/game/scm_vm.cpp#L8781) | `START_PLAYBACK_RECORDED_CAR_LOOPED` | Unverified | Partial |
| [`0878`](src/game/scm_vm.cpp#L6554) | `SET_VEHICLE_DIRT_LEVEL` | Unverified | Partial |
| [`088B`](src/game/scm_vm.cpp#L6646) | `SET_VEHICLE_AIR_RESISTANCE_MULTIPLIER` | Partial | Partial |
| [`08CB`](src/game/scm_vm.cpp#L12200) | `EXPLODE_CAR_IN_CUTSCENE_SHAKE_AND_BITS` | Unverified | Partial |
| [`08F2`](src/game/scm_vm.cpp#L6472) | `VEHICLE_CAN_BE_TARGETTED_BY_HS_MISSILE` | Unverified | Partial |
| [`08F3`](src/game/scm_vm.cpp#L6473) | `SET_FREEBIES_IN_VEHICLE` | Unverified | Partial |
| [`0939`](src/game/scm_vm.cpp#L10164) | `ATTACH_CAR_TO_OBJECT` | Unverified | Partial |
| [`0957`](src/game/scm_vm.cpp#L7157) | `VEHICLE_DOES_PROVIDE_COVER` | Unverified | Partial |
| [`0975`](src/game/scm_vm.cpp#L6572) | `IS_EMERGENCY_SERVICES_VEHICLE` | Unverified | Partial |
| [`099B`](src/game/scm_vm.cpp#L8764) | `CHANGE_PLAYBACK_TO_USE_AI` | Unverified | Partial |
| [`09AB`](src/game/scm_vm.cpp#L10677) | `RANDOM_PASSENGER_SAY` | Unverified | Partial |
| [`09C4`](src/game/scm_vm.cpp#L7158) | `SET_PETROL_TANK_WEAKPOINT` | Unverified | Partial |
| [`09E9`](src/game/scm_vm.cpp#L6647) | `GIVE_NON_PLAYER_CAR_NITRO` | Partial | Partial |
| [`0A11`](src/game/scm_vm.cpp#L6649) | `SET_EXTRA_CAR_COLOURS` | Unverified | Partial |
| [`0A12`](src/game/scm_vm.cpp#L6650) | `GET_EXTRA_CAR_COLOURS` | Unverified | Partial |
| [`0A17`](src/game/scm_vm.cpp#L9060) | `SET_HAS_BEEN_OWNED_FOR_CAR_GENERATOR` | Unverified | Partial |
| [`0A21`](src/game/scm_vm.cpp#L6474) | `IMPROVE_CAR_BY_CHEATING` | Unverified | Partial |

<a id="bereich-5"></a>
### Aircraft, trains, boats and trailers (5)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0541`](src/game/scm_vm.cpp#L5902) | `FIRE_HUNTER_GUN` | Unverified | Partial |
| [`070E`](src/game/scm_vm.cpp#L6898) | `PLANE_ATTACK_PLAYER` | Unverified | Partial |
| [`0724`](src/game/scm_vm.cpp#L6899) | `HELI_ATTACK_PLAYER` | Unverified | Partial |
| [`08A2`](src/game/scm_vm.cpp#L6900) | `PLANE_ATTACK_PLAYER_USING_DOG_FIGHT` | Unverified | Partial |
| [`0A1C`](src/game/scm_vm.cpp#L6475) | `DISABLE_HELI_AUDIO` | Unverified | Partial |

<a id="bereich-6"></a>
### World and paths (57)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`02C0`](src/game/scm_vm.cpp#L6995) | `GET_CLOSEST_CHAR_NODE` | Unverified | Partial |
| [`02C1`](src/game/scm_vm.cpp#L8392) | `GET_CLOSEST_CAR_NODE` | Unverified | Partial |
| [`02DD`](src/game/scm_vm.cpp#L7712) | `GET_RANDOM_CHAR_IN_ZONE` | Unverified | Partial |
| [`0327`](src/game/scm_vm.cpp#L8513) | `GET_RANDOM_CAR_OF_TYPE_IN_AREA` | Unverified | Partial |
| [`0339`](src/game/scm_vm.cpp#L7528) | `IS_AREA_OCCUPIED` | Unverified | Partial |
| [`0356`](src/game/scm_vm.cpp#L5953) | `IS_EXPLOSION_IN_AREA` | Unverified | Partial |
| [`0363`](src/game/scm_vm.cpp#L7569) | `SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE` | Unverified | Partial |
| [`038A`](src/game/scm_vm.cpp#L6817) | `IS_POINT_OBSCURED_BY_A_MISSION_ENTITY` | Unverified | Partial |
| [`03B6`](src/game/scm_vm.cpp#L7567) | `SWAP_NEAREST_BUILDING_MODEL` | Unverified | Partial |
| [`03BA`](src/game/scm_vm.cpp#L7835) | `CLEAR_AREA_OF_CARS` | Unverified | Partial |
| [`03D3`](src/game/scm_vm.cpp#L8393) | `GET_CLOSEST_CAR_NODE_WITH_HEADING` | Unverified | Partial |
| [`042B`](src/game/scm_vm.cpp#L6427) | `CLEAR_AREA_OF_CHARS` | Unverified | Partial |
| [`048C`](src/game/scm_vm.cpp#L11200) | `IS_ANY_PICKUP_AT_COORDS` | Unverified | Partial |
| [`04A5`](src/game/scm_vm.cpp#L11208) | `GET_DEAD_CHAR_PICKUP_COORDS` | Unverified | Partial |
| [`04B9`](src/game/scm_vm.cpp#L8379) | `GET_CLOSEST_STRAIGHT_ROAD` | Unverified | Partial |
| [`04D3`](src/game/scm_vm.cpp#L8394) | `GET_NTH_CLOSEST_CAR_NODE` | Unverified | Partial |
| [`04F9`](src/game/scm_vm.cpp#L7023) | `SET_EXTRA_COLOURS` | Unverified | Partial |
| [`04FA`](src/game/scm_vm.cpp#L7024) | `CLEAR_EXTRA_COLOURS` | Unverified | Partial |
| [`053E`](src/game/scm_vm.cpp#L8514) | `GET_RANDOM_CAR_OF_TYPE_IN_AREA_NO_SAVE` | Unverified | Partial |
| [`0606`](src/game/scm_vm.cpp#L6784) | `LOAD_PATH_NODES_IN_AREA` | Unverified | Partial |
| [`06BC`](src/game/scm_vm.cpp#L5915) | `FIRE_SINGLE_BULLET` | Unverified | Partial |
| [`06BD`](src/game/scm_vm.cpp#L9013) | `IS_LINE_OF_SIGHT_CLEAR` | Unverified | Partial |
| [`06F8`](src/game/scm_vm.cpp#L8395) | `GET_NTH_CLOSEST_CAR_NODE_WITH_HEADING` | Unverified | Partial |
| [`0702`](src/game/scm_vm.cpp#L6785) | `GET_PERCENTAGE_TAGGED_IN_AREA` | Unverified | Partial |
| [`0703`](src/game/scm_vm.cpp#L6786) | `SET_TAG_STATUS_IN_AREA` | Unverified | Partial |
| [`072D`](src/game/scm_vm.cpp#L8690) | `IS_FLAME_IN_ANGLED_AREA_2D` | Unverified | Partial |
| [`072E`](src/game/scm_vm.cpp#L8690) | `IS_FLAME_IN_ANGLED_AREA_3D` | Unverified | Partial |
| [`073E`](src/game/scm_vm.cpp#L8515) | `GET_RANDOM_CAR_IN_SPHERE_NO_SAVE` | Unverified | Partial |
| [`073F`](src/game/scm_vm.cpp#L7713) | `GET_RANDOM_CHAR_IN_SPHERE` | Unverified | Partial |
| [`0754`](src/game/scm_vm.cpp#L8409) | `FLUSH_PATROL_ROUTE` | Unverified | Partial |
| [`0755`](src/game/scm_vm.cpp#L8414) | `EXTEND_PATROL_ROUTE` | Unverified | Partial |
| [`07A6`](src/game/scm_vm.cpp#L6761) | `GET_NEAREST_TAG_POSITION` | Unverified | Partial |
| [`07DF`](src/game/scm_vm.cpp#L7518) | `REMOVE_OIL_PUDDLES_IN_AREA` | Unverified | Partial |
| [`0810`](src/game/scm_vm.cpp#L8557) | `GET_PARKING_NODE_IN_AREA` | Unverified | Partial |
| [`0814`](src/game/scm_vm.cpp#L11734) | `ADD_STUNT_JUMP` | Unverified | Partial |
| [`0830`](src/game/scm_vm.cpp#L6491) | `SET_POOL_TABLE_COORDS` | Unverified | Partial |
| [`0855`](src/game/scm_vm.cpp#L9599) | `GET_SOUND_LEVEL_AT_COORDS` | Unverified | Partial |
| [`0866`](src/game/scm_vm.cpp#L9916) | `GET_CLOSEST_STEALABLE_OBJECT` | Unverified | Partial |
| [`0876`](src/game/scm_vm.cpp#L5965) | `CREATE_BIRDS` | Unverified | Partial |
| [`088D`](src/game/scm_vm.cpp#L7568) | `SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE` | Unverified | Partial |
| [`089E`](src/game/scm_vm.cpp#L7666) | `GET_RANDOM_CHAR_IN_SPHERE_ONLY_DRUGS_BUYERS` | Unverified | Partial |
| [`08B3`](src/game/scm_vm.cpp#L11813) | `SET_ZONE_FOR_GANG_WARS_TRAINING` | Unverified | Partial |
| [`08CA`](src/game/scm_vm.cpp#L7473) | `INIT_ZONE_POPULATION_SETTINGS` | Partial | Partial |
| [`08E5`](src/game/scm_vm.cpp#L7704) | `GET_RANDOM_CHAR_IN_SPHERE_NO_BRAIN` | Unverified | Partial |
| [`08FD`](src/game/scm_vm.cpp#L7041) | `SET_HEATHAZE_EFFECT` | Unverified | Partial |
| [`091C`](src/game/scm_vm.cpp#L11585) | `GET_USER_OF_CLOSEST_MAP_ATTRACTOR` | Unverified | Partial |
| [`092E`](src/game/scm_vm.cpp#L8134) | `GET_WATER_HEIGHT_AT_COORDS` | Unverified | Partial |
| [`0971`](src/game/scm_vm.cpp#L7030) | `SYNC_WATER` | Unverified | Partial |
| [`0980`](src/game/scm_vm.cpp#L6101) | `EXTINGUISH_FIRE_AT_POINT` | Unverified | Partial |
| [`0985`](src/game/scm_vm.cpp#L7551) | `SET_CHAR_USES_COLLISION_CLOSEST_OBJECT_OF_TYPE` | Unverified | Partial |
| [`0986`](src/game/scm_vm.cpp#L6091) | `CLEAR_ALL_SCRIPT_FIRE_FLAGS` | Unverified | Partial |
| [`09C0`](src/game/scm_vm.cpp#L8516) | `GET_RANDOM_CAR_OF_TYPE_IN_ANGLED_AREA_NO_SAVE` | Unverified | Partial |
| [`09C3`](src/game/scm_vm.cpp#L7309) | `IS_COP_VEHICLE_IN_AREA_3D_NO_SAVE` | Unverified | Partial |
| [`09DA`](src/game/scm_vm.cpp#L11201) | `IS_MONEY_PICKUP_AT_COORDS` | Unverified | Partial |
| [`0A24`](src/game/scm_vm.cpp#L6512) | `SET_DISABLE_MILITARY_ZONES` | Unverified | Partial |
| [`0A3E`](src/game/scm_vm.cpp#L7667) | `GET_RANDOM_CHAR_IN_AREA_OFFSET_NO_SAVE` | Unverified | Partial |
| [`0A45`](src/game/scm_vm.cpp#L6953) | `SET_RAILTRACK_RESISTANCE_MULT` | Unverified | Partial |

<a id="bereich-7"></a>
### Objects and pickups (44)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`02CC`](src/game/scm_vm.cpp#L9039) | `IS_OBJECT_ON_SCREEN` | Unverified | Partial |
| [`02E1`](src/game/scm_vm.cpp#L11160) | `CREATE_MONEY_PICKUP` | Partial | Partial |
| [`034D`](src/game/scm_vm.cpp#L9984) | `ROTATE_OBJECT` | Unverified | Partial |
| [`034E`](src/game/scm_vm.cpp#L9985) | `SLIDE_OBJECT` | Unverified | Partial |
| [`035D`](src/game/scm_vm.cpp#L8148) | `MAKE_OBJECT_TARGETTABLE` | Unverified | Partial |
| [`0366`](src/game/scm_vm.cpp#L10393) | `HAS_OBJECT_BEEN_DAMAGED` | Unverified | Partial |
| [`0418`](src/game/scm_vm.cpp#L10348) | `SET_OBJECT_DRAW_LAST` | Unverified | Partial |
| [`0453`](src/game/scm_vm.cpp#L10314) | `SET_OBJECT_ROTATION` | Unverified | Partial |
| [`04A6`](src/game/scm_vm.cpp#L11161) | `CREATE_PROTECTION_PICKUP` | Unverified | Partial |
| [`04D9`](src/game/scm_vm.cpp#L10356) | `SET_OBJECT_RECORDS_COLLISIONS` | Unverified | Partial |
| [`04E7`](src/game/scm_vm.cpp#L9955) | `IS_OBJECT_IN_WATER` | Unverified | Partial |
| [`050E`](src/game/scm_vm.cpp#L9796) | `SORT_OUT_OBJECT_COLLISION_WITH_CAR` | Unverified | Partial |
| [`0517`](src/game/scm_vm.cpp#L11155) | `CREATE_LOCKED_PROPERTY_PICKUP` | Unverified | Partial |
| [`0518`](src/game/scm_vm.cpp#L11156) | `CREATE_FORSALE_PROPERTY_PICKUP` | Unverified | Partial |
| [`05A3`](src/game/scm_vm.cpp#L9956) | `IS_OBJECT_STATIC` | Unverified | Partial |
| [`05A7`](src/game/scm_vm.cpp#L10316) | `ADD_VELOCITY_RELATIVE_TO_OBJECT_VELOCITY` | Unverified | Partial |
| [`0654`](src/game/scm_vm.cpp#L10349) | `SET_OBJECT_RENDER_SCORCHED` | Unverified | Partial |
| [`0681`](src/game/scm_vm.cpp#L10255) | `ATTACH_OBJECT_TO_CAR` | Unverified | Partial |
| [`0682`](src/game/scm_vm.cpp#L10269) | `DETACH_OBJECT` | Unverified | Partial |
| [`069A`](src/game/scm_vm.cpp#L10256) | `ATTACH_OBJECT_TO_OBJECT` | Unverified | Partial |
| [`069B`](src/game/scm_vm.cpp#L10257) | `ATTACH_OBJECT_TO_CHAR` | Unverified | Partial |
| [`075A`](src/game/scm_vm.cpp#L9857) | `PLAY_OBJECT_ANIM` | Unverified | Partial |
| [`080A`](src/game/scm_vm.cpp#L11111) | `GET_LEVEL_DESIGN_COORDS_FOR_OBJECT` | Unverified | Partial |
| [`0815`](src/game/scm_vm.cpp#L11134) | `SET_OBJECT_COORDINATES_AND_VELOCITY` | Unverified | Partial |
| [`0827`](src/game/scm_vm.cpp#L7594) | `CONNECT_LODS` | Unverified | Partial |
| [`0833`](src/game/scm_vm.cpp#L9041) | `HAS_OBJECT_BEEN_PHOTOGRAPHED` | Unverified | Partial |
| [`0836`](src/game/scm_vm.cpp#L9858) | `SET_OBJECT_ANIM_SPEED` | Unverified | Partial |
| [`0875`](src/game/scm_vm.cpp#L10347) | `SET_OBJECT_ONLY_DAMAGED_BY_PLAYER` | Unverified | Partial |
| [`08D2`](src/game/scm_vm.cpp#L9834) | `SET_OBJECT_SCALE` | Unverified | Partial |
| [`08FF`](src/game/scm_vm.cpp#L10338) | `HAS_OBJECT_BEEN_DAMAGED_BY_WEAPON` | Unverified | Partial |
| [`0905`](src/game/scm_vm.cpp#L10352) | `LOCK_DOOR` | Unverified | Partial |
| [`0906`](src/game/scm_vm.cpp#L9835) | `SET_OBJECT_MASS` | Unverified | Partial |
| [`0907`](src/game/scm_vm.cpp#L9850) | `GET_OBJECT_MASS` | Unverified | Partial |
| [`0908`](src/game/scm_vm.cpp#L9836) | `SET_OBJECT_TURN_MASS` | Unverified | Partial |
| [`0909`](src/game/scm_vm.cpp#L9851) | `GET_OBJECT_TURN_MASS` | Unverified | Partial |
| [`0958`](src/game/scm_vm.cpp#L11157) | `CREATE_SNAPSHOT_PICKUP` | Unverified | Partial |
| [`0959`](src/game/scm_vm.cpp#L11158) | `CREATE_HORSESHOE_PICKUP` | Unverified | Partial |
| [`095A`](src/game/scm_vm.cpp#L11159) | `CREATE_OYSTER_PICKUP` | Unverified | Partial |
| [`0977`](src/game/scm_vm.cpp#L11624) | `IS_OBJECT_WITHIN_BRAIN_ACTIVATION_RANGE` | Unverified | Partial |
| [`0984`](src/game/scm_vm.cpp#L9957) | `GET_OBJECT_MODEL` | Unverified | Partial |
| [`09A2`](src/game/scm_vm.cpp#L9922) | `REMOVE_OBJECT_ELEGANTLY` | Unverified | Partial |
| [`09CA`](src/game/scm_vm.cpp#L10358) | `SET_OBJECT_PROOFS` | Unverified | Partial |
| [`09FC`](src/game/scm_vm.cpp#L11101) | `IS_OBJECT_INTERSECTING_WORLD` | Unverified | Partial |
| [`0A0A`](src/game/scm_vm.cpp#L11605) | `ENABLE_DISABLED_ATTRACTORS_ON_OBJECT` | Unverified | Partial |

<a id="bereich-8"></a>
### Camera and cutscenes (33)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0003`](src/game/scm_vm.cpp#L5038) | `SHAKE_CAM` | Unverified | Partial |
| [`00C2`](src/game/scm_vm.cpp#L9012) | `IS_POINT_ON_SCREEN` | Unverified | Partial |
| [`00C3`](src/game/scm_vm.cpp#L5086) | `DEBUG_ON` | Unverified | Partial |
| [`00C4`](src/game/scm_vm.cpp#L5087) | `DEBUG_OFF` | Unverified | Partial |
| [`0158`](src/game/scm_vm.cpp#L12014) | `POINT_CAMERA_AT_CAR` | Unverified | Partial |
| [`0159`](src/game/scm_vm.cpp#L12015) | `POINT_CAMERA_AT_CHAR` | Unverified | Partial |
| [`015A`](src/game/scm_vm.cpp#L12180) | `RESTORE_CAMERA` | Unverified | Partial |
| [`0244`](src/game/scm_vm.cpp#L12280) | `SET_CUTSCENE_OFFSET` | Unverified | Partial |
| [`032A`](src/game/scm_vm.cpp#L7038) | `SET_CAMERA_ZOOM` | Unverified | Partial |
| [`041D`](src/game/scm_vm.cpp#L7111) | `SET_NEAR_CLIP` | Unverified | Partial |
| [`0454`](src/game/scm_vm.cpp#L12149) | `GET_DEBUG_CAMERA_COORDINATES` | Unverified | Partial |
| [`0460`](src/game/scm_vm.cpp#L12171) | `SET_INTERPOLATION_PARAMETERS` | Unverified | Partial |
| [`0463`](src/game/scm_vm.cpp#L12150) | `GET_DEBUG_CAMERA_POINT_AT` | Unverified | Partial |
| [`05A0`](src/game/scm_vm.cpp#L12144) | `IS_DEBUG_CAMERA_ON` | Unverified | Partial |
| [`0679`](src/game/scm_vm.cpp#L12033) | `ATTACH_CAMERA_TO_VEHICLE` | Unverified | Partial |
| [`067A`](src/game/scm_vm.cpp#L12034) | `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_VEHICLE` | Unverified | Partial |
| [`067B`](src/game/scm_vm.cpp#L12035) | `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_CHAR` | Unverified | Partial |
| [`067C`](src/game/scm_vm.cpp#L12036) | `ATTACH_CAMERA_TO_CHAR` | Unverified | Partial |
| [`067D`](src/game/scm_vm.cpp#L12037) | `ATTACH_CAMERA_TO_CHAR_LOOK_AT_VEHICLE` | Unverified | Partial |
| [`067E`](src/game/scm_vm.cpp#L12038) | `ATTACH_CAMERA_TO_CHAR_LOOK_AT_CHAR` | Unverified | Partial |
| [`06E0`](src/game/scm_vm.cpp#L5704) | `SET_TWO_PLAYER_CAMERA_MODE` | Unverified | Partial |
| [`0822`](src/game/scm_vm.cpp#L12234) | `SET_FIRST_PERSON_IN_CAR_CAMERA_MODE` | Unverified | Partial |
| [`0834`](src/game/scm_vm.cpp#L7094) | `DO_CAMERA_BUMP` | Unverified | Partial |
| [`08D1`](src/game/scm_vm.cpp#L12212) | `GET_CUTSCENE_OFFSET` | Unverified | Partial |
| [`08F0`](src/game/scm_vm.cpp#L12218) | `APPEND_TO_NEXT_CUTSCENE` | Unverified | Partial |
| [`0924`](src/game/scm_vm.cpp#L7112) | `SET_DARKNESS_EFFECT` | Unverified | Partial |
| [`093D`](src/game/scm_vm.cpp#L12238) | `SET_CINEMA_CAMERA` | Unverified | Partial |
| [`0944`](src/game/scm_vm.cpp#L12016) | `SET_CAMERA_IN_FRONT_OF_CHAR` | Unverified | Partial |
| [`09AD`](src/game/scm_vm.cpp#L7114) | `SET_PLAYER_IN_CAR_CAMERA_MODE` | Unverified | Partial |
| [`09EF`](src/game/scm_vm.cpp#L7070) | `SET_VEHICLE_CAMERA_TWEAK` | Unverified | Partial |
| [`0A1E`](src/game/scm_vm.cpp#L9042) | `TAKE_PHOTO` | Unverified | Partial |
| [`0A25`](src/game/scm_vm.cpp#L12057) | `SET_CAMERA_POSITION_UNFIXED` | Unverified | Partial |
| [`0A2F`](src/game/scm_vm.cpp#L7113) | `SET_PHOTO_CAMERA_EFFECT` | Unverified | Partial |

<a id="bereich-9"></a>
### Lighting and effects (38)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`016F`](src/game/scm_vm.cpp#L6040) | `DRAW_SHADOW` | Unverified | Partial |
| [`020C`](src/game/scm_vm.cpp#L5931) | `ADD_EXPLOSION` | Unverified | Partial |
| [`024F`](src/game/scm_vm.cpp#L6042) | `DRAW_CORONA` | Unverified | Partial |
| [`02CF`](src/game/scm_vm.cpp#L6067) | `START_SCRIPT_FIRE` | Unverified | Partial |
| [`0325`](src/game/scm_vm.cpp#L5858) | `START_CAR_FIRE` | Unverified | Partial |
| [`0326`](src/game/scm_vm.cpp#L5859) | `START_CHAR_FIRE` | Unverified | Partial |
| [`03A1`](src/game/scm_vm.cpp#L5893) | `DRAW_SPHERE` | Unverified | Partial |
| [`04D5`](src/game/scm_vm.cpp#L6043) | `DRAW_WEAPONSHOP_CORONA` | Unverified | Partial |
| [`0565`](src/game/scm_vm.cpp#L5932) | `ADD_EXPLOSION_NO_SOUND` | Unverified | Partial |
| [`058A`](src/game/scm_vm.cpp#L5914) | `ADD_BIG_GUN_FLASH` | Unverified | Partial |
| [`064B`](src/game/scm_vm.cpp#L6145) | `CREATE_FX_SYSTEM` | Unverified | Partial |
| [`064C`](src/game/scm_vm.cpp#L6155) | `PLAY_FX_SYSTEM` | Unverified | Partial |
| [`064E`](src/game/scm_vm.cpp#L6156) | `STOP_FX_SYSTEM` | Unverified | Partial |
| [`064F`](src/game/scm_vm.cpp#L6157) | `PLAY_AND_KILL_FX_SYSTEM` | Unverified | Partial |
| [`0650`](src/game/scm_vm.cpp#L6158) | `KILL_FX_SYSTEM` | Unverified | Partial |
| [`0669`](src/game/scm_vm.cpp#L6107) | `CREATE_FX_SYSTEM_ON_CHAR` | Unverified | Partial |
| [`066A`](src/game/scm_vm.cpp#L6107) | `CREATE_FX_SYSTEM_ON_CHAR_WITH_DIRECTION` | Unverified | Partial |
| [`066B`](src/game/scm_vm.cpp#L6108) | `CREATE_FX_SYSTEM_ON_CAR` | Unverified | Partial |
| [`066C`](src/game/scm_vm.cpp#L6108) | `CREATE_FX_SYSTEM_ON_CAR_WITH_DIRECTION` | Unverified | Partial |
| [`066D`](src/game/scm_vm.cpp#L6109) | `CREATE_FX_SYSTEM_ON_OBJECT` | Unverified | Partial |
| [`066E`](src/game/scm_vm.cpp#L6109) | `CREATE_FX_SYSTEM_ON_OBJECT_WITH_DIRECTION` | Unverified | Partial |
| [`06B1`](src/game/scm_vm.cpp#L10204) | `CREATE_SEARCHLIGHT` | Unverified | Partial |
| [`06B4`](src/game/scm_vm.cpp#L10219) | `MOVE_SEARCHLIGHT_BETWEEN_COORDS` | Unverified | Partial |
| [`06B5`](src/game/scm_vm.cpp#L10220) | `POINT_SEARCHLIGHT_AT_COORD` | Unverified | Partial |
| [`06B6`](src/game/scm_vm.cpp#L10221) | `POINT_SEARCHLIGHT_AT_CHAR` | Unverified | Partial |
| [`06B7`](src/game/scm_vm.cpp#L10223) | `IS_CHAR_IN_SEARCHLIGHT` | Unverified | Partial |
| [`06BF`](src/game/scm_vm.cpp#L10222) | `POINT_SEARCHLIGHT_AT_VEHICLE` | Unverified | Partial |
| [`06C0`](src/game/scm_vm.cpp#L10115) | `IS_VEHICLE_IN_SEARCHLIGHT` | Unverified | Partial |
| [`06C1`](src/game/scm_vm.cpp#L10205) | `CREATE_SEARCHLIGHT_ON_VEHICLE` | Unverified | Partial |
| [`06CA`](src/game/scm_vm.cpp#L10139) | `ATTACH_SEARCHLIGHT_TO_SEARCHLIGHT_OBJECT` | Unverified | Partial |
| [`0883`](src/game/scm_vm.cpp#L6131) | `ATTACH_FX_SYSTEM_TO_CHAR_BONE` | Unverified | Partial |
| [`08EB`](src/game/scm_vm.cpp#L5966) | `ADD_SPARKS` | Unverified | Partial |
| [`0941`](src/game/scm_vm.cpp#L10140) | `SET_SEARCHLIGHT_CLIP_IF_COLLIDING` | Unverified | Partial |
| [`0948`](src/game/scm_vm.cpp#L5933) | `ADD_EXPLOSION_VARIABLE_SHAKE` | Unverified | Partial |
| [`095C`](src/game/scm_vm.cpp#L6021) | `ADD_SMOKE_PARTICLE` | Unverified | Partial |
| [`09B8`](src/game/scm_vm.cpp#L5991) | `ADD_BLOOD` | Unverified | Partial |
| [`09E5`](src/game/scm_vm.cpp#L6041) | `DRAW_LIGHT_WITH_RANGE` | Unverified | Partial |
| [`0A02`](src/game/scm_vm.cpp#L10141) | `SWITCH_ON_GROUND_SEARCHLIGHT` | Unverified | Partial |

<a id="bereich-10"></a>
### HUD, radar and text (53)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0161`](src/game/scm_vm.cpp#L12342) | `ADD_BLIP_FOR_CAR_OLD` | Unverified | Partial |
| [`0167`](src/game/scm_vm.cpp#L12343) | `ADD_BLIP_FOR_COORD_OLD` | Unverified | Partial |
| [`01E4`](src/game/scm_vm.cpp#L11061) | `PRINT_WITH_NUMBER` | Unverified | Partial |
| [`0217`](src/game/scm_vm.cpp#L11051) | `PRINT_BIG_Q` | Unverified | Partial |
| [`02A7`](src/game/scm_vm.cpp#L12366) | `ADD_SPRITE_BLIP_FOR_CONTACT_POINT` | Unverified | Partial |
| [`02FD`](src/game/scm_vm.cpp#L11063) | `PRINT_WITH_2_NUMBERS_NOW` | Unverified | Partial |
| [`02FF`](src/game/scm_vm.cpp#L11052) | `PRINT_WITH_3_NUMBERS` | Unverified | Partial |
| [`0302`](src/game/scm_vm.cpp#L11053) | `PRINT_WITH_4_NUMBERS` | Unverified | Partial |
| [`0303`](src/game/scm_vm.cpp#L11054) | `PRINT_WITH_4_NUMBERS_NOW` | Unverified | Partial |
| [`0308`](src/game/scm_vm.cpp#L11055) | `PRINT_WITH_6_NUMBERS` | Unverified | Partial |
| [`0341`](src/game/scm_vm.cpp#L10886) | `SET_TEXT_JUSTIFY` | Unverified | Partial |
| [`0343`](src/game/scm_vm.cpp#L10886) | `SET_TEXT_WRAPX` | Unverified | Partial |
| [`0344`](src/game/scm_vm.cpp#L10887) | `SET_TEXT_CENTRE_SIZE` | Unverified | Partial |
| [`0345`](src/game/scm_vm.cpp#L10887) | `SET_TEXT_BACKGROUND` | Unverified | Partial |
| [`0348`](src/game/scm_vm.cpp#L10887) | `SET_TEXT_PROPORTIONAL` | Unverified | Partial |
| [`0349`](src/game/scm_vm.cpp#L10887) | `SET_TEXT_FONT` | Unverified | Partial |
| [`036D`](src/game/scm_vm.cpp#L11064) | `PRINT_WITH_2_NUMBERS_BIG` | Unverified | Partial |
| [`0384`](src/game/scm_vm.cpp#L11056) | `PRINT_STRING_IN_STRING_NOW` | Unverified | Partial |
| [`038E`](src/game/scm_vm.cpp#L9298) | `DRAW_RECT` | Unverified | Partial |
| [`03E0`](src/game/scm_vm.cpp#L10887) | `SET_TEXT_DRAW_BEFORE_FADE` | Unverified | Partial |
| [`03E3`](src/game/scm_vm.cpp#L9266) | `SET_SPRITES_DRAW_BEFORE_FADE` | Unverified | Partial |
| [`03E7`](src/game/scm_vm.cpp#L9270) | `FLASH_HUD_OBJECT` | Unverified | Partial |
| [`03F0`](src/game/scm_vm.cpp#L10876) | `USE_TEXT_COMMANDS` | Unverified | Partial |
| [`0434`](src/game/scm_vm.cpp#L7014) | `START_CREDITS` | Unverified | Partial |
| [`045A`](src/game/scm_vm.cpp#L10914) | `DISPLAY_TEXT_WITH_NUMBER` | Unverified | Partial |
| [`045B`](src/game/scm_vm.cpp#L10914) | `DISPLAY_TEXT_WITH_2_NUMBERS` | Unverified | Partial |
| [`0513`](src/game/scm_vm.cpp#L11036) | `PRINT_HELP_FOREVER_WITH_NUMBER` | Unverified | Partial |
| [`059C`](src/game/scm_vm.cpp#L10945) | `SET_ONSCREEN_COUNTER_FLASH_WHEN_FIRST_DISPLAYED` | Unverified | Partial |
| [`060D`](src/game/scm_vm.cpp#L10888) | `SET_TEXT_DROPSHADOW` | Unverified | Partial |
| [`06D5`](src/game/scm_vm.cpp#L11240) | `CREATE_CHECKPOINT` | Unverified | Partial |
| [`074B`](src/game/scm_vm.cpp#L9296) | `DRAW_SPRITE_WITH_ROTATION` | Unverified | Partial |
| [`075B`](src/game/scm_vm.cpp#L12321) | `SET_RADAR_ZOOM` | Unverified | Partial |
| [`076F`](src/game/scm_vm.cpp#L11031) | `IS_MESSAGE_BEING_DISPLAYED` | Unverified | Partial |
| [`07BF`](src/game/scm_vm.cpp#L12400) | `SET_BLIP_ALWAYS_DISPLAY_ON_ZOOMED_RADAR` | Unverified | Partial |
| [`07FC`](src/game/scm_vm.cpp#L10914) | `DISPLAY_TEXT_WITH_FLOAT` | Unverified | Partial |
| [`081C`](src/game/scm_vm.cpp#L10888) | `SET_TEXT_EDGE` | Unverified | Partial |
| [`0888`](src/game/scm_vm.cpp#L7793) | `ADD_BLIP_FOR_DEAD_CHAR` | Unverified | Partial |
| [`0890`](src/game/scm_vm.cpp#L10946) | `SET_TIMER_BEEP_COUNTDOWN_TIME` | Unverified | Partial |
| [`08FB`](src/game/scm_vm.cpp#L12420) | `SET_COORD_BLIP_APPEARANCE` | Unverified | Partial |
| [`0904`](src/game/scm_vm.cpp#L12313) | `GET_HUD_COLOUR` | Unverified | Partial |
| [`0912`](src/game/scm_vm.cpp#L10835) | `SET_MESSAGE_FORMATTING` | Unverified | Partial |
| [`0937`](src/game/scm_vm.cpp#L10864) | `DRAW_WINDOW` | Unverified | Partial |
| [`0989`](src/game/scm_vm.cpp#L10836) | `SET_HELP_MESSAGE_BOX_SIZE` | Unverified | Partial |
| [`0996`](src/game/scm_vm.cpp#L11253) | `SET_CHECKPOINT_HEADING` | Unverified | Partial |
| [`09A3`](src/game/scm_vm.cpp#L9272) | `DRAW_CROSSHAIR` | Unverified | Partial |
| [`09C1`](src/game/scm_vm.cpp#L11046) | `ADD_NEXT_MESSAGE_TO_PREVIOUS_BRIEFS` | Unverified | Partial |
| [`09EE`](src/game/scm_vm.cpp#L10978) | `FORCE_BIG_MESSAGE_AND_COUNTER` | Unverified | Partial |
| [`09FD`](src/game/scm_vm.cpp#L10857) | `GET_STRING_WIDTH` | Unverified | Partial |
| [`0A08`](src/game/scm_vm.cpp#L10847) | `GET_STRING_WIDTH_WITH_NUMBER` | Unverified | Partial |
| [`0A2C`](src/game/scm_vm.cpp#L9273) | `DRAW_SUBTITLES_BEFORE_FADE` | Unverified | Partial |
| [`0A2D`](src/game/scm_vm.cpp#L10837) | `DRAW_ODDJOB_TITLE_BEFORE_FADE` | Unverified | Partial |
| [`0A40`](src/game/scm_vm.cpp#L9283) | `CREATE_USER_3D_MARKER` | Unverified | Partial |
| [`0A41`](src/game/scm_vm.cpp#L9291) | `REMOVE_USER_3D_MARKER` | Unverified | Partial |

<a id="bereich-11"></a>
### Audio and conversations (16)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`018C`](src/game/scm_vm.cpp#L10732) | `ADD_ONE_OFF_SOUND` | Unverified | Partial |
| [`041E`](src/game/scm_vm.cpp#L9604) | `SET_RADIO_CHANNEL` | Unverified | Partial |
| [`051E`](src/game/scm_vm.cpp#L9582) | `GET_RADIO_CHANNEL` | Unverified | Partial |
| [`07B1`](src/game/scm_vm.cpp#L12225) | `GET_BEAT_PROXIMITY` | Unverified | Partial |
| [`089B`](src/game/scm_vm.cpp#L10656) | `IS_PLAYER_IN_POSITION_FOR_CONVERSATION` | Unverified | Partial |
| [`0952`](src/game/scm_vm.cpp#L12242) | `PRELOAD_BEAT_TRACK` | Unverified | Partial |
| [`0953`](src/game/scm_vm.cpp#L12246) | `GET_BEAT_TRACK_STATUS` | Unverified | Partial |
| [`0954`](src/game/scm_vm.cpp#L12249) | `PLAY_BEAT_TRACK` | Unverified | Partial |
| [`097B`](src/game/scm_vm.cpp#L10734) | `REPORT_MISSION_AUDIO_EVENT_AT_OBJECT` | Unverified | Partial |
| [`09A4`](src/game/scm_vm.cpp#L10625) | `SET_UP_CONVERSATION_NODE_WITH_SPEECH` | Unverified | Partial |
| [`09AA`](src/game/scm_vm.cpp#L10626) | `SET_UP_CONVERSATION_END_NODE_WITH_SPEECH` | Unverified | Partial |
| [`09F1`](src/game/scm_vm.cpp#L10735) | `REPORT_MISSION_AUDIO_EVENT_AT_CHAR` | Unverified | Partial |
| [`09F7`](src/game/scm_vm.cpp#L10736) | `REPORT_MISSION_AUDIO_EVENT_AT_CAR` | Unverified | Partial |
| [`0A18`](src/game/scm_vm.cpp#L10627) | `SET_UP_CONVERSATION_NODE_WITH_SCRIPTED_SPEECH` | Unverified | Partial |
| [`0A26`](src/game/scm_vm.cpp#L9585) | `SET_RADIO_TO_PLAYERS_FAVOURITE_STATION` | Unverified | Partial |
| [`0A3C`](src/game/scm_vm.cpp#L10628) | `SET_UP_CONVERSATION_END_NODE_WITH_SCRIPTED_SPEECH` | Unverified | Partial |

<a id="bereich-12"></a>
### Streaming and scripts (10)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0390`](src/game/scm_vm.cpp#L9252) | `LOAD_TEXTURE_DICTIONARY` | Unverified | Partial |
| [`0776`](src/game/scm_vm.cpp#L6179) | `REQUEST_IPL` | Unverified | Partial |
| [`0777`](src/game/scm_vm.cpp#L6180) | `REMOVE_IPL` | Unverified | Partial |
| [`0778`](src/game/scm_vm.cpp#L6181) | `REMOVE_IPL_DISCREETLY` | Unverified | Partial |
| [`07D3`](src/game/scm_vm.cpp#L11718) | `REGISTER_SCRIPT_BRAIN_FOR_CODE_USE` | Unverified | Partial |
| [`07E4`](src/game/scm_vm.cpp#L6805) | `GET_MODEL_DIMENSIONS` | Unverified | Partial |
| [`0884`](src/game/scm_vm.cpp#L11719) | `REGISTER_ATTRACTOR_SCRIPT_BRAIN_FOR_CODE_USE` | Unverified | Partial |
| [`08E8`](src/game/scm_vm.cpp#L7600) | `ATTACH_ANIMS_TO_MODEL` | Unverified | Partial |
| [`0928`](src/game/scm_vm.cpp#L11726) | `ALLOCATE_STREAMED_SCRIPT_TO_RANDOM_PED` | Unverified | Partial |
| [`0929`](src/game/scm_vm.cpp#L11727) | `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT` | Unverified | Partial |

<a id="bereich-13"></a>
### Gameplay and statistics (60)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`015D`](src/game/scm_vm.cpp#L7037) | `SET_TIME_SCALE` | Unverified | Partial |
| [`01F9`](src/game/scm_vm.cpp#L8045) | `START_KILL_FRENZY` | Unverified | Partial |
| [`02ED`](src/game/scm_vm.cpp#L11851) | `SET_COLLECTABLE1_TOTAL` | Unverified | Partial |
| [`030C`](src/game/scm_vm.cpp#L12293) | `PLAYER_MADE_PROGRESS` | Unverified | Partial |
| [`030D`](src/game/scm_vm.cpp#L12294) | `SET_PROGRESS_TOTAL` | Unverified | Partial |
| [`0318`](src/game/scm_vm.cpp#L12308) | `REGISTER_MISSION_PASSED` | Unverified | Partial |
| [`03BF`](src/game/scm_vm.cpp#L7298) | `SET_EVERYONE_IGNORE_PLAYER` | Unverified | Partial |
| [`03C7`](src/game/scm_vm.cpp#L7132) | `SET_WANTED_MULTIPLIER` | Unverified | Partial |
| [`0424`](src/game/scm_vm.cpp#L5597) | `ARE_MEASUREMENTS_IN_METRES` | Unverified | Partial |
| [`042C`](src/game/scm_vm.cpp#L11850) | `SET_TOTAL_NUMBER_OF_MISSIONS` | Unverified | Partial |
| [`0445`](src/game/scm_vm.cpp#L5090) | `ARE_ANY_CAR_CHEATS_ACTIVATED` | Unverified | Partial |
| [`045C`](src/game/scm_vm.cpp#L5154) | `FAIL_CURRENT_MISSION` | Unverified | Partial |
| [`0572`](src/game/scm_vm.cpp#L6635) | `SET_ALL_TAXIS_HAVE_NITRO` | Unverified | Partial |
| [`058C`](src/game/scm_vm.cpp#L12295) | `GET_PROGRESS_PERCENTAGE` | Unverified | Partial |
| [`0595`](src/game/scm_vm.cpp#L11300) | `REGISTER_ODDJOB_MISSION_PASSED` | Unverified | Partial |
| [`06C8`](src/game/scm_vm.cpp#L7499) | `SET_LA_RIOTS` | Unverified | Partial |
| [`06D7`](src/game/scm_vm.cpp#L7126) | `SWITCH_RANDOM_TRAINS` | Unverified | Partial |
| [`06F1`](src/game/scm_vm.cpp#L5705) | `LIMIT_TWO_PLAYER_DISTANCE` | Unverified | Partial |
| [`06F2`](src/game/scm_vm.cpp#L5724) | `RELEASE_TWO_PLAYER_DISTANCE` | Unverified | Partial |
| [`06F3`](src/game/scm_vm.cpp#L5706) | `SET_PLAYER_PLAYER_TARGETTING` | Unverified | Partial |
| [`06FA`](src/game/scm_vm.cpp#L5707) | `SET_PLAYERS_CAN_BE_IN_SEPARATE_CARS` | Unverified | Partial |
| [`0746`](src/game/scm_vm.cpp#L9546) | `SET_RELATIONSHIP` | Partial | Partial |
| [`0747`](src/game/scm_vm.cpp#L9547) | `CLEAR_RELATIONSHIP` | Partial | Partial |
| [`07A8`](src/game/scm_vm.cpp#L6506) | `SET_AREA51_SAM_SITE` | Unverified | Partial |
| [`07E8`](src/game/scm_vm.cpp#L9548) | `IS_RELATIONSHIP_SET` | Unverified | Partial |
| [`0828`](src/game/scm_vm.cpp#L6094) | `SET_MAX_FIRE_GENERATIONS` | Unverified | Partial |
| [`084D`](src/game/scm_vm.cpp#L6517) | `ACTIVATE_INTERIOR_PEDS` | Unverified | Partial |
| [`0867`](src/game/scm_vm.cpp#L7408) | `IS_PROCEDURAL_INTERIOR_ACTIVE` | Unverified | Partial |
| [`08A8`](src/game/scm_vm.cpp#L9271) | `SET_ALWAYS_DRAW_3D_MARKERS` | Unverified | Partial |
| [`08AC`](src/game/scm_vm.cpp#L11830) | `SET_GANG_WARS_TRAINING_MISSION` | Unverified | Partial |
| [`08B1`](src/game/scm_vm.cpp#L7040) | `SET_NIGHT_VISION` | Unverified | Partial |
| [`08B2`](src/game/scm_vm.cpp#L7040) | `SET_INFRARED_VISION` | Unverified | Partial |
| [`08DD`](src/game/scm_vm.cpp#L5257) | `SWITCH_DEATH_PENALTIES` | Unverified | Partial |
| [`08DE`](src/game/scm_vm.cpp#L5258) | `SWITCH_ARREST_PENALTIES` | Unverified | Partial |
| [`08E1`](src/game/scm_vm.cpp#L6775) | `FIND_NUMBER_TAGS_TAGGED` | Unverified | Partial |
| [`08EA`](src/game/scm_vm.cpp#L11831) | `SET_CREATE_RANDOM_GANG_MEMBERS` | Partial | Partial |
| [`08F8`](src/game/scm_vm.cpp#L10977) | `SHOW_UPDATE_STATS` | Unverified | Partial |
| [`090D`](src/game/scm_vm.cpp#L11825) | `CLEAR_SPECIFIC_ZONES_TO_TRIGGER_GANG_WAR` | Unverified | Partial |
| [`0923`](src/game/scm_vm.cpp#L6601) | `SWITCH_AMBIENT_PLANES` | Unverified | Partial |
| [`0950`](src/game/scm_vm.cpp#L11970) | `SET_UP_SKIP` | Unverified | Partial |
| [`0970`](src/game/scm_vm.cpp#L5264) | `FORCE_DEATH_RESTART` | Unverified | Partial |
| [`0974`](src/game/scm_vm.cpp#L5267) | `RESET_STUFF_UPON_RESURRECTION` | Unverified | Partial |
| [`0983`](src/game/scm_vm.cpp#L11832) | `SET_ONLY_CREATE_GANG_MEMBERS` | Partial | Partial |
| [`098A`](src/game/scm_vm.cpp#L7486) | `SET_GUNSHOT_SENSE_RANGE_FOR_RIOT2` | Unverified | Partial |
| [`0997`](src/game/scm_vm.cpp#L11849) | `SET_MISSION_RESPECT_TOTAL` | Unverified | Partial |
| [`09A6`](src/game/scm_vm.cpp#L12323) | `SHOW_BLIPS_ON_ALL_LEVELS` | Unverified | Partial |
| [`09AF`](src/game/scm_vm.cpp#L11971) | `SET_UP_SKIP_AFTER_MISSION` | Unverified | Partial |
| [`09BF`](src/game/scm_vm.cpp#L6522) | `SET_FORCE_RANDOM_CAR_MODEL` | Unverified | Partial |
| [`09E0`](src/game/scm_vm.cpp#L11972) | `SET_UP_SKIP_FOR_SPECIFIC_VEHICLE` | Unverified | Partial |
| [`09E4`](src/game/scm_vm.cpp#L6507) | `SET_AIRCRAFT_CARRIER_SAM_SITE` | Unverified | Partial |
| [`09E6`](src/game/scm_vm.cpp#L11836) | `ENABLE_BURGLARY_HOUSES` | Unverified | Partial |
| [`09F5`](src/game/scm_vm.cpp#L10696) | `SHUT_ALL_CHARS_UP` | Unverified | Partial |
| [`09F8`](src/game/scm_vm.cpp#L5691) | `DO_WEAPON_STUFF_AT_START_OF_2P_GAME` | Unverified | Partial |
| [`0A13`](src/game/scm_vm.cpp#L7474) | `MANAGE_ALL_POPULATION` | Unverified | Partial |
| [`0A35`](src/game/scm_vm.cpp#L11973) | `SET_UP_SKIP_FOR_VEHICLE_FINISHED_BY_SCRIPT` | Unverified | Partial |
| [`0A3D`](src/game/scm_vm.cpp#L7491) | `ACTIVATE_PIMP_CHEAT` | Unverified | Partial |
| [`0A43`](src/game/scm_vm.cpp#L7496) | `GET_RID_OF_PLAYER_PROSTITUTE` | Unverified | Partial |
| [`0A46`](src/game/scm_vm.cpp#L11616) | `SWITCH_OBJECT_BRAINS` | Unverified | Partial |
| [`0A48`](src/game/scm_vm.cpp#L8653) | `ALLOW_PAUSE_IN_WIDESCREEN` | Unverified | Partial |
| [`0A4B`](src/game/scm_vm.cpp#L8650) | `IS_PC_USING_JOYPAD` | Unverified | Partial |

<a id="bereich-14"></a>
### Shops and menus (4)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`075D`](src/game/scm_vm.cpp#L11364) | `LOAD_PRICES` | Unverified | Partial |
| [`0790`](src/game/scm_vm.cpp#L11425) | `BUY_ITEM` | Unverified | Partial |
| [`08C8`](src/game/scm_vm.cpp#L11373) | `ADD_PRICE_MODIFIER` | Unverified | Partial |
| [`0942`](src/game/scm_vm.cpp#L11414) | `HAS_PLAYER_BOUGHT_ITEM` | Unverified | Partial |

<a id="bereich-15"></a>
### Math (1)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05A5`](src/game/scm_vm.cpp#L5620) | `DO_2D_RECTANGLES_COLLIDE` | Unverified | Partial |

<a id="bereich-17"></a>
### Other commands (1)

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0707`](src/game/scm_vm.cpp#L6187) | `SKIP_CUTSCENE_START_INTERNAL` | Unverified | Partial |

## Additional dedicated handlers

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`0000`](src/game/scm_vm.cpp#L5025) | `NOP` | Unverified | Unverified |
| [`0001`](src/game/scm_vm.cpp#L5030) | `WAIT` | Unverified | Unverified |
| [`0002`](src/game/scm_vm.cpp#L5034) | `GOTO` | Unverified | Unverified |
| [`0004`](src/game/scm_vm.cpp#L5337) | `SET_VAR_INT` | Unverified | Unverified |
| [`0005`](src/game/scm_vm.cpp#L5345) | `SET_VAR_FLOAT` | Unverified | Unverified |
| [`0006`](src/game/scm_vm.cpp#L5337) | `SET_LVAR_INT` | Unverified | Unverified |
| [`0007`](src/game/scm_vm.cpp#L5345) | `SET_LVAR_FLOAT` | Unverified | Unverified |
| [`0008`](src/game/scm_vm.cpp#L5366) | `ADD_VAL_TO_INT_VAR` | Unverified | Unverified |
| [`0009`](src/game/scm_vm.cpp#L5401) | `ADD_VAL_TO_FLOAT_VAR` | Unverified | Unverified |
| [`000A`](src/game/scm_vm.cpp#L5366) | `ADD_VAL_TO_INT_LVAR` | Unverified | Unverified |
| [`000B`](src/game/scm_vm.cpp#L5401) | `ADD_VAL_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`000C`](src/game/scm_vm.cpp#L5373) | `SUB_VAL_FROM_INT_VAR` | Unverified | Unverified |
| [`000D`](src/game/scm_vm.cpp#L5408) | `SUB_VAL_FROM_FLOAT_VAR` | Unverified | Unverified |
| [`000E`](src/game/scm_vm.cpp#L5373) | `SUB_VAL_FROM_INT_LVAR` | Unverified | Unverified |
| [`000F`](src/game/scm_vm.cpp#L5408) | `SUB_VAL_FROM_FLOAT_LVAR` | Unverified | Unverified |
| [`0010`](src/game/scm_vm.cpp#L5380) | `MULT_INT_VAR_BY_VAL` | Unverified | Unverified |
| [`0011`](src/game/scm_vm.cpp#L5415) | `MULT_FLOAT_VAR_BY_VAL` | Unverified | Unverified |
| [`0012`](src/game/scm_vm.cpp#L5380) | `MULT_INT_LVAR_BY_VAL` | Unverified | Unverified |
| [`0013`](src/game/scm_vm.cpp#L5415) | `MULT_FLOAT_LVAR_BY_VAL` | Unverified | Unverified |
| [`0014`](src/game/scm_vm.cpp#L5387) | `DIV_INT_VAR_BY_VAL` | Unverified | Unverified |
| [`0015`](src/game/scm_vm.cpp#L5422) | `DIV_FLOAT_VAR_BY_VAL` | Unverified | Unverified |
| [`0016`](src/game/scm_vm.cpp#L5387) | `DIV_INT_LVAR_BY_VAL` | Unverified | Unverified |
| [`0017`](src/game/scm_vm.cpp#L5422) | `DIV_FLOAT_LVAR_BY_VAL` | Unverified | Unverified |
| [`0018`](src/game/scm_vm.cpp#L5449) | `IS_INT_VAR_GREATER_THAN_NUMBER` | Unverified | Unverified |
| [`0019`](src/game/scm_vm.cpp#L5449) | `IS_INT_LVAR_GREATER_THAN_NUMBER` | Unverified | Unverified |
| [`001A`](src/game/scm_vm.cpp#L5449) | `IS_NUMBER_GREATER_THAN_INT_VAR` | Unverified | Unverified |
| [`001B`](src/game/scm_vm.cpp#L5449) | `IS_NUMBER_GREATER_THAN_INT_LVAR` | Unverified | Unverified |
| [`001C`](src/game/scm_vm.cpp#L5450) | `IS_INT_VAR_GREATER_THAN_INT_VAR` | Unverified | Unverified |
| [`001D`](src/game/scm_vm.cpp#L5450) | `IS_INT_LVAR_GREATER_THAN_INT_LVAR` | Unverified | Unverified |
| [`001E`](src/game/scm_vm.cpp#L5450) | `IS_INT_VAR_GREATER_THAN_INT_LVAR` | Unverified | Unverified |
| [`001F`](src/game/scm_vm.cpp#L5450) | `IS_INT_LVAR_GREATER_THAN_INT_VAR` | Unverified | Unverified |
| [`0020`](src/game/scm_vm.cpp#L5454) | `IS_FLOAT_VAR_GREATER_THAN_NUMBER` | Unverified | Unverified |
| [`0021`](src/game/scm_vm.cpp#L5454) | `IS_FLOAT_LVAR_GREATER_THAN_NUMBER` | Unverified | Unverified |
| [`0022`](src/game/scm_vm.cpp#L5454) | `IS_NUMBER_GREATER_THAN_FLOAT_VAR` | Unverified | Unverified |
| [`0023`](src/game/scm_vm.cpp#L5454) | `IS_NUMBER_GREATER_THAN_FLOAT_LVAR` | Unverified | Unverified |
| [`0024`](src/game/scm_vm.cpp#L5455) | `IS_FLOAT_VAR_GREATER_THAN_FLOAT_VAR` | Unverified | Unverified |
| [`0025`](src/game/scm_vm.cpp#L5455) | `IS_FLOAT_LVAR_GREATER_THAN_FLOAT_LVAR` | Unverified | Unverified |
| [`0026`](src/game/scm_vm.cpp#L5455) | `IS_FLOAT_VAR_GREATER_THAN_FLOAT_LVAR` | Unverified | Unverified |
| [`0027`](src/game/scm_vm.cpp#L5455) | `IS_FLOAT_LVAR_GREATER_THAN_FLOAT_VAR` | Unverified | Unverified |
| [`0028`](src/game/scm_vm.cpp#L5460) | `IS_INT_VAR_GREATER_OR_EQUAL_TO_NUMBER` | Unverified | Unverified |
| [`0029`](src/game/scm_vm.cpp#L5460) | `IS_INT_LVAR_GREATER_OR_EQUAL_TO_NUMBER` | Unverified | Unverified |
| [`002A`](src/game/scm_vm.cpp#L5460) | `IS_NUMBER_GREATER_OR_EQUAL_TO_INT_VAR` | Unverified | Unverified |
| [`002B`](src/game/scm_vm.cpp#L5460) | `IS_NUMBER_GREATER_OR_EQUAL_TO_INT_LVAR` | Unverified | Unverified |
| [`002C`](src/game/scm_vm.cpp#L5461) | `IS_INT_VAR_GREATER_OR_EQUAL_TO_INT_VAR` | Unverified | Unverified |
| [`002D`](src/game/scm_vm.cpp#L5461) | `IS_INT_LVAR_GREATER_OR_EQUAL_TO_INT_LVAR` | Unverified | Unverified |
| [`002E`](src/game/scm_vm.cpp#L5461) | `IS_INT_VAR_GREATER_OR_EQUAL_TO_INT_LVAR` | Unverified | Unverified |
| [`002F`](src/game/scm_vm.cpp#L5461) | `IS_INT_LVAR_GREATER_OR_EQUAL_TO_INT_VAR` | Unverified | Unverified |
| [`0030`](src/game/scm_vm.cpp#L5465) | `IS_FLOAT_VAR_GREATER_OR_EQUAL_TO_NUMBER` | Unverified | Unverified |
| [`0031`](src/game/scm_vm.cpp#L5465) | `IS_FLOAT_LVAR_GREATER_OR_EQUAL_TO_NUMBER` | Unverified | Unverified |
| [`0032`](src/game/scm_vm.cpp#L5465) | `IS_NUMBER_GREATER_OR_EQUAL_TO_FLOAT_VAR` | Unverified | Unverified |
| [`0033`](src/game/scm_vm.cpp#L5465) | `IS_NUMBER_GREATER_OR_EQUAL_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`0034`](src/game/scm_vm.cpp#L5466) | `IS_FLOAT_VAR_GREATER_OR_EQUAL_TO_FLOAT_VAR` | Unverified | Unverified |
| [`0035`](src/game/scm_vm.cpp#L5466) | `IS_FLOAT_LVAR_GREATER_OR_EQUAL_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`0036`](src/game/scm_vm.cpp#L5466) | `IS_FLOAT_VAR_GREATER_OR_EQUAL_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`0037`](src/game/scm_vm.cpp#L5466) | `IS_FLOAT_LVAR_GREATER_OR_EQUAL_TO_FLOAT_VAR` | Unverified | Unverified |
| [`0038`](src/game/scm_vm.cpp#L5471) | `IS_INT_VAR_EQUAL_TO_NUMBER` | Unverified | Unverified |
| [`0039`](src/game/scm_vm.cpp#L5471) | `IS_INT_LVAR_EQUAL_TO_NUMBER` | Unverified | Unverified |
| [`003A`](src/game/scm_vm.cpp#L5471) | `IS_INT_VAR_EQUAL_TO_INT_VAR` | Unverified | Unverified |
| [`003B`](src/game/scm_vm.cpp#L5471) | `IS_INT_LVAR_EQUAL_TO_INT_LVAR` | Unverified | Unverified |
| [`003C`](src/game/scm_vm.cpp#L5471) | `IS_INT_VAR_EQUAL_TO_INT_LVAR` | Unverified | Unverified |
| [`0042`](src/game/scm_vm.cpp#L5477) | `IS_FLOAT_VAR_EQUAL_TO_NUMBER` | Unverified | Unverified |
| [`0043`](src/game/scm_vm.cpp#L5477) | `IS_FLOAT_LVAR_EQUAL_TO_NUMBER` | Unverified | Unverified |
| [`0044`](src/game/scm_vm.cpp#L5477) | `IS_FLOAT_VAR_EQUAL_TO_FLOAT_VAR` | Unverified | Unverified |
| [`0045`](src/game/scm_vm.cpp#L5477) | `IS_FLOAT_LVAR_EQUAL_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`0046`](src/game/scm_vm.cpp#L5477) | `IS_FLOAT_VAR_EQUAL_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`004D`](src/game/scm_vm.cpp#L5041) | `GOTO_IF_FALSE` | Unverified | Unverified |
| [`004E`](src/game/scm_vm.cpp#L5045) | `TERMINATE_THIS_SCRIPT` | Unverified | Unverified |
| [`004F`](src/game/scm_vm.cpp#L5049) | `START_NEW_SCRIPT` | Unverified | Unverified |
| [`0050`](src/game/scm_vm.cpp#L5062) | `GOSUB` | Unverified | Unverified |
| [`0051`](src/game/scm_vm.cpp#L5076) | `RETURN` | Unverified | Unverified |
| [`0053`](src/game/scm_vm.cpp#L5770) | `CREATE_PLAYER` | Unverified | Unverified |
| [`0058`](src/game/scm_vm.cpp#L5367) | `ADD_INT_VAR_TO_INT_VAR` | Unverified | Unverified |
| [`0059`](src/game/scm_vm.cpp#L5402) | `ADD_FLOAT_VAR_TO_FLOAT_VAR` | Unverified | Unverified |
| [`005A`](src/game/scm_vm.cpp#L5367) | `ADD_INT_LVAR_TO_INT_LVAR` | Unverified | Unverified |
| [`005B`](src/game/scm_vm.cpp#L5402) | `ADD_FLOAT_LVAR_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`005C`](src/game/scm_vm.cpp#L5367) | `ADD_INT_VAR_TO_INT_LVAR` | Unverified | Unverified |
| [`005D`](src/game/scm_vm.cpp#L5402) | `ADD_FLOAT_VAR_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`005E`](src/game/scm_vm.cpp#L5367) | `ADD_INT_LVAR_TO_INT_VAR` | Unverified | Unverified |
| [`005F`](src/game/scm_vm.cpp#L5402) | `ADD_FLOAT_LVAR_TO_FLOAT_VAR` | Unverified | Unverified |
| [`0060`](src/game/scm_vm.cpp#L5374) | `SUB_INT_VAR_FROM_INT_VAR` | Unverified | Unverified |
| [`0061`](src/game/scm_vm.cpp#L5409) | `SUB_FLOAT_VAR_FROM_FLOAT_VAR` | Unverified | Unverified |
| [`0062`](src/game/scm_vm.cpp#L5374) | `SUB_INT_LVAR_FROM_INT_LVAR` | Unverified | Unverified |
| [`0063`](src/game/scm_vm.cpp#L5409) | `SUB_FLOAT_LVAR_FROM_FLOAT_LVAR` | Unverified | Unverified |
| [`0064`](src/game/scm_vm.cpp#L5374) | `SUB_INT_VAR_FROM_INT_LVAR` | Unverified | Unverified |
| [`0065`](src/game/scm_vm.cpp#L5409) | `SUB_FLOAT_VAR_FROM_FLOAT_LVAR` | Unverified | Unverified |
| [`0066`](src/game/scm_vm.cpp#L5374) | `SUB_INT_LVAR_FROM_INT_VAR` | Unverified | Unverified |
| [`0067`](src/game/scm_vm.cpp#L5409) | `SUB_FLOAT_LVAR_FROM_FLOAT_VAR` | Unverified | Unverified |
| [`0068`](src/game/scm_vm.cpp#L5381) | `MULT_INT_VAR_BY_INT_VAR` | Unverified | Unverified |
| [`0069`](src/game/scm_vm.cpp#L5416) | `MULT_FLOAT_VAR_BY_FLOAT_VAR` | Unverified | Unverified |
| [`006A`](src/game/scm_vm.cpp#L5381) | `MULT_INT_LVAR_BY_INT_LVAR` | Unverified | Unverified |
| [`006B`](src/game/scm_vm.cpp#L5416) | `MULT_FLOAT_LVAR_BY_FLOAT_LVAR` | Unverified | Unverified |
| [`006C`](src/game/scm_vm.cpp#L5381) | `MULT_INT_VAR_BY_INT_LVAR` | Unverified | Unverified |
| [`006D`](src/game/scm_vm.cpp#L5416) | `MULT_FLOAT_VAR_BY_FLOAT_LVAR` | Unverified | Unverified |
| [`006E`](src/game/scm_vm.cpp#L5381) | `MULT_INT_LVAR_BY_INT_VAR` | Unverified | Unverified |
| [`006F`](src/game/scm_vm.cpp#L5416) | `MULT_FLOAT_LVAR_BY_FLOAT_VAR` | Unverified | Unverified |
| [`0070`](src/game/scm_vm.cpp#L5388) | `DIV_INT_VAR_BY_INT_VAR` | Unverified | Unverified |
| [`0071`](src/game/scm_vm.cpp#L5423) | `DIV_FLOAT_VAR_BY_FLOAT_VAR` | Unverified | Unverified |
| [`0072`](src/game/scm_vm.cpp#L5388) | `DIV_INT_LVAR_BY_INT_LVAR` | Unverified | Unverified |
| [`0073`](src/game/scm_vm.cpp#L5423) | `DIV_FLOAT_LVAR_BY_FLOAT_LVAR` | Unverified | Unverified |
| [`0074`](src/game/scm_vm.cpp#L5388) | `DIV_INT_VAR_BY_INT_LVAR` | Unverified | Unverified |
| [`0075`](src/game/scm_vm.cpp#L5423) | `DIV_FLOAT_VAR_BY_FLOAT_LVAR` | Unverified | Unverified |
| [`0076`](src/game/scm_vm.cpp#L5388) | `DIV_INT_LVAR_BY_INT_VAR` | Unverified | Unverified |
| [`0077`](src/game/scm_vm.cpp#L5423) | `DIV_FLOAT_LVAR_BY_FLOAT_VAR` | Unverified | Unverified |
| [`0078`](src/game/scm_vm.cpp#L5429) | `ADD_TIMED_VAL_TO_FLOAT_VAR` | Unverified | Unverified |
| [`0079`](src/game/scm_vm.cpp#L5429) | `ADD_TIMED_VAL_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`007A`](src/game/scm_vm.cpp#L5429) | `ADD_TIMED_FLOAT_VAR_TO_FLOAT_VAR` | Unverified | Unverified |
| [`007B`](src/game/scm_vm.cpp#L5429) | `ADD_TIMED_FLOAT_LVAR_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`007C`](src/game/scm_vm.cpp#L5429) | `ADD_TIMED_FLOAT_VAR_TO_FLOAT_LVAR` | Unverified | Unverified |
| [`007D`](src/game/scm_vm.cpp#L5429) | `ADD_TIMED_FLOAT_LVAR_TO_FLOAT_VAR` | Unverified | Unverified |
| [`007E`](src/game/scm_vm.cpp#L5435) | `SUB_TIMED_VAL_FROM_FLOAT_VAR` | Unverified | Unverified |
| [`007F`](src/game/scm_vm.cpp#L5435) | `SUB_TIMED_VAL_FROM_FLOAT_LVAR` | Unverified | Unverified |
| [`0080`](src/game/scm_vm.cpp#L5435) | `SUB_TIMED_FLOAT_VAR_FROM_FLOAT_VAR` | Unverified | Unverified |
| [`0081`](src/game/scm_vm.cpp#L5435) | `SUB_TIMED_FLOAT_LVAR_FROM_FLOAT_LVAR` | Unverified | Unverified |
| [`0082`](src/game/scm_vm.cpp#L5435) | `SUB_TIMED_FLOAT_VAR_FROM_FLOAT_LVAR` | Unverified | Unverified |
| [`0083`](src/game/scm_vm.cpp#L5435) | `SUB_TIMED_FLOAT_LVAR_FROM_FLOAT_VAR` | Unverified | Unverified |
| [`0084`](src/game/scm_vm.cpp#L5339) | `SET_VAR_INT_TO_VAR_INT` | Unverified | Unverified |
| [`0085`](src/game/scm_vm.cpp#L5339) | `SET_LVAR_INT_TO_LVAR_INT` | Unverified | Unverified |
| [`0086`](src/game/scm_vm.cpp#L5346) | `SET_VAR_FLOAT_TO_VAR_FLOAT` | Unverified | Unverified |
| [`0087`](src/game/scm_vm.cpp#L5346) | `SET_LVAR_FLOAT_TO_LVAR_FLOAT` | Unverified | Unverified |
| [`0088`](src/game/scm_vm.cpp#L5346) | `SET_VAR_FLOAT_TO_LVAR_FLOAT` | Unverified | Unverified |
| [`0089`](src/game/scm_vm.cpp#L5346) | `SET_LVAR_FLOAT_TO_VAR_FLOAT` | Unverified | Unverified |
| [`008A`](src/game/scm_vm.cpp#L5339) | `SET_VAR_INT_TO_LVAR_INT` | Unverified | Unverified |
| [`008B`](src/game/scm_vm.cpp#L5339) | `SET_LVAR_INT_TO_VAR_INT` | Unverified | Unverified |
| [`008C`](src/game/scm_vm.cpp#L5352) | `CSET_VAR_INT_TO_VAR_FLOAT` | Unverified | Unverified |
| [`008D`](src/game/scm_vm.cpp#L5358) | `CSET_VAR_FLOAT_TO_VAR_INT` | Unverified | Unverified |
| [`008E`](src/game/scm_vm.cpp#L5352) | `CSET_LVAR_INT_TO_VAR_FLOAT` | Unverified | Unverified |
| [`008F`](src/game/scm_vm.cpp#L5358) | `CSET_LVAR_FLOAT_TO_VAR_INT` | Unverified | Unverified |
| [`0090`](src/game/scm_vm.cpp#L5352) | `CSET_VAR_INT_TO_LVAR_FLOAT` | Unverified | Unverified |
| [`0091`](src/game/scm_vm.cpp#L5358) | `CSET_VAR_FLOAT_TO_LVAR_INT` | Unverified | Unverified |
| [`0092`](src/game/scm_vm.cpp#L5352) | `CSET_LVAR_INT_TO_LVAR_FLOAT` | Unverified | Unverified |
| [`0093`](src/game/scm_vm.cpp#L5358) | `CSET_LVAR_FLOAT_TO_LVAR_INT` | Unverified | Unverified |
| [`0094`](src/game/scm_vm.cpp#L5394) | `ABS_VAR_INT` | Unverified | Unverified |
| [`0095`](src/game/scm_vm.cpp#L5394) | `ABS_LVAR_INT` | Unverified | Unverified |
| [`0096`](src/game/scm_vm.cpp#L5441) | `ABS_VAR_FLOAT` | Unverified | Unverified |
| [`0097`](src/game/scm_vm.cpp#L5441) | `ABS_LVAR_FLOAT` | Unverified | Unverified |
| [`0098`](src/game/scm_vm.cpp#L5571) | `GENERATE_RANDOM_FLOAT` | Unverified | Unverified |
| [`0099`](src/game/scm_vm.cpp#L5574) | `GENERATE_RANDOM_INT` | Unverified | Unverified |
| [`009A`](src/game/scm_vm.cpp#L9657) | `CREATE_CHAR` | Unverified | Unverified |
| [`009B`](src/game/scm_vm.cpp#L9667) | `DELETE_CHAR` | Unverified | Unverified |
| [`00A0`](src/game/scm_vm.cpp#L6339) | `GET_CHAR_COORDINATES` | Unverified | Unverified |
| [`00A1`](src/game/scm_vm.cpp#L6368) | `SET_CHAR_COORDINATES` | Unverified | Unverified |
| [`00A3`](src/game/scm_vm.cpp#L8737) | `IS_CHAR_IN_AREA_2D` | Unverified | Unverified |
| [`00A4`](src/game/scm_vm.cpp#L8737) | `IS_CHAR_IN_AREA_3D` | Unverified | Unverified |
| [`00A5`](src/game/scm_vm.cpp#L8794) | `CREATE_CAR` | Unverified | Unverified |
| [`00A6`](src/game/scm_vm.cpp#L8800) | `DELETE_CAR` | Unverified | Unverified |
| [`00A9`](src/game/scm_vm.cpp#L7907) | `CAR_SET_IDLE` | Unverified | Unverified |
| [`00AA`](src/game/scm_vm.cpp#L8905) | `GET_CAR_COORDINATES` | Done | Unverified |
| [`00AB`](src/game/scm_vm.cpp#L8913) | `SET_CAR_COORDINATES` | Done | Unverified |
| [`00B0`](src/game/scm_vm.cpp#L8745) | `IS_CAR_IN_AREA_2D` | Unverified | Unverified |
| [`00B1`](src/game/scm_vm.cpp#L8745) | `IS_CAR_IN_AREA_3D` | Unverified | Unverified |
| [`00BA`](src/game/scm_vm.cpp#L11057) | `PRINT_BIG` | Unverified | Unverified |
| [`00BB`](src/game/scm_vm.cpp#L11058) | `PRINT` | Unverified | Unverified |
| [`00BC`](src/game/scm_vm.cpp#L11059) | `PRINT_NOW` | Unverified | Unverified |
| [`00BE`](src/game/scm_vm.cpp#L11008) | `CLEAR_PRINTS` | Unverified | Unverified |
| [`00BF`](src/game/scm_vm.cpp#L9109) | `GET_TIME_OF_DAY` | Done | Done |
| [`00C1`](src/game/scm_vm.cpp#L9123) | `GET_MINUTES_TO_TIME_OF_DAY` | Done | Done |
| [`00D6`](src/game/scm_vm.cpp#L5130) | `IF` | Unverified | Unverified |
| [`00D7`](src/game/scm_vm.cpp#L5148) | `LAUNCH_MISSION` | Unverified | Unverified |
| [`00D8`](src/game/scm_vm.cpp#L5178) | `MISSION_HAS_FINISHED` | Unverified | Unverified |
| [`00D9`](src/game/scm_vm.cpp#L7861) | `STORE_CAR_CHAR_IS_IN` | Unverified | Unverified |
| [`00DB`](src/game/scm_vm.cpp#L8465) | `IS_CHAR_IN_CAR` | Unverified | Unverified |
| [`00DD`](src/game/scm_vm.cpp#L8469) | `IS_CHAR_IN_MODEL` | Unverified | Unverified |
| [`00DF`](src/game/scm_vm.cpp#L8461) | `IS_CHAR_IN_ANY_CAR` | Unverified | Unverified |
| [`00E1`](src/game/scm_vm.cpp#L8658) | `IS_BUTTON_PRESSED` | Unverified | Unverified |
| [`00EC`](src/game/scm_vm.cpp#L8678) | `LOCATE_CHAR_ANY_MEANS_2D` | Unverified | Unverified |
| [`00ED`](src/game/scm_vm.cpp#L8678) | `LOCATE_CHAR_ON_FOOT_2D` | Unverified | Unverified |
| [`00EE`](src/game/scm_vm.cpp#L8678) | `LOCATE_CHAR_IN_CAR_2D` | Unverified | Unverified |
| [`00EF`](src/game/scm_vm.cpp#L8679) | `LOCATE_STOPPED_CHAR_ANY_MEANS_2D` | Unverified | Unverified |
| [`00F0`](src/game/scm_vm.cpp#L8679) | `LOCATE_STOPPED_CHAR_ON_FOOT_2D` | Unverified | Unverified |
| [`00F1`](src/game/scm_vm.cpp#L8679) | `LOCATE_STOPPED_CHAR_IN_CAR_2D` | Unverified | Unverified |
| [`00F2`](src/game/scm_vm.cpp#L8666) | `LOCATE_CHAR_ANY_MEANS_CHAR_2D` | Unverified | Unverified |
| [`00F3`](src/game/scm_vm.cpp#L8666) | `LOCATE_CHAR_ON_FOOT_CHAR_2D` | Unverified | Unverified |
| [`00F4`](src/game/scm_vm.cpp#L8666) | `LOCATE_CHAR_IN_CAR_CHAR_2D` | Unverified | Unverified |
| [`00FE`](src/game/scm_vm.cpp#L8680) | `LOCATE_CHAR_ANY_MEANS_3D` | Unverified | Unverified |
| [`00FF`](src/game/scm_vm.cpp#L8680) | `LOCATE_CHAR_ON_FOOT_3D` | Unverified | Unverified |
| [`0100`](src/game/scm_vm.cpp#L8680) | `LOCATE_CHAR_IN_CAR_3D` | Unverified | Unverified |
| [`0101`](src/game/scm_vm.cpp#L8681) | `LOCATE_STOPPED_CHAR_ANY_MEANS_3D` | Unverified | Unverified |
| [`0102`](src/game/scm_vm.cpp#L8681) | `LOCATE_STOPPED_CHAR_ON_FOOT_3D` | Unverified | Unverified |
| [`0103`](src/game/scm_vm.cpp#L8681) | `LOCATE_STOPPED_CHAR_IN_CAR_3D` | Unverified | Unverified |
| [`0104`](src/game/scm_vm.cpp#L8667) | `LOCATE_CHAR_ANY_MEANS_CHAR_3D` | Unverified | Unverified |
| [`0105`](src/game/scm_vm.cpp#L8667) | `LOCATE_CHAR_ON_FOOT_CHAR_3D` | Unverified | Unverified |
| [`0106`](src/game/scm_vm.cpp#L8667) | `LOCATE_CHAR_IN_CAR_CHAR_3D` | Unverified | Unverified |
| [`0107`](src/game/scm_vm.cpp#L9891) | `CREATE_OBJECT` | Unverified | Unverified |
| [`0108`](src/game/scm_vm.cpp#L11089) | `DELETE_OBJECT` | Unverified | Unverified |
| [`0109`](src/game/scm_vm.cpp#L7227) | `ADD_SCORE` | Unverified | Unverified |
| [`010A`](src/game/scm_vm.cpp#L7231) | `IS_SCORE_GREATER` | Unverified | Unverified |
| [`010B`](src/game/scm_vm.cpp#L7251) | `STORE_SCORE` | Unverified | Unverified |
| [`010D`](src/game/scm_vm.cpp#L7255) | `ALTER_WANTED_LEVEL` | Unverified | Unverified |
| [`010E`](src/game/scm_vm.cpp#L7259) | `ALTER_WANTED_LEVEL_NO_DROP` | Unverified | Unverified |
| [`010F`](src/game/scm_vm.cpp#L7287) | `IS_WANTED_LEVEL_GREATER` | Unverified | Unverified |
| [`0110`](src/game/scm_vm.cpp#L7266) | `CLEAR_WANTED_LEVEL` | Unverified | Unverified |
| [`0111`](src/game/scm_vm.cpp#L5270) | `SET_DEATHARREST_STATE` | Unverified | Unverified |
| [`0112`](src/game/scm_vm.cpp#L5274) | `HAS_DEATHARREST_BEEN_EXECUTED` | Unverified | Unverified |
| [`0117`](src/game/scm_vm.cpp#L7207) | `IS_PLAYER_DEAD` | Unverified | Unverified |
| [`0118`](src/game/scm_vm.cpp#L7219) | `IS_CHAR_DEAD` | Unverified | Unverified |
| [`0119`](src/game/scm_vm.cpp#L8816) | `IS_CAR_DEAD` | Unverified | Unverified |
| [`0122`](src/game/scm_vm.cpp#L6202) | `IS_PLAYER_PRESSING_HORN` | Unverified | Unverified |
| [`0137`](src/game/scm_vm.cpp#L8470) | `IS_CAR_MODEL` | Unverified | Unverified |
| [`014B`](src/game/scm_vm.cpp#L10422) | `CREATE_CAR_GENERATOR` | Unverified | Unverified |
| [`014C`](src/game/scm_vm.cpp#L10446) | `SWITCH_CAR_GENERATOR` | Unverified | Unverified |
| [`014E`](src/game/scm_vm.cpp#L10939) | `DISPLAY_ONSCREEN_TIMER` | Unverified | Unverified |
| [`014F`](src/game/scm_vm.cpp#L10940) | `CLEAR_ONSCREEN_TIMER` | Unverified | Unverified |
| [`0151`](src/game/scm_vm.cpp#L10941) | `CLEAR_ONSCREEN_COUNTER` | Unverified | Unverified |
| [`0164`](src/game/scm_vm.cpp#L12392) | `REMOVE_BLIP` | Done | Done |
| [`0165`](src/game/scm_vm.cpp#L12396) | `CHANGE_BLIP_COLOUR` | Done | Done |
| [`0169`](src/game/scm_vm.cpp#L11995) | `SET_FADING_COLOUR` | Unverified | Unverified |
| [`016A`](src/game/scm_vm.cpp#L12003) | `DO_FADE` | Unverified | Unverified |
| [`016B`](src/game/scm_vm.cpp#L12011) | `GET_FADING_STATUS` | Unverified | Unverified |
| [`016C`](src/game/scm_vm.cpp#L5221) | `ADD_HOSPITAL_RESTART` | Unverified | Unverified |
| [`016D`](src/game/scm_vm.cpp#L5222) | `ADD_POLICE_RESTART` | Unverified | Unverified |
| [`016E`](src/game/scm_vm.cpp#L5223) | `OVERRIDE_NEXT_RESTART` | Unverified | Unverified |
| [`0172`](src/game/scm_vm.cpp#L6399) | `GET_CHAR_HEADING` | Unverified | Unverified |
| [`0173`](src/game/scm_vm.cpp#L6403) | `SET_CHAR_HEADING` | Unverified | Unverified |
| [`0174`](src/game/scm_vm.cpp#L8918) | `GET_CAR_HEADING` | Done | Unverified |
| [`0175`](src/game/scm_vm.cpp#L8922) | `SET_CAR_HEADING` | Done | Unverified |
| [`0176`](src/game/scm_vm.cpp#L10412) | `GET_OBJECT_HEADING` | Unverified | Unverified |
| [`0177`](src/game/scm_vm.cpp#L10418) | `SET_OBJECT_HEADING` | Unverified | Unverified |
| [`0180`](src/game/scm_vm.cpp#L5277) | `DECLARE_MISSION_FLAG` | Unverified | Unverified |
| [`0184`](src/game/scm_vm.cpp#L7211) | `IS_CHAR_HEALTH_GREATER` | Done | Unverified |
| [`0185`](src/game/scm_vm.cpp#L7211) | `IS_CAR_HEALTH_GREATER` | Unverified | Unverified |
| [`0186`](src/game/scm_vm.cpp#L12386) | `ADD_BLIP_FOR_CAR` | Done | Done |
| [`0187`](src/game/scm_vm.cpp#L7794) | `ADD_BLIP_FOR_CHAR` | Done | Done |
| [`0188`](src/game/scm_vm.cpp#L7804) | `ADD_BLIP_FOR_OBJECT` | Unverified | Unverified |
| [`018A`](src/game/scm_vm.cpp#L12359) | `ADD_BLIP_FOR_COORD` | Done | Done |
| [`018F`](src/game/scm_vm.cpp#L9750) | `IS_CAR_STUCK_ON_ROOF` | Done | Unverified |
| [`0190`](src/game/scm_vm.cpp#L9751) | `ADD_UPSIDEDOWN_CAR_CHECK` | Done | Unverified |
| [`0191`](src/game/scm_vm.cpp#L9752) | `REMOVE_UPSIDEDOWN_CAR_CHECK` | Done | Unverified |
| [`01A1`](src/game/scm_vm.cpp#L8739) | `IS_CHAR_IN_AREA_ON_FOOT_2D` | Unverified | Unverified |
| [`01A2`](src/game/scm_vm.cpp#L8739) | `IS_CHAR_IN_AREA_IN_CAR_2D` | Unverified | Unverified |
| [`01A3`](src/game/scm_vm.cpp#L8739) | `IS_CHAR_STOPPED_IN_AREA_2D` | Unverified | Unverified |
| [`01A4`](src/game/scm_vm.cpp#L8739) | `IS_CHAR_STOPPED_IN_AREA_ON_FOOT_2D` | Unverified | Unverified |
| [`01A5`](src/game/scm_vm.cpp#L8739) | `IS_CHAR_STOPPED_IN_AREA_IN_CAR_2D` | Unverified | Unverified |
| [`01A6`](src/game/scm_vm.cpp#L8740) | `IS_CHAR_IN_AREA_ON_FOOT_3D` | Unverified | Unverified |
| [`01A7`](src/game/scm_vm.cpp#L8740) | `IS_CHAR_IN_AREA_IN_CAR_3D` | Unverified | Unverified |
| [`01A8`](src/game/scm_vm.cpp#L8740) | `IS_CHAR_STOPPED_IN_AREA_3D` | Unverified | Unverified |
| [`01A9`](src/game/scm_vm.cpp#L8740) | `IS_CHAR_STOPPED_IN_AREA_ON_FOOT_3D` | Unverified | Unverified |
| [`01AA`](src/game/scm_vm.cpp#L8740) | `IS_CHAR_STOPPED_IN_AREA_IN_CAR_3D` | Unverified | Unverified |
| [`01AB`](src/game/scm_vm.cpp#L8746) | `IS_CAR_STOPPED_IN_AREA_2D` | Unverified | Unverified |
| [`01AC`](src/game/scm_vm.cpp#L8746) | `IS_CAR_STOPPED_IN_AREA_3D` | Unverified | Unverified |
| [`01AD`](src/game/scm_vm.cpp#L8748) | `LOCATE_CAR_2D` | Unverified | Unverified |
| [`01AE`](src/game/scm_vm.cpp#L8748) | `LOCATE_STOPPED_CAR_2D` | Unverified | Unverified |
| [`01AF`](src/game/scm_vm.cpp#L8749) | `LOCATE_CAR_3D` | Unverified | Unverified |
| [`01B0`](src/game/scm_vm.cpp#L8749) | `LOCATE_STOPPED_CAR_3D` | Unverified | Unverified |
| [`01B2`](src/game/scm_vm.cpp#L7372) | `GIVE_WEAPON_TO_CHAR` | Unverified | Unverified |
| [`01B4`](src/game/scm_vm.cpp#L6232) | `SET_PLAYER_CONTROL` | Unverified | Unverified |
| [`01B5`](src/game/scm_vm.cpp#L9136) | `FORCE_WEATHER` | Done | Done |
| [`01B6`](src/game/scm_vm.cpp#L9140) | `FORCE_WEATHER_NOW` | Done | Done |
| [`01B7`](src/game/scm_vm.cpp#L9144) | `RELEASE_WEATHER` | Done | Done |
| [`01B9`](src/game/scm_vm.cpp#L7376) | `SET_CURRENT_CHAR_WEAPON` | Unverified | Unverified |
| [`01BB`](src/game/scm_vm.cpp#L11127) | `GET_OBJECT_COORDINATES` | Unverified | Unverified |
| [`01BC`](src/game/scm_vm.cpp#L11150) | `SET_OBJECT_COORDINATES` | Unverified | Unverified |
| [`01BD`](src/game/scm_vm.cpp#L5027) | `GET_GAME_TIMER` | Unverified | Unverified |
| [`01C0`](src/game/scm_vm.cpp#L7282) | `STORE_WANTED_LEVEL` | Unverified | Unverified |
| [`01C1`](src/game/scm_vm.cpp#L9691) | `IS_CAR_STOPPED` | Unverified | Unverified |
| [`01C2`](src/game/scm_vm.cpp#L9673) | `MARK_CHAR_AS_NO_LONGER_NEEDED` | Unverified | Unverified |
| [`01C3`](src/game/scm_vm.cpp#L8804) | `MARK_CAR_AS_NO_LONGER_NEEDED` | Unverified | Unverified |
| [`01C7`](src/game/scm_vm.cpp#L10291) | `DONT_REMOVE_OBJECT` | Unverified | Unverified |
| [`01C8`](src/game/scm_vm.cpp#L7783) | `CREATE_CHAR_AS_PASSENGER` | Unverified | Unverified |
| [`01E3`](src/game/scm_vm.cpp#L11060) | `PRINT_WITH_NUMBER_BIG` | Unverified | Unverified |
| [`01E5`](src/game/scm_vm.cpp#L11062) | `PRINT_WITH_NUMBER_NOW` | Unverified | Unverified |
| [`01E9`](src/game/scm_vm.cpp#L7738) | `GET_NUMBER_OF_PASSENGERS` | Unverified | Unverified |
| [`01F0`](src/game/scm_vm.cpp#L7270) | `SET_MAX_WANTED_LEVEL` | Unverified | Unverified |
| [`01F4`](src/game/scm_vm.cpp#L9773) | `IS_CAR_UPSIDEDOWN` | Done | Unverified |
| [`01F5`](src/game/scm_vm.cpp#L5781) | `GET_PLAYER_CHAR` | Unverified | Unverified |
| [`01F6`](src/game/scm_vm.cpp#L5249) | `CANCEL_OVERRIDE_RESTART` | Unverified | Unverified |
| [`01FA`](src/game/scm_vm.cpp#L8068) | `READ_KILL_FRENZY_STATUS` | Unverified | Unverified |
| [`01FB`](src/game/scm_vm.cpp#L5578) | `SQRT` | Unverified | Unverified |
| [`0202`](src/game/scm_vm.cpp#L8668) | `LOCATE_CHAR_ANY_MEANS_CAR_2D` | Unverified | Unverified |
| [`0203`](src/game/scm_vm.cpp#L8668) | `LOCATE_CHAR_ON_FOOT_CAR_2D` | Unverified | Unverified |
| [`0204`](src/game/scm_vm.cpp#L8668) | `LOCATE_CHAR_IN_CAR_CAR_2D` | Unverified | Unverified |
| [`0205`](src/game/scm_vm.cpp#L8669) | `LOCATE_CHAR_ANY_MEANS_CAR_3D` | Unverified | Unverified |
| [`0206`](src/game/scm_vm.cpp#L8669) | `LOCATE_CHAR_ON_FOOT_CAR_3D` | Unverified | Unverified |
| [`0207`](src/game/scm_vm.cpp#L8669) | `LOCATE_CHAR_IN_CAR_CAR_3D` | Unverified | Unverified |
| [`0208`](src/game/scm_vm.cpp#L5583) | `GENERATE_RANDOM_FLOAT_IN_RANGE` | Unverified | Unverified |
| [`0209`](src/game/scm_vm.cpp#L5589) | `GENERATE_RANDOM_INT_IN_RANGE` | Unverified | Unverified |
| [`020B`](src/game/scm_vm.cpp#L9095) | `EXPLODE_CAR` | Unverified | Unverified |
| [`0213`](src/game/scm_vm.cpp#L11220) | `CREATE_PICKUP` | Unverified | Unverified |
| [`0214`](src/game/scm_vm.cpp#L11232) | `HAS_PICKUP_BEEN_COLLECTED` | Unverified | Unverified |
| [`0215`](src/game/scm_vm.cpp#L11236) | `REMOVE_PICKUP` | Unverified | Unverified |
| [`0221`](src/game/scm_vm.cpp#L5792) | `APPLY_BRAKES_TO_PLAYERS_CAR` | Done | Unverified |
| [`0223`](src/game/scm_vm.cpp#L7199) | `SET_CHAR_HEALTH` | Done | Unverified |
| [`0226`](src/game/scm_vm.cpp#L7203) | `GET_CHAR_HEALTH` | Done | Unverified |
| [`0227`](src/game/scm_vm.cpp#L8931) | `GET_CAR_HEALTH` | Unverified | Unverified |
| [`0229`](src/game/scm_vm.cpp#L9008) | `CHANGE_CAR_COLOUR` | Unverified | Unverified |
| [`023C`](src/game/scm_vm.cpp#L9631) | `LOAD_SPECIAL_CHARACTER` | Unverified | Unverified |
| [`023D`](src/game/scm_vm.cpp#L9567) | `HAS_SPECIAL_CHARACTER_LOADED` | Unverified | Unverified |
| [`0241`](src/game/scm_vm.cpp#L6203) | `IS_PLAYER_IN_REMOTE_MODE` | Unverified | Unverified |
| [`0253`](src/game/scm_vm.cpp#L9100) | `STORE_CLOCK` | Done | Done |
| [`0254`](src/game/scm_vm.cpp#L9106) | `RESTORE_CLOCK` | Done | Done |
| [`0256`](src/game/scm_vm.cpp#L5786) | `IS_PLAYER_PLAYING` | Unverified | Unverified |
| [`0294`](src/game/scm_vm.cpp#L8989) | `SET_CAN_RESPRAY_CAR` | Unverified | Unverified |
| [`0296`](src/game/scm_vm.cpp#L9571) | `UNLOAD_SPECIAL_CHARACTER` | Unverified | Unverified |
| [`029B`](src/game/scm_vm.cpp#L9892) | `CREATE_OBJECT_NO_OFFSET` | Unverified | Unverified |
| [`02A0`](src/game/scm_vm.cpp#L9690) | `IS_CHAR_STOPPED` | Unverified | Unverified |
| [`02A3`](src/game/scm_vm.cpp#L12193) | `SWITCH_WIDESCREEN` | Unverified | Unverified |
| [`02A8`](src/game/scm_vm.cpp#L12377) | `ADD_SPRITE_BLIP_FOR_COORD` | Unverified | Unverified |
| [`02CE`](src/game/scm_vm.cpp#L11272) | `GET_GROUND_Z_FOR_3D_COORD` | Unverified | Unverified |
| [`02D0`](src/game/scm_vm.cpp#L6073) | `IS_SCRIPT_FIRE_EXTINGUISHED` | Unverified | Unverified |
| [`02D1`](src/game/scm_vm.cpp#L6074) | `REMOVE_SCRIPT_FIRE` | Unverified | Unverified |
| [`02D4`](src/game/scm_vm.cpp#L6936) | `BOAT_STOP` | Unverified | Unverified |
| [`02D8`](src/game/scm_vm.cpp#L7381) | `IS_CURRENT_CHAR_WEAPON` | Unverified | Unverified |
| [`02E0`](src/game/scm_vm.cpp#L8040) | `IS_CHAR_SHOOTING` | Unverified | Unverified |
| [`02E3`](src/game/scm_vm.cpp#L9686) | `GET_CAR_SPEED` | Done | Unverified |
| [`02E4`](src/game/scm_vm.cpp#L12259) | `LOAD_CUTSCENE` | Unverified | Unverified |
| [`02E7`](src/game/scm_vm.cpp#L12268) | `START_CUTSCENE` | Unverified | Unverified |
| [`02E8`](src/game/scm_vm.cpp#L12271) | `GET_CUTSCENE_TIME` | Unverified | Unverified |
| [`02E9`](src/game/scm_vm.cpp#L12274) | `HAS_CUTSCENE_FINISHED` | Unverified | Unverified |
| [`02EA`](src/game/scm_vm.cpp#L12277) | `CLEAR_CUTSCENE` | Unverified | Unverified |
| [`02EB`](src/game/scm_vm.cpp#L12185) | `RESTORE_CAMERA_JUMPCUT` | Unverified | Unverified |
| [`02EE`](src/game/scm_vm.cpp#L8032) | `IS_PROJECTILE_IN_AREA` | Unverified | Unverified |
| [`02F2`](src/game/scm_vm.cpp#L8471) | `IS_CHAR_MODEL` | Unverified | Unverified |
| [`02F6`](src/game/scm_vm.cpp#L5664) | `SIN` | Unverified | Unverified |
| [`02F7`](src/game/scm_vm.cpp#L5669) | `COS` | Unverified | Unverified |
| [`02F8`](src/game/scm_vm.cpp#L8583) | `GET_CAR_FORWARD_X` | Done | Unverified |
| [`02F9`](src/game/scm_vm.cpp#L8584) | `GET_CAR_FORWARD_Y` | Done | Unverified |
| [`0317`](src/game/scm_vm.cpp#L11318) | `REGISTER_MISSION_GIVEN` | Unverified | Unverified |
| [`031A`](src/game/scm_vm.cpp#L6090) | `REMOVE_ALL_SCRIPT_FIRES` | Unverified | Unverified |
| [`032B`](src/game/scm_vm.cpp#L11226) | `CREATE_PICKUP_WITH_AMMO` | Unverified | Unverified |
| [`0330`](src/game/scm_vm.cpp#L5793) | `SET_PLAYER_NEVER_GETS_TIRED` | Unverified | Unverified |
| [`0331`](src/game/scm_vm.cpp#L7359) | `SET_PLAYER_FAST_RELOAD` | Unverified | Unverified |
| [`0335`](src/game/scm_vm.cpp#L8978) | `SET_FREE_RESPRAYS` | Unverified | Unverified |
| [`0340`](src/game/scm_vm.cpp#L10886) | `SET_TEXT_COLOUR` | Unverified | Unverified |
| [`0342`](src/game/scm_vm.cpp#L10886) | `SET_TEXT_CENTRE` | Unverified | Unverified |
| [`035C`](src/game/scm_vm.cpp#L9783) | `PLACE_OBJECT_RELATIVE_TO_CAR` | Unverified | Unverified |
| [`035F`](src/game/scm_vm.cpp#L6439) | `ADD_ARMOUR_TO_CHAR` | Done | Unverified |
| [`0362`](src/game/scm_vm.cpp#L7765) | `WARP_CHAR_FROM_CAR_TO_COORD` | Unverified | Unverified |
| [`0373`](src/game/scm_vm.cpp#L12188) | `SET_CAMERA_BEHIND_PLAYER` | Unverified | Unverified |
| [`0391`](src/game/scm_vm.cpp#L9263) | `REMOVE_TEXTURE_DICTIONARY` | Unverified | Unverified |
| [`0394`](src/game/scm_vm.cpp#L12289) | `PLAY_MISSION_PASSED_TUNE` | Unverified | Unverified |
| [`0396`](src/game/scm_vm.cpp#L10976) | `FREEZE_ONSCREEN_TIMER` | Unverified | Unverified |
| [`039F`](src/game/scm_vm.cpp#L7875) | `TURN_CAR_TO_FACE_COORD` | Unverified | Unverified |
| [`03A4`](src/game/scm_vm.cpp#L5290) | `SCRIPT_NAME` | Unverified | Unverified |
| [`03B7`](src/game/scm_vm.cpp#L7506) | `SWITCH_WORLD_PROCESSING` | Unverified | Unverified |
| [`03BC`](src/game/scm_vm.cpp#L11262) | `ADD_SPHERE` | Unverified | Unverified |
| [`03BD`](src/game/scm_vm.cpp#L11268) | `REMOVE_SPHERE` | Unverified | Unverified |
| [`03C0`](src/game/scm_vm.cpp#L7862) | `STORE_CAR_CHAR_IS_IN_NO_SAVE` | Unverified | Unverified |
| [`03C3`](src/game/scm_vm.cpp#L10942) | `DISPLAY_ONSCREEN_TIMER_WITH_STRING` | Unverified | Unverified |
| [`03C4`](src/game/scm_vm.cpp#L10943) | `DISPLAY_ONSCREEN_COUNTER_WITH_STRING` | Unverified | Unverified |
| [`03C8`](src/game/scm_vm.cpp#L12189) | `SET_CAMERA_IN_FRONT_OF_PLAYER` | Unverified | Unverified |
| [`03CA`](src/game/scm_vm.cpp#L11096) | `DOES_OBJECT_EXIST` | Unverified | Unverified |
| [`03CC`](src/game/scm_vm.cpp#L9734) | `ADD_STUCK_CAR_CHECK` | Unverified | Unverified |
| [`03CD`](src/game/scm_vm.cpp#L9753) | `REMOVE_STUCK_CAR_CHECK` | Unverified | Unverified |
| [`03CE`](src/game/scm_vm.cpp#L9754) | `IS_CAR_STUCK` | Unverified | Unverified |
| [`03D6`](src/game/scm_vm.cpp#L10988) | `CLEAR_THIS_BIG_PRINT` | Unverified | Unverified |
| [`03D7`](src/game/scm_vm.cpp#L10728) | `SET_MISSION_AUDIO_POSITION` | Unverified | Unverified |
| [`03D8`](src/game/scm_vm.cpp#L8636) | `ACTIVATE_SAVE_MENU` | Unverified | Unverified |
| [`03D9`](src/game/scm_vm.cpp#L8639) | `HAS_SAVE_GAME_FINISHED` | Unverified | Unverified |
| [`03DC`](src/game/scm_vm.cpp#L12337) | `ADD_BLIP_FOR_PICKUP` | Unverified | Unverified |
| [`03E4`](src/game/scm_vm.cpp#L10888) | `SET_TEXT_RIGHT_JUSTIFY` | Unverified | Unverified |
| [`03E5`](src/game/scm_vm.cpp#L11034) | `PRINT_HELP` | Unverified | Unverified |
| [`03E6`](src/game/scm_vm.cpp#L11025) | `CLEAR_HELP` | Unverified | Unverified |
| [`03EB`](src/game/scm_vm.cpp#L11007) | `CLEAR_SMALL_PRINTS` | Unverified | Unverified |
| [`03F3`](src/game/scm_vm.cpp#L8585) | `GET_CAR_COLOURS` | Unverified | Unverified |
| [`0400`](src/game/scm_vm.cpp#L10318) | `GET_OFFSET_FROM_OBJECT_IN_WORLD_COORDS` | Unverified | Unverified |
| [`0407`](src/game/scm_vm.cpp#L10302) | `GET_OFFSET_FROM_CAR_IN_WORLD_COORDS` | Unverified | Unverified |
| [`040C`](src/game/scm_vm.cpp#L7398) | `IS_GERMAN_GAME` | Unverified | Unverified |
| [`0414`](src/game/scm_vm.cpp#L5252) | `SET_FREE_HEALTH_CARE` | Unverified | Unverified |
| [`0417`](src/game/scm_vm.cpp#L5296) | `LOAD_AND_LAUNCH_MISSION_INTERNAL` | Unverified | Unverified |
| [`041A`](src/game/scm_vm.cpp#L7658) | `GET_AMMO_IN_CHAR_WEAPON` | Unverified | Unverified |
| [`0425`](src/game/scm_vm.cpp#L5600) | `CONVERT_METRES_TO_FEET` | Unverified | Unverified |
| [`042D`](src/game/scm_vm.cpp#L5601) | `CONVERT_METRES_TO_FEET_INT` | Unverified | Unverified |
| [`042E`](src/game/scm_vm.cpp#L11284) | `REGISTER_FASTEST_TIME` | Unverified | Unverified |
| [`0431`](src/game/scm_vm.cpp#L7748) | `IS_CAR_PASSENGER_SEAT_FREE` | Unverified | Unverified |
| [`0432`](src/game/scm_vm.cpp#L7749) | `GET_CHAR_IN_CAR_PASSENGER_SEAT` | Unverified | Unverified |
| [`0435`](src/game/scm_vm.cpp#L7017) | `STOP_CREDITS` | Unverified | Unverified |
| [`0436`](src/game/scm_vm.cpp#L7020) | `ARE_CREDITS_FINISHED` | Unverified | Unverified |
| [`043C`](src/game/scm_vm.cpp#L7039) | `SET_MUSIC_DOES_FADE` | Unverified | Unverified |
| [`0441`](src/game/scm_vm.cpp#L8472) | `GET_CAR_MODEL` | Unverified | Unverified |
| [`0448`](src/game/scm_vm.cpp#L7871) | `IS_CHAR_SITTING_IN_CAR` | Unverified | Unverified |
| [`0449`](src/game/scm_vm.cpp#L8460) | `IS_CHAR_SITTING_IN_ANY_CAR` | Unverified | Unverified |
| [`044B`](src/game/scm_vm.cpp#L7867) | `IS_CHAR_ON_FOOT` | Unverified | Unverified |
| [`0457`](src/game/scm_vm.cpp#L8096) | `IS_PLAYER_TARGETTING_CHAR` | Unverified | Unverified |
| [`0458`](src/game/scm_vm.cpp#L8097) | `IS_PLAYER_TARGETTING_OBJECT` | Unverified | Unverified |
| [`0459`](src/game/scm_vm.cpp#L5301) | `TERMINATE_ALL_SCRIPTS_WITH_THIS_NAME` | Unverified | Unverified |
| [`0465`](src/game/scm_vm.cpp#L6245) | `DETACH_CHAR_FROM_CAR` | Unverified | Unverified |
| [`0467`](src/game/scm_vm.cpp#L9703) | `CLEAR_CHAR_LAST_WEAPON_DAMAGE` | Unverified | Unverified |
| [`0468`](src/game/scm_vm.cpp#L9704) | `CLEAR_CAR_LAST_WEAPON_DAMAGE` | Unverified | Unverified |
| [`046C`](src/game/scm_vm.cpp#L7662) | `GET_DRIVER_OF_CAR` | Unverified | Unverified |
| [`0470`](src/game/scm_vm.cpp#L7654) | `GET_CURRENT_CHAR_WEAPON` | Unverified | Unverified |
| [`0471`](src/game/scm_vm.cpp#L8670) | `LOCATE_CHAR_ANY_MEANS_OBJECT_2D` | Unverified | Unverified |
| [`0472`](src/game/scm_vm.cpp#L8670) | `LOCATE_CHAR_ON_FOOT_OBJECT_2D` | Unverified | Unverified |
| [`0473`](src/game/scm_vm.cpp#L8670) | `LOCATE_CHAR_IN_CAR_OBJECT_2D` | Unverified | Unverified |
| [`0474`](src/game/scm_vm.cpp#L8671) | `LOCATE_CHAR_ANY_MEANS_OBJECT_3D` | Unverified | Unverified |
| [`0475`](src/game/scm_vm.cpp#L8671) | `LOCATE_CHAR_ON_FOOT_OBJECT_3D` | Unverified | Unverified |
| [`0476`](src/game/scm_vm.cpp#L8671) | `LOCATE_CHAR_IN_CAR_OBJECT_3D` | Unverified | Unverified |
| [`047A`](src/game/scm_vm.cpp#L8488) | `IS_CHAR_ON_ANY_BIKE` | Unverified | Unverified |
| [`0484`](src/game/scm_vm.cpp#L5838) | `GET_REMOTE_CONTROLLED_CAR` | Unverified | Unverified |
| [`0485`](src/game/scm_vm.cpp#L7401) | `IS_PC_VERSION` | Unverified | Unverified |
| [`048F`](src/game/scm_vm.cpp#L7350) | `REMOVE_ALL_CHAR_WEAPONS` | Unverified | Unverified |
| [`04A3`](src/game/scm_vm.cpp#L5472) | `IS_INT_VAR_EQUAL_TO_CONSTANT` | Unverified | Unverified |
| [`04A4`](src/game/scm_vm.cpp#L5472) | `IS_INT_LVAR_EQUAL_TO_CONSTANT` | Unverified | Unverified |
| [`04A7`](src/game/scm_vm.cpp#L8489) | `IS_CHAR_IN_ANY_BOAT` | Unverified | Unverified |
| [`04A9`](src/game/scm_vm.cpp#L8490) | `IS_CHAR_IN_ANY_HELI` | Unverified | Unverified |
| [`04AB`](src/game/scm_vm.cpp#L8491) | `IS_CHAR_IN_ANY_PLANE` | Unverified | Unverified |
| [`04AE`](src/game/scm_vm.cpp#L5338) | `SET_VAR_INT_TO_CONSTANT` | Unverified | Unverified |
| [`04AF`](src/game/scm_vm.cpp#L5338) | `SET_LVAR_INT_TO_CONSTANT` | Unverified | Unverified |
| [`04B0`](src/game/scm_vm.cpp#L5448) | `IS_INT_VAR_GREATER_THAN_CONSTANT` | Unverified | Unverified |
| [`04B1`](src/game/scm_vm.cpp#L5448) | `IS_INT_LVAR_GREATER_THAN_CONSTANT` | Unverified | Unverified |
| [`04B2`](src/game/scm_vm.cpp#L5448) | `IS_CONSTANT_GREATER_THAN_INT_VAR` | Unverified | Unverified |
| [`04B3`](src/game/scm_vm.cpp#L5448) | `IS_CONSTANT_GREATER_THAN_INT_LVAR` | Unverified | Unverified |
| [`04B4`](src/game/scm_vm.cpp#L5459) | `IS_INT_VAR_GREATER_OR_EQUAL_TO_CONSTANT` | Unverified | Unverified |
| [`04B5`](src/game/scm_vm.cpp#L5459) | `IS_INT_LVAR_GREATER_OR_EQUAL_TO_CONSTANT` | Unverified | Unverified |
| [`04B6`](src/game/scm_vm.cpp#L5459) | `IS_CONSTANT_GREATER_OR_EQUAL_TO_INT_VAR` | Unverified | Unverified |
| [`04B7`](src/game/scm_vm.cpp#L5459) | `IS_CONSTANT_GREATER_OR_EQUAL_TO_INT_LVAR` | Unverified | Unverified |
| [`04BA`](src/game/scm_vm.cpp#L7882) | `SET_CAR_FORWARD_SPEED` | Done | Unverified |
| [`04BB`](src/game/scm_vm.cpp#L9147) | `SET_AREA_VISIBLE` | Unverified | Unverified |
| [`04C1`](src/game/scm_vm.cpp#L6632) | `CLEAR_ALL_SCRIPT_ROADBLOCKS` | Unverified | Unverified |
| [`04C4`](src/game/scm_vm.cpp#L10303) | `GET_OFFSET_FROM_CHAR_IN_WORLD_COORDS` | Unverified | Unverified |
| [`04C8`](src/game/scm_vm.cpp#L8492) | `IS_CHAR_IN_FLYING_VEHICLE` | Unverified | Unverified |
| [`04CE`](src/game/scm_vm.cpp#L12376) | `ADD_SHORT_RANGE_SPRITE_BLIP_FOR_COORD` | Unverified | Unverified |
| [`04DD`](src/game/scm_vm.cpp#L8155) | `GET_CHAR_ARMOUR` | Done | Unverified |
| [`04E5`](src/game/scm_vm.cpp#L8751) | `LOCATE_OBJECT_2D` | Unverified | Unverified |
| [`04E6`](src/game/scm_vm.cpp#L8751) | `LOCATE_OBJECT_3D` | Unverified | Unverified |
| [`04E9`](src/game/scm_vm.cpp#L8752) | `IS_OBJECT_IN_AREA_2D` | Unverified | Unverified |
| [`04EA`](src/game/scm_vm.cpp#L8752) | `IS_OBJECT_IN_AREA_3D` | Unverified | Unverified |
| [`04ED`](src/game/scm_vm.cpp#L11856) | `REQUEST_ANIMATION` | Unverified | Unverified |
| [`04EE`](src/game/scm_vm.cpp#L11857) | `HAS_ANIMATION_LOADED` | Unverified | Unverified |
| [`04EF`](src/game/scm_vm.cpp#L11858) | `REMOVE_ANIMATION` | Unverified | Unverified |
| [`04F7`](src/game/scm_vm.cpp#L10944) | `DISPLAY_NTH_ONSCREEN_COUNTER_WITH_STRING` | Unverified | Unverified |
| [`0500`](src/game/scm_vm.cpp#L7607) | `IS_PLAYER_WEARING` | Unverified | Unverified |
| [`0509`](src/game/scm_vm.cpp#L5674) | `GET_DISTANCE_BETWEEN_COORDS_2D` | Unverified | Unverified |
| [`050A`](src/game/scm_vm.cpp#L5681) | `GET_DISTANCE_BETWEEN_COORDS_3D` | Unverified | Unverified |
| [`050F`](src/game/scm_vm.cpp#L7279) | `GET_MAX_WANTED_LEVEL` | Unverified | Unverified |
| [`0512`](src/game/scm_vm.cpp#L11035) | `PRINT_HELP_FOREVER` | Unverified | Unverified |
| [`054C`](src/game/scm_vm.cpp#L12283) | `LOAD_MISSION_TEXT` | Unverified | Unverified |
| [`054E`](src/game/scm_vm.cpp#L9723) | `CLEAR_CHAR_LAST_DAMAGE_ENTITY` | Unverified | Unverified |
| [`054F`](src/game/scm_vm.cpp#L9724) | `CLEAR_CAR_LAST_DAMAGE_ENTITY` | Unverified | Unverified |
| [`0550`](src/game/scm_vm.cpp#L10354) | `FREEZE_OBJECT_POSITION` | Unverified | Unverified |
| [`0555`](src/game/scm_vm.cpp#L7351) | `REMOVE_WEAPON_FROM_CHAR` | Unverified | Unverified |
| [`055D`](src/game/scm_vm.cpp#L5853) | `MAKE_PLAYER_FIRE_PROOF` | Unverified | Unverified |
| [`055E`](src/game/scm_vm.cpp#L8109) | `INCREASE_PLAYER_MAX_HEALTH` | Unverified | Unverified |
| [`055F`](src/game/scm_vm.cpp#L8110) | `INCREASE_PLAYER_MAX_ARMOUR` | Unverified | Unverified |
| [`0566`](src/game/scm_vm.cpp#L10351) | `SET_OBJECT_AREA_VISIBLE` | Unverified | Unverified |
| [`056A`](src/game/scm_vm.cpp#L6198) | `WAS_CUTSCENE_SKIPPED` | Unverified | Unverified |
| [`056C`](src/game/scm_vm.cpp#L8493) | `IS_CHAR_IN_ANY_POLICE_VEHICLE` | Unverified | Unverified |
| [`056D`](src/game/scm_vm.cpp#L7223) | `DOES_CHAR_EXIST` | Unverified | Unverified |
| [`056E`](src/game/scm_vm.cpp#L9682) | `DOES_VEHICLE_EXIST` | Unverified | Unverified |
| [`0570`](src/game/scm_vm.cpp#L12365) | `ADD_SHORT_RANGE_SPRITE_BLIP_FOR_CONTACT_POINT` | Unverified | Unverified |
| [`057E`](src/game/scm_vm.cpp#L5093) | `SET_PLAYER_IS_IN_STADIUM` | Unverified | Unverified |
| [`0581`](src/game/scm_vm.cpp#L11797) | `DISPLAY_RADAR` | Unverified | Unverified |
| [`0582`](src/game/scm_vm.cpp#L11285) | `REGISTER_BEST_POSITION` | Unverified | Unverified |
| [`059A`](src/game/scm_vm.cpp#L7403) | `IS_AUSTRALIAN_GAME` | Unverified | Unverified |
| [`059D`](src/game/scm_vm.cpp#L7413) | `SHUFFLE_CARD_DECKS` | Unverified | Unverified |
| [`059E`](src/game/scm_vm.cpp#L7419) | `FETCH_NEXT_CARD` | Unverified | Unverified |
| [`059F`](src/game/scm_vm.cpp#L9958) | `GET_OBJECT_VELOCITY` | Unverified | Unverified |
| [`05A4`](src/game/scm_vm.cpp#L5612) | `GET_ANGLE_BETWEEN_2D_VECTORS` | Unverified | Unverified |
| [`05A6`](src/game/scm_vm.cpp#L9959) | `GET_OBJECT_ROTATION_VELOCITY` | Unverified | Unverified |
| [`05A8`](src/game/scm_vm.cpp#L9960) | `GET_OBJECT_SPEED` | Unverified | Unverified |
| [`05A9`](src/game/scm_vm.cpp#L5535) | `SET_VAR_TEXT_LABEL` | Unverified | Unverified |
| [`05AA`](src/game/scm_vm.cpp#L5535) | `SET_LVAR_TEXT_LABEL` | Unverified | Unverified |
| [`05AD`](src/game/scm_vm.cpp#L5562) | `IS_VAR_TEXT_LABEL_EQUAL_TO_TEXT_LABEL` | Unverified | Unverified |
| [`05AE`](src/game/scm_vm.cpp#L5562) | `IS_LVAR_TEXT_LABEL_EQUAL_TO_TEXT_LABEL` | Unverified | Unverified |
| [`05B0`](src/game/scm_vm.cpp#L5630) | `GET_2D_LINES_INTERSECT_POINT` | Unverified | Unverified |
| [`05BD`](src/game/scm_vm.cpp#L8299) | `TASK_TIRED` | Unverified | Unverified |
| [`05C3`](src/game/scm_vm.cpp#L8305) | `TASK_COWER` | Unverified | Unverified |
| [`05C4`](src/game/scm_vm.cpp#L8306) | `TASK_HANDS_UP` | Unverified | Unverified |
| [`05C5`](src/game/scm_vm.cpp#L8296) | `TASK_DUCK` | Unverified | Unverified |
| [`05C8`](src/game/scm_vm.cpp#L8305) | `TASK_SCRATCH_HEAD` | Unverified | Unverified |
| [`05CA`](src/game/scm_vm.cpp#L8323) | `TASK_ENTER_CAR_AS_PASSENGER` | Unverified | Unverified |
| [`05CD`](src/game/scm_vm.cpp#L8323) | `TASK_LEAVE_CAR` | Unverified | Unverified |
| [`05D4`](src/game/scm_vm.cpp#L8327) | `TASK_ACHIEVE_HEADING` | Unverified | Unverified |
| [`05E2`](src/game/scm_vm.cpp#L8329) | `TASK_KILL_CHAR_ON_FOOT` | Unverified | Unverified |
| [`05EC`](src/game/scm_vm.cpp#L8760) | `STOP_PLAYBACK_RECORDED_CAR` | Unverified | Unverified |
| [`05ED`](src/game/scm_vm.cpp#L8762) | `PAUSE_PLAYBACK_RECORDED_CAR` | Unverified | Unverified |
| [`05EE`](src/game/scm_vm.cpp#L8763) | `UNPAUSE_PLAYBACK_RECORDED_CAR` | Unverified | Unverified |
| [`05F6`](src/game/scm_vm.cpp#L8686) | `IS_CHAR_IN_ANGLED_AREA_2D` | Unverified | Unverified |
| [`05F7`](src/game/scm_vm.cpp#L8686) | `IS_CHAR_IN_ANGLED_AREA_ON_FOOT_2D` | Unverified | Unverified |
| [`05F8`](src/game/scm_vm.cpp#L8686) | `IS_CHAR_IN_ANGLED_AREA_IN_CAR_2D` | Unverified | Unverified |
| [`05F9`](src/game/scm_vm.cpp#L8687) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_2D` | Unverified | Unverified |
| [`05FA`](src/game/scm_vm.cpp#L8687) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_ON_FOOT_2D` | Unverified | Unverified |
| [`05FB`](src/game/scm_vm.cpp#L8687) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_IN_CAR_2D` | Unverified | Unverified |
| [`05FC`](src/game/scm_vm.cpp#L8688) | `IS_CHAR_IN_ANGLED_AREA_3D` | Unverified | Unverified |
| [`05FD`](src/game/scm_vm.cpp#L8688) | `IS_CHAR_IN_ANGLED_AREA_ON_FOOT_3D` | Unverified | Unverified |
| [`05FE`](src/game/scm_vm.cpp#L8688) | `IS_CHAR_IN_ANGLED_AREA_IN_CAR_3D` | Unverified | Unverified |
| [`05FF`](src/game/scm_vm.cpp#L8689) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_3D` | Unverified | Unverified |
| [`0600`](src/game/scm_vm.cpp#L8689) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_ON_FOOT_3D` | Unverified | Unverified |
| [`0601`](src/game/scm_vm.cpp#L8689) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_IN_CAR_3D` | Unverified | Unverified |
| [`0602`](src/game/scm_vm.cpp#L8494) | `IS_CHAR_IN_TAXI` | Unverified | Unverified |
| [`0604`](src/game/scm_vm.cpp#L5649) | `GET_HEADING_FROM_VECTOR_2D` | Unverified | Unverified |
| [`0607`](src/game/scm_vm.cpp#L6781) | `RELEASE_PATH_NODES` | Unverified | Unverified |
| [`060E`](src/game/scm_vm.cpp#L8759) | `IS_PLAYBACK_GOING_ON_FOR_CAR` | Unverified | Unverified |
| [`0615`](src/game/scm_vm.cpp#L10450) | `OPEN_SEQUENCE_TASK` | Unverified | Unverified |
| [`0616`](src/game/scm_vm.cpp#L10453) | `CLOSE_SEQUENCE_TASK` | Unverified | Unverified |
| [`061B`](src/game/scm_vm.cpp#L10461) | `CLEAR_SEQUENCE_TASK` | Unverified | Unverified |
| [`0623`](src/game/scm_vm.cpp#L11324) | `INCREMENT_INT_STAT` | Unverified | Unverified |
| [`0624`](src/game/scm_vm.cpp#L11340) | `INCREMENT_FLOAT_STAT` | Unverified | Unverified |
| [`0625`](src/game/scm_vm.cpp#L11326) | `DECREMENT_INT_STAT` | Unverified | Unverified |
| [`0626`](src/game/scm_vm.cpp#L11342) | `DECREMENT_FLOAT_STAT` | Unverified | Unverified |
| [`0627`](src/game/scm_vm.cpp#L11327) | `REGISTER_INT_STAT` | Unverified | Unverified |
| [`0628`](src/game/scm_vm.cpp#L11343) | `REGISTER_FLOAT_STAT` | Unverified | Unverified |
| [`0629`](src/game/scm_vm.cpp#L11276) | `SET_INT_STAT` | Unverified | Unverified |
| [`062A`](src/game/scm_vm.cpp#L11280) | `SET_FLOAT_STAT` | Unverified | Unverified |
| [`0632`](src/game/scm_vm.cpp#L9508) | `REMOVE_GROUP` | Unverified | Unverified |
| [`0643`](src/game/scm_vm.cpp#L10466) | `SET_SEQUENCE_TO_REPEAT` | Unverified | Unverified |
| [`0646`](src/game/scm_vm.cpp#L10484) | `GET_SEQUENCE_PROGRESS` | Unverified | Unverified |
| [`0647`](src/game/scm_vm.cpp#L8288) | `CLEAR_LOOK_AT` | Unverified | Unverified |
| [`0652`](src/game/scm_vm.cpp#L11356) | `GET_INT_STAT` | Unverified | Unverified |
| [`0653`](src/game/scm_vm.cpp#L11360) | `GET_FLOAT_STAT` | Unverified | Unverified |
| [`0656`](src/game/scm_vm.cpp#L5650) | `LIMIT_ANGLE` | Unverified | Unverified |
| [`065B`](src/game/scm_vm.cpp#L11207) | `GET_PICKUP_COORDINATES` | Unverified | Unverified |
| [`0665`](src/game/scm_vm.cpp#L8473) | `GET_CHAR_MODEL` | Unverified | Unverified |
| [`067F`](src/game/scm_vm.cpp#L9072) | `FORCE_CAR_LIGHTS` | Unverified | Unverified |
| [`0685`](src/game/scm_vm.cpp#L10284) | `IS_OBJECT_ATTACHED` | Unverified | Unverified |
| [`0686`](src/game/scm_vm.cpp#L10068) | `IS_VEHICLE_ATTACHED` | Unverified | Unverified |
| [`0687`](src/game/scm_vm.cpp#L8454) | `CLEAR_CHAR_TASKS` | Unverified | Unverified |
| [`068C`](src/game/scm_vm.cpp#L8098) | `IS_PLAYER_TARGETTING_ANYTHING` | Unverified | Unverified |
| [`068D`](src/game/scm_vm.cpp#L12151) | `GET_ACTIVE_CAMERA_COORDINATES` | Unverified | Unverified |
| [`068E`](src/game/scm_vm.cpp#L12152) | `GET_ACTIVE_CAMERA_POINT_AT` | Unverified | Unverified |
| [`06A2`](src/game/scm_vm.cpp#L8120) | `GET_CAR_SPEED_VECTOR` | Done | Unverified |
| [`06A3`](src/game/scm_vm.cpp#L8829) | `GET_CAR_MASS` | Done | Unverified |
| [`06AB`](src/game/scm_vm.cpp#L8187) | `HIDE_CHAR_WEAPON_FOR_SCRIPTED_CUTSCENE` | Unverified | Unverified |
| [`06AF`](src/game/scm_vm.cpp#L5794) | `DISABLE_PLAYER_SPRINT` | Unverified | Unverified |
| [`06B2`](src/game/scm_vm.cpp#L10217) | `DELETE_SEARCHLIGHT` | Unverified | Unverified |
| [`06B3`](src/game/scm_vm.cpp#L10218) | `DOES_SEARCHLIGHT_EXIST` | Unverified | Unverified |
| [`06B9`](src/game/scm_vm.cpp#L12265) | `HAS_CUTSCENE_LOADED` | Unverified | Unverified |
| [`06C3`](src/game/scm_vm.cpp#L5881) | `GET_NUMBER_OF_FIRES_IN_RANGE` | Unverified | Unverified |
| [`06C4`](src/game/scm_vm.cpp#L10138) | `ADD_BLIP_FOR_SEARCHLIGHT` | Unverified | Unverified |
| [`06C5`](src/game/scm_vm.cpp#L8761) | `SKIP_TO_END_AND_STOP_PLAYBACK_RECORDED_CAR` | Unverified | Unverified |
| [`06C9`](src/game/scm_vm.cpp#L9514) | `REMOVE_CHAR_FROM_GROUP` | Unverified | Unverified |
| [`06D1`](src/game/scm_vm.cpp#L5545) | `SET_VAR_TEXT_LABEL16` | Unverified | Unverified |
| [`06D2`](src/game/scm_vm.cpp#L5545) | `SET_LVAR_TEXT_LABEL16` | Unverified | Unverified |
| [`06D6`](src/game/scm_vm.cpp#L11258) | `DELETE_CHECKPOINT` | Unverified | Unverified |
| [`06D9`](src/game/scm_vm.cpp#L6925) | `DELETE_MISSION_TRAINS` | Unverified | Unverified |
| [`06DA`](src/game/scm_vm.cpp#L6926) | `MARK_MISSION_TRAINS_AS_NO_LONGER_NEEDED` | Unverified | Unverified |
| [`06DB`](src/game/scm_vm.cpp#L6424) | `DELETE_ALL_TRAINS` | Unverified | Unverified |
| [`06EC`](src/game/scm_vm.cpp#L6561) | `GET_NUM_AVAILABLE_PAINTJOBS` | Unverified | Unverified |
| [`06EE`](src/game/scm_vm.cpp#L9518) | `IS_GROUP_MEMBER` | Unverified | Unverified |
| [`06EF`](src/game/scm_vm.cpp#L9519) | `IS_GROUP_LEADER` | Unverified | Unverified |
| [`06F5`](src/game/scm_vm.cpp#L6076) | `GET_SCRIPT_FIRE_COORDS` | Unverified | Unverified |
| [`06FC`](src/game/scm_vm.cpp#L9755) | `DOES_CAR_HAVE_STUCK_CAR_CHECK` | Unverified | Unverified |
| [`0701`](src/game/scm_vm.cpp#L6195) | `SKIP_CUTSCENE_END` | Unverified | Unverified |
| [`0717`](src/game/scm_vm.cpp#L10619) | `START_SETTING_UP_CONVERSATION` | Unverified | Unverified |
| [`0719`](src/game/scm_vm.cpp#L10641) | `FINISH_SETTING_UP_CONVERSATION` | Unverified | Unverified |
| [`071A`](src/game/scm_vm.cpp#L10649) | `IS_CONVERSATION_AT_NODE` | Unverified | Unverified |
| [`071E`](src/game/scm_vm.cpp#L10392) | `GET_OBJECT_HEALTH` | Unverified | Unverified |
| [`071F`](src/game/scm_vm.cpp#L10359) | `SET_OBJECT_HEALTH` | Unverified | Unverified |
| [`0732`](src/game/scm_vm.cpp#L6576) | `SUPPRESS_CAR_MODEL` | Unverified | Unverified |
| [`0733`](src/game/scm_vm.cpp#L6577) | `DONT_SUPPRESS_CAR_MODEL` | Unverified | Unverified |
| [`0734`](src/game/scm_vm.cpp#L6581) | `DONT_SUPPRESS_ANY_CAR_MODELS` | Unverified | Unverified |
| [`0737`](src/game/scm_vm.cpp#L10510) | `IS_CHAR_HOLDING_OBJECT` | Unverified | Unverified |
| [`0750`](src/game/scm_vm.cpp#L10350) | `SET_OBJECT_VISIBLE` | Unverified | Unverified |
| [`075C`](src/game/scm_vm.cpp#L11559) | `DOES_BLIP_EXIST` | Done | Done |
| [`075F`](src/game/scm_vm.cpp#L11403) | `GET_NUMBER_OF_ITEMS_IN_SHOP` | Unverified | Unverified |
| [`0761`](src/game/scm_vm.cpp#L11423) | `GET_PRICE_OF_ITEM` | Unverified | Unverified |
| [`076A`](src/game/scm_vm.cpp#L9177) | `SET_ZONE_DEALER_STRENGTH` | Unverified | Unverified |
| [`076B`](src/game/scm_vm.cpp#L9177) | `GET_ZONE_DEALER_STRENGTH` | Unverified | Unverified |
| [`077E`](src/game/scm_vm.cpp#L9151) | `GET_AREA_VISIBLE` | Unverified | Unverified |
| [`0781`](src/game/scm_vm.cpp#L7321) | `GET_WEAPONTYPE_MODEL` | Unverified | Unverified |
| [`0782`](src/game/scm_vm.cpp#L7322) | `GET_WEAPONTYPE_SLOT` | Unverified | Unverified |
| [`0786`](src/game/scm_vm.cpp#L5882) | `GET_NUMBER_OF_FIRES_IN_AREA` | Unverified | Unverified |
| [`0789`](src/game/scm_vm.cpp#L10040) | `RELEASE_ENTITY_FROM_WINCH` | Unverified | Unverified |
| [`078C`](src/game/scm_vm.cpp#L11424) | `GET_NAME_OF_ITEM` | Unverified | Unverified |
| [`0792`](src/game/scm_vm.cpp#L8455) | `CLEAR_CHAR_TASKS_IMMEDIATELY` | Unverified | Unverified |
| [`0799`](src/game/scm_vm.cpp#L10041) | `RELEASE_ENTITY_FROM_ROPE_FOR_OBJECT` | Unverified | Unverified |
| [`079F`](src/game/scm_vm.cpp#L10026) | `PLAYER_LEFT_CRANE` | Unverified | Unverified |
| [`07A4`](src/game/scm_vm.cpp#L10484) | `GET_SEQUENCE_PROGRESS_RECURSIVE` | Unverified | Unverified |
| [`07AB`](src/game/scm_vm.cpp#L10184) | `IS_TRAILER_ATTACHED_TO_CAB` | Unverified | Unverified |
| [`07AC`](src/game/scm_vm.cpp#L10185) | `DETACH_TRAILER_FROM_CAB` | Unverified | Unverified |
| [`07AF`](src/game/scm_vm.cpp#L9430) | `GET_PLAYER_GROUP` | Unverified | Unverified |
| [`07B0`](src/game/scm_vm.cpp#L11459) | `GET_LOADED_SHOP` | Unverified | Unverified |
| [`07BD`](src/game/scm_vm.cpp#L6929) | `DELETE_MISSION_TRAIN` | Unverified | Unverified |
| [`07BE`](src/game/scm_vm.cpp#L6930) | `MARK_MISSION_TRAIN_AS_NO_LONGER_NEEDED` | Unverified | Unverified |
| [`07C1`](src/game/scm_vm.cpp#L8757) | `HAS_CAR_RECORDING_BEEN_LOADED` | Unverified | Unverified |
| [`07C3`](src/game/scm_vm.cpp#L9819) | `GET_OBJECT_QUATERNION` | Unverified | Unverified |
| [`07C4`](src/game/scm_vm.cpp#L9826) | `SET_OBJECT_QUATERNION` | Unverified | Unverified |
| [`07C5`](src/game/scm_vm.cpp#L8862) | `GET_VEHICLE_QUATERNION` | Unverified | Unverified |
| [`07C6`](src/game/scm_vm.cpp#L8863) | `SET_VEHICLE_QUATERNION` | Unverified | Unverified |
| [`07CC`](src/game/scm_vm.cpp#L5795) | `SET_PLAYER_ENTER_CAR_BUTTON` | Unverified | Unverified |
| [`07D0`](src/game/scm_vm.cpp#L7388) | `GET_CURRENT_DAY_OF_WEEK` | Unverified | Unverified |
| [`07D6`](src/game/scm_vm.cpp#L5470) | `IS_INT_LVAR_EQUAL_TO_INT_VAR` | Unverified | Unverified |
| [`07D7`](src/game/scm_vm.cpp#L5476) | `IS_FLOAT_LVAR_EQUAL_TO_FLOAT_VAR` | Unverified | Unverified |
| [`07F3`](src/game/scm_vm.cpp#L11247) | `SET_CHECKPOINT_COORDS` | Unverified | Unverified |
| [`07F6`](src/game/scm_vm.cpp#L9530) | `GET_GROUP_SIZE` | Unverified | Unverified |
| [`07FB`](src/game/scm_vm.cpp#L9311) | `SWITCH_ENTRY_EXIT` | Unverified | Unverified |
| [`07FD`](src/game/scm_vm.cpp#L9526) | `DOES_GROUP_EXIST` | Unverified | Unverified |
| [`0800`](src/game/scm_vm.cpp#L5817) | `IS_2PLAYER_GAME_GOING_ON` | Unverified | Unverified |
| [`0801`](src/game/scm_vm.cpp#L12153) | `GET_CAMERA_FOV` | Unverified | Unverified |
| [`0811`](src/game/scm_vm.cpp#L7740) | `GET_CAR_CHAR_IS_USING` | Unverified | Unverified |
| [`081E`](src/game/scm_vm.cpp#L9338) | `IS_THIS_MODEL_A_BOAT` | Unverified | Unverified |
| [`0825`](src/game/scm_vm.cpp#L6409) | `SET_HELI_BLADES_FULL_SPEED` | Unverified | Unverified |
| [`0826`](src/game/scm_vm.cpp#L11798) | `DISPLAY_HUD` | Unverified | Unverified |
| [`082A`](src/game/scm_vm.cpp#L5796) | `SET_PLAYER_DUCK_BUTTON` | Unverified | Unverified |
| [`0835`](src/game/scm_vm.cpp#L7387) | `GET_CURRENT_DATE` | Unverified | Unverified |
| [`0837`](src/game/scm_vm.cpp#L9859) | `IS_OBJECT_PLAYING_ANIM` | Unverified | Unverified |
| [`0839`](src/game/scm_vm.cpp#L9860) | `GET_OBJECT_ANIM_CURRENT_TIME` | Unverified | Unverified |
| [`083A`](src/game/scm_vm.cpp#L9861) | `SET_OBJECT_ANIM_CURRENT_TIME` | Unverified | Unverified |
| [`083F`](src/game/scm_vm.cpp#L8861) | `GET_CAR_UPRIGHT_VALUE` | Unverified | Unverified |
| [`0844`](src/game/scm_vm.cpp#L5555) | `IS_VAR_TEXT_LABEL_EMPTY` | Unverified | Unverified |
| [`0845`](src/game/scm_vm.cpp#L5555) | `IS_LVAR_TEXT_LABEL_EMPTY` | Unverified | Unverified |
| [`0846`](src/game/scm_vm.cpp#L5555) | `IS_VAR_TEXT_LABEL16_EMPTY` | Unverified | Unverified |
| [`0847`](src/game/scm_vm.cpp#L5555) | `IS_LVAR_TEXT_LABEL16_EMPTY` | Unverified | Unverified |
| [`0851`](src/game/scm_vm.cpp#L8160) | `DAMAGE_CHAR` | Done | Unverified |
| [`0871`](src/game/scm_vm.cpp#L5307) | `SWITCH_START` | Unverified | Unverified |
| [`0872`](src/game/scm_vm.cpp#L5308) | `SWITCH_CONTINUED` | Unverified | Unverified |
| [`0873`](src/game/scm_vm.cpp#L8758) | `REMOVE_CAR_RECORDING` | Unverified | Unverified |
| [`0874`](src/game/scm_vm.cpp#L9179) | `SET_ZONE_POPULATION_RACE` | Unverified | Unverified |
| [`087C`](src/game/scm_vm.cpp#L11393) | `CLEAR_LOADED_SHOP` | Unverified | Unverified |
| [`0881`](src/game/scm_vm.cpp#L5797) | `SET_PLAYER_FIRE_BUTTON` | Unverified | Unverified |
| [`088E`](src/game/scm_vm.cpp#L9116) | `SET_TIME_ONE_DAY_FORWARD` | Unverified | Unverified |
| [`0898`](src/game/scm_vm.cpp#L10029) | `ENABLE_CRANE_CONTROLS` | Unverified | Unverified |
| [`089C`](src/game/scm_vm.cpp#L10660) | `ENABLE_CONVERSATION` | Unverified | Unverified |
| [`08A9`](src/game/scm_vm.cpp#L11565) | `STREAM_SCRIPT` | Unverified | Unverified |
| [`08AB`](src/game/scm_vm.cpp#L11570) | `HAS_STREAMED_SCRIPT_LOADED` | Unverified | Unverified |
| [`08B4`](src/game/scm_vm.cpp#L5483) | `IS_GLOBAL_VAR_BIT_SET_CONST` | Unverified | Unverified |
| [`08B5`](src/game/scm_vm.cpp#L5483) | `IS_GLOBAL_VAR_BIT_SET_VAR` | Unverified | Unverified |
| [`08B6`](src/game/scm_vm.cpp#L5483) | `IS_GLOBAL_VAR_BIT_SET_LVAR` | Unverified | Unverified |
| [`08B7`](src/game/scm_vm.cpp#L5484) | `IS_LOCAL_VAR_BIT_SET_CONST` | Unverified | Unverified |
| [`08B8`](src/game/scm_vm.cpp#L5484) | `IS_LOCAL_VAR_BIT_SET_VAR` | Unverified | Unverified |
| [`08B9`](src/game/scm_vm.cpp#L5484) | `IS_LOCAL_VAR_BIT_SET_LVAR` | Unverified | Unverified |
| [`08BA`](src/game/scm_vm.cpp#L5491) | `SET_GLOBAL_VAR_BIT_CONST` | Unverified | Unverified |
| [`08BB`](src/game/scm_vm.cpp#L5491) | `SET_GLOBAL_VAR_BIT_VAR` | Unverified | Unverified |
| [`08BC`](src/game/scm_vm.cpp#L5491) | `SET_GLOBAL_VAR_BIT_LVAR` | Unverified | Unverified |
| [`08BD`](src/game/scm_vm.cpp#L5492) | `SET_LOCAL_VAR_BIT_CONST` | Unverified | Unverified |
| [`08BE`](src/game/scm_vm.cpp#L5492) | `SET_LOCAL_VAR_BIT_VAR` | Unverified | Unverified |
| [`08BF`](src/game/scm_vm.cpp#L5492) | `SET_LOCAL_VAR_BIT_LVAR` | Unverified | Unverified |
| [`08C0`](src/game/scm_vm.cpp#L5499) | `CLEAR_GLOBAL_VAR_BIT_CONST` | Unverified | Unverified |
| [`08C1`](src/game/scm_vm.cpp#L5499) | `CLEAR_GLOBAL_VAR_BIT_VAR` | Unverified | Unverified |
| [`08C2`](src/game/scm_vm.cpp#L5499) | `CLEAR_GLOBAL_VAR_BIT_LVAR` | Unverified | Unverified |
| [`08C3`](src/game/scm_vm.cpp#L5500) | `CLEAR_LOCAL_VAR_BIT_CONST` | Unverified | Unverified |
| [`08C4`](src/game/scm_vm.cpp#L5500) | `CLEAR_LOCAL_VAR_BIT_VAR` | Unverified | Unverified |
| [`08C5`](src/game/scm_vm.cpp#L5500) | `CLEAR_LOCAL_VAR_BIT_LVAR` | Unverified | Unverified |
| [`08C9`](src/game/scm_vm.cpp#L11374) | `REMOVE_PRICE_MODIFIER` | Unverified | Unverified |
| [`08D7`](src/game/scm_vm.cpp#L11483) | `GET_MENU_ITEM_SELECTED` | Unverified | Unverified |
| [`08D9`](src/game/scm_vm.cpp#L11528) | `ACTIVATE_MENU_ITEM` | Unverified | Unverified |
| [`08DA`](src/game/scm_vm.cpp#L11483) | `DELETE_MENU` | Unverified | Unverified |
| [`08DF`](src/game/scm_vm.cpp#L5224) | `SET_EXTRA_HOSPITAL_RESTART_POINT` | Unverified | Unverified |
| [`08E0`](src/game/scm_vm.cpp#L5225) | `SET_EXTRA_POLICE_STATION_RESTART_POINT` | Unverified | Unverified |
| [`08E3`](src/game/scm_vm.cpp#L8691) | `IS_OBJECT_IN_ANGLED_AREA_2D` | Unverified | Unverified |
| [`08E4`](src/game/scm_vm.cpp#L8691) | `IS_OBJECT_IN_ANGLED_AREA_3D` | Unverified | Unverified |
| [`08E7`](src/game/scm_vm.cpp#L9234) | `DISABLE_ALL_ENTRY_EXITS` | Unverified | Unverified |
| [`08E9`](src/game/scm_vm.cpp#L9910) | `SET_OBJECT_AS_STEALABLE` | Unverified | Unverified |
| [`08EC`](src/game/scm_vm.cpp#L8577) | `GET_VEHICLE_CLASS` | Unverified | Unverified |
| [`08ED`](src/game/scm_vm.cpp#L10667) | `CLEAR_CONVERSATION_FOR_CHAR` | Unverified | Unverified |
| [`08F9`](src/game/scm_vm.cpp#L5561) | `IS_VAR_TEXT_LABEL16_EQUAL_TO_TEXT_LABEL` | Unverified | Unverified |
| [`08FA`](src/game/scm_vm.cpp#L5561) | `IS_LVAR_TEXT_LABEL16_EQUAL_TO_TEXT_LABEL` | Unverified | Unverified |
| [`08FE`](src/game/scm_vm.cpp#L11028) | `IS_HELP_MESSAGE_BEING_DISPLAYED` | Unverified | Unverified |
| [`0900`](src/game/scm_vm.cpp#L10339) | `CLEAR_OBJECT_LAST_WEAPON_DAMAGE` | Unverified | Unverified |
| [`0901`](src/game/scm_vm.cpp#L5798) | `SET_PLAYER_JUMP_BUTTON` | Unverified | Unverified |
| [`090E`](src/game/scm_vm.cpp#L11528) | `SET_ACTIVE_MENU_ITEM` | Unverified | Unverified |
| [`090F`](src/game/scm_vm.cpp#L11743) | `MARK_STREAMED_SCRIPT_AS_NO_LONGER_NEEDED` | Unverified | Unverified |
| [`0910`](src/game/scm_vm.cpp#L11744) | `REMOVE_STREAMED_SCRIPT` | Unverified | Unverified |
| [`0913`](src/game/scm_vm.cpp#L11748) | `START_NEW_STREAMED_SCRIPT` | Unverified | Unverified |
| [`0915`](src/game/scm_vm.cpp#L7011) | `SET_WEATHER_TO_APPROPRIATE_TYPE_NOW` | Done | Done |
| [`0917`](src/game/scm_vm.cpp#L9591) | `SWITCH_AUDIO_ZONE` | Unverified | Unverified |
| [`0918`](src/game/scm_vm.cpp#L9777) | `SET_CAR_ENGINE_ON` | Done | Unverified |
| [`0919`](src/game/scm_vm.cpp#L9073) | `SET_CAR_LIGHTS_ON` | Unverified | Unverified |
| [`0925`](src/game/scm_vm.cpp#L12129) | `CAMERA_RESET_NEW_SCRIPTABLES` | Unverified | Unverified |
| [`0926`](src/game/scm_vm.cpp#L11758) | `GET_NUMBER_OF_INSTANCES_OF_STREAMED_SCRIPT` | Unverified | Unverified |
| [`092B`](src/game/scm_vm.cpp#L9538) | `GET_GROUP_MEMBER` | Unverified | Unverified |
| [`092F`](src/game/scm_vm.cpp#L12132) | `CAMERA_PERSIST_TRACK` | Unverified | Unverified |
| [`0930`](src/game/scm_vm.cpp#L12133) | `CAMERA_PERSIST_POS` | Unverified | Unverified |
| [`0931`](src/game/scm_vm.cpp#L12134) | `CAMERA_PERSIST_FOV` | Unverified | Unverified |
| [`0933`](src/game/scm_vm.cpp#L12140) | `CAMERA_IS_VECTOR_MOVE_RUNNING` | Unverified | Unverified |
| [`0934`](src/game/scm_vm.cpp#L12141) | `CAMERA_IS_VECTOR_TRACK_RUNNING` | Unverified | Unverified |
| [`093A`](src/game/scm_vm.cpp#L8943) | `SET_GARAGE_RESPRAY_FREE` | Unverified | Unverified |
| [`0945`](src/game/scm_vm.cpp#L8115) | `GET_PLAYER_MAX_ARMOUR` | Unverified | Unverified |
| [`0949`](src/game/scm_vm.cpp#L10729) | `ATTACH_MISSION_AUDIO_TO_CHAR` | Unverified | Unverified |
| [`094A`](src/game/scm_vm.cpp#L11189) | `UPDATE_PICKUP_MONEY_PER_DAY` | Unverified | Unverified |
| [`094B`](src/game/scm_vm.cpp#L9219) | `GET_NAME_OF_ENTRY_EXIT_CHAR_USED` | Unverified | Unverified |
| [`0951`](src/game/scm_vm.cpp#L11986) | `CLEAR_SKIP` | Unverified | Unverified |
| [`0955`](src/game/scm_vm.cpp#L12252) | `STOP_BEAT_TRACK` | Unverified | Unverified |
| [`095B`](src/game/scm_vm.cpp#L11100) | `HAS_OBJECT_BEEN_UPROOTED` | Unverified | Unverified |
| [`0967`](src/game/scm_vm.cpp#L8007) | `START_CHAR_FACIAL_TALK` | Unverified | Unverified |
| [`0968`](src/game/scm_vm.cpp#L8008) | `STOP_CHAR_FACIAL_TALK` | Unverified | Unverified |
| [`0969`](src/game/scm_vm.cpp#L8578) | `IS_BIG_VEHICLE` | Unverified | Unverified |
| [`096D`](src/game/scm_vm.cpp#L10195) | `GET_CURRENT_CAR_MOD` | Unverified | Unverified |
| [`096E`](src/game/scm_vm.cpp#L8579) | `IS_CAR_LOW_RIDER` | Unverified | Unverified |
| [`096F`](src/game/scm_vm.cpp#L8580) | `IS_CAR_STREET_RACER` | Unverified | Unverified |
| [`0973`](src/game/scm_vm.cpp#L6075) | `DOES_SCRIPT_FIRE_EXIST` | Unverified | Unverified |
| [`0976`](src/game/scm_vm.cpp#L6159) | `KILL_FX_SYSTEM_NOW` | Unverified | Unverified |
| [`097C`](src/game/scm_vm.cpp#L10730) | `ATTACH_MISSION_AUDIO_TO_OBJECT` | Unverified | Unverified |
| [`097D`](src/game/scm_vm.cpp#L9003) | `GET_NUM_CAR_COLOURS` | Unverified | Unverified |
| [`098B`](src/game/scm_vm.cpp#L5516) | `STRING_CAT16` | Unverified | Unverified |
| [`098C`](src/game/scm_vm.cpp#L5517) | `STRING_CAT8` | Unverified | Unverified |
| [`0991`](src/game/scm_vm.cpp#L12255) | `PAUSE_CURRENT_BEAT_TRACK` | Unverified | Unverified |
| [`0992`](src/game/scm_vm.cpp#L5799) | `SET_PLAYER_CYCLE_WEAPON_BUTTON` | Unverified | Unverified |
| [`0995`](src/game/scm_vm.cpp#L6992) | `UNMARK_ALL_ROAD_NODES_AS_DONT_WANDER` | Unverified | Unverified |
| [`0998`](src/game/scm_vm.cpp#L11306) | `AWARD_PLAYER_MISSION_RESPECT` | Unverified | Unverified |
| [`099D`](src/game/scm_vm.cpp#L7061) | `IS_NIGHT_VISION_ACTIVE` | Unverified | Unverified |
| [`099E`](src/game/scm_vm.cpp#L7304) | `SET_CREATE_RANDOM_COPS` | Unverified | Unverified |
| [`09A9`](src/game/scm_vm.cpp#L5116) | `GET_HASH_KEY` | Unverified | Unverified |
| [`09AC`](src/game/scm_vm.cpp#L12322) | `HIDE_ALL_FRONTEND_BLIPS` | Unverified | Unverified |
| [`09AE`](src/game/scm_vm.cpp#L8495) | `IS_CHAR_IN_ANY_TRAIN` | Unverified | Unverified |
| [`09B0`](src/game/scm_vm.cpp#L6467) | `SET_VEHICLE_IS_CONSIDERED_BY_PLAYER` | Unverified | Unverified |
| [`09B3`](src/game/scm_vm.cpp#L9085) | `GET_CAR_DOOR_LOCK_STATUS` | Unverified | Unverified |
| [`09B9`](src/game/scm_vm.cpp#L11799) | `DISPLAY_CAR_NAMES` | Unverified | Unverified |
| [`09BA`](src/game/scm_vm.cpp#L11800) | `DISPLAY_ZONE_NAMES` | Unverified | Unverified |
| [`09BD`](src/game/scm_vm.cpp#L11013) | `SET_MINIGAME_IN_PROGRESS` | Unverified | Unverified |
| [`09BE`](src/game/scm_vm.cpp#L11022) | `IS_MINIGAME_IN_PROGRESS` | Unverified | Unverified |
| [`09C2`](src/game/scm_vm.cpp#L8071) | `FAIL_KILL_FRENZY` | Unverified | Unverified |
| [`09C8`](src/game/scm_vm.cpp#L10671) | `ARE_SUBTITLES_SWITCHED_ON` | Unverified | Unverified |
| [`09CC`](src/game/scm_vm.cpp#L9318) | `DOES_OBJECT_HAVE_THIS_MODEL` | Unverified | Unverified |
| [`09D0`](src/game/scm_vm.cpp#L8808) | `IS_VEHICLE_ON_ALL_WHEELS` | Partial | Done |
| [`09D1`](src/game/scm_vm.cpp#L8812) | `DOES_PICKUP_EXIST` | Unverified | Unverified |
| [`09DE`](src/game/scm_vm.cpp#L6207) | `IS_CHAR_GETTING_IN_TO_A_CAR` | Unverified | Unverified |
| [`09E1`](src/game/scm_vm.cpp#L8572) | `GET_CAR_MODEL_VALUE` | Unverified | Unverified |
| [`09E3`](src/game/scm_vm.cpp#L6933) | `FIND_TRAIN_DIRECTION` | Unverified | Unverified |
| [`09E7`](src/game/scm_vm.cpp#L6208) | `IS_PLAYER_CONTROL_ON` | Unverified | Unverified |
| [`09E8`](src/game/scm_vm.cpp#L9210) | `GET_CHAR_AREA_VISIBLE` | Unverified | Unverified |
| [`09F0`](src/game/scm_vm.cpp#L7067) | `RESET_VEHICLE_CAMERA_TWEAK` | Unverified | Unverified |
| [`09FA`](src/game/scm_vm.cpp#L8633) | `HAS_GAME_JUST_RETURNED_FROM_FRONTEND` | Unverified | Unverified |
| [`09FB`](src/game/scm_vm.cpp#L7436) | `GET_CURRENT_LANGUAGE` | Unverified | Unverified |
| [`0A0C`](src/game/scm_vm.cpp#L8099) | `IS_PLAYER_USING_JETPACK` | Unverified | Unverified |
| [`0A0E`](src/game/scm_vm.cpp#L11000) | `CLEAR_THIS_PRINT_BIG_NOW` | Unverified | Unverified |
| [`0A0F`](src/game/scm_vm.cpp#L7437) | `HAS_LANGUAGE_CHANGED` | Unverified | Unverified |
| [`0A10`](src/game/scm_vm.cpp#L11325) | `INCREMENT_INT_STAT_NO_MESSAGE` | Unverified | Unverified |
| [`0A14`](src/game/scm_vm.cpp#L8979) | `SET_NO_RESPRAYS` | Unverified | Unverified |
| [`0A15`](src/game/scm_vm.cpp#L8998) | `HAS_CAR_BEEN_RESPRAYED` | Unverified | Unverified |
| [`0A16`](src/game/scm_vm.cpp#L10731) | `ATTACH_MISSION_AUDIO_TO_CAR` | Unverified | Unverified |
| [`0A19`](src/game/scm_vm.cpp#L7510) | `SET_AREA_NAME` | Unverified | Unverified |
| [`0A1F`](src/game/scm_vm.cpp#L11341) | `INCREMENT_FLOAT_STAT_NO_MESSAGE` | Unverified | Unverified |
| [`0A29`](src/game/scm_vm.cpp#L6209) | `IS_PLAYER_CLIMBING` | Unverified | Unverified |
| [`0A2A`](src/game/scm_vm.cpp#L10989) | `IS_THIS_HELP_MESSAGE_BEING_DISPLAYED` | Unverified | Unverified |
| [`0A2B`](src/game/scm_vm.cpp#L8647) | `IS_WIDESCREEN_ON_IN_OPTIONS` | Unverified | Unverified |
| [`0A32`](src/game/scm_vm.cpp#L6265) | `IS_CHAR_ATTACHED_TO_ANY_CAR` | Unverified | Unverified |
| [`0A33`](src/game/scm_vm.cpp#L6265) | `STORE_CAR_CHAR_IS_ATTACHED_TO_NO_SAVE` | Unverified | Unverified |
| [`0A36`](src/game/scm_vm.cpp#L11989) | `IS_SKIP_WAITING_FOR_SCRIPT_TO_FADE_IN` | Unverified | Unverified |
| [`0A37`](src/game/scm_vm.cpp#L9090) | `FORCE_ALL_VEHICLE_LIGHTS_OFF` | Unverified | Unverified |
| [`0A39`](src/game/scm_vm.cpp#L7064) | `GET_PLAYER_IN_CAR_CAMERA_MODE` | Unverified | Unverified |
| [`0A3B`](src/game/scm_vm.cpp#L8089) | `CLEAR_LAST_BUILDING_MODEL_SHOT_BY_PLAYER` | Unverified | Unverified |
| [`0A3F`](src/game/scm_vm.cpp#L5708) | `SET_SCRIPT_COOP_GAME` | Unverified | Unverified |
| [`0A44`](src/game/scm_vm.cpp#L11014) | `DISPLAY_NON_MINIGAME_HELP_MESSAGES` | Unverified | Unverified |
| [`0A47`](src/game/scm_vm.cpp#L10642) | `FINISH_SETTING_UP_CONVERSATION_NO_SUBTITLES` | Unverified | Unverified |
| [`0A49`](src/game/scm_vm.cpp#L7402) | `IS_XBOX_VERSION` | Unverified | Unverified |
| [`0A4C`](src/game/scm_vm.cpp#L5113) | `IS_MOUSE_USING_VERTICAL_INVERSION` | Unverified | Unverified |
| [`0A4D`](src/game/scm_vm.cpp#L7404) | `IS_JAPANESE_VERSION` | Unverified | Unverified |
| [`0A4E`](src/game/scm_vm.cpp#L5083) | `DO_DEBUG_STUFF` | Unverified | Unverified |

## Stock no-ops

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05B6`](src/game/scm_vm.cpp#L5509) | `SAVE_STRING_TO_DEBUG_FILE` | N/A | N/A |
| [`06CF`](src/game/scm_vm.cpp#L7500) | `DISPLAY_TIMER_BARS` | N/A | N/A |
| [`08AA`](src/game/scm_vm.cpp#L11566) | `STREAM_SCRIPT_INTERNAL` | N/A | N/A |
| [`0914`](src/game/scm_vm.cpp#L11755) | `REGISTER_STREAMED_SCRIPT_INTERNAL` | N/A | N/A |
| `0052` | `LINE` | N/A | N/A |
| `010C` | `GIVE_REMOTE_CONTROLLED_CAR_TO_PLAYER` | N/A | N/A |
| `0150` | `DISPLAY_ONSCREEN_COUNTER` | N/A | N/A |
| `0162` | `ADD_BLIP_FOR_CHAR_OLD` | N/A | N/A |
| `0166` | `DIM_BLIP` | N/A | N/A |
| `0181` | `DECLARE_MISSION_FLAG_FOR_CONTACT` | N/A | N/A |
| `0189` | `ADD_BLIP_FOR_CONTACT_POINT` | N/A | N/A |
| `018D` | `ADD_CONTINUOUS_SOUND` | N/A | N/A |
| `018E` | `REMOVE_SOUND` | N/A | N/A |
| `021C` | `IS_CAR_IN_MISSION_GARAGE` | N/A | N/A |
| `0231` | `SET_SCRIPT_POLICE_HELI_TO_CHASE_CHAR` | N/A | N/A |
| `0235` | `SET_GANG_PED_MODELS` | N/A | N/A |
| `0236` | `SET_GANG_CAR_MODEL` | N/A | N/A |
| `0250` | `DRAW_LIGHT` | N/A | N/A |
| `02A4` | `ADD_SPRITE_BLIP_FOR_CAR` | N/A | N/A |
| `02A5` | `ADD_SPRITE_BLIP_FOR_CHAR` | N/A | N/A |
| `02E5` | `CREATE_CUTSCENE_OBJECT` | N/A | N/A |
| `02E6` | `SET_CUTSCENE_ANIM` | N/A | N/A |
| `02EC` | `CREATE_COLLECTABLE1` | N/A | N/A |
| `02F3` | `LOAD_SPECIAL_MODEL` | N/A | N/A |
| `0319` | `SET_CHAR_RUNNING` | N/A | N/A |
| `0329` | `HAS_RESPRAY_HAPPENED` | N/A | N/A |
| `032C` | `SET_CAR_RAM_CAR` | N/A | N/A |
| `037E` | `IS_SNIPER_BULLET_IN_AREA` | N/A | N/A |
| `0383` | `IS_ICECREAM_JINGLE_ON` | N/A | N/A |
| `03A7` | `SAVE_INT_TO_DEBUG_FILE` | N/A | N/A |
| `03A8` | `SAVE_FLOAT_TO_DEBUG_FILE` | N/A | N/A |
| `03A9` | `SAVE_NEWLINE_TO_DEBUG_FILE` | N/A | N/A |
| `03AA` | `POLICE_RADIO_MESSAGE` | N/A | N/A |
| `03AD` | `SWITCH_RUBBISH` | N/A | N/A |
| `03D4` | `HAS_IMPORT_GARAGE_SLOT_BEEN_FILLED` | N/A | N/A |
| `03DA` | `NO_SPECIAL_CAMERA_FOR_THIS_GARAGE` | N/A | N/A |
| `03DF` | `FORCE_RANDOM_PED_TYPE` | N/A | N/A |
| `03E1` | `GET_COLLECTABLE1S_COLLECTED` | N/A | N/A |
| `03E8` | `FLASH_RADAR_BLIP` | N/A | N/A |
| `03EA` | `SET_GENERATE_CARS_AROUND_CAMERA` | N/A | N/A |
| `0409` | `BLOW_UP_RC_BUGGY` | N/A | N/A |
| `040B` | `IS_FRENCH_GAME` | N/A | N/A |
| `0416` | `LOAD_AND_LAUNCH_MISSION` | N/A | N/A |
| `042F` | `REGISTER_HIGHEST_SCORE` | N/A | N/A |
| `043E` | `SET_PLAYER_HOOKER` | N/A | N/A |
| `043F` | `PLAY_END_OF_GAME_TUNE` | N/A | N/A |
| `0440` | `STOP_END_OF_GAME_TUNE` | N/A | N/A |
| `044D` | `LOAD_SPLASH_SCREEN` | N/A | N/A |
| `0450` | `SET_JAMES_CAR_ON_PATH_TO_PLAYER` | N/A | N/A |
| `0451` | `LOAD_END_OF_GAME_TUNE` | N/A | N/A |
| `045D` | `GET_CLOSEST_OBJECT_OF_TYPE` | N/A | N/A |
| `0469` | `GET_RANDOM_COP_IN_AREA` | N/A | N/A |
| `0481` | `SET_ENTER_CAR_RANGE_MULTIPLIER` | N/A | N/A |
| `0482` | `SET_THREAT_REACTION_RANGE_MULTIPLIER` | N/A | N/A |
| `0493` | `SET_TANK_DETONATE_CARS` | N/A | N/A |
| `049C` | `INITIALISE_OBJECT_PATH` | N/A | N/A |
| `049E` | `SET_OBJECT_PATH_SPEED` | N/A | N/A |
| `049F` | `SET_OBJECT_PATH_POSITION` | N/A | N/A |
| `04A1` | `CLEAR_OBJECT_PATH` | N/A | N/A |
| `04BC` | `SET_CUTSCENE_ANIM_TO_LOOP` | N/A | N/A |
| `04BE` | `RESET_HAVOC_CAUSED_BY_PLAYER` | N/A | N/A |
| `04BF` | `GET_HAVOC_CAUSED_BY_PLAYER` | N/A | N/A |
| `04C7` | `SWITCH_SECURITY_CAMERA` | N/A | N/A |
| `04E2` | `SHUT_PLAYER_UP` | N/A | N/A |
| `04F5` | `SET_CHAR_AS_PLAYER_FRIEND` | N/A | N/A |
| `0507` | `SWITCH_LIFT_CAMERA` | N/A | N/A |
| `050B` | `POP_CAR_BOOT_USING_PHYSICS` | N/A | N/A |
| `0515` | `LOAD_AND_LAUNCH_MISSION_EXCLUSIVE` | N/A | N/A |
| `0521` | `IS_CHAR_DROWNING_IN_WATER` | N/A | N/A |
| `0522` | `DISABLE_CUTSCENE_SHADOWS` | N/A | N/A |
| `0523` | `HAS_GLASS_BEEN_SHATTERED_NEARBY` | N/A | N/A |
| `0524` | `ATTACH_CUTSCENE_OBJECT_TO_BONE` | N/A | N/A |
| `0525` | `ATTACH_CUTSCENE_OBJECT_TO_COMPONENT` | N/A | N/A |
| `0540` | `SET_PLAYER_AUTO_AIM` | N/A | N/A |
| `0545` | `REMOVE_EVERYTHING_FOR_HUGE_CUTSCENE` | N/A | N/A |
| `0548` | `CHECK_FOR_PED_MODEL_AROUND_PLAYER` | N/A | N/A |
| `054B` | `ATTACH_CUTSCENE_OBJECT_TO_VEHICLE` | N/A | N/A |
| `054D` | `SET_TONIGHTS_EVENT` | N/A | N/A |
| `0551` | `SET_PLAYER_HAS_MET_DEBBIE_HARRY` | N/A | N/A |
| `0552` | `SET_RIOT_INTENSITY` | N/A | N/A |
| `0556` | `SET_UP_TAXI_SHORTCUT` | N/A | N/A |
| `0557` | `CLEAR_TAXI_SHORTCUT` | N/A | N/A |
| `055B` | `CREATE_CLOTHES_PICKUP` | N/A | N/A |
| `0569` | `LOAD_UNCOMPRESSED_ANIM` | N/A | N/A |
| `057B` | `WANTED_STARS_ARE_FLASHING` | N/A | N/A |
| `057D` | `PLAY_ANNOUNCEMENT` | N/A | N/A |
| `057F` | `GET_BUS_FARES_COLLECTED_BY_PLAYER` | N/A | N/A |
| `0585` | `IS_IN_CAR_FIRE_BUTTON_PRESSED` | N/A | N/A |
| `058D` | `SET_SHORTCUT_PICKUP_POINT` | N/A | N/A |
| `058E` | `SET_SHORTCUT_DROPOFF_POINT_FOR_MISSION` | N/A | N/A |
| `0591` | `UNLOCK_ALL_CAR_DOORS_IN_AREA` | N/A | N/A |
| `0592` | `SET_GANG_ATTACK_PLAYER_WITH_COPS` | N/A | N/A |
| `0596` | `IS_PLAYER_IN_SHORTCUT_TAXI` | N/A | N/A |
| `059B` | `DISARM_CAR_BOMB` | N/A | N/A |
| `05B1` | `IS_2D_POINT_IN_TRIANGLE` | N/A | N/A |
| `05B2` | `IS_2D_POINT_IN_RECTANGLE_ON_LEFT_SIDE_OF_LINE` | N/A | N/A |
| `05B3` | `IS_2D_POINT_ON_LEFT_SIDE_OF_2D_LINE` | N/A | N/A |
| `05B5` | `APPLY_COLLISION_ON_OBJECT` | N/A | N/A |
| `05B7` | `TASK_PLAYER_ON_FOOT` | N/A | N/A |
| `05B8` | `TASK_PLAYER_IN_CAR` | N/A | N/A |
| `05C6` | `TASK_DETONATE` | N/A | N/A |
| `05CC` | `TASK_STEAL_CAR` | N/A | N/A |
| `05CE` | `TASK_LEAVE_CAR_AND_DIE` | N/A | N/A |
| `05D0` | `TASK_CAR_DRIVE` | N/A | N/A |
| `05D5` | `SET_CHAR_IN_DISGUISE` | N/A | N/A |
| `05DF` | `TASK_WANDER_COP` | N/A | N/A |
| `05E0` | `TASK_WANDER_CRIMINAL` | N/A | N/A |
| `05E1` | `TASK_FOLLOW_LEADER_IN_FORMATION` | N/A | N/A |
| `05E3` | `START_ADDING_STUNT_POINTS` | N/A | N/A |
| `05E4` | `ADD_STUNT_POINT` | N/A | N/A |
| `05E5` | `START_PLAYING_STUNT` | N/A | N/A |
| `05E6` | `HAS_STUNT_ENDED` | N/A | N/A |
| `05E7` | `HAS_STUNT_FAILED` | N/A | N/A |
| `05E8` | `START_RECORDING_STUNT` | N/A | N/A |
| `05E9` | `START_RECORDING_CAR` | N/A | N/A |
| `05EA` | `STOP_RECORDING_CARS` | N/A | N/A |
| `05EF` | `SET_CAR_PROTECT_CAR_REAR` | N/A | N/A |
| `05F0` | `SET_CAR_PROTECT_CAR_FRONT` | N/A | N/A |
| `0608` | `HAVE_PATH_NODES_BEEN_LOADED` | N/A | N/A |
| `0609` | `LOAD_ALL_PATH_NODES_FOR_DEBUG` | N/A | N/A |
| `060C` | `CLEAR_ALL_DECISION_MAKERS` | N/A | N/A |
| `0610` | `SET_HEARING_RANGE` | N/A | N/A |
| `0617` | `SCRIPT_EVENT` | N/A | N/A |
| `061C` | `CLEAR_ALL_SEQUENCE_TASKS` | N/A | N/A |
| `061F` | `CLEAR_ALL_ATTRACTORS` | N/A | N/A |
| `0620` | `TASK_PLAY_ANIM_FOR_TIME` | N/A | N/A |
| `062B` | `GET_ATTEMPTS_FOR_THIS_MISSION` | N/A | N/A |
| `062C` | `REGISTER_THIS_MISSION_HAS_BEEN_ATTEMPTED` | N/A | N/A |
| `062D` | `REGISTER_THIS_MISSION_HAS_BEEN_PASSED` | N/A | N/A |
| `0636` | `TASK_SIDE_STEP_AND_SHOOT` | N/A | N/A |
| `064A` | `ADD_PEDMODEL_AS_ATTRACTOR_USER` | N/A | N/A |
| `064D` | `PAUSE_FX_SYSTEM` | N/A | N/A |
| `0651` | `CREATE_FX_SYSTEM_WITH_DIRECTION` | N/A | N/A |
| `0659` | `SET_ATTRACTOR_PAIR` | N/A | N/A |
| `065A` | `PLACE_CHAR_AT_ATTRACTOR` | N/A | N/A |
| `065D` | `VIEW_INTEGER_VARIABLE` | N/A | N/A |
| `065E` | `VIEW_FLOAT_VARIABLE` | N/A | N/A |
| `065F` | `WATCH_INTEGER_VARIABLE` | N/A | N/A |
| `0660` | `WATCH_FLOAT_VARIABLE` | N/A | N/A |
| `0661` | `BREAKPOINT` | N/A | N/A |
| `0662` | `WRITE_DEBUG` | N/A | N/A |
| `0663` | `WRITE_DEBUG_WITH_INT` | N/A | N/A |
| `0664` | `WRITE_DEBUG_WITH_FLOAT` | N/A | N/A |
| `0666` | `IS_CHAR_TOUCHING_ANY_OBJECT` | N/A | N/A |
| `066F` | `ADD_QUEUED_DIALOGUE` | N/A | N/A |
| `0670` | `IS_DIALOGUE_FINISHED` | N/A | N/A |
| `0671` | `IS_DIALOGUE_PLAYING` | N/A | N/A |
| `0675` | `CREATE_PED_GENERATOR_AT_ATTRACTOR` | N/A | N/A |
| `0678` | `GET_CHAR_AT_SCRIPTED_ATTRACTOR` | N/A | N/A |
| `068F` | `GET_CLOSEST_BUYABLE_OBJECT_TO_PLAYER` | N/A | N/A |
| `069C` | `ATTACH_CAMERA_TO_OBJECT` | N/A | N/A |
| `069D` | `ATTACH_CAMERA_TO_OBJECT_LOOK_AT_VEHICLE` | N/A | N/A |
| `069E` | `ATTACH_CAMERA_TO_OBJECT_LOOK_AT_CHAR` | N/A | N/A |
| `069F` | `ATTACH_CAMERA_TO_OBJECT_LOOK_AT_OBJECT` | N/A | N/A |
| `06A0` | `ATTACH_CAMERA_TO_CHAR_LOOK_AT_OBJECT` | N/A | N/A |
| `06A1` | `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_OBJECT` | N/A | N/A |
| `06A4` | `TASK_KILL_THREATS_ON_FOOT_WHILE_DUCKING` | N/A | N/A |
| `06A6` | `TASK_PLAY_ANIM_WITH_VELOCITY_EXTRACTION` | N/A | N/A |
| `06AA` | `IS_RECORDING_GOING_ON_FOR_CAR` | N/A | N/A |
| `06C6` | `TASK_OPEN_DRIVER_DOOR` | N/A | N/A |
| `06CB` | `SET_VEHICLE_RECORDS_COLLISIONS` | N/A | N/A |
| `06CE` | `GET_CAR_LAST_ROUTE_COORDS` | N/A | N/A |
| `06F4` | `CREATE_SCRIPT_GANG_ROADBLOCK` | N/A | N/A |
| `06F6` | `CLEAR_TWO_PLAYER_CAMERA_MODE` | N/A | N/A |
| `06F7` | `SET_PLAYER_PASSENGER_CAN_SHOOT` | N/A | N/A |
| `06F9` | `GET_HEIGHT_OF_CAR_WHEELS_FROM_GROUND` | N/A | N/A |
| `06FB` | `SWITCH_PLAYER_CROSSHAIR` | N/A | N/A |
| `06FE` | `GET_CAR_VALUE` | N/A | N/A |
| `0700` | `SKIP_CUTSCENE_START` | N/A | N/A |
| `0711` | `ALLOCATE_SCRIPT_TO_PED_GENERATOR` | N/A | N/A |
| `0712` | `ALLOCATE_SCRIPT_TO_RANDOM_PED` | N/A | N/A |
| `0718` | `SET_UP_CONVERSATION_NODE` | N/A | N/A |
| `071B` | `CLEAR_ALL_CONVERSATIONS` | N/A | N/A |
| `071C` | `GET_CHAR_LIGHTING` | N/A | N/A |
| `071D` | `SET_CLOSEST_OBJECT_OF_TYPE_RENDER_SCORCHED` | N/A | N/A |
| `0720` | `GET_VEHICLE_WHEEL_UPGRADE_CLASS` | N/A | N/A |
| `0721` | `GET_NUM_WHEELS_IN_UPGRADE_CLASS` | N/A | N/A |
| `0722` | `GET_WHEEL_IN_UPGRADE_CLASS` | N/A | N/A |
| `0725` | `HELI_FLY_IN_DIRECTION` | N/A | N/A |
| `0728` | `SET_UP_CONVERSATION_END_NODE` | N/A | N/A |
| `0735` | `IS_PS2_KEYBOARD_KEY_PRESSED` | N/A | N/A |
| `0736` | `IS_PS2_KEYBOARD_KEY_JUST_PRESSED` | N/A | N/A |
| `0738` | `SET_ZONE_RADAR_COLOURS` | N/A | N/A |
| `0739` | `GIVE_LOWRIDER_SUSPENSION_TO_CAR` | N/A | N/A |
| `073A` | `DOES_CAR_HAVE_LOWRIDER_SUSPENSION` | N/A | N/A |
| `073D` | `GET_RANDOM_CAR_IN_SPHERE` | N/A | N/A |
| `0740` | `GET_COORDS_OF_CLOSEST_COLLECTABLE1` | N/A | N/A |
| `0744` | `GET_STAT_CHANGE_AMOUNT` | N/A | N/A |
| `0748` | `CLEAR_ALL_RELATIONSHIPS` | N/A | N/A |
| `0752` | `STOP_RECORDING_CAR` | N/A | N/A |
| `0758` | `SET_CHAR_SPECIAL_EVENT` | N/A | N/A |
| `0759` | `SET_ATTRACTOR_AS_COVER_NODE` | N/A | N/A |
| `0764` | `IS_SEARCHLIGHT_IN_ANGLED_AREA_2D` | N/A | N/A |
| `0765` | `IS_SEARCHLIGHT_IN_ANGLED_AREA_3D` | N/A | N/A |
| `0766` | `SWITCH_SEARCHLIGHT_BULB` | N/A | N/A |
| `076E` | `SET_NO_POLICE_DURING_LA_RIOTS` | N/A | N/A |
| `0773` | `CLEAR_HELP_WITH_THIS_LABEL` | N/A | N/A |
| `0774` | `IS_SEARCHLIGHT_BULB_ON` | N/A | N/A |
| `0775` | `CREATE_OIL_PUDDLE` | N/A | N/A |
| `0779` | `TASK_OPEN_PASSENGER_DOOR` | N/A | N/A |
| `077F` | `ADD_INT_TO_VAR_CONSOLE` | N/A | N/A |
| `0785` | `GIVE_PLAYER_TATTOO` | N/A | N/A |
| `0787` | `SET_CHAR_TYRES_CAN_BE_BURST` | N/A | N/A |
| `078D` | `ADD_FLOAT_TO_VAR_CONSOLE` | N/A | N/A |
| `078E` | `TASK_DRAG_CHAR_FROM_CAR` | N/A | N/A |
| `0791` | `BUY_TATTOO` | N/A | N/A |
| `0795` | `DELETE_WINCH_FOR_HELI` | N/A | N/A |
| `079A` | `ATTACH_CAR_TO_ROPE_FOR_OBJECT` | N/A | N/A |
| `079B` | `ATTACH_CHAR_TO_ROPE_FOR_OBJECT` | N/A | N/A |
| `079C` | `ATTACH_OBJECT_TO_ROPE_FOR_OBJECT` | N/A | N/A |
| `07A2` | `SET_NEXT_EVENT_RESPONSE_SEQUENCE` | N/A | N/A |
| `07AA` | `GET_SEARCHLIGHT_COORDS` | N/A | N/A |
| `07AD` | `GET_TRAILER_ATTACHED_TO_CAB` | N/A | N/A |
| `07AE` | `GET_CAB_ATTACHED_TO_TRAILER` | N/A | N/A |
| `07B2` | `SET_BEAT_ZONE_SIZE` | N/A | N/A |
| `07B5` | `DISPLAY_TWO_ONSCREEN_COUNTERS` | N/A | N/A |
| `07B6` | `DISPLAY_TWO_ONSCREEN_COUNTERS_WITH_STRING` | N/A | N/A |
| `07B7` | `DISPLAY_NTH_TWO_ONSCREEN_COUNTERS` | N/A | N/A |
| `07B8` | `DISPLAY_NTH_TWO_ONSCREEN_COUNTERS_WITH_STRING` | N/A | N/A |
| `07BA` | `HELI_AIM_AHEAD_OF_TARGET_ENTITY` | N/A | N/A |
| `07C2` | `DISPLAY_PLAYBACK_RECORDED_CAR` | N/A | N/A |
| `07C8` | `DISPLAY_DEBUG_MESSAGE` | N/A | N/A |
| `07CA` | `TASK_SIMPLE_PUTDOWN_OBJECT` | N/A | N/A |
| `07CE` | `SET_BULLET_WHIZZ_BY_DISTANCE` | N/A | N/A |
| `07CF` | `SET_TWO_PLAYER_CAM_MODE_SEPARATE_CARS` | N/A | N/A |
| `07D1` | `SET_CURRENT_DAY_OF_WEEK` | N/A | N/A |
| `07D2` | `ACTIVATE_INTERIORS` | N/A | N/A |
| `07D4` | `REGISTER_OBJECT_SCRIPT_BRAIN_FOR_CODE_USE` | N/A | N/A |
| `07DC` | `GET_CAR_ROTATION_VELOCITY` | N/A | N/A |
| `07E2` | `TASK_GO_STRAIGHT_TO_COORD_WITHOUT_STOPPING` | N/A | N/A |
| `07E3` | `GET_BEAT_INFO_FOR_CURRENT_TRACK` | N/A | N/A |
| `07E9` | `HAS_CHAR_SPOTTED_CAR` | N/A | N/A |
| `07EA` | `SET_ROPE_HEIGHT_FOR_HELI` | N/A | N/A |
| `07EB` | `GET_ROPE_HEIGHT_FOR_HELI` | N/A | N/A |
| `07EC` | `IS_CAR_LOWRIDER` | N/A | N/A |
| `07ED` | `IS_PERFORMANCE_CAR` | N/A | N/A |
| `07F4` | `SET_ONSCREEN_TIMER_DISPLAY` | N/A | N/A |
| `0805` | `ALLOCATE_SCRIPT_TO_OBJECT` | N/A | N/A |
| `0807` | `SET_TWO_PLAYER_CAM_MODE_SAME_CAR_SHOOTING` | N/A | N/A |
| `0808` | `SET_TWO_PLAYER_CAM_MODE_SAME_CAR_NO_SHOOTING` | N/A | N/A |
| `0809` | `SET_TWO_PLAYER_CAM_MODE_NOT_BOTH_IN_CAR` | N/A | N/A |
| `080B` | `SAVE_TEXT_LABEL_TO_DEBUG_FILE` | N/A | N/A |
| `080C` | `GET_CHAR_BREATH` | N/A | N/A |
| `080D` | `SET_CHAR_BREATH` | N/A | N/A |
| `080F` | `ARE_PATHS_LOADED_FOR_CAR` | N/A | N/A |
| `0813` | `FORCE_NEXT_DIE_ANIM` | N/A | N/A |
| `081B` | `ARE_PATHS_LOADED_IN_AREA` | N/A | N/A |
| `0821` | `IS_3D_COORD_IN_ZONE` | N/A | N/A |
| `0824` | `GET_CLOSEST_PICKUP_COORDS_TO_COORD` | N/A | N/A |
| `0831` | `IS_AUDIO_BUILD` | N/A | N/A |
| `0832` | `CLEAR_QUEUED_DIALOGUE` | N/A | N/A |
| `0838` | `SET_OBJECT_ANIM_PLAYING_FLAG` | N/A | N/A |
| `083B` | `GET_OBJECT_ANIM_TOTAL_TIME` | N/A | N/A |
| `0848` | `SWITCH` | N/A | N/A |
| `0849` | `ENDSWITCH` | N/A | N/A |
| `084A` | `CASE` | N/A | N/A |
| `084B` | `DEFAULT` | N/A | N/A |
| `084C` | `BREAK` | N/A | N/A |
| `084F` | `GET_GROUP_LEADER` | N/A | N/A |
| `0857` | `SET_WATER_CONFIGURATION` | N/A | N/A |
| `085C` | `TASK_USE_ATTRACTOR_ADVANCED` | N/A | N/A |
| `085D` | `TASK_FOLLOW_PATH_NODES_TO_COORD_SHOOTING` | N/A | N/A |
| `085F` | `START_PLAYBACK_RECORDED_CAR_USING_AI_LOOPED` | N/A | N/A |
| `0862` | `GET_MODEL_NAME_FOR_DEBUG_ONLY` | N/A | N/A |
| `0863` | `TASK_USE_NEARBY_ENTRY_EXIT` | N/A | N/A |
| `0868` | `CLEAR_THIS_VIEW_INTEGER_VARIABLE` | N/A | N/A |
| `0869` | `CLEAR_THIS_VIEW_FLOAT_VARIABLE` | N/A | N/A |
| `086A` | `CLEAR_ALL_VIEW_VARIABLES` | N/A | N/A |
| `086B` | `CLEAR_THIS_INTEGER_WATCHPOINT` | N/A | N/A |
| `086C` | `CLEAR_THIS_FLOAT_WATCHPOINT` | N/A | N/A |
| `086D` | `CLEAR_ALL_BREAKPOINTS` | N/A | N/A |
| `086E` | `CLEAR_ALL_WATCHPOINTS` | N/A | N/A |
| `086F` | `IS_THIS_MODEL_A_TRAIN` | N/A | N/A |
| `0870` | `GET_VEHICLE_CHAR_IS_STANDING_ON` | N/A | N/A |
| `0877` | `GET_VEHICLE_DIRT_LEVEL` | N/A | N/A |
| `0880` | `DRAW_RECT_WITH_TITLE` | N/A | N/A |
| `0882` | `SET_ATTRACTOR_RADIUS` | N/A | N/A |
| `0885` | `CONST_INT` | N/A | N/A |
| `0886` | `CONST_FLOAT` | N/A | N/A |
| `088F` | `SET_TIME_ONE_DAY_BACK` | N/A | N/A |
| `0891` | `TASK_SIT_IN_RESTAURANT` | N/A | N/A |
| `0892` | `GET_RANDOM_ATTRACTOR_ON_CLOSEST_OBJECT_OF_TYPE` | N/A | N/A |
| `0894` | `ADD_INTERESTING_ENTITY_FOR_CHAR` | N/A | N/A |
| `0895` | `CLEAR_INTERESTING_ENTITIES_FOR_CHAR` | N/A | N/A |
| `0896` | `GET_CLOSEST_ATTRACTOR` | N/A | N/A |
| `0899` | `ALLOCATE_SCRIPT_TO_ATTRACTOR` | N/A | N/A |
| `089A` | `GET_CLOSEST_ATTRACTOR_WITH_THIS_SCRIPT` | N/A | N/A |
| `089D` | `GET_CONVERSATION_STATUS` | N/A | N/A |
| `08A1` | `GET_CHAR_MAP_ATTRACTOR_STATUS` | N/A | N/A |
| `08AE` | `DRAW_WINDOW_TEXT` | N/A | N/A |
| `08B0` | `SET_CAR_PITCH` | N/A | N/A |
| `08CC` | `PICK_UP_OBJECT_WITH_WINCH` | N/A | N/A |
| `08CD` | `PICK_UP_VEHICLE_WITH_WINCH` | N/A | N/A |
| `08CE` | `PICK_UP_CHAR_WITH_WINCH` | N/A | N/A |
| `08CF` | `STORE_CAR_IN_NEAREST_IMPOUNDING_GARAGE` | N/A | N/A |
| `08D5` | `CONSTANT_INT` | N/A | N/A |
| `08FC` | `GET_MENU_POSITION` | N/A | N/A |
| `0902` | `SET_OBJECT_BEEN_PHOTOGRAPHED_FLAG` | N/A | N/A |
| `0903` | `SET_CHAR_BEEN_PHOTOGRAPHED_FLAG` | N/A | N/A |
| `090A` | `IS_PLAYBACK_FOR_CAR_PAUSED` | N/A | N/A |
| `090B` | `TRIGGER_PED_BOUNCE` | N/A | N/A |
| `0911` | `REGISTER_STREAMED_SCRIPT` | N/A | N/A |
| `091A` | `GET_LATEST_CONSOLE_COMMAND` | N/A | N/A |
| `091B` | `RESET_LATEST_CONSOLE_COMMAND` | N/A | N/A |
| `0921` | `CAMERA_SET_SHAKE_SIMULATION` | N/A | N/A |
| `0927` | `ALLOCATE_STREAMED_SCRIPT_TO_PED_GENERATOR` | N/A | N/A |
| `092A` | `SET_PLAYER_CAN_BE_DAMAGED` | N/A | N/A |
| `092C` | `GET_PLAYERS_GANG_IN_CAR_ACTIVE` | N/A | N/A |
| `092D` | `SET_PLAYERS_GANG_IN_CAR_ACTIVE` | N/A | N/A |
| `0932` | `CAMERA_IS_FOV_RUNNING` | N/A | N/A |
| `0935` | `CAMERA_IS_SHAKE_RUNNING` | N/A | N/A |
| `0938` | `CLEAR_ALL_QUEUED_DIALOGUE` | N/A | N/A |
| `093C` | `SET_ONSCREEN_COUNTER_COLOUR` | N/A | N/A |
| `093E` | `SET_CHAR_FIRE_DAMAGE_MULTIPLIER` | N/A | N/A |
| `093F` | `IS_FIRE_BUTTON_PRESSED` | N/A | N/A |
| `0943` | `SET_CAMERA_BEHIND_CHAR` | N/A | N/A |
| `0962` | `DOES_CAR_HAVE_ROOF` | N/A | N/A |
| `0963` | `SET_BLIP_FADE` | N/A | N/A |
| `0979` | `LOAD_SHARED_CHAR_DECISION_MAKER` | N/A | N/A |
| `097E` | `IS_POLICE_VEHICLE_IN_PURSUIT` | N/A | N/A |
| `097F` | `GET_CAR_COLOUR_FROM_MENU_INDEX` | N/A | N/A |
| `098F` | `RADIANS_TO_DEGREES` | N/A | N/A |
| `0990` | `DEGREES_TO_RADIANS` | N/A | N/A |
| `0993` | `SET_CHAR_AIR_RESISTANCE_MULTIPLIER` | N/A | N/A |
| `0999` | `SET_PLAYER_FIRE_WITH_SHOULDER_BUTTON` | N/A | N/A |
| `09A5` | `SET_CCTV_EFFECT` | N/A | N/A |
| `09B1` | `GET_CPU_LEVEL` | N/A | N/A |
| `09C6` | `SET_ALL_CARS_IN_AREA_VISIBLE` | N/A | N/A |
| `09D3` | `IS_AMBIENT_CRIME_ENABLED` | N/A | N/A |
| `09D8` | `DISABLE_2ND_PAD_FOR_DEBUG` | N/A | N/A |
| `09DC` | `SET_CHAR_CAN_CLIMB_OUT_WATER` | N/A | N/A |
| `09EA` | `PLAYER_PUT_ON_GOGGLES` | N/A | N/A |
| `09F3` | `GET_RANDOM_TRAIN_IN_SPHERE_NO_SAVE` | N/A | N/A |
| `09F9` | `SET_MENU_HEADER_ORIENTATION` | N/A | N/A |
| `0A00` | `IS_THIS_MODEL_A_BIKE` | N/A | N/A |
| `0A04` | `SET_VEHICLE_FIRING_RATE_MULTIPLIER` | N/A | N/A |
| `0A05` | `GET_VEHICLE_FIRING_RATE_MULTIPLIER` | N/A | N/A |
| `0A0D` | `BLOCK_VEHICLE_MODEL` | N/A | N/A |
| `0A34` | `SET_UP_SKIP_TO_BE_FINISHED_BY_SCRIPT` | N/A | N/A |
| `0A38` | `SET_RENDER_PLAYER_WEAPON` | N/A | N/A |
| `0A42` | `REMOVE_ALLUSER_3D_MARKERS` | N/A | N/A |

## Unsupported stock commands

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`00C5`](src/game/scm_vm.cpp#L5124) | `RETURN_TRUE` | N/A | N/A |
| [`00C6`](src/game/scm_vm.cpp#L5127) | `RETURN_FALSE` | N/A | N/A |
| `003D` | `IS_INT_VAR_NOT_EQUAL_TO_NUMBER` | N/A | N/A |
| `003E` | `IS_INT_LVAR_NOT_EQUAL_TO_NUMBER` | N/A | N/A |
| `003F` | `IS_INT_VAR_NOT_EQUAL_TO_INT_VAR` | N/A | N/A |
| `0040` | `IS_INT_LVAR_NOT_EQUAL_TO_INT_LVAR` | N/A | N/A |
| `0041` | `IS_INT_VAR_NOT_EQUAL_TO_INT_LVAR` | N/A | N/A |
| `0047` | `IS_FLOAT_VAR_NOT_EQUAL_TO_NUMBER` | N/A | N/A |
| `0048` | `IS_FLOAT_LVAR_NOT_EQUAL_TO_NUMBER` | N/A | N/A |
| `0049` | `IS_FLOAT_VAR_NOT_EQUAL_TO_FLOAT_VAR` | N/A | N/A |
| `004A` | `IS_FLOAT_LVAR_NOT_EQUAL_TO_FLOAT_LVAR` | N/A | N/A |
| `004B` | `IS_FLOAT_VAR_NOT_EQUAL_TO_FLOAT_LVAR` | N/A | N/A |
| `004C` | `GOTO_IF_TRUE` | N/A | N/A |
| `0054` | `GET_PLAYER_COORDINATES` | N/A | N/A |
| `0055` | `SET_PLAYER_COORDINATES` | N/A | N/A |
| `0056` | `IS_PLAYER_IN_AREA_2D` | N/A | N/A |
| `0057` | `IS_PLAYER_IN_AREA_3D` | N/A | N/A |
| `009C` | `CHAR_WANDER_DIR` | N/A | N/A |
| `009D` | `CHAR_WANDER_RANGE` | N/A | N/A |
| `009E` | `CHAR_FOLLOW_PATH` | N/A | N/A |
| `009F` | `CHAR_SET_IDLE` | N/A | N/A |
| `00A2` | `IS_CHAR_STILL_ALIVE` | N/A | N/A |
| `00AC` | `IS_CAR_STILL_ALIVE` | N/A | N/A |
| `00B2` | `SPECIAL_0` | N/A | N/A |
| `00B3` | `SPECIAL_1` | N/A | N/A |
| `00B4` | `SPECIAL_2` | N/A | N/A |
| `00B5` | `SPECIAL_3` | N/A | N/A |
| `00B6` | `SPECIAL_4` | N/A | N/A |
| `00B7` | `SPECIAL_5` | N/A | N/A |
| `00B8` | `SPECIAL_6` | N/A | N/A |
| `00B9` | `SPECIAL_7` | N/A | N/A |
| `00BD` | `PRINT_SOON` | N/A | N/A |
| `00C7` | `VAR_INT` | N/A | N/A |
| `00C8` | `VAR_FLOAT` | N/A | N/A |
| `00C9` | `LVAR_INT` | N/A | N/A |
| `00CA` | `LVAR_FLOAT` | N/A | N/A |
| `00CB` | `{` | N/A | N/A |
| `00CC` | `}` | N/A | N/A |
| `00CF` | `IF_INTERNAL` | N/A | N/A |
| `00D0` | `IFNOT` | N/A | N/A |
| `00D1` | `ELSE` | N/A | N/A |
| `00D2` | `ENDIF` | N/A | N/A |
| `00D3` | `WHILE` | N/A | N/A |
| `00D4` | `WHILENOT` | N/A | N/A |
| `00D5` | `ENDWHILE` | N/A | N/A |
| `00DA` | `STORE_CAR_PLAYER_IS_IN` | N/A | N/A |
| `00DC` | `IS_PLAYER_IN_CAR` | N/A | N/A |
| `00DE` | `IS_PLAYER_IN_MODEL` | N/A | N/A |
| `00E0` | `IS_PLAYER_IN_ANY_CAR` | N/A | N/A |
| `00E3` | `LOCATE_PLAYER_ANY_MEANS_2D` | N/A | N/A |
| `00E4` | `LOCATE_PLAYER_ON_FOOT_2D` | N/A | N/A |
| `00E5` | `LOCATE_PLAYER_IN_CAR_2D` | N/A | N/A |
| `00E6` | `LOCATE_STOPPED_PLAYER_ANY_MEANS_2D` | N/A | N/A |
| `00E7` | `LOCATE_STOPPED_PLAYER_ON_FOOT_2D` | N/A | N/A |
| `00E8` | `LOCATE_STOPPED_PLAYER_IN_CAR_2D` | N/A | N/A |
| `00E9` | `LOCATE_PLAYER_ANY_MEANS_CHAR_2D` | N/A | N/A |
| `00EA` | `LOCATE_PLAYER_ON_FOOT_CHAR_2D` | N/A | N/A |
| `00EB` | `LOCATE_PLAYER_IN_CAR_CHAR_2D` | N/A | N/A |
| `00F5` | `LOCATE_PLAYER_ANY_MEANS_3D` | N/A | N/A |
| `00F6` | `LOCATE_PLAYER_ON_FOOT_3D` | N/A | N/A |
| `00F7` | `LOCATE_PLAYER_IN_CAR_3D` | N/A | N/A |
| `00F8` | `LOCATE_STOPPED_PLAYER_ANY_MEANS_3D` | N/A | N/A |
| `00F9` | `LOCATE_STOPPED_PLAYER_ON_FOOT_3D` | N/A | N/A |
| `00FA` | `LOCATE_STOPPED_PLAYER_IN_CAR_3D` | N/A | N/A |
| `00FB` | `LOCATE_PLAYER_ANY_MEANS_CHAR_3D` | N/A | N/A |
| `00FC` | `LOCATE_PLAYER_ON_FOOT_CHAR_3D` | N/A | N/A |
| `00FD` | `LOCATE_PLAYER_IN_CAR_CHAR_3D` | N/A | N/A |
| `0113` | `ADD_AMMO_TO_PLAYER` | N/A | N/A |
| `0115` | `ADD_AMMO_TO_CAR` | N/A | N/A |
| `0116` | `IS_PLAYER_STILL_ALIVE` | N/A | N/A |
| `011A` | `SET_CHAR_THREAT_SEARCH` | N/A | N/A |
| `011B` | `SET_CHAR_THREAT_REACTION` | N/A | N/A |
| `011C` | `SET_CHAR_OBJ_NO_OBJ` | N/A | N/A |
| `011D` | `ORDER_DRIVER_OUT_OF_CAR` | N/A | N/A |
| `011E` | `ORDER_CHAR_TO_DRIVE_CAR` | N/A | N/A |
| `011F` | `ADD_PATROL_POINT` | N/A | N/A |
| `0120` | `IS_PLAYER_IN_GANGZONE` | N/A | N/A |
| `0121` | `IS_PLAYER_IN_ZONE` | N/A | N/A |
| `0123` | `HAS_CHAR_SPOTTED_PLAYER` | N/A | N/A |
| `0124` | `ORDER_CHAR_TO_BACKDOOR` | N/A | N/A |
| `0125` | `ADD_CHAR_TO_GANG` | N/A | N/A |
| `0126` | `IS_CHAR_OBJECTIVE_PASSED` | N/A | N/A |
| `0127` | `SET_CHAR_DRIVE_AGGRESSION` | N/A | N/A |
| `0128` | `SET_CHAR_MAX_DRIVESPEED` | N/A | N/A |
| `012A` | `WARP_PLAYER_FROM_CAR_TO_COORD` | N/A | N/A |
| `012B` | `MAKE_CHAR_DO_NOTHING` | N/A | N/A |
| `012C` | `SET_CHAR_INVINCIBLE` | N/A | N/A |
| `012D` | `SET_PLAYER_INVINCIBLE` | N/A | N/A |
| `012E` | `SET_CHAR_GRAPHIC_TYPE` | N/A | N/A |
| `012F` | `SET_PLAYER_GRAPHIC_TYPE` | N/A | N/A |
| `0130` | `HAS_PLAYER_BEEN_ARRESTED` | N/A | N/A |
| `0131` | `STOP_CHAR_DRIVING` | N/A | N/A |
| `0132` | `KILL_CHAR` | N/A | N/A |
| `0133` | `SET_FAVOURITE_CAR_MODEL_FOR_CHAR` | N/A | N/A |
| `0134` | `SET_CHAR_OCCUPATION` | N/A | N/A |
| `0135` | `CHANGE_CAR_LOCK` | N/A | N/A |
| `0136` | `SHAKE_CAM_WITH_POINT` | N/A | N/A |
| `0138` | `IS_CAR_REMAP` | N/A | N/A |
| `0139` | `HAS_CAR_JUST_SUNK` | N/A | N/A |
| `013A` | `SET_CAR_NO_COLLIDE` | N/A | N/A |
| `013B` | `IS_CAR_DEAD_IN_AREA_2D` | N/A | N/A |
| `013C` | `IS_CAR_DEAD_IN_AREA_3D` | N/A | N/A |
| `013D` | `IS_TRAILER_ATTACHED` | N/A | N/A |
| `013E` | `IS_CAR_ON_TRAILER` | N/A | N/A |
| `013F` | `HAS_CAR_GOT_WEAPON` | N/A | N/A |
| `0140` | `PARK` | N/A | N/A |
| `0141` | `HAS_PARK_FINISHED` | N/A | N/A |
| `0142` | `KILL_ALL_PASSENGERS` | N/A | N/A |
| `0143` | `SET_CAR_BULLETPROOF` | N/A | N/A |
| `0144` | `SET_CAR_FLAMEPROOF` | N/A | N/A |
| `0145` | `SET_CAR_ROCKETPROOF` | N/A | N/A |
| `0146` | `IS_CARBOMB_ACTIVE` | N/A | N/A |
| `0147` | `GIVE_CAR_ALARM` | N/A | N/A |
| `0148` | `PUT_CAR_ON_TRAILER` | N/A | N/A |
| `0149` | `IS_CAR_CRUSHED` | N/A | N/A |
| `014A` | `CREATE_GANG_CAR` | N/A | N/A |
| `014D` | `ADD_PAGER_MESSAGE` | N/A | N/A |
| `0152` | `SET_ZONE_CAR_INFO` | N/A | N/A |
| `0153` | `IS_CHAR_IN_GANG_ZONE` | N/A | N/A |
| `0155` | `SET_CAR_DENSITY` | N/A | N/A |
| `0156` | `SET_PED_DENSITY` | N/A | N/A |
| `0157` | `POINT_CAMERA_AT_PLAYER` | N/A | N/A |
| `015C` | `SET_ZONE_PED_INFO` | N/A | N/A |
| `015E` | `IS_CAR_IN_AIR` | N/A | N/A |
| `0163` | `ADD_BLIP_FOR_OBJECT_OLD` | N/A | N/A |
| `0170` | `GET_PLAYER_HEADING` | N/A | N/A |
| `0171` | `SET_PLAYER_HEADING` | N/A | N/A |
| `0178` | `IS_PLAYER_TOUCHING_OBJECT` | N/A | N/A |
| `017A` | `SET_PLAYER_AMMO` | N/A | N/A |
| `017C` | `SET_CAR_AMMO` | N/A | N/A |
| `017D` | `LOAD_CAMERA_SPLINE` | N/A | N/A |
| `017E` | `MOVE_CAMERA_ALONG_SPLINE` | N/A | N/A |
| `017F` | `GET_CAMERA_POSITION_ALONG_SPLINE` | N/A | N/A |
| `0182` | `DECLARE_BASE_BRIEF_ID_FOR_CONTACT` | N/A | N/A |
| `0183` | `IS_PLAYER_HEALTH_GREATER` | N/A | N/A |
| `0192` | `SET_CHAR_OBJ_WAIT_ON_FOOT` | N/A | N/A |
| `0193` | `SET_CHAR_OBJ_FLEE_ON_FOOT_TILL_SAFE` | N/A | N/A |
| `0194` | `SET_CHAR_OBJ_GUARD_SPOT` | N/A | N/A |
| `0195` | `SET_CHAR_OBJ_GUARD_AREA` | N/A | N/A |
| `0196` | `SET_CHAR_OBJ_WAIT_IN_CAR` | N/A | N/A |
| `0197` | `IS_PLAYER_IN_AREA_ON_FOOT_2D` | N/A | N/A |
| `0198` | `IS_PLAYER_IN_AREA_IN_CAR_2D` | N/A | N/A |
| `0199` | `IS_PLAYER_STOPPED_IN_AREA_2D` | N/A | N/A |
| `019A` | `IS_PLAYER_STOPPED_IN_AREA_ON_FOOT_2D` | N/A | N/A |
| `019B` | `IS_PLAYER_STOPPED_IN_AREA_IN_CAR_2D` | N/A | N/A |
| `019C` | `IS_PLAYER_IN_AREA_ON_FOOT_3D` | N/A | N/A |
| `019D` | `IS_PLAYER_IN_AREA_IN_CAR_3D` | N/A | N/A |
| `019E` | `IS_PLAYER_STOPPED_IN_AREA_3D` | N/A | N/A |
| `019F` | `IS_PLAYER_STOPPED_IN_AREA_ON_FOOT_3D` | N/A | N/A |
| `01A0` | `IS_PLAYER_STOPPED_IN_AREA_IN_CAR_3D` | N/A | N/A |
| `01B1` | `GIVE_WEAPON_TO_PLAYER` | N/A | N/A |
| `01B3` | `GIVE_WEAPON_TO_CAR` | N/A | N/A |
| `01B8` | `SET_CURRENT_PLAYER_WEAPON` | N/A | N/A |
| `01BA` | `SET_CURRENT_CAR_WEAPON` | N/A | N/A |
| `01BE` | `TURN_CHAR_TO_FACE_COORD` | N/A | N/A |
| `01BF` | `TURN_PLAYER_TO_FACE_COORD` | N/A | N/A |
| `01C6` | `DONT_REMOVE_CAR` | N/A | N/A |
| `01C9` | `SET_CHAR_OBJ_KILL_CHAR_ON_FOOT` | N/A | N/A |
| `01CA` | `SET_CHAR_OBJ_KILL_PLAYER_ON_FOOT` | N/A | N/A |
| `01CB` | `SET_CHAR_OBJ_KILL_CHAR_ANY_MEANS` | N/A | N/A |
| `01CC` | `SET_CHAR_OBJ_KILL_PLAYER_ANY_MEANS` | N/A | N/A |
| `01CD` | `SET_CHAR_OBJ_FLEE_CHAR_ON_FOOT_TILL_SAFE` | N/A | N/A |
| `01CE` | `SET_CHAR_OBJ_FLEE_PLAYER_ON_FOOT_TILL_SAFE` | N/A | N/A |
| `01CF` | `SET_CHAR_OBJ_FLEE_CHAR_ON_FOOT_ALWAYS` | N/A | N/A |
| `01D0` | `SET_CHAR_OBJ_FLEE_PLAYER_ON_FOOT_ALWAYS` | N/A | N/A |
| `01D1` | `SET_CHAR_OBJ_GOTO_CHAR_ON_FOOT` | N/A | N/A |
| `01D2` | `SET_CHAR_OBJ_GOTO_PLAYER_ON_FOOT` | N/A | N/A |
| `01D3` | `SET_CHAR_OBJ_LEAVE_CAR` | N/A | N/A |
| `01D4` | `SET_CHAR_OBJ_ENTER_CAR_AS_PASSENGER` | N/A | N/A |
| `01D5` | `SET_CHAR_OBJ_ENTER_CAR_AS_DRIVER` | N/A | N/A |
| `01D6` | `SET_CHAR_OBJ_FOLLOW_CAR_IN_CAR` | N/A | N/A |
| `01D7` | `SET_CHAR_OBJ_FIRE_AT_OBJECT_FROM_VEHICLE` | N/A | N/A |
| `01D8` | `SET_CHAR_OBJ_DESTROY_OBJECT` | N/A | N/A |
| `01D9` | `SET_CHAR_OBJ_DESTROY_CAR` | N/A | N/A |
| `01DA` | `SET_CHAR_OBJ_GOTO_AREA_ON_FOOT` | N/A | N/A |
| `01DB` | `SET_CHAR_OBJ_GOTO_AREA_IN_CAR` | N/A | N/A |
| `01DC` | `SET_CHAR_OBJ_FOLLOW_CAR_ON_FOOT_WITH_OFFSET` | N/A | N/A |
| `01DD` | `SET_CHAR_OBJ_GUARD_ATTACK` | N/A | N/A |
| `01DE` | `SET_CHAR_AS_LEADER` | N/A | N/A |
| `01DF` | `SET_PLAYER_AS_LEADER` | N/A | N/A |
| `01E0` | `LEAVE_GROUP` | N/A | N/A |
| `01E1` | `SET_CHAR_OBJ_FOLLOW_ROUTE` | N/A | N/A |
| `01E2` | `ADD_ROUTE_POINT` | N/A | N/A |
| `01E6` | `PRINT_WITH_NUMBER_SOON` | N/A | N/A |
| `01ED` | `CLEAR_CHAR_THREAT_SEARCH` | N/A | N/A |
| `01EE` | `ACTIVATE_CRANE` | N/A | N/A |
| `01EF` | `DEACTIVATE_CRANE` | N/A | N/A |
| `01F1` | `SAVE_VAR_INT` | N/A | N/A |
| `01F2` | `SAVE_VAR_FLOAT` | N/A | N/A |
| `01F8` | `ADD_PAGER_MESSAGE_WITH_NUMBER` | N/A | N/A |
| `01FC` | `LOCATE_PLAYER_ANY_MEANS_CAR_2D` | N/A | N/A |
| `01FD` | `LOCATE_PLAYER_ON_FOOT_CAR_2D` | N/A | N/A |
| `01FE` | `LOCATE_PLAYER_IN_CAR_CAR_2D` | N/A | N/A |
| `01FF` | `LOCATE_PLAYER_ANY_MEANS_CAR_3D` | N/A | N/A |
| `0200` | `LOCATE_PLAYER_ON_FOOT_CAR_3D` | N/A | N/A |
| `0201` | `LOCATE_PLAYER_IN_CAR_CAR_3D` | N/A | N/A |
| `020E` | `TURN_CHAR_TO_FACE_CHAR` | N/A | N/A |
| `020F` | `TURN_CHAR_TO_FACE_PLAYER` | N/A | N/A |
| `0210` | `TURN_PLAYER_TO_FACE_CHAR` | N/A | N/A |
| `0211` | `SET_CHAR_OBJ_GOTO_COORD_ON_FOOT` | N/A | N/A |
| `0212` | `SET_CHAR_OBJ_GOTO_COORD_IN_CAR` | N/A | N/A |
| `0218` | `PRINT_WITH_NUMBER_BIG_Q` | N/A | N/A |
| `0219` | `SET_GARAGE` | N/A | N/A |
| `021A` | `SET_GARAGE_WITH_CAR_MODEL` | N/A | N/A |
| `021D` | `SET_FREE_BOMBS` | N/A | N/A |
| `021E` | `SET_POWERPOINT` | N/A | N/A |
| `021F` | `SET_ALL_TAXI_LIGHTS` | N/A | N/A |
| `0220` | `IS_CAR_ARMED_WITH_ANY_BOMB` | N/A | N/A |
| `0222` | `SET_PLAYER_HEALTH` | N/A | N/A |
| `0225` | `GET_PLAYER_HEALTH` | N/A | N/A |
| `0228` | `IS_CAR_ARMED_WITH_BOMB` | N/A | N/A |
| `022C` | `CHAR_LOOK_AT_CHAR_ALWAYS` | N/A | N/A |
| `022D` | `CHAR_LOOK_AT_PLAYER_ALWAYS` | N/A | N/A |
| `022E` | `PLAYER_LOOK_AT_CHAR_ALWAYS` | N/A | N/A |
| `022F` | `STOP_CHAR_LOOKING` | N/A | N/A |
| `0230` | `STOP_PLAYER_LOOKING` | N/A | N/A |
| `0232` | `SET_GANG_ATTITUDE` | N/A | N/A |
| `0233` | `SET_GANG_GANG_ATTITUDE` | N/A | N/A |
| `0234` | `SET_GANG_PLAYER_ATTITUDE` | N/A | N/A |
| `0238` | `SET_CHAR_OBJ_RUN_TO_AREA` | N/A | N/A |
| `0239` | `SET_CHAR_OBJ_RUN_TO_COORD` | N/A | N/A |
| `023A` | `IS_PLAYER_TOUCHING_OBJECT_ON_FOOT` | N/A | N/A |
| `023E` | `FLASH_CAR` | N/A | N/A |
| `023F` | `FLASH_CHAR` | N/A | N/A |
| `0240` | `FLASH_OBJECT` | N/A | N/A |
| `0242` | `ARM_CAR_WITH_BOMB` | N/A | N/A |
| `0243` | `SET_CHAR_PERSONALITY` | N/A | N/A |
| `0246` | `SET_ANIM_GROUP_FOR_PLAYER` | N/A | N/A |
| `024A` | `GRAB_PHONE` | N/A | N/A |
| `024B` | `SET_REPEATED_PHONE_MESSAGE` | N/A | N/A |
| `024C` | `SET_PHONE_MESSAGE` | N/A | N/A |
| `024D` | `HAS_PHONE_DISPLAYED_MESSAGE` | N/A | N/A |
| `024E` | `TURN_PHONE_OFF` | N/A | N/A |
| `0251` | `STORE_WEATHER` | N/A | N/A |
| `0252` | `RESTORE_WEATHER` | N/A | N/A |
| `0255` | `RESTART_CRITICAL_MISSION` | N/A | N/A |
| `0257` | `SET_COLL_OBJ_NO_OBJ` | N/A | N/A |
| `0258` | `SET_COLL_OBJ_WAIT_ON_FOOT` | N/A | N/A |
| `0259` | `SET_COLL_OBJ_FLEE_ON_FOOT_TILL_SAFE` | N/A | N/A |
| `025A` | `SET_COLL_OBJ_GUARD_SPOT` | N/A | N/A |
| `025B` | `SET_COLL_OBJ_GUARD_AREA` | N/A | N/A |
| `025C` | `SET_COLL_OBJ_WAIT_IN_CAR` | N/A | N/A |
| `025D` | `SET_COLL_OBJ_KILL_CHAR_ON_FOOT` | N/A | N/A |
| `025E` | `SET_COLL_OBJ_KILL_PLAYER_ON_FOOT` | N/A | N/A |
| `025F` | `SET_COLL_OBJ_KILL_CHAR_ANY_MEANS` | N/A | N/A |
| `0260` | `SET_COLL_OBJ_KILL_PLAYER_ANY_MEANS` | N/A | N/A |
| `0261` | `SET_COLL_OBJ_FLEE_CHAR_ON_FOOT_TILL_SAFE` | N/A | N/A |
| `0262` | `SET_COLL_OBJ_FLEE_PLAYER_ON_FOOT_TILL_SAFE` | N/A | N/A |
| `0263` | `SET_COLL_OBJ_FLEE_CHAR_ON_FOOT_ALWAYS` | N/A | N/A |
| `0264` | `SET_COLL_OBJ_FLEE_PLAYER_ON_FOOT_ALWAYS` | N/A | N/A |
| `0265` | `SET_COLL_OBJ_GOTO_CHAR_ON_FOOT` | N/A | N/A |
| `0266` | `SET_COLL_OBJ_GOTO_PLAYER_ON_FOOT` | N/A | N/A |
| `0267` | `SET_COLL_OBJ_LEAVE_CAR` | N/A | N/A |
| `0268` | `SET_COLL_OBJ_ENTER_CAR_AS_PASSENGER` | N/A | N/A |
| `0269` | `SET_COLL_OBJ_ENTER_CAR_AS_DRIVER` | N/A | N/A |
| `026A` | `SET_COLL_OBJ_FOLLOW_CAR_IN_CAR` | N/A | N/A |
| `026B` | `SET_COLL_OBJ_FIRE_AT_OBJECT_FROM_VEHICLE` | N/A | N/A |
| `026C` | `SET_COLL_OBJ_DESTROY_OBJECT` | N/A | N/A |
| `026D` | `SET_COLL_OBJ_DESTROY_CAR` | N/A | N/A |
| `026E` | `SET_COLL_OBJ_GOTO_AREA_ON_FOOT` | N/A | N/A |
| `026F` | `SET_COLL_OBJ_GOTO_AREA_IN_CAR` | N/A | N/A |
| `0270` | `SET_COLL_OBJ_FOLLOW_CAR_ON_FOOT_WITH_OFFSET` | N/A | N/A |
| `0271` | `SET_COLL_OBJ_GUARD_ATTACK` | N/A | N/A |
| `0272` | `SET_COLL_OBJ_FOLLOW_ROUTE` | N/A | N/A |
| `0273` | `SET_COLL_OBJ_GOTO_COORD_ON_FOOT` | N/A | N/A |
| `0274` | `SET_COLL_OBJ_GOTO_COORD_IN_CAR` | N/A | N/A |
| `0275` | `SET_COLL_OBJ_RUN_TO_AREA` | N/A | N/A |
| `0276` | `SET_COLL_OBJ_RUN_TO_COORD` | N/A | N/A |
| `0277` | `ADD_PEDS_IN_AREA_TO_COLL` | N/A | N/A |
| `0278` | `ADD_PEDS_IN_VEHICLE_TO_COLL` | N/A | N/A |
| `0279` | `CLEAR_COLL` | N/A | N/A |
| `027A` | `IS_COLL_IN_CARS` | N/A | N/A |
| `027B` | `LOCATE_COLL_ANY_MEANS_2D` | N/A | N/A |
| `027C` | `LOCATE_COLL_ON_FOOT_2D` | N/A | N/A |
| `027D` | `LOCATE_COLL_IN_CAR_2D` | N/A | N/A |
| `027E` | `LOCATE_STOPPED_COLL_ANY_MEANS_2D` | N/A | N/A |
| `027F` | `LOCATE_STOPPED_COLL_ON_FOOT_2D` | N/A | N/A |
| `0280` | `LOCATE_STOPPED_COLL_IN_CAR_2D` | N/A | N/A |
| `0281` | `LOCATE_COLL_ANY_MEANS_CHAR_2D` | N/A | N/A |
| `0282` | `LOCATE_COLL_ON_FOOT_CHAR_2D` | N/A | N/A |
| `0283` | `LOCATE_COLL_IN_CAR_CHAR_2D` | N/A | N/A |
| `0284` | `LOCATE_COLL_ANY_MEANS_CAR_2D` | N/A | N/A |
| `0285` | `LOCATE_COLL_ON_FOOT_CAR_2D` | N/A | N/A |
| `0286` | `LOCATE_COLL_IN_CAR_CAR_2D` | N/A | N/A |
| `0287` | `LOCATE_COLL_ANY_MEANS_PLAYER_2D` | N/A | N/A |
| `0288` | `LOCATE_COLL_ON_FOOT_PLAYER_2D` | N/A | N/A |
| `0289` | `LOCATE_COLL_IN_CAR_PLAYER_2D` | N/A | N/A |
| `028A` | `IS_COLL_IN_AREA_2D` | N/A | N/A |
| `028B` | `IS_COLL_IN_AREA_ON_FOOT_2D` | N/A | N/A |
| `028C` | `IS_COLL_IN_AREA_IN_CAR_2D` | N/A | N/A |
| `028D` | `IS_COLL_STOPPED_IN_AREA_2D` | N/A | N/A |
| `028E` | `IS_COLL_STOPPED_IN_AREA_ON_FOOT_2D` | N/A | N/A |
| `028F` | `IS_COLL_STOPPED_IN_AREA_IN_CAR_2D` | N/A | N/A |
| `0290` | `GET_NUMBER_OF_PEDS_IN_COLL` | N/A | N/A |
| `0291` | `SET_CHAR_HEED_THREATS` | N/A | N/A |
| `0292` | `SET_PLAYER_HEED_THREATS` | N/A | N/A |
| `0295` | `IS_TAXI` | N/A | N/A |
| `029A` | `SWITCH_TAXI_TIMER` | N/A | N/A |
| `029C` | `IS_BOAT` | N/A | N/A |
| `029D` | `SET_CHAR_OBJ_GOTO_AREA_ANY_MEANS` | N/A | N/A |
| `029E` | `SET_COLL_OBJ_GOTO_AREA_ANY_MEANS` | N/A | N/A |
| `029F` | `IS_PLAYER_STOPPED` | N/A | N/A |
| `02A1` | `MESSAGE_WAIT` | N/A | N/A |
| `02A2` | `ADD_PARTICLE_EFFECT` | N/A | N/A |
| `02A6` | `ADD_SPRITE_BLIP_FOR_OBJECT` | N/A | N/A |
| `02AD` | `IS_PLAYER_IN_ANGLED_AREA_2D` | N/A | N/A |
| `02AE` | `IS_PLAYER_IN_ANGLED_AREA_ON_FOOT_2D` | N/A | N/A |
| `02AF` | `IS_PLAYER_IN_ANGLED_AREA_IN_CAR_2D` | N/A | N/A |
| `02B0` | `IS_PLAYER_STOPPED_IN_ANGLED_AREA_2D` | N/A | N/A |
| `02B1` | `IS_PLAYER_STOPPED_IN_ANGLED_AREA_ON_FOOT_2D` | N/A | N/A |
| `02B2` | `IS_PLAYER_STOPPED_IN_ANGLED_AREA_IN_CAR_2D` | N/A | N/A |
| `02B3` | `IS_PLAYER_IN_ANGLED_AREA_3D` | N/A | N/A |
| `02B4` | `IS_PLAYER_IN_ANGLED_AREA_ON_FOOT_3D` | N/A | N/A |
| `02B5` | `IS_PLAYER_IN_ANGLED_AREA_IN_CAR_3D` | N/A | N/A |
| `02B6` | `IS_PLAYER_STOPPED_IN_ANGLED_AREA_3D` | N/A | N/A |
| `02B7` | `IS_PLAYER_STOPPED_IN_ANGLED_AREA_ON_FOOT_3D` | N/A | N/A |
| `02B8` | `IS_PLAYER_STOPPED_IN_ANGLED_AREA_IN_CAR_3D` | N/A | N/A |
| `02BA` | `GET_NUMBER_OF_CARS_COLLECTED_BY_GARAGE` | N/A | N/A |
| `02BB` | `HAS_CAR_BEEN_TAKEN_TO_GARAGE` | N/A | N/A |
| `02BC` | `SET_SWAT_REQUIRED` | N/A | N/A |
| `02BD` | `SET_FBI_REQUIRED` | N/A | N/A |
| `02BE` | `SET_ARMY_REQUIRED` | N/A | N/A |
| `02C3` | `START_PACMAN_RACE` | N/A | N/A |
| `02C4` | `START_PACMAN_RECORD` | N/A | N/A |
| `02C5` | `GET_NUMBER_OF_POWER_PILLS_EATEN` | N/A | N/A |
| `02C6` | `CLEAR_PACMAN` | N/A | N/A |
| `02C7` | `START_PACMAN_SCRAMBLE` | N/A | N/A |
| `02C8` | `GET_NUMBER_OF_POWER_PILLS_CARRIED` | N/A | N/A |
| `02C9` | `CLEAR_NUMBER_OF_POWER_PILLS_CARRIED` | N/A | N/A |
| `02CD` | `GOSUB_FILE` | N/A | N/A |
| `02D2` | `SET_COMEDY_CONTROLS` | N/A | N/A |
| `02D5` | `IS_PLAYER_SHOOTING_IN_AREA` | N/A | N/A |
| `02D7` | `IS_CURRENT_PLAYER_WEAPON` | N/A | N/A |
| `02D9` | `CLEAR_NUMBER_OF_POWER_PILLS_EATEN` | N/A | N/A |
| `02DA` | `ADD_POWER_PILL` | N/A | N/A |
| `02DC` | `GET_RANDOM_CHAR_IN_AREA` | N/A | N/A |
| `02DE` | `IS_PLAYER_IN_TAXI` | N/A | N/A |
| `02DF` | `IS_PLAYER_SHOOTING` | N/A | N/A |
| `02EF` | `DESTROY_PROJECTILES_IN_AREA` | N/A | N/A |
| `02F0` | `DROP_MINE` | N/A | N/A |
| `02F1` | `DROP_NAUTICAL_MINE` | N/A | N/A |
| `02F4` | `CREATE_CUTSCENE_HEAD` | N/A | N/A |
| `02F5` | `SET_CUTSCENE_HEAD_ANIM` | N/A | N/A |
| `02FB` | `ACTIVATE_CRUSHER_CRANE` | N/A | N/A |
| `02FC` | `PRINT_WITH_2_NUMBERS` | N/A | N/A |
| `02FE` | `PRINT_WITH_2_NUMBERS_SOON` | N/A | N/A |
| `0300` | `PRINT_WITH_3_NUMBERS_NOW` | N/A | N/A |
| `0301` | `PRINT_WITH_3_NUMBERS_SOON` | N/A | N/A |
| `0304` | `PRINT_WITH_4_NUMBERS_SOON` | N/A | N/A |
| `0305` | `PRINT_WITH_5_NUMBERS` | N/A | N/A |
| `0306` | `PRINT_WITH_5_NUMBERS_NOW` | N/A | N/A |
| `0307` | `PRINT_WITH_5_NUMBERS_SOON` | N/A | N/A |
| `0309` | `PRINT_WITH_6_NUMBERS_NOW` | N/A | N/A |
| `030A` | `PRINT_WITH_6_NUMBERS_SOON` | N/A | N/A |
| `030B` | `SET_CHAR_OBJ_FOLLOW_CHAR_IN_FORMATION` | N/A | N/A |
| `030E` | `REGISTER_JUMP_DISTANCE` | N/A | N/A |
| `030F` | `REGISTER_JUMP_HEIGHT` | N/A | N/A |
| `0310` | `REGISTER_JUMP_FLIPS` | N/A | N/A |
| `0311` | `REGISTER_JUMP_SPINS` | N/A | N/A |
| `0312` | `REGISTER_JUMP_STUNT` | N/A | N/A |
| `0313` | `REGISTER_UNIQUE_JUMP_FOUND` | N/A | N/A |
| `0314` | `SET_UNIQUE_JUMPS_TOTAL` | N/A | N/A |
| `0315` | `REGISTER_PASSENGER_DROPPED_OFF_TAXI` | N/A | N/A |
| `0316` | `REGISTER_MONEY_MADE_TAXI` | N/A | N/A |
| `031B` | `IS_FIRST_CAR_COLOUR` | N/A | N/A |
| `031C` | `IS_SECOND_CAR_COLOUR` | N/A | N/A |
| `031F` | `IS_CHAR_IN_CHARS_GROUP` | N/A | N/A |
| `0320` | `IS_CHAR_IN_PLAYERS_GROUP` | N/A | N/A |
| `0322` | `EXPLODE_PLAYER_HEAD` | N/A | N/A |
| `0324` | `SET_ZONE_GROUP` | N/A | N/A |
| `0328` | `GET_RANDOM_CAR_OF_TYPE_IN_ZONE` | N/A | N/A |
| `032D` | `SET_CAR_BLOCK_CAR` | N/A | N/A |
| `032E` | `SET_CHAR_OBJ_CATCH_TRAIN` | N/A | N/A |
| `032F` | `SET_COLL_OBJ_CATCH_TRAIN` | N/A | N/A |
| `0333` | `SET_CAR_FUNNY_SUSPENSION` | N/A | N/A |
| `0334` | `SET_CAR_BIG_WHEELS` | N/A | N/A |
| `0336` | `SET_PLAYER_VISIBLE` | N/A | N/A |
| `033A` | `START_DRUG_RUN` | N/A | N/A |
| `033B` | `HAS_DRUG_RUN_BEEN_COMPLETED` | N/A | N/A |
| `033C` | `HAS_DRUG_PLANE_BEEN_SHOT_DOWN` | N/A | N/A |
| `033D` | `SAVE_PLAYER_FROM_FIRES` | N/A | N/A |
| `0346` | `SET_TEXT_BACKGROUND_COLOUR` | N/A | N/A |
| `0347` | `SET_TEXT_BACKGROUND_ONLY_TEXT` | N/A | N/A |
| `034A` | `INDUSTRIAL_PASSED` | N/A | N/A |
| `034B` | `COMMERCIAL_PASSED` | N/A | N/A |
| `034C` | `SUBURBAN_PASSED` | N/A | N/A |
| `0351` | `IS_NASTY_GAME` | N/A | N/A |
| `0352` | `UNDRESS_CHAR` | N/A | N/A |
| `0353` | `DRESS_CHAR` | N/A | N/A |
| `0354` | `START_CHASE_SCENE` | N/A | N/A |
| `0355` | `STOP_CHASE_SCENE` | N/A | N/A |
| `0357` | `IS_EXPLOSION_IN_ZONE` | N/A | N/A |
| `0358` | `START_DRUG_DROP_OFF` | N/A | N/A |
| `0359` | `HAS_DROP_OFF_PLANE_BEEN_SHOT_DOWN` | N/A | N/A |
| `035A` | `FIND_DROP_OFF_PLANE_COORDINATES` | N/A | N/A |
| `035B` | `CREATE_FLOATING_PACKAGE` | N/A | N/A |
| `035E` | `ADD_ARMOUR_TO_PLAYER` | N/A | N/A |
| `0365` | `SET_CHAR_OBJ_HAIL_TAXI` | N/A | N/A |
| `0367` | `START_KILL_FRENZY_HEADSHOT` | N/A | N/A |
| `0368` | `ACTIVATE_MILITARY_CRANE` | N/A | N/A |
| `0369` | `WARP_PLAYER_INTO_CAR` | N/A | N/A |
| `036B` | `SWITCH_CAR_RADIO` | N/A | N/A |
| `036C` | `SET_AUDIO_STREAM` | N/A | N/A |
| `036E` | `PRINT_WITH_3_NUMBERS_BIG` | N/A | N/A |
| `036F` | `PRINT_WITH_4_NUMBERS_BIG` | N/A | N/A |
| `0370` | `PRINT_WITH_5_NUMBERS_BIG` | N/A | N/A |
| `0371` | `PRINT_WITH_6_NUMBERS_BIG` | N/A | N/A |
| `0372` | `SET_CHAR_WAIT_STATE` | N/A | N/A |
| `0374` | `SET_MOTION_BLUR` | N/A | N/A |
| `0375` | `PRINT_STRING_IN_STRING` | N/A | N/A |
| `0377` | `SET_CHAR_OBJ_STEAL_ANY_CAR` | N/A | N/A |
| `0378` | `SET_2_REPEATED_PHONE_MESSAGES` | N/A | N/A |
| `0379` | `SET_2_PHONE_MESSAGES` | N/A | N/A |
| `037A` | `SET_3_REPEATED_PHONE_MESSAGES` | N/A | N/A |
| `037B` | `SET_3_PHONE_MESSAGES` | N/A | N/A |
| `037C` | `SET_4_REPEATED_PHONE_MESSAGES` | N/A | N/A |
| `037D` | `SET_4_PHONE_MESSAGES` | N/A | N/A |
| `037F` | `GIVE_PLAYER_DETONATOR` | N/A | N/A |
| `0380` | `SET_COLL_OBJ_STEAL_ANY_CAR` | N/A | N/A |
| `0385` | `PRINT_STRING_IN_STRING_SOON` | N/A | N/A |
| `0386` | `SET_5_REPEATED_PHONE_MESSAGES` | N/A | N/A |
| `0387` | `SET_5_PHONE_MESSAGES` | N/A | N/A |
| `0388` | `SET_6_REPEATED_PHONE_MESSAGES` | N/A | N/A |
| `0389` | `SET_6_PHONE_MESSAGES` | N/A | N/A |
| `0398` | `SWITCH_PED_ROADS_ON_ANGLED` | N/A | N/A |
| `0399` | `SWITCH_PED_ROADS_OFF_ANGLED` | N/A | N/A |
| `039A` | `SWITCH_ROADS_ON_ANGLED` | N/A | N/A |
| `039B` | `SWITCH_ROADS_OFF_ANGLED` | N/A | N/A |
| `039D` | `ADD_MOVING_PARTICLE_EFFECT` | N/A | N/A |
| `03A0` | `IS_CRANE_LIFTING_CAR` | N/A | N/A |
| `03A5` | `CHANGE_GARAGE_TYPE_WITH_CAR_MODEL` | N/A | N/A |
| `03A6` | `FIND_DRUG_PLANE_COORDINATES` | N/A | N/A |
| `03AC` | `REMOVE_ROUTE` | N/A | N/A |
| `03AE` | `REMOVE_PARTICLE_EFFECTS_IN_AREA` | N/A | N/A |
| `03B2` | `START_CATALINA_HELI` | N/A | N/A |
| `03B3` | `CATALINA_HELI_TAKE_OFF` | N/A | N/A |
| `03B4` | `REMOVE_CATALINA_HELI` | N/A | N/A |
| `03B5` | `HAS_CATALINA_HELI_BEEN_SHOT_DOWN` | N/A | N/A |
| `03B8` | `REMOVE_ALL_PLAYER_WEAPONS` | N/A | N/A |
| `03B9` | `GRAB_CATALINA_HELI` | N/A | N/A |
| `03BB` | `SET_ROTATING_GARAGE_DOOR` | N/A | N/A |
| `03BE` | `CATALINA_HELI_FLY_AWAY` | N/A | N/A |
| `03C1` | `STORE_CAR_PLAYER_IS_IN_NO_SAVE` | N/A | N/A |
| `03C2` | `IS_PHONE_DISPLAYING_MESSAGE` | N/A | N/A |
| `03C6` | `IS_COLLISION_IN_MEMORY` | N/A | N/A |
| `03DB` | `ADD_BLIP_FOR_PICKUP_OLD` | N/A | N/A |
| `03DD` | `ADD_SPRITE_BLIP_FOR_PICKUP` | N/A | N/A |
| `03E2` | `SET_CHAR_OBJ_LEAVE_ANY_CAR` | N/A | N/A |
| `03E9` | `IS_CHAR_IN_CONTROL` | N/A | N/A |
| `03EC` | `HAS_MILITARY_CRANE_COLLECTED_ALL_CARS` | N/A | N/A |
| `03F1` | `SET_THREAT_FOR_PED_TYPE` | N/A | N/A |
| `03F2` | `CLEAR_THREAT_FOR_PED_TYPE` | N/A | N/A |
| `03F6` | `MAKE_PLAYER_UNSAFE` | N/A | N/A |
| `03F7` | `LOAD_COLLISION` | N/A | N/A |
| `03F8` | `GET_BODY_CAST_HEALTH` | N/A | N/A |
| `03F9` | `SET_CHARS_CHATTING` | N/A | N/A |
| `03FA` | `MAKE_PLAYER_SAFE` | N/A | N/A |
| `03FB` | `SET_CAR_STAYS_IN_CURRENT_LEVEL` | N/A | N/A |
| `03FC` | `SET_CHAR_STAYS_IN_CURRENT_LEVEL` | N/A | N/A |
| `03FF` | `INCREASE_CHAR_MONEY` | N/A | N/A |
| `0401` | `REGISTER_LIFE_SAVED` | N/A | N/A |
| `0402` | `REGISTER_CRIMINAL_CAUGHT` | N/A | N/A |
| `0403` | `REGISTER_AMBULANCE_LEVEL` | N/A | N/A |
| `0404` | `REGISTER_FIRE_EXTINGUISHED` | N/A | N/A |
| `0405` | `TURN_PHONE_ON` | N/A | N/A |
| `0406` | `REGISTER_LONGEST_DODO_FLIGHT` | N/A | N/A |
| `0408` | `SET_TOTAL_NUMBER_OF_KILL_FRENZIES` | N/A | N/A |
| `040A` | `REMOVE_CAR_FROM_CHASE` | N/A | N/A |
| `040E` | `SET_FADE_IN_AFTER_NEXT_ARREST` | N/A | N/A |
| `040F` | `SET_FADE_IN_AFTER_NEXT_DEATH` | N/A | N/A |
| `0410` | `SET_GANG_PED_MODEL_PREFERENCE` | N/A | N/A |
| `0411` | `SET_CHAR_USE_PEDNODE_SEEK` | N/A | N/A |
| `0412` | `SWITCH_VEHICLE_WEAPONS` | N/A | N/A |
| `0413` | `SET_GET_OUT_OF_JAIL_FREE` | N/A | N/A |
| `0415` | `IS_CAR_DOOR_CLOSED` | N/A | N/A |
| `0419` | `GET_AMMO_IN_PLAYER_WEAPON` | N/A | N/A |
| `041B` | `REGISTER_KILL_FRENZY_PASSED` | N/A | N/A |
| `041C` | `SET_CHAR_SAY` | N/A | N/A |
| `041F` | `OVERRIDE_HOSPITAL_LEVEL` | N/A | N/A |
| `0420` | `OVERRIDE_POLICE_STATION_LEVEL` | N/A | N/A |
| `0421` | `FORCE_RAIN` | N/A | N/A |
| `0422` | `DOES_GARAGE_CONTAIN_CAR` | N/A | N/A |
| `0426` | `MARK_ROADS_BETWEEN_LEVELS` | N/A | N/A |
| `0427` | `MARK_PED_ROADS_BETWEEN_LEVELS` | N/A | N/A |
| `0429` | `SET_CHAR_AVOID_LEVEL_TRANSITIONS` | N/A | N/A |
| `042A` | `IS_THREAT_FOR_PED_TYPE` | N/A | N/A |
| `0437` | `CREATE_SINGLE_PARTICLE` | N/A | N/A |
| `0438` | `SET_CHAR_IGNORE_LEVEL_TRANSITIONS` | N/A | N/A |
| `0439` | `GET_CHASE_CAR` | N/A | N/A |
| `043A` | `START_BOAT_FOAM_ANIMATION` | N/A | N/A |
| `043B` | `UPDATE_BOAT_FOAM_ANIMATION` | N/A | N/A |
| `043D` | `SET_INTRO_IS_PLAYING` | N/A | N/A |
| `0442` | `IS_PLAYER_SITTING_IN_CAR` | N/A | N/A |
| `0443` | `IS_PLAYER_SITTING_IN_ANY_CAR` | N/A | N/A |
| `0444` | `SET_SCRIPT_FIRE_AUDIO` | N/A | N/A |
| `0447` | `IS_PLAYER_LIFTING_A_PHONE` | N/A | N/A |
| `044A` | `IS_PLAYER_ON_FOOT` | N/A | N/A |
| `044C` | `LOAD_COLLISION_WITH_SCREEN` | N/A | N/A |
| `044E` | `SET_CAR_IGNORE_LEVEL_TRANSITIONS` | N/A | N/A |
| `044F` | `MAKE_CRAIGS_CAR_A_BIT_STRONGER` | N/A | N/A |
| `0452` | `ENABLE_PLAYER_CONTROL_CAMERA` | N/A | N/A |
| `0455` | `GET_DEBUG_CAMERA_FRONT_VECTOR` | N/A | N/A |
| `0456` | `IS_PLAYER_TARGETTING_ANY_CHAR` | N/A | N/A |
| `045E` | `PLACE_OBJECT_RELATIVE_TO_OBJECT` | N/A | N/A |
| `045F` | `SET_ALL_OCCUPANTS_OF_CAR_LEAVE_CAR` | N/A | N/A |
| `0461` | `GET_CLOSEST_CAR_NODE_WITH_HEADING_TOWARDS_POINT` | N/A | N/A |
| `0462` | `GET_CLOSEST_CAR_NODE_WITH_HEADING_AWAY_POINT` | N/A | N/A |
| `046A` | `GET_RANDOM_COP_IN_ZONE` | N/A | N/A |
| `046B` | `SET_CHAR_OBJ_FLEE_CAR` | N/A | N/A |
| `046F` | `GET_CURRENT_PLAYER_WEAPON` | N/A | N/A |
| `0478` | `SET_CAR_HANDBRAKE_TURN_RIGHT` | N/A | N/A |
| `0479` | `SET_CAR_HANDBRAKE_STOP` | N/A | N/A |
| `047B` | `LOCATE_SNIPER_BULLET_2D` | N/A | N/A |
| `047C` | `LOCATE_SNIPER_BULLET_3D` | N/A | N/A |
| `047D` | `GET_NUMBER_OF_SEATS_IN_MODEL` | N/A | N/A |
| `047E` | `IS_PLAYER_ON_ANY_BIKE` | N/A | N/A |
| `047F` | `IS_CHAR_LYING_DOWN` | N/A | N/A |
| `0483` | `SET_CHAR_CEASE_ATTACK_TIMER` | N/A | N/A |
| `0486` | `REPLAY` | N/A | N/A |
| `0487` | `IS_REPLAY_PLAYING` | N/A | N/A |
| `048D` | `GET_FIRST_PICKUP_COORDS` | N/A | N/A |
| `048E` | `GET_NEXT_PICKUP_COORDS` | N/A | N/A |
| `0490` | `HAS_PLAYER_GOT_WEAPON` | N/A | N/A |
| `0492` | `IS_PLAYER_FACING_CHAR` | N/A | N/A |
| `0497` | `SET_CAR_DRIVE_STRAIGHT_AHEAD` | N/A | N/A |
| `0498` | `SET_CAR_WAIT` | N/A | N/A |
| `0499` | `IS_PLAYER_STANDING_ON_A_VEHICLE` | N/A | N/A |
| `049A` | `IS_PLAYER_FOOT_DOWN` | N/A | N/A |
| `049B` | `IS_CHAR_FOOT_DOWN` | N/A | N/A |
| `049D` | `START_OBJECT_ON_PATH` | N/A | N/A |
| `04A0` | `GET_OBJECT_DISTANCE_ALONG_PATH` | N/A | N/A |
| `04A8` | `IS_PLAYER_IN_ANY_BOAT` | N/A | N/A |
| `04AA` | `IS_PLAYER_IN_ANY_HELI` | N/A | N/A |
| `04AC` | `IS_PLAYER_IN_ANY_PLANE` | N/A | N/A |
| `04C2` | `SET_CHAR_OBJ_WALK_TO_CHAR` | N/A | N/A |
| `04C3` | `IS_PICKUP_IN_ZONE` | N/A | N/A |
| `04C6` | `SET_CHAR_OBJ_AIM_GUN_AT_CHAR` | N/A | N/A |
| `04C9` | `IS_PLAYER_IN_FLYING_VEHICLE` | N/A | N/A |
| `04CA` | `HAS_SONY_CD_BEEN_READ` | N/A | N/A |
| `04CB` | `GET_NUMBER_OF_SONY_CDS_READ` | N/A | N/A |
| `04CC` | `ADD_SHORT_RANGE_BLIP_FOR_COORD_OLD` | N/A | N/A |
| `04CD` | `ADD_SHORT_RANGE_BLIP_FOR_COORD` | N/A | N/A |
| `04CF` | `ADD_MONEY_SPENT_ON_CLOTHES` | N/A | N/A |
| `04D4` | `GET_NTH_CLOSEST_CHAR_NODE` | N/A | N/A |
| `04DC` | `HAS_PHOTOGRAPH_BEEN_TAKEN` | N/A | N/A |
| `04DE` | `SET_CHAR_ARMOUR` | N/A | N/A |
| `04E8` | `SET_CHAR_OBJ_STEAL_ANY_CAR_EVEN_MISSION_CAR` | N/A | N/A |
| `04EC` | `SET_ZONE_CIVILIAN_CAR_INFO` | N/A | N/A |
| `04F2` | `IS_OBJECT_WAITING_FOR_WORLD_COLLISION` | N/A | N/A |
| `04F3` | `SET_CHAR_SHUFFLE_INTO_DRIVERS_SEAT` | N/A | N/A |
| `04F6` | `DISPLAY_NTH_ONSCREEN_COUNTER` | N/A | N/A |
| `04FB` | `CLOSE_CAR_BOOT` | N/A | N/A |
| `04FD` | `DISARM_CHAR` | N/A | N/A |
| `04FF` | `IS_CHAR_OBJ_NO_OBJ` | N/A | N/A |
| `0502` | `SET_CHAR_OBJ_SPRINT_TO_COORD` | N/A | N/A |
| `0504` | `SET_FIRST_PERSON_CONTROL_CAMERA` | N/A | N/A |
| `0505` | `GET_NEAREST_TYRE_TO_POINT` | N/A | N/A |
| `050C` | `SET_FIRST_PERSON_WEAPON_CAMERA` | N/A | N/A |
| `050D` | `IS_CHAR_LEAVING_VEHICLE_TO_DIE` | N/A | N/A |
| `0510` | `IS_CHAR_WANDER_PATH_CLEAR` | N/A | N/A |
| `0511` | `PRINT_HELP_WITH_NUMBER` | N/A | N/A |
| `0514` | `SET_CHAR_CAN_BE_DAMAGED_BY_MEMBERS_OF_GANG` | N/A | N/A |
| `0516` | `IS_MISSION_AUDIO_PLAYING` | N/A | N/A |
| `051F` | `DISPLAY_TEXT_WITH_3_NUMBERS` | N/A | N/A |
| `0520` | `IS_CAR_DROWNING_IN_WATER` | N/A | N/A |
| `0527` | `IS_MISSION_AUDIO_LOADING` | N/A | N/A |
| `0528` | `ADD_MONEY_SPENT_ON_WEAPONS` | N/A | N/A |
| `0529` | `ADD_MONEY_SPENT_ON_PROPERTY` | N/A | N/A |
| `052A` | `ADD_MONEY_SPENT_ON_AUTO_PAINTING` | N/A | N/A |
| `052B` | `SET_CHAR_ANSWERING_MOBILE` | N/A | N/A |
| `052D` | `GET_PLAYER_DRUNKENNESS` | N/A | N/A |
| `052E` | `SET_PLAYER_DRUG_LEVEL` | N/A | N/A |
| `052F` | `GET_PLAYER_DRUG_LEVEL` | N/A | N/A |
| `0530` | `ADD_LOAN_SHARK_VISITS` | N/A | N/A |
| `0531` | `ADD_STORES_KNOCKED_OFF` | N/A | N/A |
| `0532` | `ADD_MOVIE_STUNTS` | N/A | N/A |
| `0533` | `ADD_NUMBER_OF_ASSASSINATIONS` | N/A | N/A |
| `0534` | `ADD_PIZZAS_DELIVERED` | N/A | N/A |
| `0535` | `ADD_GARBAGE_PICKUPS` | N/A | N/A |
| `0536` | `ADD_ICE_CREAMS_SOLD` | N/A | N/A |
| `0537` | `SET_TOP_SHOOTING_RANGE_SCORE` | N/A | N/A |
| `0538` | `ADD_SHOOTING_RANGE_RANK` | N/A | N/A |
| `0539` | `ADD_MONEY_SPENT_ON_GAMBLING` | N/A | N/A |
| `053A` | `ADD_MONEY_WON_ON_GAMBLING` | N/A | N/A |
| `053B` | `SET_LARGEST_GAMBLING_WIN` | N/A | N/A |
| `053C` | `SET_CHAR_IN_PLAYERS_GROUP_CAN_FIGHT` | N/A | N/A |
| `053D` | `CLEAR_CHAR_WAIT_STATE` | N/A | N/A |
| `0542` | `SET_PROPERTY_AS_OWNED` | N/A | N/A |
| `0543` | `ADD_BLOOD_RING_KILLS` | N/A | N/A |
| `0544` | `SET_LONGEST_TIME_IN_BLOOD_RING` | N/A | N/A |
| `0546` | `IS_PLAYER_TOUCHING_VEHICLE` | N/A | N/A |
| `0549` | `CLEAR_CHAR_FOLLOW_PATH` | N/A | N/A |
| `0553` | `IS_CAR_IN_ANGLED_AREA_2D` | N/A | N/A |
| `0554` | `IS_CAR_IN_ANGLED_AREA_3D` | N/A | N/A |
| `0558` | `SET_CHAR_OBJ_GOTO_CAR_ON_FOOT` | N/A | N/A |
| `0559` | `GET_CLOSEST_WATER_NODE` | N/A | N/A |
| `055A` | `ADD_PORN_LEAFLET_TO_RUBBISH` | N/A | N/A |
| `055C` | `CHANGE_BLIP_THRESHOLD` | N/A | N/A |
| `0562` | `SET_CHAR_IGNORE_THREATS_BEHIND_OBJECTS` | N/A | N/A |
| `0567` | `WAS_VEHICLE_EVER_POLICE` | N/A | N/A |
| `056B` | `SET_CHAR_CROUCH_WHEN_THREATENED` | N/A | N/A |
| `056F` | `ADD_SHORT_RANGE_BLIP_FOR_CONTACT_POINT` | N/A | N/A |
| `0571` | `IS_CHAR_STUCK` | N/A | N/A |
| `0573` | `SET_CHAR_STOP_SHOOT_DONT_SEEK_ENTITY` | N/A | N/A |
| `0576` | `FREEZE_OBJECT_POSITION_AND_DONT_LOAD_COLLISION` | N/A | N/A |
| `0577` | `SET_FADE_AND_JUMPCUT_AFTER_RC_EXPLOSION` | N/A | N/A |
| `0578` | `REGISTER_VIGILANTE_LEVEL` | N/A | N/A |
| `0579` | `CLEAR_ALL_CHAR_ANIMS` | N/A | N/A |
| `057A` | `SET_MAXIMUM_NUMBER_OF_CARS_IN_GARAGE` | N/A | N/A |
| `057C` | `SET_ALLOW_HURRICANES` | N/A | N/A |
| `0580` | `SET_CHAR_OBJ_BUY_ICE_CREAM` | N/A | N/A |
| `0584` | `CLEAR_CHAR_ICE_CREAM_PURCHASE` | N/A | N/A |
| `0586` | `HAS_CHAR_ATTEMPTED_ATTRACTOR` | N/A | N/A |
| `0589` | `SET_LOAD_COLLISION_FOR_OBJECT_FLAG` | N/A | N/A |
| `058B` | `HAS_CHAR_BOUGHT_ICE_CREAM` | N/A | N/A |
| `058F` | `GET_RANDOM_ICE_CREAM_CUSTOMER_IN_AREA` | N/A | N/A |
| `0590` | `GET_RANDOM_ICE_CREAM_CUSTOMER_IN_ZONE` | N/A | N/A |
| `0593` | `SET_CHAR_FRIGHTENED_IN_JACKED_CAR` | N/A | N/A |
| `0598` | `CREATE_DUST_EFFECT_FOR_CUTSCENE_HELI` | N/A | N/A |
| `0599` | `REGISTER_FIRE_LEVEL` | N/A | N/A |
| `05AB` | `VAR_TEXT_LABEL` | N/A | N/A |
| `05AC` | `LVAR_TEXT_LABEL` | N/A | N/A |
| `05AF` | `DO_2D_LINES_INTERSECT` | N/A | N/A |
| `05B4` | `CHAR_LOOK_AT_OBJECT_ALWAYS` | N/A | N/A |
| `063A` | `OPEN_THREAT_LIST` | N/A | N/A |
| `063B` | `CLOSE_THREAT_LIST` | N/A | N/A |
| `063C` | `SET_PEDMODEL_AS_THREAT` | N/A | N/A |
| `063D` | `SET_CHAR_THREAT_LIST` | N/A | N/A |
| `063E` | `REMOVE_THREAT_LIST` | N/A | N/A |
| `063F` | `PERFORM_SEQUENCE_TASK_REPEATEDLY` | N/A | N/A |
| `0640` | `SET_PEDTYPE_AS_THREAT` | N/A | N/A |
| `0641` | `CLEAR_CHAR_THREATS` | N/A | N/A |
| `0644` | `CREATE_PED_GENERATOR` | N/A | N/A |
| `0645` | `SWITCH_PED_GENERATOR` | N/A | N/A |
| `0649` | `SET_CHAR_ZONE_DISTANCE` | N/A | N/A |
| `0658` | `SET_GROUP_DEFAULT_LEADER_TASK` | N/A | N/A |
| `0690` | `OPEN_FRIEND_LIST` | N/A | N/A |
| `0691` | `CLOSE_FRIEND_LIST` | N/A | N/A |
| `0692` | `REMOVE_FRIEND_LIST` | N/A | N/A |
| `0693` | `SET_PEDMODEL_AS_FRIEND` | N/A | N/A |
| `0694` | `SET_PEDTYPE_AS_FRIEND` | N/A | N/A |
| `0695` | `CLEAR_CHAR_FRIENDS` | N/A | N/A |
| `0696` | `SET_CHAR_FRIEND_LIST` | N/A | N/A |
| `06B8` | `SET_GROUP_DEFAULT_TASK` | N/A | N/A |
| `06CC` | `DRAW_CROSS_IN_FRONT_OF_DEBUG_CAMERA` | N/A | N/A |
| `06CD` | `DRAW_DEBUG_CUBE` | N/A | N/A |
| `06D3` | `VAR_TEXT_LABEL16` | N/A | N/A |
| `06D4` | `LVAR_TEXT_LABEL16` | N/A | N/A |
| `0753` | `SET_ALERTNESS` | N/A | N/A |
| `0756` | `TASK_GO_ON_PATROL` | N/A | N/A |
| `0757` | `GET_PATROL_ALERTNESS` | N/A | N/A |
| `0768` | `SET_ZONE_GANG_CAP` | N/A | N/A |
| `0769` | `GET_ZONE_GANG_CAP` | N/A | N/A |
| `07B9` | `TASK_KILL_CHAR_ON_FOOT_PATROL` | N/A | N/A |
| `07D8` | `IS_INT_LVAR_NOT_EQUAL_TO_INT_VAR` | N/A | N/A |
| `07D9` | `IS_FLOAT_LVAR_NOT_EQUAL_TO_FLOAT_VAR` | N/A | N/A |
| `0802` | `SET_GLOBAL_PED_SEARCH_PARAMS` | N/A | N/A |
| `082B` | `FIND_NEAREST_MULTIBUILDING` | N/A | N/A |
| `082C` | `SET_MULTIBUILDING_MODEL` | N/A | N/A |
| `082D` | `GET_NUMBER_MULTIBUILDING_MODELS` | N/A | N/A |
| `082E` | `GET_MULTIBUILDING_MODEL_INDEX` | N/A | N/A |
| `082F` | `SET_CURRENT_BUYABLE_PROPERTY` | N/A | N/A |
| `0854` | `BLOCK_NODES_IN_AREA` | N/A | N/A |
| `0865` | `FREEZE_STATE_OF_INTERIORS` | N/A | N/A |
| `09CD` | `IS_ITALIAN_GAME` | N/A | N/A |
| `09CE` | `IS_SPANISH_GAME` | N/A | N/A |
| `09DF` | `RESTORE_PLAYER_AFTER_2P_GAME` | N/A | N/A |

## Extensions

Extension commands are catalogued separately from the stock game. Their presence in sa.json does not imply runtime support.

- [CLEO](#extension-1) (91)
- [CLEO+](#extension-2) (318)
- [NewOpcodes](#extension-3) (115)
- [SAMPFUNCS](#extension-4) (382)
- [Sphere](#extension-5) (1)
- [audio](#extension-6) (26)
- [bitwise](#extension-7) (15)
- [clipboard](#extension-8) (2)
- [debug](#extension-9) (6)
- [file](#extension-10) (12)
- [imgui](#extension-11) (87)
- [ini](#extension-12) (8)
- [input](#extension-13) (7)
- [math](#extension-14) (13)
- [memory](#extension-15) (8)
- [text](#extension-16) (10)

<a id="extension-1"></a>
### CLEO (91)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0A8C` | `WRITE_MEMORY` | Unverified | Unverified | CLEO |
| `0A8D` | `READ_MEMORY` | Unverified | Unverified | CLEO |
| `0A8E` | `INT_ADD` | Unverified | Unverified | CLEO |
| `0A8F` | `INT_SUB` | Unverified | Unverified | CLEO |
| `0A90` | `INT_MUL` | Unverified | Unverified | CLEO |
| `0A91` | `INT_DIV` | Unverified | Unverified | CLEO |
| `0A92` | `STREAM_CUSTOM_SCRIPT` | Unverified | Unverified | CLEO |
| `0A93` | `TERMINATE_THIS_CUSTOM_SCRIPT` | Unverified | Unverified | CLEO |
| `0A94` | `LOAD_AND_LAUNCH_CUSTOM_MISSION` | Unverified | Unverified | CLEO |
| `0A95` | `SAVE_THIS_CUSTOM_SCRIPT` | Unverified | Unverified | CLEO |
| `0A96` | `GET_PED_POINTER` | Unverified | Unverified | CLEO |
| `0A97` | `GET_VEHICLE_POINTER` | Unverified | Unverified | CLEO |
| `0A98` | `GET_OBJECT_POINTER` | Unverified | Unverified | CLEO |
| `0A99` | `SET_CURRENT_DIRECTORY` | Unverified | Unverified | CLEO |
| `0A9A` | `OPEN_FILE` | Unverified | Unverified | CLEO |
| `0A9B` | `CLOSE_FILE` | Unverified | Unverified | CLEO |
| `0A9C` | `GET_FILE_SIZE` | Unverified | Unverified | CLEO |
| `0A9D` | `READ_FROM_FILE` | Unverified | Unverified | CLEO |
| `0A9E` | `WRITE_TO_FILE` | Unverified | Unverified | CLEO |
| `0A9F` | `GET_THIS_SCRIPT_STRUCT` | Unverified | Unverified | CLEO |
| `0AA0` | `GOSUB_IF_FALSE` | Unverified | Unverified | CLEO |
| `0AA1` | `RETURN_IF_FALSE` | Unverified | Unverified | CLEO |
| `0AA2` | `LOAD_DYNAMIC_LIBRARY` | Unverified | Unverified | CLEO |
| `0AA3` | `FREE_DYNAMIC_LIBRARY` | Unverified | Unverified | CLEO |
| `0AA4` | `GET_DYNAMIC_LIBRARY_PROCEDURE` | Unverified | Unverified | CLEO |
| `0AA5` | `CALL_FUNCTION` | Unverified | Unverified | CLEO |
| `0AA6` | `CALL_METHOD` | Unverified | Unverified | CLEO |
| `0AA7` | `CALL_FUNCTION_RETURN` | Unverified | Unverified | CLEO |
| `0AA8` | `CALL_METHOD_RETURN` | Unverified | Unverified | CLEO |
| `0AA9` | `IS_GAME_VERSION_ORIGINAL` | Unverified | Unverified | CLEO |
| `0AAA` | `GET_SCRIPT_STRUCT_NAMED` | Unverified | Unverified | CLEO |
| `0AAB` | `DOES_FILE_EXIST` | Unverified | Unverified | CLEO |
| `0AB0` | `IS_KEY_PRESSED` | Unverified | Unverified | CLEO |
| `0AB1` | `CLEO_CALL` | Unverified | Unverified | CLEO |
| `0AB2` | `CLEO_RETURN` | Unverified | Unverified | CLEO |
| `0AB3` | `SET_CLEO_SHARED_VAR` | Unverified | Unverified | CLEO |
| `0AB4` | `GET_CLEO_SHARED_VAR` | Unverified | Unverified | CLEO |
| `0AB5` | `STORE_CLOSEST_ENTITIES` | Unverified | Unverified | CLEO |
| `0AB6` | `GET_TARGET_BLIP_COORDS` | Unverified | Unverified | CLEO |
| `0AB7` | `GET_CAR_NUMBER_OF_GEARS` | Unverified | Unverified | CLEO |
| `0AB8` | `GET_CAR_CURRENT_GEAR` | Unverified | Unverified | CLEO |
| `0ABA` | `TERMINATE_ALL_CUSTOM_SCRIPTS_WITH_THIS_NAME` | Unverified | Unverified | CLEO |
| `0ABD` | `IS_CAR_SIREN_ON` | Unverified | Unverified | CLEO |
| `0ABE` | `IS_CAR_ENGINE_ON` | Unverified | Unverified | CLEO |
| `0ABF` | `CLEO_SET_CAR_ENGINE_ON` | Unverified | Unverified | CLEO |
| `0AC6` | `GET_LABEL_POINTER` | Unverified | Unverified | CLEO |
| `0AC7` | `GET_VAR_POINTER` | Unverified | Unverified | CLEO |
| `0AC8` | `ALLOCATE_MEMORY` | Unverified | Unverified | CLEO |
| `0AC9` | `FREE_MEMORY` | Unverified | Unverified | CLEO |
| `0ACA` | `PRINT_HELP_STRING` | Unverified | Unverified | CLEO |
| `0ACB` | `PRINT_BIG_STRING` | Unverified | Unverified | CLEO |
| `0ACC` | `PRINT_STRING` | Unverified | Unverified | CLEO |
| `0ACD` | `PRINT_STRING_NOW` | Unverified | Unverified | CLEO |
| `0ACE` | `PRINT_HELP_FORMATTED` | Unverified | Unverified | CLEO |
| `0ACF` | `PRINT_BIG_FORMATTED` | Unverified | Unverified | CLEO |
| `0AD0` | `PRINT_FORMATTED` | Unverified | Unverified | CLEO |
| `0AD1` | `PRINT_FORMATTED_NOW` | Unverified | Unverified | CLEO |
| `0AD2` | `GET_CHAR_PLAYER_IS_TARGETING` | Unverified | Unverified | CLEO |
| `0AD3` | `STRING_FORMAT` | Unverified | Unverified | CLEO |
| `0AD4` | `SCAN_STRING` | Unverified | Unverified | CLEO |
| `0AD5` | `FILE_SEEK` | Unverified | Unverified | CLEO |
| `0AD6` | `IS_END_OF_FILE_REACHED` | Unverified | Unverified | CLEO |
| `0AD7` | `READ_STRING_FROM_FILE` | Unverified | Unverified | CLEO |
| `0AD8` | `WRITE_STRING_TO_FILE` | Unverified | Unverified | CLEO |
| `0AD9` | `WRITE_FORMATTED_STRING_TO_FILE` | Unverified | Unverified | CLEO |
| `0ADA` | `SCAN_FILE` | Unverified | Unverified | CLEO |
| `0ADB` | `GET_NAME_OF_VEHICLE_MODEL` | Unverified | Unverified | CLEO |
| `0ADC` | `TEST_CHEAT` | Unverified | Unverified | CLEO |
| `0ADD` | `SPAWN_VEHICLE_BY_CHEATING` | Unverified | Unverified | CLEO |
| `0ADE` | `GET_TEXT_LABEL_STRING` | Unverified | Unverified | CLEO |
| `0ADF` | `ADD_TEXT_LABEL` | Unverified | Unverified | CLEO |
| `0AE0` | `REMOVE_TEXT_LABEL` | Unverified | Unverified | CLEO |
| `0AE1` | `GET_RANDOM_CHAR_IN_SPHERE_NO_SAVE_RECURSIVE` | Unverified | Unverified | CLEO |
| `0AE2` | `GET_RANDOM_CAR_IN_SPHERE_NO_SAVE_RECURSIVE` | Unverified | Unverified | CLEO |
| `0AE3` | `GET_RANDOM_OBJECT_IN_SPHERE_NO_SAVE_RECURSIVE` | Unverified | Unverified | CLEO |
| `0AE4` | `DOES_DIRECTORY_EXIST` | Unverified | Unverified | CLEO |
| `0AE5` | `CREATE_DIRECTORY` | Unverified | Unverified | CLEO |
| `0AE6` | `FIND_FIRST_FILE` | Unverified | Unverified | CLEO |
| `0AE7` | `FIND_NEXT_FILE` | Unverified | Unverified | CLEO |
| `0AE8` | `FIND_CLOSE` | Unverified | Unverified | CLEO |
| `0AE9` | `POP_FLOAT` | Unverified | Unverified | CLEO |
| `0AEA` | `GET_PED_REF` | Unverified | Unverified | CLEO |
| `0AEB` | `GET_VEHICLE_REF` | Unverified | Unverified | CLEO |
| `0AEC` | `GET_OBJECT_REF` | Unverified | Unverified | CLEO |
| `0AED` | `STRING_FLOAT_FORMAT` | Unverified | Unverified | CLEO |
| `0AEE` | `POW` | Unverified | Unverified | CLEO |
| `0AEF` | `LOG` | Unverified | Unverified | CLEO |
| `0DD5` | `GET_PLATFORM` | Unverified | Unverified | CLEO |
| `2000` | `GET_CLEO_ARG_COUNT` | Unverified | Unverified | CLEO |
| `2002` | `CLEO_RETURN_WITH` | Unverified | Unverified | CLEO |
| `2003` | `CLEO_RETURN_FAIL` | Unverified | Unverified | CLEO |

<a id="extension-2"></a>
### CLEO+ (318)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0B20` | `READ_CLIPBOARD_DATA` | Unverified | Unverified | CLEO+ |
| `0B21` | `WRITE_CLIPBOARD_DATA` | Unverified | Unverified | CLEO+ |
| `0D01` | `ROTATE_MATRIX_ON_AXIS` | Unverified | Unverified | CLEO+ |
| `0D02` | `GET_MATRIX_X_ANGLE` | Unverified | Unverified | CLEO+ |
| `0D03` | `GET_MATRIX_Y_ANGLE` | Unverified | Unverified | CLEO+ |
| `0D04` | `GET_MATRIX_Z_ANGLE` | Unverified | Unverified | CLEO+ |
| `0D0A` | `GET_OFFSET_FROM_MATRIX_IN_WORLD_COORDS` | Unverified | Unverified | CLEO+ |
| `0D0B` | `GET_CHAR_BONE_MATRIX` | Unverified | Unverified | CLEO+ |
| `0D0F` | `SET_CAR_MODEL_ALPHA` | Unverified | Unverified | CLEO+ |
| `0D10` | `SET_CHAR_MODEL_ALPHA` | Unverified | Unverified | CLEO+ |
| `0D11` | `SET_OBJECT_MODEL_ALPHA` | Unverified | Unverified | CLEO+ |
| `0D16` | `SET_MATRIX_ROTATION_FROM_QUAT` | Unverified | Unverified | CLEO+ |
| `0D17` | `SET_QUAT_FROM_MATRIX` | Unverified | Unverified | CLEO+ |
| `0D18` | `ROTATE_QUAT_ON_AXIS` | Unverified | Unverified | CLEO+ |
| `0D19` | `GET_NORMALISED_QUAT` | Unverified | Unverified | CLEO+ |
| `0D1A` | `MULTIPLY_QUATS` | Unverified | Unverified | CLEO+ |
| `0D1E` | `QUAT_SLERP` | Unverified | Unverified | CLEO+ |
| `0D24` | `INITIALISE_QUAT` | Unverified | Unverified | CLEO+ |
| `0D27` | `COPY_MEMORY` | Unverified | Unverified | CLEO+ |
| `0D29` | `GET_QUAT_ELEMENTS` | Unverified | Unverified | CLEO+ |
| `0D2D` | `GET_LOCAL_TIME` | Unverified | Unverified | CLEO+ |
| `0D2E` | `SET_SCRIPT_VAR` | Unverified | Unverified | CLEO+ |
| `0D2F` | `GET_SCRIPT_VAR` | Unverified | Unverified | CLEO+ |
| `0D30` | `GET_CHAR_BONE` | Unverified | Unverified | CLEO+ |
| `0D31` | `GET_BONE_OFFSET_VECTOR` | Unverified | Unverified | CLEO+ |
| `0D32` | `GET_BONE_QUAT` | Unverified | Unverified | CLEO+ |
| `0D33` | `SET_CAR_DOOR_WINDOW_STATE` | Unverified | Unverified | CLEO+ |
| `0D37` | `WRITE_STRUCT_PARAM` | Unverified | Unverified | CLEO+ |
| `0D38` | `READ_STRUCT_PARAM` | Unverified | Unverified | CLEO+ |
| `0D39` | `GET_CHAR_MAX_HEALTH` | Unverified | Unverified | CLEO+ |
| `0D3A` | `GET_COLLISION_BETWEEN_POINTS` | Unverified | Unverified | CLEO+ |
| `0D3B` | `GET_COLPOINT_NORMAL_VECTOR` | Unverified | Unverified | CLEO+ |
| `0D3C` | `GET_COLPOINT_SURFACE` | Unverified | Unverified | CLEO+ |
| `0D3E` | `GET_COLPOINT_DEPTH` | Unverified | Unverified | CLEO+ |
| `0D4C` | `GET_STRING_LENGTH` | Unverified | Unverified | CLEO+ |
| `0D4D` | `COPY_STRING` | Unverified | Unverified | CLEO+ |
| `0D4E` | `READ_STRUCT_OFFSET` | Unverified | Unverified | CLEO+ |
| `0D59` | `GET_CURRENT_WEATHER` | Unverified | Unverified | CLEO+ |
| `0E00` | `GET_CAR_ALARM` | Unverified | Unverified | CLEO+ |
| `0E01` | `CREATE_OBJECT_NO_SAVE` | Unverified | Unverified | CLEO+ |
| `0E02` | `SET_CAR_GENERATOR_NO_SAVE` | Unverified | Unverified | CLEO+ |
| `0E03` | `PERLIN_NOISE` | Unverified | Unverified | CLEO+ |
| `0E04` | `GET_NEXT_WEATHER` | Unverified | Unverified | CLEO+ |
| `0E05` | `SET_NEXT_WEATHER` | Unverified | Unverified | CLEO+ |
| `0E06` | `GET_RAIN_INTENSITY` | Unverified | Unverified | CLEO+ |
| `0E07` | `SET_RAIN_INTENSITY` | Unverified | Unverified | CLEO+ |
| `0E08` | `IS_CAR_SCRIPT_CONTROLLED` | Unverified | Unverified | CLEO+ |
| `0E09` | `MARK_CAR_AS_NEEDED` | Unverified | Unverified | CLEO+ |
| `0E0A` | `IS_CHAR_SCRIPT_CONTROLLED` | Unverified | Unverified | CLEO+ |
| `0E0B` | `MARK_CHAR_AS_NEEDED` | Unverified | Unverified | CLEO+ |
| `0E0C` | `IS_OBJECT_SCRIPT_CONTROLLED` | Unverified | Unverified | CLEO+ |
| `0E0D` | `MARK_OBJECT_AS_NEEDED` | Unverified | Unverified | CLEO+ |
| `0E0E` | `GET_CURRENT_RESOLUTION` | Unverified | Unverified | CLEO+ |
| `0E0F` | `GET_FIXED_XY_ASPECT_RATIO` | Unverified | Unverified | CLEO+ |
| `0E10` | `IS_MOUSE_WHEEL_UP` | Unverified | Unverified | CLEO+ |
| `0E11` | `IS_MOUSE_WHEEL_DOWN` | Unverified | Unverified | CLEO+ |
| `0E12` | `GET_VEHICLE_SUBCLASS` | Unverified | Unverified | CLEO+ |
| `0E13` | `GET_ENTITY_TYPE` | Unverified | Unverified | CLEO+ |
| `0E14` | `INIT_EXTENDED_CHAR_VARS` | Unverified | Unverified | CLEO+ |
| `0E15` | `SET_EXTENDED_CHAR_VAR` | Unverified | Unverified | CLEO+ |
| `0E16` | `GET_EXTENDED_CHAR_VAR` | Unverified | Unverified | CLEO+ |
| `0E17` | `INIT_EXTENDED_CAR_VARS` | Unverified | Unverified | CLEO+ |
| `0E18` | `SET_EXTENDED_CAR_VAR` | Unverified | Unverified | CLEO+ |
| `0E19` | `GET_EXTENDED_CAR_VAR` | Unverified | Unverified | CLEO+ |
| `0E1A` | `INIT_EXTENDED_OBJECT_VARS` | Unverified | Unverified | CLEO+ |
| `0E1B` | `SET_EXTENDED_OBJECT_VAR` | Unverified | Unverified | CLEO+ |
| `0E1C` | `GET_EXTENDED_OBJECT_VAR` | Unverified | Unverified | CLEO+ |
| `0E1D` | `IS_ON_MISSION` | Unverified | Unverified | CLEO+ |
| `0E1E` | `DRAW_TEXTURE_PLUS` | Unverified | Unverified | CLEO+ |
| `0E1F` | `EASE` | Unverified | Unverified | CLEO+ |
| `0E20` | `IS_ON_SAMP` | Unverified | Unverified | CLEO+ |
| `0E21` | `GET_AUDIO_SFX_VOLUME` | Unverified | Unverified | CLEO+ |
| `0E22` | `GET_AUDIO_RADIO_VOLUME` | Unverified | Unverified | CLEO+ |
| `0E23` | `GET_MOUSE_SENSIBILITY` | Unverified | Unverified | CLEO+ |
| `0E24` | `FIX_CHAR_GROUND_BRIGHTNESS_AND_FADE_IN` | Unverified | Unverified | CLEO+ |
| `0E25` | `IS_ON_CUTSCENE` | Unverified | Unverified | CLEO+ |
| `0E26` | `IS_WEAPON_FIRE_TYPE` | Unverified | Unverified | CLEO+ |
| `0E27` | `GET_ANGLE_FROM_TWO_COORDS` | Unverified | Unverified | CLEO+ |
| `0E28` | `WRITE_STRUCT_OFFSET` | Unverified | Unverified | CLEO+ |
| `0E29` | `PERLIN_NOISE_FRACTAL` | Unverified | Unverified | CLEO+ |
| `0E2A` | `ADD_CLEO_BLIP` | Unverified | Unverified | CLEO+ |
| `0E2B` | `REMOVE_CLEO_BLIP` | Unverified | Unverified | CLEO+ |
| `0E2C` | `GET_CURRENT_SAVE_SLOT` | Unverified | Unverified | CLEO+ |
| `0E2D` | `IS_GAME_FIRST_START` | Unverified | Unverified | CLEO+ |
| `0E2E` | `CREATE_RENDER_OBJECT_TO_CHAR_BONE` | Unverified | Unverified | CLEO+ |
| `0E2F` | `DELETE_RENDER_OBJECT` | Unverified | Unverified | CLEO+ |
| `0E30` | `SET_RENDER_OBJECT_AUTO_HIDE` | Unverified | Unverified | CLEO+ |
| `0E31` | `SET_RENDER_OBJECT_VISIBLE` | Unverified | Unverified | CLEO+ |
| `0E32` | `SET_CHAR_COORDINATES_SIMPLE` | Unverified | Unverified | CLEO+ |
| `0E33` | `GET_PICKUP_THIS_COORD` | Unverified | Unverified | CLEO+ |
| `0E34` | `GET_PICKUP_MODEL` | Unverified | Unverified | CLEO+ |
| `0E35` | `SET_RENDER_OBJECT_POSITION` | Unverified | Unverified | CLEO+ |
| `0E36` | `SET_RENDER_OBJECT_ROTATION` | Unverified | Unverified | CLEO+ |
| `0E37` | `SET_RENDER_OBJECT_SCALE` | Unverified | Unverified | CLEO+ |
| `0E38` | `GET_PICKUP_POINTER` | Unverified | Unverified | CLEO+ |
| `0E39` | `GET_PICKUP_TYPE` | Unverified | Unverified | CLEO+ |
| `0E3A` | `SET_RENDER_OBJECT_DISTORTION` | Unverified | Unverified | CLEO+ |
| `0E3B` | `GET_AUDIOSTREAM_INTERNAL` | Unverified | Unverified | CLEO+ |
| `0E3C` | `GET_TEXTURE_FROM_SPRITE` | Unverified | Unverified | CLEO+ |
| `0E3D` | `IS_KEY_JUST_PRESSED` | Unverified | Unverified | CLEO+ |
| `0E3E` | `IS_BUTTON_JUST_PRESSED` | Unverified | Unverified | CLEO+ |
| `0E3F` | `CONVERT_3D_TO_SCREEN_2D` | Unverified | Unverified | CLEO+ |
| `0E40` | `GET_CURRENT_HOUR` | Unverified | Unverified | CLEO+ |
| `0E41` | `GET_CURRENT_MINUTE` | Unverified | Unverified | CLEO+ |
| `0E42` | `IS_CHAR_DOING_TASK_ID` | Unverified | Unverified | CLEO+ |
| `0E43` | `GET_CHAR_TASK_POINTER_BY_ID` | Unverified | Unverified | CLEO+ |
| `0E44` | `GET_CHAR_KILL_TARGET_CHAR` | Unverified | Unverified | CLEO+ |
| `0E45` | `FRAME_MOD` | Unverified | Unverified | CLEO+ |
| `0E46` | `IS_CHAR_USING_GUN` | Unverified | Unverified | CLEO+ |
| `0E47` | `IS_CHAR_FIGHTING` | Unverified | Unverified | CLEO+ |
| `0E48` | `IS_CHAR_FALLEN_ON_GROUND` | Unverified | Unverified | CLEO+ |
| `0E49` | `IS_CHAR_ENTERING_ANY_CAR` | Unverified | Unverified | CLEO+ |
| `0E4A` | `IS_CHAR_EXITING_ANY_CAR` | Unverified | Unverified | CLEO+ |
| `0E4B` | `IS_CHAR_PLAYING_ANY_SCRIPT_ANIMATION` | Unverified | Unverified | CLEO+ |
| `0E4C` | `IS_CHAR_DOING_ANY_IMPORTANT_TASK` | Unverified | Unverified | CLEO+ |
| `0E4D` | `RANDOM_PERCENT` | Unverified | Unverified | CLEO+ |
| `0E4E` | `DISPLAY_ONSCREEN_TIMER_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E4F` | `DISPLAY_ONSCREEN_TIMER_WITH_STRING_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E50` | `DISPLAY_ONSCREEN_COUNTER_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E51` | `DISPLAY_ONSCREEN_COUNTER_WITH_STRING_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E52` | `DISPLAY_TWO_ONSCREEN_COUNTERS_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E53` | `DISPLAY_TWO_ONSCREEN_COUNTERS_WITH_STRING_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E54` | `CLEAR_ONSCREEN_TIMER_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E55` | `CLEAR_ONSCREEN_COUNTER_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E56` | `SET_ONSCREEN_COUNTER_FLASH_WHEN_FIRST_DISPLAYED_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E57` | `SET_TIMER_BEEP_COUNTDOWN_TIME_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E58` | `SET_ONSCREEN_COUNTER_COLOUR_LOCAL` | Unverified | Unverified | CLEO+ |
| `0E59` | `GET_TRAILER_FROM_CAR` | Unverified | Unverified | CLEO+ |
| `0E5A` | `GET_CAR_FROM_TRAILER` | Unverified | Unverified | CLEO+ |
| `0E5B` | `GET_CAR_DUMMY_COORD` | Unverified | Unverified | CLEO+ |
| `0E5C` | `GET_CHAR_HEALTH_PERCENT` | Unverified | Unverified | CLEO+ |
| `0E5D` | `IS_CHEAT_ACTIVE` | Unverified | Unverified | CLEO+ |
| `0E5E` | `CHANGE_PLAYER_MONEY` | Unverified | Unverified | CLEO+ |
| `0E5F` | `CAR_HORN` | Unverified | Unverified | CLEO+ |
| `0E60` | `SET_CAMERA_CONTROL` | Unverified | Unverified | CLEO+ |
| `0E61` | `SET_CAR_ALARM` | Unverified | Unverified | CLEO+ |
| `0E62` | `DRAW_STRING` | Unverified | Unverified | CLEO+ |
| `0E63` | `DRAW_STRING_EXT` | Unverified | Unverified | CLEO+ |
| `0E64` | `GET_CURRENT_CAMERA_MODE` | Unverified | Unverified | CLEO+ |
| `0E65` | `GET_CAR_COLLISION_INTENSITY` | Unverified | Unverified | CLEO+ |
| `0E66` | `GET_CAR_COLLISION_COORDINATES` | Unverified | Unverified | CLEO+ |
| `0E67` | `IS_AIM_BUTTON_PRESSED` | Unverified | Unverified | CLEO+ |
| `0E68` | `SET_PLAYER_CONTROL_PAD` | Unverified | Unverified | CLEO+ |
| `0E69` | `SET_PLAYER_CONTROL_PAD_MOVEMENT` | Unverified | Unverified | CLEO+ |
| `0E6A` | `MAKE_NOP` | Unverified | Unverified | CLEO+ |
| `0E6B` | `GET_COLPOINT_LIGHTING` | Unverified | Unverified | CLEO+ |
| `0E6C` | `GET_DAY_NIGHT_BALANCE` | Unverified | Unverified | CLEO+ |
| `0E6D` | `GET_UNDERWATERNESS` | Unverified | Unverified | CLEO+ |
| `0E6E` | `IS_SELECT_MENU_JUST_PRESSED` | Unverified | Unverified | CLEO+ |
| `0E6F` | `STREAM_CUSTOM_SCRIPT_FROM_LABEL` | Unverified | Unverified | CLEO+ |
| `0E70` | `GET_LAST_CREATED_CUSTOM_SCRIPT` | Unverified | Unverified | CLEO+ |
| `0E71` | `GET_OBJECT_CENTRE_OF_MASS_TO_BASE_OF_MODEL` | Unverified | Unverified | CLEO+ |
| `0E72` | `CREATE_LIST` | Unverified | Unverified | CLEO+ |
| `0E73` | `DELETE_LIST` | Unverified | Unverified | CLEO+ |
| `0E74` | `LIST_ADD` | Unverified | Unverified | CLEO+ |
| `0E75` | `LIST_REMOVE_VALUE` | Unverified | Unverified | CLEO+ |
| `0E76` | `LIST_REMOVE_INDEX` | Unverified | Unverified | CLEO+ |
| `0E77` | `GET_LIST_SIZE` | Unverified | Unverified | CLEO+ |
| `0E78` | `GET_LIST_VALUE_BY_INDEX` | Unverified | Unverified | CLEO+ |
| `0E79` | `RESET_LIST` | Unverified | Unverified | CLEO+ |
| `0E7A` | `GET_LIST_STRING_VALUE_BY_INDEX` | Unverified | Unverified | CLEO+ |
| `0E7B` | `LIST_ADD_STRING` | Unverified | Unverified | CLEO+ |
| `0E7C` | `LIST_REMOVE_STRING_VALUE` | Unverified | Unverified | CLEO+ |
| `0E7D` | `LIST_REMOVE_INDEX_RANGE` | Unverified | Unverified | CLEO+ |
| `0E7E` | `REVERSE_LIST` | Unverified | Unverified | CLEO+ |
| `0E7F` | `GET_MODEL_TYPE` | Unverified | Unverified | CLEO+ |
| `0E80` | `IS_STRING_EQUAL` | Unverified | Unverified | CLEO+ |
| `0E81` | `IS_STRING_COMMENT` | Unverified | Unverified | CLEO+ |
| `0E82` | `DOES_CAR_HAVE_PART_NODE` | Unverified | Unverified | CLEO+ |
| `0E83` | `GET_CURRENT_CHAR_WEAPONINFO` | Unverified | Unverified | CLEO+ |
| `0E84` | `GET_WEAPONINFO` | Unverified | Unverified | CLEO+ |
| `0E85` | `GET_WEAPONINFO_MODELS` | Unverified | Unverified | CLEO+ |
| `0E86` | `GET_WEAPONINFO_FLAGS` | Unverified | Unverified | CLEO+ |
| `0E87` | `GET_WEAPONINFO_ANIMGROUP` | Unverified | Unverified | CLEO+ |
| `0E88` | `GET_WEAPONINFO_TOTAL_CLIP` | Unverified | Unverified | CLEO+ |
| `0E89` | `GET_WEAPONINFO_FIRE_TYPE` | Unverified | Unverified | CLEO+ |
| `0E8A` | `GET_WEAPONINFO_SLOT` | Unverified | Unverified | CLEO+ |
| `0E8B` | `GET_CHAR_WEAPON_STATE` | Unverified | Unverified | CLEO+ |
| `0E8C` | `GET_CHAR_WEAPON_CLIP` | Unverified | Unverified | CLEO+ |
| `0E8D` | `IS_ANY_FIRE_BUTTON_PRESSED` | Unverified | Unverified | CLEO+ |
| `0E8E` | `GET_CHAR_COLLISION_SURFACE` | Unverified | Unverified | CLEO+ |
| `0E8F` | `GET_CHAR_COLLISION_LIGHTING` | Unverified | Unverified | CLEO+ |
| `0E90` | `GET_CAR_COLLISION_SURFACE` | Unverified | Unverified | CLEO+ |
| `0E91` | `GET_CAR_COLLISION_LIGHTING` | Unverified | Unverified | CLEO+ |
| `0E92` | `IS_CHAR_REALLY_IN_AIR` | Unverified | Unverified | CLEO+ |
| `0E93` | `IS_CAR_REALLY_IN_AIR` | Unverified | Unverified | CLEO+ |
| `0E94` | `IS_OBJECT_REALLY_IN_AIR` | Unverified | Unverified | CLEO+ |
| `0E95` | `SIMULATE_OBJECT_DAMAGE` | Unverified | Unverified | CLEO+ |
| `0E96` | `CLEAR_CHAR_PRIMARY_TASKS` | Unverified | Unverified | CLEO+ |
| `0E97` | `CLEAR_CHAR_SECONDARY_TASKS` | Unverified | Unverified | CLEO+ |
| `0E98` | `REQUEST_PRIORITY_MODEL` | Unverified | Unverified | CLEO+ |
| `0E99` | `LOAD_ALL_PRIORITY_MODELS_NOW` | Unverified | Unverified | CLEO+ |
| `0E9A` | `LOAD_SPECIAL_CHARACTER_FOR_ID` | Unverified | Unverified | CLEO+ |
| `0E9B` | `UNLOAD_SPECIAL_CHARACTER_FROM_ID` | Unverified | Unverified | CLEO+ |
| `0E9C` | `GET_MODEL_BY_NAME` | Unverified | Unverified | CLEO+ |
| `0E9D` | `IS_MODEL_AVAILABLE_BY_NAME` | Unverified | Unverified | CLEO+ |
| `0E9E` | `GET_MODEL_DOESNT_EXIST_IN_RANGE` | Unverified | Unverified | CLEO+ |
| `0E9F` | `REMOVE_ALL_UNUSED_MODELS` | Unverified | Unverified | CLEO+ |
| `0EA0` | `SET_CHAR_SECOND_PLAYER` | Unverified | Unverified | CLEO+ |
| `0EA1` | `DISABLE_SECOND_PLAYER` | Unverified | Unverified | CLEO+ |
| `0EA2` | `FIX_TWO_PLAYERS_SEPARATED_CARS` | Unverified | Unverified | CLEO+ |
| `0EA3` | `REMOVE_MODEL_IF_UNUSED` | Unverified | Unverified | CLEO+ |
| `0EA4` | `IS_CHAR_ON_FIRE` | Unverified | Unverified | CLEO+ |
| `0EA5` | `GET_CLOSEST_COP_NEAR_CHAR` | Unverified | Unverified | CLEO+ |
| `0EA6` | `GET_CLOSEST_COP_NEAR_POS` | Unverified | Unverified | CLEO+ |
| `0EA7` | `GET_ANY_CHAR_NO_SAVE_RECURSIVE` | Unverified | Unverified | CLEO+ |
| `0EA8` | `GET_ANY_CAR_NO_SAVE_RECURSIVE` | Unverified | Unverified | CLEO+ |
| `0EA9` | `GET_ANY_OBJECT_NO_SAVE_RECURSIVE` | Unverified | Unverified | CLEO+ |
| `0EAA` | `SET_CHAR_ARRESTED` | Unverified | Unverified | CLEO+ |
| `0EAB` | `GET_CHAR_PEDSTATE` | Unverified | Unverified | CLEO+ |
| `0EAC` | `GET_CHAR_PROOFS` | Unverified | Unverified | CLEO+ |
| `0EAD` | `GET_CAR_PROOFS` | Unverified | Unverified | CLEO+ |
| `0EAE` | `GET_OBJECT_PROOFS` | Unverified | Unverified | CLEO+ |
| `0EAF` | `IS_CHAR_WEAPON_VISIBLE_SET` | Unverified | Unverified | CLEO+ |
| `0EB0` | `GET_FORCED_WEATHER` | Unverified | Unverified | CLEO+ |
| `0EB1` | `GET_CHAR_STAT_ID` | Unverified | Unverified | CLEO+ |
| `0EB2` | `GET_OFFSET_FROM_CAMERA_IN_WORLD_COORDS` | Unverified | Unverified | CLEO+ |
| `0EB3` | `CONVERT_DIRECTION_TO_QUAT` | Unverified | Unverified | CLEO+ |
| `0EB4` | `SET_CAR_COORDINATES_SIMPLE` | Unverified | Unverified | CLEO+ |
| `0EB5` | `GET_CHAR_DAMAGE_LAST_FRAME` | Unverified | Unverified | CLEO+ |
| `0EB6` | `GET_CAR_WEAPON_DAMAGE_LAST_FRAME` | Unverified | Unverified | CLEO+ |
| `0EB7` | `IS_ON_SCRIPTED_CUTSCENE` | Unverified | Unverified | CLEO+ |
| `0EB8` | `IS_RADAR_VISIBLE` | Unverified | Unverified | CLEO+ |
| `0EB9` | `IS_HUD_VISIBLE` | Unverified | Unverified | CLEO+ |
| `0EBA` | `GET_MODEL_PED_TYPE_AND_STAT` | Unverified | Unverified | CLEO+ |
| `0EBB` | `PASS_TIME` | Unverified | Unverified | CLEO+ |
| `0EBC` | `GENERATE_RANDOM_INT_IN_RANGE_WITH_SEED` | Unverified | Unverified | CLEO+ |
| `0EBD` | `GENERATE_RANDOM_FLOAT_IN_RANGE_WITH_SEED` | Unverified | Unverified | CLEO+ |
| `0EBE` | `LOCATE_CAMERA_DISTANCE_TO_COORDINATES` | Unverified | Unverified | CLEO+ |
| `0EBF` | `GET_FX_SYSTEM_POINTER` | Unverified | Unverified | CLEO+ |
| `0EC0` | `ADD_FX_SYSTEM_PARTICLE` | Unverified | Unverified | CLEO+ |
| `0EC1` | `IS_FX_SYSTEM_AVAILABLE_WITH_NAME` | Unverified | Unverified | CLEO+ |
| `0EC2` | `SET_STRING_UPPER` | Unverified | Unverified | CLEO+ |
| `0EC3` | `SET_STRING_LOWER` | Unverified | Unverified | CLEO+ |
| `0EC4` | `STRING_FIND` | Unverified | Unverified | CLEO+ |
| `0EC5` | `CUT_STRING_AT` | Unverified | Unverified | CLEO+ |
| `0EC6` | `IS_STRING_CHARACTER_AT` | Unverified | Unverified | CLEO+ |
| `0EC7` | `GET_FADE_ALPHA` | Unverified | Unverified | CLEO+ |
| `0EC8` | `GET_CHAR_RANDOM_SEED` | Unverified | Unverified | CLEO+ |
| `0EC9` | `GET_CAR_RANDOM_SEED` | Unverified | Unverified | CLEO+ |
| `0ECA` | `GET_OBJECT_RANDOM_SEED` | Unverified | Unverified | CLEO+ |
| `0ECB` | `GET_CHAR_MOVE_STATE` | Unverified | Unverified | CLEO+ |
| `0ECC` | `DONT_DELETE_CHAR_UNTIL_TIME` | Unverified | Unverified | CLEO+ |
| `0ECD` | `DONT_DELETE_CAR_UNTIL_TIME` | Unverified | Unverified | CLEO+ |
| `0ECE` | `GET_TIME_CHAR_IS_DEAD` | Unverified | Unverified | CLEO+ |
| `0ECF` | `GET_TIME_CAR_IS_DEAD` | Unverified | Unverified | CLEO+ |
| `0ED0` | `RETURN_SCRIPT_EVENT` | Unverified | Unverified | CLEO+ |
| `0ED1` | `SET_SCRIPT_EVENT_SAVE_CONFIRMATION` | Unverified | Unverified | CLEO+ |
| `0ED2` | `SET_SCRIPT_EVENT_CHAR_DELETE` | Unverified | Unverified | CLEO+ |
| `0ED3` | `SET_SCRIPT_EVENT_CHAR_CREATE` | Unverified | Unverified | CLEO+ |
| `0ED4` | `SET_SCRIPT_EVENT_CAR_DELETE` | Unverified | Unverified | CLEO+ |
| `0ED5` | `SET_SCRIPT_EVENT_CAR_CREATE` | Unverified | Unverified | CLEO+ |
| `0ED6` | `SET_SCRIPT_EVENT_OBJECT_DELETE` | Unverified | Unverified | CLEO+ |
| `0ED7` | `SET_SCRIPT_EVENT_OBJECT_CREATE` | Unverified | Unverified | CLEO+ |
| `0ED8` | `SET_SCRIPT_EVENT_ON_MENU` | Unverified | Unverified | CLEO+ |
| `0ED9` | `SET_CHAR_IGNORE_DAMAGE_ANIMS` | Unverified | Unverified | CLEO+ |
| `0EDA` | `SET_SCRIPT_EVENT_CHAR_PROCESS` | Unverified | Unverified | CLEO+ |
| `0EDB` | `SET_SCRIPT_EVENT_CAR_PROCESS` | Unverified | Unverified | CLEO+ |
| `0EDC` | `SET_SCRIPT_EVENT_OBJECT_PROCESS` | Unverified | Unverified | CLEO+ |
| `0EDD` | `SET_SCRIPT_EVENT_BUILDING_PROCESS` | Unverified | Unverified | CLEO+ |
| `0EDE` | `SET_SCRIPT_EVENT_CHAR_DAMAGE` | Unverified | Unverified | CLEO+ |
| `0EDF` | `SET_SCRIPT_EVENT_CAR_WEAPON_DAMAGE` | Unverified | Unverified | CLEO+ |
| `0EE0` | `SET_SCRIPT_EVENT_BULLET_IMPACT` | Unverified | Unverified | CLEO+ |
| `0EE1` | `GET_COLPOINT_COORDINATES` | Unverified | Unverified | CLEO+ |
| `0EE2` | `READ_STRUCT_OFFSET_MULTI` | Unverified | Unverified | CLEO+ |
| `0EE3` | `WRITE_STRUCT_OFFSET_MULTI` | Unverified | Unverified | CLEO+ |
| `0EE4` | `LOCATE_CHAR_DISTANCE_TO_CHAR` | Unverified | Unverified | CLEO+ |
| `0EE5` | `LOCATE_CHAR_DISTANCE_TO_CAR` | Unverified | Unverified | CLEO+ |
| `0EE6` | `LOCATE_CHAR_DISTANCE_TO_OBJECT` | Unverified | Unverified | CLEO+ |
| `0EE7` | `LOCATE_CAR_DISTANCE_TO_OBJECT` | Unverified | Unverified | CLEO+ |
| `0EE8` | `LOCATE_CAR_DISTANCE_TO_CAR` | Unverified | Unverified | CLEO+ |
| `0EE9` | `LOCATE_OBJECT_DISTANCE_TO_OBJECT` | Unverified | Unverified | CLEO+ |
| `0EEA` | `LOCATE_CHAR_DISTANCE_TO_COORDINATES` | Unverified | Unverified | CLEO+ |
| `0EEB` | `LOCATE_CAR_DISTANCE_TO_COORDINATES` | Unverified | Unverified | CLEO+ |
| `0EEC` | `LOCATE_OBJECT_DISTANCE_TO_COORDINATES` | Unverified | Unverified | CLEO+ |
| `0EED` | `LOCATE_ENTITY_DISTANCE_TO_ENTITY` | Unverified | Unverified | CLEO+ |
| `0EEE` | `GET_ENTITY_COORDINATES` | Unverified | Unverified | CLEO+ |
| `0EEF` | `GET_ENTITY_HEADING` | Unverified | Unverified | CLEO+ |
| `0EF0` | `GET_COORD_FROM_ANGLED_DISTANCE` | Unverified | Unverified | CLEO+ |
| `0EF1` | `PERLIN_NOISE_FRACTAL_2D` | Unverified | Unverified | CLEO+ |
| `0EF2` | `PERLIN_NOISE_FRACTAL_3D` | Unverified | Unverified | CLEO+ |
| `0EF3` | `LERP` | Unverified | Unverified | CLEO+ |
| `0EF4` | `CLAMP_FLOAT` | Unverified | Unverified | CLEO+ |
| `0EF5` | `IS_CAR_OWNED_BY_PLAYER` | Unverified | Unverified | CLEO+ |
| `0EF6` | `SET_CAR_OWNED_BY_PLAYER` | Unverified | Unverified | CLEO+ |
| `0EF7` | `CLAMP_INT` | Unverified | Unverified | CLEO+ |
| `0EF8` | `GET_MODEL_INFO` | Unverified | Unverified | CLEO+ |
| `0EF9` | `GET_CAR_ANIMGROUP` | Unverified | Unverified | CLEO+ |
| `0EFA` | `GET_CHAR_FEAR` | Unverified | Unverified | CLEO+ |
| `0EFB` | `IS_CAR_CONVERTIBLE` | Unverified | Unverified | CLEO+ |
| `0EFC` | `GET_CAR_VALUE` | Unverified | Unverified | CLEO+ |
| `0EFD` | `GET_CAR_PEDALS` | Unverified | Unverified | CLEO+ |
| `0EFE` | `GET_LOADED_LIBRARY` | Unverified | Unverified | CLEO+ |
| `0EFF` | `GET_CHAR_SIMPLEST_ACTIVE_TASK` | Unverified | Unverified | CLEO+ |
| `0F00` | `LOAD_SPECIAL_MODEL` | Unverified | Unverified | CLEO+ |
| `0F01` | `REMOVE_SPECIAL_MODEL` | Unverified | Unverified | CLEO+ |
| `0F02` | `CREATE_RENDER_OBJECT_TO_CHAR_BONE_FROM_SPECIAL` | Unverified | Unverified | CLEO+ |
| `0F03` | `CREATE_RENDER_OBJECT_TO_OBJECT` | Unverified | Unverified | CLEO+ |
| `0F04` | `CREATE_RENDER_OBJECT_TO_OBJECT_FROM_SPECIAL` | Unverified | Unverified | CLEO+ |
| `0F05` | `GET_SPECIAL_MODEL_DATA` | Unverified | Unverified | CLEO+ |
| `0F06` | `REPLACE_LIST_VALUE_BY_INDEX` | Unverified | Unverified | CLEO+ |
| `0F07` | `REPLACE_LIST_STRING_VALUE_BY_INDEX` | Unverified | Unverified | CLEO+ |
| `0F08` | `INSERT_LIST_VALUE_BY_INDEX` | Unverified | Unverified | CLEO+ |
| `0F09` | `INSERT_LIST_STRING_VALUE_BY_INDEX` | Unverified | Unverified | CLEO+ |
| `0F0A` | `RETURN_TIMES` | Unverified | Unverified | CLEO+ |
| `0F0B` | `SET_SCRIPT_EVENT_BEFORE_GAME_PROCESS` | Unverified | Unverified | CLEO+ |
| `0F0C` | `SET_SCRIPT_EVENT_AFTER_GAME_PROCESS` | Unverified | Unverified | CLEO+ |
| `0F0D` | `SET_MATRIX_LOOK_DIRECTION` | Unverified | Unverified | CLEO+ |
| `0F0E` | `GET_THIRD_PERSON_CAMERA_TARGET` | Unverified | Unverified | CLEO+ |
| `0F0F` | `GET_DISTANCE_MULTIPLIER` | Unverified | Unverified | CLEO+ |
| `0F10` | `GET_ACTIVE_CAMERA_ROTATION` | Unverified | Unverified | CLEO+ |
| `0F11` | `GET_CLOSEST_WATER_DISTANCE` | Unverified | Unverified | CLEO+ |
| `0F12` | `GET_CAMERA_STRUCT` | Unverified | Unverified | CLEO+ |
| `0F13` | `GET_TIME_NOT_TOUCHING_PAD` | Unverified | Unverified | CLEO+ |
| `0F14` | `GET_CAMERA_ROTATION_INPUT_VALUES` | Unverified | Unverified | CLEO+ |
| `0F15` | `SET_CAMERA_ROTATION_INPUT_VALUES` | Unverified | Unverified | CLEO+ |
| `0F16` | `SET_ON_MISSION` | Unverified | Unverified | CLEO+ |
| `0F17` | `GET_MODEL_NAME_POINTER` | Unverified | Unverified | CLEO+ |

<a id="extension-3"></a>
### NewOpcodes (115)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0D00` | `MULTIPLY_MATRICES` | Unverified | Unverified | NewOpcodes |
| `0D01` | `ROTATE_MATRIX_ON_AXIS` | Unverified | Unverified | NewOpcodes |
| `0D02` | `GET_MATRIX_X_ANGLE` | Unverified | Unverified | NewOpcodes |
| `0D03` | `GET_MATRIX_Y_ANGLE` | Unverified | Unverified | NewOpcodes |
| `0D04` | `GET_MATRIX_Z_ANGLE` | Unverified | Unverified | NewOpcodes |
| `0D05` | `SET_MATRIX_POSITION` | Unverified | Unverified | NewOpcodes |
| `0D06` | `GET_MATRIX_POSITION` | Unverified | Unverified | NewOpcodes |
| `0D07` | `GET_COORDS_OFFSETS_RELATIVE_TO_MATRIX` | Unverified | Unverified | NewOpcodes |
| `0D08` | `SET_MATRIX_ROTATION` | Unverified | Unverified | NewOpcodes |
| `0D09` | `COPY_MATRIX` | Unverified | Unverified | NewOpcodes |
| `0D0A` | `GET_OFFSET_FROM_MATRIX_IN_WORLD_COORDS` | Unverified | Unverified | NewOpcodes |
| `0D0B` | `GET_CHAR_BONE_MATRIX` | Unverified | Unverified | NewOpcodes |
| `0D0C` | `GET_CAR_COMPONENT_MATRIX` | Unverified | Unverified | NewOpcodes |
| `0D0D` | `GET_CAR_COMPONENT` | Unverified | Unverified | NewOpcodes |
| `0D0E` | `SET_CAR_COMPONENT_STATE` | Unverified | Unverified | NewOpcodes |
| `0D0F` | `SET_CAR_MODEL_ALPHA` | Unverified | Unverified | NewOpcodes |
| `0D10` | `SET_CHAR_MODEL_ALPHA` | Unverified | Unverified | NewOpcodes |
| `0D11` | `SET_OBJECT_MODEL_ALPHA` | Unverified | Unverified | NewOpcodes |
| `0D12` | `SET_CAR_COMPONENT_MODEL_ALPHA` | Unverified | Unverified | NewOpcodes |
| `0D13` | `SET_MATRIX_X_ROTATION` | Unverified | Unverified | NewOpcodes |
| `0D14` | `SET_MATRIX_Y_ROTATION` | Unverified | Unverified | NewOpcodes |
| `0D15` | `SET_MATRIX_Z_ROTATION` | Unverified | Unverified | NewOpcodes |
| `0D16` | `SET_MATRIX_ROTATION_FROM_QUAT` | Unverified | Unverified | NewOpcodes |
| `0D17` | `SET_QUAT_FROM_MATRIX` | Unverified | Unverified | NewOpcodes |
| `0D18` | `ROTATE_QUAT_ON_AXIS` | Unverified | Unverified | NewOpcodes |
| `0D19` | `GET_NORMALISED_QUAT` | Unverified | Unverified | NewOpcodes |
| `0D1A` | `MULTIPLY_QUATS` | Unverified | Unverified | NewOpcodes |
| `0D1B` | `GET_ENTITY_TYPE_AND_CLASS` | Unverified | Unverified | NewOpcodes |
| `0D1C` | `NORMALISE_VECTOR` | Unverified | Unverified | NewOpcodes |
| `0D1D` | `INTERPOLATE_MATRIX` | Unverified | Unverified | NewOpcodes |
| `0D1E` | `QUAT_SLERP` | Unverified | Unverified | NewOpcodes |
| `0D1F` | `GET_COMPONENT_CHILD_COMPONENT` | Unverified | Unverified | NewOpcodes |
| `0D20` | `GET_COMPONENT_NEXT_COMPONENT` | Unverified | Unverified | NewOpcodes |
| `0D21` | `GET_COMPONENT_NAME` | Unverified | Unverified | NewOpcodes |
| `0D22` | `GET_COMPONENT_WORLD_MATRIX` | Unverified | Unverified | NewOpcodes |
| `0D23` | `GET_COMPONENT_MODELLING_MATRIX` | Unverified | Unverified | NewOpcodes |
| `0D24` | `INITIALISE_QUAT` | Unverified | Unverified | NewOpcodes |
| `0D25` | `INITIALISE_MATRIX` | Unverified | Unverified | NewOpcodes |
| `0D26` | `INITIALISE_VECTOR` | Unverified | Unverified | NewOpcodes |
| `0D27` | `MEMCPY` | Unverified | Unverified | NewOpcodes |
| `0D28` | `GET_VECTOR_ELEMENTS` | Unverified | Unverified | NewOpcodes |
| `0D29` | `GET_QUAT_ELEMENTS` | Unverified | Unverified | NewOpcodes |
| `0D2A` | `GET_CAR_NUM_COLLIDED_ENTITIES` | Unverified | Unverified | NewOpcodes |
| `0D2B` | `GET_CHAR_NUM_COLLIDED_ENTITIES` | Unverified | Unverified | NewOpcodes |
| `0D2C` | `GET_OBJECT_NUM_COLLIDED_ENTITIES` | Unverified | Unverified | NewOpcodes |
| `0D2D` | `GET_LOCAL_TIME` | Unverified | Unverified | NewOpcodes |
| `0D2E` | `SET_THREAD_VAR` | Unverified | Unverified | NewOpcodes |
| `0D2F` | `GET_THREAD_VAR` | Unverified | Unverified | NewOpcodes |
| `0D30` | `GET_CHAR_BONE` | Unverified | Unverified | NewOpcodes |
| `0D31` | `GET_BONE_OFFSET` | Unverified | Unverified | NewOpcodes |
| `0D32` | `GET_BONE_QUAT` | Unverified | Unverified | NewOpcodes |
| `0D33` | `SET_CAR_DOOR_WINDOW_STATE` | Unverified | Unverified | NewOpcodes |
| `0D34` | `GET_CAR_COLLIDED_ENTITIES` | Unverified | Unverified | NewOpcodes |
| `0D35` | `GET_CHAR_COLLIDED_ENTITIES` | Unverified | Unverified | NewOpcodes |
| `0D36` | `GET_OBJECT_COLLIDED_ENTITIES` | Unverified | Unverified | NewOpcodes |
| `0D37` | `SET_STRUCT_PARAM` | Unverified | Unverified | NewOpcodes |
| `0D38` | `GET_STRUCT_PARAM` | Unverified | Unverified | NewOpcodes |
| `0D39` | `GET_CHAR_MAX_HEALTH` | Unverified | Unverified | NewOpcodes |
| `0D3A` | `GET_COLLISION_BETWEEN_POINTS` | Unverified | Unverified | NewOpcodes |
| `0D3B` | `GET_COL_DATA_NORMAL_VECTOR` | Unverified | Unverified | NewOpcodes |
| `0D3C` | `GET_COL_DATA_SURFACE` | Unverified | Unverified | NewOpcodes |
| `0D3D` | `GET_COL_DATA_LIGHTING` | Unverified | Unverified | NewOpcodes |
| `0D3E` | `GET_COL_DATA_DEPTH` | Unverified | Unverified | NewOpcodes |
| `0D3F` | `FIND_INTERSECTION_BETWEEN_CIRCLES` | Unverified | Unverified | NewOpcodes |
| `0D40` | `DRAW_SHAPE` | Unverified | Unverified | NewOpcodes |
| `0D41` | `SETUP_SHAPE_VERTEX` | Unverified | Unverified | NewOpcodes |
| `0D42` | `LOAD_TXD` | Unverified | Unverified | NewOpcodes |
| `0D43` | `GET_TXD_ID` | Unverified | Unverified | NewOpcodes |
| `0D44` | `FIND_TEXTURE_IN_TXD_WITH_NAME` | Unverified | Unverified | NewOpcodes |
| `0D45` | `ROTATE_SHAPE_VERTICES` | Unverified | Unverified | NewOpcodes |
| `0D46` | `FIND_TEXTURE_IN_TXD_WITH_ID` | Unverified | Unverified | NewOpcodes |
| `0D47` | `GET_MODEL_TXD_ID` | Unverified | Unverified | NewOpcodes |
| `0D48` | `GET_MODEL_CRC` | Unverified | Unverified | NewOpcodes |
| `0D49` | `STRING_CMP` | Unverified | Unverified | NewOpcodes |
| `0D4A` | `STRING_CAT` | Unverified | Unverified | NewOpcodes |
| `0D4B` | `STRING_STR` | Unverified | Unverified | NewOpcodes |
| `0D4C` | `STRING_LEN` | Unverified | Unverified | NewOpcodes |
| `0D4D` | `STRING_CPY` | Unverified | Unverified | NewOpcodes |
| `0D4E` | `GET_STRUCT_FIELD` | Unverified | Unverified | NewOpcodes |
| `0D4F` | `SET_STRUCT_FIELD` | Unverified | Unverified | NewOpcodes |
| `0D50` | `DRAW_TEMPORARY_SHADOW` | Unverified | Unverified | NewOpcodes |
| `0D51` | `DRAW_PERMANENT_SHADOW` | Unverified | Unverified | NewOpcodes |
| `0D52` | `DRAW_TEMPORARY_LIGHT` | Unverified | Unverified | NewOpcodes |
| `0D53` | `DRAW_TEMPORARY_CORONA` | Unverified | Unverified | NewOpcodes |
| `0D54` | `DRAW_TEMPORARY_CORONA_EX` | Unverified | Unverified | NewOpcodes |
| `0D55` | `GET_SUN_COLORS` | Unverified | Unverified | NewOpcodes |
| `0D56` | `GET_SUN_SCREEN_COORS` | Unverified | Unverified | NewOpcodes |
| `0D57` | `GET_SUN_WORLD_COORS` | Unverified | Unverified | NewOpcodes |
| `0D58` | `GET_SUN_SIZE` | Unverified | Unverified | NewOpcodes |
| `0D59` | `GET_CURRENT_WEATHER` | Unverified | Unverified | NewOpcodes |
| `0D5A` | `GET_TRAFFICLIGHTS_CURRENT_COLOR` | Unverified | Unverified | NewOpcodes |
| `0D5B` | `DRAW_SPOTLIGHT` | Unverified | Unverified | NewOpcodes |
| `0D5C` | `GET_CAR_LIGHT_DAMAGE_STATUS` | Unverified | Unverified | NewOpcodes |
| `0D5D` | `SET_CAR_LIGHT_DAMAGE_STATUS` | Unverified | Unverified | NewOpcodes |
| `0D5E` | `GET_VEHICLE_CLASS_AND_SUBCLASS` | Unverified | Unverified | NewOpcodes |
| `0D5F` | `GET_VEHICLE_DUMMY_POSN` | Unverified | Unverified | NewOpcodes |
| `0D60` | `CREATE_PROJECTILE` | Unverified | Unverified | NewOpcodes |
| `0D61` | `LOAD_TEXTURE_FROM_BMP_FILE` | Unverified | Unverified | NewOpcodes |
| `0D64` | `LOAD_TEXTURE_FROM_PNG_FILE` | Unverified | Unverified | NewOpcodes |
| `0D65` | `PRINT_TEMPORARY_TEXT` | Unverified | Unverified | NewOpcodes |
| `0D66` | `PRINT_TEMPORARY_TEXT_EX` | Unverified | Unverified | NewOpcodes |
| `0D72` | `GET_GAME_VOLUME` | Unverified | Unverified | NewOpcodes |
| `0D73` | `GET_SCREEN_WIDTH_AND_HEIGHT` | Unverified | Unverified | NewOpcodes |
| `0D74` | `GET_COMPONENT_PARENT_COMPONENT` | Unverified | Unverified | NewOpcodes |
| `0D75` | `GET_COMPONENT_NUM_OBJECTS` | Unverified | Unverified | NewOpcodes |
| `0D76` | `GET_COMPONENT_OBJECT` | Unverified | Unverified | NewOpcodes |
| `0D77` | `HIDE_OBJECT_ATOMIC` | Unverified | Unverified | NewOpcodes |
| `0D78` | `GET_OBJECT_ATOMIC_FLAG` | Unverified | Unverified | NewOpcodes |
| `0D79` | `SET_OBJECT_ATOMIC_FLAG` | Unverified | Unverified | NewOpcodes |
| `0D7A` | `GET_OBJECT_ATOMIC_NUM_MATERIALS` | Unverified | Unverified | NewOpcodes |
| `0D7B` | `GET_OBJECT_ATOMIC_MATERIAL_TEXTURE` | Unverified | Unverified | NewOpcodes |
| `0D7C` | `LOAD_TEXTURE_FROM_DDS_FILE` | Unverified | Unverified | NewOpcodes |
| `0D7D` | `CLEAN_LOADED_TEXTURE` | Unverified | Unverified | NewOpcodes |
| `0D7E` | `DRAW_2D_SPRITE` | Unverified | Unverified | NewOpcodes |
| `0D7F` | `DRAW_2D_SPRITE_WITH_GRADIENT` | Unverified | Unverified | NewOpcodes |

<a id="extension-4"></a>
### SAMPFUNCS (382)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0AF6` | `SAMP_FORCE_SPAWN_MY_PLAYER` | Unverified | Unverified | SAMPFUNCS |
| `0AF7` | `SAMP_GET_BASE_ADDRESS` | Unverified | Unverified | SAMPFUNCS |
| `0AF8` | `SAMP_ADD_MESSAGE_TO_CHAT` | Unverified | Unverified | SAMPFUNCS |
| `0AF9` | `SAMP_SEND_CHAT_MESSAGE` | Unverified | Unverified | SAMPFUNCS |
| `0AFA` | `SAMP_IS_AVAILABLE` | Unverified | Unverified | SAMPFUNCS |
| `0AFB` | `SAMP_SEND_REQUEST_CLASS` | Unverified | Unverified | SAMPFUNCS |
| `0AFC` | `SAMP_SEND_SCM_EVENT` | Unverified | Unverified | SAMPFUNCS |
| `0AFD` | `SAMP_SET_SPECIAL_ACTION` | Unverified | Unverified | SAMPFUNCS |
| `0AFE` | `SAMP_SEND_DEATH_BY_PLAYER` | Unverified | Unverified | SAMPFUNCS |
| `0AFF` | `SAMP_GET_CAR_BY_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B20` | `SAMP_GET_PLAYER_CHAR_BY_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B21` | `SAMP_IS_CHAT_INPUT_VISIBLE` | Unverified | Unverified | SAMPFUNCS |
| `0B22` | `SAMP_SET_SEND_RATE` | Unverified | Unverified | SAMPFUNCS |
| `0B23` | `SAMP_IS_REMOTE_PLAYER_CONNECTED` | Unverified | Unverified | SAMPFUNCS |
| `0B24` | `SAMP_GET_PLAYER_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0B25` | `SAMP_GET_PLAYER_HEALTH` | Unverified | Unverified | SAMPFUNCS |
| `0B26` | `SAMP_GET_PLAYER_ARMOR` | Unverified | Unverified | SAMPFUNCS |
| `0B27` | `SAMP_SET_GAMESTATE` | Unverified | Unverified | SAMPFUNCS |
| `0B28` | `SAMP_SEND_DISCONNECTED` | Unverified | Unverified | SAMPFUNCS |
| `0B29` | `SAMP_SET_MY_NICKNAME` | Unverified | Unverified | SAMPFUNCS |
| `0B2A` | `SAMP_GET_PLAYER_PING` | Unverified | Unverified | SAMPFUNCS |
| `0B2B` | `SAMP_GET_PLAYER_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B2C` | `SAMP_GET_CAR_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B2D` | `SAMP_WRITE_SAMP_MEMORY_WITH_OFFSET` | Unverified | Unverified | SAMPFUNCS |
| `0B2E` | `SAMP_READ_SAMP_MEMORY_WITH_OFFSET` | Unverified | Unverified | SAMPFUNCS |
| `0B2F` | `SAMP_GET_STREAMED_OUT_PLAYER_COORDS` | Unverified | Unverified | SAMPFUNCS |
| `0B30` | `SAMP_SEND_ENTER_CAR` | Unverified | Unverified | SAMPFUNCS |
| `0B31` | `SAMP_SEND_EXIT_CAR` | Unverified | Unverified | SAMPFUNCS |
| `0B32` | `SAMP_SEND_SPAWN` | Unverified | Unverified | SAMPFUNCS |
| `0B33` | `SAMP_SEND_DAMAGE_CAR` | Unverified | Unverified | SAMPFUNCS |
| `0B34` | `SAMP_HOOK_CHAT_COMMAND_AS_LOCAL` | Unverified | Unverified | SAMPFUNCS |
| `0B35` | `SF_GET_PARAMS_OF_LAST_TRIGGERED_COMMAND` | Unverified | Unverified | SAMPFUNCS |
| `0B36` | `SAMP_GET_PLAYER_NICKNAME` | Unverified | Unverified | SAMPFUNCS |
| `0B37` | `SAMP_GET_PLAYER_COLOR` | Unverified | Unverified | SAMPFUNCS |
| `0B38` | `SAMP_CONNECT` | Unverified | Unverified | SAMPFUNCS |
| `0B39` | `SAMP_GET_SERVER_ADDRESS` | Unverified | Unverified | SAMPFUNCS |
| `0B3A` | `SAMP_GET_SERVER_NAME` | Unverified | Unverified | SAMPFUNCS |
| `0B3B` | `SAMP_SHOW_DIALOG` | Unverified | Unverified | SAMPFUNCS |
| `0B3C` | `SAMP_HAS_DIALOG_RESPONDED` | Unverified | Unverified | SAMPFUNCS |
| `0B3D` | `SAMP_RAKNET_CREATE_BITSTREAM` | Unverified | Unverified | SAMPFUNCS |
| `0B3E` | `SAMP_RAKNET_DELETE_BITSTREAM` | Unverified | Unverified | SAMPFUNCS |
| `0B3F` | `SAMP_RAKNET_RESET_BITSTREAM` | Unverified | Unverified | SAMPFUNCS |
| `0B40` | `SAMP_RAKNET_BITSTREAM_WRITE` | Unverified | Unverified | SAMPFUNCS |
| `0B41` | `SAMP_RAKNET_SEND_RPC_WITH_PARAMS` | Unverified | Unverified | SAMPFUNCS |
| `0B42` | `SAMP_RAKNET_SEND_PACKET_WITH_PARAMS` | Unverified | Unverified | SAMPFUNCS |
| `0B43` | `SF_COMMAND_RETURN` | Unverified | Unverified | SAMPFUNCS |
| `0B44` | `SAMP_CREATE_3D_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B45` | `SAMP_DELETE_3D_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B46` | `SAMP_DOES_3D_TEXT_EXIST` | Unverified | Unverified | SAMPFUNCS |
| `0B47` | `SAMP_CLOSE_ACTIVE_DIALOG_WITH_BUTTON` | Unverified | Unverified | SAMPFUNCS |
| `0B48` | `SAMP_GET_ACTIVE_DIALOG_SELECTED_LIST_ITEM` | Unverified | Unverified | SAMPFUNCS |
| `0B49` | `SAMP_SELECT_ACTIVE_DIALOG_LIST_ITEM` | Unverified | Unverified | SAMPFUNCS |
| `0B4A` | `SAMP_GET_ACTIVE_DIALOG_EDITBOX_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B4B` | `SAMP_SET_ACTIVE_DIALOG_EDITBOX_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B4C` | `SAMP_IS_DIALOG_ACTIVE` | Unverified | Unverified | SAMPFUNCS |
| `0B4D` | `SAMP_GET_DIALOG_STYLE` | Unverified | Unverified | SAMPFUNCS |
| `0B4E` | `SAMP_GET_DIALOG_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B4F` | `SAMP_GET_GAMESTATE` | Unverified | Unverified | SAMPFUNCS |
| `0B50` | `SAMP_GET_OBJECT_BY_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B51` | `SAMP_GET_PICKUP_BY_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B52` | `SAMP_GET_OBJECT_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B53` | `SAMP_GET_PICKUP_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B54` | `SAMP_GET_DIALOG_LIST_ITEMS_COUNT` | Unverified | Unverified | SAMPFUNCS |
| `0B55` | `SF_WORLD_COORDS_TO_WINDOW_SCREEN_COORDS` | Unverified | Unverified | SAMPFUNCS |
| `0B56` | `SF_SET_BUTTON` | Unverified | Unverified | SAMPFUNCS |
| `0B57` | `SAMP_GET_PLAYER_ANIMATION` | Unverified | Unverified | SAMPFUNCS |
| `0B58` | `SAMP_GET_ANIMATION_NAME` | Unverified | Unverified | SAMPFUNCS |
| `0B59` | `SAMP_GET_ANIMATION_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B5A` | `SF_GET_SCREEN_RESOLUTION` | Unverified | Unverified | SAMPFUNCS |
| `0B5B` | `SAMP_GET_DIALOG_LIST_ITEM_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B5C` | `SAMP_IS_PLAYER_PAUSED` | Unverified | Unverified | SAMPFUNCS |
| `0B5D` | `SAMP_SET_CURSOR_VISIBILITY` | Unverified | Unverified | SAMPFUNCS |
| `0B5E` | `SF_GET_CURSOR_COORD` | Unverified | Unverified | SAMPFUNCS |
| `0B5F` | `SF_WINDOW_SCREEN_COORDS_TO_GAME_SCREEN_COORDS` | Unverified | Unverified | SAMPFUNCS |
| `0B60` | `SF_GAME_SCREEN_COORDS_TO_WINDOW_SCREEN_COORDS` | Unverified | Unverified | SAMPFUNCS |
| `0B61` | `SAMP_IS_MY_PLAYER_SPAWNED` | Unverified | Unverified | SAMPFUNCS |
| `0B62` | `SAMP_GET_PLAYER_SPECIAL_ACTION` | Unverified | Unverified | SAMPFUNCS |
| `0B63` | `SAMP_UNHOOK_LOCAL_CHAT_COMMAND` | Unverified | Unverified | SAMPFUNCS |
| `0B64` | `SAMP_IS_PLAYER_NPC` | Unverified | Unverified | SAMPFUNCS |
| `0B65` | `SAMP_GET_PLAYER_SCORE` | Unverified | Unverified | SAMPFUNCS |
| `0B66` | `SF_HEX_TO_ARGB` | Unverified | Unverified | SAMPFUNCS |
| `0B67` | `SF_ARGB_TO_HEX` | Unverified | Unverified | SAMPFUNCS |
| `0B68` | `SF_D3D_DRAW_LINE` | Unverified | Unverified | SAMPFUNCS |
| `0B69` | `SF_D3D_DRAW_BORDERLESS_BOX` | Unverified | Unverified | SAMPFUNCS |
| `0B6A` | `SF_D3D_DRAW_BORDERED_BOX` | Unverified | Unverified | SAMPFUNCS |
| `0B6B` | `SF_D3D_GET_DRAW_WIDTH_OF_TEXT_WITH_FONT` | Unverified | Unverified | SAMPFUNCS |
| `0B6C` | `SF_D3D_GET_FONT_DRAW_HEIGHT` | Unverified | Unverified | SAMPFUNCS |
| `0B6D` | `SF_D3D_CREATE_FONT` | Unverified | Unverified | SAMPFUNCS |
| `0B6E` | `SF_D3D_DELETE_FONT` | Unverified | Unverified | SAMPFUNCS |
| `0B6F` | `SF_D3D_DRAW_TEXT_WITH_FONT` | Unverified | Unverified | SAMPFUNCS |
| `0B70` | `SF_D3D_DRAW_POLYGON` | Unverified | Unverified | SAMPFUNCS |
| `0B71` | `SF_D3D_LOAD_TEXTURE_FROM_FILE` | Unverified | Unverified | SAMPFUNCS |
| `0B72` | `SF_D3D_RELEASE_TEXTURE` | Unverified | Unverified | SAMPFUNCS |
| `0B73` | `SF_D3D_DRAW_TEXTURE` | Unverified | Unverified | SAMPFUNCS |
| `0B74` | `SAMP_SET_CHAT_LINE` | Unverified | Unverified | SAMPFUNCS |
| `0B75` | `SAMP_GET_CHAT_LINE` | Unverified | Unverified | SAMPFUNCS |
| `0B76` | `SAMP_SET_CHAT_INPUT_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B77` | `SAMP_GET_CHAT_INPUT_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B78` | `SF_LOG_TO_CONSOLE` | Unverified | Unverified | SAMPFUNCS |
| `0B79` | `SAMP_SET_CHAT_INPUT_VISIBILITY` | Unverified | Unverified | SAMPFUNCS |
| `0B7A` | `SAMP_GET_RAKCLIENT_INTERFACE` | Unverified | Unverified | SAMPFUNCS |
| `0B7B` | `SAMP_GET_RAKPEER` | Unverified | Unverified | SAMPFUNCS |
| `0B7C` | `SAMP_GET_RAKCLIENT_FUNC_BY_INDEX` | Unverified | Unverified | SAMPFUNCS |
| `0B7D` | `SAMP_GET_RPC_FUNC_BY_INDEX` | Unverified | Unverified | SAMPFUNCS |
| `0B7E` | `SAMP_GET_RPC_NODE_BY_INDEX` | Unverified | Unverified | SAMPFUNCS |
| `0B7F` | `SAMP_GET_INFO_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0B80` | `SF_DXUT_CREATE_DIALOG` | Unverified | Unverified | SAMPFUNCS |
| `0B81` | `SF_DXUT_DIALOG_POP` | Unverified | Unverified | SAMPFUNCS |
| `0B82` | `SF_DXUT_DIALOG_ADD_BUTTON` | Unverified | Unverified | SAMPFUNCS |
| `0B83` | `SF_DXUT_DIALOG_ADD_CHECKBOX` | Unverified | Unverified | SAMPFUNCS |
| `0B84` | `SF_DXUT_DIALOG_SET_COORDS_AND_DIMS` | Unverified | Unverified | SAMPFUNCS |
| `0B85` | `SF_DXUT_DIALOG_GET_COORDS_AND_DIMS` | Unverified | Unverified | SAMPFUNCS |
| `0B86` | `SF_DXUT_DIALOG_SET_VISIBILITY` | Unverified | Unverified | SAMPFUNCS |
| `0B87` | `SF_DXUT_DIALOG_IS_VISIBLE` | Unverified | Unverified | SAMPFUNCS |
| `0B88` | `SF_DXUT_DIALOG_ADD_EDITBOX` | Unverified | Unverified | SAMPFUNCS |
| `0B89` | `SF_DXUT_DIALOG_GET_TEXT_OF_CONTROL` | Unverified | Unverified | SAMPFUNCS |
| `0B8A` | `SAMP_RAKNET_SEND_RPC` | Unverified | Unverified | SAMPFUNCS |
| `0B8B` | `SAMP_RAKNET_SEND_PACKET` | Unverified | Unverified | SAMPFUNCS |
| `0B8C` | `SAMP_IS_CURSOR_ACTIVE` | Unverified | Unverified | SAMPFUNCS |
| `0B8D` | `SAMP_SET_CURSOR_MODE` | Unverified | Unverified | SAMPFUNCS |
| `0B8E` | `SAMP_GET_CURSOR_MODE` | Unverified | Unverified | SAMPFUNCS |
| `0B8F` | `SF_WINDOW_SCREEN_COORDS_TO_WORLD_COORDS` | Unverified | Unverified | SAMPFUNCS |
| `0B90` | `SF_DXUT_DIALOG_SET_VISIBILITY_OF_CONTROL` | Unverified | Unverified | SAMPFUNCS |
| `0B91` | `SF_DXUT_DIALOG_ADD_STATIC_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B92` | `SF_DXUT_DIALOG_IS_CHECKBOX_CHECKED` | Unverified | Unverified | SAMPFUNCS |
| `0B93` | `SF_DXUT_DIALOG_SET_BACKGROUND_COLOR` | Unverified | Unverified | SAMPFUNCS |
| `0B94` | `SF_DXUT_DIALOG_SET_TEXT_OF_CONTROL` | Unverified | Unverified | SAMPFUNCS |
| `0B95` | `SF_DXUT_DIALOG_IS_CONTROL_VISIBLE` | Unverified | Unverified | SAMPFUNCS |
| `0B96` | `SF_DXUT_DIALOG_ADD_SLIDER` | Unverified | Unverified | SAMPFUNCS |
| `0B97` | `SF_DXUT_DIALOG_GET_SLIDER_VALUE` | Unverified | Unverified | SAMPFUNCS |
| `0B98` | `SF_DXUT_DIALOG_SET_SLIDER_VALUE` | Unverified | Unverified | SAMPFUNCS |
| `0B99` | `SF_DXUT_DIALOG_ADD_LISTBOX` | Unverified | Unverified | SAMPFUNCS |
| `0B9A` | `SF_DXUT_DIALOG_INSERT_LISTBOX_ELEMENT` | Unverified | Unverified | SAMPFUNCS |
| `0B9B` | `SF_DXUT_DIALOG_GET_SELECTED_LISTBOX_ELEMENT` | Unverified | Unverified | SAMPFUNCS |
| `0B9C` | `SF_DXUT_DIALOG_DELETE_LISTBOX_ELEMENT` | Unverified | Unverified | SAMPFUNCS |
| `0B9D` | `SF_DXUT_DIALOG_GET_LISTBOX_ELEMENT` | Unverified | Unverified | SAMPFUNCS |
| `0B9E` | `SF_DXUT_DIALOG_SET_STATUS_OF_CHECKBOX` | Unverified | Unverified | SAMPFUNCS |
| `0B9F` | `SF_DXUT_DIALOG_SET_TITLE_VISIBILITY` | Unverified | Unverified | SAMPFUNCS |
| `0BA0` | `SF_DXUT_DIALOG_IS_TITLE_VISIBLE` | Unverified | Unverified | SAMPFUNCS |
| `0BA1` | `SF_DXUT_DIALOG_SET_MINIMIZED` | Unverified | Unverified | SAMPFUNCS |
| `0BA2` | `SF_DXUT_DIALOG_IS_MINIMIZED` | Unverified | Unverified | SAMPFUNCS |
| `0BA3` | `SF_DXUT_DIALOG_DELETE_CONTROL` | Unverified | Unverified | SAMPFUNCS |
| `0BA4` | `SF_DXUT_DIALOG_DELETE` | Unverified | Unverified | SAMPFUNCS |
| `0BA5` | `SF_DXUT_DIALOG_SET_FOCUSED_CONTROL` | Unverified | Unverified | SAMPFUNCS |
| `0BA6` | `SF_DXUT_DIALOG_SET_DIMS_OF_CONTROL` | Unverified | Unverified | SAMPFUNCS |
| `0BA7` | `SF_DXUT_DIALOG_GET_DIMS_OF_CONTROL` | Unverified | Unverified | SAMPFUNCS |
| `0BA8` | `SF_DXUT_DIALOG_SET_COORDS_OF_CONTROL` | Unverified | Unverified | SAMPFUNCS |
| `0BA9` | `SF_DXUT_DIALOG_GET_COORDS_OF_CONTROL` | Unverified | Unverified | SAMPFUNCS |
| `0BAA` | `SF_DXUT_DIALOG_SET_COLOR_OF_CHECKBOX` | Unverified | Unverified | SAMPFUNCS |
| `0BAB` | `SF_DXUT_DIALOG_EXIST` | Unverified | Unverified | SAMPFUNCS |
| `0BAC` | `SAMP_GET_SERVER_SETTINGS_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BAD` | `SAMP_GET_POOLS_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BAE` | `SAMP_GET_CHAT_INFO_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BAF` | `SAMP_GET_CHAT_INPUT_INFO_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB0` | `SAMP_GET_DIALOG_INFO_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB1` | `SAMP_GET_KILL_INFO_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB2` | `SAMP_GET_MISC_INFO_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB3` | `SAMP_GET_TEXTDRAW_POOL_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB4` | `SAMP_GET_OBJECT_POOL_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB5` | `SAMP_GET_GANGZONE_POOL_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB6` | `SAMP_GET_TEXTLABEL_POOL_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB7` | `SAMP_GET_PLAYER_POOL_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB8` | `SAMP_GET_CAR_POOL_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BB9` | `SAMP_GET_PICKUP_POOL_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BBA` | `SAMP_STORE_PLAYER_ONFOOT_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BBB` | `SAMP_STORE_PLAYER_DRIVING_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BBC` | `SAMP_STORE_PLAYER_PASSENGER_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BBD` | `SAMP_STORE_PLAYER_TRAILER_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BBE` | `SAMP_STORE_PLAYER_AIM_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BBF` | `SAMP_SEND_RCON_COMMAND` | Unverified | Unverified | SAMPFUNCS |
| `0BC0` | `SAMP_SEND_ONFOOT_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BC1` | `SAMP_SEND_DRIVING_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BC2` | `SAMP_SEND_PASSENGER_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BC3` | `SAMP_SEND_AIM_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BC4` | `SAMP_SEND_BULLET_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BC5` | `SAMP_SEND_TRAILER_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BC6` | `SAMP_SEND_UNOCCUPIEDCAR_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BC7` | `SAMP_SEND_SPECTATOR_DATA` | Unverified | Unverified | SAMPFUNCS |
| `0BC8` | `SAMP_SEND_CLICK_PLAYER` | Unverified | Unverified | SAMPFUNCS |
| `0BC9` | `SAMP_SEND_DIALOG_RESPONSE` | Unverified | Unverified | SAMPFUNCS |
| `0BCA` | `SAMP_SEND_CLICK_TEXTDRAW` | Unverified | Unverified | SAMPFUNCS |
| `0BCB` | `SAMP_SEND_GIVE_DAMAGE` | Unverified | Unverified | SAMPFUNCS |
| `0BCC` | `SAMP_SEND_TAKE_DAMAGE` | Unverified | Unverified | SAMPFUNCS |
| `0BCD` | `SAMP_SEND_EDIT_OBJECT` | Unverified | Unverified | SAMPFUNCS |
| `0BCE` | `SAMP_SEND_EDIT_ATTACHED_OBJECT` | Unverified | Unverified | SAMPFUNCS |
| `0BCF` | `SAMP_SEND_REQUEST_INTERIOR_CHANGE` | Unverified | Unverified | SAMPFUNCS |
| `0BD0` | `SAMP_SEND_REQUEST_SPAWN` | Unverified | Unverified | SAMPFUNCS |
| `0BD1` | `SAMP_SEND_PICKED_UP_PICKUP` | Unverified | Unverified | SAMPFUNCS |
| `0BD2` | `SAMP_SEND_MENU_SELECT_ROW` | Unverified | Unverified | SAMPFUNCS |
| `0BD3` | `SAMP_SEND_QUIT_MENU` | Unverified | Unverified | SAMPFUNCS |
| `0BD4` | `SAMP_SEND_CAR_DESTROYED` | Unverified | Unverified | SAMPFUNCS |
| `0BD5` | `SAMP_IS_SCOREBOARD_VISIBLE` | Unverified | Unverified | SAMPFUNCS |
| `0BD6` | `SAMP_SET_SCOREBOARD_VISIBILITY` | Unverified | Unverified | SAMPFUNCS |
| `0BD7` | `SAMP_GET_DIALOG_CONTENT` | Unverified | Unverified | SAMPFUNCS |
| `0BD8` | `SAMP_GET_DIALOG_TITLE` | Unverified | Unverified | SAMPFUNCS |
| `0BD9` | `SAMP_SET_ACTIVE_DIALOG_ENVIRONMENT` | Unverified | Unverified | SAMPFUNCS |
| `0BDA` | `SAMP_IS_ACTIVE_DIALOG_CLIENTSIDE` | Unverified | Unverified | SAMPFUNCS |
| `0BDB` | `SAMP_IS_CHAT_VISIBLE` | Unverified | Unverified | SAMPFUNCS |
| `0BDC` | `SAMP_GET_CHAT_DISPLAY_MODE` | Unverified | Unverified | SAMPFUNCS |
| `0BDD` | `SAMP_SET_CHAT_DISPLAY_MODE` | Unverified | Unverified | SAMPFUNCS |
| `0BDE` | `SF_PAUSE_SCRIPT` | Unverified | Unverified | SAMPFUNCS |
| `0BDF` | `SF_RESUME_SCRIPT` | Unverified | Unverified | SAMPFUNCS |
| `0BE0` | `SAMP_RAKNET_HOOK_RETURN` | Unverified | Unverified | SAMPFUNCS |
| `0BE1` | `SAMP_RAKNET_HOOK_OUTCOMING_RPC` | Unverified | Unverified | SAMPFUNCS |
| `0BE2` | `SAMP_RAKNET_HOOK_OUTCOMING_PACKET` | Unverified | Unverified | SAMPFUNCS |
| `0BE3` | `SAMP_RAKNET_HOOK_INCOMING_RPC` | Unverified | Unverified | SAMPFUNCS |
| `0BE4` | `SAMP_RAKNET_HOOK_INCOMING_PACKET` | Unverified | Unverified | SAMPFUNCS |
| `0BE5` | `SAMP_RAKNET_HOOK_GET_PARAM` | Unverified | Unverified | SAMPFUNCS |
| `0BE6` | `SAMP_RAKNET_SET_HOOK_PARAM` | Unverified | Unverified | SAMPFUNCS |
| `0BE7` | `SAMP_RAKNET_BITSTREAM_READ` | Unverified | Unverified | SAMPFUNCS |
| `0BE8` | `SAMP_RAKNET_BITSTREAM_READ_ARRAY` | Unverified | Unverified | SAMPFUNCS |
| `0BE9` | `SAMP_RAKNET_BITSTREAM_RESET_READ_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BEA` | `SAMP_RAKNET_BITSTREAM_RESET_WRITE_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BEB` | `SAMP_RAKNET_BITSTREAM_SKIP_BITS` | Unverified | Unverified | SAMPFUNCS |
| `0BEC` | `SAMP_RAKNET_BITSTREAM_SET_WRITE_OFFSET` | Unverified | Unverified | SAMPFUNCS |
| `0BED` | `SAMP_RAKNET_BITSTREAM_SET_READ_OFFSET` | Unverified | Unverified | SAMPFUNCS |
| `0BEE` | `SAMP_RAKNET_BITSTREAM_GET_NUMBER_OF_BITS_USED` | Unverified | Unverified | SAMPFUNCS |
| `0BEF` | `SAMP_RAKNET_BITSTREAM_GET_NUMBER_OF_BYTES_USED` | Unverified | Unverified | SAMPFUNCS |
| `0BF0` | `SAMP_RAKNET_BITSTREAM_GET_NUMBER_OF_UNREAD_BITS` | Unverified | Unverified | SAMPFUNCS |
| `0BF1` | `SAMP_RAKNET_BITSTREAM_GET_WRITE_OFFSET` | Unverified | Unverified | SAMPFUNCS |
| `0BF2` | `SAMP_RAKNET_BITSTREAM_GET_READ_OFFSET` | Unverified | Unverified | SAMPFUNCS |
| `0BF3` | `SAMP_RAKNET_BITSTREAM_GET_DATA_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0BF4` | `SAMP_RAKNET_BITSTREAM_DECODE_COMPRESSED_STRING` | Unverified | Unverified | SAMPFUNCS |
| `0BF5` | `SAMP_RAKNET_BITSTREAM_ENCODE_STRING` | Unverified | Unverified | SAMPFUNCS |
| `0BF6` | `SAMP_RAKNET_BITSTREAM_EMULATE_AS_INCOMING_RPC` | Unverified | Unverified | SAMPFUNCS |
| `0BF7` | `SAMP_RAKNET_BITSTREAM_EMULATE_AS_INCOMING_PACKET` | Unverified | Unverified | SAMPFUNCS |
| `0BF8` | `SAMP_RAKNET_GET_RPC_NAME` | Unverified | Unverified | SAMPFUNCS |
| `0BF9` | `SAMP_RAKNET_GET_PACKET_NAME` | Unverified | Unverified | SAMPFUNCS |
| `0BFA` | `SF_PUSH_LOCAL_VARIABLES` | Unverified | Unverified | SAMPFUNCS |
| `0BFB` | `SF_POP_LOCAL_VARIABLES` | Unverified | Unverified | SAMPFUNCS |
| `0BFC` | `SF_SET_CUSTOM_GLOBAL_VARIABLE` | Unverified | Unverified | SAMPFUNCS |
| `0BFD` | `SF_GET_CUSTOM_GLOBAL_VARIABLE` | Unverified | Unverified | SAMPFUNCS |
| `0BFE` | `SF_GET_TICK_COUNT` | Unverified | Unverified | SAMPFUNCS |
| `0BFF` | `SF_PROCESS_LINE_OF_SIGHT` | Unverified | Unverified | SAMPFUNCS |
| `0C00` | `SF_ABS` | Unverified | Unverified | SAMPFUNCS |
| `0C01` | `SF_RADIANS_TO_DEGREES` | Unverified | Unverified | SAMPFUNCS |
| `0C02` | `SF_DEGREES_TO_RADIANS` | Unverified | Unverified | SAMPFUNCS |
| `0C03` | `SF_SIN` | Unverified | Unverified | SAMPFUNCS |
| `0C04` | `SF_ASIN` | Unverified | Unverified | SAMPFUNCS |
| `0C05` | `SF_COS` | Unverified | Unverified | SAMPFUNCS |
| `0C06` | `SF_ACOS` | Unverified | Unverified | SAMPFUNCS |
| `0C07` | `SF_TAN` | Unverified | Unverified | SAMPFUNCS |
| `0C08` | `SF_ATAN` | Unverified | Unverified | SAMPFUNCS |
| `0C09` | `SF_POW` | Unverified | Unverified | SAMPFUNCS |
| `0C0A` | `SF_CEIL` | Unverified | Unverified | SAMPFUNCS |
| `0C0B` | `SF_FLOOR` | Unverified | Unverified | SAMPFUNCS |
| `0C0C` | `SF_READ_MEMORY_WITH_OFFSET` | Unverified | Unverified | SAMPFUNCS |
| `0C0D` | `SF_WRITE_MEMORY_WITH_OFFSET` | Unverified | Unverified | SAMPFUNCS |
| `0C0E` | `SF_READ_ELEMENT_OF_4BYTES_ARRAY` | Unverified | Unverified | SAMPFUNCS |
| `0C0F` | `SF_WRITE_ELEMENT_OF_4BYTES_ARRAY` | Unverified | Unverified | SAMPFUNCS |
| `0C10` | `SF_MEMCPY` | Unverified | Unverified | SAMPFUNCS |
| `0C11` | `SF_MEMFILL` | Unverified | Unverified | SAMPFUNCS |
| `0C12` | `SF_MEMEQ` | Unverified | Unverified | SAMPFUNCS |
| `0C13` | `SF_STRCPY` | Unverified | Unverified | SAMPFUNCS |
| `0C14` | `SF_STREQ` | Unverified | Unverified | SAMPFUNCS |
| `0C15` | `SF_STRCAT` | Unverified | Unverified | SAMPFUNCS |
| `0C16` | `SF_STRTOK` | Unverified | Unverified | SAMPFUNCS |
| `0C17` | `SF_STRLEN` | Unverified | Unverified | SAMPFUNCS |
| `0C18` | `SF_STRSTR` | Unverified | Unverified | SAMPFUNCS |
| `0C19` | `SF_STRCSPN` | Unverified | Unverified | SAMPFUNCS |
| `0C1A` | `SF_ATOI` | Unverified | Unverified | SAMPFUNCS |
| `0C1B` | `SF_ATOF` | Unverified | Unverified | SAMPFUNCS |
| `0C1C` | `SF_ITOA` | Unverified | Unverified | SAMPFUNCS |
| `0C1D` | `SF_READ_ELEMENT_OF_SIZED_ARRAY` | Unverified | Unverified | SAMPFUNCS |
| `0C1E` | `SF_WRITE_ELEMENT_OF_SIZED_ARRAY` | Unverified | Unverified | SAMPFUNCS |
| `0C1F` | `SF_GET_ELEMENT_POINTER_OF_BUFFER_ARRAY` | Unverified | Unverified | SAMPFUNCS |
| `0C20` | `SF_WRITE_STRING_TO_ELEMENT_OF_BUFFER_ARRAY` | Unverified | Unverified | SAMPFUNCS |
| `0C21` | `SF_STRIEQ` | Unverified | Unverified | SAMPFUNCS |
| `0C22` | `SF_BIN_TO_HEX` | Unverified | Unverified | SAMPFUNCS |
| `0C23` | `SF_HEX_TO_BIN` | Unverified | Unverified | SAMPFUNCS |
| `0C24` | `SF_STRNCPY` | Unverified | Unverified | SAMPFUNCS |
| `0C25` | `SF_STRNEQ` | Unverified | Unverified | SAMPFUNCS |
| `0C26` | `SF_STRUPR` | Unverified | Unverified | SAMPFUNCS |
| `0C27` | `SF_STRNCAT` | Unverified | Unverified | SAMPFUNCS |
| `0C28` | `SF_STRLWR` | Unverified | Unverified | SAMPFUNCS |
| `0C29` | `SF_STRISTR` | Unverified | Unverified | SAMPFUNCS |
| `0C2A` | `SF_STRCHR` | Unverified | Unverified | SAMPFUNCS |
| `0C2B` | `SF_STRPBRK` | Unverified | Unverified | SAMPFUNCS |
| `0C2C` | `SF_STRRCHR` | Unverified | Unverified | SAMPFUNCS |
| `0C2D` | `SF_STRREV` | Unverified | Unverified | SAMPFUNCS |
| `0C2E` | `SF_STRSPN` | Unverified | Unverified | SAMPFUNCS |
| `0C2F` | `SF_STRTOL` | Unverified | Unverified | SAMPFUNCS |
| `0C30` | `SF_MATRIX_TO_QUAT` | Unverified | Unverified | SAMPFUNCS |
| `0C31` | `SF_QUAT_TO_MATRIX` | Unverified | Unverified | SAMPFUNCS |
| `0C32` | `SF_AXES_TO_QUAT` | Unverified | Unverified | SAMPFUNCS |
| `0C33` | `SF_QUAT_TO_AXES` | Unverified | Unverified | SAMPFUNCS |
| `0C34` | `SF_REGISTER_CUSTOM_GLOBAL_FUNCTION` | Unverified | Unverified | SAMPFUNCS |
| `0C35` | `SF_CALL_CUSTOM_GLOBAL_FUNCTION` | Unverified | Unverified | SAMPFUNCS |
| `0C36` | `SF_CUSTOM_GLOBAL_FUNCTION_RETURN` | Unverified | Unverified | SAMPFUNCS |
| `0C37` | `SF_IS_CUSTOM_GLOBAL_FUNCTION_REGISTERED` | Unverified | Unverified | SAMPFUNCS |
| `0C38` | `SF_CUSTOM_GLOBAL_FUNCTION_GET_ORIGIN` | Unverified | Unverified | SAMPFUNCS |
| `0C39` | `SF_UNREGISTER_CUSTOM_GLOBAL_FUNCTION` | Unverified | Unverified | SAMPFUNCS |
| `0C3A` | `SF_STRING_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0C3B` | `SF_D3D_BEGIN` | Unverified | Unverified | SAMPFUNCS |
| `0C3C` | `SF_D3D_END` | Unverified | Unverified | SAMPFUNCS |
| `0C3D` | `SF_D3D_COLOR` | Unverified | Unverified | SAMPFUNCS |
| `0C3E` | `SF_D3D_VERTEX` | Unverified | Unverified | SAMPFUNCS |
| `0C3F` | `SF_D3D_SET_TEXTURE_COORDS` | Unverified | Unverified | SAMPFUNCS |
| `0C40` | `SF_D3D_BIND_TEXTURE` | Unverified | Unverified | SAMPFUNCS |
| `0C41` | `SF_D3D_TEXTURE_STRUCT` | Unverified | Unverified | SAMPFUNCS |
| `0C42` | `SF_D3D_TEXTURE_SPRITE` | Unverified | Unverified | SAMPFUNCS |
| `0C43` | `SF_D3D_GET_TEXTURE_SIZE` | Unverified | Unverified | SAMPFUNCS |
| `0C44` | `SF_D3D_SET_RENDER_STATE` | Unverified | Unverified | SAMPFUNCS |
| `0C45` | `SAMP_CREATE_3D_TEXT_WITH_ID` | Unverified | Unverified | SAMPFUNCS |
| `0C46` | `SAMP_GET_3D_TEXT_PARAMS` | Unverified | Unverified | SAMPFUNCS |
| `0C47` | `SAMP_SET_3D_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0C48` | `SAMP_CREATE_TEXTDRAW` | Unverified | Unverified | SAMPFUNCS |
| `0C49` | `SAMP_SET_TEXTDRAW_BOX` | Unverified | Unverified | SAMPFUNCS |
| `0C4A` | `SAMP_SET_TEXTDRAW_ALIGNMENT` | Unverified | Unverified | SAMPFUNCS |
| `0C4B` | `SAMP_SET_TEXTDRAW_PROPORTIONALITY` | Unverified | Unverified | SAMPFUNCS |
| `0C4C` | `SAMP_SET_TEXTDRAW_STYLE` | Unverified | Unverified | SAMPFUNCS |
| `0C4D` | `SAMP_SET_TEXTDRAW_SHADOW` | Unverified | Unverified | SAMPFUNCS |
| `0C4E` | `SAMP_SET_TEXTDRAW_OUTLINE` | Unverified | Unverified | SAMPFUNCS |
| `0C4F` | `SAMP_SET_TEXTDRAW_MODEL` | Unverified | Unverified | SAMPFUNCS |
| `0C50` | `SAMP_SET_TEXTDRAW_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0C51` | `SAMP_SET_TEXTDRAW_COORDS` | Unverified | Unverified | SAMPFUNCS |
| `0C52` | `SAMP_SET_TEXTDRAW_CHARACTER_PROPERTIES` | Unverified | Unverified | SAMPFUNCS |
| `0C53` | `SAMP_GET_TEXTDRAW_BOX` | Unverified | Unverified | SAMPFUNCS |
| `0C54` | `SAMP_GET_TEXTDRAW_ALIGNMENT` | Unverified | Unverified | SAMPFUNCS |
| `0C55` | `SAMP_GET_TEXTDRAW_PROPORTIONALITY` | Unverified | Unverified | SAMPFUNCS |
| `0C56` | `SAMP_GET_TEXTDRAW_STYLE` | Unverified | Unverified | SAMPFUNCS |
| `0C57` | `SAMP_GET_TEXTDRAW_SHADOW` | Unverified | Unverified | SAMPFUNCS |
| `0C58` | `SAMP_GET_TEXTDRAW_OUTLINE` | Unverified | Unverified | SAMPFUNCS |
| `0C59` | `SAMP_GET_TEXTDRAW_MODEL` | Unverified | Unverified | SAMPFUNCS |
| `0C5A` | `SAMP_STORE_TEXTDRAW_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0C5B` | `SAMP_GET_TEXTDRAW_COORDS` | Unverified | Unverified | SAMPFUNCS |
| `0C5C` | `SAMP_GET_TEXTDRAW_CHARACTER_PROPERTIES` | Unverified | Unverified | SAMPFUNCS |
| `0C5D` | `SAMP_DOES_TEXTDRAW_EXIST` | Unverified | Unverified | SAMPFUNCS |
| `0C5E` | `SAMP_DELETE_TEXTDRAW` | Unverified | Unverified | SAMPFUNCS |
| `0C5F` | `SF_DOES_CUSTOM_GLOBAL_VARIABLE_EXIST` | Unverified | Unverified | SAMPFUNCS |
| `0C60` | `SF_SET_CUSTOM_GLOBAL_VARIABLE_SCOPE` | Unverified | Unverified | SAMPFUNCS |
| `0C61` | `SF_GET_CUSTOM_GLOBAL_VARIABLE_SCOPE` | Unverified | Unverified | SAMPFUNCS |
| `0C62` | `SF_EXECUTE_CONSOLE_COMMAND` | Unverified | Unverified | SAMPFUNCS |
| `0C63` | `SF_REGISTER_CONSOLE_COMMAND` | Unverified | Unverified | SAMPFUNCS |
| `0C64` | `SF_UNREGISTER_CONSOLE_COMMAND` | Unverified | Unverified | SAMPFUNCS |
| `0C65` | `SF_DOWNLOAD_FILE` | Unverified | Unverified | SAMPFUNCS |
| `0C66` | `SF_GET_DOWNLOAD_STATE` | Unverified | Unverified | SAMPFUNCS |
| `0C67` | `SF_STORE_OS_ENVIRONMENT_VARIABLE` | Unverified | Unverified | SAMPFUNCS |
| `0C68` | `SF_UNICODE_TO_ANSI` | Unverified | Unverified | SAMPFUNCS |
| `0C69` | `SF_ANSI_TO_UNICODE` | Unverified | Unverified | SAMPFUNCS |
| `0C6A` | `SF_START_NEW_SCRIPT_FROM_LABEL` | Unverified | Unverified | SAMPFUNCS |
| `0C6B` | `SF_START_NEW_SCRIPT_FROM_POINTER` | Unverified | Unverified | SAMPFUNCS |
| `0C6C` | `SF_SET_SCRIPT_LOCAL_VARIABLE` | Unverified | Unverified | SAMPFUNCS |
| `0C6D` | `SF_GET_SCRIPT_LOCAL_VARIABLE` | Unverified | Unverified | SAMPFUNCS |
| `0C6E` | `SF_TERMINATE_SCRIPT` | Unverified | Unverified | SAMPFUNCS |
| `0C6F` | `SF_RESTART_SCRIPT` | Unverified | Unverified | SAMPFUNCS |
| `0C70` | `SF_GET_LOADED_MODULE` | Unverified | Unverified | SAMPFUNCS |
| `0C71` | `SF_GET_MODULE_PROCEDURE` | Unverified | Unverified | SAMPFUNCS |
| `0C72` | `SF_SET_KEY_STATUS` | Unverified | Unverified | SAMPFUNCS |
| `0C73` | `SF_SET_CHARACTER_KEY_STATUS` | Unverified | Unverified | SAMPFUNCS |
| `0C74` | `SF_CREATE_TIMER` | Unverified | Unverified | SAMPFUNCS |
| `0C75` | `SF_DELETE_TIMER` | Unverified | Unverified | SAMPFUNCS |
| `0C76` | `SF_RESET_TIMER` | Unverified | Unverified | SAMPFUNCS |
| `0C77` | `SF_SET_TIMER_INTERVAL` | Unverified | Unverified | SAMPFUNCS |
| `0C78` | `SF_SET_TIMER_STATUS` | Unverified | Unverified | SAMPFUNCS |
| `0C79` | `SF_IS_TIMER_ACTIVE` | Unverified | Unverified | SAMPFUNCS |
| `0C7A` | `SF_GET_TIMER_INTERVAL` | Unverified | Unverified | SAMPFUNCS |
| `0C7B` | `SF_GET_TIMER_ELAPSED_TIME` | Unverified | Unverified | SAMPFUNCS |
| `0C7C` | `SF_GET_TIMER_TIME_LEFT` | Unverified | Unverified | SAMPFUNCS |
| `0C7D` | `SF_RELEASE_DOWNLOAD` | Unverified | Unverified | SAMPFUNCS |
| `0C7E` | `SF_IS_CONSOLE_OPEN` | Unverified | Unverified | SAMPFUNCS |
| `0C7F` | `SAMP_SET_LOCAL_CHAT_COMMAND_DESCRIPTION` | Unverified | Unverified | SAMPFUNCS |
| `0C80` | `SF_SET_CONSOLE_COMMAND_DESCRIPTION` | Unverified | Unverified | SAMPFUNCS |
| `0C81` | `SAMP_FORCE_DRIVING_SYNC` | Unverified | Unverified | SAMPFUNCS |
| `0C82` | `SAMP_FORCE_UNOCCUPIED_SYNC` | Unverified | Unverified | SAMPFUNCS |
| `0C83` | `SAMP_FORCE_ONFOOT_SYNC` | Unverified | Unverified | SAMPFUNCS |
| `0C84` | `SAMP_FORCE_AIM_SYNC` | Unverified | Unverified | SAMPFUNCS |
| `0C85` | `SAMP_FORCE_TRAILER_SYNC` | Unverified | Unverified | SAMPFUNCS |
| `0C86` | `SAMP_FORCE_PASSENGER_SYNC` | Unverified | Unverified | SAMPFUNCS |
| `0C87` | `SAMP_FORCE_STATS_SYNC` | Unverified | Unverified | SAMPFUNCS |
| `0C88` | `SAMP_FORCE_WEAPONS_SYNC` | Unverified | Unverified | SAMPFUNCS |
| `0C89` | `SF_KEY_JUST_PRESSED` | Unverified | Unverified | SAMPFUNCS |
| `0C8A` | `SAMP_GET_MAX_PLAYER_ID` | Unverified | Unverified | SAMPFUNCS |
| `0C8B` | `SAMP_GET_PLAYER_COUNT` | Unverified | Unverified | SAMPFUNCS |
| `0C8C` | `SF_D3D_LOAD_TEXTURE_FROM_FILE_IN_MEMORY` | Unverified | Unverified | SAMPFUNCS |
| `0C8D` | `SF_WRITE_TEXT_TO_CLIPBOARD` | Unverified | Unverified | SAMPFUNCS |
| `0C8E` | `SF_READ_DATA_FROM_CLIPBOARD` | Unverified | Unverified | SAMPFUNCS |
| `0C8F` | `SAMP_PROCESS_CHAT_INPUT` | Unverified | Unverified | SAMPFUNCS |
| `0C90` | `SAMP_IS_CHAT_COMMAND_HOOKED` | Unverified | Unverified | SAMPFUNCS |
| `0C91` | `SF_IS_CONSOLE_COMMAND_REGISTERED` | Unverified | Unverified | SAMPFUNCS |
| `0C92` | `SF_GET_CLEO_LIBRARY_VERSION` | Unverified | Unverified | SAMPFUNCS |
| `1337` | `SF_MAKE_SCRIPT_PRIVATE` | Unverified | Unverified | SAMPFUNCS |

<a id="extension-5"></a>
### Sphere (1)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `2880` | `SET_SPHERE_COLOR` | Unverified | Unverified | Sphere |

<a id="extension-6"></a>
### audio (26)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0AAC` | `LOAD_AUDIO_STREAM` | Unverified | Unverified | audio |
| `0AAD` | `SET_AUDIO_STREAM_STATE` | Unverified | Unverified | audio |
| `0AAE` | `REMOVE_AUDIO_STREAM` | Unverified | Unverified | audio |
| `0AAF` | `GET_AUDIO_STREAM_LENGTH` | Unverified | Unverified | audio |
| `0AB9` | `GET_AUDIO_STREAM_STATE` | Unverified | Unverified | audio |
| `0ABB` | `GET_AUDIO_STREAM_VOLUME` | Unverified | Unverified | audio |
| `0ABC` | `SET_AUDIO_STREAM_VOLUME` | Unverified | Unverified | audio |
| `0AC0` | `SET_AUDIO_STREAM_LOOPED` | Unverified | Unverified | audio |
| `0AC1` | `LOAD_3D_AUDIO_STREAM` | Unverified | Unverified | audio |
| `0AC2` | `SET_PLAY_3D_AUDIO_STREAM_AT_COORDS` | Unverified | Unverified | audio |
| `0AC3` | `SET_PLAY_3D_AUDIO_STREAM_AT_OBJECT` | Unverified | Unverified | audio |
| `0AC4` | `SET_PLAY_3D_AUDIO_STREAM_AT_CHAR` | Unverified | Unverified | audio |
| `0AC5` | `SET_PLAY_3D_AUDIO_STREAM_AT_CAR` | Unverified | Unverified | audio |
| `2500` | `IS_AUDIO_STREAM_PLAYING` | Unverified | Unverified | audio |
| `2501` | `GET_AUDIO_STREAM_DURATION` | Unverified | Unverified | audio |
| `2502` | `GET_AUDIO_STREAM_SPEED` | Unverified | Unverified | audio |
| `2503` | `SET_AUDIO_STREAM_SPEED` | Unverified | Unverified | audio |
| `2504` | `SET_AUDIO_STREAM_VOLUME_WITH_TRANSITION` | Unverified | Unverified | audio |
| `2505` | `SET_AUDIO_STREAM_SPEED_WITH_TRANSITION` | Unverified | Unverified | audio |
| `2506` | `SET_AUDIO_STREAM_SOURCE_SIZE` | Unverified | Unverified | audio |
| `2507` | `GET_AUDIO_STREAM_PROGRESS` | Unverified | Unverified | audio |
| `2508` | `SET_AUDIO_STREAM_PROGRESS` | Unverified | Unverified | audio |
| `2509` | `GET_AUDIO_STREAM_TYPE` | Unverified | Unverified | audio |
| `250A` | `SET_AUDIO_STREAM_TYPE` | Unverified | Unverified | audio |
| `250B` | `GET_AUDIO_STREAM_PROGRESS_SECONDS` | Unverified | Unverified | audio |
| `250C` | `SET_AUDIO_STREAM_PROGRESS_SECONDS` | Unverified | Unverified | audio |

<a id="extension-7"></a>
### bitwise (15)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0B10` | `BIT_AND` | Unverified | Unverified | bitwise |
| `0B11` | `BIT_OR` | Unverified | Unverified | bitwise |
| `0B12` | `BIT_XOR` | Unverified | Unverified | bitwise |
| `0B13` | `BIT_NOT` | Unverified | Unverified | bitwise |
| `0B14` | `MOD` | Unverified | Unverified | bitwise |
| `0B15` | `BIT_SHR` | Unverified | Unverified | bitwise |
| `0B16` | `BIT_SHL` | Unverified | Unverified | bitwise |
| `0B17` | `BIT_AND_COMPOUND` | Unverified | Unverified | bitwise |
| `0B18` | `BIT_OR_COMPOUND` | Unverified | Unverified | bitwise |
| `0B19` | `BIT_XOR_COMPOUND` | Unverified | Unverified | bitwise |
| `0B1A` | `BIT_NOT_COMPOUND` | Unverified | Unverified | bitwise |
| `0B1B` | `MOD_COMPOUND` | Unverified | Unverified | bitwise |
| `0B1C` | `BIT_SHR_COMPOUND` | Unverified | Unverified | bitwise |
| `0B1D` | `BIT_SHL_COMPOUND` | Unverified | Unverified | bitwise |
| `0B1E` | `SIGN_EXTEND` | Unverified | Unverified | bitwise |

<a id="extension-8"></a>
### clipboard (2)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0B20` | `READ_CLIPBOARD_DATA` | Unverified | Unverified | clipboard |
| `0B21` | `WRITE_CLIPBOARD_DATA` | Unverified | Unverified | clipboard |

<a id="extension-9"></a>
### debug (6)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0662` | `WRITE_DEBUG` | Unverified | Unverified | debug |
| `0663` | `WRITE_DEBUG_WITH_INT` | Unverified | Unverified | debug |
| `0664` | `WRITE_DEBUG_WITH_FLOAT` | Unverified | Unverified | debug |
| `2100` | `BREAKPOINT` | Unverified | Unverified | debug |
| `2101` | `TRACE` | Unverified | Unverified | debug |
| `2102` | `LOG_TO_FILE` | Unverified | Unverified | debug |

<a id="extension-10"></a>
### file (12)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0B00` | `DELETE_FILE` | Unverified | Unverified | file |
| `0B01` | `DELETE_DIRECTORY` | Unverified | Unverified | file |
| `0B02` | `MOVE_FILE` | Unverified | Unverified | file |
| `0B03` | `MOVE_DIRECTORY` | Unverified | Unverified | file |
| `0B04` | `COPY_FILE` | Unverified | Unverified | file |
| `0B05` | `COPY_DIRECTORY` | Unverified | Unverified | file |
| `2300` | `GET_FILE_POSITION` | Unverified | Unverified | file |
| `2301` | `READ_BLOCK_FROM_FILE` | Unverified | Unverified | file |
| `2302` | `WRITE_BLOCK_TO_FILE` | Unverified | Unverified | file |
| `2303` | `RESOLVE_FILEPATH` | Unverified | Unverified | file |
| `2304` | `GET_SCRIPT_FILENAME` | Unverified | Unverified | file |
| `2305` | `GET_FILE_WRITE_TIME` | Unverified | Unverified | file |

<a id="extension-11"></a>
### imgui (87)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `2200` | `IMGUI_BEGIN_FRAME` | Unverified | Unverified | imgui |
| `2201` | `IMGUI_END_FRAME` | Unverified | Unverified | imgui |
| `2202` | `IMGUI_BEGIN` | Unverified | Unverified | imgui |
| `2203` | `IMGUI_END` | Unverified | Unverified | imgui |
| `2204` | `IMGUI_BEGIN_MAINMENUBAR` | Unverified | Unverified | imgui |
| `2205` | `IMGUI_END_MAINMENUBAR` | Unverified | Unverified | imgui |
| `2206` | `IMGUI_BEGIN_CHILD` | Unverified | Unverified | imgui |
| `2207` | `IMGUI_END_CHILD` | Unverified | Unverified | imgui |
| `2208` | `IMGUI_TABS` | Unverified | Unverified | imgui |
| `2209` | `IMGUI_COLLAPSING_HEADER` | Unverified | Unverified | imgui |
| `220A` | `IMGUI_SET_WINDOW_POS` | Unverified | Unverified | imgui |
| `220B` | `IMGUI_SET_WINDOW_SIZE` | Unverified | Unverified | imgui |
| `220C` | `IMGUI_SET_NEXT_WINDOW_POS` | Unverified | Unverified | imgui |
| `220D` | `IMGUI_SET_NEXT_WINDOW_SIZE` | Unverified | Unverified | imgui |
| `220E` | `IMGUI_TEXT` | Unverified | Unverified | imgui |
| `220F` | `IMGUI_TEXT_CENTERED` | Unverified | Unverified | imgui |
| `2210` | `IMGUI_TEXT_DISABLED` | Unverified | Unverified | imgui |
| `2211` | `IMGUI_TEXT_WRAPPED` | Unverified | Unverified | imgui |
| `2212` | `IMGUI_TEXT_COLORED` | Unverified | Unverified | imgui |
| `2213` | `IMGUI_BULLET_TEXT` | Unverified | Unverified | imgui |
| `2214` | `IMGUI_BULLET` | Unverified | Unverified | imgui |
| `2215` | `IMGUI_CHECKBOX` | Unverified | Unverified | imgui |
| `2216` | `IMGUI_COMBO` | Unverified | Unverified | imgui |
| `2217` | `IMGUI_SET_TOOLTIP` | Unverified | Unverified | imgui |
| `2218` | `IMGUI_BUTTON` | Unverified | Unverified | imgui |
| `2219` | `IMGUI_IMAGE_BUTTON` | Unverified | Unverified | imgui |
| `221A` | `IMGUI_INVISIBLE_BUTTON` | Unverified | Unverified | imgui |
| `221B` | `IMGUI_COLOR_BUTTON` | Unverified | Unverified | imgui |
| `221C` | `IMGUI_ARROW_BUTTON` | Unverified | Unverified | imgui |
| `221D` | `IMGUI_SLIDER_INT` | Unverified | Unverified | imgui |
| `221E` | `IMGUI_SLIDER_FLOAT` | Unverified | Unverified | imgui |
| `221F` | `IMGUI_INPUT_INT` | Unverified | Unverified | imgui |
| `2220` | `IMGUI_INPUT_FLOAT` | Unverified | Unverified | imgui |
| `2221` | `IMGUI_INPUT_TEXT` | Unverified | Unverified | imgui |
| `2222` | `IMGUI_RADIO_BUTTON` | Unverified | Unverified | imgui |
| `2223` | `IMGUI_COLOR_PICKER` | Unverified | Unverified | imgui |
| `2224` | `IMGUI_MENU_ITEM` | Unverified | Unverified | imgui |
| `2225` | `IMGUI_SELECTABLE` | Unverified | Unverified | imgui |
| `2226` | `IMGUI_DUMMY` | Unverified | Unverified | imgui |
| `2227` | `IMGUI_SAMELINE` | Unverified | Unverified | imgui |
| `2228` | `IMGUI_NEWLINE` | Unverified | Unverified | imgui |
| `2229` | `IMGUI_COLUMNS` | Unverified | Unverified | imgui |
| `222A` | `IMGUI_NEXT_COLUMN` | Unverified | Unverified | imgui |
| `222B` | `IMGUI_SPACING` | Unverified | Unverified | imgui |
| `222C` | `IMGUI_SEPARATOR` | Unverified | Unverified | imgui |
| `222D` | `IMGUI_PUSH_ITEM_WIDTH` | Unverified | Unverified | imgui |
| `222E` | `IMGUI_POP_ITEM_WIDTH` | Unverified | Unverified | imgui |
| `222F` | `IMGUI_IS_ITEM_ACTIVE` | Unverified | Unverified | imgui |
| `2230` | `IMGUI_IS_ITEM_CLICKED` | Unverified | Unverified | imgui |
| `2231` | `IMGUI_IS_ITEM_FOCUSED` | Unverified | Unverified | imgui |
| `2232` | `IMGUI_IS_ITEM_HOVERED` | Unverified | Unverified | imgui |
| `2233` | `IMGUI_SET_ITEM_INT` | Unverified | Unverified | imgui |
| `2234` | `IMGUI_SET_ITEM_FLOAT` | Unverified | Unverified | imgui |
| `2235` | `IMGUI_SET_ITEM_TEXT` | Unverified | Unverified | imgui |
| `2236` | `IMGUI_SET_IMAGE_BG_COLOR` | Unverified | Unverified | imgui |
| `2237` | `IMGUI_SET_IMAGE_TINT_COLOR` | Unverified | Unverified | imgui |
| `2238` | `IMGUI_LOAD_IMAGE` | Unverified | Unverified | imgui |
| `2239` | `IMGUI_FREE_IMAGE` | Unverified | Unverified | imgui |
| `223A` | `IMGUI_PUSH_STYLE_VAR` | Unverified | Unverified | imgui |
| `223B` | `IMGUI_PUSH_STYLE_VAR2` | Unverified | Unverified | imgui |
| `223C` | `IMGUI_PUSH_STYLE_COLOR` | Unverified | Unverified | imgui |
| `223D` | `IMGUI_POP_STYLE_VAR` | Unverified | Unverified | imgui |
| `223E` | `IMGUI_POP_STYLE_COLOR` | Unverified | Unverified | imgui |
| `223F` | `IMGUI_GET_FOREGROUND_DRAWLIST` | Unverified | Unverified | imgui |
| `2240` | `IMGUI_GET_BACKGROUND_DRAWLIST` | Unverified | Unverified | imgui |
| `2241` | `IMGUI_GET_WINDOW_DRAWLIST` | Unverified | Unverified | imgui |
| `2242` | `IMGUI_DRAWLIST_ADD_TEXT` | Unverified | Unverified | imgui |
| `2243` | `IMGUI_DRAWLIST_ADD_LINE` | Unverified | Unverified | imgui |
| `2244` | `GET_FRAMERATE` | Unverified | Unverified | imgui |
| `2245` | `IMGUI_GET_VERSION` | Unverified | Unverified | imgui |
| `2246` | `IMGUI_GET_PLUGIN_VERSION` | Unverified | Unverified | imgui |
| `2247` | `IMGUI_SET_CURSOR_VISIBLE` | Unverified | Unverified | imgui |
| `2248` | `IMGUI_GET_FRAME_HEIGHT` | Unverified | Unverified | imgui |
| `2249` | `IMGUI_GET_WINDOW_POS` | Unverified | Unverified | imgui |
| `224A` | `IMGUI_GET_WINDOW_SIZE` | Unverified | Unverified | imgui |
| `224B` | `IMGUI_CALC_TEXT_SIZE` | Unverified | Unverified | imgui |
| `224C` | `IMGUI_GET_WINDOW_CONTENT_REGION_WIDTH` | Unverified | Unverified | imgui |
| `224D` | `IMGUI_GET_SCALING_SIZE` | Unverified | Unverified | imgui |
| `224E` | `IMGUI_GET_DISPLAY_SIZE` | Unverified | Unverified | imgui |
| `224F` | `IMGUI_SET_NEXT_WINDOW_TRANSPARENCY` | Unverified | Unverified | imgui |
| `2250` | `IMGUI_SET_MESSAGE` | Unverified | Unverified | imgui |
| `2251` | `IMGUI_SET_COLUMN_WIDTH` | Unverified | Unverified | imgui |
| `2252` | `IMGUI_BEGIN_CHILDEX` | Unverified | Unverified | imgui |
| `2253` | `IMGUI_BEGIN_DISABLED` | Unverified | Unverified | imgui |
| `2254` | `IMGUI_END_DISABLED` | Unverified | Unverified | imgui |
| `2255` | `IMGUI_BEGIN_MENU` | Unverified | Unverified | imgui |
| `2256` | `IMGUI_END_MENU` | Unverified | Unverified | imgui |

<a id="extension-12"></a>
### ini (8)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `0AF0` | `READ_INT_FROM_INI_FILE` | Unverified | Unverified | ini |
| `0AF1` | `WRITE_INT_TO_INI_FILE` | Unverified | Unverified | ini |
| `0AF2` | `READ_FLOAT_FROM_INI_FILE` | Unverified | Unverified | ini |
| `0AF3` | `WRITE_FLOAT_TO_INI_FILE` | Unverified | Unverified | ini |
| `0AF4` | `READ_STRING_FROM_INI_FILE` | Unverified | Unverified | ini |
| `0AF5` | `WRITE_STRING_TO_INI_FILE` | Unverified | Unverified | ini |
| `2800` | `DELETE_SECTION_FROM_INI_FILE` | Unverified | Unverified | ini |
| `2801` | `DELETE_KEY_FROM_INI_FILE` | Unverified | Unverified | ini |

<a id="extension-13"></a>
### input (7)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `2080` | `IS_KEY_JUST_PRESSED` | Unverified | Unverified | input |
| `2081` | `GET_KEY_PRESSED_IN_RANGE` | Unverified | Unverified | input |
| `2082` | `GET_KEY_JUST_PRESSED_IN_RANGE` | Unverified | Unverified | input |
| `2083` | `EMULATE_KEY_PRESS` | Unverified | Unverified | input |
| `2084` | `EMULATE_KEY_RELEASE` | Unverified | Unverified | input |
| `2085` | `GET_CONTROLLER_KEY` | Unverified | Unverified | input |
| `2086` | `GET_KEY_NAME` | Unverified | Unverified | input |

<a id="extension-14"></a>
### math (13)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `2700` | `IS_BIT_SET` | Unverified | Unverified | math |
| `2701` | `SET_BIT` | Unverified | Unverified | math |
| `2702` | `CLEAR_BIT` | Unverified | Unverified | math |
| `2703` | `TOGGLE_BIT` | Unverified | Unverified | math |
| `2704` | `IS_TRUTHY` | Unverified | Unverified | math |
| `2705` | `PICK_RANDOM_INT` | Unverified | Unverified | math |
| `2706` | `PICK_RANDOM_FLOAT` | Unverified | Unverified | math |
| `2707` | `PICK_RANDOM_TEXT` | Unverified | Unverified | math |
| `2708` | `RANDOM_CHANCE` | Unverified | Unverified | math |
| `2709` | `FLOAT_ADD` | Unverified | Unverified | math |
| `270A` | `FLOAT_SUB` | Unverified | Unverified | math |
| `270B` | `FLOAT_MUL` | Unverified | Unverified | math |
| `270C` | `FLOAT_DIV` | Unverified | Unverified | math |

<a id="extension-15"></a>
### memory (8)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `2400` | `COPY_MEMORY` | Unverified | Unverified | memory |
| `2401` | `READ_MEMORY_WITH_OFFSET` | Unverified | Unverified | memory |
| `2402` | `WRITE_MEMORY_WITH_OFFSET` | Unverified | Unverified | memory |
| `2403` | `FORGET_MEMORY` | Unverified | Unverified | memory |
| `2404` | `GET_SCRIPT_STRUCT_JUST_CREATED` | Unverified | Unverified | memory |
| `2405` | `IS_SCRIPT_RUNNING` | Unverified | Unverified | memory |
| `2407` | `IS_MEMORY_EQUAL` | Unverified | Unverified | memory |
| `2408` | `TERMINATE_SCRIPT` | Unverified | Unverified | memory |

<a id="extension-16"></a>
### text (10)

| Opcode | Command | PC | NDS/DSi | Library |
|---|---|---|---|---|
| `2600` | `IS_TEXT_EMPTY` | Unverified | Unverified | text |
| `2601` | `IS_TEXT_EQUAL` | Unverified | Unverified | text |
| `2602` | `IS_TEXT_IN_TEXT` | Unverified | Unverified | text |
| `2603` | `IS_TEXT_PREFIX` | Unverified | Unverified | text |
| `2604` | `IS_TEXT_SUFFIX` | Unverified | Unverified | text |
| `2605` | `DISPLAY_TEXT_FORMATTED` | Unverified | Unverified | text |
| `2606` | `LOAD_FXT` | Unverified | Unverified | text |
| `2607` | `UNLOAD_FXT` | Unverified | Unverified | text |
| `2608` | `GET_TEXT_LENGTH` | Unverified | Unverified | text |
| `2609` | `ADD_TEXT_LABEL_FORMATTED` | Unverified | Unverified | text |
