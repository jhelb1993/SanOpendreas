# SA:MP protocol inventory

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
  - **Partial** covers font metrics, wrapping, hover highlighting and platform input. The reference copies input even on cancellation. We discard cancelled input, including passwords. Vita uses the native IME and 3DS uses touch input with D-pad cursor movement. Both handhelds are build-tested only.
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
  - **Partial** remains for the 512-record limit, serial transfers, platform mesh budgets and packs without the placeholder. Base collision remains available if custom collision fails. Standard 0.3.7 does not negotiate this artwork channel.

- [x] **10. Vehicle hits without lag compensation** — Mode 0 traces remote fire against the current vehicle and occupant poses. The closest eligible hit wins. Vehicle health and tyre updates share the packet 206 damage path with modes 1 and 2. Empty vehicles remain shooter-managed.
  - Reference points are `CRemotePlayer::UpdateAim` (203), `CRemotePlayer::UpdateBullet` (206) and `CLocalPlayer::ProcessVehicleDamage`. Driver sync (200) carries vehicle HP and RPC 106 carries changed tyre bits.
  - Existing SCM hooks cover tyre state and protection (`0496`, `04FE`, `053F`) and damage attribution (`031E`, `051C`). Opcode coverage is unchanged.
  - Two Linux clients on open.mp agreed on 992 HP and one burst front tyre in modes 0, 1 and 2. The server received one tyre update per run, with zero BulletSync callbacks in mode 0 and two in each other mode.
  - **Partial** remains for camera-only aim, network timing and approximate body and window geometry.

- [x] **11. On-foot rotation, correction and moving supports** — Packet 207 now retains all three rotation axes. Compared `CRemotePlayer::UpdateOnfootRotation`, `UpdateOnfootSpeedAndPosition` and `ApplySurfingMatrix`. The avatar and spectator camera resolve the same support transform. Related SCM animation commands remain as listed in package 1.
  - Regression checks cover compressed nonzero XYZ, frame subdivision, heading wrap, support rotation, position correction and 42 latency and loss scenarios.
  - Linux open.mp checks passed for skin-specific and player gaits, rotating platform contact and spectator modes.
  - **Partial** remains for timing and motion. We normalize SLERP to 30 Hz, ease stationary-axis errors over the packet interval and retain adaptive timing for running and packet loss. The reference adjusts GTA physics velocity directly.

### Verification

- [x] Add a **Client parity** column to both inventories and update `tools/multiplayer/check_samp.py` to validate `Pending`, `Partial` and `Verified` independently of dispatch status.
- [ ] For each package, record reference functions, relevant RPCs, packets and SCM opcodes. Update [TODO_OPCODES.md](TODO_OPCODES.md) when opcode coverage changes.
- [ ] Before checking off a package, add regression tests, run them on Linux, build all Linux variants, Vita and 3DS, and document remaining platform differences.

## RPCs

158 IDs, 156 handled, 1 partial, 0 open, 1 separate.

