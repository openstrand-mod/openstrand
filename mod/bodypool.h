#pragma once
// A unit's pool of bodies, and the rule that keeps a human actor the mod makes (Higgs, Cliff, the WW1 machines) from
// being realized with a body another actor of the unit had before (build 13300582, game_offsets.md "A unit's pool of
// bodies").
//
// The game keeps every body a unit made in the unit's pool for the unit's life: an actor released or taken down to a
// lower detail level gives its body back (unit vt[+0x120] 0x22f8150 writes the body's actor id +0x314 = 0x1fffff), and
// the next actor of the unit that needs a body takes the first such body (unit vt[+0xc8] 0x22f79d0). That reuse moves
// the body first (0x235a010, which sends the body's components message 0x4b03960) and links it to the actor only
// afterwards (Higgs: his vt[+0x100] 0x2fc7bf0 writes +0x314). Higgs's body component handles that message at
// 0x2fd8990 by looking up the body's actor id and reading the actor's phase (+0x154) untested: the lookup of 0x1fffff
// is null, an access violation at 0x2fd8a6b (live sc4 2026-11-25, mx1 2026-11-26: a Higgs spawned 700 ms after a
// released one in the same unit). The story never releases and remakes a Higgs, so the game never takes that path.
// Cliff (mx2) faulted in the same situation at another site. A body still on the unit's pending list (+0x68) keeps the
// released actor's id until it is given back, and an id the mod hands out again then names the new actor.
//
// The rule: a new human actor goes into a unit only when every body of the unit's pool is linked to the live actor of
// the unit that holds it. A free body (actor id 0x1fffff, not pending) is destroyed through the unit's own vt[+0xd8]
// (0x22f8360: out of the pool, then out of the world, world vt[+0x20]; the unit's teardown vt[+0xf0] 0x22f7490 does
// the same for all), so the next actor gets a fresh body (the game's own first-body path). A pending or stale body
// (an actor id that does not name a live actor of the unit holding this body) is waited for: the spawn is "coming".
// The same sweep runs every tick for the units of mod-made human actors, so a body given back when one of them drops
// to a lower detail level is gone before he comes back up.
#include "gamelayout.h"
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::bodypool {
constexpr uint64_t UnitBodyCount=game::GameActorUnit::Bodies,UnitBodies=game::GameActorUnit::BodyArray,UnitPendingCount=0x60,UnitPending=0x68,EntryStride=0x18,HandleOffset=0x20;
constexpr uint64_t BodyActorId=game::Entity::ActorId,ActorBody=game::GameActor::EntityWeak,ActorLive=game::GameActor::Live,ActorUnit=game::GameActor::Unit;
constexpr uint64_t BodyDestroy=0x22f8360,UnitDestroySlot=0xd8;   // unit vt[+0xd8](unit, body)
constexpr uint32_t NoActor=game::GameActor::NoActor,MaxBodies=8192;
enum class Kind:uint8_t {Linked,Free,Pending,Stale};
const char* name(Kind);
struct Body {uint64_t entity=0,handle=0;uint32_t actor=NoActor;Kind kind=Kind::Free;};
struct Pool {bool read=false;std::string why;std::vector<Body> bodies;size_t count(Kind)const;};
using Find=std::function<uint64_t(uint32_t)>;               // the actor manager's lookup (0x22fa980): 0 when none
using Destroy=std::function<bool(uint64_t unit,uint64_t body)>;   // the unit's vt[+0xd8]
using Log=std::function<void(const std::string&)>;
// Every body of the unit's pool and what it is. find names the actor of an id.
Pool read(const discovery::Sampler&,uint64_t unit,const Find&);
enum class Room:uint8_t {Ready,Coming,Refused};
struct Clear {Room room=Room::Refused;size_t destroyed=0,waiting=0;std::string why;};
// Destroys every free body of the unit (verified: gone from the pool); Ready when then every body is linked, Coming
// while a body is pending or stale (asked again next tick), Refused when the pool is unreadable or a destroy did not
// hold. destroy may be empty while there is nothing to destroy.
Clear clear(const discovery::Sampler&,uint64_t unit,const Find&,const Destroy&,const Log&,const std::string& tag);
// One line: the pool's bodies by kind.
std::string text(const Pool&);
// The unit's vt[+0xd8], called only when it is the pinned 0x22f8360 (its first 16 bytes and the unit's vtable slot).
Destroy native(discovery::Sampler&);
// The actor manager's lookup (0x22fa980 on *(image+0x7bbb8c0), its first 16 bytes pinned); empty off Windows.
constexpr uint64_t ActorManagerSlot=game::GameActorManager::Slot,ActorById=game::GameActorManager::ActorById;
Find nativeFind(discovery::Sampler&);
bool pinned(const discovery::Sampler&,uint64_t unit);
const codepins::Table& destroyPin();   // the body destroy function, with the Xbox build's own bytes (same scan, the erase is out of line there)

// ---- The game's actor/locator bookkeeping, which an actor's release erases unchecked ----
// Live mx4 (2026-11-26): `despawn` of a Higgs crashed the game in his release (0x22fbd10 -> 0x22f8df0 -> his vt[+0xd0]
// 0x2fb9cd0 -> 0x2b974d0(*(image+0x7bf29b8), actor) -> 0x19f60a0, a memmove past a table's end). 0x2b974d0 looks the
// actor up in the set's +0x68 table (24-byte rows: hash +0, key +8 = ((id & 0x1fe000) << 19) | u32 actor+0xc, kind
// +0x10); for kind 6 it erases the actor's row of the +0x38 table (24-byte rows, key u32 +8 = u32 actor+0xc) and his
// locator's ObjectUUID (+0x8) from the +0x48 UUID set (32-byte rows: hash +0, UUID +8), and its OriginalUUID (+0x88)
// as well when that differs. None of those three erases tests the lookup: a missing key gives the index `capacity`
// (table +0xc) and the erase moves memory past the end (0x2b9759f, 0x2b97600). The registration is 0x2b91040.
// Hashes are CRC32C | 0x80000000 (an empty row has hash 0). So a mod-made actor is released only when every row its
// release erases is there; otherwise the release is refused (the actor stays owned and the log says why).
constexpr uint64_t LocatorSetSlot=0x7bf29b8,SetActors=0x68,SetSerials=0x38,SetUuids=0x48,TableCapacity=0xc;
constexpr uint64_t ActorId=game::GameActor::Id,ActorSerial=0xc,ActorLocator=game::GameActor::Locator,LocatorUuid=0x8,LocatorOriginalUuid=0x88;
constexpr uint32_t ActorRowSize=0x18,UuidRowSize=0x20,SetKindLocated=6,MaxRows=1u<<20;
// S+0x68 key computed by 0x2b914b0 and 0x2b974d0: kind bits only (low 13-bit pool slot masked off) with u32 actor+0xc.
constexpr uint64_t actorKey(uint32_t actorId,uint32_t serial){return (uint64_t(actorId&0x1fe000u)<<19)|serial;}
// Empty when releasing the actor erases only rows that are there; else why the release would corrupt the game.
std::string releasable(const discovery::Sampler&,uint64_t actor);
// Pre-spawn serial check (research/multi-higgs.md): 0x2b914b0 (kind 6) returns early without inserting into S+0x48 when
// u32 actor+0xc (setup+0) is already in S+0x38, and 0x2b974d0 aliases actors that share actorKey(id, serial) in S+0x68.
// Empty when serial is non-zero, S+0x38 and S+0x68 are readable, serial is absent from S+0x38, and actorKey(actorId,
// serial) is absent from S+0x68; otherwise why spawning with this serial is refused.
std::string serialAvailable(const discovery::Sampler&,uint32_t actorId,uint32_t serial);
struct Serial {uint32_t value=0;std::string why;};
// Picks a unique non-zero setup+0 serial absent from S+0x38 and S+0x68 for actorId, advancing counter. Refuses (value 0
// with why) when S or either table is unreadable or every attempt collides.
Serial allocateSerial(const discovery::Sampler&,uint32_t actorId,uint32_t salt,uint32_t& counter,uint32_t maxAttempts=64);
}
