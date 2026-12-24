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
// within its radius of that point (spawners.h, the research's rule 7). A whale's AI follows the porter at 200 m
// (game_offsets.md "Where a whale goes"); a held whale is anchored by its own OverridePosition (whaleAnchor below,
// fake tests only: not run in a game yet). The octopus and the quad (arenakinds.h: their
// arena files read live 2026-11-24, territory radius 260 and 140) take the same steps through `arenaload KIND template`;
// hold and toward are the titan path's (spawners.h path=MODE), so they roam in their territory only (place() refuses
// the others). Not run live yet for them.
//
// Lab: `bossplace titan|whale|octopus|quad N X Y Z [hold|roam|toward] [spread M] STAMP`, `bossrelease KEY|all STAMP`,
// `bosses STAMP`. The spawn registry (spawnreg.h) is the front door for the Strandbox, the jobs and `spawn`.
#include "bt_layout.h"
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstddef>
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
// PoolHeadroom: an arena is loaded with a pool for at least so many bosses of its kind (arenaload's MaxPool), so bosses
// placed one at a time join without a reload (live sc3: a titan loaded with a pool of 1 left the next two queued while it
// lived: a pool is read once when the unit is made). The ghost's is its own (pool 1).
constexpr uint32_t PoolHeadroom=8;
// KeyBase: keys of the far fights (below the job driver's 0xfffff0), KeySpan of them, reused; MaxBosses = multiboss::MaxFights;
// KeepEnded: Gone and Refused bosses kept for their callers before the oldest are forgotten.
constexpr uint32_t KeyBase=0xf00000,MaxBosses=64,KeySpan=0xfff0,KeepEnded=256;
constexpr double TitanSpread=30,WhaleSpread=80,OctopusSpread=40,QuadSpread=20,GhostSpread=20;   // default ring radius of a group (m), within the territory
double defaultSpread(Kind);
constexpr uint64_t LoadMs=90000,SpawnMs=30000,RetryMs=1000,SettleMs=5000,ReleaseMs=60000,PollMs=250,LingerMs=120000,PreloadMs=600000;   // ReleaseMs: a release that never succeeds ends, with why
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
    // A held whale's anchor (whaleAnchor below): on puts the game's own OverridePosition at the point, off clears it.
    std::function<Result(uint32_t key,const Vec3& at,bool on,std::string& why)> anchor;
    std::function<int(uint32_t key)> anchored;                             // W+0x158: 1 on, 0 off, -1 unreadable
    std::function<void(const std::string&)> log;
};
// The world as seen this tick: loaded (no load, no Game Over), porter entity, catcher manager.
// gameOver / loading: a Game Over (or Annihilation) shows, or a load runs: every boss is forgotten at once (as another
// world), the loads given back once the next world settled; bosses placed meanwhile wait for it. A titan's fight in a
// Game Over is ended before the load by the lab titans' watch (bosstrap.h GameOverWatch), not here.
struct Look {bool loaded=false;uint64_t porter=0,manager=0;bool gameOver=false,loading=false;bool porterKnown=false;Vec3 porterAt{};};
enum class State:uint8_t {Queued,Spawning,Fighting,Releasing,Gone,Refused};
const char* name(State);
// A trap's boss options (trapopts.h; research/boss-options-research.md), applied once the fight has its entity:
// life % (octopus, quad, whale, ghost: their private parameter's MaxLife; titan: its damage component's scale),
// encounter m (the private parameter's ActiveAreaDistance: the catcher's abandon distance), weather 0 on / 1 off
// (-1 the kind's), calm (its AI asleep until hurt or the porter within engage m), whale dive / fly 0 off (-1 its own).
struct TrapOptions {int life=100,encounter=0,weather=-1,engage=0,dive=-1,fly=-1;bool calm=false,led=false;   // led: a player leads it (trapopts.h lead): calm, and nothing wakes it
    bool any()const{return life!=100||encounter||weather>=0||calm||led||dive>=0||fly>=0;}};
