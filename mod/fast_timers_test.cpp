// Unit tests for TEST-ONLY fast-timers mode in the mod (mod/fast_timers.h, config key test_fast_timers).
// Verifies default mode leaves all timers unchanged, fast mode shrinks every mod timer safely,
// and COOP_RELEASE refuses/ignores fast mode.
#include "auto_continue.h"
#include "board.h"
#include "carryplayer.h"
#include "chat.h"
#include "config.h"
#include "enemy_poses.h"
#include "fast_timers.h"
#include "fights.h"
#include "groupcargo.h"
#include "groupevents.h"
#include "groupfootpaths.h"
#include "groupmarkers.h"
#include "groupmules.h"
#include "grouporders.h"
#include "groupreplay.h"
#include "groupscan.h"
#include "groupsignals.h"
#include "groupsigns.h"
#include "groupwear.h"
#include "groupweather.h"
#include "handover.h"
#include "livebuild.h"
#include "lostcargo.h"
#include "mapicons.h"
#include "notice.h"
#include "offer_strand.h"
#include "online.h"
#include "parked.h"
#include "rescue.h"
#include "roster.h"
#include "serverworld.h"
#include "storyboss.h"
#include "strand_notices.h"
#include "testmode.h"
#include "together.h"
#include "travel.h"
#include "vehicleload.h"
#include "weather.h"
#include <cassert>
#include <iostream>

