#include "muleat.h"
#include "codepins.h"
#include "image.h"
#include "enemy_key.h"
#include "gamelayout.h"
#include "spawners.h"
#include "arenaload.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <stdexcept>
namespace mod::muleat {
namespace {
namespace sp=spawners;
constexpr uint64_t Resource=0x4c0dc60,Unit=0x4c0d9b0,Actor=0x4c0d8f0,Locator=0x4c0da70;
constexpr uint64_t Factory=0x19f4830,Insert=0x2dcff20;
constexpr uint32_t IndexLimit=0x2000; // the actor id masks its pool index with 0x1fff
void require(bool b,const std::string& why){if(!b)throw std::runtime_error(why);}
template<class T>T read(const discovery::Sampler& s,uint64_t a){T v{};require(a&&s.readStrict(a,&v,sizeof v),"unreadable field");return v;}
struct Round {bool active=false;int64_t free=-1,budget=0;} slotState;
bool overflowOn=false;
constexpr int64_t Unbounded=int64_t(1)<<40;
int64_t takeBudget(const discovery::Sampler& s,int64_t& freeOut){
    if(overflowOn){freeOut=freeWeaponSlots(s);return Unbounded;}
    if(slotState.active){freeOut=slotState.free;return slotState.budget;}
    freeOut=freeWeaponSlots(s);return freeOut<0?0:std::max<int64_t>(0,(freeOut-int64_t(SlotReserve))/int64_t(SlotsPerBody));
}
void spend(int64_t n){if(slotState.active)slotState.budget-=n;}
std::string hex(uint64_t n){std::ostringstream o;o<<"0x"<<std::hex<<n;return o.str();}
const char* name(Kind k){return k==Kind::Mule?"mule":k==Kind::Demens?"demens":"friendly";}
size_t index(Kind k){return k==Kind::Mule?0:k==Kind::Demens?1:2;}
bool finite(const Vec3& p){return std::all_of(p.begin(),p.end(),[](double v){return std::isfinite(v)&&std::abs(v)<=sp::MaxCoordinate;});}
bool derives(const discovery::Sampler& s,uint64_t type,uint64_t target,std::vector<uint64_t>& seen){
    if(type==target)return true;
    if(!type||seen.size()>=32||std::find(seen.begin(),seen.end(),type)!=seen.end())return false;
    seen.push_back(type);uint8_t n=read<uint8_t>(s,s.base+type+6);if(n>8)return false;
    if(!n)return false;
    const auto bases=read<uint64_t>(s,s.base+type+0x60);
    for(uint8_t i=0;i<n;++i){const auto parent=read<uint64_t>(s,bases+16*i);if(parent>=s.base&&parent<s.base.address()+0x8000000&&derives(s,parent-s.base,target,seen))return true;}
    return false;
}
bool is(const discovery::Sampler& s,uint64_t object,uint64_t target){
#ifdef MUTANT_MULEAT_CLASS
    (void)s;(void)object;(void)target;return true;
#else
    std::vector<uint64_t> seen;return derives(s,sp::reflectedType(s,s.base,object),target,seen);
#endif
}
// The allocator's scan (0x2919f78..0x2919f97): slots at system+0x70, stride 0x530, free id 0x5d, 0x120 of them.
// The same bytes in both builds (the displacement-free loop of the pinned build's allocator, at the map's place in the Xbox build's).
const codepins::Pin& slotScanPin(){static const codepins::Pin p{"slot allocator scan",SlotAllocator+0x28,{0x33,0xf6,0x48,0x8d,0x7d,0x70,0x8b,0xc6,0x80,0x7f,0x12,0x5d,0x74,0x14,0x48,0xff,
    0xc0,0x48,0x81,0xc7,0x30,0x05,0x00,0x00,0x48,0x3d,0x20,0x01,0x00,0x00,0x7c,0xe8}};return p;}
uint64_t streaming(const discovery::Sampler& s){
    const auto m=read<uint64_t>(s,s.base+arenaload::StreamSlot);
#ifndef MUTANT_MULEAT_STREAM
    require(m&&read<uint64_t>(s,m)==s.base+arenaload::StreamClass&&!read<uint8_t>(s,m+arenaload::StreamDown),"streaming manager unavailable/shutting down");
    for(const auto& slot:{std::pair<uint64_t,uint64_t>{0x10,arenaload::StreamLinkFn},{0x20,arenaload::StreamUnlinkFn},{0x38,arenaload::StreamAskFn}})
        require(read<uint64_t>(s,s.base+arenaload::StreamClass+slot.first)==s.base+slot.second,"streaming manager virtual changed");
#endif
    return m;
}
void pin(const discovery::Sampler& s){
#ifndef MUTANT_MULEAT_PIN
    for(const auto& p:pinTable())if(auto why=codepins::differs(s,p);!why.empty())require(false,"native code differs at "+hex(p.rva)+": "+why);
    require(read<uint64_t>(s,s.base+Resource+0x20)==s.base+0x2a96be0&&read<uint64_t>(s,s.base+Locator+0x20)==s.base+0x2a952b0,"native factory descriptor changed");
#else
    (void)s;
#endif
    streaming(s);
}
void gate(const Gate& g,bool play){
#ifndef MUTANT_MULEAT_GATE
    require(g.thread&&g.loaded&&g.porter&&g.manager&&(!play||g.play),"requires the game thread and a settled world");
#else
    (void)g;(void)play;
#endif
}
void input(const Request& r){
#ifndef MUTANT_MULEAT_INPUT
    require((r.kind==Kind::Mule||r.kind==Kind::Demens||r.kind==Kind::Friendly)&&r.count&&r.count<=IndexLimit&&finite(r.at)&&r.weapon>=-1&&r.weapon<=255,
            "count must fit the 13-bit actor index; finite X Y Z and weapon 0..255 required");
#else
    (void)r;
#endif
}
void world(State& state,const Gate& g,const Log& log){
#ifndef MUTANT_MULEAT_WORLD
    if(!g.loaded||state.porter!=g.porter||state.manager!=g.manager){
        if(state.pending||!state.batches.empty())log("MULEAT world changed: pending request cancelled; actor identities retired without native calls\n");
        if(state.pending)state.failure="world changed";
        state.pending=false;state.completed=0;
        for(auto& b:state.batches)state.retired.push_back(std::move(b));
        state.batches.clear();
        if(!state.parked.empty())log("MULEAT world changed: "+std::to_string(state.parked.size())+" parked friendly pool(s) forgotten without a call\n");
        state.parked.clear();
    }
#endif
    state.porter=g.loaded?g.porter:0;state.manager=g.loaded?g.manager:0;
}
std::vector<uint64_t> units(const discovery::Sampler& s){
    const auto list=census::Census::take(s,s.base);   // the actor census's one walk and bound (census.h)
    require(list.manager()!=0,"no actor manager");require(list.readable(),"unit list invalid");
    std::vector<uint64_t> out;for(const auto& e:list.units()){require(e.address!=0,"null unit");out.push_back(e.address);}return out;
}
uint64_t unitOf(const discovery::Sampler& s,uint64_t resource){
    uint64_t found=0;for(auto u:units(s))if(read<uint64_t>(s,u+sp::UnitResource)==resource){require(!found,"duplicate unit for resource");found=u;}return found;
}
uint32_t room(const discovery::Sampler& s){
    uint32_t high=0;
    for(auto u:units(s))if(is(s,u,Unit)){
        const auto first=read<uint32_t>(s,u+sp::UnitFirst),n=read<uint32_t>(s,u+sp::UnitPool);
        require(first<=IndexLimit&&n<=IndexLimit-first,"MULE index allocation invalid");high=std::max(high,first+n);}
    return IndexLimit-high;
}
void identity(const discovery::Sampler& s,uint64_t object,uint64_t type,const Uuid& uuid){
    require(is(s,object,type)&&read<Uuid>(s,object+8)==uuid&&(read<uint32_t>(s,object+0x18)&sp::RefMask),"owned object identity/reference changed");
}
// Friendly MULEs (live sk2): no file of their own is known; area02's own unit is in the world while the porter is in
// that region (MuleType 1, pool 48). Its resource is the template the private unit is cloned from: the one MULE-class
// resource of MuleType 1 that is not a clone of the mod's (their ObjectUUIDs start with "openstra").
void ready(const discovery::Sampler& s,uint64_t r,uint64_t body=0);
uint64_t residentFriendly(const discovery::Sampler& s){
    uint64_t found=0;size_t n=0;
    for(auto u:units(s)){const auto r=read<uint64_t>(s,u+sp::UnitResource);
        if(!r||!is(s,r,Resource)||read<uint32_t>(s,r+0x58)!=muleType(Kind::Friendly))continue;
        const auto id=read<Uuid>(s,r+8);
#ifndef MUTANT_MULEAT_FRIENDLY_CLONE
        if(enemykey::isClone(id))continue;
#endif
        ++n;found=r;}
    require(n<=1,std::to_string(n)+" friendly MULE units in the world: which one is ambiguous");
    return found;
}
uint64_t source(const discovery::Sampler& s,const Stream& stream,Kind k){
    if(k==Kind::Friendly){const auto r=residentFriendly(s);require(r!=0,"no friendly MULE unit in the world (area02's own, while the porter is in that region)");
        ready(s,r);return r;}
    if(!stream.ref)return 0;
    const auto h=read<uint64_t>(s,stream.ref);require(h!=0,"stream handle missing");
    const auto e=read<uint64_t>(s,h);require(e!=0,"stream link missing");
#ifndef MUTANT_MULEAT_STREAM
    require(read<Uuid>(s,e+0x10)==key(k),"stream UUID mismatch");
    require((read<uint64_t>(s,h+8)&((uint64_t(1)<<52)-1))==streaming(s),"stream belongs to another manager");
#endif
    if(!((read<uint64_t>(s,h+8)>>52)&0x80))return 0;
    const auto r=read<uint64_t>(s,e+0x20);if(!r)return 0;
    identity(s,r,Resource,key(k));require(read<uint32_t>(s,r+0x58)==muleType(k),"stream returned the wrong MuleType");return r;
}
void ready(const discovery::Sampler& s,uint64_t r,uint64_t body){
#ifndef MUTANT_MULEAT_READY
    for(auto off:{0x60,0x68,0x70}){const auto p=read<uint64_t>(s,r+off);require(p&&sp::reflectedType(s,s.base,p),"config/unit config/low-LOD resource missing");}
    if(!body)body=sp::bodyData(s,r);
    require(body&&is(s,body,0x4af0ee0),"body stream is not GameActorSpecificData");
    const auto entity=read<uint64_t>(s,body+0x38);
    require(entity&&sp::reflectedType(s,s.base,entity)&&(read<uint32_t>(s,entity+0x18)&sp::RefMask),"body data/entity stream is not loaded");
    const auto n=read<uint32_t>(s,entity+sp::EntityComponents);require(n<=sp::MaxComponents,"body component list invalid");
    const auto components=read<uint64_t>(s,entity+sp::EntityComponents+8);
    for(uint32_t i=0;i<n;++i){const auto component=read<uint64_t>(s,components+8*i);
        require(component&&sp::reflectedType(s,s.base,component)&&(read<uint32_t>(s,component+0x18)&sp::RefMask),"body component resource missing");}
#else
    (void)s;(void)r;(void)body;
#endif
}
std::vector<uint8_t> weaponIds(const discovery::Sampler& s,uint64_t actor){
    const auto n=read<int32_t>(s,actor+sp::ActorWeaponIds);require(n>=0&&uint32_t(n)<=sp::MaxWeaponIds,"weapon list invalid");
    const auto p=read<uint64_t>(s,actor+sp::ActorWeaponIds+8);std::vector<uint8_t> ids;
    for(int32_t i=0;i<n;++i)ids.push_back(read<uint8_t>(s,p+uint64_t(i)));
    return ids;
}
void weapons(const discovery::Sampler& s,const std::vector<uint8_t>& ids){
    const auto table=sp::weaponTables(s,s.base);require(table.read,"weapon tables unavailable: "+table.why);
    for(auto id:ids){const auto why=sp::weaponIncomplete(s,table,id);require(why.empty(),"weapon "+hex(id)+": "+why);
        const auto entity=sp::weaponEntityBad(s,s.base,table,nullptr,id);require(entity.empty(),"weapon "+hex(id)+": "+entity);}
}
void pointers(const discovery::Sampler& s,const Batch& b,uint64_t actor,uint64_t loc){
#ifndef MUTANT_MULEAT_POINTERS
    require(read<uint64_t>(s,actor+sp::ActorUnit)==b.unit&&read<uint64_t>(s,actor+game::GameActor::Locator)==loc
        &&read<uint64_t>(s,actor+sp::ActorConfig)==read<uint64_t>(s,b.resource+0x60)
        &&read<uint64_t>(s,actor+sp::ActorUnitConfig)==read<uint64_t>(s,b.resource+0x68)
        &&read<uint64_t>(s,actor+sp::ActorStream)==b.resource+0x38&&read<uint64_t>(s,actor+sp::ActorPending),"new actor setup pointers invalid");
#else
    (void)s;(void)b;(void)actor;(void)loc;
#endif
}
void locatorActor(const discovery::Sampler& s,const Api& api,const Owned& o,bool active){
    identity(s,o.locator,Locator,o.locatorKey);
    // 0x22fa20d writes the id; locator vt[+0xf0] -> 0x22fc940 sets +0x78.
    const uint32_t id=active?o.id:sp::NoActor;const uint8_t live=active?1:0;
    api.poke(o.locator+0x7c,&id,4);api.poke(o.locator+0x78,&live,1);
    require(read<uint32_t>(s,o.locator+0x7c)==id&&read<uint8_t>(s,o.locator+0x78)==live,"locator actor bookkeeping did not read back");
}
// The locator's OriginalUUID (GameActorLocator +0x88, reflection) must equal its ObjectUUID (+0x8). The actor's
// deinit (0x22f8df0 -> MULE vt[+0xd0] -> 0x2b974d0 -> 0x2b972e0) erases both UUIDs from a set without testing that
// they are there (0x2b97443..0x2b97498); the registration (0x2b91040) inserts +0x88 only when it differs from +0x8.
// Two mod locators that both kept the constructor's zero +0x88 share one set entry, so the second release erased at
// the set's end: the crash of 2026-11-24 (live sk1, muleat_release, VCRUNTIME memmove under 0x19f60a0).
void original(const discovery::Sampler& s,const Owned& o){
#ifndef MUTANT_MULEAT_ORIGINAL
    require(read<Uuid>(s,o.locator+0x88)==o.locatorKey,"locator OriginalUUID (+0x88) differs from its ObjectUUID: the game's release would erase a UUID it never registered");
#else
    (void)s;(void)o;
#endif
}
// The id finds this very actor, in the batch's own pool, on the locator the mod made: nobody else's.
bool mine(const discovery::Sampler& s,const Api& api,const Batch& b,const Owned& o){
    return api.find(o.id)==o.actor&&is(s,o.actor,Actor)&&read<uint32_t>(s,o.actor+8)==o.id
        &&read<uint64_t>(s,o.actor+sp::ActorUnit)==b.unit&&read<uint64_t>(s,o.actor+game::GameActor::Locator)==o.locator;
}
void releaseActor(const discovery::Sampler& s,const Api& api,const Batch& b,const Owned& o,const Log& log){
    identity(s,b.resource,Resource,b.uuid);require(unitOf(s,b.resource)==b.unit,"owned unit changed");original(s,o);
    if(!api.find(o.id)&&is(s,o.actor,Actor)&&read<uint32_t>(s,o.actor+8)==o.id&&read<uint64_t>(s,o.actor+sp::ActorUnit)==b.unit
       &&read<uint8_t>(s,o.actor+sp::ActorLive)==0){forgetKept(s,sp::mapHash(o.id)^0x6d756c65u,o.id,api,log);locatorActor(s,api,o,false);api.destroy(o.locator);return;}
#ifndef MUTANT_MULEAT_OWNED
    require(mine(s,api,b,o),"owned actor identity changed");
#endif
    require(api.release(o.id),"native actor release refused");
#ifndef MUTANT_MULEAT_RELEASE
    require(!api.find(o.id)&&read<uint8_t>(s,o.actor+sp::ActorLive)==0,"native actor release not confirmed");
#endif
    forgetKept(s,sp::mapHash(o.id)^0x6d756c65u,o.id,api,log);
    locatorActor(s,api,o,false);api.destroy(o.locator);
}
void finish(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    gate(g,true);pin(s);input(state.wanted);auto& stream=state.streams[index(state.wanted.kind)];
    const auto r=source(s,stream,state.wanted.kind);if(!r)return;
    // A second mod-owned reference loads the body: the template never needs a unit or a camp.
    if(!stream.bodyRef){stream.bodyRef=api.bodyOpen(r);require(stream.bodyRef!=0,"body stream allocation failed");return;}
    const auto body=sp::streamLoaded(s,stream.bodyRef);if(!body)return;
#ifndef MUTANT_MULEAT_STREAM
    const auto originalEntry=read<uint64_t>(s,read<uint64_t>(s,r+0x38));
    const auto expected=read<Uuid>(s,originalEntry+0x10);
    const auto entry=read<uint64_t>(s,read<uint64_t>(s,stream.bodyRef));
    require(read<Uuid>(s,entry+0x10)==expected&&read<Uuid>(s,body+8)==expected,"body stream UUID mismatch");
#endif
    ready(s,r,body);const auto config=read<uint64_t>(s,r+0x60);
    std::vector<uint8_t> want;
    if(state.wanted.kind==Kind::Demens){want={uint8_t(state.wanted.weapon<0?0x4f:state.wanted.weapon)};weapons(s,want);}
    else {const auto needs=sp::warriorNeeds(s,s.base,config,nullptr,state.wanted.weapon);
        require(needs.missing.empty(),needs.missing.empty()?"":needs.missing.front());want=needs.want;weapons(s,want);}
#ifndef MUTANT_MULEAT_CAPACITY
    require(state.wanted.count<=room(s),"13-bit MULE actor index exhausted (includes camp and soldier pools)");
#endif
#ifndef MUTANT_MULEAT_ACTORPOOL
    {const auto fit=actorsThatFit(s);require(fit>=int64_t(state.wanted.count),"the MULE manager's actor pool has room for "+std::to_string(std::max<int64_t>(fit,0))+
        " more MULE-family actors (each takes one of its 256 entries at setup, the body writes through it untested)");}
#endif
    // A new native unit resource per request: the count is read at registration, and never changes a live camp pool.
    const auto clone=api.clone(r,state.wanted.count,body);require(clone!=0,"resource allocation failed");
    Batch b;b.request=state.wanted;b.resource=clone;b.uuid=read<Uuid>(s,clone+8);
    state.batches.push_back(b);auto& made=state.batches.back();state.pending=false;
    identity(s,clone,Resource,made.uuid);ready(s,clone);
#ifndef MUTANT_MULEAT_POINTERS
    require(made.uuid!=key(made.request.kind)&&read<uint32_t>(s,clone+0x20)==made.request.count
        &&read<uint32_t>(s,clone+0x24)==made.request.count&&!read<uint8_t>(s,clone+0x30),"private resource pool/default fields invalid");
    for(auto off:{0x60,0x68,0x70,0x80})require(read<uint64_t>(s,clone+off)==read<uint64_t>(s,r+off),"private resource references differ");
#endif
    // No body before the throttle allows it: the MULE weapon component takes 2 weapon slots per body (see muleat.h).
    {const uint32_t none=0;api.poke(clone+0x24,&none,4);made.cap=0;}
#ifndef MUTANT_MULEAT_STEAL
    if(!made.request.steal&&made.request.kind==Kind::Mule){const uint32_t t=MuleTypeNoTheft;api.poke(clone+0x58,&t,4);   // their own resource only
        log("MULEAT no cargo theft: the group's private unit resource takes MuleType 2 (the Demens branch of their AI)\n");}
#endif
    made.listed=true;api.list(clone);made.unit=unitOf(s,clone);
    require(made.unit&&is(s,made.unit,Unit),"new unit registration failed");
    const auto count=read<uint32_t>(s,made.unit+sp::UnitPool),first=read<uint32_t>(s,made.unit+sp::UnitFirst);
    require(count==made.request.count&&first<IndexLimit&&count<=IndexLimit-first,"new pool/index allocation mismatch");
    auto actors=read<uint64_t>(s,made.unit+sp::UnitActors);
    // Validate every slot before native insertion; malformed/derived objects cannot escape validation.
    for(uint32_t i=0;i<count;++i){const auto a=read<uint64_t>(s,actors+8*i);
        require(is(s,a,Actor)&&read<uint8_t>(s,a+sp::ActorLive)==0&&(read<uint32_t>(s,a+8)&sp::NoActor)==((1u<<13)|(first+i)),"new pool slot invalid");}
    for(uint32_t i=0;i<count;++i){
        Vec3 at=made.request.at;if(made.request.spots.size()==count)at=made.request.spots[i];else if(count>1){const double angle=6.283185307179586*i/count;const double radius=2.5*std::sqrt(double(count));at[0]+=radius*std::cos(angle);at[1]+=radius*std::sin(angle);}
#ifndef MUTANT_MULEAT_GROUND
        if(api.ground)if(const auto z=api.ground(at[0],at[1],made.request.at[2]))at[2]=*z;   // each on the ground under its own point
#endif
        const auto locator=api.locator(at);require(locator!=0,"locator allocation failed");
        Owned o;o.locator=locator;o.locatorKey=read<Uuid>(s,locator+8);
        try{original(s,o);}catch(...){api.destroy(locator);throw;}
        Setup setup;setup.at=at;
#ifndef MUTANT_MULEAT_FACING
        {const float r=made.request.yaw*3.14159265f/180,c=std::cos(r),n=std::sin(r);setup.rotation={c,-n,0,n,c,0,0,0,1};}
#endif
        setup.locator=locator;setup.config=config;setup.variation=read<uint64_t>(s,clone+0x80);
        const auto expected=read<uint64_t>(s,actors+8*i);o.id=read<uint32_t>(s,expected+8);o.actor=expected;setup.name=sp::mapHash(o.id)^0x6d756c65u; // distinct AI name keys within every owned pool
#ifndef MUTANT_MULEAT_LEDGER
        made.actors.push_back(o); // receipt BEFORE the call, including a native insertion that throws
#endif
        forgetKept(s,setup.name,o.id,api,log);
        const auto id=api.insert(made.unit,setup);
        require(id==o.id&&api.find(id)==expected&&read<uint8_t>(s,expected+sp::ActorLive)==1,"new ID lookup/pool mismatch; receipt retained for release");
        // The way he stands: a kept record of the same name can bring its own.
        if(made.request.yaw!=0&&read<std::array<float,9>>(s,expected+game::GameActor::Place+sizeof(Vec3))!=setup.rotation)
            api.poke(expected+game::GameActor::Place+sizeof(Vec3),setup.rotation.data(),sizeof setup.rotation);
#ifndef MUTANT_MULEAT_POINTERS
        locatorActor(s,api,o,true);
#endif
        pointers(s,made,expected,locator);
        auto actual=weaponIds(s,expected);
        if(made.request.weapon>=0||made.request.kind==Kind::Demens){std::fill(actual.begin(),actual.end(),uint8_t(made.request.weapon>=0?made.request.weapon:0x4f));}
        else if(actual.size()==want.size())actual=want;
        weapons(s,actual);
        if(!actual.empty())api.poke(read<uint64_t>(s,expected+sp::ActorWeaponIds+8),actual.data(),actual.size());
        require(weaponIds(s,expected)==actual,"actor weapon ids did not read back");
#ifdef MUTANT_MULEAT_LEDGER
        made.actors.push_back(o);
#endif
        log("MULEAT made "+std::string(name(made.request.kind))+" id "+hex(id)+" actor "+hex(expected)+" locator "+hex(locator)+" at "+std::to_string(at[0])+" "+std::to_string(at[1])+" "+std::to_string(at[2])+"; no patrol/camp supplied\n");
    }
    state.completed=count;
    log("MULEAT complete requested "+std::to_string(count)+" owned "+std::to_string(made.actors.size())+" pool "+std::to_string(count)+"\n");
}
}
// Friendly: not streamed; the world's own unit (live unitcensus 2026-11-24: resource 964b85829efa4fd9ab3cf7f9e207a6fb,
// body ds/entities/npc/mule/friendly_mule_game_actor) is the template.
const char* location(Kind k){return k==Kind::Mule?"ds/entities/npc/mule/mule_game_actor":k==Kind::Demens?"ds/entities/npc/mule/demens_game_actor"
    :"the world's own friendly MULE unit (body ds/entities/npc/mule/friendly_mule_game_actor)";}
Uuid key(Kind k){return k==Kind::Mule?Uuid{{0x2b,0x87,0x59,0xa8,0x26,0xc4,0x43,0x99,0x9f,0x27,0xa2,0xb9,0x26,0x0f,0x43,0x2c}}:
    k==Kind::Demens?Uuid{{0xa2,0xc5,0x8a,0x1d,0x75,0x14,0x4a,0x7f,0x89,0x2f,0xa3,0xeb,0x36,0xdf,0x74,0xdc}}:
    Uuid{{0x96,0x4b,0x85,0x82,0x9e,0xfa,0x4f,0xd9,0xab,0x3c,0xf7,0xf9,0xe2,0x07,0xa6,0xfb}};}
uint32_t muleType(Kind k){return k==Kind::Mule?0:k==Kind::Demens?2:1;}
// Every native function and site the module relies on, as literal pins (tools/buildmap.py --check counts these in both builds): the
// pinned build's bytes and, where the Xbox app's compile differs, its own (docs/design/xbox.md): the same functions at the map's places.
// The factory (message/object factory by RTTI) takes the RTTI in rcx and returns the object in both; the unit insert, the resource and
// actor factories keep their bytes; the locator's factory is the same one-jump wrapper (only its jump's displacement moved: the
// constructor body 0x2a98510 has its place in the map's hints); the five streaming functions are the arena load's (arenaload.cpp pins
// them with the same bytes; the Xbox ask takes three arguments, as the mod's call passes: manager, ref, level).
const codepins::Table& pinTable(){static const codepins::Table t=[]{codepins::Table x={
    {"object factory",Factory,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x44,0x0f,0xb6,0x49,0x04,0x4c},
        {{"xbox",{0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9}}}},
    {"unit insert",Insert,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}},
    {"locator factory",0x2a952b0,{0x48,0x85,0xd2,0x74,0x08,0x48,0x8b,0xca,0xe9,0x53,0x32,0x00,0x00,0xc3,0xcc,0xcc}},
    {"resource factory",0x2a96be0,{0x48,0x85,0xd2,0x74,0x4c,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xca,0x48,0x8b,0xda}},
    {"actor factory",0x2aae2d0,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x41,0x54,0x41,0x55,0x41}},
    {"stream link",arenaload::StreamLinkFn,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57}},
    {"stream ask",arenaload::StreamAskFn,{0x48,0x8b,0x02,0x4c,0x8b,0x08,0x4d,0x85,0xc9,0x74,0x20,0x49,0x83,0x79,0x10,0x00},
        {{"xbox",{0x48,0x8b,0x02,0x4c,0x8b,0x08,0x4d,0x85,0xc9,0x74,0x1c,0x49,0x83,0x79,0x10,0x00}}}},
    {"stream request",arenaload::StreamRequestFn,{0x40,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,0x9f,0x1e,0x18},
        {{"xbox",{0x40,0x55,0x41,0x54,0x41,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,-1,-1,-1,-1}}}},
    {"stream release",arenaload::StreamReleaseFn,{0x40,0x56,0x41,0x54,0x48,0x81,0xec,0x88,0x00,0x00,0x00,0x80,0xb9,0x99,0x00,0x00},
        {{"xbox",{0x40,0x56,0x41,0x57,0x48,0x83,0xec,0x68,0x80,0xb9,0x99,0x00,0x00,0x00,0x00}}}},
    {"stream unlink",arenaload::StreamUnlinkFn,{0x40,0x56,0x57,0x48,0x83,0xec,0x28,0x80,0xb9,0x99,0x00,0x00,0x00,0x00,0x48,0x8b},
        {{"xbox",{0x40,0x55,0x57,0x48,0x83,0xec,0x48,0x80,0xb9,0x99,0x00,0x00,0x00,0x00,0x48,0x8b,0xfa}}}}};
