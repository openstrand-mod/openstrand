#include "../common/utf8.h"
#include "rescue.h"
#include "codepins.h"
#include "gamelayout.h"
#include "fast_timers.h"
#include "nametag.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include "testmode.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace mod::rescue {
bool needsHelp(uint16_t flags){
#ifndef MUTANT_RESCUE_STATE
    return (flags&(ds::Down|ds::Caught))!=0;
#else
    (void)flags;return true;
#endif
}
std::optional<uint64_t> target(const std::array<double,3>& here,const std::vector<Candidate>& all,double range){
    std::optional<uint64_t> best;double bestD=0;
    for(auto& c:all){
        if(!c.shown||!needsHelp(c.flags))continue;
        double d=0;for(int i=0;i<3;++i)d+=(c.at[i]-here[i])*(c.at[i]-here[i]);
        if(!std::isfinite(d))continue;
#ifndef MUTANT_RESCUE_RANGE
        if(d>range*range)continue;
#else
        (void)range;
#endif
        if(!best||d<bestD){best=c.id;bestD=d;}
    }
    return best;
}
std::optional<double> rate(float value,float maximum){
    if(!std::isfinite(value)||!std::isfinite(maximum)||!(maximum>0)||maximum>GaugeCeiling||value<0||value>maximum)return std::nullopt;
    return double(value)/double(maximum);
}
uint32_t answerSerial(unsigned percent,uint32_t ask){return uint32_t(std::min(percent,100u))<<24|(ask&0xffffffu);}
std::optional<Answer> parseAnswer(uint32_t serial){
    Answer a;a.percent=serial>>24;a.ask=serial&0xffffffu;
    if(a.percent<1||a.percent>100)return std::nullopt;
    return a;
}
Asker::Press Asker::press(uint64_t now,std::optional<uint64_t> to,std::optional<double> blood,uint32_t serial){
    Press p;
    if(!to){p.refused="nobody down or caught within 3 m";return p;}
    if(asked_&&now<last_+mod::activeTimers().rescueAskEveryMs){p.refused="at most one every 3 s";return p;}
    if(!blood){p.refused="this porter's blood is not known";return p;}
    if(*blood<DonorMinRate){p.refused="this porter has less than half their blood";return p;}
    if(!serial){p.refused="no serial";return p;}
    pending(now);
    pending_.push_back({*to,serial,now});while(pending_.size()>16)pending_.pop_front();
    last_=now;asked_=true;p.ask=Ask{*to,serial};return p;
}
size_t Asker::pending(uint64_t now){
    while(!pending_.empty()&&(now<pending_.front().at||now-pending_.front().at>=PendingMs))pending_.pop_front();
    return pending_.size();
}
std::optional<unsigned> Asker::answered(uint64_t source,uint32_t serial,uint64_t now){
    auto a=parseAnswer(serial);if(!a)return std::nullopt;
    pending(now);
    for(auto it=pending_.begin();it!=pending_.end();++it){
#ifndef MUTANT_RESCUE_ANSWER_ANY
        if(it->target!=source||(it->serial&0xffffffu)!=a->ask)continue;
#endif
        pending_.erase(it);return a->percent;}
#ifdef MUTANT_RESCUE_ANSWER_ANY
    (void)source;return a->percent;
#endif
    return std::nullopt;
}
std::string Gate::accept(uint64_t sender,uint32_t serial,uint64_t now,bool down){
    const auto key=std::make_pair(sender,serial);
#ifndef MUTANT_RESCUE_DEDUPE
    if(std::find(seen_.begin(),seen_.end(),key)!=seen_.end())return "a repeat";
#endif
#ifndef MUTANT_RESCUE_SELF_STATE
    if(!down)return "this porter is neither down nor caught";
#else
    (void)down;
#endif
#ifndef MUTANT_RESCUE_STACK
    if(any_&&now<last_+mod::activeTimers().rescueReceiveEveryMs)return "one transfusion every 10 s";
#endif
    auto& times=by_[sender];
    while(!times.empty()&&(now<times.front()||now-times.front()>=MinuteMs))times.pop_front();
    if(times.size()>=PerSenderPerMinute)return "at most 3 a minute from one player";
    times.push_back(now);seen_.push_back(key);if(seen_.size()>Remembered)seen_.pop_front();
    if(by_.size()>Remembered){for(auto it=by_.begin();it!=by_.end();){if(it->second.empty())it=by_.erase(it);else ++it;}}
    last_=now;any_=true;return "";
}
std::optional<Transfusion> transfused(float value,float maximum,double give){
    if(!rate(value,maximum)||!(give>0)||give>1)return std::nullopt;
    if(value>=maximum)return std::nullopt;
    double next=double(value)+give*double(maximum);
#ifndef MUTANT_RESCUE_CAP
    next=std::min(next,double(maximum));
#endif
    Transfusion t;t.value=float(next);
    t.percent=unsigned(std::lround((next-double(value))/double(maximum)*100));
    t.percent=std::max(1u,std::min(t.percent,100u));
    return t;
}
std::optional<float> donated(float value,float maximum,unsigned percent){
    if(!rate(value,maximum)||percent<1||percent>100)return std::nullopt;
    double next=double(value)-double(percent)/100*double(maximum);
#ifndef MUTANT_RESCUE_FLOOR
    next=std::max(next,DonorFloorRate*double(maximum));
#endif
    if(!(next<double(value)))return std::nullopt;
    return float(next);
}
namespace {
std::u16string named(const std::string& name){
    auto n=nametag::fromUtf8(name);
    while(!n.empty()&&n.back()==u' ')n.pop_back();
    return n.empty()?u"A player":n;
}
std::u16string number(unsigned v){auto s=std::to_string(v);return unicode::units(s);}
}
std::u16string givenLine(const std::string& name,unsigned percent){
    auto n=named(name);if(n==u"A player")n=u"a player";
    return u"You gave "+n+u" blood ("+number(percent)+u"%).";}
