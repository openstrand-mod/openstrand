#pragma once
// The proxy's lease on the mod's API: a callback into mod.dll (the game-thread tick and frame, the virtual pad) runs only
// while the API is open, and the proxy can close it and wait until no caller is inside. No Windows or game dependency.
#include <atomic>
namespace redirect::api {
// Readers must acquire BEFORE fetching a DLL function pointer. A reader racing
// close either holds a lease the writer drains or observes closed and calls no DLL.
class Calls {
    std::atomic<bool> open_{false};std::atomic<unsigned> readers_{0};
public:
    bool enter() {
        if(!open_.load(std::memory_order_seq_cst))return false;
#ifdef MUTANT_API_NO_LEASE
        return true;
#else
        readers_.fetch_add(1,std::memory_order_seq_cst);
        if(open_.load(std::memory_order_seq_cst))return true;
        leave();return false;
#endif
    }
    void leave(){
#ifndef MUTANT_API_NO_LEASE
        readers_.fetch_sub(1,std::memory_order_seq_cst);
#endif
    }
    void close(){open_.store(false,std::memory_order_seq_cst);}
    bool drained() const {return readers_.load(std::memory_order_seq_cst)==0;}
    void open(){open_.store(true,std::memory_order_seq_cst);}
};
struct Lease {
    Calls& calls;bool held;
    explicit Lease(Calls& c):calls(c),held(c.enter()){}
    ~Lease(){if(held)calls.leave();}
    explicit operator bool() const {return held;}
};
}
