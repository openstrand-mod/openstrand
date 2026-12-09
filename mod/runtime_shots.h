#pragma once
// Shot sync's state (shotsync.h, shotrules.h), Runtime::shotsState: read only by mod_runtime_shots.cpp. Game thread.
#include "runtime.h"
#include "shotrules.h"
#include "shotsync.h"
#include "throwrules.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::ShotsState {
    bool tried=false,on=false;std::string why;
    uint32_t nextId=0;
    mod::shotrules::RateCap sendCap{mod::shotrules::SenderCap};mod::shotrules::PullGroup pull;
    std::vector<mod::shotrules::Shot> out;   // captured, not yet sent (at most OutMax)
    struct Source {mod::shotrules::Dedupe dedupe;mod::shotrules::RateCap cap{mod::shotrules::SourceCap};};
    std::map<uint64_t,Source> sources;mod::shotrules::Pending pending;
    uint64_t sent=0,heard=0,replayed=0,refused=0,badPayload=0,rateDropped=0,dupes=0;uint64_t notedAt=0;
    std::map<std::string,uint64_t> refusals;
    // Thrown items ride the same channel (throwrules.h, payload magic "TH"): tickShots hands them to the channel, tickThrows sends and ages them.
    mod::throwrules::Channel throws;mod::throwrules::Sent lastSent=mod::throwrules::Sent::None;uint64_t throwsNotedAt=0,throwsNotedHeard=0;
    static constexpr size_t OutMax=64,SourcesKept=64,ReplaysPerTick=8;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
