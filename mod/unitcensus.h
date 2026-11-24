#pragma once
// Read-only census of the actor units the world holds (lab command `unitcensus`): every unit of the actor manager with
// its class (by the game's reflected type and type-id range, so derived classes match their family), its resource,
// the file each came with (the streaming manager's loaded collections, by Location and UUID), pool, entity cap,
// reinforcement limit, live and realized actors, body data and MULE-family references; the catcher manager's fight
// records and territories; the gazer and MULE managers' counts. Nothing is written and no game code is called.
// Build 13300582; game_offsets.md, "Unit census"; research/spawn-atlas.md, probe 1.
#include "discovery.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::unitcensus {
using Uuid=std::array<uint8_t,16>;
// Globals (RVAs): actor manager, catcher manager, gazer manager, MULE manager, streaming manager, reinforcement ids.
constexpr uint64_t ActorSlot=0x7bbb8c0,CatcherSlot=0x7bee060,GazerSlot=0x7bebec0,MuleSlot=0x7bf09d8,StreamSlot=0x7ae90e0,
    HunterSlot=0x7becbd0,JellyfishSlot=0x7becbc0,ReinforceIds=0x7bf0fe0;
// Actor manager M: units count +0x440, array +0x448. A unit: first id +0x30, pool +0x40, actors +0x48, resource +0x80,
// +0x250 (MULE family: reinforcements made; catcher: entity slots, array +0x258). An actor: id +0x8, live byte +0x20,
// LOD +0x24 (2: has a body), MULE-family camp actor id +0x374.
constexpr uint64_t Units=0x440,UnitArray=0x448,UnitFirst=0x30,UnitPool=0x40,UnitActors=0x48,UnitResource=0x80,UnitExtra=0x250;
constexpr uint64_t ActorId=0x8,ActorLive=0x20,ActorLod=0x24,ActorCamp=0x374;
// A unit resource R: object UUID +0x8, MaxInstanceCount +0x20, MaxEntityCount +0x24, default unit +0x30, body stream
// (DefaultSpecificData) +0x38, OriginalUUID +0x40, type byte +0x58 (MuleType or EDSCatcherType); MULE family: config
// +0x60, unit config +0x68, low-LOD data +0x70, ReinforceMaxCount +0x78 (negative: none), variation +0x80; catcher:
// parameter +0x60.
constexpr uint64_t ResObjectUuid=0x8,ResPool=0x20,ResEntities=0x24,ResDefault=0x30,ResBody=0x38,ResUuid=0x40,ResType=0x58,
    ResConfig=0x60,ResUnitConfig=0x68,ResLowLod=0x70,ResReinforceMax=0x78,ResVariation=0x80;
// A reflected type object (descriptor): u16 type id +0x0 and its range +0x2 (given at start-up; 0xffff in the file),
// name +0x40. An object's type comes from its vtable[0], the getter `lea rax,[rip+descriptor]; ret`.
constexpr uint64_t TypeId=0x0,TypeRange=0x2,TypeName=0x40;
// The game's base class of every unit, and the family bases (unit type descriptors).
constexpr uint64_t GameActorUnitType=0x4af0d60;
enum class Family:uint8_t {Unknown,Catcher,Jellyfish,Gazer,Mule,MuleCamp,Higgs,Cliff,Amelie,Airplane,FixedGun,ShellLauncher,
    DeliveryBot,DeliveryPoint,Baggage,Cart,Truck,Motorbike,SpeedCar,Player};
struct FamilyType { Family family; const char* name; uint64_t type; };
const std::vector<FamilyType>& families();
const char* familyName(Family);
const char* muleTypeName(int);     // EDSMuleType 0..4
const char* catcherTypeName(int);  // EDSCatcherType 0..8
// Catcher manager C: records +0x88 count / +0x90 array (stride 0x110: entity +0x0, id +0x20, type +0x28, territory +0x30,
// ended +0xf0, percent +0xf4, effect slot +0x104), running +0xa0, cleared spheres +0xa8 count, first parameter +0xc0,
// territories +0x308 / +0x310. A territory: UUID +0x8, centre +0x20 (3 f64), resource +0x70, radius +0x80 (f32), scene
// record +0x1e0.
constexpr uint64_t Records=0x88,RecordArray=0x90,RecordSize=0x110,RecordEntity=0x0,RecordId=0x20,RecordType=0x28,RecordTerritory=0x30,
    RecordEnded=0xf0,RecordPercent=0xf4,RecordSlot=0x104,Running=0xa0,Cleared=0xa8,FirstParameter=0xc0,Territories=0x308,TerritoryArray=0x310;
