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
std::vector<Answered> Courier::answers(){std::lock_guard<std::mutex> g(lock_);std::vector<Answered> out;out.swap(answered_);return out;}
std::vector<FeedRead> Courier::feeds(){std::lock_guard<std::mutex> g(lock_);std::vector<FeedRead> out;out.swap(feeds_);return out;}
void Courier::run(){
    unsigned failures=0;std::string since;int64_t readArea=-1;
    auto next=std::chrono::steady_clock::now();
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
        if(placed_&&std::chrono::steady_clock::now()>=next){
            const int64_t area=area_;const double x=x_,z=z_;
            g.unlock();
            if(area!=readArea){since.clear();readArea=area;}   // another area: read it whole
            std::ostringstream query;query.precision(9);
            query<<"?since="<<(since.empty()?"0":since)<<"&area="<<area<<"&x="<<x<<"&z="<<z<<"&r="<<FeedRadius;
            Result r;try{r=get_(query.str());}catch(const std::exception&){r=Result{};}
            Feed f;if(r.status==200)f=parseFeed(r.body);
            read_.fetch_add(1,std::memory_order_relaxed);
            if(!f.read)log_("CASES the feed could not be read: status "+std::to_string(r.status)+"\n");
            // A page that is not the last: read the next at once.
            const uint64_t wait=f.read&&f.more?0:delayAfter(f,failures);
            if(f.read&&f.more)failures=0;
            g.lock();
            if(f.read){if(feeds_.size()>=16){feeds_.clear();since.clear();}else{since=f.version;feeds_.push_back({r.status,std::move(f)});}}
            next=std::chrono::steady_clock::now()+std::chrono::milliseconds(wait);}
        if(!placed_)wake_.wait(g,[&]{return stop_||!out_.empty()||placed_;});
        else wake_.wait_until(g,next,[&]{return stop_||!out_.empty();});
    }
}
}
