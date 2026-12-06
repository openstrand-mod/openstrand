#pragma once
#define NOMINMAX
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <psapi.h>
#include <bcrypt.h>
// Windows legacy memory-model macro conflicts with the player-nearness API.
#undef near
#else
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <sys/syscall.h>
#include <random>
using SOCKET=int;
constexpr int INVALID_SOCKET=-1;
#define closesocket close
#endif
#include "mod.h"
#include "config.h"
#include "fast_timers.h"
#include "board.h"
#include "discovery.h"
#include "cutscene.h"
#include "cutscene_game.h"
#include "handin_gate.h"
#include "earlyfinish.h"
#include "storydialog.h"
#include "storydialog_native.h"
#include "providers.h"
#include "timing.h"
#include "identity.h"
#include "pose.h"
#include "game_thread.h"
#include "vehiclebody.h"
#include "join.h"
#include "puppet.h"
#include "double.h"
#include "controls.h"
#include "wheels.h"
#include "carts.h"
#include "body.h"
#include "vehicle.h"
#include "ride.h"
#include "cargo_stack.h"
#include "likes.h"
#include "signals.h"
#include "online.h"
#include "vitals.h"
#include "bts.h"
#include "btprobe.h"
#include "worldlab.h"
#include "promptlab.h"
#include "uiprobe.h"
#include "roads.h"
#include "carry_place.h"
#include "passenger.h"
#include "voidout.h"
#include "groupvoidouts.h"
#include "enemies.h"
#include "enemyhit.h"
#include "muleengage.h"
#include "mulehit.h"
#include "worldmules.h"
#include "btworld.h"
#include <set>
#include "enemy_poses.h"
#include "groundz.h"
#include "mule_goal.h"
#include "multitarget.h"
#include "writewatch.h"
#include "orders.h"
#include "ordernames.h"
#include "orderload.h"
#include "story.h"
#include "guard_win.h"
#include "link.h"
#include "bugmark.h"
#include "../common/diag_log.h"
#include "nametag.h"
#include "notice.h"
#include "help.h"
#include "dialog.h"
#include "debugmenu.h"
#include "spawners.h"
#include "patrolpath.h"
#include "bodypool.h"
#include "roomexit.h"
#include "commands.h"
#include "serverinfo.h"
#include "playerstats.h"
#include "travel.h"
#include "spectate.h"
#include "chat.h"
#include "colours.h"
#include "quickchat.h"
#include "mapicons.h"
#include "groupmarkers.h"
#include "hudmarkers.h"
#include "casemarkers.h"
#include "bodylod.h"
#include "grouppings.h"
#include "groupsignals.h"
#include "rescue.h"
#include "gestures.h"
#include "groupscan.h"
#include "together.h"
#include "roster.h"
#include "hudtext.h"
#include "storypanel.h"
#include "carryplayer.h"
#include "reptrace.h"
#include "repguard.h"
#include "serverworld.h"
#include "livebuild.h"
#include "groupsigns.h"
#include "ziplines.h"
#include "zipline_levels.h"
#ifdef MOD_FAKE_NETWORK
#include "ziplines_fixture.h"
#endif
#include "casecourier.h"
#include "handover.h"
#include "handprompt.h"
#include "parked.h"
#include "vehicleload.h"
#include "othervehicles.h"
#include "groupevents.h"
#include "groupmules.h"
#include "groupsupply.h"
#include "groupwear.h"
#include "grouporders.h"
#include "storycases.h"
#include "../world/storystate.h"
#include "roadshare.h"
#include "groupfootpaths.h"
#include "freebuild.h"
#include "strand_notices.h"
#include "lostcargo.h"
#include "received.h"
#include "offer_strand.h"
#include "weather.h"
#include "groupweather.h"
#include "groupreplay.h"
#include "replayhooks.h"
#include "modlog.h"
#include "environment.h"
#include "auto_continue.h"
#include "pad.h"
#include "ui.h"
#include "storyfinish.h"
#include "cargo.h"
#include "worldgen.h"
#include "mulecargo.h"
#include "modstatus.h"
#include "marker.h"
#include "carry_visual.h"
#include "gear.h"
#include "outfit.h"
#include "structures.h"
#include "others.h"
#include "death_pose.h"
#include "photo_mode.h"
#include "crowd.h"
#include "fights.h"
#include "storyboss.h"
#include "bossstate.h"
#include "unitcensus.h"
#include "godmode.h"
#include "muleat.h"
#include "weaponslots.h"
#include "mulepool.h"
#include "btareas.h"
#include "arenakinds.h"
#include "arenaload.h"
#include "humanload.h"
#include "bossapi.h"
#include "whaleclamp.h"
#include "moverclamp.h"
#include "spawnreg.h"
#include "spawnfront.h"
#include "bossfront.h"
#include "bossplace.h"
#include "mstate.h"
#include "tarstructs.h"
#include "labreads.h"
#include "hotload_host.h"
#include "trapsteer.h"
#include "authority.h"
#include "enemyanim.h"
#include "animmsg.h"
#include "enemypose.h"
#include "posehook.h"
#include "wrapguard.h"
#include "lpredirect.h"
#include "perception_hooks.h"
#include "bosstrap.h"
#include "multiboss.h"
#include "arenaplan.h"
#include "route.h"
#include "jobrunner.h"
#include "jobclient.h"
#include "jobboard.h"
#include "jobeditor.h"
#include "../world/json.h"
#include "testmode.h"
#include "../core/relay.h"
#ifdef MOD_FAKE_NETWORK
#include "fake_memory.h"
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <iomanip>
#include <cstring>
#include <ctime>
#include <deque>
#include <optional>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <cctype>
#include <chrono>
#include <mutex>
#include <random>
#include <sstream>
#include <future>
#include <thread>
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

// Every CARGO event type has one meaning: two features on one type swallow each other's events (cart cases once took
// the voidout's 17; the bt regression caught it).
namespace wiretypes {
constexpr uint8_t all[]={2,3,4,5,mod::carry::WireType,mod::gear::GearWireType,mod::outfit::WireType,mod::likes::WireType,mod::nametag::WireType,
    mod::enemies::WireType,mod::orders::WireType,mod::bts::WireType,mod::roads::WireType,15,mod::carryplace::WireType,mod::voidout::WireType,
    mod::carryplace::CartWireType,mod::signals::EventWireType,mod::signals::VitalsWireType,mod::bugmark::WireType};
constexpr bool distinct(){for(size_t i=0;i<sizeof all;++i)for(size_t j=i+1;j<sizeof all;++j)if(all[i]==all[j])return false;return true;}
static_assert(distinct(),"two CARGO event features share a wire type");
// ... and the core delivers it: a type above its limit is refused and the ordered stream stops at that event.
constexpr bool delivered(){for(auto t:all)if(t<1||t>ds::CargoTypeMax)return false;return true;}
static_assert(delivered(),"a CARGO event type is above the core's CargoTypeMax");
}
static_assert(mod::OthersMax==mod::others::MaxOthers,"config `others` and others.h agree on the most players");
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct PadShared {std::mutex lock;mod::pad::Player player;std::atomic<bool> enabled{false};std::atomic<uint64_t> calls{0},active{0};mod::spectate::ScriptedHold spectateHold;};
struct Cache final:ds::StateProvider {
    // Game-thread progress discovery precedes the first game-provider handshake.
    ds::Progress story{};bool progressReady=true;
    ds::Progress readProgress() const override {return story;}
    bool readyForSession() const override {return progressReady;}
    uint64_t sampledAt=0;
    uint64_t localSampleTime(uint64_t) const override {return sampledAt;}
    ds::State local; ds::Render remote;bool available=false, gated=true, stickyTeleport=false;
    bool readLocal(ds::State& s) override {s=local;return available;}
    bool isInCutsceneOrLoading() const override {return gated;}
    void applyRemote(const ds::Render& r) override {remote=r;}
};
extern const diag::Host* diagnosticHost;
extern std::string error;
extern std::mutex lifecycle;
void checksum(uint8_t* b,size_t n);
void checksum(ds::Bytes& b);
void safePath(const std::filesystem::path& p);
std::string readConfig(const std::filesystem::path& p);
uint64_t nonce();
uint32_t currentThread();
extern PadShared padShared;
extern std::atomic<bool> chatTyping, spectatingNow, menuOpenNow;
extern std::atomic<unsigned> menuKey;
extern std::atomic<uint64_t> menuKeyFrom, menuKeyUntil;
bool rawKeyDown(unsigned vk);
bool modKey(unsigned vk);
struct Runtime final:ds::Transport {
    mod::Config config;
    diag::Session diagnostic;mod::bugmark::Button bugButton;uint64_t flightAt=0;
    // Session progress and join-at-host: a decision and a log, plus one native move only with join_move native.
    uint64_t nextProgressRead=0,handshakeNoted=0;bool progressRefusalNoted=false;std::string progressReason;uint64_t firstProgressRead=0;
    void noteHandshake();
    // End session progress block.
    std::unique_ptr<mod::discovery::Worker> discovery;
    mod::TimerResolution timerResolution;
    mod::Histogram networkTick, providerTick, sendInterval, sampleAge, receiveApply, deliveryLateness;
    uint64_t lastNetwork=0,lastProvider=0,lastPresence=0,unappliedReceive=0;
    uint64_t pingSent=0,pongReceived=0,firstPing=0,lastPing=0,firstPong=0,lastPong=0;
    uint64_t observedClockStep=0;double measuredRtt=-1;

