# Partially implemented SCM opcodes

The SCM VM has **775 known partial implementations**, including placeholder handlers. This checklist covers every stock opcode that [scm_coverage.mjs](tools/scm_coverage.mjs) marks as `known-partial`. Opcode names come from Sanny Builder 1.70 ([sa.json](sa.json)).

Each opcode ID links to its handler in the VM. An unchecked box means the implementation still needs work or verification. Every functional stock opcode has a dedicated handler. The [coverage overview](GAMEPLAY-TODO.md) lists partial implementations separately from the other handlers.

## Completed zone queries

- [x] `0154` IS_CHAR_IN_ZONE
- [x] `0583` IS_PLAYER_IN_INFO_ZONE
- [x] `0843` GET_NAME_OF_ZONE
- [x] `08F1` GET_NAME_OF_INFO_ZONE

## Completed vehicle model queries

- [x] `081F` IS_THIS_MODEL_A_PLANE
- [x] `0820` IS_THIS_MODEL_A_HELI
- [x] [`09B2`](src/game/scm_vm.cpp#L8804) GET_RANDOM_CAR_MODEL_IN_MEMORY
- [x] `0A01` IS_THIS_MODEL_A_CAR

## Completed model streaming commands

- [x] [`0247`](src/game/scm_vm.cpp#L8838) REQUEST_MODEL
- [x] [`0248`](src/game/scm_vm.cpp#L8843) HAS_MODEL_LOADED
- [x] [`0249`](src/game/scm_vm.cpp#L8849) MARK_MODEL_AS_NO_LONGER_NEEDED
- [x] [`038B`](src/game/scm_vm.cpp#L8854) LOAD_ALL_MODELS_NOW
- [x] [`0488`](src/game/scm_vm.cpp#L8816) IS_MODEL_AVAILABLE
- [x] [`07DE`](src/game/scm_vm.cpp#L8815) IS_MODEL_IN_CDIMAGE

## Completed scene streaming commands

- [x] [`03AF`](src/game/scm_vm.cpp#L6099) SWITCH_STREAMING
- [x] [`03CB`](src/game/scm_vm.cpp#L8866) LOAD_SCENE
- [x] [`04E4`](src/game/scm_vm.cpp#L8860) REQUEST_COLLISION
- [x] [`0A0B`](src/game/scm_vm.cpp#L8867) LOAD_SCENE_IN_DIRECTION

## Completed collision loading commands

- [x] [`04F0`](src/game/scm_vm.cpp#L7458) IS_CHAR_WAITING_FOR_WORLD_COLLISION
- [x] [`04F1`](src/game/scm_vm.cpp#L7459) IS_CAR_WAITING_FOR_WORLD_COLLISION
- [x] [`0574`](src/game/scm_vm.cpp#L7465) FREEZE_CAR_POSITION_AND_DONT_LOAD_COLLISION
- [x] [`0575`](src/game/scm_vm.cpp#L7467) FREEZE_CHAR_POSITION_AND_DONT_LOAD_COLLISION
- [x] [`0587`](src/game/scm_vm.cpp#L7466) SET_LOAD_COLLISION_FOR_CAR_FLAG
- [x] [`0588`](src/game/scm_vm.cpp#L7468) SET_LOAD_COLLISION_FOR_CHAR_FLAG

## Completed coordinate commands

- [x] [`0972`](src/game/scm_vm.cpp#L5871) SET_CHAR_COORDINATES_NO_OFFSET
- [x] [`088C`](src/game/scm_vm.cpp#L8315) SET_CAR_COORDINATES_NO_OFFSET

## Completed area commands

- [x] [`0860`](src/game/scm_vm.cpp#L8683) `SET_CHAR_AREA_VISIBLE`
- [x] [`0840`](src/game/scm_vm.cpp#L5940) `SET_VEHICLE_AREA_VISIBLE`

## Completed entry and exit commands

- [x] [`08AD`](src/game/scm_vm.cpp#L8693) `SET_CHAR_HAS_USED_ENTRY_EXIT`
- [x] [`094C`](src/game/scm_vm.cpp#L8699) `GET_POSITION_OF_ENTRY_EXIT_CHAR_USED`
- [x] [`08DC`](src/game/scm_vm.cpp#L11842) `SET_BLIP_ENTRY_EXIT`
- [x] [`0864`](src/game/scm_vm.cpp#L8947) `ENABLE_ENTRY_EXIT_PLAYER_GROUP_WARPING`
- [x] [`098E`](src/game/scm_vm.cpp#L8717) `SET_NAMED_ENTRY_EXIT_FLAG`
- [x] [`09B4`](src/game/scm_vm.cpp#L8725) `SET_CLOSEST_ENTRY_EXIT_FLAG`

## Completed contact queries

- [x] [`0547`](src/game/scm_vm.cpp#L9205) `IS_CHAR_TOUCHING_VEHICLE`
- [x] [`0A1B`](src/game/scm_vm.cpp#L5778) `IS_CHAR_TOUCHING_CHAR`
- [x] [`095D`](src/game/scm_vm.cpp#L6043) `IS_CHAR_STUCK_UNDER_CAR`
- [x] [`09CB`](src/game/scm_vm.cpp#L7308) `IS_CAR_TOUCHING_CAR`
- [x] [`0897`](src/game/scm_vm.cpp#L9406) `IS_VEHICLE_TOUCHING_OBJECT`
- [x] [`0179`](src/game/scm_vm.cpp#L9406) `IS_CHAR_TOUCHING_OBJECT`
- [x] [`023B`](src/game/scm_vm.cpp#L9406) `IS_CHAR_TOUCHING_OBJECT_ON_FOOT`

## Completed movement commands

- [x] [`05D3`](src/game/scm_vm.cpp#L7810) `TASK_GO_STRAIGHT_TO_COORD`
- [x] [`05F5`](src/game/scm_vm.cpp#L7810) `TASK_FOLLOW_PATH_NODES_TO_COORD`
- [x] [`0639`](src/game/scm_vm.cpp#L7812) `TASK_TURN_CHAR_TO_FACE_CHAR`
- [x] [`06BA`](src/game/scm_vm.cpp#L7812) `TASK_TURN_CHAR_TO_FACE_COORD`
- [x] [`0A2E`](src/game/scm_vm.cpp#L7852) `TASK_FOLLOW_PATH_NODES_TO_COORD_WITH_RADIUS`

## Completed vehicle driving commands

- [x] [`00A7`](src/game/scm_vm.cpp#L7344) `CAR_GOTO_COORDINATES`
- [x] [`00A8`](src/game/scm_vm.cpp#L7391) `CAR_WANDER_RANDOMLY`
- [x] [`02C2`](src/game/scm_vm.cpp#L7344) `CAR_GOTO_COORDINATES_ACCURATE`
- [x] [`05D1`](src/game/scm_vm.cpp#L7809) `TASK_CAR_DRIVE_TO_COORD`
- [x] [`05D2`](src/game/scm_vm.cpp#L7800) `TASK_CAR_DRIVE_WANDER`
- [x] [`0704`](src/game/scm_vm.cpp#L7304) `CAR_GOTO_COORDINATES_RACING`
- [x] [`07E7`](src/game/scm_vm.cpp#L7916) `TASK_DRIVE_POINT_ROUTE_ADVANCED`

## Vehicle pursuit and formation handlers

00AF and 06E1 dispatch the named mission IDs 0–68. The DS uses local
roads and existing flight and boat controllers. Verify each mission
against its script before assuming PC parity. Parking uses final heading
alignment. Boat encounters and aerial combat use simplified behaviours.
A coordinate or recording mission needs an existing destination or track
unless a target vehicle supplies the destination.

- [x] [`00AF`](src/game/scm_vm.cpp#L6105) `SET_CAR_MISSION`
- [x] [`05F1`](src/game/scm_vm.cpp#L7382) `SET_CAR_ESCORT_CAR_LEFT`
- [x] [`05F2`](src/game/scm_vm.cpp#L7383) `SET_CAR_ESCORT_CAR_RIGHT`
- [x] [`05F3`](src/game/scm_vm.cpp#L7384) `SET_CAR_ESCORT_CAR_REAR`
- [x] [`05F4`](src/game/scm_vm.cpp#L7385) `SET_CAR_ESCORT_CAR_FRONT`
- [x] [`06E1`](src/game/scm_vm.cpp#L7799) `TASK_CAR_MISSION`
- [x] [`07F8`](src/game/scm_vm.cpp#L7305) `SET_CAR_FOLLOW_CAR`
- [x] [`0987`](src/game/scm_vm.cpp#L7306) `GET_CAR_BLOCKING_CAR`

## Driving policy and recovery handlers

- [x] [`00AD`](src/game/scm_vm.cpp#L5982) `SET_CAR_CRUISE_SPEED`
- [x] [`0428`](src/game/scm_vm.cpp#L5965) `SET_CAR_AVOID_LEVEL_TRANSITIONS`
- [x] [`0466`](src/game/scm_vm.cpp#L5967) `SET_CAR_STAY_IN_FAST_LANE`
- [x] [`0477`](src/game/scm_vm.cpp#L7303) `SET_CAR_TEMP_ACTION`
- [x] [`04BD`](src/game/scm_vm.cpp#L6106) `MARK_CAR_AS_CONVOY_CAR`
- [x] [`04E0`](src/game/scm_vm.cpp#L5941) `SET_CAR_STRAIGHT_LINE_DISTANCE`
- [x] [`06C7`](src/game/scm_vm.cpp#L7842) `TASK_CAR_TEMP_ACTION`
- [x] [`0714`](src/game/scm_vm.cpp#L5968) `SET_CAR_STAY_IN_SLOW_LANE`
- [x] [`072F`](src/game/scm_vm.cpp#L9211) `ADD_STUCK_CAR_CHECK_WITH_WARP`
- [x] [`073B`](src/game/scm_vm.cpp#L5969) `SET_CAR_CAN_GO_AGAINST_TRAFFIC`

## Frequently used mission commands

The regression suite covers all 15 commands. Profile rules currently
cover six event types. The task pool keeps vacant status 3 internal.
Animation requests share four slots and time out after two seconds.
Mission banks use the DS sound cache and missing audio allows progress.

- [x] [`0618`](src/game/scm_vm.cpp#L9958) `PERFORM_SEQUENCE_TASK`
- [x] [`040D`](src/game/scm_vm.cpp#L10281) `CLEAR_MISSION_AUDIO`
- [x] [`0605`](src/game/scm_vm.cpp#L10021) `TASK_PLAY_ANIM`
- [x] [`015F`](src/game/scm_vm.cpp#L11518) `SET_FIXED_CAMERA_POSITION`
- [x] [`0395`](src/game/scm_vm.cpp#L11231) `CLEAR_AREA`
- [x] [`0160`](src/game/scm_vm.cpp#L11538) `POINT_CAMERA_AT_POINT`
- [x] [`03D0`](src/game/scm_vm.cpp#L10278) `HAS_MISSION_AUDIO_LOADED`
- [x] [`02E2`](src/game/scm_vm.cpp#L7670) `SET_CHAR_ACCURACY`
- [x] [`03D1`](src/game/scm_vm.cpp#L10279) `PLAY_MISSION_AUDIO`
- [x] [`03D5`](src/game/scm_vm.cpp#L10465) `CLEAR_THIS_PRINT`
- [x] [`018B`](src/game/scm_vm.cpp#L11862) `CHANGE_BLIP_DISPLAY`
- [x] [`0812`](src/game/scm_vm.cpp#L10022) `TASK_PLAY_ANIM_NON_INTERRUPTABLE`
- [x] [`060B`](src/game/scm_vm.cpp#L11393) `SET_CHAR_DECISION_MAKER`
- [x] [`062E`](src/game/scm_vm.cpp#L10092) `GET_SCRIPT_TASK_STATUS`
- [x] [`03CF`](src/game/scm_vm.cpp#L10277) `LOAD_MISSION_AUDIO`

## Mission audio, actor behaviour and text

Mission sample completion includes replays. A stay request survives actor
streaming. Animation queries include visible locomotion and facial clips.
Player-only damage also filters unattributed damage before armour loss.
The bottom screen supports up to 16 script text lines per tick.

- [x] [`03D2`](src/game/scm_vm.cpp#L10280) `HAS_MISSION_AUDIO_FINISHED`
- [x] [`0638`](src/game/scm_vm.cpp#L7811) `TASK_STAY_IN_SAME_PLACE`
- [x] [`0611`](src/game/scm_vm.cpp#L10072) `IS_CHAR_PLAYING_ANIM`
- [x] [`02A9`](src/game/scm_vm.cpp#L6639) `SET_CHAR_ONLY_DAMAGED_BY_PLAYER`
- [x] [`033E`](src/game/scm_vm.cpp#L10392) `DISPLAY_TEXT`

## Point routes, mission sound events and speech

Point routes store eight positions without patrol labels. Mission events
use two shared effect slots and one ambience stream. Stereo pairs and
layered impacts use a single sample. The speech reservation blocks
ambient speech while allowing scripted dialogue.

- [x] [`05D7`](src/game/scm_vm.cpp#L7899) `EXTEND_ROUTE`
- [x] [`097A`](src/game/scm_vm.cpp#L10211) `REPORT_MISSION_AUDIO_EVENT_AT_POSITION`
- [x] [`0A09`](src/game/scm_vm.cpp#L10180) `SHUT_CHAR_UP_FOR_SCRIPTED_SPEECH`

## Free roam parking, shoppers and voice contexts

CARPARK1 supplies per-deck parking requests. Map attractor queries check
arrival and live object state. A nearby pedestrian can visit an idle shop
and gives way when the player approaches.

Three related handlers still need work. Static object brains (0929) run
only for validated map scripts. FOODBRAINS now registers its cashier with
061D, but the fifth argument is still undocumented. Speech (0947) covers
ten more shop voices and dealer greetings. Other voices remain unmapped.

- [x] [`03C5`](src/game/scm_vm.cpp#L8035) `CREATE_RANDOM_CAR_FOR_CAR_PARK`
- [x] [`09C5`](src/game/scm_vm.cpp#L11070) `IS_CHAR_USING_MAP_ATTRACTOR`

## Bike stunts

Bicycles and motorcycles support wheelies and stoppies. The VM checks
grounded axles, pitch and forward travel. Each category retains the latest
duration and distance. A short HUD timer leaves the result visible on landing.

- [x] [`04FC`](src/game/scm_vm.cpp#L6721) `GET_WHEELIE_STATS`
- [x] [`07F1`](src/game/scm_vm.cpp#L6722) `IS_PLAYER_PERFORMING_WHEELIE`
- [x] [`07F2`](src/game/scm_vm.cpp#L6723) `IS_PLAYER_PERFORMING_STOPPIE`

## Overview

| Category | Opcodes |
|---|---:|
| [Characters and groups](#bereich-1) | 134 |
| [NPC tasks](#bereich-2) | 75 |
| [Player and controls](#bereich-3) | 37 |
| [Vehicles and garages](#bereich-4) | 99 |
| [Aircraft, trains, boats and trailers](#bereich-5) | 39 |
| [World and paths](#bereich-6) | 73 |
| [Objects and pickups](#bereich-7) | 58 |
| [Camera and cutscenes](#bereich-8) | 39 |
| [Lighting and effects](#bereich-9) | 38 |
| [HUD, radar and text](#bereich-10) | 57 |
| [Audio and conversations](#bereich-11) | 16 |
| [Streaming and scripts](#bereich-12) | 17 |
| [Gameplay and statistics](#bereich-13) | 75 |
| [Shops and menus](#bereich-14) | 17 |
| [Math](#bereich-15) | 1 |
| **Total** | **775** |

<a id="bereich-1"></a>
## Characters and groups (134)

- [ ] [`0114`](src/game/scm_vm.cpp#L6824) `ADD_AMMO_TO_CHAR`
- [ ] [`0129`](src/game/scm_vm.cpp#L7215) `CREATE_CHAR_INSIDE_CAR`
- [ ] [`017B`](src/game/scm_vm.cpp#L6825) `SET_CHAR_AMMO`
- [ ] [`01C5`](src/game/scm_vm.cpp#L5911) `DONT_REMOVE_CHAR`
- [ ] [`0237`](src/game/scm_vm.cpp#L6962) `SET_GANG_WEAPONS`
- [ ] [`0245`](src/game/scm_vm.cpp#L9054) `SET_ANIM_GROUP_FOR_CHAR`
- [ ] [`02AB`](src/game/scm_vm.cpp#L6637) `SET_CHAR_PROOFS`
- [ ] [`02CB`](src/game/scm_vm.cpp#L8517) `IS_CHAR_ON_SCREEN`
- [ ] [`02D6`](src/game/scm_vm.cpp#L7508) `IS_CHAR_SHOOTING_IN_AREA`
- [ ] [`031D`](src/game/scm_vm.cpp#L9175) `HAS_CHAR_BEEN_DAMAGED_BY_WEAPON`
- [ ] [`0321`](src/game/scm_vm.cpp#L7628) `EXPLODE_CHAR_HEAD`
- [ ] [`0332`](src/game/scm_vm.cpp#L7665) `SET_CHAR_BLEEDING`
- [ ] [`0337`](src/game/scm_vm.cpp#L5937) `SET_CHAR_VISIBLE`
- [ ] [`034F`](src/game/scm_vm.cpp#L5912) `REMOVE_CHAR_ELEGANTLY`
- [ ] [`0350`](src/game/scm_vm.cpp#L5963) `SET_CHAR_STAY_IN_SAME_PLACE`
- [ ] [`0364`](src/game/scm_vm.cpp#L8500) `HAS_CHAR_SPOTTED_CHAR`
- [ ] [`036A`](src/game/scm_vm.cpp#L8105) `WARP_CHAR_INTO_CAR`
- [ ] [`0376`](src/game/scm_vm.cpp#L7165) `CREATE_RANDOM_CHAR`
- [ ] [`0393`](src/game/scm_vm.cpp#L10071) `SET_CHAR_ANIM_SPEED`
- [ ] [`039E`](src/game/scm_vm.cpp#L6647) `SET_CHAR_CANT_BE_DRAGGED_OUT`
- [ ] [`03A3`](src/game/scm_vm.cpp#L5851) `IS_CHAR_MALE`
- [ ] [`03FE`](src/game/scm_vm.cpp#L5856) `SET_CHAR_MONEY`
- [ ] [`0430`](src/game/scm_vm.cpp#L7249) `WARP_CHAR_INTO_CAR_AS_PASSENGER`
- [ ] [`0433`](src/game/scm_vm.cpp#L7662) `SET_CHAR_IS_CHRIS_CRIMINAL`
- [ ] [`0446`](src/game/scm_vm.cpp#L6645) `SET_CHAR_SUFFERS_CRITICAL_HITS`
- [ ] [`0464`](src/game/scm_vm.cpp#L5740) `ATTACH_CHAR_TO_CAR`
- [ ] [`046D`](src/game/scm_vm.cpp#L8880) `GET_NUMBER_OF_FOLLOWERS`
- [ ] [`0480`](src/game/scm_vm.cpp#L8502) `CAN_CHAR_SEE_DEAD_CHAR`
- [ ] [`0489`](src/game/scm_vm.cpp#L10179) `SHUT_CHAR_UP`
- [ ] [`0491`](src/game/scm_vm.cpp#L6865) `HAS_CHAR_GOT_WEAPON`
- [ ] [`04AD`](src/game/scm_vm.cpp#L5709) `IS_CHAR_IN_WATER`
- [ ] [`04B8`](src/game/scm_vm.cpp#L6812) `GET_CHAR_WEAPON_IN_SLOT`
- [ ] [`04C5`](src/game/scm_vm.cpp#L8519) `HAS_CHAR_BEEN_PHOTOGRAPHED`
- [ ] [`04D7`](src/game/scm_vm.cpp#L7469) `FREEZE_CHAR_POSITION`
- [ ] [`04D8`](src/game/scm_vm.cpp#L6631) `SET_CHAR_DROWNS_IN_WATER`
- [ ] [`04F4`](src/game/scm_vm.cpp#L5740) `ATTACH_CHAR_TO_OBJECT`
- [ ] [`0503`](src/game/scm_vm.cpp#L9118) `CREATE_SWAT_ROPE`
- [ ] [`051A`](src/game/scm_vm.cpp#L9188) `HAS_CHAR_BEEN_DAMAGED_BY_CHAR`
- [ ] [`051B`](src/game/scm_vm.cpp#L9189) `HAS_CHAR_BEEN_DAMAGED_BY_CAR`
- [ ] [`0526`](src/game/scm_vm.cpp#L6634) `SET_CHAR_STAY_IN_CAR_WHEN_JACKED`
- [ ] [`054A`](src/game/scm_vm.cpp#L7671) `SET_CHAR_CAN_BE_SHOT_IN_VEHICLE`
- [ ] [`0560`](src/game/scm_vm.cpp#L7214) `CREATE_RANDOM_CHAR_AS_DRIVER`
- [ ] [`0561`](src/game/scm_vm.cpp#L7170) `CREATE_RANDOM_CHAR_AS_PASSENGER`
- [ ] [`0568`](src/game/scm_vm.cpp#L6646) `SET_CHAR_NEVER_TARGETTED`
- [ ] [`0597`](src/game/scm_vm.cpp#L7504) `IS_CHAR_DUCKING`
- [ ] [`060A`](src/game/scm_vm.cpp#L11351) `LOAD_CHAR_DECISION_MAKER`
- [ ] [`060F`](src/game/scm_vm.cpp#L5939) `SET_SENSE_RANGE`
- [ ] [`0612`](src/game/scm_vm.cpp#L10073) `SET_CHAR_ANIM_PLAYING_FLAG`
- [ ] [`0613`](src/game/scm_vm.cpp#L10074) `GET_CHAR_ANIM_CURRENT_TIME`
- [ ] [`0614`](src/game/scm_vm.cpp#L10075) `SET_CHAR_ANIM_CURRENT_TIME`
- [ ] [`0619`](src/game/scm_vm.cpp#L11219) `SET_CHAR_COLLISION`
- [ ] [`061A`](src/game/scm_vm.cpp#L10076) `GET_CHAR_ANIM_TOTAL_TIME`
- [ ] [`061D`](src/game/scm_vm.cpp#L11113) `ADD_ATTRACTOR`
- [ ] [`061E`](src/game/scm_vm.cpp#L11141) `CLEAR_ATTRACTOR`
- [ ] [`0621`](src/game/scm_vm.cpp#L11150) `CREATE_CHAR_AT_ATTRACTOR`
- [ ] [`062F`](src/game/scm_vm.cpp#L8895) `CREATE_GROUP`
- [ ] [`0630`](src/game/scm_vm.cpp#L8981) `SET_GROUP_LEADER`
- [ ] [`0631`](src/game/scm_vm.cpp#L8982) `SET_GROUP_MEMBER`
- [ ] [`0642`](src/game/scm_vm.cpp#L11164) `IS_CHAR_AT_SCRIPTED_ATTRACTOR`
- [ ] [`0648`](src/game/scm_vm.cpp#L7832) `SET_FOLLOW_NODE_THRESHOLD_DISTANCE`
- [ ] [`065C`](src/game/scm_vm.cpp#L11403) `REMOVE_DECISION_MAKER`
- [ ] [`0680`](src/game/scm_vm.cpp#L11142) `ADD_PEDTYPE_AS_ATTRACTOR_USER`
- [ ] [`06A7`](src/game/scm_vm.cpp#L5740) `ATTACH_CHAR_TO_BIKE`
- [ ] [`06AC`](src/game/scm_vm.cpp#L7614) `GET_CHAR_SPEED`
- [ ] [`06AD`](src/game/scm_vm.cpp#L11385) `SET_GROUP_DECISION_MAKER`
- [ ] [`06AE`](src/game/scm_vm.cpp#L11348) `LOAD_GROUP_DECISION_MAKER`
- [ ] [`06F0`](src/game/scm_vm.cpp#L8917) `SET_GROUP_SEPARATION_RANGE`
- [ ] [`06FF`](src/game/scm_vm.cpp#L5783) `ARE_ANY_CHARS_NEAR_CHAR`
- [ ] [`0708`](src/game/scm_vm.cpp#L11322) `CLEAR_CHAR_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`0709`](src/game/scm_vm.cpp#L11323) `ADD_CHAR_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`070B`](src/game/scm_vm.cpp#L9983) `DROP_OBJECT`
- [ ] [`0741`](src/game/scm_vm.cpp#L6777) `HAS_CHAR_BEEN_ARRESTED`
- [ ] [`0749`](src/game/scm_vm.cpp#L11320) `CLEAR_GROUP_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`074A`](src/game/scm_vm.cpp#L11321) `ADD_GROUP_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`074E`](src/game/scm_vm.cpp#L7658) `SET_INFORM_RESPECTED_FRIENDS`
- [ ] [`074F`](src/game/scm_vm.cpp#L11045) `IS_CHAR_RESPONDING_TO_EVENT`
- [ ] [`0770`](src/game/scm_vm.cpp#L7659) `SET_CHAR_IS_TARGET_PRIORITY`
- [ ] [`077A`](src/game/scm_vm.cpp#L9036) `SET_CHAR_RELATIONSHIP`
- [ ] [`077B`](src/game/scm_vm.cpp#L9037) `CLEAR_CHAR_RELATIONSHIP`
- [ ] [`077C`](src/game/scm_vm.cpp#L9038) `CLEAR_ALL_CHAR_RELATIONSHIPS`
- [ ] [`07A0`](src/game/scm_vm.cpp#L9958) `PERFORM_SEQUENCE_TASK_FROM_PROGRESS`
- [ ] [`07A1`](src/game/scm_vm.cpp#L9087) `SET_NEXT_DESIRED_MOVE_STATE`
- [ ] [`07A9`](src/game/scm_vm.cpp#L9589) `IS_CHAR_IN_ANY_SEARCHLIGHT`
- [ ] [`07B3`](src/game/scm_vm.cpp#L8904) `SET_GROUP_DEFAULT_TASK_ALLOCATOR`
- [ ] [`07CB`](src/game/scm_vm.cpp#L8965) `LISTEN_TO_PLAYER_GROUP_COMMANDS`
- [ ] [`07DD`](src/game/scm_vm.cpp#L7673) `SET_CHAR_SHOOT_RATE`
- [ ] [`07E5`](src/game/scm_vm.cpp#L11352) `COPY_CHAR_DECISION_MAKER`
- [ ] [`07E6`](src/game/scm_vm.cpp#L11349) `COPY_GROUP_DECISION_MAKER`
- [ ] [`07FE`](src/game/scm_vm.cpp#L7674) `GIVE_MELEE_ATTACK_TO_CHAR`
- [ ] [`080E`](src/game/scm_vm.cpp#L11046) `GET_CHAR_HIGHEST_PRIORITY_EVENT`
- [ ] [`0816`](src/game/scm_vm.cpp#L5962) `SET_CHAR_KINDA_STAY_IN_SAME_PLACE`
- [ ] [`0818`](src/game/scm_vm.cpp#L7500) `IS_CHAR_IN_AIR`
- [ ] [`0819`](src/game/scm_vm.cpp#L5791) `GET_CHAR_HEIGHT_ABOVE_GROUND`
- [ ] [`081A`](src/game/scm_vm.cpp#L7675) `SET_CHAR_WEAPON_SKILL`
- [ ] [`083C`](src/game/scm_vm.cpp#L5811) `SET_CHAR_VELOCITY`
- [ ] [`083D`](src/game/scm_vm.cpp#L5829) `GET_CHAR_VELOCITY`
- [ ] [`083E`](src/game/scm_vm.cpp#L5812) `SET_CHAR_ROTATION`
- [ ] [`0856`](src/game/scm_vm.cpp#L5857) `SET_CHAR_ALLOWED_TO_DUCK`
- [ ] [`087D`](src/game/scm_vm.cpp#L9949) `SET_GROUP_SEQUENCE`
- [ ] [`087E`](src/game/scm_vm.cpp#L7667) `SET_CHAR_DROPS_WEAPONS_WHEN_DEAD`
- [ ] [`087F`](src/game/scm_vm.cpp#L8924) `SET_CHAR_NEVER_LEAVES_GROUP`
- [ ] [`0887`](src/game/scm_vm.cpp#L5756) `SET_HEADING_LIMIT_FOR_ATTACHED_CHAR`
- [ ] [`0889`](src/game/scm_vm.cpp#L5830) `GET_DEAD_CHAR_COORDINATES`
- [ ] [`089F`](src/game/scm_vm.cpp#L5792) `GET_PED_TYPE`
- [ ] [`08AF`](src/game/scm_vm.cpp#L9102) `SET_CHAR_MAX_HEALTH`
- [ ] [`08C6`](src/game/scm_vm.cpp#L6107) `SET_CHAR_CAN_BE_KNOCKED_OFF_BIKE`
- [ ] [`08C7`](src/game/scm_vm.cpp#L5870) `SET_CHAR_COORDINATES_DONT_WARP_GANG`
- [ ] [`093B`](src/game/scm_vm.cpp#L7660) `SET_CHAR_BULLETPROOF_VEST`
- [ ] [`0940`](src/game/scm_vm.cpp#L8953) `SET_GROUP_FOLLOW_STATUS`
- [ ] [`0946`](src/game/scm_vm.cpp#L7668) `SET_CHAR_USES_UPPERBODY_DAMAGE_ANIMS_ONLY`
- [ ] [`0947`](src/game/scm_vm.cpp#L10152) `SET_CHAR_SAY_CONTEXT`
- [ ] [`094D`](src/game/scm_vm.cpp#L10198) `IS_CHAR_TALKING`
- [ ] [`094E`](src/game/scm_vm.cpp#L10181) `DISABLE_CHAR_SPEECH`
- [ ] [`094F`](src/game/scm_vm.cpp#L10182) `ENABLE_CHAR_SPEECH`
- [ ] [`0961`](src/game/scm_vm.cpp#L5964) `SET_CHAR_KEEP_TASK`
- [ ] [`0965`](src/game/scm_vm.cpp#L5710) `IS_CHAR_SWIMMING`
- [ ] [`0966`](src/game/scm_vm.cpp#L5793) `GET_CHAR_SWIM_STATE`
- [ ] [`0978`](src/game/scm_vm.cpp#L11350) `COPY_SHARED_CHAR_DECISION_MAKER`
- [ ] [`0982`](src/game/scm_vm.cpp#L7661) `SET_CHAR_FORCE_DIE_IN_CAR`
- [ ] [`09A1`](src/game/scm_vm.cpp#L9983) `DROP_SECOND_OBJECT`
- [ ] [`09A7`](src/game/scm_vm.cpp#L7663) `SET_CHAR_DRUGGED_UP`
- [ ] [`09A8`](src/game/scm_vm.cpp#L7559) `IS_CHAR_HEAD_MISSING`
- [ ] [`09B5`](src/game/scm_vm.cpp#L7669) `SET_CHAR_SIGNAL_AFTER_KILL`
- [ ] [`09B6`](src/game/scm_vm.cpp#L7664) `SET_CHAR_WANTED_BY_POLICE`
- [ ] [`09BC`](src/game/scm_vm.cpp#L5869) `SET_CHAR_COORDINATES_DONT_WARP_GANG_NO_OFFSET`
- [ ] [`09C9`](src/game/scm_vm.cpp#L7307) `REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION`
- [ ] [`09D5`](src/game/scm_vm.cpp#L10153) `SET_CHAR_SAY_CONTEXT_IMPORTANT`
- [ ] [`09D6`](src/game/scm_vm.cpp#L10154) `SET_CHAR_SAY_SCRIPT`
- [ ] [`09ED`](src/game/scm_vm.cpp#L8501) `HAS_CHAR_SPOTTED_CHAR_IN_FRONT`
- [ ] [`09F2`](src/game/scm_vm.cpp#L11410) `DOES_DECISION_MAKER_EXIST`
- [ ] [`09F4`](src/game/scm_vm.cpp#L7833) `IGNORE_HEIGHT_DIFFERENCE_FOLLOWING_NODES`
- [ ] [`09F6`](src/game/scm_vm.cpp#L6635) `SET_CHAR_GET_OUT_UPSIDE_DOWN_CAR`
- [ ] [`0A27`](src/game/scm_vm.cpp#L7666) `SET_DEATH_WEAPONS_PERSIST`
- [ ] [`0A28`](src/game/scm_vm.cpp#L5230) `SET_SWIM_SPEED`

<a id="bereich-2"></a>
## NPC tasks (75)

- [ ] [`04EB`](src/game/scm_vm.cpp#L7781) `TASK_TOGGLE_DUCK`
- [ ] [`05B9`](src/game/scm_vm.cpp#L7804) `TASK_PAUSE`
- [ ] [`05BA`](src/game/scm_vm.cpp#L7804) `TASK_STAND_STILL`
- [ ] [`05BB`](src/game/scm_vm.cpp#L7782) `TASK_FALL_AND_GET_UP`
- [ ] [`05BC`](src/game/scm_vm.cpp#L7784) `TASK_JUMP`
- [ ] [`05BE`](src/game/scm_vm.cpp#L7786) `TASK_DIE`
- [ ] [`05BF`](src/game/scm_vm.cpp#L7777) `TASK_LOOK_AT_CHAR`
- [ ] [`05C0`](src/game/scm_vm.cpp#L7777) `TASK_LOOK_AT_VEHICLE`
- [ ] [`05C1`](src/game/scm_vm.cpp#L7787) `TASK_SAY`
- [ ] [`05C2`](src/game/scm_vm.cpp#L7788) `TASK_SHAKE_FIST`
- [ ] [`05C7`](src/game/scm_vm.cpp#L7788) `TASK_USE_ATM`
- [ ] [`05C9`](src/game/scm_vm.cpp#L7795) `TASK_LOOK_ABOUT`
- [ ] [`05CB`](src/game/scm_vm.cpp#L7808) `TASK_ENTER_CAR_AS_DRIVER`
- [ ] [`05CF`](src/game/scm_vm.cpp#L7805) `TASK_LEAVE_CAR_AND_FLEE`
- [ ] [`05D8`](src/game/scm_vm.cpp#L7913) `TASK_FOLLOW_POINT_ROUTE`
- [ ] [`05D9`](src/game/scm_vm.cpp#L7843) `TASK_GOTO_CHAR`
- [ ] [`05DA`](src/game/scm_vm.cpp#L7844) `TASK_FLEE_POINT`
- [ ] [`05DB`](src/game/scm_vm.cpp#L7845) `TASK_FLEE_CHAR`
- [ ] [`05DC`](src/game/scm_vm.cpp#L7846) `TASK_SMART_FLEE_POINT`
- [ ] [`05DD`](src/game/scm_vm.cpp#L7802) `TASK_SMART_FLEE_CHAR`
- [ ] [`05DE`](src/game/scm_vm.cpp#L7811) `TASK_WANDER_STANDARD`
- [ ] [`0603`](src/game/scm_vm.cpp#L7810) `TASK_GO_TO_COORD_ANY_MEANS`
- [ ] [`0622`](src/game/scm_vm.cpp#L7803) `TASK_LEAVE_CAR_IMMEDIATELY`
- [ ] [`0633`](src/game/scm_vm.cpp#L7847) `TASK_LEAVE_ANY_CAR`
- [ ] [`0634`](src/game/scm_vm.cpp#L7725) `TASK_KILL_CHAR_ON_FOOT_WHILE_DUCKING`
- [ ] [`0635`](src/game/scm_vm.cpp#L7793) `TASK_AIM_GUN_AT_CHAR`
- [ ] [`0637`](src/game/scm_vm.cpp#L7726) `TASK_GO_TO_COORD_WHILE_SHOOTING`
- [ ] [`0655`](src/game/scm_vm.cpp#L7777) `TASK_LOOK_AT_OBJECT`
- [ ] [`0667`](src/game/scm_vm.cpp#L7727) `TASK_AIM_GUN_AT_COORD`
- [ ] [`0668`](src/game/scm_vm.cpp#L7794) `TASK_SHOOT_AT_COORD`
- [ ] [`0672`](src/game/scm_vm.cpp#L7728) `TASK_DESTROY_CAR`
- [ ] [`0673`](src/game/scm_vm.cpp#L7782) `TASK_DIVE_AND_GET_UP`
- [ ] [`0676`](src/game/scm_vm.cpp#L7806) `TASK_SHUFFLE_TO_NEXT_CAR_SEAT`
- [ ] [`0677`](src/game/scm_vm.cpp#L7778) `TASK_CHAT_WITH_CHAR`
- [ ] [`0688`](src/game/scm_vm.cpp#L7780) `TASK_TOGGLE_PED_THREAT_SCANNER`
- [ ] [`06A5`](src/game/scm_vm.cpp#L7782) `TASK_DIVE_FROM_ATTACHMENT_AND_GET_UP`
- [ ] [`06A8`](src/game/scm_vm.cpp#L7801) `TASK_GOTO_CHAR_OFFSET`
- [ ] [`06A9`](src/game/scm_vm.cpp#L7777) `TASK_LOOK_AT_COORD`
- [ ] [`06B0`](src/game/scm_vm.cpp#L7789) `TASK_SIT_DOWN`
- [ ] [`06BB`](src/game/scm_vm.cpp#L7915) `TASK_DRIVE_POINT_ROUTE`
- [ ] [`06C2`](src/game/scm_vm.cpp#L7729) `TASK_GO_TO_COORD_WHILE_AIMING`
- [ ] [`06E2`](src/game/scm_vm.cpp#L9971) `TASK_GO_TO_OBJECT`
- [ ] [`06E3`](src/game/scm_vm.cpp#L7715) `TASK_WEAPON_ROLL`
- [ ] [`06E4`](src/game/scm_vm.cpp#L7813) `TASK_CHAR_ARREST_CHAR`
- [ ] [`070A`](src/game/scm_vm.cpp#L9996) `TASK_PICK_UP_OBJECT`
- [ ] [`0713`](src/game/scm_vm.cpp#L7730) `TASK_DRIVE_BY`
- [ ] [`0729`](src/game/scm_vm.cpp#L7779) `TASK_USE_MOBILE_PHONE`
- [ ] [`072A`](src/game/scm_vm.cpp#L7808) `TASK_WARP_CHAR_INTO_CAR_AS_DRIVER`
- [ ] [`072B`](src/game/scm_vm.cpp#L7807) `TASK_WARP_CHAR_INTO_CAR_AS_PASSENGER`
- [ ] [`074C`](src/game/scm_vm.cpp#L7798) `TASK_USE_ATTRACTOR`
- [ ] [`074D`](src/game/scm_vm.cpp#L7731) `TASK_SHOOT_AT_CHAR`
- [ ] [`0751`](src/game/scm_vm.cpp#L7848) `TASK_FLEE_CHAR_ANY_MEANS`
- [ ] [`0762`](src/game/scm_vm.cpp#L7786) `TASK_DEAD`
- [ ] [`0772`](src/game/scm_vm.cpp#L7849) `TASK_GOTO_CAR`
- [ ] [`078F`](src/game/scm_vm.cpp#L7783) `TASK_CLIMB`
- [ ] [`07A3`](src/game/scm_vm.cpp#L7732) `TASK_GOTO_CHAR_AIMING`
- [ ] [`07A5`](src/game/scm_vm.cpp#L7733) `TASK_KILL_CHAR_ON_FOOT_TIMED`
- [ ] [`07A7`](src/game/scm_vm.cpp#L7785) `TASK_JETPACK`
- [ ] [`07BC`](src/game/scm_vm.cpp#L7797) `TASK_SET_CHAR_DECISION_MAKER`
- [ ] [`07C9`](src/game/scm_vm.cpp#L9972) `TASK_COMPLEX_PICKUP_OBJECT`
- [ ] [`07CD`](src/game/scm_vm.cpp#L10016) `TASK_CHAR_SLIDE_TO_COORD`
- [ ] [`07E1`](src/game/scm_vm.cpp#L7783) `TASK_SWIM_TO_COORD`
- [ ] [`0804`](src/game/scm_vm.cpp#L10017) `TASK_CHAR_SLIDE_TO_COORD_AND_PLAY_ANIM`
- [ ] [`0817`](src/game/scm_vm.cpp#L7914) `TASK_FOLLOW_PATROL_ROUTE`
- [ ] [`0823`](src/game/scm_vm.cpp#L7841) `TASK_GREET_PARTNER`
- [ ] [`0829`](src/game/scm_vm.cpp#L10018) `TASK_DIE_NAMED_ANIM`
- [ ] [`0850`](src/game/scm_vm.cpp#L7850) `TASK_FOLLOW_FOOTSTEPS`
- [ ] [`0859`](src/game/scm_vm.cpp#L7851) `TASK_WALK_ALONGSIDE_CHAR`
- [ ] [`085B`](src/game/scm_vm.cpp#L7783) `TASK_KINDA_STAY_IN_SAME_PLACE`
- [ ] [`088A`](src/game/scm_vm.cpp#L10019) `TASK_PLAY_ANIM_WITH_FLAGS`
- [ ] [`08A0`](src/game/scm_vm.cpp#L11055) `TASK_USE_CLOSEST_MAP_ATTRACTOR`
- [ ] [`099F`](src/game/scm_vm.cpp#L7796) `TASK_SET_IGNORE_WEAPON_RANGE_FLAG`
- [ ] [`09A0`](src/game/scm_vm.cpp#L9995) `TASK_PICK_UP_SECOND_OBJECT`
- [ ] [`0A1A`](src/game/scm_vm.cpp#L10020) `TASK_PLAY_ANIM_SECONDARY`
- [ ] [`0A1D`](src/game/scm_vm.cpp#L7792) `TASK_HAND_GESTURE`

<a id="bereich-3"></a>
## Player and controls (37)

- [ ] [`00E2`](src/game/scm_vm.cpp#L8109) `GET_PAD_STATE`
- [ ] [`015B`](src/game/scm_vm.cpp#L4601) `SHAKE_PAD`
- [ ] [`0293`](src/game/scm_vm.cpp#L6096) `GET_CONTROLLER_MODE`
- [ ] [`0297`](src/game/scm_vm.cpp#L7624) `RESET_NUM_OF_MODELS_KILLED_BY_PLAYER`
- [ ] [`0298`](src/game/scm_vm.cpp#L7566) `GET_NUM_OF_MODELS_KILLED_BY_PLAYER`
- [ ] [`03EE`](src/game/scm_vm.cpp#L5708) `CAN_PLAYER_START_MISSION`
- [ ] [`03EF`](src/game/scm_vm.cpp#L11301) `MAKE_PLAYER_SAFE_FOR_CUTSCENE`
- [ ] [`03FD`](src/game/scm_vm.cpp#L6564) `SET_DRUNK_INPUT_DELAY`
- [ ] [`0494`](src/game/scm_vm.cpp#L8096) `GET_POSITION_OF_ANALOGUE_STICKS`
- [ ] [`04E3`](src/game/scm_vm.cpp#L7650) `SET_PLAYER_MOOD`
- [ ] [`0501`](src/game/scm_vm.cpp#L5295) `SET_PLAYER_CAN_DO_DRIVE_BY`
- [ ] [`052C`](src/game/scm_vm.cpp#L6564) `SET_PLAYER_DRUNKENNESS`
- [ ] [`0563`](src/game/scm_vm.cpp#L6845) `ENSURE_PLAYER_HAS_DRIVE_BY_WEAPON`
- [ ] [`06DF`](src/game/scm_vm.cpp#L5257) `DELETE_PLAYER`
- [ ] [`070D`](src/game/scm_vm.cpp#L7098) `BUILD_PLAYER_MODEL`
- [ ] [`0784`](src/game/scm_vm.cpp#L7094) `GIVE_PLAYER_CLOTHES`
- [ ] [`0793`](src/game/scm_vm.cpp#L7096) `STORE_CLOTHES_STATE`
- [ ] [`0794`](src/game/scm_vm.cpp#L7097) `RESTORE_CLOTHES_STATE`
- [ ] [`07B4`](src/game/scm_vm.cpp#L8971) `SET_PLAYER_GROUP_RECRUITMENT`
- [ ] [`0806`](src/game/scm_vm.cpp#L7567) `GET_TOTAL_NUMBER_OF_PEDS_KILLED_BY_PLAYER`
- [ ] [`0858`](src/game/scm_vm.cpp#L9550) `SET_HEADING_FOR_ATTACHED_PLAYER`
- [ ] [`0861`](src/game/scm_vm.cpp#L9551) `IS_ATTACHED_PLAYER_HEADING_ACHIEVED`
- [ ] [`087B`](src/game/scm_vm.cpp#L7093) `GIVE_PLAYER_CLOTHES_OUTSIDE_SHOP`
- [ ] [`08D0`](src/game/scm_vm.cpp#L5703) `IS_SKIP_CUTSCENE_BUTTON_PRESSED`
- [ ] [`08F5`](src/game/scm_vm.cpp#L8913) `MAKE_PLAYER_GANG_DISAPPEAR`
- [ ] [`08F6`](src/game/scm_vm.cpp#L8914) `MAKE_PLAYER_GANG_REAPPEAR`
- [ ] [`08F7`](src/game/scm_vm.cpp#L7095) `GET_CLOTHES_ITEM`
- [ ] [`0960`](src/game/scm_vm.cpp#L8123) `SET_PLAYER_DISPLAY_VITAL_STATS_BUTTON`
- [ ] [`09C7`](src/game/scm_vm.cpp#L5247) `SET_PLAYER_MODEL`
- [ ] [`09D7`](src/game/scm_vm.cpp#L6517) `FORCE_INTERIOR_LIGHTING_FOR_PLAYER`
- [ ] [`09D9`](src/game/scm_vm.cpp#L5403) `USE_DETONATOR`
- [ ] [`09EB`](src/game/scm_vm.cpp#L5246) `PLAYER_TAKE_OFF_GOGGLES`
- [ ] [`09FF`](src/game/scm_vm.cpp#L4729) `SET_RESPAWN_POINT_FOR_DURATION_OF_MISSION`
- [ ] [`0A20`](src/game/scm_vm.cpp#L8959) `SET_PLAYER_GROUP_TO_FOLLOW_ALWAYS`
- [ ] [`0A31`](src/game/scm_vm.cpp#L8960) `SET_PLAYER_GROUP_TO_FOLLOW_NEVER`
- [ ] [`0A3A`](src/game/scm_vm.cpp#L7573) `IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER`
- [ ] [`0A4A`](src/game/scm_vm.cpp#L4609) `GET_PC_MOUSE_MOVEMENT`

<a id="bereich-4"></a>
## Vehicles and garages (99)

- [ ] [`00AE`](src/game/scm_vm.cpp#L5983) `SET_CAR_DRIVING_STYLE`
- [ ] [`01EA`](src/game/scm_vm.cpp#L7231) `GET_MAXIMUM_NUMBER_OF_PASSENGERS`
- [ ] [`01EC`](src/game/scm_vm.cpp#L8301) `SET_CAR_HEAVY`
- [ ] [`01F3`](src/game/scm_vm.cpp#L9542) `IS_CAR_IN_AIR_PROPER`
- [ ] [`020A`](src/game/scm_vm.cpp#L8550) `LOCK_CAR_DOORS`
- [ ] [`020D`](src/game/scm_vm.cpp#L8075) `IS_CAR_UPRIGHT`
- [ ] [`0216`](src/game/scm_vm.cpp#L6139) `SET_TAXI_LIGHTS`
- [ ] [`021B`](src/game/scm_vm.cpp#L8410) `SET_TARGET_CAR_FOR_MISSION_GARAGE`
- [ ] [`0299`](src/game/scm_vm.cpp#L8411) `ACTIVATE_GARAGE`
- [ ] [`02AA`](src/game/scm_vm.cpp#L6640) `SET_CAR_ONLY_DAMAGED_BY_PLAYER`
- [ ] [`02AC`](src/game/scm_vm.cpp#L6638) `SET_CAR_PROOFS`
- [ ] [`02B9`](src/game/scm_vm.cpp#L8412) `DEACTIVATE_GARAGE`
- [ ] [`02BF`](src/game/scm_vm.cpp#L9232) `IS_CAR_IN_WATER`
- [ ] [`02CA`](src/game/scm_vm.cpp#L8532) `IS_CAR_ON_SCREEN`
- [ ] [`02FA`](src/game/scm_vm.cpp#L8413) `CHANGE_GARAGE_TYPE`
- [ ] [`031E`](src/game/scm_vm.cpp#L9176) `HAS_CAR_BEEN_DAMAGED_BY_WEAPON`
- [ ] [`0338`](src/game/scm_vm.cpp#L8537) `SET_CAR_VISIBLE`
- [ ] [`0360`](src/game/scm_vm.cpp#L8414) `OPEN_GARAGE`
- [ ] [`0361`](src/game/scm_vm.cpp#L8415) `CLOSE_GARAGE`
- [ ] [`0397`](src/game/scm_vm.cpp#L8538) `SWITCH_CAR_SIREN`
- [ ] [`039C`](src/game/scm_vm.cpp#L6632) `SET_CAR_WATERTIGHT`
- [ ] [`03A2`](src/game/scm_vm.cpp#L7302) `SET_CAR_STATUS`
- [ ] [`03AB`](src/game/scm_vm.cpp#L6633) `SET_CAR_STRONG`
- [ ] [`03B0`](src/game/scm_vm.cpp#L8416) `IS_GARAGE_OPEN`
- [ ] [`03B1`](src/game/scm_vm.cpp#L8417) `IS_GARAGE_CLOSED`
- [ ] [`03ED`](src/game/scm_vm.cpp#L6636) `SET_UPSIDEDOWN_CAR_NOT_DAMAGED`
- [ ] [`03F5`](src/game/scm_vm.cpp#L6641) `SET_CAR_CAN_BE_DAMAGED`
- [ ] [`0423`](src/game/scm_vm.cpp#L7372) `SET_CAR_TRACTION`
- [ ] [`046E`](src/game/scm_vm.cpp#L5324) `GIVE_REMOTE_CONTROLLED_MODEL_TO_PLAYER`
- [ ] [`048A`](src/game/scm_vm.cpp#L5350) `SET_ENABLE_RC_DETONATE`
- [ ] [`048B`](src/game/scm_vm.cpp#L7373) `SET_CAR_RANDOM_ROUTE_SEED`
- [ ] [`0495`](src/game/scm_vm.cpp#L8076) `IS_CAR_ON_FIRE`
- [ ] [`04D6`](src/game/scm_vm.cpp#L5351) `SET_ENABLE_RC_DETONATE_ON_CONTACT`
- [ ] [`04DB`](src/game/scm_vm.cpp#L5347) `REMOVE_RC_BUGGY`
- [ ] [`0506`](src/game/scm_vm.cpp#L6313) `SET_CAR_MODEL_COMPONENTS`
- [ ] [`0519`](src/game/scm_vm.cpp#L8265) `FREEZE_CAR_POSITION`
- [ ] [`051C`](src/game/scm_vm.cpp#L9190) `HAS_CAR_BEEN_DAMAGED_BY_CHAR`
- [ ] [`051D`](src/game/scm_vm.cpp#L9191) `HAS_CAR_BEEN_DAMAGED_BY_CAR`
- [ ] [`053F`](src/game/scm_vm.cpp#L6644) `SET_CAN_BURST_CAR_TYRES`
- [ ] [`0594`](src/game/scm_vm.cpp#L6353) `SET_VEHICLE_TO_FADE_IN`
- [ ] [`05EB`](src/game/scm_vm.cpp#L8260) `START_PLAYBACK_RECORDED_CAR`
- [ ] [`0674`](src/game/scm_vm.cpp#L6402) `CUSTOM_PLATE_FOR_NEXT_CAR`
- [ ] [`0683`](src/game/scm_vm.cpp#L9636) `ATTACH_CAR_TO_CAR`
- [ ] [`0684`](src/game/scm_vm.cpp#L9650) `DETACH_CAR`
- [ ] [`068B`](src/game/scm_vm.cpp#L7270) `TASK_EVERYONE_LEAVE_CAR`
- [ ] [`06BE`](src/game/scm_vm.cpp#L8339) `GET_CAR_ROLL`
- [ ] [`06E5`](src/game/scm_vm.cpp#L6207) `GET_AVAILABLE_VEHICLE_MOD`
- [ ] [`06E7`](src/game/scm_vm.cpp#L6209) `ADD_VEHICLE_MOD`
- [ ] [`06E8`](src/game/scm_vm.cpp#L6210) `REMOVE_VEHICLE_MOD`
- [ ] [`06ED`](src/game/scm_vm.cpp#L5942) `GIVE_VEHICLE_PAINTJOB`
- [ ] [`06FD`](src/game/scm_vm.cpp#L8263) `SET_PLAYBACK_SPEED`
- [ ] [`0705`](src/game/scm_vm.cpp#L8261) `START_PLAYBACK_RECORDED_CAR_USING_AI`
- [ ] [`0706`](src/game/scm_vm.cpp#L8264) `SKIP_IN_PLAYBACK_RECORDED_CAR`
- [ ] [`070C`](src/game/scm_vm.cpp#L11640) `EXPLODE_CAR_IN_CUTSCENE`
- [ ] [`0715`](src/game/scm_vm.cpp#L5336) `TAKE_REMOTE_CONTROL_OF_CAR`
- [ ] [`0731`](src/game/scm_vm.cpp#L8340) `SET_CAR_ROLL`
- [ ] [`0763`](src/game/scm_vm.cpp#L8030) `SET_CAR_AS_MISSION_CAR`
- [ ] [`077D`](src/game/scm_vm.cpp#L8341) `GET_CAR_PITCH`
- [ ] [`079D`](src/game/scm_vm.cpp#L9503) `PLAYER_ENTERED_DOCK_CRANE`
- [ ] [`079E`](src/game/scm_vm.cpp#L9503) `PLAYER_ENTERED_BUILDINGSITE_CRANE`
- [ ] [`07D5`](src/game/scm_vm.cpp#L7328) `APPLY_FORCE_TO_CAR`
- [ ] [`07DA`](src/game/scm_vm.cpp#L8316) `ADD_TO_CAR_ROTATION_VELOCITY`
- [ ] [`07DB`](src/game/scm_vm.cpp#L8317) `SET_CAR_ROTATION_VELOCITY`
- [ ] [`07EE`](src/game/scm_vm.cpp#L6140) `SET_CAR_ALWAYS_CREATE_SKIDS`
- [ ] [`07F5`](src/game/scm_vm.cpp#L6141) `CONTROL_CAR_HYDRAULICS`
- [ ] [`07F9`](src/game/scm_vm.cpp#L9503) `PLAYER_ENTERED_QUARRY_CRANE`
- [ ] [`07FA`](src/game/scm_vm.cpp#L9503) `PLAYER_ENTERED_LAS_VEGAS_CRANE`
- [ ] [`07FF`](src/game/scm_vm.cpp#L6142) `SET_CAR_HYDRAULICS`
- [ ] [`0803`](src/game/scm_vm.cpp#L6143) `DOES_CAR_HAVE_HYDRAULICS`
- [ ] [`081D`](src/game/scm_vm.cpp#L6144) `SET_CAR_ENGINE_BROKEN`
- [ ] [`0841`](src/game/scm_vm.cpp#L5957) `SELECT_WEAPONS_FOR_VEHICLE`
- [ ] [`084E`](src/game/scm_vm.cpp#L5970) `SET_VEHICLE_CAN_BE_TARGETTED`
- [ ] [`0852`](src/game/scm_vm.cpp#L9097) `SET_CAR_CAN_BE_VISIBLY_DAMAGED`
- [ ] [`085E`](src/game/scm_vm.cpp#L8262) `START_PLAYBACK_RECORDED_CAR_LOOPED`
- [ ] [`0878`](src/game/scm_vm.cpp#L6053) `SET_VEHICLE_DIRT_LEVEL`
- [ ] [`088B`](src/game/scm_vm.cpp#L6145) `SET_VEHICLE_AIR_RESISTANCE_MULTIPLIER`
- [ ] [`08A4`](src/game/scm_vm.cpp#L6355) `CONTROL_MOVABLE_VEHICLE_PART`
- [ ] [`08A5`](src/game/scm_vm.cpp#L9513) `WINCH_CAN_PICK_VEHICLE_UP`
- [ ] [`08CB`](src/game/scm_vm.cpp#L11641) `EXPLODE_CAR_IN_CUTSCENE_SHAKE_AND_BITS`
- [ ] [`08F2`](src/game/scm_vm.cpp#L5971) `VEHICLE_CAN_BE_TARGETTED_BY_HS_MISSILE`
- [ ] [`08F3`](src/game/scm_vm.cpp#L5972) `SET_FREEBIES_IN_VEHICLE`
- [ ] [`0939`](src/game/scm_vm.cpp#L9637) `ATTACH_CAR_TO_OBJECT`
- [ ] [`0957`](src/game/scm_vm.cpp#L6642) `VEHICLE_DOES_PROVIDE_COVER`
- [ ] [`095E`](src/game/scm_vm.cpp#L7437) `CONTROL_CAR_DOOR`
- [ ] [`096B`](src/game/scm_vm.cpp#L6198) `STORE_CAR_MOD_STATE`
- [ ] [`096C`](src/game/scm_vm.cpp#L6199) `RESTORE_CAR_MOD_STATE`
- [ ] [`0975`](src/game/scm_vm.cpp#L6071) `IS_EMERGENCY_SERVICES_VEHICLE`
- [ ] [`0988`](src/game/scm_vm.cpp#L6372) `GET_CURRENT_VEHICLE_PAINTJOB`
- [ ] [`098D`](src/game/scm_vm.cpp#L6373) `GET_CAR_MOVING_COMPONENT_OFFSET`
- [ ] [`099A`](src/game/scm_vm.cpp#L8302) `SET_CAR_COLLISION`
- [ ] [`099B`](src/game/scm_vm.cpp#L8245) `CHANGE_PLAYBACK_TO_USE_AI`
- [ ] [`09AB`](src/game/scm_vm.cpp#L10155) `RANDOM_PASSENGER_SAY`
- [ ] [`09C4`](src/game/scm_vm.cpp#L6643) `SET_PETROL_TANK_WEAKPOINT`
- [ ] [`09E9`](src/game/scm_vm.cpp#L6146) `GIVE_NON_PLAYER_CAR_NITRO`
- [ ] [`09FE`](src/game/scm_vm.cpp#L6147) `RESET_VEHICLE_HYDRAULICS`
- [ ] [`0A11`](src/game/scm_vm.cpp#L6148) `SET_EXTRA_CAR_COLOURS`
- [ ] [`0A12`](src/game/scm_vm.cpp#L6149) `GET_EXTRA_CAR_COLOURS`
- [ ] [`0A17`](src/game/scm_vm.cpp#L8539) `SET_HAS_BEEN_OWNED_FOR_CAR_GENERATOR`
- [ ] [`0A21`](src/game/scm_vm.cpp#L5973) `IMPROVE_CAR_BY_CHEATING`

<a id="bereich-5"></a>
## Aircraft, trains, boats and trailers (39)

- [ ] [`02D3`](src/game/scm_vm.cpp#L6443) `BOAT_GOTO_COORDS`
- [ ] [`02DB`](src/game/scm_vm.cpp#L6449) `SET_BOAT_CRUISE_SPEED`
- [ ] [`0323`](src/game/scm_vm.cpp#L6450) `ANCHOR_BOAT`
- [ ] [`04A2`](src/game/scm_vm.cpp#L6391) `HELI_GOTO_COORDS`
- [ ] [`04D0`](src/game/scm_vm.cpp#L9569) `SET_HELI_ORIENTATION`
- [ ] [`04D1`](src/game/scm_vm.cpp#L9570) `CLEAR_HELI_ORIENTATION`
- [ ] [`04D2`](src/game/scm_vm.cpp#L6329) `PLANE_GOTO_COORDS`
- [ ] [`04DF`](src/game/scm_vm.cpp#L9571) `SET_HELI_STABILISER`
- [ ] [`0541`](src/game/scm_vm.cpp#L5406) `FIRE_HUNTER_GUN`
- [ ] [`0564`](src/game/scm_vm.cpp#L9563) `MAKE_HELI_COME_CRASHING_DOWN`
- [ ] [`06D8`](src/game/scm_vm.cpp#L6459) `CREATE_MISSION_TRAIN`
- [ ] [`06DC`](src/game/scm_vm.cpp#L6471) `SET_TRAIN_SPEED`
- [ ] [`06DD`](src/game/scm_vm.cpp#L6472) `SET_TRAIN_CRUISE_SPEED`
- [ ] [`06DE`](src/game/scm_vm.cpp#L6416) `GET_TRAIN_CABOOSE`
- [ ] [`070E`](src/game/scm_vm.cpp#L6383) `PLANE_ATTACK_PLAYER`
- [ ] [`070F`](src/game/scm_vm.cpp#L6330) `PLANE_FLY_IN_DIRECTION`
- [ ] [`0710`](src/game/scm_vm.cpp#L6331) `PLANE_FOLLOW_ENTITY`
- [ ] [`0724`](src/game/scm_vm.cpp#L6384) `HELI_ATTACK_PLAYER`
- [ ] [`0726`](src/game/scm_vm.cpp#L6393) `HELI_FOLLOW_ENTITY`
- [ ] [`0727`](src/game/scm_vm.cpp#L6392) `POLICE_HELI_CHASE_ENTITY`
- [ ] [`0742`](src/game/scm_vm.cpp#L6354) `SET_PLANE_THROTTLE`
- [ ] [`0743`](src/game/scm_vm.cpp#L9579) `HELI_LAND_AT_COORDS`
- [ ] [`0745`](src/game/scm_vm.cpp#L6370) `PLANE_STARTS_IN_AIR`
- [ ] [`0780`](src/game/scm_vm.cpp#L9580) `HELI_KEEP_ENTITY_IN_VIEW`
- [ ] [`0788`](src/game/scm_vm.cpp#L9518) `ATTACH_WINCH_TO_HELI`
- [ ] [`078A`](src/game/scm_vm.cpp#L6319) `GET_TRAIN_CARRIAGE`
- [ ] [`078B`](src/game/scm_vm.cpp#L9518) `GRAB_ENTITY_ON_WINCH`
- [ ] [`07BB`](src/game/scm_vm.cpp#L9568) `ACTIVATE_HELI_SPEED_CHEAT`
- [ ] [`07C7`](src/game/scm_vm.cpp#L6465) `SET_MISSION_TRAIN_COORDINATES`
- [ ] [`0853`](src/game/scm_vm.cpp#L9572) `SET_HELI_REACHED_TARGET_DISTANCE`
- [ ] [`0893`](src/game/scm_vm.cpp#L9656) `ATTACH_TRAILER_TO_CAB`
- [ ] [`08A2`](src/game/scm_vm.cpp#L6385) `PLANE_ATTACK_PLAYER_USING_DOG_FIGHT`
- [ ] [`08E6`](src/game/scm_vm.cpp#L6320) `SET_PLANE_UNDERCARRIAGE_UP`
- [ ] [`091F`](src/game/scm_vm.cpp#L6371) `GET_PLANE_UNDERCARRIAGE_POSITION`
- [ ] [`0981`](src/game/scm_vm.cpp#L6417) `HAS_TRAIN_DERAILED`
- [ ] [`09CF`](src/game/scm_vm.cpp#L6451) `SET_TRAIN_FORCED_TO_SLOW_DOWN`
- [ ] [`0A06`](src/game/scm_vm.cpp#L6419) `IS_NEXT_STATION_ALLOWED`
- [ ] [`0A07`](src/game/scm_vm.cpp#L6420) `SKIP_TO_NEXT_ALLOWED_STATION`
- [ ] [`0A1C`](src/game/scm_vm.cpp#L5974) `DISABLE_HELI_AUDIO`

<a id="bereich-6"></a>
## World and paths (73)

- [ ] [`01E7`](src/game/scm_vm.cpp#L6083) `SWITCH_ROADS_ON`
- [ ] [`01E8`](src/game/scm_vm.cpp#L6083) `SWITCH_ROADS_OFF`
- [ ] [`01EB`](src/game/scm_vm.cpp#L6615) `SET_CAR_DENSITY_MULTIPLIER`
- [ ] [`022A`](src/game/scm_vm.cpp#L6084) `SWITCH_PED_ROADS_ON`
- [ ] [`022B`](src/game/scm_vm.cpp#L6084) `SWITCH_PED_ROADS_OFF`
- [ ] [`02C0`](src/game/scm_vm.cpp#L6480) `GET_CLOSEST_CHAR_NODE`
- [ ] [`02C1`](src/game/scm_vm.cpp#L7876) `GET_CLOSEST_CAR_NODE`
- [ ] [`02DD`](src/game/scm_vm.cpp#L7197) `GET_RANDOM_CHAR_IN_ZONE`
- [ ] [`0327`](src/game/scm_vm.cpp#L8007) `GET_RANDOM_CAR_OF_TYPE_IN_AREA`
- [ ] [`0339`](src/game/scm_vm.cpp#L7013) `IS_AREA_OCCUPIED`
- [ ] [`0356`](src/game/scm_vm.cpp#L5457) `IS_EXPLOSION_IN_AREA`
- [ ] [`0363`](src/game/scm_vm.cpp#L7054) `SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE`
- [ ] [`038A`](src/game/scm_vm.cpp#L6305) `IS_POINT_OBSCURED_BY_A_MISSION_ENTITY`
- [ ] [`03B6`](src/game/scm_vm.cpp#L7052) `SWAP_NEAREST_BUILDING_MODEL`
- [ ] [`03BA`](src/game/scm_vm.cpp#L7327) `CLEAR_AREA_OF_CARS`
- [ ] [`03D3`](src/game/scm_vm.cpp#L7877) `GET_CLOSEST_CAR_NODE_WITH_HEADING`
- [ ] [`03DE`](src/game/scm_vm.cpp#L6616) `SET_PED_DENSITY_MULTIPLIER`
- [ ] [`042B`](src/game/scm_vm.cpp#L5926) `CLEAR_AREA_OF_CHARS`
- [ ] [`048C`](src/game/scm_vm.cpp#L10678) `IS_ANY_PICKUP_AT_COORDS`
- [ ] [`04A5`](src/game/scm_vm.cpp#L10686) `GET_DEAD_CHAR_PICKUP_COORDS`
- [ ] [`04B9`](src/game/scm_vm.cpp#L7863) `GET_CLOSEST_STRAIGHT_ROAD`
- [ ] [`04C0`](src/game/scm_vm.cpp#L6125) `CREATE_SCRIPT_ROADBLOCK`
- [ ] [`04D3`](src/game/scm_vm.cpp#L7878) `GET_NTH_CLOSEST_CAR_NODE`
- [ ] [`04F8`](src/game/scm_vm.cpp#L11185) `ADD_SET_PIECE`
- [ ] [`04F9`](src/game/scm_vm.cpp#L6508) `SET_EXTRA_COLOURS`
- [ ] [`04FA`](src/game/scm_vm.cpp#L6509) `CLEAR_EXTRA_COLOURS`
- [ ] [`053E`](src/game/scm_vm.cpp#L8008) `GET_RANDOM_CAR_OF_TYPE_IN_AREA_NO_SAVE`
- [ ] [`05D6`](src/game/scm_vm.cpp#L7892) `FLUSH_ROUTE`
- [ ] [`0606`](src/game/scm_vm.cpp#L6272) `LOAD_PATH_NODES_IN_AREA`
- [ ] [`06BC`](src/game/scm_vm.cpp#L5419) `FIRE_SINGLE_BULLET`
- [ ] [`06BD`](src/game/scm_vm.cpp#L8487) `IS_LINE_OF_SIGHT_CLEAR`
- [ ] [`06F8`](src/game/scm_vm.cpp#L7879) `GET_NTH_CLOSEST_CAR_NODE_WITH_HEADING`
- [ ] [`0702`](src/game/scm_vm.cpp#L6273) `GET_PERCENTAGE_TAGGED_IN_AREA`
- [ ] [`0703`](src/game/scm_vm.cpp#L6274) `SET_TAG_STATUS_IN_AREA`
- [ ] [`0716`](src/game/scm_vm.cpp#L9884) `IS_CLOSEST_OBJECT_OF_TYPE_SMASHED_OR_DAMAGED`
- [ ] [`072D`](src/game/scm_vm.cpp#L8171) `IS_FLAME_IN_ANGLED_AREA_2D`
- [ ] [`072E`](src/game/scm_vm.cpp#L8171) `IS_FLAME_IN_ANGLED_AREA_3D`
- [ ] [`073E`](src/game/scm_vm.cpp#L8009) `GET_RANDOM_CAR_IN_SPHERE_NO_SAVE`
- [ ] [`073F`](src/game/scm_vm.cpp#L7198) `GET_RANDOM_CHAR_IN_SPHERE`
- [ ] [`0754`](src/game/scm_vm.cpp#L7893) `FLUSH_PATROL_ROUTE`
- [ ] [`0755`](src/game/scm_vm.cpp#L7900) `EXTEND_PATROL_ROUTE`
- [ ] [`07A6`](src/game/scm_vm.cpp#L6249) `GET_NEAREST_TAG_POSITION`
- [ ] [`07DF`](src/game/scm_vm.cpp#L7003) `REMOVE_OIL_PUDDLES_IN_AREA`
- [ ] [`07F0`](src/game/scm_vm.cpp#L9877) `HAS_OBJECT_OF_TYPE_BEEN_SMASHED`
- [ ] [`0810`](src/game/scm_vm.cpp#L8051) `GET_PARKING_NODE_IN_AREA`
- [ ] [`0814`](src/game/scm_vm.cpp#L11186) `ADD_STUNT_JUMP`
- [ ] [`0830`](src/game/scm_vm.cpp#L5990) `SET_POOL_TABLE_COORDS`
- [ ] [`0855`](src/game/scm_vm.cpp#L9078) `GET_SOUND_LEVEL_AT_COORDS`
- [ ] [`085A`](src/game/scm_vm.cpp#L6033) `CREATE_EMERGENCY_SERVICES_CAR`
- [ ] [`0866`](src/game/scm_vm.cpp#L9390) `GET_CLOSEST_STEALABLE_OBJECT`
- [ ] [`0876`](src/game/scm_vm.cpp#L5469) `CREATE_BIRDS`
- [ ] [`088D`](src/game/scm_vm.cpp#L7053) `SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE`
- [ ] [`089E`](src/game/scm_vm.cpp#L7151) `GET_RANDOM_CHAR_IN_SPHERE_ONLY_DRUGS_BUYERS`
- [ ] [`08B3`](src/game/scm_vm.cpp#L11265) `SET_ZONE_FOR_GANG_WARS_TRAINING`
- [ ] [`08CA`](src/game/scm_vm.cpp#L6958) `INIT_ZONE_POPULATION_SETTINGS`
- [ ] [`08E5`](src/game/scm_vm.cpp#L7189) `GET_RANDOM_CHAR_IN_SPHERE_NO_BRAIN`
- [ ] [`08FD`](src/game/scm_vm.cpp#L6526) `SET_HEATHAZE_EFFECT`
- [ ] [`090C`](src/game/scm_vm.cpp#L11266) `SET_SPECIFIC_ZONE_TO_TRIGGER_GANG_WAR`
- [ ] [`091C`](src/game/scm_vm.cpp#L11056) `GET_USER_OF_CLOSEST_MAP_ATTRACTOR`
- [ ] [`091D`](src/game/scm_vm.cpp#L6085) `SWITCH_ROADS_BACK_TO_ORIGINAL`
- [ ] [`091E`](src/game/scm_vm.cpp#L6085) `SWITCH_PED_ROADS_BACK_TO_ORIGINAL`
- [ ] [`092E`](src/game/scm_vm.cpp#L7619) `GET_WATER_HEIGHT_AT_COORDS`
- [ ] [`0971`](src/game/scm_vm.cpp#L6515) `SYNC_WATER`
- [ ] [`0980`](src/game/scm_vm.cpp#L5605) `EXTINGUISH_FIRE_AT_POINT`
- [ ] [`0985`](src/game/scm_vm.cpp#L7036) `SET_CHAR_USES_COLLISION_CLOSEST_OBJECT_OF_TYPE`
- [ ] [`0986`](src/game/scm_vm.cpp#L5595) `CLEAR_ALL_SCRIPT_FIRE_FLAGS`
- [ ] [`0994`](src/game/scm_vm.cpp#L6481) `MARK_ROAD_NODE_AS_DONT_WANDER`
- [ ] [`09C0`](src/game/scm_vm.cpp#L8010) `GET_RANDOM_CAR_OF_TYPE_IN_ANGLED_AREA_NO_SAVE`
- [ ] [`09C3`](src/game/scm_vm.cpp#L6794) `IS_COP_VEHICLE_IN_AREA_3D_NO_SAVE`
- [ ] [`09DA`](src/game/scm_vm.cpp#L10679) `IS_MONEY_PICKUP_AT_COORDS`
- [ ] [`0A24`](src/game/scm_vm.cpp#L6011) `SET_DISABLE_MILITARY_ZONES`
- [ ] [`0A3E`](src/game/scm_vm.cpp#L7152) `GET_RANDOM_CHAR_IN_AREA_OFFSET_NO_SAVE`
- [ ] [`0A45`](src/game/scm_vm.cpp#L6438) `SET_RAILTRACK_RESISTANCE_MULT`

<a id="bereich-7"></a>
## Objects and pickups (58)

- [ ] [`01C4`](src/game/scm_vm.cpp#L9763) `MARK_OBJECT_AS_NO_LONGER_NEEDED`
- [ ] [`02CC`](src/game/scm_vm.cpp#L8518) `IS_OBJECT_ON_SCREEN`
- [ ] [`02E1`](src/game/scm_vm.cpp#L10638) `CREATE_MONEY_PICKUP`
- [ ] [`034D`](src/game/scm_vm.cpp#L9462) `ROTATE_OBJECT`
- [ ] [`034E`](src/game/scm_vm.cpp#L9463) `SLIDE_OBJECT`
- [ ] [`035D`](src/game/scm_vm.cpp#L7633) `MAKE_OBJECT_TARGETTABLE`
- [ ] [`0366`](src/game/scm_vm.cpp#L9869) `HAS_OBJECT_BEEN_DAMAGED`
- [ ] [`0381`](src/game/scm_vm.cpp#L9786) `SET_OBJECT_VELOCITY`
- [ ] [`0382`](src/game/scm_vm.cpp#L9828) `SET_OBJECT_COLLISION`
- [ ] [`038C`](src/game/scm_vm.cpp#L9788) `ADD_TO_OBJECT_VELOCITY`
- [ ] [`0392`](src/game/scm_vm.cpp#L9830) `SET_OBJECT_DYNAMIC`
- [ ] [`0418`](src/game/scm_vm.cpp#L9823) `SET_OBJECT_DRAW_LAST`
- [ ] [`0453`](src/game/scm_vm.cpp#L9785) `SET_OBJECT_ROTATION`
- [ ] [`04A6`](src/game/scm_vm.cpp#L10639) `CREATE_PROTECTION_PICKUP`
- [ ] [`04D9`](src/game/scm_vm.cpp#L9831) `SET_OBJECT_RECORDS_COLLISIONS`
- [ ] [`04DA`](src/game/scm_vm.cpp#L9870) `HAS_OBJECT_COLLIDED_WITH_ANYTHING`
- [ ] [`04E7`](src/game/scm_vm.cpp#L9429) `IS_OBJECT_IN_WATER`
- [ ] [`050E`](src/game/scm_vm.cpp#L9272) `SORT_OUT_OBJECT_COLLISION_WITH_CAR`
- [ ] [`0517`](src/game/scm_vm.cpp#L10633) `CREATE_LOCKED_PROPERTY_PICKUP`
- [ ] [`0518`](src/game/scm_vm.cpp#L10634) `CREATE_FORSALE_PROPERTY_PICKUP`
- [ ] [`05A1`](src/game/scm_vm.cpp#L9451) `ADD_TO_OBJECT_ROTATION_VELOCITY`
- [ ] [`05A2`](src/game/scm_vm.cpp#L9451) `SET_OBJECT_ROTATION_VELOCITY`
- [ ] [`05A3`](src/game/scm_vm.cpp#L9430) `IS_OBJECT_STATIC`
- [ ] [`05A7`](src/game/scm_vm.cpp#L9787) `ADD_VELOCITY_RELATIVE_TO_OBJECT_VELOCITY`
- [ ] [`0654`](src/game/scm_vm.cpp#L9824) `SET_OBJECT_RENDER_SCORCHED`
- [ ] [`0681`](src/game/scm_vm.cpp#L9728) `ATTACH_OBJECT_TO_CAR`
- [ ] [`0682`](src/game/scm_vm.cpp#L9742) `DETACH_OBJECT`
- [ ] [`069A`](src/game/scm_vm.cpp#L9729) `ATTACH_OBJECT_TO_OBJECT`
- [ ] [`069B`](src/game/scm_vm.cpp#L9730) `ATTACH_OBJECT_TO_CHAR`
- [ ] [`0723`](src/game/scm_vm.cpp#L9280) `BREAK_OBJECT`
- [ ] [`075A`](src/game/scm_vm.cpp#L9331) `PLAY_OBJECT_ANIM`
- [ ] [`0796`](src/game/scm_vm.cpp#L9519) `GET_ROPE_HEIGHT_FOR_OBJECT`
- [ ] [`0797`](src/game/scm_vm.cpp#L9519) `SET_ROPE_HEIGHT_FOR_OBJECT`
- [ ] [`0798`](src/game/scm_vm.cpp#L9519) `GRAB_ENTITY_ON_ROPE_FOR_OBJECT`
- [ ] [`07F7`](src/game/scm_vm.cpp#L9832) `SET_OBJECT_COLLISION_DAMAGE_EFFECT`
- [ ] [`080A`](src/game/scm_vm.cpp#L10589) `GET_LEVEL_DESIGN_COORDS_FOR_OBJECT`
- [ ] [`0815`](src/game/scm_vm.cpp#L10612) `SET_OBJECT_COORDINATES_AND_VELOCITY`
- [ ] [`0827`](src/game/scm_vm.cpp#L7079) `CONNECT_LODS`
- [ ] [`0833`](src/game/scm_vm.cpp#L8520) `HAS_OBJECT_BEEN_PHOTOGRAPHED`
- [ ] [`0836`](src/game/scm_vm.cpp#L9332) `SET_OBJECT_ANIM_SPEED`
- [ ] [`0875`](src/game/scm_vm.cpp#L9822) `SET_OBJECT_ONLY_DAMAGED_BY_PLAYER`
- [ ] [`08D2`](src/game/scm_vm.cpp#L9308) `SET_OBJECT_SCALE`
- [ ] [`08FF`](src/game/scm_vm.cpp#L9813) `HAS_OBJECT_BEEN_DAMAGED_BY_WEAPON`
- [ ] [`0905`](src/game/scm_vm.cpp#L9827) `LOCK_DOOR`
- [ ] [`0906`](src/game/scm_vm.cpp#L9309) `SET_OBJECT_MASS`
- [ ] [`0907`](src/game/scm_vm.cpp#L9324) `GET_OBJECT_MASS`
- [ ] [`0908`](src/game/scm_vm.cpp#L9310) `SET_OBJECT_TURN_MASS`
- [ ] [`0909`](src/game/scm_vm.cpp#L9325) `GET_OBJECT_TURN_MASS`
- [ ] [`0916`](src/game/scm_vm.cpp#L9513) `WINCH_CAN_PICK_OBJECT_UP`
- [ ] [`0958`](src/game/scm_vm.cpp#L10635) `CREATE_SNAPSHOT_PICKUP`
- [ ] [`0959`](src/game/scm_vm.cpp#L10636) `CREATE_HORSESHOE_PICKUP`
- [ ] [`095A`](src/game/scm_vm.cpp#L10637) `CREATE_OYSTER_PICKUP`
- [ ] [`0977`](src/game/scm_vm.cpp#L11095) `IS_OBJECT_WITHIN_BRAIN_ACTIVATION_RANGE`
- [ ] [`0984`](src/game/scm_vm.cpp#L9431) `GET_OBJECT_MODEL`
- [ ] [`09A2`](src/game/scm_vm.cpp#L9396) `REMOVE_OBJECT_ELEGANTLY`
- [ ] [`09CA`](src/game/scm_vm.cpp#L9833) `SET_OBJECT_PROOFS`
- [ ] [`09FC`](src/game/scm_vm.cpp#L10579) `IS_OBJECT_INTERSECTING_WORLD`
- [ ] [`0A0A`](src/game/scm_vm.cpp#L11076) `ENABLE_DISABLED_ATTRACTORS_ON_OBJECT`

<a id="bereich-8"></a>
## Camera and cutscenes (39)

- [ ] [`0003`](src/game/scm_vm.cpp#L4541) `SHAKE_CAM`
- [ ] [`00C2`](src/game/scm_vm.cpp#L8486) `IS_POINT_ON_SCREEN`
- [ ] [`00C3`](src/game/scm_vm.cpp#L4589) `DEBUG_ON`
- [ ] [`00C4`](src/game/scm_vm.cpp#L4590) `DEBUG_OFF`
- [ ] [`0158`](src/game/scm_vm.cpp#L11460) `POINT_CAMERA_AT_CAR`
- [ ] [`0159`](src/game/scm_vm.cpp#L11461) `POINT_CAMERA_AT_CHAR`
- [ ] [`015A`](src/game/scm_vm.cpp#L11621) `RESTORE_CAMERA`
- [ ] [`0244`](src/game/scm_vm.cpp#L11721) `SET_CUTSCENE_OFFSET`
- [ ] [`032A`](src/game/scm_vm.cpp#L6523) `SET_CAMERA_ZOOM`
- [ ] [`041D`](src/game/scm_vm.cpp#L6596) `SET_NEAR_CLIP`
- [ ] [`0454`](src/game/scm_vm.cpp#L11593) `GET_DEBUG_CAMERA_COORDINATES`
- [ ] [`0460`](src/game/scm_vm.cpp#L11612) `SET_INTERPOLATION_PARAMETERS`
- [ ] [`0463`](src/game/scm_vm.cpp#L11594) `GET_DEBUG_CAMERA_POINT_AT`
- [ ] [`05A0`](src/game/scm_vm.cpp#L11588) `IS_DEBUG_CAMERA_ON`
- [ ] [`0679`](src/game/scm_vm.cpp#L11479) `ATTACH_CAMERA_TO_VEHICLE`
- [ ] [`067A`](src/game/scm_vm.cpp#L11480) `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_VEHICLE`
- [ ] [`067B`](src/game/scm_vm.cpp#L11481) `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_CHAR`
- [ ] [`067C`](src/game/scm_vm.cpp#L11482) `ATTACH_CAMERA_TO_CHAR`
- [ ] [`067D`](src/game/scm_vm.cpp#L11483) `ATTACH_CAMERA_TO_CHAR_LOOK_AT_VEHICLE`
- [ ] [`067E`](src/game/scm_vm.cpp#L11484) `ATTACH_CAMERA_TO_CHAR_LOOK_AT_CHAR`
- [ ] [`06E0`](src/game/scm_vm.cpp#L5207) `SET_TWO_PLAYER_CAMERA_MODE`
- [ ] [`0707`](src/game/scm_vm.cpp#L5691) `SKIP_CUTSCENE_START_INTERNAL`
- [ ] [`0822`](src/game/scm_vm.cpp#L11675) `SET_FIRST_PERSON_IN_CAR_CAMERA_MODE`
- [ ] [`0834`](src/game/scm_vm.cpp#L6579) `DO_CAMERA_BUMP`
- [ ] [`08D1`](src/game/scm_vm.cpp#L11653) `GET_CUTSCENE_OFFSET`
- [ ] [`08F0`](src/game/scm_vm.cpp#L11659) `APPEND_TO_NEXT_CUTSCENE`
- [ ] [`0920`](src/game/scm_vm.cpp#L11551) `CAMERA_SET_VECTOR_TRACK`
- [ ] [`0922`](src/game/scm_vm.cpp#L11563) `CAMERA_SET_LERP_FOV`
- [ ] [`0924`](src/game/scm_vm.cpp#L6597) `SET_DARKNESS_EFFECT`
- [ ] [`0936`](src/game/scm_vm.cpp#L11552) `CAMERA_SET_VECTOR_MOVE`
- [ ] [`093D`](src/game/scm_vm.cpp#L11679) `SET_CINEMA_CAMERA`
- [ ] [`0944`](src/game/scm_vm.cpp#L11462) `SET_CAMERA_IN_FRONT_OF_CHAR`
- [ ] [`099C`](src/game/scm_vm.cpp#L6579) `CAMERA_SET_SHAKE_SIMULATION_SIMPLE`
- [ ] [`09AD`](src/game/scm_vm.cpp#L6599) `SET_PLAYER_IN_CAR_CAMERA_MODE`
- [ ] [`09EC`](src/game/scm_vm.cpp#L6527) `ALLOW_FIXED_CAMERA_COLLISION`
- [ ] [`09EF`](src/game/scm_vm.cpp#L6555) `SET_VEHICLE_CAMERA_TWEAK`
- [ ] [`0A1E`](src/game/scm_vm.cpp#L8521) `TAKE_PHOTO`
- [ ] [`0A25`](src/game/scm_vm.cpp#L11503) `SET_CAMERA_POSITION_UNFIXED`
- [ ] [`0A2F`](src/game/scm_vm.cpp#L6598) `SET_PHOTO_CAMERA_EFFECT`

<a id="bereich-9"></a>
## Lighting and effects (38)

- [ ] [`016F`](src/game/scm_vm.cpp#L5544) `DRAW_SHADOW`
- [ ] [`020C`](src/game/scm_vm.cpp#L5435) `ADD_EXPLOSION`
- [ ] [`024F`](src/game/scm_vm.cpp#L5546) `DRAW_CORONA`
- [ ] [`02CF`](src/game/scm_vm.cpp#L5571) `START_SCRIPT_FIRE`
- [ ] [`0325`](src/game/scm_vm.cpp#L5362) `START_CAR_FIRE`
- [ ] [`0326`](src/game/scm_vm.cpp#L5363) `START_CHAR_FIRE`
- [ ] [`03A1`](src/game/scm_vm.cpp#L5397) `DRAW_SPHERE`
- [ ] [`04D5`](src/game/scm_vm.cpp#L5547) `DRAW_WEAPONSHOP_CORONA`
- [ ] [`0565`](src/game/scm_vm.cpp#L5436) `ADD_EXPLOSION_NO_SOUND`
- [ ] [`058A`](src/game/scm_vm.cpp#L5418) `ADD_BIG_GUN_FLASH`
- [ ] [`064B`](src/game/scm_vm.cpp#L5649) `CREATE_FX_SYSTEM`
- [ ] [`064C`](src/game/scm_vm.cpp#L5659) `PLAY_FX_SYSTEM`
- [ ] [`064E`](src/game/scm_vm.cpp#L5660) `STOP_FX_SYSTEM`
- [ ] [`064F`](src/game/scm_vm.cpp#L5661) `PLAY_AND_KILL_FX_SYSTEM`
- [ ] [`0650`](src/game/scm_vm.cpp#L5662) `KILL_FX_SYSTEM`
- [ ] [`0669`](src/game/scm_vm.cpp#L5611) `CREATE_FX_SYSTEM_ON_CHAR`
- [ ] [`066A`](src/game/scm_vm.cpp#L5611) `CREATE_FX_SYSTEM_ON_CHAR_WITH_DIRECTION`
- [ ] [`066B`](src/game/scm_vm.cpp#L5612) `CREATE_FX_SYSTEM_ON_CAR`
- [ ] [`066C`](src/game/scm_vm.cpp#L5612) `CREATE_FX_SYSTEM_ON_CAR_WITH_DIRECTION`
- [ ] [`066D`](src/game/scm_vm.cpp#L5613) `CREATE_FX_SYSTEM_ON_OBJECT`
- [ ] [`066E`](src/game/scm_vm.cpp#L5613) `CREATE_FX_SYSTEM_ON_OBJECT_WITH_DIRECTION`
- [ ] [`06B1`](src/game/scm_vm.cpp#L9677) `CREATE_SEARCHLIGHT`
- [ ] [`06B4`](src/game/scm_vm.cpp#L9692) `MOVE_SEARCHLIGHT_BETWEEN_COORDS`
- [ ] [`06B5`](src/game/scm_vm.cpp#L9693) `POINT_SEARCHLIGHT_AT_COORD`
- [ ] [`06B6`](src/game/scm_vm.cpp#L9694) `POINT_SEARCHLIGHT_AT_CHAR`
- [ ] [`06B7`](src/game/scm_vm.cpp#L9696) `IS_CHAR_IN_SEARCHLIGHT`
- [ ] [`06BF`](src/game/scm_vm.cpp#L9695) `POINT_SEARCHLIGHT_AT_VEHICLE`
- [ ] [`06C0`](src/game/scm_vm.cpp#L9588) `IS_VEHICLE_IN_SEARCHLIGHT`
- [ ] [`06C1`](src/game/scm_vm.cpp#L9678) `CREATE_SEARCHLIGHT_ON_VEHICLE`
- [ ] [`06CA`](src/game/scm_vm.cpp#L9612) `ATTACH_SEARCHLIGHT_TO_SEARCHLIGHT_OBJECT`
- [ ] [`0883`](src/game/scm_vm.cpp#L5635) `ATTACH_FX_SYSTEM_TO_CHAR_BONE`
- [ ] [`08EB`](src/game/scm_vm.cpp#L5470) `ADD_SPARKS`
- [ ] [`0941`](src/game/scm_vm.cpp#L9613) `SET_SEARCHLIGHT_CLIP_IF_COLLIDING`
- [ ] [`0948`](src/game/scm_vm.cpp#L5437) `ADD_EXPLOSION_VARIABLE_SHAKE`
- [ ] [`095C`](src/game/scm_vm.cpp#L5525) `ADD_SMOKE_PARTICLE`
- [ ] [`09B8`](src/game/scm_vm.cpp#L5495) `ADD_BLOOD`
- [ ] [`09E5`](src/game/scm_vm.cpp#L5545) `DRAW_LIGHT_WITH_RANGE`
- [ ] [`0A02`](src/game/scm_vm.cpp#L9614) `SWITCH_ON_GROUND_SEARCHLIGHT`

<a id="bereich-10"></a>
## HUD, radar and text (57)

- [ ] [`0161`](src/game/scm_vm.cpp#L11783) `ADD_BLIP_FOR_CAR_OLD`
- [ ] [`0167`](src/game/scm_vm.cpp#L11784) `ADD_BLIP_FOR_COORD_OLD`
- [ ] [`0168`](src/game/scm_vm.cpp#L11860) `CHANGE_BLIP_SCALE`
- [ ] [`01E4`](src/game/scm_vm.cpp#L10539) `PRINT_WITH_NUMBER`
- [ ] [`0217`](src/game/scm_vm.cpp#L10529) `PRINT_BIG_Q`
- [ ] [`02A7`](src/game/scm_vm.cpp#L11807) `ADD_SPRITE_BLIP_FOR_CONTACT_POINT`
- [ ] [`02FD`](src/game/scm_vm.cpp#L10541) `PRINT_WITH_2_NUMBERS_NOW`
- [ ] [`02FF`](src/game/scm_vm.cpp#L10530) `PRINT_WITH_3_NUMBERS`
- [ ] [`0302`](src/game/scm_vm.cpp#L10531) `PRINT_WITH_4_NUMBERS`
- [ ] [`0303`](src/game/scm_vm.cpp#L10532) `PRINT_WITH_4_NUMBERS_NOW`
- [ ] [`0308`](src/game/scm_vm.cpp#L10533) `PRINT_WITH_6_NUMBERS`
- [ ] [`033F`](src/game/scm_vm.cpp#L10364) `SET_TEXT_SCALE`
- [ ] [`0341`](src/game/scm_vm.cpp#L10364) `SET_TEXT_JUSTIFY`
- [ ] [`0343`](src/game/scm_vm.cpp#L10364) `SET_TEXT_WRAPX`
- [ ] [`0344`](src/game/scm_vm.cpp#L10365) `SET_TEXT_CENTRE_SIZE`
- [ ] [`0345`](src/game/scm_vm.cpp#L10365) `SET_TEXT_BACKGROUND`
- [ ] [`0348`](src/game/scm_vm.cpp#L10365) `SET_TEXT_PROPORTIONAL`
- [ ] [`0349`](src/game/scm_vm.cpp#L10365) `SET_TEXT_FONT`
- [ ] [`036D`](src/game/scm_vm.cpp#L10542) `PRINT_WITH_2_NUMBERS_BIG`
- [ ] [`0384`](src/game/scm_vm.cpp#L10534) `PRINT_STRING_IN_STRING_NOW`
- [ ] [`038D`](src/game/scm_vm.cpp#L8776) `DRAW_SPRITE`
- [ ] [`038E`](src/game/scm_vm.cpp#L8777) `DRAW_RECT`
- [ ] [`03E0`](src/game/scm_vm.cpp#L10365) `SET_TEXT_DRAW_BEFORE_FADE`
- [ ] [`03E3`](src/game/scm_vm.cpp#L8745) `SET_SPRITES_DRAW_BEFORE_FADE`
- [ ] [`03E7`](src/game/scm_vm.cpp#L8749) `FLASH_HUD_OBJECT`
- [ ] [`03F0`](src/game/scm_vm.cpp#L10354) `USE_TEXT_COMMANDS`
- [ ] [`0434`](src/game/scm_vm.cpp#L6499) `START_CREDITS`
- [ ] [`045A`](src/game/scm_vm.cpp#L10392) `DISPLAY_TEXT_WITH_NUMBER`
- [ ] [`045B`](src/game/scm_vm.cpp#L10392) `DISPLAY_TEXT_WITH_2_NUMBERS`
- [ ] [`0513`](src/game/scm_vm.cpp#L10514) `PRINT_HELP_FOREVER_WITH_NUMBER`
- [ ] [`059C`](src/game/scm_vm.cpp#L10423) `SET_ONSCREEN_COUNTER_FLASH_WHEN_FIRST_DISPLAYED`
- [ ] [`060D`](src/game/scm_vm.cpp#L10366) `SET_TEXT_DROPSHADOW`
- [ ] [`06D5`](src/game/scm_vm.cpp#L10718) `CREATE_CHECKPOINT`
- [ ] [`074B`](src/game/scm_vm.cpp#L8775) `DRAW_SPRITE_WITH_ROTATION`
- [ ] [`075B`](src/game/scm_vm.cpp#L11762) `SET_RADAR_ZOOM`
- [ ] [`076F`](src/game/scm_vm.cpp#L10509) `IS_MESSAGE_BEING_DISPLAYED`
- [ ] [`07BF`](src/game/scm_vm.cpp#L11841) `SET_BLIP_ALWAYS_DISPLAY_ON_ZOOMED_RADAR`
- [ ] [`07E0`](src/game/scm_vm.cpp#L9093) `SET_BLIP_AS_FRIENDLY`
- [ ] [`07FC`](src/game/scm_vm.cpp#L10392) `DISPLAY_TEXT_WITH_FLOAT`
- [ ] [`081C`](src/game/scm_vm.cpp#L10366) `SET_TEXT_EDGE`
- [ ] [`0888`](src/game/scm_vm.cpp#L7285) `ADD_BLIP_FOR_DEAD_CHAR`
- [ ] [`0890`](src/game/scm_vm.cpp#L10424) `SET_TIMER_BEEP_COUNTDOWN_TIME`
- [ ] [`08FB`](src/game/scm_vm.cpp#L11861) `SET_COORD_BLIP_APPEARANCE`
- [ ] [`0904`](src/game/scm_vm.cpp#L11754) `GET_HUD_COLOUR`
- [ ] [`0912`](src/game/scm_vm.cpp#L10313) `SET_MESSAGE_FORMATTING`
- [ ] [`0937`](src/game/scm_vm.cpp#L10342) `DRAW_WINDOW`
- [ ] [`0989`](src/game/scm_vm.cpp#L10314) `SET_HELP_MESSAGE_BOX_SIZE`
- [ ] [`0996`](src/game/scm_vm.cpp#L10731) `SET_CHECKPOINT_HEADING`
- [ ] [`09A3`](src/game/scm_vm.cpp#L8751) `DRAW_CROSSHAIR`
- [ ] [`09C1`](src/game/scm_vm.cpp#L10524) `ADD_NEXT_MESSAGE_TO_PREVIOUS_BRIEFS`
- [ ] [`09EE`](src/game/scm_vm.cpp#L10456) `FORCE_BIG_MESSAGE_AND_COUNTER`
- [ ] [`09FD`](src/game/scm_vm.cpp#L10335) `GET_STRING_WIDTH`
- [ ] [`0A08`](src/game/scm_vm.cpp#L10325) `GET_STRING_WIDTH_WITH_NUMBER`
- [ ] [`0A2C`](src/game/scm_vm.cpp#L8752) `DRAW_SUBTITLES_BEFORE_FADE`
- [ ] [`0A2D`](src/game/scm_vm.cpp#L10315) `DRAW_ODDJOB_TITLE_BEFORE_FADE`
- [ ] [`0A40`](src/game/scm_vm.cpp#L8762) `CREATE_USER_3D_MARKER`
- [ ] [`0A41`](src/game/scm_vm.cpp#L8770) `REMOVE_USER_3D_MARKER`

<a id="bereich-11"></a>
## Audio and conversations (16)

- [ ] [`018C`](src/game/scm_vm.cpp#L10210) `ADD_ONE_OFF_SOUND`
- [ ] [`041E`](src/game/scm_vm.cpp#L9083) `SET_RADIO_CHANNEL`
- [ ] [`051E`](src/game/scm_vm.cpp#L9061) `GET_RADIO_CHANNEL`
- [ ] [`07B1`](src/game/scm_vm.cpp#L11666) `GET_BEAT_PROXIMITY`
- [ ] [`089B`](src/game/scm_vm.cpp#L10134) `IS_PLAYER_IN_POSITION_FOR_CONVERSATION`
- [ ] [`0952`](src/game/scm_vm.cpp#L11683) `PRELOAD_BEAT_TRACK`
- [ ] [`0953`](src/game/scm_vm.cpp#L11687) `GET_BEAT_TRACK_STATUS`
- [ ] [`0954`](src/game/scm_vm.cpp#L11690) `PLAY_BEAT_TRACK`
- [ ] [`097B`](src/game/scm_vm.cpp#L10212) `REPORT_MISSION_AUDIO_EVENT_AT_OBJECT`
- [ ] [`09A4`](src/game/scm_vm.cpp#L10103) `SET_UP_CONVERSATION_NODE_WITH_SPEECH`
- [ ] [`09AA`](src/game/scm_vm.cpp#L10104) `SET_UP_CONVERSATION_END_NODE_WITH_SPEECH`
- [ ] [`09F1`](src/game/scm_vm.cpp#L10213) `REPORT_MISSION_AUDIO_EVENT_AT_CHAR`
- [ ] [`09F7`](src/game/scm_vm.cpp#L10214) `REPORT_MISSION_AUDIO_EVENT_AT_CAR`
- [ ] [`0A18`](src/game/scm_vm.cpp#L10105) `SET_UP_CONVERSATION_NODE_WITH_SCRIPTED_SPEECH`
- [ ] [`0A26`](src/game/scm_vm.cpp#L9064) `SET_RADIO_TO_PLAYERS_FAVOURITE_STATION`
- [ ] [`0A3C`](src/game/scm_vm.cpp#L10106) `SET_UP_CONVERSATION_END_NODE_WITH_SCRIPTED_SPEECH`

<a id="bereich-12"></a>
## Streaming and scripts (17)

- [ ] [`038F`](src/game/scm_vm.cpp#L8732) `LOAD_SPRITE`
- [ ] [`0390`](src/game/scm_vm.cpp#L8731) `LOAD_TEXTURE_DICTIONARY`
- [ ] [`06E6`](src/game/scm_vm.cpp#L6208) `GET_VEHICLE_MOD_TYPE`
- [ ] [`06E9`](src/game/scm_vm.cpp#L6211) `REQUEST_VEHICLE_MOD`
- [ ] [`06EA`](src/game/scm_vm.cpp#L6212) `HAS_VEHICLE_MOD_LOADED`
- [ ] [`06EB`](src/game/scm_vm.cpp#L6213) `MARK_VEHICLE_MOD_AS_NO_LONGER_NEEDED`
- [ ] [`0771`](src/game/scm_vm.cpp#L6318) `CUSTOM_PLATE_DESIGN_FOR_NEXT_CAR`
- [ ] [`0776`](src/game/scm_vm.cpp#L5683) `REQUEST_IPL`
- [ ] [`0777`](src/game/scm_vm.cpp#L5684) `REMOVE_IPL`
- [ ] [`0778`](src/game/scm_vm.cpp#L5685) `REMOVE_IPL_DISCREETLY`
- [ ] [`07C0`](src/game/scm_vm.cpp#L8237) `REQUEST_CAR_RECORDING`
- [ ] [`07D3`](src/game/scm_vm.cpp#L11170) `REGISTER_SCRIPT_BRAIN_FOR_CODE_USE`
- [ ] [`07E4`](src/game/scm_vm.cpp#L6293) `GET_MODEL_DIMENSIONS`
- [ ] [`0884`](src/game/scm_vm.cpp#L11171) `REGISTER_ATTRACTOR_SCRIPT_BRAIN_FOR_CODE_USE`
- [ ] [`08E8`](src/game/scm_vm.cpp#L7085) `ATTACH_ANIMS_TO_MODEL`
- [ ] [`0928`](src/game/scm_vm.cpp#L11178) `ALLOCATE_STREAMED_SCRIPT_TO_RANDOM_PED`
- [ ] [`0929`](src/game/scm_vm.cpp#L11179) `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT`

<a id="bereich-13"></a>
## Gameplay and statistics (75)

- [ ] [`015D`](src/game/scm_vm.cpp#L6522) `SET_TIME_SCALE`
- [ ] [`01F7`](src/game/scm_vm.cpp#L6782) `SET_POLICE_IGNORE_PLAYER`
- [ ] [`01F9`](src/game/scm_vm.cpp#L7530) `START_KILL_FRENZY`
- [ ] [`02ED`](src/game/scm_vm.cpp#L11304) `SET_COLLECTABLE1_TOTAL`
- [ ] [`030C`](src/game/scm_vm.cpp#L11734) `PLAYER_MADE_PROGRESS`
- [ ] [`030D`](src/game/scm_vm.cpp#L11735) `SET_PROGRESS_TOTAL`
- [ ] [`0318`](src/game/scm_vm.cpp#L11749) `REGISTER_MISSION_PASSED`
- [ ] [`03BF`](src/game/scm_vm.cpp#L6783) `SET_EVERYONE_IGNORE_PLAYER`
- [ ] [`03C7`](src/game/scm_vm.cpp#L6617) `SET_WANTED_MULTIPLIER`
- [ ] [`03F4`](src/game/scm_vm.cpp#L6627) `SET_ALL_CARS_CAN_BE_DAMAGED`
- [ ] [`0424`](src/game/scm_vm.cpp#L5100) `ARE_MEASUREMENTS_IN_METRES`
- [ ] [`042C`](src/game/scm_vm.cpp#L11303) `SET_TOTAL_NUMBER_OF_MISSIONS`
- [ ] [`0445`](src/game/scm_vm.cpp#L4593) `ARE_ANY_CAR_CHEATS_ACTIVATED`
- [ ] [`045C`](src/game/scm_vm.cpp#L4657) `FAIL_CURRENT_MISSION`
- [ ] [`0572`](src/game/scm_vm.cpp#L6134) `SET_ALL_TAXIS_HAVE_NITRO`
- [ ] [`058C`](src/game/scm_vm.cpp#L11736) `GET_PROGRESS_PERCENTAGE`
- [ ] [`0595`](src/game/scm_vm.cpp#L10778) `REGISTER_ODDJOB_MISSION_PASSED`
- [ ] [`06C8`](src/game/scm_vm.cpp#L6984) `SET_LA_RIOTS`
- [ ] [`06D0`](src/game/scm_vm.cpp#L6067) `SWITCH_EMERGENCY_SERVICES`
- [ ] [`06D7`](src/game/scm_vm.cpp#L6611) `SWITCH_RANDOM_TRAINS`
- [ ] [`06F1`](src/game/scm_vm.cpp#L5208) `LIMIT_TWO_PLAYER_DISTANCE`
- [ ] [`06F2`](src/game/scm_vm.cpp#L5227) `RELEASE_TWO_PLAYER_DISTANCE`
- [ ] [`06F3`](src/game/scm_vm.cpp#L5209) `SET_PLAYER_PLAYER_TARGETTING`
- [ ] [`06FA`](src/game/scm_vm.cpp#L5210) `SET_PLAYERS_CAN_BE_IN_SEPARATE_CARS`
- [ ] [`072C`](src/game/scm_vm.cpp#L6120) `SWITCH_COPS_ON_BIKES`
- [ ] [`0746`](src/game/scm_vm.cpp#L9025) `SET_RELATIONSHIP`
- [ ] [`0747`](src/game/scm_vm.cpp#L9026) `CLEAR_RELATIONSHIP`
- [ ] [`07A8`](src/game/scm_vm.cpp#L6005) `SET_AREA51_SAM_SITE`
- [ ] [`07E8`](src/game/scm_vm.cpp#L9027) `IS_RELATIONSHIP_SET`
- [ ] [`0828`](src/game/scm_vm.cpp#L5598) `SET_MAX_FIRE_GENERATIONS`
- [ ] [`084D`](src/game/scm_vm.cpp#L6016) `ACTIVATE_INTERIOR_PEDS`
- [ ] [`0867`](src/game/scm_vm.cpp#L6893) `IS_PROCEDURAL_INTERIOR_ACTIVE`
- [ ] [`0879`](src/game/scm_vm.cpp#L11286) `SET_GANG_WARS_ACTIVE`
- [ ] [`087A`](src/game/scm_vm.cpp#L11260) `IS_GANG_WAR_GOING_ON`
- [ ] [`08A3`](src/game/scm_vm.cpp#L11287) `CAN_TRIGGER_GANG_WAR_WHEN_ON_A_MISSION`
- [ ] [`08A8`](src/game/scm_vm.cpp#L8750) `SET_ALWAYS_DRAW_3D_MARKERS`
- [ ] [`08AC`](src/game/scm_vm.cpp#L11283) `SET_GANG_WARS_TRAINING_MISSION`
- [ ] [`08B1`](src/game/scm_vm.cpp#L6525) `SET_NIGHT_VISION`
- [ ] [`08B2`](src/game/scm_vm.cpp#L6525) `SET_INFRARED_VISION`
- [ ] [`08DD`](src/game/scm_vm.cpp#L4760) `SWITCH_DEATH_PENALTIES`
- [ ] [`08DE`](src/game/scm_vm.cpp#L4761) `SWITCH_ARREST_PENALTIES`
- [ ] [`08E1`](src/game/scm_vm.cpp#L6263) `FIND_NUMBER_TAGS_TAGGED`
- [ ] [`08E2`](src/game/scm_vm.cpp#L8642) `GET_TERRITORY_UNDER_CONTROL_PERCENTAGE`
- [ ] [`08EA`](src/game/scm_vm.cpp#L11284) `SET_CREATE_RANDOM_GANG_MEMBERS`
- [ ] [`08F4`](src/game/scm_vm.cpp#L8975) `SET_SCRIPT_LIMIT_TO_GANG_SIZE`
- [ ] [`08F8`](src/game/scm_vm.cpp#L10455) `SHOW_UPDATE_STATS`
- [ ] [`090D`](src/game/scm_vm.cpp#L11279) `CLEAR_SPECIFIC_ZONES_TO_TRIGGER_GANG_WAR`
- [ ] [`0923`](src/game/scm_vm.cpp#L6100) `SWITCH_AMBIENT_PLANES`
- [ ] [`0950`](src/game/scm_vm.cpp#L11416) `SET_UP_SKIP`
- [ ] [`0956`](src/game/scm_vm.cpp#L8930) `FIND_MAX_NUMBER_OF_GROUP_MEMBERS`
- [ ] [`096A`](src/game/scm_vm.cpp#L11288) `SWITCH_POLICE_HELIS`
- [ ] [`0970`](src/game/scm_vm.cpp#L4767) `FORCE_DEATH_RESTART`
- [ ] [`0974`](src/game/scm_vm.cpp#L4770) `RESET_STUFF_UPON_RESURRECTION`
- [ ] [`0983`](src/game/scm_vm.cpp#L11285) `SET_ONLY_CREATE_GANG_MEMBERS`
- [ ] [`098A`](src/game/scm_vm.cpp#L6971) `SET_GUNSHOT_SENSE_RANGE_FOR_RIOT2`
- [ ] [`0997`](src/game/scm_vm.cpp#L11302) `SET_MISSION_RESPECT_TOTAL`
- [ ] [`09A6`](src/game/scm_vm.cpp#L11764) `SHOW_BLIPS_ON_ALL_LEVELS`
- [ ] [`09AF`](src/game/scm_vm.cpp#L11417) `SET_UP_SKIP_AFTER_MISSION`
- [ ] [`09BF`](src/game/scm_vm.cpp#L6021) `SET_FORCE_RANDOM_CAR_MODEL`
- [ ] [`09D2`](src/game/scm_vm.cpp#L9106) `ENABLE_AMBIENT_CRIME`
- [ ] [`09D4`](src/game/scm_vm.cpp#L6748) `CLEAR_WANTED_LEVEL_IN_GARAGE`
- [ ] [`09DD`](src/game/scm_vm.cpp#L8933) `MAKE_ROOM_IN_PLAYER_GANG_FOR_MISSION_PEDS`
- [ ] [`09E0`](src/game/scm_vm.cpp#L11418) `SET_UP_SKIP_FOR_SPECIFIC_VEHICLE`
- [ ] [`09E4`](src/game/scm_vm.cpp#L6006) `SET_AIRCRAFT_CARRIER_SAM_SITE`
- [ ] [`09E6`](src/game/scm_vm.cpp#L11289) `ENABLE_BURGLARY_HOUSES`
- [ ] [`09F5`](src/game/scm_vm.cpp#L10174) `SHUT_ALL_CHARS_UP`
- [ ] [`09F8`](src/game/scm_vm.cpp#L5194) `DO_WEAPON_STUFF_AT_START_OF_2P_GAME`
- [ ] [`0A03`](src/game/scm_vm.cpp#L11261) `IS_GANG_WAR_FIGHTING_GOING_ON`
- [ ] [`0A13`](src/game/scm_vm.cpp#L6959) `MANAGE_ALL_POPULATION`
- [ ] [`0A35`](src/game/scm_vm.cpp#L11419) `SET_UP_SKIP_FOR_VEHICLE_FINISHED_BY_SCRIPT`
- [ ] [`0A3D`](src/game/scm_vm.cpp#L6976) `ACTIVATE_PIMP_CHEAT`
- [ ] [`0A43`](src/game/scm_vm.cpp#L6981) `GET_RID_OF_PLAYER_PROSTITUTE`
- [ ] [`0A46`](src/game/scm_vm.cpp#L11087) `SWITCH_OBJECT_BRAINS`
- [ ] [`0A48`](src/game/scm_vm.cpp#L8134) `ALLOW_PAUSE_IN_WIDESCREEN`
- [ ] [`0A4B`](src/game/scm_vm.cpp#L8131) `IS_PC_USING_JOYPAD`

<a id="bereich-14"></a>
## Shops and menus (17)

- [ ] [`075D`](src/game/scm_vm.cpp#L10842) `LOAD_PRICES`
- [ ] [`075E`](src/game/scm_vm.cpp#L10870) `LOAD_SHOP`
- [ ] [`0760`](src/game/scm_vm.cpp#L10892) `GET_ITEM_IN_SHOP`
- [ ] [`0783`](src/game/scm_vm.cpp#L10911) `GET_SHOPPING_EXTRA_INFO`
- [ ] [`0790`](src/game/scm_vm.cpp#L10910) `BUY_ITEM`
- [ ] [`08C8`](src/game/scm_vm.cpp#L10851) `ADD_PRICE_MODIFIER`
- [ ] [`08D4`](src/game/scm_vm.cpp#L10932) `CREATE_MENU`
- [ ] [`08D6`](src/game/scm_vm.cpp#L10997) `SET_MENU_COLUMN_ORIENTATION`
- [ ] [`08D8`](src/game/scm_vm.cpp#L10953) `GET_MENU_ITEM_ACCEPTED`
- [ ] [`08DB`](src/game/scm_vm.cpp#L10961) `SET_MENU_COLUMN`
- [ ] [`08EE`](src/game/scm_vm.cpp#L10980) `SET_MENU_ITEM_WITH_NUMBER`
- [ ] [`08EF`](src/game/scm_vm.cpp#L10980) `SET_MENU_ITEM_WITH_2_NUMBERS`
- [ ] [`0942`](src/game/scm_vm.cpp#L10899) `HAS_PLAYER_BOUGHT_ITEM`
- [ ] [`0964`](src/game/scm_vm.cpp#L10932) `CREATE_MENU_GRID`
- [ ] [`09DB`](src/game/scm_vm.cpp#L10997) `SET_MENU_COLUMN_WIDTH`
- [ ] [`0A22`](src/game/scm_vm.cpp#L10999) `CHANGE_CAR_COLOUR_FROM_MENU`
- [ ] [`0A23`](src/game/scm_vm.cpp#L10998) `HIGHLIGHT_MENU_ITEM`

<a id="bereich-15"></a>
## Math (1)

- [ ] [`05A5`](src/game/scm_vm.cpp#L5123) `DO_2D_RECTANGLES_COLLIDE`
