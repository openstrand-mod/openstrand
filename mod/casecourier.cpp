#include "casecourier.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>
#include <stdexcept>
namespace mod::caseledger {
uint64_t delayAfter(const Feed& f,unsigned& failures){
    if(f.read){failures=0;return f.waitMs;}
    failures=std::min(failures+1,6u);return std::min<uint64_t>(FailWaitMs<<(failures-1),WaitMaxMs);
}
Courier::Courier(Get get,Post post,std::function<void(const std::string&)> log):get_(std::move(get)),post_(std::move(post)),log_(std::move(log)){thread_=std::thread([this]{run();});}
Courier::~Courier(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
void Courier::send(std::vector<Request> rs){
    if(rs.empty())return;
    {std::lock_guard<std::mutex> g(lock_);for(auto& r:rs)out_.push_back(std::move(r));}
    wake_.notify_all();
}
void Courier::place(int64_t area,double x,double z){
    std::lock_guard<std::mutex> g(lock_);
    const bool first=!placed_;placed_=true;area_=area;x_=x;z_=z;
    if(first)wake_.notify_all();
}
void Courier::inRun(uint32_t run,int64_t start,uint64_t turn){
    {std::lock_guard<std::mutex> g(lock_);if(run_==run&&start_==start&&turn_==turn)return;run_=run;start_=start;turn_=turn;
#ifndef MUTANT_CASECOURIER_RUN_LATER
     poked_=true;
#endif
    }
    wake_.notify_all();
}
void Courier::readNow(){
    {std::lock_guard<std::mutex> g(lock_);poked_=true;}
    wake_.notify_all();
#ifdef MUTANT_CASECOURIER_READNOW_BLOCKS
    const uint64_t before=read_.load(std::memory_order_relaxed);   // the mutant: waits for the read it asked for
    for(int i=0;i<2000&&read_.load(std::memory_order_relaxed)==before;++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
}
std::vector<Answered> Courier::answers(){std::lock_guard<std::mutex> g(lock_);std::vector<Answered> out;out.swap(answered_);return out;}
std::vector<FeedRead> Courier::feeds(){std::lock_guard<std::mutex> g(lock_);std::vector<FeedRead> out;out.swap(feeds_);return out;}
void Courier::run(){
    unsigned failures=0;std::string since;int64_t readArea=-1;double readX=0,readZ=0;uint32_t readRun=0;uint64_t readTurn=0;
    auto next=std::chrono::steady_clock::now(),lastRead=next-std::chrono::milliseconds(ReadNowGapMs);
    std::unique_lock<std::mutex> g(lock_);
    while(!stop_){
        // Requests first, in order; each answer goes back with the core's tag.
        while(!out_.empty()&&!stop_){
            Request q=std::move(out_.front());out_.pop_front();g.unlock();
            Result r;try{r=post_(body(q));}catch(const std::exception&){r=Result{};}
            sent_.fetch_add(1,std::memory_order_relaxed);
            g.lock();
            answered_.push_back({q.tag,r.status,std::move(r.body)});}
        if(stop_)break;
        const auto gapEnd=lastRead+std::chrono::milliseconds(ReadNowGapMs);
#ifndef MUTANT_CASECOURIER_READNOW_NOOP
        const bool pokedNow=poked_&&std::chrono::steady_clock::now()>=gapEnd;
#else
        const bool pokedNow=false;
#endif
        if(placed_&&(pokedNow||std::chrono::steady_clock::now()>=next)){
            if(pokedNow)pokedReads_.fetch_add(1,std::memory_order_relaxed);
            poked_=false;const int64_t area=area_;const double x=x_,z=z_;const uint32_t run=run_;const int64_t start=start_;const uint64_t turn=turn_;
            g.unlock();
            if(area!=readArea){since.clear();readArea=area;}   // another area: read it whole
#ifndef MUTANT_CASECOURIER_RUN_NOT_WHOLE
            if(run!=readRun||turn!=readTurn)since.clear();   // another run: its crates may lie far away, and none of them has changed since the last read
#endif
            readRun=run;readTurn=turn;
            // Far from the centre of the last whole read: read it whole again. The feed sends a change outside the radius as
            // `removed` and never again, so a case that changed while this porter was far (a friend's hand-in at the
            // destination he is walking to, a case set down there) would stay unknown when he gets there (live st9:
            // the host reached Port Knot City with no arrived copies of the units his friends had delivered).
#ifndef MUTANT_CASECOURIER_RECENTRE_NONE
            if(since.empty()||std::hypot(x-readX,z-readZ)>RecentreDistance){since.clear();readX=x;readZ=z;}
#endif
            std::ostringstream query;query.precision(9);
            query<<"?since="<<(since.empty()?"0":since)<<"&area="<<area<<"&x="<<x<<"&z="<<z<<"&r="<<FeedRadius<<"&job="<<run;
            if(run&&start)query<<"&start="<<start;
            Result r;try{r=get_(query.str());}catch(const std::exception&){r=Result{};}
            Feed f;if(r.status==200)f=parseFeed(r.body);
            f.turn=turn;
#ifndef MUTANT_CASECOURIER_OFF_IGNORED
            // A policy refusal disables cached world suppression too, even while no valid case feed is available.
            if(r.status==403){f.read=true;f.on=false;f.worldOn=false;f.version=since;}
#endif
            read_.fetch_add(1,std::memory_order_relaxed);
            if(!f.read)log_("CASES the feed could not be read: status "+std::to_string(r.status)+"\n");
            // A page that is not the last: read the next at once.
            const uint64_t wait=f.read&&f.more?0:delayAfter(f,failures);
            if(f.read&&f.more)failures=0;
            g.lock();
            if(f.read){if(feeds_.size()>=16){feeds_.clear();since.clear();}else{since=f.version;feeds_.push_back({r.status,std::move(f)});}}
            lastRead=std::chrono::steady_clock::now();next=lastRead+std::chrono::milliseconds(wait);}
        if(!placed_)wake_.wait(g,[&]{return stop_||!out_.empty()||placed_;});
        else while(!stop_&&out_.empty()){   // until a request, a poke past its gap, or the next read is due
            const auto now=std::chrono::steady_clock::now(),end=lastRead+std::chrono::milliseconds(ReadNowGapMs);
            if(now>=next||(poked_&&now>=end))break;
            wake_.wait_until(g,poked_?std::min(next,end):next);}
    }
}
}