    SOCKET socket=INVALID_SOCKET;sockaddr_in peer{};
    std::timed_mutex mutex;std::atomic<bool> running{false};std::thread worker;
    // Where the game-thread tick is, for a stall report: a native game call that faults is resumed by the game's own
    // exception handling above the mod, so the mod's lock stays held and the mod stops (live 2026-11-07).
    // Time spent in each stage of the tick; once a minute, the stages whose slowest tick took over 1 ms are logged.
    struct StageClock {
        struct Stat{uint64_t n=0,total=0,max=0,reads=0;};
        const char* name=nullptr;uint64_t at=0,since=0,readsAt=0;std::map<std::string,Stat> stats;const mod::discovery::Sampler* sampler=nullptr;
        void enter(const char* next,uint64_t us){uint64_t r=sampler?sampler->reads:0;
            if(name&&us>=at){auto& t=stats[name];auto d=us-at;++t.n;t.total+=d;t.max=std::max(t.max,d);t.reads+=r-readsAt;}
            name=next;at=us;readsAt=r;if(!since)since=us;}
        std::string report(uint64_t us){
            if(!since||us<since||us-since<60000000)return {};
            std::ostringstream o;bool any=false;o<<std::fixed<<std::setprecision(2)<<"TICK slow stages over 60 s:";
            for(auto& [k,t]:stats)if(t.max>1000){any=true;o<<' '<<k<<" max "<<t.max/1000.<<" ms avg "<<double(t.total)/t.n/1000.<<" ms "<<double(t.reads)/t.n<<" reads;";}
            stats.clear();since=us;return any?o.str()+"\n":std::string();}
    } stages;
    // The local porter's anchor and whether the game uses its double, read once per tick (every stage used to read
    // them again: hundreds of reads a tick; live 2026-11-09). tickId advances at the start of each tick.
    uint64_t tickId=1,anchorTick=0,busyTick=0,busyEntity=0;mod::puppet::Anchor anchorMemo;bool busyMemo=false;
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
    // The game's resident Sam double, borrowed as the partner's body (double.h). Armed only by a command for this process.
    enum class TwinMode {None,Echo,Lead,Peer,Own};
    std::filesystem::path twinCommand;std::unique_ptr<mod::puppet::Double> twin;TwinMode twinMode=TwinMode::None;
    uint64_t peerCopied=~0ull;   // group play's `peer`: the other player the double copies (0: none shown; ~0: not copying)
    // Own-body mode: the partner is drawn with a Sam the mod made (OwnBody), driven by a second Double backend.
    std::unique_ptr<mod::puppet::OwnBody> own;std::unique_ptr<mod::puppet::Double> ownTwin;uint64_t ownEntity=0;unsigned dressMask=mod::puppet::DressArtPartsInPlace;
    uint64_t ownWorld=0;unsigned ownQuietTicks=mod::others::Bodies::QuietTicks;
#ifdef MOD_FAKE_NETWORK
    unsigned fakeOwnMade=0,fakeOwnRemoved=0,fakeOwnBorrowed=0,fakeOwnBootsRemoved=0;bool fakeOwnBoots=false;
#endif
    bool partnerMode() const;
    std::filesystem::path cargoCommand;std::function<void(uint32_t,const mod::puppet::Transform&)> cargoCreate;
    mod::cargo::Refusals cargoIdRefusals;   // ids the game cannot make, refused before CreateBaggage/CreateAndAddBaggageToPlayer (cargo.h)
    // Open-world spawner lab commands (spawners.h, puppet.cargo): what they made in this world (the MULEs by trap key, the
    // last catcher fight, the keep-clear window of catcherat_end 101/104), forgotten at a load.
    mod::spawners::Made spawnMade;
    // Cleanup lines (catcherat_end, mulerelease) the gate refused (a load, a cutscene): tried again until SpawnRetryMs.
    static constexpr uint64_t SpawnRetryMs=120000;
    std::vector<std::pair<mod::spawners::Command,uint64_t>> spawnRetry;
    // catcherkeep / catcherfar: the territories kept alive (one engine reference each) and the one a far fight borrows.
    mod::spawners::FarState farState;
    // catcherfar ... path=hold: the routes and the engine's weak-reference calls (spawners.h), made once when first needed.
    std::optional<mod::spawners::HoldApi> holdApi;bool holdUnavailable=false;
    // arenaload: what it asked the game for (the forced state of a scene, a mission's activation fact), given back by arenaunload.
    // One per catcher kind (arenakinds.h): titan, whale, octopus, quad, ghost may be loaded independently.
    std::array<mod::arenaload::State,size_t(mod::arenakinds::Kind::Count)> arenaLoads;
    static size_t arenaIndex(mod::arenakinds::Kind k);
    static size_t arenaIndex(mod::arenaload::Boss b);
    mod::muleat::State muleAtState;
    std::optional<mod::muleat::Api> muleAtApi;
    uint64_t muleAtPoll=0;
    mod::muleat::Gate muleAtGate(bool gameContext);
    // The weapon slot overflow (weaponslots.h), installed once when armed bodies are first asked for (registry groups,
    // muleat); its chunks with no slot in use are given back at a world change.
    bool weaponSlotsTried=false;uint64_t weaponSlotsWorld=0,weaponSlotsTrimAt=0;
    void ensureWeaponSlots();
    void trimWeaponSlots(uint64_t now);
    void runMuleAt(const mod::muleat::Command& c,bool gameContext);
    void tickMuleAt(uint64_t now,bool gameContext);
    mod::spawners::WarriorState warriorMade;
    mod::spawners::HiggsState higgsMade;uint64_t higgsWatchUntil=0,higgsWatchNext=0,higgsFallNext=0;   // higgswatch: the log of each owned Higgs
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
    std::string spawnWhy;bool spawnOk=true;
    bool runSpawner(const mod::spawners::Command& c,const mod::puppet::Anchor& anchor,bool gameContext,uint64_t retryUntil=0,bool queue=true);
    uint64_t titanBefore(const mod::spawners::Command& c);
    void spawnRefused(const std::string& why);
    void runSpawnerLine(const mod::spawners::Command& c,const mod::puppet::Anchor& anchor,bool gameContext,uint64_t retryUntil,bool queue);
    std::vector<std::pair<std::string,std::string>> spawnNews;   // what the spawner commands did (verb, refusal or ""), for tickJobs
    // ---- Titan and whale traps (bosstrap.h, docs/reference/features/jobs.md "Titan and whale traps") -----------------
    // The driver runs on the game thread (tickArenaTrap): each step through the lab commands' own guarded code (the
    // arena load's and the spawners' gates, pins and checks; no command lines). The job glue's want is taken in tickJobs
    // (arenaWanted); the driver's news go back to the glue at the next tickJobs (arenaNews). arenaLoadMine: the arena
    // load in arenaLoads[boss] is the driver's (a lab arenaload is never given back by it).
    // One driver per boss (index 0 titan, 1 whale, as arenaLoads): a titan trap's and a whale trap's fights may run at
    // once. A driver's fight is keyed (catcherfar ... K, catcherat_end 107 ID, catcherfar_drop 0 K) when another fight of
    // the spawner lines runs as it asks for its own; alone it takes the unkeyed lines, as before.
    std::array<mod::bosstrap::Driver,2> arenaTraps;std::array<mod::jobrunner::ArenaWant,2> arenaWanted;std::vector<mod::bosstrap::News> arenaNews;std::array<bool,2> arenaLoadMine{};
    std::array<bool,2> arenaLost{};   // the job ended while the world is going (the boss won): the driver's Want::lost, once
    std::array<std::optional<uint32_t>,2> arenaKey;std::array<mod::jobs::Sample::ArenaSeen,2> jobArenaSeen;   // the key of a driver's keyed far fight, until its drop
    static constexpr uint32_t ArenaKeyBase=0xfffff0;static constexpr uint8_t JobFights=2;   // the job default: two fights at once
    bool arenaAnyFight() const;
    // The catcher id of a driver's fight made in this world (NoActor: none).
    uint32_t arenaFightId(size_t i) const;
    std::array<std::string,2> arenaWhyNoted;
#ifdef MOD_FAKE_NETWORK
    std::array<mod::bosstrap::Sandbox,2> fakeArenas;   // the fake world's arenas, far fights and world (mod_test_arena_trap)
#endif
    // The boss API (bossapi.h): titans, whales, octopuses and quads placed at will. Its Director is stepped on the game thread (tickBosses);
    // its executor is the lab lines' own functions, so every check of theirs applies.
    mod::bossapi::Director bosses;uint32_t bossPoolAsk=0;
    // The Director's front door (bossfront.h): its place, release, step, census, preload and holds go through it; lab
    // builds lend the Director to the feature module while one holds it (docs/design/hot-reload.md step 6), and `bosses`
    // is then kept equal to the module's after each call, for every reader (the clamps, the traces, the option tick).
    mod::bossfront::Front bossFront{bosses};
    // The ghost's end (live hg8/hd3: its record went within 0.5 s of its entity appearing): every frame from the entity's
    // first sight for 2 s, and 1 s after the record goes, what changed in the record, the manager, the catcher component
    // and the ghost unit's actor, then the end path those traces point to (bossapi.h GhostTrace). By key, with the
    // fight's id, so a trace outlives its boss's release.
    std::map<uint32_t,std::pair<uint32_t,mod::bossapi::GhostTrace>> ghostTraces;
    // A held quad's writer (bossapi.h QuadTrace): every tick for 10 s from its hold, each move over 0.5 m and what changed.
    std::map<uint32_t,mod::bossapi::QuadTrace> quadTraces;
    uint64_t putBacks=0,putBacksSaid=0,putBackLogAt=0;
    std::map<uint32_t,uint64_t> pendingDrops;uint64_t pendingDropsNext=0;
    // A fight's trap options as applied (bossapi TrapOptions): its private parameter, the titan's scale, calm, whale.
    struct OptState {uint64_t entity=0,param=0,since=0,next=0,checkAt=0;float scale=0;float scale0=0;uint64_t from=0;   // scale0, from: the titan's scale and the parameter before (mstate reads them back)
        bool applied=false,asleep=false,woken=false,checked=false;mod::bossapi::Vec3 at{};};
    std::map<uint32_t,OptState> optStates;
    uint8_t* paramPool=nullptr;size_t paramUsed=0;static constexpr size_t ParamSlots=128;   // private parameters: mod memory, never freed
    static uint8_t* newParamPool(size_t n);
    // A held boss's territory: its fight ends when the porter leaves it (live sc5, sc6: the quad's 140 m ended at 173 m;
    // the titans' 400 m never did). Its radius T+0x80 raised to bossapi::HeldTerritoryM for held fights, the original
    // written back when the kind's arena is given back (territory -> original radius).
    std::map<uint64_t,std::pair<float,mod::bossapi::Kind>> keptRadius;
    void keepTerritory(uint64_t T,mod::bossapi::Kind k);
    void giveTerritories(mod::bossapi::Kind k);   // despawned bosses' territories still to drop (key -> since)
#ifndef MOD_FAKE_NETWORK
    // Each fight's trap options once it has its entity, then the calm boss's wake checks and the whale's notifies.
    // Every unknown of research/boss-options-research.md gets one line here, 10 s after the option took.
    void tickBossOptions(uint64_t now){
        namespace ba=mod::bossapi;if(!sampler)return;const uint64_t B=sampler->base;
        for(auto it=optStates.begin();it!=optStates.end();){const auto b=bosses.bosses().find(it->first);
            if(b==bosses.bosses().end()||b->second.state==ba::State::Gone||b->second.state==ba::State::Refused)it=optStates.erase(it);else ++it;}
        auto send=[B](uint64_t e,void* m){reinterpret_cast<void(*)(uint64_t,void*,int)>(B+ba::SendNotify)(e,m,0);};
        auto say=[this](uint32_t key,const ba::Boss& b,const std::string& what){note(("BOSSOPT "+mod::bosstrap::hexText(key)+" "+ba::name(b.kind)+": "+what+"\n").c_str());};
        for(const auto& [key,b]:bosses.bosses()){
            if(b.state!=ba::State::Fighting||!b.entity)continue;
            const bool held=b.behaviour==ba::Behaviour::Hold&&b.kind!=ba::Kind::Titan;
            if(!b.opts.any()&&!held)continue;
            auto& st=optStates[key];
            if(st.entity!=b.entity){st=OptState{};st.entity=b.entity;st.since=now;}
            if(now<st.next)continue;st.next=now+1000;
            if(now-st.since<2000)continue;   // the fight's actor bound to its components first (MsgSetGameActorId)
            mod::bossapi::Vec3 place{};sampler->readStrict(b.entity+ba::EntityPosition,place.data(),24);
            if(!st.applied){st.applied=true;st.at=place;st.checkAt=now+10000;std::string why;
                if(b.kind!=ba::Kind::Titan){   // the private parameter: life, abandon distance (held: the porter may go 400 m), weather
                    const uint64_t c=ba::componentOf(*sampler,b.entity,ba::BaseComponentType,why);uint64_t P=0,actor=0;
                    if(c&&sampler->readStrict(c+ba::CompParam,&P,8)&&P&&sampler->readStrict(c+ba::CompActor,&actor,8)){
                        const size_t size=ba::paramSize(*sampler,P,why);
                        if(size&&(paramPool||(paramPool=newParamPool(ParamSlots*ba::ParamMax)))&&paramUsed<ParamSlots){
                            std::vector<uint8_t> bytes(size);
                            if(sampler->readStrict(P,bytes.data(),size)){
                                const auto what=ba::privateParam(bytes,b.opts,held?ba::HeldTerritoryM:0);
                                uint8_t* mine=paramPool+ba::ParamMax*paramUsed++;std::memcpy(mine,bytes.data(),size);const uint64_t M=reinterpret_cast<uint64_t>(mine);
                                *reinterpret_cast<uint64_t*>(c+ba::CompParam)=M;*reinterpret_cast<uint64_t*>(c+ba::CompParam2)=M;
                                if(actor)*reinterpret_cast<uint64_t*>(actor+ba::ActorParam)=M;st.param=M;st.from=P;
                                say(key,b,"its own parameter "+mod::bosstrap::hexText(M)+" (from "+mod::bosstrap::hexText(P)+"): "+what);}
                            else say(key,b,"options NOT applied: its parameter is unreadable");}
                        else say(key,b,"options NOT applied: "+(why.empty()?std::string("no room for another private parameter"):why));}
                    else say(key,b,"options NOT applied: "+(why.empty()?std::string("its catcher component has no parameter or actor"):why));}
                else if(b.opts.life!=100){   // the titan: its damage scale, after MsgSetGameActorId wrote 1/LifeScale
                    const uint64_t c=ba::componentOf(*sampler,b.entity,ba::TitanDamageType,why);float s=0;
                    if(c&&sampler->readStrict(c+ba::TitanScale,&s,4)&&std::isfinite(s)&&s>0){st.scale0=s;st.scale=ba::titanScale(s,b.opts.life);*reinterpret_cast<float*>(c+ba::TitanScale)=st.scale;
                        say(key,b,"life "+std::to_string(b.opts.life)+" %: damage scale "+std::to_string(s)+" -> "+std::to_string(st.scale));}
                    else say(key,b,"life NOT applied: "+(why.empty()?std::string("its damage scale is unreadable"):why));}
                if(b.opts.calm){   // its AI asleep (MsgSleepAIIndividual) until hurt or the porter within engage
                    ba::SleepMessage m;m.vtable=B+ba::SleepVtable;m.asleep=1;send(b.entity,&m);st.asleep=true;
                    say(key,b,"calm: AI sleep sent"+(b.opts.engage?", woken by a hit or the porter within "+std::to_string(b.opts.engage)+" m":", woken by a hit"));}}
            if(b.kind==ba::Kind::Titan&&st.scale>0){   // unknown: does the game write the scale again (a difficulty change)?
                const uint64_t c=[&]{std::string w;return ba::componentOf(*sampler,b.entity,ba::TitanDamageType,w);}();float s=0;
                if(c&&sampler->readStrict(c+ba::TitanScale,&s,4)&&s!=st.scale){say(key,b,"life: the game wrote the damage scale again ("+std::to_string(s)+"); applied again");
                    st.scale0=s;st.scale=ba::titanScale(s,b.opts.life);*reinterpret_cast<float*>(c+ba::TitanScale)=st.scale;}}
            if(st.asleep&&!st.woken){   // wake: hurt (the life bar below 100), or the porter within engage
                bool hurt=false;std::string w;
                if(b.kind!=ba::Kind::Titan){const uint64_t c=ba::componentOf(*sampler,b.entity,ba::BaseComponentType,w);float l=100;if(c&&sampler->readStrict(c+ba::CompLife,&l,4))hurt=l<100;}
                const auto a=anchorNow();double away=1e9;if(a.entity&&a.pose.available)away=std::hypot(a.pose.position[0]-place[0],a.pose.position[1]-place[1]);
                if(hurt||(b.opts.engage&&away<=b.opts.engage)){ba::SleepMessage m;m.vtable=B+ba::SleepVtable;m.asleep=0;send(b.entity,&m);st.woken=true;
                    say(key,b,std::string("calm: woken (")+(hurt?"hurt":"the porter "+std::to_string(int(away))+" m away")+")");}}
            if(b.kind==ba::Kind::Whale&&(b.opts.dive==0||b.opts.fly==0)){   // kept surfaced / out of flight, sent every second
                ba::NotifyMessage m;m.vtable=B+ba::NotifyVtable;
                if(b.opts.dive==0){m.hash=ba::EnableAutoSinking;m.payload=0;m.consumed=0;send(b.entity,&m);m.hash=ba::SetRising;m.payload=1;m.consumed=0;send(b.entity,&m);}
                if(b.opts.fly==0){m.hash=ba::SetFlyMode;m.payload=0;m.consumed=0;send(b.entity,&m);}}
            if(!st.checked&&now>=st.checkAt){st.checked=true;   // one line per unknown, 10 s after the options took
                std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
                o<<"10 s on: moved "<<std::hypot(place[0]-st.at[0],place[1]-st.at[1])<<" m, height "<<place[2];
                if(st.param){std::string w;const uint64_t c=ba::componentOf(*sampler,b.entity,ba::BaseComponentType,w);uint64_t P=0;float l=-1;
                    if(c){sampler->readStrict(c+ba::CompParam,&P,8);sampler->readStrict(c+ba::CompLife,&l,4);}
                    o<<"; its parameter "<<(P==st.param?"still its own":"REPLACED by the game ("+mod::bosstrap::hexText(P)+")")<<", life bar "<<l;}
                if(st.asleep)o<<"; calm: "<<(st.woken?"woken":"still asleep")<<" (did it stay surfaced and idle? the picture says)";
                if(b.kind==ba::Kind::Whale&&(b.opts.dive==0||b.opts.fly==0)){std::string w;const uint64_t W=ba::whaleComponent(*sampler,b.entity,w);uint8_t dv=0,fl=0;
                    if(W){sampler->readStrict(W+0x154,&dv,1);sampler->readStrict(W+0x157,&fl,1);}o<<"; whale dive flag (W+0x154) "<<int(dv)<<", fly mode (W+0x157) "<<int(fl);}
                say(key,b,o.str());}}
    }
#else
    void tickBossOptions(uint64_t){}
#endif
    void tickPendingDrops(uint64_t now);   // held octopus/quad bodies put back on their circle (bossapi::putBack)
#ifndef MOD_FAKE_NETWORK
    void tickQuadTraces(uint64_t now){
        if(!sampler)return;namespace ba=mod::bossapi;
        for(const auto& [key,b]:bosses.bosses()){
            if(b.kind!=ba::Kind::Quad||!b.anchored||!b.entity)continue;
            auto it=spawnMade.fights.find(key);if(it==spawnMade.fights.end())continue;
            auto& t=quadTraces[key];if(t.done())continue;
            const auto a=anchorNow();const ba::Vec3 porter=a.pose.available?ba::Vec3{a.pose.position[0],a.pose.position[1],a.pose.position[2]}:ba::Vec3{0,0,0};
            for(const auto& row:t.step(ba::readQuadFrame(*sampler,b.entity,it->second.fight.id,porter,mod::moverclamp::clamped()),now))note(row.c_str());}}
    void tickGhostTraces(uint64_t now){
        if(!sampler)return;namespace ba=mod::bossapi;
        for(const auto& [key,b]:bosses.bosses()){
            if(b.kind!=ba::Kind::Ghost)continue;
            auto it=spawnMade.fights.find(key);if(it==spawnMade.fights.end())continue;
            const uint32_t id=it->second.fight.id&mod::spawners::NoActor;
            auto t=ghostTraces.find(key);
            if(t==ghostTraces.end()||(t->second.second.done()&&t->second.first!=id))ghostTraces[key]={id,ba::GhostTrace{}};}   // a new fight under the key: traced again
        for(auto& [key,t]:ghostTraces)if(!t.second.done())for(const auto& row:t.second.step(ba::readGhostFrame(*sampler,t.first),now))note(row.c_str());}
#endif
    // Placed fights leave no cleared sphere (live gt3: a second ghost at the same point was refused "inside a cleared
    // sphere"): the centre of each placed fight's territory is kept while it fights and a minute after (bossapi.h
    // PlacedSpheres); a cleared sphere there is taken out. Forgotten at a world change.
    mod::bossapi::PlacedSpheres placedSpheres;uint64_t placedSpheresAt=0,placedSpheresPorter=0;
    mod::bossapi::ParamPatch quadPatch;bool mercyOurs=false;   // kind.reinforce=false (quads), mercy (bossapi.h)
    mod::bossapi::SceneFog sceneFog;   // `scenefog off`: the placed fights' own rain kept off (bossapi.h SceneFog)
    bool sceneFogLab=false;            // the lab's `scenefog off`; a group with the trap option weather=off asks the same while it lives
#ifndef MOD_FAKE_NETWORK
    void tickPlacedSpheres(uint64_t now){
        if(!sampler||now<placedSpheresAt)return;placedSpheresAt=now+250;
        namespace mb=mod::multiboss;
        const auto going=worldGoing();const uint64_t porter=anchorNow().entity;
        if(going.first||going.second||porter!=placedSpheresPorter){placedSpheres.forget();sceneFog.forget();quadPatch.forget();mercyOurs=false;placedSpheresPorter=porter;return;}
        // What the groups' boss options want (trapwants.h: the feature module's policy while it holds the registry).
        const auto wants=spawnFront.wants();
        sceneFog.want(sceneFogLab||wants.weatherOff);   // weather=off (trapopts.h) of a group not gone yet
        std::vector<uint64_t> params;std::map<uint32_t,uint64_t> paramOf;   // the placed fights' parameters, by boss key
        uint64_t C=0,array=0;int32_t n=0;
        if(sampler->read(sampler->base+mb::CatcherSlot,&C,8)&&C&&sampler->read(C+mb::Records,&n,4)&&n>0&&n<=int32_t(mb::MaxRecords)&&sampler->read(C+mb::RecordArray,&array,8)&&array)
            for(const auto& [key,b]:bosses.bosses()){
                auto it=spawnMade.fights.find(key);if(it==spawnMade.fights.end())continue;
                const uint32_t id=it->second.fight.id&mb::NoActor;
                for(int32_t i=0;i<n;++i){const uint64_t r=array+uint64_t(i)*mb::RecordSize;uint32_t rid=0;uint64_t T=0;uint8_t ended=1;mod::bossapi::Vec3 c{};
                    if(!sampler->read(r+mb::RecordId,&rid,4)||(rid&mb::NoActor)!=id||!sampler->read(r+mb::RecordEnded,&ended,1)||ended||!sampler->read(r+mb::RecordTerritory,&T,8)||!T)continue;
                    if(sampler->read(T+mod::bossapi::TerritoryCentre,c.data(),24)&&std::isfinite(c[0])&&std::isfinite(c[1]))placedSpheres.mark(c,now);
                    if(const uint64_t P=mb::parameterOf(*sampler,T)){params.push_back(P);paramOf[key]=P;}}}
        // kind.reinforce=false (quads) and mercy, by the registry groups whose bosses fight now.
        {std::vector<uint64_t> keep;bool mercy=false;
         auto r32=[this](uint64_t at,uint32_t& v){return sampler->read(at,&v,4);};auto w32=[](uint64_t at,uint32_t v){*reinterpret_cast<volatile uint32_t*>(at)=v;};
         for(const auto& [k,g]:spawnReg.groups()){if(g.state!=mod::spawnreg::State::Alive)continue;
             for(auto key:g.members){auto pit=paramOf.find(uint32_t(key));if(pit==paramOf.end())continue;
                 if(mod::trapwants::listed(wants.mercy,k))mercy=true;
                 if(mod::trapwants::listed(wants.quiet,k))
                     for(const auto& [at,v]:mod::bossapi::quadNoReinforce(pit->second,[this](uint64_t a,uint64_t& v){return sampler->read(a,&v,8);})){
                         keep.push_back(at);if(quadPatch.set(at,v,r32,w32))note(("SPAWNREG group "+std::to_string(k)+" quad: kind.reinforce=false: "+mod::bosstrap::hexText(at)+" set to "+std::to_string(v)+"\n").c_str());}}}
         if(const size_t back=quadPatch.keep(keep,r32,w32))note(("SPAWNREG quad reinforcements: "+std::to_string(back)+" parameter value(s) put back\n").c_str());
         const auto branch=mod::godmode::eatBranch(*sampler);
         const auto step=mod::bossapi::mercyStep(mercy,branch==mod::godmode::Branch::Original,branch==mod::godmode::Branch::Patched,mercyOurs,godmode.isOn());
         if(step!=mod::bossapi::MercyStep::None&&godReady()){
             const bool patch=step==mod::bossapi::MercyStep::Patch;
             if(godApi->eat&&godApi->eat(sampler->base+mod::godmode::EatBranch,patch?mod::godmode::EatPatched:mod::godmode::EatOriginal)){mercyOurs=patch;
                 note(patch?"SPAWNREG mercy: a placed catcher's catch never kills (its eat event sent to holds-nobody)\n":"SPAWNREG mercy: no mercy group fights: the eat event put back\n");}}}
        for(const auto& row:sceneFog.step(params,[this](uint64_t at,uint8_t& v){return sampler->read(at,&v,1);},[](uint64_t at,uint8_t v){*reinterpret_cast<volatile uint8_t*>(at)=v;}))note(row.c_str());
        const auto centres=placedSpheres.centres(now);
        if(const size_t k=mod::bossapi::removeSpheresAt(*sampler,centres,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);})){
            placedSpheres.taken+=k;note(("BOSSAPI took out "+std::to_string(k)+" cleared sphere(s) at a placed fight's point (spawnable there again)\n").c_str());}}
#endif
    bool ghostArena=false;   // the ghost's source: the octopus arena loaded for it by the Director (given back with it)
    bool ghostCopyKept();
    bool ghostSourceKept();
    void runBossLine(const mod::bossapi::Command& c);
    void tickBosses(uint64_t now);
    // ---- The spawn registry (spawnreg.h): one front door for every boss and enemy ------------------------------------
    // `spawn KIND N X Y Z [behaviour] [spread M] [yaw D] [tag K]`, `spawned`, `despawn KEY|all|tag K` (puppet.cargo, the
    // lab's gate); a job's spawn trap posts the same line with its key (jobaction.h) and `despawn tag K` at its end. Each
    // family's backend is the spawners' own guarded code: bossapi's Director (titan, whale, octopus, quad), humanload's
    // loads with warriorat / higgsat / humanat, muleat (one State per group), btareas (one Holder per group).
    mod::spawnreg::Registry spawnReg;bool spawnRegReady=false;
    // The front door (spawnfront.h): every place, release, step, preload, hold and census goes through it. Lab builds
    // lend the registry to the reloadable feature module while one holds it (docs/design/hot-reload.md, step 5); spawnReg
    // is then kept equal to the module's after each call, for every reader below. Otherwise it calls spawnReg directly.
    mod::spawnfront::Front spawnFront{spawnReg};
    // `handswatch on|off` (lab): the game's own hands sequence, whatever the mod spawned (tickHandsWatch).
    bool handsWatchOn=false;unsigned handsWatchLog=0;uint64_t handsWatchNext=0;std::string handsWatchState;
    mod::spawnreg::ByteWatch handsWatchH,handsWatchCrowd,handsWatchGazerBytes;uint64_t handsWatchGazer=0;static constexpr unsigned HandsWatchMax=400;
    void tickHandsWatch(uint64_t now);
    mod::spawnreg::ByteWatch handsManagerBytes,handsCrowdBytes;uint64_t handsWatchAt=0;unsigned handsWatchLines=0;static constexpr unsigned HandsWatchLines=80;
    // The world going (the spawn registry's and the boss API's Look): a Game Over or an Annihilation (its flag, the
    // Game Over menu, PlayerDied: ui.h names, as arenaLook), and a load (the loading flags, only when read).
    std::pair<bool,bool> worldGoing();
    std::map<uint32_t,mod::muleat::State> spawnMules;std::map<uint32_t,mod::btareas::Holder> spawnBts;
    mod::patrolpath::Store patrolPaths;mod::patrolpath::VisitTracker patrolVisits;
    // Since the last mreset: soldier placements that borrowed a world path, members whose native patrol stalled, and the
    // registered DSPatrolPath count read just before the first mod-owned path was made (mstate's paths_delta).
    size_t patrolBorrowed=0,patrolStalls=0;std::optional<int64_t> patrolBase;
