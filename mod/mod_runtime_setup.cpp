// The game stays in its set-up for longer than a load takes (setupwatch.h): the log says what it waits for, or a player's "it never came back
// after the load" could not be told from any other.
#include "runtime.h"
#include "runtime_headers.h"
#include "setupwatch.h"
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
void Runtime::tickSetup(uint64_t now){
    constexpr uint64_t FirstMs=8000,AgainMs=15000,LaterMs=120000;constexpr unsigned Often=6;
    if(now<setupLookAt||!sampler)return;
    setupLookAt=now+500;std::function<bool(uint64_t,uint64_t)> ready;
#ifdef _WIN32
    ready=[](uint64_t unit,uint64_t code){return reinterpret_cast<bool(*)(void*)>(code)(reinterpret_cast<void*>(unit));};   // the call the game makes itself every frame here
#endif
    const bool due=setupSince&&now>=setupSaidAt;const auto w=mod::setupwatch::look(*sampler,anchorNow().entity,due?ready:std::function<bool(uint64_t,uint64_t)>());
    if(!w.known||!w.setup){if(setupTold)note(("SETUP over after "+std::to_string((now-setupSince)/1000)+" s\n").c_str());setupSince=0;setupTold=0;return;}
    if(!setupSince){setupSince=now;setupSaidAt=now+FirstMs;return;}
    if(!due)return;
    ++setupTold;setupSaidAt=now+(setupTold<Often?AgainMs:LaterMs);std::string l;for(auto& x:w.what)l+=(l.empty()?"":"; ")+x;
    note(("SETUP still on after "+std::to_string((now-setupSince)/1000)+" s, the game waits for: "+(l.empty()?std::string("nothing that is known here"):l)+"\n").c_str());
}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
