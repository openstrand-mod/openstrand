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
std::function<void(const std::array<uint8_t,16>&)> nativeAlert(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native enemy API requires Windows");
#else
    const uint8_t want[16]={0x40,0x57,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x48,0x8b,0x05,0x80,0xc6,0x3f,0x02};uint8_t got[16]{};
    if(!mod::codepins::read(s,s.base+0x2b649a0,got,16)||std::memcmp(got,want,16))throw std::runtime_error("camp phase function differs");
    auto f=reinterpret_cast<void(*)(const uint8_t*,int)>(s.base+0x2b649a0);
    return [f](const std::array<uint8_t,16>& uuid){alignas(16) uint8_t u[16];std::memcpy(u,uuid.data(),16);f(u,int(AlertPhase));};
#endif
}
std::function<void(uint64_t,uint8_t)> nativeDefeat(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native enemy API requires Windows");
#else
    const uint8_t want[16]={0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,0x1f,0x90,0x4b};uint8_t got[16]{};
    if(!mod::codepins::read(s,s.base+0x2aa8000,got,16)||std::memcmp(got,want,16))throw std::runtime_error("MULE defeat function differs");
    auto f=reinterpret_cast<void(*)(void*,int)>(s.base+0x2aa8000);
    // With a body the game's function queues a damage event on the MULE's damage component (0x2af6930(component,
    // kind+1, by the player?), then 0x2af97d0) and passes "not by the player"; live, an alerted MULE took no notice of
    // that. The same two calls are made here with the player as the one who did it; without a body, the game's
    // function sets the state itself.
    const uint8_t wantA[12]={0x4c,0x8b,0xdc,0x53,0x48,0x81,0xec,0xf0,0x00,0x00,0x00,0x48};uint8_t gotA[12]{};
    bool direct=mod::codepins::read(s,s.base+0x2af6930,gotA,12)&&!std::memcmp(gotA,wantA,12);
    auto queue=reinterpret_cast<void(*)(void*,int,uint8_t)>(s.base+0x2af6930);auto flush=reinterpret_cast<void(*)(void*)>(s.base+0x2af97d0);
    auto* sp=&s;
    return [f,queue,flush,direct,sp](uint64_t actor,uint8_t kind){
        if(!actor||kind>Dead)return;
        uint32_t lod=0;uint64_t component=0;
#ifndef MUTANT_ENEMY_NOBODY
        if(direct&&sp->read(actor+game::GameActor::Lod,&lod,4)&&lod==2&&sp->read(actor+0xe90,&component,8)&&component){
            queue(reinterpret_cast<void*>(component),int(kind)+1,1);flush(reinterpret_cast<void*>(component));return;}
#endif
        f(reinterpret_cast<void*>(actor),int(kind));};
#endif
}
}
