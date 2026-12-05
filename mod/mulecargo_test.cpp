// Read-only identity against fake memory, and detached/ambiguous drop association. No game client.
#include "mulecargo.h"
#include <cstdio>
#include <cstring>
using namespace mod::mulecargo;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"mulecargo oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
int main(){
    std::vector<uint8_t> bytes(0x2000);uint32_t name=0xabc,carrier=42;
    std::memcpy(bytes.data()+0xc,&name,4);std::memcpy(bytes.data()+0xe58,&carrier,4);
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){if(a<0x1000||a-0x1000+n>bytes.size())return false;std::memcpy(p,bytes.data()+a-0x1000,n);return true;},0};
    mod::enemies::Mule actor;actor.address=0x1000;actor.uuid[0]=0x12;actor.state=4;
    auto ms=read(s,{actor});CHECK(ms.size()==1&&ms[0].carrier==42&&ms[0].name==0xabc);
    // Live: +0xe58 can hold a pointer-like value; the MULE is still kept and its carried cargo matched by the name.
    {uint32_t big=0xe9d44de0;std::memcpy(bytes.data()+0xe58,&big,4);auto live=read(s,{actor});
     CHECK(live.size()==1&&live[0].carrier==0&&live[0].name==0xabc);
     mod::cargo::Record on;on.slot=9;on.type=4;on.state=2u<<8;on.carrier=8;on.carrierId=0x2049;on.originName=0xabc;std::vector<mod::cargo::Record> one{on};
     Tracker t;t.annotate(one,live,{});CHECK(one[0].mule==uuid(actor.uuid));
     one[0].originName=0xdef;one[0].mule.clear();Tracker u;u.annotate(one,live,{});CHECK(one[0].mule.empty());
     std::memcpy(bytes.data()+0xe58,&carrier,4);}
    auto invalid=actor;invalid.address=0x5000;CHECK(read(s,{invalid}).empty());invalid=actor;invalid.uuid={};CHECK(read(s,{invalid}).empty());
    mod::cargo::Record back;back.slot=1;back.type=4;back.state=2u<<8;back.carrier=8;back.carrierId=42;
    mod::cargo::Record drop;drop.slot=2;drop.type=16;drop.state=1u<<8;drop.position={1,0,0};
    std::vector<mod::cargo::Record> rs{back,drop};Tracker t;auto authority=[](const auto&){return true;};t.annotate(rs,ms,authority);
    CHECK(rs[0].mule==uuid(actor.uuid)&&rs[1].mule==uuid(actor.uuid)&&rs[1].muleAuthority);
    rs[0].state=1u<<8;rs[0].carrier=0;rs[0].position={200,0,0};rs[0].mule.clear();
    t.annotate(rs,ms,[](const auto&){return false;});CHECK(rs[0].mule==uuid(actor.uuid)&&!rs[0].muleAuthority);
    // A record first seen after a drop is named by the unique saved origin name, never its hash or proximity.
    Tracker fresh;rs={back};rs[0].state=1u<<8;rs[0].carrier=0;rs[0].originName=name;fresh.annotate(rs,ms,authority);CHECK(rs[0].mule==uuid(actor.uuid));
    // Two downed MULEs near a new category 16 item are ambiguous. Unknown cargo remains per game.
    auto second=ms[0];second.actor.uuid[0]=0x34;second.carrier=43;second.name=0xdef;
    rs={drop};Tracker ambiguous;ambiguous.annotate(rs,{ms[0],second},authority);CHECK(rs[0].mule.empty());
    rs={drop};rs[0].position={20,0,0};Tracker far;far.annotate(rs,ms,authority);CHECK(rs[0].mule.empty());
    // Live wc18 record 217: a case the MULE picked up has a foreign origin name; its +0x90 is the MULE's carrier pointer.
    {std::vector<uint8_t> b2(0x2000);uint32_t nm=0xabc;uint64_t ptr=0x7ff6e81064800;std::memcpy(b2.data()+0xc,&nm,4);std::memcpy(b2.data()+0xe58,&ptr,8);
     mod::discovery::Sampler s2{[&](uint64_t a,void* p,size_t n){if(a<0x1000||a-0x1000+n>b2.size())return false;std::memcpy(p,b2.data()+a-0x1000,n);return true;},0};
     auto live=read(s2,{actor});CHECK(live.size()==1&&live[0].carrierPtr==ptr&&live[0].carrier==0);
     auto other=live[0];other.actor.uuid[0]=0x77;other.carrierPtr=0x5550;other.name=0x999;
     mod::cargo::Record g;g.slot=217;g.type=0;g.state=2u<<8;g.carrier=8;g.carrierId=0x204d;g.carrierSlot=ptr;g.originName=0x1234;std::vector<mod::cargo::Record> one{g};
     Tracker t;t.annotate(one,{live[0],other},{});CHECK(one[0].mule==uuid(actor.uuid));
     one={g};one[0].carrierSlot=0x5550;Tracker u;u.annotate(one,{live[0],other},{});CHECK(one[0].mule==uuid(other.actor.uuid));
     one={g};one[0].carrierSlot=0x6660;Tracker v;v.annotate(one,{live[0],other},{});CHECK(one[0].mule.empty());
     one={g};one[0].carrierSlot=0;Tracker w;w.annotate(one,{live[0]},{});CHECK(one[0].mule.empty());}
    if(failures)return 1;
    std::puts("mulecargo tests passed");return 0;
}
