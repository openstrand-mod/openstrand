#pragma once
// TEST-ONLY fast-timers table for openstrand-server (--test-fast-timers, default off; refused/ignored in COOP_RELEASE).
// Shrinks every server-controlled polling hint (wait_ms), cooldown, debounce, heartbeat, and background loop
// interval to the smallest safe value for live smokes. Never changes game-side timers or long-term retention.
#include <cstdint>
namespace world {
struct Timers {
    // HTTP polling hints (wait_ms) and request debounces/cooldowns.
    int64_t chatWaitMinMs=2000;
    int64_t chatWaitMaxMs=10000;
    int64_t chatWindowSeconds=10;
    int64_t mapWaitMinMs=2000;
    int64_t mapWaitMaxMs=30000;
    int64_t worldIdsWaitMs=60000;
    int64_t builtWaitMs=3000;
    int64_t signsWaitMs=3000;
    int64_t eventWaitMs=2000;
    int64_t footpathWaitMs=10000;
    int64_t vehicleWaitMs=3000;
    int64_t cargoWaitMs=3000;
    int64_t togetherWaitMs=5000;
    int64_t pinsWaitMs=3000;
    int64_t boardWaitMs=10000;
    int64_t boardPutCooldownSeconds=10;
    int64_t handoverWaitLiveMs=500;
    int64_t handoverWaitIdleMs=2000;
    int64_t coloursWaitMs=5000;
    int64_t dashboardWaitMs=3000;
    int64_t travelCooldownCapSeconds=3600;   // normal: no cap beyond policy (default 60 s); fast: 1 s
    // Relay heartbeats, batching, rate gates, and linked-server intervals.
    uint32_t relayTimeoutMs=10000;
    uint32_t relayIntervalMs=200;
    uint32_t relayFlushMs=25;
    uint32_t relayFightSilentMs=3000;
    uint64_t relayTickMs=250;
    uint64_t relaySpottedMs=1000;
    uint32_t relayFetchEveryMs=250;
    uint64_t relayFightOfferEveryMs=900;
    uint64_t relaySteerEveryMs=400;
    uint64_t relayActEveryMs=50;
    uint64_t relaySignalEveryMs=500;
    uint64_t relayMarkEveryMs=2000;
    uint64_t relayRaceEveryMs=10000;
    uint32_t linkHelloMs=500;
    uint32_t linkListsMs=500;
    uint32_t linkSilentMs=3000;
    uint32_t linkReportMs=5000;
    // Background server loops.
    int linkEverySeconds=5;
    int64_t linkFullEverySeconds=600;
    int idleExitPollSeconds=5;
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
        /*chatWaitMinMs*/ 200,
        /*chatWaitMaxMs*/ 1000,
        /*chatWindowSeconds*/ 1,
        /*mapWaitMinMs*/ 200,
        /*mapWaitMaxMs*/ 2000,
        /*worldIdsWaitMs*/ 500,
        /*builtWaitMs*/ 200,
        /*signsWaitMs*/ 200,
        /*eventWaitMs*/ 200,
        /*footpathWaitMs*/ 200,
        /*vehicleWaitMs*/ 200,
        /*cargoWaitMs*/ 200,
        /*togetherWaitMs*/ 200,
        /*pinsWaitMs*/ 200,
        /*boardWaitMs*/ 200,
        /*boardPutCooldownSeconds*/ 1,
        /*handoverWaitLiveMs*/ 100,
        /*handoverWaitIdleMs*/ 200,
        /*coloursWaitMs*/ 200,
        /*dashboardWaitMs*/ 500,
        /*travelCooldownCapSeconds*/ 1,
        /*relayTimeoutMs*/ 3000,
        /*relayIntervalMs*/ 50,
        /*relayFlushMs*/ 5,
        /*relayFightSilentMs*/ 2500,   // the owner's keep-alive (core FightKeepMs) stays 1000 ms in fast mode

        /*relayTickMs*/ 50,
        /*relaySpottedMs*/ 200,
        /*relayFetchEveryMs*/ 50,
        /*relayFightOfferEveryMs*/ 200,
        /*relaySteerEveryMs*/ 100,
        /*relayActEveryMs*/ 20,
        /*relaySignalEveryMs*/ 100,
        /*relayMarkEveryMs*/ 200,
        /*relayRaceEveryMs*/ 1000,
        /*linkHelloMs*/ 100,
        /*linkListsMs*/ 100,
        /*linkSilentMs*/ 2000,         // 4x a normal-mode linked server's HELLO (500 ms)

        /*linkReportMs*/ 1000,
        /*linkEverySeconds*/ 1,
        /*linkFullEverySeconds*/ 10,
        /*idleExitPollSeconds*/ 1
    };
    return t;
#endif
}
inline bool defaultFastTimers(){
#if defined(MUTANT_WORLD_FAST_TIMERS_DEFAULT_ON) && !defined(COOP_RELEASE)
    return true;
#else
    return false;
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
}
