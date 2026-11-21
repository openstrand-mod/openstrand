#include "groupvoidouts.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <limits>
using namespace mod::groupvoidouts;
using mod::voidout::Crater;
using mod::voidout::Table;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"groupvoidouts oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static Crater crater(uint32_t id,double x=10,uint32_t area=3){Crater k;k.id=id;k.position={x,20,30};k.radius=75;k.yaw=0.7f;k.area=area;return k;}
static mod::groupevents::Answer answer(const std::vector<mod::groupevents::Event>& events={},bool on=true){
    mod::groupevents::Answer a;a.read=true;a.on=on;a.events=events;return a;
}
int main(){
    // A locally pending crater is already present even before the game moves it to the active list.
    {uint64_t manager=0x200000,list=0x300000;unsigned char row[0x60]{};auto pending=crater(7);
     std::memcpy(row+0x18,pending.position.data(),24);std::memcpy(row+0x30,&pending.radius,4);
     std::memcpy(row+0x48,&pending.id,4);std::memcpy(row+0x50,&pending.area,4);
     mod::discovery::Sampler sampler([&](uint64_t at,void* out,size_t n){
         uint64_t value=0;if(at==0x100000+0x7bee060)value=manager;
         else if(at==manager+0x280||at==manager+0x288)value=0;
         else if(at==manager+0x290)value=1;
         else if(at==manager+0x298)value=list;
         else if(at==manager+0x2a8)value=7;
         else if(at==list&&n==sizeof row){std::memcpy(out,row,n);return true;}else return false;
         std::memcpy(out,&value,n);return true;},0x100000);
     auto active=mod::voidout::read(sampler,sampler.base);CHECK(active.readable&&active.craters.empty());
     auto both=mod::voidout::read(sampler,sampler.base,true);CHECK(both.readable&&both.craters.size()==1&&both.craters[0].id==7);}
    auto k=crater(1);k.disabled=true;auto event=mod::groupvoidouts::encode(k);event.name="Ann";
    auto decoded=decode(event);CHECK(decoded&&decoded->position==k.position&&decoded->area==3&&decoded->radius==75&&decoded->disabled&&std::fabs(decoded->yaw-.7f)<.001);
    CHECK(mod::groupvoidouts::encode(crater(99)).key==mod::groupvoidouts::encode(crater(1)).key&&mod::groupvoidouts::encode(crater(1,11)).key!=event.key);
    // Serialization is the courier's actual JSON, including geometry. The server owns name and age.
    auto wire=mod::groupevents::body(event);
    auto parsed=mod::groupevents::parse("{\"format\":1,\"version\":\"e-1\",\"events\":["+wire.substr(0,wire.size()-1)+",\"name\":\"Ann\",\"age\":3}]}");
    CHECK(parsed.read&&parsed.events.size()==1&&decode(parsed.events[0])&&parsed.events[0].name=="Ann"&&parsed.events[0].age==3);
    for(int n=0;n<9;++n){auto bad=event;
        switch(n){case 0:bad.key=-1;break;case 1:bad.value=2;break;case 2:bad.data[0]=0;break;case 3:bad.data[0]=1000;break;
        case 4:bad.place[0]=100000;break;case 5:bad.data[1]=4;break;case 6:bad.data[2]=65535;break;
        case 7:bad.data[2]=3.5;break;case 8:bad.data[0]=std::numeric_limits<double>::quiet_NaN();break;}
        CHECK(!decode(bad));}
    const std::array<double,3> here={0,20,30};
    unsigned calls=0;uint32_t next=0;bool refuse=false;
    auto add=[&](const Crater& c){++calls;CHECK(c.radius==75);return refuse?0u:++next;};
    Table empty;empty.readable=true;
    // No sharing before the server's rule is known, or when it is off.
    {Group g;g.hear({answer({event},false)},0);CHECK(g.step(empty,1,3,here,0,add).added==0&&calls==0);}
    {Group g;g.step(empty,1,3,here,0,add);auto t=empty;t.counter=1;t.craters={crater(1)};
     CHECK(g.step(t,1,3,here,1,add).say.empty());g.hear({answer()},2);CHECK(g.step(t,1,3,here,2,add).say.size()==1);}
    // New local craters once, no historical crater on startup or load.
    {Group g;g.hear({answer()},0);auto t=empty;t.counter=2;t.craters={crater(1),crater(2,100)};
     CHECK(g.step(t,1,3,here,0,add).say.empty());t.counter=3;t.craters.push_back(crater(3,200));
     CHECK(g.step(t,1,3,here,1,add).say.size()==1);CHECK(g.step(t,1,3,here,2,add).say.empty());
     t.counter=1;t.craters={crater(1)};CHECK(g.step(t,1,3,here,3,add).say.empty());
     t.counter=2;t.craters.push_back(crater(2,400));CHECK(g.step(t,1,3,here,4,add).say.size()==1);}
    // Reads heard during loading, or for another area, wait. Refused native calls retry.
    {Group g;calls=next=0;g.hear({answer({event})},0);
     CHECK(g.step(Table{},1,3,here,1,add).added==0&&calls==0);
     CHECK(g.step(empty,1,4,here,2,add).added==0&&calls==0);
     refuse=true;CHECK(g.step(empty,1,3,here,3,add).added==0);refuse=false;
     auto step=g.step(empty,1,3,here,4,add);CHECK(step.added==1&&step.names==std::vector<std::string>{"Ann"}&&calls==2);
     // The queue is not in the game's active table yet. A second event at that place is still a duplicate.
     auto duplicate=event;++duplicate.key;g.hear({answer({duplicate})},5);
     CHECK(g.step(empty,1,3,here,6,add).added==0&&calls==2);
     auto t=empty;t.counter=next;t.craters={k};t.craters[0].id=next;
     CHECK(g.step(t,1,3,here,7,add).say.empty());
     g.hear({answer({event})},8);CHECK(g.step(t,1,3,here,9,add).added==0&&calls==2);
     // A replacement world rechecks geometry; its counters may reuse the received id.
     auto reloaded=g.step(empty,2,3,here,10,add);CHECK(reloaded.added==1&&reloaded.names.empty());t.counter=3;t.craters={crater(3,500)};
     CHECK(g.step(t,2,3,here,11,add).say.size()==1);}
    // Already present, including a different id: never queued again.
    {Group g;calls=0;g.hear({answer({event})},0);auto t=empty;t.counter=1;t.craters={crater(1,12)};
     CHECK(g.step(t,1,3,here,0,add).added==0&&calls==0);}
    // Same coordinates in another area are independent.
    {Group g;calls=0;g.hear({answer({event})},0);auto t=empty;t.counter=9;t.craters={crater(9,10,4)};
     CHECK(g.step(t,1,3,here,0,add).added==1&&calls==1);}
    // Far-away and stale history are applied without a nearby announcement.
    {Group g;g.hear({answer({event})},0);CHECK(g.step(empty,1,3,{2000,20,30},0,add).names.empty());}
    {Group g;auto old=event;old.age=121;g.hear({answer({old})},0);CHECK(g.step(empty,1,3,here,0,add).names.empty());}
    {Group g;g.hear({answer({event})},0);CHECK(g.step(empty,1,3,here,121000,add).names.empty());}
    if(failures)return 1;
    std::puts("groupvoidouts oracles passed");return 0;
}
