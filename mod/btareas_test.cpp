// Game-free fake-memory tests of ordinary BT open-world lab commands (btareas.h).
#include "btareas.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include "../common/test_support.h"
using namespace mod::btareas;

namespace {
struct World {
    static constexpr uint64_t B=0x140000000ULL;
    static constexpr uint64_t Porter1=0x200000,Porter2=0x210000;
    static constexpr uint64_t G=0x300000,G2=0x308000,H=0x310000,J=0x318000,C=0x320000,M=0x330000,M2=0x338000,W=0x340000,SM=0x350000;
    static constexpr uint64_t AreaArr=0x360000,ActiveArr=0x361000,Area1=0x370000,Area2=0x371000;
    static constexpr uint64_t ClearedArr=0x380000;
    static constexpr uint64_t UnitArr=0x390000,GazerUnit=0x3a0000,JellyUnit=0x3a1000;
    static constexpr uint64_t GazerActors=0x3b0000,GazerA0=0x3b1000,GazerA1=0x3b2000,GazerRes=0x3b8000;
    static constexpr uint64_t JellyActors=0x3c0000,JellyA0=0x3c1000,JellyRes=0x3c8000;
    static constexpr uint64_t BodyHandle=0x3d0000,BodyEntry=0x3d1000,BodyObj=0x3d2000,BodyLocStr=0x3d3000;
    static constexpr uint64_t DerivedSceneVt=0x3d99000,DerivedSceneFn=0x100100,DerivedSceneType=0x4b29900;
    static constexpr uint64_t OtherTypeFn=0x100200,OtherTypeDesc=0x4b29f00;
    static constexpr uint64_t GazerActorVt=0x3da5100,GazerSetupRva=mod::game::CatcherNative::GazerSetup;
    static constexpr uint64_t JellyActorVt=0x3da8100,JellySetupRva=mod::game::CatcherNative::JellySetup;

    std::map<uint64_t,uint8_t> mem;
    unsigned rainCalls=0;float lastRainLifetime=0.f;uint64_t lastOwner=0;Vec3 lastRainAt{};float lastRainRadius=0.f;
    unsigned insertCalls=0,releaseCalls=0;uint64_t lastConfig=1;
    bool insertFails=false,lookupWrongPool=false,releaseFails=false,pokeFails=false;
    std::map<uint32_t,uint64_t> nativeLookup;