#ifdef MUTANT_MULEAT_PIN_STEAM_BYTES
    for(auto& p:x)p.builds.clear();
#endif
    return x;}();return t;}
// The pinned build's view of the same pins as 16-byte rows (the tests lay a fake image out from them).
const std::vector<Pin>& pins(){static const std::vector<Pin> p=[]{std::vector<Pin> v;
    for(const auto& q:pinTable()){Pin r{q.rva,{}};for(size_t i=0;i<16;++i)r.bytes[i]=i<q.bytes.size()?uint8_t(q.bytes[i]):0;v.push_back(r);}return v;}();return p;}
// The retained-state reset's pins. The pinned build's own: the map's erase (12-byte entries), the death timer's release, the retirement's
// erase call and the three sites of the record lookup. The Xbox build's: the same erase and release functions (their own bytes; the
// release takes the timer system as a global there and ignores its first argument, which the mod passes as the same object,
// DeadTimerSlot), the retirement's erase call (the same call, then the same free mark at record+0x94; the pinned build's next
// instruction is another one), and its record lookup (the pinned retirement's own index, stride 0x98 and +0x7d0 record array: the
// same bytes in both builds). The three pinned lookup sites have no place in the Xbox build (its lookup is the retirement's own).
const codepins::Table& keptAll(){static const codepins::Table t={
    {"kept map erase",0x1d90a10,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57}}}},
    {"death timer release",0x2f377d0,{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x83,0x3a,0xff,0x48,0x8b,0xda},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x83,0x3a,0xff,0x48,0x8b,0xda}}}},
    {"kept lookup call",0x2aaec91,{0x48,0x81,0xc1,0xb0,0x07,0x00,0x00,0x4c,0x8d,0x87,0xe8,0x0f,0x00,0x00,0x48,0x8d},{{"xbox",{}}}},
    {"kept lookup index",0x2afaa94,{0x48,0x63,0x08,0x48,0x69,0xd1,0x98,0x00,0x00,0x00,0x41,0x89,0x0e,0x48,0x8b,0xc1},{{"xbox",{}}}},
    {"kept lookup record",0x2afaa9e,{0x41,0x89,0x0e,0x48,0x8b,0xc1,0x48,0x03,0x57,0x20,0x48,0x8b,0xcd,0xe8,0x20,0x57},{{"xbox",{}}}},
    // Native retirement: erase this key, then mark this 0x98-byte record free (0x2af1910).
    {"kept retirement erase",0x2af1c0b,{0xe8,0x00,0xee,0x29,0xff,0xc6,0x83,0x94,0x00,0x00,0x00,0x01}},   // only the call's displacement moved
    {"kept record index",0x2af1b9c,{0x48,0x63,0x08,0x48,0x69,0xd9,0x98,0x00,0x00,0x00,0x48,0x03,0x9f,0xd0,0x07,0x00,0x00}}};return t;}
