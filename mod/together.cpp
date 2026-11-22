#include "together.h"
#include "fast_timers.h"
#include "nametag.h"
#include "../world/json.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <sstream>
namespace mod::together {
std::map<uint64_t,Facts> readFacts(const discovery::Sampler& s,uint64_t base,const std::set<uint64_t>& missions){
    std::map<uint64_t,Facts> out;if(missions.empty())return out;
    uint64_t system=0,array=0,data=0;int32_t count=0;
    if(!s.read(base+0x7c0aff8,&system,8)||!system||!s.read(system+0x108,&array,8)||!array||!s.read(array,&count,4)||!s.read(array+8,&data,8)||!data||count<=0||count>8192)return out;
    std::vector<uint8_t> blob(size_t(count)*0xa0);
    if(!s.readOnce(data,blob.data(),blob.size()))return out;
    for(int32_t i=0;i<count;++i){
        const uint8_t* e=blob.data()+size_t(i)*0xa0;uint64_t id=0,resource=0;std::memcpy(&id,e+0x38,8);
        if(!id||!missions.count(id))continue;
        Facts f;std::memcpy(&f.flags,e+0x30,4);std::memcpy(&resource,e,8);
        if(resource)s.read(resource+0x40,&f.number,2);
        out[id]=f;}
    return out;
}
static double metres(const Place& a,const Place& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
Step Watch::step(uint64_t now,const std::vector<orders::Order>& list,const std::vector<orders::Unit>& units,const std::map<uint64_t,Facts>& facts,
                 const std::optional<Place>& porter,const std::vector<Near>& others){
    Step out;
    // Who is near this porter now, and who was in the last minute.
    if(porter)for(auto& o:others){
#ifndef MUTANT_GROUPTOGETHER_RANGE
        if(metres(o.at,*porter)>NearMetres)continue;
#endif
        auto& n=near_[o.id];n.at=now;n.name=o.name;}
#ifndef MUTANT_GROUPTOGETHER_WINDOW
    for(auto it=near_.begin();it!=near_.end();)if(now-it->second.at>WindowMs)it=near_.erase(it);else ++it;
#endif
    std::map<uint64_t,orders::Order> next;
    for(auto& o:list){
        next[o.id]=o;
#ifndef MUTANT_GROUPTOGETHER_STORY
        if(!orders::shareable(o))continue;   // a main or sub order is the story: never said
#endif
        if(o.state==orders::Progress){
            auto& r=runs_[o.id];int n=0;for(auto& u:units)if(u.mission==o.id)++n;
            r.cases=std::max(r.cases,n);   // the rows of its cargo, as many as were seen while it was under way
            auto f=facts.find(o.id);if(f!=facts.end())r.facts=f->second;
            continue;}
        auto was=seen_.find(o.id);
        const bool done=o.state==SuccessState||o.result==orders::Completed;
        auto run=runs_.find(o.id);
#ifndef MUTANT_GROUPTOGETHER_PRIMED
        const bool started=primed_&&was!=seen_.end()&&was->second.state==orders::Progress;
#else
        const bool started=was==seen_.end()||was->second.state==orders::Progress;
#endif
        if(done&&started){
            Delivery d;d.order=o.id;
            if(run!=runs_.end()){d.cases=run->second.cases;d.number=run->second.facts.number;d.premium=(run->second.facts.flags&PremiumFlag)!=0;}
            std::ostringstream log;log<<"TOGETHER order "<<std::hex<<o.id<<std::dec<<" (no. "<<d.number<<") completed here: "<<d.cases<<" cases"<<(d.premium?", premium":"");
#ifndef MUTANT_GROUPTOGETHER_SKIP
            if(skip_.erase(o.id)){log<<", by the mod's request for a party: not said";out.log.push_back(log.str());if(run!=runs_.end())runs_.erase(run);continue;}
#endif
            if(porter)d.place={(*porter)[0],(*porter)[2],(*porter)[1]};   // the game's axes, as the server keeps places
            for(auto& n:near_){if(d.helpers.size()>=HelpersMax)break;d.helpers.push_back(n.first);d.names.push_back(n.second.name);}
#ifndef MUTANT_GROUPTOGETHER_ALONE
            if(d.helpers.empty()||!porter){log<<(porter?", nobody near: not said":", where the porter is unknown: not said");out.log.push_back(log.str());if(run!=runs_.end())runs_.erase(run);continue;}
#endif
            log<<", "<<d.helpers.size()<<" near: said";out.log.push_back(log.str());
            out.deliveries.push_back(std::move(d));}
        if(run!=runs_.end())runs_.erase(run);
        skip_.erase(o.id);}
    seen_=std::move(next);primed_=true;
    return out;
}
Read parseRead(const std::string& text){
    Read r;
    try{
        auto d=json::parse(text);
        if(d.get("format").integer()!=1||!d.get("version").isString())return r;
        r.version=d.get("version").string();r.on=d.get("on").boolean(true);r.known=d.get("known").boolean(true);r.full=d.get("full").boolean();
        const auto& t=mod::activeTimers();
        r.waitMs=uint64_t(std::clamp<int64_t>(d.get("wait_ms").integer(),int64_t(t.togetherWaitMinMs),int64_t(t.togetherWaitMaxMs)));
        for(auto& c:d.get("credits").items()){
            Credit k;k.id=c.get("id").string();k.from=c.get("from").string();k.order=c.get("order").integer();k.number=c.get("number").integer();
            k.cases=c.get("cases").integer();k.likes=c.get("likes").integer();k.age=c.get("age").integer();k.premium=c.get("premium").boolean();
            for(auto& w:c.get("with").items())if(w.isString()&&k.with.size()<HelpersMax)k.with.push_back(w.string());
            if(k.id.empty()||k.likes<1)continue;
            r.credits.push_back(k);}
        r.read=true;
    }catch(const std::exception&){r=Read{};}
    return r;
}
Said parseSaid(int status,const std::string& text){
    Said s;s.status=status;
    try{
        auto d=json::parse(text);
        if(status!=200){s.message=d.get("message").string();return s;}
        for(auto& c:d.get("credited").items())s.credited.emplace_back(uint64_t(c.get("id").integer()),c.get("name").string());
        s.refused=d.get("refused").items().size();
    }catch(const std::exception&){}
    return s;
}
std::string body(const Delivery& d,uint64_t me){
    json::Value v=json::Value::object();v.set("order",int64_t(d.order));v.set("number",int64_t(d.number));v.set("cases",int64_t(d.cases));v.set("premium",d.premium);
    v.set("x",d.place[0]);v.set("y",d.place[1]);v.set("z",d.place[2]);v.set("me",int64_t(me));
    json::Value h=json::Value::array();for(auto id:d.helpers)h.push(int64_t(id));v.set("helpers",h);
    return v.dump();
}
static std::u16string named(const std::string& name){auto n=nametag::fromUtf8(name);while(!n.empty()&&n.back()==u' ')n.pop_back();return n.empty()?u"a porter":n;}
static std::u16string number(int64_t n){std::u16string out;for(char c:std::to_string(n))out+=char16_t(c);return out;}
static std::u16string names(const std::vector<std::string>& list){
    std::u16string out;
    for(size_t i=0;i<list.size();++i){
        if(i==3){out+=u" and "+number(int64_t(list.size()-3))+u" more";break;}
        if(i)out+=i+1==list.size()?u" and ":u", ";
        out+=named(list[i]);}
    return out;
}
std::u16string creditLine(const Credit& c){
    std::u16string line=u"Delivered together with "+named(c.from);
    if(!c.with.empty())line+=u", "+names(c.with);
    line+=u":";
    if(c.number>0)line+=u" order no. "+number(c.number)+u",";
    line+=u" "+number(c.cases)+(c.cases==1?u" case":u" cases");
    if(c.premium)line+=u", premium";
    line+=u". "+number(c.likes)+(c.likes==1?u" like.":u" likes.");
    return line;
}
std::u16string deliveredLine(const std::vector<std::string>& list){return u"Delivered together with "+names(list)+u": they are credited.";}
std::vector<Credit> Told::take(const Read& r){
    std::vector<Credit> out;if(!r.read)return out;
    const bool first=first_;first_=false;
    for(auto& c:r.credits){
#ifndef MUTANT_GROUPTOGETHER_STALE
        if(first&&c.age>FreshSeconds){told_.insert(c.id);continue;}   // from before this game: in the like history already
#endif
#ifndef MUTANT_GROUPTOGETHER_TWICE
        if(!told_.insert(c.id).second)continue;
#endif
        out.push_back(c);}
    return out;
}
Courier::Courier(Get get,Post post,std::function<void(const std::string&)> log):get_(std::move(get)),post_(std::move(post)),log_(std::move(log)){thread_=std::thread([this]{run();});}
Courier::~Courier(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
void Courier::send(std::string body){{std::lock_guard<std::mutex> g(lock_);if(out_.size()<64)out_.push_back(std::move(body));}wake_.notify_all();}
std::vector<Read> Courier::reads(){std::lock_guard<std::mutex> g(lock_);std::vector<Read> out;out.swap(reads_);return out;}
std::vector<Said> Courier::said(){std::lock_guard<std::mutex> g(lock_);std::vector<Said> out;out.swap(said_);return out;}
void Courier::run(){
    unsigned failures=0;std::string since;auto next=std::chrono::steady_clock::now();
    std::unique_lock<std::mutex> g(lock_);
    while(!stop_){
        while(!out_.empty()&&!stop_){
            std::string b=std::move(out_.front());out_.pop_front();g.unlock();
            Result r;try{r=post_(b);}catch(const std::exception&){r=Result{};}
            Said s=parseSaid(r.status,r.body);
            if(r.status!=200)log_("TOGETHER the server refused a delivery: status "+std::to_string(r.status)+(s.message.empty()?std::string():" ("+s.message+")")+"\n");
            g.lock();if(said_.size()<16)said_.push_back(std::move(s));
            next=std::chrono::steady_clock::now();}   // read the credits again soon after saying one
        if(stop_)break;
        if(std::chrono::steady_clock::now()>=next){
            g.unlock();
            Result r;try{r=get_(since);}catch(const std::exception&){r=Result{};}
            Read a;if(r.status==200)a=parseRead(r.body);
            uint64_t wait=a.waitMs;
            const auto& t=mod::activeTimers();
            if(a.read)failures=0;else{failures=std::min(failures+1,6u);wait=std::min<uint64_t>(t.togetherFailWaitMs<<(failures-1),t.togetherWaitMaxMs);}
            g.lock();
            if(a.read){if(reads_.size()>=16){reads_.clear();since.clear();}else{since=a.version;reads_.push_back(std::move(a));}}
            next=std::chrono::steady_clock::now()+std::chrono::milliseconds(wait);}
        wake_.wait_until(g,next,[&]{return stop_||!out_.empty();});
    }
}
}
