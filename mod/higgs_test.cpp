// Higgs lab lifecycle against fake memory; native code never executes in this test.
#include <tuple>
#include "spawners.h"
#include "bodypool.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
using namespace mod::spawners;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"Higgs oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
constexpr uint64_t B=0x140000000,M=0x20000000,U=M+0x1000,R=M+0x2000,A=M+0x3000,Config=M+0x4000,
    H=M+0x5000,E=M+0x6000,Body=M+0x7000,Entity=M+0x8000,Dep=M+0x9000,Node=M+0xa000,Fallback=M+0xb000,
    Units=M+0xc000,Actors=M+0xd000,Array=M+0xe000,Getter=B+0x1100000,
    // The weapon system: parameters 0 (None), 0x3c (rifle: magazine 5 -> projectile 9 -> attack 0x77, an entity resource) and 0x4e (knife).
    WS=M+0x30000,WTab=M+0x31000,WNone=M+0x32000,WRifle=M+0x33000,WKnife=M+0x34000,WMag=M+0x35000,WProj=M+0x36000,WAtk=M+0x37000,WEnt=M+0x38000,WBytes=M+0x39000,
    LocSet=M+0x60000,LocRows=M+0x61000;
struct Fake {
    std::map<uint64_t,uint8_t> mem;uint64_t next=M+0x100000;
    template<class T> void put(uint64_t at,T value){write(at,&value,sizeof value);}
    void write(uint64_t at,const void* value,size_t n){for(size_t i=0;i<n;++i)mem[at+i]=static_cast<const uint8_t*>(value)[i];}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)mem[at+i]=0;}
    template<class T> T get(uint64_t at){T v{};for(size_t i=0;i<sizeof v;++i)reinterpret_cast<uint8_t*>(&v)[i]=mem[at+i];return v;}
    mod::discovery::Sampler sampler(){return mod::discovery::Sampler([this](uint64_t at,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(at+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},B);}
    void type(uint64_t vt,uint64_t descriptor){uint64_t fn=Getter+(vt&0xffff);put<uint64_t>(B+vt,fn);
        uint8_t bytes[8]={0x48,0x8d,0x05,0,0,0,0,0xc3};int32_t d=int32_t(B+descriptor-(fn+7));std::memcpy(bytes+3,&d,4);write(fn,bytes,8);}
    void object(uint64_t at,uint64_t vt){zero(at,0x200);put<uint64_t>(at,B+vt);put<uint32_t>(at+RefCount,3);}
    void array(uint64_t owner,uint64_t off,uint64_t data,const std::vector<uint64_t>& objects){
        put<uint32_t>(owner+off,uint32_t(objects.size()));put<uint32_t>(owner+off+4,uint32_t(objects.size()));put<uint64_t>(owner+off+8,data);
        for(size_t i=0;i<objects.size();++i)put<uint64_t>(data+8*i,objects[i]);}
};
HiggsContext replay(){HiggsContext c;c.gate={true,true,true,false,false,true};c.replay=1;c.replayPending=false;c.missionKnown=true;c.mission20615=true;return c;}
HiggsContext world(){auto c=replay();c.replay=0;c.mission20615=false;c.settledWorld=true;return c;}
struct Test {
    Fake f;HiggsState state;HiggsContext context=replay();int inserts=0,lists=0,unlists=0,releases=0,links=0,frees=0;
    int clonesCreated=0,clonesDestroyed=0,cloneLists=0,cloneUnlists=0,locatorsCreated=0;
    bool refWorks=true,releaseWorks=true,badSetup=false,badId=false,throws=false,unlistWorks=true,slotWorks=true,registerWorks=true,insertDropsWeapon=false;
    bool withClone=false,simLocatorSet=false,badCloneUuid=false,badCloneOrigUuid=false,releaseLeavesBody=false;
    std::vector<uint64_t> givenBack;   // units whose pending list holds a body a released Higgs gave back
    void bodiesGivenBack(){for(auto u:givenBack)f.put<int32_t>(u+mod::bodypool::UnitPendingCount,0);givenBack.clear();}
    std::string sweep(){auto s=f.sampler();return higgsUnitSweep(s,B,state,api());}
    uint32_t clonePool=1;uint8_t cloneDefault=0;
    int registers=0,unregisters=0;
    // Dynamic multi-unit list in M+0x448 and realistic S+0x38 / S+0x48 / S+0x68 tables for multi-Higgs clone tests.
    std::vector<uint64_t> listedUnits{U};
    std::map<uint64_t,uint64_t> unitActors;   // unit -> actors array address
    static constexpr uint64_t SetActorsMem=M+0x70000,SetSerialsMem=M+0x74000,SetUuidsMem=M+0x78000;
    static constexpr uint32_t SetCap=64;
    void syncUnits(){
        f.put<uint32_t>(M+mod::spawners::Units,uint32_t(listedUnits.size()));
        for(size_t i=0;i<listedUnits.size();++i)f.put<uint64_t>(Units+8*i,listedUnits[i]);
    }
    void initLocatorSet(){
        namespace bp=mod::bodypool;
        f.zero(SetActorsMem,SetCap*bp::ActorRowSize);f.zero(SetSerialsMem,SetCap*bp::ActorRowSize);f.zero(SetUuidsMem,SetCap*bp::UuidRowSize);
        f.put<uint64_t>(LocSet+bp::SetActors,SetActorsMem);f.put<uint32_t>(LocSet+bp::SetActors+bp::TableCapacity,SetCap);
        f.put<uint64_t>(LocSet+bp::SetSerials,SetSerialsMem);f.put<uint32_t>(LocSet+bp::SetSerials+bp::TableCapacity,SetCap);
        f.put<uint64_t>(LocSet+bp::SetUuids,SetUuidsMem);f.put<uint32_t>(LocSet+bp::SetUuids+bp::TableCapacity,SetCap);
        simLocatorSet=true;
    }
    size_t countSetRows(uint64_t tableMem,uint32_t rowSize){
        size_t n=0;for(uint32_t i=0;i<SetCap;++i)if(f.get<uint32_t>(tableMem+uint64_t(i)*rowSize))++n;return n;
    }
    bool setHasSerial(uint32_t serial){
        namespace bp=mod::bodypool;
        for(uint32_t i=0;i<SetCap;++i)if(f.get<uint32_t>(SetSerialsMem+i*bp::ActorRowSize)&&f.get<uint32_t>(SetSerialsMem+i*bp::ActorRowSize+8)==serial)return true;
        return false;
    }
    void setPutSerial(uint32_t serial){
        namespace bp=mod::bodypool;
        for(uint32_t i=0;i<SetCap;++i)if(!f.get<uint32_t>(SetSerialsMem+i*bp::ActorRowSize)){
            f.put<uint32_t>(SetSerialsMem+i*bp::ActorRowSize,serial|0x80000000u);f.put<uint32_t>(SetSerialsMem+i*bp::ActorRowSize+8,serial);return;}
    }
    // Mirrors 0x2b914b0 (kind 6): returns early without inserting into S+0x38/S+0x48/S+0x68 if serial is already in S+0x38!
    void simRegister(uint32_t actorId,uint32_t serial,uint64_t locator){
        namespace bp=mod::bodypool;
        if(setHasSerial(serial))return;   // exact 0x2b91549 duplicate-serial short-circuit
        setPutSerial(serial);
        const uint64_t key=bp::actorKey(actorId,serial);
        for(uint32_t i=0;i<SetCap;++i)if(!f.get<uint32_t>(SetActorsMem+i*bp::ActorRowSize)){
            f.put<uint32_t>(SetActorsMem+i*bp::ActorRowSize,0x80000001u+i);f.put<uint64_t>(SetActorsMem+i*bp::ActorRowSize+8,key);
            f.put<uint32_t>(SetActorsMem+i*bp::ActorRowSize+0x10,bp::SetKindLocated);break;}
        if(locator){
            std::array<uint8_t,16> u{};for(size_t k=0;k<16;++k)u[k]=f.get<uint8_t>(locator+8+k);
            for(uint32_t i=0;i<SetCap;++i)if(!f.get<uint32_t>(SetUuidsMem+i*bp::UuidRowSize)){
                f.put<uint32_t>(SetUuidsMem+i*bp::UuidRowSize,0x80000100u+i);f.write(SetUuidsMem+i*bp::UuidRowSize+8,u.data(),16);break;}}
    }
    // Mirrors 0x2b974d0 (kind 6): erases actorKey from S+0x68, serial from S+0x38, and locator ObjectUUID from S+0x48.
    void simUnregister(uint64_t actor){
        namespace bp=mod::bodypool;
        const uint32_t aid=f.get<uint32_t>(actor+8),serial=f.get<uint32_t>(actor+bp::ActorSerial);
        const uint64_t key=bp::actorKey(aid,serial),locator=f.get<uint64_t>(actor+0x18);
        bool foundKey=false;
        for(uint32_t i=0;i<SetCap;++i)if(f.get<uint32_t>(SetActorsMem+i*bp::ActorRowSize)&&f.get<uint64_t>(SetActorsMem+i*bp::ActorRowSize+8)==key){
            f.zero(SetActorsMem+i*bp::ActorRowSize,bp::ActorRowSize);foundKey=true;break;}
        if(!foundKey)return;
        bool foundSerial=false;
        for(uint32_t i=0;i<SetCap;++i)if(f.get<uint32_t>(SetSerialsMem+i*bp::ActorRowSize)&&f.get<uint32_t>(SetSerialsMem+i*bp::ActorRowSize+8)==serial){
            f.zero(SetSerialsMem+i*bp::ActorRowSize,bp::ActorRowSize);foundSerial=true;break;}
        CHECK(foundSerial);
        if(locator){
            std::array<uint8_t,16> u{};for(size_t k=0;k<16;++k)u[k]=f.get<uint8_t>(locator+8+k);
            bool foundUuid=false;
            for(uint32_t i=0;i<SetCap;++i)if(f.get<uint32_t>(SetUuidsMem+i*bp::UuidRowSize)){
                std::array<uint8_t,16> row{};for(size_t k=0;k<16;++k)row[k]=f.get<uint8_t>(SetUuidsMem+i*bp::UuidRowSize+8+k);
                if(row==u){f.zero(SetUuidsMem+i*bp::UuidRowSize,bp::UuidRowSize);foundUuid=true;break;}}
            CHECK(foundUuid);}
    }
    // The five tables: count at WS+off, data at WTab+off*0x10.
    void table(uint64_t off,const std::vector<uint64_t>& objects){f.put<int32_t>(WS+off,int32_t(objects.size()));f.put<int32_t>(WS+off+4,16);f.put<uint64_t>(WS+off+8,WTab+off*0x10);
        for(size_t i=0;i<16;++i)f.put<uint64_t>(WTab+off*0x10+8*i,i<objects.size()?objects[i]:0);}
    std::vector<uint64_t> entries(uint64_t off){std::vector<uint64_t> v;for(int32_t i=0;i<f.get<int32_t>(WS+off);++i)v.push_back(f.get<uint64_t>(WTab+off*0x10+8*uint64_t(i)));return v;}
    bool has(uint64_t off,uint64_t object){auto v=entries(off);return std::find(v.begin(),v.end(),object)!=v.end();}
    void take(uint64_t off,uint64_t object){auto v=entries(off);v.erase(std::remove(v.begin(),v.end(),object),v.end());table(off,v);}
    void weaponsHandler(const std::vector<uint64_t>& objects,bool add){for(auto o:objects){const uint64_t off=f.get<uint64_t>(o)==B+0x3f00400?WeaponProjectileTable:WeaponTableCount;
        if(add){auto v=entries(off);v.push_back(o);table(off,v);}else take(off,o);}}
    std::string rows;uint32_t id=(20u<<13)|7;double expectZ=30+HiggsLift;std::function<std::optional<double>(double,double,double)> ground;
    std::vector<uint64_t> poolOf(uint64_t u){
        std::vector<uint64_t> v;const uint64_t arr=f.get<uint64_t>(u+UnitActors);
        for(uint32_t i=0;i<f.get<uint32_t>(u+UnitPool);++i)v.push_back(f.get<uint64_t>(arr+8*i));
        return v;
    }
    std::vector<uint64_t> allActors(){
        std::vector<uint64_t> v;
        for(uint64_t u:listedUnits)for(uint64_t a:poolOf(u))v.push_back(a);
        return v;
    }
    // A second actor in the template unit (unsafe pool > 1: must be refused without private clones).
    void two(){const uint64_t A2=M+0x40000;for(uint64_t i=0;i<0x3b0;++i)f.put<uint8_t>(A2+i,f.get<uint8_t>(A+i));
        f.put<uint32_t>(A2+8,id+1);f.put<uint8_t>(A2+ActorLive,0);f.put<uint64_t>(A2+0x180,0);f.put<uint32_t>(U+UnitPool,2);f.put<uint64_t>(Actors+8,A2);}
    Test(){
        f.zero(M,0x500);f.put<uint64_t>(B+ActorManagerSlot,M);f.put<uint32_t>(M+mod::spawners::Units,1);f.put<uint64_t>(M+UnitArray,Units);f.put<uint64_t>(Units,U);
        f.zero(U,0x240);f.put<uint64_t>(U,B+HiggsUnitVtable);f.put<uint32_t>(U+UnitFirst,7);f.put<uint32_t>(U+UnitPool,1);f.put<uint64_t>(U+UnitActors,Actors);f.put<uint64_t>(U+UnitResource,R);f.put<uint64_t>(Actors,A);
        f.object(R,0x3e2b9d8);f.type(0x3e2b9d8,HiggsResourceType);f.put<uint8_t>(R+ResourceUuid,0x42);f.put<uint32_t>(R+0x20,1);f.put<uint32_t>(R+0x24,1);f.put<uint8_t>(R+ResourceDefault,1);f.put<uint64_t>(R+BodyStream,H);
        f.zero(A,0x3b0);f.put<uint64_t>(A,B+HiggsActorVtable);f.put<uint32_t>(A+8,id);f.put<uint64_t>(A+ActorUnit,U);f.put<uint8_t>(A+ActorLive,1);f.put<uint64_t>(A+0x180,Config);f.put<uint32_t>(A+0x16c,100);
        f.object(Config,HiggsConfigVtable);f.type(HiggsConfigVtable,HiggsConfigType);f.put<float>(Config+0x40,1234);f.put<float>(Config+0x44,2345);f.put<float>(Config+0x48,3456);
        f.zero(H,16);f.put<uint64_t>(H,E);f.put<uint64_t>(H+8,uint64_t(0x80)<<52);f.zero(E,0x30);f.put<uint64_t>(E+0x10,42);f.put<uint64_t>(E+0x20,Body);
        f.object(Body,0x3cfbc38);f.put<uint64_t>(Body+BodyEntityResource,Entity);
        f.object(Entity,ControlledEntityVtable);f.object(Dep,0x3f00000);f.object(Node,0x3f00100);
        for(auto off:{0x48u,0x58u,0x68u,0x138u,0x140u,0x148u})f.put<uint64_t>(Entity+off,Dep);
        f.array(Entity,EntityComponents,Array,{Dep});f.array(Config,0x20,Array+0x100,{Node,Node});f.array(Config,0x30,Array+0x200,{Dep});f.array(Config,0x50,Array+0x300,{Node});
        f.object(Fallback,HiggsConfigVtable);state.world(0xabc,M,true);
        f.zero(WS,0x100);f.put<uint64_t>(B+WeaponSystemSlot,WS);
        f.zero(LocSet,0x80);f.put<uint64_t>(B+mod::bodypool::LocatorSetSlot,LocSet);   // the game's locator set, empty (bodypool.h)
        f.type(0x3f00200,WeaponParameterType);f.type(0x3f00300,MagazineParameterType);f.type(0x3f00400,ProjectileParameterType);f.type(0x3f00500,AttackParameterType);f.type(0x3f00600,WeaponEntityType);
        for(auto o:{WNone,WRifle,WKnife})f.object(o,0x3f00200);
        f.put<uint8_t>(WRifle+WeaponParameterId,HiggsRifle);f.put<uint8_t>(WKnife+WeaponParameterId,HiggsKnife);
        f.object(WMag,0x3f00300);f.put<uint8_t>(WMag+WeaponParameterId,5);f.put<uint8_t>(WMag+MagazineProjectile,9);
        f.object(WProj,0x3f00400);f.put<uint8_t>(WProj+WeaponParameterId,9);f.put<uint16_t>(WProj+ProjectileAttack,0x77);f.put<uint64_t>(WProj+0x30,Dep);
        f.object(WAtk,0x3f00500);f.put<uint16_t>(WAtk+WeaponParameterId,0x77);
        f.object(WEnt,0x3f00600);f.put<uint64_t>(WEnt+0x58,Dep);f.put<uint64_t>(WRifle+ParameterEntity,WEnt);f.put<uint64_t>(WRifle+0x28,Dep);
        f.put<int32_t>(WRifle+ParameterMagazines,1);f.put<uint64_t>(WRifle+ParameterMagazines+8,WBytes);f.put<uint8_t>(WBytes,5);
        table(WeaponTableCount,{WNone,WRifle,WKnife});table(WeaponMagazineTable,{WMag});table(WeaponProjectileTable,{WProj});table(WeaponPartsTable,{});table(WeaponAttackTable,{WAtk});
    }
    HiggsApi api(){HiggsApi a;
        a.resources.addRef=[this](uint64_t p){if(refWorks)f.put<uint32_t>(p+RefCount,f.get<uint32_t>(p+RefCount)+1);};
        a.resources.release=[this](uint64_t p){auto n=f.get<uint32_t>(p+RefCount);CHECK(n>0);f.put<uint32_t>(p+RefCount,n-1);};
        a.resources.poke=[this](uint64_t at,const void* data,size_t n){if(slotWorks)f.write(at,data,n);};
        a.resources.list=[this](uint64_t r){
            ++lists;
            if(r==R){if(std::find(listedUnits.begin(),listedUnits.end(),U)==listedUnits.end())listedUnits.push_back(U);syncUnits();return;}
            // Mirrors 0x22facd0: first = max(existing.first + existing.pool) over HiggsUnitVtable; rejects if first + pool > 0x2000.
            ++cloneLists;
            uint32_t first=0;
            for(uint64_t u:listedUnits)if(f.get<uint64_t>(u)==B+HiggsUnitVtable)first=std::max(first,f.get<uint32_t>(u+UnitFirst)+f.get<uint32_t>(u+UnitPool));
            const uint32_t poolN=f.get<uint32_t>(r+0x20);
            if(!poolN||first+poolN>0x2000)return;
            const uint64_t nu=f.next;f.next+=0x1000;const uint64_t arr=nu+0x400;
            f.zero(nu,0x500);f.put<uint64_t>(nu,B+HiggsUnitVtable);f.put<uint32_t>(nu+UnitFirst,first);f.put<uint32_t>(nu+UnitPool,poolN);
            f.put<uint64_t>(nu+UnitActors,arr);f.put<uint64_t>(nu+UnitResource,r);
            for(uint32_t i=0;i<poolN;++i){
                const uint64_t na=f.next;f.next+=0x1000;
                f.zero(na,0x3b0);f.put<uint64_t>(na,B+HiggsActorVtable);f.put<uint32_t>(na+8,(20u<<13)|(first+i));
                f.put<uint64_t>(na+ActorUnit,nu);f.put<uint8_t>(na+ActorLive,0);f.put<uint64_t>(arr+8*i,na);}
            listedUnits.push_back(nu);syncUnits();
        };
        a.resources.unlist=[this](uint64_t r){
            ++unlists;if(r!=R)++cloneUnlists;
            if(!unlistWorks)return;
            listedUnits.erase(std::remove_if(listedUnits.begin(),listedUnits.end(),[&](uint64_t u){return f.get<uint64_t>(u+UnitResource)==r;}),listedUnits.end());
            syncUnits();
        };
        a.resources.registerWeapons=[this](const std::vector<uint64_t>& objects){++registers;if(registerWorks)weaponsHandler(objects,true);};
        a.resources.unregisterWeapons=[this](const std::vector<uint64_t>& objects){++unregisters;weaponsHandler(objects,false);};
        a.resources.link=[this](uint64_t ref,uint64_t object){CHECK(ref==R+BodyStream&&object==Body);++links;f.put<uint64_t>(E+0x10,42);f.put<uint64_t>(H,E);};
        a.find=[this](uint32_t want)->uint64_t{for(auto x:allActors())if(f.get<uint32_t>(x+8)==want&&f.get<uint8_t>(x+ActorLive))return x;return 0;};
        a.release=[this](uint32_t want){uint64_t x=0;for(auto y:allActors())if(f.get<uint32_t>(y+8)==want)x=y;CHECK(x);++releases;if(!releaseWorks||!x)return false;
            if(simLocatorSet)simUnregister(x);
            // The game gives his body back to his unit's pool through its pending list (+0x68) first (bodypool.h).
            if(releaseLeavesBody){const uint64_t u=f.get<uint64_t>(x+ActorUnit),body=f.next;f.next+=0x1000;f.zero(body,0x400);
                f.put<uint32_t>(body+mod::bodypool::BodyActorId,mod::bodypool::NoActor);
                f.put<uint64_t>(body+0x800,body+mod::bodypool::HandleOffset);f.put<uint64_t>(body+0x900,body+mod::bodypool::HandleOffset);
                f.put<uint64_t>(u+mod::bodypool::UnitBodies,body+0x800);f.put<int32_t>(u+mod::bodypool::UnitBodyCount,1);
                f.put<uint64_t>(u+mod::bodypool::UnitPending,body+0x900);f.put<int32_t>(u+mod::bodypool::UnitPendingCount,1);givenBack.push_back(u);}
            const auto cfg=f.get<uint64_t>(x+0x180);if(cfg){auto n=f.get<uint32_t>(cfg+RefCount);CHECK(n>0);f.put<uint32_t>(cfg+RefCount,n-1);}
            f.put<uint64_t>(x+0x180,0);f.put<uint8_t>(x+ActorLive,0);f.put<uint64_t>(x+ActorBody,0);return true;};
        // The game's insertion: the first actor of the pool whose live byte is 0 (0x2dcff20), copying setup+0 -> actor+0xc.
        a.insert=[this](uint64_t u,const Vec3& at,uint64_t locator,uint32_t serial,uint32_t& out){
            CHECK(std::find(listedUnits.begin(),listedUnits.end(),u)!=listedUnits.end()&&at[2]==expectZ);++inserts;if(insertDropsWeapon)take(WeaponTableCount,WKnife);
            uint64_t x=0;for(auto y:poolOf(u))if(!x&&!f.get<uint8_t>(y+ActorLive))x=y;if(!x)return false;
            f.put<uint8_t>(x+ActorLive,1);f.put<uint32_t>(x+mod::bodypool::ActorSerial,serial);f.put<uint64_t>(x+0x18,locator);
            if(locator){const uint64_t cfg=badSetup?0:f.get<uint64_t>(locator+HiggsLocatorConfigSlot);f.put<uint64_t>(x+0x180,cfg);if(cfg)f.put<uint32_t>(cfg+RefCount,f.get<uint32_t>(cfg+RefCount)+1);}
            else{f.put<uint64_t>(x+0x180,badSetup?0:Fallback);f.put<uint32_t>(Fallback+RefCount,4);}
            if(simLocatorSet)simRegister(f.get<uint32_t>(x+8),serial,locator);
            if(throws)throw std::runtime_error("insert failed after activation");out=badId?f.get<uint32_t>(x+8)+1:f.get<uint32_t>(x+8);return true;};
        a.allocate=[this](size_t n){const auto p=f.next;f.next+=0x1000;f.zero(p,n);return p;};
        a.free=[this](uint64_t p){++frees;CHECK(p!=0);};
        if(withClone){
            a.cloneUnit=[this](uint64_t source,uint64_t body)->uint64_t{
                ++clonesCreated;
                const uint64_t r=f.next;f.next+=0x1000;
                const uint64_t sh=r+0x200,se=r+0x240;
                f.object(r,0x3e2b9d8);f.put<uint32_t>(r+RefCount,1);
                std::array<uint8_t,16> id{{0x68,0x69,0x67,0x67,0x73,0x75,0x6e,0x74}};
                const uint64_t seq=uint64_t(clonesCreated);std::memcpy(id.data()+8,&seq,8);
                if(badCloneUuid){std::array<uint8_t,16> tmpl{};for(size_t i=0;i<16;++i)tmpl[i]=f.get<uint8_t>(source+ResourceUuid+i);id=tmpl;}
                f.write(r+8,id.data(),16);
                auto orig=id;if(badCloneOrigUuid)orig[0]^=0xff;
                f.write(r+ResourceUuid,orig.data(),16);
                f.put<uint32_t>(r+0x20,clonePool);f.put<uint32_t>(r+0x24,clonePool);
                f.put<uint32_t>(r+0x28,f.get<uint32_t>(source+0x28));f.put<uint32_t>(r+0x2c,f.get<uint32_t>(source+0x2c));
                f.put<uint8_t>(r+ResourceDefault,cloneDefault);
                f.put<uint64_t>(r+BodyStream,sh);f.zero(sh,16);f.put<uint64_t>(sh,se);f.put<uint64_t>(sh+8,uint64_t(0x80)<<52);
                f.zero(se,0x30);f.put<uint64_t>(se+0x10,42);f.put<uint64_t>(se+0x20,body);
                return r;};
            a.destroyUnit=[this](uint64_t r){++clonesDestroyed;auto n=f.get<uint32_t>(r+RefCount);CHECK(n>0);f.put<uint32_t>(r+RefCount,n-1);};}
        if(withLocator){
            a.locator=[this](const Vec3& at,uint64_t config)->uint64_t{
                const uint64_t seq=uint64_t(++locatorsCreated);
                const uint64_t p=M+0x50000+0x400*(seq-1);f.object(p,0x3e2a350);f.type(0x3e2a350,0x4cac610);f.put<uint32_t>(p+RefCount,1);
                std::array<uint8_t,16> lid{{0x77,0x68,0x75,0x6d,0x61,0x6e,0x6c,0x6f}};std::memcpy(lid.data()+8,&seq,8);
                f.write(p+8,lid.data(),16);if(!badOriginal)f.write(p+LocatorOriginal,lid.data(),16);f.write(p+LocatorPlace,at.data(),24);
                f.put<uint64_t>(p+HiggsLocatorConfigSlot,config);f.put<uint32_t>(config+RefCount,f.get<uint32_t>(config+RefCount)+1);madeLocator=p;return p;};
            a.destroyLocator=[this](uint64_t p){++destroyed;f.put<uint32_t>(p+RefCount,f.get<uint32_t>(p+RefCount)-1);};}
        a.ground=ground;
        // The unit's vt[+0xd8]: the body taken out of the pool (bodypool.h); its order against the insertion is recorded.
        a.destroyBody=[this](uint64_t u,uint64_t e){CHECK(u==U||std::find(listedUnits.begin(),listedUnits.end(),u)!=listedUnits.end());order+="D";
            const int32_t n=f.get<int32_t>(u+mod::bodypool::UnitBodyCount);const uint64_t data=f.get<uint64_t>(u+mod::bodypool::UnitBodies);
            for(int32_t i=0;i<n;++i)if(f.get<uint64_t>(data+0x18*uint64_t(i))==e+mod::bodypool::HandleOffset){
                for(int32_t j=i;j+1<n;++j)f.put<uint64_t>(data+0x18*uint64_t(j),f.get<uint64_t>(data+0x18*uint64_t(j+1)));
                f.put<int32_t>(u+mod::bodypool::UnitBodyCount,n-1);return true;}
            return false;};
        return a;}
    // The unit's pool of bodies: a body given back (actor id none) by a released Higgs, optionally still pending.
    static constexpr uint64_t PoolData=M+0x60000,PendingData=M+0x61000,OldBody=M+0x62000;std::string order;
    void bodyBack(bool pending=false){f.zero(PoolData,0x40);f.zero(PendingData,0x40);f.zero(OldBody,0x400);f.put<uint32_t>(OldBody+mod::bodypool::BodyActorId,mod::bodypool::NoActor);
        f.put<uint64_t>(U+mod::bodypool::UnitBodies,PoolData);f.put<int32_t>(U+mod::bodypool::UnitBodyCount,1);f.put<uint64_t>(PoolData,OldBody+mod::bodypool::HandleOffset);
        f.put<uint64_t>(U+mod::bodypool::UnitPending,PendingData);f.put<int32_t>(U+mod::bodypool::UnitPendingCount,pending?1:0);if(pending)f.put<uint64_t>(PendingData,OldBody+mod::bodypool::HandleOffset);}
    bool withLocator=false,badOriginal=false;uint64_t madeLocator=0;int destroyed=0;
    void run(Verb v,uint32_t phase=0){Command c;c.verb=v;c.hasAt=true;c.at={10,20,30};c.mode=phase;auto s=f.sampler();higgsRun(s,B,c,context,state,api(),[this](const std::string& row){rows+=row;});}
    void keep(){run(Verb::HiggsKeep);}
    void unload(bool arrays=false){context=world();state.world(0,0,false);state.world(0xdef,M,true);f.put<uint8_t>(A+ActorLive,0);f.put<uint64_t>(A+0x180,0);listedUnits.clear();syncUnits();
        // The replay's file takes its weapon and projectile parameters out of the tables and clears their references.
        take(WeaponTableCount,WRifle);take(WeaponTableCount,WKnife);take(WeaponProjectileTable,WProj);
        if(state.kept){for(const auto& l:state.kept->refs.slots)f.put<uint64_t>(l.at,0);
            for(const auto& l:state.kept->refs.weaponSlots)f.put<uint64_t>(l.at,0);
            if(arrays)for(const auto& a:state.kept->arrays)f.zero(a.owner+a.offset,16);}
        f.put<uint64_t>(H,0);f.put<uint64_t>(H+8,0);}
    void fresh(){
        const auto NewBody=M+0x20000,NewEntity=M+0x21000;
        for(uint64_t i=0;i<0x200;++i){f.put<uint8_t>(NewBody+i,f.get<uint8_t>(Body+i));f.put<uint8_t>(NewEntity+i,f.get<uint8_t>(Entity+i));}
        f.put<uint64_t>(NewBody+BodyEntityResource,NewEntity);f.put<uint64_t>(E+0x20,NewBody);f.put<uint64_t>(H+8,uint64_t(0x80)<<52);
    }
    void restored(){keep();CHECK(state.kept.has_value());unload();run(Verb::HiggsRestore);CHECK(lists==1&&state.kept->refs.listed);fresh();}
};
void checks(){
    {Fake f;struct Pin {uint64_t rva;std::array<uint8_t,16> bytes;};const Pin pins[]={
        {0x2fc58e0,{{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,0xc2,0x23,0x33,0xff,0x48,0x8b}}},
        {0x22f8aa0,{{0xc5,0xf8,0x10,0x2,0xc5,0xf8,0x11,0x41,0x28,0xc5,0xfb,0x10,0x4a,0x10,0xc5,0xfb}}},
        {0x2fdd890,{{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x5,0x8f,0x37,0xf8}}},
        {0x2dcffb0,{{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x48,0x48,0x8b}}},
        {0x2dc9ed0,{{0x48,0x63,0x81,0x20,0x2,0x0,0x0,0x4c,0x8b,0xd1,0x85,0xc0,0x74,0x58,0x4c,0x8b}}},
        {0x18e9b10,{{0xc2,0x0,0x0,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}}},
        {0x2dcff20,{{0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}}},
        {0x2fc2610,{{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x4c,0x89,0x6c,0x24,0x48}}},
        {0x2dc9210,{{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x82,0xe9,0x52,0xff,0x48,0x8b}}},
        {0x22f7ba0,{{0x48,0x89,0x5c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x8b,0x2,0x48,0x8b,0xda,0x89}}},
        {0x2dc9f40,{{0x40,0x53,0x48,0x83,0xec,0x20,0x83,0xb9,0x20,0x2,0x0,0x0,0x0,0x48,0x8b,0xda}}},
        {0x2fc90d0,{{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x32,0xa,0x92,0xfe,0x48,0x8b}}},
        {0x2ff0010,{{0x40,0x56,0x48,0x83,0xec,0x30,0x80,0xb9,0x54,0x1,0x0,0x0,0x3,0x48,0x8b,0xf1}}},
        {0x2fe3320,{{0x48,0x83,0xec,0x28,0x88,0x91,0x54,0x1,0x0,0x0,0xc6,0x81,0x72,0x1,0x0,0x0}}},
        {0x19d5770,{{0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x65,0x48,0x8b,0x4,0x25,0x58}}},
        {0x19d5870,{{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0xf,0x84,0xbb,0x0,0x0,0x0}}},
        {0x22fbd10,{{0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48}}},
        {0x22fa980,{{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}}},
        {0x19f12f0,{{0x40,0x53,0x48,0x83,0xec,0x20,0xf,0xb6,0x51,0x4,0x33,0xdb,0x83,0xfa,0x6,0x77}}},
        {0x2e3e130,{{0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}}},
        {0x2b914b0,{{0x48,0x8b,0xc4,0x48,0x83,0xec,0x78,0x48,0x89,0x58,0xf8,0x41,0x8b,0xd8,0x48,0x89}}},
        {0x2afa9c0,{{0x48,0x8d,0x41,0x50,0xb9,0x4,0x0,0x0,0x0,0xf,0x1f,0x80,0x0,0x0,0x0,0x0}}},
        {0x19f4830,{{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x44,0x0f,0xb6,0x49,0x04,0x4c}}},
        {HiggsResourceCtor,{{0x48,0x85,0xd2,0x74,0x1f,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xca,0x48,0x8b,0xda}}},
        {HiggsResourceDtor,{{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8d,0x4a,0x38,0x48,0x8b,0xda,0xe8,0xce,0x32}}},
    };
        const std::pair<uint64_t,uint64_t> slots[]={{HiggsUnitVtable+0x28,HiggsInsert},{HiggsUnitVtable+0x130,0x2dc9f40},
            {HiggsActorVtable+0xb8,HiggsInit},{HiggsActorVtable+0xb0,0x2fc90d0},{HiggsActorVtable+0xe0,0x2ff0010},{HiggsActorVtable+0x10,0x22f8aa0},
            {HiggsActorVtable+0x48,0x2fc58e0},{HiggsActorVtable+0x50,0x2fdd890},{HiggsUnitVtable+0x100,0x18e9b10},
            {HiggsUnitVtable+0x30,0x2dcffb0},{HiggsUnitVtable+0x138,0x2dc9ed0},
            {HiggsResourceType+0x20,HiggsResourceCtor},{HiggsResourceType+0x28,HiggsResourceDtor}};
        for(const auto& p:pins)f.write(B+p.rva,p.bytes.data(),16);
        for(const auto& p:slots)f.put<uint64_t>(B+p.first,B+p.second);
        auto sampler=f.sampler();CHECK(higgsPins(sampler,B));
        for(const auto& p:pins){f.put<uint8_t>(B+p.rva,0xcc);CHECK(!higgsPins(sampler,B));f.write(B+p.rva,p.bytes.data(),16);}
        for(const auto& p:slots){f.put<uint64_t>(B+p.first,0);CHECK(!higgsPins(sampler,B));f.put<uint64_t>(B+p.first,B+p.second);}
    }

    for(auto v:{"higgsinv","higgskeep","higgskept","higgsrestore","higgsdrop","higgsrelease"}){CHECK(parse(std::string(v)+" s","s"));CHECK(!parse(std::string(v)+" 1 s","s"));}
    CHECK(parse("higgsat 1 2 3 s","s")->mode==0);CHECK(parse("higgsat 1 2 3 1 s","s")->mode==1);
    for(auto line:{"higgsat 1 2 3 3 s","higgsat 1 2 3 -1 s","higgsat nan 2 3 s","higgsat 1 2 3 s extra"})CHECK(!parse(line,"s"));
    {auto c=world();CHECK(higgsGate(c,Verb::HiggsRestore).empty());for(int i=0;i<8;++i){auto x=c;
        if(i==0)x.gate.puppetProbe=false;
        if(i==1)x.gate.gameThread=false;
        if(i==2)x.gate.loaded=false;
        if(i==3)x.gate.inWorld=false;
        if(i==4)x.gate.inEvent=true;
        if(i==5)x.gate.riding=true;
        if(i==6)x.missionKnown=false;
        if(i==7)x.replayPending=true;
        CHECK(!higgsGate(x,Verb::HiggsAt).empty());}CHECK(!higgsGate(c,Verb::HiggsKeep).empty());c=replay();CHECK(!higgsGate(c,Verb::HiggsRestore).empty());}
    {Test t;t.keep();CHECK(t.state.kept&&t.f.get<uint32_t>(R+RefCount)==4&&t.f.get<uint32_t>(Node+RefCount)==4);t.run(Verb::HiggsKept);CHECK(t.rows.find("intact")!=std::string::npos);t.run(Verb::HiggsDrop);CHECK(t.state.kept);}
    {Test t;t.restored();CHECK(t.links==1&&t.f.get<uint64_t>(Body+BodyEntityResource)==Entity);t.run(Verb::HiggsAt,1);CHECK(t.inserts==1&&!t.state.owned.empty()&&t.f.get<float>(A+0x158)==2345&&t.f.get<uint8_t>(A+0x154)==1&&t.f.get<uint8_t>(A+0x188)==3&&t.f.get<uint64_t>(A+0x180)==Config);
        for(auto off:{0x130u,0x140u}){CHECK(t.f.get<uint32_t>(A+off)==8);auto data=t.f.get<uint64_t>(A+off+8);for(int i=0;i<8;++i){auto x=t.f.get<double>(data+24*i),y=t.f.get<double>(data+24*i+8),z=t.f.get<double>(data+24*i+16);CHECK(std::abs(std::hypot(x-10,y-20)-12)<1e-8&&z==30+HiggsLift);}}
        t.run(Verb::HiggsDrop);CHECK(t.unlists==0);t.run(Verb::HiggsRelease);CHECK(t.state.owned.empty()&&t.releases==1);t.run(Verb::HiggsDrop);CHECK(!t.state.kept&&t.unlists==1&&t.f.get<uint32_t>(R+RefCount)==3&&t.f.get<uint32_t>(Config+RefCount)==3);}
    {Test t;t.keep();t.unload(true);t.run(Verb::HiggsRestore);CHECK(t.lists==1);CHECK(t.f.get<uint32_t>(Config+0x20)==2);t.run(Verb::HiggsDrop);CHECK(!t.state.kept&&t.frees==4&&t.f.get<uint32_t>(Node+RefCount)==3);}
    {Test t;t.refWorks=false;t.keep();CHECK(!t.state.kept&&t.f.get<uint32_t>(R+RefCount)==3);}
    {Test t;t.f.put<uint32_t>(Node+RefCount,0);t.keep();CHECK(!t.state.kept);}
    {Test t;t.keep();t.unload();t.f.put<uint8_t>(R+ResourceUuid,0x99);t.run(Verb::HiggsRestore);CHECK(!t.lists);}
    {Test t;t.keep();t.unload();t.f.put<uint64_t>(Body+BodyEntityResource,Dep);t.run(Verb::HiggsRestore);CHECK(!t.lists&&t.f.get<uint64_t>(Body+BodyEntityResource)==Dep);}
    {Test t;t.keep();t.unload();t.f.put<uint64_t>(Config+0x28,Array+0x888);t.f.put<uint64_t>(Array+0x888,Node);t.f.put<uint64_t>(Array+0x890,Node);t.run(Verb::HiggsRestore);CHECK(!t.lists);}
    {Test t;t.keep();t.unload();t.slotWorks=false;t.run(Verb::HiggsRestore);CHECK(!t.lists);}
    {Test t;t.keep();t.unload();t.refWorks=false;t.run(Verb::HiggsRestore);CHECK(!t.lists);}
    {Test t;t.keep();t.unload();t.f.put<uint64_t>(R+BodyStream,0);t.run(Verb::HiggsRestore);CHECK(!t.lists);}
    {Test t;t.keep();t.unload();t.f.put<uint32_t>(M+mod::spawners::Units,1);t.f.put<uint64_t>(U+UnitResource,Dep);t.f.put<uint8_t>(Dep+ResourceUuid,0x42);t.run(Verb::HiggsRestore);CHECK(!t.lists);}
    // The ground read: Higgs and each ring point GroundLift above the ground under it (a slope here), not lifted blind.
    {Test t;t.restored();t.ground=[](double x,double y,double){return std::optional<double>(100+0.1*x+0.2*y);};t.expectZ=100+1+4+GroundLift;t.run(Verb::HiggsAt);CHECK(t.inserts==1);
     auto data=t.f.get<uint64_t>(A+0x130+8);for(int i=0;i<8;++i){const double x=t.f.get<double>(data+24*i),y=t.f.get<double>(data+24*i+8),z=t.f.get<double>(data+24*i+16);
         CHECK(std::abs(z-(100+0.1*x+0.2*y+GroundLift))<1e-9);}}
    // Trap options: his ring's radius and his lives scaled (life=150).
    {Test t;t.restored();Command c;c.verb=Verb::HiggsAt;c.hasAt=true;c.at={10,20,30};c.ring=7;c.life=1.5f;c.mode=1;auto s=t.f.sampler();
     higgsRun(s,B,c,t.context,t.state,t.api(),[&](const std::string& row){t.rows+=row;});CHECK(t.inserts==1);
     auto data=t.f.get<uint64_t>(A+0x130+8);CHECK(std::abs(std::hypot(t.f.get<double>(data)-10,t.f.get<double>(data+8)-20)-7)<1e-8);
     CHECK(t.f.get<float>(A+0x158)==2345*1.5f&&t.f.get<float>(A+0x160+4)==2345*1.5f);}
    // Hold: his battle ring 4 m around the point.
    {Test t;t.restored();Command c;c.verb=Verb::HiggsAt;c.hasAt=true;c.at={10,20,30};c.path=PathMode::Hold;auto s=t.f.sampler();
     higgsRun(s,B,c,t.context,t.state,t.api(),[&](const std::string& row){t.rows+=row;});CHECK(t.inserts==1);
     auto data=t.f.get<uint64_t>(A+0x130+8);CHECK(std::abs(std::hypot(t.f.get<double>(data)-10,t.f.get<double>(data+8)-20)-HiggsHoldRingM)<1e-8);}
    {Test t;t.restored();t.f.put<uint8_t>(A+ActorLive,1);t.run(Verb::HiggsAt);CHECK(!t.inserts);}
    {Test t;t.restored();t.f.put<uint64_t>(A,B+WarriorActorVtable);t.run(Verb::HiggsAt);CHECK(!t.inserts);}
    {Test t;t.restored();t.f.put<uint64_t>(Entity+0x58,0);t.run(Verb::HiggsAt);CHECK(!t.inserts);}
    {Test t;t.restored();t.f.put<uint64_t>(H+8,0);t.run(Verb::HiggsAt);CHECK(!t.inserts);}
    {Test t;t.restored();t.run(Verb::HiggsAt,2);CHECK(!t.inserts);}
    {Test t;t.restored();t.f.put<uint64_t>(E+0x20,Body);t.run(Verb::HiggsAt);CHECK(!t.inserts);}
    {Test t;t.restored();t.badSetup=true;t.run(Verb::HiggsAt);CHECK(t.releases==1&&t.state.owned.empty()&&!t.f.get<uint8_t>(A+ActorLive));}
    {Test t;t.restored();t.badId=true;t.run(Verb::HiggsAt);CHECK(t.releases==1&&t.state.owned.empty());}
    {Test t;t.restored();t.throws=true;t.run(Verb::HiggsAt);CHECK(t.releases==1&&t.state.owned.empty());}
    {Test t;t.restored();t.run(Verb::HiggsAt);t.releaseWorks=false;t.run(Verb::HiggsRelease);CHECK(!t.state.owned.empty());t.run(Verb::HiggsDrop);CHECK(!t.unlists);}
    // A Higgs that falls through the world (live sc4) is released while still live; one that stands is kept.
    {Test t;t.restored();t.run(Verb::HiggsAt);CHECK(t.state.owned.size()==1);const uint64_t act=t.state.owned[0].actor;auto s=t.f.sampler();
     CHECK(higgsFallGuard(s,B,t.state,t.api()).empty()&&t.state.startZ.size()==1);const double z0=t.f.get<double>(act+ActorPosition+16);
     t.f.put<double>(act+ActorPosition+16,z0-HiggsFallM+1);CHECK(higgsFallGuard(s,B,t.state,t.api()).empty()&&t.state.owned.size()==1);
     t.releaseWorks=false;t.f.put<double>(act+ActorPosition+16,z0-320);auto r=higgsFallGuard(s,B,t.state,t.api());CHECK(r.find("NOT released")!=std::string::npos&&t.state.owned.size()==1);
     CHECK(higgsFallGuard(s,B,t.state,t.api()).empty());   // said once per fall of HiggsFallM
     t.releaseWorks=true;t.f.put<double>(act+ActorPosition+16,z0-1747);r=higgsFallGuard(s,B,t.state,t.api());
     CHECK(r.find("fell through the world")!=std::string::npos&&r.find("released before")!=std::string::npos&&t.state.owned.empty()&&t.releases==2);
     CHECK(higgsFallGuard(s,B,t.state,t.api()).empty()&&t.state.startZ.empty());}
    {Test t;t.restored();t.run(Verb::HiggsAt);t.state.owned.back().id++;t.run(Verb::HiggsRelease);CHECK(t.releases==0&&!t.state.owned.empty());}
    {Test t;t.restored();t.unlistWorks=false;t.run(Verb::HiggsDrop);CHECK(t.state.kept&&t.f.get<uint32_t>(R+RefCount)==4);}
    {Test t;t.restored();t.run(Verb::HiggsAt);CHECK(t.state.world(0,0,false));CHECK(t.state.owned.empty()&&t.state.kept);}
    // His weapon parameters: held at the keep with what they name, registered again by the restore with the game's
    // own handler (the rifle's entity resource stays null), unregistered by the drop before the holds go.
    {Test t;t.keep();CHECK(t.state.kept->refs.weapons.size()==4&&t.f.get<uint32_t>(WRifle+RefCount)==4&&t.f.get<uint32_t>(WProj+RefCount)==4&&t.f.get<uint32_t>(WEnt+RefCount)==4&&!t.state.kept->refs.weaponSlots.empty());
        t.unload();t.rows.clear();t.run(Verb::HiggsKept);CHECK(t.rows.find("MISSING (the restore registers the held one)")!=std::string::npos&&t.rows.find("realization NOT ready: weapon id 0x3c (HiggsAssaultRifle) names no weapon parameter")!=std::string::npos);
        t.run(Verb::HiggsAt);CHECK(!t.inserts);                                    // not restored: the guard refuses
        t.run(Verb::HiggsRestore);CHECK(t.registers==1&&t.has(WeaponTableCount,WRifle)&&t.has(WeaponTableCount,WKnife)&&t.has(WeaponProjectileTable,WProj)&&t.entries(WeaponTableCount).size()==3);
        CHECK(!t.f.get<uint64_t>(WRifle+ParameterEntity)&&t.f.get<uint64_t>(WRifle+0x28)==Dep&&t.f.get<uint64_t>(WProj+0x30)==Dep);
        t.rows.clear();t.run(Verb::HiggsKept);CHECK(t.rows.find("registered by the restore")!=std::string::npos&&t.rows.find("realization ready")!=std::string::npos);
        t.fresh();t.run(Verb::HiggsAt);CHECK(t.inserts==1&&!t.state.owned.empty());t.run(Verb::HiggsRelease);
        t.run(Verb::HiggsDrop);CHECK(!t.state.kept&&t.unregisters==1&&!t.has(WeaponTableCount,WRifle)&&!t.has(WeaponProjectileTable,WProj)&&t.has(WeaponTableCount,WNone)
            &&t.f.get<uint32_t>(WRifle+RefCount)==3&&t.f.get<uint32_t>(WEnt+RefCount)==3&&t.f.get<uint32_t>(WNone+RefCount)==3);}
    {Test t;t.keep();t.unload();t.f.put<uint64_t>(WRifle+ParameterEntity,0);Command c;c.verb=Verb::HiggsRestore;c.mode=1;auto s=t.f.sampler();   // higgsrestore entity: the entity resource is set as well
        higgsRun(s,B,c,t.context,t.state,t.api(),[](const std::string&){});CHECK(t.registers==1&&t.f.get<uint64_t>(WRifle+ParameterEntity)==WEnt);}
    {Test t;t.registerWorks=false;t.keep();t.unload();t.run(Verb::HiggsRestore);t.fresh();t.run(Verb::HiggsAt);CHECK(t.registers==1&&!t.inserts&&t.state.owned.empty());}   // no parameter, no Higgs
    {Test t;t.restored();t.insertDropsWeapon=true;t.run(Verb::HiggsAt);CHECK(t.inserts==1&&t.releases==1&&t.state.owned.empty());}   // checked again with the actor made
    // Single Higgs unit of pool > 1 is unsafe (0x2ff01a0 only makes fresh bodies for actors[0]): refused without cloning.
    {Test t;t.restored();t.two();t.run(Verb::HiggsAt);CHECK(!t.inserts&&t.state.owned.empty()&&t.rows.find("pool 2")!=std::string::npos);}
    // Multi-Higgs via one private 1-actor DSHiggsGameActorUnitResource clone per Higgs + unique setup+0 + realistic S+0x38/0x48/0x68:
    // two Higgs alive simultaneously in separate private units, both registered in S+0x38/0x48/0x68, both released and unlisted cleanly.
    {Test t;t.restored();t.withClone=true;t.withLocator=true;t.initLocatorSet();
     t.run(Verb::HiggsAt);t.run(Verb::HiggsAt);
     CHECK(t.inserts==2&&t.state.owned.size()==2&&t.clonesCreated==2&&t.cloneLists==2&&t.listedUnits.size()==3);
     const auto& o0=t.state.owned[0];const auto& o1=t.state.owned[1];
     CHECK(o0.privateUnit&&o1.privateUnit&&o0.id!=o1.id&&o0.actor!=o1.actor&&o0.unit!=o1.unit&&o0.resource!=o1.resource);
     CHECK(o0.uuid!=o1.uuid&&o0.locator!=o1.locator&&o0.serial!=0&&o1.serial!=0&&o0.serial!=o1.serial);
     CHECK(t.f.get<uint32_t>(o0.actor+mod::bodypool::ActorSerial)==o0.serial&&t.f.get<uint32_t>(o1.actor+mod::bodypool::ActorSerial)==o1.serial);
     CHECK(t.countSetRows(Test::SetSerialsMem,mod::bodypool::ActorRowSize)==2&&t.countSetRows(Test::SetActorsMem,mod::bodypool::ActorRowSize)==2
         &&t.countSetRows(Test::SetUuidsMem,mod::bodypool::UuidRowSize)==2);
     t.run(Verb::HiggsRelease);
     CHECK(t.state.owned.empty()&&t.releases==2&&t.destroyed==2&&t.cloneUnlists==2&&t.clonesDestroyed==2&&t.listedUnits.size()==1);
     CHECK(t.countSetRows(Test::SetSerialsMem,mod::bodypool::ActorRowSize)==0&&t.countSetRows(Test::SetActorsMem,mod::bodypool::ActorRowSize)==0
         &&t.countSetRows(Test::SetUuidsMem,mod::bodypool::UuidRowSize)==0);}
    // Pre-existing serial collision in S+0x38 and unreadable/missing S: skips colliding serials and refuses missing S without leaking clones.
    {Test t;t.restored();t.withClone=true;t.withLocator=true;t.initLocatorSet();
     const uint32_t nextId=(20u<<13)|8;
     const uint32_t uncheckedCandidate=((nextId*0x9e3779b1u)^(1u*0xc2b2ae35u))|1u;
     t.setPutSerial(uncheckedCandidate);
     t.run(Verb::HiggsAt);
     CHECK(t.inserts==1&&t.state.owned.size()==1&&t.state.owned[0].serial!=uncheckedCandidate&&t.countSetRows(Test::SetUuidsMem,mod::bodypool::UuidRowSize)==1);
     t.run(Verb::HiggsRelease);CHECK(t.state.owned.empty()&&t.cloneUnlists==1&&t.clonesDestroyed==1);
     // Missing S: refuses honestly and unwinds the clone cleanly (no unit/ref leak).
     t.f.put<uint64_t>(B+mod::bodypool::LocatorSetSlot,0);
     t.run(Verb::HiggsAt);CHECK(t.inserts==1&&t.state.owned.empty()&&t.cloneLists==t.cloneUnlists&&t.clonesCreated==t.clonesDestroyed&&t.listedUnits.size()==1);}
    // N spawn/despawn cycles (3 Higgs x 4 cycles): exact list/unlist and clone create/destroy pairs, no leak, first index resets to 8 every cycle.
    {Test t;t.restored();t.withClone=true;t.withLocator=true;t.initLocatorSet();
     for(int cycle=0;cycle<4;++cycle){
         for(int i=0;i<3;++i)t.run(Verb::HiggsAt);
         CHECK(t.state.owned.size()==3&&t.listedUnits.size()==4);
         CHECK(t.state.owned[0].id==((20u<<13)|8)&&t.state.owned[1].id==((20u<<13)|9)&&t.state.owned[2].id==((20u<<13)|10));
         CHECK(t.state.owned[0].serial!=t.state.owned[1].serial&&t.state.owned[1].serial!=t.state.owned[2].serial&&t.state.owned[0].serial!=t.state.owned[2].serial);
         t.run(Verb::HiggsRelease);
         CHECK(t.state.owned.empty()&&t.listedUnits.size()==1&&t.cloneLists==t.cloneUnlists&&t.clonesCreated==t.clonesDestroyed);}
     CHECK(t.inserts==12&&t.releases==12&&t.clonesCreated==12&&t.clonesDestroyed==12&&t.cloneLists==12&&t.cloneUnlists==12&&t.destroyed==12);}
    // His release gives his body back through his private unit's pending list: the unit is not unlisted with a body in it
    // (its teardown's handling of a pending body is unknown). He stays owned (not alive) until the body is given back;
    // then the sweep destroys the body, unlists the unit and releases the clone.
    {Test t;t.restored();t.withClone=true;t.withLocator=true;t.initLocatorSet();t.releaseLeavesBody=true;
     t.run(Verb::HiggsAt);t.run(Verb::HiggsAt);CHECK(t.state.owned.size()==2);
     t.run(Verb::HiggsRelease);
     CHECK(t.releases==2&&t.state.owned.size()==2&&t.cloneUnlists==0&&t.clonesDestroyed==0&&t.destroyed==2&&t.listedUnits.size()==3
         &&t.rows.find("unlisted once his body is given back")!=std::string::npos&&t.rows.find("refused")==std::string::npos);
     CHECK(t.sweep().empty()&&t.state.owned.size()==2&&t.cloneUnlists==0&&t.order.empty());   // still pending: nothing touched
     t.run(Verb::HiggsAt);CHECK(t.inserts==3&&t.state.owned.size()==3);                      // another Higgs meanwhile: his own unit
     t.bodiesGivenBack();const auto rows=t.sweep();
     CHECK(t.state.owned.size()==1&&t.order=="DD"&&t.cloneUnlists==2&&t.clonesDestroyed==2&&t.listedUnits.size()==2&&rows.find("unlisted")!=std::string::npos);
     t.run(Verb::HiggsRelease);CHECK(t.state.owned.size()==1&&t.cloneUnlists==2);
     t.bodiesGivenBack();t.sweep();CHECK(t.state.owned.empty()&&t.cloneUnlists==3&&t.clonesDestroyed==3&&t.listedUnits.size()==1&&t.releases==3);}
    // At most MaxHiggsUnits owned at once (each his own unit): the next is refused before any clone is made.
    {Test t;t.restored();t.withClone=true;t.withLocator=true;t.initLocatorSet();
     for(uint32_t i=0;i<MaxHiggsUnits;++i)t.state.owned.push_back(WarriorOwned{});
     t.run(Verb::HiggsAt);CHECK(!t.inserts&&t.clonesCreated==0&&t.rows.find("at most 64 at once")!=std::string::npos);
     t.state.owned.pop_back();t.run(Verb::HiggsAt);CHECK(t.inserts==1&&t.clonesCreated==1&&t.state.owned.size()==MaxHiggsUnits);}
    // Clone contract guards: pool!=1, IsDefaultUnit!=0, duplicate/mismatched UUIDs, and 0x2000 id-range exhaustion are refused with zero leaks.
    {Test t;t.restored();t.withClone=true;t.clonePool=2;t.run(Verb::HiggsAt);CHECK(!t.inserts&&t.cloneLists==0&&t.clonesCreated==1&&t.clonesDestroyed==1);}
    {Test t;t.restored();t.withClone=true;t.cloneDefault=1;t.run(Verb::HiggsAt);CHECK(!t.inserts&&t.cloneLists==0&&t.clonesCreated==1&&t.clonesDestroyed==1);}
    {Test t;t.restored();t.withClone=true;t.badCloneUuid=true;t.run(Verb::HiggsAt);CHECK(!t.inserts&&t.cloneLists==0&&t.clonesCreated==1&&t.clonesDestroyed==1);}
    {Test t;t.restored();t.withClone=true;t.badCloneOrigUuid=true;t.run(Verb::HiggsAt);CHECK(!t.inserts&&t.cloneLists==0&&t.clonesCreated==1&&t.clonesDestroyed==1);}
    {Test t;t.restored();t.withClone=true;t.f.put<uint32_t>(U+UnitFirst,0x1fff);t.run(Verb::HiggsAt);CHECK(!t.inserts&&t.clonesCreated==0&&t.cloneLists==0&&t.rows.find("exhausted")!=std::string::npos);}
    // Clone cleanup on mid-creation failure, combat death (live==0 before release), and unlist retry.
    {Test t;t.restored();t.withClone=true;t.withLocator=true;t.initLocatorSet();t.throws=true;t.run(Verb::HiggsAt);
     CHECK(t.state.owned.empty()&&t.releases==1&&t.destroyed==1&&t.cloneLists==1&&t.cloneUnlists==1&&t.clonesCreated==1&&t.clonesDestroyed==1&&t.listedUnits.size()==1);}
    {Test t;t.restored();t.withClone=true;t.withLocator=true;t.initLocatorSet();t.run(Verb::HiggsAt);CHECK(t.state.owned.size()==1);
     const uint64_t act=t.state.owned[0].actor;t.simUnregister(act);t.f.put<uint8_t>(act+ActorLive,0);
     t.run(Verb::HiggsRelease);CHECK(t.state.owned.empty()&&t.releases==0&&t.destroyed==1&&t.cloneUnlists==1&&t.clonesDestroyed==1&&t.listedUnits.size()==1);}
    {Test t;t.restored();t.withClone=true;t.withLocator=true;t.initLocatorSet();t.run(Verb::HiggsAt);
     t.unlistWorks=false;t.run(Verb::HiggsRelease);CHECK(t.state.owned.size()==1&&t.clonesDestroyed==0&&t.destroyed==1&&t.listedUnits.size()==2);
     t.unlistWorks=true;t.run(Verb::HiggsRelease);CHECK(t.state.owned.empty()&&t.clonesDestroyed==1&&t.destroyed==1&&t.listedUnits.size()==1);}
    // A streamed keep (humanload): no restore, no drop; higgsat without a fresh-body check (its body was never retained).
    {Test t;t.restored();t.state.kept->refs.streamed=true;t.state.kept->refs.body=Body;t.run(Verb::HiggsRestore);t.run(Verb::HiggsDrop);
        CHECK(t.lists==1&&t.state.kept&&t.rows.find("streamed by humanload")!=std::string::npos);
        t.f.put<uint64_t>(E+0x20,Body);t.run(Verb::HiggsAt);CHECK(t.inserts==1&&!t.state.owned.empty());}
    // His own locator (the story's way): made before the insertion with the arena config, the actor's +0x18 and +0x180
    // the game's own result, the locator's actor bookkeeping set; at the release cleared and the locator given back.
    {Test t;t.restored();t.withLocator=true;t.run(Verb::HiggsAt);const uint64_t L=t.madeLocator;
     CHECK(t.inserts==1&&L&&t.f.get<uint64_t>(A+0x18)==L&&t.f.get<uint64_t>(A+0x180)==Config&&t.f.get<uint32_t>(L+LocatorActorId)==t.id&&t.f.get<uint8_t>(L+LocatorLive)==1);
     CHECK(t.state.owned.size()==1&&t.state.owned[0].locator==L);
     {auto s=t.f.sampler();CHECK(higgsWatch(s,B,t.state).find("ours")!=std::string::npos);}
     t.run(Verb::HiggsRelease);CHECK(t.state.owned.empty()&&t.destroyed==1&&t.f.get<uint32_t>(L+LocatorActorId)==NoActor&&t.f.get<uint8_t>(L+LocatorLive)==0);}
    {Test t;t.restored();t.withLocator=true;t.badOriginal=true;t.run(Verb::HiggsAt);CHECK(!t.inserts&&t.state.owned.empty()&&t.destroyed==1);}   // OriginalUUID not its own
    // Live mx1: a Higgs released, the next one made 700 ms later in the same unit. The body the first one had is in the
    // unit's pool (actor id none): it is destroyed before the insertion, so the new Higgs gets a fresh body.
    {Test t;t.restored();t.run(Verb::HiggsAt);t.run(Verb::HiggsRelease);CHECK(t.state.owned.empty());t.bodyBack();
     auto& o=t.order;
     t.run(Verb::HiggsAt);CHECK(t.inserts==2&&t.state.owned.size()==1&&t.f.get<int32_t>(U+mod::bodypool::UnitBodyCount)==0&&o=="D"&&t.rows.find("fresh body")!=std::string::npos);}
    // Still pending (not given back yet): no insertion, said as coming; once given back it is destroyed and he is made.
    {Test t;t.restored();t.bodyBack(true);t.run(Verb::HiggsAt);CHECK(!t.inserts&&t.state.owned.empty()&&t.order.empty()&&t.rows.find("coming")!=std::string::npos);
     t.f.put<int32_t>(U+mod::bodypool::UnitPendingCount,0);t.run(Verb::HiggsAt);CHECK(t.inserts==1&&t.order=="D");}
    // Live mx4: a Higgs's release erases his rows of the game's locator set unchecked. With his actor in the set (kind 6),
    // his serial and his locator's UUID must be there too; otherwise he is not released and stays owned.
    {namespace bp=mod::bodypool;
     auto inSet=[](Test& t,bool uuid){const uint64_t L=t.madeLocator;auto& f=t.f;
         const uint64_t actors=LocRows,serials=LocRows+0x100,uuids=LocRows+0x200;f.zero(LocRows,0x300);
         for(auto [table,rows,cap]:{std::tuple{bp::SetActors,actors,4u},{bp::SetSerials,serials,4u},{bp::SetUuids,uuids,4u}}){f.put<uint64_t>(LocSet+table,rows);f.put<uint32_t>(LocSet+table+bp::TableCapacity,cap);}
         const uint32_t serial=f.get<uint32_t>(A+bp::ActorSerial);
         f.put<uint32_t>(actors+bp::ActorRowSize,0x80000001);f.put<uint64_t>(actors+bp::ActorRowSize+8,(uint64_t(t.id&0x1fe000)<<19)|serial);f.put<uint32_t>(actors+bp::ActorRowSize+0x10,bp::SetKindLocated);
         f.put<uint32_t>(serials+2*bp::ActorRowSize,0x80000002);f.put<uint32_t>(serials+2*bp::ActorRowSize+8,serial);
         if(uuid){f.put<uint32_t>(uuids,0x80000003);for(uint64_t i=0;i<16;++i)f.put<uint8_t>(uuids+8+i,f.get<uint8_t>(L+8+i));}};
     {Test t;t.restored();t.withLocator=true;t.f.put<uint32_t>(A+bp::ActorSerial,0x55);t.run(Verb::HiggsAt);inSet(t,true);
      t.run(Verb::HiggsRelease);CHECK(t.releases==1&&t.state.owned.empty());}
     {Test t;t.restored();t.withLocator=true;t.f.put<uint32_t>(A+bp::ActorSerial,0x55);t.run(Verb::HiggsAt);inSet(t,false);
      t.run(Verb::HiggsRelease);CHECK(t.releases==0&&t.state.owned.size()==1&&t.f.get<uint8_t>(A+ActorLive)==1&&t.rows.find("ObjectUUID is not in the game's locator set")!=std::string::npos);}
     // His slot holds another Higgs now (the same id, another locator): that one is never released; ours is forgotten
     // and the locator made for him given back.
     {Test t;t.restored();t.withLocator=true;t.run(Verb::HiggsAt);t.f.put<uint64_t>(A+0x18,M+0x58000);
      t.run(Verb::HiggsRelease);CHECK(t.releases==0&&t.state.owned.empty()&&t.destroyed==1&&t.f.get<uint8_t>(A+ActorLive)==1);}
     // The game released him itself: forgotten, his locator given back, nothing released twice.
     {Test t;t.restored();t.withLocator=true;t.run(Verb::HiggsAt);t.f.put<uint8_t>(A+ActorLive,0);
      t.run(Verb::HiggsRelease);CHECK(t.releases==0&&t.state.owned.empty()&&t.destroyed==1);}}
    CHECK(parse("higgsrestore entity s","s")&&parse("higgsrestore entity s","s")->mode==1&&!parse("higgsrestore entity 1 s","s")&&!parse("higgskeep entity s","s"));
}
}
int main(){checks();if(failures)return 1;std::puts("Higgs lifecycle tests passed");}
