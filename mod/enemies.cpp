#include "buildsel.h"
#include "codepins.h"
#include "image.h"
#include "enemies.h"
#include "enemy_key.h"
#include "census.h"
#include "gamelayout.h"
#include <cstring>
#include <map>
#include <stdexcept>
namespace mod::enemies {
uint8_t condition(uint32_t state,uint32_t flags){
    if(state==3)return Dead;
    if(state==4){
        (void)flags;
#ifndef MUTANT_ENEMY_KIND
        if(flags&(1u<<20))return Fainted;
        if(flags&(1u<<21))return Asleep;
#endif
        return Knocked;
    }
    return Up;   // 1, 2 standing; 5 removed from the world is not a defeat
}
uint64_t key(const std::array<uint8_t,16>& uuid){return enemykey::prefixKey(uuid);}
bool isClone(const std::array<uint8_t,16>& uuid){
#ifndef MUTANT_ENEMY_CLONE_FLAG
    return enemykey::isClone(uuid);
#else
    (void)uuid;return false;
#endif
}
bool rides(const discovery::Sampler& s,uint64_t entityRef){
    uint64_t parent=0;
    if(entityRef<0x10000||(entityRef&7)||!s.read(entityRef-game::WeakPtrRTTITarget::Bias+game::Entity::Parent,&parent,8))return false;
#ifndef MUTANT_ENEMIES_RIDES
    return parent!=0;
#else
    return false;
#endif
}
std::vector<Mule> readMules(const census::Census& c){
    std::vector<Mule> out;if(!c.sampler())return out;
    // One copy per actor (head and life state together) and the locator's UUID remembered (census.h): 150 MULEs were
    // 450 double-checked reads every look. A state caught mid-change is harmless: a defeat counts at the second look.
    for(const auto& a:c.actors(census::Kind::Mule)){
        if(!a.locator||!a.uuidRead)continue;                             // reinforcements have no locator: not shared
        Mule m;m.address=a.address;m.id=a.listId;m.state=a.state;m.flags=a.flags;m.lod=a.lod;m.position=a.place;m.rotation=a.rotation;
        m.rides=m.lod==2&&rides(*c.sampler(),a.entityRef);
        m.uuid=a.uuid;m.clone=isClone(m.uuid);out.push_back(m);
    }
    return out;
}
std::vector<Mule> readMules(const discovery::Sampler& s,mod::ImageBase base){
    static census::LocatorUuids uuids;return readMules(census::Census::take(s,base,&uuids));
}
std::vector<Camp> readCamps(const census::Census& c){
    std::vector<Camp> out;
    for(const auto& a:c.actors(census::Kind::Camp)){
        if(!a.locator||!a.uuidRead)continue;
        Camp x;x.address=a.address;x.uuid=a.uuid;x.phase=a.phase;out.push_back(x);
    }
    return out;
}
std::vector<Camp> readCamps(const discovery::Sampler& s,mod::ImageBase base){return readCamps(census::Census::take(s,base));}
std::vector<uint64_t> CampSync::observe(const std::vector<Camp>& camps){
    std::vector<uint64_t> out;std::map<uint64_t,uint32_t> next;
    for(auto& c:camps){
        uint64_t k=key(c.uuid);next[k]=c.phase;
        // What was alerted here for the partner is not news; the mark goes when the camp has been seen alarmed and is
        // calm again (the game needs a moment to act on the request, so a calm look right after it does not count).
        auto mark=applied_.find(k);
        if(!alarmed(c.phase)){if(mark!=applied_.end()&&mark->second)applied_.erase(mark);continue;}
        auto old=seen_.find(k);
#ifndef MUTANT_ENEMY_CAMP_ECHO
        if(mark!=applied_.end()){mark->second=true;continue;}
#endif
        if(!primed_||old==seen_.end()||alarmed(old->second))continue;
        out.push_back(k);
    }
    seen_.swap(next);primed_=true;
    return out;
}
const Camp* CampSync::wanted(const std::vector<Camp>& camps,uint64_t k) const {
    for(auto& c:camps)if(key(c.uuid)==k){
#ifndef MUTANT_ENEMY_CAMP_TWICE
        if(alarmed(c.phase))return nullptr;
#endif
        return &c;
    }
    return nullptr;
}
namespace {
// A clone of the mod's: every clone has the same key (isClone), so a down is not shared by it.
bool unshared(const Mule& m){
#ifndef MUTANT_ENEMY_CLONES
    return m.clone;
#else
    (void)m;return false;
#endif
}
}
std::vector<Down> Sync::observe(const std::vector<Mule>& mules){
    std::vector<Down> out;std::map<uint64_t,uint8_t> next;
    for(auto& m:mules){
        if(unshared(m))continue;
        uint64_t k=key(m.uuid);uint8_t now=condition(m.state,m.flags);next[k]=now;
        auto old=seen_.find(k);
        auto mark=applied_.find(k);
        if(now==Up){pending_.erase(k);if(mark!=applied_.end()&&mark->second)applied_.erase(mark);continue;}
#ifndef MUTANT_ENEMY_ECHO
        if(mark!=applied_.end()){mark->second=true;continue;}           // put down here for the partner: not news
#endif
        // Reported at the second look in a row that shows it down the same way after it was seen standing: the game
        // passes a MULE through a down state for a moment when it brings its body in.
        auto wait=pending_.find(k);
        if(wait!=pending_.end()){
            if(wait->second==now)out.push_back({k,now});
            pending_.erase(wait);continue;
        }
        if(!primed_||old==seen_.end()||old->second!=Up)continue;      // already down, or not seen standing before
#ifndef MUTANT_ENEMY_HASTY
        pending_[k]=now;
#else
        out.push_back({k,now});
#endif
    }
    seen_.swap(next);primed_=true;
    return out;
}
std::vector<Down> Sync::everything(const std::vector<Mule>& mules){
    std::vector<Down> out;
    for(auto& m:mules){
        if(unshared(m))continue;
        uint8_t now=condition(m.state,m.flags);
#ifndef MUTANT_ENEMY_ALL_UP
        if(now==Up)continue;
#endif
        out.push_back({key(m.uuid),now});
    }
    return out;
}
const Mule* Sync::wanted(const std::vector<Mule>& mules,const Down& d) const {
    for(auto& m:mules)if(!unshared(m)&&key(m.uuid)==d.key){
#ifndef MUTANT_ENEMY_TWICE
        if(condition(m.state,m.flags)!=Up)return nullptr;
#endif
        if(m.state==5)return nullptr;
        return &m;
    }
    return nullptr;
}
// The pinned code of the native calls. The Xbox app's build (docs/design/xbox.md): the camp phase is the export's own
// body (the pinned export 0x2b642d0 is a jump to 0x2b649a0; the Xbox one looks the camp up and calls the phase switch
// itself); the damage queue lost its "by the player" argument (every caller of the pinned build passes 0, the Xbox
// compile dropped it) and the flush 0x2af97d0 is inlined into its only caller, the defeat.
namespace {
const codepins::Pin CampPhase{"camp phase",CampPhaseFn,{0x40,0x57,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x48,0x8b,0x05,0x80,0xc6,0x3f,0x02},
    {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x8b,0xda,0x48,0x8b,0xd1,0xe8,-1,-1,-1,-1}}}};
