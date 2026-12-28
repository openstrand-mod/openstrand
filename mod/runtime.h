#pragma once
// The runtime (Runtime): one game's mod state and its tick, implemented in the mod_runtime_*.cpp parts and mod.cpp.
// Every header those parts read is in runtime_headers.h (precompiled; keep it the first line of code here).
#include "runtime_headers.h"
#include "strandsay.h"
#include "hudcover.h"
#include "rowwords.h"
#include "firststeps.h"
#include "keyplace.h"
#include "keytaps.h"
#include "drivenative.h"
#include "drivewire.h"
#include "ownlook.h"
#include "enemysep.h"
#include "enemyattack.h"
#include "music.h"
#include "areachange.h"
#include "flow.h"
#include "comfortstep.h"
#include "rival.h"
#include "tour.h"
#include "buildalong.h"
#include "cutscene_game.h"
// The types the runtime holds only through a unique_ptr, declared here so that their headers stay out of
// runtime_headers.h: the parts that use one include its header (and so do mod.cpp, which makes the Runtime, and
// mod_runtime_tick.cpp, which ends it).
namespace mod::board {class Link;}
namespace mod::leap {struct Tie;struct World;}
namespace mod::beast {struct Blow;}
namespace mod::throwprops {struct Api;}
namespace mod::catchfeed {struct Edge;}
namespace mod::body {class Probe;}
namespace mod::environment {class Reader;}
namespace mod::groupreplay {class Group;}
namespace mod::hotload {struct Loader;class Host;}
namespace mod::lostcargo {class Reader;}
namespace mod::othervehicles {class Fleet;}
namespace mod::serverinfo {class Screen;}
// A one-off job on its own thread: the signature checks behind each native API read the whole code section (about
// 200 ms each, live 2026-11-09), which stalled the game thread when a feature first ran. They only read memory, so they
// run beside the game; the feature starts on the tick after its check is done.
template<class T> struct Background {
    std::future<T> job;bool started=false;
    void wait(){if(job.valid())job.wait();}
    bool ready(std::function<T()> make){
        if(!started){started=true;job=std::async(std::launch::async,std::move(make));}
        return job.valid()&&job.wait_for(std::chrono::seconds(0))==std::future_status::ready;}
};
#include <vector>
#include <future>
#include <utility>

// Every CARGO event type has one meaning: two features on one type swallow each other's events (cart cases once took
// the voidout's 17; the bt regression caught it).
// Retired types stay listed so that nothing reuses them while older builds may still send them: 8 (the partner's
// outfit) and 15 (its structure levels).
namespace wiretypes {
constexpr uint8_t all[]={2,3,4,5,mod::carry::WireType,mod::gear::GearWireType,8,mod::likes::WireType,mod::nametag::WireType,
    mod::enemies::WireType,mod::orders::WireType,mod::bts::WireType,mod::roads::WireType,15,mod::carryplace::WireType,mod::voidout::WireType,
    mod::carryplace::CartWireType,mod::signals::EventWireType,mod::signals::VitalsWireType,mod::bugmark::WireType};
constexpr bool distinct(){for(size_t i=0;i<sizeof all;++i)for(size_t j=i+1;j<sizeof all;++j)if(all[i]==all[j])return false;return true;}
static_assert(distinct(),"two CARGO event features share a wire type");
// ... and the core delivers it: a type above its limit is refused and the ordered stream stops at that event.
constexpr bool delivered(){for(auto t:all)if(t<1||t>ds::CargoTypeMax)return false;return true;}
static_assert(delivered(),"a CARGO event type is above the core's CargoTypeMax");
}
static_assert(mod::OthersMax==mod::others::MaxOthers,"config `others` and others.h agree on the most players");
namespace mod::shotrules { struct Shot; }
namespace mod::groupmenu { struct Act; }
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct PadShared {std::mutex lock;mod::pad::Player player;std::atomic<bool> enabled{false};std::atomic<uint64_t> calls{0},active{0};mod::spectate::ScriptedHold spectateHold;};
// This porter as the provider read him this tick (what the other players are sent).
struct Cache {
    uint64_t sampledAt=0;
    ds::State local;bool available=false, gated=true;
};
extern const diag::Host* diagnosticHost;
extern std::string error;
extern std::mutex lifecycle;
void checksum(uint8_t* b,size_t n);
void checksum(ds::Bytes& b);
void safePath(const std::filesystem::path& p);
std::string readConfig(const std::filesystem::path& p,size_t most=4096);   // a whole small file, throws when it is larger than that: a job may have mod::jobs::BytesMax
uint64_t nonce();
uint32_t currentThread();
extern PadShared padShared;
extern std::atomic<bool> chatTyping, spectatingNow, talkingNow, menuOpenNow, digitsNow;extern std::atomic<unsigned> flyingKey, listKey, writesNow;
extern std::atomic<unsigned> menuKey;
extern std::atomic<uint64_t> menuKeyFrom, menuKeyUntil;
bool rawKeyDown(unsigned vk);bool ownKey(unsigned vk);
bool modKey(unsigned vk);
inline mod::flyedit::Point worldPoint(const mod::flycam::Vec3& g){return {g[0],g[2],g[1]};}   // the game's z up to y up
struct Runtime final {
    mod::Config config;
    diag::Session diagnostic;mod::bugmark::Button bugButton;uint64_t flightAt=0;
    // Session progress and join-at-host: a decision and a log, plus one native move only with join_move native.
    uint64_t nextProgressRead=0;std::string progressReason;
    // End session progress block.
    std::unique_ptr<mod::discovery::Worker> discovery;
    mod::TimerResolution timerResolution;
    mod::Histogram networkTick, providerTick;
    uint64_t lastNetwork=0,lastProvider=0;
    uint64_t observedClockStep=0;

