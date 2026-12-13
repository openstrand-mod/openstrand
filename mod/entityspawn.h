#pragma once
// The game's entity spawner, by resource path and GUID: the pinned calls held items (held.h), the cutscene props
// (throwprops.h) and character bodies (charbody.h) all use. A spawner is made from a path and a GUID (CreateSpawner, a
// reference the streaming manager registers, priority 0), started (StartSpawner), polled until its load is done and
// realized into an entity (RealizeSpawner), and undone with the steps teardownPlan names. Everything here is game-free
// except nativeApi (Windows); the held items' use is proven live (plan item E6, a film entity, a BB pod).
//
// The calls and the teardown steps are from Stranded Together (TrollTaylor/stranded-together@781ee2a,
// native/mod/partner_holo.cpp SpawnBeginField, SpawnPoll, RemoveSteps; docs/real-partner-body.md section 2.1); the bytes
// are pinned in entityspawn.cpp and the addresses were checked in the RE atlas.
#include "bosstrap.h"
#include "discovery.h"
#include "gamelayout.h"
#include "puppet.h"
#include <cstdint>
#include <functional>
#include <string>
namespace mod::entityspawn {
// The game's spawner, string and removal calls (RVAs) and the spawner and streaming manager vtables (build 13300582; the
// bytes are pinned in entityspawn.cpp). RemoveEntity is bosstrap.h's.
constexpr uint64_t CreateSpawner=0x2380870,StartSpawner=0x237df80,RealizeSpawner=0x2375ba0,CancelSpawner=0x2372cb0,
    StrCtor=0x190aa00,StrDtor=0x190ad20,SpawnerVtable=0x3d07fa8,StreamManagerVtable=0x3c1dec8,SpawnerCtorStore=0x236cfce;
// An entity's resource reference (entity +0x58 -> handle {entry, manager | priority << 52}; the entry's String at +0, GUID
// at +0x10, resource object at +0x20), a spawner's fields, and the streaming manager's stop flag.
constexpr uint64_t ResourceRef=game::Entity::Resource,EntryString=0x0,EntryGuid=0x10,EntryObject=0x20;
constexpr uint64_t SpawnerRefCount=0x18,SpawnerLoaded=0x168,StreamStop=0x99;
constexpr unsigned MaxPath=96;                 // a path is at most this many characters of printable ASCII
enum class Poll:uint8_t {Loading,Ready,Failed};
// What a spawner made must be undone with: the steps the partner's teardown takes.
// realized: Realize has run (the entity exists); alive: that entity is still the one we made; loaded: the load finished.
enum class Teardown:uint8_t {Nothing,RemoveEntity,RealizeAndRemove,Cancel,Leak};
// release: our one reference to the spawner may be let go afterwards (false: the entity may still be referenced; both leak).
inline Teardown teardownPlan(bool realized,bool alive,bool loaded,bool canRemove,bool* release){
    bool dummy=true;bool& r=release?*release:dummy;
    r=true;
    if(realized){
        if(!alive)return Teardown::Nothing;
        if(!canRemove){r=false;return Teardown::Leak;}
        return Teardown::RemoveEntity;
    }
    if(loaded){
        if(!canRemove){r=false;return Teardown::Leak;}
        return Teardown::RealizeAndRemove;
    }
    return Teardown::Cancel;
}
// The game's side, one function each (all on the game thread). A token stands for a spawn in progress (the spawner); the
// entity exists once poll says Ready.
struct Api {
    std::function<uint64_t(const char* path,const uint8_t* guid16,const puppet::Transform& at)> begin;   // 0: refused, nothing was started
    std::function<Poll(uint64_t token,uint64_t& entity)> poll;
    std::function<bool(uint64_t entity)> alive;                // still the entity we made
    std::function<void(uint64_t token,uint64_t entity)> end;   // removes the entity (or cancels the load) and lets the token go
    std::function<void()> forgetWorld;                         // discard identities without native calls
};
// Windows only: the pinned calls (refused when the bytes differ). `porter` gives this game's porter entity now (0: none),
// whose resource reference holds the streaming manager. `tag` starts the log rows ("HELD", "CHARACTER").
Api nativeApi(discovery::Sampler&,std::function<uint64_t()> porter,std::function<void(const std::string&)> log={},const char* tag="HELD");
}
