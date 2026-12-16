# Partially implemented SCM opcodes

The SCM VM has **533 known partial implementations**, including placeholder handlers. This checklist covers every stock opcode that [scm_coverage.mjs](tools/scm_coverage.mjs) marks as `known-partial`. Opcode names come from Sanny Builder 1.70 ([sa.json](sa.json)).

Each opcode ID links to its handler in the VM. An unchecked box means the implementation still needs work or verification. Every functional stock opcode has a dedicated handler. The [coverage overview](GAMEPLAY-TODO.md) lists partial implementations separately from the other handlers.

## Completed zone queries

- [x] `0154` IS_CHAR_IN_ZONE
- [x] `0583` IS_PLAYER_IN_INFO_ZONE
- [x] `0843` GET_NAME_OF_ZONE
- [x] `08F1` GET_NAME_OF_INFO_ZONE

## Completed vehicle model queries

- [x] `081F` IS_THIS_MODEL_A_PLANE
- [x] `0820` IS_THIS_MODEL_A_HELI
- [x] [`09B2`](src/game/scm_vm.cpp#L8960) GET_RANDOM_CAR_MODEL_IN_MEMORY
- [x] `0A01` IS_THIS_MODEL_A_CAR

## Completed model streaming commands

- [x] [`0247`](src/game/scm_vm.cpp#L8994) REQUEST_MODEL
- [x] [`0248`](src/game/scm_vm.cpp#L8999) HAS_MODEL_LOADED
- [x] [`0249`](src/game/scm_vm.cpp#L9005) MARK_MODEL_AS_NO_LONGER_NEEDED
- [x] [`038B`](src/game/scm_vm.cpp#L9010) LOAD_ALL_MODELS_NOW
- [x] [`0488`](src/game/scm_vm.cpp#L8972) IS_MODEL_AVAILABLE
- [x] [`07DE`](src/game/scm_vm.cpp#L8971) IS_MODEL_IN_CDIMAGE

## Completed scene streaming commands

- [x] [`03AF`](src/game/scm_vm.cpp#L6270) SWITCH_STREAMING
- [x] [`03CB`](src/game/scm_vm.cpp#L9022) LOAD_SCENE
- [x] [`04E4`](src/game/scm_vm.cpp#L9016) REQUEST_COLLISION
- [x] [`0A0B`](src/game/scm_vm.cpp#L9023) LOAD_SCENE_IN_DIRECTION

## Completed collision loading commands

- [x] [`04F0`](src/game/scm_vm.cpp#L7622) IS_CHAR_WAITING_FOR_WORLD_COLLISION
- [x] [`04F1`](src/game/scm_vm.cpp#L7623) IS_CAR_WAITING_FOR_WORLD_COLLISION
- [x] [`0574`](src/game/scm_vm.cpp#L7629) FREEZE_CAR_POSITION_AND_DONT_LOAD_COLLISION
- [x] [`0575`](src/game/scm_vm.cpp#L7631) FREEZE_CHAR_POSITION_AND_DONT_LOAD_COLLISION
- [x] [`0587`](src/game/scm_vm.cpp#L7630) SET_LOAD_COLLISION_FOR_CAR_FLAG
- [x] [`0588`](src/game/scm_vm.cpp#L7632) SET_LOAD_COLLISION_FOR_CHAR_FLAG

## Completed coordinate commands

- [x] [`0972`](src/game/scm_vm.cpp#L6037) SET_CHAR_COORDINATES_NO_OFFSET
- [x] [`088C`](src/game/scm_vm.cpp#L8476) SET_CAR_COORDINATES_NO_OFFSET

## Completed area commands

- [x] [`0860`](src/game/scm_vm.cpp#L8839) `SET_CHAR_AREA_VISIBLE`
- [x] [`0840`](src/game/scm_vm.cpp#L6111) `SET_VEHICLE_AREA_VISIBLE`

## Completed entry and exit commands

- [x] [`08AD`](src/game/scm_vm.cpp#L8849) `SET_CHAR_HAS_USED_ENTRY_EXIT`
- [x] [`094C`](src/game/scm_vm.cpp#L8855) `GET_POSITION_OF_ENTRY_EXIT_CHAR_USED`
- [x] [`08DC`](src/game/scm_vm.cpp#L12007) `SET_BLIP_ENTRY_EXIT`
- [x] [`0864`](src/game/scm_vm.cpp#L9103) `ENABLE_ENTRY_EXIT_PLAYER_GROUP_WARPING`
- [x] [`098E`](src/game/scm_vm.cpp#L8873) `SET_NAMED_ENTRY_EXIT_FLAG`
- [x] [`09B4`](src/game/scm_vm.cpp#L8881) `SET_CLOSEST_ENTRY_EXIT_FLAG`

## Completed contact queries

- [x] [`0547`](src/game/scm_vm.cpp#L9363) `IS_CHAR_TOUCHING_VEHICLE`
- [x] [`0A1B`](src/game/scm_vm.cpp#L5944) `IS_CHAR_TOUCHING_CHAR`
- [x] [`095D`](src/game/scm_vm.cpp#L6214) `IS_CHAR_STUCK_UNDER_CAR`
- [x] [`09CB`](src/game/scm_vm.cpp#L7472) `IS_CAR_TOUCHING_CAR`
- [x] [`0897`](src/game/scm_vm.cpp#L9564) `IS_VEHICLE_TOUCHING_OBJECT`
- [x] [`0179`](src/game/scm_vm.cpp#L9564) `IS_CHAR_TOUCHING_OBJECT`
- [x] [`023B`](src/game/scm_vm.cpp#L9564) `IS_CHAR_TOUCHING_OBJECT_ON_FOOT`

## Completed movement commands

- [x] [`05D3`](src/game/scm_vm.cpp#L7974) `TASK_GO_STRAIGHT_TO_COORD`
- [x] [`05F5`](src/game/scm_vm.cpp#L7974) `TASK_FOLLOW_PATH_NODES_TO_COORD`
- [x] [`0639`](src/game/scm_vm.cpp#L7976) `TASK_TURN_CHAR_TO_FACE_CHAR`
- [x] [`06BA`](src/game/scm_vm.cpp#L7976) `TASK_TURN_CHAR_TO_FACE_COORD`
- [x] [`0A2E`](src/game/scm_vm.cpp#L8017) `TASK_FOLLOW_PATH_NODES_TO_COORD_WITH_RADIUS`

## Completed vehicle driving commands

- [x] [`00A7`](src/game/scm_vm.cpp#L7508) `CAR_GOTO_COORDINATES`
- [x] [`00A8`](src/game/scm_vm.cpp#L7555) `CAR_WANDER_RANDOMLY`
- [x] [`02C2`](src/game/scm_vm.cpp#L7508) `CAR_GOTO_COORDINATES_ACCURATE`
- [x] [`05D1`](src/game/scm_vm.cpp#L7973) `TASK_CAR_DRIVE_TO_COORD`
- [x] [`05D2`](src/game/scm_vm.cpp#L7964) `TASK_CAR_DRIVE_WANDER`
- [x] [`0704`](src/game/scm_vm.cpp#L7468) `CAR_GOTO_COORDINATES_RACING`
- [x] [`07E7`](src/game/scm_vm.cpp#L8079) `TASK_DRIVE_POINT_ROUTE_ADVANCED`

## Vehicle pursuit and formation handlers

00AF and 06E1 dispatch the named mission IDs 0–68. The DS uses local
roads and existing flight and boat controllers. Verify each mission
against its script before assuming PC parity. Parking uses final heading
alignment. Boat encounters and aerial combat use simplified behaviours.
A coordinate or recording mission needs an existing destination or track
unless a target vehicle supplies the destination.

- [x] [`00AF`](src/game/scm_vm.cpp#L6276) `SET_CAR_MISSION`
- [x] [`05F1`](src/game/scm_vm.cpp#L7546) `SET_CAR_ESCORT_CAR_LEFT`
- [x] [`05F2`](src/game/scm_vm.cpp#L7547) `SET_CAR_ESCORT_CAR_RIGHT`
- [x] [`05F3`](src/game/scm_vm.cpp#L7548) `SET_CAR_ESCORT_CAR_REAR`
- [x] [`05F4`](src/game/scm_vm.cpp#L7549) `SET_CAR_ESCORT_CAR_FRONT`
- [x] [`06E1`](src/game/scm_vm.cpp#L7963) `TASK_CAR_MISSION`
- [x] [`07F8`](src/game/scm_vm.cpp#L7469) `SET_CAR_FOLLOW_CAR`
- [x] [`0987`](src/game/scm_vm.cpp#L7470) `GET_CAR_BLOCKING_CAR`

## Driving policy and recovery handlers

- [x] [`00AD`](src/game/scm_vm.cpp#L6153) `SET_CAR_CRUISE_SPEED`
- [x] [`0428`](src/game/scm_vm.cpp#L6136) `SET_CAR_AVOID_LEVEL_TRANSITIONS`
- [x] [`0466`](src/game/scm_vm.cpp#L6138) `SET_CAR_STAY_IN_FAST_LANE`
- [x] [`0477`](src/game/scm_vm.cpp#L7467) `SET_CAR_TEMP_ACTION`
- [x] [`04BD`](src/game/scm_vm.cpp#L6277) `MARK_CAR_AS_CONVOY_CAR`
- [x] [`04E0`](src/game/scm_vm.cpp#L6112) `SET_CAR_STRAIGHT_LINE_DISTANCE`
- [x] [`06C7`](src/game/scm_vm.cpp#L8007) `TASK_CAR_TEMP_ACTION`
- [x] [`0714`](src/game/scm_vm.cpp#L6139) `SET_CAR_STAY_IN_SLOW_LANE`
- [x] [`072F`](src/game/scm_vm.cpp#L9369) `ADD_STUCK_CAR_CHECK_WITH_WARP`
- [x] [`073B`](src/game/scm_vm.cpp#L6140) `SET_CAR_CAN_GO_AGAINST_TRAFFIC`

## Frequently used mission commands

The regression suite covers all 15 commands. Profile rules currently
cover six event types. The task pool keeps vacant status 3 internal.
Animation requests share four slots and time out after two seconds.
Mission banks use the DS sound cache and missing audio allows progress.

- [x] [`0618`](src/game/scm_vm.cpp#L10117) `PERFORM_SEQUENCE_TASK`
- [x] [`040D`](src/game/scm_vm.cpp#L10440) `CLEAR_MISSION_AUDIO`
- [x] [`0605`](src/game/scm_vm.cpp#L10180) `TASK_PLAY_ANIM`
- [x] [`015F`](src/game/scm_vm.cpp#L11683) `SET_FIXED_CAMERA_POSITION`
- [x] [`0395`](src/game/scm_vm.cpp#L11390) `CLEAR_AREA`
- [x] [`0160`](src/game/scm_vm.cpp#L11703) `POINT_CAMERA_AT_POINT`
- [x] [`03D0`](src/game/scm_vm.cpp#L10437) `HAS_MISSION_AUDIO_LOADED`
- [x] [`02E2`](src/game/scm_vm.cpp#L7834) `SET_CHAR_ACCURACY`
- [x] [`03D1`](src/game/scm_vm.cpp#L10438) `PLAY_MISSION_AUDIO`
- [x] [`03D5`](src/game/scm_vm.cpp#L10624) `CLEAR_THIS_PRINT`
- [x] [`018B`](src/game/scm_vm.cpp#L12027) `CHANGE_BLIP_DISPLAY`
- [x] [`0812`](src/game/scm_vm.cpp#L10181) `TASK_PLAY_ANIM_NON_INTERRUPTABLE`
- [x] [`060B`](src/game/scm_vm.cpp#L11558) `SET_CHAR_DECISION_MAKER`
- [x] [`062E`](src/game/scm_vm.cpp#L10251) `GET_SCRIPT_TASK_STATUS`
- [x] [`03CF`](src/game/scm_vm.cpp#L10436) `LOAD_MISSION_AUDIO`

## Mission audio, actor behaviour and text

Mission sample completion includes replays. A stay request survives actor
streaming. Animation queries include visible locomotion and facial clips.
Player-only damage also filters unattributed damage before armour loss.
The bottom screen supports up to 16 script text lines per tick.

- [x] [`03D2`](src/game/scm_vm.cpp#L10439) `HAS_MISSION_AUDIO_FINISHED`
- [x] [`0638`](src/game/scm_vm.cpp#L7975) `TASK_STAY_IN_SAME_PLACE`
- [x] [`0611`](src/game/scm_vm.cpp#L10231) `IS_CHAR_PLAYING_ANIM`
- [x] [`02A9`](src/game/scm_vm.cpp#L6810) `SET_CHAR_ONLY_DAMAGED_BY_PLAYER`
- [x] [`033E`](src/game/scm_vm.cpp#L10551) `DISPLAY_TEXT`

## Point routes, mission sound events and speech

Point routes store eight positions without patrol labels. Mission events
use two shared effect slots and one ambience stream. Stereo pairs and
layered impacts use a single sample. The speech reservation blocks
ambient speech while allowing scripted dialogue.

- [x] [`05D7`](src/game/scm_vm.cpp#L8062) `EXTEND_ROUTE`
- [x] [`097A`](src/game/scm_vm.cpp#L10370) `REPORT_MISSION_AUDIO_EVENT_AT_POSITION`
- [x] [`0A09`](src/game/scm_vm.cpp#L10339) `SHUT_CHAR_UP_FOR_SCRIPTED_SPEECH`

## Free roam parking, shoppers and voice contexts

CARPARK1 supplies per-deck parking requests. Map attractor queries check
arrival and live object state. A nearby pedestrian can visit an idle shop
and gives way when the player approaches.

Three related handlers still need work. Static object brains (0929) run
only for validated map scripts. FOODBRAINS now registers its cashier with
061D, but the fifth argument is still undocumented. Speech (0947) covers
ten more shop voices and dealer greetings. Other voices remain unmapped.

- [x] [`03C5`](src/game/scm_vm.cpp#L8190) `CREATE_RANDOM_CAR_FOR_CAR_PARK`
- [x] [`09C5`](src/game/scm_vm.cpp#L11229) `IS_CHAR_USING_MAP_ATTRACTOR`

## Bike stunts

Bicycles and motorcycles support wheelies and stoppies. The VM checks
grounded axles, pitch and forward travel. Each category retains the latest
duration and distance. A short HUD timer leaves the result visible on landing.

- [x] [`04FC`](src/game/scm_vm.cpp#L6892) `GET_WHEELIE_STATS`
- [x] [`07F1`](src/game/scm_vm.cpp#L6893) `IS_PLAYER_PERFORMING_WHEELIE`
- [x] [`07F2`](src/game/scm_vm.cpp#L6894) `IS_PLAYER_PERFORMING_STOPPIE`

## Mission sprites

Sprite loads warm the texture cache before the first draw. One-shot draws
can wait for an upload or a skipped frame. VIDPOK uses slot 65 for BACKCYAN.

- [x] [`038F`](src/game/scm_vm.cpp#L8888) `LOAD_SPRITE`
- [x] [`038D`](src/game/scm_vm.cpp#L8932) `DRAW_SPRITE`

## Friendly blips and character proofs

Friendly threat markers switch from red to blue without replacing custom
colours. Character proofs filter bullet, fire, explosion, collision and
melee damage independently for the player and script actors.

- [x] [`07E0`](src/game/scm_vm.cpp#L9249) `SET_BLIP_AS_FRIENDLY`
- [x] [`02AB`](src/game/scm_vm.cpp#L6808) `SET_CHAR_PROOFS`

## Licence plates (completed DS dummies)

The DS handlers consume the script operands and intentionally skip custom
plate text and designs. 09E2 still creates the parked vehicle generator.

- [x] [`0674`](src/game/scm_vm.cpp#L6573) `CUSTOM_PLATE_FOR_NEXT_CAR`
- [x] [`0771`](src/game/scm_vm.cpp#L6489) `CUSTOM_PLATE_DESIGN_FOR_NEXT_CAR`
- [x] [`09E2`](src/game/scm_vm.cpp#L10061) `CREATE_CAR_GENERATOR_WITH_PLATE`

## Vehicle locks and driver creation

Door locks control normal entry, exit and side-door damage. Driver creation checks reservations before spawning an actor and returns zero if the seat cannot be assigned.

- [x] [`020A`](src/game/scm_vm.cpp#L8706) `LOCK_CAR_DOORS`
- [x] [`0129`](src/game/scm_vm.cpp#L7386) `CREATE_CHAR_INSIDE_CAR`

## NPC crouching and relationships

Crouching preserves movement and primary tasks. Individual relationship changes refresh the actor's threat scan and can end hostility toward a former target without cancelling explicit orders.

- [x] [`04EB`](src/game/scm_vm.cpp#L7945) `TASK_TOGGLE_DUCK`
- [x] [`077A`](src/game/scm_vm.cpp#L9192) `SET_CHAR_RELATIONSHIP`

## Recorded vehicle playback

Recording requests share the archive scan and retry temporary allocation failures. A start issued during loading waits for the requested recording. Direct playback restores steering, throttle, brakes and handbrake state.

- [x] [`07C0`](src/game/scm_vm.cpp#L8398) `REQUEST_CAR_RECORDING`
- [x] [`05EB`](src/game/scm_vm.cpp#L8421) `START_PLAYBACK_RECORDED_CAR`

## Vehicle position freeze

Frozen vehicles block moving cars and still receive impact damage. The freeze is independent of collision loading and playback pause. Scripts can reposition a frozen car and release it without accumulated impulses.

- [x] [`0519`](src/game/scm_vm.cpp#L8426) `FREEZE_CAR_POSITION`

## Animation phase and HUD text scale

Animation queries cover scripted layers and visible base motion. Text measurement and rendering share independent horizontal and vertical scales, with a one-screen limit per glyph.

- [x] [`0613`](src/game/scm_vm.cpp#L10233) `GET_CHAR_ANIM_CURRENT_TIME`
- [x] [`033F`](src/game/scm_vm.cpp#L10523) `SET_TEXT_SCALE`

## Vehicle protection, traffic density and radar scale

- [x] [`02AC`](src/game/scm_vm.cpp#L6809) `SET_CAR_PROOFS`
- [x] [`01EB`](src/game/scm_vm.cpp#L6786) `SET_CAR_DENSITY_MULTIPLIER`
- [x] [`0168`](src/game/scm_vm.cpp#L12025) `CHANGE_BLIP_SCALE`

## NPC pauses, health, damage sources and population

- [x] [`05B9`](src/game/scm_vm.cpp#L7968) `TASK_PAUSE`
- [x] [`08AF`](src/game/scm_vm.cpp#L9258) `SET_CHAR_MAX_HEALTH`
- [x] [`051A`](src/game/scm_vm.cpp#L9344) `HAS_CHAR_BEEN_DAMAGED_BY_CHAR`
- [x] [`03DE`](src/game/scm_vm.cpp#L6787) `SET_PED_DENSITY_MULTIPLIER`

## Object lifetime, collision, routes and driver seats

- [x] [`01C4`](src/game/scm_vm.cpp#L9921) `MARK_OBJECT_AS_NO_LONGER_NEEDED`
- [x] [`034F`](src/game/scm_vm.cpp#L6078) `REMOVE_CHAR_ELEGANTLY`
- [x] [`0382`](src/game/scm_vm.cpp#L9988) `SET_OBJECT_COLLISION`
- [x] [`05D6`](src/game/scm_vm.cpp#L8057) `FLUSH_ROUTE`
- [x] [`036A`](src/game/scm_vm.cpp#L8260) `WARP_CHAR_INTO_CAR`

## NPC movement, gaze and vehicle exits

- [x] [`05BF`](src/game/scm_vm.cpp#L7941) `TASK_LOOK_AT_CHAR`
- [x] [`0633`](src/game/scm_vm.cpp#L8012) `TASK_LEAVE_ANY_CAR`
- [x] [`04D7`](src/game/scm_vm.cpp#L7633) `FREEZE_CHAR_POSITION`
- [x] [`0350`](src/game/scm_vm.cpp#L6134) `SET_CHAR_STAY_IN_SAME_PLACE`
- [x] [`05BA`](src/game/scm_vm.cpp#L7968) `TASK_STAND_STILL`

## Pedestrian escape tasks

- [x] [`05DA`](src/game/scm_vm.cpp#L8009) `TASK_FLEE_POINT`
- [x] [`05DB`](src/game/scm_vm.cpp#L8010) `TASK_FLEE_CHAR`
- [x] [`05DC`](src/game/scm_vm.cpp#L8011) `TASK_SMART_FLEE_POINT`
- [x] [`05DD`](src/game/scm_vm.cpp#L7966) `TASK_SMART_FLEE_CHAR`
- [x] [`0751`](src/game/scm_vm.cpp#L8013) `TASK_FLEE_CHAR_ANY_MEANS`

## Vehicle entry, seat changes and exits

- [x] [`05CB`](src/game/scm_vm.cpp#L7972) `TASK_ENTER_CAR_AS_DRIVER`
- [x] [`05CF`](src/game/scm_vm.cpp#L7969) `TASK_LEAVE_CAR_AND_FLEE`
- [x] [`0622`](src/game/scm_vm.cpp#L7967) `TASK_LEAVE_CAR_IMMEDIATELY`
- [x] [`0676`](src/game/scm_vm.cpp#L7970) `TASK_SHUFFLE_TO_NEXT_CAR_SEAT`
- [x] [`068B`](src/game/scm_vm.cpp#L7434) `TASK_EVERYONE_LEAVE_CAR`

## Pedestrian interactions and sight

- [x] [`05DE`](src/game/scm_vm.cpp#L7975) `TASK_WANDER_STANDARD`
- [x] [`0677`](src/game/scm_vm.cpp#L7942) `TASK_CHAT_WITH_CHAR`
- [x] [`0823`](src/game/scm_vm.cpp#L8006) `TASK_GREET_PARTNER`
- [x] [`0364`](src/game/scm_vm.cpp#L8661) `HAS_CHAR_SPOTTED_CHAR`
- [x] [`09ED`](src/game/scm_vm.cpp#L8662) `HAS_CHAR_SPOTTED_CHAR_IN_FRONT`

## Pedestrian decisions, alerts and event priority

- [x] [`060A`](src/game/scm_vm.cpp#L11514) `LOAD_CHAR_DECISION_MAKER`
- [x] [`0708`](src/game/scm_vm.cpp#L11480) `CLEAR_CHAR_DECISION_MAKER_EVENT_RESPONSE`
- [x] [`0709`](src/game/scm_vm.cpp#L11481) `ADD_CHAR_DECISION_MAKER_EVENT_RESPONSE`
- [x] [`074E`](src/game/scm_vm.cpp#L7822) `SET_INFORM_RESPECTED_FRIENDS`
- [x] [`074F`](src/game/scm_vm.cpp#L11204) `IS_CHAR_RESPONDING_TO_EVENT`
- [x] [`080E`](src/game/scm_vm.cpp#L11205) `GET_CHAR_HIGHEST_PRIORITY_EVENT`

## Vehicle damage, attribution and visible panels

- [x] [`02AA`](src/game/scm_vm.cpp#L6811) `SET_CAR_ONLY_DAMAGED_BY_PLAYER`
- [x] [`031E`](src/game/scm_vm.cpp#L9332) `HAS_CAR_BEEN_DAMAGED_BY_WEAPON`
- [x] [`03F5`](src/game/scm_vm.cpp#L6812) `SET_CAR_CAN_BE_DAMAGED`
- [x] [`051C`](src/game/scm_vm.cpp#L9346) `HAS_CAR_BEEN_DAMAGED_BY_CHAR`
- [x] [`0852`](src/game/scm_vm.cpp#L9253) `SET_CAR_CAN_BE_VISIBLY_DAMAGED`

## Police set pieces

- [x] [`04F8`](src/game/scm_vm.cpp#L11344) `ADD_SET_PIECE`

## Ambient crime and arrests

- [x] [`09D2`](src/game/scm_vm.cpp#L9262) `ENABLE_AMBIENT_CRIME`
- [x] [`09B6`](src/game/scm_vm.cpp#L7828) `SET_CHAR_WANTED_BY_POLICE`
- [x] [`06E4`](src/game/scm_vm.cpp#L7977) `TASK_CHAR_ARREST_CHAR`
- [x] [`0741`](src/game/scm_vm.cpp#L6948) `HAS_CHAR_BEEN_ARRESTED`
- [x] [`01F7`](src/game/scm_vm.cpp#L6953) `SET_POLICE_IGNORE_PLAYER`

## Roadblocks and emergency services

- [x] [`04C0`](src/game/scm_vm.cpp#L6296) `CREATE_SCRIPT_ROADBLOCK`
- [x] [`072C`](src/game/scm_vm.cpp#L6291) `SWITCH_COPS_ON_BIKES`
- [x] [`0397`](src/game/scm_vm.cpp#L8694) `SWITCH_CAR_SIREN`
- [x] [`085A`](src/game/scm_vm.cpp#L6204) `CREATE_EMERGENCY_SERVICES_CAR`
- [x] [`06D0`](src/game/scm_vm.cpp#L6238) `SWITCH_EMERGENCY_SERVICES`

## Gang wars and territory

- [x] [`0879`](src/game/scm_vm.cpp#L11444) `SET_GANG_WARS_ACTIVE`
- [x] [`087A`](src/game/scm_vm.cpp#L11419) `IS_GANG_WAR_GOING_ON`
- [x] [`0A03`](src/game/scm_vm.cpp#L11420) `IS_GANG_WAR_FIGHTING_GOING_ON`
- [x] [`08E2`](src/game/scm_vm.cpp#L8798) `GET_TERRITORY_UNDER_CONTROL_PERCENTAGE`
- [x] [`08A3`](src/game/scm_vm.cpp#L11445) `CAN_TRIGGER_GANG_WAR_WHEN_ON_A_MISSION`
- [x] [`090C`](src/game/scm_vm.cpp#L11425) `SET_SPECIFIC_ZONE_TO_TRIGGER_GANG_WAR`

## Destructible scenery and object contacts

- [x] [`0716`](src/game/scm_vm.cpp#L10031) `IS_CLOSEST_OBJECT_OF_TYPE_SMASHED_OR_DAMAGED`
- [x] [`07F0`](src/game/scm_vm.cpp#L10030) `HAS_OBJECT_OF_TYPE_BEEN_SMASHED`
- [x] [`0723`](src/game/scm_vm.cpp#L9438) `BREAK_OBJECT`
- [x] [`07F7`](src/game/scm_vm.cpp#L9986) `SET_OBJECT_COLLISION_DAMAGE_EFFECT`
- [x] [`04DA`](src/game/scm_vm.cpp#L10023) `HAS_OBJECT_COLLIDED_WITH_ANYTHING`

## Dynamic object physics

- [x] [`0381`](src/game/scm_vm.cpp#L9944) `SET_OBJECT_VELOCITY`
- [x] [`038C`](src/game/scm_vm.cpp#L9946) `ADD_TO_OBJECT_VELOCITY`
- [x] [`0392`](src/game/scm_vm.cpp#L9984) `SET_OBJECT_DYNAMIC`
- [x] [`05A1`](src/game/scm_vm.cpp#L9611) `ADD_TO_OBJECT_ROTATION_VELOCITY`
- [x] [`05A2`](src/game/scm_vm.cpp#L9611) `SET_OBJECT_ROTATION_VELOCITY`

## Lowrider hydraulics, traction and skidmarks

- [x] [`07FF`](src/game/scm_vm.cpp#L6313) `SET_CAR_HYDRAULICS`
- [x] [`07F5`](src/game/scm_vm.cpp#L6312) `CONTROL_CAR_HYDRAULICS`
- [x] [`0803`](src/game/scm_vm.cpp#L6314) `DOES_CAR_HAVE_HYDRAULICS`
- [x] [`09FE`](src/game/scm_vm.cpp#L6318) `RESET_VEHICLE_HYDRAULICS`
- [x] [`0423`](src/game/scm_vm.cpp#L7543) `SET_CAR_TRACTION`
- [x] [`07EE`](src/game/scm_vm.cpp#L6311) `SET_CAR_ALWAYS_CREATE_SKIDS`

## Vehicle rotation, impulses and airborne checks

- [x] [`01F3`](src/game/scm_vm.cpp#L9721) `IS_CAR_IN_AIR_PROPER`
- [x] [`020D`](src/game/scm_vm.cpp#L8240) `IS_CAR_UPRIGHT`
- [x] [`06BE`](src/game/scm_vm.cpp#L8517) `GET_CAR_ROLL`
- [x] [`0731`](src/game/scm_vm.cpp#L8518) `SET_CAR_ROLL`
- [x] [`077D`](src/game/scm_vm.cpp#L8519) `GET_CAR_PITCH`
- [x] [`07D5`](src/game/scm_vm.cpp#L7499) `APPLY_FORCE_TO_CAR`
- [x] [`07DA`](src/game/scm_vm.cpp#L8494) `ADD_TO_CAR_ROTATION_VELOCITY`
- [x] [`07DB`](src/game/scm_vm.cpp#L8495) `SET_CAR_ROTATION_VELOCITY`

## Mission trains, stations and derailments

- [x] [`06D8`](src/game/scm_vm.cpp#L6637) `CREATE_MISSION_TRAIN`
- [x] [`06DC`](src/game/scm_vm.cpp#L6649) `SET_TRAIN_SPEED`
- [x] [`06DD`](src/game/scm_vm.cpp#L6650) `SET_TRAIN_CRUISE_SPEED`
- [x] [`06DE`](src/game/scm_vm.cpp#L6594) `GET_TRAIN_CABOOSE`
- [x] [`078A`](src/game/scm_vm.cpp#L6498) `GET_TRAIN_CARRIAGE`
- [x] [`07C7`](src/game/scm_vm.cpp#L6643) `SET_MISSION_TRAIN_COORDINATES`
- [x] [`0981`](src/game/scm_vm.cpp#L6595) `HAS_TRAIN_DERAILED`
- [x] [`09CF`](src/game/scm_vm.cpp#L6629) `SET_TRAIN_FORCED_TO_SLOW_DOWN`
- [x] [`0A06`](src/game/scm_vm.cpp#L6597) `IS_NEXT_STATION_ALLOWED`
- [x] [`0A07`](src/game/scm_vm.cpp#L6598) `SKIP_TO_NEXT_ALLOWED_STATION`

## Police helicopters and scripted flight

- [x] [`096A`](src/game/scm_vm.cpp#L11460) `SWITCH_POLICE_HELIS`
- [x] [`0727`](src/game/scm_vm.cpp#L6570) `POLICE_HELI_CHASE_ENTITY`
- [x] [`0726`](src/game/scm_vm.cpp#L6571) `HELI_FOLLOW_ENTITY`
- [x] [`0780`](src/game/scm_vm.cpp#L9759) `HELI_KEEP_ENTITY_IN_VIEW`
- [x] [`04A2`](src/game/scm_vm.cpp#L6569) `HELI_GOTO_COORDS`
- [x] [`04D0`](src/game/scm_vm.cpp#L9748) `SET_HELI_ORIENTATION`
- [x] [`04D1`](src/game/scm_vm.cpp#L9749) `CLEAR_HELI_ORIENTATION`
- [x] [`04DF`](src/game/scm_vm.cpp#L9750) `SET_HELI_STABILISER`
- [x] [`0853`](src/game/scm_vm.cpp#L9751) `SET_HELI_REACHED_TARGET_DISTANCE`
- [x] [`0743`](src/game/scm_vm.cpp#L9758) `HELI_LAND_AT_COORDS`
- [x] [`0564`](src/game/scm_vm.cpp#L9742) `MAKE_HELI_COME_CRASHING_DOWN`
- [x] [`07BB`](src/game/scm_vm.cpp#L9747) `ACTIVATE_HELI_SPEED_CHEAT`

## Winches, lifting equipment and towing

- [x] [`0788`](src/game/scm_vm.cpp#L9784) `ATTACH_WINCH_TO_HELI`
- [x] [`078B`](src/game/scm_vm.cpp#L9784) `GRAB_ENTITY_ON_WINCH`
- [x] [`0796`](src/game/scm_vm.cpp#L9785) `GET_ROPE_HEIGHT_FOR_OBJECT`
- [x] [`0797`](src/game/scm_vm.cpp#L9785) `SET_ROPE_HEIGHT_FOR_OBJECT`
- [x] [`0798`](src/game/scm_vm.cpp#L9785) `GRAB_ENTITY_ON_ROPE_FOR_OBJECT`
- [x] [`08A5`](src/game/scm_vm.cpp#L9779) `WINCH_CAN_PICK_VEHICLE_UP`
- [x] [`0916`](src/game/scm_vm.cpp#L9779) `WINCH_CAN_PICK_OBJECT_UP`
- [x] [`0683`](src/game/scm_vm.cpp#L9907) `ATTACH_CAR_TO_CAR`
- [x] [`0684`](src/game/scm_vm.cpp#L9921) `DETACH_CAR`
- [x] [`0893`](src/game/scm_vm.cpp#L9927) `ATTACH_TRAILER_TO_CAB`
- [x] [`08A4`](src/game/scm_vm.cpp#L6617) `CONTROL_MOVABLE_VEHICLE_PART`
- [x] [`098D`](src/game/scm_vm.cpp#L6638) `GET_CAR_MOVING_COMPONENT_OFFSET`

## Swimming, water contact and boat control

- [x] [`04AD`](src/game/scm_vm.cpp#L5984) `IS_CHAR_IN_WATER`
- [x] [`0965`](src/game/scm_vm.cpp#L5985) `IS_CHAR_SWIMMING`
- [x] [`0966`](src/game/scm_vm.cpp#L6068) `GET_CHAR_SWIM_STATE`
- [x] [`0A28`](src/game/scm_vm.cpp#L5506) `SET_SWIM_SPEED`
- [x] [`07E1`](src/game/scm_vm.cpp#L2029) `TASK_SWIM_TO_COORD`
- [x] [`04D8`](src/game/scm_vm.cpp#L6921) `SET_CHAR_DROWNS_IN_WATER`
- [x] [`02BF`](src/game/scm_vm.cpp#L9525) `IS_CAR_IN_WATER`
- [x] [`039C`](src/game/scm_vm.cpp#L6922) `SET_CAR_WATERTIGHT`
- [x] [`02D3`](src/game/scm_vm.cpp#L6733) `BOAT_GOTO_COORDS`
- [x] [`02DB`](src/game/scm_vm.cpp#L6739) `SET_BOAT_CRUISE_SPEED`
- [x] [`0323`](src/game/scm_vm.cpp#L6740) `ANCHOR_BOAT`

## Fixed-wing flight and landing gear

- [x] [`04D2`](src/game/scm_vm.cpp#L6635) `PLANE_GOTO_COORDS`
- [x] [`070F`](src/game/scm_vm.cpp#L6636) `PLANE_FLY_IN_DIRECTION`
- [x] [`0710`](src/game/scm_vm.cpp#L6637) `PLANE_FOLLOW_ENTITY`
- [x] [`0742`](src/game/scm_vm.cpp#L6660) `SET_PLANE_THROTTLE`
- [x] [`0745`](src/game/scm_vm.cpp#L6679) `PLANE_STARTS_IN_AIR`
- [x] [`08E6`](src/game/scm_vm.cpp#L6627) `SET_PLANE_UNDERCARRIAGE_UP`
- [x] [`091F`](src/game/scm_vm.cpp#L6680) `GET_PLANE_UNDERCARRIAGE_POSITION`

## Garage doors, mission deliveries and resprays

- [x] [`021B`](src/game/scm_vm.cpp#L8725) `SET_TARGET_CAR_FOR_MISSION_GARAGE`
- [x] [`0299`](src/game/scm_vm.cpp#L8726) `ACTIVATE_GARAGE`
- [x] [`02B9`](src/game/scm_vm.cpp#L8727) `DEACTIVATE_GARAGE`
- [x] [`02FA`](src/game/scm_vm.cpp#L8728) `CHANGE_GARAGE_TYPE`
- [x] [`0360`](src/game/scm_vm.cpp#L8729) `OPEN_GARAGE`
- [x] [`0361`](src/game/scm_vm.cpp#L8730) `CLOSE_GARAGE`
- [x] [`03B0`](src/game/scm_vm.cpp#L8731) `IS_GARAGE_OPEN`
- [x] [`03B1`](src/game/scm_vm.cpp#L8732) `IS_GARAGE_CLOSED`
- [x] [`09D4`](src/game/scm_vm.cpp#L7057) `CLEAR_WANTED_LEVEL_IN_GARAGE`

## Vehicle upgrades and paintjobs

- [x] [`06E5`](src/game/scm_vm.cpp#L6521) `GET_AVAILABLE_VEHICLE_MOD`
- [x] [`06E6`](src/game/scm_vm.cpp#L6522) `GET_VEHICLE_MOD_TYPE`
- [x] [`06E7`](src/game/scm_vm.cpp#L6523) `ADD_VEHICLE_MOD`
- [x] [`06E8`](src/game/scm_vm.cpp#L6524) `REMOVE_VEHICLE_MOD`
- [x] [`06E9`](src/game/scm_vm.cpp#L6525) `REQUEST_VEHICLE_MOD`
- [x] [`06EA`](src/game/scm_vm.cpp#L6526) `HAS_VEHICLE_MOD_LOADED`
- [x] [`06EB`](src/game/scm_vm.cpp#L6527) `MARK_VEHICLE_MOD_AS_NO_LONGER_NEEDED`
- [x] [`06ED`](src/game/scm_vm.cpp#L6248) `GIVE_VEHICLE_PAINTJOB`
- [x] [`0988`](src/game/scm_vm.cpp#L6691) `GET_CURRENT_VEHICLE_PAINTJOB`
- [x] [`096B`](src/game/scm_vm.cpp#L6511) `STORE_CAR_MOD_STATE`
- [x] [`096C`](src/game/scm_vm.cpp#L6512) `RESTORE_CAR_MOD_STATE`

## Mod shops and touch menus

- [x] [`075E`](src/game/scm_vm.cpp#L11238) `LOAD_SHOP`
- [x] [`0760`](src/game/scm_vm.cpp#L11252) `GET_ITEM_IN_SHOP`
- [x] [`0783`](src/game/scm_vm.cpp#L11272) `GET_SHOPPING_EXTRA_INFO`
- [x] [`08D4`](src/game/scm_vm.cpp#L11299) `CREATE_MENU`
- [x] [`08D6`](src/game/scm_vm.cpp#L11364) `SET_MENU_COLUMN_ORIENTATION`
- [x] [`08D8`](src/game/scm_vm.cpp#L11320) `GET_MENU_ITEM_ACCEPTED`
- [x] [`08DB`](src/game/scm_vm.cpp#L11328) `SET_MENU_COLUMN`
- [x] [`08EE`](src/game/scm_vm.cpp#L11347) `SET_MENU_ITEM_WITH_NUMBER`
- [x] [`08EF`](src/game/scm_vm.cpp#L11347) `SET_MENU_ITEM_WITH_2_NUMBERS`
- [x] [`0964`](src/game/scm_vm.cpp#L11299) `CREATE_MENU_GRID`
- [x] [`09DB`](src/game/scm_vm.cpp#L11364) `SET_MENU_COLUMN_WIDTH`
- [x] [`0A22`](src/game/scm_vm.cpp#L11366) `CHANGE_CAR_COLOUR_FROM_MENU`
- [x] [`0A23`](src/game/scm_vm.cpp#L11365) `HIGHLIGHT_MENU_ITEM`

## Gang recruitment and group orders

- [x] [`07B4`](src/game/scm_vm.cpp#L9340) `SET_PLAYER_GROUP_RECRUITMENT`
- [x] [`0956`](src/game/scm_vm.cpp#L9299) `FIND_MAX_NUMBER_OF_GROUP_MEMBERS`
- [x] [`08F4`](src/game/scm_vm.cpp#L9344) `SET_SCRIPT_LIMIT_TO_GANG_SIZE`
- [x] [`046D`](src/game/scm_vm.cpp#L9249) `GET_NUMBER_OF_FOLLOWERS`
- [x] [`07CB`](src/game/scm_vm.cpp#L9334) `LISTEN_TO_PLAYER_GROUP_COMMANDS`
- [x] [`0940`](src/game/scm_vm.cpp#L9322) `SET_GROUP_FOLLOW_STATUS`
- [x] [`0A20`](src/game/scm_vm.cpp#L9328) `SET_PLAYER_GROUP_TO_FOLLOW_ALWAYS`
- [x] [`0A31`](src/game/scm_vm.cpp#L9329) `SET_PLAYER_GROUP_TO_FOLLOW_NEVER`
- [x] [`06F0`](src/game/scm_vm.cpp#L9286) `SET_GROUP_SEPARATION_RANGE`
- [x] [`087F`](src/game/scm_vm.cpp#L9293) `SET_CHAR_NEVER_LEAVES_GROUP`
- [x] [`09DD`](src/game/scm_vm.cpp#L9302) `MAKE_ROOM_IN_PLAYER_GANG_FOR_MISSION_PEDS`

## Vehicle damage and collisions

- [x] [`01EC`](src/game/scm_vm.cpp#L8669) `SET_CAR_HEAVY`
- [x] [`03AB`](src/game/scm_vm.cpp#L7001) `SET_CAR_STRONG`
- [x] [`03ED`](src/game/scm_vm.cpp#L7004) `SET_UPSIDEDOWN_CAR_NOT_DAMAGED`
- [x] [`03F4`](src/game/scm_vm.cpp#L6995) `SET_ALL_CARS_CAN_BE_DAMAGED`
- [x] [`0495`](src/game/scm_vm.cpp#L8431) `IS_CAR_ON_FIRE`
- [x] [`051D`](src/game/scm_vm.cpp#L9561) `HAS_CAR_BEEN_DAMAGED_BY_CAR`
- [x] [`053F`](src/game/scm_vm.cpp#L7012) `SET_CAN_BURST_CAR_TYRES`
- [x] [`081D`](src/game/scm_vm.cpp#L6498) `SET_CAR_ENGINE_BROKEN`
- [x] [`099A`](src/game/scm_vm.cpp#L8670) `SET_CAR_COLLISION`

## Vehicle occupants and door control

- [x] [`0430`](src/game/scm_vm.cpp#L7610) `WARP_CHAR_INTO_CAR_AS_PASSENGER`
- [x] [`0526`](src/game/scm_vm.cpp#L7002) `SET_CHAR_STAY_IN_CAR_WHEN_JACKED`
- [x] [`0560`](src/game/scm_vm.cpp#L7582) `CREATE_RANDOM_CHAR_AS_DRIVER`
- [x] [`072A`](src/game/scm_vm.cpp#L2011) `TASK_WARP_CHAR_INTO_CAR_AS_DRIVER`
- [x] [`072B`](src/game/scm_vm.cpp#L2184) `TASK_WARP_CHAR_INTO_CAR_AS_PASSENGER`
- [x] [`08C6`](src/game/scm_vm.cpp#L6461) `SET_CHAR_CAN_BE_KNOCKED_OFF_BIKE`
- [x] [`095E`](src/game/scm_vm.cpp#L7801) `CONTROL_CAR_DOOR`
- [x] [`09C9`](src/game/scm_vm.cpp#L7668) `REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION`

## Traffic behaviour and path switches

- [x] [`00AE`](src/game/scm_vm.cpp#L6338) `SET_CAR_DRIVING_STYLE`
- [x] [`048B`](src/game/scm_vm.cpp#L7735) `SET_CAR_RANDOM_ROUTE_SEED`
- [x] [`06BB`](src/game/scm_vm.cpp#L8283) `TASK_DRIVE_POINT_ROUTE`
- [x] [`01E7`](src/game/scm_vm.cpp#L6438) `SWITCH_ROADS_ON`
- [x] [`01E8`](src/game/scm_vm.cpp#L6438) `SWITCH_ROADS_OFF`
- [x] [`022A`](src/game/scm_vm.cpp#L6439) `SWITCH_PED_ROADS_ON`
- [x] [`022B`](src/game/scm_vm.cpp#L6439) `SWITCH_PED_ROADS_OFF`
- [x] [`091D`](src/game/scm_vm.cpp#L6440) `SWITCH_ROADS_BACK_TO_ORIGINAL`
- [x] [`091E`](src/game/scm_vm.cpp#L6440) `SWITCH_PED_ROADS_BACK_TO_ORIGINAL`
- [x] [`0994`](src/game/scm_vm.cpp#L6850) `MARK_ROAD_NODE_AS_DONT_WANDER`

## Melee, recovery and threat scanning

- [x] [`07FE`](src/game/scm_vm.cpp#L8043) `GIVE_MELEE_ATTACK_TO_CHAR`
- [x] [`05BB`](src/game/scm_vm.cpp#L2026) `TASK_FALL_AND_GET_UP`
- [x] [`0673`](src/game/scm_vm.cpp#L2033) `TASK_DIVE_AND_GET_UP`
- [x] [`0946`](src/game/scm_vm.cpp#L8037) `SET_CHAR_USES_UPPERBODY_DAMAGE_ANIMS_ONLY`
- [x] [`0688`](src/game/scm_vm.cpp#L2013) `TASK_TOGGLE_PED_THREAT_SCANNER`

## Script camera channels and collision

The DS uses four deterministic shake profiles and resolves obstructions against resident collision geometry.

- [x] [`0920`](src/game/scm_vm.cpp#L11939) `CAMERA_SET_VECTOR_TRACK`
- [x] [`0936`](src/game/scm_vm.cpp#L11940) `CAMERA_SET_VECTOR_MOVE`
- [x] [`0922`](src/game/scm_vm.cpp#L11952) `CAMERA_SET_LERP_FOV`
- [x] [`099C`](src/game/scm_vm.cpp#L6948) `CAMERA_SET_SHAKE_SIMULATION_SIMPLE`
- [x] [`09EC`](src/game/scm_vm.cpp#L6896) `ALLOW_FIXED_CAMERA_COLLISION`

## NPC approaches and following

Streamed NPCs use resident path nodes. Footstep tracking retains eight positions per actor.

- [x] [`05D9`](src/game/scm_vm.cpp#L8213) `TASK_GOTO_CHAR`
- [x] [`06A8`](src/game/scm_vm.cpp#L8170) `TASK_GOTO_CHAR_OFFSET`
- [x] [`0772`](src/game/scm_vm.cpp#L8219) `TASK_GOTO_CAR`
- [x] [`0850`](src/game/scm_vm.cpp#L8220) `TASK_FOLLOW_FOOTSTEPS`
- [x] [`0859`](src/game/scm_vm.cpp#L8221) `TASK_WALK_ALONGSIDE_CHAR`

## Street furniture and scripted attractors

The DS uses loaded street furniture and existing PED clips. Three related
commands remain partial. The fifth field of 061D is undocumented. 0621
supports matching sequence commands and standalone ATM or seating tasks.
08A0 recognizes BENCH, SEAT and ATM placements alongside script objects.
Other static map attractor types still need placement data.

- [x] [`05C7`](src/game/scm_vm.cpp#L8303) `TASK_USE_ATM`
- [x] [`06B0`](src/game/scm_vm.cpp#L8304) `TASK_SIT_DOWN`
- [x] [`06E2`](src/game/scm_vm.cpp#L10492) `TASK_GO_TO_OBJECT`
- [x] [`074C`](src/game/scm_vm.cpp#L8313) `TASK_USE_ATTRACTOR`
- [x] [`0642`](src/game/scm_vm.cpp#L11711) `IS_CHAR_AT_SCRIPTED_ATTRACTOR`

## Overview

| Category | Opcodes |
|---|---:|
| [Characters and groups](#bereich-1) | 96 |
| [NPC tasks](#bereich-2) | 41 |
| [Player and controls](#bereich-3) | 34 |
| [Vehicles and garages](#bereich-4) | 40 |
| [Aircraft, trains, boats and trailers](#bereich-5) | 5 |
| [World and paths](#bereich-6) | 57 |
| [Objects and pickups](#bereich-7) | 44 |
| [Camera and cutscenes](#bereich-8) | 34 |
| [Lighting and effects](#bereich-9) | 38 |
| [HUD, radar and text](#bereich-10) | 53 |
| [Audio and conversations](#bereich-11) | 16 |
| [Streaming and scripts](#bereich-12) | 10 |
| [Gameplay and statistics](#bereich-13) | 60 |
| [Shops and menus](#bereich-14) | 4 |
| [Math](#bereich-15) | 1 |
| **Total** | **533** |

<a id="bereich-1"></a>
## Characters and groups (96)

- [ ] [`0114`](src/game/scm_vm.cpp#L6995) `ADD_AMMO_TO_CHAR`
- [ ] [`017B`](src/game/scm_vm.cpp#L6996) `SET_CHAR_AMMO`
- [ ] [`01C5`](src/game/scm_vm.cpp#L6077) `DONT_REMOVE_CHAR`
- [ ] [`0237`](src/game/scm_vm.cpp#L7133) `SET_GANG_WEAPONS`
- [ ] [`0245`](src/game/scm_vm.cpp#L9210) `SET_ANIM_GROUP_FOR_CHAR`
- [ ] [`02CB`](src/game/scm_vm.cpp#L8673) `IS_CHAR_ON_SCREEN`
- [ ] [`02D6`](src/game/scm_vm.cpp#L7672) `IS_CHAR_SHOOTING_IN_AREA`
- [ ] [`031D`](src/game/scm_vm.cpp#L9331) `HAS_CHAR_BEEN_DAMAGED_BY_WEAPON`
- [ ] [`0321`](src/game/scm_vm.cpp#L7792) `EXPLODE_CHAR_HEAD`
- [ ] [`0332`](src/game/scm_vm.cpp#L7829) `SET_CHAR_BLEEDING`
- [ ] [`0337`](src/game/scm_vm.cpp#L6108) `SET_CHAR_VISIBLE`
- [ ] [`0376`](src/game/scm_vm.cpp#L7336) `CREATE_RANDOM_CHAR`
- [ ] [`0393`](src/game/scm_vm.cpp#L10230) `SET_CHAR_ANIM_SPEED`
- [ ] [`039E`](src/game/scm_vm.cpp#L6818) `SET_CHAR_CANT_BE_DRAGGED_OUT`
- [ ] [`03A3`](src/game/scm_vm.cpp#L6017) `IS_CHAR_MALE`
- [ ] [`03FE`](src/game/scm_vm.cpp#L6022) `SET_CHAR_MONEY`
- [ ] [`0433`](src/game/scm_vm.cpp#L7826) `SET_CHAR_IS_CHRIS_CRIMINAL`
- [ ] [`0446`](src/game/scm_vm.cpp#L6816) `SET_CHAR_SUFFERS_CRITICAL_HITS`
- [ ] [`0464`](src/game/scm_vm.cpp#L5906) `ATTACH_CHAR_TO_CAR`
- [ ] [`0480`](src/game/scm_vm.cpp#L8663) `CAN_CHAR_SEE_DEAD_CHAR`
- [ ] [`0489`](src/game/scm_vm.cpp#L10338) `SHUT_CHAR_UP`
- [ ] [`0491`](src/game/scm_vm.cpp#L7036) `HAS_CHAR_GOT_WEAPON`
- [ ] [`04B8`](src/game/scm_vm.cpp#L6983) `GET_CHAR_WEAPON_IN_SLOT`
- [ ] [`04C5`](src/game/scm_vm.cpp#L8675) `HAS_CHAR_BEEN_PHOTOGRAPHED`
- [ ] [`04F4`](src/game/scm_vm.cpp#L5906) `ATTACH_CHAR_TO_OBJECT`
- [ ] [`0503`](src/game/scm_vm.cpp#L9274) `CREATE_SWAT_ROPE`
- [ ] [`051B`](src/game/scm_vm.cpp#L9345) `HAS_CHAR_BEEN_DAMAGED_BY_CAR`
- [ ] [`054A`](src/game/scm_vm.cpp#L7835) `SET_CHAR_CAN_BE_SHOT_IN_VEHICLE`
- [ ] [`0561`](src/game/scm_vm.cpp#L7341) `CREATE_RANDOM_CHAR_AS_PASSENGER`
- [ ] [`0568`](src/game/scm_vm.cpp#L6817) `SET_CHAR_NEVER_TARGETTED`
- [ ] [`0597`](src/game/scm_vm.cpp#L7668) `IS_CHAR_DUCKING`
- [ ] [`060F`](src/game/scm_vm.cpp#L6110) `SET_SENSE_RANGE`
- [ ] [`0612`](src/game/scm_vm.cpp#L10232) `SET_CHAR_ANIM_PLAYING_FLAG`
- [ ] [`0614`](src/game/scm_vm.cpp#L10234) `SET_CHAR_ANIM_CURRENT_TIME`
- [ ] [`0619`](src/game/scm_vm.cpp#L11378) `SET_CHAR_COLLISION`
- [ ] [`061A`](src/game/scm_vm.cpp#L10235) `GET_CHAR_ANIM_TOTAL_TIME`
- [ ] [`061D`](src/game/scm_vm.cpp#L11642) `ADD_ATTRACTOR`
- [ ] [`061E`](src/game/scm_vm.cpp#L11300) `CLEAR_ATTRACTOR`
- [ ] [`0621`](src/game/scm_vm.cpp#L11680) `CREATE_CHAR_AT_ATTRACTOR`
- [ ] [`062F`](src/game/scm_vm.cpp#L9051) `CREATE_GROUP`
- [ ] [`0630`](src/game/scm_vm.cpp#L9137) `SET_GROUP_LEADER`
- [ ] [`0631`](src/game/scm_vm.cpp#L9138) `SET_GROUP_MEMBER`
- [ ] [`0648`](src/game/scm_vm.cpp#L7997) `SET_FOLLOW_NODE_THRESHOLD_DISTANCE`
- [ ] [`065C`](src/game/scm_vm.cpp#L11568) `REMOVE_DECISION_MAKER`
- [ ] [`0680`](src/game/scm_vm.cpp#L11301) `ADD_PEDTYPE_AS_ATTRACTOR_USER`
- [ ] [`06A7`](src/game/scm_vm.cpp#L5906) `ATTACH_CHAR_TO_BIKE`
- [ ] [`06AC`](src/game/scm_vm.cpp#L7778) `GET_CHAR_SPEED`
- [ ] [`06AD`](src/game/scm_vm.cpp#L11550) `SET_GROUP_DECISION_MAKER`
- [ ] [`06AE`](src/game/scm_vm.cpp#L11511) `LOAD_GROUP_DECISION_MAKER`
- [ ] [`06FF`](src/game/scm_vm.cpp#L5949) `ARE_ANY_CHARS_NEAR_CHAR`
- [ ] [`070B`](src/game/scm_vm.cpp#L10142) `DROP_OBJECT`
- [ ] [`0749`](src/game/scm_vm.cpp#L11478) `CLEAR_GROUP_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`074A`](src/game/scm_vm.cpp#L11479) `ADD_GROUP_DECISION_MAKER_EVENT_RESPONSE`
- [ ] [`0770`](src/game/scm_vm.cpp#L7823) `SET_CHAR_IS_TARGET_PRIORITY`
- [ ] [`077B`](src/game/scm_vm.cpp#L9193) `CLEAR_CHAR_RELATIONSHIP`
- [ ] [`077C`](src/game/scm_vm.cpp#L9194) `CLEAR_ALL_CHAR_RELATIONSHIPS`
- [ ] [`07A0`](src/game/scm_vm.cpp#L10117) `PERFORM_SEQUENCE_TASK_FROM_PROGRESS`
- [ ] [`07A1`](src/game/scm_vm.cpp#L9243) `SET_NEXT_DESIRED_MOVE_STATE`
- [ ] [`07A9`](src/game/scm_vm.cpp#L9747) `IS_CHAR_IN_ANY_SEARCHLIGHT`
- [ ] [`07B3`](src/game/scm_vm.cpp#L9060) `SET_GROUP_DEFAULT_TASK_ALLOCATOR`
- [ ] [`07DD`](src/game/scm_vm.cpp#L7837) `SET_CHAR_SHOOT_RATE`
- [ ] [`07E5`](src/game/scm_vm.cpp#L11515) `COPY_CHAR_DECISION_MAKER`
- [ ] [`07E6`](src/game/scm_vm.cpp#L11512) `COPY_GROUP_DECISION_MAKER`
- [ ] [`0816`](src/game/scm_vm.cpp#L6133) `SET_CHAR_KINDA_STAY_IN_SAME_PLACE`
- [ ] [`0818`](src/game/scm_vm.cpp#L7664) `IS_CHAR_IN_AIR`
- [ ] [`0819`](src/game/scm_vm.cpp#L5957) `GET_CHAR_HEIGHT_ABOVE_GROUND`
- [ ] [`081A`](src/game/scm_vm.cpp#L7839) `SET_CHAR_WEAPON_SKILL`
- [ ] [`083C`](src/game/scm_vm.cpp#L5977) `SET_CHAR_VELOCITY`
- [ ] [`083D`](src/game/scm_vm.cpp#L5995) `GET_CHAR_VELOCITY`
- [ ] [`083E`](src/game/scm_vm.cpp#L5978) `SET_CHAR_ROTATION`
- [ ] [`0856`](src/game/scm_vm.cpp#L6023) `SET_CHAR_ALLOWED_TO_DUCK`
- [ ] [`087D`](src/game/scm_vm.cpp#L10108) `SET_GROUP_SEQUENCE`
- [ ] [`087E`](src/game/scm_vm.cpp#L7831) `SET_CHAR_DROPS_WEAPONS_WHEN_DEAD`
- [ ] [`0887`](src/game/scm_vm.cpp#L5922) `SET_HEADING_LIMIT_FOR_ATTACHED_CHAR`
- [ ] [`0889`](src/game/scm_vm.cpp#L5996) `GET_DEAD_CHAR_COORDINATES`
- [ ] [`089F`](src/game/scm_vm.cpp#L5958) `GET_PED_TYPE`
- [ ] [`08C7`](src/game/scm_vm.cpp#L6036) `SET_CHAR_COORDINATES_DONT_WARP_GANG`
- [ ] [`093B`](src/game/scm_vm.cpp#L7824) `SET_CHAR_BULLETPROOF_VEST`
- [ ] [`0947`](src/game/scm_vm.cpp#L10311) `SET_CHAR_SAY_CONTEXT`
- [ ] [`094D`](src/game/scm_vm.cpp#L10357) `IS_CHAR_TALKING`
- [ ] [`094E`](src/game/scm_vm.cpp#L10340) `DISABLE_CHAR_SPEECH`
- [ ] [`094F`](src/game/scm_vm.cpp#L10341) `ENABLE_CHAR_SPEECH`
- [ ] [`0961`](src/game/scm_vm.cpp#L6135) `SET_CHAR_KEEP_TASK`
- [ ] [`0978`](src/game/scm_vm.cpp#L11513) `COPY_SHARED_CHAR_DECISION_MAKER`
- [ ] [`0982`](src/game/scm_vm.cpp#L7825) `SET_CHAR_FORCE_DIE_IN_CAR`
- [ ] [`09A1`](src/game/scm_vm.cpp#L10142) `DROP_SECOND_OBJECT`
- [ ] [`09A7`](src/game/scm_vm.cpp#L7827) `SET_CHAR_DRUGGED_UP`
- [ ] [`09A8`](src/game/scm_vm.cpp#L7723) `IS_CHAR_HEAD_MISSING`
- [ ] [`09B5`](src/game/scm_vm.cpp#L7833) `SET_CHAR_SIGNAL_AFTER_KILL`
- [ ] [`09BC`](src/game/scm_vm.cpp#L6035) `SET_CHAR_COORDINATES_DONT_WARP_GANG_NO_OFFSET`
- [ ] [`09D5`](src/game/scm_vm.cpp#L10312) `SET_CHAR_SAY_CONTEXT_IMPORTANT`
- [ ] [`09D6`](src/game/scm_vm.cpp#L10313) `SET_CHAR_SAY_SCRIPT`
- [ ] [`09F2`](src/game/scm_vm.cpp#L11575) `DOES_DECISION_MAKER_EXIST`
- [ ] [`09F4`](src/game/scm_vm.cpp#L7998) `IGNORE_HEIGHT_DIFFERENCE_FOLLOWING_NODES`
- [ ] [`09F6`](src/game/scm_vm.cpp#L6806) `SET_CHAR_GET_OUT_UPSIDE_DOWN_CAR`
- [ ] [`0A27`](src/game/scm_vm.cpp#L7830) `SET_DEATH_WEAPONS_PERSIST`

<a id="bereich-2"></a>
## NPC tasks (41)

- [ ] [`05BC`](src/game/scm_vm.cpp#L7948) `TASK_JUMP`
- [ ] [`05BE`](src/game/scm_vm.cpp#L7950) `TASK_DIE`
- [ ] [`05C0`](src/game/scm_vm.cpp#L7941) `TASK_LOOK_AT_VEHICLE`
- [ ] [`05C1`](src/game/scm_vm.cpp#L7951) `TASK_SAY`
- [ ] [`05C2`](src/game/scm_vm.cpp#L7952) `TASK_SHAKE_FIST`
- [ ] [`05C9`](src/game/scm_vm.cpp#L7959) `TASK_LOOK_ABOUT`
- [ ] [`05D8`](src/game/scm_vm.cpp#L8076) `TASK_FOLLOW_POINT_ROUTE`
- [ ] [`0603`](src/game/scm_vm.cpp#L7974) `TASK_GO_TO_COORD_ANY_MEANS`
- [ ] [`0634`](src/game/scm_vm.cpp#L7889) `TASK_KILL_CHAR_ON_FOOT_WHILE_DUCKING`
- [ ] [`0635`](src/game/scm_vm.cpp#L7957) `TASK_AIM_GUN_AT_CHAR`
- [ ] [`0637`](src/game/scm_vm.cpp#L7890) `TASK_GO_TO_COORD_WHILE_SHOOTING`
- [ ] [`0655`](src/game/scm_vm.cpp#L7941) `TASK_LOOK_AT_OBJECT`
- [ ] [`0667`](src/game/scm_vm.cpp#L7891) `TASK_AIM_GUN_AT_COORD`
- [ ] [`0668`](src/game/scm_vm.cpp#L7958) `TASK_SHOOT_AT_COORD`
- [ ] [`0672`](src/game/scm_vm.cpp#L7892) `TASK_DESTROY_CAR`
- [ ] [`06A5`](src/game/scm_vm.cpp#L7946) `TASK_DIVE_FROM_ATTACHMENT_AND_GET_UP`
- [ ] [`06A9`](src/game/scm_vm.cpp#L7941) `TASK_LOOK_AT_COORD`
- [ ] [`06C2`](src/game/scm_vm.cpp#L7893) `TASK_GO_TO_COORD_WHILE_AIMING`
- [ ] [`06E3`](src/game/scm_vm.cpp#L7879) `TASK_WEAPON_ROLL`
- [ ] [`070A`](src/game/scm_vm.cpp#L10155) `TASK_PICK_UP_OBJECT`
- [ ] [`0713`](src/game/scm_vm.cpp#L7894) `TASK_DRIVE_BY`
- [ ] [`0729`](src/game/scm_vm.cpp#L7943) `TASK_USE_MOBILE_PHONE`
- [ ] [`074D`](src/game/scm_vm.cpp#L7895) `TASK_SHOOT_AT_CHAR`
- [ ] [`0762`](src/game/scm_vm.cpp#L7950) `TASK_DEAD`
- [ ] [`078F`](src/game/scm_vm.cpp#L7947) `TASK_CLIMB`
- [ ] [`07A3`](src/game/scm_vm.cpp#L7896) `TASK_GOTO_CHAR_AIMING`
- [ ] [`07A5`](src/game/scm_vm.cpp#L7897) `TASK_KILL_CHAR_ON_FOOT_TIMED`
- [ ] [`07A7`](src/game/scm_vm.cpp#L7949) `TASK_JETPACK`
- [ ] [`07BC`](src/game/scm_vm.cpp#L7961) `TASK_SET_CHAR_DECISION_MAKER`
- [ ] [`07C9`](src/game/scm_vm.cpp#L10131) `TASK_COMPLEX_PICKUP_OBJECT`
- [ ] [`07CD`](src/game/scm_vm.cpp#L10175) `TASK_CHAR_SLIDE_TO_COORD`
- [ ] [`0804`](src/game/scm_vm.cpp#L10176) `TASK_CHAR_SLIDE_TO_COORD_AND_PLAY_ANIM`
- [ ] [`0817`](src/game/scm_vm.cpp#L8077) `TASK_FOLLOW_PATROL_ROUTE`
- [ ] [`0829`](src/game/scm_vm.cpp#L10177) `TASK_DIE_NAMED_ANIM`
- [ ] [`085B`](src/game/scm_vm.cpp#L7947) `TASK_KINDA_STAY_IN_SAME_PLACE`
- [ ] [`088A`](src/game/scm_vm.cpp#L10178) `TASK_PLAY_ANIM_WITH_FLAGS`
- [ ] [`08A0`](src/game/scm_vm.cpp#L11584) `TASK_USE_CLOSEST_MAP_ATTRACTOR`
- [ ] [`099F`](src/game/scm_vm.cpp#L7960) `TASK_SET_IGNORE_WEAPON_RANGE_FLAG`
- [ ] [`09A0`](src/game/scm_vm.cpp#L10154) `TASK_PICK_UP_SECOND_OBJECT`
- [ ] [`0A1A`](src/game/scm_vm.cpp#L10179) `TASK_PLAY_ANIM_SECONDARY`
- [ ] [`0A1D`](src/game/scm_vm.cpp#L7956) `TASK_HAND_GESTURE`

<a id="bereich-3"></a>
## Player and controls (34)

- [ ] [`00E2`](src/game/scm_vm.cpp#L8270) `GET_PAD_STATE`
- [ ] [`015B`](src/game/scm_vm.cpp#L4767) `SHAKE_PAD`
- [ ] [`0293`](src/game/scm_vm.cpp#L6267) `GET_CONTROLLER_MODE`
- [ ] [`0297`](src/game/scm_vm.cpp#L7788) `RESET_NUM_OF_MODELS_KILLED_BY_PLAYER`
- [ ] [`0298`](src/game/scm_vm.cpp#L7730) `GET_NUM_OF_MODELS_KILLED_BY_PLAYER`
- [ ] [`03EE`](src/game/scm_vm.cpp#L5874) `CAN_PLAYER_START_MISSION`
- [ ] [`03EF`](src/game/scm_vm.cpp#L11459) `MAKE_PLAYER_SAFE_FOR_CUTSCENE`
- [ ] [`03FD`](src/game/scm_vm.cpp#L6735) `SET_DRUNK_INPUT_DELAY`
- [ ] [`0494`](src/game/scm_vm.cpp#L8251) `GET_POSITION_OF_ANALOGUE_STICKS`
- [ ] [`04E3`](src/game/scm_vm.cpp#L7814) `SET_PLAYER_MOOD`
- [ ] [`0501`](src/game/scm_vm.cpp#L5461) `SET_PLAYER_CAN_DO_DRIVE_BY`
- [ ] [`052C`](src/game/scm_vm.cpp#L6735) `SET_PLAYER_DRUNKENNESS`
- [ ] [`0563`](src/game/scm_vm.cpp#L7016) `ENSURE_PLAYER_HAS_DRIVE_BY_WEAPON`
- [ ] [`06DF`](src/game/scm_vm.cpp#L5423) `DELETE_PLAYER`
- [ ] [`070D`](src/game/scm_vm.cpp#L7269) `BUILD_PLAYER_MODEL`
- [ ] [`0784`](src/game/scm_vm.cpp#L7265) `GIVE_PLAYER_CLOTHES`
- [ ] [`0793`](src/game/scm_vm.cpp#L7267) `STORE_CLOTHES_STATE`
- [ ] [`0794`](src/game/scm_vm.cpp#L7268) `RESTORE_CLOTHES_STATE`
- [ ] [`0806`](src/game/scm_vm.cpp#L7731) `GET_TOTAL_NUMBER_OF_PEDS_KILLED_BY_PLAYER`
- [ ] [`0858`](src/game/scm_vm.cpp#L9708) `SET_HEADING_FOR_ATTACHED_PLAYER`
- [ ] [`0861`](src/game/scm_vm.cpp#L9709) `IS_ATTACHED_PLAYER_HEADING_ACHIEVED`
- [ ] [`087B`](src/game/scm_vm.cpp#L7264) `GIVE_PLAYER_CLOTHES_OUTSIDE_SHOP`
- [ ] [`08D0`](src/game/scm_vm.cpp#L5869) `IS_SKIP_CUTSCENE_BUTTON_PRESSED`
- [ ] [`08F5`](src/game/scm_vm.cpp#L9069) `MAKE_PLAYER_GANG_DISAPPEAR`
- [ ] [`08F6`](src/game/scm_vm.cpp#L9070) `MAKE_PLAYER_GANG_REAPPEAR`
- [ ] [`08F7`](src/game/scm_vm.cpp#L7266) `GET_CLOTHES_ITEM`
- [ ] [`0960`](src/game/scm_vm.cpp#L8284) `SET_PLAYER_DISPLAY_VITAL_STATS_BUTTON`
- [ ] [`09C7`](src/game/scm_vm.cpp#L5413) `SET_PLAYER_MODEL`
- [ ] [`09D7`](src/game/scm_vm.cpp#L6688) `FORCE_INTERIOR_LIGHTING_FOR_PLAYER`
- [ ] [`09D9`](src/game/scm_vm.cpp#L5569) `USE_DETONATOR`
- [ ] [`09EB`](src/game/scm_vm.cpp#L5412) `PLAYER_TAKE_OFF_GOGGLES`
- [ ] [`09FF`](src/game/scm_vm.cpp#L4895) `SET_RESPAWN_POINT_FOR_DURATION_OF_MISSION`
- [ ] [`0A3A`](src/game/scm_vm.cpp#L7737) `IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER`
- [ ] [`0A4A`](src/game/scm_vm.cpp#L4775) `GET_PC_MOUSE_MOVEMENT`

<a id="bereich-4"></a>
## Vehicles and garages (40)

- [ ] [`01EA`](src/game/scm_vm.cpp#L7395) `GET_MAXIMUM_NUMBER_OF_PASSENGERS`
- [ ] [`0216`](src/game/scm_vm.cpp#L6310) `SET_TAXI_LIGHTS`
- [ ] [`02CA`](src/game/scm_vm.cpp#L8688) `IS_CAR_ON_SCREEN`
- [ ] [`0338`](src/game/scm_vm.cpp#L8693) `SET_CAR_VISIBLE`
- [ ] [`03A2`](src/game/scm_vm.cpp#L7466) `SET_CAR_STATUS`
- [ ] [`046E`](src/game/scm_vm.cpp#L5490) `GIVE_REMOTE_CONTROLLED_MODEL_TO_PLAYER`
- [ ] [`048A`](src/game/scm_vm.cpp#L5516) `SET_ENABLE_RC_DETONATE`
- [ ] [`04D6`](src/game/scm_vm.cpp#L5517) `SET_ENABLE_RC_DETONATE_ON_CONTACT`
- [ ] [`04DB`](src/game/scm_vm.cpp#L5513) `REMOVE_RC_BUGGY`
- [ ] [`0506`](src/game/scm_vm.cpp#L6484) `SET_CAR_MODEL_COMPONENTS`
- [ ] [`0594`](src/game/scm_vm.cpp#L6524) `SET_VEHICLE_TO_FADE_IN`
- [ ] [`06FD`](src/game/scm_vm.cpp#L8424) `SET_PLAYBACK_SPEED`
- [ ] [`0705`](src/game/scm_vm.cpp#L8422) `START_PLAYBACK_RECORDED_CAR_USING_AI`
- [ ] [`0706`](src/game/scm_vm.cpp#L8425) `SKIP_IN_PLAYBACK_RECORDED_CAR`
- [ ] [`070C`](src/game/scm_vm.cpp#L11805) `EXPLODE_CAR_IN_CUTSCENE`
- [ ] [`0715`](src/game/scm_vm.cpp#L5502) `TAKE_REMOTE_CONTROL_OF_CAR`
- [ ] [`0763`](src/game/scm_vm.cpp#L8185) `SET_CAR_AS_MISSION_CAR`
- [ ] [`079D`](src/game/scm_vm.cpp#L9661) `PLAYER_ENTERED_DOCK_CRANE`
- [ ] [`079E`](src/game/scm_vm.cpp#L9661) `PLAYER_ENTERED_BUILDINGSITE_CRANE`
- [ ] [`07F9`](src/game/scm_vm.cpp#L9661) `PLAYER_ENTERED_QUARRY_CRANE`
- [ ] [`07FA`](src/game/scm_vm.cpp#L9661) `PLAYER_ENTERED_LAS_VEGAS_CRANE`
- [ ] [`0841`](src/game/scm_vm.cpp#L6128) `SELECT_WEAPONS_FOR_VEHICLE`
- [ ] [`084E`](src/game/scm_vm.cpp#L6141) `SET_VEHICLE_CAN_BE_TARGETTED`
- [ ] [`085E`](src/game/scm_vm.cpp#L8423) `START_PLAYBACK_RECORDED_CAR_LOOPED`
- [ ] [`0878`](src/game/scm_vm.cpp#L6224) `SET_VEHICLE_DIRT_LEVEL`
- [ ] [`088B`](src/game/scm_vm.cpp#L6316) `SET_VEHICLE_AIR_RESISTANCE_MULTIPLIER`
- [ ] [`08CB`](src/game/scm_vm.cpp#L11806) `EXPLODE_CAR_IN_CUTSCENE_SHAKE_AND_BITS`
- [ ] [`08F2`](src/game/scm_vm.cpp#L6142) `VEHICLE_CAN_BE_TARGETTED_BY_HS_MISSILE`
- [ ] [`08F3`](src/game/scm_vm.cpp#L6143) `SET_FREEBIES_IN_VEHICLE`
- [ ] [`0939`](src/game/scm_vm.cpp#L9795) `ATTACH_CAR_TO_OBJECT`
- [ ] [`0957`](src/game/scm_vm.cpp#L6813) `VEHICLE_DOES_PROVIDE_COVER`
- [ ] [`0975`](src/game/scm_vm.cpp#L6242) `IS_EMERGENCY_SERVICES_VEHICLE`
- [ ] [`099B`](src/game/scm_vm.cpp#L8406) `CHANGE_PLAYBACK_TO_USE_AI`
- [ ] [`09AB`](src/game/scm_vm.cpp#L10314) `RANDOM_PASSENGER_SAY`
- [ ] [`09C4`](src/game/scm_vm.cpp#L6814) `SET_PETROL_TANK_WEAKPOINT`
- [ ] [`09E9`](src/game/scm_vm.cpp#L6317) `GIVE_NON_PLAYER_CAR_NITRO`
- [ ] [`0A11`](src/game/scm_vm.cpp#L6319) `SET_EXTRA_CAR_COLOURS`
- [ ] [`0A12`](src/game/scm_vm.cpp#L6320) `GET_EXTRA_CAR_COLOURS`
- [ ] [`0A17`](src/game/scm_vm.cpp#L8695) `SET_HAS_BEEN_OWNED_FOR_CAR_GENERATOR`
- [ ] [`0A21`](src/game/scm_vm.cpp#L6144) `IMPROVE_CAR_BY_CHEATING`

<a id="bereich-5"></a>
## Aircraft, trains, boats and trailers (5)

- [ ] [`0541`](src/game/scm_vm.cpp#L5572) `FIRE_HUNTER_GUN`
- [ ] [`070E`](src/game/scm_vm.cpp#L6554) `PLANE_ATTACK_PLAYER`
- [ ] [`0724`](src/game/scm_vm.cpp#L6555) `HELI_ATTACK_PLAYER`
- [ ] [`08A2`](src/game/scm_vm.cpp#L6556) `PLANE_ATTACK_PLAYER_USING_DOG_FIGHT`
- [ ] [`0A1C`](src/game/scm_vm.cpp#L6145) `DISABLE_HELI_AUDIO`

<a id="bereich-6"></a>
## World and paths (57)

- [ ] [`02C0`](src/game/scm_vm.cpp#L6651) `GET_CLOSEST_CHAR_NODE`
- [ ] [`02C1`](src/game/scm_vm.cpp#L8041) `GET_CLOSEST_CAR_NODE`
- [ ] [`02DD`](src/game/scm_vm.cpp#L7368) `GET_RANDOM_CHAR_IN_ZONE`
- [ ] [`0327`](src/game/scm_vm.cpp#L8162) `GET_RANDOM_CAR_OF_TYPE_IN_AREA`
- [ ] [`0339`](src/game/scm_vm.cpp#L7184) `IS_AREA_OCCUPIED`
- [ ] [`0356`](src/game/scm_vm.cpp#L5623) `IS_EXPLOSION_IN_AREA`
- [ ] [`0363`](src/game/scm_vm.cpp#L7225) `SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE`
- [ ] [`038A`](src/game/scm_vm.cpp#L6476) `IS_POINT_OBSCURED_BY_A_MISSION_ENTITY`
- [ ] [`03B6`](src/game/scm_vm.cpp#L7223) `SWAP_NEAREST_BUILDING_MODEL`
- [ ] [`03BA`](src/game/scm_vm.cpp#L7491) `CLEAR_AREA_OF_CARS`
- [ ] [`03D3`](src/game/scm_vm.cpp#L8042) `GET_CLOSEST_CAR_NODE_WITH_HEADING`
- [ ] [`042B`](src/game/scm_vm.cpp#L6097) `CLEAR_AREA_OF_CHARS`
- [ ] [`048C`](src/game/scm_vm.cpp#L10837) `IS_ANY_PICKUP_AT_COORDS`
- [ ] [`04A5`](src/game/scm_vm.cpp#L10845) `GET_DEAD_CHAR_PICKUP_COORDS`
- [ ] [`04B9`](src/game/scm_vm.cpp#L8028) `GET_CLOSEST_STRAIGHT_ROAD`
- [ ] [`04D3`](src/game/scm_vm.cpp#L8043) `GET_NTH_CLOSEST_CAR_NODE`
- [ ] [`04F9`](src/game/scm_vm.cpp#L6679) `SET_EXTRA_COLOURS`
- [ ] [`04FA`](src/game/scm_vm.cpp#L6680) `CLEAR_EXTRA_COLOURS`
- [ ] [`053E`](src/game/scm_vm.cpp#L8163) `GET_RANDOM_CAR_OF_TYPE_IN_AREA_NO_SAVE`
- [ ] [`0606`](src/game/scm_vm.cpp#L6443) `LOAD_PATH_NODES_IN_AREA`
- [ ] [`06BC`](src/game/scm_vm.cpp#L5585) `FIRE_SINGLE_BULLET`
- [ ] [`06BD`](src/game/scm_vm.cpp#L8648) `IS_LINE_OF_SIGHT_CLEAR`
- [ ] [`06F8`](src/game/scm_vm.cpp#L8044) `GET_NTH_CLOSEST_CAR_NODE_WITH_HEADING`
- [ ] [`0702`](src/game/scm_vm.cpp#L6444) `GET_PERCENTAGE_TAGGED_IN_AREA`
- [ ] [`0703`](src/game/scm_vm.cpp#L6445) `SET_TAG_STATUS_IN_AREA`
- [ ] [`072D`](src/game/scm_vm.cpp#L8332) `IS_FLAME_IN_ANGLED_AREA_2D`
- [ ] [`072E`](src/game/scm_vm.cpp#L8332) `IS_FLAME_IN_ANGLED_AREA_3D`
- [ ] [`073E`](src/game/scm_vm.cpp#L8164) `GET_RANDOM_CAR_IN_SPHERE_NO_SAVE`
- [ ] [`073F`](src/game/scm_vm.cpp#L7369) `GET_RANDOM_CHAR_IN_SPHERE`
- [ ] [`0754`](src/game/scm_vm.cpp#L8058) `FLUSH_PATROL_ROUTE`
- [ ] [`0755`](src/game/scm_vm.cpp#L8063) `EXTEND_PATROL_ROUTE`
- [ ] [`07A6`](src/game/scm_vm.cpp#L6420) `GET_NEAREST_TAG_POSITION`
- [ ] [`07DF`](src/game/scm_vm.cpp#L7174) `REMOVE_OIL_PUDDLES_IN_AREA`
- [ ] [`0810`](src/game/scm_vm.cpp#L8206) `GET_PARKING_NODE_IN_AREA`
- [ ] [`0814`](src/game/scm_vm.cpp#L11345) `ADD_STUNT_JUMP`
- [ ] [`0830`](src/game/scm_vm.cpp#L6161) `SET_POOL_TABLE_COORDS`
- [ ] [`0855`](src/game/scm_vm.cpp#L9234) `GET_SOUND_LEVEL_AT_COORDS`
- [ ] [`0866`](src/game/scm_vm.cpp#L9548) `GET_CLOSEST_STEALABLE_OBJECT`
- [ ] [`0876`](src/game/scm_vm.cpp#L5635) `CREATE_BIRDS`
- [ ] [`088D`](src/game/scm_vm.cpp#L7224) `SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE`
- [ ] [`089E`](src/game/scm_vm.cpp#L7322) `GET_RANDOM_CHAR_IN_SPHERE_ONLY_DRUGS_BUYERS`
- [ ] [`08B3`](src/game/scm_vm.cpp#L11424) `SET_ZONE_FOR_GANG_WARS_TRAINING`
- [ ] [`08CA`](src/game/scm_vm.cpp#L7129) `INIT_ZONE_POPULATION_SETTINGS`
- [ ] [`08E5`](src/game/scm_vm.cpp#L7360) `GET_RANDOM_CHAR_IN_SPHERE_NO_BRAIN`
- [ ] [`08FD`](src/game/scm_vm.cpp#L6697) `SET_HEATHAZE_EFFECT`
- [ ] [`091C`](src/game/scm_vm.cpp#L11215) `GET_USER_OF_CLOSEST_MAP_ATTRACTOR`
- [ ] [`092E`](src/game/scm_vm.cpp#L7783) `GET_WATER_HEIGHT_AT_COORDS`
- [ ] [`0971`](src/game/scm_vm.cpp#L6686) `SYNC_WATER`
- [ ] [`0980`](src/game/scm_vm.cpp#L5771) `EXTINGUISH_FIRE_AT_POINT`
- [ ] [`0985`](src/game/scm_vm.cpp#L7207) `SET_CHAR_USES_COLLISION_CLOSEST_OBJECT_OF_TYPE`
- [ ] [`0986`](src/game/scm_vm.cpp#L5761) `CLEAR_ALL_SCRIPT_FIRE_FLAGS`
- [ ] [`09C0`](src/game/scm_vm.cpp#L8165) `GET_RANDOM_CAR_OF_TYPE_IN_ANGLED_AREA_NO_SAVE`
- [ ] [`09C3`](src/game/scm_vm.cpp#L6965) `IS_COP_VEHICLE_IN_AREA_3D_NO_SAVE`
- [ ] [`09DA`](src/game/scm_vm.cpp#L10838) `IS_MONEY_PICKUP_AT_COORDS`
- [ ] [`0A24`](src/game/scm_vm.cpp#L6182) `SET_DISABLE_MILITARY_ZONES`
- [ ] [`0A3E`](src/game/scm_vm.cpp#L7323) `GET_RANDOM_CHAR_IN_AREA_OFFSET_NO_SAVE`
- [ ] [`0A45`](src/game/scm_vm.cpp#L6609) `SET_RAILTRACK_RESISTANCE_MULT`

<a id="bereich-7"></a>
## Objects and pickups (44)

- [ ] [`02CC`](src/game/scm_vm.cpp#L8674) `IS_OBJECT_ON_SCREEN`
- [ ] [`02E1`](src/game/scm_vm.cpp#L10797) `CREATE_MONEY_PICKUP`
- [ ] [`034D`](src/game/scm_vm.cpp#L9620) `ROTATE_OBJECT`
- [ ] [`034E`](src/game/scm_vm.cpp#L9621) `SLIDE_OBJECT`
- [ ] [`035D`](src/game/scm_vm.cpp#L7797) `MAKE_OBJECT_TARGETTABLE`
- [ ] [`0366`](src/game/scm_vm.cpp#L10028) `HAS_OBJECT_BEEN_DAMAGED`
- [ ] [`0418`](src/game/scm_vm.cpp#L9983) `SET_OBJECT_DRAW_LAST`
- [ ] [`0453`](src/game/scm_vm.cpp#L9945) `SET_OBJECT_ROTATION`
- [ ] [`04A6`](src/game/scm_vm.cpp#L10798) `CREATE_PROTECTION_PICKUP`
- [ ] [`04D9`](src/game/scm_vm.cpp#L9991) `SET_OBJECT_RECORDS_COLLISIONS`
- [ ] [`04E7`](src/game/scm_vm.cpp#L9587) `IS_OBJECT_IN_WATER`
- [ ] [`050E`](src/game/scm_vm.cpp#L9430) `SORT_OUT_OBJECT_COLLISION_WITH_CAR`
- [ ] [`0517`](src/game/scm_vm.cpp#L10792) `CREATE_LOCKED_PROPERTY_PICKUP`
- [ ] [`0518`](src/game/scm_vm.cpp#L10793) `CREATE_FORSALE_PROPERTY_PICKUP`
- [ ] [`05A3`](src/game/scm_vm.cpp#L9588) `IS_OBJECT_STATIC`
- [ ] [`05A7`](src/game/scm_vm.cpp#L9947) `ADD_VELOCITY_RELATIVE_TO_OBJECT_VELOCITY`
- [ ] [`0654`](src/game/scm_vm.cpp#L9984) `SET_OBJECT_RENDER_SCORCHED`
- [ ] [`0681`](src/game/scm_vm.cpp#L9886) `ATTACH_OBJECT_TO_CAR`
- [ ] [`0682`](src/game/scm_vm.cpp#L9900) `DETACH_OBJECT`
- [ ] [`069A`](src/game/scm_vm.cpp#L9887) `ATTACH_OBJECT_TO_OBJECT`
- [ ] [`069B`](src/game/scm_vm.cpp#L9888) `ATTACH_OBJECT_TO_CHAR`
- [ ] [`075A`](src/game/scm_vm.cpp#L9489) `PLAY_OBJECT_ANIM`
- [ ] [`080A`](src/game/scm_vm.cpp#L10748) `GET_LEVEL_DESIGN_COORDS_FOR_OBJECT`
- [ ] [`0815`](src/game/scm_vm.cpp#L10771) `SET_OBJECT_COORDINATES_AND_VELOCITY`
- [ ] [`0827`](src/game/scm_vm.cpp#L7250) `CONNECT_LODS`
- [ ] [`0833`](src/game/scm_vm.cpp#L8676) `HAS_OBJECT_BEEN_PHOTOGRAPHED`
- [ ] [`0836`](src/game/scm_vm.cpp#L9490) `SET_OBJECT_ANIM_SPEED`
- [ ] [`0875`](src/game/scm_vm.cpp#L9982) `SET_OBJECT_ONLY_DAMAGED_BY_PLAYER`
- [ ] [`08D2`](src/game/scm_vm.cpp#L9466) `SET_OBJECT_SCALE`
- [ ] [`08FF`](src/game/scm_vm.cpp#L9973) `HAS_OBJECT_BEEN_DAMAGED_BY_WEAPON`
- [ ] [`0905`](src/game/scm_vm.cpp#L9987) `LOCK_DOOR`
- [ ] [`0906`](src/game/scm_vm.cpp#L9467) `SET_OBJECT_MASS`
- [ ] [`0907`](src/game/scm_vm.cpp#L9482) `GET_OBJECT_MASS`
- [ ] [`0908`](src/game/scm_vm.cpp#L9468) `SET_OBJECT_TURN_MASS`
- [ ] [`0909`](src/game/scm_vm.cpp#L9483) `GET_OBJECT_TURN_MASS`
- [ ] [`0958`](src/game/scm_vm.cpp#L10794) `CREATE_SNAPSHOT_PICKUP`
- [ ] [`0959`](src/game/scm_vm.cpp#L10795) `CREATE_HORSESHOE_PICKUP`
- [ ] [`095A`](src/game/scm_vm.cpp#L10796) `CREATE_OYSTER_PICKUP`
- [ ] [`0977`](src/game/scm_vm.cpp#L11254) `IS_OBJECT_WITHIN_BRAIN_ACTIVATION_RANGE`
- [ ] [`0984`](src/game/scm_vm.cpp#L9589) `GET_OBJECT_MODEL`
- [ ] [`09A2`](src/game/scm_vm.cpp#L9554) `REMOVE_OBJECT_ELEGANTLY`
- [ ] [`09CA`](src/game/scm_vm.cpp#L9993) `SET_OBJECT_PROOFS`
- [ ] [`09FC`](src/game/scm_vm.cpp#L10738) `IS_OBJECT_INTERSECTING_WORLD`
- [ ] [`0A0A`](src/game/scm_vm.cpp#L11235) `ENABLE_DISABLED_ATTRACTORS_ON_OBJECT`

<a id="bereich-8"></a>
## Camera and cutscenes (34)

- [ ] [`0003`](src/game/scm_vm.cpp#L4707) `SHAKE_CAM`
- [ ] [`00C2`](src/game/scm_vm.cpp#L8647) `IS_POINT_ON_SCREEN`
- [ ] [`00C3`](src/game/scm_vm.cpp#L4755) `DEBUG_ON`
- [ ] [`00C4`](src/game/scm_vm.cpp#L4756) `DEBUG_OFF`
- [ ] [`0158`](src/game/scm_vm.cpp#L11625) `POINT_CAMERA_AT_CAR`
- [ ] [`0159`](src/game/scm_vm.cpp#L11626) `POINT_CAMERA_AT_CHAR`
- [ ] [`015A`](src/game/scm_vm.cpp#L11786) `RESTORE_CAMERA`
- [ ] [`0244`](src/game/scm_vm.cpp#L11886) `SET_CUTSCENE_OFFSET`
- [ ] [`032A`](src/game/scm_vm.cpp#L6694) `SET_CAMERA_ZOOM`
- [ ] [`041D`](src/game/scm_vm.cpp#L6767) `SET_NEAR_CLIP`
- [ ] [`0454`](src/game/scm_vm.cpp#L11758) `GET_DEBUG_CAMERA_COORDINATES`
- [ ] [`0460`](src/game/scm_vm.cpp#L11777) `SET_INTERPOLATION_PARAMETERS`
- [ ] [`0463`](src/game/scm_vm.cpp#L11759) `GET_DEBUG_CAMERA_POINT_AT`
- [ ] [`05A0`](src/game/scm_vm.cpp#L11753) `IS_DEBUG_CAMERA_ON`
- [ ] [`0679`](src/game/scm_vm.cpp#L11644) `ATTACH_CAMERA_TO_VEHICLE`
- [ ] [`067A`](src/game/scm_vm.cpp#L11645) `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_VEHICLE`
- [ ] [`067B`](src/game/scm_vm.cpp#L11646) `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_CHAR`
- [ ] [`067C`](src/game/scm_vm.cpp#L11647) `ATTACH_CAMERA_TO_CHAR`
- [ ] [`067D`](src/game/scm_vm.cpp#L11648) `ATTACH_CAMERA_TO_CHAR_LOOK_AT_VEHICLE`
- [ ] [`067E`](src/game/scm_vm.cpp#L11649) `ATTACH_CAMERA_TO_CHAR_LOOK_AT_CHAR`
- [ ] [`06E0`](src/game/scm_vm.cpp#L5373) `SET_TWO_PLAYER_CAMERA_MODE`
- [ ] [`0707`](src/game/scm_vm.cpp#L5857) `SKIP_CUTSCENE_START_INTERNAL`
- [ ] [`0822`](src/game/scm_vm.cpp#L11840) `SET_FIRST_PERSON_IN_CAR_CAMERA_MODE`
- [ ] [`0834`](src/game/scm_vm.cpp#L6750) `DO_CAMERA_BUMP`
- [ ] [`08D1`](src/game/scm_vm.cpp#L11818) `GET_CUTSCENE_OFFSET`
- [ ] [`08F0`](src/game/scm_vm.cpp#L11824) `APPEND_TO_NEXT_CUTSCENE`
- [ ] [`0924`](src/game/scm_vm.cpp#L6768) `SET_DARKNESS_EFFECT`
- [ ] [`093D`](src/game/scm_vm.cpp#L11844) `SET_CINEMA_CAMERA`
- [ ] [`0944`](src/game/scm_vm.cpp#L11627) `SET_CAMERA_IN_FRONT_OF_CHAR`
- [ ] [`09AD`](src/game/scm_vm.cpp#L6770) `SET_PLAYER_IN_CAR_CAMERA_MODE`
- [ ] [`09EF`](src/game/scm_vm.cpp#L6726) `SET_VEHICLE_CAMERA_TWEAK`
- [ ] [`0A1E`](src/game/scm_vm.cpp#L8677) `TAKE_PHOTO`
- [ ] [`0A25`](src/game/scm_vm.cpp#L11668) `SET_CAMERA_POSITION_UNFIXED`
- [ ] [`0A2F`](src/game/scm_vm.cpp#L6769) `SET_PHOTO_CAMERA_EFFECT`

<a id="bereich-9"></a>
## Lighting and effects (38)

- [ ] [`016F`](src/game/scm_vm.cpp#L5710) `DRAW_SHADOW`
- [ ] [`020C`](src/game/scm_vm.cpp#L5601) `ADD_EXPLOSION`
- [ ] [`024F`](src/game/scm_vm.cpp#L5712) `DRAW_CORONA`
- [ ] [`02CF`](src/game/scm_vm.cpp#L5737) `START_SCRIPT_FIRE`
- [ ] [`0325`](src/game/scm_vm.cpp#L5528) `START_CAR_FIRE`
- [ ] [`0326`](src/game/scm_vm.cpp#L5529) `START_CHAR_FIRE`
- [ ] [`03A1`](src/game/scm_vm.cpp#L5563) `DRAW_SPHERE`
- [ ] [`04D5`](src/game/scm_vm.cpp#L5713) `DRAW_WEAPONSHOP_CORONA`
- [ ] [`0565`](src/game/scm_vm.cpp#L5602) `ADD_EXPLOSION_NO_SOUND`
- [ ] [`058A`](src/game/scm_vm.cpp#L5584) `ADD_BIG_GUN_FLASH`
- [ ] [`064B`](src/game/scm_vm.cpp#L5815) `CREATE_FX_SYSTEM`
- [ ] [`064C`](src/game/scm_vm.cpp#L5825) `PLAY_FX_SYSTEM`
- [ ] [`064E`](src/game/scm_vm.cpp#L5826) `STOP_FX_SYSTEM`
- [ ] [`064F`](src/game/scm_vm.cpp#L5827) `PLAY_AND_KILL_FX_SYSTEM`
- [ ] [`0650`](src/game/scm_vm.cpp#L5828) `KILL_FX_SYSTEM`
- [ ] [`0669`](src/game/scm_vm.cpp#L5777) `CREATE_FX_SYSTEM_ON_CHAR`
- [ ] [`066A`](src/game/scm_vm.cpp#L5777) `CREATE_FX_SYSTEM_ON_CHAR_WITH_DIRECTION`
- [ ] [`066B`](src/game/scm_vm.cpp#L5778) `CREATE_FX_SYSTEM_ON_CAR`
- [ ] [`066C`](src/game/scm_vm.cpp#L5778) `CREATE_FX_SYSTEM_ON_CAR_WITH_DIRECTION`
- [ ] [`066D`](src/game/scm_vm.cpp#L5779) `CREATE_FX_SYSTEM_ON_OBJECT`
- [ ] [`066E`](src/game/scm_vm.cpp#L5779) `CREATE_FX_SYSTEM_ON_OBJECT_WITH_DIRECTION`
- [ ] [`06B1`](src/game/scm_vm.cpp#L9835) `CREATE_SEARCHLIGHT`
- [ ] [`06B4`](src/game/scm_vm.cpp#L9850) `MOVE_SEARCHLIGHT_BETWEEN_COORDS`
- [ ] [`06B5`](src/game/scm_vm.cpp#L9851) `POINT_SEARCHLIGHT_AT_COORD`
- [ ] [`06B6`](src/game/scm_vm.cpp#L9852) `POINT_SEARCHLIGHT_AT_CHAR`
- [ ] [`06B7`](src/game/scm_vm.cpp#L9854) `IS_CHAR_IN_SEARCHLIGHT`
- [ ] [`06BF`](src/game/scm_vm.cpp#L9853) `POINT_SEARCHLIGHT_AT_VEHICLE`
- [ ] [`06C0`](src/game/scm_vm.cpp#L9746) `IS_VEHICLE_IN_SEARCHLIGHT`
- [ ] [`06C1`](src/game/scm_vm.cpp#L9836) `CREATE_SEARCHLIGHT_ON_VEHICLE`
- [ ] [`06CA`](src/game/scm_vm.cpp#L9770) `ATTACH_SEARCHLIGHT_TO_SEARCHLIGHT_OBJECT`
- [ ] [`0883`](src/game/scm_vm.cpp#L5801) `ATTACH_FX_SYSTEM_TO_CHAR_BONE`
- [ ] [`08EB`](src/game/scm_vm.cpp#L5636) `ADD_SPARKS`
- [ ] [`0941`](src/game/scm_vm.cpp#L9771) `SET_SEARCHLIGHT_CLIP_IF_COLLIDING`
- [ ] [`0948`](src/game/scm_vm.cpp#L5603) `ADD_EXPLOSION_VARIABLE_SHAKE`
- [ ] [`095C`](src/game/scm_vm.cpp#L5691) `ADD_SMOKE_PARTICLE`
- [ ] [`09B8`](src/game/scm_vm.cpp#L5661) `ADD_BLOOD`
- [ ] [`09E5`](src/game/scm_vm.cpp#L5711) `DRAW_LIGHT_WITH_RANGE`
- [ ] [`0A02`](src/game/scm_vm.cpp#L9772) `SWITCH_ON_GROUND_SEARCHLIGHT`

<a id="bereich-10"></a>
## HUD, radar and text (53)

- [ ] [`0161`](src/game/scm_vm.cpp#L11948) `ADD_BLIP_FOR_CAR_OLD`
- [ ] [`0167`](src/game/scm_vm.cpp#L11949) `ADD_BLIP_FOR_COORD_OLD`
- [ ] [`01E4`](src/game/scm_vm.cpp#L10698) `PRINT_WITH_NUMBER`
- [ ] [`0217`](src/game/scm_vm.cpp#L10688) `PRINT_BIG_Q`
- [ ] [`02A7`](src/game/scm_vm.cpp#L11972) `ADD_SPRITE_BLIP_FOR_CONTACT_POINT`
- [ ] [`02FD`](src/game/scm_vm.cpp#L10700) `PRINT_WITH_2_NUMBERS_NOW`
- [ ] [`02FF`](src/game/scm_vm.cpp#L10689) `PRINT_WITH_3_NUMBERS`
- [ ] [`0302`](src/game/scm_vm.cpp#L10690) `PRINT_WITH_4_NUMBERS`
- [ ] [`0303`](src/game/scm_vm.cpp#L10691) `PRINT_WITH_4_NUMBERS_NOW`
- [ ] [`0308`](src/game/scm_vm.cpp#L10692) `PRINT_WITH_6_NUMBERS`
- [ ] [`0341`](src/game/scm_vm.cpp#L10523) `SET_TEXT_JUSTIFY`
- [ ] [`0343`](src/game/scm_vm.cpp#L10523) `SET_TEXT_WRAPX`
- [ ] [`0344`](src/game/scm_vm.cpp#L10524) `SET_TEXT_CENTRE_SIZE`
- [ ] [`0345`](src/game/scm_vm.cpp#L10524) `SET_TEXT_BACKGROUND`
- [ ] [`0348`](src/game/scm_vm.cpp#L10524) `SET_TEXT_PROPORTIONAL`
- [ ] [`0349`](src/game/scm_vm.cpp#L10524) `SET_TEXT_FONT`
- [ ] [`036D`](src/game/scm_vm.cpp#L10701) `PRINT_WITH_2_NUMBERS_BIG`
- [ ] [`0384`](src/game/scm_vm.cpp#L10693) `PRINT_STRING_IN_STRING_NOW`
- [ ] [`038E`](src/game/scm_vm.cpp#L8933) `DRAW_RECT`
- [ ] [`03E0`](src/game/scm_vm.cpp#L10524) `SET_TEXT_DRAW_BEFORE_FADE`
- [ ] [`03E3`](src/game/scm_vm.cpp#L8901) `SET_SPRITES_DRAW_BEFORE_FADE`
- [ ] [`03E7`](src/game/scm_vm.cpp#L8905) `FLASH_HUD_OBJECT`
- [ ] [`03F0`](src/game/scm_vm.cpp#L10513) `USE_TEXT_COMMANDS`
- [ ] [`0434`](src/game/scm_vm.cpp#L6670) `START_CREDITS`
- [ ] [`045A`](src/game/scm_vm.cpp#L10551) `DISPLAY_TEXT_WITH_NUMBER`
- [ ] [`045B`](src/game/scm_vm.cpp#L10551) `DISPLAY_TEXT_WITH_2_NUMBERS`
- [ ] [`0513`](src/game/scm_vm.cpp#L10673) `PRINT_HELP_FOREVER_WITH_NUMBER`
- [ ] [`059C`](src/game/scm_vm.cpp#L10582) `SET_ONSCREEN_COUNTER_FLASH_WHEN_FIRST_DISPLAYED`
- [ ] [`060D`](src/game/scm_vm.cpp#L10525) `SET_TEXT_DROPSHADOW`
- [ ] [`06D5`](src/game/scm_vm.cpp#L10877) `CREATE_CHECKPOINT`
- [ ] [`074B`](src/game/scm_vm.cpp#L8931) `DRAW_SPRITE_WITH_ROTATION`
- [ ] [`075B`](src/game/scm_vm.cpp#L11927) `SET_RADAR_ZOOM`
- [ ] [`076F`](src/game/scm_vm.cpp#L10668) `IS_MESSAGE_BEING_DISPLAYED`
- [ ] [`07BF`](src/game/scm_vm.cpp#L12006) `SET_BLIP_ALWAYS_DISPLAY_ON_ZOOMED_RADAR`
- [ ] [`07FC`](src/game/scm_vm.cpp#L10551) `DISPLAY_TEXT_WITH_FLOAT`
- [ ] [`081C`](src/game/scm_vm.cpp#L10525) `SET_TEXT_EDGE`
- [ ] [`0888`](src/game/scm_vm.cpp#L7449) `ADD_BLIP_FOR_DEAD_CHAR`
- [ ] [`0890`](src/game/scm_vm.cpp#L10583) `SET_TIMER_BEEP_COUNTDOWN_TIME`
- [ ] [`08FB`](src/game/scm_vm.cpp#L12026) `SET_COORD_BLIP_APPEARANCE`
- [ ] [`0904`](src/game/scm_vm.cpp#L11919) `GET_HUD_COLOUR`
- [ ] [`0912`](src/game/scm_vm.cpp#L10472) `SET_MESSAGE_FORMATTING`
- [ ] [`0937`](src/game/scm_vm.cpp#L10501) `DRAW_WINDOW`
- [ ] [`0989`](src/game/scm_vm.cpp#L10473) `SET_HELP_MESSAGE_BOX_SIZE`
- [ ] [`0996`](src/game/scm_vm.cpp#L10890) `SET_CHECKPOINT_HEADING`
- [ ] [`09A3`](src/game/scm_vm.cpp#L8907) `DRAW_CROSSHAIR`
- [ ] [`09C1`](src/game/scm_vm.cpp#L10683) `ADD_NEXT_MESSAGE_TO_PREVIOUS_BRIEFS`
- [ ] [`09EE`](src/game/scm_vm.cpp#L10615) `FORCE_BIG_MESSAGE_AND_COUNTER`
- [ ] [`09FD`](src/game/scm_vm.cpp#L10494) `GET_STRING_WIDTH`
- [ ] [`0A08`](src/game/scm_vm.cpp#L10484) `GET_STRING_WIDTH_WITH_NUMBER`
- [ ] [`0A2C`](src/game/scm_vm.cpp#L8908) `DRAW_SUBTITLES_BEFORE_FADE`
- [ ] [`0A2D`](src/game/scm_vm.cpp#L10474) `DRAW_ODDJOB_TITLE_BEFORE_FADE`
- [ ] [`0A40`](src/game/scm_vm.cpp#L8918) `CREATE_USER_3D_MARKER`
- [ ] [`0A41`](src/game/scm_vm.cpp#L8926) `REMOVE_USER_3D_MARKER`

<a id="bereich-11"></a>
## Audio and conversations (16)

- [ ] [`018C`](src/game/scm_vm.cpp#L10369) `ADD_ONE_OFF_SOUND`
- [ ] [`041E`](src/game/scm_vm.cpp#L9239) `SET_RADIO_CHANNEL`
- [ ] [`051E`](src/game/scm_vm.cpp#L9217) `GET_RADIO_CHANNEL`
- [ ] [`07B1`](src/game/scm_vm.cpp#L11831) `GET_BEAT_PROXIMITY`
- [ ] [`089B`](src/game/scm_vm.cpp#L10293) `IS_PLAYER_IN_POSITION_FOR_CONVERSATION`
- [ ] [`0952`](src/game/scm_vm.cpp#L11848) `PRELOAD_BEAT_TRACK`
- [ ] [`0953`](src/game/scm_vm.cpp#L11852) `GET_BEAT_TRACK_STATUS`
- [ ] [`0954`](src/game/scm_vm.cpp#L11855) `PLAY_BEAT_TRACK`
- [ ] [`097B`](src/game/scm_vm.cpp#L10371) `REPORT_MISSION_AUDIO_EVENT_AT_OBJECT`
- [ ] [`09A4`](src/game/scm_vm.cpp#L10262) `SET_UP_CONVERSATION_NODE_WITH_SPEECH`
- [ ] [`09AA`](src/game/scm_vm.cpp#L10263) `SET_UP_CONVERSATION_END_NODE_WITH_SPEECH`
- [ ] [`09F1`](src/game/scm_vm.cpp#L10372) `REPORT_MISSION_AUDIO_EVENT_AT_CHAR`
- [ ] [`09F7`](src/game/scm_vm.cpp#L10373) `REPORT_MISSION_AUDIO_EVENT_AT_CAR`
- [ ] [`0A18`](src/game/scm_vm.cpp#L10264) `SET_UP_CONVERSATION_NODE_WITH_SCRIPTED_SPEECH`
- [ ] [`0A26`](src/game/scm_vm.cpp#L9220) `SET_RADIO_TO_PLAYERS_FAVOURITE_STATION`
- [ ] [`0A3C`](src/game/scm_vm.cpp#L10265) `SET_UP_CONVERSATION_END_NODE_WITH_SCRIPTED_SPEECH`

<a id="bereich-12"></a>
## Streaming and scripts (10)

- [ ] [`0390`](src/game/scm_vm.cpp#L8887) `LOAD_TEXTURE_DICTIONARY`
- [ ] [`0776`](src/game/scm_vm.cpp#L5849) `REQUEST_IPL`
- [ ] [`0777`](src/game/scm_vm.cpp#L5850) `REMOVE_IPL`
- [ ] [`0778`](src/game/scm_vm.cpp#L5851) `REMOVE_IPL_DISCREETLY`
- [ ] [`07D3`](src/game/scm_vm.cpp#L11329) `REGISTER_SCRIPT_BRAIN_FOR_CODE_USE`
- [ ] [`07E4`](src/game/scm_vm.cpp#L6464) `GET_MODEL_DIMENSIONS`
- [ ] [`0884`](src/game/scm_vm.cpp#L11330) `REGISTER_ATTRACTOR_SCRIPT_BRAIN_FOR_CODE_USE`
- [ ] [`08E8`](src/game/scm_vm.cpp#L7256) `ATTACH_ANIMS_TO_MODEL`
- [ ] [`0928`](src/game/scm_vm.cpp#L11337) `ALLOCATE_STREAMED_SCRIPT_TO_RANDOM_PED`
- [ ] [`0929`](src/game/scm_vm.cpp#L11338) `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT`

<a id="bereich-13"></a>
## Gameplay and statistics (60)

- [ ] [`015D`](src/game/scm_vm.cpp#L6693) `SET_TIME_SCALE`
- [ ] [`01F9`](src/game/scm_vm.cpp#L7694) `START_KILL_FRENZY`
- [ ] [`02ED`](src/game/scm_vm.cpp#L11462) `SET_COLLECTABLE1_TOTAL`
- [ ] [`030C`](src/game/scm_vm.cpp#L11899) `PLAYER_MADE_PROGRESS`
- [ ] [`030D`](src/game/scm_vm.cpp#L11900) `SET_PROGRESS_TOTAL`
- [ ] [`0318`](src/game/scm_vm.cpp#L11914) `REGISTER_MISSION_PASSED`
- [ ] [`03BF`](src/game/scm_vm.cpp#L6954) `SET_EVERYONE_IGNORE_PLAYER`
- [ ] [`03C7`](src/game/scm_vm.cpp#L6788) `SET_WANTED_MULTIPLIER`
- [ ] [`0424`](src/game/scm_vm.cpp#L5266) `ARE_MEASUREMENTS_IN_METRES`
- [ ] [`042C`](src/game/scm_vm.cpp#L11461) `SET_TOTAL_NUMBER_OF_MISSIONS`
- [ ] [`0445`](src/game/scm_vm.cpp#L4759) `ARE_ANY_CAR_CHEATS_ACTIVATED`
- [ ] [`045C`](src/game/scm_vm.cpp#L4823) `FAIL_CURRENT_MISSION`
- [ ] [`0572`](src/game/scm_vm.cpp#L6305) `SET_ALL_TAXIS_HAVE_NITRO`
- [ ] [`058C`](src/game/scm_vm.cpp#L11901) `GET_PROGRESS_PERCENTAGE`
- [ ] [`0595`](src/game/scm_vm.cpp#L10937) `REGISTER_ODDJOB_MISSION_PASSED`
- [ ] [`06C8`](src/game/scm_vm.cpp#L7155) `SET_LA_RIOTS`
- [ ] [`06D7`](src/game/scm_vm.cpp#L6782) `SWITCH_RANDOM_TRAINS`
- [ ] [`06F1`](src/game/scm_vm.cpp#L5374) `LIMIT_TWO_PLAYER_DISTANCE`
- [ ] [`06F2`](src/game/scm_vm.cpp#L5393) `RELEASE_TWO_PLAYER_DISTANCE`
- [ ] [`06F3`](src/game/scm_vm.cpp#L5375) `SET_PLAYER_PLAYER_TARGETTING`
- [ ] [`06FA`](src/game/scm_vm.cpp#L5376) `SET_PLAYERS_CAN_BE_IN_SEPARATE_CARS`
- [ ] [`0746`](src/game/scm_vm.cpp#L9181) `SET_RELATIONSHIP`
- [ ] [`0747`](src/game/scm_vm.cpp#L9182) `CLEAR_RELATIONSHIP`
- [ ] [`07A8`](src/game/scm_vm.cpp#L6176) `SET_AREA51_SAM_SITE`
- [ ] [`07E8`](src/game/scm_vm.cpp#L9183) `IS_RELATIONSHIP_SET`
- [ ] [`0828`](src/game/scm_vm.cpp#L5764) `SET_MAX_FIRE_GENERATIONS`
- [ ] [`084D`](src/game/scm_vm.cpp#L6187) `ACTIVATE_INTERIOR_PEDS`
- [ ] [`0867`](src/game/scm_vm.cpp#L7064) `IS_PROCEDURAL_INTERIOR_ACTIVE`
- [ ] [`08A8`](src/game/scm_vm.cpp#L8906) `SET_ALWAYS_DRAW_3D_MARKERS`
- [ ] [`08AC`](src/game/scm_vm.cpp#L11441) `SET_GANG_WARS_TRAINING_MISSION`
- [ ] [`08B1`](src/game/scm_vm.cpp#L6696) `SET_NIGHT_VISION`
- [ ] [`08B2`](src/game/scm_vm.cpp#L6696) `SET_INFRARED_VISION`
- [ ] [`08DD`](src/game/scm_vm.cpp#L4926) `SWITCH_DEATH_PENALTIES`
- [ ] [`08DE`](src/game/scm_vm.cpp#L4927) `SWITCH_ARREST_PENALTIES`
- [ ] [`08E1`](src/game/scm_vm.cpp#L6434) `FIND_NUMBER_TAGS_TAGGED`
- [ ] [`08EA`](src/game/scm_vm.cpp#L11442) `SET_CREATE_RANDOM_GANG_MEMBERS`
- [ ] [`08F8`](src/game/scm_vm.cpp#L10614) `SHOW_UPDATE_STATS`
- [ ] [`090D`](src/game/scm_vm.cpp#L11436) `CLEAR_SPECIFIC_ZONES_TO_TRIGGER_GANG_WAR`
- [ ] [`0923`](src/game/scm_vm.cpp#L6271) `SWITCH_AMBIENT_PLANES`
- [ ] [`0950`](src/game/scm_vm.cpp#L11581) `SET_UP_SKIP`
- [ ] [`0970`](src/game/scm_vm.cpp#L4933) `FORCE_DEATH_RESTART`
- [ ] [`0974`](src/game/scm_vm.cpp#L4936) `RESET_STUFF_UPON_RESURRECTION`
- [ ] [`0983`](src/game/scm_vm.cpp#L11443) `SET_ONLY_CREATE_GANG_MEMBERS`
- [ ] [`098A`](src/game/scm_vm.cpp#L7142) `SET_GUNSHOT_SENSE_RANGE_FOR_RIOT2`
- [ ] [`0997`](src/game/scm_vm.cpp#L11460) `SET_MISSION_RESPECT_TOTAL`
- [ ] [`09A6`](src/game/scm_vm.cpp#L11929) `SHOW_BLIPS_ON_ALL_LEVELS`
- [ ] [`09AF`](src/game/scm_vm.cpp#L11582) `SET_UP_SKIP_AFTER_MISSION`
- [ ] [`09BF`](src/game/scm_vm.cpp#L6192) `SET_FORCE_RANDOM_CAR_MODEL`
- [ ] [`09E0`](src/game/scm_vm.cpp#L11583) `SET_UP_SKIP_FOR_SPECIFIC_VEHICLE`
- [ ] [`09E4`](src/game/scm_vm.cpp#L6177) `SET_AIRCRAFT_CARRIER_SAM_SITE`
- [ ] [`09E6`](src/game/scm_vm.cpp#L11447) `ENABLE_BURGLARY_HOUSES`
- [ ] [`09F5`](src/game/scm_vm.cpp#L10333) `SHUT_ALL_CHARS_UP`
- [ ] [`09F8`](src/game/scm_vm.cpp#L5360) `DO_WEAPON_STUFF_AT_START_OF_2P_GAME`
- [ ] [`0A13`](src/game/scm_vm.cpp#L7130) `MANAGE_ALL_POPULATION`
- [ ] [`0A35`](src/game/scm_vm.cpp#L11584) `SET_UP_SKIP_FOR_VEHICLE_FINISHED_BY_SCRIPT`
- [ ] [`0A3D`](src/game/scm_vm.cpp#L7147) `ACTIVATE_PIMP_CHEAT`
- [ ] [`0A43`](src/game/scm_vm.cpp#L7152) `GET_RID_OF_PLAYER_PROSTITUTE`
- [ ] [`0A46`](src/game/scm_vm.cpp#L11246) `SWITCH_OBJECT_BRAINS`
- [ ] [`0A48`](src/game/scm_vm.cpp#L8295) `ALLOW_PAUSE_IN_WIDESCREEN`
- [ ] [`0A4B`](src/game/scm_vm.cpp#L8292) `IS_PC_USING_JOYPAD`

<a id="bereich-14"></a>
## Shops and menus (4)

- [ ] [`075D`](src/game/scm_vm.cpp#L11001) `LOAD_PRICES`
- [ ] [`0790`](src/game/scm_vm.cpp#L11069) `BUY_ITEM`
- [ ] [`08C8`](src/game/scm_vm.cpp#L11010) `ADD_PRICE_MODIFIER`
- [ ] [`0942`](src/game/scm_vm.cpp#L11058) `HAS_PLAYER_BOUGHT_ITEM`

<a id="bereich-15"></a>
## Math (1)

- [ ] [`05A5`](src/game/scm_vm.cpp#L5289) `DO_2D_RECTANGLES_COLLIDE`