const codepins::Pin Defeat{"MULE defeat",DefeatFn,{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,0x1f,0x90,0x4b},
    {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}};
const codepins::Pin DamageQueue{"MULE damage queue",DamageQueueFn,{0x4c,0x8b,0xdc,0x53,0x48,0x81,0xec,0xf0,0x00,0x00,0x00,0x48},
    {{"xbox",{0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x18,0x57,0x48,0x81,0xec,0xc0}}}};
const codepins::Pin DamageStep{"MULE damage step",DamageStepFn,{0x40,0x55,0x53,0x56,0x57,0x41,0x57,0x48,0x8d,0x6c,0x24,0xd0}};
}
std::string checkAlert(const discovery::Sampler& s){return codepins::differs(s,CampPhase).empty()?std::string():"camp phase function differs";}
std::string checkDefeat(const discovery::Sampler& s,bool& direct){
    direct=false;
    if(!codepins::differs(s,Defeat).empty())return "MULE defeat function differs";
    direct=codepins::differs(s,DamageQueue).empty()&&codepins::differs(s,DamageStep).empty();
    return {};
}
// The record the damage queue appended last (the component's queue: +0x50 count, +0x58 records of 0x90 bytes): its
// source (+0x64) becomes the player, what the pinned build's queue writes when told "by the player". 0 when unreadable.
uint64_t lastRecordSource(const discovery::Sampler& s,uint64_t component){
    int32_t n=0;uint64_t data=0;
    if(!component||!s.read(component+QueueCount,&n,4)||n<=0||!s.read(component+QueueData,&data,8)||!data)return 0;
    return data+uint64_t(n-1)*QueueRecord+RecordSource;
}
namespace {
std::function<void(const std::array<uint8_t,16>&)> nativePhase(discovery::Sampler& s,uint32_t phase){
#ifndef _WIN32
    (void)s;(void)phase;throw std::runtime_error("native enemy API requires Windows");
#else
    if(auto why=checkAlert(s);!why.empty())throw std::runtime_error(why);
    auto f=reinterpret_cast<void(*)(const uint8_t*,int)>(s.base+CampPhaseFn);
    return [f,phase](const std::array<uint8_t,16>& uuid){alignas(16) uint8_t u[16];std::memcpy(u,uuid.data(),16);f(u,int(phase));};
#endif
}
}
std::function<void(const std::array<uint8_t,16>&)> nativeAlert(discovery::Sampler& s){return nativePhase(s,AlertPhase);}
std::function<void(const std::array<uint8_t,16>&)> nativeSettle(discovery::Sampler& s){return nativePhase(s,0);}
std::function<void(uint64_t,uint8_t)> nativeDefeat(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native enemy API requires Windows");
#else
    bool direct=false;
    if(auto why=checkDefeat(s,direct);!why.empty())throw std::runtime_error(why);
    auto f=reinterpret_cast<void(*)(void*,int)>(s.base+DefeatFn);
    // With a body the game's function queues a damage event on the MULE's damage component (0x2af6930(component,
    // kind+1, by the player?), then 0x2af97d0, which runs 0x2b23440 until the queue is empty) and passes "not by the
    // player"; live, an alerted MULE took no notice of that. The same calls are made here with the player as the one who
    // did it; without a body, the game's function sets the state itself. On the Xbox build the queue has no "by the
    // player" argument: the record it appended gets the player as its source, as the pinned build's queue writes it.
    auto queue=reinterpret_cast<void(*)(void*,int,uint8_t)>(s.base+DamageQueueFn);auto step=reinterpret_cast<void(*)(void*)>(s.base+DamageStepFn);
    const bool xbox=buildsel::xbox(s);const uint64_t idSlot=s.base+game::PorterActor::IdSlot;
    auto* sp=&s;
    return [f,queue,step,direct,xbox,idSlot,sp](uint64_t actor,uint8_t kind){
        if(!actor||kind>Dead)return;
        uint32_t lod=0;uint64_t component=0;
#ifndef MUTANT_ENEMY_NOBODY
        if(direct&&sp->read(actor+game::GameActor::Lod,&lod,4)&&lod==2&&sp->read(actor+DamageComponent,&component,8)&&component){
            queue(reinterpret_cast<void*>(component),int(kind)+1,1);
            uint32_t self=0;
            if(xbox)if(const uint64_t at=lastRecordSource(*sp,component);at&&sp->read(idSlot,&self,4))*reinterpret_cast<volatile uint32_t*>(at)=self;
            for(int i=0;i<64;++i){int32_t n=0;if(!sp->read(component+QueueCount,&n,4)||n<=0)break;step(reinterpret_cast<void*>(component));}
            return;}
#endif
        f(reinterpret_cast<void*>(actor),int(kind));};
#endif
}
}