struct Boss {uint32_t key=0;Kind kind=Kind::Titan;Behaviour behaviour=Behaviour::Roam;Vec3 at{};State state=State::Queued;
    std::string why;uint64_t since=0,entity=0,releasing=0,anchorAt=0;bool fixed=false,ended=false,anchored=false;unsigned rearms=0;double radius=10;
    uint64_t asked=0;std::vector<Vec3> route;bool follow=false;uint8_t routeMode=0;TrapOptions opts;};   // route, follow: a titan's own path (spawners.h path=route|follow)   // asked: when the release was asked (the despawn's time)   // ended: the game ended its fight (its territory still dropped)
// radius: how far a held boss may stray from its point (the clamps', metres; `hold R` / `radius M` on the lab line).
constexpr double HoldRadius=10;
// A catcher's fight ends when the porter leaves its territory (T+0x80): live sc5/sc6, the held quad's 140 m ended with the
// porter 173 m away, the titans' 400 m never. A held boss's territory is kept at least HeldTerritoryM (heldTerritory).
constexpr double HeldTerritoryM=400,LedTerritoryM=20000;   // one that is led goes where its leader likes
double heldTerritory(double radius,bool led=false);
// The kinds held by the clamps (moverclamp.h: their body's and catcher actor's place writers, put back each tick): the
// octopus, the quad and the ghost. The whale holds by its OverridePosition and its mover clamp (whaleclamp.h) as well.
bool clampHeld(Kind);
constexpr size_t MaxRouteNodes=40;   // a titan's drawn route (spawners.h RouteNodesMax)
// A drawn route (the registry's route.points, any length) as a titan's own path: at most MaxRouteNodes points kept
// evenly (the first and the last always), a loop closed by its first point again (route.mode loop).
std::vector<Vec3> titanRoute(const std::vector<Vec3>& points,bool loop);
// A held boss's body more than `radius` from its point: where to put it back (on the circle, its own height); none
// when it is within. Live sc5: the quad's actor stayed on the 10 m circle while its body walked 29 m away.
std::optional<Vec3> putBack(const Vec3& at,const Vec3& body,double radius);
struct Placement {Kind kind=Kind::Titan;Vec3 at{};Behaviour behaviour=Behaviour::Roam;uint32_t count=1;double spread=-1;double radius=HoldRadius;
    TrapOptions opts;
    std::vector<Vec3> route;bool follow=false;uint8_t routeMode=0;};   // a titan's drawn route (2..MaxRouteNodes points; mode 0 loop, 1 pingpong, 2 once), or following the porter   // spread < 0: the kind's default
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
    bool hasLoad(Kind k)const{return loads_[size_t(k)].state!=Load::None;}   // an arena load not given back yet
    size_t alive(Kind)const;            // Spawning, Fighting or Releasing
    size_t queued(Kind)const;
    // For the registry: whether the boss of a key is in the world now (its fight has its entity), or still coming
    // (queued, its arena loading, asked).
    bool present(uint32_t key)const;
    bool coming(uint32_t key)const;
    std::string refusedWhy(uint32_t key)const;   // why the Director refused it ("" unless it is Refused)
    bool busy()const;                   // a boss not gone or refused, a load not given back (lingering too), a preload
    // Speed: an arena is kept lingerMs after its last boss (the next boss of the kind is asked at once); preload loads a
    // kind's arena ahead of its bosses (`spawnpreload`), kept for PreloadMs; loads are polled every PollMs.
    void preload(Kind k,uint64_t now){preUntil_[size_t(k)]=now+PreloadMs;}
    // A spawn mode: every kind's arena held loaded (its pool poolHeadroom, sized up front) until releaseHolds, which
    // also gives every idle arena back at once.
    void hold(Kind k){preUntil_[size_t(k)]=UINT64_MAX;dropIdle_=false;}
    void releaseHolds(){for(auto& t:preUntil_)if(t==UINT64_MAX)t=0;dropIdle_=true;}
    uint32_t poolHeadroom=PoolHeadroom;   // the least pool an arena is loaded with (a config)
    // The whole state in a wire form (bossfront.cpp: bosses, loads, holds, the world last seen, the next key,
    // poolHeadroom, lingerMs) and back, for a hot reload (docs/design/hot-reload.md step 6). restore() changes nothing on false.
    std::string save()const;
    bool restore(const std::string&,std::string& why);
    uint64_t lingerMs=LingerMs;