    template<class T> void put(uint64_t at,const T& v){
        const auto* p=reinterpret_cast<const uint8_t*>(&v);
        for(size_t i=0;i<sizeof(T);++i)mem[at+i]=p[i];
    }
    template<class T> T get(uint64_t at) const {
        T v{};auto* p=reinterpret_cast<uint8_t*>(&v);
        for(size_t i=0;i<sizeof(T);++i){auto it=mem.find(at+i);if(it!=mem.end())p[i]=it->second;}
        return v;
    }
    void putBytes(uint64_t at,const void* src,size_t n){
        const auto* p=static_cast<const uint8_t*>(src);
        for(size_t i=0;i<n;++i)mem[at+i]=p[i];
    }
    void putStr(uint64_t at,const std::string& s){putBytes(at,s.c_str(),s.size()+1);}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)mem[at+i]=0;}
    bool read(uint64_t at,void* dst,size_t n) const {
        auto* p=static_cast<uint8_t*>(dst);
        for(size_t i=0;i<n;++i){auto it=mem.find(at+i);if(it==mem.end())return false;p[i]=it->second;}
        return true;
    }
    mod::discovery::Sampler sampler() const {mod::discovery::Sampler s([this](uint64_t a,void* p,size_t n){return read(a,p,n);},B);s.sections.push_back({B,0x3b00000,true});return s;}   // the pinned code (codepins.h checks it lies in an executable section)

    // Install a getter function `lea rax,[rip+disp32]; ret` at fnRva returning typeRva.
    void installTypeGetter(uint64_t vtRva,uint64_t fnRva,uint64_t typeRva,uint16_t id,uint16_t range){
        put(B+vtRva,B+fnRva);
        const int32_t disp=int32_t(int64_t(B+typeRva)-int64_t(B+fnRva+7));
        uint8_t code[8]={0x48,0x8d,0x05,0,0,0,0,0xc3};
        std::memcpy(code+3,&disp,4);
        putBytes(B+fnRva,code,8);
        put(B+typeRva+mod::game::RTTI::TypeId,id);
        put(B+typeRva+mod::game::RTTI::TypeRange,range);
    }

    World(){
        // Weather & actor pinned prologues.
        const uint8_t rainBytes[32]={0x48,0x83,0xec,0x48,0x0f,0xb6,0x44,0x24,0x78,0xc5,0xfa,0x10,0x05,0x97,0xa3,0xd7,
                                     0x00,0x88,0x44,0x24,0x38,0x48,0x8b,0x44,0x24,0x70,0x48,0x89,0x44,0x24,0x30,0xc6};
        const uint8_t clearBytes[32]={0x48,0x83,0xec,0x48,0x0f,0xb6,0x44,0x24,0x78,0xc5,0xfa,0x10,0x05,0xe3,0x2f,0xd7,
                                      0x00,0x88,0x44,0x24,0x38,0x48,0x8b,0x44,0x24,0x70,0x48,0x89,0x44,0x24,0x30,0xc6};
        const uint8_t insBytes[16]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48};
        const uint8_t byIdBytes[16]={0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83};
        const uint8_t relBytes[16]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48};
        putBytes(B+WeatherRainFn,rainBytes,32);
        putBytes(B+WeatherClearFn,clearBytes,32);
        putBytes(B+GenericInsertFn,insBytes,16);
        putBytes(B+mod::game::GameActorManager::ActorById,byIdBytes,16);
        putBytes(B+ActorReleaseFn,relBytes,16);

        // Reflection descriptors: Scene base [100..110], DerivedScene id=105, Unrelated id=200.
        put(B+SceneTypeDesc+mod::game::RTTI::TypeId,uint16_t(100));
        put(B+SceneTypeDesc+mod::game::RTTI::TypeRange,uint16_t(10));
        installTypeGetter(DerivedSceneVt,DerivedSceneFn,DerivedSceneType,105,0);
        installTypeGetter(0x3d99100,OtherTypeFn,OtherTypeDesc,200,0);

        // Managers.
        put(B+mod::game::GazerManager::Slot,G);zero(G,0x400);put(G,B+0x3d99100);
        put(G+mod::game::GazerManager::Timefall,uint8_t(0));put(G+mod::game::GazerManager::IdCount,int32_t(1));
        put(G+mod::game::GazerManager::AreaCount,int32_t(2));put(G+mod::game::GazerManager::Areas,AreaArr);
        put(G+mod::game::GazerManager::Active,int32_t(1));put(G+GazerActiveAreaArray,ActiveArr);
        put(AreaArr,Area1);put(AreaArr+8,Area2);
        put(ActiveArr,Area1); // Area1 is active, Area2 is inactive!

        // Area1: active, derived Scene class at (668, 252, 175) r=250.
        zero(Area1,0x300);put(Area1,B+DerivedSceneVt);
        put(Area1+AreaPosition,Vec3{668.0,252.0,175.0});put(Area1+AreaRadius,250.f);
        put(Area1+AreaFlag,uint8_t(1));put(Area1+AreaUuid,Uuid{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16});
        put(Area1+AreaStream,uint8_t(2));put(Area1+AreaActive,uint8_t(1));
        // Area2: inactive, unrelated vtable at (1500, 1500, 100) r=200.
        zero(Area2,0x300);put(Area2,B+0x3d99100);
        put(Area2+AreaPosition,Vec3{1500.0,1500.0,100.0});put(Area2+AreaRadius,200.f);
        put(Area2+AreaFlag,uint8_t(0));put(Area2+AreaUuid,Uuid{2,2,3,4,5,6,7,8,9,10,11,12,13,14,15,17});

        put(B+mod::game::HunterManager::Slot,H);zero(H,0x200);put(H,B+0x3d99100);put(H+mod::game::HunterManager::CrowdWeak,uint64_t(0));
        put(B+mod::game::DSCatcherJellyfishManager::Slot,J);zero(J,0x200);put(J,B+0x3d99100);
        put(B+mod::game::DSCatcherManager::Slot,C);zero(C,0x400);put(C+mod::game::DSCatcherManager::TerritoryCount,int32_t(1));
        put(C+mod::game::DSCatcherManager::ClearedCount,int32_t(0));put(C+mod::game::DSCatcherManager::Cleared,ClearedArr);
        put(B+WeatherStateSlot,W);zero(W,0x100);
        put(B+StreamManagerSlot,SM);zero(SM,0x100);

        // Actor manager & units.
        put(B+mod::game::GameActorManager::Slot,M);zero(M,0x500);
        put(M+mod::game::GameActorManager::UnitCount,int32_t(2));put(M+mod::game::GameActorManager::Units,UnitArr);
        put(UnitArr,GazerUnit);put(UnitArr+8,JellyUnit);

        // Gazer unit vtable & setup.
        put(B+mod::game::DSGazerGameActorUnit::Vtable+UnitInsertSlot,B+GenericInsertFn);
        put(B+mod::game::DSGazerGameActorUnit::Vtable+UnitKindSlot,B+0x19be000);
        put(B+GazerActorVt+ActorSetupSlot,B+GazerSetupRva);
        zero(GazerUnit,0x100);put(GazerUnit,B+mod::game::DSGazerGameActorUnit::Vtable);
        put(GazerUnit+mod::game::GameActorUnit::FirstId,uint32_t(0));put(GazerUnit+mod::game::GameActorUnit::ActorCount,uint32_t(2));
        put(GazerUnit+mod::game::GameActorUnit::Actors,GazerActors);put(GazerUnit+mod::game::GameActorUnit::Resource,GazerRes);
        put(GazerActors,GazerA0);put(GazerActors+8,GazerA1);
        zero(GazerA0,0x200);put(GazerA0,B+GazerActorVt);put(GazerA0+mod::game::GameActor::Id,uint32_t((5u<<13)|0));put(GazerA0+mod::game::GameActor::Live,uint8_t(1));put(GazerA0+mod::game::GameActor::Lod,uint32_t(2));
        zero(GazerA1,0x200);put(GazerA1,B+GazerActorVt);put(GazerA1+mod::game::GameActor::Id,uint32_t((5u<<13)|1));put(GazerA1+mod::game::GameActor::Live,uint8_t(0));
        // Gazer unit resource with loaded body stream.
        zero(GazerRes,0x100);put(GazerRes,B+0x3d99100);put(GazerRes+GazerDefaultConfig,uint64_t(0x3b9000));put(GazerRes+GazerStrayConfig,uint64_t(0x3b9800));put(GazerRes+mod::game::BtUnitResource::Pool,uint32_t(2));put(GazerRes+mod::game::BtUnitResource::Entities,uint32_t(2));
        put(GazerRes+mod::game::BtUnitResource::Original,Uuid{0xaa,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15});
        put(GazerRes+mod::game::BtUnitResource::Body,BodyHandle);
        put(BodyHandle,BodyEntry);put(BodyHandle+8,(uint64_t(0xf9)<<52)|SM);
        zero(BodyEntry,0x40);put(BodyEntry,BodyLocStr);put(BodyEntry+EntryObject,BodyObj);
        putStr(BodyLocStr,"ds/entities/npc/gazers/pe_gazer");

        // Jellyfish unit.
        put(B+mod::game::DSCatcherJellyfishGameActorUnit::Vtable+UnitInsertSlot,B+GenericInsertFn);
        put(B+mod::game::DSCatcherJellyfishGameActorUnit::Vtable+UnitKindSlot,B+0x19be010);
        put(B+JellyActorVt+ActorSetupSlot,B+JellySetupRva);
        zero(JellyUnit,0x100);put(JellyUnit,B+mod::game::DSCatcherJellyfishGameActorUnit::Vtable);
        put(JellyUnit+mod::game::GameActorUnit::FirstId,uint32_t(0));put(JellyUnit+mod::game::GameActorUnit::ActorCount,uint32_t(1));
        put(JellyUnit+mod::game::GameActorUnit::Actors,JellyActors);put(JellyUnit+mod::game::GameActorUnit::Resource,JellyRes);
        put(JellyActors,JellyA0);
        zero(JellyA0,0x200);put(JellyA0,B+JellyActorVt);put(JellyA0+mod::game::GameActor::Id,uint32_t((6u<<13)|0));put(JellyA0+mod::game::GameActor::Live,uint8_t(0));
        zero(JellyRes,0x100);put(JellyRes,B+0x3d99100);put(JellyRes+mod::game::BtUnitResource::Pool,uint32_t(1));put(JellyRes+mod::game::BtUnitResource::Entities,uint32_t(1));
        put(JellyRes+mod::game::BtUnitResource::Body,BodyHandle);
    }

    Api api(){
        Api a;
        a.rain=[this](const Vec3& at,float r,float life,uint64_t owner){
            ++rainCalls;lastRainAt=at;lastRainRadius=r;lastRainLifetime=life;lastOwner=owner;return owner!=0;
        };
        a.poke=[this](uint64_t at,const void* from,size_t n){
            if(pokeFails)return true; // pretend write succeeded without changing memory -> readback mismatch!
            putBytes(at,from,n);return true;
        };
        a.insert=[this](uint64_t unit,const Vec3& at,uint64_t config,uint32_t& outId){
            ++insertCalls;lastConfig=config;
            if(insertFails)return false;
            const uint32_t pool=get<uint32_t>(unit+mod::game::GameActorUnit::ActorCount);
            const uint64_t arr=get<uint64_t>(unit+mod::game::GameActorUnit::Actors);
            for(uint32_t i=0;i<pool;++i){
                const uint64_t actor=get<uint64_t>(arr+8*uint64_t(i));
                if(actor&&get<uint8_t>(actor+mod::game::GameActor::Live)==0){
                    put(actor+mod::game::GameActor::Live,uint8_t(1));
                    put(actor+mod::game::GameActor::Place,at);
                    outId=get<uint32_t>(actor+mod::game::GameActor::Id);
                    nativeLookup[outId]=lookupWrongPool?0x999900:actor;
                    return true;
                }
            }
            return false;
        };
        a.findActor=[this](uint32_t id){
            auto it=nativeLookup.find(id);return it==nativeLookup.end()?uint64_t(0):it->second;
        };
        a.releaseActor=[this](uint32_t id){
            ++releaseCalls;
            if(releaseFails)return false;
            auto it=nativeLookup.find(id);
            if(it==nativeLookup.end())return false;
            const uint64_t actor=it->second;
            if(actor!=0x999900)put(actor+mod::game::GameActor::Live,uint8_t(0));
            nativeLookup.erase(it);
            return true;
        };
        return a;
    }
};

