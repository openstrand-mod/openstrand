#include "groupmarkers.h"
#include "../common/hash.h"
#include "fast_timers.h"
#include "serverinfo.h"
#include "../world/json.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
namespace mod::groupmarkers {
namespace {
bool inside(double x,double y,double z){return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&std::fabs(x)<=Range&&std::fabs(y)<=Range&&std::fabs(z)<=Range;}
}
std::optional<std::vector<Pin>> Own::update(const std::vector<marker::Record>& records,uint32_t areaNow){
#ifndef MUTANT_GROUPMARKERS_PARTIAL
    if(records.size()!=marker::Records)return std::nullopt;   // a menu or a load: the block is not there
#endif
    std::vector<Pin> out;
    for(auto& r:records){
#ifndef MUTANT_GROUPMARKERS_UNUSED
        if(!r.used)continue;
#endif
#ifndef MUTANT_GROUPMARKERS_STAMPED
        if(marker::stamped(r.position))continue;   // the partner path's own pin or ping
#endif
        if(r.group>=marker::Groups||r.point>=marker::Points||!inside(r.position[0],r.position[1],r.position[2]))continue;
        Pin p;p.x=r.position[0];p.y=r.position[1];p.z=r.position[2];p.group=r.group;p.point=r.point;p.area=areaNow;
#ifndef MUTANT_GROUPMARKERS_AREA
        for(auto& o:last_)if(o.group==p.group&&o.point==p.point&&o.x==p.x&&o.y==p.y&&o.z==p.z){p.area=o.area;break;}
#endif
        out.push_back(p);}
    std::sort(out.begin(),out.end(),[](const Pin& a,const Pin& b){return a.group!=b.group?a.group<b.group:a.point<b.point;});
    out.erase(std::unique(out.begin(),out.end(),[](const Pin& a,const Pin& b){return a.group==b.group&&a.point==b.point;}),out.end());   // the server takes one per group and point
    last_=out;return out;
}
std::string body(const std::vector<Pin>& pins){
    json::Value list=json::Value::array();
    for(auto& p:pins){json::Value v=json::Value::object();v.set("x",double(p.x));v.set("y",double(p.y));v.set("z",double(p.z));v.set("area",int64_t(p.area));
        v.set("group",int64_t(p.group));v.set("point",int64_t(p.point));list.push(v);}
    json::Value d=json::Value::object();d.set("pins",list);return d.dump();
}
std::optional<std::string> Outbox::due(const std::vector<Pin>& pins,uint64_t now){
    const auto& t=mod::activeTimers();
    if(said_&&pins==last_){
#ifndef MUTANT_GROUPMARKERS_REFRESH
        if(now<at_+t.groupMarkersRefreshMs)return std::nullopt;
#else
        return std::nullopt;
#endif
    }else if(said_){
#ifndef MUTANT_GROUPMARKERS_GAP
        if(now<at_+t.groupMarkersGapMs)return std::nullopt;
#endif
    }
    said_=true;last_=pins;at_=now;return body(pins);
}
Answer parse(const std::string& text){
    Answer a;
    try{
        auto d=json::parse(text);if(d.get("format").integer()!=1)return a;
        a.on=d.get("on").boolean();{const auto w=d.get("wait_ms").integer();a.waitMs=w>0?uint64_t(w):0;}
        for(auto& p:d.get("players").items()){
            Player n;n.id=p.get("id").string();n.name=p.get("name").string();if(n.id.empty())continue;
            for(auto& q:p.get("pins").items()){
                const double x=q.get("x").real(NAN),y=q.get("y").real(NAN),z=q.get("z").real(NAN);const int64_t g=q.get("group").integer(-1),k=q.get("point").integer(-1),area=q.get("area").integer(0);
                if(!inside(x,y,z)||g<0||g>=int64_t(marker::Groups)||k<0||k>=int64_t(marker::Points)||area<0||area>65535)continue;
                Pin pin;pin.x=float(x);pin.y=float(y);pin.z=float(z);pin.group=uint8_t(g);pin.point=uint8_t(k);pin.area=uint32_t(area);n.pins.push_back(pin);}
            a.players.push_back(std::move(n));}
        a.read=true;
    }catch(const std::exception&){a=Answer{};}
    return a;
}
std::u16string label(const std::string& name){
    auto w=serverinfo::wide(name);
    while(!w.empty()&&w.front()==u' ')w.erase(w.begin());
    if(w.size()>NameUnits){size_t k=NameUnits;
#ifndef MUTANT_GROUPMARKERS_SPLIT
        if(w[k-1]>=0xd800&&w[k-1]<0xdc00)--k;   // a surrogate pair is kept whole or not at all
#endif
        w.resize(k);}
    while(!w.empty()&&w.back()==u' ')w.pop_back();
    if(w.empty())w=u"A player";
    return w+u"'s marker";
}
uint64_t iconId(const std::string& player,uint8_t group,uint8_t point){
    uint64_t h=common::fnv1a64(player,common::Fnv64ShortBasis);
    h=common::fnv1a64Bytes(&group,1,h);h=common::fnv1a64Bytes(&point,1,h);
#ifndef MUTANT_GROUPMARKERS_IDS
    return 0x4d4d000000000000ull|(h&0xffffffffffffull);
#else
    return 0x4d50000000000000ull|(h&0xffffffffffffull);
#endif
}
std::vector<mapicons::Icon> icons(const Answer& a){
    std::vector<mapicons::Icon> out;
#ifndef MUTANT_GROUPMARKERS_OFF
    if(!a.read||!a.on)return out;
#endif
    for(auto& p:a.players){
        const auto name=label(p.name);
        for(auto& pin:p.pins){
#ifndef MUTANT_GROUPMARKERS_MANY
            if(out.size()==mapicons::MaxIcons)return out;
#endif
            mapicons::Icon n;n.x=pin.x;n.y=pin.y;n.z=pin.z;n.area=pin.area;n.id=iconId(p.id,pin.group,pin.point);
            const size_t k=std::min(name.size(),mapicons::NameChars);std::memcpy(n.name,name.data(),k*sizeof(char16_t));n.name[k]=0;
            out.push_back(n);}}
    return out;
}
Link::Link(Get get,Post post,mapicons::Board& board,uint64_t readMs,uint64_t failMs):get_(std::move(get)),post_(std::move(post)),board_(board),readMs_(readMs),failMs_(failMs){thread_=std::thread([this]{run();});}
Link::~Link(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
void Link::offer(std::string body){{std::lock_guard<std::mutex> g(lock_);pending_=std::move(body);}wake_.notify_all();}
Link::Counters Link::counters() const {std::lock_guard<std::mutex> g(lock_);return counters_;}
void Link::run(){
    using Clock=std::chrono::steady_clock;
    unsigned failures=0;auto nextRead=Clock::now(),nextPost=Clock::now();
    std::unique_lock<std::mutex> g(lock_);
    while(!stop_){
        const auto now=Clock::now();
        const auto& t=mod::activeTimers();
        const uint64_t readMs=readMs_==ReadMs?t.groupMarkersReadMs:readMs_;
        const uint64_t failMs=failMs_==FailMs?t.groupMarkersFailMs:failMs_;
        if(pending_&&now>=nextPost){
            std::string body=*pending_;g.unlock();
            Result r;try{r=post_(body);}catch(const std::exception&){r=Result{};}
            g.lock();++counters_.posts;counters_.lastStatus=r.status;
            if(r.status==200){if(pending_&&*pending_==body)pending_.reset();}
            else{++counters_.refused;nextPost=Clock::now()+std::chrono::milliseconds(failMs);}   // kept, unless a newer set replaces it
            continue;}
        if(now>=nextRead){
            g.unlock();
            Result r;try{r=get_();}catch(const std::exception&){r=Result{};}
            Answer a;if(r.status==200)a=parse(r.body);
            auto v=icons(a);
            g.lock();++counters_.reads;
            if(a.read)failures=0;else ++failures;
#ifndef MUTANT_GROUPMARKERS_STUCK
            if(a.read||failures>=2){
#else
            if(a.read&&a.on){
#endif
                counters_.on=a.read&&a.on;counters_.shown=unsigned(v.size());counters_.players=unsigned(a.on?a.players.size():0);board_.publish(v);}
            const uint64_t wait=a.read?std::max(readMs,std::min(a.waitMs,t.groupMarkersMaxWaitMs)):failMs;
            nextRead=Clock::now()+std::chrono::milliseconds(wait);
            continue;}
        auto until=nextRead;if(pending_&&nextPost<until)until=nextPost;
        wake_.wait_until(g,until,[&]{return stop_||(pending_&&Clock::now()>=nextPost);});
    }
}
}