private:
    struct Load {enum S:uint8_t {None,Loading,Ready,Unloading} state=None;uint32_t pool=0;uint64_t since=0,retry=0,idle=0;bool stale=false;};
    std::array<uint64_t,Kinds> preUntil_{};bool dropIdle_=false;
    std::map<uint32_t,Boss> bosses_;std::array<Load,Kinds> loads_{};uint32_t next_=0;uint64_t porter_=0,manager_=0,settled_=0,now_=0;bool seen_=false,between_=false;
    void forget(const std::string& why);
    bool stepKind(Kind,const Exec&,uint64_t now);
    void prune();                                    // the oldest Gone/Refused beyond KeepEnded forgotten   // true when it ran a step (one per tick)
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

// ---- A held whale: the whale's own OverridePosition (game_offsets.md "A whale held at a point") ----
// DSCatcherWhaleComponent (type 0x4c00de0) on the whale's entity. Its MsgDsNotify handler 0x2a31050 (message table
// entry 0x4c010e0, type MsgDsNotify 0x4c60f70) takes hash 0x7e130a54 (0x2a33c75): payload byte +0x18 set copies the
// 0x3c-byte transform at *(message+0x20) into W+0xa0 (0x1a750a0), sets W+0x158 and raises its Z to at least
// *(*(image+0x7bf9a30)+0x6aa0); cleared, it clears W+0x158 (0x2a33cdb); either way the message's +0x8 becomes 1
// (0x2a33ff0). Each MsgPostSkinnedModelUpdate (0x2a50f10) with W+0x158 set starts from the saved position (with the
// entity's own basis E+0xe0) and puts the entity there (0x22dff80, 0x2a510d0) before the animation's step goes to the
// mover. MsgSetGameActorId clears W+0x158 (0x2a54761): the Director re-arms it.
constexpr uint64_t WhaleType=0x4c00de0,WhaleOverride=0xa0,WhaleOverrideOn=0x158,EntityPosition=game::Entity::Position,EntityBasis=game::Entity::Rotation,NotifyVtable=0x3d603f0,NotifyType=0x264f560,
    SendNotify=0x235c990,OverrideHandler=0x2a33c75;
