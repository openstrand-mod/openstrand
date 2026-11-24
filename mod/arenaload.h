#pragma once
// Boss arenas in the open world without a replay, pinned build 13300582 (lab; UNVERIFIED live).
// See game_offsets.md, "Arena scenes: the scene tree, and loading one where the player is".
//
// puppet.cargo:
//   arenascene titan|whale|UUID32 STAMP   read only, in the world, the room or a replay: the scene manager (state,
//                                         global roots, every registered scene), the scene with that OriginalUUID
//                                         or ObjectUUID and each ancestor (streaming state, activation state,
//                                         forced state, force facts, streaming condition, radius, the streaming
//                                         links of its objects and graph with Location and UUID), the mission's
//                                         large scene, the catcher territory and its body link, the areas, and what
//                                         arenaload would do here.
//   arenaload titan|whale STAMP           the arena's objects where the player is, in a world whose scene tree does not
//                                         hold the arena (live 2026-11-24: the replays run in areas of their own): a
//                                         streaming reference of the mod's linked to the arena scene's object
//                                         collection by Location and UUID (the streaming manager's vt[+0x10]) and
//                                         requested as the scene's own load step does (vt[+0x38], level 8).
//   arenaload titan|whale template STAMP  the same request; arenaloaded then takes the file's own territory object (live
//                                         2026-11-24: the file holds one DSCatcherTerritoryLocator, the template a Scene
//                                         copies when it instantiates its objects; the copy's UUID is derived from the
//                                         scene's, so the file has no object with the territory UUID a replay shows).
//                                         Without `template` such a file is refused with the template named.
//   arenaload titan|whale scene [MODE] STAMP   the other route, for a world that registers the arena's scene unloaded
//                                         under a global root. MODE 0 (default): the mission's activation fact when the
//                                         scene to load is the mission's large scene (ActivateMissionLargeScene /
//                                         ActivateFreeMissionScene), then Scene.SetForcedActivation(ForcedActive); 1:
//                                         the fact only; 2: the forced state only.
//   arenaload titan|whale template pool N STAMP   the same, and before arenaloaded lists the territory its unit resource's
//                                         pool R+0x20 (MaxInstanceCount, read once when the unit is made) is set to N
//                                         (1..Gate::poolLimit: MaxPool, or the lab's `multiboss cap` when higher, at most
//                                         PoolCeiling) and read back, so the unit is made with N actors: a second boss of
//                                         one type (research/multiple-bosses.md, step 3). R+0x24 (MaxEntityCount) is raised
//                                         to N as well when it is lower: the catcher unit's init (vt[+0x48] 0x2a00260,
//                                         called by 0x22facd0 right after it makes the unit) sizes its entity slots
//                                         (unit+0x250) from it, and its update (0x2a85f30) gives an entity only to an actor
//                                         holding a slot (live mb4: with R+0x24 1 the second titan stayed an actor without
//                                         an entity). Only for the file's own resource, of the boss's type, while no unit
//                                         names it; arenaunload writes both originals back once the territory is unlisted
//                                         (the unit taken away with it).
//   Each boss has its own load (State per boss): a titan and a whale may be loaded at once. arenaloaded and arenaunload
//   take the boss (`arenaloaded titan`); without it arenaloaded polls each load and arenaunload unloads the only one.
//   arenaunload is refused while C+0xc0 (the first catcher fight's parameter) names the boss's parameter (Gate::first).
//   arenaloaded STAMP                     the load's progress and what is missing. By Location: once the collection is
//                                         loaded and holds the territory, a mod-owned scene record is set at T+0x1e0
//                                         when that is null and the territory is listed the game's way (0x2a1cc50,
//                                         which makes its unit and asks for the body data); once the body data is
//                                         loaded the mod asks catcherkeep of the boss's type (once), so catcherfar
//                                         X Y Z T runs as after a replay. Scene route: read only, then catcherkeep and
//                                         arenakeep 1.
//   arenaunload STAMP                     gives back exactly what was set. By Location (after catcherat_end,
//                                         catcherfar_drop 0 and catcherfar_drop 1): the territory unlisted (0x2a270c0),
//                                         the record nulled, the request released (vt[+0x38], level 0), the reference
//                                         unlinked (vt[+0x20]). Scene route: the forced state to NoForcedState, the fact
//                                         to false. Nothing is written before every check passed, in every command.
#include "arenakinds.h"
#include "arenaplan.h"
#include <optional>
#include <string>
#include <vector>
namespace mod::arenaload {
using arenakinds::Kind;
using arenaplan::Boss;
using arenaplan::Uuid;
using Log=std::function<void(const std::string&)>;
// The scene manager M = *(image+0x7bc9218) (SceneManagerGame, vtable 0x3d5d318): +0x8 a state (3: nothing may load,
// 0x240f8c0), +0x10/+0x18 the top-level scenes it updates itself (0x24161b0 adds one that has no owner; the global
// ones are among them), +0x20/+0x28 every registered Scene (0x2414de0 adds, 0x2416100 removes).
constexpr uint64_t ManagerSlot=0x7bc9218,ManagerState=0x8,RootCount=0x10,RootArray=0x18,AllCount=0x20,AllArray=0x28;
constexpr uint64_t SceneClass=0x3d161d0,SceneResourceClass=0x3d15558;constexpr uint32_t MaxScenes=65536,MaxDepth=16;
// Scene (0x3a0 bytes; reflected members and the runtime fields the update 0x2405610 reads).
constexpr uint64_t SceneUuid=0x8,ScenePosition=0x20,SceneOriginal=0x98,SceneObjects=0x158,SceneGraph=0x160,SceneOverrideGraph=0x168;
constexpr uint64_t SceneParent=0x1e0,SceneChildCount=0x1e8,SceneAutoStart=0x208,SceneStream=0x220,SceneLoadingScreen=0x222;
constexpr uint64_t SceneEncounter=0x228,SceneRadius=0x22c,SceneType=0x240,SceneCondition=0x258,SceneConditionResult=0x260;
constexpr uint64_t SceneBoost=0x224,SceneEnabled=0x298,SceneOpen=0x299,SceneStarted=0x29a,SceneWanted=0x29c,SceneExtension=0x2e0,SceneActive=0x2e8;
constexpr uint64_t SceneForced=0x330,SceneStep=0x331,SceneForceUnloadFact=0x370,SceneForceContext=0x388,SceneHintRadius=0x390,SceneForceUnload=0x39c;
// A streaming reference: handle h = *ref; entry = *h; flags byte = *(h+8) >> 52 (bit 7: loaded); the entry's Location
// String at +0x0, target ObjectUUID at +0x10, the object while loaded at +0x20, links at +0x28.
constexpr uint64_t EntryUuid=0x10,EntryObject=0x20,EntryLinks=0x28;
// The catcher manager's territories and the streaming strategy's area, as spawners.h and roomexit.h read them.
constexpr uint64_t CatcherSlot=0x7bee060,TerritoryCount=0x308,TerritoryArray=0x310,TerritoryResource=0x70,TerritoryScene=0x1e0,ResourceBody=0x38;
constexpr uint64_t TerritoryCentre=0x20,TerritoryRadius=0x80;
// The streaming manager SM = *(image+0x7ae90e0) (vtable 0x3c1dec8): vt[+0x10] 0x1de3f30(SM, ref, {String, u32 hash}*,
// UUID*) links a reference's handle to the entry of that Location and UUID (made when new); vt[+0x38] 0x1ddf0f0(SM,
// ref, level) requests (0x1ddf180) or, with level 0, releases (0x1de6240); vt[+0x20] 0x1de6930(SM, ref) unlinks;
// SM+0x99 set: shutting down, nothing is done. A loaded reference's flags byte has bit 7 (the negated level) and its
// entry names the object at +0x20 (0x1dde990). An ObjectCollection (vtable 0x3ba7b40) lists its objects at +0x38
// count / +0x40 array (0x241a33d walks them).
constexpr uint64_t StreamSlot=0x7ae90e0,StreamClass=0x3c1dec8,StreamLinkFn=0x1de3f30,StreamAskFn=0x1ddf0f0,StreamRequestFn=0x1ddf180,
    StreamReleaseFn=0x1de6240,StreamUnlinkFn=0x1de6930,StreamDown=0x99,CollectionClass=0x3ba7b40,CollectionCount=0x38,CollectionArray=0x40;
// The Location map at SM+0xa0: buckets (0x28 bytes: +0x0 a hash, 0 when empty, +0x18 count / +0x20 array of entries)
// and their number at SM+0xac (0x1de0440). The file's territory is the class the catcher manager lists (0x2a1cc50).
constexpr uint64_t StreamMap=0xa0,StreamMapSize=0xac,BucketSize=0x28,BucketCount=0x18,BucketEntries=0x20,TerritoryClass=0x3daf128;
constexpr uint8_t StreamLevel=8;constexpr uint64_t RecordSize=0x400,RecordPosition=0x20,RecordRadius=0x22c;
constexpr uint64_t AreaSlot=0x7ae90e8,AreaId=0x48,AreaValid=0xa8;
// Natives: Scene_ExportedSetForcedActivation(scene, ESceneForcedActiveState) and the re-evaluation it jumps to; the two
// mission scene activation exports (arenaplan.h).
constexpr uint64_t ForceFn=0x241dec0,Reevaluate=0x241c790,ActivateLarge=0x33c7010,ActivateFree=0x33c6e50;
enum class Verb:uint8_t {Scene,Load,Loaded,Unload};
struct Command {Verb verb=Verb::Scene;std::optional<Boss> boss;std::optional<Kind> kind;Uuid uuid{};uint32_t mode=0;bool sceneRoute=false,templateRoute=false;uint32_t pool=0;};
constexpr uint32_t MaxPool=8,PoolCeiling=64;  // arenaload ... pool N: up to Gate::poolLimit (MaxPool unless raised), never above PoolCeiling
constexpr uint64_t ResourcePool=0x20,ResourceEntities=0x24,ResourceType=0x58,ActorManagerSlot=0x7bbb8c0,Units=0x440,UnitArray=0x448,UnitPool=0x40,UnitResource=0x80,
    UnitEntitySlots=0x250;   // the catcher unit's entity slots (count; array +0x258, 0x38 each), sized from R+0x24 at its init
std::optional<Command> parse(const std::string&,const std::string& stamp);
// The known objects of each arena (live, 2026-11-23): the Scene a kept territory names (T+0x1e0) and the territory.
Uuid sceneUuid(Boss);Uuid territoryUuid(Boss);uint8_t catcherType(Boss);uint8_t catcherType(Kind);const char* kindName(Kind);
// The arena scene's object collection as its replay links it (live, 2026-11-24): the streaming key of each arena.
const char* objectsLocation(Boss);Uuid objectsUuid(Boss);
// farFight: catcherfar borrows a territory. kept: catcherkeep holds references on the territory arenaload listed.
// first: the research's rule 3 for this load's territory (multiboss::firstData of its parameter): empty when its data may go.
// poolLimit: the largest pool N (the mod: MaxPool, or the lab's keyed-fight limit `multiboss cap` when higher).
struct Gate {bool lab=false,thread=false,loaded=false,farFight=false;std::function<bool(uint64_t territory)> kept={};std::function<std::string(uint64_t territory)> first={};
    uint32_t poolLimit=MaxPool;};
// Mod-owned memory for one boss, readable through the sampler: `ref` holds the address of a 16-byte handle (zero until
// linked), `location` a {String, u32 hash} naming the Location, `record` a zeroed 0x400-byte scene record.
struct Storage {uint64_t ref=0,location=0,record=0;};
struct Api {
    arenaplan::LookupFn lookup;                                    // read only (arenaplan.h)
    std::function<void(uint64_t scene,uint8_t state)> force;       // 0x241dec0
    std::function<void(const Uuid& resource,bool enable,bool freeMission)> activate;   // 0x33c7010 / 0x33c6e50(.., 0)
    std::function<Storage(Boss)> storage;                           // prepared once per boss, never reset while linked
    std::function<Storage(Kind)> storageFor;                        // generalized per-kind storage (falls back to storage(Boss))
    std::function<const arenakinds::KindInfo*(Kind)> lookupKind;    // optional kinds-table override (defaults to arenakinds::info)
    std::function<void(uint64_t ref,uint64_t location,const Uuid& target)> link;   // SM vt[+0x10]
    std::function<void(uint64_t ref,uint8_t level)> request;        // SM vt[+0x38]
    std::function<void(uint64_t ref)> unlink;                       // SM vt[+0x20]
    std::function<void(uint64_t record,const std::array<double,3>& at,float radius)> place;   // the record's +0x20 and +0x22c
    std::function<void(uint64_t at,uint64_t value)> poke;           // T+0x1e0
    std::function<void(uint64_t at,uint32_t value)> poke32;         // R+0x20 (arenaload ... pool N)
    std::function<void(uint64_t territory)> list,unlist;            // 0x2a1cc50 / 0x2a270c0 on a collection holding it
};
// What arenaload set, for arenaloaded and arenaunload. `large` is the game's object, not held: every use finds it
// again in the manager's list at the same address with the same OriginalUUID first.
struct State {bool active=false,forced=false,factSet=false,freeMission=false,held=false;Boss boss=Boss::Titan;Kind kind=Kind::Titan;
    uint64_t large=0;Uuid largeUuid{},resourceUuid{};
    // By Location: the mod's reference and what arenaloaded set up from the loaded collection.
    bool stream=false,listed=false,recordSet=false,templated=false;uint64_t manager=0,ref=0,entry=0,record=0,territory=0;
    Uuid territoryKey{};     // the UUID of the territory arenaloaded took: the instance's, or the template's own
    uint32_t pool=0,poolOriginal=0;bool poolSet=false;uint64_t poolResource=0;   // pool N: asked, R+0x20 before, written
    uint32_t entitiesOriginal=0;bool entitiesSet=false;};                       // pool N: R+0x24 before, written (only when lower)
enum class Progress:uint8_t {Refused,Waiting,Complete};
bool scene(const discovery::Sampler&,const Command&,const Gate&,const Api&,const State&,const Log&);
bool load(const discovery::Sampler&,const Command&,const Gate&,const Api&,State&,const Log&);
Progress loaded(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
bool unload(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
Api native(uint64_t base);   // the callers above check each prologue before a call
// Shared with humanload.h: the pinned streaming manager (0 with the reason), a collection's object list, an engine
// C string, one line for a streaming reference (handle, entry, flags, object, Location, UUID), the registered scenes.
uint64_t streamingManager(const discovery::Sampler&,std::string& why);
bool collectionObjects(const discovery::Sampler&,uint64_t collection,std::vector<uint64_t>& out);
std::string cString(const discovery::Sampler&,uint64_t at);
std::string referenceText(const discovery::Sampler&,uint64_t ref);
std::vector<uint64_t> registeredScenes(const discovery::Sampler&);
}
