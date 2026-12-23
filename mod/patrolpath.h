#pragma once
// Mod-owned DSPatrolPath registration, runtime path switching, safe teardown and readback (build 13300582).
// Research: research/patrol-path-registration.md (static, unverified live — lab-gated until verified).
//
// Each walking spawn group (soldiers, MULEs, Demens, friendly MULEs) with a drawn route (move.mode=route) or hold
// (and soldiers on roam/follow, so Reinforce never borrows a world path) owns one registered DSPatrolPath allocated
// on the game heap (0x19d5650 / 0x19d5870), constructed natively (0x2b75360 / 0x2b6d290), and registered in the
// world object registry W = *(image+0x578c120) via 0x1a8d7b0.
//
// Teardown runs in the exact documented order on the game thread while the same world W stands:
//   1. Detach every assigned live actor via MsgDSSetPatrolPath(NULL) (0x22fb870) and verify actor+0x348 == 0;
//      unclaim the path UUID in DSPatrolPathManager (0x2baa3f0). Refuses teardown if a live actor still holds it.
//   2. Remove the path from W via 0x1a95430(W, path, 1) (drops refcount 2 -> 1).
//   3. Clear DSPatrolPathManager's raw-pointer cache via 0x2bc70f0 BEFORE dropping the final reference.
//   4. Drop the mod's final reference via 0x19f5e50(path) (1 -> 0, running ~DSPatrolPath and freeing path + nodes).
//   5. Refill DSPatrolPathManager's cache from W (0x2bc7280), now without the path.
// On a world change (load, Game Over, W tearing down or changed), handles are discarded without native calls.
#include "gamelayout.h"
#include "codepins.h"
#include "discovery.h"
#include "spawnreg.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::patrolpath {
using Vec3 = std::array<double, 3>;
using Uuid = std::array<uint8_t, 16>;
using Log = std::function<void(const std::string&)>;
using Poke = std::function<void(uint64_t at, const void* from, size_t n)>;

// ---- Build 13300582 RVAs and layouts (verified in ds.exe, research/patrol-path-registration.md) ----
constexpr uint64_t WorldRegistrySlot = 0x578c120;
constexpr uint64_t WorldRegistryVtable = 0x3bae880;
constexpr uint64_t WorldRegistryDefer = 0x30;      // int32_t: non-zero defers add/remove
constexpr uint64_t WorldRegistryManagers = 0x58;   // Array<ObjectManager*>: +0x58 i32 count, +0x60 ptr
constexpr uint64_t WorldRegistryTeardown = 0x98;   // uint8_t bool: teardown in progress
constexpr uint64_t ManagerBuckets = 0x58;          // ObjectManager+0x58: Array<TypeBucket> (stride 0x20)
constexpr uint64_t BucketStride = 0x20, BucketType = 0x08, BucketCount = 0x10;

constexpr uint64_t PatrolManagerSlot = 0x7bf3538;  // DSPatrolPathManager*
constexpr uint64_t PatrolManagerCache = 0xa8;      // Array<DSPatrolPath*> (raw pointers!)
constexpr uint64_t ActorManagerSlot = game::GameActorManager::Slot;