constexpr uint32_t OverridePosition=0x7e130a54;
struct NotifyMessage {uint64_t vtable=0,consumed=0;uint32_t hash=0,pad=0;uint64_t payload=0,transform=0;};
static_assert(sizeof(NotifyMessage)==0x28);
struct Transform {double position[3];float basis[9];};
static_assert(offsetof(Transform,basis)==0x18&&sizeof(Transform)>=0x3c);   // the game copies 0x3c bytes
uint64_t whaleComponent(const discovery::Sampler&,uint64_t entity,std::string& why);
// ---- Trap options on a fight (research/boss-options-research.md, verified in build 13300582) ------------------------
// DSCatcherBaseComponent (type 0x4c00720; octopus, quad, whale, ghost) keeps its parameter at +0x60 and +0x488, copied
// from actor+0xf0 (plain pointers, no reference: 0x2a52eac, 0x2a6dc1a); its hits divide by MaxLife (P+0x60) times the
// difficulty's LifeScale (0x2a68e56), its life bar +0x13c runs 100 to 0; it gives up the fight with the porter farther
// than ActiveAreaDistance (P+0x20) from its centre (0x2a576c5); it asks rain unless P+0xb7 (0x2a57206). A private copy of
// the parameter (DSCatcherParameterBaseResource 0x4bf72e0 or derived, its own size) per fight carries a trap's life,
// abandon distance and weather. The titan's damage component (type 0x4c03350) scales hits by +0x8e0 (0x2a5fa0c).
constexpr uint64_t CompActor=game::DSCatcherBaseComponent::Fight,CompParam=0x60,CompParam2=0x488,CompLife=game::DSCatcherBaseComponent::Life,ActorParam=0xf0;   // public: runtime.h
constexpr uint64_t BaseComponentType=0x4c00720,TitanDamageType=0x4c03350,TitanStrandsType=0x4c035f0,ParamType=0x4bf72e0;
constexpr uint64_t ParamActive=0x20,ParamMinSpawn=0x24,ParamMaxLife=0x60,ParamWeatherOff=0xb7,ParamSpawnAtEvent=0xbb,TitanScale=0x8e0;
constexpr size_t ParamMax=0x400;
// AI sleep (calm): MsgSleepAIIndividual (vtable 0x3d05e00; DSAIIndividualComponent's handler 0x2be3270 reads +0x10:
// 1 asleep, 0 awake) sent to the entity with the engine's send 0x235c990, as OverridePosition is.
constexpr uint64_t SleepVtable=0x3d05e00,SleepHandler=0x2be3279;
struct SleepMessage {uint64_t vtable=0,consumed=0;uint8_t asleep=0,pad[7]{};};
static_assert(sizeof(SleepMessage)==0x18);
// Whale notifies (DSCatcherWhaleComponent's MsgDsNotify 0x2a31050): EnableAutoSinking, SetRising, SetFlyMode; their
// argument at +0x18.
constexpr uint32_t EnableAutoSinking=0x7dadb3f3,SetRising=0x75a4d8e3,SetFlyMode=0x4838d007;
// How far it is under, a float from 0 (its back out of the tar) to 1 (15 m down): the end of its Crash sends 1, and nothing but its own mind 0 again.
// The component keeps it at WhaleSunk (read by its update, 0x2a61cb7).
constexpr uint32_t SetSunk=0x2ebc7d89;constexpr uint64_t WhaleSunk=0xec;
// The whale component's own bytes for them (read back for the trap report): dive flag and fly mode.
constexpr uint64_t WhaleDiveFlag=0x154,WhaleFlyMode=0x157;
// The entity's one component of exactly that reflected type (0: none or more than one, why set).
uint64_t componentOf(const discovery::Sampler&,uint64_t entity,uint64_t type,std::string& why);
// A parameter's size when it is a DSCatcherParameterBaseResource (or of a class with it as a direct base); 0 with why.
size_t paramSize(const discovery::Sampler&,uint64_t param,std::string& why);
// The private copy's bytes: life scales MaxLife, encounter sets ActiveAreaDistance (and MimimumSpawnDistance no larger),
// atLeast raises ActiveAreaDistance to it (a held boss: the porter may go that far), weather sets +0xb7, and the
// manager's event rain (+0xbb) is always off on a placed fight. Returns what changed, for the log.
std::string privateParam(std::vector<uint8_t>& bytes,const TrapOptions&,double atLeast);
// A titan's damage scale for life % (hits count 100/life as much).
float titanScale(float scale,int life);
// Empty when the pinned handler, sender and message vtable read as build 13300582.
std::string anchorPins(const discovery::Sampler&);
// send(entity, message): 0x235c990(entity, message, 0). Builds the message and the transform (the entity's own basis,
// the point as position), sends it, and checks it was taken (+0x8) and that W+0x158 reads `on` (and W+0xa0's x, y the
// point's). "" when done, else why.
std::string whaleAnchor(const discovery::Sampler&,uint64_t entity,const Vec3& at,bool on,const std::function<void(uint64_t,NotifyMessage*)>& send);
// A held octopus or quad is placed at its point once when it is held (live ch2: the octopus sat where its fight put it,
// 20 m from the porter, and never moved again, so no clamp ever saw a write): the engine's entity transform setter
// 0x22dff80(E, &transform) with the entity's own basis and the point as position. "" when done, else why.
constexpr uint64_t SetTransform=0x22dff80;
// The whale hold's pinned code, each with the Xbox app's own bytes (bossapi.cpp): [0] the OverridePosition handler, [1] the
// notify sender; and the transform setter.
const codepins::Table& anchorTable();
const codepins::Table& placeTable();
std::string placeAt(const discovery::Sampler&,uint64_t entity,const Vec3& at,const std::function<void(uint64_t,const Transform*)>& set);
// The fight's catcher actor: the catcher unit of `type` whose actor has the fight's id (0: none).
uint64_t catcherActor(const discovery::Sampler&,uint32_t id,uint8_t type);
// All there are now, in the same one walk through the game's actors: for whoever asks after several of them, or in every frame.
struct CatcherSeen { uint8_t type=0;uint32_t id=0;uint64_t actor=0; };
std::vector<CatcherSeen> catchersSeen(const discovery::Sampler&);
uint64_t actorIn(const std::vector<CatcherSeen>&,uint32_t id,uint8_t type);
int whaleAnchored(const discovery::Sampler&,uint64_t entity);

