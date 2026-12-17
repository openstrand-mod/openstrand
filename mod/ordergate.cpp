#include "ordergate.h"
#include "image.h"
#include "codepatch.h"
#include "../world/orderflags.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#include "providers.h"
#endif
namespace mod::ordergate {
const char* whyText(Why w){
    switch(w){
    case Why::Own:return "the mod's own call for the group";
    case Why::Off:return "shared story is off here";
    case Why::NotStory:return "not a main or sub order";
    case Why::Free:return "nobody holds the order";
    case Why::Mine:return "this game holds the order";
    case Why::Held:return "another player holds the order";
    case Why::Wide:return "the wide lock after a followed cutscene";
    }
    return "";
}
Verdict decide(const Input& in){
#ifndef MUTANT_ORDERGATE_OWN
    if(in.own)return {true,Why::Own};
#endif
#ifndef MUTANT_ORDERGATE_OFF
    if(!in.sharing)return {true,Why::Off};
#endif
#ifndef MUTANT_ORDERGATE_STANDARD
    if(in.kind==Kind::None)return {true,Why::NotStory};
#endif
#ifndef MUTANT_ORDERGATE_WIDE
    if(in.wide)return {false,Why::Wide};
#endif
#ifndef MUTANT_ORDERGATE_HELD
    if(in.holder!=0&&in.holder!=in.me)return {false,Why::Held};
#endif
#ifndef MUTANT_ORDERGATE_MINE
    if(in.holder!=0&&in.holder==in.me)return {true,Why::Mine};
#else
    if(in.holder!=0&&in.holder==in.me)return {false,Why::Held};
#endif
    return {true,Why::Free};
}

// ---- The claims ---------------------------------------------------------------------------------------------------------------
void Claims::hear(const groupevents::Event& e,double nowMs){
    if(e.kind!="orderclaim"||e.key<1||e.party<=0||e.since<1)return;
    auto& x=m_[uint64_t(e.key)][e.party];
#ifndef MUTANT_ORDERGATE_AGE
    x.heardAt=nowMs-double(std::max<int64_t>(0,e.age))*1000.0;
#else
    x.heardAt=nowMs;
#endif
    x.since=e.since;x.hold=e.value==1;x.name=e.name;
}
int64_t Claims::holder(uint64_t mission,double nowMs) const{
    auto it=m_.find(mission);if(it==m_.end())return 0;
    std::vector<world::orderflags::Claim> claims;std::vector<int64_t> parties;
    for(auto& p:it->second){claims.push_back({p.first,uint64_t(p.second.since),int64_t(std::floor(p.second.heardAt/1000.0)),p.second.hold});parties.push_back(p.first);}
    const int h=world::orderflags::holder(claims,int64_t(std::floor(nowMs/1000.0)));
    return h<0?0:parties[size_t(h)];
}
std::string Claims::holderName(uint64_t mission,double nowMs) const{
    const int64_t p=holder(mission,nowMs);if(!p)return {};
    auto it=m_.find(mission);if(it==m_.end())return {};
    auto q=it->second.find(p);return q==it->second.end()?std::string():q->second.name;
}
std::map<uint64_t,int64_t> Claims::holders(double nowMs) const{
    std::map<uint64_t,int64_t> out;
    for(auto& m:m_)if(int64_t h=holder(m.first,nowMs))out[m.first]=h;
    return out;
}
size_t Claims::size() const{size_t n=0;for(auto& m:m_)n+=m.second.size();return n;}
groupevents::Event claimEvent(uint64_t mission,bool hold){groupevents::Event e;e.kind="orderclaim";e.key=int64_t(mission);e.value=hold?1:0;return e;}
Holder::Step Holder::step(const std::set<uint64_t>& inProgress,const Claims& claims,int64_t me,double now){
    Step out;
    // An order that left the progress list: let it go once.
    for(auto it=mine_.begin();it!=mine_.end();){
#ifndef MUTANT_ORDERGATE_RELEASE
        if(!inProgress.count(it->first)){out.say.push_back(claimEvent(it->first,false));out.log.push_back("let go of order "+std::to_string(it->first)+": it is no longer in progress here");it=mine_.erase(it);}
        else ++it;
#else
        ++it;
#endif
    }
    for(auto it=left_.begin();it!=left_.end();)if(!inProgress.count(*it))it=left_.erase(it);else ++it;
    for(uint64_t id:inProgress){
        const int64_t h=claims.holder(id,now);
        if(h!=0&&h!=me){
#ifndef MUTANT_ORDERGATE_LOSER
            mine_.erase(id);   // another player was first: this game follows him
            if(left_.insert(id).second){const std::string who=claims.holderName(id,now);out.log.push_back("order "+std::to_string(id)+" is held by "+(who.empty()?std::string("another player"):who)+": this game follows");}
            continue;
#endif
        }
        left_.erase(id);
        auto m=mine_.find(id);
        if(m==mine_.end()){mine_[id]=now;out.say.push_back(claimEvent(id,true));out.log.push_back("claimed order "+std::to_string(id));}
#ifndef MUTANT_ORDERGATE_RENEW
        else if(now-m->second>=RenewMs){m->second=now;out.say.push_back(claimEvent(id,true));}
#endif
    }
    return out;
}

// ---- The wide lock ------------------------------------------------------------------------------------------------------------
void Wide::configure(int seconds){seconds_=std::clamp(seconds,0,WideSecondsMax);if(!seconds_)active_=false;}
void Wide::reset(){
#ifndef MUTANT_ORDERGATE_CLEAR
    active_=false;until_=0;openedAt_=0;opened_=extended_=suspended_=0;
#endif
}
void Wide::followedEnded(double now){
#ifndef MUTANT_ORDERGATE_WIDE_ZERO
    if(seconds_<=0)return;
#endif
    active_=true;openedAt_=now;until_=now+1000.0*seconds_;++opened_;
}
void Wide::step(double now,bool cutPlaying,bool pending){
    if(!active_)return;
#ifndef MUTANT_ORDERGATE_WIDE_SUSPEND
    if(cutPlaying){active_=false;++suspended_;return;}   // the next followed cutscene's end opens it again
#else
    (void)cutPlaying;
#endif
    if(now>=until_){active_=false;return;}
#ifndef MUTANT_ORDERGATE_WIDE_EXTEND
    if(pending){
        double to=now+WideSettleMs;
#ifndef MUTANT_ORDERGATE_WIDE_CAP
        to=std::min(to,openedAt_+1000.0*WideSecondsMax);
#endif
        if(to>until_){until_=to;++extended_;}
    }
#endif
}

// ---- Repeating a refused call --------------------------------------------------------------------------------------------------
void Retry::refused(const Refusal& r,double now){
    if(r.why!=Why::Held&&r.why!=Why::Wide)return;
    const auto key=std::make_pair(r.mission,int(r.call));
    auto it=m_.find(key);
    if(it==m_.end()){
        if(m_.size()>=RetryMost)return;
        P p;
#ifndef MUTANT_ORDERGATE_REPEAT_ARGS
        p.what={r.call,r.mission,r.a,r.b,0};
#else
        p.what={r.call,r.mission,0,0,0};
#endif
        p.at=now;m_[key]=p;return;}
#ifndef MUTANT_ORDERGATE_REPEAT_ARGS
    it->second.what.a=r.a;it->second.what.b=r.b;   // asked again: the latest flags
#endif
}
Retry::Step Retry::step(double now,const std::map<uint64_t,int64_t>& holders,int64_t me,bool wide,bool settled,const std::map<uint64_t,Local>& local){
    Step out;
    for(auto it=m_.begin();it!=m_.end();){
        P& p=it->second;const std::string name=std::string(p.what.call==Call::Start?"start":"success")+" of order "+std::to_string(p.what.mission);
        if(now-p.at>=RetryForgetMs){out.log.push_back("forgot the refused "+name+": nothing changed for "+std::to_string(int(RetryForgetMs/1000))+" s");++dropped_;it=m_.erase(it);continue;}
        auto l=local.find(p.what.mission);const Local here=l==local.end()?Local::Unknown:l->second;
#ifndef MUTANT_ORDERGATE_REPEAT_MOVED
        const bool moved=p.what.call==Call::Success?(here==Local::Available||here==Local::Other):(here==Local::Progress||here==Local::Other);
        if(moved){out.log.push_back("dropped the refused "+name+": the order moved on here without it");++dropped_;it=m_.erase(it);continue;}
#endif
        auto h=holders.find(p.what.mission);const int64_t holder=h==holders.end()?0:h->second;
#ifndef MUTANT_ORDERGATE_REPEAT_HELD
        if((holder!=0&&holder!=me)||wide){p.freeSince=-1;++it;continue;}   // still not this game's to run
#endif
        if(!settled){p.freeSince=now;++it;continue;}   // the group's own changes are still arriving: they may finish it
        if(p.freeSince<0)p.freeSince=now;
#ifndef MUTANT_ORDERGATE_REPEAT_SETTLE
        if(now-p.freeSince<RetryFreeMs){++it;continue;}
#endif
        if(here==Local::Unknown){++it;continue;}
        if(now-p.last<RetryEveryMs){++it;continue;}
        if(p.tries>=RetryTries){out.log.push_back("gave up repeating the refused "+name+" after "+std::to_string(p.tries)+" tries: the order is still where it was");++gaveUp_;it=m_.erase(it);continue;}
        ++p.tries;p.last=now;p.what.attempt=p.tries;out.repeat.push_back(p.what);++repeated_;
        out.log.push_back(std::string("repeating the refused ")+name+" (try "+std::to_string(p.tries)+" of "+std::to_string(RetryTries)+"): the order is free");
        ++it;
    }
    return out;
}

// ---- What the hooks look at ----------------------------------------------------------------------------------------------------
namespace {
std::mutex viewLock;std::shared_ptr<const View> view;
std::atomic<double> wideUntil{0};
std::mutex ringLock;std::vector<Refusal> ring;
std::atomic<uint64_t> nChecked{0},nRefused{0},nWide{0},nHeld{0},nAllowedStory{0},nOwn{0},nNotStory{0};
constexpr size_t RingMax=64;
}
void publish(std::shared_ptr<const View> v){std::lock_guard<std::mutex> g(viewLock);view=std::move(v);}
void clearView(){
#ifndef MUTANT_ORDERGATE_CLEAR
    publish({});
#endif
}
void setWide(double untilMs){wideUntil.store(untilMs);}
Verdict check(Call call,uint64_t mission,double nowMs,uint8_t a,uint8_t b){
    nChecked.fetch_add(1);
    std::shared_ptr<const View> v;{std::lock_guard<std::mutex> g(viewLock);v=view;}
    Input in;in.call=call;
    in.own=bypassHere()>0;
    if(v){
        in.sharing=v->sharing;in.me=v->me;
        auto k=v->kinds.find(mission);in.kind=k==v->kinds.end()?Kind::None:k->second;
        auto h=v->holders.find(mission);in.holder=h==v->holders.end()?0:h->second;
        const double until=wideUntil.load();
        in.wide=until>0&&nowMs<until;
    }
    const Verdict r=decide(in);
    if(!r.allow){
        nRefused.fetch_add(1);if(r.why==Why::Wide)nWide.fetch_add(1);if(r.why==Why::Held)nHeld.fetch_add(1);
        std::lock_guard<std::mutex> g(ringLock);
        if(ring.size()<RingMax)ring.push_back({mission,call,r.why,in.holder,in.kind,nowMs,a,b});
    }else{
        if(r.why==Why::Own)nOwn.fetch_add(1);
        else if(r.why==Why::NotStory)nNotStory.fetch_add(1);
        else if(in.kind!=Kind::None){
#ifndef MUTANT_ORDERGATE_COUNT_STORY
            nAllowedStory.fetch_add(1);
#endif
        }
    }
    return r;
}
std::vector<Refusal> takeRefusals(){std::lock_guard<std::mutex> g(ringLock);return std::exchange(ring,{});}
Counts counts(){return {nChecked.load(),nRefused.load(),nWide.load(),nHeld.load(),nAllowedStory.load(),nOwn.load(),nNotStory.load()};}
void resetCounts(){nChecked=0;nRefused=0;nWide=0;nHeld=0;nAllowedStory=0;nOwn=0;nNotStory=0;}
std::string statusLine(const Status& s){
    const long long left=s.wideOn&&s.wideLeftMs>0?static_cast<long long>(std::llround(s.wideLeftMs)):0ll;
    std::ostringstream o;
    o<<"on="<<(s.on?1:0)<<" apply="<<(s.apply?1:0)<<" installed="<<(s.installed?1:0)<<" sharing="<<(s.sharing?1:0)
     <<" wide_s="<<s.wideSeconds<<" wide_on="<<(s.wideOn?1:0)<<" wide_left_ms="<<left
     <<" opened="<<s.opened<<" extended="<<s.extended<<" suspended="<<s.suspended
     <<" checked="<<s.counts.checked<<" story_allowed="<<s.counts.allowedStory
     <<" own="<<s.counts.own<<" not_story="<<s.counts.notStory
     <<" refused="<<s.counts.refused<<" wide_refused="<<s.counts.wide<<" held_refused="<<s.counts.held
     <<" holding="<<s.holding
     <<" lead="<<(s.lead?"one":"each")<<" waiting="<<s.waiting<<" repeated="<<s.repeated<<" dropped="<<s.dropped<<" gave_up="<<s.gaveUp;
    return o.str();
}
std::string wideOpenedLine(int seconds,const char* cutscene,bool detoursInstalled,bool sharing,bool lead){
    const std::string name=(cutscene&&*cutscene)?cutscene:"unknown";
    if(!sharing)return "wide lock not opened after followed cutscene "+name+" (shared story is off)";
    if(!lead)return "wide lock not opened after followed cutscene "+name+" (story_lead is each: nobody is refused)";
    if(seconds<=0)return "wide lock not opened after followed cutscene "+name+" (order_gate_wide_s=0)";
    return "wide lock opened for "+std::to_string(seconds)+" s after followed cutscene "+name+(detoursInstalled?"":" (detours off: order_gate_apply)");
}
std::string wideClosedLine(const Wide& w,const Counts& c){
    std::ostringstream o;
    o<<"wide lock closed (checked="<<c.checked<<" story_allowed="<<c.allowedStory
     <<" own="<<c.own<<" not_story="<<c.notStory
     <<" refused="<<c.refused<<" wide="<<c.wide<<" held="<<c.held
     <<" extended="<<w.extended()<<" suspended="<<w.suspended()<<")";
    return o.str();
}

// ---- The game ------------------------------------------------------------------------------------------------------------------
const codepins::Table& pins(){
    static const codepins::Table t={
        // The Xbox app's build: the same functions (0x143953E10, 0x143954540; rcx the mission system, rdx the order id, r9b the
        // second flag; the start no longer reads its third argument r8b, every caller of both builds passes 0 there).
        {"order start",StartRva,{0x40,0x53,0x56,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x48,0x45,0x0f,0xb6,0xf8,0x45,0x0f,0xb6,0xf1,0x45,0x33,0xc0,0x48,0x8b,0xda,0x48,0x8b,0xf1,0xe8},
            {{"xbox",{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x30,0x45,0x33,0xc0,0x45,0x0f,0xb6,0xf1,0x48,0x8b,0xda,0x48,0x8b,0xe9,0xe8,-1,-1,-1,-1}}}},
        {"order success",SuccessRva,{0x40,0x53,0x55,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x45,0x0f,0xb6,0xf8,0x48,0x8b,0xe9,0x48,0x81,0xc1,0xa8,0x00,0x00,0x00,0x41,0xb0,0xff,0x45,0x0f,0xb6,0xe1,0x48,0x8b,0xda,0xe8},
            {{"xbox",{0x40,0x53,0x55,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x45,0x0f,0xb6,0xf0,0x45,0x0f,0xb6,0xe1,0x41,0xb0,0xff,0x48,0x8b,0xda,0x48,0x8b,0xe9,0xe8,-1,-1,-1,-1}}}},
    };
    return t;
}
std::string verify(const discovery::Sampler& s){static codepins::Once once;return once.verify(s,pins());}
#ifdef _WIN32
namespace {
bool hooked_=false;
mod::ImageBase image={};uint8_t *startBack=nullptr,*successBack=nullptr,*startStub=nullptr,*successStub=nullptr;
codepatch::Group entries("ordergate");
using Fn=uint8_t(*)(uint64_t,uint64_t,uint8_t,uint8_t);
uint8_t runStart(uint64_t ms,uint64_t id,uint8_t a,uint8_t b){
    if(!check(Call::Start,id,double(mod::nowMs()),a,b).allow)return 0;   // the game's own answer for "not queued"
    return reinterpret_cast<Fn>(startBack)(ms,id,a,b);}
uint8_t runSuccess(uint64_t ms,uint64_t id,uint8_t a,uint8_t b){
    if(!check(Call::Success,id,double(mod::nowMs()),a,b).allow)return 0;   // every caller of the success ignores its result
    return reinterpret_cast<Fn>(successBack)(ms,id,a,b);}
// The first five bytes of both functions are pushes (whole instructions, nothing relative): copied to a piece that jumps back.
bool detour(uint64_t rva,uint8_t*& back,uint8_t*& stub,void* run,std::vector<codepatch::Item>& items,const uint8_t (&first)[5]){
    const uint64_t at=image+rva;
    if(!back)back=codepatch::arena().take(32);
    if(!stub)stub=codepatch::arena().take(32);
    if(!back||!stub)return false;
    std::memcpy(back,first,5);
    const auto jb=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(back)+5,at+5);
    std::memcpy(back+5,jb.data(),jb.size());codepatch::process().flush(back,5+jb.size());
    const auto js=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(stub),reinterpret_cast<uint64_t>(run));
    std::memcpy(stub,js.data(),js.size());codepatch::process().flush(stub,js.size());
    items.push_back(codepatch::code("order detour",at,codepatch::jump(codepatch::Jump::Rel5,at,reinterpret_cast<uint64_t>(stub),5),std::vector<uint8_t>(first,first+5)));
    return true;
}
}
void install(discovery::Sampler& s){
    if(hooked_)return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    image=s.base;
    // push rbx; push rsi|rbp; push r14 and push rbx; push rbp; push r12: whole instructions, nothing relative, in both builds.
    const bool xbox=s.base.map()&&s.base.map()->name&&std::strcmp(s.base.map()->name,"xbox")==0;
    static const uint8_t startFirst[5]={0x40,0x53,0x56,0x41,0x56},startFirstXbox[5]={0x40,0x53,0x55,0x41,0x56},successFirst[5]={0x40,0x53,0x55,0x41,0x54};
    std::vector<codepatch::Item> items;
    if(!detour(StartRva,startBack,startStub,reinterpret_cast<void*>(&runStart),items,xbox?startFirstXbox:startFirst)||
       !detour(SuccessRva,successBack,successStub,reinterpret_cast<void*>(&runSuccess),items,successFirst))
        throw std::runtime_error("order gate allocation failed");
    std::string why;
    if(!entries.apply(items,why))throw std::runtime_error(why);
    hooked_=true;
}
bool repeat(discovery::Sampler& s,Call call,uint64_t mission,uint8_t a,uint8_t b){
    uint64_t system=0;
    if(!hooked_||!s.read(s.base+game::DSMissionSystem::Slot,&system,8)||!system||!mission)return false;
    Bypass own;   // through the detour as the mod's own call: the gate lets it pass
    if(call==Call::Start)reinterpret_cast<uint8_t(*)(uint64_t,uint64_t,uint8_t,uint8_t)>(s.base+StartRva)(system,mission,a,b);
    else reinterpret_cast<uint8_t(*)(uint64_t,uint64_t,uint8_t,uint8_t)>(s.base+SuccessRva)(system,mission,a,b);
    return true;
}
void uninstall(){if(!hooked_)return;hooked_=false;entries.restore();}
bool installed(){return hooked_;}
#else
void install(discovery::Sampler&){throw std::runtime_error("the order gate requires the game");}
bool repeat(discovery::Sampler&,Call,uint64_t,uint8_t,uint8_t){return false;}
void uninstall(){}
bool installed(){return false;}
#endif
}
