#pragma once
// Boss traps with a titan or a whale (docs/reference/features/jobs.md, "Titan and whale traps"): the driver that turns
// what a job wants (jobrunner.h ArenaWant) into the arena load's and the far fight's steps, one at a time, and gives
// everything back on every way out. Pure: no game, no clock. mod.cpp runs each step through the guarded code of the lab
// commands (arenaload.h, spawners.h) and says what it did; the fake world runs them on the Sandbox below.
//
// The steps, in order:
//   Load      arenaload BOSS template: the arena's objects file streamed by its Location (nothing is asked when refused)
//   Poll      arenaloaded, once a second: the territory listed with the mod's scene record, the body data in, the
//             territory kept (catcherkeep of the boss's type); Ok once all of it is there
//   Spawn     catcherfar X Y Z TYPE at the trap's place, once the trap fired; refusals are tried again for SpawnMs
//   End       catcherat_end 107 (the fight's actor released) for the fight the driver made in this world only
//   DropFar   catcherfar_drop 0 (the borrowed territory back to its centre, unlisted when catcherfar listed it)
//   DropKept  the kept references of the boss's type given back (catcherfar_drop 1 for that type only)
//   Unload    arenaunload (unlisted, the record null, the request released, the reference unlinked)
// Release runs End, DropFar, DropKept, Unload in that order whatever the phase was; a step that refuses is tried again
// (backing off to ReleaseEveryMaxMs) and never skipped: arenaunload refuses while the territory is kept or borrowed.
//
// The world: nothing runs while the world is not loaded (a load or a Game Over: `Look::loaded` false). When the world is
// back after one (or the porter or the catcher manager changed), the fight the driver made is forgotten (its actor id
// names another actor there: End is not called for it) and everything else is released with its own checks
// (arenaload.h, spawners.h check every object again before a call). A want that is still on loads again afterwards.
// The world counts as back only once it stayed loaded with the porter in it (`Look::inWorld`) for SettleMs: between the
// Game Over menu and the load after it the game's flags may say neither (live: a step ran in that gap). A job that ended
// because the boss won (`Want::lost`: the Game Over flag, the porter dead) may be seen before the Game Over itself: from
// then on the world is going (as a load), and nothing runs until another world settled.
//
// One exception, a titan's fight in the Game Over (live ate2, game_offsets.md "A titan must leave before its world is
// torn down"): left to the load after the Game Over, the titan entity is removed after its child entities (Amelie,
// Higgs, the tar ball) and its MsgPrepareForRemoval (0x2a51d90) reads the removed child (access violation at 0x235e9ae).
// So once the driver's look has shown the Game Over (`Look::gameOver`) while the fight's world still stands (no load
// flag, the same porter entity and catcher manager since the boss won), End runs for the titan fight the driver made,
// again every DyingEndEveryMs while refused, never once a load began or the porter or manager changed. The rest
// (DropFar, DropKept, Unload) waits for the world after it as before. A whale's fight is left to the load (live alw2).
// The actor's release alone leaves the titan's entity in the world (live tgo1: released, then the same crash in the
// load), so every End of a titan fight also takes the titan's entity out of the world the engine's way (TitanEntity
// below, mod.cpp): its MsgPrepareForRemoval then runs while its children are still there.
#include "bt_layout.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::bosstrap {
enum class Boss : uint8_t { Titan=0, Whale=1 };
const char* name(Boss);
uint8_t catcherType(Boss);                                // 3 titan, 2 whale (spawners.h types)
std::optional<Boss> of(const std::string&);               // "titan", "whale"
using Vec3=std::array<double,3>;                          // the game's axes: x, y on the ground, z up
enum class Step : uint8_t { None, Load, Poll, Spawn, End, DropFar, DropKept, Unload };
const char* stepName(Step);
enum class Result : uint8_t { Ok, Waiting, Refused };
enum class Phase : uint8_t { Idle, Loading, Ready, Fighting, Releasing };
const char* phaseName(Phase);
constexpr uint64_t PollEveryMs=1000,LoadMs=90000,SpawnEveryMs=2000,SpawnMs=20000,ReleaseEveryMs=1000,ReleaseEveryMaxMs=30000,AgainMs=30000,SettleMs=5000,DyingEndEveryMs=250;
// What the job wants now. serial: which fight (each trap that fires is a new, higher one; 0 for a preload). A serial's
// fight is asked once: never again after it ran, was refused or was lost in a load. lost: the job ended this tick while
// the world is going (the boss won: the Game Over flag, the porter dead, a load), whether or not the Look says so yet.
struct Want { bool on=false,fight=false;Boss boss=Boss::Titan;Vec3 at{};uint32_t serial=0;bool lost=false; };
// The world as read this tick: loaded (no load, no Game Over), the porter in it (no cutscene or event: the settle after
// a load counts only then), the porter entity and the catcher manager; gameOver: the Game Over shows (its flag or its
// menu); loading: a load runs, or the flags are unread (the world may be going away).
struct Look { bool loaded=false,inWorld=true;uint64_t porter=0,manager=0;bool gameOver=false,loading=false; };
// EndedBeforeLoad: a titan's fight ended in its own world after the boss won, before the load (see above).
struct News { enum class Kind : uint8_t { Loaded, LoadRefused, Fighting, SpawnRefused, WorldChanged, Released, EndedBeforeLoad } kind;uint32_t serial=0;std::string why; };
class Driver {
public:
    // The one step to run now (None: nothing this tick). Call done() with its result before the next call.
    Step next(const Want&,const Look&,uint64_t now);
    void done(Step,Result,const std::string& why,uint64_t now);
    std::vector<News> take(){auto v=std::move(news_);news_.clear();return v;}
    Phase phase() const {return phase_;}
    Boss boss() const {return boss_;}
    bool active() const {return phase_!=Phase::Idle;}      // something of the arena may be held: fights are not offered
    bool fightMine() const {return mine_;}                 // the fight runs in this world and the driver made it
    bool endingBeforeLoad() const {return dying_;}         // the End asked now is the one before the load (a titan's)
    uint32_t fightSerial() const {return fightSerial_;}
    const std::string& why() const {return why_;}          // the last refusal
    std::string statusJson() const;
private:
    void release(const std::string& why,uint64_t now);
    void say(News::Kind k,uint32_t serial,const std::string& why){if(news_.size()<32)news_.push_back({k,serial,why});}
    Phase phase_=Phase::Idle;Boss boss_=Boss::Titan;Step pending_=Step::None,releasing_=Step::None;
    bool mine_=false,between_=false;uint64_t porter_=0,manager_=0,calmAt_=0;
    // Between the boss's win and the world after it: standing_ while the fight's world still stands (no load seen, the
    // same porter and manager), overSeen_ once the Game Over showed then; dying_: the End asked now is that one.
    bool standing_=false,overSeen_=false,dying_=false,endedDying_=false;uint64_t dyingAt_=0;
    uint64_t loadAt_=0,pollAt_=0,spawnFirst_=0,spawnAt_=0,releaseAt_=0,releaseEvery_=ReleaseEveryMs,againAt_=0;
    uint32_t fightSerial_=0,spawnSerial_=0,spent_=0;Vec3 at_{};std::string why_;std::vector<News> news_;
    uint64_t loads_=0,spawns_=0,releases_=0,worlds_=0;
};
// ---- A titan's entity out of the world (game_offsets.md, "A titan must leave before its world is torn down") ----
// Build 13300582. The world *(image+0x7bc4e70) is of the class with vtable 0x3d5d140 (live: the load's teardown calls
// its vt[+0x10], 0x357ef30, at 0x2627199; tgo2: the base class's vtable 0x3d07ec8 was expected and the check refused).
// It removes an entity through its vt[+0x20], 0x3587110 (reached by 0x235b8f0(entity)): its own list kept for some
// entity kinds (+0x438), then the base removal 0x237ae10: only while bit 29 of entity+0x88 (in the world) is set, which it clears (bit 30 set); then at once
// (0x237b390) or, during the world's own update, queued for its next pass. 0x237b390 sends MsgPrepareForRemoval: the
// titan's handler (0x2a51d90) detaches and removes its children, the entities the weak references at component +0xd60
// (Amelie), +0xd78 (Higgs) and +0xd90 (the tar ball) point at (+0x20 of each; each child's parent at +0x70), with no
// null check. DSCatcherTitanComponent: vtable 0x3dae7a0 among the entity's components (+0x90 count, +0x98 array),
// component+0x48 the entity.
namespace leave {
constexpr uint64_t WorldSlot=game::World::Slot,EntityFlags=game::Entity::Flags;   // public: runtime.h
constexpr uint64_t WorldClass=0x3d5d140,WorldRemove=0x20,WorldRemoveImpl=0x3587110,BaseRemove=0x237ae10,RemoveEntity=0x235b8f0;
// 0x235b8f0: mov rdx,rcx; xor r9d,r9d; mov rcx,[rip+0x5869573] (the world slot; a RIP-relative displacement, the same
// at any image base); xor r8d,r8d; then jmp [rax+0x20].
constexpr std::array<uint8_t,16> RemoveEntityBytes{{0x48,0x8b,0xd1,0x45,0x33,0xc9,0x48,0x8b,0x0d,0x73,0x95,0x86,0x05,0x45,0x33,0xc0}};
// The Xbox app's build inlines it at every call but keeps the same body at 0x23b2290 (image.h's map), taken by address
// where the pinned build takes 0x235b8f0 (the twelve lea sites of both builds pair up); its displacement is its own.
constexpr std::array<uint8_t,16> XboxRemoveEntityBytes{{0x48,0x8b,0xd1,0x45,0x33,0xc9,0x48,0x8b,0x0d,0x6b,0x16,0x0f,0x03,0x45,0x33,0xc0}};
constexpr uint64_t InWorld=1ull<<29,Leaving=1ull<<30,Removed=1ull<<31;
constexpr std::array<uint64_t,3> Children{{0xd60,0xd78,0xd90}};
constexpr uint32_t MaxComponents=512;
}
// The titan's entity as read before it is taken out: refused (why not) unless it is in the world, not leaving, has one
// titan component naming it, and all three children are there, attached to it and in the world (a missing child is
// the crash itself: then nothing is called).
struct TitanEntity { uint64_t entity=0,component=0; std::array<uint64_t,3> children{}; std::string refused; bool gone=false; };   // gone: out of the world already
TitanEntity titanEntity(const discovery::Sampler&,uint64_t entity);
// What the read-back shows after the removal was asked: "removed" (bit 31: MsgPrepareForRemoval ran), "queued" (out of
// the world, for the world's next pass), or "still in the world".
std::string leftWorld(const discovery::Sampler&,const TitanEntity&);
// Any other catcher's body (whale, octopus, quad, ghost) for an instant despawn after its actor's release: refused unless
// it is in the world, not leaving and its components are readable, and refused for a titan (titanEntity's checks: its
// children). Removing it removes the children still attached to it (0x237b390), as the game's own teardown does.
TitanEntity bodyEntity(const discovery::Sampler&,uint64_t entity);
std::string hexText(uint64_t);
// The removal's pins, as read at the call (base: the image base; vtable: *(world); slot: vtable[+0x20]): empty when they
// are the pinned build's, otherwise what differs, with the value read and the one expected.
std::string removalPins(mod::ImageBase base,const std::array<uint8_t,16>& bytes,uint64_t world,uint64_t vtable,uint64_t slot);
// A catcher fight record as read (multiboss census): which titan entity an end or a drop of fight `id` takes out after
// it. 0 unless that record is a titan's with an entity and no other active record names the same entity (an old
// record's entity may be another fight's by now).
struct SeenRecord { uint32_t id=game::GameActor::NoActor; unsigned type=255; bool active=false; uint64_t entity=0; };
uint64_t entityToTake(const std::vector<SeenRecord>&,uint32_t id);

