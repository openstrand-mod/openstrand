#pragma once
// The state of the trap members in the same place (trapsteer.h) and of their authority (authority.h; sync=authority),
// Runtime::steer: read only by mod_runtime_registry.cpp, mod_runtime_world.cpp and mod_runtime_bts.cpp, so a change here
// recompiles those parts alone. The rules are in runtime.h above trapAuth and ownAble; trapAuth and ableOverride stay there.
#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::TrapSteerState {
    mod::trapsteer::Owner trapOwner;mod::trapsteer::Mirror trapMirror;uint64_t trapSteerAt=0,trapSteerSentAt=0,trapSteerSent=0,trapSnaps=0;
    std::map<std::string,mod::jobrunner::Glue::SteerTrap> trapSteerByOwner;   // the registry's owner ("tag:K") -> its trap
    uint64_t puppetTickAt=0;
    // Who can be fought: ownLoading from tickSpawnReg, and each other player's ACT able section (fresh for AbleFreshMs).
    bool ownLoading=false;uint64_t ableTailUntil=0;
    std::map<uint64_t,std::pair<bool,uint64_t>> ableHeard;
    mod::worldmules::Presence nearSams;   // the players near, with a grace (liveSams)
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