    std::timed_mutex mutex;std::atomic<bool> running{false};std::thread worker;
    // Where the game-thread tick is, for a stall report: a native game call that faults is resumed by the game's own
    // exception handling above the mod, so the mod's lock stays held and the mod stops (live 2026-11-07).
    // Time and memory reads in each stage of the tick, and in each feature's call (runFeature) as a stage of its own
    // (tickstages.h); once a minute, the stages whose slowest tick took over 1 ms are logged (TICK slow stages).
    mod::tickstages::Clock stages;
    // The local porter (localplayer.h: record, entity, components), its anchor and whether the game uses its double,
    // read once per tick (every stage used to read them again: hundreds of reads a tick; live 2026-11-09). tickId
    // advances at the start of each tick.
    uint64_t tickId=1,localTick=0,anchorTick=0,busyTick=0,busyEntity=0;mod::localplayer::Local localMemo;
    mod::puppet::Anchor anchorMemo;bool busyMemo=false;
    // The actor census of this tick (tickcensus.h): the actor manager's units, the MULEs, camps and gazers and the
    // floating carts, each read at most once per tick (under the tick lock) and shared by every stage. A stage that
    // changes them itself (a defeat, an alert, a teleport, a destroyed gazer, a cart made or removed) invalidates it.
    mod::census::TickCensus censusMemo;
    mod::census::TickCensus& censusNow(){censusMemo.tick(tickId);return censusMemo;}
    // A game call that changes what the census holds (a MULE's life state, a camp's phase, a gazer's life), wrapped so
    // that each call invalidates this tick's census: a reader after it in the same tick reads the game again.
    template<class F> F censusWriter(F f){
        if(!f)return f;
        return F([this,f](auto... a){
            if constexpr(std::is_void_v<decltype(f(a...))>){f(a...);censusMemo.invalidate();}
            else{auto r=f(a...);censusMemo.invalidate();return r;}});
    }
    // The entity registry (entityreg.h) on this tick's census: an actor's entity by the census's read of its weak
    // pointer (E4), and with entity_listener the world's adds and removals (E1; off by default, not proven live).
    mod::entityreg::Registry entityReg;mod::entityreg::Placement entityPlace;uint64_t entityNoteAt=0;
    uint64_t entityOfActor(uint64_t actor){const auto& c=censusNow().units(*sampler);entityReg.adopt(c,censusMemo.stats().builds);return entityReg.entityOf(actor);}
    void tickEntityListener(uint64_t now);
    void stopEntityListener();
    mod::localplayer::Local localNow();
    mod::puppet::Anchor anchorNow();
    bool doubleBusy(uint64_t entity);
    std::atomic<const char*> stage{"idle"};bool stallNoted=false;uint64_t ownedBody=0;std::function<void(uint64_t,bool)> parkSleep,parkVisible;
#ifdef MOD_FAKE_NETWORK
    std::unique_ptr<fakemem::Fake> fake;   // declared before the sampler that reads it
#endif
    std::unique_ptr<mod::discovery::Sampler> sampler;
    std::unique_ptr<mod::PresenceLog> presence;
    mod::GameProvider* game=nullptr;       // alias of provider when provider is "game"
    std::thread ticker;uint64_t ticks=0;bool poseAvailable=false;std::string poseReason="not read";
    mod::dispatch::Gate gameGate;
    uint64_t gameRejected=0;bool dispatchVerified=false,staleCommandNoted=false;
    std::filesystem::path puppetCommand;
    std::unique_ptr<mod::puppet::Probe> puppet;
    // The game's resident Sam double (double.h): never driven, kept to tell when the game itself uses it (a private room,
    // doubleBusy). twinCommand: puppet.double, the lab's `crowd N`.
    std::filesystem::path twinCommand;std::unique_ptr<mod::puppet::Double> twin;
    unsigned dressMask=mod::puppet::DressArtPartsInPlace;   // how the other players' bodies are dressed (puppet.h nativeDress)
    std::filesystem::path cargoCommand;std::function<void(uint32_t,const mod::puppet::Transform&)> cargoCreate;
    mod::cargo::Refusals cargoIdRefusals;   // ids the game cannot make, refused before CreateBaggage/CreateAndAddBaggageToPlayer (cargo.h)
    // Open-world spawner lab commands (spawners.h, puppet.cargo): what they made in this world (the MULEs by trap key, the
    // last catcher fight, the keep-clear window of catcherat_end 101/104), forgotten at a load.
    mod::spawners::Made spawnMade;
    // The spawners' and the boss API's own state (the retries, the hold routes, the arena loads, muleat's, the weapon slot
    // overflow's, the boss traces, put-backs and drops, the trap options and private parameters, the kept radii, the placed
    // spheres' porter, the quads' patch, the ghost's arena): SpawnerState in runtime_spawners.h, held in spawnerState
    // (featurestate.h) and read by mod_runtime_spawn.cpp and mod_runtime_registry.cpp alone. Each is described there.
    struct OptState;struct SpawnerState;mod::FeatureState<SpawnerState> spawnerState;
    static constexpr uint64_t SpawnRetryMs=120000;   // a refused cleanup line is tried again until then
    // catcherkeep / catcherfar: the territories kept alive (one engine reference each) and the one a far fight borrows.
    mod::spawners::FarState farState;
    static size_t arenaIndex(mod::arenakinds::Kind k);
    static size_t arenaIndex(mod::arenaload::Boss b);
    mod::muleat::Gate muleAtGate(bool gameContext);
    // The weapon slot overflow (weaponslots.h), installed once when armed bodies are first asked for (registry groups,
    // muleat); its chunks with no slot in use are given back at a world change.
    void ensureWeaponSlots();
    void trimWeaponSlots(uint64_t now);
    void runMuleAt(const mod::muleat::Command& c,bool gameContext);
    void tickMuleAt(uint64_t now,bool gameContext);
    mod::spawners::WarriorState warriorMade;
    mod::spawners::HiggsState higgsMade;uint64_t higgsWatchUntil=0,higgsWatchNext=0;   // higgswatch: the log of each owned Higgs
    // humanload (humanload.h): Higgs (index 0) and the WW1 soldiers (1) streamed by Location, given back by humanunload. A
    // complete load is handed to higgsMade / warriorMade as a "streamed" keep, which higgsat / warriorat use.
    std::array<mod::humanload::State,mod::humanload::Kinds> humanLoads;mod::humanload::CliffState cliffMade;mod::humanload::ActorState actorMade;
    static size_t humanIndex(mod::humanload::Kind k);
    // Several units at once (humanload.h ownedOn, sharedBy): a kind is held only by its own unit's owned actors, and an
    // owner's unit by the loads that share it.
    std::string humanBusy(mod::humanload::Kind k);
    // The streamed keeps go with their load: after a world change or a humanunload nothing may use them.
    void humanForget(mod::humanload::Kind k,uint64_t resource);
    void runHumanLoad(const mod::humanload::Command& c,bool gameContext);
    // For the keep-clear window: `loaded` is false in a load or a Game Over (the game's flags; unread: any gate), written
    // only in the world (a cutscene or another game event waits).
    mod::spawners::KeepClear::Look spawnLook();
    void tickSpawners(uint64_t now);
    // A keyed fight's key is free when nothing runs under it: a fight made under K whose record is no longer active (it
    // ended, or was the old world's) is forgotten here.
    bool keyFree(uint32_t key);
    // `multiboss` (lab, read only): the catcher manager's fight records and catcher units (multiboss.h), what the spawner
    // lines made here (keyed fights, borrowed territories, arena loads) and whether one more fight would be allowed now.
    // `multiboss cap [N]` (lab): the keyed-fight limit of the lab's spawner lines (fightCap; back to 4 at a world change).
    mod::multiboss::Cap fightCap;
    static_assert(mod::arenaload::PoolCeiling==mod::multiboss::MaxFights,"arenaload pool N follows the keyed-fight limit");
    void runMultiboss(const mod::multiboss::Request& r,bool gameContext);
    // retryUntil: a cleanup line tried again (0: from the command path).
    // arenascene / arenaload / arenaloaded / arenaunload (arenaload.h). A load that reads complete asks the keeps once:
    // catcherkeep of the boss's type (the nearest listed territory: the arena's), and for the scene route arenakeep 1 as
    // after a replay. By Location the mod's own streaming request keeps the arena's objects, so catcherkeep is all
    // catcherfar needs; arenaunload waits for catcherfar_drop 1.
    // The result: Complete when the command ran (arenaloaded: the load complete), Waiting (arenaloaded only) or Refused;
    // last: the last row it logged (its reason).
    mod::arenaload::Progress runArenaLoad(const mod::arenaload::Command& c,bool gameContext,std::string* last=nullptr);
    // The spawner lines' result for a caller that needs it (the titan and whale trap driver): false with spawnWhy when the
    // gate or the command refused. queue: a refused cleanup line is tried again by tickSpawners (the driver retries itself).
    bool runSpawner(const mod::spawners::Command& c,const mod::puppet::Anchor& anchor,bool gameContext,uint64_t retryUntil=0,bool queue=true);
    uint64_t titanBefore(const mod::spawners::Command& c);
    void spawnRefused(const std::string& why);
    void runSpawnerLine(const mod::spawners::Command& c,const mod::puppet::Anchor& anchor,bool gameContext,uint64_t retryUntil,bool queue);
    std::deque<mod::jobrunner::Post> jobPosts;   // a job's lines waiting for room in the command inbox (jobPostLines)
    struct SpawnNews {std::string verb,refused;uint32_t key=0;};
    std::vector<SpawnNews> spawnNews;   // what the spawner commands did (verb, refusal or "", a spawn line's tag), for tickJobs
    // ---- Titan and whale traps (bosstrap.h, docs/reference/features/jobs.md "Titan and whale traps") -----------------
    // The driver runs on the game thread (tickArenaTrap): each step through the lab commands' own guarded code (the
    // arena load's and the spawners' gates, pins and checks; no command lines). The job glue's want is taken in tickJobs
    // (arenaWanted); the driver's news go back to the glue at the next tickJobs (arenaNews). arenaLoadMine: the arena
    // load in arenaLoads[boss] is the driver's (a lab arenaload is never given back by it).
    // One driver per boss (index 0 titan, 1 whale, as arenaLoads): a titan trap's and a whale trap's fights may run at
    // once. A driver's fight is keyed (catcherfar ... K, catcherat_end 107 ID, catcherfar_drop 0 K) when another fight of
    // the spawner lines runs as it asks for its own; alone it takes the unkeyed lines, as before.
    // The drivers, the wants and news, the keys, what the job saw and the fake world's arenas: ArenaState in
    // runtime_arena.h, held in arena (featurestate.h) and read by mod_runtime_registry.cpp and mod_runtime_interface.cpp
    // alone (arenaLoadMine and the refusal notes are in SpawnRegState).
    struct ArenaState;mod::FeatureState<ArenaState> arena;
    static constexpr uint32_t ArenaKeyBase=0xfffff0;static constexpr uint8_t JobFights=2;   // the job default: two fights at once
    bool arenaAnyFight() const;
    // The catcher id of a driver's fight made in this world (NoActor: none).
    uint32_t arenaFightId(size_t i) const;
    std::string arenaStatusJson();   // the status's arena_trap(s) (and fake_arena(s)) members, each with its leading comma
#ifdef MOD_FAKE_NETWORK
    mod::bosstrap::Sandbox& fakeArena(size_t i);   // the fake world's arena of driver i (mod_test_arena_trap)
#endif
    // The boss API (bossapi.h): titans, whales, octopuses and quads placed at will. Its Director is stepped on the game thread (tickBosses);
    // its executor is the lab lines' own functions, so every check of theirs applies.
    mod::bossapi::Director bosses;
    // The Director's front door (bossfront.h): its place, release, step, census, preload and holds go through it; lab
    // builds lend the Director to the feature module while one holds it (docs/design/hot-reload.md step 6), and `bosses`
    // is then kept equal to the module's after each call, for every reader (the clamps, the traces, the option tick).
    mod::bossfront::Front bossFront{bosses};
    static constexpr size_t ParamSlots=128;   // private parameters (SpawnerState paramPool): mod memory, never freed
    static uint8_t* newParamPool(size_t n);
    // A held boss's territory: its fight ends when the porter leaves it (live sc5, sc6: the quad's 140 m ended at 173 m;
    // the titans' 400 m never did). Its radius T+0x80 raised to bossapi::HeldTerritoryM for held fights, the original
    // written back when the kind's arena is given back (territory -> original radius).
    void keepTerritory(uint64_t territory,mod::bossapi::Kind,bool led=false);
    void giveTerritories(mod::bossapi::Kind k);   // despawned bosses' territories still to drop (key -> since)
#ifndef MOD_FAKE_NETWORK
    // Each fight's trap options once it has its entity, then the calm boss's wake checks and the whale's notifies.
    // Every unknown of research/boss-options-research.md gets one line here, 10 s after the option took.
    void tickBossOptions(uint64_t now);
#else
    void tickBossOptions(uint64_t){}
#endif
    void tickPendingDrops(uint64_t now);   // held octopus/quad bodies put back on their circle (bossapi::putBack)
#ifndef MOD_FAKE_NETWORK
    void tickQuadTraces(uint64_t now);    // a held quad's writer (bossapi.h QuadTrace)
    void tickGhostTraces(uint64_t now);   // the ghost's end (bossapi.h GhostTrace)
#endif
    // Placed fights leave no cleared sphere (live gt3: a second ghost at the same point was refused "inside a cleared
    // sphere"): the centre of each placed fight's territory is kept while it fights and a minute after (bossapi.h
    // PlacedSpheres); a cleared sphere there is taken out. Forgotten at a world change.
    uint64_t placedSpheresAt=0;
    mod::bossapi::SceneFog sceneFog;   // `scenefog off`: the placed fights' own rain kept off (bossapi.h SceneFog)
    bool sceneFogLab=false;            // the lab's `scenefog off`; a group with the trap option weather=off asks the same while it lives
#ifndef MOD_FAKE_NETWORK
    void tickPlacedSpheres(uint64_t now);
#endif
    bool ghostCopyKept();
    bool ghostSourceKept();
    void runBossLine(const mod::bossapi::Command& c);
    void tickBosses(uint64_t now);
    // ---- The spawn registry (spawnreg.h): one front door for every boss and enemy ------------------------------------
    // `spawn KIND N X Y Z [behaviour] [spread M] [yaw D] [tag K]`, `spawned`, `despawn KEY|all|tag K` (puppet.cargo, the
    // lab's gate); a job's spawn trap posts the same line with its key (jobaction.h) and `despawn tag K` at its end. Each
    // family's backend is the spawners' own guarded code: bossapi's Director (titan, whale, octopus, quad), humanload's
    // loads with warriorat / higgsat / humanat, muleat (one State per group), btareas (one Holder per group).
    mod::spawnreg::Registry spawnReg;
    // The registry's own state (set up yet, the hands watch's bytes, the groups' MULE and BT holders, the patrol paths and
    // their counters and calls, the ground cast, the soldiers' pace, the life configs, the walkers' leash, the spawn
    // mode, the arena drivers' load and refusal notes, the live matrix's): SpawnRegState in runtime_spawnreg.h, held in
    // regState (featurestate.h) and read by mod_runtime_registry.cpp alone. Each is described there.
    struct SpawnRegState;mod::FeatureState<SpawnRegState> regState;
    // The front door (spawnfront.h): every place, release, step, preload, hold and census goes through it. Lab builds
    // lend the registry to the reloadable feature module while one holds it (docs/design/hot-reload.md, step 5); spawnReg
    // is then kept equal to the module's after each call, for every reader below. Otherwise it calls spawnReg directly.
    mod::spawnfront::Front spawnFront{spawnReg};
    // `handswatch on|off` (lab): the game's own hands sequence, whatever the mod spawned (tickHandsWatch).
    bool handsWatchOn=false;unsigned handsWatchLog=0;uint64_t handsWatchNext=0;std::string handsWatchState;
    mod::spawnreg::ByteWatch handsWatchH,handsWatchCrowd,handsWatchGazerBytes;uint64_t handsWatchGazer=0;static constexpr unsigned HandsWatchMax=400;
    void tickHandsWatch(uint64_t now);
    // `huntertar STAMP` (huntertar.h; lab, game thread, read only): one bounded snapshot of the hunter manager's tar
    // and crowd lists, taken only under the game's non-blocking shared SRW locks. hunterHold is not armed by the
    // observer (no gameplay writes); it is held here so a future target hold is cleared at a world change, never
    // restored across worlds.
    mod::huntertar::CrowdTargetHold hunterHold;uint64_t hunterHoldWorld=0;
    // The others' BT hunts in this game (group_bt_hunts, hunts.h): what each says, and the area this game made for it. Player 0 is the lab's:
    // `huntshow at X Y Z|tar 1|0|move X Y Z|off STAMP`, one at a place of one's choice.
    struct HuntUp{uint64_t entity=0,seenAt=0;};
    struct HuntState{mod::hunts::Others others;std::map<uint64_t,HuntUp> up;std::optional<mod::hunts::Said> lab;std::optional<mod::hunts::Api> native;bool tried=false;uint64_t world=0,madeAt=0,saidAt=0;};HuntState hunts;
    std::optional<mod::huntertar::HunterSnapshot> hunterSnapshot();void runHuntShow(const std::string& text,bool gameContext);void tickHunts(uint64_t now);
    void runHunterTar(bool gameContext);bool jobTitanHit(mod::bossmirror::Glue&,float amount,std::string& said);
    static constexpr unsigned HandsWatchLines=80;
    // The world going (the spawn registry's and the boss API's Look): a Game Over or an Annihilation (its flag, the
    // Game Over menu, PlayerDied: ui.h names, as arenaLook), and a load (the loading flags, only when read).
    std::pair<bool,bool> worldGoing();
#ifndef MOD_FAKE_NETWORK
    mod::patrolpath::Gate patrolGate(bool gameContext){
        mod::patrolpath::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();g.gameThread=gameContext;
#ifdef COOP_RELEASE
        g.release=true;
#endif
        if(!sampler)return g;
        const auto l=spawnLook();const auto going=worldGoing();
        g.loaded=l.loaded&&l.inWorld&&!going.first&&!going.second;
        sampler->read(sampler->base+mod::patrolpath::WorldRegistrySlot,&g.worldRegistry,8);
        sampler->read(sampler->base+mod::patrolpath::ActorManagerSlot,&g.manager,8);
        g.porter=anchorNow().entity;
        return g;}
    bool ensurePatrolApi();   // the patrol path calls, made once (a failure is said once)
    // route, or hold without follow: the members are switched onto the group's own path (soldiers on roam or follow get
    // one only to be made on: warriorat needs a registered path, and the forced destination steers them).
    static bool walksOwnPath(const mod::spawnreg::Group& g){const std::string mode=g.p.options.get("move.mode");
        return mode=="route"||(g.p.behaviour==mod::spawnreg::Behaviour::Hold&&mode!="follow");}
    // walkAt: the path of a group with no patrol of its own (follow, or a convoy copy's roam), made on the first need
    // only to start a member's walk (spawnreg::unstick): a hold loop round that point (the member's target then).
    uint64_t ensureGroupPatrolPath(uint32_t key,const mod::spawnreg::Group& g,bool forSoldier,std::optional<mod::spawnreg::Vec3> walkAt=std::nullopt,std::optional<mod::spawnreg::Vec3> walkFrom=std::nullopt,double aside=0);
#endif
    // ---- Beaten in a fight: each member's life (spawnreg.h life::), the registry's Backend::standing and `lifestate` ----
    struct LifeMember {uint32_t id=0;uint64_t actor=0;mod::spawnreg::life::Body body=mod::spawnreg::life::Body::Other;};
    // The members whose life is read, for a group of a kind that has one; nullopt: its kind has none (Higgs, Cliff, guns,
    // planes, bosses, BT areas without gazers yet, hands: only what the spawner holds counts).
    std::optional<std::vector<LifeMember>> lifeMembers(const mod::spawnreg::Group& g);
    // One member read with the registry's guard against a freed or reused actor (its live byte, its id) first.
    mod::spawnreg::life::Read lifeRead(const LifeMember& m,float* hp=nullptr);
    std::map<uint32_t,std::set<uint32_t>> lifeSeen;   // group key -> members seen in the world (life::seenFirst)
    std::optional<uint32_t> standingOf(const mod::spawnreg::Group& g);
    void spawnRegSetup();
    // The ground under a point (groundz.h), on the game thread: the physics query the MULE's ground projection makes.
    mod::groundz::Ground groundUnder(double x,double y,std::optional<double> hint);
    mod::groundz::Ground floorUnder(double x,double y,double z);   // at a height that is known: not the roof over it (groundz.h floorAt)
    mod::groundz::Ground floorNear(double x,double y,double z);    // at a guess, taken from a place nearby: not inside the hill either (floorOn), unless whoever looks is in there himself
    mod::groundz::Ground floorSaid(double x,double y,double z);    // at a height somebody wrote down: right if there is a floor, else a guess
    bool insideHill();                                             // whoever looks (the camera he builds with, else Sam) is under the land itself: in a tunnel, a cellar
    // The physics query for any ray (groundz.h RayCast), made once; empty when its code differs or off the game.
    mod::groundz::RayCast rays();
    // Where the nth of the cases laid out around a place goes (groundz.h layPlaces); nullopt: no floor known there. Looked at anew every few seconds.
    std::optional<mod::groundz::Vec3> layPlace(const mod::groundz::Vec3& at,unsigned nth);
    // A placement point checked (spotcheck.h): the point, or the nearest clear standable point when it is under the ground
    // or inside a rock or a wall, with a warning in the log naming WHAT. Never refuses. keep: judged and warned, not moved.
    mod::groundz::Vec3 spotNudged(const mod::groundz::Vec3& at,const std::string& what,bool keep=false);
    // A group's members on the ground under their own points, unless the trap keeps the given height (ground=keep).
    std::function<std::optional<double>(double,double,double)> groundFor(const mod::spawnreg::Placement& p);
    std::function<std::optional<double>(double,double,double)> groundFn();
    // Each member point of a group checked and nudged like the group's own (spotNudged), unless the trap keeps its heights.
    static std::vector<mod::spawnreg::Vec3> memberSpots(const mod::spawnreg::Placement& p);
    std::vector<mod::spawnreg::Vec3> spotsFor(const mod::spawnreg::Placement& p,std::vector<mod::spawnreg::Vec3> points);
    // A convoy spawn trap's boss life (trapsync): this game's keyed fight of a boss key, its life in percent (nullopt:
    // not read), and the lowering writer (`traplife`): never raised, never to zero (bossstate::hit, storyboss's writer).
    std::map<unsigned,std::vector<std::optional<float>>> trapLives;uint64_t trapLivesAt=0;
    std::optional<float> bossLifeOf(uint32_t key);
    void runTrapLife(const mod::spawnreg::TrapLife& t);
    // Trap members in the same place (trapsteer.h): a convoy trap made in every game (games=all) is said by its owner
    // (the trigger player's game or the host's) through STEER, twice a second, and followed by the others: the walking
    // kinds by the forced destination (leashGroups), bosses placed at the owner's place when far off (tickTrapSteer).
    // Their state (the owner and the mirror, the traps by owner, the clocks and counters) and the authority's (who is able,
    // the players near): TrapSteerState in runtime_trapsteer.h, held in steer (featurestate.h) and read by the registry,
    // world and BT parts alone.
    struct TrapSteerState;mod::FeatureState<TrapSteerState> steer;
    // sync=authority (authority.h): each member's authority, the game of the Sam it engages. Its copy there is awake and
    // says its place; every other game's copy is a puppet (AI asleep, placed by tickPuppets). authorityHeard feeds the
    // table before the mirror, so a hand-over's first pose is already taken from the new authority.
    mod::authority::Table trapAuth;
    // Enemy animation (enemyanim.h, sync=authority): every game frame the animation records of this game's awake
    // authority copies are gathered (enemyAnimFrame); once a tick they are said with their places through ACT
    // (tickEnemyAnim). A puppet is written from the latest sample its authority said, every frame, and placed between its
    // last two samples' places (one sample interval behind), so it moves and fights as the authority's copy does.
    // aimBody: the AI's body object + 0x10 (DSNpcIKAndAimComponent's aim source, 0x2ba4880): its aim point at +0x410
    // (three doubles, game axes) is used while bit 0x10 of +0x488 is set (0x2bc17e0); aimSet: this mod set that bit.
    // weapon: the entity's DSMuleWeaponComponent (vtable image+0x3dba588), its aim target +0x510..+0x54f (a point, and at
    // +0x540 an entity id: the gun's right-arm IK aims there, 0x2b543f0); the AI body's aim block (0x2ea13e0 writes it,
    // DSNpcIKAndAimComponent's upper body 0x2bc1c70 and look 0x2bc17e0 read it): +0x3e0..+0x427 targets and the look
    // point, +0x430/+0x434 the aim type, flags +0x488 (0x1 target, 0x2 second target, 0x4, 0x10 look).
    // aimHead: the AI body's first word when bound; checkedAt: the last full check (enemyanim::stillBound), ms.
    struct AnimBind {uint64_t actor=0,entity=0,manager=0,aimBody=0,weapon=0,aimHead=0,checkedAt=0;uint32_t layout=0,records=0;std::vector<bool> skip;};
    static constexpr uint64_t AimBlock=0x3e0,AimBlockBytes=0x48,AimType=0x430,AimFlags=0x488,WeaponTarget=0x510,WeaponTargetBytes=0x40,WeaponTargetId=0x540;
    static constexpr uint8_t AimFlagMask=0x17;
    enum AnimBlock : uint8_t {BlockAim=1,BlockAimType=2,BlockAimFlags=3,BlockWeapon=4,BlockShots=5,BlockEvents=6};   // BlockEvents: animmsg.h   // BlockShots: u8 aimed, u16 shots, float[4] aim
    // shots: the authority's shots since the last sample (the weapon state's per-frame count W+0x45c, read each frame) and
    // the last shot's aim point (W+0x390, used while W+0x450 has 0x40).
    // attack: the copy attacks (enemyattack.h: a Combat pulse or a shot, read every frame), said as the STEER Attacking flag;
    // attackManager/attackAt: the manager its attack records were found in and their indices.
    struct AnimMine {AnimBind b;mod::enemyanim::Gather gather;uint32_t shots=0;std::array<float,4> shotAim{};bool shotAimed=false;
        mod::enemyattack::Lock attack;uint64_t attackManager=0;std::vector<size_t> attackAt;};
    // A puppet's shots still to fire (pressed one frame, released the next) and the aim point to fire them at.
    struct AnimShots {uint32_t pending=0;bool held=false;std::array<float,4> aim{};bool aimed=false;uint64_t fired=0,refused=0;};
    // The enemy animation's and the final pose's state (the bindings, what was heard, the shots, the encoder and player,
    // the pose wraps, the lab switches, the counters): EnemyAnimState in runtime_enemyanim.h, held in animState
    // (featurestate.h) and read by mod_runtime_registry.cpp alone.
    struct EnemyAnimState;mod::FeatureState<EnemyAnimState> animState;
    void runEnemyAnimLab(const std::string& line);      // the lab's enemyanim write|pose|dump|camera lines
    // The weapon state W of a DSMuleWeaponComponent: (*(comp+0x68))[*(u8*)(comp+0xa0)] (its vt+0xa0, 0x2baded0).
    uint64_t weaponState(uint64_t comp);
    struct AnimHeard {mod::enemyanim::Sample s,prev;uint64_t from=0,at=0,prevAt=0;bool two=false,pulsed=false,shotsTaken=false;};
    const AnimHeard* animHeardOf(uint64_t key) const;   // the latest sample heard for a member (nullptr: none)
    // Lab (puppet_probe): every 200 ms an ENEMYPOSE line per awake copy and puppet: its key, role and every joint's
    // rotation (the model's current pose record, game_offsets.md "final pose destination"), to compare the games' logs.
    void enemyDescribe(uint64_t key,uint64_t entity,const char* role);   // ENEMYBIND: joint names and component vtables
    uint64_t lookAtOf(uint64_t entity);   // the entity's LookAtComponent (vtable image+0x3ef96d8), 0 when none
    bool readJoints(uint64_t entity,std::vector<float>& quats);
    static constexpr uint64_t AnimStaleMs=500;
    uint64_t animAimBody(uint64_t actor);        // the actor's AI body's aim block owner (body+0x10), 0 for none
    bool animStillBound(const AnimBind& b);      // its parts read again: the actor's entity, manager, weapon and AI body are the bound ones
    bool animFrameBound(AnimBind& b,uint64_t now);   // each frame: enemyanim::quickBound, and animStillBound every FullCheckMs
    // The final pose (enemypose.h, posehook.h): the authority's awake copies' joints (the model's pose record after the
    // animation, the IK and the rest of the game's own changes) are streamed in what the ACT payload leaves, and a puppet's
    // pose handlers write them over what its own network made, on the game's animation workers (poseBoard). Off
    // (`enemyanim pose off`, or an unpinned build): the animation records alone, as before.
    struct PoseShape {uint32_t layout=0;uint16_t joints=0;uint8_t hips=0;std::vector<uint8_t> importance;unsigned parts() const {return mod::enemypose::partsOf(joints);}};
    void posePartsOf(uint64_t key,const PoseShape&);              // its part keys known (posePartBase)
    uint64_t poseBaseOf(uint64_t key) const;                      // a part key's member (else the key)
    const PoseShape* poseShape(uint64_t entity);
    bool poseProven(const mod::posehook::Attachment&);           // the entity is still the one wrapped: its actor owns it and it reads as the same class
    uint64_t poseActorOf(uint64_t key);                          // the actor a member's puppet entity belongs to (0: unknown)
    void poseLetGo(const mod::posehook::Attachment&,uint64_t now);
    void poseRetry(uint64_t now);
    void poseForget(const std::map<uint64_t,uint64_t>& mines,const std::map<uint64_t,uint64_t>& puppets);   // the pose maps keep only current members
    void poseDrop();                            // every wrap undone (each entity is proven to be the wrapped one first; one that is not is only forgotten)
    // Game thread (reload, shutdown): every wrap and vtable slot of the pose, hit, animation-message and knowledge hooks put back and the workers drained.
    // False and why when something is left (the module must then stay loaded).
    bool restoreHooks(std::string& why);
    void poseHear(uint64_t from,const std::vector<uint8_t>&,uint64_t now);
    void poseSay(mod::enemyact::Payload&,uint64_t now);
    void poseTick(uint64_t now);                // wraps on this game's puppets, off the rest
    void poseFrame(uint64_t now);               // the pose to show now, published for the workers
    // Other players' skeletons (skeleton.h, partner_skeleton): this porter's final pose goes into their animation sample
    // (skeletonSay, in the controls pass), and each body shows its player's, written by its pose handlers on the animation
    // workers from a board of its own (skeletonShow, after the bodies are driven). skeletonDrop: every wrap undone.
    void skeletonSay(uint64_t porter,ds::Animation& mine,uint64_t now);
    void skeletonShow(uint64_t now);
    void skeletonDrop();
    bool skeletonAnimRegister(uint64_t player,uint64_t entity,uint64_t& animModel,uint64_t& animEntity,uint64_t& tryAt,uint64_t now);
    void skeletonAnimDrop(uint64_t model);   // a model out of the animate hook's table (animpose.h), drained; one that is not yet is asked again each tick
    bool skelAwake=true;                     // the porter is not loading or in a cutscene: the animate hook may force a body's update
    void skeletonRetry(uint64_t now);
    bool skeletonLeft() const;
    uint64_t crowdSelf=0;                       // this player's id among the others (crowdStart)
    void animDrop();                             // every binding and what was heard through it
    bool animBind(AnimBind& b,uint64_t actor);   // its entity, animation manager and layout; false while it has none
    void tickEnemyAnim(uint64_t now);            // game thread, each tick: who is whose, what was heard, ACT
    void enemyAnimFrame();                       // game thread, each frame: gather this game's, write and place puppets
    bool enemyAnimPlaces(uint64_t key,uint64_t now) const;   // a fresh sample places this puppet (tickPuppets leaves it)
    bool syncAuthority(const mod::spawnreg::Group& g);
    void authorityHeard(const ds::broadcast::SteerNews& n,uint64_t now);
    // Every live Sam (authority::Sam, game axes): this porter and each connected other player at his last known place.
    std::vector<mod::authority::Sam> liveSams();
    // Who can be fought (authority::Sam::able). This game's own Sam: not while down, caught, dead, in a game event or cutscene,
    // in a private room or loading (the presence flags he sends, ownLoading from tickSpawnReg, inEvent); `authority able
    // yes|no|auto` (lab) overrides it. Another player's: his presence flags (no protocol change), and the ACT able section
    // when he says it (ableHeard, fresh for AbleFreshMs): the lab override and what the flags cannot show (loading).
    int ableOverride=-1;static constexpr uint64_t AbleFreshMs=3000;
    bool ownAble();
    std::string authorityScores(uint64_t key,const std::vector<mod::authority::Sam>& sams,uint64_t now);   // ", player P threat T [unable]" per Sam, for the AUTHORITY lines
    // Hits on the copies, their authority's conditions, and threat (enemyhit.h; sync=authority). A hit by this game's player on
    // a puppet is sent to the member's authority through ACT (hitSend), which applies it to its awake copy (hitRecv, hitQueue
    // then applyHit), says the copy's condition back (hitSpeak) and the puppet follows it (hitConds): down by the game's own
    // defeat; no native get-up is known, so an up is only counted (ups_unsupported). Every game records the threat of every
    // hit it hears (witness), this game's own at once. The authority's own hits on its awake copy are threat only.
    mod::enemyhit::Sender hitSend{uint16_t(mod::nowMs())};
    // The rest of its state (hitRecv, hitSpeak, hitConds, the copies, the queues, the admission, hitHold, the native
    // records): HitState in runtime_hits.h, held in hits (featurestate.h) and read by mod_runtime_registry.cpp alone.
    struct HitState;mod::FeatureState<HitState> hits;
    std::optional<uint64_t> hitActorOf(uint64_t key) const;   // a tracked member's copy here (hitActors), nullopt: not tracked
    void queueLabHit(const mod::enemyhit::Ask&);              // a lab hit, for the next tick
    // Who may hit and ack (enemyhit.h Admission, Receiver::heard): the member's authority (now or just left) is the only game whose acks count;
    // a hit is applied only from a known player within reach; a STEER claim only from a known player (authority.h knownSource).
    bool hitFromAuthority(uint64_t from,uint64_t key,uint64_t now);
    // The STEER Attacking flag of a member this game is the authority of: its copy attacks (enemyattack.h); told when it changes.
    uint8_t memberAttacking(uint64_t key,uint64_t now);
    std::map<uint64_t,bool> memberAttackTold;uint64_t memberAttacks=0;
    std::set<uint64_t> rosterIds();                       // the players this game shows or the relay lists near (this game's own id not included)
    void hitOwnership(uint64_t now);                      // who owns what, told to the receiver before any hit of the tick is judged
    struct HitCounters {uint64_t followed=0,followSkipped=0,said=0,heard=0,applied=0,acked=0,dropped=0,witnessed=0,downs=0,upsUnsupported=0,ups=0,threatSaid=0,lab=0,replayed=0,replayFailed=0,nativeSaid=0,ignored=0;} hitStat;
    struct Vitals {float life=0,stamina=0,full=0,fullStamina=0;uint8_t cond=mod::enemies::Up;uint64_t comp=0;};   // comp: the MULE damage component whose pools these are (0: the actor's own; a soldier's warrior component is not one)
    std::optional<Vitals> readVitals(uint64_t actor);   // nullopt: not live, removed (state 5) or unreadable
    void tickEnemyHits(uint64_t now,std::vector<mod::enemyhit::Hit>& out);
    void localHit(uint64_t key,mod::enemyhit::Hit h,bool mine,const Vitals& v,uint64_t actor,uint64_t now,bool restore);
    // A followed copy (group_enemy_vitals): its authority's word on its life and stamina written into the pools, so that every screen shows the
    // same health (enemyhit.h follow). Not a hit by this game's player (hitSeen moves with it); a MULE's damage component only (soldiers: read only).
    void followVitals(uint64_t key,uint64_t actor,const Vitals& v,uint64_t now);
    // Lab: `authority mute SECONDS`: this game sends nothing to the relay (STEER and ACT) for that long, as a dropped link would, so the others see its
    // authority go silent; 0 ends it.
    uint64_t labMuteUntil=0;
    // A member this game's player just hit, or that lies: not claimed by him yet. Live 2026-12-02: the blow that killed a soldier
    // also raised its threat, so his game took it as it died and its own copy, still up, became the one that counts. After a
    // hit the member is left with its authority until that game's word on it (Say) came, HitHoldMs at most.
    static constexpr uint64_t HitHoldMs=1200,LeftMs=2500;
    bool fallenOrStruck(uint64_t key,uint64_t now);
    bool recoverCopy(uint64_t actor);
    void applyHit(uint64_t from,const mod::enemyhit::Hit&,uint64_t actor,uint64_t now);
    void carryPools(uint64_t key,uint64_t actor,uint64_t now);   // a member that became this game's: its copy starts from the old authority's word
    void defeatCopy(uint64_t key,uint64_t actor,uint8_t kind,uint64_t now);
    void runLabHit(const mod::enemyhit::Ask&,uint64_t now);
    // Native hits (mulehit.h, research/mule-hits.md): the game's own damage record captured on the puppets' copies (and, for the
    // threat, on this game's awake copies) through the damage component's vtable wraps, sent as hits with the record, and replayed
    // on the authority's awake copy. muleWatch tells the wraps which entities are whose (tickEnemyAnim, after the bindings);
    // drainMuleHits turns what they copied into hits (tickEnemyHits); polling (detect) runs only when the wraps are not installed.
    void muleWatch(const std::set<uint64_t>& mineKeys,const std::set<uint64_t>& puppetKeys);
    void drainMuleHits(uint64_t now);
    bool nativeReplay(uint64_t from,const mod::enemyhit::Hit&,uint64_t actor,const Vitals&,uint64_t now);
    bool nativeSettled(uint64_t key,const Vitals&,uint64_t now);
    void runMuleStats();
    void runMuleReplay(const std::string& text);   // lab: `mulehit replay on|off` (the D2 fallback control)
    void runAble(const mod::authority::Ask&);
    // A MULE that notices a Sam (muleengage.h; sync=authority): each awake member of this game is given the notice that makes
    // its AI fight the local porter when the sight rule says he is seen or heard, when he hits it, and at a hand-over when its
    // old authority said it was suspicious or fighting (or the claim came by threat); a copy that wakes calm gets the calm
    // reset first. The member's engagement (native state, or suspicious while noticed and not yet fighting) is said with its
    // condition (enemyhit Say::engaged). Every EngageEveryMs, after the hits of the tick (tickEnemyAnim).
    // Its state (each member's sight, keeper and native state; the AI calls; the lab lines; the counters): Engage and
    // EngageState in runtime_engage.h, held in eng (featurestate.h) and read by mod_runtime_registry.cpp alone.
    struct Engage;struct EngageState;mod::FeatureState<EngageState> eng;
    void queueLabEngage(const mod::muleengage::Ask&);   // a lab line, for the next tickEngage
    void tickEngage(uint64_t now);
    mod::muleengage::State engageRead(Engage&,uint64_t actor);   // the member's native state (fields, animation records by name)
    void runLabEngage(const mod::muleengage::Ask&,uint64_t now);
    // The words of the AUTHORITY line and the mstate/spawnmembers rows: engaged calm|suspicious|fighting, noticed yes|no, suspicion.
    struct EngageView {std::string engaged,noticed;double suspicion=0;};
    std::optional<EngageView> engageView(uint64_t key) const;
    void takeSteerNews(uint64_t now);   // every STEERED the client kept: the members' poses to trapMirror
    // A group's member i in its trap: its key (the trap's groups by key, each counted by its asked count, so every game
    // numbers them alike).
    std::optional<uint64_t> trapMemberKey(uint32_t groupKey,size_t i);
    bool trapMirrored(const std::string& owner);
    // Where this game last heard a mirrored trap member (trapMirror; nullopt: not heard or too old).
    std::optional<mod::authority::Vec3> mirroredPlace(uint64_t key,uint64_t now);
    // Each member of a group: its actor (0: none) and place in the game's axes (nullopt: not read).
    std::vector<std::pair<uint64_t,std::optional<mod::trapsteer::Vec3>>> memberPlaces(uint32_t key,const mod::spawnreg::Group& g,const std::optional<mod::bossstate::Snapshot>& snap);
    void tickTrapSteer(uint64_t now);
    void runSpawnLine(const mod::spawnreg::Command& c);   // placed in this frame when its files are in
    // Soldiers (MULE-family bodies) made from a streamed humanload: their unit resource's R+0x24 paced like muleat's pools.
    void paceSoldiers(const std::function<void(const std::string&)>& log);
    // The walking kinds' movement and awareness (spawnreg.h patrols; mule_goal.h): soldiers, MULEs and Demens on hold walk
    // a small loop round their home, on move.mode=route the drawn route, on follow after the porter, each step the
    // game's own forced destination; one that does not walk and is FarM off is teleported there. aware=alert: each member
    // is alerted for the porter once; aware=calm: its AI put to sleep, woken when the porter comes inside move.engage.
    // nativeSince: when the member was first left to the game's patrol on the group's own DSPatrolPath; nativeStalled:
    // it reached no node in patrolpath::StallMs and walks by the forced destination instead (patrolpath.h). leashed: a
    // held member past move.radius + patrolpath::LeashMarginM, steered back until within move.radius (patrolpath::drive);
    // engaged: move.engage and the porter inside it (its own AI); steering: the forced destination drove it last step;
    // refusedSince: the first of the forced destination's refusals on end (spawnreg::putThere, spawnreg::unstick);
    // nudged: it holds its follow group's path only to start a walk (released on arrival); lastNudge: the last walk
    // start; nudges, forced, puts (mstate): walks started, forced destinations written, times put there (teleported).
    // Each node its steering Patrol advances past is counted in patrolVisits with the native ones (one counter).
    struct Walker {uint64_t actor=0;mod::spawnreg::Patrol patrol;bool aware=false,asleep=false,life=false,speed=false,nativeStalled=false,leashed=false,engaged=false,steering=false,nudged=false;
        uint64_t nativeSince=0,refusedSince=0,lastNudge=0,movedAt=0;mod::spawnreg::Vec3 movedFrom{};uint32_t nudges=0,forced=0,puts=0,rounds=0;
        // sync=authority: puppet (another game's member here: placed by tickPuppets), slept (its AI asleep by that rule,
        // woken when this game takes it); puppetAt, yaw: the last step; steps, snaps, sleeps, wakes: counters.
        bool puppet=false,slept=false;uint64_t puppetAt=0;double puppetYaw=0;uint32_t puppetSteps=0,puppetSnaps=0,sleeps=0,wakes=0;};
    std::map<uint32_t,std::vector<Walker>> walkers;
    // The world's own camp MULEs and Demens under the authority scheme (worldmules.h; config group_enemy_authority). Each MULE
    // within reach of this porter is a member of the same table as a trap's (trapAuth, a key with bit 50: worldmules::worldKey);
    // its walker lives in worldWalkers, what this game read of its actor in worldInfo. seenAt: the look that saw it (nothing is read
    // through an actor a look has not seen in WorldFreshMs: the world frees them). eachAuthMember gives both sources, the trap's
    // members and these, to the code that is the same for both (the sleep and wake, the animation bindings, the hits, the
    // engagement, the puppets' placing).
    // Their state (WorldInfo, the walkers, what was heard, the camera of the tick, the counters): WorldMuleState in
    // runtime_worldmules.h, held in worldMules (featurestate.h) and read by mod_runtime_world.cpp and mod_runtime_registry.cpp alone.
    struct WorldInfo;struct WorldMuleState;mod::FeatureState<WorldMuleState> worldMules;
    // Enemies that perceive every Sam (perceive.h; config group_enemy_perceive): a stimulus for each other player's drawn body in the AI's
    // visual pool and the pick of whom an enemy attends to. Its state is in runtime_perceive.h, read by mod_runtime_perceive.cpp alone.
    struct PerceiveState;mod::FeatureState<PerceiveState> perceive;
    void tickPerceive(uint64_t now);
    bool calmRun()const;     // this porter plays a job whose players the world's enemies leave alone (jobs.h calm)
    bool calmTicks()const;   // the same, or the rule still has to be taken back
    void settle(uint64_t now);
    void leaveAlone(uint64_t now);   // that rule, given to the sensor and the scan poles
    void stopPerceive();   // every stimulus released and both detours out (the module is going away, or the world changed)
    bool selfViewWantCamera=false;        // the camera is wanted for the self view (selfview.h cameraNear), while the own body may stand in for Sam
    bool shotAimWantCamera=false;         // the camera is wanted for the shot aim at other players' bodies (shotaim.h), while a hostile run with full damage is under way
    std::string aimWhy_;mod::hostiledmg::Level aimLevel_=mod::hostiledmg::Level::Stamina;   // the last "HOSTILE state" line: why the aim is on or off
    bool puppetWantCamera=false;          // the camera of this tick is wanted, for a puppet's slide or snap (the HUD's job reads it)
    std::set<uint64_t> worldHandled;      // of the world MULEs followed, the ones (enemies::key) some game runs
    uint64_t enemyWorldIgnored=0;
    static constexpr uint64_t WorldFreshMs=600,WorldLookMs=200;
#ifdef MOD_FAKE_NETWORK
    void testWorldMule(uint64_t key,uint64_t* out);   // mod_test_world: followed, holder, epoch, handled, puppet steps of a herd MULE
#endif
    struct AuthMember {uint64_t key=0,actor=0;Walker* w=nullptr;bool world=false;uint32_t groupKey=0;size_t index=0;const mod::spawnreg::Group* g=nullptr;std::string tag;};   // tag: "group K kind member I" or "world 0xKEY", for the log lines
    // Every member with an authority: the registry's trap members (sync=authority; `bodies`: also those whose bodies are kept
    // after the trap was beaten) and the world's followed MULEs; only those the table knows and whose actor was seen lately.
    void eachAuthMember(uint64_t now,bool bodies,const std::function<void(const AuthMember&)>&);
    struct AiOps {bool reach=false;uint64_t ai=0;std::optional<uint8_t> state;};
    AiOps aiOps(uint64_t actor);                    // the member's AI as the game has it now (reach: the sleep and wake calls apply)
    void aiSleep(const AiOps&,uint64_t actor);void aiWake(const AiOps&,uint64_t actor);
    std::optional<std::array<double,3>> actorAt(uint64_t actor);   // its place when the actor is live
    bool puppetTeleport(uint64_t actor,const mod::enemyposes::Place&);
    // By this game's rule a member is its own (awake, its AI), nobody's (a world MULE no Sam is near: native here as in every game)
    // or another game's (asleep, a puppet). True: a puppet, which tickPuppets places.
    bool authorityAi(uint64_t key,uint64_t actor,Walker& w,bool world,const std::string& head,uint64_t now);   // head: the log lines' start
    void placePuppet(uint64_t key,uint64_t actor,Walker& w,const std::string& tag,uint64_t now);
    void poseRelease(uint64_t key);                 // the pose wraps of a member this game stops following, undone (its entity is live)
    // The frozen puppets (enemypuppet.h, config group_enemy_puppets): one Glue for the registry's members, one for the world's; null under the fake world.
    std::unique_ptr<mod::enemypuppet::Glue> puppetGlue[2];bool puppetGlueTried[2]={false,false};
    mod::enemypuppet::Glue* puppetGlueGet(bool world);
    // A followed copy kept off the local Sam's body (enemysep.h; config enemy_separate, off); the closest approach is measured always (the ENEMYSEP log line).
    void sepCopy(uint64_t actor,std::array<double,3>& at);
    mod::enemysep::Closest sepClosest;uint64_t sepAt=0,sepWhyAt=0;bool sepRan=false;std::string sepWhy;
    void tickEnemySep(uint64_t now);std::string sepWhyCounts();
    bool puppetFrozen(uint64_t key,bool world);   // this game's copy of a member is held by the game's own Occupied message now (a read)
    void tickPuppetFreeze(uint64_t now,bool world);
    // A camp's say in who holds its members (authority_camp.h, config group_enemy_camp_gate): the gate for Table::decide of the members of one group.
    struct CampMember {uint64_t key=0,actor=0;std::array<double,3> at{};bool loaded=false;};
    std::map<uint64_t,mod::authority::camp::FlipWindow> campFlips;
    std::optional<mod::authority::CampGate> campGate(uint64_t group,const std::vector<CampMember>&,const std::vector<mod::authority::Sam>&,uint64_t now);
    void campNoted(uint64_t group,uint64_t now){campFlips[group].add(now);}
    void tickPuppets(uint64_t now,bool worldOnly=false);   // the registry's trap members, or (worldOnly) the world's MULEs alone: every tick, whatever the registry is doing
    void ensureLeashApis();                         // the teleport and the AI calls the walking kinds and the puppets use, once (not before the registry is set up)
    void tickWorldMules(uint64_t now,std::vector<mod::trapsteer::Member>& mine,std::set<uint64_t>& authKeys,std::vector<mod::authority::Sam>& sams,bool& samsRead);
    bool worldPuppetsHeld();                       // this game holds a MULE for another game (a puppet followed here)
    struct GateView {std::vector<uint64_t> carriers;bool held=false,runs=false;};
    GateView worldPuppetCarriers(uint64_t now);    // the baggage gate's puppets (their carrier components) and whether this game runs a MULE
    void worldForget(const char* why);              // the world went: nothing is read or called, everything forgotten
    void worldWake(const std::vector<uint64_t>& keys,const char* why,uint64_t now);
    void worldRestore(uint64_t now);                // every slept copy woken (the mod's feature module is reloaded)
    void runWorldMules();
    // The world's own gazers under the same scheme (btworld.h, mod_runtime_bts.cpp; config group_enemy_authority). A gazer near this
    // porter is a member of trapAuth with a key of bit 49 (bt_identity::memberKey); wbtAuth is the BT interest rule over that same
    // table. Its walker lives in wbtWalkers, what this game read of its actor in wbtInfo. A puppet's AI is asleep and its knowledge
    // component's update is skipped (btprobe.h "Pause"); it is placed every frame from the authority's samples and its joints come with
    // the pose stream. wbtMineEntity / wbtPuppetEntity: member -> entity of the awake copies this game says and of the slept puppets
    // it writes (the pose stream and the animation samples read them).
    // Their state (WbtInfo, the walkers, what was heard, the native calls, the counters): WorldBtState in runtime_worldbts.h,
    // held in wbt (featurestate.h) and read by mod_runtime_bts.cpp and mod_runtime_registry.cpp alone. wbtAuth stays here:
    // it is made on trapAuth.
    struct WbtInfo;struct WorldBtState;mod::FeatureState<WorldBtState> wbt;
    mod::bt_authority::Table wbtAuth{trapAuth};
    void tickWorldBts(uint64_t now,std::vector<mod::trapsteer::Member>& mine,std::set<uint64_t>& authKeys,std::vector<mod::authority::Sam>& sams,bool& samsRead);
    void wbtForget(const char* why);                // the world went: nothing is read or called, everything forgotten
    void wbtWake(const std::vector<uint64_t>& keys,const char* why);   // slept copies woken (when their AI still reads as asleep), their suppression lifted, their records dropped
    void wbtRestore();                              // every slept copy woken (the mod's feature module is reloaded)
    void wbtSuppress();                             // the knowledge skip set: the slept puppets' knowledge components
    bool wbtAi(uint64_t key,Walker& w,WbtInfo& info,const std::string& head,uint64_t now);   // a member's AI by this game's rule; true: a slept puppet
    void wbtFrame(uint64_t now);                    // game thread, each frame: the slept puppets placed
    void wbtSay(std::vector<mod::enemyanim::Sample>& out);   // this game's awake gazers' places and headings
    void wbtHits(uint64_t now);                     // life lost on a puppet, said to its authority
    void wbtApplyHit(const mod::enemyhit::Applied& a);       // a hit heard for a gazer this game runs
    bool wbtApi();                                  // the native calls (once), false when unavailable
    std::map<uint64_t,uint64_t> poseEntities(bool mine) const;   // member -> entity: the MULEs' and gazers' awake copies (mine) or puppets
    static void animPlaceAt(const AnimHeard&,uint64_t now,std::array<double,3>& at,double& heading);   // the place between the last two samples
    void runWorldBts();
    bool worldTracked(uint64_t key) const {return mod::worldmules::isWorld(key)&&trapAuth.find(mod::authority::bare(key))!=nullptr;}
    std::function<bool(uint64_t,const mod::enemyposes::Place&)> leashTeleport;std::optional<mod::mulegoal::AwareApi> awareApi;bool leashTried=false;
    bool walkStart=true;   // `walkstart on|off` (lab): spawnreg::unstick's walk first, else putThere alone
#ifndef MOD_FAKE_NETWORK
    void leashGroups(uint64_t now);
    // sync=authority's puppets (authority.h): each copy of another game's member placed toward the authority's place
    // (trapsteer::Mirror::where, carried forward by its speed) in small steps every PuppetEveryMs, its AI asleep.
    // `authority [tag K]` / `authority give tag K [member M] PLAYER|me|auto` (lab, authority.h): each sync=authority
    // member's authority, and the pin.
    void runAuthority(const mod::authority::Ask& a);
#endif
    std::vector<std::pair<std::string,uint64_t>> playerBodies();
    std::vector<uint64_t> groupActors(uint32_t key,const mod::spawnreg::Group& g);
    // `animvars` (lab, read only): every animation variable of the nearest live walking group's members (the entity's
    // AnimationManager component: +0x50 the count, +0x58 48-byte slots: +0 the name, +0x20 the value as f32 or a byte),
    // one ANIMVARS line each: for finding what a MULE's walk sets, so a puppet (authority.h) can be made to walk.
    void runAnimVars();
    // `animset NAME b|f VALUE` (lab, game thread): sets one animation variable, by its slot name, on every member of the
    // nearest live walking group, through the game's setters behind liveAnimationControl. For a puppet's walk (Move, Speed).
    void runAnimSet(const std::string& name,char kind,float value,bool gameContext);
    // `animcopy SRC DST [OFFSET_M]` / `animcopy off` (lab, game thread, PROBE ONLY): every game frame, every animation
    // control of registry group SRC's first member is written into group DST's first member (records matched by name;
    // a record's type is learnt from its values: a raw 0/1 is a bool, anything else a float), and DST is put at SRC's
    // place moved OFFSET_M (default 6) along the world x axis, with SRC's heading. For a puppet animated only from its
    // authority's controls (research/multi-sam-authority.md, "A puppet animated from its authority").
    struct AnimCopy {bool on=false;uint32_t src=0,dst=0;double offset=6;uint64_t srcE=0,dstE=0,srcM=0,dstM=0;
        std::vector<int> map;std::vector<int8_t> type;uint64_t frames=0,sets=0,places=0,misses=0,lastNote=0;std::string why;
        bool placeOnly=false;   // `place`: only the placement (the control: how different the poses are without the copy)
        double diffSum=0,diffMaxSum=0;unsigned diffN=0;};
    // The two members' skeleton poses (game_offsets.md, "final pose destination": model entity+0xb8, record k = model
    // +0x250, skeleton +0x190+0x70k (joint count +0x20), local joints +0x1a0+0x70k, 0x30 bytes, quaternion first):
    // the mean and largest angle (degrees) between their joint rotations; nullopt when either cannot be read or the
    // skeletons differ in joint count.
    std::optional<std::pair<double,double>> poseDiff(uint64_t e1,uint64_t e2);
    AnimCopy animCopy;
    void runAnimCopy(const std::string& args,bool gameContext);
    void tickAnimCopy(uint64_t now,bool gameContext);
    void animCopyFrame();
    // `btprobe ...` (btprobe.h; lab, game thread): the BT probe's lines, its per-frame work and the porter it reads from the tick.
    mod::btprobe::Probe btProbe;bool btProbeBound=false;uint64_t btProbeWorld=0;mod::btprobe::Vec3 btProbePorter{};bool btProbePorterKnown=false,btProbeInWorld=false;
    void runBtProbe(const mod::btprobe::Command&,bool gameContext);
    // `wcargo ...` (worldlab.h; lab, game thread): the shared world cargo readers and the W4 tag write.
    mod::worldlab::Tagger worldTagger;
    void runWorldLab(const mod::worldlab::Command&,bool gameContext);
#ifndef COOP_RELEASE
    std::unique_ptr<mod::held::AssetSpawn> labAsset;
    uint64_t labAssetPorter = 0;
    bool labAssetReady(uint64_t porter);
    void tickLabAsset(uint64_t now);
    void runLabAsset(const std::string& line, uint64_t now);
#endif
    void runLabLine(bool gameContext,uint64_t now);   // one puppet.cargo line, routed by its verb (labverbs.h, mod_runtime_lab.cpp)
    // `vehicletackle arm|fire|status|reset ...` (vehicletackle.h, F4; lab, game thread): the explicit one-shot bracket
    // call and its read-only acceptance observer. Normal play never calls this.
    void runVehicleTackle(const std::string& line, bool gameContext, uint64_t now);
    void muleFixDump(const std::string& uuid,const char* when);   // `wcargo mulefix`: that MULE's category 4/5 records now and, once, about 2 s later
    std::string muleFixUuid;uint64_t muleFixLogAt=0;
    void tickBtProbe(bool gameContext);
    void btProbeFrame();
    // `prompt ...` (promptlab.h; lab, game thread): records in the game's own action-icon list, so the game's prompt shows over a
    // drawn other player's body; its per-tick follow and the drop on a world change.
    mod::promptlab::Lab promptLab;
    mod::promptlab::RowLab promptRow;   // `prompt row ...`: the direct HUD row, added through the call at 0x27da09b
    mod::promptlab::Frame promptFrame(bool& ok);
    void runPromptLab(const mod::promptlab::Command&,bool gameContext);
    void tickPromptLab(bool gameContext);
    // `uiprobe ...` (uiprobe.h; lab, game thread): native UI channels the mod does not use yet (telop markup, info-log colour,
    // timer rows, operation guide, order tracker, DataSource tree, prototype subtitle, the function bitset).
#ifndef COOP_RELEASE
    mod::uiprobe::Lab uiProbe;
    mod::uiprobe::Frame uiProbeFrame();
    void runUiProbe(const mod::uiprobe::Command&,bool gameContext);
    void tickUiProbe(bool gameContext);
#endif
    // Write watch, lab tooling (writewatch.h, research/write-watch.md): `watch ADDR [LEN] [w|rw|x] [SECS] [HITS]` arms a
    // debug register on every thread of the game, `watch off|list`, `watchreport`. The handler only counts into the
    // engine's table; new rows, timeouts and the hit limit are told here twice a second.
    mod::writewatch::Controller writeWatch{mod::writewatch::engine::table()};
    uint64_t writeWatchAt=0,writeWatchTold=0,writeWatchImageSize=0;bool writeWatchRunning=false;
    mod::writewatch::Format writeWatchFormat();
    std::optional<uint64_t> writeWatchAddress(const mod::writewatch::Where& w,std::string& why);
    void writeWatchCleared(unsigned slot,const std::string& why);
    void runWriteWatch(const mod::writewatch::Command& c);
    void tickWriteWatch(uint64_t now);
    // The spawn mode (the Strandbox open, or a job under way; config spawn_preload): every spawnable kind's files loaded at
    // its start with their pools sized up front (spawn_pool, spawn_boss_pool) and held until it ends; then, or at a world
    // change, every idle load is given back at once. The process memory before and after is logged.
    bool spawnModeLab=false;   // the lab's spawnmode switch; the mode's state is in SpawnRegState
    static double processMb();
#ifndef MOD_FAKE_NETWORK
    void tickSpawnMode(uint64_t now);
#endif
    // A group beaten by its members' life keeps its bodies BodyMs (the dead and the knocked out do not vanish the moment
    // the last one falls); then its spawner gives them back as for any group gone.
    static bool bodiesKept(const mod::spawnreg::Group& g,uint64_t now);
    void tickSpawnReg(uint64_t now);
#include "mstate_glue.inc"
#include "tarstructs_glue.inc"
#include "labreads_glue.inc"
    bool arenaKept(uint8_t type);
    mod::bosstrap::Result arenaStep(size_t i,mod::bosstrap::Step step,const mod::bosstrap::Want& w,std::string& why);
#ifndef MOD_FAKE_NETWORK
    // A titan fight's entity out of the world after its actor's release (bosstrap.h TitanEntity; live tgo1: the release
    // alone left it to the load, whose teardown removed its children first and crashed in its MsgPrepareForRemoval).
    // The engine's own removal 0x235b8f0(entity), pinned with the world's vt[+0x20] it reaches; on the game thread.
    // Any other catcher's body out of the world after its actor's release (instant despawn; bosstrap.h bodyEntity): the
    // same removal and pins as a titan's, without its children's checks (removing it removes its attached children).
    void bodyLeave(uint64_t entity);
    void titanLeave(uint64_t entity);
#else
    void titanLeave(uint64_t){}
    void bodyLeave(uint64_t){}
#endif
    // The world for the boss drivers and the lab titans' Game Over watch (bosstrap.h Look). Native builds.
    mod::bosstrap::Look arenaLook();
    // The lab's titan fights in a Game Over (bosstrap.h GameOverWatch): ended by id, each entity taken out (runSpawner).
    mod::bosstrap::GameOverWatch labOver;
    void tickLabTitans(uint64_t now);
    void tickArenaTrap(uint64_t now);
    std::filesystem::path bodyCommand;std::unique_ptr<mod::body::Probe> body;   // own-body experiment (body.h)
    // More Sams (others.h): bodies made and driven exactly like the partner's own body. bodyParts gives the game's calls
    // for one more (native builds only). crowdBodies is the lab command "crowd N" in puppet.double: N bodies standing in
    // rings around the partner (or around this porter while no partner is shown), all with the partner's animation; it
    // answers how many Sams one game holds and nothing of it is on the wire. otherBodies are the other players' bodies.
    std::function<mod::others::BodyParts()> bodyParts;
    std::unique_ptr<mod::others::Bodies> crowdBodies,otherBodies;size_t crowdWanted=0;
    // The plan's and the relay's state, the crowd's tick timings and the nearest-player pick: OthersState in
    // runtime_others.h, held in othersState (featurestate.h) and read by mod_runtime_presence.cpp and
    // mod_runtime_events.cpp alone.
    struct OthersState;mod::FeatureState<OthersState> othersState;
    // Other players drawn as the characters they chose (charbody.h, mod_runtime_characters.cpp; CharactersState in
    // runtime_characters.h). puppet.character is the lab's command to force one.
    struct CharactersState;mod::FeatureState<CharactersState> charState;std::filesystem::path characterCommand;
    void tickCharacters(const mod::puppet::Anchor& anchor,bool event,uint64_t now);
    void takeCharacterCommand();
    void charactersFrame(bool mounted=false);                  // every game frame between ticks: the shown character bodies, their poses, carriers and cases go on (glide.h)
    void charactersCases();                  // after tickStack: their cases go where the body was put this tick
    void othersGlide(const mod::puppet::Anchor& anchor,bool stopped);   // before otherBodies->drive: each Sam body's goal is its line's place now
    void othersFrame(bool mounted=false);                      // every game frame between ticks: the driven Sam bodies and the cases on their back go on (glide.h)
    void othersCases();                      // after tickStack: their cases go where the body was put this tick
    // Other players who ride (rideseat.h): the vehicles drawn here (this porter's own, the followers of the others' and their display
    // vehicles), each one's path as drawn in the last frames, and where a rider sits in one of them now. A passenger's seat, once found,
    // is kept for the ride while its vehicle is drawn (riderSeats, rideseat::Seating).
    struct RiderVehicle{uint64_t entity=0;uint8_t kind=0;uint64_t owner=0;std::optional<mod::puppet::Transform> placed;};   // owner: whose vehicle it is (0: this porter's own); placed: a fleet display vehicle's playback pose (rideseat.h placedUsable)
    std::vector<RiderVehicle> riderVehicles();
    void ridersFrame();                      // every game frame, before the bodies: each vehicle's path goes on
    std::optional<mod::puppet::Transform> riderAt(uint64_t player,const ds::State& state,bool aheadOne,mod::puppet::Transform* exact=nullptr);
    std::optional<mod::puppet::Transform> mountOf(const mod::others::Shown&);   // on a monster that somebody leads: the frames move him after it (mounted)
    void meterRider(uint64_t body,const mod::puppet::Transform& exact);
    const mod::others::Shown* shownOf(uint64_t player) const;   // that player as this tick's tickOthers left him, or nothing
    std::map<uint64_t,mod::rideseat::Track> rideTracks;double rideFrameAt=0,rideFrameMs=16;uint64_t ridePorter=0;mod::rideseat::Meter rideMeter,rideMatch;int rideMatchMissed=0;uint64_t rideMeterAt=0;
    std::map<uint64_t,mod::rideseat::Seating> riderSeats;std::map<uint64_t,mod::rideseat::Vec> riderSamples;std::map<uint64_t,uint64_t> driveEntities;   // driveEntities: player -> his follower while it follows
    std::optional<mod::puppet::Transform> packAgainst(uint64_t key,uint64_t body);   // the backpack copy that player's body wears, seen from the body, as the last frame drew both
    void updateEveryFrame(uint64_t body,uint64_t& done,const char* who);             // the game updates that body in every frame it draws (once per body)
    void tickCharacterPoses(uint64_t now);   // poses on the shown character bodies (charpose.h; mod_runtime_registry.cpp, after skeletonShow's own bodies)
    void characterPoseDrop();                // every body out of the animate hook, their board entries cleared
    void charMenu(bool away);                // before the others' bodies are planned: is this only the player's own cargo menu (their gear then stays on the characters)
    uint64_t gearSettle() const {return calmEvent.calm()?mod::activeTimers().gearCalmSettleMs:mod::activeTimers().gearSettleMs;}   // how long after a game event gear is read and copied again
    bool charGearStays(uint64_t player);     // ... and that player is drawn as a character with a body
    uint64_t charWears(uint64_t player);     // the character body that player's gear goes on while there is no Sam body of theirs; 0: none
    uint64_t charBodyOf(uint64_t player);   // the entity of that player's shown character body, 0 when their Sam body is shown
    // Looks on the character bodies (charlooks.h, mod_runtime_charlooks.cpp; CharLooksState in runtime_charlooks.h; stage 8).
    struct CharLooksState;mod::FeatureState<CharLooksState> charLooksState;
    void charLooksStamp(mod::looks::Looks&,uint64_t porter);                  // this porter's skeleton and hood into the looks he sends
    void tickCharLooks(uint64_t now,uint64_t world,bool stopped,bool event);  // the exo carriers (after the bodies' own tick)
    void tickCharLooksDress(bool away,uint64_t now);                          // colours, tints and covered head items (with the looks)
    uint64_t charCarrierOf(uint64_t player);   // the carrier in the animate hook for that player's body: it gets the body's pose
    void charBoardClear(uint64_t entity);      // that entity's pose board entry cleared (mod_runtime_registry.cpp)
    uint64_t charTagBody(uint64_t player);     // the character body that player's name tag stands on (0: their Sam body)
    double charTagLift(uint64_t body);         // the tag's height over that body's feet, metres
    bool animHookUp();                       // the animate hook, installed by its first caller at start-up (animpose.h); true while it is up
    mod::enemypose::Board& characterPoseBoard();   // the board the animate hook reads the players' poses from (skeleton.h)
    // The self view (selfview.h, mod_runtime_selfview.cpp; SelfViewState in runtime_selfview.h): this player sees themself as their
    // own character. selfBodyOf: the self body's entity while it stands in for the porter, else 0 (the porter's own pieces are hidden
    // then); selfBodyLive: while charbody keeps it live, standing in or not (the copies of his gear stay on it, chargear.h SelfWait).
    struct SelfViewState;mod::FeatureState<SelfViewState> selfState;
    void tickSelfView(uint64_t now);
    void selfViewFrame();                 // every game frame between ticks: the self body, its pose, gear and cases follow Sam
    uint64_t selfBodyOf() const;
    uint64_t selfBodyLive() const;
    void selfViewDrop(const char* why);      // Sam shown again and the self body taken away (shutdown, reload)
    // The figure of the cargo menu as the own character (menufigure.h, mod_runtime_menufigure.cpp): a second body in its place.
    struct MenuFigureState;mod::FeatureState<MenuFigureState> menuFigure;
    void tickMenuFigure(uint64_t now);
    void menuFigureFrame();
    void menuFigureDrop();
    // One hand-in for the whole group (onehandin.h; mod_runtime_onehandin.cpp).
    struct OneHandinState;mod::FeatureState<OneHandinState> oneHandin;std::map<uint64_t,std::string> orderTitles;   // the orders' names, kept past their end
    void hearOneHandin(const mod::groupevents::Answer&);
    bool finishesItself(uint64_t mission) const;   // a friend's hand-in finishes it here too
    void stepOneHandin(uint64_t now);
    void tickOneHandin(const mod::storycases::View&,const mod::storycases::Settings&,uint64_t now);
    // The copies of the backpack under their load (packlook.h; mod_runtime_packlook.cpp).
    struct PackLookState;mod::FeatureState<PackLookState> packLook;
    void tickPackLooks(uint64_t now);
    void packLooksFrame();
    // Other players (others.h), presence only: a body each, besides the one partner. Config `others` is the most there
    // may be (0 = off). Through the relay's broadcast mode (`crowd`, crowd.h: one client for everybody); `others` is that
    // Crowd, and everything past the transport uses it.
    std::unique_ptr<mod::others::Players> others;mod::crowd::Crowd* crowd=nullptr;
    mod::deathpose::Tracker deathPose;mod::photomode::Guard photoGuard;bool photoModeNow=false,pauseOnlyNow=false;
#ifdef MOD_FAKE_NETWORK
    std::atomic<bool> fakePhotoMode{false};std::atomic<uint64_t> fakeUiFlags{0};std::map<uint64_t,uint32_t> fakeOtherActions;
#endif
    bool othersAway=false;   // a game event is on: no other player has a body (tickOthers)
    std::vector<mod::others::Shown> othersShown;   // the other players as of this tick's tickOthers (their labels use it)
    mod::controls::Gather othersGather;std::atomic<bool> othersControls{false};   // this porter's controls for them (under controlsLock)
    // ---- SEAM: the transport for other players. ---------------------------------------------------------------------
    // One client for everybody (crowdStart): relayPoll hands it the relay's datagrams, and in the fake world the test
    // carries them (mod_test_relay_*). send(data, size) is one datagram to the relay.
    void crowdStart(uint64_t self,ds::broadcast::Client::Send send);
    void othersStop();
    // `now` is the network loop's time for this pass, the one its tick is given. A later reading here put a session's
    // last receive after the tick's time, and the core's timeout (then an unsigned difference) fired at once (live
    // 2026-11-16: sessions dropped and reconnected all the time). The core no longer does that (CORE.md, "times out
    // of order"); one clock per pass stays the rule, so that lateness and delay are measured on one reading.
    // The relay (core/broadcast.h; config relay, relay_key, player_id): a second UDP socket connected to the players' own
    // server, which says who is near and copies the updates to them. Polled by the network thread under `mutex`.
    uint64_t relayIn=0;   // datagrams from the relay (the socket, its state and the other counters are in OthersState)
#ifdef MOD_FAKE_NETWORK
    // The fake world has no relay socket: the test is the socket; it takes the client's datagrams for the relay from
    // relayOutgoing and hands over the relay's (mod_test_relay_*).
    std::deque<std::vector<uint8_t>> relayOutgoing;
#endif
    // Other players need a relay: `others` alone starts no client and sends nothing.
    bool relayWanted() const;
    void relayStart();
    // The relay's datagrams for the client (the client itself ticks in crowd->tick, after this), and the
    // notes. Where this porter is goes to the server from Crowd::local.
    void crowdPoll(uint64_t now);
    void relayPoll(uint64_t now);
    void linkStateWrite(uint64_t now);   // link-state.txt for the launcher (core/netstats.h)
    void relayStop();
    // The other players' bodies (game thread, after the partner's): each goes to its own player's interpolated pose with
    // that player's animation sample; hidden while the player is stale, away or in a private room and during a local
    // game event; removed when the player has left.
    // Cheaper bodies far away (bodylod.h; config body_detail_metres, default 30, and body_hide_metres, default 0 = off):
    // beyond the detail distance a body casts no shadow (Entity_ExportedSetShadowCastingEnabled 0x234cfa0, children
    // included) and runs no cloth simulation (SkinnedModel_ExportedSetPBDMaxDistanceMultiplier 0x239f5a0 with 0, the
    // skinned model at entity+0xb8, the value at +0x384); when it comes near again the shadow is on again and the cloth
    // value is the game's own, read from the body before anything was set. Beyond the hide distance it is hidden and
    // asleep (a Want without a goal) and is a far player for the HUD markers. Only the mod's bodies of other players are
    // touched (the partner's and the lab's crowd are not), only after the calls' code was checked once (perfCallsUsable).
    // Lab switches, to measure, over the policy (puppet.cargo): `perfrate R` 0..6 = 10/15/30/60/120/144/240 Hz and 9 =
    // the game's own (the per-entity update rate, 0x235f5a0, entity+0x204), `perfshadow 0|1` and 9 = the policy's,
    // `perfhide M` metres instead of body_hide_metres (0: the config's), `perffar M` metres: the lab's rate, shadow,
    // detail level and cloth only beyond it, 0 = every body; `perfminlod N` (99: the game's own): the body's lowest detail
    // level, as ForceMinimumLodComponent sets it (0x237c930(rep, N), rep = entity+0x60, rep+0x80 the entity); `perfpbd P`
    // (percent, 999: the policy's): the cloth simulation's distance multiplier.
    uint32_t perfMinLod=99,perfPbd=999;
    uint8_t perfRate=9,perfShadow=9;double perfHideMetres=0,perfFarMetres=0;
    mod::bodylod::Policy bodyLod;
    struct PerfApplied{uint8_t rate=9,ownRate=0;uint32_t minLod=0;mod::bodylod::Applied look;};std::map<uint64_t,PerfApplied> perfApplied;size_t perfHidden=0;uint64_t perfNotedAt=0;
    std::array<size_t,3> perfNoted{};
    bool perfChecked=false,perfUsable=false;
    bool perfCallsUsable();
    // Before the bodies are driven: each body's state from its distance (bodylod.h); one hidden for it gets no goal.
    void bodyLodTick(const mod::puppet::Anchor& anchor);
    // After the bodies are driven: the game's calls for each of the mod's bodies of other players that is shown.
    void perfBodies(const mod::puppet::Anchor& anchor,uint64_t now);
    // Lab: who writes into other entities' rep queues from a body's update (reptrace.h; `reptrace 1`).
    bool reptraceWanted=false;uint64_t reptraceNotedAt=0;std::map<uint64_t,uint64_t> reptraceSeen;
    void tickRepTrace(const mod::puppet::Anchor& anchor,uint64_t now);
    // The mod's bodies never run the inventory display for this porter's cargo (repguard.h): published every tick.
    bool repGuardTried=false;uint64_t repGuardNotedAt=0;
    void tickRepGuard(uint64_t now);
    // An online answer the game would crash on is ignored (answerguard.h): in place before the first one, its counts logged.
    uint64_t answersDropped=0;
    void answerGuardStart();void tickAnswerGuard();
    uint64_t routesMended=0,routesOdd=0;void routeGuardStart();   // broken order routes in the save (routeguard.h)
    void tickOthers(const mod::puppet::Anchor& anchor,bool event,uint64_t now);
    // The porter's visible gear on the partner's own body (gear.h); config partner_gear or puppet.gear "on <stamp>".
    // One mirror per body (gear.h, Mirrors): key 0 is the partner's own body, a player's id another player's body
    // (config others_gear: what that player wears, as that player sent it).
    std::filesystem::path gearCommand;std::unique_ptr<mod::gear::Mirrors> gears;bool gearOn=false;uint64_t gearPorter=0;
    // Other players' looks on those bodies (config others_looks; looks.h): one dress per body, the game's calls checked once.
    std::unique_ptr<mod::gearlook::Dressers> glDress;std::unique_ptr<mod::gearlook::Api> glApi;bool glFailed=false;uint64_t glAt=0;mod::gearlook::Idle glIdle;std::map<uint64_t,mod::gearlook::Looks> glNoted;
    std::unique_ptr<mod::looks::Dressers> looksDress;std::unique_ptr<mod::looks::Api> looksApi;bool looksFailed=false,looksUnreadNoted=false;
#ifdef MOD_FAKE_NETWORK
    // The fake world's gear: this porter has a backpack and a wrist cuff as direct children, each shown or hidden
    // (mod_test_set_gear), and the engine's side is a table of the pieces the mod made.
    struct FakePiece {uint64_t parent=0;std::string helper;bool visible=false;};std::map<uint64_t,FakePiece> fakePieces;uint64_t fakePieceNext=0x40000000,fakeOrphaned=0;
    std::atomic<unsigned> fakeGear{3};
#endif
    // This porter's direct children and theirs, as gear.h reads them.
    std::vector<mod::gear::Node> gearNodes(uint64_t porter);
    // Is the body visible, and where: nothing while it cannot be read (no piece is ever made at an unreadable place).
    std::optional<mod::gear::Site> gearSite(uint64_t body);
    void makeGears(mod::gear::Api api);
    void tickLooks(uint64_t porter,bool away,uint64_t now);
    // What this porter holds in each hand goes to the other players, and what they hold is drawn as props in the hands of
    // their bodies (config others_held; held.h). The native writes only with others_held_apply; without it the change is logged.
    void tickHeld(uint64_t now);
    std::unique_ptr<mod::held::Hangers> heldHangers;bool heldFailed=false;uint64_t heldReadAt=0,heldWorld=0;
    std::optional<mod::gear::WornSet> heldWorn;std::optional<mod::held::Held> heldMine;std::map<uint64_t,mod::held::Held> heldNoted;
#ifdef MOD_FAKE_NETWORK
    // The fake world's hands (mod_test_set_held: the wire word of both hands) and the props the mod asked of the fake engine.
    std::atomic<uint32_t> fakeHands{0};std::atomic<unsigned> fakeHandProps{0},fakeHandBegun{0};
#endif
    // Other players' gear looks and the BB's pod light on those bodies (config others_gearlooks; gearlook.h): one dress per body.
    // Without others_gearlooks_apply what would be done is only logged (the native calls are not proven in a game).
    void tickGearLooks(uint64_t porter,bool away,uint64_t now);
    // Where the copy of a backpack is (the cases hang on it). The fake world's copies have no place of their own: the body's.
    mod::Pose packPose(uint64_t pack,uint64_t body);
    uint32_t gearChurnMode=0,gearChurnLeft=0;uint64_t gearChurnAt=0;
    uint64_t wornReadAt=0;   // this porter's gear, last read (tickGear)
    // Read-only vehicle diagnostics. No changes to presence or actor control (vehicle.h).
    std::filesystem::path vehicleCommand;std::unique_ptr<mod::vehicle::Monitor> vehicleMonitor;
    // Optional environment sampling and host time setter. Only the verified callback can call the export.
    std::filesystem::path environmentCommand;std::unique_ptr<mod::environment::Reader> environmentReader;std::unique_ptr<mod::comfort::Step> comfortStep_;mod::comfort::Step& comfortStep();bool flowWatch=false;std::string flowSaw;
    void flowLine(const std::string&);   // the lab's look at it
    mod::daylight::Hold daylight;bool holdDaylight(std::optional<float> hour,const char* why);   // the time of day of a job (daylight.h)
    std::optional<mod::worldlight::Screen> worldLight;bool worldLightNoted=false,lightOfJob=false;std::string lightCard;bool holdLight(const mod::worldlight::Light&,double seconds,const char* why);   // the light of a job (worldlight.h)
    void tickFlow(uint64_t now);bool liveWriteReady();uint64_t loginAt=0;bool loginSaid=false;void tickLogin(uint64_t now);   // titleflow.h loginStep
    std::optional<mod::music::Api> musicApi;std::optional<mod::music::Deck> musicDeck;uint64_t musicAt=0;void tickSky(uint64_t now);std::vector<mod::music::Track> musicTracks;mod::overlay::Song songNow;uint64_t songTold=0,songEnds=0,songCardAt=0,songTried=0;unsigned songCard=0;bool songOfJob=false;bool flySongs();void playSong(unsigned id,const char* why,uint64_t now);bool musicNoted=false;bool musicReady();void environmentLine(const std::string& verb);
    std::function<void(uint64_t,const mod::puppet::Transform&)> cargoPlace;   // record address, new place (research H7b)
    bool moveCargo(uint32_t index,uint64_t handle,const std::array<double,3>& at);   // a record that lies in the world, put somewhere else there (game axes)
    bool writeCargo(uint32_t index,uint64_t handle,unsigned offset,const float* values);   // a record's condition (+30, two values) or amount (+100)
    // A ruined package of a main order (ruinedcargo.h): config `replace_ruined_cargo`.
    struct RuinedCargoState;mod::FeatureState<RuinedCargoState> ruinedCargo;
    void tickRuinedCargo(uint64_t now);
    // The suit colour of the player's choice (suitcolor.h): config `suit_color`.
    struct SuitColorState;mod::FeatureState<SuitColorState> suitColorState;
    void tickSuitColor(uint64_t now);
    std::function<void(uint32_t)> cargoGive,cargoDelete;std::function<void(uint8_t,const mod::puppet::Transform&,bool)> construct;std::function<uint32_t(uint8_t,const mod::puppet::Transform&,const std::vector<uint16_t>&)> constructRequest;std::function<bool(uint64_t,unsigned,bool)> partToggle;
    std::function<void(const std::array<float,4>&,const std::array<float,4>&,const mod::puppet::Transform&,bool,bool,bool)> unconstruct;
    std::function<void()> continueLastSave;mod::AutoContinue autoContinue;bool autoNoted=false,continueAgain=false;
    std::function<bool()> gameEvent;bool inEvent=false;uint64_t eventOverAt=0;mod::selfview::CalmEvent calmEvent;std::atomic<bool> fakeEvent{false};
    // The game's cargo manager (cargo.h), found at start: the record table's owner.
    uint64_t cargoManagerSlot=0,cargoManagerVtable=0;
    unsigned cargoLimit=mod::cargo::FirstRecords;   // the quick-scan mark last logged
    mod::cargo::Snapshot cargoSnap;   // the record table, one read for the case ledger and the hand-over (cargo.h)
    bool cargoIdsSet=false;
    // The game's creator of an order's cargo, for the story cases (orderload.h).
    std::function<bool(const mod::orderload::Case&)> orderCaseCreate;bool orderCaseTried=false;
    void needOrderCaseCreate();
    // puppet.ride: the lab's commands for this porter and the drawn bodies (tickRide).
    std::filesystem::path rideCommand;
    std::function<void(uint64_t,const mod::puppet::Transform&)> rideTeleport;   // lab test: `goto X Y Z` (game axes)
    // This porter's own vehicle, as the provider last saw it (game axes).
    struct LocalVehicle { bool riding=false; uint8_t kind=0; std::array<double,3> position{}; std::array<float,9> rotation{}; uint64_t at=0; uint64_t entity=0; };
    LocalVehicle localVehicle;mod::puppet::FloatVariable restVar;bool localResting=false;
    // The porter's own animation controls (controls.h): read every frame, sent to the other players.
    mod::controls::Binding controlBinding;uint64_t controlEntity=0;std::atomic<uint64_t> frameSamples{0};
    // Every game frame between ticks (mod_game_thread_frame): the porter's controls only, so that a one-frame pulse is
    // seen. Reads only; the porter of the last tick (readPorter checks the manager still belongs to it).
    // Its own lock (the runtime's is held by the network thread every few milliseconds); the tick says whether it is wanted.
    std::mutex controlsLock;std::atomic<bool> controlsWanted{false};
    std::atomic<uint64_t> framesSeen{0},gameFrames{0},gameFramesAt{0},paceFrames{0};
    bool sampleControls();
    mod::carryplace::SlotCache handSlots;uint8_t handsNoted=0;
    // Floating carriers (carts.h): what this porter tows.
    std::optional<mod::carts::Api> cartApi;bool cartTried=false;size_t cartsNoted=0;
    // The world those displays' actor ids belong to: a load, a Game Over or another porter/actor manager forgets them
    // without removal (the game may reuse an id for an unrelated cart); inside one world they are removed normally.
    mod::carts::World cartWorld;void forgetCartsAtWorldChange();
    std::function<void(uint64_t,const mod::puppet::Transform&)> keepOut;uint64_t keptOutNoted=0;
    mod::passenger::Rider rider;mod::passenger::Api passengerApi;bool passengerTried=false;mod::marker::KeyEdge passengerEdge;std::optional<std::array<float,3>> seatTest;std::optional<mod::passenger::Seat> heldSeat;uint64_t seatedAt=0;   // heldSeat: a `place` seat being ridden (moved every frame)uint64_t seatedAt=0;
    // Other players' bodies as solid as a person (config others_collision; collide.h), the passenger's ride camera
    // (ride_camera; ridecam.h) and the passenger save guard (save_guard; saveguard.h): each one's game calls checked once.
    std::unique_ptr<mod::collide::Capsules> collide;std::optional<mod::collide::Api> collideApi;bool collideFailed=false;uint64_t collidePorter=0;
    void tickCollision(const mod::puppet::Anchor& anchor,bool blocked,const std::vector<mod::others::Shown>& shown,uint64_t now);
    mod::ridecam::Feeder rideCam;mod::ridecam::Published rideCamPub;std::optional<mod::ridecam::Api> rideCamApi;bool rideCamFailed=false;
    bool ridePromptTried=false,ridePromptReady=false;uint64_t ridePromptAt=0;   // the bounded prompt diagnostic's own clock
    mod::passenger::CapsuleHold riderCapsule;
    mod::passenger::RiderBodies riderBodies; // other players' bodies not solid while they are in a vehicle
    mod::passenger::StillHold riderStill; // his own player states held off in a seat (passenger.h StillHold)
    mod::passenger::PackHold riderPack;   // the pack hidden in a truck's cab (passenger.h PackFlags)
    mod::saveguard::Published saveGuardPub;std::optional<mod::saveguard::Api> saveGuardApi;bool saveGuardFailed=false;unsigned saveGuardOffs=0,saveGuardRefusals=0;
    // A rider held at a place (the bike): the place follows the display vehicle. Every tick and every frame between.
    uint64_t heldPorter=0;
    std::array<double,3> seatTarget{};bool seatMoved=false;   // where the held rider was last put, and whether the game took it
    void movePassenger();
    // rider_pose (passenger.h Pose): the game's riding controls are on this porter while he rides along.
    mod::passenger::Rise rise;   // he rests when the key is pressed: he gets up first (passenger.h Rise)
    size_t riderPlace=0;uint64_t riderOnAt=0;   // which of the vehicle's places this rider has (passenger.h seats)
    bool riderSeated=false;float riderType=0;mod::passenger::Height riderHeight;
    struct RideCounts { unsigned seated=0,stood=0,reseats=0,setDowns=0,setDownTries=0,lastResorts=0,keptOut=0,pushes=0,pushRefused=0; std::array<double,3> setDownAt{}; };
    RideCounts rideCount;std::array<double,3> riderHere{};uint64_t keptOutOthersAt=0,pushedAt=0;
    std::function<bool(uint64_t,const mod::puppet::Transform&)> placeVehicle;bool placeVehicleTried=false;
    void seatRider(uint64_t porter,uint8_t kind);
    void keepSeated(uint64_t porter,uint8_t kind);
    void standRider(uint64_t porter);
    // Moving this porter: the game's player teleport with its ground placement (ground) or exactly. The fake world moves
    // its own porter.
    bool movePorter(const mod::puppet::Transform& t,bool ground);
    // Set down beside the vehicle with a ground check (passenger.h setDownPlaces): each place with the game's ground
    // placement and read back; the first that stands on ground near the vehicle's height is kept, else the last resort
    // (beside him at the vehicle's own height, exactly).
    void setDownBeside(const std::optional<mod::puppet::Transform>& vehicle,uint8_t kind,const std::optional<mod::puppet::Transform>& here,uint64_t porterEntity,uint64_t now);
    // Kept at the seat's height (passenger.h Height): a `place` seat's rider found off it is moved there exactly and held again.
    void keepSeatHeight(const mod::puppet::Anchor& anchor,const std::optional<mod::puppet::Transform>& here,const std::optional<mod::puppet::Transform>& at,uint8_t kind,uint8_t mover,uint64_t now);
    void tickPassenger(const mod::puppet::Anchor& anchor,bool connected,uint64_t now);
    uint64_t passengerParent=0;uint8_t passengerSeen=0xff;
    std::string passengerTest(const std::string& args,const mod::puppet::Anchor& anchor);
    void watchPassenger(const mod::puppet::Anchor& anchor);
    // `goto`: where it asked to be, watched for a while after (join.h liftedOff).
    mod::puppet::Transform gotoAsked{};uint64_t gotoUntil=0;
    const char* liftedWhat="RIDE goto";   // whose move watchGoto is watching, for its line
    void watchGoto(uint64_t now);
    void watchLift(const mod::puppet::Transform& place,double z,uint64_t now);
    void tickRide(const mod::puppet::Anchor& anchor,uint64_t now);
    // --- What the other players carry, drawn on their bodies (cargo_stack.h): one stack per body, by the player's id
    // (config others_carry: the nearest N others who carry something and whose body wears a copy of the backpack).
    // `puppet.ride` "stack at ..." / "stack across ..." move the cases.
    std::unique_ptr<mod::stack::Stacks> stacks;
#ifdef MOD_FAKE_NETWORK
    struct FakeCase {uint32_t item=0;std::array<double,3> at{};};std::map<uint64_t,FakeCase> fakeCases;uint64_t fakeCaseNext=0x50000000;
#endif
    bool stackTried=false;Background<mod::stack::Api> stackJob;uint64_t stackPorter=0;
    std::optional<mod::stack::Layout> stackLayout;
    // Where each case sits (carry_place.h): this porter's go out measured from his backpack; the other players' are
    // drawn at the same places on the copy of the backpack each body wears.
    uint64_t ownBackpack=0,placeReadAt=0;
    static std::vector<mod::stack::Item> backpackItems(const std::optional<mod::carry::Summary>& s);
    void tickStack(const mod::puppet::Anchor& anchor);
    // The game's own way to give this porter a like (likes.h), for the group's likes (tickGroupPings).
    std::optional<mod::likes::Api> likesApi;bool likesTried=false;Background<mod::likes::Api> likesJob;
    // --- Pings and likes in group play (grouppings.h): opt-in group_pings, over the relay's broadcast mode (SIGNAL). B
    // pings where this porter stands, for the players near who see him and on his own HUD; L gives the nearest other
    // player within 25 m a like. The others' pings are HUD marks for 30 s (tickHudMarkers) and a line in the info log
    // naming the sender; a like for this porter is given the game's way, as the partner's (likes.h).
    mod::grouppings::Pings groupPings;mod::grouppings::LikeGate groupLikeGate;mod::grouppings::Serials groupSerials{1};
    mod::grouppings::PingPress groupPingPress;mod::marker::KeyEdge groupLikeEdge;mod::likes::Sender groupLikeTx;bool groupPingsNoted=false;size_t pingMarksNoted=0;
    std::vector<mod::colours::Text> pingLines;uint64_t groupPingsSent=0,groupPingsShown=0,groupLikesSent=0,groupLikesGiven=0,groupPingsAimed=0;
#ifdef MOD_FAKE_NETWORK
    std::optional<mod::hudmarkers::Camera> fakeCamera;   // mod_test_set_camera: the camera the fake HUD projects with
#endif
    // Where the player looks (game axes), for a held ping key: the HUD's camera (hudmarkers.h), or the fake world's.
    std::optional<mod::grouppings::Aim> aimNow(const std::array<double,3>& porter,std::string& why);
    bool groupLikesReady();
    void tickGroupPings(uint64_t now);
    // --- Signals of the players near in group play (groupsignals.h): opt-in group_signals. Nothing is sent of its own:
    // the presence every game publishes already holds Down, Caught and Call (vitals.h), and with this option its health
    // and stamina bytes hold this porter's blood and stamina (groupGauges). What the others' flags say is told in the
    // info log by name (tickNotices), their gauges go after their names on the tags (tickTag), and with group_shout a
    // call within 80 m plays a voice line from the caller's body (signals.h VoiceApi, as partner_shout).
    mod::groupsignals::Watch groupWatch;mod::groupsignals::GaugeSender groupGaugeTx;mod::groupsignals::Tags groupTags;
    std::vector<mod::groupsignals::Line> groupSignalLines;std::deque<uint64_t> groupVoiced;
    std::map<uint64_t,std::u16string> groupTagLogged;   // each player's tag text as last logged (SIGNALS tag)
    bool groupSignalsNoted=false;uint64_t groupGaugesAt=0,groupSignalsTold=0,groupVoices=0;std::pair<uint8_t,uint8_t> groupGauges{255,255};
    size_t helpMarksNoted=0;
    static mod::hudmarkers::Board& helpBoard();   // read by the HUD's job for as long as the game runs
#ifdef MOD_FAKE_NETWORK
    bool fakeVitalsSet=false,fakeCall=false;   // mod_test_set_vitals / mod_test_set_call: the porter's state for presence
    std::optional<std::array<double,3>> fakeCarryAt;   // group_carry: where the fake world's porter is held (game axes)
#endif
    // This porter's blood and stamina into the presence the crowd publishes (read twice a second, on the game thread).
    void groupGaugesInto(ds::State& state,uint64_t now);
    bool groupVoiceReady();
    void tickGroupSignals(uint64_t now);
    // Every signal arrives in one queue (core broadcast_client.h): pings and likes for tickGroupPings, blood for a downed
    // or caught player for tickGroupRescue, a carry's messages for tickGroupCarry, quick chat for tickQuickChat, a start
    // together of a route challenge (RaceGo) for tickRoute. Each tick takes its own kinds; a kind whose setting is off is
    // dropped. Each list is kept to the client's own bound, since a reader may return early and leave its list unread.
    enum class SignalQueue{Pings,Rescue,Carry,QuickChat,Route,Jobs,Cases};
    std::vector<ds::broadcast::SignalNews> pingSignalsIn,rescueSignalsIn,carrySignalsIn,quickChatSignalsIn,routeSignalsIn,jobSignalsIn,caseSignalsIn;
    std::vector<ds::broadcast::SignalNews> takeGroupSignals(SignalQueue which);
    // --- Blood for a downed or caught player in group play (rescue.h): opt-in group_rescue, over the relay's broadcast
    // mode (SIGNAL kinds BloodGive and BloodGiven). N next to a player whose presence says down or caught offers him a
    // quarter of this porter's blood; his game gives it with the game's blood setter only while its porter is down or
    // caught (its own reading), one transfusion in 10 s, and answers; the answer costs this porter the same share. Both
    // info logs name the other player.
    std::optional<mod::rescue::Api> rescueApi;bool rescueTried=false,rescueNoted=false;Background<mod::rescue::Api> rescueJob;
    mod::rescue::Asker rescueAsker;mod::rescue::Gate rescueGate;mod::marker::KeyEdge rescueEdge;mod::grouppings::Serials rescueSerials{1};
    std::vector<std::u16string> rescueLines;uint64_t rescueAsked=0,rescueGiven=0,rescueReceived=0,rescueRefused=0;
    bool rescueReady();
    std::optional<mod::rescue::PullApi> pullApi;Background<mod::rescue::PullApi> pullJob;bool pullTried=false;
    mod::rescue::Asker pullAsker;
    uint64_t pullAsked=0,pullReceived=0,pullHelped=0;std::optional<mod::rescue::Struggle> fakeStruggle;
    bool pullReady();
    void tickGroupRescue(uint64_t now);
    // --- Gestures (gestures.h): opt-in `gestures`. NumPad 1-5 send this porter one of the player messages that start the
    // game's own in-game gesture action, on the game thread (the script export's way); nothing else is written. His
    // mirrored animation controls (controls.h) carry the gesture to the partner's and the other players' games. A press is
    // refused while he is not in play, while his controls are unreadable or show him busy, and beyond the pace; the watch
    // logs whether the game played it and the type it set.
    std::optional<mod::gestures::Api> gestureApi;Background<mod::gestures::Api> gestureJob;bool gestureTried=false,gesturesNoted=false;
    std::array<mod::marker::KeyEdge,mod::gestures::Count> gestureEdges;mod::gestures::Pacer gesturePacer;mod::gestures::Watch gestureWatch;
    mod::controls::Binding gestureBinding;mod::gestures::Seen gestureSeen;uint64_t gesturesRequested=0,gesturesRefused=0,gesturesPlayed=0,gesturesMissed=0,gesturesSeen=0;float gestureLastType=-1;
#ifdef MOD_FAKE_NETWORK
    int fakeGesture=-1;uint64_t fakeGestureAt=0,fakeGestureNow=0;   // the fake world's porter plays a requested gesture for 1.2 s
#endif
    bool gestureApiReady();
    void tickGestures(uint64_t now);
    // --- Odradek scans in group play (groupscan.h): opt-in group_scan, over the relay's broadcast mode (SIGNAL kind Scan).
    // This porter's scan (his scan counter going up, read-only) is read once its wave has spread: the BTs it revealed (the
    // porter's reaction points the pulse reached, by their locator UUIDs) and the cargo lying within the scanner's range,
    // sent to the players near who see him. Theirs are told in the info log by name and shown on the HUD for 20 s
    // (tickHudMarkers), a BT at the place of the same BT in this game when it is here.
    mod::groupscan::Sender groupScanTx;std::optional<mod::groupscan::Shown> groupScans;mod::grouppings::Serials groupScanSerials{1};
    std::vector<std::u16string> scanLines;bool groupScanNoted=false;size_t scanMarksNoted=0;
    uint64_t groupScanReadAt=0,groupScansSent=0,groupScansTold=0,groupScanGazersAt=0;std::array<size_t,3> groupScanLast{};   // BTs, cargo, range of the last sent
    std::map<uint64_t,std::array<double,3>> groupScanGazers;   // this game's BTs by UUID key (game axes), read when a scan arrives
#ifdef MOD_FAKE_NETWORK
    std::optional<uint32_t> fakeScanPulse;std::vector<mod::groupscan::Found> fakeScanFound;uint16_t fakeScanRange=0;   // mod_test_scan
#endif
    void tickGroupScan(uint64_t now);
    // --- The group story display (storypanel.h, hudtext.h): config story_panel. The order strip (layer 0, under the game's order
    // tracker) while a shared order has something pending, and the group panel (layer 1, over the pause menu) while story_panel_key is
    // held, both the game's own HUD text built from the group story state (storyStateDocument). The game thread decides the rows
    // (tickStoryPanel, 5 times a second at most, at once when the facts change) and hands them over (Panel::want); the elements are
    // only touched inside the HUD update (uinative::hudTapOn calls storyTap there). Fake builds apply from the tick and record.
    std::unique_ptr<mod::hudtext::Panel> storyStrip,storyBoard,storyBoardSide,storyHand,storyHandLow,storyVote;
    // The game's own HUD while he builds or is flown along a job (hudcover.h): wanted by the tick, done in the HUD update. Its notices are
    // drawn by the overlay meanwhile.
    std::atomic<bool> hudCoverWanted{false},hudCovered{false};mod::hudcover::Cover hudCover;bool hudCoverNoted=false;std::vector<mod::overlay::News> hudNews;void tickHudCover(uint64_t now);bool overlaySizeRead=false;void overlaySize(int step);void overlayLanguage();std::string gameTongue,overlayTongue="-";uint64_t tongueAt=0;bool hudTold(const std::u16string&,uint32_t rgb);std::u16string feedWords(const std::u16string&) const,pageWords(const std::u16string&) const;mod::help::Api tongued(mod::help::Api);mod::dialog::Api tongued(mod::dialog::Api);
    // The same rows as cards of the overlay (hudcards.h); the game's text elements are for where it cannot draw.
    mod::overlay::Note storyNote,storyHandNote,storyVoteNote,earlyNote;uint64_t storyNotesFrom=0;bool storyNotesFailed=false;bool storyOnCards(uint64_t now);void storyPaint(mod::overlay::Scene&,std::string& key);
    bool storyPanelTried=false,storyPanelUp=false;std::string storyPanelWhy;uint64_t storyPanelAt=0;mod::uinative::Tracker storyTracker;
    mod::storypanel::Facts storyFacts;bool storyStripWanted=false,storyBoardWanted=false,storyHandWanted=false,storyVoteWanted=false;uint64_t voteDecidedAt=0;bool voteDecidedSeen=false;bool terminalNow=false;uint64_t gameStateNow=0;std::string storyCardsWhy;uint64_t storyPanelSets=0;int storyLookNotes=0;std::atomic<bool> storyLookFound{false};
    std::atomic<uint64_t> storyLogic{0},storyCanvas{0},storyTaps{0};
    std::shared_ptr<mod::uinative::Calls> storyNative;
    // The mod status screen (modstatus.h, config status_screen): a panel on the same HUD tap as the story display, opened by the key.
    std::unique_ptr<mod::hudtext::Panel> statusPanel;mod::modstatus::Screen statusScreen;std::vector<mod::modstatus::Page> statusPages;
    mod::modstatus::Summary statusSummary() const;
    int statusPlayers=-1,statusNear=-1;   // the roster's count of players online and near (-1: the roster is off)
    bool statusOpen=false,statusShown=false,statusKeyDown=false,statusEscDown=false;uint64_t statusPagesAt=0;
    void tickStatusScreen(uint64_t now,const mod::storypanel::Facts& f);
    void tickStoryPanel(uint64_t now);
    void shutdownStoryPanel();
    void storyTap(uint64_t logic);
    mod::hudtext::Backend storyBackend();
    // --- The player list and watching a player in group play (roster.h): opt-in group_roster. Hold O: the players on this
    // server on the game's common telop (F1's caption, help.h), the near ones from the relay (othersShown), the far ones from
    // the server's map list (a separate read, independent of player_map). While it is held, ] and [ pick a player to watch: his row and his
    // name tag are marked, a line says where he is, and a HUD marker
    // stands at his place. Esc or letting go of O stops it. The camera stays with this porter (game_offsets.md, "Watching
    // another player"). puppet.roster (lab): "at PIVOT X Y STAMP" places the list (as puppet.help's "at").
    std::unique_ptr<mod::roster::List> roster;bool rosterTried=false,rosterNoted=false;Background<mod::help::Api> rosterJob;
    mod::help::Place rosterPlace{0,140,120};std::filesystem::path rosterCommand;
    bool rosterPrevDown=false,rosterNextDown=false,rosterStopDown=false,rosterPageUpDown=false,rosterPageDownDown=false;std::vector<mod::roster::Row> rosterRows;size_t rosterLeft=0;
    mod::mapicons::Board rosterMap;std::unique_ptr<mod::mapicons::Link> rosterMapLink;
#ifdef MOD_FAKE_NETWORK
    std::u16string fakeTelopTitle,fakeTelopBody;bool fakeTelopUp=false;   // the fake world's caption, for mod_status
#endif
    // The watched player's HUD marker (game axes), while one is watched.
    std::optional<mod::hudmarkers::Mark> rosterMark() const;
    void tickGroupRoster(uint64_t now);
    uint64_t rosterSpectated=0,rosterCameraGaveUp=0;   // the player the free camera was started for by the watch; one it gave up on
    // --- Carrying another player in group play (carryplayer.h): opt-in group_carry. H next to a player who is down or
    // caught asks to carry him (SIGNAL kinds 73..76 through the broadcast relay). His game, when its porter is down or
    // caught by its own reading, agrees and holds the porter at this porter's back with the passenger code's hold at a
    // place (passenger.h Api hold/move), moved every tick and frame from where the carrier's body is drawn there
    // (moveCarried); this game draws the carried player's body at its own back (carryPlaceBody). H again ends it on
    // either side; so do a game event, the other not shown for 3 s and, for the carried player, no hold heard for 20 s.
    mod::carryplayer::Link carryLink;mod::marker::KeyEdge carryEdge;mod::grouppings::Serials carrySerials{1};
    std::vector<std::u16string> carryLines;bool carryNoted=false,carryHeld=false,carryHoldTried=false;
    uint64_t carryPorter=0,carryMoves=0,carrySendsHeld=0,carryTold=0,carryBodyPlaced=0;unsigned carryMoveFails=0;bool carryMoved=false;
    std::optional<mod::puppet::Transform> carryAt;std::optional<std::array<double,3>> carryBodyAt;   // held here (game axes); the carried body drawn here (State axes)
    std::function<bool(uint64_t,const mod::puppet::Transform&)> carryHold,carryMove;std::function<void(uint64_t)> carryRelease;
    bool carryHoldReady();
    // The carrier's transform in this game (game axes): where his body is drawn, from his presence.
    std::optional<mod::puppet::Transform> carrierTransform();
    // Every tick and frame while carried: the hold's place follows the carrier.
    void moveCarried();
    // The carrier's game: the carried player's body at this porter's back, not where his presence says.
    void carryPlaceBody();
    // Whom H would carry now: the nearest player shown within 3 m who is down or caught (carryplayer.h target).
    std::optional<uint64_t> carryTargetNow();
    // H is the hand-over's key too (handover_key, H by default). With group_carry and group_handover both on and the same
    // key, each press is read once here, before either tick, and given to exactly one of them (carryplayer.h keyOwner):
    // carrying while a carry goes on or a player near is down or caught, the hand-over otherwise.
    mod::marker::KeyEdge handKeyEdge;mod::carryplayer::KeyOwner handKeyNow=mod::carryplayer::KeyOwner::None;uint64_t handKeyToCarry=0,handKeyToHandover=0;
    bool handKeyShared() const;
    void routeHandKey(uint64_t now);
    void tickGroupCarry(uint64_t now);
    // A shout's voice line played from a caller's body (signals.h VoiceApi), for the group's shouts (tickGroupSignals).
    std::optional<mod::signals::VoiceApi> voiceApi;bool voiceTried=false;Background<mod::signals::VoiceApi> voiceJob;
    mod::puppet::FloatVariable unbalanceVar,overVar;   // this porter's balance and load, read for the group's signals
    // --- A private online server (online.h): opt-in `online_server`. The game's sign-in address is pointed at it as
    // soon as the image is checked, and the game is asked to sign in while its login task is idle.
    std::optional<mod::online::Api> onlineApi;bool onlineTried=false,onlinePointed=false;Background<mod::online::Api> onlineJob;
    bool loginGuardTried=false;unsigned loginGuardIgnored=0;   // the Steam ticket guard (loginticket.h): installed once, independent of online_server
    mod::online::Requester onlineAsk;mod::online::Resumer onlineResume;mod::online::State onlineSeen;
    mod::vitals::Reporter vitalsReport;mod::vitals::State vitalsSeen;uint64_t vitalsAt=0;uint16_t vitalsFlags=0;
    mod::vitals::CallReporter callReport;mod::puppet::FloatVariable callTypeVar,callForceVar;bool callSeen=false;
    void tickOnline(uint64_t now);
    // --- Received structures built (received.h): opt-in `build_received`. While the game is signed in to the server
    // the config names, every tick on the game thread looks at the construction records in state 0 and, for one the
    // game has just made from that server's answer, writes the one flag byte that skips its range and placement checks,
    // once per record. The walker then builds it in the game's own frame.
    mod::received::Builder receivedBuilder;mod::received::Builder::Write receivedWrite;bool receivedOn=false,receivedTimed=false;
    // And from the first frame: with the option, two bytes of the game's request builder for a server's answer are
    // changed once, right after the sign-in address is pointed at the server and before the game is asked to sign in,
    // so a record the game makes from an answer is made with the flags the scan would write and built in the frame it
    // is made (a rain shelter is refused in that same frame). The scan stays: it has nothing to do then, and does the
    // work alone when the code differs.
    mod::received::Early receivedEarly=mod::received::Early::Off;
    // Free build (freebuild.h): before any save is read, so what was built this way is not taken down as a save loads.
    mod::freebuild::State freeBuild=mod::freebuild::State::Off;
    void freeBuildPatch();
    // A world that is the server's (serverworld.h): set up before any save loads, so no record of it ever stands.
    mod::serverworld::Filter* serverWorld=nullptr;std::unique_ptr<mod::serverworld::Link> serverWorldLink;uint64_t serverWorldNotedAt=0,serverWorldRefused=0,serverWorldSaves=0;
    void serverWorldPatch();
    void jobSavesPatch();   // a job's crates stay out of every save (jobsaves.h)
    void tickServerWorld(uint64_t now);
    void receivedPatch();
    void tickReceived();
    // --- What other players build, at once (livebuild.h): with build_received, while signed in to the server, its
    // `…/coop/built` is read on a thread of its own and, once a second on the game thread, what is missing near the
    // porter is asked of the game's construction queue with the server's online id; what was removed is taken down.
    std::unique_ptr<mod::livebuild::Reader> liveReader;mod::livebuild::Plan livePlan;bool liveUnsaid=false;
    std::function<uint32_t(uint8_t,const mod::puppet::Transform&,const std::string&,const std::array<float,4>*)> constructServed;bool liveTried=false;
    uint64_t liveStepAt=0,liveBuilt=0,liveRemoved=0;unsigned liveTwice=0;
    std::function<bool(uint64_t,const void*,size_t)> liveWrite;   // the mod's second copies taken down (livebuild::takeDown)
    std::optional<mod::structure_social::Calls> structureSocial;bool structureSocialTried=false;
    mod::structure_social::Memo structureSocialMemo;std::set<std::string> structureSocialRefused;
    void structureSocialApply(const mod::own_strand::Structure& s,const mod::structure_social::Metadata& social);
    void structureSocialPatch();
    void tickLiveBuild(uint64_t now);
    mod::strandsay::Say strandSay;std::future<std::pair<int,std::string>> strandSaying;uint64_t strandSayAt=0;bool strandSayFailed=false;
    void tickStrandSay(uint64_t now);
    // --- Signs other players put up, at once (groupsigns.h): with group_signs, `…/coop/signs` is read on a thread of
    // its own with the notice token and, once a second on the game thread, the signs missing near the porter are put up
    // through the game's own steps for a served sign, the removed ones taken down, new likes shown.
    std::unique_ptr<mod::groupsigns::Reader> signReader;mod::groupsigns::Plan signPlan;std::unique_ptr<mod::groupsigns::Game> signGame;
    bool signTried=false;uint64_t signStepAt=0,signsMade=0,signsRemoved=0,signsRefused=0;
    void tickGroupSigns(uint64_t now);
    // --- A zipline network across players (ziplines.h): with group_ziplines, every 5 s the ziplines of this world and
    // their links are read and checked against the game's own rule; what was found at two checks running is repaired
    // with the game's own pieces of its link routine (a few at a time); this player's own zipline levels go to the
    // server as world events `level`. A line when the picture changes; lab `puppet.zipline links STAMP` lists them all.
    mod::ziplines::Keeper zipKeeper;mod::ziplines::Levels zipLevels;std::optional<mod::ziplines::Api> zipApi;bool zipTried=false;uint64_t zipAt=0;std::string zipNoted;
#ifdef MOD_FAKE_NETWORK
    mod::ziplines::Sandbox fakeZips;
#endif
    void tickGroupZiplines(uint64_t now);
    // --- The case ledger (caseledger.h, casecourier.h; docs/design/case-ledger.md): with case_ledger (on by default in group play), the one
    // way cargo and story cargo are shared in group play. Every 250 ms the records are read and handed to the core with the porter's place (wire axes: the core
    // and the server share them, the records' game axes are swapped on the way in and out); its requests go to `…/coop/cases`
    // through the courier, its actions are done with the game's cargo calls (or the fake world's).
    // The feature health table (modstatus.h, docs/design/mod-status-screen.md): the story and cargo features report here next to their
    // log lines; tickHealth sets what is asked for and what each is doing; the status document carries it as `health`.
    mod::modstatus::Health health;
    void tickHealth(uint64_t now);
    // Features off because their game functions do not match this build (featureoff.h, docs/design/feature-off.md):
    // startPart runs one part of the start-up; a refusal turns that part, the features it serves and their dependents off
    // (said once each, FEATURE <name> off: <why>) and the start-up goes on. A core part's refusal still refuses the mod.
    mod::featureoff::Ledger featuresOff;
    bool startPart(const char* name,const std::function<void()>& f);
    void partOff(const std::string& name,const std::string& why);
    std::unique_ptr<mod::caseledger::Core> caseCore;std::unique_ptr<mod::caseledger::Courier> caseCourier;
    // The ledger's own state (the reads, the requests sent, the gives, the log throttles, the poke's clock, the repeats and
    // refusals, the game's cargo calls, the world cargo set, the tags, the MULE cargo tracker, the world watch, the hand-over
    // and loss watches, the fake world's generators and load): CaseState in runtime_cases.h, held in cases
    // (featurestate.h) and read by mod_runtime_cases.cpp alone. Each is described there.
    struct CaseState;mod::FeatureState<CaseState> cases;
    std::string caseAccount;   // this porter's account on the server, learned from an answer (a make's owner, a hello's kept case)
    // The poke (docs/design/case-ledger.md "The poke"): after the server answers 200 to one of this porter's reserve, release,
    // take, put, give, deliver, lose, gone or make, one CasesChanged signal goes over the relay to the players near (at most
    // one in CasePokeEveryMs: requests answered in between are one poke); on one from another player the courier reads the
    // feed at once (Courier::readNow).
    static constexpr uint64_t CasePokeEveryMs=250;
    uint64_t casePokesSent=0,casePokesGot=0;
    void casePokeWanted(mod::caseledger::Op op);   // an answer to this request came back 200
    void tickCasePoke(uint64_t now);               // sends the pending poke; reads the feed for the ones that came in
    void caseRepeated(const char* what,const std::string& id,uint64_t now);   // counts an action; says when it repeats for the same case
    struct CaseCounts {uint64_t sent=0,fed=0,created=0,added=0,deleted=0,unapplied=0,notices=0,failed=0,vetoes=0,moves=0,setlife=0,setamount=0,arrived=0;} caseCount;
    // The orders of this game's story under way that the ledger keeps (tickStoryCases, from the rows it reads): their delivered units and
    // destination, game axes. Empty unless Shared story is on with the ledger.
    std::map<uint64_t,mod::caseledger::Mission> caseMissions;
    std::map<uint64_t,std::array<double,3>> orderGoals;   // where each order under way in this game is handed in, when that is one place; also those the ledger does not follow
    std::set<uint64_t> ordersInWork;   // every order under way in this game at the last look, also those the ledger does not follow (a single case)
    std::set<uint64_t> caseCompleted;   // orders seen to complete in this game while the ledger had them (caseledger.h, Tick::completed)
    void tickCaseLedger(uint64_t now);
    std::string intoHolder(uint32_t index,uint64_t handle,uint32_t construction,uint8_t kind,const std::vector<mod::worldpost::Point>& points);   // a record into a MULE post's or a facility's slot with the game's own calls
    void worldCargoMark(std::vector<mod::cargo::Record>&,bool full);   // generated lost cargo: the generator of each record (share_world_cargo)
    void worldCargoStart();void worldCargoSave();void endedStart();void endedSave();
    // Hand-over, loss and use through the ledger (docs/design/case-ledger.md "What becomes of today's features"): H on a ledger case
    // is the ledger's `give` to the nearest player (caseHandOver, called by tickGroupHandover; other cases keep the Desk); a
    // carried ledger case whose record is freed within 30 s of the porter going down was made lost cargo by the game (`lose`),
    // any other one was used up (`gone`, the core's own default).
    bool caseHandOver(const mod::handover::Choice&,const std::optional<mod::handover::Near>& target,uint64_t now);
    // The order guard (orderstrip.h): a delete of a duplicate case of an order is held back when a delete of that order's cargo broke it
    // in this world; otherwise the order's state is noted before it and read 3 s later.
    bool orderStripHold(const mod::caseledger::Action&,uint64_t now);
    void orderStripTick(uint64_t now);
    mod::orderstrip::Guard orderStrip;uint64_t orderStripLoads=0;
    void caseLoseWatch(const std::vector<mod::cargo::Record>&,uint64_t now);
    void caseCraterLook(uint64_t now,bool carrying);
    bool caseLog(const std::string& kind,uint64_t now,uint64_t everyMs);
    // One log line per key at most every everyMs (safe from any thread): a failure that is swallowed and tried again every tick still leaves a trace.
    void noteLimited(const std::string& key,uint64_t everyMs,const std::string& text);
    void tickServerFailures(uint64_t now);   // the strand server's answers that were not 2xx, one line per kind a minute (strand_notices.h takeFailures)
    uint64_t serverFailuresAt=0;
    std::mutex noteLimitedLock;std::map<std::string,uint64_t> noteLimitedAt;
#ifdef MOD_FAKE_NETWORK
    std::vector<mod::cargo::Record> fakeLedger;   // the fake porter's load and the world's cargo near him
    std::map<uint64_t,mod::caseledger::Mission> fakeMissions;                                                 // the fake game's orders under way (game axes)
    std::map<uint64_t,int> fakeStoryUnits;                                                                    // of those, the story orders its story look reads: their unit count
    std::map<uint64_t,mod::storycases::OrderText> fakeStoryTexts;                                             // of those, the order text the fake report carries ("order M story N no X cat C name S")
    int fakeLedgerCommand(const std::string& text);                       // mod_test_cases
#endif
    // --- Cargo handed to another player in group play (handover.h): with group_handover. The key (H) takes an offer
    // shown here, else takes back this porter's open offer, else offers the cargo he holds to the nearest other player
    // shown within 4 m. The server decides each step (`…/coop/handover`); the game's own calls take the item out of the
    // giver's load (DeleteBaggage) and make it in the taker's (CreateAndAddBaggageToPlayer, or CreateBaggage at his feet
    // when that made nothing). The calls are the game's, or the fake world's (mod_test_hand_set).
    std::unique_ptr<mod::handover::Desk> handDesk;std::unique_ptr<mod::handover::Courier> handCourier;mod::marker::KeyEdge handEdge;
    std::vector<std::u16string> handoverLines;uint64_t handReadAt=0,handFullAt=0;bool handNoted=false;
    std::vector<mod::cargo::Record> handSeen;
    mod::handprompt::Prompt handPrompt;bool handPromptBound=false;
    void stopHandPrompt(const char* why,uint64_t now);
    std::function<std::vector<mod::cargo::Record>(bool)> handRecords;std::function<std::optional<std::vector<mod::carry::Item>>()> handCarried;
    std::function<void(uint32_t)> handRemove,handGive;std::function<void(uint32_t,const std::array<double,3>&)> handDrop;
#ifdef MOD_FAKE_NETWORK
    std::vector<mod::cargo::Record> fakeHand;uint32_t fakeHandNext=200;   // the fake porter's load and what lies at his feet
    std::map<uint32_t,uint8_t> fakeHandSlots;   // the slot of each record set with "@SLOT" (none: the carrier is not readable)
#endif
    // Cargo loaded onto another player's vehicle (vehicleload.h): with group_load, beside the hand-over, through its courier.
    std::unique_ptr<mod::vehicleload::Desk> loadDesk;mod::vehicleload::Desk::Find loadFind;mod::vehicleload::Desk::LoadedOn loadedOn;
    std::function<void(const mod::vehicleload::Act&)> loadAct;uint64_t loadRidden=0;   // the vehicle he last rode (its carrier)
#ifdef MOD_FAKE_NETWORK
    std::vector<mod::vehicleload::Carrier> fakeCarriers;std::set<uint32_t> fakeFull;std::map<uint32_t,uint32_t> fakeOnto;   // this fake porter's own carriers
    struct FakeRide { uint8_t kind=0; std::array<double,3> offset{}; } fakeRide;   // what he rides (mod_test_set_ride_offset)
#endif
    // The vehicles and floating carriers of other players this game shows, to load onto: each one riding (his sample)
    // or parked where he got off (the fleet), and the carts he tows.
    std::vector<mod::vehicleload::Target> loadTargets();
    void setupLoad();
    void tickGroupHandover(uint64_t now);
    // --- Vehicles left for the others (parked.h): with parked_vehicles, while signed in to the server. A vehicle this
    // porter gets out of and leaves is told to `…/coop/vehicles`; the others' are made here near him with the game's own
    // online-vehicle request, taken when he gets into one, and removed when the server lists them as gone.
    std::unique_ptr<mod::parked::Plan> parkedPlan;std::unique_ptr<mod::parked::Courier> parkedCourier;std::optional<mod::parked::Api> parkedApi;bool parkedTried=false;
    uint64_t parkedAt=0,parkedPorter=0,parkedReads=0,parkedMade=0,parkedRemoved=0,parkedParks=0,parkedTakes=0,parkedBacks=0;
#ifdef MOD_FAKE_NETWORK
    // The fake world's vehicles: what this porter rides (mod_test_set_ride), his own vehicles' places, and the copies
    // the plan asked for (each made at once with an entity of its own).
    struct FakeCopy { std::string id;uint64_t actor=0,entity=0;uint8_t kind=0;mod::parked::Place at;bool used=false; };
    std::vector<FakeCopy> fakeCopies;uint64_t fakeNextEntity=0x7a0000,fakeRiding=0;std::map<uint64_t,mod::parked::Where> fakeOwn;
    bool fakeSpawnNeedsPromote=false;
    mod::parked::Api fakeParkedApi(){
        mod::parked::Api api;
        api.promote=[this](const mod::parked::Vehicle& v,const mod::parked::UnitActor& a,const std::function<void(const std::string&)>& log)->std::string{
            for(auto& c:fakeCopies)if(c.id==v.id&&c.actor==a.actor){
                if(c.entity)return "body already present";
                c.entity=c.actor;if(log)log("fake vehicle body promoted");return {};}
            return "fake actor not found";};
        api.unitActors=[this](uint8_t kind){std::vector<mod::parked::UnitActor> out;
            for(auto& c:fakeCopies)if(c.kind==kind)out.push_back({c.actor,c.entity,c.at.position,0x1000,c.entity?2u:0u,c.id});
            return out;};
        api.spawn=[this](const mod::parked::Vehicle& v){for(auto& c:fakeCopies)if(c.id==v.id)return true;const uint64_t id=(fakeNextEntity+=0x1000);fakeCopies.push_back({v.id,id,fakeSpawnNeedsPromote?0:id,v.kind,v.at,false});return true;};
        api.copies=[this](){std::map<std::string,mod::parked::Copy> out;for(auto& c:fakeCopies)out[c.id]={c.actor,c.entity,c.used};return out;};
        api.remove=[this](const std::string& id){for(auto it=fakeCopies.begin();it!=fakeCopies.end();++it)if(it->id==id){fakeCopies.erase(it);return true;}return false;};
        api.where=[this](uint64_t e)->std::optional<mod::parked::Where>{
            if(auto f=fakeOwn.find(e);f!=fakeOwn.end())return f->second;
            for(auto& c:fakeCopies)if(c.entity&&c.entity==e){mod::parked::Where w;w.kind=c.kind;w.at=c.at;return w;}
            return std::nullopt;};
        return api;}
#endif
    bool parkedReady();
    void tickParked(uint64_t now);
    // --- Other players' vehicles in group play (othervehicles.h): with others_vehicles, each other player drawn here
    // who rides has his truck or bike under him; the passenger key gets on and off the nearest one being driven.
    std::unique_ptr<mod::othervehicles::Fleet> fleet;uint64_t fleetPorter=0,groupRideId=0,riderNotedAt=0;bool fleetNoted=false;
    mod::passenger::Ridden ridden;   // the vehicle ridden in group play, as last seen: where a rider let go is set down
    void tickOtherVehicles(const mod::puppet::Anchor& anchor,bool event,uint64_t now);
    // Driven followers for other players' vehicles (drivefollow.h): vehicle_drive tracks and counts, vehicle_drive_apply drives real vehicles.
    struct DriveSlot{mod::drivefollow::Follower f;int handle=0;uint8_t kind=0;bool asked=false;uint64_t askedAt=0,probeAt=0,promotedActor=0,stageAt=0,pushRejected=0;std::string stageNote,lastAttachWhy;};
    std::map<uint64_t,DriveSlot> driveSlots;std::optional<mod::drivenative::Api> driveApi;bool driveTried=false;
    uint64_t driveAt=0,drivePorter=0,driveNotedAt=0,driveLogAt=0,driveWouldAttach=0,driveAttaches=0,driveDetaches=0,driveSets=0,driveTeleports=0,driveSaid=0,driveUnread=0,driveOddNoted=0,driveHeard=0,driveRefused=0,driveSpawns=0,driveSpawnRefusals=0;
    struct DriveHeard{mod::drivefollow::HeardStream stream;uint64_t at=0;mod::drivewire::Extra extra;};   // extra: what his vehicle has besides its engine, as he last said
    std::map<uint64_t,DriveHeard> driveLast;   // the DRIVENs each player sent lately, on this clock (drivewire.h, drivefollow.h HeardStream)
    bool driveReady();
    void driveSay(uint64_t now);
    void tickVehicleDrive(const mod::puppet::Anchor& anchor,bool event,uint64_t now);
    void driveApply(uint64_t player,DriveSlot& d,const mod::drivefollow::Step& s,uint64_t entity,uint64_t now);
#ifdef MOD_FAKE_NETWORK
    mod::drivenative::Api fakeDriveApi(){
        mod::drivenative::Api a;
        a.own=[](uint64_t,uint8_t)->std::optional<mod::drivenative::Own>{mod::drivenative::Own o;o.inputs=mod::drivefollow::idleInputs();return o;};a.pose=[](uint64_t)->std::optional<mod::drivenative::Transform>{return std::nullopt;};a.attach=[](uint64_t,uint8_t,std::string&){return 1;};a.feed=[](int,const mod::drivefollow::Inputs&){};
        a.body=[](int)->std::optional<mod::drivenative::Body>{return mod::drivenative::Body{};};
        a.setVelocity=[](int,const std::array<float,3>&,double){return true;};a.steer=[](int){return 0.0;};a.inputUpdates=[](int){return uint64_t(0);};
        a.setOwn=[](uint64_t,uint8_t,const std::array<float,3>&,const std::array<float,3>&){return true;};a.detach=[](int,bool){};a.teleport=[](uint64_t,const mod::drivenative::Transform&){return true;};
        a.alive=[this](uint64_t e,uint8_t kind){
            for(auto& c:fakeCopies)if(c.entity&&c.entity==e)return c.kind==kind;
            return false;};
        return a;}
#endif
    // Other players' vehicles are solid for this porter (othervehicles.h keepOut, push): on foot he is kept out of their
    // boxes; driving his own (vehicle_push) his vehicle is moved out of the one it runs into, with the game's entity
    // placement (Entity_ExportedPlaceOnWorldTransform 0x2361c00, no ground placement): game_offsets.md "Solid vehicles".
    void tickSolidVehicles(const mod::puppet::Anchor& anchor,bool event,uint64_t now);
    // This porter's own vehicle put at a transform: the game's entity placement without ground placement (the entity
    // tree, its seated porter included, and its physics bodies go with it: MsgEntityTeleported). Checked code; the
    // vehicle's class is one of the three player vehicles. The fake world moves its porter (his vehicle is under him).
    std::function<bool(uint64_t,const mod::puppet::Transform&)> vehiclePlacer();
    // The floating carriers other players tow (carts.h): one display per player, from his samples, at his body.
    std::map<uint64_t,mod::carts::Display> otherCarts;size_t groupCartsNoted=0,otherCartsNoted=0;mod::carts::ScanGate cartScan;uint64_t otherCartsSummaryAt=0;
    // The other player's cart this porter rides, as the tick last found it (entity and cart id): the frame's passenger
    // move (movePassenger) takes the cart's place from it instead of walking the game's carriers every frame.
    uint64_t riddenCartEntity=0;uint32_t riddenCartId=0;
    std::map<uint64_t,mod::carts::Absence> otherCartsAbsent;mod::carts::Hold cartsHold;mod::carts::Absence partnerCartAbsent;
    // Towing: the passenger key while this porter drives a truck or bike hooks his nearest floating carrier within
    // TowReach of the vehicle to it, with the game's one link routine (0x265a260(cart, puller, false), as Attach Carrier
    // calls it; live 2026-11-20: linked to the truck it reads mode 2 and the truck's id as puller, and follows it as
    // driven); pressed again by a towed one (mode 2), it is let go (puller 0). Never a cart drawn for another player.
    static constexpr double TowReach=8;
    mod::marker::KeyEdge towEdge;
    void tickTow(uint64_t now);
    bool towWhileDriving();
    std::set<uint32_t> otherCartIds() const;
    void tickOtherCarts(bool event,uint64_t now);
    // Riding along on another player's truck or bike (passenger.h), as on the partner's.
    void tickGroupPassenger(const mod::puppet::Anchor& anchor,bool event,uint64_t now);
    // --- Offering the existing strand (offer_strand.h): opt-in `offer_strand`. While the game is signed in to the server
    // the config names and that server says this player's older strand may be offered (its notices answer, read with
    // the notice token below), the construction records he built that the game uploads are asked for, one at a time,
    // through the game's own upload call on the game thread: an empty online id with 0x2c9ed40, an id of the original
    // service with the uploader's re-create. The code and the uploader are checked before every call.
    mod::offer_strand::Offerer offerer;std::function<bool(uint64_t,bool)> offerAsk;bool offerTried=false;
    void tickOffer(uint64_t now);
    // --- What the game is told about this player's builds on the server (strand_notices.h): opt-in `strand_notices`.
    // The server's API is read on a thread of its own with the notice token the launcher took (`strand_token`); its
    // lines go into the notices' queue below. With `offer_strand` alone it is read for the server's word on his older
    // strand only (tickOffer), and nothing is told.
    std::unique_ptr<mod::strand::Poller> strandPoller;
    void strandStart();
    // --- Lost cargo notices (lostcargo.h): opt-in `lost_cargo_notices`. The game shares lost cargo through the server by
    // itself; this reads, on a thread of its own with the same notice token, which of this player's lost cargo other
    // players delivered, and its lines go into the notices' queue as the strand's do.
    std::unique_ptr<mod::lostcargo::Reader> lostReader;
    void lostStart();
    // --- Route challenges (route.h, docs/ROUTES.md). The recording key (config route_record_key, K by default) starts and
    // stops recording the porter's path; the string goes into the log and a file in the co-op data folder's routes\.
    // A config `route` is a challenge this game runs: the checker is fed every tick with the porter's position; what it
    // says goes into the log (ROUTE ...) and, with `notices`, the info log; at the end a result file for the launcher.
    mod::route::Recorder routeRecorder;mod::marker::KeyEdge routeEdge;std::optional<mod::route::Checker> routeRun;
    std::string routeString;std::vector<std::u16string> routeLines;bool routeOver=false,routeTold=false;   // routeTold: a line was ever said
    uint64_t routeCasesAt=0;std::optional<unsigned> routeCasesSeen;
    // A start together (route_together; docs/ROUTES.md "Starting together"): K at the start asks the relay (RaceStart);
    // its RaceGo, to this game and the players near, arms the countdown and holds the checker until the moment.
    mod::route::Countdown routeCountdown;uint64_t routeAskedAt=0;std::string routeTogetherFrom;
    static std::string routeJson(const std::string& s);
    static std::u16string routeWide(const std::string& s);
    static std::string routeStamp();
    // The co-op data folder's routes\ (beside logs\: %LOCALAPPDATA%\OpenStrand for a player, a test copy's own
    // folder in the lab, $XDG_STATE_HOME/OpenStrand in the fake world). Never a path from the config.
    // Beside the mod's own files (the mod config's folder, redirect-data\mod): the proxy lets the mod write there; a folder
    // beside the logs is outside it (live 2026-11-18: "routes folder unavailable" in every game).
    std::filesystem::path modFolder;
    std::filesystem::path routesDir() const;
    bool routeWrite(const std::string& name,const std::string& text);
    // Route lines reach the info log whether or not `notices` is on (group play has no partner notices): the first one
    // brings the info log up.
    void routeSay(const std::string& line);
    void routeStart();
    // The porter's carried cases, read at most twice a second (carry_visual.h: cargo slots only); nullopt: unreadable.
    std::optional<unsigned> routeCases(uint64_t now,bool fresh=false);
    void routeAskTogether(uint64_t now,const mod::route::Point& at,bool pose);
    static_assert(mod::route::CountdownMs==ds::broadcast::RaceCountdownMs,"one countdown for the mod and the relay");
    void routeTakeTogether(uint64_t now);
    void tickRoute(uint64_t now);
    // --- Jobs (jobs.h, jobrunner.h, docs/reference/features/jobs.md): config `jobs` (off; on in test mode). One job loaded (the
    // config's `job`, or `puppet.job` "load NAME [coop|race] STAMP" from the mod folder's jobs\NAME.dsjob.json), its runner
    // fed every tick with the porter's place, riding flags, cases, vitals and the game's state flags; its actions posted
    // as command lines (jobaction.h) to the same inbox the debug menu uses; a convoy's events over the relay (JobJoin,
    // JobEvent, JobLeave; the countdown on RaceStart and RaceGo); its lines in the info log, its objective and clock on
    // the common telop when no other caption wants it, the next place as a HUD marker. puppet.job also takes "go",
    // "abandon" and "unload".
    std::unique_ptr<mod::jobrunner::Glue> jobGlue;std::filesystem::path jobCommand;std::vector<std::u16string> jobLines;bool jobTold=false;
    Background<mod::help::Api> jobHudJob;bool jobHudTried=false;std::optional<mod::help::Api> jobHud;
    // The server's jobs (jobclient.h, with job_token and online_server): its policy over the config, jobs fetched by id,
    // the list, the board, likes, publishing, and the run's reports. Every call on the worker's thread.
    std::unique_ptr<mod::jobclient::Worker> jobWorker;std::optional<mod::jobclient::Policy> jobPolicy;mod::jobclient::Reports jobReports_;uint64_t jobPolicyAt=0;
    std::vector<mod::hudmarkers::Mark> jobMarksNow;std::atomic<uint64_t> fakeJobFlags{0};std::atomic<bool> fakeJobFlagsKnown{false};std::atomic<int> fakeJobFight{-1};std::optional<bool> jobFight;std::optional<float> jobLife;uint64_t jobFightAt=0;
    // The job board (jobboard.h): a telop page of the server's community jobs and the story catalogue, opened from F7's Job
    // board, job_board_key or `puppet.job page open`; its rows post puppet.job lines. A story job's standard order is read
    // once a second while its run needs it (jobrunner.h OrderWatch).
    std::unique_ptr<mod::jobboard::Board> jobBoard;mod::jobrunner::Caption boardCaption;mod::marker::KeyEdge boardEdge;mod::chat::Keyboard boardKeys;
    bool boardKeysTaken=false,boardUp=false;uint16_t boardPad=0;uint64_t jobOrderAt=0;
    mod::jobaction::Facts jobFacts();
    bool jobLoad(const std::string& what,const std::string& mode);
    // A story job from the catalogue (`puppet.job story ENTRY [coop|race]`): the job a board row loads (jobs.h storyJob).
    bool jobStory(const std::string& entry,const std::string& mode);
    void jobSay(const std::string& line);
    void jobStart();
    // A puppet.job command for the server: "" when posted, else why not.
    std::string jobServerCommand(const std::vector<std::string>& w);
    // The server's answers (taken on the game thread).
    void jobServerAnswers(uint64_t now);
    // The run's reports (jobclient.h Reports): run-start at the go (the convoy id as its team), the runner's own events,
    // the result once; abandoned when the run is gone. Every tick, also with no job loaded (an unload ends the report).
    void jobReports(uint64_t now);void jobSignalsOut(uint64_t now);std::array<double,3> jobHere{};
    // Hostile mode (hostile.h): a shove at the nearest rival of this hostile race the others' bodies show within 3 m
    // (puppet.job shove, or hostile_key); a shove that passed this game's gate drains this porter's stamina through the
    // test mode's checked writer (testmode::refusal: the game thread, the porter readable, no event, not dead or caught),
    // never below hostile::FloorShare of its maximum, and is answered. The battery action uses the same checked path
    // for the battery component; no blood or cargo is written.
    mod::marker::KeyEdge hostileEdge;
    std::string jobShove(uint64_t now,bool battery=false);
    void jobHits();
    // The runner's action lines to the command path.
    void jobPostLines(uint64_t now);
    void tickJobs(uint64_t now);
    // The common telop's API for the job's caption and Strandbox, checked beside the game once.
    bool jobHudReady();
    // The job's caption on the common telop, only while no other caption wants it (the debug menu's panel, chat, F1, the
    // player list): it comes back when they close.
    void jobTelop(uint64_t now,const std::u16string& text);
    mod::jobrunner::Caption jobCaption;mod::jobrunner::Telop telopOwner;uint64_t fakeJobShows=0,fakeJobHides=0;
    // --- Strandbox, the job editor (jobeditor.h, docs/reference/features/jobs.md "The editor in the game"): config `strandbox` (off; on
    // in test mode; needs jobs). One draft, edited by `puppet.job` "edit VERB ARGS" lines: the telop's rows post them to
    // the command path, a test driver writes them. Shown on the common telop (F7 -> Strandbox, F7 again hides it, or
    // strandbox_key); while a draft is open its places are HUD markers and K records its line. Save writes the mod
    // folder's jobs\draft-NAME.dsjob.json; copy puts the DSJ1 string on the clipboard, in jobs\ and in the mod log; the
    // dry run loads the draft into the runner alone and comes back to the editor when it ends; publish needs the job
    // token. mod_status has `strandbox`.
    std::unique_ptr<mod::jobeditor::Editor> editor;bool editorDry=false,editorUp=false,editorKeysTaken=false;uint64_t editorDryEnd=0,editorGoAt=0;
    mod::jobrunner::Caption editorCaption;mod::marker::KeyEdge editorEdge;mod::chat::Keyboard editorKeys;uint16_t editorPad=0;std::string clipboardText;
    mod::jobeditor::HeightWatch editorHeight;bool editorSettled=false;   // the porter's height, every tick (the tick's clock): a place "here" only once it holds still
    mod::jobeditor::Here editorHere() const;
    void strandboxStart();
    std::vector<std::string> strandboxDrafts();
    // A file of the mod folder's jobs\, written over.
    bool jobsWrite(const std::string& name,const std::string& text);
    std::string editorFile;uint64_t editorFileOf=0;   // the file the open draft was opened from or saved in, and the draft it is (draftSerial)
    std::string strandboxFile(const std::string& base,uint64_t draft);   // where to save a draft: never over another draft's file
    void strandboxAutosave(uint64_t now);std::future<std::string> editorKept;   // the autosave being written: "" or why it was not
    bool clipboardSet(const std::string& text);
    std::string clipboardGet();
    void strandboxSay(const std::string& line);
    void strandboxShow();
    // One edit line ("VERB ARGS"), from the telop's rows or a test driver; then what it asks of the mod.
    void strandboxEdit(const std::string& line,uint64_t now);
    void strandboxAnswer(const std::string& tag,const mod::jobclient::Answer& ans);
    // F7 (or strandbox_key) with a draft open: shown <-> hidden. true when it did; else the caller does its own toggle.
    bool strandboxToggle();
    void strandboxKey(mod::jobeditor::Key k,uint64_t now);
    void tickStrandbox(uint64_t now);
    // --- The job board's page (jobboard.h).
    void jobBoardKey(mod::debugmenu::Nav k);
    void jobBoardOpen();
    // `puppet.job page open|close|key NAME`.
    void jobBoardCommand(const std::vector<std::string>& w,uint64_t);
    void tickJobBoard(uint64_t now);
    std::string jobBoardStatus() const;
    std::string strandboxStatus() const;
    // --- Notices (notice.h): opt-in `notices`. The partner joined / left / nobody yet, in the game's own info log.
    // `puppet.ride` "notice" shows a test line whatever the session does. With `strand_notices` alone (group play has
    // no partner) the same queue tells the lines about this player's builds, and nothing about a partner.
    std::unique_ptr<mod::notice::Notifier> notices;std::optional<mod::notice::Api> noticeApi;bool noticeTried=false,noticeTest=false;Background<mod::notice::Api> noticeJob;
#ifdef MOD_FAKE_NETWORK
    std::vector<std::u16string> fakeNotices;   // the fake world's info log: every line shown, in order
    std::vector<uint32_t> fakeNoticeColours;   // and the sender's colour each line was given (0: the native style)
#endif
    // F3: the test-mode switches on the game's common dialogue (debugmenu.h, tickDebugMenu).
    std::unique_ptr<mod::debugmenu::Menu> debugMenu;Background<mod::dialog::Api> dialogJob;mod::marker::KeyEdge debugEdge;
    // The game's common dialogue, once its code is checked; shared by the menus below. 0 unknown, 1 there, 2 not there.
    std::optional<mod::dialog::Api> dialogApi;int dialogState=0;
    // Y: text chat (chat.h, tickChat). puppet.chat (lab): "open", "type WORD" (_ for a space), "enter", "esc", each with the run's stamp.
    std::unique_ptr<mod::chat::Link> chatLink;std::unique_ptr<mod::chat::Box> chatBox;Background<mod::help::Api> chatHudJob;bool chatHudTried=false;std::optional<mod::help::Api> chatHud;
    // Spectating another player (spectate.h, config `spectate`): free-follow camera on local CameraEntity.
    std::unique_ptr<mod::spectate::Controller> spectator;
    Background<mod::spectate::CameraApi> spectateCamJob;bool spectateCamTried=false;std::optional<mod::spectate::CameraApi> spectateCamApi;
    // The camera-stack route (spectate.h StackApi): built once in the background like the camera API; empty when the
    // pinned code differs, then the watch uses the free fallback.
    Background<mod::spectate::StackApi> spectateStackJob;bool spectateStackTried=false;mod::spectate::StackApi spectateStackApi;
    Background<mod::help::Api> spectateHudJob;bool spectateHudTried=false;std::optional<mod::help::Api> spectateHud;std::string watchLine;   // "Watching Bea" while the overlay says it
    std::filesystem::path spectateCommand;mod::marker::KeyEdge spectateEscEdge;std::vector<std::u16string> spectateLines;
    bool spectateWatch(uint64_t relayId,const std::string& name={});
    void spectateStop(const char* reason="stopped");
    bool spectating() const;
    // The game kept driving its own camera over the free camera (spectate.h, OverrideTicks): the roster's watch then falls
    // back to its map marker.
    bool spectateCameraOverridden() const;
    void applySpectateFrame();
    // The editor's free camera, research probe (flycam.h; lab only: puppet_probe, the command file puppet.flycam).
    struct FlycamApis {mod::spectate::StackApi stack;mod::flycam::ObserverApi observer;mod::flycam::Cast cast;std::function<void(uint64_t camera,const mod::flycam::Lens&)> lens;std::function<bool(uint64_t player,float yaw,float pitch)> turn;std::string why;};uint64_t flycamTold=0;std::optional<mod::flycam::View> gameView();bool cameraBehind(const std::array<float,9>* faces=nullptr);uint64_t behindAt=0;   // the game's camera behind Sam, the way he looks (or will in a moment); behindAt: do so then
    // The wild things (mod_runtime_wild.cpp): leaps, places that pull, and what a vehicle has besides its engine.
    bool passengerReady();
    // Bodies of another size (mod_runtime_giant.cpp).
    struct Giants;std::shared_ptr<Giants> giants;double bodySize(uint64_t entity) const;void giantsFrame(uint64_t now);void giantsEnd();void giantsCamera(double size,uint64_t now);double walksAt(uint64_t entity);bool wildHeld() const;
    // A monster that is led (mod_runtime_beast.cpp).
    struct BeastControls { uint64_t manager=0;std::vector<std::string> names;std::vector<uint8_t> kinds;std::vector<std::array<uint32_t,4>> first;std::vector<std::pair<size_t,size_t>> tells; };bool beastControls(uint64_t entity,uint8_t type,BeastControls&);void beastStrands(uint64_t entity,uint64_t& strands);std::optional<std::array<double,3>> beastJointOf(uint64_t entity,size_t joint);std::optional<std::array<double,3>> beastAim();void beastThrows(uint64_t key,uint64_t entity,const mod::beast::Blow&,const std::array<double,3>& to,uint64_t now);std::vector<std::pair<std::string,mod::puppet::Transform>> beastRocks(uint64_t now);void beastRests(uint64_t now);
    struct Beast;std::shared_ptr<Beast> beast;uint64_t beastRun=0;struct BeastPack;std::shared_ptr<BeastPack> beastPack;void tickBeasts(uint64_t now);bool beastTake(const mod::btprobe::Ref&,std::string& why);std::optional<mod::puppet::Transform> beastSeat();struct Saddle;std::optional<mod::puppet::Transform> beastSeatOn(uint64_t entity,uint8_t type,const Saddle&,bool boss,unsigned place);Saddle beastSaddle(uint64_t entity,uint8_t type);
    bool beastAlive(uint64_t key);void beastFault();unsigned beastPlaceOf(uint64_t player);std::optional<mod::puppet::Transform> beastRiderAt(uint64_t player,bool held,const std::array<double,3>& said);void beastRiders();   // other players on the monsters: each sits on its copy here (rides along: held)
    void beastFall();void beastTell(uint64_t entity,uint32_t hash,uint32_t payload);struct Afloat;void beastAfloat(uint64_t entity,bool flies,bool strikes,Afloat&,uint64_t now);void trample(const std::array<double,3>& at,double wide,uint64_t now,std::map<uint64_t,uint64_t>& trod);void wildHurt(float part,const char* why,uint64_t now,uint64_t by=0);void beastSay(std::vector<mod::enemyanim::Sample>& out);bool beastHear(uint64_t from,const mod::enemyanim::Sample&,uint64_t now);void beastShock(uint8_t type,int blow,const std::array<double,3>& hit,bool hurts,uint64_t by=0);const char* beastNo();void beastReset(size_t control);void beastOthers(uint64_t now);bool beastPaint(mod::overlay::Scene&,bool pad);
    bool beastPut(uint64_t entity,uint64_t actor,const std::array<double,3>& at,double yaw);void beastWrite(uint64_t manager,size_t control,uint8_t kind,const std::array<float,4>& value);void letDown(const std::string& why);void wildToss(const std::array<double,3>& from,const std::array<double,3>& speed);int sizeBody(uint64_t entity,float k);
    bool beastThere();std::optional<std::array<double,3>> beastJoint(size_t joint);bool beastPlace(const std::array<double,3>& at,double yaw);void beastSet(size_t control,const std::array<float,4>& value);bool beastMind(bool awake);void beastDrop(const char* why);bool beastLeads() const;bool beastSits() const;bool beastLead(std::string& why,bool along=false);void beastLeave(const char* why);void beastCamera(double dt);void beastStep(double dt,uint64_t now);void beastFrame(uint64_t now);bool beastLine(const std::vector<std::string>& words,std::ostringstream& out,uint64_t now);
    struct Wild;std::shared_ptr<Wild> wild;std::optional<std::array<double,2>> wildAim(const std::string& cannon) const;std::vector<mod::scenery::Want> cannonWants(const mod::jobs::Object&);std::filesystem::path wildCommand;bool wildReady();bool wildRoped() const;void wildFrame();void wildStep();void wildStrandOver();void wildDrive(double dt,uint64_t now);void tickWild(uint64_t now);void wildJob();void wildNumbers(uint64_t vehicle,const mod::truckworks::Want&);void wildCarry(uint64_t vehicle);void wildOthers();void wildSea();mod::drivewire::Extra wildExtra() const;void wildRigs(uint64_t now);std::vector<mod::overlay::Flame> wildFlames() const;bool wildPaint(mod::overlay::Scene&,uint64_t now);void wildStop(const char* why);void wildSees(const std::array<double,9>& rows);
    void wildWeight(uint64_t porter,std::optional<float> share);void wildSafe(uint64_t porter,bool on);void wildBaby(uint64_t porter,bool on);double wildFall(uint64_t porter,const std::array<double,3>& at);void wildWorld(std::optional<float> factor);mod::truckworks::Mem wildMemory();
    std::filesystem::path flycamCommand;Background<FlycamApis> flycamJob;bool flycamTried=false;FlycamApis flycamApis;
    std::unique_ptr<mod::spectate::PushedCamera> flycamCamera;mod::spectate::InputGate flycamInput;bool flycamInputHeld=false;mutable mod::keytaps::Reader keyTaps;bool tapped(unsigned vk) const;   // rawKeyDown, and in a flight a press too short for a look at it (keytaps.h)
    mod::flycam::View flycamView;bool flycamObserving=false;std::optional<uint8_t> flycamNoSaveWas;
    std::array<double,3> flycamSamAt{};uint64_t flycamLastFrame=0,flycamLastStatus=0,flycamFrames=0;mod::marker::KeyEdge flycamEscEdge;
    // Sam is held where he stood while the world streams around the camera (his ground unloads; live fc1 he fell and died):
    // put back exactly when he moved, until the camera stops and the ground under him is back (or ReleaseMs).
    mod::puppet::Transform flycamSamT{};bool flycamPinning=false;uint64_t flycamPins=0,flycamReleaseFrom=0;
    void flycamPin(uint64_t now);void flycamAwake(uint64_t now);bool flyHeldUp=false;
    float flycamAcross=70,flycamOwn=70;void flycamLens(const mod::flycam::Lens&);   // how far across the game's camera saw when this one took over, and this one by itself, in degrees
    bool flycamStart(const std::optional<mod::flycam::View>& from,std::string& why);
    // Strandbox from the air (flyedit.h): the camera with the draft in its hand. Sam is held where he stood, his controls
    // locked. flyReturn: on the way back to him (or to the job's start, to play it), until the ground there is loaded.
    enum class FlyReturn : uint8_t {No,ToSam,Play};
    mod::flyedit::Wish flyWish;uint64_t flyWishOf=0;/* the load of a job it was made in (Glue::serial) */bool flyRides() const;bool amongOthers() const;void flyStay();   // what keeps him on the ground; a job under way that others are in too
    bool flyEditing=false,flyWanted=false,flyLocked=false,flyPadUsed=false,flyPlay=false,flyUp=false;mod::passenger::AwakeHold flyAwake;mod::passenger::Rise flyRise;FlyReturn flyReturn=FlyReturn::No;uint64_t flyReturnFrom=0,flySettleMs=0,flySayUntil=0;
    std::optional<mod::flycam::View> flyResume;std::optional<mod::puppet::Transform> flyWas;std::unique_ptr<mod::flyedit::Hand> flyHand;std::unique_ptr<mod::firststeps::Guide> flyGuide;double flyAirFar=0;void flyAir(const mod::scene::Scene&,const mod::flycam::Aim&,bool held);mod::keyplace::Board flyBoard;std::u16string sayCaption;uint64_t sayUntil=0;mod::firststeps::Seen flySeen() const;void flySteps(uint64_t now);mod::flyedit::Aim flyAim;std::string flySay;bool flyGood=false,flyWriting=false;std::string flyTyped;mod::jobeditor::Writing flyAsks;std::vector<std::string> flyIdeas;size_t flyIdea=0;bool flyAsked=false,flyReady=false;uint16_t flyWritePad=0xffff;void flyWrite(bool on);bool flyType(uint64_t now);void flySave();void flyBegin(const std::string& id,const mod::flyedit::Point& at,uint64_t now);bool flyKeys=false,flyCursor=false,flyClick=false;float flyCx=0,flyCy=0,flyWasX=0,flyWasY=0;uint64_t flySaidAt=0;std::array<bool,9> flySlots{};std::unique_ptr<mod::creator::Painter> flyPainter;mod::creator::View flyView();uint64_t flySaved=0;mod::dialog::Lock flyLock;
    // A job's structures in this game (stageset.h): the draft's while it is edited, else the loaded job's.
    struct LabelsPace {unsigned left=0,half=0,pairs=0;bool none=false,counting=false;uint64_t at=0;std::chrono::steady_clock::time_point from{};double taken[2]{},all=0,without=0,sum=0,squares=0;};
    LabelsPace pace;void labelsPace(uint64_t now);   // the lab's `labels pace`
    bool labelsLab=false;uint64_t labelsAt=0,labelsNoted=0;static mod::cargolabels::Board& labelBoard();void tickLabels(uint64_t now);void labelsLine(const std::string& text);   // mod_runtime_labels.cpp
    std::optional<mod::scenery::Set> scenerySet;uint64_t sceneryAt=0,sceneryLowAt=0,sceneryEndAt=0;void sceneryLetDown(const std::vector<std::string>& gone);std::string sceneryLowOf;std::map<size_t,std::pair<uint64_t,double>> sceneryLows;int sceneryLow=0;bool sceneryNoted=false;std::vector<mod::scenery::Want> sceneryLab;std::optional<mod::lamps::Set> lampSet;bool lampsNoted=false;size_t lampsSaid=0;uint64_t lampsSaidAt=0;std::map<std::string,mod::lamps::Lamp> lampsLab;
    struct Shining { std::string id;mod::scenerykinds::Kind kind;std::string shine;mod::puppet::Transform at; };   // a piece that may shine (lampkinds.h)
    // The people of a job (personkinds.h, mod_runtime_people.cpp).
    struct People;std::shared_ptr<People> people;void tickPeople(uint64_t now);void peopleWant(const mod::jobs::Job*);void peopleFrame();void peopleWalk(double dt);bool peopleComes(const std::string& id) const;mod::personkinds::Talk personSays(const std::string& id) const;std::string peopleStatus() const;std::optional<RiderVehicle> peopleCar(uint64_t leader);void peopleSeats();bool peopleRide=false;/* somebody of them rides along with whoever leads them: passenger.h seats */void peopleFears(uint64_t now);struct FoeUp { std::array<double,3> at;double near;bool dead,hush; };std::vector<FoeUp> foesUp();void peopleTalk(uint64_t now);bool peoplePaint(mod::overlay::Scene&);void peopleEnd();
    // A camera of the job shows something (film.h): asked for by a trigger, the opening of a job, or whoever builds one.
    struct Film;std::shared_ptr<Film> film;bool filmOn() const;void filmAsk(const mod::jobs::Job&,const std::vector<std::string>& ids,const std::string& why,bool builds=false);void tickFilm(uint64_t now);bool filmFrame(uint64_t now);bool filmPaint(mod::overlay::Scene&,std::string& key);
    struct Party;std::shared_ptr<Party> party;bool partyMay(uint64_t now);void tickParty(uint64_t now);void partyShove(uint64_t now);void partyChase(uint64_t now);void partyPain(uint64_t now,const std::vector<std::pair<uint64_t,uint16_t>>& theirs);void partyCaught();uint64_t partyBlind=0;void partyFrame(uint64_t now);std::optional<mod::leap::Tie> partyTie(uint64_t now,const std::array<double,3>& here,const mod::leap::World&,double dt);std::vector<mod::overlay::Cord> partyCords();bool partyPaint(mod::overlay::Scene&,std::string& key);std::string partyStatus() const;   // portals, shoving, the others' strands (docs/design/party.md)
    struct WildFlight { std::array<double,3> at{},speed{};double yaw=0; };std::optional<WildFlight> wildFlight() const;std::optional<mod::overlay::Cord> wildCord() const;   // where the mod holds him in the air now, degrees; the strand he hangs on
    struct Returns;std::shared_ptr<Returns> returns;void tickReturns(uint64_t now);bool returnsPaint(mod::overlay::Scene&,std::string& key);void wildDrop();   // whoever falls is back at his last checkpoint (returns.h)
    mod::dialog::Lock sceneKeys;bool sceneLocked=false;uint64_t sceneUnlockBy=0,sceneQuietFrom=0;void sceneLock(uint64_t now);void tickSceneLock(uint64_t now);
    bool talkView() const;bool talkBegin(uint64_t now);void talkTick(uint64_t now);void talkCamera(uint64_t now);bool talkPaint(mod::overlay::Scene&,std::string& key);uint32_t talkKeys() const;   // somebody speaks to him, with a camera of its own (talkview.h)
    // What lies about to be picked up (picks.h, mod_runtime_picks.cpp), and the short sounds of a job.
    struct Picks;std::shared_ptr<Picks> pickState;std::map<std::string,mod::lamps::Lamp> pickLamps,peopleLamps,partyLamps;uint64_t picksGive(mod::pickkinds::Id,uint64_t player=0) const;bool picksAny() const;std::set<std::string> picksDrawn() const;void tickPicks(uint64_t now);void picksWant(std::vector<mod::scenery::Want>&,const mod::jobs::Job*);void picksFrame();bool picksPaint(mod::overlay::Scene&,std::string& key);void cue(mod::cues::Cue);
    // The crates that sides steal from each other (raid.h, mod_runtime_raid.cpp): their pieces of scenery, what the picture says of them, and where they are in this frame.
    struct Raids;std::shared_ptr<Raids> raids;void raidWant(std::vector<mod::scenery::Want>&,std::vector<Shining>&);void raidFrame();std::vector<mod::arena::Facts::Crate> raidSeen();std::optional<mod::scenery::Want> crateAt(unsigned side);
    struct Movers;std::shared_ptr<Movers> movers;void moversWant(std::vector<mod::scenery::Want>&,const mod::jobs::Job*,std::vector<Shining>&);void moversFrame();void moversVehicles(double dt);std::string moversUnder(const std::array<double,3>&);std::string moversMet(const std::array<double,3>& from,const std::array<double,3>& at);const mod::puppet::Transform* moversIs(const std::string& id) const;double moversTime();mod::puppet::Transform moversOn(const mod::puppet::Transform&,uint64_t player,double lateMs);bool moversLine(const std::string& verb,std::istream&);   // mod_runtime_movers.cpp
    void tickLamps(const std::vector<Shining>&);void tickScenery(uint64_t now);bool sceneryCovers() const;void sceneryLine(const std::string& text);   // mod_runtime_scenery.cpp
    mod::stageset::Set stageSet;uint64_t stageAt=0,stagePorter=0;std::vector<mod::stageset::Want> stageWants;std::set<uint32_t> stageGiven;bool stageNoted=false;void tickStageSet(uint64_t now);
    // A run's own cargo (cargoset.h), and where its pieces are for the runner.
    void jobSavesNow(const std::vector<mod::cargo::Record>&);uint64_t jobSavesSeen=0;bool jobCargoAway=false,jobSavesTried=false;   // jobCargoAway: he was out of the world since the crates were last looked at
    mod::cargoset::Set jobCargoSet,jobGearSet;   // jobGearSet: arms and gear, each game its own
    // Those that everybody in the run shares (jobcrates.h). jobRides: the vehicles he has driven in it, by their carrier's id, and where each was last. jobBegan: when it began here (unix ms), and which run that is.
    mod::jobcrates::Crates jobCrates;struct JobRide {uint64_t entity=0;std::array<double,3> at{};};std::map<uint32_t,JobRide> jobRides;uint64_t jobRiding=0;std::pair<uint64_t,int64_t> jobBegan{};
    std::optional<mod::jobcrates::Place> jobCrateAt(const mod::cargo::Record&,bool onBack,const std::array<double,3>& me);void jobRidesNow();
    double jobCrateLife(uint32_t hash,float contents);std::map<uint32_t,uint32_t> jobCrateFull;std::map<unsigned,double> jobCrateSaid;   // what the game gives the content of each kind of crate; the last condition logged, by number
    // What everybody begins with (jobs::Start::give): around him where he was as it began, onto his back as far as it fits.
    struct JobGiven {bool on=false,told=false;std::array<double,3> at{};double yaw=0;uint64_t since=0;std::map<std::string,uint64_t> asked;} jobGiven;std::shared_ptr<mod::vehicleload::Native> jobOntoBack;bool jobOntoBackTried=false;void jobGivenOn(const std::vector<mod::cargoset::Piece>&,uint64_t manager,uint64_t porter,uint64_t now);
    double jobGround(const std::array<double,3>& at);struct JobCargoLies {std::array<double,3> said{},last{};};std::map<std::string,JobCargoLies> jobCargoLies;uint64_t jobCargoAt=0,jobCargoRun=0;bool jobCargoNoted=false,jobCargoShared=false;std::string jobCargoLine;std::optional<std::vector<mod::jobs::Sample::Piece>> jobCargo;void tickJobCargo(uint64_t now);
    // A draft's or a run's weather (skykinds.h).
    std::optional<mod::weather::Api> jobWeather;std::string jobSkyKey;uint64_t jobSkyAt=0,jobSkyRenewed=0,jobSkyPorter=0;bool jobSkyNoted=false;void tickJobSky(uint64_t now);
    mod::comeback::Back jobBack;bool jobBackNoted=false;void tickJobBack(uint64_t now);uint64_t jobBaseRun=0;std::string jobBaseId;void tickJobBase(uint64_t now);void shotAt(uint64_t player,const mod::shotrules::Shot&,uint64_t now);void shotBlood(uint64_t now);uint64_t shotLast(uint64_t now);uint64_t shotOutBy() const;void shotBack(uint64_t now);void shotBy(uint64_t player,uint64_t now);bool blowReaches(uint64_t by,const std::array<double,3>& at,uint64_t now) const;void shotTest(unsigned what);std::set<uint64_t> unseenFoes() const;bool shotPaint(mod::overlay::Scene&) const;
    uint64_t cardsAt=0,cardsTitleAt=0,cardsSavesAt=0,cardsOverAt=0;bool cardsNoSave=false;bool groupMenuHere() const;unsigned groupKeyHere() const;std::string cardsKey,cardsNoted;std::optional<mod::overlay::Greeting> cardsTitle;void tickCards(uint64_t now);
    // The best run of the job he plays, run against (rival.h): asked for once it is loaded, a light beside him, the difference at each checkpoint.
    std::optional<mod::rival::Best> rivalBest;mod::rival::Gap rivalGap;std::string rivalAsked,rivalSaid;bool rivalAhead=false,rivalRuns=false;uint64_t rivalSaidAt=0;std::map<std::pair<int,int>,double> rivalGround;
    void rivalTick(uint64_t now);void rivalAnswer(const std::string& tag,const mod::jobclient::Answer&);bool rivalPaint(mod::overlay::Scene&);
   bool cardsMatchShown() const;
    // Something to play (finder.h, mod_runtime_finder.cpp). finderMove: on his way to a start or back, held there until the ground is under him.
    struct FinderMove {std::array<double,3> to{};uint64_t from=0,until=0,at=0;bool on=false;std::string place={};unsigned stood=0;};   // place: one of the homes, he looks at what stands there
    std::unique_ptr<mod::finder::Finder> finder;uint64_t finderListAt=0,finderLandAt=0,finderGoUntil=0,finderJoinUntil=0;bool finderAlone=false;std::optional<std::pair<uint32_t,uint64_t>> finderJoin;FinderMove finderMove;std::optional<std::array<double,3>> finderFrom;
    struct Homes;std::shared_ptr<Homes> homes;const mod::jobs::Job* homesJob() const;const std::string& homesKey() const;std::string homesBeyond(const std::string& portal) const;std::optional<mod::jobs::Point> homesLooksTo(const std::string& id) const;void homesThrough(const std::string& portal,uint64_t now);void homesGo(const mod::places::Listed&,uint64_t now);bool jobBusy() const;int64_t serverClock() const;void tickHomes(uint64_t now);void tickPassers(uint64_t now);bool favourAsk(const std::string& id,unsigned answer,uint64_t now);void tickFavour(uint64_t now);bool homesAnswer(const std::string& tag,const mod::jobclient::Answer&,uint64_t now);void homesDo(const mod::finder::Act&,uint64_t now);mod::creator::Stay homesStay() const;void homesPut(uint64_t now,bool hub=false);void personOpens(const std::string& id,unsigned answer,uint64_t now);   // the places that stay in the server's world (places.h)
    bool finderKeysTaken=false;uint16_t finderPad=0;mod::marker::KeyEdge finderEdge;uint64_t finderHeld=0;   // held since, while it is not clear yet whether he means the list
    mod::finder::Run finderRun(uint64_t now) const;void finderDo(const mod::finder::Act&,uint64_t now);void finderGo(uint64_t now);void tickFinderMove(uint64_t now);void tickFinder(uint64_t now);
    mod::quietlist::List silenced;bool silencedRead=false;void hearing();void silence(uint64_t id,const std::string& name);
    mod::arrivals::Watch arrivals;bool cardsDrew=false,quickDrawn=false;   // the overlay has drawn here before; it draws the quick chat's wheel now
    // The group's menu (groupmenu.h, mod_runtime_groupmenu.cpp).
    struct GroupMenu;std::shared_ptr<GroupMenu> groupMenu;bool sticksHeld=false,sticksLong=false;bool groupMenuTried=false;bool groupMenuShown() const;bool groupMenuFresh();bool groupPanelHeld() const;bool groupMenuTakes(mod::groupmenu::Menu::Page) const;void groupMenuPeople(uint64_t now);void groupMenuStatus(uint64_t now);void groupMenuOpen(std::optional<mod::groupmenu::Menu::Page>,uint64_t now);void groupMenuStart();void groupMenuStop();void groupMenuHands(bool on);void groupMenuFrame();
    world::menusettings::Wishes groupMenuWishes();void groupMenuSettings();void settingNow(const std::string& key,const std::string& value);
    void groupMenuDo(const mod::groupmenu::Act&,uint64_t now);void groupMenuAnswers(uint64_t now);void groupMenuThings(uint64_t now);void groupMenuStory(uint64_t now);void groupMenuNext(uint64_t now);void groupMenuWayEnds();void tickGroupMenu(uint64_t now);void groupMenuCommand(const std::string& text,uint64_t now);void groupMenuPaint(mod::overlay::Scene&,std::string& key,uint64_t now);
    // The mod's questions on a card of the overlay (askbox.h, mod_runtime_askbox.cpp).
    struct AskCard;std::shared_ptr<AskCard> askCardIs;AskCard& askCard();bool askUp() const;bool askFresh();bool askHere();mod::askbox::Way askWay();mod::dialog::Api askPages(mod::dialog::Api native);std::unique_ptr<mod::storydialog::Port> askStory(std::unique_ptr<mod::storydialog::Port> native);
    void askFrame();void askStop();void tickAskCard(uint64_t now);void askPaint(mod::overlay::Scene&,std::string& key,uint64_t now);
    std::unique_ptr<mod::welcome::Guide> welcomeGuide;void tickWelcome(uint64_t now,bool world);   // welcome.h, kept in mod/welcome.txt
    void finderSignals(const std::vector<ds::broadcast::SignalNews>&,uint64_t now);std::string finderCommand(const std::vector<std::string>&,uint64_t now);
    struct JobVehicle {std::string id;uint64_t at=0,run=0;bool there=false;uint64_t entity=0;};std::map<std::string,JobVehicle> jobVehicles;uint64_t jobVehicleAt=0,jobVehicleSweepAt=0,jobVehiclePorter=0,jobVehicleSerial=0;bool jobVehicleNoted=false;void tickJobVehicles(uint64_t now);
    std::optional<float> flyBlood;uint64_t flyBloodAt=0;bool flyHurt(uint64_t now);   // Sam lost blood since the last look
    // The flight along a job before he plays it for the first time (tour.h). tourAt: since when, 0 not flying.
    std::optional<mod::tour::Flight> tourFlight;uint64_t tourAt=0,tourStillAt=0;std::array<float,3> tourStood{};std::set<std::string> tourSeen;bool tourKeys=true;void tickTour(uint64_t now);bool anyKey() const;
    struct {mod::flycam::View from,to;uint64_t at=0;} flyGlide;std::optional<mod::flycam::View> flyBelow;void flyLook(bool map);std::vector<std::pair<std::string,mod::jobs::Point>> flyAfloat;uint64_t flyAfloatAt=0,flyAfloatOf=0;void flyLand(uint64_t now);mod::creator::Built flyBuilt(double y);mod::creator::Lie flyLies(const std::string& id,const mod::flyedit::Point& at,double heading);mod::creator::Land flyGround(double y);struct {uint64_t at=0;std::string of;double turn=0,up=0,looks=0;std::optional<double> apart;mod::flyedit::Point on{};mod::creator::Room room;} sceneryLie;std::optional<double> groundFrom(double x,double y,double z);bool dryGod=false,editorTrial=false;std::string editorTrialId;void strandboxTrial(const mod::jobclient::Answer&,uint64_t now);void strandboxBuild(const mod::jobclient::Answer&,uint64_t now);void strandboxEarlier(const mod::jobclient::Answer&,uint64_t now);std::set<std::string> dryFired;std::string dryTold;uint64_t dryToldAt=0;
    bool flyKitsRead=false,flyKeeps=false;void flyKits();void flyKeep(const std::string& id,const std::string& text);void flyForget(const std::string& id);void flyDiscard(const std::string& file,uint64_t now);
    struct FlyShown{std::string wants,line;uint32_t tag=0;uint64_t since=0;};std::map<std::string,FlyShown> flyShown;uint32_t flyShownTag=0;void flyShow(uint64_t now,bool none=false);bool flyShowsAll() const {return flyEditing&&flyReturn==FlyReturn::No&&editor&&editor->active()&&editor->showsAll();}   // groups to look at while he builds
    mod::buildalong::Along along;std::vector<mod::jobclient::Building> alongOpen;uint64_t alongDraft=0,alongListAt=0,alongTold=0;void tickAlong(uint64_t now);void alongJoin(const std::string& id,uint64_t now);void alongAnswer(const mod::jobclient::Answer&,uint64_t now);
    std::vector<mod::creator::Deed> flyDeeds;std::vector<std::string> flySaved_;std::string flyThen;uint64_t flyShelfAt=0;std::pair<uint64_t,uint64_t> flyEarlierOf{};void flyShelf(bool read);void flyDeed(const std::string& id,uint64_t now);
    void flyOpen();void flyEnd();void flyTick(uint64_t now);void flyBack(FlyReturn);void flyNow(const mod::flyedit::Out&,uint64_t now);std::string flyText() const;void flyDraw();void flyCamera(const mod::puppet::Transform&);bool flyOverlayNoted=false;
    mod::pad::Gamepad flyPad(uint8_t* mouse=nullptr) const;
    std::unique_ptr<mod::arena::Painter> arenaPainter;uint64_t arenaCamera=0;std::array<double,3> arenaEye{},arenaAhead{0,1,0};
    // What covers a place the overlay draws (mod_runtime_sight.cpp).
    uint64_t setupLookAt=0,setupSince=0,setupSaidAt=0;unsigned setupTold=0;bool higgsReadyTold=false;void tickSetup(uint64_t now);   // the game does not come out of its set-up (setupwatch.h)
    struct Solids;std::shared_ptr<Solids> solidsState;void solidsLook(const std::array<double,3>& eye);std::vector<mod::overlay::Part> solids();std::string solidsText() const;std::shared_ptr<mod::sight::Board> sightBoard;uint64_t sightUs=0;bool solidsOutline=false;void solidsTell();void sightLook(mod::overlay::Scene&,const std::array<double,3>& eye,uint64_t now);
    bool flycamReady();void placesLook();void placesFrame();bool placesPaint(mod::overlay::Scene&);
    void tickFlycam(uint64_t now);void flycamFrame();void flycamStop(const char* why);void flycamObserver(bool on);void flycamStatus(const char* what);
    mod::chat::Feed chatFeed;bool chatDirty=false,chatCardFailed=false,chatOnCaption=false;uint64_t chatDrawFrom=0;   // on the overlay (mod_runtime_chat.cpp)
    bool chatOnCard() const;bool chatFresh();bool chatHeard(const mod::colours::Text&);bool chatTyped(const std::u16string& title,const std::u16string& text);void chatTypedAway();void chatPaint(mod::overlay::Scene&,std::string& key,uint64_t now);
    mod::marker::KeyEdge chatEdge,chatEnterEdge;uint64_t chatBusyAt=0;std::vector<mod::colours::Text> chatLines;std::filesystem::path chatCommand;std::vector<mod::chat::Press> chatScripted;bool chatOpenCommand=false;
    // P: the server page (serverinfo.h, tickServerInfo).
    struct MapWhere {std::atomic<float> x{0},y{0};std::atomic<uint32_t> area{0};std::atomic<bool> known{false};};std::shared_ptr<MapWhere> mapWhere=std::make_shared<MapWhere>();
    std::unique_ptr<mod::mapicons::Link> mapLink;const mod::mapicons::Board* mapBoard=nullptr;bool mapHooked=false,areaTried=false,areaZeroNoted=false;uint32_t gameArea=0;uint64_t mapNotedUpdates=0,mapNotedAt=0;std::function<uint32_t()> areaOf;std::filesystem::path mapCommand;
    mod::travel::Answer travelAnswer;mod::travel::Decision travelDecision;std::unique_ptr<mod::travel::Menu> travelMenu;
    std::future<mod::strand::Fetched> travelRead;std::string travelWanted,travelPending;bool travelVisit=false;bool travelOpen=false;uint64_t travelNextPoll=0,travelLastAnswer=0,travelEntity=0;
    std::unique_ptr<mod::join::Mover> travelMover;
    using TravelTeleport=std::function<void(uint64_t,const mod::puppet::Transform&)>;
    Background<TravelTeleport> travelNativeJob;TravelTeleport travelTeleport;bool travelNativeTried=false;
    std::unique_ptr<mod::serverinfo::Screen> infoScreen;mod::marker::KeyEdge infoEdge;std::future<mod::strand::Fetched> infoRead;
    // Hold F1: the co-op keys on the game's common telop (help.h). puppet.help (lab): "at <pivot> <x> <y> <stamp>" moves
    // it, "show <stamp>" / "hide <stamp>" hold and release the key for an unattended test.
    std::unique_ptr<mod::help::Page> helpPage;bool helpTried=false,helpHeld=false,helpCard=false;mod::help::Facts helpFacts;Background<mod::help::Api> helpJob;std::filesystem::path helpCommand;
    void tickHelp(uint64_t now);
    void tickNotices(uint64_t now);
    // --- Test mode (testmode.h, config `test_mode`, README "Test mode"): for alpha testers, off by default. The material
    // key asks the game for a set of crates beside the porter (one set every 5 s, at most 20 of his on the ground); blood
    // and stamina are kept full. Every write goes through testmode::refusal: the game thread (this runs only from the
    // game-thread tick), the porter readable, no game event, not down and not caught. The info log tells the player once
    // that it is on, and each set dropped. The vehicle's battery is not kept full: its charge field is not known for
    // this build (game_offsets.md, "Test mode"); the porter's own battery is. F3 changes which are kept (testStamina...).
    mod::testmode::Dropper testDropper;mod::marker::KeyEdge testEdge;std::vector<std::u16string> testLines;
    bool testAnnounced=false,testNoted=false;uint64_t testReadAt=0,testFullAt=0,testGaugeAt=0;unsigned testLimit=mod::cargo::FirstRecords;std::string testGaugeWhy="start";
    unsigned testSets=0,testCrates=0,testRefused=0;uint64_t testBloodWrites=0,testStaminaWrites=0,testBatteryWrites=0;
    bool testStamina=false,testBlood=false,testBattery=false;   // the config's switches at the start, then the player's (F3)
    // The calls behind it, native or the fake world's: make a crate, the porter's status block, his state, the writer.
    std::function<void(uint32_t,const mod::puppet::Transform&)> testCreate;std::function<std::vector<mod::cargo::Record>(unsigned)> testRecords;
    std::function<uint64_t(uint64_t)> testBlock;std::function<mod::vitals::State(uint64_t)> porterVitals;
    mod::testmode::Writable testWritable;mod::testmode::Poke testPoke;
#ifdef MOD_FAKE_NETWORK
    std::vector<mod::testmode::Drop> fakeDrops;   // the fake world's crates: every one asked for, until the test takes it
    mod::vitals::State fakeVitals{true,false,false,false};   // fakeVitalsSet: with the signals above
    // The fake world's vehicles (others_vehicles, passenger.h): what this fake porter drives (mod_test_set_ride_kind; his
    // vehicle is under him), the fake player mover (holds him at a place; a roof he cannot pass down through while above
    // it), the fake ground placement (ground at one height, none at x >= the cliff), his riding controls, and the
    // vehicles the fleet made here.
    uint8_t fakeRideKind=0,fakeMover=0;std::optional<mod::puppet::Transform> fakeHeld;double fakeRoof=std::nan("");
    double fakeGround=std::nan(""),fakeCliffX=1e18;bool fakeIsVehicle=false;float fakeVehicleType=-1;uint8_t fakePackFlags=0x44;uint32_t fakeStates=2;float fakeLegs=1;std::optional<uint8_t> fakeRest;std::set<uint64_t> fakeNotSolid;   // fakeStates: bit 0 no fall, 1 walking, 2 no rest