int main(){
    const auto& n=mod::normalTimers();
    const auto& f=mod::fastTimers();

    // Default-off gate (killed by MUTANT_FAST_TIMERS_DEFAULT_ON).
    assert(!mod::fastTimersEnabled());
    assert(mod::activeTimers().strandPollMs==n.strandPollMs);

#ifdef COOP_RELEASE
    // In release builds, setFastTimers(true) is ignored and fastTimers() equals normalTimers().
    mod::setFastTimers(true);
    assert(!mod::fastTimersEnabled());
    assert(f.strandPollMs==n.strandPollMs&&f.lostCargoPollMs==n.lostCargoPollMs&&f.boardWaitMs==n.boardWaitMs&&f.relayHelloMs==n.relayHelloMs);
    unsigned fail=0;
    assert(mod::strand::delayAfter(200,true,fail)==n.strandPollMs);
    assert(mod::lostcargo::delayAfter(200,true,fail)==n.lostCargoPollMs);
    std::cout<<"mod fast-timers release gate passed\n";
    return 0;
#else
    auto checkFaster=[](uint64_t fast,uint64_t normal){assert(fast>0&&fast<normal);};
    checkFaster(f.strandPollMs,n.strandPollMs);
    checkFaster(f.strandBackoffMs,n.strandBackoffMs);
    checkFaster(f.lostCargoPollMs,n.lostCargoPollMs);
    checkFaster(f.lostCargoBackoffMs,n.lostCargoBackoffMs);
    checkFaster(f.serverWorldRetryMs,n.serverWorldRetryMs);
    checkFaster(f.serverWorldSlowRetryMs,n.serverWorldSlowRetryMs);
    checkFaster(f.serverWorldMinWaitMs,n.serverWorldMinWaitMs);
    checkFaster(f.serverWorldMaxWaitMs,n.serverWorldMaxWaitMs);
    checkFaster(f.chatPollMs,n.chatPollMs);
    checkFaster(f.chatBackoffMs,n.chatBackoffMs);
    checkFaster(f.chatMaxWaitMs,n.chatMaxWaitMs);
    checkFaster(f.mapIconsPollMs,n.mapIconsPollMs);
    checkFaster(f.mapIconsBackoffMs,n.mapIconsBackoffMs);
    checkFaster(f.mapIconsMaxWaitMs,n.mapIconsMaxWaitMs);
    checkFaster(f.coloursPollMs,n.coloursPollMs);
    checkFaster(f.coloursBackoffMs,n.coloursBackoffMs);
    checkFaster(f.boardWaitMs,n.boardWaitMs);
    checkFaster(f.boardReadMs,n.boardReadMs);
    checkFaster(f.groupMarkersLookMs,n.groupMarkersLookMs);
    checkFaster(f.groupMarkersGapMs,n.groupMarkersGapMs);
    checkFaster(f.groupMarkersRefreshMs,n.groupMarkersRefreshMs);
    checkFaster(f.groupMarkersReadMs,n.groupMarkersReadMs);
    checkFaster(f.groupMarkersFailMs,n.groupMarkersFailMs);
    checkFaster(f.groupMarkersMaxWaitMs,n.groupMarkersMaxWaitMs);
    checkFaster(f.groupFootpathsWaitMinMs,n.groupFootpathsWaitMinMs);
    checkFaster(f.groupFootpathsWaitMaxMs,n.groupFootpathsWaitMaxMs);
    checkFaster(f.groupFootpathsFailWaitMs,n.groupFootpathsFailWaitMs);
    checkFaster(f.groupFootpathsCooldownMs,n.groupFootpathsCooldownMs);
    checkFaster(f.groupFootpathsStepMs,n.groupFootpathsStepMs);
    checkFaster(f.groupEventsWaitMinMs,n.groupEventsWaitMinMs);
    checkFaster(f.groupEventsWaitMaxMs,n.groupEventsWaitMaxMs);
    checkFaster(f.groupEventsFailWaitMs,n.groupEventsFailWaitMs);
    checkFaster(f.groupCargoWaitMinMs,n.groupCargoWaitMinMs);
    checkFaster(f.groupCargoWaitMaxMs,n.groupCargoWaitMaxMs);
    checkFaster(f.groupCargoFailWaitMs,n.groupCargoFailWaitMs);
    checkFaster(f.groupSignsWaitMinMs,n.groupSignsWaitMinMs);
    checkFaster(f.groupSignsWaitMaxMs,n.groupSignsWaitMaxMs);
    checkFaster(f.groupSignsFailWaitMs,n.groupSignsFailWaitMs);
    checkFaster(f.groupSignsRetryMs,n.groupSignsRetryMs);
    checkFaster(f.groupSignsStepMs,n.groupSignsStepMs);
    checkFaster(f.liveBuildWaitMinMs,n.liveBuildWaitMinMs);
    checkFaster(f.liveBuildWaitMaxMs,n.liveBuildWaitMaxMs);
    checkFaster(f.liveBuildFailWaitMs,n.liveBuildFailWaitMs);
    checkFaster(f.liveBuildRetryMs,n.liveBuildRetryMs);
    checkFaster(f.liveBuildStepMs,n.liveBuildStepMs);
    checkFaster(f.parkedParkAfterMs,n.parkedParkAfterMs);
    checkFaster(f.parkedAppearMs,n.parkedAppearMs);
    checkFaster(f.parkedWaitMinMs,n.parkedWaitMinMs);
    checkFaster(f.parkedWaitMaxMs,n.parkedWaitMaxMs);
    checkFaster(f.parkedFailWaitMs,n.parkedFailWaitMs);
    checkFaster(f.handoverWaitMinMs,n.handoverWaitMinMs);
    checkFaster(f.handoverWaitDefaultMs,n.handoverWaitDefaultMs);
    checkFaster(f.handoverWaitMaxMs,n.handoverWaitMaxMs);
    checkFaster(f.handoverQuickCapMs,n.handoverQuickCapMs);
    checkFaster(f.handoverRemoveWaitMs,n.handoverRemoveWaitMs);
    checkFaster(f.handoverGiveWaitMs,n.handoverGiveWaitMs);
    checkFaster(f.handoverAskAgainMs,n.handoverAskAgainMs);
    checkFaster(f.vehicleLoadRemoveWaitMs,n.vehicleLoadRemoveWaitMs);
    checkFaster(f.vehicleLoadMakeWaitMs,n.vehicleLoadMakeWaitMs);
    checkFaster(f.vehicleLoadLoadWaitMs,n.vehicleLoadLoadWaitMs);
    checkFaster(f.vehicleLoadFindAgainMs,n.vehicleLoadFindAgainMs);
    checkFaster(f.vehicleLoadAskAgainMs,n.vehicleLoadAskAgainMs);
    checkFaster(f.togetherWaitMinMs,n.togetherWaitMinMs);
    checkFaster(f.togetherWaitMaxMs,n.togetherWaitMaxMs);
    checkFaster(f.togetherFailWaitMs,n.togetherFailWaitMs);
    checkFaster(f.togetherStepMs,n.togetherStepMs);
    checkFaster(f.travelPollOnMs,n.travelPollOnMs);
    checkFaster(f.travelOffPollMs,n.travelOffPollMs);
    checkFaster(f.relayHelloMs,n.relayHelloMs);
    checkFaster(f.relaySilentMs,n.relaySilentMs);
    checkFaster(f.autoContinueFirstAfterMs,n.autoContinueFirstAfterMs);
    checkFaster(f.autoContinueEveryMs,n.autoContinueEveryMs);
    checkFaster(f.onlineRequestEveryMs,n.onlineRequestEveryMs);
    checkFaster(f.offerStrandSettleMs,n.offerStrandSettleMs);
    checkFaster(f.offerStrandPollMs,n.offerStrandPollMs);
    checkFaster(f.offerStrandGapMs,n.offerStrandGapMs);
    checkFaster(f.offerStrandTimeoutMs,n.offerStrandTimeoutMs);
    checkFaster(f.offerStrandRescanMs,n.offerStrandRescanMs);
    checkFaster(f.ziplinesStepMs,n.ziplinesStepMs);
    checkFaster(f.groupWearRefreshMs,n.groupWearRefreshMs);
    checkFaster(f.groupWearGraceMs,n.groupWearGraceMs);
    checkFaster(f.groupWeatherResendMs,n.groupWeatherResendMs);
    checkFaster(f.groupWeatherRenewMs,n.groupWeatherRenewMs);
    checkFaster(f.weatherRenewMs,n.weatherRenewMs);
    checkFaster(f.weatherCheckMs,n.weatherCheckMs);
    checkFaster(f.environmentPeriodMs,n.environmentPeriodMs);
    checkFaster(f.groupMulesLookMs,n.groupMulesLookMs);
    checkFaster(f.groupMulesSendMs,n.groupMulesSendMs);
    checkFaster(f.groupMulesClaimStaleMs,n.groupMulesClaimStaleMs);
    checkFaster(f.groupMulesRetargetMs,n.groupMulesRetargetMs);
    checkFaster(f.enemyPosesSnapHoldMs,n.enemyPosesSnapHoldMs);
    checkFaster(f.enemyPosesSnapCooldownMs,n.enemyPosesSnapCooldownMs);
    checkFaster(f.enemyPosesPullIntervalMs,n.enemyPosesPullIntervalMs);
    checkFaster(f.enemyPosesUnseenCooldownMs,n.enemyPosesUnseenCooldownMs);
    checkFaster(f.enemyPosesStuckMaxMs,n.enemyPosesStuckMaxMs);
    checkFaster(f.fightsRejoinQuietMs,n.fightsRejoinQuietMs);
    checkFaster(f.fightsReportAgainMs,n.fightsReportAgainMs);
    checkFaster(f.storyBossHandOffHoldMs,n.storyBossHandOffHoldMs);
    checkFaster(f.storyBossHandOffCooldownMs,n.storyBossHandOffCooldownMs);
    checkFaster(f.storyBossRejoinQuietMs,n.storyBossRejoinQuietMs);
    checkFaster(f.storyBossStartGraceMs,n.storyBossStartGraceMs);
    assert(n.storyBossStartGraceMs==mod::storyboss::BossStartGraceMs);
    checkFaster(f.groupReplayAfterFightMs,n.groupReplayAfterFightMs);
    checkFaster(f.groupReplaySayEveryMs,n.groupReplaySayEveryMs);
    checkFaster(f.groupReplayRepeatMs,n.groupReplayRepeatMs);
    checkFaster(f.groupOrdersJoinSettleMs,n.groupOrdersJoinSettleMs);
    checkFaster(f.groupScanSendGapMs,n.groupScanSendGapMs);
    checkFaster(f.groupSignalsCallGapMs,n.groupSignalsCallGapMs);
    checkFaster(f.groupSignalsVoiceGapMs,n.groupSignalsVoiceGapMs);
    checkFaster(f.rescueAskEveryMs,n.rescueAskEveryMs);
    checkFaster(f.rescueReceiveEveryMs,n.rescueReceiveEveryMs);
    checkFaster(f.carryAnswerWaitMs,n.carryAnswerWaitMs);
    checkFaster(f.carryHoldEveryMs,n.carryHoldEveryMs);
    checkFaster(f.carryHoldLostMs,n.carryHoldLostMs);
    checkFaster(f.carryEndAgainMs,n.carryEndAgainMs);
    checkFaster(f.testModeGapMs,n.testModeGapMs);
    checkFaster(f.rosterRefreshMs,n.rosterRefreshMs);
    checkFaster(f.rosterSettleMs,n.rosterSettleMs);
    checkFaster(f.noticeGapMs,n.noticeGapMs);
    checkFaster(f.noticeRetryMs,n.noticeRetryMs);
    checkFaster(f.groupRoadsStepMs,n.groupRoadsStepMs);
    checkFaster(f.groupMaterialsStepMs,n.groupMaterialsStepMs);
    checkFaster(f.groupMaterialsSettleMs,n.groupMaterialsSettleMs);
    checkFaster(f.groupWearStepMs,n.groupWearStepMs);
    checkFaster(f.groupWearSettleMs,n.groupWearSettleMs);
    checkFaster(f.levelsStepMs,n.levelsStepMs);
    checkFaster(f.rainCheckStepMs,n.rainCheckStepMs);
    checkFaster(f.groupOrdersStepMs,n.groupOrdersStepMs);
    checkFaster(f.groupVoidoutsStepMs,n.groupVoidoutsStepMs);
    checkFaster(f.groupEnemyStepMs,n.groupEnemyStepMs);
    checkFaster(f.groupEnemySettleMs,n.groupEnemySettleMs);
    checkFaster(f.btSettleMs,n.btSettleMs);
    checkFaster(f.enemySettleMs,n.enemySettleMs);
    checkFaster(f.roadSettleMs,n.roadSettleMs);
    checkFaster(f.rewardSettleMs,n.rewardSettleMs);
    checkFaster(f.gearSettleMs,n.gearSettleMs);
    checkFaster(f.wornReadMs,n.wornReadMs);
    checkFaster(f.outfitReadMs,n.outfitReadMs);
    checkFaster(f.progressWaitMs,n.progressWaitMs);
    checkFaster(f.cargoFullScanMs,n.cargoFullScanMs);
    checkFaster(f.orderReadMs,n.orderReadMs);
    checkFaster(f.rewardReadMs,n.rewardReadMs);
    checkFaster(f.roadReadMs,n.roadReadMs);
    checkFaster(f.voidReadMs,n.voidReadMs);
    checkFaster(f.storyLookIdleMs,n.storyLookIdleMs);
    checkFaster(f.relayStatusLogMs,n.relayStatusLogMs);

    // Helper that exercises mod functions under the currently active timer mode.
    auto verifyBehaviour=[](const mod::Timers& t){
        unsigned fail=0;
        assert(mod::strand::delayAfter(200,true,fail)==t.strandPollMs);
        assert(mod::lostcargo::delayAfter(200,true,fail)==t.lostCargoPollMs);
        mod::serverworld::Answer swa;swa.read=true;swa.server="s1";swa.waitMs=10;
        assert(mod::serverworld::delayAfter(swa,"s1",fail)==t.serverWorldMinWaitMs);
        swa.read=false;
        assert(mod::serverworld::delayAfter(swa,"s1",fail)==t.serverWorldRetryMs);
        assert(mod::chat::delayAfter(true,fail)==t.chatPollMs);
        assert(mod::chat::pollAfter(0,100000)==t.chatMaxWaitMs);
        assert(mod::mapicons::delayAfter(true,fail)==t.mapIconsPollMs);
        assert(mod::mapicons::pollAfter(0,100000)==t.mapIconsMaxWaitMs);

        // Poller wait_ms clamps.
        assert(mod::groupfootpaths::parse(R"({"format":1,"version":"e-1","count":0,"wait_ms":10})").waitMs==t.groupFootpathsWaitMinMs);
        assert(mod::groupevents::parse(R"({"format":1,"version":"e-1","wait_ms":10,"events":[]})").waitMs==t.groupEventsWaitMinMs);
        assert(mod::groupcargo::parse(R"({"format":1,"version":"e-1","wait_ms":10,"crates":[],"removed":[]})").waitMs==t.groupCargoWaitMinMs);
        assert(mod::groupsigns::parse(R"({"format":1,"version":"e-1","wait_ms":10,"signs":[],"removed":[]})").waitMs==t.groupSignsWaitMinMs);
        assert(mod::livebuild::parse(R"({"format":1,"version":"e-1","wait_ms":10,"objects":[],"removed":[]})").waitMs==t.liveBuildWaitMinMs);
        assert(mod::parked::parse(R"({"format":1,"version":"e-1","wait_ms":10,"vehicles":[],"removed":[]})").waitMs==t.parkedWaitMinMs);
        assert(mod::handover::parse(R"({"format":1,"wait_ms":10,"mine":[],"forme":[]})").waitMs==t.handoverWaitMinMs);
        assert(mod::together::parseRead(R"({"format":1,"version":"e-1","wait_ms":10,"credits":[]})").waitMs==t.togetherWaitMinMs);

        // Travel polling.
        mod::travel::Answer ta;ta.read=true;ta.on=true;
        assert(mod::travel::pollMs(ta,false)==t.travelPollOnMs);
        ta.on=false;
        assert(mod::travel::pollMs(ta,false)==t.travelOffPollMs);

        // Board change debounce.
        mod::board::Changes bc;
        assert(bc.due("a",1000));
        bc.attempted(1000);
        assert(!bc.due("b",1000+t.boardWaitMs-1));
        assert(bc.due("b",1000+t.boardWaitMs));

        // AutoContinue timing.
        mod::AutoContinue ac(true);
        assert(!ac.tick(t.autoContinueFirstAfterMs-1,false));
        assert(ac.tick(t.autoContinueFirstAfterMs,false));
        assert(!ac.tick(t.autoContinueFirstAfterMs+t.autoContinueEveryMs-1,false));
        assert(ac.tick(t.autoContinueFirstAfterMs+t.autoContinueEveryMs,false));

        // Online login requester gap.
        mod::online::Requester req;
        mod::online::State st;st.present=true;st.taskState=0;st.step=0;
        assert(req.tick(1000,st));
        assert(!req.tick(1000+t.onlineRequestEveryMs-1,st));
        assert(req.tick(1000+t.onlineRequestEveryMs,st));

        // Group markers outbox gap & refresh.
        mod::groupmarkers::Outbox ob;
        std::vector<mod::groupmarkers::Pin> pins{{1,2,3,1,0,0}};
        assert(ob.due(pins,1000).has_value());
        assert(!ob.due(pins,1000+t.groupMarkersRefreshMs-1).has_value());
        assert(ob.due(pins,1000+t.groupMarkersRefreshMs).has_value());
        std::vector<mod::groupmarkers::Pin> pins2{{4,5,6,1,0,0}};
        assert(!ob.due(pins2,1000+t.groupMarkersRefreshMs+t.groupMarkersGapMs-1).has_value());
        assert(ob.due(pins2,1000+t.groupMarkersRefreshMs+t.groupMarkersGapMs).has_value());

        // Group mules retarget gap.
        mod::groupmules::Aims aims;
        aims.wrote(1,{0,0,0},1000);
        assert(!aims.due(1,{0,0,0},1000+t.groupMulesRetargetMs-1));
        assert(aims.due(1,{0,0,0},1000+t.groupMulesRetargetMs));

        // Rescue ask & receive gaps.
        mod::rescue::Asker asker;
        assert(asker.press(1000,42,0.8,1).ask.has_value());
        assert(!asker.press(1000+t.rescueAskEveryMs-1,42,0.8,2).ask.has_value());
        assert(asker.press(1000+t.rescueAskEveryMs,42,0.8,2).ask.has_value());
        mod::rescue::Gate gate;
        assert(gate.accept(42,1,1000,true).empty());
        assert(!gate.accept(42,2,1000+t.rescueReceiveEveryMs-1,true).empty());
        assert(gate.accept(42,2,1000+t.rescueReceiveEveryMs,true).empty());

        // TestMode material drop gap.
        mod::testmode::Dropper dropper;
        assert(!dropper.press(1000,{0,0,0},0,1,{1}).drops.empty());
        assert(dropper.press(1000+t.testModeGapMs-1,{0,0,0},0,1,{1}).drops.empty());
        assert(!dropper.press(1000+t.testModeGapMs,{0,0,0},0,1,{1}).drops.empty());
    };

    // Default mode: normal values everywhere.
    verifyBehaviour(n);

    // Fast mode: shrunken values everywhere.
    mod::setFastTimers(true);
    assert(mod::fastTimersEnabled());
    verifyBehaviour(f);

    // Turning fast mode back off restores normal values.
    mod::setFastTimers(false);
    assert(!mod::fastTimersEnabled());
    verifyBehaviour(n);

    std::cout<<"mod fast-timers tests passed\n";
    return 0;
#endif
}
