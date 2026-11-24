#pragma once
// Titans, whales, octopuses and quads placed at will, any number, for the Strandbox, the jobs and the lab (game_offsets.md "Titans and
// whales at will (bossapi)"). Build 13300582. In development, 2026-11-24: fake tests only.
//
// The Director below is the API: place(kind, point, behaviour, count, spread) queues bosses and returns their keys at
// once; step() (called on the game thread, once per tick) does the work through an Exec the caller provides (mod.cpp:
// the arena load, the keyed far fights, their ends and drops, the give-back), one step at a time:
//   - the arena's objects are streamed on demand (arenaload KIND template pool N) with N = every boss of the kind that
//     is alive or queued; a pool too small is raised by giving the load back and loading again once no boss of the kind
//     is alive (the unit's pool is read once when the unit is made, and the game makes no second unit of one resource:
//     research/multiple-bosses.md "Second unit of one resource");
//   - each boss is a keyed far fight (catcherfar X Y Z T 0 K path=..., K = KeyBase + n); titans: hold -> path=hold (a
//     small route of its own at its point), toward -> path=toward, roam -> path=move;
//   - whales one at a time: the next whale is asked only once the last one's fight has an entity (its controller takes
//     the newest active fight's parameter when it is set up: 0x2a07b10 at 0x2a9e8c1), then the whale's controller is
//     checked and, when it names another fight's parameter, set to its own (whaleFix);
//   - release(key): the fight ended by its id (catcherat_end 107 ID: the actor released, a titan's entity taken out of
//     the world) and its territory given back (catcherfar_drop 0 K); when no boss of a kind is left, the kept data is
//     given back and the arena load too;
//   - a world change (another porter entity or catcher manager: a load, a Game Over) forgets every boss (their ids name
//     other actors there) and gives the loads back once the world is settled again.
// All bosses of one kind share the arena's one territory: the first fight moves it to its point and the others must lie
// within its radius of that point (spawners.h, the research's rule 7). A whale cannot hold (place() refuses it): its
// AI follows the porter at 200 m (game_offsets.md "Where a whale goes"). The octopus and the quad (arenakinds.h: their
// arena files read live 2026-11-24, territory radius 260 and 140) take the same steps through `arenaload KIND template`;
// hold and toward are the titan path's (spawners.h path=MODE), so they roam in their territory only (place() refuses
// the others). Not run live yet for them.
//
// Lab: `bossplace titan|whale|octopus|quad N X Y Z [hold|roam|toward] [spread M] STAMP`, `bossrelease KEY|all STAMP`,
// `bosses STAMP`. The spawn registry (spawnreg.h) is the front door for the Strandbox, the jobs and `spawn`.
#include "discovery.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::bossapi {
using Vec3=std::array<double,3>;
// Ghost: the ghost catcher (type 4), resident in the area files with a pool of 1, fought on a territory of the mod's
// own copied from a kept octopus template (spawners.h ghostKeep, catcherfar ... 4 1 K): one at a time, roaming.
enum class Kind:uint8_t {Titan,Whale,Octopus,Quad,Ghost};
constexpr size_t Kinds=5;
std::optional<Kind> kindNamed(const std::string&);
enum class Behaviour:uint8_t {Hold,Roam,Toward};
const char* name(Kind);const char* name(Behaviour);
uint8_t catcherType(Kind);   // 3 titan, 2 whale, 0 octopus, 1 quad
constexpr uint32_t KeyBase=0xf00000,MaxBosses=64;   // keys of the far fights (below the job driver's 0xfffff0); MaxBosses = multiboss::MaxFights
constexpr double TitanSpread=30,WhaleSpread=80,OctopusSpread=40,QuadSpread=20,GhostSpread=20;   // default ring radius of a group (m), within the territory
double defaultSpread(Kind);
constexpr uint64_t LoadMs=90000,SpawnMs=30000,RetryMs=1000,SettleMs=5000,ReleaseMs=60000;   // ReleaseMs: a release that never succeeds ends, with why
enum class Result:uint8_t {Ok,Waiting,Refused};
// What the caller does for the Director (mod.cpp: the lab lines' functions, with their own checks).
struct Exec {
    std::function<Result(Kind,uint32_t pool,std::string& why)> load;      // arenaload KIND template pool N
    std::function<Result(Kind,std::string& why)> loaded;                   // arenaloaded KIND, then the territory kept
    std::function<Result(Kind,std::string& why)> unload;                   // the kept data given back, then arenaunload KIND
    std::function<Result(uint32_t key,Kind,const Vec3&,Behaviour,std::string& why)> spawn;   // keyed catcherfar
    std::function<uint64_t(uint32_t key)> entity;                          // the fight's entity (0: none yet, or no fight)
    std::function<bool(uint32_t key)> fighting;                            // the keyed fight is still active
    std::function<Result(uint32_t key,std::string& why)> end;              // catcherat_end 107 ID, then catcherfar_drop 0 K
    std::function<std::string(uint32_t key)> whaleFix;                     // the controller check and fix: a log line
    std::function<std::string(uint32_t key,const Vec3& anchor)> whaleHold; // a held whale's anchor set (holdTable): "held", else why
    std::function<void(uint32_t key)> whaleUnhold;                         // ... and taken out (it is gone, released, or the world went)
    std::function<std::optional<Vec3>(uint32_t key)> whalePlace;           // a held whale's entity place (entity +0xc8), when read
    std::function<bool(uint32_t key,const Vec3& to)> whaleMove;            // ... put at a place (the engine's entity placement 0x2361c00)
    std::function<void(const std::string&)> log;
};
// The world as seen this tick: loaded (no load, no Game Over), porter entity, catcher manager.
// gameOver / loading: a Game Over (or Annihilation) shows, or a load runs: every boss is forgotten at once (as another
// world), the loads given back once the next world settled; bosses placed meanwhile wait for it. A titan's fight in a
// Game Over is ended before the load by the lab titans' watch (bosstrap.h GameOverWatch), not here.
// porterAt: the porter's place (game axes), when read; caught: the porter is held by a catcher or BTs (a whale's catch).
struct Look {bool loaded=false;uint64_t porter=0,manager=0;bool gameOver=false,loading=false;std::optional<Vec3> porterAt;bool caught=false;};
enum class State:uint8_t {Queued,Spawning,Fighting,Releasing,Gone,Refused};
const char* name(State);
struct Boss {uint32_t key=0;Kind kind=Kind::Titan;Behaviour behaviour=Behaviour::Roam;Vec3 at{};State state=State::Queued;
    std::string why;uint64_t since=0,entity=0,pulled=0,releasing=0;bool fixed=false,held=false,ended=false;uint32_t pulls=0;};   // ended: the game ended its fight (its territory still dropped)