constexpr uint64_t GameAlloc = 0x19d5650;          // void*(*)(uint64_t size), 16-byte aligned internally
constexpr uint64_t ObjectRelease = 0x19f5e50;      // void(*)(uint64_t obj)
constexpr uint64_t RegistryAdd = 0x1a8d7b0;        // void(*)(uint64_t W, uint64_t obj, uint32_t activate)
constexpr uint64_t RegistryRemove = 0x1a95430;     // void(*)(uint64_t W, uint64_t obj, uint32_t deactivate)
constexpr uint64_t RegistryContains = 0x1a91c50;   // bool(*)(uint64_t W, uint64_t obj)
constexpr uint64_t PathCtor = 0x2b75360;           // void*(*)(uint64_t path)
constexpr uint64_t PathCtorWrap = 0x2b6d600;       // RTTI factory ctor: void(*)(uint64_t rtti, uint64_t path)
constexpr uint64_t NodeCtorWrap = 0x2b6d290;       // RTTI factory ctor: void(*)(uint64_t rtti, uint64_t node)
constexpr uint64_t ClearCache = 0x2bc70f0;         // void(*)(): resets PM+0xa8/+0xb8 (requires PM != 0)
constexpr uint64_t UpdateCache = 0x2bc7280;        // void(*)(uint8_t flag) (requires PM != 0 && W != 0)
constexpr uint64_t ActorSendMsg = 0x22fb870;       // void(*)(uint64_t M, uint32_t actorId, const void* msg, uint8_t flag)
constexpr uint64_t MsgDtor = 0x19f0360;            // void(*)(void* msg)
// The release's pin (its own bytes on the Xbox build).
const codepins::Table& msgDtorPin();
// The message's release takes the message in rcx on the pinned build and in rdx on the Xbox build (the same function as the boss gauge
// message's: bossmirror.h msgInRdx).
inline bool msgDtorInRdx(const std::string& build) {
#ifndef MUTANT_PATROLPATH_MSGDTOR_RCX
    return build == "xbox";
#else
    (void)build; return false;
#endif
}
constexpr uint64_t ClaimPath = 0x2bbb780;          // void(*)(uint64_t PM, const uint32_t* actorId, uint64_t path)
constexpr uint64_t UnclaimPath = 0x2baa3f0;        // void(*)(uint64_t PM, const uint32_t* actorId, uint64_t path)
// The Xbox build has no UnclaimPath function (inlined into its caller): its body is run from the two functions it calls. Under PM+0xd8
// (an SRWLOCK, exclusive) the claim map at PM+0x78 is searched by the path's 16-byte uuid (path+8) and the entry found is erased.
constexpr uint64_t ClaimMapFind = 0x1b03d10;       // int(*)(void* map, const Uuid* key): index or -1
constexpr uint64_t ClaimMapErase = 0x2bbc0a0;      // void(*)(void* map, int index)
constexpr uint64_t ClaimMap = 0x78, ClaimLock = 0xd8;

// RTTI, vtables and sizes
constexpr uint64_t PathTypeRtti = 0x4c1aa30, PathVtable = 0x3dc4550, PathGetRtti = 0x2b80850, PathDelDtor = 0x2b77150;
constexpr uint64_t NodeTypeRtti = 0x4c1c7d0, NodeVtable = 0x3dc41d8, NodeGetRtti = 0x2b80900, NodeDelDtor = 0x2b77340;
constexpr uint64_t MsgSetPatrolPathVtable = 0x3dba040, MsgSetPatrolGetRtti = 0x2afb490;
constexpr uint64_t PatrolCompVtable = 0x3dc47b0;          // DSPatrolComponent
constexpr uint64_t WarriorPatrolCompVtable = 0x3dc3598;   // DSWarriorPatrolComponent
constexpr uint64_t CliffPatrolCompVtable = 0x3e29a18;     // DSCliffPatrolComponent
constexpr uint64_t RouteStateVtable = 0x3c1bff0;

constexpr uint64_t PathSize = 0xf0, NodeSize = 0xe0;
constexpr uint64_t ObjectUuid = 0x08, RefCount = 0x18;
constexpr uint32_t RefMask = 0x3fffff;
constexpr uint64_t PathPosition = 0x20, PathNodesCount = 0x80, PathNodesCap = 0x84, PathNodesData = 0x88;
constexpr uint64_t PathTypeOffset = 0xa0, PathBackAndForth = 0xa1;
constexpr uint64_t NodePosition = 0x20, NodeMoveType = 0x90;

// Actor and patrol component readback offsets
constexpr uint64_t ActorLive = game::GameActor::Live, ActorLod = game::GameActor::Lod, ActorEntity = game::GameActor::EntityWeak, ActorPatrolPath = 0x348, ActorSavedNode = 0xef8;
constexpr uint64_t EntityBias = game::WeakPtrRTTITarget::Bias, ComponentCount = game::Entity::ComponentCount, ComponentArray = game::Entity::Components;
constexpr uint64_t CompPrimaryRoute = 0x70, CompPoiRoute = 0x78, CompPoiMode = 0x95;
constexpr uint64_t RouteAssigned = 0x08, RouteActive = 0x10, RouteNodeIndex = 0x18;

