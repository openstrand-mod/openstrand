#pragma once
// How many of the mod's wraps (vtable slots and pose handlers the game's workers call into this module) are running right now.
// Every wrap holds a Scope for its whole call; before this module may go (a reload, the shutdown) the slots are put back and
// drained() waits for the count to reach zero. A count that does not reach it means a worker is still inside module code: the
// unload is refused (reload) or logged (shutdown).
#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>
namespace mod::wrapguard {
inline std::atomic<int64_t>& inFlight(){static std::atomic<int64_t> n{0};return n;}
struct Scope {
    Scope(){inFlight().fetch_add(1,std::memory_order_acq_rel);}
    ~Scope(){inFlight().fetch_sub(1,std::memory_order_acq_rel);}
    Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
};
// True when no wrap is running; waits up to `ms` for that.
inline bool drained(unsigned ms){
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
    for(;;){
#ifndef MUTANT_WRAPGUARD_NO_WAIT
        if(inFlight().load(std::memory_order_acquire)<=0)return true;
        if(std::chrono::steady_clock::now()>=end)return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
#else
        return true;   // the mutant: no wait, an unload with a worker inside
#endif
    }}
}
