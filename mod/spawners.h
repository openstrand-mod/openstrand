#pragma once
// Open-world spawners, lab commands only (puppet.cargo; research/open-world-spawners.md, game_offsets.md "Open-world
// spawners"). UNVERIFIED live: every call below was read in the pinned executable and none has run in a game yet.
//
//   catcherat X Y Z [type]       a BT catcher fight at a point, with the game's own fight request 0x29fafb0(C, &at,
//                                type, 0, source 1), the call catcher command 0 makes at the porter. Guards first, in
//                                the game's order: a fight already runs (0x2a15050), the point is in a cleared sphere
//                                (0x2a158e0). Refused outside every territory whose catcher unit is loaded.
//   catcherat_move X Y Z [type]  the same outside a territory: a loaded territory's centre is moved to the point for the
//                                call and put back right after it (variant A of the research), whatever the call returned.
//                                The game's own territory check (0x2a15c00) must pass at the point: catcher spawn points
//                                (BT-area world data) within the territory's point range. Refused otherwise (live st2:
//                                350 m outside the BT area by 668,252 the game picked nothing).
//   catcherat_end 1|4|0|101|104  the catcher command 1 (send it back: cleared sphere) or 4 (force off, untested); 0
//                                reads only. Logs the fight records and cleared spheres before and after. 101 / 104: the
//                                same, then for KeepClearMs every cleared sphere that was not there before is taken out
//                                of the list again (a trap must not leave one in the save; live st1: command 1 wrote one
//                                at the territory's centre a few seconds after the call).
//   mulereinforce N [X Y Z]      N new MULEs from the game's reinforcement request 0x2b2dce0 on the nearest loaded
//                                patrol path, no camp, with a valid id list (the game writes to it unchecked); then,
//                                with X Y Z, each moved there with the MULE actor's own teleport.
//   mulerelease [0|1]            the MULEs made here: 0 releases each (0x22fbd10) and removes it from the reinforcement
//                                lists and the id->route map as the game's expiry does; 1 lets the game's expiry do it
//                                (their lifetime set to a tick).
// Job actions (docs/jobs-design.md) route to these: boss_trap with boss catcher -> catcherat (catcherat_move when the
// place is in no loaded territory), its cleanup -> catcherat_end 1; spawn_mules / a MULE trap -> mulereinforce N X Y Z,
// cleanup -> mulerelease. As built (jobaction.h): a catcher boss trap -> catcherat only (the refusal is the trap's
// message), cleanup catcherat_end 101; mule_trap -> mulereinforce N X Y Z, cleanup mulerelease 0. Whale, titan, Higgs and Cliff have no open-world spawner (refused by the game's own pick).
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::spawners {
using Vec3=std::array<double,3>;
using Log=std::function<void(const std::string&)>;
using Poke=std::function<void(uint64_t at,const void* from,size_t n)>;

// The command names, for the debug menu and the job runner.
constexpr const char* CatcherAt="catcherat";            // boss trap (catcher), inside a loaded BT territory
constexpr const char* CatcherAtMove="catcherat_move";   // boss trap (catcher), anywhere
constexpr const char* CatcherAtEnd="catcherat_end";     // boss trap cleanup
constexpr const char* MuleReinforce="mulereinforce";    // MULE trap
constexpr const char* MuleRelease="mulerelease";        // MULE trap cleanup

// Build 13300582 (RVAs).
constexpr uint64_t CatcherManagerSlot=0x7bee060,ActorManagerSlot=0x7bbb8c0;
constexpr uint64_t FightRequest=0x29fafb0,FightRunning=0x2a15050,InClearedSphere=0x2a158e0,CatcherCommand=0x2a928c0;
constexpr uint64_t ActorById=0x22fa980,KindOf=0x19f4770,CatcherKind=0x4c00660;
constexpr uint64_t Reinforce=0x2b2dce0,ActorRelease=0x22fbd10,GameFree=0x19d5870,MapErase=0x1982ef0;
constexpr uint64_t RegistrySlot=0x578c120,RegistryQuery=0x1a8fab0,PatrolPathType=0x4c1aa30;
// The reinforcement lists: arrays of {i32 count, i32 capacity, data} (ids u32, identifier hashes u32, lifetimes f32,
// in step) and two maps keyed by id ({entries, i32 count at +8, i32 capacity at +0xc}; entry: u32 hash, u32 id, ...).
constexpr uint64_t ReinforceIds=0x7bf0fe0,ReinforceHashes=0x7bf0ff0,ReinforceLifetimes=0x7bf1050,ReinforceCamps=0x7bf1060,ReinforceRoutes=0x7bf1080;
constexpr uint64_t CampEntry=12,RouteEntry=24;
// The catcher manager C: territories (count +0x308, array +0x310), fight records (+0x88/+0x90, stride 0x110, active
// while +0xf0 is 0), cleared spheres (+0xa8/+0xb0: x, y, radius, seconds left), the territory the last request picked (+0x328).
constexpr uint64_t TerritoryCount=0x308,TerritoryArray=0x310,TerritoryUuid=0x8,TerritoryCentre=0x20,TerritoryRadius=0x80,TerritoryResource=0x70;
// A territory's parameters: its own (T+0x88) or its resource's (+0x60); the range for catcher spawn points at +0x20.
constexpr uint64_t TerritoryParam=0x88,ResourceParam=0x60,ParamRange=0x20,TerritoryCheck=0x2a15c00;
constexpr uint64_t RecordCount=0x88,RecordArray=0x90,RecordSize=0x110,RecordInactive=0xf0,ClearedCount=0xa8,ClearedArray=0xb0,PickedTerritory=0x328;
// The actor manager M: units (+0x440/+0x448); a unit: first index +0x30, pool +0x40, actors +0x48, resource +0x80,
// reinforcements made +0x250; its resource: default unit byte +0x30, OriginalUUID +0x40, catcher type +0x58,
// ReinforceMaxCount +0x78 (negative: no limit). An actor: live byte +0x20, position +0x28 (3 f64).
constexpr uint64_t Units=0x440,UnitArray=0x448,UnitFirst=0x30,UnitPool=0x40,UnitActors=0x48,UnitResource=0x80,UnitReinforced=0x250;
constexpr uint64_t ResourceDefault=0x30,ResourceUuid=0x40,ResourceCatcherType=0x58,ResourceReinforceMax=0x78,ActorLive=0x20,ActorPosition=0x28;
constexpr uint64_t MuleUnitVtable=0x3db71b8;
// A patrol path: nodes +0x80 (count) / +0x88 (array of node pointers); a node's position +0x20.
constexpr uint64_t PathNodes=0x80,PathNodeArray=0x88,NodePosition=0x20;
constexpr uint8_t AnyType=8;
constexpr uint32_t NoActor=0x1fffff,MaxMules=8,MaxUnits=256,MaxPool=8192,MaxTerritories=512;
constexpr double MaxCoordinate=100000,RingMetres=2.5;
constexpr float ExpireSeconds=0.05f,TimerLow=5.f,TimerHigh=10.f;
constexpr uint32_t NoSphere=100;           // catcherat_end 100 + command: the cleared spheres the end adds are taken out
constexpr uint64_t KeepClearMs=60000;      // how long after such an end new cleared spheres are taken out
const char* typeName(int type);    // 0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost, 8 any

// ---- Commands ----
enum class Verb:uint8_t {CatcherAt,CatcherAtMove,CatcherAtEnd,MuleReinforce,MuleRelease};
struct Command {
    Verb verb=Verb::CatcherAt;
    Vec3 at{};bool hasAt=false;   // catcherat*, mulereinforce with X Y Z
    uint8_t type=AnyType;          // catcherat*
    uint32_t count=0;              // mulereinforce N
    uint32_t mode=0;               // catcherat_end 0|1|4|101|104, mulerelease 0|1
};
// "VERB ARGS.. STAMP" as the lab command files carry it; nothing when the verb is not one of these or a value is out
// of range (N 1..MaxMules, type 0..4 or 8, catcherat_end 0|1|4, mulerelease 0|1, coordinates finite and within
// MaxCoordinate). The values are refused here, before anything reads the game.
std::optional<Command> parse(const std::string& text,const std::string& stamp);

// When the commands may run: the lab's command files (puppet_probe), on the game thread, in the world, not in a game
// event, not riding a vehicle. Empty when they may.
struct Gate { bool puppetProbe=false,gameThread=false,inWorld=false,inEvent=false,riding=false; };
std::string gate(const Gate&);

// ---- Reads (the sampler's guarded reads) ----
struct Unit { uint64_t address=0,vtable=0,resource=0;   // vtable: its RVA
    uint32_t index=0,first=0,pool=0,live=0; std::array<uint8_t,16> uuid{}; bool isDefault=false; int32_t reinforceMax=-1,reinforced=0; };
std::vector<Unit> readUnits(const discovery::Sampler&,uint64_t base);
struct Territory { uint64_t address=0,resource=0; std::array<uint8_t,16> uuid{}; Vec3 centre{}; float radius=0,pointRange=0; int type=-1; bool unitLoaded=false; uint32_t unitFree=0; };
std::vector<Territory> readTerritories(const discovery::Sampler&,uint64_t base,const std::vector<Unit>&);
struct Fight { uint64_t manager=0,picked=0; uint32_t records=0,active=0; std::vector<std::array<float,4>> cleared; };
Fight readFight(const discovery::Sampler&,uint64_t base);
// The actor an id names ((unit index << 13) | index), read from the unit's pool; 0 when it is not a live actor.
uint64_t actorOf(const discovery::Sampler&,uint64_t base,uint32_t id);
std::string uuidText(const std::array<uint8_t,16>&);

// ---- Catcher fights ----
// The territory the game's pick would take for a fight at `at` (0x2a0b790, as far as the mod reads it): the nearest
// whose sphere holds the point, of the type asked (8: any), whose catcher unit is loaded with a free actor.
const Territory* containing(const std::vector<Territory>&,const Vec3& at,uint8_t type);
// The territory catcherat_move moves: the nearest to the point whose unit is loaded with a free actor, of the type
// asked (8: an octopus or a quad territory; whale and titan only by name).
const Territory* movable(const std::vector<Territory>&,const Vec3& at,uint8_t type);
struct CatcherApi {
    std::function<bool()> running;                          // 0x2a15050(C)
    std::function<bool(const Vec3&)> cleared;               // 0x2a158e0(C, &position)
    std::function<bool(uint64_t)> usable;                   // 0x2a15c00(C, territory): the pick's own check (spawn points, craters, streamed)
    std::function<uint32_t(const Vec3&,uint8_t)> request;   // 0x29fafb0(C, &transform (identity rotation), type, 0, 1)
    std::function<void(uint32_t)> mark;                     // what catcher command 0 does after its request
    std::function<void(uint8_t)> command;                   // 0x2a928c0(command)
    Poke poke;                                              // the territory centre, moved and put back
};
struct CatcherResult {
    std::string refused;              // empty when the request was made
    uint32_t id=NoActor;
    uint64_t territory=0,picked=0;    // the territory chosen here / the one the game's request picked (C+0x328)
    bool moved=false,restored=false;
    Vec3 original{};                  // the moved territory's own centre
};
// catcherat and catcherat_move. Every step is logged.
CatcherResult catcherAt(const discovery::Sampler&,uint64_t base,const Command&,const CatcherApi&,const Log&);
// catcherat_end: the command (1, 4; 0 none) between two reads of the fight; `last` = the last catcherat's point and
// the moved territory's own centre, for the distance of a new cleared sphere to each.
void catcherEnd(const discovery::Sampler&,uint64_t base,const Command&,const CatcherApi&,const CatcherResult* last,const Vec3* lastAt,const Log&);

// A cleared sphere is 4 floats {x, y, radius, seconds left}: the fight record's territory centre, the territory's
// encounter radius and 300 s counting down (0x2a1c526; live st1: 717.3, 252.4, 230, 286 -> 52). The spheres whose place
// and radius are not in `before` are taken out of the catcher manager's list (C+0xa8 count, C+0xb0 data); the others
// keep their order. The number taken out.
using Sphere=std::array<float,4>;
std::vector<Sphere> clearedSpheres(const discovery::Sampler&,uint64_t base);
size_t removeNewSpheres(const discovery::Sampler&,uint64_t base,const std::vector<Sphere>& before,const Poke&);

// ---- MULE reinforcements ----
// The game's id list (Array<u32>): the request appends to it without a check, so it is always a real one.
struct IdList { int32_t count=0,capacity=0; uint32_t* data=nullptr; };
using ReinforceFn=void(*)(uint64_t path,uint32_t count,bool flag,bool lifetime,float seconds,uint64_t unitResource,uint64_t config,uint64_t camp,
                          const char* identifier,uint64_t variation,float timerLow,float timerHigh,IdList* out);
using FreeFn=void(*)(void*);
// One request: n MULEs on `path`, no camp, no lifetime, the default unit; the ids it made (the list freed with the
// game's own free).
std::vector<uint32_t> request(ReinforceFn,FreeFn,uint64_t path,uint32_t n);
struct Path { uint64_t address=0; uint32_t nodes=0; Vec3 first{}; };
// The nearest path with nodes, by its first node; nothing when there is none.
std::optional<Path> nearestPath(const discovery::Sampler&,const std::vector<uint64_t>& paths,const Vec3& to);
// The default MULE unit (its resource is the default unit) and how many reinforcements it still takes now: its free
// actors, and its ReinforceMaxCount less those made (no limit when negative).
struct Room { const Unit* unit=nullptr; uint32_t free=0; std::string refused; };
Room room(const std::vector<Unit>&);
struct MuleApi {
    std::function<std::vector<uint64_t>()> paths;                 // the loaded DSPatrolPaths (the world registry)
    std::function<std::vector<uint32_t>(uint64_t,uint32_t)> reinforce;
    std::function<bool(uint64_t actor,const Vec3&)> move;          // the MULE actor's own teleport
    std::function<bool(uint32_t)> release;                         // 0x22fbd10(M, &id)
    std::function<void(uint64_t map,int32_t slot)> erase;          // 0x1982ef0(map, slot)
    Poke poke;                                                     // the reinforcement lists
};
// mulereinforce: the ids it made (empty when refused). `porter` is where to look for a path without X Y Z.
std::vector<uint32_t> muleReinforce(const discovery::Sampler&,uint64_t base,const Command&,const MuleApi&,const std::optional<Vec3>& porter,const Log&);
// Where an id lies in the reinforcement list, or -1.
int32_t listed(const discovery::Sampler&,uint64_t base,uint32_t id);
// The map slot of an id (the game's probe: hash = crc32c(0, id) | 0x80000000, linear from hash & (capacity - 1)), or -1.
uint32_t mapHash(uint32_t id);
int32_t mapSlot(const discovery::Sampler&,uint64_t map,uint64_t entrySize,uint32_t id);
// mulerelease: the ids still the game's after it (those not released).
std::vector<uint32_t> muleRelease(const discovery::Sampler&,uint64_t base,const Command&,const MuleApi&,const std::vector<uint32_t>& ids,const Log&);

// ---- Natives (Windows; they throw when the game's code differs from the pinned image, and elsewhere) ----
CatcherApi nativeCatcher(discovery::Sampler&);
MuleApi nativeMules(discovery::Sampler&);
}