// ---- The lab lines ----
enum class Verb:uint8_t {Place,Release,Census};
struct Command {Verb verb=Verb::Census;Placement placement;std::optional<uint32_t> key;bool all=false;};
std::optional<Command> parse(const std::string&,const std::string& stamp);

// ---- The ghost's end, frame by frame (game_offsets.md "What ends a ghost fight") ----
// Live hg8/hd3: the ghost's fight record went within 0.5 s of its entity appearing, nothing seen changing before. A
// record goes only in the manager update (0x2a724b2: its +0xf0 set, then swapped out); +0xf0 is set by 0x2a6ad30(C, id)
// from seven places, each leaving its own trace:
//   - DSCatcherBaseComponent (vtable 0x3daf340) message handlers set its +0x274 after the call: MsgEntityUpdate
//     0x2a56d30 when its timer +0x290 runs out (sets +0x265 and C+0x2cc first; at 0x2a57c3f it also calls 0x2a003d0),
//     message 0x4c61410 (0x2a287e0) and message 0x4c60f70 with 0x503b6505 (0x2a2c860), each only while +0x50 is set;
//   - its entity-exit handler (message 0x4b032a0, 0x2a51370) zeroes its +0x58 (the actor id) after the call;
//   - the catcher actor's vt[+0xb0] (0x2a27e80, called for each actor when its unit is destroyed, 0x22f7610) and
//     vt[+0xc8] (0x29ff390): the component untouched.
// GhostFrame is one frame's read (read only); GhostTrace logs what changed each frame from the entity's first sight
// for WindowMs, and once the record is gone for AfterMs, then a verdict naming the path those traces point to.
struct GhostFrame {
    bool record=false;uint64_t entity=0,territory=0,scene=0;uint8_t ended=0;int32_t slot=-1;float percent=0;
    int32_t records=0;uint32_t running=0;uint8_t managerFlag=0;            // C+0x88, C+0xa0, C+0x2cc
    bool component=false;uint64_t componentFight=0;uint32_t componentId=0;uint8_t timerDone=0,endSent=0;float timer=0;   // +0x50 +0x58 +0x265 +0x274 +0x290
    uint64_t actor=0;uint8_t actorLive=0;uint64_t actorFlags=0;int32_t slotState=-1;   // the ghost unit's actor: +0x20, +0xe0; its entity slot +0x30
};
constexpr uint64_t ManagerFlag=0x2cc,ActorFlags=0xe0;   // the catcher manager, a catcher actor
GhostFrame readGhostFrame(const discovery::Sampler&,uint32_t id);
class GhostTrace {
public:
    static constexpr uint64_t WindowMs=2000,AfterMs=1000;static constexpr unsigned MaxLines=300;
    std::vector<std::string> step(const GhostFrame&,uint64_t now);   // lines to log (empty: nothing changed or not armed)
    bool done() const {return done_;}
    std::string verdict() const;
private:
    bool armed_=false,gone_=false,done_=false,sawEnded_=false,idZeroed_=false,endSent_=false,timerDone_=false,managerFlag_=false,
        entityFirst_=false,actorDead_=false,slotBack_=false;
    uint64_t start_=0,goneAt_=0;unsigned frames_=0,lines_=0;GhostFrame last_{};
};

