// Open-world spawner lab commands (spawners.h) on fake memory: parsing, the gate, the catcher request's guards in the
// game's order and its refusals, the territory moved for one call and always put back, the MULE request's id list, its
// room, and the release that clears the reinforcement lists as the game's expiry does.
#include "spawners.h"
#include "multiboss.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <map>
#include <stdexcept>
#include <sstream>
#include "../common/test_support.h"
#include "xboxpins_test.h"
#include "spawners_internal.h"
#include <memory>
using namespace mod::spawners;
namespace {
constexpr uint64_t Image=0x140000000ULL,Heap=0x20000000ULL;
// Heap objects.
constexpr uint64_t C=Heap+0x1000,Terr=Heap+0x2000,T1=Heap+0x3000,T2=Heap+0x3400,T3=Heap+0x3800,R1=Heap+0x4000,R2=Heap+0x4400,R3=Heap+0x4800;
constexpr uint64_t M=Heap+0x5000,UnitList=Heap+0x5800,U1=Heap+0x6000,U2=Heap+0x6800,RM=Heap+0x7000,Pool1=Heap+0x7800,Pool2=Heap+0x7c00;
constexpr uint64_t Actors=Heap+0x8000,Spheres=Heap+0xa000,Records=Heap+0xb000,Lists=Heap+0x10000,Routes=Heap+0x12000,Camps=Heap+0x13000;
constexpr uint64_t PathA=Heap+0x14000,PathB=Heap+0x14400,Nodes=Heap+0x14800,NodeA=Heap+0x14c00,NodeB=Heap+0x14e00;
struct World {
    std::map<uint64_t,std::vector<uint8_t>> pages;
    std::vector<uint8_t>& page(uint64_t a){auto& p=pages[a&~0xfffull];if(p.empty())p.resize(0x1000);return p;}
    void write(uint64_t a,const void* from,size_t n){for(size_t i=0;i<n;++i)page(a+i)[(a+i)&0xfff]=static_cast<const uint8_t*>(from)[i];}
    template<class T> void put(uint64_t a,T v){write(a,&v,sizeof v);}
    template<class T> T get(uint64_t a){T v{};for(size_t i=0;i<sizeof v;++i)reinterpret_cast<uint8_t*>(&v)[i]=page(a+i)[(a+i)&0xfff];return v;}
    void vec(uint64_t a,double x,double y,double z){put(a,x);put(a+8,y);put(a+16,z);}
    Vec3 vec(uint64_t a){return {get<double>(a),get<double>(a+8),get<double>(a+16)};}
    mod::discovery::Sampler sampler(){
        return mod::discovery::Sampler([this](uint64_t a,void* out,size_t n){
            for(size_t i=0;i<n;++i){auto p=pages.find((a+i)&~0xfffull);if(p==pages.end())return false;static_cast<uint8_t*>(out)[i]=p->second[(a+i)&0xfff];}
            return true;},Image);
    }
    void territory(uint64_t t,uint64_t r,uint8_t uuid,double x,double y,double z,float radius,uint8_t type){
        put<uint8_t>(t+mod::game::DSCatcherTerritoryLocator::UUID,uuid);vec(t+mod::game::DSCatcherTerritoryLocator::Centre,x,y,z);put<float>(t+mod::game::DSCatcherTerritoryLocator::Radius,radius);put<uint64_t>(t+mod::game::DSCatcherTerritoryLocator::Resource,r);
        put<uint8_t>(r+mod::game::BtUnitResource::Original,uuid);put<uint8_t>(r+mod::game::BtUnitResource::CatcherType,type);}
    // An id list as the game keeps it (three lists in step) and an id->route map of capacity 8.
    void lists(std::vector<uint32_t> ids){
        const uint64_t heads[3]={ReinforceIds,ReinforceHashes,ReinforceLifetimes};
        for(int k=0;k<3;++k){put<int32_t>(Image+heads[k],int32_t(ids.size()));put<int32_t>(Image+heads[k]+4,16);put<uint64_t>(Image+heads[k]+8,Lists+0x400*uint64_t(k));
            for(size_t i=0;i<ids.size();++i){if(k==0)put<uint32_t>(Lists+4*i,ids[i]);if(k==1)put<uint32_t>(Lists+0x400+4*i,0x1000+uint32_t(i));if(k==2)put<float>(Lists+0x800+4*i,-1.f);}}
    }
    void map(uint64_t head,uint64_t entries,uint64_t size,const std::vector<uint32_t>& ids){
        put<uint64_t>(Image+head,entries);put<int32_t>(Image+head+8,int32_t(ids.size()));put<int32_t>(Image+head+0xc,8);
        // Inserted in the order of their home slots, so each run stays ordered as the game's insert keeps it.
        std::vector<uint32_t> sorted=ids;std::sort(sorted.begin(),sorted.end(),[](uint32_t a,uint32_t b){return (mapHash(a)&7)<(mapHash(b)&7);});
        for(auto id:sorted){const uint32_t h=mapHash(id);uint32_t i=h&7;while(get<uint32_t>(entries+size*i))i=(i+1)&7;put<uint32_t>(entries+size*i,h);put<uint32_t>(entries+size*i+4,id);}
    }
    World(){
        put<uint64_t>(Image+mod::game::DSCatcherManager::Slot,C);put<uint64_t>(Image+mod::game::GameActorManager::Slot,M);
        put<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount,3);put<uint64_t>(C+mod::game::DSCatcherManager::Territories,Terr);put<uint64_t>(Terr,T1);put<uint64_t>(Terr+8,T2);put<uint64_t>(Terr+16,T3);
        territory(T1,R1,0xa1,1000,2000,50,300,0);    // octopus, unit loaded
        territory(T2,R2,0xb2,5000,5000,10,400,1);    // quad, unit not loaded
        territory(T3,R3,0xc3,-3000,0,0,500,2);       // whale, unit not loaded
        put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,0);put<uint64_t>(C+mod::game::DSCatcherManager::Records,Records);
        put<int32_t>(C+mod::game::DSCatcherManager::ClearedCount,1);put<uint64_t>(C+mod::game::DSCatcherManager::Cleared,Spheres);put<float>(Spheres,9000);put<float>(Spheres+4,9000);put<float>(Spheres+12,280);
        // Units: 0 the catcher unit (pool 1, free), 1 the default MULE unit (first index 8, pool 4, two live).
        put<int32_t>(M+mod::game::GameActorManager::UnitCount,2);put<uint64_t>(M+mod::game::GameActorManager::Units,UnitList);put<uint64_t>(UnitList,U1);put<uint64_t>(UnitList+8,U2);
        put<uint64_t>(U1,Image+0x3daf530);put<uint32_t>(U1+mod::game::GameActorUnit::FirstId,0);put<uint32_t>(U1+mod::game::GameActorUnit::ActorCount,1);put<uint64_t>(U1+mod::game::GameActorUnit::Actors,Pool1);put<uint64_t>(U1+mod::game::GameActorUnit::Resource,R1);
        put<uint64_t>(Pool1,Actors);
        put<uint64_t>(U2,Image+mod::game::DSMuleGameActorUnit::Vtable);put<uint32_t>(U2+mod::game::GameActorUnit::FirstId,8);put<uint32_t>(U2+mod::game::GameActorUnit::ActorCount,4);put<uint64_t>(U2+mod::game::GameActorUnit::Actors,Pool2);put<uint64_t>(U2+mod::game::GameActorUnit::Resource,RM);
        put<int32_t>(U2+UnitReinforced,2);put<uint8_t>(RM+ResourceDefault,1);put<int32_t>(RM+ResourceReinforceMax,6);put<uint8_t>(RM+mod::game::BtUnitResource::Original,0xee);
        for(uint64_t j=0;j<4;++j){put<uint64_t>(Pool2+8*j,Actors+0x100*(j+1));put<uint8_t>(Actors+0x100*(j+1)+mod::game::GameActor::Live,j<2);put<uint32_t>(Actors+0x100*(j+1)+mod::game::GameActor::Id,(1u<<13)|uint32_t(8+j));vec(Actors+0x100*(j+1)+mod::game::GameActor::Place,1,2,3);}
        // Two patrol paths; B's first node is nearer the MULE trap at 2000,2000.
        put<uint32_t>(PathA+PathNodes,3);put<uint64_t>(PathA+PathNodeArray,Nodes);put<uint64_t>(Nodes,NodeA);vec(NodeA+NodePosition,0,0,0);
        put<uint32_t>(PathB+PathNodes,2);put<uint64_t>(PathB+PathNodeArray,Nodes+0x100);put<uint64_t>(Nodes+0x100,NodeB);vec(NodeB+NodePosition,1900,2050,5);
        lists({});
        put<uint64_t>(Image+ReinforceRoutes,0);put<uint64_t>(Image+ReinforceCamps,0);
    }
};
struct Calls {
    // spawn: the actor the request makes live, its parameter resource stored by the game's rule (T+0x88, else R+0x60)
    // unless `sets` is off; find / release are the actor manager's lookup and release of that one actor.
    uint64_t spawn=0;bool sets=true;int releases=0;
    std::vector<std::string> order;bool running=false,cleared=false,throws=false,usable=true,starts=true;std::vector<Vec3> centreAtCheck;uint32_t id=0x2005;std::vector<Vec3> centreAtCall;std::vector<int> commands;
    CatcherApi api(World& w){
        CatcherApi a;
        a.running=[this]{order.push_back("running");return running;};
        a.cleared=[this](const Vec3&){order.push_back("cleared");return cleared;};
        a.usable=[this,&w](uint64_t t){order.push_back("usable");centreAtCheck.push_back(w.vec(t+mod::game::DSCatcherTerritoryLocator::Centre));return usable;};
        a.request=[this,&w](const Vec3&,uint8_t){order.push_back("request");centreAtCall.push_back(w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre));
            if(throws){throw std::runtime_error("fault");}
            if(starts){w.put<uint64_t>(C+mod::game::DSCatcherManager::Picked,T1);w.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,1);w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,0);w.put<uint32_t>(Records+mod::game::CatcherRecord::Id,id&mod::game::GameActor::NoActor);
                if(spawn){w.put<uint8_t>(spawn+mod::game::GameActor::Live,1);w.put<uint64_t>(spawn+ActorParameter,sets?territoryParameter(w.sampler(),T1,w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Resource)):0);}}
            else w.put<uint64_t>(C+mod::game::DSCatcherManager::Picked,0);
            return id;};
        a.mark=[this](uint32_t){order.push_back("mark");};
        a.command=[this](uint8_t k){commands.push_back(k);};
        a.find=[this,&w](uint32_t i)->uint64_t{return spawn&&(i&mod::game::GameActor::NoActor)==(id&mod::game::GameActor::NoActor)&&w.get<uint8_t>(spawn+mod::game::GameActor::Live)?spawn:0;};
        a.release=[this,&w](uint32_t i){++releases;if(!spawn||(i&mod::game::GameActor::NoActor)!=(id&mod::game::GameActor::NoActor))return false;w.put<uint8_t>(spawn+mod::game::GameActor::Live,0);return true;};
        a.poke=[&w](uint64_t at,const void* from,size_t n){w.write(at,from,n);};
        return a;}
};
// The far-fight natives on fake memory: references in +0x18, the catcher manager's handlers list the territory (and make
// its catcher unit U3 from the resource) or unlist it (and take U3 away), the spawn point recorded with the centre the
// territory had then.
constexpr uint64_t U3=Heap+0x15000,Pool3=Heap+0x15400,Actor3=Heap+0x15800,TerrVtable=Image+0x3dabc00,ResVtable=Image+0x3dabd00,Scene=Heap+0x16000,StandIn=Heap+0x17000;
struct FarCalls {
    std::vector<std::string>* order=nullptr;int lists=0,unlists=0,points=0,released=0,standIns=0;std::vector<Vec3> centreAtPoint;
    int actorReleases=0;bool releaseWorks=true,clearLive=true,clearLinks=true,lookupStale=false,beforeHold=true;
    FarApi api(World& w,std::vector<std::string>& o){
        order=&o;FarApi a;
        a.findActor=[this,&w](uint32_t id)->uint64_t{
            if((id>>13)!=7)return 0;
            for(auto& u:readUnits(w.sampler(),Image))if(u.vtable==0x3daf530&&(id&0x1fff)>=u.first&&(id&0x1fff)-u.first<u.pool){
                const auto a=w.get<uint64_t>(w.get<uint64_t>(u.address+mod::game::GameActorUnit::Actors)+8*((id&0x1fff)-u.first));
                if(a&&(w.get<uint8_t>(a+mod::game::GameActor::Live)||lookupStale))return a;}
            return 0;};
        auto find=a.findActor;
        a.releaseActor=[this,&w,find](uint32_t id){++actorReleases;order->push_back("releaseActor");
            // No arena reference may have been taken before the native release.
            if(beforeHold)CHECK(w.get<uint32_t>(Scene+RefCount)==1);
            auto a=find(id);if(!releaseWorks||!a)return false;
            if(clearLive)w.put<uint8_t>(a+mod::game::GameActor::Live,0);
            if(clearLinks)w.put<uint64_t>(Heap+0x1d000+0x28,0);
            return true;};
        a.addRef=[&w](uint64_t x){w.put<uint32_t>(x+RefCount,w.get<uint32_t>(x+RefCount)+1);};
        a.release=[this,&w](uint64_t x){++released;w.put<uint32_t>(x+RefCount,w.get<uint32_t>(x+RefCount)-1);};
        a.list=[this,&w](uint64_t t){++lists;order->push_back("list");
            const int32_t n=w.get<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount);w.put<uint64_t>(Terr+8*uint64_t(n),t);w.put<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount,n+1);
            w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,3);w.put<uint64_t>(UnitList+16,U3);w.put<uint64_t>(U3,Image+0x3daf530);w.put<uint32_t>(U3+mod::game::GameActorUnit::FirstId,16);w.put<uint32_t>(U3+mod::game::GameActorUnit::ActorCount,1);
            w.put<uint64_t>(U3+mod::game::GameActorUnit::Actors,Pool3);w.put<uint64_t>(Pool3,Actor3);w.put<uint64_t>(U3+mod::game::GameActorUnit::Resource,w.get<uint64_t>(t+mod::game::DSCatcherTerritoryLocator::Resource));};
        a.unlist=[this,&w](uint64_t t){++unlists;order->push_back("unlist");
            const int32_t n=w.get<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount);
            for(int32_t i=0;i<n;++i)if(w.get<uint64_t>(Terr+8*uint64_t(i))==t){w.put<uint64_t>(Terr+8*uint64_t(i),w.get<uint64_t>(Terr+8*uint64_t(n-1)));w.put<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount,n-1);break;}
            w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,2);};
        a.addPoint=[this,&w](const Vec3&){++points;order->push_back("point");centreAtPoint.push_back(w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre));};
        a.removePoint=[this](){--points;order->push_back("unpoint");};
        a.standIn=[this,&w](const Vec3& at,float radius){++standIns;w.vec(StandIn+SceneRecordPosition,at[0],at[1],at[2]);w.put<float>(StandIn+SceneRecordRadius,radius);return StandIn;};
        a.poke=[&w](uint64_t at,const void* from,size_t n){w.write(at,from,n);};
        return a;}
};
// T1 and its resource as real objects (vtables, one reference each from their file).
void objects(World& w){w.put<uint64_t>(T1,TerrVtable);w.put<uint64_t>(R1,ResVtable);w.put<uint32_t>(T1+RefCount,1);w.put<uint32_t>(R1+RefCount,1);w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene,Scene);}
// T1's file gone: no longer listed, its catcher unit U1 gone, its scene record null (live sf1).
void unload(World& w){w.put<uint64_t>(Terr,T3);w.put<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount,2);w.put<uint64_t>(UnitList,U2);w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,1);w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene,0);}
// A boss's parameter resource P with its strand-object parameter and five difficulty parameters, named by T1 (T+0x88);
// two references on P (its file's and T1's), one on each of the others. Seven references to record: T+0x88 and six of P's.
constexpr uint64_t Param=Heap+0x1f000,Strand=Heap+0x1f400,Difficulty=Heap+0x1f800;constexpr size_t ParamLinks=7,BossHolds=3+ParamLinks;
void parameter(World& w){
    w.put<uint64_t>(Param,Image+0x3dabe00);w.put<uint32_t>(Param+RefCount,2);w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param,Param);
    w.put<uint64_t>(Strand,Image+0x3dabf00);w.put<uint32_t>(Strand+RefCount,1);w.put<uint64_t>(Param+ParamStrandObject,Strand);
    for(uint64_t i=0;i<uint64_t(ParamDifficulties);++i){const uint64_t d=Difficulty+0x100*i;
        w.put<uint64_t>(d,Image+0x3dac000);w.put<uint32_t>(d+RefCount,1);w.put<uint64_t>(Param+ParamDifficulty+8*i,d);}
}
// re3: after the arena's unload the kept territory no longer names its parameter resource.
void unloadBoss(World& w){unload(w);w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param,0);}
const std::string Stamp="run42";
Command cmd(const std::string& line){auto c=parse(line+" "+Stamp,Stamp);if(!c)throw std::runtime_error("no parse: "+line);return *c;}
std::string logged;
Log log(){return [](const std::string& s){logged+=s;};}
// A fake reinforcement request with the game's signature: it appends without a check, as the game does.
struct Seen {bool nullList=false,camp=false,named=true;int calls=0;void* data=nullptr;int freed=0;uint64_t resource=0,config=0,variation=0;} seen;
void fakeReinforce(uint64_t,uint32_t n,bool,bool lifetime,float,uint64_t resource,uint64_t config,uint64_t camp,const char* identifier,uint64_t variation,float,float,IdList* out){
    seen.resource=resource;seen.config=config;seen.variation=variation;
    ++seen.calls;if(camp)seen.camp=true;if(!identifier||!*identifier)seen.named=false;if(lifetime)seen.camp=true;
    if(!out){seen.nullList=true;return;}   // the game would write through it
    out->data=static_cast<uint32_t*>(std::malloc(4*n));out->capacity=int32_t(n);
    for(uint32_t i=0;i<n;++i)out->data[out->count++]=(1u<<13)|(10+i);
    seen.data=out->data;
}
void fakeFree(void* p){if(p&&p==seen.data)++seen.freed;std::free(p);}
#if defined(__x86_64__)
__attribute__((target("sse4.2"))) uint32_t hardware(uint32_t id){return __builtin_ia32_crc32si(0,id)|0x80000000u;}
#endif
}
namespace {
constexpr uint64_t WU=Heap+0x20000,WR=Heap+0x21000,WP=Heap+0x22000,WA=Heap+0x23000,WC=Heap+0x25000,WB=Heap+0x26000,WH=Heap+0x27000,WE=Heap+0x28000;
constexpr uint64_t WUC=Heap+0x29000,WEnt=Heap+0x2a000,WB2=Heap+0x2b000,WBody=Heap+0x2c000,WPending=Heap+0x2d000,WL=Heap+0x2e000;
constexpr uint64_t WSys=Heap+0xa0000,WTable=Heap+0xa0100,WPar=Heap+0xa0400,WCIds=Heap+0xa1000,WAIds=Heap+0xa2000;   // the weapon system, its parameters, the config's and each actor's id bytes
// Weapon data for weapons(): a world weapon 3, magazine 5 -> projectile 9 -> attack 0x77 for weapon 7, its entity resource and a sound.
// WEntDef: the loaded entity resource of the default parameters; WStream: the mod's stream cells, WFresh: the objects they load.
constexpr uint64_t WEntDef=Heap+0xaa000,WStream=Heap+0xab000,WFresh=Heap+0xb0000,WEnemy=WPar+0x800;
constexpr uint64_t WWorld=WPar+0x600,WTabs=Heap+0xa3000,WMag=Heap+0xa4000,WProj=Heap+0xa5000,WAtk=Heap+0xa6000,WWEnt=Heap+0xa7000,WSnd=Heap+0xa8000,WBytes=Heap+0xa9000;
constexpr uint64_t WFx1=Heap+0x90000,WFx2=Heap+0x91000,WModel=Heap+0x92000,WK1=Heap+0x93000,WK2=Heap+0x94000,WComps=Heap+0x95000;
void typeObject(World& w,uint64_t object,uint64_t table,uint64_t type){
    const auto vt=Image+table,fn=vt+0x10000;w.put(object,vt);w.put(vt,fn);
    uint8_t code[8]={0x48,0x8d,0x05,0,0,0,0,0xc3};const int32_t rel=int32_t(int64_t(Image+type)-int64_t(fn)-7);std::memcpy(code+3,&rel,4);w.write(fn,code,8);
}
struct WarriorWorld {
    Vec3 nodeAtRequest{};
    World w;WarriorState state;float faced=0;int requests=0,moves=0,releases=0,lists=0,unlists=0,refReleases=0,promotes=0,links=0;bool badLookup=false,releaseFails=false,moveThrows=false,badSetup=false,listThrows=false,badWeapons=false;std::vector<std::string> order;
    // The config's weapon ids (config+0x20: count, data) as the setup reads them.
    void configIds(std::vector<uint8_t> ids){w.put<int32_t>(WC+ConfigWeaponIds,int32_t(ids.size()));w.put<int32_t>(WC+ConfigWeaponIds+4,16);w.put(WC+ConfigWeaponIds+8,WCIds);if(!ids.empty())w.write(WCIds,ids.data(),ids.size());}
    std::vector<uint8_t> actorIds(uint32_t i=0){const auto a=WA+0x400*i;std::vector<uint8_t> v(size_t(w.get<int32_t>(a+ActorWeaponIds)));for(size_t k=0;k<v.size();++k)v[k]=w.get<uint8_t>(w.get<uint64_t>(a+ActorWeaponIds+8)+k);return v;}
    int registers=0,unregisters=0,opens=0,closes=0;bool registerWorks=true;std::vector<uint64_t> streamed;
    // Stream i of the mod: cell WStream+0x100*i -> handle (+0x10: entry, flags) -> entry (+0x20: +0x20 the object). It
    // loads a new, complete entity resource (same: the held object again).
    // good false: an object of another class (not the entity resource).
    void streamLoad(bool same=false,bool good=true){for(size_t i=0;i<streamed.size();++i){const auto cell=WStream+0x100*i,fresh=same?streamed[i]:WFresh+0x1000*i;
        if(!same){if(good)w.put(fresh,w.get<uint64_t>(streamed[i]));else typeObject(w,fresh,0x5000600+0x20*i,0x4c01260);w.put<uint32_t>(fresh+RefCount,1);}
        w.put<uint64_t>(cell+0x18,0x80ull<<52);w.put(cell+0x20+0x20,fresh);}}
    uint64_t fresh(size_t i=0){return WFresh+0x1000*i;}
    // The weapon system's five tables: the weapons at WTable, the others at WTabs.
    uint64_t rowsAt(uint64_t off){return off==WeaponTableCount?WTable:WTabs+off*0x10;}
    void table(uint64_t off,const std::vector<uint64_t>& objects){w.put<int32_t>(WSys+off,int32_t(objects.size()));w.put<int32_t>(WSys+off+4,16);w.put(WSys+off+8,rowsAt(off));
        for(size_t i=0;i<16;++i)w.put<uint64_t>(rowsAt(off)+8*i,i<objects.size()?objects[i]:0);}
    std::vector<uint64_t> entries(uint64_t off){std::vector<uint64_t> v;for(int32_t i=0;i<w.get<int32_t>(WSys+off);++i)v.push_back(w.get<uint64_t>(rowsAt(off)+8*uint64_t(i)));return v;}
    bool has(uint64_t off,uint64_t object){auto v=entries(off);return std::find(v.begin(),v.end(),object)!=v.end();}
    void take(uint64_t off,uint64_t object){auto v=entries(off);v.erase(std::remove(v.begin(),v.end(),object),v.end());table(off,v);}
    // Counted weapon parameters with what 0x293a580 looks up: weapon 7 has magazine 5 (projectile 9, attack 0x77), an
    // entity resource and a sound; weapon 3 is one the open world always has.
    void weapons(){
        for(auto o:{WPar,WPar+0x200,WPar+0x400})w.put<uint32_t>(o+RefCount,3);
        typeObject(w,WWorld,0x5000500,WeaponParameterType);w.put<uint8_t>(WWorld+WeaponParameterId,3);w.put<uint32_t>(WWorld+RefCount,3);w.put(WWorld+ParameterEntity,WEntDef);
        typeObject(w,WMag,0x5000520,MagazineParameterType);w.put<uint8_t>(WMag+WeaponParameterId,5);w.put<uint8_t>(WMag+MagazineProjectile,9);
        typeObject(w,WProj,0x5000540,ProjectileParameterType);w.put<uint8_t>(WProj+WeaponParameterId,9);w.put<uint16_t>(WProj+ProjectileAttack,0x77);w.put<uint32_t>(WProj+RefCount,3);
        typeObject(w,WAtk,0x5000560,AttackParameterType);w.put<uint16_t>(WAtk+WeaponParameterId,0x77);
        typeObject(w,WWEnt,0x5000580,WeaponEntityType);w.put<uint32_t>(WWEnt+RefCount,3);typeObject(w,WSnd,0x50005a0,0x4c01250);w.put<uint32_t>(WSnd+RefCount,3);
        const auto rifle=WPar+0x200;w.put(rifle+ParameterEntity,WWEnt);w.put(rifle+0xb8,WSnd);w.put(WWEnt+0x58,WSnd);
        w.put<int32_t>(rifle+ParameterMagazines,1);w.put(rifle+ParameterMagazines+8,WBytes);w.put<uint8_t>(WBytes,5);
        table(WeaponTableCount,{WPar,WPar+0x200,WPar+0x400,WWorld});table(WeaponMagazineTable,{WMag});table(WeaponProjectileTable,{WProj});table(WeaponAttackTable,{WAtk});}
    // The replay's file takes its weapon and projectile parameters out of the tables; cleared: and nulls what they name.
    void weaponsUnload(bool cleared=true){for(auto o:{WPar+0x200,WPar+0x400})take(WeaponTableCount,o);take(WeaponProjectileTable,WProj);
        if(cleared&&state.kept)for(const auto& l:state.kept->weaponSlots)clear(l.at);}
    WarriorWorld(){
        // The weapon system: three parameters with the ids 0, 7 and 9; the config asks for 7 and 9.
        w.put(Image+WeaponSystemSlot,WSys);w.put<int32_t>(WSys+WeaponTableCount,3);w.put(WSys+WeaponTableData,WTable);
        {const uint8_t ids[3]={0,7,9};for(uint32_t i=0;i<3;++i){const auto par=WPar+0x200*i;w.put(WTable+8*i,par);typeObject(w,par,0x5000400+0x20*i,WeaponParameterType);w.put<uint8_t>(par+WeaponParameterId,ids[i]);
            if(ids[i])w.put(par+ParameterEntity,WEntDef);}}   // a weapon entity resource the game has loaded, with a model
        typeObject(w,WEntDef,0x50005c0,WeaponEntityType);w.put<uint32_t>(WEntDef+RefCount,3);   // no model of its own, as the game's weapon entity resources (live)
        configIds({7,9});
        w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,3);w.put(UnitList+16,WU);w.put(WU,Image+mod::game::DSMuleGameActorUnit::Vtable);w.put(WU+mod::game::GameActorUnit::Resource,WR);
        w.put<uint32_t>(WU+mod::game::GameActorUnit::FirstId,64);w.put<uint32_t>(WU+mod::game::GameActorUnit::ActorCount,4);w.put(WU+mod::game::GameActorUnit::Actors,WP);w.put<int32_t>(WU+UnitReinforced,0);
        typeObject(w,WR,0x5000000,MuleResourceType);w.put<uint8_t>(WR+mod::game::BtUnitResource::Original,0xab);w.put<uint8_t>(WR+0x58,4);w.put<int32_t>(WR+ResourceReinforceMax,4);
        w.put(WR+0x60,WC);w.put(WR+0x68,WUC);w.put(WR+0x80,WC);typeObject(w,WC,0x5000020,0x4c01234);typeObject(w,WUC,0x5000060,0x4c01235);typeObject(w,WEnt,0x5000080,0x4c01236);
        w.put(WR+0x70,WL);typeObject(w,WL,0x50000a0,0x4c01237);
        for(auto o:{WR,WC,WUC,WEnt,WL})w.put<uint32_t>(o+RefCount,3);
        w.put<uint32_t>(WB+RefCount,2);w.put<uint64_t>(WE+0x10,0x1234);
        w.put(WR+0x38,WH);w.put(WH,WE);w.put<uint64_t>(WH+8,0x80ull<<52);w.put(WE+0x20,WB);w.put(WB,Image+0x3cfbc38);w.put(WB+0x38,WEnt);
        typeObject(w,PathB,0x5000040,PatrolPathType);w.put<uint32_t>(PathB+PathNodes,1);
        for(uint32_t i=0;i<4;++i){const auto a=WA+0x400*i;w.put(WP+8*i,a);w.put(a,Image+mod::game::DSMuleGameActor::Vtable);w.put<uint32_t>(a+8,(1u<<13)|(64+i));w.put<uint8_t>(a+mod::game::GameActor::Live,0);}
        w.put<uint64_t>(Routes,0);w.put<uint64_t>(Camps,0);
        w.map(ReinforceRoutes,Routes,RouteEntry,{});w.map(ReinforceCamps,Camps,CampEntry,{});
        state.world(0x1234,M,true);
    }
    uint64_t expectPath=PathB,requestedPath=0;
    MuleApi api(){MuleApi a;
        a.paths=[this]{order.push_back("paths");return std::vector<uint64_t>{PathB};};
        a.findActor=[this](uint32_t id){order.push_back("lookup");if(badLookup)return uint64_t(0);for(uint32_t i=0;i<4;++i){const auto actor=WA+0x400*i;if(w.get<uint32_t>(actor+8)==id&&w.get<uint8_t>(actor+mod::game::GameActor::Live))return actor;}return uint64_t(0);};
        a.reinforceSelected=[this](uint64_t path,uint32_t count,uint64_t resource){++requests;requestedPath=path;order.push_back("request");CHECK(path==expectPath&&resource==WR);
            nodeAtRequest=w.get<Vec3>(NodeB+NodePosition);
            std::vector<uint32_t> ids;for(uint32_t i=0;i<count&&i<4;++i){auto actor=WA+0x400*i;w.put<uint8_t>(actor+mod::game::GameActor::Live,1);ids.push_back(w.get<uint32_t>(actor+8));
                // What the MULE actor's setup leaves (0x2aae2d0).
                w.put(actor+mod::game::GameActor::Unit,WU);w.put(actor+ActorStream,WR+BodyStream);w.put(actor+ActorConfig,WC);w.put<uint64_t>(actor+ActorUnitConfig,badSetup?0:WUC);w.put(actor+ActorPending,WPending);
                w.put<uint32_t>(actor+mod::game::GameActor::Lod,0);w.put<uint64_t>(actor+mod::game::GameActor::EntityWeak,0);w.put<uint8_t>(actor+ActorNoLod,0);w.put<uint32_t>(actor+ActorFlags,0x50);
                // The setup copies the config's weapon ids into the actor's own list (0x2aae58e).
                const int32_t n=w.get<int32_t>(WC+ConfigWeaponIds);w.put<int32_t>(actor+ActorWeaponIds,n);w.put<int32_t>(actor+ActorWeaponIds+4,n);w.put(actor+ActorWeaponIds+8,WAIds+0x20*i);
                for(int32_t k=0;k<n;++k)w.put<uint8_t>(WAIds+0x20*i+uint64_t(k),badWeapons?uint8_t(0x5c):w.get<uint8_t>(WCIds+uint64_t(k)));}
            w.lists(ids);w.map(ReinforceRoutes,Routes,RouteEntry,ids);return ids;};
        a.move=[this](uint64_t,const Vec3&,float yaw){++moves;faced=yaw;order.push_back("move");if(moveThrows)throw std::runtime_error("move failed");return true;};
        a.release=[this](uint32_t id){++releases;order.push_back("release");if(releaseFails)return false;for(uint32_t i=0;i<4;++i)if(w.get<uint32_t>(WA+0x400*i+8)==id)w.put<uint8_t>(WA+0x400*i+mod::game::GameActor::Live,0);return true;};
        a.erase=[this](uint64_t map,int32_t slot){order.push_back("erase");w.put<uint32_t>(w.get<uint64_t>(map)+RouteEntry*uint64_t(slot),0);w.put<int32_t>(map+8,w.get<int32_t>(map+8)-1);};
        a.poke=[this](uint64_t at,const void* p,size_t n){order.push_back("poke");w.write(at,p,n);};return a;
    }
    WarriorApi wapi(){WarriorApi a;
        a.addRef=[this](uint64_t o){order.push_back("addref");w.put<uint32_t>(o+RefCount,w.get<uint32_t>(o+RefCount)+1);};
        a.release=[this](uint64_t o){++refReleases;order.push_back("unref");w.put<uint32_t>(o+RefCount,w.get<uint32_t>(o+RefCount)-1);};
        // The actor manager makes the unit and asks for the body stream: a new body object is linked.
        a.list=[this](uint64_t r){++lists;order.push_back("list");CHECK(r==WR);if(listThrows)throw std::runtime_error("list failed");
            w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,3);w.put(UnitList+16,WU);w.put<uint64_t>(WH+8,0x80ull<<52);w.put(WE+0x20,WB2);w.put(WB2,Image+0x3cfbc38);w.put(WB2+0x38,WEnt);};
        a.unlist=[this](uint64_t r){++unlists;order.push_back("unlist");CHECK(r==WR);w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,2);};
        a.registerWeapons=[this](const std::vector<uint64_t>& objects){++registers;order.push_back("register");if(!registerWorks)return;
            for(auto o:objects){const auto off=o==WProj?WeaponProjectileTable:WeaponTableCount;auto v=entries(off);v.push_back(o);table(off,v);}};
        a.unregisterWeapons=[this](const std::vector<uint64_t>& objects){++unregisters;order.push_back("unregister");for(auto o:objects)take(o==WProj?WeaponProjectileTable:WeaponTableCount,o);};
        a.streamOpen=[this](uint64_t object){++opens;order.push_back("stream");const auto cell=WStream+0x100*streamed.size();streamed.push_back(object);
            w.put(cell,cell+0x10);w.put(cell+0x10,cell+0x20);w.put<uint64_t>(cell+0x18,0);w.put<uint64_t>(cell+0x20+0x10,0x1234);w.put<uint64_t>(cell+0x20+0x20,0);return cell;};
        a.streamClose=[this](uint64_t){++closes;order.push_back("close");};
        a.promote=[this](uint64_t actor){++promotes;w.put<uint32_t>(actor+mod::game::GameActor::Lod,2);w.put<uint64_t>(actor+mod::game::GameActor::EntityWeak,WBody+0x20);};
        a.poke=[this](uint64_t at,const void* p,size_t n){order.push_back("poke");w.write(at,p,n);};
        // The streaming manager links the reference to the object's entry (found or made from its Location and UUID).
        a.link=[this](uint64_t ref,uint64_t object){++links;order.push_back("link");CHECK(ref==WR+BodyStream&&object==WB);w.put(WH,WE);};return a;}
    // The replay ends: the game takes the unit away and releases its body stream (the link stays). cleared: the unload
    // also clears the resource's own references, each giving its reference back (live 2026-11-23); unlinked: and the
    // stream's link.
    // deep: and the held objects' own references (live, second run).
    void clear(uint64_t at){const auto o=w.get<uint64_t>(at);if(!o)return;w.put<uint64_t>(at,0);w.put<uint32_t>(o+RefCount,w.get<uint32_t>(o+RefCount)-1);}
    void replayEnds(bool cleared=false,bool unlinked=false,bool deep=false){w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,2);w.put<uint64_t>(WH+8,0);
        if(cleared)for(uint64_t at:{0x60,0x68,0x70,0x80})clear(WR+at);
        if(deep)for(uint64_t at:{WL+0x20,WL+0x28,WB+0x38,WEnt+0x58,WComps,WComps+8})clear(at);
        if(unlinked)w.put<uint64_t>(WH,0);}
    // What the held objects name one level down: the low-LOD data's two effects, the entity resource's model and
    // two component resources.
    void nested(){uint64_t table=0x50000c0;
        for(auto o:{WFx1,WFx2,WModel,WK1,WK2}){typeObject(w,o,table,0x4c01240);table+=0x20;w.put<uint32_t>(o+RefCount,3);}
        w.put(WL+0x20,WFx1);w.put(WL+0x28,WFx2);w.put(WEnt+0x58,WModel);w.put<uint32_t>(WEnt+EntityComponents,2);w.put(WEnt+EntityComponents+8,WComps);w.put(WComps,WK1);w.put(WComps+8,WK2);}
    uint64_t slot(uint64_t at){return w.get<uint64_t>(WR+at);}
    void keep(){auto s=w.sampler();warriorKeep(s,Image,cmd("warriorkeep"),state,wapi(),log());}
    void restore(){auto s=w.sampler();warriorRestore(s,Image,state,wapi(),log());}
    void drop(){auto s=w.sampler();warriorDrop(s,Image,state,wapi(),log());}
    void body(){auto s=w.sampler();warriorBody(s,Image,api(),wapi(),state,log());}
    uint32_t refs(uint64_t o){return w.get<uint32_t>(o+RefCount);}
    void spawn(Command c=cmd("warriorat 1 10 20 30")){auto s=w.sampler();warriorAt(s,Image,c,api(),state,log());}
};
void warriors(){
    {WarriorWorld f;auto c=cmd("warriorat 1 10 20 30");c.yaw=90;f.spawn(c);CHECK(f.moves==1&&f.faced==90);}   // turned as asked
    // Made at the point: the path's first node is at the point during the request, and as it was after it.
    {WarriorWorld f;const Vec3 before=f.w.get<Vec3>(NodeB+NodePosition);f.spawn(cmd("warriorat 1 10 20 30"));
     CHECK(f.requests==1&&f.nodeAtRequest==(Vec3{10,20,30})&&f.w.get<Vec3>(NodeB+NodePosition)==before);}
    // Mod-owned patrol path: warriorat creates directly on c.patrolPath without querying world paths or poking nodes.
    {WarriorWorld f;const uint64_t OwnPath=Heap+0x34000,OwnArr=Heap+0x34200,OwnN0=Heap+0x34400,OwnN1=Heap+0x34600;
     typeObject(f.w,OwnPath,0x5000240,PatrolPathType);
     f.w.put<uint32_t>(OwnPath+PathNodes,2);f.w.put(OwnPath+PathNodeArray,OwnArr);
     f.w.put(OwnArr,OwnN0);f.w.put(OwnArr+8,OwnN1);
     const Vec3 p0{10,20,30},p1{25,20,30};f.w.put(OwnN0+NodePosition,p0);f.w.put(OwnN1+NodePosition,p1);
     const Vec3 worldBefore=f.w.get<Vec3>(NodeB+NodePosition);
     f.expectPath=OwnPath;auto c=cmd("warriorat 1 10 20 30");c.patrolPath=OwnPath;
     f.spawn(c);
     CHECK(f.requests==1&&f.requestedPath==OwnPath&&f.w.get<Vec3>(NodeB+NodePosition)==worldBefore);
     CHECK(std::find(f.order.begin(),f.order.end(),"paths")==f.order.end());
     CHECK(std::find(f.order.begin(),f.order.end(),"poke")==f.order.end());
     // Refuses a mod-owned path with fewer than 2 nodes or wrong RTTI.
     WarriorWorld g;const uint64_t BadPath=Heap+0x34000;
     typeObject(g.w,BadPath,0x5000240,PatrolPathType);g.w.put<uint32_t>(BadPath+PathNodes,1);
     g.expectPath=BadPath;auto bc=cmd("warriorat 1 10 20 30");bc.patrolPath=BadPath;g.spawn(bc);CHECK(!g.requests);}
    // Two battle resources loaded (several soldier eras, live hm1): without an address warriorat takes the keep's (each
    // era's load is handed over as the keep for its call); with no keep it cannot choose and refuses.
    {auto second=[](WarriorWorld& f){const uint64_t WU2=Heap+0x2f000,WR2=Heap+0x2f800;
        f.w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,4);f.w.put(UnitList+24,WU2);f.w.put(WU2,Image+mod::game::DSMuleGameActorUnit::Vtable);f.w.put(WU2+mod::game::GameActorUnit::Resource,WR2);
        typeObject(f.w,WR2,0x5000100,MuleResourceType);f.w.put<uint8_t>(WR2+0x58,4);};
     {WarriorWorld f;second(f);logged.clear();f.spawn();CHECK(f.requests==0&&logged.find("multiple battle warrior resources")!=std::string::npos);}
     {WarriorWorld f;f.keep();CHECK(f.state.kept&&f.state.kept->resource==WR);second(f);logged.clear();f.spawn();CHECK(f.requests==1&&logged.find("multiple battle")==std::string::npos);}}
    CHECK(cmd("humaninv").verb==Verb::HumanInv&&cmd("warriorrelease").verb==Verb::WarriorRelease);
    auto command=cmd("warriorat 1 1 2 3 0x20021000");CHECK(command.count==1&&command.address==WR&&command.hasAt);
    for(const auto* bad:{"warriorat 0 1 2 3","warriorat 8193 1 2 3","warriorat 1 1 2","warriorat 1 nan 2 3","warriorat 1 1 2 3 0x0","warriorat 1 1 2 3 1","humaninv 1","warriorrelease 0"})CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
    Gate g{true,true,true,false,false,true};CHECK(gate(g,command).empty());g.loaded=false;CHECK(!gate(g,command).empty());g.loaded=true;
    g.puppetProbe=false;CHECK(!gate(g,command).empty());g.puppetProbe=true;g.gameThread=false;CHECK(!gate(g,command).empty());g.gameThread=true;
    g.inEvent=true;g.riding=true;CHECK(!gate(g,command).empty());CHECK(gate(g,cmd("warriorrelease")).empty());CHECK(gate(g,cmd("humaninv")).empty());
    {WarriorWorld x;x.spawn();CHECK(x.requests==1&&x.moves==1&&x.state.owned.size()==1);
        CHECK(x.order==std::vector<std::string>({"paths","poke","request","poke","lookup","move"})); auto s=x.w.sampler();   // node 0 at the point for the request, then back
        // Array index 2, kind 1: actorOf finds the new actor by the class's index as the game does (it took the index as the
        // list position and missed it). Inventory uses the native lookup outside any replay.
        CHECK(actorOf(s,Image,(1u<<13)|64)!=0);logged.clear();humanInventory(s,Image,x.api(),{},log());
        CHECK(logged.find("matchesPool yes")!=std::string::npos&&logged.find("MuleType 4")!=std::string::npos);
        const auto before=x.w.pages;humanInventory(s,Image,x.api(),{},log());CHECK(before==x.w.pages);
        // What it reports is the game's own lookup's answer, not the mod's.
        x.badLookup=true;logged.clear();humanInventory(s,Image,x.api(),{},log());x.badLookup=false;CHECK(logged.find("matchesPool no/unknown")!=std::string::npos&&logged.find("matchesPool yes")==std::string::npos);
        warriorRelease(s,Image,x.api(),x.state,log());CHECK(x.state.owned.empty()&&x.releases==1&&listed(s,Image,(1u<<13)|64)<0&&mapSlot(s,Image+ReinforceRoutes,RouteEntry,(1u<<13)|64)<0);
        auto release=std::find(x.order.begin(),x.order.end(),"release"),erase=std::find(x.order.begin(),x.order.end(),"erase");CHECK(release<erase);
        x.spawn();CHECK(x.state.owned.size()==1&&x.requests==2);}
    {WarriorWorld x;x.moveThrows=true;x.spawn(cmd("warriorat 2 10 20 30"));CHECK(x.requests==1&&x.moves==2&&x.state.owned.size()==2);}   // a failed move loses no id
    {WarriorWorld x;x.w.put<uint8_t>(WR+0x58,3);x.spawn(cmd("warriorat 1 1 2 3 0x20021000"));CHECK(!x.requests);}
    {WarriorWorld x;x.w.put(WU,Image+0x1234);x.spawn(cmd("warriorat 1 1 2 3 0x20021000"));CHECK(!x.requests);}
    {WarriorWorld x;typeObject(x.w,WR,0x5000000,0x4c09999);x.spawn(cmd("warriorat 1 1 2 3 0x20021000"));CHECK(!x.requests);}
    {WarriorWorld x;x.w.put<uint64_t>(WR+0x60,0);x.spawn();CHECK(!x.requests);}
    {WarriorWorld x;x.w.put<uint64_t>(WR+0x68,0);x.spawn();CHECK(!x.requests);}   // no unit config: the setup reads it untested
    {WarriorWorld x;x.w.put<uint64_t>(WH+8,0);x.spawn();CHECK(!x.requests);}
    {WarriorWorld x;x.w.put(WA,Image+0x1234);x.spawn();CHECK(!x.requests);}
    {WarriorWorld x;x.w.put<uint8_t>(RM+mod::game::BtUnitResource::Original,0xab);x.spawn();CHECK(!x.requests);}
    {WarriorWorld x;x.w.put<int32_t>(WR+ResourceReinforceMax,0);x.spawn();CHECK(!x.requests);}
    {WarriorWorld x;typeObject(x.w,PathB,0x5000040,0x4c09999);x.spawn();CHECK(!x.requests);}
    {WarriorWorld x;x.state.owned.resize(MaxWarriors);x.spawn();CHECK(!x.requests);}   // the ledger's bound (MaxWarriors)
    {WarriorWorld x;auto c=command;c.at[0]=std::nan("");x.spawn(c);CHECK(!x.requests);}
    {WarriorWorld x;auto c=command;c.count=0;x.spawn(c);CHECK(!x.requests);}
    {WarriorWorld x;x.spawn();x.w.map(ReinforceCamps,Camps,CampEntry,{(1u<<13)|64});auto s=x.w.sampler();warriorRelease(s,Image,x.api(),x.state,log());CHECK(!x.releases&&x.state.owned.size()==1);}
    {WarriorWorld x;x.spawn(cmd("warriorat 1 1 2 3 0x12345678"));CHECK(!x.requests);}
    {WarriorWorld x;x.badLookup=true;x.spawn();CHECK(x.requests==1&&!x.moves&&x.state.owned.size()==1);}
    {WarriorWorld x;auto s=x.w.sampler();seen={};requestWarriors(s,Image,fakeReinforce,fakeFree,PathB,1,WR);CHECK(seen.resource==WR&&seen.config==WC&&seen.variation==WC&&seen.freed==1&&!seen.nullList&&!seen.camp);
        x.w.put<int32_t>(WR+ResourceReinforceMax,0);bool refused=false;seen={};try{requestWarriors(s,Image,fakeReinforce,fakeFree,PathB,1,WR);}catch(...){refused=true;}CHECK(refused&&!seen.calls);}
    {WarriorWorld x;x.spawn();x.state.owned[0].actor=WA+0x400;auto s=x.w.sampler();warriorRelease(s,Image,x.api(),x.state,log());CHECK(!x.releases&&x.state.owned.size()==1);}
    {WarriorWorld x;x.spawn();x.w.put<int32_t>(Image+ReinforceHashes,2);auto s=x.w.sampler();warriorRelease(s,Image,x.api(),x.state,log());CHECK(!x.releases&&x.state.owned.size()==1);}
    {WarriorWorld x;x.spawn();x.releaseFails=true;auto s=x.w.sampler();warriorRelease(s,Image,x.api(),x.state,log());CHECK(x.releases==1&&x.state.owned.size()==1&&listed(s,Image,(1u<<13)|64)>=0);}
    {WarriorWorld x;x.spawn();CHECK(x.state.world(0x1234,M,false)&&x.state.owned.empty());}
}
void warriorsKept(){
    CHECK(cmd("warriorkeep").verb==Verb::WarriorKeep&&cmd("warriorkeep 0x20021000").address==WR&&cmd("warriorkept").verb==Verb::WarriorKept
          &&cmd("warriorrestore").verb==Verb::WarriorRestore&&cmd("warriordrop").verb==Verb::WarriorDrop&&cmd("warriorbody").verb==Verb::WarriorBody);
    for(const auto* bad:{"warriorkeep 1","warriorkeep 0x0","warriorkeep 0x1 2","warriorkept 1","warriorrestore 1","warriordrop 1","warriorbody 1"})CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
    // The gate: all need the lab, the game thread and a loaded world; keep, restore and body not in an event or riding.
    Gate g{true,true,true,false,false,true};
    for(const auto* v:{"warriorkeep","warriorkept","warriorrestore","warriordrop","warriorbody"}){
        CHECK(gate(g,cmd(v)).empty());auto r=g;r.loaded=false;CHECK(!gate(r,cmd(v)).empty());r=g;r.puppetProbe=false;CHECK(!gate(r,cmd(v)).empty());r=g;r.gameThread=false;CHECK(!gate(r,cmd(v)).empty());}
    g.inEvent=true;CHECK(!gate(g,cmd("warriorkeep")).empty()&&!gate(g,cmd("warriorrestore")).empty()&&!gate(g,cmd("warriorbody")).empty());
    CHECK(gate(g,cmd("warriorkept")).empty()&&gate(g,cmd("warriordrop")).empty());
    {   // Keep in the replay: one reference on each object (the variation is the config object: once), the null low-LOD data left.
        WarriorWorld x;x.keep();CHECK(x.state.kept&&x.state.kept->resource==WR&&x.state.kept->held.size()==6&&x.state.kept->slots.size()==5&&x.state.kept->body==WB&&!x.state.kept->listed);
        CHECK(x.refs(WR)==4&&x.refs(WC)==4&&x.refs(WUC)==4&&x.refs(WEnt)==4&&x.refs(WB)==3&&x.refs(WL)==4);
        auto s=x.w.sampler();CHECK(warriorIntact(s,Image,*x.state.kept).empty());
        x.keep();CHECK(x.refs(WR)==4);   // kept already: no second reference
        logged.clear();warriorKeptRead(s,Image,x.state,log());CHECK(logged.find("intact")!=std::string::npos&&logged.find("(the held object)")!=std::string::npos&&logged.find("pool 4 live 0")!=std::string::npos);
        // A load forgets the ids, never the references.
        x.spawn();CHECK(x.state.owned.size()==1);x.state.world(0x9999,M,true);CHECK(x.state.owned.empty()&&x.state.kept);
        // The replay ends: unit gone, stream released; the kept objects are the same objects.
        x.replayEnds();CHECK(warriorIntact(s,Image,*x.state.kept).empty()&&bodyStream(s,WR)==1);
        x.spawn();CHECK(x.requests==1);   // no unit: refused before the request
        logged.clear();warriorKeptRead(s,Image,x.state,log());CHECK(logged.find("unit not loaded")!=std::string::npos&&logged.find("linked, not loaded")!=std::string::npos);
        // Restore in the world: listed once, the unit back, a new body object streamed; then warriorat works.
        x.restore();CHECK(x.lists==1&&x.state.kept->listed&&x.state.kept->manager==M&&bodyStream(s,WR)==2);
        CHECK(!x.links&&x.refs(WC)==4&&x.refs(WUC)==4&&x.refs(WL)==4);   // a linked stream and references as kept: nothing written
        x.restore();CHECK(x.lists==1);
        logged.clear();warriorKeptRead(s,Image,x.state,log());CHECK(logged.find("(a new object)")!=std::string::npos&&logged.find("listed by warriorrestore")!=std::string::npos);
        for(uint32_t i=0;i<4;++i)x.w.put<uint8_t>(WA+0x400*i+mod::game::GameActor::Live,0);
        x.w.lists({});x.w.put<uint64_t>(Routes,0);x.w.map(ReinforceRoutes,Routes,RouteEntry,{});
        x.spawn();CHECK(x.requests==2&&x.state.owned.size()==1);
        // Realization: still LOD 0 without a body while the stream is loaded: the unit update's promotion, once.
        logged.clear();x.body();CHECK(x.promotes==1&&logged.find("before: LOD 0")!=std::string::npos&&logged.find("; promoted")!=std::string::npos);
        x.body();CHECK(x.promotes==1);
        // Drop: refused with an owned warrior; then the unit goes before the references.
        x.drop();CHECK(x.state.kept&&!x.unlists&&!x.refReleases);
        warriorRelease(s,Image,x.api(),x.state,log());CHECK(x.state.owned.empty());
        x.w.put<uint8_t>(WA+0x400*2+mod::game::GameActor::Live,1);x.drop();CHECK(x.state.kept&&!x.unlists&&!x.refReleases);   // a live actor of the restored unit
        x.w.put<uint8_t>(WA+0x400*2+mod::game::GameActor::Live,0);x.order.clear();x.drop();
        CHECK(!x.state.kept&&x.unlists==1&&x.refReleases==6&&x.refs(WR)==3&&x.refs(WC)==3&&x.refs(WUC)==3&&x.refs(WEnt)==3&&x.refs(WB)==2&&x.refs(WL)==3);
        CHECK(!x.order.empty()&&x.order.front()=="unlist");}
    // Refusals of the keep: nothing referenced.
    {WarriorWorld x;x.w.put<uint32_t>(WEnt+RefCount,0);x.keep();CHECK(!x.state.kept&&x.refs(WR)==3&&x.refs(WC)==3&&x.refs(WEnt)==0);}
    {WarriorWorld x;x.w.put<uint64_t>(WR+0x68,0);x.keep();CHECK(!x.state.kept&&x.refs(WR)==3);}
    {WarriorWorld x;x.w.put<uint64_t>(WH+8,0);x.keep();CHECK(!x.state.kept&&x.refs(WR)==3);}             // body data not loaded
    {WarriorWorld x;x.replayEnds();x.keep();CHECK(!x.state.kept&&x.refs(WR)==3);}                          // no unit
    {WarriorWorld x;x.w.put<uint8_t>(WR+0x58,3);auto s=x.w.sampler();warriorKeep(s,Image,cmd("warriorkeep 0x20021000"),x.state,x.wapi(),log());CHECK(!x.state.kept&&x.refs(WR)==3);}
    // Same-object checks.
    {WarriorWorld x;x.keep();auto s=x.w.sampler();x.w.put(WUC,Image+0x7777);CHECK(!warriorIntact(s,Image,*x.state.kept).empty());
        x.replayEnds();x.restore();CHECK(!x.lists&&!x.state.kept->listed);                                   // a changed held object: not listed
        x.drop();CHECK(!x.state.kept&&x.refReleases==5&&x.refs(WUC)==4);}                                   // and not released
    {WarriorWorld x;x.keep();x.w.put<uint32_t>(WB+RefCount,0);x.spawn();CHECK(!x.requests);}               // warriorat on a kept resource that changed
    {WarriorWorld x;x.keep();x.replayEnds();x.w.put<uint8_t>(RM+mod::game::BtUnitResource::Original,0xab);x.restore();CHECK(!x.lists);}   // another unit carries the UUID
    {WarriorWorld x;x.keep();x.replayEnds();x.listThrows=true;bool threw=false;try{x.restore();}catch(...){threw=true;}CHECK(threw&&x.state.kept->listed);}
    {WarriorWorld x;x.restore();x.drop();CHECK(!x.lists&&!x.unlists&&!x.refReleases);}                     // nothing kept
    {WarriorWorld x;x.keep();x.restore();CHECK(!x.lists&&!x.state.kept->listed);x.drop();CHECK(!x.unlists&&x.refReleases==6);}   // the replay's own unit is never unlisted
    {WarriorWorld x;x.keep();x.spawn();x.drop();CHECK(x.state.kept&&!x.refReleases&&x.refs(WR)==4);}        // in the replay too: an owned warrior holds the keep
    {   // Live 2026-11-23: the replay's unload cleared the resource's own references; every held object stayed the same
        // object. warriorkept calls that restorable, warriorrestore sets each one again with a reference, warriordrop
        // nulls them again and gives the references back.
        WarriorWorld x;x.keep();auto s=x.w.sampler();x.replayEnds(true);
        CHECK(!x.slot(0x60)&&!x.slot(0x68)&&!x.slot(0x70)&&!x.slot(0x80)&&x.refs(WC)==2&&x.refs(WUC)==3&&x.refs(WL)==3);
        CHECK(warriorSame(s,Image,*x.state.kept).empty()&&warriorIntact(s,Image,*x.state.kept).rfind("restorable",0)==0);
        logged.clear();warriorKeptRead(s,Image,x.state,log());
        CHECK(logged.find("restorable: config (+0x60), unit config (+0x68), low-LOD data (+0x70), variation (+0x80) null after the unload")!=std::string::npos
              &&logged.find("names another")==std::string::npos&&logged.find("linked, not loaded")!=std::string::npos
              &&logged.find("unit config (+0x68) is null and its object 0x20029000 is held")!=std::string::npos);
        logged.clear();x.restore();
        CHECK(x.lists==1&&!x.links&&x.slot(0x60)==WC&&x.slot(0x68)==WUC&&x.slot(0x70)==WL&&x.slot(0x80)==WC&&x.refs(WC)==4&&x.refs(WUC)==4&&x.refs(WL)==4);
        CHECK(logged.find("unit config (+0x68) was null after the replay's unload: set to the held 0x20029000, references 3 -> 4")!=std::string::npos
              &&logged.find("made from the kept resource")!=std::string::npos&&warriorIntact(s,Image,*x.state.kept).empty());
        logged.clear();warriorKeptRead(s,Image,x.state,log());CHECK(logged.find(" intact")!=std::string::npos&&logged.find("(set by warriorrestore)")!=std::string::npos);
        x.restore();CHECK(x.lists==1&&x.refs(WC)==4);                                                        // again: nothing more is written
        x.spawn();CHECK(x.requests==1&&x.state.owned.size()==1);warriorRelease(s,Image,x.api(),x.state,log());CHECK(x.state.owned.empty());
        x.order.clear();logged.clear();x.drop();
        CHECK(!x.state.kept&&x.unlists==1&&x.order.front()=="unlist"&&!x.slot(0x60)&&!x.slot(0x68)&&!x.slot(0x70)&&!x.slot(0x80));
        CHECK(x.refReleases==10&&x.refs(WC)==1&&x.refs(WUC)==2&&x.refs(WL)==2&&x.refs(WR)==3&&logged.find("unit config (+0x68) null again, its reference on 0x20029000 given back")!=std::string::npos);}
    {   // A reference that names another object is never overwritten, and nothing else is written either.
        WarriorWorld x;x.keep();auto s=x.w.sampler();x.replayEnds(true);x.w.put(WR+0x68,WEnt);
        CHECK(warriorIntact(s,Image,*x.state.kept).find("names another object")!=std::string::npos);
        logged.clear();x.restore();CHECK(!x.lists&&!x.slot(0x60)&&x.slot(0x68)==WEnt&&!x.slot(0x70)&&x.refs(WC)==2&&x.refs(WUC)==3&&logged.find("names another object")!=std::string::npos);
        x.drop();CHECK(!x.state.kept&&x.refReleases==6&&x.slot(0x68)==WEnt&&x.refs(WEnt)==3);}
    {   // A cleared reference whose object is no longer held stays null: no unit.
        WarriorWorld x;x.keep();x.replayEnds(true);auto& held=x.state.kept->held;
        held.erase(std::remove_if(held.begin(),held.end(),[](const ArenaHold& h){return h.object==WL;}),held.end());
        x.restore();CHECK(!x.lists&&!x.slot(0x60)&&!x.slot(0x70)&&x.refs(WL)==3);}
    {   // A stream that lost its link is linked again from the held body data before the unit is made.
        WarriorWorld x;x.keep();auto s=x.w.sampler();x.replayEnds(true,true);CHECK(bodyStream(s,WR)==0);
        logged.clear();warriorKeptRead(s,Image,x.state,log());CHECK(logged.find("no link (warriorrestore links it again from the held body data)")!=std::string::npos);
        x.order.clear();logged.clear();x.restore();CHECK(x.links==1&&x.lists==1&&bodyStream(s,WR)==2&&logged.find("linked again from the held body data 0x20026000, now linked, not loaded")!=std::string::npos);
        CHECK(std::find(x.order.begin(),x.order.end(),"link")<std::find(x.order.begin(),x.order.end(),"list"));}
    {   // Live, second run: the unload also cleared the held objects' own references. The keep holds what they name
        // one level down; warriorkept lists each, warriorrestore sets each again, warriordrop nulls them again.
        WarriorWorld x;x.nested();x.keep();auto s=x.w.sampler();
        CHECK(x.state.kept&&x.state.kept->held.size()==11&&x.state.kept->slots.size()==10&&x.refs(WFx1)==4&&x.refs(WFx2)==4&&x.refs(WModel)==4&&x.refs(WK1)==4&&x.refs(WK2)==4);
        x.clear(WL+0x28);x.spawn();CHECK(!x.requests);x.w.put(WL+0x28,WFx2);x.w.put<uint32_t>(WFx2+RefCount,4);   // warriorat: no request while a recorded reference is null
        x.replayEnds(true,false,true);
        CHECK(!x.w.get<uint64_t>(WL+0x20)&&!x.w.get<uint64_t>(WB+0x38)&&!x.w.get<uint64_t>(WComps+8)&&x.refs(WFx1)==3&&x.refs(WEnt)==3);
        CHECK(warriorIntact(s,Image,*x.state.kept).find("variation (+0x80) null after the unload")!=std::string::npos&&warriorIntact(s,Image,*x.state.kept).find("; 6 reference(s) of the held objects null as well")!=std::string::npos);
        logged.clear();warriorKeptRead(s,Image,x.state,log());
        CHECK(logged.find("low-LOD data's necrosis effect (+0x28) is null and its object 0x20091000 is held")!=std::string::npos&&logged.find("entity resource's component 1 is null and its object 0x20094000 is held")!=std::string::npos
              &&logged.find("body entity resource (+0x38) is null and its object 0x2002a000 is held")!=std::string::npos);
        logged.clear();x.restore();
        CHECK(x.lists==1&&x.w.get<uint64_t>(WL+0x20)==WFx1&&x.w.get<uint64_t>(WL+0x28)==WFx2&&x.w.get<uint64_t>(WB+0x38)==WEnt&&x.w.get<uint64_t>(WEnt+0x58)==WModel
              &&x.w.get<uint64_t>(WComps)==WK1&&x.w.get<uint64_t>(WComps+8)==WK2&&x.refs(WFx1)==4&&x.refs(WEnt)==4&&x.refs(WK2)==4&&warriorIntact(s,Image,*x.state.kept).empty());
        CHECK(logged.find("low-LOD data's necrosis effect (+0x28) was null after the replay's unload: set to the held 0x20091000, references 3 -> 4")!=std::string::npos);
        CHECK(std::find(x.order.begin(),x.order.end(),"list")>std::find(x.order.rbegin(),x.order.rend(),"poke").base()-1);   // every write before the unit is made
        logged.clear();warriorKeptRead(s,Image,x.state,log());CHECK(logged.find("SPAWN warrior loaded body data 0x2002b000: entity resource (+0x38) 0x2002a000 (the held object")!=std::string::npos);
        logged.clear();x.drop();
        CHECK(!x.state.kept&&x.refReleases==21&&!x.w.get<uint64_t>(WL+0x20)&&!x.w.get<uint64_t>(WL+0x28)&&!x.w.get<uint64_t>(WB+0x38)&&!x.w.get<uint64_t>(WEnt+0x58)&&!x.w.get<uint64_t>(WComps)
              &&x.refs(WFx1)==2&&x.refs(WK1)==2&&x.refs(WEnt)==2&&logged.find("low-LOD data's annihilation effect (+0x20) null again, its reference on 0x20090000 given back")!=std::string::npos);}
    {   // A nested reference that names another object: refused before any write.
        WarriorWorld x;x.nested();x.keep();x.replayEnds(true,false,true);x.w.put(WL+0x28,WK1);
        logged.clear();x.restore();CHECK(!x.lists&&!x.slot(0x60)&&!x.w.get<uint64_t>(WL+0x20)&&x.w.get<uint64_t>(WL+0x28)==WK1&&logged.find("low-LOD data's necrosis effect (+0x28) names another object")!=std::string::npos);}
    {   // A component array the unload emptied: its elements are left alone, the rest is set and the unit made.
        WarriorWorld x;x.nested();x.keep();x.replayEnds(true,false,true);x.w.put<uint32_t>(WEnt+EntityComponents,0);
        x.restore();CHECK(x.lists==1&&!x.w.get<uint64_t>(WComps)&&!x.w.get<uint64_t>(WComps+8)&&x.refs(WK1)==3&&x.w.get<uint64_t>(WL+0x20)==WFx1);
        x.drop();CHECK(!x.state.kept&&x.refs(WK1)==2&&x.refs(WFx1)==2);}
    {   // A nested value that is not a counted engine object is not held and gets no slot.
        WarriorWorld x;x.nested();x.w.put<uint32_t>(WFx1+RefCount,0);x.keep();CHECK(x.state.kept&&x.state.kept->held.size()==10&&x.state.kept->slots.size()==9&&x.refs(WFx1)==0);}
    {WarriorWorld x;x.keep();x.replayEnds(true);x.w.put<uint64_t>(WR+BodyStream,0);x.restore();CHECK(!x.lists&&!x.slot(0x60));}   // no stream handle: the unit's start would read it
    {WarriorWorld x;x.w.put<uint64_t>(WR+0x70,0);x.spawn();CHECK(!x.requests);x.keep();CHECK(!x.state.kept&&x.refs(WR)==3);}      // no low-LOD data: the necrosis effect would read it
    // A new actor whose setup pointers are not the resource's is released at once.
    {WarriorWorld x;x.badSetup=true;x.spawn();CHECK(x.requests==1&&x.releases==1&&!x.moves&&x.state.owned.empty());auto s=x.w.sampler();CHECK(listed(s,Image,(1u<<13)|64)<0);}
    // Realization guards.
    {WarriorWorld x;x.spawn();x.w.put<uint64_t>(WH+8,0);x.body();CHECK(!x.promotes);}                       // warriorPool refuses without body data
    {WarriorWorld x;x.spawn();x.w.put<uint32_t>(WA+ActorFlags,0x1000);x.body();CHECK(!x.promotes);}        // the game keeps it without a LOD
    {WarriorWorld x;x.spawn();x.w.put<uint32_t>(WA+mod::game::GameActor::Lod,2);x.w.put<uint64_t>(WA+mod::game::GameActor::EntityWeak,WBody+0x20);x.body();CHECK(!x.promotes);}
    {WarriorWorld x;x.spawn();x.state.owned[0].id=(1u<<13)|65;x.body();CHECK(!x.promotes);}                              // not the actor this ledger made
    // The weapon ids a body needs (the crash of 2026-11-23: an id without a weapon parameter faults in the body's
    // weapon component when the unit's update realizes the actor).
    {WarriorWorld x;logged.clear();x.spawn();CHECK(x.requests==1&&x.moves==1&&x.actorIds()==std::vector<uint8_t>({7,9})&&logged.find("weapon ids of config 0x20025000 [0x7 0x9], weapon parameters 3; nothing missing")!=std::string::npos);}
    {WarriorWorld x;x.configIds({7,0x5c});logged.clear();x.spawn();CHECK(!x.requests&&logged.find("weapon id 0x5c (slot 1) names no weapon parameter")!=std::string::npos);}   // no request for an id without a parameter
    {WarriorWorld x;x.configIds({});x.spawn();CHECK(x.requests==1&&x.moves==1);x.w.put<uint8_t>(WPar+WeaponParameterId,3);x.spawn();CHECK(x.requests==1);}   // an empty list asks for id 0
    {WarriorWorld x;x.w.put<int32_t>(WC+ConfigWeaponIds,17);x.spawn();CHECK(!x.requests);}                    // not a plausible list
    {WarriorWorld x;x.w.put<uint64_t>(Image+WeaponSystemSlot,0);x.spawn();CHECK(!x.requests);}               // no weapon system
    {WarriorWorld x;typeObject(x.w,WPar+0x200,0x5000420,0x4c09999);logged.clear();x.spawn();CHECK(!x.requests&&logged.find("not of weapon parameters")!=std::string::npos);}   // the table is not of weapon parameters
    // A new actor whose own list has such an id is released at once; when the release fails it is held without a LOD.
    {WarriorWorld x;x.badWeapons=true;logged.clear();x.spawn();CHECK(x.requests==1&&x.releases==1&&!x.moves&&x.state.owned.empty()&&logged.find("actor+0x378 [0x5c 0x5c]")!=std::string::npos);}
    {WarriorWorld x;x.badWeapons=true;x.releaseFails=true;logged.clear();x.spawn();CHECK(x.requests==1&&!x.moves&&x.state.owned.size()==1&&x.w.get<uint8_t>(WA+ActorNoLod)==1&&logged.find("held without a LOD")!=std::string::npos);}
    {   // A kept config whose ids read differently after the unload: each new actor's list is set to the kept ids.
        WarriorWorld x;x.keep();CHECK(x.state.kept->weaponIdsRead&&x.state.kept->weaponIds==std::vector<uint8_t>({7,9})&&x.state.kept->config==WC);
        auto s=x.w.sampler();logged.clear();warriorKeptRead(s,Image,x.state,log());
        CHECK(logged.find("at the keep [0x7 0x9] (the same)")!=std::string::npos&&logged.find("SPAWN warrior realization ready")!=std::string::npos);
        x.replayEnds(true);x.configIds({0x5c,0x41});
        logged.clear();warriorKeptRead(s,Image,x.state,log());
        CHECK(logged.find("[0x5c 0x41], at the keep [0x7 0x9] (CHANGED)")!=std::string::npos&&logged.find("SPAWN warrior realization NOT ready")!=std::string::npos&&logged.find("no unit (warriorrestore makes it)")!=std::string::npos);
        x.restore();logged.clear();warriorKeptRead(s,Image,x.state,log());
        CHECK(logged.find("each new actor's list (actor+0x378) is set to the kept ids")!=std::string::npos&&logged.find("SPAWN warrior realization ready")!=std::string::npos);
        logged.clear();x.spawn();CHECK(x.requests==1&&x.moves==1&&x.state.owned.size()==1&&x.actorIds()==std::vector<uint8_t>({7,9})&&logged.find("(set to the kept ids)")!=std::string::npos);
        CHECK(x.w.get<uint8_t>(WCIds)==0x5c);                                                                 // the config's own storage is not written
        logged.clear();x.body();CHECK(x.promotes==1&&logged.find("actor's own [0x7 0x9]")!=std::string::npos);}
    {   // Kept ids that have no parameter here, or a config list of another length: refused before the request.
        WarriorWorld x;x.keep();x.replayEnds(true);x.configIds({0x5c,0x41});x.restore();x.w.put<uint8_t>(WPar+0x400+WeaponParameterId,3);
        logged.clear();x.spawn();CHECK(!x.requests&&logged.find("the weapon ids recorded at the keep [0x7 0x9]: weapon id 0x9 (slot 1) names no weapon parameter here")!=std::string::npos);}
    {WarriorWorld x;x.keep();x.replayEnds(true);x.configIds({7});x.restore();logged.clear();x.spawn();CHECK(!x.requests&&logged.find("another length")!=std::string::npos);}
    // warriorbody never promotes an actor whose list has an id without a parameter: it is held without a LOD.
    {WarriorWorld x;x.spawn();x.w.put<uint8_t>(WAIds+1,0x5c);logged.clear();x.body();CHECK(!x.promotes&&x.w.get<uint8_t>(WA+ActorNoLod)==1&&logged.find("warriorrelease now")!=std::string::npos);}
    // ---- Weapon parameters in the open world ----
    CHECK(cmd("warriorat 1 1 2 3 weapon=0x3b").weapon==0x3b&&cmd("warriorat 1 1 2 3 0x20021000 weapon=0x4f").weapon==0x4f&&cmd("warriorat 1 1 2 3").weapon==-1
          &&cmd("warriorkeep weapon=0x3b").weapon==0x3b&&cmd("warriorkeep 0x20021000 weapon=0x3").address==WR&&cmd("warriorrestore").mode==0);
    for(const auto* bad:{"warriorat 1 1 2 3 weapon=3b","warriorat 1 1 2 3 weapon=0x100","warriorat 1 1 2 3 weapon=0x","warriorat weapon=0x3b 1 1 2 3","warriorkept weapon=0x3b","warriorrestore entity","warriordrop entity"})CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
    // A weapon id whose parameter is incomplete (its magazine's projectile has no parameter) is refused like a missing one.
    {WarriorWorld x;x.weapons();x.spawn();CHECK(x.requests==1);}
    {WarriorWorld x;x.weapons();x.take(WeaponProjectileTable,WProj);logged.clear();x.spawn();CHECK(!x.requests&&logged.find("weapon id 0x7 (slot 0) has an incomplete weapon parameter: projectile id 0x9 of magazine 0x5 has no projectile parameter")!=std::string::npos);}
    {WarriorWorld x;x.weapons();x.take(WeaponAttackTable,WAtk);x.spawn();CHECK(!x.requests);}
    {WarriorWorld x;x.weapons();x.take(WeaponMagazineTable,WMag);x.spawn();CHECK(!x.requests);}
    {WarriorWorld x;x.weapons();x.w.put<int32_t>(WPar+0x200+ParameterParts,1);x.w.put(WPar+0x200+ParameterParts+8,WBytes);x.spawn();CHECK(!x.requests);}   // a part id without a parts parameter
    {   // Keep in the replay: the parameters of the config's ids and of id 0, the projectile, and what they name.
        WarriorWorld x;x.weapons();logged.clear();x.keep();auto& k=*x.state.kept;
        CHECK(k.weapons.size()==4&&k.zeroAtKeep&&x.refs(WPar+0x200)==4&&x.refs(WPar+0x400)==4&&x.refs(WPar)==4&&x.refs(WProj)==4&&x.refs(WWEnt)==4&&x.refs(WSnd)==4&&x.refs(WEntDef)==4&&k.weaponSlots.size()==4
              &&logged.find("weapon parameter 0x7 (BloodGrenadeLv1Extend) 0x200a0600 held, references 3 -> 4")!=std::string::npos);
        auto s=x.w.sampler();logged.clear();warriorKeptRead(s,Image,x.state,log());
        CHECK(logged.find("registered by the game")!=std::string::npos&&logged.find("usable as weapon=0xNN): [0x7 0x9 0x3]")!=std::string::npos&&logged.find("SPAWN warrior realization ready")!=std::string::npos);
        // In the replay the game has them registered: nothing registered, nothing unregistered.
        x.restore();CHECK(!x.registers&&x.w.get<uint64_t>(WPar+0x200+ParameterEntity)==WWEnt);x.drop();CHECK(!x.state.kept&&!x.unregisters&&x.has(WeaponTableCount,WPar+0x200)&&x.refs(WPar+0x200)==3&&x.refs(WSnd)==3);}
    {   // The world: the table lacks them and warriorat refuses. warriorrestore asks for each weapon's entity resource
        // again through a stream of its own and registers nothing that needs one; once the streams have loaded, a
        // second warriorrestore sets the loaded objects and registers the parameters the game's way; warriorat works;
        // warriordrop unregisters exactly those, takes the streamed objects out and closes the streams.
        WarriorWorld x;x.weapons();x.keep();x.replayEnds(true);x.weaponsUnload();auto s=x.w.sampler();
        logged.clear();warriorKeptRead(s,Image,x.state,log());
        CHECK(logged.find("weapon parameter 0x7 (BloodGrenadeLv1Extend) 0x200a0600: same object, references 4; in the table: MISSING (the restore registers the held one)")!=std::string::npos
              &&logged.find("entity resource (+0x80) 0x0 (held: 0x200a7000 vtable 0x5000580 references 3 components 0 (sound) model (+0x58) 0x0), no stream")!=std::string::npos&&logged.find("SPAWN warrior weapon entry 0x3 (AssaultRifleLv3) 0x200a0a00: entity resource (+0x80) 0x200aa000 vtable 0x50005c0 references 3 components 0 (sound) model (+0x58) 0x0; usable")!=std::string::npos
              &&logged.find("weapon id 0x7 (slot 0) names no weapon parameter")!=std::string::npos&&logged.find("(usable as weapon=0xNN): [0x3]")!=std::string::npos);
        x.order.clear();logged.clear();x.restore();
        CHECK(x.opens==2&&x.streamed==std::vector<uint64_t>({WWEnt,WEntDef})&&x.lists==1&&!x.has(WeaponTableCount,WPar+0x200)&&!x.has(WeaponTableCount,WPar+0x400)
              &&logged.find("is NOT registered yet: its entity resource has not streamed yet")!=std::string::npos&&logged.find("waiting for the weapon entity resource stream(s)")!=std::string::npos);
        x.restore();CHECK(x.opens==2&&!x.has(WeaponTableCount,WPar+0x200));       // still waiting: no second stream, nothing registered
        logged.clear();warriorKeptRead(s,Image,x.state,log());CHECK(logged.find("stream requested, not loaded")!=std::string::npos);
        x.spawn();CHECK(!x.requests);
        x.streamLoad();logged.clear();warriorKeptRead(s,Image,x.state,log());CHECK(logged.find("stream loaded 0x200b0000 (a new object): 0x200b0000 vtable 0x5000580 references 1 components 0 (sound) model (+0x58) 0x0, usable")!=std::string::npos);
        x.order.clear();logged.clear();x.restore();
        CHECK(x.has(WeaponTableCount,WPar+0x200)&&x.has(WeaponTableCount,WPar+0x400)&&x.has(WeaponProjectileTable,WProj)&&x.entries(WeaponTableCount).size()==4
              &&x.w.get<uint64_t>(WPar+0x200+ParameterEntity)==x.fresh(0)&&x.w.get<uint64_t>(WPar+0x400+ParameterEntity)==x.fresh(1)&&x.refs(x.fresh(0))==2
              &&x.w.get<uint64_t>(WPar+0x200+0xb8)==WSnd&&x.refs(WWEnt)==3
              &&logged.find("entity resource (+0x80) set to the streamed 0x200b0000 (a new object)")!=std::string::npos
              &&logged.find("registered with the game's loaded-objects handler (0x29281f0)")!=std::string::npos);
        const int registers=x.registers;x.restore();CHECK(x.registers==registers);   // once
        logged.clear();warriorKeptRead(s,Image,x.state,log());
        CHECK(logged.find("in the table: registered by the restore; complete; entity resource (+0x80) 0x200b0000 (the streamed object)")!=std::string::npos
              &&logged.find("weapon entity can be made")!=std::string::npos&&logged.find("(usable as weapon=0xNN): [0x3 0x7 0x9]")!=std::string::npos&&logged.find("SPAWN warrior realization ready")!=std::string::npos);
        x.spawn();CHECK(x.requests==1&&x.moves==1&&x.actorIds()==std::vector<uint8_t>({7,9}));warriorRelease(s,Image,x.api(),x.state,log());
        x.order.clear();x.drop();CHECK(!x.state.kept&&x.unregisters==1&&x.closes==2&&!x.has(WeaponTableCount,WPar+0x200)&&!x.has(WeaponTableCount,WPar+0x400)&&!x.has(WeaponProjectileTable,WProj)&&x.has(WeaponTableCount,WPar)&&x.has(WeaponTableCount,WWorld)
              &&std::find(x.order.begin(),x.order.end(),"unregister")<std::find(x.order.begin(),x.order.end(),"close")&&x.refs(x.fresh(0))==1&&!x.w.get<uint64_t>(WPar+0x200+ParameterEntity)
              &&x.refs(WPar+0x200)==3&&x.refs(WSnd)==1&&x.refs(WWEnt)==2&&!x.w.get<uint64_t>(WPar+0x200+0xb8));}
    {   // An entity resource the unload left set is taken out, the streamed object set in its place, and the held one
        // put back at the drop.
        WarriorWorld x;x.weapons();x.keep();x.replayEnds(true);x.weaponsUnload(false);x.restore();
        CHECK(!x.w.get<uint64_t>(WPar+0x200+ParameterEntity)&&x.refs(WWEnt)==4);x.streamLoad();x.restore();CHECK(x.w.get<uint64_t>(WPar+0x200+ParameterEntity)==x.fresh(0)&&x.has(WeaponTableCount,WPar+0x200));
        x.drop();CHECK(x.w.get<uint64_t>(WPar+0x200+ParameterEntity)==WWEnt&&x.refs(WWEnt)==3&&x.refs(x.fresh(0))==1&&x.closes==2);}
    {   // A stream that loads the held object itself, or an object without a model: the first is used, the second is not.
        WarriorWorld x;x.weapons();x.keep();x.replayEnds(true);x.weaponsUnload();x.restore();x.streamLoad(true);x.restore();
        CHECK(x.has(WeaponTableCount,WPar+0x200)&&x.w.get<uint64_t>(WPar+0x200+ParameterEntity)==WWEnt);x.spawn();CHECK(x.requests==1);}
    {WarriorWorld x;x.weapons();x.keep();x.replayEnds(true);x.weaponsUnload();x.restore();x.streamLoad(false,false);logged.clear();x.restore();
        CHECK(!x.has(WeaponTableCount,WPar+0x200)&&logged.find("cannot be used: its class (vtable 0x5000600) is not the held entity resource's (0x5000580)")!=std::string::npos);x.spawn();CHECK(!x.requests);}
    {   // The weapon entity (crash of 2026-11-24): a weapon id whose parameter has no entity resource, a hollow one, or
        // one the restore registered without the streamed object, is refused before the request.
        WarriorWorld x;x.w.put<uint64_t>(WPar+0x200+ParameterEntity,0);logged.clear();x.spawn();CHECK(!x.requests&&logged.find("its entity resource (+0x80) is null")!=std::string::npos);}
    {WarriorWorld x;x.w.put<uint32_t>(WEntDef+EntityComponents,2);x.w.put<uint64_t>(WEntDef+EntityComponents+8,WBytes+0x100);logged.clear();x.spawn();CHECK(!x.requests&&logged.find("its component resource 0 of 2 is null or not a counted object")!=std::string::npos);}
    {WarriorWorld x;x.w.put<uint32_t>(WEntDef+EntityComponents,1);x.w.put<uint64_t>(WEntDef+EntityComponents+8,WBytes+0x100);x.w.put<uint64_t>(WBytes+0x100,WEntDef);x.spawn();CHECK(x.requests==1);}   // sound components, no model: usable
    {WarriorWorld x;x.w.put<uint32_t>(WEntDef+RefCount,0);x.spawn();CHECK(!x.requests);}
    {WarriorWorld x;x.configIds({});x.w.put<uint64_t>(WPar+ParameterEntity,0);x.spawn();CHECK(x.requests==1);}   // id 0 is never equipped: no entity needed
    {WarriorWorld x;x.weapons();x.keep();x.replayEnds(true);x.weaponsUnload();x.restore();x.streamLoad();x.restore();x.w.put(WPar+0x200+ParameterEntity,WWEnt);logged.clear();x.spawn();
        CHECK(!x.requests&&logged.find("is not the object a stream of the restore has loaded")!=std::string::npos);}
    {   // A registration that does not show in the table is not believed; no request then.
        WarriorWorld x;x.weapons();x.keep();x.replayEnds(true);x.weaponsUnload();x.registerWorks=false;x.restore();x.streamLoad();logged.clear();x.restore();
        CHECK(logged.find("registration not verified")!=std::string::npos&&std::none_of(x.state.kept->weapons.begin(),x.state.kept->weapons.end(),[](const KeptWeapon& k){return k.registered;}));
        x.spawn();CHECK(!x.requests);x.drop();CHECK(!x.state.kept&&!x.unregisters&&x.closes==2);}
    {   // The unit's own weapon cannot be made and no weapon was named: the first default world weapon the table holds
        // complete with a loaded entity resource arms the warrior.
        WarriorWorld x;x.weapons();typeObject(x.w,WEnemy,0x50005e0,WeaponParameterType);x.w.put<uint8_t>(WEnemy+WeaponParameterId,0x4f);x.w.put(WEnemy+ParameterEntity,WEntDef);
        x.table(WeaponTableCount,{WPar,WPar+0x200,WPar+0x400,WWorld,WEnemy});x.keep();x.spawn();CHECK(x.requests==1&&x.actorIds()==std::vector<uint8_t>({7,9}));auto s=x.w.sampler();warriorRelease(s,Image,x.api(),x.state,log());
        x.replayEnds(true);x.weaponsUnload();x.restore();logged.clear();x.spawn();
        CHECK(x.requests==2&&x.actorIds()==std::vector<uint8_t>({0x4f,0x4f})&&logged.find("a world weapon chosen because the unit's own cannot be made here")!=std::string::npos&&logged.find("(set to a world weapon)")!=std::string::npos);
        warriorRelease(s,Image,x.api(),x.state,log());x.w.put<uint64_t>(WEnemy+ParameterEntity,0);x.spawn();CHECK(x.requests==2);}   // not one without an entity resource
    {   // A parameter that would be incomplete in the world (its magazine has no parameter there) is not registered.
        WarriorWorld x;x.weapons();x.keep();x.replayEnds(true);x.weaponsUnload();x.take(WeaponMagazineTable,WMag);x.restore();x.streamLoad();logged.clear();x.restore();
        CHECK(!x.has(WeaponTableCount,WPar+0x200)&&x.has(WeaponTableCount,WPar+0x400)&&logged.find("is NOT registered: it would be incomplete here: magazine id 0x5 has no magazine parameter")!=std::string::npos);x.spawn();CHECK(!x.requests);}
    {   // Id 0 had a parameter at the keep: the slots past the list ask for it, so it must have one in the world.
        WarriorWorld x;x.weapons();x.keep();x.replayEnds(true);x.weaponsUnload();x.restore();x.streamLoad();x.restore();x.take(WeaponTableCount,WPar);logged.clear();x.spawn();
        CHECK(!x.requests&&logged.find("weapon id 0x0 (asked for in every weapon slot past the list")!=std::string::npos);}
    // weapon=0xNN: every slot of each new actor's list set to a weapon the world table holds, with the same check.
    {WarriorWorld x;x.weapons();logged.clear();x.spawn(cmd("warriorat 1 10 20 30 weapon=0x3"));CHECK(x.requests==1&&x.moves==1&&x.actorIds()==std::vector<uint8_t>({3,3})&&logged.find("(set to the given weapon)")!=std::string::npos);}
    {WarriorWorld x;x.weapons();logged.clear();x.spawn(cmd("warriorat 1 10 20 30 weapon=0x5c"));CHECK(!x.requests&&logged.find("the given weapon 0x5c (RubberFixedGun): weapon id 0x5c (slot 0) names no weapon parameter")!=std::string::npos);}
    {WarriorWorld x;x.weapons();x.take(WeaponProjectileTable,WProj);x.spawn(cmd("warriorat 1 10 20 30 weapon=0x7"));CHECK(!x.requests);x.spawn(cmd("warriorat 1 10 20 30 weapon=0x3"));CHECK(x.requests==1);}   // the unit's own is incomplete, the given one is not
    {WarriorWorld x;x.weapons();x.configIds({});x.spawn(cmd("warriorat 1 10 20 30 weapon=0x3"));CHECK(!x.requests);}   // no list to set in place
    {   // The keep's fallback: used only when the unit's own weapon has no complete parameter in the world.
        WarriorWorld x;x.weapons();auto s=x.w.sampler();warriorKeep(s,Image,cmd("warriorkeep weapon=0x3"),x.state,x.wapi(),log());CHECK(x.state.kept&&x.state.kept->fallback==3);
        x.spawn();CHECK(x.requests==1&&x.actorIds()==std::vector<uint8_t>({7,9}));warriorRelease(s,Image,x.api(),x.state,log());
        x.replayEnds(true);x.weaponsUnload();x.registerWorks=false;x.restore();logged.clear();x.spawn();
        CHECK(x.requests==2&&x.actorIds()==std::vector<uint8_t>({3,3})&&logged.find("is set to [0x3 0x3] AssaultRifleLv3")!=std::string::npos);}
    {WarriorWorld x;x.weapons();auto s=x.w.sampler();warriorKeep(s,Image,cmd("warriorkeep weapon=0x5c"),x.state,x.wapi(),log());x.replayEnds(true);x.weaponsUnload();x.registerWorks=false;x.restore();logged.clear();x.spawn();
        CHECK(!x.requests&&logged.find("the keep's fallback weapon 0x5c")!=std::string::npos);}
    {WarriorWorld x;x.spawn();auto s=x.w.sampler();logged.clear();humanInventory(s,Image,x.api(),{},log(),&x.state.owned);CHECK(logged.find("owned yes")!=std::string::npos&&logged.find("unitConfig 0x20029000")!=std::string::npos);}
}
}
// Several fights at once (research/multiple-bosses.md): keyed requests with the census's rules, one fight ended by its
// id, the many-fights refusal of commands 1 and 4, keyed far fights sharing a territory without moving it, and the
// first fight's data held (C+0xc0) by the drop and the give-back.
constexpr uint64_t KeyedActors=Heap+0x30000,KeyedParam=Heap+0x31000;
void endRecord(World& w,uint32_t i){w.put<uint8_t>(Records+mod::game::CatcherRecord::Stride*uint64_t(i)+mod::game::CatcherRecord::Ended,1);}
struct Many {
    std::vector<uint32_t> ends,commands;bool reuse=false;
    // The request as the game makes it: a record appended (entity, id, type, territory, slot), C+0xc0 set by the first.
    CatcherApi api(World& w){
        CatcherApi a;
        a.running=[&w]{const int32_t n=w.get<int32_t>(C+mod::game::DSCatcherManager::RecordCount);for(int32_t i=0;i<n;++i)if(!w.get<uint8_t>(Records+mod::game::CatcherRecord::Stride*uint64_t(i)+mod::game::CatcherRecord::Ended))return true;return false;};
        a.cleared=[](const Vec3&){return false;};a.usable=[](uint64_t){return true;};
        a.request=[this,&w](const Vec3&,uint8_t type)->uint32_t{
            const int32_t n=w.get<int32_t>(C+mod::game::DSCatcherManager::RecordCount);
            if(reuse&&n)return w.get<uint32_t>(Records+mod::game::CatcherRecord::Id);   // no record of its own: an old fight's id
            const uint64_t at=Records+mod::game::CatcherRecord::Stride*uint64_t(n);const uint32_t id=(7u<<13)|uint32_t(n);
            w.put<uint64_t>(at,0x900020+0x1000*uint64_t(n));w.put<uint32_t>(at+mod::game::CatcherRecord::Id,id);w.put<uint8_t>(at+0x28,type);w.put<uint64_t>(at+0x30,T1);
            w.put<uint8_t>(at+mod::game::CatcherRecord::Ended,0);w.put<int32_t>(at+0x104,n);
            if(!n)w.put<uint64_t>(C+0xc0,territoryParameter(w.sampler(),T1,R1));
            w.put<uint8_t>(KeyedActors+0x100*uint64_t(n)+mod::game::GameActor::Live,1);
            w.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,n+1);w.put<uint64_t>(C+mod::game::DSCatcherManager::Picked,T1);return id;};
        a.mark=[](uint32_t){};a.command=[this](uint8_t k){commands.push_back(k);};
        a.find=[&w](uint32_t i)->uint64_t{const uint64_t x=KeyedActors+0x100*uint64_t(i&0x1fff);return w.get<uint8_t>(x+mod::game::GameActor::Live)?x:0;};
        // The release's own cleanup ends that fight's record (0x2a6ad30(C, id)).
        a.release=[&w](uint32_t i){w.put<uint8_t>(KeyedActors+0x100*uint64_t(i&0x1fff)+mod::game::GameActor::Live,0);endRecord(w,i&0x1fff);return true;};
        a.endOne=[this](uint32_t i){ends.push_back(i);};
        a.poke=[&w](uint64_t at,const void* from,size_t n){w.write(at,from,n);};
        return a;}
};
// T1's catcher unit U1 with a pool of `pool` actors, and T1's parameter resource (R1+0x60) so C+0xc0 names it.
void manyWorld(World& w,uint32_t pool){
    w.put<uint32_t>(U1+mod::game::GameActorUnit::ActorCount,pool);for(uint32_t i=0;i<pool;++i)w.put<uint64_t>(Pool1+8*i,KeyedActors+0x100*uint64_t(i));
    // As many entity slots (unit+0x250, from R+0x24) as actors, all free: each actor gets an entity (multiboss.h).
    w.put<int32_t>(U1+0x250,int32_t(pool));w.put<uint64_t>(U1+0x258,KeyedActors+0x2000);for(uint32_t i=0;i<pool;++i)w.put<uint8_t>(KeyedActors+0x2000+0x38*i+0x30,0);
    w.put<uint64_t>(R1+mod::game::BtUnitResource::Param,KeyedParam);w.put<float>(KeyedParam+ParamRange,300.f);
}
void removeRecords(World& w){w.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,0);w.put<uint64_t>(C+0xc0,0);}
void keyedFights(){
    {   // Parsing the keyed forms.
        auto c=cmd("catcherat 1100 2000 50 0 7");CHECK(c.keyed&&c.trap==7&&c.type==0);CHECK(!cmd("catcherat 1 2 3 0").keyed);
        c=cmd("catcherat_end 7 0xe001");CHECK(c.mode==7&&c.id==0xe001);CHECK(cmd("catcherat_end 102 57345").id==0xe001&&cmd("catcherat_end 7").id==mod::game::GameActor::NoActor);
        c=cmd("catcherfar 1 2 3 3 0 4");CHECK(c.keyed&&c.trap==4&&c.type==3&&c.mode==0);
        c=cmd("catcherfar_drop 0 4");CHECK(c.keyed&&c.trap==4&&c.mode==0);CHECK(!cmd("catcherfar_drop 1").keyed);}
    {   // catcherat ... K: two fights on one territory, a third and fourth, a fifth refused (the effect slots).
        World w;manyWorld(w,4);auto s=w.sampler();Many m;auto api=m.api(w);
        auto a=catcherAt(s,Image,cmd("catcherat 1100 2000 50 0 1"),api,log());CHECK(a.refused.empty()&&a.id==0xe000);
        auto old=catcherAt(s,Image,cmd("catcherat 1120 2000 50 0"),api,log());CHECK(!old.refused.empty()&&w.get<int32_t>(C+mod::game::DSCatcherManager::RecordCount)==1);   // unkeyed: still one fight
        auto b=catcherAt(s,Image,cmd("catcherat 1120 2000 50 0 2"),api,log());CHECK(b.refused.empty()&&b.id==0xe001);
        for(uint32_t k=3;k<=4;++k)CHECK(catcherAt(s,Image,cmd("catcherat 1100 2010 50 0 "+std::to_string(k)),api,log()).refused.empty());
        w.put<uint32_t>(U1+mod::game::GameActorUnit::ActorCount,5);w.put<uint64_t>(Pool1+32,KeyedActors+0x400);   // a free actor: the limit refuses, not the pool
        logged.clear();auto e=catcherAt(s,Image,cmd("catcherat 1100 2010 50 0 5"),api,log());
        CHECK(!e.refused.empty()&&e.refused.find("limit")!=std::string::npos&&w.get<int32_t>(C+mod::game::DSCatcherManager::RecordCount)==4);
        // One ended: command 1 / 4 would end all of them; 2 ID ends one, never with 0 or -1; 7 ID releases one.
        Made made;made.fights[1]={a,{1100,2000,50}};made.fights[2]={b,{1120,2000,50}};
        CHECK(!catcherEnd(s,Image,cmd("catcherat_end 1"),api,&a,nullptr,log())&&m.commands.empty());
        CHECK(!catcherEnd(s,Image,cmd("catcherat_end 4"),api,&a,nullptr,log())&&m.commands.empty());
        CHECK(made.byId(0xe001)==&made.fights[2]&&!made.byId(0xe009));
        CHECK(!catcherEnd(s,Image,cmd("catcherat_end 2 0xe001"),api,&a,nullptr,log())&&m.ends.empty());   // the id is not that fight's
        CHECK(catcherEnd(s,Image,cmd("catcherat_end 2 0xe001"),api,&made.byId(0xe001)->fight,nullptr,log())&&(m.ends==std::vector<uint32_t>{0xe001}));
        endRecord(w,1);m.ends.clear();
        CHECK(!catcherEnd(s,Image,cmd("catcherat_end 2 0xe001"),api,&b,nullptr,log())&&m.ends.empty());   // its record has ended
        CHECK(catcherEnd(s,Image,cmd("catcherat_end 7 0xe000"),api,&a,nullptr,log())&&!api.find(0xe000));
        made.forget(0xe000);CHECK(!made.byId(0xe000)&&made.fights.size()==1);
        // Another world (a Game Over, a load): every keyed fight forgotten.
        made.world(1);made.world(2);CHECK(made.fights.empty());}
    {   // A request that makes no record of its own (an old fight's id) is not a keyed fight.
        World w;manyWorld(w,4);auto s=w.sampler();Many m;auto api=m.api(w);
        CHECK(catcherAt(s,Image,cmd("catcherat 1100 2000 50 0 1"),api,log()).refused.empty());
        m.reuse=true;CHECK(!catcherAt(s,Image,cmd("catcherat 1100 2000 50 0 2"),api,log()).refused.empty());}
    {   // catcherfar ... K: two far fights on one kept territory; the second shares it and never moves it.
        World w;objects(w);manyWorld(w,2);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;Many m;auto api=m.api(w);
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,farApi,log());CHECK(st.kept.size()==1);
        auto a=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 0 0 1"),api,farApi,st,log());
        CHECK(a.refused.empty()&&st.keyed.count(1)&&!st.keyed[1].shared&&st.keyed[1].id==0xe000&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{7000,-400,12}));
        CHECK(!catcherFar(s,Image,cmd("catcherfar 7040 -400 12 0 0 1"),api,farApi,st,log()).refused.empty());          // key 1 is taken
        CHECK(!catcherFar(s,Image,cmd("catcherfar 7040 -400 12"),api,farApi,st,log()).refused.empty());                 // unkeyed: one at a time
        CHECK(!catcherFar(s,Image,cmd("catcherfar 9000 -400 12 0 0 2"),api,farApi,st,log()).refused.empty()&&!st.keyed.count(2));   // outside the radius
        auto b=catcherFar(s,Image,cmd("catcherfar 7040 -400 12 0 0 2"),api,farApi,st,log());
        CHECK(b.refused.empty()&&st.keyed.count(2)&&st.keyed[2].shared&&st.keyed[2].id==0xe001&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{7000,-400,12}));
        // The drops: never while a record runs on it, the owner not before the sharer, nor while C+0xc0 names its data.
        CHECK(!catcherFarDrop(s,Image,cmd("catcherfar_drop 0 2"),farApi,st,log())&&st.keyed.count(2));
        endRecord(w,0);endRecord(w,1);w.put<uint64_t>(C+0xc0,0);   // C+0xc0 aside: the sharer alone holds the owner's drop
        CHECK(!catcherFarDrop(s,Image,cmd("catcherfar_drop 0 1"),farApi,st,log())&&st.keyed.count(1)&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{7000,-400,12}));
        w.put<uint64_t>(C+0xc0,KeyedParam);
        CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop 0 2"),farApi,st,log())&&!st.keyed.count(2)&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{7000,-400,12}));
        logged.clear();CHECK(!catcherFarDrop(s,Image,cmd("catcherfar_drop 0 1"),farApi,st,log())&&logged.find("C+0xc0")!=std::string::npos);
        // The give-back keeps the first fight's data while C+0xc0 names it.
        size_t held=0;CHECK(giveBack(s,Image,st,farApi,AnyType,log(),&held)==0&&held==1&&st.kept.size()==1);
        {FarState alone=st;alone.keyed.clear();const int released=f.released;held=0;
         CHECK(giveBack(s,Image,alone,farApi,AnyType,log(),&held)==0&&held==1&&alone.kept.size()==1&&f.released==released);}
        removeRecords(w);
        CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop 1 1"),farApi,st,log())&&st.keyed.empty()&&st.kept.empty()&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));}
    {   // One stand-in scene record at a time: a keyed far fight never takes the one another far fight's territory names.
        World w;objects(w);manyWorld(w,2);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;Many m;auto api=m.api(w);
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,farApi,log());
        st.borrowed.active=true;st.borrowed.territory=T3;st.borrowed.standIn=true;w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene,0);
        CHECK(!catcherFar(s,Image,cmd("catcherfar 7000 -400 12 0 1 1"),api,farApi,st,log()).refused.empty()&&f.standIns==0&&!st.keyed.count(1));}
}
int main(){
    warriors();warriorsKept();keyedFights();
    {   // The lab's own verbs (spawners_lab.cpp, refused by a release build) and the ones the player build runs.
        for(const char* lab:{"humaninv","higgsinv","higgskeep","higgskept","higgsrestore","higgsdrop","warriorkeep","warriorkept","warriordrop",
                             "warriorrestore","warriorbody"}){auto c=parse(std::string(lab)+" run42","run42");CHECK(c&&labOnly(c->verb));}
        for(Verb v:{Verb::SceneFact,Verb::MissionCheck,Verb::MissionStart})CHECK(labOnly(v));
        for(Verb v:{Verb::CatcherAt,Verb::CatcherAtMove,Verb::CatcherAtEnd,Verb::MuleReinforce,Verb::MuleRelease,Verb::CatcherKeep,Verb::CatcherKept,
                    Verb::CatcherFar,Verb::CatcherFarDrop,Verb::CatcherKeepNear,Verb::ArenaKeep,Verb::ArenaDrop,Verb::ArenaRestore,Verb::GhostKeep,
                    Verb::WarriorAt,Verb::WarriorRelease,Verb::HiggsAt,Verb::HiggsRelease})CHECK(!labOnly(v));
    }
    {   // Parsing: the verbs, their values and ranges, the stamp.
        auto c=cmd("catcherat 668.5 252 -10");CHECK(c.verb==Verb::CatcherAt&&c.hasAt&&c.at[0]==668.5&&c.at[2]==-10&&c.type==AnyType);
        c=cmd("catcherat_move 1 2 3 1");CHECK(c.verb==Verb::CatcherAtMove&&c.type==1);
        c=cmd("catcherat_end 4");CHECK(c.verb==Verb::CatcherAtEnd&&c.mode==4);
        c=cmd("mulereinforce 3");CHECK(c.verb==Verb::MuleReinforce&&c.count==3&&!c.hasAt);
        c=cmd("mulereinforce 2 1437 216 30");CHECK(c.hasAt&&c.at[1]==216);
        c=cmd("mulerelease");CHECK(c.verb==Verb::MuleRelease&&c.mode==0);CHECK(cmd("mulerelease 1").mode==1);
        // A job trap's key: its MULEs and its cleanup.
        c=cmd("mulereinforce 2 1437 216 30 7");CHECK(c.hasAt&&c.trap==7);c=cmd("mulerelease 0 7");CHECK(c.mode==0&&c.trap==7&&!cmd("mulerelease 0").trap);
        for(const char* bad:{"catcherat 1 2","catcherat 1 2 3 5","catcherat 1 2 3 7","catcherat nan 2 3","catcherat 1 2 3e9","catcherat 1 2 x",
                             "catcherat_end 2","catcherat_end 3","catcherat_end","mulereinforce 0","mulereinforce 9","mulereinforce 2 1 2",
                             "mulerelease 2","mulerelease 0 x","mulerelease 0 1 2","mulereinforce 2 1 2 3 16777216","catcher 1 2 3","catcherat 1 2 3 8 0","catcherat_move 1 2 3 8 9","catcherat 1 2 3 8 9 1",
                             "catcherat_end 1 0xe001","catcherat_end 2 0","catcherat_end 7 0x1fffff","catcherat_end 102 0xzz","catcherat_end 2 0xffffffff"})
            CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
        CHECK(!parse("catcherat 1 2 3 other","run42")&&!parse("catcherat 1 2 3","run42"));}
    {   // The gate: lab files, game thread, world; never in an event or on a vehicle.
        Gate g{true,true,true,false,false};CHECK(gate(g).empty());
        g.puppetProbe=false;CHECK(gate(g).find("puppet_probe")!=std::string::npos);g.puppetProbe=true;
        g.gameThread=false;CHECK(!gate(g).empty());g.gameThread=true;
        g.inWorld=false;CHECK(!gate(g).empty());g.inWorld=true;
        g.inEvent=true;CHECK(gate(g).find("event")!=std::string::npos);g.inEvent=false;
        g.riding=true;CHECK(gate(g).find("vehicle")!=std::string::npos);
        // A trap's cleanup runs while riding or in an event too, in any loaded world; never in a load.
        g.inEvent=true;g.inWorld=false;g.loaded=true;
        for(const char* clean:{"catcherat_end 101","mulerelease 0 7"})CHECK(cleanup(cmd(clean))&&gate(g,cmd(clean)).empty());
        CHECK(!cleanup(cmd("mulereinforce 2"))&&!gate(g,cmd("mulereinforce 2")).empty()&&!gate(g,cmd("catcherat 1 2 3")).empty());
        g.loaded=false;CHECK(gate(g,cmd("catcherat_end 101")).find("loaded")!=std::string::npos);
        g.loaded=true;g.puppetProbe=false;CHECK(!gate(g,cmd("mulerelease")).empty());}
    {   // Reads: the units, the territories with their loaded units by resource UUID, the fight.
        World w;auto s=w.sampler();auto units=readUnits(s,Image);CHECK(units.size()==2&&units[1].vtable==mod::game::DSMuleGameActorUnit::Vtable&&units[1].live==2&&units[1].isDefault);
        auto all=readTerritories(s,Image,units);CHECK(all.size()==3&&all[0].unitLoaded&&all[0].unitFree==1&&!all[1].unitLoaded&&!all[2].unitLoaded&&all[2].type==2);
        CHECK(containing(all,{1100,2000,50},AnyType)==&all[0]&&!containing(all,{5000,5000,10},AnyType)&&!containing(all,{1100,2000,50},1));
        CHECK(movable(all,{0,0,0},AnyType)==&all[0]&&!movable(all,{0,0,0},2));
        CHECK(actorOf(s,Image,(1u<<13)|8)==Actors+0x100&&!actorOf(s,Image,(1u<<13)|10)&&!actorOf(s,Image,(1u<<13)|12)&&!actorOf(s,Image,mod::game::GameActor::NoActor));}
    {   // catcherat inside a loaded territory: the guards in the game's order, then the request and command 0's tail.
        World w;auto s=w.sampler();Calls k;auto r=catcherAt(s,Image,cmd("catcherat 1100 2000 50"),k.api(w),log());
        CHECK(r.refused.empty()&&r.id==0x2005&&r.territory==T1&&r.picked==T1&&!r.moved);
        CHECK((k.order==std::vector<std::string>{"running","cleared","usable","request","mark"}));
        // A fight already runs: refused before the second guard and the request.
        Calls a;a.running=true;a.cleared=true;r=catcherAt(s,Image,cmd("catcherat 1100 2000 50"),a.api(w),log());
        CHECK(r.refused.find("already runs")!=std::string::npos&&(a.order==std::vector<std::string>{"running"}));
        // Inside a cleared sphere: refused, no request.
        Calls b;b.cleared=true;r=catcherAt(s,Image,cmd("catcherat 1100 2000 50"),b.api(w),log());
        CHECK(r.refused.find("cleared")!=std::string::npos&&(b.order==std::vector<std::string>{"running","cleared"}));
        // Outside every territory, and inside one whose catcher unit is not loaded: refused, no request, nothing written.
        for(const char* where:{"catcherat 0 0 0","catcherat 5000 5000 10","catcherat 1100 2000 50 1"}){
            Calls o;r=catcherAt(s,Image,cmd(where),o.api(w),log());
            CHECK(!r.refused.empty()&&std::find(o.order.begin(),o.order.end(),"request")==o.order.end());}
        CHECK(w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));
        // The game's request made nothing: no tail.
        Calls n;n.id=mod::game::GameActor::NoActor;r=catcherAt(s,Image,cmd("catcherat 1100 2000 50"),n.api(w),log());
        CHECK(r.id==mod::game::GameActor::NoActor&&std::find(n.order.begin(),n.order.end(),"mark")==n.order.end());
        CHECK(r.refused.find("no catcher fight")!=std::string::npos);   // a trap that made no fight did not run: nothing to end
        // st2: a pick that took no territory returned id 0 and no record: no fight, no tail.
        Calls z;z.id=0;z.starts=false;r=catcherAt(s,Image,cmd("catcherat 1100 2000 50"),z.api(w),log());
        CHECK(r.id==mod::game::GameActor::NoActor&&std::find(z.order.begin(),z.order.end(),"mark")==z.order.end());}
    {   // catcherat_move where the game's territory check refuses the moved territory (no spawn points there): checked at
        // the point, put back, refused before the request.
        World w;auto s=w.sampler();Calls k;k.usable=false;auto r=catcherAt(s,Image,cmd("catcherat_move 7000 -400 12"),k.api(w),log());
        CHECK(!r.refused.empty()&&r.refused.find("spawn point")!=std::string::npos&&k.centreAtCall.empty());
        CHECK(k.centreAtCheck.size()==1&&k.centreAtCheck[0]==(Vec3{7000,-400,12})&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));}
    {   // catcherat_move: the nearest loaded territory is at the point for the call only, and put back whatever it returned.
        for(int how=0;how<3;++how){
            World w;auto s=w.sampler();Calls k;k.id=how==1?mod::game::GameActor::NoActor:0x2005;k.throws=how==2;CatcherResult r;bool threw=false;
            try{r=catcherAt(s,Image,cmd("catcherat_move 7000 -400 12"),k.api(w),log());}catch(const std::exception&){threw=true;}
            CHECK(k.centreAtCall.size()==1&&k.centreAtCall[0]==(Vec3{7000,-400,12}));
            CHECK(w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));
            CHECK(how==2?threw:(r.moved&&r.restored&&r.original==(Vec3{1000,2000,50})));}
        // Already inside a usable territory: nothing moved. No loaded territory of the type: refused.
        World w;auto s=w.sampler();Calls k;auto r=catcherAt(s,Image,cmd("catcherat_move 1100 2000 50"),k.api(w),log());CHECK(r.refused.empty()&&!r.moved);
        Calls whale;r=catcherAt(s,Image,cmd("catcherat_move 0 0 0 2"),whale.api(w),log());CHECK(!r.refused.empty()&&whale.centreAtCall.empty());
        // The guards come before any move.
        Calls busy;busy.running=true;r=catcherAt(s,Image,cmd("catcherat_move 7000 -400 12"),busy.api(w),log());CHECK(!r.refused.empty()&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));}
    {   // catcherat_end: 1 and 4 are the catcher command; 0 reads; a new cleared sphere is measured to the last point.
        World w;auto s=w.sampler();Calls k;auto api=k.api(w);
        api.command=[&](uint8_t m){k.commands.push_back(m);w.put<int32_t>(C+mod::game::DSCatcherManager::ClearedCount,2);w.put<float>(Spheres+16,7000);w.put<float>(Spheres+20,-400);w.put<float>(Spheres+28,280);};
        CatcherResult last;last.moved=true;last.original={1000,2000,50};last.id=0x2005;const Vec3 at{7000,-400,12};logged.clear();
        CHECK(!catcherEnd(s,Image,cmd("catcherat_end 0"),api,&last,&at,log())&&k.commands.empty());
        // Only the fight made here: none running, a fight of the game's own, or no fight made here: no command.
        CHECK(!catcherEnd(s,Image,cmd("catcherat_end 101"),api,&last,&at,log())&&k.commands.empty());
        w.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,1);w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,0);w.put<uint32_t>(Records+mod::game::CatcherRecord::Id,0x2009);
        CHECK(!catcherEnd(s,Image,cmd("catcherat_end 101"),api,&last,&at,log())&&k.commands.empty()&&logged.find("not running")!=std::string::npos);
        CHECK(!catcherEnd(s,Image,cmd("catcherat_end 1"),api,nullptr,&at,log())&&k.commands.empty());
        w.put<uint32_t>(Records+mod::game::CatcherRecord::Id,0x2005);
        CHECK(catcherEnd(s,Image,cmd("catcherat_end 1"),api,&last,&at,log()));CHECK((k.commands==std::vector<int>{1})&&logged.find("new cleared sphere at 7000.0,-400.0 r 0.0, 280.0 s left")!=std::string::npos&&logged.find(", 0 m from the last catcherat point")!=std::string::npos);}
    {   // catcherat_end 7 / 107: the fight's catcher actor released, the record ended by the game's own cleanup; verified.
        CHECK(cmd("catcherat_end 7").mode==EndRelease&&cmd("catcherat_end 107").mode==NoSphere+EndRelease&&cleanup(cmd("catcherat_end 107")));
        for(const char* bad:{"catcherat_end 6","catcherat_end 8","catcherat_end 106","catcherat_end 207"})CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
        const uint64_t Boss=0x7700000;const Vec3 at{7000,-400,12};
        struct Run {World w;Calls k;CatcherApi api;CatcherResult last;
            Run(){k.id=0xe001;k.spawn=Boss;w.put<uint8_t>(Boss+mod::game::GameActor::Live,1);w.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,1);w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,0);
                w.put<uint32_t>(Records+mod::game::CatcherRecord::Id,0xe001);last.id=0xe001;api=k.api(w);
                // The game's cleanup of a released catcher marks its record ended (0x29ff390 -> 0x2a6ad30).
                api.release=[this](uint32_t i){++k.releases;if((i&mod::game::GameActor::NoActor)!=0xe001)return false;w.put<uint8_t>(Boss+mod::game::GameActor::Live,0);w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);return true;};}};
        {Run r;auto s=r.w.sampler();logged.clear();CHECK(catcherEnd(s,Image,cmd("catcherat_end 7"),r.api,&r.last,&at,log()));
            CHECK(r.k.releases==1&&r.k.commands.empty()&&logged.find("release verified: catcher 0xe001 gone")!=std::string::npos);
            CHECK(readFight(s,Image).active==0);
            // Again: no active record of ours, nothing released twice.
            CHECK(!catcherEnd(s,Image,cmd("catcherat_end 7"),r.api,&r.last,&at,log())&&r.k.releases==1);}
        {Run r;auto s=r.w.sampler();CHECK(!catcherEnd(s,Image,cmd("catcherat_end 7"),r.api,nullptr,&at,log())&&r.k.releases==0);}          // no fight made here
        {Run r;auto s=r.w.sampler();r.w.put<uint32_t>(Records+mod::game::CatcherRecord::Id,0xe002);                                                        // the game's own fight
            CHECK(!catcherEnd(s,Image,cmd("catcherat_end 107"),r.api,&r.last,&at,log())&&r.k.releases==0);}
        {Run r;auto s=r.w.sampler();r.k.id=0x2005;r.last.id=0x2005;r.w.put<uint32_t>(Records+mod::game::CatcherRecord::Id,0x2005);                         // not a catcher unit's id
            r.api.release=[&](uint32_t){++r.k.releases;r.w.put<uint8_t>(Boss+mod::game::GameActor::Live,0);r.w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);return true;};
            logged.clear();CHECK(!catcherEnd(s,Image,cmd("catcherat_end 7"),r.api,&r.last,&at,log())&&r.k.releases==0&&logged.find("not a catcher unit")!=std::string::npos);}
        {Run r;auto s=r.w.sampler();r.w.put<uint8_t>(Boss+mod::game::GameActor::Live,0);                                                                     // the id names no actor
            CHECK(!catcherEnd(s,Image,cmd("catcherat_end 7"),r.api,&r.last,&at,log())&&r.k.releases==0);}
        {Run r;auto s=r.w.sampler();r.api.release=[&](uint32_t){++r.k.releases;return true;};logged.clear();                                // released, yet still there
            CHECK(!catcherEnd(s,Image,cmd("catcherat_end 7"),r.api,&r.last,&at,log())&&r.k.releases==1&&logged.find("NOT verified")!=std::string::npos);}
        {Run r;auto s=r.w.sampler();r.api.release=[&](uint32_t){++r.k.releases;return false;};
            CHECK(!catcherEnd(s,Image,cmd("catcherat_end 7"),r.api,&r.last,&at,log())&&r.k.releases==1);}
        {Run r;auto s=r.w.sampler();r.api.release=nullptr;CHECK(!catcherEnd(s,Image,cmd("catcherat_end 7"),r.api,&r.last,&at,log()));}
        // A load forgets the fight a command was sent to as well.
        {Made m;m.world(1);m.sent=CatcherResult{};m.world(2);CHECK(!m.sent);}
    }
    {   // catcherat_end 101/104: the spheres an end adds are taken out; one that was there stays though its timer ran on.
        for(const char* ok:{"catcherat_end 101","catcherat_end 104"})CHECK(cmd(ok).mode>100);
        for(const char* bad:{"catcherat_end 100","catcherat_end 102","catcherat_end 5"})CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
        World w;auto s=w.sampler();
        w.put<float>(Spheres,717.3f);w.put<float>(Spheres+4,252.4f);w.put<float>(Spheres+8,230.f);w.put<float>(Spheres+12,286.f);
        const auto before=clearedSpheres(s,Image);CHECK(before.size()==1);
        w.put<float>(Spheres+12,205.f);   // the old one counts down
        w.put<int32_t>(C+mod::game::DSCatcherManager::ClearedCount,3);
        w.put<float>(Spheres+16,800.f);w.put<float>(Spheres+20,100.f);w.put<float>(Spheres+24,230.f);w.put<float>(Spheres+28,300.f);
        w.put<float>(Spheres+32,-50.f);w.put<float>(Spheres+36,9.f);w.put<float>(Spheres+40,200.f);w.put<float>(Spheres+44,299.f);
        unsigned pokes=0;Poke poke=[&](uint64_t at,const void* from,size_t n){++pokes;w.write(at,from,n);};
        CHECK(removeNewSpheres(s,Image,before,poke)==2);
        auto now=clearedSpheres(s,Image);CHECK(now.size()==1&&now[0][0]==717.3f&&now[0][3]==205.f);
        pokes=0;CHECK(removeNewSpheres(s,Image,before,poke)==0&&!pokes);}   // nothing new: nothing written
    {   // The keep-clear window: written only in the world, waits out an event, ends for good at a load, a Game Over,
        // another porter or catcher manager, or after KeepClearMs.
        using S=KeepClear::Step;KeepClear::Look in;in.loaded=in.inWorld=true;in.porter=0x500;in.manager=C;
        KeepClear k;CHECK(k.step(in,0)==S::Off);
        k.arm({},in,1000);CHECK(k.on()&&k.step(in,2000)==S::Write);
        auto event=in;event.inWorld=false;CHECK(k.step(event,3000)==S::Wait&&k.on());
        auto load=in;load.loaded=load.inWorld=false;CHECK(k.step(load,4000)==S::Ended&&!k.on()&&k.step(in,5000)==S::Off);
        k.arm({},in,1000);auto other=in;other.porter=0x600;CHECK(k.step(other,2000)==S::Ended&&k.step(in,2100)==S::Off);
        k.arm({},in,1000);other=in;other.manager=C+8;CHECK(k.step(other,2000)==S::Ended);
        k.arm({},in,1000);CHECK(k.step(in,1000+KeepClearMs-1)==S::Write&&k.step(in,1000+KeepClearMs)==S::Ended);}
    {   // What the lines made, by trap: a trap's cleanup releases its own MULEs only; a load forgets every id and the fight.
        Made m;CHECK(!m.world(0x500));
        m.addMules(7,{1,2});m.addMules(9,{3});m.addMules(0,{4});CHECK(m.muleCount()==4);
        CHECK((m.takeMules(7)==std::vector<uint32_t>{1,2})&&m.muleCount()==2&&m.takeMules(7).empty());
        m.fight=CatcherResult{};m.point=Vec3{1,2,3};KeepClear::Look l;l.loaded=true;l.porter=0x500;m.keep.arm({},l,0);
        CHECK(!m.world(0x500)&&m.muleCount()==2&&m.fight);
        CHECK(m.world(0x700)&&!m.muleCount()&&!m.fight&&!m.point&&!m.keep.on()&&m.takeMules(9).empty());}
    {   // The reinforcement request always hands the game a real id list, no camp, a name; the list is freed by the game's free.
        seen=Seen{};auto ids=request(fakeReinforce,fakeFree,PathB,3);
        CHECK(seen.calls==1&&!seen.nullList&&!seen.camp&&seen.named&&ids.size()==3&&ids[0]==((1u<<13)|10)&&seen.freed==1);}
    {   // Room: free actors and ReinforceMaxCount less those made.
        World w;auto s=w.sampler();auto units=readUnits(s,Image);auto r=room(units);CHECK(r.unit&&r.free==2);
        w.put<int32_t>(U2+UnitReinforced,5);units=readUnits(s,Image);r=room(units);CHECK(r.free==1);
        w.put<int32_t>(U2+UnitReinforced,6);units=readUnits(s,Image);r=room(units);CHECK(!r.free&&!r.refused.empty());
        w.put<int32_t>(RM+ResourceReinforceMax,-1);units=readUnits(s,Image);r=room(units);CHECK(r.free==2);}
    {   // mulereinforce: the nearest path, at most the room, the new MULEs moved around the point.
        World w;auto s=w.sampler();MuleApi api;uint64_t used=0;uint32_t asked=0;std::vector<Vec3> moved;
        api.paths=[]{return std::vector<uint64_t>{PathA,PathB};};
        api.reinforce=[&](uint64_t path,uint32_t n){used=path;asked=n;std::vector<uint32_t> ids;for(uint32_t i=0;i<n;++i){ids.push_back((1u<<13)|(10+i));w.put<uint8_t>(Actors+0x100*(3+i)+mod::game::GameActor::Live,1);}return ids;};
        api.move=[&](uint64_t actor,const Vec3& at,float){moved.push_back(at);w.vec(actor+mod::game::GameActor::Place,at[0],at[1],at[2]);return true;};
        auto ids=muleReinforce(s,Image,cmd("mulereinforce 4 2000 2000 5"),api,std::nullopt,log());
        CHECK(used==PathB&&asked==2&&ids.size()==2&&moved.size()==2&&std::fabs(moved[0][0]-2000-RingMetres)<1e-9&&std::fabs(moved[1][0]-2000+RingMetres)<1e-9);
        // No room: refused before any call.
        w.put<int32_t>(U2+UnitReinforced,6);used=0;CHECK(muleReinforce(s,Image,cmd("mulereinforce 1"),api,Vec3{0,0,0},log()).empty()&&!used);}
    {   // The map hash is the crc32 instruction's and the probe finds what the game's insert placed.
#if defined(__x86_64__)
        if(__builtin_cpu_supports("sse4.2"))for(uint32_t id:{0u,1u,0x2005u,0x400au,0xffffffffu,0x1fffffu})CHECK(mapHash(id)==hardware(id));
#endif
        World w;auto s=w.sampler();std::vector<uint32_t> ids;for(uint32_t i=0;i<6;++i)ids.push_back((1u<<13)|(10+i));
        w.map(ReinforceRoutes,Routes,RouteEntry,ids);
        for(auto id:ids){int32_t slot=mapSlot(s,Image+ReinforceRoutes,RouteEntry,id);CHECK(slot>=0&&w.get<uint32_t>(Routes+RouteEntry*uint64_t(slot)+4)==id);}
        CHECK(mapSlot(s,Image+ReinforceRoutes,RouteEntry,(1u<<13)|99)==-1);}
    {   // mulerelease 0: released, the route entry erased, the three lists closed up; a camp's MULE and lists out of step are left.
        World w;auto s=w.sampler();const uint32_t mine=(1u<<13)|10,other=(1u<<13)|3,last=(1u<<13)|4,camp=(1u<<13)|11;
        w.lists({other,mine,last,camp});w.map(ReinforceRoutes,Routes,RouteEntry,{other,mine,last});w.map(ReinforceCamps,Camps,CampEntry,{camp});
        MuleApi api;std::vector<uint32_t> released;std::vector<int32_t> erased;
        api.release=[&](uint32_t id){released.push_back(id);return true;};
        api.erase=[&](uint64_t map,int32_t slot){CHECK(map==Image+ReinforceRoutes);erased.push_back(slot);w.put<uint32_t>(Routes+RouteEntry*uint64_t(slot),0);};
        api.poke=[&](uint64_t at,const void* from,size_t n){w.write(at,from,n);};
        const int32_t mineSlot=mapSlot(s,Image+ReinforceRoutes,RouteEntry,mine);
        auto kept=muleRelease(s,Image,cmd("mulerelease 0"),api,{mine,camp,(1u<<13)|77},log());
        CHECK((released==std::vector<uint32_t>{mine})&&(erased==std::vector<int32_t>{mineSlot})&&(kept==std::vector<uint32_t>{camp}));
        for(uint64_t head:{ReinforceIds,ReinforceHashes,ReinforceLifetimes})CHECK(w.get<int32_t>(Image+head)==3);
        CHECK(w.get<uint32_t>(Lists+4)==camp&&w.get<uint32_t>(Lists+8)==last&&w.get<uint32_t>(Lists+0x404)==0x1003&&listed(s,Image,mine)==-1);
        // Lists out of step: nothing touched.
        w.put<int32_t>(Image+ReinforceHashes,2);released.clear();
        kept=muleRelease(s,Image,cmd("mulerelease 0"),api,{last},log());CHECK(released.empty()&&(kept==std::vector<uint32_t>{last})&&w.get<int32_t>(Image+ReinforceIds)==3);
        // mulerelease 1: the lifetime of a tick, the game's expiry does the rest.
        World x;auto t=x.sampler();x.lists({other,mine});MuleApi b;b.poke=[&](uint64_t at,const void* from,size_t n){x.write(at,from,n);};
        b.release=[&](uint32_t){CHECK(false);return false;};
        kept=muleRelease(t,Image,cmd("mulerelease 1"),b,{mine},log());CHECK(x.get<float>(Lists+0x800+4)==ExpireSeconds&&x.get<float>(Lists+0x800)==-1.f&&kept.size()==1);}

    {   // Parsing the far verbs.
        auto c=cmd("catcherkeep");CHECK(c.verb==Verb::CatcherKeep&&c.type==AnyType);CHECK(cmd("catcherkeep 3").type==3);
        CHECK(cmd("catcherkept").verb==Verb::CatcherKept);
        c=cmd("catcherfar 10 -20 30 2");CHECK(c.verb==Verb::CatcherFar&&c.hasAt&&c.at[1]==-20&&c.type==2);CHECK(cmd("catcherfar 1 2 3").type==AnyType);
        CHECK(cmd("catcherfar_drop").mode==0&&cmd("catcherfar_drop 1").mode==1&&cmd("catcherfar_drop").verb==Verb::CatcherFarDrop);
        CHECK(cmd("catcherfar 1 2 3 8 1").mode==1&&cmd("catcherfar 1 2 3 1").mode==0&&cmd("catcherfar 1 2 3 3 2").mode==2);
        // path=keep|move|toward, anywhere after the verb, once; move by default.
        CHECK(cmd("catcherfar 1 2 3 3").path==PathMode::Move&&cmd("catcherfar 1 2 3 3 path=toward").path==PathMode::Toward);
        c=cmd("catcherfar path=keep 1 2 3 3 2 7");CHECK(c.path==PathMode::Keep&&c.keyed&&c.trap==7&&c.mode==2&&c.at[2]==3);
        CHECK(cmd("catcherfar 1 2 3 path=move").path==PathMode::Move&&std::string(pathName(PathMode::Toward))=="toward"&&JobPath==PathMode::Toward);
        CHECK(cmd("catcherfar 1 2 149 3 0 4 path=follow").path==PathMode::Follow&&cmd("catcherfar 1 2 149 3 0 4 path=route:1,2,3/4,5,6").route.size()==2);
        CHECK(cmd("catcherfar 1 2 149 3 0 4 path=hold").path==PathMode::Hold&&cmd("catcherfar 1 2 149 3 0 4 path=hold").trap==4&&std::string(pathName(PathMode::Hold))=="hold");
        for(const char* bad:{"catcherfar 1 2 3 3 path=up","catcherfar 1 2 3 3 path=keep path=move","catcherfar 1 2 3 3 path=","catcherfar 1 2 path=keep"})
            CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
        for(const char* bad:{"catcherkeep 5","catcherkeep 1 2","catcherkept 1","catcherfar 1 2","catcherfar 1 2 3 6","catcherfar_drop 2","catcherfar nan 1 2","catcherfar 1 2 3 8 3","catcherfar 1 2 3 8 1 0","catcherfar 1 2 3 8 1 1 1","catcherfar_drop 0 0","catcherfar_drop 0 1 2"})
            CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));}
    {   // catcherkeep: the nearest loaded territory of the type, one reference on it and on its unit resource, once.
        World w;objects(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);FarState st;
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,api,log());
        CHECK(st.kept.size()==1&&st.kept[0].territory==T1&&st.kept[0].resource==R1&&st.kept[0].type==0&&st.kept[0].vtable==TerrVtable-Image);
        CHECK(w.get<uint32_t>(T1+RefCount)==2&&w.get<uint32_t>(R1+RefCount)==2);
        catcherKeep(s,Image,cmd("catcherkeep 0"),Vec3{1100,2000,50},st,api,log());CHECK(st.kept.size()==1&&w.get<uint32_t>(T1+RefCount)==2);
        catcherKeep(s,Image,cmd("catcherkeep 2"),Vec3{1100,2000,50},st,api,log());CHECK(st.kept.size()==1);   // the whale's unit is not loaded
        catcherKeep(s,Image,cmd("catcherkeep"),std::nullopt,st,api,log());CHECK(st.kept.size()==1);
        CHECK(intact(s,Image,st.kept[0]).empty());
        w.put<uint64_t>(T1,Image+0x123);CHECK(!intact(s,Image,st.kept[0]).empty());w.put<uint64_t>(T1,TerrVtable);
        w.put<uint8_t>(R1+mod::game::BtUnitResource::Original,0x99);CHECK(!intact(s,Image,st.kept[0]).empty());}
    {   // catcherfar after the territory's file is gone: listed the game's way (its unit made), moved to the point, a spawn
        // point there for the check and the request only, then the territory stays borrowed until catcherfar_drop.
        World w;objects(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,farApi,log());unload(w);CHECK(!listings(s,Image,T1));
        // sf1: without a stand-in the null scene record is refused before the request, and the listing undone.
        Calls none;auto r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12"),none.api(w),farApi,st,log());
        CHECK(r.refused.find("scene record")!=std::string::npos&&none.centreAtCall.empty()&&f.lists==1&&f.unlists==1&&!listings(s,Image,T1)&&!f.points);
        CHECK(!w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene)&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50})&&!st.borrowed.active);
        o.clear();f.lists=f.unlists=0;
        Calls k;auto api=k.api(w);uint64_t sceneAtCall=0;
        auto request=api.request;api.request=[&](const Vec3& p,uint8_t t){sceneAtCall=w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene);return request(p,t);};
        r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 8 1"),api,farApi,st,log());
        CHECK(r.refused.empty()&&r.id==0x2005&&f.lists==1&&listings(s,Image,T1)==1&&!f.points);
        CHECK(sceneAtCall==StandIn&&f.standIns==1&&w.vec(StandIn+SceneRecordPosition)==(Vec3{7000,-400,12})&&w.get<float>(StandIn+SceneRecordRadius)==300.f);
        CHECK(k.centreAtCheck.size()==1&&k.centreAtCheck[0]==(Vec3{7000,-400,12})&&k.centreAtCall[0]==(Vec3{7000,-400,12}));
        CHECK(f.centreAtPoint.size()==1&&f.centreAtPoint[0]==(Vec3{7000,-400,12}));
        // The game's order: the guards first, the listing, the point around the check and the request, then command 0's tail.
        std::vector<std::string> all;for(auto& x:k.order)if(x=="running"||x=="cleared")all.push_back(x);
        CHECK((all==std::vector<std::string>{"running","cleared"})&&(o==std::vector<std::string>{"list","point","unpoint"}));
        CHECK(std::find(k.order.begin(),k.order.end(),"mark")!=k.order.end());
        CHECK(st.borrowed.active&&st.borrowed.listedHere&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{7000,-400,12})&&st.borrowed.original==(Vec3{1000,2000,50}));
        // A second far request while one territory is borrowed: refused before anything.
        Calls k2;auto r2=catcherFar(s,Image,cmd("catcherfar 0 0 0"),k2.api(w),farApi,st,log());CHECK(!r2.refused.empty()&&k2.order.empty()&&f.lists==1);
        // The drop waits for the fight to end, then puts the centre back and unlists it; 1 gives the references back.
        CHECK(!catcherFarDrop(s,Image,cmd("catcherfar_drop"),farApi,st,log())&&st.borrowed.active&&!f.unlists);
        w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);
        CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop 1"),farApi,st,log())&&!st.borrowed.active&&f.unlists==1&&!listings(s,Image,T1));
        CHECK(w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50})&&w.get<uint32_t>(T1+RefCount)==1&&w.get<uint32_t>(R1+RefCount)==1&&st.kept.empty());
        CHECK(!w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene));}   // the stand-in is gone with the listing
    {   // The territory check refuses even with the point: everything put back (centre, point, listing), no request.
        World w;objects(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,farApi,log());unload(w);
        Calls k;k.usable=false;auto r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 8 1"),k.api(w),farApi,st,log());
        CHECK(!r.refused.empty()&&k.centreAtCall.empty()&&!f.points&&f.unlists==1&&!listings(s,Image,T1)&&!st.borrowed.active&&!w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene));
        CHECK(w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));
        // The request makes no fight: put back too.
        Calls n;n.starts=false;r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 8 1"),n.api(w),farApi,st,log());
        CHECK(r.id==mod::game::GameActor::NoActor&&!f.points&&f.unlists==2&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50})&&!st.borrowed.active&&!w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene));
        // A throwing request: put back, then the fault goes on.
        Calls t;t.throws=true;bool threw=false;try{catcherFar(s,Image,cmd("catcherfar 7000 -400 12 8 1"),t.api(w),farApi,st,log());}catch(const std::exception&){threw=true;}
        CHECK(threw&&!f.points&&f.unlists==3&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));}
    {   // ghostkeep: a mod-owned copy of the kept octopus territory naming the resident ghost unit's resource (type 4).
        constexpr uint64_t UG=Heap+0x30000,RG=Heap+0x30800,PG=Heap+0x31000,BHG=Heap+0x31400,BEG=Heap+0x31800,BDG=Heap+0x31c00,Copy=Heap+0x40000,UG2=Heap+0x32000;
        auto ghost=[&](World& w){w.put<uint64_t>(UG,Image+0x3daf530);w.put<uint64_t>(UG+mod::game::GameActorUnit::Resource,RG);w.put<uint32_t>(UG+mod::game::GameActorUnit::ActorCount,1);w.put<uint32_t>(UG+mod::game::GameActorUnit::FirstId,20);
            w.put<uint64_t>(UG+mod::game::GameActorUnit::Actors,Pool3);w.put<uint64_t>(Pool3,Actor3);
            w.put<uint64_t>(RG,ResVtable);w.put<uint32_t>(RG+RefCount,1);w.put<uint8_t>(RG+mod::game::BtUnitResource::CatcherType,4);w.put<uint8_t>(RG+mod::game::BtUnitResource::Original,0x77);w.put<uint64_t>(RG+0x60,PG);
            w.put<uint64_t>(RG+0x38,BHG);w.put<uint64_t>(BHG,BEG);w.put<uint64_t>(BHG+8,uint64_t(0x80)<<52);w.put<uint64_t>(BEG+0x20,BDG);
            w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,3);w.put<uint64_t>(UnitList+16,UG);};
        struct Mem{int frees=0;uint64_t freed=0;};
        auto memory=[](World& w,FarApi& a,Mem& m){a.allocate=[](size_t){return Copy;};a.freeCopy=[&m](uint64_t at){++m.frees;m.freed=at;};(void)w;};
        {World w;objects(w);ghost(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);Mem m;memory(w,api,m);FarState st;
         CHECK(!ghostKeep(s,Image,st,api,log()));   // nothing kept to copy from
         catcherKeep(s,Image,cmd("catcherkeep 0"),Vec3{1100,2000,50},st,api,log());
         CHECK(ghostKeep(s,Image,st,api,log())&&st.kept.size()==2);
         const Kept& g=st.kept[1];
         CHECK(g.copy&&g.source==T1&&g.territory==Copy&&g.resource==RG&&g.type==4&&intact(s,Image,g).empty());
         CHECK(w.get<uint64_t>(Copy+mod::game::DSCatcherTerritoryLocator::Resource)==RG&&!w.get<uint64_t>(Copy+mod::game::DSCatcherTerritoryLocator::Param)&&!w.get<uint64_t>(Copy+mod::game::DSCatcherTerritoryLocator::Scene)&&w.get<uint64_t>(Copy)==TerrVtable);
         CHECK((w.get<uint32_t>(Copy+RefCount)&RefMask)==CopyRefs&&w.get<uint8_t>(Copy+mod::game::DSCatcherTerritoryLocator::UUID)==0xa1&&w.vec(Copy+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));
         CHECK(w.get<uint32_t>(RG+RefCount)==2&&w.get<uint32_t>(T1+RefCount)==2);
         CHECK(ghostKeep(s,Image,st,api,log())&&st.kept.size()==2);   // kept already
         static_assert(MaxKept>=5,"titan, whale, octopus, quad and the ghost's copy are kept at once (live pm1)");
         // The octopus template stays while the copy is; the copy is freed (not released), the ghost resource's reference given back.
         size_t held=0;giveBack(s,Image,st,api,0,log(),&held);CHECK(held==1&&st.kept.size()==2&&!m.frees);
         CHECK(giveBack(s,Image,st,api,AnyType,log())==1&&m.frees==1&&m.freed==Copy&&st.kept.size()==1&&st.kept[0].territory==T1&&w.get<uint32_t>(RG+RefCount)==1);
         CHECK(w.get<uint32_t>(Copy+RefCount)==(w.get<uint32_t>(Copy+RefCount)&~RefMask)+CopyRefs);   // never released to the engine
         logged.clear();const size_t last=giveBack(s,Image,st,api,AnyType,log());CHECK(last==1&&st.kept.empty());}
        {World w;objects(w);ghost(w);w.put<uint64_t>(UG2,Image+0x3daf530);w.put<uint64_t>(UG2+mod::game::GameActorUnit::Resource,RG);w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,4);w.put<uint64_t>(UnitList+24,UG2);
         auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);Mem m;memory(w,api,m);FarState st;
         catcherKeep(s,Image,cmd("catcherkeep 0"),Vec3{1100,2000,50},st,api,log());CHECK(!ghostKeep(s,Image,st,api,log())&&st.kept.size()==1);}   // two ghost units: which one
        {World w;objects(w);ghost(w);w.put<uint64_t>(UG+mod::game::GameActorUnit::Actors,Pool3);w.put<uint64_t>(Pool3,Actor3);w.put<uint8_t>(Actor3+mod::game::GameActor::Live,1);
         auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);Mem m;memory(w,api,m);FarState st;
         catcherKeep(s,Image,cmd("catcherkeep 0"),Vec3{1100,2000,50},st,api,log());CHECK(!ghostKeep(s,Image,st,api,log())&&st.kept.size()==1);}   // a ghost fight of the game's runs
        // A world change: the copy is forgotten with the far fights that borrow it and freed, never read or written.
        {World w;objects(w);ghost(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);Mem m;memory(w,api,m);FarState st;
         catcherKeep(s,Image,cmd("catcherkeep 0"),Vec3{1100,2000,50},st,api,log());CHECK(ghostKeep(s,Image,st,api,log()));
         Far far;far.active=true;far.territory=Copy;st.keyed[9]=far;Far other;other.active=true;other.territory=T1;st.keyed[10]=other;
         CHECK(!farWorld(s,Image,st,true,0x5000ull,C,log(),&api));
         CHECK(farWorld(s,Image,st,true,0x5000ull,C+0x100,log(),&api)&&m.frees==1&&st.kept.size()==1&&!st.keyed.count(9)&&st.keyed.count(10)&&w.get<uint32_t>(RG+RefCount)==1);}
    }
    {   // The empty emitter path guard: the stub tests the path's count (+0x90), returns the past-range answer with none,
        // otherwise jumps to the original; the call site and the function are pinned before anything is written.
        const auto b=emptyPathStub(0x1432d5440);
        CHECK(b.size()==60&&b[0]==0x83&&b[1]==0xb9&&b[2]==0x90&&b[3]==0&&b[6]==0);
        int32_t rel=0;std::memcpy(&rel,&b[9],4);CHECK(b[7]==0x0f&&b[8]==0x85&&13+rel==46&&b[46]==0xff&&b[47]==0x25);
        uint64_t target=0;std::memcpy(&target,b.data()+46+6,8);CHECK(target==0x1432d5440);
        CHECK(b[21]==0x74&&23+b[22]==29&&b[45]==0xc3);
        World w;auto s=w.sampler();CHECK(!emptyPathPins(s).empty());
        w.write(Image+PathSampleCall,PathSampleCallBytes.data(),5);w.write(Image+PathSample,PathSampleBytes.data(),16);s=w.sampler();CHECK(emptyPathPins(s).empty());
        w.put<uint8_t>(Image+PathSample+3,0x8c);s=w.sampler();CHECK(emptyPathPins(s).find("0x32d5440")!=std::string::npos);}
    {   // The natives' pins on the Xbox build: each table's own bytes pass there and its pinned bytes are refused; the pins of code the
        // build has inlined or split sit apart and are refused there; the pinned build's own pins stay for the pinned build.
        using namespace mod::spawners::detail;
        for(const auto* t:{&catcherPins(),&catcherXboxPins(),&mulePins(),&warriorPins(),&warriorXboxPins(),&missionPins(),&factPins(),&farPins(),&holdPins(),&higgsTable(),&emptyPathTable()})
            {CHECK(!t->empty());CHECK(mod::xboxpins::problems(*t).empty());}
        CHECK(mod::xboxpins::withXbox(catcherPins())>=3&&mod::xboxpins::withXbox(missionPins())==5&&mod::xboxpins::withXbox(warriorPins())>=5);
        for(const auto* t:{&catcherSteamPins(),&warriorSteamPins(),&factSteamPins(),&higgsSteamPins()})
            for(const auto& p:*t){
                CHECK(p.builds.size()==1&&p.builds[0].bytes.empty());
                auto img=std::make_unique<mod::fakexbox::Image>();auto q=p;q.builds.clear();img->put(q);   // its pinned bytes where the Xbox place is
                CHECK(!mod::codepins::compare(img->sampler,p).empty());}
        auto img=std::make_unique<mod::fakexbox::Image>();
        for(const auto* t:{&catcherPins(),&catcherXboxPins(),&mulePins(),&warriorPins(),&warriorXboxPins(),&missionPins(),&factPins(),&farPins(),&holdPins()})img->put(*t);
        CHECK(catcherProblems(img->sampler).empty()&&mulesProblems(img->sampler).empty()&&warriorProblems(img->sampler).empty());
        CHECK(missionProblems(img->sampler).empty()&&factProblems(img->sampler).empty()&&farProblems(img->sampler).empty()&&holdProblems(img->sampler).empty());
        // The emitter path guard on the Xbox build: its sampler's own bytes and a call that reaches that sampler.
        auto path=std::make_unique<mod::fakexbox::Image>();path->put(emptyPathTable());path->rip(PathSampleCall,1,5,PathSample);
        CHECK(emptyPathPins(path->sampler).empty());
        auto wrong=std::make_unique<mod::fakexbox::Image>();wrong->put(emptyPathTable());wrong->rip(PathSampleCall,1,5,PathSample+0x10);
        CHECK(!emptyPathPins(wrong->sampler).empty());
        // The pinned build's sampler bytes at the Xbox place are not that function: refused there.
        {auto steam=emptyPathTable();for(auto& p:steam)p.builds.clear();
         auto stand=std::make_unique<mod::fakexbox::Image>();stand->put(steam);stand->rip(PathSampleCall,1,5,PathSample);
         CHECK(!emptyPathPins(stand->sampler).empty());}
        // The mission lookup's first argument: the record table on the pinned build, the system itself on the Xbox build.
        World w;
        CHECK(missionRecords(w.sampler().base,0x1000)==0x1000+mod::game::DSMissionSystem::Records);
        CHECK(missionRecords(img->sampler.base,0x1000)==0x1000);
        // The fight end message: the vtable, the reason hash and the two parameters where the game's message has them.
        const auto m=endMessage(0x1122334455667788ull,0x3dc0213f,7,9);
        uint64_t v=0;uint32_t r=0,a1=0,b1=0;std::memcpy(&v,m.data(),8);std::memcpy(&r,m.data()+0x10,4);std::memcpy(&a1,m.data()+0x18,4);std::memcpy(&b1,m.data()+0x20,4);
        CHECK(m.size()==0x28&&v==0x1122334455667788ull&&r==0x3dc0213f&&a1==7&&b1==9);
        // The LOD finish done by hand: nothing without the flag byte, +0x24 = 2 only when the actor's virtual says so.
        {alignas(8) uint8_t actor[0x30]{};int calls=0;
         lodFinishXbox(actor,[&](uint8_t*){++calls;return true;});CHECK(calls==0&&actor[0x24]==0);
         actor[0x20]=1;lodFinishXbox(actor,[&](uint8_t*){++calls;return false;});CHECK(calls==1&&actor[0x24]==0);
         lodFinishXbox(actor,[&](uint8_t*){++calls;return true;});CHECK(calls==2&&actor[0x24]==2);}
        // The fight with an id: the record's id at +0x20, the fight 0x20 before the record's first pointer; none, or an unset one, is none.
        {std::vector<uint8_t> records(FightStride*3);auto put=[&](int i,uint32_t id,uint64_t first){std::memcpy(&records[FightStride*i+FightId],&id,4);std::memcpy(&records[FightStride*i],&first,8);};
         put(0,5,0x9020);put(1,6,0);put(2,7,0xa020);
         alignas(8) uint8_t manager[0x100]{};const int32_t n=3;const uint64_t array=uint64_t(records.data());
         std::memcpy(manager+FightCount,&n,4);std::memcpy(manager+FightArray,&array,8);
         CHECK(fightById(uint64_t(manager),5)==0x9000&&fightById(uint64_t(manager),7)==0xa000);
         CHECK(fightById(uint64_t(manager),6)==0&&fightById(uint64_t(manager),8)==0);}
        // The collection add the Xbox build has inline: the reference, the growth, the store, the count, and the stale index freed.
        {alignas(8) uint8_t c[0x28]{};std::vector<uint64_t> refs,released,freed;std::vector<size_t> grown;size_t have=0;
         auto add=[&](uint64_t o){return collectionAdd(c,o,[&](uint64_t x){refs.push_back(x);},[&](uint64_t x){released.push_back(x);},
             [&](uint64_t old,size_t bytes){grown.push_back(bytes);auto* n=new uint64_t[bytes/8]();if(old){std::memcpy(n,reinterpret_cast<void*>(old),have*8);delete[] reinterpret_cast<uint64_t*>(old);}return uint64_t(n);},
             [&](uint64_t x){freed.push_back(x);});};
         auto count=[&]{int32_t x;std::memcpy(&x,c+0x18,4);return x;};auto cap=[&]{int32_t x;std::memcpy(&x,c+0x1c,4);return x;};
         auto at=[&](int i){uint64_t d,x;std::memcpy(&d,c+0x20,8);std::memcpy(&x,reinterpret_cast<void*>(d+8*i),8);return x;};
         CHECK(add(0x111)&&count()==1&&cap()==3&&at(0)==0x111&&refs==std::vector<uint64_t>{0x111}&&grown==std::vector<size_t>{24});have=1;
         const uint64_t index=0x4242,stale=5;std::memcpy(c+0x10,&index,8);std::memcpy(c+8,&stale,8);
         CHECK(add(0x222)&&count()==2&&at(1)==0x222&&at(0)==0x111&&grown.size()==1);have=2;
         uint64_t i0,i1;std::memcpy(&i0,c+8,8);std::memcpy(&i1,c+0x10,8);CHECK(i0==0&&i1==0&&freed==std::vector<uint64_t>{0x4242});
         CHECK(add(0x333)&&add(0x444)&&count()==4&&cap()==6&&grown.size()==2&&grown[1]==48&&at(3)==0x444&&at(0)==0x111&&refs.size()==4);
         uint64_t d;std::memcpy(&d,c+0x20,8);delete[] reinterpret_cast<uint64_t*>(d);
         // A growth that fails gives the reference back and adds nothing.
         alignas(8) uint8_t e[0x28]{};std::vector<uint64_t> back;
         CHECK(!collectionAdd(e,0x555,[](uint64_t){},[&](uint64_t x){back.push_back(x);},[](uint64_t,size_t){return uint64_t(0);},[](uint64_t){})&&back==std::vector<uint64_t>{0x555});}
    }
    {   // A titan or whale trap's cleanup gives back the kept references of its own type only.
        World w;objects(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,farApi,log());CHECK(st.kept.size()==1);
        const uint8_t own=uint8_t(st.kept[0].type),other=uint8_t(own==3?2:3);
        CHECK(giveBack(s,Image,st,farApi,other,log())==0&&st.kept.size()==1&&!f.released);
        CHECK(giveBack(s,Image,st,farApi,own,log())==1&&st.kept.empty()&&f.released==2);}
    {   // A kept territory that is no longer the object kept (its file freed it): refused, nothing listed, never released.
        World w;objects(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,farApi,log());unload(w);w.put<uint64_t>(T1,0xdeadbeef);
        Calls k;auto r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12"),k.api(w),farApi,st,log());
        CHECK(!r.refused.empty()&&!f.lists&&k.centreAtCall.empty());
        CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop 1"),farApi,st,log())&&!f.released&&st.kept.empty());
        // Nothing kept, or none of the type: refused.
        FarState none;r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12"),k.api(w),farApi,none,log());CHECK(r.refused.find("catcherkeep")!=std::string::npos);}
    {   // sf4: a whale or titan territory away from its arena is refused even with a stand-in (unlisted at once); 2 tries.
        World w;objects(w);w.put<uint8_t>(R1+mod::game::BtUnitResource::CatcherType,3);w.put<uint64_t>(R1+mod::game::BtUnitResource::Param,Param);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;
        catcherKeep(s,Image,cmd("catcherkeep 3"),Vec3{1100,2000,50},st,farApi,log());unload(w);CHECK(st.kept.size()==1&&st.kept[0].type==3);
        Calls k;auto r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 3 1"),k.api(w),farApi,st,log());
        CHECK(r.refused.find("away from its arena")!=std::string::npos&&k.centreAtCall.empty()&&f.unlists==1&&!listings(s,Image,T1)&&!f.standIns&&!st.borrowed.active);
        Calls t;t.id=(7u<<13)|16;t.spawn=Actor3;r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 3 2"),t.api(w),farApi,st,log());
        CHECK(r.refused.empty()&&t.centreAtCall.size()==1&&f.standIns==1&&st.borrowed.active&&w.get<uint64_t>(Actor3+ActorParameter)==Param);}
    {   // ak2: a titan with its arena scene as its record (arenarestore) still needs its body data loaded.
        World w;objects(w);w.put<uint8_t>(R1+mod::game::BtUnitResource::CatcherType,3);w.put<uint64_t>(R1+mod::game::BtUnitResource::Param,Param);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;
        catcherKeep(s,Image,cmd("catcherkeep 3"),Vec3{1100,2000,50},st,farApi,log());   // still listed, scene record set
        Calls k;auto r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 3"),k.api(w),farApi,st,log());
        CHECK(r.refused.find("body data")!=std::string::npos&&k.centreAtCall.empty()&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));
        const uint64_t H=Heap+0x1c000,Entry=Heap+0x1c400,Body=Heap+0x1c800;
        w.put<uint64_t>(R1+0x38,H);w.put<uint64_t>(H,Entry);w.put<uint64_t>(H+8,uint64_t(0xf9)<<52);w.put<uint64_t>(Entry+0x20,Body);
        // A loaded link that names no body object (a handle read after a load): still refused.
        Calls k1;k1.id=7u<<13;k1.spawn=Actors;r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 3"),k1.api(w),farApi,st,log());
        CHECK(r.refused.find("body data")!=std::string::npos&&k1.centreAtCall.empty()&&!st.borrowed.active);
        w.put<uint64_t>(Body,Image+0x3cfbc38);w.put<uint32_t>(Body+RefCount,1);
        Calls k2;k2.id=7u<<13;k2.spawn=Actors;r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 3"),k2.api(w),farApi,st,log());CHECK(r.refused.empty()&&k2.centreAtCall.size()==1);}
    {   // The game unlisted the borrowed territory itself: the drop does not unlist it a second time.
        World w;objects(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,farApi,log());unload(w);
        Calls k;auto r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12 8 1"),k.api(w),farApi,st,log());CHECK(r.refused.empty()&&st.borrowed.listedHere);
        w.put<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount,w.get<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount)-1);CHECK(!listings(s,Image,T1));
        w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop"),farApi,st,log())&&!f.unlists&&!st.borrowed.active);}
    {   // Still listed (its BT area loaded): borrowed without listing, and the drop does not unlist what the game listed.
        World w;objects(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto farApi=f.api(w,o);FarState st;
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,farApi,log());
        Calls k;auto r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12"),k.api(w),farApi,st,log());
        CHECK(r.refused.empty()&&!f.lists&&st.borrowed.active&&!st.borrowed.listedHere);
        w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop"),farApi,st,log())&&!f.unlists&&listings(s,Image,T1)==1);
        // The guards: a running fight refuses before any listing or move.
        Calls busy;busy.running=true;r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12"),busy.api(w),farApi,st,log());
        CHECK(!r.refused.empty()&&(busy.order==std::vector<std::string>{"running"})&&w.vec(T1+mod::game::DSCatcherTerritoryLocator::Centre)==(Vec3{1000,2000,50}));
        Calls inside;inside.cleared=true;r=catcherFar(s,Image,cmd("catcherfar 7000 -400 12"),inside.api(w),farApi,st,log());
        CHECK(!r.refused.empty()&&inside.centreAtCall.empty());}
    {   // scenefact: only a mission scene resource's BooleanFact; 2 reads, 0/1 set through the game's call and read back.
        auto c=cmd("scenefact 0x1c32828f100 2");CHECK(c.verb==Verb::SceneFact&&c.address==0x1c32828f100ull&&c.mode==2);
        for(const char* bad:{"scenefact 1c32828f100 1","scenefact 0x 1","scenefact 0x0 1","scenefact 0x12 3","scenefact 0x12","scenefact 0xzz 1","scenefact 0x12345678901234567 1"})
            CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
        World w;auto s=w.sampler();const uint64_t Mission=Heap+0x18000,Fact=Heap+0x18800;
        w.put<uint64_t>(Mission,Image+MissionSceneVtable);w.put<uint64_t>(Mission+ActivationFact,Fact);w.put<uint64_t>(Fact,Image+BooleanFactVtable);
        bool value=false;int sets=0;FactApi api;api.get=[&](uint64_t f){CHECK(f==Fact);return value;};api.set=[&](uint64_t f,bool v){CHECK(f==Fact);value=v;++sets;};
        logged.clear();
        CHECK(sceneFact(s,Image,cmd("scenefact 0x"+[&]{std::ostringstream o;o<<std::hex<<Mission;return o.str();}()+" 2"),api,log())&&!sets);
        const std::string m=[&]{std::ostringstream o;o<<"0x"<<std::hex<<Mission;return o.str();}();
        CHECK(sceneFact(s,Image,cmd("scenefact "+m+" 1"),api,log())&&sets==1&&value&&logged.find("reads 1 now")!=std::string::npos);
        CHECK(sceneFact(s,Image,cmd("scenefact "+m+" 0"),api,log())&&sets==2&&!value);
        w.put<uint64_t>(Fact,Image+0x1234);CHECK(!sceneFact(s,Image,cmd("scenefact "+m+" 1"),api,log())&&sets==2);   // not a BooleanFact
        w.put<uint64_t>(Fact,Image+BooleanFactVtable);w.put<uint64_t>(Mission,Image+0x4321);
        CHECK(!sceneFact(s,Image,cmd("scenefact "+m+" 1"),api,log())&&sets==2);}   // not a mission scene resource
    {   // missioncheck: each condition of 0x33b0bc0 read apart, the game's own answer beside them, nothing started.
        auto c=cmd("missioncheck 289");CHECK(c.verb==Verb::MissionCheck&&c.address==289&&c.mode==0);CHECK(cmd("missioncheck 298 1").mode==1);
        for(const char* bad:{"missioncheck","missioncheck x","missioncheck 1 2","missioncheck 1 0 0","missioncheck 99999999"})CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
        World w;auto s=w.sampler();const uint64_t Sys=Heap+0x19000,Rec=Heap+0x19400,Res=Heap+0x19800,Ver=Heap+0x19c00,VerX=Heap+0x19e00;
        w.put<uint64_t>(Image+mod::game::DSMissionSystem::Slot,Sys);w.put<uint64_t>(Rec,Res);w.put<uint64_t>(Rec+8,Ver);w.put<uint64_t>(Ver+0x10,VerX);w.put<uint16_t>(VerX+0x2c,1);
        w.put<uint8_t>(Res+0x46,1);w.put<uint16_t>(Res+0x44,0);w.put<uint8_t>(Res+0x48,3);w.put<uint32_t>(Res+0x74,0);   // kind 1, no flag bit
        bool busy=false,game=false;int starts=0;MissionApi api;api.lookup=[&](uint32_t id){return id==289?Rec:0;};
        api.canStart=[&](uint32_t,bool){++starts;return game;};api.busy=[&](uint32_t){return busy;};
        bool replayTable=false;api.replayId=[&](uint32_t){return replayTable;};
        auto v=missionCheck(s,Image,cmd("missioncheck 289"),api,log());
        CHECK(v.found&&v.kind==1&&v.kindGated&&v.allowed&&v.version&&!v.busy&&!v.canStart&&starts==1);   // kind < 2 is allowed (mc1: the reading was inverted)
        w.put<uint8_t>(Res+0x46,4);v=missionCheck(s,Image,cmd("missioncheck 289"),api,log());CHECK(!v.allowed&&!v.kindGated);   // kind 4, +0x44 0, no bit
        w.put<uint32_t>(Res+0x74,1u<<12);v=missionCheck(s,Image,cmd("missioncheck 289"),api,log());CHECK(v.allowed);   // bit 12 allows
        w.put<uint32_t>(Res+0x74,0);w.put<uint8_t>(Res+0x48,0);v=missionCheck(s,Image,cmd("missioncheck 289 1"),api,log());CHECK(v.allowed);   // with the flag: bit 0
        w.put<uint8_t>(Res+0x48,5);w.put<uint16_t>(Res+0x44,4);v=missionCheck(s,Image,cmd("missioncheck 289"),api,log());CHECK(v.allowed);   // +0x44 == 4
        // Kind 0: the running-kind refusal is skipped for a replay id.
        w.put<uint8_t>(Res+0x46,0);v=missionCheck(s,Image,cmd("missioncheck 289"),api,log());CHECK(v.kindGated);
        replayTable=true;v=missionCheck(s,Image,cmd("missioncheck 289"),api,log());CHECK(!v.kindGated);
        w.put<uint16_t>(VerX+0x2c,2);busy=true;v=missionCheck(s,Image,cmd("missioncheck 289"),api,log());CHECK(!v.version&&v.busy&&v.versionValue==2);
        v=missionCheck(s,Image,cmd("missioncheck 7"),api,log());CHECK(!v.found);}
    {   // missionstart: only a replay id, none running, a record, the game's check yes; then the reset and the start, in order.
        CHECK(cmd("missionstart 20130").verb==Verb::MissionStart&&cmd("missionstart 20130").address==20130);
        for(const char* bad:{"missionstart","missionstart x","missionstart 1 2"})CHECK(!parse(std::string(bad)+" "+Stamp,Stamp));
        World w;auto s=w.sampler();const uint64_t Sys=Heap+0x1a000,Rec=Heap+0x1a400;w.put<uint64_t>(Image+mod::game::DSMissionSystem::Slot,Sys);
        std::vector<std::string> order;bool yes=true,runs=false;MissionApi api;
        api.lookup=[&](uint32_t id){return id==25615?0:Rec;};api.canStart=[&](uint32_t,bool){order.push_back("check");return yes;};api.busy=[&](uint32_t){return false;};
        api.replayId=[&](uint32_t id){return id!=9;};api.reset=[&](uint64_t r){CHECK(r==Rec);order.push_back("reset");w.put<uint16_t>(Rec+0x2c,1);};
        api.start=[&](uint32_t){order.push_back("start");runs=true;};api.replayRuns=[&]{return runs?1:0;};
        CHECK(missionStart(s,Image,cmd("missionstart 20130"),api,log())&&(order==std::vector<std::string>{"check","reset","check","start"}));
        order.clear();CHECK(!missionStart(s,Image,cmd("missionstart 20130"),api,log())&&order.empty());   // one runs already
        runs=false;CHECK(!missionStart(s,Image,cmd("missionstart 9"),api,log())&&order.empty());          // not a replay id
        CHECK(!missionStart(s,Image,cmd("missionstart 25615"),api,log())&&order.empty());                  // no record (mc2)
        yes=false;CHECK(!missionStart(s,Image,cmd("missionstart 20130"),api,log())&&(order==std::vector<std::string>{"check"}));}
    {   // catcherkeep_near: the nearest octopus/quad territory, once; nothing while one is kept.
        CHECK(cmd("catcherkeep_near").verb==Verb::CatcherKeepNear&&cmd("arenakeep").verb==Verb::ArenaKeep&&cmd("arenadrop").verb==Verb::ArenaDrop);
        CHECK(!parse("catcherkeep_near 1 "+Stamp,Stamp)&&!parse("arenakeep 2 "+Stamp,Stamp)&&cmd("arenakeep 1").mode==1);
        World w;objects(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);FarState st;
        catcherKeepNear(s,Image,cmd("catcherkeep_near"),Vec3{1100,2000,50},st,api,log());
        CHECK(st.kept.size()==1&&st.kept[0].territory==T1&&w.get<uint32_t>(T1+RefCount)==2);
        logged.clear();catcherKeepNear(s,Image,cmd("catcherkeep_near"),Vec3{1100,2000,50},st,api,log());
        CHECK(st.kept.size()==1&&w.get<uint32_t>(T1+RefCount)==2&&logged.find("nothing to do")!=std::string::npos);   // kept already: no search, no keep
        FarState none;World x;auto t=x.sampler();std::vector<std::string> p;FarCalls g;auto api2=g.api(x,p);   // only a whale unit loaded
        x.put<uint8_t>(R1+mod::game::BtUnitResource::CatcherType,2);catcherKeepNear(t,Image,cmd("catcherkeep_near"),Vec3{1100,2000,50},none,api2,log());CHECK(none.kept.empty());}
    {   // arenakeep / arenadrop: a reference on the scene, its object collection and the body data; given back when unchanged.
        World w;objects(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);FarState st;
        const uint64_t Coll=Heap+0x1b000,H=Heap+0x1b400,Entry=Heap+0x1b800,Body=Heap+0x1bc00;
        w.put<uint64_t>(Scene,Image+0x3d161d0);w.put<uint64_t>(Scene+SceneCollection,Coll);w.put<uint64_t>(Coll,Image+0x3b880f8);
        w.put<uint64_t>(R1+0x38,H);w.put<uint64_t>(H,Entry);w.put<uint64_t>(H+8,uint64_t(0xf9)<<52);w.put<uint64_t>(Entry+0x20,Body);w.put<uint64_t>(Body,Image+0x3cfbc38);
        for(uint64_t x:{Scene,Coll,Body})w.put<uint32_t>(x+RefCount,1);
        arenaKeep(s,Image,cmd("arenakeep"),st,api,log());CHECK(st.arena.empty());   // nothing kept yet
        catcherKeep(s,Image,cmd("catcherkeep"),Vec3{1100,2000,50},st,api,log());
        CHECK(bodyData(s,R1)==Body);
        arenaKeep(s,Image,cmd("arenakeep"),st,api,log());CHECK(st.arena.size()==3);
        for(uint64_t x:{Scene,Coll,Body})CHECK(w.get<uint32_t>(x+RefCount)==2);
        arenaKeep(s,Image,cmd("arenakeep"),st,api,log());CHECK(st.arena.size()==3&&w.get<uint32_t>(Body+RefCount)==2);   // held once
        w.put<uint64_t>(H+8,0);CHECK(!bodyData(s,R1));   // unloaded: no body
        // Restoring in the new world needs its current managers, idle fight state, intact held data and no foreign scene.
        for(int fault=0;fault<7;++fault){World y=w;unload(y);FarState held=st;
            if(fault==0)y.put<uint64_t>(Image+mod::game::DSCatcherManager::Slot,0);
            if(fault==1)held.borrowed.active=true;
            if(fault==2){y.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,1);y.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,0);}
            if(fault==3)y.put<uint32_t>(Coll+RefCount,0);
            if(fault==4)y.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene,Scene+0x100);
            if(fault==5)y.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,-1);
            if(fault==6)y.put<uint64_t>(Image+mod::game::GameActorManager::Slot,0);
            auto t=y.sampler();std::vector<std::string> q;FarCalls g;auto a2=g.api(y,q);
            arenaRestore(t,Image,held,a2,log());CHECK(!g.lists&&held.restored.empty());}
        {World y=w;unload(y);FarState held=st;auto t=y.sampler();std::vector<std::string> q;FarCalls g;auto a2=g.api(y,q);
            auto unread=mod::discovery::Sampler([&](uint64_t a,void* out,size_t n){return a!=T1+mod::game::DSCatcherTerritoryLocator::Scene&&t.read(a,out,n);},Image);
            arenaRestore(unread,Image,held,a2,log());CHECK(!g.lists&&held.restored.empty());}
        {World y=w;unload(y);FarState held=st;auto t=y.sampler();std::vector<std::string> q;FarCalls g;auto a2=g.api(y,q);
            auto unread=mod::discovery::Sampler([&](uint64_t a,void* out,size_t n){return a!=C+mod::game::DSCatcherManager::RecordCount&&t.read(a,out,n);},Image);
            arenaRestore(unread,Image,held,a2,log());CHECK(!g.lists&&held.restored.empty());}
        {World y=w;unload(y);FarState held=st;auto t=y.sampler();std::vector<std::string> q;FarCalls g;auto a2=g.api(y,q);
            a2.list=[](uint64_t){throw std::runtime_error("listing failed");};bool threw=false;
            try{arenaRestore(t,Image,held,a2,log());}catch(const std::runtime_error&){threw=true;}
            CHECK(threw&&held.restored.size()==1&&held.restored[0].sceneSet&&y.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene)==Scene);}
        // arenarestore after the arena's unload: the held scene as the record, listed the game's way; arenadrop undoes it.
        unload(w);CHECK(cmd("arenarestore").verb==Verb::ArenaRestore);
        arenaRestore(s,Image,st,api,log());
        CHECK(listings(s,Image,T1)==1&&f.lists==1&&w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene)==Scene&&st.restored.size()==1&&st.restored[0].sceneSet);
        arenaRestore(s,Image,st,api,log());CHECK(f.lists==1);   // listed already: nothing
        // Giving the kept references back while the restored territory is listed: refused (it would stay listed, freed).
        CHECK(!catcherFarDrop(s,Image,cmd("catcherfar_drop 1"),api,st,log())&&st.kept.size()==1&&w.get<uint32_t>(T1+RefCount)==2&&listings(s,Image,T1)==1);
        // A restored territory that is no longer the kept object: arenadrop neither unlists it nor writes its record.
        {FarState gone=st;World y;objects(y);auto t=y.sampler();std::vector<std::string> q;FarCalls g;auto a2=g.api(y,q);
         y.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene,Scene);y.put<uint64_t>(T1,0xdeadbeef);gone.arena.clear();
         arenaDrop(t,Image,gone,a2,log());CHECK(!g.unlists&&y.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene)==Scene&&gone.restored.empty());}
        // Without a held scene: left alone.
        {FarState bare=st;bare.restored.clear();bare.arena.erase(std::remove_if(bare.arena.begin(),bare.arena.end(),[&](const ArenaHold& h){return h.object==Scene;}),bare.arena.end());CHECK(!bare.arena.empty());World y=w;auto t=y.sampler();std::vector<std::string> q;FarCalls g;auto a2=g.api(y,q);
         unload(y);bare.kept[0].scene=Scene;arenaRestore(t,Image,bare,a2,log());CHECK(!g.lists&&bare.restored.empty());}
        w.put<uint64_t>(Coll,0x1234);   // the collection was freed and reused: not released
        // ar3: an active fight record while a restored territory is listed refuses the drop.
        w.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,1);w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,0);
        arenaDrop(s,Image,st,api,log());CHECK(!st.arena.empty()&&!st.restored.empty());
        w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);
        arenaDrop(s,Image,st,api,log());CHECK(st.arena.empty()&&w.get<uint32_t>(Scene+RefCount)==1&&w.get<uint32_t>(Body+RefCount)==1&&w.get<uint32_t>(Coll+RefCount)==2);
        // ar3: with nothing restored, the arena's own (released boss's) active record does not keep the references.
        {World y;objects(y);auto t=y.sampler();std::vector<std::string> q;FarCalls g;auto a2=g.api(y,q);FarState hs;
         y.put<uint64_t>(Scene,Image+0x3d161d0);y.put<uint32_t>(Scene+RefCount,1);
         const uint64_t Coll2=Heap+0x1d000,H2=Heap+0x1d400,E2=Heap+0x1d800,B2=Heap+0x1dc00;
         y.put<uint64_t>(Scene+SceneCollection,Coll2);y.put<uint64_t>(Coll2,Image+0x3b880f8);y.put<uint32_t>(Coll2+RefCount,1);
         y.put<uint64_t>(R1+0x38,H2);y.put<uint64_t>(H2,E2);y.put<uint64_t>(H2+8,uint64_t(0xf9)<<52);y.put<uint64_t>(E2+0x20,B2);y.put<uint64_t>(B2,Image+0x3cfbc38);y.put<uint32_t>(B2+RefCount,1);
         catcherKeep(t,Image,cmd("catcherkeep"),Vec3{1100,2000,50},hs,a2,log());
         arenaKeep(t,Image,cmd("arenakeep"),hs,a2,log());CHECK(!hs.arena.empty());
         y.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,1);y.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,0);
         arenaDrop(t,Image,hs,a2,log());CHECK(hs.arena.empty()&&y.get<uint32_t>(Scene+RefCount)==1);}
        CHECK(!listings(s,Image,T1)&&f.unlists==1&&!w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene)&&st.restored.empty());}   // unlisted, record null again
    for(uint8_t type:{2,3}){ // Release BEFORE any arena reference, fail closed on every uncertain read/result.
        auto setup=[&](World& w){
            objects(w);w.put<uint8_t>(R1+mod::game::BtUnitResource::CatcherType,type);
            const uint64_t Coll=Heap+0x1b000,H=Heap+0x1b400,Entry=Heap+0x1b800,Body=Heap+0x1bc00;
            w.put<uint64_t>(Scene,Image+0x3d161d0);w.put<uint64_t>(Scene+SceneCollection,Coll);w.put<uint64_t>(Coll,Image+0x3ba7b40);
            w.put<uint64_t>(Coll+0x40,0);w.put<int32_t>(Coll+0x38,0);
            w.put<uint64_t>(R1+0x38,H);w.put<uint64_t>(H,Entry);w.put<uint64_t>(H+8,uint64_t(0xf9)<<52);w.put<uint64_t>(Entry+0x20,Body);w.put<uint64_t>(Body,Image+0x3cfbc38);
            // The refcounted ObjectCollection wraps the raw collection at +0x20: count +0x38, data +0x40.
            w.put<int32_t>(Coll+0x38,1);w.put<uint64_t>(Coll+0x40,Heap+0x1e000);w.put<uint64_t>(Heap+0x1e000,R1);
            w.put<uint32_t>(Scene+RefCount,1);w.put<uint32_t>(Body+RefCount,1);w.put<uint32_t>(Coll+RefCount,1);
            parameter(w);w.put<uint8_t>(Actors+mod::game::GameActor::Live,1);w.put<uint64_t>(Actors+0x68,0);w.put<uint64_t>(Actors+ActorParameter,Param);
            w.put<int32_t>(U1+0x250,1);w.put<uint64_t>(U1+0x258,Heap+0x1d000);w.put<uint64_t>(Heap+0x1d000+0x28,Actors);
        };
        for(int fault=0;fault<18;++fault){
            World w;setup(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);FarState st;
            catcherKeep(s,Image,cmd("catcherkeep "+std::to_string(type)),Vec3{1100,2000,50},st,api,log());
            if(fault==1)f.releaseWorks=false;
            if(fault==2)f.clearLive=false; // native says true but actor still runs
            if(fault==3)f.lookupStale=true; // live byte clear, native id still resolves
            if(fault==4)f.clearLinks=false; // unit's catcher slot still points at the pooled actor
            if(fault==5)w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene,0); // unload began
            if(fault==6)w.put<uint64_t>(Heap+0x1e000,Actors); // held collection must never own an actor
            if(fault==7)w.put<uint64_t>(U1+mod::game::GameActorUnit::Actors,Heap+0x900000); // unreadable != live 0
            if(fault==8)w.put<uint8_t>(Actors+mod::game::GameActor::Live,0); // no successful release in this session
            if(fault==9)api.releaseActor={};
            if(fault==10)w.put<uint64_t>(Actors+0x68,Heap+0x22020),w.put<uint64_t>(Heap+0x1e000,Heap+0x22000); // retained runtime entity
            if(fault==11)w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene,Scene+0x100); // changed scene
            if(fault==12)w.put<uint64_t>(Heap+0x1bc00+0x38,Actors); // body data must not own the runtime actor
            if(fault==13)w.put<uint64_t>(Actors+0xf0,0); // titan data already unloaded
            if(fault==14)w.put<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount,0); // unlisted territory
            if(fault==15)w.put<uint64_t>(U1,Image+mod::game::DSMuleGameActorUnit::Vtable); // wrong unit class
            if(fault==16)api.addRef=[](uint64_t){}; // failed retain: no readiness, no partial hold
            if(fault==17){auto release=api.releaseActor;api.releaseActor=[&,release](uint32_t id){bool ok=release(id);w.put<uint64_t>(Heap+0x1b400+8,0);return ok;};}
            if(fault==13&&type!=3)continue;
            arenaKeep(s,Image,cmd("arenakeep"),st,api,log());CHECK(st.arena.empty()&&!f.actorReleases);
            arenaKeep(s,Image,cmd("arenakeep 1"),st,api,log());
            if(fault){CHECK(st.arena.empty()&&st.kept[0].arenaReleased==(fault>=16)&&w.get<uint32_t>(Scene+RefCount)==1);continue;}
            CHECK(f.actorReleases==1&&st.kept[0].arenaReleased&&st.arena.size()==BossHolds&&readUnits(s,Image)[0].live==0);
            CHECK(w.get<uint64_t>(Heap+0x1d000+0x28)==0&&w.get<uint32_t>(Scene+RefCount)==2);
            // Idempotent: no second release; zero live with a receipt can be checked again.
            arenaKeep(s,Image,cmd("arenakeep 1"),st,api,log());CHECK(f.actorReleases==1&&st.arena.size()==BossHolds&&st.kept[0].links.size()==ParamLinks);
            // Restore after unload, then recreate via the game's request (same pool address reuse is allowed).
            unloadBoss(w);arenaRestore(s,Image,st,api,log());CHECK(f.lists==1&&st.restored.size()==1);
            Calls c;c.spawn=Actor3;auto ca=c.api(w);c.id=(7u<<13)|16;
            const auto nativeRequest=ca.request;
            ca.request=[&](const Vec3& at,uint8_t t){auto id=nativeRequest(at,t);w.put<uint8_t>(Actor3+mod::game::GameActor::Live,1);return id;};
            auto r=catcherFar(s,Image,cmd("catcherfar 10000 20000 50 "+std::to_string(type)),ca,api,st,log());
            CHECK(r.refused.empty()&&r.id==c.id&&w.get<uint8_t>(Actor3+mod::game::GameActor::Live)==1&&st.borrowed.active);
        }
        for(int lost=0;lost<3;++lost){ // S 2 cannot bypass missing data on the verified-release route.
            World w;setup(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);FarState st;
            catcherKeep(s,Image,cmd("catcherkeep "+std::to_string(type)),Vec3{1100,2000,50},st,api,log());
            arenaKeep(s,Image,cmd("arenakeep 1"),st,api,log());unloadBoss(w);arenaRestore(s,Image,st,api,log());
            if(lost==0)w.put<uint64_t>(Heap+0x1b400+8,0);
            if(lost==1)w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene,0);
            if(lost==2)st.arena.clear();
            Calls c;auto ca=c.api(w);
            auto r=catcherFar(s,Image,cmd("catcherfar 10000 20000 50 "+std::to_string(type)+" 2"),ca,api,st,log());
            CHECK(!r.refused.empty()&&c.centreAtCall.empty()&&!st.borrowed.active);
        }
        // A returned id/active record is not proof of recreation. A busy restored pool is refused before request.
        for(bool busy:{false,true}){
            World w;setup(w);auto s=w.sampler();std::vector<std::string> o;FarCalls f;auto api=f.api(w,o);FarState st;
            catcherKeep(s,Image,cmd("catcherkeep "+std::to_string(type)),Vec3{1100,2000,50},st,api,log());
            arenaKeep(s,Image,cmd("arenakeep 1"),st,api,log());unloadBoss(w);arenaRestore(s,Image,st,api,log());
            if(busy){w.put<uint32_t>(U3+mod::game::GameActorUnit::ActorCount,2);w.put<uint64_t>(Pool3+8,Actors);w.put<uint8_t>(Actor3+mod::game::GameActor::Live,1);}
            Calls c;c.id=(7u<<13)|16;auto ca=c.api(w);
            auto r=catcherFar(s,Image,cmd("catcherfar 10000 20000 50 "+std::to_string(type)),ca,api,st,log());
            CHECK(!r.refused.empty());
            CHECK(busy?c.centreAtCall.empty():st.borrowed.active&&r.refused.find("without a verified new live actor")!=std::string::npos);
        }
        // re3: the boss's parameter resource. Held with what it names; the references the unload cleared set again by
        // arenarestore; the new actor made with it; arenadrop puts everything back as the unload left it.
        struct Route {World w;std::vector<std::string> o;FarCalls f;FarState st;Calls c;};
        auto route=[&](Route& x){
            setup(x.w);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);
            catcherKeep(s,Image,cmd("catcherkeep "+std::to_string(type)),Vec3{1100,2000,50},x.st,api,log());
            arenaKeep(s,Image,cmd("arenakeep 1"),x.st,api,log());
            unloadBoss(x.w);x.w.put<uint64_t>(Param+ParamDifficulty+16,0);   // the unload also took P's normal-difficulty reference
            x.c.id=(7u<<13)|16;x.c.spawn=Actor3;};
        const std::string far="catcherfar 10000 20000 50 "+std::to_string(type);
        {   Route x;route(x);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);World& w=x.w;
            CHECK(x.st.kept[0].parameter==Param&&x.st.arena.size()==BossHolds&&x.st.kept[0].links.size()==ParamLinks);
            CHECK(w.get<uint32_t>(Param+RefCount)==3&&w.get<uint32_t>(Strand+RefCount)==2&&w.get<uint32_t>(Difficulty+0x200+RefCount)==2);
            logged.clear();catcherKept(s,Image,x.st,log());CHECK(logged.find("would be refused")!=std::string::npos);
            arenaRestore(s,Image,x.st,api,log());
            CHECK(w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param)==Param&&w.get<uint64_t>(Param+ParamDifficulty+16)==Difficulty+0x200);
            CHECK(w.get<uint32_t>(Param+RefCount)==4&&w.get<uint32_t>(Difficulty+0x200+RefCount)==3&&w.get<uint32_t>(Strand+RefCount)==2);
            logged.clear();catcherKept(s,Image,x.st,log());CHECK(logged.find("2 set by arenarestore; a fight can be made")!=std::string::npos);
            auto r=catcherFar(s,Image,cmd(far),x.c.api(w),api,x.st,log());
            CHECK(r.refused.empty()&&x.st.borrowed.active&&w.get<uint64_t>(Actor3+ActorParameter)==Param&&x.f.actorReleases==1);
            w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop 0"),api,x.st,log()));
            arenaDrop(s,Image,x.st,api,log());
            CHECK(x.st.arena.empty()&&!w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param)&&!w.get<uint64_t>(Param+ParamDifficulty+16)&&x.st.kept[0].links.empty()&&!x.st.kept[0].parameter);
            CHECK(w.get<uint32_t>(Param+RefCount)==2&&w.get<uint32_t>(Strand+RefCount)==1&&w.get<uint32_t>(Difficulty+0x200+RefCount)==1);}
        {   // A reference that names another object now is left alone; one whose owner is gone is not written at the drop.
            Route x;route(x);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);World& w=x.w;
            w.put<uint64_t>(Param+ParamDifficulty+16,Strand);arenaRestore(s,Image,x.st,api,log());
            CHECK(w.get<uint64_t>(Param+ParamDifficulty+16)==Strand&&w.get<uint32_t>(Difficulty+0x200+RefCount)==2&&w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param)==Param);
            auto r=catcherFar(s,Image,cmd(far),x.c.api(w),api,x.st,log());CHECK(!r.refused.empty()&&x.c.centreAtCall.empty());   // P is not as in the arena
            w.put<uint64_t>(T1,0xdeadbeef);arenaDrop(s,Image,x.st,api,log());CHECK(w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param)==Param&&w.get<uint32_t>(Param+RefCount)==3);}
        {   // No parameter resource named and none held: nothing is requested (S 2 changes nothing).
            Route x;route(x);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);World& w=x.w;
            arenaRestore(s,Image,x.st,api,log());w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param,0);
            x.st.arena.erase(std::remove_if(x.st.arena.begin(),x.st.arena.end(),[](const ArenaHold& h){return h.object==Param;}),x.st.arena.end());
            auto r=catcherFar(s,Image,cmd(far+" 2"),x.c.api(w),api,x.st,log());
            CHECK(r.refused.find("names no parameter resource")!=std::string::npos&&x.c.centreAtCall.empty()&&!x.st.borrowed.active&&!w.get<uint8_t>(Actor3+mod::game::GameActor::Live));}
        {   // The held P lost a reference it had in the arena (after arenarestore): nothing is requested.
            Route x;route(x);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);World& w=x.w;
            arenaRestore(s,Image,x.st,api,log());w.put<uint64_t>(Param+ParamDifficulty+8,0);
            auto r=catcherFar(s,Image,cmd(far),x.c.api(w),api,x.st,log());
            CHECK(r.refused.find("easy parameter (P+0x40)")!=std::string::npos&&x.c.centreAtCall.empty()&&!x.st.borrowed.active);}
        {   // The territory names none but P is held: a titan's new actor gets the held one before the game updates it;
            // the whale's controller reads the territory's, so a whale is refused before the request.
            Route x;route(x);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);World& w=x.w;
            arenaRestore(s,Image,x.st,api,log());w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param,0);
            auto r=catcherFar(s,Image,cmd(far),x.c.api(w),api,x.st,log());
            if(type==3)CHECK(r.refused.empty()&&w.get<uint64_t>(Actor3+ActorParameter)==Param&&w.get<uint8_t>(Actor3+mod::game::GameActor::Live)==1&&x.f.actorReleases==1);
            else CHECK(!r.refused.empty()&&x.c.centreAtCall.empty()&&!x.st.borrowed.active);}
        {   // The game made the actor without its parameter although the territory names one: released at once, refused.
            Route x;route(x);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);World& w=x.w;
            arenaRestore(s,Image,x.st,api,log());x.c.sets=false;x.f.beforeHold=false;   // this release is catcherfar's, with the arena held
            auto r=catcherFar(s,Image,cmd(far),x.c.api(w),api,x.st,log());
            CHECK(!r.refused.empty()&&r.id==mod::game::GameActor::NoActor&&x.f.actorReleases==2&&!w.get<uint8_t>(Actor3+mod::game::GameActor::Live)&&!w.get<uint64_t>(Actor3+ActorParameter)&&x.st.borrowed.active);}
        {   // A save load with the arena held (kept, the boss released, the data held, the arena unloaded: the settled
            // room). The load is seen once, also when the new world has the old addresses; nothing is forgotten; the
            // same held territory is listed in the new world and fights; a later load while it is listed leaves one
            // receipt, and the drops give everything back.
            Route x;route(x);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);World& w=x.w;const uint64_t Porter=Heap+0x30000;
            CHECK(!farWorld(s,Image,x.st,true,Porter,C,log())&&!farWorld(s,Image,x.st,true,Porter,C,log())&&x.st.worlds==0);   // the world it was kept in
            CHECK(!farWorld(s,Image,x.st,false,0,0,log())&&!farWorld(s,Image,x.st,false,Porter,C,log()));                      // the loading screen
            logged.clear();CHECK(farWorld(s,Image,x.st,true,Porter,C,log())&&x.st.worlds==1);                                  // the old addresses, another world
            CHECK(logged.find("held set after world change 1 (a load): 1 kept, "+std::to_string(BossHolds)+" of "+std::to_string(BossHolds)+" held")!=std::string::npos);
            CHECK(logged.find("intact")!=std::string::npos&&logged.find("1 world change(s)")!=std::string::npos&&!farWorld(s,Image,x.st,true,Porter,C,log()));
            CHECK(farWorld(s,Image,x.st,true,Porter+0x100,C,log())&&x.st.worlds==2);                                           // another porter entity
            CHECK(x.st.kept.size()==1&&x.st.arena.size()==BossHolds&&x.st.kept[0].arenaReleased&&x.st.kept[0].links.size()==ParamLinks&&x.st.kept[0].territory==T1);
            arenaRestore(s,Image,x.st,api,log());
            CHECK(x.f.lists==1&&x.st.restored.size()==1&&listings(s,Image,T1)==1&&w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene)==Scene&&w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param)==Param);
            auto r=catcherFar(s,Image,cmd(far),x.c.api(w),api,x.st,log());CHECK(r.refused.empty()&&x.st.borrowed.active);
            w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop 0"),api,x.st,log()));
            // Loaded again while arenarestore's listing stands: the new world's list has no T1, its unit is gone.
            w.put<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount,2);w.put<int32_t>(M+mod::game::GameActorManager::UnitCount,1);w.put<uint8_t>(Actor3+mod::game::GameActor::Live,0);
            CHECK(!farWorld(s,Image,x.st,false,0,0,log()));logged.clear();CHECK(farWorld(s,Image,x.st,true,Porter+0x200,C,log())&&x.st.worlds==3);
            CHECK(logged.find("1 of 1 arenarestore listing(s) gone")!=std::string::npos&&x.st.restored.size()==1);
            logged.clear();arenaRestore(s,Image,x.st,api,log());
            CHECK(x.f.lists==2&&listings(s,Image,T1)==1&&x.st.restored.size()==1&&x.st.restored[0].sceneSet&&logged.find("listed again")!=std::string::npos);
            arenaDrop(s,Image,x.st,api,log());
            CHECK(x.st.restored.empty()&&x.st.arena.empty()&&!listings(s,Image,T1)&&x.f.unlists==1&&!w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene)&&!w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param));
            CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop 1"),api,x.st,log())&&x.st.kept.empty()&&w.get<uint32_t>(T1+RefCount)==1);
            CHECK(!farWorld(s,Image,x.st,true,Porter+0x300,C,log())&&x.st.worlds==0);}                                         // nothing kept: nothing followed
        {   // The new world lists a territory of its own with the kept UUID (that arena is loaded here): never two of one.
            Route x;route(x);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);World& w=x.w;const uint64_t Twin=Heap+0x31000;
            w.put<uint8_t>(Twin+mod::game::DSCatcherTerritoryLocator::UUID,0xa1);w.put<uint64_t>(Terr+16,Twin);w.put<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount,3);
            logged.clear();arenaRestore(s,Image,x.st,api,log());
            CHECK(!x.f.lists&&x.st.restored.empty()&&!listings(s,Image,T1)&&!w.get<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Scene)&&logged.find("its own territory")!=std::string::npos);
            w.put<int32_t>(C+mod::game::DSCatcherManager::TerritoryCount,2);arenaRestore(s,Image,x.st,api,log());CHECK(x.f.lists==1&&x.st.restored.size()==1);}
        {   // The titan path follows the territory (live dtitan, mb4, alo1/2: a far titan walked to the template's path
            // around 0,0): every node moved with the territory when the path lies around its own centre, back at the drop;
            // a whale's fight moves none. A path 2 km away is not this arena's; a refusal after the move puts it back; a
            // path that is no longer the one moved (a load) is left alone at the drop.
            // path=keep leaves it; path=toward lays it from 30 m behind the point through the porter (east of the
            // point, ate1's place) to 60 m past him, stretched for a far porter (7), as path=move without his place (6).
            for(int pathCase=0;pathCase<9;++pathCase){
                Route x;route(x);auto s=x.w.sampler();auto api=x.f.api(x.w,x.o);World& w=x.w;
                const uint64_t P=Heap+0x40000,NA=P+0x100;const Vec3 own{1000,2000,50},by{9000,18000,0};
                std::vector<Vec3> at;for(int i=0;i<3;++i)at.push_back(pathCase==1?Vec3{own[0]+2000,own[1]+40.0*i,own[2]}:Vec3{own[0]-120+80.0*i,own[1]+30.0*i,own[2]-5});
                w.put<uint64_t>(P,Image+mod::game::DSCatcherTitanPath::Vtable);w.put<int32_t>(P+TitanPathNodes,3);w.put<uint64_t>(P+TitanPathNodeArray,NA);
                for(uint64_t i=0;i<3;++i){const uint64_t node=P+0x200+0x40*i;w.put<uint64_t>(NA+8*i,node);w.vec(node+TitanNodePlace,at[i][0],at[i][1],at[i][2]);}
                w.put<uint64_t>(Image+mod::game::DSCatcherTitanPath::Slot,P+TitanPathWeak);
                auto place=[&](uint64_t i){return w.vec(P+0x200+0x40*i+TitanNodePlace);};
                auto moved=[&]{for(uint64_t i=0;i<3;++i)if(place(i)!=(Vec3{at[i][0]+by[0],at[i][1]+by[1],at[i][2]+by[2]}))return false;return true;};
                auto where=[&]{for(uint64_t i=0;i<3;++i)if(place(i)!=at[i])return false;return true;};
                arenaRestore(s,Image,x.st,api,log());
                if(pathCase==2)x.c.starts=false;   // the request makes no fight: everything goes back at once
                const Vec3 porter{pathCase==7?10500.0:10035.0,20000,51};
                if(pathCase==5||pathCase==7)api.porter=porter;
                const std::string mode=pathCase==4?" path=keep":pathCase==8?" path=hold":pathCase>=5?" path=toward":"";
                logged.clear();auto r=catcherFar(s,Image,cmd(far+mode),x.c.api(w),api,x.st,log());
                if(pathCase==4&&type==3){CHECK(r.refused.empty()&&where()&&!x.st.borrowed.path.path&&logged.find("path=keep")!=std::string::npos);continue;}
                // path=hold: the global path is left where it is; the fight's titan is held at its own point (holdStep).
                if(pathCase==8){CHECK(r.refused.empty()&&where()&&!x.st.borrowed.path.path&&x.st.borrowed.hold.on==(type==3));
                    if(type==3)CHECK(logged.find("path=hold (it stays")!=std::string::npos&&logged.find("gets its own path")!=std::string::npos&&x.st.borrowed.hold.manager==C);
                    continue;}
                if(pathCase==6&&type==3){CHECK(r.refused.empty()&&moved()&&x.st.borrowed.path.mode==PathMode::Move&&logged.find("porter's place is not readable")!=std::string::npos);continue;}
                if((pathCase==5||pathCase==7)&&type==3){
                    CHECK(r.refused.empty()&&x.st.borrowed.path.path==P&&x.st.borrowed.path.mode==PathMode::Toward&&logged.find("3 of 3 read back")!=std::string::npos);
                    // On the line y=20000 at the point's height, from 30 m behind the point (x 9970) to 60 m or more past him.
                    for(uint64_t i=0;i<3;++i)CHECK(std::fabs(place(i)[1]-20000)<1e-6&&place(i)[2]==50);
                    CHECK(std::fabs(place(0)[0]-9970)<1e-6&&place(2)[0]-porter[0]>=60-1e-6&&place(1)[0]>place(0)[0]&&place(2)[0]>place(1)[0]);
                    if(pathCase==5)CHECK(std::fabs(place(1)[0]-place(0)[0]-std::hypot(80.0,30.0))<1e-6);   // the template's spacing kept
                    w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);logged.clear();CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop 0"),api,x.st,log()));
                    CHECK(where()&&logged.find("put back: 3 of 3")!=std::string::npos);continue;}
                if(pathCase>=4)continue;   // a whale's fight: as case 0
                if(pathCase==2){CHECK(!r.refused.empty()&&!x.st.borrowed.active&&where());continue;}
                CHECK(r.refused.empty()&&x.st.borrowed.active);
                if(type!=3||pathCase==1){CHECK(where()&&!x.st.borrowed.path.path);
                    if(type==3){CHECK(logged.find("not this arena's path")!=std::string::npos);}
                    continue;}
                CHECK(moved()&&x.st.borrowed.path.path==P&&logged.find("3 of 3 read back")!=std::string::npos);
                if(pathCase==3)w.put<uint64_t>(Image+mod::game::DSCatcherTitanPath::Slot,0);   // a load freed it: the weak slot is 0
                w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);logged.clear();CHECK(catcherFarDrop(s,Image,cmd("catcherfar_drop 0"),api,x.st,log()));
                if(pathCase==3)CHECK(moved()&&logged.find("left alone")!=std::string::npos);
                else CHECK(where()&&logged.find("put back: 3 of 3")!=std::string::npos);}}
        {   // catcherat on a loaded boss territory: the same two guards.
            World w;w.put<uint8_t>(R1+mod::game::BtUnitResource::CatcherType,type);auto s=w.sampler();const std::string at="catcherat 1010 2000 50 "+std::to_string(type);
            Calls none;none.id=7u<<13;none.spawn=Actors;auto r=catcherAt(s,Image,cmd(at),none.api(w),log());
            CHECK(r.refused.find("names no parameter resource")!=std::string::npos&&none.centreAtCall.empty()&&!w.get<uint8_t>(Actors+mod::game::GameActor::Live));
            parameter(w);w.put<uint64_t>(T1+mod::game::DSCatcherTerritoryLocator::Param,0);w.put<uint64_t>(R1+mod::game::BtUnitResource::Param,Param);   // the unit resource's
            if(type==2){w.put<uint64_t>(Param+ParamStrandObject,0);Calls bare;bare.id=7u<<13;bare.spawn=Actors;
                r=catcherAt(s,Image,cmd(at),bare.api(w),log());CHECK(r.refused.find("strand-object")!=std::string::npos&&bare.centreAtCall.empty());
                w.put<uint64_t>(Param+ParamStrandObject,Strand);}
            Calls bad;bad.id=7u<<13;bad.spawn=Actors;bad.sets=false;r=catcherAt(s,Image,cmd(at),bad.api(w),log());
            CHECK(!r.refused.empty()&&bad.releases==1&&!w.get<uint8_t>(Actors+mod::game::GameActor::Live)&&bad.order.back()=="request");   // never marked
            w.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,0);
            Calls good;good.id=7u<<13;good.spawn=Actors;r=catcherAt(s,Image,cmd(at),good.api(w),log());
            CHECK(r.refused.empty()&&!good.releases&&w.get<uint64_t>(Actors+ActorParameter)==Param&&good.order.back()=="mark");}
    }
    // path=hold: each held titan's move helper pointed at its own route, a ring around its point (holdStep), set the way
    // the helper's init sets it (the engine's weak-reference unlink, store, link: simulated here with the same list
    // layout: target+0x8 the head, a reference's +0x8 prev and +0x10 next). Only in a loaded world, the fight's own world,
    // while its record is an active titan's; again when the helper names another path; a route still linked by a titan
    // is never taken or laid again; the global path is never written.
    for(int holdCase=0;holdCase<8;++holdCase){   // 6: path=route (a drawn route), 7: path=follow (a line to the porter, laid again)
        World w;auto s=w.sampler();
        constexpr uint64_t E=Heap+0x80000,L=Heap+0x81000,K=Heap+0x82000,AI=Heap+0x83000,Host=Heap+0x84000,Agent=Heap+0x89000,HA=Heap+0x8a000,H=Heap+0x8b000;
        constexpr uint64_t P=Heap+0x8c000,PN=Heap+0x8d000,Routes=Heap+0xa0000,Porter=Heap+0x9f000;
        namespace mb=mod::multiboss;
        // The fight record: titan actor 0x2005, its entity E.
        const uint32_t Id=0x2005;w.put<int32_t>(C+mod::game::DSCatcherManager::RecordCount,1);w.put<uint64_t>(Records+mb::RecordEntity,E+0x20);w.put<uint32_t>(Records+mod::game::CatcherRecord::Id,Id);
        w.put<uint8_t>(Records+mb::RecordType,3);w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,0);
        w.put<int32_t>(E+mb::EntityComponents,2);w.put<uint64_t>(E+mb::EntityComponentArray,L);w.put<uint64_t>(L,K);w.put<uint64_t>(L+8,AI);w.vec(E+mb::EntityPlace,100.5,199,48);
        w.put<uint64_t>(K,Image+mb::TitanComponentClass);w.put<uint64_t>(K+mb::ComponentEntity,E);
        w.put<uint16_t>(Image+mb::AIIndividualType+mb::TypeId,0x120);w.put<uint16_t>(Image+mb::AIIndividualType+mb::TypeRange,3);
        w.put<int32_t>(E+mb::EntityComponentIdCount,2);w.put<uint64_t>(E+mb::EntityComponentIds,Heap+0x88000);w.put<uint16_t>(Heap+0x88000,0x40);w.put<uint16_t>(Heap+0x88002,0x121);
        w.put<uint64_t>(AI,Image+0x3d5d140);w.put<uint64_t>(AI+mb::ComponentEntity,E);w.put<uint64_t>(AI+mb::IndividualHost,Host);w.put<uint64_t>(Host+mb::HostAgent,Agent);   // a class derived from AIIndividualComponent, as live
        w.put<uint64_t>(Agent,Image+mb::AgentClass);w.put<int32_t>(Agent+mb::AgentHelpers,1);w.put<uint64_t>(Agent+mb::AgentHelperArray,HA);w.put<uint64_t>(HA,H);
        w.put<uint64_t>(H,Image+mb::MoveHelperClass);w.put<uint64_t>(H+mb::HelperEntity,E);
        // The global titan path, its weak slot and the helper both linked to it (as the init leaves them).
        w.put<uint64_t>(P,Image+mod::game::DSCatcherTitanPath::Vtable);w.put<int32_t>(P+TitanPathNodes,2);w.put<uint64_t>(P+TitanPathNodeArray,PN);
        for(uint64_t i=0;i<2;++i){w.put<uint64_t>(PN+8*i,PN+0x100+0x40*i);w.vec(PN+0x100+0x40*i+TitanNodePlace,0,-50.0*double(i),0);}
        auto unlink=[&](uint64_t ref){const uint64_t t=w.get<uint64_t>(ref);if(!t)return;const uint64_t prev=w.get<uint64_t>(ref+8),next=w.get<uint64_t>(ref+16);
            if(next){w.put<uint64_t>(next+8,prev);}
            if(prev){w.put<uint64_t>(prev+16,next);}
            if(w.get<uint64_t>(t+8)==ref){w.put<uint64_t>(t+8,next);}
            w.put<uint64_t>(ref,0);w.put<uint64_t>(ref+8,0);w.put<uint64_t>(ref+16,0);};
        auto link=[&](uint64_t ref){const uint64_t t=w.get<uint64_t>(ref);if(!t)return;const uint64_t head=w.get<uint64_t>(t+8);w.put<uint64_t>(ref+16,head);if(head)w.put<uint64_t>(head+8,ref);w.put<uint64_t>(t+8,ref);};
        int sets=0;
        HoldApi api;api.blocks=Routes;api.poke=[&](uint64_t at,const void* from,size_t n){w.write(at,from,n);};
        api.weakSet=[&](uint64_t ref,uint64_t target){++sets;unlink(ref);w.put<uint64_t>(ref,target);link(ref);};
        auto game=[&](uint64_t ref,uint64_t target){unlink(ref);w.put<uint64_t>(ref,target);link(ref);};   // the game's own init
        w.put<uint64_t>(Image+mod::game::DSCatcherTitanPath::Slot,P+TitanPathWeak);link(Image+mod::game::DSCatcherTitanPath::Slot);game(H+mb::HelperPath,P+TitanPathWeak);
        {const std::vector<uint8_t> none(HoldBlocks*HoldBlockSize,0);w.write(Routes,none.data(),none.size());}   // the mod's routes: zeroed static memory
        if(holdCase==2){w.put<uint64_t>(Routes+HoldHead,Heap+0x9e000);w.vec(Routes+HoldNodes+TitanNodePlace,7,7,7);}   // route 0 still linked by a titan of a dropped fight
        if(holdCase==3)w.put<uint8_t>(Records+mb::RecordType,2);                                                      // the record is a whale's
        if(holdCase==4)w.put<uint8_t>(Records+mod::game::CatcherRecord::Ended,1);                                                      // the fight ended
        FarState st;Far f;f.active=true;f.at={100,200,50};f.id=Id;f.hold.on=true;f.hold.manager=C;
        if(holdCase==6)f.hold.route={{90,190,47},{110,190,47},{120,210,49},{100,230,50},{90,190,47}};
        if(holdCase==7){f.hold.follow=true;w.vec(Porter+mb::EntityPlace,300,400,60);}
        st.keyed[3]=f;
        auto step=[&](bool loaded,uint64_t now){holdStep(s,Image,st,api,loaded,Porter,now,log());};
        const uint64_t R=Routes+(holdCase==2?HoldBlockSize:0);
        logged.clear();step(false,0);CHECK(!sets&&logged.find("a load, a Game Over")!=std::string::npos);   // a load: nothing
        if(holdCase==1){   // no entity yet: it waits, nothing laid
            w.put<uint64_t>(Records+mb::RecordEntity,0);step(true,500);CHECK(!sets&&st.keyed[3].hold.block<0&&!st.keyed[3].hold.gone&&logged.find("no entity yet")!=std::string::npos);
            w.put<uint64_t>(Records+mb::RecordEntity,E+0x20);}
        step(true,1000);
        if(holdCase==3||holdCase==4){CHECK(!sets&&st.keyed[3].hold.gone&&w.get<uint64_t>(H+mb::HelperPath)==P+TitanPathWeak);continue;}
        CHECK(sets==1&&w.get<uint64_t>(H+mb::HelperPath)==R+TitanPathWeak&&w.get<uint64_t>(R+HoldHead)==H+mb::HelperPath);
        CHECK(w.get<uint64_t>(P+TitanPathWeak+8)==Image+mod::game::DSCatcherTitanPath::Slot&&w.get<uint64_t>(Image+mod::game::DSCatcherTitanPath::Slot)==P+TitanPathWeak);   // off the global path's list, the slot untouched
        for(uint64_t i=0;i<2;++i)CHECK(w.vec(PN+0x100+0x40*i+TitanNodePlace)==(Vec3{0,-50.0*double(i),0}));  // the global path never written
        CHECK(logged.find("(read back, linked)")!=std::string::npos&&st.keyed[3].hold.block==(holdCase==2?1:0));
        if(holdCase==6){   // a patrol: a ring at one route point at a time (live pr3: the whole loop as its path left it standing at
                           // the loop's edge nearest the porter); the nearest point first, then the next once it is within RouteArriveM
            // laid at point 1 (13 m away: arrived at once), so already heading for point 2
            const auto& h=st.keyed[3].hold;CHECK(logged.find("a ring at route point 1 of 5")!=std::string::npos);
            CHECK(h.target==2&&mb::routePlaces(s,R)==holdRing({120,210,49},49)&&logged.find("at route point 1: heading for point 2 of 5")!=std::string::npos);
            step(true,1600);CHECK(h.target==2);                                                     // 23 m away: it walks there first
            w.vec(E+mb::EntityPlace,121,209,49);step(true,1900);CHECK(h.target==3&&mb::routePlaces(s,R)==holdRing({100,230,50},50));
            w.vec(E+mb::EntityPlace,100,229,50);step(true,2200);w.vec(E+mb::EntityPlace,90,191,47);step(true,2500);step(true,2800);
            CHECK(h.target==1&&sets==1);   // round the loop (4, 0 is the closing point again, then 1)
            int sp=1;CHECK(nextRoutePoint(4,3,sp,1)==2&&sp==-1&&nextRoutePoint(4,0,sp,1)==1&&sp==1);sp=1;CHECK(nextRoutePoint(4,3,sp,2)==3&&nextRoutePoint(4,3,sp,0)==0);
            continue;}
        if(holdCase==7){   // from the titan to the porter, laid again every FollowEveryMs as he moves
            auto r=mb::routePlaces(s,R);CHECK(r.size()==FollowNodes&&r.front()==(Vec3{100.5,199,48})&&r.back()==(Vec3{300,400,60}));
            w.vec(Porter+mb::EntityPlace,320,420,61);step(true,1500);CHECK(mb::routePlaces(s,R).back()==(Vec3{300,400,60}));
            step(true,3100);r=mb::routePlaces(s,R);CHECK(r.back()==(Vec3{320,420,61})&&r.front()==(Vec3{100.5,199,48})&&sets==1);
            CHECK(followLine({0,0,0},{8,16,4})[4]==(Vec3{4,8,2}));continue;}
        {   // The route as the path readers take it: 9 nodes, a ring of 2 m around the point at the titan's height.
            const auto ring=mb::routePlaces(s,R);CHECK(ring.size()==HoldRingNodes&&ring.front()==ring.back());
            for(auto& at:ring)CHECK(std::fabs(std::hypot(at[0]-100,at[1]-200)-HoldRing)<1e-9&&at[2]==48);
            CHECK(ring==holdRing({100,200,50},48));}
        if(holdCase==2){CHECK(w.vec(Routes+HoldNodes+TitanNodePlace)==(Vec3{7,7,7}));continue;}   // the linked route left as it was
        // The census names it the titan's own path, and the verdict takes it: the titan stays.
        {   const auto m=mb::titanMind(s,E);CHECK(m.helper==H&&m.helperPath==R&&m.own&&m.helperPlaces.size()==HoldRingNodes);
            CHECK(holdText(s,Image,st,api).find("MULTIBOSS mod hold key 3 titan 0x2005 point 100.0,200.0,50.0 route 0")!=std::string::npos);
            CHECK(holdText(s,Image,st,api).find("linked yes set 1 time(s); titan at 100.5,199.0,48.0 1.1 m from its point")!=std::string::npos);
            CHECK(holdText(s,Image,st,api).find("(its own)")!=std::string::npos);}
        step(true,1100);step(true,1300);CHECK(sets==1);                                   // throttled, then nothing to change
        w.put<double>(E+mb::EntityPlace+16,55.0);step(true,1600);CHECK(sets==1&&mb::routePlaces(s,R)[4][2]==55.0);   // its height followed
        if(holdCase==5){   // another world: never written again, also when the helper names the global path again
            st.worlds=1;game(H+mb::HelperPath,P+TitanPathWeak);step(true,1900);step(true,2200);
            CHECK(sets==1&&st.keyed[3].hold.gone&&w.get<uint64_t>(H+mb::HelperPath)==P+TitanPathWeak&&logged.find("another world")!=std::string::npos);
            CHECK(!holding(st));continue;}
        // A new entity's helper (or the game's init again) names the global path: set again.
        game(H+mb::HelperPath,P+TitanPathWeak);CHECK(!w.get<uint64_t>(R+HoldHead));
        step(true,1900);CHECK(sets==2&&w.get<uint64_t>(H+mb::HelperPath)==R+TitanPathWeak&&st.keyed[3].hold.links==2&&holding(st));
        if(holdCase==1){   // the titan torn down (its helper's destructor unlinks it): the route is free again once dropped
            unlink(H+mb::HelperPath);CHECK(!w.get<uint64_t>(R+HoldHead));st.keyed.erase(3);
            Far g=f;g.at={130,200,50};st.keyed[4]=g;w.put<uint64_t>(H+mb::HelperPath,P+TitanPathWeak);link(H+mb::HelperPath);
            step(true,2200);CHECK(st.keyed[4].hold.block==0&&sets==3&&mb::routePlaces(s,R)[0]==(Vec3{132,200,55}));}
    }
    if(failures){std::fprintf(stderr,"%d spawners check(s) failed\n",failures);return 1;}
    std::puts("spawners tests passed");
    return 0;
}
