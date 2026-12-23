# open.mp multiplayer protocol inventory

**Supported servers are limited to open.mp.** Classic SA:MP servers are
unsupported. SA:MP names identify protocol features, reference clients and
compatibility tests. Package 26 tracks the known limitation.

Shared by Linux, PS Vita and 3DS. IDs are decimal. Each row represents one
wire ID, including aliases and both directions. RPCs and game packets have
separate namespaces. RakNet transport messages are outside these totals.

The baseline is [open.mp NetCode](https://github.com/openmultiplayer/open.mp/tree/3d20f3dc0e26917264cdc8585c65913e080a143c/Shared/NetCode)
at 3d20f3d plus legacy IDs 97, 98, 102, 130 and 161. The client targets
0.3.7 (4057) by default. The server browser also offers opt-in 0.3.DL (4062).
Direct Connect resolves DNS names to IPv4 for queries and joins. Chat
and dialogs share the browser's CP1250, CP1251 or CP1252 setting.
Private server extensions and undocumented IDs may appear in runtime logs.

RX means server to client. TX means client to server. **Yes** records a code
path, **Missing** an absent path and **-** an inapplicable direction.
**Handled** indicates dispatch coverage. It does not certify exact behaviour.
**Partial** flags known limitations. **Open** has no implemented direction.
**Separate** covers other protocol variants and bot connections.

Run `python3 tools/multiplayer/check_samp.py` after editing rows or handlers.
Pass `--netcode ../open.mp/Shared/NetCode` to compare against a local checkout.
Use `--write` to refresh counts and the diagnostic receive mask.

## Client parity checklist

Compare shared Linux, PS Vita and 3DS behaviour with the reconstructed
0.3.DL client in [SampSourceClone](third_party/SampSourceClone) at
`15b8f4c`. Record version differences separately for 0.3.7.
**Client parity** tracks comparison with this reference. **Pending** means
unchecked, **Partial** means a known difference or incomplete comparison,
and **Verified** requires matching behaviour in the tested scenarios.

### Very high priority

- [x] **1. Player movement and interpolation** — Compared packet 207 with `CRemotePlayer::UpdateOnfoot`, `UpdateOnfootSpeedAndPosition` and `UpdateOnfootRotation` in [remoteplayer.cpp](third_party/SampSourceClone/src/client/net/remoteplayer.cpp). RPC 86 still controls explicit animations. Related SCM commands are `0393`, `0611`–`0614` and `061A`. Opcode coverage is unchanged.
  - Linux tests cover walk, run and sprint at 2.6, 4.5 and 7.4 m/s, jump phases, corrections and packet loss. Two clients checked gait transitions with and without `UsePlayerPedAnims`. Vita and 3DS share the implementation and were build-tested only.
  - Packet 207 remains **Partial**. See package 11 for quaternion interpolation and position correction. The speeds above are local test inputs. A timed comparison with the Windows client is still open.
- [x] **2. Vehicle physics and sync** — Compared packets 200, 211, 209 and 210 with `CRemotePlayer::UpdateIncar`, `UpdateIncarSpeedAndPosition`, `UpdatePassenger`, `UpdateUnoccupied` and `UpdateTrailer` in [remoteplayer.cpp](third_party/SampSourceClone/src/client/net/remoteplayer.cpp).
  - RPCs 148 and 149 control hitch links. Related SCM commands include `0431`, `0432`, `046C`, `0676`, `0893`, `07AB` and `07AC`. Opcode coverage is unchanged.
  - Linux tests cover per-axis limits, reordered ownership changes and deferred hitches. Two-client open.mp tests cover all four seats, contested entry, carjacking, impacts, trailers and motorcycle falls. Vita and 3DS were build-tested only.
  - Client parity remains **Partial**. The shared client smooths residual errors and bridges aligned motion during packet loss. The reference adjusts GTA physics velocity. Trailer fallback uses our hitch solver.
- [x] **3. Weapons, hits and lag compensation** — Compared `CRemotePlayer::UpdateAim` and `UpdateBullet` with packets 203 and 206, and `CLocalPlayer::SendGiveDamage` and `SendTakeDamage` with RPC 115. Related SCM queries include `031D` and `051A`. Opcode coverage is unchanged.
  - Mode 0 uses current aim and fire controls without BulletSync. Modes 1 and 2 use local and world offsets respectively. The Linux test is documented in [the multiplayer guide](tools/multiplayer/README.md).
  - Both Linux clients confirmed all three InitGame modes. Vita and 3DS were build-tested only.
  - **Partial** covers differences in shot timing, native weapon simulation and fallback hit geometry. Mode 0 cannot recover an exact muzzle ray from camera-only senders. Moving targets can yield different GIVE and TAKE reports. See package 10 for mode 0 vehicle hits.

### High priority

- [x] **4. Animations and special actions** — Compared RPCs 86–88 and packet 207 with `ScrApplyAnimation`, `ScrClearAnimations`, `CLocalPlayer::SetSpecialAction`, `GetSpecialAction` and `CRemotePlayer::ProcessSpecialAction`.
  - The Linux avatar test checks blended leg poses on two rigs and 24 movement and action states with a network observer. Vita and 3DS were build-tested only.
  - Related SCM animation commands include `0605`, `0611`, `0613` and `0812`. SAMPFUNCS `0AFD` and `0B62` share the action state. Opcode coverage is unchanged.
  - **Partial** covers the remaining differences in blend timing, prop placement and skeletal constraints. The reconstructed client does not start the sitting action through RPC 88. Our client retains that extension.
- [x] **5. Objects and platforms** — Compared RPCs 45, 46, 99 and 122 with `ScrSetObjectPosition`, `ScrSetObjectRotation`, `ScrMoveObject`, `ScrStopObject` and `CObject::Move/Process/Stop`. Compared packet 207 with `CLocalPlayer::ApplySurfingPhysics` and `CRemotePlayer::ApplySurfingMatrix`.
  - Riders send their centre in the support's local basis. The receiver applies the current object or vehicle transform. The local walker tracks foot contact separately. Network objects share the rotation basis of SCM `0453`. Related commands include `034D`, `034E`, `0464` and `06A7`. Opcode coverage is unchanged.
  - RPC 99 follows the reference client's shortest quaternion arc to a Z-X-Y target. Any angle at or below -999 disables the whole turn. **Partial** remains for timing. We use receive time across ordered gaps and the reference stops the current simulation pose on dispatch. RPC 122 has no authoritative pose. Servers can send RPCs 45 and 46 after stopping to remove latency drift.
  - Linux checks cover reordered moves and corrections, a tilted platform, two-client rotation and detachment (`--platform`), stopped collision geometry (`--world`) and vehicle deck contact (`PC_TEST_RULES` with `PC_TEST_SURF`). Vita and 3DS are build-only targets for these checks.
- [x] **6. TextDraws, dialogs and chat** — Compared RPCs 61–62, 83, 93, 101, 105 and 134–135 with `CDialog::Close`, `CTextDrawPool::Draw`, `CTextDrawSelection::UpdateHovered/MsgProc`, `CChat::AddChatMessage` and `ChatStripColorTags`. No game sync packet is required.
  - The Linux `--interface` fixture shows two overlapping labels in reverse ID order, checks a tablist response and an edited input, and waits for mouse release before accepting RPC 83. Chat tests cover CP1250, CP1251, CP1252 and player colours. Existing SAMPFUNCS commands `0AF9`, `0B47`–`0B49` and `0BCA` keep their existing handlers.
  - **Partial** covers font metrics, wrapping, hover highlighting and platform input. The response now includes the current draft on cancellation when available. Native IME cancellation still depends on the platform supplying the draft. Vita uses the native IME and 3DS uses touch input with D-pad cursor movement. Both handhelds are build-tested only.
- [x] **7. Camera and spectating** — Compared RPCs 81, 82, 124, 126, 127, 157, 158 and 162 and packet 212 with `CLocalPlayer::ToggleSpectating`, `SpectatePlayer`, `SpectateVehicle`, `ProcessSpectating`, `ScrInterpolateCamera` and `CCamera::SetMoveVector/SetTrackVector`.
  - The Linux `--watch` test uses two clients and a temporary open.mp server. It covers player and vehicle cameras, input with local controls locked, a simulated vehicle stream gap, simultaneous eye and target movement, and release through RPC 52. Unit tests cover clock wrap and a watched passenger in a deferred vehicle.
  - **Partial** covers the custom follow rig, stream-gap recovery and sync timing. The reference needs an available target. We retain the last view during temporary stream loss and allow a pending target to appear. Vita and 3DS are build-tested only.
  - Related SCM commands include `0158`, `0159`, `015A`, `0160`, `0920` and `0936`. Native packet 212 uses sampled controls. The separate SAMPFUNCS raw payload pointer command `0BC7` remains unverified. Opcode coverage is unchanged.
- [x] **8. Streaming and entity pools** — Compared `CObjectPool::Create/Delete`, `CVehiclePool::Create/Delete` and `CPlayerPool::Delete` with RPCs 32, 44, 47, 81, 138 and 163–165. Packet 207 carries rider bindings. Related SCM commands include `0107`, `0108`, `0681` and `069A`. Opcode coverage is unchanged.
  - Linux tests cover 200 peers, 700 vehicles, 2000 objects and 32000 material overrides, nested priority, cycle recovery, camera detachment and queued rider cleanup. Local open.mp runs checked 1000 objects across world changes, spectator transitions and collision updates. Vita and 3DS were build-tested only.
  - **Partial** remains for bounded active pools. The shared client ranks attachments by their root and promotes camera, editor and surf dependencies. Deep chains are limited to 32 objects. The reference uses different pool sizes and allocation rules.
- [x] **9. 0.3.DL models and textures** — Compared RPCs 48, 84, 153, 179 and 181–185 with `CCustomModels::MarkResourceRequests/RefreshCachedResources/LoadObjectEntry`, `CObjectPool::Create` and `CObject::SetMaterial`. No new game packet or SCM opcode is required. Related SCM commands are `0247`–`0249`, `038B` and `06BD`.
  - Skins are global. Simple models follow the selected world and time window. Verified DFF and TXD files can serve multiple records. The renderer selects NoModelFile (18631) for rejected objects where available. Missing material names retain the mesh texture.
  - Linux open.mp tests cover world 0 → 7 → 0, cache reuse, stock and custom materials, malformed meshes, textures and collision data. Loopback HTTPS tests cover redirects, trust failures and CRC validation. Vita and 3DS were build-tested only.
  - **Partial** remains for serial transfers, platform mesh budgets and packs without the placeholder. Base collision remains available if custom collision fails. Standard 0.3.7 does not negotiate this artwork channel.

- [x] **10. Vehicle hits without lag compensation** — Mode 0 traces remote fire against the current vehicle and occupant poses. The closest eligible hit wins. Vehicle health and tyre updates share the packet 206 damage path with modes 1 and 2. Empty vehicles remain shooter-managed.
  - Reference points are `CRemotePlayer::UpdateAim` (203), `CRemotePlayer::UpdateBullet` (206) and `CLocalPlayer::ProcessVehicleDamage`. Driver sync (200) carries vehicle HP and RPC 106 carries changed tyre bits.
  - Existing SCM hooks cover tyre state and protection (`0496`, `04FE`, `053F`) and damage attribution (`031E`, `051C`). Opcode coverage is unchanged.
  - Two Linux clients on open.mp agreed on 992 HP and one burst front tyre in modes 0, 1 and 2. The server received one tyre update per run, with zero BulletSync callbacks in mode 0 and two in each other mode.
  - **Partial** remains for camera-only aim, network timing and approximate body and window geometry.

- [x] **11. On-foot rotation, correction and moving supports** — Packet 207 now retains all three rotation axes. Compared `CRemotePlayer::UpdateOnfootRotation`, `UpdateOnfootSpeedAndPosition` and `ApplySurfingMatrix`. The avatar and spectator camera resolve the same support transform. Related SCM animation commands remain as listed in package 1.
  - Regression checks cover compressed nonzero XYZ, frame subdivision, heading wrap, support rotation, position correction and 42 latency and loss scenarios.
  - Linux open.mp checks passed for skin-specific and player gaits, rotating platform contact and spectator modes.
  - **Partial** remains for timing and motion. We normalize SLERP to 30 Hz, ease stationary-axis errors over the packet interval and retain adaptive timing for running and packet loss. The reference adjusts GTA physics velocity directly.

- [x] **12. Outgoing movement and aim timing** — Compared RPC 139 and packets 200, 203, 207 and 211 with `CLocalPlayer::Process`, `NeedsToSendOnfootData`, `NeedsToSendIncarData`, `HasDataChanged` and `CGame::CountUsedPlayerSlots` in the 0.3.DL reference.
  - Both movement rates count streamed peers independently of their server IDs. LAN uses 15 ms. On-foot and driver control changes send immediately. Passengers retain the vehicle interval. The reference maps wire lag mode 0 to internal mode 2 for aim timing.
  - **Partial** covers intentional differences. The reference defines the driver input comparison but its main loop only checks the timer. We also keep independent movement and aim refresh clocks, preserve fire repeats and use the shared streamed peer pool instead of GTA ped allocations.
  - Linux regression tests cover low and high server IDs, deferred peers, input changes, idle refreshes, passengers and all three lag modes. Two Linux clients on local open.mp verified gait transitions and agreed on 992 HP and one burst tyre in lag modes 0, 1 and 2. Other platforms were build-tested only.
  - Native packet scheduling does not implement the raw SAMPFUNCS commands `0BC0` through `0BC3`. Their status in [TODO_OPCODES.md](TODO_OPCODES.md) remains unverified.

- [x] **13. World boundaries** — Compared RPC 17 with `CLocalPlayer::ProcessWorldBoundaries`, `ProcessVehicleWorldBoundaries` and `CEntity::EnforceWorldBoundries`. Existing packets 207 and 200 report the resulting motion. RPCs 65, 118 and 156 retain their interior handling.
  - Moving across an exterior edge reverses the normal velocity to 10 m/s inward and sets 5 m/s upward. The local player switches to fists through the existing `01B9` host and uses the same launch path as `083C`. No new SCM coverage. The warning uses GameText style 5 for one second.
  - Linux open.mp tests passed with `mp_streaming.py --physics` and `--interiors`. They cover the four edges, stationary correction, retained ammunition, warning expiry, driver rebound and interior transitions. Other targets were build-tested only.
  - **Partial** reflects two differences. The local solver clamps positions to the area before applying the impulse, including stationary teleports. It handles simultaneous X and Y crossings together while the reference checks X first.

- [x] **14. Vehicle entry and seat ownership** — Compared `CLocalPlayer::ProcessPassengerEntry` and `CRemotePlayer::EnterVehicle`, `ExitVehicle` and `ChangeState` with RPCs 26 and 154 and packets 200, 207 and 211.
  - Passenger input checks an eight-metre radius, routes to the passenger door and puts away weapon 46 via the existing `01B9` gear path. The vehicle tasks share the hosts used by `05CA`, `05CB` and `05CD`. Server placement and removal (70/71) remain separate. No new SCM coverage.
  - Linux packet tests passed with standard and low-end pools, including deferred reservations and reordered seat updates. Two-client open.mp tests passed for seat contention, takeover, resistance and manual motorcycle boarding with jitter and packet loss. All eight targets built. Runtime tests were Linux-only.
  - **Partial** — We select the nearest reachable vehicle with a free seat. The reference requests the nearest vehicle and leaves access to the game. A successful takeover shows the same one-second style 5 message. Our owner validates the pullout and plays the fall instead of warping the driver upward on a remote state change.

- [x] **15. Server placement, exit, teleports and control** — Compared `CPed::PutIntoVehicle`, `ExitVehicle`, `SetControllable` and the position and velocity handlers in `scriptrpc.cpp`. The related SCM commands are `036A`, `0430`, `05CD`, `01B4`, `04D7`, `02CE`, `083C` and `07DB`. No new VM handlers.
  - RPC 70 supersedes pending removal and position changes. RPC 71 keeps the seat until the exit task releases the player. Teleports clear surfing and old velocity requests. Freezing stops on-foot motion and queued input without freezing the vehicle.
  - Linux packet tests passed with both pool sizes. Local open.mp fixtures covered physics, interiors, seat contention, carjacking and motorcycles. All eight targets built. Runtime tests were Linux-only.
  - **Partial** — The local collision solver chooses the exit and falls back to the roof if both doors are blocked. Vehicle velocity stays driver-owned. The client bounds velocity components and ignores player impulses while frozen. The reference uses GTA's physics and native task timing.

- [x] **16. Weapons, ammo and aiming** — Compared `CLocalPlayer::UpdateWeapons`, `CLocalPlayer::Process`, `CPed::GiveWeapon` and the weapon RPC handlers. Existing SCM paths include `048F`, `0555`, `01B2`, `017B` and `01B9`. No new VM handlers.
  - The session clears camera and manual aim reports independently on stream-out, player quit and replacement. Tests cover ID reuse, identical IDs across pools, rejected replacements and duplicate removals.
  - Weapon grants select melee weapons too. Packet 204 sends slot changes and independent manual aim targets. Packet 205 repeats the current balance and drunk level after more than one second.
  - Linux packet tests passed with both pool sizes. Two-client open.mp tests confirmed that looking alone leaves the weapon target empty, then checked actor, player and cleared targets with camera reporting disabled. Vehicle hits passed in lag modes 0, 1 and 2. All eight targets built. Runtime tests were Linux-only.
  - **Partial** — Target selection uses our collision and aim ray. The local open.mp player camera getter reads the weapon target. RPC 168 still carries the camera player separately.

- [x] **17. Death, respawn and class selection** — Compared `CLocalPlayer::Process`, `PrepareForClassSelection`, `ToggleSpectating`, `WastedNotification` and `ScrWorldPlayerDeath`. Related SCM commands are `0118`, `0223`, `0226` and `035F`. No new VM handlers.
  - After death the client reuses its approved class via RPC 52. F4, jump while dead or RPC 74 routes the next life through class selection. RPC 129 can deny a request or force a spawn. Spectator mode waits for the server and packet 212 carries actual input.
  - Linux open.mp tests cover six deaths, seven spawns, a denied request, changed spawn data and two-client spectating. Gun Game credited three pistol kills and advanced the shooter to weapon 23.
  - **Partial** — The local animation cursor and ground contact stand in for GTA ped states 54 and 55. A 2500 ms fallback limits the wait before the three-second hold. Death notices use text for weapon IDs. Live tests ran on Linux only.

- [x] **18. Checkpoints, map icons and pickups** — Compared `CGame::ProcessCheckpoints`, `CreateRacingCheckpoint`, `CNetGame::CreateMapIcon` and `CPickupPool::SendNotification`. Reviewed SCM `00FE`, `0213`, `032B`, `06D5`, `06D6`, `07F3` and `0996`.
  - Normal and race gates coexist. Race types 0–8 use separate visuals and the direction uses all three coordinates. Map icon slots support replacement and removal. Ordinary pickup notifications have a 15-update cooldown. Scripted type 1 stays visible and repeats after three seconds. Type 14 requires a vehicle.
  - Linux open.mp tests covered all race types, icon removal, four server rewards and contact without a reward. Offline tests exercised all 32 script handles and rejected stale deletion. Packet tests passed with both pool sizes.
  - **Partial** — Procedural geometry and time-based ring motion approximate the original assets and physics. Pickup detection uses swept proximity and server ownership. Special offline pickup behaviours remain incomplete.

- [x] **19. Player radar and nameplates** — Compared `CNetGame::Packet_MarkersSync`, `CRemotePlayer::SetMarkerPosition`, `SetMarkerState`, `Process`, `ScrSetPlayerTeam` and `ScrSetPlayerColor`. Reviewed RPCs 69, 72, 80, 137–139 and packet 208. SCM 0187, 0164 and 0165 already handle script blips. Network markers keep separate ownership.
  - Global radar uses the live peer position when streamed and the latest signed marker coordinates otherwise. Omitted IDs keep their state. Hidden markers and zero alpha override the position. Disconnect clears pending and active driver references.
  - Two Linux clients on open.mp verified independent tag and marker controls, team colour, a pause in movement updates and recovery. The AFK label indicates missing movement sync, which can also occur during network loss.
  - **Partial** — Text replaces the original pause icon. Nameplate layout, overlap suppression and map collision visibility depend on the local renderer. The vehicle status timer uses the shared speed estimate.

- [x] **20. Vehicle damage and wrecks** — Compared `CLocalPlayer::ProcessVehicleDamage`, `CVehiclePool::Process`, `SendDestroyNotification` and open.mp `Vehicle::repair`. Reviewed RPCs 106, 136, 147, 164 and 165 and sync packets 200 and 209.
  - The driver captures the initial damage state and sends changes once. Full health followed by an empty damage mask repairs the car across frame boundaries. A former driver can report a wreck after exiting. Passengers and uninvolved observers cannot. Wrecks expire after 15 seconds unless repaired or replaced.
  - Linux transport tests cover damage changes, repair, ID reuse and expiry. The open.mp visibility fixture checks an observer explosion, repair, entry, exit and a second fire with one server callback. The offline test covers SCM 0119, 0185, 020B, 0224 and 0227.
  - **Partial** — The active driver can report destruction before leaving the seat. Vehicle submersion uses the local collision and water model. Damage visuals depend on the available models.

- [x] **21. Server vehicle corrections and per-player controls** — Compared `ScrSetVehiclePosition`, `ScrSetVehicleZAngle`, `CVehiclePool::AssignSpecialParams`, `ScrSetVehicleVelocity` and `ScrDisableVehicleCollisions` with open.mp.
  - RPC 159 retains orientation and RPC 160 uses the same heading change as SCM 0175. Both retain seat ownership and the trailer link. Driver, loose vehicle and trailer packets (200, 209, 210) respect the correction sequence across wraparound.
  - Linux packet tests cover stale motion, seated passengers, trailer updates, malformed velocity commands and the legacy 161 marker latch. The two-client open.mp test (`mp_streaming.py --physics`) covers driver placement, rotation, RPC 91 impulses and RPC 167 collision filtering. open.mp sends per-player locks and markers through 24. Legacy 161 only raises the objective and always applies the lock through the SCM 020A access state.
  - **Partial** — The local solver bounds angular rates.

- [x] **22. Multiplayer trains** — RPC 159 shares SCM 07C7 track projection for models 449, 537 and 538. Packet 200 carries signed speed along the track. Remote trains follow the ten-metre horizontal correction threshold in `CRemotePlayer::UpdateTrain`.
  - Freight and Streak create three owned coaches using the consecutive IDs reserved by open.mp. Tram uses a single vehicle. Explicit stream-in takes precedence over an inferred coach.
  - Linux packet tests cover ID reservation, reuse and removal for all three models. The two-client open.mp test (`mp_streaming.py --physics`) checks Streak placement, three coach gaps and signed speed in both directions. Freight and Tram still need live driving checks.
  - Local acceleration and braking use the port's train controller. Missing track files fall back to ordinary vehicle positioning.

- [x] **23. Server actors and open.mp NPCs** — Compared CActorPool::Create, CActor::PerformAnimation and CActor::SetHealth with the actor RPCs in open.mp.
  - Actors use 0446 independently of 02AB. RPC 173 runs as 0812 for task queries (062E). RPC 174 and death end the task. Restoring health resets the pose and hit samples. The server owns health and receives damage through RPC 177.
  - Player NPCs use RPC 137 and the remote player pool. A new RPC 32 invalidates the previous avatar even when the ID and skin match.
  - Linux `mp_streaming.py --actors` exercises a static actor and a walking open.mp NPC. It checks movement, protection, damage callbacks, death, revival, virtual world changes and removal. Animation blending and death visuals remain renderer-specific.

- [x] **24. Interiors, virtual worlds and building removal** — Compared ScrSetPlayerInterior, ScrLinkVehicleToInterior and GameRemoveBuildingsInRange with open.mp.
  - RPCs 156 and 118 set and report the current area once per change. RPC 65 follows the area visibility rule used by SCM 0840, including shared area 13. SCM 04BB, 077E, 0860 and 09E8 retain their existing coverage.
  - Legacy servers control virtual worlds through stream changes. DL RPC 48 also supplies a world ID. RPC 43 persists across both kinds of transition and applies before spawn. The client extends storage to 8192 distinct model and centre pairs. LOD models need their own removal when using specific model IDs.
  - Linux packet tests cover repeated spheres, boundary distance, storage growth, reset and train relinking. The open.mp test (`mp_streaming.py --interiors`) checks class selection, callbacks, shared vehicles, world-specific actors and cars, road collision and disconnect.

### Follow-up packages 25–44

The 2026-12-22 review compared the local open.mp and SampSourceClone
revisions listed above. These counts track client parity in the inventories
below. Pending entries still need comparison and may already work.

| Inventory | Verified | Partial | Pending | Total |
|---|---:|---:|---:|---:|
| RPCs | 48 | 76 | 34 | 158 |
| Game packets | 2 | 9 | 1 | 12 |

The dispatcher handles 156 RPCs and all 12 game packets. RPC 103
(`ClientCheck`) covers types 2 and 72 with limits on native physics flags.
Types 5, 69, 70 and 71 depend on Windows process or original runtime data
that native builds lack. RPC 54 (`NPCConnect`) belongs to bot clients.

#### Very high priority

- [x] **25. Additional 0.3.DL RPCs** — The [reference checker](tools/multiplayer/check_samp.py) compares the registrations in [scriptrpc.cpp](third_party/SampSourceClone/src/client/net/scriptrpc.cpp) and [netrpc.cpp](third_party/SampSourceClone/src/client/net/netrpc.cpp) with the two RPC inventories. The seven additional IDs stay outside the open.mp totals.
  - [x] **169** — Disable camera collision for active and queued objects. An ID replacement uses the new object's flag.
  - [x] **180** — Follow `CCustomModels::Initialize` and `DeleteRecord(0)`. Preserve unrelated records, transfers and virtual world selection.
  - [x] **151** — Remove a weapon drop by owner like RPC 97. A normal pickup with the same number survives.
  - [x] **92** — Apply the SCM `052C` strength without changing RPC 35 statistics. The camera effect remains renderer-specific.
  - [x] **150** — Share SCM `03FD` steering delay with an independent online history.
  - [x] **64 and 125** — Consume isolated messages without changing gameplay. The reference reads a 16-bit ID for 64 and ignores 125.
  - Linux packet tests cover synthetic frames for all seven IDs, malformed payloads, editor cancellation, queue promotion and the 0.3.7 boundary. The open.mp streaming and interior fixtures passed. They do not emit all seven IDs.
  - The Linux host tests cover the steering delay and camera strength. Other targets were build-tested only. See [TODO_OPCODES.md](TODO_OPCODES.md) for the separate platform ratings.
- [ ] **26. Classic SA:MP joins** — Both classic Linux builds still stop during authentication.
  - [x] [Recheck 0.3.7 R2-1 and R2-2-1](tools/multiplayer/README.md#server-compatibility-check) on 2026-12-23. Both passed info, version and player-list queries. Neither reached the server join callback, spawn or dialog 31.
  - [ ] Confirm a supported classic authentication path. The client reports `UNSUPPORTED SERVER AUTH` at packet 12. Repeat the check before claiming classic server support.
- [x] **27. open.mp connection variants** — [Linux matrix](tools/multiplayer/README.md#openmp-connection-variants) covers both protocols on six open.mp 1.6.7.3218 configurations. Eleven reached spawn and dialog 31. With artwork enabled and 0.3.7 disabled the classic join received a version rejection. The browser shows advisory rules without enabling downloads. The optional encryption setting accepts legacy clients.
  - [x] **Required open.mp receive encryption** — Four additional tests cover 4057 and 4062 with the server setting on and off. Both encrypted joins reached dialog 31 with server confirmation. Both incompatible joins stopped before login. The saved option applies to incoming gameplay packets only. Client sends and browser queries are unchanged.
- [x] **28. Vehicle synchronization** — [Two-client Linux tests](tools/multiplayer/README.md#vehicle-sync-demo) compare packets 200, 209, 210 and 211 with open.mp. The relay delays traffic to the observer and optionally drops every seventeenth datagram.
  - A stationary seat change previously disappeared when its only packet was lost. Manual entries and switches now confirm the current seat for up to two more vehicle intervals. The four-seat test uses SCM 0676 and checks the hitch through 07AB. Both commands already have PC coverage.
  - Exit and takeover boundaries discard delayed seat, loose vehicle and trailer updates. The motorcycle passenger can still detect the first impact after a driver exit. Driver prediction drops inferred spin on abrupt changes of velocity.
  - The loss run observed all seats, entry and exit, loose motion and trailer motion with 25 of 429 datagrams dropped. The parked vehicle ended at 949 HP on both clients with a 0.001 m separation. These comparisons cover the local fixture. Prediction thresholds and the extra seat confirmations are client-side choices, with no frame-by-frame claim for the Windows client.
- [x] **29. Combat and lag compensation** — Compared packets 203, 204 and 206 with the reference layouts and tested all three open.mp lag modes with two Linux clients.
  - Aim survives an overtaking movement packet. Reload start and finish send immediately. A delayed bullet within 16 serials and 150 ms can hit once without restarting recoil. Packet tests cover rollover, duplicate hits, seated targets and passenger fire.
  - Weapon slots and target IDs get one current-state repeat after 200 ms of quiet. The live target test checked player, actor and cleared IDs. The repeat and reorder windows are client policies.
  - Standing, moving, crouching and jumping tests recorded four GIVE and four TAKE reports in modes 1 and 2, including separate runs with 16/273 and 17/300 datagrams dropped. Mode 0 used local rays without BulletSync and recorded three TAKE reports for four GIVE reports. Both clients ended the vehicle tests at 992 HP with one flat tyre in each mode. Recoil timing was checked in packet tests, without frame-by-frame comparison to the Windows client.

#### High priority

- [x] **30. Movement and special actions** — RPCs 86–88 and packet 207. Interrupted transitions retain the previous pose, moving legs and visual XY offset. Entry and exit clips follow their own clock. Holding an item preserves the walking cycle and item switches reject mismatched gestures.
  - The [avatar fixture](tools/multiplayer/README.md#avatar-actions) checks both skins, locked and visual movement, cancellation, both landing clips, phone interruption, drinks and smoking. The two-client gait runs checked six SWAT and seven player stride transitions. Existing SCM 0611 and 0613 check clip identity and playback progress.
  - Checked the four hand offsets against CPed::GiveStuff in SampSourceClone. The tests compare sampled poses and playback state. A frame-by-frame visual comparison to a recorded Windows client remains open.
- [ ] **31. Large server streaming** — Keep the existing active limits until handheld measurements are available.
  - [x] Stress 200 players, 700 vehicles, 2,000 objects and 2,000 accessories simultaneously with alternating camera targets. Preserve live pointers, FIFO order and ID lookup while freeing unused overflow pages. [Linux crowd checks](tools/multiplayer/README.md#synthetic-crowd-checks) reclaimed 806,528 bytes with one object still queued. Linux runs using the Vita and 3DS capacity constants reclaimed 903,296 and 919,424 bytes respectively. These figures use host data layouts.
  - [x] Test live open.mp streaming and spectator changes on Linux. The 1,000-object map queued 232 objects, promoted the destination and cleared the materials after a world change.
  - [x] Add optional [frame time and memory recording](tools/multiplayer/README.md#handheld-streaming-measurements) to both handheld builds.
  - [ ] Record a populated and a quiet area on physical Vita and 3DS hardware. Compare peak memory and frame intervals before changing capacities.
- [x] **32. Multiplayer UI** — [Linux UI checks](tools/multiplayer/README.md#dialog-and-textdraw-test) cover six desktop and handheld sizes. Check list headers, row selection, overlapping TextDraws, chat line spacing and death feed widths. Six open.mp death and respawn cases verify notice delivery.
  - [ ] Compare actual handheld rendering with Windows captures. The local font atlases and text causes still differ from the reference weapon sprites and fonts.
- [x] **33. Dynamic objects** — [Linux object checks](tools/multiplayer/README.md#attachment-order-and-object-editing) cover RPCs 44–47, 75, 84, 99, 113 and 122. Compared CObject::Move, CObject::Stop and CObject::UpdateAttachedObjectRotation with the shared object path. Ordered packet tests preserve materials and the stop pose across editing and delayed delivery. Live open.mp checks cover both attachment orders, collision, 1000 objects and [two-client platform riding](tools/multiplayer/README.md#object-surfing). The existing SCM object pose path remains unchanged.
  - [ ] Compare accessory alignment on hardware. RPC 122 carries only the object ID, so arrival time alone cannot correct network transit delay. Servers can send the exact final pose with `tools/multiplayer/stop_object.inc`.
- [x] **34a. 0.3.DL model lists** — RPC 179 grows to 39,001 records. [Linux tests](tools/multiplayer/README.md#large-model-lists) cover high-slot skins, materials, SCM 06BD collision and malformed assets with 603 records. A second open.mp test reached spawn with 39,001 registrations sharing four files, zero unknown RPCs and no ACK limit warnings. Only Linux has runtime coverage.
- [x] **34b. 0.3.DL resource budgets** — Reviewed serial transfers and base fallbacks. Separate [collision budgets](tools/multiplayer/README.md#custom-map-collision) protect nearby floors during mesh eviction and prioritise vehicle travel and RPC 13 destinations. Linux checks cover 200 added IDs sharing files, a raised teleport target, ground queries and SCM 06BD.
  - [ ] Measure peak scratch memory and frame times with large distinct DFFs on physical handhelds before raising limits.
- [x] **38. Reliable receive window** — Both open.mp protocols defer ACKs under pressure and retain accepted split fragments for retry. Per-channel queues use [platform budgets](tools/multiplayer/README.md#reliable-message-delivery) and latency-based timeouts. Linux tests cover saturated queues and four large dialogs under loss and reordering in both receive modes. No SCM opcode changes.
- [x] **39. 3D labels and chat bubbles** — Compared CLabelPool::Draw/Delete and CChatBubble::Add/Draw. Separate player range and camera projection. Use head samples and vehicle orientation. Linux tests cover two peers, 2,048 label IDs, wrapping and attachment transforms.
  - [ ] Compare exact font positioning and colour transitions with a recorded Windows session. Missing or stale head samples use a posture fallback.
- [x] **40. Server menus and player selection** — Compared CMenuPool::Process, CScoreboard::UpdateList and SendNotification with open.mp menu and player callbacks. The [two-client Linux check](tools/multiplayer/README.md#server-menus-and-scoreboard) covers disabled rows, menu replacement, exit and sorted player selection. Packet tests cover reused IDs and NPC filtering.
- [x] **41. Player data and HUD** — Compared ScrSetPlayerName, CGame money and wanted handlers, ScrDisplayGametext and CNetGame::UpdatePlayersInfo. The [HUD fixture](tools/multiplayer/README.md#player-data-and-hud) exercises the session name, signed wallet, score, wanted stars and message replacement. RPC verification covers state and timing. Exact Windows typography is outside this check.
- [x] **42. Server clock and weather** — Compared ScrSetPlayerTime, ScrToggleClock, ScrSetWorldTime, ScrSetWeather and ScrSetIngameTimer with open.mp. The [Linux fixture](tools/multiplayer/README.md#server-clock-and-weather) verifies held minutes, running weather targets, clock visibility and SCM time reads. The core test changes the timer while a script waits.

- [x] **43. Dialog response fidelity** — Compared CDialog::PopulateList, PopulateTable and Close. Empty item lines no longer consume row indices. RPC 62 sends the current draft on cancellation, retains tabs for plain list replies and uses reliable ordered channel 0. The Linux interface fixture exercises blank rows and cancellation. Native IME cancellation and font metrics remain open.
- [x] **44. Fractional health and vehicle impulses** — Compared CPed::SetHealth/SetArmour, CVehicle::SetHealth and the two velocity RPCs. Preserve fractional corrections through local HUD and vehicle physics, distinguish sub-one HP from death, and hold velocity until the matching chassis is ready. The Linux physics fixture tests fractional health and armour, vehicle correction and launch/spin. SCM integer queries and compressed sync keep their original precision. Local damage and physics timing remain partly approximate.

#### Medium priority

- [x] **35a. Pickup lifecycle and race ring motion** — [Checkpoint tests](tools/multiplayer/README.md#checkpoints-and-pickups) cover RPCs 95/63/131 and 107/37/38/39. Pending contacts expire on teleport, spectating, death and spawn. Compared CPickupPool::SendNotification and CPickupPool::Process with open.mp pickup handling. Normal server rewards remain server-owned. CCheckpoint::Update informs the fixed 25 Hz visual motion of types 7 and 8. The same state is used by SCM 06D5/06D6, 07F3 and 0996. The return to the original height is a local approximation.
- [ ] **35b. Camera and marker fidelity** — Compare remaining marker geometry, spectator tracking and camera transitions. Legacy owner-only weapon notifications (RPC 97) have no counterpart in the checked open.mp pickup receiver.
- [ ] **36. Audio** — Compare event timing, sound mix and streamed playback. Check Vita and 3DS hardware.
- [ ] **37. SAMPFUNCS** — Review remaining extensions including `0BC0`–`0BC3` and `0BC7` separately from native packet support.

#### Current active entity limits

| Profile | Remote players | Vehicles | Objects including accessories |
|---|---:|---:|---:|
| Desktop | 128 | 64 | 768 |
| Linux x86 LowEnd and Raspberry Pi | 96 | 32 | 640 |
| PS Vita | 48 | 20 | 384 |
| 3DS | 40 | 16 | 320 |

The [active pools](src/game/entity_limits.h) have separate overflow queues.
The [server actor pool](src/multiplayer/session.h) holds 50 actors.

### Verification

- [x] Add a **Client parity** column to both inventories and update `tools/multiplayer/check_samp.py` to validate `Pending`, `Partial` and `Verified` independently of dispatch status.
- [ ] For each package, record reference functions, relevant RPCs, packets and SCM opcodes. Update [TODO_OPCODES.md](TODO_OPCODES.md) when opcode coverage changes.
- [ ] Before checking off a package, add regression tests, run them on Linux, build all Linux variants, Vita and 3DS, and document remaining platform differences.
- [ ] Run a mixed Linux and handheld session on the same local server. Verify wireless networking, text input, streaming and reconnects on physical Vita and 3DS hardware.

## Additional 0.3.DL registrations

These receive handlers are registered by SampSourceClone outside the open.mp
inventory below. The checker reads the local clone when available. Pass
`--clone third_party/SampSourceClone` to require it. IDs 64 and 125 have
no observed gameplay effect.

| ID | Reference handler | Behaviour |
|---:|---|---|
| 64 | ScrRpc64 | Consume the isolated payload without changing state. |
| 92 | ScrPlayerOpcode052C | Set the local camera effect independently of the reported drunk level. |
| 125 | ScrRpc125 | Empty handler. |
| 150 | ScrPlayerOpcode03FD | Delay the steering axis. |
| 151 | ScrDestroyWeaponPickup | Remove the owner's weapon drop. |
| 169 | ScrStopObjectCameraCollision | Disable camera collision for an existing object. |
| 180 | ScrCustomModelsReset | Initialize the model registry and remove record zero. |

## RPCs

158 IDs, 156 handled, 1 partial, 0 open, 1 separate.

| ID | Name | RX | TX | Status | Client parity | Notes |
|---:|---|---|---|---|---|---|
| 11 | SetPlayerName | Yes | - | Handled | Verified | Only success 1 commits the session name. Saved connection settings stay intact. |
| 12 | SetPlayerPosition | Yes | - | Handled | Partial | Clear vehicle, support and pending motion before placement. |
| 13 | SetPlayerPositionFindZ | Yes | - | Handled | Partial | SCM 02CE on the destination column, including high and underground objects. Falls back to supplied Z on a miss. |
| 14 | SetPlayerHealth | Yes | - | Handled | Partial | Float HP through session and local player, including positive values below one and up to 255. Server lethal correction. Sync bytes remain quantized. |
| 15 | TogglePlayerControllable | Yes | - | Handled | Partial | Control lock with on-foot freeze and input reset. |
| 16 | PlayerPlaySound | Yes | - | Handled | Pending | Ambient tracks and reset, helicopter controls, one replaceable mission voice and SCM 018C effects. Requires matching local samples and DSST tracks.
| 17 | SetWorldBounds | Yes | - | Handled | Partial | Exterior walker and driver rebound, warning and on-foot disarm. See package 13 for corner and warp handling. |
| 18 | GivePlayerMoney | Yes | - | Handled | Verified | Signed 32-bit wallet delta independent of scoreboard points (0109). |
| 19 | SetPlayerFacingAngle | Yes | - | Handled | Pending |  |
| 20 | ResetPlayerMoney | Yes | - | Handled | Verified | Reset both credit and debt. STORE_SCORE (010B) reads zero. |
| 21 | ResetPlayerWeapons | Yes | - | Handled | Verified | Slot removal |
| 22 | GivePlayerWeapon | Yes | - | Handled | Verified | Pistol and knife grants |
| 23 | OnPlayerClickPlayer | - | Yes | Handled | Verified | Player ID and source 0 on reliable ordered channel 0. |
| 24 | SetVehicleParams | Yes | - | Handled | Pending | Four independent windows and six handling-based hinges shared with SCM 095E. |
| 25 | PlayerConnect | - | Yes | Handled | Pending |  |
| 26 | OnPlayerEnterVehicle / EnterVehicle | Yes | Yes | Handled | Partial | Passenger approach and ordered door reservations. See package 14. |
| 27 | PlayerBeginObjectSelect / OnPlayerSelectObject | Yes | Yes | Handled | Pending |  |
| 28 | PlayerCancelObjectEdit | Yes | - | Handled | Pending |  |
| 29 | SetPlayerTime | Yes | - | Handled | Verified | Hour and minute apply immediately with the clock running or held (00BF/00C0). |
| 30 | TogglePlayerClock | Yes | - | Handled | Verified | Enable clock progression and display or hold the current time on pause. |
| 32 | PlayerStreamIn | Yes | - | Handled | Partial | 200 peers with distance and spectate priority. Active avatars remain platform-limited. |
| 33 | SetPlayerShopName | Yes | - | Handled | Pending | Restaurant and Ammu-Nation menus. No animated clerks or counter triggers. |
| 34 | SetPlayerSkillLevel | Yes | - | Handled | Partial | Skill tiers and shared skills |
| 35 | SetPlayerDrunkLevel | Yes | - | Handled | Pending |  |
| 36 | PlayerShowTextLabel | Yes | - | Handled | Partial | Head and vehicle transforms, optional LOS, posture fallback. 1024 global and 1024 player-specific IDs. Replacements preserve the old label on decode or allocation failure. |
| 37 | DisableCheckpoint | Yes | - | Handled | Verified | Independent removal |
| 38 | SetRaceCheckpoint | Yes | - | Handled | Partial | Types 0–8 with full XYZ direction and procedural visuals |
| 39 | DisableRaceCheckpoint | Yes | - | Handled | Verified | Independent removal |
| 40 | PlayerClose | Yes | - | Handled | Pending | Keep transport and roster until the next PlayerInit. |
| 41 | PlayAudioStreamForPlayer | Yes | - | Handled | Pending | HTTP(S) MP3, Vorbis, PCM WAV, optional ADTS AAC, redirects, M3U/PLS and unencrypted packed audio or MPEG-TS HLS. Origin consent, retries, volume and spatial attenuation. |
| 42 | StopAudioStreamForPlayer | Yes | - | Handled | Pending |  |
| 43 | RemoveBuildingForPlayer | Yes | - | Handled | Verified | Model and wildcard spheres from class preview until disconnect. |
| 44 | CreateObject | Yes | - | Handled | Partial | Up to 2000 retained objects with proximity swaps and separate accessory capacity. Active rendering remains platform limited. |
| 45 | SetObjectPosition | Yes | - | Handled | Partial | Rebase the move at receipt time and keep its speed and destination. |
| 46 | SetObjectRotation | Yes | - | Handled | Partial | Restart interpolation from the corrected orientation at receipt time. |
| 47 | DestroyObject | Yes | - | Handled | Partial | Release camera and rider references, remove collision and sample any promoted replacement. |
| 48 | SetPlayerVirtualWorld | Yes | - | Handled | Partial | 0.3.DL world selection for downloads and local cash drops. Reset spatial history on change. |
| 50 | PlayerRequestCommandMessage / PlayerCommandMessage | Yes | Yes | Handled | Pending | Chat and SCM 0AF9 share a bounded command queue. Incoming commands display as text only. |
| 52 | PlayerSpawn | - | Yes | Handled | Verified | Acknowledge once when spectator release and forced spawn arrive together. |
| 53 | OnPlayerDeath | - | Yes | Handled | Verified | Player kills and environmental deaths |
| 54 | NPCConnect | - | Missing | Separate | Pending | Bot handshake, outside the player client. |
| 55 | SendDeathMessage | Yes | - | Handled | Partial | Five persistent rows with player colours, names and text causes. Weapon sprites remain open. |
| 56 | SetPlayerMapIcon | Yes | - | Handled | Partial | Four styles, local sprite availability |
| 57 | RemoveVehicleComponent | Yes | - | Handled | Pending |  |
| 58 | PlayerHideTextLabel | Yes | - | Handled | Verified | Frees the label string and retires its slot. Duplicate hides are harmless. |
| 59 | SetPlayerChatBubble | Yes | - | Handled | Partial | 144 bytes, 36-byte wrapping, opaque colour, no LOS test. Preserves colour escapes and uses wrap-safe expiry. |
| 60 | SendGameTimeUpdate | Yes | - | Handled | Verified | Use the low 30 bits only with the clock held. Synchronize 01BD and zone flashing without moving local deadlines. |
| 61 | ShowDialog | Yes | - | Handled | Partial | Scrolling text, four-column lists and editable input. Font metrics differ. |
| 62 | OnPlayerDialogResponse | - | Yes | Handled | Partial | Zero-based visible rows, first-cell colour stripping, current draft on cancellation and reliable ordered delivery. Native IME cancellation needs hardware validation. |
| 63 | PlayerDestroyPickup | Yes | - | Handled | Verified | Delete the matching ID and cancel unsent pickup contact. |
| 65 | LinkVehicleToInterior | Yes | - | Handled | Verified | Keep streamed state while filtering rendering, collision and shots by interior. |
| 66 | SetPlayerArmour | Yes | - | Handled | Partial | Fractional armour through session and local player, up to 255. Armour-first damage retains the existing point accumulator. |
| 67 | SetPlayerArmedWeapon | Yes | - | Handled | Verified | Inventory selection |
| 68 | SetSpawnInfo | Yes | - | Handled | Verified | Future spawn team, skin, transform and weapons survive a denied class. |
| 69 | SetPlayerTeam | Yes | - | Handled | Verified | Team changes apply to local and streamed players independently of colour. |
| 70 | PutPlayerInVehicle | Yes | - | Handled | Partial | Immediate placement, seat validation, parachute holster and exit cancellation. |
| 71 | RemovePlayerFromVehicle | Yes | - | Handled | Partial | 05CD exit task with passenger train exemptions and blocked-door fallback. |
| 72 | SetPlayerColor | Yes | - | Handled | Verified | Per-player RGB and radar alpha, including transparent markers. |
| 73 | SendGameText | Yes | - | Handled | Verified | Validate 1–200 bytes, clear earlier prints (00BE), display timed text or clear on zero duration. Font metrics remain platform-specific. |
| 74 | ForcePlayerClassSelection | Yes | - | Handled | Verified | Class selection on death and spectator release |
| 75 | AttachObjectToPlayer | Yes | - | Handled | Partial | Checked IDs and offset/rotation layout against open.mp. Valid attachment ends editing, invalid updates retain the preview. Reference command 069B. |
| 76 | PlayerInitMenu | Yes | - | Handled | Verified | Fixed-width labels, one or two columns and 12 row flags. |
| 77 | PlayerShowMenu | Yes | - | Handled | Verified | Reuses cached definitions and selects the first enabled row. |
| 78 | PlayerHideMenu | Yes | - | Handled | Verified | Closes the matching menu without a player exit event. |
| 79 | CreateExplosion | Yes | - | Handled | Pending |  |
| 80 | ShowPlayerNameTagForPlayer | Yes | - | Handled | Verified | Independent name and health bar visibility without hiding radar or chat. |
| 81 | AttachCameraToObject | Yes | - | Handled | Partial | Promotes queued camera targets and parents. Samples the shared object pose. |
| 82 | InterpolateCamera | Yes | - | Handled | Partial | Independent eased eye and target tracks, with nonpositive durations ignored. |
| 83 | PlayerBeginTextDrawSelect / OnPlayerSelectTextDraw | Yes | Yes | Handled | Partial | Highest selectable ID wins on mouse release. Only the active target is highlighted. |
| 84 | SetPlayerObjectMaterial | Yes | - | Handled | Partial | 16 paged overrides per object survive queue swaps. RPC 84 and inline materials use local font aliases and extensionless TXD names. Linux and updated Vita/3DS packs also resolve the source model dictionary. Missing assets retain fallbacks. |
| 85 | StopFlashGangZone | Yes | - | Handled | Pending |  |
| 86 | ApplyPlayerAnimation | Yes | - | Handled | Partial | All 1812 indexed clips passed the Linux loader test. FishingIdle requires SAMP/SAMP.img. |
| 87 | ClearPlayerTasks | Yes | - | Handled | Partial | Clear clip flags and gait. Reject stale movement after cancellation. |
| 88 | SetPlayerSpecialAction | Yes | - | Handled | Partial | SCM 0AFD and 0B62. Hand offsets, wrist-aligned cuffs, gait overlays, transitions and loop-only action 68 particles. Requires local models.
| 89 | SetPlayerFightingStyle | Yes | - | Handled | Pending |  |
| 90 | SetPlayerVelocity | Yes | - | Handled | Partial | On-foot launch at 50 Hz scale, discarded on freeze, teleport or vehicle entry. Native physical drag remains engine-specific. |
| 91 | SetVehicleVelocity | Yes | - | Handled | Partial | Driver-only linear and world angular velocity. Wait for the matching occupied chassis for up to two seconds. Seat replacement discards impulses. Angular solver limits remain. |
| 93 | SendClientMessage | Yes | - | Handled | Partial | Inline RGB changes survive wrapping. Line breaks depend on the viewport. |
| 94 | SetPlayerWorldTime | Yes | - | Handled | Verified | Change the held hour without resetting minutes or overriding the running player clock. |
| 95 | PlayerCreatePickup | Yes | - | Handled | Partial | 4096 paged slots including legacy drops. Render up to 128 nearby items within 90 m. |
| 96 | SCMEvent | Yes | Yes | Handled | Pending | SCM 0AFC triggers shop entry and exit. Passengers follow the driver. SCM 06ED, 0229 and 06E7 sync tuning changes. |
| 97 | DestroyWeaponPickup | Yes | - | Handled | Pending | Legacy one-byte owner. Regular server pickups use RPC 63. |
| 98 | SetVehicleTyreStatus | Yes | - | Handled | Pending |  |
| 99 | MoveObject | Yes | - | Handled | Partial | Shortest quaternion arc with all axes enabled. Zero-distance moves finish immediately and ordered edits use receive time. |
| 101 | PlayerRequestChatMessage / PlayerChatMessage | Yes | Yes | Handled | Partial | Capture the sender colour at receipt and reset the body colour. Local font metrics determine wrapping. |
| 102 | ServerStats | Yes | - | Handled | Pending | Legacy 32-bit counter layout only (196 or 200 bytes). |
| 103 | ClientCheck | Yes | Yes | Partial | Pending | Type 2 samples native player or occupied vehicle physics and SCM proofs. Unrepresented solver bits stay clear. Type 72 reports uptime. Checksums for Windows process memory (5, 69) and runtime model or collision structures (70, 71) remain unsupported. |
| 104 | EnableStuntBonusForPlayer | Yes | - | Handled | Pending |  |
| 105 | PlayerTextDrawSetString | Yes | - | Handled | Partial | Updates retain selection and layout settings. Font metrics differ. |
| 106 | SetVehicleDamageStatus | Yes | Yes | Handled | Partial | Initial driver baseline and deduplicated updates. Live bumper and hinge removal emits debris once. Initial snapshots only set damage. Rear doors have no damage byte. |
| 107 | SetCheckpoint | Yes | - | Handled | Partial | Independent tube and radar marker |
| 108 | ShowGangZone | Yes | - | Handled | Pending | 1024 paged radar zones with slot reuse, colour updates and server-timed flashing. |
| 111 | ToggleWidescreen | Yes | - | Handled | Pending |  |
| 112 | PlayCrimeReport | Yes | - | Handled | Pending | Scanner voice queue uses GENRL and SCRIPT. Unknown phrases are skipped. |
| 113 | SetPlayerAttachedObject | Yes | - | Handled | Partial | Checked create/remove bit and payload sizes. Live cone test checks both material colours. Bone alignment awaits visual comparison. |
| 115 | OnPlayerGiveTakeDamage | - | Yes | Handled | Partial | Reports hit parts from posed limbs with fallback zones. Preserves fractional damage across integer SCM updates. See packet 206 for lag compensation limitations. |
| 116 | PlayerBeginAttachedObjectEdit / OnPlayerEditAttachedObject | Yes | Yes | Handled | Pending |  |
| 117 | PlayerBeginObjectEdit / OnPlayerEditObject | Yes | Yes | Handled | Pending | Promotes deferred targets. Cancelling a transform preserves incoming materials. |
| 118 | OnPlayerInteriorChange | - | Yes | Handled | Verified | Report each interior transition once. |
| 119 | OnPlayerClickMap | - | Yes | Handled | Pending | Use zero Z outside the loaded exterior collision window. |
| 120 | HideGangZone | Yes | - | Handled | Pending |  |
| 121 | FlashGangZone | Yes | - | Handled | Pending |  |
| 122 | StopObject | Yes | - | Handled | Partial | Use arrival time across ordered gaps, even after local completion. Cancelling an edit restores the stopped pose and latest material. Optional server helper sends final pose via 45/46. |
| 123 | SetVehiclePlate | Yes | - | Handled | Pending | Eight visible GTA plate cells. Embedded colour tags are stripped. |
| 124 | TogglePlayerSpectating | Yes | - | Handled | Partial | Resets the watched target on enable. Coalesces release with a forced spawn in the same update. |
| 126 | PlayerSpectatePlayer | Yes | - | Handled | Partial | Prioritize watched players and their vehicles. Hold the last view during stream gaps. |
| 127 | PlayerSpectateVehicle | Yes | - | Handled | Partial | Normal, side and fixed cameras use the current network vehicle identity. |
| 128 | PlayerRequestClass / PlayerRequestClassResponse | Yes | Yes | Handled | Partial | Denial keeps the session alive for login, retry or another class. Invalid skins fall back to model 0. Preview requires local models. |
| 129 | PlayerRequestSpawn / PlayerRequestSpawnResponse / ImmediatelySpawnPlayer | Yes | Yes | Handled | Verified | Approval and denial require a pending request. Decision 2 supports server-forced spawn. |
| 130 | ConnectionRejected | Yes | - | Handled | Pending |  |
| 131 | OnPlayerPickUpPickup | - | Yes | Handled | Partial | Sweep plausible motion segments and defer contact when the reliable window is full. |
| 132 | OnPlayerSelectedMenuRow | - | Yes | Handled | Verified | Zero-based first-column row index. |
| 133 | SetPlayerWantedLevel | Yes | - | Handled | Verified | HUD stars and STORE_WANTED_LEVEL (01C0) share the server value. Levels above six are capped. |
| 134 | PlayerShowTextDraw | Yes | - | Handled | Partial | Draw in ascending ID order. All text styles, replacement spacing, hit areas and model camera presets. Mesh bounds provide fallback framing when COL data is absent.
| 135 | PlayerHideTextDraw | Yes | - | Handled | Partial | Removal releases the slot and moves keyboard focus to another selectable label. |
| 136 | VehicleDeath | - | Yes | Handled | Partial | Current or last driver only. One report per destruction. See package 20. |
| 137 | PlayerJoin | Yes | - | Handled | Verified | Reset colour, marker and tag state when a roster ID returns. |
| 138 | PlayerQuit | Yes | - | Handled | Partial | Release driver, damage, marker, tag and roster state. See package 19. |
| 139 | PlayerInit | Yes | - | Handled | Partial | LAN 15 ms, streamed player rate adjustment, death money, vehicle preload hints and mode flags. The stock send rate does not apply the multiplier.
| 140 | OnPlayerExitedMenu | - | Yes | Handled | Verified | Empty payload on user cancellation. |
| 144 | RemovePlayerMapIcon | Yes | - | Handled | Verified | Removal by slot |
| 145 | SetPlayerAmmo | Yes | - | Handled | Verified | 16-bit ammo update |
| 146 | SetPlayerGravity | Yes | - | Handled | Pending |  |
| 147 | SetVehicleHealth | Yes | - | Handled | Partial | Float HP through network pool and physical chassis. Compressed incoming driver sync is integer precision. Positive health cancels wreck expiry. Repairs can span separate frames. |
| 148 | AttachTrailer | Yes | - | Handled | Partial | Active and deferred tractors share hitch state. |
| 149 | DetachTrailer | Yes | - | Handled | Partial | Active and deferred tractors share hitch state. |
| 152 | SetPlayerWeather | Yes | - | Handled | Verified | Apply immediately with the clock held. A running clock changes the forced weather target (01B6/01B5). |
| 153 | SetPlayerSkin | Yes | - | Handled | Partial | Validated stock skin IDs for local, active and queued players. Extra skins require local SA:MP assets. |
| 154 | OnPlayerExitVehicle / ExitVehicle | Yes | Yes | Handled | Partial | Delayed exits preserve newer approaches. Manual road vehicle bailouts send one exit and sync the rollout on foot. |
| 155 | SendPlayerScoresAndPings / OnPlayerRequestScoresAndPings | Yes | Yes | Handled | Verified | Request immediately on first use, then after more than 3000 ms. Decode 10-byte ID, signed points and ping records. |
| 156 | SetPlayerInterior | Yes | - | Handled | Verified | Update the active area and reset spatial history on change. |
| 157 | SetPlayerCameraPosition | Yes | - | Handled | Partial | Explicit eye position cancels its motion track and follow target. |
| 158 | SetPlayerCameraLookAt | Yes | - | Handled | Partial | Independent target override. CAMERA_MOVE uses a 500 ms blend from the previous target. |
| 159 | SetVehiclePosition | Yes | - | Handled | Partial | Retains orientation and occupants. Train engines project onto loaded tracks. |
| 160 | SetVehicleZAngle | Yes | - | Handled | Verified | SCM 0175 heading, retained ownership and motion. |
| 161 | SetVehicleParamsForPlayer | Yes | - | Handled | Verified | Legacy objective latch and independent SCM 020A lock. |
| 162 | SetPlayerCameraBehindPlayer | Yes | - | Handled | Partial | Clear object attachment, tracked target and both interpolation channels. |
| 163 | PlayerStreamOut | Yes | - | Handled | Partial |  |
| 164 | StreamInVehicle | Yes | - | Handled | Partial | Initial interior, 700 vehicles with proximity swaps, protected seats and immediate RPC 70 promotion. Active physics slots remain platform-limited. |
| 165 | StreamOutVehicle | Yes | - | Handled | Partial | Wreck expiry and stream-out share seat, trailer, support and driver cleanup. |
| 166 | PlayerDeath | Yes | - | Handled | Partial | Clears vehicle, attack and movement state |
| 167 | DisableRemoteVehicleCollisions | Yes | - | Handled | Verified | Per-client ghost mode, solid contacts and disconnect reset. |
| 168 | OnPlayerCameraTarget | - | Yes | Handled | Partial | Independent camera IDs |
| 170 | SetPlayerCameraTargeting | Yes | - | Handled | Verified | Camera reporting toggle |
| 171 | ShowActorForPlayer | Yes | - | Handled | Partial | Separate 50-slot pool. Replacing an ID resets the pose. Skin availability depends on local assets. |
| 172 | HideActorForPlayer | Yes | - | Handled | Verified | Virtual world changes and destruction remove the actor independently of player IDs. |
| 173 | ApplyActorAnimationForPlayer | Yes | - | Handled | Partial | 0812 task, blocked library, loop and duration checks. Blend timing depends on the local clip loader. |
| 174 | ClearActorAnimationsForPlayer | Yes | - | Handled | Verified | Clears the actor animation and ends its 0812 task. |
| 175 | SetActorFacingAngleForPlayer | Yes | - | Handled | Verified | Facing changes independently of position. |
| 176 | SetActorPosForPlayer | Yes | - | Handled | Verified | Applies server coordinates with the local pedestrian origin offset. |
| 177 | OnPlayerDamageActor | - | Yes | Handled | Verified | The open.mp fixture received one callback for a vulnerable actor and none while protected or dead. |
| 178 | SetActorHealthForPlayer | Yes | - | Handled | Partial | Server health controls death and revival. The death pose uses the local animation set. |
| 179 | ModelRequest | Yes | - | Handled | Partial | Up to 39,001 entries with indexed lookups. Global skins and world-filtered objects with verified file reuse and placeholder fallback. Stream embedded COL2–COL4 with base fallback and generate distance LODs. |
| 181 | RequestDFF | - | Yes | Handled | Partial | DFF CRC32. |
| 182 | RequestTXD | - | Yes | Handled | Partial | TXD CRC32. |
| 183 | ModelUrl | Yes | - | Handled | Partial | HTTP and verified HTTPS on the selected host or opt-in public CDN hosts. Up to five redirects with address checks and no HTTPS downgrade. |
| 184 | FinishDownload | - | Yes | Handled | Partial | After size and CRC32 validation. |
| 185 | DownloadCompleted | Yes | - | Handled | Partial | Release spawn after acknowledgement. |

## Game packets

12 IDs, 12 handled, 0 partial, 0 open, 0 separate.

| ID | Name | RX | TX | Status | Client parity | Notes |
|---:|---|---|---|---|---|---|
| 200 | PlayerVehicleSync | Yes | Yes | Handled | Partial | Driver input, distinct brake and handbrake bits, axle steering, three-axis prediction, bounded catch-up after aligned driver gaps, landing gear and shared thrust/train word. Physics and aircraft visuals remain engine-specific. |
| 201 | PlayerRconCommand | - | Yes | Handled | Pending | /rcon sends packet 201 with a 32-bit byte count. Server replies arrive as messages. |
| 203 | PlayerAimSync | Yes | Yes | Handled | Partial | Ordered camera vectors, vertical aim, camera metadata and weapon state including remote reloads. Ignore late pre-shot aim. |
| 204 | PlayerWeaponsUpdate | - | Yes | Handled | Partial | Manual aim and slot deltas |
| 205 | PlayerStatsSync | - | Yes | Handled | Verified | Periodic balance and drunk level |
| 206 | PlayerBulletSync | Yes | Yes | Handled | Partial | Lag modes 0–2, rendered player, vehicle and seat frames, articulated hit zones. Match recent seated poses and mode-2 wheel offsets over 400 ms, interpolating continuous samples up to 75 ms apart. Late shots preserve newer weapon selections. Check loaded map geometry and replay moving vehicle and solid prop cover within 25 ms of a matched target pose. Ambiguous timing uses stable cover because the packet lacks a shot timestamp. Stale skeletons use fallback zones. |
| 207 | PlayerFootSync | Yes | Yes | Handled | Partial | Support-local rider offsets, per-axis correction, time-based quaternion SLERP, planar gait speed, control-based movement when clips are absent and queued animation filtering. Adaptive packet-loss recovery differs from native physics. |
| 208 | PlayerMarkersSync | Yes | - | Handled | Verified | Validate all entries first. Update listed roster IDs only and prefer live positions when streamed. |
| 209 | PlayerUnoccupiedSync | Yes | Yes | Handled | Partial | World angular velocity, right/forward basis, source checks, bounded extrapolation and final stop. |
| 210 | PlayerTrailerSync | Yes | Yes | Handled | Partial | Cab ownership, full trailer motion and SCM hitch fallback after 350 ms without a sample. |
| 211 | PlayerPassengerSync | Yes | Yes | Handled | Partial | Seat anchor, live vehicle transform, cuffed and drive-by flags. Newer seat claims displace stale remote occupants. Model visibility still applies. |
| 212 | PlayerSpectatorSync | - | Yes | Handled | Partial | Signed axes, button edges and camera position. Local sync interval is 50 ms. |