// ---- Lab titans in a Game Over (mod.cpp tickLabTitans) ----
// The lab's titan fights (catcherfar / catcherat, keyed or not) get the job driver's protection: once the Game Over
// shows while the fight's world still stands (no load flag, the same porter entity and catcher manager since the world
// went), each active titan fight the lab lines made here (not a job driver's: those are its own) is ended by its id and
// its entity taken out of the world, tried again every DyingEndEveryMs; never once a load began or the porter or the
// catcher manager changed, until the world is back.
class GameOverWatch {
public:
    bool step(const Look&,uint64_t now);   // true: end the lab's titan fights now
    void tried(uint64_t now){retryAt_=now+DyingEndEveryMs;}
private:
    bool between_=false,standing_=false,overSeen_=false;uint64_t porter_=0,manager_=0,retryAt_=0;
};
struct MadeFight { uint32_t id=game::GameActor::NoActor; bool driver=false; };   // a fight the spawner lines made here; driver: a job driver's
std::vector<uint32_t> labTitansToEnd(const std::vector<MadeFight>&,const std::vector<SeenRecord>&);
// A game without the game for the fake world and the tests: what each step finds and what it did, in order.
class Sandbox {
public:
    bool loadable=true;unsigned pollsToLoad=2;bool spawnable=true;
    bool loaded=true,inWorld=true;uint64_t porter=1,manager=1;   // the world (Look); loaded false: a load runs
    bool over=false;                                         // the Game Over shows (the world still stands)
    bool fight=false;float life=100;uint32_t id=0;           // the boss's fight in this world
    bool late=false;                                         // the fake world: this look lags the job's (a Game Over not seen yet)
    Look look() const {return {loaded&&!over,inWorld,porter,manager,over&&loaded,!loaded};}
    Result run(Step,const Vec3& at,Boss,std::string& why);
    void worldChange(){++porter;++manager;fight=false;id=0;fightWorld_=0;listed=false;}   // a load: the fight's actor was the old world's
    // State, as the game would hold it.
    bool requested=false,listed=false,kept=false,borrowed=false;
    std::vector<std::string> calls;                          // "load", "spawn X Y Z", "end", "dropfar", "dropkept", "unload"
    unsigned staleEnds=0;                                    // End called for a fight of another world (must stay 0)
    std::string json() const;
private:
    unsigned polls_=0;uint64_t fightWorld_=0;
};
}
