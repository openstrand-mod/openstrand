#pragma once
// The other players' plan and the relay's state (others.h, crowd.h, core/broadcast.h), Runtime::othersState: read only by
// mod_runtime_presence.cpp and mod_runtime_events.cpp, so a change here recompiles those parts alone. The players, the
// crowd client, the bodies and what the fake world's hooks read (relayIn, relayOutgoing) stay in runtime.h, where the
// rules are (above crowdStart). Game thread, or the network thread under the runtime lock (relayPoll).
#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::OthersState {
    mod::others::Plan othersPlan;uint64_t othersNotedAt=0;std::array<size_t,4> othersNoted{{~size_t(0),0,0,0}};
    // The crowd's tick timings (tickOthers' log line).
    uint64_t crowdNotedAt=0,crowdWorstUs=0,crowdSumUs=0,crowdTicks=0,crowdTickAt=0,crowdGapWorstMs=0;
#ifndef MOD_FAKE_NETWORK
    SOCKET relaySocket=INVALID_SOCKET;
#endif
    bool relayOnline=false;uint64_t relayOut=0,relayNotedAt=0;
    mod::others::Nearest othersNearest;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