constexpr size_t MinNodes = 2, MaxNodes = 512, MaxManagers = 128, MaxBuckets = 4096, MaxComponents = 256;
constexpr double MaxCoordinate = 100000.0, MinHoldRadius = 1.5, MinNodeSpacing = 0.1;
constexpr unsigned MaxSwitchRetries = 8;
// A member switched onto our path that reached no new node within StallMs is handed to the forced-destination
// steering (research unknown: whether a camp-less MULE or soldier enters the HTN patrol branch at all).
constexpr uint64_t StallMs = 30000;
// A member whose native patrol never gave a node on our path (nativeVisited unread) is handed over after UnreadStallMs:
// the game's patrol is not running it (live 2026-11-27: spawned MULEs read `node` unread for the whole 30 s, wandered
// toward the porter meanwhile and reached no steered node before the matrix read `visited`).
constexpr uint64_t UnreadStallMs = 5000;
// True when the member's native patrol on our path counts as stalled: watched since `sinceMs` (0: not watched yet),
// and either no node read at all (visited unread) for UnreadStallMs, or no node transition (visited 0) for StallMs. movedMs: when
// it last got MovedM on. Who walks is not stalled, however long the way to the next node is: a leg of 80 m takes over a
// minute, and until 2026-12-24 its walker was turned back to the first node after 30 s (live wu1).
constexpr double MovedM = 3.0;
bool nativeStalled(uint64_t sinceMs, uint64_t nowMs, std::optional<int64_t> visited, uint64_t movedMs = 0);

// The hold leash (behaviour hold with a mod-owned path): the game's patrol walks the group's loop, but an alerted member
// may leave it after the porter (live mx9: an alert soldier 23 m from its hold point). A held member farther than
// move.radius + LeashMarginM from the group's hold point is steered back by the forced destination (as every tick before
// the paths) and left to the game's patrol again once within move.radius (the hysteresis keeps the two from flapping
// at the edge). 2 m: past ArriveM, so a member walking the loop's own nodes (at move.radius) is never leashed by the
// patrol's own overshoot, and small against the matrix's allowance (12 m from the point for move.radius 5: the leash
// starts at 7 m, a 250 ms steering tick at a run adds about a metre). A hold holds whatever the member's awareness
// (aware=alert, or alerted by the game): only move.engage frees it, while the porter is inside that distance.
constexpr double LeashMarginM = 2.0;
// What drives one walking member (hold or route) this tick: the game's patrol on the group's own path, the mod's
// forced-destination steering, or its own AI (engaged: move.engage and the porter inside it).
enum class Drive : uint8_t { Native, Steer, Free };
struct DriveIn {
    bool ownsPath = false;   // the group has a registered mod-owned path (else: forced destination throughout)
    bool hold = false;       // behaviour hold (the leash applies), else a route
    bool stalled = false;    // its native patrol reached no node in StallMs (nativeStalled)
    bool engaged = false;    // move.engage > 0 and the porter inside it
    bool leashed = false;    // last tick's leash state
    double fromHold = 0;     // horizontal distance from the group's hold point
    double radius = 0;       // move.radius
};
struct DriveOut { Drive drive = Drive::Native; bool leashed = false; };
DriveOut drive(const DriveIn&);
const char* driveName(Drive);
// The forced-destination patrol for a member of a group with a mod-owned path: the path's own points (each member a
// little apart on a route, spawnreg::routePatrol), so its node indices are the native patrol's; it goes on from the
// native node it was walking to (when read and in range) instead of starting again at node 0.
spawnreg::Patrol steerPatrol(const std::vector<Vec3>& points, spawnreg::RouteMode, size_t member, size_t count, std::optional<int32_t> nativeNode);

// EDSPatrolPathType (0x4c18e90): 0=None, 1=Mule, 2=MuleVehicle, 3=Warrior, 4=Cliff
enum class PathType : uint8_t { None = 0, Mule = 1, MuleVehicle = 2, Warrior = 3, Cliff = 4 };
const char* typeName(PathType);

struct Gate {
    bool lab = false;          // puppet_probe && command files (lab-only while unverified live)
    bool gameThread = false;   // game thread only
    bool loaded = false;       // settled loaded world (not loading, not Game Over)
    bool release = false;      // true in COOP_RELEASE builds (always refused there)
    uint64_t worldRegistry = 0;
    uint64_t manager = 0;
    uint64_t porter = 0;
};
// Empty when mod-owned patrol path registration is allowed, else why refused.
std::string refusal(const Gate&);

