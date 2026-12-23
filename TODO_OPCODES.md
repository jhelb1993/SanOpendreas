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
| Done | 1038 | 384 | Implemented for the platform's supported gameplay. Documented shortcuts still apply. |
| Partial | 183 | 533 | Some behaviour is missing or simplified, including placeholder handlers. |
| Open | 0 | 0 | The required platform behaviour is missing. |
| Unverified | 408 | 712 | Platform support has not been reviewed. |

Edit the platform cells as support changes. Run `node tools/scm_partial_list.mjs --write` to refresh the inventory and handler links. Use `--check` to verify it without writing. Stock no-ops and unsupported commands carry N/A on both platforms.

### Automated PC verification

Run `make -j4 scm-verify` to execute [the core bytecode tests](tools/tests/scm_core.cpp) without game assets. These tests check the shared VM on Linux. They leave DS hardware and host-dependent behaviours for separate review. After reviewing new cases, `make -j4 scm-review-core` can promote matching unverified PC entries. The expected stock IDs are listed below.

```text
0000-0002 0004-003C 0042-0046 004D-004E 0050-0051 0058-0099 00D6
01BD 01FB 0208-0209 02F6-02F7 03A4 0425 042D 04A3-04A4 04AE-04B7 0509-050A
059D-059E 05A4 05A9-05AA 05AD-05AE 0604 0656 06D1-06D2 0844-0847 0871-0872
08B4-08C5 08F9-08FA 098B-098C 09A9 09BD-09BE 0A4E
```

### Gameplay verification

Run `make -j4 scm-verify-gameplay` with the original game files in `game/`. This checks that the VM fixtures execute all 93 reviewed commands. The PC ratings also account for the gameplay code that uses their results. Run the Linux walk test with `PC_TEST_DRIVE=1 PC_TEST_RULES=1 PC_TEST_SCM_MENU=1` for the HUD pixel checks.

| PC | Stock IDs | Behaviour and limitations |
|---|---|---|
| Done | 014E 014F 0151 0396 03C3 03C4 04F7 | Timers and four counter slots read live variables in the offline HUD. |
| Done | 0169 016A 016B | The offline renderer applies the VM fade colour and opacity across the full viewport. |
| Done | 016C 016D 01F6 0414 08DF 08E0 | Death and arrest use script restart points, overrides and hospital fee rules. |
| Done | 0180 01F5 | Mission flag storage and single-player character lookup. |
| Done | 0340 0342 03E4 | Script text colour, centring and right alignment reach the shared label renderer. |
| Done | 03E5 03E6 0512 08FE 0A44 | Timed and persistent GXT help, clearing, visibility and minigame filtering. |
| Done | 0468 04C1 | Vehicle damage cause reset and script roadblock removal. |
| Done | 0485 059A 0800 0A49 0A4D | Platform, regional build and local two-player checks. Online play is separate. |
| Done | 057E 0581 0826 09B9 09BA 0A19 | Stadium gang-war exclusion and HUD, radar, vehicle, zone and scripted area visibility. |
| Done | 05B0 07D6 07D7 | Line intersections and mixed local/global equality. |
| Done | 0616 0643 0646 07A4 | Closing, repeating and querying nested VM task sequences. Individual tasks have separate ratings. |
| Done | 0632 06C9 06EE 06EF 07AF 07F6 07FD 092B | Group removal, membership, leader and member queries against the shared group pool. |
| Done | 06AF 07CC 0881 0901 0992 | Offline sprint, vehicle entry, fire, jump and weapon cycling input gates. |
| Done | 0701 0951 | Disarm the current thread skip handler or clear the VM trip request. |
| Done | 0732 0733 0734 | Ambient and police model selection consult the suppression table. |
| Done | 0781 0782 | Weapon inventory slot and model lookups. |
| Done | 08AB 0926 | Loaded slot and active instance queries, including an absent archive and two live instances. |
| Done | 08C9 | Remove the price override used by the VM shop price calculation. |
| Done | 01FA | Player kills and wrecks feed the frenzy counter once per fatal transition. |
| Done | 02D0 02D1 031A 06F5 0973 0976 | Script fires share the live fire pool. FX rendering reads active slots directly, including immediate removal. |
| Done | 03B7 | Offline movement, vehicle updates and scene drawing pause while the VM continues. |
| Done | 09FA | Closing the save menu or in-game server browser raises the frontend return flag for one VM update. |
| Done | 0435 0436 043C | The HUD scrolls GXT credits on the VM clock. Fade policy scales local mission music. |
| Done | 0607 0995 | The host keeps all path sectors resident. Releasing a request clears its bounds and unmarking restores pedestrian routing. |
| Done | 0719 071A 0A47 | Scripted dialogue plays through the voice mixer with optional captions. The host checks node identity and player responses. |
| Done | 099D 09F0 0A39 | Night vision uses a green overlay. Vehicle camera mode and model overrides feed the chase camera. |
| Done | 0A36 | Offline skip waits for scene and ground checks. The script consumes the fade-in notification once. |
| Done | 03D8 03D9 | The offline host pauses gameplay for eight slots. First presentation acknowledges the request. Saving and cancelling both return to the VM. |
| Partial | 0A3F | The VM tracks co-op script mode and frenzy status. The offline host lacks a second playable character. |

### Host verification

Run `make -j4 scm-verify-host` on Linux with a graphics context and game files in `game/`. The walk test executes 512 stock commands against the PC gameplay host. These ratings do not change NDS/DSi coverage.

| PC | Stock IDs | Behaviour and limitations |
|---|---|---|
| Done | 03FD | Delay the driving axis by zero through nine samples. Preserve history when changing delay and clear it when controls lock. |
| Partial | 052C | Set camera sway strength independently of network drunk statistics. Rendering uses the local camera effect. |
| Done | 098A | Mission actors hear shots within the configured 3D radius. Zero restores normal perception. Ambient listeners retain their 45 m radius. |
| Done | 0770 | Sets and clears priority per actor for offline weapon lock-on. Online aiming stays manual. |
| Done | 0702 0703 07A6 08E1 | Stock tag centres, area completion, setting and clearing tags, and the global count share spray progress with SWEET1. |
| Partial | 0053 | Repositions the existing primary player. Does not construct a second player. |
| Done | 0109 010A 010B 0256 055E 055F 0945 | Player state, money comparisons, health and armour limits. |
| Done | 0317 042E 0582 0623 0624 0625 0626 0627 0628 062A 0653 0A10 0A1F | Session statistics, best results, signed changes and silent updates. The HUD uses numeric stat IDs. |
| Partial | 0998 | Records mission respect in stat 224 and posts the change. Recruitment still reads a separate mission progress field. |
| Done | 07D0 0835 088E | Weekday, calendar date and next day including the days passed stat. |
| Done | 076A 076B 0874 | Zone dealer strength and population race mask. |
| Partial | 00A5 01C8 | Only loaded vehicle and pedestrian models are available. A passenger may remain outside if no suitable seat is free. |
| Done | 00A6 00A9 03C0 056D 056E 0686 | Vehicle deletion, idle orders, passenger vehicle lookup, entity existence and attachment state. |
| Done | 03CC 03CD 03CE 06FC | Stationary vehicle detection, check ownership and removal. |
| Partial | 03F3 | Explicit paint indices are returned. Default RGB paints have no palette index. |
| Done | 08EC 0969 096D 096E 096F | IDE class, handling flags and fitted upgrade slots. |
| Done | 02A8 04CE 0570 | Coordinate and contact markers preserve sprite and short range flags. |
| Partial | 09AC | Stores the frontend flag. PC lacks a full frontend map that consumes it. |
| Done | 0615 061B 06B2 06B3 09C2 | Sequence allocation and release, searchlight deletion and existence, forced frenzy failure. |
| Done | 08A9 090F 0910 | Resolve MAIN declarations by name and length. Buffer programs use archive indices. A release waits for the last running instance and a fresh request cancels it. |
| Done | 00A3 00A4 01A1 01A2 01A3 01A4 01A5 01A6 01A7 01A8 01A9 01AA 02A0 | Character bounds and stopped states use actual movement or the occupied vehicle. |
| Done | 00EC 00ED 00EE 00EF 00F0 00F1 00FF 0100 0101 0102 0103 | Character location checks combine independent radii, travel mode and movement. |
| Done | 00F2 00F3 00F4 0104 0105 0106 0202 0203 0204 0205 0206 0207 0471 0472 0473 0474 0475 0476 | Relative character, vehicle and object checks apply the travel mode to the first actor. |
| Done | 00B0 00B1 01AB 01AC 01AD 01AE 01AF 01B0 01C1 | Vehicle bounds and stopped tests include lateral and vertical velocity. |
| Done | 04E5 04E6 04E9 04EA 08E3 08E4 | Object location, rectangular and angled bounds reject deleted handles. |
| Done | 05F6 05F7 05F8 05F9 05FA 05FB 05FC 05FD 05FE 05FF 0600 0601 | Angled character bounds in two and three dimensions with travel and stopped variants. |
| Partial | 0107 029B | Positive model IDs use the existing placement renderer. Negative SCM model references are unresolved. Base alignment for 0107 needs resident collision bounds. |
| Done | 0108 01C4 01C7 03CA 09CC | Object lifetime, release grace period, retention and model checks. |
| Done | 0176 0177 01BB 01BC 035C 0400 0685 07C3 07C4 | Position, heading, offsets, attachment state and quaternion transforms. |
| Done | 0381 038C 0550 059F 05A1 05A2 05A6 05A8 095B | Linear and angular velocity, speed, freezing and uprooted state. |
| Partial | 0382 0392 04DA | Static and frozen props enter the collision grid. Moving props use a swept ground and wall probe. Collision history does not cover every contact between moving bodies. |
| Done | 0566 071E 071F 0750 08E9 0900 | Interior and visibility filters, health, stealable state and clearing the last weapon hit. |
| Partial | 0723 07F7 | Breaking a prop removes its mesh and collision. Impact damage uses a breakable flag and a speed threshold instead of model-specific damage effects. |
| Done | 0796 0797 0798 0799 0916 | Hoist length, pickup eligibility, load handles and release. The test checks a real object load. |
| Done | 0837 0839 083A | Clip matching and normalized animation time for clips in loaded animation blocks. |
| Done | 094A | Accrue at the previous rate before changing it. Payout requires leaving and re-entering the pickup radius. |
| Done | 0137 0441 097D 09E1 | Vehicle model checks, paint combination counts from carcols.dat and model prices from handling.cfg. |
| Done | 039F 0407 06BE 0731 077D 07C5 07C6 083F | Facing, local offsets, pitch, roll, upright value and normalized quaternion round trips on a live vehicle. |
| Done | 0519 09B0 09CB | Hold the vehicle during simulation, filter player entry and test the requested pair of collision bodies. |
| Partial | 04F1 0574 0587 | Collision loading and pending state use the shared near grid. There is no independent remote vehicle collision streamer. |
| Partial | 0840 | Vehicle area filters drawing, entry and simulation. Some traffic and contact queries still share a single area. |
| Partial | 00A7 02C2 0704 0987 | NPC orders use different arrival radii and racing speed. The road follower and forward blocker search approximate CCarCtrl. |
| Partial | 0428 0466 0477 04BD 0714 073B | Road grade filters, lane offsets, passing and temporary control inputs use the portable traffic model. Convoy cars suppress passing without full group coordination. |
| Done | 048B 04E0 | Per-car route random seed and direct approach distance for script drivers. |
| Partial | 014B 014C 09E2 01C3 | Generators support limited or repeated spawns, colours, plates, alarms and locks. They require resident models and use distance-based release. |
| Done | 07C0 07C1 0873 05EC 05ED 05EE 060E 06C5 | Asynchronous requests, pause, resume, stop, finish and release use the shared carrec.img bank. The archive must be present. |
| Partial | 05EB | Playback samples recorded poses and velocity. Pedals and wheel animation are not fully reproduced. |
| Partial | 068B | Exit tasks cover ordinary script passengers and the player. Special crews are unavailable. |
| Done | 07FF 07F5 0803 09FE | Install, query, independently control and lower four hydraulic suspension levels. |
| Done | 08A5 079F 0898 | Vehicle lift permission, crane input mask and crane exit use the shared hoist state. The fixture lifts and releases a car. |
| Partial | 0683 0684 0897 | Linked vehicles inherit the parent transform and accept a release impulse. Contacts with props and linked body physics are simplified. |
| Partial | 08A4 098D | Component travel is clamped and queryable. Model-specific component meshes still need motion. |
| Partial | 021B 0299 02B9 02FA 0360 0361 03B0 03B1 | IPL garage activation, target, type and timed door states drive service and queries. World door meshes and collision do not follow the lift yet. |
| Done | 0294 093A 0A15 | Per-car spray permission, free garage service and a one-shot respray result after a successful repair. |
| Partial | 06D8 | Creates linked consists on the nearest loaded track. All models must be resident and fit in the host pool. |
| Done | 06DC 06DD 06DE 078A 07C7 09E3 07BD 07BE | Signed speed, cruise, indexed carriage and tail queries, track placement, direction, deletion and distance-based retirement. |
| Done | 0A06 0A07 | Check the immediate station or skip to the next unlocked stop using the stock main line and city progress. |
| Partial | 0981 09CF | Detect sustained curve overload and brake for stations. Off-rail dynamics and station dwell times are simplified. |
| Done | 04D0 04D1 04DF 0853 07BB | Helicopter heading lock, release, stabilisation, arrival distance and speed boost feed the flight controller. |
| Partial | 0727 0726 0780 04A2 0743 0564 | Helicopters track moving targets, hover, land and explode on impact. Direct flight lacks obstacle avoidance and full crash dynamics. |
| Done | 0788 0789 078B | Helicopter winches use the shared hook simulation. Tested empty, carrying a vehicle and after release. |
| Done | 02D4 02DB 0323 | Boat engine stop, cruise speed and anchor with course resumption. |
| Partial | 02D3 | Steers across water towards coordinates and stops at land. No route around intervening shores. |
| Partial | 04D2 070F 0710 | Shared aircraft courses, heading and pursuit use bounded turns and climb rates without full terrain avoidance. |
| Done | 0745 08E6 091F | Airborne start, reversible landing gear and continuous travel query. |
| Done | 00DD 00DF 0448 0449 044B 047A 04A7 04A9 04AB 04C8 056C 0602 09AE | Seat and vehicle class queries use the occupied model, including trains and police vehicles. |
| Done | 0811 09DE | The active vehicle includes a pending entry before the seat is occupied. Cancelling the task clears that reference. |
| Done | 0560 09C9 0362 | Select a resident pedestrian model, assign the driver seat and detach immediately at the seat or at explicit coordinates. |
| Partial | 04F0 0588 | Per-character collision loading flags use the pending player grid. Distant characters have no independent streaming region. |
| Partial | 0547 095D | Use transformed vehicle bounds and the pedestrian capsule. No detailed wheel contacts or history of recent impacts. |
| Done | 0A1B 0179 023B | Shared capsule and object tests respect collision flags, posture, vehicle occupancy and area. |
| Done | 08AD 094B 094C | Nearest IPL entrance sets the destination area and records the entrance name, position and angle for the character. |
| Done | 02F2 04C4 0737 | Actor model, transformed local offsets and held-object ownership use live host state. |
| Done | 0611 0613 | Case-insensitive clip and normalized time queries cover native movement, script poses and protected animation tasks. INTRO2 checks SMOKE_RYD and EAT_VOMIT_P. |
| Done | 0812 | Protected clips keep the animation channel until completion or explicit cancellation. A replacement body clip waits through the protected interval. |
| Done | 070A 070B | Pickup uses the animated ped node and bone flags. Dropping releases the selected hand at the current pose with optional throw velocity. An unavailable rig falls back to an upright hand position. |
| Done | 069A | Object links compose offsets and rotations in parent order, including children of held objects. Reverse edges and non-finite transforms are rejected. |
| Done | 0618 | Nested sequence cursors retain released handles and advance across walking, shooting, timed waits, look resets and held final animation frames. Each child opcode keeps its own review. |
| Done | 062E | Direct task timers use host actor handles. Status follows the running sequence, current child, active animation and cancellation. |
| Done | 0687 0792 | Both cancel orders and release sequence ownership. Normal clearing blends the outgoing IFP pose into locomotion. Immediate clearing releases the pose at once. |
| Partial | 0668 | On-foot residents aim at 3D points and fire using weapon cadence, ammunition and collision traces. Player-controlled actors and ambient patrol slots lack this order. |
| Done | 0647 | Clearing the secondary look task releases the scripted head rotation without changing heading. |
| Partial | 034F 01C2 0350 | Release to the civilian pool or discard distant characters. Position hold suppresses ambient movement. Special police and combat behaviours differ. |
| Done | 0364 09ED | Shared sight checks use character positions, area, distance, line of sight and the optional forward cone. |
| Partial | 074F 080E | The shared priority window covers damage and threat responses. The full set of event sources and persistent reactions is missing. |
| Done | 0642 | Checks scripted attractor ownership, position, area and visibility. |
| Partial | 09C5 | Tracks map attractor users on script objects. Ambient street furniture lookup is unavailable. |
| Partial | 0A09 | Speech mute flags support resident and patrol handles. Ambient voice playback is not fully connected. |
| Partial | 0967 0968 | Start and selectively stop the facial talk clip. No independent facial blending or lip synchronisation. |
| Done | 05D3 05D4 0639 06BA | Straight-line walking with a movement mode and deadline, heading changes and facing another actor or a coordinate. |
| Partial | 05F5 0A2E | Resident pedestrians follow open path nodes with an arrival radius. A bounded search falls back to direct movement when it cannot find a closer edge. |
| Done | 05D9 06A8 0772 0850 0859 | Residents approach moving targets, follow a heading-relative offset or a footprint trail, walk abreast and approach the nearest vehicle side. |
| Done | 05BA 0638 05DE | Timed stands, staying in place and wandering along open pedestrian links. |
| Partial | 05B9 | The sequence timer delays the next command. A standalone pause does not suspend an existing order. |
| Done | 05BF 0677 0823 | Timed head tracking, alternating chat gestures and paired greetings with the requested animation block. |
| Done | 05DA 05DB | Residents run away from fixed points or tracked characters until timeout or safe distance. |
| Partial | 05DC 0751 | Local obstacle checks steer escape on foot. Long detours, vehicle acquisition and covering fire are missing. |
| Partial | 0673 | The actor faces the dive direction and uses timed fall and recovery. A dedicated moving dive is missing. |
| Partial | 0688 | Foot, seated and scripted scan flags gate resident threat checks. Patrol decisions use a separate controller. |
| Done | 02C1 03D3 04D3 06F8 | Ranked open road nodes with elevation, connected heading and failed lookup checks. |
| Done | 0633 0622 | Normal seat exit, immediate removal and scripted player rollout from a moving vehicle. |
| Partial | 05CF | Script residents finish the door exit and run towards the supplied point. The player transition is missing. |
| Partial | 05D1 05D2 06BB 07E7 | The current driver follows coordinate, wander and route orders with speed, model and style checks. Automatic vehicle acquisition and boarding are missing. |
| Done | 06C7 | Timed temporary driving action with driver checks, task status and cancellation. |
| Done | 06E2 074C | Walk to an object or a scripted attractor. The VM checks arrival and ownership. |
| Partial | 05C7 06B0 | ATM and seat actions use the current location or a scripted attractor. Ambient furniture lookup is missing. |
| Done | 05BD 05C3 05C4 05C5 05C8 | Play tired, cower, hands-up, crouch and scratch gestures with VM task identity. |
| Partial | 07E1 | The VM moves a resident through water and selects the swim action. Native swimming state queries still follow the player. |
| Done | 07FB 08E7 09B4 | Named, global and nearest flags gate IPL triggers and markers. Door transfers use the paired exit, heading and area. Scripted 08AD remains independent. |
| Done | 0395 | Clear ambient residents, traffic and released parked cars inside the sphere. Preserve mission actors, occupied vehicles, trains and active attachments. The VM also handles optional effects cleanup. |
| Partial | 03C5 | Place a random traffic model in a free space with the requested heading. No deferred parking-lot generator or distance retry. |
| Partial | 085A | Dispatch a loaded responder model along an open road with a timed stop. Crew deployment and medical treatment are missing. |
| Done | 0716 07F0 | Compare nearest damaged objects and search for any smashed object across the script pool and retired collision placements. |
| Done | 0994 | Resolve nearby permanent pedestrian wander exclusions independently from temporary path switches. Directed routes and vehicle links remain available. |
| Partial | 02EE | Query the heavy projectile pool, including rockets and satchels. Separate multiplayer grenade trajectories are not included. |
| Done | 06C3 0786 | Count area-matched script fires and burning vehicles in a sphere or box, excluding duplicate attached fires. |
| Done | 06D9 06DB | Delete complete mission consists or all consists, including released trains only for the latter. |
| Partial | 0917 | Named audio zone switches update box and sphere selection and ambient track playback. Distance attenuation inside spherical zones remains missing. |
| Done | 0188 06C4 | Track object and searchlight origins on the radar and detach the markers on deletion. |
| Done | 08DC | Resolve source areas from IPL placements. Project radar and world targets onto the bound door and restore the interior target for the matching branch. Failed bindings clear the link. |
| Done | 054C 0A2A | Load and replace the mission GXT table and compare the active help key case-insensitively. |
| Done | 00BB 00BC 01E5 | Queue subtitles or replace them immediately, including numeric substitutions, remembered text and expiry. |
| Done | 00BE 03D5 03D6 03EB 0A0E | Clear VM print queues by key, by title style, by subtitle channel or together. The HUD reads the queues directly. |
| Partial | 00BA 01E3 | Timed GXT titles and numeric formatting render on the script canvas. Styles share layouts and lack the special mission reward presentation. |
| Partial | 038D | Render centred, tinted TXD sprites in fade order. The HUD uploads one missing texture per frame, so bursts of single-frame draws can exceed the retry window. |
| Done | 03CF 03D0 03D1 03D2 040D | Load and retain SCRIPT samples or event banks in four slots, poll readiness and playback, and release slots independently. Missing samples use the VM timeout. |
| Done | 03D7 0949 097C 0A16 | Set world positions or follow characters, objects and vehicles through the positional mixer. Removed entities leave the last position intact. |
| Done | 0717 089C 08ED | Build actor-specific dialogue, enable or suspend it and clear only the matching conversation. Stop the active voice when interrupted. |
| Done | 0394 | Play either mission success tune once from the optional AA stream pack, then restore the background track. |
| Done | 0955 0991 | Stop or pause the beat stream without advancing the playback cursor while paused. Requires the optional BEATS pack. |
| Done | 081E 081F 0820 0A01 | Check the exact boat, plane, helicopter or car subtype from the vehicle IDE independently of mesh residency. |
| Partial | 0488 | Query the loaded model catalog. Definitions absent from the converted mesh catalog or outside supported ped and vehicle ranges can be missed. |
| Done | 023C 023D 0296 | Request named skins in slots 1 through 10, report actual cache residency and detach replaced or released skins without invalidating existing actors. |
| Done | 04E4 | Queue nearby collision records at the requested XY position without moving the active physics window. |
| Partial | 03CB 0A0B | Wait for bounded destination mesh and collision prefetch with optional heading bias. Full texture residency and completion beyond the time budget are not guaranteed. |
| Done | 06DA | Release mission ownership of trains while leaving the consist in the world. |
| Done | 0913 | Start a script.img child with its arguments and consume the full argument list even when the script is unavailable. |
| Done | 0864 098E | Update nearest group warp and case-insensitive named entrance flags. Scripted door transitions use linked destinations and return indoor followers on exit. |
| Done | 0335 0A14 | Apply free service and global respray restrictions to the shared garage quote before repair and payment. |
| Done | 09D4 | Suspend pursuit for 20 seconds, flash the previous stars and restore the previous minimum on a new offence during parole. |
| Done | 040C 09FB 0A0F 09C8 | Query the active GXT language and dialogue subtitle preference. Language changes are consumed by the next language check or read. |
| Done | 0417 | Launch the indexed mission as a separate mission thread using the parsed SA mission table. Individual campaign scripts still require their own host services. |
| Done | 0784 087B 08F7 0793 | Set, read and snapshot the independent texture and model keys of all 18 clothing slots. |
| Partial | 070D 0794 | Restore the full outfit state and rebuild torso, head, trousers and shoes from player.img. Accessories, tattoos and body morphs are pending. |
| Done | 0318 | Register the eight-byte mission key and increment the passed count independently of progress, respect and odd jobs. |
| Done | 030C 030D | Add progress points and set the total in the shared host stats. |
| Partial | 058C | Clamp progress at 100 percent. Custom script totals override the stock PC divisor of 187. |
| Done | 01C5 | Keep a script character out of mission cleanup until explicitly deleted or released. |
| Partial | 00D8 | Reset mission state, delete owned actors and objects, release cars and keep result messages until expiry. The cleanup list covers direct mission spawns. Ownership from child scripts and specialist pools still needs review. |
| Partial | 0A2B | Report the active viewport aspect ratio. The frontend has no independent widescreen preference. |
| Done | 0373 03C8 | Restore the gameplay orbit immediately behind or in front of the player using the active pedestrian or vehicle heading. |
| Partial | 02E4 06B9 02E7 | Stream the CUT description and four DAT camera curves from cuts.img. PROLOG1 and PROLOG3 stage animated actors, props and vehicles before playback and start the corresponding converted audio tracks. Other scenes lack general cast and sound coverage. |
| Done | 02E8 02E9 02EA 056A | Report elapsed milliseconds, completion and actual skips. Clear releases tracks and resets skip state. Missing scenes unblock the script without recording a skip. |
| Done | 0122 09E7 0A4C | Read driver horn input, player control including cutscene locks, and the vertical mouse inversion setting. |
| Done | 0241 0484 | Report active script remote control and its vehicle handle until release or destruction. |
| Done | 0458 | Check the nearest visible, targetable script object along the weapon ray, respecting intervening vehicles, actors and geometry. |
| Done | 0500 | Compare the model key in the requested clothing slot, including script changes and restored outfits. |
| Done | 0A3B | Clear the last static building hit by local gunfire for player zero. |
| Done | 03BC 03BD | Display up to 16 area-specific script cylinders. Independent slot IDs and generations prevent stale removal and collisions with checkpoints. |
| Done | 0761 0783 078C | Read item prices including overrides, category-specific metadata and eight-byte GXT keys from the VM shop and price tables. |
| Done | 004F 00D7 0459 | Start background scripts with or without arguments and terminate all active threads matching the case-insensitive script name. |
| Done | 038F 0391 | Bind up to 65 script sprite slots independently of multiplayer previews. Preload textures, share duplicate bindings and release unbound textures on the next HUD pass. |
| Done | 04ED 04EE 04EF | Queue animation libraries, report readiness after archive loading and release or cancel requests without invalidating active clips. |
| Done | 051B | Record the impacting vehicle for ramming and run-over damage. Gunfire remains attributed to the shooter. |
| Done | 054A | Suppress bullets for protected occupants without blocking blast damage or protecting the same actor on foot. |
| Done | 0A3A | Compare a static world hit from local gunfire against a model ID, including player and reset checks. |
| Done | 0297 0298 0806 | Reset and query 800 model counters for the local player. The total includes destroyed vehicles, as in CDarkel. Count fatal hits once and exclude rival and unowned script damage. |
| Done | 02CF | Branch across dry reachable ground within the generation and pool limits. Merge nearby ordinary fires and age released flames by strength. |
| Done | 0325 | Attach automobile flames to the transformed front light dummy. Fall back to the vehicle position without a usable dummy. Script ownership suppresses engine damage until release. |
| Done | 0326 | Follow the actor and apply elapsed burn damage with the IDE model defence multiplier, armour and fire immunity. Detach on removal. |
| Done | 055D | Block ignition, ongoing burn damage, Molotov and flamethrower hits for player zero. Turning protection off restores vulnerability. |
| Done | 0828 | Cap new fires at ignition. Changing the limit leaves existing generation budgets intact. |
| Done | 0980 | Extinguish active fires and stop burning vehicles in the current area within a 3D sphere. Retain extinguished script handles. |
| Done | 0986 | Release script handles without extinguishing active fires. Released fires survive removal of all script fires and expire independently. |
| Done | 0330 | Player zero can sprint without draining the existing reserve. Disabling the flag restores exhaustion. The 06AF sprint lock still takes priority. |

### Remaining PC reviews

| Review path | Unverified commands |
|---|---:|
| VM with no detected host dependency | 0 |
| VM with matching host methods | 0 |
| Host adapter review | 0 |
| Known partial behaviour on at least one platform | 408 |
| Missing implementation | 0 |