const std::vector<Pin>& keptPins(){static const std::vector<Pin> p=[]{std::vector<Pin> v;
    for(const auto& q:keptTable("")){Pin r{q.rva,{}};for(size_t i=0;i<16;++i)r.bytes[i]=i<q.bytes.size()?uint8_t(q.bytes[i]):0;v.push_back(r);}return v;}();return p;}
const codepins::Table& keptTable(const std::string& build){
    auto pick=[](std::initializer_list<const char*> names){
        codepins::Table x;
        for(const char* n:names){
            for(const auto& p:keptAll()){if(std::string(p.name)==n)x.push_back(p);}
        }
        return x;};
    static const codepins::Table steam=pick({"kept map erase","death timer release","kept lookup call","kept lookup index","kept lookup record","kept retirement erase"});
    static const codepins::Table xbox=pick({"kept map erase","death timer release","kept record index","kept retirement erase"});
#ifndef MUTANT_MULEAT_KEPT_STEAM_TABLE
    return build=="xbox"?xbox:steam;}
#else
    (void)xbox;(void)build;return steam;}   // the mutant: the Xbox build is held to the pinned build's pins
#endif
bool forgetKept(const discovery::Sampler& s,uint32_t nameKey,uint32_t id,const Api& api,const Log& log){
#ifdef MUTANT_MULEAT_KEPT
    (void)s;(void)nameKey;(void)id;(void)api;(void)log;return true;
#else
    try{
        require(nameKey==(sp::mapHash(id)^0x6d756c65u),"not an owned generated name");
#ifndef MUTANT_MULEAT_KEPT_PIN
        for(const auto& p:keptTable(codepins::buildName(s)))if(auto why=codepins::differs(s,p);!why.empty())require(false,"retained-state code differs at "+hex(p.rva)+": "+why);
#endif
        const auto m=read<uint64_t>(s,s.base+mod::game::MuleManager::Slot);require(m!=0,"no MULE manager");
        const auto map=m+KeptMap,data=read<uint64_t>(s,map);
        const auto used=read<int32_t>(s,map+8),capacity=read<int32_t>(s,map+12),count=read<int32_t>(s,m+KeptCount);
        require(capacity>=0&&capacity<=1<<20&&used>=0&&used<=capacity&&count>=0&&count<=1<<20
            &&(!capacity||(data&&(capacity&(capacity-1))==0))&&(!used||used<capacity),"invalid retained-state map");
        int32_t bucket=-1,slot=-1,found=0;
        for(int32_t i=0;i<capacity;++i){const auto e=data+uint64_t(i)*12;
            if(!read<uint32_t>(s,e))continue;
            ++found;
            if(read<uint32_t>(s,e+4)==nameKey){require(bucket<0,"duplicate retained-state key");bucket=i;slot=read<int32_t>(s,e+8);}}
        require(found==used,"retained-state map count differs");
        if(bucket<0)return true;
        const auto records=read<uint64_t>(s,m+KeptRecords);require(records&&slot>=0&&slot<count,"retained-state index invalid");
        const auto record=records+uint64_t(slot)*KeptStride;
#ifndef MUTANT_MULEAT_KEPT_OWNER
        require(read<uint32_t>(s,record+0x8c)==id&&!read<uint8_t>(s,record+0x94),"retained-state owner differs");
#endif
        require(bool(api.eraseKept)&&bool(api.poke),"retained-state erase unavailable");
        const auto timer=read<int32_t>(s,record+0x50);
        if(timer!=-1){
            const auto system=read<uint64_t>(s,s.base+DeadTimerSlot);require(system!=0,"no death timer system");
            const auto n=read<int32_t>(s,system+8);const auto entries=read<uint64_t>(s,system+0x10);
            require(n>=0&&n<=1<<20&&timer>=0&&timer<n&&entries
                &&read<uint32_t>(s,entries+uint64_t(timer)*16+4)==nameKey&&bool(api.releaseKeptTimer),"death timer owner differs");
            api.releaseKeptTimer(system,record+0x50);
            const int32_t none=-1;api.poke(record+0x50,&none,4);
        }
        api.eraseKept(map,uint32_t(bucket));
        require(read<int32_t>(s,map+8)==used-1,"retained-state erase unconfirmed");
        const uint8_t free=1;api.poke(record+0x94,&free,1);
        require(read<uint8_t>(s,record+0x94)==1,"retained-state retirement unconfirmed");
        return true;
    }catch(const std::exception& e){log(std::string("MULEAT retained-state reset refused: ")+e.what()+"; continuing native actor lifecycle\n");return false;}
#endif
}
void slotRound(const discovery::Sampler& s){slotState.active=true;slotState.free=freeWeaponSlots(s);
    slotState.budget=overflowOn?Unbounded:slotState.free<0?0:std::max<int64_t>(0,(slotState.free-int64_t(SlotReserve))/int64_t(SlotsPerBody));}
