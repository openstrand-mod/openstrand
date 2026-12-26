// The case ledger's courier (casecourier.h) with stand-ins for HTTP: readNow() wakes the thread and reads the feed at once,
// skipping the wait the feed asked for (wait_ms), without ever making the caller wait; reads it asks for are at least
// ReadNowGapMs apart; nothing is read before place(); requests still go out first and in order.
#include "casecourier.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include "../common/test_support.h"
using namespace mod::caseledger;
using Clock=std::chrono::steady_clock;
static const char* Feed3000=R"({"format":1,"version":"v1","full":false,"on":true,"wait_ms":3000,"cases":[],"removed":[]})";
static void sleepMs(int ms){std::this_thread::sleep_for(std::chrono::milliseconds(ms));}
static bool until(const std::function<bool()>& f,int ms){for(int i=0;i<ms;++i){if(f())return true;sleepMs(1);}return f();}

// The feed's own wait is 3 s: without a poke the second read is 3 s away; a poke reads within a few hundred ms.
static void pokeReadsAtOnce(){
    std::atomic<unsigned> gets{0};
    Courier c([&](const std::string&){++gets;return Result{200,Feed3000};},[](const std::string&){return Result{200,"{}"};},[](const std::string&){});
    c.readNow();sleepMs(150);CHECK(gets==0&&c.read()==0);   // not placed: nothing is read
    c.place(226,10,20);
    CHECK(until([&]{return gets==1;},1000));
    sleepMs(400);CHECK(gets==1);                           // waiting out wait_ms
    const auto t0=Clock::now();c.readNow();
    CHECK(until([&]{return gets==2;},1000));
    const auto took=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-t0).count();
    CHECK(took<500);
    CHECK(c.feeds().size()==2);
    sleepMs(300);CHECK(gets==2);                           // and the wait starts over
}
// A flood of pokes is one read per gap, not one per poke.
static void pokesAreSpaced(){
    std::atomic<unsigned> gets{0};
    Courier c([&](const std::string&){++gets;return Result{200,Feed3000};},[](const std::string&){return Result{200,"{}"};},[](const std::string&){});
    c.place(226,0,0);CHECK(until([&]{return gets==1;},1000));
    const auto t0=Clock::now();for(int i=0;i<50;++i){c.readNow();sleepMs(2);}
    sleepMs(50);
    const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-t0).count();
    CHECK(gets>=2&&gets<=2+ms/int(ReadNowGapMs)+1);
}
// readNow() returns at once even while a read is running (a slow server), and the poke then makes one more read.
static void neverBlocks(){
    std::atomic<unsigned> gets{0};
    Courier c([&](const std::string&){++gets;sleepMs(400);return Result{200,Feed3000};},[](const std::string&){return Result{200,"{}"};},[](const std::string&){});
    c.place(226,0,0);CHECK(until([&]{return gets==1;},1000));   // the first read is under way for 400 ms
    const auto t0=Clock::now();c.readNow();c.readNow();
    const auto took=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-t0).count();
    CHECK(took<100);
    CHECK(until([&]{return gets==2;},1500));
    sleepMs(100);CHECK(gets==2);                                // two pokes while it ran: one more read
}
// A request goes out before the read a poke asks for.
static void requestsFirst(){
    std::vector<std::string> order;std::mutex m;
    Courier c([&](const std::string&){std::lock_guard<std::mutex> g(m);order.push_back("get");return Result{200,Feed3000};},
              [&](const std::string&){std::lock_guard<std::mutex> g(m);order.push_back("post");return Result{200,"{}"};},[](const std::string&){});
    c.place(226,0,0);CHECK(until([&]{return c.read()==1;},1000));
    Request q;q.tag=1;q.op=Op::Release;q.id="c1";
    c.send({q});c.readNow();
    CHECK(until([&]{return c.read()==2&&c.sent()==1;},1500));
    std::lock_guard<std::mutex> g(m);CHECK(order.size()==3&&order[1]=="post"&&order[2]=="get");
}
// Moving far within one area reads the feed whole again (since=0) from the new place; small moves keep the cursor.
static void farMoveReadsWhole(){
    std::vector<std::string> qs;std::mutex m;
    Courier c([&](const std::string& q){std::lock_guard<std::mutex> g(m);qs.push_back(q);return Result{200,Feed3000};},
              [](const std::string&){return Result{200,"{}"};},[](const std::string&){});
    c.place(100,1441,709);CHECK(until([&]{return c.read()==1;},1000));
    c.place(100,1500,760);c.readNow();CHECK(until([&]{return c.read()==2;},1000));       // 78 m: the cursor stays
    c.place(100,-1986,-477);c.readNow();CHECK(until([&]{return c.read()==3;},1000));     // 3.4 km: whole again
    c.place(100,-1900,-470);c.readNow();CHECK(until([&]{return c.read()==4;},1000));     // 86 m from the new centre
    std::lock_guard<std::mutex> g(m);CHECK(qs.size()==4);
    CHECK(qs[0].rfind("?since=0&",0)==0);
    CHECK(qs[1].rfind("?since=v1&",0)==0);
    CHECK(qs[2].rfind("?since=0&",0)==0&&qs[2].find("x=-1986")!=std::string::npos);
    CHECK(qs[3].rfind("?since=v1&",0)==0);
}
// Each read names the run of a job he is in, and a change is said at once: the server keeps the run's crates while anyone names it.
static void runIsNamed(){
    std::vector<std::string> qs;std::mutex m;const auto has=[&](size_t i,const char* what){std::lock_guard<std::mutex> g(m);const std::string w=what;return i<qs.size()&&qs[i].size()>=w.size()&&!qs[i].compare(qs[i].size()-w.size(),w.size(),w);};
    Courier c([&](const std::string& q){std::lock_guard<std::mutex> g(m);qs.push_back(q);return Result{200,Feed3000};},[](const std::string&){return Result{200,"{}"};},[](const std::string&){});
    c.place(226,0,0);CHECK(until([&]{return c.read()==1;},1000)&&has(0,"&job=0"));
    c.inRun(4000000000u);CHECK(until([&]{return c.read()==2;},1000)&&has(1,"&job=4000000000"));
    for(int i=0;i<20;++i){c.inRun(4000000000u);sleepMs(10);}CHECK(c.read()==2);                 // the same again: nothing to say
    c.inRun(0);CHECK(until([&]{return c.read()==3;},1000)&&has(2,"&job=0"));
}
static void policyOff(){
    Courier c([](const std::string&){return Result{403,"{}"};},[](const std::string&){return Result{};},[](const std::string&){});
    c.place(1,0,0);std::vector<FeedRead> feeds;
    CHECK(until([&]{auto next=c.feeds();feeds.insert(feeds.end(),next.begin(),next.end());return !feeds.empty();},1000));
    CHECK(feeds.size()==1&&feeds[0].status==403&&feeds[0].feed.read&&!feeds[0].feed.on&&!feeds[0].feed.worldOn);
}
int main(){policyOff();runIsNamed();
    pokeReadsAtOnce();pokesAreSpaced();neverBlocks();requestsFirst();farMoveReadsWhole();
    if(failures)return 1;
    std::puts("casecourier tests passed");return 0;
}