struct Spec {
    PathType type = PathType::Mule;
    std::vector<Vec3> points;
    bool backAndForth = false;
    bool once = false;
};

// Small 4-node default loop around `at` for hold (and soldier spawn paths without a drawn route).
std::vector<Vec3> buildHoldPoints(const Vec3& at, double radius);
// Snap points to ground (if ground callback set) and drop consecutive duplicates closer than MinNodeSpacing.
std::vector<Vec3> preparePoints(std::vector<Vec3> points, const spawnreg::GroundFn& ground = {});

struct Api {
    std::function<uint64_t(uint64_t size)> alloc;
    std::function<void(uint64_t ptr)> free;
    std::function<void(uint64_t path)> constructPath;
    std::function<void(uint64_t node)> constructNode;
    std::function<void(uint64_t obj)> releaseObject;
    std::function<void(uint64_t worldReg, uint64_t obj, uint32_t activate)> registryAdd;
    std::function<void(uint64_t worldReg, uint64_t obj, uint32_t deactivate)> registryRemove;
    std::function<bool(uint64_t worldReg, uint64_t obj)> registryContains;
    std::function<void()> clearCache;
    std::function<void(uint8_t flag)> updateCache;
    std::function<void(uint32_t actorId, uint64_t path)> sendPatrolPath;   // MsgDSSetPatrolPath via 0x22fb870
    std::function<void(uint32_t actorId, uint64_t path)> claimPath;        // 0x2bbb780 (optional)
    std::function<void(uint32_t actorId, uint64_t path)> unclaimPath;      // 0x2baa3f0 (optional)
    std::function<uint64_t(uint32_t actorId)> findActor;                   // 0x22fa980
    Poke poke;
};

// The checked prologues of every game function the native adapter calls (each with its Xbox bytes), and the Xbox build's two map
// functions for the unclaim.
const codepins::Table& pinTable();
const codepins::Table& xboxUnclaimPins();
// The unclaim on a build with no UnclaimPath function: the same steps the game's inlined copy runs (lock the manager's claim lock,
// find the path's uuid in its claim map, erase the entry found, unlock). Nothing is erased when the uuid is not in the map.
struct UnclaimOps {
    std::function<void(uint64_t lock)> lock, unlock;
    std::function<int(uint64_t map, const Uuid& key)> find;
    std::function<void(uint64_t map, int index)> erase;
};
void unclaimByUuid(uint64_t manager, const Uuid& key, const UnclaimOps& ops);
// Native adapter (Windows only): verifies every pinned prologue and vtable; throws on mismatch or off Windows.
Api native(const discovery::Sampler&);

struct OwnedPath {
    uint32_t groupKey = 0;
    uint64_t address = 0;
    mod::ImageBase base = {};         // image base (readMemberPatrol's vtable checks)
    uint64_t worldRegistry = 0;
    uint64_t manager = 0;
    uint64_t porter = 0;
    Uuid uuid{};
    std::vector<uint64_t> nodes;
    std::vector<Vec3> points;
    PathType type = PathType::Mule;
    bool backAndForth = false;
    bool once = false;
    bool claimed = false;
    bool toldHeld = false;     // the deferred-teardown line was logged once
    std::vector<uint32_t> assignedActors;
    std::map<uint32_t, unsigned> switchRetries;
    std::set<uint32_t> onceFinished;
};

// Pure per-member patrol state read from game memory via guarded Sampler reads.
struct MemberPatrol {
    bool readable = false;
    uint64_t actorPath = 0;    // DSMuleGameActor+0x348
    uint64_t compPath = 0;     // DSPatrolComponent active RouteState (+0x10 else +0x08)
    uint64_t activePath = 0;   // compPath when non-null, else actorPath
    std::optional<int32_t> node; // current node index (>= 0) from DSPatrolComponent or actor+0xef8
    bool poi = false;
};
MemberPatrol readMemberPatrol(const discovery::Sampler&, mod::ImageBase base, uint64_t actor);

// Total registered DSPatrolPath objects in W (pure guarded read of W+0x58 -> ObjectManager+0x58 TypeBuckets).
std::optional<int64_t> countRegisteredPaths(const discovery::Sampler&, mod::ImageBase base);