void setOverflow(bool on){overflowOn=on;}
bool overflow(){return overflowOn;}
void slotRoundEnd(){slotState=Round{};}
// Clamped, not truncated: the overflow's budget (1 << 40) cut to 32 bits read 0 (live ov2: soldiers waited, then refused).
uint32_t bodiesThatFit(const discovery::Sampler& s){int64_t free=0;const auto b=takeBudget(s,free);
#ifndef MUTANT_MULEAT_FIT_CLAMP
    return uint32_t(std::clamp<int64_t>(b,0,int64_t(UINT32_MAX)));
#else
    return uint32_t(std::max<int64_t>(0,b));
#endif
}
uint32_t paceUnit(const discovery::Sampler& s,uint64_t resource,const std::vector<uint64_t>& actors,
                  const std::function<void(uint64_t,const void*,size_t)>& poke,uint32_t lastCap,bool& heldFlag,const Log& log){
    int64_t free=0;const int64_t budget=takeBudget(s,free);
    uint32_t bodies=0,live=0;
    for(const auto a:actors){if(read<uint8_t>(s,a+sp::ActorLive)){++live;if(read<uint8_t>(s,a+sp::ActorLod)==2)++bodies;}}
#ifndef MUTANT_MULEAT_SLOTS
    const uint32_t more=uint32_t(std::min<int64_t>({int64_t(BodyStep),budget,int64_t(live>bodies?live-bodies:0)}));
#else
    (void)budget;const uint32_t more=live>bodies?live-bodies:0;
#endif
    spend(more);const uint32_t cap=bodies+more;
    const bool held=more==0&&live>bodies;
    if(held&&!heldFlag)log("MULEAT bodies held: weapon slots "+(free<0?std::string("unreadable"):std::to_string(free)+" free of 288")+
        " (2 per MULE body, "+std::to_string(SlotReserve)+" kept for the game); "+std::to_string(bodies)+" of "+std::to_string(live)+" have bodies\n");
    heldFlag=held;
    if(cap!=lastCap){poke(resource+0x24,&cap,4);require(read<uint32_t>(s,resource+0x24)==cap,"R+0x24 did not read back");}
    return cap;
}
PoolRoom poolRoom(const discovery::Sampler& s,uint64_t pool){
    PoolRoom r;uint64_t m=0;int32_t words=0,count=0;uint64_t bits=0;
    if(!s.readStrict(s.base+mod::game::MuleManager::Slot,&m,8)||!m||!s.readStrict(m+pool,&words,4)||!s.readStrict(m+pool+0x18,&count,4)||!s.readStrict(m+pool+0x10,&bits,8))return r;
    if(words<0||words>1024||count<0||count>words*64||(words&&!bits))return r;
    int64_t used=0;
    for(int32_t i=0;i<words;++i){uint64_t w=0;if(!s.readStrict(bits+8*uint64_t(i),&w,8))return r;
        for(int b=0;b<64;++b)if(i*64+b<count&&((w>>b)&1))++used;}
    r.count=count;r.free=count-used;return r;
}
RegistryRoom registryRoom(const discovery::Sampler& s){RegistryRoom r;uint64_t a=0;int32_t n=0;
    if(s.readStrict(s.base+ObjectRegistrySlot,&a,8)&&a&&s.readStrict(a+RegistryCount,&n,4)&&n>=0)r.used=n;return r;}