#ifndef MOD_FAKE_NETWORK
    std::optional<mod::patrolpath::Api> patrolApi;bool patrolTried=false;std::string patrolUnavailable;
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
    bool ensurePatrolApi(){
        if(patrolApi)return true;
        if(patrolTried||!sampler)return false;
        patrolTried=true;
        try{patrolApi=mod::patrolpath::native(*sampler);return true;}
        catch(const std::exception& e){patrolUnavailable=e.what();note(("PATROLPATH unavailable: "+patrolUnavailable+"\n").c_str());return false;}}
    // route, or hold without follow: the members are switched onto the group's own path (soldiers on roam or follow get
    // one only to be made on: warriorat needs a registered path, and the forced destination steers them).
    static bool walksOwnPath(const mod::spawnreg::Group& g){const std::string mode=g.p.options.get("move.mode");
        return mode=="route"||(g.p.behaviour==mod::spawnreg::Behaviour::Hold&&mode!="follow");}
    // walkAt: the path of a group with no patrol of its own (follow, or a convoy copy's roam), made on the first need
    // only to start a member's walk (spawnreg::unstick): a hold loop round that point (the member's target then).
    uint64_t ensureGroupPatrolPath(uint32_t key,const mod::spawnreg::Group& g,bool forSoldier,std::optional<mod::spawnreg::Vec3> walkAt=std::nullopt){
        namespace pp=mod::patrolpath;namespace sr=mod::spawnreg;
        if(const auto* existing=patrolPaths.forGroup(key))return existing->address;
        const std::string mode=g.p.options.get("move.mode");
        const bool route=mode=="route",follow=mode=="follow",hold=g.p.behaviour==sr::Behaviour::Hold;
        const double radius=g.p.options.number("move.radius",int(sr::LeashRingM));
        pp::Spec spec;spec.type=forSoldier?pp::PathType::Warrior:pp::PathType::Mule;
        if(route){spec.points=pp::preparePoints(g.p.route,groundFor(g.p));spec.backAndForth=g.p.routeMode=="pingpong";spec.once=g.p.routeMode=="once";}
        else if(hold&&!follow){spec.points=pp::preparePoints(pp::buildHoldPoints(g.p.at,radius),groundFor(g.p));}
        else if(forSoldier||walkAt){spec.points=pp::preparePoints(pp::buildHoldPoints(walkAt?*walkAt:g.p.at,sr::LeashRingM),groundFor(g.p));}
        else return 0;   // MULE roam/follow does not need a mod-owned patrol path
        auto log=[this](const std::string& row){note(row.c_str());};
        if(!ensurePatrolApi()){
            const std::string why=patrolUnavailable.empty()?std::string("patrol path native API unavailable"):patrolUnavailable;
            patrolPaths.recordFallback(key,why);
            log("PATROLPATH group "+std::to_string(key)+" refused ("+why+"); falling back to forced-destination steering\n");
            return 0;}
        std::string why;
        if(patrolPaths.count()==0)patrolBase=pp::countRegisteredPaths(*sampler,sampler->base);   // none of ours registered: the base of paths_delta
        return patrolPaths.create(*sampler,sampler->base,key,spec,patrolGate(true),*patrolApi,log,why);}
#endif
#ifdef MOD_FAKE_NETWORK
    uint64_t fakeSpawnNext=1;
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
    mod::groundz::Cast groundCast;bool groundTried=false;
    mod::groundz::Ground groundUnder(double x,double y,std::optional<double> hint);
    // A group's members on the ground under their own points, unless the trap keeps the given height (ground=keep).
    std::function<std::optional<double>(double,double,double)> groundFor(const mod::spawnreg::Placement& p);
    std::function<std::optional<double>(double,double,double)> groundFn();
    // A convoy spawn trap's boss life (trapsync): this game's keyed fight of a boss key, its life in percent (nullopt:
    // not read), and the lowering writer (`traplife`): never raised, never to zero (bossstate::hit, storyboss's writer).
    std::map<unsigned,std::vector<std::optional<float>>> trapLives;uint64_t trapLivesAt=0;
    std::optional<float> bossLifeOf(uint32_t key);
    void runTrapLife(const mod::spawnreg::TrapLife& t);
    // Trap members in the same place (trapsteer.h): a convoy trap made in every game (games=all) is said by its owner
    // (the trigger player's game or the host's) through STEER, twice a second, and followed by the others: the walking
    // kinds by the forced destination (leashGroups), bosses placed at the owner's place when far off (tickTrapSteer).
    mod::trapsteer::Owner trapOwner;mod::trapsteer::Mirror trapMirror;uint64_t trapSteerAt=0,trapSteerSentAt=0,trapSteerSent=0,trapSnaps=0;
    std::map<std::string,mod::jobrunner::Glue::SteerTrap> trapSteerByOwner;   // the registry's owner ("tag:K") -> its trap
    // sync=authority (authority.h): each member's authority, the game of the Sam it engages. Its copy there is awake and
    // says its place; every other game's copy is a puppet (AI asleep, placed by tickPuppets). authorityHeard feeds the
    // table before the mirror, so a hand-over's first pose is already taken from the new authority.
    mod::authority::Table trapAuth;uint64_t puppetTickAt=0;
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
    struct AnimMine {AnimBind b;mod::enemyanim::Gather gather;uint32_t shots=0;std::array<float,4> shotAim{};bool shotAimed=false;};
    // A puppet's shots still to fire (pressed one frame, released the next) and the aim point to fire them at.
    struct AnimShots {uint32_t pending=0;bool held=false;std::array<float,4> aim{};bool aimed=false;uint64_t fired=0,refused=0;};
    std::map<uint64_t,AnimShots> animShots;uint64_t animShotsSaid=0,animShotsFired=0,animShotsRefused=0;
    // The weapon state W of a DSMuleWeaponComponent: (*(comp+0x68))[*(u8*)(comp+0xa0)] (its vt+0xa0, 0x2baded0).
    uint64_t weaponState(uint64_t comp);
    struct AnimHeard {mod::enemyanim::Sample s,prev;uint64_t from=0,at=0,prevAt=0;bool two=false,pulsed=false,shotsTaken=false;};
    std::map<uint64_t,AnimMine> animMine;std::map<uint64_t,AnimBind> animPuppets;std::map<uint64_t,AnimHeard> animHeard;
    bool animMsgTried=false;uint64_t animEventsSaid=0,animEventsReplayed=0,animBlocksSaid=0,animBlocksWritten=0,animTickAt=0,animNoteAt=0,animSent=0,animHeardN=0,animRefused=0,animOps=0,animPlaces=0,animMismatch=0,animStale=0;
    bool animSettersOk=false,animSettersTried=false,animWrites=true,animCameraCopied=true;   // animCameraCopied: the authority's Distance_To_Camera too (`enemyanim camera off|on`)
    bool animSkipDirty=false;   // animWrites: `enemyanim write off` (lab): puppets placed only, the control
    // Lab (puppet_probe): every 200 ms an ENEMYPOSE line per awake copy and puppet: its key, role and every joint's
    // rotation (the model's current pose record, game_offsets.md "final pose destination"), to compare the games' logs.
    bool animDumpAll=false;   // `enemyanim dump all|off` (lab): the dumps below for every copy, not the two nearest this porter
    uint64_t animDumpAt=0;std::set<uint64_t> animDescribed;   // entities whose ENEMYBIND line was written
    void enemyDescribe(uint64_t key,uint64_t entity,const char* role);   // ENEMYBIND: joint names and component vtables
    uint64_t lookAtOf(uint64_t entity);   // the entity's LookAtComponent (vtable image+0x3ef96d8), 0 when none
    bool readJoints(uint64_t entity,std::vector<float>& quats);
    static constexpr uint64_t AnimStaleMs=500;
    uint64_t animWorld=0,animTickedAt=0,animRevoked=0;   // the porter the bindings were made in; when the tick last saw them; bindings found stale
    uint64_t animAimBody(uint64_t actor);        // the actor's AI body's aim block owner (body+0x10), 0 for none
    bool animStillBound(const AnimBind& b);      // its parts read again: the actor's entity, manager, weapon and AI body are the bound ones
    bool animFrameBound(AnimBind& b,uint64_t now);   // each frame: enemyanim::quickBound, and animStillBound every FullCheckMs
    // The final pose (enemypose.h, posehook.h): the authority's awake copies' joints (the model's pose record after the
    // animation, the IK and the rest of the game's own changes) are streamed in what the ACT payload leaves, and a puppet's
    // pose handlers write them over what its own network made, on the game's animation workers (poseBoard). Off
    // (`enemyanim pose off`, or an unpinned build): the animation records alone, as before.
    struct PoseShape {uint32_t layout=0;uint16_t joints=0;uint8_t hips=0;std::vector<uint8_t> importance;};
    std::map<uint64_t,PoseShape> poseShapes;   // by skeleton (cleared with the world)
    const PoseShape* poseShape(uint64_t entity);
    mod::enemypose::Encoder poseEnc;mod::enemypose::Player posePlay;std::map<uint64_t,uint32_t> poseHeardLayout;
    std::map<uint64_t,mod::posehook::Attachment> poseAttached;   // member -> its puppet entity (and the actor and class that prove it) whose handlers are wrapped here
    std::set<uint64_t> poseEncKeys;                               // members the encoder holds a pose of
    std::vector<mod::posehook::Attachment> poseLeft;             // detaches that did not finish (a worker held the entity's lock): asked again each tick
    bool poseProven(const mod::posehook::Attachment&);           // the entity is still the one wrapped: its actor owns it and it reads as the same class
    uint64_t poseActorOf(uint64_t key);                          // the actor a member's puppet entity belongs to (0: unknown)
    void poseLetGo(const mod::posehook::Attachment&,uint64_t now);
    void poseRetry(uint64_t now);
    void poseForget(const std::map<uint64_t,uint64_t>& mines,const std::map<uint64_t,uint64_t>& puppets);   // the pose maps keep only current members
    bool poseOn=true,poseTold=false;uint64_t poseSaid=0,poseEntriesSaid=0,poseHeardN=0,poseShownN=0,poseRefused=0,poseMismatch=0;std::string poseWhy;
    void poseDrop();                            // every wrap undone (each entity is proven to be the wrapped one first; one that is not is only forgotten)
    // Game thread (reload, shutdown): every wrap and vtable slot of the pose, hit, animation-message and knowledge hooks put back and the workers drained.
    // False and why when something is left (the module must then stay loaded).
    bool restoreHooks(std::string& why);
    void poseHear(uint64_t from,const std::vector<uint8_t>&,uint64_t now);
    void poseSay(mod::enemyact::Payload&,uint64_t now);
    void poseTick(uint64_t now);                // wraps on this game's puppets, off the rest
    void poseFrame(uint64_t now);               // the pose to show now, published for the workers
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
    int ableOverride=-1;bool ownLoading=false;uint64_t ableTailUntil=0;static constexpr uint64_t AbleFreshMs=3000;
    std::map<uint64_t,std::pair<bool,uint64_t>> ableHeard;
    bool ownAble();
    std::string authorityScores(uint64_t key,const std::vector<mod::authority::Sam>& sams,uint64_t now);   // ", player P threat T [unable]" per Sam, for the AUTHORITY lines
    // Hits on the copies, their authority's conditions, and threat (enemyhit.h; sync=authority). A hit by this game's player on
    // a puppet is sent to the member's authority through ACT (hitSend), which applies it to its awake copy (hitRecv, hitQueue
    // then applyHit), says the copy's condition back (hitSpeak) and the puppet follows it (hitConds): down by the game's own
    // defeat; no native get-up is known, so an up is only counted (ups_unsupported). Every game records the threat of every
    // hit it hears (witness), this game's own at once. The authority's own hits on its awake copy are threat only.
    // hitActors: each tracked member's copy here, rebuilt by tickEnemyAnim; hitSeen: the last life, stamina and condition polled.
    mod::enemyhit::Sender hitSend{uint16_t(mod::nowMs())};mod::enemyhit::Receiver hitRecv;mod::enemyhit::Speaker hitSpeak;mod::enemyhit::Conditions hitConds;
    struct HitActor {uint64_t actor=0;bool puppet=false;};
    std::map<uint64_t,HitActor> hitActors;std::map<uint64_t,mod::enemyhit::Seen> hitSeen;std::map<uint64_t,bool> hitWasMine;
    std::map<uint64_t,uint64_t> hitDownAt;std::set<uint64_t> hitUpWarned;std::vector<mod::enemyhit::Applied> hitQueue;std::vector<mod::enemyhit::Ask> labHitQueue;
    // Who may hit and ack (enemyhit.h Admission, Receiver::heard): the member's authority (now or just left) is the only game whose acks count;
    // a hit is applied only from a known player within reach; a STEER claim only from a known player (authority.h knownSource).
    mod::enemyhit::Admission hitAdmit;uint64_t hitRefusedLogged=0,authRefused=0,hitScreened=0;
    bool hitFromAuthority(uint64_t from,uint64_t key,uint64_t now);
    std::set<uint64_t> rosterIds();                       // the players this game shows or the relay lists near (this game's own id not included)
    void hitOwnership(uint64_t now);                      // who owns what, told to the receiver before any hit of the tick is judged
    struct HitCounters {uint64_t said=0,heard=0,applied=0,acked=0,dropped=0,witnessed=0,downs=0,upsUnsupported=0,ups=0,threatSaid=0,lab=0,replayed=0,replayFailed=0,nativeSaid=0,ignored=0;} hitStat;
    struct Vitals {float life=0,stamina=0,full=0,fullStamina=0;uint8_t cond=mod::enemies::Up;};
    std::optional<Vitals> readVitals(uint64_t actor);   // nullopt: not live, removed (state 5) or unreadable
    void tickEnemyHits(uint64_t now,std::vector<mod::enemyhit::Hit>& out);
    void localHit(uint64_t key,mod::enemyhit::Hit h,bool mine,const Vitals& v,uint64_t actor,uint64_t now,bool restore);
    // A member this game's player just hit, or that lies: not claimed by him yet. Live 2026-12-02: the blow that killed a soldier
    // also raised its threat, so his game took it as it died and its own copy, still up, became the one that counts. After a
    // hit the member is left with its authority until that game's word on it (Say) came, HitHoldMs at most.
    static constexpr uint64_t HitHoldMs=1200,LeftMs=2500;
    std::map<uint64_t,std::pair<uint64_t,uint8_t>> hitHold;   // member -> until when, and the Say's rev heard when the hit was sent
    bool fallenOrStruck(uint64_t key,uint64_t now);
    bool recoverCopy(uint64_t actor);
    void applyHit(uint64_t from,const mod::enemyhit::Hit&,uint64_t actor,uint64_t now);
    void defeatCopy(uint64_t key,uint64_t actor,uint8_t kind,uint64_t now);
    void runLabHit(const mod::enemyhit::Ask&,uint64_t now);
    // Native hits (mulehit.h, research/mule-hits.md): the game's own damage record captured on the puppets' copies (and, for the
    // threat, on this game's awake copies) through the damage component's vtable wraps, sent as hits with the record, and replayed
    // on the authority's awake copy. muleWatch tells the wraps which entities are whose (tickEnemyAnim, after the bindings);
    // drainMuleHits turns what they copied into hits (tickEnemyHits); polling (detect) runs only when the wraps are not installed.
    // muleLast: the last five records; hitNative: a member whose record was replayed now and the pools it had then (its condition
    // is not said before the game's own update has run: 100 ms or a change).
    bool muleAsked=false,muleTried=false;std::string muleWhy;std::deque<std::string> muleLast;
    struct NativeAt {uint64_t at=0;float life=0,stamina=0;};
    std::map<uint64_t,NativeAt> hitNative;
    void muleWatch(const std::set<uint64_t>& mineKeys,const std::set<uint64_t>& puppetKeys);
    void drainMuleHits(uint64_t now);
    bool nativeReplay(uint64_t from,const mod::enemyhit::Hit&,uint64_t actor,const Vitals&,uint64_t now);
    bool nativeSettled(uint64_t key,const Vitals&,uint64_t now);
    void runMuleStats();
    void runAble(const mod::authority::Ask&);
    // A MULE that notices a Sam (muleengage.h; sync=authority): each awake member of this game is given the notice that makes
    // its AI fight the local porter when the sight rule says he is seen or heard, when he hits it, and at a hand-over when its
    // old authority said it was suspicious or fighting (or the claim came by threat); a copy that wakes calm gets the calm
    // reset first. The member's engagement (native state, or suspicious while noticed and not yet fighting) is said with its
    // condition (enemyhit Say::engaged). Every EngageEveryMs, after the hits of the tick (tickEnemyAnim).
    // said, saidAt: what its authority last said while it was a puppet here; wakes: the walker's wake count seen; threat,
    // threatAt: the porter's threat score against it at the last tick (a rise beyond its decay is a hit by this porter).
    struct Engage {mod::muleengage::Sight sight;mod::muleengage::Keeper keeper;AnimBind bind;
        uint64_t actor=0,ai=0,manager=0,saidAt=0,threatAt=0;uint32_t records=0,wakes=0;int idx[3]={-1,-1,-1};   // idx: Combat, CombatID, Posture_Alert
        bool wasAsleep=false;std::optional<mod::muleengage::State> said;mod::muleengage::State native=mod::muleengage::State::Calm,told=mod::muleengage::State::Calm;
        double threat=0;uint64_t noticed=0,injected=0;};
    static constexpr uint64_t EngageEveryMs=200;
    std::map<uint64_t,Engage> engage;std::optional<mod::muleengage::Api> engageApi;bool engageTried=false,engageOn=true;uint64_t engageAt=0,engageNoteAt=0;
    std::vector<mod::muleengage::Ask> labEngageQueue;
    struct EngageCounters {uint64_t noticed=0,lost=0,injected=0,refused=0,wakeNoticed=0,wakeCalm=0,hits=0,skipped=0,lab=0;} engageStat;
    void tickEngage(uint64_t now);
    mod::muleengage::State engageRead(Engage&,uint64_t actor);   // the member's native state (fields, animation records by name)
    void runLabEngage(const mod::muleengage::Ask&,uint64_t now);
    // The words of the AUTHORITY line and the mstate/spawnmembers rows: engaged calm|suspicious|fighting, noticed yes|no, suspicion.
    struct EngageView {std::string engaged,noticed;double suspicion=0;};
    std::optional<EngageView> engageView(uint64_t key) const;
    std::vector<ds::broadcast::SteerNews> takeSteerNews(uint64_t now);
    // A group's member i in its trap: its key (the trap's groups by key, each counted by its asked count, so every game
    // numbers them alike).
    std::optional<uint64_t> trapMemberKey(uint32_t groupKey,size_t i);
    bool trapMirrored(const std::string& owner);
    // Each member of a group: its actor (0: none) and place in the game's axes (nullopt: not read).
    std::vector<std::pair<uint64_t,std::optional<mod::trapsteer::Vec3>>> memberPlaces(uint32_t key,const mod::spawnreg::Group& g,const std::optional<mod::bossstate::Snapshot>& snap);
    void tickTrapSteer(uint64_t now);
    void runSpawnLine(const mod::spawnreg::Command& c);   // placed in this frame when its files are in
    // Soldiers (MULE-family bodies) made from a streamed humanload: their unit resource's R+0x24 paced like muleat's pools.
    std::map<uint64_t,std::pair<uint32_t,bool>> soldierPace;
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
        uint64_t nativeSince=0,refusedSince=0,lastNudge=0;uint32_t nudges=0,forced=0,puts=0;
        // sync=authority: puppet (another game's member here: placed by tickPuppets), slept (its AI asleep by that rule,
        // woken when this game takes it); puppetAt, yaw: the last step; steps, snaps, sleeps, wakes: counters.
        bool puppet=false,slept=false;uint64_t puppetAt=0;double puppetYaw=0;uint32_t puppetSteps=0,puppetSnaps=0,sleeps=0,wakes=0;};
    std::deque<std::array<uint8_t,mod::spawnreg::UnitConfigSize>> lifeConfigs;   // life (%): the groups' unit config copies (kept: an actor may point at one)
    std::map<uint32_t,std::vector<Walker>> walkers;uint64_t leashAt=0;
    // The world's own camp MULEs and Demens under the authority scheme (worldmules.h; config group_enemy_authority). Each MULE
    // within reach of this porter is a member of the same table as a trap's (trapAuth, a key with bit 50: worldmules::worldKey);
    // its walker lives in worldWalkers, what this game read of its actor in worldInfo. seenAt: the look that saw it (nothing is read
    // through an actor a look has not seen in WorldFreshMs: the world frees them). eachAuthMember gives both sources, the trap's
    // members and these, to the code that is the same for both (the sleep and wake, the animation bindings, the hits, the
    // engagement, the puppets' placing).
    struct WorldInfo {uint64_t actor=0,enemyKey=0,group=0,seenAt=0,ai=0;uint32_t id=0;std::array<uint8_t,16> uuid{};std::array<double,3> at{};double metres=0;bool body=false;};   // body: this game has a realized body (an entity) for it: only then it claims or says it
    mod::worldmules::Remote worldHeard;mod::worldmules::Presence nearSams;   // worldHeard: the poses of MULEs not followed yet; nearSams: the players near, with a grace
    bool puppetViewKnown=false;std::optional<mod::groupmules::View> puppetView;bool puppetWantCamera=false;   // the camera of this tick, for a puppet's slide or snap
    std::map<uint64_t,Walker> worldWalkers;std::map<uint64_t,WorldInfo> worldInfo;
    std::set<uint64_t> worldFollowed,worldHandled;   // worldFollowed: the keys followed at the last look; worldHandled: of those, the MULEs (enemies::key) some game runs
    uint64_t worldPorter=0,worldLookAt=0,worldNoteAt=0,worldPuppetAt=0,enemyWorldIgnored=0;bool worldPaused=false;
    static constexpr uint64_t WorldFreshMs=600,WorldLookMs=200;
    struct WorldStat {uint64_t looks=0,claims=0,sleeps=0,wakes=0,forgotten=0,dropped=0;} worldStat;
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
    void tickPuppets(uint64_t now,bool worldOnly=false);   // the registry's trap members, or (worldOnly) the world's MULEs alone: every tick, whatever the registry is doing
    void ensureLeashApis();                         // the teleport and the AI calls the walking kinds and the puppets use, once (not before the registry is set up)
    void tickWorldMules(uint64_t now,std::vector<mod::trapsteer::Member>& mine,std::set<uint64_t>& authKeys,std::vector<mod::authority::Sam>& sams,bool& samsRead);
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
    uint64_t wbtEmptySince=0;
    struct WbtInfo {uint64_t unheldSince=0;uint64_t actor=0,entity=0,k=0,ai=0,seenAt=0,chainAt=0;std::array<uint8_t,16> uuid{};std::array<double,3> at{};double metres=0,interest=0;
        float life=0,lifeSeen=0;bool lifeKnown=false,wrapped=false,placeOk=false;uint32_t lifeSaid=0;};
    mod::worldmules::Remote wbtHeard;mod::btworld::Speeds wbtSpeeds;mod::bt_authority::Table wbtAuth{trapAuth};
    std::map<uint64_t,Walker> wbtWalkers;std::map<uint64_t,WbtInfo> wbtInfo;std::set<uint64_t> wbtFollowed;
    std::map<uint64_t,uint64_t> wbtMineEntity,wbtPuppetEntity;
    std::optional<mod::btprobe::Native> wbtNative;bool wbtNativeTried=false,wbtPaused=false;
    uint64_t wbtPorter=0,wbtNoteAt=0,wbtTickedAt=0;
    struct WbtStat {uint64_t looks=0,claims=0,sleeps=0,wakes=0,forgotten=0,placed=0,hitsSaid=0,hitsApplied=0,refused=0;} wbtStat;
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
    struct WalkTold {bool mode=false,late=false;unsigned alerted=0,asleep=0,life=0,speed=0;uint64_t since=0;const uint8_t* config=nullptr;uint64_t from=0;};std::map<uint32_t,WalkTold> walkTold;
    std::function<bool(uint64_t,const mod::enemyposes::Place&)> leashTeleport;std::optional<mod::mulegoal::AwareApi> awareApi;bool leashTried=false;
    std::map<uint32_t,unsigned> leashMoves,leashPulls,walkNudges;
    bool walkStart=true;   // `walkstart on|off` (lab): spawnreg::unstick's walk first, else putThere alone
