#include "arenaplan.h"
#include <array>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>
namespace mod::arenaplan {
namespace {
using Uuid=std::array<uint8_t,16>;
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
    const std::array<uint8_t,16> want={0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x0f,0x5e,0xc2};
    std::array<uint8_t,16> got{};return read(s,s.base+Lookup,got)&&got==want;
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
std::string describe(const Fact& f){return f.object?hex(f.object)+" UUID "+uuid(f.key):"absent";}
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
bool inspect(const discovery::Sampler& s,Boss boss,const Gate& g,const LookupFn& lookup,const Log& log){
    const uint64_t id=boss==Boss::Titan?20610:25640;
    const std::string head=std::string("ARENAPLAN ")+(boss==Boss::Titan?"titan":"whale")+" mission "+std::to_string(id)+": ";
    auto refuse=[&](const std::string& why){log(head+"refused: "+why+"\n");return false;};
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
    if(!read(s,s.base+MissionSlot,system)||!system)return refuse("mission system unavailable");
    if(!lookup)return refuse("no read-only lookup adapter");
#ifndef MUTANT_ARENAPLAN_PIN
    if(!pin(s))return refuse("lookup 0x333b210 differs from the pinned image");
#else
    (void)pin;
#endif
    const uint64_t rec=lookup(system+Records,id,0xff);
    if(!rec)return refuse("mission record absent in this save");
    uint64_t resource=0,vt=0,resourceId=0,scene=0;Uuid resourceKey{};
    if(!read(s,rec,resource)||!resource||!read(s,resource,vt)||!read(s,resource+8,resourceKey)||!read(s,resource+0x38,resourceId))
        return refuse("mission resource unreadable");
#ifndef MUTANT_ARENAPLAN_ID
    if(resourceId!=id)return refuse("mission resource id differs from requested id");
#endif
    uint64_t sceneOffset=0;
    if(vt==s.base+MainClass||vt==s.base+SubClass)sceneOffset=0x128;
    else if(vt==s.base+FreeClass)sceneOffset=0xb8;
#ifdef MUTANT_ARENAPLAN_CLASS
    else sceneOffset=0x128;
#else
    else return refuse("unsupported mission resource class "+hex(vt));
#endif
    if(!read(s,resource+sceneOffset,scene))return refuse("mission scene reference unreadable");
    Uuid sceneKey{};Fact activation,unloading;
    if(scene){
        uint64_t sceneVt=0;
        if(!read(s,scene,sceneVt))return refuse("mission scene class unreadable");
#ifndef MUTANT_ARENAPLAN_SCENE
        if(sceneVt!=s.base+SceneClass)return refuse("scene reference is not DSMissionSceneResource");
#endif
        if(!read(s,scene+0x20,sceneKey)||!fact(s,scene+0x30,activation)||!fact(s,scene+0x38,unloading))
            return refuse("scene UUID or BooleanFact references unreadable/unsupported");
    }
    uint64_t afterSystem=0,afterResource=0,afterScene=0,afterId=0;
#ifndef MUTANT_ARENAPLAN_SNAPSHOT
    if(!read(s,s.base+MissionSlot,afterSystem)||afterSystem!=system||!read(s,rec,afterResource)||afterResource!=resource||
       !read(s,resource+0x38,afterId)||afterId!=resourceId||!read(s,resource+sceneOffset,afterScene)||afterScene!=scene)
        return refuse("mission/scene roots changed during inventory; retry when settled");
#else
    (void)afterSystem;(void)afterResource;(void)afterScene;(void)afterId;
#endif
    // Buffer the inventory until all required reads and the root recheck pass. Null != unreadable.
    std::ostringstream out;
    out<<head<<"read-only inventory; record "<<hex(rec)<<", resource "<<hex(resource)<<", class "<<hex(vt-s.base)
       <<", resource UUID "<<uuid(resourceKey)<<"\n";
    out<<head<<"resource+"<<hex(sceneOffset)<<" mission scene "<<(scene?hex(scene):"absent")
       <<", scene UUID "<<(scene?uuid(sceneKey):"unknown")<<"\n";
    out<<head<<"activation "<<describe(activation)<<", unloading "<<describe(unloading)
       <<"; values unknown (no fact call); activation context RVA 0x4dd95f0\n";
    out<<head<<"candidate ActivateFreeMissionScene 0x33c6e50(resource UUID*, u8 enable, u8 allowDifferentRegion); "
          "ActivateMissionLargeScene 0x33c7010(resource UUID*, u8 enable); neither called\n";
    out<<head<<"arena association unknown; scene/collection/territory/unit/body/parameter residency unknown; "
          "file hashes and streaming groups unknown; direct request handle/unload unknown; no load or holds taken\n";
    log(out.str());return true;
}
LookupFn native(uint64_t base){
#ifdef _WIN32
    return [base](uint64_t records,uint64_t id,uint8_t kinds){
        return reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint8_t)>(base+Lookup)(records,id,kinds);};
#else
    (void)base;return {};
#endif
}
}
