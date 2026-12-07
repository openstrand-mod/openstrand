#pragma once
// Several catcher bosses at once: a read-only census of the catcher manager and the catcher units, and the checks a
// second (third, fourth) fight must pass before the mod asks for it. Build 13300582 (RVAs, image base 0x140000000).
// Research and plan: research/multiple-bosses.md. Wired: the lab command `multiboss` (mod.cpp) prints the census and the lab's
// keyed-fight limit, `multiboss cap N` raises that limit for the lab's spawner lines (Cap, up to MaxFights), and the
// keyed spawner commands (spawners.h: catcherat/catcherfar ... K, catcherfar_drop K, the drop and give-back of kept data)
// and arenaunload ask the rules below before they write anything. Nothing here writes game memory.
//
// Catcher manager C = *(image+0x7bee060), every field read in the executable (research/multiple-bosses.md, "Binary"):
//   +0x88/+0x90  fight records (count, array; stride 0x110). A record: +0x0 weak entity (entity = value - 0x20),
//                +0x20 catcher actor id, +0x28 type, +0x30 territory, +0xf0 byte 0 = active, +0xf4 life percent,
//                +0x104 the fight's effect slot (0..3 into C+0xd0, -1 none).
//   +0x98        fights started (incremented by each request), +0x9c the newest fight's actor id,
//   +0xa0        1 while any record exists (cleared with C+0xc0 when the last record is removed),
//   +0xc0        the parameter resource of the FIRST fight of a run of fights (set only when C+0x88 was 0),
//   +0xd0        4 effect slots of 0x40 bytes, +0xd8/+0xe0 the free slot indices (count, array),
//   +0x308/+0x310 listed territories. A territory T: +0x70 unit resource R, +0x88 override parameter;
//   P(T) = T+0x88, else R+0x60. R+0x20 the unit's pool size (MaxInstanceCount), R+0x58 the catcher type.
// Actor manager M = *(image+0x7bbb8c0): units +0x440/+0x448; a unit: +0x30 first id, +0x40 pool, +0x48 actors,
// +0x80 resource; an actor is live while its byte +0x20 is set. Catcher unit vtable 0x3daf530.
// A catcher unit's entity slots: +0x250 count, +0x258 array (0x38 each: +0x0 actor id, +0x28 actor, +0x30 state 0 free,
// 1 entity asked, 2 made, 3 to hand over, 4 in use, 5 to give back), +0x260/+0x268 the free slot indices. Its init
// (vt[+0x48] 0x2a00260, called by 0x22facd0 when the unit is made) sizes them from R+0x24 (MaxEntityCount); its update
// (vt[+0x90] 0x2a85f30) gives a free slot to the nearest live actor without an entity (one at a time) and, with every
// slot in use, takes the slot of the farthest realized actor for a nearer one. An actor without a slot has no entity:
// its fight record's entity stays 0 and it never acts (live mb4: two titans, R+0x24 1).
// The titan path: *(image+0x7befe48) holds path+0x90 of the DSCatcherTitanPath (vtable 0x3db4d88) that last ran its
// MsgInit (0x2ae6ee0 -> 0x2aba090); Route nodes +0x70 count, +0x78 array, each node's world place at +0x20 (3 doubles,
// read as they are by 0x2aabc90 and 0x2aacb70). The titan's AI facts has_path, player_position_on_path and
// to_player_on_path_distance (MsgUpdateAIFact 0x2a67990) come from it.
// The titan's controller (game_offsets.md, "How a titan picks where to go"): DSCatcherTitanComponent (type 0x4c02a30,
// vtable 0x3dae7a0, made by 0x29f2db0) on the fight's entity (entity+0x90 count, +0x98 components; component+0x48 the
// entity). C+0xe0 the porter's place it follows (3 doubles; set at MsgEntityInit 0x2a3f335 from 0x283ec70()+0x270 and
// each update by 0x2a86550), C+0x22c its distance to it, C+0x214 flags (bit 3: no move, set by the update 0x2a5d4f2
// while the tar level is at NoMovePumpTarLevel or an animation tag holds it), C+0x250 the animation variables (+0x8
// index table, +0x40 graph whose +0x58 variables are 0x30 apart with the value at +0x20; index [0] the move flag the
// move action sets), C+0xdb8 the DSCatcherTitanParameter (+0x40 DefaultStartMoveDistance, +0x44 DefaultEndMoveDistance,
// +0x48 NoMovePumpTarLevel). The entity's place: entity+0xc8. The move action (0x2a4ad40) steers to the point up to 30 m
// along the titan path from the titan's nearest path point towards the porter's (0x2aac560), starts only while the
// porter is farther than the start distance and his nearest path point is more than 15 m from the titan, and stops
// within the end distance of the porter or 15 m of that point.
#include "bt_layout.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::multiboss {
// The game's names, kept here for the code of other modules that still reads them as multiboss:: (spawners, bossapi,
// runtime.h and their tests); defined from the layout headers.
constexpr uint64_t CatcherSlot=game::DSCatcherManager::Slot,ActorSlot=game::GameActorManager::Slot,
    CatcherUnitClass=game::DSCatcherGameActorUnit::Vtable;