    std::map<uint64_t,mod::puppet::Transform> fakeVehicles;uint64_t fakeVehicleNext=0x7000000;
    static constexpr uint64_t FakeOwnVehicle=0x6f00000;
    void fakePlace(const mod::puppet::Transform& t,bool ground){
        auto p=t.position;
        if(ground&&std::isfinite(fakeGround)&&p[0]<fakeCliffX&&std::fabs(fakeGround-p[2])<=2.0)p[2]=fakeGround;   // the game's probe: 2 m up and down
        fake->mutate([&]{fake->pose(p[0],p[1],p[2],t.rotation.data());});
    }
    void fakeMoverStep(){
        if(fakeMover!=mod::passenger::Held||!fakeHeld)return;
        double z=0;fake->mutate([&]{std::memcpy(&z,fake->data.data()+0x60d8,8);});
        auto t=*fakeHeld;if(std::isfinite(fakeRoof)&&z>=fakeRoof)t.position[2]=std::max(t.position[2],fakeRoof);
        fake->mutate([&]{fake->pose(t.position[0],t.position[1],t.position[2],t.rotation.data());});
    }
    // The fake world's collision capsules (a capsule per body entity: in the world or not), camera requests and save: what
    // the mod made and asked, and the test's save (mod_test_set_save: a capture job prepared, kicked by the guard each tick).
    std::map<uint64_t,std::pair<uint64_t,bool>> fakeCapsules;uint64_t fakeCapsuleNext=0x8000000;unsigned fakeCapsulePlaces=0;
    unsigned fakeCamWrites=0;uint16_t fakeCamParam=0;std::atomic<int> fakeSaveJob{0};unsigned fakeKicks=0,fakeKickHolds=0;mod::saveguard::Guard fakeGuard;
    mod::collide::Api fakeCollideApi(){
        mod::collide::Api a;
        a.valid=[this](uint64_t body,uint64_t comp){auto it=fakeCapsules.find(body);return it!=fakeCapsules.end()&&it->second.first==comp;};
        a.attach=[this](uint64_t body,const mod::puppet::Transform&){uint64_t c=fakeCapsuleNext+=0x10;fakeCapsules[body]={c,true};
            return mod::collide::Made{c,true,mod::collide::StandingHeight,0.35f};};
        a.place=[this](uint64_t,const mod::puppet::Transform&){++fakeCapsulePlaces;return true;};
        a.enable=[this](uint64_t c){for(auto& k:fakeCapsules)if(k.second.first==c)k.second.second=true;return true;};
        a.disable=[this](uint64_t c){for(auto& k:fakeCapsules)if(k.second.first==c)k.second.second=false;return true;};
        return a;
    }
    mod::ridecam::Api fakeRideCamApi(){
        mod::ridecam::Api a;
        a.mode=[](uint64_t){return uint64_t(0x7f0000);};
        a.still=[](uint64_t,uint64_t){return true;};
        a.write=[this](uint64_t,const mod::ridecam::Feed& f){++fakeCamWrites;fakeCamParam=f.parameter;return true;};
        a.cameraPoint=[](uint64_t){return std::array<float,3>{0,0,0};};
        a.onRoad=[](uint64_t){return false;};
        return a;
    }
    mod::saveguard::Api fakeSaveGuardApi(){
        mod::saveguard::Api a;
        a.phase=[this]{mod::saveguard::Phase p;if(fakeSaveJob.load()){p.job=true;p.task=0x55;}return p;};
        a.now=[]{return mod::nowMs();};
        return a;
    }
    mod::passenger::Api fakePassengerApi(){
        mod::passenger::Api a;
        a.state=[this](uint64_t){return fakeMover;};
        a.hold=[this](uint64_t,const mod::puppet::Transform& at){fakeMover=mod::passenger::Held;fakeHeld=at;return true;};
        a.move=[this](uint64_t,const mod::puppet::Transform& at){if(fakeMover!=mod::passenger::Held)return false;fakeHeld=at;return true;};
        a.attach=[this](uint64_t,uint64_t vehicle,const mod::passenger::Seat&){   // a helper seat: on the vehicle's right side
            auto it=fakeVehicles.find(vehicle);if(it==fakeVehicles.end())return false;auto t=it->second;
            for(int k=0;k<3;++k)t.position[size_t(k)]+=1.7*t.rotation[size_t(k)];
            fakeMover=mod::passenger::Held;fakeHeld=t;return true;};
        a.release=[this](uint64_t){fakeMover=mod::passenger::Free;fakeHeld.reset();};
        a.seated=[this](uint64_t,const std::optional<mod::passenger::Pose>& p){fakeIsVehicle=bool(p);if(p)fakeVehicleType=p->vehicleType;return true;};
        auto bit=[](unsigned f){return f==mod::passenger::NoFall?1u:f==mod::passenger::Walking?2u:4u;};
        a.solid.solid=[this](uint64_t e){return std::optional<bool>(!fakeNotSolid.count(e));};
        a.solid.set=[this](uint64_t e,bool on){if(on)fakeNotSolid.erase(e);else fakeNotSolid.insert(e);};
        a.solid.pieces=[](uint64_t e){return std::vector<uint64_t>{e|1ull<<40};};
        a.still.find=[](uint64_t porter){return porter;};
        a.still.flag=[this,bit](uint64_t,unsigned f){return std::optional<bool>((fakeStates&bit(f))!=0);};
        a.still.set=[this,bit](uint64_t,unsigned f,bool on){fakeStates=on?fakeStates|bit(f):fakeStates&~bit(f);};
        a.still.walks=[](uint64_t){return true;};
        a.still.legs=[this](uint64_t){return std::optional<float>(fakeLegs);};
        a.still.setLegs=[this](uint64_t,float w){fakeLegs=w;};
        a.still.rests=[this](uint64_t){return fakeRest;};
        a.still.restTo=[this](uint64_t,uint8_t part){if(fakeRest)fakeRest=part;return bool(fakeRest);};   // at once; the test ends it
        a.pack.find=[](uint64_t porter){return porter;};
        a.pack.flags=[this](uint64_t){return std::optional<uint8_t>(fakePackFlags);};
        a.pack.set=[this](uint64_t,uint8_t bits,bool on){fakePackFlags=uint8_t(on?fakePackFlags|bits:fakePackFlags&~bits);};
        return a;
    }
    mod::ride::Api fakeVehicleApi(){
        mod::ride::Api a;
        a.spawn=[this](uint8_t,const mod::puppet::Transform& t,mod::ride::Look){auto e=fakeVehicleNext+=0x100;fakeVehicles[e]=t;return e;};
        a.remove=[this](uint64_t e){fakeVehicles.erase(e);};
        a.place=[this](uint64_t e,const mod::puppet::Transform& t){auto it=fakeVehicles.find(e);if(it==fakeVehicles.end())return false;it->second=t;return true;};
        a.alive=[this](uint64_t e,uint8_t){return fakeVehicles.count(e)>0;};
        return a;
    }
    bool fakeDialogUp=false;unsigned fakeDialogAnswer=mod::dialog::NoAnswer;std::u16string fakeDialogBody,fakeTelop;   // the fake world's common dialogue and telop
#endif
    static std::string keyName(unsigned vk);static std::string keyCap(unsigned vk);   // keyCap: one of ours that is drawn alone (ownkeys.h)
    static std::u16string wide(const std::string& t);
    // New debug actions share one parser/dispatcher for the menu and puppet.debug.
    mod::commands::DebugActions debugActions;
    struct VehicleBodyRequest {mod::vehiclebody::Probe probe;bool debug=false,job=false;};
    std::vector<VehicleBodyRequest> vehicleBodyRequests;uint64_t vehicleBodyPorter=0;
    void tickVehicleBodies(uint64_t now,bool gameContext);
    std::optional<mod::parked::Api> debugVehicles;
    std::optional<mod::commands::DebugAction> debugHealthWaiting;uint64_t debugHealthSince=0;
    static constexpr uint64_t DebugVehicleMs=20000;   // a body may come late: wait 20 s
    struct DebugVehicle {std::string id;uint64_t since=0;bool done=false;uint8_t kind=0;std::array<double,3> at{};std::set<uint64_t> before;};
    std::vector<DebugVehicle> debugVehicleRequests;uint64_t debugVehicleSerial=0,debugPorter=0,debugObserveAt=0;
    size_t debugVehiclesAsked=0;   // in this world (the cap; the requests themselves go once concluded)
    mod::testmode::Dropper debugDropper;
    struct DebugCargo {uint32_t key=0;std::array<double,3> at{};uint64_t since=0;std::set<std::pair<uint32_t,uint64_t>> before;};
    std::vector<DebugCargo> debugCargoRequests;
    static std::pair<uint32_t,uint64_t> debugCargoIdentity(const mod::cargo::Record& r);
    void debugLog(const std::string& s);
    bool debugReplayCode(int packed);
    std::string debugApply(const mod::commands::DebugAction& action,uint64_t now);
    // The private room has been controllable (StayPrivateRoom) since it was entered: a later PrivateRoom + Cutscene is
    // the figures view, not the room's entry cutscene (commands.h, "Boss Battle replays").
    bool debugRoomSettled=false;
    void tickDebugActions(uint64_t now);
    void tickTestMode(uint64_t now);
    bool dialogReady();
    bool inWorldNow();
    bool playerFar(const std::string& name,double metres) const {return mod::roster::farAway(rosterRows,name,metres);}   // known to be further away (the player list)
    std::optional<uint64_t> storyWorld();
    void tickDebugMenu(uint64_t now);
    // F7: the debug menu (debugmenu.h, docs/debug-menu.md), with debug_menu or test mode. Its commands go to the shared
    // command path (commandInbox); puppet.menu (lab): "open", "close", "key up|down|left|right|enter|back|pgup|pgdn",
    // "run ID [V...]", each with the run's stamp.
    std::unique_ptr<mod::debugmenu::Panel> debugPanel;Background<mod::help::Api> panelHudJob;bool panelHudTried=false;std::optional<mod::help::Api> panelHud;
    mod::marker::KeyEdge panelEdge;uint16_t panelPad=0;bool panelKeysTaken=false;mod::chat::Keyboard panelKeys;
    std::mutex menuEchoLock;std::deque<std::string> menuEchoLines;std::atomic<bool> menuListening{false};
    void menuEcho(const char* s);
    std::string commandReady(const std::string& f);
    std::string panelStatus();
    void tickDebugPanel(uint64_t now);
    // The address the page reads: this game's server from online_server, whose form the config has checked.
    struct ServerAt {uint32_t address=0;uint16_t port=0;std::string base;};
    std::optional<ServerAt> serverAt() const;std::future<mod::strand::Fetched> policyRead(const ServerAt&) const;
    bool keyFree(unsigned k) const;
    mod::travel::State travelState(uint64_t now);
    void tickTravel(uint64_t now);
    bool infoKeyFree() const;
    void tickChat(uint64_t now);
    // Hold X: quick-chat wheel of fixed lines (quickchat.h, tickQuickChat). Sends via chatLink and (in broadcast mode)
    // as SignalKind::QuickChat so nearby players see the line on the sender's name tag for 5 s.
    std::unique_ptr<mod::quickchat::Wheel> quickWheel;mod::quickchat::Bubbles quickBubbles;mod::grouppings::Serials quickSerials{1};
    mod::quickchat::NativeInput quickNative;mod::marker::KeyEdge quickOffEdge;
    uint64_t quickLastTick=0,quickChatSent=0,quickChatSignalsSent=0,quickChatSignalsShown=0;
    void tickQuickChat(uint64_t now);
    // Watching another player's delivery (spectate.h, config `spectate`): free-follow camera on local CameraEntity
    // while local input is held back. `puppet.spectate`: "spectate <relay id> <stamp>", "spectate stop <stamp>",
    // "esc <stamp>", "orbit <dx> <dy> <stamp>". Roster code calls spectateWatch(relayId, name) / spectateStop().
    void tickSpectate(uint64_t now);
    // Which of the game's maps this porter is in: the relay keeps players of different maps apart (they reuse coordinates), and
    // the map page shows each player on his own. The last known value stands while the game is between maps.
    void tickArea();
    // The other players on the game's map (mapicons.h). puppet.map (lab): "kind N", "ring METRES COUNT" (test icons around this
    // porter, at that moment), "clear", each with the run's stamp.
    void tickPlayerMap(uint64_t now);
    // Far players on the HUD (hudmarkers.h): the map's players less those drawn here as bodies, published every tick for
    // the HUD's own job, which adds them to its marker list each frame. The pings of group play (grouppings.h) are a
    // second set on the same hook.
    // hudNames (lab `puppet.map hudnames N`): the nearest far players that get a name label (tickTag), 0 by default.
    bool rosterMarked=false,jobMarked=false;   // the watched player's marker was published (taken away once on the next tick without one)
    bool hudHooked=false,hudFailed=false;uint64_t hudNotedAt=0,hudNotedFrames=0;size_t hudNames=0;std::vector<mod::hudmarkers::FarName> farNamesNow;
    static mod::hudmarkers::Board& pingBoard();   // read by the HUD's job for as long as the game runs
    void tickHudMarkers(uint64_t now);
    // Map markers shared (groupmarkers.h, config group_markers): this player's map pins, read from the game's user-marker
    // records (read only) about once a second, said to the server when they change; the others' read on the link's thread
    // and drawn by the map's update as a second icon set (mapicons::attach). With player_map the map's hook is that
    // feature's; without it the hook is installed here with no players. puppet.pins (lab), each with the run's stamp: "kind N"
    // draws the pins with another of the map's icon kinds; "place X Y Z GROUP POINT" and "remove GROUP" below.
    std::unique_ptr<mod::groupmarkers::Link> pinsLink;mod::groupmarkers::Own pinsOwn;mod::groupmarkers::Outbox pinsOutbox;
    bool pinsHooked=false;uint64_t pinsLookAt=0,pinsNotedAt=0,pinsMapNoted=0,pinsMapNotedAt=0;size_t pinsMine=0;unsigned pinsNotedShown=~0u;std::filesystem::path pinsCommand;
    Background<mod::marker::Api> pinsApiJob;std::optional<mod::marker::Api> pinsApi;bool pinsApiTried=false;   // lab only: puppet.pins place/remove
    std::shared_ptr<MapWhere> pinsWhere=std::make_shared<MapWhere>();
#ifdef MOD_FAKE_NETWORK
    std::optional<std::vector<mod::marker::Record>> fakeUserMarkers;   // the fake world's user-marker block (mod_test_set_user_markers)
    uint32_t fakeArea=0;
#endif
    static mod::mapicons::Board& pinsBoard();   // the map's update reads it for as long as the game runs
    static mod::mapicons::Board& rawPinsBoard();   // the group pins before the story cases' are added
    void tickGroupMarkers(uint64_t now);
    // Story case markers (casemarkers.h, config case_markers; needs case_ledger): the cases of this game's shared story
    // orders lying on the ground marked on the HUD, and a pin for each on the map. With player_hud/player_map off the
    // corresponding half draws nothing. The labels are nametag records of their own (player 0), never markers of a player.
    mod::casemarkers::Tracker caseTracker;std::vector<mod::casemarkers::Marker> caseMarksNow;std::vector<mod::casemarkers::Pin> casePinsNow;
    std::vector<mod::hudmarkers::FarName> caseNamesNow,caseFriendNames;std::map<uint64_t,uint64_t> caseOrderNumbers;
    uint64_t casePinsSignature=0,caseMarkersAt=0;bool casePinsAttached=false;
    std::string caseMarksLogged;   // the HUD marks last written to the log (CASEMARK marks)
    static mod::hudmarkers::Board& caseBoard();   // the HUD's job reads it for as long as the game runs
    void tickCaseMarkers(uint64_t now);
    std::unique_ptr<mod::board::Link> deliveryBoard;uint64_t boardAt=0;
    void tickBoard(uint64_t now);
    void tickServerInfo(uint64_t now);
    // --- Names over heads (nametag.h): one of the game's hologram-name records above the partner body and above every
    // other player's body (others.h). On with config partner_tag; `puppet.ride` "tag on" / "tag off" test it. The
    // names are the nicknames the players sent. One Tags set holds them all: key 0 is the partner, a player id another
    // player; all use the one native api, record by record, exactly as the partner's label always did.
    // At most LabelsAtOnce (3) records are registered at once: the partner, then the players' bodies nearest this porter,
    // then body-less labels (cases on the ground): the game's HUD presents the three nearest records of all, so a case near
    // a player would otherwise take his name's place. `puppet.ride`
    // "tag all" lifts the limit (a label for every shown body; not run live), "tag near" puts it back.
    std::unique_ptr<mod::nametag::Tags> nameTags;bool tagTried=false,tagTest=false;Background<mod::nametag::Api> tagJob;uint64_t tagPorter=0;
    size_t tagLimit=mod::nametag::LabelsAtOnce;
#ifdef MOD_FAKE_NETWORK
    struct FakeLabel {std::u16string name;std::array<double,3> at{};};std::map<uint64_t,FakeLabel> fakeLabels;uint64_t fakeLabelNext=0x100;
#endif
    // Where a body's label goes: 2.1 m above its feet (game axes, z up), while the body is visible and readable.
    std::optional<std::array<double,3>> labelPoint(uint64_t body);
    void makeTags(mod::nametag::Api api);
    std::unique_ptr<mod::colours::Link> playerColours;
    uint32_t playerColour(uint64_t id) const;
    mod::colours::Roster coloursLogged;
    void tickPlayerColours();
    void tickTag(const mod::puppet::Anchor& anchor);
    std::filesystem::path markerCommand;
    // --- What this porter carries (carry_visual.h), read for the other players (others_carry) ---
    uint64_t carryReadAt=0;std::string carryLast;mod::carry::Outage carryOutage;
#ifdef MOD_FAKE_NETWORK
    std::optional<mod::carry::Summary> fakeCarried;
#endif
    void tickCarry(uint64_t now);
    // --- end ---
    // Structure levels (roads.h Levels), for the group's levels (tickGroupRoads).
    mod::roads::Levels levelApi;bool levelTried=false;
    uint64_t imageSize=0;
    std::function<bool(uint64_t,uint8_t)> orderRequest;   // the game's own request on an order (orders.h)
    mod::orders::Snapshot orderSnap;   // the order and unit tables, one read for every consumer in 200 ms (orders.h)
    uint64_t orderReadAt=0,orderSent=0,orderApplied=0;bool orderTried=false,orderLinked=false;
    // The story's saves for the lab commands (puppet.story, tickStory) and the host's finished-order capture (story.h).
    std::function<void()> storySave;std::function<int(uint8_t,uint8_t)> storyLoad;
    std::optional<mod::story::Account> storyAccount;std::optional<mod::story::Stamp> storyNewest;std::filesystem::path storyFolder,storyCommand;
    bool storyTried=false;uint64_t storyWatchUntil=0,storyWatchNext=0;
    unsigned guardNoted=0,cullNoted=0,walkNoted=0;
    // The partner body's queue of deferred rep calls (game_offsets.md, "Deferred rep calls"): what the mod's own
    // calls put there in a tick is run at the end of that tick with the game's own flush, so no node waits for a
    // rep update the body may not get before the game resets the arena the nodes live in.
    struct RepWatch { uint64_t entity=0,entryEntity=0,entryHead=0,flushed=0,waiting=0; };
    RepWatch repBody,repSelf;uint64_t repWatch=0,repNoted=0,repNotedAt=0;bool repTried=false;std::function<void(uint64_t)> repFlush;
    uint64_t repQueue(uint64_t entity,uint64_t* repOut=nullptr);
    // The game's culling pass (game_offsets.md, "Culling job and a drawable that left the tree") walks its tree with no
    // lock, and a drawable moved meanwhile can end up listed with no place. The mod moves and attaches entities in
    // its tick, so the tick first waits (at most 4 ms) for a pass that is running to end: manager
    // *(image+0x578c130), +0x8 jobs running, +0x3c pass active.
    uint64_t cullTicks=0,cullBusy=0,cullGaveUp=0,cullNotedAt=0;
    void cullQuiet(uint64_t now);
    void repTickStart();
    // The body is made from the player's resource, so it carries the player's inventory component
    // (DSPlayerAKukanInventoryComponent, vtable 0x3d7eec8), whose update, while its "active" bit (+0x270 bit 0) is
    // set, sets shader variables on the entities a global names (this porter and his gear) from the body's own
    // update job: an unlocked write to another entity's queue of deferred calls from another worker, which is what
    // corrupted those queues (game_offsets.md, "Deferred rep calls"). The body has no inventory to show: the bit is
    // kept clear on the body.
    uint64_t kukanCleared=0,kukanNoted=0,kukanNotedAt=0;
    void quietInventoryOf(uint64_t body,uint64_t now,uint64_t& kukanBody,uint64_t& kukanComponent);
    // One tick of the crowd experiment (game thread, after the partner's body was driven).
    void tickCrowd(const mod::puppet::Anchor& anchor,uint64_t now);
    // The game thread's last tick, for the watchdog on the mod's own thread (guard_win.h, breakEndlessWalk).
    std::atomic<uint64_t> gameTickUs{0};uint64_t ringTriedUs=0;unsigned ringNoted=0;
    void watchRing(uint64_t clockUs);
    void repTickEnd(uint64_t now);
    void tickGuard();
    std::string storyState(const mod::story::SaveState& s);
    void tickStory(uint64_t now);
    void tickHostFinish(uint64_t now);
    // Which finished main orders each save of this player has, for catching up with the group (groupbook.h): noted at each save the game writes.
    void tickGroupBook(uint64_t now);
    mod::groupbook::Recorder bookRecorder;std::optional<world::groupstory::Book> book;uint64_t bookAt=0,bookSessionAt=0;bool bookOffer=false;std::string bookNews;std::set<std::string> bookLogged;
    // The player's own things (groupstory_format.h Gear, Own): which of them each save has, and what this start has to settle about them.
    mod::groupbook::GearKeeper gearKeeper;std::optional<world::groupstory::Gears> saveGear;std::optional<world::groupstory::Own> own;std::optional<mod::story::Stamp> ownSave;uint64_t gearWaitSince=0;std::string ownTold;
    void ownRead();                      // once: the launcher's hand-over file
    void ownStart();                     // the ledger's core is new: what it has to settle with the server
    void ownSettled();                   // the server has settled it: the launcher is told
    bool gearKnown(bool loaded,uint64_t now);
    world::groupstory::Gear gearLook();
    std::optional<world::groupstory::Gears> saveCases;   // which of the ledger's cases each of the newest saves holds
    void casesRead();std::vector<std::vector<mod::caseledger::Saved>> savedLists();void savedStart();                   // the cases of the save this game starts from, for the ledger's first question
    std::optional<mod::storyfinish::Session> finishSession;std::unique_ptr<mod::storyfinish::Host> finishHost;
    uint64_t finishAt=0;std::function<void()> finishSave;std::optional<mod::story::Account> finishAccount;
    int64_t finishOfferSeen=0;std::optional<int64_t> finishAnnounced;uint64_t finishSessionAt=0;std::set<std::string> finishLogged;std::optional<mod::storyfinish::Manifest> finishAwait;
    // A unit of an order marked delivered here as the game's own hand-in leaves its row (the packed word and the cargo's
    // two condition values, then the state; only while the row still says not delivered), and this game's copy of that
    // cargo lying in the world removed (never one on the porter). For a party's hand-ins (tickGroupOrders). Returns how
    // many cargo records were removed.
    unsigned deliverUnitHere(const mod::orders::Unit& u,uint32_t packed,float l0,float l1,bool removeCopies=true);
    // The game's own calls the world events apply with (roads.h, voidout.h, bts.h, enemies.h), and what the events
    // saw go down here and were told already (enemies.h Sync, CampSync; bts.h GazerSync).
    mod::roads::Api roadApi;bool roadTried=false;
    std::function<uint32_t(const mod::voidout::Crater&)> voidAdd;
    std::set<uint32_t> craterReceived;   // ids of the craters this mod queued for another player (group_voidouts, the lab's partner crater): they are not this porter's voidouts (voidoutlost_rules.h)
    mod::bts::GazerSync gazerSync;std::function<void(const mod::bts::Catcher&,float)> btHurt;
    // A hurt gazer's life shared (bts.h GazerHp; config group_gazer_health): heard from the `bosslife` events with the gazer bit, written to this
    // game's copies (mod_runtime_bts.cpp), and this game's drops said. A gazer the authority scheme follows is left to its hit path.
    mod::bts::GazerHp gazerHp;uint64_t gazerHpLogged=0,gazerHpSeen=0,gazerHpSeenGazer=0;std::map<uint64_t,float> gazerHpLabFull;   // lab only: the most life `gazerhp` saw per gazer, the reference when the option keeps no track of it   // seen: bosslife events read at all / with the gazer bit
    void gazerHpHear(const std::vector<mod::groupevents::Answer>& reads,const std::vector<mod::bts::Gazer>& gazers,uint64_t now);
    void gazerHpSay(const std::vector<mod::bts::Gazer>& gazers,uint64_t now,std::vector<mod::groupevents::Event>& out);
    void runGazerHp(const std::string& text);   // lab: `gazerhp read STAMP` (each nearby gazer: key, life, full, permille) and `gazerhp hurt PERCENT STAMP` (the nearest gazer with a body loses that share of its life)
    bool wbtOwns(uint64_t memberKey,uint64_t self) const;   // this game runs the gazer (the authority table says so)
    bool wbtTracks(uint64_t memberKey) const;   // the authority scheme follows this gazer (btworld.h key)
    std::function<void(uint64_t)> btDestroy;std::function<void(uint64_t,uint32_t)> btDestroyAs;std::function<void(uint8_t)> btCatcher;uint64_t btApplied=0;bool btTried=false;
    mod::enemies::Sync enemySync;std::function<void(uint64_t,uint8_t)> enemyDefeat;
    mod::enemies::CampSync campSync;std::function<void(const std::array<uint8_t,16>&)> campAlert;
    uint64_t enemyApplied=0;bool enemyTried=false;std::map<uint64_t,uint64_t> enemyRetry;
    // A dead MULE's corpse (corpse.h; config group_corpses, group_corpse_apply): what this game said of its corpses, what the others said, the
    // copies this game hid for them (only those are shown again), and the last act logged for each (a line on a change only).
    mod::corpse::Watch corpseWatch;mod::corpse::Table corpseTable;std::function<void(uint64_t,bool)> corpseHide;bool corpseTried=false;
    std::set<uint64_t> corpseHidden;std::map<uint64_t,uint32_t> corpseActed;uint64_t corpseSaid=0,corpseHeard=0,corpseActs=0;
    bool baggageGateTried=false;   // group_baggage_gate_apply: the detour on the game's can-move check (baggagegate.h), tried once
    uint64_t baggageNotedAt=0,baggageNotedChecks=0,baggageNotedRefused=0;bool baggageNotedHeld=false;   // the gate's counters said every 30 s when they moved, and at once when held changes (BAGGAGE checks ..)
    // Fights with visitors (fights.h): config host_fights, join_fights, over the broadcast client's fight channel. Five
    // looks a second at this game's catcher fight (gazers only while owning or visiting one).
    std::unique_ptr<mod::fights::Fights> fights;uint64_t fightsReadAt=0;bool fightsTold=false;std::vector<mod::bts::Catcher> fightCatchersSeen;   // the last look's, for the copies between looks
    // The catcher's skeleton in every game (catchercopy::poseKey, the enemy pose stream): by pose key, this game's catchers whose
    // pose it says, the asleep copies that show the owner's, and the one player each copy's pose is taken from. A BT-area
    // fight's and the story catcher's apart (each made again at its own look).
    struct CatcherPoses {std::map<uint64_t,uint64_t> mine,puppets,authority,actors;bool empty() const {return mine.empty()&&puppets.empty();}};   // actors: each copy's, to prove its entity (posehook::alive)
    CatcherPoses catcherPosesFights,catcherPosesStory;
    // Whether a pose entry for `key` from `from` is a catcher's from its owner (nullopt: not a catcher key here).
    std::optional<bool> catcherPoseFrom(uint64_t key,uint64_t from) const;
#ifdef MOD_FAKE_NETWORK
    mod::fights::Sandbox fakeBts;   // the fake world's catcher manager, gazers and porter (mod_test_bts_*)
#endif
    // While this game visits a fight (or still runs the copy it showed), its catcher fight is not its own.
    bool fightVisiting() const;
    void tickFights(uint64_t now);
    // The catcher notify feed (catchfeed.h): config `catch_feed`, capture only. The game's catcher notify and its fight
    // records become edges (spawn, defeat, annihilate, gone) every tick; jobs and the boss authority listen to them. The state
    // (the feed, its install, its counters) is CatchFeedState in runtime_catchfeed.h, read by mod_runtime_events.cpp alone.
    struct CatchFeedState;mod::FeatureState<CatchFeedState> catchFeedState;
    void tickCatchFeed(uint64_t now);
    void listenCatchEdges(std::function<void(const mod::catchfeed::Edge&)>);   // called on the game thread, in order
    void onCatchEdge(const mod::catchfeed::Edge&);
    void resetCatchConsumers();
    mod::jobs::CatchOutcome catchOutcomeOf(uint32_t id,uint64_t now) const;
    // Story bosses fought together (storyboss.h): config `group_bosses`, over the broadcast client's fight channel
    // (FightInfo::kind 110..114). Nearest player owns boss health, participants send cumulative damage events, owner
    // mirrors health back with rate and threshold; unsupported boss types are refused safely and logged.
    std::unique_ptr<mod::bossmirror::Glue> bossGlue;bool bossGlueTried=false;   // the shared boss copy, the real hits and the catcher finish (bossmirror_glue.h)
    mod::bossmirror::Glue* bossGlueGet();
    std::unique_ptr<mod::storyboss::StoryBoss> storyBoss;uint64_t storyBossReadAt=0;bool storyBossTold=false,storyBossUnitsDumped=false;
    std::vector<std::u16string> storyLines;   // story and group decisions, held until the notice API is ready
#ifdef MOD_FAKE_NETWORK
    mod::storyboss::Sandbox fakeBoss;
#endif
    void tickStoryBoss(uint64_t now);
    // --- Roads paved together in group play (roadshare.h): every 10 s, what the server told the game the others put into
    // its pavers, less what the game took and what the mod gave before, given into the pavers still without their road.
    mod::roadshare::Ledger roadLedger;bool roadLedgerRead=false;uint64_t groupRoadAt=0;size_t roadAskedNoted=size_t(-1);
    std::filesystem::path roadLedgerPath() const;
    void tickGroupRoads(uint64_t now);
    // --- Materials and repairs on shared structures in group play (groupsupply.h): with group_materials, every 2 s,
    // through the world events (groupCourier, kind supply). The answers are taken at every look (a load does not lose
    // the first full one); the game is read and changed only while it runs outside an event.
    mod::groupsupply::Supply supply;mod::groupsupply::Ledger supplyLedger;mod::groupsupply::Counters supplyCount;
    std::optional<mod::groupsupply::Api> supplyApi;bool supplyTried=false,supplyLedgerRead=false;uint64_t supplyAt=0,supplyPorter=0,supplySettled=0;
    std::vector<mod::groupevents::Answer> supplyReads;std::vector<std::u16string> supplyLines;
    mod::groupsupply::Sandbox fakeSupply;   // the fake world's structures (mod_test_supply_*)
    std::filesystem::path supplyLedgerPath() const;
    void tickGroupMaterials(uint64_t now);
    // --- Timefall wear kept in step in group play (groupwear.h): with group_wear, every 2 s through the world events
    // (groupCourier, kind wear): the durability of the structures near the porter is said, and where the server hands
    // another game's to follow, this copy is set to it (one write, game thread). Read only outside an event.
#ifdef MOD_FAKE_NETWORK
    mod::groupwear::Wear wear{3000};   // the fake world: said again every 3 s (the tests do not wait 20)
#else
    mod::groupwear::Wear wear;
#endif
    mod::groupwear::Counters wearCount;std::optional<mod::groupwear::Api> wearApi;bool wearTried=false;uint64_t wearAt=0,wearPorter=0,wearSettled=0;
    std::vector<mod::groupevents::Answer> wearReads;
    void tickGroupWear(uint64_t now);
    // --- Footpaths walked together in group play (groupfootpaths.h): the server read on a thread of its own; when other
    // players walked new paths, the road manager's own ask-again byte is set while it is idle (at most once a minute), so
    // the game asks for the walks near its porter now instead of at its next arrival somewhere.
    std::unique_ptr<mod::groupfootpaths::Poller> footpathPoller;mod::groupfootpaths::Refresh footpathRefresh;
    bool footpathCodeChecked=false,footpathCodeGood=false;uint64_t footpathAt=0,footpathAsked=0;std::string footpathRefusal;
    void tickGroupFootpaths(uint64_t now);
    // --- MULEs down and camps alarmed in group play (groupevents.h): with group_enemies, the same detection as the
    // partner's (enemies.h Sync, CampSync), told to `…/coop/events` and read from it; the others' applied with the
    // game's own defeat and alert. After a load, once it has settled, every MULE down here is told once.
    // Structure levels (group play): a rise in this game is said under the hash of the structure's online id; another
    // player's rise raises the same structure here with the game's own routine (roads.h raise). A structure first seen
    // at some level is not said (it may come from the server so); what was raised for another player is not said back.
    std::map<int64_t,uint32_t> levelSeen;bool levelPrimed=false;uint64_t levelAt=0;   // each structure's level as last seen or raised here
    void levelsStep(const std::vector<mod::groupevents::Answer>& reads,uint64_t now,std::vector<mod::groupevents::Event>& out);
    std::unique_ptr<mod::groupevents::Courier> enemyCourier;uint64_t groupEnemyAt=0,groupEnemyPorter=0,groupEnemySettled=0;bool groupEnemyTell=false;
    // Timefall shared in group play (groupweather.h): where this porter's own map says rain, it is said for his cell;
    // where others said rain, the game's own rain influence is placed here (never clear; never during an event).
    mod::groupweather::Rain groupRain;std::optional<mod::weather::Api> rainApi;bool rainTried=false;uint64_t rainCheckAt=0,rainNotedAt=0;unsigned rainSaid=0,rainPlaced=0;
    void rainStep(const std::vector<mod::groupevents::Answer>& reads,uint64_t now,std::vector<mod::groupevents::Event>& out);
    // Lab (research for boss replays played together): `replay ID` asks the game's mission start for that mission
    // (0x33b80a0(S = *(image+0x7c0aff8), id, 0, ranking 0); the 17 boss-replay ids, 0x33cb020), and the state is logged
    // when it changes: fact 12 "a boss replay runs" (0x33acd40(S, 12)), the game-state bits 13 GameOver, 15 BossBattle,
    // 16 AfterBeatBoss (*(image+0x7bf6e88)+8), and the private room (the game-flow manager's +0x58 bit 25).
    bool replayWatch=false;uint64_t replayCheckAt=0;int replayNoted=-1;int replayUsable=-1;bool replayRunning=false;
    bool replayCallsUsable();
    // Fact 12 now (game thread): 1 a boss replay runs, 0 not, -1 unknown.
    int replayFact();
    // The game-flow manager GF = *(image+0x7c0d6c0): +0x58 bit 25 while the porter is in his private room; +0x80 the
    // room's blackboard code and +0x8c its flag, which the room's script reads (GetPrivateRoomBlackBoardFromCpp 0x33c9fe0,
    // only in the room) to start the Boss Battle replay; the private-room logic writes both after the menu (0x27677f4).
    uint64_t gameFlow();
    int inPrivateRoom();
    // The code to the blackboard, only in the private room. With `flag`, first the call the game makes there:
    // 0x273fe10(object, 0x1a, 1, 0); the object is taken to be the porter's entity (inferred: the game passes the
    // logic's +0x30; the replay log's Blackboard record names it).
    bool writeReplayCode(int32_t code,bool flag,bool trace=false);
    mod::roomexit::Context roomExitContext(bool gameContext);
    // roomexit's landing (roomexit.h): armed by an accepted exit, it puts the porter at the destination once the game's
    // own conditions hold, as the game's callers of the exit event do, and reports where he ended.
    mod::roomexit::Landing roomLanding;
    void requestRoomExit(bool gameContext,const mod::roomexit::Request& r);
    void tickRoomExit(uint64_t now);
    // Lab: into the private room (enter) or out, with the game's own request 0x3411950(GF, hash, -1, facility): hash
    // 0x3a1bb216 enters (the room mode is not active), at the facility 0x2c57cf0(*(image+0x7bf4960), handle, 0) with the
    // handle *(*(image+0x7be7980)+0xfeb4) (0: none), as the game's direct path does (0x2839640); 0x303767f9 leaves.
    bool requestPrivateRoom(bool enter);
    // Lab (`replaylog 1`): every record of the replay hooks (replayhooks.h) in the log.
    bool replayLog=false;
    void drainReplayHooks();
    uint64_t bossStateAt=0,bossStateSampled=0;
    std::string bossStateJson="null";
    mod::bossstate::Gate bossStateGate(bool gameContext);
    void sampleBossState(uint64_t now,bool gameContext);
    void tickBossState(uint64_t now,bool gameContext);
    // unitcensus (unitcensus.h): read only, lab-gated, any settled world (open world, replay, private room).
    void runUnitCensus(const mod::unitcensus::Command& command,bool gameContext);
    void runBossState(const mod::bossstate::Command& command,bool gameContext);
    // `godmode on|off|state` (lab) and config lab_godmode (godmode.h): the porter kept alive for lab showcases with the
    // game's own no-damage flags and god mode, held every game-thread tick; off at a world change.
    mod::godmode::Holder godmode;std::optional<mod::godmode::Api> godApi;bool godTried=false,godAutoSet=false;
    std::string godmodeJson="null";uint64_t godJsonAt=0;
    bool godReady();
    mod::godmode::Gate godGate(bool gameContext);
    void runGodmode(mod::godmode::Verb v,bool gameContext);
    void tickGodmode(uint64_t now,bool gameContext);
    // Steam achievements and stats (achievements.h, docs/reference/features/achievements.md): they reach Steam as in the unmodded game,
    // and are held back only while a test tool is in use and for the session after a spawn, a lab command or god mode. Config
    // `achievement_guard` (on by default). achCommands counts the lab lines taken, achPlaced the groups the spawn paths accepted.
    mod::achievements::Guard achGuard;std::unique_ptr<mod::achievements::Hook> achHook;std::unique_ptr<mod::eosach::Hook> achEos;std::unique_ptr<mod::xblach::Hook> achXbl;mod::achievements::Inputs achSeen;bool achSteamOnly=false;   // told once: another store's copy has no Steam stats to guard
    uint64_t achCommands=0,achPlaced=0,achStatusAt=0;
    void tickAchievements(uint64_t now);
    std::string achievementsJson() const;
    // Ordinary BTs in the open world (btareas.h, lab commands in puppet.cargo).
    mod::btareas::Holder btAreas;std::optional<mod::btareas::Api> btAreasApi;bool btAreasTried=false;
    mod::btareas::Api& btAreasAdapter();
    mod::btareas::Gate btAreasGate(bool gameContext);
    void runBtAreas(const mod::btareas::Command& c,bool gameContext);
    void tickBtAreas(uint64_t now,bool gameContext);
    // A7 gazer observation (gazerhook.h, lab `gazerwatch`): game-thread drain of the death-edge ring and the world
    // marker (a load makes another gazer manager). The detour is opt-in and writes no game object.
    void tickGazerWatch(uint64_t now);
    // Lab (`bosslife 1`): read-only, every 2 s while a boss replay runs: the porter's destructibility (entity+0xc0: the
    // floats +0x5c, +0x68 (damage, as Entity_ExportedSetHealth 0x2361d10 -> 0x23ec3f0 writes it), +0x6c, and the
    // resource's +0x24 (full life)), the catchers' lives, and the actor manager's units (their vtables and actor counts)
    // when they change: where a human boss's life is, before anything is written to it.
    bool bossLifeSurvey=false;uint64_t bossLifeAt=0;std::string bossUnitsNoted;
    void tickBossLifeSurvey(uint64_t now);
    void tickReplayWatch(uint64_t now);
    // Boss Battle replays together (groupreplay.h; `group_replays`, with group_enemies): its own copy of the events' reads
    // (groupCourier), taken in the private room too (group_enemies drops its reads there: the porter's double is busy).
    std::unique_ptr<mod::groupreplay::Group> groupReplay;bool replayHooksTried=false;uint64_t replayStepAt=0;std::vector<std::u16string> replayLines;
    void replayStep(const std::vector<mod::groupevents::Answer>& reads,uint64_t now,std::vector<mod::groupevents::Event>& out);
    void tickGroupReplays(uint64_t now);
    // The server's world events (`…/coop/events`): one courier for every group feature that says or reads them (the
    // enemies, levels and timefall with group_enemies; orders with group_orders; boss replays with group_replays); each
    // takes its own copy of the reads.
    std::vector<mod::groupevents::Answer> enemyReads,orderReads,replayReads,voidReads,zipReads;
    mod::groupevents::Courier* groupCourier();
    // --- Orders taken together in group play (grouporders.h): with group_orders, a standard order taken at a terminal
    // is said with a party number and where the porter stands; a game whose porter stands there within two minutes takes
    // it on too with the game's own start request (orders.h); the party's hand-ins, success and the leader's give-up
    // reach its other games through the same requests and rows as the partner's (tickOrders). Never writes the save.
    std::optional<mod::grouporders::Together> together;uint64_t groupOrderAt=0,groupOrderPorter=0;bool groupOrderOffTold=false;
    std::vector<std::u16string> orderLines;
    void tickGroupOrders(uint64_t now);
    mod::storycases::Share storyCases;uint64_t storyCasesAt=0,storyCasesPorter=0;bool storyCasesOn=true;
    mod::ordernames::Reader orderNames;   // number, category and name of this game's story orders (mod/ordernames.h)
    mod::storycases::Policy storyPolicy;std::future<mod::strand::Fetched> storyPolicyRead;uint64_t storyPolicyNext=0;
    void tickStoryCases(uint64_t now);
    // The group story state (../world/storystate.h, docs/design/group-story-state.md): built at the end of each story look
    // (1 Hz, game thread) and published whole under storyViewLock; any thread takes the last one (storyStateDocument), and
    // its ages and countdowns are those of the read. A replay (puppet.storyview "replay FILE") is shown instead until "live".
    // The snapshot and the replay's frames (StorySnapshot, StoryReplayState) are in runtime_storystate.h, read by
    // mod_runtime_storystate.cpp and mod_runtime_events.cpp alone; storyReplays is taken under storyViewLock only.
    struct StorySnapshot;struct StoryReplayState;
    std::mutex storyViewLock;std::shared_ptr<const StorySnapshot> storyView;std::string storyViewKey;uint64_t storyViewRevision=0;
    mod::FeatureState<StoryReplayState> storyReplays;std::filesystem::path storyViewCommand;
    void publishStoryState(const mod::storycases::View&,const mod::storycases::Settings&,uint64_t now);
    json::Value storyStateDocument();
    void tickStoryView();   // the lab verbs of puppet.storyview: print, replay FILE, live
    // Persistent group craters, independently opt-in; reads survive loading/private-room gates.
    mod::groupvoidouts::Group groupVoids;std::vector<std::u16string> voidLines;
    std::function<uint32_t()> groupVoidArea;uint64_t groupVoidAt=0;bool groupVoidTried=false;
    void tickGroupVoidouts(uint64_t now);
    // Cleared areas (groupcleared.h): the sphere a won catcher fight leaves in the list, said to the server and written into the other games.
    mod::groupcleared::Group groupCleared;std::vector<mod::groupevents::Answer> clearedReads;
    std::function<uint32_t()> clearedArea;std::function<uint64_t(uint64_t,int32_t)> clearedGrow;uint64_t groupClearedAt=0,clearedRefusedAt=0;bool clearedTried=false;
    void tickGroupCleared(uint64_t now);
    bool clearedOn() const {return config.groupCleared&&config.groupEnemies&&config.storyShared;}
    // --- Deliveries made together in group play (together.h): with group_together, a standard order this porter completes
    // with other players near (shown here within 30 m in the last minute) is said to the server with who they were; the
    // server credits those its relay places near, with likes; every game reads its own credits and tells each once.
    mod::together::Watch deliveryWatch;std::unique_ptr<mod::together::Courier> deliveryCourier;mod::together::Told deliveryTold;
    std::vector<std::u16string> deliveryLines;
    uint64_t deliveryAt=0,deliveryPorter=0,deliverySaid=0,deliveryCredited=0,deliveryHeard=0;bool deliveryOffTold=false;
#ifdef MOD_FAKE_NETWORK
    std::vector<mod::orders::Order> fakeOrders;std::vector<mod::orders::Unit> fakeUnits;std::map<uint64_t,mod::together::Facts> fakeFacts;   // mod_test_set_order
#endif
    void tickGroupTogether(uint64_t now);
    void tickGroupEnemies(uint64_t now);
    void tickCorpses(const std::vector<mod::enemies::Mule>& mules,uint64_t now);
#ifdef MOD_FAKE_NETWORK
    mod::worldmules::Herd fakeHerd;   // the fake world's MULEs (mod_test_mule_*)
#endif
    // Lab only (mule_goal.h): the repeated forced destination of "mulegoto", and the watch of the goal after it.
    struct MuleGoto { bool active=false,first=true; uint64_t key=0,until=0,watchUntil=0,logAt=0,writes=0,refusals=0; mod::mulegoal::Chain chain; mod::mulegoal::Vec3 destination{}; std::string stopped; } muleGoto;
    void tickMuleGoto(uint64_t now);
    mod::puppet::ActionCache actionCache;uint64_t animatorVtable=0;
    std::filesystem::path padCommand;bool padRunning=false,posePublished=false,poseLogged=false;
    // pad.script: a stamp-guarded script (pad.h) that replaces any running one; consumed when read.
    void tickPad();
    void tickPadUntil();
    mod::pad::Judge padJudge;
    // ui.h: which screen the game shows, read-only. A line per change while scripted input is on (virtual_pad) or after
    // `puppet.ui on`; `puppet.ui state` writes the line now, `puppet.ui dump` the candidate memory for the highlighted
    // entry. A running script's waitui step is answered here.
    std::filesystem::path uiCommand;mod::ui::Watch uiWatch;bool uiOn=false;
    mod::cutscene::Watch cutsceneWatch;
    mod::cutscene::Vote cutvote;mod::cutscene::Policy cutvotePolicy;mod::cutscene::Identify cutvoteIdentity{mod::cutscene::Identify::SettleMs};
    mod::cutscene::Trigger cutvoteTrigger;mod::cutscene::Scene cutvoteScene;mod::cutscene::Step cutvoteStep;
    mod::cutscene::GroupView cutvoteGroup;
    uint64_t cutvoteOrdersAt=0;bool cutvoteLab=false,cutvoteBypass=false,cutvoteWarned=false;
    bool cutvoteHudUp=false;uint64_t cutvoteHudAt=0;
    std::string cutvoteHud;mod::cutscene::Rule cutvoteRule=mod::cutscene::Rule::Each;
    void tickCutvote(uint64_t now,bool intercept=false);
    // cutstate.h: who is in which cutscene, read from this game's sequence behind the player's entity. cutStateWhy: why it is off ("" on).
    mod::cutstate::Tracker cutTrack;std::string cutStateWhy;bool cutStateTried=false;uint64_t cutStateLogAt=0,cutStateTold=0;uint32_t cutStateNo=0;double cutStateRootSeen=0;
    // ordertimers.h: the mission event timers kept in step. timerHeard: every timer another player said, by (party, key), with when it was heard;
    // timerSaid: the last thing said per key; timerTold: the keys the player was told about (one line each).
    struct TimerHeard {mod::ordertimers::Heard heard;uint64_t at=0;};
    std::vector<mod::groupevents::Answer> timerReads;std::map<std::pair<int64_t,int64_t>,TimerHeard> timerHeard;std::set<int64_t> timerTold;int64_t timerYou=0;
    mod::ordertimers::Limiter timerLimiter;std::string timerWhy;bool timerTried=false,timerOn=false,timerOffTold=false,timerCensus=false,timerCensusShared=false;int32_t timerCensusCount=-1;uint64_t timerAt=0,timerLogAt=0,timerSets=0,timerHolds=0;
    void tickTimers(uint64_t now);
    // cutfollow.h: a story cutscene one player starts is started in the others' games. cfReads: the courier's answers; cfWhy: why it is off.
    std::vector<mod::groupevents::Answer> cfReads;mod::cutfollow::Watch cfWatch;mod::cutfollow::Planner cfPlanner;mod::cutfollow::Follower cfFollower;
    std::unique_ptr<mod::cutfollow::Reader> cfReader;std::optional<mod::cutfollow::Api> cfApi;std::string cfWhy;bool cfTried=false,cfOn=false;
    uint64_t cfAt=0,cfAreaAt=0,cfFollowed=0,cfPlanned=0,cfWorld=0;int cfArea=-1,cfNoTransition=-1;int64_t cfYou=0;
    // The script starts of followed scenes (cutfollow.h scriptStart): the leader reads its transition integer, the follower does
    // what the scene's script does before the play fact. cfScriptStart: true when the row is one (the in-game notify follows).
    std::optional<mod::storyfacts::Api> cfIntApi;std::string cfIntWhy;bool cfIntTried=false;uint64_t cfTransitionsSet=0,cfScriptStarts=0;
    bool cfScriptStart(const mod::cutfollow::Act&);
    // cutwatch.h, movefade.h: how the others' cutscenes are watched (the server's rule, this player's room guard) and the game's own fade over a move.
    mod::cutwatch::Policy cwPolicy;mod::cutwatch::Tracker cwTracker;mod::cutwatch::Mode cwMode=mod::cutwatch::Mode::Near;mod::movefade::Cover cwCover;
    std::optional<mod::movefade::Ops> cwFade;std::string cwFadeWhy;bool cwFadeTried=false,cwGuardTold=false;uint64_t cwToldAt=0;
    void tickMoveFade(uint64_t now);
    // The fade's state is logged as it changes while a cover runs and for 2 s after (MOVEFADE state N): the live check reads the cycle from it.
    // cwHoldUntil (lab only, `cutwatch fade hold SECONDS`): the player view reads as down until then, to see the cover wait and then end.
    uint64_t cwHoldUntil=0,cwSeenUntil=0;int cwState=-2;
    mod::movefade::Ops fadeOps(uint64_t now);
    // cutmove.h: the safety net of the move. cwMoveRow: the row Sam was moved for (-1 none); cwMoveArea: the area he was moved in; cwBeforeRot: his
    // rotation before it (the undo puts it back); cwGround: the game's player teleport with ground placement (mode 2), made once.
    mod::cutmove::Move cwMove;int cwMoveRow=-1,cwMoveArea=-1;std::array<float,9> cwBeforeRot{};std::function<void(uint64_t,const mod::puppet::Transform&)> cwGround;bool cwGroundTried=false;
    bool moveSam(const std::array<double,3>& to,const std::array<float,9>& rotation,bool ground,const char* why,uint64_t now);   // false: not moved (logged)
    void tickMoveNet(uint64_t now,const mod::join::Porter& porter,bool down,int area);
    bool coverMove(const char* why,uint64_t now);   // the game's fade over a move of this game's Sam: true when the screen was covered
    std::string watchStatus(uint64_t now);          // the lab's `cutwatch` answer
    void tickCutFollow(uint64_t now);
    // missionsteps.h: the mission graph's steps said to the server (record only). stepReads: the courier's answers.
    std::vector<mod::groupevents::Answer> stepReads;mod::missionsteps::Stream stepStream;std::unique_ptr<mod::missionsteps::Reader> stepReader;
    std::string stepWhy;bool stepTried=false,stepOn=false;uint64_t stepAt=0,stepSaid=0,stepRuns=0,stepHeard=0,stepLogAt=0;
    void tickSteps(uint64_t now);
    // missionstart.h: the lab's read-only mission start probe. Its detours push bounded MSTART lines; the game thread
    // drains them and logs the counters. mspTried/mspOn: the one install attempt; mspCounts: the counters last logged.
    bool mspTried=false,mspOn=false;std::string mspWhy;uint64_t mspCountersAt=0,mspCounts=0;
    void tickMissionStartProbe(uint64_t now);
    // storyfacts.h: the story fact mirror. sfReads: the courier's answers.
    std::vector<mod::groupevents::Answer> sfReads;mod::storyfacts::Mirror sfMirror;std::optional<mod::storyfacts::Api> sfApi;std::unique_ptr<mod::storyfacts::Resolver> sfResolver;
    std::string sfWhy;bool sfTried=false,sfOn=false,sfWasIn=false;uint64_t sfAt=0,sfResolveAt=0,sfHeard=0; int sfResolvedTold=-1;uint64_t sfResolvedLogAt=0;
    void tickStoryFacts(uint64_t now);
    // The small story features (mod_runtime_storysmall.cpp): ssReads are the courier's answers.
    std::vector<mod::groupevents::Answer> ssReads;int64_t ssYou=0;uint64_t ssAt=0,ssSaidAt=0,smAt=0,smSaidAt=0;int smSaid=-1;bool ssWasIn=false,ssSplashTried=false,ssSplashReported=false,ssLoadChecked=false;
    mod::ordergate::Claims ogClaims;mod::ordergate::Holder ogHolder;mod::ordergate::Retry ogRetry;bool storyLeadOne=false;int ogLeadSeen=-1;mod::ordergate::Wide ogWide;uint64_t ogWorld=0;double ogDoneSeen=0;bool ogWideWasOn=false,ogTried=false,ogOn=false;std::string ogWhy;
    mod::orderhide::Follow ohFollow;std::function<void(uint64_t,bool)> ohSet;bool ohTried=false,ohOn=false;std::string ohWhy;
    mod::settingsmatch::Book smBook;mod::subrelay::Book srBook;bool srTried=false,srOn=false;
    std::optional<mod::titleflow::Spec> ssLoadSpec;mod::AutoContinue autoLoadPace;
    mod::titleflow::Coordinator tfCoord;mod::titleflow::NewGameLaunchAdapter tfNewGameAdapter;bool tfInit=false,tfGateTried=false,tfOnTitle=false;std::string tfWhy;
    void tickStorySmall(uint64_t now);
    bool sharedStoryNow(uint64_t now);   // this game plays the group's one shared story (storymode.h): the launcher says so (story_shared) and the server shares story orders
    int ohSharedSeen=-1;void runStorySmallLab(const std::string& text,bool gameContext);
    void cutStateTick(uint64_t now);
    bool cutvoteRequest();void cutvoteCast();
    std::string cutvoteState() const;
    void sampleCutscene(mod::cutscene::Callback source);
    void tickUi();
    std::filesystem::path handinCommand;mod::handin::Lab handinLab;bool handinArmed=false;
    void tickHandin();
    // Shot sync (shotsync.h, shotrules.h): ShotsState in runtime_shots.h, held in shotsState and read by mod_runtime_shots.cpp and
    // mod_runtime_warshells.cpp (the throw channel and its war shell producer).
    struct ShotsState;mod::FeatureState<ShotsState> shotsState;
    void tickShots(uint64_t now);
    void tickWarShells(uint64_t now);   // war shells (warshell.h): opt-in launcher-fire observation, queues the authority's shells into the throw channel
    void tickThrowsSend(uint64_t now);   // player throwables (throwsend.h): opt-in observation of the native DSThrowable ejector, queues this game's own Sam's throws
    void tickThrows(uint64_t now);   // thrown items on the shot channel (throwrules.h): sends the queued samples in turn with the shots, ages the throws heard
    void warShellEffects(mod::throwprops::Api& api);   // war_shells_draw: the shell's own effects on the carriers (warshell.h "The receiver")
    void warTestStep(uint64_t now);                    // the lab's test war shell (`warshelltest`), received as another player's
    // Hostile vehicle tackle (vehicletackle.h, F4): VehicleTackleState in runtime_vehicletackle.h, read by mod_runtime_vehicletackle.cpp alone.
    struct VehicleTackleState;mod::FeatureState<VehicleTackleState> vehicleTackleState;
    void tickVehicleTackle(uint64_t now);
    void vehicleTackleUntrack(uint64_t player);
    void vehicleTackleReset(const char* why);
    std::string vehicleTackleStatusJson() const;
    // story_early_finish (earlyfinish.h). The gate asks inside the game's update: earlyLock is held briefly and never with I/O.
    std::mutex earlyLock;mod::earlyfinish::Finish earlyFinish{uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count())};mod::jobrunner::Caption earlyCaption;
    std::map<uint64_t,bool> earlyGoals;   // an order's destination as last read: one place (true) or several
    void tickEarlyFinish(uint64_t now);
    // story_dialogs (storydialog.h): the decision dialogs, from the game's own common dialogue; game thread only.
    mod::joinerask::Asker joinerAsker;bool joinerRestoreDown=false;   // the joiner's question (joinerask.h) rides the story dialogs; the restore key's last state
    mod::storydialog::Dialogs storyDialogs;std::unique_ptr<mod::storydialog::Port> storyDialogPort;bool storyDialogsRefused=false;uint64_t storyDialogsRetry=0;
    void driveStoryDialogs(const std::vector<mod::storydialog::Want>&,uint64_t now);
    void shutdownStoryDialogs();
    void lookEarlyFinish(const mod::storycases::View&,const mod::storycases::Settings&,uint64_t now);
    // One line per change, so an outside driver can wait for gameplay by reading the log.
    void notePose();
    Cache cache;std::unique_ptr<ds::StateProvider> provider;
    bool failed=false;std::string failure;uint64_t startedAt=0;