#ifndef MOD_FAKE_NETWORK
    void leashGroups(uint64_t now){
        namespace sr=mod::spawnreg;namespace sp=mod::spawners;namespace mg=mod::mulegoal;
        if(!sampler||now<leashAt)return;leashAt=now+sr::SteerEveryMs;
        ensureLeashApis();
        const auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        const auto porterAt=mod::puppet::transform(anchor.pose).position;const mg::Vec3 porter{porterAt[0],porterAt[1],porterAt[2]};
        const auto writable=mg::nativeWritable();const auto poke=mg::nativePoke();
        for(auto it=walkers.begin();it!=walkers.end();){auto g=spawnReg.groups().find(it->first);
            if(g==spawnReg.groups().end()||(g->second.state!=sr::State::Alive&&!(syncAuthority(g->second)&&bodiesKept(g->second,now)))){walkTold.erase(it->first);it=walkers.erase(it);}else ++it;}
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive)continue;
            const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            const std::string mode=g.p.options.get("move.mode");
            const std::string aware=g.p.options.get("target")=="none"?std::string("calm"):g.p.options.get("aware");   // target=none: asleep, as calm
            const bool hold=g.p.behaviour==sr::Behaviour::Hold,route=mode=="route",follow=mode=="follow";
            const int lifePct=g.p.options.number("life",100);
            const int speedPct=g.p.options.number("speed",100);
            const bool authority=syncAuthority(g);   // sync=authority: per member, this game's (its own AI) or a puppet
            const bool mirrored=!authority&&trapMirrored(g.p.owner);   // a convoy trap owned by another game: its places (trapsteer.h)
            if(!hold&&!route&&!follow&&aware=="normal"&&lifePct==100&&speedPct==100&&!mirrored&&!authority)continue;
            std::vector<std::pair<uint32_t,uint64_t>> actors;
            if(k->family==sr::Family::Mule){auto m=spawnMules.find(key);if(m!=spawnMules.end())for(const auto& b:m->second.batches)for(const auto& o:b.actors)actors.push_back({o.id,o.actor});}
            else for(auto id:g.members)for(const auto& o:warriorMade.owned)if(o.id==id)actors.push_back({o.id,o.actor});
            auto& ws=walkers[key];ws.resize(actors.size());
            auto& told=walkTold[key];if(!told.since)told.since=now;
            auto say=[&](const std::string& t){note(("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": "+t+"\n").c_str());};
            const double radius=g.p.options.number("move.radius",int(sr::LeashRingM)),engage=g.p.options.number("move.engage",0);
            const auto routeMode=sr::routeModeNamed(g.p.routeMode).value_or(sr::RouteMode::Loop);
            for(size_t i=0;i<actors.size();++i){
                auto& w=ws[i];const uint32_t aid=actors[i].first;const uint64_t a=actors[i].second;sr::Vec3 at{};uint8_t live=0;
                w.steering=w.engaged=false;
                if(!a||!sampler->read(a+sp::ActorLive,&live,1)||!live||!sampler->read(a+sp::ActorPosition,at.data(),24)||!std::isfinite(at[0]))continue;
                if(lpFreeSteer&&lpWatch&&std::find(lpWatch->actors.begin(),lpWatch->actors.end(),a)!=lpWatch->actors.end())continue;   // lpredirect free: its own AI only
                if(w.actor!=a){w=Walker{};w.actor=a;
                    if(!patrolPaths.forGroup(key)){
                        if(route)w.patrol=sr::routePatrol(g.p.route,routeMode,i,actors.size());
                        else if(hold)w.patrol=sr::holdLoop(sr::leashHome(g.p.at,i,actors.size()),radius);}}
                // life (%): the member's unit config swapped for the group's scaled copy (made from the first member's).
                if(lifePct!=100&&!w.life){w.life=true;uint64_t cfg=0;
                    if(sampler->read(a+sr::ActorUnitConfig,&cfg,8)&&cfg){
                        if(!told.config||told.from!=cfg){std::array<uint8_t,sr::UnitConfigSize> orig{};
                            if(sampler->read(cfg,orig.data(),orig.size())){lifeConfigs.push_back(sr::scaledUnitConfig(orig,float(lifePct)/100.f));told.config=lifeConfigs.back().data();told.from=cfg;}}
                        if(told.config){const uint64_t copy=uint64_t(told.config);float life=0,stamina=0;
                            std::memcpy(&life,told.config+sr::ConfigMaxLife,4);std::memcpy(&stamina,told.config+sr::ConfigMaxStamina,4);
                            poke(a+sr::ActorUnitConfig,&copy,8);poke(a+sr::ActorLife,&life,4);poke(a+sr::ActorStamina,&stamina,4);
                            ++told.life;say("life "+std::to_string(lifePct)+" %: "+std::to_string(told.life)+" of "+std::to_string(actors.size())+" member(s), life "+std::to_string(int(life))+", stamina "+std::to_string(int(stamina)));}}}
                // speed (%): the velocity multiplier of the member's ground movement component, once its entity exists.
                if(speedPct!=100&&!w.speed){uint64_t weak=0;int32_t n=0;uint64_t comps=0;
                    if(sampler->read(a+mg::ActorEntity,&weak,8)&&weak>mg::EntityBias){const uint64_t e=weak-mg::EntityBias;
                        if(sampler->read(e+mg::ComponentCount,&n,4)&&n>0&&n<=int32_t(mg::MaxComponents)&&sampler->read(e+mg::ComponentArray,&comps,8)&&comps)
                            for(int32_t c=0;c<n&&!w.speed;++c){uint64_t comp=0,vt=0;
                                if(!sampler->read(comps+8*uint64_t(c),&comp,8)||!comp||!sampler->read(comp,&vt,8)||vt!=sampler->base+sr::GroundMovementVtable)continue;
                                const float f=float(speedPct)/100.f;poke(comp+sr::MoveScale,&f,4);
                                w.speed=true;++told.speed;say("speed "+std::to_string(speedPct)+" %: "+std::to_string(told.speed)+" of "+std::to_string(actors.size())+" member(s)");}}}
                if(authority){const auto mk=trapMemberKey(key,i);
                    if(mk&&trapAuth.find(*mk)&&authorityAi(*mk,a,w,false,"SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": authority: member "+std::to_string(i),now))continue;}   // a puppet: tickPuppets places it
                if(!hold&&!route&&!follow&&aware=="normal")continue;
                const auto chain=mg::read(*sampler,sampler->base,a);
                // Awareness, once per member (the chain's component and AI the classes read).
                if(!w.aware&&awareApi&&chain.agree()&&chain.component&&*chain.component){w.aware=true;
                    if(aware=="alert"){awareApi->alert(*chain.component,anchor.entity);++told.alerted;
                        say("aware=alert: alerted "+std::to_string(told.alerted)+" of "+std::to_string(actors.size())+" for the porter");}
                    else if(aware=="calm"){awareApi->sleep(*chain.ai);w.asleep=true;++told.asleep;   // engage below wakes it (target=none: never)
                        say("aware=calm: asleep "+std::to_string(told.asleep)+" of "+std::to_string(actors.size())+(engage>0?" (wakes inside "+std::to_string(int(engage))+" m)":" (never wakes: no move.engage)"));}}
                if(aware!="normal"&&!w.aware&&!told.late&&now-told.since>10000){told.late=true;
                    say("aware="+aware+": a member has no AI to reach after 10 s ("+(awareApi?(chain.component&&*chain.component?"its AI links disagree":"no body or AI component yet: it is far, or not realized"):"the AI calls are unavailable")+")");}
                if(w.asleep){
                    if(engage>0&&g.p.options.get("target")!="none"&&std::hypot(at[0]-porter[0],at[1]-porter[1])<=engage&&awareApi&&chain.agree()){awareApi->wake(*chain.ai);w.asleep=false;
                        note(("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": a calm member woke (the porter inside "+std::to_string(int(engage))+" m)\n").c_str());}
                    else continue;}
                w.engaged=engage>0&&(hold||route)&&std::hypot(at[0]-porter[0],at[1]-porter[1])<=engage;
                if(w.engaged){w.nativeSince=0;w.leashed=false;continue;}   // engaged: its own AI (a hold too: move.engage frees it)
                if(!mirrored&&!follow&&(hold||route)){
                    if(auto* own=patrolPaths.forGroupMut(key)){namespace pp=mod::patrolpath;
                        if(!told.mode){told.mode=true;
                            say(std::string("mod-owned patrol path ")+(route?"route of "+std::to_string(own->points.size())+" nodes ("+g.p.routeMode+")"
                                :"hold loop of "+std::to_string(own->points.size())+" nodes r "+std::to_string(int(radius))+" m, leashed past "+std::to_string(int(radius+pp::LeashMarginM))+" m"));}
                        const auto mp=pp::readMemberPatrol(*sampler,sampler->base,a);
                        auto plog=[this](const std::string& row){note(row.c_str());};
                        // The forced destination's patrol on the path's own nodes, from the native node (one visit counter).
                        auto steerOn=[&]{return pp::steerPatrol(own->points,hold?sr::RouteMode::Loop:routeMode,hold?0:i,hold?1:actors.size(),mp.node);};
                        if(!w.nativeStalled){
                            if(own->once&&mp.activePath==own->address&&mp.node&&size_t(*mp.node)+1>=own->points.size()
                               &&std::hypot(at[0]-own->points.back()[0],at[1]-own->points.back()[1])<=sr::ArriveM){
                                if(patrolApi)patrolPaths.finishOnce(*sampler,key,aid,patrolGate(true),*patrolApi,plog);
                            }else if(mp.activePath!=own->address&&!own->onceFinished.count(aid)
                                     &&own->switchRetries[aid]<pp::MaxSwitchRetries&&patrolApi){
                                ++own->switchRetries[aid];
                                patrolPaths.assign(*sampler,key,aid,a,patrolGate(true),*patrolApi,plog);
                            }
                            if(!w.nativeSince)w.nativeSince=now;
                            // The stall check reads the game's patrol's own nodes: steering must not hide a dead patrol.
                            if(!own->onceFinished.count(aid)&&pp::nativeStalled(w.nativeSince,now,patrolVisits.nativeVisited(a))){
                                // Research unknown: a camp-less member may not enter the game's patrol at all. It keeps the
                                // path (torn down with the group) and walks by the forced destination from now on.
                                w.nativeStalled=true;w.leashed=false;++patrolStalls;w.patrol=steerOn();
                                say("member "+std::to_string(i)+" reached no node of the mod-owned patrol path in "+std::to_string((now-w.nativeSince)/1000)
                                    +" s ("+(patrolVisits.nativeVisited(a)?"no node transition":"no node read from the game's patrol")+", node "+(mp.node?std::to_string(*mp.node):std::string("unread"))+", path "+(patrolPaths.ownerLabel(mp).value_or("unread"))
                                    +"): forced-destination steering from node "+std::to_string(w.patrol.next)+" from now on");}}
                        pp::DriveIn in;in.ownsPath=true;in.hold=hold;in.stalled=w.nativeStalled;in.leashed=w.leashed;in.radius=radius;
                        in.fromHold=std::hypot(at[0]-g.p.at[0],at[1]-g.p.at[1]);
                        const auto d=pp::drive(in);
                        if(d.leashed&&!w.leashed){w.patrol=steerOn();
                            if(++leashPulls[key]%20==1)say("member "+std::to_string(i)+" "+std::to_string(int(in.fromHold))+" m from its hold point (past "
                                +std::to_string(int(radius+pp::LeashMarginM))+" m): steered back to node "+std::to_string(w.patrol.next)+" ("+std::to_string(leashPulls[key])+" so far)");}
                        w.leashed=d.leashed;
                        if(w.leashed)w.nativeSince=0;   // the stall clock starts again when the game's patrol has it back
                        if(d.drive==pp::Drive::Native)continue;}}   // native patrol walks our DSPatrolPath; the forced destination below when refused, stalled or leashed
                std::optional<sr::Vec3> target;
                if(mirrored){const auto mk=trapMemberKey(key,i);if(!mk)continue;
                    const auto mv=trapMirror.plan(*mk,at,now,mod::trapsteer::WalkM,mod::trapsteer::SnapM);
                    if(mv.what==mod::trapsteer::Do::None)continue;
                    if(mv.what==mod::trapsteer::Do::Snap&&leashTeleport){mod::enemyposes::Place p;p.position=mv.to;p.rotation={1,0,0,0,1,0,0,0,1};
                        if(leashTeleport(a,p)&&++trapSnaps%20==1)note(("TRAPSTEER group "+std::to_string(key)+" "+g.p.kind+": a member "+std::to_string(int(mv.error))+" m off the owner's put there ("+std::to_string(trapSnaps)+" so far)\n").c_str());
                        continue;}
                    target=mv.to;}
                else if(follow)target=sr::followTarget(porter,i,actors.size());
                else if(hold||route){const size_t before=w.patrol.next;target=w.patrol.target(at);w.steering=target.has_value();
                    if(w.patrol.next!=before)patrolVisits.steered(a,int32_t(before));}   // a node reached by steering: the same counter
                if(!target)continue;
                if(!told.mode){told.mode=true;
                    say(follow?"following the porter (a "+std::to_string(int(sr::FollowRingM))+" m ring)":route?"route of "+std::to_string(g.p.route.size())+" points ("+g.p.routeMode+")"
                        :"hold loop of "+std::to_string(sr::HoldNodes)+" nodes r "+std::to_string(int(radius))+" m round each home");}
                const auto why=mg::steer(*sampler,sampler->base,chain,at,porter,*target,true,writable,poke);
                if(why.empty()){w.refusedSince=0;++w.forced;}
                else if(why!=mg::Pending&&why!=mg::NearPorter&&!w.refusedSince)w.refusedSince=now;
                const double off=std::hypot(at[0]-(*target)[0],at[1]-(*target)[1]);
                // Walk first (spawnreg::unstick): a member that stands is switched onto its group's own path so the game
                // starts a walk the forced destination can redirect; put there only as the last resort.
                sr::UnstickIn un;un.offM=off;un.refused=!why.empty()&&why!=mg::Pending;un.nearPorter=why==mg::NearPorter;un.nudged=w.nudged;un.ownPatrol=walksOwnPath(g);
                un.refusedSince=w.refusedSince;un.lastNudgeMs=w.lastNudge;un.nowMs=now;
                un.canNudge=walkStart&&patrolGate(true).lab&&(patrolPaths.forGroup(key)||patrolPaths.fallbackReason(key).empty())&&(patrolApi||ensurePatrolApi());
                const auto u=sr::unstick(un);
                if(u==sr::Unstick::Release){
                    if(patrolApi&&patrolPaths.release(*sampler,key,aid,patrolGate(true),*patrolApi))w.nudged=false;}
                else if(u==sr::Unstick::Nudge){w.lastNudge=now;
                    const uint64_t own=ensureGroupPatrolPath(key,g,k->family!=sr::Family::Mule,*target);   // a group with no patrol of its own: a loop round this target
                    auto plog=[this](const std::string& row){note(row.c_str());};
                    if(own&&patrolPaths.assign(*sampler,key,aid,a,patrolGate(true),*patrolApi,plog)){++w.nudges;w.nudged=!walksOwnPath(g);   // the path is not its patrol: released on arrival
                        if(++walkNudges[key]%20==1)say("member "+std::to_string(i)+" "+std::to_string(int(off))+" m off its "+(follow?"porter":route?"route":"hold loop")
                            +" and standing ("+why+"): switched onto the group's path to start a walk ("+std::to_string(walkNudges[key])+" so far)");}}
                else if(u==sr::Unstick::PutThere&&leashTeleport){
                    mod::enemyposes::Place p;p.position=*target;p.rotation={1,0,0,0,1,0,0,0,1};
                    if(leashTeleport(a,p)){w.refusedSince=0;++w.puts;
                        if(++leashMoves[key]%20==1)
                            note(("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": a member "+std::to_string(int(off))+" m off its "+(follow?"porter":route?"route":"hold loop")+" and not taking the forced destination ("+why+"): put there ("+std::to_string(leashMoves[key])+" so far)\n").c_str());}}}}
    }
    // sync=authority's puppets (authority.h): each copy of another game's member placed toward the authority's place
    // (trapsteer::Mirror::where, carried forward by its speed) in small steps every PuppetEveryMs, its AI asleep.
    // `authority [tag K]` / `authority give tag K [member M] PLAYER|me|auto` (lab, authority.h): each sync=authority
    // member's authority, and the pin.
    void runAuthority(const mod::authority::Ask& a){
        size_t n=0;
        for(const auto& [key,g]:spawnReg.groups()){
            if(!syncAuthority(g)||(a.tag&&g.p.owner!=mod::spawnreg::ownerOfTag(*a.tag)))continue;
            auto ws=walkers.find(key);const size_t count=ws!=walkers.end()?ws->second.size():g.p.count;
            for(size_t i=0;i<count;++i){const auto mk=trapMemberKey(key,i);if(!mk)continue;
                if(a.member&&mod::trapsteer::keyMember(*mk)!=*a.member)continue;
                if(a.give)trapAuth.pin(*mk,a.me?config.playerId:a.player);
                const auto* e=trapAuth.find(*mk);const Walker* w=ws!=walkers.end()&&i<ws->second.size()?&ws->second[i]:nullptr;
                std::ostringstream o;o<<"AUTHORITY "<<g.p.owner<<" group "<<key<<" "<<g.p.kind<<" member "<<mod::trapsteer::keyMember(*mk)<<" key 0x"<<std::hex<<*mk<<std::dec;
                if(!e)o<<" untracked";
                else o<<" player "<<e->player<<" epoch "<<int(e->epoch)<<" mine "<<(e->player==config.playerId?"yes":"no")<<" handovers "<<e->handovers<<" claims "<<e->claims
                    <<" pin "<<(e->pin?std::to_string(e->pin):std::string("-"))<<" heard_ms "<<(mod::nowMs()-e->heardAt);
                if(e){o<<std::fixed<<std::setprecision(2);for(const auto& [p,th]:e->threats){const double t=trapAuth.threatOf(*mk,p,mod::nowMs());if(t>0.005)o<<" threat_p"<<p<<" "<<t;}
                    if(const auto* h=hitActors.count(*mk)?&hitActors.at(*mk):nullptr;h)if(const auto v=readVitals(h->actor))o<<" cond "<<mod::enemyhit::conditionName(v->cond)<<" life "<<v->life<<"/"<<v->full;}
                if(const auto v=engageView(*mk))o<<" engaged "<<v->engaged<<" noticed "<<v->noticed<<" suspicion "<<std::fixed<<std::setprecision(2)<<v->suspicion;
                if(w)o<<" puppet "<<(w->puppet?"yes":"no")<<" asleep "<<(w->slept||w->asleep?"yes":"no")<<" steps "<<w->puppetSteps<<" snaps "<<w->puppetSnaps<<" sleeps "<<w->sleeps<<" wakes "<<w->wakes;
                else o<<" walker none";
                o<<(a.give?" (pinned)":"")<<"\n";note(o.str().c_str());++n;}}
        note(("AUTHORITY "+std::to_string(n)+" member(s), this game player "+std::to_string(config.playerId)+", poses ignored "+std::to_string(trapAuth.ignored)+", able "+(ownAble()?"yes":"no")+(ableOverride>=0?" (lab override)":"")+"\n").c_str());
    }
#endif
    // Multi-Sam targeting, lab tooling (multitarget.h): `targetinfo [N]` reads the porter (body 0), the N nearest other-
    // player bodies and the AI of the nearest walking groups; `aitarget GROUP BODY` (EXPERIMENTAL) alerts every member
    // of registry group GROUP for body BODY of the last targetinfo, the minds logged again 1 s and 5 s after.
    std::vector<mod::multitarget::Target> targetBodies;
    struct AiTargetWatch {uint32_t group=0;size_t body=0;std::vector<uint64_t> members;uint64_t at1=0,at5=0;};std::optional<AiTargetWatch> aiTargetWatch;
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
    mod::uiprobe::Lab uiProbe;
    mod::uiprobe::Frame uiProbeFrame();
    void runUiProbe(const mod::uiprobe::Command&,bool gameContext);
    void tickUiProbe(bool gameContext);
    // `perceive off|on` (lab, game thread): the nearest live walking group's members stop (off) or start again (on)
    // perceiving players and cargo with their visual sensor. Each MULE's sensor list (AI +0x3ad8 * +0x40: int count, int
    // capacity, items; each item's first dword an id the filter 0x2521960 looks for: 1 player, 4 cargo) has its 1 and 4
    // rewritten to ids no stimulus has (0x40000001, 0x40000004), and back. For a puppet that walks (authority.h).
    void runPerceive(bool on,bool gameContext);
    // `dummyai on|off` (lab, game thread, PROBE ONLY): the IsDummyAi byte of the nearest walking group's AI resource
    // (*(AI+0x40)+0xb8; the AI update 0x22ed320 then runs only 0x25bfaa0: no sensors, knowledge, planner or combat).
    // The resource is SHARED by every AI of the kind: this flips it for all of them until `dummyai off`.
    void runDummyAi(bool on,bool gameContext);
    // `seqflag on|off` (lab, game thread, PROBE ONLY): bit 0x1000 of the nearest walking group's actors at +0x124 and
    // +0xea8, the bits the game's 0x2b2fa40 sets for a MULE in a sequence (research/multi-sam-authority.md).
    void runSeqFlag(bool on,bool gameContext);
    void runTargetInfo(uint32_t n);
    void runAiTarget(const mod::multitarget::Ask& ask,bool gameContext);
    // Per-AI local-player redirect, lab (lpredirect.h, research/multi-sam-authority.md): `lpredirect GROUP|last BODY`
    // makes every member of a registry group ask for body BODY of the last targetinfo whenever its AI, actor or MULE
    // components look up the local player; `lpredirect off`; `lpredirect` prints the counters. The stand-in Players are
    // refreshed each tick; members' distances to the porter and the body are logged 1, 5, 10 and 20 s after.
    struct LpStandin {uint64_t body=0;uint8_t* block=nullptr;};
    uint8_t* lpActorBlock=nullptr;size_t lpActorCopied=0;uint64_t lpActorBody=0;   // the porter's GameActor copy for the body (lpredirect actor on)
    bool lpSwap=false;uint64_t lpSwaps=0;   // lpredirect swap on: AI+0x30 list entries naming the porter written as the body
    bool lpFreeSteer=false;   // lpredirect free on: the watched group's members are not steered by leashGroups (their own AI)
    std::vector<LpStandin> lpStandins;
    struct LpWatch {uint32_t group=0;uint64_t body=0,standin=0,since=0,registerAt=0;bool redirect=false;std::vector<uint64_t> actors;unsigned told=0;};std::optional<LpWatch> lpWatch;
    uint64_t lpRealPlayer();
    std::optional<std::array<double,3>> lpPlace(uint64_t entity);
    void runLpRedirect(const mod::lpredirect::Ask& ask);
    // `lpredirect seen`: for each slot, the sampled `this` values that lie inside a registered key's object (key + off)
    // or hold a pointer to one in their first 0x400 bytes (this + off = key); the counts of the rest.
    void lpSeen();
    // `lpredirect scan`: every qword in a watched member's AI (0x6000 bytes), actor (0x2000), entity (0x1000) and each
    // component (0x600) that holds the porter: his entity (or + 0x20), his GameActor, the real Player or its status block.
    void lpScan();
    // Every member's actor, entity and AI as keys of the watched group's stand-in (members realized later join).
    void lpRegister();
    void tickLpRedirect(uint64_t now);
    void tickAiTargetWatch(uint64_t now);
    // Enemy perception lab (perception.h, research/enemy-perception.md): `perc ...` reads and reversible writes (the
    // notice filter, the no-perception mute, a body's timed visual stimulus, which tickPerception makes again each second).
    mod::perception::StimState percStim;uint8_t* percResource=nullptr;
    void runPerception(const mod::perception::Ask& a,bool gameContext);
    void tickPerception(uint64_t now);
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
    bool spawnModeOn=false,spawnModeTold=false,spawnModeLab=false,spawnModeFreeing=false;uint64_t spawnModeAt=0,spawnModePorter=0,spawnModeOffAt=0;double spawnModeMb=0,spawnModeOffMb=0;std::vector<std::string> spawnModeKinds;
    static double processMb();
#ifndef MOD_FAKE_NETWORK
    void tickSpawnMode(uint64_t now){
        bool job=false;
        if(jobGlue)if(const auto* r=jobGlue->runner())job=r->state()==mod::jobs::State::Running||r->state()==mod::jobs::State::Suspended||r->state()==mod::jobs::State::Held||r->state()==mod::jobs::State::Ready;
        const auto l=spawnLook();const auto going=worldGoing();
        const bool world=l.loaded&&!going.first&&!going.second&&l.porter;
        // The Strandbox counts while it is shown or a draft is open (its key, F6 by default, is a keyboard key read with
        // the mod's key reader: it needs config strandbox, and a pad script's controller input does not press it), and
        // `spawnmode on` holds the mode without it (the lab's and the tests').
        const bool open=editor&&(editor->shown()||editor->active());
        const bool want=(config.spawnPreload||spawnModeLab)&&config.puppetProbe&&!cargoCommand.empty()&&(open||job||spawnModeLab)&&world&&(!spawnModeOn||l.porter==spawnModePorter);
        if(want&&!spawnModeOn){
            spawnRegSetup();spawnModeOn=true;spawnModeTold=false;spawnModeAt=now;spawnModePorter=l.porter;spawnModeMb=processMb();spawnModeKinds.clear();
            spawnFront.holdPool(config.spawnPool);bossFront.poolHeadroom(config.spawnBossPool);bossPoolAsk=std::max(bossPoolAsk,config.spawnBossPool);
            size_t n=0;const size_t all=mod::spawnkinds::count();
            for(size_t i=0;i<all;++i){const auto* k=mod::spawnkinds::at(i);if(!k||!mod::spawnkinds::ready(*k))continue;
                if(const auto b=mod::bossapi::kindNamed(k->name)){if(*b==mod::bossapi::Kind::Ghost)continue;bossFront.hold(*b);spawnModeKinds.push_back(k->name);++n;}
                else if(spawnFront.hold(k->name)){spawnModeKinds.push_back(k->name);++n;}}
            std::ostringstream o;o<<std::fixed<<std::setprecision(0)<<"SPAWNMODE on ("<<(spawnModeLab?"spawnmode on":job?"a job":"the Strandbox")<<"): "<<n<<" kinds' files loading, pools "<<config.spawnPool<<" (humans) and "
                <<config.spawnBossPool<<" (catchers); MULEs, Demens and BTs are resident or stream with their group; memory "<<spawnModeMb<<" MB\n";note(o.str().c_str());}
        else if(!want&&spawnModeOn){
            spawnFront.releaseHolds();bossFront.releaseHolds();spawnModeOn=false;spawnModeFreeing=world;spawnModeOffAt=now;spawnModeOffMb=processMb();
            std::ostringstream o;o<<std::fixed<<std::setprecision(0)<<"SPAWNMODE off"<<(world?"":" (a world change)")<<": giving every idle load back (the sharers of a unit first); memory "<<processMb()<<" MB\n";note(o.str().c_str());}
        if(spawnModeFreeing&&!spawnModeOn){   // every load of the mode given back (the sharers first, then their owners)
            std::vector<std::string> left;
            for(const auto& name:spawnModeKinds){if(const auto b=mod::bossapi::kindNamed(name)){if(bosses.hasLoad(*b))left.push_back(name);}else if(spawnReg.hasLoad(name))left.push_back(name);}
            if(left.empty()||now-spawnModeOffAt>120000){spawnModeFreeing=false;const double mb=processMb();std::ostringstream o;o<<std::fixed<<std::setprecision(0);
                if(left.empty())o<<"SPAWNMODE off: everything given back in "<<(now-spawnModeOffAt)<<" ms, memory "<<spawnModeOffMb<<" -> "<<mb<<" MB\n";
                else{o<<"SPAWNMODE off: "<<left.size()<<" load(s) still held after 120 s:";for(auto& n:left)o<<" "<<n;o<<"; memory "<<mb<<" MB\n";}
                note(o.str().c_str());}}
        if(spawnModeOn&&!spawnModeTold){
            size_t in=0;for(const auto& name:spawnModeKinds){if(const auto b=mod::bossapi::kindNamed(name))in+=bosses.loaded(*b);else in+=spawnReg.loaded(name);}
            if(in==spawnModeKinds.size()||now-spawnModeAt>120000){spawnModeTold=true;const double mb=processMb();
                std::ostringstream o;o<<std::fixed<<std::setprecision(0)<<"SPAWNMODE preloaded "<<in<<" of "<<spawnModeKinds.size()<<" kinds in "<<(now-spawnModeAt)<<" ms; memory "<<spawnModeMb<<" -> "<<mb<<" MB (+"<<(mb-spawnModeMb)<<")\n";note(o.str().c_str());}}
    }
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
    void bodyLeave(uint64_t entity){
        namespace bt=mod::bosstrap;namespace lv=mod::bosstrap::leave;
        if(!entity||!sampler)return;
        const auto t=bt::bodyEntity(*sampler,entity);
        if(t.gone)return;
        if(!t.refused.empty()){note(("SPAWN catcher body "+bt::hexText(entity)+" left to the game: "+t.refused+"\n").c_str());return;}
        std::array<uint8_t,16> got{};uint64_t world=0,vtable=0,remove=0;const uint64_t B=sampler->base;
        sampler->read(B+lv::RemoveEntity,got.data(),16);sampler->read(B+lv::WorldSlot,&world,8);
        if(world&&sampler->read(world,&vtable,8)&&vtable)sampler->read(vtable+lv::WorldRemove,&remove,8);
        if(const auto no=bt::removalPins(B,got,world,vtable,remove);!no.empty()){note(("SPAWN catcher body "+bt::hexText(entity)+" left to the game: "+no+"\n").c_str());return;}
        reinterpret_cast<void(*)(uint64_t)>(B+lv::RemoveEntity)(entity);
        uint64_t flags=0;sampler->read(entity+lv::EntityFlags,&flags,8);
        note(("SPAWN catcher body "+bt::hexText(entity)+" taken out of the world: "+((flags&lv::Removed)?"removed":(flags&lv::InWorld)?"STILL IN THE WORLD":"queued for the world's next pass")+"\n").c_str());}
    void titanLeave(uint64_t entity){
        namespace bt=mod::bosstrap;namespace lv=mod::bosstrap::leave;
        if(!entity||!sampler)return;
        const auto t=bt::titanEntity(*sampler,entity);
        if(t.gone){note(("SPAWN titan entity "+bt::hexText(entity)+" is out of the world already\n").c_str());return;}
        if(!t.refused.empty()){note(("SPAWN titan entity "+bt::hexText(entity)+" left in the world: "+t.refused+"\n").c_str());return;}
        std::array<uint8_t,16> got{};uint64_t world=0,vtable=0,remove=0;const uint64_t B=sampler->base;
        sampler->read(B+lv::RemoveEntity,got.data(),16);sampler->read(B+lv::WorldSlot,&world,8);
        if(world&&sampler->read(world,&vtable,8)&&vtable)sampler->read(vtable+lv::WorldRemove,&remove,8);
        if(const auto no=bt::removalPins(B,got,world,vtable,remove);!no.empty()){
            note(("SPAWN titan entity "+bt::hexText(entity)+" left in the world: "+no+"\n").c_str());return;}
        reinterpret_cast<void(*)(uint64_t)>(B+lv::RemoveEntity)(entity);
        note(("SPAWN titan entity "+bt::hexText(entity)+" (component "+bt::hexText(t.component)+", children "+bt::hexText(t.children[0])+" "+bt::hexText(t.children[1])+" "+bt::hexText(t.children[2])
              +") taken out of the world: "+bt::leftWorld(*sampler,t)+"\n").c_str());}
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
    uint64_t crowdNotedAt=0,crowdWorstUs=0,crowdSumUs=0,crowdTicks=0,crowdTickAt=0,crowdGapWorstMs=0;
    // Other players (others.h), presence only: a body each, besides the one partner. Config `others` is the most there
    // may be (0 = off). Through the relay's broadcast mode (`crowd`, crowd.h: one client for everybody); `others` is that
    // Crowd, and everything past the transport uses it.
    std::unique_ptr<mod::others::Players> others;mod::crowd::Crowd* crowd=nullptr;mod::others::Plan othersPlan;uint64_t othersNotedAt=0;std::array<size_t,4> othersNoted{{~size_t(0),0,0,0}};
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
#ifndef MOD_FAKE_NETWORK
    SOCKET relaySocket=INVALID_SOCKET;
#endif
    bool relayOnline=false;uint64_t relayIn=0,relayOut=0,relayNotedAt=0;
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
    void tickOthers(const mod::puppet::Anchor& anchor,bool event,uint64_t now);
    // The porter's visible gear on the partner's own body (gear.h); config partner_gear or puppet.gear "on <stamp>".
    // One mirror per body (gear.h, Mirrors): key 0 is the partner's own body, a player's id another player's body
    // (config others_gear: what that player wears, as that player sent it).
    std::filesystem::path gearCommand;std::unique_ptr<mod::gear::Mirrors> gears;bool gearOn=false;uint64_t gearPorter=0;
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
    // Where the copy of a backpack is (the cases hang on it). The fake world's copies have no place of their own: the body's.
    mod::Pose packPose(uint64_t pack,uint64_t body);
    uint32_t gearChurnMode=0,gearChurnLeft=0;uint64_t gearChurnAt=0;
    // The partner's own gear (gear.h, CARGO type 7): what they show, and what this porter shows sent to them.
    // The partner's outfit (outfit.h, CARGO type 8): their enabled art parts, and this porter's sent to them.
    std::optional<mod::outfit::Parts> partnerParts;mod::outfit::Sender outfitTx;uint64_t outfitAt=0;
    std::optional<mod::gear::WornSet> partnerWorn;mod::gear::WornReceiver wornRx;mod::gear::WornSender wornTx;uint64_t wornReadAt=0;
    // Read-only vehicle diagnostics. No changes to presence or actor control (vehicle.h).
    std::filesystem::path vehicleCommand;std::unique_ptr<mod::vehicle::Monitor> vehicleMonitor;
    // Optional environment sampling and host time setter. Only the verified callback can call the export.
    std::filesystem::path environmentCommand;std::unique_ptr<mod::environment::Reader> environmentReader;
    std::unique_ptr<mod::environment::Sync> environmentSync;uint64_t environmentReadAt=0,environmentApplyAt=0;bool environmentSend=false;std::string environmentLastRow;
    std::unique_ptr<mod::weather::Share> weatherShare;std::optional<float> hostRain;uint64_t hostRainAt=0;   // guest: shared rain
    std::function<void(uint64_t,const mod::puppet::Transform&)> cargoPlace;   // record address, new place (research H7b)
    std::function<void(uint32_t)> cargoGive,cargoDelete;std::function<void(uint8_t,const mod::puppet::Transform&,bool)> construct;std::function<uint32_t(uint8_t,const mod::puppet::Transform&,const std::vector<uint16_t>&)> constructRequest;std::function<bool(uint64_t,unsigned,bool)> partToggle;
    std::function<void(const std::array<float,4>&,const std::array<float,4>&,const mod::puppet::Transform&,bool,bool,bool)> unconstruct;
    std::function<void()> continueLastSave;mod::AutoContinue autoContinue;bool autoNoted=false,continueAgain=false;
    std::function<bool()> gameEvent;bool inEvent=false;uint64_t eventOverAt=0;std::atomic<bool> fakeEvent{false};
    // Shared cargo (cargo.h): placements read from the game's cargo map go to the partner; theirs are created here.
    mod::cargo::Sync cargoSync;uint64_t cargoReadAt=0,cargoManagerSlot=0,cargoManagerVtable=0,cargoSent=0,cargoMade=0,cargoTaken=0,cargoRemoved=0;
    uint64_t cargoFullAt=0;unsigned cargoLimit=mod::cargo::FirstRecords;   // a full record scan every 4 s, quick scans up to its mark
    bool cargoIdsSet=false;
    // The game's creator of an order's cargo, for the story cases (orderload.h).
    std::function<bool(const mod::orderload::Case&)> orderCaseCreate;bool orderCaseTried=false;
    void needOrderCaseCreate();
    void tickCargo(uint64_t now);
    // --- Map markers (marker.h): the partner on the map and pings. OFF until `puppet.marker` arms it for this process.
    // --- The partner's vehicle (ride.h): opt-in (partner_vehicle, or `puppet.ride on`). `lead K` is a one-copy test: the
    // vehicle of kind K drives 8 m ahead of this porter as if a partner rode it.
    std::filesystem::path rideCommand;std::unique_ptr<mod::ride::PartnerVehicle> ride;bool rideOn=false,rideConfigDone=false;
    uint8_t rideLead=0;uint64_t ridePorter=0;bool rideHideRider=false;   // test: `rider` hides the body while its vehicle is drawn
    std::function<void(uint64_t,const mod::puppet::Transform&)> rideTeleport;   // lab test: `goto X Y Z` (game axes)
    void makeRide();
    // Riding along on the partner's truck (passenger.h).
    // This porter's own vehicle, as the provider last saw it (game axes): where a partner riding along is held.
    struct LocalVehicle { bool riding=false; uint8_t kind=0; std::array<double,3> position{}; std::array<float,9> rotation{}; uint64_t at=0; uint64_t entity=0; };
    LocalVehicle localVehicle;bool partnerAboard=false;mod::puppet::FloatVariable restVar;bool localResting=false;
    // The porter's own animation controls (controls.h): read every frame, sent beside presence; echo keeps its own.
    mod::controls::Binding controlBinding;mod::controls::Gather controlGather;bool echoOwn=false;uint64_t controlEntity=0;std::atomic<uint64_t> frameSamples{0};
    // Every game frame between ticks (mod_game_thread_frame): the porter's controls only, so that a one-frame pulse is
    // seen. Reads only; the porter of the last tick (readPorter checks the manager still belongs to it).
    // Its own lock (the runtime's is held by the network thread every few milliseconds); the tick says whether it is wanted.
    std::mutex controlsLock;std::atomic<bool> controlsWanted{false};
    std::atomic<uint64_t> gameFrames{0},gameFramesAt{0};
    bool sampleControls();
    mod::carryplace::SlotCache handSlots;uint8_t handsNoted=0;
    std::vector<mod::carryplace::Placed> partnerHands;
    // Floating carriers (carts.h): the partner's towed carts made here, and what this porter tows.
    mod::carts::Display cartDisplay;std::optional<mod::carts::Api> cartApi;bool cartTried=false;size_t cartsNoted=0,partnerCartsNoted=0;
    // The world those displays' actor ids belong to: a load, a Game Over or another porter/actor manager forgets them
    // without removal (the game may reuse an id for an unrelated cart); inside one world they are removed normally.
    mod::carts::World cartWorld;void forgetCartsAtWorldChange();
    std::vector<mod::wheels::Joint> partnerJoints;uint16_t partnerSkeleton=0;bool wheelsReadNoted=false,wheelsWriteNoted=false;   // the partner's wheels (tickRide)   // the cases in the partner's hands, relative to his root (tickStack)
    std::deque<std::pair<uint64_t,ds::Animation>> echoControls;std::array<uint8_t,ds::AnimationBoolBytes> echoLast{};bool echoHave=false;
    std::function<void(uint64_t,const mod::puppet::Transform&)> keepOut;uint64_t keptOutNoted=0;
    mod::passenger::Rider rider;mod::passenger::Api passengerApi;bool passengerTried=false;mod::marker::KeyEdge passengerEdge;std::optional<std::array<float,3>> seatTest;std::optional<mod::passenger::Seat> heldSeat;uint64_t seatedAt=0;   // heldSeat: a `place` seat being ridden (moved every frame)uint64_t seatedAt=0;
    // A rider held at a place (the bike): the place follows the display vehicle. Every tick and every frame between.
    uint64_t heldPorter=0;
    std::array<double,3> seatTarget{};bool seatMoved=false;   // where the held rider was last put, and whether the game took it
    void movePassenger();
    // rider_pose (passenger.h Pose): the game's riding controls are on this porter while he rides along.
    bool riderSeated=false;float riderType=0;mod::passenger::Height riderHeight;
    struct RideCounts { unsigned seated=0,stood=0,reseats=0,setDowns=0,setDownTries=0,lastResorts=0,keptOut=0,pushes=0,pushRefused=0; std::array<double,3> setDownAt{}; };
    RideCounts rideCount;std::array<double,3> riderHere{};uint64_t keptOutOthersAt=0,pushedAt=0;
    std::function<bool(uint64_t,const mod::puppet::Transform&)> placeVehicle;bool placeVehicleTried=false;
    void seatRider(uint64_t porter,uint8_t kind);
    void standRider(uint64_t porter);
    // Moving this porter: the game's player teleport with its ground placement (ground) or exactly. The fake world moves
    // its own porter.
    bool movePorter(const mod::puppet::Transform& t,bool ground);
    // Set down beside the vehicle with a ground check (passenger.h setDownPlaces): each place with the game's ground
    // placement and read back; the first that stands on ground near the vehicle's height is kept, else the last resort
    // (beside him at the vehicle's own height, exactly).
    void setDownBeside(const std::optional<mod::puppet::Transform>& vehicle,uint8_t kind,const std::optional<mod::puppet::Transform>& here,uint64_t porterEntity);
    // Kept at the seat's height (passenger.h Height): a `place` seat's rider found off it is moved there exactly and held again.
    void keepSeatHeight(const mod::puppet::Anchor& anchor,const std::optional<mod::puppet::Transform>& here,const std::optional<mod::puppet::Transform>& at,uint8_t kind,uint8_t mover,uint64_t now);
    void tickPassenger(const mod::puppet::Anchor& anchor,bool connected,uint64_t now);
    uint64_t passengerParent=0;uint8_t passengerSeen=0xff;
    std::string passengerTest(const std::string& args,const mod::puppet::Anchor& anchor);
    void watchPassenger(const mod::puppet::Anchor& anchor);
    // `goto`: where it asked to be, watched for a while after (join.h liftedOff).
    mod::puppet::Transform gotoAsked{};uint64_t gotoUntil=0;std::function<void(uint64_t,const mod::puppet::Transform&)> gotoExact;
    void watchGoto(uint64_t now);
    void tickRide(const mod::puppet::Anchor& anchor,uint64_t now);
    // --- The partner's carried cargo drawn on the partner body (cargo_stack.h): with carry_visual, from the partner's
    // carry summary (backpack slot); `puppet.ride` "stack N" / "stack auto" / "stack off" / "stack at ..." test it.
    // One stack per body (cargo_stack.h, Stacks): key 0 is the partner's, a player's id another player's (config
    // others_carry: the nearest N others who carry something and whose body wears a copy of the backpack).
    std::unique_ptr<mod::stack::Stacks> stacks;mod::others::Nearest othersNearest;
#ifdef MOD_FAKE_NETWORK
    struct FakeCase {uint32_t item=0;std::array<double,3> at{};};std::map<uint64_t,FakeCase> fakeCases;uint64_t fakeCaseNext=0x50000000;
#endif
    bool stackTried=false;Background<mod::stack::Api> stackJob;int stackTest=-1;uint64_t stackPorter=0;
    std::optional<mod::stack::Layout> stackLayout;
    // Where each case sits (carry_place.h): this porter's go out measured from his backpack; the partner's are drawn
    // at the same places on the copy of the backpack the body wears.
    mod::carryplace::Sender placeTx;mod::carryplace::Receiver placeRx;std::optional<std::vector<mod::carryplace::Placed>> placeShown;
    mod::carryplace::Sender cartPlaceTx{mod::carryplace::CartWireType};mod::carryplace::Receiver cartPlaceRx{mod::carryplace::CartWireType};std::optional<std::vector<mod::carryplace::Placed>> cartPlaceShown;uint64_t cartPlaceReadAt=0;
    uint64_t ownBackpack=0,placeReadAt=0,placeSent=0;
    static std::vector<mod::stack::Item> backpackItems(const std::optional<mod::carry::Summary>& s);
    void tickStack(uint64_t body,const mod::puppet::Anchor& anchor);
    // What the partner's body carries now (the partner path as it was; `load` stays not permitted when nothing is to show).
    void partnerLoad(uint64_t body,mod::stack::Load& load);
    // --- Likes for the partner (likes.h): opt-in partner_likes. L sends one like (at most one per 1.5 s); a like that
    // arrives is given to this porter the game's way (at most one a second, ten a minute).
    std::vector<ds::CargoEvent> likeIn;mod::likes::Sender likeTx;mod::likes::Receiver likeRx;mod::marker::KeyEdge likeEdge;
    std::optional<mod::likes::Api> likesApi;bool likesTried=false;Background<mod::likes::Api> likesJob;uint64_t likesSent=0,likesGiven=0;
    void tickLikes(uint64_t now);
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
    // only touched inside the HUD update (uiprobe::hudTapOn calls storyTap there). Fake builds apply from the tick and record.
    std::unique_ptr<mod::hudtext::Panel> storyStrip,storyBoard,storyHand,storyVote;
    bool storyPanelTried=false,storyPanelUp=false;std::string storyPanelWhy;uint64_t storyPanelAt=0;
    mod::storypanel::Facts storyFacts;bool storyStripWanted=false,storyBoardWanted=false,storyHandWanted=false,storyVoteWanted=false;uint64_t voteDecidedAt=0;bool voteDecidedSeen=false;bool terminalNow=false;std::string storyCardsWhy;uint64_t storyPanelSets=0;int storyLookNotes=0;std::atomic<bool> storyLookFound{false};
    std::atomic<uint64_t> storyLogic{0},storyCanvas{0},storyTaps{0};
    std::shared_ptr<mod::uiprobe::Native> storyNative;
    // The mod status screen (modstatus.h, config status_screen): a panel on the same HUD tap as the story display, opened by the key.
    std::unique_ptr<mod::hudtext::Panel> statusPanel;mod::modstatus::Screen statusScreen;std::vector<mod::modstatus::Page> statusPages;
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
    // --- Shout, scan and vitals for the partner (signals.h). Each key covers both directions: what this porter does
    // is sent, and what the partner does is shown. `puppet.ride` "voice N", "pulse" and "vitals" try one piece alone.
    std::vector<ds::CargoEvent> signalIn;mod::signals::EventSender signalTx;mod::signals::EventReceiver signalRx;
    mod::signals::VitalsSender vitalsTx;mod::signals::VitalsReceiver vitalsRx;mod::signals::LabelPacer tagPacer;
    std::optional<mod::signals::VoiceApi> voiceApi;std::optional<mod::signals::PulseApi> pulseApi;bool voiceTried=false,pulseTried=false;
    Background<mod::signals::VoiceApi> voiceJob;Background<mod::signals::PulseApi> pulseJob;
    uint64_t signalBody=0,signalReadAt=0,vitalsReadAt=0;int voiceTest=-1;bool pulseTest=false,vitalsTest=false,scanNoted=false;
    mod::puppet::FloatVariable unbalanceVar,overVar;mod::signals::Vitals vitalsNoted;
    bool playVoice(unsigned index,const char* why);
    bool showPulse(const char* why);
    void tickSignals(uint64_t now);
    // --- A private online server (online.h): opt-in `online_server`. The game's sign-in address is pointed at it as
    // soon as the image is checked, and the game is asked to sign in while its login task is idle.
    std::optional<mod::online::Api> onlineApi;bool onlineTried=false,onlinePointed=false;Background<mod::online::Api> onlineJob;
    mod::online::Requester onlineAsk;mod::online::Resumer onlineResume;mod::online::State onlineSeen;
    mod::vitals::Reporter vitalsReport;mod::vitals::State vitalsSeen;uint64_t vitalsAt=0;uint16_t vitalsFlags=0;bool partnerLaid=false;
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
    void tickServerWorld(uint64_t now);
    void receivedPatch();
    void tickReceived();
    // --- What other players build, at once (livebuild.h): with build_received, while signed in to the server, its
    // `…/coop/built` is read on a thread of its own and, once a second on the game thread, what is missing near the
    // porter is asked of the game's construction queue with the server's online id; what was removed is taken down.
    std::unique_ptr<mod::livebuild::Reader> liveReader;mod::livebuild::Plan livePlan;
    std::function<uint32_t(uint8_t,const mod::puppet::Transform&,const std::string&,const std::array<float,4>*)> constructServed;bool liveTried=false;
    uint64_t liveStepAt=0,liveBuilt=0,liveRemoved=0;unsigned liveTwice=0;
    std::function<bool(uint64_t,const void*,size_t)> liveWrite;   // the mod's second copies taken down (livebuild::takeDown)
    std::optional<mod::structure_social::Calls> structureSocial;bool structureSocialTried=false;
    mod::structure_social::Memo structureSocialMemo;std::set<std::string> structureSocialRefused;
    void structureSocialApply(const mod::own_strand::Structure& s,const mod::structure_social::Metadata& social);
    void structureSocialPatch();
    void tickLiveBuild(uint64_t now);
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
    mod::modstatus::Health health;uint64_t healthAt=0;bool worldCargoVetoUp=false;
    void tickHealth(uint64_t now);
    std::unique_ptr<mod::caseledger::Core> caseCore;std::unique_ptr<mod::caseledger::Courier> caseCourier;
    uint64_t caseLoads=0;bool caseLoadingNow=false;uint64_t caseReadAt=0,caseFullAt=0;unsigned caseLimit=mod::cargo::FirstRecords;bool caseUnavailableNoted=false,caseFeedNoted=false;
    std::string caseAccount;   // this porter's account on the server, learned from an answer (a make's owner, a hello's kept case)
    struct CaseSent {mod::caseledger::Op op=mod::caseledger::Op::Take;std::string id;size_t count=0;};   // a life batch: its first id and how many
    std::map<uint64_t,CaseSent> caseSent;                              // request tag -> what it was, for the log
    struct CaseGive {std::string id;uint32_t hash=0;uint64_t at=0;};
    std::vector<CaseGive> caseGives;                                   // AddToPorter done, the record not seen yet (8 s, then addFailed)
    std::map<std::string,uint64_t> caseLogAt;                          // log throttle by line kind
    // The poke (docs/design/case-ledger.md "The poke"): after the server answers 200 to one of this porter's reserve, release,
    // take, put, give, deliver, lose, gone or make, one CasesChanged signal goes over the relay to the players near (at most
    // one in CasePokeEveryMs: requests answered in between are one poke); on one from another player the courier reads the
    // feed at once (Courier::readNow).
    static constexpr uint64_t CasePokeEveryMs=250;
    bool casePokePending=false;uint64_t casePokeAt=0;uint32_t casePokeSerial=0;uint64_t casePokesSent=0,casePokesGot=0;
    void casePokeWanted(mod::caseledger::Op op);   // an answer to this request came back 200
    void tickCasePoke(uint64_t now);               // sends the pending poke; reads the feed for the ones that came in
    struct CaseRepeat {uint64_t start=0;unsigned count=0;bool told=false;};
    std::map<std::string,CaseRepeat> caseRepeats;                      // actions repeating for one case (log only)
    void caseRepeated(const char* what,const std::string& id,uint64_t now);   // counts an action; says when it repeats for the same case
    std::map<std::string,uint32_t> caseRefusals;   // refused creations per case id: logged at the 1st, 2nd, 4th, 8th... (a refusal repeats every planner pass)
    struct CaseCounts {uint64_t sent=0,fed=0,created=0,added=0,deleted=0,unapplied=0,notices=0,failed=0,vetoes=0,moves=0,setlife=0,setamount=0,arrived=0;} caseCount;
    std::function<std::vector<mod::cargo::Record>(bool)> caseRecords;
    std::function<void(uint32_t,const std::array<double,3>&)> caseMake;     // CreateBaggage(hash, game axes)
    std::function<void(uint32_t)> caseAdd,caseRemove;                       // CreateAndAddBaggageToPlayer(hash); DeleteBaggage(index)
    std::function<bool(uint32_t,uint64_t,bool)> caseVeto;
    std::function<bool(uint32_t,uint64_t,const std::array<double,3>&)> caseMove;   // record index, its slot handle, the place (game axes): lying cases only
    std::function<bool(uint32_t,uint64_t,unsigned,const float*)> caseWrite; // guarded record writes: +30/+34 condition, +100 amount
    // A unit of an order (Create with a tag, Arrive): made with the order's own creator (orderload.h), game axes.
    std::function<bool(const mod::caseledger::Action&,const std::array<double,3>&)> caseMakeUnit;
    // The orders of this game's story under way that the ledger keeps (tickStoryCases, from the rows it reads): their delivered units and
    // destination, game axes. Empty unless Shared story is on with the ledger.
    std::map<uint64_t,mod::caseledger::Mission> caseMissions;
    std::set<uint64_t> caseCompleted;   // orders seen to complete in this game while the ledger had them (caseledger.h, Tick::completed)
    std::string caseMissionsNoted;   // the log line for the last set of orders given to the core
    void tickCaseLedger(uint64_t now);
    void worldCargoMark(std::vector<mod::cargo::Record>&,bool full);   // generated lost cargo: the generator of each record (share_world_cargo)
    std::set<std::string> worldCargoSet,worldCargoSnapshot;bool worldCargoSnapshotPending=false;std::filesystem::path worldCargoCache;std::string worldCargoScope;bool worldCargoOn=true;uint64_t worldCargoDenied=0;
    void worldCargoStart();void worldCargoSave();
    std::function<bool(uint32_t,uint64_t,const mod::worldcargo::Guid&)> caseTag;
    mod::mulecargo::Tracker muleCargoTracker;
    mod::worldgen::Watch worldWatch;bool worldGenNoted=false;
    // Hand-over, loss and use through the ledger (docs/design/case-ledger.md "What becomes of today's features"): H on a ledger case
    // is the ledger's `give` to the nearest player (caseHandOver, called by tickGroupHandover; other cases keep the Desk); a
    // carried ledger case whose record is freed within 30 s of the porter going down was made lost cargo by the game (`lose`),
    // any other one was used up (`gone`, the core's own default).
    bool caseHandOver(const mod::handover::Choice&,const std::optional<mod::handover::Near>& target,uint64_t now);
    void caseLoseWatch(const std::vector<mod::cargo::Record>&,uint64_t now);
    std::map<uint64_t,std::string> caseGiveTo;                         // give request tag -> the receiver's name, for the line when it is done
    std::set<uint64_t> caseCarried;uint64_t caseDeadAt=0;              // the slots of the ledger cases on his back at the last read; when he last was down
    bool caseLog(const std::string& kind,uint64_t now,uint64_t everyMs);
    // One log line per key at most every everyMs (safe from any thread): a failure that is swallowed and tried again every tick still leaves a trace.
    void noteLimited(const std::string& key,uint64_t everyMs,const std::string& text);
    void tickServerFailures(uint64_t now);   // the strand server's answers that were not 2xx, one line per kind a minute (strand_notices.h takeFailures)
    uint64_t serverFailuresAt=0;
    std::mutex noteLimitedLock;std::map<std::string,uint64_t> noteLimitedAt;
#ifdef MOD_FAKE_NETWORK
    struct FakeGen {uint32_t hash=0,seed=0;std::array<double,3> at{};};std::map<uint32_t,FakeGen> fakeGens;   // the fake world's lost-cargo generators: what each last made (mod_test_cases gen / regen)
    std::map<std::string,mod::cargo::Record> fakeLocators;
    std::vector<mod::cargo::Record> fakeLedger;uint32_t fakeLedgerNext=3000;uint64_t fakeLedgerSlot=0x5000;   // the fake porter's load and the world's cargo near him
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
    std::vector<std::u16string> handoverLines;uint64_t handReadAt=0,handFullAt=0;unsigned handLimit=mod::cargo::FirstRecords;bool handNoted=false;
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
    struct FakeCopy { std::string id;uint64_t entity=0;uint8_t kind=0;mod::parked::Place at;bool used=false; };
    std::vector<FakeCopy> fakeCopies;uint64_t fakeNextEntity=0x7a0000,fakeRiding=0;std::map<uint64_t,mod::parked::Where> fakeOwn;
    mod::parked::Api fakeParkedApi(){
        mod::parked::Api api;
        api.unitActors=[this](uint8_t kind){std::vector<mod::parked::UnitActor> out;
            for(auto& c:fakeCopies)if(c.kind==kind)out.push_back({c.entity,c.entity,c.at.position,0x1000,2,c.id});
            return out;};
        api.spawn=[this](const mod::parked::Vehicle& v){for(auto& c:fakeCopies)if(c.id==v.id)return true;fakeCopies.push_back({v.id,fakeNextEntity+=0x1000,v.kind,v.at,false});return true;};
        api.copies=[this](){std::map<std::string,mod::parked::Copy> out;for(auto& c:fakeCopies)out[c.id]={c.entity,c.entity,c.used};return out;};
        api.remove=[this](const std::string& id){for(auto it=fakeCopies.begin();it!=fakeCopies.end();++it)if(it->id==id){fakeCopies.erase(it);return true;}return false;};
        api.where=[this](uint64_t e)->std::optional<mod::parked::Where>{
            if(auto f=fakeOwn.find(e);f!=fakeOwn.end())return f->second;
            for(auto& c:fakeCopies)if(c.entity==e){mod::parked::Where w;w.kind=c.kind;w.at=c.at;return w;}
            return std::nullopt;};
        return api;}
#endif
    void tickParked(uint64_t now);
    // --- Other players' vehicles in group play (othervehicles.h): with others_vehicles, each other player drawn here
    // who rides has his truck or bike under him; the passenger key gets on and off the nearest one being driven.
    std::unique_ptr<mod::othervehicles::Fleet> fleet;uint64_t fleetPorter=0,groupRideId=0,riderNotedAt=0;bool fleetNoted=false;
    mod::passenger::Ridden ridden;   // the vehicle ridden in group play, as last seen: where a rider let go is set down
    void tickOtherVehicles(const mod::puppet::Anchor& anchor,bool event,uint64_t now);
    // Other players' vehicles are solid for this porter (othervehicles.h keepOut, push): on foot he is kept out of their
    // boxes; driving his own (vehicle_push) his vehicle is moved out of the one it runs into, with the game's entity
    // placement (Entity_ExportedPlaceOnWorldTransform 0x2361c00, no ground placement): game_offsets.md "Solid vehicles".
    void tickSolidVehicles(const mod::puppet::Anchor& anchor,bool event,uint64_t now);
    // This porter's own vehicle put at a transform: the game's entity placement without ground placement (the entity
    // tree, its seated porter included, and its physics bodies go with it: MsgEntityTeleported). Checked code; the
    // vehicle's class is one of the three player vehicles. The fake world moves its porter (his vehicle is under him).
    std::function<bool(uint64_t,const mod::puppet::Transform&)> vehiclePlacer();
    // The floating carriers other players tow (carts.h): one display per player, from his samples, at his body.
    std::map<uint64_t,mod::carts::Display> otherCarts;size_t groupCartsNoted=0,otherCartsNoted=0;uint64_t otherCartsSummaryAt=0;
    std::map<uint64_t,mod::carts::Absence> otherCartsAbsent;mod::carts::Hold cartsHold;uint64_t caseTargetAt=0;int32_t caseWatchIndex=-1;uint8_t caseWatchWhere=0;mod::carts::Absence partnerCartAbsent;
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
    // brings the info log up, without a partner (Notifier::partnerless).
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
    bool boardKeysTaken=false,boardUp=false;uint16_t boardPad=0;uint64_t jobOrderAt=0;std::map<uint64_t,uint8_t> jobOrderDetails;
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
    void jobReports(uint64_t now);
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
    Background<mod::help::Api> spectateHudJob;bool spectateHudTried=false;std::optional<mod::help::Api> spectateHud;
    std::filesystem::path spectateCommand;mod::marker::KeyEdge spectateEscEdge;std::vector<std::u16string> spectateLines;
    bool spectateWatch(uint64_t relayId,const std::string& name={});
    void spectateStop(const char* reason="stopped");
    bool spectating() const;
    // The game kept driving its own camera over the free camera (spectate.h, OverrideTicks): the roster's watch then falls
    // back to its map marker.
    bool spectateCameraOverridden() const;
    void applySpectateFrame();
    mod::marker::KeyEdge chatEdge;std::vector<mod::colours::Text> chatLines;std::filesystem::path chatCommand;std::vector<mod::chat::Press> chatScripted;bool chatOpenCommand=false;
    // P: the server page (serverinfo.h, tickServerInfo).
    struct MapWhere {std::atomic<float> x{0},y{0};std::atomic<uint32_t> area{0};std::atomic<bool> known{false};};std::shared_ptr<MapWhere> mapWhere=std::make_shared<MapWhere>();
    std::unique_ptr<mod::mapicons::Link> mapLink;const mod::mapicons::Board* mapBoard=nullptr;bool mapHooked=false,areaTried=false,areaZeroNoted=false;uint32_t gameArea=0;uint64_t mapNotedUpdates=0,mapNotedAt=0;std::function<uint32_t()> areaOf;std::filesystem::path mapCommand;
    mod::travel::Answer travelAnswer;mod::travel::Decision travelDecision;std::unique_ptr<mod::travel::Menu> travelMenu;
    std::future<mod::strand::Fetched> travelRead;std::string travelWanted,travelPending;bool travelOpen=false;uint64_t travelNextPoll=0,travelLastAnswer=0,travelEntity=0;
    std::unique_ptr<mod::join::Mover> travelMover;
    using TravelTeleport=std::function<void(uint64_t,const mod::puppet::Transform&)>;
    Background<TravelTeleport> travelNativeJob;TravelTeleport travelTeleport;bool travelNativeTried=false;
    std::unique_ptr<mod::serverinfo::Screen> infoScreen;mod::marker::KeyEdge infoEdge;std::future<mod::strand::Fetched> infoRead;
    // Hold F1: the co-op keys on the game's common telop (help.h). puppet.help (lab): "at <pivot> <x> <y> <stamp>" moves
    // it, "show <stamp>" / "hide <stamp>" hold and release the key for an unattended test.
    std::unique_ptr<mod::help::Page> helpPage;bool helpTried=false,helpHeld=false;Background<mod::help::Api> helpJob;std::filesystem::path helpCommand;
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
    double fakeGround=std::nan(""),fakeCliffX=1e18;bool fakeIsVehicle=false;float fakeVehicleType=-1;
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
    static std::string keyName(unsigned vk);
    static std::u16string wide(const std::string& t);
    // New debug actions share one parser/dispatcher for the menu and puppet.debug.
    mod::commands::DebugActions debugActions;
    struct VehicleBodyRequest {mod::vehiclebody::Probe probe;bool debug=false;};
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
    std::optional<ServerAt> serverAt() const;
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
    // At most LabelsAtOnce records are registered at once (the partner, then the others nearest this porter): the game
    // presents three names, and its record list has only been seen with one record of the mod's. `puppet.ride`
    // "tag all" lifts the limit (a label for every shown body; not run live), "tag near" puts it back.
    std::unique_ptr<mod::nametag::Tags> nameTags;bool tagTried=false,tagTest=false;Background<mod::nametag::Api> tagJob;uint64_t tagPorter=0;
    size_t tagLimit=mod::nametag::LabelsAtOnce;
    mod::nametag::Sender nameTx;mod::nametag::Receiver nameRx;std::string partnerName;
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
    void tickTag(uint64_t body,const mod::puppet::Anchor& anchor);
    std::filesystem::path markerCommand;std::unique_ptr<mod::marker::Markers> markers;std::vector<ds::CargoEvent> pingIn;
    mod::marker::KeyEdge pingEdge;unsigned pingKey=0;bool markerConfigDone=false;Background<mod::marker::Api> markerJob;
    void makeMarkers();
    void tickMarkers(uint64_t now);
    // --- end map markers
    // --- ds3: what the partner carries (carry_visual.h); opt-in with carry_visual, read-only, the sink only logs ---
    struct CarryLog final:mod::carry::Sink {
        std::function<void(const std::string&)> log;explicit CarryLog(std::function<void(const std::string&)> f):log(std::move(f)){}
        std::optional<mod::carry::Summary> shown;   // drawn by tickStack
        void attach(const mod::carry::Summary& s) override {shown=s;log("CARRY partner shows "+mod::carry::describe(s)+"\n");}
        void detach() override {shown.reset();log("CARRY partner shows nothing\n");}
        void hold(uint32_t,uint8_t) override {log("CARRY refused: a cargo record on the partner body would be this porter's cargo\n");}
    } carrySink{[this](const std::string& s){note(s.c_str());}};
    mod::carry::Exchange carry;uint64_t carryReadAt=0,carrySent=0;std::string carryLast;
#ifdef MOD_FAKE_NETWORK
    std::optional<mod::carry::Summary> fakeCarried;
#endif
    void tickCarry(uint64_t now);
    // --- end ds3 ---
    // Shared structures (structures.h): what this porter builds goes to the partner; theirs appear here as Net structures.
    // Upgrades (structures.h, LevelSync): event type 15, item = level, ref = the structure's ref.
    static constexpr uint8_t LevelWire=15;
    mod::structures::LevelSync levelSync;mod::structures::MaterialSync materialSync;mod::roads::Levels levelApi;std::vector<ds::CargoEvent> levelIn;std::map<uint64_t,std::pair<uint32_t,uint64_t>> levelWants;bool levelTried=false,levelTell=false;
    mod::structures::Sync structSync{mod::structures::clockNow()};uint64_t structReadAt=0,structSent=0,structMade=0,structIdBase=0,imageSize=0,structPorter=0,structSettled=0;bool structTimed=false,structLinked=false,structTell=false;
    void tickStructures(uint64_t now);
    mod::structures::NetCopies netCopies;uint64_t structRemoved=0;
    std::vector<ds::CargoEvent> structIn;
    std::map<uint64_t,mod::structures::KindData> structKinds;bool structServedTried=false;   // the partner's per-kind data by ref, until its structure arrives
    // Shared orders (orders.h): opt-in share_orders. Standard orders only.
    mod::orders::UnitSync unitSync;
    mod::orders::Sync orderSync;std::vector<ds::CargoEvent> orderIn;std::function<bool(uint64_t,uint8_t)> orderRequest;std::map<uint64_t,uint8_t> orderDetails;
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
    uint64_t kukanBody=0,kukanComponent=0,kukanCleared=0,kukanNoted=0,kukanNotedAt=0;
    void quietBodyInventory(uint64_t body,uint64_t now);
    void quietInventoryOf(uint64_t body,uint64_t now,uint64_t& kukanBody,uint64_t& kukanComponent);
    // One tick of the crowd experiment (game thread, after the partner's body was driven).
    void tickCrowd(const mod::puppet::Anchor& anchor,const mod::puppet::Transform* goal,const ds::Animation* sample,bool fresh,double speed,uint32_t actions,uint64_t now);
    // The game thread's last tick, for the watchdog on the mod's own thread (guard_win.h, breakEndlessWalk).
    std::atomic<uint64_t> gameTickUs{0};uint64_t ringTriedUs=0;unsigned ringNoted=0;
    void watchRing(uint64_t clockUs);
    void repTickEnd(uint64_t now);
    void tickGuard();
    std::string storyState(const mod::story::SaveState& s);
    void tickStory(uint64_t now);
    void tickHostFinish(uint64_t now);
    std::optional<mod::storyfinish::Session> finishSession;std::unique_ptr<mod::storyfinish::Host> finishHost;
    uint64_t finishAt=0;std::function<void()> finishSave;std::optional<mod::story::Account> finishAccount;
    int64_t finishOfferSeen=0;std::optional<int64_t> finishAnnounced;uint64_t finishSessionAt=0;std::set<std::string> finishLogged;std::optional<mod::storyfinish::Manifest> finishAwait;
    // A unit of an order marked delivered here as the game's own hand-in leaves its row (the packed word and the cargo's
    // two condition values, then the state; only while the row still says not delivered), and this game's copy of that
    // cargo lying in the world removed (never one on the porter). For the partner's hand-ins (tickOrders) and a party's
    // (tickGroupOrders). Returns how many cargo records were removed.
    unsigned deliverUnitHere(const mod::orders::Unit& u,uint32_t packed,float l0,float l1,bool removeCopies=true);
    void tickOrders(uint64_t now);
    // Shared roads (roads.h): opt-in share_roads. What this player delivers to a paver goes to the partner's paver
    // as delivered by others; a road built here is completed there.
    mod::roads::Sync roadSync;std::vector<ds::CargoEvent> roadIn;mod::roads::Api roadApi;uint64_t roadReadAt=0,roadSent=0,roadApplied=0,roadPorter=0,roadSettled=0;bool roadTried=false,roadLinked=false,roadTell=false;
    void tickRoads(uint64_t now);
    // Shared voidouts (voidout.h), with share_enemies: a crater left in one world is added to the other.
    mod::voidout::Sync voidSync;std::vector<ds::CargoEvent> voidIn;std::function<uint32_t(const mod::voidout::Crater&)> voidAdd;
    uint64_t voidReadAt=0,voidPorter=0;bool voidTried=false;
    void tickVoidouts(uint64_t now);
    // Shared BTs (bts.h), with share_enemies: gazers destroyed, a catcher fight started, its area cleared.
    mod::bts::GazerSync gazerSync;mod::bts::FightSync fightSync;bool btQuietTold=false;mod::bts::HealthSync healthSync;std::function<void(const mod::bts::Catcher&,float)> btHurt;std::vector<ds::CargoEvent> btIn;
    std::function<void(uint64_t)> btDestroy;std::function<void(uint8_t)> btCatcher;uint64_t btReadAt=0,btSent=0,btApplied=0,btPorter=0,btSettled=0;bool btTried=false,btLinked=false,btTell=false;
    void tickBts(uint64_t now);
    // Fights with visitors (fights.h): config host_fights, join_fights, over the broadcast client's fight channel. Five
    // looks a second at this game's catcher fight (gazers only while owning or visiting one).
    std::unique_ptr<mod::fights::Fights> fights;uint64_t fightsReadAt=0;bool fightsTold=false;
#ifdef MOD_FAKE_NETWORK
    mod::fights::Sandbox fakeBts;   // the fake world's catcher manager, gazers and porter (mod_test_bts_*)
#endif
    // While this game visits a fight (or still runs the copy it showed), its catcher fight is not its own: none of it
    // goes to the partner, and the partner's fight news is not applied to it (tickBts).
    bool fightVisiting() const;
    void tickFights(uint64_t now);
    // Story bosses fought together (storyboss.h): config `group_bosses`, over the broadcast client's fight channel
    // (FightInfo::kind 110..114). Nearest player owns boss health, participants send cumulative damage events, owner
    // mirrors health back with rate and threshold; unsupported boss types are refused safely and logged.
    std::unique_ptr<mod::storyboss::StoryBoss> storyBoss;uint64_t storyBossReadAt=0;bool storyBossTold=false,storyBossUnitsDumped=false;
    std::vector<std::u16string> storyLines;   // story and group decisions, held until the notice API is ready
#ifdef MOD_FAKE_NETWORK
    mod::storyboss::Sandbox fakeBoss;
#endif
    void tickStoryBoss(uint64_t now);
    // Shared MULEs (enemies.h): opt-in share_enemies. Each look sends the MULEs this player's game saw go down and
    // puts down the ones the partner reports, with the game's own defeat function.
    mod::enemies::Sync enemySync;std::vector<ds::CargoEvent> enemyIn;std::function<void(uint64_t,uint8_t)> enemyDefeat;
    mod::enemies::CampSync campSync;std::function<void(const std::array<uint8_t,16>&)> campAlert;
    uint64_t enemyReadAt=0,enemySent=0,enemyApplied=0,enemyPorter=0,enemySettled=0;bool enemyTried=false,enemyTimed=false,enemyLinked=false,enemyTell=false;std::map<uint64_t,uint64_t> enemyRetry;
    void tickEnemies(uint64_t now);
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
    std::map<int64_t,uint32_t> levelSeen,levelApplied;bool levelPrimed=false;uint64_t levelAt=0;   // levelTried, levelApi: the partner's (shared)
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
    // Ordinary BTs in the open world (btareas.h, lab commands in puppet.cargo).
    mod::btareas::Holder btAreas;std::optional<mod::btareas::Api> btAreasApi;bool btAreasTried=false;
    mod::btareas::Api& btAreasAdapter();
    mod::btareas::Gate btAreasGate(bool gameContext);
    void runBtAreas(const mod::btareas::Command& c,bool gameContext);
    void tickBtAreas(uint64_t now,bool gameContext);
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
    struct StorySnapshot {world::storystate::State state;uint64_t revision=0;};
    std::mutex storyViewLock;std::shared_ptr<const StorySnapshot> storyView;std::string storyViewKey;uint64_t storyViewRevision=0;
    std::vector<world::storystate::Frame> storyReplay;uint64_t storyReplayStart=0;std::filesystem::path storyViewCommand;
    void publishStoryState(const mod::storycases::View&,const mod::storycases::Settings&,uint64_t now);
    json::Value storyStateDocument();
    void tickStoryView();   // the lab verbs of puppet.storyview: print, replay FILE, live
    // Persistent group craters, independently opt-in; reads survive loading/private-room gates.
    mod::groupvoidouts::Group groupVoids;std::vector<std::u16string> voidLines;
    std::function<uint32_t()> groupVoidArea;uint64_t groupVoidAt=0;bool groupVoidTried=false;
    void tickGroupVoidouts(uint64_t now);
    // --- Deliveries made together in group play (together.h): with group_together, a standard order this porter completes
    // with other players near (shown here within 30 m in the last minute) is said to the server with who they were; the
    // server credits those its relay places near, with likes; every game reads its own credits and tells each once.
    mod::together::Watch deliveryWatch;std::unique_ptr<mod::together::Courier> deliveryCourier;mod::together::Told deliveryTold;
    std::vector<std::u16string> deliveryLines;std::map<uint64_t,uint8_t> deliveryDetails;
    uint64_t deliveryAt=0,deliveryPorter=0,deliverySaid=0,deliveryCredited=0,deliveryHeard=0;bool deliveryOffTold=false;
#ifdef MOD_FAKE_NETWORK
    std::vector<mod::orders::Order> fakeOrders;std::vector<mod::orders::Unit> fakeUnits;std::map<uint64_t,mod::together::Facts> fakeFacts;   // mod_test_set_order
#endif
    void tickGroupTogether(uint64_t now);
    void tickGroupEnemies(uint64_t now);
    // --- MULEs in the same place in group play (groupmules.h): opt-in group_enemy_positions, with group_enemies. Every
    // look this game's standing MULEs near its porter are sampled (enemyposes::Sampler); the enemy groups whose nearest
    // porter is this one are said through the relay (STEER), and the MULEs of the groups held elsewhere are walked to the
    // holder's places with the game's forced destination (mule_goal.h) and teleported from groupmules::SteerSnapM while
    // they walk, from groupmules::SnapM when they do not take the walk.
    mod::groupmules::Authority muleAuthority;mod::enemyposes::Sampler muleSampler;mod::enemyposes::Corrector muleCorrector;
    std::map<uint64_t,uint64_t> muleSteered;std::map<std::string,uint64_t> muleRefusals;
    std::function<bool(uint64_t,const mod::enemyposes::Place&)> muleMove;bool muleMoveTried=false,muleNoted=false;
    std::vector<ds::broadcast::SteerGroup> muleSay;   // what tickGroupEnemyPositions wants said (muleSayAt)
    uint64_t muleAt=0,muleSentAt=0,muleSayAt=0,trapSayingAt=0,mulePorter=0,muleLogAt=0,muleSent=0,muleWrites=0,muleRefused=0,muleSnaps=0,muleSnapRefused=0;size_t muleFollowing=0;
    std::vector<double> muleErrors;   // since the last summary: each look, how far each followed MULE with a body is from the holder's
    mod::groupmules::Aims muleAims;uint64_t muleKept=0;
    bool muleWantCamera=false;uint64_t muleRuns=0,muleRanSeen=0,muleHiddenSnaps=0,muleViewLooks=0,muleLooks=0;std::map<uint64_t,uint64_t> muleRunAt;
#ifdef MOD_FAKE_NETWORK
    mod::groupmules::Herd fakeHerd;   // the fake world's MULEs (mod_test_mule_*)
#endif
    void tickGroupEnemyPositions(uint64_t now);
    // Lab only (mule_goal.h): the repeated forced destination of "mulegoto", and the watch of the goal after it.
    struct MuleGoto { bool active=false,first=true; uint64_t key=0,until=0,watchUntil=0,logAt=0,writes=0,refusals=0; mod::mulegoal::Chain chain; mod::mulegoal::Vec3 destination{}; std::string stopped; } muleGoto;
    void tickMuleGoto(uint64_t now);
    std::deque<std::pair<uint64_t,ds::State>> echo;
    mod::puppet::ActionCache actionCache;uint64_t animatorVtable=0;
    std::filesystem::path padCommand;bool padRunning=false,posePublished=false,poseLogged=false;
    // pad.script: a stamp-guarded script (pad.h) that replaces any running one; consumed when read.
    void tickPad();
    // ui.h: which screen the game shows, read-only. A line per change while scripted input is on (virtual_pad) or after
    // `puppet.ui on`; `puppet.ui state` writes the line now, `puppet.ui dump` the candidate memory for the highlighted
    // entry. A running script's waitui step is answered here.
    std::filesystem::path uiCommand;mod::ui::Watch uiWatch;bool uiOn=false;
    mod::cutscene::Watch cutsceneWatch;
    mod::cutscene::Vote cutvote;mod::cutscene::Policy cutvotePolicy;mod::cutscene::Identify cutvoteIdentity;
    mod::cutscene::Trigger cutvoteTrigger;mod::cutscene::Scene cutvoteScene;mod::cutscene::Step cutvoteStep;
    mod::cutscene::GroupView cutvoteGroup;
    uint64_t cutvoteOrdersAt=0;bool cutvoteLab=false,cutvoteBypass=false,cutvoteWarned=false;
    bool cutvoteHudUp=false;uint64_t cutvoteHudAt=0;
    std::string cutvoteHud;mod::cutscene::Rule cutvoteRule=mod::cutscene::Rule::Each;
    void tickCutvote(uint64_t now,bool intercept=false);
    bool cutvoteRequest();void cutvoteCast();
    std::string cutvoteState() const;
    void sampleCutscene(mod::cutscene::Callback source);
    void tickUi();
    std::filesystem::path handinCommand;mod::handin::Lab handinLab;bool handinArmed=false;
    void tickHandin();
    // story_early_finish (earlyfinish.h). The gate asks inside the game's update: earlyLock is held briefly and never with I/O.
    std::mutex earlyLock;mod::earlyfinish::Finish earlyFinish{uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count())};mod::jobrunner::Caption earlyCaption;
    std::map<uint64_t,bool> earlyGoals;   // an order's destination as last read: one place (true) or several
    void tickEarlyFinish(uint64_t now);
    // story_dialogs (storydialog.h): the decision dialogs, from the game's own common dialogue; game thread only.
    mod::storydialog::Dialogs storyDialogs;std::unique_ptr<mod::storydialog::Port> storyDialogPort;bool storyDialogsRefused=false;uint64_t storyDialogsRetry=0;
    void driveStoryDialogs(const std::vector<mod::storydialog::Want>&,uint64_t now);
    void shutdownStoryDialogs();
    void lookEarlyFinish(const mod::storycases::View&,const mod::storycases::Settings&,uint64_t now);
    // One line per change, so an outside driver can wait for gameplay by reading the log.
    void notePose();
    Cache cache;std::unique_ptr<ds::StateProvider> provider;std::unique_ptr<ds::Core> core;
    uint64_t sent=0,received=0,dropped=0,wrongAccepted=0,buildRefused=0,versionRefused=0,sessionRefused=0;
    uint64_t animationSent=0,animationShown=0;bool animationNoted=false;
    bool paired=false,failed=false;std::string failure;uint64_t startedAt=0;std::vector<double> errors;
#ifdef MOD_FAKE_NETWORK
    std::deque<ds::Bytes> outgoing;
#endif
#ifdef _WIN32
    HANDLE presenceLog=INVALID_HANDLE_VALUE;bool wsa=false;
#else
    int presenceLog=-1;
#endif
    // The mod log (modlog.h): written at once, never flushed per line. note() never throws: a line a failed write lost
    // (a full disk, a scanner holding the file) is counted and the first loss is said in the diagnostic log; the count is
    // in the status document (`log_dropped`).
    mod::modlog::File log;uint64_t logDropped() const {return log.dropped();}
    void logWrite(const char* s,size_t n);
#ifdef MOD_FAKE_NETWORK
    void breakLogForTest();
#endif
    struct Pending {uint64_t receivedUs;uint64_t due;std::vector<uint8_t> b;size_t size;};std::vector<Pending> pending;mod::link::Profile linkProfile;uint64_t linkLost=0;uint32_t notedDelay=120;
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
    bool featOffer(const std::string& line){
        const auto verbArgs=mod::hotload::unstamped(line,mod::runStamp());
        if(verbArgs.empty())return false;
        if(!featHost){
            std::istringstream in(verbArgs);std::string verb;in>>verb;
            if(verb!="reload"&&verb!="featstatus"&&verb!="featunload")return false;
            if(!(config.puppetProbe&&!cargoCommand.empty())||!sampler){note("FEAT refused: the feature module needs puppet_probe (the lab's command files)\n");return true;}
            auto read=[this](uint64_t a,void* o,size_t n){return sampler&&sampler->read(a,o,n);};
            featLoader=mod::hotload::nativeLoader();featMemory=mod::hotload::processMemory(read);
            mod::hotload::Services s;
            // Never an exception into the module's frames: a log that cannot be written is the resident's failure
            // (its next own note fails the same way).
            s.log=[this](const std::string& l){try{note(l.c_str());}catch(...){}};
            s.post=[this](const std::string& f,const std::string& l){
                try{const auto t=mod::commands::line(l,mod::runStamp());return !t.empty()&&commandInbox.post(f,t,mod::nowMs());}catch(...){return false;}};
            s.read=read;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            // Data writes into game memory the guarded reader can read (code goes through the patch table).
            s.write=[this](uint64_t a,const void* in,size_t n){
                std::vector<uint8_t> probe(n);if(!sampler||!sampler->read(a,probe.data(),n))return false;
                std::memcpy(reinterpret_cast<void*>(a),in,n);return true;};
#endif
            s.now=[]{return mod::nowMs();};
            s.imageBase=sampler->base;
            // ABI 2: the typed services. The world as the resident's own lab gates read it (the command and tick stages
            // that call the module run on the game thread only).
            s.world=[this](modfeat_world& w){
                const auto g=bossStateGate(true);w.lab=g.lab;w.thread=1;w.settled=g.loaded;
                const auto anchor=anchorNow();w.porter=anchor.entity;
                if(anchor.pose.available){w.porter_known=1;const auto at=mod::puppet::transform(anchor.pose).position;for(int i=0;i<3;++i)w.porter_at[i]=at[size_t(i)];}
                return true;};
            // The spawn registry's spawners for the module that holds the registry (spawnfront.h): the resident's own.
            s.spawnerHas=[this](uint32_t f){spawnRegSetup();return mod::spawnfront::spawnerHas(spawnReg,f);};
            s.spawner=[this](uint32_t f,uint32_t op,const std::string& in,std::string& out){return mod::spawnfront::serveSpawner(spawnReg,f,op,in,out);};
            s.weaponSlots=[this]()->int64_t{return spawnReg.slots?spawnReg.slots():INT64_MIN;};
            s.slotsText=[this](std::string& t){if(!spawnReg.slotsText)return false;t=spawnReg.slotsText();return true;};
            // The Director's Exec of the step the module runs now (bossfront.h).
            s.boss=[this](uint32_t op,const std::string& in,std::string& out){return mod::bossfront::serveExec(bossFront.exec(),op,in,out);};
            bossFront.note=[this](const std::string& l){note(l.c_str());};
            spawnFront.companion=[this](const std::string& st){bossFront.restored(st);};
            // Lent before a change of module, taken back after it when no module claimed it.
            s.beforeChange=[this]{spawnRegSetup();
                bossFront.beforeChange([this](const std::string& st){mod::hotload::Entry e;e.kind=mod::bossfront::Kind;e.schema=mod::bossfront::Schema;e.data=st;
                    std::string why;if(featHost->park(e,why))return true;note(("BOSSAPI not lent to the feature module: "+why+"\n").c_str());return false;});
                spawnFront.beforeChange([this](const std::string& st){mod::hotload::Entry e;e.kind=mod::spawnreg::wire::Kind;e.schema=mod::spawnreg::wire::Schema;e.data=st;
                    std::string why;if(featHost->park(e,why))return true;note(("SPAWNREG not lent to the feature module: "+why+"\n").c_str());return false;});};
            s.afterChange=[this]{
                {std::optional<std::string> left;for(auto& e:featHost->claim(mod::bossfront::Kind,mod::bossfront::Schema))left=std::move(e.data);
                 const auto line=bossFront.afterChange(left,featHost->running(),[this](const std::string& svc,const std::string& in,std::string& out){return featHost->call(svc,in,out);});
                 if(!line.empty())note(line.c_str());}
                std::optional<std::string> left;for(auto& e:featHost->claim(mod::spawnreg::wire::Kind,mod::spawnreg::wire::Schema))left=std::move(e.data);
                const auto line=spawnFront.afterChange(left,featHost->running(),[this](const std::string& svc,const std::string& in,std::string& out){return featHost->call(svc,in,out);});
                if(!line.empty())note(line.c_str());};
            featHost=std::make_unique<mod::hotload::Host>(*featLoader,*featMemory,std::move(s),cargoCommand.parent_path(),mod::runStamp());
        }
        return featHost->command(verbArgs);
    }
#endif
    void note(const char* s);
    // Group play (config without `peer`): there is no partner. The two-player core still runs, but nothing it asks to
    // send leaves this process, by the direct socket (never opened, see init) or the test queue.
    bool noPartner() const;
    void send(const ds::Bytes& input) override;
    // ANIMATION (core.h): the one longer packet, with the same identity rewrite.
    void sendLong(const std::vector<uint8_t>& input) override;
    void accept(Pending p,uint64_t now);
    void loop();
    void init(const std::filesystem::path& path);
    void openPresenceLog(const std::filesystem::path& path);
    bool writePresence(const std::string& line);
    std::unique_ptr<mod::discovery::Sampler> openSampler();
    // The body of mod_tick, shared with the self-tick thread. Takes only the runtime mutex (never the lifecycle lock).
    // echo: the double replays the local porter one second late, two metres to the right (single-instance check).
    // peer: the double shows the received partner. off: hand it back to the game. One command per file write.
    // Own-body experiment: "create <stamp>" asks the engine for a second Sam from the double's resource, 3 m to the
    // porter's right; "remove <stamp>" removes what it produced. One command per file write; the probe logs the rest.
    void tickBody();
    // The porter's visible gear on the own body only (never on the game's resident double). "on <stamp>" / "off
    // <stamp>" in puppet.gear; off removes the copies. The copies are hidden whenever the body is.
    void tickGear(uint64_t bodyEntity,const mod::puppet::Anchor& anchor,uint64_t now);
    void tickTwin(uint64_t now);
    bool tickOnce(std::string& err,bool gameContext=false);
    // One feature's part of a tick (FEATURE in mod_runtime_tick.cpp), contained: an exception stops that feature for the
    // session, said once in the log and on the status screen (unavailable); the other features and the link go on.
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
