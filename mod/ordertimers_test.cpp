// Mission event timers (ordertimers.h) over fake memory: the reader, the pins, the wire, the authority and the follower's decision.
#include "ordertimers.h"
#include "gamelayout.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::ordertimers;
namespace {
struct Fake : testsup::Memory {
    const uint64_t base=0x140000000,sys=0x100000,mgr=0x110000,list=0x120000,res=0x130000,flag=0x140000;
    mod::discovery::Sampler sampler;
    Fake():sampler([this](uint64_t a,void* o,size_t n){return read(a,o,n);},base){}
    uint64_t timer(int i,uint64_t vt,uint64_t mission,int32_t id,int32_t state,float limit,double elapsed,uint8_t ask=0x40){
        const uint64_t p=0x200000+0x1000ull*i;
        put(p,base+vt);put(p+TId,id);put(p+TState,state);put(p+TMission,mission);put(p+TLimit,limit);put(p+TElapsed,elapsed);
        put(p+TAsk,flag+i);put(flag+i,ask);put(p+TRes,res+0x100ull*i);put(res+0x100ull*i+ResDisplay,uint8_t(1));
        put(list+8ull*i,p);return p;
    }
    void setup(int n){put(base+mod::game::DSMissionSystem::Slot,sys);put(sys+Timers,mgr);put(mgr+TimersCount,int32_t(n));put(mgr+TimersList,list);}
};
void reading(){
    Fake f;f.setup(5);
    f.timer(0,Vtable,0x1234,7,Running,60.0f,12.5);
    f.timer(1,VtableMode1,0x1234,8,Paused,30.0f,1.0,0x20);
    f.timer(2,Vtable,0x99,1,Idle,10.0f,0);                  // never started: not listed
    f.timer(3,0x3eb9999,0x99,2,Running,10.0f,1);            // not a timer object: skipped
    f.timer(4,Vtable,0x77,3,StandBy,5.0f,2.0);
    auto r=read(f.sampler);CHECK(r.ok&&r.timers.size()==3);
    CHECK(r.count==5&&r.unsupported==1);                     // the manager's five entries; 0x3eb9999 is not a timer object
    CHECK(r.timers[0].mission==0x1234&&r.timers[0].id==7&&r.timers[0].state==Running&&r.timers[0].limit==60.0f&&r.timers[0].elapsed==12.5&&r.timers[0].ask==0x40&&r.timers[0].display==1);
    CHECK(r.timers[1].state==Paused&&r.timers[1].ask==0x20&&r.timers[1].address==0x201000);
    CHECK(r.timers[2].state==StandBy);
    f.put(f.base+mod::game::DSMissionSystem::Slot,uint64_t(0));CHECK(!read(f.sampler).ok);
    Fake g;g.setup(1);g.put(g.mgr+TimersCount,int32_t(100000));CHECK(!read(g.sampler).ok);   // an absurd count is no list
    Fake h;h.setup(1);h.timer(0,Vtable,1,1,Running,10.0f,std::nan(""));CHECK(read(h.sampler).timers.empty());
    Fake k;k.setup(1);k.timer(0,Vtable,1,1,7,10.0f,1.0);auto kr=read(k.sampler);CHECK(kr.timers.empty());   // an impossible state
    CHECK(kr.count==1&&kr.unsupported==0);                    // the object is a timer, its state is just unreadable
}
void rules(){
    CHECK(wouldEnd(Running,0x40,10,10)&&wouldEnd(Running,0,10,11)&&!wouldEnd(Running,0x40,10,9.9));
    CHECK(!wouldEnd(Paused,0,10,11)&&!wouldEnd(Running,AskEnd,10,11)&&!wouldEnd(Running,AskPause,10,11)&&!wouldEnd(Running,AskStandby,10,11)&&!wouldEnd(Running,0x40,0,11));
    Timer t;t.state=Running;t.limit=60;t.elapsed=10;
    CHECK(elapsedNow(t,5)==15&&leftNow(t,5)==45&&leftNow(t,500)==0);
    t.state=Paused;CHECK(elapsedNow(t,5)==10);   // a paused timer does not count on
    t.state=Running;t.limit=0;CHECK(leftNow(t,5)==-1);
    CHECK(keyOf(5,3)==(int64_t(5)<<20|3)&&keyOf(5,-1)==0&&keyOf(5,0x100000)==0&&keyOf(0xffffffffu,0xfffff)<(int64_t(1)<<52));
    // The wire.
    Timer w;w.mission=0xabc;w.id=9;w.state=Running;w.limit=90;w.elapsed=33.25;w.display=2;
    auto e=toEvent(w);CHECK(e.kind=="timer"&&e.key==keyOf(0xabc,9)&&e.value==1&&e.data==std::vector<double>({9,90,33.25,2}));
    e.party=3;e.age=4;auto h=fromEvent(e);
    CHECK(h.ok&&h.party==3&&h.timer.mission==0xabc&&h.timer.id==9&&h.timer.state==Running&&h.timer.limit==90&&h.timer.elapsed==33.25&&h.ageS==4);
    w.state=Idle;CHECK(toEvent(w).value==0);w.state=Ended;CHECK(toEvent(w).value==4);
    auto bad=[&](auto f){auto x=e;f(x);CHECK(!fromEvent(x).ok);};
    bad([](auto& x){x.party=0;});bad([](auto& x){x.kind="cutscene";});bad([](auto& x){x.value=5;});bad([](auto& x){x.data.pop_back();});
    bad([](auto& x){x.data[0]=8;});bad([](auto& x){x.data[2]=-1;});bad([](auto& x){x.data[1]=std::nan("");});bad([](auto& x){x.key=0;});
    {auto x=e;x.age=-5;CHECK(fromEvent(x).ok&&fromEvent(x).ageS==0);}
    {Timer big;big.mission=1;big.id=1;big.limit=1e30f;big.elapsed=1e300;auto z=toEvent(big);CHECK(z.data[1]<=10000000&&z.data[2]<=10000000);}
}
void election(){
    using C=Candidate;
    CHECK(elect({})==0&&elect({C{0,true,1,Running}})==0);
    CHECK(elect({C{2,false,50,Running},C{3,true,5,Running}})==3);          // the leader, not the longest run
    CHECK(elect({C{2,false,50,Running},C{3,false,60,Running},C{4,false,10,Running}})==3);   // no leader: the longest
    CHECK(elect({C{5,false,60,Running},C{3,false,60,Running}})==3);        // a tie: the lowest party
    CHECK(elect({C{2,false,90,Ended},C{3,false,10,Running}})==3);          // a running one over a longer ended one
    CHECK(elect({C{4,true,5,Running},C{3,true,50,Running}})==3);           // two leaders: the lowest party
    CHECK(elect({C{4,true,5,Paused},C{3,false,50,Running}})==4);           // a leader is the authority in any state
}
void deciding(){
    Timer own;own.state=Running;own.limit=60;own.elapsed=10;own.ask=0x40;
    Timer auth=own;auth.elapsed=20;
    auto d=decide(own,auth,0,false);CHECK(d.act==Decision::Set&&d.to==20);
    d=decide(own,auth,3,false);CHECK(d.act==Decision::Set&&d.to==23);              // counted on by the age
    d=decide(own,auth,0,true);CHECK(d.act==Decision::None);                        // the leader is the authority
    auth.elapsed=10.3;d=decide(own,auth,0,false);CHECK(d.act==Decision::None);    // within half a second
    auth.elapsed=20;auth.limit=61;d=decide(own,auth,0,false);CHECK(d.act==Decision::None);   // not the same timer
    auth.limit=60;auth.state=Paused;d=decide(own,auth,0,false);CHECK(d.act==Decision::None);
    auth.state=Running;own.ask=AskEnd|0x40;d=decide(own,auth,0,false);CHECK(d.act==Decision::None);own.ask=0x40;   // the game is changing it
    // The hold: a follower ahead of an authority that still has time is brought back, even close to the end.
    own.elapsed=59.9;auth.elapsed=57.5;d=decide(own,auth,0,false);CHECK(d.act==Decision::Set&&d.to==57.5);
    auth.elapsed=58.5;d=decide(own,auth,0,false);CHECK(d.act==Decision::Hold&&d.to==58.5);
    own.elapsed=30;auth.elapsed=58.5;d=decide(own,auth,0,false);CHECK(d.act==Decision::None);   // behind and the end is near: left to arrive
    own.elapsed=59.9;auth.elapsed=60;d=decide(own,auth,0,false);CHECK(d.act==Decision::None);   // the authority's time is up too
    own.elapsed=60;auth.elapsed=10;own.limit=auth.limit=60;d=decide(own,auth,0,false);CHECK(d.act==Decision::Set&&d.to==10);   // a follower that already hit its limit
    own.limit=0;auth.limit=0;d=decide(own,auth,0,false);CHECK(d.act==Decision::None);
    // The rate.
    Limiter l;CHECK(l.allow(1,0)&&!l.allow(1,4999)&&l.allow(1,5000)&&l.allow(2,10));
}
void startLab(){
    // find() by mission and id, including a timer that has not started (state -1), which read() leaves out.
    struct TimerImage : testsup::Memory {
        uint64_t base;mod::discovery::Sampler sampler;
        const uint64_t sys=0x100000,mgr=0x110000,list=0x120000,res=0x130000,flag=0x140000;
        explicit TimerImage(uint64_t b):base(b),sampler([this](uint64_t a,void* o,size_t n){return read(a,o,n);},b){
            for(auto& p:pins())for(size_t i=0;i<p.bytes.size();++i)put(base+p.rva+i,p.bytes[i]>=0?uint8_t(p.bytes[i]):uint8_t(0));
            put(base+LookupMissionMov+3,int32_t(int64_t(mod::game::DSMissionSystem::Slot)-int64_t(LookupMissionMov+7)));
            put(base+Vtable+SetCurSlot,base+SetCur);put(base+VtableMode1+SetCurSlot,base+SetCurMode1);
            put(base+Vtable+StartSlot,base+StartFn);
            put(base+VtableMode1+StartSlot,base+0x18e9b10);   // the control-mode vtable's +0x8 is the shared stub
            sampler.sections={{base,0x4000000,true}};
            put(base+mod::game::DSMissionSystem::Slot,sys);put(sys+Timers,mgr);put(mgr+TimersList,list);
        }
        uint64_t timer(int i,uint64_t vt,uint64_t mission,int32_t id,int32_t state,float limit,double elapsed,uint8_t ask=0){
            const uint64_t p=0x200000+0x1000ull*i;
            put(p,base+vt);put(p+TId,id);put(p+TState,state);put(p+TMission,mission);put(p+TLimit,limit);put(p+TElapsed,elapsed);
            put(p+TAsk,flag+i);put(flag+i,ask);put(p+TRes,res+0x100ull*i);put(res+0x100ull*i+ResDisplay,uint8_t(1));
            put(list+8ull*i,p);put(mgr+TimersCount,int32_t(i+1));return p;
        }
    };
    {TimerImage f(0x1b0000000);
     f.timer(0,Vtable,270,1,StandBy,1200.0f,0.0);
     f.timer(1,Vtable,270,2,Idle,1200.0f,0.0);
     f.timer(2,Vtable,999,1,Running,60.0f,1.0);
     auto found=find(f.sampler,270,2);
     CHECK(found.ok&&found.timer.state==Idle&&found.timer.id==2&&found.timer.mission==270&&found.timer.address==0x201000);
     auto first=find(f.sampler,270,1);CHECK(first.ok&&first.timer.address==0x200000&&first.timer.state==StandBy);
     auto none=find(f.sampler,270,9);CHECK(!none.ok&&none.why=="no timer with that mission and id");
     auto other=find(f.sampler,999,1);CHECK(other.ok&&other.timer.state==Running);}
    // An unpinned timer object under a matching mission and id is named, not used.
    {TimerImage f(0x1b1000000);
     f.timer(0,0x3eb9999,270,1,StandBy,1200.0f,0.0);
     auto found=find(f.sampler,270,1);
     CHECK(!found.ok&&found.unsupported&&found.why=="the timer with that mission and id is not a supported timer object");}
    // The verb's own line: two decimal numbers and the stamp.
    {auto a=parseStart("timerstart 270 1 S1\n","S1");CHECK(a.ok&&a.mission==270&&a.id==1);
     CHECK(!parseStart("timerstart 270 1 S2\n","S1").ok);
     CHECK(!parseStart("timerstart 270 S1\n","S1").ok);
     CHECK(!parseStart("timerstart 0x10e 1 S1\n","S1").ok);
     CHECK(!parseStart("timerstart 270 1048576 S1\n","S1").ok);   // the id is the wire key's low 20 bits
     CHECK(!parseStart("timerstart 4294967296 1 S1\n","S1").ok);}
    // The state and stand-by-request refusals (never the flag byte written).
    {Timer t;t.state=StandBy;t.ask=0;CHECK(startRefusal(t).empty());
     t.state=Idle;CHECK(startRefusal(t).empty());
     t.state=Running;CHECK(startRefusal(t)=="the timer is not StandBy (2) or not started (-1)");
     t.state=Paused;CHECK(!startRefusal(t).empty());
     t.state=Ended;CHECK(!startRefusal(t).empty());
     t.state=StandBy;t.ask=AskStandby;CHECK(startRefusal(t)=="the game still asks for stand-by (request bit 0x10)");
     t.ask=0x40;CHECK(startRefusal(t).empty());}
    // startWhy: the pins, the two pinned objects and the pinned Start slot.
    {TimerImage f(0x1b2000000);
     const uint64_t a=f.timer(0,Vtable,270,1,StandBy,1200.0f,0.0);
     const uint64_t m=f.timer(1,VtableMode1,270,2,StandBy,1200.0f,0.0);
     const uint64_t u=f.timer(2,0x3eb9999,270,3,StandBy,1200.0f,0.0);
     auto ta=find(f.sampler,270,1).timer;
     auto tm=find(f.sampler,270,2).timer;
     CHECK(startWhy(f.sampler,a,ta).empty());   // the normal timer: Start slot pinned
     CHECK(startWhy(f.sampler,m,tm)=="the timer's Start slot is not the pinned Start");   // control mode 1: slot +0x8 is a stub
     CHECK(startWhy(f.sampler,u,Timer{}).find("not one of the two pinned timer objects")!=std::string::npos);
     ta.state=Running;CHECK(startWhy(f.sampler,a,ta)=="the timer is not StandBy (2) or not started (-1)");
     ta.state=StandBy;ta.ask=AskStandby;CHECK(startWhy(f.sampler,a,ta)=="the game still asks for stand-by (request bit 0x10)");}
    // A changed pin refuses before any call.
    {TimerImage f(0x1b3000000);const uint64_t a=f.timer(0,Vtable,270,1,StandBy,1200.0f,0.0);
     auto t=find(f.sampler,270,1).timer;
     f.put(f.base+0x3356720+4,uint8_t(0));
     CHECK(startWhy(f.sampler,a,t).rfind("pinned code differs: ",0)==0);}
    // Off Windows nothing is called, whatever the memory says.
    {TimerImage f(0x1b4000000);const uint64_t a=f.timer(0,Vtable,270,1,StandBy,1200.0f,0.0);CHECK(!start(f.sampler,a));}
}
void authorityAndHold(){
    using C=Candidate;
    const int64_t me=7;
    // A follower never makes itself the authority, even when its timer has run longest: the old election did, so a follower
    // ahead of the leader skipped the write and Decision::Hold was unreachable.
    CHECK(authority(true,me,{C{me,false,59.9,Running},C{9,false,57.5,Running}})==9);
    CHECK(authority(true,me,{C{me,false,59.9,Running}})==0);                               // nobody heard yet: do nothing
    CHECK(authority(true,me,{C{me,false,59.9,Running},C{9,false,40,Running},C{8,false,57.5,Running}})==8);   // the longest follower heard
    // A shared story order has no leader: the longest run, this game included (unchanged).
    CHECK(authority(false,me,{C{me,false,59.9,Running},C{9,false,57.5,Running}})==me);
    CHECK(authority(false,me,{C{me,false,10,Running},C{9,false,57.5,Running}})==9);
    // End to end through the decision: a follower ahead of the leader near its end is held back to the leader's time.
    Timer own;own.state=Running;own.limit=60;own.elapsed=59.9;own.ask=0x40;
    Timer lead=own;lead.elapsed=58.5;
    const auto d=decide(own,lead,0,false);CHECK(d.act==Decision::Hold&&d.to==58.5);
}
void pinned(){
    struct Image : testsup::Memory {
        uint64_t base;mod::discovery::Sampler sampler;
        explicit Image(uint64_t b):base(b),sampler([this](uint64_t a,void* o,size_t n){return read(a,o,n);},b){
            for(auto& p:pins())for(size_t i=0;i<p.bytes.size();++i)put(base+p.rva+i,p.bytes[i]>=0?uint8_t(p.bytes[i]):uint8_t(0));
            put(base+LookupMissionMov+3,int32_t(int64_t(mod::game::DSMissionSystem::Slot)-int64_t(LookupMissionMov+7)));
            put(base+Vtable+SetCurSlot,base+SetCur);put(base+VtableMode1+SetCurSlot,base+SetCurMode1);
            sampler.sections={{base,0x4000000,true}};}
    };
    {Image i(0x150000000);CHECK(verify(i.sampler).empty());}
    {Image i(0x160000000);i.put(i.base+0x3356720+4,uint8_t(0));CHECK(verify(i.sampler)=="timer update (0x3356720) differs from the pinned build");}
    {Image i(0x170000000);i.put(i.base+LookupMissionMov+3,int32_t(0x1000));CHECK(verify(i.sampler)=="the timer lookup does not read the mission system");}
    {Image i(0x180000000);i.put(i.base+Vtable+SetCurSlot,i.base+SetCur+0x10);CHECK(verify(i.sampler)=="the timer vtable's SetCurTime is not the pinned one");}
    {Image i(0x190000000);i.put(i.base+VtableMode1+SetCurSlot,i.base+SetCur);CHECK(verify(i.sampler)=="the control-mode timer vtable's SetCurTime is not the pinned one");}
    // Off Windows nothing is called, whatever the memory says.
    {Image i(0x1a0000000);CHECK(!setElapsed(i.sampler,0x200000,5.0));}
}
}
int main(){
    reading();rules();election();deciding();authorityAndHold();startLab();pinned();
    if(failures)std::fprintf(stderr,"ordertimers: %u failures\n",failures);else std::puts("ordertimers: all checks passed");
    return failures?1:0;
}