struct Placement {Kind kind=Kind::Titan;Vec3 at{};Behaviour behaviour=Behaviour::Roam;uint32_t count=1;double spread=-1;};   // spread < 0: the kind's default
// The points of a group: the point itself for one, else a ring of `spread` metres around it.
std::vector<Vec3> points(const Placement&);
class Director {
public:
    // The keys of the queued bosses; empty with why when refused (nothing queued).
    std::vector<uint32_t> place(const Placement&,std::string& why);
    bool release(uint32_t key,std::string& why);   // queued: dropped at once; alive: ended at the next steps
    size_t releaseAll();
    void step(const Look&,const Exec&,uint64_t now);
    const std::map<uint32_t,Boss>& bosses()const{return bosses_;}
    std::string census()const;          // one line per boss and per kind's load
    uint32_t pool(Kind k)const{return loads_[size_t(k)].pool;}
    bool loaded(Kind k)const{return loads_[size_t(k)].state==Load::Ready;}
    size_t alive(Kind)const;            // Spawning, Fighting or Releasing
    size_t queued(Kind)const;
    bool busy()const;                   // a boss not gone or refused, or a load not given back
private:
    struct Load {enum S:uint8_t {None,Loading,Ready,Unloading} state=None;uint32_t pool=0;uint64_t since=0,retry=0;bool stale=false;};
    std::map<uint32_t,Boss> bosses_;std::array<Load,Kinds> loads_{};uint32_t next_=0;uint64_t porter_=0,manager_=0,settled_=0;bool seen_=false,between_=false;
    void forget(const std::string& why);
    void unholdGone(const Exec&);   // held whales gone, released or forgotten: their anchors taken out
    bool stepKind(Kind,const Exec&,uint64_t now);   // true when it ran a step (one per tick)
};