These categories follow the [reuse rules](#reusing-stock-commands). Run `node tools/scm_partial_list.mjs --audit` for individual IDs and host calls.

### PC gameplay priorities

These 408 unverified commands have a known limitation on at least one platform. P1 covers direct player interaction and mission flow, P2 covers world systems and progression, and P3 covers presentation and utilities. This is a suggested review order based on behaviour, not measured usage. Run `node tools/scm_partial_list.mjs --priorities` for the command names and dependencies.

| Priority | Gameplay area | Remaining | Stock IDs |
|---|---|---:|---|
| P1 | Combat, damage and deaths | 24 | 01F9 0321 0366 0480 04A5 05BE 0637 06E3 0762 0829 0841 0875 087E 0889 08DD 08FF 093B 0970 0982 099F 09B5 09CA 09F8 0A27 |
| P1 | Player input and recovery | 20 | 015B 0293 03EE 03EF 04E3 06DF 06F3 0858 0861 08D0 08DE 08F5 08F6 0960 0974 09D7 09EB 09FF 0A4A 0A4B |
| P1 | Pedestrians and AI tasks | 78 | 0245 02CB 0332 0337 0376 03A3 03FE 0433 0489 04C5 04F4 0503 0561 05C0 05C1 05C2 05C9 05D8 0603 060F 0619 061D 061E 0621 062F 0630 0631 0648 0655 065C 0680 06A5 06A9 06AC 06AD 06AE 06C2 06C8 06FF 0729 0749 074A 07A0 07A1 07A3 07A9 07B3 07BC 07C9 07CD 07E5 07E6 0804 0816 0817 083E 084D 085B 087D 08A0 0947 094D 094E 094F 0961 0978 09A0 09A1 09A7 09A8 09D5 09D6 09F2 09F4 09F6 0A13 0A1A 0A1D |
| P1 | Vehicles and traffic | 27 | 0216 02CA 0338 03A2 0572 0594 06FD 0705 0706 070C 0763 084E 085E 0878 08CB 08F2 08F3 0939 0975 099B 09AB 09BF 09C4 0A11 0A12 0A17 0A21 |
| P1 | Mission flow and streaming | 15 | 045C 0707 0776 0777 0778 07D3 07E4 0884 08E8 0928 0929 0950 09AF 09E0 0A35 |
| P2 | World, paths and objects | 72 | 015D 02C0 02CC 02DD 0327 0339 034D 034E 035D 0363 038A 03B6 03BA 0418 042B 0453 04B9 04D9 04E7 050E 053E 05A3 05A7 0606 0654 0681 0682 069B 072D 072E 073E 073F 0754 0755 075A 07DF 080A 0810 0815 0827 0830 0833 0836 0855 0866 0867 0876 088D 089E 08D2 08E5 08FD 0905 0906 0907 0908 0909 091C 092E 0971 0977 0984 0985 09A2 09C0 09C3 09FC 0A0A 0A24 0A3E 0A45 0A46 |
| P2 | Pickups, shops and progression | 24 | 02ED 0424 042C 0445 04A6 0517 0518 0595 06F1 06F2 06FA 075D 0790 08C8 08F8 0942 0958 0959 095A 0997 09E6 09F5 0A3D 0A43 |
| P2 | Special vehicles | 18 | 046E 048A 04D6 04DB 0541 06D7 070E 0715 0724 079D 079E 07A8 07F9 07FA 08A2 0923 09E4 0A1C |
| P2 | Camera, prompts and navigation | 77 | 00C2 0161 0167 01E4 0217 02A7 02FD 02FF 0302 0303 0308 032A 0341 0343 0344 0345 0348 0349 036D 0384 038E 03A1 03E0 03E3 03E7 03F0 041D 0454 045A 045B 0460 0463 0513 059C 060D 0679 067A 067B 067C 067D 067E 06E0 074B 075B 076F 07BF 07FC 081C 0822 0888 0890 08A8 08B1 08B2 08FB 0904 0912 0924 0937 093D 0944 0989 09A3 09A6 09AD 09C1 09EE 09EF 09FD 0A08 0A1E 0A2C 0A2D 0A2F 0A40 0A41 0A48 |
| P3 | Audio and cutscenes | 18 | 0244 041E 051E 07B1 089B 08D1 08F0 0952 0953 0954 097B 09A4 09AA 09F1 09F7 0A18 0A26 0A3C |
| P3 | Visual effects and textures | 30 | 024F 0390 04D5 064B 064C 064E 064F 0650 0669 066A 066B 066C 066D 066E 06B1 06B4 06B5 06B6 06B7 06BF 06C0 06C1 06CA 0883 08EB 0941 095C 09B8 09E5 0A02 |
| P3 | Utilities and credits | 5 | 00C3 00C4 0434 05A0 05A5 |

### PC adapter review by service

Run `node tools/scm_partial_list.mjs --adapters` for a TSV grouped by Sanny Builder class. The inherited column counts commands that may reach a virtual method without a PC override. Other cases include shared helpers, direct field access and DS-only differences. A shared dispatch branch can mention methods that only some commands use.

| Service | Inherited PC methods | Other cases | Total |
|---|---:|---:|---:|
| No remaining candidates | 0 | 0 | 0 |

## Reusing stock commands

The first matching rule wins. These estimates guide review and never change the platform ratings.

| Reuse | Commands | Evidence |
|---|---:|---|
| MISSING | 0 | Fallback, missing dispatch case or an Open platform review. |
| PARTIAL | 674 | Known shortcut in the VM or a Partial platform review. |
| SHARED | 276 | Both hosts reviewed as Done for the shared handler. |
| ADAPTER | 217 | Host access without a named call or a call without matching overrides on both hosts. |
| PORTABLE | 462 | Remaining candidates for reuse, pending platform review. |

PSP has no SCM runtime yet. Every row needs the VM. A + host flag indicates detected host access.
Run `node tools/scm_partial_list.mjs --audit` for a TSV of calls and virtual methods without explicit overrides.
The scan follows named VM helpers and local dispatch lambdas. It can miss indirect calls, include inactive build branches
or group multiple paths together. Inherited defaults can be valid. Verify behaviour with scripts before changing reviews.

## Zone queries

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0154`](src/game/scm_vm.cpp#L7770) | `IS_CHAR_IN_ZONE` | Done | Done | SHARED | VM + host |
| [`0583`](src/game/scm_vm.cpp#L7771) | `IS_PLAYER_IN_INFO_ZONE` | Done | Done | SHARED | VM + host |
| [`0843`](src/game/scm_vm.cpp#L9480) | `GET_NAME_OF_ZONE` | Done | Done | SHARED | VM + host |
| [`08F1`](src/game/scm_vm.cpp#L9481) | `GET_NAME_OF_INFO_ZONE` | Done | Done | SHARED | VM + host |
| [`07EF`](src/game/scm_vm.cpp#L7755) | `GET_CITY_FROM_COORDS` | Done | Done | SHARED | VM + host |
| [`0842`](src/game/scm_vm.cpp#L7756) | `GET_CITY_PLAYER_IS_IN` | Done | Done | SHARED | VM + host |
| [`0767`](src/game/scm_vm.cpp#L9502) | `SET_ZONE_POPULATION_TYPE` | Done | Done | SHARED | VM + host |
| [`08D3`](src/game/scm_vm.cpp#L7757) | `GET_CURRENT_POPULATION_ZONE_TYPE` | Done | Done | SHARED | VM + host |
| [`09B7`](src/game/scm_vm.cpp#L9501) | `SET_ZONE_NO_COPS` | Done | Done | SHARED | VM + host |
| [`00C0`](src/game/scm_vm.cpp#L9458) | `SET_TIME_OF_DAY` | Done | Done | SHARED | VM + host |

## Traffic and NPC host review

The Linux fixture `PC_TEST_SCM_PORT` exercises 22 stock commands. Five PC behaviours still need work. The fixture also exercises the related assignment command `060B` on a script pedestrian. Dedicated police actors do not consume that profile yet.

- `072F` checks the road graph, surface and nearby cars. The original camera and mission-entity exclusion tests are missing.
- `04F8` spawns police with an approach target. The vehicle variants share the pursuit controller and differ in speed and timing from the original.
- `0709` stores weighted responses. The NPC controller executes a subset of tasks and events.
- `0946` applies a torso reaction to ordinary NPCs. Player and officer reactions still have separate paths.
- `09B6` makes suspects visible to the ambient foot patrol. Vehicle patrols still prioritise the player.

## Vehicle model queries

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`081F`](src/game/scm_vm.cpp#L9665) | `IS_THIS_MODEL_A_PLANE` | Done | Done | SHARED | VM + host |
| [`0820`](src/game/scm_vm.cpp#L9666) | `IS_THIS_MODEL_A_HELI` | Done | Done | SHARED | VM + host |
| [`09B2`](src/game/scm_vm.cpp#L9651) | `GET_RANDOM_CAR_MODEL_IN_MEMORY` | Done | Done | SHARED | VM + host |
| [`0A01`](src/game/scm_vm.cpp#L9667) | `IS_THIS_MODEL_A_CAR` | Done | Done | SHARED | VM + host |

## Model streaming commands

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0247`](src/game/scm_vm.cpp#L9685) | `REQUEST_MODEL` | Done | Done | SHARED | VM + host |
| [`0248`](src/game/scm_vm.cpp#L9690) | `HAS_MODEL_LOADED` | Done | Done | SHARED | VM + host |
| [`0249`](src/game/scm_vm.cpp#L9696) | `MARK_MODEL_AS_NO_LONGER_NEEDED` | Done | Done | SHARED | VM + host |
| [`038B`](src/game/scm_vm.cpp#L9702) | `LOAD_ALL_MODELS_NOW` | Done | Done | SHARED | VM |
| [`0488`](src/game/scm_vm.cpp#L9663) | `IS_MODEL_AVAILABLE` | Partial | Done | PARTIAL | VM + host |
| [`07DE`](src/game/scm_vm.cpp#L9662) | `IS_MODEL_IN_CDIMAGE` | Partial | Done | PARTIAL | VM + host |

## Scene streaming commands

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`03AF`](src/game/scm_vm.cpp#L6788) | `SWITCH_STREAMING` | Done | Done | SHARED | VM |
| [`03CB`](src/game/scm_vm.cpp#L9714) | `LOAD_SCENE` | Partial | Done | PARTIAL | VM + host |
| [`04E4`](src/game/scm_vm.cpp#L9708) | `REQUEST_COLLISION` | Done | Done | SHARED | VM + host |
| [`0A0B`](src/game/scm_vm.cpp#L9715) | `LOAD_SCENE_IN_DIRECTION` | Partial | Done | PARTIAL | VM + host |

## Collision loading commands

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`04F0`](src/game/scm_vm.cpp#L8285) | `IS_CHAR_WAITING_FOR_WORLD_COLLISION` | Partial | Done | PARTIAL | VM + host |
| [`04F1`](src/game/scm_vm.cpp#L8286) | `IS_CAR_WAITING_FOR_WORLD_COLLISION` | Partial | Done | PARTIAL | VM + host |
| [`0574`](src/game/scm_vm.cpp#L8292) | `FREEZE_CAR_POSITION_AND_DONT_LOAD_COLLISION` | Partial | Done | PARTIAL | VM + host |
| [`0575`](src/game/scm_vm.cpp#L8294) | `FREEZE_CHAR_POSITION_AND_DONT_LOAD_COLLISION` | Done | Done | SHARED | VM + host |
| [`0587`](src/game/scm_vm.cpp#L8293) | `SET_LOAD_COLLISION_FOR_CAR_FLAG` | Partial | Done | PARTIAL | VM + host |
| [`0588`](src/game/scm_vm.cpp#L8295) | `SET_LOAD_COLLISION_FOR_CHAR_FLAG` | Partial | Done | PARTIAL | VM + host |

## Coordinate commands

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0972`](src/game/scm_vm.cpp#L6555) | `SET_CHAR_COORDINATES_NO_OFFSET` | Done | Done | SHARED | VM + host |
| [`088C`](src/game/scm_vm.cpp#L9160) | `SET_CAR_COORDINATES_NO_OFFSET` | Done | Done | SHARED | VM + host |

## Area commands

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0860`](src/game/scm_vm.cpp#L9530) | `SET_CHAR_AREA_VISIBLE` | Done | Done | SHARED | VM + host |
| [`0840`](src/game/scm_vm.cpp#L6629) | `SET_VEHICLE_AREA_VISIBLE` | Partial | Done | PARTIAL | VM + host |

## Entry and exit commands

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`08AD`](src/game/scm_vm.cpp#L9540) | `SET_CHAR_HAS_USED_ENTRY_EXIT` | Done | Done | SHARED | VM + host |
| [`094C`](src/game/scm_vm.cpp#L9546) | `GET_POSITION_OF_ENTRY_EXIT_CHAR_USED` | Done | Done | SHARED | VM + host |
| [`08DC`](src/game/scm_vm.cpp#L12762) | `SET_BLIP_ENTRY_EXIT` | Done | Done | SHARED | VM + host |
| [`0864`](src/game/scm_vm.cpp#L9795) | `ENABLE_ENTRY_EXIT_PLAYER_GROUP_WARPING` | Done | Done | SHARED | VM + host |
| [`098E`](src/game/scm_vm.cpp#L9564) | `SET_NAMED_ENTRY_EXIT_FLAG` | Done | Done | SHARED | VM + host |
| [`09B4`](src/game/scm_vm.cpp#L9572) | `SET_CLOSEST_ENTRY_EXIT_FLAG` | Done | Done | SHARED | VM + host |

## Contact queries

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0547`](src/game/scm_vm.cpp#L10056) | `IS_CHAR_TOUCHING_VEHICLE` | Partial | Done | PARTIAL | VM + host |
| [`0A1B`](src/game/scm_vm.cpp#L6462) | `IS_CHAR_TOUCHING_CHAR` | Done | Done | SHARED | VM + host |
| [`095D`](src/game/scm_vm.cpp#L6732) | `IS_CHAR_STUCK_UNDER_CAR` | Partial | Done | PARTIAL | VM + host |
| [`09CB`](src/game/scm_vm.cpp#L8128) | `IS_CAR_TOUCHING_CAR` | Done | Done | SHARED | VM + host |
| [`0897`](src/game/scm_vm.cpp#L10275) | `IS_VEHICLE_TOUCHING_OBJECT` | Partial | Done | PARTIAL | VM + host |
| [`0179`](src/game/scm_vm.cpp#L10275) | `IS_CHAR_TOUCHING_OBJECT` | Done | Done | SHARED | VM + host |
| [`023B`](src/game/scm_vm.cpp#L10275) | `IS_CHAR_TOUCHING_OBJECT_ON_FOOT` | Done | Done | SHARED | VM + host |

## Movement commands

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05D3`](src/game/scm_vm.cpp#L8651) | `TASK_GO_STRAIGHT_TO_COORD` | Done | Done | SHARED | VM + host |
| [`05F5`](src/game/scm_vm.cpp#L8651) | `TASK_FOLLOW_PATH_NODES_TO_COORD` | Partial | Done | PARTIAL | VM + host |
| [`0639`](src/game/scm_vm.cpp#L8653) | `TASK_TURN_CHAR_TO_FACE_CHAR` | Done | Done | SHARED | VM + host |
| [`06BA`](src/game/scm_vm.cpp#L8653) | `TASK_TURN_CHAR_TO_FACE_COORD` | Done | Done | SHARED | VM + host |
| [`0A2E`](src/game/scm_vm.cpp#L8694) | `TASK_FOLLOW_PATH_NODES_TO_COORD_WITH_RADIUS` | Partial | Done | PARTIAL | VM + host |

## Vehicle driving commands

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`00A7`](src/game/scm_vm.cpp#L8164) | `CAR_GOTO_COORDINATES` | Partial | Done | PARTIAL | VM + host |
| [`00A8`](src/game/scm_vm.cpp#L8214) | `CAR_WANDER_RANDOMLY` | Done | Done | SHARED | VM + host |
| [`02C2`](src/game/scm_vm.cpp#L8164) | `CAR_GOTO_COORDINATES_ACCURATE` | Partial | Done | PARTIAL | VM + host |
| [`05D1`](src/game/scm_vm.cpp#L8650) | `TASK_CAR_DRIVE_TO_COORD` | Partial | Done | PARTIAL | VM + host |
| [`05D2`](src/game/scm_vm.cpp#L8641) | `TASK_CAR_DRIVE_WANDER` | Partial | Done | PARTIAL | VM + host |
| [`0704`](src/game/scm_vm.cpp#L8124) | `CAR_GOTO_COORDINATES_RACING` | Partial | Done | PARTIAL | VM + host |
| [`07E7`](src/game/scm_vm.cpp#L8756) | `TASK_DRIVE_POINT_ROUTE_ADVANCED` | Partial | Done | PARTIAL | VM + host |

## Vehicle pursuit and formation handlers

Offline PC, Vita and 3DS patrols use 00AD for cruise speed, 00AE for
emergency driving and 00AF for ram and block missions (2–6).
Scripted road drivers support the four escort positions, adjustable
follow distance and moving targets. 06E1 and 00AF support road orders
including pursuit, interception, drive-by positioning and wandering.
Parking lacks final heading alignment. Flight, boat and recorded routes
are still missing from these two commands on the SDL backend.

00AF and 06E1 dispatch the named mission IDs 0–68. The DS uses local
roads and existing flight and boat controllers. Verify each mission
against its script before assuming PC parity. Parking uses final heading
alignment. Boat encounters and aerial combat use simplified behaviours.
A coordinate or recording mission needs an existing destination or track
unless a target vehicle supplies the destination.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`00AF`](src/game/scm_vm.cpp#L6794) | `SET_CAR_MISSION` | Partial | Done | PARTIAL | VM + host |
| [`05F1`](src/game/scm_vm.cpp#L8205) | `SET_CAR_ESCORT_CAR_LEFT` | Done | Done | SHARED | VM + host |
| [`05F2`](src/game/scm_vm.cpp#L8206) | `SET_CAR_ESCORT_CAR_RIGHT` | Done | Done | SHARED | VM + host |
| [`05F3`](src/game/scm_vm.cpp#L8207) | `SET_CAR_ESCORT_CAR_REAR` | Done | Done | SHARED | VM + host |
| [`05F4`](src/game/scm_vm.cpp#L8208) | `SET_CAR_ESCORT_CAR_FRONT` | Done | Done | SHARED | VM + host |
| [`06E1`](src/game/scm_vm.cpp#L8640) | `TASK_CAR_MISSION` | Partial | Done | PARTIAL | VM + host |
| [`07F8`](src/game/scm_vm.cpp#L8125) | `SET_CAR_FOLLOW_CAR` | Done | Done | SHARED | VM + host |
| [`0987`](src/game/scm_vm.cpp#L8126) | `GET_CAR_BLOCKING_CAR` | Partial | Done | PARTIAL | VM + host |

## Driving policy and recovery handlers

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`00AD`](src/game/scm_vm.cpp#L6671) | `SET_CAR_CRUISE_SPEED` | Partial | Done | PARTIAL | VM + host |
| [`0428`](src/game/scm_vm.cpp#L6654) | `SET_CAR_AVOID_LEVEL_TRANSITIONS` | Partial | Done | PARTIAL | VM + host |
| [`0466`](src/game/scm_vm.cpp#L6656) | `SET_CAR_STAY_IN_FAST_LANE` | Partial | Done | PARTIAL | VM + host |
| [`0477`](src/game/scm_vm.cpp#L8123) | `SET_CAR_TEMP_ACTION` | Partial | Done | PARTIAL | VM + host |
| [`04BD`](src/game/scm_vm.cpp#L6795) | `MARK_CAR_AS_CONVOY_CAR` | Partial | Done | PARTIAL | VM + host |
| [`04E0`](src/game/scm_vm.cpp#L6630) | `SET_CAR_STRAIGHT_LINE_DISTANCE` | Done | Done | SHARED | VM + host |
| [`06C7`](src/game/scm_vm.cpp#L8684) | `TASK_CAR_TEMP_ACTION` | Done | Done | SHARED | VM + host |
| [`0714`](src/game/scm_vm.cpp#L6657) | `SET_CAR_STAY_IN_SLOW_LANE` | Partial | Done | PARTIAL | VM + host |
| [`072F`](src/game/scm_vm.cpp#L10062) | `ADD_STUCK_CAR_CHECK_WITH_WARP` | Partial | Done | PARTIAL | VM + host |
| [`073B`](src/game/scm_vm.cpp#L6658) | `SET_CAR_CAN_GO_AGAINST_TRAFFIC` | Partial | Done | PARTIAL | VM + host |

## Frequently used mission commands

The regression suite covers all 15 commands. Profile rules currently
cover six event types. The task pool keeps vacant status 3 internal.
Animation requests share four slots and time out after two seconds.
Mission banks use the DS sound cache and missing audio allows progress.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0618`](src/game/scm_vm.cpp#L10828) | `PERFORM_SEQUENCE_TASK` | Done | Done | SHARED | VM + host |
| [`040D`](src/game/scm_vm.cpp#L11153) | `CLEAR_MISSION_AUDIO` | Done | Done | SHARED | VM + host |
| [`0605`](src/game/scm_vm.cpp#L10892) | `TASK_PLAY_ANIM` | Done | Done | SHARED | VM + host |
| [`015F`](src/game/scm_vm.cpp#L12429) | `SET_FIXED_CAMERA_POSITION` | Done | Done | SHARED | VM + host |
| [`0395`](src/game/scm_vm.cpp#L12132) | `CLEAR_AREA` | Done | Done | SHARED | VM + host |
| [`0160`](src/game/scm_vm.cpp#L12449) | `POINT_CAMERA_AT_POINT` | Done | Done | SHARED | VM + host |
| [`03D0`](src/game/scm_vm.cpp#L11150) | `HAS_MISSION_AUDIO_LOADED` | Done | Done | SHARED | VM + host |
| [`02E2`](src/game/scm_vm.cpp#L8504) | `SET_CHAR_ACCURACY` | Done | Done | SHARED | VM + host |
| [`03D1`](src/game/scm_vm.cpp#L11151) | `PLAY_MISSION_AUDIO` | Done | Done | SHARED | VM + host |
| [`03D5`](src/game/scm_vm.cpp#L11337) | `CLEAR_THIS_PRINT` | Done | Done | SHARED | VM + host |
| [`018B`](src/game/scm_vm.cpp#L12782) | `CHANGE_BLIP_DISPLAY` | Done | Done | SHARED | VM + host |
| [`0812`](src/game/scm_vm.cpp#L10893) | `TASK_PLAY_ANIM_NON_INTERRUPTABLE` | Done | Done | SHARED | VM + host |
| [`060B`](src/game/scm_vm.cpp#L12300) | `SET_CHAR_DECISION_MAKER` | Partial | Done | PARTIAL | VM + host |
| [`062E`](src/game/scm_vm.cpp#L10963) | `GET_SCRIPT_TASK_STATUS` | Done | Done | SHARED | VM + host |
| [`03CF`](src/game/scm_vm.cpp#L11149) | `LOAD_MISSION_AUDIO` | Done | Done | SHARED | VM + host |

## Mission audio, actor behaviour and text

PC actor tasks use the resident pedestrian and patrol pools. Scripted skins
share the streamed skin cache with network play. An unavailable skin can
fall back to a resident model. Freezing position leaves pose playback active.
The PC collision grid is player-centred, so NPC collision suppression
applies to ground probes. The Linux regression uses PC_TEST_SCRIPT_ACTORS
with PC_TEST_DRIVE and PC_TEST_RULES. The separate open.mp fixture tests
server actors, which have independent network IDs and server-owned health.

Mission sample completion includes replays. A stay request survives actor
streaming. Animation queries include visible locomotion and facial clips.
Player-only damage also filters unattributed damage before armour loss.
The bottom screen supports up to 16 script text lines per tick.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`03D2`](src/game/scm_vm.cpp#L11152) | `HAS_MISSION_AUDIO_FINISHED` | Done | Done | SHARED | VM + host |
| [`0638`](src/game/scm_vm.cpp#L8652) | `TASK_STAY_IN_SAME_PLACE` | Done | Done | SHARED | VM + host |
| [`0611`](src/game/scm_vm.cpp#L10943) | `IS_CHAR_PLAYING_ANIM` | Done | Done | SHARED | VM + host |
| [`02A9`](src/game/scm_vm.cpp#L7341) | `SET_CHAR_ONLY_DAMAGED_BY_PLAYER` | Partial | Done | PARTIAL | VM + host |
| [`033E`](src/game/scm_vm.cpp#L11264) | `DISPLAY_TEXT` | Done | Done | SHARED | VM |

## Point routes, mission sound events and speech

Point routes store eight positions without patrol labels. Mission events
use two shared effect slots and one ambience stream. Stereo pairs and
layered impacts use a single sample. The speech reservation blocks
ambient speech while allowing scripted dialogue.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05D7`](src/game/scm_vm.cpp#L8739) | `EXTEND_ROUTE` | Done | Done | SHARED | VM + host |
| [`097A`](src/game/scm_vm.cpp#L11082) | `REPORT_MISSION_AUDIO_EVENT_AT_POSITION` | Done | Done | SHARED | VM + host |
| [`0A09`](src/game/scm_vm.cpp#L11051) | `SHUT_CHAR_UP_FOR_SCRIPTED_SPEECH` | Partial | Done | PARTIAL | VM + host |

## Free roam parking, shoppers and voice contexts

CARPARK1 supplies per-deck parking requests. Map attractor queries check
arrival and live object state. A nearby pedestrian can visit an idle shop
and gives way when the player approaches.

Three related handlers still need work. Static object brains (0929) run
only for validated map scripts. FOODBRAINS now registers its cashier with
061D, but the fifth argument is still undocumented. Speech (0947) covers
ten more shop voices and dealer greetings. Other voices remain unmapped.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`03C5`](src/game/scm_vm.cpp#L8867) | `CREATE_RANDOM_CAR_FOR_CAR_PARK` | Partial | Done | PARTIAL | VM + host |
| [`09C5`](src/game/scm_vm.cpp#L11950) | `IS_CHAR_USING_MAP_ATTRACTOR` | Partial | Done | PARTIAL | VM + host |

## Bike stunts

Bicycles and motorcycles support wheelies and stoppies. The VM checks
grounded axles, pitch and forward travel. Each category retains the latest
duration and distance. A short HUD timer leaves the result visible on landing.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`04FC`](src/game/scm_vm.cpp#L7535) | `GET_WHEELIE_STATS` | Done | Done | SHARED | VM |
| [`07F1`](src/game/scm_vm.cpp#L7536) | `IS_PLAYER_PERFORMING_WHEELIE` | Done | Done | SHARED | VM |
| [`07F2`](src/game/scm_vm.cpp#L7537) | `IS_PLAYER_PERFORMING_STOPPIE` | Done | Done | SHARED | VM |

## Mission sprites

Sprite loads warm the texture cache before the first draw. One-shot draws
can wait for an upload or a skipped frame. VIDPOK uses slot 65 for BACKCYAN.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`038F`](src/game/scm_vm.cpp#L9579) | `LOAD_SPRITE` | Done | Done | SHARED | VM + host |
| [`038D`](src/game/scm_vm.cpp#L9623) | `DRAW_SPRITE` | Partial | Done | PARTIAL | VM + host |

## Friendly blips and character proofs

Friendly threat markers switch from red to blue without replacing custom
colours. Character proofs filter bullet, fire, explosion, collision and
melee damage independently for the player and script actors.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`07E0`](src/game/scm_vm.cpp#L9941) | `SET_BLIP_AS_FRIENDLY` | Done | Done | SHARED | VM + host |
| [`02AB`](src/game/scm_vm.cpp#L7339) | `SET_CHAR_PROOFS` | Done | Done | SHARED | VM + host |

## Licence plates (completed DS dummies)

The DS handlers consume the script operands and intentionally skip custom
plate text and designs. 09E2 still creates the parked vehicle generator.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0674`](src/game/scm_vm.cpp#L7104) | `CUSTOM_PLATE_FOR_NEXT_CAR` | Done | Done | SHARED | VM |
| [`0771`](src/game/scm_vm.cpp#L7017) | `CUSTOM_PLATE_DESIGN_FOR_NEXT_CAR` | Done | Done | SHARED | VM |
| [`09E2`](src/game/scm_vm.cpp#L10768) | `CREATE_CAR_GENERATOR_WITH_PLATE` | Partial | Done | PARTIAL | VM + host |

## Vehicle locks and driver creation

Door locks control normal entry, exit and side-door damage. Driver creation checks reservations before spawning an actor and returns zero if the seat cannot be assigned.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`020A`](src/game/scm_vm.cpp#L9397) | `LOCK_CAR_DOORS` | Done | Done | SHARED | VM + host |
| [`0129`](src/game/scm_vm.cpp#L8041) | `CREATE_CHAR_INSIDE_CAR` | Partial | Done | PARTIAL | VM + host |

## NPC crouching and relationships

Crouching preserves movement and primary tasks. Individual relationship changes refresh the actor's threat scan and can end hostility toward a former target without cancelling explicit orders.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`04EB`](src/game/scm_vm.cpp#L8622) | `TASK_TOGGLE_DUCK` | Partial | Done | PARTIAL | VM + host |
| [`077A`](src/game/scm_vm.cpp#L9884) | `SET_CHAR_RELATIONSHIP` | Partial | Done | PARTIAL | VM + host |

## Recorded vehicle playback

Recording requests share the archive scan and retry temporary allocation failures. A start issued during loading waits for the requested recording. Direct playback restores steering, throttle, brakes and handbrake state.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`07C0`](src/game/scm_vm.cpp#L9082) | `REQUEST_CAR_RECORDING` | Done | Done | SHARED | VM + host |
| [`05EB`](src/game/scm_vm.cpp#L9105) | `START_PLAYBACK_RECORDED_CAR` | Partial | Done | PARTIAL | VM + host |

## Vehicle position freeze

Frozen vehicles block moving cars and still receive impact damage. The freeze is independent of collision loading and playback pause. Scripts can reposition a frozen car and release it without accumulated impulses.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0519`](src/game/scm_vm.cpp#L9110) | `FREEZE_CAR_POSITION` | Done | Done | SHARED | VM + host |

## Animation phase and HUD text scale

Animation queries cover scripted layers and visible base motion. Text measurement and rendering share independent horizontal and vertical scales, with a one-screen limit per glyph.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0613`](src/game/scm_vm.cpp#L10945) | `GET_CHAR_ANIM_CURRENT_TIME` | Done | Done | SHARED | VM + host |
| [`033F`](src/game/scm_vm.cpp#L11236) | `SET_TEXT_SCALE` | Done | Done | SHARED | VM |

## Vehicle protection, traffic density and radar scale

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`02AC`](src/game/scm_vm.cpp#L7340) | `SET_CAR_PROOFS` | Done | Done | SHARED | VM + host |
| [`01EB`](src/game/scm_vm.cpp#L7317) | `SET_CAR_DENSITY_MULTIPLIER` | Done | Done | SHARED | VM |
| [`0168`](src/game/scm_vm.cpp#L12780) | `CHANGE_BLIP_SCALE` | Done | Done | SHARED | VM + host |

## NPC pauses, health, damage sources and population

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05B9`](src/game/scm_vm.cpp#L8645) | `TASK_PAUSE` | Partial | Done | PARTIAL | VM + host |
| [`08AF`](src/game/scm_vm.cpp#L9950) | `SET_CHAR_MAX_HEALTH` | Done | Done | SHARED | VM + host |
| [`051A`](src/game/scm_vm.cpp#L10036) | `HAS_CHAR_BEEN_DAMAGED_BY_CHAR` | Partial | Done | PARTIAL | VM + host |
| [`03DE`](src/game/scm_vm.cpp#L7318) | `SET_PED_DENSITY_MULTIPLIER` | Done | Done | SHARED | VM |

## Object lifetime, collision, routes and driver seats

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`01C4`](src/game/scm_vm.cpp#L10635) | `MARK_OBJECT_AS_NO_LONGER_NEEDED` | Done | Done | SHARED | VM + host |
| [`034F`](src/game/scm_vm.cpp#L6596) | `REMOVE_CHAR_ELEGANTLY` | Partial | Done | PARTIAL | VM + host |
| [`0382`](src/game/scm_vm.cpp#L10698) | `SET_OBJECT_COLLISION` | Partial | Done | PARTIAL | VM + host |
| [`05D6`](src/game/scm_vm.cpp#L8734) | `FLUSH_ROUTE` | Done | Done | SHARED | VM + host |
| [`036A`](src/game/scm_vm.cpp#L8944) | `WARP_CHAR_INTO_CAR` | Done | Done | SHARED | VM + host |

## NPC movement, gaze and vehicle exits

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05BF`](src/game/scm_vm.cpp#L8618) | `TASK_LOOK_AT_CHAR` | Done | Done | SHARED | VM + host |
| [`0633`](src/game/scm_vm.cpp#L8689) | `TASK_LEAVE_ANY_CAR` | Done | Done | SHARED | VM + host |
| [`04D7`](src/game/scm_vm.cpp#L8296) | `FREEZE_CHAR_POSITION` | Done | Done | SHARED | VM + host |
| [`0350`](src/game/scm_vm.cpp#L6652) | `SET_CHAR_STAY_IN_SAME_PLACE` | Partial | Done | PARTIAL | VM + host |
| [`05BA`](src/game/scm_vm.cpp#L8645) | `TASK_STAND_STILL` | Done | Done | SHARED | VM + host |

## Pedestrian escape tasks

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05DA`](src/game/scm_vm.cpp#L8686) | `TASK_FLEE_POINT` | Done | Done | SHARED | VM + host |
| [`05DB`](src/game/scm_vm.cpp#L8687) | `TASK_FLEE_CHAR` | Done | Done | SHARED | VM + host |
| [`05DC`](src/game/scm_vm.cpp#L8688) | `TASK_SMART_FLEE_POINT` | Partial | Done | PARTIAL | VM + host |
| [`05DD`](src/game/scm_vm.cpp#L8643) | `TASK_SMART_FLEE_CHAR` | Partial | Done | PARTIAL | VM + host |
| [`0751`](src/game/scm_vm.cpp#L8690) | `TASK_FLEE_CHAR_ANY_MEANS` | Partial | Done | PARTIAL | VM + host |

## Vehicle entry, seat changes and exits

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05CB`](src/game/scm_vm.cpp#L8649) | `TASK_ENTER_CAR_AS_DRIVER` | Done | Done | SHARED | VM + host |
| [`05CF`](src/game/scm_vm.cpp#L8646) | `TASK_LEAVE_CAR_AND_FLEE` | Partial | Done | PARTIAL | VM + host |
| [`0622`](src/game/scm_vm.cpp#L8644) | `TASK_LEAVE_CAR_IMMEDIATELY` | Done | Done | SHARED | VM + host |
| [`0676`](src/game/scm_vm.cpp#L8647) | `TASK_SHUFFLE_TO_NEXT_CAR_SEAT` | Done | Done | SHARED | VM + host |
| [`068B`](src/game/scm_vm.cpp#L8089) | `TASK_EVERYONE_LEAVE_CAR` | Partial | Done | PARTIAL | VM + host |

## Pedestrian interactions and sight

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05DE`](src/game/scm_vm.cpp#L8652) | `TASK_WANDER_STANDARD` | Done | Done | SHARED | VM + host |
| [`0677`](src/game/scm_vm.cpp#L8619) | `TASK_CHAT_WITH_CHAR` | Done | Done | SHARED | VM + host |
| [`0823`](src/game/scm_vm.cpp#L8683) | `TASK_GREET_PARTNER` | Done | Done | SHARED | VM + host |
| [`0364`](src/game/scm_vm.cpp#L9352) | `HAS_CHAR_SPOTTED_CHAR` | Done | Done | SHARED | VM + host |
| [`09ED`](src/game/scm_vm.cpp#L9353) | `HAS_CHAR_SPOTTED_CHAR_IN_FRONT` | Done | Done | SHARED | VM + host |

## Pedestrian decisions, alerts and event priority

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`060A`](src/game/scm_vm.cpp#L12256) | `LOAD_CHAR_DECISION_MAKER` | Done | Done | SHARED | VM |
| [`0708`](src/game/scm_vm.cpp#L12222) | `CLEAR_CHAR_DECISION_MAKER_EVENT_RESPONSE` | Done | Done | SHARED | VM |
| [`0709`](src/game/scm_vm.cpp#L12223) | `ADD_CHAR_DECISION_MAKER_EVENT_RESPONSE` | Partial | Done | PARTIAL | VM |
| [`074E`](src/game/scm_vm.cpp#L8492) | `SET_INFORM_RESPECTED_FRIENDS` | Done | Done | SHARED | VM + host |
| [`074F`](src/game/scm_vm.cpp#L11925) | `IS_CHAR_RESPONDING_TO_EVENT` | Partial | Done | PARTIAL | VM + host |
| [`080E`](src/game/scm_vm.cpp#L11926) | `GET_CHAR_HIGHEST_PRIORITY_EVENT` | Partial | Done | PARTIAL | VM + host |

## Vehicle damage, attribution and visible panels

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`02AA`](src/game/scm_vm.cpp#L7342) | `SET_CAR_ONLY_DAMAGED_BY_PLAYER` | Partial | Done | PARTIAL | VM + host |
| [`031E`](src/game/scm_vm.cpp#L10024) | `HAS_CAR_BEEN_DAMAGED_BY_WEAPON` | Partial | Done | PARTIAL | VM |
| [`03F5`](src/game/scm_vm.cpp#L7343) | `SET_CAR_CAN_BE_DAMAGED` | Done | Done | SHARED | VM + host |
| [`051C`](src/game/scm_vm.cpp#L10038) | `HAS_CAR_BEEN_DAMAGED_BY_CHAR` | Done | Done | SHARED | VM + host |
| [`0852`](src/game/scm_vm.cpp#L9945) | `SET_CAR_CAN_BE_VISIBLY_DAMAGED` | Done | Done | SHARED | VM + host |

## Police set pieces

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`04F8`](src/game/scm_vm.cpp#L12084) | `ADD_SET_PIECE` | Partial | Done | PARTIAL | VM |

## Ambient crime and arrests

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`09D2`](src/game/scm_vm.cpp#L9954) | `ENABLE_AMBIENT_CRIME` | Done | Done | SHARED | VM |
| [`09B6`](src/game/scm_vm.cpp#L8498) | `SET_CHAR_WANTED_BY_POLICE` | Partial | Done | PARTIAL | VM + host |
| [`06E4`](src/game/scm_vm.cpp#L8654) | `TASK_CHAR_ARREST_CHAR` | Partial | Done | PARTIAL | VM + host |
| [`0741`](src/game/scm_vm.cpp#L7595) | `HAS_CHAR_BEEN_ARRESTED` | Done | Done | SHARED | VM + host |
| [`01F7`](src/game/scm_vm.cpp#L7600) | `SET_POLICE_IGNORE_PLAYER` | Done | Done | SHARED | VM |

## Roadblocks and emergency services

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`04C0`](src/game/scm_vm.cpp#L6814) | `CREATE_SCRIPT_ROADBLOCK` | Done | Done | SHARED | VM |
| [`072C`](src/game/scm_vm.cpp#L6809) | `SWITCH_COPS_ON_BIKES` | Done | Done | SHARED | VM |
| [`0397`](src/game/scm_vm.cpp#L9385) | `SWITCH_CAR_SIREN` | Done | Done | SHARED | VM + host |
| [`085A`](src/game/scm_vm.cpp#L6722) | `CREATE_EMERGENCY_SERVICES_CAR` | Partial | Done | PARTIAL | VM + host |
| [`06D0`](src/game/scm_vm.cpp#L6756) | `SWITCH_EMERGENCY_SERVICES` | Partial | Done | PARTIAL | VM |

## Gang wars and territory

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0879`](src/game/scm_vm.cpp#L12186) | `SET_GANG_WARS_ACTIVE` | Done | Done | SHARED | VM |
| [`087A`](src/game/scm_vm.cpp#L12161) | `IS_GANG_WAR_GOING_ON` | Done | Done | SHARED | VM |
| [`0A03`](src/game/scm_vm.cpp#L12162) | `IS_GANG_WAR_FIGHTING_GOING_ON` | Done | Done | SHARED | VM |
| [`08E2`](src/game/scm_vm.cpp#L9489) | `GET_TERRITORY_UNDER_CONTROL_PERCENTAGE` | Done | Done | SHARED | VM + host |
| [`08A3`](src/game/scm_vm.cpp#L12187) | `CAN_TRIGGER_GANG_WAR_WHEN_ON_A_MISSION` | Done | Done | SHARED | VM |
| [`090C`](src/game/scm_vm.cpp#L12167) | `SET_SPECIFIC_ZONE_TO_TRIGGER_GANG_WAR` | Done | Done | SHARED | VM + host |
| [`076C`](src/game/scm_vm.cpp#L9504) | `SET_ZONE_GANG_STRENGTH` | Done | Done | SHARED | VM + host |
| [`076D`](src/game/scm_vm.cpp#L9504) | `GET_ZONE_GANG_STRENGTH` | Done | Done | SHARED | VM + host |

## Destructible scenery and object contacts

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0716`](src/game/scm_vm.cpp#L10747) | `IS_CLOSEST_OBJECT_OF_TYPE_SMASHED_OR_DAMAGED` | Done | Done | SHARED | VM + host |
| [`07F0`](src/game/scm_vm.cpp#L10746) | `HAS_OBJECT_OF_TYPE_BEEN_SMASHED` | Done | Done | SHARED | VM + host |
| [`0723`](src/game/scm_vm.cpp#L10131) | `BREAK_OBJECT` | Partial | Done | PARTIAL | VM + host |
| [`07F7`](src/game/scm_vm.cpp#L10702) | `SET_OBJECT_COLLISION_DAMAGE_EFFECT` | Partial | Done | PARTIAL | VM + host |
| [`04DA`](src/game/scm_vm.cpp#L10739) | `HAS_OBJECT_COLLIDED_WITH_ANYTHING` | Partial | Done | PARTIAL | VM + host |

## Dynamic object physics

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0381`](src/game/scm_vm.cpp#L10660) | `SET_OBJECT_VELOCITY` | Done | Done | SHARED | VM + host |
| [`038C`](src/game/scm_vm.cpp#L10662) | `ADD_TO_OBJECT_VELOCITY` | Done | Done | SHARED | VM + host |
| [`0392`](src/game/scm_vm.cpp#L10700) | `SET_OBJECT_DYNAMIC` | Partial | Done | PARTIAL | VM + host |
| [`05A1`](src/game/scm_vm.cpp#L10320) | `ADD_TO_OBJECT_ROTATION_VELOCITY` | Done | Done | SHARED | VM + host |
| [`05A2`](src/game/scm_vm.cpp#L10320) | `SET_OBJECT_ROTATION_VELOCITY` | Done | Done | SHARED | VM + host |

## Lowrider hydraulics, traction and skidmarks

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`07FF`](src/game/scm_vm.cpp#L6831) | `SET_CAR_HYDRAULICS` | Done | Done | SHARED | VM + host |
| [`07F5`](src/game/scm_vm.cpp#L6830) | `CONTROL_CAR_HYDRAULICS` | Done | Done | SHARED | VM + host |
| [`0803`](src/game/scm_vm.cpp#L6832) | `DOES_CAR_HAVE_HYDRAULICS` | Done | Done | SHARED | VM + host |
| [`09FE`](src/game/scm_vm.cpp#L6836) | `RESET_VEHICLE_HYDRAULICS` | Done | Done | SHARED | VM + host |
| [`0423`](src/game/scm_vm.cpp#L8192) | `SET_CAR_TRACTION` | Done | Done | SHARED | VM + host |
| [`07EE`](src/game/scm_vm.cpp#L6829) | `SET_CAR_ALWAYS_CREATE_SKIDS` | Done | Done | SHARED | VM + host |

## Vehicle rotation, impulses and airborne checks

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`01F3`](src/game/scm_vm.cpp#L10412) | `IS_CAR_IN_AIR_PROPER` | Partial | Done | PARTIAL | VM + host |
| [`020D`](src/game/scm_vm.cpp#L8907) | `IS_CAR_UPRIGHT` | Done | Done | SHARED | VM + host |
| [`06BE`](src/game/scm_vm.cpp#L9184) | `GET_CAR_ROLL` | Done | Done | SHARED | VM + host |
| [`0731`](src/game/scm_vm.cpp#L9185) | `SET_CAR_ROLL` | Done | Done | SHARED | VM + host |
| [`077D`](src/game/scm_vm.cpp#L9186) | `GET_CAR_PITCH` | Done | Done | SHARED | VM + host |
| [`07D5`](src/game/scm_vm.cpp#L8148) | `APPLY_FORCE_TO_CAR` | Done | Done | SHARED | VM + host |
| [`07DA`](src/game/scm_vm.cpp#L9161) | `ADD_TO_CAR_ROTATION_VELOCITY` | Done | Done | SHARED | VM + host |
| [`07DB`](src/game/scm_vm.cpp#L9162) | `SET_CAR_ROTATION_VELOCITY` | Done | Done | SHARED | VM + host |

## Mission trains, stations and derailments

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`06D8`](src/game/scm_vm.cpp#L7161) | `CREATE_MISSION_TRAIN` | Partial | Done | PARTIAL | VM + host |
| [`06DC`](src/game/scm_vm.cpp#L7173) | `SET_TRAIN_SPEED` | Done | Done | SHARED | VM + host |
| [`06DD`](src/game/scm_vm.cpp#L7174) | `SET_TRAIN_CRUISE_SPEED` | Done | Done | SHARED | VM + host |
| [`06DE`](src/game/scm_vm.cpp#L7118) | `GET_TRAIN_CABOOSE` | Done | Done | SHARED | VM + host |
| [`078A`](src/game/scm_vm.cpp#L7019) | `GET_TRAIN_CARRIAGE` | Done | Done | SHARED | VM + host |
| [`07C7`](src/game/scm_vm.cpp#L7167) | `SET_MISSION_TRAIN_COORDINATES` | Done | Done | SHARED | VM + host |
| [`0981`](src/game/scm_vm.cpp#L7119) | `HAS_TRAIN_DERAILED` | Partial | Done | PARTIAL | VM + host |
| [`09CF`](src/game/scm_vm.cpp#L7153) | `SET_TRAIN_FORCED_TO_SLOW_DOWN` | Partial | Done | PARTIAL | VM + host |
| [`0A06`](src/game/scm_vm.cpp#L7121) | `IS_NEXT_STATION_ALLOWED` | Done | Done | SHARED | VM + host |
| [`0A07`](src/game/scm_vm.cpp#L7122) | `SKIP_TO_NEXT_ALLOWED_STATION` | Done | Done | SHARED | VM + host |

## Police helicopters and scripted flight

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`096A`](src/game/scm_vm.cpp#L12188) | `SWITCH_POLICE_HELIS` | Done | Done | SHARED | VM |
| [`0727`](src/game/scm_vm.cpp#L7094) | `POLICE_HELI_CHASE_ENTITY` | Partial | Done | PARTIAL | VM + host |
| [`0726`](src/game/scm_vm.cpp#L7095) | `HELI_FOLLOW_ENTITY` | Partial | Done | PARTIAL | VM + host |
| [`0780`](src/game/scm_vm.cpp#L10450) | `HELI_KEEP_ENTITY_IN_VIEW` | Partial | Done | PARTIAL | VM + host |
| [`04A2`](src/game/scm_vm.cpp#L7093) | `HELI_GOTO_COORDS` | Partial | Done | PARTIAL | VM + host |
| [`04D0`](src/game/scm_vm.cpp#L10439) | `SET_HELI_ORIENTATION` | Done | Done | SHARED | VM + host |
| [`04D1`](src/game/scm_vm.cpp#L10440) | `CLEAR_HELI_ORIENTATION` | Done | Done | SHARED | VM + host |
| [`04DF`](src/game/scm_vm.cpp#L10441) | `SET_HELI_STABILISER` | Done | Done | SHARED | VM + host |
| [`0853`](src/game/scm_vm.cpp#L10442) | `SET_HELI_REACHED_TARGET_DISTANCE` | Done | Done | SHARED | VM + host |
| [`0743`](src/game/scm_vm.cpp#L10449) | `HELI_LAND_AT_COORDS` | Partial | Done | PARTIAL | VM + host |
| [`0564`](src/game/scm_vm.cpp#L10433) | `MAKE_HELI_COME_CRASHING_DOWN` | Partial | Done | PARTIAL | VM + host |
| [`07BB`](src/game/scm_vm.cpp#L10438) | `ACTIVATE_HELI_SPEED_CHEAT` | Done | Done | SHARED | VM + host |

## Winches, lifting equipment and towing

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0788`](src/game/scm_vm.cpp#L10383) | `ATTACH_WINCH_TO_HELI` | Done | Done | SHARED | VM + host |
| [`078B`](src/game/scm_vm.cpp#L10383) | `GRAB_ENTITY_ON_WINCH` | Done | Done | SHARED | VM + host |
| [`0796`](src/game/scm_vm.cpp#L10384) | `GET_ROPE_HEIGHT_FOR_OBJECT` | Done | Done | SHARED | VM + host |
| [`0797`](src/game/scm_vm.cpp#L10384) | `SET_ROPE_HEIGHT_FOR_OBJECT` | Done | Done | SHARED | VM + host |
| [`0798`](src/game/scm_vm.cpp#L10384) | `GRAB_ENTITY_ON_ROPE_FOR_OBJECT` | Done | Done | SHARED | VM + host |
| [`08A5`](src/game/scm_vm.cpp#L10378) | `WINCH_CAN_PICK_VEHICLE_UP` | Done | Done | SHARED | VM + host |
| [`0916`](src/game/scm_vm.cpp#L10378) | `WINCH_CAN_PICK_OBJECT_UP` | Done | Done | SHARED | VM + host |
| [`0683`](src/game/scm_vm.cpp#L10506) | `ATTACH_CAR_TO_CAR` | Partial | Done | PARTIAL | VM + host |
| [`0684`](src/game/scm_vm.cpp#L10520) | `DETACH_CAR` | Partial | Done | PARTIAL | VM + host |
| [`0893`](src/game/scm_vm.cpp#L10526) | `ATTACH_TRAILER_TO_CAB` | Partial | Done | PARTIAL | VM + host |
| [`08A4`](src/game/scm_vm.cpp#L7054) | `CONTROL_MOVABLE_VEHICLE_PART` | Partial | Done | PARTIAL | VM + host |
| [`098D`](src/game/scm_vm.cpp#L7075) | `GET_CAR_MOVING_COMPONENT_OFFSET` | Partial | Done | PARTIAL | VM + host |

## Swimming, water contact and boat control

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`04AD`](src/game/scm_vm.cpp#L6388) | `IS_CHAR_IN_WATER` | Partial | Done | PARTIAL | VM + host |
| [`0965`](src/game/scm_vm.cpp#L6389) | `IS_CHAR_SWIMMING` | Partial | Done | PARTIAL | VM + host |
| [`0966`](src/game/scm_vm.cpp#L6477) | `GET_CHAR_SWIM_STATE` | Partial | Done | PARTIAL | VM + host |
| [`0A28`](src/game/scm_vm.cpp#L5913) | `SET_SWIM_SPEED` | Partial | Done | PARTIAL | VM + host |
| [`07E1`](src/game/scm_vm.cpp#L8624) | `TASK_SWIM_TO_COORD` | Partial | Done | PARTIAL | VM + host |
| [`04D8`](src/game/scm_vm.cpp#L7333) | `SET_CHAR_DROWNS_IN_WATER` | Partial | Done | PARTIAL | VM + host |
| [`02BF`](src/game/scm_vm.cpp#L10083) | `IS_CAR_IN_WATER` | Done | Done | SHARED | VM + host |
| [`039C`](src/game/scm_vm.cpp#L7334) | `SET_CAR_WATERTIGHT` | Done | Done | SHARED | VM + host |
| [`02D3`](src/game/scm_vm.cpp#L7145) | `BOAT_GOTO_COORDS` | Partial | Done | PARTIAL | VM + host |
| [`02DB`](src/game/scm_vm.cpp#L7151) | `SET_BOAT_CRUISE_SPEED` | Done | Done | SHARED | VM + host |
| [`0323`](src/game/scm_vm.cpp#L7152) | `ANCHOR_BOAT` | Done | Done | SHARED | VM + host |

## Fixed-wing flight and landing gear

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`04D2`](src/game/scm_vm.cpp#L7028) | `PLANE_GOTO_COORDS` | Partial | Done | PARTIAL | VM + host |
| [`070F`](src/game/scm_vm.cpp#L7029) | `PLANE_FLY_IN_DIRECTION` | Partial | Done | PARTIAL | VM + host |
| [`0710`](src/game/scm_vm.cpp#L7030) | `PLANE_FOLLOW_ENTITY` | Partial | Done | PARTIAL | VM + host |
| [`0742`](src/game/scm_vm.cpp#L7053) | `SET_PLANE_THROTTLE` | Done | Done | SHARED | VM + host |
| [`0745`](src/game/scm_vm.cpp#L7072) | `PLANE_STARTS_IN_AIR` | Done | Done | SHARED | VM + host |
| [`08E6`](src/game/scm_vm.cpp#L7020) | `SET_PLANE_UNDERCARRIAGE_UP` | Done | Done | SHARED | VM + host |
| [`091F`](src/game/scm_vm.cpp#L7073) | `GET_PLANE_UNDERCARRIAGE_POSITION` | Done | Done | SHARED | VM + host |

## Garage doors, mission deliveries and resprays

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`021B`](src/game/scm_vm.cpp#L9261) | `SET_TARGET_CAR_FOR_MISSION_GARAGE` | Partial | Done | PARTIAL | VM + host |
| [`0299`](src/game/scm_vm.cpp#L9262) | `ACTIVATE_GARAGE` | Partial | Done | PARTIAL | VM + host |
| [`02B9`](src/game/scm_vm.cpp#L9263) | `DEACTIVATE_GARAGE` | Partial | Done | PARTIAL | VM + host |
| [`02FA`](src/game/scm_vm.cpp#L9264) | `CHANGE_GARAGE_TYPE` | Partial | Done | PARTIAL | VM + host |
| [`0360`](src/game/scm_vm.cpp#L9265) | `OPEN_GARAGE` | Partial | Done | PARTIAL | VM + host |
| [`0361`](src/game/scm_vm.cpp#L9266) | `CLOSE_GARAGE` | Partial | Done | PARTIAL | VM + host |
| [`03B0`](src/game/scm_vm.cpp#L9267) | `IS_GARAGE_OPEN` | Partial | Done | PARTIAL | VM + host |
| [`03B1`](src/game/scm_vm.cpp#L9268) | `IS_GARAGE_CLOSED` | Partial | Done | PARTIAL | VM + host |
| [`09D4`](src/game/scm_vm.cpp#L7565) | `CLEAR_WANTED_LEVEL_IN_GARAGE` | Done | Done | SHARED | VM + host |

## Vehicle upgrades and paintjobs

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`06E5`](src/game/scm_vm.cpp#L6905) | `GET_AVAILABLE_VEHICLE_MOD` | Done | Done | SHARED | VM + host |
| [`06E6`](src/game/scm_vm.cpp#L6906) | `GET_VEHICLE_MOD_TYPE` | Done | Done | SHARED | VM + host |
| [`06E7`](src/game/scm_vm.cpp#L6907) | `ADD_VEHICLE_MOD` | Done | Done | SHARED | VM + host |
| [`06E8`](src/game/scm_vm.cpp#L6908) | `REMOVE_VEHICLE_MOD` | Done | Done | SHARED | VM + host |
| [`06E9`](src/game/scm_vm.cpp#L6909) | `REQUEST_VEHICLE_MOD` | Done | Done | SHARED | VM + host |
| [`06EA`](src/game/scm_vm.cpp#L6910) | `HAS_VEHICLE_MOD_LOADED` | Done | Done | SHARED | VM + host |
| [`06EB`](src/game/scm_vm.cpp#L6911) | `MARK_VEHICLE_MOD_AS_NO_LONGER_NEEDED` | Done | Done | SHARED | VM + host |
| [`06ED`](src/game/scm_vm.cpp#L6631) | `GIVE_VEHICLE_PAINTJOB` | Done | Done | SHARED | VM + host |
| [`0988`](src/game/scm_vm.cpp#L7074) | `GET_CURRENT_VEHICLE_PAINTJOB` | Done | Done | SHARED | VM + host |
| [`096B`](src/game/scm_vm.cpp#L6895) | `STORE_CAR_MOD_STATE` | Done | Done | SHARED | VM + host |
| [`096C`](src/game/scm_vm.cpp#L6896) | `RESTORE_CAR_MOD_STATE` | Done | Done | SHARED | VM + host |

## Mod shops and touch menus

The shared PC HUD renders both SCM panels, including numbered cells, column widths, alignment, highlights and the vehicle paint grid. The Linux `PC_TEST_SCM_MENU` fixture checks script text and panel pixels at 640x360 and 800x600, controller input and primary and secondary paint changes. Input on PC, Vita and 3DS uses pad navigation. DS panel taps remain platform-specific.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`075E`](src/game/scm_vm.cpp#L11742) | `LOAD_SHOP` | Done | Done | SHARED | VM |
| [`0760`](src/game/scm_vm.cpp#L11756) | `GET_ITEM_IN_SHOP` | Done | Done | SHARED | VM |
| [`0783`](src/game/scm_vm.cpp#L11776) | `GET_SHOPPING_EXTRA_INFO` | Done | Done | SHARED | VM + host |
| [`08D4`](src/game/scm_vm.cpp#L11812) | `CREATE_MENU` | Done | Done | SHARED | VM + host |
| [`08D6`](src/game/scm_vm.cpp#L11877) | `SET_MENU_COLUMN_ORIENTATION` | Done | Done | SHARED | VM + host |
| [`08D8`](src/game/scm_vm.cpp#L11833) | `GET_MENU_ITEM_ACCEPTED` | Done | Done | SHARED | VM + host |
| [`08DB`](src/game/scm_vm.cpp#L11841) | `SET_MENU_COLUMN` | Done | Done | SHARED | VM |
| [`08EE`](src/game/scm_vm.cpp#L11860) | `SET_MENU_ITEM_WITH_NUMBER` | Done | Done | SHARED | VM |
| [`08EF`](src/game/scm_vm.cpp#L11860) | `SET_MENU_ITEM_WITH_2_NUMBERS` | Done | Done | SHARED | VM |
| [`0964`](src/game/scm_vm.cpp#L11812) | `CREATE_MENU_GRID` | Done | Done | SHARED | VM + host |
| [`09DB`](src/game/scm_vm.cpp#L11877) | `SET_MENU_COLUMN_WIDTH` | Done | Done | SHARED | VM + host |
| [`0A22`](src/game/scm_vm.cpp#L11879) | `CHANGE_CAR_COLOUR_FROM_MENU` | Done | Done | SHARED | VM + host |
| [`0A23`](src/game/scm_vm.cpp#L11878) | `HIGHLIGHT_MENU_ITEM` | Done | Done | SHARED | VM + host |

## Gang recruitment and group orders

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`07B4`](src/game/scm_vm.cpp#L9819) | `SET_PLAYER_GROUP_RECRUITMENT` | Done | Done | SHARED | VM |
| [`0956`](src/game/scm_vm.cpp#L9778) | `FIND_MAX_NUMBER_OF_GROUP_MEMBERS` | Done | Done | SHARED | VM + host |
| [`08F4`](src/game/scm_vm.cpp#L9823) | `SET_SCRIPT_LIMIT_TO_GANG_SIZE` | Done | Done | SHARED | VM |
| [`046D`](src/game/scm_vm.cpp#L9728) | `GET_NUMBER_OF_FOLLOWERS` | Done | Done | SHARED | VM + host |
| [`07CB`](src/game/scm_vm.cpp#L9813) | `LISTEN_TO_PLAYER_GROUP_COMMANDS` | Done | Done | SHARED | VM + host |
| [`0940`](src/game/scm_vm.cpp#L9801) | `SET_GROUP_FOLLOW_STATUS` | Done | Done | SHARED | VM |
| [`0A20`](src/game/scm_vm.cpp#L9807) | `SET_PLAYER_GROUP_TO_FOLLOW_ALWAYS` | Done | Done | SHARED | VM |
| [`0A31`](src/game/scm_vm.cpp#L9808) | `SET_PLAYER_GROUP_TO_FOLLOW_NEVER` | Done | Done | SHARED | VM |
| [`06F0`](src/game/scm_vm.cpp#L9765) | `SET_GROUP_SEPARATION_RANGE` | Done | Done | SHARED | VM |
| [`087F`](src/game/scm_vm.cpp#L9772) | `SET_CHAR_NEVER_LEAVES_GROUP` | Done | Done | SHARED | VM + host |
| [`09DD`](src/game/scm_vm.cpp#L9781) | `MAKE_ROOM_IN_PLAYER_GANG_FOR_MISSION_PEDS` | Done | Done | SHARED | VM + host |

## Vehicle damage and collisions

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`01EC`](src/game/scm_vm.cpp#L9146) | `SET_CAR_HEAVY` | Done | Done | SHARED | VM + host |
| [`03AB`](src/game/scm_vm.cpp#L7335) | `SET_CAR_STRONG` | Done | Done | SHARED | VM + host |
| [`03ED`](src/game/scm_vm.cpp#L7338) | `SET_UPSIDEDOWN_CAR_NOT_DAMAGED` | Done | Done | SHARED | VM + host |
| [`03F4`](src/game/scm_vm.cpp#L7329) | `SET_ALL_CARS_CAN_BE_DAMAGED` | Done | Done | SHARED | VM |
| [`0495`](src/game/scm_vm.cpp#L8908) | `IS_CAR_ON_FIRE` | Done | Done | SHARED | VM + host |
| [`051D`](src/game/scm_vm.cpp#L10039) | `HAS_CAR_BEEN_DAMAGED_BY_CAR` | Done | Done | SHARED | VM + host |
| [`053F`](src/game/scm_vm.cpp#L7346) | `SET_CAN_BURST_CAR_TYRES` | Done | Done | SHARED | VM + host |
| [`081D`](src/game/scm_vm.cpp#L6833) | `SET_CAR_ENGINE_BROKEN` | Done | Done | SHARED | VM + host |
| [`099A`](src/game/scm_vm.cpp#L9147) | `SET_CAR_COLLISION` | Done | Done | SHARED | VM + host |
| [`0496`](src/game/scm_vm.cpp#L8228) | `IS_CAR_TYRE_BURST` | Done | Done | SHARED | VM + host |
| [`04FE`](src/game/scm_vm.cpp#L8229) | `BURST_CAR_TYRE` | Done | Done | SHARED | VM + host |
| [`0699`](src/game/scm_vm.cpp#L8230) | `FIX_CAR_TYRE` | Done | Done | SHARED | VM + host |
| [`0689`](src/game/scm_vm.cpp#L8237) | `POP_CAR_DOOR` | Done | Done | SHARED | VM + host |
| [`068A`](src/game/scm_vm.cpp#L8238) | `FIX_CAR_DOOR` | Done | Done | SHARED | VM + host |
| [`0697`](src/game/scm_vm.cpp#L8239) | `POP_CAR_PANEL` | Done | Done | SHARED | VM + host |
| [`0698`](src/game/scm_vm.cpp#L8240) | `FIX_CAR_PANEL` | Done | Done | SHARED | VM + host |
| [`0730`](src/game/scm_vm.cpp#L8241) | `DAMAGE_CAR_PANEL` | Done | Done | SHARED | VM + host |
| [`073C`](src/game/scm_vm.cpp#L8242) | `DAMAGE_CAR_DOOR` | Done | Done | SHARED | VM + host |
| [`09BB`](src/game/scm_vm.cpp#L8271) | `IS_CAR_DOOR_DAMAGED` | Done | Done | SHARED | VM + host |
| [`0224`](src/game/scm_vm.cpp#L9253) | `SET_CAR_HEALTH` | Done | Done | SHARED | VM + host |
| [`0A30`](src/game/scm_vm.cpp#L9319) | `FIX_CAR` | Done | Done | SHARED | VM + host |
| [`03C9`](src/game/scm_vm.cpp#L8223) | `IS_CAR_VISIBLY_DAMAGED` | Done | Done | SHARED | VM + host |

## Vehicle occupants and door control

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0430`](src/game/scm_vm.cpp#L8068) | `WARP_CHAR_INTO_CAR_AS_PASSENGER` | Done | Done | SHARED | VM + host |
| [`0526`](src/game/scm_vm.cpp#L7336) | `SET_CHAR_STAY_IN_CAR_WHEN_JACKED` | Done | Done | SHARED | VM + host |
| [`0560`](src/game/scm_vm.cpp#L8040) | `CREATE_RANDOM_CHAR_AS_DRIVER` | Done | Done | SHARED | VM + host |
| [`072A`](src/game/scm_vm.cpp#L8649) | `TASK_WARP_CHAR_INTO_CAR_AS_DRIVER` | Done | Done | SHARED | VM + host |
| [`072B`](src/game/scm_vm.cpp#L8648) | `TASK_WARP_CHAR_INTO_CAR_AS_PASSENGER` | Done | Done | SHARED | VM + host |
| [`08C6`](src/game/scm_vm.cpp#L6796) | `SET_CHAR_CAN_BE_KNOCKED_OFF_BIKE` | Done | Done | SHARED | VM + host |
| [`095E`](src/game/scm_vm.cpp#L8260) | `CONTROL_CAR_DOOR` | Done | Done | SHARED | VM + host |
| [`09C9`](src/game/scm_vm.cpp#L8127) | `REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION` | Done | Done | SHARED | VM + host |
| [`04E1`](src/game/scm_vm.cpp#L8252) | `POP_CAR_BOOT` | Done | Done | SHARED | VM + host |
| [`0508`](src/game/scm_vm.cpp#L8253) | `CLOSE_ALL_CAR_DOORS` | Done | Done | SHARED | VM + host |
| [`095F`](src/game/scm_vm.cpp#L8272) | `GET_DOOR_ANGLE_RATIO` | Done | Done | SHARED | VM + host |
| [`08A6`](src/game/scm_vm.cpp#L8261) | `OPEN_CAR_DOOR_A_BIT` | Done | Done | SHARED | VM + host |
| [`08A7`](src/game/scm_vm.cpp#L8270) | `IS_CAR_DOOR_FULLY_OPEN` | Done | Done | SHARED | VM + host |
| [`0657`](src/game/scm_vm.cpp#L8280) | `OPEN_CAR_DOOR` | Done | Done | SHARED | VM + host |

## Traffic behaviour and path switches

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`00AE`](src/game/scm_vm.cpp#L6672) | `SET_CAR_DRIVING_STYLE` | Partial | Done | PARTIAL | VM + host |
| [`048B`](src/game/scm_vm.cpp#L8193) | `SET_CAR_RANDOM_ROUTE_SEED` | Done | Done | SHARED | VM + host |
| [`06BB`](src/game/scm_vm.cpp#L8755) | `TASK_DRIVE_POINT_ROUTE` | Partial | Done | PARTIAL | VM + host |
| [`01E7`](src/game/scm_vm.cpp#L6772) | `SWITCH_ROADS_ON` | Done | Done | SHARED | VM |
| [`01E8`](src/game/scm_vm.cpp#L6772) | `SWITCH_ROADS_OFF` | Done | Done | SHARED | VM |
| [`022A`](src/game/scm_vm.cpp#L6773) | `SWITCH_PED_ROADS_ON` | Done | Done | SHARED | VM |
| [`022B`](src/game/scm_vm.cpp#L6773) | `SWITCH_PED_ROADS_OFF` | Done | Done | SHARED | VM |
| [`091D`](src/game/scm_vm.cpp#L6774) | `SWITCH_ROADS_BACK_TO_ORIGINAL` | Done | Done | SHARED | VM |
| [`091E`](src/game/scm_vm.cpp#L6774) | `SWITCH_PED_ROADS_BACK_TO_ORIGINAL` | Done | Done | SHARED | VM |
| [`0994`](src/game/scm_vm.cpp#L7183) | `MARK_ROAD_NODE_AS_DONT_WANDER` | Done | Done | SHARED | VM + host |

## Melee, recovery and threat scanning

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`07FE`](src/game/scm_vm.cpp#L8508) | `GIVE_MELEE_ATTACK_TO_CHAR` | Done | Done | SHARED | VM + host |
| [`05BB`](src/game/scm_vm.cpp#L8623) | `TASK_FALL_AND_GET_UP` | Done | Done | SHARED | VM + host |
| [`0673`](src/game/scm_vm.cpp#L8623) | `TASK_DIVE_AND_GET_UP` | Partial | Done | PARTIAL | VM + host |
| [`0946`](src/game/scm_vm.cpp#L8502) | `SET_CHAR_USES_UPPERBODY_DAMAGE_ANIMS_ONLY` | Partial | Done | PARTIAL | VM + host |
| [`0688`](src/game/scm_vm.cpp#L8621) | `TASK_TOGGLE_PED_THREAT_SCANNER` | Partial | Done | PARTIAL | VM + host |

## Script camera channels and collision

DS and PC share four deterministic shake profiles and test obstructions against resident collision geometry. The Linux `PC_TEST_CAMERA` fixture checks fixed shots, independent position, target and FOV tracks, persistence, script queries and render-only camera effects. The PC, Vita and 3DS renderers preserve vertical framing using a 4:3 reference screen.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0920`](src/game/scm_vm.cpp#L12462) | `CAMERA_SET_VECTOR_TRACK` | Done | Done | SHARED | VM |
| [`0936`](src/game/scm_vm.cpp#L12463) | `CAMERA_SET_VECTOR_MOVE` | Done | Done | SHARED | VM |
| [`0922`](src/game/scm_vm.cpp#L12475) | `CAMERA_SET_LERP_FOV` | Done | Done | SHARED | VM |
| [`099C`](src/game/scm_vm.cpp#L7281) | `CAMERA_SET_SHAKE_SIMULATION_SIMPLE` | Done | Done | SHARED | VM |
| [`09EC`](src/game/scm_vm.cpp#L7229) | `ALLOW_FIXED_CAMERA_COLLISION` | Done | Done | SHARED | VM |

## NPC approaches and following

Streamed NPCs use resident path nodes. Footstep tracking retains eight positions per actor.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05D9`](src/game/scm_vm.cpp#L8685) | `TASK_GOTO_CHAR` | Done | Done | SHARED | VM + host |
| [`06A8`](src/game/scm_vm.cpp#L8642) | `TASK_GOTO_CHAR_OFFSET` | Done | Done | SHARED | VM + host |
| [`0772`](src/game/scm_vm.cpp#L8691) | `TASK_GOTO_CAR` | Done | Done | SHARED | VM + host |
| [`0850`](src/game/scm_vm.cpp#L8692) | `TASK_FOLLOW_FOOTSTEPS` | Done | Done | SHARED | VM + host |
| [`0859`](src/game/scm_vm.cpp#L8693) | `TASK_WALK_ALONGSIDE_CHAR` | Done | Done | SHARED | VM + host |

## Street furniture and scripted attractors

The DS uses loaded street furniture and existing PED clips. Three related
commands remain partial. The fifth field of 061D is undocumented. 0621
supports matching sequence commands and standalone ATM or seating tasks.
08A0 recognizes BENCH, SEAT and ATM placements alongside script objects.
Other static map attractor types still need placement data.

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05C7`](src/game/scm_vm.cpp#L8629) | `TASK_USE_ATM` | Partial | Done | PARTIAL | VM + host |
| [`06B0`](src/game/scm_vm.cpp#L8630) | `TASK_SIT_DOWN` | Partial | Done | PARTIAL | VM + host |
| [`06E2`](src/game/scm_vm.cpp#L10841) | `TASK_GO_TO_OBJECT` | Done | Done | SHARED | VM + host |
| [`074C`](src/game/scm_vm.cpp#L8639) | `TASK_USE_ATTRACTOR` | Done | Done | SHARED | VM + host |
| [`0642`](src/game/scm_vm.cpp#L12062) | `IS_CHAR_AT_SCRIPTED_ATTRACTOR` | Done | Done | SHARED | VM + host |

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

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0114`](src/game/scm_vm.cpp#L7642) | `ADD_AMMO_TO_CHAR` | Done | Partial | PARTIAL | VM + host |
| [`017B`](src/game/scm_vm.cpp#L7643) | `SET_CHAR_AMMO` | Done | Partial | PARTIAL | VM + host |
| [`01C5`](src/game/scm_vm.cpp#L6595) | `DONT_REMOVE_CHAR` | Done | Partial | PARTIAL | VM + host |
| [`0237`](src/game/scm_vm.cpp#L7788) | `SET_GANG_WEAPONS` | Partial | Partial | PARTIAL | VM |
| [`0245`](src/game/scm_vm.cpp#L9902) | `SET_ANIM_GROUP_FOR_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`02CB`](src/game/scm_vm.cpp#L9364) | `IS_CHAR_ON_SCREEN` | Unverified | Partial | PARTIAL | VM + host |
| [`02D6`](src/game/scm_vm.cpp#L8335) | `IS_CHAR_SHOOTING_IN_AREA` | Done | Partial | PARTIAL | VM + host |
| [`031D`](src/game/scm_vm.cpp#L10023) | `HAS_CHAR_BEEN_DAMAGED_BY_WEAPON` | Partial | Partial | PARTIAL | VM |
| [`0321`](src/game/scm_vm.cpp#L8462) | `EXPLODE_CHAR_HEAD` | Unverified | Partial | PARTIAL | VM + host |
| [`0332`](src/game/scm_vm.cpp#L8499) | `SET_CHAR_BLEEDING` | Unverified | Partial | PARTIAL | VM + host |
| [`0337`](src/game/scm_vm.cpp#L6626) | `SET_CHAR_VISIBLE` | Unverified | Partial | PARTIAL | VM + host |
| [`0376`](src/game/scm_vm.cpp#L7991) | `CREATE_RANDOM_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`0393`](src/game/scm_vm.cpp#L10942) | `SET_CHAR_ANIM_SPEED` | Partial | Partial | PARTIAL | VM + host |
| [`039E`](src/game/scm_vm.cpp#L7349) | `SET_CHAR_CANT_BE_DRAGGED_OUT` | Done | Partial | PARTIAL | VM + host |
| [`03A3`](src/game/scm_vm.cpp#L6535) | `IS_CHAR_MALE` | Unverified | Partial | PARTIAL | VM + host |
| [`03FE`](src/game/scm_vm.cpp#L6540) | `SET_CHAR_MONEY` | Unverified | Partial | PARTIAL | VM + host |
| [`0433`](src/game/scm_vm.cpp#L8496) | `SET_CHAR_IS_CHRIS_CRIMINAL` | Unverified | Partial | PARTIAL | VM + host |
| [`0446`](src/game/scm_vm.cpp#L7347) | `SET_CHAR_SUFFERS_CRITICAL_HITS` | Done | Partial | PARTIAL | VM + host |
| [`0464`](src/game/scm_vm.cpp#L6419) | `ATTACH_CHAR_TO_CAR` | Done | Partial | PARTIAL | VM + host |
| [`0480`](src/game/scm_vm.cpp#L9354) | `CAN_CHAR_SEE_DEAD_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`0489`](src/game/scm_vm.cpp#L11050) | `SHUT_CHAR_UP` | Unverified | Partial | PARTIAL | VM + host |
| [`0491`](src/game/scm_vm.cpp#L7685) | `HAS_CHAR_GOT_WEAPON` | Done | Partial | PARTIAL | VM + host |
| [`04B8`](src/game/scm_vm.cpp#L7630) | `GET_CHAR_WEAPON_IN_SLOT` | Done | Partial | PARTIAL | VM + host |
| [`04C5`](src/game/scm_vm.cpp#L9366) | `HAS_CHAR_BEEN_PHOTOGRAPHED` | Unverified | Partial | PARTIAL | VM + host |
| [`04F4`](src/game/scm_vm.cpp#L6419) | `ATTACH_CHAR_TO_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`0503`](src/game/scm_vm.cpp#L9966) | `CREATE_SWAT_ROPE` | Unverified | Partial | PARTIAL | VM + host |
| [`051B`](src/game/scm_vm.cpp#L10037) | `HAS_CHAR_BEEN_DAMAGED_BY_CAR` | Done | Partial | PARTIAL | VM + host |
| [`054A`](src/game/scm_vm.cpp#L8505) | `SET_CHAR_CAN_BE_SHOT_IN_VEHICLE` | Done | Partial | PARTIAL | VM + host |
| [`0561`](src/game/scm_vm.cpp#L7996) | `CREATE_RANDOM_CHAR_AS_PASSENGER` | Unverified | Partial | PARTIAL | VM + host |
| [`0568`](src/game/scm_vm.cpp#L7348) | `SET_CHAR_NEVER_TARGETTED` | Done | Partial | PARTIAL | VM + host |
| [`0597`](src/game/scm_vm.cpp#L8331) | `IS_CHAR_DUCKING` | Partial | Partial | PARTIAL | VM + host |
| [`060F`](src/game/scm_vm.cpp#L6628) | `SET_SENSE_RANGE` | Unverified | Partial | PARTIAL | VM + host |
| [`0612`](src/game/scm_vm.cpp#L10944) | `SET_CHAR_ANIM_PLAYING_FLAG` | Partial | Partial | PARTIAL | VM + host |
| [`0614`](src/game/scm_vm.cpp#L10946) | `SET_CHAR_ANIM_CURRENT_TIME` | Partial | Partial | PARTIAL | VM + host |
| [`0619`](src/game/scm_vm.cpp#L12120) | `SET_CHAR_COLLISION` | Unverified | Partial | PARTIAL | VM + host |
| [`061A`](src/game/scm_vm.cpp#L10947) | `GET_CHAR_ANIM_TOTAL_TIME` | Partial | Partial | PARTIAL | VM + host |
| [`061D`](src/game/scm_vm.cpp#L11993) | `ADD_ATTRACTOR` | Unverified | Partial | PARTIAL | VM + host |
| [`061E`](src/game/scm_vm.cpp#L12022) | `CLEAR_ATTRACTOR` | Unverified | Partial | PARTIAL | VM + host |
| [`0621`](src/game/scm_vm.cpp#L12031) | `CREATE_CHAR_AT_ATTRACTOR` | Unverified | Partial | PARTIAL | VM + host |
| [`062F`](src/game/scm_vm.cpp#L9743) | `CREATE_GROUP` | Unverified | Partial | PARTIAL | VM |
| [`0630`](src/game/scm_vm.cpp#L9829) | `SET_GROUP_LEADER` | Unverified | Partial | PARTIAL | VM + host |
| [`0631`](src/game/scm_vm.cpp#L9830) | `SET_GROUP_MEMBER` | Unverified | Partial | PARTIAL | VM + host |
| [`0648`](src/game/scm_vm.cpp#L8674) | `SET_FOLLOW_NODE_THRESHOLD_DISTANCE` | Unverified | Partial | PARTIAL | VM + host |
| [`065C`](src/game/scm_vm.cpp#L12310) | `REMOVE_DECISION_MAKER` | Unverified | Partial | PARTIAL | VM |
| [`0680`](src/game/scm_vm.cpp#L12023) | `ADD_PEDTYPE_AS_ATTRACTOR_USER` | Unverified | Partial | PARTIAL | VM + host |
| [`06A7`](src/game/scm_vm.cpp#L6419) | `ATTACH_CHAR_TO_BIKE` | Done | Partial | PARTIAL | VM + host |
| [`06AC`](src/game/scm_vm.cpp#L8448) | `GET_CHAR_SPEED` | Unverified | Partial | PARTIAL | VM + host |
| [`06AD`](src/game/scm_vm.cpp#L12292) | `SET_GROUP_DECISION_MAKER` | Unverified | Partial | PARTIAL | VM |
| [`06AE`](src/game/scm_vm.cpp#L12253) | `LOAD_GROUP_DECISION_MAKER` | Unverified | Partial | PARTIAL | VM |
| [`06FF`](src/game/scm_vm.cpp#L6467) | `ARE_ANY_CHARS_NEAR_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`070B`](src/game/scm_vm.cpp#L10854) | `DROP_OBJECT` | Done | Partial | PARTIAL | VM + host |
| [`0749`](src/game/scm_vm.cpp#L12220) | `CLEAR_GROUP_DECISION_MAKER_EVENT_RESPONSE` | Unverified | Partial | PARTIAL | VM |
| [`074A`](src/game/scm_vm.cpp#L12221) | `ADD_GROUP_DECISION_MAKER_EVENT_RESPONSE` | Unverified | Partial | PARTIAL | VM |
| [`0770`](src/game/scm_vm.cpp#L8493) | `SET_CHAR_IS_TARGET_PRIORITY` | Done | Partial | PARTIAL | VM + host |
| [`077B`](src/game/scm_vm.cpp#L9885) | `CLEAR_CHAR_RELATIONSHIP` | Partial | Partial | PARTIAL | VM + host |
| [`077C`](src/game/scm_vm.cpp#L9886) | `CLEAR_ALL_CHAR_RELATIONSHIPS` | Partial | Partial | PARTIAL | VM + host |
| [`07A0`](src/game/scm_vm.cpp#L10828) | `PERFORM_SEQUENCE_TASK_FROM_PROGRESS` | Unverified | Partial | PARTIAL | VM + host |
| [`07A1`](src/game/scm_vm.cpp#L9935) | `SET_NEXT_DESIRED_MOVE_STATE` | Unverified | Partial | PARTIAL | VM |
| [`07A9`](src/game/scm_vm.cpp#L10459) | `IS_CHAR_IN_ANY_SEARCHLIGHT` | Unverified | Partial | PARTIAL | VM + host |
| [`07B3`](src/game/scm_vm.cpp#L9752) | `SET_GROUP_DEFAULT_TASK_ALLOCATOR` | Unverified | Partial | PARTIAL | VM |
| [`07DD`](src/game/scm_vm.cpp#L8507) | `SET_CHAR_SHOOT_RATE` | Partial | Partial | PARTIAL | VM + host |
| [`07E5`](src/game/scm_vm.cpp#L12257) | `COPY_CHAR_DECISION_MAKER` | Unverified | Partial | PARTIAL | VM |
| [`07E6`](src/game/scm_vm.cpp#L12254) | `COPY_GROUP_DECISION_MAKER` | Unverified | Partial | PARTIAL | VM |
| [`0816`](src/game/scm_vm.cpp#L6651) | `SET_CHAR_KINDA_STAY_IN_SAME_PLACE` | Unverified | Partial | PARTIAL | VM + host |
| [`0818`](src/game/scm_vm.cpp#L8327) | `IS_CHAR_IN_AIR` | Done | Partial | PARTIAL | VM + host |
| [`0819`](src/game/scm_vm.cpp#L6475) | `GET_CHAR_HEIGHT_ABOVE_GROUND` | Done | Partial | PARTIAL | VM + host |
| [`081A`](src/game/scm_vm.cpp#L8509) | `SET_CHAR_WEAPON_SKILL` | Partial | Partial | PARTIAL | VM + host |
| [`083C`](src/game/scm_vm.cpp#L6495) | `SET_CHAR_VELOCITY` | Done | Partial | PARTIAL | VM + host |
| [`083D`](src/game/scm_vm.cpp#L6513) | `GET_CHAR_VELOCITY` | Done | Partial | PARTIAL | VM + host |
| [`083E`](src/game/scm_vm.cpp#L6496) | `SET_CHAR_ROTATION` | Unverified | Partial | PARTIAL | VM + host |
| [`0856`](src/game/scm_vm.cpp#L6541) | `SET_CHAR_ALLOWED_TO_DUCK` | Partial | Partial | PARTIAL | VM + host |
| [`087D`](src/game/scm_vm.cpp#L10819) | `SET_GROUP_SEQUENCE` | Unverified | Partial | PARTIAL | VM + host |
| [`087E`](src/game/scm_vm.cpp#L8501) | `SET_CHAR_DROPS_WEAPONS_WHEN_DEAD` | Unverified | Partial | PARTIAL | VM + host |
| [`0887`](src/game/scm_vm.cpp#L6440) | `SET_HEADING_LIMIT_FOR_ATTACHED_CHAR` | Done | Partial | PARTIAL | VM + host |
| [`0889`](src/game/scm_vm.cpp#L6514) | `GET_DEAD_CHAR_COORDINATES` | Unverified | Partial | PARTIAL | VM + host |
| [`089F`](src/game/scm_vm.cpp#L6476) | `GET_PED_TYPE` | Partial | Partial | PARTIAL | VM + host |
| [`08C7`](src/game/scm_vm.cpp#L6554) | `SET_CHAR_COORDINATES_DONT_WARP_GANG` | Done | Partial | PARTIAL | VM + host |
| [`093B`](src/game/scm_vm.cpp#L8494) | `SET_CHAR_BULLETPROOF_VEST` | Unverified | Partial | PARTIAL | VM + host |
| [`0947`](src/game/scm_vm.cpp#L11023) | `SET_CHAR_SAY_CONTEXT` | Unverified | Partial | PARTIAL | VM + host |
| [`094D`](src/game/scm_vm.cpp#L11069) | `IS_CHAR_TALKING` | Unverified | Partial | PARTIAL | VM |
| [`094E`](src/game/scm_vm.cpp#L11052) | `DISABLE_CHAR_SPEECH` | Unverified | Partial | PARTIAL | VM + host |
| [`094F`](src/game/scm_vm.cpp#L11053) | `ENABLE_CHAR_SPEECH` | Unverified | Partial | PARTIAL | VM + host |
| [`0961`](src/game/scm_vm.cpp#L6653) | `SET_CHAR_KEEP_TASK` | Unverified | Partial | PARTIAL | VM + host |
| [`0978`](src/game/scm_vm.cpp#L12255) | `COPY_SHARED_CHAR_DECISION_MAKER` | Unverified | Partial | PARTIAL | VM |
| [`0982`](src/game/scm_vm.cpp#L8495) | `SET_CHAR_FORCE_DIE_IN_CAR` | Unverified | Partial | PARTIAL | VM + host |
| [`09A1`](src/game/scm_vm.cpp#L10854) | `DROP_SECOND_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`09A7`](src/game/scm_vm.cpp#L8497) | `SET_CHAR_DRUGGED_UP` | Unverified | Partial | PARTIAL | VM + host |
| [`09A8`](src/game/scm_vm.cpp#L8392) | `IS_CHAR_HEAD_MISSING` | Unverified | Partial | PARTIAL | VM + host |
| [`09B5`](src/game/scm_vm.cpp#L8503) | `SET_CHAR_SIGNAL_AFTER_KILL` | Unverified | Partial | PARTIAL | VM + host |
| [`09BC`](src/game/scm_vm.cpp#L6553) | `SET_CHAR_COORDINATES_DONT_WARP_GANG_NO_OFFSET` | Done | Partial | PARTIAL | VM + host |
| [`09D5`](src/game/scm_vm.cpp#L11024) | `SET_CHAR_SAY_CONTEXT_IMPORTANT` | Unverified | Partial | PARTIAL | VM + host |
| [`09D6`](src/game/scm_vm.cpp#L11025) | `SET_CHAR_SAY_SCRIPT` | Unverified | Partial | PARTIAL | VM + host |
| [`09F2`](src/game/scm_vm.cpp#L12317) | `DOES_DECISION_MAKER_EXIST` | Unverified | Partial | PARTIAL | VM |
| [`09F4`](src/game/scm_vm.cpp#L8675) | `IGNORE_HEIGHT_DIFFERENCE_FOLLOWING_NODES` | Unverified | Partial | PARTIAL | VM + host |
| [`09F6`](src/game/scm_vm.cpp#L7337) | `SET_CHAR_GET_OUT_UPSIDE_DOWN_CAR` | Unverified | Partial | PARTIAL | VM + host |
| [`0A27`](src/game/scm_vm.cpp#L8500) | `SET_DEATH_WEAPONS_PERSIST` | Unverified | Partial | PARTIAL | VM + host |

<a id="bereich-2"></a>
### NPC tasks (41)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05BC`](src/game/scm_vm.cpp#L8625) | `TASK_JUMP` | Partial | Partial | PARTIAL | VM + host |
| [`05BE`](src/game/scm_vm.cpp#L8627) | `TASK_DIE` | Unverified | Partial | PARTIAL | VM + host |
| [`05C0`](src/game/scm_vm.cpp#L8618) | `TASK_LOOK_AT_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`05C1`](src/game/scm_vm.cpp#L8628) | `TASK_SAY` | Unverified | Partial | PARTIAL | VM + host |
| [`05C2`](src/game/scm_vm.cpp#L8629) | `TASK_SHAKE_FIST` | Unverified | Partial | PARTIAL | VM + host |
| [`05C9`](src/game/scm_vm.cpp#L8636) | `TASK_LOOK_ABOUT` | Unverified | Partial | PARTIAL | VM + host |
| [`05D8`](src/game/scm_vm.cpp#L8753) | `TASK_FOLLOW_POINT_ROUTE` | Unverified | Partial | PARTIAL | VM + host |
| [`0603`](src/game/scm_vm.cpp#L8651) | `TASK_GO_TO_COORD_ANY_MEANS` | Unverified | Partial | PARTIAL | VM + host |
| [`0634`](src/game/scm_vm.cpp#L8559) | `TASK_KILL_CHAR_ON_FOOT_WHILE_DUCKING` | Partial | Partial | PARTIAL | VM + host |
| [`0635`](src/game/scm_vm.cpp#L8634) | `TASK_AIM_GUN_AT_CHAR` | Partial | Partial | PARTIAL | VM + host |
| [`0637`](src/game/scm_vm.cpp#L8560) | `TASK_GO_TO_COORD_WHILE_SHOOTING` | Unverified | Partial | PARTIAL | VM + host |
| [`0655`](src/game/scm_vm.cpp#L8618) | `TASK_LOOK_AT_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`0667`](src/game/scm_vm.cpp#L8561) | `TASK_AIM_GUN_AT_COORD` | Partial | Partial | PARTIAL | VM + host |
| [`0668`](src/game/scm_vm.cpp#L8635) | `TASK_SHOOT_AT_COORD` | Partial | Partial | PARTIAL | VM + host |
| [`0672`](src/game/scm_vm.cpp#L8562) | `TASK_DESTROY_CAR` | Partial | Partial | PARTIAL | VM + host |
| [`06A5`](src/game/scm_vm.cpp#L8623) | `TASK_DIVE_FROM_ATTACHMENT_AND_GET_UP` | Unverified | Partial | PARTIAL | VM + host |
| [`06A9`](src/game/scm_vm.cpp#L8618) | `TASK_LOOK_AT_COORD` | Unverified | Partial | PARTIAL | VM + host |
| [`06C2`](src/game/scm_vm.cpp#L8563) | `TASK_GO_TO_COORD_WHILE_AIMING` | Unverified | Partial | PARTIAL | VM + host |
| [`06E3`](src/game/scm_vm.cpp#L8549) | `TASK_WEAPON_ROLL` | Unverified | Partial | PARTIAL | VM + host |
| [`070A`](src/game/scm_vm.cpp#L10867) | `TASK_PICK_UP_OBJECT` | Done | Partial | PARTIAL | VM + host |
| [`0713`](src/game/scm_vm.cpp#L8564) | `TASK_DRIVE_BY` | Partial | Partial | PARTIAL | VM + host |
| [`0729`](src/game/scm_vm.cpp#L8620) | `TASK_USE_MOBILE_PHONE` | Unverified | Partial | PARTIAL | VM + host |
| [`074D`](src/game/scm_vm.cpp#L8565) | `TASK_SHOOT_AT_CHAR` | Partial | Partial | PARTIAL | VM + host |
| [`0762`](src/game/scm_vm.cpp#L8627) | `TASK_DEAD` | Unverified | Partial | PARTIAL | VM + host |
| [`078F`](src/game/scm_vm.cpp#L8624) | `TASK_CLIMB` | Partial | Partial | PARTIAL | VM + host |
| [`07A3`](src/game/scm_vm.cpp#L8566) | `TASK_GOTO_CHAR_AIMING` | Unverified | Partial | PARTIAL | VM + host |
| [`07A5`](src/game/scm_vm.cpp#L8567) | `TASK_KILL_CHAR_ON_FOOT_TIMED` | Partial | Partial | PARTIAL | VM + host |
| [`07A7`](src/game/scm_vm.cpp#L8626) | `TASK_JETPACK` | Done | Partial | PARTIAL | VM + host |
| [`07BC`](src/game/scm_vm.cpp#L8638) | `TASK_SET_CHAR_DECISION_MAKER` | Unverified | Partial | PARTIAL | VM + host |
| [`07C9`](src/game/scm_vm.cpp#L10842) | `TASK_COMPLEX_PICKUP_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`07CD`](src/game/scm_vm.cpp#L10887) | `TASK_CHAR_SLIDE_TO_COORD` | Unverified | Partial | PARTIAL | VM + host |
| [`0804`](src/game/scm_vm.cpp#L10888) | `TASK_CHAR_SLIDE_TO_COORD_AND_PLAY_ANIM` | Unverified | Partial | PARTIAL | VM + host |
| [`0817`](src/game/scm_vm.cpp#L8754) | `TASK_FOLLOW_PATROL_ROUTE` | Unverified | Partial | PARTIAL | VM + host |
| [`0829`](src/game/scm_vm.cpp#L10889) | `TASK_DIE_NAMED_ANIM` | Unverified | Partial | PARTIAL | VM + host |
| [`085B`](src/game/scm_vm.cpp#L8624) | `TASK_KINDA_STAY_IN_SAME_PLACE` | Unverified | Partial | PARTIAL | VM + host |
| [`088A`](src/game/scm_vm.cpp#L10890) | `TASK_PLAY_ANIM_WITH_FLAGS` | Partial | Partial | PARTIAL | VM + host |
| [`08A0`](src/game/scm_vm.cpp#L11935) | `TASK_USE_CLOSEST_MAP_ATTRACTOR` | Unverified | Partial | PARTIAL | VM + host |
| [`099F`](src/game/scm_vm.cpp#L8637) | `TASK_SET_IGNORE_WEAPON_RANGE_FLAG` | Unverified | Partial | PARTIAL | VM + host |
| [`09A0`](src/game/scm_vm.cpp#L10866) | `TASK_PICK_UP_SECOND_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`0A1A`](src/game/scm_vm.cpp#L10891) | `TASK_PLAY_ANIM_SECONDARY` | Unverified | Partial | PARTIAL | VM + host |
| [`0A1D`](src/game/scm_vm.cpp#L8633) | `TASK_HAND_GESTURE` | Unverified | Partial | PARTIAL | VM + host |

<a id="bereich-3"></a>
### Player and controls (34)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`00E2`](src/game/scm_vm.cpp#L8954) | `GET_PAD_STATE` | Done | Partial | PARTIAL | VM + host |
| [`015B`](src/game/scm_vm.cpp#L5284) | `SHAKE_PAD` | Unverified | Partial | PARTIAL | VM + host |
| [`0293`](src/game/scm_vm.cpp#L6785) | `GET_CONTROLLER_MODE` | Unverified | Partial | PARTIAL | VM |
| [`0297`](src/game/scm_vm.cpp#L8458) | `RESET_NUM_OF_MODELS_KILLED_BY_PLAYER` | Done | Partial | PARTIAL | VM |
| [`0298`](src/game/scm_vm.cpp#L8399) | `GET_NUM_OF_MODELS_KILLED_BY_PLAYER` | Done | Partial | PARTIAL | VM |
| [`03EE`](src/game/scm_vm.cpp#L6387) | `CAN_PLAYER_START_MISSION` | Unverified | Partial | PARTIAL | VM + host |
| [`03EF`](src/game/scm_vm.cpp#L12201) | `MAKE_PLAYER_SAFE_FOR_CUTSCENE` | Unverified | Partial | PARTIAL | VM |
| [`03FD`](src/game/scm_vm.cpp#L7266) | `SET_DRUNK_INPUT_DELAY` | Done | Partial | PARTIAL | VM |
| [`0494`](src/game/scm_vm.cpp#L8935) | `GET_POSITION_OF_ANALOGUE_STICKS` | Done | Partial | PARTIAL | VM + host |
| [`04E3`](src/game/scm_vm.cpp#L8484) | `SET_PLAYER_MOOD` | Unverified | Partial | PARTIAL | VM |
| [`0501`](src/game/scm_vm.cpp#L5977) | `SET_PLAYER_CAN_DO_DRIVE_BY` | Done | Partial | PARTIAL | VM |
| [`052C`](src/game/scm_vm.cpp#L7274) | `SET_PLAYER_DRUNKENNESS` | Partial | Partial | PARTIAL | VM |
| [`0563`](src/game/scm_vm.cpp#L7663) | `ENSURE_PLAYER_HAS_DRIVE_BY_WEAPON` | Done | Partial | PARTIAL | VM + host |
| [`06DF`](src/game/scm_vm.cpp#L5939) | `DELETE_PLAYER` | Unverified | Partial | PARTIAL | VM + host |
| [`070D`](src/game/scm_vm.cpp#L7924) | `BUILD_PLAYER_MODEL` | Partial | Partial | PARTIAL | VM + host |
| [`0784`](src/game/scm_vm.cpp#L7920) | `GIVE_PLAYER_CLOTHES` | Done | Partial | PARTIAL | VM + host |
| [`0793`](src/game/scm_vm.cpp#L7922) | `STORE_CLOTHES_STATE` | Done | Partial | PARTIAL | VM + host |
| [`0794`](src/game/scm_vm.cpp#L7923) | `RESTORE_CLOTHES_STATE` | Partial | Partial | PARTIAL | VM + host |
| [`0806`](src/game/scm_vm.cpp#L8400) | `GET_TOTAL_NUMBER_OF_PEDS_KILLED_BY_PLAYER` | Done | Partial | PARTIAL | VM |
| [`0858`](src/game/scm_vm.cpp#L10420) | `SET_HEADING_FOR_ATTACHED_PLAYER` | Unverified | Partial | PARTIAL | VM + host |
| [`0861`](src/game/scm_vm.cpp#L10421) | `IS_ATTACHED_PLAYER_HEADING_ACHIEVED` | Unverified | Partial | PARTIAL | VM + host |
| [`087B`](src/game/scm_vm.cpp#L7919) | `GIVE_PLAYER_CLOTHES_OUTSIDE_SHOP` | Done | Partial | PARTIAL | VM + host |
| [`08D0`](src/game/scm_vm.cpp#L6382) | `IS_SKIP_CUTSCENE_BUTTON_PRESSED` | Unverified | Partial | PARTIAL | VM + host |
| [`08F5`](src/game/scm_vm.cpp#L9761) | `MAKE_PLAYER_GANG_DISAPPEAR` | Unverified | Partial | PARTIAL | VM + host |
| [`08F6`](src/game/scm_vm.cpp#L9762) | `MAKE_PLAYER_GANG_REAPPEAR` | Unverified | Partial | PARTIAL | VM + host |
| [`08F7`](src/game/scm_vm.cpp#L7921) | `GET_CLOTHES_ITEM` | Done | Partial | PARTIAL | VM + host |
| [`0960`](src/game/scm_vm.cpp#L8968) | `SET_PLAYER_DISPLAY_VITAL_STATS_BUTTON` | Unverified | Partial | PARTIAL | VM |
| [`09C7`](src/game/scm_vm.cpp#L5929) | `SET_PLAYER_MODEL` | Partial | Partial | PARTIAL | VM + host |
| [`09D7`](src/game/scm_vm.cpp#L7219) | `FORCE_INTERIOR_LIGHTING_FOR_PLAYER` | Unverified | Partial | PARTIAL | VM |
| [`09D9`](src/game/scm_vm.cpp#L6081) | `USE_DETONATOR` | Done | Partial | PARTIAL | VM |
| [`09EB`](src/game/scm_vm.cpp#L5928) | `PLAYER_TAKE_OFF_GOGGLES` | Unverified | Partial | PARTIAL | VM + host |
| [`09FF`](src/game/scm_vm.cpp#L5412) | `SET_RESPAWN_POINT_FOR_DURATION_OF_MISSION` | Unverified | Partial | PARTIAL | VM |
| [`0A3A`](src/game/scm_vm.cpp#L8406) | `IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER` | Done | Partial | PARTIAL | VM + host |
| [`0A4A`](src/game/scm_vm.cpp#L5292) | `GET_PC_MOUSE_MOVEMENT` | Unverified | Partial | PARTIAL | VM + host |

<a id="bereich-4"></a>
### Vehicles and garages (40)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`01EA`](src/game/scm_vm.cpp#L8050) | `GET_MAXIMUM_NUMBER_OF_PASSENGERS` | Done | Partial | PARTIAL | VM + host |
| [`0216`](src/game/scm_vm.cpp#L6828) | `SET_TAXI_LIGHTS` | Unverified | Partial | PARTIAL | VM + host |
| [`02CA`](src/game/scm_vm.cpp#L9379) | `IS_CAR_ON_SCREEN` | Unverified | Partial | PARTIAL | VM + host |
| [`0338`](src/game/scm_vm.cpp#L9384) | `SET_CAR_VISIBLE` | Unverified | Partial | PARTIAL | VM + host |
| [`03A2`](src/game/scm_vm.cpp#L8122) | `SET_CAR_STATUS` | Unverified | Partial | PARTIAL | VM + host |
| [`046E`](src/game/scm_vm.cpp#L6006) | `GIVE_REMOTE_CONTROLLED_MODEL_TO_PLAYER` | Unverified | Partial | PARTIAL | VM + host |
| [`048A`](src/game/scm_vm.cpp#L6032) | `SET_ENABLE_RC_DETONATE` | Unverified | Partial | PARTIAL | VM |
| [`04D6`](src/game/scm_vm.cpp#L6033) | `SET_ENABLE_RC_DETONATE_ON_CONTACT` | Unverified | Partial | PARTIAL | VM |
| [`04DB`](src/game/scm_vm.cpp#L6029) | `REMOVE_RC_BUGGY` | Unverified | Partial | PARTIAL | VM + host |
| [`0506`](src/game/scm_vm.cpp#L7012) | `SET_CAR_MODEL_COMPONENTS` | Done | Partial | PARTIAL | VM |
| [`0594`](src/game/scm_vm.cpp#L7052) | `SET_VEHICLE_TO_FADE_IN` | Unverified | Partial | PARTIAL | VM + host |
| [`06FD`](src/game/scm_vm.cpp#L9108) | `SET_PLAYBACK_SPEED` | Unverified | Partial | PARTIAL | VM + host |
| [`0705`](src/game/scm_vm.cpp#L9106) | `START_PLAYBACK_RECORDED_CAR_USING_AI` | Unverified | Partial | PARTIAL | VM + host |
| [`0706`](src/game/scm_vm.cpp#L9109) | `SKIP_IN_PLAYBACK_RECORDED_CAR` | Unverified | Partial | PARTIAL | VM + host |
| [`070C`](src/game/scm_vm.cpp#L12556) | `EXPLODE_CAR_IN_CUTSCENE` | Unverified | Partial | PARTIAL | VM + host |
| [`0715`](src/game/scm_vm.cpp#L6018) | `TAKE_REMOTE_CONTROL_OF_CAR` | Unverified | Partial | PARTIAL | VM + host |
| [`0763`](src/game/scm_vm.cpp#L8862) | `SET_CAR_AS_MISSION_CAR` | Unverified | Partial | PARTIAL | VM + host |
| [`079D`](src/game/scm_vm.cpp#L10368) | `PLAYER_ENTERED_DOCK_CRANE` | Unverified | Partial | PARTIAL | VM + host |
| [`079E`](src/game/scm_vm.cpp#L10368) | `PLAYER_ENTERED_BUILDINGSITE_CRANE` | Unverified | Partial | PARTIAL | VM + host |
| [`07F9`](src/game/scm_vm.cpp#L10368) | `PLAYER_ENTERED_QUARRY_CRANE` | Unverified | Partial | PARTIAL | VM + host |
| [`07FA`](src/game/scm_vm.cpp#L10368) | `PLAYER_ENTERED_LAS_VEGAS_CRANE` | Unverified | Partial | PARTIAL | VM + host |
| [`0841`](src/game/scm_vm.cpp#L6646) | `SELECT_WEAPONS_FOR_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`084E`](src/game/scm_vm.cpp#L6659) | `SET_VEHICLE_CAN_BE_TARGETTED` | Unverified | Partial | PARTIAL | VM + host |
| [`085E`](src/game/scm_vm.cpp#L9107) | `START_PLAYBACK_RECORDED_CAR_LOOPED` | Unverified | Partial | PARTIAL | VM + host |
| [`0878`](src/game/scm_vm.cpp#L6742) | `SET_VEHICLE_DIRT_LEVEL` | Unverified | Partial | PARTIAL | VM + host |
| [`088B`](src/game/scm_vm.cpp#L6834) | `SET_VEHICLE_AIR_RESISTANCE_MULTIPLIER` | Partial | Partial | PARTIAL | VM + host |
| [`08CB`](src/game/scm_vm.cpp#L12557) | `EXPLODE_CAR_IN_CUTSCENE_SHAKE_AND_BITS` | Unverified | Partial | PARTIAL | VM + host |
| [`08F2`](src/game/scm_vm.cpp#L6660) | `VEHICLE_CAN_BE_TARGETTED_BY_HS_MISSILE` | Unverified | Partial | PARTIAL | VM + host |
| [`08F3`](src/game/scm_vm.cpp#L6661) | `SET_FREEBIES_IN_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`0939`](src/game/scm_vm.cpp#L10507) | `ATTACH_CAR_TO_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`0957`](src/game/scm_vm.cpp#L7344) | `VEHICLE_DOES_PROVIDE_COVER` | Done | Partial | PARTIAL | VM + host |
| [`0975`](src/game/scm_vm.cpp#L6760) | `IS_EMERGENCY_SERVICES_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`099B`](src/game/scm_vm.cpp#L9090) | `CHANGE_PLAYBACK_TO_USE_AI` | Unverified | Partial | PARTIAL | VM + host |
| [`09AB`](src/game/scm_vm.cpp#L11026) | `RANDOM_PASSENGER_SAY` | Unverified | Partial | PARTIAL | VM + host |
| [`09C4`](src/game/scm_vm.cpp#L7345) | `SET_PETROL_TANK_WEAKPOINT` | Unverified | Partial | PARTIAL | VM + host |
| [`09E9`](src/game/scm_vm.cpp#L6835) | `GIVE_NON_PLAYER_CAR_NITRO` | Partial | Partial | PARTIAL | VM + host |
| [`0A11`](src/game/scm_vm.cpp#L6837) | `SET_EXTRA_CAR_COLOURS` | Unverified | Partial | PARTIAL | VM + host |
| [`0A12`](src/game/scm_vm.cpp#L6838) | `GET_EXTRA_CAR_COLOURS` | Unverified | Partial | PARTIAL | VM + host |
| [`0A17`](src/game/scm_vm.cpp#L9386) | `SET_HAS_BEEN_OWNED_FOR_CAR_GENERATOR` | Unverified | Partial | PARTIAL | VM + host |
| [`0A21`](src/game/scm_vm.cpp#L6662) | `IMPROVE_CAR_BY_CHEATING` | Unverified | Partial | PARTIAL | VM + host |

<a id="bereich-5"></a>
### Aircraft, trains, boats and trailers (5)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0541`](src/game/scm_vm.cpp#L6084) | `FIRE_HUNTER_GUN` | Unverified | Partial | PARTIAL | VM + host |
| [`070E`](src/game/scm_vm.cpp#L7085) | `PLANE_ATTACK_PLAYER` | Unverified | Partial | PARTIAL | VM + host |
| [`0724`](src/game/scm_vm.cpp#L7086) | `HELI_ATTACK_PLAYER` | Unverified | Partial | PARTIAL | VM + host |
| [`08A2`](src/game/scm_vm.cpp#L7087) | `PLANE_ATTACK_PLAYER_USING_DOG_FIGHT` | Unverified | Partial | PARTIAL | VM + host |
| [`0A1C`](src/game/scm_vm.cpp#L6663) | `DISABLE_HELI_AUDIO` | Unverified | Partial | PARTIAL | VM + host |

<a id="bereich-6"></a>
### World and paths (57)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`02C0`](src/game/scm_vm.cpp#L7182) | `GET_CLOSEST_CHAR_NODE` | Unverified | Partial | PARTIAL | VM + host |
| [`02C1`](src/game/scm_vm.cpp#L8718) | `GET_CLOSEST_CAR_NODE` | Done | Partial | PARTIAL | VM + host |
| [`02DD`](src/game/scm_vm.cpp#L8023) | `GET_RANDOM_CHAR_IN_ZONE` | Unverified | Partial | PARTIAL | VM + host |
| [`0327`](src/game/scm_vm.cpp#L8839) | `GET_RANDOM_CAR_OF_TYPE_IN_AREA` | Unverified | Partial | PARTIAL | VM + host |
| [`0339`](src/game/scm_vm.cpp#L7839) | `IS_AREA_OCCUPIED` | Unverified | Partial | PARTIAL | VM + host |
| [`0356`](src/game/scm_vm.cpp#L6135) | `IS_EXPLOSION_IN_AREA` | Done | Partial | PARTIAL | VM + host |
| [`0363`](src/game/scm_vm.cpp#L7880) | `SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE` | Unverified | Partial | PARTIAL | VM + host |
| [`038A`](src/game/scm_vm.cpp#L7004) | `IS_POINT_OBSCURED_BY_A_MISSION_ENTITY` | Unverified | Partial | PARTIAL | VM + host |
| [`03B6`](src/game/scm_vm.cpp#L7878) | `SWAP_NEAREST_BUILDING_MODEL` | Unverified | Partial | PARTIAL | VM + host |
| [`03BA`](src/game/scm_vm.cpp#L8147) | `CLEAR_AREA_OF_CARS` | Unverified | Partial | PARTIAL | VM + host |
| [`03D3`](src/game/scm_vm.cpp#L8719) | `GET_CLOSEST_CAR_NODE_WITH_HEADING` | Done | Partial | PARTIAL | VM + host |
| [`042B`](src/game/scm_vm.cpp#L6615) | `CLEAR_AREA_OF_CHARS` | Unverified | Partial | PARTIAL | VM + host |
| [`048C`](src/game/scm_vm.cpp#L11550) | `IS_ANY_PICKUP_AT_COORDS` | Done | Partial | PARTIAL | VM + host |
| [`04A5`](src/game/scm_vm.cpp#L11558) | `GET_DEAD_CHAR_PICKUP_COORDS` | Unverified | Partial | PARTIAL | VM + host |
| [`04B9`](src/game/scm_vm.cpp#L8705) | `GET_CLOSEST_STRAIGHT_ROAD` | Unverified | Partial | PARTIAL | VM + host |
| [`04D3`](src/game/scm_vm.cpp#L8720) | `GET_NTH_CLOSEST_CAR_NODE` | Done | Partial | PARTIAL | VM + host |
| [`04F9`](src/game/scm_vm.cpp#L7210) | `SET_EXTRA_COLOURS` | Done | Partial | PARTIAL | VM |
| [`04FA`](src/game/scm_vm.cpp#L7211) | `CLEAR_EXTRA_COLOURS` | Done | Partial | PARTIAL | VM |
| [`053E`](src/game/scm_vm.cpp#L8840) | `GET_RANDOM_CAR_OF_TYPE_IN_AREA_NO_SAVE` | Unverified | Partial | PARTIAL | VM + host |
| [`0606`](src/game/scm_vm.cpp#L6970) | `LOAD_PATH_NODES_IN_AREA` | Unverified | Partial | PARTIAL | VM |
| [`06BC`](src/game/scm_vm.cpp#L6097) | `FIRE_SINGLE_BULLET` | Done | Partial | PARTIAL | VM + host |
| [`06BD`](src/game/scm_vm.cpp#L9339) | `IS_LINE_OF_SIGHT_CLEAR` | Done | Partial | PARTIAL | VM + host |
| [`06F8`](src/game/scm_vm.cpp#L8721) | `GET_NTH_CLOSEST_CAR_NODE_WITH_HEADING` | Done | Partial | PARTIAL | VM + host |
| [`0702`](src/game/scm_vm.cpp#L6971) | `GET_PERCENTAGE_TAGGED_IN_AREA` | Done | Partial | PARTIAL | VM |
| [`0703`](src/game/scm_vm.cpp#L6972) | `SET_TAG_STATUS_IN_AREA` | Done | Partial | PARTIAL | VM |
| [`072D`](src/game/scm_vm.cpp#L9016) | `IS_FLAME_IN_ANGLED_AREA_2D` | Unverified | Partial | PARTIAL | VM + host |
| [`072E`](src/game/scm_vm.cpp#L9016) | `IS_FLAME_IN_ANGLED_AREA_3D` | Unverified | Partial | PARTIAL | VM + host |
| [`073E`](src/game/scm_vm.cpp#L8841) | `GET_RANDOM_CAR_IN_SPHERE_NO_SAVE` | Unverified | Partial | PARTIAL | VM + host |
| [`073F`](src/game/scm_vm.cpp#L8024) | `GET_RANDOM_CHAR_IN_SPHERE` | Unverified | Partial | PARTIAL | VM + host |
| [`0754`](src/game/scm_vm.cpp#L8735) | `FLUSH_PATROL_ROUTE` | Unverified | Partial | PARTIAL | VM + host |
| [`0755`](src/game/scm_vm.cpp#L8740) | `EXTEND_PATROL_ROUTE` | Unverified | Partial | PARTIAL | VM + host |
| [`07A6`](src/game/scm_vm.cpp#L6949) | `GET_NEAREST_TAG_POSITION` | Done | Partial | PARTIAL | VM |
| [`07DF`](src/game/scm_vm.cpp#L7829) | `REMOVE_OIL_PUDDLES_IN_AREA` | Unverified | Partial | PARTIAL | VM + host |
| [`0810`](src/game/scm_vm.cpp#L8883) | `GET_PARKING_NODE_IN_AREA` | Unverified | Partial | PARTIAL | VM + host |
| [`0814`](src/game/scm_vm.cpp#L12085) | `ADD_STUNT_JUMP` | Done | Partial | PARTIAL | VM |
| [`0830`](src/game/scm_vm.cpp#L6679) | `SET_POOL_TABLE_COORDS` | Unverified | Partial | PARTIAL | VM + host |
| [`0855`](src/game/scm_vm.cpp#L9926) | `GET_SOUND_LEVEL_AT_COORDS` | Unverified | Partial | PARTIAL | VM + host |
| [`0866`](src/game/scm_vm.cpp#L10259) | `GET_CLOSEST_STEALABLE_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`0876`](src/game/scm_vm.cpp#L6147) | `CREATE_BIRDS` | Unverified | Partial | PARTIAL | VM + host |
| [`088D`](src/game/scm_vm.cpp#L7879) | `SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE` | Unverified | Partial | PARTIAL | VM + host |
| [`089E`](src/game/scm_vm.cpp#L7977) | `GET_RANDOM_CHAR_IN_SPHERE_ONLY_DRUGS_BUYERS` | Unverified | Partial | PARTIAL | VM + host |
| [`08B3`](src/game/scm_vm.cpp#L12166) | `SET_ZONE_FOR_GANG_WARS_TRAINING` | Done | Partial | PARTIAL | VM + host |
| [`08CA`](src/game/scm_vm.cpp#L7784) | `INIT_ZONE_POPULATION_SETTINGS` | Partial | Partial | PARTIAL | VM + host |
| [`08E5`](src/game/scm_vm.cpp#L8015) | `GET_RANDOM_CHAR_IN_SPHERE_NO_BRAIN` | Unverified | Partial | PARTIAL | VM + host |
| [`08FD`](src/game/scm_vm.cpp#L7228) | `SET_HEATHAZE_EFFECT` | Unverified | Partial | PARTIAL | VM |
| [`091C`](src/game/scm_vm.cpp#L11936) | `GET_USER_OF_CLOSEST_MAP_ATTRACTOR` | Unverified | Partial | PARTIAL | VM + host |
| [`092E`](src/game/scm_vm.cpp#L8453) | `GET_WATER_HEIGHT_AT_COORDS` | Unverified | Partial | PARTIAL | VM + host |
| [`0971`](src/game/scm_vm.cpp#L7217) | `SYNC_WATER` | Unverified | Partial | PARTIAL | VM |
| [`0980`](src/game/scm_vm.cpp#L6283) | `EXTINGUISH_FIRE_AT_POINT` | Done | Partial | PARTIAL | VM + host |
| [`0985`](src/game/scm_vm.cpp#L7862) | `SET_CHAR_USES_COLLISION_CLOSEST_OBJECT_OF_TYPE` | Unverified | Partial | PARTIAL | VM + host |
| [`0986`](src/game/scm_vm.cpp#L6273) | `CLEAR_ALL_SCRIPT_FIRE_FLAGS` | Done | Partial | PARTIAL | VM |
| [`09C0`](src/game/scm_vm.cpp#L8842) | `GET_RANDOM_CAR_OF_TYPE_IN_ANGLED_AREA_NO_SAVE` | Unverified | Partial | PARTIAL | VM + host |
| [`09C3`](src/game/scm_vm.cpp#L7612) | `IS_COP_VEHICLE_IN_AREA_3D_NO_SAVE` | Unverified | Partial | PARTIAL | VM + host |
| [`09DA`](src/game/scm_vm.cpp#L11551) | `IS_MONEY_PICKUP_AT_COORDS` | Done | Partial | PARTIAL | VM + host |
| [`0A24`](src/game/scm_vm.cpp#L6700) | `SET_DISABLE_MILITARY_ZONES` | Unverified | Partial | PARTIAL | VM |
| [`0A3E`](src/game/scm_vm.cpp#L7978) | `GET_RANDOM_CHAR_IN_AREA_OFFSET_NO_SAVE` | Unverified | Partial | PARTIAL | VM + host |
| [`0A45`](src/game/scm_vm.cpp#L7140) | `SET_RAILTRACK_RESISTANCE_MULT` | Unverified | Partial | PARTIAL | VM |

<a id="bereich-7"></a>
### Objects and pickups (44)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`02CC`](src/game/scm_vm.cpp#L9365) | `IS_OBJECT_ON_SCREEN` | Unverified | Partial | PARTIAL | VM + host |
| [`02E1`](src/game/scm_vm.cpp#L11510) | `CREATE_MONEY_PICKUP` | Done | Partial | PARTIAL | VM + host |
| [`034D`](src/game/scm_vm.cpp#L10327) | `ROTATE_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`034E`](src/game/scm_vm.cpp#L10328) | `SLIDE_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`035D`](src/game/scm_vm.cpp#L8467) | `MAKE_OBJECT_TARGETTABLE` | Unverified | Partial | PARTIAL | VM + host |
| [`0366`](src/game/scm_vm.cpp#L10738) | `HAS_OBJECT_BEEN_DAMAGED` | Unverified | Partial | PARTIAL | VM + host |
| [`0418`](src/game/scm_vm.cpp#L10693) | `SET_OBJECT_DRAW_LAST` | Unverified | Partial | PARTIAL | VM + host |
| [`0453`](src/game/scm_vm.cpp#L10659) | `SET_OBJECT_ROTATION` | Unverified | Partial | PARTIAL | VM + host |
| [`04A6`](src/game/scm_vm.cpp#L11511) | `CREATE_PROTECTION_PICKUP` | Unverified | Partial | PARTIAL | VM + host |
| [`04D9`](src/game/scm_vm.cpp#L10701) | `SET_OBJECT_RECORDS_COLLISIONS` | Unverified | Partial | PARTIAL | VM + host |
| [`04E7`](src/game/scm_vm.cpp#L10298) | `IS_OBJECT_IN_WATER` | Unverified | Partial | PARTIAL | VM + host |
| [`050E`](src/game/scm_vm.cpp#L10123) | `SORT_OUT_OBJECT_COLLISION_WITH_CAR` | Unverified | Partial | PARTIAL | VM + host |
| [`0517`](src/game/scm_vm.cpp#L11505) | `CREATE_LOCKED_PROPERTY_PICKUP` | Unverified | Partial | PARTIAL | VM + host |
| [`0518`](src/game/scm_vm.cpp#L11506) | `CREATE_FORSALE_PROPERTY_PICKUP` | Unverified | Partial | PARTIAL | VM + host |
| [`05A3`](src/game/scm_vm.cpp#L10299) | `IS_OBJECT_STATIC` | Unverified | Partial | PARTIAL | VM + host |
| [`05A7`](src/game/scm_vm.cpp#L10661) | `ADD_VELOCITY_RELATIVE_TO_OBJECT_VELOCITY` | Unverified | Partial | PARTIAL | VM + host |
| [`0654`](src/game/scm_vm.cpp#L10694) | `SET_OBJECT_RENDER_SCORCHED` | Unverified | Partial | PARTIAL | VM + host |
| [`0681`](src/game/scm_vm.cpp#L10598) | `ATTACH_OBJECT_TO_CAR` | Unverified | Partial | PARTIAL | VM + host |
| [`0682`](src/game/scm_vm.cpp#L10614) | `DETACH_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`069A`](src/game/scm_vm.cpp#L10599) | `ATTACH_OBJECT_TO_OBJECT` | Done | Partial | PARTIAL | VM + host |
| [`069B`](src/game/scm_vm.cpp#L10600) | `ATTACH_OBJECT_TO_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`075A`](src/game/scm_vm.cpp#L10184) | `PLAY_OBJECT_ANIM` | Unverified | Partial | PARTIAL | VM + host |
| [`080A`](src/game/scm_vm.cpp#L11461) | `GET_LEVEL_DESIGN_COORDS_FOR_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`0815`](src/game/scm_vm.cpp#L11484) | `SET_OBJECT_COORDINATES_AND_VELOCITY` | Unverified | Partial | PARTIAL | VM + host |
| [`0827`](src/game/scm_vm.cpp#L7905) | `CONNECT_LODS` | Unverified | Partial | PARTIAL | VM + host |
| [`0833`](src/game/scm_vm.cpp#L9367) | `HAS_OBJECT_BEEN_PHOTOGRAPHED` | Unverified | Partial | PARTIAL | VM + host |
| [`0836`](src/game/scm_vm.cpp#L10185) | `SET_OBJECT_ANIM_SPEED` | Unverified | Partial | PARTIAL | VM + host |
| [`0875`](src/game/scm_vm.cpp#L10692) | `SET_OBJECT_ONLY_DAMAGED_BY_PLAYER` | Unverified | Partial | PARTIAL | VM + host |
| [`08D2`](src/game/scm_vm.cpp#L10161) | `SET_OBJECT_SCALE` | Unverified | Partial | PARTIAL | VM + host |
| [`08FF`](src/game/scm_vm.cpp#L10683) | `HAS_OBJECT_BEEN_DAMAGED_BY_WEAPON` | Unverified | Partial | PARTIAL | VM + host |
| [`0905`](src/game/scm_vm.cpp#L10697) | `LOCK_DOOR` | Unverified | Partial | PARTIAL | VM + host |
| [`0906`](src/game/scm_vm.cpp#L10162) | `SET_OBJECT_MASS` | Unverified | Partial | PARTIAL | VM + host |
| [`0907`](src/game/scm_vm.cpp#L10177) | `GET_OBJECT_MASS` | Unverified | Partial | PARTIAL | VM + host |
| [`0908`](src/game/scm_vm.cpp#L10163) | `SET_OBJECT_TURN_MASS` | Unverified | Partial | PARTIAL | VM + host |
| [`0909`](src/game/scm_vm.cpp#L10178) | `GET_OBJECT_TURN_MASS` | Unverified | Partial | PARTIAL | VM + host |
| [`0958`](src/game/scm_vm.cpp#L11507) | `CREATE_SNAPSHOT_PICKUP` | Unverified | Partial | PARTIAL | VM + host |
| [`0959`](src/game/scm_vm.cpp#L11508) | `CREATE_HORSESHOE_PICKUP` | Unverified | Partial | PARTIAL | VM + host |
| [`095A`](src/game/scm_vm.cpp#L11509) | `CREATE_OYSTER_PICKUP` | Unverified | Partial | PARTIAL | VM + host |
| [`0977`](src/game/scm_vm.cpp#L11975) | `IS_OBJECT_WITHIN_BRAIN_ACTIVATION_RANGE` | Unverified | Partial | PARTIAL | VM + host |
| [`0984`](src/game/scm_vm.cpp#L10300) | `GET_OBJECT_MODEL` | Unverified | Partial | PARTIAL | VM + host |
| [`09A2`](src/game/scm_vm.cpp#L10265) | `REMOVE_OBJECT_ELEGANTLY` | Unverified | Partial | PARTIAL | VM + host |
| [`09CA`](src/game/scm_vm.cpp#L10703) | `SET_OBJECT_PROOFS` | Unverified | Partial | PARTIAL | VM + host |
| [`09FC`](src/game/scm_vm.cpp#L11451) | `IS_OBJECT_INTERSECTING_WORLD` | Unverified | Partial | PARTIAL | VM + host |
| [`0A0A`](src/game/scm_vm.cpp#L11956) | `ENABLE_DISABLED_ATTRACTORS_ON_OBJECT` | Unverified | Partial | PARTIAL | VM + host |

<a id="bereich-8"></a>
### Camera and cutscenes (33)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0003`](src/game/scm_vm.cpp#L5224) | `SHAKE_CAM` | Done | Partial | PARTIAL | VM |
| [`00C2`](src/game/scm_vm.cpp#L9338) | `IS_POINT_ON_SCREEN` | Unverified | Partial | PARTIAL | VM + host |
| [`00C3`](src/game/scm_vm.cpp#L5272) | `DEBUG_ON` | Unverified | Partial | PARTIAL | VM |
| [`00C4`](src/game/scm_vm.cpp#L5273) | `DEBUG_OFF` | Unverified | Partial | PARTIAL | VM |
| [`0158`](src/game/scm_vm.cpp#L12366) | `POINT_CAMERA_AT_CAR` | Partial | Partial | PARTIAL | VM + host |
| [`0159`](src/game/scm_vm.cpp#L12367) | `POINT_CAMERA_AT_CHAR` | Partial | Partial | PARTIAL | VM + host |
| [`015A`](src/game/scm_vm.cpp#L12537) | `RESTORE_CAMERA` | Done | Partial | PARTIAL | VM + host |
| [`0244`](src/game/scm_vm.cpp#L12637) | `SET_CUTSCENE_OFFSET` | Unverified | Partial | PARTIAL | VM |
| [`032A`](src/game/scm_vm.cpp#L7225) | `SET_CAMERA_ZOOM` | Unverified | Partial | PARTIAL | VM |
| [`041D`](src/game/scm_vm.cpp#L7298) | `SET_NEAR_CLIP` | Unverified | Partial | PARTIAL | VM |
| [`0454`](src/game/scm_vm.cpp#L12506) | `GET_DEBUG_CAMERA_COORDINATES` | Unverified | Partial | PARTIAL | VM + host |
| [`0460`](src/game/scm_vm.cpp#L12528) | `SET_INTERPOLATION_PARAMETERS` | Unverified | Partial | PARTIAL | VM |
| [`0463`](src/game/scm_vm.cpp#L12507) | `GET_DEBUG_CAMERA_POINT_AT` | Unverified | Partial | PARTIAL | VM + host |
| [`05A0`](src/game/scm_vm.cpp#L12501) | `IS_DEBUG_CAMERA_ON` | Unverified | Partial | PARTIAL | VM + host |
| [`0679`](src/game/scm_vm.cpp#L12385) | `ATTACH_CAMERA_TO_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`067A`](src/game/scm_vm.cpp#L12386) | `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`067B`](src/game/scm_vm.cpp#L12387) | `ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`067C`](src/game/scm_vm.cpp#L12388) | `ATTACH_CAMERA_TO_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`067D`](src/game/scm_vm.cpp#L12389) | `ATTACH_CAMERA_TO_CHAR_LOOK_AT_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`067E`](src/game/scm_vm.cpp#L12390) | `ATTACH_CAMERA_TO_CHAR_LOOK_AT_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`06E0`](src/game/scm_vm.cpp#L5890) | `SET_TWO_PLAYER_CAMERA_MODE` | Unverified | Partial | PARTIAL | VM |
| [`0822`](src/game/scm_vm.cpp#L12591) | `SET_FIRST_PERSON_IN_CAR_CAMERA_MODE` | Unverified | Partial | PARTIAL | VM |
| [`0834`](src/game/scm_vm.cpp#L7281) | `DO_CAMERA_BUMP` | Done | Partial | PARTIAL | VM |
| [`08D1`](src/game/scm_vm.cpp#L12569) | `GET_CUTSCENE_OFFSET` | Unverified | Partial | PARTIAL | VM + host |
| [`08F0`](src/game/scm_vm.cpp#L12575) | `APPEND_TO_NEXT_CUTSCENE` | Unverified | Partial | PARTIAL | VM + host |
| [`0924`](src/game/scm_vm.cpp#L7299) | `SET_DARKNESS_EFFECT` | Unverified | Partial | PARTIAL | VM |
| [`093D`](src/game/scm_vm.cpp#L12595) | `SET_CINEMA_CAMERA` | Unverified | Partial | PARTIAL | VM |
| [`0944`](src/game/scm_vm.cpp#L12368) | `SET_CAMERA_IN_FRONT_OF_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`09AD`](src/game/scm_vm.cpp#L7301) | `SET_PLAYER_IN_CAR_CAMERA_MODE` | Unverified | Partial | PARTIAL | VM |
| [`09EF`](src/game/scm_vm.cpp#L7257) | `SET_VEHICLE_CAMERA_TWEAK` | Unverified | Partial | PARTIAL | VM |
| [`0A1E`](src/game/scm_vm.cpp#L9368) | `TAKE_PHOTO` | Unverified | Partial | PARTIAL | VM + host |
| [`0A25`](src/game/scm_vm.cpp#L12409) | `SET_CAMERA_POSITION_UNFIXED` | Done | Partial | PARTIAL | VM + host |
| [`0A2F`](src/game/scm_vm.cpp#L7300) | `SET_PHOTO_CAMERA_EFFECT` | Unverified | Partial | PARTIAL | VM |

<a id="bereich-9"></a>
### Lighting and effects (38)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`016F`](src/game/scm_vm.cpp#L6222) | `DRAW_SHADOW` | Done | Partial | PARTIAL | VM + host |
| [`020C`](src/game/scm_vm.cpp#L6113) | `ADD_EXPLOSION` | Partial | Partial | PARTIAL | VM + host |
| [`024F`](src/game/scm_vm.cpp#L6224) | `DRAW_CORONA` | Unverified | Partial | PARTIAL | VM + host |
| [`02CF`](src/game/scm_vm.cpp#L6249) | `START_SCRIPT_FIRE` | Done | Partial | PARTIAL | VM + host |
| [`0325`](src/game/scm_vm.cpp#L6044) | `START_CAR_FIRE` | Done | Partial | PARTIAL | VM + host |
| [`0326`](src/game/scm_vm.cpp#L6045) | `START_CHAR_FIRE` | Done | Partial | PARTIAL | VM + host |
| [`03A1`](src/game/scm_vm.cpp#L6075) | `DRAW_SPHERE` | Unverified | Partial | PARTIAL | VM + host |
| [`04D5`](src/game/scm_vm.cpp#L6225) | `DRAW_WEAPONSHOP_CORONA` | Unverified | Partial | PARTIAL | VM + host |
| [`0565`](src/game/scm_vm.cpp#L6114) | `ADD_EXPLOSION_NO_SOUND` | Partial | Partial | PARTIAL | VM + host |
| [`058A`](src/game/scm_vm.cpp#L6096) | `ADD_BIG_GUN_FLASH` | Done | Partial | PARTIAL | VM + host |
| [`064B`](src/game/scm_vm.cpp#L6328) | `CREATE_FX_SYSTEM` | Unverified | Partial | PARTIAL | VM + host |
| [`064C`](src/game/scm_vm.cpp#L6338) | `PLAY_FX_SYSTEM` | Unverified | Partial | PARTIAL | VM |
| [`064E`](src/game/scm_vm.cpp#L6339) | `STOP_FX_SYSTEM` | Unverified | Partial | PARTIAL | VM |
| [`064F`](src/game/scm_vm.cpp#L6340) | `PLAY_AND_KILL_FX_SYSTEM` | Unverified | Partial | PARTIAL | VM |
| [`0650`](src/game/scm_vm.cpp#L6341) | `KILL_FX_SYSTEM` | Unverified | Partial | PARTIAL | VM |
| [`0669`](src/game/scm_vm.cpp#L6290) | `CREATE_FX_SYSTEM_ON_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`066A`](src/game/scm_vm.cpp#L6290) | `CREATE_FX_SYSTEM_ON_CHAR_WITH_DIRECTION` | Unverified | Partial | PARTIAL | VM + host |
| [`066B`](src/game/scm_vm.cpp#L6291) | `CREATE_FX_SYSTEM_ON_CAR` | Unverified | Partial | PARTIAL | VM + host |
| [`066C`](src/game/scm_vm.cpp#L6291) | `CREATE_FX_SYSTEM_ON_CAR_WITH_DIRECTION` | Unverified | Partial | PARTIAL | VM + host |
| [`066D`](src/game/scm_vm.cpp#L6292) | `CREATE_FX_SYSTEM_ON_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`066E`](src/game/scm_vm.cpp#L6292) | `CREATE_FX_SYSTEM_ON_OBJECT_WITH_DIRECTION` | Unverified | Partial | PARTIAL | VM + host |
| [`06B1`](src/game/scm_vm.cpp#L10547) | `CREATE_SEARCHLIGHT` | Unverified | Partial | PARTIAL | VM + host |
| [`06B4`](src/game/scm_vm.cpp#L10562) | `MOVE_SEARCHLIGHT_BETWEEN_COORDS` | Unverified | Partial | PARTIAL | VM + host |
| [`06B5`](src/game/scm_vm.cpp#L10563) | `POINT_SEARCHLIGHT_AT_COORD` | Unverified | Partial | PARTIAL | VM + host |
| [`06B6`](src/game/scm_vm.cpp#L10564) | `POINT_SEARCHLIGHT_AT_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`06B7`](src/game/scm_vm.cpp#L10566) | `IS_CHAR_IN_SEARCHLIGHT` | Unverified | Partial | PARTIAL | VM + host |
| [`06BF`](src/game/scm_vm.cpp#L10565) | `POINT_SEARCHLIGHT_AT_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`06C0`](src/game/scm_vm.cpp#L10458) | `IS_VEHICLE_IN_SEARCHLIGHT` | Unverified | Partial | PARTIAL | VM + host |
| [`06C1`](src/game/scm_vm.cpp#L10548) | `CREATE_SEARCHLIGHT_ON_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`06CA`](src/game/scm_vm.cpp#L10482) | `ATTACH_SEARCHLIGHT_TO_SEARCHLIGHT_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`0883`](src/game/scm_vm.cpp#L6314) | `ATTACH_FX_SYSTEM_TO_CHAR_BONE` | Unverified | Partial | PARTIAL | VM + host |
| [`08EB`](src/game/scm_vm.cpp#L6148) | `ADD_SPARKS` | Unverified | Partial | PARTIAL | VM + host |
| [`0941`](src/game/scm_vm.cpp#L10483) | `SET_SEARCHLIGHT_CLIP_IF_COLLIDING` | Unverified | Partial | PARTIAL | VM + host |
| [`0948`](src/game/scm_vm.cpp#L6115) | `ADD_EXPLOSION_VARIABLE_SHAKE` | Partial | Partial | PARTIAL | VM + host |
| [`095C`](src/game/scm_vm.cpp#L6203) | `ADD_SMOKE_PARTICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`09B8`](src/game/scm_vm.cpp#L6173) | `ADD_BLOOD` | Unverified | Partial | PARTIAL | VM + host |
| [`09E5`](src/game/scm_vm.cpp#L6223) | `DRAW_LIGHT_WITH_RANGE` | Unverified | Partial | PARTIAL | VM + host |
| [`0A02`](src/game/scm_vm.cpp#L10484) | `SWITCH_ON_GROUND_SEARCHLIGHT` | Unverified | Partial | PARTIAL | VM + host |

<a id="bereich-10"></a>
### HUD, radar and text (53)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0161`](src/game/scm_vm.cpp#L12703) | `ADD_BLIP_FOR_CAR_OLD` | Unverified | Partial | PARTIAL | VM + host |
| [`0167`](src/game/scm_vm.cpp#L12704) | `ADD_BLIP_FOR_COORD_OLD` | Unverified | Partial | PARTIAL | VM + host |
| [`01E4`](src/game/scm_vm.cpp#L11411) | `PRINT_WITH_NUMBER` | Unverified | Partial | PARTIAL | VM + host |
| [`0217`](src/game/scm_vm.cpp#L11401) | `PRINT_BIG_Q` | Unverified | Partial | PARTIAL | VM + host |
| [`02A7`](src/game/scm_vm.cpp#L12727) | `ADD_SPRITE_BLIP_FOR_CONTACT_POINT` | Unverified | Partial | PARTIAL | VM + host |
| [`02FD`](src/game/scm_vm.cpp#L11413) | `PRINT_WITH_2_NUMBERS_NOW` | Unverified | Partial | PARTIAL | VM + host |
| [`02FF`](src/game/scm_vm.cpp#L11402) | `PRINT_WITH_3_NUMBERS` | Unverified | Partial | PARTIAL | VM + host |
| [`0302`](src/game/scm_vm.cpp#L11403) | `PRINT_WITH_4_NUMBERS` | Unverified | Partial | PARTIAL | VM + host |
| [`0303`](src/game/scm_vm.cpp#L11404) | `PRINT_WITH_4_NUMBERS_NOW` | Unverified | Partial | PARTIAL | VM + host |
| [`0308`](src/game/scm_vm.cpp#L11405) | `PRINT_WITH_6_NUMBERS` | Unverified | Partial | PARTIAL | VM + host |
| [`0341`](src/game/scm_vm.cpp#L11236) | `SET_TEXT_JUSTIFY` | Unverified | Partial | PARTIAL | VM |
| [`0343`](src/game/scm_vm.cpp#L11236) | `SET_TEXT_WRAPX` | Unverified | Partial | PARTIAL | VM |
| [`0344`](src/game/scm_vm.cpp#L11237) | `SET_TEXT_CENTRE_SIZE` | Unverified | Partial | PARTIAL | VM |
| [`0345`](src/game/scm_vm.cpp#L11237) | `SET_TEXT_BACKGROUND` | Unverified | Partial | PARTIAL | VM |
| [`0348`](src/game/scm_vm.cpp#L11237) | `SET_TEXT_PROPORTIONAL` | Unverified | Partial | PARTIAL | VM |
| [`0349`](src/game/scm_vm.cpp#L11237) | `SET_TEXT_FONT` | Unverified | Partial | PARTIAL | VM |
| [`036D`](src/game/scm_vm.cpp#L11414) | `PRINT_WITH_2_NUMBERS_BIG` | Unverified | Partial | PARTIAL | VM + host |
| [`0384`](src/game/scm_vm.cpp#L11406) | `PRINT_STRING_IN_STRING_NOW` | Unverified | Partial | PARTIAL | VM + host |
| [`038E`](src/game/scm_vm.cpp#L9624) | `DRAW_RECT` | Unverified | Partial | PARTIAL | VM + host |
| [`03E0`](src/game/scm_vm.cpp#L11237) | `SET_TEXT_DRAW_BEFORE_FADE` | Unverified | Partial | PARTIAL | VM |
| [`03E3`](src/game/scm_vm.cpp#L9592) | `SET_SPRITES_DRAW_BEFORE_FADE` | Unverified | Partial | PARTIAL | VM + host |
| [`03E7`](src/game/scm_vm.cpp#L9596) | `FLASH_HUD_OBJECT` | Unverified | Partial | PARTIAL | VM |
| [`03F0`](src/game/scm_vm.cpp#L11226) | `USE_TEXT_COMMANDS` | Unverified | Partial | PARTIAL | VM |
| [`0434`](src/game/scm_vm.cpp#L7201) | `START_CREDITS` | Unverified | Partial | PARTIAL | VM |
| [`045A`](src/game/scm_vm.cpp#L11264) | `DISPLAY_TEXT_WITH_NUMBER` | Unverified | Partial | PARTIAL | VM |
| [`045B`](src/game/scm_vm.cpp#L11264) | `DISPLAY_TEXT_WITH_2_NUMBERS` | Unverified | Partial | PARTIAL | VM |
| [`0513`](src/game/scm_vm.cpp#L11386) | `PRINT_HELP_FOREVER_WITH_NUMBER` | Unverified | Partial | PARTIAL | VM |
| [`059C`](src/game/scm_vm.cpp#L11295) | `SET_ONSCREEN_COUNTER_FLASH_WHEN_FIRST_DISPLAYED` | Unverified | Partial | PARTIAL | VM |
| [`060D`](src/game/scm_vm.cpp#L11238) | `SET_TEXT_DROPSHADOW` | Unverified | Partial | PARTIAL | VM |
| [`06D5`](src/game/scm_vm.cpp#L11590) | `CREATE_CHECKPOINT` | Done | Partial | PARTIAL | VM + host |
| [`074B`](src/game/scm_vm.cpp#L9622) | `DRAW_SPRITE_WITH_ROTATION` | Unverified | Partial | PARTIAL | VM + host |
| [`075B`](src/game/scm_vm.cpp#L12682) | `SET_RADAR_ZOOM` | Unverified | Partial | PARTIAL | VM + host |
| [`076F`](src/game/scm_vm.cpp#L11381) | `IS_MESSAGE_BEING_DISPLAYED` | Unverified | Partial | PARTIAL | VM |
| [`07BF`](src/game/scm_vm.cpp#L12761) | `SET_BLIP_ALWAYS_DISPLAY_ON_ZOOMED_RADAR` | Unverified | Partial | PARTIAL | VM + host |
| [`07FC`](src/game/scm_vm.cpp#L11264) | `DISPLAY_TEXT_WITH_FLOAT` | Unverified | Partial | PARTIAL | VM |
| [`081C`](src/game/scm_vm.cpp#L11238) | `SET_TEXT_EDGE` | Unverified | Partial | PARTIAL | VM |
| [`0888`](src/game/scm_vm.cpp#L8105) | `ADD_BLIP_FOR_DEAD_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`0890`](src/game/scm_vm.cpp#L11296) | `SET_TIMER_BEEP_COUNTDOWN_TIME` | Unverified | Partial | PARTIAL | VM |
| [`08FB`](src/game/scm_vm.cpp#L12781) | `SET_COORD_BLIP_APPEARANCE` | Unverified | Partial | PARTIAL | VM + host |
| [`0904`](src/game/scm_vm.cpp#L12674) | `GET_HUD_COLOUR` | Unverified | Partial | PARTIAL | VM |
| [`0912`](src/game/scm_vm.cpp#L11185) | `SET_MESSAGE_FORMATTING` | Unverified | Partial | PARTIAL | VM |
| [`0937`](src/game/scm_vm.cpp#L11214) | `DRAW_WINDOW` | Unverified | Partial | PARTIAL | VM |
| [`0989`](src/game/scm_vm.cpp#L11186) | `SET_HELP_MESSAGE_BOX_SIZE` | Unverified | Partial | PARTIAL | VM |
| [`0996`](src/game/scm_vm.cpp#L11603) | `SET_CHECKPOINT_HEADING` | Done | Partial | PARTIAL | VM + host |
| [`09A3`](src/game/scm_vm.cpp#L9598) | `DRAW_CROSSHAIR` | Unverified | Partial | PARTIAL | VM |
| [`09C1`](src/game/scm_vm.cpp#L11396) | `ADD_NEXT_MESSAGE_TO_PREVIOUS_BRIEFS` | Unverified | Partial | PARTIAL | VM |
| [`09EE`](src/game/scm_vm.cpp#L11328) | `FORCE_BIG_MESSAGE_AND_COUNTER` | Unverified | Partial | PARTIAL | VM |
| [`09FD`](src/game/scm_vm.cpp#L11207) | `GET_STRING_WIDTH` | Unverified | Partial | PARTIAL | VM + host |
| [`0A08`](src/game/scm_vm.cpp#L11197) | `GET_STRING_WIDTH_WITH_NUMBER` | Unverified | Partial | PARTIAL | VM + host |
| [`0A2C`](src/game/scm_vm.cpp#L9599) | `DRAW_SUBTITLES_BEFORE_FADE` | Unverified | Partial | PARTIAL | VM |
| [`0A2D`](src/game/scm_vm.cpp#L11187) | `DRAW_ODDJOB_TITLE_BEFORE_FADE` | Unverified | Partial | PARTIAL | VM |
| [`0A40`](src/game/scm_vm.cpp#L9609) | `CREATE_USER_3D_MARKER` | Unverified | Partial | PARTIAL | VM + host |
| [`0A41`](src/game/scm_vm.cpp#L9617) | `REMOVE_USER_3D_MARKER` | Unverified | Partial | PARTIAL | VM |

<a id="bereich-11"></a>
### Audio and conversations (16)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`018C`](src/game/scm_vm.cpp#L11081) | `ADD_ONE_OFF_SOUND` | Done | Partial | PARTIAL | VM + host |
| [`041E`](src/game/scm_vm.cpp#L9931) | `SET_RADIO_CHANNEL` | Unverified | Partial | PARTIAL | VM + host |
| [`051E`](src/game/scm_vm.cpp#L9909) | `GET_RADIO_CHANNEL` | Unverified | Partial | PARTIAL | VM + host |
| [`07B1`](src/game/scm_vm.cpp#L12582) | `GET_BEAT_PROXIMITY` | Unverified | Partial | PARTIAL | VM + host |
| [`089B`](src/game/scm_vm.cpp#L11005) | `IS_PLAYER_IN_POSITION_FOR_CONVERSATION` | Unverified | Partial | PARTIAL | VM + host |
| [`0952`](src/game/scm_vm.cpp#L12599) | `PRELOAD_BEAT_TRACK` | Unverified | Partial | PARTIAL | VM + host |
| [`0953`](src/game/scm_vm.cpp#L12603) | `GET_BEAT_TRACK_STATUS` | Unverified | Partial | PARTIAL | VM + host |
| [`0954`](src/game/scm_vm.cpp#L12606) | `PLAY_BEAT_TRACK` | Unverified | Partial | PARTIAL | VM + host |
| [`097B`](src/game/scm_vm.cpp#L11083) | `REPORT_MISSION_AUDIO_EVENT_AT_OBJECT` | Unverified | Partial | PARTIAL | VM + host |
| [`09A4`](src/game/scm_vm.cpp#L10974) | `SET_UP_CONVERSATION_NODE_WITH_SPEECH` | Unverified | Partial | PARTIAL | VM |
| [`09AA`](src/game/scm_vm.cpp#L10975) | `SET_UP_CONVERSATION_END_NODE_WITH_SPEECH` | Unverified | Partial | PARTIAL | VM |
| [`09F1`](src/game/scm_vm.cpp#L11084) | `REPORT_MISSION_AUDIO_EVENT_AT_CHAR` | Unverified | Partial | PARTIAL | VM + host |
| [`09F7`](src/game/scm_vm.cpp#L11085) | `REPORT_MISSION_AUDIO_EVENT_AT_CAR` | Unverified | Partial | PARTIAL | VM + host |
| [`0A18`](src/game/scm_vm.cpp#L10976) | `SET_UP_CONVERSATION_NODE_WITH_SCRIPTED_SPEECH` | Unverified | Partial | PARTIAL | VM |
| [`0A26`](src/game/scm_vm.cpp#L9912) | `SET_RADIO_TO_PLAYERS_FAVOURITE_STATION` | Unverified | Partial | PARTIAL | VM + host |
| [`0A3C`](src/game/scm_vm.cpp#L10977) | `SET_UP_CONVERSATION_END_NODE_WITH_SCRIPTED_SPEECH` | Unverified | Partial | PARTIAL | VM |

<a id="bereich-12"></a>
### Streaming and scripts (10)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0390`](src/game/scm_vm.cpp#L9578) | `LOAD_TEXTURE_DICTIONARY` | Unverified | Partial | PARTIAL | VM + host |
| [`0776`](src/game/scm_vm.cpp#L6362) | `REQUEST_IPL` | Unverified | Partial | PARTIAL | VM + host |
| [`0777`](src/game/scm_vm.cpp#L6363) | `REMOVE_IPL` | Unverified | Partial | PARTIAL | VM + host |
| [`0778`](src/game/scm_vm.cpp#L6364) | `REMOVE_IPL_DISCREETLY` | Unverified | Partial | PARTIAL | VM + host |
| [`07D3`](src/game/scm_vm.cpp#L12069) | `REGISTER_SCRIPT_BRAIN_FOR_CODE_USE` | Unverified | Partial | PARTIAL | VM |
| [`07E4`](src/game/scm_vm.cpp#L6992) | `GET_MODEL_DIMENSIONS` | Unverified | Partial | PARTIAL | VM + host |
| [`0884`](src/game/scm_vm.cpp#L12070) | `REGISTER_ATTRACTOR_SCRIPT_BRAIN_FOR_CODE_USE` | Unverified | Partial | PARTIAL | VM |
| [`08E8`](src/game/scm_vm.cpp#L7911) | `ATTACH_ANIMS_TO_MODEL` | Unverified | Partial | PARTIAL | VM + host |
| [`0928`](src/game/scm_vm.cpp#L12077) | `ALLOCATE_STREAMED_SCRIPT_TO_RANDOM_PED` | Unverified | Partial | PARTIAL | VM |
| [`0929`](src/game/scm_vm.cpp#L12078) | `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT` | Unverified | Partial | PARTIAL | VM |

<a id="bereich-13"></a>
### Gameplay and statistics (60)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`015D`](src/game/scm_vm.cpp#L7224) | `SET_TIME_SCALE` | Unverified | Partial | PARTIAL | VM |
| [`01F9`](src/game/scm_vm.cpp#L8363) | `START_KILL_FRENZY` | Unverified | Partial | PARTIAL | VM + host |
| [`02ED`](src/game/scm_vm.cpp#L12204) | `SET_COLLECTABLE1_TOTAL` | Unverified | Partial | PARTIAL | VM |
| [`030C`](src/game/scm_vm.cpp#L12650) | `PLAYER_MADE_PROGRESS` | Done | Partial | PARTIAL | VM + host |
| [`030D`](src/game/scm_vm.cpp#L12651) | `SET_PROGRESS_TOTAL` | Done | Partial | PARTIAL | VM + host |
| [`0318`](src/game/scm_vm.cpp#L12665) | `REGISTER_MISSION_PASSED` | Done | Partial | PARTIAL | VM + host |
| [`03BF`](src/game/scm_vm.cpp#L7601) | `SET_EVERYONE_IGNORE_PLAYER` | Partial | Partial | PARTIAL | VM |
| [`03C7`](src/game/scm_vm.cpp#L7319) | `SET_WANTED_MULTIPLIER` | Done | Partial | PARTIAL | VM |
| [`0424`](src/game/scm_vm.cpp#L5783) | `ARE_MEASUREMENTS_IN_METRES` | Unverified | Partial | PARTIAL | VM + host |
| [`042C`](src/game/scm_vm.cpp#L12203) | `SET_TOTAL_NUMBER_OF_MISSIONS` | Unverified | Partial | PARTIAL | VM |
| [`0445`](src/game/scm_vm.cpp#L5276) | `ARE_ANY_CAR_CHEATS_ACTIVATED` | Unverified | Partial | PARTIAL | VM |
| [`045C`](src/game/scm_vm.cpp#L5340) | `FAIL_CURRENT_MISSION` | Unverified | Partial | PARTIAL | VM |
| [`0572`](src/game/scm_vm.cpp#L6823) | `SET_ALL_TAXIS_HAVE_NITRO` | Unverified | Partial | PARTIAL | VM |
| [`058C`](src/game/scm_vm.cpp#L12652) | `GET_PROGRESS_PERCENTAGE` | Partial | Partial | PARTIAL | VM + host |
| [`0595`](src/game/scm_vm.cpp#L11650) | `REGISTER_ODDJOB_MISSION_PASSED` | Unverified | Partial | PARTIAL | VM + host |
| [`06C8`](src/game/scm_vm.cpp#L7810) | `SET_LA_RIOTS` | Unverified | Partial | PARTIAL | VM |
| [`06D7`](src/game/scm_vm.cpp#L7313) | `SWITCH_RANDOM_TRAINS` | Unverified | Partial | PARTIAL | VM |
| [`06F1`](src/game/scm_vm.cpp#L5891) | `LIMIT_TWO_PLAYER_DISTANCE` | Unverified | Partial | PARTIAL | VM |
| [`06F2`](src/game/scm_vm.cpp#L5910) | `RELEASE_TWO_PLAYER_DISTANCE` | Unverified | Partial | PARTIAL | VM |
| [`06F3`](src/game/scm_vm.cpp#L5892) | `SET_PLAYER_PLAYER_TARGETTING` | Unverified | Partial | PARTIAL | VM |
| [`06FA`](src/game/scm_vm.cpp#L5893) | `SET_PLAYERS_CAN_BE_IN_SEPARATE_CARS` | Unverified | Partial | PARTIAL | VM |
| [`0746`](src/game/scm_vm.cpp#L9873) | `SET_RELATIONSHIP` | Partial | Partial | PARTIAL | VM |
| [`0747`](src/game/scm_vm.cpp#L9874) | `CLEAR_RELATIONSHIP` | Partial | Partial | PARTIAL | VM |
| [`07A8`](src/game/scm_vm.cpp#L6694) | `SET_AREA51_SAM_SITE` | Unverified | Partial | PARTIAL | VM |
| [`07E8`](src/game/scm_vm.cpp#L9875) | `IS_RELATIONSHIP_SET` | Done | Partial | PARTIAL | VM |
| [`0828`](src/game/scm_vm.cpp#L6276) | `SET_MAX_FIRE_GENERATIONS` | Done | Partial | PARTIAL | VM |
| [`084D`](src/game/scm_vm.cpp#L6705) | `ACTIVATE_INTERIOR_PEDS` | Unverified | Partial | PARTIAL | VM |
| [`0867`](src/game/scm_vm.cpp#L7719) | `IS_PROCEDURAL_INTERIOR_ACTIVE` | Unverified | Partial | PARTIAL | VM + host |
| [`08A8`](src/game/scm_vm.cpp#L9597) | `SET_ALWAYS_DRAW_3D_MARKERS` | Unverified | Partial | PARTIAL | VM |
| [`08AC`](src/game/scm_vm.cpp#L12183) | `SET_GANG_WARS_TRAINING_MISSION` | Done | Partial | PARTIAL | VM |
| [`08B1`](src/game/scm_vm.cpp#L7227) | `SET_NIGHT_VISION` | Unverified | Partial | PARTIAL | VM |
| [`08B2`](src/game/scm_vm.cpp#L7227) | `SET_INFRARED_VISION` | Unverified | Partial | PARTIAL | VM |
| [`08DD`](src/game/scm_vm.cpp#L5443) | `SWITCH_DEATH_PENALTIES` | Unverified | Partial | PARTIAL | VM |
| [`08DE`](src/game/scm_vm.cpp#L5444) | `SWITCH_ARREST_PENALTIES` | Unverified | Partial | PARTIAL | VM |
| [`08E1`](src/game/scm_vm.cpp#L6963) | `FIND_NUMBER_TAGS_TAGGED` | Done | Partial | PARTIAL | VM |
| [`08EA`](src/game/scm_vm.cpp#L12184) | `SET_CREATE_RANDOM_GANG_MEMBERS` | Partial | Partial | PARTIAL | VM |
| [`08F8`](src/game/scm_vm.cpp#L11327) | `SHOW_UPDATE_STATS` | Unverified | Partial | PARTIAL | VM |
| [`090D`](src/game/scm_vm.cpp#L12178) | `CLEAR_SPECIFIC_ZONES_TO_TRIGGER_GANG_WAR` | Done | Partial | PARTIAL | VM |
| [`0923`](src/game/scm_vm.cpp#L6789) | `SWITCH_AMBIENT_PLANES` | Unverified | Partial | PARTIAL | VM |
| [`0950`](src/game/scm_vm.cpp#L12323) | `SET_UP_SKIP` | Unverified | Partial | PARTIAL | VM + host |
| [`0970`](src/game/scm_vm.cpp#L5450) | `FORCE_DEATH_RESTART` | Unverified | Partial | PARTIAL | VM + host |
| [`0974`](src/game/scm_vm.cpp#L5453) | `RESET_STUFF_UPON_RESURRECTION` | Unverified | Partial | PARTIAL | VM + host |
| [`0983`](src/game/scm_vm.cpp#L12185) | `SET_ONLY_CREATE_GANG_MEMBERS` | Partial | Partial | PARTIAL | VM |
| [`098A`](src/game/scm_vm.cpp#L7797) | `SET_GUNSHOT_SENSE_RANGE_FOR_RIOT2` | Done | Partial | PARTIAL | VM |
| [`0997`](src/game/scm_vm.cpp#L12202) | `SET_MISSION_RESPECT_TOTAL` | Unverified | Partial | PARTIAL | VM |
| [`09A6`](src/game/scm_vm.cpp#L12684) | `SHOW_BLIPS_ON_ALL_LEVELS` | Unverified | Partial | PARTIAL | VM + host |
| [`09AF`](src/game/scm_vm.cpp#L12324) | `SET_UP_SKIP_AFTER_MISSION` | Unverified | Partial | PARTIAL | VM + host |
| [`09BF`](src/game/scm_vm.cpp#L6710) | `SET_FORCE_RANDOM_CAR_MODEL` | Unverified | Partial | PARTIAL | VM + host |
| [`09E0`](src/game/scm_vm.cpp#L12325) | `SET_UP_SKIP_FOR_SPECIFIC_VEHICLE` | Unverified | Partial | PARTIAL | VM + host |
| [`09E4`](src/game/scm_vm.cpp#L6695) | `SET_AIRCRAFT_CARRIER_SAM_SITE` | Unverified | Partial | PARTIAL | VM |
| [`09E6`](src/game/scm_vm.cpp#L12189) | `ENABLE_BURGLARY_HOUSES` | Unverified | Partial | PARTIAL | VM |
| [`09F5`](src/game/scm_vm.cpp#L11045) | `SHUT_ALL_CHARS_UP` | Unverified | Partial | PARTIAL | VM + host |
| [`09F8`](src/game/scm_vm.cpp#L5877) | `DO_WEAPON_STUFF_AT_START_OF_2P_GAME` | Unverified | Partial | PARTIAL | VM + host |
| [`0A13`](src/game/scm_vm.cpp#L7785) | `MANAGE_ALL_POPULATION` | Unverified | Partial | PARTIAL | VM + host |
| [`0A35`](src/game/scm_vm.cpp#L12326) | `SET_UP_SKIP_FOR_VEHICLE_FINISHED_BY_SCRIPT` | Unverified | Partial | PARTIAL | VM + host |
| [`0A3D`](src/game/scm_vm.cpp#L7802) | `ACTIVATE_PIMP_CHEAT` | Unverified | Partial | PARTIAL | VM |
| [`0A43`](src/game/scm_vm.cpp#L7807) | `GET_RID_OF_PLAYER_PROSTITUTE` | Unverified | Partial | PARTIAL | VM + host |
| [`0A46`](src/game/scm_vm.cpp#L11967) | `SWITCH_OBJECT_BRAINS` | Unverified | Partial | PARTIAL | VM |
| [`0A48`](src/game/scm_vm.cpp#L8979) | `ALLOW_PAUSE_IN_WIDESCREEN` | Unverified | Partial | PARTIAL | VM |
| [`0A4B`](src/game/scm_vm.cpp#L8976) | `IS_PC_USING_JOYPAD` | Unverified | Partial | PARTIAL | VM + host |

<a id="bereich-14"></a>
### Shops and menus (4)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`075D`](src/game/scm_vm.cpp#L11714) | `LOAD_PRICES` | Unverified | Partial | PARTIAL | VM |
| [`0790`](src/game/scm_vm.cpp#L11775) | `BUY_ITEM` | Unverified | Partial | PARTIAL | VM + host |
| [`08C8`](src/game/scm_vm.cpp#L11723) | `ADD_PRICE_MODIFIER` | Unverified | Partial | PARTIAL | VM |
| [`0942`](src/game/scm_vm.cpp#L11764) | `HAS_PLAYER_BOUGHT_ITEM` | Unverified | Partial | PARTIAL | VM |

<a id="bereich-15"></a>
### Math (1)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`05A5`](src/game/scm_vm.cpp#L5806) | `DO_2D_RECTANGLES_COLLIDE` | Unverified | Partial | PARTIAL | VM |

<a id="bereich-17"></a>
### Other commands (1)

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0707`](src/game/scm_vm.cpp#L6370) | `SKIP_CUTSCENE_START_INTERNAL` | Unverified | Partial | PARTIAL | VM |

## Additional dedicated handlers

| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |
|---|---|---|---|---|---|
| [`0000`](src/game/scm_vm.cpp#L5211) | `NOP` | Done | Unverified | PORTABLE | VM |
| [`0001`](src/game/scm_vm.cpp#L5216) | `WAIT` | Done | Unverified | PORTABLE | VM |
| [`0002`](src/game/scm_vm.cpp#L5220) | `GOTO` | Done | Unverified | PORTABLE | VM |
| [`0004`](src/game/scm_vm.cpp#L5523) | `SET_VAR_INT` | Done | Unverified | PORTABLE | VM |
| [`0005`](src/game/scm_vm.cpp#L5531) | `SET_VAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0006`](src/game/scm_vm.cpp#L5523) | `SET_LVAR_INT` | Done | Unverified | PORTABLE | VM |
| [`0007`](src/game/scm_vm.cpp#L5531) | `SET_LVAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0008`](src/game/scm_vm.cpp#L5552) | `ADD_VAL_TO_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0009`](src/game/scm_vm.cpp#L5587) | `ADD_VAL_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`000A`](src/game/scm_vm.cpp#L5552) | `ADD_VAL_TO_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`000B`](src/game/scm_vm.cpp#L5587) | `ADD_VAL_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`000C`](src/game/scm_vm.cpp#L5559) | `SUB_VAL_FROM_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`000D`](src/game/scm_vm.cpp#L5594) | `SUB_VAL_FROM_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`000E`](src/game/scm_vm.cpp#L5559) | `SUB_VAL_FROM_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`000F`](src/game/scm_vm.cpp#L5594) | `SUB_VAL_FROM_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0010`](src/game/scm_vm.cpp#L5566) | `MULT_INT_VAR_BY_VAL` | Done | Unverified | PORTABLE | VM |
| [`0011`](src/game/scm_vm.cpp#L5601) | `MULT_FLOAT_VAR_BY_VAL` | Done | Unverified | PORTABLE | VM |
| [`0012`](src/game/scm_vm.cpp#L5566) | `MULT_INT_LVAR_BY_VAL` | Done | Unverified | PORTABLE | VM |
| [`0013`](src/game/scm_vm.cpp#L5601) | `MULT_FLOAT_LVAR_BY_VAL` | Done | Unverified | PORTABLE | VM |
| [`0014`](src/game/scm_vm.cpp#L5573) | `DIV_INT_VAR_BY_VAL` | Done | Unverified | PORTABLE | VM |
| [`0015`](src/game/scm_vm.cpp#L5608) | `DIV_FLOAT_VAR_BY_VAL` | Done | Unverified | PORTABLE | VM |
| [`0016`](src/game/scm_vm.cpp#L5573) | `DIV_INT_LVAR_BY_VAL` | Done | Unverified | PORTABLE | VM |
| [`0017`](src/game/scm_vm.cpp#L5608) | `DIV_FLOAT_LVAR_BY_VAL` | Done | Unverified | PORTABLE | VM |
| [`0018`](src/game/scm_vm.cpp#L5635) | `IS_INT_VAR_GREATER_THAN_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`0019`](src/game/scm_vm.cpp#L5635) | `IS_INT_LVAR_GREATER_THAN_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`001A`](src/game/scm_vm.cpp#L5635) | `IS_NUMBER_GREATER_THAN_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`001B`](src/game/scm_vm.cpp#L5635) | `IS_NUMBER_GREATER_THAN_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`001C`](src/game/scm_vm.cpp#L5636) | `IS_INT_VAR_GREATER_THAN_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`001D`](src/game/scm_vm.cpp#L5636) | `IS_INT_LVAR_GREATER_THAN_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`001E`](src/game/scm_vm.cpp#L5636) | `IS_INT_VAR_GREATER_THAN_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`001F`](src/game/scm_vm.cpp#L5636) | `IS_INT_LVAR_GREATER_THAN_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0020`](src/game/scm_vm.cpp#L5640) | `IS_FLOAT_VAR_GREATER_THAN_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`0021`](src/game/scm_vm.cpp#L5640) | `IS_FLOAT_LVAR_GREATER_THAN_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`0022`](src/game/scm_vm.cpp#L5640) | `IS_NUMBER_GREATER_THAN_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0023`](src/game/scm_vm.cpp#L5640) | `IS_NUMBER_GREATER_THAN_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0024`](src/game/scm_vm.cpp#L5641) | `IS_FLOAT_VAR_GREATER_THAN_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0025`](src/game/scm_vm.cpp#L5641) | `IS_FLOAT_LVAR_GREATER_THAN_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0026`](src/game/scm_vm.cpp#L5641) | `IS_FLOAT_VAR_GREATER_THAN_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0027`](src/game/scm_vm.cpp#L5641) | `IS_FLOAT_LVAR_GREATER_THAN_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0028`](src/game/scm_vm.cpp#L5646) | `IS_INT_VAR_GREATER_OR_EQUAL_TO_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`0029`](src/game/scm_vm.cpp#L5646) | `IS_INT_LVAR_GREATER_OR_EQUAL_TO_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`002A`](src/game/scm_vm.cpp#L5646) | `IS_NUMBER_GREATER_OR_EQUAL_TO_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`002B`](src/game/scm_vm.cpp#L5646) | `IS_NUMBER_GREATER_OR_EQUAL_TO_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`002C`](src/game/scm_vm.cpp#L5647) | `IS_INT_VAR_GREATER_OR_EQUAL_TO_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`002D`](src/game/scm_vm.cpp#L5647) | `IS_INT_LVAR_GREATER_OR_EQUAL_TO_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`002E`](src/game/scm_vm.cpp#L5647) | `IS_INT_VAR_GREATER_OR_EQUAL_TO_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`002F`](src/game/scm_vm.cpp#L5647) | `IS_INT_LVAR_GREATER_OR_EQUAL_TO_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0030`](src/game/scm_vm.cpp#L5651) | `IS_FLOAT_VAR_GREATER_OR_EQUAL_TO_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`0031`](src/game/scm_vm.cpp#L5651) | `IS_FLOAT_LVAR_GREATER_OR_EQUAL_TO_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`0032`](src/game/scm_vm.cpp#L5651) | `IS_NUMBER_GREATER_OR_EQUAL_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0033`](src/game/scm_vm.cpp#L5651) | `IS_NUMBER_GREATER_OR_EQUAL_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0034`](src/game/scm_vm.cpp#L5652) | `IS_FLOAT_VAR_GREATER_OR_EQUAL_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0035`](src/game/scm_vm.cpp#L5652) | `IS_FLOAT_LVAR_GREATER_OR_EQUAL_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0036`](src/game/scm_vm.cpp#L5652) | `IS_FLOAT_VAR_GREATER_OR_EQUAL_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0037`](src/game/scm_vm.cpp#L5652) | `IS_FLOAT_LVAR_GREATER_OR_EQUAL_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0038`](src/game/scm_vm.cpp#L5657) | `IS_INT_VAR_EQUAL_TO_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`0039`](src/game/scm_vm.cpp#L5657) | `IS_INT_LVAR_EQUAL_TO_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`003A`](src/game/scm_vm.cpp#L5657) | `IS_INT_VAR_EQUAL_TO_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`003B`](src/game/scm_vm.cpp#L5657) | `IS_INT_LVAR_EQUAL_TO_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`003C`](src/game/scm_vm.cpp#L5657) | `IS_INT_VAR_EQUAL_TO_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0042`](src/game/scm_vm.cpp#L5663) | `IS_FLOAT_VAR_EQUAL_TO_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`0043`](src/game/scm_vm.cpp#L5663) | `IS_FLOAT_LVAR_EQUAL_TO_NUMBER` | Done | Unverified | PORTABLE | VM |
| [`0044`](src/game/scm_vm.cpp#L5663) | `IS_FLOAT_VAR_EQUAL_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0045`](src/game/scm_vm.cpp#L5663) | `IS_FLOAT_LVAR_EQUAL_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0046`](src/game/scm_vm.cpp#L5663) | `IS_FLOAT_VAR_EQUAL_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`004D`](src/game/scm_vm.cpp#L5227) | `GOTO_IF_FALSE` | Done | Unverified | PORTABLE | VM |
| [`004E`](src/game/scm_vm.cpp#L5231) | `TERMINATE_THIS_SCRIPT` | Done | Unverified | PORTABLE | VM |
| [`004F`](src/game/scm_vm.cpp#L5235) | `START_NEW_SCRIPT` | Done | Unverified | ADAPTER | VM + host |
| [`0050`](src/game/scm_vm.cpp#L5248) | `GOSUB` | Done | Unverified | PORTABLE | VM |
| [`0051`](src/game/scm_vm.cpp#L5262) | `RETURN` | Done | Unverified | PORTABLE | VM |
| [`0053`](src/game/scm_vm.cpp#L5956) | `CREATE_PLAYER` | Partial | Unverified | PARTIAL | VM + host |
| [`0058`](src/game/scm_vm.cpp#L5553) | `ADD_INT_VAR_TO_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0059`](src/game/scm_vm.cpp#L5588) | `ADD_FLOAT_VAR_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`005A`](src/game/scm_vm.cpp#L5553) | `ADD_INT_LVAR_TO_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`005B`](src/game/scm_vm.cpp#L5588) | `ADD_FLOAT_LVAR_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`005C`](src/game/scm_vm.cpp#L5553) | `ADD_INT_VAR_TO_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`005D`](src/game/scm_vm.cpp#L5588) | `ADD_FLOAT_VAR_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`005E`](src/game/scm_vm.cpp#L5553) | `ADD_INT_LVAR_TO_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`005F`](src/game/scm_vm.cpp#L5588) | `ADD_FLOAT_LVAR_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0060`](src/game/scm_vm.cpp#L5560) | `SUB_INT_VAR_FROM_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0061`](src/game/scm_vm.cpp#L5595) | `SUB_FLOAT_VAR_FROM_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0062`](src/game/scm_vm.cpp#L5560) | `SUB_INT_LVAR_FROM_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0063`](src/game/scm_vm.cpp#L5595) | `SUB_FLOAT_LVAR_FROM_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0064`](src/game/scm_vm.cpp#L5560) | `SUB_INT_VAR_FROM_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0065`](src/game/scm_vm.cpp#L5595) | `SUB_FLOAT_VAR_FROM_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0066`](src/game/scm_vm.cpp#L5560) | `SUB_INT_LVAR_FROM_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0067`](src/game/scm_vm.cpp#L5595) | `SUB_FLOAT_LVAR_FROM_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0068`](src/game/scm_vm.cpp#L5567) | `MULT_INT_VAR_BY_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0069`](src/game/scm_vm.cpp#L5602) | `MULT_FLOAT_VAR_BY_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`006A`](src/game/scm_vm.cpp#L5567) | `MULT_INT_LVAR_BY_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`006B`](src/game/scm_vm.cpp#L5602) | `MULT_FLOAT_LVAR_BY_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`006C`](src/game/scm_vm.cpp#L5567) | `MULT_INT_VAR_BY_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`006D`](src/game/scm_vm.cpp#L5602) | `MULT_FLOAT_VAR_BY_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`006E`](src/game/scm_vm.cpp#L5567) | `MULT_INT_LVAR_BY_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`006F`](src/game/scm_vm.cpp#L5602) | `MULT_FLOAT_LVAR_BY_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0070`](src/game/scm_vm.cpp#L5574) | `DIV_INT_VAR_BY_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0071`](src/game/scm_vm.cpp#L5609) | `DIV_FLOAT_VAR_BY_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0072`](src/game/scm_vm.cpp#L5574) | `DIV_INT_LVAR_BY_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0073`](src/game/scm_vm.cpp#L5609) | `DIV_FLOAT_LVAR_BY_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0074`](src/game/scm_vm.cpp#L5574) | `DIV_INT_VAR_BY_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0075`](src/game/scm_vm.cpp#L5609) | `DIV_FLOAT_VAR_BY_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0076`](src/game/scm_vm.cpp#L5574) | `DIV_INT_LVAR_BY_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0077`](src/game/scm_vm.cpp#L5609) | `DIV_FLOAT_LVAR_BY_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0078`](src/game/scm_vm.cpp#L5615) | `ADD_TIMED_VAL_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0079`](src/game/scm_vm.cpp#L5615) | `ADD_TIMED_VAL_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`007A`](src/game/scm_vm.cpp#L5615) | `ADD_TIMED_FLOAT_VAR_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`007B`](src/game/scm_vm.cpp#L5615) | `ADD_TIMED_FLOAT_LVAR_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`007C`](src/game/scm_vm.cpp#L5615) | `ADD_TIMED_FLOAT_VAR_TO_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`007D`](src/game/scm_vm.cpp#L5615) | `ADD_TIMED_FLOAT_LVAR_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`007E`](src/game/scm_vm.cpp#L5621) | `SUB_TIMED_VAL_FROM_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`007F`](src/game/scm_vm.cpp#L5621) | `SUB_TIMED_VAL_FROM_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0080`](src/game/scm_vm.cpp#L5621) | `SUB_TIMED_FLOAT_VAR_FROM_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0081`](src/game/scm_vm.cpp#L5621) | `SUB_TIMED_FLOAT_LVAR_FROM_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0082`](src/game/scm_vm.cpp#L5621) | `SUB_TIMED_FLOAT_VAR_FROM_FLOAT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`0083`](src/game/scm_vm.cpp#L5621) | `SUB_TIMED_FLOAT_LVAR_FROM_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`0084`](src/game/scm_vm.cpp#L5525) | `SET_VAR_INT_TO_VAR_INT` | Done | Unverified | PORTABLE | VM |
| [`0085`](src/game/scm_vm.cpp#L5525) | `SET_LVAR_INT_TO_LVAR_INT` | Done | Unverified | PORTABLE | VM |
| [`0086`](src/game/scm_vm.cpp#L5532) | `SET_VAR_FLOAT_TO_VAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0087`](src/game/scm_vm.cpp#L5532) | `SET_LVAR_FLOAT_TO_LVAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0088`](src/game/scm_vm.cpp#L5532) | `SET_VAR_FLOAT_TO_LVAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0089`](src/game/scm_vm.cpp#L5532) | `SET_LVAR_FLOAT_TO_VAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`008A`](src/game/scm_vm.cpp#L5525) | `SET_VAR_INT_TO_LVAR_INT` | Done | Unverified | PORTABLE | VM |
| [`008B`](src/game/scm_vm.cpp#L5525) | `SET_LVAR_INT_TO_VAR_INT` | Done | Unverified | PORTABLE | VM |
| [`008C`](src/game/scm_vm.cpp#L5538) | `CSET_VAR_INT_TO_VAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`008D`](src/game/scm_vm.cpp#L5544) | `CSET_VAR_FLOAT_TO_VAR_INT` | Done | Unverified | PORTABLE | VM |
| [`008E`](src/game/scm_vm.cpp#L5538) | `CSET_LVAR_INT_TO_VAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`008F`](src/game/scm_vm.cpp#L5544) | `CSET_LVAR_FLOAT_TO_VAR_INT` | Done | Unverified | PORTABLE | VM |
| [`0090`](src/game/scm_vm.cpp#L5538) | `CSET_VAR_INT_TO_LVAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0091`](src/game/scm_vm.cpp#L5544) | `CSET_VAR_FLOAT_TO_LVAR_INT` | Done | Unverified | PORTABLE | VM |
| [`0092`](src/game/scm_vm.cpp#L5538) | `CSET_LVAR_INT_TO_LVAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0093`](src/game/scm_vm.cpp#L5544) | `CSET_LVAR_FLOAT_TO_LVAR_INT` | Done | Unverified | PORTABLE | VM |
| [`0094`](src/game/scm_vm.cpp#L5580) | `ABS_VAR_INT` | Done | Unverified | PORTABLE | VM |
| [`0095`](src/game/scm_vm.cpp#L5580) | `ABS_LVAR_INT` | Done | Unverified | PORTABLE | VM |
| [`0096`](src/game/scm_vm.cpp#L5627) | `ABS_VAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0097`](src/game/scm_vm.cpp#L5627) | `ABS_LVAR_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0098`](src/game/scm_vm.cpp#L5757) | `GENERATE_RANDOM_FLOAT` | Done | Unverified | PORTABLE | VM |
| [`0099`](src/game/scm_vm.cpp#L5760) | `GENERATE_RANDOM_INT` | Done | Unverified | PORTABLE | VM |
| [`009A`](src/game/scm_vm.cpp#L9984) | `CREATE_CHAR` | Done | Unverified | ADAPTER | VM + host |
| [`009B`](src/game/scm_vm.cpp#L9994) | `DELETE_CHAR` | Done | Unverified | ADAPTER | VM + host |
| [`00A0`](src/game/scm_vm.cpp#L6527) | `GET_CHAR_COORDINATES` | Done | Unverified | PORTABLE | VM + host |
| [`00A1`](src/game/scm_vm.cpp#L6556) | `SET_CHAR_COORDINATES` | Done | Unverified | ADAPTER | VM + host |
| [`00A3`](src/game/scm_vm.cpp#L9063) | `IS_CHAR_IN_AREA_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00A4`](src/game/scm_vm.cpp#L9063) | `IS_CHAR_IN_AREA_3D` | Done | Unverified | ADAPTER | VM + host |
| [`00A5`](src/game/scm_vm.cpp#L9120) | `CREATE_CAR` | Partial | Unverified | PARTIAL | VM + host |
| [`00A6`](src/game/scm_vm.cpp#L9126) | `DELETE_CAR` | Done | Unverified | PORTABLE | VM + host |
| [`00A9`](src/game/scm_vm.cpp#L8219) | `CAR_SET_IDLE` | Done | Unverified | PORTABLE | VM + host |
| [`00AA`](src/game/scm_vm.cpp#L9231) | `GET_CAR_COORDINATES` | Done | Unverified | PORTABLE | VM + host |
| [`00AB`](src/game/scm_vm.cpp#L9239) | `SET_CAR_COORDINATES` | Done | Unverified | ADAPTER | VM + host |
| [`00B0`](src/game/scm_vm.cpp#L9071) | `IS_CAR_IN_AREA_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00B1`](src/game/scm_vm.cpp#L9071) | `IS_CAR_IN_AREA_3D` | Done | Unverified | ADAPTER | VM + host |
| [`00BA`](src/game/scm_vm.cpp#L11407) | `PRINT_BIG` | Partial | Unverified | PARTIAL | VM + host |
| [`00BB`](src/game/scm_vm.cpp#L11408) | `PRINT` | Done | Unverified | ADAPTER | VM + host |
| [`00BC`](src/game/scm_vm.cpp#L11409) | `PRINT_NOW` | Done | Unverified | ADAPTER | VM + host |
| [`00BE`](src/game/scm_vm.cpp#L11358) | `CLEAR_PRINTS` | Done | Unverified | ADAPTER | VM + host |
| [`00BF`](src/game/scm_vm.cpp#L9435) | `GET_TIME_OF_DAY` | Done | Done | SHARED | VM + host |
| [`00C1`](src/game/scm_vm.cpp#L9449) | `GET_MINUTES_TO_TIME_OF_DAY` | Done | Done | SHARED | VM + host |
| [`00D6`](src/game/scm_vm.cpp#L5316) | `IF` | Done | Unverified | PORTABLE | VM |
| [`00D7`](src/game/scm_vm.cpp#L5334) | `LAUNCH_MISSION` | Done | Unverified | ADAPTER | VM + host |
| [`00D8`](src/game/scm_vm.cpp#L5364) | `MISSION_HAS_FINISHED` | Partial | Unverified | PARTIAL | VM + host |
| [`00D9`](src/game/scm_vm.cpp#L8173) | `STORE_CAR_CHAR_IS_IN` | Done | Unverified | PORTABLE | VM + host |
| [`00DB`](src/game/scm_vm.cpp#L8791) | `IS_CHAR_IN_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`00DD`](src/game/scm_vm.cpp#L8795) | `IS_CHAR_IN_MODEL` | Done | Unverified | ADAPTER | VM + host |
| [`00DF`](src/game/scm_vm.cpp#L8787) | `IS_CHAR_IN_ANY_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`00E1`](src/game/scm_vm.cpp#L8984) | `IS_BUTTON_PRESSED` | Done | Unverified | PORTABLE | VM + host |
| [`00EC`](src/game/scm_vm.cpp#L9004) | `LOCATE_CHAR_ANY_MEANS_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00ED`](src/game/scm_vm.cpp#L9004) | `LOCATE_CHAR_ON_FOOT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00EE`](src/game/scm_vm.cpp#L9004) | `LOCATE_CHAR_IN_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00EF`](src/game/scm_vm.cpp#L9005) | `LOCATE_STOPPED_CHAR_ANY_MEANS_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00F0`](src/game/scm_vm.cpp#L9005) | `LOCATE_STOPPED_CHAR_ON_FOOT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00F1`](src/game/scm_vm.cpp#L9005) | `LOCATE_STOPPED_CHAR_IN_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00F2`](src/game/scm_vm.cpp#L8992) | `LOCATE_CHAR_ANY_MEANS_CHAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00F3`](src/game/scm_vm.cpp#L8992) | `LOCATE_CHAR_ON_FOOT_CHAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00F4`](src/game/scm_vm.cpp#L8992) | `LOCATE_CHAR_IN_CAR_CHAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`00FE`](src/game/scm_vm.cpp#L9006) | `LOCATE_CHAR_ANY_MEANS_3D` | Done | Unverified | ADAPTER | VM + host |
| [`00FF`](src/game/scm_vm.cpp#L9006) | `LOCATE_CHAR_ON_FOOT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0100`](src/game/scm_vm.cpp#L9006) | `LOCATE_CHAR_IN_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0101`](src/game/scm_vm.cpp#L9007) | `LOCATE_STOPPED_CHAR_ANY_MEANS_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0102`](src/game/scm_vm.cpp#L9007) | `LOCATE_STOPPED_CHAR_ON_FOOT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0103`](src/game/scm_vm.cpp#L9007) | `LOCATE_STOPPED_CHAR_IN_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0104`](src/game/scm_vm.cpp#L8993) | `LOCATE_CHAR_ANY_MEANS_CHAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0105`](src/game/scm_vm.cpp#L8993) | `LOCATE_CHAR_ON_FOOT_CHAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0106`](src/game/scm_vm.cpp#L8993) | `LOCATE_CHAR_IN_CAR_CHAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0107`](src/game/scm_vm.cpp#L10218) | `CREATE_OBJECT` | Partial | Unverified | PARTIAL | VM + host |
| [`0108`](src/game/scm_vm.cpp#L11439) | `DELETE_OBJECT` | Done | Unverified | PORTABLE | VM + host |
| [`0109`](src/game/scm_vm.cpp#L7525) | `ADD_SCORE` | Done | Unverified | PORTABLE | VM + host |
| [`010A`](src/game/scm_vm.cpp#L7530) | `IS_SCORE_GREATER` | Done | Unverified | PORTABLE | VM + host |
| [`010B`](src/game/scm_vm.cpp#L7550) | `STORE_SCORE` | Done | Unverified | PORTABLE | VM + host |
| [`010D`](src/game/scm_vm.cpp#L7555) | `ALTER_WANTED_LEVEL` | Done | Unverified | PORTABLE | VM + host |
| [`010E`](src/game/scm_vm.cpp#L7560) | `ALTER_WANTED_LEVEL_NO_DROP` | Done | Unverified | PORTABLE | VM + host |
| [`010F`](src/game/scm_vm.cpp#L7590) | `IS_WANTED_LEVEL_GREATER` | Done | Unverified | PORTABLE | VM + host |
| [`0110`](src/game/scm_vm.cpp#L7568) | `CLEAR_WANTED_LEVEL` | Done | Unverified | PORTABLE | VM + host |
| [`0111`](src/game/scm_vm.cpp#L5456) | `SET_DEATHARREST_STATE` | Done | Unverified | PORTABLE | VM |
| [`0112`](src/game/scm_vm.cpp#L5460) | `HAS_DEATHARREST_BEEN_EXECUTED` | Done | Unverified | PORTABLE | VM |
| [`0117`](src/game/scm_vm.cpp#L7394) | `IS_PLAYER_DEAD` | Done | Unverified | PORTABLE | VM + host |
| [`0118`](src/game/scm_vm.cpp#L7406) | `IS_CHAR_DEAD` | Done | Unverified | PORTABLE | VM + host |
| [`0119`](src/game/scm_vm.cpp#L9142) | `IS_CAR_DEAD` | Done | Unverified | PORTABLE | VM + host |
| [`0122`](src/game/scm_vm.cpp#L6385) | `IS_PLAYER_PRESSING_HORN` | Done | Unverified | ADAPTER | VM + host |
| [`0137`](src/game/scm_vm.cpp#L8796) | `IS_CAR_MODEL` | Done | Unverified | ADAPTER | VM + host |
| [`014B`](src/game/scm_vm.cpp#L10767) | `CREATE_CAR_GENERATOR` | Partial | Unverified | PARTIAL | VM + host |
| [`014C`](src/game/scm_vm.cpp#L10795) | `SWITCH_CAR_GENERATOR` | Partial | Unverified | PARTIAL | VM + host |
| [`014E`](src/game/scm_vm.cpp#L11289) | `DISPLAY_ONSCREEN_TIMER` | Done | Unverified | PORTABLE | VM |
| [`014F`](src/game/scm_vm.cpp#L11290) | `CLEAR_ONSCREEN_TIMER` | Done | Unverified | PORTABLE | VM |
| [`0151`](src/game/scm_vm.cpp#L11291) | `CLEAR_ONSCREEN_COUNTER` | Done | Unverified | PORTABLE | VM |
| [`0164`](src/game/scm_vm.cpp#L12753) | `REMOVE_BLIP` | Done | Done | SHARED | VM + host |
| [`0165`](src/game/scm_vm.cpp#L12757) | `CHANGE_BLIP_COLOUR` | Done | Done | SHARED | VM + host |
| [`0169`](src/game/scm_vm.cpp#L12348) | `SET_FADING_COLOUR` | Done | Unverified | PORTABLE | VM |
| [`016A`](src/game/scm_vm.cpp#L12356) | `DO_FADE` | Done | Unverified | PORTABLE | VM |
| [`016B`](src/game/scm_vm.cpp#L12363) | `GET_FADING_STATUS` | Done | Unverified | PORTABLE | VM |
| [`016C`](src/game/scm_vm.cpp#L5407) | `ADD_HOSPITAL_RESTART` | Done | Unverified | PORTABLE | VM |
| [`016D`](src/game/scm_vm.cpp#L5408) | `ADD_POLICE_RESTART` | Done | Unverified | PORTABLE | VM |
| [`016E`](src/game/scm_vm.cpp#L5409) | `OVERRIDE_NEXT_RESTART` | Done | Unverified | PORTABLE | VM |
| [`0172`](src/game/scm_vm.cpp#L6587) | `GET_CHAR_HEADING` | Done | Unverified | PORTABLE | VM + host |
| [`0173`](src/game/scm_vm.cpp#L6591) | `SET_CHAR_HEADING` | Done | Unverified | ADAPTER | VM + host |
| [`0174`](src/game/scm_vm.cpp#L9244) | `GET_CAR_HEADING` | Done | Unverified | PORTABLE | VM + host |
| [`0175`](src/game/scm_vm.cpp#L9248) | `SET_CAR_HEADING` | Done | Unverified | ADAPTER | VM + host |
| [`0176`](src/game/scm_vm.cpp#L10757) | `GET_OBJECT_HEADING` | Done | Unverified | ADAPTER | VM + host |
| [`0177`](src/game/scm_vm.cpp#L10763) | `SET_OBJECT_HEADING` | Done | Unverified | ADAPTER | VM + host |
| [`0180`](src/game/scm_vm.cpp#L5463) | `DECLARE_MISSION_FLAG` | Done | Unverified | PORTABLE | VM |
| [`0184`](src/game/scm_vm.cpp#L7398) | `IS_CHAR_HEALTH_GREATER` | Done | Unverified | PORTABLE | VM + host |
| [`0185`](src/game/scm_vm.cpp#L7398) | `IS_CAR_HEALTH_GREATER` | Done | Unverified | PORTABLE | VM + host |
| [`0186`](src/game/scm_vm.cpp#L12747) | `ADD_BLIP_FOR_CAR` | Done | Done | SHARED | VM + host |
| [`0187`](src/game/scm_vm.cpp#L8106) | `ADD_BLIP_FOR_CHAR` | Done | Done | SHARED | VM + host |
| [`0188`](src/game/scm_vm.cpp#L8116) | `ADD_BLIP_FOR_OBJECT` | Done | Unverified | PORTABLE | VM + host |
| [`018A`](src/game/scm_vm.cpp#L12720) | `ADD_BLIP_FOR_COORD` | Done | Done | SHARED | VM + host |
| [`018F`](src/game/scm_vm.cpp#L10077) | `IS_CAR_STUCK_ON_ROOF` | Done | Unverified | PORTABLE | VM + host |
| [`0190`](src/game/scm_vm.cpp#L10078) | `ADD_UPSIDEDOWN_CAR_CHECK` | Done | Unverified | PORTABLE | VM + host |
| [`0191`](src/game/scm_vm.cpp#L10079) | `REMOVE_UPSIDEDOWN_CAR_CHECK` | Done | Unverified | PORTABLE | VM + host |
| [`01A1`](src/game/scm_vm.cpp#L9065) | `IS_CHAR_IN_AREA_ON_FOOT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`01A2`](src/game/scm_vm.cpp#L9065) | `IS_CHAR_IN_AREA_IN_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`01A3`](src/game/scm_vm.cpp#L9065) | `IS_CHAR_STOPPED_IN_AREA_2D` | Done | Unverified | ADAPTER | VM + host |
| [`01A4`](src/game/scm_vm.cpp#L9065) | `IS_CHAR_STOPPED_IN_AREA_ON_FOOT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`01A5`](src/game/scm_vm.cpp#L9065) | `IS_CHAR_STOPPED_IN_AREA_IN_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`01A6`](src/game/scm_vm.cpp#L9066) | `IS_CHAR_IN_AREA_ON_FOOT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`01A7`](src/game/scm_vm.cpp#L9066) | `IS_CHAR_IN_AREA_IN_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`01A8`](src/game/scm_vm.cpp#L9066) | `IS_CHAR_STOPPED_IN_AREA_3D` | Done | Unverified | ADAPTER | VM + host |
| [`01A9`](src/game/scm_vm.cpp#L9066) | `IS_CHAR_STOPPED_IN_AREA_ON_FOOT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`01AA`](src/game/scm_vm.cpp#L9066) | `IS_CHAR_STOPPED_IN_AREA_IN_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`01AB`](src/game/scm_vm.cpp#L9072) | `IS_CAR_STOPPED_IN_AREA_2D` | Done | Unverified | ADAPTER | VM + host |
| [`01AC`](src/game/scm_vm.cpp#L9072) | `IS_CAR_STOPPED_IN_AREA_3D` | Done | Unverified | ADAPTER | VM + host |
| [`01AD`](src/game/scm_vm.cpp#L9074) | `LOCATE_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`01AE`](src/game/scm_vm.cpp#L9074) | `LOCATE_STOPPED_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`01AF`](src/game/scm_vm.cpp#L9075) | `LOCATE_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`01B0`](src/game/scm_vm.cpp#L9075) | `LOCATE_STOPPED_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`01B2`](src/game/scm_vm.cpp#L7675) | `GIVE_WEAPON_TO_CHAR` | Partial | Unverified | PARTIAL | VM + host |
| [`01B4`](src/game/scm_vm.cpp#L6415) | `SET_PLAYER_CONTROL` | Done | Unverified | ADAPTER | VM + host |
| [`01B5`](src/game/scm_vm.cpp#L9462) | `FORCE_WEATHER` | Done | Done | SHARED | VM + host |
| [`01B6`](src/game/scm_vm.cpp#L9466) | `FORCE_WEATHER_NOW` | Done | Done | SHARED | VM + host |
| [`01B7`](src/game/scm_vm.cpp#L9470) | `RELEASE_WEATHER` | Done | Done | SHARED | VM + host |
| [`01B9`](src/game/scm_vm.cpp#L7680) | `SET_CURRENT_CHAR_WEAPON` | Partial | Unverified | PARTIAL | VM + host |
| [`01BB`](src/game/scm_vm.cpp#L11477) | `GET_OBJECT_COORDINATES` | Done | Unverified | ADAPTER | VM + host |
| [`01BC`](src/game/scm_vm.cpp#L11500) | `SET_OBJECT_COORDINATES` | Done | Unverified | ADAPTER | VM + host |
| [`01BD`](src/game/scm_vm.cpp#L5213) | `GET_GAME_TIMER` | Done | Unverified | PORTABLE | VM |
| [`01C0`](src/game/scm_vm.cpp#L7585) | `STORE_WANTED_LEVEL` | Done | Unverified | PORTABLE | VM + host |
| [`01C1`](src/game/scm_vm.cpp#L10018) | `IS_CAR_STOPPED` | Done | Unverified | PORTABLE | VM + host |
| [`01C2`](src/game/scm_vm.cpp#L10000) | `MARK_CHAR_AS_NO_LONGER_NEEDED` | Partial | Unverified | PARTIAL | VM + host |
| [`01C3`](src/game/scm_vm.cpp#L9130) | `MARK_CAR_AS_NO_LONGER_NEEDED` | Partial | Unverified | PARTIAL | VM + host |
| [`01C7`](src/game/scm_vm.cpp#L10636) | `DONT_REMOVE_OBJECT` | Done | Unverified | ADAPTER | VM + host |
| [`01C8`](src/game/scm_vm.cpp#L8094) | `CREATE_CHAR_AS_PASSENGER` | Partial | Unverified | PARTIAL | VM + host |
| [`01E3`](src/game/scm_vm.cpp#L11410) | `PRINT_WITH_NUMBER_BIG` | Partial | Unverified | PARTIAL | VM + host |
| [`01E5`](src/game/scm_vm.cpp#L11412) | `PRINT_WITH_NUMBER_NOW` | Done | Unverified | ADAPTER | VM + host |
| [`01E9`](src/game/scm_vm.cpp#L8049) | `GET_NUMBER_OF_PASSENGERS` | Done | Unverified | ADAPTER | VM + host |
| [`01F0`](src/game/scm_vm.cpp#L7573) | `SET_MAX_WANTED_LEVEL` | Done | Unverified | PORTABLE | VM + host |
| [`01F4`](src/game/scm_vm.cpp#L10100) | `IS_CAR_UPSIDEDOWN` | Done | Unverified | PORTABLE | VM + host |
| [`01F5`](src/game/scm_vm.cpp#L5967) | `GET_PLAYER_CHAR` | Done | Unverified | PORTABLE | VM |
| [`01F6`](src/game/scm_vm.cpp#L5435) | `CANCEL_OVERRIDE_RESTART` | Done | Unverified | PORTABLE | VM |
| [`01FA`](src/game/scm_vm.cpp#L8386) | `READ_KILL_FRENZY_STATUS` | Done | Unverified | PORTABLE | VM |
| [`01FB`](src/game/scm_vm.cpp#L5764) | `SQRT` | Done | Unverified | PORTABLE | VM |
| [`0202`](src/game/scm_vm.cpp#L8994) | `LOCATE_CHAR_ANY_MEANS_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`0203`](src/game/scm_vm.cpp#L8994) | `LOCATE_CHAR_ON_FOOT_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`0204`](src/game/scm_vm.cpp#L8994) | `LOCATE_CHAR_IN_CAR_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`0205`](src/game/scm_vm.cpp#L8995) | `LOCATE_CHAR_ANY_MEANS_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0206`](src/game/scm_vm.cpp#L8995) | `LOCATE_CHAR_ON_FOOT_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0207`](src/game/scm_vm.cpp#L8995) | `LOCATE_CHAR_IN_CAR_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0208`](src/game/scm_vm.cpp#L5769) | `GENERATE_RANDOM_FLOAT_IN_RANGE` | Done | Unverified | PORTABLE | VM |
| [`0209`](src/game/scm_vm.cpp#L5775) | `GENERATE_RANDOM_INT_IN_RANGE` | Done | Unverified | PORTABLE | VM |
| [`020B`](src/game/scm_vm.cpp#L9421) | `EXPLODE_CAR` | Done | Unverified | PORTABLE | VM + host |
| [`0213`](src/game/scm_vm.cpp#L11570) | `CREATE_PICKUP` | Partial | Unverified | PARTIAL | VM + host |
| [`0214`](src/game/scm_vm.cpp#L11582) | `HAS_PICKUP_BEEN_COLLECTED` | Done | Unverified | ADAPTER | VM + host |
| [`0215`](src/game/scm_vm.cpp#L11586) | `REMOVE_PICKUP` | Done | Unverified | PORTABLE | VM + host |
| [`0221`](src/game/scm_vm.cpp#L5978) | `APPLY_BRAKES_TO_PLAYERS_CAR` | Done | Unverified | PORTABLE | VM |
| [`0223`](src/game/scm_vm.cpp#L7386) | `SET_CHAR_HEALTH` | Done | Unverified | PORTABLE | VM + host |
| [`0226`](src/game/scm_vm.cpp#L7390) | `GET_CHAR_HEALTH` | Done | Unverified | PORTABLE | VM + host |
| [`0227`](src/game/scm_vm.cpp#L9257) | `GET_CAR_HEALTH` | Done | Unverified | PORTABLE | VM + host |
| [`0229`](src/game/scm_vm.cpp#L9334) | `CHANGE_CAR_COLOUR` | Done | Unverified | PORTABLE | VM + host |
| [`023C`](src/game/scm_vm.cpp#L9958) | `LOAD_SPECIAL_CHARACTER` | Done | Unverified | PORTABLE | VM + host |
| [`023D`](src/game/scm_vm.cpp#L9894) | `HAS_SPECIAL_CHARACTER_LOADED` | Done | Unverified | PORTABLE | VM + host |
| [`0241`](src/game/scm_vm.cpp#L6386) | `IS_PLAYER_IN_REMOTE_MODE` | Done | Unverified | ADAPTER | VM + host |
| [`0253`](src/game/scm_vm.cpp#L9426) | `STORE_CLOCK` | Done | Done | SHARED | VM + host |
| [`0254`](src/game/scm_vm.cpp#L9432) | `RESTORE_CLOCK` | Done | Done | SHARED | VM + host |
| [`0256`](src/game/scm_vm.cpp#L5972) | `IS_PLAYER_PLAYING` | Done | Unverified | PORTABLE | VM + host |
| [`0294`](src/game/scm_vm.cpp#L9315) | `SET_CAN_RESPRAY_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`0296`](src/game/scm_vm.cpp#L9898) | `UNLOAD_SPECIAL_CHARACTER` | Done | Unverified | PORTABLE | VM + host |
| [`029B`](src/game/scm_vm.cpp#L10219) | `CREATE_OBJECT_NO_OFFSET` | Partial | Unverified | PARTIAL | VM + host |
| [`02A0`](src/game/scm_vm.cpp#L10017) | `IS_CHAR_STOPPED` | Done | Unverified | PORTABLE | VM + host |
| [`02A3`](src/game/scm_vm.cpp#L12550) | `SWITCH_WIDESCREEN` | Done | Unverified | ADAPTER | VM + host |
| [`02A8`](src/game/scm_vm.cpp#L12738) | `ADD_SPRITE_BLIP_FOR_COORD` | Done | Unverified | PORTABLE | VM + host |
| [`02CE`](src/game/scm_vm.cpp#L11622) | `GET_GROUND_Z_FOR_3D_COORD` | Done | Unverified | PORTABLE | VM + host |
| [`02D0`](src/game/scm_vm.cpp#L6255) | `IS_SCRIPT_FIRE_EXTINGUISHED` | Done | Unverified | PORTABLE | VM |
| [`02D1`](src/game/scm_vm.cpp#L6256) | `REMOVE_SCRIPT_FIRE` | Done | Unverified | PORTABLE | VM |
| [`02D4`](src/game/scm_vm.cpp#L7123) | `BOAT_STOP` | Done | Unverified | ADAPTER | VM + host |
| [`02D8`](src/game/scm_vm.cpp#L7686) | `IS_CURRENT_CHAR_WEAPON` | Done | Unverified | PORTABLE | VM + host |
| [`02E0`](src/game/scm_vm.cpp#L8358) | `IS_CHAR_SHOOTING` | Done | Unverified | PORTABLE | VM + host |
| [`02E3`](src/game/scm_vm.cpp#L10013) | `GET_CAR_SPEED` | Done | Unverified | PORTABLE | VM + host |
| [`02E4`](src/game/scm_vm.cpp#L12616) | `LOAD_CUTSCENE` | Partial | Unverified | PARTIAL | VM + host |
| [`02E7`](src/game/scm_vm.cpp#L12625) | `START_CUTSCENE` | Partial | Unverified | PARTIAL | VM + host |
| [`02E8`](src/game/scm_vm.cpp#L12628) | `GET_CUTSCENE_TIME` | Done | Unverified | ADAPTER | VM + host |
| [`02E9`](src/game/scm_vm.cpp#L12631) | `HAS_CUTSCENE_FINISHED` | Done | Unverified | PORTABLE | VM + host |
| [`02EA`](src/game/scm_vm.cpp#L12634) | `CLEAR_CUTSCENE` | Done | Unverified | PORTABLE | VM + host |
| [`02EB`](src/game/scm_vm.cpp#L12542) | `RESTORE_CAMERA_JUMPCUT` | Done | Unverified | PORTABLE | VM |
| [`02EE`](src/game/scm_vm.cpp#L8350) | `IS_PROJECTILE_IN_AREA` | Partial | Unverified | PARTIAL | VM + host |
| [`02F2`](src/game/scm_vm.cpp#L8797) | `IS_CHAR_MODEL` | Done | Unverified | ADAPTER | VM + host |
| [`02F6`](src/game/scm_vm.cpp#L5850) | `SIN` | Done | Unverified | PORTABLE | VM |
| [`02F7`](src/game/scm_vm.cpp#L5855) | `COS` | Done | Unverified | PORTABLE | VM |
| [`02F8`](src/game/scm_vm.cpp#L8909) | `GET_CAR_FORWARD_X` | Done | Unverified | PORTABLE | VM + host |
| [`02F9`](src/game/scm_vm.cpp#L8910) | `GET_CAR_FORWARD_Y` | Done | Unverified | PORTABLE | VM + host |
| [`0317`](src/game/scm_vm.cpp#L11668) | `REGISTER_MISSION_GIVEN` | Done | Unverified | PORTABLE | VM + host |
| [`031A`](src/game/scm_vm.cpp#L6272) | `REMOVE_ALL_SCRIPT_FIRES` | Done | Unverified | PORTABLE | VM |
| [`032B`](src/game/scm_vm.cpp#L11576) | `CREATE_PICKUP_WITH_AMMO` | Partial | Unverified | PARTIAL | VM + host |
| [`0330`](src/game/scm_vm.cpp#L5979) | `SET_PLAYER_NEVER_GETS_TIRED` | Done | Unverified | PORTABLE | VM |
| [`0331`](src/game/scm_vm.cpp#L7662) | `SET_PLAYER_FAST_RELOAD` | Done | Unverified | PORTABLE | VM + host |
| [`0335`](src/game/scm_vm.cpp#L9304) | `SET_FREE_RESPRAYS` | Done | Unverified | ADAPTER | VM + host |
| [`0340`](src/game/scm_vm.cpp#L11236) | `SET_TEXT_COLOUR` | Done | Unverified | PORTABLE | VM |
| [`0342`](src/game/scm_vm.cpp#L11236) | `SET_TEXT_CENTRE` | Done | Unverified | PORTABLE | VM |
| [`035C`](src/game/scm_vm.cpp#L10110) | `PLACE_OBJECT_RELATIVE_TO_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`035F`](src/game/scm_vm.cpp#L6627) | `ADD_ARMOUR_TO_CHAR` | Done | Unverified | ADAPTER | VM + host |
| [`0362`](src/game/scm_vm.cpp#L8076) | `WARP_CHAR_FROM_CAR_TO_COORD` | Done | Unverified | ADAPTER | VM + host |
| [`0373`](src/game/scm_vm.cpp#L12545) | `SET_CAMERA_BEHIND_PLAYER` | Done | Unverified | PORTABLE | VM + host |
| [`0391`](src/game/scm_vm.cpp#L9589) | `REMOVE_TEXTURE_DICTIONARY` | Done | Unverified | PORTABLE | VM + host |
| [`0394`](src/game/scm_vm.cpp#L12646) | `PLAY_MISSION_PASSED_TUNE` | Done | Unverified | ADAPTER | VM + host |
| [`0396`](src/game/scm_vm.cpp#L11326) | `FREEZE_ONSCREEN_TIMER` | Done | Unverified | PORTABLE | VM |
| [`039F`](src/game/scm_vm.cpp#L8187) | `TURN_CAR_TO_FACE_COORD` | Done | Unverified | ADAPTER | VM + host |
| [`03A4`](src/game/scm_vm.cpp#L5476) | `SCRIPT_NAME` | Done | Unverified | PORTABLE | VM |
| [`03B7`](src/game/scm_vm.cpp#L7817) | `SWITCH_WORLD_PROCESSING` | Done | Unverified | PORTABLE | VM |
| [`03BC`](src/game/scm_vm.cpp#L11612) | `ADD_SPHERE` | Done | Unverified | PORTABLE | VM + host |
| [`03BD`](src/game/scm_vm.cpp#L11618) | `REMOVE_SPHERE` | Done | Unverified | PORTABLE | VM + host |
| [`03C0`](src/game/scm_vm.cpp#L8174) | `STORE_CAR_CHAR_IS_IN_NO_SAVE` | Done | Unverified | PORTABLE | VM + host |
| [`03C3`](src/game/scm_vm.cpp#L11292) | `DISPLAY_ONSCREEN_TIMER_WITH_STRING` | Done | Unverified | PORTABLE | VM |
| [`03C4`](src/game/scm_vm.cpp#L11293) | `DISPLAY_ONSCREEN_COUNTER_WITH_STRING` | Done | Unverified | PORTABLE | VM |
| [`03C8`](src/game/scm_vm.cpp#L12546) | `SET_CAMERA_IN_FRONT_OF_PLAYER` | Done | Unverified | PORTABLE | VM + host |
| [`03CA`](src/game/scm_vm.cpp#L11446) | `DOES_OBJECT_EXIST` | Done | Unverified | ADAPTER | VM + host |
| [`03CC`](src/game/scm_vm.cpp#L10061) | `ADD_STUCK_CAR_CHECK` | Done | Unverified | PORTABLE | VM + host |
| [`03CD`](src/game/scm_vm.cpp#L10080) | `REMOVE_STUCK_CAR_CHECK` | Done | Unverified | PORTABLE | VM + host |
| [`03CE`](src/game/scm_vm.cpp#L10081) | `IS_CAR_STUCK` | Done | Unverified | PORTABLE | VM + host |
| [`03D6`](src/game/scm_vm.cpp#L11338) | `CLEAR_THIS_BIG_PRINT` | Done | Unverified | ADAPTER | VM + host |
| [`03D7`](src/game/scm_vm.cpp#L11077) | `SET_MISSION_AUDIO_POSITION` | Done | Unverified | ADAPTER | VM + host |
| [`03D8`](src/game/scm_vm.cpp#L8962) | `ACTIVATE_SAVE_MENU` | Done | Unverified | PORTABLE | VM |
| [`03D9`](src/game/scm_vm.cpp#L8965) | `HAS_SAVE_GAME_FINISHED` | Done | Unverified | PORTABLE | VM |
| [`03DC`](src/game/scm_vm.cpp#L12698) | `ADD_BLIP_FOR_PICKUP` | Done | Unverified | PORTABLE | VM + host |
| [`03E4`](src/game/scm_vm.cpp#L11238) | `SET_TEXT_RIGHT_JUSTIFY` | Done | Unverified | PORTABLE | VM |
| [`03E5`](src/game/scm_vm.cpp#L11384) | `PRINT_HELP` | Done | Unverified | PORTABLE | VM |
| [`03E6`](src/game/scm_vm.cpp#L11375) | `CLEAR_HELP` | Done | Unverified | PORTABLE | VM |
| [`03EB`](src/game/scm_vm.cpp#L11357) | `CLEAR_SMALL_PRINTS` | Done | Unverified | ADAPTER | VM + host |
| [`03F3`](src/game/scm_vm.cpp#L8911) | `GET_CAR_COLOURS` | Partial | Unverified | PARTIAL | VM + host |
| [`0400`](src/game/scm_vm.cpp#L10663) | `GET_OFFSET_FROM_OBJECT_IN_WORLD_COORDS` | Done | Unverified | ADAPTER | VM + host |
| [`0407`](src/game/scm_vm.cpp#L10647) | `GET_OFFSET_FROM_CAR_IN_WORLD_COORDS` | Done | Unverified | ADAPTER | VM + host |
| [`040C`](src/game/scm_vm.cpp#L7703) | `IS_GERMAN_GAME` | Done | Unverified | PORTABLE | VM + host |
| [`0414`](src/game/scm_vm.cpp#L5438) | `SET_FREE_HEALTH_CARE` | Done | Unverified | PORTABLE | VM |
| [`0417`](src/game/scm_vm.cpp#L5482) | `LOAD_AND_LAUNCH_MISSION_INTERNAL` | Done | Unverified | ADAPTER | VM + host |
| [`041A`](src/game/scm_vm.cpp#L7969) | `GET_AMMO_IN_CHAR_WEAPON` | Done | Unverified | PORTABLE | VM + host |
| [`0425`](src/game/scm_vm.cpp#L5786) | `CONVERT_METRES_TO_FEET` | Done | Unverified | PORTABLE | VM |
| [`042D`](src/game/scm_vm.cpp#L5787) | `CONVERT_METRES_TO_FEET_INT` | Done | Unverified | PORTABLE | VM |
| [`042E`](src/game/scm_vm.cpp#L11634) | `REGISTER_FASTEST_TIME` | Done | Unverified | PORTABLE | VM + host |
| [`0431`](src/game/scm_vm.cpp#L8059) | `IS_CAR_PASSENGER_SEAT_FREE` | Done | Unverified | PORTABLE | VM + host |
| [`0432`](src/game/scm_vm.cpp#L8060) | `GET_CHAR_IN_CAR_PASSENGER_SEAT` | Done | Unverified | PORTABLE | VM + host |
| [`0435`](src/game/scm_vm.cpp#L7204) | `STOP_CREDITS` | Done | Unverified | PORTABLE | VM |
| [`0436`](src/game/scm_vm.cpp#L7207) | `ARE_CREDITS_FINISHED` | Done | Unverified | PORTABLE | VM |
| [`043C`](src/game/scm_vm.cpp#L7226) | `SET_MUSIC_DOES_FADE` | Done | Unverified | PORTABLE | VM |
| [`0441`](src/game/scm_vm.cpp#L8798) | `GET_CAR_MODEL` | Done | Unverified | ADAPTER | VM + host |
| [`0448`](src/game/scm_vm.cpp#L8183) | `IS_CHAR_SITTING_IN_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`0449`](src/game/scm_vm.cpp#L8786) | `IS_CHAR_SITTING_IN_ANY_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`044B`](src/game/scm_vm.cpp#L8179) | `IS_CHAR_ON_FOOT` | Done | Unverified | ADAPTER | VM + host |
| [`0457`](src/game/scm_vm.cpp#L8414) | `IS_PLAYER_TARGETTING_CHAR` | Done | Unverified | ADAPTER | VM + host |
| [`0458`](src/game/scm_vm.cpp#L8415) | `IS_PLAYER_TARGETTING_OBJECT` | Done | Unverified | ADAPTER | VM + host |
| [`0459`](src/game/scm_vm.cpp#L5487) | `TERMINATE_ALL_SCRIPTS_WITH_THIS_NAME` | Done | Unverified | ADAPTER | VM + host |
| [`0465`](src/game/scm_vm.cpp#L6433) | `DETACH_CHAR_FROM_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`0467`](src/game/scm_vm.cpp#L10030) | `CLEAR_CHAR_LAST_WEAPON_DAMAGE` | Done | Unverified | PORTABLE | VM |
| [`0468`](src/game/scm_vm.cpp#L10031) | `CLEAR_CAR_LAST_WEAPON_DAMAGE` | Done | Unverified | PORTABLE | VM |
| [`046C`](src/game/scm_vm.cpp#L7973) | `GET_DRIVER_OF_CAR` | Done | Unverified | PORTABLE | VM + host |
| [`0470`](src/game/scm_vm.cpp#L7965) | `GET_CURRENT_CHAR_WEAPON` | Done | Unverified | PORTABLE | VM + host |
| [`0471`](src/game/scm_vm.cpp#L8996) | `LOCATE_CHAR_ANY_MEANS_OBJECT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`0472`](src/game/scm_vm.cpp#L8996) | `LOCATE_CHAR_ON_FOOT_OBJECT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`0473`](src/game/scm_vm.cpp#L8996) | `LOCATE_CHAR_IN_CAR_OBJECT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`0474`](src/game/scm_vm.cpp#L8997) | `LOCATE_CHAR_ANY_MEANS_OBJECT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0475`](src/game/scm_vm.cpp#L8997) | `LOCATE_CHAR_ON_FOOT_OBJECT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0476`](src/game/scm_vm.cpp#L8997) | `LOCATE_CHAR_IN_CAR_OBJECT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`047A`](src/game/scm_vm.cpp#L8814) | `IS_CHAR_ON_ANY_BIKE` | Done | Unverified | ADAPTER | VM + host |
| [`0484`](src/game/scm_vm.cpp#L6024) | `GET_REMOTE_CONTROLLED_CAR` | Done | Unverified | PORTABLE | VM + host |
| [`0485`](src/game/scm_vm.cpp#L7706) | `IS_PC_VERSION` | Done | Unverified | PORTABLE | VM |
| [`048F`](src/game/scm_vm.cpp#L7653) | `REMOVE_ALL_CHAR_WEAPONS` | Done | Unverified | PORTABLE | VM + host |
| [`04A3`](src/game/scm_vm.cpp#L5658) | `IS_INT_VAR_EQUAL_TO_CONSTANT` | Done | Unverified | PORTABLE | VM |
| [`04A4`](src/game/scm_vm.cpp#L5658) | `IS_INT_LVAR_EQUAL_TO_CONSTANT` | Done | Unverified | PORTABLE | VM |
| [`04A7`](src/game/scm_vm.cpp#L8815) | `IS_CHAR_IN_ANY_BOAT` | Done | Unverified | ADAPTER | VM + host |
| [`04A9`](src/game/scm_vm.cpp#L8816) | `IS_CHAR_IN_ANY_HELI` | Done | Unverified | ADAPTER | VM + host |
| [`04AB`](src/game/scm_vm.cpp#L8817) | `IS_CHAR_IN_ANY_PLANE` | Done | Unverified | ADAPTER | VM + host |
| [`04AE`](src/game/scm_vm.cpp#L5524) | `SET_VAR_INT_TO_CONSTANT` | Done | Unverified | PORTABLE | VM |
| [`04AF`](src/game/scm_vm.cpp#L5524) | `SET_LVAR_INT_TO_CONSTANT` | Done | Unverified | PORTABLE | VM |
| [`04B0`](src/game/scm_vm.cpp#L5634) | `IS_INT_VAR_GREATER_THAN_CONSTANT` | Done | Unverified | PORTABLE | VM |
| [`04B1`](src/game/scm_vm.cpp#L5634) | `IS_INT_LVAR_GREATER_THAN_CONSTANT` | Done | Unverified | PORTABLE | VM |
| [`04B2`](src/game/scm_vm.cpp#L5634) | `IS_CONSTANT_GREATER_THAN_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`04B3`](src/game/scm_vm.cpp#L5634) | `IS_CONSTANT_GREATER_THAN_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`04B4`](src/game/scm_vm.cpp#L5645) | `IS_INT_VAR_GREATER_OR_EQUAL_TO_CONSTANT` | Done | Unverified | PORTABLE | VM |
| [`04B5`](src/game/scm_vm.cpp#L5645) | `IS_INT_LVAR_GREATER_OR_EQUAL_TO_CONSTANT` | Done | Unverified | PORTABLE | VM |
| [`04B6`](src/game/scm_vm.cpp#L5645) | `IS_CONSTANT_GREATER_OR_EQUAL_TO_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`04B7`](src/game/scm_vm.cpp#L5645) | `IS_CONSTANT_GREATER_OR_EQUAL_TO_INT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`04BA`](src/game/scm_vm.cpp#L8194) | `SET_CAR_FORWARD_SPEED` | Done | Unverified | ADAPTER | VM + host |
| [`04BB`](src/game/scm_vm.cpp#L9473) | `SET_AREA_VISIBLE` | Done | Unverified | PORTABLE | VM + host |
| [`04C1`](src/game/scm_vm.cpp#L6820) | `CLEAR_ALL_SCRIPT_ROADBLOCKS` | Done | Unverified | PORTABLE | VM |
| [`04C4`](src/game/scm_vm.cpp#L10648) | `GET_OFFSET_FROM_CHAR_IN_WORLD_COORDS` | Done | Unverified | ADAPTER | VM + host |
| [`04C8`](src/game/scm_vm.cpp#L8818) | `IS_CHAR_IN_FLYING_VEHICLE` | Done | Unverified | ADAPTER | VM + host |
| [`04CE`](src/game/scm_vm.cpp#L12737) | `ADD_SHORT_RANGE_SPRITE_BLIP_FOR_COORD` | Done | Unverified | PORTABLE | VM + host |
| [`04DD`](src/game/scm_vm.cpp#L8474) | `GET_CHAR_ARMOUR` | Done | Unverified | PORTABLE | VM + host |
| [`04E5`](src/game/scm_vm.cpp#L9077) | `LOCATE_OBJECT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`04E6`](src/game/scm_vm.cpp#L9077) | `LOCATE_OBJECT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`04E9`](src/game/scm_vm.cpp#L9078) | `IS_OBJECT_IN_AREA_2D` | Done | Unverified | ADAPTER | VM + host |
| [`04EA`](src/game/scm_vm.cpp#L9078) | `IS_OBJECT_IN_AREA_3D` | Done | Unverified | ADAPTER | VM + host |
| [`04ED`](src/game/scm_vm.cpp#L12209) | `REQUEST_ANIMATION` | Done | Unverified | PORTABLE | VM + host |
| [`04EE`](src/game/scm_vm.cpp#L12210) | `HAS_ANIMATION_LOADED` | Done | Unverified | PORTABLE | VM + host |
| [`04EF`](src/game/scm_vm.cpp#L12211) | `REMOVE_ANIMATION` | Done | Unverified | PORTABLE | VM + host |
| [`04F7`](src/game/scm_vm.cpp#L11294) | `DISPLAY_NTH_ONSCREEN_COUNTER_WITH_STRING` | Done | Unverified | PORTABLE | VM |
| [`0500`](src/game/scm_vm.cpp#L7918) | `IS_PLAYER_WEARING` | Done | Unverified | PORTABLE | VM + host |
| [`0509`](src/game/scm_vm.cpp#L5860) | `GET_DISTANCE_BETWEEN_COORDS_2D` | Done | Unverified | PORTABLE | VM |
| [`050A`](src/game/scm_vm.cpp#L5867) | `GET_DISTANCE_BETWEEN_COORDS_3D` | Done | Unverified | PORTABLE | VM |
| [`050F`](src/game/scm_vm.cpp#L7582) | `GET_MAX_WANTED_LEVEL` | Done | Unverified | PORTABLE | VM |
| [`0512`](src/game/scm_vm.cpp#L11385) | `PRINT_HELP_FOREVER` | Done | Unverified | PORTABLE | VM |
| [`054C`](src/game/scm_vm.cpp#L12640) | `LOAD_MISSION_TEXT` | Done | Unverified | PORTABLE | VM + host |
| [`054E`](src/game/scm_vm.cpp#L10050) | `CLEAR_CHAR_LAST_DAMAGE_ENTITY` | Done | Unverified | PORTABLE | VM |
| [`054F`](src/game/scm_vm.cpp#L10051) | `CLEAR_CAR_LAST_DAMAGE_ENTITY` | Done | Unverified | PORTABLE | VM |
| [`0550`](src/game/scm_vm.cpp#L10699) | `FREEZE_OBJECT_POSITION` | Done | Unverified | ADAPTER | VM + host |
| [`0555`](src/game/scm_vm.cpp#L7654) | `REMOVE_WEAPON_FROM_CHAR` | Done | Unverified | PORTABLE | VM + host |
| [`055D`](src/game/scm_vm.cpp#L6039) | `MAKE_PLAYER_FIRE_PROOF` | Done | Unverified | PORTABLE | VM |
| [`055E`](src/game/scm_vm.cpp#L8428) | `INCREASE_PLAYER_MAX_HEALTH` | Done | Unverified | PORTABLE | VM + host |
| [`055F`](src/game/scm_vm.cpp#L8429) | `INCREASE_PLAYER_MAX_ARMOUR` | Done | Unverified | PORTABLE | VM + host |
| [`0566`](src/game/scm_vm.cpp#L10696) | `SET_OBJECT_AREA_VISIBLE` | Done | Unverified | ADAPTER | VM + host |
| [`056A`](src/game/scm_vm.cpp#L6381) | `WAS_CUTSCENE_SKIPPED` | Done | Unverified | PORTABLE | VM + host |
| [`056C`](src/game/scm_vm.cpp#L8819) | `IS_CHAR_IN_ANY_POLICE_VEHICLE` | Done | Unverified | ADAPTER | VM + host |
| [`056D`](src/game/scm_vm.cpp#L7410) | `DOES_CHAR_EXIST` | Done | Unverified | PORTABLE | VM + host |
| [`056E`](src/game/scm_vm.cpp#L10009) | `DOES_VEHICLE_EXIST` | Done | Unverified | PORTABLE | VM + host |
| [`0570`](src/game/scm_vm.cpp#L12726) | `ADD_SHORT_RANGE_SPRITE_BLIP_FOR_CONTACT_POINT` | Done | Unverified | PORTABLE | VM + host |
| [`057E`](src/game/scm_vm.cpp#L5279) | `SET_PLAYER_IS_IN_STADIUM` | Done | Unverified | PORTABLE | VM |
| [`0581`](src/game/scm_vm.cpp#L12150) | `DISPLAY_RADAR` | Done | Unverified | PORTABLE | VM |
| [`0582`](src/game/scm_vm.cpp#L11635) | `REGISTER_BEST_POSITION` | Done | Unverified | PORTABLE | VM + host |
| [`059A`](src/game/scm_vm.cpp#L7714) | `IS_AUSTRALIAN_GAME` | Done | Unverified | PORTABLE | VM |
| [`059D`](src/game/scm_vm.cpp#L7724) | `SHUFFLE_CARD_DECKS` | Done | Unverified | PORTABLE | VM |
| [`059E`](src/game/scm_vm.cpp#L7730) | `FETCH_NEXT_CARD` | Done | Unverified | PORTABLE | VM |
| [`059F`](src/game/scm_vm.cpp#L10301) | `GET_OBJECT_VELOCITY` | Done | Unverified | ADAPTER | VM + host |
| [`05A4`](src/game/scm_vm.cpp#L5798) | `GET_ANGLE_BETWEEN_2D_VECTORS` | Done | Unverified | PORTABLE | VM |
| [`05A6`](src/game/scm_vm.cpp#L10302) | `GET_OBJECT_ROTATION_VELOCITY` | Done | Unverified | ADAPTER | VM + host |
| [`05A8`](src/game/scm_vm.cpp#L10303) | `GET_OBJECT_SPEED` | Done | Unverified | ADAPTER | VM + host |
| [`05A9`](src/game/scm_vm.cpp#L5721) | `SET_VAR_TEXT_LABEL` | Done | Unverified | PORTABLE | VM |
| [`05AA`](src/game/scm_vm.cpp#L5721) | `SET_LVAR_TEXT_LABEL` | Done | Unverified | PORTABLE | VM |
| [`05AD`](src/game/scm_vm.cpp#L5748) | `IS_VAR_TEXT_LABEL_EQUAL_TO_TEXT_LABEL` | Done | Unverified | PORTABLE | VM |
| [`05AE`](src/game/scm_vm.cpp#L5748) | `IS_LVAR_TEXT_LABEL_EQUAL_TO_TEXT_LABEL` | Done | Unverified | PORTABLE | VM |
| [`05B0`](src/game/scm_vm.cpp#L5816) | `GET_2D_LINES_INTERSECT_POINT` | Done | Unverified | PORTABLE | VM |
| [`05BD`](src/game/scm_vm.cpp#L8625) | `TASK_TIRED` | Done | Unverified | ADAPTER | VM + host |
| [`05C3`](src/game/scm_vm.cpp#L8631) | `TASK_COWER` | Done | Unverified | ADAPTER | VM + host |
| [`05C4`](src/game/scm_vm.cpp#L8632) | `TASK_HANDS_UP` | Done | Unverified | ADAPTER | VM + host |
| [`05C5`](src/game/scm_vm.cpp#L8622) | `TASK_DUCK` | Done | Unverified | ADAPTER | VM + host |
| [`05C8`](src/game/scm_vm.cpp#L8631) | `TASK_SCRATCH_HEAD` | Done | Unverified | ADAPTER | VM + host |
| [`05CA`](src/game/scm_vm.cpp#L8649) | `TASK_ENTER_CAR_AS_PASSENGER` | Done | Unverified | ADAPTER | VM + host |
| [`05CD`](src/game/scm_vm.cpp#L8649) | `TASK_LEAVE_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`05D4`](src/game/scm_vm.cpp#L8653) | `TASK_ACHIEVE_HEADING` | Done | Unverified | ADAPTER | VM + host |
| [`05E2`](src/game/scm_vm.cpp#L8655) | `TASK_KILL_CHAR_ON_FOOT` | Partial | Unverified | PARTIAL | VM + host |
| [`05EC`](src/game/scm_vm.cpp#L9086) | `STOP_PLAYBACK_RECORDED_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`05ED`](src/game/scm_vm.cpp#L9088) | `PAUSE_PLAYBACK_RECORDED_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`05EE`](src/game/scm_vm.cpp#L9089) | `UNPAUSE_PLAYBACK_RECORDED_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`05F6`](src/game/scm_vm.cpp#L9012) | `IS_CHAR_IN_ANGLED_AREA_2D` | Done | Unverified | ADAPTER | VM + host |
| [`05F7`](src/game/scm_vm.cpp#L9012) | `IS_CHAR_IN_ANGLED_AREA_ON_FOOT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`05F8`](src/game/scm_vm.cpp#L9012) | `IS_CHAR_IN_ANGLED_AREA_IN_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`05F9`](src/game/scm_vm.cpp#L9013) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_2D` | Done | Unverified | ADAPTER | VM + host |
| [`05FA`](src/game/scm_vm.cpp#L9013) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_ON_FOOT_2D` | Done | Unverified | ADAPTER | VM + host |
| [`05FB`](src/game/scm_vm.cpp#L9013) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_IN_CAR_2D` | Done | Unverified | ADAPTER | VM + host |
| [`05FC`](src/game/scm_vm.cpp#L9014) | `IS_CHAR_IN_ANGLED_AREA_3D` | Done | Unverified | ADAPTER | VM + host |
| [`05FD`](src/game/scm_vm.cpp#L9014) | `IS_CHAR_IN_ANGLED_AREA_ON_FOOT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`05FE`](src/game/scm_vm.cpp#L9014) | `IS_CHAR_IN_ANGLED_AREA_IN_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`05FF`](src/game/scm_vm.cpp#L9015) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0600`](src/game/scm_vm.cpp#L9015) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_ON_FOOT_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0601`](src/game/scm_vm.cpp#L9015) | `IS_CHAR_STOPPED_IN_ANGLED_AREA_IN_CAR_3D` | Done | Unverified | ADAPTER | VM + host |
| [`0602`](src/game/scm_vm.cpp#L8820) | `IS_CHAR_IN_TAXI` | Done | Unverified | ADAPTER | VM + host |
| [`0604`](src/game/scm_vm.cpp#L5835) | `GET_HEADING_FROM_VECTOR_2D` | Done | Unverified | PORTABLE | VM |
| [`0607`](src/game/scm_vm.cpp#L6967) | `RELEASE_PATH_NODES` | Done | Unverified | PORTABLE | VM |
| [`060E`](src/game/scm_vm.cpp#L9085) | `IS_PLAYBACK_GOING_ON_FOR_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`0615`](src/game/scm_vm.cpp#L10799) | `OPEN_SEQUENCE_TASK` | Done | Unverified | PORTABLE | VM + host |
| [`0616`](src/game/scm_vm.cpp#L10802) | `CLOSE_SEQUENCE_TASK` | Done | Unverified | PORTABLE | VM |
| [`061B`](src/game/scm_vm.cpp#L10810) | `CLEAR_SEQUENCE_TASK` | Done | Unverified | PORTABLE | VM + host |
| [`0623`](src/game/scm_vm.cpp#L11674) | `INCREMENT_INT_STAT` | Done | Unverified | PORTABLE | VM + host |
| [`0624`](src/game/scm_vm.cpp#L11690) | `INCREMENT_FLOAT_STAT` | Done | Unverified | PORTABLE | VM + host |
| [`0625`](src/game/scm_vm.cpp#L11676) | `DECREMENT_INT_STAT` | Done | Unverified | PORTABLE | VM + host |
| [`0626`](src/game/scm_vm.cpp#L11692) | `DECREMENT_FLOAT_STAT` | Done | Unverified | PORTABLE | VM + host |
| [`0627`](src/game/scm_vm.cpp#L11677) | `REGISTER_INT_STAT` | Done | Unverified | PORTABLE | VM + host |
| [`0628`](src/game/scm_vm.cpp#L11693) | `REGISTER_FLOAT_STAT` | Done | Unverified | PORTABLE | VM + host |
| [`0629`](src/game/scm_vm.cpp#L11626) | `SET_INT_STAT` | Partial | Unverified | PARTIAL | VM + host |
| [`062A`](src/game/scm_vm.cpp#L11630) | `SET_FLOAT_STAT` | Done | Unverified | PORTABLE | VM + host |
| [`0632`](src/game/scm_vm.cpp#L9835) | `REMOVE_GROUP` | Done | Unverified | PORTABLE | VM |
| [`0643`](src/game/scm_vm.cpp#L10815) | `SET_SEQUENCE_TO_REPEAT` | Done | Unverified | PORTABLE | VM |
| [`0646`](src/game/scm_vm.cpp#L10833) | `GET_SEQUENCE_PROGRESS` | Done | Unverified | PORTABLE | VM |
| [`0647`](src/game/scm_vm.cpp#L8609) | `CLEAR_LOOK_AT` | Done | Unverified | ADAPTER | VM + host |
| [`0652`](src/game/scm_vm.cpp#L11706) | `GET_INT_STAT` | Partial | Unverified | PARTIAL | VM + host |
| [`0653`](src/game/scm_vm.cpp#L11710) | `GET_FLOAT_STAT` | Done | Unverified | PORTABLE | VM + host |
| [`0656`](src/game/scm_vm.cpp#L5836) | `LIMIT_ANGLE` | Done | Unverified | PORTABLE | VM |
| [`065B`](src/game/scm_vm.cpp#L11557) | `GET_PICKUP_COORDINATES` | Done | Unverified | PORTABLE | VM + host |
| [`0665`](src/game/scm_vm.cpp#L8799) | `GET_CHAR_MODEL` | Partial | Unverified | PARTIAL | VM + host |
| [`067F`](src/game/scm_vm.cpp#L9398) | `FORCE_CAR_LIGHTS` | Done | Unverified | PORTABLE | VM + host |
| [`0685`](src/game/scm_vm.cpp#L10629) | `IS_OBJECT_ATTACHED` | Done | Unverified | ADAPTER | VM + host |
| [`0686`](src/game/scm_vm.cpp#L10411) | `IS_VEHICLE_ATTACHED` | Done | Unverified | PORTABLE | VM + host |
| [`0687`](src/game/scm_vm.cpp#L8780) | `CLEAR_CHAR_TASKS` | Done | Unverified | ADAPTER | VM + host |
| [`068C`](src/game/scm_vm.cpp#L8416) | `IS_PLAYER_TARGETTING_ANYTHING` | Done | Unverified | ADAPTER | VM + host |
| [`068D`](src/game/scm_vm.cpp#L12508) | `GET_ACTIVE_CAMERA_COORDINATES` | Done | Unverified | ADAPTER | VM + host |
| [`068E`](src/game/scm_vm.cpp#L12509) | `GET_ACTIVE_CAMERA_POINT_AT` | Done | Unverified | ADAPTER | VM + host |
| [`06A2`](src/game/scm_vm.cpp#L8439) | `GET_CAR_SPEED_VECTOR` | Done | Unverified | ADAPTER | VM + host |
| [`06A3`](src/game/scm_vm.cpp#L9155) | `GET_CAR_MASS` | Done | Unverified | PORTABLE | VM + host |
| [`06AB`](src/game/scm_vm.cpp#L8506) | `HIDE_CHAR_WEAPON_FOR_SCRIPTED_CUTSCENE` | Done | Unverified | PORTABLE | VM + host |
| [`06AF`](src/game/scm_vm.cpp#L5980) | `DISABLE_PLAYER_SPRINT` | Done | Unverified | PORTABLE | VM |
| [`06B2`](src/game/scm_vm.cpp#L10560) | `DELETE_SEARCHLIGHT` | Done | Unverified | PORTABLE | VM + host |
| [`06B3`](src/game/scm_vm.cpp#L10561) | `DOES_SEARCHLIGHT_EXIST` | Done | Unverified | PORTABLE | VM + host |
| [`06B9`](src/game/scm_vm.cpp#L12622) | `HAS_CUTSCENE_LOADED` | Partial | Unverified | PARTIAL | VM + host |
| [`06C3`](src/game/scm_vm.cpp#L6063) | `GET_NUMBER_OF_FIRES_IN_RANGE` | Done | Unverified | ADAPTER | VM + host |
| [`06C4`](src/game/scm_vm.cpp#L10481) | `ADD_BLIP_FOR_SEARCHLIGHT` | Done | Unverified | ADAPTER | VM + host |
| [`06C5`](src/game/scm_vm.cpp#L9087) | `SKIP_TO_END_AND_STOP_PLAYBACK_RECORDED_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`06C9`](src/game/scm_vm.cpp#L9841) | `REMOVE_CHAR_FROM_GROUP` | Done | Unverified | PORTABLE | VM |
| [`06D1`](src/game/scm_vm.cpp#L5731) | `SET_VAR_TEXT_LABEL16` | Done | Unverified | PORTABLE | VM |
| [`06D2`](src/game/scm_vm.cpp#L5731) | `SET_LVAR_TEXT_LABEL16` | Done | Unverified | PORTABLE | VM |
| [`06D6`](src/game/scm_vm.cpp#L11608) | `DELETE_CHECKPOINT` | Done | Unverified | PORTABLE | VM + host |
| [`06D9`](src/game/scm_vm.cpp#L7112) | `DELETE_MISSION_TRAINS` | Done | Unverified | ADAPTER | VM + host |
| [`06DA`](src/game/scm_vm.cpp#L7113) | `MARK_MISSION_TRAINS_AS_NO_LONGER_NEEDED` | Done | Unverified | ADAPTER | VM + host |
| [`06DB`](src/game/scm_vm.cpp#L6612) | `DELETE_ALL_TRAINS` | Done | Unverified | ADAPTER | VM + host |
| [`06EC`](src/game/scm_vm.cpp#L6749) | `GET_NUM_AVAILABLE_PAINTJOBS` | Done | Unverified | PORTABLE | VM + host |
| [`06EE`](src/game/scm_vm.cpp#L9845) | `IS_GROUP_MEMBER` | Done | Unverified | PORTABLE | VM |
| [`06EF`](src/game/scm_vm.cpp#L9846) | `IS_GROUP_LEADER` | Done | Unverified | PORTABLE | VM |
| [`06F5`](src/game/scm_vm.cpp#L6258) | `GET_SCRIPT_FIRE_COORDS` | Done | Unverified | PORTABLE | VM |
| [`06FC`](src/game/scm_vm.cpp#L10082) | `DOES_CAR_HAVE_STUCK_CAR_CHECK` | Done | Unverified | PORTABLE | VM + host |
| [`0701`](src/game/scm_vm.cpp#L6378) | `SKIP_CUTSCENE_END` | Done | Unverified | PORTABLE | VM |
| [`0717`](src/game/scm_vm.cpp#L10968) | `START_SETTING_UP_CONVERSATION` | Done | Unverified | ADAPTER | VM + host |
| [`0719`](src/game/scm_vm.cpp#L10990) | `FINISH_SETTING_UP_CONVERSATION` | Done | Unverified | PORTABLE | VM |
| [`071A`](src/game/scm_vm.cpp#L10998) | `IS_CONVERSATION_AT_NODE` | Done | Unverified | PORTABLE | VM |
| [`071E`](src/game/scm_vm.cpp#L10737) | `GET_OBJECT_HEALTH` | Done | Unverified | ADAPTER | VM + host |
| [`071F`](src/game/scm_vm.cpp#L10704) | `SET_OBJECT_HEALTH` | Done | Unverified | ADAPTER | VM + host |
| [`0732`](src/game/scm_vm.cpp#L6764) | `SUPPRESS_CAR_MODEL` | Done | Unverified | PORTABLE | VM |
| [`0733`](src/game/scm_vm.cpp#L6765) | `DONT_SUPPRESS_CAR_MODEL` | Done | Unverified | PORTABLE | VM |
| [`0734`](src/game/scm_vm.cpp#L6769) | `DONT_SUPPRESS_ANY_CAR_MODELS` | Done | Unverified | PORTABLE | VM |
| [`0737`](src/game/scm_vm.cpp#L10859) | `IS_CHAR_HOLDING_OBJECT` | Done | Unverified | ADAPTER | VM + host |
| [`0750`](src/game/scm_vm.cpp#L10695) | `SET_OBJECT_VISIBLE` | Done | Unverified | ADAPTER | VM + host |
| [`075C`](src/game/scm_vm.cpp#L11909) | `DOES_BLIP_EXIST` | Done | Done | SHARED | VM + host |
| [`075F`](src/game/scm_vm.cpp#L11753) | `GET_NUMBER_OF_ITEMS_IN_SHOP` | Done | Unverified | PORTABLE | VM |
| [`0761`](src/game/scm_vm.cpp#L11773) | `GET_PRICE_OF_ITEM` | Done | Unverified | ADAPTER | VM + host |
| [`076A`](src/game/scm_vm.cpp#L9503) | `SET_ZONE_DEALER_STRENGTH` | Done | Unverified | PORTABLE | VM + host |
| [`076B`](src/game/scm_vm.cpp#L9503) | `GET_ZONE_DEALER_STRENGTH` | Done | Unverified | PORTABLE | VM + host |
| [`077E`](src/game/scm_vm.cpp#L9477) | `GET_AREA_VISIBLE` | Done | Unverified | PORTABLE | VM + host |
| [`0781`](src/game/scm_vm.cpp#L7624) | `GET_WEAPONTYPE_MODEL` | Done | Unverified | PORTABLE | VM |
| [`0782`](src/game/scm_vm.cpp#L7625) | `GET_WEAPONTYPE_SLOT` | Done | Unverified | PORTABLE | VM |
| [`0786`](src/game/scm_vm.cpp#L6064) | `GET_NUMBER_OF_FIRES_IN_AREA` | Done | Unverified | ADAPTER | VM + host |
| [`0789`](src/game/scm_vm.cpp#L10383) | `RELEASE_ENTITY_FROM_WINCH` | Done | Unverified | ADAPTER | VM + host |
| [`078C`](src/game/scm_vm.cpp#L11774) | `GET_NAME_OF_ITEM` | Done | Unverified | ADAPTER | VM + host |
| [`0792`](src/game/scm_vm.cpp#L8781) | `CLEAR_CHAR_TASKS_IMMEDIATELY` | Done | Unverified | ADAPTER | VM + host |
| [`0799`](src/game/scm_vm.cpp#L10384) | `RELEASE_ENTITY_FROM_ROPE_FOR_OBJECT` | Done | Unverified | ADAPTER | VM + host |
| [`079F`](src/game/scm_vm.cpp#L10369) | `PLAYER_LEFT_CRANE` | Done | Unverified | ADAPTER | VM + host |
| [`07A4`](src/game/scm_vm.cpp#L10833) | `GET_SEQUENCE_PROGRESS_RECURSIVE` | Done | Unverified | PORTABLE | VM |
| [`07AB`](src/game/scm_vm.cpp#L10527) | `IS_TRAILER_ATTACHED_TO_CAB` | Done | Unverified | ADAPTER | VM + host |
| [`07AC`](src/game/scm_vm.cpp#L10528) | `DETACH_TRAILER_FROM_CAB` | Partial | Unverified | PARTIAL | VM + host |
| [`07AF`](src/game/scm_vm.cpp#L9757) | `GET_PLAYER_GROUP` | Done | Unverified | PORTABLE | VM |
| [`07B0`](src/game/scm_vm.cpp#L11809) | `GET_LOADED_SHOP` | Done | Unverified | PORTABLE | VM |
| [`07BD`](src/game/scm_vm.cpp#L7116) | `DELETE_MISSION_TRAIN` | Done | Unverified | ADAPTER | VM + host |
| [`07BE`](src/game/scm_vm.cpp#L7117) | `MARK_MISSION_TRAIN_AS_NO_LONGER_NEEDED` | Done | Unverified | ADAPTER | VM + host |
| [`07C1`](src/game/scm_vm.cpp#L9083) | `HAS_CAR_RECORDING_BEEN_LOADED` | Done | Unverified | ADAPTER | VM + host |
| [`07C3`](src/game/scm_vm.cpp#L10146) | `GET_OBJECT_QUATERNION` | Done | Unverified | ADAPTER | VM + host |
| [`07C4`](src/game/scm_vm.cpp#L10153) | `SET_OBJECT_QUATERNION` | Done | Unverified | ADAPTER | VM + host |
| [`07C5`](src/game/scm_vm.cpp#L9188) | `GET_VEHICLE_QUATERNION` | Done | Unverified | ADAPTER | VM + host |
| [`07C6`](src/game/scm_vm.cpp#L9189) | `SET_VEHICLE_QUATERNION` | Done | Unverified | ADAPTER | VM + host |
| [`07CC`](src/game/scm_vm.cpp#L5981) | `SET_PLAYER_ENTER_CAR_BUTTON` | Done | Unverified | PORTABLE | VM |
| [`07D0`](src/game/scm_vm.cpp#L7693) | `GET_CURRENT_DAY_OF_WEEK` | Done | Unverified | PORTABLE | VM + host |
| [`07D6`](src/game/scm_vm.cpp#L5656) | `IS_INT_LVAR_EQUAL_TO_INT_VAR` | Done | Unverified | PORTABLE | VM |
| [`07D7`](src/game/scm_vm.cpp#L5662) | `IS_FLOAT_LVAR_EQUAL_TO_FLOAT_VAR` | Done | Unverified | PORTABLE | VM |
| [`07F3`](src/game/scm_vm.cpp#L11597) | `SET_CHECKPOINT_COORDS` | Done | Unverified | PORTABLE | VM + host |
| [`07F6`](src/game/scm_vm.cpp#L9857) | `GET_GROUP_SIZE` | Done | Unverified | PORTABLE | VM |
| [`07FB`](src/game/scm_vm.cpp#L9637) | `SWITCH_ENTRY_EXIT` | Done | Unverified | ADAPTER | VM + host |
| [`07FD`](src/game/scm_vm.cpp#L9853) | `DOES_GROUP_EXIST` | Done | Unverified | PORTABLE | VM |
| [`0800`](src/game/scm_vm.cpp#L6003) | `IS_2PLAYER_GAME_GOING_ON` | Done | Unverified | PORTABLE | VM |
| [`0801`](src/game/scm_vm.cpp#L12510) | `GET_CAMERA_FOV` | Done | Unverified | ADAPTER | VM + host |
| [`0811`](src/game/scm_vm.cpp#L8051) | `GET_CAR_CHAR_IS_USING` | Done | Unverified | ADAPTER | VM + host |
| [`081E`](src/game/scm_vm.cpp#L9664) | `IS_THIS_MODEL_A_BOAT` | Done | Unverified | PORTABLE | VM + host |
| [`0825`](src/game/scm_vm.cpp#L6597) | `SET_HELI_BLADES_FULL_SPEED` | Done | Unverified | ADAPTER | VM + host |
| [`0826`](src/game/scm_vm.cpp#L12151) | `DISPLAY_HUD` | Done | Unverified | PORTABLE | VM |
| [`082A`](src/game/scm_vm.cpp#L5982) | `SET_PLAYER_DUCK_BUTTON` | Done | Unverified | PORTABLE | VM |
| [`0835`](src/game/scm_vm.cpp#L7692) | `GET_CURRENT_DATE` | Done | Unverified | PORTABLE | VM + host |
| [`0837`](src/game/scm_vm.cpp#L10186) | `IS_OBJECT_PLAYING_ANIM` | Done | Unverified | PORTABLE | VM + host |
| [`0839`](src/game/scm_vm.cpp#L10187) | `GET_OBJECT_ANIM_CURRENT_TIME` | Done | Unverified | PORTABLE | VM + host |
| [`083A`](src/game/scm_vm.cpp#L10188) | `SET_OBJECT_ANIM_CURRENT_TIME` | Done | Unverified | PORTABLE | VM + host |
| [`083F`](src/game/scm_vm.cpp#L9187) | `GET_CAR_UPRIGHT_VALUE` | Done | Unverified | ADAPTER | VM + host |
| [`0844`](src/game/scm_vm.cpp#L5741) | `IS_VAR_TEXT_LABEL_EMPTY` | Done | Unverified | PORTABLE | VM |
| [`0845`](src/game/scm_vm.cpp#L5741) | `IS_LVAR_TEXT_LABEL_EMPTY` | Done | Unverified | PORTABLE | VM |
| [`0846`](src/game/scm_vm.cpp#L5741) | `IS_VAR_TEXT_LABEL16_EMPTY` | Done | Unverified | PORTABLE | VM |
| [`0847`](src/game/scm_vm.cpp#L5741) | `IS_LVAR_TEXT_LABEL16_EMPTY` | Done | Unverified | PORTABLE | VM |
| [`0851`](src/game/scm_vm.cpp#L8479) | `DAMAGE_CHAR` | Done | Unverified | PORTABLE | VM + host |
| [`0871`](src/game/scm_vm.cpp#L5493) | `SWITCH_START` | Done | Unverified | PORTABLE | VM |
| [`0872`](src/game/scm_vm.cpp#L5494) | `SWITCH_CONTINUED` | Done | Unverified | PORTABLE | VM |
| [`0873`](src/game/scm_vm.cpp#L9084) | `REMOVE_CAR_RECORDING` | Done | Unverified | ADAPTER | VM + host |
| [`0874`](src/game/scm_vm.cpp#L9505) | `SET_ZONE_POPULATION_RACE` | Done | Unverified | PORTABLE | VM + host |
| [`087C`](src/game/scm_vm.cpp#L11743) | `CLEAR_LOADED_SHOP` | Done | Unverified | PORTABLE | VM |
| [`0881`](src/game/scm_vm.cpp#L5983) | `SET_PLAYER_FIRE_BUTTON` | Done | Unverified | PORTABLE | VM |
| [`088E`](src/game/scm_vm.cpp#L9442) | `SET_TIME_ONE_DAY_FORWARD` | Done | Unverified | PORTABLE | VM + host |
| [`0898`](src/game/scm_vm.cpp#L10372) | `ENABLE_CRANE_CONTROLS` | Done | Unverified | ADAPTER | VM + host |
| [`089C`](src/game/scm_vm.cpp#L11009) | `ENABLE_CONVERSATION` | Done | Unverified | ADAPTER | VM + host |
| [`08A9`](src/game/scm_vm.cpp#L11915) | `STREAM_SCRIPT` | Done | Unverified | PORTABLE | VM + host |
| [`08AB`](src/game/scm_vm.cpp#L11921) | `HAS_STREAMED_SCRIPT_LOADED` | Done | Unverified | PORTABLE | VM |
| [`08B4`](src/game/scm_vm.cpp#L5669) | `IS_GLOBAL_VAR_BIT_SET_CONST` | Done | Unverified | PORTABLE | VM |
| [`08B5`](src/game/scm_vm.cpp#L5669) | `IS_GLOBAL_VAR_BIT_SET_VAR` | Done | Unverified | PORTABLE | VM |
| [`08B6`](src/game/scm_vm.cpp#L5669) | `IS_GLOBAL_VAR_BIT_SET_LVAR` | Done | Unverified | PORTABLE | VM |
| [`08B7`](src/game/scm_vm.cpp#L5670) | `IS_LOCAL_VAR_BIT_SET_CONST` | Done | Unverified | PORTABLE | VM |
| [`08B8`](src/game/scm_vm.cpp#L5670) | `IS_LOCAL_VAR_BIT_SET_VAR` | Done | Unverified | PORTABLE | VM |
| [`08B9`](src/game/scm_vm.cpp#L5670) | `IS_LOCAL_VAR_BIT_SET_LVAR` | Done | Unverified | PORTABLE | VM |
| [`08BA`](src/game/scm_vm.cpp#L5677) | `SET_GLOBAL_VAR_BIT_CONST` | Done | Unverified | PORTABLE | VM |
| [`08BB`](src/game/scm_vm.cpp#L5677) | `SET_GLOBAL_VAR_BIT_VAR` | Done | Unverified | PORTABLE | VM |
| [`08BC`](src/game/scm_vm.cpp#L5677) | `SET_GLOBAL_VAR_BIT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`08BD`](src/game/scm_vm.cpp#L5678) | `SET_LOCAL_VAR_BIT_CONST` | Done | Unverified | PORTABLE | VM |
| [`08BE`](src/game/scm_vm.cpp#L5678) | `SET_LOCAL_VAR_BIT_VAR` | Done | Unverified | PORTABLE | VM |
| [`08BF`](src/game/scm_vm.cpp#L5678) | `SET_LOCAL_VAR_BIT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`08C0`](src/game/scm_vm.cpp#L5685) | `CLEAR_GLOBAL_VAR_BIT_CONST` | Done | Unverified | PORTABLE | VM |
| [`08C1`](src/game/scm_vm.cpp#L5685) | `CLEAR_GLOBAL_VAR_BIT_VAR` | Done | Unverified | PORTABLE | VM |
| [`08C2`](src/game/scm_vm.cpp#L5685) | `CLEAR_GLOBAL_VAR_BIT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`08C3`](src/game/scm_vm.cpp#L5686) | `CLEAR_LOCAL_VAR_BIT_CONST` | Done | Unverified | PORTABLE | VM |
| [`08C4`](src/game/scm_vm.cpp#L5686) | `CLEAR_LOCAL_VAR_BIT_VAR` | Done | Unverified | PORTABLE | VM |
| [`08C5`](src/game/scm_vm.cpp#L5686) | `CLEAR_LOCAL_VAR_BIT_LVAR` | Done | Unverified | PORTABLE | VM |
| [`08C9`](src/game/scm_vm.cpp#L11724) | `REMOVE_PRICE_MODIFIER` | Done | Unverified | PORTABLE | VM |
| [`08D7`](src/game/scm_vm.cpp#L11833) | `GET_MENU_ITEM_SELECTED` | Done | Unverified | PORTABLE | VM + host |
| [`08D9`](src/game/scm_vm.cpp#L11878) | `ACTIVATE_MENU_ITEM` | Done | Unverified | PORTABLE | VM + host |
| [`08DA`](src/game/scm_vm.cpp#L11833) | `DELETE_MENU` | Done | Unverified | PORTABLE | VM + host |
| [`08DF`](src/game/scm_vm.cpp#L5410) | `SET_EXTRA_HOSPITAL_RESTART_POINT` | Done | Unverified | PORTABLE | VM |
| [`08E0`](src/game/scm_vm.cpp#L5411) | `SET_EXTRA_POLICE_STATION_RESTART_POINT` | Done | Unverified | PORTABLE | VM |
| [`08E3`](src/game/scm_vm.cpp#L9017) | `IS_OBJECT_IN_ANGLED_AREA_2D` | Done | Unverified | ADAPTER | VM + host |
| [`08E4`](src/game/scm_vm.cpp#L9017) | `IS_OBJECT_IN_ANGLED_AREA_3D` | Done | Unverified | ADAPTER | VM + host |
| [`08E7`](src/game/scm_vm.cpp#L9560) | `DISABLE_ALL_ENTRY_EXITS` | Done | Unverified | ADAPTER | VM + host |
| [`08E9`](src/game/scm_vm.cpp#L10253) | `SET_OBJECT_AS_STEALABLE` | Done | Unverified | ADAPTER | VM + host |
| [`08EC`](src/game/scm_vm.cpp#L8903) | `GET_VEHICLE_CLASS` | Done | Unverified | PORTABLE | VM + host |
| [`08ED`](src/game/scm_vm.cpp#L11016) | `CLEAR_CONVERSATION_FOR_CHAR` | Done | Unverified | ADAPTER | VM + host |
| [`08F9`](src/game/scm_vm.cpp#L5747) | `IS_VAR_TEXT_LABEL16_EQUAL_TO_TEXT_LABEL` | Done | Unverified | PORTABLE | VM |
| [`08FA`](src/game/scm_vm.cpp#L5747) | `IS_LVAR_TEXT_LABEL16_EQUAL_TO_TEXT_LABEL` | Done | Unverified | PORTABLE | VM |
| [`08FE`](src/game/scm_vm.cpp#L11378) | `IS_HELP_MESSAGE_BEING_DISPLAYED` | Done | Unverified | PORTABLE | VM |
| [`0900`](src/game/scm_vm.cpp#L10684) | `CLEAR_OBJECT_LAST_WEAPON_DAMAGE` | Done | Unverified | ADAPTER | VM + host |
| [`0901`](src/game/scm_vm.cpp#L5984) | `SET_PLAYER_JUMP_BUTTON` | Done | Unverified | PORTABLE | VM |
| [`090E`](src/game/scm_vm.cpp#L11878) | `SET_ACTIVE_MENU_ITEM` | Done | Unverified | PORTABLE | VM + host |
| [`090F`](src/game/scm_vm.cpp#L12094) | `MARK_STREAMED_SCRIPT_AS_NO_LONGER_NEEDED` | Done | Unverified | PORTABLE | VM + host |
| [`0910`](src/game/scm_vm.cpp#L12095) | `REMOVE_STREAMED_SCRIPT` | Done | Unverified | PORTABLE | VM + host |
| [`0913`](src/game/scm_vm.cpp#L12100) | `START_NEW_STREAMED_SCRIPT` | Done | Unverified | ADAPTER | VM + host |
| [`0915`](src/game/scm_vm.cpp#L7198) | `SET_WEATHER_TO_APPROPRIATE_TYPE_NOW` | Done | Done | SHARED | VM + host |
| [`0917`](src/game/scm_vm.cpp#L9918) | `SWITCH_AUDIO_ZONE` | Partial | Unverified | PARTIAL | VM + host |
| [`0918`](src/game/scm_vm.cpp#L10104) | `SET_CAR_ENGINE_ON` | Done | Unverified | PORTABLE | VM + host |
| [`0919`](src/game/scm_vm.cpp#L9399) | `SET_CAR_LIGHTS_ON` | Done | Unverified | PORTABLE | VM + host |
| [`0925`](src/game/scm_vm.cpp#L12486) | `CAMERA_RESET_NEW_SCRIPTABLES` | Done | Unverified | PORTABLE | VM |
| [`0926`](src/game/scm_vm.cpp#L12111) | `GET_NUMBER_OF_INSTANCES_OF_STREAMED_SCRIPT` | Done | Unverified | PORTABLE | VM |
| [`092B`](src/game/scm_vm.cpp#L9865) | `GET_GROUP_MEMBER` | Done | Unverified | PORTABLE | VM |
| [`092F`](src/game/scm_vm.cpp#L12489) | `CAMERA_PERSIST_TRACK` | Done | Unverified | PORTABLE | VM |
| [`0930`](src/game/scm_vm.cpp#L12490) | `CAMERA_PERSIST_POS` | Done | Unverified | PORTABLE | VM |
| [`0931`](src/game/scm_vm.cpp#L12491) | `CAMERA_PERSIST_FOV` | Done | Unverified | PORTABLE | VM |
| [`0933`](src/game/scm_vm.cpp#L12497) | `CAMERA_IS_VECTOR_MOVE_RUNNING` | Done | Unverified | PORTABLE | VM |
| [`0934`](src/game/scm_vm.cpp#L12498) | `CAMERA_IS_VECTOR_TRACK_RUNNING` | Done | Unverified | PORTABLE | VM |
| [`093A`](src/game/scm_vm.cpp#L9269) | `SET_GARAGE_RESPRAY_FREE` | Done | Unverified | ADAPTER | VM + host |
| [`0945`](src/game/scm_vm.cpp#L8434) | `GET_PLAYER_MAX_ARMOUR` | Done | Unverified | PORTABLE | VM + host |
| [`0949`](src/game/scm_vm.cpp#L11078) | `ATTACH_MISSION_AUDIO_TO_CHAR` | Done | Unverified | ADAPTER | VM + host |
| [`094A`](src/game/scm_vm.cpp#L11539) | `UPDATE_PICKUP_MONEY_PER_DAY` | Done | Unverified | PORTABLE | VM + host |
| [`094B`](src/game/scm_vm.cpp#L9545) | `GET_NAME_OF_ENTRY_EXIT_CHAR_USED` | Done | Unverified | ADAPTER | VM + host |
| [`0951`](src/game/scm_vm.cpp#L12339) | `CLEAR_SKIP` | Done | Unverified | PORTABLE | VM |
| [`0955`](src/game/scm_vm.cpp#L12609) | `STOP_BEAT_TRACK` | Done | Unverified | ADAPTER | VM + host |
| [`095B`](src/game/scm_vm.cpp#L11450) | `HAS_OBJECT_BEEN_UPROOTED` | Done | Unverified | ADAPTER | VM + host |
| [`0967`](src/game/scm_vm.cpp#L8319) | `START_CHAR_FACIAL_TALK` | Partial | Unverified | PARTIAL | VM + host |
| [`0968`](src/game/scm_vm.cpp#L8320) | `STOP_CHAR_FACIAL_TALK` | Partial | Unverified | PARTIAL | VM + host |
| [`0969`](src/game/scm_vm.cpp#L8904) | `IS_BIG_VEHICLE` | Done | Unverified | PORTABLE | VM + host |
| [`096D`](src/game/scm_vm.cpp#L10538) | `GET_CURRENT_CAR_MOD` | Done | Unverified | PORTABLE | VM + host |
| [`096E`](src/game/scm_vm.cpp#L8905) | `IS_CAR_LOW_RIDER` | Done | Unverified | PORTABLE | VM + host |
| [`096F`](src/game/scm_vm.cpp#L8906) | `IS_CAR_STREET_RACER` | Done | Unverified | PORTABLE | VM + host |
| [`0973`](src/game/scm_vm.cpp#L6257) | `DOES_SCRIPT_FIRE_EXIST` | Done | Unverified | PORTABLE | VM |
| [`0976`](src/game/scm_vm.cpp#L6342) | `KILL_FX_SYSTEM_NOW` | Done | Unverified | PORTABLE | VM |
| [`097C`](src/game/scm_vm.cpp#L11079) | `ATTACH_MISSION_AUDIO_TO_OBJECT` | Done | Unverified | ADAPTER | VM + host |
| [`097D`](src/game/scm_vm.cpp#L9329) | `GET_NUM_CAR_COLOURS` | Done | Unverified | ADAPTER | VM + host |
| [`098B`](src/game/scm_vm.cpp#L5702) | `STRING_CAT16` | Done | Unverified | PORTABLE | VM |
| [`098C`](src/game/scm_vm.cpp#L5703) | `STRING_CAT8` | Done | Unverified | PORTABLE | VM |
| [`0991`](src/game/scm_vm.cpp#L12612) | `PAUSE_CURRENT_BEAT_TRACK` | Done | Unverified | ADAPTER | VM + host |
| [`0992`](src/game/scm_vm.cpp#L5985) | `SET_PLAYER_CYCLE_WEAPON_BUTTON` | Done | Unverified | PORTABLE | VM |
| [`0995`](src/game/scm_vm.cpp#L7179) | `UNMARK_ALL_ROAD_NODES_AS_DONT_WANDER` | Done | Unverified | PORTABLE | VM |
| [`0998`](src/game/scm_vm.cpp#L11656) | `AWARD_PLAYER_MISSION_RESPECT` | Partial | Unverified | PARTIAL | VM + host |
| [`099D`](src/game/scm_vm.cpp#L7248) | `IS_NIGHT_VISION_ACTIVE` | Done | Unverified | PORTABLE | VM |
| [`099E`](src/game/scm_vm.cpp#L7607) | `SET_CREATE_RANDOM_COPS` | Done | Unverified | PORTABLE | VM |
| [`09A9`](src/game/scm_vm.cpp#L5302) | `GET_HASH_KEY` | Done | Unverified | PORTABLE | VM |
| [`09AC`](src/game/scm_vm.cpp#L12683) | `HIDE_ALL_FRONTEND_BLIPS` | Partial | Unverified | PARTIAL | VM + host |
| [`09AE`](src/game/scm_vm.cpp#L8821) | `IS_CHAR_IN_ANY_TRAIN` | Done | Unverified | ADAPTER | VM + host |
| [`09B0`](src/game/scm_vm.cpp#L6655) | `SET_VEHICLE_IS_CONSIDERED_BY_PLAYER` | Done | Unverified | ADAPTER | VM + host |
| [`09B3`](src/game/scm_vm.cpp#L9411) | `GET_CAR_DOOR_LOCK_STATUS` | Done | Unverified | PORTABLE | VM + host |
| [`09B9`](src/game/scm_vm.cpp#L12152) | `DISPLAY_CAR_NAMES` | Done | Unverified | PORTABLE | VM |
| [`09BA`](src/game/scm_vm.cpp#L12153) | `DISPLAY_ZONE_NAMES` | Done | Unverified | PORTABLE | VM |
| [`09BD`](src/game/scm_vm.cpp#L11363) | `SET_MINIGAME_IN_PROGRESS` | Done | Unverified | PORTABLE | VM |
| [`09BE`](src/game/scm_vm.cpp#L11372) | `IS_MINIGAME_IN_PROGRESS` | Done | Unverified | PORTABLE | VM |
| [`09C2`](src/game/scm_vm.cpp#L8389) | `FAIL_KILL_FRENZY` | Done | Unverified | PORTABLE | VM + host |
| [`09C8`](src/game/scm_vm.cpp#L11020) | `ARE_SUBTITLES_SWITCHED_ON` | Done | Unverified | PORTABLE | VM + host |
| [`09CC`](src/game/scm_vm.cpp#L9644) | `DOES_OBJECT_HAVE_THIS_MODEL` | Done | Unverified | ADAPTER | VM + host |
| [`09D0`](src/game/scm_vm.cpp#L9134) | `IS_VEHICLE_ON_ALL_WHEELS` | Partial | Done | PARTIAL | VM + host |
| [`09D1`](src/game/scm_vm.cpp#L9138) | `DOES_PICKUP_EXIST` | Done | Unverified | ADAPTER | VM + host |
| [`09DE`](src/game/scm_vm.cpp#L6390) | `IS_CHAR_GETTING_IN_TO_A_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`09E1`](src/game/scm_vm.cpp#L8898) | `GET_CAR_MODEL_VALUE` | Done | Unverified | ADAPTER | VM + host |
| [`09E3`](src/game/scm_vm.cpp#L7120) | `FIND_TRAIN_DIRECTION` | Done | Unverified | ADAPTER | VM + host |
| [`09E7`](src/game/scm_vm.cpp#L6391) | `IS_PLAYER_CONTROL_ON` | Done | Unverified | ADAPTER | VM + host |
| [`09E8`](src/game/scm_vm.cpp#L9536) | `GET_CHAR_AREA_VISIBLE` | Done | Unverified | PORTABLE | VM + host |
| [`09F0`](src/game/scm_vm.cpp#L7254) | `RESET_VEHICLE_CAMERA_TWEAK` | Done | Unverified | PORTABLE | VM |
| [`09FA`](src/game/scm_vm.cpp#L8959) | `HAS_GAME_JUST_RETURNED_FROM_FRONTEND` | Done | Unverified | PORTABLE | VM |
| [`09FB`](src/game/scm_vm.cpp#L7747) | `GET_CURRENT_LANGUAGE` | Done | Unverified | PORTABLE | VM + host |
| [`0A0C`](src/game/scm_vm.cpp#L8417) | `IS_PLAYER_USING_JETPACK` | Done | Unverified | ADAPTER | VM + host |
| [`0A0E`](src/game/scm_vm.cpp#L11350) | `CLEAR_THIS_PRINT_BIG_NOW` | Done | Unverified | ADAPTER | VM + host |
| [`0A0F`](src/game/scm_vm.cpp#L7748) | `HAS_LANGUAGE_CHANGED` | Done | Unverified | PORTABLE | VM + host |
| [`0A10`](src/game/scm_vm.cpp#L11675) | `INCREMENT_INT_STAT_NO_MESSAGE` | Done | Unverified | PORTABLE | VM + host |
| [`0A14`](src/game/scm_vm.cpp#L9305) | `SET_NO_RESPRAYS` | Done | Unverified | ADAPTER | VM + host |
| [`0A15`](src/game/scm_vm.cpp#L9324) | `HAS_CAR_BEEN_RESPRAYED` | Done | Unverified | ADAPTER | VM + host |
| [`0A16`](src/game/scm_vm.cpp#L11080) | `ATTACH_MISSION_AUDIO_TO_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`0A19`](src/game/scm_vm.cpp#L7821) | `SET_AREA_NAME` | Done | Unverified | PORTABLE | VM |
| [`0A1F`](src/game/scm_vm.cpp#L11691) | `INCREMENT_FLOAT_STAT_NO_MESSAGE` | Done | Unverified | PORTABLE | VM + host |
| [`0A29`](src/game/scm_vm.cpp#L6392) | `IS_PLAYER_CLIMBING` | Done | Unverified | ADAPTER | VM + host |
| [`0A2A`](src/game/scm_vm.cpp#L11339) | `IS_THIS_HELP_MESSAGE_BEING_DISPLAYED` | Done | Unverified | ADAPTER | VM + host |
| [`0A2B`](src/game/scm_vm.cpp#L8973) | `IS_WIDESCREEN_ON_IN_OPTIONS` | Partial | Unverified | PARTIAL | VM + host |
| [`0A32`](src/game/scm_vm.cpp#L6453) | `IS_CHAR_ATTACHED_TO_ANY_CAR` | Done | Unverified | ADAPTER | VM + host |
| [`0A33`](src/game/scm_vm.cpp#L6453) | `STORE_CAR_CHAR_IS_ATTACHED_TO_NO_SAVE` | Done | Unverified | ADAPTER | VM + host |
| [`0A36`](src/game/scm_vm.cpp#L12342) | `IS_SKIP_WAITING_FOR_SCRIPT_TO_FADE_IN` | Done | Unverified | PORTABLE | VM |
| [`0A37`](src/game/scm_vm.cpp#L9416) | `FORCE_ALL_VEHICLE_LIGHTS_OFF` | Done | Unverified | PORTABLE | VM |
| [`0A39`](src/game/scm_vm.cpp#L7251) | `GET_PLAYER_IN_CAR_CAMERA_MODE` | Done | Unverified | PORTABLE | VM |
| [`0A3B`](src/game/scm_vm.cpp#L8407) | `CLEAR_LAST_BUILDING_MODEL_SHOT_BY_PLAYER` | Done | Unverified | PORTABLE | VM + host |
| [`0A3F`](src/game/scm_vm.cpp#L5894) | `SET_SCRIPT_COOP_GAME` | Partial | Unverified | PARTIAL | VM |
| [`0A44`](src/game/scm_vm.cpp#L11364) | `DISPLAY_NON_MINIGAME_HELP_MESSAGES` | Done | Unverified | PORTABLE | VM |
| [`0A47`](src/game/scm_vm.cpp#L10991) | `FINISH_SETTING_UP_CONVERSATION_NO_SUBTITLES` | Done | Unverified | PORTABLE | VM |
| [`0A49`](src/game/scm_vm.cpp#L7713) | `IS_XBOX_VERSION` | Done | Unverified | PORTABLE | VM |
| [`0A4C`](src/game/scm_vm.cpp#L5299) | `IS_MOUSE_USING_VERTICAL_INVERSION` | Done | Unverified | PORTABLE | VM + host |
| [`0A4D`](src/game/scm_vm.cpp#L7715) | `IS_JAPANESE_VERSION` | Done | Unverified | PORTABLE | VM |
| [`0A4E`](src/game/scm_vm.cpp#L5269) | `DO_DEBUG_STUFF` | Done | Unverified | PORTABLE | VM |

## Stock no-ops

| Opcode | Command | PC | NDS/DSi |
|---|---|---|---|
| [`05B6`](src/game/scm_vm.cpp#L5695) | `SAVE_STRING_TO_DEBUG_FILE` | N/A | N/A |
| [`06CF`](src/game/scm_vm.cpp#L7811) | `DISPLAY_TIMER_BARS` | N/A | N/A |
| [`08AA`](src/game/scm_vm.cpp#L11916) | `STREAM_SCRIPT_INTERNAL` | N/A | N/A |
| [`0914`](src/game/scm_vm.cpp#L12108) | `REGISTER_STREAMED_SCRIPT_INTERNAL` | N/A | N/A |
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
| [`00C5`](src/game/scm_vm.cpp#L5310) | `RETURN_TRUE` | N/A | N/A |
| [`00C6`](src/game/scm_vm.cpp#L5313) | `RETURN_FALSE` | N/A | N/A |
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
| `0AF9` | `SAMP_SEND_CHAT_MESSAGE` | Done | Unverified | SAMPFUNCS |
| `0AFA` | `SAMP_IS_AVAILABLE` | Unverified | Unverified | SAMPFUNCS |
| `0AFB` | `SAMP_SEND_REQUEST_CLASS` | Unverified | Unverified | SAMPFUNCS |
| `0AFC` | `SAMP_SEND_SCM_EVENT` | Done | Unverified | SAMPFUNCS |
| `0AFD` | `SAMP_SET_SPECIAL_ACTION` | Done | Unverified | SAMPFUNCS |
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
| `0B2A` | `SAMP_GET_PLAYER_PING` | Done | Unverified | SAMPFUNCS |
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
| `0B39` | `SAMP_GET_SERVER_ADDRESS` | Done | Unverified | SAMPFUNCS |
| `0B3A` | `SAMP_GET_SERVER_NAME` | Done | Unverified | SAMPFUNCS |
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
| `0B47` | `SAMP_CLOSE_ACTIVE_DIALOG_WITH_BUTTON` | Done | Unverified | SAMPFUNCS |
| `0B48` | `SAMP_GET_ACTIVE_DIALOG_SELECTED_LIST_ITEM` | Done | Unverified | SAMPFUNCS |
| `0B49` | `SAMP_SELECT_ACTIVE_DIALOG_LIST_ITEM` | Done | Unverified | SAMPFUNCS |
| `0B4A` | `SAMP_GET_ACTIVE_DIALOG_EDITBOX_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B4B` | `SAMP_SET_ACTIVE_DIALOG_EDITBOX_TEXT` | Unverified | Unverified | SAMPFUNCS |
| `0B4C` | `SAMP_IS_DIALOG_ACTIVE` | Done | Unverified | SAMPFUNCS |
| `0B4D` | `SAMP_GET_DIALOG_STYLE` | Done | Unverified | SAMPFUNCS |
| `0B4E` | `SAMP_GET_DIALOG_ID` | Done | Unverified | SAMPFUNCS |
| `0B4F` | `SAMP_GET_GAMESTATE` | Unverified | Unverified | SAMPFUNCS |
| `0B50` | `SAMP_GET_OBJECT_BY_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B51` | `SAMP_GET_PICKUP_BY_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B52` | `SAMP_GET_OBJECT_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B53` | `SAMP_GET_PICKUP_ID` | Unverified | Unverified | SAMPFUNCS |
| `0B54` | `SAMP_GET_DIALOG_LIST_ITEMS_COUNT` | Done | Unverified | SAMPFUNCS |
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
| `0B61` | `SAMP_IS_MY_PLAYER_SPAWNED` | Done | Unverified | SAMPFUNCS |
| `0B62` | `SAMP_GET_PLAYER_SPECIAL_ACTION` | Done | Unverified | SAMPFUNCS |
| `0B63` | `SAMP_UNHOOK_LOCAL_CHAT_COMMAND` | Unverified | Unverified | SAMPFUNCS |
| `0B64` | `SAMP_IS_PLAYER_NPC` | Unverified | Unverified | SAMPFUNCS |
| `0B65` | `SAMP_GET_PLAYER_SCORE` | Done | Unverified | SAMPFUNCS |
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
| `0BCA` | `SAMP_SEND_CLICK_TEXTDRAW` | Done | Unverified | SAMPFUNCS |
| `0BCB` | `SAMP_SEND_GIVE_DAMAGE` | Unverified | Unverified | SAMPFUNCS |
| `0BCC` | `SAMP_SEND_TAKE_DAMAGE` | Unverified | Unverified | SAMPFUNCS |
| `0BCD` | `SAMP_SEND_EDIT_OBJECT` | Done | Unverified | SAMPFUNCS |
| `0BCE` | `SAMP_SEND_EDIT_ATTACHED_OBJECT` | Done | Unverified | SAMPFUNCS |
| `0BCF` | `SAMP_SEND_REQUEST_INTERIOR_CHANGE` | Unverified | Unverified | SAMPFUNCS |
| `0BD0` | `SAMP_SEND_REQUEST_SPAWN` | Done | Unverified | SAMPFUNCS |
| `0BD1` | `SAMP_SEND_PICKED_UP_PICKUP` | Unverified | Unverified | SAMPFUNCS |
| `0BD2` | `SAMP_SEND_MENU_SELECT_ROW` | Unverified | Unverified | SAMPFUNCS |
| `0BD3` | `SAMP_SEND_QUIT_MENU` | Unverified | Unverified | SAMPFUNCS |
| `0BD4` | `SAMP_SEND_CAR_DESTROYED` | Unverified | Unverified | SAMPFUNCS |
| `0BD5` | `SAMP_IS_SCOREBOARD_VISIBLE` | Done | Unverified | SAMPFUNCS |
| `0BD6` | `SAMP_SET_SCOREBOARD_VISIBILITY` | Done | Unverified | SAMPFUNCS |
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