#ifdef _WIN32
    HANDLE presenceLog=INVALID_HANDLE_VALUE;bool wsa=false;
#else
    int presenceLog=-1;
#endif
    // Sound and voice from other bodies (soundsync.h, soundrules.h): SoundState in runtime_sound.h, held in soundState and read by mod_runtime_sound.cpp alone.
    struct SoundState;mod::FeatureState<SoundState> soundState;
    void tickSound(uint64_t now);
    std::string soundStatusJson() const;
    // The mod log (modlog.h): written at once, never flushed per line. note() never throws: a line a failed write lost
    // (a full disk, a scanner holding the file) is counted and the first loss is said in the diagnostic log; the count is
    // in the status document (`log_dropped`).
    mod::modlog::File log;uint64_t logDropped() const {return log.dropped();}
    void logWrite(const char* s,size_t n);
#ifdef MOD_FAKE_NETWORK
    void breakLogForTest();
#endif
    // The shared command path (commands.h): a command for one of the mod's command files comes from the debug menu's
    // inbox first, else from the file a test driver wrote; the handler parses both the same way. what: the
    // handler's name, given where a file that cannot be removed must stop the mod (it would be read again every tick).
    mod::commands::Inbox commandInbox;
    bool commandWaiting(const std::filesystem::path& file);
    std::string peekCommand(const std::filesystem::path& file);
    std::string takeCommand(const std::filesystem::path& file,const char* what=nullptr);