constexpr uint64_t Records=game::DSCatcherManager::RecordCount,RecordArray=game::DSCatcherManager::Records,Running=game::DSCatcherManager::Running;
constexpr uint64_t RecordSize=game::CatcherRecord::Stride,RecordEntity=game::CatcherRecord::Entity,RecordId=game::CatcherRecord::Id,
    RecordType=game::CatcherRecord::Type,RecordTerritory=game::CatcherRecord::Territory,RecordEnded=game::CatcherRecord::Ended,
    RecordPercent=game::CatcherRecord::Percent,RecordSlot=game::CatcherRecord::Slot;
constexpr uint64_t Units=game::GameActorManager::UnitCount,UnitArray=game::GameActorManager::Units,UnitPool=game::GameActorUnit::ActorCount,
    UnitActors=game::GameActorUnit::Actors,UnitResource=game::GameActorUnit::Resource,ActorLive=game::GameActor::Live,
    ResourceType=game::BtUnitResource::CatcherType;
constexpr uint64_t TitanComponentClass=game::DSCatcherTitanComponent::Vtable,EntityComponents=game::Entity::ComponentCount,
    EntityComponentArray=game::Entity::Components,ComponentEntity=game::EntityComponent::Owner,EntityPlace=game::Entity::Position,
    TypeId=game::RTTI::TypeId,TypeRange=game::RTTI::TypeRange,IndividualHost=game::AIIndividualComponent::Ai;
constexpr uint32_t NoActor=game::GameActor::NoActor;
constexpr uint64_t Started=0x98,Newest=0x9c,Slots=0xd0,FreeSlots=0xd8,FreeSlotArray=0xe0;
constexpr uint64_t UnitSlots=0x250,UnitSlotArray=0x258,SlotSize=0x38,SlotState=0x30;
constexpr uint64_t TitanPathWeak=0x90,TitanPathNodes=0x70,TitanPathNodeArray=0x78,NodePlace=0x20;
constexpr uint32_t MaxPathNodes=256;
constexpr uint32_t EffectSlots=4,MaxRecords=256,MaxUnits=256,MaxPool=64,MaxTerritories=512;
enum Type:uint8_t {Octopus=0,Quad=1,Whale=2,Titan=3,Ghost=4,AnyType=8};
const char* typeName(unsigned);
struct Fight { uint64_t record=0,entity=0,territory=0,parameter=0; uint32_t id=game::GameActor::NoActor; unsigned type=255; bool active=false;
    int32_t slot=-1; std::optional<float> percent; };
struct Unit { uint64_t unit=0,resource=0; unsigned type=255; uint32_t pool=0,live=0,resourcePool=0;
    int32_t slots=-1;uint32_t slotsUsed=0,resourceEntities=0; };   // entity slots (unit+0x250; -1 unreadable), those not free, R+0x24
