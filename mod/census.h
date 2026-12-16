#pragma once
// The actor census: the game actor manager's units and their actors, read once and shared by every reader that used to
// walk M+0x440/+0x448 on its own (the MULEs, camps and gazers of the group features, the catcher and boss readers, the
// lab tools). The runtime keeps one per tick (tickcensus.h); a one-off reader takes its own (Census::take).
//
// The bounds, from the game:
// - The unit list is a Decima array {count +0x440, capacity +0x444, data +0x448} that the listing 0x22facd0 grows on
//   every insert (0x19042b0): the game puts no fixed limit on it. MaxUnits is one sanity ceiling for every reader
//   (live: 18-19 units in the open world, 2026-11-24); over it, or unreadable, the census is not readable.
// - A unit's actors: the listing refuses a unit whose ids would pass IdSpan (first id +0x30 plus pool +0x40 <= 0x2000),
//   and an actor id keeps its pool index in 13 bits (ActorById 0x22fa980: id & 0x1fff). A pool over that is not read.
#include "discovery.h"
#include "gamelayout.h"
#include "bt_layout.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <vector>
namespace mod::census {
constexpr uint32_t MaxUnits=1024;
constexpr uint32_t IdSpan=0x2000;
constexpr unsigned UuidLooks=120;                    // a remembered locator UUID is read again after this many censuses
enum class Kind:uint8_t { Other, Mule, Camp, Gazer, Catcher };
inline Kind kindOf(uint64_t vtableRva){
    if(vtableRva==game::DSMuleGameActorUnit::Vtable)return Kind::Mule;
    if(vtableRva==game::DSMuleCPGameActorUnit::Vtable)return Kind::Camp;
    if(vtableRva==game::DSGazerGameActorUnit::Vtable)return Kind::Gazer;
    if(vtableRva==game::DSCatcherGameActorUnit::Vtable)return Kind::Catcher;
    return Kind::Other;
}
// One entry of the unit list, in list order (a null entry is kept, address 0, so a position stays a position).
struct Unit { uint64_t address=0,vtable=0; bool vtableKnown=false; Kind kind=Kind::Other; };
// A unit's actor pool: first id +0x30, pool +0x40, the actor pointers +0x48 (null slots kept).
struct Pool { bool known=false; uint32_t first=0,count=0; std::vector<uint64_t> actors; };
// A live actor of a kind the census decodes (MULE, camp, gazer): its head read in one copy.
struct Actor {
    uint64_t address=0;
    uint32_t unit=0,slot=0;                          // position in units(), index in its pool
    uint32_t listId=0;                               // (unit position << 13) | (first id + slot): the mod's own handle
    uint32_t id=0;                                   // the game's actor id (+0x8): (the unit class's index << 13) | (first
                                                     // id + slot); the index is the class's (vt+0x38: MULE 1, camp 2,
                                                     // catcher 7, gazer 8), not the list position
    uint32_t lod=0;
    std::array<double,3> place{};std::array<float,9> rotation{};
    uint64_t locator=0,entityRef=0;                  // entityRef: the weak body pointer +0x68 (entity = ref - 0x20)
    bool uuidRead=false;std::array<uint8_t,16> uuid{};   // the locator's ObjectUUID (uuidRead: a locator, read)
    uint32_t state=0,flags=0;                        // MULE: life state +0xea0, flags +0xea4; gazer: flags +0x1b4
    float life=0;                                    // gazer: life +0x180
    uint32_t cause=0;                                // gazer: defeat cause +0xcc
    uint32_t phase=0;                                // camp: phase +0x214
    bool identified() const {return uuidRead&&uuid!=std::array<uint8_t,16>{};}
};
// Locator UUIDs remembered: locators do not change within a world; forgotten with the manager and every UuidLooks.
class LocatorUuids {
public:
    void look(uint64_t manager){if(for_!=manager||++looks_>=UuidLooks){map_.clear();for_=manager;looks_=0;}}
    bool get(const discovery::Sampler& s,uint64_t locator,std::array<uint8_t,16>& out){
        auto known=map_.find(locator);
        if(known==map_.end()){std::array<uint8_t,16> u{};if(!s.read(locator+game::GameActorLocator::UUID,u.data(),16))return false;known=map_.emplace(locator,u).first;}
        out=known->second;return true;}
    size_t size() const {return map_.size();}
private:
    std::map<uint64_t,std::array<uint8_t,16>> map_;uint64_t for_=0;unsigned looks_=0;
};
class Census {
public:
    Census()=default;
    // Reads the unit list now (the manager, the count, the array in one copy, each unit's vtable). Pools and actors are
    // read on first use and kept. `uuids` (optional) remembers locator UUIDs across censuses; it must outlive this one.
    static Census take(const discovery::Sampler& s,mod::ImageBase base,LocatorUuids* uuids=nullptr){
        Census c;c.s_=&s;c.base_=base;c.uuids_=uuids;
        if(!s.read(base+game::GameActorManager::Slot,&c.manager_,8)||!c.manager_)return c;
        if(uuids)uuids->look(c.manager_);
        int32_t count=0;uint64_t array=0;
        if(!s.read(c.manager_+game::GameActorManager::UnitCount,&count,4)||!s.read(c.manager_+game::GameActorManager::Units,&array,8))return c;
        c.count_=count;
#ifndef MUTANT_CENSUS_CAP
        if(count<0||uint32_t(count)>MaxUnits)return c;
#else
        if(count<0)return c;
#endif
        if(count&&!array)return c;
        std::vector<uint64_t> list(static_cast<size_t>(count));
        if(count&&!s.readOnce(array,list.data(),list.size()*8))return c;
        c.units_.resize(list.size());
        for(size_t i=0;i<list.size();++i){auto& u=c.units_[i];u.address=list[i];
            if(u.address&&s.read(u.address,&u.vtable,8)){u.vtableKnown=true;u.kind=u.vtable>=base?kindOf(u.vtable-base):Kind::Other;}}
        c.readable_=true;c.pools_.resize(list.size());
        return c;
    }
    bool readable() const {return readable_;}
    uint64_t manager() const {return manager_;}
    mod::ImageBase base() const {return base_;}
    int32_t count() const {return count_;}           // the list's count as read (also when over the ceiling)
    const std::vector<Unit>& units() const {return units_;}
    const discovery::Sampler* sampler() const {return s_;}
    const Pool& pool(size_t i) const {
        static const Pool none;if(i>=pools_.size()||!s_)return none;
        auto& p=pools_[i];if(p)return *p;
        p.emplace();const auto& u=units_[i];
        uint64_t array=0;uint32_t first=0,n=0;
        if(!u.address||!s_->read(u.address+game::GameActorUnit::FirstId,&first,4)||!s_->read(u.address+game::GameActorUnit::ActorCount,&n,4)
           ||!s_->read(u.address+game::GameActorUnit::Actors,&array,8))return *p;
#ifndef MUTANT_CENSUS_SPAN
        if(first>IdSpan||n>IdSpan-first)return *p;
#endif
        if(n&&!array)return *p;
        p->actors.resize(n);if(n&&!s_->read(array,p->actors.data(),size_t(n)*8)){p->actors.clear();return *p;}
        p->first=first;p->count=n;p->known=true;return *p;
    }
    // Every live actor of the units of this kind (Mule, Camp or Gazer), decoded once per census.
    const std::vector<Actor>& actors(Kind kind) const {
        static const std::vector<Actor> none;const size_t k=size_t(kind);
        if(k>=decoded_.size()||!readable_)return none;
        auto& out=decoded_[k];if(out)return *out;
        out.emplace();++decodes_;
        // The bytes read per actor: up to the last field the kind needs.
        const size_t head=kind==Kind::Mule?size_t(game::DSMuleGameActor::Head):kind==Kind::Gazer?size_t(game::DSGazerGameActor::Flags+4)
                         :kind==Kind::Camp?size_t(game::DSMuleCPGameActor::Phase+4):0;
        if(!head)return *out;
        std::vector<uint8_t> block(head);
        for(size_t i=0;i<units_.size();++i){
            if(units_[i].kind!=kind)continue;
            const auto& p=pool(i);if(!p.known)continue;
            for(uint32_t j=0;j<p.count;++j){
                const uint64_t a=p.actors[j];
                if(!a||!s_->readOnce(a,block.data(),block.size())||!block[game::GameActor::Live])continue;
                Actor x;x.address=a;x.unit=uint32_t(i);x.slot=j;x.listId=(uint32_t(i)<<13)|(p.first+j);
                std::memcpy(&x.id,block.data()+game::GameActor::Id,4);x.id&=game::GameActor::NoActor;
                std::memcpy(&x.lod,block.data()+game::GameActor::Lod,4);std::memcpy(x.place.data(),block.data()+game::GameActor::Place,24);
                std::memcpy(x.rotation.data(),block.data()+game::GameActor::Rotation,36);std::memcpy(&x.locator,block.data()+game::GameActor::Locator,8);
                std::memcpy(&x.entityRef,block.data()+game::GameActor::EntityWeak,8);
                if(kind==Kind::Mule){std::memcpy(&x.state,block.data()+game::DSMuleGameActor::LifeState,4);std::memcpy(&x.flags,block.data()+game::DSMuleGameActor::LifeFlags,4);}
                if(kind==Kind::Gazer){std::memcpy(&x.life,block.data()+game::DSGazerGameActor::Life,4);std::memcpy(&x.flags,block.data()+game::DSGazerGameActor::Flags,4);std::memcpy(&x.cause,block.data()+game::DSGazerGameActor::Cause,4);}
                if(kind==Kind::Camp)std::memcpy(&x.phase,block.data()+game::DSMuleCPGameActor::Phase,4);
                if(x.locator)x.uuidRead=uuids_?uuids_->get(*s_,x.locator,x.uuid):s_->read(x.locator+game::GameActorLocator::UUID,x.uuid.data(),16);
                if(!x.uuidRead)x.uuid={};
                out->push_back(x);
            }
        }
        return *out;
    }
    // The live actor with this game actor id, found as the game's ActorById (0x22fa980) finds it: in a unit whose pool
    // holds the id's index (id & 0x1fff), the actor there whose own id (+0x8) is this one. The id's upper part is the
    // unit class's index (vt+0x38, shared by every unit of the class), not a place in the list. 0 when none.
    uint64_t actorById(uint32_t id) const {
        id&=game::GameActor::NoActor;if(!s_||id==game::GameActor::NoActor)return 0;
        const uint32_t index=id&(IdSpan-1);
        for(size_t i=0;i<units_.size();++i){
            const auto& p=pool(i);if(!p.known||index<p.first||index-p.first>=p.count)continue;
            const uint64_t a=p.actors[index-p.first];uint32_t own=0;uint8_t live=0;
#ifndef MUTANT_CENSUS_BYPOSITION
            if(a&&s_->read(a+game::GameActor::Id,&own,4)&&(own&game::GameActor::NoActor)==id&&s_->read(a+game::GameActor::Live,&live,1)&&live)return a;
#else
            if(a&&i==(id>>13)&&s_->read(a+game::GameActor::Live,&live,1)&&live)return a;
#endif
        }
        return 0;
    }
    unsigned decodes() const {return decodes_;}      // kinds decoded (tests: each at most once per census)
private:
    const discovery::Sampler* s_=nullptr;mod::ImageBase base_{};uint64_t manager_=0;int32_t count_=0;bool readable_=false;
    LocatorUuids* uuids_=nullptr;
    std::vector<Unit> units_;
    mutable std::vector<std::optional<Pool>> pools_;
    mutable std::array<std::optional<std::vector<Actor>>,5> decoded_;
    mutable unsigned decodes_=0;
};
}