Gate openGate(){return {true,true,true,true,false,false,false};}

void testParseAndGate(){
    REQUIRE(parse("btinv s","s")&&parse("btinv s","s")->verb==Verb::Inv);
    REQUIRE(parse("btarea_state s","s")&&parse("btarea_state s","s")->verb==Verb::AreaState);
    REQUIRE(parse("btarea_drop s","s")&&parse("btarea_drop s","s")->verb==Verb::AreaDrop);
    REQUIRE(parse("btrelease s","s")&&parse("btrelease s","s")->verb==Verb::Release);
    REQUIRE(!parse("btinv wrong","s")&&!parse("btinv s","")&&!parse("btinv","s"));

    auto a=parse("btarea 100 200 50 120 3 move force s","s");
    REQUIRE(a&&a->verb==Verb::Area&&a->at[0]==100.0&&a->radius==120.f&&a->density==3&&a->move&&a->force);
    REQUIRE(!parse("btarea 100 200 50 5 s","s"));       // radius below MinRadius
    REQUIRE(!parse("btarea 100 200 50 600 s","s"));     // radius above MaxRadius
    REQUIRE(!parse("btarea 200000 0 0 100 s","s"));     // coord out of bounds
    REQUIRE(!parse("btarea nan 0 0 100 s","s"));

    auto t=parse("btat gazer 10 20 30 s","s");
    REQUIRE(t&&t->verb==Verb::At&&t->kind==Kind::Gazer&&!t->force);
    auto tf=parse("btat jellyfish 10 20 30 force s","s");
    REQUIRE(tf&&tf->kind==Kind::Jellyfish&&tf->force);
    auto th=parse("btat hands 10 20 30 s","s");
    REQUIRE(th&&th->kind==Kind::Hands);
    auto thu=parse("btat hunter 10 20 30 s","s");
    REQUIRE(thu&&thu->kind==Kind::Hands);
    REQUIRE(!parse("btat catcher 10 20 30 s","s"));
    REQUIRE(!parse("btat gazer 200000 0 0 s","s"));

    Gate g=openGate();
    REQUIRE(refusal(g,Verb::Area).empty());
    g.lab=false;REQUIRE(!refusal(g,Verb::Inv).empty());
    g=openGate();g.thread=false;REQUIRE(!refusal(g,Verb::Inv).empty());
    g=openGate();g.loaded=false;REQUIRE(!refusal(g,Verb::AreaDrop).empty());
    g=openGate();g.inEvent=true;REQUIRE(!refusal(g,Verb::Area).empty()&&refusal(g,Verb::AreaDrop).empty());
    g=openGate();g.riding=true;REQUIRE(!refusal(g,Verb::At).empty()&&refusal(g,Verb::Release).empty());
    g=openGate();g.inWorld=false;REQUIRE(!refusal(g,Verb::Area).empty()&&refusal(g,Verb::Inv).empty());
    g=openGate();g.lab=false;g.job=true;REQUIRE(refusal(g,Verb::Area).empty());   // a job caller needs no lab
    REQUIRE(parse("btarea 100 200 50 100 2000 s","s")&&!parse("btarea 100 200 50 100 9000 s","s"));   // no density cap below the pool bound
}