// The titan path the AI reads now (path 0: none registered), its node count and first and last node places.
struct TitanPath { uint64_t path=0; uint32_t nodes=0; std::array<double,3> first{},last{}; bool known=false;
    std::vector<std::array<double,3>> places; };   // every node's place when known
using Place=std::array<double,3>;
constexpr uint64_t TitanTarget=0xe0,TitanFlags=0x214,TitanTargetDistance=0x22c,TitanVariables=0x250,TitanParameterSlot=0xdb8,
    VariableIndices=0x8,VariableGraph=0x40,GraphValues=0x58,ValueSize=0x30,ValueAt=0x20,
    StartMoveDistance=0x40,EndMoveDistance=0x44,NoMovePumpTarLevel=0x48;
constexpr uint32_t TitanNoMove=1u<<3,MaxComponents=512,MaxVariable=4096;
constexpr double TitanNearPath=15,TitanSteerAhead=30;   // 225 at 0x3d84d20 (squared); 30 at 0x3b88e88 (0x2aac560)
// The titan's move helper (game_offsets.md, "Each titan's own path: path=hold"): DSCatcherTitanComponent's MsgEntityInit
// (0x2a3be60) makes it (0xb0 bytes, vtable 0x3db1c50) and appends it to the entity's AI agent: 0x34f0040 finds the
// entity's component of type AIIndividualComponent (type object 0x4e096b0) or of a type derived from it, as the game's
// lookup by type 0x22b2a60 does: the entity's component ids (u16, sorted) at entity+0xa8 (count entity+0xa0), the
// components at entity+0x98 in the same order, the first id in [type id, type id + range] (the type object's u16 +0x0
// and +0x2, given at start-up). Live: the titan's is a derived class (not vtable 0x3dc9c10). That component holds at
// +0x50 an object whose +0x3c50 is the agent (0x30 bytes, vtable 0x3dc37f8, made by 0x2e616a0), its helpers +0x18
// (count) / +0x20 (array). The helper: +0x8
// the entity (the move action reads its place +0xc8 and rotation +0xe0), +0x80 its own weak reference to a titan path
// (target = path+0x90; copied from the global slot by its init 0x2a0e010; the move action's start 0x2a47850 and update
// 0x2a4ad40 read only this one), +0x98 the place it follows (component+0xe0, set by the notify 0x3dee0fdc).
constexpr uint64_t AIIndividualType=0x4e096b0,EntityComponentIdCount=0xa0,EntityComponentIds=0xa8,
    HostAgent=0x3c50,AgentClass=0x3dc37f8,AgentHelpers=0x18,AgentHelperArray=0x20,
    MoveHelperClass=0x3db1c50,HelperEntity=0x8,HelperPath=0x80,HelperFollows=0x98;
constexpr uint32_t MaxHelpers=64;
// The entity's titan move helper and the route its path reference names (path 0: none); helper 0 with why when none
// or more than one is found (why lists the entity's component vtables when it has no AI individual component).
struct MoveHelper { uint64_t helper=0,path=0; std::string why; };
MoveHelper moveHelper(const discovery::Sampler&,uint64_t entity);
// A route's node places as the path readers take them (count +0x70, array +0x78, each node's place +0x20), no class
// check (a mod-owned path has none); empty when unreadable.
std::vector<Place> routePlaces(const discovery::Sampler&,uint64_t path);
// A titan fight's controller now: what it follows, its flags and distances (known: the component was found once), and
// its move helper with the path that helper names (own: not the global slot's path; ownPlaces its nodes).
struct TitanMind { uint64_t entity=0,component=0,parameter=0; bool known=false; Place place{},target{}; float distance=0; uint32_t flags=0;
    std::optional<float> startMove,endMove; std::optional<bool> moving;
    uint64_t helper=0,helperPath=0; bool own=false; std::vector<Place> helperPlaces; std::string helperWhy; };
