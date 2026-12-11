#pragma once
// Sound and voice from other bodies' state (soundsync.h, soundrules.h), Runtime::soundState: read only by mod_runtime_sound.cpp. Game thread.
#include "runtime.h"
#include "soundrules.h"
#include "soundsync.h"
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::SoundState {
    bool tried=false,on=false,soundInstalled=false,voiceInstalled=false,online=false,inPlay=false,gated=false;
    std::string why,lastPostError;
    mod::soundrules::Allow allow;mod::soundsync::Capture capture{allow};mod::soundsync::Receive receive{allow};
    std::vector<mod::soundrules::Item> out;   // captured, not yet sent (at most OutMax)
    mod::soundsync::SentenceMap sentences;double sentencesAt=-1e18;
    uint64_t censusReads=0;bool localTalker=false;unsigned remoteBodies=0,remoteTalkers=0;
    uint64_t sent=0,sentItems=0,sentSeeded=0,sentUnseeded=0;
    std::array<uint64_t,mod::soundrules::CatCount> sentByCat{};
    std::array<uint64_t,mod::soundrules::Slots> sentBySlot{};
    std::map<uint32_t,uint64_t> sentEvents;
    uint64_t heard=0,heardSelf=0,played=0,playedSeeded=0,playedUnseeded=0,voices=0,refused=0,notedAt=0;
    std::array<uint64_t,mod::soundrules::CatCount> playedByCat{};
    std::array<uint64_t,mod::soundrules::Slots> playedBySlot{};
    std::map<uint32_t,uint64_t> playedEvents;
    std::map<uint64_t,uint64_t> playedBySource;
    uint64_t localWas=0;
    static constexpr size_t OutMax=64,DrainMax=512,MapMax=64;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
