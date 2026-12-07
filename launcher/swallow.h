// A failure the launcher carries on after (an empty catch, an ignored result) still leaves one line in the launcher's log.
// Portable code calls logSwallow(); the window program points the sink at its diagnostic log. A failure that repeats
// with the same words at the same place is written once until the words change (a timer that fails every tick would
// otherwise fill the log).
#pragma once
#include <exception>
#include <functional>
#include <map>
#include <atomic>
#include <string>
namespace launcher {
// (No std::mutex: the Windows cross-build has none. The critical sections are a few map operations, so a spin lock does.)
class Spin {
    std::atomic_flag f_=ATOMIC_FLAG_INIT;
public:
    void lock(){while(f_.test_and_set(std::memory_order_acquire)){}}
    void unlock(){f_.clear(std::memory_order_release);}
    struct Guard {Spin& s;explicit Guard(Spin& x):s(x){s.lock();}~Guard(){s.unlock();}};
};
class Swallowed {
public:
    using Sink=std::function<void(const std::string&)>;
    void sink(Sink s){Spin::Guard l(m_);sink_=std::move(s);last_.clear();}
    // Writes "<where> failed (carried on): <what>" unless the last failure at `where` said the same. True when written.
    bool log(const std::string& where,const std::string& what){
        Sink out;std::string line;
        {Spin::Guard l(m_);
         auto& seen=last_[where];
#ifndef MUTANT_SWALLOW_REPEAT
         if(seen==what&&!what.empty())return false;
#endif
         seen=what;out=sink_;line=where+" failed (carried on): "+what;}
        if(out)out(line);
        return bool(out);
    }
    // The place worked again: its next failure is news.
    void clear(const std::string& where){
#ifndef MUTANT_SWALLOW_NO_CLEAR
        Spin::Guard l(m_);last_.erase(where);
#else
        (void)where;
#endif
    }
private:
    Spin m_;Sink sink_;std::map<std::string,std::string> last_;
};
inline Swallowed& swallowed(){static Swallowed s;return s;}
inline void logSwallow(const std::string& where,const std::exception& e){swallowed().log(where,e.what());}
inline void logSwallow(const std::string& where,const std::string& what){swallowed().log(where,what);}
// For catch(...): the exception in flight is read back, so the line still says what it was.
inline void logSwallowCurrent(const std::string& where){
    try{throw;}catch(const std::exception& e){logSwallow(where,e);}catch(...){logSwallow(where,std::string("unknown error"));}
}
}