| ID | Name | RX | TX | Status | Client parity | Notes |
|---:|---|---|---|---|---|---|
| 11 | SetPlayerName | Yes | - | Handled | Pending |  |
| 12 | SetPlayerPosition | Yes | - | Handled | Pending |  |
| 13 | SetPlayerPositionFindZ | Yes | - | Handled | Pending | SCM 02CE on the destination column, including high and underground objects. Falls back to supplied Z on a miss. |
| 14 | SetPlayerHealth | Yes | - | Handled | Pending |  |
| 15 | TogglePlayerControllable | Yes | - | Handled | Pending |  |
| 16 | PlayerPlaySound | Yes | - | Handled | Pending | Ambient tracks and reset, helicopter controls, one replaceable mission voice and SCM 018C effects. Requires matching local samples and DSST tracks.
| 17 | SetWorldBounds | Yes | - | Handled | Pending | Exterior player movement only. Streamed objects retain independent coordinates. |
| 18 | GivePlayerMoney | Yes | - | Handled | Pending |  |
| 19 | SetPlayerFacingAngle | Yes | - | Handled | Pending |  |
| 20 | ResetPlayerMoney | Yes | - | Handled | Pending |  |
| 21 | ResetPlayerWeapons | Yes | - | Handled | Pending |  |
| 22 | GivePlayerWeapon | Yes | - | Handled | Pending |  |
| 23 | OnPlayerClickPlayer | - | Yes | Handled | Pending |  |
| 24 | SetVehicleParams | Yes | - | Handled | Pending | Four independent windows and six handling-based hinges shared with SCM 095E. |
| 25 | PlayerConnect | - | Yes | Handled | Pending |  |
| 26 | OnPlayerEnterVehicle / EnterVehicle | Yes | Yes | Handled | Pending |  |
| 27 | PlayerBeginObjectSelect / OnPlayerSelectObject | Yes | Yes | Handled | Pending |  |
| 28 | PlayerCancelObjectEdit | Yes | - | Handled | Pending |  |
| 29 | SetPlayerTime | Yes | - | Handled | Pending |  |
| 30 | TogglePlayerClock | Yes | - | Handled | Pending |  |
| 32 | PlayerStreamIn | Yes | - | Handled | Partial | 200 peers with distance and spectate priority. Active avatars remain platform-limited. |
| 33 | SetPlayerShopName | Yes | - | Handled | Pending | Restaurant and Ammu-Nation menus. No animated clerks or counter triggers. |
| 34 | SetPlayerSkillLevel | Yes | - | Handled | Pending |  |
| 35 | SetPlayerDrunkLevel | Yes | - | Handled | Pending |  |
| 36 | PlayerShowTextLabel | Yes | - | Handled | Pending | 1024 global and 1024 player-specific IDs. Replacements preserve the old label on decode or allocation failure. |
| 37 | DisableCheckpoint | Yes | - | Handled | Pending |  |
| 38 | SetRaceCheckpoint | Yes | - | Handled | Pending |  |
| 39 | DisableRaceCheckpoint | Yes | - | Handled | Pending |  |
| 40 | PlayerClose | Yes | - | Handled | Pending | Keep transport and roster until the next PlayerInit. |
| 41 | PlayAudioStreamForPlayer | Yes | - | Handled | Pending | HTTP(S) MP3, Vorbis, PCM WAV, optional ADTS AAC, redirects, M3U/PLS and unencrypted packed audio or MPEG-TS HLS. Origin consent, retries, volume and spatial attenuation. |
| 42 | StopAudioStreamForPlayer | Yes | - | Handled | Pending |  |
| 43 | RemoveBuildingForPlayer | Yes | - | Handled | Pending |  |
| 44 | CreateObject | Yes | - | Handled | Partial | Up to 2000 retained objects with proximity swaps and separate accessory capacity. Active rendering remains platform limited. |
| 45 | SetObjectPosition | Yes | - | Handled | Partial | Rebase the move at receipt time and keep its speed and destination. |
| 46 | SetObjectRotation | Yes | - | Handled | Partial | Restart interpolation from the corrected orientation at receipt time. |
| 47 | DestroyObject | Yes | - | Handled | Partial | Release camera and rider references, remove collision and sample any promoted replacement. |
| 48 | SetPlayerVirtualWorld | Yes | - | Handled | Partial | 0.3.DL world selection for downloads and local cash drops. Reset spatial history on change. |
| 50 | PlayerRequestCommandMessage / PlayerCommandMessage | Yes | Yes | Handled | Pending | Chat and SCM 0AF9 share a bounded command queue. Incoming commands display as text only. |
| 52 | PlayerSpawn | - | Yes | Handled | Pending | Acknowledge once when spectator release and forced spawn arrive together. |
| 53 | OnPlayerDeath | - | Yes | Handled | Pending |  |
| 54 | NPCConnect | - | Missing | Separate | Pending | Bot handshake, outside the player client. |
| 55 | SendDeathMessage | Yes | - | Handled | Pending |  |
| 56 | SetPlayerMapIcon | Yes | - | Handled | Pending |  |
| 57 | RemoveVehicleComponent | Yes | - | Handled | Pending |  |
| 58 | PlayerHideTextLabel | Yes | - | Handled | Pending | Frees the label string and retires its slot. Duplicate hides are harmless. |
| 59 | SetPlayerChatBubble | Yes | - | Handled | Pending |  |
| 60 | SendGameTimeUpdate | Yes | - | Handled | Pending | Server tick offset for shared visual phases. |
| 61 | ShowDialog | Yes | - | Handled | Partial | Scrolling text, four-column lists and editable input. Font metrics differ. |
| 62 | OnPlayerDialogResponse | - | Yes | Handled | Partial | Zero-based rows and first-cell colour stripping. Cancelled input stays local. |
| 63 | PlayerDestroyPickup | Yes | - | Handled | Pending | Delete the matching ID and cancel unsent pickup contact. |
| 65 | LinkVehicleToInterior | Yes | - | Handled | Pending | Keep streamed state while filtering rendering, collision and shots by interior. |
| 66 | SetPlayerArmour | Yes | - | Handled | Pending |  |
| 67 | SetPlayerArmedWeapon | Yes | - | Handled | Pending |  |
| 68 | SetSpawnInfo | Yes | - | Handled | Pending | Future spawn team, skin, transform and weapons survive a denied class. |
| 69 | SetPlayerTeam | Yes | - | Handled | Pending |  |
| 70 | PutPlayerInVehicle | Yes | - | Handled | Pending |  |
| 71 | RemovePlayerFromVehicle | Yes | - | Handled | Pending |  |
| 72 | SetPlayerColor | Yes | - | Handled | Pending |  |
| 73 | SendGameText | Yes | - | Handled | Pending |  |
| 74 | ForcePlayerClassSelection | Yes | - | Handled | Pending |  |
| 75 | AttachObjectToPlayer | Yes | - | Handled | Pending |  |
| 76 | PlayerInitMenu | Yes | - | Handled | Pending | Fixed-width labels, one or two columns and 12 row flags. |
| 77 | PlayerShowMenu | Yes | - | Handled | Pending | Reuses cached definitions and selects the first enabled row. |
| 78 | PlayerHideMenu | Yes | - | Handled | Pending | Closes the matching menu without a player exit event. |
| 79 | CreateExplosion | Yes | - | Handled | Pending |  |
| 80 | ShowPlayerNameTagForPlayer | Yes | - | Handled | Pending |  |
| 81 | AttachCameraToObject | Yes | - | Handled | Partial | Promotes queued camera targets and parents. Samples the shared object pose. |
| 82 | InterpolateCamera | Yes | - | Handled | Partial | Independent eased eye and target tracks, with nonpositive durations ignored. |
| 83 | PlayerBeginTextDrawSelect / OnPlayerSelectTextDraw | Yes | Yes | Handled | Partial | Highest selectable ID wins on mouse release. Only the active target is highlighted. |
| 84 | SetPlayerObjectMaterial | Yes | - | Handled | Partial | 16 paged overrides per object survive queue swaps. RPC 84 and inline materials use local font aliases and extensionless TXD names. Linux and updated Vita/3DS packs also resolve the source model dictionary. Missing assets retain fallbacks. |
| 85 | StopFlashGangZone | Yes | - | Handled | Pending |  |
| 86 | ApplyPlayerAnimation | Yes | - | Handled | Partial | All 1812 indexed clips passed the Linux loader test. FishingIdle requires SAMP/SAMP.img. |
| 87 | ClearPlayerTasks | Yes | - | Handled | Partial | Clear clip flags and gait. Reject stale movement after cancellation. |
| 88 | SetPlayerSpecialAction | Yes | - | Handled | Partial | SCM 0AFD and 0B62. Hand offsets, wrist-aligned cuffs, gait overlays, transitions and loop-only action 68 particles. Requires local models.
| 89 | SetPlayerFightingStyle | Yes | - | Handled | Pending |  |
| 90 | SetPlayerVelocity | Yes | - | Handled | Pending |  |
| 91 | SetVehicleVelocity | Yes | - | Handled | Pending |  |
| 93 | SendClientMessage | Yes | - | Handled | Partial | Inline RGB changes survive wrapping. Line breaks depend on the viewport. |
| 94 | SetPlayerWorldTime | Yes | - | Handled | Pending |  |
| 95 | PlayerCreatePickup | Yes | - | Handled | Pending | 4096 paged slots including legacy drops. Render up to 128 nearby items within 90 m. |
| 96 | SCMEvent | Yes | Yes | Handled | Pending | SCM 0AFC triggers shop entry and exit. Passengers follow the driver. SCM 06ED, 0229 and 06E7 sync tuning changes. |
| 97 | DestroyWeaponPickup | Yes | - | Handled | Pending | Legacy one-byte owner. Regular server pickups use RPC 63. |
| 98 | SetVehicleTyreStatus | Yes | - | Handled | Pending |  |
| 99 | MoveObject | Yes | - | Handled | Partial | Shortest quaternion arc with all axes enabled. Zero-distance moves finish immediately and ordered edits use receive time. |
| 101 | PlayerRequestChatMessage / PlayerChatMessage | Yes | Yes | Handled | Partial | Capture the sender colour at receipt and reset the body colour. Local font metrics determine wrapping. |
| 102 | ServerStats | Yes | - | Handled | Pending | Legacy 32-bit counter layout only (196 or 200 bytes). |
| 103 | ClientCheck | Yes | Yes | Partial | Pending | Type 2 samples native player or occupied vehicle physics and SCM proofs. Unrepresented solver bits stay clear. Type 72 reports uptime. Checksums for Windows process memory (5, 69) and runtime model or collision structures (70, 71) remain unsupported. |
| 104 | EnableStuntBonusForPlayer | Yes | - | Handled | Pending |  |
| 105 | PlayerTextDrawSetString | Yes | - | Handled | Partial | Updates retain selection and layout settings. Font metrics differ. |
| 106 | SetVehicleDamageStatus | Yes | Yes | Handled | Pending | Live bumper and hinge removal emits debris once. Initial snapshots only set damage. Rear doors have no damage byte. |
| 107 | SetCheckpoint | Yes | - | Handled | Pending |  |
| 108 | ShowGangZone | Yes | - | Handled | Pending | 1024 paged radar zones with slot reuse, colour updates and server-timed flashing. |
| 111 | ToggleWidescreen | Yes | - | Handled | Pending |  |
| 112 | PlayCrimeReport | Yes | - | Handled | Pending | Scanner voice queue uses GENRL and SCRIPT. Unknown phrases are skipped. |
| 113 | SetPlayerAttachedObject | Yes | - | Handled | Pending |  |
| 115 | OnPlayerGiveTakeDamage | - | Yes | Handled | Partial | Reports hit parts from posed limbs with fallback zones. Preserves fractional damage across integer SCM updates. See packet 206 for lag compensation limitations. |
| 116 | PlayerBeginAttachedObjectEdit / OnPlayerEditAttachedObject | Yes | Yes | Handled | Pending |  |
| 117 | PlayerBeginObjectEdit / OnPlayerEditObject | Yes | Yes | Handled | Pending | Promotes deferred targets. Cancelling a transform preserves incoming materials. |
| 118 | OnPlayerInteriorChange | - | Yes | Handled | Pending | Report each interior transition once. |
| 119 | OnPlayerClickMap | - | Yes | Handled | Pending | Use zero Z outside the loaded exterior collision window. |
| 120 | HideGangZone | Yes | - | Handled | Pending |  |
| 121 | FlashGangZone | Yes | - | Handled | Pending |  |
| 122 | StopObject | Yes | - | Handled | Partial | Use arrival time across ordered gaps, even after local completion. Optional server helper sends final pose via 45/46. |
| 123 | SetVehiclePlate | Yes | - | Handled | Pending | Eight visible GTA plate cells. Embedded colour tags are stripped. |
| 124 | TogglePlayerSpectating | Yes | - | Handled | Partial | Resets the watched target on enable. Coalesces release with a forced spawn in the same update. |
| 126 | PlayerSpectatePlayer | Yes | - | Handled | Partial | Prioritize watched players and their vehicles. Hold the last view during stream gaps. |
| 127 | PlayerSpectateVehicle | Yes | - | Handled | Partial | Normal, side and fixed cameras use the current network vehicle identity. |
| 128 | PlayerRequestClass / PlayerRequestClassResponse | Yes | Yes | Handled | Pending | Denial keeps the session alive for login, retry or another class. Invalid skins fall back to model 0. Preview requires local models. |
| 129 | PlayerRequestSpawn / PlayerRequestSpawnResponse / ImmediatelySpawnPlayer | Yes | Yes | Handled | Pending | Approval and denial require a pending request. Decision 2 supports server-forced spawn. |
| 130 | ConnectionRejected | Yes | - | Handled | Pending |  |
| 131 | OnPlayerPickUpPickup | - | Yes | Handled | Pending | Sweep plausible motion segments and defer contact when the reliable window is full. |
| 132 | OnPlayerSelectedMenuRow | - | Yes | Handled | Pending | Zero-based first-column row index. |
| 133 | SetPlayerWantedLevel | Yes | - | Handled | Pending |  |
| 134 | PlayerShowTextDraw | Yes | - | Handled | Partial | Draw in ascending ID order. All text styles, replacement spacing, hit areas and model camera presets. Mesh bounds provide fallback framing when COL data is absent.
| 135 | PlayerHideTextDraw | Yes | - | Handled | Partial | Removal releases the slot and moves keyboard focus to another selectable label. |
| 136 | VehicleDeath | - | Yes | Handled | Pending |  |
| 137 | PlayerJoin | Yes | - | Handled | Pending |  |
| 138 | PlayerQuit | Yes | - | Handled | Partial |  |
| 139 | PlayerInit | Yes | - | Handled | Pending | LAN 15 ms, streamed player rate adjustment, death money, vehicle preload hints and mode flags. The stock send rate does not apply the multiplier.
| 140 | OnPlayerExitedMenu | - | Yes | Handled | Pending | Empty payload on user cancellation. |
| 144 | RemovePlayerMapIcon | Yes | - | Handled | Pending |  |
| 145 | SetPlayerAmmo | Yes | - | Handled | Pending |  |
| 146 | SetPlayerGravity | Yes | - | Handled | Pending |  |
| 147 | SetVehicleHealth | Yes | - | Handled | Pending |  |
| 148 | AttachTrailer | Yes | - | Handled | Partial | Active and deferred tractors share hitch state. |
| 149 | DetachTrailer | Yes | - | Handled | Partial | Active and deferred tractors share hitch state. |
| 152 | SetPlayerWeather | Yes | - | Handled | Pending |  |
| 153 | SetPlayerSkin | Yes | - | Handled | Partial | Validated stock skin IDs for local, active and queued players. Extra skins require local SA:MP assets. |
| 154 | OnPlayerExitVehicle / ExitVehicle | Yes | Yes | Handled | Pending | Manual road vehicle bailouts send one exit and sync the rollout on foot. |
| 155 | SendPlayerScoresAndPings / OnPlayerRequestScoresAndPings | Yes | Yes | Handled | Pending |  |
| 156 | SetPlayerInterior | Yes | - | Handled | Pending | Update the active area and reset spatial history on change. |
| 157 | SetPlayerCameraPosition | Yes | - | Handled | Partial | Explicit eye position cancels its motion track and follow target. |
| 158 | SetPlayerCameraLookAt | Yes | - | Handled | Partial | Independent target override. CAMERA_MOVE uses a 500 ms blend from the previous target. |
| 159 | SetVehiclePosition | Yes | - | Handled | Pending |  |
| 160 | SetVehicleZAngle | Yes | - | Handled | Pending |  |
| 161 | SetVehicleParamsForPlayer | Yes | - | Handled | Pending | Objective and door lock (shared SCM 020A state). |
| 162 | SetPlayerCameraBehindPlayer | Yes | - | Handled | Partial | Clear object attachment, tracked target and both interpolation channels. |
| 163 | PlayerStreamOut | Yes | - | Handled | Partial |  |
| 164 | StreamInVehicle | Yes | - | Handled | Partial | Initial interior, 700 vehicles with proximity swaps, protected seats and immediate RPC 70 promotion. Active physics slots remain platform-limited. |
| 165 | StreamOutVehicle | Yes | - | Handled | Partial |  |
| 166 | PlayerDeath | Yes | - | Handled | Pending |  |
| 167 | DisableRemoteVehicleCollisions | Yes | - | Handled | Pending |  |
| 168 | OnPlayerCameraTarget | - | Yes | Handled | Pending |  |
| 170 | SetPlayerCameraTargeting | Yes | - | Handled | Pending |  |
| 171 | ShowActorForPlayer | Yes | - | Handled | Pending | Stock 50 streamed actors, validated skins and reusable slots. Rendering needs the local skin assets. |
| 172 | HideActorForPlayer | Yes | - | Handled | Pending |  |
| 173 | ApplyActorAnimationForPlayer | Yes | - | Handled | Pending | All 1812 indexed clips passed the Linux loader test. FishingIdle requires SAMP/SAMP.img. |
| 174 | ClearActorAnimationsForPlayer | Yes | - | Handled | Pending |  |
| 175 | SetActorFacingAngleForPlayer | Yes | - | Handled | Pending |  |
| 176 | SetActorPosForPlayer | Yes | - | Handled | Pending |  |
| 177 | OnPlayerDamageActor | - | Yes | Handled | Pending |  |
| 178 | SetActorHealthForPlayer | Yes | - | Handled | Pending |  |
| 179 | ModelRequest | Yes | - | Handled | Partial | Up to 512 entries. Global skins and world-filtered objects with verified file reuse and placeholder fallback. Stream embedded COL2–COL4 with base fallback and generate distance LODs. |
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
| 204 | PlayerWeaponsUpdate | - | Yes | Handled | Pending |  |
| 205 | PlayerStatsSync | - | Yes | Handled | Pending |  |
| 206 | PlayerBulletSync | Yes | Yes | Handled | Partial | Lag modes 0–2, rendered player, vehicle and seat frames, articulated hit zones. Match recent seated poses and mode-2 wheel offsets over 400 ms, interpolating continuous samples up to 75 ms apart. Late shots preserve newer weapon selections. Check loaded map geometry and replay moving vehicle and solid prop cover within 25 ms of a matched target pose. Ambiguous timing uses stable cover because the packet lacks a shot timestamp. Stale skeletons use fallback zones. |
| 207 | PlayerFootSync | Yes | Yes | Handled | Partial | Support-local rider offsets, per-axis correction, time-based quaternion SLERP, planar gait speed, control-based movement when clips are absent and queued animation filtering. Adaptive packet-loss recovery differs from native physics. |
| 208 | PlayerMarkersSync | Yes | - | Handled | Pending |  |
| 209 | PlayerUnoccupiedSync | Yes | Yes | Handled | Partial | World angular velocity, right/forward basis, source checks, bounded extrapolation and final stop. |
| 210 | PlayerTrailerSync | Yes | Yes | Handled | Partial | Cab ownership, full trailer motion and SCM hitch fallback after 350 ms without a sample. |
| 211 | PlayerPassengerSync | Yes | Yes | Handled | Partial | Seat anchor, live vehicle transform, cuffed and drive-by flags. Model visibility still applies. |
| 212 | PlayerSpectatorSync | - | Yes | Handled | Partial | Signed axes, button edges and camera position. Local sync interval is 50 ms. |