// ---- Several whales: the controller's parameter (game_offsets.md "Several whales") ----
// DSStrandObjectControllerComponent (type 0x4c0bc40) on the whale's entity: its setup 0x2a9e750 runs at the first
// MsgEntityUpdate while byte +0x69 is set (0x2ac68af..0x2ac68db, cleared after) and stores the newest active fight's
// parameter (0x2a07b10) at +0xd8, a plain pointer (no reference). The fix: once +0x69 is 0, a +0xd8 that names another
// catcher parameter is set to the whale's own fight's parameter P(T), read back.
constexpr uint64_t ControllerType=0x4c0bc40,ControllerPending=0x69,ControllerParameter=0xd8;
struct WhaleController {uint64_t component=0,parameter=0,own=0;bool pending=false;std::string why;};
// Read only: the controller of the whale entity and the parameter it names; own = the parameter of the fight's territory.
WhaleController whaleController(const discovery::Sampler&,uint64_t entity,uint64_t ownParameter);
// The check and the write (poke: an 8-byte write): "ok", "fixed", or why nothing was written.
std::string whaleFix(const discovery::Sampler&,uint64_t entity,uint64_t ownParameter,const std::function<void(uint64_t at,uint64_t value)>& poke);

// ---- A whale held at its point (game_offsets.md "A whale held at its point") ----
// DSCatcherWhaleComponent's MsgUpdateAIFact (0x2a67e20) sets wait_position = the porter's place (the player object
// 0x283ec70() +0x270..+0x280) + 200 m along the horizontal direction from it to the component's point (+0x50..+0x60):
// the call at 0x2a67fe8 is followed only by those three reads of its result, with rbx the component. A held whale's
// call goes through a stub in the int3 padding at 0x2a681dc (mov rcx,rbx; jmp to the mod's hook), which hands the
// computation a porter of the mod's own, A - 200 v (v the unit horizontal vector from the anchor A to the point, (1,0)
// when they coincide), so the target is A; every other whale (and every other caller) gets the real player object.
// The whale keeps its attacks: only where it waits changes. Its point and anchor are the game's axes (x, y, z up).
constexpr uint64_t WhaleComponentType=0x4c00de0,WhaleTargetCall=0x2a67fe8,PlayerGetter=0x283ec70,WhaleHoldPad=0x2a681dc;
constexpr uint64_t WhalePoint=0x50,PorterPlace=0x270,FakePorterBytes=0x290;constexpr double WhaleReach=200;
// e8 rel32 (0x283ec70), then vmovsd xmm0,[rbx+0x60]: the site, checked byte for byte before the patch.
constexpr std::array<uint8_t,10> WhaleTargetBytes{{0xe8,0x83,0x6c,0xdd,0xff,0xc5,0xfb,0x10,0x43,0x60}};
constexpr size_t WhaleStubBytes=15,MaxHeld=64;
Vec3 heldPorter(const Vec3& whalePoint,const Vec3& anchor);
// The leash (live wh1: the anchored waiting place alone did not keep them: their other states follow the porter): a held
// whale farther than LeashMetres (on the ground) from its anchor is put back at it, at the anchor's height (live wh2: its
// own height left it 78 m in the air), at most every LeashEveryMs; never while the porter is caught (a catch runs).
// A catcher's fight ends when the porter leaves its territory (the game's rule), so a hold means: while the porter is in
// the arena's territory the whales wait at their anchors instead of coming at him. nullopt: leave it.
constexpr double LeashMetres=120;constexpr uint64_t LeashEveryMs=2000;
std::optional<Vec3> leash(const Vec3& whale,const Vec3& anchor,const std::optional<Vec3>& porter,bool caught);
Vec3 waitPosition(const Vec3& porter,const Vec3& whalePoint);   // the game's computation (for the tests)
// The held whales, read by the hook on any thread (lock-free: an anchor is set before its component is published).
class HoldTable {
public:
    bool hold(uint64_t component,const Vec3& anchor);
    void release(uint64_t component);
    void clear();
    size_t size()const;
    // The porter object for this component's computation: a fake whose +0x270 is heldPorter(point, anchor); 0: not held.
    uint64_t porterFor(uint64_t component,const Vec3& whalePoint);
private:
    struct Slot {std::atomic<uint64_t> component{0};double anchor[3]{};alignas(16) double fake[FakePorterBytes/8]{};};
    std::array<Slot,MaxHeld> slots_;
};
HoldTable& holdTable();
// The one DSCatcherWhaleComponent among the entity's components that names it (+0x48); 0 with why.
uint64_t whaleComponent(const discovery::Sampler&,uint64_t entity,std::string& why);
// Windows: the call site checked and patched once to the stub (kept: with no whale held it hands on the real player
// object). "" when in place.
std::string installWhaleHold(const discovery::Sampler&);
// ---- The lab lines ----
enum class Verb:uint8_t {Place,Release,Census};
struct Command {Verb verb=Verb::Census;Placement placement;std::optional<uint32_t> key;bool all=false;};
std::optional<Command> parse(const std::string&,const std::string& stamp);
}
