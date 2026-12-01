#include "bt_authority.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
using namespace mod::bt_authority;
using mod::bt_identity::Kind;
namespace {
int failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"bt authority line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
constexpr uint64_t Key=mod::bt_identity::KeyBit|123;
const mod::authority::Vec3 Place{};
Observation sam(uint64_t id,double x){Observation s;s.player=id;s.place={x,0,0};s.speed=1;return s;}
void settle(Table& t,Kind kind,std::vector<Observation> sams,uint64_t self,uint64_t begin,bool voice=true){
    for(uint64_t n=begin;n<=begin+4000;n+=100){
        if(voice&&t.of(Key))t.heard(Key,t.of(Key),t.find(Key)->epoch,n);
        t.decide(Key,kind,Place,sams,self,n);
    }
}
}
int main(){
    auto a=sam(10,5),b=sam(20,10);a.speed=0;a.breathHeld=true;
    CHECK(interest(Kind::Gazer,Place,a)==0);a.odradekScanning=true;CHECK(interest(Kind::Gazer,Place,a)==0);
    a.breathHeld=false;CHECK(interest(Kind::Gazer,Place,a)>0);a.crouched=true;a.place={7,0,0};CHECK(interest(Kind::Gazer,Place,a)==0);
    a=sam(10,15);a.crouched=true;CHECK(interest(Kind::Gazer,Place,a)==0);
    a.inVehicle=true;CHECK(interest(Kind::Gazer,Place,a)>0);
    a.able=false;CHECK(interest(Kind::Gazer,Place,a)==0);a.able=true;a.caught=true;CHECK(interest(Kind::Gazer,Place,a)==0);
    a.caught=false;a.speed=std::numeric_limits<double>::quiet_NaN();CHECK(interest(Kind::Gazer,Place,a)==0);
    a=sam(10,8);a.speed=0;b=sam(20,40);b.inVehicle=true;
    CHECK(interest(Kind::Gazer,Place,a)>interest(Kind::Gazer,Place,b));   // nearest audible, even if farther one is louder
    b=sam(20,10);
    a=sam(10,1);a.speed=0;a.breathHeld=true;
    Table t;CHECK(t.track(Key,10,0));settle(t,Kind::Gazer,{a,b},20,100);CHECK(t.of(Key)==20);   // farther noisy Sam
    // Equal noise, distance selects the nearer; reorder does not change the result. Hold and minimum keep prevent thrash.
    a=sam(10,5);b=sam(20,19);Table hold;hold.track(Key,20,0);
    hold.decide(Key,Kind::Gazer,Place,{b,a},10,100);CHECK(hold.of(Key)==20);
    hold.decide(Key,Kind::Gazer,Place,{a,b},10,1599);CHECK(hold.of(Key)==20);
    hold.decide(Key,Kind::Gazer,Place,{b,a},10,1600);CHECK(hold.of(Key)==10);
    a.place={19,0,0};b.place={5,0,0};hold.decide(Key,Kind::Gazer,Place,{a,b},20,1700);
    hold.decide(Key,Kind::Gazer,Place,{a,b},20,3200);CHECK(hold.of(Key)==10);
    hold.decide(Key,Kind::Gazer,Place,{a,b},20,4100);CHECK(hold.of(Key)==20);
    a.speed=b.speed=0;a.breathHeld=b.breathHeld=true;settle(hold,Kind::Gazer,{a,b},10,10000,true);CHECK(hold.of(Key)==20);   // nobody disturbs it: kept while its holder speaks
    settle(hold,Kind::Gazer,{a,b},10,20000,false);CHECK(hold.of(Key)==10);   // its holder went silent: the nearest other able Sam's
    Table none;none.track(Key,0,0);none.decide(Key,Kind::Gazer,Place,{a,b},10,100);CHECK(none.of(Key)==0);   // the nearer Sam's game claims an unheld one
    none.decide(Key,Kind::Gazer,Place,{a,b},20,100);CHECK(none.of(Key)==20);
    {auto down=b;down.able=false;Table un;un.track(Key,0,0);un.decide(Key,Kind::Gazer,Place,{a,down},20,100);CHECK(un.of(Key)==0);un.decide(Key,Kind::Gazer,Place,{a,down},10,100);CHECK(un.of(Key)==10);}
    // One committed victim pins even an unable/caught Sam through telemetry loss and a newer foreign claim.
    Table grab;grab.track(Key,10,0);a=sam(10,30);a.caught=true;a.able=false;b=sam(20,1);
    settle(grab,Kind::Hunter,{a,b},20,100);CHECK(grab.of(Key)==10);
    grab.heard(Key,20,50,5000);CHECK(grab.of(Key)==10);
    settle(grab,Kind::Hunter,{b},20,6000,false);CHECK(grab.of(Key)==10);
    grab.releaseGrab(Key);settle(grab,Kind::Hunter,{b},20,11000,false);CHECK(grab.of(Key)==20);
    // A hematic hit uses the ordinary threat cap/decay/short hold; no noisy target is required for a recent hitter.
    Table hit;hit.track(Key,10,0);a=sam(10,12);b=sam(20,15);a.speed=b.speed=0;a.breathHeld=b.breathHeld=true;
    hit.threat(Key,20,4,100);settle(hit,Kind::Gazer,{a,b},20,100);CHECK(hit.of(Key)==20);
    Table quick;quick.track(Key,10,0);a=sam(10,5);b=sam(20,25);quick.threat(Key,20,4,100);
    quick.decide(Key,Kind::Hunter,Place,{a,b},20,100);CHECK(quick.of(Key)==10);
    quick.decide(Key,Kind::Hunter,Place,{a,b},20,399);CHECK(quick.of(Key)==10);
    quick.decide(Key,Kind::Hunter,Place,{a,b},20,400);CHECK(quick.of(Key)==20);
    Table margin;margin.track(Key,10,0);a=sam(10,5);b=sam(20,4);settle(margin,Kind::Hunter,{a,b},20,100);CHECK(margin.of(Key)==10);
    // Three peers: lose the initial claim, duplicate/reorder old ones, then hear a repeated current claim.
    Table peers[3];for(auto& p:peers)p.track(Key,10,0);
    a=sam(10,19);b=sam(20,1);auto c=sam(30,18);
    settle(peers[1],Kind::Gazer,{c,a,b},20,100);CHECK(peers[1].of(Key)==20);
    auto epoch=peers[1].find(Key)->epoch;
    for(auto& p:peers){p.heard(Key,20,epoch,5000);p.heard(Key,20,epoch,5100);p.heard(Key,10,0,5200);CHECK(p.of(Key)==20);}
    a.place={1,0,0};peers[0].decide(Key,Kind::Gazer,Place,{a,c},10,9000);CHECK(peers[0].of(Key)==10);   // stale owner gone
    auto next=peers[0].find(Key)->epoch;
    for(auto& p:peers){p.heard(Key,10,next,9100);p.heard(Key,20,epoch,9200);CHECK(p.of(Key)==10);}
    // Same-epoch competing first claims converge on the lowest player id, including reordered announcements.
    Table tie;tie.track(Key,0,0);tie.heard(Key,30,1,1);tie.heard(Key,20,1,2);tie.heard(Key,30,1,3);CHECK(tie.of(Key)==20);
    auto saved=tie.of(Key);tie.decide(Key,Kind::Gazer,Place,{a,a},10,50000);CHECK(tie.of(Key)==saved);
    std::printf("bt authority: %s\n",failures?"FAILED":"passed");return failures?1:0;
}
