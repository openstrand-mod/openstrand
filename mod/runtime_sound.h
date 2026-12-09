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
    bool tried=false,on=false;std::string why;
    mod::soundrules::Allow allow;mod::soundsync::Capture capture{allow};mod::soundsync::Receive receive{allow};
    std::vector<mod::soundrules::Item> out;   // captured, not yet sent (at most OutMax)
    mod::soundsync::SentenceMap sentences;double sentencesAt=-1e18;
    uint64_t sent=0,sentItems=0,heard=0,played=0,voices=0,refused=0,notedAt=0;
    uint64_t localWas=0;
    static constexpr size_t OutMax=64,DrainMax=512;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
