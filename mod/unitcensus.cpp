#include "unitcensus.h"
#include "../common/json.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <chrono>
#include <functional>
#include <map>
#include <unordered_map>
namespace mod::unitcensus {
namespace {
template<class T> std::optional<T> value(const discovery::Sampler& s,uint64_t at){T v{};if(!at||!s.read(at,&v,sizeof v))return {};return v;}
uint64_t pointer(const discovery::Sampler& s,uint64_t at){return value<uint64_t>(s,at).value_or(0);}
std::string hex(uint64_t n){std::ostringstream o;o<<"0x"<<std::hex<<n;return o.str();}
std::string lower(std::string t){for(auto& c:t)c=char(std::tolower(static_cast<unsigned char>(c)));return t;}
std::string cstr(const discovery::Sampler& s,uint64_t at,size_t most=200){
    std::string o;if(!at)return o;
    for(size_t i=0;i<most;++i){char c=0;if(!s.readOnce(at+i,&c,1)||!c)break;o+=c>=32&&c<127?c:'?';}
    return o;
}
// The reflected type of an object: its vtable[0] must be `lea rax,[rip+disp32]; ret` (48 8d 05 .. .. .. .. c3).
uint64_t typeOf(const discovery::Sampler& s,uint64_t vtable){
    const uint64_t fn=pointer(s,vtable);unsigned char b[8]{};
    if(!fn||!s.read(fn,b,8))return 0;
#ifndef MUTANT_UNITCENSUS_GETTER
    if(b[0]!=0x48||b[1]!=0x8d||b[2]!=0x05||b[7]!=0xc3)return 0;
#endif
    int32_t d=0;for(int i=0;i<4;++i)d|=int32_t(uint32_t(b[3+i])<<(8*i));
    return fn+7+uint64_t(int64_t(d));
}
std::string typeName(const discovery::Sampler& s,uint64_t type){return type?cstr(s,pointer(s,type+game::RTTI::TypeName),96):std::string();}
// The game's test of a derived type: its id lies in the base's range (0x22b2a60). Before the ids are given (0xffff),
// only the base's own type object matches.
bool derives(const discovery::Sampler& s,uint64_t type,uint64_t base){
    if(!type||!base)return false;
    const auto id=value<uint16_t>(s,type+game::RTTI::TypeId),bid=value<uint16_t>(s,base+game::RTTI::TypeId),br=value<uint16_t>(s,base+game::RTTI::TypeRange);
    if(!id||!bid||!br)return false;
    if(*bid==0xffff||*id==0xffff)return type==base;
#ifndef MUTANT_UNITCENSUS_RANGE
    return uint16_t(*id-*bid)<=*br;
#else
    return *id==*bid;
#endif
}
Family familyOf(const discovery::Sampler& s,uint64_t type){
    Family best=Family::Unknown;uint32_t narrow=0x10000;
    for(const auto& f:families()){const uint64_t b=s.base+f.type;
        if(!derives(s,type,b))continue;
        const uint32_t r=value<uint16_t>(s,b+game::RTTI::TypeRange).value_or(0xffff);
        if(r<narrow){narrow=r;best=f.family;}}
    return best;
}
Link link(const discovery::Sampler& s,uint64_t ref){
    Link l;const auto handle=value<uint64_t>(s,ref);if(!handle)return l;
    l.readable=true;if(!*handle)return l;
    const auto entry=value<uint64_t>(s,*handle),word=value<uint64_t>(s,*handle+8);
    if(!entry||!word){l.readable=false;return l;}
    l.loaded=(uint8_t(*word>>52)&0x80)!=0;l.entry=*entry;
    if(l.entry){l.object=pointer(s,l.entry+EntryObject);l.location=cstr(s,pointer(s,l.entry));if(!s.read(l.entry+EntryUuid,l.uuid.data(),16))l.readable=false;}
    if(!l.loaded)l.object=0;
    return l;
}
// The objects of a collection, nested collections walked (to MaxNesting); false past the scan bound.
bool walk(const discovery::Sampler& s,Census& c,uint64_t collection,unsigned depth,const std::function<void(uint64_t,uint64_t,int)>& each){
    if(!collection||depth>MaxNesting||pointer(s,collection)!=s.base+CollectionClass)return true;
    const auto count=value<int32_t>(s,collection+CollectionCount);const uint64_t array=pointer(s,collection+CollectionArray);
    if(!count||*count<0||*count>int32_t(MaxCollectionObjects)||(*count&&!array))return true;
#ifndef MUTANT_UNITCENSUS_SCANCAP
    if(c.objects+uint64_t(*count)>MaxScannedObjects){c.mapTruncated=true;return false;}
#endif
    ++c.collections;c.objects+=uint64_t(*count);
    std::vector<uint64_t> all(static_cast<size_t>(*count));
    if(*count&&!s.readOnce(array,all.data(),8*all.size()))return true;
    for(size_t i=0;i<all.size();++i){if(!all[i])continue;each(collection,all[i],int(i));
        if(pointer(s,all[i])==s.base+CollectionClass&&!walk(s,c,all[i],depth+1,each))return false;}
    return true;
}
struct Wanted { std::unordered_map<uint64_t,std::optional<Holder>> byAddress;std::map<Uuid,uint64_t> byUuid; };
// Route 1: every registered scene's instance and non-streaming collections; the scene's objects file names the Location.
void scenes(const discovery::Sampler& s,Census& c,Wanted& w){
    const uint64_t M=pointer(s,s.base+SceneSlot),array=M?pointer(s,M+SceneArray):0;const auto n=M?value<int32_t>(s,M+SceneCount):std::nullopt;
    if(!M||!n||*n<0||*n>int32_t(MaxScenes)||(*n&&!array))return;
    std::vector<uint64_t> all(static_cast<size_t>(*n));if(*n&&!s.readOnce(array,all.data(),8*all.size()))return;
    c.scenesKnown=true;c.scenes=uint32_t(*n);
    for(uint64_t scene:all){if(!scene)continue;bool file=false;Link l;
        auto each=[&](uint64_t collection,uint64_t object,int index){
            auto f=w.byAddress.find(object);if(f==w.byAddress.end()||f->second)return;
            if(!file){l=link(s,scene+SceneFile);file=true;}
            Holder h;h.how=Found::Scene;h.collection=collection;h.scene=scene;h.index=index;h.location=l.location;h.uuid=l.uuid;
            s.read(scene+SceneUuid,h.sceneUuid.data(),16);f->second=h;++c.holders;};
#ifndef MUTANT_UNITCENSUS_SCENES
        if(!walk(s,c,pointer(s,scene+SceneInstances),0,each)||!walk(s,c,pointer(s,scene+SceneFixed),0,each))return;
#else
        (void)each;
#endif
    }
}
// Route 2: the streaming manager's loaded file collections, by address and by UUID (a template of a live copy).
void files(const discovery::Sampler& s,Census& c,Wanted& w){
    const uint64_t M=pointer(s,s.base+StreamSlot),buckets=M?pointer(s,M+StreamMap):0;const auto size=M?value<uint32_t>(s,M+StreamMapSize):std::nullopt;
    if(!M||!buckets||!size||*size>MaxBuckets)return;
    c.mapKnown=true;c.buckets=*size;std::vector<uint64_t> list;
    for(uint32_t b=0;b<*size;++b){const uint64_t bucket=buckets+uint64_t(b)*BucketSize;uint32_t hash=0;
        if(!s.readOnce(bucket,&hash,4)||!hash)continue;
        const auto n=value<int32_t>(s,bucket+BucketCount);const uint64_t entries=pointer(s,bucket+BucketEntries);
        if(!n||*n<=0||*n>int32_t(MaxBucketEntries)||!entries)continue;
        list.assign(size_t(*n),0);if(!s.readOnce(entries,list.data(),8*list.size()))continue;
        for(uint64_t entry:list){if(!entry)continue;++c.entries;
            const uint64_t object=pointer(s,entry+EntryObject);if(!object)continue;
            auto fill=[&](std::optional<Holder>& h,Found how,uint64_t collection,int index){
                if(h){return;}
                Holder o;o.how=how;o.collection=collection;o.index=index;o.location=cstr(s,pointer(s,entry));s.read(entry+EntryUuid,o.uuid.data(),16);h=o;++c.holders;};
            auto each=[&](uint64_t collection,uint64_t o,int index){
                if(auto f=w.byAddress.find(o);f!=w.byAddress.end()){fill(f->second,Found::File,collection,index);return;}
#ifndef MUTANT_UNITCENSUS_UUID
                Uuid u{};if(w.byUuid.empty()||!s.read(o+ResObjectUuid,u.data(),16))return;
                if(auto k=w.byUuid.find(u);k!=w.byUuid.end())fill(w.byAddress[k->second],Found::Template,collection,index);
#endif
            };
            if(auto f=w.byAddress.find(object);f!=w.byAddress.end())fill(f->second,Found::File,0,-1);
            if(!walk(s,c,object,0,each))return;
        }
    }
}
void readUnit(const discovery::Sampler& s,Unit& u,const std::vector<uint32_t>& reinforced){
    u.vtable=pointer(s,u.address);u.type=u.vtable?typeOf(s,u.vtable):0;u.className=typeName(s,u.type);
    if(u.type)u.typeId=value<uint16_t>(s,u.type+game::RTTI::TypeId);
    u.family=familyOf(s,u.type);u.actorUnit=derives(s,u.type,s.base+game::GameActorUnit::Descriptor);
    u.first=value<uint32_t>(s,u.address+game::GameActorUnit::FirstId);u.pool=value<uint32_t>(s,u.address+game::GameActorUnit::ActorCount);u.extra=value<uint32_t>(s,u.address+UnitExtra);
    u.resource=pointer(s,u.address+game::GameActorUnit::Resource);
    if(u.resource){
        u.resourceVtable=pointer(s,u.resource);u.resourceClass=typeName(s,u.resourceVtable?typeOf(s,u.resourceVtable):0);
        s.read(u.resource+ResUuid,u.originalUuid.data(),16);s.read(u.resource+ResObjectUuid,u.objectUuid.data(),16);
        u.rPool=value<uint32_t>(s,u.resource+ResPool);u.rEntities=value<uint32_t>(s,u.resource+ResEntities);
        u.rDefault=value<uint8_t>(s,u.resource+ResDefault);
        u.body=link(s,u.resource+ResBody);
        if(u.family==Family::Mule||u.family==Family::Catcher)u.rType=value<uint8_t>(s,u.resource+ResType);
        if(u.family==Family::Mule){
            u.config=pointer(s,u.resource+ResConfig);u.unitConfig=pointer(s,u.resource+ResUnitConfig);u.lowLod=pointer(s,u.resource+ResLowLod);
            u.rReinforce=value<int32_t>(s,u.resource+ResReinforceMax);u.variation=pointer(s,u.resource+ResVariation);
        }else if(u.family==Family::Catcher)u.parameter=pointer(s,u.resource+ResConfig);
    }
    const uint64_t actors=pointer(s,u.address+game::GameActorUnit::Actors);
#ifndef MUTANT_UNITCENSUS_POOLCAP
    if(!u.pool||*u.pool>MaxPool||(*u.pool&&!actors))return;
#else
    if(!u.pool||(*u.pool&&!actors))return;
#endif
    std::vector<uint64_t> list(*u.pool);if(*u.pool&&!s.readOnce(actors,list.data(),8*list.size()))return;
    u.actorsKnown=true;std::vector<uint32_t> camps;
    for(uint64_t a:list){if(!a)continue;
        const auto live=value<uint8_t>(s,a+game::GameActor::Live);if(!live||!*live)continue;
        ++u.live;if(value<uint32_t>(s,a+game::GameActor::Lod)==std::optional<uint32_t>(2))++u.realized;
        const auto id=value<uint32_t>(s,a+game::GameActor::Id);
        if(id&&std::find(reinforced.begin(),reinforced.end(),*id&0x1fffff)!=reinforced.end())++u.reinforced;
        if(u.family==Family::Mule){const auto camp=value<uint32_t>(s,a+ActorCamp);
            if(camp&&(*camp&0x1fffff)!=0x1fffff&&*camp&&std::find(camps.begin(),camps.end(),*camp)==camps.end())camps.push_back(*camp);}
    }
    u.camps=unsigned(camps.size());
}
using ::json::quote;   // a control character in a location is escaped, so the census line stays valid JSON
std::string place(const std::array<double,3>& p){std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);o<<p[0]<<","<<p[1]<<","<<p[2];return o.str();}
std::string fileText(const std::optional<Holder>& h,bool searched){
    if(!searched){return "not searched";}
    if(!h){return "none found";}
    std::ostringstream o;o<<quote(h->location)<<" uuid "<<hexUuid(h->uuid);
    if(h->how==Found::Scene)o<<" (object "<<h->index<<" of scene "<<hex(h->scene)<<" uuid "<<hexUuid(h->sceneUuid)<<", collection "<<hex(h->collection)<<")";
    else if(h->how==Found::Template)o<<" (template: object "<<h->index<<" of collection "<<hex(h->collection)<<" has its UUID)";
    else if(h->index>=0)o<<" (object "<<h->index<<" of collection "<<hex(h->collection)<<")";else o<<" (the entry's own object)";
    return o.str();
}
std::string fileJson(const std::optional<Holder>& h){
    if(!h){return "null";}
    std::ostringstream o;
    o<<"{\"how\":\""<<(h->how==Found::Scene?"scene":h->how==Found::Template?"template":"file")<<"\",\"location\":"<<quote(h->location)<<",\"uuid\":\""<<hexUuid(h->uuid)
     <<"\",\"scene\":\""<<hex(h->scene)<<"\",\"scene_uuid\":\""<<hexUuid(h->sceneUuid)<<"\",\"collection\":\""<<hex(h->collection)<<"\",\"index\":"<<h->index<<"}";
    return o.str();
}
template<class T> std::string opt(const std::optional<T>& v){return v?std::to_string(*v):"?";}
template<class T> std::string optJson(const std::optional<T>& v){return v?std::to_string(*v):"null";}
const Unit* firstOf(const Census& c,Family f,int type=-1){
    for(const auto& u:c.units)if(u.family==f&&(type<0||u.rType==std::optional<uint8_t>(uint8_t(type))))return &u;
    return nullptr;
}
}
const std::vector<FamilyType>& families(){
    static const std::vector<FamilyType> all={
        {Family::Catcher,"catcher",FamilyDescriptor::Catcher},{Family::Jellyfish,"jellyfish",FamilyDescriptor::Jellyfish},{Family::Gazer,"gazer",FamilyDescriptor::Gazer},
        {Family::Mule,"mule",FamilyDescriptor::Mule},{Family::MuleCamp,"mulecamp",FamilyDescriptor::MuleCamp},{Family::Higgs,"higgs",FamilyDescriptor::Higgs},
        {Family::Cliff,"cliff",FamilyDescriptor::Cliff},{Family::Amelie,"amelie",FamilyDescriptor::Amelie},{Family::Airplane,"airplane",FamilyDescriptor::Airplane},
        {Family::FixedGun,"fixedgun",FamilyDescriptor::FixedGun},{Family::ShellLauncher,"shelllauncher",FamilyDescriptor::ShellLauncher},{Family::DeliveryBot,"deliverybot",FamilyDescriptor::DeliveryBot},
        {Family::DeliveryPoint,"deliverypoint",FamilyDescriptor::DeliveryPoint},{Family::Baggage,"baggage",FamilyDescriptor::Baggage},{Family::Cart,"cart",FamilyDescriptor::Cart},
        {Family::Truck,"truck",FamilyDescriptor::Truck},{Family::Motorbike,"motorbike",FamilyDescriptor::Motorbike},{Family::SpeedCar,"speedcar",FamilyDescriptor::SpeedCar},
        {Family::Player,"player",FamilyDescriptor::Player}};
    return all;
}
const char* familyName(Family f){for(const auto& x:families())if(x.family==f)return x.name;return "unknown";}
const char* muleTypeName(int t){static const char* n[]={"Normal","Friendly","Demens","Warriors_Particle","Warriors_Battle"};return t>=0&&t<5?n[t]:"?";}
const char* catcherTypeName(int t){static const char* n[]={"octopus","quad","whale","titan","ghost","reserve5","reserve6","reserve7","any"};return t>=0&&t<9?n[t]:"?";}
std::string hexUuid(const Uuid& u){std::ostringstream o;o<<std::hex<<std::setfill('0');for(auto b:u)o<<std::setw(2)<<unsigned(b);return o.str();}

