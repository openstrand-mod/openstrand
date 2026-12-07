#pragma once
// The entity registry: one identity map for the world's entities and the actor census's actors, on the game's own
// structures (subsystem-entity map, seams E1 and E4).
//
// - Identity, in this order (identity()): an entity UUID of version 3 is the identity itself (name-based: level and
//   spawnpoint placements, equal on every copy of the same build; the version nibble is uuid[6] >> 4, live: 320 placed
//   entities v3, all 146 actor-backed ones v4); else the actor's locator UUID (actor +0x18 -> +0x8, equal on every
//   copy: 150 MULEs, 9 camps, 74 gazers); else a net id the authority that made it gave it (bound by the mod); else
//   none (a runtime object nobody named: not matched across copies).
// - The world's listener list (E1: W+0x420, called inside the world's lock W+0x30) reports adds and removals. Adds run
//   on worker threads too (H7: the game thread and four workers in 90 s), removals on the game thread only: both are
//   posted to one queue (in the order the world's lock gives them) and applied on the game thread by drain(), so the
//   registry itself is only ever touched there. A full queue drops the event and counts it.
// - The actors come from the tick's census (census.h): adopt() points the registry at it, and the indexes by locator
//   UUID and by actor address are built on the first lookup of that census (E4: actor +0x68 is the entity's weak
//   pointer, entity = ref - 0x20).
// Not thread-safe except post(): the runtime uses the rest under its tick lock only.
#include "census.h"
#include <functional>
#include <map>
#include <mutex>
#include <tuple>
#include <unordered_map>
#include <vector>
namespace mod::entityreg {
using Uuid=std::array<uint8_t,16>;
constexpr size_t QueueMax=8192;                  // events waiting for the game thread (a load adds about 2000 entities)
constexpr size_t EntitiesMax=1u<<16;              // entities kept (live: about 2000 in the world map)
enum class Tier:uint8_t { None, Level, Locator, Net };
struct Key {
    Tier tier=Tier::None;Uuid id{};
    bool valid() const {return tier!=Tier::None;}
    friend bool operator<(const Key& a,const Key& b){return std::tie(a.tier,a.id)<std::tie(b.tier,b.id);}
    friend bool operator==(const Key& a,const Key& b){return a.tier==b.tier&&a.id==b.id;}
};
inline unsigned version(const Uuid& u){return unsigned(u[6]>>4);}
inline bool zero(const Uuid& u){return u==Uuid{};}
inline Key identity(const Uuid& entity,const Uuid* locator,const Uuid* net){
#ifndef MUTANT_ENTITYREG_ANY_VERSION
    if(version(entity)==3)return {Tier::Level,entity};
#else
    if(!zero(entity))return {Tier::Level,entity};
#endif
    if(locator&&!zero(*locator))return {Tier::Locator,*locator};
    if(net&&!zero(*net))return {Tier::Net,*net};
    return {};
}
// One world event, as the listener saw it (the UUID read there, inside the world's lock, while the entity is valid).
struct Event { bool added=true; uint64_t entity=0; Uuid uuid{}; bool gameThread=true; };
class Queue {
public:
    bool post(const Event& e){
        std::lock_guard<std::mutex> l(m_);
        if(e.added)++(e.gameThread?gameAdds_:workerAdds_);else ++removes_;
#ifndef MUTANT_ENTITYREG_UNBOUNDED
        if(v_.size()>=QueueMax){++dropped_;return false;}
#endif
        v_.push_back(e);return true;}
    std::vector<Event> take(){std::lock_guard<std::mutex> l(m_);std::vector<Event> out;out.swap(v_);return out;}
    struct Counts { uint64_t gameAdds=0,workerAdds=0,removes=0,dropped=0; };
    Counts counts() const {std::lock_guard<std::mutex> l(m_);return {gameAdds_,workerAdds_,removes_,dropped_};}
private:
    mutable std::mutex m_;std::vector<Event> v_;uint64_t gameAdds_=0,workerAdds_=0,removes_=0,dropped_=0;
};
struct Entry { uint64_t entity=0; Uuid uuid{}; Uuid net{}; Key key; };
class Registry {
public:
    // The listener's two slots (any thread): only posted.
    bool added(uint64_t entity,const Uuid& uuid,bool gameThread){return queue_.post({true,entity,uuid,gameThread});}
    bool removed(uint64_t entity,bool gameThread=true){return queue_.post({false,entity,{},gameThread});}
    // The game thread: the posted events, in their order. A removal forgets the entity and its key (an add and its
    // removal in one drain leave nothing). Returns the events applied.
    size_t drain(){
        auto events=queue_.take();
        for(const auto& e:events){
            if(!e.added){erase(e.entity);continue;}
            erase(e.entity);
            if(entities_.size()>=EntitiesMax){++full_;continue;}
            Entry x;x.entity=e.entity;x.uuid=e.uuid;x.key=identity(e.uuid,nullptr,nullptr);
            entities_[e.entity]=x;if(x.key.valid())byKey_[x.key]=e.entity;
        }
        return events.size();
    }
    // Tier 3: the authority's id for an entity it made (a v4 object): the entity is found by it from now on.
    bool bind(uint64_t entity,const Uuid& net){
        auto it=entities_.find(entity);if(it==entities_.end()||zero(net))return false;
        if(it->second.key.valid())byKey_.erase(it->second.key);
        it->second.net=net;it->second.key=identity(it->second.uuid,nullptr,&net);byKey_[it->second.key]=entity;return true;}
    // A new world (a load): the old world's entities are gone with it.
    void clear(){entities_.clear();byKey_.clear();queue_.take();census_=nullptr;build_=0;indexed_=false;}
    const Entry* entity(uint64_t e) const {auto it=entities_.find(e);return it==entities_.end()?nullptr:&it->second;}
    const Entry* find(const Key& k) const {auto it=byKey_.find(k);return it==byKey_.end()?nullptr:entity(it->second);}
    size_t size() const {return entities_.size();}
    uint64_t full() const {return full_;}
    Queue::Counts counts() const {return queue_.counts();}

