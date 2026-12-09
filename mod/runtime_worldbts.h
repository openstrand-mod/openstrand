#pragma once
// The state of the world's gazers under the authority scheme (btworld.h, bt_authority.h; config group_enemy_authority),
// Runtime::wbt: read only by mod_runtime_bts.cpp and mod_runtime_registry.cpp, so a change here recompiles those parts
// alone. The rules are in runtime.h above tickWorldBts; wbtAuth (made on trapAuth) stays there.
#include "runtime.h"
#include "btworld.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::WbtInfo {uint64_t unheldSince=0;uint64_t actor=0,entity=0,k=0,ai=0,seenAt=0,chainAt=0,noChainAt=0;std::array<uint8_t,16> uuid{};std::array<double,3> at{};double metres=0,interest=0;
    float life=0,lifeSeen=0;bool lifeKnown=false,wrapped=false,placeOk=false;uint32_t lifeSaid=0;};
struct Runtime::WorldBtState {
    uint64_t wbtEmptySince=0;
    mod::worldmules::Remote wbtHeard;mod::btworld::Speeds wbtSpeeds;
    std::map<uint64_t,Walker> wbtWalkers;std::map<uint64_t,WbtInfo> wbtInfo;std::set<uint64_t> wbtFollowed;
    std::map<uint64_t,uint64_t> wbtMineEntity,wbtPuppetEntity;
    std::optional<mod::btprobe::Native> wbtNative;bool wbtNativeTried=false,wbtPaused=false;
    uint64_t wbtPorter=0,wbtNoteAt=0,wbtTickedAt=0;
    struct WbtStat {uint64_t looks=0,claims=0,sleeps=0,wakes=0,forgotten=0,placed=0,hitsSaid=0,hitsApplied=0,refused=0;} wbtStat;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
