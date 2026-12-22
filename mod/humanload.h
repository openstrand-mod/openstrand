#pragma once
// Higgs, Cliff's WW1, WW2 and Vietnam soldiers (and the warriors_afg and friendly MULE units) where the player is, without a replay, pinned build 13300582 (UNVERIFIED live).
// See game_offsets.md, "Human bosses streamed by Location (humanload)". The titan's and whale's counterpart is arenaload.h.
//
// The API below is what the Strandbox and the jobs call; it has no lab gate. The lab commands (puppet.cargo, mod.cpp)
// are a thin wrapper that adds the lab gate (puppet_probe):
//   humanscene KIND|0xADDR [weapons] STAMP  (weapons: the deep walk below for the objects no collection holds)
//                                           read only, inside a replay (or anywhere): for each object a keep would hold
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
#include <array>
#include <optional>
#include <string>
#include <vector>
#include "bt_layout.h"
namespace mod::humanload {
using arenaplan::Uuid;
using Log=std::function<void(const std::string&)>;
// What a load is for: the kind names the file(s) (kinds() below, one line each); the family names the unit class and
// the spawner (Higgs: higgsat; Soldier: warriorat, MuleType 4; Cliff: cliffat; Gun, Launcher, Plane: humanat).
enum class Kind:uint8_t {Higgs,Soldier,Cliff,Gun,Launcher,Plane,SoldierWW2,CliffWW2,SoldierVN,CliffVN,SoldierAFG,MuleFriendly,GunDemens,GunRubber,LauncherB,PlaneWW2,PlaneVN,LauncherWW2,LauncherVN,PlaneWW1};
constexpr size_t Kinds=20;
enum class Family:uint8_t {Higgs,Soldier,Cliff,Gun,Launcher,Plane};
// One line per kind: its lab name, family, the Location and ObjectUUID of its file ("" when not read yet), the replay
// that has it, the resource UUID to prefer when the file holds several of the family ("" none), and why the file is
// what it is. Fixing a Location or UUID after a census is one line here.
// body: for a MULE-class unit (the soldier family), the name its body data's Location ends with
// (ds/entities/npc/mule/NAME): the unit is chosen by it, not by MuleType, when the file holds several MULE units (the
// WW2 and Vietnam area files: warriors_ww2 / warriors_vw and warriors_afg; area02: friendly_mule, mule, demens); its
// MuleType is read and logged once loaded. "" (WW1): MuleType 4. openWorld: the file is an open-world area file, so the
// unit may be resident already: humanload then takes that unit as it is (no stream, no pool written; resident below).
struct KindInfo {Kind kind;Family family;const char* name;const char* location;const char* uuid;const char* replay;const char* resource;const char* source;
    const char* body="";bool openWorld=false;
    const char* extraLocation="";const char* extraUuid="";   // a second file streamed beside the first (Cliff's rifle)
    const char* locatorUuid="";                              // the locator to prefer when the files hold several
    const char* scenes="";};   // scenes' objects files streamed too, "LOCATION UUID32" pairs separated by spaces (their locator templates)
const std::vector<KindInfo>& kinds();
// ---- Several units at once (live sc2: one soldier era at a time, and plane_ww1 / plane_ww2 refused beside the tank) ----
// The engine's rule is one unit per unit resource: the listing 0x22facd0 makes no second unit of a resource, and the
// request's lookup 0x22fac00 finds a unit by its resource's UUID. Units of one class are many in the game's own files
// (the WW1 area file holds two launcher units, the WW2 file three), so nothing is refused by class: humanloaded refuses
// a unit of the same resource or of another object with its UUID, unless another load of the mod's listed that very
// resource (the WW1 tank and plane_ww1 are the one airplane unit of the WW1 area file): then the unit is shared, with the
// pool that load gave it, and taken away only by that load, once no other load shares it (sharedBy).
// ownedOn: how many owned actors are of the unit resource (0 for none: a load not made yet is not held by the others').
template<class T,class F> size_t ownedOn(const std::vector<T>& owned,uint64_t resource,F resourceOf){
#ifdef MUTANT_HUMANLOAD_BUSY_ANY
    (void)resource;(void)resourceOf;return owned.size();
#else
    if(!resource)return 0;size_t n=0;for(const auto& o:owned)n+=resourceOf(o)==resource;return n;
#endif
}
const KindInfo& info(Kind);
Family family(Kind);
std::optional<Kind> kindNamed(const std::string&);
const char* name(Kind);
constexpr size_t MaxFiles=6,MaxLocation=200;
constexpr uint32_t MaxNesting=8,MaxObjects=200000,DeepLevels=8,DeepObjects=300000,DeepArray=1024;   // a file's nested collections walked, and the most objects taken from them
constexpr uint32_t PoolCeiling=0x2000; // pool N: the game's own bound. Ids are (kind << 13) | (first + slot), below 0x2000 per unit
                                       // class; the listing (0x22facd0) makes no unit whose first + pool would pass it, first
                                       // being the highest first + pool of the class's units, so humanloaded checks that first
constexpr uint8_t StreamLevel=8;
struct File {std::string location;Uuid uuid{};};
// The files that hold each kind's unit, by Location and ObjectUUID (live read 2026-11-24, humanscene and unitcensus in
// replays 34 and 36): Higgs's unit resource is a copy the mission scene scn_00615_script makes of its file's template;
// the soldiers' and Cliff's resources are objects of a nested collection of the WW1 level's area file.
std::vector<File> knownFiles(Kind);
// The soldiers' battle resource seen in the Cliff WW1 replay (MuleType 4, pool 8).
Uuid soldierResourceUuid();
// Why a kind has no known file yet (empty when it has one).
std::string unknownWhy(Kind);
enum class Verb:uint8_t {Scene,Load,Loaded,Unload,CliffAt,CliffRelease,At,Release};
enum class Shell:uint8_t {Any,Mortar,Gas};   // humanat launcher ... mortar|gas: the locator whose ShellResource (+0xb0) is that shell
struct Command {Verb verb=Verb::Loaded;std::optional<Kind> kind;uint64_t address=0;uint32_t pool=0;std::vector<File> files;spawners::Vec3 at{};uint32_t count=1;std::vector<spawners::Vec3> spots={};float yaw=0;Shell shell=Shell::Any;bool deep=false;};
std::optional<Command> parse(const std::string&,const std::string& stamp);

// ---- Reads and classes (build 13300582) ----
constexpr uint64_t HiggsLocatorType=0x4cac610,HiggsLocatorConfig=0xb0,HiggsActorConfig=0x180;
// GameActorUnitResource: MaxInstanceCount +0x20, MaxEntityCount +0x24; DSMuleGameActorUnitResource: MuleType +0x58,
// ReinforceMaxCount +0x78 (spawners::ResourceReinforceMax; negative: no limit).
constexpr uint64_t MuleTypeOffset=0x58,ScanBytes=0x100;constexpr uint32_t ScanObjects=400000;
// Higgs's full stamina, as his initializer computes it for a locator without a config (0x2fc289c..0x2fc28b9):
// P = *(image+0x7bf29b8); Q = *(P+0xe0), or P+0xe8 when that is null (0x2b7e290); the float *(*(Q+0x28)+4*0x6a)
// (0x2b7e470 with 0x6a), truncated (vcvttss2si). Read only; the three code sites are pinned.
constexpr uint64_t PlayerParamSlot=0x7bf29b8,PlayerParamOwn=0xe0,PlayerParamInline=0xe8,PlayerParamTable=0x28;constexpr uint32_t StaminaIndex=0x6a;
std::optional<uint32_t> higgsStamina(const discovery::Sampler&,std::string& why);

// ---- The streamed load ----
// thread: the game thread; loaded: a loaded world (no load, no Game Over); busy: why the kind's unit may not be loaded
// or taken away now (an owned actor, a keep of the replay's), empty otherwise.
// shares: true when another load of the mod's listed this unit resource itself (humanloaded then shares its unit).
struct Gate {bool thread=false,loaded=false;std::function<std::string(Kind)> busy={};std::function<bool(uint64_t resource)> shares={};};
struct Storage {uint64_t ref=0,location=0;};   // a 16-byte handle's cell and a {String, u32 hash} naming the Location
struct Api {
    std::function<Storage(Kind,size_t slot,const std::string& location)> storage;   // mod-owned, prepared for this Location
    std::function<void(uint64_t ref,uint64_t location,const Uuid&)> link;           // SM vt[+0x10]
    std::function<void(uint64_t ref,uint8_t level)> request;                         // SM vt[+0x38]
    std::function<void(uint64_t ref)> unlink;                                        // SM vt[+0x20]
    std::function<void(uint64_t at,uint32_t value)> poke32;                          // R+0x20, R+0x24, R+0x78
    // Mod-owned memory that is never freed (a stand-in weapon parameter stays readable for any slot that names it), and
    // a write into it.
    std::function<uint64_t(size_t)> allocate;std::function<void(uint64_t at,const void*,size_t)> write;
    spawners::WarriorApi units;   // list / unlist (0x22facd0 / 0x22fb000), registerWeapons / unregisterWeapons
};
struct Slot {File file;uint64_t ref=0,entry=0;};
struct Poked {uint64_t at=0;uint32_t before=0,written=0;};
// What humanload asked for and humanloaded found and set up: given back exactly by humanunload.
struct State {bool active=false,listed=false,complete=false,stale=false;Kind kind=Kind::Higgs;uint32_t pool=0;
    uint64_t locator=0;   // Cliff: the DSCliffGameActorLocator of the files whose config is the one found
    std::vector<uint64_t> locators;   // launcher, airplane: every locator of the class among the files' objects (first: locator)
    uint64_t manager=0,actors=0;std::vector<Slot> slots;   // manager: the streaming manager; actors: the actor manager that made the unit
    uint64_t resource=0,resourceVtable=0,config=0;Uuid uuid{};   // resource: the unit resource; config: Higgs's DSHiggsConfig / the soldier's DSMuleConfig
    std::vector<uint64_t> weapons;uint64_t weaponSystem=0;   // the parameters registered here
    std::vector<Poked> poked;
    std::vector<uint64_t> standIns;   // stand-in weapon parameters made here (also in weapons: unregistered by humanunload)
    bool resident=false;               // an open-world kind's unit found in the world: nothing streamed, listed or written here
    bool shared=false;};               // the unit another load of the mod's listed (same resource): used, never taken away here
// Stand-in weapon parameters (live 2026-11-24: Higgs's 0x3c and 0x4e are in no file the open world loads with his
// scene file). When an id of Higgs's or Cliff's weapon component has no parameter in the table nor in the files, a copy
// of a complete world parameter (the first of TemplateWeapons the table holds complete) is made in mod memory under that
// id, its reference count set high (the engine's releases never reach 0), its ObjectUUID changed in its last byte, and
// its entity resources (+0x80, +0xf0) null: no weapon entity is made from it (0x291af79), which Higgs's component
// tolerates (live 2026-11-24). It carries the template's magazines, parts and sounds, so it is complete.
constexpr uint8_t TemplateWeapons[]={0x3b,0x4f,0x3f};
constexpr size_t WeaponParameterSize=0x178;constexpr uint32_t StandInReferences=0x100000;
enum class Progress:uint8_t {Refused,Waiting,Complete};
// load: for an openWorld kind whose unit is in the world already (exactly one unit of the kind, its body data loaded),
// that unit is taken as resident: complete at once, its pool as it is; humanunload forgets it without a write.
bool load(const discovery::Sampler&,Kind,uint32_t pool,const std::vector<File>&,const Gate&,const Api&,State&,const Log&);
// The loads of the mod's (one per kind): whether another one listed this resource itself (humanloaded may share it),
// and the name of a load that shares the owner's unit ("" none: the owner may take it away).
bool sharable(const std::array<State,Kinds>&,Kind asking,uint64_t resource);
std::string sharedBy(const std::array<State,Kinds>&,Kind owner);
// The loads that share the owner's unit (to be given back before it, live sm2).
std::vector<Kind> sharersOf(const std::array<State,Kinds>&,Kind owner);
// The Location of a unit resource's body data (R+0x38's entry), "" when none or unreadable.
std::string bodyLocation(const discovery::Sampler&,uint64_t resource);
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
// Where Cliff stands (live mx2, 2026-11-26: 1213 m from the asked point, at the WW1 map's coordinates): his actor's
// realization (0x2fc7d40) takes a body from his unit's pool, and when there is none it makes one and first calls
// 0x2fe25f0 with his locator's InitialBattlePointInfo (+0xb8), which keeps that point (actor +0x170) and teleports him
// to its place (+0x20, through his vt[+0x10]; 0x2fc7ebf..0x2fc7ee7). The file's locator names the WW1 battlefield's
// point. So each Cliff gets a locator of his own (as Higgs and the fixed guns do): DSCliffGameActorLocator from the type
// factory (constructor 0x2fac750 clears +0xb0 and +0xb8), the file's config (+0xb0, counted) and a copy of the file's
// battle point (DSCliffBattlePointInfo, 0xa0 bytes) with its place set to his point and its TarAreaInfos (+0x88)
// emptied, in mod memory that is never freed (its count high, as the stand-in weapons'). His escape (0x2fbcda0) moves
// him to his next battle point, or this one, and reads it untested: a copy is always given when the file's has one.
constexpr uint64_t CliffLocatorBattlePoint=0xb8,CliffLocatorConstructor=0x2fac750,BattlePointPlace=0x20,BattlePointTarAreas=0x88;
constexpr size_t BattlePointSize=0xa0;
struct CliffOwned {uint32_t id=game::GameActor::NoActor;uint64_t actor=0,unit=0,locator=0;Uuid locatorKey{};uint32_t serial=0;};   // locator: his own (0: the file's)
struct CliffState {std::vector<CliffOwned> owned;uint64_t porter=0,manager=0;uint32_t serialCounter=0;bool world(uint64_t porter,uint64_t manager,bool loaded);};
struct CliffApi {std::function<uint64_t(uint32_t)> find;std::function<bool(uint32_t)> release;
    std::function<bool(uint64_t unit,const spawners::Vec3&,uint64_t locator,uint32_t serial,uint32_t& id)> insert;
    // His own locator at this place from the file's (above); 0 when not made. Without it cliffat uses the file's.
    std::function<uint64_t(const spawners::Vec3&,uint64_t fileLocator)> locator;std::function<void(uint64_t)> destroyLocator;
    std::function<void(uint64_t at,const void*,size_t)> poke;   // his locator's actor id and live byte
    std::function<bool(uint64_t unit,uint64_t body)> destroyBody;};   // bodypool.h: no body another Cliff of the unit had
// One Cliff at the point (the API: no lab gate; the loaded humanload cliff state is required).
bool cliffAt(const discovery::Sampler&,const State&,const spawners::Vec3&,CliffState&,const CliffApi&,const Log&);
bool cliffRelease(const discovery::Sampler&,CliffState&,const CliffApi&,const Log&);
CliffApi nativeCliff(discovery::Sampler&);   // throws when a pin differs

// ---- WW1 fixed guns, shell launchers and airplanes (humanat gun|launcher|plane N X Y Z [yaw]; humanrelease) ----
// Binary (build 13300582): their units' vt[+0x28] is the generic insertion 0x2dcff20 (the first actor whose live byte is
// 0, as for Higgs and Cliff). The fixed gun's initializer 0x32b5e10 reads the setup's locator (+0x48) untested: its
// transform (locator+0x20, through the actor's vt[+0x10] 0x22f8aa0) and, by the locator's vt[+0x108], its unit's body
// data; the shell launcher's update 0x2dfec00 reads actor+0x18 (the locator) untested (+0xc0, VolleyInterval); the
// airplane's 0x2dfeab0 takes it only when it is an airplane locator, else null, and then reads its +0xbc / +0xc0
// untested once the plane's state (+0x2f0) is 1 or 2 (0x2dfeb29, 0x2dfeb60, 0x2dfeba9). So each is inserted with a locator of its class from the file (a gun's must name the
// unit resource at +0xb8; an airplane's is optional), then put at the point: actor+0x28 the place (3 doubles) and +0x40
// the rotation (9 floats), what 0x22f8aa0 writes. Actor vtables: gun 0x3ea6058 (init 0x32b5e10), launcher 0x3e032e0,
// airplane 0x3e036f0 (both init 0x2713fc0 -> 0x2dc9210, ShortInit). Unit vtables: gun 0x3ea61b0, launcher 0x3e03420, airplane
// 0x3e086e0. Locator types: gun 0x4da9030 (FixedGunGameActorUnit +0xb8), launcher 0x4c728b0, airplane 0x4c72c00.
constexpr uint64_t GunUnitVtable=0x3ea61b0,LauncherUnitVtable=0x3e03420,PlaneUnitVtable=0x3e086e0;
constexpr uint64_t GunActorVtable=0x3ea6058,LauncherActorVtable=0x3e032e0,PlaneActorVtable=0x3e036f0;
constexpr uint64_t GunResourceType=0x4da8f70,LauncherResourceType=0x4c727f0,PlaneResourceType=0x4c763b0;
constexpr uint64_t GunLocatorType=0x4da9030,LauncherLocatorType=0x4c728b0,PlaneLocatorType=0x4c72c00,GunLocatorUnit=0xb8;
// ShortInit: DSGameActor's initializer (its vt[+0xb8]); the launcher's and the airplane's vtables reach it through
// DSPlayerGameActor's one-jump thunk 0x2713fc0 in build 13300582 and hold it directly in the Xbox app's build (that
// compile folded the thunk), so their slot is checked with initReaches.
constexpr uint64_t GunInit=0x32b5e10,ShortInit=0x2dc9210,ActorRotation=0x40;
// The code a vtable slot holds is `want` (a pinned-build RVA) itself, or a one-jump thunk to it.
bool initReaches(const discovery::Sampler&,uint64_t slot,uint64_t want);
constexpr uint32_t MaxAt=PoolCeiling;   // actors one line asks for (the pool decides how many fit)
struct Owned {Kind kind=Kind::Gun;uint32_t id=game::GameActor::NoActor;uint64_t actor=0,unit=0,locator=0;Uuid locatorKey{};uint32_t serial=0;};
// A fixed gun's own locator (live sk2: the resident guns have no locator in any file the mod holds; and one shared
// locator would carry one actor id): DSFixedGunGameActorLocator made by the type factory 0x19f4830 (constructor
// 0x32b85f0 in its descriptor's +0x20), counted, one new id as ObjectUUID (+0x8) and OriginalUUID (+0x88), the place
// (+0x20, three doubles) and rotation (+0x38, nine floats) the gun's initializer copies through 0x22f8aa0, and the unit
// resource as FixedGunGameActorUnit (+0xb8, counted): its vt[+0x108] 0x32b7040 finds the unit from it (0x22fac00) and
// the initializer reads that unit's body data. After the insertion its actor id (+0x7c) and live byte (+0x78) are set.
constexpr uint64_t GunLocatorRotation=0x38,GunLocatorConstructor=0x32b85f0;
// A fixed gun's weapon (crash sk4, 2026-11-24, at 0x293a5c1 from the gun's 0x32bf23d): the gun's component reads
// FixedGunWeaponId (+0x100, EDSWeaponId) of its entity resource, DSFixedGunEntityResource (type 0x4da8df0), and asks
// the weapon system for it (0x2919f50) untested. The entity resource is the gun's body data's (+0x38).
constexpr uint64_t GunEntityResourceType=0x4da8df0,GunWeaponId=0x100;
// The weapon ids a gun of this unit resource asks for: its loaded body data's entity resource's FixedGunWeaponId;
// nothing when the body data is not loaded or not a fixed gun's.
std::optional<uint8_t> gunWeapon(const discovery::Sampler&,uint64_t resource);
struct ActorState {std::vector<Owned> owned;uint64_t porter=0,manager=0;uint32_t serialCounter=0;bool world(uint64_t porter,uint64_t manager,bool loaded);};
struct ActorApi {std::function<uint64_t(uint32_t)> find;std::function<bool(uint32_t)> release;
    std::function<bool(uint64_t unit,const spawners::Vec3&,uint64_t locator,uint32_t serial,uint32_t& id)> insert;
    std::function<void(uint64_t at,const void*,size_t)> poke;
    std::function<bool(uint64_t unit,uint64_t body)> destroyBody;   // bodypool.h: no body another machine of the unit had
    std::function<uint64_t(uint64_t resource,const spawners::Vec3&,float yaw)> gunLocator;   // 0: not made
    std::function<void(uint64_t)> destroyLocator;
    std::function<std::optional<double>(double x,double y,double hint)> ground;};   // each machine on the ground under its own point (groundz.h)
// N actors of the loaded kind's unit around the point (a ring of 6 m), each checked and placed; the number made.
// The shell resources the WW1 launcher locators name (live cl2): ds/entities/weapons/projectile_mortar_shell and
// ds/entities/weapons/projectile_poison_gas_shell, by ObjectUUID.
Uuid shellUuid(Shell);
uint32_t actorsAt(const discovery::Sampler&,const State&,uint32_t count,const spawners::Vec3&,float yaw,ActorState&,const ActorApi&,const Log&,Shell shell=Shell::Any,const std::vector<spawners::Vec3>& spots={});
// Every actor made here (of one kind, or all): released and verified; false when one stays.
bool actorsRelease(const discovery::Sampler&,std::optional<Kind>,ActorState&,const ActorApi&,const Log&);
ActorApi nativeActors(discovery::Sampler&,Family);   // throws when a pin differs
// The checks nativeActors and nativeCliff make before any call: "" when the natives they call are the pinned build's
// (or the build's own bytes) and the vtables name them; otherwise which differs.
std::string actorNatives(const discovery::Sampler&,Family);   // insertion, lookup, release, the family's vtable slots
std::string gunLocatorNatives(const discovery::Sampler&);     // the type factory and the gun locator's constructor
std::string cliffNatives(const discovery::Sampler&);          // Cliff's initializer, insertion, lookup, release, vtables
std::string cliffLocatorNatives(const discovery::Sampler&);   // the type factory and Cliff's locator constructor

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
