#pragma once
#include "codepins.h"
// Direct MULE/Demens unit streaming and owned actor pools, build 13300582.
// See game_offsets.md "MULEs and Demens without a camp". No path or camp is borrowed.
#include "discovery.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::muleat {
using Uuid=std::array<uint8_t,16>;
using Vec3=std::array<double,3>;
using Log=std::function<void(const std::string&)>;
enum class Kind {Mule,Demens,Friendly};
enum class Verb {At,Census,Release,Drop};
// steal false: no cargo theft (research/enemy-options-research.md 2b): the batch's private unit resource takes MuleType 2,
// the Demens branch of their AI (GetMuleType 0x2aac870 reads the unit resource's +0x58), which has no theft; they keep
// their MULE body and weapons, and fight as Demens do.
struct Request {Kind kind=Kind::Mule;uint32_t count=1;Vec3 at{};int weapon=-1;bool steal=true;std::vector<Vec3> spots={};float yaw=0;};   // spots: each member's point (as many as count), else a ring of its own; yaw: which way they stand, degrees from +y to +x
constexpr uint32_t MuleTypeNoTheft=2;
struct Command {Verb verb=Verb::Census;Request request;};
std::optional<Command> parse(const std::string&,const std::string& stamp);
const char* location(Kind);Uuid key(Kind);uint32_t muleType(Kind);
// Jobs/Strandbox supply these world conditions; only the command wrapper requires lab=true.
struct Gate {bool thread=false,loaded=false,play=false,lab=false;uint64_t porter=0,manager=0;};
struct Setup {uint32_t name=0,pad=0;Vec3 at{};std::array<float,9> rotation{{1,0,0,0,1,0,0,0,1}};
    uint32_t pad2=0;uint64_t locator=0,extra=0,config=0,variation=0;float lifetime=-1;uint32_t pad3=0;};
static_assert(sizeof(Setup)==0x70&&offsetof(Setup,locator)==0x48);
struct Pin {uint64_t rva;std::array<uint8_t,16> bytes;};
const std::vector<Pin>& pins();
// Optional retained-state reset; separate pins so an unknown build keeps the previous spawn/release behaviour.
const std::vector<Pin>& keptPins();
// The same pins as codepins pins with the Xbox build's own bytes (the native adapter's functions; the retained-state reset of a build).
const codepins::Table& pinTable();
const codepins::Table& keptTable(const std::string& build);
constexpr uint64_t KeptMap=0x7b8,KeptRecords=0x7d0,KeptCount=0x7c8,KeptStride=0x98;
constexpr uint64_t DeadTimerSlot=0x7bfd958;
// The weapon system's slot pool (live big1 crash, 2026-11-24): DSWeaponSystem (*(image+0x7beb0f8)) holds 0x120 weapon
// slots of 0x530 bytes at +0x70; 0x2919f50 hands out the first whose id byte (+0x12) is 0x5d and returns null when none
// is free, and the MULE weapon component takes two at body creation (0x2bb43b9, vt[+0x58] = 2) and uses them untested
// (0x2bafaf1, 0x2badeff). So every MULE body needs 2 free slots, a hard pool of 288 shared by every armed body.
constexpr uint64_t WeaponSlots=0x70,WeaponSlotStride=0x530,WeaponSlotId=0x12,SlotAllocator=0x2919f50;
constexpr uint32_t WeaponSlotCount=0x120,SlotsPerBody=2,SlotReserve=24,BodyStep=2;
constexpr uint8_t WeaponSlotFree=0x5d;
// The MULE manager's actor pool (live ov3 crash, 2026-11-25): *(image+0x7bf09d8) keeps two bitmap pools of 0x40-byte
// entries made at its construction (0x2aedc8b: 160 at +0x118/+0x120, 0x2aedca3: 256 at +0x148/+0x150; a pool: words
// +0, bitmap +0x10, count +0x18, owners +0x20). Every MULE-family actor's setup takes an entry of the 256 (0x2afb930 ->
// 0x2aeae90, at 0x2aae494) and keeps it at actor+0x358 (null when none is free); the body's setup writes through it
// untested (0x2adce98..0x2adcead). The 160 (actor+0x350, kinds 0..2 only) is tested by its users. So live MULE-family
// actors (camps, soldiers and the mod's together) are bounded by 256: muleat and the registry's soldiers ask for room.
constexpr uint64_t ActorPool=0x150,SmallPool=0x120;
constexpr uint32_t ActorPoolReserve=8;
struct PoolRoom {int64_t free=-1,count=0;};
// The 256-entry pool (ActorPool) or the 160 (SmallPool): free entries and its size; free -1 when unreadable.
PoolRoom poolRoom(const discovery::Sampler&,uint64_t pool=ActorPool);
// The game's object registry *(image+0x7bfd940): an inline array of 3000 pointers (A+0 .. A+0x5dc0) that the pools of
// fixed-size AI objects register their entries in at start-up (0x2f27650 for the 256: `A[count++] = entry`, no bound
// check; ~22 such pools). Growing the 256 adds entries there, so its headroom is the bound of any such growth.
constexpr uint64_t ObjectRegistrySlot=0x7bfd940,RegistryCount=0x5dc0;constexpr uint32_t RegistryCapacity=0x5dc0/8;
struct RegistryRoom {int64_t used=-1;uint32_t capacity=RegistryCapacity;};
RegistryRoom registryRoom(const discovery::Sampler&);
// MULE-family actors that can still be made: the 256's free entries less ActorPoolReserve (the camps' own).
int64_t actorsThatFit(const discovery::Sampler&);
// Free slots now, or -1 when the system or the pinned allocator loop cannot be read.
int64_t freeWeaponSlots(const discovery::Sampler&);
// One shared body budget per game tick for every paced pool (muleat's, the registry's soldiers): slotRound() reads the
// free slots once and grants (free - SlotReserve) / SlotsPerBody new bodies to the pools paced after it, in turn. A pool
// paced without a round reads the slots itself (tests, single callers).
void slotRound(const discovery::Sampler&);
void slotRoundEnd();
// The overflow pool (weaponslots.h) is installed: bodies are no longer bounded by the 288 (still BodyStep per pool per
// call); requests are not refused for a full array.
void setOverflow(bool);
bool overflow();
// Paces one MULE-family pool (MULEs, Demens, friendly MULEs, soldiers: DSMuleGameActor bodies, gated by R+0x24 at
// 0x2ab4f61): R+0x24 becomes the actors with a body plus at most BodyStep, within the budget. Returns the cap written.
uint32_t paceUnit(const discovery::Sampler&,uint64_t resource,const std::vector<uint64_t>& actors,
                  const std::function<void(uint64_t,const void*,size_t)>& poke,uint32_t lastCap,bool& held,const Log&);
