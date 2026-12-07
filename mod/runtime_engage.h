#pragma once
// The state of the MULE notices (muleengage.h; sync=authority), Runtime::eng: read only by mod_runtime_registry.cpp
// (tickEngage, runLabEngage, engageView), so a change here recompiles that part alone. The rules are in runtime.h above
// tickEngage.
#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
// said, saidAt: what its authority last said while it was a puppet here; wakes: the walker's wake count seen; threat,
// threatAt: the porter's threat score against it at the last tick (a rise beyond its decay is a hit by this porter).
struct Runtime::Engage {mod::muleengage::Sight sight;mod::muleengage::Keeper keeper;AnimBind bind;
    uint64_t actor=0,ai=0,manager=0,saidAt=0,threatAt=0;uint32_t records=0,wakes=0;int idx[3]={-1,-1,-1};   // idx: Combat, CombatID, Posture_Alert
    bool wasAsleep=false;std::optional<mod::muleengage::State> said;mod::muleengage::State native=mod::muleengage::State::Calm,told=mod::muleengage::State::Calm;
    double threat=0;uint64_t noticed=0,injected=0;};
struct Runtime::EngageState {
    static constexpr uint64_t EngageEveryMs=200;
    std::map<uint64_t,Engage> engage;std::optional<mod::muleengage::Api> engageApi;bool engageTried=false,engageOn=true;uint64_t engageAt=0,engageNoteAt=0;
    std::vector<mod::muleengage::Ask> labEngageQueue;
    struct EngageCounters {uint64_t noticed=0,lost=0,injected=0,refused=0,wakeNoticed=0,wakeCalm=0,hits=0,skipped=0,lab=0;} engageStat;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
