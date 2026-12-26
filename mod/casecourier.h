#pragma once
// The one thread that talks to the case ledger (`/coop/cases`; caseledger.h, docs/design/case-ledger.md): it sends the
// core's requests in order, each answer handed back to the game thread as (tag, status, body) for Core::reply, and
// reads the feed (`?since=V&area=N&x=&z=&r=&job=`, `&start=` from whoever began that run) at the feed's own pace (wait_ms, 500 or 3000) with backoff on failure,
// handed back parsed for Core::feed. The game thread never waits. The HTTP calls are stand-ins here (Get, Post).
#include "caseledger.h"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
namespace mod::caseledger {
constexpr uint64_t FailWaitMs=10000,WaitMaxMs=60000;
constexpr double FeedRadius=1500;
constexpr double RecentreDistance=500;   // moved this far (wire x/z) from the last whole read's centre: read whole again
constexpr uint64_t ReadNowGapMs=100;   // the least time between two reads that readNow() asked for
struct Result { int status=0; std::string body; };
struct Answered { uint64_t tag=0; int status=0; std::string body; };
struct FeedRead { int status=0; Feed feed; };
// The pause after a read: the feed's wait_ms, or the failure backoff (doubling, at most WaitMaxMs).
uint64_t delayAfter(const Feed&,unsigned& failures);
class Courier {
public:
    using Get=std::function<Result(const std::string& query)>;     // query: "?since=V&area=N&x=&z=&r=&job="
    using Post=std::function<Result(const std::string& body)>;
    Courier(Get,Post,std::function<void(const std::string&)> log);
    ~Courier();
    void send(std::vector<Request>);
    // Where the porter is: the feed is read around it, in its area (wire axes). Nothing is read until this is set.
    void place(int64_t area,double x,double z);
    // The run of a job he is in (0: none). Every read names it, which is how the server knows for how long the crates of a run are
    // wanted; when it changes the feed is read at once, and whole: that run's crates are shown him however far away they are. start: when he
    // began it himself (0: somebody else did). turn: which run of this game's it is, handed back with what is read (Feed::turn), as the same
    // job started again by the same player has the same number.
    void inRun(uint32_t run,int64_t start=0,uint64_t turn=0);
    // Read the feed at once, skipping the current wait (another game said over the relay that cases changed near it: the
    // CasesChanged signal, docs/design/case-ledger.md "The poke"). It only wakes the thread and returns: it never waits for
    // the read, and never blocks the game thread. Reads are at least ReadNowGapMs apart, so a flood of pokes is one read
    // in a gap, and a poke while a read is running makes one more read after it. Nothing is read before place().
    void readNow();
    std::vector<Answered> answers();
    std::vector<FeedRead> feeds();
    uint64_t sent() const {return sent_.load(std::memory_order_relaxed);}
    uint64_t read() const {return read_.load(std::memory_order_relaxed);}
    uint64_t pokedReads() const {return pokedReads_.load(std::memory_order_relaxed);}   // reads that began because of readNow()
private:
    void run();
    Get get_;Post post_;std::function<void(const std::string&)> log_;
    std::deque<Request> out_;std::vector<Answered> answered_;std::vector<FeedRead> feeds_;
    bool placed_=false,poked_=false;int64_t area_=0;double x_=0,z_=0;uint32_t run_=0;int64_t start_=0;uint64_t turn_=0;
    std::atomic<uint64_t> sent_{0},read_{0},pokedReads_{0};std::mutex lock_;std::condition_variable wake_;bool stop_=false;std::thread thread_;
};
}