constexpr uint64_t TerritoryUuid=0x8,TerritoryCentre=0x20,TerritoryResource=0x70,TerritoryRadius=0x80,TerritoryScene=0x1e0;
// Gazer manager G: timefall byte +0x238, BT areas +0x320, active +0x330. MULE manager: camps +0xd8. Hunter crowd +0x140.
constexpr uint64_t GazerTimefall=0x238,GazerAreas=0x320,GazerActive=0x330,MuleCamps=0xd8,HunterCrowd=0x140;
// Streaming manager SM: Location map +0xa0 (buckets of 0x28 bytes: hash +0x0, count +0x18, entries +0x20), bucket count
// +0xac. An entry: Location String +0x0, target UUID +0x10, object +0x20. A reference: handle *ref; entry *handle;
// flags byte (*(handle+8)) >> 52, bit 7 loaded. An ObjectCollection (vtable 0x3ba7b40): objects +0x38 count / +0x40.
// Scene manager SM2 = *(image+0x7bc9218): every registered scene +0x20 count / +0x28 array. A scene: UUID +0x8,
// instance collection pointer +0x80, non-streaming collection pointer +0x140, objects file (a StreamingRef) +0x158.
constexpr uint64_t SceneSlot=0x7bc9218,SceneCount=0x20,SceneArray=0x28,SceneUuid=0x8,SceneInstances=0x80,SceneFixed=0x140,SceneFile=0x158;
constexpr uint32_t MaxScenes=65536,MaxNesting=4;
constexpr uint64_t StreamMap=0xa0,StreamMapSize=0xac,BucketSize=0x28,BucketCount=0x18,BucketEntries=0x20,EntryUuid=0x10,EntryObject=0x20,
    CollectionClass=0x3ba7b40,CollectionCount=0x38,CollectionArray=0x40;
// Bounds.
constexpr uint32_t MaxUnits=1024,MaxPool=8192,MaxRecords=256,MaxTerritories=512,MaxBuckets=1u<<20,MaxBucketEntries=4096,
    MaxCollectionObjects=1u<<16;
constexpr uint64_t MaxScannedObjects=4000000;
constexpr unsigned DefaultLines=300,MaxLines=2000;

struct Command {
    bool json=false,locations=true;
    unsigned lines=DefaultLines;
    std::string match;              // a word: matched against class, family, resource class and Locations (any case)
    std::optional<int> muleType,catcherType;
};
// `unitcensus [json] [noloc] [lines=N] [muletype=N] [catcher=N] [WORD] STAMP`.
std::optional<Command> parse(const std::string& line,const std::string& stamp);
struct Gate { bool lab=false,thread=false,loaded=false; };
std::string refusal(const Gate&);

struct Link { bool readable=false,loaded=false;uint64_t entry=0,object=0;std::string location;Uuid uuid{}; };
// Where an object came from. Scene: it is object `index` of a registered scene's instance (+0x80) or non-streaming
// (+0x140) collection; the scene's own objects file (+0x158) gives the Location (a scene's objects are copies of its
// file's, live uc1: the file collections hold none of the live objects). File: the object itself is in a loaded file
// collection. Template: a loaded file collection holds an object whose UUID (+0x8) is the live object's OriginalUUID
// (+0x40, a resource) or its own UUID.
enum class Found:uint8_t {Scene,File,Template};
struct Holder { Found how=Found::File;uint64_t collection=0,scene=0;int index=-1;std::string location;Uuid uuid{},sceneUuid{}; };
struct Unit {
    uint64_t address=0,vtable=0,type=0,resource=0,resourceVtable=0;
    std::string className,resourceClass;
    std::optional<uint16_t> typeId;Family family=Family::Unknown;
    std::optional<uint32_t> first,pool,extra;
    unsigned live=0,realized=0,camps=0,reinforced=0;bool actorsKnown=false,actorUnit=false;
    Uuid originalUuid{},objectUuid{};
    std::optional<uint32_t> rPool,rEntities;std::optional<int32_t> rReinforce;std::optional<uint8_t> rType,rDefault;
    uint64_t config=0,unitConfig=0,lowLod=0,variation=0,parameter=0;
    Link body;std::optional<Holder> file;
    unsigned territories=0;
};
struct Record { uint64_t address=0,entity=0,territory=0;uint32_t id=0;uint8_t type=255;bool active=false;float percent=0;int32_t slot=-1; };
struct Territory { uint64_t address=0,resource=0,scene=0;Uuid uuid{};std::array<double,3> centre{};float radius=0;std::optional<uint8_t> type;std::optional<Holder> file; };
struct Census {
    bool known=false;std::string why;
    std::vector<Unit> units;uint32_t unitCount=0;
    bool catcherKnown=false;uint64_t catcher=0,firstParameter=0;uint32_t running=0;int32_t cleared=0;
    std::vector<Record> records;std::vector<Territory> territories;
    uint64_t gazer=0;std::optional<uint8_t> timefall;std::optional<int32_t> btAreas,btActive;
    uint64_t mule=0;std::optional<int32_t> camps;std::optional<int32_t> reinforcements;
    uint64_t hunter=0,jellyfish=0;std::optional<uint32_t> hunterCrowd;
    bool locations=false,mapKnown=false,mapTruncated=false,scenesKnown=false;uint32_t buckets=0,scenes=0;uint64_t entries=0,collections=0,objects=0;unsigned holders=0;
    uint64_t micros=0;   // the whole read, wall time
};
// Reads everything (no writes, no calls). `locations` searches the streaming manager's loaded collections for each
// unit resource and territory.
Census read(const discovery::Sampler&,bool locations);
bool selected(const Unit&,const Command&);
// One line per selected unit (up to Command::lines), one per fight record and territory, the ghost-catcher and
// jellyfish lines, the managers line, then `UNITCENSUS summary ...`. Every line starts with `UNITCENSUS `.
std::vector<std::string> text(const Census&,const Command&);
// The same as one line: `UNITCENSUS json {...}`.
std::string json(const Census&,const Command&);
std::string hexUuid(const Uuid&);
}
