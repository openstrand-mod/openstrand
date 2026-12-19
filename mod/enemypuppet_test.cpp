// The enemy puppet engine (enemypuppet.h) over fake copies: freeze, place, lease, cutscene hold, far placement and the fleet's slot book.
#include "enemypuppet.h"
#include <cstdio>
#include <map>
#include "../common/test_support.h"
using namespace mod::enemypuppet;
namespace {
struct PuppetGame {
    View v;int posts=0,unposts=0,reqs=0,teleports=0,sets=0,hides=0,sleeps=0,weaponWrites=0,fars=0;bool takes=true,handlerHides=false;Vec3 placed{};
    Ops ops(){
        Ops o;
        o.view=[this]{return v;};
        o.postOccupied=[this](bool on){if(on){++posts;if(takes)v.occupied=true;if(takes)v.weapon=1;}else{++unposts;v.occupied=false;if(handlerHides){v.hidden=true;v.asleep=true;}}return true;};
        o.postRequired=[this](bool){++reqs;return true;};
        o.place=[this](const Vec3& at,float yaw,bool tp){tp?++teleports:++sets;v.pos=at;v.yaw=yaw;placed=at;return true;};
        o.setHidden=[this](bool h){if(h){++hides;}v.hidden=h;return true;};
        o.setAsleep=[this](bool a){if(a){++sleeps;}v.asleep=a;return true;};
        o.writeWeapon=[this](uint8_t w){++weaponWrites;v.weapon=w;return true;};
        o.farPlace=[this](const Vec3& at,float){++fars;v.pos=at;return true;};
        return o;
    }
};
Frame frame(Vec3 at,double age=100){Frame f;f.have=true;f.ageMs=age;f.pos=at;return f;}
Env env(double now){Env e;e.now=now;e.distM=30;return e;}
PuppetGame copy(){PuppetGame f;f.v.realized=true;f.v.pos={100,200,10};return f;}
void freezeAndRelease(){
    PuppetGame c=copy();Puppet p(c.ops(),nullptr,"m");
    auto o=p.step(frame({100,200,10}),env(0));
    CHECK(o.act==Act::Froze&&p.frozen()&&c.posts==1&&c.v.occupied);
    // Beyond 2 m a teleport, within a set, at most one teleport in 500 ms.
    o=p.step(frame({110,200,10}),env(100));CHECK(o.act==Act::Placed&&c.teleports==1);
    o=p.step(frame({113,200,10}),env(200));CHECK(c.teleports==1&&c.sets==1);          // 3 m inside the gap: the transform is set, no teleport
    o=p.step(frame({120,200,10}),env(700));CHECK(c.teleports==2);
    o=p.step(frame({120,201,10}),env(800));CHECK(c.sets==2&&c.teleports==2);           // 1 m: the transform is set
    // Silence releases: Occupied{0}, and Required{0} because bit 13 was clear before.
    o=p.step(frame({113,201,10},SilenceNearMs+10),env(900));
    CHECK(o.lease==Lease::ReleaseSilence&&!p.frozen()&&c.unposts==1&&c.reqs==1);
    CHECK(c.weaponWrites==1&&c.v.weapon==0);                                           // the weapon flag we set is put back
}
void unhide(){
    PuppetGame c=copy();c.handlerHides=true;Puppet p(c.ops(),nullptr);p.step(frame({100,200,10}),env(0));
    p.step(frame({100,200,10},SilenceNearMs+10),env(1));
    CHECK(!c.v.hidden&&!c.v.asleep);                                                  // the cutscene hold of Occupied{0} is undone
    PuppetGame d=copy();d.handlerHides=true;Puppet q(d.ops(),nullptr);q.step(frame({100,200,10}),env(0));
    Frame f=frame({100,200,10},SilenceNearMs+10);f.dead=true;q.step(f,env(1));
    CHECK(d.v.hidden&&d.v.asleep);                                                    // a dead authority's copy stays hidden
}
void bit13(){
    PuppetGame c=copy();c.v.required=true;Puppet p(c.ops(),nullptr);
    p.step(frame({100,200,10}),env(0));
    p.step(frame({100,200,10},5000),env(1));
    CHECK(c.unposts==1&&c.reqs==0);                                                    // a bit 13 the game set stays
}
void refusals(){
    {PuppetGame c=copy();c.v.occupied=true;Puppet p(c.ops(),nullptr);auto o=p.step(frame({100,200,10}),env(0));
     CHECK(o.refusal==Refusal::HeldHere&&c.posts==0&&!p.frozen());}                    // a sequence of the game holds it
    {PuppetGame c=copy();c.v.hidden=true;Puppet p(c.ops(),nullptr);CHECK(p.step(frame({100,200,10}),env(0)).refusal==Refusal::HiddenOrAsleep&&c.posts==0);}
    {PuppetGame c=copy();c.v.dead=true;Puppet p(c.ops(),nullptr);CHECK(p.step(frame({100,200,10}),env(0)).refusal==Refusal::Dead&&c.posts==0);}
    {PuppetGame c=copy();Puppet p(c.ops(),nullptr);Env e=env(0);e.mine=true;CHECK(p.step(frame({100,200,10}),e).refusal==Refusal::Mine&&c.posts==0);}
    {PuppetGame c=copy();Puppet p(c.ops(),nullptr);Env e=env(0);e.hold=true;CHECK(p.step(frame({100,200,10}),e).refusal==Refusal::Cutscene&&c.posts==0);}
    {PuppetGame c=copy();c.takes=false;Puppet p(c.ops(),nullptr);auto o=p.step(frame({100,200,10}),env(0));
     CHECK(!p.frozen()&&c.posts==1&&o.act==Act::None&&p.counters().failed==1);}        // no handler: not treated as frozen
}
void taken(){
    PuppetGame c=copy();Puppet p(c.ops(),nullptr);p.step(frame({100,200,10}),env(0));
    c.v.occupied=false;                                                                // a game sequence ended our hold and took the copy
    auto o=p.step(frame({100,200,10}),env(100));
    CHECK(o.act==Act::Forgot&&!p.frozen()&&c.unposts==0&&c.reqs==0);                   // nothing posted: Occupied{0} would end its hold
}
void cutscene(){
    PuppetGame c=copy();Puppet p(c.ops(),nullptr);p.step(frame({100,200,10}),env(0));
    Env e=env(100);e.hold=true;
    auto o=p.step(frame({150,200,10}),e);CHECK(o.act==Act::Held&&c.teleports==0&&c.unposts==0&&p.frozen());
    o=p.step(frame({150,200,10},9000),e);CHECK(o.act==Act::Held&&p.frozen()&&c.unposts==0);   // silence does not release inside a cutscene
}
void dead(){
    PuppetGame c=copy();Puppet p(c.ops(),nullptr);p.step(frame({100,200,10}),env(0));
    Frame f=frame({100,200,10},SilenceNearMs+10);f.dead=true;
    p.step(f,env(1));CHECK(c.hides==1&&c.sleeps==1);                                   // the authority's copy is dead: ours is not given back alive
    PuppetGame d=copy();Puppet q(d.ops(),nullptr);q.step(frame({100,200,10}),env(0));q.step(frame({100,200,10},SilenceNearMs+10),env(1));CHECK(d.hides==0);
}
void notHolding(){
    PuppetGame c=copy();Puppet p(c.ops(),nullptr);p.step(frame({100,200,10}),env(0));
    // The copy never takes the place (the game moves it back): after three teleports in 2 s it is given back and left alone for the retry window.
    c.ops();Ops o=c.ops();o.place=[&c](const Vec3&,float,bool tp){tp?++c.teleports:++c.sets;return true;};p.bind(o);
    double t=100;for(int i=0;i<8&&p.frozen();++i,t+=500)p.step(frame({150,200,10}),env(t));
    CHECK(!p.frozen()&&c.teleports==3);
    auto r=p.step(frame({150,200,10}),env(t+1000));CHECK(r.refusal==Refusal::RetryWait);
}
void far(){
    PuppetGame c=copy();c.v.realized=false;Puppet p(c.ops(),nullptr);
    Frame f=frame({500,500,5});
    auto o=p.step(f,env(0));CHECK(o.act==Act::FarPlaced&&c.fars==1&&c.posts==0);
    o=p.step(f,env(100));CHECK(c.fars==1);                                             // 500 ms apart
    o=p.step(frame({600,500,5}),env(600));CHECK(c.fars==2);
    o=p.step(frame({500,500,5},FarRestoreSilenceMs+1),env(700));CHECK(o.act==Act::FarRestored&&c.v.pos[0]==100);   // the first original place goes back
    PuppetGame d=copy();d.v.realized=false;Puppet q(d.ops(),nullptr);Env e=env(0);e.hold=true;q.step(f,e);CHECK(d.fars==0);   // never in a cutscene
}
void fleet(){
    std::map<uint64_t,PuppetGame> fk;
    for(uint64_t k=1;k<=4;++k){fk[k]=copy();}
    Fleet fl([&](uint64_t k)->std::optional<Ops>{auto it=fk.find(k);if(it==fk.end())return std::nullopt;return it->second.ops();},nullptr);
    std::vector<Member> ms;
    for(uint64_t k=1;k<=4;++k){Member m;m.key=k;m.frame=frame({100,200,10});m.distM=10.0*double(k);ms.push_back(m);}
    FleetEnv fe;fe.now=0;fe.cap=2;
    fl.tick(ms,fe);
    CHECK(fl.frozen()==2&&fl.frozen(1)&&fl.frozen(2)&&!fl.frozen(3)&&fk[3].posts==0);   // the nearest two
    ms[0].mine=true;fe.now=100;fl.tick(ms,fe);                                         // this game takes member 1: given back, member 3 takes its slot
    CHECK(!fl.frozen(1)&&fk[1].unposts==1&&fl.frozen(2)&&fl.frozen(3));
    fe.now=200;fe.cutscene=true;fl.tick(ms,fe);CHECK(fl.lastHold()==1&&fk[2].unposts==0&&fk[3].unposts==0);
    fe.now=300;fe.cutscene=false;fl.tick(ms,fe);CHECK(fl.lastHold()==1);              // still held 2 s after
    fe.now=2300;fl.tick(ms,fe);CHECK(fl.lastHold()==2&&fl.frozen()==2);
    // a member that is gone: forgotten, nothing posted
    ms.erase(ms.begin()+1);fe.now=2400;fl.tick(ms,fe);CHECK(!fl.frozen(2)&&fk[2].unposts==1);   // no longer followed but readable: given back
    fl.releaseAll(2500,"test");CHECK(fl.frozen()==0&&fk[3].unposts==1);
}
}
// The native pins in both builds: each build's own bytes at the same (mapped) places pass, the other build's do not; the four
// calls the Xbox app compiles otherwise carry its bytes.
void pins(){
    const auto& t=mod::enemypuppet::nativePins();
    static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};
    static const mod::image::Map xmap{"xbox","00",runs,1};
    const uint64_t B=0x140000000;
    auto fill=[&](std::map<uint64_t,uint8_t>& m,bool xbox){for(const auto& p:t){const auto& b=xbox&&!p.builds.empty()?p.builds[0].bytes:p.bytes;
        for(size_t i=0;i<b.size();++i)m[B+p.rva+i]=b[i]<0?uint8_t(0x11):uint8_t(b[i]);}};
    std::map<uint64_t,uint8_t> pm,xm;fill(pm,false);fill(xm,true);
    auto sampler=[&](std::map<uint64_t,uint8_t>& m,mod::image::Base base){
        mod::discovery::Sampler s([&m](uint64_t a,void* out,size_t n){
            for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},base);
        s.sections={{B+0x2000000,0x1000000,true}};return s;};
    size_t xboxOwn=0;for(const auto& p:t)if(!p.builds.empty()&&std::string(p.builds[0].build)=="xbox")++xboxOwn;
    CHECK(t.size()==9&&xboxOwn==4);
    CHECK(mod::codepins::check(sampler(pm,mod::image::Base(B)),t).empty());
    CHECK(mod::codepins::check(sampler(xm,mod::image::Base(B,&xmap)),t).empty());
    CHECK(!mod::codepins::check(sampler(pm,mod::image::Base(B,&xmap)),t).empty());
    CHECK(!mod::codepins::check(sampler(xm,mod::image::Base(B)),t).empty());
}
int main(){pins();freezeAndRelease();unhide();bit13();refusals();taken();cutscene();dead();notHolding();far();fleet();
    if(!failures)std::puts("enemy puppet tests passed");
    return failures?1:0;}
