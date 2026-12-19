#pragma once
// The perception stimulus of another player's body (D3 stage 1; perceive.h for the rules, research/enemy-perceive.md for the
// reading of the game). An enemy sees a Sam through a visual stimulus: a node in the AI manager's visual pool (mgr+0x80) that
// names an AI agent (entity+0x170), the resource that says how it looks to a sensor, a place, a velocity and a GameActorID.
// The visual sensor (0x2e4f220) walks the live list and pushes every node the classifier (0x2e5fa40) accepts: a node whose
// id has type 0 (Player) counts as a player, whichever entity its agent belongs to. Another player's drawn body has an agent
// but no node, so no enemy ever looked at it; this makes one, with this game's own Sam's resource and his id.
//
// The nodes are the game's: made and removed with its own calls (0x25249a0, 0x254ce00) under its pool lock, never freed
// by the mod. A node names an agent, which goes away with the body, so a node is released in two steps before that can
// happen (as Stranded Together's probe found out the hard way): step 1 makes it invisible (multiplier 0, id "no actor", off
// byte, agent cleared by a compare-exchange), step 2 two ticks later removes it. Any thread may call removing() from the
// RemoveEntityNow detour: it does step 1 for a body the game is about to free, with atomic stores only.
//
// Everything that writes the game sits behind the key `group_enemy_perceive_apply` (off until proven live). Pins, as codepins.h.
// Game thread, except where marked.
#include "codepins.h"
#include "discovery.h"
#include "perceive.h"
#include <array>
#include "gamelayout.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
namespace mod::perceive::stim {
// Build 13300582, RVAs (research/enemy-perceive.md for the reading; game_offsets.md for the verdicts).
constexpr uint64_t ManagerGlobal=game::AIManagerGame::Slot;   // [image+] the AI manager
constexpr uint64_t PoolOff=0x80,PoolCountOff=0x1a010,LiveOff=0x88,ThreadSafeOff=0x3c398,PoolLockOff=0x1a020;   // manager+: the visual pool, its live list head, the thread-safe copy list, the pool's lock (pool+)
constexpr uint64_t Create=0x25249a0,Remove=0x254ce00,RefGet=0x1dde990,RemoveEntityNow=0x237b390,ProcessSensorResults=0x2e8daf0;
constexpr uint64_t RegistryGlobal=game::GameActorManager::Slot,LocalIdSlot=0x40;   // the actor registry: vt+0x40 gives the local player's GameActorID
// The stimulus (node 0xd0): +0x08 resource, +0x10 agent, +0x18/+0x30/+0x48 place (f64[3]; the sensor's cone reads +0x48), +0x80 life
// (the resource's duration; -1 for ever), +0x84 off byte, +0x88 GameActorID, +0x90 velocity f32[4], +0xa4 visibility multiplier,
// +0xc0 prev, +0xc8 next in the live list. The thread-safe copies (manager+0x3c398) have the same fields.
constexpr uint64_t SRes=0x08,SAgent=0x10,SPlace0=0x18,SPlace1=0x30,SPlace2=0x48,SOff=0x84,SId=0x88,SVel=0x90,SMul=0xa4,SNext=0xc8;
constexpr uint64_t AgentVtEntityOf=0x10;   // agent vtable slot that returns the agent's entity
constexpr uint32_t NoActor=0x1fffff;
constexpr uint64_t EntityAgent=0x170,SamResourceRef=0x58,RefResource=0x3b0,ResourceLife=0x2c,ResourceHeight=0x4c;   // entity+; porter+0x58 is a streaming ref whose object +0x3b0 is the resource; resource+0x2c life (Duration), +0x4c HeightOffset, one f32 and the last member: the resource is 0x50 bytes
constexpr unsigned ListCap=600;
constexpr uint64_t ParkTicks=2;               // step 2 runs this many ticks after step 1
// Pinned first bytes of the game's functions (checked before any use).
constexpr uint8_t CreatePin[16]={0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57};
constexpr uint8_t RemovePin[16]={0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0x80,0xba,0x84,0x00,0x00,0x00};
constexpr uint8_t RefGetPin[16]={0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x33,0xc9,0x89};
constexpr uint8_t RemoveEntityPin[12]={0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55};
constexpr int16_t RefGetXboxPin[16]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x48,0x8b,0x18,0x48,0x85,0xdb,0x74};   // the Xbox build's own (recompiled) copies
constexpr int16_t SensorResultsXboxPin[17]={0x4c,0x8b,0xdc,0x55,0x57,0x48,0x8d,0x6c,0x24,0x88,0x48,0x81,0xec,0x78,0x01,0x00,0x00};
// The five functions' pins, [3] and [4] being the detours' (perceive_hook.cpp). Create, Remove and RemoveEntityNow have the same leading
// bytes on the Xbox build (0x25ac1c0, 0x25ac490, 0x23e7d30), so only RefGet and ProcessSensorResults name Xbox bytes.
const codepins::Table& pinTable();
constexpr uint8_t SensorResultsPin[17]={0x4c,0x8b,0xdc,0x55,0x53,0x57,0x49,0x8d,0x6b,0x88,0x48,0x81,0xec,0x60,0x01,0x00,0x00};
// What the driver needs of the game. All reads are fault-safe (false on a bad address); write is a plain store of n bytes;
// store32 / cas64 are atomic (a worker thread may read the same word).
struct Calls {
    std::function<bool(uint64_t at,void* out,size_t n)> read;
    std::function<bool(uint64_t at,const void* from,size_t n)> write;
    std::function<bool(uint64_t at,uint32_t v)> store32;
    std::function<bool(uint64_t at,uint64_t want,uint64_t to)> cas64;      // true: swapped
    std::function<uint64_t(uint64_t mgr,uint64_t resource,const double* place,const float* velocity,uint64_t agent)> create;
    std::function<bool(uint64_t mgr,uint64_t stim)> remove;
    std::function<bool(uint64_t mgr,bool enter)> lock;                     // the pool's critical section
    std::function<uint64_t(uint64_t porterEntity)> resource;               // the porter's AIVisualStimulusResource (0: none)
    std::function<bool(uint32_t& id)> localId;                             // the local player's GameActorID
    std::function<uint64_t(uint64_t agent)> agentEntity;                   // the agent's vt+0x10: the entity the sensor walks
};
struct Counters {uint64_t made=0,updated=0,released=0,removed=0,lost=0,refused=0,guarded=0,faults=0;};
class Stimuli {
public:
    static constexpr size_t Slots=perceive::MaxStimuli;
    Stimuli(const Calls&,mod::ImageBase base);
    // Make or update the stimulus of `player`'s body (entity `body`, the porter's entity `porter` for the resource). The
    // reason it was refused ("" = made or updated). The first call makes it; later ones write the place, velocity and
    // visibility under the pool lock, only while the node is still in the live list and ours.
    std::string place(uint64_t player,uint64_t body,uint64_t porter,const Vec3& at,const std::array<float,4>& velocity,float visibility,uint64_t tick);
    // Step 1 now; step 2 on the first tick() ParkTicks later (now: at once, for a shutdown).
    void release(uint64_t player,uint64_t tick,bool now=false);
    void releaseAll(uint64_t tick,bool now=false);
    void tick(uint64_t tick);                  // finishes the removals that are due
    bool holds(uint64_t player) const {return find(player)!=nullptr;}
    size_t count() const;
    const Counters& counters() const {return c_;}
    // Any thread (the sensor-results detour): the player whose stimulus an agent is (0: not ours), published atomically.
    uint64_t ownerOfAgent(uint64_t agent) const;
    // Any thread (the RemoveEntityNow detour): step 1 for the stimulus of a body that is going away. No lock, no allocation.
    void removing(uint64_t entity);
    bool anyPublished() const;                 // any thread: some stimulus is published (a cheap test before any other work)
    mod::ImageBase base() const {return base_;}
private:
    struct Rec {uint64_t player=0,body=0,agent=0,resource=0,mgr=0,stimAt=0,parkedAt=0;bool parked=false;};
    struct Pub {std::atomic<uint64_t> player{0},stim{0},agent{0},entity{0},resource{0},mgr{0};};   // what any thread may read
    Rec* find(uint64_t player);
    const Rec* find(uint64_t player) const;
    bool inLive(uint64_t mgr,uint64_t stim) const;
    bool ours(const Rec&) const;
    unsigned step1(uint64_t mgr,uint64_t stim,uint64_t agent,uint64_t resource);   // any thread: atomic stores and compare-exchange only; the faults
    void unpublish(size_t slot);
    bool quiet() const;
    Calls c_calls_;Counters c_;mod::ImageBase base_;
    std::map<uint64_t,Rec> recs_;
    Pub pub_[Slots];std::atomic<int> busy_{0};
};
// Checks the pins and returns the calls; throws when this build differs. native: the game's functions (Windows); elsewhere throws.
Calls bind(const discovery::Sampler&,const Calls& game);
Calls native(const discovery::Sampler&);
}
