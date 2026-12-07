// Fake actor, catcher, gazer, MULE and streaming managers: the unit census and its guards.
// make unitcensus-test (the Makefile runs it and its mutants).
#include "unitcensus.h"
#include "../common/json.h"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::unitcensus;
struct World {
    static constexpr uint64_t B=0x140000000;
    std::map<uint64_t,unsigned char> bytes;
    std::vector<std::pair<uint64_t,uint64_t>> zeros;   // readable all-zero ranges [from, to)
    unsigned reads=0;
    template<class T> void put(uint64_t at,T v){auto p=reinterpret_cast<const unsigned char*>(&v);for(size_t i=0;i<sizeof v;++i)bytes[at+i]=p[i];}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)bytes[at+i]=0;}
    void str(uint64_t at,const std::string& t){for(size_t i=0;i<t.size();++i)bytes[at+i]=uint8_t(t[i]);bytes[at+t.size()]=0;}
    bool read(uint64_t at,void* p,size_t n){++reads;
        for(auto& z:zeros)if(at>=z.first&&at+n<=z.second){memset(p,0,n);return true;}
        for(size_t i=0;i<n;++i){auto b=bytes.find(at+i);if(b==bytes.end())return false;static_cast<unsigned char*>(p)[i]=b->second;}return true;}
    mod::discovery::Sampler sampler(){return {[this](uint64_t a,void* p,size_t n){return read(a,p,n);},B};}
    uint64_t next=B+0x10000000;   // within reach of the getters' rip-relative displacement
    uint64_t alloc(size_t n){const uint64_t a=next;next+=(n+0xff)&~uint64_t(0xff);if(n<=0x1000)zero(a,n);return a;}   // big ones: a zeros range
    // A type object at `at` (absolute) with id/range and a name; a getter in the image returning it; a vtable naming it.
    uint64_t getterAt=B+0x100000;
    uint64_t typeObject(uint64_t at,uint16_t id,uint16_t range,const std::string& name){
        zero(at,0x48);put(at+mod::game::RTTI::TypeId,id);put(at+mod::game::RTTI::TypeRange,range);const uint64_t n=alloc(name.size()+1);str(n,name);put(at+mod::game::RTTI::TypeName,n);return at;}
    uint64_t vtableFor(uint64_t type,bool lea=true){
        const uint64_t fn=getterAt;getterAt+=0x10;
        const unsigned char code[8]={0x48,uint8_t(lea?0x8d:0x8b),0x05,0,0,0,0,0xc3};for(int i=0;i<8;++i)bytes[fn+i]=code[i];
        put(fn+3,int32_t(int64_t(type)-int64_t(fn+7)));
        const uint64_t vt=alloc(0x40);put(vt,fn);return vt;}
    uint64_t M=0,UA=0,C=0;uint32_t units=0;
    World(){
        // Family bases (ids given at start-up): GameActorUnit 1..+200; catcher 10+3, jellyfish 20, gazer 30, mule 40+5.
        typeObject(B+mod::game::GameActorUnit::Descriptor,1,200,"GameActorUnit");
        for(const auto& f:families()){uint16_t id=uint16_t(60+2*unsigned(f.family)),range=0;
            if(f.family==Family::Catcher){id=10;range=3;}else if(f.family==Family::Jellyfish)id=20;else if(f.family==Family::Gazer)id=30;else if(f.family==Family::Mule){id=40;range=5;}
            typeObject(B+f.type,id,range,std::string("DS")+f.name+"GameActorUnit");}
        M=alloc(0x450);put(B+mod::game::GameActorManager::Slot,M);UA=alloc(8*64);put(M+mod::game::GameActorManager::Units,UA);
        C=alloc(0x320);put(B+mod::game::DSCatcherManager::Slot,C);put(C+mod::game::DSCatcherManager::Records,alloc(mod::game::CatcherRecord::Stride*4));put(C+mod::game::DSCatcherManager::Territories,alloc(8*8));
        const uint64_t G=alloc(0x340);put(B+mod::game::GazerManager::Slot,G);put(G+mod::game::GazerManager::Timefall,uint8_t(1));put(G+mod::game::GazerManager::AreaCount,int32_t(25));put(G+mod::game::GazerManager::Active,int32_t(1));
        const uint64_t ML=alloc(0xe0);put(B+mod::game::MuleManager::Slot,ML);put(ML+MuleCamps,int32_t(9));
        zero(B+ReinforceIds,16);
    }
    // A unit of `type` (absolute type object), pool `pool`, `live` live actors of which `realized` at LOD 2.
    uint64_t unit(uint64_t vtable,uint32_t pool,uint32_t live,uint32_t realized,uint8_t rtype,uint64_t resourceVtable=0){
        const uint64_t U=alloc(0x260),R=alloc(0x90),A=alloc(8*pool+8);
        put(U,vtable);put(U+mod::game::GameActorUnit::FirstId,uint32_t(100*units));put(U+mod::game::GameActorUnit::ActorCount,pool);put(U+mod::game::GameActorUnit::Actors,A);put(U+mod::game::GameActorUnit::Resource,R);put(U+UnitExtra,uint32_t(2));
        if(resourceVtable){put(R,resourceVtable);}
        put(R+ResPool,pool);put(R+ResEntities,uint32_t(1));put(R+ResType,rtype);put(R+ResReinforceMax,int32_t(-1));
        for(int i=0;i<16;++i){bytes[R+ResUuid+i]=uint8_t(0x80+i+16*units);bytes[R+ResObjectUuid+i]=uint8_t(i+16*units);}
        const uint64_t h=alloc(16);put(R+ResBody,h);   // body stream handle: no entry (no link)
        for(uint32_t k=0;k<pool;++k){const uint64_t a=alloc(0x380);put(A+8*k,a);put(a+mod::game::GameActor::Id,uint32_t((1u<<13)|(100*units+k)));
            if(k<live){put(a+mod::game::GameActor::Live,uint8_t(1));}
            if(k<realized){put(a+mod::game::GameActor::Lod,uint32_t(2));}
            put(a+ActorCamp,uint32_t(0x1fffff));}
        put(UA+8*units,U);put(M+mod::game::GameActorManager::UnitCount,int32_t(++units));return U;}
    uint64_t resourceOf(uint64_t U){uint64_t r=0;read(U+mod::game::GameActorUnit::Resource,&r,8);return r;}
    uint64_t actor(uint64_t U,uint32_t k){uint64_t a=0,arr=0;read(U+mod::game::GameActorUnit::Actors,&arr,8);read(arr+8*k,&a,8);return a;}
};
static Census census(World& w,bool locations=true){auto s=w.sampler();return read(s,locations);}
static std::string all(const std::vector<std::string>& v){std::string o;for(auto& l:v)o+=l;return o;}
int main(){
    try{
        // Parsing: the stamp last, each option once, bounded numbers.
        REQUIRE(parse("unitcensus run42","run42")&&!parse("unitcensus","run42")&&!parse("unitcensus run41","run42")&&!parse("unitcensus run42",""));
        {auto c=parse("unitcensus json noloc lines=5 muletype=2 Demens run42","run42");
            REQUIRE(c&&c->json&&!c->locations&&c->lines==5&&c->muleType==2&&c->match=="demens");}
        REQUIRE(!parse("unitcensus lines=0 run42","run42")&&!parse("unitcensus lines=99999 run42","run42")&&!parse("unitcensus lines=x run42","run42"));
        REQUIRE(!parse("unitcensus muletype=5 run42","run42")&&!parse("unitcensus catcher=9 run42","run42")&&!parse("unitcensus a b run42","run42"));
        REQUIRE(!parse("unitcensus json json run42","run42")&&parse("unitcensus catcher=4 run42","run42")->catcherType==4);
        // Gate: lab, game thread, settled world.
        REQUIRE(!refusal({false,true,true}).empty()&&!refusal({true,false,true}).empty()&&!refusal({true,true,false}).empty()&&refusal({true,true,true}).empty());
        {   // No actor manager, or an absurd unit count: refused, nothing listed.
            World w;w.put(World::B+mod::game::GameActorManager::Slot,uint64_t(0));auto c=census(w);REQUIRE(!c.known);REQUIRE(all(text(c,{})).find("UNITCENSUS refused: no actor manager")!=std::string::npos);
            World x;x.put(x.M+mod::game::GameActorManager::UnitCount,int32_t(MaxUnits+1));const uint64_t big=x.alloc(8*size_t(MaxUnits+1));x.put(x.M+mod::game::GameActorManager::Units,big);x.zeros.push_back({big,big+8*uint64_t(MaxUnits+1)});
            REQUIRE(!census(x).known);
        }
        World w;
        // A MULE-family unit of a derived class (id 42 within mule 40+5), Demens, pool 3, 2 live, 1 realized, one in a camp.
        const uint64_t demensType=w.typeObject(w.alloc(0x48),42,0,"DSMuleDerivedGameActorUnit");
        const uint64_t resType=w.typeObject(w.alloc(0x48),150,0,"DSMuleGameActorUnitResource");
        const uint64_t mule=w.unit(w.vtableFor(demensType),3,2,1,2,w.vtableFor(resType));
        w.put(w.actor(mule,0)+ActorCamp,uint32_t((5u<<13)|7));
        // A ghost catcher (type 4) of the catcher base class, pool 1, 1 live; a jellyfish unit, pool 400, none live.
        const uint64_t ghost=w.unit(w.vtableFor(World::B+0x4c00950),1,1,0,4);
        const uint64_t jelly=w.unit(w.vtableFor(World::B+0x4bfa4e0),400,0,0,0);
        // A unit whose vtable[0] is no getter (mov, not lea) but would point at a named type object.
        const uint64_t odd=w.unit(w.vtableFor(w.typeObject(w.alloc(0x48),40,0,"Fake"),false),1,0,0,0,0);(void)odd;
        // A unit with a pool beyond the bound: its actors are not read.
        const uint64_t huge=w.unit(w.vtableFor(World::B+0x4bf05b0),1,0,0,0);
        {const uint64_t arr=w.alloc(8*size_t(MaxPool+1));w.put(huge+mod::game::GameActorUnit::ActorCount,uint32_t(MaxPool+1));w.put(huge+mod::game::GameActorUnit::Actors,arr);w.zeros.push_back({arr,arr+8*uint64_t(MaxPool+1)});}
        // Reinforcement ids: the Demens actor 1 was reinforced.
        {const uint64_t ids=w.alloc(8);uint32_t id=0;w.read(w.actor(mule,1)+mod::game::GameActor::Id,&id,4);w.put(ids,id);
            w.put(World::B+ReinforceIds,int32_t(1));w.put(World::B+ReinforceIds+4,int32_t(1));w.put(World::B+ReinforceIds+8,ids);}
        // The MULE resource's body: linked and loaded, with its Location.
        {const uint64_t R=w.resourceOf(mule),h=w.alloc(16),e=w.alloc(0x30),loc=w.alloc(64),data=w.alloc(0x40);w.str(loc,"ds/entities/npc/mule/demens_body");
            w.put(R+ResBody,h);w.put(h,e);w.put(h+8,uint64_t(0x80)<<52);w.put(e,loc);w.put(e+EntryObject,data);for(int i=0;i<16;++i)w.bytes[e+EntryUuid+i]=uint8_t(0x11);}
        // A fight on a territory whose resource is the ghost's.
        uint64_t T=w.alloc(0x200);{w.put(T+mod::game::DSCatcherTerritoryLocator::Resource,w.resourceOf(ghost));w.put(T+mod::game::DSCatcherTerritoryLocator::Radius,230.f);w.put(T+mod::game::DSCatcherTerritoryLocator::Centre,668.0);
            uint64_t ta=0;w.read(w.C+mod::game::DSCatcherManager::Territories,&ta,8);w.put(ta,T);w.put(w.C+mod::game::DSCatcherManager::TerritoryCount,int32_t(1));
            uint64_t ra=0;w.read(w.C+mod::game::DSCatcherManager::Records,&ra,8);w.put(ra+mod::game::CatcherRecord::Id,uint32_t(0xe001));w.put(ra+mod::game::CatcherRecord::Type,uint8_t(4));w.put(ra+mod::game::CatcherRecord::Territory,T);w.put(ra+mod::game::CatcherRecord::Percent,90.f);
            w.put(w.C+mod::game::DSCatcherManager::RecordCount,int32_t(1));}
        // Streaming map: one bucket, two entries; a collection holding [T, the MULE resource] with its Location.
        {const uint64_t SM=w.alloc(0xb0),buckets=w.alloc(BucketSize),list=w.alloc(16),e1=w.alloc(0x30),e2=w.alloc(0x30),coll=w.alloc(0x48),objs=w.alloc(24),loc=w.alloc(80),tmpl=w.alloc(0x50);
            w.put(World::B+StreamSlot,SM);w.put(SM+StreamMap,buckets);w.put(SM+StreamMapSize,uint32_t(1));
            w.put(buckets,uint32_t(0x1234));w.put(buckets+BucketCount,int32_t(2));w.put(buckets+BucketEntries,list);w.put(list,e1);w.put(list+8,e2);
            w.str(loc,"levels/worlds/_l200_area02/bt_area_668");w.put(e1,loc);w.put(e1+EntryObject,coll);
            w.put(coll,World::B+CollectionClass);w.put(coll+CollectionCount,int32_t(3));w.put(coll+CollectionArray,objs);w.put(objs,T);w.put(objs+8,w.resourceOf(mule));
            for(int i=0;i<16;++i){w.bytes[tmpl+ResObjectUuid+i]=w.bytes[w.resourceOf(ghost)+ResUuid+i];}
            w.put(objs+16,tmpl);   // the ghost resource's template, by UUID
            w.put(e2+EntryObject,uint64_t(0));}
        // A registered scene whose instance collection nests a collection holding the jellyfish resource (a scene copy).
        {const uint64_t SM2=w.alloc(0x30),arr=w.alloc(8),scene=w.alloc(0x160),outer=w.alloc(0x48),inner=w.alloc(0x48),oa=w.alloc(8),ia=w.alloc(8),h=w.alloc(16),e=w.alloc(0x30),loc=w.alloc(80);
            w.put(World::B+SceneSlot,SM2);w.put(SM2+SceneCount,int32_t(1));w.put(SM2+SceneArray,arr);w.put(arr,scene);
            for(int i=0;i<16;++i)w.bytes[scene+SceneUuid+i]=uint8_t(0x50+i);
            w.put(scene+SceneInstances,outer);w.put(outer,World::B+CollectionClass);w.put(outer+CollectionCount,int32_t(1));w.put(outer+CollectionArray,oa);w.put(oa,inner);
            w.put(inner,World::B+CollectionClass);w.put(inner+CollectionCount,int32_t(1));w.put(inner+CollectionArray,ia);w.put(ia,w.resourceOf(jelly));
            w.str(loc,"levels/worlds/_l200_area02/scene_jelly");w.put(scene+SceneFile,h);w.put(h,e);w.put(e,loc);}
        auto c=census(w);REQUIRE(c.known&&c.unitCount==5);
        const Unit& m=c.units[0];
        REQUIRE(m.family==Family::Mule&&m.className=="DSMuleDerivedGameActorUnit"&&m.actorUnit);   // derived class, by the type-id range
        REQUIRE(m.resourceClass=="DSMuleGameActorUnitResource"&&m.rType==2&&m.rReinforce==-1&&m.rPool==3u&&m.rEntities==1u);
        REQUIRE(m.actorsKnown&&m.live==2&&m.realized==1&&m.camps==1&&m.reinforced==1);
        REQUIRE(m.body.loaded&&m.body.location=="ds/entities/npc/mule/demens_body");
        REQUIRE(m.file&&m.file->index==1&&m.file->location=="levels/worlds/_l200_area02/bt_area_668");
        REQUIRE(c.units[1].family==Family::Catcher&&c.units[1].rType==4&&c.units[1].territories==1);
        REQUIRE(c.units[2].family==Family::Jellyfish&&c.units[2].live==0);
        REQUIRE(c.units[3].className.empty()&&c.units[3].family==Family::Unknown);   // no getter, no class
        REQUIRE(!c.units[4].actorsKnown);                                              // pool past the bound: not read
        REQUIRE(c.catcherKnown&&c.records.size()==1&&c.records[0].active&&c.territories.size()==1&&c.territories[0].type==4);
        REQUIRE(c.territories[0].file&&c.territories[0].file->index==0);
        REQUIRE(c.mapKnown&&c.scenesKnown&&c.scenes==1&&!c.mapTruncated&&c.collections==3&&c.holders==4);
        REQUIRE(c.units[2].file&&c.units[2].file->how==Found::Scene&&c.units[2].file->location=="levels/worlds/_l200_area02/scene_jelly");   // a scene copy
        REQUIRE(c.units[1].file&&c.units[1].file->how==Found::Template&&c.units[1].file->index==2);                                      // by OriginalUUID
        REQUIRE(c.units[0].file->how==Found::File);
        const std::string t=all(text(c,{}));
        REQUIRE(t.find("UNITCENSUS unit #0 ")!=std::string::npos&&t.find("muletype 2 Demens")!=std::string::npos&&t.find("R+0x78 -1")!=std::string::npos);
        REQUIRE(t.find("UNITCENSUS fight #0 id 0xe001 type 4 ghost active")!=std::string::npos);
        REQUIRE(t.find("UNITCENSUS ghost catcher unit: unit ")!=std::string::npos&&t.find("UNITCENSUS jellyfish unit: unit ")!=std::string::npos);
        REQUIRE(t.find("BT areas 25 active 1")!=std::string::npos&&t.find("camps 9 reinforcements 1")!=std::string::npos);
        REQUIRE(t.find("UNITCENSUS summary: units 5 matched 5 shown 5")!=std::string::npos&&t.find(" ms")!=std::string::npos&&t.find("of scene ")!=std::string::npos);
        // Filters and the line cap.
        {Command k;k.muleType=2;REQUIRE(selected(c.units[0],k)&&!selected(c.units[1],k));}
        {Command k;k.catcherType=4;REQUIRE(!selected(c.units[0],k)&&selected(c.units[1],k));}
        {Command k;k.match="jellyfish";REQUIRE(selected(c.units[2],k)&&!selected(c.units[0],k));}
        {Command k;k.match="bt_area_668";REQUIRE(selected(c.units[0],k)&&!selected(c.units[2],k));}
        {Command k;k.lines=1;const std::string o=all(text(c,k));
            REQUIRE(o.find("UNITCENSUS unit #1 ")==std::string::npos&&o.find("UNITCENSUS truncated: 4 more")!=std::string::npos);}
        // JSON: one line.
        {const std::string j=mod::unitcensus::json(c,{});REQUIRE(j.rfind("UNITCENSUS json {",0)==0&&j.find('\n')==j.size()-1);
            REQUIRE(j.find("\"family\":\"mule\"")!=std::string::npos&&j.find("bt_area_668")!=std::string::npos&&j.find("\"r_type\":4")!=std::string::npos);}
        // A control character in a location (a name read from game memory) must not break the JSON line.
        {auto d=c;const std::string odd=std::string("a\"b\\c\nd\x01")+"e";d.units[0].file->location=odd;
            const std::string j=mod::unitcensus::json(d,{});REQUIRE(j.find('\n')==j.size()-1);
            const auto v=::json::parse(j.substr(std::string("UNITCENSUS json ").size()));
            bool seen=false;for(auto& u:v.get("units").items())if(u.get("file").get("location").string()==odd)seen=true;
            REQUIRE(seen);}
        // No location search: nothing found, said so.
        {auto n=census(w,false);REQUIRE(!n.locations&&!n.units[0].file);REQUIRE(all(text(n,{})).find("locations not searched")!=std::string::npos);}
        // The scan's bound: 70 visits of a 65536-object collection pass 4 million objects.
        {World v;const uint64_t SM=v.alloc(0xb0),buckets=v.alloc(BucketSize),list=v.alloc(8*70),e=v.alloc(0x30),coll=v.alloc(0x48),objs=v.alloc(8*size_t(MaxCollectionObjects));
            v.put(World::B+StreamSlot,SM);v.put(SM+StreamMap,buckets);v.put(SM+StreamMapSize,uint32_t(1));
            v.put(buckets,uint32_t(1));v.put(buckets+BucketCount,int32_t(70));v.put(buckets+BucketEntries,list);for(int i=0;i<70;++i)v.put(list+8*i,e);
            v.put(e+EntryObject,coll);v.put(coll,World::B+CollectionClass);v.put(coll+CollectionCount,int32_t(MaxCollectionObjects));v.put(coll+CollectionArray,objs);
            v.zeros.push_back({objs,objs+8*uint64_t(MaxCollectionObjects)});
            auto n=census(v);REQUIRE(n.mapKnown&&n.mapTruncated&&n.objects<=MaxScannedObjects);}
        std::cout<<"unitcensus tests passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
