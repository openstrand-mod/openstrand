#pragma once
// Higgs and Cliff's WW1 soldiers where the player is, without a replay, pinned build 13300582 (UNVERIFIED live).
// See game_offsets.md, "Human bosses streamed by Location (humanload)". The titan's and whale's counterpart is arenaload.h.
//
// The API below is what the Strandbox and the jobs call; it has no lab gate. The lab commands (puppet.cargo, mod.cpp)
// are a thin wrapper that adds the lab gate (puppet_probe):
//   humanscene higgs|soldier|0xADDR STAMP   read only, inside a replay (or anywhere): for each object a keep would hold
//                                           (the unit resource, its config, unit config, low-LOD data, body data and
//                                           entity resource, the weapon parameters of the unit's weapon ids and their
//                                           entity resources, the actors' locators and configs) or for the one object
//                                           given: its class, UUID and reference count; every loaded streaming entry
//                                           whose object it is or whose collection lists it (also one nested collection
//                                           down), with Location and UUID; every registered scene whose instance or
//                                           non-streaming collection lists it, with the scene's own objects reference
//                                           and the file holding the Scene object; and, for the unit resource and the
//                                           weapon parameters when no holder lists them, up to 8 objects of the loaded
//                                           collections that reference them (one qword of their first 0x100 bytes), with
//                                           their holders. The line `HUMANSCENE KIND: humanload candidate` names each
//                                           Location and UUID a load would stream.
//   humanload higgs|soldier [pool N] [LOCATION UUID32]... STAMP
//                                           streams 1..MaxFiles files by Location and ObjectUUID with references of the
//                                           mod's own (the streaming manager's vt[+0x10] and vt[+0x38] level 8, as
//                                           arenaload). Without files: the kind's built-in list (knownFiles; empty until
//                                           the live read). pool N (1..PoolCeiling): the unit is made with N actors.
//   humanloaded [higgs|soldier] STAMP       progress; once every file has its object: finds the unit resource (exact
//                                           class; a soldier's MuleType 4, the known UUID first) among the files' objects
//                                           and what they reference, Higgs's config the same way; registers each weapon
//                                           and projectile parameter the weapon system's table lacks, when it is complete
//                                           (0x29281f0 on a collection of exactly those); with pool N writes R+0x20 (and
//                                           R+0x24, and a soldier's R+0x78, when lower) and reads them back; lists the unit
//                                           resource with the actor manager (0x22facd0); complete when its body data is
//                                           loaded. The caller then hands the found objects to higgsat / warriorat
//                                           (adoptHiggs / adoptWarrior: a "streamed" keep with no references held).
//   humanunload [higgs|soldier] STAMP       refused while an owned or any live actor uses the unit; the unit taken away
//                                           (0x22fb000) when this actor manager made it, the weapon parameters registered
//                                           here unregistered (0x292b820), the pool values written back, the requests
//                                           released (level 0) and the references unlinked. A world change in between:
//                                           nothing of the old world is written; the request is given back when its entry
//                                           still names the file.
#include "arenaplan.h"
#include "spawners.h"
#include <optional>
#include <string>
#include <vector>
namespace mod::humanload {
using arenaplan::Uuid;
using Log=std::function<void(const std::string&)>;
enum class Kind:uint8_t {Higgs,Soldier,Cliff};
constexpr size_t Kinds=3;
const char* name(Kind);
constexpr size_t MaxFiles=4,MaxLocation=200;
constexpr uint32_t MaxNesting=4,MaxObjects=200000;   // a file's nested collections walked, and the most objects taken from them
constexpr uint32_t PoolCeiling=64;     // the mod's bound on pool N: ids are (kind << 13) | (first + slot), below 0x2000 per class
constexpr uint8_t StreamLevel=8;
struct File {std::string location;Uuid uuid{};};
// The files that hold each kind's unit, by Location and ObjectUUID (live read 2026-11-24, humanscene and unitcensus in
// replays 34 and 36): Higgs's unit resource is a copy the mission scene scn_00615_script makes of its file's template;
// the soldiers' and Cliff's resources are objects of a nested collection of the WW1 level's area file.
std::vector<File> knownFiles(Kind);
// The soldiers' battle resource seen in the Cliff replay (MuleType 4, pool 8).
Uuid soldierResourceUuid();
enum class Verb:uint8_t {Scene,Load,Loaded,Unload,CliffAt,CliffRelease};
struct Command {Verb verb=Verb::Loaded;std::optional<Kind> kind;uint64_t address=0;uint32_t pool=0;std::vector<File> files;spawners::Vec3 at{};};
std::optional<Command> parse(const std::string&,const std::string& stamp);

// ---- Reads and classes (build 13300582) ----
constexpr uint64_t HiggsLocatorType=0x4cac610,HiggsLocatorConfig=0xb0,ActorLocator=0x18,HiggsActorConfig=0x180;
// GameActorUnitResource: MaxInstanceCount +0x20, MaxEntityCount +0x24; DSMuleGameActorUnitResource: MuleType +0x58,
// ReinforceMaxCount +0x78 (spawners::ResourceReinforceMax; negative: no limit).
constexpr uint64_t ResourcePool=0x20,ResourceEntities=0x24,MuleTypeOffset=0x58,ScanBytes=0x100;constexpr uint32_t ScanObjects=400000;
// Higgs's full stamina, as his initializer computes it for a locator without a config (0x2fc289c..0x2fc28b9):
// P = *(image+0x7bf29b8); Q = *(P+0xe0), or P+0xe8 when that is null (0x2b7e290); the float *(*(Q+0x28)+4*0x6a)
// (0x2b7e470 with 0x6a), truncated (vcvttss2si). Read only; the three code sites are pinned.
constexpr uint64_t PlayerParamSlot=0x7bf29b8,PlayerParamOwn=0xe0,PlayerParamInline=0xe8,PlayerParamTable=0x28;constexpr uint32_t StaminaIndex=0x6a;
std::optional<uint32_t> higgsStamina(const discovery::Sampler&,std::string& why);

// ---- The streamed load ----
// thread: the game thread; loaded: a loaded world (no load, no Game Over); busy: why the kind's unit may not be loaded
// or taken away now (an owned actor, a keep of the replay's), empty otherwise.
struct Gate {bool thread=false,loaded=false;std::function<std::string(Kind)> busy={};};
struct Storage {uint64_t ref=0,location=0;};   // a 16-byte handle's cell and a {String, u32 hash} naming the Location
struct Api {
    std::function<Storage(Kind,size_t slot,const std::string& location)> storage;   // mod-owned, prepared for this Location
    std::function<void(uint64_t ref,uint64_t location,const Uuid&)> link;           // SM vt[+0x10]
    std::function<void(uint64_t ref,uint8_t level)> request;                         // SM vt[+0x38]
    std::function<void(uint64_t ref)> unlink;                                        // SM vt[+0x20]
    std::function<void(uint64_t at,uint32_t value)> poke32;                          // R+0x20, R+0x24, R+0x78
    spawners::WarriorApi units;   // list / unlist (0x22facd0 / 0x22fb000), registerWeapons / unregisterWeapons
};
struct Slot {File file;uint64_t ref=0,entry=0;};
struct Poked {uint64_t at=0;uint32_t before=0,written=0;};
// What humanload asked for and humanloaded found and set up: given back exactly by humanunload.
struct State {bool active=false,listed=false,complete=false,stale=false;Kind kind=Kind::Higgs;uint32_t pool=0;
    uint64_t locator=0;   // Cliff: the DSCliffGameActorLocator of the files whose config is the one found
    uint64_t manager=0,actors=0;std::vector<Slot> slots;   // manager: the streaming manager; actors: the actor manager that made the unit
    uint64_t resource=0,resourceVtable=0,config=0;Uuid uuid{};   // resource: the unit resource; config: Higgs's DSHiggsConfig / the soldier's DSMuleConfig
    std::vector<uint64_t> weapons;uint64_t weaponSystem=0;   // the parameters registered here
    std::vector<Poked> poked;};
enum class Progress:uint8_t {Refused,Waiting,Complete};
bool load(const discovery::Sampler&,Kind,uint32_t pool,const std::vector<File>&,const Gate&,const Api&,State&,const Log&);
Progress loaded(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
bool unload(const discovery::Sampler&,const Gate&,const Api&,State&,const Log&);
// A world change (another actor manager): the unit is the old world's, nothing of it is written; humanunload gives the
// requests back. True when it changed the state now.
bool world(const discovery::Sampler&,State&);
// The found objects as the spawners' keeps (no reference held: the mod's streaming request keeps the files loaded):
// higgsat and warriorat take them like a restored keep; higgsrestore / higgsdrop / warriorrestore / warriordrop refuse them.
std::optional<spawners::KeptHiggs> adoptHiggs(const discovery::Sampler&,const State&,std::string& why);
std::optional<spawners::KeptWarrior> adoptWarrior(const discovery::Sampler&,const State&,std::string& why);

// ---- Cliff (experimental): his unit made from the WW1 area file, actors inserted with the file's own locator ----
// research/human-bosses-open-world.md "Cliff": his initializer 0x2fc10f0 reads setup+0x48 (the locator) and the
// locator's config +0xb0 untested, so cliffat passes the locator the file holds (DSCliffGameActorLocator, type
// 0x4cac190, config DSCliffConfig 0x4cae510), which stays loaded while the request does. The insertion is the unit's
// vt[+0x28] 0x2dcff20 (the first actor whose live byte is 0); ids (23 << 13) | (first + slot). The locator's battle
// points are the WW1 map's: his update may teleport him there (0x2fefa72): the live probe decides.
//   cliffat X Y Z STAMP / cliffrelease STAMP (lab), cliffAt / cliffRelease (API).
constexpr uint64_t CliffLocatorType=0x4cac190,CliffConfigType=0x4cae510,CliffActorVtable=0x3e2c958,CliffInit=0x2fc10f0,CliffLocatorConfig=0xb0;
struct CliffOwned {uint32_t id=0x1fffff;uint64_t actor=0,unit=0;};
struct CliffState {std::vector<CliffOwned> owned;uint64_t porter=0,manager=0;bool world(uint64_t porter,uint64_t manager,bool loaded);};
struct CliffApi {std::function<uint64_t(uint32_t)> find;std::function<bool(uint32_t)> release;
    std::function<bool(uint64_t unit,const spawners::Vec3&,uint64_t locator,uint32_t& id)> insert;};
// One Cliff at the point (the API: no lab gate; the loaded humanload cliff state is required).
bool cliffAt(const discovery::Sampler&,const State&,const spawners::Vec3&,CliffState&,const CliffApi&,const Log&);
bool cliffRelease(const discovery::Sampler&,CliffState&,const CliffApi&,const Log&);
CliffApi nativeCliff(discovery::Sampler&);   // throws when a pin differs

// ---- The spawns, for the Strandbox and the jobs (no lab gate; the caller's own gates and the spawners' checks apply) ----
// context: the settled-world facts the lab line reads (spawners::HiggsContext without puppet_probe, which is set here).
void spawnHiggs(const discovery::Sampler&,const spawners::Vec3& at,uint32_t phase,spawners::HiggsContext context,spawners::HiggsState&,const spawners::HiggsApi&,const Log&);
void releaseHiggs(const discovery::Sampler&,spawners::HiggsContext context,spawners::HiggsState&,const spawners::HiggsApi&,const Log&);
void spawnSoldiers(const discovery::Sampler&,uint32_t count,const spawners::Vec3& at,int weapon,const spawners::MuleApi&,spawners::WarriorState&,const Log&);
void releaseSoldiers(const discovery::Sampler&,const spawners::MuleApi&,spawners::WarriorState&,const Log&);

// ---- The read-only probe ----
// extra: objects the caller holds (a keep's), named.
void scene(const discovery::Sampler&,const Command&,bool thread,const std::vector<std::pair<uint64_t,std::string>>& extra,const Log&);

Api native(discovery::Sampler&);   // the callers check each prologue before a call; units from spawners::nativeWarriors
bool pins(const discovery::Sampler&);
}
