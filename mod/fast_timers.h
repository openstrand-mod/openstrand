#pragma once
// TEST-ONLY fast-timers table for the co-op mod (config key test_fast_timers, default off; refused/ignored in
// COOP_RELEASE and in the player proxy avrt.dll). Shrinks every mod-controlled polling, refresh, debounce, retry
// backoff, settle, cooldown, and heartbeat interval to the smallest safe value for live smokes. Never changes
// any timer of the game itself.
#include <atomic>
#include <cstdint>
namespace mod {
struct Timers {
    // HTTP pollers, couriers, wait clamps, and retry backoffs.
    uint64_t strandPollMs=5000;
    uint64_t strandBackoffMs=30000;
    uint64_t lostCargoPollMs=10000;
    uint64_t lostCargoBackoffMs=60000;
    uint64_t serverWorldRetryMs=5000;
    uint64_t serverWorldSlowRetryMs=30000;
    uint64_t serverWorldMinWaitMs=5000;
    uint64_t serverWorldMaxWaitMs=600000;
    uint64_t chatPollMs=2000;
    uint64_t chatBackoffMs=15000;
    uint64_t chatMaxWaitMs=10000;
    uint64_t mapIconsPollMs=2000;
    uint64_t mapIconsBackoffMs=15000;
    uint64_t mapIconsMaxWaitMs=30000;
    uint64_t coloursPollMs=5000;
    uint64_t coloursBackoffMs=15000;
    uint64_t boardWaitMs=10000;
    uint64_t boardReadMs=1000;
    uint64_t groupMarkersLookMs=1000;
    uint64_t groupMarkersGapMs=1000;
    uint64_t groupMarkersRefreshMs=20000;
    uint64_t groupMarkersReadMs=3000;
    uint64_t groupMarkersFailMs=10000;
    uint64_t groupMarkersMaxWaitMs=30000;
    uint64_t groupFootpathsWaitMinMs=2000;
    uint64_t groupFootpathsWaitMaxMs=120000;
    uint64_t groupFootpathsFailWaitMs=10000;
    uint64_t groupFootpathsCooldownMs=60000;
    uint64_t groupFootpathsStepMs=1000;
    uint64_t groupEventsWaitMinMs=1000;
    uint64_t groupEventsWaitMaxMs=60000;
    uint64_t groupEventsFailWaitMs=10000;
    uint64_t groupCargoWaitMinMs=1000;
    uint64_t groupCargoWaitMaxMs=60000;
    uint64_t groupCargoFailWaitMs=10000;
    uint64_t groupSignsWaitMinMs=1000;
    uint64_t groupSignsWaitMaxMs=60000;
    uint64_t groupSignsFailWaitMs=10000;
    uint64_t groupSignsRetryMs=10000;
    uint64_t groupSignsStepMs=1000;
    uint64_t liveBuildWaitMinMs=1000;
    uint64_t liveBuildWaitMaxMs=60000;
    uint64_t liveBuildFailWaitMs=10000;
    uint64_t liveBuildRetryMs=10000;
    uint64_t liveBuildStepMs=1000;
    uint64_t parkedParkAfterMs=3000;
    uint64_t parkedAppearMs=6000;
    uint64_t parkedWaitMinMs=1000;
    uint64_t parkedWaitMaxMs=60000;
    uint64_t parkedFailWaitMs=10000;
    uint64_t handoverWaitMinMs=300;
    uint64_t handoverWaitDefaultMs=2000;
    uint64_t handoverWaitMaxMs=60000;
    uint64_t handoverQuickCapMs=500;
    uint64_t handoverRemoveWaitMs=5000;
    uint64_t handoverGiveWaitMs=8000;
    uint64_t handoverAskAgainMs=3000;
    uint64_t vehicleLoadRemoveWaitMs=5000;
    uint64_t vehicleLoadMakeWaitMs=8000;
    uint64_t vehicleLoadLoadWaitMs=4000;
    uint64_t vehicleLoadFindAgainMs=1000;
    uint64_t vehicleLoadAskAgainMs=3000;
    uint64_t togetherWaitMinMs=2000;
    uint64_t togetherWaitMaxMs=60000;
    uint64_t togetherFailWaitMs=10000;
    uint64_t togetherStepMs=1000;
    uint64_t travelPollOnMs=1000;
    uint64_t travelOffPollMs=10000;
    // Relay heartbeats (core ClientConfig).
    uint32_t relayHelloMs=500;
    uint32_t relaySilentMs=5000;
    // Mod state-machine intervals, debounces, cooldowns, and retries.
    uint64_t autoContinueFirstAfterMs=5000;
    uint64_t autoContinueEveryMs=2000;
    uint64_t onlineRequestEveryMs=30000;
    uint64_t offerStrandSettleMs=20000;
    uint64_t offerStrandPollMs=500;
    uint64_t offerStrandGapMs=1000;
    uint64_t offerStrandTimeoutMs=60000;
    uint64_t offerStrandRescanMs=60000;
    uint64_t ziplinesStepMs=5000;
    uint64_t groupWearRefreshMs=20000;
    uint64_t groupWearGraceMs=60000;
    uint64_t groupWeatherResendMs=20000;
    uint64_t groupWeatherRenewMs=15000;
    uint64_t weatherRenewMs=15000;
    uint64_t weatherCheckMs=2000;
    uint64_t environmentPeriodMs=30000;
    uint64_t groupMulesLookMs=200;
    uint64_t groupMulesSendMs=500;
    uint64_t groupMulesClaimStaleMs=1500;
    uint64_t groupMulesRetargetMs=1000;
    uint64_t enemyPosesSnapHoldMs=300;
    uint64_t enemyPosesSnapCooldownMs=2000;
    uint64_t enemyPosesPullIntervalMs=500;
    uint64_t enemyPosesUnseenCooldownMs=1000;
    uint64_t enemyPosesStuckMaxMs=60000;
    uint64_t fightsRejoinQuietMs=10000;
    uint64_t fightsReportAgainMs=1000;
    uint64_t storyBossHandOffHoldMs=2000;
    uint64_t storyBossHandOffCooldownMs=5000;
    uint64_t storyBossRejoinQuietMs=3000;
    uint64_t storyBossStartGraceMs=30000;   // storyboss::BossStartGraceMs
    uint64_t groupReplayAfterFightMs=10000;
    uint64_t groupReplaySayEveryMs=1000;
    uint64_t groupReplayRepeatMs=4000;
    uint64_t groupOrdersJoinSettleMs=15000;
    uint64_t groupScanSendGapMs=4000;
    uint64_t groupSignalsCallGapMs=8000;
    uint64_t groupSignalsVoiceGapMs=4000;
    uint64_t rescueAskEveryMs=3000;
    uint64_t rescueReceiveEveryMs=10000;
    uint64_t carryAnswerWaitMs=5000;
    uint64_t carryHoldEveryMs=8000;
    uint64_t carryHoldLostMs=20000;
    uint64_t carryEndAgainMs=1000;
    uint64_t testModeGapMs=5000;
    uint64_t rosterRefreshMs=500;
    uint64_t rosterSettleMs=2000;
    uint64_t noticeGapMs=2500;
    uint64_t noticeRetryMs=1000;
    // mod.cpp game-thread settle and scan cadences.
    uint64_t groupRoadsStepMs=10000;
    uint64_t groupMaterialsStepMs=2000;
    uint64_t groupMaterialsSettleMs=10000;
    uint64_t groupWearStepMs=2000;
    uint64_t groupWearSettleMs=10000;
    uint64_t levelsStepMs=2000;
    uint64_t rainCheckStepMs=2000;
    uint64_t groupOrdersStepMs=1000;
    uint64_t groupVoidoutsStepMs=1000;
    uint64_t groupEnemyStepMs=500;
    uint64_t groupEnemySettleMs=10000;
    uint64_t btSettleMs=10000;
    uint64_t enemySettleMs=10000;
    uint64_t roadSettleMs=8000;
    uint64_t rewardSettleMs=8000;
    uint64_t gearSettleMs=8000;
    uint64_t wornReadMs=1000;
    uint64_t outfitReadMs=1000;
    uint64_t progressWaitMs=20000;
    uint64_t cargoFullScanMs=4000;
    uint64_t orderReadMs=1000;
    uint64_t rewardReadMs=1000;
    uint64_t roadReadMs=1000;
    uint64_t voidReadMs=1000;
    uint64_t storyLookIdleMs=5000;
    uint64_t relayStatusLogMs=10000;
};
inline const Timers& normalTimers(){
    static const Timers t{};
    return t;
}
inline const Timers& fastTimers(){
#ifdef COOP_RELEASE
    return normalTimers();
#else
    static const Timers t{
        /*strandPollMs*/ 200,
        /*strandBackoffMs*/ 1000,
        /*lostCargoPollMs*/ 200,
        /*lostCargoBackoffMs*/ 1000,
        /*serverWorldRetryMs*/ 250,
        /*serverWorldSlowRetryMs*/ 1000,
        /*serverWorldMinWaitMs*/ 200,
        /*serverWorldMaxWaitMs*/ 5000,
        /*chatPollMs*/ 200,
        /*chatBackoffMs*/ 1000,
        /*chatMaxWaitMs*/ 1000,
        /*mapIconsPollMs*/ 200,
        /*mapIconsBackoffMs*/ 1000,
        /*mapIconsMaxWaitMs*/ 2000,
        /*coloursPollMs*/ 200,
        /*coloursBackoffMs*/ 1000,
        /*boardWaitMs*/ 200,
        /*boardReadMs*/ 200,
        /*groupMarkersLookMs*/ 200,
        /*groupMarkersGapMs*/ 200,
        /*groupMarkersRefreshMs*/ 2000,
        /*groupMarkersReadMs*/ 200,
        /*groupMarkersFailMs*/ 1000,
        /*groupMarkersMaxWaitMs*/ 2000,
        /*groupFootpathsWaitMinMs*/ 200,
        /*groupFootpathsWaitMaxMs*/ 2000,
        /*groupFootpathsFailWaitMs*/ 1000,
        /*groupFootpathsCooldownMs*/ 2000,
        /*groupFootpathsStepMs*/ 200,
        /*groupEventsWaitMinMs*/ 200,
        /*groupEventsWaitMaxMs*/ 2000,
        /*groupEventsFailWaitMs*/ 1000,
        /*groupCargoWaitMinMs*/ 200,
        /*groupCargoWaitMaxMs*/ 2000,
        /*groupCargoFailWaitMs*/ 1000,
        /*groupSignsWaitMinMs*/ 200,
        /*groupSignsWaitMaxMs*/ 2000,
        /*groupSignsFailWaitMs*/ 1000,
        /*groupSignsRetryMs*/ 1000,
        /*groupSignsStepMs*/ 200,
        /*liveBuildWaitMinMs*/ 200,
        /*liveBuildWaitMaxMs*/ 2000,
        /*liveBuildFailWaitMs*/ 1000,
        /*liveBuildRetryMs*/ 1000,
        /*liveBuildStepMs*/ 200,
        /*parkedParkAfterMs*/ 500,
        /*parkedAppearMs*/ 1000,
        /*parkedWaitMinMs*/ 200,
        /*parkedWaitMaxMs*/ 2000,
        /*parkedFailWaitMs*/ 1000,
        /*handoverWaitMinMs*/ 100,
        /*handoverWaitDefaultMs*/ 200,
        /*handoverWaitMaxMs*/ 2000,
        /*handoverQuickCapMs*/ 100,
        /*handoverRemoveWaitMs*/ 1000,
        /*handoverGiveWaitMs*/ 1500,
        /*handoverAskAgainMs*/ 500,
        /*vehicleLoadRemoveWaitMs*/ 1000,
        /*vehicleLoadMakeWaitMs*/ 1500,
        /*vehicleLoadLoadWaitMs*/ 1000,
        /*vehicleLoadFindAgainMs*/ 250,
        /*vehicleLoadAskAgainMs*/ 500,
        /*togetherWaitMinMs*/ 200,
        /*togetherWaitMaxMs*/ 2000,
        /*togetherFailWaitMs*/ 1000,
        /*togetherStepMs*/ 200,
        /*travelPollOnMs*/ 250,
        /*travelOffPollMs*/ 1000,
        /*relayHelloMs*/ 150,
        /*relaySilentMs*/ 2000,
        /*autoContinueFirstAfterMs*/ 500,
        /*autoContinueEveryMs*/ 300,
        /*onlineRequestEveryMs*/ 2000,
        /*offerStrandSettleMs*/ 1000,
        /*offerStrandPollMs*/ 100,
        /*offerStrandGapMs*/ 150,
        /*offerStrandTimeoutMs*/ 10000,
        /*offerStrandRescanMs*/ 2000,
        /*ziplinesStepMs*/ 500,
        /*groupWearRefreshMs*/ 1000,
        /*groupWearGraceMs*/ 2000,
        /*groupWeatherResendMs*/ 1000,
        /*groupWeatherRenewMs*/ 1000,
        /*weatherRenewMs*/ 1000,
        /*weatherCheckMs*/ 250,
        /*environmentPeriodMs*/ 1000,
        /*groupMulesLookMs*/ 100,
        /*groupMulesSendMs*/ 150,
        /*groupMulesClaimStaleMs*/ 600,
        /*groupMulesRetargetMs*/ 250,
        /*enemyPosesSnapHoldMs*/ 100,
        /*enemyPosesSnapCooldownMs*/ 400,
        /*enemyPosesPullIntervalMs*/ 150,
        /*enemyPosesUnseenCooldownMs*/ 250,
        /*enemyPosesStuckMaxMs*/ 5000,
        /*fightsRejoinQuietMs*/ 1000,
        /*fightsReportAgainMs*/ 250,
        /*storyBossHandOffHoldMs*/ 400,
        /*storyBossHandOffCooldownMs*/ 1000,
        /*storyBossRejoinQuietMs*/ 500,
        /*storyBossStartGraceMs*/ 10000,
        /*groupReplayAfterFightMs*/ 1000,
        /*groupReplaySayEveryMs*/ 250,
        /*groupReplayRepeatMs*/ 1000,
        /*groupOrdersJoinSettleMs*/ 3000,
        /*groupScanSendGapMs*/ 500,
        /*groupSignalsCallGapMs*/ 1000,
        /*groupSignalsVoiceGapMs*/ 1000,
        /*rescueAskEveryMs*/ 500,
        /*rescueReceiveEveryMs*/ 1000,
        /*carryAnswerWaitMs*/ 1000,
        /*carryHoldEveryMs*/ 1000,
        /*carryHoldLostMs*/ 3000,
        /*carryEndAgainMs*/ 250,
        /*testModeGapMs*/ 500,
        /*rosterRefreshMs*/ 150,
        /*rosterSettleMs*/ 400,
        /*noticeGapMs*/ 300,
        /*noticeRetryMs*/ 200,
        /*groupRoadsStepMs*/ 500,
        /*groupMaterialsStepMs*/ 250,
        /*groupMaterialsSettleMs*/ 1000,
        /*groupWearStepMs*/ 250,
        /*groupWearSettleMs*/ 1000,
        /*levelsStepMs*/ 250,
        /*rainCheckStepMs*/ 250,
        /*groupOrdersStepMs*/ 200,
        /*groupVoidoutsStepMs*/ 200,
        /*groupEnemyStepMs*/ 150,
        /*groupEnemySettleMs*/ 1000,
        /*btSettleMs*/ 1000,
        /*enemySettleMs*/ 1000,
        /*roadSettleMs*/ 1000,
        /*rewardSettleMs*/ 1000,
        /*gearSettleMs*/ 1000,
        /*wornReadMs*/ 250,
        /*outfitReadMs*/ 250,
        /*progressWaitMs*/ 2000,
        /*cargoFullScanMs*/ 500,
        /*orderReadMs*/ 200,
        /*rewardReadMs*/ 200,
        /*roadReadMs*/ 200,
        /*voidReadMs*/ 200,
        /*storyLookIdleMs*/ 500,
        /*relayStatusLogMs*/ 2000
    };
    return t;
#endif
}
namespace detail {
inline std::atomic<bool>& fastTimersFlag(){
#if defined(MUTANT_FAST_TIMERS_DEFAULT_ON) && !defined(COOP_RELEASE)
    static std::atomic<bool> flag{true};
#else
    static std::atomic<bool> flag{false};
#endif
    return flag;
}
}
inline void setFastTimers(bool on){
#ifdef COOP_RELEASE
    (void)on;
    detail::fastTimersFlag().store(false,std::memory_order_release);
#else
    detail::fastTimersFlag().store(on,std::memory_order_release);
#endif
}
inline bool fastTimersEnabled(){
#ifdef COOP_RELEASE
    return false;
#else
    return detail::fastTimersFlag().load(std::memory_order_acquire);
#endif
}
inline const Timers& timers(bool fast){
#ifdef COOP_RELEASE
    (void)fast;
    return normalTimers();
#else
    return fast?fastTimers():normalTimers();
#endif
}
inline const Timers& activeTimers(){
    return timers(fastTimersEnabled());
}
}
