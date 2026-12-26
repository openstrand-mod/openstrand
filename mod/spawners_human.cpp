#include "spawners.h"
#include "image.h"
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

// ---- Human inventory and owned warrior experiments ----
namespace detail {
uint64_t tableType(const discovery::Sampler& s,mod::ImageBase base,uint64_t vt){
    uint64_t fn=0;uint8_t code[8]{};int32_t displacement=0;
    if(vt<base||vt-base>=0x8000000||!s.read(vt,&fn,8)
       ||fn<base||fn-base>=0x8000000||!s.read(fn,code,8)
       ||code[0]!=0x48||code[1]!=0x8d||code[2]!=0x05||code[7]!=0xc3)return 0;
    std::memcpy(&displacement,code+3,4);
    const uint64_t type=uint64_t(int64_t(fn)+7+displacement);
    return type>=base&&type-base<0x8000000?type-base:0;
}
}
uint64_t reflectedType(const discovery::Sampler& s,mod::ImageBase base,uint64_t object){
    uint64_t vt=0;return object&&s.read(object,&vt,8)?tableType(s,base,vt):0;
}
namespace detail {
// Strict read: never count an unreadable slot as free. UUID uniqueness matters because native unit selection uses it.
WarriorPool warriorPool(const discovery::Sampler& s,mod::ImageBase base,uint64_t resource){
    auto fail=[](const char* why)->void{throw std::runtime_error(why);};
    WarriorPool p;const auto list=census::Census::take(s,base);   // census.h
    if(!list.readable()||list.units().empty())fail("actor manager/unit list unreadable");
    if(!resource)fail("no selected resource");
    std::array<uint8_t,16> uuid{};
    if(!s.read(resource+game::BtUnitResource::Original,uuid.data(),16)||uuid==std::array<uint8_t,16>{})fail("resource UUID unreadable or empty");
    for(size_t i=0;i<list.units().size();++i){
        const uint64_t u=list.units()[i].address;uint64_t r=0;std::array<uint8_t,16> id{};
        if(!u)continue;
        if(!s.read(u+game::GameActorUnit::Resource,&r,8)||!r||!s.read(r+game::BtUnitResource::Original,id.data(),16))fail("unit resource identity unreadable");
        if(id!=uuid)continue;
#ifndef MUTANT_WARRIOR_AMBIGUOUS
        if(p.unit.address||r!=resource)fail("ambiguous resource UUID/unit");
#endif
        p.unit.address=u;p.unit.resource=r;p.unit.uuid=id;p.unit.index=uint32_t(i);
    }
    if(!p.unit.address)fail("selected resource has no loaded unit");
    uint64_t vt=0;uint8_t type=0xff;
#ifndef MUTANT_WARRIOR_CLASS
    if(!s.read(p.unit.address,&vt,8)||vt!=base+game::DSMuleGameActorUnit::Vtable||reflectedType(s,base,resource)!=MuleResourceType)fail("not an exact MULE unit/resource class");
#else
    (void)vt;
#endif
#ifndef MUTANT_WARRIOR_TYPE
    if(!s.read(resource+0x58,&type,1)||type!=4)fail("resource is not Warriors_Battle (MuleType 4)");
#else
    (void)type;
#endif
    uint64_t unitConfig=0;
#ifndef MUTANT_WARRIOR_CONFIG
    if(!s.read(resource+MuleConfig,&p.config,8)||!p.config||!reflectedType(s,base,p.config)
       ||!s.read(resource+MuleUnitConfig,&unitConfig,8)||!unitConfig||!reflectedType(s,base,unitConfig)
       ||!s.read(resource+MuleVariation,&p.variation,8)||(p.variation&&!reflectedType(s,base,p.variation)))fail("config/unit config/variation unreadable");
#else
    (void)unitConfig;p.config=get<uint64_t>(s,resource+MuleConfig);p.variation=get<uint64_t>(s,resource+MuleVariation);
#endif
#ifndef MUTANT_WARRIOR_BODY
    const uint64_t body=bodyData(s,resource);uint64_t entity=0;
    if(!body||rvaOf(s,base,body)!=BodyDataVtable||!s.read(body+BodyStream,&entity,8)||!entity||!reflectedType(s,base,entity))fail("body stream or entity resource is not loaded/readable");
#endif
#ifndef MUTANT_WARRIOR_LOWLOD
    // 0x2aa42e0 (the actor's necrosis effect) reads *(resource+0x70)+0x28 with no test; an unload clears the slot.
    uint64_t lowLod=0;
    if(!s.read(resource+MuleLowLod,&lowLod,8)||!lowLod||!rvaOf(s,base,lowLod)||rvaOf(s,base,lowLod)>=0x10000000)fail("low-LOD data (resource+0x70) is null or unreadable");
#endif
    uint64_t actors=0;
    if(!s.read(p.unit.address+game::GameActorUnit::FirstId,&p.unit.first,4)||!s.read(p.unit.address+game::GameActorUnit::ActorCount,&p.unit.pool,4)
       ||!p.unit.pool||p.unit.pool>MaxPool||p.unit.first>=MaxPool||p.unit.pool>MaxPool-p.unit.first
       ||!s.read(p.unit.address+game::GameActorUnit::Actors,&actors,8)||!actors
       ||!s.read(p.unit.address+UnitReinforced,&p.unit.reinforced,4)||p.unit.reinforced<0
       ||!s.read(resource+ResourceReinforceMax,&p.unit.reinforceMax,4))fail("pool/capacity unreadable or invalid");
    for(uint32_t i=0;i<p.unit.pool;++i){uint64_t actor=0,avt=0;uint32_t id=game::GameActor::NoActor;uint8_t live=0;
        if(!s.read(actors+8*i,&actor,8)||!actor||!s.read(actor,&avt,8)
#ifndef MUTANT_WARRIOR_POOL
           ||avt!=base+game::DSMuleGameActor::Vtable
#endif
           ||!s.read(actor+8,&id,4)||(id&game::GameActor::NoActor)!=((1u<<13)|(p.unit.first+i))
           ||!s.read(actor+game::GameActor::Live,&live,1)||live>1)fail("pool actor/class/id/live unreadable or inconsistent");
        p.actors.push_back(actor);p.ids.push_back(id);p.live.push_back(live);p.unit.live+=live;
    }
    return p;
}
uint32_t warriorFree(const WarriorPool& p){
    auto free=p.unit.pool-p.unit.live;
    if(p.unit.reinforceMax>=0)free=std::min(free,p.unit.reinforced>=p.unit.reinforceMax?0u:uint32_t(p.unit.reinforceMax-p.unit.reinforced));
    return free;
}
void warriorPath(const discovery::Sampler& s,mod::ImageBase base,uint64_t path){
#ifndef MUTANT_WARRIOR_PATH
    uint32_t n=0;uint64_t nodes=0;
    if(reflectedType(s,base,path)!=PatrolPathType||!s.read(path+PathNodes,&n,4)||!n||n>4096
       ||!s.read(path+PathNodeArray,&nodes,8)||!nodes)throw std::runtime_error("not a loaded exact patrol path with nodes");
    for(uint32_t i=0;i<n;++i){uint64_t node=0;Vec3 at{};
        if(!s.read(nodes+8*i,&node,8)||!node||!s.read(node+NodePosition,at.data(),24)||!finite(at))throw std::runtime_error("patrol node unreadable/invalid");}
#else
    (void)s;(void)base;(void)path;
#endif
}
std::string pointerField(const discovery::Sampler& s,uint64_t at){uint64_t v=0;return s.read(at,&v,8)?hex(v):"unknown";}
std::string fullUuid(const discovery::Sampler& s,uint64_t at){std::array<uint8_t,16> id{};if(!s.read(at,id.data(),16))return "unknown";std::ostringstream o;o<<std::hex<<std::setfill('0');for(auto b:id)o<<std::setw(2)<<unsigned(b);return o.str();}
}
bool WarriorState::world(uint64_t p,uint64_t m,bool loaded){
    bool changed=false;
#ifndef MUTANT_WARRIOR_WORLD
    if(!loaded||!p||!m||p!=porter||m!=manager){changed=!owned.empty();owned.clear();}
#endif
    porter=loaded?p:0;manager=loaded?m:0;return changed;
}
namespace detail {
// One owned warrior: released and taken off the reinforcement lists and the route map; throws before anything is
// changed when its identity or a list cannot be verified, and after the release when the release is not confirmed.
void releaseOwned(const discovery::Sampler& s,mod::ImageBase base,const MuleApi& api,const WarriorOwned& o){
    const auto pool=warriorPool(s,base,o.resource);
    const auto member=std::find(pool.ids.begin(),pool.ids.end(),o.id);
#ifndef MUTANT_WARRIOR_OWNED
    if(pool.unit.address!=o.unit||pool.unit.uuid!=o.uuid||member==pool.ids.end()||pool.actors[size_t(member-pool.ids.begin())]!=o.actor
       ||!api.findActor||api.findActor(o.id)!=o.actor)throw std::runtime_error("owned actor identity changed; nothing released");
#else
    (void)member;
#endif
    const int32_t index=listed(s,base,o.id),n=get<int32_t>(s,base+ReinforceIds,-1);
    if(index<0||n<=0||n>4096
#ifndef MUTANT_WARRIOR_CAMP
       ||mapSlot(s,base+ReinforceCamps,CampEntry,o.id)>=0
#endif
      )throw std::runtime_error("owned reinforcement missing or now belongs to a camp");
    // Validate every list/map before calling release; a failed read must not look like an empty map.
#ifndef MUTANT_WARRIOR_LISTS
    for(auto list:{ReinforceIds,ReinforceHashes,ReinforceLifetimes}){uint64_t data=0;int32_t count=0,capacity=0;uint32_t value=0;
        if(!s.read(base+list,&count,4)||count!=n||!s.read(base+list+4,&capacity,4)||capacity<n
           ||!s.read(base+list+8,&data,8)||!data||!s.read(data+4*uint64_t(n-1),&value,4)||!s.read(data+4*uint64_t(index),&value,4))throw std::runtime_error("reinforcement lists unreadable/inconsistent");}
    for(auto map:{ReinforceCamps,ReinforceRoutes}){uint64_t data=0;int32_t count=0,capacity=0;
        if(!s.read(base+map,&data,8)||!s.read(base+map+8,&count,4)||!s.read(base+map+12,&capacity,4)
           ||count<0||capacity<0||count>capacity||(capacity&&(capacity&(capacity-1)))||capacity>4096||(capacity&&!data))throw std::runtime_error("reinforcement map unreadable/invalid");
        for(int32_t j=0;j<capacity;++j){uint8_t entry[24]{};const auto stride=map==ReinforceCamps?CampEntry:RouteEntry;
            if(!s.read(data+stride*uint64_t(j),entry,size_t(stride)))throw std::runtime_error("reinforcement map entries unreadable");}}
#endif
    if(!api.release||!api.erase||!api.poke||!api.findActor)throw std::runtime_error("cleanup callbacks unavailable");
#ifndef MUTANT_WARRIOR_RELEASE
    if(!api.release(o.id)||api.findActor(o.id)||get<uint8_t>(s,o.actor+game::GameActor::Live,1))throw std::runtime_error("native release not confirmed; bookkeeping retained");
#else
    api.release(o.id);
#endif
    const auto slot=mapSlot(s,base+ReinforceRoutes,RouteEntry,o.id);if(slot>=0)api.erase(base+ReinforceRoutes,slot);
    for(auto list:{ReinforceIds,ReinforceHashes,ReinforceLifetimes}){const auto data=get<uint64_t>(s,base+list+8);
        if(index!=n-1){const auto last=get<uint32_t>(s,data+4*uint64_t(n-1));api.poke(data+4*uint64_t(index),&last,4);}
        const int32_t less=n-1;api.poke(base+list,&less,4);}
    if(listed(s,base,o.id)>=0||mapSlot(s,base+ReinforceRoutes,RouteEntry,o.id)>=0)throw std::runtime_error("cleanup verification failed");
}
// An Array<u8> of the game (i32 count, i32 capacity, data at +8) of at most MaxWeaponIds bytes.
std::optional<std::vector<uint8_t>> byteArray(const discovery::Sampler& s,uint64_t at){
    int32_t n=0;uint64_t data=0;
    if(!at||!s.read(at,&n,4)||n<0||uint32_t(n)>MaxWeaponIds||!s.read(at+8,&data,8))return std::nullopt;
    std::vector<uint8_t> v(static_cast<size_t>(n));
    if(n&&(!data||!s.read(data,v.data(),v.size())))return std::nullopt;
    return v;
}
std::string idsText(const std::vector<uint8_t>& ids){std::string o="[";for(size_t i=0;i<ids.size();++i)o+=(i?" ":"")+hex(ids[i]);return o+"]";}
// The first id of the list without a valid, complete parameter, as text; empty when each has one. An empty list makes
// the weapon component ask for id 0 in every slot, and a list shorter than its slots in the others (0x2bafb21).
std::string unknownWeapon(const std::vector<uint8_t>& ids,const WarriorNeeds& n){
    auto bad=[&](uint8_t id)->std::string{
        if(std::find(n.table.begin(),n.table.end(),id)==n.table.end())return "names no weapon parameter";
        const auto it=n.bad.find(id);return it==n.bad.end()?std::string():"has an incomplete weapon parameter: "+it->second;};
    if(ids.empty()){const auto b=bad(0);return b.empty()?b:"the list is empty and id 0x0 "+b;}
    for(size_t i=0;i<ids.size();++i)if(const auto b=bad(ids[i]);!b.empty())return "weapon id "+hex(ids[i])+" (slot "+std::to_string(i)+") "+b;
#ifndef MUTANT_WARRIOR_WEAPON_ZERO
    if(n.zero)if(const auto b=bad(0);!b.empty())return "weapon id 0x0 (asked for in every weapon slot past the list, 0x2bafb21; it had a parameter at the keep) "+b;
#endif
    return {};
}
// A new actor's own weapon id list against the table; with needs.set it is first set to the kept ids in place (the
// list has the config's length, which did not change). Empty when every id has a parameter.
std::string actorWeapons(const discovery::Sampler& s,uint64_t actor,const WarriorNeeds& needs,const std::function<void(uint64_t,const void*,size_t)>& poke){
    auto ids=byteArray(s,actor+ActorWeaponIds);
    if(!ids)return "actor+0x378 (weapon ids) unreadable or over "+std::to_string(MaxWeaponIds);
    if(needs.set&&*ids!=needs.want){
        if(ids->size()!=needs.want.size())return "actor+0x378 holds "+std::to_string(ids->size())+" weapon id(s), the keep recorded "+std::to_string(needs.want.size())+": not set in place";
#ifndef MUTANT_WARRIOR_WEAPON_SET
        if(!poke)return "no write available for actor+0x378";
        if(!needs.want.empty())poke(get<uint64_t>(s,actor+ActorWeaponIds+8),needs.want.data(),needs.want.size());
#else
        (void)poke;
#endif
        ids=byteArray(s,actor+ActorWeaponIds);
        if(!ids||*ids!=needs.want)return "actor+0x378 does not read back the weapon ids "+idsText(needs.want);
    }
    if(const auto bad=unknownWeapon(*ids,needs);!bad.empty())return "actor+0x378 "+idsText(*ids)+": "+bad;
    return {};
}
// The game's LOD pass leaves an actor with the byte +0x1086 set alone (0x2ad13b0): no body is made for it.
bool holdUnrealized(const discovery::Sampler& s,uint64_t actor,const std::function<void(uint64_t,const void*,size_t)>& poke){
#ifndef MUTANT_WARRIOR_WEAPON_HOLD
    if(!poke)return false;
    const uint8_t one=1;poke(actor+ActorNoLod,&one,1);
#else
    (void)poke;
#endif
    return get<uint8_t>(s,actor+ActorNoLod)==1;
}
// What the MULE actor's setup must have left in a new actor; empty when all of it is there.
std::string badActor(const discovery::Sampler& s,const WarriorPool& pool,uint64_t actor){
    uint64_t unit=0,stream=0,config=0,unitConfig=0,wantUnitConfig=0,pending=0;
    if(!s.read(actor+game::GameActor::Unit,&unit,8)||!s.read(actor+ActorStream,&stream,8)||!s.read(actor+ActorConfig,&config,8)
       ||!s.read(actor+ActorUnitConfig,&unitConfig,8)||!s.read(actor+ActorPending,&pending,8)
       ||!s.read(pool.unit.resource+MuleUnitConfig,&wantUnitConfig,8))return "actor fields unreadable";
    if(unit!=pool.unit.address)return "actor+0x10 is not the selected unit";
    if(stream!=pool.unit.resource+BodyStream)return "actor+0xb0 is not the resource's body stream";
    if(!config||config!=pool.config)return "actor+0xb8 is not the resource's config";
    if(!unitConfig||unitConfig!=wantUnitConfig)return "actor+0xc0 is not the resource's unit config";
    if(!pending)return "actor+0xe58 (pending spawn record) is null";
    return {};
}
}
const char* weaponName(uint8_t id){
    static const char* const names[]={"None","AssaultRifle","AssaultRifleLv2","AssaultRifleLv3","AssaultRifleLv4","Grenade","BloodGrenade","BloodGrenadeLv1Extend",
        "BloodGrenadeLv2","ElectricalGrenadeLv1","ElectricalGrenadeLv2","ElectricalGrenadePlace","CoatingSpray","SmokeGrenade","SmokeGrenadeLv2","FreezeGrenade",
        "TranquilizerGun","AmnioticFluidGrenade","ExGrenade0","ExGrenade1","ExGrenade1Plus","ExGrenade2","BolaGun","BolaGunLv2","ShotGun","ShotGunLv2","ShotGunLv3",
        "HandGun","HandGunLv2","HandGunLv3","BloodHandGun","BloodHandGunLv2","AmelieHandGun","C4","GazerBalloon","SamBall","SamBallLv2","Builder","BuilderLv2",
        "Grenader","AirBurstGrenader","Strand","RubberAssaultRifle","RubberAssaultRifleLv2","RubberAssaultRifleLv3","RubberAssaultRifleLv4","RubberShotGun",
        "RubberShotGunLv2","RubberShotGunLv3","Ladder","LadderLv2","Rope","RopeLv2","RopeLv3","StickyGun","FourConsecutiveMissile","SpreadMissile","HologramDevice",
        "Urination","EnemyAssaultRifle","HiggsAssaultRifle","MultiRod","SlipGrenader","EnemyRubberAssaultRifle","Ww1Rifle","Ww1ShotGun","Ww1Grenade","Ww1MachineGun",
        "Ww2SubmachineGun","Ww2Rifle","Ww2Missile","Ww2SmokeGrenade","VietnamAssault","VietnamAssaultWithGrenader","VietnamMachinegun","VietnamGrenade","CliffRifle",
        "AfghanRifle","HiggsKnife","DemensAssaultRifle","DemensShotGun","TrekkingPole","Ww2MissileType2","EnemyGrenade","Ww2Grenade","AfghanGrenade",
        "Ww2AirPlaneMachinegun","Ww2HeavyMachinegun","DemensElectricalGrenade","_","MaserGun","CliffHandGun","RubberFixedGun"};
    return id<sizeof names/sizeof *names?names[id]:"unknown";
}
namespace detail {
std::string weaponText(uint16_t id){return hex(id)+" ("+weaponName(uint8_t(id))+")";}
uint64_t weaponFind(const std::vector<std::pair<uint16_t,uint64_t>>& table,uint16_t id){
    for(const auto& e:table)if(e.first==id)return e.second;   // the first match, as the game's walks take it
    return 0;
}
}
WeaponTables weaponTables(const discovery::Sampler& s,mod::ImageBase base){
    WeaponTables t;
    if(!s.read(base+WeaponSystemSlot,&t.system,8)||!t.system){t.why="no weapon system (*(image+0x7beb0f8))";return t;}
    struct One{uint64_t at,type;std::vector<std::pair<uint16_t,uint64_t>>* out;const char* what;bool wide;};
    for(const auto& o:{One{WeaponTableCount,WeaponParameterType,&t.weapons,"weapon",false},One{WeaponMagazineTable,MagazineParameterType,&t.magazines,"magazine",false},
        One{WeaponProjectileTable,ProjectileParameterType,&t.projectiles,"projectile",false},One{WeaponPartsTable,PartsParameterType,&t.parts,"parts",false},
        One{WeaponAttackTable,AttackParameterType,&t.attacks,"attack",true}}){
        int32_t n=0;uint64_t data=0;
        if(!s.read(t.system+o.at,&n,4)||n<0||uint32_t(n)>MaxWeaponTable||!s.read(t.system+o.at+8,&data,8)||(n&&!data)||(!n&&o.at==WeaponTableCount)){
            t.why=std::string("the ")+o.what+" parameter table (system+"+hex(o.at)+") is empty, unreadable or over "+std::to_string(MaxWeaponTable);return t;}
        for(int32_t i=0;i<n;++i){uint64_t parameter=0;uint16_t id=0;
            if(!s.read(data+8*uint64_t(i),&parameter,8)||!parameter
#ifndef MUTANT_WARRIOR_WEAPON_TABLE
               ||reflectedType(s,base,parameter)!=o.type
#endif
               ||!s.read(parameter+WeaponParameterId,&id,o.wide?2:1)){t.why=std::string("entry ")+std::to_string(i)+" of the "+o.what+" parameter table is not a "+o.what+" parameter";return t;}
            o.out->push_back({id,parameter});}}
    t.read=true;return t;
}
std::string weaponIncomplete(const discovery::Sampler& s,const WeaponTables& t,uint8_t id){
    const uint64_t parameter=weaponFind(t.weapons,id);
    if(!parameter)return "names no weapon parameter";
#ifndef MUTANT_WARRIOR_WEAPON_COMPLETE
    const auto magazines=byteArray(s,parameter+ParameterMagazines),sub=byteArray(s,parameter+ParameterSubMagazines),parts=byteArray(s,parameter+ParameterParts);
    if(!magazines||!sub||!parts)return "its magazine or parts lists (+0x148, +0x158, +0xa8) are unreadable";
    if(magazines->size()+sub->size()>MaxMagazines)return "it lists "+std::to_string(magazines->size()+sub->size())+" magazines, a weapon slot holds "+std::to_string(MaxMagazines);
    for(const auto* list:{&*magazines,&*sub})for(const auto m:*list){
        const uint64_t magazine=weaponFind(t.magazines,m);uint8_t projectile=0;uint16_t attack=0;
        if(!magazine)return "magazine id "+hex(m)+" has no magazine parameter";
        if(!s.read(magazine+MagazineProjectile,&projectile,1))return "magazine "+hex(m)+" is unreadable";
        const uint64_t p=weaponFind(t.projectiles,projectile);
        if(!p)return "projectile id "+hex(projectile)+" of magazine "+hex(m)+" has no projectile parameter";
        if(!s.read(p+ProjectileAttack,&attack,2))return "projectile "+hex(projectile)+" is unreadable";
        if(!weaponFind(t.attacks,attack))return "attack id "+hex(attack)+" of projectile "+hex(projectile)+" has no attack parameter";}
    for(const auto part:*parts)if(!weaponFind(t.parts,part))return "weapon part id "+hex(part)+" has no parts parameter";
#endif
    return {};
}
std::string weaponsMissing(const discovery::Sampler& s,mod::ImageBase base,const std::vector<uint8_t>& ids){
    const auto t=weaponTables(s,base);
    if(!t.read)return "the weapon system's parameter tables are unreadable or not of weapon parameters: "+t.why;
    for(const auto id:ids)if(const auto bad=weaponIncomplete(s,t,id);!bad.empty())return "weapon id "+weaponText(id)+" "+(bad=="names no weapon parameter"?bad:"has an incomplete weapon parameter: "+bad);
    return {};
}
namespace detail {
// The component resources of an entity resource (Array at +0x90): empty when the array is sound (no element null
// or uncounted). A weapon entity resource has no model of its own (live 2026-11-24: +0x48, +0x58 and +0x68 read
// null on the soldiers' rifle while the replay used it); its components are what an entity is made of.
std::string entityComponentsBad(const discovery::Sampler& s,mod::ImageBase base,uint64_t entity){
    uint32_t count=0;uint64_t data=0;
    if(!s.read(entity+EntityComponents,&count,4)||!s.read(entity+EntityComponents+8,&data,8)||count>MaxComponents||(count&&!data))return "its component array (+0x90) is unreadable or over "+std::to_string(MaxComponents);
    for(uint32_t i=0;i<count;++i){uint64_t c=0;uint32_t n=0;
        const bool ok=s.read(data+8*uint64_t(i),&c,8)&&c&&rvaOf(s,base,c)&&rvaOf(s,base,c)<0x10000000&&s.read(c+RefCount,&n,4)&&n;
        if(!ok)return "its component resource "+std::to_string(i)+" of "+std::to_string(count)+" is null or not a counted object (cleared by an unload)";}
    return {};
}
// One line about an entity resource: vtable, references, components.
std::string entityText(const discovery::Sampler& s,mod::ImageBase base,uint64_t entity){
    if(!entity)return "0x0";
    const auto bad=entityComponentsBad(s,base,entity);
    return hex(entity)+" vtable "+hex(rvaOf(s,base,entity))+" references "+field<uint32_t>(s,entity+RefCount)+" components "+field<uint32_t>(s,entity+EntityComponents)+(bad.empty()?std::string(" (sound)"):" ("+bad+")")+" model (+0x58) "+pointerField(s,entity+EntityModel);
}
// Why the object a stream loaded cannot stand in for the held entity resource; empty when it can: a counted object
// of the held one's class with its ObjectUUID and sound components.
std::string streamedBad(const discovery::Sampler& s,mod::ImageBase base,uint64_t loaded,uint64_t held){
    std::array<uint8_t,16> a{},b{};
    if(!rvaOf(s,base,loaded)||rvaOf(s,base,loaded)>=0x10000000||!refs(s,loaded))return "it is not a counted engine object";
#ifndef MUTANT_WARRIOR_WEAPON_STREAM_CLASS
    if(rvaOf(s,base,loaded)!=rvaOf(s,base,held))return "its class (vtable "+hex(rvaOf(s,base,loaded))+") is not the held entity resource's ("+hex(rvaOf(s,base,held))+")";
    if(!s.read(loaded+8,a.data(),16)||!s.read(held+8,b.data(),16)||a!=b)return "its ObjectUUID is not the held entity resource's";
#else
    (void)a;(void)b;(void)held;
#endif
    return entityComponentsBad(s,base,loaded);
}
}
uint64_t streamLoaded(const discovery::Sampler& s,uint64_t ref){
    uint64_t h=0,entry=0,flags=0,object=0;
    if(!ref||!s.read(ref,&h,8)||!h||!s.read(h,&entry,8)||!entry||!s.read(h+8,&flags,8)||!((flags>>52)&0x80)||!s.read(entry+0x20,&object,8))return 0;
    return object;
}
std::string weaponEntityBad(const discovery::Sampler& s,mod::ImageBase base,const WeaponTables& t,const KeptWarrior* kept,uint8_t id){
    if(!id)return {};   // the equip does nothing for a slot whose id is 0 (0x2bac8f1)
    const uint64_t parameter=weaponFind(t.weapons,id);uint64_t entity=0;uint32_t count=0;
    if(!parameter)return "names no weapon parameter";
    if(!s.read(parameter+ParameterEntity,&entity,8))return "its entity resource (+0x80) is unreadable";
    if(!entity)return "its entity resource (+0x80) is null: no weapon entity would be made and the MULE weapon component reads it untested (0x2af28f2)";
    const uint64_t vt=rvaOf(s,base,entity);
    if(!vt||vt>=0x10000000||!s.read(entity+RefCount,&count,4)||!count)return "its entity resource "+hex(entity)+" is not a counted engine object";
    if(const auto bad=entityComponentsBad(s,base,entity);!bad.empty())return "its entity resource "+hex(entity)+": "+bad;
    // A parameter the restore registered: its file is not loaded, so only the object the mod's stream loaded is
    // known to the streaming manager (0x291b0b0 reads the new entity's resolved resource untested).
    if(kept)for(const auto& w:kept->weapons)if(!w.projectile&&w.object==parameter&&w.registered){
        for(const auto& stream:kept->weaponStreams)if(stream.parameter==parameter&&stream.set==entity&&streamLoaded(s,stream.ref)==entity)return {};
        return "its entity resource "+hex(entity)+" is not the object a stream of the restore has loaded (a new weapon entity's resource would not resolve, 0x291b0b0)";}
    return {};
}
WarriorNeeds warriorNeeds(const discovery::Sampler& s,mod::ImageBase base,uint64_t config,const KeptWarrior* kept,int weapon){
    WarriorNeeds n;
    if(const auto t=weaponTables(s,base);t.read){n.tableRead=true;
        for(const auto& e:t.weapons){const auto id=uint8_t(e.first);
            if(std::find(n.table.begin(),n.table.end(),id)!=n.table.end())continue;
            n.table.push_back(id);
            if(const auto bad=weaponIncomplete(s,t,id);!bad.empty())n.bad[id]=bad;
#ifndef MUTANT_WARRIOR_WEAPON_ENTITY_GUARD
            else if(const auto entity=weaponEntityBad(s,base,t,kept,id);!entity.empty())n.bad[id]=entity;
#endif
            }}
    else n.missing.push_back("the weapon system's parameter tables (*(image+0x7beb0f8)+0x10..+0x60) are unreadable or not of weapon parameters: "+t.why);
    if(const auto ids=config?byteArray(s,config+ConfigWeaponIds):std::nullopt){n.config=*ids;n.configRead=true;}
    else n.missing.push_back("the config's weapon ids (config+0x20) are unreadable or over "+std::to_string(MaxWeaponIds));
    if(!n.tableRead||!n.configRead)return n;
    n.want=n.config;
    const bool recorded=kept&&kept->weaponIdsRead&&kept->config==config;
    n.zero=recorded&&kept->zeroAtKeep;
    // One weapon id for every slot of the list: only a list of the config's length can be set in place.
    auto forced=[&](int id,const std::string& whose){
        if(id<0||id>0xff||n.config.empty()){n.missing.push_back(whose+" weapon "+hex(uint32_t(id))+" cannot be set: the config lists no weapon id (an actor's list is set in place)");return false;}
        const std::vector<uint8_t> want(n.config.size(),uint8_t(id));
#ifndef MUTANT_WARRIOR_WEAPON_FORCED
        if(const auto bad=unknownWeapon(want,n);!bad.empty()){n.missing.push_back(whose+" weapon "+weaponText(uint16_t(id))+": "+bad);return false;}
#endif
        n.want=want;n.set=n.forced=true;return true;};
    if(weapon>=0){forced(weapon,"the given");return n;}
    if(recorded&&kept->weaponIds!=n.config){
        // The actor's list is made with the config's count, so only a list of the same length can be set in place.
        const auto bad=unknownWeapon(kept->weaponIds,n);
        if(kept->weaponIds.size()!=n.config.size())n.missing.push_back("the config's weapon ids read "+idsText(n.config)+" and were "+idsText(kept->weaponIds)+" at the keep: another length, an actor's list cannot be set in place");
        else if(!bad.empty())n.missing.push_back("the weapon ids recorded at the keep "+idsText(kept->weaponIds)+": "+bad+" here");
        else{n.set=true;n.want=kept->weaponIds;}
    }
    else if(const auto bad=unknownWeapon(n.config,n);!bad.empty())n.missing.push_back("the config's weapon ids "+idsText(n.config)+": "+bad);
    // The keep's fallback (warriorkeep weapon=0xNN): used only when the unit's own weapon cannot be made here.
    if(!n.missing.empty()&&kept&&kept->fallback>=0&&kept->config==config){
        const auto own=n.missing;n.missing.clear();
        if(!forced(kept->fallback,"the keep's fallback"))n.missing.insert(n.missing.begin(),own.begin(),own.end());}
    // A kept unit in the world whose own weapon cannot be made: a weapon the world's table holds, complete and with
    // a loaded entity resource (the first of DefaultWorldWeapons), unless a weapon was named here or at the keep.
#ifndef MUTANT_WARRIOR_WEAPON_DEFAULT
    if(!n.missing.empty()&&recorded&&kept->fallback<0&&!n.config.empty())for(const auto id:DefaultWorldWeapons){
        const std::vector<uint8_t> want(n.config.size(),id);
        if(!unknownWeapon(want,n).empty())continue;
        n.missing.clear();n.want=want;n.set=n.forced=n.chosen=true;break;}
#endif
    return n;
}
std::string warriorNeedsText(uint64_t config,const KeptWarrior* kept,const WarriorNeeds& n){
    std::string o="weapon ids of config "+hex(config)+" "+(n.configRead?idsText(n.config):std::string("unreadable"));
    if(kept&&kept->weaponIdsRead)o+=", at the keep "+idsText(kept->weaponIds)+(n.configRead?(kept->weaponIds==n.config?" (the same)":" (CHANGED)"):"");
    o+=", weapon parameters "+(n.tableRead?std::to_string(n.table.size()):std::string("unreadable"));
    if(n.set)o+="; each new actor's list (actor+0x378) is set to "+(n.forced?idsText(n.want)+" "+weaponName(n.want.empty()?0:n.want[0])+(n.chosen?" (a world weapon chosen because the unit's own cannot be made here)":" (weapon=0xNN, here or at the keep)"):std::string("the kept ids"))+" before it can be realized";
    if(n.missing.empty())return o+"; nothing missing";
    o+="; MISSING: ";for(size_t i=0;i<n.missing.size();++i)o+=(i?"; ":"")+n.missing[i];
    return o;
}
std::vector<uint32_t> requestWarriors(const discovery::Sampler& s,mod::ImageBase base,ReinforceFn fn,FreeFn free,uint64_t path,uint32_t n,uint64_t resource){
    const auto p=warriorPool(s,base,resource);warriorPath(s,base,path);
#ifndef MUTANT_WARRIOR_NATIVE_ROOM
    if(!n||n>MaxWarriors||n>warriorFree(p))throw std::runtime_error("selected warrior unit no longer has requested capacity");
#endif
#ifdef MUTANT_WARRIOR_FORWARD
    resource=0;
#endif
    return request(fn,free,path,n,resource,p.config,p.variation,"coop-warrior");
}
void warriorAt(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const MuleApi& api,WarriorState& state,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN warriorat refused: "+why+"\n");};
    try{
#ifndef MUTANT_WARRIOR_INPUT
        if(c.verb!=Verb::WarriorAt||!c.hasAt||!finite(c.at)||!c.count||c.count>MaxWarriors)throw std::runtime_error("count 1.."+std::to_string(MaxWarriors)+" and finite X Y Z required");
#endif
        if(!api.paths||!api.reinforceSelected||!api.findActor||!api.move)throw std::runtime_error("validated native callbacks unavailable");
#ifndef MUTANT_WARRIOR_LIMIT
        if(state.owned.size()+c.count>MaxWarriors)throw std::runtime_error("owned warrior limit "+std::to_string(MaxWarriors)+"; warriorrelease first");
#endif
        uint64_t resource=c.address;
        // Without an address: the kept resource (humanloaded hands each era's load over as the keep for its call; live
        // hm1: with WW1 soldiers out, the WW2 load's call found two battle resources and was refused), else the only one.
#ifndef MUTANT_WARRIOR_AT_SCAN
        if(!resource&&state.kept)resource=state.kept->resource;
#endif
        if(!resource){for(const auto& u:readUnits(s,base)){
            if(u.vtable!=game::DSMuleGameActorUnit::Vtable||reflectedType(s,base,u.resource)!=MuleResourceType||get<uint8_t>(s,u.resource+0x58,0xff)!=4)continue;
            if(resource)throw std::runtime_error("multiple battle warrior resources; select a humaninv resource address");
            resource=u.resource;}}
#ifndef MUTANT_WARRIOR_AT_KEPT
        // A kept resource must still be the kept object: its unit may be one warriorrestore made from it.
        if(state.kept&&resource==state.kept->resource)if(auto why=warriorIntact(s,base,*state.kept);!why.empty())throw std::runtime_error("the kept warrior resource cannot be used: "+why);
#endif
        const auto pool=warriorPool(s,base,resource);
        log("SPAWN warriorat resource "+hex(resource)+" UUID "+fullUuid(s,resource+game::BtUnitResource::Original)+" unit "+hex(pool.unit.address)+" pool "+std::to_string(pool.unit.pool)+" live "+std::to_string(pool.unit.live)+" free "+std::to_string(warriorFree(pool))+" config "+hex(pool.config)+" variation "+hex(pool.variation)+" body loaded\n");
#ifndef MUTANT_WARRIOR_ROOM
        if(c.count>warriorFree(pool))throw std::runtime_error("selected warrior unit lacks requested capacity");
#endif
        // What the body's realization reads untested (0x2ac07c0): no request while any of it is missing.
        const KeptWarrior* kept=state.kept&&resource==state.kept->resource?&*state.kept:nullptr;
        const auto needs=warriorNeeds(s,base,pool.config,kept,c.weapon);
        log("SPAWN warriorat realization: "+warriorNeedsText(pool.config,kept,needs)+"\n");
#ifndef MUTANT_WARRIOR_WEAPON_CONFIG
        if(!needs.missing.empty())throw std::runtime_error("the body's weapon component would fault (0x293a5c1): "+needs.missing.front());
#endif
        uint64_t usePath=0;
        struct Borrowed {uint64_t node=0;Vec3 was{};};std::vector<Borrowed> borrowed;
#ifndef MUTANT_WARRIOR_OWN_PATH_BORROWS
        if(c.patrolPath){
            warriorPath(s,base,c.patrolPath);
            uint32_t n=0;uint64_t array=0,n0=0;Vec3 first{};
            if(!s.read(c.patrolPath+PathNodes,&n,4)||n<2||!s.read(c.patrolPath+PathNodeArray,&array,8)||!array
               ||!s.read(array,&n0,8)||!n0||!s.read(n0+NodePosition,first.data(),24)||!finite(first))
                throw std::runtime_error("mod-owned patrol path lacks readable nodes");
            usePath=c.patrolPath;
            log("SPAWN warriorat mod-owned patrol "+hex(usePath)+" nodes "+std::to_string(n)+" first "+text(first)+"; no world path borrowed; guards passed, requesting "+std::to_string(c.count)+"\n");
        } else
#endif
        {
            const auto paths=api.paths();const auto path=nearestPath(s,paths,c.at);
            if(!path)throw std::runtime_error("no loaded patrol path with readable first node");
            warriorPath(s,base,path->address);
            usePath=path->address;
            log("SPAWN warriorat patrol "+hex(usePath)+" first "+text(path->first)+"; native creates at node 0 before move; guards passed, requesting "+std::to_string(c.count)+"\n");
            // Made at the point (live sc4/pr1: made at the nearest path's first node, 200 m off, then moved): the request
            // takes its spawn transform from node 0 (and 1) of the path, read once in the call (game_offsets.md "Loaded
            // patrol paths"); those nodes are put at the point for the call and put back right after it, read back.
            uint64_t array=0;uint32_t n=0;
            if(api.poke&&s.read(usePath+PathNodes,&n,4)&&n&&s.read(usePath+PathNodeArray,&array,8)&&array)
                for(uint32_t i=0;i<std::min<uint32_t>(n,2);++i){Borrowed b;if(s.read(array+8*i,&b.node,8)&&b.node&&s.read(b.node+NodePosition,b.was.data(),24))borrowed.push_back(b);}
        }
        auto giveBack=[&]{
#ifndef MUTANT_WARRIOR_NODES_KEPT
            for(const auto& b:borrowed)api.poke(b.node+NodePosition,b.was.data(),24);
#endif
            bool back=true;for(const auto& b:borrowed){Vec3 now{};back=back&&s.read(b.node+NodePosition,now.data(),24)&&now==b.was;}
            if(!back)log("SPAWN warriorat: the patrol path's first nodes did NOT read back as they were\n");};
#ifndef MUTANT_WARRIOR_NODES_FAR
        for(size_t i=0;i<borrowed.size();++i){Vec3 at=c.at;at[0]+=2.0*double(i);api.poke(borrowed[i].node+NodePosition,at.data(),24);}
#endif
        if(!borrowed.empty())log("SPAWN warriorat: the patrol path's node 0"+std::string(borrowed.size()>1?" and 1":"")+" put at the point for the request (put back after it)\n");
        std::vector<uint32_t> ids;
        try{ids=api.reinforceSelected(usePath,c.count,resource);}catch(...){giveBack();throw;}
        giveBack();
        // Every new id is recorded before any is moved: a failure on one must leave all of them to warriorrelease.
        std::vector<WarriorOwned> fresh;
        for(auto id:ids){
            auto it=std::find(pool.ids.begin(),pool.ids.end(),id);
            if(it==pool.ids.end()||pool.live[size_t(it-pool.ids.begin())]){refuse("returned ID was not a free slot of the selected unit, not owned here: "+hex(id));continue;}
            if(std::any_of(state.owned.begin(),state.owned.end(),[&](const WarriorOwned& o){return o.id==id;}))continue;
            fresh.push_back({id,pool.actors[size_t(it-pool.ids.begin())],pool.unit.address,resource,pool.unit.uuid});
#ifndef MUTANT_WARRIOR_LEDGER
            state.owned.push_back(fresh.back());
#endif
        }
        for(size_t i=0;i<fresh.size();++i){const auto id=fresh[i].id;const auto actor=fresh[i].actor;
            try{
#ifndef MUTANT_WARRIOR_LOOKUP
                if(api.findActor(id)!=actor||get<uint8_t>(s,actor+game::GameActor::Live)!=1||listed(s,base,id)<0){refuse("new ID lookup/live/reinforcement list mismatch; not moved, retained for cleanup: "+hex(id));continue;}
#endif
                // Never leave an actor the game's own update would fault on: released at once, and when the release
                // fails held without a LOD, so the unit's update makes no body for it.
                auto discard=[&](const std::string& bad){
                    try{releaseOwned(s,base,api,fresh[i]);
                        state.owned.erase(std::remove_if(state.owned.begin(),state.owned.end(),[&](const WarriorOwned& o){return o.id==id;}),state.owned.end());
                        refuse("id "+hex(id)+" made in a bad state ("+bad+"): released at once");}
                    catch(const std::exception& e){
                        const bool held=holdUnrealized(s,actor,api.poke);
                        refuse("id "+hex(id)+" made in a bad state ("+bad+") and NOT released ("+e.what()+"): "+(held?"held without a LOD (actor+0x1086 = 1), ":"NOT held without a LOD, ")+"retained for warriorrelease");}};
#ifndef MUTANT_WARRIOR_POINTERS
                // Its setup pointers must be the resource's: its body and AI read them every frame.
                if(const auto bad=badActor(s,pool,actor);!bad.empty()){discard(bad);continue;}
#endif
#ifndef MUTANT_WARRIOR_WEAPON_ACTOR
                // Each id of its weapon list must have a weapon parameter before the unit's update can make its body.
                if(const auto bad=actorWeapons(s,actor,needs,api.poke);!bad.empty()){discard(bad);continue;}
#endif
                auto at=c.at;
                if(c.spots.size()==c.count&&i<c.spots.size())at=c.spots[i];
                else if(fresh.size()>1){const double a=6.283185307179586*double(i)/double(fresh.size());at[0]+=RingMetres*std::cos(a);at[1]+=RingMetres*std::sin(a);}
                const bool moved=api.move(actor,at,c.yaw);
#ifdef MUTANT_WARRIOR_LEDGER
                state.owned.push_back(fresh[i]);
#endif
                log("SPAWN warriorat id "+hex(id)+" kind "+std::to_string((id>>13)&0xff)+" actor "+hex(actor)+" moved "+std::to_string(moved)+" LOD "+field<uint32_t>(s,actor+game::GameActor::Lod)+" weak body "+pointerField(s,actor+game::GameActor::EntityWeak)+" config "+pointerField(s,actor+ActorConfig)+" unit config "+pointerField(s,actor+ActorUnitConfig)+" weapon ids "+idsText(byteArray(s,actor+ActorWeaponIds).value_or(std::vector<uint8_t>{}))+(needs.chosen?" (set to a world weapon)":needs.forced?" (set to the given weapon)":needs.set?" (set to the kept ids)":"")+"; the unit's own update realizes it within 680 m (236 m while a catcher fight runs): warriorbody after a few seconds\n");
            }catch(const std::exception& e){refuse("id "+hex(id)+" not moved ("+e.what()+"); retained for cleanup");}
        }
        log("SPAWN warriorat requested "+std::to_string(c.count)+" returned "+std::to_string(ids.size())+"; owned key coop-warrior count "+std::to_string(state.owned.size())+"\n");
    }catch(const std::exception& e){refuse(e.what());}
}
void warriorRelease(const discovery::Sampler& s,mod::ImageBase base,const MuleApi& api,WarriorState& state,const Log& log){
    if(state.owned.empty()){log("SPAWN warriorrelease: no owned warriors\n");return;}
    for(auto it=state.owned.begin();it!=state.owned.end();){
        try{
            const auto o=*it;releaseOwned(s,base,api,o);
            log("SPAWN warriorrelease id "+hex(o.id)+": native lookup gone, route/camp/list entries gone\n");
            it=state.owned.erase(it);
        }catch(const std::exception& e){log("SPAWN warriorrelease refused id "+hex(it->id)+": "+e.what()+"\n");++it;}
    }
}
// ---- Warriors in the open world: keep, restore, drop, realization ----
int bodyStream(const discovery::Sampler& s,uint64_t resource){
    uint64_t h=0,entry=0,a=0,b=0;
    if(!resource||!s.read(resource+BodyStream,&h,8)||!h||!s.read(h,&entry,8)||!entry)return 0;
    if(bodyData(s,resource))return 2;
    // 0x1de1350: no link while both the entry's +0x10 and +0x18 are null.
    if(!s.read(entry+0x10,&a,8)||!s.read(entry+0x18,&b,8))return 0;
    return a||b?1:0;
}
namespace detail {
// The unit made from exactly this resource object (0x22facd0 and 0x22fb000 compare unit+0x80 by address), and how
// many units carry its UUID (0x22fac00, the reinforcement request's lookup, matches by UUID). False when unreadable.
bool warriorUnits(const discovery::Sampler& s,mod::ImageBase base,uint64_t resource,const std::array<uint8_t,16>& uuid,WarriorUnits& out){
    out={};const auto list=census::Census::take(s,base);   // census.h
    if(!list.readable())return false;
    for(const auto& e:list.units()){
        const uint64_t u=e.address;uint64_t r=0;std::array<uint8_t,16> id{};
        if(!u)continue;
        if(!s.read(u+game::GameActorUnit::Resource,&r,8))return false;
        if(!r)continue;
        if(!s.read(r+game::BtUnitResource::Original,id.data(),16))return false;
        if(id==uuid)++out.sameUuid;
        if(r!=resource)continue;
        if(out.unit)return false;
        uint64_t actors=0;out.unit=u;
        if(!s.read(u+game::GameActorUnit::ActorCount,&out.pool,4)||out.pool>MaxPool||!s.read(u+game::GameActorUnit::Actors,&actors,8)||(out.pool&&!actors))return false;
        for(uint32_t j=0;j<out.pool;++j){uint64_t a=0;uint8_t live=0;
            if(!s.read(actors+8*uint64_t(j),&a,8)||!a||!s.read(a+game::GameActor::Live,&live,1))return false;
            if(live)++out.live;}
    }
    return true;
}
bool imageObject(const discovery::Sampler& s,mod::ImageBase base,uint64_t object){const uint64_t vt=rvaOf(s,base,object);return vt&&vt<0x10000000;}
// A held object that is still that object with a reference.
bool heldWarrior(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k,uint64_t object){
    if(!object)return false;
    for(const auto& h:k.held)if(h.object==object&&rvaOf(s,base,object)==h.vtable&&refs(s,object))return true;
    return false;
}
// One reference of the kept resource against the keep: as kept, null with its object still held (the unload cleared
// it: restorable), null with the object gone, another object, or unreadable.
// Gone: an array element whose array no longer has the storage it had (nothing to write to; never a refusal).
// The object that holds a slot is still the object it was: the kept resource, or a held object.
bool slotOwner(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k,const WarriorSlot& l){
    return l.owner==k.resource?rvaOf(s,base,k.resource)==k.resourceVtable&&refs(s,k.resource)!=0:heldWarrior(s,base,k,l.owner);
}
SlotNow slotNow(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k,const WarriorSlot& l,uint64_t& now){
    now=0;
    if(!slotOwner(s,base,k,l))return SlotNow::Unreadable;
#ifndef MUTANT_WARRIOR_SLOT_ARRAY
    if(l.array)
#else
    if(false)
#endif
    {uint32_t count=0;uint64_t data=0;
        if(!s.read(l.owner+l.array,&count,4)||!s.read(l.owner+l.array+8,&data,8))return SlotNow::Unreadable;
        if(count!=l.arrayCount||data!=l.arrayData)return SlotNow::Gone;}
    if(!s.read(l.at,&now,8))return SlotNow::Unreadable;
    if(now==l.object)return SlotNow::Kept;
    if(now)return SlotNow::Other;
    return heldWarrior(s,base,k,l.object)?SlotNow::Restorable:SlotNow::Unheld;
}
std::string slotText(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k,const WarriorSlot& l){
    uint64_t now=0;
    switch(slotNow(s,base,k,l,now)){
        case SlotNow::Kept:return {};
        case SlotNow::Restorable:return l.what+" is null and its object "+hex(l.object)+" is held";
        case SlotNow::Unheld:return l.what+" is null and its object "+hex(l.object)+" is no longer held";
        case SlotNow::Other:return l.what+" names another object "+hex(now)+" ("+hex(l.object)+" at the keep)";
        case SlotNow::Gone:return l.what+" is in an array that changed (its storage is not the kept one): left alone";
        default:return l.what+" is unreadable";}
}
}
std::string warriorSame(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k){
    if(!k.resource)return "nothing kept";
    if(rvaOf(s,base,k.resource)!=k.resourceVtable||reflectedType(s,base,k.resource)!=MuleResourceType)return "the unit resource's vtable changed (freed or reused)";
    if(uuidAt(s,k.resource+game::BtUnitResource::Original)!=k.uuid)return "the unit resource's UUID changed";
    if(get<uint8_t>(s,k.resource+0x58,0xff)!=4)return "the unit resource is no longer Warriors_Battle";
    if(!refs(s,k.resource))return "the unit resource's reference count is 0";
    for(const auto& h:k.held)if(rvaOf(s,base,h.object)!=h.vtable||!refs(s,h.object))return h.what+" changed or lost its references";
    return {};
}
std::string warriorIntact(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k){
#ifdef MUTANT_WARRIOR_KEPT_INTACT
    (void)s;(void)base;(void)k;return {};
#else
    if(auto why=warriorSame(s,base,k);!why.empty())return why;
    // A reference that names another object, or a cleared one whose object is gone, is a change; cleared ones whose
    // objects are all held are what the replay's unload leaves: warriorrestore sets them again.
    std::string cleared;size_t nested=0;
    for(const auto& l:k.slots){uint64_t now=0;const auto state=slotNow(s,base,k,l,now);
        if(state==SlotNow::Kept||state==SlotNow::Gone)continue;
        if(state!=SlotNow::Restorable)return (l.owner==k.resource?"the unit resource's ":"")+slotText(s,base,k,l);
        if(l.owner==k.resource)cleared+=(cleared.empty()?"":", ")+l.what;else ++nested;}
    if(!cleared.empty()||nested)return "restorable: "+(cleared.empty()?std::to_string(nested)+" reference(s) of the held objects":cleared)
        +" null after the unload, the object(s) still held (warriorrestore sets them again)"
        +(!cleared.empty()&&nested?"; "+std::to_string(nested)+" reference(s) of the held objects null as well":"");
    return {};
#endif
}
}
