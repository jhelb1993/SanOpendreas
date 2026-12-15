# Partially implemented SCM opcodes

The SCM VM has **778 known partial implementations**, including placeholder handlers. This checklist covers every stock opcode that [scm_coverage.mjs](tools/scm_coverage.mjs) marks as `known-partial`. Opcode names come from Sanny Builder 1.70 ([sa.json](sa.json)).

Each opcode ID links to its handler in the VM. An unchecked box means the implementation still needs work or verification. Every functional stock opcode has a dedicated handler. The [coverage overview](GAMEPLAY-TODO.md) lists partial implementations separately from the other handlers.

## Completed zone queries

- [x] `0154` IS_CHAR_IN_ZONE
- [x] `0583` IS_PLAYER_IN_INFO_ZONE
- [x] `0843` GET_NAME_OF_ZONE
- [x] `08F1` GET_NAME_OF_INFO_ZONE

## Completed vehicle model queries

- [x] `081F` IS_THIS_MODEL_A_PLANE
- [x] `0820` IS_THIS_MODEL_A_HELI
- [x] [`09B2`](src/game/scm_vm.cpp#L8788) GET_RANDOM_CAR_MODEL_IN_MEMORY
- [x] `0A01` IS_THIS_MODEL_A_CAR

## Completed model streaming commands

- [x] [`0247`](src/game/scm_vm.cpp#L8822) REQUEST_MODEL
- [x] [`0248`](src/game/scm_vm.cpp#L8827) HAS_MODEL_LOADED
- [x] [`0249`](src/game/scm_vm.cpp#L8833) MARK_MODEL_AS_NO_LONGER_NEEDED
- [x] [`038B`](src/game/scm_vm.cpp#L8838) LOAD_ALL_MODELS_NOW
- [x] [`0488`](src/game/scm_vm.cpp#L8800) IS_MODEL_AVAILABLE
- [x] [`07DE`](src/game/scm_vm.cpp#L8799) IS_MODEL_IN_CDIMAGE

## Completed scene streaming commands

- [x] [`03AF`](src/game/scm_vm.cpp#L6083) SWITCH_STREAMING
- [x] [`03CB`](src/game/scm_vm.cpp#L8850) LOAD_SCENE
- [x] [`04E4`](src/game/scm_vm.cpp#L8844) REQUEST_COLLISION
- [x] [`0A0B`](src/game/scm_vm.cpp#L8851) LOAD_SCENE_IN_DIRECTION

## Completed collision loading commands

- [x] [`04F0`](src/game/scm_vm.cpp#L7442) IS_CHAR_WAITING_FOR_WORLD_COLLISION
- [x] [`04F1`](src/game/scm_vm.cpp#L7443) IS_CAR_WAITING_FOR_WORLD_COLLISION
- [x] [`0574`](src/game/scm_vm.cpp#L7449) FREEZE_CAR_POSITION_AND_DONT_LOAD_COLLISION
- [x] [`0575`](src/game/scm_vm.cpp#L7451) FREEZE_CHAR_POSITION_AND_DONT_LOAD_COLLISION
- [x] [`0587`](src/game/scm_vm.cpp#L7450) SET_LOAD_COLLISION_FOR_CAR_FLAG
- [x] [`0588`](src/game/scm_vm.cpp#L7452) SET_LOAD_COLLISION_FOR_CHAR_FLAG

## Completed coordinate commands

- [x] [`0972`](src/game/scm_vm.cpp#L5855) SET_CHAR_COORDINATES_NO_OFFSET
- [x] [`088C`](src/game/scm_vm.cpp#L8299) SET_CAR_COORDINATES_NO_OFFSET

## Completed area commands

- [x] [`0860`](src/game/scm_vm.cpp#L8667) `SET_CHAR_AREA_VISIBLE`
- [x] [`0840`](src/game/scm_vm.cpp#L5924) `SET_VEHICLE_AREA_VISIBLE`

## Completed entry and exit commands

- [x] [`08AD`](src/game/scm_vm.cpp#L8677) `SET_CHAR_HAS_USED_ENTRY_EXIT`
- [x] [`094C`](src/game/scm_vm.cpp#L8683) `GET_POSITION_OF_ENTRY_EXIT_CHAR_USED`
- [x] [`08DC`](src/game/scm_vm.cpp#L11826) `SET_BLIP_ENTRY_EXIT`
- [x] [`0864`](src/game/scm_vm.cpp#L8931) `ENABLE_ENTRY_EXIT_PLAYER_GROUP_WARPING`
- [x] [`098E`](src/game/scm_vm.cpp#L8701) `SET_NAMED_ENTRY_EXIT_FLAG`
- [x] [`09B4`](src/game/scm_vm.cpp#L8709) `SET_CLOSEST_ENTRY_EXIT_FLAG`

## Completed contact queries

- [x] [`0547`](src/game/scm_vm.cpp#L9189) `IS_CHAR_TOUCHING_VEHICLE`
- [x] [`0A1B`](src/game/scm_vm.cpp#L5762) `IS_CHAR_TOUCHING_CHAR`
- [x] [`095D`](src/game/scm_vm.cpp#L6027) `IS_CHAR_STUCK_UNDER_CAR`
- [x] [`09CB`](src/game/scm_vm.cpp#L7292) `IS_CAR_TOUCHING_CAR`
- [x] [`0897`](src/game/scm_vm.cpp#L9390) `IS_VEHICLE_TOUCHING_OBJECT`
- [x] [`0179`](src/game/scm_vm.cpp#L9390) `IS_CHAR_TOUCHING_OBJECT`
- [x] [`023B`](src/game/scm_vm.cpp#L9390) `IS_CHAR_TOUCHING_OBJECT_ON_FOOT`

## Completed movement commands

- [x] [`05D3`](src/game/scm_vm.cpp#L7794) `TASK_GO_STRAIGHT_TO_COORD`
- [x] [`05F5`](src/game/scm_vm.cpp#L7794) `TASK_FOLLOW_PATH_NODES_TO_COORD`
- [x] [`0639`](src/game/scm_vm.cpp#L7796) `TASK_TURN_CHAR_TO_FACE_CHAR`
- [x] [`06BA`](src/game/scm_vm.cpp#L7796) `TASK_TURN_CHAR_TO_FACE_COORD`
- [x] [`0A2E`](src/game/scm_vm.cpp#L7836) `TASK_FOLLOW_PATH_NODES_TO_COORD_WITH_RADIUS`

## Completed vehicle driving commands

- [x] [`00A7`](src/game/scm_vm.cpp#L7328) `CAR_GOTO_COORDINATES`
- [x] [`00A8`](src/game/scm_vm.cpp#L7375) `CAR_WANDER_RANDOMLY`
- [x] [`02C2`](src/game/scm_vm.cpp#L7328) `CAR_GOTO_COORDINATES_ACCURATE`
- [x] [`05D1`](src/game/scm_vm.cpp#L7793) `TASK_CAR_DRIVE_TO_COORD`
- [x] [`05D2`](src/game/scm_vm.cpp#L7784) `TASK_CAR_DRIVE_WANDER`
- [x] [`0704`](src/game/scm_vm.cpp#L7288) `CAR_GOTO_COORDINATES_RACING`
- [x] [`07E7`](src/game/scm_vm.cpp#L7900) `TASK_DRIVE_POINT_ROUTE_ADVANCED`

## Vehicle pursuit and formation handlers

00AF and 06E1 dispatch the named mission IDs 0–68. The DS uses local
roads and existing flight and boat controllers. Verify each mission
against its script before assuming PC parity. Parking uses final heading
alignment. Boat encounters and aerial combat use simplified behaviours.
A coordinate or recording mission needs an existing destination or track
unless a target vehicle supplies the destination.

- [x] [`00AF`](src/game/scm_vm.cpp#L6089) `SET_CAR_MISSION`
- [x] [`05F1`](src/game/scm_vm.cpp#L7366) `SET_CAR_ESCORT_CAR_LEFT`
- [x] [`05F2`](src/game/scm_vm.cpp#L7367) `SET_CAR_ESCORT_CAR_RIGHT`
- [x] [`05F3`](src/game/scm_vm.cpp#L7368) `SET_CAR_ESCORT_CAR_REAR`
- [x] [`05F4`](src/game/scm_vm.cpp#L7369) `SET_CAR_ESCORT_CAR_FRONT`
- [x] [`06E1`](src/game/scm_vm.cpp#L7783) `TASK_CAR_MISSION`
- [x] [`07F8`](src/game/scm_vm.cpp#L7289) `SET_CAR_FOLLOW_CAR`
- [x] [`0987`](src/game/scm_vm.cpp#L7290) `GET_CAR_BLOCKING_CAR`

## Driving policy and recovery handlers

- [x] [`00AD`](src/game/scm_vm.cpp#L5966) `SET_CAR_CRUISE_SPEED`
- [x] [`0428`](src/game/scm_vm.cpp#L5949) `SET_CAR_AVOID_LEVEL_TRANSITIONS`
- [x] [`0466`](src/game/scm_vm.cpp#L5951) `SET_CAR_STAY_IN_FAST_LANE`
- [x] [`0477`](src/game/scm_vm.cpp#L7287) `SET_CAR_TEMP_ACTION`
- [x] [`04BD`](src/game/scm_vm.cpp#L6090) `MARK_CAR_AS_CONVOY_CAR`
- [x] [`04E0`](src/game/scm_vm.cpp#L5925) `SET_CAR_STRAIGHT_LINE_DISTANCE`
- [x] [`06C7`](src/game/scm_vm.cpp#L7826) `TASK_CAR_TEMP_ACTION`
- [x] [`0714`](src/game/scm_vm.cpp#L5952) `SET_CAR_STAY_IN_SLOW_LANE`
- [x] [`072F`](src/game/scm_vm.cpp#L9195) `ADD_STUCK_CAR_CHECK_WITH_WARP`
- [x] [`073B`](src/game/scm_vm.cpp#L5953) `SET_CAR_CAN_GO_AGAINST_TRAFFIC`

## Frequently used mission commands

The regression suite covers all 15 commands. Profile rules currently
cover six event types. The task pool keeps vacant status 3 internal.
Animation requests share four slots and time out after two seconds.
Mission banks use the DS sound cache and missing audio allows progress.

- [x] [`0618`](src/game/scm_vm.cpp#L9942) `PERFORM_SEQUENCE_TASK`
- [x] [`040D`](src/game/scm_vm.cpp#L10265) `CLEAR_MISSION_AUDIO`
- [x] [`0605`](src/game/scm_vm.cpp#L10005) `TASK_PLAY_ANIM`
- [x] [`015F`](src/game/scm_vm.cpp#L11502) `SET_FIXED_CAMERA_POSITION`
- [x] [`0395`](src/game/scm_vm.cpp#L11215) `CLEAR_AREA`
- [x] [`0160`](src/game/scm_vm.cpp#L11522) `POINT_CAMERA_AT_POINT`
- [x] [`03D0`](src/game/scm_vm.cpp#L10262) `HAS_MISSION_AUDIO_LOADED`
- [x] [`02E2`](src/game/scm_vm.cpp#L7654) `SET_CHAR_ACCURACY`
- [x] [`03D1`](src/game/scm_vm.cpp#L10263) `PLAY_MISSION_AUDIO`
- [x] [`03D5`](src/game/scm_vm.cpp#L10449) `CLEAR_THIS_PRINT`
- [x] [`018B`](src/game/scm_vm.cpp#L11846) `CHANGE_BLIP_DISPLAY`
- [x] [`0812`](src/game/scm_vm.cpp#L10006) `TASK_PLAY_ANIM_NON_INTERRUPTABLE`
- [x] [`060B`](src/game/scm_vm.cpp#L11377) `SET_CHAR_DECISION_MAKER`
- [x] [`062E`](src/game/scm_vm.cpp#L10076) `GET_SCRIPT_TASK_STATUS`
- [x] [`03CF`](src/game/scm_vm.cpp#L10261) `LOAD_MISSION_AUDIO`

## Mission audio, actor behaviour and text

Mission sample completion includes replays. A stay request survives actor
streaming. Animation queries include visible locomotion and facial clips.
Player-only damage also filters unattributed damage before armour loss.
The bottom screen supports up to 16 script text lines per tick.

- [x] [`03D2`](src/game/scm_vm.cpp#L10264) `HAS_MISSION_AUDIO_FINISHED`
- [x] [`0638`](src/game/scm_vm.cpp#L7795) `TASK_STAY_IN_SAME_PLACE`
- [x] [`0611`](src/game/scm_vm.cpp#L10056) `IS_CHAR_PLAYING_ANIM`
- [x] [`02A9`](src/game/scm_vm.cpp#L6623) `SET_CHAR_ONLY_DAMAGED_BY_PLAYER`
- [x] [`033E`](src/game/scm_vm.cpp#L10376) `DISPLAY_TEXT`

## Point routes, mission sound events and speech

Point routes store eight positions without patrol labels. Mission events
use two shared effect slots and one ambience stream. Stereo pairs and
layered impacts use a single sample. The speech reservation blocks
ambient speech while allowing scripted dialogue.

- [x] [`05D7`](src/game/scm_vm.cpp#L7883) `EXTEND_ROUTE`
- [x] [`097A`](src/game/scm_vm.cpp#L10195) `REPORT_MISSION_AUDIO_EVENT_AT_POSITION`
- [x] [`0A09`](src/game/scm_vm.cpp#L10164) `SHUT_CHAR_UP_FOR_SCRIPTED_SPEECH`

## Free roam parking, shoppers and voice contexts

CARPARK1 supplies per-deck parking requests. Map attractor queries check
arrival and live object state. A nearby pedestrian can visit an idle shop
and gives way when the player approaches.

Three related handlers still need work. Static object brains (0929) run
only for validated map scripts. FOODBRAINS now registers its cashier with
061D, but the fifth argument is still undocumented. Speech (0947) covers
ten more shop voices and dealer greetings. Other voices remain unmapped.

- [x] [`03C5`](src/game/scm_vm.cpp#L8019) `CREATE_RANDOM_CAR_FOR_CAR_PARK`
- [x] [`09C5`](src/game/scm_vm.cpp#L11054) `IS_CHAR_USING_MAP_ATTRACTOR`

## Overview

| Category | Opcodes |
|---|---:|
| [Characters and groups](#bereich-1) | 134 |
| [NPC tasks](#bereich-2) | 75 |
| [Player and controls](#bereich-3) | 40 |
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
| **Total** | **778** |

<a id="bereich-1"></a>
## Characters and groups (134)

- [ ] [`0114`](src/game/scm_vm.cpp#L6808) `ADD_AMMO_TO_CHAR`
- [ ] [`0129`](src/game/scm_vm.cpp#L7199) `CREATE_CHAR_INSIDE_CAR`
- [ ] [`017B`](src/game/scm_vm.cpp#L6809) `SET_CHAR_AMMO`
- [ ] [`01C5`](src/game/scm_vm.cpp#L5895) `DONT_REMOVE_CHAR`
- [ ] [`0237`](src/game/scm_vm.cpp#L6946) `SET_GANG_WEAPONS`
- [ ] [`0245`](src/game/scm_vm.cpp#L9038) `SET_ANIM_GROUP_FOR_CHAR`
- [ ] [`02AB`](src/game/scm_vm.cpp#L6621) `SET_CHAR_PROOFS`
- [ ] [`02CB`](src/game/scm_vm.cpp#L8501) `IS_CHAR_ON_SCREEN`
- [ ] [`02D6`](src/game/scm_vm.cpp#L7492) `IS_CHAR_SHOOTING_IN_AREA`
- [ ] [`031D`](src/game/scm_vm.cpp#L9159) `HAS_CHAR_BEEN_DAMAGED_BY_WEAPON`
- [ ] [`0321`](src/game/scm_vm.cpp#L7612) `EXPLODE_CHAR_HEAD`
- [ ] [`0332`](src/game/scm_vm.cpp#L7649) `SET_CHAR_BLEEDING`
- [ ] [`0337`](src/game/scm_vm.cpp#L5921) `SET_CHAR_VISIBLE`
- [ ] [`034F`](src/game/scm_vm.cpp#L5896) `REMOVE_CHAR_ELEGANTLY`
- [ ] [`0350`](src/game/scm_vm.cpp#L5947) `SET_CHAR_STAY_IN_SAME_PLACE`
- [ ] [`0364`](src/game/scm_vm.cpp#L8484) `HAS_CHAR_SPOTTED_CHAR`
- [ ] [`036A`](src/game/scm_vm.cpp#L8089) `WARP_CHAR_INTO_CAR`
- [ ] [`0376`](src/game/scm_vm.cpp#L7149) `CREATE_RANDOM_CHAR`
- [ ] [`0393`](src/game/scm_vm.cpp#L10055) `SET_CHAR_ANIM_SPEED`
- [ ] [`039E`](src/game/scm_vm.cpp#L6631) `SET_CHAR_CANT_BE_DRAGGED_OUT`
- [ ] [`03A3`](src/game/scm_vm.cpp#L5835) `IS_CHAR_MALE`
- [ ] [`03FE`](src/game/scm_vm.cpp#L5840) `SET_CHAR_MONEY`
- [ ] [`0430`](src/game/scm_vm.cpp#L7233) `WARP_CHAR_INTO_CAR_AS_PASSENGER`
- [ ] [`0433`](src/game/scm_vm.cpp#L7646) `SET_CHAR_IS_CHRIS_CRIMINAL`
- [ ] [`0446`](src/game/scm_vm.cpp#L6629) `SET_CHAR_SUFFERS_CRITICAL_HITS`
- [ ] [`0464`](src/game/scm_vm.cpp#L5724) `ATTACH_CHAR_TO_CAR`
- [ ] [`046D`](src/game/scm_vm.cpp#L8864) `GET_NUMBER_OF_FOLLOWERS`
- [ ] [`0480`](src/game/scm_vm.cpp#L8486) `CAN_CHAR_SEE_DEAD_CHAR`
- [ ] [`0489`](src/game/scm_vm.cpp#L10163) `SHUT_CHAR_UP`
- [ ] [`0491`](src/game/scm_vm.cpp#L6849) `HAS_CHAR_GOT_WEAPON`
- [ ] [`04AD`](src/game/scm_vm.cpp#L5693) `IS_CHAR_IN_WATER`
- [ ] [`04B8`](src/game/scm_vm.cpp#L6796) `GET_CHAR_WEAPON_IN_SLOT`
- [ ] [`04C5`](src/game/scm_vm.cpp#L8503) `HAS_CHAR_BEEN_PHOTOGRAPHED`
- [ ] [`04D7`](src/game/scm_vm.cpp#L7453) `FREEZE_CHAR_POSITION`
- [ ] [`04D8`](src/game/scm_vm.cpp#L6615) `SET_CHAR_DROWNS_IN_WATER`
- [ ] [`04F4`](src/game/scm_vm.cpp#L5724) `ATTACH_CHAR_TO_OBJECT`
- [ ] [`0503`](src/game/scm_vm.cpp#L9102) `CREATE_SWAT_ROPE`
- [ ] [`051A`](src/game/scm_vm.cpp#L9172) `HAS_CHAR_BEEN_DAMAGED_BY_CHAR`
- [ ] [`051B`](src/game/scm_vm.cpp#L9173) `HAS_CHAR_BEEN_DAMAGED_BY_CAR`
- [ ] [`0526`](src/game/scm_vm.cpp#L6618) `SET_CHAR_STAY_IN_CAR_WHEN_JACKED`
- [ ] [`054A`](src/game/scm_vm.cpp#L7655) `SET_CHAR_CAN_BE_SHOT_IN_VEHICLE`
- [ ] [`0560`](src/game/scm_vm.cpp#L7198) `CREATE_RANDOM_CHAR_AS_DRIVER`
- [ ] [`0561`](src/game/scm_vm.cpp#L7154) `CREATE_RANDOM_CHAR_AS_PASSENGER`
- [ ] [`0568`](src/game/scm_vm.cpp#L6630) `SET_CHAR_NEVER_TARGETTED`
- [ ] [`0597`](src/game/scm_vm.cpp#L7488) `IS_CHAR_DUCKING`
- [ ] [`060A`](src/game/scm_vm.cpp#L11335) `LOAD_CHAR_DECISION_MAKER`
- [ ] [`060F`](src/game/scm_vm.cpp#L5923) `SET_SENSE_RANGE`
- [ ] [`0612`](src/game/scm_vm.cpp#L10057) `SET_CHAR_ANIM_PLAYING_FLAG`
- [ ] [`0613`](src/game/scm_vm.cpp#L10058) `GET_CHAR_ANIM_CURRENT_TIME`
- [ ] [`0614`](src/game/scm_vm.cpp#L10059) `SET_CHAR_ANIM_CURRENT_TIME`
- [ ] [`0619`](src/game/scm_vm.cpp#L11203) `SET_CHAR_COLLISION`
- [ ] [`061A`](src/game/scm_vm.cpp#L10060) `GET_CHAR_ANIM_TOTAL_TIME`
- [ ] [`061D`](src/game/scm_vm.cpp#L11097) `ADD_ATTRACTOR`
- [ ] [`061E`](src/game/scm_vm.cpp#L11125) `CLEAR_ATTRACTOR`
- [ ] [`0621`](src/game/scm_vm.cpp#L11134) `CREATE_CHAR_AT_ATTRACTOR`
- [ ] [`062F`](src/game/scm_vm.cpp#L8879) `CREATE_GROUP`
- [ ] [`0630`](src/game/scm_vm.cpp#L8965) `SET_GROUP_LEADER`
- [ ] [`0631`](src/game/scm_vm.cpp#L8966) `SET_GROUP_MEMBER`
- [ ] [`0642`](src/game/scm_vm.cpp#L11148) `IS_CHAR_AT_SCRIPTED_ATTRACTOR`
- [ ] [`0648`](src/game/scm_vm.cpp#L7816) `SET_FOLLOW_NODE_THRESHOLD_DISTANCE`
- [ ] [`065C`](src/game/scm_vm.cpp#L11387) `REMOVE_DECISION_MAKER`
- [ ] [`0680`](src/game/scm_vm.cpp#L11126) `ADD_PEDTYPE_AS_ATTRACTOR_USER`
- [ ] [`06A7`](src/game/scm_vm.cpp#L5724) `ATTACH_CHAR_TO_BIKE`
- [ ] [`06AC`](src/game/scm_vm.cpp#L7598) `GET_CHAR_SPEED`
- [ ] [`06AD`](src/game/scm_vm.cpp#L11369) `SET_GROUP_DECISION_MAKER`
- [ ] [`06AE`](src/game/scm_vm.cpp#L11332) `LOAD_GROUP_DECISION_MAKER`
- [ ] [`06F0`](src/game/scm_vm.cpp#L8901) `SET_GROUP_SEPARATION_RANGE`
- [ ] [`06FF`](src/game/scm_vm.cpp#L5767) `ARE_ANY_CHARS_NEAR_CHAR`
- [ ] [`0708`](src/game/scm_vm.cpp#L11306) `CLEAR_CHAR_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`0709`](src/game/scm_vm.cpp#L11307) `ADD_CHAR_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`070B`](src/game/scm_vm.cpp#L9967) `DROP_OBJECT`
- [ ] [`0741`](src/game/scm_vm.cpp#L6761) `HAS_CHAR_BEEN_ARRESTED`
- [ ] [`0749`](src/game/scm_vm.cpp#L11304) `CLEAR_GROUP_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`074A`](src/game/scm_vm.cpp#L11305) `ADD_GROUP_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`074E`](src/game/scm_vm.cpp#L7642) `SET_INFORM_RESPECTED_FRIENDS`
- [ ] [`074F`](src/game/scm_vm.cpp#L11029) `IS_CHAR_RESPONDING_TO_EVENT`
- [ ] [`0770`](src/game/scm_vm.cpp#L7643) `SET_CHAR_IS_TARGET_PRIORITY`
- [ ] [`077A`](src/game/scm_vm.cpp#L9020) `SET_CHAR_RELATIONSHIP`
- [ ] [`077B`](src/game/scm_vm.cpp#L9021) `CLEAR_CHAR_RELATIONSHIP`
- [ ] [`077C`](src/game/scm_vm.cpp#L9022) `CLEAR_ALL_CHAR_RELATIONSHIPS`
- [ ] [`07A0`](src/game/scm_vm.cpp#L9942) `PERFORM_SEQUENCE_TASK_FROM_PROGRESS`
- [ ] [`07A1`](src/game/scm_vm.cpp#L9071) `SET_NEXT_DESIRED_MOVE_STATE`
- [ ] [`07A9`](src/game/scm_vm.cpp#L9573) `IS_CHAR_IN_ANY_SEARCHLIGHT`
- [ ] [`07B3`](src/game/scm_vm.cpp#L8888) `SET_GROUP_DEFAULT_TASK_ALLOCATOR`
- [ ] [`07CB`](src/game/scm_vm.cpp#L8949) `LISTEN_TO_PLAYER_GROUP_COMMANDS`
- [ ] [`07DD`](src/game/scm_vm.cpp#L7657) `SET_CHAR_SHOOT_RATE`
- [ ] [`07E5`](src/game/scm_vm.cpp#L11336) `COPY_CHAR_DECISION_MAKER`
- [ ] [`07E6`](src/game/scm_vm.cpp#L11333) `COPY_GROUP_DECISION_MAKER`
- [ ] [`07FE`](src/game/scm_vm.cpp#L7658) `GIVE_MELEE_ATTACK_TO_CHAR`
- [ ] [`080E`](src/game/scm_vm.cpp#L11030) `GET_CHAR_HIGHEST_PRIORITY_EVENT`
- [ ] [`0816`](src/game/scm_vm.cpp#L5946) `SET_CHAR_KINDA_STAY_IN_SAME_PLACE`
- [ ] [`0818`](src/game/scm_vm.cpp#L7484) `IS_CHAR_IN_AIR`
- [ ] [`0819`](src/game/scm_vm.cpp#L5775) `GET_CHAR_HEIGHT_ABOVE_GROUND`
- [ ] [`081A`](src/game/scm_vm.cpp#L7659) `SET_CHAR_WEAPON_SKILL`
- [ ] [`083C`](src/game/scm_vm.cpp#L5795) `SET_CHAR_VELOCITY`
- [ ] [`083D`](src/game/scm_vm.cpp#L5813) `GET_CHAR_VELOCITY`
- [ ] [`083E`](src/game/scm_vm.cpp#L5796) `SET_CHAR_ROTATION`
- [ ] [`0856`](src/game/scm_vm.cpp#L5841) `SET_CHAR_ALLOWED_TO_DUCK`
- [ ] [`087D`](src/game/scm_vm.cpp#L9933) `SET_GROUP_SEQUENCE`
- [ ] [`087E`](src/game/scm_vm.cpp#L7651) `SET_CHAR_DROPS_WEAPONS_WHEN_DEAD`
- [ ] [`087F`](src/game/scm_vm.cpp#L8908) `SET_CHAR_NEVER_LEAVES_GROUP`
- [ ] [`0887`](src/game/scm_vm.cpp#L5740) `SET_HEADING_LIMIT_FOR_ATTACHED_CHAR`
- [ ] [`0889`](src/game/scm_vm.cpp#L5814) `GET_DEAD_CHAR_COORDINATES`
- [ ] [`089F`](src/game/scm_vm.cpp#L5776) `GET_PED_TYPE`
- [ ] [`08AF`](src/game/scm_vm.cpp#L9086) `SET_CHAR_MAX_HEALTH`
- [ ] [`08C6`](src/game/scm_vm.cpp#L6091) `SET_CHAR_CAN_BE_KNOCKED_OFF_BIKE`
- [ ] [`08C7`](src/game/scm_vm.cpp#L5854) `SET_CHAR_COORDINATES_DONT_WARP_GANG`
- [ ] [`093B`](src/game/scm_vm.cpp#L7644) `SET_CHAR_BULLETPROOF_VEST`
- [ ] [`0940`](src/game/scm_vm.cpp#L8937) `SET_GROUP_FOLLOW_STATUS`
- [ ] [`0946`](src/game/scm_vm.cpp#L7652) `SET_CHAR_USES_UPPERBODY_DAMAGE_ANIMS_ONLY`
- [ ] [`0947`](src/game/scm_vm.cpp#L10136) `SET_CHAR_SAY_CONTEXT`
- [ ] [`094D`](src/game/scm_vm.cpp#L10182) `IS_CHAR_TALKING`
- [ ] [`094E`](src/game/scm_vm.cpp#L10165) `DISABLE_CHAR_SPEECH`
- [ ] [`094F`](src/game/scm_vm.cpp#L10166) `ENABLE_CHAR_SPEECH`
- [ ] [`0961`](src/game/scm_vm.cpp#L5948) `SET_CHAR_KEEP_TASK`
- [ ] [`0965`](src/game/scm_vm.cpp#L5694) `IS_CHAR_SWIMMING`
- [ ] [`0966`](src/game/scm_vm.cpp#L5777) `GET_CHAR_SWIM_STATE`
- [ ] [`0978`](src/game/scm_vm.cpp#L11334) `COPY_SHARED_CHAR_DECISION_MAKER`
- [ ] [`0982`](src/game/scm_vm.cpp#L7645) `SET_CHAR_FORCE_DIE_IN_CAR`
- [ ] [`09A1`](src/game/scm_vm.cpp#L9967) `DROP_SECOND_OBJECT`
- [ ] [`09A7`](src/game/scm_vm.cpp#L7647) `SET_CHAR_DRUGGED_UP`
- [ ] [`09A8`](src/game/scm_vm.cpp#L7543) `IS_CHAR_HEAD_MISSING`
- [ ] [`09B5`](src/game/scm_vm.cpp#L7653) `SET_CHAR_SIGNAL_AFTER_KILL`
- [ ] [`09B6`](src/game/scm_vm.cpp#L7648) `SET_CHAR_WANTED_BY_POLICE`
- [ ] [`09BC`](src/game/scm_vm.cpp#L5853) `SET_CHAR_COORDINATES_DONT_WARP_GANG_NO_OFFSET`
- [ ] [`09C9`](src/game/scm_vm.cpp#L7291) `REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION`
- [ ] [`09D5`](src/game/scm_vm.cpp#L10137) `SET_CHAR_SAY_CONTEXT_IMPORTANT`
- [ ] [`09D6`](src/game/scm_vm.cpp#L10138) `SET_CHAR_SAY_SCRIPT`
- [ ] [`09ED`](src/game/scm_vm.cpp#L8485) `HAS_CHAR_SPOTTED_CHAR_IN_FRONT`
- [ ] [`09F2`](src/game/scm_vm.cpp#L11394) `DOES_DECISION_MAKER_EXIST`
- [ ] [`09F4`](src/game/scm_vm.cpp#L7817) `IGNORE_HEIGHT_DIFFERENCE_FOLLOWING_NODES`
- [ ] [`09F6`](src/game/scm_vm.cpp#L6619) `SET_CHAR_GET_OUT_UPSIDE_DOWN_CAR`
- [ ] [`0A27`](src/game/scm_vm.cpp#L7650) `SET_DEATH_WEAPONS_PERSIST`
- [ ] [`0A28`](src/game/scm_vm.cpp#L5214) `SET_SWIM_SPEED`

<a id="bereich-2"></a>
## NPC tasks (75)

- [ ] [`04EB`](src/game/scm_vm.cpp#L7765) `TASK_TOGGLE_DUCK`
- [ ] [`05B9`](src/game/scm_vm.cpp#L7788) `TASK_PAUSE`
- [ ] [`05BA`](src/game/scm_vm.cpp#L7788) `TASK_STAND_STILL`
- [ ] [`05BB`](src/game/scm_vm.cpp#L7766) `TASK_FALL_AND_GET_UP`
- [ ] [`05BC`](src/game/scm_vm.cpp#L7768) `TASK_JUMP`
- [ ] [`05BE`](src/game/scm_vm.cpp#L7770) `TASK_DIE`
- [ ] [`05BF`](src/game/scm_vm.cpp#L7761) `TASK_LOOK_AT_CHAR`
- [ ] [`05C0`](src/game/scm_vm.cpp#L7761) `TASK_LOOK_AT_VEHICLE`
- [ ] [`05C1`](src/game/scm_vm.cpp#L7771) `TASK_SAY`
- [ ] [`05C2`](src/game/scm_vm.cpp#L7772) `TASK_SHAKE_FIST`
- [ ] [`05C7`](src/game/scm_vm.cpp#L7772) `TASK_USE_ATM`
- [ ] [`05C9`](src/game/scm_vm.cpp#L7779) `TASK_LOOK_ABOUT`
- [ ] [`05CB`](src/game/scm_vm.cpp#L7792) `TASK_ENTER_CAR_AS_DRIVER`
- [ ] [`05CF`](src/game/scm_vm.cpp#L7789) `TASK_LEAVE_CAR_AND_FLEE`
- [ ] [`05D8`](src/game/scm_vm.cpp#L7897) `TASK_FOLLOW_POINT_ROUTE`
- [ ] [`05D9`](src/game/scm_vm.cpp#L7827) `TASK_GOTO_CHAR`
- [ ] [`05DA`](src/game/scm_vm.cpp#L7828) `TASK_FLEE_POINT`
- [ ] [`05DB`](src/game/scm_vm.cpp#L7829) `TASK_FLEE_CHAR`
- [ ] [`05DC`](src/game/scm_vm.cpp#L7830) `TASK_SMART_FLEE_POINT`
- [ ] [`05DD`](src/game/scm_vm.cpp#L7786) `TASK_SMART_FLEE_CHAR`
- [ ] [`05DE`](src/game/scm_vm.cpp#L7795) `TASK_WANDER_STANDARD`
- [ ] [`0603`](src/game/scm_vm.cpp#L7794) `TASK_GO_TO_COORD_ANY_MEANS`
- [ ] [`0622`](src/game/scm_vm.cpp#L7787) `TASK_LEAVE_CAR_IMMEDIATELY`
- [ ] [`0633`](src/game/scm_vm.cpp#L7831) `TASK_LEAVE_ANY_CAR`
- [ ] [`0634`](src/game/scm_vm.cpp#L7709) `TASK_KILL_CHAR_ON_FOOT_WHILE_DUCKING`
- [ ] [`0635`](src/game/scm_vm.cpp#L7777) `TASK_AIM_GUN_AT_CHAR`
- [ ] [`0637`](src/game/scm_vm.cpp#L7710) `TASK_GO_TO_COORD_WHILE_SHOOTING`
- [ ] [`0655`](src/game/scm_vm.cpp#L7761) `TASK_LOOK_AT_OBJECT`
- [ ] [`0667`](src/game/scm_vm.cpp#L7711) `TASK_AIM_GUN_AT_COORD`
- [ ] [`0668`](src/game/scm_vm.cpp#L7778) `TASK_SHOOT_AT_COORD`
- [ ] [`0672`](src/game/scm_vm.cpp#L7712) `TASK_DESTROY_CAR`
- [ ] [`0673`](src/game/scm_vm.cpp#L7766) `TASK_DIVE_AND_GET_UP`
- [ ] [`0676`](src/game/scm_vm.cpp#L7790) `TASK_SHUFFLE_TO_NEXT_CAR_SEAT`
- [ ] [`0677`](src/game/scm_vm.cpp#L7762) `TASK_CHAT_WITH_CHAR`
- [ ] [`0688`](src/game/scm_vm.cpp#L7764) `TASK_TOGGLE_PED_THREAT_SCANNER`
- [ ] [`06A5`](src/game/scm_vm.cpp#L7766) `TASK_DIVE_FROM_ATTACHMENT_AND_GET_UP`
- [ ] [`06A8`](src/game/scm_vm.cpp#L7785) `TASK_GOTO_CHAR_OFFSET`
- [ ] [`06A9`](src/game/scm_vm.cpp#L7761) `TASK_LOOK_AT_COORD`
- [ ] [`06B0`](src/game/scm_vm.cpp#L7773) `TASK_SIT_DOWN`
- [ ] [`06BB`](src/game/scm_vm.cpp#L7899) `TASK_DRIVE_POINT_ROUTE`
- [ ] [`06C2`](src/game/scm_vm.cpp#L7713) `TASK_GO_TO_COORD_WHILE_AIMING`
- [ ] [`06E2`](src/game/scm_vm.cpp#L9955) `TASK_GO_TO_OBJECT`
- [ ] [`06E3`](src/game/scm_vm.cpp#L7699) `TASK_WEAPON_ROLL`
- [ ] [`06E4`](src/game/scm_vm.cpp#L7797) `TASK_CHAR_ARREST_CHAR`
- [ ] [`070A`](src/game/scm_vm.cpp#L9980) `TASK_PICK_UP_OBJECT`
- [ ] [`0713`](src/game/scm_vm.cpp#L7714) `TASK_DRIVE_BY`
- [ ] [`0729`](src/game/scm_vm.cpp#L7763) `TASK_USE_MOBILE_PHONE`
- [ ] [`072A`](src/game/scm_vm.cpp#L7792) `TASK_WARP_CHAR_INTO_CAR_AS_DRIVER`
- [ ] [`072B`](src/game/scm_vm.cpp#L7791) `TASK_WARP_CHAR_INTO_CAR_AS_PASSENGER`
- [ ] [`074C`](src/game/scm_vm.cpp#L7782) `TASK_USE_ATTRACTOR`
- [ ] [`074D`](src/game/scm_vm.cpp#L7715) `TASK_SHOOT_AT_CHAR`
- [ ] [`0751`](src/game/scm_vm.cpp#L7832) `TASK_FLEE_CHAR_ANY_MEANS`
- [ ] [`0762`](src/game/scm_vm.cpp#L7770) `TASK_DEAD`
- [ ] [`0772`](src/game/scm_vm.cpp#L7833) `TASK_GOTO_CAR`
- [ ] [`078F`](src/game/scm_vm.cpp#L7767) `TASK_CLIMB`
- [ ] [`07A3`](src/game/scm_vm.cpp#L7716) `TASK_GOTO_CHAR_AIMING`
- [ ] [`07A5`](src/game/scm_vm.cpp#L7717) `TASK_KILL_CHAR_ON_FOOT_TIMED`
- [ ] [`07A7`](src/game/scm_vm.cpp#L7769) `TASK_JETPACK`
- [ ] [`07BC`](src/game/scm_vm.cpp#L7781) `TASK_SET_CHAR_DECISION_MAKER`
- [ ] [`07C9`](src/game/scm_vm.cpp#L9956) `TASK_COMPLEX_PICKUP_OBJECT`
- [ ] [`07CD`](src/game/scm_vm.cpp#L10000) `TASK_CHAR_SLIDE_TO_COORD`
- [ ] [`07E1`](src/game/scm_vm.cpp#L7767) `TASK_SWIM_TO_COORD`
- [ ] [`0804`](src/game/scm_vm.cpp#L10001) `TASK_CHAR_SLIDE_TO_COORD_AND_PLAY_ANIM`
- [ ] [`0817`](src/game/scm_vm.cpp#L7898) `TASK_FOLLOW_PATROL_ROUTE`
- [ ] [`0823`](src/game/scm_vm.cpp#L7825) `TASK_GREET_PARTNER`
- [ ] [`0829`](src/game/scm_vm.cpp#L10002) `TASK_DIE_NAMED_ANIM`
- [ ] [`0850`](src/game/scm_vm.cpp#L7834) `TASK_FOLLOW_FOOTSTEPS`
- [ ] [`0859`](src/game/scm_vm.cpp#L7835) `TASK_WALK_ALONGSIDE_CHAR`
- [ ] [`085B`](src/game/scm_vm.cpp#L7767) `TASK_KINDA_STAY_IN_SAME_PLACE`
- [ ] [`088A`](src/game/scm_vm.cpp#L10003) `TASK_PLAY_ANIM_WITH_FLAGS`
- [ ] [`08A0`](src/game/scm_vm.cpp#L11039) `TASK_USE_CLOSEST_MAP_ATTRACTOR`
- [ ] [`099F`](src/game/scm_vm.cpp#L7780) `TASK_SET_IGNORE_WEAPON_RANGE_FLAG`
- [ ] [`09A0`](src/game/scm_vm.cpp#L9979) `TASK_PICK_UP_SECOND_OBJECT`
- [ ] [`0A1A`](src/game/scm_vm.cpp#L10004) `TASK_PLAY_ANIM_SECONDARY`
- [ ] [`0A1D`](src/game/scm_vm.cpp#L7776) `TASK_HAND_GESTURE`

<a id="bereich-3"></a>
## Player and controls (40)

- [ ] [`00E2`](src/game/scm_vm.cpp#L8093) `GET_PAD_STATE`
- [ ] [`015B`](src/game/scm_vm.cpp#L4585) `SHAKE_PAD`
- [ ] [`0293`](src/game/scm_vm.cpp#L6080) `GET_CONTROLLER_MODE`
- [ ] [`0297`](src/game/scm_vm.cpp#L7608) `RESET_NUM_OF_MODELS_KILLED_BY_PLAYER`
- [ ] [`0298`](src/game/scm_vm.cpp#L7550) `GET_NUM_OF_MODELS_KILLED_BY_PLAYER`
- [ ] [`03EE`](src/game/scm_vm.cpp#L5692) `CAN_PLAYER_START_MISSION`
- [ ] [`03EF`](src/game/scm_vm.cpp#L11285) `MAKE_PLAYER_SAFE_FOR_CUTSCENE`
- [ ] [`03FD`](src/game/scm_vm.cpp#L6548) `SET_DRUNK_INPUT_DELAY`
- [ ] [`0494`](src/game/scm_vm.cpp#L8080) `GET_POSITION_OF_ANALOGUE_STICKS`
- [ ] [`04E3`](src/game/scm_vm.cpp#L7634) `SET_PLAYER_MOOD`
- [ ] [`04FC`](src/game/scm_vm.cpp#L6705) `GET_WHEELIE_STATS`
- [ ] [`0501`](src/game/scm_vm.cpp#L5279) `SET_PLAYER_CAN_DO_DRIVE_BY`
- [ ] [`052C`](src/game/scm_vm.cpp#L6548) `SET_PLAYER_DRUNKENNESS`
- [ ] [`0563`](src/game/scm_vm.cpp#L6829) `ENSURE_PLAYER_HAS_DRIVE_BY_WEAPON`
- [ ] [`06DF`](src/game/scm_vm.cpp#L5241) `DELETE_PLAYER`
- [ ] [`070D`](src/game/scm_vm.cpp#L7082) `BUILD_PLAYER_MODEL`
- [ ] [`0784`](src/game/scm_vm.cpp#L7078) `GIVE_PLAYER_CLOTHES`
- [ ] [`0793`](src/game/scm_vm.cpp#L7080) `STORE_CLOTHES_STATE`
- [ ] [`0794`](src/game/scm_vm.cpp#L7081) `RESTORE_CLOTHES_STATE`
- [ ] [`07B4`](src/game/scm_vm.cpp#L8955) `SET_PLAYER_GROUP_RECRUITMENT`
- [ ] [`07F1`](src/game/scm_vm.cpp#L6706) `IS_PLAYER_PERFORMING_WHEELIE`
- [ ] [`07F2`](src/game/scm_vm.cpp#L6707) `IS_PLAYER_PERFORMING_STOPPIE`
- [ ] [`0806`](src/game/scm_vm.cpp#L7551) `GET_TOTAL_NUMBER_OF_PEDS_KILLED_BY_PLAYER`
- [ ] [`0858`](src/game/scm_vm.cpp#L9534) `SET_HEADING_FOR_ATTACHED_PLAYER`
- [ ] [`0861`](src/game/scm_vm.cpp#L9535) `IS_ATTACHED_PLAYER_HEADING_ACHIEVED`
- [ ] [`087B`](src/game/scm_vm.cpp#L7077) `GIVE_PLAYER_CLOTHES_OUTSIDE_SHOP`
- [ ] [`08D0`](src/game/scm_vm.cpp#L5687) `IS_SKIP_CUTSCENE_BUTTON_PRESSED`
- [ ] [`08F5`](src/game/scm_vm.cpp#L8897) `MAKE_PLAYER_GANG_DISAPPEAR`
- [ ] [`08F6`](src/game/scm_vm.cpp#L8898) `MAKE_PLAYER_GANG_REAPPEAR`
- [ ] [`08F7`](src/game/scm_vm.cpp#L7079) `GET_CLOTHES_ITEM`
- [ ] [`0960`](src/game/scm_vm.cpp#L8107) `SET_PLAYER_DISPLAY_VITAL_STATS_BUTTON`
- [ ] [`09C7`](src/game/scm_vm.cpp#L5231) `SET_PLAYER_MODEL`
- [ ] [`09D7`](src/game/scm_vm.cpp#L6501) `FORCE_INTERIOR_LIGHTING_FOR_PLAYER`
- [ ] [`09D9`](src/game/scm_vm.cpp#L5387) `USE_DETONATOR`
- [ ] [`09EB`](src/game/scm_vm.cpp#L5230) `PLAYER_TAKE_OFF_GOGGLES`
- [ ] [`09FF`](src/game/scm_vm.cpp#L4713) `SET_RESPAWN_POINT_FOR_DURATION_OF_MISSION`
- [ ] [`0A20`](src/game/scm_vm.cpp#L8943) `SET_PLAYER_GROUP_TO_FOLLOW_ALWAYS`
- [ ] [`0A31`](src/game/scm_vm.cpp#L8944) `SET_PLAYER_GROUP_TO_FOLLOW_NEVER`
- [ ] [`0A3A`](src/game/scm_vm.cpp#L7557) `IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER`
- [ ] [`0A4A`](src/game/scm_vm.cpp#L4593) `GET_PC_MOUSE_MOVEMENT`

<a id="bereich-4"></a>
## Vehicles and garages (99)

- [ ] [`00AE`](src/game/scm_vm.cpp#L5967) `SET_CAR_DRIVING_STYLE`
- [ ] [`01EA`](src/game/scm_vm.cpp#L7215) `GET_MAXIMUM_NUMBER_OF_PASSENGERS`
- [ ] [`01EC`](src/game/scm_vm.cpp#L8285) `SET_CAR_HEAVY`
- [ ] [`01F3`](src/game/scm_vm.cpp#L9526) `IS_CAR_IN_AIR_PROPER`
- [ ] [`020A`](src/game/scm_vm.cpp#L8534) `LOCK_CAR_DOORS`
- [ ] [`020D`](src/game/scm_vm.cpp#L8059) `IS_CAR_UPRIGHT`
- [ ] [`0216`](src/game/scm_vm.cpp#L6123) `SET_TAXI_LIGHTS`
- [ ] [`021B`](src/game/scm_vm.cpp#L8394) `SET_TARGET_CAR_FOR_MISSION_GARAGE`
- [ ] [`0299`](src/game/scm_vm.cpp#L8395) `ACTIVATE_GARAGE`
- [ ] [`02AA`](src/game/scm_vm.cpp#L6624) `SET_CAR_ONLY_DAMAGED_BY_PLAYER`
- [ ] [`02AC`](src/game/scm_vm.cpp#L6622) `SET_CAR_PROOFS`
- [ ] [`02B9`](src/game/scm_vm.cpp#L8396) `DEACTIVATE_GARAGE`
- [ ] [`02BF`](src/game/scm_vm.cpp#L9216) `IS_CAR_IN_WATER`
- [ ] [`02CA`](src/game/scm_vm.cpp#L8516) `IS_CAR_ON_SCREEN`
- [ ] [`02FA`](src/game/scm_vm.cpp#L8397) `CHANGE_GARAGE_TYPE`
- [ ] [`031E`](src/game/scm_vm.cpp#L9160) `HAS_CAR_BEEN_DAMAGED_BY_WEAPON`
- [ ] [`0338`](src/game/scm_vm.cpp#L8521) `SET_CAR_VISIBLE`
- [ ] [`0360`](src/game/scm_vm.cpp#L8398) `OPEN_GARAGE`
- [ ] [`0361`](src/game/scm_vm.cpp#L8399) `CLOSE_GARAGE`
- [ ] [`0397`](src/game/scm_vm.cpp#L8522) `SWITCH_CAR_SIREN`
- [ ] [`039C`](src/game/scm_vm.cpp#L6616) `SET_CAR_WATERTIGHT`
- [ ] [`03A2`](src/game/scm_vm.cpp#L7286) `SET_CAR_STATUS`
- [ ] [`03AB`](src/game/scm_vm.cpp#L6617) `SET_CAR_STRONG`
- [ ] [`03B0`](src/game/scm_vm.cpp#L8400) `IS_GARAGE_OPEN`
- [ ] [`03B1`](src/game/scm_vm.cpp#L8401) `IS_GARAGE_CLOSED`
- [ ] [`03ED`](src/game/scm_vm.cpp#L6620) `SET_UPSIDEDOWN_CAR_NOT_DAMAGED`
- [ ] [`03F5`](src/game/scm_vm.cpp#L6625) `SET_CAR_CAN_BE_DAMAGED`
- [ ] [`0423`](src/game/scm_vm.cpp#L7356) `SET_CAR_TRACTION`
- [ ] [`046E`](src/game/scm_vm.cpp#L5308) `GIVE_REMOTE_CONTROLLED_MODEL_TO_PLAYER`
- [ ] [`048A`](src/game/scm_vm.cpp#L5334) `SET_ENABLE_RC_DETONATE`
- [ ] [`048B`](src/game/scm_vm.cpp#L7357) `SET_CAR_RANDOM_ROUTE_SEED`
- [ ] [`0495`](src/game/scm_vm.cpp#L8060) `IS_CAR_ON_FIRE`
- [ ] [`04D6`](src/game/scm_vm.cpp#L5335) `SET_ENABLE_RC_DETONATE_ON_CONTACT`
- [ ] [`04DB`](src/game/scm_vm.cpp#L5331) `REMOVE_RC_BUGGY`
- [ ] [`0506`](src/game/scm_vm.cpp#L6297) `SET_CAR_MODEL_COMPONENTS`
- [ ] [`0519`](src/game/scm_vm.cpp#L8249) `FREEZE_CAR_POSITION`
- [ ] [`051C`](src/game/scm_vm.cpp#L9174) `HAS_CAR_BEEN_DAMAGED_BY_CHAR`
- [ ] [`051D`](src/game/scm_vm.cpp#L9175) `HAS_CAR_BEEN_DAMAGED_BY_CAR`
- [ ] [`053F`](src/game/scm_vm.cpp#L6628) `SET_CAN_BURST_CAR_TYRES`
- [ ] [`0594`](src/game/scm_vm.cpp#L6337) `SET_VEHICLE_TO_FADE_IN`
- [ ] [`05EB`](src/game/scm_vm.cpp#L8244) `START_PLAYBACK_RECORDED_CAR`
- [ ] [`0674`](src/game/scm_vm.cpp#L6386) `CUSTOM_PLATE_FOR_NEXT_CAR`
- [ ] [`0683`](src/game/scm_vm.cpp#L9620) `ATTACH_CAR_TO_CAR`
- [ ] [`0684`](src/game/scm_vm.cpp#L9634) `DETACH_CAR`
- [ ] [`068B`](src/game/scm_vm.cpp#L7254) `TASK_EVERYONE_LEAVE_CAR`
- [ ] [`06BE`](src/game/scm_vm.cpp#L8323) `GET_CAR_ROLL`
- [ ] [`06E5`](src/game/scm_vm.cpp#L6191) `GET_AVAILABLE_VEHICLE_MOD`
- [ ] [`06E7`](src/game/scm_vm.cpp#L6193) `ADD_VEHICLE_MOD`
- [ ] [`06E8`](src/game/scm_vm.cpp#L6194) `REMOVE_VEHICLE_MOD`
- [ ] [`06ED`](src/game/scm_vm.cpp#L5926) `GIVE_VEHICLE_PAINTJOB`
- [ ] [`06FD`](src/game/scm_vm.cpp#L8247) `SET_PLAYBACK_SPEED`
- [ ] [`0705`](src/game/scm_vm.cpp#L8245) `START_PLAYBACK_RECORDED_CAR_USING_AI`
- [ ] [`0706`](src/game/scm_vm.cpp#L8248) `SKIP_IN_PLAYBACK_RECORDED_CAR`
- [ ] [`070C`](src/game/scm_vm.cpp#L11624) `EXPLODE_CAR_IN_CUTSCENE`
- [ ] [`0715`](src/game/scm_vm.cpp#L5320) `TAKE_REMOTE_CONTROL_OF_CAR`
- [ ] [`0731`](src/game/scm_vm.cpp#L8324) `SET_CAR_ROLL`
- [ ] [`0763`](src/game/scm_vm.cpp#L8014) `SET_CAR_AS_MISSION_CAR`
- [ ] [`077D`](src/game/scm_vm.cpp#L8325) `GET_CAR_PITCH`
- [ ] [`079D`](src/game/scm_vm.cpp#L9487) `PLAYER_ENTERED_DOCK_CRANE`
- [ ] [`079E`](src/game/scm_vm.cpp#L9487) `PLAYER_ENTERED_BUILDINGSITE_CRANE`
- [ ] [`07D5`](src/game/scm_vm.cpp#L7312) `APPLY_FORCE_TO_CAR`
- [ ] [`07DA`](src/game/scm_vm.cpp#L8300) `ADD_TO_CAR_ROTATION_VELOCITY`
- [ ] [`07DB`](src/game/scm_vm.cpp#L8301) `SET_CAR_ROTATION_VELOCITY`
- [ ] [`07EE`](src/game/scm_vm.cpp#L6124) `SET_CAR_ALWAYS_CREATE_SKIDS`
- [ ] [`07F5`](src/game/scm_vm.cpp#L6125) `CONTROL_CAR_HYDRAULICS`
- [ ] [`07F9`](src/game/scm_vm.cpp#L9487) `PLAYER_ENTERED_QUARRY_CRANE`
- [ ] [`07FA`](src/game/scm_vm.cpp#L9487) `PLAYER_ENTERED_LAS_VEGAS_CRANE`
- [ ] [`07FF`](src/game/scm_vm.cpp#L6126) `SET_CAR_HYDRAULICS`
- [ ] [`0803`](src/game/scm_vm.cpp#L6127) `DOES_CAR_HAVE_HYDRAULICS`
- [ ] [`081D`](src/game/scm_vm.cpp#L6128) `SET_CAR_ENGINE_BROKEN`
- [ ] [`0841`](src/game/scm_vm.cpp#L5941) `SELECT_WEAPONS_FOR_VEHICLE`
- [ ] [`084E`](src/game/scm_vm.cpp#L5954) `SET_VEHICLE_CAN_BE_TARGETTED`
- [ ] [`0852`](src/game/scm_vm.cpp#L9081) `SET_CAR_CAN_BE_VISIBLY_DAMAGED`
- [ ] [`085E`](src/game/scm_vm.cpp#L8246) `START_PLAYBACK_RECORDED_CAR_LOOPED`
- [ ] [`0878`](src/game/scm_vm.cpp#L6037) `SET_VEHICLE_DIRT_LEVEL`
- [ ] [`088B`](src/game/scm_vm.cpp#L6129) `SET_VEHICLE_AIR_RESISTANCE_MULTIPLIER`
- [ ] [`08A4`](src/game/scm_vm.cpp#L6339) `CONTROL_MOVABLE_VEHICLE_PART`
- [ ] [`08A5`](src/game/scm_vm.cpp#L9497) `WINCH_CAN_PICK_VEHICLE_UP`
- [ ] [`08CB`](src/game/scm_vm.cpp#L11625) `EXPLODE_CAR_IN_CUTSCENE_SHAKE_AND_BITS`
- [ ] [`08F2`](src/game/scm_vm.cpp#L5955) `VEHICLE_CAN_BE_TARGETTED_BY_HS_MISSILE`
- [ ] [`08F3`](src/game/scm_vm.cpp#L5956) `SET_FREEBIES_IN_VEHICLE`
- [ ] [`0939`](src/game/scm_vm.cpp#L9621) `ATTACH_CAR_TO_OBJECT`
- [ ] [`0957`](src/game/scm_vm.cpp#L6626) `VEHICLE_DOES_PROVIDE_COVER`
- [ ] [`095E`](src/game/scm_vm.cpp#L7421) `CONTROL_CAR_DOOR`
- [ ] [`096B`](src/game/scm_vm.cpp#L6182) `STORE_CAR_MOD_STATE`
- [ ] [`096C`](src/game/scm_vm.cpp#L6183) `RESTORE_CAR_MOD_STATE`
- [ ] [`0975`](src/game/scm_vm.cpp#L6055) `IS_EMERGENCY_SERVICES_VEHICLE`
- [ ] [`0988`](src/game/scm_vm.cpp#L6356) `GET_CURRENT_VEHICLE_PAINTJOB`
- [ ] [`098D`](src/game/scm_vm.cpp#L6357) `GET_CAR_MOVING_COMPONENT_OFFSET`
- [ ] [`099A`](src/game/scm_vm.cpp#L8286) `SET_CAR_COLLISION`
- [ ] [`099B`](src/game/scm_vm.cpp#L8229) `CHANGE_PLAYBACK_TO_USE_AI`
- [ ] [`09AB`](src/game/scm_vm.cpp#L10139) `RANDOM_PASSENGER_SAY`
- [ ] [`09C4`](src/game/scm_vm.cpp#L6627) `SET_PETROL_TANK_WEAKPOINT`
- [ ] [`09E9`](src/game/scm_vm.cpp#L6130) `GIVE_NON_PLAYER_CAR_NITRO`
- [ ] [`09FE`](src/game/scm_vm.cpp#L6131) `RESET_VEHICLE_HYDRAULICS`
- [ ] [`0A11`](src/game/scm_vm.cpp#L6132) `SET_EXTRA_CAR_COLOURS`
- [ ] [`0A12`](src/game/scm_vm.cpp#L6133) `GET_EXTRA_CAR_COLOURS`
- [ ] [`0A17`](src/game/scm_vm.cpp#L8523) `SET_HAS_BEEN_OWNED_FOR_CAR_GENERATOR`
- [ ] [`0A21`](src/game/scm_vm.cpp#L5957) `IMPROVE_CAR_BY_CHEATING`

<a id="bereich-5"></a>
## Aircraft, trains, boats and trailers (39)

- [ ] [`02D3`](src/game/scm_vm.cpp#L6427) `BOAT_GOTO_COORDS`
- [ ] [`02DB`](src/game/scm_vm.cpp#L6433) `SET_BOAT_CRUISE_SPEED`
- [ ] [`0323`](src/game/scm_vm.cpp#L6434) `ANCHOR_BOAT`
- [ ] [`04A2`](src/game/scm_vm.cpp#L6375) `HELI_GOTO_COORDS`
- [ ] [`04D0`](src/game/scm_vm.cpp#L9553) `SET_HELI_ORIENTATION`
- [ ] [`04D1`](src/game/scm_vm.cpp#L9554) `CLEAR_HELI_ORIENTATION`
- [ ] [`04D2`](src/game/scm_vm.cpp#L6313) `PLANE_GOTO_COORDS`
- [ ] [`04DF`](src/game/scm_vm.cpp#L9555) `SET_HELI_STABILISER`
- [ ] [`0541`](src/game/scm_vm.cpp#L5390) `FIRE_HUNTER_GUN`
- [ ] [`0564`](src/game/scm_vm.cpp#L9547) `MAKE_HELI_COME_CRASHING_DOWN`
- [ ] [`06D8`](src/game/scm_vm.cpp#L6443) `CREATE_MISSION_TRAIN`
- [ ] [`06DC`](src/game/scm_vm.cpp#L6455) `SET_TRAIN_SPEED`
- [ ] [`06DD`](src/game/scm_vm.cpp#L6456) `SET_TRAIN_CRUISE_SPEED`
- [ ] [`06DE`](src/game/scm_vm.cpp#L6400) `GET_TRAIN_CABOOSE`
- [ ] [`070E`](src/game/scm_vm.cpp#L6367) `PLANE_ATTACK_PLAYER`
- [ ] [`070F`](src/game/scm_vm.cpp#L6314) `PLANE_FLY_IN_DIRECTION`
- [ ] [`0710`](src/game/scm_vm.cpp#L6315) `PLANE_FOLLOW_ENTITY`
- [ ] [`0724`](src/game/scm_vm.cpp#L6368) `HELI_ATTACK_PLAYER`
- [ ] [`0726`](src/game/scm_vm.cpp#L6377) `HELI_FOLLOW_ENTITY`
- [ ] [`0727`](src/game/scm_vm.cpp#L6376) `POLICE_HELI_CHASE_ENTITY`
- [ ] [`0742`](src/game/scm_vm.cpp#L6338) `SET_PLANE_THROTTLE`
- [ ] [`0743`](src/game/scm_vm.cpp#L9563) `HELI_LAND_AT_COORDS`
- [ ] [`0745`](src/game/scm_vm.cpp#L6354) `PLANE_STARTS_IN_AIR`
- [ ] [`0780`](src/game/scm_vm.cpp#L9564) `HELI_KEEP_ENTITY_IN_VIEW`
- [ ] [`0788`](src/game/scm_vm.cpp#L9502) `ATTACH_WINCH_TO_HELI`
- [ ] [`078A`](src/game/scm_vm.cpp#L6303) `GET_TRAIN_CARRIAGE`
- [ ] [`078B`](src/game/scm_vm.cpp#L9502) `GRAB_ENTITY_ON_WINCH`
- [ ] [`07BB`](src/game/scm_vm.cpp#L9552) `ACTIVATE_HELI_SPEED_CHEAT`
- [ ] [`07C7`](src/game/scm_vm.cpp#L6449) `SET_MISSION_TRAIN_COORDINATES`
- [ ] [`0853`](src/game/scm_vm.cpp#L9556) `SET_HELI_REACHED_TARGET_DISTANCE`
- [ ] [`0893`](src/game/scm_vm.cpp#L9640) `ATTACH_TRAILER_TO_CAB`
- [ ] [`08A2`](src/game/scm_vm.cpp#L6369) `PLANE_ATTACK_PLAYER_USING_DOG_FIGHT`
- [ ] [`08E6`](src/game/scm_vm.cpp#L6304) `SET_PLANE_UNDERCARRIAGE_UP`
- [ ] [`091F`](src/game/scm_vm.cpp#L6355) `GET_PLANE_UNDERCARRIAGE_POSITION`
- [ ] [`0981`](src/game/scm_vm.cpp#L6401) `HAS_TRAIN_DERAILED`
- [ ] [`09CF`](src/game/scm_vm.cpp#L6435) `SET_TRAIN_FORCED_TO_SLOW_DOWN`
- [ ] [`0A06`](src/game/scm_vm.cpp#L6403) `IS_NEXT_STATION_ALLOWED`
- [ ] [`0A07`](src/game/scm_vm.cpp#L6404) `SKIP_TO_NEXT_ALLOWED_STATION`
- [ ] [`0A1C`](src/game/scm_vm.cpp#L5958) `DISABLE_HELI_AUDIO`

<a id="bereich-6"></a>
## World and paths (73)

- [ ] [`01E7`](src/game/scm_vm.cpp#L6067) `SWITCH_ROADS_ON`
- [ ] [`01E8`](src/game/scm_vm.cpp#L6067) `SWITCH_ROADS_OFF`
- [ ] [`01EB`](src/game/scm_vm.cpp#L6599) `SET_CAR_DENSITY_MULTIPLIER`
- [ ] [`022A`](src/game/scm_vm.cpp#L6068) `SWITCH_PED_ROADS_ON`
- [ ] [`022B`](src/game/scm_vm.cpp#L6068) `SWITCH_PED_ROADS_OFF`
- [ ] [`02C0`](src/game/scm_vm.cpp#L6464) `GET_CLOSEST_CHAR_NODE`
- [ ] [`02C1`](src/game/scm_vm.cpp#L7860) `GET_CLOSEST_CAR_NODE`
- [ ] [`02DD`](src/game/scm_vm.cpp#L7181) `GET_RANDOM_CHAR_IN_ZONE`
- [ ] [`0327`](src/game/scm_vm.cpp#L7991) `GET_RANDOM_CAR_OF_TYPE_IN_AREA`
- [ ] [`0339`](src/game/scm_vm.cpp#L6997) `IS_AREA_OCCUPIED`
- [ ] [`0356`](src/game/scm_vm.cpp#L5441) `IS_EXPLOSION_IN_AREA`
- [ ] [`0363`](src/game/scm_vm.cpp#L7038) `SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE`
- [ ] [`038A`](src/game/scm_vm.cpp#L6289) `IS_POINT_OBSCURED_BY_A_MISSION_ENTITY`
- [ ] [`03B6`](src/game/scm_vm.cpp#L7036) `SWAP_NEAREST_BUILDING_MODEL`
- [ ] [`03BA`](src/game/scm_vm.cpp#L7311) `CLEAR_AREA_OF_CARS`
- [ ] [`03D3`](src/game/scm_vm.cpp#L7861) `GET_CLOSEST_CAR_NODE_WITH_HEADING`
- [ ] [`03DE`](src/game/scm_vm.cpp#L6600) `SET_PED_DENSITY_MULTIPLIER`
- [ ] [`042B`](src/game/scm_vm.cpp#L5910) `CLEAR_AREA_OF_CHARS`
- [ ] [`048C`](src/game/scm_vm.cpp#L10662) `IS_ANY_PICKUP_AT_COORDS`
- [ ] [`04A5`](src/game/scm_vm.cpp#L10670) `GET_DEAD_CHAR_PICKUP_COORDS`
- [ ] [`04B9`](src/game/scm_vm.cpp#L7847) `GET_CLOSEST_STRAIGHT_ROAD`
- [ ] [`04C0`](src/game/scm_vm.cpp#L6109) `CREATE_SCRIPT_ROADBLOCK`
- [ ] [`04D3`](src/game/scm_vm.cpp#L7862) `GET_NTH_CLOSEST_CAR_NODE`
- [ ] [`04F8`](src/game/scm_vm.cpp#L11169) `ADD_SET_PIECE`
- [ ] [`04F9`](src/game/scm_vm.cpp#L6492) `SET_EXTRA_COLOURS`
- [ ] [`04FA`](src/game/scm_vm.cpp#L6493) `CLEAR_EXTRA_COLOURS`
- [ ] [`053E`](src/game/scm_vm.cpp#L7992) `GET_RANDOM_CAR_OF_TYPE_IN_AREA_NO_SAVE`
- [ ] [`05D6`](src/game/scm_vm.cpp#L7876) `FLUSH_ROUTE`
- [ ] [`0606`](src/game/scm_vm.cpp#L6256) `LOAD_PATH_NODES_IN_AREA`
- [ ] [`06BC`](src/game/scm_vm.cpp#L5403) `FIRE_SINGLE_BULLET`
- [ ] [`06BD`](src/game/scm_vm.cpp#L8471) `IS_LINE_OF_SIGHT_CLEAR`
- [ ] [`06F8`](src/game/scm_vm.cpp#L7863) `GET_NTH_CLOSEST_CAR_NODE_WITH_HEADING`
- [ ] [`0702`](src/game/scm_vm.cpp#L6257) `GET_PERCENTAGE_TAGGED_IN_AREA`
- [ ] [`0703`](src/game/scm_vm.cpp#L6258) `SET_TAG_STATUS_IN_AREA`
- [ ] [`0716`](src/game/scm_vm.cpp#L9868) `IS_CLOSEST_OBJECT_OF_TYPE_SMASHED_OR_DAMAGED`
- [ ] [`072D`](src/game/scm_vm.cpp#L8155) `IS_FLAME_IN_ANGLED_AREA_2D`
- [ ] [`072E`](src/game/scm_vm.cpp#L8155) `IS_FLAME_IN_ANGLED_AREA_3D`
- [ ] [`073E`](src/game/scm_vm.cpp#L7993) `GET_RANDOM_CAR_IN_SPHERE_NO_SAVE`
- [ ] [`073F`](src/game/scm_vm.cpp#L7182) `GET_RANDOM_CHAR_IN_SPHERE`
- [ ] [`0754`](src/game/scm_vm.cpp#L7877) `FLUSH_PATROL_ROUTE`
- [ ] [`0755`](src/game/scm_vm.cpp#L7884) `EXTEND_PATROL_ROUTE`
- [ ] [`07A6`](src/game/scm_vm.cpp#L6233) `GET_NEAREST_TAG_POSITION`
- [ ] [`07DF`](src/game/scm_vm.cpp#L6987) `REMOVE_OIL_PUDDLES_IN_AREA`
- [ ] [`07F0`](src/game/scm_vm.cpp#L9861) `HAS_OBJECT_OF_TYPE_BEEN_SMASHED`
- [ ] [`0810`](src/game/scm_vm.cpp#L8035) `GET_PARKING_NODE_IN_AREA`
- [ ] [`0814`](src/game/scm_vm.cpp#L11170) `ADD_STUNT_JUMP`
- [ ] [`0830`](src/game/scm_vm.cpp#L5974) `SET_POOL_TABLE_COORDS`
- [ ] [`0855`](src/game/scm_vm.cpp#L9062) `GET_SOUND_LEVEL_AT_COORDS`
- [ ] [`085A`](src/game/scm_vm.cpp#L6017) `CREATE_EMERGENCY_SERVICES_CAR`
- [ ] [`0866`](src/game/scm_vm.cpp#L9374) `GET_CLOSEST_STEALABLE_OBJECT`
- [ ] [`0876`](src/game/scm_vm.cpp#L5453) `CREATE_BIRDS`
- [ ] [`088D`](src/game/scm_vm.cpp#L7037) `SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE`
- [ ] [`089E`](src/game/scm_vm.cpp#L7135) `GET_RANDOM_CHAR_IN_SPHERE_ONLY_DRUGS_BUYERS`
- [ ] [`08B3`](src/game/scm_vm.cpp#L11249) `SET_ZONE_FOR_GANG_WARS_TRAINING`
- [ ] [`08CA`](src/game/scm_vm.cpp#L6942) `INIT_ZONE_POPULATION_SETTINGS`
- [ ] [`08E5`](src/game/scm_vm.cpp#L7173) `GET_RANDOM_CHAR_IN_SPHERE_NO_BRAIN`
- [ ] [`08FD`](src/game/scm_vm.cpp#L6510) `SET_HEATHAZE_EFFECT`
- [ ] [`090C`](src/game/scm_vm.cpp#L11250) `SET_SPECIFIC_ZONE_TO_TRIGGER_GANG_WAR`
- [ ] [`091C`](src/game/scm_vm.cpp#L11040) `GET_USER_OF_CLOSEST_MAP_ATTRACTOR`
- [ ] [`091D`](src/game/scm_vm.cpp#L6069) `SWITCH_ROADS_BACK_TO_ORIGINAL`
- [ ] [`091E`](src/game/scm_vm.cpp#L6069) `SWITCH_PED_ROADS_BACK_TO_ORIGINAL`
- [ ] [`092E`](src/game/scm_vm.cpp#L7603) `GET_WATER_HEIGHT_AT_COORDS`
- [ ] [`0971`](src/game/scm_vm.cpp#L6499) `SYNC_WATER`
- [ ] [`0980`](src/game/scm_vm.cpp#L5589) `EXTINGUISH_FIRE_AT_POINT`
- [ ] [`0985`](src/game/scm_vm.cpp#L7020) `SET_CHAR_USES_COLLISION_CLOSEST_OBJECT_OF_TYPE`
- [ ] [`0986`](src/game/scm_vm.cpp#L5579) `CLEAR_ALL_SCRIPT_FIRE_FLAGS`
- [ ] [`0994`](src/game/scm_vm.cpp#L6465) `MARK_ROAD_NODE_AS_DONT_WANDER`
- [ ] [`09C0`](src/game/scm_vm.cpp#L7994) `GET_RANDOM_CAR_OF_TYPE_IN_ANGLED_AREA_NO_SAVE`
- [ ] [`09C3`](src/game/scm_vm.cpp#L6778) `IS_COP_VEHICLE_IN_AREA_3D_NO_SAVE`
- [ ] [`09DA`](src/game/scm_vm.cpp#L10663) `IS_MONEY_PICKUP_AT_COORDS`
- [ ] [`0A24`](src/game/scm_vm.cpp#L5995) `SET_DISABLE_MILITARY_ZONES`
- [ ] [`0A3E`](src/game/scm_vm.cpp#L7136) `GET_RANDOM_CHAR_IN_AREA_OFFSET_NO_SAVE`
- [ ] [`0A45`](src/game/scm_vm.cpp#L6422) `SET_RAILTRACK_RESISTANCE_MULT`

<a id="bereich-7"></a>
## Objects and pickups (58)

- [ ] [`01C4`](src/game/scm_vm.cpp#L9747) `MARK_OBJECT_AS_NO_LONGER_NEEDED`
- [ ] [`02CC`](src/game/scm_vm.cpp#L8502) `IS_OBJECT_ON_SCREEN`
- [ ] [`02E1`](src/game/scm_vm.cpp#L10622) `CREATE_MONEY_PICKUP`
- [ ] [`034D`](src/game/scm_vm.cpp#L9446) `ROTATE_OBJECT`
- [ ] [`034E`](src/game/scm_vm.cpp#L9447) `SLIDE_OBJECT`
- [ ] [`035D`](src/game/scm_vm.cpp#L7617) `MAKE_OBJECT_TARGETTABLE`
- [ ] [`0366`](src/game/scm_vm.cpp#L9853) `HAS_OBJECT_BEEN_DAMAGED`
- [ ] [`0381`](src/game/scm_vm.cpp#L9770) `SET_OBJECT_VELOCITY`
- [ ] [`0382`](src/game/scm_vm.cpp#L9812) `SET_OBJECT_COLLISION`
- [ ] [`038C`](src/game/scm_vm.cpp#L9772) `ADD_TO_OBJECT_VELOCITY`
- [ ] [`0392`](src/game/scm_vm.cpp#L9814) `SET_OBJECT_DYNAMIC`
- [ ] [`0418`](src/game/scm_vm.cpp#L9807) `SET_OBJECT_DRAW_LAST`
- [ ] [`0453`](src/game/scm_vm.cpp#L9769) `SET_OBJECT_ROTATION`
- [ ] [`04A6`](src/game/scm_vm.cpp#L10623) `CREATE_PROTECTION_PICKUP`
- [ ] [`04D9`](src/game/scm_vm.cpp#L9815) `SET_OBJECT_RECORDS_COLLISIONS`
- [ ] [`04DA`](src/game/scm_vm.cpp#L9854) `HAS_OBJECT_COLLIDED_WITH_ANYTHING`
- [ ] [`04E7`](src/game/scm_vm.cpp#L9413) `IS_OBJECT_IN_WATER`
- [ ] [`050E`](src/game/scm_vm.cpp#L9256) `SORT_OUT_OBJECT_COLLISION_WITH_CAR`
- [ ] [`0517`](src/game/scm_vm.cpp#L10617) `CREATE_LOCKED_PROPERTY_PICKUP`
- [ ] [`0518`](src/game/scm_vm.cpp#L10618) `CREATE_FORSALE_PROPERTY_PICKUP`
- [ ] [`05A1`](src/game/scm_vm.cpp#L9435) `ADD_TO_OBJECT_ROTATION_VELOCITY`
- [ ] [`05A2`](src/game/scm_vm.cpp#L9435) `SET_OBJECT_ROTATION_VELOCITY`
- [ ] [`05A3`](src/game/scm_vm.cpp#L9414) `IS_OBJECT_STATIC`
- [ ] [`05A7`](src/game/scm_vm.cpp#L9771) `ADD_VELOCITY_RELATIVE_TO_OBJECT_VELOCITY`
- [ ] [`0654`](src/game/scm_vm.cpp#L9808) `SET_OBJECT_RENDER_SCORCHED`
- [ ] [`0681`](src/game/scm_vm.cpp#L9712) `ATTACH_OBJECT_TO_CAR`
- [ ] [`0682`](src/game/scm_vm.cpp#L9726) `DETACH_OBJECT`
- [ ] [`069A`](src/game/scm_vm.cpp#L9713) `ATTACH_OBJECT_TO_OBJECT`
- [ ] [`069B`](src/game/scm_vm.cpp#L9714) `ATTACH_OBJECT_TO_CHAR`
- [ ] [`0723`](src/game/scm_vm.cpp#L9264) `BREAK_OBJECT`
- [ ] [`075A`](src/game/scm_vm.cpp#L9315) `PLAY_OBJECT_ANIM`
- [ ] [`0796`](src/game/scm_vm.cpp#L9503) `GET_ROPE_HEIGHT_FOR_OBJECT`
- [ ] [`0797`](src/game/scm_vm.cpp#L9503) `SET_ROPE_HEIGHT_FOR_OBJECT`
- [ ] [`0798`](src/game/scm_vm.cpp#L9503) `GRAB_ENTITY_ON_ROPE_FOR_OBJECT`
- [ ] [`07F7`](src/game/scm_vm.cpp#L9816) `SET_OBJECT_COLLISION_DAMAGE_EFFECT`
- [ ] [`080A`](src/game/scm_vm.cpp#L10573) `GET_LEVEL_DESIGN_COORDS_FOR_OBJECT`
- [ ] [`0815`](src/game/scm_vm.cpp#L10596) `SET_OBJECT_COORDINATES_AND_VELOCITY`
- [ ] [`0827`](src/game/scm_vm.cpp#L7063) `CONNECT_LODS`
- [ ] [`0833`](src/game/scm_vm.cpp#L8504) `HAS_OBJECT_BEEN_PHOTOGRAPHED`
- [ ] [`0836`](src/game/scm_vm.cpp#L9316) `SET_OBJECT_ANIM_SPEED`
- [ ] [`0875`](src/game/scm_vm.cpp#L9806) `SET_OBJECT_ONLY_DAMAGED_BY_PLAYER`
- [ ] [`08D2`](src/game/scm_vm.cpp#L9292) `SET_OBJECT_SCALE`
- [ ] [`08FF`](src/game/scm_vm.cpp#L9797) `HAS_OBJECT_BEEN_DAMAGED_BY_WEAPON`
- [ ] [`0905`](src/game/scm_vm.cpp#L9811) `LOCK_DOOR`
- [ ] [`0906`](src/game/scm_vm.cpp#L9293) `SET_OBJECT_MASS`
- [ ] [`0907`](src/game/scm_vm.cpp#L9308) `GET_OBJECT_MASS`
- [ ] [`0908`](src/game/scm_vm.cpp#L9294) `SET_OBJECT_TURN_MASS`
- [ ] [`0909`](src/game/scm_vm.cpp#L9309) `GET_OBJECT_TURN_MASS`
- [ ] [`0916`](src/game/scm_vm.cpp#L9497) `WINCH_CAN_PICK_OBJECT_UP`
- [ ] [`0958`](src/game/scm_vm.cpp#L10619) `CREATE_SNAPSHOT_PICKUP`
- [ ] [`0959`](src/game/scm_vm.cpp#L10620) `CREATE_HORSESHOE_PICKUP`
- [ ] [`095A`](src/game/scm_vm.cpp#L10621) `CREATE_OYSTER_PICKUP`
- [ ] [`0977`](src/game/scm_vm.cpp#L11079) `IS_OBJECT_WITHIN_BRAIN_ACTIVATION_RANGE`
- [ ] [`0984`](src/game/scm_vm.cpp#L9415) `GET_OBJECT_MODEL`
- [ ] [`09A2`](src/game/scm_vm.cpp#L9380) `REMOVE_OBJECT_ELEGANTLY`
- [ ] [`09CA`](src/game/scm_vm.cpp#L9817) `SET_OBJECT_PROOFS`
- [ ] [`09FC`](src/game/scm_vm.cpp#L10563) `IS_OBJECT_INTERSECTING_WORLD`
- [ ] [`0A0A`](src/game/scm_vm.cpp#L11060) `ENABLE_DISABLED_ATTRACTORS_ON_OBJECT`

<a id="bereich-8"></a>
## Camera and cutscenes (39)

- [ ] [`0003`](src/game/scm_vm.cpp#L4525) `SHAKE_CAM`
- [ ] [`00C2`](src/game/scm_vm.cpp#L8470) `IS_POINT_ON_SCREEN`
- [ ] [`00C3`](src/game/scm_vm.cpp#L4573) `DEBUG_ON`
- [ ] [`00C4`](src/game/scm_vm.cpp#L4574) `DEBUG_OFF`
- [ ] [`0158`](src/game/scm_vm.cpp#L11444) `POINT_CAMERA_AT_CAR`
- [ ] [`0159`](src/game/scm_vm.cpp#L11445) `POINT_CAMERA_AT_CHAR`
- [ ] [`015A`](src/game/scm_vm.cpp#L11605) `RESTORE_CAMERA`
- [ ] [`0244`](src/game/scm_vm.cpp#L11705) `SET_CUTSCENE_OFFSET`
- [ ] [`032A`](src/game/scm_vm.cpp#L6507) `SET_CAMERA_ZOOM`
- [ ] [`041D`](src/game/scm_vm.cpp#L6580) `SET_NEAR_CLIP`
- [ ] [`0454`](src/game/scm_vm.cpp#L11577) `GET_DEBUG_CAMERA_COORDINATES`
- [ ] [`0460`](src/game/scm_vm.cpp#L11596) `SET_INTERPOLATION_PARAMETERS`
- [ ] [`0463`](src/game/scm_vm.cpp#L11578) `GET_DEBUG_CAMERA_POINT_AT`
- [ ] [`05A0`](src/game/scm_vm.cpp#L11572) `IS_DEBUG_CAMERA_ON`
- [ ] [`0679`](src/game/scm_vm.cpp#L11463) `ATTACH_CAMERA_TO_VEHICLE`
- [ ] [`067A`](src/game/scm_vm.cpp#L11464) `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_VEHICLE`
- [ ] [`067B`](src/game/scm_vm.cpp#L11465) `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_CHAR`
- [ ] [`067C`](src/game/scm_vm.cpp#L11466) `ATTACH_CAMERA_TO_CHAR`
- [ ] [`067D`](src/game/scm_vm.cpp#L11467) `ATTACH_CAMERA_TO_CHAR_LOOK_AT_VEHICLE`
- [ ] [`067E`](src/game/scm_vm.cpp#L11468) `ATTACH_CAMERA_TO_CHAR_LOOK_AT_CHAR`
- [ ] [`06E0`](src/game/scm_vm.cpp#L5191) `SET_TWO_PLAYER_CAMERA_MODE`
- [ ] [`0707`](src/game/scm_vm.cpp#L5675) `SKIP_CUTSCENE_START_INTERNAL`
- [ ] [`0822`](src/game/scm_vm.cpp#L11659) `SET_FIRST_PERSON_IN_CAR_CAMERA_MODE`
- [ ] [`0834`](src/game/scm_vm.cpp#L6563) `DO_CAMERA_BUMP`
- [ ] [`08D1`](src/game/scm_vm.cpp#L11637) `GET_CUTSCENE_OFFSET`
- [ ] [`08F0`](src/game/scm_vm.cpp#L11643) `APPEND_TO_NEXT_CUTSCENE`
- [ ] [`0920`](src/game/scm_vm.cpp#L11535) `CAMERA_SET_VECTOR_TRACK`
- [ ] [`0922`](src/game/scm_vm.cpp#L11547) `CAMERA_SET_LERP_FOV`
- [ ] [`0924`](src/game/scm_vm.cpp#L6581) `SET_DARKNESS_EFFECT`
- [ ] [`0936`](src/game/scm_vm.cpp#L11536) `CAMERA_SET_VECTOR_MOVE`
- [ ] [`093D`](src/game/scm_vm.cpp#L11663) `SET_CINEMA_CAMERA`
- [ ] [`0944`](src/game/scm_vm.cpp#L11446) `SET_CAMERA_IN_FRONT_OF_CHAR`
- [ ] [`099C`](src/game/scm_vm.cpp#L6563) `CAMERA_SET_SHAKE_SIMULATION_SIMPLE`
- [ ] [`09AD`](src/game/scm_vm.cpp#L6583) `SET_PLAYER_IN_CAR_CAMERA_MODE`
- [ ] [`09EC`](src/game/scm_vm.cpp#L6511) `ALLOW_FIXED_CAMERA_COLLISION`
- [ ] [`09EF`](src/game/scm_vm.cpp#L6539) `SET_VEHICLE_CAMERA_TWEAK`
- [ ] [`0A1E`](src/game/scm_vm.cpp#L8505) `TAKE_PHOTO`
- [ ] [`0A25`](src/game/scm_vm.cpp#L11487) `SET_CAMERA_POSITION_UNFIXED`
- [ ] [`0A2F`](src/game/scm_vm.cpp#L6582) `SET_PHOTO_CAMERA_EFFECT`

<a id="bereich-9"></a>
## Lighting and effects (38)

- [ ] [`016F`](src/game/scm_vm.cpp#L5528) `DRAW_SHADOW`
- [ ] [`020C`](src/game/scm_vm.cpp#L5419) `ADD_EXPLOSION`
- [ ] [`024F`](src/game/scm_vm.cpp#L5530) `DRAW_CORONA`
- [ ] [`02CF`](src/game/scm_vm.cpp#L5555) `START_SCRIPT_FIRE`
- [ ] [`0325`](src/game/scm_vm.cpp#L5346) `START_CAR_FIRE`
- [ ] [`0326`](src/game/scm_vm.cpp#L5347) `START_CHAR_FIRE`
- [ ] [`03A1`](src/game/scm_vm.cpp#L5381) `DRAW_SPHERE`
- [ ] [`04D5`](src/game/scm_vm.cpp#L5531) `DRAW_WEAPONSHOP_CORONA`
- [ ] [`0565`](src/game/scm_vm.cpp#L5420) `ADD_EXPLOSION_NO_SOUND`
- [ ] [`058A`](src/game/scm_vm.cpp#L5402) `ADD_BIG_GUN_FLASH`
- [ ] [`064B`](src/game/scm_vm.cpp#L5633) `CREATE_FX_SYSTEM`
- [ ] [`064C`](src/game/scm_vm.cpp#L5643) `PLAY_FX_SYSTEM`
- [ ] [`064E`](src/game/scm_vm.cpp#L5644) `STOP_FX_SYSTEM`
- [ ] [`064F`](src/game/scm_vm.cpp#L5645) `PLAY_AND_KILL_FX_SYSTEM`
- [ ] [`0650`](src/game/scm_vm.cpp#L5646) `KILL_FX_SYSTEM`
- [ ] [`0669`](src/game/scm_vm.cpp#L5595) `CREATE_FX_SYSTEM_ON_CHAR`
- [ ] [`066A`](src/game/scm_vm.cpp#L5595) `CREATE_FX_SYSTEM_ON_CHAR_WITH_DIRECTION`
- [ ] [`066B`](src/game/scm_vm.cpp#L5596) `CREATE_FX_SYSTEM_ON_CAR`
- [ ] [`066C`](src/game/scm_vm.cpp#L5596) `CREATE_FX_SYSTEM_ON_CAR_WITH_DIRECTION`
- [ ] [`066D`](src/game/scm_vm.cpp#L5597) `CREATE_FX_SYSTEM_ON_OBJECT`
- [ ] [`066E`](src/game/scm_vm.cpp#L5597) `CREATE_FX_SYSTEM_ON_OBJECT_WITH_DIRECTION`
- [ ] [`06B1`](src/game/scm_vm.cpp#L9661) `CREATE_SEARCHLIGHT`
- [ ] [`06B4`](src/game/scm_vm.cpp#L9676) `MOVE_SEARCHLIGHT_BETWEEN_COORDS`
- [ ] [`06B5`](src/game/scm_vm.cpp#L9677) `POINT_SEARCHLIGHT_AT_COORD`
- [ ] [`06B6`](src/game/scm_vm.cpp#L9678) `POINT_SEARCHLIGHT_AT_CHAR`
- [ ] [`06B7`](src/game/scm_vm.cpp#L9680) `IS_CHAR_IN_SEARCHLIGHT`
- [ ] [`06BF`](src/game/scm_vm.cpp#L9679) `POINT_SEARCHLIGHT_AT_VEHICLE`
- [ ] [`06C0`](src/game/scm_vm.cpp#L9572) `IS_VEHICLE_IN_SEARCHLIGHT`
- [ ] [`06C1`](src/game/scm_vm.cpp#L9662) `CREATE_SEARCHLIGHT_ON_VEHICLE`
- [ ] [`06CA`](src/game/scm_vm.cpp#L9596) `ATTACH_SEARCHLIGHT_TO_SEARCHLIGHT_OBJECT`
- [ ] [`0883`](src/game/scm_vm.cpp#L5619) `ATTACH_FX_SYSTEM_TO_CHAR_BONE`
- [ ] [`08EB`](src/game/scm_vm.cpp#L5454) `ADD_SPARKS`
- [ ] [`0941`](src/game/scm_vm.cpp#L9597) `SET_SEARCHLIGHT_CLIP_IF_COLLIDING`
- [ ] [`0948`](src/game/scm_vm.cpp#L5421) `ADD_EXPLOSION_VARIABLE_SHAKE`
- [ ] [`095C`](src/game/scm_vm.cpp#L5509) `ADD_SMOKE_PARTICLE`
- [ ] [`09B8`](src/game/scm_vm.cpp#L5479) `ADD_BLOOD`
- [ ] [`09E5`](src/game/scm_vm.cpp#L5529) `DRAW_LIGHT_WITH_RANGE`
- [ ] [`0A02`](src/game/scm_vm.cpp#L9598) `SWITCH_ON_GROUND_SEARCHLIGHT`

<a id="bereich-10"></a>
## HUD, radar and text (57)

- [ ] [`0161`](src/game/scm_vm.cpp#L11767) `ADD_BLIP_FOR_CAR_OLD`
- [ ] [`0167`](src/game/scm_vm.cpp#L11768) `ADD_BLIP_FOR_COORD_OLD`
- [ ] [`0168`](src/game/scm_vm.cpp#L11844) `CHANGE_BLIP_SCALE`
- [ ] [`01E4`](src/game/scm_vm.cpp#L10523) `PRINT_WITH_NUMBER`
- [ ] [`0217`](src/game/scm_vm.cpp#L10513) `PRINT_BIG_Q`
- [ ] [`02A7`](src/game/scm_vm.cpp#L11791) `ADD_SPRITE_BLIP_FOR_CONTACT_POINT`
- [ ] [`02FD`](src/game/scm_vm.cpp#L10525) `PRINT_WITH_2_NUMBERS_NOW`
- [ ] [`02FF`](src/game/scm_vm.cpp#L10514) `PRINT_WITH_3_NUMBERS`
- [ ] [`0302`](src/game/scm_vm.cpp#L10515) `PRINT_WITH_4_NUMBERS`
- [ ] [`0303`](src/game/scm_vm.cpp#L10516) `PRINT_WITH_4_NUMBERS_NOW`
- [ ] [`0308`](src/game/scm_vm.cpp#L10517) `PRINT_WITH_6_NUMBERS`
- [ ] [`033F`](src/game/scm_vm.cpp#L10348) `SET_TEXT_SCALE`
- [ ] [`0341`](src/game/scm_vm.cpp#L10348) `SET_TEXT_JUSTIFY`
- [ ] [`0343`](src/game/scm_vm.cpp#L10348) `SET_TEXT_WRAPX`
- [ ] [`0344`](src/game/scm_vm.cpp#L10349) `SET_TEXT_CENTRE_SIZE`
- [ ] [`0345`](src/game/scm_vm.cpp#L10349) `SET_TEXT_BACKGROUND`
- [ ] [`0348`](src/game/scm_vm.cpp#L10349) `SET_TEXT_PROPORTIONAL`
- [ ] [`0349`](src/game/scm_vm.cpp#L10349) `SET_TEXT_FONT`
- [ ] [`036D`](src/game/scm_vm.cpp#L10526) `PRINT_WITH_2_NUMBERS_BIG`
- [ ] [`0384`](src/game/scm_vm.cpp#L10518) `PRINT_STRING_IN_STRING_NOW`
- [ ] [`038D`](src/game/scm_vm.cpp#L8760) `DRAW_SPRITE`
- [ ] [`038E`](src/game/scm_vm.cpp#L8761) `DRAW_RECT`
- [ ] [`03E0`](src/game/scm_vm.cpp#L10349) `SET_TEXT_DRAW_BEFORE_FADE`
- [ ] [`03E3`](src/game/scm_vm.cpp#L8729) `SET_SPRITES_DRAW_BEFORE_FADE`
- [ ] [`03E7`](src/game/scm_vm.cpp#L8733) `FLASH_HUD_OBJECT`
- [ ] [`03F0`](src/game/scm_vm.cpp#L10338) `USE_TEXT_COMMANDS`
- [ ] [`0434`](src/game/scm_vm.cpp#L6483) `START_CREDITS`
- [ ] [`045A`](src/game/scm_vm.cpp#L10376) `DISPLAY_TEXT_WITH_NUMBER`
- [ ] [`045B`](src/game/scm_vm.cpp#L10376) `DISPLAY_TEXT_WITH_2_NUMBERS`
- [ ] [`0513`](src/game/scm_vm.cpp#L10498) `PRINT_HELP_FOREVER_WITH_NUMBER`
- [ ] [`059C`](src/game/scm_vm.cpp#L10407) `SET_ONSCREEN_COUNTER_FLASH_WHEN_FIRST_DISPLAYED`
- [ ] [`060D`](src/game/scm_vm.cpp#L10350) `SET_TEXT_DROPSHADOW`
- [ ] [`06D5`](src/game/scm_vm.cpp#L10702) `CREATE_CHECKPOINT`
- [ ] [`074B`](src/game/scm_vm.cpp#L8759) `DRAW_SPRITE_WITH_ROTATION`
- [ ] [`075B`](src/game/scm_vm.cpp#L11746) `SET_RADAR_ZOOM`
- [ ] [`076F`](src/game/scm_vm.cpp#L10493) `IS_MESSAGE_BEING_DISPLAYED`
- [ ] [`07BF`](src/game/scm_vm.cpp#L11825) `SET_BLIP_ALWAYS_DISPLAY_ON_ZOOMED_RADAR`
- [ ] [`07E0`](src/game/scm_vm.cpp#L9077) `SET_BLIP_AS_FRIENDLY`
- [ ] [`07FC`](src/game/scm_vm.cpp#L10376) `DISPLAY_TEXT_WITH_FLOAT`
- [ ] [`081C`](src/game/scm_vm.cpp#L10350) `SET_TEXT_EDGE`
- [ ] [`0888`](src/game/scm_vm.cpp#L7269) `ADD_BLIP_FOR_DEAD_CHAR`
- [ ] [`0890`](src/game/scm_vm.cpp#L10408) `SET_TIMER_BEEP_COUNTDOWN_TIME`
- [ ] [`08FB`](src/game/scm_vm.cpp#L11845) `SET_COORD_BLIP_APPEARANCE`
- [ ] [`0904`](src/game/scm_vm.cpp#L11738) `GET_HUD_COLOUR`
- [ ] [`0912`](src/game/scm_vm.cpp#L10297) `SET_MESSAGE_FORMATTING`
- [ ] [`0937`](src/game/scm_vm.cpp#L10326) `DRAW_WINDOW`
- [ ] [`0989`](src/game/scm_vm.cpp#L10298) `SET_HELP_MESSAGE_BOX_SIZE`
- [ ] [`0996`](src/game/scm_vm.cpp#L10715) `SET_CHECKPOINT_HEADING`
- [ ] [`09A3`](src/game/scm_vm.cpp#L8735) `DRAW_CROSSHAIR`
- [ ] [`09C1`](src/game/scm_vm.cpp#L10508) `ADD_NEXT_MESSAGE_TO_PREVIOUS_BRIEFS`
- [ ] [`09EE`](src/game/scm_vm.cpp#L10440) `FORCE_BIG_MESSAGE_AND_COUNTER`
- [ ] [`09FD`](src/game/scm_vm.cpp#L10319) `GET_STRING_WIDTH`
- [ ] [`0A08`](src/game/scm_vm.cpp#L10309) `GET_STRING_WIDTH_WITH_NUMBER`
- [ ] [`0A2C`](src/game/scm_vm.cpp#L8736) `DRAW_SUBTITLES_BEFORE_FADE`
- [ ] [`0A2D`](src/game/scm_vm.cpp#L10299) `DRAW_ODDJOB_TITLE_BEFORE_FADE`
- [ ] [`0A40`](src/game/scm_vm.cpp#L8746) `CREATE_USER_3D_MARKER`
- [ ] [`0A41`](src/game/scm_vm.cpp#L8754) `REMOVE_USER_3D_MARKER`

<a id="bereich-11"></a>
## Audio and conversations (16)

- [ ] [`018C`](src/game/scm_vm.cpp#L10194) `ADD_ONE_OFF_SOUND`
- [ ] [`041E`](src/game/scm_vm.cpp#L9067) `SET_RADIO_CHANNEL`
- [ ] [`051E`](src/game/scm_vm.cpp#L9045) `GET_RADIO_CHANNEL`
- [ ] [`07B1`](src/game/scm_vm.cpp#L11650) `GET_BEAT_PROXIMITY`
- [ ] [`089B`](src/game/scm_vm.cpp#L10118) `IS_PLAYER_IN_POSITION_FOR_CONVERSATION`
- [ ] [`0952`](src/game/scm_vm.cpp#L11667) `PRELOAD_BEAT_TRACK`
- [ ] [`0953`](src/game/scm_vm.cpp#L11671) `GET_BEAT_TRACK_STATUS`
- [ ] [`0954`](src/game/scm_vm.cpp#L11674) `PLAY_BEAT_TRACK`
- [ ] [`097B`](src/game/scm_vm.cpp#L10196) `REPORT_MISSION_AUDIO_EVENT_AT_OBJECT`
- [ ] [`09A4`](src/game/scm_vm.cpp#L10087) `SET_UP_CONVERSATION_NODE_WITH_SPEECH`
- [ ] [`09AA`](src/game/scm_vm.cpp#L10088) `SET_UP_CONVERSATION_END_NODE_WITH_SPEECH`
- [ ] [`09F1`](src/game/scm_vm.cpp#L10197) `REPORT_MISSION_AUDIO_EVENT_AT_CHAR`
- [ ] [`09F7`](src/game/scm_vm.cpp#L10198) `REPORT_MISSION_AUDIO_EVENT_AT_CAR`
- [ ] [`0A18`](src/game/scm_vm.cpp#L10089) `SET_UP_CONVERSATION_NODE_WITH_SCRIPTED_SPEECH`
- [ ] [`0A26`](src/game/scm_vm.cpp#L9048) `SET_RADIO_TO_PLAYERS_FAVOURITE_STATION`
- [ ] [`0A3C`](src/game/scm_vm.cpp#L10090) `SET_UP_CONVERSATION_END_NODE_WITH_SCRIPTED_SPEECH`

<a id="bereich-12"></a>
## Streaming and scripts (17)

- [ ] [`038F`](src/game/scm_vm.cpp#L8716) `LOAD_SPRITE`
- [ ] [`0390`](src/game/scm_vm.cpp#L8715) `LOAD_TEXTURE_DICTIONARY`
- [ ] [`06E6`](src/game/scm_vm.cpp#L6192) `GET_VEHICLE_MOD_TYPE`
- [ ] [`06E9`](src/game/scm_vm.cpp#L6195) `REQUEST_VEHICLE_MOD`
- [ ] [`06EA`](src/game/scm_vm.cpp#L6196) `HAS_VEHICLE_MOD_LOADED`
- [ ] [`06EB`](src/game/scm_vm.cpp#L6197) `MARK_VEHICLE_MOD_AS_NO_LONGER_NEEDED`
- [ ] [`0771`](src/game/scm_vm.cpp#L6302) `CUSTOM_PLATE_DESIGN_FOR_NEXT_CAR`
- [ ] [`0776`](src/game/scm_vm.cpp#L5667) `REQUEST_IPL`
- [ ] [`0777`](src/game/scm_vm.cpp#L5668) `REMOVE_IPL`
- [ ] [`0778`](src/game/scm_vm.cpp#L5669) `REMOVE_IPL_DISCREETLY`
- [ ] [`07C0`](src/game/scm_vm.cpp#L8221) `REQUEST_CAR_RECORDING`
- [ ] [`07D3`](src/game/scm_vm.cpp#L11154) `REGISTER_SCRIPT_BRAIN_FOR_CODE_USE`
- [ ] [`07E4`](src/game/scm_vm.cpp#L6277) `GET_MODEL_DIMENSIONS`
- [ ] [`0884`](src/game/scm_vm.cpp#L11155) `REGISTER_ATTRACTOR_SCRIPT_BRAIN_FOR_CODE_USE`
- [ ] [`08E8`](src/game/scm_vm.cpp#L7069) `ATTACH_ANIMS_TO_MODEL`
- [ ] [`0928`](src/game/scm_vm.cpp#L11162) `ALLOCATE_STREAMED_SCRIPT_TO_RANDOM_PED`
- [ ] [`0929`](src/game/scm_vm.cpp#L11163) `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT`

<a id="bereich-13"></a>
## Gameplay and statistics (75)

- [ ] [`015D`](src/game/scm_vm.cpp#L6506) `SET_TIME_SCALE`
- [ ] [`01F7`](src/game/scm_vm.cpp#L6766) `SET_POLICE_IGNORE_PLAYER`
- [ ] [`01F9`](src/game/scm_vm.cpp#L7514) `START_KILL_FRENZY`
- [ ] [`02ED`](src/game/scm_vm.cpp#L11288) `SET_COLLECTABLE1_TOTAL`
- [ ] [`030C`](src/game/scm_vm.cpp#L11718) `PLAYER_MADE_PROGRESS`
- [ ] [`030D`](src/game/scm_vm.cpp#L11719) `SET_PROGRESS_TOTAL`
- [ ] [`0318`](src/game/scm_vm.cpp#L11733) `REGISTER_MISSION_PASSED`
- [ ] [`03BF`](src/game/scm_vm.cpp#L6767) `SET_EVERYONE_IGNORE_PLAYER`
- [ ] [`03C7`](src/game/scm_vm.cpp#L6601) `SET_WANTED_MULTIPLIER`
- [ ] [`03F4`](src/game/scm_vm.cpp#L6611) `SET_ALL_CARS_CAN_BE_DAMAGED`
- [ ] [`0424`](src/game/scm_vm.cpp#L5084) `ARE_MEASUREMENTS_IN_METRES`
- [ ] [`042C`](src/game/scm_vm.cpp#L11287) `SET_TOTAL_NUMBER_OF_MISSIONS`
- [ ] [`0445`](src/game/scm_vm.cpp#L4577) `ARE_ANY_CAR_CHEATS_ACTIVATED`
- [ ] [`045C`](src/game/scm_vm.cpp#L4641) `FAIL_CURRENT_MISSION`
- [ ] [`0572`](src/game/scm_vm.cpp#L6118) `SET_ALL_TAXIS_HAVE_NITRO`
- [ ] [`058C`](src/game/scm_vm.cpp#L11720) `GET_PROGRESS_PERCENTAGE`
- [ ] [`0595`](src/game/scm_vm.cpp#L10762) `REGISTER_ODDJOB_MISSION_PASSED`
- [ ] [`06C8`](src/game/scm_vm.cpp#L6968) `SET_LA_RIOTS`
- [ ] [`06D0`](src/game/scm_vm.cpp#L6051) `SWITCH_EMERGENCY_SERVICES`
- [ ] [`06D7`](src/game/scm_vm.cpp#L6595) `SWITCH_RANDOM_TRAINS`
- [ ] [`06F1`](src/game/scm_vm.cpp#L5192) `LIMIT_TWO_PLAYER_DISTANCE`
- [ ] [`06F2`](src/game/scm_vm.cpp#L5211) `RELEASE_TWO_PLAYER_DISTANCE`
- [ ] [`06F3`](src/game/scm_vm.cpp#L5193) `SET_PLAYER_PLAYER_TARGETTING`
- [ ] [`06FA`](src/game/scm_vm.cpp#L5194) `SET_PLAYERS_CAN_BE_IN_SEPARATE_CARS`
- [ ] [`072C`](src/game/scm_vm.cpp#L6104) `SWITCH_COPS_ON_BIKES`
- [ ] [`0746`](src/game/scm_vm.cpp#L9009) `SET_RELATIONSHIP`
- [ ] [`0747`](src/game/scm_vm.cpp#L9010) `CLEAR_RELATIONSHIP`
- [ ] [`07A8`](src/game/scm_vm.cpp#L5989) `SET_AREA51_SAM_SITE`
- [ ] [`07E8`](src/game/scm_vm.cpp#L9011) `IS_RELATIONSHIP_SET`
- [ ] [`0828`](src/game/scm_vm.cpp#L5582) `SET_MAX_FIRE_GENERATIONS`
- [ ] [`084D`](src/game/scm_vm.cpp#L6000) `ACTIVATE_INTERIOR_PEDS`
- [ ] [`0867`](src/game/scm_vm.cpp#L6877) `IS_PROCEDURAL_INTERIOR_ACTIVE`
- [ ] [`0879`](src/game/scm_vm.cpp#L11270) `SET_GANG_WARS_ACTIVE`
- [ ] [`087A`](src/game/scm_vm.cpp#L11244) `IS_GANG_WAR_GOING_ON`
- [ ] [`08A3`](src/game/scm_vm.cpp#L11271) `CAN_TRIGGER_GANG_WAR_WHEN_ON_A_MISSION`
- [ ] [`08A8`](src/game/scm_vm.cpp#L8734) `SET_ALWAYS_DRAW_3D_MARKERS`
- [ ] [`08AC`](src/game/scm_vm.cpp#L11267) `SET_GANG_WARS_TRAINING_MISSION`
- [ ] [`08B1`](src/game/scm_vm.cpp#L6509) `SET_NIGHT_VISION`
- [ ] [`08B2`](src/game/scm_vm.cpp#L6509) `SET_INFRARED_VISION`
- [ ] [`08DD`](src/game/scm_vm.cpp#L4744) `SWITCH_DEATH_PENALTIES`
- [ ] [`08DE`](src/game/scm_vm.cpp#L4745) `SWITCH_ARREST_PENALTIES`
- [ ] [`08E1`](src/game/scm_vm.cpp#L6247) `FIND_NUMBER_TAGS_TAGGED`
- [ ] [`08E2`](src/game/scm_vm.cpp#L8626) `GET_TERRITORY_UNDER_CONTROL_PERCENTAGE`
- [ ] [`08EA`](src/game/scm_vm.cpp#L11268) `SET_CREATE_RANDOM_GANG_MEMBERS`
- [ ] [`08F4`](src/game/scm_vm.cpp#L8959) `SET_SCRIPT_LIMIT_TO_GANG_SIZE`
- [ ] [`08F8`](src/game/scm_vm.cpp#L10439) `SHOW_UPDATE_STATS`
- [ ] [`090D`](src/game/scm_vm.cpp#L11263) `CLEAR_SPECIFIC_ZONES_TO_TRIGGER_GANG_WAR`
- [ ] [`0923`](src/game/scm_vm.cpp#L6084) `SWITCH_AMBIENT_PLANES`
- [ ] [`0950`](src/game/scm_vm.cpp#L11400) `SET_UP_SKIP`
- [ ] [`0956`](src/game/scm_vm.cpp#L8914) `FIND_MAX_NUMBER_OF_GROUP_MEMBERS`
- [ ] [`096A`](src/game/scm_vm.cpp#L11272) `SWITCH_POLICE_HELIS`
- [ ] [`0970`](src/game/scm_vm.cpp#L4751) `FORCE_DEATH_RESTART`
- [ ] [`0974`](src/game/scm_vm.cpp#L4754) `RESET_STUFF_UPON_RESURRECTION`
- [ ] [`0983`](src/game/scm_vm.cpp#L11269) `SET_ONLY_CREATE_GANG_MEMBERS`
- [ ] [`098A`](src/game/scm_vm.cpp#L6955) `SET_GUNSHOT_SENSE_RANGE_FOR_RIOT2`
- [ ] [`0997`](src/game/scm_vm.cpp#L11286) `SET_MISSION_RESPECT_TOTAL`
- [ ] [`09A6`](src/game/scm_vm.cpp#L11748) `SHOW_BLIPS_ON_ALL_LEVELS`
- [ ] [`09AF`](src/game/scm_vm.cpp#L11401) `SET_UP_SKIP_AFTER_MISSION`
- [ ] [`09BF`](src/game/scm_vm.cpp#L6005) `SET_FORCE_RANDOM_CAR_MODEL`
- [ ] [`09D2`](src/game/scm_vm.cpp#L9090) `ENABLE_AMBIENT_CRIME`
- [ ] [`09D4`](src/game/scm_vm.cpp#L6732) `CLEAR_WANTED_LEVEL_IN_GARAGE`
- [ ] [`09DD`](src/game/scm_vm.cpp#L8917) `MAKE_ROOM_IN_PLAYER_GANG_FOR_MISSION_PEDS`
- [ ] [`09E0`](src/game/scm_vm.cpp#L11402) `SET_UP_SKIP_FOR_SPECIFIC_VEHICLE`
- [ ] [`09E4`](src/game/scm_vm.cpp#L5990) `SET_AIRCRAFT_CARRIER_SAM_SITE`
- [ ] [`09E6`](src/game/scm_vm.cpp#L11273) `ENABLE_BURGLARY_HOUSES`
- [ ] [`09F5`](src/game/scm_vm.cpp#L10158) `SHUT_ALL_CHARS_UP`
- [ ] [`09F8`](src/game/scm_vm.cpp#L5178) `DO_WEAPON_STUFF_AT_START_OF_2P_GAME`
- [ ] [`0A03`](src/game/scm_vm.cpp#L11245) `IS_GANG_WAR_FIGHTING_GOING_ON`
- [ ] [`0A13`](src/game/scm_vm.cpp#L6943) `MANAGE_ALL_POPULATION`
- [ ] [`0A35`](src/game/scm_vm.cpp#L11403) `SET_UP_SKIP_FOR_VEHICLE_FINISHED_BY_SCRIPT`
- [ ] [`0A3D`](src/game/scm_vm.cpp#L6960) `ACTIVATE_PIMP_CHEAT`
- [ ] [`0A43`](src/game/scm_vm.cpp#L6965) `GET_RID_OF_PLAYER_PROSTITUTE`
- [ ] [`0A46`](src/game/scm_vm.cpp#L11071) `SWITCH_OBJECT_BRAINS`
- [ ] [`0A48`](src/game/scm_vm.cpp#L8118) `ALLOW_PAUSE_IN_WIDESCREEN`
- [ ] [`0A4B`](src/game/scm_vm.cpp#L8115) `IS_PC_USING_JOYPAD`

<a id="bereich-14"></a>
## Shops and menus (17)

- [ ] [`075D`](src/game/scm_vm.cpp#L10826) `LOAD_PRICES`
- [ ] [`075E`](src/game/scm_vm.cpp#L10854) `LOAD_SHOP`
- [ ] [`0760`](src/game/scm_vm.cpp#L10876) `GET_ITEM_IN_SHOP`
- [ ] [`0783`](src/game/scm_vm.cpp#L10895) `GET_SHOPPING_EXTRA_INFO`
- [ ] [`0790`](src/game/scm_vm.cpp#L10894) `BUY_ITEM`
- [ ] [`08C8`](src/game/scm_vm.cpp#L10835) `ADD_PRICE_MODIFIER`
- [ ] [`08D4`](src/game/scm_vm.cpp#L10916) `CREATE_MENU`
- [ ] [`08D6`](src/game/scm_vm.cpp#L10981) `SET_MENU_COLUMN_ORIENTATION`
- [ ] [`08D8`](src/game/scm_vm.cpp#L10937) `GET_MENU_ITEM_ACCEPTED`
- [ ] [`08DB`](src/game/scm_vm.cpp#L10945) `SET_MENU_COLUMN`
- [ ] [`08EE`](src/game/scm_vm.cpp#L10964) `SET_MENU_ITEM_WITH_NUMBER`
- [ ] [`08EF`](src/game/scm_vm.cpp#L10964) `SET_MENU_ITEM_WITH_2_NUMBERS`
- [ ] [`0942`](src/game/scm_vm.cpp#L10883) `HAS_PLAYER_BOUGHT_ITEM`
- [ ] [`0964`](src/game/scm_vm.cpp#L10916) `CREATE_MENU_GRID`
- [ ] [`09DB`](src/game/scm_vm.cpp#L10981) `SET_MENU_COLUMN_WIDTH`
- [ ] [`0A22`](src/game/scm_vm.cpp#L10983) `CHANGE_CAR_COLOUR_FROM_MENU`
- [ ] [`0A23`](src/game/scm_vm.cpp#L10982) `HIGHLIGHT_MENU_ITEM`

<a id="bereich-15"></a>
## Math (1)

- [ ] [`05A5`](src/game/scm_vm.cpp#L5107) `DO_2D_RECTANGLES_COLLIDE`
