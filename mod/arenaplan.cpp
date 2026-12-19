#include "arenaplan.h"
#include "image.h"
#include "codepins.h"
#include <array>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>
#include "gamelayout.h"
#include "buildsel.h"
namespace mod::arenaplan {
const codepins::Table& pinTable(){
    static const codepins::Table t={{"lookup",Lookup,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x0f,0x5e,0xc2},
#ifndef MUTANT_ARENAPLAN_PIN_STEAM_BYTES
        {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}
#endif
        }};
    return t;
}
namespace {
template<class T> bool read(const discovery::Sampler& s,uint64_t a,T& v){
    const bool ok=s.readStrict(a,&v,sizeof v);
#ifdef MUTANT_ARENAPLAN_READ
    (void)ok;return true;
#else
    return ok;
#endif
}
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
// Raw byte order, matching the full UUID inventories; never truncate a load key.
std::string uuid(const Uuid& v){std::ostringstream o;o<<std::hex<<std::setfill('0');for(auto b:v)o<<std::setw(2)<<unsigned(b);return o.str();}
bool pin(const discovery::Sampler& s){
    return codepins::compare(s,pinTable()[0]).empty();
}
struct Fact {uint64_t object=0;Uuid key{};};
bool fact(const discovery::Sampler& s,uint64_t at,Fact& f){
    if(!read(s,at,f.object))return false;
    if(!f.object)return true;
    uint64_t vt=0;if(!read(s,f.object,vt)||!read(s,f.object+8,f.key))return false;
#ifndef MUTANT_ARENAPLAN_FACT
    if(vt!=s.base+FactClass)return false;
#endif
    return true;
}
}
std::optional<Boss> parse(const std::string& text,const std::string& stamp){
    std::istringstream in(text);std::string verb,boss,token,extra;
    if(!(in>>verb>>boss>>token)||verb!="arenaplan"||(in>>extra))return std::nullopt;
#ifndef MUTANT_ARENAPLAN_STAMP
    if(stamp.empty()||token!=stamp)return std::nullopt;
#else
    (void)stamp;
#endif
    if(boss=="titan")return Boss::Titan;
    if(boss=="whale")return Boss::Whale;
    return std::nullopt;
}
std::string hexUuid(const Uuid& v){return uuid(v);}
std::optional<Plan> read(const discovery::Sampler& s,Boss boss,const Gate& g,const LookupFn& lookup,std::string& why){
    Plan p;p.id=boss==Boss::Titan?20610:25640;
    auto refuse=[&](const std::string& reason){why=reason;return std::nullopt;};
#ifndef MUTANT_ARENAPLAN_LAB
    if(!g.lab)return refuse("needs puppet_probe");
#endif
#ifndef MUTANT_ARENAPLAN_THREAD
    if(!g.thread)return refuse("not on the game thread");
#endif
#ifndef MUTANT_ARENAPLAN_LOADED
    if(!g.loaded)return refuse("world/room unavailable or loading");
#endif
    (void)g;
    uint64_t system=0;
    if(!read(s,s.base+game::DSMissionSystem::Slot,system)||!system)return refuse("mission system unavailable");
    if(!lookup)return refuse("no read-only lookup adapter");
#ifndef MUTANT_ARENAPLAN_PIN
    if(!pin(s))return refuse("lookup 0x333b210 differs from the pinned image");
#else
    (void)pin;
#endif
#ifndef MUTANT_ARENAPLAN_RECORDS_THIS
    p.record=lookup(buildsel::missionRecordsThis(s,system+game::DSMissionSystem::Records),p.id,0xff);
#else
    p.record=lookup(system+game::DSMissionSystem::Records,p.id,0xff);   // the mutant: the Steam argument on every build
#endif
    if(!p.record)return refuse("mission record absent in this save");
    uint64_t vt=0,resourceId=0;
    if(!read(s,p.record,p.resource)||!p.resource||!read(s,p.resource,vt)||!read(s,p.resource+8,p.resourceKey)||
       !read(s,p.resource+0x38,resourceId)||!read(s,p.resource+0x88,p.area))
        return refuse("mission resource unreadable");
#ifndef MUTANT_ARENAPLAN_ID
    if(resourceId!=p.id)return refuse("mission resource id differs from requested id");
#endif
    if(vt==s.base+MainClass||vt==s.base+SubClass)p.sceneOffset=0x128;
    else if(vt==s.base+FreeClass)p.sceneOffset=0xb8;
#ifdef MUTANT_ARENAPLAN_CLASS
    else p.sceneOffset=0x128;
#else
    else return refuse("unsupported mission resource class "+hex(vt));
#endif
    p.klass=vt-s.base;
    if(!read(s,p.resource+p.sceneOffset,p.scene))return refuse("mission scene reference unreadable");
    Fact activation,unloading;
    if(p.scene){
        uint64_t sceneVt=0;
        if(!read(s,p.scene,sceneVt))return refuse("mission scene class unreadable");
#ifndef MUTANT_ARENAPLAN_SCENE
        if(sceneVt!=s.base+SceneClass)return refuse("scene reference is not DSMissionSceneResource");
#endif
        if(!read(s,p.scene+0x20,p.sceneKey)||!fact(s,p.scene+0x30,activation)||!fact(s,p.scene+0x38,unloading))
            return refuse("scene UUID or BooleanFact references unreadable/unsupported");
    }
    p.activation=activation.object;p.activationKey=activation.key;p.unloading=unloading.object;p.unloadingKey=unloading.key;
    uint64_t afterSystem=0,afterResource=0,afterScene=0,afterId=0;
#ifndef MUTANT_ARENAPLAN_SNAPSHOT
    if(!read(s,s.base+game::DSMissionSystem::Slot,afterSystem)||afterSystem!=system||!read(s,p.record,afterResource)||afterResource!=p.resource||
       !read(s,p.resource+0x38,afterId)||afterId!=resourceId||!read(s,p.resource+p.sceneOffset,afterScene)||afterScene!=p.scene)
        return refuse("mission/scene roots changed during inventory; retry when settled");
#else
    (void)afterSystem;(void)afterResource;(void)afterScene;(void)afterId;
#endif
    return p;
}
bool inspect(const discovery::Sampler& s,Boss boss,const Gate& g,const LookupFn& lookup,const Log& log){
    const uint64_t id=boss==Boss::Titan?20610:25640;
    const std::string head=std::string("ARENAPLAN ")+(boss==Boss::Titan?"titan":"whale")+" mission "+std::to_string(id)+": ";
    std::string why;const auto plan=read(s,boss,g,lookup,why);
    if(!plan){log(head+"refused: "+why+"\n");return false;}
    const Plan& p=*plan;
    auto describe=[](uint64_t object,const Uuid& key){return object?hex(object)+" UUID "+uuid(key):std::string("absent");};
    // Buffer the inventory until all required reads and the root recheck pass. Null != unreadable.
    std::ostringstream out;
    out<<head<<"read-only inventory; record "<<hex(p.record)<<", resource "<<hex(p.resource)<<", class "<<hex(p.klass)
       <<", resource UUID "<<uuid(p.resourceKey)<<", area "<<p.area<<"\n";
    out<<head<<"resource+"<<hex(p.sceneOffset)<<" mission scene "<<(p.scene?hex(p.scene):"absent")
       <<", scene UUID "<<(p.scene?uuid(p.sceneKey):"unknown")<<"\n";
    out<<head<<"activation "<<describe(p.activation,p.activationKey)<<", unloading "<<describe(p.unloading,p.unloadingKey)
       <<"; values unknown (no fact call); activation context RVA 0x4dd95f0\n";
    out<<head<<"candidate ActivateFreeMissionScene 0x33c6e50(resource UUID*, u8 enable, u8 allowDifferentRegion); "
          "ActivateMissionLargeScene 0x33c7010(resource UUID*, u8 enable); neither called\n";
    out<<head<<"arena association unknown here (arenascene reads the scene tree); "
          "direct request handle/unload unknown; no load or holds taken\n";
    log(out.str());return true;
}
LookupFn native(mod::ImageBase base){
#ifdef _WIN32
    return [base](uint64_t records,uint64_t id,uint8_t kinds){
        return reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint8_t)>(base+Lookup)(records,id,kinds);};
#else
    (void)base;return {};
#endif
}
}