int64_t actorsThatFit(const discovery::Sampler& s){const auto r=poolRoom(s);return r.free<0?-1:std::max<int64_t>(0,r.free-int64_t(ActorPoolReserve));}
int64_t freeWeaponSlots(const discovery::Sampler& s){
    uint64_t system=0;
    if(!codepins::differs(s,slotScanPin()).empty())return -1;
    if(!s.readStrict(s.base+sp::WeaponSystemSlot,&system,8)||!system)return -1;
    int64_t n=0;
    for(uint32_t i=0;i<WeaponSlotCount;++i){uint8_t id=0;if(!s.readStrict(system+WeaponSlots+uint64_t(i)*WeaponSlotStride+WeaponSlotId,&id,1))return -1;if(id==WeaponSlotFree)++n;}
    return n;
}
std::optional<Command> parse(const std::string& text,const std::string& stamp){
    std::istringstream in(text);std::vector<std::string> v;for(std::string x;in>>x;)v.push_back(x);
    if(v.size()<2||stamp.empty()||v.back()!=stamp)return {};
    v.pop_back();Command c;
    if(v[0]=="mulecensus"&&v.size()==1)c.verb=Verb::Census;
    else if(v[0]=="muleat_release"&&v.size()==1)c.verb=Verb::Release;
    else if(v[0]=="muleat_drop"&&v.size()==1)c.verb=Verb::Drop;
    else if(v[0]=="muleat"&&(v.size()==6||v.size()==7)){
        c.verb=Verb::At;if(v[1]=="mule")c.request.kind=Kind::Mule;else if(v[1]=="demens")c.request.kind=Kind::Demens;else if(v[1]=="friendly")c.request.kind=Kind::Friendly;else return {};
        try{size_t n=0;auto value=std::stoull(v[2],&n);if(n!=v[2].size()||value>UINT32_MAX||v[2][0]=='-')return {};c.request.count=uint32_t(value);
            for(size_t i=0;i<3;++i){c.request.at[i]=std::stod(v[i+3],&n);if(n!=v[i+3].size())return {};}
            if(v.size()==7){if(v[6].rfind("weapon=",0)!=0)return {};auto w=v[6].substr(7);auto id=std::stoul(w,&n,0);if(n!=w.size()||id>255)return {};c.request.weapon=int(id);}
            input(c.request);
        }catch(const std::exception&){return {};}
    }else return {};
    return c;
}
bool spawn(const discovery::Sampler& s,const Request& r,const Gate& g,const Api& api,State& state,const Log& log){
    world(state,g,log);
    try{gate(g,true);input(r);pin(s);require(!state.pending,"another request is awaiting its stream");
#ifndef MUTANT_MULEAT_SLOTS
#ifndef MUTANT_MULEAT_ACTORPOOL
        {const auto fit=actorsThatFit(s);const auto room=poolRoom(s);
         require(fit>=int64_t(r.count),fit<0?"the MULE manager's actor pool is unreadable (each MULE-family actor takes one of its 256)":
             "the MULE manager's actor pool has "+std::to_string(room.free)+" of "+std::to_string(room.count)+" free; "+std::to_string(r.count)+
             " actors need "+std::to_string(r.count)+" and "+std::to_string(ActorPoolReserve)+" stay for the camps");}
#endif
        if(!overflowOn){const auto free=freeWeaponSlots(s);
         require(free>=int64_t(SlotReserve+SlotsPerBody),free<0?"the weapon system's slot pool is unreadable (each MULE body takes 2 of its 288 slots)":
             "the weapon system's slot pool has "+std::to_string(free)+" of 288 free; each MULE body takes 2 and "+std::to_string(SlotReserve)+" stay for the game");}
#endif
        auto& stream=state.streams[index(r.kind)];
        if(r.kind!=Kind::Friendly&&!stream.ref){stream.ref=api.open(r.kind);require(stream.ref!=0,"stream allocation failed");}
        state.wanted=r;state.pending=true;state.completed=0;state.failure.clear();log("MULEAT queued "+std::string(name(r.kind))+" count "+std::to_string(r.count)+" Location "+location(r.kind)+"\n");return true;
    }catch(const std::exception& e){state.failure=e.what();log(std::string("MULEAT refused: ")+e.what()+"\n");return false;}
}
// Bodies allowed per private pool (its R+0x24, which the MULE unit reads at every realization through 0x22f78f0):
// those with a body now plus at most BodyStep more per call, while the weapon slot pool keeps SlotReserve free.
void throttle(const discovery::Sampler& s,const Api& api,State& state,const Log& log){
    for(auto& b:state.batches){std::vector<uint64_t> actors;for(const auto& o:b.actors)actors.push_back(o.actor);
        b.cap=paceUnit(s,b.resource,actors,api.poke,b.cap,b.held,log);}
}
void tick(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    world(state,g,log);if(!g.play||!g.loaded||!g.thread)return;
    if(!state.pending){try{throttle(s,api,state,log);}catch(const std::exception& e){log(std::string("MULEAT body throttle: ")+e.what()+"\n");}return;}
    try{finish(s,g,api,state,log);throttle(s,api,state,log);}catch(const std::exception& e){state.pending=false;state.failure=e.what();log(std::string("MULEAT refused: ")+e.what()+"; receipts retained for release/drop\n");
        // Stop a malformed new actor from being realized before a later cleanup attempt.
        for(auto& b:state.batches)for(auto& o:b.actors)try{if(api.find(o.id)==o.actor&&read<uint64_t>(s,o.actor+sp::ActorUnit)==b.unit){const uint8_t one=1;api.poke(o.actor+sp::ActorNoLod,&one,1);}}catch(const std::exception&){log("MULEAT actor quarantine identity unreadable; left untouched\n");}}
}
bool release(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    world(state,g,log);try{gate(g,false);pin(s);state.pending=false;
        for(auto& b:state.batches)while(!b.actors.empty()){releaseActor(s,api,b,b.actors.back(),log);b.actors.pop_back();}
        log("MULEAT release: owned actors gone; no reinforcement/camp/route entries were created\n");return true;
    }catch(const std::exception& e){log(std::string("MULEAT release refused: ")+e.what()+"\n");return false;}
}
bool drop(const discovery::Sampler& s,const Gate& g,const Api& api,State& state,const Log& log){
    world(state,g,log);try{gate(g,false);pin(s);
        auto one=[&](Batch& b,bool retired){identity(s,b.resource,Resource,b.uuid);const auto u=unitOf(s,b.resource);
#ifndef MUTANT_MULEAT_SAMEWORLD
            // A load can keep the world: back to Sam from far away, a long jump. The pool and its actors are still there
            // then, live, while the ledger was retired: those that are still ours are given back like any other.
            if(retired&&u&&u==b.unit)for(size_t i=b.actors.size();i--;)if(mine(s,api,b,b.actors[i])){releaseActor(s,api,b,b.actors[i],log);b.actors.erase(b.actors.begin()+std::ptrdiff_t(i));}
#endif
#ifndef MUTANT_MULEAT_DROP
            require(retired||b.actors.empty(),"release the owned actors first");
            if(u){const auto n=read<uint32_t>(s,u+sp::UnitPool);const auto a=read<uint64_t>(s,u+sp::UnitActors);require(n<=IndexLimit,"pool invalid");
                for(uint32_t i=0;i<n;++i)require(!read<uint8_t>(s,read<uint64_t>(s,a+8*i)+sp::ActorLive),"unit still has live actors");}
#endif
            // Retired ids never enter native lookup/release. Only still-held, UUID-verified locators are destroyed.
            const bool park=b.request.kind==Kind::Friendly;
#ifndef MUTANT_MULEAT_PARK
            if(park){if(retired)return;   // another world's friendly pool: nothing of it is touched
                while(!b.actors.empty()){const auto& o=b.actors.back();locatorActor(s,api,o,false);api.destroy(o.locator);b.actors.pop_back();}
                state.parked.push_back(b);log("MULEAT drop: friendly pool "+hex(b.unit)+" kept listed (empty) until the world changes\n");return;}
#else
            (void)park;
#endif
            if(u){require(b.listed&&u==b.unit,"unit ownership changed");api.unlist(b.resource);require(!unitOf(s,b.resource),"unit removal not confirmed");}
            while(!b.actors.empty()){const auto& o=b.actors.back();locatorActor(s,api,o,false);api.destroy(o.locator);b.actors.pop_back();}api.destroy(b.resource);};
        while(!state.batches.empty()){one(state.batches.back(),false);state.batches.pop_back();}
        while(!state.retired.empty()){one(state.retired.back(),true);state.retired.pop_back();}
        for(size_t i=0;i<state.streams.size();++i){auto& stream=state.streams[i];
            if(stream.bodyRef){api.request(stream.bodyRef,0);api.unlink(stream.bodyRef);stream.bodyRef=0;}   // the body's own reference (a friendly MULE's too)
            if(!stream.ref)continue;
            source(s,stream,i==0?Kind::Mule:Kind::Demens); // verify the reference's key before releasing it
            api.request(stream.ref,0);api.unlink(stream.ref);stream={};}
        state.pending=false;log("MULEAT drop: owned pools and streaming references released\n");return true;
    }catch(const std::exception& e){log(std::string("MULEAT drop refused: ")+e.what()+"\n");return false;}
}
void census(const discovery::Sampler& s,const State& state,const Log& log){
    try{for(auto u:units(s))if(is(s,u,Unit)){const auto r=read<uint64_t>(s,u+sp::UnitResource);const auto n=read<uint32_t>(s,u+sp::UnitPool);const auto a=read<uint64_t>(s,u+sp::UnitActors);uint32_t live=0;
            require(n<=IndexLimit,"pool count invalid");for(uint32_t i=0;i<n;++i)live+=read<uint8_t>(s,read<uint64_t>(s,a+8*i)+sp::ActorLive)!=0;
            log("MULECENSUS resource "+hex(r)+" unit "+hex(u)+" MuleType "+std::to_string(read<uint32_t>(s,r+0x58))+" pool "+std::to_string(n)+" live "+std::to_string(live)+" body "+hex(sp::bodyData(s,r))+"\n");}
        size_t owned=0;for(auto& b:state.batches)owned+=b.actors.size();log("MULECENSUS owned "+std::to_string(owned)+" pending "+std::to_string(state.pending)+" retired pools "+std::to_string(state.retired.size())+" parked friendly pools "+std::to_string(state.parked.size())+" actor pool "+std::to_string(poolRoom(s).free)+" free of "+std::to_string(poolRoom(s).count)+", object registry "+std::to_string(registryRoom(s).used)+" of "+std::to_string(RegistryCapacity)+" weapon slots free "+std::to_string(freeWeaponSlots(s))+" of 288\n");
    }catch(const std::exception& e){log(std::string("MULECENSUS unknown: ")+e.what()+"\n");}
}
void command(const discovery::Sampler& s,const Command& c,const Gate& g,const Api& api,State& state,const Log& log){
#ifndef MUTANT_MULEAT_LAB
    if(!g.lab){log("MULEAT refused: lab command requires puppet_probe\n");return;}
#endif
    if(c.verb==Verb::At)spawn(s,c.request,g,api,state,log);
    else if(c.verb==Verb::Release)release(s,g,api,state,log);
    else if(c.verb==Verb::Drop)drop(s,g,api,state,log);
    else census(s,state,log);
}
Api native(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("MULEAT natives require Windows");
#else
    pin(s);const mod::ImageBase B=s.base;const auto wa=sp::nativeWarriors(s);const auto ma=sp::nativeMules(s);auto streamApi=arenaload::native(B);Api a;
    a.list=wa.list;a.unlist=wa.unlist;a.destroy=wa.release;a.find=ma.findActor;a.release=ma.release;a.poke=ma.poke;
    bool keptKnown=true;for(const auto& p:keptTable(codepins::buildName(s)))keptKnown&=codepins::differs(s,p).empty();
    if(keptKnown){
        a.eraseKept=[B](uint64_t map,uint32_t bucket){reinterpret_cast<void(*)(uint64_t,uint32_t)>(B+0x1d90a10)(map,bucket);};
        a.releaseKeptTimer=[B](uint64_t system,uint64_t field){reinterpret_cast<void(*)(uint64_t,uint64_t)>(B+0x2f377d0)(system,field);};
    }
    auto create=[B,wa](uint64_t type){auto p=reinterpret_cast<uint64_t(*)(uint64_t)>(B+Factory)(B+type);if(p)wa.addRef(p);return p;};
    static uint64_t serial=0;
    auto uuid=[](){Uuid id{{0x6f,0x70,0x65,0x6e,0x73,0x74,0x72,0x61}};const auto n=++serial;std::memcpy(id.data()+8,&n,8);return id;};
    auto openPath=[streamApi](const std::string& path,const Uuid& key){
        struct Storage {uint64_t cell,handle[2];struct {const char* text;uint32_t hash,pad;} location;
            struct {uint32_t count,hash,length,capacity;char text[256];} string;};
        // Storage has process lifetime: the streaming manager may retain the String and handle after world teardown.
        require(path.size()<256,"stream Location too long");auto* x=new Storage{};x->string.count=0x10000000;x->string.hash=0xffffffff;x->string.length=uint32_t(path.size());x->string.capacity=256;
        std::memcpy(x->string.text,path.c_str(),path.size()+1);x->location={x->string.text,0xffffffff,0};x->cell=reinterpret_cast<uint64_t>(x->handle);
        const auto ref=reinterpret_cast<uint64_t>(&x->cell);streamApi.link(ref,reinterpret_cast<uint64_t>(&x->location),key);streamApi.request(ref,8);return ref;};
    a.open=[openPath](Kind k){return openPath(location(k),key(k));};
    a.bodyOpen=[openPath,&s](uint64_t r){const auto h=read<uint64_t>(s,r+0x38),e=read<uint64_t>(s,h);const auto text=read<uint64_t>(s,e);
        std::string path;for(size_t i=0;i<256;++i){const auto c=read<char>(s,text+i);if(!c)return openPath(path,read<Uuid>(s,e+0x10));path+=c;}
        throw std::runtime_error("body Location too long");return uint64_t(0);};
    a.request=streamApi.request;a.unlink=streamApi.unlink;
    a.clone=[wa,create,uuid,streamApi,&s](uint64_t source,uint32_t count,uint64_t body){const auto r=create(Resource);if(!r)return uint64_t(0);
        try{const auto id=uuid();wa.poke(r+8,id.data(),16);
            // Native constructor owns its own body handle; never memcpy a StreamingRef.
            for(auto off:{0x60,0x68,0x70,0x80}){const auto p=read<uint64_t>(s,source+off);if(p)wa.addRef(p);wa.poke(r+off,&p,8);}
            for(auto off:{0x28,0x50,0x58,0x7c}){const auto v=read<uint32_t>(s,source+off);wa.poke(r+off,&v,4);}
            const auto flags=read<uint16_t>(s,source+0x88);wa.poke(r+0x88,&flags,2);const int32_t unlimited=-1;wa.poke(r+0x78,&unlimited,4);
            wa.poke(r+0x20,&count,4);wa.poke(r+0x24,&count,4);const uint8_t noDefault=0;wa.poke(r+0x30,&noDefault,1);wa.link(r+0x38,body);streamApi.request(r+0x38,8);return r;
        }catch(...){wa.release(r);throw;}};
    // ObjectUUID +0x8 and OriginalUUID +0x88 both get the locator's own unique id (see original()).
    a.locator=[wa,create,uuid](const Vec3& at){const auto p=create(Locator);if(!p)return uint64_t(0);const auto id=uuid();wa.poke(p+8,id.data(),16);wa.poke(p+0x88,id.data(),16);wa.poke(p+0x20,at.data(),24);return p;};
    a.insert=[B](uint64_t u,const Setup& setup){uint32_t id=sp::NoActor;const bool made=reinterpret_cast<bool(*)(uint64_t,const Setup*,uint32_t*)>(B+Insert)(u,&setup,&id);return made?id:sp::NoActor;};
    return a;
#endif
}
}
