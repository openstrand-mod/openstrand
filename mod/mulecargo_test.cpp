// Read-only identity against fake memory, and detached/ambiguous drop association. No game client.
#include "mulecargo.h"
#include <cstdio>
#include <cstring>
using namespace mod::mulecargo;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"mulecargo oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
int main(){
    CHECK(fixAction(false,true,true,77,0)==FixAction::Report);
    CHECK(fixAction(false,true,false,77,0)==FixAction::None);
    CHECK(fixAction(false,true,false,88,77)==FixAction::Replace);
    CHECK(fixAction(false,true,true,77,77)==FixAction::None);
    for(bool authority:{false,true})for(uint32_t fixed:{0u,77u}){
        CHECK(fixAction(true,true,authority,88,fixed)==FixAction::None);
        CHECK(fixAction(false,false,authority,88,fixed)==FixAction::None);}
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
    if(failures)return 1;
    std::puts("mulecargo tests passed");return 0;
}
