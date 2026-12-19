#include "groupfootpaths.h"
#include "image.h"
#include "fast_timers.h"
#include "../world/json.h"
#include <algorithm>
#include <chrono>
namespace mod::groupfootpaths {
std::string checkCode(mod::ImageBase base,const Read& read){
    for(auto& c:Checked){
        std::array<uint8_t,12> got{};
        if(!read(base+c.rva,got.data(),c.size))return std::string("unreadable: ")+c.what;
#ifndef MUTANT_GROUPFOOTPATHS_CODE
        for(size_t i=0;i<c.size;++i){
            // The mapped (Xbox) build has its own bytes for the place: base+rva is the map's place of it.
            const int16_t want=base.map()?c.xbox[i]:int16_t(c.bytes[i]);
            if(want>=0&&got[i]!=uint8_t(want))return std::string("not this build's code: ")+c.what;}
#endif
    }
    return "";
}
std::optional<Manager> readManager(mod::ImageBase base,const Read& read,std::string& why){
    auto qword=[&](uint64_t at,uint64_t& out){uint8_t b[8];if(!read(at,b,8))return false;out=0;for(int i=7;i>=0;--i)out=out<<8|b[i];return true;};
    uint64_t system=0,manager=0;
    if(!qword(base+RoadSystemSlot,system)||!system){why="no road system";return std::nullopt;}
    if(!qword(system+ManagerAt,manager)||!manager){why="no road manager";return std::nullopt;}
    uint8_t s[4],flag=0;
    if(!read(manager+StateAt,s,4)||!read(manager+AskAgainAt,&flag,1)){why="road manager unreadable";return std::nullopt;}
    Manager m;m.address=manager;m.state=uint32_t(s[0])|uint32_t(s[1])<<8|uint32_t(s[2])<<16|uint32_t(s[3])<<24;m.askAgain=flag;
#ifndef MUTANT_GROUPFOOTPATHS_STATE
    if(m.state>=States||flag>1){why="road manager not as expected";return std::nullopt;}
#endif
    return m;
}
std::string askAgain(mod::ImageBase base,const Read& read,const Write& write){
    std::string why;auto m=readManager(base,read,why);
    if(!m)return why;
#ifndef MUTANT_GROUPFOOTPATHS_BUSY
    if(m->state!=0)return "road manager busy (state "+std::to_string(m->state)+")";
#endif
    if(m->askAgain)return "the game asks already";
    if(!write(m->address+AskAgainAt,1))return "write refused";
    return "";
}
Answer parse(const std::string& text){
    Answer a;
    try{
        auto d=json::parse(text);
        if(d.get("format").integer()!=1||!d.get("version").isString()||!d.get("count").isInt())return a;
        a.version=d.get("version").string();a.on=d.get("on").boolean(true);a.full=d.get("full").boolean();
        const auto& t=mod::activeTimers();
        a.waitMs=uint64_t(std::clamp<int64_t>(d.get("wait_ms").integer(),int64_t(t.groupFootpathsWaitMinMs),int64_t(t.groupFootpathsWaitMaxMs)));
        a.count=std::max<int64_t>(0,d.get("count").integer());
        for(auto& q:d.get("areas").items())if(q.isInt()&&a.areas.size()<64)a.areas.push_back(q.integer());
        a.read=true;
    }catch(const std::exception&){a=Answer{};}
    return a;
}
uint64_t delayAfter(const Answer& a,unsigned& failures){
    if(a.read){failures=0;return a.waitMs;}
    const auto& t=mod::activeTimers();
    failures=std::min(failures+1,6u);return std::min<uint64_t>(t.groupFootpathsFailWaitMs<<(failures-1),t.groupFootpathsWaitMaxMs);
}
void Refresh::heard(const Answer& a){
    if(!a.read||!a.on)return;
#ifndef MUTANT_GROUPFOOTPATHS_FULL
    if(a.full)return;   // a first read: the game asks by itself once it signed in
#endif
    if(a.count>0){pending_=true;walks_+=a.count;}
}
bool Refresh::due(uint64_t nowMs,bool idle) const {
    if(!pending_||!idle)return false;
#ifndef MUTANT_GROUPFOOTPATHS_COOLDOWN
    if(asked_&&nowMs<last_+mod::activeTimers().groupFootpathsCooldownMs)return false;
#else
    (void)nowMs;
#endif
    return true;
}
Poller::Poller(Get get,std::function<void(const std::string&)> log):get_(std::move(get)),log_(std::move(log)){thread_=std::thread([this]{run();});}
Poller::~Poller(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
std::vector<Answer> Poller::reads(){std::lock_guard<std::mutex> g(lock_);std::vector<Answer> out;out.swap(reads_);return out;}
void Poller::run(){
    unsigned failures=0;std::string since;bool told=false;
    std::unique_lock<std::mutex> g(lock_);
    while(!stop_){
        g.unlock();
        Result r;try{r=get_(since);}catch(const std::exception&){r=Result{};}
        Answer a;if(r.status==200)a=parse(r.body);
        if(a.read&&!told){told=true;log_("FOOTPATH the server lists "+std::to_string(a.count)+" walks of other players"+(a.on?"":" (walks are each player's own there)")+"\n");}
        if(!a.read&&r.status!=200&&failures==0)log_("FOOTPATH the server's read failed: status "+std::to_string(r.status)+"\n");
        const uint64_t wait=delayAfter(a,failures);
        g.lock();
        if(a.read){since=a.version;if(reads_.size()<16)reads_.push_back(std::move(a));else if(!a.full)reads_.back().count+=a.count;}   // a consumer that cannot take them yet loses no walk
        wake_.wait_for(g,std::chrono::milliseconds(wait),[&]{return stop_;});
    }
}
}