std::u16string receivedLine(const std::string& name,unsigned percent){return named(name)+u" gave you blood ("+number(percent)+u"%).";}
std::u16string refusedLine(const std::string& why){
    if(why.rfind("nobody",0)==0)return u"Nobody near you is down or caught.";
    if(why.find("half their blood")!=std::string::npos)return u"You have too little blood to give.";
    return u"You cannot give blood now.";
}
std::optional<float> assisted(float progress,float threshold,float kick,float scale){
    if(!std::isfinite(progress)||!std::isfinite(threshold)||!std::isfinite(kick)||!std::isfinite(scale)
       ||threshold<=0||threshold>GaugeCeiling||progress<0||progress>=threshold||kick<=0||scale<=0||scale>4)return std::nullopt;
    const float after=float(std::min(double(threshold),double(progress)+std::min(double(kick)*scale,double(threshold)*0.25)));
    if(!(after>progress))return std::nullopt;
    return after;
}
namespace {
// E -> C -> P -> T and the porter's parameters, every link checked by its vtable or back link; nothing when one differs.
struct Chain {uint64_t controller=0,player=0,state=0,params=0;};
std::optional<Chain> chain(const discovery::Sampler& s,uint64_t entity){
    auto q=[&](uint64_t at,uint64_t& out){return at&&at<0x800000000000ULL&&s.read(at,&out,8);};
    Chain c;uint64_t vt=0,link=0;
#ifndef MUTANT_PULL_FREE_OLD_CHAIN
    if(!entity||!q(entity,vt)||vt!=s.base+game::DSPlayerEntity::Vtable
       ||!q(entity+game::DSPlayerEntity::Controller,c.controller)||!c.controller||!q(c.controller,vt)||vt!=s.base+game::DSPlayerController::Vtable
       ||!q(c.controller+game::DSPlayerController::State,c.player)||!c.player||!q(c.player,vt)||vt!=s.base+game::DSPlayerState::Vtable
       ||!q(c.player+StatePorter,link)||link!=entity||!q(c.player+StateController,link)||link!=c.controller
       ||!q(entity+game::DSPlayerEntity::ParamComponent,c.params)||!c.params
       ||!q(c.player+StateDrag,c.state)||!c.state||!q(c.state,vt)||vt!=s.base+PullVtable
       ||!q(c.state+DragController,link)||link!=c.controller||!q(c.state+DragPorter,link)||link!=entity
       ||!q(c.state+DragParams,link)||link!=c.params)return std::nullopt;
#else
    // The chain before the live probe: E+0x54c8 (the inventory) taken for P, owner P+0x60, T+0x28 taken for the porter.
    if(!entity||!q(entity+game::DSPlayerEntity::InventoryComponent,c.player)||!c.player||!q(c.player+game::DSPlayerInventoryComponent::Owner,link)||link!=entity
       ||!q(c.player+0x8a0,c.state)||!c.state||!q(c.state,vt)||vt!=s.base+PullVtable||!q(c.state+0x28,link)||link!=entity
       ||!q(c.state+0x38,c.params)||!c.params)return std::nullopt;
#endif
    return c;
}
}
std::optional<Struggle> struggle(const discovery::Sampler& s,uint64_t entity){
    auto q=[&](uint64_t at,uint64_t& out){return at&&at<0x800000000000ULL&&s.read(at,&out,8);};
    const auto c=chain(s,entity);if(!c)return std::nullopt;
    const uint64_t state=c->state,params=c->params;uint64_t routine=0;
    uint8_t active=0,phase=0,current=0,requested=0,forced=0;
    if(!q(state+0x130,routine)||routine!=s.base+DragRoutine
       ||!s.read(state+8,&active,1)||!s.read(state+0x108,&current,1)||!s.read(state+0x10a,&requested,1)
       ||!s.read(state+0x10b,&forced,1)||!s.read(state+0x140,&phase,1))return std::nullopt;
#ifndef MUTANT_PULL_FREE_STATE
    if((active&5)!=1||current!=4||requested!=4||forced||phase!=3)return std::nullopt;
#endif
    Struggle out;out.entity=entity;out.state=state;float kick=0,scale=0;
    if(!s.read(state+PullProgress,&out.before,4)||!s.read(params+0x1144,&out.threshold,4)
       ||!s.read(params+0x1160,&kick,4)||!s.read(state+0x2c8,&scale,4))return std::nullopt;
    const auto after=assisted(out.before,out.threshold,kick,scale);if(!after)return std::nullopt;out.after=*after;
    // The whole chain again: the same controller, player state, drag state and parameters.
    const auto again=chain(s,entity);
    if(!again||again->controller!=c->controller||again->player!=c->player||again->state!=state||again->params!=params)return std::nullopt;
    return out;
}
bool assist(const discovery::Sampler& s,const Struggle& old,const PullWrite& write){
    const auto now=struggle(s,old.entity);
    return now&&now->state==old.state&&now->before==old.before&&now->after==old.after&&now->threshold==old.threshold
        &&write&&write(now->state+PullProgress,now->after);
}
const codepins::Table& bloodPins(){
    static const codepins::Table pins={{"rescue blood setter",0x27400f0,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x81,0x98,0x00,0x00,0x00,0x48,0x8b,0xd9,0x8b,0x88,0xc8,0x05,
                     0x00,0x00,0x0f,0xba,0xe1,0x19,0x72,0x0c,0xf7,0x80,0xcc,0x05,0x00,0x00,0x00,0x00,0x00,0x08,0x74,0x08},
        // Xbox: no frame, the stat count inlined and the mode 1/2 cap left out (the mod passes mode 0); the same arguments,
        // status in rcx, value in xmm1 and noStat in r9d
        {{"xbox",{0x48,0x8b,0x81,0x98,0x00,0x00,0x00,0x8b,0x90,0xc8,0x05,0x00,0x00,0x0f,0xba,0xe2,0x19,0x72,0x0c,0xf7,0x80,0xcc,0x05,
                  0x00,0x00,0x00,0x00,0x00,0x08,0x74,0x08,0xc5,0xf2,0x5f,0x0d,0x51,0xcb,0xe1,0x01,0x0f}}}}};
    return pins;
}
const codepins::Table& pullPins(){
    // Guard both the native increment and its release test, not just an animation name.
    static const codepins::Table pins={
        {"pull progress",0x287fd96,{0xc5,0xfa,0x10,0x80,0x60,0x11,0,0,0xc5,0xfa,0x59,0x8e,0xc8,2,0,0,
                       0xc5,0xf2,0x58,0x96,0xc8,3,0,0,0xc5,0xfa,0x11,0x96,0xc8,3,0,0},
            // Xbox: the scale (+0x2c8) is loaded first and five resets come between it and kick * scale + progress
            {{"xbox",{0xc5,0xfa,0x10,0x86,0xc8,2,0,0,0xc7,0x86,0xec,3,0,0,0,0,0x80,0x3f,0x33,0xd2,0x44,0x88,0xb6,0x20,4,0,0,0x45,0x32,0xe4,
                      0x44,0x89,0xb6,0xcc,3,0,0,0x32,0xdb,0x44,0x89,0xb6,0xac,2,0,0,0xc5,0xfa,0x59,0x89,0x60,0x11,0,0,
                      0xc5,0xf2,0x58,0x96,0xc8,3,0,0,0xc5,0xfa,0x11,0x96,0xc8,3,0,0}}}},
        {"pull release test",0x287fd26,{0x48,0x8b,0x46,0x38,0xc5,0xfa,0x10,0x86,0xc8,3,0,0,0xc5,0xf8,0x2f,0x80,0x44,0x11,0,0,
                       0x72,0x0c,0xc6,0x86,0x40,1,0,0,0x0c}}};
    return pins;
}
#ifdef _WIN32
Api nativeApi(discovery::Sampler& s){
    // 0x27400f0(status, value, mode, noStat): the game's blood setter (game_offsets.md, "Blood for a downed or caught
    // player"); mode 0 keeps the ordinary maximum, noStat 0 lets a fall count as the game counts any loss.
    // Its first bytes are at its address, checked once per image (codepins.h; the executable is pinned by its SHA-256).
    const uint64_t setter=0x27400f0;
    static codepins::Once checked;checked.require(s,bloodPins(),"rescue blood setter");
    auto set=reinterpret_cast<void(*)(uint64_t,float,int32_t,int32_t)>(s.base+setter);auto* sp=&s;
    Api a;
    a.status=[sp](uint64_t entity){return testmode::statusComponent(*sp,sp->base,entity);};
    a.read=[sp](uint64_t status,float& v,float& m){
        return status&&sp->read(status+testmode::BloodValue,&v,4)&&sp->read(status+testmode::BloodMax,&m,4)&&rate(v,m).has_value();};
    a.set=[sp,set](uint64_t status,float value){
        float v=0,m=0;
        if(!status||!sp->read(status+testmode::BloodValue,&v,4)||!sp->read(status+testmode::BloodMax,&m,4)||!rate(v,m))return false;
        if(!std::isfinite(value)||value<=0||value>m)return false;   // never the setter's death path, never above the maximum
        set(status,value,0,0);return true;};
    return a;
}
PullApi nativePullApi(discovery::Sampler& s){
    static codepins::Once checked;checked.require(s,pullPins(),"rescue pull");
    auto* sp=&s;PullApi a;a.read=[sp](uint64_t e){return struggle(*sp,e);};
    a.apply=[sp](const Struggle& old){return assist(*sp,old,[](uint64_t at,float value){
        MEMORY_BASIC_INFORMATION m{};
        if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)||m.State!=MEM_COMMIT
           ||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS))||!(m.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))
           ||at+4>reinterpret_cast<uint64_t>(m.BaseAddress)+m.RegionSize)return false;
        std::memcpy(reinterpret_cast<void*>(at),&value,4);return true;});};return a;
}

#else
PullApi nativePullApi(discovery::Sampler&){throw std::runtime_error("native pull API requires Windows");}
Api nativeApi(discovery::Sampler&){throw std::runtime_error("native rescue API requires Windows");}
#endif
}
