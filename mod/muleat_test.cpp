#include "muleat.h"
#include "gamelayout.h"
#include "spawners.h"
#include "arenaload.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <limits>
#include "../common/test_support.h"
#include "xboxpins_test.h"
using namespace mod::muleat;
namespace sp=mod::spawners;
struct Fake {
    static constexpr uint64_t B=0x140000000,M=0x100000,UA=0x110000,R=0x120000,C=0x121000,D=0x122000;
    std::map<uint64_t,std::array<uint8_t,4096>> pages;
    State state;Gate g{true,true,true,true,0x1234,M};Request req{Kind::Mule,1,{10,20,30},0};std::string logged;
    uint64_t next=0x200000,vtNext=0x5000000,codeNext=0x3000000;std::vector<uint64_t> us;std::map<uint32_t,uint64_t> live;
    unsigned opens=0,inserts=0,releases=0,destroys=0,unlists=0;bool throws=false,noRelease=false,badPointers=false,noOriginal=false;Kind opened=Kind::Mule;std::array<float,9> asked{};
    uint64_t alloc(size_t n=0x1000){auto p=next;next+=(n+4095)&~4095ull;for(size_t i=0;i<n;i+=4096)pages[(p+i)>>12]={};return p;}
    void write(uint64_t a,const void* p,size_t n){for(size_t i=0;i<n;++i)pages[(a+i)>>12][(a+i)&4095]=static_cast<const uint8_t*>(p)[i];}
    template<class T>void put(uint64_t a,T v){write(a,&v,sizeof v);}
    template<class T>T get(uint64_t a){T v{};for(size_t i=0;i<sizeof v;++i)reinterpret_cast<uint8_t*>(&v)[i]=pages.at((a+i)>>12)[(a+i)&4095];return v;}
    auto sampler(){return mod::discovery::Sampler{[this](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=pages.find((a+i)>>12);if(it==pages.end())return false;static_cast<uint8_t*>(p)[i]=it->second[(a+i)&4095];}return true;},B};}
    Log log(){return [this](const std::string& x){logged+=x;};}
    void object(uint64_t p,uint64_t type,bool derived=false){
        const auto vt=vtNext;vtNext+=0x200;const auto fn=codeNext;codeNext+=0x10;
        put(p,B+vt);put(B+vt,B+fn);uint8_t code[8]={0x48,0x8d,0x05,0,0,0,0,0xc3};
        if(derived){const auto own=0x5500000+vt%0x100000;put(B+own+6,uint8_t(1));auto parents=alloc();put(B+own+0x60,parents);put(parents,B+type);type=own;}
        const int32_t delta=int32_t(type-fn-7);std::memcpy(code+3,&delta,4);write(B+fn,code,8);put(p+0x18,uint32_t(1));
    }
    uint64_t weaponSystem=0;uint64_t mulePool=0;
    uint64_t muleManager=0,keptData=0,keptRecords=0;uint32_t keptNext=0,erases=0,timerReleases=0;
    static uint32_t savedName(uint32_t id){return sp::mapHash(id)^0x6d756c65u;}
    uint64_t kept(uint32_t name){for(uint32_t i=0;i<64;++i){if(get<uint32_t>(keptData+12*i)&&get<uint32_t>(keptData+12*i+4)==name)
        return keptRecords+KeptStride*get<uint32_t>(keptData+12*i+8);}return 0;}
    uint64_t remember(uint32_t id,const Vec3& at,uint32_t life,uint32_t flags){
        auto r=kept(savedName(id));if(!r){uint32_t bucket=0;while(get<uint32_t>(keptData+12*bucket))++bucket;REQUIRE(bucket<64);
            r=keptRecords+KeptStride*keptNext;put(keptData+12*bucket,uint32_t(0x80000000|bucket));put(keptData+12*bucket+4,savedName(id));
            put(keptData+12*bucket+8,keptNext++);put(muleManager+KeptCount,int32_t(keptNext));put(muleManager+KeptMap+8,get<int32_t>(muleManager+KeptMap+8)+1);}
        put(r,at);put(r+0x44,life);put(r+0x48,flags);put(r+0x50,int32_t(-1));put(r+0x8c,id);return r;
    }
    void used(uint32_t n){for(uint32_t i=0;i<4;++i){uint64_t w=0;for(uint32_t b=0;b<64;++b)if(i*64+b<n)w|=uint64_t(1)<<b;put(mulePool+8*i,w);}}
    void slots(uint32_t free){for(uint32_t i=0;i<WeaponSlotCount;++i)put(weaponSystem+WeaponSlots+uint64_t(i)*WeaponSlotStride+WeaponSlotId,uint8_t(i<free?WeaponSlotFree:0x3b));}
    uint32_t cap(size_t b){return get<uint32_t>(state.batches[b].resource+0x24);}
    void bodies(size_t b,uint32_t n){for(uint32_t i=0;i<n&&i<state.batches[b].actors.size();++i)put(state.batches[b].actors[i].actor+sp::ActorLod,uint8_t(2));}
    void list(){put(M+sp::Units,int32_t(us.size()));put(M+sp::UnitArray,UA);for(size_t i=0;i<us.size();++i)put(UA+8*i,us[i]);}
    Fake(){
        const uint64_t sm=0x1d0000;pages[sm>>12]={};put(B+mod::arenaload::StreamSlot,sm);put(sm,B+mod::arenaload::StreamClass);
        put(B+mod::arenaload::StreamClass+0x10,B+mod::arenaload::StreamLinkFn);put(B+mod::arenaload::StreamClass+0x20,B+mod::arenaload::StreamUnlinkFn);put(B+mod::arenaload::StreamClass+0x38,B+mod::arenaload::StreamAskFn);
        put(B+0x4c0dc60+0x20,B+0x2a96be0);put(B+0x4c0da70+0x20,B+0x2a952b0);
        for(auto p:{M,UA,R,C,D})pages[p>>12]={};
        put(B+sp::ActorManagerSlot,M);list();
        for(const auto& p:pins())write(B+p.rva,p.bytes.data(),16);
        for(const auto& p:keptPins())write(B+p.rva,p.bytes.data(),16);
        object(R,sp::MuleResourceType);put(R+8,key(Kind::Mule));put(R+0x58,uint32_t(0));put(R+0x20,uint32_t(1));
        object(C,0x5511000);put(R+0x60,C);put(R+0x68,C);put(R+0x70,C);put(R+0x80,uint64_t(0));put(C+0x20,uint32_t(1));auto ids=alloc();put(C+0x28,ids);put(ids,uint8_t(0));
        auto h=alloc(),e=alloc();put(R+0x38,h);put(h,e);put(h+8,(uint64_t(0x80)<<52)|uint64_t(0x1d0000));put(e+0x20,D);put(e+0x10,Uuid{{0x88}});object(D,0x4af0ee0);put(D+8,Uuid{{0x88}});put(D+0x38,C);
        {const auto mm=alloc(),bits=alloc();put(B+mod::game::MuleManager::Slot,mm);mulePool=bits;put(mm+ActorPool,int32_t(4));put(mm+ActorPool+0x10,bits);put(mm+ActorPool+0x18,int32_t(256));
         put(mm+SmallPool,int32_t(3));put(mm+SmallPool+0x10,bits+0x100);put(mm+SmallPool+0x18,int32_t(160));
         muleManager=mm;keptData=alloc();keptRecords=alloc(0x10000);put(mm+KeptMap,keptData);put(mm+KeptMap+12,int32_t(64));put(mm+KeptRecords,keptRecords);}
        auto ws=alloc(0x5f000),table=alloc(),par=alloc();weaponSystem=ws;slots(WeaponSlotCount);
        const uint8_t scan[32]={0x33,0xf6,0x48,0x8d,0x7d,0x70,0x8b,0xc6,0x80,0x7f,0x12,0x5d,0x74,0x14,0x48,0xff,0xc0,0x48,0x81,0xc7,0x30,0x05,0x00,0x00,0x48,0x3d,0x20,0x01,0x00,0x00,0x7c,0xe8};
        write(B+SlotAllocator+0x28,scan,32);put(B+sp::WeaponSystemSlot,ws);put(ws+sp::WeaponTableCount,int32_t(1));put(ws+sp::WeaponTableData,table);put(table,par);
        object(par,sp::WeaponParameterType);put(par+sp::WeaponParameterId,uint8_t(0));
    }
    Api api(){Api a;
        a.open=[this](Kind k){++opens;opened=k;auto ref=alloc(),h=alloc(),e=alloc();put(ref,h);put(h,e);put(h+8,(uint64_t(0x80)<<52)|uint64_t(0x1d0000));put(e+0x10,key(k));put(e+0x20,R);put(R+8,key(k));put(R+0x58,muleType(k));return ref;};
        a.request=[](uint64_t,uint8_t){};a.unlink=[this](uint64_t ref){put(get<uint64_t>(ref),uint64_t(0));};
        a.bodyOpen=[this](uint64_t){auto ref=alloc(),h=alloc(),e=alloc();put(ref,h);put(h,e);put(h+8,(uint64_t(0x80)<<52)|uint64_t(0x1d0000));put(e+0x20,D);put(e+0x10,Uuid{{0x88}});return ref;};
        a.clone=[this](uint64_t r,uint32_t n,uint64_t){auto p=alloc();for(size_t i=0;i<0x90;++i)put(p+i,get<uint8_t>(r+i));object(p,sp::MuleResourceType);Uuid id{{'o','p','e','n','s','t','r','a',uint8_t(p>>12),uint8_t(p>>20)}};put(p+8,id);put(p+0x20,n);put(p+0x24,n);put(p+0x30,uint8_t(0));return p;};
        a.list=[this](uint64_t r){auto u=alloc(),arr=alloc(8*get<uint32_t>(r+0x20)+8);object(u,0x4c0d9b0,true);put(u+sp::UnitResource,r);uint32_t first=0;for(auto old:us)first+=get<uint32_t>(old+sp::UnitPool);
            auto n=get<uint32_t>(r+0x20);put(u+sp::UnitPool,n);put(u+sp::UnitFirst,first);put(u+sp::UnitActors,arr);
            for(uint32_t i=0;i<n;++i){auto actor=alloc(0x2000);object(actor,0x4c0d8f0,true);put(arr+8*i,actor);put(actor+8,(1u<<13)|(first+i));put(actor+sp::ActorUnit,u);}
            us.push_back(u);list();};
        a.unlist=[this](uint64_t r){++unlists;us.erase(std::remove_if(us.begin(),us.end(),[&](uint64_t u){return get<uint64_t>(u+sp::UnitResource)==r;}),us.end());list();};
        a.locator=[this](const Vec3& at){auto p=alloc();object(p,0x4c0da70);Uuid id{{0x99,uint8_t(p>>12)}};put(p+8,id);if(!noOriginal)put(p+0x88,id);put(p+0x20,at);return p;};
        a.insert=[this](uint64_t u,const Setup& setup){++inserts;const auto arr=get<uint64_t>(u+sp::UnitActors);const auto n=get<uint32_t>(u+sp::UnitPool);
            for(uint32_t i=0;i<n;++i){auto p=get<uint64_t>(arr+8*i);if(get<uint8_t>(p+sp::ActorLive))continue;auto r=get<uint64_t>(u+sp::UnitResource);
                put(p+sp::ActorLive,uint8_t(1));put(p+0x18,setup.locator);put(p+sp::ActorConfig,badPointers?uint64_t(0):setup.config);put(p+sp::ActorUnitConfig,C);put(p+sp::ActorStream,r+0x38);put(p+sp::ActorPending,C);
                put(p+sp::ActorWeaponIds,int32_t(1));put(p+sp::ActorWeaponIds+8,p+0x1200);put(p+0x1200,uint8_t(0));put(p+0x28,setup.at);
                auto id=get<uint32_t>(p+8);auto record=kept(setup.name);
                if(!record)record=remember(id,setup.at,1,0); // native name-keyed store; a UUID change does not change this key
                put(p+0x28,get<Vec3>(record));put(p+0x40,std::array<float,9>{{1,0,0,0,1,0,0,0,1}});asked=setup.rotation;put(p+0xea0,get<uint32_t>(record+0x44));put(p+0xea4,get<uint32_t>(record+0x48));
                live[id]=p;if(throws)throw std::runtime_error("native threw after insertion");return id;}return sp::NoActor;};
        a.find=[this](uint32_t id){auto it=live.find(id);return it==live.end()?0:it->second;};
        a.release=[this](uint32_t id){++releases;if(noRelease)return true;auto it=live.find(id);if(it==live.end())return false;
            remember(id,get<Vec3>(it->second+0x28),get<uint32_t>(it->second+0xea0),get<uint32_t>(it->second+0xea4));
            put(it->second+sp::ActorLive,uint8_t(0));live.erase(it);return true;};
        a.eraseKept=[this](uint64_t map,uint32_t bucket){REQUIRE(map==muleManager+KeptMap);++erases;put(keptData+bucket*12,uint32_t(0));put(map+8,get<int32_t>(map+8)-1);};
        a.releaseKeptTimer=[this](uint64_t system,uint64_t field){++timerReleases;const auto slot=get<int32_t>(field);put(get<uint64_t>(system+0x10)+uint64_t(slot)*16+4,uint32_t(-1));};
        a.destroy=[this](uint64_t){++destroys;};a.poke=[this](uint64_t p,const void* from,size_t n){write(p,from,n);};a.ground=groundFn;return a;
    }
    std::function<std::optional<double>(double,double,double)> groundFn;
    bool spawn(){auto s=sampler();return mod::muleat::spawn(s,req,g,api(),state,log());}
    void tick(){auto s=sampler();mod::muleat::tick(s,g,api(),state,log());}
    void complete(){REQUIRE(spawn());tick();tick();}
    bool release(){auto s=sampler();return mod::muleat::release(s,g,api(),state,log());}
    bool drop(){auto s=sampler();return mod::muleat::drop(s,g,api(),state,log());}
};
// The Xbox build: every native function's pin names that build's bytes where its compile differs and refuses the pinned ones; the
// retained-state reset has its own pins there (the Steam lookup sites are replaced by the retirement's own record index).
void xboxPins(){
    const auto& t=pinTable();REQUIRE(t.size()==10&&mod::xboxpins::withXbox(t)==5);
    const std::string why=mod::xboxpins::problems(t);if(!why.empty())std::fprintf(stderr,"%s\n",why.c_str());REQUIRE(why.empty());
    const auto& k=keptTable("xbox");REQUIRE(k.size()==4&&mod::xboxpins::withXbox(k)==2);   // the erase and the release; the record index and the retirement are the same in both builds
    const std::string kwhy=mod::xboxpins::problems(k);if(!kwhy.empty())std::fprintf(stderr,"%s\n",kwhy.c_str());REQUIRE(kwhy.empty());
    REQUIRE(keptTable("").size()==6&&mod::xboxpins::withXbox(keptTable(""))==5&&keptTable("epic").size()==6);   // the two functions and the three lookup sites the Xbox build has no place for
}
int main(){try{
    xboxPins();
    // A defeated occupant is released, its unit is dropped, and the next pool gets the same GameActorID.
    // Both knockout and death previously restored the first occupant's position/flags through Setup.name.
    for(const auto life:{4u,3u}){Fake f;f.complete();auto old=f.state.batches[0].actors[0];const Vec3 corpse{1221.5,294.7,30};
        f.put(old.actor+0x28,corpse);f.put(old.actor+0xea0,life);f.put(old.actor+0xea4,uint32_t(0x4e0000));
        const auto record=f.kept(Fake::savedName(old.id));REQUIRE(record);
        REQUIRE(f.release()&&!f.kept(Fake::savedName(old.id))&&f.get<uint8_t>(record+0x94)==1);
        REQUIRE(f.drop());f.req.at={1200,295,30};f.complete();auto fresh=f.state.batches[0].actors[0];
        REQUIRE(fresh.id==old.id&&fresh.locator!=old.locator&&f.get<uint32_t>(fresh.actor+0xea0)==1);
        REQUIRE(f.get<uint32_t>(fresh.actor+0xea4)==0&&f.get<Vec3>(fresh.actor+0x28)==f.req.at);}
    // Retained entries made before this code was loaded are removed before init too; neighbours stay byte-identical.
    {Fake f;auto old=f.remember(8192,{1221.5,294.7,30},3,0x4e0000);auto neighbour=f.remember(8193,{5,6,7},4,0x100000);
        const auto before=f.get<std::array<uint8_t,KeptStride>>(neighbour);f.complete();
        auto fresh=f.state.batches[0].actors[0];REQUIRE(fresh.id==8192&&f.get<uint32_t>(fresh.actor+0xea0)==1&&f.get<Vec3>(fresh.actor+0x28)==f.req.at);
        REQUIRE((f.get<uint8_t>(old+0x94)==1&&f.get<std::array<uint8_t,KeptStride>>(neighbour)==before));}
    // Changed code, a recycled slot's different owner, and malformed tables keep the previous behaviour without writes.
    for(int which=0;which<3;++which){Fake f;auto old=f.remember(8192,{1221.5,294.7,30},4,0x4e0000);
        if(which==0)f.put(Fake::B+keptPins()[0].rva,uint8_t(0));
        if(which==1)f.put(old+0x8c,uint32_t(8193));
        if(which==2)f.put(f.muleManager+KeptMap+8,int32_t(65));
        const auto before=f.get<std::array<uint8_t,KeptStride>>(old);auto s=f.sampler();
        REQUIRE(!forgetKept(s,Fake::savedName(8192),8192,f.api(),f.log()));REQUIRE((f.erases==0&&f.get<std::array<uint8_t,KeptStride>>(old)==before));
        REQUIRE(f.logged.find("retained-state reset refused")!=std::string::npos);}
    {Fake f;const Vec3 corpse{1221.5,294.7,30};f.remember(8192,corpse,4,0x4e0000);
        f.put(Fake::B+keptPins()[0].rva,uint8_t(0));f.complete();REQUIRE(f.inserts==1&&f.state.failure.empty());
        const auto fresh=f.state.batches[0].actors[0];REQUIRE(f.get<uint32_t>(fresh.actor+0xea0)==4&&f.get<Vec3>(fresh.actor+0x28)==corpse);
        REQUIRE(f.release()&&f.erases==0);}
    // A dead entry's own timer is removed with it; a timer belonging to another name is never touched.
    for(bool mismatch:{false,true}){Fake f;auto old=f.remember(8192,{1,2,3},3,0);auto sys=f.alloc(),entries=f.alloc();
        f.put(Fake::B+DeadTimerSlot,sys);f.put(sys+8,int32_t(1));f.put(sys+0x10,entries);f.put(entries+4,Fake::savedName(mismatch?8193:8192));f.put(old+0x50,int32_t(0));
        auto s=f.sampler();REQUIRE(forgetKept(s,Fake::savedName(8192),8192,f.api(),f.log())==!mismatch);
        REQUIRE(f.timerReleases==unsigned(!mismatch)&&f.erases==unsigned(!mismatch));if(!mismatch)REQUIRE(f.get<int32_t>(old+0x50)==-1&&f.get<uint32_t>(entries+4)==UINT32_MAX);}
    REQUIRE(parse("muleat demens 37 1 2 3 weapon=0x50 s","s")->request.count==37);
    for(auto bad:{"muleat mule 0 1 2 3 s","muleat mule -1 1 2 3 s","muleat mule 8193 1 2 3 s","muleat mule 1 nan 2 3 s","muleat mule 1 1 2 3 weapon=256 s","muleat mule 1 1 2 3 old","muleat soldier 1 1 2 3 s"})REQUIRE(!parse(bad,"s"));
    {Fake f;f.req.count=17;f.complete();REQUIRE(f.state.completed==17&&f.state.failure.empty());REQUIRE(f.inserts==17&&f.state.batches.size()==1&&f.state.batches[0].actors.size()==17);REQUIRE(f.logged.find("no patrol/camp supplied")!=std::string::npos);
        auto s=f.sampler();census(s,f.state,f.log());REQUIRE(f.logged.find("owned 17")!=std::string::npos);REQUIRE(f.release()&&f.live.empty());REQUIRE(f.drop()&&f.us.empty());}
    // Each MULE on the ground under its own point (a slope here), not at the asked height.
    {Fake f;f.req.count=4;f.req.at={100,200,30};f.groundFn=[](double x,double y,double){return std::optional<double>(50+0.5*x-0.25*y);};f.complete();REQUIRE(f.inserts==4);
     for(const auto& o:f.state.batches[0].actors){const auto p=f.get<Vec3>(o.actor+0x28);REQUIRE(std::abs(p[2]-(50+0.5*p[0]-0.25*p[1]))<1e-9&&p[2]!=30);}}
    // No cargo theft: the group's own resource takes MuleType 2; the stream's resource keeps its own.
    // They stand the way asked: 90 faces +x (the row of the way ahead is sin, cos), in what the game is given and in the actor.
    {Fake f;f.req.yaw=90;f.complete();REQUIRE(f.inserts==1&&std::fabs(f.asked[3]-1)<1e-5&&std::fabs(f.asked[4])<1e-5&&std::fabs(f.asked[1]+1)<1e-5&&f.get<std::array<float,9>>(f.state.batches[0].actors[0].actor+0x40)==f.asked);}
    {Fake f;f.req.steal=false;f.complete();REQUIRE(f.inserts==1&&f.get<uint32_t>(f.state.batches[0].resource+0x58)==2&&f.get<uint32_t>(Fake::R+0x58)==0);}
    {Fake f;f.req.kind=Kind::Demens;f.complete();REQUIRE(f.inserts==1&&f.opened==Kind::Demens);auto o=f.state.batches[0].actors[0];REQUIRE(f.get<uint32_t>(o.locator+0x7c)==o.id&&f.get<uint8_t>(o.locator+0x78)==1);}
    {Fake f;f.complete();f.req.count=3;f.complete();REQUIRE(f.inserts==4&&f.state.batches.size()==2);}
    // Friendly MULEs: no stream; cloned from the world's own MuleType 1 unit (not one of the mod's clones); dropped cleanly.
    {Fake f;f.put(Fake::R+0x58,uint32_t(1));f.put(Fake::R+8,Uuid{{0x42}});const uint64_t u=f.alloc();f.object(u,0x4c0d9b0,true);f.put(u+sp::UnitResource,Fake::R);f.put(u+sp::UnitPool,uint32_t(0));f.us.push_back(u);f.list();
     f.req.kind=Kind::Friendly;f.req.count=2;f.complete();REQUIRE(f.opens==0&&f.inserts==2&&f.state.failure.empty());
     f.req.count=1;f.complete();REQUIRE(f.inserts==3&&f.state.failure.empty());   // the first clone (MuleType 1, an "openstra" UUID as the native clone's) must not make it ambiguous
     REQUIRE(f.release()&&f.drop());
     // live sk5: the drop keeps friendly pools listed (a game object still points at their actors); a world change forgets them.
     REQUIRE(f.state.parked.size()==2&&f.unlists==0&&f.us.size()==3&&f.logged.find("kept listed")!=std::string::npos);
     REQUIRE(f.logged.find("friendly_mule_game_actor")!=std::string::npos&&f.logged.find("queued friendly count 2 Location ds/entities/npc/mule/demens")==std::string::npos);
     f.g.loaded=false;f.tick();REQUIRE(f.state.parked.empty()&&f.unlists==0);}
    {Fake f;f.req.kind=Kind::Friendly;REQUIRE(f.spawn());f.tick();REQUIRE(f.state.failure.find("no friendly MULE unit")!=std::string::npos&&!f.opens);}   // not in this region
    {Fake f;f.g.lab=false;auto s=f.sampler();Command c;c.verb=Verb::At;c.request=f.req;command(s,c,f.g,f.api(),f.state,f.log());REQUIRE(!f.opens);REQUIRE(f.spawn());} // typed API has no lab gate
    for(int i=0;i<3;++i){Fake f;if(i==0)f.g.thread=false;if(i==1)f.g.loaded=false;if(i==2)f.g.play=false;REQUIRE(!f.spawn()&&!f.opens);}
    {Fake f;f.req.at[0]=std::numeric_limits<double>::quiet_NaN();REQUIRE(!f.spawn()&&!f.opens);}
    {Fake f;f.put(Fake::B+pins()[0].rva,uint8_t(0));REQUIRE(!f.spawn()&&!f.opens);}
    {Fake f;REQUIRE(f.spawn());auto ref=f.state.streams[0].ref;auto e=f.get<uint64_t>(f.get<uint64_t>(ref));f.put(e+0x10,Uuid{{1}});f.tick();REQUIRE(!f.inserts&&f.us.empty());}
    {Fake f;REQUIRE(f.spawn());f.object(Fake::R,0x5511000);f.tick();f.tick();REQUIRE(!f.inserts&&f.us.empty());}
    {Fake f;REQUIRE(f.spawn());f.tick();f.put(Fake::R+0x70,uint64_t(0));f.tick();REQUIRE(!f.inserts&&f.state.batches.empty());}
    {Fake f;REQUIRE(f.spawn());f.tick();auto u=f.alloc();f.object(u,0x4c0d9b0);f.put(u+sp::UnitFirst,uint32_t(0));f.put(u+sp::UnitPool,uint32_t(8192));f.us.push_back(u);f.list();f.tick();REQUIRE(!f.inserts&&f.state.batches.empty());}
    {Fake f;f.badPointers=true;f.complete();REQUIRE(f.state.batches[0].actors.size()==1);REQUIRE(f.logged.find("new actor setup pointers invalid")!=std::string::npos);REQUIRE(f.get<uint8_t>(f.live.begin()->second+sp::ActorNoLod)==1);}
    {Fake f;f.throws=true;f.complete();REQUIRE(f.inserts==1&&f.state.batches[0].actors.size()==1);REQUIRE(f.release());}
    {Fake f;f.complete();auto& o=f.state.batches[0].actors[0];o.actor+=0x100;REQUIRE(!f.release()&&!f.releases);}
    {Fake f;f.complete();f.noRelease=true;REQUIRE(!f.release()&&f.state.batches[0].actors.size()==1);}
    {Fake f;f.complete();REQUIRE(!f.drop()&&!f.destroys&&!f.unlists);}
    {Fake f;f.complete();f.g.loaded=false;f.tick();REQUIRE(f.state.batches.empty()&&f.state.retired.size()==1&&!f.releases&&!f.destroys);f.g.loaded=true;REQUIRE(f.release()&&!f.releases);}
    {Fake f;f.put(uint64_t(0x1d0000)+mod::arenaload::StreamDown,uint8_t(1));REQUIRE(!f.spawn()&&!f.opens);}
    {Fake f;REQUIRE(f.spawn());f.tick();f.put(Fake::D+8,Uuid{{1}});f.tick();REQUIRE(!f.inserts);}
    {Fake f;f.complete();auto o=f.state.batches[0].actors[0];f.put(o.actor+sp::ActorLive,uint8_t(0));f.live.clear();REQUIRE(f.release()&&!f.releases&&f.state.batches[0].actors.empty());}
    {Fake f;f.complete();f.g.loaded=false;f.tick();f.us.clear();f.list();f.live.clear();f.g.loaded=true;REQUIRE(f.drop()&&!f.releases&&f.state.retired.empty());}
    // Live st2 (2026-12-25): a load that keeps the world (back to Sam from far away) leaves the pool and its live actors.
    // What still is the mod's own is given back, and only that: an id that finds somebody else's actor is not touched.
    {Fake f;f.req.count=3;f.complete();const auto u=f.state.batches[0].unit;f.g.loaded=false;f.tick();REQUIRE(f.state.retired.size()==1&&f.live.size()==3);
        f.g.loaded=true;f.g.porter=0x5678;f.tick();REQUIRE(f.release()&&f.releases==0);
        REQUIRE(f.drop()&&f.releases==3&&f.live.empty()&&f.unlists==1&&f.state.retired.empty());
        for(auto left:f.us)REQUIRE(left!=u);}
    {Fake f;f.req.count=2;f.complete();auto o=f.state.batches[0].actors[1];f.g.loaded=false;f.tick();f.live[o.id]=o.actor+0x4000;f.g.loaded=true;
        REQUIRE(!f.drop()&&f.releases==1&&f.live.count(o.id)==1&&!f.unlists&&f.state.retired.size()==1&&f.state.retired[0].actors.size()==1);}
    // Live sk1 crash: a locator whose OriginalUUID (+0x88) is not its ObjectUUID is never used, and a release of an actor
    // whose locator lost it is refused before the game's release.
    {Fake f;f.noOriginal=true;f.complete();REQUIRE(!f.inserts&&f.state.failure.find("OriginalUUID")!=std::string::npos&&f.destroys==1);}
    {Fake f;f.req.count=2;f.complete();auto o=f.state.batches[0].actors[1];f.put(o.locator+0x88,Uuid{});REQUIRE(!f.release()&&f.releases==0);}
    // Live big1: every MULE body takes 2 of the weapon system's 288 slots; bodies come BodyStep at a time while the pool
    // keeps SlotReserve free, and a request with no room for one body is refused with the reason.
    {Fake f;f.req.count=20;f.complete();REQUIRE(f.inserts==20&&f.cap(0)==BodyStep);
     f.bodies(0,2);f.tick();REQUIRE(f.cap(0)==2+BodyStep);
     f.slots(SlotReserve+3);f.bodies(0,4);f.tick();REQUIRE(f.cap(0)==5);              // one more body fits
     f.slots(SlotReserve);f.bodies(0,5);f.tick();REQUIRE(f.cap(0)==5&&f.logged.find("bodies held")!=std::string::npos);
     f.slots(WeaponSlotCount);f.tick();REQUIRE(f.cap(0)==5+BodyStep);}
    {Fake f;f.slots(SlotReserve+1);REQUIRE(!f.spawn()&&!f.opens&&f.state.failure.find("slot pool")!=std::string::npos);}
    // One round per game tick shares the budget between pools: 3 bodies fit, the first pool takes BodyStep, the second the rest.
    {Fake f;f.req.count=5;f.complete();f.complete();REQUIRE(f.state.batches.size()==2);
     f.slots(SlotReserve+6);auto s=f.sampler();slotRound(s);f.tick();slotRoundEnd();REQUIRE(f.cap(0)==BodyStep&&f.cap(1)==1);
     f.slots(SlotReserve+6);REQUIRE(bodiesThatFit(s)==3);}
    // With the overflow pool installed the 288 no longer bound bodies (BodyStep a call still), nor refuse requests.
    {setOverflow(true);Fake f;f.slots(SlotReserve+1);f.req.count=10;f.complete();REQUIRE(f.inserts==10&&f.cap(0)==BodyStep);
     f.bodies(0,2);f.slots(0);f.tick();REQUIRE(f.cap(0)==2+BodyStep);
     auto s=f.sampler();REQUIRE(bodiesThatFit(s)>=1000000u);slotRound(s);REQUIRE(bodiesThatFit(s)>=1000000u);slotRoundEnd();setOverflow(false);}
    // Live ov3: every MULE-family actor takes one of the MULE manager's 256 pool entries; a request beyond the room is
    // refused (before streaming, and again before the first insertion), with the reason.
    {Fake f;auto s=f.sampler();REQUIRE(poolRoom(s).free==256&&poolRoom(s).count==256&&poolRoom(s,SmallPool).count==160);
     f.used(240);REQUIRE(poolRoom(s).free==16&&actorsThatFit(s)==8);
     f.req.count=9;REQUIRE(!f.spawn()&&!f.opens&&f.state.failure.find("actor pool")!=std::string::npos);
     f.req.count=8;REQUIRE(f.spawn());f.used(250);f.tick();f.tick();REQUIRE(!f.inserts&&f.state.failure.find("actor pool")!=std::string::npos);}
    {Fake f;auto s=f.sampler();REQUIRE(registryRoom(s).used==-1);const auto reg=f.alloc(0x6000);f.put(Fake::B+ObjectRegistrySlot,reg);f.put(reg+RegistryCount,int32_t(1234));
     REQUIRE(registryRoom(s).used==1234&&registryRoom(s).capacity==3000);census(s,f.state,f.log());REQUIRE(f.logged.find("object registry 1234 of 3000")!=std::string::npos);}
    std::cout<<"muleat fake: passed (streaming, derived classes, 17 actors, ownership, world change, guards)\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