void testDerivedAndInv(){
    World w;auto s=w.sampler();
    REQUIRE(isDerivedFrom(s,World::Area1,SceneTypeDesc));
    REQUIRE(!isDerivedFrom(s,World::Area2,SceneTypeDesc));
    auto snap=readSnapshot(s);
    REQUIRE(snap.areas.size()==2&&snap.areas[0].sceneDerived&&snap.areas[0].active&&!snap.areas[1].sceneDerived&&!snap.areas[1].active);
    REQUIRE(snap.units.size()==2&&snap.units[0].kind==Kind::Gazer&&snap.units[0].insertRva==GenericInsertFn);
    REQUIRE(snap.units[0].freeActor==World::GazerA1&&snap.units[0].freeActorSetupRva==World::GazerSetupRva);
    Holder h;std::string logged;
    REQUIRE(h.run(s,World::Porter1,1000,*parse("btinv s","s"),openGate(),w.api(),[&](const std::string& r){logged+=r;}));
    REQUIRE(logged.find("sceneDerived=yes")!=std::string::npos&&logged.find("0x2dcff20")!=std::string::npos);
}

void testAreaRainClearedMoveAndDrop(){
    // Cleared sphere refusal.
    {World w;w.put(World::C+mod::game::DSCatcherManager::ClearedCount,int32_t(1));
     w.put(World::ClearedArr,std::array<float,4>{100.f,200.f,80.f,120.f});
     auto s=w.sampler();Holder h;
     REQUIRE(!h.run(s,World::Porter1,1000,*parse("btarea 110 210 50 100 s","s"),openGate(),w.api(),{}));
     REQUIRE(!h.areaActive()&&w.rainCalls==0);}

    // Pin mismatch refusal.
    {World w;w.put(World::B+WeatherRainFn,uint8_t(0x90));auto s=w.sampler();Holder h;
     REQUIRE(!h.run(s,World::Porter1,1000,*parse("btarea 670 250 175 100 s","s"),openGate(),w.api(),{}));
     REQUIRE(!h.areaActive()&&w.rainCalls==0);}

    // Existing covering BT area: rain only, no mutation, second btarea refused, renewal cadence, drop expires rain.
    {World w;auto s=w.sampler();Holder h;auto api=w.api();
     REQUIRE(h.run(s,World::Porter1,1000,*parse("btarea 670 250 175 100 s","s"),openGate(),api,{}));
     REQUIRE(h.areaActive()&&h.area().area==World::Area1&&w.rainCalls==1&&w.lastRainLifetime==RainLifetime&&w.lastOwner==h.ownerKey());
     REQUIRE(!h.run(s,World::Porter1,2000,*parse("btarea 670 250 175 100 s","s"),openGate(),api,{})); // already active
     h.tick(s,World::Porter1,5000,openGate(),api,{});
     REQUIRE(w.rainCalls==1); // before RenewMs
     h.tick(s,World::Porter1,1000+RenewMs,openGate(),api,{});
     REQUIRE(w.rainCalls==2); // renewed at RenewMs
     REQUIRE(h.run(s,World::Porter1,20000,*parse("btarea_drop s","s"),openGate(),api,{}));
     REQUIRE(!h.areaActive()&&w.rainCalls==3&&w.lastRainLifetime==RainExpire);}

    // `move` is refused (not verified): nothing written, no rain, no area.
    {World w;auto s=w.sampler();Holder h;std::string logged;
     const Vec3 before=w.get<Vec3>(World::Area2+AreaPosition);
     REQUIRE(!h.run(s,World::Porter1,1000,*parse("btarea 3000 3000 50 120 move s","s"),openGate(),w.api(),[&](const std::string& r){logged+=r;}));
     REQUIRE(!h.areaActive()&&w.rainCalls==0&&logged.find("not verified")!=std::string::npos);
     REQUIRE(w.get<Vec3>(World::Area2+AreaPosition)==before);}

    // Two Holders keep their own rain records (each its own owner key).
    {World w;auto s=w.sampler();Holder h1,h2;auto api=w.api();
     REQUIRE(h1.run(s,World::Porter1,1000,*parse("btarea 670 250 175 100 s","s"),openGate(),api,{}));
     const uint64_t k1=w.lastOwner;
     REQUIRE(h2.place(s,World::Porter1,1000,Vec3{3000,3000,50},120,0,openGate(),api,{}));
     REQUIRE(w.lastOwner!=k1&&w.lastOwner==h2.ownerKey()&&k1==h1.ownerKey());}
}

