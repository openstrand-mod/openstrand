#pragma once
// The state of the world's camp MULEs and Demens under the authority scheme (worldmules.h; config
// group_enemy_authority), Runtime::worldMules: read only by mod_runtime_world.cpp and mod_runtime_registry.cpp, so a change here
// recompiles those parts alone. The rules are in runtime.h above WorldInfo.
#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
// body: this game has a realized body (an entity) for it: only then it claims or says it
struct Runtime::WorldInfo {uint64_t actor=0,enemyKey=0,group=0,seenAt=0,ai=0;uint32_t id=0;std::array<uint8_t,16> uuid{};std::array<double,3> at{};double metres=0;bool body=false;};
struct Runtime::WorldMuleState {
    mod::worldmules::Remote worldHeard;   // the poses of MULEs not followed yet
    bool puppetViewKnown=false;std::optional<mod::authority::View> puppetView;   // the camera of this tick, for a puppet's slide or snap
    std::map<uint64_t,Walker> worldWalkers;std::map<uint64_t,WorldInfo> worldInfo;
    std::set<uint64_t> worldFollowed;   // the keys followed at the last look
    uint64_t worldPorter=0,worldLookAt=0,worldNoteAt=0,worldPuppetAt=0;bool worldPaused=false;
    struct WorldStat {uint64_t looks=0,claims=0,sleeps=0,wakes=0,forgotten=0,dropped=0;} worldStat;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
