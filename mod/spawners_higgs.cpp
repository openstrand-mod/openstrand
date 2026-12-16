#include "spawners.h"
#include "codepatch.h"
#include "census.h"
#include "bodypool.h"
#include "multiboss.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include "enemy_poses.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "spawners_internal.h"
namespace mod::spawners {
using namespace detail;
// ---- Higgs retention and single-phase creation ----
bool higgsCommand(Verb v){return v>=Verb::HiggsInv&&v<=Verb::HiggsRelease;}
std::string higgsGate(const HiggsContext& c,Verb v){
    Command command;command.verb=v;
#ifndef MUTANT_HIGGS_GATE
    if(auto why=gate(c.gate,command);!why.empty())return why;
#else
    (void)command;
#endif
#ifndef MUTANT_HIGGS_REPLAY
    if(v!=Verb::HiggsKept&&v!=Verb::HiggsRelease&&v!=Verb::HiggsDrop&&!c.missionKnown)return "mission 20615 state unknown";
    // Live (replay 34): the mission lists do not show 20615 as running during its replay; the replay fact is the gate, and the keep itself needs the live Higgs actor.
    if(v==Verb::HiggsKeep&&c.replay!=1)return "higgskeep needs the Higgs replay (34) running";
    if((v==Verb::HiggsRestore||v==Verb::HiggsAt)&&(!c.settledWorld||c.replay!=0||c.replayPending||c.mission20615))
        return "needs settled open world, no replay running/armed, mission 20615 idle";
#endif
    return {};
}
bool HiggsState::world(uint64_t p,uint64_t m,bool loaded){
    bool changed=false;
#ifndef MUTANT_HIGGS_WORLD
    if(!loaded||!p||!m||p!=porter||m!=manager){changed=!owned.empty();owned.clear();}
#endif
    porter=loaded?p:0;manager=loaded?m:0;return changed;
}
namespace detail {
void higgsRequire(bool yes,const std::string& why){if(!yes)throw std::runtime_error(why);}
// A released Higgs whose private unit still holds the body he gave back (pending on unit+0x68): the unit is unlisted
// only once that body is given back and destroyed (bodypool.h), so he stays owned until then (higgsUnitSweep).
// Every actor of the Higgs unit's pool (1 for the replay's unit, N after humanload ... pool N), each checked: its class,
// its id (kind 20, first + slot), its live byte and its unit.
HiggsPool higgsPool(const discovery::Sampler& s,mod::ImageBase b,const KeptWarrior& k){
    HiggsPool p;uint64_t actors=0,r=0,unit=0;uint32_t first=0;
    higgsRequire(warriorUnits(s,b,k.resource,k.uuid,p.units)&&p.units.unit&&p.units.sameUuid==1,"missing/ambiguous Higgs unit or UUID");
    unit=p.units.unit;
#ifndef MUTANT_HIGGS_POOL
    higgsRequire(rvaOf(s,b,unit)==HiggsUnitVtable&&p.units.pool>=1&&p.units.pool<=MaxHiggsPool&&s.read(unit+game::GameActorUnit::Resource,&r,8)&&r==k.resource
        &&s.read(unit+game::GameActorUnit::FirstId,&first,4)&&first+p.units.pool<=8192&&s.read(unit+game::GameActorUnit::Actors,&actors,8)&&actors,"Higgs unit/pool contract differs");
    for(uint32_t i=0;i<p.units.pool;++i){HiggsSlot x;
        higgsRequire(s.read(actors+8*uint64_t(i),&x.actor,8)&&rvaOf(s,b,x.actor)==HiggsActorVtable
            &&s.read(x.actor+8,&x.id,4)&&(x.id&game::GameActor::NoActor)==((20u<<13)|(first+i))
            &&s.read(x.actor+game::GameActor::Live,&x.live,1)&&x.live<=1&&get<uint64_t>(s,x.actor+game::GameActor::Unit)==unit,
            "Higgs pool actor "+std::to_string(i)+" class/id/live contract differs");
        p.slots.push_back(x);}
#else
    (void)r;(void)first;actors=get<uint64_t>(s,unit+game::GameActorUnit::Actors);
    for(uint32_t i=0;i<p.units.pool&&i<MaxHiggsPool;++i){HiggsSlot x;x.actor=get<uint64_t>(s,actors+8*uint64_t(i));x.id=get<uint32_t>(s,x.actor+8);x.live=get<uint8_t>(s,x.actor+game::GameActor::Live);p.slots.push_back(x);}
#endif
    return p;
}
void higgsSame(const discovery::Sampler& s,mod::ImageBase b,const KeptHiggs& h,bool slots){
    const auto& k=h.refs;
#ifndef MUTANT_HIGGS_SAME
    higgsRequire(reflectedType(s,b,k.resource)==HiggsResourceType&&rvaOf(s,b,k.resource)==k.resourceVtable
        &&uuidAt(s,k.resource+game::BtUnitResource::Original)==k.uuid&&refs(s,k.resource),"held Higgs resource identity changed");
    for(const auto& hold:k.held)higgsRequire(rvaOf(s,b,hold.object)==hold.vtable&&refs(s,hold.object),hold.what+" changed or lost references");
    higgsRequire(reflectedType(s,b,h.config)==HiggsConfigType,"held config class changed");
#endif
    for(const auto& l:k.slots){uint64_t now=0;auto state=slotNow(s,b,k,l,now);
        higgsRequire(state==SlotNow::Kept||(!slots&&state==SlotNow::Restorable),slotText(s,b,k,l));}
    for(const auto& a:h.arrays){uint32_t n=0;uint64_t data=0;
        higgsRequire(s.read(a.owner+a.offset,&n,4)&&s.read(a.owner+a.offset+8,&data,8),"held array unreadable");
        if(!slots&&!n&&!data)continue; // destructor cleared/freed it: restore allocates new engine storage
#ifndef MUTANT_HIGGS_ARRAY
        higgsRequire(n==a.count&&data==a.data,"held array storage changed/ambiguous");
#endif
        std::vector<uint8_t> now(a.bytes.size());
        higgsRequire(now.empty()||s.read(data,now.data(),now.size()),"held array contents unreadable");
        if(a.pointers){for(uint32_t i=0;i<n;++i){uint64_t got=0,want=0;std::memcpy(&got,now.data()+8*i,8);std::memcpy(&want,a.bytes.data()+8*i,8);
            higgsRequire(got==want||(!slots&&!got&&heldWarrior(s,b,k,want)),"array reference changed or no longer held");}}
        else higgsRequire(now==a.bytes,"config scalar array changed");
    }
    std::array<float,3> lives{};
    higgsRequire(s.read(h.config+0x40,lives.data(),12)&&lives==h.lives,"held phase lives changed");
}
void higgsHold(const discovery::Sampler& s,mod::ImageBase b,KeptHiggs& h,const HiggsApi& api,uint64_t object,const std::string& what,uint64_t owner,uint64_t at){
    if(!object)return;
    auto& k=h.refs;
#ifndef MUTANT_HIGGS_HOLD_OBJECT
    higgsRequire(imageObject(s,b,object)&&refs(s,object)&&refs(s,object)<0xfffffffe,what+" is not a counted image object");
#endif
    if(!heldWarrior(s,b,k,object)){
        const auto before=refs(s,object);
#ifndef MUTANT_HIGGS_HOLD_REF
        api.resources.addRef(object);
#endif
        if(refs(s,object)==before+1)k.held.push_back({object,rvaOf(s,b,object),what});
        higgsRequire(refs(s,object)==before+1,what+" reference increment not verified");
    }
    if(owner)k.slots.push_back({owner,at,object,what,false,0,0,0});
}
void higgsArray(const discovery::Sampler& s,mod::ImageBase b,KeptHiggs& h,const HiggsApi& api,uint64_t owner,uint64_t offset,bool pointers){
    HiggsArray a;a.owner=owner;a.offset=offset;a.pointers=pointers;a.stride=pointers?8:4;
    int32_t cap=0;
    higgsRequire(s.read(owner+offset,&a.count,4)&&a.count<=MaxComponents&&s.read(owner+offset+4,&cap,4)&&cap>=int32_t(a.count)
        &&s.read(owner+offset+8,&a.data,8)&&(!a.count||a.data),"array count/capacity/data invalid");
    a.bytes.resize(a.count*a.stride);higgsRequire(a.bytes.empty()||s.read(a.data,a.bytes.data(),a.bytes.size()),"array contents unreadable");
    if(pointers)for(uint32_t i=0;i<a.count;++i){uint64_t object=0;std::memcpy(&object,a.bytes.data()+8*i,8);
        higgsRequire(object!=0,"required array reference is null");higgsHold(s,b,h,api,object,"array object "+hex(offset)+"["+std::to_string(i)+"]");}
    h.arrays.push_back(std::move(a));
}
// One restored reference owns one increment. On a rejected write the increment is given back; callers
// record a receipt only after both the write and the count are verified.
void higgsSetSlot(const discovery::Sampler& s,const WarriorApi& api,uint64_t at,uint64_t object){
    const auto before=refs(s,object);
#ifndef MUTANT_HIGGS_RESTORE_REF
    api.addRef(object);
#endif
    higgsRequire(refs(s,object)==before+1,"slot reference increment not verified");
#ifndef MUTANT_HIGGS_RESTORE_SLOT
    api.poke(at,&object,8);
#endif
    if(get<uint64_t>(s,at)!=object){api.release(object);throw std::runtime_error("slot write not verified (reference returned)");}
}
void higgsBody(const discovery::Sampler& s,mod::ImageBase b,uint64_t resource){
    const auto body=bodyData(s,resource);const auto entity=get<uint64_t>(s,body+BodyEntityResource);
#ifndef MUTANT_HIGGS_BODY
    higgsRequire(body&&rvaOf(s,b,body)==BodyDataVtable&&refs(s,body)&&entity&&rvaOf(s,b,entity)==ControlledEntityVtable&&refs(s,entity),
        "body stream/entity resource not loaded as exact counted objects");
    for(auto off:{0x48u,0x58u,0x68u,0x138u,0x148u}){
        // A null reference is the game's own (live: Higgs's entity resource has none at +0x48); one that is set must be a counted image object.
        auto o=get<uint64_t>(s,entity+off);higgsRequire(!o||(imageObject(s,b,o)&&refs(s,o)),"body entity dependency at "+hex(off)+" is not a counted image object");}
    uint32_t count=0;uint64_t data=0;
    higgsRequire(s.read(entity+EntityComponents,&count,4)&&count&&count<=MaxComponents&&s.read(entity+EntityComponents+8,&data,8)&&data,"body component array invalid");
    for(uint32_t i=0;i<count;++i){const auto component=get<uint64_t>(s,data+8*i);
        higgsRequire(component&&imageObject(s,b,component)&&refs(s,component),"body component resource missing");}
#else
    (void)b;(void)entity;
#endif
}
// The actor's own locator after the actor is gone: bookkeeping cleared (as the game's release leaves it) and its
// reference given back, only while it is still the locator made for it (class, UUIDs).
void higgsLocatorGone(const discovery::Sampler& s,mod::ImageBase b,WarriorOwned& o,const HiggsApi& api){
    if(!o.locator)return;
    const uint64_t loc=o.locator;
    if(reflectedType(s,b,loc)!=0x4cac610||uuidAt(s,loc+8)!=o.locatorKey||uuidAt(s,loc+LocatorOriginal)!=o.locatorKey||!refs(s,loc)){o.locator=0;return;}
    const uint32_t none=game::GameActor::NoActor;const uint8_t zero=0;api.resources.poke(loc+LocatorActorId,&none,4);api.resources.poke(loc+LocatorLive,&zero,1);
    if(api.destroyLocator)api.destroyLocator(loc);
    o.locator=0;
}
// The actor's private cloned unit (pool 1) after its actor is gone: its body pool emptied (a body still pending is
// waited for: HiggsUnitWaiting), unlisted via 0x22fb000 (verified absent from M+0x448), then the cloned resource's
// reference is released so its destructor (0x2646eb0) gives back its StreamingRef.
void higgsPrivateUnitGone(const discovery::Sampler& s,mod::ImageBase b,WarriorOwned& o,const HiggsApi& api){
    if(!o.privateUnit||!o.resource)return;
    higgsRequire(reflectedType(s,b,o.resource)==HiggsResourceType&&uuidAt(s,o.resource+8)==o.uuid
        &&uuidAt(s,o.resource+game::BtUnitResource::Original)==o.uuid&&refs(s,o.resource),"private Higgs unit resource identity changed");
    WarriorUnits u;higgsRequire(warriorUnits(s,b,o.resource,o.uuid,u),"unreadable unit list");
    if(u.unit){
        higgsRequire(u.unit==o.unit&&u.live==0&&api.resources.unlist,"private Higgs unit still has a live actor or changed");
#ifndef MUTANT_HIGGS_CLONE_PENDING
        // His release gives his body back through the unit's pending list (+0x68) first. Whether the unit's teardown
        // (0x22fb000 -> vt[+0x50]) handles a pending body is not known: the unit goes only with no body left in it (free
        // bodies destroyed the verified way, bodypool::clear), as the game's own units are torn down after a load.
        {const auto pool=bodypool::clear(s,u.unit,api.find,api.destroyBody,{},"private Higgs unit");
         if(pool.room==bodypool::Room::Coming)throw HiggsUnitWaiting("his body is not given back to his private unit yet ("+pool.why+"): unlisted once it is");
         higgsRequire(pool.room==bodypool::Room::Ready,"private Higgs unit's body pool: "+pool.why+"; unit kept");
         const auto left=bodypool::read(s,u.unit,api.find);
         higgsRequire(left.read&&left.bodies.empty(),"private Higgs unit still holds a body ("+bodypool::text(left)+"); unit kept");}
#endif
#ifndef MUTANT_HIGGS_CLONE_UNLIST
        api.resources.unlist(o.resource);
#endif
        WarriorUnits after;
        higgsRequire(warriorUnits(s,b,o.resource,o.uuid,after)&&!after.unit,"private Higgs unit removal not verified (0x22fb000); clone retained");
    }
#ifndef MUTANT_HIGGS_CLONE_RELEASE
    if(api.destroyUnit)api.destroyUnit(o.resource);
    else if(api.resources.release)api.resources.release(o.resource);
#endif
    o.privateUnit=false;o.resource=0;o.unit=0;
}
// Releases one owned Higgs, verified; throws (ownership kept) when its identity changed or the release did not hold.
void higgsReleaseOne(const discovery::Sampler& s,mod::ImageBase b,WarriorOwned& o,const HiggsApi& api){
    higgsRequire(api.find&&api.release,"release/lookup callbacks missing");
#ifndef MUTANT_HIGGS_OWN_LOCATOR
    // Already gone: the game released him (no lookup, not live) or his slot holds another Higgs now (the same id, another
    // locator: live mx4, a gone group's member read the next group's Higgs). Nothing of ours is left to release: the
    // locator made for him is given back (no actor holds it), his private unit unlisted if empty, and he is forgotten.
    {const bool reused=o.locator&&get<uint64_t>(s,o.actor+game::GameActor::Locator)!=o.locator;
     const bool gone=!api.find(o.id)&&get<uint8_t>(s,o.actor+game::GameActor::Live,1)==0;
     if(reused||gone){
         higgsLocatorGone(s,b,o,api);
         if(o.privateUnit&&gone&&!reused)higgsPrivateUnitGone(s,b,o,api);
         return;}}
#endif
#ifndef MUTANT_HIGGS_OWNED
    KeptWarrior k;k.resource=o.resource;k.uuid=o.uuid;const auto p=higgsPool(s,b,k);const auto* x=p.of(o.actor);
    higgsRequire(p.units.unit==o.unit&&x&&x->id==o.id&&x->live==1&&api.find(o.id)==o.actor,"owned identity changed; nothing released");
#endif
#ifndef MUTANT_HIGGS_LOCATOR_SET
    // His release erases his rows of the game's locator set unchecked (bodypool.h, live mx4): all must be there.
    if(const auto why=bodypool::releasable(s,o.actor);!why.empty())higgsRequire(false,why+"; nothing released, ownership kept");
#endif
    const bool released=api.release(o.id);
#ifndef MUTANT_HIGGS_RELEASE
    higgsRequire(released&&!api.find(o.id)&&get<uint8_t>(s,o.actor+game::GameActor::Live,1)==0&&!get<uint64_t>(s,o.actor+game::GameActor::EntityWeak),"native release not verified; ownership retained");
#else
    (void)released;
#endif
    higgsLocatorGone(s,b,o,api);
    if(o.privateUnit)higgsPrivateUnitGone(s,b,o,api);
}
// Every owned Higgs, newest first; one that cannot be released stays owned (and the error is thrown after the rest).
void higgsReleaseOwned(const discovery::Sampler& s,mod::ImageBase b,HiggsState& state,const HiggsApi& api){
    std::string failed;
    for(size_t i=state.owned.size();i-->0;){
        try{higgsReleaseOne(s,b,state.owned[i],api);state.owned.erase(state.owned.begin()+std::ptrdiff_t(i));}
        catch(const HiggsUnitWaiting&){}   // released; his private unit goes once his body is given back (higgsUnitSweep)
        catch(const std::exception& e){failed+=(failed.empty()?"":"; ")+hex(state.owned[i].id)+": "+e.what();}}
    higgsRequire(failed.empty(),failed);
}
size_t higgsUnitsWaiting(const discovery::Sampler& s,const HiggsState& state,const HiggsApi& api){
    size_t n=0;for(const auto& o:state.owned)if(o.privateUnit&&api.find&&!api.find(o.id)&&get<uint8_t>(s,o.actor+game::GameActor::Live,1)==0)++n;return n;
}
}
std::string higgsUnitSweep(const discovery::Sampler& s,mod::ImageBase b,HiggsState& state,const HiggsApi& api){
    std::string out;if(!api.find)return out;
    for(size_t i=state.owned.size();i-->0;){
        auto& o=state.owned[i];
        if(!o.privateUnit||api.find(o.id)||get<uint8_t>(s,o.actor+game::GameActor::Live,1)!=0)continue;   // only a Higgs already gone
        const uint32_t id=o.id;const uint64_t unit=o.unit;
        try{higgsReleaseOne(s,b,o,api);state.owned.erase(state.owned.begin()+std::ptrdiff_t(i));
            out+="SPAWN Higgs "+hex(id)+": his body given back, his private unit "+hex(unit)+" unlisted and its resource released\n";}
        catch(const HiggsUnitWaiting&){}
        catch(const std::exception& e){out+="SPAWN Higgs "+hex(id)+": his private unit "+hex(unit)+" NOT unlisted: "+e.what()+"\n";}}
    return out;
}
void higgsRun(const discovery::Sampler& s,mod::ImageBase b,const Command& c,const HiggsContext& context,HiggsState& state,const HiggsApi& api,const Log& log){
    const char* name=c.verb==Verb::HiggsKeep?HiggsKeep:c.verb==Verb::HiggsKept?HiggsKept:c.verb==Verb::HiggsRestore?HiggsRestore:c.verb==Verb::HiggsDrop?HiggsDrop:c.verb==Verb::HiggsAt?HiggsAt:HiggsRelease;
    auto say=[&](const std::string& row){log("SPAWN "+std::string(name)+": "+row+"\n");};
    auto& rapi=api.resources;
    try{
        higgsRequire(higgsCommand(c.verb)&&c.verb!=Verb::HiggsInv,"unsupported operation");
        higgsRequire(higgsGate(context,c.verb).empty(),higgsGate(context,c.verb));
#ifndef COOP_RELEASE
        if(higgsLabVerb(c.verb)){higgsLab(s,b,c,state,api,log,name);return;}   // keep, kept, restore, drop: spawners_lab.cpp
#else
        higgsRequire(c.verb==Verb::HiggsAt||c.verb==Verb::HiggsRelease,"a lab command, not in the player build");
#endif
        if(c.verb==Verb::HiggsRelease){
            // Each owned Higgs is released only while live with its lookup naming it (higgsReleaseOne), so "released N"
            // means N were alive until this command (live sk1 read the old line as the game having removed him).
            const size_t before=state.owned.size();
            if(!before){say("no owned Higgs");return;}
            higgsReleaseOwned(s,b,state,api);
            const size_t waiting=higgsUnitsWaiting(s,state,api);
            say("released "+std::to_string(before)+" live Higgs: native lookup gone, live 0, body null"
                +(waiting?"; "+std::to_string(waiting)+" private unit(s) unlisted once his body is given back (owned until then)":std::string()));return;}
        higgsRequire(rapi.addRef&&rapi.release&&rapi.poke&&api.allocate&&api.free,"reference/memory callbacks missing");
        higgsRequire(state.kept.has_value(),"nothing kept; higgskeep in replay 34 first, or humanload higgs");
        auto& h=*state.kept;auto& k=h.refs;
        higgsSame(s,b,h,true);
        higgsRequire(c.verb==Verb::HiggsAt&&c.hasAt&&finite(c.at),"finite X Y Z required");
        // Lifted above the point (HiggsLift): placed or teleported below the terrain he falls through it (live sc4/sh1).
        Vec3 at=c.at;bool grounded=false;
        if(api.ground)if(const auto z=api.ground(at[0],at[1],c.at[2])){at[2]=*z+GroundLift;grounded=true;}
        // Hold (path=hold, the registry's `hold`): his battle ring, the points he teleports to, kept close to the point.
#ifndef MUTANT_HIGGS_HOLD_RING
        const double ringM=c.ring>0?double(c.ring):c.path==PathMode::Hold?HiggsHoldRingM:HiggsRingM;
#else
        const double ringM=HiggsRingM;
#endif
#ifndef MUTANT_HIGGS_LIFT
        if(!grounded)at[2]+=HiggsLift;
#endif
#ifndef MUTANT_HIGGS_PHASE
        higgsRequire(c.mode<=1,"phase 2/final finish and scripted transitions are gated; select 0 or 1");
#endif
        higgsBody(s,b,k.resource);
#ifndef MUTANT_HIGGS_FRESH
        // A counted old body can survive unload with deeper streamed references cleared. Hold it only to relink
        // the stream: creating from it would mistake an object reference for a streaming lease.
        const auto currentBody=bodyData(s,k.resource),currentEntity=get<uint64_t>(s,currentBody+BodyEntityResource);
        const auto oldEntity=std::find_if(k.slots.begin(),k.slots.end(),[&](const WarriorSlot& l){return l.owner==k.body&&l.at==k.body+BodyEntityResource;});
        // A streamed unit's body data was never retained: the stream the listing asked for loaded it now.
        if(!k.streamed)higgsRequire(currentBody!=k.body&&oldEntity!=k.slots.end()&&currentEntity!=oldEntity->object,
            "body/entity still the retained objects; wait for a fresh stream load, do not use cleared deep dependencies");
#endif
        // The body's weapon component asks the weapon system for these three ids and reads the answer untested
        // (0x2fcf7e0 -> 0x2bafaa0 -> 0x293a580; crash of 2026-11-24): no actor while one has no complete parameter.
        auto weapons=[&]{return weaponsMissing(s,b,{HiggsRifle,HiggsKnife,0});};
#ifndef MUTANT_HIGGS_WEAPON_AT
        higgsRequire(weapons().empty(),"the body's weapon component would fault (0x293a5c1): "+weapons());
#endif
        bool privateUnit=false;uint64_t unitRes=k.resource;std::array<uint8_t,16> unitUuid=k.uuid;HiggsPool p;
        auto dropClone=[&](uint64_t clone){if(!clone)return;if(api.destroyUnit)api.destroyUnit(clone);else if(rapi.release)rapi.release(clone);};
        auto unwindClone=[&](uint64_t clone,const std::array<uint8_t,16>& uuid,uint64_t unit){
            if(!clone)return;
            WarriorUnits u;
            if(warriorUnits(s,b,clone,uuid,u)&&u.unit){
                if(u.unit!=unit||u.live!=0||!rapi.unlist)return;
                rapi.unlist(clone);
                WarriorUnits after;if(!warriorUnits(s,b,clone,uuid,after)||after.unit)return;}
            dropClone(clone);};
        if(api.cloneUnit){
            higgsRequire(rapi.list&&rapi.unlist,"unit list/unlist callbacks missing");
#ifndef MUTANT_HIGGS_CLONE_LIMIT
            // Released ones still waiting for their unit count too: each holds a unit and a body's weapon slots until then.
            higgsRequire(state.owned.size()<MaxHiggsUnits,std::to_string(state.owned.size())+" Higgs owned: at most "+std::to_string(MaxHiggsUnits)+" at once (each his own unit, 3 weapon slots per body)");
#endif
            const auto units=readUnits(s,b);
            higgsRequire(census::Census::take(s,b).readable()&&units.size()<MaxUnits,"actor manager unit list unreadable or full ("+std::to_string(units.size())+" of "+std::to_string(MaxUnits)+")");
            uint32_t end=0;
            for(const auto& u:units)if(u.vtable==HiggsUnitVtable)end=std::max(end,u.first+u.pool);
#ifndef MUTANT_HIGGS_CLONE_RANGE
            higgsRequire(end+1u<=0x2000u,"Higgs 13-bit actor id range exhausted (units end at "+std::to_string(end)+")");
#endif
            const uint64_t body=bodyData(s,k.resource);
            const uint64_t clone=api.cloneUnit(k.resource,body);
            const uint64_t tmplHandle=get<uint64_t>(s,k.resource+BodyStream);
            const uint64_t cloneHandle=clone?get<uint64_t>(s,clone+BodyStream):0;
            const auto cloneUuid=clone?uuidAt(s,clone+8):std::array<uint8_t,16>{};
            bool uuidTaken=false;
            for(const auto& u:units)if(u.resource==clone||u.uuid==cloneUuid)uuidTaken=true;
            bool ok=clone&&clone!=k.resource&&reflectedType(s,b,clone)==HiggsResourceType&&refs(s,clone)
                &&cloneHandle&&cloneHandle!=tmplHandle&&bodyStream(s,clone)==2&&bodyData(s,clone)==body;
#ifndef MUTANT_HIGGS_CLONE_POOL
            ok=ok&&get<uint32_t>(s,clone+0x20)==1&&get<uint32_t>(s,clone+0x24)==1;
#endif
#ifndef MUTANT_HIGGS_CLONE_DEFAULT
            ok=ok&&get<uint8_t>(s,clone+ResourceDefault)==0;
#endif
#ifndef MUTANT_HIGGS_CLONE_UUID
            ok=ok&&cloneUuid!=std::array<uint8_t,16>{}&&uuidAt(s,clone+game::BtUnitResource::Original)==cloneUuid&&cloneUuid!=k.uuid&&!uuidTaken;
#endif
            if(!ok){dropClone(clone);higgsRequire(false,"private Higgs unit clone contract invalid (pool 1, IsDefaultUnit 0, unique UUIDs, own loaded body stream)");}
            rapi.list(clone);
            try{
                KeptWarrior ck;ck.resource=clone;ck.uuid=cloneUuid;
                p=higgsPool(s,b,ck);
#ifndef MUTANT_HIGGS_CLONE_POOL
                higgsRequire(p.units.pool==1,"private Higgs unit did not list as pool 1");
#endif
                higgsRequire(p.live()==0,"private Higgs unit did not list empty");
                higgsBody(s,b,clone);
            }catch(...){unwindClone(clone,cloneUuid,p.units.unit);throw;}
            privateUnit=true;unitRes=clone;unitUuid=cloneUuid;
        }else{
            p=higgsPool(s,b,k);
#ifndef MUTANT_HIGGS_CLONE_POOL
            higgsRequire(p.units.pool==1,"multiple Higgs in one unit (pool "+std::to_string(p.units.pool)+") are unsafe (0x2ff01a0 makes fresh bodies only for actors[0]): use one private clone per Higgs");
#endif
        }
        WarriorOwned o{};
        try{
#ifndef MUTANT_HIGGS_BODY_POOL
            // No body another Higgs of this unit had: the game's reuse of one moves it before linking it, and his body
            // component then reads a null actor (0x2fd8a6b, live sc4 and mx1; bodypool.h). Free ones are destroyed now (he
            // gets a fresh body, at once); one not given back yet makes this wait ("coming").
            {const auto pool=bodypool::clear(s,p.units.unit,api.find,api.destroyBody,[&](const std::string& row){log("SPAWN "+row);},HiggsAt);
             higgsRequire(pool.room==bodypool::Room::Ready,pool.why);}
#endif
            const auto* slot=p.free();
#ifndef MUTANT_HIGGS_ROOM
            higgsRequire(slot,"Higgs pool of "+std::to_string(p.units.pool)+" fully occupied ("+std::to_string(state.owned.size())+" owned); mission actors are never released here");
#else
            if(!slot)slot=&p.slots.at(0);
#endif
            higgsRequire(api.find&&api.release&&api.insert,"native callbacks missing");
#ifndef MUTANT_HIGGS_ROOM
            higgsRequire(!api.find(slot->id),"free ID still resolves");
#endif
            // Unique setup+0 (actor+0xc) verified absent from S+0x38 and S+0x68 (research/multi-higgs.md): prevents
            // 0x2b91549's duplicate-serial short-circuit and S+0x68 key aliasing at release.
            uint32_t serial=0;
#ifdef MUTANT_HIGGS_SERIAL_FIXED
            serial=0x68696767u;
#elif defined(MUTANT_HIGGS_SERIAL_UNCHECKED)
            serial=((slot->id*0x9e3779b1u)^((++state.serialCounter)*0xc2b2ae35u))|1u;
#else
            const auto alloc=bodypool::allocateSerial(s,slot->id,0x68696767u,state.serialCounter);
            higgsRequire(alloc.value!=0,alloc.why);
            serial=alloc.value;
#endif
            // Reserve ownership before insertion: a native exception may already have set live. Cleanup uses the known
            // free pool identity, never a returned ID that could name a mission actor.
            // The unit's insertion (0x2dcff20) takes the first actor whose live byte is 0: the slot chosen here.
            o=WarriorOwned{slot->id,slot->actor,p.units.unit,unitRes,unitUuid,0,{},privateUnit,serial};
            // His own locator (the story's Higgs always has one): made before the insertion, given back with the actor.
            if(api.locator){o.locator=api.locator(at,h.config);
#ifndef MUTANT_HIGGS_LOCATOR
                if(!(o.locator&&reflectedType(s,b,o.locator)==0x4cac610&&get<uint64_t>(s,o.locator+HiggsLocatorConfigSlot)==h.config
                    &&uuidAt(s,o.locator+LocatorOriginal)==uuidAt(s,o.locator+8)&&uuidAt(s,o.locator+8)!=std::array<uint8_t,16>{})){
                    if(o.locator&&api.destroyLocator)api.destroyLocator(o.locator);
                    higgsRequire(false,"Higgs locator not made as asked (class, config, OriginalUUID = ObjectUUID): given back, no actor");}
#endif
                o.locatorKey=uuidAt(s,o.locator+8);}
        }catch(...){if(privateUnit)unwindClone(unitRes,unitUuid,p.units.unit);throw;}
        state.owned.push_back(o);
        auto forget=[&]{state.owned.erase(std::remove_if(state.owned.begin(),state.owned.end(),[&](const WarriorOwned& x){return x.id==o.id&&x.actor==o.actor;}),state.owned.end());};
        try{
            uint32_t id=game::GameActor::NoActor;const bool inserted=api.insert(p.units.unit,at,o.locator,o.serial,id);
            higgsRequire(inserted&&id==o.id&&api.find(id)==o.actor&&get<uint8_t>(s,o.actor+game::GameActor::Live)==1&&get<uint32_t>(s,o.actor+bodypool::ActorSerial)==o.serial,"insert/out-ID/serial/native lookup mismatch");
#ifndef MUTANT_HIGGS_WEAPON_AFTER
            // Checked again with the actor made, before the game's update can realize it: the catch releases it.
            higgsRequire(weapons().empty(),"the body's weapon component would fault (0x293a5c1): "+weapons());
#endif
            const auto fallback=get<uint64_t>(s,o.actor+0x180);
#ifndef MUTANT_HIGGS_POINTERS
            higgsRequire(get<uint64_t>(s,o.actor+game::GameActor::Unit)==o.unit&&get<uint64_t>(s,o.actor+game::GameActor::Locator)==o.locator
                &&fallback&&reflectedType(s,b,fallback)==HiggsConfigType&&(!o.locator||fallback==h.config),"initializer left invalid unit/locator/config");
#endif
            // Without a locator the initializer made a default config: the arena's replaces it. With one it took the
            // locator's config (the arena's) itself (0x2fc2668..0x2fc26a6).
            if(!o.locator){higgsSetSlot(s,rapi,o.actor+0x180,h.config);rapi.release(fallback);}
            else{const uint32_t id32=o.id;const uint8_t one=1;rapi.poke(o.locator+LocatorActorId,&id32,4);rapi.poke(o.locator+LocatorLive,&one,1);
                higgsRequire(get<uint32_t>(s,o.locator+LocatorActorId)==o.id&&get<uint8_t>(s,o.locator+LocatorLive)==1,"locator actor bookkeeping did not read back");}
            // life (%): his three phase lives scaled; his life is his phase's (HTN reads life / max life, both per actor).
            auto lives=h.lives;
#ifndef MUTANT_HIGGS_LIFE_SCALE
            if(c.life>0&&std::isfinite(c.life)&&c.life!=1)for(auto& l:lives)l*=c.life;
#endif
            rapi.poke(o.actor+0x160,lives.data(),12);rapi.poke(o.actor+0x16c,&h.stamina,4);
            // Real engine arrays: actor destructor/reinitialization owns their storage. Generate both arrays at the
            // caller's Z, replacing authored arena positions. No stack/vector address escapes this call.
            for(auto offset:{0x130u,0x140u}){
                std::array<Vec3,8> ring{};for(size_t i=0;i<ring.size();++i){double angle=6.283185307179586*double(i)/ring.size();ring[i]={at[0]+ringM*std::cos(angle),at[1]+ringM*std::sin(angle),at[2]};
#ifndef MUTANT_HIGGS_GROUND_RING
                    if(api.ground)if(const auto z=api.ground(ring[i][0],ring[i][1],c.at[2]))ring[i][2]=*z+GroundLift;   // each point on the ground under it
#endif
                    higgsRequire(finite(ring[i]),"ring exceeds coordinate bounds");}
                const auto buffer=api.allocate(sizeof ring);higgsRequire(buffer,"ring allocation failed");rapi.poke(buffer,ring.data(),sizeof ring);
                const auto old=get<uint64_t>(s,o.actor+offset+8);struct {uint32_t count,capacity;uint64_t data;} header{8,8,buffer};
#ifndef MUTANT_HIGGS_RING
                rapi.poke(o.actor+offset,&header,16);
#endif
                const bool installed=get<uint32_t>(s,o.actor+offset)==8&&get<uint64_t>(s,o.actor+offset+8)==buffer;
                if(!installed)api.free(buffer);
                higgsRequire(installed,"ring write not verified");
                if(old)api.free(old);}
            const uint8_t phase=uint8_t(c.mode),pending=3,zero=0;
            rapi.poke(o.actor+0x154,&phase,1);rapi.poke(o.actor+0x188,&pending,1);rapi.poke(o.actor+0x172,&zero,1);
            rapi.poke(o.actor+0x158,&lives.at(c.mode),4);rapi.poke(o.actor+0x15c,&h.stamina,4);
            higgsRequire(get<uint64_t>(s,o.actor+0x180)==h.config&&get<uint8_t>(s,o.actor+0x154)==phase
                &&get<float>(s,o.actor+0x158)==lives.at(c.mode),"config/phase/life write not verified");
            say("created id "+hex(o.id)+" actor "+hex(o.actor)+" serial "+hex(o.serial)+(privateUnit?" private unit "+hex(o.unit):"")+" phase "+std::to_string(phase)+" life "+field<float>(s,o.actor+0x158)+" ring 8 radius "+std::to_string(int(ringM))+" Z "+std::to_string(at[2])+(grounded?" (on the ground under the point, +"+std::to_string(GroundLift)+" m)":" (the point's "+std::to_string(c.at[2])+" lifted "+std::to_string(at[2]-c.at[2])+" m: no ground read)")+"; owned "+std::to_string(state.owned.size())+"; LOD/body/AI/damage unverified");
        }catch(...){
            const auto original=std::current_exception();
            auto& entry=state.owned.back();
            if(!get<uint8_t>(s,o.actor+game::GameActor::Live)){higgsLocatorGone(s,b,entry,api);
                // Owned until his unit can go (higgsUnitSweep); the creation's own error is what is said.
                try{higgsPrivateUnitGone(s,b,entry,api);}catch(const HiggsUnitWaiting&){say("his private unit goes once its body is given back");std::rethrow_exception(original);}
                forget();throw;}
            // Repair the mandatory config root before cleanup too: a native allocation failure must not leave a
            // live actor with null +0x180 even if its release is subsequently refused.
            if(!get<uint64_t>(s,o.actor+0x180))higgsSetSlot(s,rapi,o.actor+0x180,h.config);
            // A malformed output or half-initializer must never return a live actor to the update loop unchecked.
            try{higgsReleaseOne(s,b,entry,api);}
            catch(const HiggsUnitWaiting&){say("creation failed: actor released before update; his private unit goes once his body is given back");std::rethrow_exception(original);}
            forget();say("creation failed: actor released before update");throw;}
    }catch(const std::exception& e){log("SPAWN "+std::string(name)+" refused: "+e.what()+"\n");}
}

std::string higgsFallGuard(const discovery::Sampler& s,mod::ImageBase b,HiggsState& state,const HiggsApi& api){
    std::string out;
    state.startZ.erase(std::remove_if(state.startZ.begin(),state.startZ.end(),[&](const auto& z){
        return std::none_of(state.owned.begin(),state.owned.end(),[&](const WarriorOwned& o){return o.id==z.first;});}),state.startZ.end());
    for(size_t i=state.owned.size();i-->0;){
        auto& o=state.owned[i];Vec3 at{};if(!s.read(o.actor+game::GameActor::Place,at.data(),24)||!std::isfinite(at[2]))continue;
        auto z=std::find_if(state.startZ.begin(),state.startZ.end(),[&](const auto& p){return p.first==o.id;});
        if(z==state.startZ.end()){state.startZ.push_back({o.id,at[2]});continue;}
#ifndef MUTANT_HIGGS_FALL
        if(at[2]>=z->second-HiggsFallM)continue;
#else
        if(at[2]>=z->second-HiggsFallM*1000)continue;
#endif
        const double from=z->second;const uint32_t id=o.id;
        try{higgsReleaseOne(s,b,o,api);state.owned.erase(state.owned.begin()+std::ptrdiff_t(i));
            out+="SPAWN Higgs "+hex(id)+" fell through the world (z "+std::to_string(int(at[2]))+", first seen at "+std::to_string(int(from))+"): released before the game unlinks his body\n";}
        catch(const std::exception& e){z->second=at[2];   // said again only after another HiggsFallM
            out+="SPAWN Higgs "+hex(id)+" fell through the world (z "+std::to_string(int(at[2]))+") and was NOT released: "+e.what()+"\n";}}
    return out;
}
std::string higgsWatch(const discovery::Sampler& s,mod::ImageBase b,const HiggsState& state){
    std::string out;
    if(state.owned.empty())return "SPAWN higgswatch: no owned Higgs\n";
    for(const auto& o:state.owned){Vec3 at{};s.read(o.actor+game::GameActor::Place,at.data(),24);
        out+="SPAWN higgswatch: id "+hex(o.id)+" actor "+hex(o.actor)+" class "+hex(rvaOf(s,b,o.actor))+" id now "+hex(get<uint32_t>(s,o.actor+8))+" live "+std::to_string(get<uint8_t>(s,o.actor+game::GameActor::Live,0xff))
            +" LOD "+std::to_string(get<uint32_t>(s,o.actor+game::GameActor::Lod,0xffffffff))+" body "+hex(get<uint64_t>(s,o.actor+game::GameActor::EntityWeak))+" life "+field<float>(s,o.actor+0x158)
            +" phase "+std::to_string(get<uint8_t>(s,o.actor+0x154,0xff))+" pending "+std::to_string(get<uint8_t>(s,o.actor+0x188,0xff))+" at "+text(at)
            +" locator "+hex(get<uint64_t>(s,o.actor+game::GameActor::Locator))+(o.locator?" (ours "+hex(o.locator)+": actor id "+hex(get<uint32_t>(s,o.locator+LocatorActorId))+" live "+std::to_string(get<uint8_t>(s,o.locator+LocatorLive,0xff))+")":std::string(" (none)"))+"\n";}
    return out;
}
}