// Bodies of an unpaced armed kind (Higgs, Cliff) that fit now: free slots less the reserve, SlotsPerBody each.
uint32_t bodiesThatFit(const discovery::Sampler&);
struct Api {
    std::function<uint64_t(Kind)> open;
    std::function<void(uint64_t,uint8_t)> request;
    std::function<void(uint64_t)> unlink,list,unlist,destroy;
    std::function<uint64_t(uint64_t)> bodyOpen;
    std::function<uint64_t(uint64_t,uint32_t,uint64_t)> clone;
    std::function<uint64_t(const Vec3&)> locator;
    std::function<uint32_t(uint64_t,const Setup&)> insert;
    std::function<uint64_t(uint32_t)> find;
    std::function<bool(uint32_t)> release;
    std::function<void(uint64_t,uint32_t)> eraseKept; // native 12-byte map erase (map, bucket index)
    std::function<void(uint64_t,uint64_t)> releaseKeptTimer; // native timer removal (system, handle field)
    std::function<void(uint64_t,const void*,size_t)> poke;
    // The ground under a place (groundz.h; the hint: the height asked): each MULE is set on the ground under its own
    // point of the ring; empty or no hit: the asked height.
    std::function<std::optional<double>(double x,double y,double hint)> ground;
};
// Only the generated name and matching saved GameActorID may be removed. Unknown layout/code: log and leave it.
bool forgetKept(const discovery::Sampler&,uint32_t name,uint32_t id,const Api&,const Log&);
struct Stream {uint64_t ref=0,bodyRef=0;};
struct Owned {uint32_t id=0;uint64_t actor=0,locator=0;Uuid locatorKey{};};
// cap: the private resource's MaxEntityCount (R+0x24) as muleat last set it (bodies allowed at once).
struct Batch {Request request;uint64_t resource=0,unit=0;Uuid uuid{};bool listed=false;std::vector<Owned> actors;uint32_t cap=0;bool held=false;};
// A caller owns one State per job/editor group; release/drop affect only that State.
// At a load, actor ledgers are forgotten before any later operation. Held references are retained for a verified drop.
// parked: friendly pools muleat_drop leaves listed (empty of live actors) until the world changes: a game object keeps a
// raw pointer to a friendly MULE actor after its release (live sk5, 2026-11-24: a worker in 0x2b25980 called through
// object+0x750 into the freed pool after the drop). Forgotten without a call at a world change.
struct State {uint64_t porter=0,manager=0;std::array<Stream,3> streams{};std::vector<Batch> batches,parked;
    std::vector<Batch> retired;bool pending=false;Request wanted;uint32_t completed=0;std::string failure;};
// Typed API: spawn accepts requests asynchronously (tick finishes a stream); no lab gate.
bool spawn(const discovery::Sampler&,const Request&,const Gate&,const Api&,State&,const Log&);
void tick(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
bool release(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
bool drop(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
void census(const discovery::Sampler&,const State&,const Log&);
void command(const discovery::Sampler&,const Command&,const Gate&,const Api&,State&,const Log&);
Api native(discovery::Sampler&);
}
