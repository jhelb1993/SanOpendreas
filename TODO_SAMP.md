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

## RPCs

158 IDs, 156 handled, 1 partial, 0 open, 1 separate.

| ID | Name | RX | TX | Status | Notes |
|---:|---|---|---|---|---|
| 11 | SetPlayerName | Yes | - | Handled |  |
| 12 | SetPlayerPosition | Yes | - | Handled |  |
| 13 | SetPlayerPositionFindZ | Yes | - | Handled | SCM 02CE on the destination column, including high and underground objects. Falls back to supplied Z on a miss. |
| 14 | SetPlayerHealth | Yes | - | Handled |  |
| 15 | TogglePlayerControllable | Yes | - | Handled |  |
| 16 | PlayerPlaySound | Yes | - | Handled | Ambient tracks and reset, helicopter controls, one replaceable mission voice and SCM 018C effects. Requires matching local samples and DSST tracks.
| 17 | SetWorldBounds | Yes | - | Handled | Exterior player movement only. Streamed objects retain independent coordinates. |
| 18 | GivePlayerMoney | Yes | - | Handled |  |
| 19 | SetPlayerFacingAngle | Yes | - | Handled |  |
| 20 | ResetPlayerMoney | Yes | - | Handled |  |
| 21 | ResetPlayerWeapons | Yes | - | Handled |  |
| 22 | GivePlayerWeapon | Yes | - | Handled |  |
| 23 | OnPlayerClickPlayer | - | Yes | Handled |  |
| 24 | SetVehicleParams | Yes | - | Handled | Four independent windows and six handling-based hinges shared with SCM 095E. |
| 25 | PlayerConnect | - | Yes | Handled |  |
| 26 | OnPlayerEnterVehicle / EnterVehicle | Yes | Yes | Handled |  |
| 27 | PlayerBeginObjectSelect / OnPlayerSelectObject | Yes | Yes | Handled |  |
| 28 | PlayerCancelObjectEdit | Yes | - | Handled |  |
| 29 | SetPlayerTime | Yes | - | Handled |  |
| 30 | TogglePlayerClock | Yes | - | Handled |  |
| 32 | PlayerStreamIn | Yes | - | Handled | 200 peers with distance and spectate priority. Active avatars remain platform-limited. |
| 33 | SetPlayerShopName | Yes | - | Handled | Restaurant and Ammu-Nation menus. No animated clerks or counter triggers. |
| 34 | SetPlayerSkillLevel | Yes | - | Handled |  |
| 35 | SetPlayerDrunkLevel | Yes | - | Handled |  |
| 36 | PlayerShowTextLabel | Yes | - | Handled |  |
| 37 | DisableCheckpoint | Yes | - | Handled |  |
| 38 | SetRaceCheckpoint | Yes | - | Handled |  |
| 39 | DisableRaceCheckpoint | Yes | - | Handled |  |
| 40 | PlayerClose | Yes | - | Handled | Keep transport and roster until the next PlayerInit. |
| 41 | PlayAudioStreamForPlayer | Yes | - | Handled | HTTP(S) MP3, Vorbis, PCM WAV, optional ADTS AAC, redirects, M3U/PLS and unencrypted packed audio or MPEG-TS HLS. Origin consent, retries, volume and spatial attenuation. |
| 42 | StopAudioStreamForPlayer | Yes | - | Handled |  |
| 43 | RemoveBuildingForPlayer | Yes | - | Handled |  |
| 44 | CreateObject | Yes | - | Handled | Up to 2000 retained objects with proximity swaps and separate accessory capacity. Active rendering remains platform limited. |
| 45 | SetObjectPosition | Yes | - | Handled |  |
| 46 | SetObjectRotation | Yes | - | Handled |  |
| 47 | DestroyObject | Yes | - | Handled |  |
| 48 | SetPlayerVirtualWorld | Yes | - | Handled | Select global and current-world downloads. |
| 50 | PlayerRequestCommandMessage / PlayerCommandMessage | Yes | Yes | Handled | Chat and SCM 0AF9 share a bounded command queue. Incoming commands display as text only. |
| 52 | PlayerSpawn | - | Yes | Handled | Acknowledge once when spectator release and forced spawn arrive together. |
| 53 | OnPlayerDeath | - | Yes | Handled |  |
| 54 | NPCConnect | - | Missing | Separate | Bot handshake, outside the player client. |
| 55 | SendDeathMessage | Yes | - | Handled |  |
| 56 | SetPlayerMapIcon | Yes | - | Handled |  |
| 57 | RemoveVehicleComponent | Yes | - | Handled |  |
| 58 | PlayerHideTextLabel | Yes | - | Handled |  |
| 59 | SetPlayerChatBubble | Yes | - | Handled |  |
| 60 | SendGameTimeUpdate | Yes | - | Handled | Server tick offset for shared visual phases. |
| 61 | ShowDialog | Yes | - | Handled | Pre-spawn login, scrolling text and four-column lists. |
| 62 | OnPlayerDialogResponse | - | Yes | Handled | Zero-based list index and first cell without colour tags. Typed text stays literal. |
| 63 | PlayerDestroyPickup | Yes | - | Handled | Delete the matching ID and cancel unsent pickup contact. |
| 65 | LinkVehicleToInterior | Yes | - | Handled | Preserve network state outside the active area. |
| 66 | SetPlayerArmour | Yes | - | Handled |  |
| 67 | SetPlayerArmedWeapon | Yes | - | Handled |  |
| 68 | SetSpawnInfo | Yes | - | Handled | Future spawn team, skin, transform and weapons survive a denied class. |
| 69 | SetPlayerTeam | Yes | - | Handled |  |
| 70 | PutPlayerInVehicle | Yes | - | Handled |  |
| 71 | RemovePlayerFromVehicle | Yes | - | Handled |  |
| 72 | SetPlayerColor | Yes | - | Handled |  |
| 73 | SendGameText | Yes | - | Handled |  |
| 74 | ForcePlayerClassSelection | Yes | - | Handled |  |
| 75 | AttachObjectToPlayer | Yes | - | Handled |  |
| 76 | PlayerInitMenu | Yes | - | Handled | Fixed-width labels, one or two columns and 12 row flags. |
| 77 | PlayerShowMenu | Yes | - | Handled | Reuses cached definitions and selects the first enabled row. |
| 78 | PlayerHideMenu | Yes | - | Handled | Closes the matching menu without a player exit event. |
| 79 | CreateExplosion | Yes | - | Handled |  |
| 80 | ShowPlayerNameTagForPlayer | Yes | - | Handled |  |
| 81 | AttachCameraToObject | Yes | - | Handled | Promotes queued camera targets and their parent chain. |
| 82 | InterpolateCamera | Yes | - | Handled |  |
| 83 | PlayerBeginTextDrawSelect / OnPlayerSelectTextDraw | Yes | Yes | Handled |  |
| 84 | SetPlayerObjectMaterial | Yes | - | Handled | 16 paged overrides per object survive queue swaps. RPC 84 and inline materials use local font aliases and extensionless TXD names. Linux can also resolve the source model dictionary. Missing assets retain fallbacks. |
| 85 | StopFlashGangZone | Yes | - | Handled |  |
| 86 | ApplyPlayerAnimation | Yes | - | Handled | All 1812 indexed clips passed the Linux loader test. FishingIdle requires SAMP/SAMP.img. |
| 87 | ClearPlayerTasks | Yes | - | Handled |  |
| 88 | SetPlayerSpecialAction | Yes | - | Handled | SCM 0AFD and 0B62. Hand offsets, wrist-aligned cuffs, gait overlays, transitions and loop-only action 68 particles. Requires local models.
| 89 | SetPlayerFightingStyle | Yes | - | Handled |  |
| 90 | SetPlayerVelocity | Yes | - | Handled |  |
| 91 | SetVehicleVelocity | Yes | - | Handled |  |
| 93 | SendClientMessage | Yes | - | Handled |  |
| 94 | SetPlayerWorldTime | Yes | - | Handled |  |
| 95 | PlayerCreatePickup | Yes | - | Handled | 4096 paged slots including legacy drops. Render up to 128 nearby items within 90 m. |
| 96 | SCMEvent | Yes | Yes | Handled | SCM 0AFC triggers shop entry and exit. Passengers follow the driver. SCM 06ED, 0229 and 06E7 sync tuning changes. |
| 97 | DestroyWeaponPickup | Yes | - | Handled | Legacy one-byte owner. Regular server pickups use RPC 63. |
| 98 | SetVehicleTyreStatus | Yes | - | Handled |  |
| 99 | MoveObject | Yes | - | Handled |  |
| 101 | PlayerRequestChatMessage / PlayerChatMessage | Yes | Yes | Handled |  |
| 102 | ServerStats | Yes | - | Handled | Legacy 32-bit counter layout only (196 or 200 bytes). |
| 103 | ClientCheck | Yes | Yes | Partial | Type 2 samples native player or occupied vehicle physics and SCM proofs. Unrepresented solver bits stay clear. Type 72 reports uptime. Checksums for Windows process memory (5, 69) and runtime model or collision structures (70, 71) remain unsupported. |
| 104 | EnableStuntBonusForPlayer | Yes | - | Handled |  |
| 105 | PlayerTextDrawSetString | Yes | - | Handled |  |
| 106 | SetVehicleDamageStatus | Yes | Yes | Handled | Live bumper and hinge removal emits debris once. Initial snapshots only set damage. Rear doors have no damage byte. |
| 107 | SetCheckpoint | Yes | - | Handled |  |
| 108 | ShowGangZone | Yes | - | Handled | 1024 paged radar zones with slot reuse, colour updates and server-timed flashing. |
| 111 | ToggleWidescreen | Yes | - | Handled |  |
| 112 | PlayCrimeReport | Yes | - | Handled | Scanner voice queue uses GENRL and SCRIPT. Unknown phrases are skipped. |
| 113 | SetPlayerAttachedObject | Yes | - | Handled |  |
| 115 | OnPlayerGiveTakeDamage | - | Yes | Handled | Reports hit parts from posed limbs with fallback zones. Preserves fractional damage across integer SCM updates. See packet 206 for lag compensation limitations. |
| 116 | PlayerBeginAttachedObjectEdit / OnPlayerEditAttachedObject | Yes | Yes | Handled |  |
| 117 | PlayerBeginObjectEdit / OnPlayerEditObject | Yes | Yes | Handled | Promotes deferred targets. Cancelling a transform preserves incoming materials. |
| 118 | OnPlayerInteriorChange | - | Yes | Handled |  |
| 119 | OnPlayerClickMap | - | Yes | Handled | Use zero Z outside the loaded exterior collision window. |
| 120 | HideGangZone | Yes | - | Handled |  |
| 121 | FlashGangZone | Yes | - | Handled |  |
| 122 | StopObject | Yes | - | Handled |  |
| 123 | SetVehiclePlate | Yes | - | Handled | Eight visible GTA plate cells. Embedded colour tags are stripped. |
| 124 | TogglePlayerSpectating | Yes | - | Handled | Supports pre-spawn cameras and cancels outstanding spawn requests. |
| 126 | PlayerSpectatePlayer | Yes | - | Handled |  |
| 127 | PlayerSpectateVehicle | Yes | - | Handled |  |
| 128 | PlayerRequestClass / PlayerRequestClassResponse | Yes | Yes | Handled | Denial keeps the session alive for login, retry or another class. Invalid skins fall back to model 0. Preview requires local models. |
| 129 | PlayerRequestSpawn / PlayerRequestSpawnResponse / ImmediatelySpawnPlayer | Yes | Yes | Handled | Approval and denial require a pending request. Decision 2 supports server-forced spawn. |
| 130 | ConnectionRejected | Yes | - | Handled |  |
| 131 | OnPlayerPickUpPickup | - | Yes | Handled | Sweep plausible motion segments and defer contact when the reliable window is full. |
| 132 | OnPlayerSelectedMenuRow | - | Yes | Handled | Zero-based first-column row index. |
| 133 | SetPlayerWantedLevel | Yes | - | Handled |  |
| 134 | PlayerShowTextDraw | Yes | - | Handled | All text styles, replacement spacing, hit areas and model camera presets. Mesh bounds provide fallback framing when COL data is absent.
| 135 | PlayerHideTextDraw | Yes | - | Handled |  |
| 136 | VehicleDeath | - | Yes | Handled |  |
| 137 | PlayerJoin | Yes | - | Handled |  |
| 138 | PlayerQuit | Yes | - | Handled |  |
| 139 | PlayerInit | Yes | - | Handled | LAN 15 ms, streamed player rate adjustment, death money, vehicle preload hints and mode flags. The stock send rate does not apply the multiplier.
| 140 | OnPlayerExitedMenu | - | Yes | Handled | Empty payload on user cancellation. |
| 144 | RemovePlayerMapIcon | Yes | - | Handled |  |
| 145 | SetPlayerAmmo | Yes | - | Handled |  |
| 146 | SetPlayerGravity | Yes | - | Handled |  |
| 147 | SetVehicleHealth | Yes | - | Handled |  |
| 148 | AttachTrailer | Yes | - | Handled |  |
| 149 | DetachTrailer | Yes | - | Handled |  |
| 152 | SetPlayerWeather | Yes | - | Handled |  |
| 153 | SetPlayerSkin | Yes | - | Handled | Validated stock skin IDs for local, active and queued players. Extra skins require local SA:MP assets. |
| 154 | OnPlayerExitVehicle / ExitVehicle | Yes | Yes | Handled | Manual road vehicle bailouts send one exit and sync the rollout on foot. |
| 155 | SendPlayerScoresAndPings / OnPlayerRequestScoresAndPings | Yes | Yes | Handled |  |
| 156 | SetPlayerInterior | Yes | - | Handled |  |
| 157 | SetPlayerCameraPosition | Yes | - | Handled |  |
| 158 | SetPlayerCameraLookAt | Yes | - | Handled |  |
| 159 | SetVehiclePosition | Yes | - | Handled |  |
| 160 | SetVehicleZAngle | Yes | - | Handled |  |
| 161 | SetVehicleParamsForPlayer | Yes | - | Handled | Objective and door lock (shared SCM 020A state). |
| 162 | SetPlayerCameraBehindPlayer | Yes | - | Handled |  |
| 163 | PlayerStreamOut | Yes | - | Handled |  |
| 164 | StreamInVehicle | Yes | - | Handled | 700 vehicles with proximity swaps, protected seats and immediate RPC 70 promotion. Active physics slots remain platform-limited. |
| 165 | StreamOutVehicle | Yes | - | Handled |  |
| 166 | PlayerDeath | Yes | - | Handled |  |
| 167 | DisableRemoteVehicleCollisions | Yes | - | Handled |  |
| 168 | OnPlayerCameraTarget | - | Yes | Handled |  |
| 170 | SetPlayerCameraTargeting | Yes | - | Handled |  |
| 171 | ShowActorForPlayer | Yes | - | Handled | Stock 50 streamed actors, validated skins and reusable slots. Rendering needs the local skin assets. |
| 172 | HideActorForPlayer | Yes | - | Handled |  |
| 173 | ApplyActorAnimationForPlayer | Yes | - | Handled | All 1812 indexed clips passed the Linux loader test. FishingIdle requires SAMP/SAMP.img. |
| 174 | ClearActorAnimationsForPlayer | Yes | - | Handled |  |
| 175 | SetActorFacingAngleForPlayer | Yes | - | Handled |  |
| 176 | SetActorPosForPlayer | Yes | - | Handled |  |
| 177 | OnPlayerDamageActor | - | Yes | Handled |  |
| 178 | SetActorHealthForPlayer | Yes | - | Handled |  |
| 179 | ModelRequest | Yes | - | Handled | Up to 512 entries. Stream verified skins and objects with base model fallback. Stream embedded COL2–COL4 with base fallback and generate distance LODs. |
| 181 | RequestDFF | - | Yes | Handled | DFF CRC32. |
| 182 | RequestTXD | - | Yes | Handled | TXD CRC32. |
| 183 | ModelUrl | Yes | - | Handled | HTTP and verified HTTPS on the selected host or opt-in public CDN hosts. Up to five redirects with address checks and no HTTPS downgrade. |
| 184 | FinishDownload | - | Yes | Handled | After size and CRC32 validation. |
| 185 | DownloadCompleted | Yes | - | Handled | Release spawn after acknowledgement. |

