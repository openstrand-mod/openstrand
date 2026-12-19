#include "areachange.h"
#include "codepins.h"
#include <cstdio>
#include <cstring>
#include <sstream>
namespace mod::areachange {
namespace {
std::string hex(uint64_t n){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(n));return b;}
std::string num(long long n){return std::to_string(n);}
bool q(const discovery::Sampler& s,uint64_t at,uint64_t& out){return at&&at<0x800000000000ULL&&s.read(at,&out,8);}
std::string gsNames(uint64_t gs){
    static const struct{uint64_t bit;const char* name;} names[]={{GsCutscene,"Cutscene"},{GsMovie,"Movie"},{GsLoading,"Loading"},{GsSetup,"Setup"},
        {GsSystemPause,"SystemPause"},{GsAreaChanging,"AreaChanging"},{GsWaitCloseLoadingScreen,"WaitCloseLoadingScreen"}};
    std::string t;for(const auto& n:names)if(gs&n.bit)t+=(t.empty()?"":"|")+std::string(n.name);
    return t.empty()?"-":t;
}
}
std::optional<Command> parse(const std::string& line){
    std::istringstream in(line);std::string verb,sub,extra,more;
    if(!(in>>verb)||verb!="areachange")return std::nullopt;
    Command c;
    if(!(in>>sub)||sub=="state"){if(in>>extra)return std::nullopt;return c;}
    if(sub=="accept"||sub=="stop"){if(in>>extra)return std::nullopt;c.kind=sub=="accept"?Command::Accept:Command::Stop;return c;}
    if(sub!="go"||!(in>>extra))return std::nullopt;
    if(extra.empty()||extra.size()>5||extra.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    const int area=std::stoi(extra);
#ifndef MUTANT_AREACHANGE_RANGE
    if(area>MaxArea)return std::nullopt;
#endif
    c.kind=Command::Go;c.area=area;
    if(in>>more){if(more!="noaccept"||(in>>more))return std::nullopt;c.noAccept=true;}
    return c;
}
Snapshot read(const discovery::Sampler& s){
    Snapshot v;uint64_t session=0,mgr=0,gs=0,ui=0;
    v.session=q(s,s.base+SessionSlot,session)&&session;v.sessionAt=v.session?session:0;
    v.mgrThere=q(s,s.base+AreaMgrSlot,mgr)&&mgr;
    if(v.mgrThere){
        v.mgr.read=s.read(mgr+MgrArea,&v.mgr.area,2)&&s.read(mgr+MgrPending,&v.mgr.pending,2);
        s.read(mgr+MgrValid,&v.mgr.valid,1);s.read(mgr+MgrArrival,&v.mgr.arrival,1);s.read(mgr+MgrState,&v.mgr.state,4);
        s.read(mgr+MgrArgA,&v.mgr.argA,4);s.read(mgr+MgrArgB,&v.mgr.argB,4);
    }
    if(q(s,s.base+GameStateSlot,gs)&&gs)v.gsRead=s.read(gs+GsCurrent,&v.gsCurrent,8)&&s.read(gs+GsRequested,&v.gsRequested,8);
    if(v.session)v.sessionPendingRead=s.read(session+SessionLoadPending,&v.sessionPending,4);
    if(q(s,s.base+UiRootSlot,ui)&&ui&&q(s,ui+UiLoadingScreen,v.ls)&&v.ls){v.lsThere=s.read(v.ls+LoadingShown,&v.lsShown,1);}
    return v;
}
std::string stateLine(const Snapshot& v){
    if(!v.session)return "AREACHANGE state: no session (at the title)";
    std::string t="AREACHANGE state: area="+(v.mgr.read?num(v.mgr.area):std::string("?"))+" pending="+(v.mgr.read?(v.mgr.pending==NoArea?std::string("none"):num(v.mgr.pending)):std::string("?"))+
        " valid="+num(v.mgr.valid)+" mgrstate="+num(v.mgr.state)+" arg="+num(v.mgr.argA)+","+num(v.mgr.argB)+" arrival="+num(v.mgr.arrival)+
        " session44c="+(v.sessionPendingRead?num(v.sessionPending):std::string("?"))+" gs="+(v.gsRead?hex(v.gs())+" ("+gsNames(v.gs())+")":std::string("?"))+
        " ls_shown="+(v.lsThere?num(v.lsShown):std::string("-"))+" busy="+(v.busy<0?std::string("?"):num(v.busy))+" settled="+num(v.settled);
    return t;
}
std::string requestRefusal(const Snapshot& v,int target){
#ifndef MUTANT_AREACHANGE_TARGET
    if(target<0||target>MaxArea)return "area "+num(target)+" is out of range (0.."+num(MaxArea)+")";
#endif
#ifndef MUTANT_AREACHANGE_SESSION
    if(!v.session)return "at the title (no session)";
#endif
    if(!v.mgrThere||!v.mgr.read||!v.mgr.valid)return "the area manager is not valid";
#ifndef MUTANT_AREACHANGE_SAME
    if(v.mgr.area==target)return "already in area "+num(target);
#endif
#ifndef MUTANT_AREACHANGE_PENDING
    if(v.mgr.pending!=NoArea)return "the area manager is mid-change (pending "+num(v.mgr.pending)+")";
#endif
    if(!v.gsRead)return "the game state is unreadable";
#ifndef MUTANT_AREACHANGE_GS
    if(v.gs()&GsAreaChanging)return "the game state says AreaChanging";
    if(v.gs()&GsLoading)return "the game is loading";
    if(v.gs()&(GsCutscene|GsMovie))return "a cutscene or movie is playing";
#endif
#ifndef MUTANT_AREACHANGE_BUSY
    if(v.busy!=0)return v.busy>0?"busy (a save or load)":"the busy predicate was not asked";
#endif
#ifndef MUTANT_AREACHANGE_SETTLED
    if(!v.settled)return "the world is not settled (a load, a page or a Game Over covers it)";
#endif
    return {};
}
bool acceptWaiting(const Snapshot& v){
    if(!v.session||!v.mgr.read||!v.gsRead||!v.sessionPendingRead||!v.lsThere)return false;
#ifndef MUTANT_AREACHANGE_ACCEPT_STATE
    if(v.mgr.pending!=NoArea||(v.gs()&(GsAreaChanging|GsLoading)))return false;
    if(!(v.gs()&GsWaitCloseLoadingScreen))return false;
#endif
#ifndef MUTANT_AREACHANGE_ACCEPT_SHOWN
    if(!v.lsShown)return false;
#endif
#ifndef MUTANT_AREACHANGE_ACCEPT_PENDING
    if(v.sessionPending!=0)return false;
#endif
    return true;
}
bool arrived(const Snapshot& v,int target){
    if(!v.session||!v.mgr.read||!v.gsRead||v.mgr.area!=target||v.mgr.pending!=NoArea)return false;
#ifndef MUTANT_AREACHANGE_ARRIVE_BITS
    if(v.gs()&(GsAreaChanging|GsLoading|GsSetup|GsSystemPause|GsWaitCloseLoadingScreen))return false;
#else
    if(v.gs()&(GsAreaChanging|GsLoading|GsWaitCloseLoadingScreen))return false;
#endif
#ifndef MUTANT_AREACHANGE_ARRIVE_SCREEN
    if(v.lsThere&&v.lsShown)return false;
#endif
    return v.busy==0&&v.settled;
}
std::string acceptWhyNot(const Snapshot& v){
    if(!v.session)return "no session";
    if(!v.mgr.read||!v.gsRead||!v.sessionPendingRead)return "the state is unreadable";
    if(v.mgr.pending!=NoArea||(v.gs()&(GsAreaChanging|GsLoading)))return "the area change or load is still running";
    if(!(v.gs()&GsWaitCloseLoadingScreen))return "the loading screen is not waiting for Accept (WaitCloseLoadingScreen is clear)";
    if(!v.lsThere||!v.lsShown)return "the loading screen is not shown";
    if(v.sessionPending!=0)return "the session still has a load pending";
    return {};
}
bool Accept::tick(uint64_t now,bool waiting){
    if(!waiting){
#ifndef MUTANT_AREACHANGE_HOLD_KEEP
        since_=0;
#endif
        return false;}
    if(!since_)since_=now?now:1;
#ifndef MUTANT_AREACHANGE_SETTLE
    return now-since_>=SettleMs;
#else
    return true;
#endif
}
namespace {
// A rip-relative `mov reg,[rip+disp32]` (48 8b, ModRM 00 reg 101) at rva: the global it loads (a pinned-build RVA, decoded where
// the instruction is in the running build: codepins.h target), 0 when the instruction is another.
uint64_t ripTarget(const discovery::Sampler& s,uint64_t rva){
    if(!codepins::differs(s,"rip load",rva,std::vector<int16_t>{0x48,0x8b}).empty())return 0;
    uint8_t modrm=0;if(!codepins::read(s,s.base+rva+2,&modrm,1))return 0;
#ifndef MUTANT_AREACHANGE_RIP_ANY_MODRM
    if((modrm&0xc7)!=0x05)return 0;
#endif
    return codepins::target(s,rva,3,7);
}
}
const codepins::Table& pinTable(const std::string& build){
    // Each function's start; the Xbox app's own bytes where its compile differs (its busy predicate has the save list and the
    // manager's busy check inlined, its OnPressAccept the closing step).
    static const codepins::Pin busy{"busy predicate",BusyPredicate,{0x48,0x83,0xec,0x28,0x48,0x81,0xc1,0xa0,0x02,0x00,0x00,0xe8,-1,-1,-1,-1,0x84,0xc0,0x75,-1,0x48,0x8b,0x0d,-1,-1,-1,-1,0x48,0x85,0xc9,0x74,-1},
        {{"xbox",{0x48,0x83,0xec,0x28,0x48,0x8b,0x81,0x30,0x03,0x00,0x00,0x48,0x63,0x89,0x28,0x03,0x00,0x00,0x4c,0x8d,0x04,0xc8,0x49,0x3b,0xc0,0x74,0x1c,0x0f,0x1f,0x44,0x00,0x00}}}};
    static const codepins::Pin request{"RequestAreaChange",RequestArea,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x05,-1,-1,-1,-1,0x41,0x8b,0xf1,0x41,0x8b},
        {{"xbox",{}}}};   // no function of its own there: its steps are inlined in the area change event (requestSteps)
    static const codepins::Pin accept{"loading screen OnPressAccept",PressAccept,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,-1,-1,-1,-1,0x48,0x8b,0x98,0xc8,0x02,0x00,0x00,0x48,0x8b,0xcb,0xe8,-1,-1,-1},
        {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0xe8,-1,-1,-1,-1,0x48,0x8b,0x98,0xc8,0x02,0x00,0x00,0x48,0x8b,0xcb,0xe8,-1,-1,-1,-1,0x84,0xc0,0x75,0x23,0x48,0x8b}}}};
    static const codepins::Pin loadBusy{"loading screen LoadBusy",LoadBusy,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0x0d,-1,-1,-1,-1,0x48,0x85,0xc9,0x74,-1,0x83,0xb9,0x4c,0x04,0x00,0x00,0x00,0x75,-1,0xe8,-1}};
    static const codepins::Pin switchArea{"area switch",SwitchArea,{0x40,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x48,0x8d,0x05,-1,-1,-1,-1,0x0f,0xb7,0xea},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x0f,0xb7,0xf2}}}};
    static const codepins::Pin stateSet{"game state bit set",StateSet,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x20},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x20}}}};
    static const codepins::Table pinned={busy,request,accept,loadBusy};
    static const codepins::Table xbox={busy,accept,loadBusy,switchArea,stateSet};
