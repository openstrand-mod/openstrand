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
//   arenaload titan|whale [MODE] STAMP    asks the game for the arena where the player is: the arena's scene must be
//                                         registered once and unloaded under a global root. MODE 0 (default): the
//                                         mission's activation fact when the scene to load is the mission's large
//                                         scene (the game's own ActivateMissionLargeScene / ActivateFreeMissionScene
//                                         export), then Scene.SetForcedActivation(ForcedActive) on it; 1: the fact
//                                         only; 2: the forced state only. Nothing is written before every check passed.
//   arenaloaded STAMP                     read only: the load's progress and what is missing; once the scene is
//                                         loaded, the territory listed with its scene record and the body data
//                                         loaded, the mod asks catcherkeep and arenakeep 1 itself (once).
//   arenaunload STAMP                     gives back exactly what arenaload set: the forced state to NoForcedState, the
//                                         fact to false. The game then unloads the scene by its own rules.
#include "arenaplan.h"
#include <optional>
#include <string>
#include <vector>
namespace mod::arenaload {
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
constexpr uint64_t AreaSlot=0x7ae90e8,AreaId=0x48,AreaValid=0xa8;
// Natives: Scene_ExportedSetForcedActivation(scene, ESceneForcedActiveState) and the re-evaluation it jumps to; the two
// mission scene activation exports (arenaplan.h).
constexpr uint64_t ForceFn=0x241dec0,Reevaluate=0x241c790,ActivateLarge=0x33c7010,ActivateFree=0x33c6e50;
enum class Verb:uint8_t {Scene,Load,Loaded,Unload};
struct Command {Verb verb=Verb::Scene;std::optional<Boss> boss;Uuid uuid{};uint32_t mode=0;};
std::optional<Command> parse(const std::string&,const std::string& stamp);
// The known objects of each arena (live, 2026-11-23): the Scene a kept territory names (T+0x1e0) and the territory.
Uuid sceneUuid(Boss);Uuid territoryUuid(Boss);uint8_t catcherType(Boss);
struct Gate {bool lab=false,thread=false,loaded=false,farFight=false;};
struct Api {
    arenaplan::LookupFn lookup;                                    // read only (arenaplan.h)
    std::function<void(uint64_t scene,uint8_t state)> force;       // 0x241dec0
    std::function<void(const Uuid& resource,bool enable,bool freeMission)> activate;   // 0x33c7010 / 0x33c6e50(.., 0)
};
// What arenaload set, for arenaloaded and arenaunload. `large` is the game's object, not held: every use finds it
// again in the manager's list at the same address with the same OriginalUUID first.
struct State {bool active=false,forced=false,factSet=false,freeMission=false,held=false;Boss boss=Boss::Titan;
    uint64_t large=0;Uuid largeUuid{},resourceUuid{};};
enum class Progress:uint8_t {Refused,Waiting,Complete};
bool scene(const discovery::Sampler&,const Command&,const Gate&,const Api&,const State&,const Log&);
bool load(const discovery::Sampler&,const Command&,const Gate&,const Api&,State&,const Log&);
Progress loaded(const discovery::Sampler&,const Gate&,const State&,const Log&);
bool unload(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
Api native(uint64_t base);   // the callers above check each prologue before a call
}