## Game packets

12 IDs, 12 handled, 0 partial, 0 open, 0 separate.

| ID | Name | RX | TX | Status | Notes |
|---:|---|---|---|---|---|
| 200 | PlayerVehicleSync | Yes | Yes | Handled | Driver input, distinct brake and handbrake bits, axle steering, three-axis prediction, landing gear and shared thrust/train word. Physics and aircraft visuals remain engine-specific. |
| 201 | PlayerRconCommand | - | Yes | Handled | /rcon sends packet 201 with a 32-bit byte count. Server replies arrive as messages. |
| 203 | PlayerAimSync | Yes | Yes | Handled | Ordered camera vectors, vertical aim, camera metadata and weapon state including remote reloads. Ignore late pre-shot aim. |
| 204 | PlayerWeaponsUpdate | - | Yes | Handled |  |
| 205 | PlayerStatsSync | - | Yes | Handled |  |
| 206 | PlayerBulletSync | Yes | Yes | Handled | Lag modes 0–2, rendered player, vehicle and seat frames, articulated hit zones. Match recent seated poses and mode-2 wheel offsets over 400 ms, interpolating continuous samples up to 75 ms apart. Late shots preserve newer weapon selections. Check loaded map geometry and replay moving vehicle and solid prop cover within 25 ms of a matched target pose. Ambiguous timing uses stable cover because the packet lacks a shot timestamp. Stale skeletons use fallback zones. |
| 207 | PlayerFootSync | Yes | Yes | Handled | Negotiated movement interval, support changes, bounded prediction, small backward correction suppression and animation flags. Clip availability depends on the installed assets. |
| 208 | PlayerMarkersSync | Yes | - | Handled |  |
| 209 | PlayerUnoccupiedSync | Yes | Yes | Handled | World angular velocity, right/forward basis, source checks, bounded extrapolation and final stop. |
| 210 | PlayerTrailerSync | Yes | Yes | Handled | Cab ownership, full trailer motion and SCM hitch fallback after 350 ms without a sample. |
| 211 | PlayerPassengerSync | Yes | Yes | Handled | Seat anchor, live vehicle transform, cuffed and drive-by flags. Model visibility still applies. |
| 212 | PlayerSpectatorSync | - | Yes | Handled |  |