void testSingleBtsAndWorldReset(){
    // Hands always refused with the explicit binary-gap reason (not accidental missing-unit fallback).
    {World w;auto s=w.sampler();Holder h;std::string logged;
     REQUIRE(!h.run(s,World::Porter1,1000,*parse("btat hands 10 20 30 force s","s"),openGate(),w.api(),[&](const std::string& r){logged+=r;}));
     REQUIRE(w.insertCalls==0&&logged.find("not verified")!=std::string::npos);}

    // A gazer resource without a DefaultConfig is refused (the gazer would be a stray one, released at once).
    {World w;w.put(World::GazerRes+GazerDefaultConfig,uint64_t(0));auto s=w.sampler();Holder h;
     REQUIRE(!h.run(s,World::Porter1,1000,*parse("btat gazer 10 20 30 s","s"),openGate(),w.api(),{}));
     REQUIRE(w.insertCalls==0);}

    // A free actor whose setup is not the one read in ds.exe is refused.
    {World w;w.put(World::B+World::GazerActorVt+ActorSetupSlot,World::B+0x2991234);auto s=w.sampler();Holder h;std::string logged;
     REQUIRE(!h.run(s,World::Porter1,1000,*parse("btat gazer 10 20 30 s","s"),openGate(),w.api(),[&](const std::string& r){logged+=r;}));
     REQUIRE(w.insertCalls==0&&h.owned().empty()&&logged.find("not verified")!=std::string::npos);}

    // The typed API spawns without `force` and without the lab (a job caller); the gazer resource's R+0x24 is raised
    // by one per owned gazer and put back after the release.
    {World w;auto s=w.sampler();Holder h;auto api=w.api();Gate g=openGate();g.lab=false;g.job=true;
     REQUIRE(w.get<uint32_t>(World::GazerRes+mod::game::BtUnitResource::Entities)==2);
     REQUIRE(h.spawn(s,World::Porter1,1000,Kind::Gazer,Vec3{10,20,30},g,api,{}));
     REQUIRE(w.lastConfig==0x3b9000);   // DefaultConfig, not a stray gazer
     REQUIRE(h.owned().size()==1&&w.get<uint32_t>(World::GazerRes+mod::game::BtUnitResource::Entities)==3&&h.raise().written==3);
     REQUIRE(h.releaseAll(s,World::Porter1,1100,g,api,{}));
     REQUIRE(h.owned().empty()&&w.get<uint32_t>(World::GazerRes+mod::game::BtUnitResource::Entities)==2&&!h.raise().resource);}

    // Wrong unit vt[+0x28] refused.
    {World w;w.put(World::B+mod::game::DSGazerGameActorUnit::Vtable+UnitInsertSlot,World::B+0x1111111);auto s=w.sampler();Holder h;
     REQUIRE(!h.run(s,World::Porter1,1000,*parse("btat gazer 10 20 30 force s","s"),openGate(),w.api(),{}));
     REQUIRE(w.insertCalls==0);}

    // Unloaded body stream refused.
    {World w;w.put(World::BodyHandle+8,World::SM);auto s=w.sampler();Holder h;
     REQUIRE(!h.run(s,World::Porter1,1000,*parse("btat gazer 10 20 30 force s","s"),openGate(),w.api(),{}));
     REQUIRE(w.insertCalls==0);}

    // Post-insert wrong-pool lookup triggers immediate release & refusal.
    {World w;w.lookupWrongPool=true;auto s=w.sampler();Holder h;
     REQUIRE(!h.run(s,World::Porter1,1000,*parse("btat gazer 10 20 30 force s","s"),openGate(),w.api(),{}));
     REQUIRE(w.insertCalls==1&&w.releaseCalls==1&&h.owned().empty());}

    // Force spawn gazer + jellyfish, verify release failure retains ownership, then clean release.
    {World w;auto s=w.sampler();Holder h;auto api=w.api();
     REQUIRE(h.run(s,World::Porter1,1000,*parse("btat gazer 10 20 30 force s","s"),openGate(),api,{}));
     REQUIRE(h.run(s,World::Porter1,1100,*parse("btat jellyfish 15 25 35 force s","s"),openGate(),api,{}));
     REQUIRE(w.lastConfig==0);
     REQUIRE(h.owned().size()==2);
     w.releaseFails=true;
     REQUIRE(!h.run(s,World::Porter1,1200,*parse("btrelease s","s"),openGate(),api,{}));
     REQUIRE(h.owned().size()==2); // ownership kept when release unverified
     w.releaseFails=false;
     REQUIRE(h.run(s,World::Porter1,1300,*parse("btrelease s","s"),openGate(),api,{}));
     REQUIRE(h.owned().empty()&&w.get<uint8_t>(World::GazerA1+mod::game::GameActor::Live)==0&&w.get<uint8_t>(World::JellyA0+mod::game::GameActor::Live)==0);}

    // World change forgets moved area and owned actors WITHOUT writing to old area or releasing old ids!
    {World w;auto s=w.sampler();Holder h;auto api=w.api();
     REQUIRE(h.run(s,World::Porter1,1000,*parse("btarea 670 250 175 120 1 force s","s"),openGate(),api,{}));
     REQUIRE(h.areaActive()&&h.owned().size()==1&&w.get<uint32_t>(World::GazerRes+mod::game::BtUnitResource::Entities)==3);
     const unsigned relBefore=w.releaseCalls;
     h.tick(s,World::Porter2,2000,openGate(),api,{});
     REQUIRE(!h.areaActive()&&h.owned().empty()&&h.worldResets()==1);
     REQUIRE(w.releaseCalls==relBefore); // never released old id in new world
     REQUIRE(w.get<uint32_t>(World::GazerRes+mod::game::BtUnitResource::Entities)==3);} // the raise is forgotten, not written back in another world
}
}

