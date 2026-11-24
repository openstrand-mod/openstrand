#pragma once
// Ordinary BTs (gazers, catcher jellyfish, hands) in the open world, build 13300582 (RVAs, image base 0x140000000).
// Evidence, unknowns and the live probe sequence: mod/game_offsets.md, "Ordinary BTs in the open world".
// In development, 2026-11-24: game-free tests only.
//
// C++ API (Strandbox, jobs): one Holder per owner; place(), spawn(), releaseAll(), drop() and tick() on the game thread,
// with a Gate whose `job` is set (the caller supplies the world conditions). The lab commands below (`puppet.cargo`,
// stamped "VERB ARGS... STAMP") go through run() and need `puppet_probe` instead.
//
//   btinv                                      read only: gazer manager G=*(image+0x7bebec0) (timefall byte +0x238,
//                                              sampled pos +0x118, live ids +0x78, registered BT areas +0x320, active
//                                              +0x330), each registered area (vtable, reflected type, Scene-derived by
//                                              type-id range on 0x4b297f0, position +0x20, radius +0x22c, byte +0x29b,
//                                              UUID +0x98, objects Location/UUID when Scene-derived), the inferred hunter
//                                              manager H=*(image+0x7becbd0) (+0x140 crowd), jellyfish manager
//                                              J=*(image+0x7becbc0), the actor manager's gazer (0x3da58a8) and jellyfish
//                                              (0x3da81d8) units (vt[+0x28], vt[+0x38], pool/live/realized, resource R,
//                                              R+0x24, R+0x38 body stream, a free actor's vt[+0xb8]), streaming map
//                                              holders, catcher cleared spheres and this module's state.
//   btarea X Y Z RADIUS [density] [move]       the game's own timed, non-saved rain influence (0x2e14f60 on
//                                              W=*(image+0x7bf83b8), keyed by this Holder, renewed every 15 s in the same
//                                              settled world) at (X, Y, Z) with RADIUS (10..500 m). Refused inside a
//                                              catcher cleared sphere (the weather map reads clear there) and while this
//                                              Holder has an area. Inside a registered BT area the rain activates it (live
//                                              2026-11-12); no area object is written. `move` (relocating a registered
//                                              area) is refused: not verified. `density` N: N gazers on a ring inside
//                                              RADIUS, as btat gazer.
//   btarea_state                               read only: this Holder's area and actors, G+0x238 and the active areas.
//   btarea_drop                                releases the actors btarea made (same world) and expires this Holder's
//                                              rain influence (lifetime 0.05 s on its owner key).
//   btat gazer|jellyfish|hands X Y Z           one BT at (X, Y, Z) with no locator through the unit's insertion
//                                              vt[+0x28] (0x2dcff20 for both units, read in ds.exe). The setups
//                                              (gazer vt[+0xb8] 0x2994b40, jellyfish 0x29aad00) test the locator for null
//                                              (game_offsets.md). Needs a free pool slot and a loaded body stream (R+0x38).
//                                              For gazers R+0x24 (MaxEntityCount, read by the gazer unit at every
//                                              realization through 0x22f78f0) is raised by one per owned gazer and put back
//                                              when the last one is released. `hands` (or `hunter`) is refused: not
//                                              verified (no hunter crowd spawn call is known). `force` is accepted and
//                                              ignored (older command files).
//   btrelease                                  releases every owned actor through 0x22fbd10 and checks the native lookup
//                                              0x22fa980 == 0 and actor+0x20 == 0.
//
// World change (a load, Game Over, another porter or manager): forgets the area and every owned actor id without a
// write or a release (they name other objects in the new world).
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::btareas {
using Vec3=std::array<double,3>;
using Uuid=std::array<uint8_t,16>;
using Log=std::function<void(const std::string&)>;

// ---- Pinned build 13300582 RVAs and offsets (from game_offsets.md) ----
// Managers.
constexpr uint64_t GazerManagerSlot=0x7bebec0;
constexpr uint64_t HunterManagerSlot=0x7becbd0;
constexpr uint64_t JellyfishManagerSlot=0x7becbc0;
constexpr uint64_t CatcherManagerSlot=0x7bee060;
constexpr uint64_t ActorManagerSlot=0x7bbb8c0;
constexpr uint64_t WeatherStateSlot=0x7bf83b8;
constexpr uint64_t StreamManagerSlot=0x7ae90e0;

// Gazer manager G = *(image+0x7bebec0): live gazer ids +0x78/+0x80, sampled pos +0x118, timefall byte +0x238,
// registered BT areas +0x320/+0x328, active BT areas +0x330/+0x338 (rebuilt every frame).
constexpr uint64_t GazerLiveIds=0x78,GazerLiveIdArray=0x80,GazerSampledPos=0x118,GazerTimefall=0x238;
constexpr uint64_t GazerAreas=0x320,GazerAreaArray=0x328,GazerActiveAreas=0x330,GazerActiveAreaArray=0x338;
// Area object A (matches Scene layout: position +0x20, OriginalUUID +0x98, objects ref +0x158, stream +0x220,
// ActivationRadius +0x22c, byte +0x29b, active state +0x2e8).
constexpr uint64_t AreaPosition=0x20,AreaUuid=0x98,AreaObjectsRef=0x158,AreaStream=0x220,AreaRadius=0x22c,AreaFlag=0x29b,AreaActive=0x2e8;
// Scene reflection descriptor (base class for type-id range check: u16 id +0x0, u16 range +0x2).
constexpr uint64_t SceneTypeDesc=0x4b297f0,SceneClass=0x3d161d0,SceneResourceClass=0x3d15558;
constexpr uint64_t TypeIdOffset=0x0,TypeRangeOffset=0x2;

// Hunter manager H = *(image+0x7becbd0) (inferred by its use): +0x140 non-zero while a hunter crowd ("hands") is up.
constexpr uint64_t HunterCrowd=0x140;

// Actor manager M = *(image+0x7bbb8c0): units +0x440/+0x448.
constexpr uint64_t Units=0x440,UnitArray=0x448;
constexpr uint64_t GazerUnitVtable=0x3da58a8,JellyfishUnitVtable=0x3da81d8;
constexpr uint64_t UnitFirst=0x30,UnitPool=0x40,UnitActors=0x48,UnitResource=0x80;
constexpr uint64_t UnitInsertSlot=0x28,UnitKindSlot=0x38;
constexpr uint64_t ResourcePool=0x20,ResourceEntities=0x24,ResourceBodyStream=0x38,ResourceUuid=0x40;
// DSGazerGameActorUnitResource (reflection): DefaultConfig +0x58, StrayConfig +0x60, DefaultActivationCondition +0x68.
// A gazer whose config is StrayConfig is a stray gazer (flag bit 20): the gazer unit's update releases it (0x29978b1..
// 0x29978e2 while the global byte *(image+0x7bf6e88)+8 bit 3 is set, 0x29978f0..0x299790e once dead and without a body).
constexpr uint64_t GazerDefaultConfig=0x58,GazerStrayConfig=0x60;
constexpr uint64_t ActorId=0x8,ActorLocator=0x18,ActorLive=0x20,ActorLod=0x24,ActorPos=0x28,ActorBody=0x68,ActorSetupSlot=0xb8;
// Live gazer state (game_offsets.md "BTs: what destroys a gazer"): life +0x180 (float), detection byte +0x1a8, flags
// +0x1b4 (bit 3 dead, bit 20 a gazer made for the moment).
constexpr uint64_t GazerLife=0x180,GazerDetect=0x1a8,GazerFlags=0x1b4;

// Catcher manager C = *(image+0x7bee060): cleared spheres +0xa8/+0xb0 (4 floats: x, y, radius, seconds), territories +0x308.
constexpr uint64_t ClearedCount=0xa8,ClearedArray=0xb0,TerritoryCount=0x308;

// Streaming manager SM = *(image+0x7ae90e0): Location map at +0xa0 (buckets, stride 0x28) / +0xac (count).
constexpr uint64_t StreamMap=0xa0,StreamMapSize=0xac,BucketSize=0x28,BucketCount=0x18,BucketEntries=0x20;
constexpr uint64_t EntryUuid=0x10,EntryObject=0x20,EntryLinks=0x28;
constexpr uint64_t CollectionClass=0x3ba7b40,CollectionCount=0x38,CollectionArray=0x40;

// Pinned native functions (16- or 32-byte prologues checked before any call).
constexpr uint64_t WeatherRainFn=0x2e14f60,WeatherClearFn=0x2e14fa0;
constexpr uint64_t GenericInsertFn=0x2dcff20,ActorByIdFn=0x22fa980,ActorReleaseFn=0x22fbd10;
// The actors' setups vt[+0xb8], read in ds.exe: each tests the locator for null (game_offsets.md, "Ordinary BTs in the
// open world"). btat refuses a unit whose free actor has another setup.
constexpr uint64_t GazerSetupFn=0x2994b40,JellyfishSetupFn=0x29aad00;

// Bounds & limits.
// Read bounds (sanity, not caps): the unit pools themselves limit how many BTs exist.
constexpr uint32_t NoActor=0x1fffff,MaxUnits=1024,MaxPool=8192,MaxAreas=256,MaxCleared=256,MaxDensity=MaxPool;
constexpr double MaxCoordinate=100000.0;
constexpr float MinRadius=10.f,MaxRadius=500.f,RainLifetime=45.f,RainExpire=0.05f;
constexpr uint64_t RenewMs=15000;

// ---- Commands ----
enum class Verb:uint8_t { Inv, Area, AreaState, AreaDrop, At, Release };
enum class Kind:uint8_t { Gazer, Jellyfish, Hands };
const char* kindName(Kind);

struct Command {
    Verb verb=Verb::Inv;
    Kind kind=Kind::Gazer;
    Vec3 at{};
    float radius=0.f;
    uint32_t density=0;
    bool move=false;     // btarea: asks to relocate a registered BT area; always refused (not verified)
    bool force=false;    // accepted and ignored (older command files)
};
bool isCleanup(Verb);
std::optional<Command> parse(const std::string& line,const std::string& stamp);

// Gate: lab (`puppet_probe` + command files) or job (a Strandbox/job caller), game thread, settled loaded world, plus
// inWorld/!inEvent/!riding for the commands that make something. Read-only (`btinv`, `btarea_state`) and cleanup
// (`btarea_drop`, `btrelease`) need only lab or job, the thread and a loaded world.
struct Gate {
    bool lab=false,thread=false,loaded=false,inWorld=false,inEvent=false,riding=false,job=false;
};
std::string refusal(const Gate&,Verb);

// ---- Type-id range & prologue checks ----
// Reads vt[0]'s `lea rax,[rip+disp32]; ret` (48 8d 05 .. c3) without executing game code; returns RVA or 0.
uint64_t reflectedType(const discovery::Sampler&,uint64_t object);
// Matches exact type OR derived subclass via the game's [baseId, baseId + baseRange] u16 descriptor range.
bool isDerivedFrom(const discovery::Sampler&,uint64_t object,uint64_t baseTypeRva);
// Pinned code checks.
bool weatherPins(const discovery::Sampler&);
bool actorPins(const discovery::Sampler&);

// ---- Read-only state snapshots ----
struct BtAreaInfo {
    uint64_t address=0,vtable=0,typeRva=0;
    bool sceneDerived=false,active=false;
    Vec3 position{};
    float radius=0.f;
    uint8_t flag=0;
    Uuid uuid{};
    // Populated when sceneDerived is true.
    uint8_t stream=0,sceneActive=0;
    std::string objectsLocation;
    Uuid objectsUuid{};
};
struct BtUnitInfo {
    Kind kind=Kind::Gazer;
    uint64_t unit=0,vtable=0,typeRva=0,insertRva=0,kindFnRva=0,resource=0,resourceVtable=0,resourceTypeRva=0;
    uint32_t first=0,pool=0,live=0,realized=0,maxInstances=0,maxEntities=0;
    Uuid resourceUuid{};
    uint8_t streamFlags=0;
    uint64_t bodyObject=0;
    std::string bodyLocation;
    Uuid bodyUuid{};
    uint64_t firstActor=0,firstActorVtable=0,firstActorSetupRva=0;
    uint64_t freeActor=0,freeActorVtable=0,freeActorSetupRva=0;
};
struct Snapshot {
    bool readable=false;
    uint64_t gazerManager=0,gazerManagerVtable=0,gazerManagerType=0;
    uint8_t timefall=0;
    Vec3 sampledPos{};
    int32_t liveGazerIds=0;
    std::vector<BtAreaInfo> areas;
    uint64_t hunterManager=0,hunterManagerVtable=0,hunterManagerType=0,hunterCrowd=0;
    uint64_t jellyfishManager=0,jellyfishManagerVtable=0,jellyfishManagerType=0;
    uint64_t actorManager=0;
    std::vector<BtUnitInfo> units;
    uint64_t catcherManager=0;
    uint32_t territories=0;
    std::vector<std::array<float,4>> clearedSpheres;
    uint64_t weatherState=0;
};
Snapshot readSnapshot(const discovery::Sampler&);
// True when (x, y) lies inside any catcher cleared sphere (weather reads clear there; rain wakes no BTs).
bool inClearedSphere(const std::vector<std::array<float,4>>& spheres,const Vec3& at);

// ---- Native adapter ----
struct Api {
    // Timed rain influence on W = *(image+0x7bf83b8) keyed by `owner` (non-null: the save writer skips it; the same
    // owner updates its own record).
    std::function<bool(const Vec3& at,float radius,float lifetime,uint64_t owner)> rain;
    // A guarded write (the gazer resource's R+0x24 raise and its give-back).
    std::function<bool(uint64_t at,const void* from,size_t n)> poke;
    // Pinned actor calls: 0x2dcff20(unit, setup, &outId), 0x22fa980(M, id), 0x22fbd10(M, &id). config: the setup's
    // +0x58 (a gazer's DefaultConfig R+0x58, so it is not a stray gazer; 0 for the jellyfish).
    std::function<bool(uint64_t unit,const Vec3& at,uint64_t config,uint32_t& outId)> insert;
    std::function<uint64_t(uint32_t id)> findActor;
    std::function<bool(uint32_t id)> releaseActor;
};
#ifdef _WIN32
Api nativeApi(discovery::Sampler&);
#endif

// ---- Owned runtime state ----
struct OwnedActor {
    uint32_t id=NoActor;
    Kind kind=Kind::Gazer;
    uint64_t actor=0,unit=0,resource=0;
    Vec3 at{};
    bool fromArea=false;
};
struct ActiveArea {
    bool active=false;
    Vec3 at{};
    float radius=0.f;
    uint32_t density=0;
    uint64_t lastRenewMs=0;
    uint64_t gazerManager=0,weatherState=0;
    // The registered BT area that covers the point (0: none); never written.
    uint64_t area=0,areaVtable=0;
    Uuid areaUuid{};
};
// The gazer resource's MaxEntityCount (R+0x24) as this Holder raised it: put back to `original` when the last owned
// gazer is released, only while it still reads `written`; forgotten without a write on a world change.
struct EntityRaise { uint64_t resource=0; uint32_t original=0,written=0; };

class Holder {
public:
    bool run(const discovery::Sampler&,uint64_t porter,uint64_t nowMs,const Command&,const Gate&,const Api&,const Log&);
    void tick(const discovery::Sampler&,uint64_t porter,uint64_t nowMs,const Gate&,const Api&,const Log&);
    // The typed API (Strandbox, jobs): the same work as the lab commands, without parsing.
    bool place(const discovery::Sampler&,uint64_t porter,uint64_t nowMs,const Vec3& at,float radius,uint32_t density,const Gate&,const Api&,const Log&);
    bool spawn(const discovery::Sampler&,uint64_t porter,uint64_t nowMs,Kind,const Vec3& at,const Gate&,const Api&,const Log&);
    bool releaseAll(const discovery::Sampler&,uint64_t porter,uint64_t nowMs,const Gate&,const Api&,const Log&);
    bool drop(const discovery::Sampler&,uint64_t porter,uint64_t nowMs,const Gate&,const Api&,const Log&);
    uint64_t ownerKey() const {return reinterpret_cast<uint64_t>(&area_);}
    const EntityRaise& raise() const {return raise_;}

    bool areaActive() const {return area_.active;}
    const ActiveArea& area() const {return area_;}
    const std::vector<OwnedActor>& owned() const {return owned_;}
    unsigned rainRenewals() const {return rainRenewals_;}
    unsigned worldResets() const {return worldResets_;}
private:
    bool checkWorld(const discovery::Sampler&,uint64_t porter,bool loaded,const Log&);
    bool spawnOne(const discovery::Sampler&,const Snapshot&,Kind,const Vec3&,bool fromArea,const Api&,const Log&);
    void raiseEntities(const discovery::Sampler&,const BtUnitInfo&,const Api&,const Log&);
    void lowerEntities(const discovery::Sampler&,const Api&,const Log&);
    bool releaseLedger(const discovery::Sampler&,bool areaOnly,const Api&,const Log&);
    std::string stateText(const discovery::Sampler&) const;

    uint64_t porter_=0,gazerManager_=0,actorManager_=0;
    ActiveArea area_;
    std::vector<OwnedActor> owned_;
    EntityRaise raise_;
    unsigned rainRenewals_=0,worldResets_=0;
};
// ---- The hands: the game's own hunter crowd at a point (game_offsets.md "The hands: the hunter crowd request") ----
// Read in ds.exe (2026-11-25): 0x29b8b50(H, const double* place, float radius, bool) is the hunter crowd request: under
// H's lock (+0x128), with no crowd held (H+0x158) it makes one (0x29b9180, an actor id from the actor manager's
// vt[+0x40]) and keeps a reference at +0x158, then queues a world task (0x29b7460, a ground cast in the physics world)
// that brings it to the place. Its one caller, 0x2a9f880 (a BT catch's state), asks it with the catch's place, radius
// 45 and a flag, unless a titan's fight runs. 0x29b99c0(H) gives the crowd back (the held reference released with
// message 0x7b6ce2af). handsAt asks for a crowd at the point when none is held; handsRelease gives it back. Not run live.
constexpr uint64_t HuntersRequest=0x29b8b50,HuntersDismiss=0x29b99c0,HuntersHeld=0x158;constexpr float HuntersRadius=45;
constexpr std::array<uint8_t,16> HuntersRequestBytes{{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x80,0x00}};
constexpr std::array<uint8_t,16> HuntersDismissBytes{{0x40,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x63,0x76,0x5a,0x02,0x48,0x33,0xc4}};
// Live hw3 (2026-11-25): in the game's own chain (the porter walking into gazers) the crowd that comes is attached at
// H+0x140 (the weak link to an object of the class the request keeps at +0x158), with +0x158 empty, and the manager's
// +0x18..+0x2c then follow the porter; after our request +0x140 stayed empty. So handsAt attaches the crowd it asked for:
// H+0x140 pointed at the kept object the engine's way (weakSet: unlink 0x191c810, store, link 0x191c790), and
// handsRelease points it back to nothing before the give-back. Whether that brings the hands is the live question.
constexpr uint64_t HuntersAttached=0x140,WeakLinkFn=0x191c790,WeakUnlinkFn=0x191c810;
constexpr std::array<uint8_t,16> WeakLinkBytes{{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x74}};
constexpr std::array<uint8_t,16> WeakUnlinkBytes{{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x0f}};
struct HandsApi {std::function<void(uint64_t manager,const Vec3&,float radius,bool flag)> request;std::function<void(uint64_t manager)> dismiss;
    std::function<void(uint64_t ref,uint64_t target)> weakSet;};
uint64_t huntersAttached(const discovery::Sampler&);   // H+0x140 (0: none, or no manager)
std::string handsPins(const discovery::Sampler&);
uint64_t huntersHeld(const discovery::Sampler&);   // H+0x158 (0: no crowd, or no manager)
bool handsAt(const discovery::Sampler&,const Vec3&,const Gate&,const HandsApi&,const Log&);
bool handsRelease(const discovery::Sampler&,const Gate&,const HandsApi&,const Log&);
HandsApi nativeHands(const discovery::Sampler&);   // throws when a pin differs (Windows)

// ---- A hunting gazer brought to the porter (lab; game_offsets.md "hw3's gazer lines") ----
// Live hw3/hw4: the gazer that finds the porter is one of a registered BT area's own in its hunting state (+0x24 2, its
// references +0x68/+0x70/+0x78 set by the area), coming to him; at about 2 m the game's chain runs (the crowd attached
// at H+0x140, the porter caught). What puts a gazer in that state is not read, so huntNear takes the nearest live gazer
// already hunting (within HuntReach on the ground) and puts its place (+0x28, kept also at +0xe8 and +0x168) HuntGap
// metres from the porter, at his height, through `poke`; the rest is the game's. Refused when none hunts.
constexpr uint64_t GazerState=0x24,GazerPlaceCopy=0xe8,GazerPlaceCopy2=0x168;constexpr uint32_t GazerHunting=2;
constexpr double HuntReach=300,HuntGap=2;
struct Hunter {uint64_t actor=0;double distance=0;Vec3 at{};};
std::optional<Hunter> nearestHunter(const discovery::Sampler&,const Vec3& porter);
bool huntNear(const discovery::Sampler&,const Vec3& porter,const Gate&,const std::function<void(uint64_t at,const void*,size_t)>& poke,const Log&);
// The registered BT area holding a point (the gazer manager's list G+0x320/+0x328: place +0x20, radius +0x22c), on the
// ground: hands need one (its gazers hunt). 0 when none.
uint64_t registeredAreaAt(const discovery::Sampler&,const Vec3&);
// Hands on demand (live hn1: a hunting gazer brought to 2 m of the porter, the game's own chain then sent its hands, caught
// him, freed him). Inside a registered BT area only; the nearest gazer in its hunting state (within 300 m of the point) is
// moved to 2 m of the point. NoArea / NoHunter are honest refusals (NoHunter: the registry waits and asks again).
enum class HandsCall:uint8_t {Moved,NoArea,NoHunter,Refused};
struct HandsResult {HandsCall call=HandsCall::Refused;uint64_t actor=0;std::string why;};
inline const char* HandsNoArea="hands need a BT area: place them inside a registered BT area";
inline const char* HandsNoHunter="needs a hunting gazer: the area's gazers start hunting once the porter is noticed in an active BT area";
HandsResult handsByHunter(const discovery::Sampler&,const Vec3& at,const Gate&,const std::function<void(uint64_t at,const void*,size_t)>& poke,const Log&);
// While the hands last: the gazer still live and hunting, or the game's crowd attached (H+0x140).
bool handsGoing(const discovery::Sampler&,uint64_t actor);
}