// ---- A held quad's writer (live ch1/ch2: held, it still circled the porter; neither clamp site saw a write) ----
// QuadFrame is one frame's read (read only): the entity's position E+0xc8, the fight's actor (the quad unit's actor with
// the fight's id) and its position +0x28, the quad component (DSCatcherQuadComponent, descriptor 0x4c01a80) and the
// fight record as qwords, the clamp's count and the porter. QuadTrace logs, for WindowMs after the hold, every frame the
// entity moved more than MoveM: old and new place, the clamp's count, the porter's distance, the actor's place, and
// which qwords of the component and the record changed; then a verdict naming the candidate writer.
constexpr uint64_t QuadComponentType=0x4c01a80,QuadComponentBytes=0x400;
struct QuadFrame {bool entity=false,actor=false,component=false,record=false;double pos[3]{},actorPos[3]{};double porter[3]{};
    uint64_t clamp=0;std::vector<uint64_t> comp,rec;};
QuadFrame readQuadFrame(const discovery::Sampler&,uint64_t entity,uint32_t id,const Vec3& porter,uint64_t clamp);
class QuadTrace {
public:
    static constexpr uint64_t WindowMs=10000;static constexpr double MoveM=0.5;static constexpr unsigned MaxLines=400;
    std::vector<std::string> step(const QuadFrame&,uint64_t now);   // lines to log; the verdict once the window ends
    bool done() const {return done_;}
    std::string verdict() const;
private:
    bool armed_=false,done_=false;uint64_t start_=0;unsigned moves_=0,lines_=0,actorLed_=0,clampMoves_=0,frames_=0;QuadFrame last_{};
    std::map<uint64_t,unsigned> compHits_,recHits_;
};

// ---- Placed fights leave no cleared sphere (live gt3: a second ghost at the same point was refused "inside a cleared
// sphere", 0x2a158e0) ----
// A fight the game ends itself (beaten, or a ghost's grab cleared) adds a cleared sphere {x, y, radius, seconds left}
// at its territory's centre (0x2a1c526; spawners.h clearedSpheres): no fight is asked inside one for 300 s. A placed
// fight's territory is moved to its point, so the sphere is at the point. PlacedSpheres keeps the centres of the placed
// fights' territories while they fight and SphereKeepMs after; removeSpheresAt takes out every sphere centred within
// SphereNear of one (the others keep their order). Forgotten at a world change (the spheres there are the save's).
constexpr uint64_t SphereKeepMs=60000;constexpr double SphereNear=1.0;constexpr uint64_t TerritoryCentre=game::DSCatcherTerritoryLocator::Centre;   // public: runtime.h
class PlacedSpheres {
public:
    void mark(const Vec3& centre,uint64_t now);
    std::vector<Vec3> centres(uint64_t now);   // those marked within SphereKeepMs (older ones dropped)
    void forget(){marks_.clear();}
    size_t taken=0;
private:
    std::vector<std::pair<Vec3,uint64_t>> marks_;
};
size_t removeSpheresAt(const discovery::Sampler&,const std::vector<Vec3>& centres,const std::function<void(uint64_t at,const void*,size_t)>& poke);