// The hands: the game's crowd request asked with the point, the radius 45, once; refused while a crowd is held, with
// a code site that differs, or without the gate; given back by the give-back call.
void testHands(){
    World w;const uint64_t B=World::B,H=0x30000000ULL;
    w.putBytes(B+HuntersRequest,HuntersRequestBytes.data(),16);w.putBytes(B+HuntersDismiss,HuntersDismissBytes.data(),16);
    w.put<uint64_t>(B+mod::game::HunterManager::Slot,H);w.zero(H,0x200);
    Gate g;g.job=true;g.thread=true;g.loaded=true;g.inWorld=true;
    std::vector<std::string> calls;std::string logged;auto log=[&](const std::string& r){logged+=r;};
    HandsApi api;api.request=[&](uint64_t m,const Vec3& at,float r,bool){calls.push_back("request");REQUIRE(m==H&&r==45.f&&at[0]==10);w.put<uint64_t>(H+HuntersHeld,0x5000);};
    api.dismiss=[&](uint64_t m){calls.push_back("dismiss");REQUIRE(m==H);w.put<uint64_t>(H+HuntersHeld,0);};
    api.weakSet=[&](uint64_t ref,uint64_t target){calls.push_back("weak");w.put<uint64_t>(ref,target);};
    auto s=w.sampler();
    // Attached as the game's own chain has it (live hw3: H+0x140 names the crowd), detached before the give-back.
    REQUIRE(handsAt(s,{10,20,30},g,api,log)&&calls.size()==2&&calls[1]=="weak"&&huntersHeld(s)==0x5000&&huntersAttached(s)==0x5000);
    w.put<uint64_t>(H+mod::game::HunterManager::CrowdWeak,0);REQUIRE(!handsAt(s,{10,20,30},g,api,log)&&calls.size()==2);w.put<uint64_t>(H+mod::game::HunterManager::CrowdWeak,0x5000);   // one crowd held at a time
    REQUIRE(handsRelease(s,g,api,log)&&calls.back()=="dismiss"&&calls[2]=="weak"&&!huntersHeld(s)&&!huntersAttached(s));
    REQUIRE(handsRelease(s,g,api,log)&&calls.size()==4);         // nothing held: nothing asked
    Gate off=g;off.thread=false;REQUIRE(!handsAt(s,{10,20,30},off,api,log)&&calls.size()==4);
    w.put<uint64_t>(H+mod::game::HunterManager::CrowdWeak,0x7000);REQUIRE(!handsAt(s,{10,20,30},g,api,log)&&calls.size()==4);w.put<uint64_t>(H+mod::game::HunterManager::CrowdWeak,0);   // the game's catch has one
    w.put<uint8_t>(B+HuntersRequest+3,0x90);s=w.sampler();REQUIRE(!handsAt(s,{10,20,30},g,api,log)&&calls.size()==4&&logged.find("0x29b8b50")!=std::string::npos);
}
// huntNear: the nearest hunting gazer (+0x24 2) put 2 m from the porter (its three place copies); none hunting: refused.
void testHuntNear(){
    World w;const uint64_t B=World::B,M=0x31000000ULL,UA=M+0x1000,U=M+0x2000,ACT=M+0x3000,G1=M+0x4000,G2=M+0x5000;
    w.put<uint64_t>(B+mod::game::GameActorManager::Slot,M);w.zero(M,0x500);w.put<int32_t>(M+0x440,1);w.put<uint64_t>(M+0x448,UA);w.put<uint64_t>(UA,U);
    w.zero(U,0x100);w.put<uint64_t>(U,B+mod::game::DSGazerGameActorUnit::Vtable);w.put<uint32_t>(U+mod::game::GameActorUnit::ActorCount,2);w.put<uint64_t>(U+mod::game::GameActorUnit::Actors,ACT);w.put<uint64_t>(ACT,G1);w.put<uint64_t>(ACT+8,G2);
    for(uint64_t g:{G1,G2}){w.zero(g,0x200);w.put<uint8_t>(g+mod::game::GameActor::Live,1);}
    w.put<Vec3>(G1+mod::game::GameActor::Place,Vec3{110,0,5});w.put<Vec3>(G2+mod::game::GameActor::Place,Vec3{150,0,5});w.put<uint32_t>(G2+GazerState,2);   // the nearer one does not hunt
    Gate g;g.job=true;g.thread=true;g.loaded=true;g.inWorld=true;std::string logged;
    auto poke=[&](uint64_t at,const void* p,size_t n){w.putBytes(at,p,n);};auto s=w.sampler();
    REQUIRE(huntNear(s,{100,0,6},g,poke,[&](const std::string& r){logged+=r;}));
    REQUIRE(w.get<Vec3>(G2+mod::game::GameActor::Place)==(Vec3{102,0,6})&&w.get<Vec3>(G2+GazerPlaceCopy)==(Vec3{102,0,6})&&w.get<Vec3>(G2+GazerPlaceCopy2)==(Vec3{102,0,6})&&w.get<Vec3>(G1+mod::game::GameActor::Place)==(Vec3{110,0,5}));
    // The registered area holding a point (hands need one).
    {const uint64_t G=0x32000000ULL,AA=G+0x1000,A=G+0x2000;w.put<uint64_t>(B+mod::game::GazerManager::Slot,G);w.zero(G,0x400);
     w.put<int32_t>(G+mod::game::GazerManager::AreaCount,1);w.put<uint64_t>(G+mod::game::GazerManager::Areas,AA);w.put<uint64_t>(AA,A);w.zero(A,0x300);
     w.put<Vec3>(A+AreaPosition,Vec3{668,252,160});w.put<float>(A+AreaRadius,80.f);s=w.sampler();
     REQUIRE(registeredAreaAt(s,{680,252,175})==A&&!registeredAreaAt(s,{900,252,175}));
     // Hands on demand: inside an area the hunting gazer comes to 2 m of the point; outside one, refused; none hunting, wait.
     const uint64_t A2=G+0x2400;w.put<int32_t>(G+mod::game::GazerManager::AreaCount,2);w.put<uint64_t>(AA+8,A2);w.zero(A2,0x300);
     w.put<Vec3>(A2+AreaPosition,Vec3{100,0,0});w.put<float>(A2+AreaRadius,80.f);s=w.sampler();
     auto r=handsByHunter(s,{120,0,6},g,poke,nullptr);
     REQUIRE(r.call==HandsCall::Moved&&r.actor==G2&&w.get<Vec3>(G2+mod::game::GameActor::Place)==(Vec3{122,0,6})&&handsGoing(w.sampler(),G2));
     r=handsByHunter(w.sampler(),{300,0,6},g,poke,nullptr);REQUIRE(r.call==HandsCall::NoArea&&r.why==HandsNoArea&&w.get<Vec3>(G2+mod::game::GameActor::Place)==(Vec3{122,0,6}));
     w.put<uint32_t>(G2+GazerState,0);s=w.sampler();
     r=handsByHunter(s,{120,0,6},g,poke,nullptr);REQUIRE(r.call==HandsCall::NoHunter&&r.why==HandsNoHunter&&!handsGoing(s,G2));}
    REQUIRE(!huntNear(s,{100,0,6},g,poke,[&](const std::string& r){logged+=r;})&&logged.find("no live gazer in its hunting state")!=std::string::npos);
}
int main(){
    testHuntNear();
    testHands();
    testParseAndGate();
    testDerivedAndInv();
    testAreaRainClearedMoveAndDrop();
    testSingleBtsAndWorldReset();
    std::cout<<"btareas_test ok\n";
    return 0;
}