std::optional<Command> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
#ifndef MUTANT_UNITCENSUS_STAMP
    if(stamp.empty()||w.size()<2||w.back()!=stamp)return {};
#endif
    if(w.size()<2||w[0]!="unitcensus")return {};
    w.pop_back();Command c;
    auto number=[](const std::string& t,long lo,long hi)->std::optional<long>{
        if(t.empty()||t.find_first_not_of("0123456789")!=std::string::npos||t.size()>6)return {};
        const long v=std::stol(t);if(v<lo||v>hi)return {};return v;};
    for(size_t i=1;i<w.size();++i){const std::string& t=w[i];
        if(t=="json"){if(c.json)return {};c.json=true;}
        else if(t=="noloc"){if(!c.locations)return {};c.locations=false;}
        else if(t.rfind("lines=",0)==0){auto v=number(t.substr(6),1,MaxLines);
#ifndef MUTANT_UNITCENSUS_LINES
            if(!v)return {};
#else
            if(!v)v=100000;
#endif
            c.lines=unsigned(*v);}
        else if(t.rfind("muletype=",0)==0){auto v=number(t.substr(9),0,4);if(!v||c.muleType)return {};c.muleType=int(*v);}
        else if(t.rfind("catcher=",0)==0){auto v=number(t.substr(8),0,8);if(!v||c.catcherType)return {};c.catcherType=int(*v);}
        else{if(!c.match.empty()||t.size()>64)return {};c.match=lower(t);}
    }
    return c;
}
std::string refusal(const Gate& g){
#ifndef MUTANT_UNITCENSUS_LAB
    if(!g.lab)return "needs puppet_probe and command files";
#endif
#ifndef MUTANT_UNITCENSUS_THREAD
    if(!g.thread)return "not on the game thread";
#endif
#ifndef MUTANT_UNITCENSUS_WORLD
    if(!g.loaded)return "no settled loaded world (loading, Game Over or no world)";
#endif
    return {};
}
Census read(const discovery::Sampler& s,bool locations){
    const auto started=std::chrono::steady_clock::now();Census c;const uint64_t M=pointer(s,s.base+game::GameActorManager::Slot);
    if(!M){c.why="no actor manager";return c;}
    const auto n=value<int32_t>(s,M+game::GameActorManager::UnitCount);const uint64_t array=pointer(s,M+game::GameActorManager::Units);
#ifndef MUTANT_UNITCENSUS_UNITCAP
    if(!n||*n<0||uint32_t(*n)>MaxUnits||(*n&&!array)){c.why="actor manager's unit list unreadable";return c;}
#else
    if(!n||*n<0||(*n&&!array)){c.why="actor manager's unit list unreadable";return c;}
#endif
    c.unitCount=uint32_t(*n);std::vector<uint64_t> units(static_cast<size_t>(*n));
    if(*n&&!s.read(array,units.data(),8*units.size())){c.why="actor manager's unit array unreadable";return c;}
    c.known=true;
    // Reinforcement ids (MULE family): {i32 count, i32 capacity, data}.
    std::vector<uint32_t> reinforced;
    if(auto rn=value<int32_t>(s,s.base+ReinforceIds);rn&&*rn>=0&&*rn<=4096){const uint64_t data=pointer(s,s.base+ReinforceIds+8);
        reinforced.assign(size_t(*rn),0);if(*rn&&(!data||!s.read(data,reinforced.data(),4*reinforced.size())))reinforced.clear();
        else c.reinforcements=*rn;
        for(auto& id:reinforced)id&=0x1fffff;}
    for(uint64_t a:units){Unit u;u.address=a;if(a)readUnit(s,u,reinforced);c.units.push_back(u);}
    // Catcher manager.
    c.catcher=pointer(s,s.base+game::DSCatcherManager::Slot);
    if(c.catcher){
        const auto nr=value<int32_t>(s,c.catcher+game::DSCatcherManager::RecordCount);const uint64_t recs=pointer(s,c.catcher+game::DSCatcherManager::Records);
        const auto nt=value<int32_t>(s,c.catcher+game::DSCatcherManager::TerritoryCount);const uint64_t terr=pointer(s,c.catcher+game::DSCatcherManager::Territories);
        if(nr&&*nr>=0&&*nr<=int32_t(MaxRecords)&&(!*nr||recs)&&nt&&*nt>=0&&*nt<=int32_t(MaxTerritories)&&(!*nt||terr)){
            c.catcherKnown=true;c.firstParameter=pointer(s,c.catcher+game::DSCatcherManager::FirstParam);
            c.running=value<uint32_t>(s,c.catcher+game::DSCatcherManager::Running).value_or(0);c.cleared=value<int32_t>(s,c.catcher+game::DSCatcherManager::ClearedCount).value_or(-1);
            for(int32_t i=0;i<*nr;++i){Record r;r.address=recs+uint64_t(i)*game::CatcherRecord::Stride;r.entity=pointer(s,r.address+game::CatcherRecord::Entity);
                r.id=value<uint32_t>(s,r.address+game::CatcherRecord::Id).value_or(0);r.type=value<uint8_t>(s,r.address+game::CatcherRecord::Type).value_or(255);
                r.territory=pointer(s,r.address+game::CatcherRecord::Territory);r.active=value<uint8_t>(s,r.address+game::CatcherRecord::Ended)==std::optional<uint8_t>(0);
                r.percent=value<float>(s,r.address+game::CatcherRecord::Percent).value_or(NAN);r.slot=value<int32_t>(s,r.address+game::CatcherRecord::Slot).value_or(-1);
                c.records.push_back(r);}
            for(int32_t i=0;i<*nt;++i){Territory t;t.address=pointer(s,terr+8*uint64_t(i));if(!t.address){c.territories.push_back(t);continue;}
                s.read(t.address+game::DSCatcherTerritoryLocator::UUID,t.uuid.data(),16);s.read(t.address+game::DSCatcherTerritoryLocator::Centre,t.centre.data(),24);
                t.radius=value<float>(s,t.address+game::DSCatcherTerritoryLocator::Radius).value_or(NAN);t.resource=pointer(s,t.address+game::DSCatcherTerritoryLocator::Resource);
                t.scene=pointer(s,t.address+game::DSCatcherTerritoryLocator::Scene);if(t.resource)t.type=value<uint8_t>(s,t.resource+ResType);
                for(auto& u:c.units)if(u.resource&&u.resource==t.resource)++u.territories;
                c.territories.push_back(t);}
        }
    }
    c.gazer=pointer(s,s.base+game::GazerManager::Slot);
    if(c.gazer){c.timefall=value<uint8_t>(s,c.gazer+game::GazerManager::Timefall);c.btAreas=value<int32_t>(s,c.gazer+game::GazerManager::AreaCount);c.btActive=value<int32_t>(s,c.gazer+game::GazerManager::Active);}
    c.mule=pointer(s,s.base+game::MuleManager::Slot);if(c.mule)c.camps=value<int32_t>(s,c.mule+MuleCamps);
    c.hunter=pointer(s,s.base+game::HunterManager::Slot);if(c.hunter)c.hunterCrowd=value<uint32_t>(s,c.hunter+game::HunterManager::CrowdWeak);
    c.jellyfish=pointer(s,s.base+game::DSCatcherJellyfishManager::Slot);
    if(locations){
        c.locations=true;Wanted w;Uuid none{};
        for(const auto& u:c.units)if(u.resource){w.byAddress[u.resource];
            if(u.originalUuid!=none){w.byUuid.emplace(u.originalUuid,u.resource);}
            if(u.objectUuid!=none){w.byUuid.emplace(u.objectUuid,u.resource);}}
        for(const auto& t:c.territories)if(t.address){w.byAddress[t.address];if(t.uuid!=none){w.byUuid.emplace(t.uuid,t.address);}}
        scenes(s,c,w);
        if(!c.mapTruncated)files(s,c,w);
        for(auto& u:c.units)if(u.resource)u.file=w.byAddress[u.resource];
        for(auto& t:c.territories)if(t.address)t.file=w.byAddress[t.address];
    }
    c.micros=uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count());
    return c;
}
bool selected(const Unit& u,const Command& c){
    if(c.muleType&&(u.family!=Family::Mule||u.rType!=std::optional<uint8_t>(uint8_t(*c.muleType))))return false;
    if(c.catcherType&&(u.family!=Family::Catcher||u.rType!=std::optional<uint8_t>(uint8_t(*c.catcherType))))return false;
    if(c.match.empty())return true;
    for(const std::string* t:{&u.className,&u.resourceClass,&u.body.location})if(lower(*t).find(c.match)!=std::string::npos)return true;
    if(std::string(familyName(u.family)).find(c.match)!=std::string::npos)return true;
    return u.file&&lower(u.file->location).find(c.match)!=std::string::npos;
}
namespace {
std::string unitLine(const Unit& u,size_t i,const Census& c){
    std::ostringstream o;
    o<<"UNITCENSUS unit #"<<i<<" "<<hex(u.address)<<" class "<<(u.className.empty()?"?":u.className)<<" family "<<familyName(u.family)
     <<" vtable "<<hex(u.vtable)<<" type id "<<opt(u.typeId)<<(u.actorUnit?"":" (not a GameActorUnit by its type)")<<" first "<<opt(u.first)<<" pool "<<opt(u.pool)
     <<" live "<<(u.actorsKnown?std::to_string(u.live):"?")<<" realized "<<(u.actorsKnown?std::to_string(u.realized):"?");
    if(u.family==Family::Mule)o<<" reinforcements made (+0x250) "<<opt(u.extra)<<" reinforced live "<<u.reinforced<<" camps "<<u.camps;
    if(u.family==Family::Catcher)o<<" entity slots (+0x250) "<<opt(u.extra)<<" territories "<<u.territories;
    o<<" | resource "<<hex(u.resource);
    if(u.resource){
        o<<" "<<(u.resourceClass.empty()?"?":u.resourceClass)<<" uuid "<<hexUuid(u.originalUuid)<<" object "<<hexUuid(u.objectUuid)
         <<" R+0x20 "<<opt(u.rPool)<<" R+0x24 "<<opt(u.rEntities)<<" default "<<opt(u.rDefault);
        if(u.family==Family::Mule){o<<" R+0x78 "<<opt(u.rReinforce)<<" muletype "<<opt(u.rType);if(u.rType)o<<" "<<muleTypeName(*u.rType);
            o<<" config "<<hex(u.config)<<" unit config "<<hex(u.unitConfig)<<" low-LOD "<<hex(u.lowLod)<<" variation "<<hex(u.variation);}
        if(u.family==Family::Catcher){o<<" catcher type "<<opt(u.rType);if(u.rType)o<<" "<<catcherTypeName(*u.rType);o<<" parameter "<<hex(u.parameter);}
        o<<" | body "<<(!u.body.readable?"unreadable":!u.body.entry?"no link":u.body.loaded?"loaded":"linked")
         <<(u.body.entry?" "+quote(u.body.location)+" uuid "+hexUuid(u.body.uuid)+" data "+hex(u.body.object):std::string());
        o<<" | file "<<fileText(u.file,c.locations);
    }
    return o.str()+"\n";
}
}
std::vector<std::string> text(const Census& c,const Command& cmd){
    std::vector<std::string> out;
    if(!c.known){out.push_back("UNITCENSUS refused: "+c.why+"\n");return out;}
    size_t shown=0,matched=0;
    for(size_t i=0;i<c.units.size();++i){const auto& u=c.units[i];if(!u.address||!selected(u,cmd))continue;++matched;
#ifndef MUTANT_UNITCENSUS_OUTPUT
        if(shown>=cmd.lines)continue;
#endif
        ++shown;out.push_back(unitLine(u,i,c));}
    if(matched>shown)out.push_back("UNITCENSUS truncated: "+std::to_string(matched-shown)+" more unit(s) matched; lines=N or a filter\n");
    if(!c.catcherKnown)out.push_back(std::string("UNITCENSUS catcher manager ")+(c.catcher?"unreadable":"absent")+"\n");
    for(size_t i=0;i<c.records.size()&&i<64;++i){const auto& r=c.records[i];std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
        o<<"UNITCENSUS fight #"<<i<<" id "<<hex(r.id)<<" type "<<int(r.type)<<" "<<catcherTypeName(r.type)<<" "<<(r.active?"active":"ended")
         <<" entity "<<hex(r.entity)<<" territory "<<hex(r.territory)<<" effect slot "<<r.slot<<" life "<<r.percent<<"%\n";out.push_back(o.str());}
    for(size_t i=0;i<c.territories.size()&&i<64;++i){const auto& t=c.territories[i];std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
        o<<"UNITCENSUS territory #"<<i<<" "<<hex(t.address)<<" uuid "<<hexUuid(t.uuid)<<" type "<<opt(t.type);if(t.type)o<<" "<<catcherTypeName(*t.type);
        o<<" centre "<<place(t.centre)<<" radius "<<t.radius<<" resource "<<hex(t.resource)<<" scene record "<<hex(t.scene)<<" | file "<<fileText(t.file,c.locations)<<"\n";
        out.push_back(o.str());}
    auto special=[&](const char* what,const Unit* u){std::ostringstream o;o<<"UNITCENSUS "<<what<<": ";
        if(!u)o<<"absent";else o<<"unit "<<hex(u->address)<<" pool "<<opt(u->pool)<<" live "<<u->live<<" realized "<<u->realized<<" R+0x24 "<<opt(u->rEntities)<<" resource "<<hex(u->resource);
        out.push_back(o.str()+"\n");};
    special("ghost catcher unit",firstOf(c,Family::Catcher,4));special("jellyfish unit",firstOf(c,Family::Jellyfish));
    {std::ostringstream o;
        o<<"UNITCENSUS managers: catcher "<<hex(c.catcher)<<" records "<<c.records.size()<<" active "
         <<std::count_if(c.records.begin(),c.records.end(),[](const Record& r){return r.active;})<<" running "<<c.running
         <<" first parameter "<<hex(c.firstParameter)<<" cleared spheres "<<c.cleared<<" territories "<<c.territories.size()
         <<"; gazer "<<hex(c.gazer)<<" timefall "<<(c.timefall?std::to_string(int(*c.timefall)):"?")<<" BT areas "<<opt(c.btAreas)<<" active "<<opt(c.btActive)
         <<"; mule "<<hex(c.mule)<<" camps "<<opt(c.camps)<<" reinforcements "<<opt(c.reinforcements)
         <<"; hunter "<<hex(c.hunter)<<" crowd "<<opt(c.hunterCrowd)<<"; jellyfish manager "<<hex(c.jellyfish)<<"\n";
        out.push_back(o.str());}
    {unsigned live=0,realized=0;for(const auto& u:c.units){live+=u.live;realized+=u.realized;}
        std::ostringstream o;o<<"UNITCENSUS summary: units "<<c.unitCount<<" matched "<<matched<<" shown "<<shown<<" live actors "<<live<<" realized "<<realized
         <<" fights "<<c.records.size()<<" territories "<<c.territories.size();
        if(!c.locations)o<<"; locations not searched";
        else o<<"; scenes "<<(c.scenesKnown?std::to_string(c.scenes):"unreadable")<<", streaming map "<<(c.mapKnown?std::to_string(c.buckets)+" buckets "+std::to_string(c.entries)+" entries":"unreadable")
              <<", "<<c.collections<<" collections "<<c.objects<<" objects searched, "<<c.holders<<" holder(s)"<<(c.mapTruncated?" TRUNCATED":"");
        o<<"; took "<<(c.micros/1000)<<" ms";
        out.push_back(o.str()+"\n");}
    return out;
}
std::string json(const Census& c,const Command& cmd){
    std::ostringstream o;o<<"UNITCENSUS json {\"known\":"<<(c.known?"true":"false");
    if(!c.known){o<<",\"why\":"<<quote(c.why)<<"}\n";return o.str();}
    o<<",\"units\":[";size_t shown=0,matched=0;
    for(size_t i=0;i<c.units.size();++i){const auto& u=c.units[i];if(!u.address||!selected(u,cmd))continue;++matched;
        if(shown>=cmd.lines)continue;
        o<<(shown++?",":"")<<"{\"index\":"<<i<<",\"address\":\""<<hex(u.address)<<"\",\"class\":"<<quote(u.className)<<",\"family\":\""<<familyName(u.family)
         <<"\",\"actor_unit\":"<<(u.actorUnit?"true":"false")<<",\"vtable\":\""<<hex(u.vtable)<<"\",\"type_id\":"<<optJson(u.typeId)<<",\"first\":"<<optJson(u.first)<<",\"pool\":"<<optJson(u.pool)
         <<",\"live\":"<<(u.actorsKnown?std::to_string(u.live):"null")<<",\"realized\":"<<(u.actorsKnown?std::to_string(u.realized):"null")
         <<",\"extra_250\":"<<optJson(u.extra)<<",\"reinforced_live\":"<<u.reinforced<<",\"camps\":"<<u.camps<<",\"territories\":"<<u.territories
         <<",\"resource\":\""<<hex(u.resource)<<"\",\"resource_class\":"<<quote(u.resourceClass)<<",\"uuid\":\""<<hexUuid(u.originalUuid)
         <<"\",\"object_uuid\":\""<<hexUuid(u.objectUuid)<<"\",\"r_pool\":"<<optJson(u.rPool)<<",\"r_entities\":"<<optJson(u.rEntities)
         <<",\"r_reinforce\":"<<optJson(u.rReinforce)<<",\"r_type\":"<<(u.rType?std::to_string(int(*u.rType)):"null")<<",\"r_default\":"<<(u.rDefault?std::to_string(int(*u.rDefault)):"null")
         <<",\"config\":\""<<hex(u.config)<<"\",\"unit_config\":\""<<hex(u.unitConfig)<<"\",\"low_lod\":\""<<hex(u.lowLod)<<"\",\"variation\":\""<<hex(u.variation)
         <<"\",\"parameter\":\""<<hex(u.parameter)<<"\",\"body\":{\"readable\":"<<(u.body.readable?"true":"false")<<",\"linked\":"<<(u.body.entry?"true":"false")
         <<",\"loaded\":"<<(u.body.loaded?"true":"false")<<",\"location\":"<<quote(u.body.location)<<",\"uuid\":\""<<hexUuid(u.body.uuid)<<"\",\"data\":\""<<hex(u.body.object)
         <<"\"},\"file\":"<<fileJson(u.file)<<"}";}
    o<<"],\"matched\":"<<matched<<",\"shown\":"<<shown<<",\"unit_count\":"<<c.unitCount<<",\"records\":[";
    for(size_t i=0;i<c.records.size();++i){const auto& r=c.records[i];
        o<<(i?",":"")<<"{\"id\":\""<<hex(r.id)<<"\",\"type\":"<<int(r.type)<<",\"active\":"<<(r.active?"true":"false")<<",\"entity\":\""<<hex(r.entity)
         <<"\",\"territory\":\""<<hex(r.territory)<<"\",\"slot\":"<<r.slot<<",\"percent\":"<<(std::isfinite(r.percent)?std::to_string(r.percent):"null")<<"}";}
    o<<"],\"territories\":[";
    for(size_t i=0;i<c.territories.size();++i){const auto& t=c.territories[i];
        o<<(i?",":"")<<"{\"address\":\""<<hex(t.address)<<"\",\"uuid\":\""<<hexUuid(t.uuid)<<"\",\"type\":"<<(t.type?std::to_string(int(*t.type)):"null")
         <<",\"centre\":["<<(std::isfinite(t.centre[0])?std::to_string(t.centre[0]):"null")<<","<<(std::isfinite(t.centre[1])?std::to_string(t.centre[1]):"null")<<","
         <<(std::isfinite(t.centre[2])?std::to_string(t.centre[2]):"null")<<"],\"radius\":"<<(std::isfinite(t.radius)?std::to_string(t.radius):"null")
         <<",\"resource\":\""<<hex(t.resource)<<"\",\"scene\":\""<<hex(t.scene)<<"\",\"file\":"<<fileJson(t.file)<<"}";}
    o<<"],\"managers\":{\"catcher\":\""<<hex(c.catcher)<<"\",\"catcher_known\":"<<(c.catcherKnown?"true":"false")<<",\"running\":"<<c.running
     <<",\"first_parameter\":\""<<hex(c.firstParameter)<<"\",\"cleared\":"<<c.cleared<<",\"gazer\":\""<<hex(c.gazer)<<"\",\"timefall\":"<<(c.timefall?std::to_string(int(*c.timefall)):"null")
     <<",\"bt_areas\":"<<optJson(c.btAreas)<<",\"bt_active\":"<<optJson(c.btActive)<<",\"mule\":\""<<hex(c.mule)<<"\",\"camps\":"<<optJson(c.camps)
     <<",\"reinforcements\":"<<optJson(c.reinforcements)<<",\"hunter\":\""<<hex(c.hunter)<<"\",\"hunter_crowd\":"<<optJson(c.hunterCrowd)<<",\"jellyfish\":\""<<hex(c.jellyfish)<<"\"}";
    o<<",\"streaming\":{\"searched\":"<<(c.locations?"true":"false")<<",\"known\":"<<(c.mapKnown?"true":"false")<<",\"buckets\":"<<c.buckets<<",\"entries\":"<<c.entries
     <<",\"collections\":"<<c.collections<<",\"objects\":"<<c.objects<<",\"holders\":"<<c.holders<<",\"scenes\":"<<c.scenes<<",\"micros\":"<<c.micros<<",\"truncated\":"<<(c.mapTruncated?"true":"false")<<"}}\n";
    return o.str();
}
}
