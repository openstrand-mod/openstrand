#pragma once
// Several catcher bosses at once: a read-only census of the catcher manager and the catcher units, and the checks a
// second (third, fourth) fight must pass before the mod asks for it. Build 13300582 (RVAs, image base 0x140000000).
// Research and plan: research/multiple-bosses.md. Wired: the lab command `multiboss` (mod.cpp) prints the census, and the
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
#include "discovery.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::multiboss {
constexpr uint64_t CatcherSlot=0x7bee060,ActorSlot=0x7bbb8c0,CatcherUnitClass=0x3daf530;
constexpr uint64_t Records=0x88,RecordArray=0x90,Started=0x98,Newest=0x9c,Running=0xa0,FirstParameter=0xc0,
    Slots=0xd0,FreeSlots=0xd8,FreeSlotArray=0xe0,Territories=0x308,TerritoryArray=0x310;
constexpr uint64_t RecordSize=0x110,RecordEntity=0x0,RecordId=0x20,RecordType=0x28,RecordTerritory=0x30,RecordEnded=0xf0,
    RecordPercent=0xf4,RecordSlot=0x104;
constexpr uint64_t TerritoryResource=0x70,TerritoryParameter=0x88,ResourcePool=0x20,ResourceType=0x58,ResourceParameter=0x60;
constexpr uint64_t Units=0x440,UnitArray=0x448,UnitFirst=0x30,UnitPool=0x40,UnitActors=0x48,UnitResource=0x80,ActorLive=0x20;
constexpr uint32_t EffectSlots=4,MaxRecords=64,MaxUnits=256,MaxPool=64,MaxTerritories=512,NoActor=0x1fffff;
enum Type:uint8_t {Octopus=0,Quad=1,Whale=2,Titan=3,Ghost=4,AnyType=8};
const char* typeName(unsigned);
struct Fight { uint64_t record=0,entity=0,territory=0,parameter=0; uint32_t id=NoActor; unsigned type=255; bool active=false;
    int32_t slot=-1; std::optional<float> percent; };
struct Unit { uint64_t unit=0,resource=0; unsigned type=255; uint32_t pool=0,live=0,resourcePool=0; };
struct Census {
    bool known=false;                 // the manager and every record were readable
    uint64_t manager=0; uint32_t started=0,newest=NoActor,running=0; uint64_t firstParameter=0;
    int32_t firstOwner=-1;            // the active fight whose territory names C+0xc0; -1: none does (stale or 0)
    uint32_t freeSlots=0; std::vector<Fight> fights; std::vector<Unit> units; uint32_t territories=0;
    size_t active() const;
};
Census read(const discovery::Sampler&);
// The next fight the mod would ask for: its type and the territory it would borrow (0: not chosen yet).
struct Ask { unsigned type=AnyType; uint64_t territory=0; };
// Empty when the census allows one more fight of that kind now; otherwise the first rule it breaks (the design's
// safety rules, research/multiple-bosses.md "Rules"). `held` names the territories whose data the mod holds.
std::string refusal(const Census&,const Ask&,const std::vector<uint64_t>& held,size_t limit=EffectSlots);
std::string text(const Census&);
// "multiboss STAMP" (puppet.cargo): the lab's read-only census command.
bool parse(const std::string& line,const std::string& stamp);
// P(T): the territory's override parameter (T+0x88), else its unit resource's (R+0x60); 0 when unreadable.
uint64_t parameterOf(const discovery::Sampler&,uint64_t territory);
// Rule 3 for a give-back: empty when the boss data whose parameter is `parameter` may go now. Refused while C+0xc0 names
// it (the manager clears C+0xc0 only once no record is left, 0x2a726c5; the rubble update reads it until then) or while
// the census is unreadable.
std::string firstData(const Census&,uint64_t parameter);
// Empty when no active fight record names the territory (a borrowed territory goes back to its centre only then).
std::string territoryBusy(const Census&,uint64_t territory);
}