#ifndef COOP_RELEASE
    // ---- The reloadable feature module (hotload_host.h, docs/design/hot-reload.md): lab builds with puppet_probe ------
    // puppet.cargo `reload [NAME]` loads the feature module (modfeat.dll, or NAME, from the mod folder) into the running
    // game, or replaces the one loaded; `featunload` takes it out, `featstatus` reports. Every other puppet.cargo line is
    // offered to the loaded module first (its verbs: `feat ...`, modfeat.cpp). The host is made on the first of these
    // three verbs: a game that never asks runs exactly as before. Host, patch table and hand-over live as long as the
    // process; the module is never unloaded at shutdown (the game may run what it patched until the process ends).
    std::unique_ptr<mod::hotload::Loader> featLoader;std::unique_ptr<mod::hotload::Memory> featMemory;
    std::unique_ptr<mod::hotload::Host> featHost;
    // true: the line was the loader's or the module's (the caller then lets no other handler see it).
    bool featOffer(const std::string& line);
#endif
    void note(const char* s);
    void loop();
    void init(const std::filesystem::path& path);
    void openPresenceLog(const std::filesystem::path& path);
    bool writePresence(const std::string& line);
    std::unique_ptr<mod::discovery::Sampler> openSampler();
    // The body of mod_tick, shared with the self-tick thread. Takes only the runtime mutex (never the lifecycle lock).
    // Own-body experiment: "create <stamp>" asks the engine for a second Sam from the double's resource, 3 m to the
    // porter's right; "remove <stamp>" removes what it produced. One command per file write; the probe logs the rest.
    void tickBody();
    // This porter's visible gear on the other players' bodies (never on the game's resident double); puppet.gear
    // "weapon ..." moves their weapon. The copies are hidden whenever the body is.
    void tickGear(const mod::puppet::Anchor& anchor,uint64_t now);
    void tickBodies(uint64_t now);
    // The player's own look across a start from another player's save (ownlook.h; config keep_own_look): remembered, and put back once.
    void tickOwnLook(uint64_t now);
    void tickOwnWear(uint64_t now);   // ownwear.h: the porter's own variant and worn gear, a diagnostic for a Sam found without suit and backpack
    mod::ownwear::Watch ownWear;uint64_t ownWearAt=0,ownWearGearAt=0;mod::ownwear::Sample ownWearGear;
    std::unique_ptr<mod::ownlook::Keeper> ownLook;bool ownLookTried=false;mod::ownlook::Counters ownLookTold;
    bool tickOnce(std::string& err,bool gameContext=false);
    // One feature's part of a tick (a row of the tick's table, or FEATURE, in mod_runtime_tick.cpp), contained: an
    // exception stops that feature for the session, said once in the log and on the status screen (unavailable); the
    // other features and the link go on.
    // `call` is the call's text ("tickCargo(now)") or a block's name; the feature's name is the text before "(".
    std::vector<std::string> stoppedFeatures;
