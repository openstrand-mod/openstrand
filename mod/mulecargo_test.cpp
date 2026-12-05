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
    // The replacement: look up first, delete second, create third; a missing item, carrier or record deletes nothing.
    {std::vector<std::string> calls,logs;bool haveItem=true,haveCarrier=true,haveRecord=true;uint64_t handle=0x77;
     Native n;n.item=[&](uint32_t h){calls.push_back("item"+std::to_string(h));return haveItem?0x100ull:0ull;};
     n.carrier=[&](const Replacement&){calls.push_back("carrier");return haveCarrier?0x200ull:0ull;};
     n.record=[&](const Replacement&){calls.push_back("record");return haveRecord?0x300ull:0ull;};
     n.slotType=[&](uint64_t){return uint8_t(3);};
     n.erase=[&](uint64_t r){calls.push_back("erase"+std::to_string(r));};
     n.create=[&](uint64_t c,uint64_t i,uint8_t slot,bool f){calls.push_back("create"+std::to_string(c)+","+std::to_string(i)+","+std::to_string(slot)+","+std::to_string(f));return handle;};
     auto note=[&](const char* l){logs.push_back(l);};
     Replacement r;r.id="m"+std::string(32,'a')+".3";r.hash=77;r.oldHash=88;r.friendly=true;r.amount=5;
     auto has=[&](const std::string& what){for(auto& c:calls)if(c.rfind(what,0)==0)return true;return false;};
     haveItem=false;CHECK(!replace(r,n,note)&&!has("erase")&&!has("create"));
     haveItem=true;haveCarrier=false;calls.clear();CHECK(!replace(r,n,note)&&!has("erase")&&!has("create"));
     haveCarrier=true;haveRecord=false;calls.clear();CHECK(!replace(r,n,note)&&!has("erase")&&!has("create"));
     haveRecord=true;calls.clear();logs.clear();CHECK(replace(r,n,note));
     size_t e=0,c=0;for(size_t k=0;k<calls.size();++k){if(calls[k]=="erase768")e=k+1;if(calls[k]=="create512,256,3,1")c=k+1;}
     CHECK(e&&c&&e<c&&calls.back()=="create512,256,3,1");
     CHECK(logs.size()==1&&logs[0].find("MULECARGO fix replaced "+std::string(32,'a')+" round 3: item 88 -> 77 (handle 0x77)")==0);
     handle=0;calls.clear();logs.clear();CHECK(!replace(r,n,note)&&has("erase")&&logs.size()==1&&logs[0].find("queued no 77")!=std::string::npos);}
    if(failures)return 1;
    std::puts("mulecargo tests passed");return 0;
}