// Tracks distinct patrol nodes reached per actor, one counter per member whatever walked it there: the game's patrol on
// our path (observe: node transitions, not the initial target) and the forced-destination fallback (steered: the node
// its Patrol just advanced past). The same node reached both ways counts once (the indices are the path's own,
// steerPatrol). nativeVisited counts the game's patrol alone (the stall check: steering must not hide a dead patrol).
class VisitTracker {
public:
    void observe(uint64_t actor, int32_t node);
    void steered(uint64_t actor, int32_t node);
    std::optional<int64_t> visited(uint64_t actor) const;
    std::optional<int64_t> nativeVisited(uint64_t actor) const;   // unread until the game's patrol gave a node
    void clear() { byActor_.clear(); }
    void erase(uint64_t actor) { byActor_.erase(actor); }
private:
    struct Entry { int32_t last = -1; std::set<int32_t> reached, native; };
    std::map<uint64_t, Entry> byActor_;
};

class Store {
public:
    // World change / load / Game Over: discards stale path handles without native calls. True when any were discarded.
    bool world(uint64_t worldRegistry, uint64_t manager, uint64_t porter, bool loaded, const Log&);
    // Creates and registers a mod-owned DSPatrolPath for groupKey. Returns its address, or 0 with `why` (and records fallback).
    uint64_t create(const discovery::Sampler&, mod::ImageBase base, uint32_t groupKey, const Spec&, const Gate&, const Api&, const Log&, std::string& why);
    // Switches a live actor onto groupKey's owned path via MsgDSSetPatrolPath (and optional manager claim).
    bool assign(const discovery::Sampler&, uint32_t groupKey, uint32_t actorId, uint64_t expectedActor, const Gate&, const Api&, const Log&);
    // Sends MsgDSSetPatrolPath(NULL) to every assigned actor that still holds groupKey's path (actor+0x348 or its patrol
    // component's route; an id the game gave to another actor since holds neither and is left alone). True when none
    // holds it afterwards.
    bool detachGroup(const discovery::Sampler&, uint32_t groupKey, const Gate&, const Api&, const Log&);
    // Runs the documented 4-step teardown for groupKey's path (detach/verify -> unclaim -> registryRemove -> clearCache -> releaseObject).
    // Returns true when groupKey no longer holds a registered path (either torn down, discarded on world change, or absent).
    bool teardownGroup(const discovery::Sampler&, mod::ImageBase base, uint32_t groupKey, const Gate&, const Api&, const Log&);
    // Marks a group as finished in `once` mode for one actor (detaches that actor so it stops at the final node).
    bool finishOnce(const discovery::Sampler&, uint32_t groupKey, uint32_t actorId, const Gate&, const Api&, const Log&);
    // Detaches one live actor from groupKey's path (MsgDSSetPatrolPath(NULL)) when it holds it (actor+0x348): a follow
    // member given the path only to start a walk (spawnreg::Unstick::Release). True when it no longer holds it.
    bool release(const discovery::Sampler&, uint32_t groupKey, uint32_t actorId, const Gate&, const Api&);

    const OwnedPath* forGroup(uint32_t groupKey) const;
    OwnedPath* forGroupMut(uint32_t groupKey);
    bool isOurs(uint64_t pathAddress) const;
    std::string fallbackReason(uint32_t groupKey) const;
    void recordFallback(uint32_t groupKey, const std::string& why) { fallbacks_[groupKey] = why; }
    void forgetFallback(uint32_t groupKey) { fallbacks_.erase(groupKey); }
    size_t count() const { return paths_.size(); }
    // Since resetCounts (the matrix's mreset): paths registered, paths torn down natively, discarded on a world change.
    size_t made() const { return made_; }
    size_t torn() const { return torn_; }
    size_t discarded() const { return discarded_; }
    void resetCounts() { made_ = torn_ = discarded_ = 0; }
    std::vector<uint32_t> groupKeys() const;
    // Classifies a member's read patrol path for mstate (`path=`): nullopt unread, "none", "ours", "game".
    std::optional<std::string> ownerLabel(const MemberPatrol&) const;
private:
    Uuid nextUuid();
    std::map<uint32_t, OwnedPath> paths_;
    std::map<uint32_t, std::string> fallbacks_;
    uint64_t worldReg_ = 0, manager_ = 0, porter_ = 0;
    uint64_t seq_ = 1;
    size_t made_ = 0, torn_ = 0, discarded_ = 0;
};
}