#ifndef MUTANT_AREACHANGE_XBOX_PINNED_TABLE
    return build=="xbox"?xbox:pinned;
#else
    return pinned;
#endif
}
const std::vector<GlobalLoad>& globalLoads(const std::string& build){
    static const GlobalLoad accept{"OnPressAccept loads the game state",PressAccept+PressAcceptLoad,GameStateSlot},
        loadBusy{"LoadBusy loads the session",LoadBusy+LoadBusyLoad,SessionSlot},ui{"the UI root getter loads the UI root",UiRootGetterLoad,UiRootSlot};
    static const std::vector<GlobalLoad> pinned={{"RequestAreaChange loads the area manager",RequestArea+RequestAreaLoad,AreaMgrSlot},accept,loadBusy,ui};
    static const std::vector<GlobalLoad> xbox={{"the area change event loads the area manager",RequestCallerLoad,AreaMgrSlot},accept,loadBusy,ui};
    return build=="xbox"?xbox:pinned;
}
std::string pins(const discovery::Sampler& s){
    const std::string build=codepins::buildName(s);
#ifndef MUTANT_AREACHANGE_PINS
    if(auto why=codepins::check(s,pinTable(build));!why.empty())return why;
    for(const auto& g:globalLoads(build))if(ripTarget(s,g.at)!=g.global)return std::string(g.name)+" differs from the pinned build";
#else
    (void)build;
#endif
    return {};
}
int requestSteps(const RequestOps& o,uint64_t mgrSlot,uint64_t gsSlot,uint64_t session,int area){
    uint64_t mgr=0;uint16_t current=NoArea;uint8_t valid=0;
    if(!o.read(mgrSlot,&mgr,8))return -1;
    if(!mgr)return 0;
    if(!o.read(mgr+MgrValid,&valid,1)||!o.read(mgr+MgrArea,&current,2))return -1;
#ifndef MUTANT_AREACHANGE_STEPS_VALID
    if(!valid)return 0;
#endif
    if(area<0||area>MaxArea||current==uint16_t(area))return 0;
#ifndef MUTANT_AREACHANGE_STEPS_BUSY
    if(o.busy(session))return 0;
#endif
    if(!o.switchArea(mgr,uint16_t(area),-1,-1))return 0;
    uint64_t gs=0;
#ifndef MUTANT_AREACHANGE_STEPS_STATE
    if(o.read(gsSlot,&gs,8)&&gs)o.stateSet(gs,GsAreaChanging);
#endif
    return 1;
}
std::function<int(uint64_t,int)> nativeRequest(const discovery::Sampler& s){
#ifdef _WIN32
    if(codepins::buildName(s)!="xbox"){
        auto request=reinterpret_cast<uint8_t(*)(uint64_t,int16_t,int32_t,int32_t)>(s.base+RequestArea);
        return [request](uint64_t session,int area){return request(session,int16_t(area),-1,-1)?1:0;};
    }
    auto busy=reinterpret_cast<uint8_t(*)(uint64_t)>(s.base+BusyPredicate);
    auto switchArea=reinterpret_cast<uint8_t(*)(uint64_t,uint16_t,int32_t,int32_t)>(s.base+SwitchArea);
    auto stateSet=reinterpret_cast<void(*)(uint64_t,uint64_t)>(s.base+StateSet);
    const uint64_t mgrSlot=s.base+AreaMgrSlot,gsSlot=s.base+GameStateSlot;
    return [s,busy,switchArea,stateSet,mgrSlot,gsSlot](uint64_t session,int area){
        RequestOps o;
        o.read=[&s](uint64_t a,void* p,size_t n){return s.read(a,p,n);};
        o.busy=[busy](uint64_t x){return busy(x)!=0;};
        o.switchArea=[switchArea](uint64_t m,uint16_t a,int32_t x,int32_t y){return switchArea(m,a,x,y);};
        o.stateSet=[stateSet](uint64_t g,uint64_t bits){stateSet(g,bits);};
        return requestSteps(o,mgrSlot,gsSlot,session,area);
    };
#else
    (void)s;return [](uint64_t,int){return -1;};
#endif
}
std::vector<discovery::Section> imageSections(const discovery::Sampler& s){
    std::vector<discovery::Section> out;
    // The running executable's own headers and section RVAs: offsets from the load address, never through the map.
    const uint64_t at=s.base.address();
    uint32_t pe=0;uint16_t count=0,optional=0;uint32_t sig=0;
    if(!s.readOnce(at+PeHeaderPointer,&pe,4)||pe<0x40||pe>0x1000||!s.readOnce(at+pe,&sig,4)||sig!=0x4550)return out;
    if(!s.readOnce(at+pe+6,&count,2)||!s.readOnce(at+pe+20,&optional,2)||!count||count>96)return out;
    for(uint16_t i=0;i<count;++i){
        uint8_t h[40];if(!s.readOnce(at+pe+24+optional+40ull*i,h,40))return {};
        uint32_t size=0,address=0,flags=0;std::memcpy(&size,h+8,4);std::memcpy(&address,h+12,4);std::memcpy(&flags,h+36,4);
        out.push_back({at+address,size,(flags&0x20000000u)!=0});
    }
    return out;
}
void Driver::finish(const std::string& how,const Snapshot& v,uint64_t now,const Log& log){
    log("AREACHANGE "+how+": "+num(from_)+" -> "+num(to_)+" after "+std::to_string((now-t0_)/1000.0).substr(0,5)+" s, accept "+
        (accepted_?"pressed":noAccept_?"not asked for":"not pressed")+"; "+stateLine(v).substr(18));
    on_=false;hold_.reset();
}
bool Driver::pinned(const discovery::Sampler& s,const Log& log,const char* verb){
    if(pinsOk_)return true;
    const auto why=pins(s);
    if(!why.empty()){log(std::string("AREACHANGE ")+verb+" refused: "+why);return false;}
    pinsOk_=true;return true;
}
int Driver::command(const Command& c,const discovery::Sampler& s,const Api& api,bool settled,uint64_t now,const Log& log){
    Snapshot v=read(s);v.settled=settled;
    if(c.kind==Command::State){
        if(v.session&&pinned(s,log,"state")&&api.busy)v.busy=api.busy(v.sessionAt);
        log(stateLine(v));return 1;}
    if(c.kind==Command::Stop){log(on_?"AREACHANGE stopped: the go "+num(from_)+" -> "+num(to_)+" is forgotten":"AREACHANGE stop: nothing running");on_=false;hold_.reset();return 1;}
    if(!pinned(s,log,c.kind==Command::Go?"go":"accept")){++refusals;return -1;}
    if(c.kind==Command::Accept){
        const std::string notWaiting=acceptWhyNot(v);
        if(!notWaiting.empty()||!acceptWaiting(v)){++refusals;log("AREACHANGE accept refused: "+(notWaiting.empty()?std::string("not waiting"):notWaiting));return -1;}
        hold_.tick(now,true);
#ifndef MUTANT_AREACHANGE_MANUAL_HOLD
        if(hold_.heldMs(now)<SettleMs){++refusals;log("AREACHANGE accept refused: the loading screen has waited "+num(hold_.heldMs(now))+" ms of "+num(SettleMs));return -1;}
#endif
        const int lb=api.loadBusy?api.loadBusy(v.ls):-1;
#ifdef MUTANT_AREACHANGE_LOADBUSY
        if(false){
#else
        if(lb!=0){
#endif
            ++refusals;log("AREACHANGE accept refused: the loading screen is busy ("+num(lb)+")");return -1;}
        const bool ok=api.accept&&api.accept();if(ok)++accepts;
        log(std::string("AREACHANGE accept ")+(ok?"pressed":"FAILED")+"; "+stateLine(v).substr(18));hold_.reset();return ok?1:-1;
    }
    // go
    if(on_){++refusals;log("AREACHANGE go refused: "+num(from_)+" -> "+num(to_)+" is still running (areachange stop forgets it)");return -1;}
    if(api.busy)v.busy=api.busy(v.sessionAt);
    const std::string why=requestRefusal(v,c.area);
    if(!why.empty()){++refusals;log("AREACHANGE go "+num(c.area)+" refused: "+why+"; "+stateLine(v).substr(18));return -1;}
    log("AREACHANGE go "+num(c.area)+" asking; before: "+stateLine(v).substr(18));
    const int r=api.request?api.request(v.sessionAt,c.area):-1;
    if(r!=1){++refusals;log(std::string("AREACHANGE go ")+num(c.area)+(r==0?" refused by the game (RequestAreaChange returned 0)":" FAILED (the call did not return)"));return -1;}
    ++requests;on_=true;accepted_=false;noAccept_=c.noAccept;from_=v.mgr.area;to_=c.area;t0_=now;standSince_=0;hold_.reset();last_.clear();
    log("AREACHANGE go "+num(from_)+" -> "+num(to_)+" requested");
    return 1;
}
void Driver::tick(const discovery::Sampler& s,const Api& api,bool settled,uint64_t now,const Log& log){
    Snapshot v=read(s);v.settled=settled;
    if(!on_){hold_.tick(now,acceptWaiting(v));return;}   // `areachange accept` by hand needs the hold time too
    if(!v.session){finish("lost the session",v,now,log);return;}
    const std::string key=num(v.mgr.area)+","+num(v.mgr.pending)+","+hex(v.gs())+","+num(v.mgr.state)+","+num(v.lsShown)+","+num(v.sessionPending)+","+num(v.mgr.arrival);
    if(key!=last_){last_=key;log("AREACHANGE step +"+std::to_string((now-t0_)/1000.0).substr(0,5)+" s: "+stateLine(v).substr(18));}
#ifndef MUTANT_AREACHANGE_TO
    const bool waiting=acceptWaiting(v)&&v.mgr.area==to_;
#else
    const bool waiting=acceptWaiting(v);
#endif
    const bool ready=hold_.tick(now,waiting);
#if defined(MUTANT_AREACHANGE_ONCE)
    const bool press=ready&&!noAccept_;
#elif defined(MUTANT_AREACHANGE_NOACCEPT)
    const bool press=ready&&!accepted_;
#else
    const bool press=ready&&!accepted_&&!noAccept_;
#endif
    if(press){
        const int lb=api.loadBusy?api.loadBusy(v.ls):-1;
#ifdef MUTANT_AREACHANGE_LOADBUSY
        if(true){
#else
        if(lb==0){
#endif
            const bool ok=api.accept&&api.accept();accepted_=true;if(ok)++accepts;
            log(std::string("AREACHANGE accept ")+(ok?"pressed":"FAILED")+" after the screen waited "+num(hold_.heldMs(now))+" ms");
        }
    }
    if(api.busy)v.busy=api.busy(v.sessionAt);
    if(arrived(v,to_)){
        if(!standSince_)standSince_=now?now:1;
#ifndef MUTANT_AREACHANGE_STAND
        if(now-standSince_>=StandMs){finish("arrived",v,now,log);return;}
#else
        finish("arrived",v,now,log);return;
#endif
    }else standSince_=0;
    if(now-t0_>TimeoutMs)finish("timed out",v,now,log);
}
}