#ifdef MOD_FAKE_NETWORK
    std::string faultFeature;   // mod_test_fault_feature: this feature throws on its next tick
#endif
    static std::string featureName(const char* call);
    bool featureStopped(const char* call) const;
    void stopFeature(const char* call,const char* what);
    template<class F> void runFeature(const char* call,F&& f){
        if(!stoppedFeatures.empty()&&featureStopped(call))return;
        // The call is a stage of the tick profiler of its own (named by the text before "("); its block goes on after it.
        struct Stage {mod::tickstages::Clock& c;const char* outer;~Stage(){c.end(outer,mod::nowUs());}} timed{stages,stages.begin(call,mod::nowUs())};
#ifndef MOD_MUTANT_FEATURE_UNCONTAINED
        try{
#endif
#ifdef MOD_FAKE_NETWORK
            if(!faultFeature.empty()&&featureName(call)==faultFeature){faultFeature.clear();throw std::runtime_error("test fault");}
#endif
            f();
#ifndef MOD_MUTANT_FEATURE_UNCONTAINED
        }catch(const std::exception& e){stopFeature(call,e.what());}catch(...){stopFeature(call,"unknown exception");}
#endif
    }
    // Stand-in for a game-thread hook: fixed 20 Hz, a stall costs ticks, it never replays them.
    void tickLoop();
    ~Runtime();
};
extern Runtime* runtime;

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
