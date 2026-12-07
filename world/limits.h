#pragma once
// Limits per address for the HTTP side (README, "Limits per address"). A server that listens on the internet is
// reached by anyone: the secret prefix keeps them out of the world, but not off the port. The gate bounds what one
// IPv4 address can cost: how many connections it holds at once, how many requests a second it makes (a second's
// worth, `burst`, can be saved up), and how many wrong guesses (answers 404: a path or prefix that is no one's) it may
// make in a minute before it is blocked for a while. It never looks inside a request, and it remembers at most
// `tracked` addresses (the idle ones are forgotten first; when every one is busy a new address is turned away, so
// memory stays bounded). Loopback is exempt unless `loopback` says otherwise (the launcher's own server on one PC,
// and an administrator's call over SSH). Thread-safe; the clock is the caller's (milliseconds).
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
namespace world {
// Supplied by the socket, never by an HTTP header. In-process callers default to loopback.
struct AccountSource {
    uint32_t address=0x7f000001;
    bool limitLoopback=false;
    int64_t now=0; // seconds
    bool exempt() const {
#ifndef MUTANT_ACCOUNT_LOOPBACK
        return !limitLoopback&&(address>>24)==127;
#else
        return false;
#endif
    }
};
// Account creation windows are never evicted early. When all slots are live, fail closed.
class AccountLimits {
public:
    explicit AccountLimits(size_t tracked=4096):tracked_(tracked){}
    bool admit(const AccountSource& source,int64_t cap,int64_t seconds){
        if(source.exempt()||cap==0)return true;
        auto it=entries_.find(source.address);
        if(it==entries_.end()){
            for(auto e=entries_.begin();e!=entries_.end();){
                bool expired=source.now>=e->second.until;
#ifdef MUTANT_ACCOUNT_WINDOW
                expired=false;
#endif
                if(expired)e=entries_.erase(e);else ++e;}
#ifndef MUTANT_ACCOUNT_TRACKED
            if(entries_.size()>=tracked_)return false;
#endif
            it=entries_.emplace(source.address,Entry{source.now+seconds,seconds,0}).first;}
        auto& e=it->second;
        // A changed window starts afresh; a changed cap applies to the existing count.
        bool expired=source.now>=e.until;
#ifdef MUTANT_ACCOUNT_WINDOW
        expired=false;
#endif
        if(expired||e.seconds!=seconds)e={source.now+seconds,seconds,0};
#ifndef MUTANT_ACCOUNT_CAP
        if(e.count>=cap)return false;
#endif
        ++e.count;return true;
    }
private:
    struct Entry {int64_t until,seconds,count;};
    size_t tracked_;std::map<uint32_t,Entry> entries_;
};
// One token bucket per account, shared by all of its HTTP credentials and addresses.
// Called under its owner's mutex. Busy buckets cannot be displaced to reset a player's allowance.
class PlayerLimits {
public:
    explicit PlayerLimits(size_t tracked=65536):tracked_(tracked){}
    bool request(const std::string& account,uint64_t now,int64_t rate,int64_t burst){
        if(account.empty()||rate==0)return true;
        auto it=entries_.find(account);
        if(it==entries_.end()){
            if(entries_.size()>=tracked_){
                auto victim=entries_.end();
                for(auto e=entries_.begin();e!=entries_.end();++e)
                    if(available(e->second,now,rate,burst)>=burst){victim=e;break;}
#ifndef MUTANT_PLAYER_TRACKED
                if(victim==entries_.end())return false;
#endif
                if(victim!=entries_.end())entries_.erase(victim);}
            it=entries_.emplace(account,Entry{double(burst),now}).first;}
        auto& e=it->second;e.tokens=available(e,now,rate,burst);e.filled=std::max(now,e.filled);
#ifndef MUTANT_PLAYER_RATE
        if(e.tokens<1)return false;
#endif
        e.tokens-=1;return true;
    }
private:
    struct Entry {double tokens;uint64_t filled;};
    static double available(const Entry& e,uint64_t now,int64_t rate,int64_t burst){
        return std::min(double(burst),e.tokens+double(now>e.filled?now-e.filled:0)*double(rate)/1000.0);}
    size_t tracked_;std::map<std::string,Entry> entries_;
};
struct GateConfig {
    int connections=8;          // connections one address holds at once (0: no cap)
    double rate=20,burst=200;   // requests a second one address may make, and how many can be saved up (rate 0: no cap)
    int strikes=30;             // answers 404 in one minute that block the address (0: never)
    uint64_t blockMs=15*60*1000;// how long a block lasts
    size_t tracked=4096;        // addresses remembered at once
    bool loopback=false;        // apply the limits to 127.0.0.0/8 as well
};
class Gate {
public:
    explicit Gate(GateConfig c={}):c_(c){}
    enum class Open : uint8_t { Ok, Busy, Blocked, Full };
    // A new connection from `ip` (host order). Ok: counted, close() when it ends. Anything else: turn it away.
    Open open(uint32_t ip,uint64_t now){
        std::lock_guard<std::mutex> g(lock_);
        if(exempt(ip))return Open::Ok;
        Entry* e=find(ip,now);
        if(!e)return Open::Full;
        e->seen=now;
#ifndef MUTANT_GATE_BLOCK
        if(e->blockedUntil>now)return Open::Blocked;
#endif
#ifndef MUTANT_GATE_CONNECTIONS
        if(c_.connections>0&&e->open>=c_.connections)return Open::Busy;
#endif
        ++e->open;return Open::Ok;}
    void close(uint32_t ip){
        std::lock_guard<std::mutex> g(lock_);
        if(exempt(ip))return;
        auto it=entries_.find(ip);if(it!=entries_.end()&&it->second.open>0)--it->second.open;}
    // One request: false when the address is over its rate (answer 429 and close) or blocked.
    bool request(uint32_t ip,uint64_t now){
        std::lock_guard<std::mutex> g(lock_);
        if(exempt(ip))return true;
        Entry* e=find(ip,now);if(!e)return false;
        e->seen=now;
        if(e->blockedUntil>now)return false;
        if(c_.rate<=0)return true;
        e->tokens=std::min(c_.burst,e->tokens+double(now-e->filled)*c_.rate/1000.0);e->filled=now;
#ifndef MUTANT_GATE_RATE
        if(e->tokens<1)return false;
#endif
        e->tokens-=1;return true;}
    // What the server answered. A 404 is a strike; `strikes` of them within a minute block the address for blockMs.
    // True when this answer blocked it (the caller logs it once).
    bool answered(uint32_t ip,int status,uint64_t now){
        std::lock_guard<std::mutex> g(lock_);
        if(exempt(ip)||status!=404||c_.strikes<=0)return false;
        Entry* e=find(ip,now);if(!e)return false;
        if(now-e->windowStart>=60000){e->windowStart=now;e->strikes=0;}
        ++e->strikes;
#ifndef MUTANT_GATE_STRIKES
        if(e->strikes>=c_.strikes&&e->blockedUntil<=now){e->blockedUntil=now+c_.blockMs;e->strikes=0;return true;}
#endif
        return false;}
    bool blocked(uint32_t ip,uint64_t now) const {
        std::lock_guard<std::mutex> g(lock_);auto it=entries_.find(ip);return it!=entries_.end()&&it->second.blockedUntil>now;}
    size_t tracked() const {std::lock_guard<std::mutex> g(lock_);return entries_.size();}
private:
    struct Entry { int open=0,strikes=0;double tokens=0;uint64_t filled=0,seen=0,windowStart=0,blockedUntil=0; };
    bool exempt(uint32_t ip) const {return !c_.loopback&&(ip>>24)==127;}
    // The entry of `ip`, made when new. When the table is full the idle address seen longest ago goes (no connection
    // open, not blocked, its bucket full again); none: nullptr.
    Entry* find(uint32_t ip,uint64_t now){
        auto it=entries_.find(ip);
        if(it!=entries_.end())return &it->second;
#ifndef MUTANT_GATE_UNBOUNDED
        if(entries_.size()>=c_.tracked){
            auto victim=entries_.end();
            for(auto e=entries_.begin();e!=entries_.end();++e){
                const Entry& x=e->second;
                bool idle=x.open==0&&x.blockedUntil<=now&&(c_.rate<=0||x.tokens+double(now-x.filled)*c_.rate/1000.0>=c_.burst);
                if(idle&&(victim==entries_.end()||x.seen<victim->second.seen))victim=e;}
            if(victim==entries_.end())return nullptr;
            entries_.erase(victim);}
#endif
        Entry e;e.tokens=c_.burst;e.filled=now;e.seen=now;e.windowStart=now;
        return &entries_.emplace(ip,e).first->second;}
    GateConfig c_;mutable std::mutex lock_;std::map<uint32_t,Entry> entries_;
};
// The server's connections at once (--max-connections), with the one each is waiting for. When every place is taken,
// a new connection takes the place of the one that has waited longest for its next request (an idle keep-alive, or a
// connection that never sent anything): connections held open and idle cannot lock every player out (review X5).
// A connection in the middle of a request is never taken (--request-seconds bounds that). Thread-safe; the clock is
// the caller's (milliseconds).
class Connections {
public:
    using Id=uint64_t;
    explicit Connections(size_t most):most_(most){}
    // A place for a new connection with `handle` (its socket): its id, or 0 when every place is busy in a request.
    // `evict(handle)` is called, under the table's lock, for the idle connection whose place it takes: it must make
    // that connection end (shutdown), never close the handle (its own thread does, after close()).
    Id open(int64_t handle,uint64_t now,const std::function<void(int64_t)>& evict){
        std::lock_guard<std::mutex> g(lock_);
        size_t live=0;for(auto& e:entries_)live+=!e.second.evicted;
        if(live>=most_){
#ifndef MUTANT_CONN_EVICT
            auto victim=entries_.end();
            for(auto e=entries_.begin();e!=entries_.end();++e)
                if(!e->second.evicted&&e->second.idleSince&&(victim==entries_.end()||e->second.idleSince<victim->second.idleSince))victim=e;
            if(victim==entries_.end())return 0;
            victim->second.evicted=true;evict(victim->second.handle);++evicted_;
            // The evicted one keeps its entry (not counted) until its own thread has ended and closed it.
#else
            (void)evict;return 0;
#endif
        }
        const Id id=++next_;entries_.emplace(id,Entry{handle,now?now:1,false});return id;}
    // Waiting for the next request (idle) since `now`, or in one (busy).
    void idle(Id id,uint64_t now){std::lock_guard<std::mutex> g(lock_);auto it=entries_.find(id);if(it!=entries_.end())it->second.idleSince=now?now:1;}
    void busy(Id id){std::lock_guard<std::mutex> g(lock_);auto it=entries_.find(id);if(it!=entries_.end())it->second.idleSince=0;}
    void close(Id id){std::lock_guard<std::mutex> g(lock_);entries_.erase(id);}
    size_t count() const {std::lock_guard<std::mutex> g(lock_);size_t n=0;for(auto& e:entries_)n+=!e.second.evicted;return n;}
    uint64_t evicted() const {std::lock_guard<std::mutex> g(lock_);return evicted_;}
private:
    struct Entry {int64_t handle;uint64_t idleSince;bool evicted;};   // idleSince 0: busy in a request
    size_t most_;Id next_=0;uint64_t evicted_=0;mutable std::mutex lock_;std::map<Id,Entry> entries_;
};
}