// ---- The fights' own weather (`scenefog off`) ----
// A catcher fight's MsgEntityUpdate (0x2a56d30, at 0x2a57202..0x2a57235) renews a rain influence around its catcher
// (0x2e14f60(W, component+0x1b8, P+0x20 + 1.0f, ..., owner the entity), the influence list game_offsets.md "Shared rain"
// names) unless its parameter resource P (component+0x60, the territory's parameter) has IsDisableWeatherControl
// (P+0xb7) set. With scenefog off, P+0xb7 of each placed fight's parameter that reads 0 is set to 1 and read back; it is
// put back to 0 (only when it still reads 1) once no placed fight uses that parameter, at `scenefog on`, and never at a
// world change (the objects are the old world's: forgotten). The game's own fights of a kind share its parameter while
// a placed one runs. A rain influence lapses at its lifetime; whether the tar fog of a fight goes with the rain is for a
// live run.
constexpr uint64_t ParameterNoWeather=0xb7;
class SceneFog {
public:
    void want(bool off){off_=off;}
    bool off()const{return off_;}
    // params: the placed fights' parameter resources now. The lines to log.
    std::vector<std::string> step(const std::vector<uint64_t>& params,const std::function<bool(uint64_t at,uint8_t&)>& read,const std::function<void(uint64_t at,uint8_t)>& write);
    void forget(){set_.clear();}
    const std::vector<uint64_t>& set()const{return set_;}
private:
    bool off_=false;std::vector<uint64_t> set_;   // the parameters written 0 -> 1 here
};

// ---- Catcher parameter patches while a placed group fights (kind.reinforce=false) ----
// The quad's "BringOtherCatcher" (DSCatcherBaseComponent's MsgDsAiAction 0x2a287e0, 0x2a299b5..0x2a29a4b; research
// 5a) brings min(P+0xb0 AppeaingCount + D+0x50 QuadAdditionalAppearingCount, R+0x20) - live quads, P the actor's
// parameter (actor+0xf0), D the difficulty entry 0x29be0f0 picks from P+0x38..+0x58 by the difficulty level. With
// reinforce off, P+0xb0 is 1 and every entry's +0x50 is 0 while a placed group with it fights; put back (only a value
// still as written) once none does. ParamPatch keeps the originals: set(at, value) records and writes once, release(at)
// puts one back, keep(ats) puts back every other.
constexpr uint64_t AppearingCount=0xb0,DifficultyFirst=0x38,QuadAdditional=0x50;constexpr size_t Difficulties=5;
class ParamPatch {
public:
    using Read=std::function<bool(uint64_t,uint32_t&)>;using Write=std::function<void(uint64_t,uint32_t)>;
    bool set(uint64_t at,uint32_t value,const Read&,const Write&);   // true when written now
    size_t keep(const std::vector<uint64_t>& ats,const Read&,const Write&);   // the others put back: their number
    size_t size()const{return saved_.size();}
    void forget(){saved_.clear();}
private:
    struct Saved {uint64_t at;uint32_t was,now;};std::vector<Saved> saved_;
};
// The places reinforce=false writes for a quad's parameter P (read: P's difficulty entries).
std::vector<std::pair<uint64_t,uint32_t>> quadNoReinforce(uint64_t parameter,const std::function<bool(uint64_t,uint64_t&)>& readPointer);

// ---- mercy (a catch never kills) ----
// While a placed catcher group with mercy=true fights, the catcher's eat event is sent to its "holds nobody" branch,
// the patch godmode makes (godmode.h EatBranch; live: a catch then ends without the Annihilation). Patched only from the
// exact original bytes; put back once no such group fights, unless godmode holds it.
enum class MercyStep:uint8_t {None,Patch,Restore};
MercyStep mercyStep(bool wanted,bool original,bool patched,bool ours,bool godmodeOn);
}
