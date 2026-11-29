# Fast-timers mode (test only)

Engineering reference for the test-only fast-timers mode in the OpenStrand server (`openstrand-server`) and mod (`mod.dll`).
For contributors and maintainers writing or running automated tests. Fast-timers mode shrinks every mod- and
server-controlled interval (polling, refresh, debounce, settle, retry backoff, rate cooldown and heartbeat) to the
smallest safe value so automated live checks do not wait minutes on timers.

- [Enabling and release safeguards](#enabling-and-release-safeguards)
- [Mod and server timers](#mod-and-server-timers)
- [Game-side timers not changed](#game-side-timers-not-changed)

## Enabling and release safeguards

Fast-timers mode is **off by default and refused in release builds**:

- **OpenStrand server (`openstrand-server`):** pass `--test-fast-timers` on the command line (default off). When built with
  `COOP_RELEASE=1` (`-DCOOP_RELEASE`, used by `tools/release.sh`), `openstrand-server --test-fast-timers` exits with status
  `2`, and `world::fastTimers()` / `world::timers()` always return `world::normalTimers()`. Explicit CLI flags
  (`--relay-timeout`, `--broadcast-interval`, `--broadcast-flush`, `--link-every`) still override fast defaults when
  passed.
- **Mod (`mod.dll`):** set `"test_fast_timers": true` in `mod.json` (default `false`). When built with
  `COOP_RELEASE=1` (`-DCOOP_RELEASE`), `parseConfig` throws on `"test_fast_timers": true`, and `mod::setFastTimers()`,
  `mod::fastTimersEnabled()` and `mod::timers()` always return normal timers. The player proxy (`avrt.dll`, built with
  `-DCOOP_PROXY_AVRT`) and release sessions (`redirect/redirect.cpp`) also refuse `"test_fast_timers": true` before
  loading `mod.dll`.
- **Unchanged intervals:** no game-side timer inside `ds.exe` is modified, and no multi-day server retention or pruning
  window (7–180 days) is shortened.

Central definitions live in [`world/fast_timers.h`](../../world/fast_timers.h) (`world::Timers`) and
[`mod/fast_timers.h`](../../mod/fast_timers.h) (`mod::Timers`).

## Mod and server timers

| Name | Normal | Fast | Source |
|---|---:|---:|---|
| `world.chatWaitMinMs` | 2000 ms | 200 ms | `world/world.cpp:343` |
| `world.chatWaitMaxMs` | 10000 ms | 1000 ms | `world/world.cpp:343` |
| `world.chatWindowSeconds` | 10 s | 1 s | `world/world.cpp:363` |
| `world.mapWaitMinMs` | 2000 ms | 200 ms | `world/api.cpp:722` |
| `world.mapWaitMaxMs` | 30000 ms | 2000 ms | `world/api.cpp:722` |
| `world.worldIdsWaitMs` | 60000 ms | 500 ms | `world/api.cpp:247` |
| `world.builtWaitMs` | 3000 ms | 200 ms | `world/api.cpp:298` |
| `world.signsWaitMs` | 3000 ms | 200 ms | `world/api.cpp:335` |
| `world.eventWaitMs` | 2000 ms | 200 ms | `world/api.cpp:648` |
| `world.footpathWaitMs` | 10000 ms | 200 ms | `world/footpaths_world.h:110` |
| `world.vehicleWaitMs` | 3000 ms | 200 ms | `world/api.cpp:1095` |
| `world.cargoWaitMs` | 3000 ms | 200 ms | `world/api.cpp:677` |
| `world.togetherWaitMs` | 5000 ms | 200 ms | `world/api.cpp:572` |
| `world.pinsWaitMs` | 3000 ms | 200 ms | `world/api.cpp:760` |
| `world.boardWaitMs` | 10000 ms | 200 ms | `world/world.cpp:325` |
| `world.boardPutCooldownSeconds` | 10 s | 1 s | `world/world.cpp:319` |
| `world.handoverWaitLiveMs` | 500 ms | 100 ms | `world/api.cpp:1140` |
| `world.handoverWaitIdleMs` | 2000 ms | 200 ms | `world/api.cpp:1140` |
| `world.coloursWaitMs` | 5000 ms | 200 ms | `world/world.cpp:291` |
| `world.dashboardWaitMs` | 3000 ms | 500 ms | `world/dashboard.cpp:57` |
| `world.travelCooldownCapSeconds` | 3600 s (policy default 60 s) | 1 s | `world/travel.cpp:75` |
| `world.relayTimeoutMs` | 10000 ms | 3000 ms | `world/relay.h:174` |
| `world.relayIntervalMs` | 200 ms | 50 ms | `world/relay.h:175` |
| `world.relayFlushMs` | 25 ms | 5 ms | `world/relay.h:176` |
| `world.relayFightSilentMs` | 3000 ms | 2500 ms | `world/relay.h:177` |
| `world.relayTickMs` | 250 ms | 50 ms | `world/main.cpp:416` |
| `world.relaySpottedMs` | 1000 ms | 200 ms | `world/relay.cpp:387` |
| `world.relayFetchEveryMs` | 250 ms | 50 ms | `world/relay.cpp:582` |
| `world.relayFightOfferEveryMs` | 900 ms | 200 ms | `world/relay.cpp:813` |
| `world.relaySteerEveryMs` | 400 ms | 100 ms | `world/relay.cpp:627` |
| `world.relayActEveryMs` | 50 ms | 20 ms | `world/relay.cpp` (`Relay::act`) |
| `world.relaySignalEveryMs` | 500 ms | 100 ms | `world/relay.cpp:660` |
| `world.relayMarkEveryMs` | 2000 ms | 200 ms | `world/relay.cpp:600` |
| `world.relayRaceEveryMs` | 10000 ms | 1000 ms | `world/relay.cpp:702` |
| `world.linkHelloMs` | 500 ms | 100 ms | `world/relay.cpp:1195` |
| `world.linkListsMs` | 500 ms | 100 ms | `world/relay.cpp:1214` |
| `world.linkSilentMs` | 3000 ms | 2000 ms | `world/relay.cpp:1186` |
| `world.linkReportMs` | 5000 ms | 1000 ms | `world/relay.cpp:1224` |
| `world.linkEverySeconds` | 5 s | 1 s | `world/main.cpp:587` |
| `world.linkFullEverySeconds` | 600 s | 10 s | `world/link.cpp:38` |
| `world.idleExitPollSeconds` | 5 s | 1 s | `world/main.cpp:649` |
| `mod.strandPollMs` | 5000 ms | 200 ms | `mod/strand_notices.cpp:130` |
| `mod.strandBackoffMs` | 30000 ms | 1000 ms | `mod/strand_notices.cpp:133` |
| `mod.lostCargoPollMs` | 10000 ms | 200 ms | `mod/lostcargo.cpp:67` |
| `mod.lostCargoBackoffMs` | 60000 ms | 1000 ms | `mod/lostcargo.cpp:68` |
| `mod.serverWorldRetryMs` | 5000 ms | 250 ms | `mod/serverworld.cpp:129` |
| `mod.serverWorldSlowRetryMs` | 30000 ms | 1000 ms | `mod/serverworld.cpp:129` |
| `mod.serverWorldMinWaitMs` | 5000 ms | 200 ms | `mod/serverworld.cpp:131` |
| `mod.serverWorldMaxWaitMs` | 600000 ms | 5000 ms | `mod/serverworld.cpp:131` |
| `mod.chatPollMs` | 2000 ms | 200 ms | `mod/chat.cpp:68` |
| `mod.chatBackoffMs` | 15000 ms | 1000 ms | `mod/chat.cpp:71` |
| `mod.chatMaxWaitMs` | 10000 ms | 1000 ms | `mod/chat.cpp:61` |
| `mod.mapIconsPollMs` | 2000 ms | 200 ms | `mod/mapicons.cpp:79` |
| `mod.mapIconsBackoffMs` | 15000 ms | 1000 ms | `mod/mapicons.cpp:79` |
| `mod.mapIconsMaxWaitMs` | 30000 ms | 2000 ms | `mod/mapicons.cpp:74` |
| `mod.coloursPollMs` | 5000 ms | 200 ms | `mod/colours.cpp:44` |
| `mod.coloursBackoffMs` | 15000 ms | 1000 ms | `mod/colours.cpp:44` |
| `mod.boardWaitMs` | 10000 ms | 200 ms | `mod/board.cpp:118` |
| `mod.boardReadMs` | 1000 ms | 200 ms | `mod/mod.cpp:3805` |
| `mod.groupMarkersLookMs` | 1000 ms | 200 ms | `mod/mod.cpp:3775` |
| `mod.groupMarkersGapMs` | 1000 ms | 200 ms | `mod/groupmarkers.cpp:51` |
| `mod.groupMarkersRefreshMs` | 20000 ms | 2000 ms | `mod/groupmarkers.cpp:45` |
| `mod.groupMarkersReadMs` | 3000 ms | 200 ms | `mod/groupmarkers.cpp:120` |
| `mod.groupMarkersFailMs` | 10000 ms | 1000 ms | `mod/groupmarkers.cpp:121` |
| `mod.groupMarkersMaxWaitMs` | 30000 ms | 2000 ms | `mod/groupmarkers.cpp:142` |
| `mod.groupFootpathsWaitMinMs` | 2000 ms | 200 ms | `mod/groupfootpaths.cpp:47` |
| `mod.groupFootpathsWaitMaxMs` | 120000 ms | 2000 ms | `mod/groupfootpaths.cpp:47` |
| `mod.groupFootpathsFailWaitMs` | 10000 ms | 1000 ms | `mod/groupfootpaths.cpp:57` |
| `mod.groupFootpathsCooldownMs` | 60000 ms | 2000 ms | `mod/groupfootpaths.cpp:69` |
| `mod.groupFootpathsStepMs` | 1000 ms | 200 ms | `mod/mod.cpp:5011` |
| `mod.groupEventsWaitMinMs` | 1000 ms | 200 ms | `mod/groupevents.cpp:16` |
| `mod.groupEventsWaitMaxMs` | 60000 ms | 2000 ms | `mod/groupevents.cpp:16` |
| `mod.groupEventsFailWaitMs` | 10000 ms | 1000 ms | `mod/groupevents.cpp:53` |
| `mod.groupCargoWaitMinMs` | 1000 ms | 200 ms | `mod/groupcargo.cpp:16` |
| `mod.groupCargoWaitMaxMs` | 60000 ms | 2000 ms | `mod/groupcargo.cpp:16` |
| `mod.groupCargoFailWaitMs` | 10000 ms | 1000 ms | `mod/groupcargo.cpp:30` |
| `mod.groupSignsWaitMinMs` | 1000 ms | 200 ms | `mod/groupsigns.cpp:39` |
| `mod.groupSignsWaitMaxMs` | 60000 ms | 2000 ms | `mod/groupsigns.cpp:39` |
| `mod.groupSignsFailWaitMs` | 10000 ms | 1000 ms | `mod/groupsigns.cpp:69` |
| `mod.groupSignsRetryMs` | 10000 ms | 1000 ms | `mod/groupsigns.cpp:142` |
| `mod.groupSignsStepMs` | 1000 ms | 200 ms | `mod/mod.cpp:2240` |
| `mod.liveBuildWaitMinMs` | 1000 ms | 200 ms | `mod/livebuild.cpp:45` |
| `mod.liveBuildWaitMaxMs` | 60000 ms | 2000 ms | `mod/livebuild.cpp:45` |
| `mod.liveBuildFailWaitMs` | 10000 ms | 1000 ms | `mod/livebuild.cpp:71` |
| `mod.liveBuildRetryMs` | 10000 ms | 1000 ms | `mod/livebuild.cpp:141` |
| `mod.liveBuildStepMs` | 1000 ms | 200 ms | `mod/mod.cpp:2183` |
| `mod.parkedParkAfterMs` | 3000 ms | 500 ms | `mod/parked.cpp:103` |
| `mod.parkedAppearMs` | 6000 ms | 1000 ms | `mod/parked.cpp:122` |
| `mod.parkedWaitMinMs` | 1000 ms | 200 ms | `mod/parked.cpp:19` |
| `mod.parkedWaitMaxMs` | 60000 ms | 2000 ms | `mod/parked.cpp:19` |
| `mod.parkedFailWaitMs` | 10000 ms | 1000 ms | `mod/parked.cpp:40` |
| `mod.handoverWaitMinMs` | 300 ms | 100 ms | `mod/handover.cpp:100` |
| `mod.handoverWaitDefaultMs` | 2000 ms | 200 ms | `mod/handover.cpp:361` |
| `mod.handoverWaitMaxMs` | 60000 ms | 2000 ms | `mod/handover.cpp:100` |
| `mod.handoverQuickCapMs` | 500 ms | 100 ms | `mod/handover.cpp:379` |
| `mod.handoverRemoveWaitMs` | 5000 ms | 1000 ms | `mod/handover.cpp:298` |
| `mod.handoverGiveWaitMs` | 8000 ms | 1500 ms | `mod/handover.cpp:332` |
| `mod.handoverAskAgainMs` | 3000 ms | 500 ms | `mod/handover.cpp:164` |
| `mod.vehicleLoadRemoveWaitMs` | 5000 ms | 1000 ms | `mod/vehicleload.cpp:292` |
| `mod.vehicleLoadMakeWaitMs` | 8000 ms | 1500 ms | `mod/vehicleload.cpp:331` |
| `mod.vehicleLoadLoadWaitMs` | 4000 ms | 1000 ms | `mod/vehicleload.cpp:341` |
| `mod.vehicleLoadFindAgainMs` | 1000 ms | 250 ms | `mod/vehicleload.cpp:307` |
| `mod.vehicleLoadAskAgainMs` | 3000 ms | 500 ms | `mod/vehicleload.cpp:195` |
| `mod.togetherWaitMinMs` | 2000 ms | 200 ms | `mod/together.cpp:83` |
| `mod.togetherWaitMaxMs` | 60000 ms | 2000 ms | `mod/together.cpp:83` |
| `mod.togetherFailWaitMs` | 10000 ms | 1000 ms | `mod/together.cpp:167` |
| `mod.togetherStepMs` | 1000 ms | 200 ms | `mod/mod.cpp:5360` |
| `mod.travelPollOnMs` | 1000 ms | 250 ms | `mod/travel.h:27` |
| `mod.travelOffPollMs` | 10000 ms | 1000 ms | `mod/travel.h:27` |
| `mod.relayHelloMs` | 500 ms | 150 ms | `mod/mod.cpp:382` |
| `mod.relaySilentMs` | 5000 ms | 2000 ms | `mod/mod.cpp:382` |
| `mod.autoContinueFirstAfterMs` | 5000 ms | 500 ms | `mod/auto_continue.h:23` |
| `mod.autoContinueEveryMs` | 2000 ms | 300 ms | `mod/auto_continue.h:24` |
| `mod.onlineRequestEveryMs` | 30000 ms | 2000 ms | `mod/online.cpp:21` |
| `mod.offerStrandSettleMs` | 20000 ms | 1000 ms | `mod/offer_strand.cpp:220` |
| `mod.offerStrandPollMs` | 500 ms | 100 ms | `mod/offer_strand.cpp:246` |
| `mod.offerStrandGapMs` | 1000 ms | 150 ms | `mod/offer_strand.cpp:205` |
| `mod.offerStrandTimeoutMs` | 60000 ms | 10000 ms | `mod/offer_strand.cpp:243` |
| `mod.offerStrandRescanMs` | 60000 ms | 2000 ms | `mod/offer_strand.cpp:267` |
| `mod.ziplinesStepMs` | 5000 ms | 500 ms | `mod/mod.cpp:2268` |
| `mod.groupWearRefreshMs` | 20000 ms | 1000 ms | `mod/groupwear.cpp:20` |
| `mod.groupWearGraceMs` | 60000 ms | 2000 ms | `mod/groupwear.cpp:26` |
| `mod.groupWeatherResendMs` | 20000 ms | 1000 ms | `mod/groupweather.cpp:28` |
| `mod.groupWeatherRenewMs` | 15000 ms | 1000 ms | `mod/groupweather.cpp:46` |
| `mod.weatherRenewMs` | 15000 ms | 1000 ms | `mod/weather.cpp:46` |
| `mod.weatherCheckMs` | 2000 ms | 250 ms | `mod/weather.cpp:33` |
| `mod.environmentPeriodMs` | 30000 ms | 1000 ms | `mod/environment.cpp:112` |
| `mod.groupMulesLookMs` | 200 ms | 100 ms | `mod/mod.cpp:5444` |
| `mod.groupMulesSendMs` | 500 ms | 150 ms | `mod/mod.cpp:5466` |
| `mod.groupMulesClaimStaleMs` | 1500 ms | 600 ms | `mod/groupmules.cpp:60` |
| `mod.groupMulesRetargetMs` | 1000 ms | 250 ms | `mod/groupmules.cpp:167` |
| `mod.enemyPosesSnapHoldMs` | 300 ms | 100 ms | `mod/enemy_poses.cpp:153` |
| `mod.enemyPosesSnapCooldownMs` | 2000 ms | 400 ms | `mod/enemy_poses.cpp:156` |
| `mod.enemyPosesPullIntervalMs` | 500 ms | 150 ms | `mod/enemy_poses.cpp:164` |
| `mod.enemyPosesUnseenCooldownMs` | 1000 ms | 250 ms | `mod/enemy_poses.cpp:129` |
| `mod.enemyPosesStuckMaxMs` | 60000 ms | 5000 ms | `mod/enemy_poses.cpp:94` |
| `mod.fightsRejoinQuietMs` | 10000 ms | 1000 ms | `mod/fights.cpp:155` |
| `mod.fightsReportAgainMs` | 1000 ms | 250 ms | `mod/fights.cpp:293` |
| `mod.storyBossHandOffHoldMs` | 2000 ms | 400 ms | `mod/storyboss.cpp:443` |
| `mod.storyBossHandOffCooldownMs` | 5000 ms | 1000 ms | `mod/storyboss.cpp:435` |
| `mod.storyBossRejoinQuietMs` | 3000 ms | 500 ms | `mod/storyboss.cpp:420` |
| `mod.storyBossStartGraceMs` | 30000 ms | 10000 ms | `mod/storyboss.cpp:594` (a bare `BossBattle`, or an enabled human boss not spawned yet, is refused this long after the last loading/cutscene look; the game's own start-up after those flags must fit in it) |
| `mod.groupReplayAfterFightMs` | 10000 ms | 1000 ms | `mod/groupreplay.cpp:116` |
| `mod.groupReplaySayEveryMs` | 1000 ms | 250 ms | `mod/groupreplay.cpp:96` |
| `mod.groupReplayRepeatMs` | 4000 ms | 1000 ms | `mod/groupreplay.cpp:96` |
| `mod.groupOrdersJoinSettleMs` | 15000 ms | 3000 ms | `mod/grouporders.cpp:94` |
| `mod.groupScanSendGapMs` | 4000 ms | 500 ms | `mod/groupscan.cpp:78` |
| `mod.groupSignalsCallGapMs` | 8000 ms | 1000 ms | `mod/groupsignals.cpp:114` |
| `mod.groupSignalsVoiceGapMs` | 4000 ms | 1000 ms | `mod/groupsignals.cpp:124` |
| `mod.rescueAskEveryMs` | 3000 ms | 500 ms | `mod/rescue.cpp:51` |
| `mod.rescueReceiveEveryMs` | 10000 ms | 1000 ms | `mod/rescue.cpp:87` |
| `mod.carryAnswerWaitMs` | 5000 ms | 1000 ms | `mod/carryplayer.cpp:182` |
| `mod.carryHoldEveryMs` | 8000 ms | 1000 ms | `mod/carryplayer.cpp:188` |
| `mod.carryHoldLostMs` | 20000 ms | 3000 ms | `mod/carryplayer.cpp:195` |
| `mod.carryEndAgainMs` | 1000 ms | 250 ms | `mod/carryplayer.cpp:84` |
| `mod.testModeGapMs` | 5000 ms | 500 ms | `mod/testmode.cpp:57` |
| `mod.rosterRefreshMs` | 500 ms | 150 ms | `mod/roster.cpp:255` |
| `mod.rosterSettleMs` | 2000 ms | 400 ms | `mod/roster.cpp:255` |
| `mod.noticeGapMs` | 2500 ms | 300 ms | `mod/notice.cpp:178` |
| `mod.noticeRetryMs` | 1000 ms | 200 ms | `mod/notice.cpp:193` |
| `mod.groupRoadsStepMs` | 10000 ms | 500 ms | `mod/mod.cpp:4906` |
| `mod.groupMaterialsStepMs` | 2000 ms | 250 ms | `mod/mod.cpp:4936` |
| `mod.groupMaterialsSettleMs` | 10000 ms | 1000 ms | `mod/mod.cpp:4946` |
| `mod.groupWearStepMs` | 2000 ms | 250 ms | `mod/mod.cpp:4973` |
| `mod.groupWearSettleMs` | 10000 ms | 1000 ms | `mod/mod.cpp:4987` |
| `mod.levelsStepMs` | 2000 ms | 250 ms | `mod/mod.cpp:5035` |
| `mod.rainCheckStepMs` | 2000 ms | 250 ms | `mod/mod.cpp:5066` |
| `mod.groupOrdersStepMs` | 1000 ms | 200 ms | `mod/mod.cpp:5277` |
| `mod.groupVoidoutsStepMs` | 1000 ms | 200 ms | `mod/mod.cpp:5313` |
| `mod.groupEnemyStepMs` | 500 ms | 150 ms | `mod/mod.cpp:5391` |
| `mod.groupEnemySettleMs` | 10000 ms | 1000 ms | `mod/mod.cpp:5415` |
| `mod.btSettleMs` | 10000 ms | 1000 ms | `mod/mod.cpp:4726` |
| `mod.enemySettleMs` | 10000 ms | 1000 ms | `mod/mod.cpp:4880` |
| `mod.roadSettleMs` | 8000 ms | 1000 ms | `mod/mod.cpp:4622` |
| `mod.rewardSettleMs` | 8000 ms | 1000 ms | `mod/mod.cpp:4576` |
| `mod.gearSettleMs` | 8000 ms | 1000 ms | `mod/mod.cpp:6266` |
| `mod.wornReadMs` | 1000 ms | 250 ms | `mod/mod.cpp:6268` |
| `mod.outfitReadMs` | 1000 ms | 250 ms | `mod/mod.cpp:6278` |
| `mod.progressWaitMs` | 20000 ms | 2000 ms | `mod/mod.cpp:6565` |
| `mod.cargoFullScanMs` | 4000 ms | 500 ms | `mod/mod.cpp:808` |
| `mod.orderReadMs` | 1000 ms | 200 ms | `mod/mod.cpp:4503` |
| `mod.rewardReadMs` | 1000 ms | 200 ms | `mod/mod.cpp:4587` |
| `mod.roadReadMs` | 1000 ms | 200 ms | `mod/mod.cpp:4625` |
| `mod.voidReadMs` | 1000 ms | 200 ms | `mod/mod.cpp:4666` |
| `mod.storyLookIdleMs` | 5000 ms | 500 ms | `mod/mod.cpp:4416` |
| `mod.relayStatusLogMs` | 10000 ms | 2000 ms | `mod/mod.cpp:470` |

## Game-side timers not changed

Fast-timers mode does not touch timers inside `ds.exe`. Live checks that rely on the game's own online managers still
wait on these intervals (offsets for supported build 13300582 from [`mod/game_offsets.md`](../../mod/game_offsets.md)):

- Shared lockers and lost cargo (`findMissions` / `getOrderedMissions`)
  - Game timer: `600 s` (`0x927c0` ms at `M+0x448`, or `DSNetworkParam::MissionsUpdateIntervalMsec +0x74` × 1000)
  - Reference: `mod/game_offsets.md:6627,6729,6766`
  - Early trigger (not active in fast-timers): Game function `0x347d110(holder, 1, 0)` (called on facility arrival at
    `0x3350577`; requires a valid current place from `0x2f496f0([0x7bfdff0])`, signed-in byte `M+0x46c`, and no pending
    find at `M+0x298`). Without a hook or command, leaving and re-entering the facility or loading a save triggers it.
- Auto-pavers / roads (`getHighwayResources` / `devoteHighwayResources`)
  - Game timer: `300 s` (`0x493e0` ms, or `[0x34ba180()+0xc4]` s)
  - Reference: `mod/game_offsets.md:6428`
  - Early trigger (not active in fast-timers): Connecting a new area asks immediately for that area's pavers; in code,
    resetting the highway manager's timer or invoking its request sender on the game thread (not wrapped). `group_roads`
    (`mod/roadshare.h`) applies server-known paver contributions directly without waiting for `getHighwayResources`.
- Footpaths (`findQpidObjects` for `ro`)
  - Game timer: `300 s` (`R+0x3620` against clock `0x2f30fd0` in idle tick `0x349f5d0`), plus moving to a new nearest
    construction (`R+0x3618`)
  - Reference: `mod/game_offsets.md:7677-7690`
  - Early trigger (not active in fast-timers): Triggered early by `group_footpaths` (`mod/groupfootpaths.h`): setting
    `R+0x3611` (`AskAgainAt`) to `1` while `R+0x3038 == 0` makes the next idle tick ask immediately. Fast-timers shrinks
    the mod cooldown from `60 s` to `2 s` and the server/mod poll from `10 s` to `200 ms`.
- Footpaths removal (`deleteRoads`)
  - Game timer: `30 s` after the first road id is queued (`R+0x35b8`, state 9, sender `0x34a3ca3`)
  - Reference: `mod/game_offsets.md:7712`
  - Early trigger (not active in fast-timers): No early trigger wrapped; would require zeroing/expiring `R+0x35b8` on
    the game thread.
- Like history and pending likes (`getLikeHistory` / `sendLike`)
  - Game timer: `DSNetworkParam +0xd8` × 1000 at `0x2e1b839` (~60 s after sign-in)
  - Reference: `mod/game_offsets.md:7755`
  - Early trigger (not active in fast-timers): Already shortened to `3000 ms` when `build_social`
    (`mod/structure_social.cpp`) is enabled; fast-timers does not alter this game patch.
- Strand contracts (`setStrand` / `getRelationships`)
  - Game timer: `DSNetworkParam +0x50` (`StrandUpdateIntervalSec` × 1000 at `0x34a9b75`) and `+0x54`
    (`StrandSendIntervalSec`) in manager update `0x34a9a50`
  - Reference: `mod/game_offsets.md:8378-8381`
  - Early trigger (not active in fast-timers): Expiring the strand manager's next-update timer or invoking its request
    sender on the game thread when idle (not wrapped). Opening or modifying a contract in the Bridge Links menu sends
    `setStrand` immediately.
- Rankings (`getRankingSchedules`, `putRankingRecords`, `updateRankingRecords`, `getPlayerRankingRecords`,
  `getLatestRank`)
  - Game timer: `300 s` (`0x493e0` ms) in online ranking manager update `0x349db10` (manager size `0x470`, ctor
    `0x349cc40`)
  - Reference: `mod/game_offsets.md:8398-8399`
  - Early trigger (not active in fast-timers): Calling the ranking manager's senders (`0x349d620` schedules, `0x349de20`
    put, `0x349d410` player records, `0x349d220` latest rank) or expiring its timer on the game thread (unverified, not
    wrapped).
- Area structures and signs (`findQpidObjects`)
  - Game timer: Sent only on area load / area change (no periodic timer)
  - Reference: `mod/game_offsets.md:5637`
  - Early trigger (not active in fast-timers): Bypassed by `build_received` (`mod/livebuild.h` polling `/coop/built`)
    and `group_signs` (`mod/groupsigns.h` polling `/coop/signs`), which fast-timers shrinks from `3 s` + `1 s` step to
    `200 ms` + `200 ms`.
- Wasted cargo (`getWastedBaggages`)
  - Game timer: Sent on save load / area entry; periodic interval unknown
  - Reference: `mod/game_offsets.md:6696`
  - Early trigger (not active in fast-timers): Reloading or entering the area triggers a fresh request; no periodic
    trigger wrapped.
- Unuploaded structure `createObject` retry
  - Game timer: ~40 s while porter is within 15 m
  - Reference: [VERIFICATION.md](../VERIFICATION.md#offering-the-existing-strand-to-our-server)
  - Early trigger (not active in fast-timers): Bypassed by `offer_strand` (`0x2c9ed40` / `0x3484f80`), whose
    settle/rescan timers fast-timers shrinks from `20 s`/`60 s` to `1 s`/`2 s`.
