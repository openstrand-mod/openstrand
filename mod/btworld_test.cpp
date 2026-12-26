// The world's gazers under the authority and puppets scheme (btworld.h), without a game: their keys, which gazers a game follows, a
// Sam's observation, what a game wakes when it stops, the life a hit took, and two games sharing a gazer through the shared table.
#include "btworld.h"
#include "trapsteer.h"
#include "enemyanim.h"
#include "../core/core.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::btworld;
namespace au=mod::authority;namespace ts=mod::trapsteer;namespace bc=ds::broadcast;namespace ba=mod::bt_authority;namespace wm=mod::worldmules;
namespace {
std::array<uint8_t,16> uuidOf(uint64_t n){std::array<uint8_t,16> u{};for(size_t i=0;i<16;++i)u[i]=uint8_t((n*0x9e3779b97f4a7c15ULL>>(i%8*8))^(i*37+n));return u;}
Look gazerAt(uint64_t n,double x,double y,double z=0,uint32_t lod=2,float life=100,bool entity=true){Look l;l.g.address=0x10000+n*0x1000;l.g.uuid=uuidOf(n);l.g.life=life;l.g.lod=lod;l.at={x,y,z};l.entity=entity;return l;}

void keys(){
    std::set<uint64_t> seen;
    for(uint64_t n=1;n<=5000;++n){const auto k=gazerKey(uuidOf(n));
        CHECK(ts::isBtKey(k)&&!ts::isTrapKey(k)&&!ts::isWorldKey(k)&&k<=bc::SteerKeyMax&&k<=mod::enemyanim::KeyMax&&(k&au::EpochMask)==0&&mod::bt_identity::validKey(k));
        seen.insert(k);}
    CHECK(seen.size()==5000);
    CHECK(gazerKey({})==0);
    const auto k=gazerKey(uuidOf(9));
    for(unsigned e:{0u,1u,127u,255u}){const auto w=au::withEpoch(k,uint8_t(e));
        CHECK(au::bare(w)==k&&au::epochOf(w)==e&&ts::isBtKey(w)&&w<=bc::SteerKeyMax);
        bc::SteerPose p;p.key=w;p.position={1,2,3};CHECK(bc::detail::steerPoseValid(p));
        mod::enemyanim::Sample s;s.key=w;s.at={1,2,3};s.records=0;   // a gazer without an animation manager: place and heading only
        const auto bytes=mod::enemyanim::encode({s});const auto back=mod::enemyanim::decode(bytes.data(),bytes.size());
        CHECK(back&&back->size()==1&&(*back)[0].key==w&&(*back)[0].records==0);}
}
void selecting(){
    const std::optional<Vec3> porter=Vec3{0,0,0};const std::optional<double> near=100.0;
    std::vector<Look> ls{gazerAt(1,10,0),gazerAt(2,60,0),gazerAt(3,70,0),gazerAt(4,20,0,0,0),gazerAt(5,30,0,0,2,100,false),gazerAt(6,25,0,0,2,0)};
    auto p=select(ls,porter,{},true,true,near);
    CHECK(p.size()==2&&p[0].index==0&&p[1].index==1);            // 10 m and 60 m; 70 m beyond TrackM; not realized; no entity; destroyed
    ls.push_back(gazerAt(7,75,0));
    CHECK(select(ls,porter,{},true,true,near).size()==2);
    CHECK(select(ls,porter,{gazerKey(ls[6].g.uuid)},true,true,near).size()==3);   // followed already: kept to 80 m
    ls[6].at={81,0,0};CHECK(select(ls,porter,{gazerKey(ls[6].g.uuid)},true,true,near).size()==2);
    // The same locator twice: neither; a null locator: none.
    auto dup=ls;dup.push_back(gazerAt(1,5,0));CHECK(select(dup,porter,{},true,true,near).size()==1);
    ls.push_back(Look{});ls.back().g.life=100;ls.back().g.lod=2;ls.back().entity=true;CHECK(select(ls,porter,{},true,true,near).size()==2);
    // Option off, no BT area, no porter, alone, or the nearest other player beyond 250 m (280 while followed): nothing.
    CHECK(select(ls,porter,{},false,true,near).empty());
    CHECK(select(ls,porter,{},true,false,near).empty());
    CHECK(select(ls,std::nullopt,{},true,true,near).empty());
    CHECK(select(ls,porter,{},true,true,std::nullopt).empty());
    CHECK(select(ls,porter,{},true,true,251.0).empty());
    CHECK(select(ls,porter,{gazerKey(ls[0].g.uuid)},true,true,270.0).size()==2&&select(ls,porter,{gazerKey(ls[0].g.uuid)},true,true,281.0).empty());
    // At most MembersMax, the nearest first.
    std::vector<Look> many;for(uint64_t n=1;n<=MembersMax+8;++n)many.push_back(gazerAt(n,double(n),0));
    const auto m=select(many,porter,{},true,true,near);CHECK(m.size()==MembersMax&&m[0].index==0&&m[MembersMax-1].index==MembersMax-1);
}
void churn(){   // the cap: one already followed is not pushed out by one a few metres nearer
    std::vector<Look> ls;
    for(size_t i=0;i<MembersMax+1;++i){Look l;l.g.address=0x1000+i;l.g.uuid[0]=uint8_t(i+1);l.g.uuid[5]=uint8_t(7*i+3);l.g.life=100;l.g.lod=LodRealized;l.entity=true;l.at={double(i<MembersMax?20+i*0.1:30),0,0};ls.push_back(l);}
    const uint64_t last=gazerKey(ls.back().g.uuid);
    const auto has=[&](const std::vector<Pick>& v){for(const auto& p:v)if(p.key==last)return true;return false;};
    CHECK(!has(select(ls,Vec3{0,0,0},{},true,true,50.0,{},1)));
    CHECK(has(select(ls,Vec3{0,0,0},{last},true,true,50.0,{},1)));
}
void remote(){
    const std::optional<Vec3> porter=Vec3{0,0,0};const std::optional<double> near=100.0;
    std::vector<Look> ls{gazerAt(1,300,0,0,0,100,false),gazerAt(2,10,0),gazerAt(3,300,0,0,2,0)};
    wm::Heard h;h.key=gazerKey(ls[0].g.uuid);h.player=7;h.epoch=3;h.at={20,0,0};
    auto p=select(ls,porter,{},true,true,near,{h},5);
    CHECK(p.size()==2&&p[0].index==1&&!p[0].remote&&p[1].index==0&&p[1].remote&&p[1].player==7&&p[1].epoch==3);   // its own copy far and unrealized: followed for the said place
    h.player=5;CHECK(select(ls,porter,{},true,true,near,{h},5).size()==1);            // said by this game itself: not remote
    h.player=7;h.at={90,0,0};CHECK(select(ls,porter,{},true,true,near,{h},5).size()==1);   // said far
    h.at={70,0,0};CHECK(select(ls,porter,{},true,true,near,{h},5).size()==1&&select(ls,porter,{h.key},true,true,near,{h},5).size()==2);
    wm::Heard d;d.key=gazerKey(ls[2].g.uuid);d.player=7;d.at={20,0,0};CHECK(select(ls,porter,{},true,true,near,{d},5).size()==1);   // destroyed here: left to the dead events
    CHECK(select(ls,porter,{},true,false,near,{h},5).empty());
}
void speeds(){
    Speeds s;
    s.note(1,{0,0,0},1000);CHECK(s.of(1,1000)==0);
    s.note(1,{1,0,0},1100);CHECK(s.of(1,1100)==0);                       // under SampleMs: not a sample
    s.note(1,{3,0,0},1200);CHECK(std::fabs(s.of(1,1200)-15)<1e-9);       // 3 m in 0.2 s
    CHECK(s.of(1,1200+StaleMs)>0&&s.of(1,1201+StaleMs)==0);              // dropped after StaleMs
    s.note(1,{4,0,0},2000);CHECK(s.of(1,2000)>0&&s.of(1,2000)<=SpeedMax);
    s.note(1,{500,0,0},2200);CHECK(s.of(1,2200)==0);                     // a teleport is not speed
    s.note(1,{500,0,200},2500);CHECK(s.of(1,2500)==0);                   // the vertical axis does not count
    s.note(1,{540,0,0},2700);CHECK(s.of(1,2700)==SpeedMax-0||s.of(1,2700)>=SpeedMax-1e-9);   // 40 m in 0.2 s: capped
    s.forget(1);CHECK(s.of(1,2700)==0);
    CHECK(observationOf(2,{1,2,3},5,0,true).player==2);
    const auto o=observationOf(2,{1,2,3},500,ds::Crouch|ds::Vehicle|ds::Caught,false);
    CHECK(o.crouched&&o.inVehicle&&!o.caught&&!o.able&&o.speed==SpeedMax&&!o.breathHeld&&!o.odradekScanning);
    CHECK(observationOf(2,{0,0,0},0,ds::Sprint,true).able&&!observationOf(2,{0,0,0},0,ds::Caught,true).able&&!observationOf(2,{0,0,0},0,ds::Caught,true).caught);
    // The observation feeds bt_authority: a Sam running 30 m away is heard (20 m per m/s capped at 80), one standing 30 m away is not.
    CHECK(ba::interest(mod::bt_identity::Kind::Gazer,{0,0,0},observationOf(1,{30,0,0},4,0,true))>0);
    CHECK(ba::interest(mod::bt_identity::Kind::Gazer,{0,0,0},observationOf(1,{30,0,0},0,0,true))==0);
    CHECK(ba::interest(mod::bt_identity::Kind::Gazer,{0,0,0},observationOf(1,{10,0,0},0,ds::Crouch,true))==0&&ba::interest(mod::bt_identity::Kind::Gazer,{0,0,0},observationOf(1,{5,0,0},0,ds::Crouch,true))>0);
    // Whoever holds his breath and stands is not there for it, two steps away even; his steps are heard all the same.
    CHECK(ba::interest(mod::bt_identity::Kind::Gazer,{0,0,0},observationOf(1,{2,0,0},0,ds::Quiet,true))==0&&ba::interest(mod::bt_identity::Kind::Gazer,{0,0,0},observationOf(1,{2,0,0},1,ds::Quiet,true))>0);
}
void releasing(){
    std::vector<Look> ls{gazerAt(1,10,0),gazerAt(2,20,0)};
    std::vector<wm::Kept> kept;
    for(uint64_t n:{1,2,3}){wm::Kept k;k.key=gazerKey(uuidOf(n));k.address=0x10000+n*0x1000;k.id=0;k.uuid=uuidOf(n);k.slept=n!=2;kept.push_back(k);}
    const std::set<uint64_t> tracked{gazerKey(uuidOf(1))};
    auto r=release(kept,tracked,ls,true,false);
    CHECK(r.wake.empty()&&r.forget.size()==2&&r.keep.empty());   // 2 never slept, 3 gone with the world: dropped without a call
    kept[0].slept=true;r=release(kept,{},ls,true,false);
    CHECK(r.wake.size()==1&&r.wake[0]==gazerKey(uuidOf(1))&&r.forget.size()==2);   // 1 slept and is still there: woken
    r=release(kept,{},std::vector<Look>{},false,false);CHECK(r.wake.empty()&&r.keep.size()==2);     // the look cannot say: slept ones are kept, never forgotten
    ls[0].g.address+=8;r=release(kept,{},ls,true,true);CHECK(r.wake.empty());       // another actor with that locator now: nothing is woken
    r=release(kept,tracked,ls,true,true);CHECK(r.forget.size()+r.wake.size()+r.keep.size()==3);   // all: the option went off
}
void hits(){
    CHECK(drop(100,100)==0&&drop(100,99.8f)==0&&drop(100,60)==40&&drop(60,100)==0&&drop(100,0)==100);
    CHECK(drop(NAN,1)==0&&drop(1,NAN)==0);
    CHECK(lowered(100,40)==60&&lowered(30,40)==0&&lowered(30,0)==30&&lowered(30,-5)==30);
}
// Two games, one gazer: the table is the MULEs' (shared), the facade decides on what each Sam makes of the gazer.
void twoGames(){
    const uint64_t key=gazerKey(uuidOf(1));const au::Vec3 at{0,0,0};
    au::Table t1,t2;ba::Table b1(t1),b2(t2);
    CHECK(b1.track(key,0,1000)&&b2.track(key,0,1000));CHECK(t1.find(key)&&b1.find(key)==t1.find(key));
    auto sams=[&](double d1,double speed1,uint16_t f1,double d2,double speed2,uint16_t f2){
        return std::vector<ba::Observation>{observationOf(1,{d1,0,0},speed1,f1,true),observationOf(2,{d2,0,0},speed2,f2,true)};};
    // Sam 1 walks 20 m away, Sam 2 stands 15 m away unheard: only the walker is audible, so game 1 takes the gazer.
    const auto w1=b1.decide(key,mod::bt_identity::Kind::Gazer,at,sams(20,1.5,0,30,0,0),1,1000);
    const auto w2=b2.decide(key,mod::bt_identity::Kind::Gazer,at,sams(20,1.5,0,30,0,0),2,1000);
    CHECK(w1!=au::Why::None&&w2==au::Why::None&&t1.of(key)==1&&t2.of(key)==0);
    // Game 2 hears game 1's STEER pose (key with the epoch) and adopts it; the pose goes through the shared Mirror from game 1 only.
    ts::Mirror mi;mi.member(key,t2.of(key)?t2.of(key):1);
    b2.heard(key,1,au::epochOf(au::withEpoch(key,t1.find(key)->epoch)),1100);
    CHECK(t2.of(key)==1);
    // Nobody audible: the authority stays (all silent: retain).
    CHECK(b1.decide(key,mod::bt_identity::Kind::Gazer,at,sams(70,0,0,70,0,0),1,3000)==au::Why::None&&t1.of(key)==1);
    // A caught Sam is not stalked, and no gazer is pinned to him: the other Sam's game takes it when he is the one it hears.
    auto cs=sams(20,1.5,0,10,2,ds::Caught);
    b1.decide(key,mod::bt_identity::Kind::Gazer,at,cs,1,4000);
    CHECK(!b1.grabbed(key));
}
}
int main(){keys();selecting();remote();churn();speeds();releasing();hits();twoGames();if(failures)return 1;std::puts("world gazers: their keys, the gazers a game follows, a Sam's observation, what a game wakes when it stops, the hits, two games sharing one gazer");}
