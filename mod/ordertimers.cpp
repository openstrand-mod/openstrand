#include "ordertimers.h"
#include "image.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>
namespace mod::ordertimers {
namespace {
template<class T> bool rd(const discovery::Sampler& s,uint64_t at,T& out){return at&&s.read(at,&out,sizeof out);}
bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ull;}
constexpr double Most=10000000;
}
// The pinned functions of the timers (bytes proven against the build, -1 a displacement): the per-timer update and its end test, the scripts'
// lookup (which reads the mission system's slot, then +0x50) and the find, Start, and the two SetCurTime.
// The Xbox app's build (docs/design/xbox.md) has its own bytes for four of them: the update's prologue saves other registers,
// its end test posts the end through a helper of its own (0x1439193B0, timer +0x28 and +0x1c read there), and the lookup and the
// find are inlined into every script method; their places there are the scripts' StartMissionEventTimer (0x14399E640, the pair of
// 0x1433C9780 by its script-method name): the lookup's head at its start, the mission system's load at +0xb (the same 7-byte
// mov rax,[rip+d] the rip check below reads), the find's loop at +0x1b, ending in Start's own `jmp [rax+8]`. Start and the two
// SetCurTime have the same bytes there (0x143919600, 0x143918D90, 0x143919820).
const codepins::Table& pins(){
    static const codepins::Table t={
        {"timer update",0x3356720,{0x40,0x53,0x56,0x48,0x81,0xec,0xa8,0x00,0x00,0x00,0xc5,0xf8,0x29,0xb4,0x24,0x90,0x00,0x00,0x00,0xc5,0x78,0x29,0x4c,0x24,0x60,0x48,0x8b,0x05,-1,-1,-1,-1},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x70,0xc5,0xf8,0x29,0x74,0x24,0x60,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x50,0x8b,0x79,0x20,0x48,0x8b,0xd9,0x4c,0x8b,0x49,0x58}}}},
        {"timer end test",0x33568fe,{0xc5,0xfb,0x10,0x76,0x38,0xc5,0xcb,0x5a,0xc6,0xc5,0xf8,0x2f,0x46,0x30,0x72,-1,0x8b,0x7e,0x1c,0x48,0x8d,0x4c,0x24,0x20,0x48,0x8b,0x5e,0x28},
            {{"xbox",{0xc5,0xfb,0x10,0x43,0x38,0xc5,0xf9,0x5a,0xc0,0xc5,0xf8,0x2f,0x43,0x30,0x72,-1,0x48,0x8b,0xcb,0xe8,-1,-1,-1,-1}}}},
        {"timer lookup by script",0x33ccdb0,{0x48,0x83,0xec,0x38,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0x74,-1,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x8b,0x48,0x50,0x48,0x85,0xc9,0x74,-1},
            {{"xbox",{0x44,0x8b,0xd2,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0x74,0x4d,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x8b,0x50,0x50,0x48,0x85,0xd2,0x74,0x3d}}}},
        {"timer find",0x333b830,{0x48,0x63,0x01,0x85,0xc0,0x7e,-1,0x48,0x8b,0x49,0x08,0x4c,0x8b,0xd8,0x45,0x33,0xd2,0x48,0x8b,0x01,0x4c,0x39,0x40,0x28,0x75,-1,0x44,0x39,0x48,0x1c,0x74,-1},
            {{"xbox",{0x48,0x63,0x02,0x85,0xc0,0x7e,0x36,0x48,0x8b,0x52,0x08,0x4c,0x8b,0xc8,0x33,0xc0,0x0f,0x1f,0x44,0x00,0x00,0x48,0x8b,0x0a,0x4c,0x39,0x41,0x28,0x75,0x06,0x44,0x39,0x51,0x1c,0x74,0x0d,
                      0x48,0xff,0xc0,0x48,0x83,0xc2,0x08,0x49,0x3b,0xc1,0x7c,0xe5,0xc3,0x48,0x85,0xc9,0x74,0x07,0x48,0x8b,0x01,0x48,0xff,0x60,0x08}}}},
        {"timer start",0x3350e80,{0x83,0x79,0x20,0x00,0x74,-1,0x48,0x8b,0x41,0x58,0x80,0x08,0x40}},
        {"timer SetCurTime",0x33527d0,{0x4c,0x8b,0x49,0x68,0x4c,0x8b,0xc1,0xc5,0xfb,0x11,0x49,0x38}},
        {"timer SetCurTime control mode 1",0x3352830,{0xc5,0xfb,0x11,0x49,0x38,0xc3}},
    };
    return t;
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once once;
    if(auto why=once.verify(s,pins());!why.empty())return why;
    // The lookup reads the slot of the mission system this build's layout names, and then its +0x50 (the pin holds the bytes of that load).
    int32_t disp=0;const uint64_t at=s.base+LookupMissionMov;
    if(!rd(s,at+3,disp)||at+7+int64_t(disp)!=s.base+mod::game::DSMissionSystem::Slot)return "the timer lookup does not read the mission system";
    // The two vtables' SetCurTime slots are the pinned functions.
    uint64_t fn=0;
    if(!rd(s,s.base+Vtable+SetCurSlot,fn)||fn!=s.base+SetCur)return "the timer vtable's SetCurTime is not the pinned one";
    if(!rd(s,s.base+VtableMode1+SetCurSlot,fn)||fn!=s.base+SetCurMode1)return "the control-mode timer vtable's SetCurTime is not the pinned one";
    return {};
}
Read read(const discovery::Sampler& s){
    Read r;uint64_t sys=0,mgr=0,list=0;int32_t n=0;
    if(!rd(s,s.base+mod::game::DSMissionSystem::Slot,sys)||!pointerLike(sys)){r.why="no mission system";return r;}
    if(!rd(s,sys+Timers,mgr)||!pointerLike(mgr)){r.why="no timer manager";return r;}
    if(!rd(s,mgr+TimersCount,n)||!rd(s,mgr+TimersList,list)||n<0||n>512||(n&&!pointerLike(list))){r.why="timer list unreadable";return r;}
    r.ok=true;r.count=n;
    for(int32_t i=0;i<n&&int(r.timers.size())<MaxTimers;++i){
        uint64_t p=0,vt=0;if(!rd(s,list+8ull*uint32_t(i),p)||!pointerLike(p)||!rd(s,p,vt))continue;
#ifndef MUTANT_ORDERTIMERS_VTABLE
        if(vt!=s.base+Vtable&&vt!=s.base+VtableMode1){++r.unsupported;continue;}
#endif
        Timer t;t.address=p;int32_t state=0;uint64_t mission=0,ask=0,res=0;float limit=0;double elapsed=0;
        if(!rd(s,p+TId,t.id)||!rd(s,p+TState,state)||!rd(s,p+TMission,mission)||!rd(s,p+TLimit,limit)||!rd(s,p+TElapsed,elapsed))continue;
        if(state<Idle||state>Ended||mission>0xffffffffull||!std::isfinite(limit)||!std::isfinite(elapsed)||elapsed<0)continue;
        t.state=state;t.mission=uint32_t(mission);t.limit=limit;t.elapsed=elapsed;
        if(rd(s,p+TAsk,ask)&&pointerLike(ask)){uint8_t b=0;if(rd(s,ask,b))t.ask=b;}
        if(rd(s,p+TRes,res)&&pointerLike(res)){uint8_t d=0;if(rd(s,res+ResDisplay,d))t.display=d>2?0:d;}
#ifndef MUTANT_ORDERTIMERS_IDLE
        if(state==Idle)continue;
#endif
        r.timers.push_back(t);
    }
    return r;
}
Found find(const discovery::Sampler& s,uint32_t mission,int32_t id){
    Found f;uint64_t sys=0,mgr=0,list=0;int32_t n=0;
    if(!rd(s,s.base+mod::game::DSMissionSystem::Slot,sys)||!pointerLike(sys)){f.why="no mission system";return f;}
    if(!rd(s,sys+Timers,mgr)||!pointerLike(mgr)){f.why="no timer manager";return f;}
    if(!rd(s,mgr+TimersCount,n)||!rd(s,mgr+TimersList,list)||n<0||n>512||(n&&!pointerLike(list))){f.why="timer list unreadable";return f;}
    for(int32_t i=0;i<n;++i){
        uint64_t p=0;if(!rd(s,list+8ull*uint32_t(i),p)||!pointerLike(p))continue;
        int32_t tid=0;uint64_t tm=0;
        if(!rd(s,p+TId,tid)||!rd(s,p+TMission,tm)||tid!=id||tm!=uint64_t(mission))continue;
        uint64_t vt=0;if(!rd(s,p,vt)||!pointerLike(vt))continue;
        if(vt!=s.base+Vtable&&vt!=s.base+VtableMode1){f.unsupported=true;continue;}
        int32_t state=0;uint64_t ask=0,res=0;float limit=0;double elapsed=0;
        if(!rd(s,p+TState,state)||!rd(s,p+TLimit,limit)||!rd(s,p+TElapsed,elapsed))continue;
        if(state<Idle||state>Ended||!std::isfinite(limit)||!std::isfinite(elapsed)||elapsed<0)continue;
        // Start writes the request byte behind +0x58; a null or unreadable pointer would fault, so it is required here.
        if(!rd(s,p+TAsk,ask)||!pointerLike(ask))continue;
        Timer t;t.address=p;t.id=tid;t.mission=mission;t.state=state;t.limit=limit;t.elapsed=elapsed;
        uint8_t b=0;if(!rd(s,ask,b))continue;t.ask=b;
        if(rd(s,p+TRes,res)&&pointerLike(res)){uint8_t d=0;if(rd(s,res+ResDisplay,d))t.display=d>2?0:d;}
        f.ok=true;f.timer=t;return f;
    }
    f.why=f.unsupported?"the timer with that mission and id is not a supported timer object"
                        :"no timer with that mission and id";
    return f;
}
double elapsedNow(const Timer& t,double ageS){
#ifndef MUTANT_ORDERTIMERS_NOCOUNT
    return t.elapsed+(t.state==Running&&ageS>0?ageS:0);
#else
    (void)ageS;return t.elapsed;
#endif
}
double leftNow(const Timer& t,double ageS){return t.limit>0?std::max(0.0,double(t.limit)-elapsedNow(t,ageS)):-1;}
int64_t keyOf(uint32_t mission,int32_t id){
    if(id<0||id>0xfffff)return 0;
    return int64_t((uint64_t(mission)<<20)|uint64_t(id));
}
groupevents::Event toEvent(const Timer& t){
    groupevents::Event e;e.kind="timer";e.key=keyOf(t.mission,t.id);e.value=int64_t(t.state)+1;
    auto clamp=[](double x){return std::isfinite(x)?std::clamp(x,0.0,Most):0.0;};
    e.data={double(t.id),clamp(t.limit),clamp(t.elapsed),double(t.display)};
    return e;
}
Heard fromEvent(const groupevents::Event& e){
    Heard h;
    if(e.kind!="timer"||e.party<=0||e.key<1||e.value<0||e.value>4||e.data.size()!=4)return h;
    for(double x:e.data)if(!std::isfinite(x)||x<0||x>Most)return h;
    const int64_t id=int64_t(e.data[0]);
    if(double(id)!=e.data[0]||id!=(e.key&0xfffff))return h;
    h.party=e.party;h.timer.mission=uint32_t(uint64_t(e.key)>>20);h.timer.id=int32_t(id);h.timer.state=int(e.value)-1;
    h.timer.limit=float(e.data[1]);h.timer.elapsed=e.data[2];h.timer.display=uint8_t(std::min(2.0,e.data[3]));
    h.ageS=double(std::max<int64_t>(0,e.age));h.ok=true;
    return h;
}
int64_t authority(bool followsGroupOrder,int64_t me,std::vector<Candidate> all){
#ifndef MUTANT_ORDERTIMERS_AUTHORITY
    // A follower is not the authority of the order it follows, whatever its own elapsed says: the leader is. Keeping this
    // game's own (possibly ahead) timer out makes decide() able to bring it back instead of electing it in step with itself.
    if(followsGroupOrder)all.erase(std::remove_if(all.begin(),all.end(),[&](const Candidate& c){return c.party==me;}),all.end());
#else
    (void)followsGroupOrder;(void)me;
#endif
    return elect(all);
}
int64_t elect(const std::vector<Candidate>& all){
    int64_t best=0;const Candidate* pick=nullptr;
    for(auto& c:all){
        if(c.party<=0)continue;
        auto rank=[](const Candidate& x){return x.leads?2:x.state==Running?1:0;};
        bool better=!pick;
        if(pick){
#ifndef MUTANT_ORDERTIMERS_LEADER
            const int a=rank(c),b=rank(*pick);
#else
            const int a=c.state==Running?1:0,b=pick->state==Running?1:0;
#endif
            if(a!=b)better=a>b;
            else if(c.elapsed!=pick->elapsed&&!(a==2))better=c.elapsed>pick->elapsed;
            else better=c.party<pick->party;
        }
        if(better){pick=&c;best=c.party;}
    }
    return best;
}
Decision decide(const Timer& own,const Timer& auth,double ageS,bool led){
    Decision d;
    if(led){d.why="this game leads the order";return d;}
    if(own.state!=Running||auth.state!=Running){d.why="not both running";return d;}
    if(own.ask&AskOther){d.why="the game is changing this timer";return d;}
    if(own.limit<=0||auth.limit<=0||std::fabs(double(own.limit)-double(auth.limit))>OffS){d.why="different limits";return d;}
    const double target=elapsedNow(auth,ageS),diff=own.elapsed-target,left=leftNow(auth,ageS);
    if(left<=NearEndS){
        // The authority's end is near: his end counts. A follower ahead of him is brought back (it must not end first); a follower behind is left to arrive.
#ifndef MUTANT_ORDERTIMERS_HOLD
        if(diff>OffS&&left>HoldMarginS/5){d.act=Decision::Hold;d.to=target;return d;}
#endif
        d.why="the authority's end is near";return d;
    }
    if(std::fabs(diff)<=OffS){d.why="in step";return d;}
    d.act=Decision::Set;d.to=target;return d;
}
bool Limiter::allow(int64_t key,double nowMs){
    auto f=last_.find(key);
#ifndef MUTANT_ORDERTIMERS_LIMIT
    if(f!=last_.end()&&nowMs-f->second<MinGapMs)return false;
#endif
    last_[key]=nowMs;return true;
}
bool setElapsed(const discovery::Sampler& s,uint64_t timer,double elapsed){
#ifndef _WIN32
    (void)s;(void)timer;(void)elapsed;return false;
#else
    uint64_t vt=0,fn=0;
    if(!pointerLike(timer)||!rd(s,timer,vt))return false;
    if(vt!=s.base+Vtable&&vt!=s.base+VtableMode1)return false;
    if(!rd(s,vt+SetCurSlot,fn))return false;
    if(fn!=s.base+(vt==s.base+Vtable?SetCur:SetCurMode1))return false;
    if(!std::isfinite(elapsed)||elapsed<0)return false;
    reinterpret_cast<void(*)(void*,double)>(fn)(reinterpret_cast<void*>(timer),elapsed);
    return true;
#endif
}
StartAsk parseStart(const std::string& text,const std::string& stamp){
    StartAsk a;std::istringstream in(text);std::string verb,m,i,tail,extra;
    if(!(in>>verb>>m>>i>>tail)||(in>>extra)||verb!="timerstart"||tail!=stamp)return a;
    auto number=[](const std::string& t,uint64_t max){
        if(t.empty()||t.size()>10||t.find_first_not_of("0123456789")!=std::string::npos)return uint64_t(-1);
        const uint64_t v=std::strtoull(t.c_str(),nullptr,10);return v>max?uint64_t(-1):v;};
    const uint64_t mv=number(m,0xffffffffull),iv=number(i,0xfffff);
    if(mv==uint64_t(-1)||iv==uint64_t(-1))return a;
    a.mission=uint32_t(mv);a.id=int32_t(iv);a.ok=true;return a;
}
std::string startRefusal(const Timer& t){
#ifndef MUTANT_ORDERTIMERS_START_STATE
    if(t.state!=StandBy&&t.state!=Idle)return "the timer is not StandBy (2) or not started (-1)";
#endif
#ifndef MUTANT_ORDERTIMERS_START_ASK
    if(t.ask&AskStandby)return "the game still asks for stand-by (request bit 0x10)";
#endif
    return {};
}
std::string startWhy(const discovery::Sampler& s,uint64_t timer,const Timer& t){
    if(auto why=verify(s);!why.empty())return "pinned code differs: "+why;
#ifndef MUTANT_ORDERTIMERS_START_VTABLE
    if(!pointerLike(timer))return "no timer address";
    uint64_t vt=0,fn=0;
    if(!rd(s,timer,vt))return "the timer object is unreadable";
    if(vt!=s.base+Vtable&&vt!=s.base+VtableMode1)return "not one of the two pinned timer objects";
    if(!rd(s,vt+StartSlot,fn))return "the timer's Start slot is unreadable";
#ifndef MUTANT_ORDERTIMERS_START_SLOT
    if(fn!=s.base+StartFn)return "the timer's Start slot is not the pinned Start";
#endif
#endif
    return startRefusal(t);
}
bool start(const discovery::Sampler& s,uint64_t timer){
#ifndef _WIN32
    (void)s;(void)timer;return false;
#else
    if(!pointerLike(timer))return false;
    uint64_t vt=0,fn=0;
    if(!rd(s,timer,vt))return false;
    if(vt!=s.base+Vtable&&vt!=s.base+VtableMode1)return false;
    if(!rd(s,vt+StartSlot,fn))return false;
    if(fn!=s.base+StartFn)return false;
    uint64_t ask=0;if(!rd(s,timer+TAsk,ask)||!pointerLike(ask))return false;
    reinterpret_cast<void(*)(void*)>(fn)(reinterpret_cast<void*>(timer));
    return true;
#endif
}
}