TitanMind titanMind(const discovery::Sampler&,uint64_t entity);
// The path as the move action reads it: a place's nearest point (t: segment index + fraction, as 0x2aabc90), and the point
// up to `metres` along the path from t `from` towards t `to` (0x2aab2b0).
struct OnPath { double t=0; Place at{}; };
OnPath nearest(const std::vector<Place>& path,const Place&);
Place along(const std::vector<Place>& path,double from,double to,double metres);
// One line on what that controller would do with this path: "walks to X (the porter's nearest path point P, D m from
// it)" or why it stays. With its move helper found, the path that helper names is the one taken (the move action reads
// no other); without it, the global titan path.
std::string titanVerdict(const TitanMind&,const TitanPath&);
struct Census {
    bool known=false;                 // the manager and every record were readable
    uint64_t manager=0; uint32_t started=0,newest=game::GameActor::NoActor,running=0; uint64_t firstParameter=0;
    int32_t firstOwner=-1;            // the active fight whose territory names C+0xc0; -1: none does (stale or 0)
    uint32_t freeSlots=0; std::vector<Fight> fights; std::vector<Unit> units; uint32_t territories=0; TitanPath titanPath;
    std::vector<TitanMind> titans;    // each active titan fight's controller (its entity known)
    uint32_t oddUnits=0;              // catcher units left out of `units`: no resource, or a pool not readable or over MaxPool
    size_t active() const;
};
Census read(const discovery::Sampler&);
// The next fight the mod would ask for: its type and the territory it would borrow (0: not chosen yet).
struct Ask { unsigned type=AnyType; uint64_t territory=0; };
// Empty when the census allows one more fight of that kind now; otherwise the first rule it breaks (the design's
// safety rules, research/multiple-bosses.md "Rules"). `held` names the territories whose data the mod holds.
// `limit` is clamped to MaxFights.
std::string refusal(const Census&,const Ask&,const std::vector<uint64_t>& held,size_t limit=EffectSlots);
std::string text(const Census&);
// The most keyed fights a lab command or the boss API may ask for (`multiboss cap N`). The binary has no limit this
// low (game_offsets.md "More than four catcher fights", "How many catcher bosses at once"): the records are a growing
// array, the fifth and later fights go without an effect slot (-1, which every reader of record+0x104 checks), a unit's
// entity slots are an array sized from R+0x24, and a unit is refused only when its ids would pass 0x2000. 64 is the
// mod's bound: the pool the arena load writes (arenaload::PoolCeiling) and what the census is sized for.
constexpr uint32_t MaxFights=64;
// "multiboss STAMP" (puppet.cargo): the lab's read-only census. "multiboss cap N STAMP": the keyed-fight limit of the lab's
// spawner lines (value N, any number: Cap::ask checks it); "multiboss cap STAMP": back to the default.
struct Request { bool cap=false; std::optional<uint32_t> value; };
std::optional<Request> parse(const std::string& line,const std::string& stamp);
// The lab's keyed-fight limit (spawners Command::fights of its lines; the job runner keeps its own). EffectSlots until
// `multiboss cap N` with the lab gate, and again after `multiboss cap` or any world change (another porter entity).
struct Cap {
    uint32_t value=EffectSlots; uint64_t porter=0;
    bool world(uint64_t porter);                   // true when a world change put a raised limit back
    std::string ask(const Request&,bool lab);      // the MULTIBOSS line: what is set now, or why not
};
// P(T): the territory's override parameter (T+0x88), else its unit resource's (R+0x60); 0 when unreadable.
uint64_t parameterOf(const discovery::Sampler&,uint64_t territory);
// Rule 3 for a give-back: empty when the boss data whose parameter is `parameter` may go now. Refused while C+0xc0 names
// it (the manager clears C+0xc0 only once no record is left, 0x2a726c5; the rubble update reads it until then) or while
// the census is unreadable.
std::string firstData(const Census&,uint64_t parameter);
// Empty when no active fight record names the territory (a borrowed territory goes back to its centre only then).
std::string territoryBusy(const Census&,uint64_t territory);
}
