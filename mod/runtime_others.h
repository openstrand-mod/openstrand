#pragma once
// The other players' plan and the relay's state (others.h, crowd.h, core/broadcast.h), Runtime::othersState: read only by
// mod_runtime_presence.cpp and mod_runtime_events.cpp, so a change here recompiles those parts alone. The players, the
// crowd client, the bodies and what the fake world's hooks read (relayIn, relayOutgoing) stay in runtime.h, where the
// rules are (above crowdStart). Game thread, or the network thread under the runtime lock (relayPoll).
#include "runtime.h"
#include "../core/netstats.h"
#include "glide.h"
#include <set>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::OthersState {
    mod::others::Plan othersPlan;uint64_t othersNotedAt=0;std::array<size_t,4> othersNoted{{~size_t(0),0,0,0}};
    std::map<uint64_t,uint8_t> characterNoted;   // the character each player was last logged as (CHARACTER player ...), so one line per change
    // The crowd's tick timings (tickOthers' log line).
    uint64_t crowdNotedAt=0,crowdWorstUs=0,crowdSumUs=0,crowdTicks=0,crowdTickAt=0,crowdGapWorstMs=0;
#ifndef MOD_FAKE_NETWORK
    SOCKET relaySocket=INVALID_SOCKET;
#endif
    bool relayOnline=false;uint64_t relayOut=0,relayNotedAt=0;
    uint64_t shotSocketSent=0,shotSocketErrors=0;
    int shotSocketLastError=0;
    // The link in words (core/netstats.h): the counters of the last stats line, the state the launcher is told and since when,
    // and the refusal the player has been told.
    ds::netstats::Counters netPrev;uint64_t netPrevAt=0;std::string linkState;uint64_t linkSince=0,linkWritten=0;bool refusalShown=false;ds::broadcast::Refusal refusalTold=ds::broadcast::Refusal::None;
    mod::others::Nearest othersNearest;
    // Between the ticks (othersFrame, glide.h): each driven Sam body's places, shown a little in the past; Want::goal points at shown
    // for the tick's drive, and its backpack copy's place against the body moves the cases on its back with it.
    struct Glide {mod::glide::Places place;mod::puppet::Transform shown{};std::optional<mod::puppet::Transform> packRel;bool ride=false,mount=false;};   // ride: in a vehicle's seat (rideseat.h), not on the line; mount: on a monster that somebody leads (beastRiders)
    std::map<uint64_t,Glide> glides;mod::glide::Delay delay;bool armed=false;uint64_t tickAt=0,porter=0;std::map<uint64_t,uint64_t> rated;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
