// humanload against fake memory: Higgs and the WW1 soldiers streamed by Location; native code never executes here.
#include "humanload.h"
#include "bodypool.h"
#include "arenaload.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::humanload;
namespace sp=mod::spawners;
namespace al=mod::arenaload;
namespace {
constexpr uint64_t B=0x140000000,Getter=B+0x1100000,X=0x20000000;
constexpr uint64_t SMO=X+0x1000,REF=X+0x2000,HANDLE=X+0x2100,LOC=X+0x2200,LTXT=X+0x2300,SE=X+0x2400,
    REF2=X+0x2800,HANDLE2=X+0x2900,LOC2=X+0x2a00,LTXT2=X+0x2b00,SE2=X+0x2c00,
    M=X+0xe000,UA=X+0x3100,U=X+0x3200,ACT=X+0x3400,A0=X+0x3800,A1=X+0x3c00,
    COLL=X+0x4000,OA=X+0x4100,LOCT=X+0x4400,R=X+0x4800,CFG=X+0x4c00,BH=X+0x5000,BE=X+0x5100,BODY=X+0x5200,R2=X+0x5400,JUNK=X+0x5800,
    WS=X+0x6000,WTab=X+0x7000,WNone=X+0x9000,WRifle=X+0x9400,WKnife=X+0x9800,WMag=X+0x9c00,WProj=X+0xa000,WAtk=X+0xa400,WBytes=X+0xa800,
    PP=X+0xb000,PT=X+0xb400,SCFG=X+0xc000,SIDS=X+0xc400,CCFG=X+0xc800,NEST1=X+0xd000,NEST2=X+0xd400,GTXT=X+0xd800,GL=X+0x11000,GENT=X+0x14000;
constexpr uint64_t CLocVt=0x3e2a4b8,CResVt=0x3e2a888,CCfgVt=0x3e2a280,LocatorVt=0x3e2a350,HResVt=0x3e2b9d8,HCfgVt=sp::HiggsConfigVtable,MResVt=0x3db4f58,MCfgVt=0x3db5000,ParamVt=0x3f00200,MagVt=0x3f00300,ProjVt=0x3f00400,AtkVt=0x3f00500,JunkVt=0x3f00600;
const char* Path="levels/worlds/test/human_resource";const char* Path2="levels/worlds/test/human_weapons";
struct Fake : testsup::Memory {
    Kind kind;
    std::string rows;std::vector<std::string> calls,asked;bool listWorks=true,pokeWorks=true,linkWrong=false;
    State state;
    template<class T> void put(uint64_t at,T v){write(at,&v,sizeof v);}
    void write(uint64_t at,const void* p,size_t n){put_bytes(at,p,n);}
    void text(uint64_t at,const char* t){for(size_t i=0;i<=std::strlen(t);++i)bytes[at+i]=uint8_t(t[i]);}
    mod::discovery::Sampler sampler(){mod::discovery::Sampler s(reader(),B);s.sections.push_back({B,0x3b00000,true});return s;}   // the pinned code (codepins.h checks it lies in an executable section)
    void type(uint64_t vt,uint64_t descriptor){uint64_t fn=Getter+(vt&0xffff);put<uint64_t>(B+vt,fn);
        uint8_t b[8]={0x48,0x8d,0x05,0,0,0,0,0xc3};int32_t d=int32_t(B+descriptor-(fn+7));std::memcpy(b+3,&d,4);write(fn,b,8);}
    void object(uint64_t at,uint64_t vt,uint8_t uuid){zero(at,0x200);put<uint64_t>(at,B+vt);put<uint32_t>(at+sp::RefCount,2);put<uint8_t>(at+8,uuid);}
    void pin(uint64_t rva,std::initializer_list<uint8_t> list){uint64_t at=B+rva;for(uint8_t b:list)bytes[at++]=b;}
    void table(uint64_t off,const std::vector<uint64_t>& objects){put<int32_t>(WS+off,int32_t(objects.size()));put<int32_t>(WS+off+4,16);put<uint64_t>(WS+off+8,WTab+off*0x10);
        for(size_t i=0;i<16;++i)put<uint64_t>(WTab+off*0x10+8*i,i<objects.size()?objects[i]:0);}
    std::vector<uint64_t> entries(uint64_t off){std::vector<uint64_t> v;for(int32_t i=0;i<get<int32_t>(WS+off);++i)v.push_back(get<uint64_t>(WTab+off*0x10+8*uint64_t(i)));return v;}
    bool has(uint64_t off,uint64_t o){auto v=entries(off);return std::find(v.begin(),v.end(),o)!=v.end();}
    std::string order()const{std::string o;for(const auto& c:calls)o+=c[0];return o;}
    explicit Fake(Kind k=Kind::Higgs):kind(k){
        // The streaming manager and its pinned slots and prologues (arenaload's).
        put(B+al::StreamSlot,SMO);zero(SMO,0x100);put(SMO,B+al::StreamClass);
        put(B+al::StreamClass+0x10,B+al::StreamLinkFn);put(B+al::StreamClass+0x20,B+al::StreamUnlinkFn);put(B+al::StreamClass+0x38,B+al::StreamAskFn);
        pin(al::StreamLinkFn,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57});
        pin(al::StreamAskFn,{0x48,0x8b,0x02,0x4c,0x8b,0x08,0x4d,0x85,0xc9,0x74,0x20,0x49,0x83,0x79,0x10,0x00});
        pin(al::StreamRequestFn,{0x40,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,0x9f,0x1e,0x18});
        pin(al::StreamReleaseFn,{0x40,0x56,0x41,0x54,0x48,0x81,0xec,0x88,0x00,0x00,0x00,0x80,0xb9,0x99,0x00,0x00});
        pin(al::StreamUnlinkFn,{0x40,0x56,0x57,0x48,0x83,0xec,0x28,0x80,0xb9,0x99,0x00,0x00,0x00,0x00,0x48,0x8b});
        pin(0x2fc289c,{0x48,0x8b,0x0d,0x15,0x01,0xc3,0x04,0xe8,0xe8,0xb9,0xbb,0xff,0xba,0x6a,0x00,0x00});
        pin(0x2b7e290,{0x48,0x8b,0x81,0xe0,0x00,0x00,0x00,0x48,0x85,0xc0,0x75,0x07,0x48,0x8d,0x81,0xe8});
        pin(0x2b7e470,{0x48,0x8b,0x41,0x28,0x48,0x63,0xd2,0xc5,0xfa,0x10,0x04,0x90,0xc3,0xcc,0xcc,0xcc});
        // Higgs's stamina parameter: P+0xe0 null, so the table is at *(P+0xe8+0x28).
        put(B+PlayerParamSlot,PP);zero(PP,0x200);put<uint64_t>(PP+PlayerParamInline+PlayerParamTable,PT);zero(PT,0x400);put<float>(PT+4*StaminaIndex,850.7f);
        for(uint64_t r:{REF,REF2})put<uint64_t>(r,r==REF?HANDLE:HANDLE2);
        for(uint64_t h:{HANDLE,HANDLE2})zero(h,16);
        put<uint64_t>(LOC,LTXT);put<uint64_t>(LOC+8,0xffffffff);text(LTXT,Path);put<uint64_t>(LOC2,LTXT2);put<uint64_t>(LOC2+8,0xffffffff);text(LTXT2,Path2);
        put(B+mod::game::GameActorManager::Slot,M);zero(M,0x500);put<uint64_t>(M+mod::game::GameActorManager::Units,UA);zero(UA,64);
        type(LocatorVt,HiggsLocatorType);type(HResVt,sp::HiggsResourceType);type(HCfgVt,sp::HiggsConfigType);type(MResVt,sp::MuleResourceType);type(MCfgVt,0x4c0dd20);
        type(ParamVt,sp::WeaponParameterType);type(MagVt,sp::MagazineParameterType);type(ProjVt,sp::ProjectileParameterType);type(AtkVt,sp::AttackParameterType);type(JunkVt,0x4f00000);
        // The file: a locator template naming the unit resource and the config, the weapon parameters, a projectile.
        zero(COLL,0x60);put(COLL,B+al::CollectionClass);put<int32_t>(COLL+al::CollectionCount,5);put<uint64_t>(COLL+al::CollectionArray,OA);
        for(auto [i,o]:{std::pair<int,uint64_t>{0,JUNK},{1,LOCT},{2,WRifle},{3,WKnife},{4,WProj}})put<uint64_t>(OA+8*uint64_t(i),o);
        object(JUNK,JunkVt,0x11);object(LOCT,LocatorVt,0x12);
        const bool higgs=k==Kind::Higgs,cliff=k==Kind::Cliff,other=family(k)>=Family::Gun;
        type(CLocVt,CliffLocatorType);type(CResVt,sp::CliffResourceType);type(CCfgVt,CliffConfigType);
        const uint64_t ORes=0x3f10000,OLoc=0x3f10100;
        if(other){type(ORes,family(k)==Family::Gun?GunResourceType:family(k)==Family::Launcher?LauncherResourceType:PlaneResourceType);
            type(OLoc,family(k)==Family::Gun?GunLocatorType:family(k)==Family::Launcher?LauncherLocatorType:PlaneLocatorType);}
        object(R,higgs?HResVt:cliff?CResVt:other?ORes:MResVt,0x13);put<uint8_t>(R+mod::game::BtUnitResource::Original,0x42);put<uint32_t>(R+mod::game::BtUnitResource::Pool,higgs?1:8);put<uint32_t>(R+mod::game::BtUnitResource::Entities,1);put<uint64_t>(R+mod::game::BtUnitResource::Body,BH);
        if(cliff){object(CCFG,CCfgVt,0x17);put<uint64_t>(LOCT,B+CLocVt);put<uint64_t>(LOCT+CliffLocatorConfig,CCFG);put<uint32_t>(R+mod::game::BtUnitResource::Pool,1);}
        if(other){put<uint64_t>(LOCT,B+OLoc);put<uint64_t>(LOCT+GunLocatorUnit,R);put<uint32_t>(R+mod::game::BtUnitResource::Pool,2);}
        if(!higgs&&!cliff&&!other){std::array<uint8_t,16> u{};for(int i=0;i<16;++i)u[size_t(i)]=soldierResourceUuid()[size_t(i)];write(R+mod::game::BtUnitResource::Original,u.data(),16);
            put<uint8_t>(R+MuleTypeOffset,4);put<uint64_t>(R+sp::MuleConfig,SCFG);put<int32_t>(R+sp::ResourceReinforceMax,8);
            object(SCFG,MCfgVt,0x14);put<int32_t>(SCFG+sp::ConfigWeaponIds,1);put<uint64_t>(SCFG+sp::ConfigWeaponIds+8,SIDS);put<uint8_t>(SIDS,0x40);}
        zero(BH,16);put<uint64_t>(BH,BE);zero(BE,0x30);put<uint64_t>(BE+0x10,7);
        if(k==Kind::Gun){text(GTXT,"ds/entities/weapons/ww1_machinegun_game_actor");put<uint64_t>(BE,GTXT);}
        put<uint64_t>(LOCT+0x60,R);if(!cliff)put<uint64_t>(LOCT+HiggsLocatorConfig,higgs?CFG:0);
        object(CFG,HCfgVt,0x15);put<float>(CFG+0x40,6000);put<float>(CFG+0x44,7000);put<float>(CFG+0x48,8000);
        // The weapon system: the world's table has id 0, the magazine 5 and the attack 0x77; the file brings the rest.
        object(WNone,ParamVt,0x20);object(WRifle,ParamVt,0x21);object(WKnife,ParamVt,0x22);object(WMag,MagVt,0x23);object(WProj,ProjVt,0x24);object(WAtk,AtkVt,0x25);
        const bool gun=family(k)==Family::Gun;
        put<uint8_t>(WRifle+sp::WeaponParameterId,higgs?sp::HiggsRifle:cliff?0x4c:gun?0x43:0x40);put<uint8_t>(WKnife+sp::WeaponParameterId,higgs?sp::HiggsKnife:cliff?0x5b:0x41);
        // A fixed gun's entity resource (its body data's): FixedGunWeaponId 0x43; the file reaches it through a reference.
        type(0x3f10a00,GunEntityResourceType);object(GENT,0x3f10a00,0x31);put<uint8_t>(GENT+GunWeaponId,0x43);if(gun)put<uint64_t>(LOCT+0x68,GENT);
        put<int32_t>(WRifle+sp::ParameterMagazines,1);put<uint64_t>(WRifle+sp::ParameterMagazines+8,WBytes);put<uint8_t>(WBytes,5);
        put<uint8_t>(WMag+sp::WeaponParameterId,5);put<uint8_t>(WMag+sp::MagazineProjectile,9);
        put<uint8_t>(WProj+sp::WeaponParameterId,9);put<uint16_t>(WProj+sp::ProjectileAttack,0x77);put<uint16_t>(WAtk+sp::WeaponParameterId,0x77);
        put(B+sp::WeaponSystemSlot,WS);zero(WS,0x100);
        table(sp::WeaponTableCount,{WNone});table(sp::WeaponMagazineTable,{WMag});table(sp::WeaponProjectileTable,{});table(sp::WeaponPartsTable,{});table(sp::WeaponAttackTable,{WAtk});
        zero(A0,0x200);zero(A1,0x200);
    }
    Api api(){Api a;
        a.storage=[this](Kind,size_t slot,const std::string& location){calls.push_back("s");asked.push_back(location);return slot?Storage{REF2,LOC2}:Storage{REF,LOC};};
        a.link=[this](uint64_t ref,uint64_t location,const Uuid& target){calls.push_back("l");const bool two=ref==REF2;const uint64_t h=two?HANDLE2:HANDLE,e=two?SE2:SE;
            put<uint64_t>(h,e);put<uint64_t>(h+8,SMO);zero(e,0x30);put<uint64_t>(e,two?LTXT2:LTXT);Uuid u=target;if(linkWrong)u[0]^=1;write(e+al::EntryUuid,u.data(),16);(void)location;};
        a.request=[this](uint64_t ref,uint8_t level){calls.push_back(level?"r":"0");if(!level){const uint64_t h=ref==REF2?HANDLE2:HANDLE;put<uint64_t>(h+8,SMO);}};
        a.unlink=[this](uint64_t ref){calls.push_back("u");put<uint64_t>(ref==REF2?HANDLE2:HANDLE,0);};
        a.poke32=[this](uint64_t at,uint32_t v){calls.push_back("w");if(pokeWorks)put<uint32_t>(at,v);};
        a.units.list=[this](uint64_t r){calls.push_back("L");if(!listWorks)return;
            const Family f=family(kind);
            zero(U,0x300);put<uint64_t>(U,B+(f==Family::Higgs?sp::HiggsUnitVtable:f==Family::Cliff?sp::CliffUnitVtable:f==Family::Gun?GunUnitVtable:f==Family::Launcher?LauncherUnitVtable:f==Family::Plane?PlaneUnitVtable:mod::game::DSMuleGameActorUnit::Vtable));
            for(uint32_t i=0;i<2;++i){const uint64_t a=i?A1:A0;put<uint64_t>(a,B+(f==Family::Gun?GunActorVtable:f==Family::Launcher?LauncherActorVtable:f==Family::Plane?PlaneActorVtable:CliffActorVtable));
                put<uint32_t>(a+8,(23u<<13)|(7+i));put<uint64_t>(a+mod::game::GameActor::Unit,U);}put<uint64_t>(U+mod::game::GameActorUnit::Resource,r);put<uint32_t>(U+mod::game::GameActorUnit::FirstId,7);
            put<uint32_t>(U+mod::game::GameActorUnit::ActorCount,get<uint32_t>(r+mod::game::BtUnitResource::Pool));put<uint64_t>(U+mod::game::GameActorUnit::Actors,ACT);put<uint64_t>(ACT,A0);put<uint64_t>(ACT+8,A1);
            put<int32_t>(M+mod::game::GameActorManager::UnitCount,1);put<uint64_t>(UA,U);};
        a.units.unlist=[this](uint64_t r){calls.push_back("U");(void)r;put<int32_t>(M+mod::game::GameActorManager::UnitCount,0);};
        a.units.registerWeapons=[this](const std::vector<uint64_t>& objects){calls.push_back("G");
            for(auto o:objects){const uint64_t off=get<uint64_t>(o)==B+ProjVt?sp::WeaponProjectileTable:sp::WeaponTableCount;auto v=entries(off);v.push_back(o);table(off,v);}};
        a.units.unregisterWeapons=[this](const std::vector<uint64_t>& objects){calls.push_back("X");
            for(auto o:objects)for(uint64_t off:{sp::WeaponTableCount,sp::WeaponProjectileTable}){auto v=entries(off);v.erase(std::remove(v.begin(),v.end(),o),v.end());table(off,v);}};
        a.allocate=[this](size_t n){calls.push_back("A");const uint64_t at=X+0xf000+0x200*uint64_t(allocated++);zero(at,n);return at;};
        a.write=[this](uint64_t at,const void* from,size_t n){write(at,from,n);};
        a.units.addRef=[](uint64_t){};a.units.release=[](uint64_t){};a.units.poke=[](uint64_t,const void*,size_t){};
        return a;}
    CliffApi cliffApi(){CliffApi a;
        a.find=[this](uint32_t id)->uint64_t{for(uint64_t x:{A0,A1})if(get<uint32_t>(x+8)==id&&get<uint8_t>(x+mod::game::GameActor::Live))return x;return 0;};
        a.release=[this](uint32_t id){calls.push_back("R");if(!releaseWorks)return false;for(uint64_t x:{A0,A1})if(get<uint32_t>(x+8)==id)put<uint8_t>(x+mod::game::GameActor::Live,0);return true;};
        a.insert=[this](uint64_t unit,const sp::Vec3&,uint64_t locator,uint32_t serial,uint32_t& id){calls.push_back("I");CHECK(unit==U);
            for(uint32_t i=0;i<get<uint32_t>(U+mod::game::GameActorUnit::ActorCount)&&i<2;++i){const uint64_t x=i?A1:A0;if(get<uint8_t>(x+mod::game::GameActor::Live))continue;
                put<uint8_t>(x+mod::game::GameActor::Live,1);put<uint32_t>(x+mod::bodypool::ActorSerial,serial);put<uint64_t>(x+mod::game::GameActor::Locator,badLocator?0:locator);
                id=get<uint32_t>(x+8)+(badId?1:0);
                if(simLocatorSet)simRegister(get<uint32_t>(x+8),serial,locator);
                return true;}
            return false;};
        a.destroyBody=[this](uint64_t unit,uint64_t e){calls.push_back("B");CHECK(unit==U);const int32_t n=get<int32_t>(U+mod::bodypool::UnitBodyCount);
            for(int32_t i=0;i<n;++i)if(get<uint64_t>(PoolData+0x18*uint64_t(i))==e+mod::bodypool::HandleOffset){
                for(int32_t j=i;j+1<n;++j)put<uint64_t>(PoolData+0x18*uint64_t(j),get<uint64_t>(PoolData+0x18*uint64_t(j+1)));
                put<int32_t>(U+mod::bodypool::UnitBodyCount,n-1);return true;}
            return false;};
        if(ownLocator){
            // The native: a locator of Cliff's class, the file's config, a copy of the file's battle point at his place.
            a.locator=[this](const sp::Vec3& at,uint64_t file)->uint64_t{calls.push_back("C");const uint64_t p=OwnLoc+0x400*uint64_t(cliffLocators++);
                object(p,CLocVt,0x51);put<uint8_t>(p+15,uint8_t(cliffLocators));write(p+sp::LocatorOriginal,&bytes[p+8],0);put<uint8_t>(p+sp::LocatorOriginal,0x51);put<uint8_t>(p+sp::LocatorOriginal+7,uint8_t(cliffLocators));
                put<uint64_t>(p+CliffLocatorConfig,get<uint64_t>(file+CliffLocatorConfig));
                if(const uint64_t point0=get<uint64_t>(file+CliffLocatorBattlePoint)){const uint64_t copy=p+0x200;for(uint64_t i=0;i<BattlePointSize;++i)put<uint8_t>(copy+i,get<uint8_t>(point0+i));
                    const sp::Vec3 place=badPoint?sp::Vec3{25,-92.8,86.4}:at;write(copy+BattlePointPlace,place.data(),24);put<uint64_t>(p+CliffLocatorBattlePoint,copy);}
                put<uint32_t>(p+sp::LocatorActorId,mod::game::GameActor::NoActor);return p;};
            a.destroyLocator=[this](uint64_t){calls.push_back("D");++destroyed;};
            a.poke=[this](uint64_t at,const void* from,size_t n){write(at,from,n);};}
        return a;}
    // The unit's pool of bodies (bodypool.h): one body a released Cliff had, given back (actor id none) or still pending.
    static constexpr uint64_t PoolData=X+0x30000,PendingData=X+0x30400,OldBody=X+0x31000,OwnLoc=X+0x32000,Point=X+0x34000,
        SetActorsMem=X+0x36000,SetSerialsMem=X+0x37000,SetUuidsMem=X+0x38000;
    static constexpr uint32_t SetCap=16;
    bool ownLocator=false,badPoint=false,simLocatorSet=false;size_t cliffLocators=0;
    void initLocatorSet(){
        namespace bp=mod::bodypool;
        zero(SetActorsMem,SetCap*bp::ActorRowSize);zero(SetSerialsMem,SetCap*bp::ActorRowSize);zero(SetUuidsMem,SetCap*bp::UuidRowSize);
        put<uint64_t>(PP+bp::SetActors,SetActorsMem);put<uint32_t>(PP+bp::SetActors+bp::TableCapacity,SetCap);
        put<uint64_t>(PP+bp::SetSerials,SetSerialsMem);put<uint32_t>(PP+bp::SetSerials+bp::TableCapacity,SetCap);
        put<uint64_t>(PP+bp::SetUuids,SetUuidsMem);put<uint32_t>(PP+bp::SetUuids+bp::TableCapacity,SetCap);
        simLocatorSet=true;
    }
    void simRegister(uint32_t actorId,uint32_t serial,uint64_t locator){
        namespace bp=mod::bodypool;
        for(uint32_t i=0;i<SetCap;++i)if(get<uint32_t>(SetSerialsMem+i*bp::ActorRowSize)&&get<uint32_t>(SetSerialsMem+i*bp::ActorRowSize+8)==serial)return;
        for(uint32_t i=0;i<SetCap;++i)if(!get<uint32_t>(SetSerialsMem+i*bp::ActorRowSize)){
            put<uint32_t>(SetSerialsMem+i*bp::ActorRowSize,serial|0x80000000u);put<uint32_t>(SetSerialsMem+i*bp::ActorRowSize+8,serial);break;}
        const uint64_t key=bp::actorKey(actorId,serial);
        for(uint32_t i=0;i<SetCap;++i)if(!get<uint32_t>(SetActorsMem+i*bp::ActorRowSize)){
            put<uint32_t>(SetActorsMem+i*bp::ActorRowSize,0x80000001u+i);put<uint64_t>(SetActorsMem+i*bp::ActorRowSize+8,key);
            put<uint32_t>(SetActorsMem+i*bp::ActorRowSize+0x10,bp::SetKindLocated);break;}
        if(locator){
            std::array<uint8_t,16> u{};for(size_t k=0;k<16;++k)u[k]=get<uint8_t>(locator+8+k);
            for(uint32_t i=0;i<SetCap;++i)if(!get<uint32_t>(SetUuidsMem+i*bp::UuidRowSize)){
                put<uint32_t>(SetUuidsMem+i*bp::UuidRowSize,0x80000100u+i);write(SetUuidsMem+i*bp::UuidRowSize+8,u.data(),16);break;}}
    }
    void bodyBack(bool pending=false){zero(PoolData,0x40);zero(PendingData,0x40);zero(OldBody,0x400);put<uint32_t>(OldBody+mod::bodypool::BodyActorId,mod::bodypool::NoActor);
        put<uint64_t>(U+mod::bodypool::UnitBodies,PoolData);put<int32_t>(U+mod::bodypool::UnitBodyCount,1);put<uint64_t>(PoolData,OldBody+mod::bodypool::HandleOffset);
        put<uint64_t>(U+mod::bodypool::UnitPending,PendingData);put<int32_t>(U+mod::bodypool::UnitPendingCount,pending?1:0);if(pending)put<uint64_t>(PendingData,OldBody+mod::bodypool::HandleOffset);}
    bool releaseWorks=true,badLocator=false,placeSticks=true,badId=false;CliffState cliffs;ActorState actors;
    std::function<std::optional<double>(double,double,double)> groundFn;
    ActorApi actorApi(){ActorApi a;auto c=cliffApi();a.find=c.find;a.release=c.release;a.insert=c.insert;a.ground=groundFn;a.destroyBody=c.destroyBody;
        a.poke=[this](uint64_t at,const void* from,size_t n){calls.push_back("P");if(placeSticks)write(at,from,n);};
        a.gunLocator=[this](uint64_t resource,const sp::Vec3& at,float)->uint64_t{calls.push_back("G");const uint64_t p=GL+0x200*uint64_t(gunLocators++);
            object(p,0x3f10100,0x30);put<uint8_t>(p+15,uint8_t(gunLocators));if(!badGunLocator)write(p+sp::LocatorOriginal,&bytes[p+8],0),put<uint8_t>(p+sp::LocatorOriginal,0x30),put<uint8_t>(p+sp::LocatorOriginal+7,uint8_t(gunLocators));
            put<uint64_t>(p+GunLocatorUnit,resource);write(p+sp::LocatorPlace,at.data(),24);return p;};
        a.destroyLocator=[this](uint64_t){calls.push_back("D");++destroyed;};return a;}
    size_t gunLocators=0,destroyed=0;bool badGunLocator=false;
    uint32_t at(uint32_t n,Shell shell=Shell::Any){auto s=sampler();return actorsAt(s,state,n,{50,60,70},90,actors,actorApi(),[this](const std::string& r){rows+=r;},shell);}
    bool cliffAt(){auto s=sampler();return mod::humanload::cliffAt(s,state,{1,2,3},cliffs,cliffApi(),[this](const std::string& r){rows+=r;});}
    Gate gate(){Gate g;g.thread=true;g.loaded=true;g.busy=[this](Kind){return busy;};return g;}
    std::string busy;size_t allocated=0;
    // The world's table holds a complete EnemyAssaultRifle (0x3b) and the projectile; the file brings no Higgs weapon.
    void worldRifleOnly(){const uint64_t WW=X+0xe800;object(WW,ParamVt,0x26);put<uint8_t>(WW+sp::WeaponParameterId,0x3b);
        put<int32_t>(WW+sp::ParameterMagazines,1);put<uint64_t>(WW+sp::ParameterMagazines+8,WBytes);put<uint64_t>(WW+sp::ParameterEntity,JUNK);
        table(sp::WeaponTableCount,{WNone,WW});table(sp::WeaponProjectileTable,{WProj});put<uint64_t>(OA+16,JUNK);put<uint64_t>(OA+24,JUNK);}
    std::vector<File> files(bool two=false){Uuid u{};u[0]=0x61;std::vector<File> v{{Path,u}};if(two){Uuid w{};w[0]=0x62;v.push_back({Path2,w});}return v;}
    bool ask(uint32_t pool=0,bool two=false){auto s=sampler();return load(s,kind,pool,files(two),gate(),api(),state,[this](const std::string& r){rows+=r;});}
    void arrive(){put<uint64_t>(HANDLE+8,(uint64_t(0xf8)<<52)|SMO);put<uint64_t>(SE+al::EntryObject,COLL);}
    void bodyIn(){put<uint64_t>(BH+8,uint64_t(0xf9)<<52);put<uint64_t>(BE+0x20,BODY);zero(BODY,0x40);put<uint64_t>(BODY+mod::game::BtUnitResource::Body,GENT);}
    Progress poll(){auto s=sampler();return loaded(s,gate(),api(),state,[this](const std::string& r){rows+=r;});}
    bool giveBack(){auto s=sampler();return unload(s,gate(),api(),state,[this](const std::string& r){rows+=r;});}
    bool said(const std::string& part)const{return rows.find(part)!=std::string::npos;}
};
void checks(){
    // The lab lines.
    {auto c=parse("humanload higgs run","run");CHECK(c&&c->verb==Verb::Load&&c->kind==Kind::Higgs&&c->files.empty()&&!c->pool);}
    {auto c=parse("humanload soldier pool 12 levels/a/b 0102030405060708090a0b0c0d0e0f10 levels/c 1102030405060708090a0b0c0d0e0f10 run","run");
     CHECK(c&&c->kind==Kind::Soldier&&c->pool==12&&c->files.size()==2&&c->files[0].location=="levels/a/b"&&c->files[1].uuid[0]==0x11);}
    {auto c=parse("humanscene 0x1234 run","run");CHECK(c&&c->verb==Verb::Scene&&c->address==0x1234&&!c->kind);}
    CHECK(parse("humanloaded run","run")->verb==Verb::Loaded);CHECK(parse("humanunload soldier run","run")->kind==Kind::Soldier);
    for(auto t:{"humanload higgs","humanload quad run","humanload higgs pool 0 run","humanload higgs pool 8193 run","humanload higgs levels/a run","humanload higgs Levels/A 0102030405060708090a0b0c0d0e0f10 run",
                "humanload higgs levels/a 00000000000000000000000000000000 run","humanload higgs noslash 0102030405060708090a0b0c0d0e0f10 run","humanscene run","humanscene 0x0 run","humanloaded higgs soldier run","humanunload 1 run",
                "humanload higgs a/1 0102030405060708090a0b0c0d0e0f10 a/2 0102030405060708090a0b0c0d0e0f10 a/3 0102030405060708090a0b0c0d0e0f10 a/4 0102030405060708090a0b0c0d0e0f10 a/5 0102030405060708090a0b0c0d0e0f10 a/6 0102030405060708090a0b0c0d0e0f10 a/7 0102030405060708090a0b0c0d0e0f10 run"})
        CHECK(!parse(t,"run"));
    // No file given: the kind's known files (the live read), each asked for its own Location.
    for(Kind k:{Kind::Higgs,Kind::Soldier,Kind::Cliff}){Fake f(k);auto s=f.sampler();CHECK(!knownFiles(k).empty());
     CHECK(!load(s,k,0,{},f.gate(),f.api(),f.state,[&](const std::string& r){f.rows+=r;}));CHECK(f.asked.size()==1&&f.asked[0]==knownFiles(k)[0].location&&f.said("not prepared"));}
    CHECK(knownFiles(Kind::Cliff).size()==2&&knownFiles(Kind::Cliff)[1].location=="ds/entities/weapons/cliff_rifle");
    CHECK(knownFiles(Kind::Soldier)[0].location=="levels/worlds/_l500_warrior01/leveldata/area"&&knownFiles(Kind::Higgs)[0].uuid[0]==0xa0);
    // Higgs: link, request, the file arrives, its weapons registered, the unit made, the body loads; adopted for higgsat; given back.
    {Fake f;CHECK(f.ask());CHECK(f.order()=="slr"&&f.state.active);
     CHECK(f.poll()==Progress::Waiting&&f.said("streaming:"));
     f.arrive();CHECK(f.poll()==Progress::Waiting);
     CHECK(f.has(sp::WeaponTableCount,WRifle)&&f.has(sp::WeaponTableCount,WKnife)&&f.has(sp::WeaponProjectileTable,WProj));
     CHECK(f.state.listed&&f.state.resource==R&&f.state.config==CFG&&f.state.weapons.size()==3&&f.get<int32_t>(M+mod::game::GameActorManager::UnitCount)==1&&f.said("body data is linked, not loaded"));
     std::string why;auto s=f.sampler();CHECK(!adoptHiggs(s,f.state,why));
     f.bodyIn();CHECK(f.poll()==Progress::Complete);
     auto h=adoptHiggs(s,f.state,why);CHECK(h&&h->refs.streamed&&h->config==CFG&&h->lives[2]==8000&&h->stamina==850&&h->refs.listed&&h->refs.resource==R);
     // A live actor of the unit keeps it; then the unit goes, the weapons, the request.
     f.put<uint8_t>(A0+mod::game::GameActor::Live,1);CHECK(!f.giveBack()&&f.state.active&&f.said("live actor"));f.put<uint8_t>(A0+mod::game::GameActor::Live,0);
     f.busy="2 owned Higgs";CHECK(!f.giveBack());f.busy.clear();
     f.calls.clear();CHECK(f.giveBack());CHECK(f.order()=="UX0u"&&!f.state.active&&!f.get<int32_t>(M+mod::game::GameActorManager::UnitCount)&&!f.has(sp::WeaponTableCount,WRifle)&&!f.has(sp::WeaponProjectileTable,WProj)&&f.has(sp::WeaponTableCount,WNone));}
    // Higgs's ids in no file: stand-ins copied from the world's complete rifle, registered, no weapon entity; given back.
    {Fake f;f.worldRifleOnly();CHECK(f.ask());f.arrive();f.poll();CHECK(f.state.standIns.size()==2&&f.state.listed);
     const auto w=f.entries(sp::WeaponTableCount);CHECK(w.size()==4);
     for(uint64_t c:f.state.standIns){const uint8_t id=f.get<uint8_t>(c+sp::WeaponParameterId);CHECK((id==sp::HiggsRifle||id==sp::HiggsKnife)&&!f.get<uint64_t>(c+sp::ParameterEntity)&&f.get<uint32_t>(c+sp::RefCount)==StandInReferences);}
     auto s=f.sampler();CHECK(sp::weaponsMissing(s,B,{sp::HiggsRifle,sp::HiggsKnife,0}).empty());
     f.bodyIn();CHECK(f.poll()==Progress::Complete);CHECK(f.giveBack()&&f.entries(sp::WeaponTableCount).size()==2);}
    {Fake f;f.worldRifleOnly();f.table(sp::WeaponProjectileTable,{});f.ask();f.arrive();f.poll();CHECK(f.state.standIns.empty()&&f.said("no complete world weapon"));}   // no complete template
    // A weapon parameter that would be incomplete (its projectile missing) is not registered; Higgs then has none.
    {Fake f;f.put<uint64_t>(OA+32,JUNK);f.ask();f.arrive();f.poll();CHECK(!f.has(sp::WeaponTableCount,WRifle)&&f.said("would be incomplete"));}
    // Two files: both linked and requested; one not loaded yet keeps it waiting.
    {Fake f;CHECK(f.ask(0,true)&&f.order()=="slslrr");f.arrive();CHECK(f.poll()==Progress::Waiting&&!f.state.listed&&f.said(Path2));}
    // pool N: written before the unit is made, read back, written back at the unload (Cliff raises pool N; Higgs keeps template pool 1).
    {Fake f(Kind::Cliff);CHECK(f.ask(3));f.arrive();f.poll();CHECK(f.get<uint32_t>(R+mod::game::BtUnitResource::Pool)==3&&f.get<uint32_t>(R+mod::game::BtUnitResource::Entities)==3&&f.get<uint32_t>(U+mod::game::GameActorUnit::ActorCount)==3);
     f.bodyIn();CHECK(f.poll()==Progress::Complete);CHECK(f.giveBack());CHECK(f.get<uint32_t>(R+mod::game::BtUnitResource::Pool)==1&&f.get<uint32_t>(R+mod::game::BtUnitResource::Entities)==1);}
    {Fake f(Kind::Higgs);CHECK(f.ask(3));f.arrive();f.poll();CHECK(f.get<uint32_t>(R+mod::game::BtUnitResource::Pool)==1&&f.get<uint32_t>(R+mod::game::BtUnitResource::Entities)==1&&f.get<uint32_t>(U+mod::game::GameActorUnit::ActorCount)==1&&f.said("kept at pool 1"));
     f.bodyIn();CHECK(f.poll()==Progress::Complete);CHECK(f.giveBack());}
    // The class's id range: the open world's MULE-class units ending at 0x1ff0 leave 16 ids; pool 20 is refused, nothing written.
    for(uint32_t pool:{20u,16u}){Fake f(Kind::Soldier);const uint64_t U2=X+0x19000,R3=X+0x19400;f.zero(U2,0x300);f.put<uint64_t>(U2,B+mod::game::DSMuleGameActorUnit::Vtable);f.object(R3,0x3f10200,0x33);
     f.put<uint64_t>(U2+mod::game::GameActorUnit::Resource,R3);f.put<uint32_t>(U2+mod::game::GameActorUnit::FirstId,0x1fe8);f.put<uint32_t>(U2+mod::game::GameActorUnit::ActorCount,8);f.put<int32_t>(M+mod::game::GameActorManager::UnitCount,1);f.put<uint64_t>(UA,U2);
     CHECK(f.ask(pool));f.arrive();const auto p=f.poll();
     CHECK(pool==20?p==Progress::Refused&&f.said("at most 16 more")&&f.get<uint32_t>(R+mod::game::BtUnitResource::Pool)==8:f.get<uint32_t>(R+mod::game::BtUnitResource::Pool)==16);}
    // A pool the file has at N or more already (128 in the WW2 and Vietnam files, live nk1): kept, nothing written.
    {Fake f(Kind::Cliff);f.put<uint32_t>(R+mod::game::BtUnitResource::Pool,128);CHECK(f.ask(8));f.arrive();f.poll();CHECK(f.state.listed&&f.get<uint32_t>(R+mod::game::BtUnitResource::Pool)==128&&f.said("128 (enough)")&&f.get<uint32_t>(U+mod::game::GameActorUnit::ActorCount)==128);
     f.bodyIn();CHECK(f.poll()==Progress::Complete&&f.giveBack()&&f.get<uint32_t>(R+mod::game::BtUnitResource::Pool)==128);}
    {Fake f(Kind::Cliff);f.pokeWorks=false;CHECK(f.ask(3));f.arrive();CHECK(f.poll()==Progress::Refused&&!f.state.listed&&f.order().find('L')==std::string::npos);}
    // Refusals before any write.
    {Fake f;f.ask();f.calls.clear();CHECK(!f.ask()&&f.calls.empty());}                                          // once
    {Fake f;auto g=f.gate();g.thread=false;auto s=f.sampler();CHECK(!load(s,Kind::Higgs,0,f.files(),g,f.api(),f.state,[](const std::string&){})&&f.calls.empty());}
    {Fake f;f.busy="a keep of the replay's";CHECK(!f.ask()&&f.calls.empty());}
    // A unit of this resource exists: refused once the resource is found, nothing listed.
    {Fake f;f.api().units.list(R);f.calls.clear();CHECK(f.ask());f.arrive();CHECK(f.poll()==Progress::Refused&&f.said("loaded already")&&f.order().find('L')==std::string::npos);}
    // A unit of another object with the resource's UUID (a replay's, a restore's): refused, even when shares says yes.
    {Fake f;f.object(R2,HResVt,0x16);f.put<uint8_t>(R2+mod::game::BtUnitResource::Original,0x42);f.api().units.list(R2);f.calls.clear();CHECK(f.ask());f.arrive();
     auto s=f.sampler();auto g=f.gate();g.shares=[](uint64_t){return true;};
     CHECK(loaded(s,g,f.api(),f.state,[&](const std::string& r){f.rows+=r;})==Progress::Refused&&f.said("loaded already")&&!f.state.shared);}
    // Another load of the mod's listed this very resource (the WW1 tank's and plane_ww1's airplane unit): shared, nothing
    // listed, written or registered here, and never taken away here.
    {Fake f;f.api().units.list(R);f.calls.clear();CHECK(f.ask());f.arrive();f.bodyIn();
     auto s=f.sampler();auto g=f.gate();g.shares=[](uint64_t r){return r==R;};
     CHECK(loaded(s,g,f.api(),f.state,[&](const std::string& r){f.rows+=r;})==Progress::Complete&&f.state.shared&&f.state.resource==R&&f.said("shared"));
     CHECK(f.order().find_first_of("LwG")==std::string::npos);
     CHECK(f.giveBack()&&f.order().find('U')==std::string::npos&&f.get<int32_t>(M+mod::game::GameActorManager::UnitCount)==1);}
    // Several loads at once: who may share, who holds an owner's unit, and the owned actors of one unit resource only.
    {std::array<State,Kinds> l{};auto& tank=l[size_t(Kind::Plane)];tank.active=tank.listed=true;tank.kind=Kind::Plane;tank.resource=R;
     CHECK(sharable(l,Kind::PlaneWW1,R)&&!sharable(l,Kind::Plane,R)&&!sharable(l,Kind::PlaneWW1,R2)&&!sharable(l,Kind::PlaneWW1,0));
     CHECK(sharedBy(l,Kind::Plane).empty());
     auto& p=l[size_t(Kind::PlaneWW1)];p.active=p.listed=p.shared=true;p.kind=Kind::PlaneWW1;p.resource=R;
     CHECK(sharersOf(l,Kind::Plane).size()==1&&sharersOf(l,Kind::Plane)[0]==Kind::PlaneWW1&&sharersOf(l,Kind::PlaneWW1).empty());
     CHECK(sharedBy(l,Kind::Plane).find("plane_ww1")==0&&sharedBy(l,Kind::PlaneWW1).empty()&&!sharable(l,Kind::PlaneWW2,R2));
     std::vector<sp::WarriorOwned> owned(2);owned[0].resource=R;owned[1].resource=R2;auto of=[](const sp::WarriorOwned& o){return o.resource;};
     CHECK(ownedOn(owned,R,of)==1&&ownedOn(owned,0,of)==0);}
    {Fake f;f.linkWrong=true;CHECK(!f.ask()&&f.order()=="slu"&&!f.state.active);}                               // a link to another entry: undone
    {Fake f;f.put<uint8_t>(B+al::StreamLinkFn,0xcc);CHECK(!f.ask()&&f.calls.empty());}                         // a prologue differs
    // After the request: a changed entry, a changed manager word, two resources, a failed listing, a world change.
    {Fake f;f.ask();f.arrive();f.text(LTXT,"levels/worlds/other");CHECK(f.poll()==Progress::Refused&&!f.state.listed);}
    {Fake f;f.ask();f.arrive();f.put<uint64_t>(HANDLE+8,(uint64_t(0xf8)<<52)|(SMO+0x10));CHECK(f.poll()==Progress::Refused&&!f.state.listed);}
    {Fake f;f.object(R2,HResVt,0x16);f.put<uint64_t>(LOCT+0x68,R2);f.ask();f.arrive();CHECK(f.poll()==Progress::Refused&&!f.state.listed&&f.order().find('L')==std::string::npos);}
    {Fake f;f.listWorks=false;f.ask();f.arrive();CHECK(f.poll()==Progress::Refused&&!f.state.listed&&f.entries(sp::WeaponTableCount).size()==1);}
    {Fake f;f.ask();f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete);
     f.put(B+mod::game::GameActorManager::Slot,M+0x10000);CHECK(f.poll()==Progress::Refused&&f.state.stale);
     std::string why;auto s=f.sampler();CHECK(!adoptHiggs(s,f.state,why));
     f.calls.clear();CHECK(f.giveBack()&&f.order().find('U')==std::string::npos&&f.said("old world"));}
    // A stamina code site that differs: no adoption.
    {Fake f;f.ask();f.arrive();f.bodyIn();f.poll();f.put<uint8_t>(B+0x2b7e470,0xcc);std::string why;auto s=f.sampler();CHECK(!adoptHiggs(s,f.state,why)&&why.find("differs")!=std::string::npos);}
    // Soldiers: the known resource, the config's Ww1Rifle registered, the reinforcement limit raised only when lower.
    {Fake f(Kind::Soldier);CHECK(f.ask(12));f.arrive();f.poll();
     CHECK(f.state.listed&&f.state.config==SCFG&&f.has(sp::WeaponTableCount,WRifle)&&!f.has(sp::WeaponTableCount,WKnife)&&f.get<int32_t>(R+sp::ResourceReinforceMax)==12&&f.get<uint32_t>(R+mod::game::BtUnitResource::Pool)==12);
     f.bodyIn();CHECK(f.poll()==Progress::Complete);std::string why;auto s=f.sampler();auto k=adoptWarrior(s,f.state,why);
     CHECK(k&&k->streamed&&k->weaponIds==std::vector<uint8_t>{0x40}&&k->zeroAtKeep&&sp::warriorIntact(s,B,*k).empty());
     // warriorrestore and warriordrop leave a streamed unit to humanunload.
     sp::WarriorState w;w.kept=*k;auto api=f.api();f.calls.clear();sp::warriorRestore(s,B,w,api.units,[&](const std::string& r){f.rows+=r;});
     sp::warriorDrop(s,B,w,api.units,[&](const std::string& r){f.rows+=r;});CHECK(f.calls.empty()&&w.kept&&f.said("humanunload gives it back"));
     CHECK(f.giveBack()&&f.get<int32_t>(R+sp::ResourceReinforceMax)==8&&f.get<uint32_t>(R+mod::game::BtUnitResource::Pool)==8);}
    // Cliff: his file's locator with its config found, his unit made; cliffat inserts with that locator, one per free actor,
    // each with a unique setup+0 serial verified absent from S+0x38/S+0x68 (two Cliffs both register in S+0x48 and release cleanly).
    {Fake f(Kind::Cliff);f.ownLocator=true;f.initLocatorSet();CHECK(f.ask(2));f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete&&f.state.locator==LOCT&&f.state.config==CCFG);
     CHECK(f.cliffAt()&&f.cliffAt()&&f.cliffs.owned.size()==2&&f.cliffs.owned[0].serial!=0&&f.cliffs.owned[1].serial!=0&&f.cliffs.owned[0].serial!=f.cliffs.owned[1].serial);
     CHECK(f.get<uint32_t>(A0+mod::bodypool::ActorSerial)==f.cliffs.owned[0].serial&&f.get<uint32_t>(A1+mod::bodypool::ActorSerial)==f.cliffs.owned[1].serial);
     CHECK(!f.cliffAt()&&f.said("fully occupied"));
     CHECK(!f.giveBack());f.busy=std::to_string(f.cliffs.owned.size())+" owned Cliff";CHECK(!f.giveBack());f.busy.clear();
     f.calls.clear();auto s=f.sampler();CHECK(cliffRelease(s,f.cliffs,f.cliffApi(),[](const std::string&){})&&f.cliffs.owned.empty()&&f.order()=="RDRD");CHECK(f.giveBack());}
    // Cliff with missing locator set S: refused honestly before insertion.
    {Fake f(Kind::Cliff);CHECK(f.ask(2));f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete);f.put<uint64_t>(B+mod::bodypool::LocatorSetSlot,0);
     f.calls.clear();CHECK(!f.cliffAt()&&f.calls.empty()&&f.cliffs.owned.empty());}
    // Cliff with file locator (no ownLocator callback): still works with unique serial.
    {Fake f(Kind::Cliff);CHECK(f.ask(2));f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete);
     CHECK(f.cliffAt()&&f.get<uint64_t>(A0+mod::game::GameActor::Locator)==LOCT&&f.cliffs.owned[0].serial!=0);}
    {Fake f(Kind::Cliff);f.ask();f.arrive();f.bodyIn();f.poll();f.put<uint64_t>(LOCT+CliffLocatorConfig,CFG);f.calls.clear();CHECK(!f.cliffAt()&&f.calls.empty());}   // the locator changed
    {Fake f(Kind::Cliff);f.ask();f.arrive();f.bodyIn();f.poll();f.badLocator=true;f.calls.clear();CHECK(!f.cliffAt()&&f.order()=="IR"&&f.cliffs.owned.empty());}   // released at once
    {Fake f(Kind::Cliff);f.ask();f.arrive();f.bodyIn();f.poll();CHECK(f.cliffAt());f.put<uint32_t>(A0+8,0x99);f.calls.clear();auto s=f.sampler();
     cliffRelease(s,f.cliffs,f.cliffApi(),[](const std::string&){});CHECK(f.order().empty()&&f.cliffs.owned.empty());}   // another actor by then: not released
    {Fake f(Kind::Cliff);f.ask();f.arrive();f.bodyIn();f.poll();CHECK(f.cliffAt());CHECK(f.cliffs.world(0x10,M,true));CHECK(f.cliffs.world(0x10,M,true)==false);
     f.put<uint8_t>(A0+mod::game::GameActor::Live,0);CHECK(f.cliffAt()&&f.cliffs.world(0x11,M,true)&&f.cliffs.owned.empty());}
    {Fake f(Kind::Cliff);f.put<uint64_t>(LOCT,B+JunkVt);f.ask();f.arrive();CHECK(f.poll()==Progress::Refused&&f.said("DSCliffGameActorLocator"));}
    // Live mx2: a Cliff 1213 m away, at the file's battle point. With his own locator (a copy of that point at his place)
    // the actor is inserted with it, its actor bookkeeping set, and at the release cleared and given back.
    {Fake f(Kind::Cliff);f.object(Fake::Point,0x3f10200,0x61);const sp::Vec3 far{25,-92.8,86.4};f.write(Fake::Point+BattlePointPlace,far.data(),24);
     f.ask();f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete);f.put<uint64_t>(LOCT+CliffLocatorBattlePoint,Fake::Point);f.ownLocator=true;f.calls.clear();
     CHECK(f.cliffAt()&&f.order()=="CI");const uint64_t L=f.get<uint64_t>(A0+mod::game::GameActor::Locator),P=f.get<uint64_t>(L+CliffLocatorBattlePoint);
     CHECK(L&&L!=LOCT&&f.cliffs.owned.at(0).locator==L&&P&&P!=Fake::Point&&f.get<double>(P+BattlePointPlace)==1&&f.get<double>(P+BattlePointPlace+16)==3);
     CHECK(f.get<uint32_t>(L+sp::LocatorActorId)==((23u<<13)|7)&&f.get<uint8_t>(L+sp::LocatorLive)==1&&f.said("his own locator"));
     f.calls.clear();auto s=f.sampler();CHECK(cliffRelease(s,f.cliffs,f.cliffApi(),[](const std::string&){})&&f.order()=="RD"&&f.get<uint32_t>(L+sp::LocatorActorId)==mod::game::GameActor::NoActor);}
    // Live mx4: his release erases his rows of the game's locator set (*(image+0x7bf29b8)) unchecked. In the set as a
    // located actor without his locator's UUID he is not released (still owned); another locator in his slot (another
    // Cliff with the same id) is never released: he is forgotten and his own locator given back.
    for(int c=0;c<2;++c){Fake f(Kind::Cliff);f.ask();f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete);f.ownLocator=true;CHECK(f.cliffAt());
     namespace bp=mod::bodypool;const uint64_t rows=PP+0x180;   // inside the zeroed set, clear of its player-parameter fields
     if(c==0){const uint32_t id=f.get<uint32_t>(A0+8),serial=f.get<uint32_t>(A0+bp::ActorSerial);
         f.put<uint64_t>(PP+bp::SetActors,rows);f.put<uint32_t>(PP+bp::SetActors+bp::TableCapacity,1);f.put<uint32_t>(rows,0x80000001);
         f.put<uint64_t>(rows+8,(uint64_t(id&0x1fe000)<<19)|serial);f.put<uint32_t>(rows+0x10,bp::SetKindLocated);
         f.put<uint64_t>(PP+bp::SetSerials,rows+0x20);f.put<uint32_t>(PP+bp::SetSerials+bp::TableCapacity,1);f.put<uint32_t>(rows+0x20,0x80000002);f.put<uint32_t>(rows+0x28,serial);}
     else f.put<uint64_t>(A0+mod::game::GameActor::Locator,LOCT);
     f.calls.clear();std::string said;auto s=f.sampler();const bool all=cliffRelease(s,f.cliffs,f.cliffApi(),[&](const std::string& r){said+=r;});
     if(c==0)CHECK(!all&&f.order().empty()&&f.cliffs.owned.size()==1&&said.find("ObjectUUID is not in the game's locator set")!=std::string::npos);
     else CHECK(all&&f.order()=="D"&&f.cliffs.owned.empty()&&said.find("forgotten")!=std::string::npos);}
    // A locator whose battle point is not at his place: given back, no Cliff.
    {Fake f(Kind::Cliff);f.object(Fake::Point,0x3f10200,0x61);f.ask();f.arrive();f.bodyIn();f.poll();f.put<uint64_t>(LOCT+CliffLocatorBattlePoint,Fake::Point);
     f.ownLocator=true;f.badPoint=true;f.calls.clear();CHECK(!f.cliffAt()&&f.order()=="CD"&&f.cliffs.owned.empty()&&f.said("battle point"));}
    // Live mx2's crash: a Cliff made 700 ms after one was released in the same unit. The body that one had is destroyed
    // first; while it is still pending nothing is inserted (coming).
    {Fake f(Kind::Cliff);f.ask();f.arrive();f.bodyIn();f.poll();CHECK(f.cliffAt());auto s=f.sampler();CHECK(cliffRelease(s,f.cliffs,f.cliffApi(),[](const std::string&){}));
     f.bodyBack(true);f.calls.clear();CHECK(!f.cliffAt()&&f.calls.empty()&&f.said("coming"));
     f.put<int32_t>(U+mod::bodypool::UnitPendingCount,0);f.calls.clear();CHECK(f.cliffAt()&&f.order()=="BI"&&f.get<int32_t>(U+mod::bodypool::UnitBodyCount)==0);}
    // The WW1 machines take the same rule.
    {Fake f(Kind::Plane);f.ask();f.arrive();CHECK(f.poll()==Progress::Complete);f.bodyBack(true);f.calls.clear();CHECK(f.at(1)==0&&f.said("coming"));
     f.put<int32_t>(U+mod::bodypool::UnitPendingCount,0);f.calls.clear();CHECK(f.at(1)==1&&f.order().rfind("BI",0)==0);}
    // Live cl1: his locator five collections down in the WW1 area file; with a second one beside it, the named UUID wins.
    {Fake f(Kind::Cliff);const uint64_t C0=X+0x12000,L2=X+0x13000;
     for(int i=0;i<5;++i){const uint64_t c=C0+0x200*uint64_t(i);f.zero(c,0x80);f.put(c,B+al::CollectionClass);f.put<int32_t>(c+al::CollectionCount,1);f.put<uint64_t>(c+al::CollectionArray,c+0x60);
         f.put<uint64_t>(c+0x60,i<4?c+0x200:L2);}
     f.object(L2,CLocVt,0x6b);const Uuid named{{0x6b,0x16,0x62,0x84,0x4e,0xd1,0x4d,0x72,0x8e,0x8f,0x7a,0x13,0x11,0xc8,0x40,0xe7}};f.write(L2+8,named.data(),16);f.put<uint64_t>(L2+CliffLocatorConfig,CCFG);
     f.put<int32_t>(COLL+al::CollectionCount,6);f.put<uint64_t>(OA+40,C0);
     CHECK(f.ask());f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete&&f.state.locator==L2&&f.state.config==CCFG);}
    // Machines on the ground under each one's own point of the ring (a slope here), not the asked height.
    {Fake f(Kind::Gun);f.groundFn=[](double x,double y,double){return std::optional<double>(10+x-y);};CHECK(f.ask());f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete);
     CHECK(f.at(2)==2);for(uint64_t a:{A0,A1}){const double x=f.get<double>(a+mod::game::GameActor::Place),y=f.get<double>(a+mod::game::GameActor::Place+8),z=f.get<double>(a+mod::game::GameActor::Place+16);CHECK(std::abs(z-(10+x-y))<1e-9&&z!=70);}}
    // WW1 fixed guns: each actor with a locator of its own (made, the unit resource at +0xb8, its actor bookkeeping set),
    // unique setup+0 serial, inserted and put at the point; released with its locator's bookkeeping cleared and the locator given back.
    {Fake f(Kind::Gun);CHECK(f.ask());f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete);
     CHECK(f.at(3)==2&&f.actors.owned.size()==2&&f.said("fully occupied")&&f.get<double>(A0+mod::game::GameActor::Place)==56&&f.get<double>(A1+mod::game::GameActor::Place+16)==70);
     CHECK(f.actors.owned[0].serial!=0&&f.actors.owned[1].serial!=0&&f.actors.owned[0].serial!=f.actors.owned[1].serial);
     CHECK(f.get<uint32_t>(A0+mod::bodypool::ActorSerial)==f.actors.owned[0].serial&&f.get<uint32_t>(A1+mod::bodypool::ActorSerial)==f.actors.owned[1].serial);
     CHECK(f.get<uint64_t>(A0+mod::game::GameActor::Locator)==GL&&f.get<uint32_t>(GL+sp::LocatorActorId)==f.get<uint32_t>(A0+8)&&f.get<uint8_t>(GL+sp::LocatorLive)==1&&f.destroyed==0);
     CHECK(!f.giveBack());auto s=f.sampler();f.calls.clear();CHECK(actorsRelease(s,std::nullopt,f.actors,f.actorApi(),[](const std::string&){})&&f.actors.owned.empty()&&f.destroyed==2);
     CHECK(f.get<uint8_t>(GL+sp::LocatorLive)==0);CHECK(f.giveBack());}
    // Machine with missing locator set S: refused honestly before insertion.
    {Fake f(Kind::Gun);CHECK(f.ask());f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete);f.put<uint64_t>(B+mod::bodypool::LocatorSetSlot,0);
     f.calls.clear();CHECK(f.at(1)==0&&f.calls.empty()&&f.actors.owned.empty());}
    {Fake f(Kind::Gun);f.ask();f.arrive();f.bodyIn();f.poll();f.badGunLocator=true;f.calls.clear();CHECK(!f.at(1)&&f.order()=="GD"&&f.actors.owned.empty());}   // OriginalUUID not its own
    {Fake f(Kind::Launcher);f.put<uint64_t>(LOCT,B+JunkVt);f.ask();f.arrive();CHECK(f.poll()==Progress::Refused&&f.said("no launcher locator"));}
    // Launcher locators by shell (live cl2: mortar and poison gas locators in the launcher scene's objects file).
    {Fake f(Kind::Launcher);const uint64_t L3=X+0x17000,SM=X+0x17400,SG=X+0x17800;f.object(SM,JunkVt,0);f.object(SG,JunkVt,0);
     const Uuid mortar=shellUuid(Shell::Mortar),gas=shellUuid(Shell::Gas);f.write(SM+8,mortar.data(),16);f.write(SG+8,gas.data(),16);
     f.put<uint64_t>(LOCT+HiggsLocatorConfig,SM);f.object(L3,0x3f10100,0x3c);f.put<uint64_t>(L3+HiggsLocatorConfig,SG);
     f.put<int32_t>(COLL+al::CollectionCount,6);f.put<uint64_t>(OA+40,L3);CHECK(f.ask());f.arrive();CHECK(f.poll()==Progress::Complete&&f.state.locators.size()==2);
     CHECK(f.at(1,Shell::Gas)==1&&f.get<uint64_t>(A0+mod::game::GameActor::Locator)==L3);CHECK(f.at(1,Shell::Mortar)==1&&f.get<uint64_t>(A1+mod::game::GameActor::Locator)==LOCT);}
    {Fake f(Kind::Launcher);f.ask();f.arrive();f.poll();f.calls.clear();CHECK(!f.at(1,Shell::Gas)&&f.calls.empty()&&f.said("poison gas"));}
    CHECK(knownFiles(Kind::Launcher).size()==2&&knownFiles(Kind::Plane).size()==2&&knownFiles(Kind::Plane)[1].location.find("tank_acting_02")!=std::string::npos);
    {auto c=parse("humanat launcher 3 1 2 3 45 gas run","run");CHECK(c&&c->shell==Shell::Gas&&c->yaw==45);c=parse("humanat launcher 3 1 2 3 mortar run","run");CHECK(c&&c->shell==Shell::Mortar);}
    // A launcher with no locator: the files' Scene objects are listed with their objects files (the read for launcher_b, WW2, Vietnam).
    {Fake f(Kind::LauncherB);const uint64_t SC=X+0x18000,H2=X+0x18800,E2=X+0x18900;f.zero(SC,0x400);f.put(SC,B+al::SceneClass);f.put<uint8_t>(SC+8,0x5c);
     f.put<uint64_t>(SC+al::SceneObjects,H2);f.zero(H2,16);f.put<uint64_t>(H2,E2);f.zero(E2,0x30);f.put<uint64_t>(E2,LTXT2);f.put<uint8_t>(E2+0x10,0x77);
     f.put<uint64_t>(LOCT,B+JunkVt);f.put<int32_t>(COLL+al::CollectionCount,6);f.put<uint64_t>(OA+40,SC);f.kind=Kind::LauncherB;auto s=f.sampler();
     CHECK(load(s,Kind::LauncherB,0,f.files(),f.gate(),f.api(),f.state,[&](const std::string& r){f.rows+=r;}));f.arrive();
     CHECK(f.poll()==Progress::Refused&&f.said("objects file: \"levels/worlds/test/human_weapons\" 77")&&f.said("1 scene(s) among the files' objects"));}
    CHECK(kindNamed("plane")==Kind::Plane&&std::string(name(Kind::Plane))=="tank"&&kindNamed("launcher_vn")==Kind::LauncherVN&&knownFiles(Kind::PlaneWW2).size()==2);
    // Scenes' objects files (live sc1) come after the area file: their locator templates are what the kind places.
    CHECK(knownFiles(Kind::LauncherWW2).size()==1&&knownFiles(Kind::Higgs).size()==2&&knownFiles(Kind::Higgs)[1].location=="levels/worlds/_l600_beach01/leveldata/area"&&knownFiles(Kind::Higgs)[1].uuid[0]==0x62);
    CHECK(knownFiles(Kind::LauncherB).size()==3&&knownFiles(Kind::LauncherB)[1].location.find("scn_00320_launcher_acting_00_objects")!=std::string::npos&&knownFiles(Kind::LauncherB)[1].uuid[0]==0xfa);
    CHECK(knownFiles(Kind::PlaneVN).size()==3&&knownFiles(Kind::PlaneWW1).size()==4);
    // Two launcher units in the file (live sk6): each kind takes its own by UUID; without one the choice is refused.
    for(Kind k:{Kind::Launcher,Kind::LauncherB}){Fake f(Kind::Launcher);f.object(R2,0x3f10000,0x16);f.put<uint64_t>(R2+mod::game::BtUnitResource::Body,BH);f.put<uint32_t>(R2+mod::game::BtUnitResource::Pool,2);
     const Uuid a{{0x16,0x51,0x00,0xa4,0xdc,0x53,0x46,0x90,0xb0,0x49,0xdb,0x8d,0xb8,0x60,0x7e,0xd4}},b{{0x85,0xea,0xe7,0xa1,0x2f,0xf0,0x47,0x5e,0xa5,0xc7,0xbb,0x98,0x70,0x79,0x01,0x77}};
     f.write(R+mod::game::BtUnitResource::Original,a.data(),16);f.write(R2+mod::game::BtUnitResource::Original,b.data(),16);f.put<uint64_t>(LOCT+0x68,R2);f.kind=k;
     auto s=f.sampler();CHECK(load(s,k,0,f.files(),f.gate(),f.api(),f.state,[&](const std::string& r){f.rows+=r;}));f.arrive();f.poll();
     CHECK(f.state.listed&&f.state.resource==(k==Kind::Launcher?R:R2));}
    {Fake f(Kind::Launcher);f.object(R2,0x3f10000,0x16);f.put<uint64_t>(LOCT+0x68,R2);f.ask();f.arrive();CHECK(f.poll()==Progress::Refused&&f.said("2 launcher unit resources"));}
    // launcher_ww2 names two UUIDs: the first the files hold wins (85eae7a1, the battle's live one), then ee4d2c83.
    for(bool both:{true,false}){Fake f(Kind::LauncherWW2);f.object(R2,0x3f10000,0x16);f.put<uint64_t>(R2+mod::game::BtUnitResource::Body,BH);f.put<uint32_t>(R2+mod::game::BtUnitResource::Pool,2);
     const Uuid e{{0xee,0x4d,0x2c,0x83,0x54,0x55,0x40,0x72,0x89,0xf0,0xc3,0xfb,0xf2,0x62,0x76,0xc9}},b{{0x85,0xea,0xe7,0xa1,0x2f,0xf0,0x47,0x5e,0xa5,0xc7,0xbb,0x98,0x70,0x79,0x01,0x77}},o{{0xa8,0xa1,0x19,0x07}};
     f.write(R+mod::game::BtUnitResource::Original,both?b.data():o.data(),16);f.write(R2+mod::game::BtUnitResource::Original,e.data(),16);f.put<uint64_t>(LOCT+0x68,R2);
     CHECK(f.ask());f.arrive();f.poll();CHECK(f.state.listed&&f.state.resource==(both?R:R2));}
    {Fake f(Kind::Plane);f.put<uint64_t>(LOCT,B+JunkVt);f.ask();f.arrive();CHECK(f.poll()==Progress::Refused&&f.said("EntityResource"));}   // an airplane needs its locator
    // Shell launchers and airplanes have no body data of their own (the empty entry): complete without one.
    {Fake f(Kind::Plane);f.ask();f.arrive();CHECK(f.poll()==Progress::Complete&&f.state.locator==LOCT&&f.at(1)==1&&f.get<uint64_t>(A0+mod::game::GameActor::Locator)==LOCT);}
    {Fake f(Kind::Plane);f.put<uint64_t>(BE,LTXT);f.ask();f.arrive();CHECK(f.poll()==Progress::Waiting);}   // a body Location named: waited for
    {Fake f(Kind::Plane);f.ask();f.arrive();f.poll();f.put<uint64_t>(LOCT,B+JunkVt);f.calls.clear();CHECK(!f.at(1)&&f.calls.empty()&&f.said("not one of its class"));}   // the file's locator changed
    {Fake f(Kind::Gun);f.ask();f.arrive();f.bodyIn();f.poll();f.badLocator=true;f.placeSticks=false;CHECK(!f.at(1)&&f.actors.owned.empty()&&f.said("released"));}   // the place did not read back
    {Fake f(Kind::Gun);f.ask();f.arrive();f.bodyIn();f.poll();f.badId=true;CHECK(!f.at(1)&&f.actors.owned.empty()&&f.said("released at once"));}   // another id
    {Fake f(Kind::Gun);f.ask();f.arrive();f.bodyIn();f.poll();CHECK(f.at(1)==1);f.put<uint32_t>(A0+8,0x99);f.calls.clear();auto s=f.sampler();
     actorsRelease(s,Kind::Gun,f.actors,f.actorApi(),[](const std::string&){});CHECK(f.order().empty()&&f.actors.owned.empty());}
    // A machine in the game's locator set as a located actor whose serial row is missing: not released (live mx4's erase).
    {Fake f(Kind::Gun);f.ask();f.arrive();f.bodyIn();f.poll();CHECK(f.at(1)==1);namespace bp=mod::bodypool;const uint64_t rows=PP+0x180;
     f.put<uint64_t>(PP+bp::SetActors,rows);f.put<uint32_t>(PP+bp::SetActors+bp::TableCapacity,1);f.put<uint32_t>(rows,0x80000001);
     f.put<uint64_t>(rows+8,(uint64_t(f.get<uint32_t>(A0+8)&0x1fe000)<<19)|f.get<uint32_t>(A0+bp::ActorSerial));f.put<uint32_t>(rows+0x10,bp::SetKindLocated);
     f.calls.clear();std::string said;auto s=f.sampler();CHECK(!actorsRelease(s,Kind::Gun,f.actors,f.actorApi(),[&](const std::string& r){said+=r;}));
     CHECK(f.order().empty()&&f.actors.owned.size()==1&&said.find("serial")!=std::string::npos);}
    {Fake f(Kind::Gun);f.ask();f.arrive();f.bodyIn();f.poll();CHECK(f.at(1)==1);CHECK(f.actors.world(0x10,M,true)&&f.actors.owned.empty());}
    // A gun whose weapon names no parameter: refused before the insertion (crash sk4); its weapon from the file is registered.
    {Fake f(Kind::Gun);CHECK(f.ask());f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete&&f.has(sp::WeaponTableCount,WRifle));
     f.table(sp::WeaponTableCount,{WNone});f.calls.clear();CHECK(!f.at(1)&&f.calls.empty()&&f.said("would fault"));}
    {Fake f(Kind::Cliff);CHECK(f.ask());f.arrive();f.bodyIn();CHECK(f.poll()==Progress::Complete);f.table(sp::WeaponTableCount,{WNone,WRifle});f.calls.clear();
     CHECK(!f.cliffAt()&&f.calls.empty()&&f.said("would fault"));}
    // The open world's own guns: a resident unit told apart by its body Location, taken as it is (nothing streamed).
    {Fake f(Kind::Gun);f.api().units.list(R);f.text(GTXT,"ds/entities/weapons/demens_fixed_gun_game_actor");f.bodyIn();f.calls.clear();
     f.table(sp::WeaponTableCount,{WNone,WRifle});f.table(sp::WeaponProjectileTable,{WProj});
     auto s=f.sampler();CHECK(load(s,Kind::GunDemens,0,{},f.gate(),f.api(),f.state,[&](const std::string& r){f.rows+=r;}));
     CHECK(f.state.resident&&f.state.complete&&f.calls.empty()&&f.said("taken as it is"));f.state.kind=Kind::GunDemens;CHECK(f.at(1)==1);}
    {Fake f(Kind::Gun);f.api().units.list(R);f.text(GTXT,"ds/entities/weapons/demens_fixed_gun_game_actor");f.bodyIn();
     auto s=f.sampler();CHECK(!load(s,Kind::GunRubber,0,{},f.gate(),f.api(),f.state,[&](const std::string& r){f.rows+=r;})&&f.said("no gun_rubber unit is in the world"));}
    {Fake f(Kind::Gun);f.api().units.list(R);f.text(GTXT,"ds/entities/weapons/demens_fixed_gun_game_actor");f.bodyIn();   // gun_ww1 is not a resident demens gun
     auto s=f.sampler();load(s,Kind::Gun,0,{},f.gate(),f.api(),f.state,[&](const std::string& r){f.rows+=r;});CHECK(!f.said("loaded already")&&!f.state.resident);}
    // The kinds table: WW2 and Vietnam from the live census, warriors_afg from the WW2 file, the friendly MULEs area02's.
    {CHECK(kinds().size()==Kinds&&kindNamed("soldier_vn")==Kind::SoldierVN&&family(Kind::CliffWW2)==Family::Cliff&&!knownFiles(Kind::SoldierWW2).empty());
     CHECK(knownFiles(Kind::SoldierAFG)[0].location==knownFiles(Kind::SoldierWW2)[0].location&&knownFiles(Kind::SoldierVN)[0].uuid[0]==0x1d&&knownFiles(Kind::MuleFriendly)[0].uuid[0]==0xf6);
     CHECK(unknownWhy(Kind::CliffVN).empty()&&info(Kind::MuleFriendly).openWorld&&!info(Kind::SoldierWW2).openWorld&&std::string(info(Kind::SoldierAFG).body)=="warriors_afg_game_actor");
     CHECK(parse("humanload cliff_ww2 levels/worlds/_l510_warrior02/leveldata/area 0102030405060708090a0b0c0d0e0f10 run","run")->kind==Kind::CliffWW2);
     auto c=parse("humanat launcher 12 1 2 3 45 run","run");CHECK(c&&c->verb==Verb::At&&c->count==12&&c->yaw==45&&c->kind==Kind::Launcher);
     CHECK(!parse("humanat soldier 1 1 2 3 run","run")&&!parse("humanat gun 0 1 2 3 run","run")&&!parse("humanat gun 65 1 2 3 run","run")&&parse("humanrelease run","run")&&parse("humanrelease plane run","run"));}
    // Units chosen by their body's Location (the WW2 file holds warriors_ww2 and warriors_afg MULE units).
    {const uint64_t R3=X+0x11000,BH3=X+0x11400,BE3=X+0x11500,T1=X+0x11600,T2=X+0x11700;
     auto two=[&](Fake& f,const char* first,const char* second,uint8_t type3,uint32_t pool3){
         f.text(T1,first);f.put<uint64_t>(BE,T1);f.text(T2,second);
         f.object(R3,MResVt,0x31);f.put<uint8_t>(R3+MuleTypeOffset,type3);f.put<uint32_t>(R3+mod::game::BtUnitResource::Pool,pool3);f.put<uint64_t>(R3+sp::MuleConfig,SCFG);
         f.put<uint64_t>(R3+mod::game::BtUnitResource::Body,BH3);f.zero(BH3,16);f.put<uint64_t>(BH3,BE3);f.zero(BE3,0x30);f.put<uint64_t>(BE3,T2);
         f.put<int32_t>(COLL+al::CollectionCount,6);f.put<uint64_t>(OA+40,R3);};
     {Fake f(Kind::SoldierWW2);two(f,"ds/entities/npc/mule/warriors_ww2_game_actor","ds/entities/npc/mule/warriors_afg_game_actor",4,4);
      CHECK(f.ask(4));f.arrive();f.poll();CHECK(f.state.listed&&f.state.resource==R);f.bodyIn();CHECK(f.poll()==Progress::Complete&&f.said("MuleType 4, body \"ds/entities/npc/mule/warriors_ww2_game_actor\""));}   // the afg unit (smaller pool) is not the WW2 one
     {Fake f(Kind::SoldierWW2);two(f,"ds/entities/npc/mule/warriors_ww2_game_actor","ds/entities/npc/mule/warriors_ww2_game_actor",2,128);
      CHECK(f.ask(4));f.arrive();f.poll();CHECK(f.state.resource==R&&f.said("several units with the body")&&f.said("MuleType 2 pool 128"));}   // two with its body: MuleType 4 first
     {Fake f(Kind::Soldier);two(f,"ds/entities/npc/mule/warriors_ww1_game_actor","ds/entities/npc/mule/warriors_afg_game_actor",4,4);
      CHECK(f.ask(4));f.arrive();f.poll();CHECK(f.state.resource==R);}}   // WW1: MuleType 4, never a body-chosen kind's unit
    // An open-world kind's unit in the world already: taken as resident, nothing streamed or written; two are ambiguous.
    {const uint64_t T1=X+0x11600,U2=X+0x11800;
     auto world=[&](Fake& f,int units){f.text(T1,"ds/entities/npc/mule/friendly_mule_game_actor");f.put<uint64_t>(BE,T1);f.bodyIn();
         for(int i=0;i<units;++i){const uint64_t u=i?U2:U;f.zero(u,0x300);f.put<uint64_t>(u,B+mod::game::DSMuleGameActorUnit::Vtable);f.put<uint64_t>(u+mod::game::GameActorUnit::Resource,R);f.put<uint32_t>(u+mod::game::GameActorUnit::ActorCount,48);f.put<uint64_t>(UA+8*uint64_t(i),u);}
         f.put<int32_t>(M+mod::game::GameActorManager::UnitCount,units);};
     {Fake f(Kind::MuleFriendly);world(f,1);CHECK(f.ask(6)&&f.state.resident&&f.state.complete&&f.state.resource==R&&f.state.config==SCFG&&f.calls.empty()&&f.said("resident"));
      CHECK(f.poll()==Progress::Complete);std::string why;auto s=f.sampler();CHECK(adoptWarrior(s,f.state,why).has_value());
      f.calls.clear();CHECK(f.giveBack()&&f.calls.empty()&&!f.state.active);}
     {Fake f(Kind::MuleFriendly);world(f,2);CHECK(!f.ask(6)&&f.said("ambiguous")&&f.calls.empty());}
     {Fake f(Kind::MuleFriendly);world(f,1);CHECK(f.ask(6));f.put(B+mod::game::GameActorManager::Slot,M+0x10000);f.put<int32_t>(M+0x10000+mod::game::GameActorManager::UnitCount,0);CHECK(f.poll()==Progress::Refused&&f.state.stale);}}
    // A unit resource two nested collections down (a level's area file): found.
    {Fake f(Kind::Soldier);f.put<uint64_t>(LOCT+0x60,0);f.put<int32_t>(COLL+al::CollectionCount,6);f.put<uint64_t>(OA+40,NEST1);
     for(uint64_t n:{NEST1,NEST2}){f.zero(n,0x80);f.put(n,B+al::CollectionClass);f.put<int32_t>(n+al::CollectionCount,1);f.put<uint64_t>(n+al::CollectionArray,n+0x60);}
     f.put<uint64_t>(NEST1+0x60,NEST2);f.put<uint64_t>(NEST2+0x60,R);CHECK(f.ask());f.arrive();CHECK(f.poll()==Progress::Waiting&&f.state.listed&&f.state.resource==R&&f.said("objects by class"));}
    // An airplane found: the loaded files are not walked for the log (it held the game up); `humanscene plane` tells of its entity.
    {Fake f(Kind::PlaneWW2);const uint64_t E3=X+0xd200,E=X+0xd300;
     f.put<uint64_t>(SMO+al::StreamMap,X+0xd000);f.put<uint32_t>(SMO+al::StreamMapSize,1);f.zero(X+0xd000,al::BucketSize);f.put<uint32_t>(X+0xd000,5);
     f.put<int32_t>(X+0xd000+al::BucketCount,2);f.put<uint64_t>(X+0xd000+al::BucketEntries,X+0xd100);f.put<uint64_t>(X+0xd100,SE);f.put<uint64_t>(X+0xd108,E3);
     f.zero(E3,0x40);f.put<uint64_t>(E3,X+0xd280);f.text(X+0xd280,"ds/entities/warriors_mech/pe_ww2_fighter");f.put<uint64_t>(E3+al::EntryObject,E);f.object(E,JunkVt,0x51);f.put<uint64_t>(LOCT+HiggsLocatorConfig,E);
     CHECK(f.ask());f.arrive();CHECK(f.poll()!=Progress::Refused&&f.state.locator==LOCT&&!f.said("pe_ww2_fighter"));}
    // humanscene plane: the live airplane's locator (beyond the first eight of a large pool) and what it names at +0xb0.
    {Fake f(Kind::Plane);f.put<uint32_t>(R+mod::game::BtUnitResource::Pool,12);f.api().units.list(R);
     for(uint32_t i=0;i<12;++i){const uint64_t a=X+0x16000+0x200*uint64_t(i);f.zero(a,0x200);f.put<uint64_t>(a,B+PlaneActorVtable);f.put<uint64_t>(ACT+8*i,a);f.put<uint64_t>(a+mod::game::GameActor::Unit,U);}
     const uint64_t live=X+0x16000+0x200*10;f.put<uint8_t>(live+mod::game::GameActor::Live,1);f.put<uint64_t>(live+mod::game::GameActor::Locator,LOCT);f.put<uint64_t>(LOCT+HiggsLocatorConfig,JUNK);
     Command c;c.verb=Verb::Scene;c.kind=Kind::Plane;auto s=f.sampler();f.rows.clear();scene(s,c,true,{},[&](const std::string& r){f.rows+=r;});
     CHECK(f.said("airplane actor 10's locator (+0x18)")&&f.said("1 actor locator(s) read (live actors only)"));}
    // The probe: read only; names the file that lists the unit resource's referrer.
    {Fake f;f.ask();f.arrive();f.bodyIn();f.poll();
     f.put<uint64_t>(SMO+al::StreamMap,X+0xd000);f.put<uint32_t>(SMO+al::StreamMapSize,1);f.zero(X+0xd000,al::BucketSize);f.put<uint32_t>(X+0xd000,5);
     f.put<int32_t>(X+0xd000+al::BucketCount,1);f.put<uint64_t>(X+0xd000+al::BucketEntries,X+0xd100);f.put<uint64_t>(X+0xd100,SE);
     const auto before=f.bytes;Command c;c.verb=Verb::Scene;c.kind=Kind::Higgs;auto s=f.sampler();f.rows.clear();
     scene(s,c,true,{},[&](const std::string& r){f.rows+=r;});
     CHECK(f.bytes==before&&f.said("humanload candidate levels/worlds/test/human_resource 61000000000000000000000000000000")&&f.said("objects referencing")&&f.said("weapon parameter 0x3c"));}
    // humanscene ... weapons: an object no collection holds, reached through an array of an entry's object (Higgs's
    // weapon parameters, live cen2: held by no loaded collection or scene).
    {auto c=parse("humanscene higgs weapons run","run");CHECK(c&&c->deep&&c->kind==Kind::Higgs);CHECK(!parse("humanscene higgs deep run","run"));}
    {Fake f;const uint64_t E3=X+0xd200,P1=X+0xd500,P2=X+0xd600,T=X+0xd700,ARR=X+0xd400;
     f.put<uint64_t>(SMO+al::StreamMap,X+0xd000);f.put<uint32_t>(SMO+al::StreamMapSize,1);f.zero(X+0xd000,al::BucketSize);f.put<uint32_t>(X+0xd000,5);
     f.put<int32_t>(X+0xd000+al::BucketCount,2);f.put<uint64_t>(X+0xd000+al::BucketEntries,X+0xd100);f.put<uint64_t>(X+0xd100,SE);f.put<uint64_t>(X+0xd108,E3);
     f.zero(E3,0x40);f.put<uint64_t>(E3,X+0xd280);f.text(X+0xd280,"ds/entities/npc/higgs/higgs_game_actor");f.put<uint64_t>(E3+al::EntryObject,P1);
     for(uint64_t o:{P1,P2,T})f.object(o,JunkVt,0x61);f.zero(P1+0x10,0xf0);f.zero(P2+0x10,0xf0);f.zero(ARR,8);
     f.put<uint64_t>(P1+0x20,1|(uint64_t(1)<<32));f.put<uint64_t>(P1+0x28,ARR);f.put<uint64_t>(ARR,P2);f.put<uint64_t>(P2+0x30,T);
     const auto before=f.bytes;Command c;c.verb=Verb::Scene;c.address=T;c.deep=true;auto s=f.sampler();f.rows.clear();scene(s,c,true,{},[&](const std::string& r){f.rows+=r;});
     CHECK(f.bytes==before&&f.said("reached from entry \"ds/entities/npc/higgs/higgs_game_actor\"")&&f.said("at depth 2"));}
    {   // an actor's initializer slot: the initializer itself, or a one-jump thunk to it (Steam's launcher and airplane
        // reach DSGameActor's through DSPlayerGameActor's thunk; the Xbox build holds it directly); nothing else
        Fake f;auto s=f.sampler();const uint64_t thunk=B+0x2713fc0,other=B+0x2713fd0;
        f.put<uint8_t>(thunk,0xe9);f.put<int32_t>(thunk+1,int32_t(int64_t(ShortInit)-int64_t(0x2713fc0+5)));
        f.put<uint8_t>(other,0xe8);f.put<int32_t>(other+1,int32_t(int64_t(ShortInit)-int64_t(0x2713fd0+5)));
        CHECK(initReaches(s,B+ShortInit,ShortInit)&&initReaches(s,thunk,ShortInit));
        CHECK(!initReaches(s,thunk,GunInit)&&!initReaches(s,other,ShortInit)&&!initReaches(s,0,ShortInit)&&!initReaches(s,B+GunInit,ShortInit));
        f.put<int32_t>(thunk+1,int32_t(int64_t(ShortInit)-int64_t(0x2713fc0+5))+1);CHECK(!initReaches(s,thunk,ShortInit));
    }
}
}
int main(){checks();if(failures)return 1;std::puts("humanload tests passed");}
