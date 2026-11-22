#pragma once
// The proxy owns this state, never the replaceable DLL. No Windows or game dependency.
#include <cstdint>
#include <string>
#include <atomic>
#include <limits>
namespace redirect::reload {
inline bool enabled(bool testBuild,bool releaseBuild,const std::string& flag,bool enforced) {
#ifdef MUTANT_RELOAD_DEFAULT_ON
    (void)flag;return testBuild&&!releaseBuild&&enforced;
#else
    return testBuild&&!releaseBuild&&flag=="1"&&enforced;
#endif
}
inline constexpr bool testBuild() {
#if defined(COOP_TEST_HOT_RELOAD) && !defined(COOP_RELEASE) && !defined(NDEBUG)
    return true;
#else
    return false;
#endif
}
inline bool inputIdle(bool held,bool pending,bool scripted) {
#ifdef MUTANT_RELOAD_BUSY_INPUT
    (void)held;(void)pending;(void)scripted;return true;
#else
    return !held&&!pending&&!scripted;
#endif
}
// Readers must acquire BEFORE fetching a DLL function pointer. A reader racing
// close either holds a lease the writer drains or observes closed and calls no DLL.
class Calls {
    std::atomic<bool> open_{false};std::atomic<unsigned> readers_{0};
public:
    bool enter() {
        if(!open_.load(std::memory_order_seq_cst))return false;
#ifdef MUTANT_RELOAD_NO_LEASE
        return true;
#else
        readers_.fetch_add(1,std::memory_order_seq_cst);
        if(open_.load(std::memory_order_seq_cst))return true;
        leave();return false;
#endif
    }
    void leave(){
#ifndef MUTANT_RELOAD_NO_LEASE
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
inline uint64_t requestSequence(const std::string& text,const std::string& process) {
    const auto prefix="reload "+process+" ";
    if(text.compare(0,prefix.size(),prefix)!=0||text.empty()||text.back()!='\n')return 0;
    uint64_t n=0;
    if(text.size()<=prefix.size()+1)return 0;
    for(size_t i=prefix.size();i+1<text.size();++i){auto c=text[i];if(c<'0'||c>'9')return 0;
        if(n>(std::numeric_limits<uint64_t>::max()-unsigned(c-'0'))/10)return 0;
        n=n*10+unsigned(c-'0');}
    return n;
}
enum class State { Running, Staging, Stopping, Empty, Starting, Failed };
enum class Result { Reloaded, Disabled, Duplicate, Refused, StageFailed, StopFailed, UnloadFailed, InitFailed };
// Backend calls are serialized by the proxy's exclusive API lease on the game thread.
// stage() must validate candidate ABI/config before old callbacks are detached.
// shutdown() returns only after all owned threads, sockets and game resources are gone.
// A failure after detach is terminal: retain the DLL, keep callbacks detached, require restart.
class Machine {
    State state_=State::Running;uint64_t last_=0;
public:
    State state() const {return state_;}
    uint64_t last() const {return last_;}
    template<class Backend> Result request(bool gate,uint64_t sequence,Backend& b) {
        if(!gate)return Result::Disabled;
        if(!sequence||sequence<=last_)return Result::Duplicate;
        last_=sequence;
        if(state_!=State::Running)return Result::Refused;
        if(!b.ready())return Result::Refused;
        state_=State::Staging;
        if(!b.stage()){b.discard();state_=State::Running;return Result::StageFailed;}
        b.detach();state_=State::Stopping;
#ifndef MUTANT_RELOAD_SKIP_SHUTDOWN
        if(!b.shutdown()){state_=State::Failed;return Result::StopFailed;}
#endif
        state_=State::Empty;
        if(!b.unload()){state_=State::Failed;return Result::UnloadFailed;}
        state_=State::Starting;
        if(!b.init()){state_=State::Failed;return Result::InitFailed;}
        b.attach();state_=State::Running;return Result::Reloaded;
    }
};
}
