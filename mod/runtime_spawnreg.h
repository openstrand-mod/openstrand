#pragma once
// The spawn registry's own state (spawnreg.h, patrolpath.h, mstate.h; the walking kinds' leash, the spawn mode),
// Runtime::regState: read only by mod_runtime_registry.cpp, so a change here recompiles that part alone. The registry itself
// (spawnReg, spawnFront), the walkers and what the lab's command block reads stay in runtime.h.
#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::SpawnRegState {
    bool spawnRegReady=false;   // spawnRegSetup ran
    // The hands watch's own bytes (tickHandsWatch; the lab's switches stay in runtime.h).
    mod::spawnreg::ByteWatch handsManagerBytes,handsCrowdBytes;uint64_t handsWatchAt=0;unsigned handsWatchLines=0;
    std::map<uint32_t,mod::muleat::State> spawnMules;std::map<uint32_t,std::pair<uint64_t,uint64_t>> muleAsked; /* a group whose MULEs could not be given back: when it is asked again, and the wait */ std::map<uint32_t,mod::btareas::Holder> spawnBts;
    mod::patrolpath::Store patrolPaths;mod::patrolpath::VisitTracker patrolVisits;
    // Since the last mreset: soldier placements that borrowed a world path, members whose native patrol stalled, and the
    // registered DSPatrolPath count read just before the first mod-owned path was made (mstate's paths_delta).
    size_t patrolBorrowed=0,patrolStalls=0;std::optional<int64_t> patrolBase;
#ifndef MOD_FAKE_NETWORK
    std::optional<mod::patrolpath::Api> patrolApi;bool patrolTried=false;std::string patrolUnavailable;
#endif
#ifdef MOD_FAKE_NETWORK
    uint64_t fakeSpawnNext=1;
#endif
    mod::groundz::Cast groundCast;bool groundTried=false;   // the ground under a point (runtime.h groundUnder)
    uint64_t hillAt=0;bool inHill=false;                    // runtime.h insideHill, looked at twice a second
    mod::groundz::RayCast rayCast;bool rayTried=false;      // any ray (runtime.h rays): `ray`, `spotcheck`, the spawn paths' nudge
    struct {mod::groundz::Vec3 at{};uint64_t when=0;std::vector<mod::groundz::Vec3> places;} laid;   // the last look of runtime.h layPlace
    // Soldiers (MULE-family bodies) made from a streamed humanload: their unit resource's R+0x24 paced like muleat's pools.
    std::map<uint64_t,std::pair<uint32_t,bool>> soldierPace;
    std::deque<std::array<uint8_t,mod::spawnreg::UnitConfigSize>> lifeConfigs;   // life (%): the groups' unit config copies (kept: an actor may point at one)
    uint64_t leashAt=0;
    struct WalkTold {bool mode=false,late=false;unsigned alerted=0,asleep=0,life=0,speed=0;uint64_t since=0;const uint8_t* config=nullptr;uint64_t from=0;};std::map<uint32_t,WalkTold> walkTold;
    std::map<uint32_t,unsigned> leashMoves,leashPulls,walkNudges;
    // The spawn mode (runtime.h above tickSpawnMode); the lab's switch spawnModeLab stays in runtime.h.
    bool spawnModeOn=false,spawnModeEvery=false,spawnModeTold=false,spawnModeFreeing=false;uint64_t spawnModeAt=0,spawnModePorter=0,spawnModeOffAt=0;double spawnModeMb=0,spawnModeOffMb=0;std::vector<std::string> spawnModeKinds;
    std::array<bool,2> arenaLoadMine{};   // the arena load in arenaLoads[boss] is the trap driver's (runtime.h arenaTraps)
    std::array<std::string,2> arenaWhyNoted;
    // The live matrix's (mstate_glue.inc): timings, the reset, its clock, the porter watch (porterstate: a catch seen
    // between reads, Game Overs counted).
    mod::mstate::Timings mstateTimes;mod::mstate::Reset mstateReset;uint64_t mstateAt=0;uint32_t mstateRowFrom=1;
    mod::mstate::PorterWatch porterWatch;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
