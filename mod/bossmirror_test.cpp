// The boss copy engine (bossmirror.h) over a fake copy: it freezes the copy, places it, follows the owner's hidden flag, keeps its life
// at the owner's (never below 1), posts the gauge, holds the owner's defeat, and lets go as the rules say.
#include "bossmirror.h"
#include "xboxpins_test.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::bossmirror;
namespace {
struct Copy {
    View v;bool freezePosts=true;
    int occupiedOn=0,occupiedOff=0,places=0,teleports=0,hides=0,shows=0,gauges=0,writes=0,phases=0,lastPhase=-1,lastGaugeLife=-1,lastGaugeMax=-1;
    std::array<double,3> lastPlaced{};
    Copy(){v.realized=true;v.life=1000;v.maxLife=1000;v.phase=0;v.pos={0,0,0};}
    Ops ops(){
        Ops o;
        o.view=[this]{return v;};
        o.postOccupied=[this](bool on){if(on){++occupiedOn;v.occupied=true;}else{++occupiedOff;v.occupied=false;}return freezePosts;};
        o.place=[this](const std::array<double,3>& p,float yaw,bool tp){++places;if(tp)++teleports;lastPlaced=p;v.pos=p;v.yaw=yaw;return true;};
        o.setHidden=[this](bool h){if(h)++hides;else ++shows;v.hidden=h;return true;};
        o.writeLife=[this](float l){++writes;v.life=l;return true;};
        o.postGauge=[this](int l,int m){++gauges;lastGaugeLife=l;lastGaugeMax=m;return true;};
        o.setPhase=[this](int ph){++phases;lastPhase=ph;v.phase=ph;v.life=1000;v.maxLife=1000;return true;};
        return o;
    }
};
Frame frame(double x=3,float life=50,double age=100){
    Frame f;f.have=true;f.m.pos={x,0,0};f.lifePercent=life;f.ageMs=age;f.bossPhaseKnown=true;f.bossPhase=0;return f;
}
void freezeAndPlace(){
    Copy c;Engine e(Kind::Cliff,c.ops(),nullptr);
    CHECK(e.step(frame(),0,true,false,true).v==Verdict::Freeze&&e.frozen()&&c.occupiedOn==1);
    auto out=e.step(frame(),50,true,false,true);
    CHECK(out.v==Verdict::Place&&c.places==1&&c.lastPlaced[0]==3);                         // placed at the owner's boss
    CHECK(c.writes==1&&std::fabs(c.v.life-500)<0.01f);                                      // life: 50 % of 1000
    CHECK(c.gauges==1&&c.lastGaugeLife==500&&c.lastGaugeMax==1000);                        // Cliff's gauge posted
    e.step(frame(3,50),100,true,false,true);CHECK(c.gauges==1&&c.writes==1);              // unchanged: no repeat
    e.step(frame(3,40),150,true,false,true);CHECK(c.gauges==2&&c.lastGaugeLife==400);
    e.step(frame(3,0),200,true,false,true);CHECK(c.v.life==1&&c.lastGaugeLife==1);        // never 0 on the copy
}
void higgsNoGauge(){
    Copy c;c.v.phase=1;Engine e(Kind::Higgs,c.ops(),nullptr);
    auto f=frame(3,50);f.bossPhase=1;
    e.step(f,0,true,false,true);e.step(f,50,true,false,true);
    CHECK(c.gauges==0&&c.writes==1);                                                        // his HUD reads his own meter
    f.bossPhase=3;e.step(f,100,true,false,true);CHECK(e.frozen());                         // the ending: held, not released at once
    for(int t=150;t<=5300;t+=50){f.ageMs=100;e.step(f,t,true,false,true);}
    CHECK(!e.frozen()&&c.occupiedOff==1);                                                   // released after 5 s of a phase not shared
}
void higgsPhaseFollow(){
    Copy c;c.v.phase=0;Engine e(Kind::Higgs,c.ops(),nullptr);
    auto f=frame(3,50);f.bossPhase=0;    // the owner in phase 0
    e.step(f,0,true,false,true);          // freeze
    f.bossPhase=1;f.lifePercent=100;      // the owner enters his second phase (phase 1 of 3)
    e.step(f,50,true,false,true);
    CHECK(c.phases==1&&c.lastPhase==1&&c.v.phase==1&&e.counters().phases==1);
    CHECK(c.writes==1&&std::fabs(c.v.life-1000)<0.01f);   // then the owner's percent of the new phase's full life
    f.lifePercent=40;e.step(f,100,true,false,true);
    CHECK(c.phases==1&&std::fabs(c.v.life-400)<0.01f);    // same phase from now on: no repeat
    f.bossPhase=2;f.lifePercent=100;e.step(f,150,true,false,true);
    CHECK(c.phases==2&&c.lastPhase==2&&c.v.phase==2);
    f.bossPhase=3;e.step(f,200,true,false,true);
    CHECK(c.phases==2&&e.frozen());      // the ending (phase 3): never written; held
    // Cliff has no phase to follow; a failed phase write leaves the copy as it was
    Copy d;d.v.phase=0;Engine g(Kind::Higgs,d.ops(),nullptr);g.step(frame(),0,true,false,true);
    d.v.phase=0;auto h=frame();h.bossPhase=2;g.step(h,50,true,false,true);CHECK(d.phases==1&&d.v.phase==2);
}
void hiddenFollow_(){
    Copy c;Engine e(Kind::Cliff,c.ops(),nullptr);
    e.step(frame(),0,true,false,true);
    auto f=frame();f.m.hidden=true;e.step(f,50,true,false,true);CHECK(c.hides==1&&c.v.hidden);
    f.m.hidden=false;e.step(f,100,true,false,true);CHECK(c.shows==1&&!c.v.hidden);        // shown again: the mod hid it
    c.v.hidden=true;e.step(f,150,true,false,true);CHECK(c.shows==1&&c.v.hidden);           // the game's own hide stays
}
void entryRefused(){
    { Copy c;c.v.hidden=true;Engine e(Kind::Cliff,c.ops(),nullptr);CHECK(e.step(frame(),0,true,false,true).why==Why::Hidden&&c.occupiedOn==0);
      CHECK(c.writes==0&&c.gauges==0&&c.places==0); }          // a copy that is not held is left alone: no life, no gauge
    { Copy c;c.v.occupied=true;Engine e(Kind::Cliff,c.ops(),nullptr);CHECK(e.step(frame(),0,true,false,true).why==Why::Occupied&&c.occupiedOn==0); }
    { Copy c;Engine e(Kind::Cliff,c.ops(),nullptr);CHECK(e.step(frame(),0,false,false,true).why==Why::NotShared&&c.occupiedOn==0); }
    { Copy c;Engine e(Kind::Cliff,c.ops(),nullptr);auto f=frame();f.m.asleep=true;CHECK(e.step(f,0,true,false,true).why==Why::Hidden); }   // never wake the owner's sleeper
    { Copy c;Engine e(Kind::Cliff,c.ops(),nullptr);CHECK(e.step(frame(500),0,true,false,true).why==Why::TooFar); }
    { Copy c;c.freezePosts=false;Engine e(Kind::Cliff,c.ops(),nullptr);e.step(frame(),0,true,false,true);CHECK(!e.frozen()); }
}
void bandDrive(){
    Copy c;Engine e(Kind::Cliff,c.ops(),nullptr);
    e.step(frame(1),0,true,false,true);
    e.step(frame(1.5),50,true,false,true);CHECK(c.places==1&&c.teleports==0);               // within 2 m: set
    e.step(frame(30),100,true,false,true);CHECK(c.teleports==1);                            // far: teleport
    c.v.pos={0,0,0};e.step(frame(60),300,true,false,true);CHECK(c.teleports==1&&c.places==3);  // between teleports: set only
    c.v.pos={0,0,0};e.step(frame(60),700,true,false,true);CHECK(c.teleports==2);
}
void notHolding_(){
    Copy c;Engine e(Kind::Cliff,c.ops(),nullptr);
    e.step(frame(1),0,true,false,true);
    // the copy snaps back each tick (it is not held): 3 teleports in 2 s, then released
    double t=100;int guard=0;
    while(e.frozen()&&guard++<40){c.v.pos={0,0,0};e.step(frame(40),t,true,false,true);t+=500;}
    CHECK(!e.frozen()&&c.occupiedOff==1);
    CHECK(e.step(frame(1),t+100,true,false,true).why==Why::RetryWait);                      // waits 5 s
    CHECK(e.step(frame(1),t+NotHoldRetryMs+200,true,false,true).v==Verdict::Freeze);
}
void defeatHold(){
    Copy c;Engine e(Kind::Cliff,c.ops(),nullptr);
    e.step(frame(),0,true,false,true);e.step(frame(),50,true,false,true);
    auto f=frame();f.m.defeated=true;f.m.state=2;f.lifePercent=0;
    auto out=e.step(f,100,true,false,true);
    CHECK(e.defeated()&&out.why==Why::Defeated&&out.v==Verdict::Place);
    CHECK(c.lastGaugeLife==0);                                                              // the gauge shows 0
    CHECK(c.v.life>=1);                                                                     // the copy is never killed here
    int writes=c.writes;f.ageMs=2000;e.step(f,200,true,false,true);CHECK(c.writes==writes);
    f.have=false;e.step(f,5000,true,false,true);CHECK(e.frozen()&&c.v.hidden);              // frames stop: held and hidden
    f=frame();f.m.defeated=true;f.m.state=2;f.lifePercent=0;e.step(f,5050,true,false,true);CHECK(c.v.hidden);   // frames again: the hold keeps it hidden
    CHECK(e.step(f,5100,true,false,false).v==Verdict::Release);                             // the link is lost
}
void refreeze(){
    Copy c;Engine e(Kind::Cliff,c.ops(),nullptr);
    e.step(frame(),0,true,false,true);
    c.v.occupied=false;CHECK(e.step(frame(),1500,true,false,true).v==Verdict::Refreeze&&c.occupiedOn==2);
    c.v.occupied=false;CHECK(e.step(frame(),1600,true,false,true).v==Verdict::Release);    // one a second at the most
}
void releaseShows(){
    Copy c;c.v.phase=0;Engine e(Kind::Higgs,c.ops(),nullptr);
    e.step(frame(),0,true,false,true);
    c.v.hidden=true;                                                                         // Occupied{0} left it hidden (phases 0/1)
    auto f=frame(3,50,100);e.step(f,50,false,false,false);                                  // the link is down: not shared
    CHECK(!e.frozen());
    // leave(): let go without a check
    Copy d;Engine g(Kind::Cliff,d.ops(),nullptr);g.step(frame(),0,true,false,true);g.leave("test");CHECK(!g.frozen()&&d.occupiedOff==1);
}
// The Xbox build: the native calls' pins hold its own bytes (eight pins, five with other bytes) and refuse the pinned bytes there; the
// gauge message's constructor and release take the message in rdx there and in rcx on every other build.
void xboxBuild(){
    const auto& t=pinTable();
    CHECK(t.size()==8&&mod::xboxpins::withXbox(t)==5);
    const std::string why=mod::xboxpins::problems(t);
    if(!why.empty())std::fprintf(stderr,"%s\n",why.c_str());
    CHECK(why.empty());
    CHECK(msgInRdx("xbox")&&!msgInRdx("")&&!msgInRdx("epic"));
}
}
int main(){xboxBuild();freezeAndPlace();higgsNoGauge();higgsPhaseFollow();hiddenFollow_();entryRefused();bandDrive();notHolding_();defeatHold();refreeze();releaseShows();
    if(failures){std::fprintf(stderr,"bossmirror: %u failure(s)\n",failures);return 1;}
    std::puts("bossmirror: the copy is frozen, placed, held, followed and let go as the rules say");return 0;}