    // The tick's census (it must outlive the lookups made with it) and its build number (TickCensus::stats().builds: a
    // census read again in the same place is another census); the actor indexes are built on first use.
    void adopt(const census::Census& c,uint64_t build){
#ifndef MUTANT_ENTITYREG_STALE_INDEX
        if(census_!=&c||build!=build_){census_=&c;build_=build;indexed_=false;}
#else
        if(census_!=&c){census_=&c;build_=build;indexed_=false;}
#endif
    }
    // The decoded actor (MULE, camp or gazer) with this locator UUID, or of this address.
    const census::Actor* byLocator(const Uuid& u) const {index();auto it=locators_.find(u);return it==locators_.end()?nullptr:it->second;}
    const census::Actor* actor(uint64_t address) const {index();auto it=actors_.find(address);return it==actors_.end()?nullptr:it->second;}
    // E4: the actor's entity, from its weak pointer as the census read it (0 when it has none that looks like one).
    uint64_t entityOf(uint64_t actorAddress) const {
        const auto* a=actor(actorAddress);if(!a)return 0;
#ifndef MUTANT_ENTITYREG_RAW_REF
        if(a->entityRef<game::WeakPtrRTTITarget::Bias)return 0;
        const uint64_t e=a->entityRef-game::WeakPtrRTTITarget::Bias;
        return e>=0x10000&&e<0x0000800000000000ULL&&!(e&7)?e:0;
#else
        return a->entityRef;
#endif
    }
    unsigned indexes() const {return indexes_;}      // tests: one index per census
private:
    void erase(uint64_t e){auto it=entities_.find(e);if(it==entities_.end())return;
        if(it->second.key.valid()){auto k=byKey_.find(it->second.key);if(k!=byKey_.end()&&k->second==e)byKey_.erase(k);}
        entities_.erase(it);}
    void index() const {
        if(indexed_)return;
        locators_.clear();actors_.clear();indexed_=true;if(!census_)return;++indexes_;
        for(auto kind:{census::Kind::Mule,census::Kind::Camp,census::Kind::Gazer})
            for(const auto& a:census_->actors(kind)){actors_[a.address]=&a;if(a.identified())locators_.emplace(a.uuid,&a);}
    }
    Queue queue_;
    std::unordered_map<uint64_t,Entry> entities_;std::map<Key,uint64_t> byKey_;uint64_t full_=0;
    const census::Census* census_=nullptr;uint64_t build_=0;
    mutable bool indexed_=false;mutable unsigned indexes_=0;
    mutable std::map<Uuid,const census::Actor*> locators_;mutable std::unordered_map<uint64_t,const census::Actor*> actors_;
};
// The listener's place in the world (E1), kept by the game thread: on the world it is in, or to be added to the world
// now there (a load makes a new world, and the old one's list goes with it). `listed` reads whether the listener is
// in a world's list; `add`/`remove` change it under the world's lock (0x1904030 on W+0x420, 0x237b7f0).
struct WorldOps {
    std::function<bool(uint64_t world)> listed;
    std::function<bool(uint64_t world)> add,remove;
};
class Placement {
public:
    // Each tick on the game thread, with the world there now (0 between worlds). Returns true when the registry must
    // forget its entities (the world changed: a new one or none).
    bool step(uint64_t world,const WorldOps& ops){
        bool changed=world!=world_;
#ifndef MUTANT_ENTITYREG_TRUST_ADDRESS
        if(!changed&&world&&on_&&!ops.listed(world))changed=true;   // a new world at the old one's address
#endif
        if(changed){world_=world;on_=false;}
        if(world&&!on_&&!failed_){if(ops.add(world)){on_=true;++adds_;}else failed_=true;}
        return changed;
    }
    // Before the mod lets go (its code would be called after it is gone): out of the world it is in.
    void stop(uint64_t world,const WorldOps& ops){
        if(on_&&world&&world==world_&&ops.listed(world))ops.remove(world);
        on_=false;world_=0;
    }
    bool on() const {return on_;}
    bool failed() const {return failed_;}
    unsigned adds() const {return adds_;}
private:
    uint64_t world_=0;bool on_=false,failed_=false;unsigned adds_=0;
};
}
