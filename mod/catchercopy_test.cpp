// The story catcher's copy (catchercopy.h) over a fake catcher: it is put to sleep on a fresh frame of the same catcher,
// placed at the owner's (led by its velocity), put to sleep again when the game wakes it, and woken when the visit ends or
// the frames stop. A catcher asleep already, or far from the owner's, is left alone.
#include "catchercopy.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::catchercopy;
namespace {
struct FakeCatcher {
    View v;int sleeps=0,wakes=0,places=0;std::array<double,3> placed{};bool sleepOk=true;
    FakeCatcher(){v.realized=true;v.aiKnown=true;v.aiState=0;v.pos={10,0,0};}
    Ops ops(){
        Ops o;
        o.view=[this]{return v;};
        o.sleep=[this]{if(!sleepOk)return false;++sleeps;v.aiState=2;return true;};
        o.wake=[this]{++wakes;v.aiState=0;return true;};
        o.place=[this](const std::array<double,3>& p,float yaw){++places;placed=p;v.pos=p;v.yaw=yaw;return true;};
        return o;
    }
};
Frame at(double x,double age=50){Frame f;f.have=true;f.pos={x,0,0};f.ageMs=age;return f;}
bool near(double a,double b){return std::fabs(a-b)<1e-6;}
// This game's catcher seen RiseMs before 0: it has risen by the step at 0.
void rise(Copy& k){k.step(at(12),-RiseMs,true);}
// Not put to sleep before it rose: RiseMs after it was first seen, or once it moved RiseMovedM.
void riseRules(){
    {FakeCatcher c;Copy k(c.ops(),nullptr);
        k.step(at(12),0,true);CHECK(!k.asleep()&&c.sleeps==0&&c.places==0);
        k.step(at(12),RiseMs-1,true);CHECK(!k.asleep()&&c.sleeps==0);
        k.step(at(12),RiseMs,true);CHECK(k.asleep()&&c.sleeps==1);}
    {FakeCatcher c;Copy k(c.ops(),nullptr);
        k.step(at(12),0,true);CHECK(!k.asleep());
        c.v.pos[0]+=RiseMovedM*0.9;k.step(at(12),100,true);CHECK(!k.asleep());
        c.v.pos[0]+=RiseMovedM*0.2;k.step(at(12),200,true);CHECK(k.asleep());}
    // Risen once is enough: frames lost and back, it follows again at once.
    {FakeCatcher c;Copy k(c.ops(),nullptr);rise(k);k.step(at(12),0,true);CHECK(k.asleep());
        k.step(at(12,LostMs+1),100,true);CHECK(!k.asleep());
        k.step(at(12),200,true);CHECK(k.asleep());}
}

void followAndLeave(){
    FakeCatcher c;Copy k(c.ops(),nullptr);
    rise(k);k.step(at(12),0,true);
    CHECK(k.asleep()&&c.sleeps==1&&c.places==1&&near(c.placed[0],12));
    // the owner's catcher moves: placed there; still: left alone
    k.step(at(20),100,true);CHECK(c.places==2&&near(c.v.pos[0],20));
    k.step(at(20),200,true);CHECK(c.places==2);
    // led by its velocity for the frame's age (at most LeadMaxMs)
    Frame f=at(30,200);f.vel={10,0,0};k.step(f,300,true);CHECK(near(c.placed[0],32));
    f=at(30,2000);f.vel={10,0,0};k.step(f,400,true);CHECK(near(c.placed[0],35));
    // the game woke it: asleep again
    c.v.aiState=0;k.step(at(30),500,true);CHECK(c.sleeps==2&&k.counters().resleeps==1);
    // the visit ends: woken once
    k.step(at(30),600,false);CHECK(!k.asleep()&&c.wakes==1&&c.v.aiState==0);
    k.step(at(30),700,false);CHECK(c.wakes==1);
}
void framesStop(){
    FakeCatcher c;Copy k(c.ops(),nullptr);
    rise(k);k.step(at(12),0,true);CHECK(k.asleep());
    k.step(at(12,LostMs-1),100,true);CHECK(k.asleep()&&c.wakes==0);
    k.step(at(12,LostMs+1),200,true);CHECK(!k.asleep()&&c.wakes==1&&k.counters().lost==1);
    // no frame at all is the same
    FakeCatcher d;Copy m(d.ops(),nullptr);rise(m);m.step(at(12),0,true);Frame none;m.step(none,100,true);CHECK(!m.asleep()&&d.wakes==1);
}
void startRules(){
    // a stale frame does not start it
    {FakeCatcher c;Copy k(c.ops(),nullptr);k.step(at(12,FreshMs+1),0,true);CHECK(!k.asleep()&&c.sleeps==0&&c.places==0);}
    // the owner's catcher far from this game's: not the same catcher
    {FakeCatcher c;Copy k(c.ops(),nullptr);k.step(at(10+EntryMaxDistM+1),0,true);CHECK(!k.asleep()&&c.sleeps==0&&k.counters().tooFar==1);}
    // asleep already (someone else's): not taken, never woken by this copy
    {FakeCatcher c;c.v.aiState=2;Copy k(c.ops(),nullptr);rise(k);k.step(at(12),0,true);CHECK(!k.asleep()&&c.sleeps==0&&k.counters().notOurs>=1);
     k.leave("test");CHECK(c.wakes==0);}
    // a sleep that fails places nothing
    {FakeCatcher c;c.sleepOk=false;Copy k(c.ops(),nullptr);rise(k);k.step(at(12),0,true);CHECK(!k.asleep()&&c.places==0);}
    // not a visit: nothing
    {FakeCatcher c;Copy k(c.ops(),nullptr);k.step(at(12),0,false);CHECK(c.sleeps==0&&c.places==0);}
}
void leaveAndGone(){
    // leave (the owner's defeat, a hand-off to this game) wakes it
    {FakeCatcher c;Copy k(c.ops(),nullptr);rise(k);k.step(at(12),0,true);k.leave("defeat");CHECK(!k.asleep()&&c.wakes==1);}
    // the game woke it itself before the leave: nothing to wake
    {FakeCatcher c;Copy k(c.ops(),nullptr);rise(k);k.step(at(12),0,true);c.v.aiState=0;k.leave("defeat");CHECK(c.wakes==0&&!k.asleep());}
    // the catcher is gone: forgotten, not woken
    {FakeCatcher c;Copy k(c.ops(),nullptr);rise(k);k.step(at(12),0,true);c.v.realized=false;k.step(at(12),100,true);CHECK(!k.asleep());
     k.leave("x");CHECK(c.wakes==0);}
}
}
void poseKeys(){
    CHECK(poseKey(201,7)==poseKey(201,7)&&poseKey(201,7)!=poseKey(202,7)&&poseKey(201,7)!=poseKey(201,8));
    for(uint64_t o:{0ull,1ull,201ull,~0ull})for(uint64_t c:{0ull,110ull,~0ull}){const uint64_t k=poseKey(o,c);CHECK(k>=1&&k<(uint64_t(1)<<52));}
}
int main(){riseRules();followAndLeave();framesStop();startRules();leaveAndGone();poseKeys();
    if(failures){std::fprintf(stderr,"catchercopy: %u failure(s)\n",failures);return 1;}
    std::puts("catchercopy: the catcher sleeps, follows the owner's and wakes as the rules say");return 0;}
