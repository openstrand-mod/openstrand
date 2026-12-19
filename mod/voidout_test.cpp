#include "voidout.h"
#include "fakexbox.h"
#include "gamelayout.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "../common/test_support.h"
using namespace mod::voidout;
static Crater crater(uint32_t id,double x){Crater k;k.id=id;k.position={x,200,10};k.radius=40;k.area=3;k.yaw=1.5f;return k;}
static Table table(uint32_t counter,std::vector<Crater> v){Table t;t.readable=true;t.counter=counter;t.craters=std::move(v);return t;}
static void nativeWrites(){
    constexpr uint64_t base=0x100000;
    alignas(16) uint8_t manager[0x300]{},records[0x600]{};
    uint64_t c=reinterpret_cast<uint64_t>(manager),list=reinterpret_cast<uint64_t>(records);
    auto put=[&](size_t at,auto value){std::memcpy(manager+at,&value,sizeof value);};
    put(0,base+0x3daf258);put(0x2a0,uint64_t(1));put(0x294,int32_t(2));put(0x298,list);
    bool unreadable=false;
    mod::discovery::Sampler s([&](uint64_t at,void* out,size_t n){
        if(at==base+0x7bee060&&n==8){std::memcpy(out,&c,8);return true;}
        if(unreadable&&at==c)return false;
        if(at>=c&&at-c<=sizeof manager&&n<=sizeof manager-(at-c)){std::memcpy(out,manager+(at-c),n);return true;}
        return false;
    },base);
    uint64_t denied=0;unsigned grows=0,logs=0;
    auto writable=[&](uint64_t at,size_t n){return at!=denied&&((at==c&&n<=sizeof manager)||(at==list&&n<=sizeof records));};
    auto grow=[&](uint64_t,uint64_t,int32_t){++grows;return list;};
    auto add=craterAdder(s,writable,grow,[&](const std::string&){++logs;});
    auto k=crater(0,12);CHECK(add(k)==1);uint32_t id=0;std::memcpy(&id,records+0x48,4);
    CHECK(id==1&&manager[0x290]==1&&manager[0x2ac]==1&&grows==0&&logs==0);
    double position[3]{};float radius=0,yaw=0;uint32_t area=0;
    std::memcpy(position,records+0x18,24);std::memcpy(&radius,records+0x30,4);
    std::memcpy(&area,records+0x50,4);std::memcpy(&yaw,records+0x54,4);
    CHECK(position[0]==12&&position[1]==200&&position[2]==10&&radius==40&&area==3&&yaw==1.5f&&records[0x3c]==1);
    auto refuse=[&]{
        uint8_t before[sizeof manager],old[sizeof records];std::memcpy(before,manager,sizeof manager);std::memcpy(old,records,sizeof records);
        auto g=grows;CHECK(add(k)==0);CHECK(!std::memcmp(before,manager,sizeof manager)&&!std::memcmp(old,records,sizeof records)&&grows==g);
    };
    put(0,uint64_t(0));refuse();refuse();CHECK(logs==1);put(0,base+0x3daf258);
    unreadable=true;refuse();unreadable=false;
    denied=c;refuse();denied=list;refuse();CHECK(logs==1);denied=0;
    // A grow is permitted only with a writable manager and old list, and its result is checked again.
    put(0x294,int32_t(1));denied=c;refuse();denied=list;refuse();denied=0;
    auto badGrow=craterAdder(s,writable,[&](uint64_t,uint64_t,int32_t){++grows;return list+0x60;},[&](const std::string&){++logs;});
    CHECK(badGrow(k)==0&&manager[0x290]==1&&manager[0x2a8]==1&&grows==1);
    CHECK(add(k)==2&&manager[0x290]==2&&grows==2);
}
int main(){
    nativeWrites();
    // New craters are news once; the first look learns; a load (the counter going down) learns again.
    { Sync s;CHECK(s.observe(table(4,{crater(3,0),crater(4,100)})).empty());
      auto a=s.observe(table(5,{crater(3,0),crater(4,100),crater(5,300)}));CHECK(a.size()==1&&a[0].id==5);
      CHECK(s.observe(table(5,{crater(3,0),crater(4,100),crater(5,300)})).empty());
      CHECK(s.observe(table(2,{crater(1,0),crater(2,100)})).empty());                       // a load
      CHECK(s.observe(table(3,{crater(1,0),crater(2,100),crater(3,500)})).size()==1); }
    // What the mod added for the partner is not sent back.
    { Sync s;s.observe(table(4,{}));s.applied(5);CHECK(s.observe(table(6,{crater(5,0),crater(6,50)})).size()==1); }
    // The partner's crater is added only where none stands within 5 m.
    { auto t=table(2,{crater(1,0)});CHECK(!Sync::wanted(t,crater(9,3)));CHECK(Sync::wanted(t,crater(9,6)));CHECK(!Sync::wanted(Table{},crater(9,60))); }
    // The wire keeps place, radius (cm), area, the disabled bit and the yaw.
    { auto k=crater(7,1234.56);k.disabled=true;k.radius=42.37f;auto e=encode(k);auto d=decode(e);
      CHECK(d&&std::fabs(d->radius-42.37f)<0.01f&&d->area==3&&d->disabled&&std::fabs(d->position[0]-1234.56)<1e-9&&std::fabs(d->yaw-1.5f)<1e-6);
      ds::CargoEvent bad=e;bad.item=0;CHECK(!decode(bad));bad=e;bad.type=6;CHECK(!decode(bad)); }
    {   // The Xbox build has no grow function: its allocator, record copy and free are pinned, and the mod makes the grow.
        namespace fx=mod::fakexbox;
        auto sites=[]{return std::vector<fx::Site>{{GameAlloc,0x1a25bc0,0x40},{RecordCopy,0x2b0c400,0x40},{mod::game::Engine::Free,0x1a25e10,0x40}};};
        auto lay=[](fx::Image& i){
            i.bytes(0x1a25bc0,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x65});
            i.bytes(0x2b0c400,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48});
            i.bytes(0x1a25e10,{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc9,0x48,0x85,0xc9,0x0f,0x84,0xb6,0,0,0});};
        {fx::Image i(sites());lay(i);CHECK(growDiffers(i.sampler).empty());}
        {fx::Image i(sites());lay(i);i.mem[0x1a25bc0+4]^=1;CHECK(!growDiffers(i.sampler).empty());}
        {fx::Image i(sites());lay(i);i.mem[0x2b0c400+6]^=1;CHECK(!growDiffers(i.sampler).empty());}
        {fx::Image i(sites());lay(i);i.mem[0x1a25e10+6]^=1;CHECK(!growDiffers(i.sampler).empty());}
        // the pinned build's grow function head is not what that build holds at its place
        {fx::Image i(sites());lay(i);i.bytes(0x1a25bc0,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x8b,0x15,-1,-1,-1,-1});CHECK(!growDiffers(i.sampler).empty());}
    }
    {   // growList: the game's own order and counts
        std::vector<std::string> log;uint64_t freshAt=0x5000,oldAt=0x4000,from0=0x4000;int32_t cap=0;uint64_t allocated=0;
        std::map<uint64_t,uint8_t> mem;auto put32=[&](uint64_t a,int32_t v){std::memcpy(&mem[a],&v,0);for(int i=0;i<4;++i)mem[a+i]=uint8_t(uint32_t(v)>>(8*i));};
        put32(0x100,3);   // the array's count
        mod::discovery::Sampler s([&](uint64_t a,void* o,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(o)[i]=it->second;}return true;},0x100000);
        GrowCalls calls;
        calls.alloc=[&](uint64_t bytes){allocated=bytes;log.push_back("alloc");return freshAt;};
        calls.copy=[&](uint64_t to,uint64_t from,int32_t n){log.push_back("copy"+std::to_string(n));CHECK(to==freshAt&&from==from0);};
        calls.release=[&](uint64_t p){log.push_back("free");CHECK(p==oldAt);};
        auto poke=[&](uint64_t at,const void* v,size_t n){CHECK(at==0x104&&n==4);std::memcpy(&cap,v,4);log.push_back("cap");return true;};
        CHECK(growList(s,0x100,oldAt,8,calls,poke)==freshAt&&allocated==8*0x60&&cap==8&&log==std::vector<std::string>({"alloc","copy3","free","cap"}));
        log.clear();CHECK(growList(s,0x100,oldAt,2,calls,poke)==freshAt&&allocated==2*0x60&&log[1]=="copy2");   // never more than the new capacity
        log.clear();from0=0;CHECK(growList(s,0x100,0,8,calls,poke)==freshAt&&log==std::vector<std::string>({"alloc","copy3","cap"}));   // no old block: nothing to release
        from0=oldAt;log.clear();calls.alloc=[&](uint64_t){return uint64_t(0);};CHECK(growList(s,0x100,oldAt,8,calls,poke)==0&&log.empty());
        CHECK(growList(s,0x200,oldAt,8,calls,poke)==0);   // an unreadable array
        CHECK(growList(s,0x100,oldAt,0,calls,poke)==0);
    }
    if(failures){std::fprintf(stderr,"voidout oracle: %d failures\n",failures);return 1;}
    std::puts("voidout ok");return 0;
}
