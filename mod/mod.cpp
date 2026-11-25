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
#include "roads.h"
#include "carry_place.h"
#include "passenger.h"
#include "voidout.h"
#include "groupvoidouts.h"
#include "enemies.h"
#include "enemy_poses.h"
#include "groundz.h"
#include "mule_goal.h"
#include "multitarget.h"
#include "writewatch.h"
#include "orders.h"
#include "orderload.h"
#include "story.h"
#include "rewards.h"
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
#include "bodylod.h"
#include "grouppings.h"
#include "groupsignals.h"
#include "rescue.h"
#include "gestures.h"
#include "groupscan.h"
#include "together.h"
#include "roster.h"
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
#include "groupcargo.h"
#include "handover.h"
#include "parked.h"
#include "vehicleload.h"
#include "othervehicles.h"
#include "groupevents.h"
#include "groupmules.h"
#include "groupsupply.h"
#include "groupwear.h"
#include "grouporders.h"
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
#include "reload.h"
#include "environment.h"
#include "auto_continue.h"
#include "pad.h"
#include "ui.h"
#include "cargo.h"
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
#include "mstate.h"
#include "hotload_host.h"
#include "trapsteer.h"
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
    mod::carryplace::CartWireType,mod::orderload::WireType,mod::signals::EventWireType,mod::signals::VitalsWireType,mod::story::WireType,mod::rewards::WireType,mod::bugmark::WireType};
constexpr bool distinct(){for(size_t i=0;i<sizeof all;++i)for(size_t j=i+1;j<sizeof all;++j)if(all[i]==all[j])return false;return true;}
static_assert(distinct(),"two CARGO event features share a wire type");
// ... and the core delivers it: a type above its limit is refused and the ordered stream stops at that event.
constexpr bool delivered(){for(auto t:all)if(t<1||t>ds::CargoTypeMax)return false;return true;}
static_assert(delivered(),"a CARGO event type is above the core's CargoTypeMax");
}
static_assert(mod::OthersMax==mod::others::MaxOthers,"config `others` and others.h agree on the most players");
namespace {
const diag::Host* diagnosticHost=nullptr;
std::string error;
std::mutex lifecycle;
void checksum(uint8_t* b,size_t n) {
    uint32_t h=2166136261u;for(size_t i=0;i<n;++i) {h^=i>=120&&i<124?0:b[i];h*=16777619u;}
    for(unsigned i=0;i<4;++i)b[120+i]=uint8_t(h>>(8*i));
}
void checksum(ds::Bytes& b) {checksum(b.data(),b.size());}
// No config-specified write paths. All writes are exclusive files beside config.
void safePath(const std::filesystem::path& p) {
    if(!p.is_absolute()) throw std::runtime_error("absolute config path required");
    for(auto q=p;!q.empty();q=q.parent_path()) {
#ifdef _WIN32
        auto attr=GetFileAttributesW(q.c_str());
        if(attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_REPARSE_POINT)) throw std::runtime_error("reparse path refused");
#else
        if(std::filesystem::is_symlink(std::filesystem::symlink_status(q))) throw std::runtime_error("symlink path refused");
#endif
        if(q==q.parent_path()) break;
    }
    if(std::filesystem::exists(p)&&std::filesystem::hard_link_count(p)!=1) throw std::runtime_error("hard-linked config/log refused");
}
std::string readConfig(const std::filesystem::path& p) {
    safePath(p);
#ifdef _WIN32
    HANDLE f=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) throw std::runtime_error("cannot read mod config");
    char b[4097];DWORD n=0;BOOL ok=ReadFile(f,b,sizeof(b),&n,nullptr);CloseHandle(f);
    if(!ok||n>4096) throw std::runtime_error("config read/size failure");
    return {b,n};
#else
    std::ifstream f(p);std::string s((std::istreambuf_iterator<char>(f)),{});
    if(!f || s.size()>4096) throw std::runtime_error("config read/size failure");
    return s;
#endif
}
uint64_t nonce() {
    uint64_t n=0;
#ifdef _WIN32
    if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&n),sizeof(n),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0) throw std::runtime_error("OS entropy failed");
#else
    // The kernel's pool directly: std::random_device's default source returned 0 now and then under WSL (test builds).
    for(int attempt=0;attempt<4&&!n;++attempt){std::random_device r("/dev/urandom");n=(uint64_t(r())<<32)^r();}
#endif
    if(!n) throw std::runtime_error("zero OS nonce");
    return n;
}
uint32_t currentThread() {
#ifdef _WIN32
    return GetCurrentThreadId();
#else
    return uint32_t(syscall(SYS_gettid));
#endif
}
// Process-lifetime pad state shared with the proxy's input-thread wrapper; never destroyed with a Runtime.
struct PadShared {std::mutex lock;mod::pad::Player player;std::atomic<bool> enabled{false};std::atomic<uint64_t> calls{0},active{0};mod::spectate::ScriptedHold spectateHold;};
PadShared padShared;
// One of the mod's own keys (like, ping): held by the player (focused window only), or by a running pad script, so an
// unattended test presses it like any other scripted key.
std::atomic<bool> chatTyping{false};   // text is being typed: letters are not the mod's keys (chat.h)
std::atomic<bool> spectatingNow{false}; // spectating another player: mod hotkeys are held back (spectate.h)
std::atomic<bool> menuOpenNow{false};   // the debug menu (F7) has the keyboard: the mod's own keys are held back
// A debug-menu Press (debugmenu.h): one of the mod's keys held for the player from..until (ms), read like a held key.
std::atomic<unsigned> menuKey{0};std::atomic<uint64_t> menuKeyFrom{0},menuKeyUntil{0};
bool rawKeyDown(unsigned vk) {
    if(mod::marker::keyDown(vk))return true;
    if(vk&&vk==menuKey.load(std::memory_order_acquire)){const uint64_t now=mod::nowMs();if(now>=menuKeyFrom.load()&&now<menuKeyUntil.load())return true;}
    if(!vk||!padShared.enabled.load(std::memory_order_acquire))return false;
    std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;mod::pad::Keys k;
    if(!padShared.player.sample(mod::nowMs(),g,&k))return false;
    for(size_t i=0;i<k.count;++i)if(k.vk[i]==vk)return true;
    return false;
}
bool modKey(unsigned vk) {
#ifndef MUTANT_CHAT_KEYS
    if(chatTyping.load(std::memory_order_relaxed))return false;
#endif
#ifndef MOD_MUTANT_SPECTATE_KEYS
    if(spectatingNow.load(std::memory_order_relaxed))return false;
#endif
    if(menuOpenNow.load(std::memory_order_relaxed))return false;
    return rawKeyDown(vk);
}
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
struct Runtime final:ds::Transport {
    mod::Config config;
    diag::Session diagnostic;mod::bugmark::Button bugButton;uint64_t flightAt=0;
    // Session progress and join-at-host: a decision and a log, plus one native move only with join_move native.
    mod::join::Decision joinDecision;uint64_t nextProgressRead=0,handshakeNoted=0;bool progressRefusalNoted=false;std::string progressReason;uint64_t firstProgressRead=0;
    std::unique_ptr<mod::join::Mover> joinMover;   // join_move native only (join.h)
    void noteHandshake() {
        if(!core->connected()||handshakeNoted==core->connectionSerial())return;
        handshakeNoted=core->connectionSerial();progressRefusalNoted=false;
        auto value=[](uint32_t v){return v==ds::UnknownProgress?std::string("unknown"):std::to_string(v);};
        auto a=core->localProgress(),b=core->peerProgress();
        std::ostringstream line;line<<"HANDSHAKE progress="<<ds::progressReason(core->progressStatus())
            <<" policy="<<config.progressMismatch<<" local_episode="<<value(a.episode)<<" peer_episode="<<value(b.episode)
            <<" local_progress="<<value(a.id)<<" peer_progress="<<value(b.id)<<" wire_build="<<std::hex<<std::setfill('0');
        for(auto byte:mod::WireBuild)line<<std::setw(2)<<unsigned(byte);
        line<<"; "<<(core->progressStatus()==ds::ProgressStatus::Mismatch?"WARNING presence allowed with progress-mismatch flag":"presence allowed")<<"\n";
        note(line.str().c_str());
    }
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
    mod::puppet::Anchor anchorNow(){if(anchorTick!=tickId){anchorMemo=mod::puppet::readLocalAnchor(*sampler);anchorTick=tickId;}return anchorMemo;}
    bool doubleBusy(uint64_t entity){if(!twin)return false;if(busyTick!=tickId||busyEntity!=entity){busyMemo=twin->gameUsesDouble(entity);busyTick=tickId;busyEntity=entity;}return busyMemo;}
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
    bool partnerMode() const {return twinMode==TwinMode::Peer||twinMode==TwinMode::Own;}
    std::filesystem::path cargoCommand;std::function<void(uint32_t,const mod::puppet::Transform&)> cargoCreate;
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
    static size_t arenaIndex(mod::arenakinds::Kind k){return size_t(k);}
    static size_t arenaIndex(mod::arenaload::Boss b){return size_t(mod::arenakinds::ofBoss(b));}
    mod::muleat::State muleAtState;
    std::optional<mod::muleat::Api> muleAtApi;
    uint64_t muleAtPoll=0;
    mod::muleat::Gate muleAtGate(bool gameContext){
        mod::muleat::Gate g;g.thread=gameContext;g.lab=config.puppetProbe&&!cargoCommand.empty();
        if(!sampler)return g;
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        g.loaded=cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.play=g.loaded&&inWorldNow()&&!inEvent&&!cache.local.vehicle;
        g.porter=anchorNow().entity;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&g.manager,8);return g;}
    // The weapon slot overflow (weaponslots.h), installed once when armed bodies are first asked for (registry groups,
    // muleat); its chunks with no slot in use are given back at a world change.
    bool weaponSlotsTried=false;uint64_t weaponSlotsWorld=0,weaponSlotsTrimAt=0;
    void ensureWeaponSlots(){
        if(weaponSlotsTried||!sampler)return;weaponSlotsTried=true;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        try{mod::weaponslots::install(*sampler);mod::muleat::setOverflow(true);
            note("WEAPONSLOTS overflow installed: past the game's 288 weapon slots, chunks of 64 are made as bodies need them\n");}
        catch(const std::exception& e){note((std::string("WEAPONSLOTS overflow not installed: ")+e.what()+"; bodies stay paced by the 288\n").c_str());}
#endif
    }
    void trimWeaponSlots(uint64_t now){
        if(!sampler||!mod::weaponslots::installed())return;
        uint64_t manager=0;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
        const uint64_t world=anchorNow().entity^(manager<<1);
        if(world!=weaponSlotsWorld||now>=weaponSlotsTrimAt){weaponSlotsWorld=world;weaponSlotsTrimAt=now+60000;
            if(const auto n=mod::weaponslots::trim(*sampler))note(("WEAPONSLOTS "+std::to_string(n)+" overflow chunk(s) with no slot in use given back\n").c_str());}
    }
    void runMuleAt(const mod::muleat::Command& c,bool gameContext){
        if(c.verb==mod::muleat::Verb::At)ensureWeaponSlots();
        if(!sampler)return;
        const auto g=muleAtGate(gameContext);auto log=[this](const std::string& t){note(t.c_str());};
        if(!g.lab){log("MULEAT refused: lab command requires puppet_probe\n");return;}
        try{if(c.verb==mod::muleat::Verb::Census){mod::muleat::census(*sampler,muleAtState,log);return;}
            if(!muleAtApi){muleAtApi=mod::muleat::native(*sampler);muleAtApi->ground=groundFn();}
            mod::muleat::command(*sampler,c,g,*muleAtApi,muleAtState,log);
        }catch(const std::exception& e){log(std::string("MULEAT unavailable: ")+e.what()+"\n");}}
    void tickMuleAt(uint64_t now,bool gameContext){
        if(!sampler||!muleAtApi)return;
        auto g=muleAtGate(gameContext);g.play=g.play&&g.lab&&now>=muleAtPoll;
        if(g.play)muleAtPoll=now+250; // observe every load; poll pending streaming work at 250 ms
        mod::muleat::tick(*sampler,g,*muleAtApi,muleAtState,
            [this](const std::string& t){note(t.c_str());});}
    mod::spawners::WarriorState warriorMade;
    mod::spawners::HiggsState higgsMade;uint64_t higgsWatchUntil=0,higgsWatchNext=0,higgsFallNext=0;   // higgswatch: the log of each owned Higgs
    // humanload (humanload.h): Higgs (index 0) and the WW1 soldiers (1) streamed by Location, given back by humanunload. A
    // complete load is handed to higgsMade / warriorMade as a "streamed" keep, which higgsat / warriorat use.
    std::array<mod::humanload::State,mod::humanload::Kinds> humanLoads;mod::humanload::CliffState cliffMade;mod::humanload::ActorState actorMade;
    static size_t humanIndex(mod::humanload::Kind k){return size_t(k);}
    // Several units at once (humanload.h ownedOn, sharedBy): a kind is held only by its own unit's owned actors, and an
    // owner's unit by the loads that share it.
    std::string humanBusy(mod::humanload::Kind k){
        namespace hl=mod::humanload;const auto f=hl::family(k);
        if(auto shared=hl::sharedBy(humanLoads,k);!shared.empty())return shared;
        const uint64_t resource=humanLoads[humanIndex(k)].resource;
        if(f>=hl::Family::Gun){size_t n=0;for(const auto& o:actorMade.owned)n+=o.kind==k;return n?std::to_string(n)+" owned "+hl::name(k)+"(s): humanrelease first":std::string();}
        if(f==hl::Family::Cliff){
            const size_t n=hl::ownedOn(cliffMade.owned,resource,[this](const hl::CliffOwned& o){uint64_t r=0;if(o.unit)sampler->read(o.unit+mod::spawners::UnitResource,&r,8);return r;});
            return n?std::to_string(n)+" owned Cliff: cliffrelease first":std::string();}
        if(f==hl::Family::Higgs){
            if(!higgsMade.owned.empty())return std::to_string(higgsMade.owned.size())+" owned Higgs: higgsrelease first";
            if(higgsMade.kept&&!higgsMade.kept->refs.streamed)return "a higgskeep is held: higgsdrop first";
            return {};}
        if(const size_t n=hl::ownedOn(warriorMade.owned,resource,[](const mod::spawners::WarriorOwned& o){return o.resource;}))return std::to_string(n)+" owned soldier(s): warriorrelease first";
        if(warriorMade.kept&&!warriorMade.kept->streamed)return "a warriorkeep is held: warriordrop first";
        return {};}
    // The streamed keeps go with their load: after a world change or a humanunload nothing may use them.
    void humanForget(mod::humanload::Kind k,uint64_t resource){
        namespace hl=mod::humanload;
        if(hl::family(k)==hl::Family::Higgs){if(higgsMade.kept&&higgsMade.kept->refs.streamed)higgsMade.kept.reset();}
        else if(hl::family(k)==hl::Family::Soldier&&warriorMade.kept&&warriorMade.kept->streamed&&warriorMade.kept->resource==resource)warriorMade.kept.reset();}
    void runHumanLoad(const mod::humanload::Command& c,bool gameContext){
        namespace hl=mod::humanload;using P=hl::Progress;
        auto log=[this](const std::string& row){note(row.c_str());};
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("HUMANLOAD refused: needs puppet_probe (the lab's command files)\n");return;}
        if(c.verb==hl::Verb::Scene){
            std::vector<std::pair<uint64_t,std::string>> extra;
            if(higgsMade.kept){extra.push_back({higgsMade.kept->refs.resource,"higgskeep's unit resource"});extra.push_back({higgsMade.kept->config,"higgskeep's config"});}
            if(warriorMade.kept){extra.push_back({warriorMade.kept->resource,"warriorkeep's unit resource"});extra.push_back({warriorMade.kept->config,"warriorkeep's config"});}
            hl::scene(*sampler,c,gameContext,extra,log);return;}
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        if(c.verb==hl::Verb::CliffAt||c.verb==hl::Verb::CliffRelease){
            if(!gameContext){note("HUMANLOAD cliff refused: not on the game thread\n");return;}
            try{const auto api=hl::nativeCliff(*sampler);
                uint64_t manager=0;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
                const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                if(cliffMade.world(anchorNow().entity,manager,cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))))note("HUMANLOAD Cliff ownership forgotten: another world\n");
                // The first complete load of Cliff's family (WW1, WW2 or Vietnam).
                const hl::State* load=nullptr;for(const auto& l:humanLoads)if(!load&&l.active&&l.complete&&hl::family(l.kind)==hl::Family::Cliff)load=&l;
                if(c.verb==hl::Verb::CliffAt){if(load)hl::cliffAt(*sampler,*load,c.at,cliffMade,api,log);else note("HUMANLOAD cliffat refused: no complete humanload of Cliff's family\n");}
                else hl::cliffRelease(*sampler,cliffMade,api,log);}
            catch(const std::exception& e){note((std::string("HUMANLOAD cliff unavailable: ")+e.what()+"\n").c_str());}
            return;}
        if(c.verb==hl::Verb::At||c.verb==hl::Verb::Release){
            if(!gameContext){note("HUMANLOAD humanat refused: not on the game thread\n");return;}
            try{uint64_t manager=0;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
                const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                if(actorMade.world(anchorNow().entity,manager,cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))))note("HUMANLOAD humanat ownership forgotten: another world\n");
                if(c.verb==hl::Verb::At){auto api=hl::nativeActors(*sampler,hl::family(*c.kind));api.ground=groundFn();hl::actorsAt(*sampler,humanLoads[humanIndex(*c.kind)],c.count,c.at,c.yaw,actorMade,api,log,c.shell);}
                else{bool all=true;for(auto f:{hl::Family::Gun,hl::Family::Launcher,hl::Family::Plane}){
                        std::optional<hl::Kind> k;for(const auto& i:hl::kinds())if(i.family==f&&(!c.kind||*c.kind==i.kind))k=i.kind;
                        if(!k||std::none_of(actorMade.owned.begin(),actorMade.owned.end(),[&](const hl::Owned& o){return hl::family(o.kind)==f;}))continue;
                        all=hl::actorsRelease(*sampler,c.kind?c.kind:std::optional<hl::Kind>(),actorMade,hl::nativeActors(*sampler,f),log)&&all;break;}
                    if(actorMade.owned.empty()&&all)note("HUMANLOAD humanrelease: nothing owned now\n");}}
            catch(const std::exception& e){note((std::string("HUMANLOAD humanat unavailable: ")+e.what()+"\n").c_str());}
            return;}
        hl::Gate g;g.thread=gameContext;g.loaded=cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.busy=[this](hl::Kind k){return humanBusy(k);};
        if(c.kind)g.shares=[this,k=*c.kind](uint64_t resource){return mod::humanload::sharable(humanLoads,k,resource);};
        hl::Api api;
        if(gameContext)try{api=hl::native(*sampler);}catch(const std::exception& e){note((std::string("HUMANLOAD unavailable: ")+e.what()+"\n").c_str());return;}
        std::vector<hl::Kind> kinds;
        if(c.kind)kinds.push_back(*c.kind);
        else for(const auto& i:hl::kinds())if(humanLoads[humanIndex(i.kind)].active)kinds.push_back(i.kind);
        if(kinds.empty()){note("HUMANLOAD: nothing loaded\n");return;}
        for(auto k:kinds){auto& state=humanLoads[humanIndex(k)];
            if(c.verb==hl::Verb::Load){hl::load(*sampler,k,c.pool,c.files,g,api,state,log);continue;}
            if(c.verb==hl::Verb::Unload){const uint64_t resource=state.resource;if(hl::unload(*sampler,g,api,state,log))humanForget(k,resource);continue;}
            if(hl::loaded(*sampler,g,api,state,log)!=P::Complete)continue;
            std::string why;
            if(hl::family(k)==hl::Family::Higgs&&!higgsMade.kept){if(auto h=hl::adoptHiggs(*sampler,state,why))higgsMade.kept=std::move(*h);
                note(higgsMade.kept?"HUMANLOAD higgs: handed to higgsat (higgskept reads it)\n":("HUMANLOAD higgs: NOT handed to higgsat: "+why+"\n").c_str());}
            if(hl::family(k)==hl::Family::Soldier&&!warriorMade.kept){if(auto w=hl::adoptWarrior(*sampler,state,why))warriorMade.kept=std::move(*w);
                note(warriorMade.kept?"HUMANLOAD soldier: handed to warriorat (warriorkept reads it)\n":("HUMANLOAD soldier: NOT handed to warriorat: "+why+"\n").c_str());}}
    }
    // For the keep-clear window: `loaded` is false in a load or a Game Over (the game's flags; unread: any gate), written
    // only in the world (a cutscene or another game event waits).
    mod::spawners::KeepClear::Look spawnLook(){
        mod::spawners::KeepClear::Look l;l.inWorld=inWorldNow();l.porter=anchorNow().entity;
        if(!sampler)return l;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        l.loaded=cache.available&&(u.flagsKnown?!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13))):!cache.gated);   // bit 13: GameOver
        sampler->read(sampler->base+mod::spawners::CatcherManagerSlot,&l.manager,8);
        return l;}
    void tickSpawners(uint64_t now){
        if(!sampler)return;
        if(const uint64_t porter=anchorNow().entity;porter&&spawnMade.world(porter))
            note("SPAWN another world (a load, a Game Over): the MULE ids and the catcher fights made before (keyed ones too) are forgotten\n");
        if(const uint64_t porter=anchorNow().entity;porter&&fightCap.world(porter))note("MULTIBOSS cap back to 4: another world (a load, a Game Over)\n");
        {   // A load with a territory kept or an arena held: seen once, the held set read and logged (farWorld).
            const bool held=!farState.kept.empty()||!farState.arena.empty();
            const auto look=held?spawnLook():mod::spawners::KeepClear::Look{};
            // A ghostkeep copy is freed at a world change: the far api for that (only while one is held).
            std::optional<mod::spawners::FarApi> farApi;
            for(const auto& k:farState.kept)if(k.copy&&!farApi)try{farApi=mod::spawners::nativeFar(*sampler);}catch(const std::exception&){}
            mod::spawners::farWorld(*sampler,sampler->base,farState,look.loaded,look.porter,look.manager,[this](const std::string& row){note(row.c_str());},farApi?&*farApi:nullptr);}
        if(mod::spawners::holding(farState)){   // path=hold: each held titan's move helper on its own route (after farWorld saw the world)
            if(!holdApi&&!holdUnavailable){
                try{holdApi=mod::spawners::nativeHold(*sampler);}
                catch(const std::exception& e){holdUnavailable=true;note((std::string("SPAWN hold unavailable: ")+e.what()+"\n").c_str());}}
            if(holdApi){const auto look=spawnLook();
                mod::spawners::holdStep(*sampler,sampler->base,farState,*holdApi,look.loaded,look.porter,now,[this](const std::string& row){note(row.c_str());});}}
        if(!spawnRetry.empty()){
            auto due=std::move(spawnRetry);spawnRetry.clear();
            for(auto& [c,until]:due){
                if(now>=until){note("SPAWN cleanup line dropped: the gate refused it for 120 s\n");continue;}
                runSpawner(c,anchorNow(),true,until);}}
        if(!warriorMade.owned.empty()){   // warriorat's ids name other actors after a load: forgotten, never released there
            uint64_t warriorManager=0;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&warriorManager,8);
            const auto warriorUi=mod::ui::read(*sampler,sampler->base,cache.available);
            const bool warriorLoaded=cache.available&&warriorUi.flagsKnown&&!(warriorUi.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));
            if((!cache.available||warriorUi.flagsKnown)&&warriorMade.world(anchorNow().entity,warriorManager,warriorLoaded))
                note("SPAWN warrior ownership forgotten at load/world change; old ids never released in the new world\n");}
        if(warriorMade.kept&&warriorMade.kept->listed){   // the unit warriorrestore made belongs to that actor manager only
            uint64_t manager=0;
            if(sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8)&&manager&&manager!=warriorMade.kept->manager){
                warriorMade.kept->listed=false;note("SPAWN the restored warrior unit's actor manager is gone (another world): the unit is forgotten, the references stay until warriordrop\n");}}
        if(higgsWatchUntil&&now>=higgsWatchNext){
            note(mod::spawners::higgsWatch(*sampler,sampler->base,higgsMade).c_str());
            higgsWatchNext=now+10000;if(now>=higgsWatchUntil)higgsWatchUntil=0;}
        // A Higgs falling through the world is released before the game unlinks his body (live sc4 crash, higgsFallGuard).
        if(!higgsMade.owned.empty()&&now>=higgsFallNext){higgsFallNext=now+1000;
            try{const auto api=mod::spawners::nativeHiggs(*sampler);if(const auto r=mod::spawners::higgsFallGuard(*sampler,sampler->base,higgsMade,api);!r.empty())note(r.c_str());}
            catch(const std::exception& e){note(("SPAWN Higgs fall guard unavailable: "+std::string(e.what())+"\n").c_str());higgsFallNext=now+60000;}}
        if(!higgsMade.owned.empty()){
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);uint64_t manager=0;
            sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
            if((!cache.available||u.flagsKnown)&&higgsMade.world(anchorNow().entity,manager,
                cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)))))
                note("SPAWN Higgs ownership forgotten at load/world change; references retained\n");}
        if(!cliffMade.owned.empty()){uint64_t manager=0;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
            if((!cache.available||u.flagsKnown)&&cliffMade.world(anchorNow().entity,manager,cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)))))
                note("HUMANLOAD Cliff ownership forgotten at load/world change\n");}
        if(!actorMade.owned.empty()){uint64_t manager=0;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
            if((!cache.available||u.flagsKnown)&&actorMade.world(anchorNow().entity,manager,cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)))))
                note("HUMANLOAD humanat ownership forgotten at load/world change\n");}
        for(const auto& kindInfo:mod::humanload::kinds())if(const auto k=kindInfo.kind;mod::humanload::world(*sampler,humanLoads[humanIndex(k)])){
            humanForget(k,humanLoads[humanIndex(k)].resource);note((std::string("HUMANLOAD ")+mod::humanload::name(k)+": the world changed: its unit is the old world's; humanunload gives the request back\n").c_str());}
        if(higgsMade.kept&&higgsMade.kept->refs.listed){
            uint64_t manager=0;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
            if(manager&&manager!=higgsMade.kept->refs.manager)higgsMade.kept->refs.listed=false;}
        using S=mod::spawners::KeepClear::Step;
        auto& keep=spawnMade.keep;if(!keep.on())return;
        const auto step=keep.step(spawnLook(),now);
        if(step==S::Ended){note(("SPAWN keep-clear over: "+std::to_string(keep.taken)+" cleared sphere(s) taken out\n").c_str());return;}
        if(step!=S::Write)return;   // off, or a game event: nothing written
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        auto poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
        if(size_t n=mod::spawners::removeNewSpheres(*sampler,sampler->base,keep.before(),poke)){keep.taken+=n;
            note(("SPAWN took out "+std::to_string(n)+" new cleared sphere(s)\n").c_str());}
#endif
    }
    // A keyed fight's key is free when nothing runs under it: a fight made under K whose record is no longer active (it
    // ended, or was the old world's) is forgotten here.
    bool keyFree(uint32_t key){
        auto it=spawnMade.fights.find(key);if(it==spawnMade.fights.end())return true;
        for(uint32_t id:mod::spawners::readFight(*sampler,sampler->base).ids)if(id==(it->second.fight.id&mod::spawners::NoActor))return false;
        spawnMade.fights.erase(it);return true;}
    // `multiboss` (lab, read only): the catcher manager's fight records and catcher units (multiboss.h), what the spawner
    // lines made here (keyed fights, borrowed territories, arena loads) and whether one more fight would be allowed now.
    // `multiboss cap [N]` (lab): the keyed-fight limit of the lab's spawner lines (fightCap; back to 4 at a world change).
    mod::multiboss::Cap fightCap;
    static_assert(mod::arenaload::PoolCeiling==mod::multiboss::MaxFights,"arenaload pool N follows the keyed-fight limit");
    void runMultiboss(const mod::multiboss::Request& r,bool gameContext){
        const bool lab=config.puppetProbe&&!cargoCommand.empty()&&gameContext;
        if(r.cap){note(fightCap.ask(r,lab).c_str());return;}
        if(!lab){note("MULTIBOSS refused: needs puppet_probe and the game thread\n");return;}
        namespace mb=mod::multiboss;
        const auto census=mb::read(*sampler);std::ostringstream o;o<<mb::text(census)<<fightCap.ask(r,lab);
        auto hex=[](uint64_t v){std::ostringstream h;h<<"0x"<<std::hex<<v;return h.str();};
        if(spawnMade.fight)o<<"MULTIBOSS mod fight (unkeyed) id "<<hex(spawnMade.fight->id&mod::spawners::NoActor)<<" territory "<<hex(spawnMade.fight->territory)<<"\n";
        for(const auto& [key,k]:spawnMade.fights)o<<"MULTIBOSS mod fight key "<<key<<" id "<<hex(k.fight.id&mod::spawners::NoActor)<<" territory "<<hex(k.fight.territory)<<"\n";
        if(farState.borrowed.active)o<<"MULTIBOSS mod borrowed (unkeyed) territory "<<hex(farState.borrowed.territory)<<" fight "<<hex(farState.borrowed.id)<<"\n";
        for(const auto& [key,f]:farState.keyed)o<<"MULTIBOSS mod borrowed key "<<key<<" territory "<<hex(f.territory)<<" fight "<<hex(f.id)<<(f.shared?" shared":"")<<(f.standIn?" stand-in":"")<<"\n";
        auto pathLine=[&](const std::string& who,const mod::spawners::Far& f){if(!f.path.path)return;std::ostringstream b;b.setf(std::ios::fixed);b.precision(1);
            b<<f.path.by[0]<<","<<f.path.by[1]<<","<<f.path.by[2];
            if(f.path.mode==mod::spawners::PathMode::Toward)b<<", turned "<<f.path.turn<<" deg, stretched x"<<f.path.stretch;
            o<<"MULTIBOSS mod titan path "<<hex(f.path.path)<<" ("<<f.path.nodes.size()<<" nodes) path="<<mod::spawners::pathName(f.path.mode)<<": first node moved by "<<b.str()<<" with "<<who<<"'s territory\n";};
        if(farState.borrowed.active)pathLine("the unkeyed far fight",farState.borrowed);
        for(const auto& [key,f]:farState.keyed)pathLine("key "+std::to_string(key),f);
        o<<mod::spawners::holdText(*sampler,sampler->base,farState,holdApi?*holdApi:mod::spawners::HoldApi{});
        for(const auto& k:farState.kept)o<<"MULTIBOSS mod kept "<<mod::spawners::typeName(k.type)<<" territory "<<hex(k.territory)<<" parameter "<<hex(mb::parameterOf(*sampler,k.territory))
            <<(census.firstParameter&&mb::parameterOf(*sampler,k.territory)==census.firstParameter?" (C+0xc0: the first fight's)":"")<<"\n";
        for(size_t i=0;i<arenaLoads.size();++i)if(arenaLoads[i].active)
            o<<"MULTIBOSS mod arena "<<(i?"whale":"titan")<<" territory "<<hex(arenaLoads[i].territory)<<" listed "<<arenaLoads[i].listed
             <<(arenaLoads[i].poolSet?" pool "+std::to_string(arenaLoads[i].pool)+" (R+0x20 was "+std::to_string(arenaLoads[i].poolOriginal)+")":std::string())
             <<(arenaLoads[i].entitiesSet?" entity slots "+std::to_string(arenaLoads[i].pool)+" (R+0x24 was "+std::to_string(arenaLoads[i].entitiesOriginal)+")":std::string())<<"\n";
        std::vector<uint64_t> held;for(auto& t:mod::spawners::readTerritories(*sampler,sampler->base,mod::spawners::readUnits(*sampler,sampler->base)))held.push_back(t.address);
        for(auto& k:farState.kept)held.push_back(k.territory);
        const auto no=mb::refusal(census,{},held,fightCap.value);
        o<<"MULTIBOSS next fight: "<<(no.empty()?std::string("allowed"):"refused: "+no)<<"\n";
        note(o.str().c_str());}
    // retryUntil: a cleanup line tried again (0: from the command path).
    // arenascene / arenaload / arenaloaded / arenaunload (arenaload.h). A load that reads complete asks the keeps once:
    // catcherkeep of the boss's type (the nearest listed territory: the arena's), and for the scene route arenakeep 1 as
    // after a replay. By Location the mod's own streaming request keeps the arena's objects, so catcherkeep is all
    // catcherfar needs; arenaunload waits for catcherfar_drop 1.
    // The result: Complete when the command ran (arenaloaded: the load complete), Waiting (arenaloaded only) or Refused;
    // last: the last row it logged (its reason).
    mod::arenaload::Progress runArenaLoad(const mod::arenaload::Command& c,bool gameContext,std::string* last=nullptr){
        namespace al=mod::arenaload;
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        // Which kind's load: the one named; else the only one asked (arenaloaded polls each, arenaunload needs a name
        // while more than one is loaded); a load never takes another kind's state.
        std::vector<size_t> which;
        if(c.kind)which.push_back(arenaIndex(*c.kind));
        else if(c.boss)which.push_back(arenaIndex(*c.boss));
        else if(c.verb==al::Verb::Loaded||c.verb==al::Verb::Unload){for(size_t i=0;i<arenaLoads.size();++i)if(arenaLoads[i].active)which.push_back(i);}
        if(c.verb==al::Verb::Unload&&which.size()>1){note("ARENALOAD arenaunload refused: more than one arena is loaded: arenaunload KIND; nothing written\n");return al::Progress::Refused;}
        if(which.empty())which.push_back(0);
        if(c.verb==al::Verb::Loaded&&which.size()>1){
            al::Progress worst=al::Progress::Complete;
            for(size_t i:which){al::Command one=c;one.kind=mod::arenakinds::Kind(i);one.boss=mod::arenakinds::info(*one.kind).planBoss;const auto p=runArenaLoad(one,gameContext,last);
                if(p==al::Progress::Refused)worst=p;else if(p==al::Progress::Waiting&&worst==al::Progress::Complete)worst=p;}
            return worst;}
        al::State& state=arenaLoads[which[0]];
        if(c.verb==al::Verb::Load&&c.sceneRoute)for(size_t i=0;i<arenaLoads.size();++i)if(i!=which[0]&&arenaLoads[i].active){
            note("ARENALOAD scene route refused: the other boss's arena is loaded (the scene route is one at a time); nothing written\n");return al::Progress::Refused;}
        // farFight: a far fight borrows this load's territory (the unkeyed one: any territory, as before keyed fights).
        bool borrowing=farState.borrowed.active;   // (not `far`: a Windows macro)
        for(const auto& [key,f]:farState.keyed)if(state.territory&&f.territory==state.territory)borrowing=true;
        al::Gate g{config.puppetProbe&&!cargoCommand.empty(),gameContext,
            cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13))),borrowing};
        g.kept=[this](uint64_t territory){for(const auto& k:farState.kept)if(k.territory==territory)return true;return false;};
        g.poolLimit=std::max({al::MaxPool,fightCap.value,bossPoolAsk});   // pool N up to the lab's keyed-fight limit (multiboss cap) or the boss API's ask
        // The research's rule 3: C+0xc0 names the first fight's parameter until every record is gone.
        g.first=[this](uint64_t territory){return mod::multiboss::firstData(mod::multiboss::read(*sampler),mod::multiboss::parameterOf(*sampler,territory));};
        const auto log=[this,last](const std::string& row){note(row.c_str());if(last){auto r=row;while(!r.empty()&&r.back()=='\n')r.pop_back();const auto nl=r.rfind('\n');*last=nl==std::string::npos?r:r.substr(nl+1);}};
        al::Api api=al::native(sampler->base);
        if(c.verb!=al::Verb::Scene&&g.lab&&g.thread){
            // The listing is the spawners' (their prologue checks throw): without it the by-Location route refuses.
            try{const auto listing=mod::spawners::nativeFar(*sampler);api.list=listing.list;api.unlist=listing.unlist;}
            catch(const std::exception& e){note((std::string("ARENALOAD listing adapter unavailable: ")+e.what()+"\n").c_str());}}
        using P=al::Progress;
        if(c.verb==al::Verb::Scene)return al::scene(*sampler,c,g,api,state,log)?P::Complete:P::Refused;
        if(c.verb==al::Verb::Load)return al::load(*sampler,c,g,api,state,log)?P::Complete:P::Refused;
        if(c.verb==al::Verb::Unload)return al::unload(*sampler,g,api,state,log)?P::Complete:P::Refused;
        const auto progress=al::loaded(*sampler,g,api,state,log);
        if(progress==P::Complete&&!state.held){
            state.held=true;const bool stream=state.stream;
            mod::spawners::Command keep;keep.verb=mod::spawners::Verb::CatcherKeep;keep.type=al::catcherType(state.kind);
            mod::spawners::Command hold;hold.verb=mod::spawners::Verb::ArenaKeep;hold.mode=1;
            note(("ARENALOAD holds: asking catcherkeep "+std::to_string(keep.type)+(stream?"":" and arenakeep 1")+" (the SPAWN lines follow; catcherkept reads the result)\n").c_str());
            runSpawner(keep,anchorNow(),gameContext);if(!stream)runSpawner(hold,anchorNow(),gameContext);}
        return progress;
    }
    // The spawner lines' result for a caller that needs it (the titan and whale trap driver): false with spawnWhy when the
    // gate or the command refused. queue: a refused cleanup line is tried again by tickSpawners (the driver retries itself).
    std::string spawnWhy;bool spawnOk=true;
    bool runSpawner(const mod::spawners::Command& c,const mod::puppet::Anchor& anchor,bool gameContext,uint64_t retryUntil=0,bool queue=true){
        // A titan fight's release (catcherat_end 7|107) or its far fight's drop (catcherfar_drop 0): its entity, read
        // before, is taken out of the world after it (bosstrap.h TitanEntity), so no titan stays for a load to tear down.
        const uint64_t titan=gameContext?titanBefore(c):0;
        spawnWhy.clear();spawnOk=true;runSpawnerLine(c,anchor,gameContext,retryUntil,queue);
        if(spawnOk&&titan)titanLeave(titan);
        return spawnOk;}
    uint64_t titanBefore(const mod::spawners::Command& c){
#ifdef MOD_FAKE_NETWORK
        (void)c;return 0;
#else
        namespace sp=mod::spawners;using V=sp::Verb;if(!sampler)return 0;
        uint32_t id=sp::NoActor;
        if(c.verb==V::CatcherAtEnd&&c.mode%sp::NoSphere==sp::EndRelease)
            id=c.id!=sp::NoActor?c.id:spawnMade.fight?spawnMade.fight->id:spawnMade.sent?spawnMade.sent->id:sp::NoActor;
        else if(c.verb==V::CatcherFarDrop&&c.mode==0){
            if(c.keyed){auto it=farState.keyed.find(c.trap);if(it!=farState.keyed.end())id=it->second.id;}
            else if(farState.borrowed.active)id=farState.borrowed.id;}
        if((id&sp::NoActor)==sp::NoActor)return 0;
        try{std::vector<mod::bosstrap::SeenRecord> records;
            for(const auto& f:mod::multiboss::read(*sampler).fights)records.push_back({f.id,f.type,f.active,f.entity});
            return mod::bosstrap::entityToTake(records,id);}
        catch(const std::exception&){return 0;}
#endif
    }
    void spawnRefused(const std::string& why){spawnOk=false;spawnWhy=why;}
    void runSpawnerLine(const mod::spawners::Command& c,const mod::puppet::Anchor& anchor,bool gameContext,uint64_t retryUntil,bool queue){
        auto log=[this](const std::string& row){note(row.c_str());};
        mod::spawners::Gate g;g.puppetProbe=config.puppetProbe&&!cargoCommand.empty();g.gameThread=gameContext;g.inWorld=inWorldNow();g.inEvent=inEvent;g.riding=cache.local.vehicle!=0;
        g.loaded=cache.available&&!cache.gated;
        using V=mod::spawners::Verb;
        const bool warriorKeeping=c.verb==V::WarriorKeep||c.verb==V::WarriorKept||c.verb==V::WarriorDrop||c.verb==V::WarriorRestore||c.verb==V::WarriorBody;
        if(c.verb==V::HumanInv||c.verb==V::WarriorAt||c.verb==V::WarriorRelease||warriorKeeping||mod::spawners::higgsCommand(c.verb)){
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
            g.loaded=cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));}
        const char* verb=c.verb==V::CatcherAt||c.verb==V::CatcherAtMove?"catcherat":c.verb==V::MuleReinforce?"mulereinforce":nullptr;
        auto news=[&](const std::string& refused){if(verb&&spawnNews.size()<16)spawnNews.push_back({verb,refused});};   // for a job's trap (tickJobs)
        if(mod::spawners::higgsCommand(c.verb)){
            if(auto why=mod::spawners::gate(g,c);!why.empty()){log("SPAWN Higgs refused: "+why+"\n");return;}
            try{
                if(c.verb==V::HiggsInv){auto m=mod::spawners::nativeMules(*sampler);auto missions=mod::spawners::nativeMissions(*sampler);
                    mod::spawners::higgsInventory(*sampler,sampler->base,m,missions,log);return;}
                mod::spawners::HiggsContext h;h.gate=g;
                const auto context=roomExitContext(gameContext);h.replay=context.replay;h.replayPending=context.replayPending;
                h.settledWorld=mod::roomexit::restoreGate(context).empty();
                if(c.verb==V::HiggsKeep||c.verb==V::HiggsRestore||c.verb==V::HiggsAt){
                    const auto missions=mod::spawners::nativeMissions(*sampler);
                    h.missionKnown=missions.lookup&&missions.lookup(20615)!=0;
                    h.mission20615=missions.busy&&missions.busy(20615);}
                uint64_t manager=0;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
                higgsMade.world(anchor.entity,manager,g.loaded);
                // Kept is read-only and remains available even if a native prologue is damaged.
                auto api=c.verb==V::HiggsKept?mod::spawners::HiggsApi{}:mod::spawners::nativeHiggs(*sampler);
                if(c.verb==V::HiggsAt)api.ground=groundFn();   // Higgs and his ring on the ground under each point
                const size_t ownedBefore=higgsMade.owned.size();
                mod::spawners::higgsRun(*sampler,sampler->base,c,h,higgsMade,api,log);
                // A Higgs made: watched every 10 s for 60 s (whether the game keeps him; live sk1: gone within 45 s).
                if(c.verb==V::HiggsAt&&higgsMade.owned.size()>ownedBefore){higgsWatchUntil=mod::nowMs()+60000;higgsWatchNext=mod::nowMs()+10000;}
            }catch(const std::exception& e){log(std::string("SPAWN Higgs unavailable: ")+e.what()+"\n");}
            return;}
        if(c.verb==V::HumanInv){
            if(auto why=mod::spawners::gate(g,c);!why.empty()){log("SPAWN humaninv refused: "+why+"\n");return;}
            try{auto api=mod::spawners::nativeMules(*sampler);auto missions=mod::spawners::nativeMissions(*sampler);
                mod::spawners::humanInventory(*sampler,sampler->base,api,missions,log,&warriorMade.owned);}
            catch(const std::exception& e){log(std::string("SPAWN humaninv unavailable: ")+e.what()+"\n");}
            return;}
        if(warriorKeeping){   // warriors in the open world (spawners.h): keep in the replay, restore in the settled world
            if(auto why=mod::spawners::gate(g,c);!why.empty()){log("SPAWN warrior keep refused: "+why+"\n");return;}
            if(c.verb==V::WarriorKept){mod::spawners::warriorKeptRead(*sampler,sampler->base,warriorMade,log);return;}
            if(c.verb==V::WarriorRestore){auto context=roomExitContext(gameContext);
                if(auto why=mod::roomexit::restoreGate(context);!why.empty()){log("SPAWN warriorrestore refused: "+why+"\n");return;}}
            try{auto wapi=mod::spawners::nativeWarriors(*sampler);uint64_t manager=0;
                sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
                if(warriorMade.world(anchor.entity,manager,g.loaded))log("SPAWN warrior identities reset for this world\n");
                if(c.verb==V::WarriorKeep)mod::spawners::warriorKeep(*sampler,sampler->base,c,warriorMade,wapi,log);
                else if(c.verb==V::WarriorRestore)mod::spawners::warriorRestore(*sampler,sampler->base,warriorMade,wapi,log);
                else if(c.verb==V::WarriorDrop)mod::spawners::warriorDrop(*sampler,sampler->base,warriorMade,wapi,log);
                else{auto api=mod::spawners::nativeMules(*sampler);mod::spawners::warriorBody(*sampler,sampler->base,api,wapi,warriorMade,log);}}
            catch(const std::exception& e){log(std::string("SPAWN warrior keep unavailable: ")+e.what()+"\n");}
            return;}
        if(c.verb==V::MissionCheck){   // read only: also in the private room
            mod::spawners::Gate r=g;r.inWorld=true;r.inEvent=false;r.riding=false;
            if(auto why=mod::spawners::gate(r);!why.empty()){log("SPAWN refused: "+why+"\n");return;}
            try{auto m=mod::spawners::nativeMissions(*sampler);mod::spawners::missionCheck(*sampler,sampler->base,c,m,log);}
            catch(const std::exception& e){log(std::string("SPAWN unavailable: ")+e.what()+"\n");}
            return;}
        if(c.verb==V::ArenaRestore){
            auto context=roomExitContext(gameContext);
            if(auto why=mod::roomexit::restoreGate(context);!why.empty()){log("SPAWN arenarestore refused: "+why+"\n");return;}
            try{auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::arenaRestore(*sampler,sampler->base,farState,farApi,log);}
            catch(const std::exception& e){log(std::string("SPAWN unavailable: ")+e.what()+"\n");}
            return;}
        if(c.verb==V::ArenaDrop||c.verb==V::CatcherFarDrop){   // also in the private room (ak1: the test is there)
            mod::spawners::Gate r=g;r.inWorld=true;r.inEvent=false;r.riding=false;
            if(auto why=mod::spawners::gate(r);!why.empty()){log("SPAWN refused: "+why+"\n");spawnRefused(why);return;}
            try{auto farApi=mod::spawners::nativeFar(*sampler);
                if(c.verb==V::ArenaDrop)mod::spawners::arenaDrop(*sampler,sampler->base,farState,farApi,log);
                else if(!mod::spawners::catcherFarDrop(*sampler,sampler->base,c,farApi,farState,log))spawnRefused("catcherfar_drop refused (a catcher fight still runs, or arenarestore holds a listing)");}
            catch(const std::exception& e){log(std::string("SPAWN unavailable: ")+e.what()+"\n");spawnRefused(std::string("unavailable: ")+e.what());}
            return;}
        if(c.verb==V::CatcherKept){   // read only: also in the private room or a load
            mod::spawners::Gate r=g;r.inWorld=true;r.inEvent=false;r.riding=false;
            if(auto why=mod::spawners::gate(r);!why.empty()){log("SPAWN refused: "+why+"\n");return;}
            mod::spawners::catcherKept(*sampler,sampler->base,farState,log);return;}
        if(auto why=mod::spawners::gate(g,c);!why.empty()){
            // A trap's cleanup is never lost: again on a later tick (after a load it finds nothing of the old world's).
            spawnRefused(why);
            if(queue&&mod::spawners::cleanup(c)&&gameContext&&g.puppetProbe&&spawnRetry.size()<16){
                if(!retryUntil)log("SPAWN cleanup line waits: "+why+"\n");
                spawnRetry.push_back({c,retryUntil?retryUntil:mod::nowMs()+SpawnRetryMs});return;}
            log("SPAWN refused: "+why+"\n");news(why);return;}
        std::optional<mod::spawners::Vec3> porter;if(anchor.pose.available)porter=mod::puppet::transform(anchor.pose).position;
        try{
            if((c.verb==V::CatcherAt||c.verb==V::CatcherFar)&&c.keyed&&!keyFree(c.trap)){
                const std::string why="key "+std::to_string(c.trap)+" has a fight running (catcherat_end 2|7 ID first)";
                log("SPAWN refused: "+why+"\n");news(why);spawnRefused(why);}
            else if(c.verb==V::CatcherAt||c.verb==V::CatcherAtMove){
                auto api=mod::spawners::nativeCatcher(*sampler);auto r=mod::spawners::catcherAt(*sampler,sampler->base,c,api,log);
                news(r.refused);
                if(r.refused.empty()&&c.keyed)spawnMade.fights[c.trap]={r,c.at};
                else if(r.refused.empty()){spawnMade.fight=r;spawnMade.point=c.at;}}
#ifndef MOD_MUTANT_VISIT_END_REFUSED
            // The fight this game shows for a visit (fights.h) was started by the fights, not by catcherat: a convoy trap's
            // cleanup ends that copy (sent back, no cleared area left). Without this the line was refused ("no catcher
            // fight made here") and the copy outlived the visit (game_offsets.md, "A catcher fight left running when its
            // area unloads").
            else if(c.verb==V::CatcherAtEnd&&!spawnMade.fight&&(c.mode%mod::spawners::NoSphere==1||c.mode%mod::spawners::NoSphere==4)&&fights&&fights->shown()){
                if(!fights->endCopy("catcherat_end"))log("SPAWN catcherat_end: the fight shown here for a visit is over or was sent back already\n");}
#endif
            else if(c.verb==V::CatcherAtEnd&&c.id!=mod::spawners::NoActor&&!(spawnMade.fight&&(spawnMade.fight->id&mod::spawners::NoActor)==c.id)
                    &&!(spawnMade.sent&&(spawnMade.sent->id&mod::spawners::NoActor)==c.id)){
                // One fight by its id among the keyed fights made here (catcherat_end 2|7|102|107 ID).
                auto api=mod::spawners::nativeCatcher(*sampler);
                auto before=mod::spawners::clearedSpheres(*sampler,sampler->base);
                const auto* k=spawnMade.byId(c.id);
                const bool sent=mod::spawners::catcherEnd(*sampler,sampler->base,c,api,k?&k->fight:nullptr,k?&k->point:nullptr,log);
                if(!sent)spawnRefused("catcherat_end did not end fight "+std::to_string(c.id)+" (the mod log says why)");
                else{if(c.mode%mod::spawners::NoSphere==mod::spawners::EndRelease)spawnMade.forget(c.id);
                    if(c.mode>=mod::spawners::NoSphere)spawnMade.keep.arm(std::move(before),spawnLook(),mod::nowMs());}}
            else if(c.verb==V::CatcherAtEnd){
                auto api=mod::spawners::nativeCatcher(*sampler);
                auto before=mod::spawners::clearedSpheres(*sampler,sampler->base);
                // A release (7 / 107) may follow a command 1 or 4 the boss did not answer: that fight is remembered as sent.
                const bool release=c.mode%mod::spawners::NoSphere==mod::spawners::EndRelease;
                const auto* last=spawnMade.fight?&*spawnMade.fight:release&&spawnMade.sent?&*spawnMade.sent:nullptr;
                if(c.id!=mod::spawners::NoActor&&release&&spawnMade.sent&&(spawnMade.sent->id&mod::spawners::NoActor)==c.id)last=&*spawnMade.sent;
                const bool sent=mod::spawners::catcherEnd(*sampler,sampler->base,c,api,last,spawnMade.point?&*spawnMade.point:nullptr,log);
                if(!sent)spawnRefused("catcherat_end did not end the fight (the mod log says why)");
                if(sent){   // ended: a second command finds no fight of ours
                    if(release)spawnMade.sent.reset();else if(spawnMade.fight)spawnMade.sent=spawnMade.fight;
                    spawnMade.fight.reset();spawnMade.point.reset();
                    if(c.mode>=mod::spawners::NoSphere)spawnMade.keep.arm(std::move(before),spawnLook(),mod::nowMs());}}
            else if(c.verb==V::CatcherKeepNear){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::catcherKeepNear(*sampler,sampler->base,c,porter,farState,farApi,log);}
            else if(c.verb==V::ArenaRestore){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::arenaRestore(*sampler,sampler->base,farState,farApi,log);}
            else if(c.verb==V::ArenaKeep){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::arenaKeep(*sampler,sampler->base,c,farState,farApi,log);}
            else if(c.verb==V::ArenaDrop){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::arenaDrop(*sampler,sampler->base,farState,farApi,log);}
            else if(c.verb==V::CatcherKeep){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::catcherKeep(*sampler,sampler->base,c,porter,farState,farApi,log);}
            else if(c.verb==V::GhostKeep){
                // The ghost's fight crashed live on an emitter sampling an empty path (sk3): the guard first.
                if(auto no=mod::spawners::installEmptyPathGuard(*sampler);!no.empty()){log("SPAWN ghostkeep refused: the emitter path guard: "+no+"\n");spawnRefused("ghostkeep refused: "+no);}
                else{log("SPAWN emitter path guard in place (0x32d51a3)\n");auto farApi=mod::spawners::nativeFar(*sampler);
                    if(!mod::spawners::ghostKeep(*sampler,sampler->base,farState,farApi,log))spawnRefused("ghostkeep refused (the mod log says why)");}}
            else if(c.verb==V::CatcherFar){
                auto api=mod::spawners::nativeCatcher(*sampler);auto farApi=mod::spawners::nativeFar(*sampler);farApi.porter=porter;
                auto r=mod::spawners::catcherFar(*sampler,sampler->base,c,api,farApi,farState,log);
                if(r.refused.empty()&&c.keyed)spawnMade.fights[c.trap]={r,c.at};
                else if(r.refused.empty()){spawnMade.fight=r;spawnMade.point=c.at;}else spawnRefused(r.refused);}
            else if(c.verb==V::MissionStart){auto m=mod::spawners::nativeMissions(*sampler);mod::spawners::missionStart(*sampler,sampler->base,c,m,log);}
            else if(c.verb==V::SceneFact){auto facts=mod::spawners::nativeFacts(*sampler);mod::spawners::sceneFact(*sampler,sampler->base,c,facts,log);}
            else if(c.verb==V::CatcherFarDrop){auto farApi=mod::spawners::nativeFar(*sampler);if(!mod::spawners::catcherFarDrop(*sampler,sampler->base,c,farApi,farState,log))spawnRefused("catcherfar_drop refused");}
            else if(c.verb==V::WarriorAt||c.verb==V::WarriorRelease){
                auto api=mod::spawners::nativeMules(*sampler);uint64_t manager=0;
                sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
                if(warriorMade.world(anchor.entity,manager,g.loaded))log("SPAWN warrior identities reset for this world\n");
                if(c.verb==V::WarriorAt)mod::spawners::warriorAt(*sampler,sampler->base,c,api,warriorMade,log);
                else mod::spawners::warriorRelease(*sampler,sampler->base,api,warriorMade,log);}
            else if(c.verb==V::MuleReinforce){
                auto api=mod::spawners::nativeMules(*sampler);
                auto made=mod::spawners::muleReinforce(*sampler,sampler->base,c,api,porter,log);
                news(made.empty()?std::string("no MULEs made (the mod log says why)"):std::string());
                spawnMade.addMules(c.trap,made);}
            else{auto api=mod::spawners::nativeMules(*sampler);   // this key's MULEs only (a job trap's, or the lab's own)
                auto ids=spawnMade.takeMules(c.trap);spawnMade.addMules(c.trap,mod::spawners::muleRelease(*sampler,sampler->base,c,api,ids,log));}
        }catch(const std::exception& e){log(std::string("SPAWN unavailable: ")+e.what()+"\n");news(std::string("unavailable: ")+e.what());spawnRefused(std::string("unavailable: ")+e.what());}
    }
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
    bool arenaAnyFight() const {for(auto& t:arenaTraps)if(t.phase()==mod::bosstrap::Phase::Fighting||t.fightMine())return true;return false;}
    // The catcher id of a driver's fight made in this world (NoActor: none).
    uint32_t arenaFightId(size_t i) const {
        if(arenaKey[i]){auto it=spawnMade.fights.find(*arenaKey[i]);return it==spawnMade.fights.end()?mod::spawners::NoActor:it->second.fight.id&mod::spawners::NoActor;}
        return spawnMade.fight?spawnMade.fight->id&mod::spawners::NoActor:mod::spawners::NoActor;}
    std::array<std::string,2> arenaWhyNoted;
#ifdef MOD_FAKE_NETWORK
    std::array<mod::bosstrap::Sandbox,2> fakeArenas;   // the fake world's arenas, far fights and world (mod_test_arena_trap)
#endif
    // The boss API (bossapi.h): titans, whales, octopuses and quads placed at will. Its Director is stepped on the game thread (tickBosses);
    // its executor is the lab lines' own functions, so every check of theirs applies.
    mod::bossapi::Director bosses;uint32_t bossPoolAsk=0;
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
    static uint8_t* newParamPool(size_t n){   // committed read-write mod memory (the game reads it through the component)
#ifdef _WIN32
        return static_cast<uint8_t*>(VirtualAlloc(nullptr,n,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
#else
        return static_cast<uint8_t*>(std::calloc(1,n));
#endif
    }
    // A held boss's territory: its fight ends when the porter leaves it (live sc5, sc6: the quad's 140 m ended at 173 m;
    // the titans' 400 m never did). Its radius T+0x80 raised to bossapi::HeldTerritoryM for held fights, the original
    // written back when the kind's arena is given back (territory -> original radius).
    std::map<uint64_t,std::pair<float,mod::bossapi::Kind>> keptRadius;
    void keepTerritory(uint64_t T,mod::bossapi::Kind k){
#ifndef MOD_FAKE_NETWORK
        if(!T||!sampler||keptRadius.count(T))return;
        float r=0;if(!sampler->readStrict(T+mod::arenaload::TerritoryRadius,&r,4)||!std::isfinite(r)||r<=0)return;
        const float want=float(mod::bossapi::heldTerritory(r));if(want<=r)return;
        keptRadius[T]={r,k};*reinterpret_cast<float*>(T+mod::arenaload::TerritoryRadius)=want;
        note(("BOSSAPI "+std::string(mod::bossapi::name(k))+" territory radius "+std::to_string(int(r))+" -> "+std::to_string(int(want))+" m while held (its fight ends when the porter leaves it)\n").c_str());
#else
        (void)T;(void)k;
#endif
    }
    void giveTerritories(mod::bossapi::Kind k){
        for(auto it=keptRadius.begin();it!=keptRadius.end();){
            if(it->second.second!=k){++it;continue;}
#ifndef MOD_FAKE_NETWORK
            float now=0;if(sampler&&sampler->readStrict(it->first+mod::arenaload::TerritoryRadius,&now,4)&&now==float(mod::bossapi::heldTerritory(it->second.first)))
                *reinterpret_cast<float*>(it->first+mod::arenaload::TerritoryRadius)=it->second.first;
#endif
            it=keptRadius.erase(it);}}   // despawned bosses' territories still to drop (key -> since)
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
    void tickPendingDrops(uint64_t now){
        if(pendingDrops.empty()||now<pendingDropsNext)return;pendingDropsNext=now+250;
        for(auto it=pendingDrops.begin();it!=pendingDrops.end();){
            if(!farState.keyed.count(it->first)){it=pendingDrops.erase(it);continue;}
            mod::spawners::Command d;d.verb=mod::spawners::Verb::CatcherFarDrop;d.mode=0;d.keyed=true;d.trap=it->first;
            if(runSpawner(d,anchorNow(),true,0,false)){note(("BOSSAPI "+mod::bosstrap::hexText(it->first)+" territory given back "+std::to_string(now-it->second)+" ms after the despawn\n").c_str());it=pendingDrops.erase(it);}
            else ++it;}}   // held octopus/quad bodies put back on their circle (bossapi::putBack)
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
        {bool off=sceneFogLab;   // weather=off (trapopts.h) of a group not gone yet
         for(const auto& [k,g]:spawnReg.groups())off=off||(g.p.options.get("weather")=="off"&&g.state!=mod::spawnreg::State::Gone&&g.state!=mod::spawnreg::State::Refused);
         sceneFog.want(off);}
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
                 if(g.p.options.get("mercy")=="true")mercy=true;
                 if(g.p.kind=="quad"&&g.p.options.get("kind.reinforce")=="false")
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
    bool ghostCopyKept(){for(const auto& k:farState.kept)if(k.copy&&mod::spawners::intact(*sampler,sampler->base,k).empty())return true;return false;}
    bool ghostSourceKept(){for(const auto& k:farState.kept)if(!k.copy&&(k.type==0||k.type==1)&&mod::spawners::intact(*sampler,sampler->base,k).empty())return true;return false;}
    void runBossLine(const mod::bossapi::Command& c){
        namespace ba=mod::bossapi;
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("BOSSAPI refused: needs puppet_probe (the lab's command files)\n");return;}
        std::string why;
        if(c.verb==ba::Verb::Census){note(bosses.census().c_str());return;}
        if(c.verb==ba::Verb::Release){
            if(c.all){note(("BOSSAPI "+std::to_string(bosses.releaseAll())+" boss(es) to release\n").c_str());return;}
            note(bosses.release(*c.key,why)?"BOSSAPI release asked\n":("BOSSAPI release refused: "+why+"\n").c_str());return;}
        const auto keys=bosses.place(c.placement,why);
        if(keys.empty()){note(("BOSSAPI bossplace refused: "+why+"\n").c_str());return;}
        std::ostringstream o;o<<"BOSSAPI queued "<<keys.size()<<" "<<ba::name(c.placement.kind)<<"(s), "<<ba::name(c.placement.behaviour)<<", keys";
        for(auto k:keys)o<<" 0x"<<std::hex<<k<<std::dec;
        o<<"; `bosses` reads their progress, `bossrelease KEY|all` gives them back\n";note(o.str().c_str());}
    void tickBosses(uint64_t now){
#ifdef MOD_FAKE_NETWORK
        (void)now;
#else
        tickGhostTraces(now);tickQuadTraces(now);tickPlacedSpheres(now);tickPendingDrops(now);
        if(!sampler||!bosses.busy())return;
        namespace ba=mod::bossapi;namespace sp=mod::spawners;namespace al=mod::arenaload;using R=ba::Result;
        const auto l=spawnLook();ba::Look look{l.loaded&&l.inWorld,l.porter,l.manager};
        {const auto going=worldGoing();look.gameOver=going.first;look.loading=going.second;}
        {const auto a=anchorNow();if(a.entity&&a.pose.available){look.porterKnown=true;look.porterAt={a.pose.position[0],a.pose.position[1],a.pose.position[2]};}}
        auto log=[this](const std::string& row){note(row.c_str());};
        auto idOf=[this](uint32_t key){auto it=spawnMade.fights.find(key);return it==spawnMade.fights.end()?sp::NoActor:it->second.fight.id&sp::NoActor;};
        auto record=[this,idOf](uint32_t key)->std::optional<mod::multiboss::Fight>{const uint32_t id=idOf(key);if(id==sp::NoActor)return std::nullopt;
            for(const auto& f:mod::multiboss::read(*sampler).fights)if(f.active&&f.id==id)return f;
            return std::nullopt;};
        // The arena kind of each boss (arenakinds.h): titan and whale, the octopus and the quad by their arena files; the
        // ghost's source is the octopus's arena (its territory template is copied: spawners.h ghostKeep).
        auto arena=[](ba::Kind k){using AK=mod::arenakinds::Kind;static const AK a[]={AK::Titan,AK::Whale,AK::Octopus,AK::Quad,AK::Octopus};return a[size_t(k)];};
        auto command=[arena](ba::Kind k,al::Verb v){al::Command c;c.verb=v;c.kind=arena(k);const auto& i=mod::arenakinds::info(*c.kind);c.boss=i.planBoss;c.uuid=i.sceneUuid;return c;};
        ba::Exec x;x.log=log;
        x.load=[this,command,arena](ba::Kind k,uint32_t pool,std::string& why){
            if(k==ba::Kind::Ghost){
                if(pool>1){why="the ghost's unit is the area file's own, with a pool of 1";return R::Refused;}
                if(ghostSourceKept()){ghostArena=false;return R::Ok;}   // an octopus or quad territory kept already: copied from it
                // The octopus's own load (or the lab's) of the same arena: shared, its territory copied once it is kept (live bd1).
                if(arenaLoads[arenaIndex(arena(k))].active){ghostArena=false;return R::Ok;}
                // The octopus arena with the octopus's own pool, so an octopus asked later shares this load (live bd1).
                al::Command c=command(k,al::Verb::Load);c.templateRoute=true;c.pool=mod::bossapi::PoolHeadroom;bossPoolAsk=c.pool;
                const auto p=runArenaLoad(c,true,&why);bossPoolAsk=0;
                if(p!=al::Progress::Complete)return R::Refused;ghostArena=true;return R::Ok;}
            // The octopus arena loaded for the ghost already (live bd1: the octopus waited behind it for ever): the octopus
            // takes that load over (the ghost keeps its copy), so either order works.
            if(k==ba::Kind::Octopus&&ghostArena&&arenaLoads[arenaIndex(arena(k))].active){ghostArena=false;note("BOSSAPI octopus: the arena the ghost loaded is shared\n");return R::Ok;}
            al::Command c=command(k,al::Verb::Load);c.templateRoute=true;
            c.pool=pool>1?pool:0;bossPoolAsk=pool;const auto p=runArenaLoad(c,true,&why);bossPoolAsk=0;return p==al::Progress::Complete?R::Ok:R::Refused;};
        x.loaded=[this,command](ba::Kind k,std::string& why){
            if(k==ba::Kind::Ghost&&!ghostArena&&ghostSourceKept()){   // the source is kept: the copy is all that is left
                if(!ghostCopyKept()){sp::Command g;g.verb=sp::Verb::GhostKeep;runSpawner(g,anchorNow(),true,0,false);}
                if(ghostCopyKept())return R::Ok;why="ghostkeep refused (the mod log says why)";return R::Refused;}
            const auto p=runArenaLoad(command(k,al::Verb::Loaded),true,&why);
            if(p==al::Progress::Refused)return R::Refused;if(p==al::Progress::Waiting)return R::Waiting;
            if(k==ba::Kind::Ghost){
                if(!arenaKept(0)){sp::Command keep;keep.verb=sp::Verb::CatcherKeep;keep.type=0;runSpawner(keep,anchorNow(),true,0,false);}
                if(!arenaKept(0)){why="the octopus territory is not kept yet";return R::Waiting;}
                if(!ghostCopyKept()){sp::Command g;g.verb=sp::Verb::GhostKeep;runSpawner(g,anchorNow(),true,0,false);}
                if(ghostCopyKept())return R::Ok;why="ghostkeep refused (the mod log says why)";return R::Refused;}
            const uint8_t type=ba::catcherType(k);if(arenaKept(type))return R::Ok;
            sp::Command keep;keep.verb=sp::Verb::CatcherKeep;keep.type=type;runSpawner(keep,anchorNow(),true,0,false);
            if(arenaKept(type))return R::Ok;why="the arena's territory is not kept yet";return R::Waiting;};
        x.unload=[this,arena,command](ba::Kind k,std::string& why){
            giveTerritories(k);
            sp::Gate g;g.puppetProbe=config.puppetProbe&&!cargoCommand.empty();g.gameThread=true;g.inWorld=true;g.loaded=cache.available&&!cache.gated;
            if(auto no=sp::gate(g);!no.empty()){why=no;return R::Refused;}
            auto farApi=sp::nativeFar(*sampler);size_t held=0;sp::giveBack(*sampler,sampler->base,farState,farApi,ba::catcherType(k),[this](const std::string& row){note(row.c_str());},&held);
            if(held){why=std::to_string(held)+" kept territory(ies) stay held";return R::Refused;}
            if(k==ba::Kind::Ghost){   // the copy freed above; the octopus arena only when it was loaded for the ghost
                if(!ghostArena)return R::Ok;
                sp::giveBack(*sampler,sampler->base,farState,farApi,0,[this](const std::string& row){note(row.c_str());},&held);
                if(held){why=std::to_string(held)+" octopus territory(ies) stay held";return R::Refused;}}
            if(!arenaLoads[arenaIndex(arena(k))].active){if(k==ba::Kind::Ghost)ghostArena=false;return R::Ok;}
            const bool done=runArenaLoad(command(k,al::Verb::Unload),true,&why)==al::Progress::Complete;
            if(done&&k==ba::Kind::Ghost)ghostArena=false;
            return done?R::Ok:R::Refused;};
        x.spawn=[this](uint32_t key,ba::Kind k,const ba::Vec3& at,ba::Behaviour b,std::string& why){
            // The ghost's territory has no scene record: catcherfar's stand-in (S 1) is set there for its fight.
            sp::Command c;c.verb=sp::Verb::CatcherFar;c.at=at;c.hasAt=true;c.type=ba::catcherType(k);c.mode=k==ba::Kind::Ghost?1:0;c.keyed=true;c.trap=key;c.fights=uint8_t(mod::multiboss::MaxFights);
            {const auto g=groundUnder(at[0],at[1],at[2]);if(g.found)c.at[2]=g.z;}   // each boss of a group on the ground under its own point
            // A held whale roams its route like any whale; its own OverridePosition holds it (x.anchor below).
            c.path=b==ba::Behaviour::Hold&&k==ba::Kind::Titan?sp::PathMode::Hold:b==ba::Behaviour::Toward?sp::PathMode::Toward:sp::PathMode::Move;
            // A titan's drawn route or following the porter: its own path (spawners.h path=route|follow).
            if(const auto it=bosses.bosses().find(key);it!=bosses.bosses().end()&&k==ba::Kind::Titan){
                if(it->second.follow)c.path=sp::PathMode::Follow;
                else if(!it->second.route.empty()){c.path=sp::PathMode::Route;c.routeMode=it->second.routeMode;for(const auto& q:it->second.route)c.route.push_back({q[0],q[1],q[2]});}}
            if(runSpawner(c,anchorNow(),true,0,false))return R::Ok;why=spawnWhy;return R::Refused;};
        x.entity=[record](uint32_t key)->uint64_t{const auto f=record(key);return f?f->entity:0;};
        x.fighting=[record](uint32_t key){return record(key).has_value();};
        // An instant despawn (owner direction 2026-11-25): the catcher actor released by id (its record ends by the game's
        // own cleanup), its body out of the world at once (a titan through titanLeave's checks, any other kind through
        // bodyLeave), then the territory's drop; a drop the catcher manager still blocks (C+0xc0 names the first fight's
        // data until it removed every record; live gz1: 1 s and more) is left to tickPendingDrops, the boss is gone.
        x.end=[this,idOf,record](uint32_t key,std::string& why){
            const uint32_t id=idOf(key);bool running=false;
            const auto f=record(key);const uint64_t body=f?f->entity:0;const unsigned type=f?f->type:255;
            if(id!=sp::NoActor)for(uint32_t r:sp::readFight(*sampler,sampler->base).ids)running=running||(r&sp::NoActor)==id;
            if(running){sp::Command c;c.verb=sp::Verb::CatcherAtEnd;c.mode=sp::NoSphere+sp::EndRelease;c.id=id;
                if(!runSpawner(c,anchorNow(),true,0,false)){why=spawnWhy;return R::Refused;}
                if(body&&type!=3)bodyLeave(body);}
            else if(id!=sp::NoActor)spawnMade.forget(id);
            if(farState.keyed.count(key)){sp::Command d;d.verb=sp::Verb::CatcherFarDrop;d.mode=0;d.keyed=true;d.trap=key;
                if(!runSpawner(d,anchorNow(),true,0,false)){
                    if(!pendingDrops.count(key))note(("BOSSAPI "+mod::bosstrap::hexText(key)+" its territory is given back once the catcher manager lets go ("+spawnWhy+"); the boss is gone\n").c_str());
                    pendingDrops.emplace(key,mod::nowMs());}}
            return R::Ok;};
        x.whaleFix=[this,record](uint32_t key)->std::string{const auto f=record(key);if(!f||!f->entity)return "no entity";
            return ba::whaleFix(*sampler,f->entity,mod::multiboss::parameterOf(*sampler,f->territory),[](uint64_t at,uint64_t value){*reinterpret_cast<uint64_t*>(at)=value;});};
        // A held whale: the game's own MsgDsNotify OverridePosition sent to its entity on the game thread (bossapi.h).
        x.anchor=[this,record](uint32_t key,const ba::Vec3& at,bool on,std::string& why)->R{const auto f=record(key);if(!f||!f->entity){why="no entity";return R::Refused;}
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            // The octopus, the quad and the ghost: every writer of their body's and catcher actor's place clamped to their
            // radius (moverclamp.h), put at the point once, put back each tick; their territory kept around the porter.
            {const auto it=bosses.bosses().find(key);
             if(on&&it!=bosses.bosses().end())keepTerritory(f->territory,it->second.kind);
             if(it!=bosses.bosses().end()&&ba::clampHeld(it->second.kind)){
                if(!on){mod::moverclamp::release(f->entity);if(const uint64_t a=ba::catcherActor(*sampler,f->id,ba::catcherType(it->second.kind)))mod::moverclamp::release(a);return R::Ok;}
                if(!mod::moverclamp::installed()){try{mod::moverclamp::install(*sampler);note("MOVERCLAMP held catchers kept within their hold radius (10 m by default) of their points (the mover's commit, the entity transform setter, the catcher actor's setter)\n");}
                    catch(const std::exception& e){why=std::string("the mover clamp is not installed: ")+e.what();return R::Refused;}}
                const double radius=it->second.radius;
                // Its catcher actor drives its body (live sc3, QUADTRACE: entity = actor+0x28 at every move): the actor is
                // held as well (the actor setter's clamp) and both are put at the point once.
                // Held through the catcher actor class's setter slot only (live sc4): an actor of another class is not held.
                uint64_t actor=ba::catcherActor(*sampler,f->id,ba::catcherType(it->second.kind));
                if(actor&&!mod::moverclamp::catcherActor(*sampler,actor)){note(("BOSSAPI "+std::string(ba::name(it->second.kind))+" actor 0x"+[a=actor]{std::ostringstream h;h<<std::hex<<a;return h.str();}()+" is not of the catcher actor class: not held, not placed\n").c_str());actor=0;}
                if(!mod::moverclamp::hold(f->entity,at[0],at[1],radius)||(actor&&!mod::moverclamp::hold(actor,at[0],at[1],radius))){why="the held table is full";return R::Refused;}
                const uint64_t B=sampler->base;
                const auto placed=ba::placeAt(*sampler,f->entity,at,[B](uint64_t e,const ba::Transform* t){reinterpret_cast<void(*)(uint64_t,const ba::Transform*)>(B+ba::SetTransform)(e,t);});
                if(actor){ba::Transform t{};if(sampler->readStrict(actor+mod::moverclamp::ActorPlace,t.position,24)&&sampler->readStrict(actor+mod::moverclamp::ActorBasis,t.basis,36)){
                    for(int i=0;i<3;++i)t.position[i]=at[size_t(i)];mod::moverclamp::setActor(actor,reinterpret_cast<const uint8_t*>(&t));}}
                note(("BOSSAPI "+std::string(ba::name(it->second.kind))+(placed.empty()?" placed at its point":" not placed: "+placed)+(actor?", its actor too":", no actor found")
                      +", held within "+std::to_string(int(radius))+" m; the clamps have moved "+std::to_string(mod::moverclamp::clamped())+" position(s) so far\n").c_str());
                return R::Ok;}}
            const uint64_t B=sampler->base;
            why=ba::whaleAnchor(*sampler,f->entity,at,on,[B](uint64_t e,ba::NotifyMessage* m){reinterpret_cast<void(*)(uint64_t,ba::NotifyMessage*,int)>(B+ba::SendNotify)(e,m,0);});
            // The mover clamp (whaleclamp.h): the override alone did not hold a whale that attacks (live wh4).
            {std::string w;const uint64_t W=ba::whaleComponent(*sampler,f->entity,w);
             const auto bit=bosses.bosses().find(key);const double radius=bit!=bosses.bosses().end()?bit->second.radius:mod::whaleclamp::DefaultRadius;
             if(W&&on&&why.empty()){if(!mod::whaleclamp::installed()){try{mod::whaleclamp::install(*sampler);note("WHALECLAMP held whales' mover positions kept within their hold radius of their points\n");}
                     catch(const std::exception& e){note((std::string("WHALECLAMP not installed: ")+e.what()+"\n").c_str());}}
                 mod::whaleclamp::hold(W,at[0],at[1],at[2],radius);
                 // Its entity's other writers as well (the entity setter, the mover's commit, the component-owner setter):
                 // live sc6 saw held whales leave their points in their attack with the mover clamp alone.
                 if(!mod::moverclamp::installed()){try{mod::moverclamp::install(*sampler);}catch(const std::exception& e){note((std::string("MOVERCLAMP not installed: ")+e.what()+"\n").c_str());}}
                 if(mod::moverclamp::installed())mod::moverclamp::hold(f->entity,at[0],at[1],radius);}
             else if(W&&!on){mod::whaleclamp::release(W);mod::moverclamp::release(f->entity);}}
            return why.empty()?R::Ok:R::Refused;
#else
            (void)at;(void)on;why="needs the game";return R::Refused;
#endif
        };
        x.anchored=[this,record](uint32_t key){const auto f=record(key);if(!f||!f->entity)return -1;
            const auto it=bosses.bosses().find(key);
            if(it!=bosses.bosses().end()&&ba::clampHeld(it->second.kind))return mod::moverclamp::holding(f->entity)?1:0;
            return ba::whaleAnchored(*sampler,f->entity);};
        try{bosses.step(look,x,now);}catch(const std::exception& e){note((std::string("BOSSAPI step unavailable: ")+e.what()+"\n").c_str());}
        tickBossOptions(now);
        // A held octopus or quad whose body is beyond its hold radius is put back on its circle (live sc5: the clamped actor
        // stayed on the 10 m circle while the quad's body walked 29 m; the body's own writer is not found).
        for(const auto& [key,b]:bosses.bosses()){
            if(b.state!=ba::State::Fighting||!b.anchored||!b.entity||!ba::clampHeld(b.kind))continue;
            ba::Vec3 body{};if(!sampler->readStrict(b.entity+ba::EntityPosition,body.data(),24))continue;
            const auto to=ba::putBack(b.at,body,b.radius);if(!to)continue;
            const uint64_t B=sampler->base;
            if(ba::placeAt(*sampler,b.entity,*to,[B](uint64_t e,const ba::Transform* t){reinterpret_cast<void(*)(uint64_t,const ba::Transform*)>(B+ba::SetTransform)(e,t);}).empty())++putBacks;}
        if(putBacks!=putBacksSaid&&now>=putBackLogAt){putBackLogAt=now+10000;putBacksSaid=putBacks;
            note(("BOSSAPI held bodies put back on their circle "+std::to_string(putBacks)+" time(s) so far\n").c_str());}
        // No held whale left (released, another world): the clamp table is emptied (its components name nothing now).
        {bool any=false;for(const auto& [k,b]:bosses.bosses())any=any||(b.anchored&&(b.state==ba::State::Fighting||b.state==ba::State::Releasing));
         if(!any&&mod::whaleclamp::held())mod::whaleclamp::releaseAll();
         if(!any&&mod::moverclamp::held())mod::moverclamp::releaseAll();}
#endif
    }
    // ---- The spawn registry (spawnreg.h): one front door for every boss and enemy ------------------------------------
    // `spawn KIND N X Y Z [behaviour] [spread M] [yaw D] [tag K]`, `spawned`, `despawn KEY|all|tag K` (puppet.cargo, the
    // lab's gate); a job's spawn trap posts the same line with its key (jobaction.h) and `despawn tag K` at its end. Each
    // family's backend is the spawners' own guarded code: bossapi's Director (titan, whale, octopus, quad), humanload's
    // loads with warriorat / higgsat / humanat, muleat (one State per group), btareas (one Holder per group).
    mod::spawnreg::Registry spawnReg;bool spawnRegReady=false;
    // `handswatch on|off` (lab): the game's own hands sequence, whatever the mod spawned (tickHandsWatch).
    bool handsWatchOn=false;unsigned handsWatchLog=0;uint64_t handsWatchNext=0;std::string handsWatchState;
    mod::spawnreg::ByteWatch handsWatchH,handsWatchCrowd,handsWatchGazerBytes;uint64_t handsWatchGazer=0;static constexpr unsigned HandsWatchMax=400;
    void tickHandsWatch(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        if(!handsWatchOn||!sampler||now<handsWatchNext||handsWatchLog>=HandsWatchMax)return;
        handsWatchNext=now+500;namespace bt=mod::btareas;
        uint64_t H=0,G=0;sampler->read(sampler->base+bt::HunterManagerSlot,&H,8);sampler->read(sampler->base+bt::GazerManagerSlot,&G,8);
        auto line=[&](const std::string& t){++handsWatchLog;note(("HANDSWATCH "+t+"\n").c_str());};
        // The state: the BT area's rain and areas, the gazers, the porter's catch, the crowd held and attached.
        uint8_t timefall=0;int32_t active=0,live=0;uint64_t held=0,attached=0;
        if(G){sampler->read(G+bt::GazerTimefall,&timefall,1);sampler->read(G+bt::GazerActiveAreas,&active,4);sampler->read(G+bt::GazerLiveIds,&live,4);}
        if(H){sampler->read(H+bt::HuntersHeld,&held,8);sampler->read(H+0x140,&attached,8);}
        std::ostringstream st;st<<"timefall "<<unsigned(timefall)<<", active BT areas "<<active<<", live gazers "<<live<<", porter "
            <<(vitalsSeen.known?(vitalsSeen.caught?"caught":vitalsSeen.dead?"dead":"free"):"unknown")<<", crowd held "<<mod::bosstrap::hexText(held)<<" attached "<<mod::bosstrap::hexText(attached);
        if(st.str()!=handsWatchState){handsWatchState=st.str();line("state: "+handsWatchState);}
        if(H){std::vector<uint8_t> b(0x170);if(sampler->read(H,b.data(),b.size())){const auto d=handsWatchH.step(b,32);if(!d.empty())line("hunter manager "+mod::bosstrap::hexText(H)+": "+d);}}
        // The attached crowd (H+0x140 is its entity's weak link, entity + 0x20).
        if(attached>0x20){std::vector<uint8_t> b(0x200);if(sampler->read(attached-0x20,b.data(),b.size())){const auto d=handsWatchCrowd.step(b,32);
            if(!d.empty())line("attached crowd "+mod::bosstrap::hexText(attached-0x20)+": "+d);}}
        // The nearest live gazer to the porter (the gazer unit's actors, their place +0x28): its first 0x200 bytes, for
        // the fields its detection moves (live hw1/hw2: the porter standing still was never found).
        if(cache.available){namespace sp=mod::spawners;const double px=cache.local.position[0],py=cache.local.position[2];
            uint64_t best=0;double bestD=1e30;
            for(const auto& u:sp::readUnits(*sampler,sampler->base)){if(u.vtable!=bt::GazerUnitVtable)continue;uint64_t actors=0;
                if(!sampler->read(u.address+sp::UnitActors,&actors,8)||!actors)continue;
                for(uint32_t i=0;i<u.pool&&i<512;++i){uint64_t a=0;uint8_t liveByte=0;double at[3]{};uint32_t state=0;
                    if(!sampler->read(actors+8*uint64_t(i),&a,8)||!a||!sampler->read(a+sp::ActorLive,&liveByte,1)||!liveByte||!sampler->read(a+sp::ActorPosition,at,24))continue;
                    sampler->read(a+0x24,&state,4);
                    // A hunting gazer (live hw3: the one that found the porter had state +0x24 = 2) first, then the nearest.
                    const double d=std::hypot(at[0]-px,at[1]-py)-(state==2?100000.0:0.0);if(d<bestD){bestD=d;best=a;}}}
            if(bestD<0)bestD+=100000.0;
            if(best!=handsWatchGazer){handsWatchGazer=best;handsWatchGazerBytes.reset();
                uint32_t state=0;if(best)sampler->read(best+0x24,&state,4);
                if(best)line(std::string(state==2?"hunting":"nearest")+" gazer "+mod::bosstrap::hexText(best)+" at "+std::to_string(int(bestD))+" m (state "+std::to_string(state)+")");}
            if(best){std::vector<uint8_t> b(0x200);if(sampler->read(best,b.data(),b.size())){const auto d=handsWatchGazerBytes.step(b,32);
                if(!d.empty())line("gazer "+mod::bosstrap::hexText(best)+" ("+std::to_string(int(bestD))+" m): "+d);}}}
        if(handsWatchLog>=HandsWatchMax)note("HANDSWATCH: 400 lines logged; handswatch on starts again\n");
#else
        (void)now;
#endif
    }
    mod::spawnreg::ByteWatch handsManagerBytes,handsCrowdBytes;uint64_t handsWatchAt=0;unsigned handsWatchLines=0;static constexpr unsigned HandsWatchLines=80;
    // The world going (the spawn registry's and the boss API's Look): a Game Over or an Annihilation (its flag, the
    // Game Over menu, PlayerDied: ui.h names, as arenaLook), and a load (the loading flags, only when read).
    std::pair<bool,bool> worldGoing(){
        if(!sampler)return {false,false};
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        const bool over=u.pageId==1||(u.flagsKnown&&(u.flags&(mod::ui::bit(13)|mod::ui::bit(17)|mod::ui::bit(31+12))));
        const bool loading=u.flagsKnown&&(u.flags&mod::ui::LoadingMask)!=0;
        return {over,loading};}
    std::map<uint32_t,mod::muleat::State> spawnMules;std::map<uint32_t,mod::btareas::Holder> spawnBts;
#ifdef MOD_FAKE_NETWORK
    uint64_t fakeSpawnNext=1;
#endif
    void spawnRegSetup(){
        if(spawnRegReady)return;
        spawnRegReady=true;namespace sr=mod::spawnreg;using R=sr::Result;
        spawnReg.note=[this](const std::string& row){note(row.c_str());};
        spawnReg.slots=[this]()->int64_t{return sampler?mod::muleat::freeWeaponSlots(*sampler):-1;};
        spawnReg.slotsText=[this]()->std::string{if(!sampler)return "weapon slots unreadable";const auto room=mod::muleat::poolRoom(*sampler);
            return mod::weaponslots::text(mod::weaponslots::stats(*sampler))+"; MULE actor pool "+(room.free<0?std::string("unreadable"):std::to_string(room.free)+" free of "+std::to_string(room.count))+
                " (every MULE, Demens and soldier actor takes one); object registry "+std::to_string(mod::muleat::registryRoom(*sampler).used)+" of "+std::to_string(mod::muleat::RegistryCapacity);};
        using sr::releaseOnly;using sr::stillOwned;using sr::idsOf;using sr::newIds;
#ifdef MOD_FAKE_NETWORK
        // The fake world: every family places at once and keeps what it made until released.
        for(auto f:{sr::Family::Boss,sr::Family::Human,sr::Family::Mule,sr::Family::Bt}){sr::Backend b;
            b.place=[this](const sr::Group& g,std::vector<uint64_t>& m,std::string&){for(uint32_t i=0;i<g.p.count;++i)m.push_back(fakeSpawnNext++);return R::Ok;};
            b.alive=[](const sr::Group& g){return uint32_t(g.members.size());};
            b.release=[](const sr::Group&,std::string&){return R::Ok;};
            spawnReg.backend(f,b);}
#else
        auto log=[this](const std::string& row){note(row.c_str());};
        {   // Titans, whales, octopuses, quads: bossapi's Director (tickBosses steps it; its arena loads are its own).
            namespace ba=mod::bossapi;sr::Backend b;
            b.place=[this](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                const auto k=ba::kindNamed(g.p.kind);if(!k){why="not a boss API kind";return R::Refused;}
                ba::Placement p;p.kind=*k;p.at=g.p.at;p.count=g.p.count;p.spread=g.p.spread;
                if(const int r=g.p.options.number("move.radius",0);r>0)p.radius=r;   // a trap's hold radius (the clamps')
                {std::vector<ba::Vec3> pts;for(const auto& q:g.p.route)pts.push_back({q[0],q[1],q[2]});   // move.mode=route: the drawn route (a titan's own path)
                 if(!pts.empty())p.route=ba::titanRoute(pts,g.p.routeMode=="loop");
                 p.routeMode=g.p.routeMode=="pingpong"?1:g.p.routeMode=="once"?2:0;}
                p.follow=g.p.options.get("move.mode")=="follow";
                {auto& o=p.opts;const auto& q=g.p.options;   // the trap's boss options (bossapi TrapOptions)
                 o.life=q.number("life",100);o.encounter=q.number("tar.encounter",0);o.engage=q.number("move.engage",0);
                 if(q.has("weather"))o.weather=q.get("weather")=="off"?1:0;
                 o.calm=q.get("aware")=="calm";
                 if(q.has("kind.dive"))o.dive=q.get("kind.dive")=="true"?1:0;if(q.has("kind.fly"))o.fly=q.get("kind.fly")=="true"?1:0;}
                p.behaviour=g.p.behaviour==sr::Behaviour::Hold?ba::Behaviour::Hold:g.p.behaviour==sr::Behaviour::Toward?ba::Behaviour::Toward:ba::Behaviour::Roam;
                for(auto key:bosses.place(p,why))m.push_back(key);
                return m.empty()?R::Refused:R::Ok;};
            // In the world: a boss whose fight has its entity (the Director checks its record every tick); coming: queued
            // behind its arena load or asked (live sc3: two queued titans were counted alive).
            b.alive=[this](const sr::Group& g){uint32_t n=0;for(auto key:g.members)n+=bosses.present(uint32_t(key));return n;};
            b.coming=[this](const sr::Group& g){uint32_t n=0;for(auto key:g.members)n+=bosses.coming(uint32_t(key));return n;};
            b.release=[this](const sr::Group& g,std::string&){std::string why;for(auto key:g.members)bosses.release(uint32_t(key),why);return R::Ok;};   // the Director ends them
            b.refused=[this](const sr::Group& g){std::string w;for(auto key:g.members){const auto r=bosses.refusedWhy(uint32_t(key));if(r.empty())return std::string();w=r;}return w;};
            spawnReg.backend(sr::Family::Boss,b);}
        {   // Soldiers, Higgs, guns, launchers, planes: humanload's stream (pool N), then warriorat / higgsat / humanat.
            namespace hl=mod::humanload;namespace sp=mod::spawners;sr::Backend b;b.pooled=true;
            auto line=[this](const std::string& text){runHumanLoad(*hl::parse(text+" "+mod::runStamp(),mod::runStamp()),true);};
            b.load=[this,line](const std::string& kind,uint32_t pool,std::string& why){
                const auto k=hl::kindNamed(kind);if(!k){why="not a humanload kind";return R::Refused;}
                if(humanLoads[humanIndex(*k)].active)return R::Ok;   // a load of the kind held already (the lab's): taken as it is
                line("humanload "+kind+" pool "+std::to_string(std::min<uint32_t>(std::max<uint32_t>(pool,1),hl::PoolCeiling)));
                if(!humanLoads[humanIndex(*k)].active){why="humanload refused (the mod log says why)";return R::Refused;}
                return R::Ok;};
            b.loaded=[this,line](const std::string& kind,std::string& why){
                const auto k=hl::kindNamed(kind);if(!k){why="not a humanload kind";return R::Refused;}
                const auto& st=humanLoads[humanIndex(*k)];
                if(!st.active){why="the load was given back";return R::Refused;}
                line("humanloaded "+kind);   // complete: handed to warriorat / higgsat (runHumanLoad)
                if(!st.active){why=hl::family(*k)==hl::Family::Cliff?"humanloaded refused (for Cliff: his locator or config not found in the area file? the mod log says)":"humanloaded refused (the mod log says why)";return R::Refused;}
                if(st.complete)return R::Ok;
                why="the unit's file is streaming";return R::Waiting;};
            b.unload=[this,line](const std::string& kind,std::string& why){
                const auto k=hl::kindNamed(kind);if(!k||!humanLoads[humanIndex(*k)].active)return R::Ok;
                for(const auto s:hl::sharersOf(humanLoads,*k))line(std::string("humanunload ")+hl::name(s));   // the loads sharing its unit first (live sm2)
                line("humanunload "+kind);
                if(humanLoads[humanIndex(*k)].active){why="humanunload refused (the mod log says why)";return R::Refused;}
                return R::Ok;};
            b.place=[this](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                const auto k=hl::kindNamed(g.p.kind);if(!k){why="not a humanload kind";return R::Refused;}
                const auto f=hl::family(*k);
                // Every armed body takes weapon slots from the game's 288 (muleat.h). Soldiers are paced in tickSpawnReg
                // (R+0x24 of their MULE-family unit); Higgs and Cliff are not, so they wait until all of them fit.
                if(sampler){const uint32_t fit=mod::muleat::bodiesThatFit(*sampler);
                 const uint32_t need=(f==hl::Family::Higgs||f==hl::Family::Cliff)?g.p.count:(f==hl::Family::Soldier?1u:0u);
                 if(fit<need){why="weapon slots: "+std::to_string(mod::muleat::freeWeaponSlots(*sampler))+" free of 288, "+std::to_string(need)+" bodies need "+std::to_string(need*mod::muleat::SlotsPerBody)+" beyond the 24 kept";return R::Waiting;}}
                // Soldiers are MULE-family actors: each takes one of the MULE manager's 256 pool entries (muleat.h).
                if(f==hl::Family::Soldier&&sampler){const auto fit=mod::muleat::actorsThatFit(*sampler);
                    if(fit<int64_t(g.p.count)){why="the MULE actor pool has room for "+std::to_string(std::max<int64_t>(fit,0))+" more actors (256 shared by every MULE, Demens and soldier; "+std::to_string(g.p.count)+" asked)";return R::Waiting;}}
                if(f==hl::Family::Soldier){const auto before=idsOf(warriorMade.owned);
                    // warriorat makes the kept unit's soldiers: this kind's load is handed to it for the call (WW1, WW2,
                    // Vietnam, warriors_afg and friendly MULEs are separate units), and what was kept before is put back.
                    auto kept=warriorMade.kept;
                    if(!(kept&&kept->streamed&&kept->resource==humanLoads[humanIndex(*k)].resource)){
                        if(kept&&!kept->streamed){why="a warriorkeep is held (warriordrop first)";return R::Refused;}
                        auto mine=hl::adoptWarrior(*sampler,humanLoads[humanIndex(*k)],why);if(!mine)return R::Refused;warriorMade.kept=std::move(*mine);}
                    // This kind's own unit resource, never "the only one" (several eras may be out).
                    sp::Command c;c.verb=sp::Verb::WarriorAt;c.count=g.p.count;c.hasAt=true;c.at=g.p.at;c.weapon=-1;c.address=humanLoads[humanIndex(*k)].resource;
                    if(g.p.options.has("weapon")){c.weapon=g.p.options.number("weapon",-1);   // warriorat checks the id is registered and complete
                        note(("SPAWNREG group "+std::to_string(g.key)+" "+g.p.kind+": weapon "+std::to_string(c.weapon)+" asked for every member (warriorat checks it)\n").c_str());}
                    runSpawner(c,anchorNow(),true,0,false);
                    warriorMade.kept=kept;
                    m=newIds(warriorMade.owned,before);}
                else if(f==hl::Family::Higgs){const auto before=idsOf(higgsMade.owned);
                    if(g.p.options.has("kind.ring")||g.p.options.has("kind.phase")||g.p.options.has("life"))
                        note(("SPAWNREG group "+std::to_string(g.key)+" higgs: ring "+(g.p.options.has("kind.ring")?g.p.options.get("kind.ring")+" m":std::string("default"))
                            +", phase "+std::to_string(g.p.options.number("kind.phase",0))+", life "+std::to_string(g.p.options.number("life",100))+" %\n").c_str());
                    for(const auto& at:sr::points(g.p.at,g.p.count,g.p.spread)){sp::Command c;c.verb=sp::Verb::HiggsAt;c.hasAt=true;c.at=at;c.mode=0;
                        if(g.p.behaviour==sr::Behaviour::Hold)c.path=sp::PathMode::Hold;   // his battle ring close to the point
                        c.ring=float(g.p.options.number("kind.ring",0));c.mode=uint32_t(g.p.options.number("kind.phase",0));c.life=float(g.p.options.number("life",100))/100.f;
                        runSpawner(c,anchorNow(),true,0,false);}
                    m=newIds(higgsMade.owned,before);}
                else if(f>=hl::Family::Gun){const auto before=idsOf(actorMade.owned);
                    hl::Command c;c.verb=hl::Verb::At;c.kind=*k;c.count=g.p.count;c.at=g.p.at;c.yaw=g.p.yaw;runHumanLoad(c,true);
                    m=newIds(actorMade.owned,before);}
                else{   // Cliff (WW1, WW2, Vietnam): cliffat with the locator his load found in its area file, one per point
                    const auto& load=humanLoads[humanIndex(*k)];
                    if(!load.active||!load.complete){why="no complete humanload "+g.p.kind;return R::Refused;}
                    if(!load.locator){note(("SPAWNREG "+g.p.kind+": no Cliff locator was found in its area file: nothing placed\n").c_str());
                        why="no Cliff locator in the "+g.p.kind+" area file";return R::Refused;}
                    const auto before=idsOf(cliffMade.owned);
                    try{const auto api=hl::nativeCliff(*sampler);uint64_t manager=0;sampler->read(sampler->base+sp::ActorManagerSlot,&manager,8);
                        cliffMade.world(anchorNow().entity,manager,true);
                        for(const auto& at:sr::onGround(sr::points(g.p.at,g.p.count,g.p.spread),groundFor(g.p)))hl::cliffAt(*sampler,load,at,cliffMade,api,[this](const std::string& row){note(row.c_str());});}
                    catch(const std::exception& e){why=std::string("unavailable: ")+e.what();return R::Refused;}
                    m=newIds(cliffMade.owned,before);}
                if(m.empty())why="none made (the mod log says why)";
                return R::Ok;};
            b.alive=[this](const sr::Group& g){
                const auto k=hl::kindNamed(g.p.kind);if(!k)return uint32_t(0);
                const auto f=hl::family(*k);
                // Only an actor live in the world now counts (its live byte +0x20, its id at +8).
                auto live=[this](uint64_t actor,uint32_t id){uint8_t on=0;uint32_t now=0;
                    return actor&&sampler->read(actor+sp::ActorLive,&on,1)&&on&&sampler->read(actor+8,&now,4)&&(now&sp::NoActor)==(id&sp::NoActor);};
                return f==hl::Family::Soldier?stillOwned(warriorMade.owned,g.members,live):f==hl::Family::Higgs?stillOwned(higgsMade.owned,g.members,live)
                    :f==hl::Family::Cliff?stillOwned(cliffMade.owned,g.members,live):stillOwned(actorMade.owned,g.members,live);};
            b.release=[this](const sr::Group& g,std::string& why){
                const auto k=hl::kindNamed(g.p.kind);if(!k)return R::Ok;
                const auto f=hl::family(*k);bool done=true;
                if(f==hl::Family::Soldier)done=releaseOnly(warriorMade.owned,g.members,[&]{sp::Command c;c.verb=sp::Verb::WarriorRelease;runSpawner(c,anchorNow(),true,0,false);});
                else if(f==hl::Family::Higgs)done=releaseOnly(higgsMade.owned,g.members,[&]{sp::Command c;c.verb=sp::Verb::HiggsRelease;runSpawner(c,anchorNow(),true,0,false);});
                else if(f==hl::Family::Cliff)done=releaseOnly(cliffMade.owned,g.members,[&]{   // by id: cliffrelease releases the owned list it is given
                    try{const auto api=hl::nativeCliff(*sampler);hl::cliffRelease(*sampler,cliffMade,api,[this](const std::string& row){note(row.c_str());});}
                    catch(const std::exception& e){note((std::string("SPAWNREG Cliff release unavailable: ")+e.what()+"\n").c_str());}});
                else done=releaseOnly(actorMade.owned,g.members,[&]{hl::Command c;c.verb=hl::Verb::Release;c.kind=*k;runHumanLoad(c,true);});
                if(!done){why="some stay (the mod log says why)";return R::Refused;}
                return R::Ok;};
            spawnReg.backend(sr::Family::Human,b);}
        {   // MULEs and Demens: muleat, one State per group (its own stream and actors; released and dropped alone).
            namespace ma=mod::muleat;sr::Backend b;
            b.place=[this,log](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                auto gate=muleAtGate(true);gate.lab=false;
                try{if(!muleAtApi){muleAtApi=ma::native(*sampler);muleAtApi->ground=groundFn();}}catch(const std::exception& e){why=std::string("unavailable: ")+e.what();return R::Refused;}
                auto it=spawnMules.find(g.key);
                if(it==spawnMules.end()){
                    ma::Request r;r.kind=g.p.kind=="demens"?ma::Kind::Demens:g.p.kind=="mule_friendly"?ma::Kind::Friendly:ma::Kind::Mule;r.count=g.p.count;r.at=g.p.at;
                    if(g.p.options.get("steal")=="false"){r.steal=false;note(("SPAWNREG group "+std::to_string(g.key)+" mule: steal=false: no cargo theft (MuleType 2 on its own unit resource)\n").c_str());}
                    if(g.p.options.has("weapon")){r.weapon=g.p.options.number("weapon",-1);
                        note(("SPAWNREG group "+std::to_string(g.key)+" "+g.p.kind+": weapon "+std::to_string(r.weapon)+" asked for every member (muleat checks it)\n").c_str());}
                    auto& st=spawnMules[g.key];
                    if(!ma::spawn(*sampler,r,gate,*muleAtApi,st,log)){why=st.failure.empty()?"refused (the mod log says why)":st.failure;spawnMules.erase(g.key);return R::Refused;}
                    why="streaming";return R::Waiting;}
                auto& st=it->second;
                if(st.pending){why="streaming";return R::Waiting;}
                for(auto& x:st.batches)for(auto& a:x.actors)m.push_back(a.id);
                if(m.empty())why=st.failure;
                return R::Ok;};
            b.alive=[this](const sr::Group& g){auto it=spawnMules.find(g.key);if(it==spawnMules.end())return uint32_t(0);
                uint32_t n=0;for(auto& x:it->second.batches)n+=uint32_t(x.actors.size());return n;};
            b.release=[this,log](const sr::Group& g,std::string& why){
                auto it=spawnMules.find(g.key);if(it==spawnMules.end()||!muleAtApi)return R::Ok;
                auto gate=muleAtGate(true);gate.lab=false;
                if(!ma::release(*sampler,gate,*muleAtApi,it->second,log)||!ma::drop(*sampler,gate,*muleAtApi,it->second,log)){why=it->second.failure;return R::Refused;}
                spawnMules.erase(it);return R::Ok;};
            spawnReg.backend(sr::Family::Mule,b);}
        {   // Gazers, jellyfish, BT areas: btareas, one Holder per group (resident units; the area's rain renewed by tick).
            namespace bt=mod::btareas;sr::Backend b;
            b.place=[this,log](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                auto gate=btAreasGate(true);gate.lab=false;gate.job=true;
                if(g.p.kind=="hands"){
                    // Hands on demand (live hn1): inside a registered BT area the nearest gazer already hunting is brought to
                    // 2 m of the point and the game's own chain sends its hands (btareas.h handsByHunter). None hunting yet:
                    // Waiting (asked again until PlaceMs, then refused with that reason); outside an area: refused.
                    const auto r=bt::handsByHunter(*sampler,g.p.at,gate,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);},log);
                    why=r.why;
                    if(r.call==bt::HandsCall::NoHunter)return R::Waiting;
                    if(r.call!=bt::HandsCall::Moved)return R::Refused;
                    m.push_back(r.actor);return R::Ok;}
                auto& h=spawnBts[g.key];const uint64_t now=mod::nowMs(),porter=anchorNow().entity;
                if(g.p.kind=="btarea"){
                    if(!h.place(*sampler,porter,now,g.p.at,float(g.p.spread),g.p.count,gate,btAreasAdapter(),log)){why="btarea refused (the mod log says why)";spawnBts.erase(g.key);return R::Refused;}
                    m.push_back(0);}   // the area itself
                else{const auto kind=g.p.kind=="jellyfish"?bt::Kind::Jellyfish:bt::Kind::Gazer;
                    for(const auto& at:sr::onGround(sr::points(g.p.at,g.p.count,g.p.spread),groundFor(g.p)))h.spawn(*sampler,porter,now,kind,at,gate,btAreasAdapter(),log);
                    // life (%) for gazers: each new one's ten lives scaled (actor+0x180..+0x1a4).
                    if(const int pct=g.p.options.number("life",100);pct!=100&&kind==bt::Kind::Gazer){unsigned n=0;
                        for(const auto& o:h.owned()){std::array<float,sr::GazerLives> l{};
                            if(o.kind!=bt::Kind::Gazer||!o.actor||!sampler->read(o.actor+sr::GazerLife,l.data(),sizeof l))continue;
                            const auto x=sr::scaledGazerLives(l,float(pct)/100.f);std::memcpy(reinterpret_cast<void*>(o.actor+sr::GazerLife),x.data(),sizeof x);++n;}
                        note(("SPAWNREG group "+std::to_string(g.key)+" gazer: life "+std::to_string(pct)+" %: "+std::to_string(n)+" gazer(s)\n").c_str());}}
                for(const auto& o:h.owned())m.push_back(o.id);
                if(m.empty()){why="none made (the mod log says why)";spawnBts.erase(g.key);}
                return R::Ok;};
            b.alive=[this](const sr::Group& g){
                if(g.p.kind=="hands")return uint32_t(!g.members.empty()&&bt::handsGoing(*sampler,g.members[0])?1:0);
                auto it=spawnBts.find(g.key);if(it==spawnBts.end())return uint32_t(0);
                return uint32_t(it->second.owned().size())+(it->second.areaActive()?1u:0u);};
            b.release=[this,log](const sr::Group& g,std::string& why){
                if(g.p.kind=="hands")return R::Ok;   // the game's own gazer and crowd: nothing of ours to take back
                auto it=spawnBts.find(g.key);if(it==spawnBts.end())return R::Ok;
                auto gate=btAreasGate(true);gate.lab=false;gate.job=true;const uint64_t now=mod::nowMs(),porter=anchorNow().entity;
                if(!it->second.releaseAll(*sampler,porter,now,gate,btAreasAdapter(),log)||!it->second.drop(*sampler,porter,now,gate,btAreasAdapter(),log)){why="the BTs stay (the mod log says why)";return R::Refused;}
                spawnBts.erase(it);return R::Ok;};
            spawnReg.backend(sr::Family::Bt,b);}
#endif
    }
    // The ground under a point (groundz.h), on the game thread: the physics query the MULE's ground projection makes.
    mod::groundz::Cast groundCast;bool groundTried=false;
    mod::groundz::Ground groundUnder(double x,double y,std::optional<double> hint){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!groundTried&&sampler){groundTried=true;try{groundCast=mod::groundz::native(*sampler);}catch(const std::exception& e){note((std::string("GROUNDZ unavailable: ")+e.what()+"\n").c_str());}}
#endif
        return mod::groundz::groundAt(groundCast,x,y,hint);}
    // A group's members on the ground under their own points, unless the trap keeps the given height (ground=keep).
    std::function<std::optional<double>(double,double,double)> groundFor(const mod::spawnreg::Placement& p){
        if(p.options.get("ground")=="keep")return {};
        return groundFn();}
    std::function<std::optional<double>(double,double,double)> groundFn(){
        return [this](double x,double y,double hint)->std::optional<double>{const auto g=groundUnder(x,y,hint);if(g.found)return g.z;return std::nullopt;};}
    // A convoy spawn trap's boss life (trapsync): this game's keyed fight of a boss key, its life in percent (nullopt:
    // not read), and the lowering writer (`traplife`): never raised, never to zero (bossstate::hit, storyboss's writer).
    std::map<unsigned,std::vector<std::optional<float>>> trapLives;uint64_t trapLivesAt=0;
    std::optional<float> bossLifeOf(uint32_t key){
#ifdef MOD_FAKE_NETWORK
        (void)key;return std::nullopt;
#else
        auto it=spawnMade.fights.find(key);if(!sampler||it==spawnMade.fights.end())return std::nullopt;
        try{const auto snap=mod::bossstate::read(*sampler,anchorNow().entity);
            for(const auto& a:snap.actors)if((a.id&mod::bossstate::NoActor)==(it->second.fight.id&mod::spawners::NoActor)&&a.life&&a.life->full>0)return a.life->current/a.life->full*100.f;}
        catch(const std::exception&){}
        return std::nullopt;
#endif
    }
    void runTrapLife(const mod::spawnreg::TrapLife& t){
        const auto members=spawnReg.bossMembers(mod::spawnreg::ownerOfTag(t.tag));
        if(t.member>=members.size()){note(("TRAPSYNC traplife "+std::to_string(t.tag)+": no boss member "+std::to_string(t.member)+" here\n").c_str());return;}
#ifdef MOD_FAKE_NETWORK
        note(("TRAPSYNC traplife "+std::to_string(t.tag)+" member "+std::to_string(t.member)+" to "+std::to_string(t.percent)+"% (fake world: not written)\n").c_str());
#else
        const uint32_t key=uint32_t(members[t.member]);auto it=spawnMade.fights.find(key);
        const auto now=bossLifeOf(key);
        if(it==spawnMade.fights.end()||!now){note(("TRAPSYNC traplife "+std::to_string(t.tag)+" member "+std::to_string(t.member)+": its life is not read here\n").c_str());return;}
        if(*now<=float(t.percent)+0.5f)return;   // this game's copy is as low already
        mod::bossstate::Owned owned;owned.id=it->second.fight.id;owned.territory=it->second.fight.picked;owned.farFight=true;
        owned.porter=spawnMade.porter;owned.manager=farState.manager;
        try{auto h=mod::bossstate::hit(*sampler,anchorNow().entity,bossStateGate(true),owned,unsigned(std::floor(*now-float(t.percent))),[this](const mod::bossstate::Actor& a,float percent){
                mod::storyboss::Part p;p.address=a.lifeAddress;p.percent=a.life->current/a.life->full*100.f;p.catcherType=uint8_t(a.kind);
                if(a.kind==3){p.titanDamage=a.component;p.titanEntity=a.entity;}
                mod::storyboss::nativeHurt(*sampler)(p,percent);});
            note(("TRAPSYNC traplife "+std::to_string(t.tag)+" member "+std::to_string(t.member)+" "+std::to_string(int(*now))+"% -> "+std::to_string(t.percent)+"%: "+h.detail+"\n").c_str());}
        catch(const std::exception& e){note((std::string("TRAPSYNC traplife unavailable: ")+e.what()+"\n").c_str());}
#endif
    }
    // Trap members in the same place (trapsteer.h): a convoy trap made in every game (games=all) is said by its owner
    // (the trigger player's game or the host's) through STEER, twice a second, and followed by the others: the walking
    // kinds by the forced destination (leashGroups), bosses placed at the owner's place when far off (tickTrapSteer).
    mod::trapsteer::Owner trapOwner;mod::trapsteer::Mirror trapMirror;uint64_t trapSteerAt=0,trapSteerSentAt=0,trapSteerSent=0,trapSnaps=0;
    std::map<std::string,mod::jobrunner::Glue::SteerTrap> trapSteerByOwner;   // the registry's owner ("tag:K") -> its trap
    std::vector<ds::broadcast::SteerNews> takeSteerNews(uint64_t now){   // the trap members' poses to trapMirror; the rest back
        std::vector<ds::broadcast::SteerNews> rest;if(!crowd)return rest;
        for(auto& n:crowd->client().takeSteers()){const auto t=mod::trapsteer::trapPart(n,true);if(!t.groups.empty())trapMirror.heard(t,now);
            auto r=mod::trapsteer::trapPart(n,false);if(!r.groups.empty())rest.push_back(r);}
        return rest;}
    // A group's member i in its trap: its key (the trap's groups by key, each counted by its asked count, so every game
    // numbers them alike).
    std::optional<uint64_t> trapMemberKey(uint32_t groupKey,size_t i){
        const auto& gs=spawnReg.groups();auto g=gs.find(groupKey);if(g==gs.end())return std::nullopt;
        auto t=trapSteerByOwner.find(g->second.p.owner);if(t==trapSteerByOwner.end())return std::nullopt;
        size_t before=0;for(const auto& [k,x]:gs){if(k>=groupKey)break;if(x.p.owner==g->second.p.owner)before+=x.p.count;}
        if(before+i>255)return std::nullopt;
        return mod::trapsteer::memberKey(t->second.team,t->second.trigger,unsigned(before+i));}
    bool trapMirrored(const std::string& owner){auto t=trapSteerByOwner.find(owner);return t!=trapSteerByOwner.end()&&t->second.owner!=config.playerId;}
    // Each member of a group: its actor (0: none) and place in the game's axes (nullopt: not read).
    std::vector<std::pair<uint64_t,std::optional<mod::trapsteer::Vec3>>> memberPlaces(uint32_t key,const mod::spawnreg::Group& g,const std::optional<mod::bossstate::Snapshot>& snap){
        std::vector<std::pair<uint64_t,std::optional<mod::trapsteer::Vec3>>> v;
        const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||!sampler)return v;
        namespace sp=mod::spawners;
        auto actorAt=[&](uint64_t a)->std::optional<mod::trapsteer::Vec3>{mod::trapsteer::Vec3 p{};uint8_t live=0;
            if(a&&sampler->read(a+sp::ActorLive,&live,1)&&live&&sampler->read(a+sp::ActorPosition,p.data(),24)&&std::isfinite(p[0])&&std::isfinite(p[1]))return p;return std::nullopt;};
        if(k->family==mod::spawnreg::Family::Boss){
            for(auto m:g.members){std::optional<mod::trapsteer::Vec3> at;uint64_t actor=0;auto f=spawnMade.fights.find(uint32_t(m));
                if(f!=spawnMade.fights.end()&&snap)for(const auto& a:snap->actors)if((a.id&mod::bossstate::NoActor)==(f->second.fight.id&sp::NoActor)){actor=a.address;at=a.position;}
                v.push_back({actor,at});}
            return v;}
        if(k->family==mod::spawnreg::Family::Mule){auto m=spawnMules.find(key);if(m!=spawnMules.end())for(const auto& b:m->second.batches)for(const auto& o:b.actors)v.push_back({o.actor,actorAt(o.actor)});return v;}
        if(k->family==mod::spawnreg::Family::Human){
            auto take=[&](const auto& owned){for(auto id:g.members)for(const auto& o:owned)if(uint64_t(o.id)==id)v.push_back({o.actor,actorAt(o.actor)});};
            if(g.p.kind.rfind("soldier",0)==0)take(warriorMade.owned);else if(g.p.kind=="higgs")take(higgsMade.owned);
            else if(g.p.kind.rfind("cliff",0)==0)take(cliffMade.owned);else take(actorMade.owned);}
        return v;}
    void tickTrapSteer(uint64_t now){
        namespace ts=mod::trapsteer;
        if(!jobGlue||!crowd||!sampler||!spawnRegReady){if(!trapSteerByOwner.empty()){trapSteerByOwner.clear();trapMirror.forget();trapOwner.forget();}return;}
        if(now<trapSteerAt)return;trapSteerAt=now+200;
        trapSteerByOwner.clear();
        for(const auto& t:jobGlue->steerTraps()){trapSteerByOwner[mod::spawnreg::ownerOfTag(t.key)]=t;trapMirror.owner(ts::trapOf(ts::memberKey(t.team,t.trigger,0)),t.owner);}
        if(trapSteerByOwner.empty())return;
        if(!config.groupEnemyPositions)takeSteerNews(now);   // otherwise tickGroupEnemyPositions takes them
        std::optional<mod::bossstate::Snapshot> snap;
#ifndef MOD_FAKE_NETWORK
        try{snap=mod::bossstate::read(*sampler,anchorNow().entity);}catch(const std::exception&){}
#endif
        std::vector<ts::Member> mine;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=mod::spawnreg::State::Alive)continue;
            auto t=trapSteerByOwner.find(g.p.owner);if(t==trapSteerByOwner.end())continue;
            const auto places=memberPlaces(key,g,snap);
            const bool owned=t->second.owner==config.playerId;
            const auto* k=mod::spawnkinds::find(g.p.kind);
            for(size_t i=0;i<places.size();++i){const auto mk=trapMemberKey(key,i);if(!mk||!places[i].second)continue;
                if(owned){ts::Member m;m.key=*mk;m.at=*places[i].second;m.flags=ts::Alive;mine.push_back(m);continue;}
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                // A mirrored boss: placed at the owner's place once it is SnapM off (its entity and catcher actor).
                if(k&&k->family==mod::spawnreg::Family::Boss&&snap){const auto mv=trapMirror.plan(*mk,*places[i].second,now,ts::WalkM,ts::SnapM);
                    if(mv.what!=ts::Do::Snap)continue;
                    for(const auto& a:snap->actors)if(a.address==places[i].first&&a.entity){const uint64_t B=sampler->base;
                        mod::bossapi::placeAt(*sampler,a.entity,mv.to,[B](uint64_t e,const mod::bossapi::Transform* x){reinterpret_cast<void(*)(uint64_t,const mod::bossapi::Transform*)>(B+mod::bossapi::SetTransform)(e,x);});
                        mod::bossapi::Transform x{};if(sampler->readStrict(a.address+mod::moverclamp::ActorPlace,x.position,24)&&sampler->readStrict(a.address+mod::moverclamp::ActorBasis,x.basis,36)){
                            for(int c=0;c<3;++c)x.position[c]=mv.to[size_t(c)];mod::moverclamp::setActor(a.address,reinterpret_cast<const uint8_t*>(&x));}
                        if(++trapSnaps%20==1)note(("TRAPSTEER "+g.p.kind+": a boss "+std::to_string(int(mv.error))+" m off the owner's placed there ("+std::to_string(trapSnaps)+" so far)\n").c_str());}}
#else
                (void)k;
#endif
            }}
        auto& client=crowd->client();
        if(!mine.empty()&&!client.nearby().empty()&&now>=muleSentAt+ds::broadcast::SteerEveryMs&&now>=trapSteerSentAt+ds::broadcast::SteerEveryMs){
            const auto groups=trapOwner.say(mine,now);
            if(!groups.empty()&&client.steer(groups,now)){trapSteerSentAt=now;if(++trapSteerSent%50==1)note(("TRAPSTEER says "+std::to_string(mine.size())+" member(s) of its trap(s) ("+std::to_string(trapSteerSent)+" STEERs so far)\n").c_str());}}
    }
    void runSpawnLine(const mod::spawnreg::Command& c){
        namespace sr=mod::spawnreg;
        auto news=[&](const std::string& refused){if(c.tag&&spawnNews.size()<16)spawnNews.push_back({"spawn",refused});};   // a job's spawn trap (tickJobs)
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("SPAWNREG refused: needs puppet_probe (the lab's command files)\n");news("off here (the spawn registry needs puppet_probe)");return;}
        spawnRegSetup();
        if(c.verb==sr::Verb::Census){note(spawnReg.census().c_str());note(bosses.census().c_str());return;}
        if(c.verb==sr::Verb::Despawn){
            std::string why;
            if(c.all)note(("SPAWNREG "+std::to_string(spawnReg.releaseAll())+" group(s) to release\n").c_str());
            else if(c.tag)note(("SPAWNREG "+std::to_string(spawnReg.releaseOwner(sr::ownerOfTag(*c.tag)))+" group(s) of tag "+std::to_string(*c.tag)+" to release\n").c_str());
            else note(spawnReg.release(*c.key,why)?"SPAWNREG release asked\n":("SPAWNREG release refused: "+why+"\n").c_str());
            tickSpawnReg(mod::nowMs());   // released in this frame, not the next tick's
            return;}
        // The point on the ground under it (groundz.h): the given height is only the hint, kept when nothing was hit.
        sr::Placement p=c.placement;
        if(p.options.get("ground")=="keep"){   // a trap's ground=keep: the given height, no ground cast
            if(!p.zGiven){note(("SPAWNREG spawn "+p.kind+" refused: ground=keep needs a height\n").c_str());news("ground=keep needs a height");return;}
            note(("SPAWNREG "+p.kind+" at "+std::to_string(p.at[0])+" "+std::to_string(p.at[1])+": the given height "+std::to_string(p.at[2])+" kept (ground=keep)\n").c_str());}
        else{const auto g=groundUnder(p.at[0],p.at[1],p.zGiven?std::optional<double>(p.at[2]):std::nullopt);
         if(g.found){note(("SPAWNREG "+p.kind+" at "+std::to_string(p.at[0])+" "+std::to_string(p.at[1])+": ground "+std::to_string(g.z)+(p.zGiven?" (given "+std::to_string(p.at[2])+")":std::string())+", "+g.source+"\n").c_str());p.at[2]=g.z;}
         else if(!p.zGiven){note(("SPAWNREG spawn "+p.kind+" refused: no height given and "+g.source+"\n").c_str());news("no ground under the point");return;}
         else note(("SPAWNREG "+p.kind+" at "+std::to_string(p.at[0])+" "+std::to_string(p.at[1])+": the given height "+std::to_string(p.at[2])+" kept, "+g.source+"\n").c_str());}
        std::string why;const uint32_t key=spawnReg.place(p,why);
        if(!key){note(("SPAWNREG spawn "+p.kind+" refused: "+why+"\n").c_str());news(why);return;}
        news("");
        if(p.kind=="hands"){handsManagerBytes.reset();handsCrowdBytes.reset();handsWatchLines=0;}   // a fresh watch for its evidence
        std::ostringstream o;o<<"SPAWNREG queued group "<<key<<": "<<p.count<<" "<<p.kind<<" ("<<mod::spawnkinds::behaviourName(p.behaviour)
            <<", owner "<<p.owner<<"); `spawned` reads its progress, `despawn "<<key<<"` gives it back\n";note(o.str().c_str());
        tickSpawnReg(mod::nowMs());}   // placed in this frame when its files are in
    // Soldiers (MULE-family bodies) made from a streamed humanload: their unit resource's R+0x24 paced like muleat's pools.
    std::map<uint64_t,std::pair<uint32_t,bool>> soldierPace;
    void paceSoldiers(const std::function<void(const std::string&)>& log){
        namespace hl=mod::humanload;
        try{if(!muleAtApi){muleAtApi=mod::muleat::native(*sampler);muleAtApi->ground=groundFn();}}catch(const std::exception&){return;}
        for(const auto& load:humanLoads){
            if(!load.active||!load.complete||!load.resource||hl::family(load.kind)!=hl::Family::Soldier)continue;
            std::vector<uint64_t> actors;for(const auto& o:warriorMade.owned)if(o.resource==load.resource)actors.push_back(o.actor);
            if(actors.empty())continue;
            auto& p=soldierPace[load.resource];
            try{p.first=mod::muleat::paceUnit(*sampler,load.resource,actors,muleAtApi->poke,p.first,p.second,log);}
            catch(const std::exception& e){log(std::string("SPAWNREG soldier pacing: ")+e.what()+"\n");}}
    }
    // The walking kinds' movement and awareness (spawnreg.h patrols; mule_goal.h): soldiers, MULEs and Demens on hold walk
    // a small loop round their home, on move.mode=route the drawn route, on follow after the porter, each step the
    // game's own forced destination; one that does not walk and is FarM off is teleported there. aware=alert: each member
    // is alerted for the porter once; aware=calm: its AI put to sleep, woken when the porter comes inside move.engage.
    struct Walker {uint64_t actor=0;mod::spawnreg::Patrol patrol;bool aware=false,asleep=false,life=false,speed=false;};
    std::deque<std::array<uint8_t,mod::spawnreg::UnitConfigSize>> lifeConfigs;   // life (%): the groups' unit config copies (kept: an actor may point at one)
    std::map<uint32_t,std::vector<Walker>> walkers;uint64_t leashAt=0;
    struct WalkTold {bool mode=false,late=false;unsigned alerted=0,asleep=0,life=0,speed=0;uint64_t since=0;const uint8_t* config=nullptr;uint64_t from=0;};std::map<uint32_t,WalkTold> walkTold;
    std::function<bool(uint64_t,const mod::enemyposes::Place&)> leashTeleport;std::optional<mod::mulegoal::AwareApi> awareApi;bool leashTried=false;
    std::map<uint32_t,unsigned> leashMoves;
#ifndef MOD_FAKE_NETWORK
    void leashGroups(uint64_t now){
        namespace sr=mod::spawnreg;namespace sp=mod::spawners;namespace mg=mod::mulegoal;
        if(!sampler||now<leashAt)return;leashAt=now+sr::SteerEveryMs;
        if(!leashTried){leashTried=true;
            try{leashTeleport=mod::enemyposes::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("SPAWNREG walking kinds: no teleport: ")+e.what()+"\n").c_str());}
            try{awareApi=mg::nativeAware(*sampler);}catch(const std::exception& e){note((std::string("SPAWNREG walking kinds: no AI calls: ")+e.what()+"\n").c_str());}}
        const auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        const auto porterAt=mod::puppet::transform(anchor.pose).position;const mg::Vec3 porter{porterAt[0],porterAt[1],porterAt[2]};
        const auto writable=mg::nativeWritable();const auto poke=mg::nativePoke();
        for(auto it=walkers.begin();it!=walkers.end();){auto g=spawnReg.groups().find(it->first);
            if(g==spawnReg.groups().end()||g->second.state!=sr::State::Alive){walkTold.erase(it->first);it=walkers.erase(it);}else ++it;}
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive)continue;
            const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            const std::string mode=g.p.options.get("move.mode");
            const std::string aware=g.p.options.get("target")=="none"?std::string("calm"):g.p.options.get("aware");   // target=none: asleep, as calm
            const bool hold=g.p.behaviour==sr::Behaviour::Hold,route=mode=="route",follow=mode=="follow";
            const int lifePct=g.p.options.number("life",100);
            const int speedPct=g.p.options.number("speed",100);
            const bool mirrored=trapMirrored(g.p.owner);   // a convoy trap owned by another game: its places (trapsteer.h)
            if(!hold&&!route&&!follow&&aware=="normal"&&lifePct==100&&speedPct==100&&!mirrored)continue;
            std::vector<uint64_t> actors;
            if(k->family==sr::Family::Mule){auto m=spawnMules.find(key);if(m!=spawnMules.end())for(const auto& b:m->second.batches)for(const auto& o:b.actors)actors.push_back(o.actor);}
            else for(auto id:g.members)for(const auto& o:warriorMade.owned)if(o.id==id)actors.push_back(o.actor);
            auto& ws=walkers[key];ws.resize(actors.size());
            auto& told=walkTold[key];if(!told.since)told.since=now;
            auto say=[&](const std::string& t){note(("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": "+t+"\n").c_str());};
            const double radius=g.p.options.number("move.radius",int(sr::LeashRingM)),engage=g.p.options.number("move.engage",0);
            const auto routeMode=sr::routeModeNamed(g.p.routeMode).value_or(sr::RouteMode::Loop);
            for(size_t i=0;i<actors.size();++i){
                auto& w=ws[i];const uint64_t a=actors[i];sr::Vec3 at{};uint8_t live=0;
                if(!a||!sampler->read(a+sp::ActorLive,&live,1)||!live||!sampler->read(a+sp::ActorPosition,at.data(),24)||!std::isfinite(at[0]))continue;
                if(w.actor!=a){w=Walker{};w.actor=a;
                    if(route)w.patrol=sr::routePatrol(g.p.route,routeMode,i,actors.size());
                    else if(hold)w.patrol=sr::holdLoop(sr::leashHome(g.p.at,i,actors.size()),radius);}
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
                if(engage>0&&(hold||route)&&std::hypot(at[0]-porter[0],at[1]-porter[1])<=engage)continue;   // engaged: its own AI
                std::optional<sr::Vec3> target;
                if(mirrored){const auto mk=trapMemberKey(key,i);if(!mk)continue;
                    const auto mv=trapMirror.plan(*mk,at,now,mod::trapsteer::WalkM,mod::trapsteer::SnapM);
                    if(mv.what==mod::trapsteer::Do::None)continue;
                    if(mv.what==mod::trapsteer::Do::Snap&&leashTeleport){mod::enemyposes::Place p;p.position=mv.to;p.rotation={1,0,0,0,1,0,0,0,1};
                        if(leashTeleport(a,p)&&++trapSnaps%20==1)note(("TRAPSTEER group "+std::to_string(key)+" "+g.p.kind+": a member "+std::to_string(int(mv.error))+" m off the owner's put there ("+std::to_string(trapSnaps)+" so far)\n").c_str());
                        continue;}
                    target=mv.to;}
                else if(follow)target=sr::followTarget(porter,i,actors.size());else if(hold||route)target=w.patrol.target(at);
                if(!target)continue;
                if(!told.mode){told.mode=true;
                    say(follow?"following the porter (a "+std::to_string(int(sr::FollowRingM))+" m ring)":route?"route of "+std::to_string(g.p.route.size())+" points ("+g.p.routeMode+")"
                        :"hold loop of "+std::to_string(sr::HoldNodes)+" nodes r "+std::to_string(int(radius))+" m round each home");}
                const auto why=mg::steer(*sampler,sampler->base,chain,at,porter,*target,true,writable,poke);
                if(!why.empty()&&why!=mg::Pending&&leashTeleport&&std::hypot(at[0]-(*target)[0],at[1]-(*target)[1])>sr::FarM){
                    mod::enemyposes::Place p;p.position=*target;p.rotation={1,0,0,0,1,0,0,0,1};
                    if(leashTeleport(a,p)&&++leashMoves[key]%20==1)
                        note(("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": a member far off its "+(follow?"porter":route?"route":"hold loop")+" and not walking ("+why+"): put there ("+std::to_string(leashMoves[key])+" so far)\n").c_str());}}}
    }
#endif
    // Multi-Sam targeting, lab tooling (multitarget.h): `targetinfo [N]` reads the porter (body 0), the N nearest other-
    // player bodies and the AI of the nearest walking groups; `aitarget GROUP BODY` (EXPERIMENTAL) alerts every member
    // of registry group GROUP for body BODY of the last targetinfo, the minds logged again 1 s and 5 s after.
    std::vector<mod::multitarget::Target> targetBodies;
    struct AiTargetWatch {uint32_t group=0;size_t body=0;std::vector<uint64_t> members;uint64_t at1=0,at5=0;};std::optional<AiTargetWatch> aiTargetWatch;
    std::vector<std::pair<std::string,uint64_t>> playerBodies(){
        std::vector<std::pair<std::string,uint64_t>> out;
        if(ownEntity)out.emplace_back("partner",ownEntity);
        if(otherBodies)for(auto k:otherBodies->keys())if(auto e=otherBodies->entity(k)){std::ostringstream o;o<<"other "<<std::hex<<k;out.emplace_back(o.str(),e);}
        if(crowdBodies)for(auto k:crowdBodies->keys())if(auto e=crowdBodies->entity(k))out.emplace_back("crowd "+std::to_string(k),e);
        return out;}
    std::vector<uint64_t> groupActors(uint32_t key,const mod::spawnreg::Group& g){
        std::vector<uint64_t> actors;const auto* k=mod::spawnkinds::find(g.p.kind);if(!k)return actors;
        if(k->family==mod::spawnreg::Family::Mule){auto m=spawnMules.find(key);if(m!=spawnMules.end())for(const auto& b:m->second.batches)for(const auto& o:b.actors)actors.push_back(o.actor);}
        else for(auto id:g.members)for(const auto& o:warriorMade.owned)if(o.id==id)actors.push_back(o.actor);
        return actors;}
    void runTargetInfo(uint32_t n){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;
        const auto anchor=anchorNow();
        if(!sampler||!anchor.entity){note("TARGETINFO refused: no porter\n");return;}
        mt::Vec3 porter{0,0,0};if(anchor.pose.available)porter={anchor.pose.position[0],anchor.pose.position[1],anchor.pose.position[2]};
        auto dist=[&](const mt::Target& t){return t.position?std::hypot((*t.position)[0]-porter[0],(*t.position)[1]-porter[1],(*t.position)[2]-porter[2]):1e18;};
        std::vector<mt::Target> others;for(const auto& [label,e]:playerBodies())others.push_back(mt::readTarget(*sampler,sampler->base,e,label));
        std::stable_sort(others.begin(),others.end(),[&](const mt::Target& a,const mt::Target& b){return dist(a)<dist(b);});
        if(others.size()>n)others.resize(n);
        targetBodies.clear();targetBodies.push_back(mt::readTarget(*sampler,sampler->base,anchor.entity,"porter"));
        for(auto& t:others)targetBodies.push_back(std::move(t));
        note(("TARGETINFO "+std::to_string(targetBodies.size()-1)+" other-player bodies shown of "+std::to_string(playerBodies().size())+"\n").c_str());
        for(size_t i=0;i<targetBodies.size();++i)note(("TARGETINFO body "+std::to_string(i)+mt::describe(targetBodies[i],sampler->base,porter)+"\n").c_str());
        // The nearest live groups of walking kinds, by their first member.
        struct Near {uint32_t key=0;std::string kind;double d=1e18;std::vector<uint64_t> actors;};std::vector<Near> groups;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            Near e;e.key=key;e.kind=g.p.kind;e.actors=groupActors(key,g);
            for(auto a:e.actors){mt::Vec3 at{};if(a&&sampler->read(a+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){e.d=std::hypot(at[0]-porter[0],at[1]-porter[1],at[2]-porter[2]);break;}}
            groups.push_back(e);}
        std::sort(groups.begin(),groups.end(),[](const Near& a,const Near& b){return a.d<b.d;});
        if(groups.empty())note("TARGETINFO no live group of a walking kind (spawn one: spawn mule 2 X Y, spawn soldier 2 X Y)\n");
        for(size_t i=0;i<groups.size()&&i<mt::MaxGroups;++i){const auto& e=groups[i];
            std::ostringstream o;o<<"TARGETINFO group "<<e.key<<" "<<e.kind<<" members "<<e.actors.size()<<" dist "<<e.d<<"\n";note(o.str().c_str());
            for(size_t j=0;j<e.actors.size()&&j<mt::MaxMembers;++j){const uint64_t entity=mt::actorEntity(*sampler,e.actors[j]);
                const auto m=mt::readMind(*sampler,sampler->base,entity);std::string h;
                for(size_t b=0;b<targetBodies.size();++b)h+=" "+std::to_string(b)+":"+mt::hostile(m,targetBodies[b]);
                note(("TARGETINFO group "+std::to_string(e.key)+" member "+std::to_string(j)+" actor "+mod::bosstrap::hexText(e.actors[j])+" hostile to bodies"+h+mt::describe(m,sampler->base,targetBodies)+"\n").c_str());}}
    }
    void runAiTarget(const mod::multitarget::Ask& ask,bool gameContext){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;
        const mt::Gate gate{config.puppetProbe&&!cargoCommand.empty(),gameContext};
        if(!sampler){note("AITARGET refused: no reader\n");return;}
        if(ask.body>=targetBodies.size()){note(("AITARGET refused: no body "+std::to_string(ask.body)+" in the last targetinfo (run targetinfo first)\n").c_str());return;}
        auto g=spawnReg.groups().find(ask.group);
        if(g==spawnReg.groups().end()||g->second.state!=sr::State::Alive){note(("AITARGET refused: group "+std::to_string(ask.group)+" is not a live registry group\n").c_str());return;}
        if(!awareApi&&!leashTried){leashTried=true;
            try{leashTeleport=mod::enemyposes::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("SPAWNREG walking kinds: no teleport: ")+e.what()+"\n").c_str());}
            try{awareApi=mod::mulegoal::nativeAware(*sampler);}catch(const std::exception& e){note((std::string("SPAWNREG walking kinds: no AI calls: ")+e.what()+"\n").c_str());}}
        // The body read again now; the current bodies are the porter and every other-player body.
        const auto& was=targetBodies[ask.body];const auto body=mt::readTarget(*sampler,sampler->base,was.entity,was.label);
        std::vector<uint64_t> current;if(const auto a=anchorNow();a.entity)current.push_back(a.entity);
        for(const auto& [label,e]:playerBodies())current.push_back(e);
        std::vector<mt::Mind> planned;std::vector<uint64_t> members;
        for(auto a:groupActors(ask.group,g->second)){const uint64_t e=mt::actorEntity(*sampler,a);if(!e)continue;planned.push_back(mt::readMind(*sampler,sampler->base,e));members.push_back(e);}
        note(("AITARGET EXPERIMENTAL group "+std::to_string(ask.group)+" "+g->second.p.kind+" ("+std::to_string(planned.size())+" members with a body) on body "+std::to_string(ask.body)+" "+body.label+" entity "+mod::bosstrap::hexText(body.entity)+"\n").c_str());
        for(const auto& m:planned)note(("AITARGET before member"+mt::describe(m,sampler->base,targetBodies)+"\n").c_str());
        mt::Alert alert;if(awareApi&&awareApi->alert)alert=awareApi->alert;
        const auto o=mt::alertAll(*sampler,sampler->base,gate,planned,body,current,targetBodies,alert,[this](const std::string& row){note(row.c_str());});
        note(("AITARGET done: "+std::to_string(o.called)+" called, "+std::to_string(o.refused)+" refused; the minds again in 1 s and 5 s\n").c_str());
        if(o.called){AiTargetWatch w;w.group=ask.group;w.body=ask.body;w.members=members;w.at1=mod::nowMs()+1000;w.at5=mod::nowMs()+5000;aiTargetWatch=w;}
    }
    void tickAiTargetWatch(uint64_t now){
        if(!aiTargetWatch||!sampler)return;auto& w=*aiTargetWatch;
        const bool first=w.at1&&now>=w.at1,last=now>=w.at5;if(!first&&!last)return;
        for(auto e:w.members)note(("AITARGET "+std::string(last?"5 s":"1 s")+" after, group "+std::to_string(w.group)+" body "+std::to_string(w.body)+" member"+mod::multitarget::describe(mod::multitarget::readMind(*sampler,sampler->base,e),sampler->base,targetBodies)+"\n").c_str());
        if(last)aiTargetWatch.reset();else w.at1=0;
    }
    // Write watch, lab tooling (writewatch.h, research/write-watch.md): `watch ADDR [LEN] [w|rw|x] [SECS] [HITS]` arms a
    // debug register on every thread of the game, `watch off|list`, `watchreport`. The handler only counts into the
    // engine's table; new rows, timeouts and the hit limit are told here twice a second.
    mod::writewatch::Controller writeWatch{mod::writewatch::engine::table()};
    uint64_t writeWatchAt=0,writeWatchTold=0,writeWatchImageSize=0;bool writeWatchRunning=false;
    mod::writewatch::Format writeWatchFormat(){
        mod::writewatch::Format f;f.module=mod::writewatch::engine::module;
        if(!sampler)return f;
        if(!writeWatchImageSize){uint32_t pe=0,size=0;   // SizeOfImage from the image's own PE header
            if(sampler->read(sampler->base+0x3c,&pe,4)&&pe<0x1000&&sampler->read(sampler->base+pe+0x50,&size,4))writeWatchImageSize=size;}
        f.image=sampler->base;f.imageSize=writeWatchImageSize;return f;}
    std::optional<uint64_t> writeWatchAddress(const mod::writewatch::Where& w,std::string& why){
        namespace ww=mod::writewatch;namespace sr=mod::spawnreg;namespace mt=mod::multitarget;
        uint64_t start=0;
        switch(w.base){
        case ww::Base::Raw:start=w.value;break;
        case ww::Base::Image:start=sampler->base+w.value;break;
        case ww::Base::Porter:start=anchorNow().entity;if(!start){why="no porter";return std::nullopt;}break;
        case ww::Base::Member:{
            const auto& gs=spawnReg.groups();uint32_t key=w.group;
            if(w.last){key=0;for(const auto& [k,g]:gs)if(g.state==sr::State::Alive)key=std::max(key,k);
                if(!key){why="no live registry group";return std::nullopt;}}
            auto g=gs.find(key);
            if(g==gs.end()||g->second.state!=sr::State::Alive){why="group "+std::to_string(key)+" is not a live registry group";return std::nullopt;}
            std::optional<mod::bossstate::Snapshot> snap;
#ifndef MOD_FAKE_NETWORK
            try{snap=mod::bossstate::read(*sampler,anchorNow().entity);}catch(const std::exception&){}
#endif
            const auto places=memberPlaces(key,g->second,snap);
            if(w.member>=places.size()||!places[w.member].first){why="group "+std::to_string(key)+" "+g->second.p.kind+" has no member "+std::to_string(w.member)+" with an actor ("+std::to_string(places.size())+" listed)";return std::nullopt;}
            const uint64_t actor=places[w.member].first;
            if(!w.entity){start=actor;break;}
            const auto* k=mod::spawnkinds::find(g->second.p.kind);
            if(k&&k->family==sr::Family::Boss){if(snap)for(const auto& a:snap->actors)if(a.address==actor)start=a.entity;}
            else start=mt::actorEntity(*sampler,actor);
            if(!start){why="member "+std::to_string(w.member)+" of group "+std::to_string(key)+" has no entity (not realized)";return std::nullopt;}
            break;}
        case ww::Base::Body:{
            const auto anchor=anchorNow();
            if(w.index==0){start=anchor.entity;if(!start){why="no porter";return std::nullopt;}break;}
            // As targetinfo numbers them: the other-player bodies nearest the porter first.
            mt::Vec3 porter{0,0,0};if(anchor.pose.available)porter={anchor.pose.position[0],anchor.pose.position[1],anchor.pose.position[2]};
            std::vector<std::pair<double,uint64_t>> bodies;
            for(const auto& [label,e]:playerBodies()){const auto t=mt::readTarget(*sampler,sampler->base,e,label);
                bodies.push_back({t.position?std::hypot((*t.position)[0]-porter[0],(*t.position)[1]-porter[1],(*t.position)[2]-porter[2]):1e18,e});}
            std::stable_sort(bodies.begin(),bodies.end(),[](const auto& a,const auto& b){return a.first<b.first;});
            if(w.index>bodies.size()){why="no body "+std::to_string(w.index)+" ("+std::to_string(bodies.size())+" other-player bodies)";return std::nullopt;}
            start=bodies[w.index-1].second;break;}
        case ww::Base::Gazer:case ww::Base::Hunter:{
            if(!cache.available){why="the porter's place is unknown";return std::nullopt;}
            const std::array<double,3> porter{cache.local.position[0],cache.local.position[2],cache.local.position[1]};   // presence axes to the game's
            const auto v=ww::gazers(*sampler,porter,w.base==ww::Base::Hunter);
            if(w.index>=v.size()){why="no "+std::string(w.base==ww::Base::Hunter?"hunting":"resting")+" gazer "+std::to_string(w.index)+" ("+std::to_string(v.size())+" live)";return std::nullopt;}
            start=v[w.index].actor;
            note(("WATCH "+std::string(w.base==ww::Base::Hunter?"hunter ":"gazer ")+std::to_string(w.index)+": actor "+mod::bosstrap::hexText(start)+" state "+std::to_string(v[w.index].state)+" at "+std::to_string(int(v[w.index].distance))+" m\n").c_str());
            break;}
        case ww::Base::Hit:{
            const auto r=writeWatch.reg(w.index,w.reg);
            if(!r){why="slot "+std::to_string(w.index)+" has no hit yet";return std::nullopt;}
            start=*r;break;}
        }
        return ww::follow(start,w.steps,[this](uint64_t at,uint64_t& v){return sampler->read(at,&v,8);},why);
    }
    void writeWatchCleared(unsigned slot,const std::string& why){
        note(("WATCH slot "+std::to_string(slot)+" cleared ("+why+"): its table follows\n").c_str());
        for(const auto& l:writeWatch.report(slot,writeWatchFormat()))note((l+"\n").c_str());}
    void runWriteWatch(const mod::writewatch::Command& c){
        namespace ww=mod::writewatch;
        if(!c.error.empty()){note(("WATCH refused: "+c.error+"\n").c_str());return;}
        if(c.verb==ww::Verb::Report){for(const auto& l:writeWatch.report(c.slot,writeWatchFormat()))note((l+"\n").c_str());return;}
        if(c.verb==ww::Verb::List){for(const auto& l:writeWatch.list(mod::nowMs(),ww::engine::status()))note((l+"\n").c_str());return;}
        if(c.verb==ww::Verb::Off){const auto v=writeWatch.off(c.slot);
            if(v.empty()){note("WATCH off: nothing armed\n");return;}
            ww::engine::want(writeWatch.desired());for(auto i:v)writeWatchCleared(i,"off");return;}
        ww::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        g.engine=ww::engine::available(g.engineWhy);
        if(auto why=ww::refusal(g);!why.empty()){note(("WATCH refused: "+why+"\n").c_str());return;}
        if(!sampler){note("WATCH refused: no reader\n");return;}
        std::string why;const auto at=writeWatchAddress(c.arm.where,why);
        if(!at){note(("WATCH refused: "+c.arm.where.text+": "+why+"\n").c_str());return;}
        if(auto bad=ww::check(*at,c.arm.len,c.arm.type);!bad.empty()){note(("WATCH refused: "+c.arm.where.text+" = "+mod::bosstrap::hexText(*at)+": "+bad+"\n").c_str());return;}
        uint64_t value=0;
        if(!sampler->read(*at,&value,c.arm.len)){note(("WATCH refused: "+c.arm.where.text+" = "+mod::bosstrap::hexText(*at)+" is unreadable\n").c_str());return;}
        const auto r=writeWatch.arm(c.arm,*at,value,mod::nowMs(),c.arm.where.text);
        if(!r.slot){note(("WATCH refused: "+r.why+"\n").c_str());return;}
        ww::engine::want(writeWatch.desired());
        std::ostringstream o;o<<"WATCH slot "<<*r.slot<<" armed: "<<c.arm.where.text<<" = "<<ww::where(*at,writeWatchFormat())<<" ("<<mod::bosstrap::hexText(*at)<<") len "<<c.arm.len
            <<" "<<ww::typeName(c.arm.type)<<" value "<<mod::bosstrap::hexText(value)<<" for "<<c.arm.secs<<" s or "<<c.arm.hits<<" hits; every thread within "<<ww::SweepMs<<" ms\n";
        note(o.str().c_str());
    }
    void tickWriteWatch(uint64_t now){
        namespace ww=mod::writewatch;
        if(now<writeWatchAt)return;writeWatchAt=now+ww::NewLinesEveryMs;
        for(const auto& l:writeWatch.fresh(writeWatchFormat()))note((l+"\n").c_str());
        const auto gone=writeWatch.expire(now);
        if(!gone.empty()){ww::engine::want(writeWatch.desired());for(const auto& [slot,why]:gone)writeWatchCleared(slot,why);}
        const auto s=ww::engine::status();
        if(s.applied&&s.applied!=writeWatchTold&&s.applied==writeWatch.desired().generation){writeWatchTold=s.applied;
            std::ostringstream o;o<<"WATCH registers "<<(writeWatch.any()?"set":"cleared")<<" on "<<s.threads<<" threads (generation "<<s.applied<<", failed "<<s.failed<<", foreign "<<s.foreign<<")\n";note(o.str().c_str());}
        if(writeWatchRunning&&!s.running)note("WATCH handler removed: no debug register of ours is left on any thread\n");
        writeWatchRunning=s.running;
    }
    // The spawn mode (the Strandbox open, or a job under way; config spawn_preload): every spawnable kind's files loaded at
    // its start with their pools sized up front (spawn_pool, spawn_boss_pool) and held until it ends; then, or at a world
    // change, every idle load is given back at once. The process memory before and after is logged.
    bool spawnModeOn=false,spawnModeTold=false,spawnModeLab=false,spawnModeFreeing=false;uint64_t spawnModeAt=0,spawnModePorter=0,spawnModeOffAt=0;double spawnModeMb=0,spawnModeOffMb=0;std::vector<std::string> spawnModeKinds;
    static double processMb(){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        PROCESS_MEMORY_COUNTERS_EX m{};if(K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof m))return double(m.PrivateUsage)/1048576.0;
#endif
        return 0;}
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
            spawnReg.holdPool=config.spawnPool;bosses.poolHeadroom=config.spawnBossPool;bossPoolAsk=std::max(bossPoolAsk,config.spawnBossPool);
            size_t n=0;const size_t all=mod::spawnkinds::count();
            for(size_t i=0;i<all;++i){const auto* k=mod::spawnkinds::at(i);if(!k||!mod::spawnkinds::ready(*k))continue;
                if(const auto b=mod::bossapi::kindNamed(k->name)){if(*b==mod::bossapi::Kind::Ghost)continue;bosses.hold(*b);spawnModeKinds.push_back(k->name);++n;}
                else if(spawnReg.hold(k->name)){spawnModeKinds.push_back(k->name);++n;}}
            std::ostringstream o;o<<std::fixed<<std::setprecision(0)<<"SPAWNMODE on ("<<(spawnModeLab?"spawnmode on":job?"a job":"the Strandbox")<<"): "<<n<<" kinds' files loading, pools "<<config.spawnPool<<" (humans) and "
                <<config.spawnBossPool<<" (catchers); MULEs, Demens and BTs are resident or stream with their group; memory "<<spawnModeMb<<" MB\n";note(o.str().c_str());}
        else if(!want&&spawnModeOn){
            spawnReg.releaseHolds();bosses.releaseHolds();spawnModeOn=false;spawnModeFreeing=world;spawnModeOffAt=now;spawnModeOffMb=processMb();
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
    void tickSpawnReg(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        if(sampler)tickSpawnMode(now);
#endif
        if(!spawnRegReady)return;
        mod::spawnreg::Look look;
#ifdef MOD_FAKE_NETWORK
        look={true,1,1};
#else
        if(!sampler)return;
        const auto l=spawnLook();look.loaded=l.loaded&&l.inWorld;look.porter=l.porter;
        {const auto going=worldGoing();look.gameOver=going.first;look.loading=going.second;}
        sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&look.manager,8);
        {const auto anchor=anchorNow();if(anchor.pose.available){look.porterKnown=true;look.porterAt=mod::puppet::transform(anchor.pose).position;}}   // until.far
        auto log=[this](const std::string& row){note(row.c_str());};
        // One weapon slot round for every paced pool this tick: the registry's MULE groups and its soldiers.
        if(spawnReg.busy()||!spawnMules.empty())ensureWeaponSlots();
        trimWeaponSlots(now);
        mod::muleat::slotRound(*sampler);
        struct RoundEnd{~RoundEnd(){mod::muleat::slotRoundEnd();}} roundEnd;
        paceSoldiers(log);
        // The groups' own spawners: each MULE group's stream finished, each BT group's rain renewed; a group the registry
        // no longer holds (another world, refused) has what is left given back by its own State or Holder.
        if(muleAtApi)for(auto it=spawnMules.begin();it!=spawnMules.end();){
            auto gate=muleAtGate(true);gate.lab=false;
            try{mod::muleat::tick(*sampler,gate,*muleAtApi,it->second,log);}catch(const std::exception& e){note((std::string("SPAWNREG MULEs: ")+e.what()+"\n").c_str());}
            const auto g=spawnReg.groups().find(it->first);
            const bool held=g!=spawnReg.groups().end()&&(g->second.state==mod::spawnreg::State::Placing||g->second.state==mod::spawnreg::State::Alive||g->second.state==mod::spawnreg::State::Releasing);
            if(!held&&!it->second.pending&&mod::muleat::release(*sampler,gate,*muleAtApi,it->second,log)&&mod::muleat::drop(*sampler,gate,*muleAtApi,it->second,log)){it=spawnMules.erase(it);continue;}
            ++it;}
        for(auto it=spawnBts.begin();it!=spawnBts.end();){
            auto gate=btAreasGate(true);gate.lab=false;gate.job=true;const uint64_t porter=anchorNow().entity;
            it->second.tick(*sampler,porter,now,gate,btAreasAdapter(),log);
            const auto g=spawnReg.groups().find(it->first);
            const bool held=g!=spawnReg.groups().end()&&(g->second.state==mod::spawnreg::State::Placing||g->second.state==mod::spawnreg::State::Alive||g->second.state==mod::spawnreg::State::Releasing);
            if(!held&&it->second.releaseAll(*sampler,porter,now,gate,btAreasAdapter(),log)&&it->second.drop(*sampler,porter,now,gate,btAreasAdapter(),log)){it=spawnBts.erase(it);continue;}
            ++it;}
#endif
        try{spawnReg.step(look,now);}catch(const std::exception& e){note((std::string("SPAWNREG step unavailable: ")+e.what()+"\n").c_str());}
        mstateTick(now);   // the live matrix's timings and mreset (mstate_glue.inc)
#ifndef MOD_FAKE_NETWORK
        if(look.loaded&&!look.gameOver&&!look.loading)leashGroups(now);
        // The hands' evidence (live hd2/hg7: a crowd was kept at H+0x158 and never showed, H+0x140 stayed 0): while a hands
        // group lives, the hunter manager (0x200 bytes) and the object it keeps (0x200 bytes) read twice a second, what
        // changed logged, at most HandsWatchLines lines.
        if(now>=handsWatchAt&&handsWatchLines<HandsWatchLines){handsWatchAt=now+500;bool live=false;
            for(const auto& [key,g]:spawnReg.groups())live=live||(g.p.kind=="hands"&&(g.state==mod::spawnreg::State::Alive||g.state==mod::spawnreg::State::Placing));
            uint64_t H=0;if(live&&sampler->read(sampler->base+mod::btareas::HunterManagerSlot,&H,8)&&H){
                auto watchBytes=[&](mod::spawnreg::ByteWatch& bw,uint64_t at,const char* what){
                    std::vector<uint8_t> bytes(0x200);if(!at||!sampler->read(at,bytes.data(),bytes.size()))return;
                    const auto d=bw.step(bytes);if(d.empty())return;++handsWatchLines;note(("HANDS "+std::string(what)+" "+mod::bosstrap::hexText(at)+": "+d+"\n").c_str());};
                watchBytes(handsManagerBytes,H,"hunter manager");
                watchBytes(handsCrowdBytes,mod::btareas::huntersHeld(*sampler),"crowd object");}}
#endif
    }
#include "mstate_glue.inc"
    bool arenaKept(uint8_t type){
        for(const auto& k:farState.kept)if(k.type==int(type)&&mod::spawners::intact(*sampler,sampler->base,k).empty())return true;
        return false;}
    mod::bosstrap::Result arenaStep(size_t i,mod::bosstrap::Step step,const mod::bosstrap::Want& w,std::string& why){
        namespace bt=mod::bosstrap;
#ifdef MOD_FAKE_NETWORK
        return fakeArenas[i].run(step,w.at,arenaTraps[i].boss(),why);
#else
        using R=bt::Result;namespace al=mod::arenaload;namespace sp=mod::spawners;using P=al::Progress;
        const al::Boss boss=arenaTraps[i].boss()==bt::Boss::Titan?al::Boss::Titan:al::Boss::Whale;const uint8_t type=bt::catcherType(arenaTraps[i].boss());
        try{
            switch(step){
            case bt::Step::Load:{al::Command c;c.verb=al::Verb::Load;c.boss=boss;c.templateRoute=true;c.uuid=al::sceneUuid(boss);
                if(runArenaLoad(c,true,&why)!=P::Complete)return R::Refused;arenaLoadMine[arenaIndex(boss)]=true;return R::Ok;}
            case bt::Step::Poll:{al::Command c;c.verb=al::Verb::Loaded;c.boss=boss;
                const auto p=runArenaLoad(c,true,&why);if(p==P::Refused)return R::Refused;if(p==P::Waiting)return R::Waiting;
                if(arenaKept(type))return R::Ok;
                sp::Command keep;keep.verb=sp::Verb::CatcherKeep;keep.type=type;runSpawner(keep,anchorNow(),true,0,false);   // again (refused while riding, say)
                if(arenaKept(type))return R::Ok;
                why="the arena's territory is not kept yet (catcherkeep "+std::to_string(type)+": the mod log says why)";return R::Waiting;}
            case bt::Step::Spawn:{sp::Command c;c.verb=sp::Verb::CatcherFar;c.at=w.at;c.hasAt=true;c.type=type;c.mode=0;
                c.path=sp::JobPath;   // a titan's path laid towards the porter: the titan starts only when his nearest path point is >15 m away
                // Beside another fight of ours: keyed, with the census's rules (two fights at most for a job).
                const bool beside=spawnMade.fight||farState.borrowed.active||!spawnMade.fights.empty()||!farState.keyed.empty();
                if(beside){c.keyed=true;c.trap=ArenaKeyBase+uint32_t(i);c.fights=JobFights;}
                if(!runSpawner(c,anchorNow(),true,0,false)){why=spawnWhy;return R::Refused;}
                if(beside)arenaKey[i]=c.trap;
                return R::Ok;}
            case bt::Step::End:{
                const uint32_t id=arenaFightId(i);
                if(id==sp::NoActor){why.clear();return R::Ok;}   // forgotten at a load (spawners.h Made::world), or ended
                // A titan's entity, read before its actor goes: runSpawner takes it out of the world after the release
                // (bosstrap.h); here only when the fight was over already.
                uint64_t entity=0;
                if(boss==al::Boss::Titan){std::vector<mod::bosstrap::SeenRecord> records;
                    for(const auto& f:mod::multiboss::read(*sampler).fights)records.push_back({f.id,f.type,f.active,f.entity});
                    entity=mod::bosstrap::entityToTake(records,id);}
                sp::Command c;c.verb=sp::Verb::CatcherAtEnd;c.mode=sp::NoSphere+sp::EndRelease;if(arenaKey[i])c.id=id;   // this fight only
                if(runSpawner(c,anchorNow(),true,0,false))return R::Ok;
                why=spawnWhy;bool running=false;
                for(uint32_t x:sp::readFight(*sampler,sampler->base).ids)running=running||(x&sp::NoActor)==id;
                if(!running){note("ARENATRAP the trap's fight is over already: nothing to end\n");titanLeave(entity);
                    if(arenaKey[i])spawnMade.forget(id);else{spawnMade.fight.reset();spawnMade.point.reset();}return R::Ok;}
                return R::Refused;}
            case bt::Step::DropFar:{sp::Command c;c.verb=sp::Verb::CatcherFarDrop;c.mode=0;
                if(arenaKey[i]){c.keyed=true;c.trap=*arenaKey[i];}
                if(runSpawner(c,anchorNow(),true,0,false)){arenaKey[i].reset();return R::Ok;}why=spawnWhy;return R::Refused;}
            case bt::Step::DropKept:{
                sp::Gate g;g.puppetProbe=config.puppetProbe&&!cargoCommand.empty();g.gameThread=true;g.inWorld=true;g.loaded=cache.available&&!cache.gated;
                if(auto no=sp::gate(g);!no.empty()){why=no;return R::Refused;}
                if(!farState.restored.empty()){why="arenarestore has a territory listed (arenadrop first)";return R::Refused;}
                auto farApi=sp::nativeFar(*sampler);size_t held=0;sp::giveBack(*sampler,sampler->base,farState,farApi,type,[this](const std::string& row){note(row.c_str());},&held);
                if(held){why=std::to_string(held)+" kept territory(ies) stay held: another fight runs on it, or C+0xc0 still names its data";return R::Refused;}
                return R::Ok;}
            case bt::Step::Unload:{
                bool& mine=arenaLoadMine[arenaIndex(boss)];
                if(!arenaLoads[arenaIndex(boss)].active||!mine){mine=false;why.clear();return R::Ok;}   // nothing of the driver's
                al::Command c;c.verb=al::Verb::Unload;c.boss=boss;
                if(runArenaLoad(c,true,&why)!=P::Complete)return R::Refused;mine=false;return R::Ok;}
            default:return R::Ok;}
        }catch(const std::exception& e){why=std::string("unavailable: ")+e.what();return R::Refused;}
#endif
    }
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
    mod::bosstrap::Look arenaLook(){
        mod::bosstrap::Look look;
        const auto l=spawnLook();look.loaded=l.loaded;look.inWorld=l.inWorld;look.porter=l.porter;look.manager=l.manager;
        // The Game Over's other signs: its menu open, Annihilation, PlayerDied (ui.h names) count as no world as well.
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        if(u.pageId==1||(u.flagsKnown&&(u.flags&(mod::ui::bit(17)|mod::ui::bit(31+12)))))look.loaded=false;
        // For a titan's fight ended before the load (bosstrap.h): the Game Over shows, and whether a load runs (or the
        // flags are unread: then the world may be going away and nothing is ended in it).
        look.gameOver=u.pageId==1||(u.flagsKnown&&(u.flags&mod::ui::bit(13)));
        look.loading=!cache.available||!u.flagsKnown||(u.flags&mod::ui::LoadingMask)!=0;
        return look;}
    // The lab's titan fights in a Game Over (bosstrap.h GameOverWatch): ended by id, each entity taken out (runSpawner).
    mod::bosstrap::GameOverWatch labOver;
    void tickLabTitans(uint64_t now){
        namespace sp=mod::spawners;namespace bt=mod::bosstrap;
        if(!sampler||(spawnMade.fights.empty()&&!spawnMade.fight))return;
        if(!labOver.step(arenaLook(),now))return;
        std::vector<bt::MadeFight> made;
        for(const auto& [key,k]:spawnMade.fights)made.push_back({k.fight.id&sp::NoActor,key==ArenaKeyBase||key==ArenaKeyBase+1});
        if(spawnMade.fight){bool driver=false;for(size_t i=0;i<arenaTraps.size();++i)driver=driver||(arenaTraps[i].fightMine()&&!arenaKey[i]);
            made.push_back({spawnMade.fight->id&sp::NoActor,driver});}
        std::vector<bt::SeenRecord> records;
        try{for(const auto& f:mod::multiboss::read(*sampler).fights)records.push_back({f.id,f.type,f.active,f.entity});}catch(const std::exception&){return;}
        const auto ids=bt::labTitansToEnd(made,records);
        if(ids.empty())return;
        labOver.tried(now);
        note(("SPAWN Game Over with "+std::to_string(ids.size())+" lab titan fight(s): each ended and its entity taken out before the load\n").c_str());
        for(uint32_t id:ids){sp::Command c;c.verb=sp::Verb::CatcherAtEnd;c.mode=sp::NoSphere+sp::EndRelease;c.id=id;runSpawner(c,anchorNow(),true,0,false);}
    }
    void tickArenaTrap(uint64_t now){
        namespace bt=mod::bosstrap;
        for(size_t i=0;i<arenaTraps.size();++i){
        auto& driver=arenaTraps[i];const auto& wanted=arenaWanted[i];
        bt::Want w;
        if(wanted.on)if(auto b=bt::of(wanted.boss)){w.on=true;w.boss=*b;w.fight=wanted.fight;w.serial=wanted.serial;
            w.at={wanted.at.x,wanted.at.z,wanted.at.y};}   // presence axes (y up) to the game's (z up)
        w.lost=arenaLost[i];arenaLost[i]=false;
        if(!w.on&&!driver.active())continue;
        bt::Look look;
#ifdef MOD_FAKE_NETWORK
        look=fakeArenas[i].look();if(!fakeArenas[i].late&&fakeJobFlagsKnown&&(fakeJobFlags&mod::jobs::FlagGameOver)){look.loaded=false;look.gameOver=!look.loading;}
#else
        if(!sampler)return;
        look=arenaLook();
#endif
        // Another world: a keyed fight's id was the old world's (Made::world forgot it); its territory is still dropped.
        const auto step=driver.next(w,look,now);
        auto tell=[&]{for(auto& n:driver.take()){   // the news before the step's line: "another world" precedes its release
            static const char* const kinds[]={"loaded","load refused","fighting","fight refused","another world","released","ended before the load"};
            note(("ARENATRAP "+std::string(kinds[size_t(n.kind)])+" ("+bt::name(driver.boss())+(n.serial?", fight "+std::to_string(n.serial):std::string())+")"+(n.why.empty()?"":": "+n.why)+"\n").c_str());
            if(!n.serial&&wanted.fight)n.serial=wanted.serial;   // a load refused for a fight wanted: that fight's news
            if(arenaNews.size()<32)arenaNews.push_back(n);}};
        tell();
        if(step!=bt::Step::None){
            std::string why;const auto r=arenaStep(i,step,w,why);driver.done(step,r,why,now);
            const std::string row=std::string("ARENATRAP ")+bt::name(driver.boss())+" "+bt::stepName(step)+": "+(r==bt::Result::Ok?"ok":r==bt::Result::Waiting?"waiting":"refused")+(why.empty()?"":" ("+why+")");
            if(step!=bt::Step::Poll||r!=bt::Result::Waiting||why!=arenaWhyNoted[i]){note((row+"\n").c_str());arenaWhyNoted[i]=step==bt::Step::Poll&&r==bt::Result::Waiting?why:std::string();}}
        tell();}
    }
    std::filesystem::path bodyCommand;std::unique_ptr<mod::body::Probe> body;   // own-body experiment (body.h)
    // More Sams (others.h): bodies made and driven exactly like the partner's own body. bodyParts gives the game's calls
    // for one more (native builds only). crowdBodies is the lab command "crowd N" in puppet.double: N bodies standing in
    // rings around the partner (or around this porter while no partner is shown), all with the partner's animation; it
    // answers how many Sams one game holds and nothing of it is on the wire. otherBodies are the other players' bodies.
    std::function<mod::others::BodyParts()> bodyParts;
    std::unique_ptr<mod::others::Bodies> crowdBodies,otherBodies;size_t crowdWanted=0;
    uint64_t crowdNotedAt=0,crowdWorstUs=0,crowdSumUs=0,crowdTicks=0,crowdTickAt=0,crowdGapWorstMs=0;
    // Other players (others.h), presence only: a body each, besides the one partner. Config `others` is the most there
    // may be (0 = off). By the relay's pairs mode (`pairs`: a core session each) or its broadcast mode (`crowd`, crowd.h:
    // one client for everybody); `others` is whichever of the two runs, and everything past the transport uses it.
    std::unique_ptr<mod::others::Players> others;mod::others::Others* pairs=nullptr;mod::crowd::Crowd* crowd=nullptr;mod::others::Plan othersPlan;uint64_t othersNotedAt=0;std::array<size_t,4> othersNoted{{~size_t(0),0,0,0}};
    mod::deathpose::Tracker deathPose;mod::photomode::Guard photoGuard;bool photoModeNow=false;
#ifdef MOD_FAKE_NETWORK
    std::atomic<bool> fakePhotoMode{false};std::map<uint64_t,uint32_t> fakeOtherActions;
#endif
    std::vector<mod::others::Shown> othersShown;   // the other players as of this tick's tickOthers (their labels use it)
    mod::controls::Gather othersGather;std::atomic<bool> othersControls{false};   // this porter's controls for them (under controlsLock)
    // ---- SEAM: the transport for other players. ---------------------------------------------------------------------
    // Pairs mode: whatever carries the datagrams between players calls these five, always under `mutex`: the relay
    // (relayStart, relayPoll below, from the network thread's loop()), and in the fake world the test (mod_test_others_*).
    // Broadcast mode has one client (crowdStart): relayPoll hands it the relay's datagrams, and in the fake world the test
    // carries them (mod_test_relay_*).
    //   othersStart(self, link)            this player's id on the link is known; link.send(to, data, size) sends one datagram
    //   othersEntered(id, now), othersLeft(id, now)  who is near
    //   othersReceived(from, data, size, now)        one datagram from that player, as it was sent
    //   othersStop()                       the link is gone: everybody leaves
    void othersStart(uint64_t self,mod::others::Link link){
        if(!config.others||!self)return;
        mod::others::Settings s;s.self=self;s.session=config.session;s.cap=config.others;s.build=mod::WireBuild;s.nickname=config.nickname;
        s.gear=config.othersGear;s.carry=config.othersCarry!=0;   // what is only shown; everything else of theirs is dropped
        auto made=std::make_unique<mod::others::Others>(s,std::move(link),[]{return nonce();},[this](const std::string& row){note(row.c_str());});
        pairs=made.get();others=std::move(made);
        note(("OTHERS ready: up to "+std::to_string(config.others)+" other players"+(otherBodies?"\n":" (no bodies in this build)\n")).c_str());
    }
    // Broadcast mode: send(data, size) is one datagram to the relay.
    void crowdStart(uint64_t self,ds::broadcast::Client::Send send){
        if(!config.others||!self)return;
        mod::others::Settings s;s.self=self;s.session=config.session;s.cap=config.others;s.build=mod::WireBuild;s.nickname=config.nickname;
        s.gear=config.othersGear;s.carry=config.othersCarry!=0;
        ds::broadcast::ClientConfig c;c.soloPresence=config.playerStats;c.token=config.relayKey;c.nickname=ds::relay::nicknameText(config.nickname)?config.nickname:std::string();
        c.helloMs=mod::activeTimers().relayHelloMs;c.silentMs=mod::activeTimers().relaySilentMs;
        c.show=config.showOthers=="nobody"?ds::broadcast::Show::Nobody:config.showOthers=="friends"?ds::broadcast::Show::Friends:ds::broadcast::Show::Everyone;
        auto made=std::make_unique<mod::crowd::Crowd>(s,c,std::move(send),[this](const std::string& row){note(row.c_str());});
        crowd=made.get();others=std::move(made);
        note(("OTHERS ready (broadcast): up to "+std::to_string(config.others)+" other players"+(otherBodies?"\n":" (no bodies in this build)\n")).c_str());
    }
    void othersStop(){if(!others)return;others->clear(mod::nowMs());pairs=nullptr;crowd=nullptr;others.reset();fights.reset();storyBoss.reset();note("OTHERS stopped\n");}
    // `now` is the network loop's time for this pass, the one its tick is given. A later reading here put a session's
    // last receive after the tick's time, and the core's timeout (then an unsigned difference) fired at once (live
    // 2026-11-16: sessions dropped and reconnected all the time). The core no longer does that (CORE.md, "times out
    // of order"); one clock per pass stays the rule, so that lateness and delay are measured on one reading.
    void othersEntered(uint64_t id,uint64_t now){if(pairs)pairs->entered(id,now);}
    void othersLeft(uint64_t id,uint64_t now){if(pairs)pairs->left(id,now);}
    ds::Error othersLastError=ds::Error::None;
    void othersReceived(uint64_t from,const uint8_t* data,size_t size,uint64_t now){
        if(pairs){auto e=pairs->received(from,data,size,now);if(e!=ds::Error::None)othersLastError=e;}
#ifdef MOD_MUTANT_OTHERS_TO_PARTNER
        if(size==ds::WireSize&&pending.size()<256)pending.push_back({mod::nowUs(),now,std::vector<uint8_t>(data,data+size),size});   // mutant: one route for everybody
#endif
    }
    // The relay (core/relay.h; config relay, relay_key, player_id): a second UDP socket connected to the players' own
    // server, which says who is near and carries the datagrams of those pairs. Polled by the network thread under `mutex`.
#ifndef MOD_FAKE_NETWORK
    SOCKET relaySocket=INVALID_SOCKET;
#endif
    std::unique_ptr<ds::relay::Client> relayClient;bool relayOnline=false;uint64_t relayIn=0,relayOut=0,relayNotedAt=0;
#ifdef MOD_FAKE_NETWORK
    // The fake world has no relay socket. Pairs mode: the test is the relay; it reads what the sessions send from here
    // and hands the roster and the datagrams over through the seam (mod_test_others_*). Broadcast mode: the test is the
    // socket; it takes the client's datagrams for the relay from relayOutgoing and hands over the relay's
    // (mod_test_relay_*).
    struct OthersOut {uint64_t to;std::vector<uint8_t> bytes;};std::deque<OthersOut> othersOutgoing;std::deque<std::vector<uint8_t>> relayOutgoing;
#endif
    bool broadcastMode() const {
#ifndef MOD_MUTANT_RELAY_MODE
        return config.relayMode=="broadcast";
#else
        return false;
#endif
    }
    // Other players need a relay: `others` alone starts no session and sends nothing.
    bool relayWanted() const {
#ifndef MOD_MUTANT_OTHERS_NO_RELAY
        return !config.relay.empty()&&config.others;
#else
        return config.others!=0;
#endif
    }
    void relayStart(){
        if(!relayWanted())return;
#ifdef MOD_FAKE_NETWORK
        if(broadcastMode()){crowdStart(config.playerId?config.playerId:1,[this](const uint8_t* d,size_t n){++relayOut;if(relayOutgoing.size()<4096)relayOutgoing.emplace_back(d,d+n);});return;}
        mod::others::Link link;link.send=[this](uint64_t to2,const uint8_t* d,size_t n){++relayOut;if(othersOutgoing.size()<4096)othersOutgoing.push_back({to2,std::vector<uint8_t>(d,d+n)});};
        othersStart(config.playerId?config.playerId:1,std::move(link));
#else
        relaySocket=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(relaySocket==INVALID_SOCKET)throw std::runtime_error("relay UDP socket failed");
        sockaddr_in to{};to.sin_family=AF_INET;to.sin_port=htons(config.relayPort);to.sin_addr.s_addr=htonl(config.relayAddress);
        // Connected: the socket takes datagrams from the relay's address and port only, and is bound to the route to it.
        if(connect(relaySocket,reinterpret_cast<sockaddr*>(&to),sizeof(to)))throw std::runtime_error("relay address unreachable");
#ifdef _WIN32
        u_long nonblock=1;if(ioctlsocket(relaySocket,FIONBIO,&nonblock))throw std::runtime_error("nonblocking relay UDP failed");
#else
        if(fcntl(relaySocket,F_SETFL,O_NONBLOCK)<0)throw std::runtime_error("nonblocking relay UDP failed");
#endif
        if(broadcastMode()){
            crowdStart(config.playerId,[this](const uint8_t* d,size_t n){++relayOut;::send(relaySocket,reinterpret_cast<const char*>(d),int(n),0);});
            note(("RELAY "+config.relay+" as player "+std::to_string(config.playerId)+" (broadcast)\n").c_str());return;}
        ds::relay::ClientConfig rc;rc.id=config.playerId;rc.token=config.relayKey;rc.nickname=ds::relay::nicknameText(config.nickname)?config.nickname:std::string();
        rc.helloMs=mod::activeTimers().relayHelloMs;rc.silentMs=mod::activeTimers().relaySilentMs;
        relayClient=std::make_unique<ds::relay::Client>(rc,[this](const uint8_t* d,size_t n){::send(relaySocket,reinterpret_cast<const char*>(d),int(n),0);});
        mod::others::Link link;link.send=[this](uint64_t to2,const uint8_t* d,size_t n){if(relayClient&&relayClient->sendTo(to2,d,n))++relayOut;};
        othersStart(config.playerId,std::move(link));
        note(("RELAY "+config.relay+" as player "+std::to_string(config.playerId)+"\n").c_str());
#endif
    }
    // Broadcast mode: the relay's datagrams for the client (the client itself ticks in crowd->tick, after this), and the
    // notes. Where this porter is goes to the server from Crowd::local.
    void crowdPoll(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        for(unsigned budget=0;budget<256;++budget){
            char raw[2048];int n=recv(relaySocket,raw,sizeof(raw),0);if(n<=0)break;
            ++relayIn;crowd->receive(reinterpret_cast<const uint8_t*>(raw),size_t(n),now);
        }
#endif
        auto& client=crowd->client();
        if(client.online()!=relayOnline){relayOnline=client.online();
            note(relayOnline?"RELAY online (broadcast)\n":client.refusal()==ds::broadcast::Refusal::Build?"RELAY refused this player: the server wants another build\n"
                :client.refusal()!=ds::broadcast::Refusal::None?"RELAY refused this player\n":"RELAY offline: everybody near has left\n");}
        if(now-relayNotedAt>=mod::activeTimers().relayStatusLogMs){relayNotedAt=now;auto& k=client.counters();std::ostringstream o;
            o<<"RELAY broadcast "<<(relayOnline?"online":"offline")<<" near "<<client.nearby().size()<<" taken "<<crowd->size()<<" in "<<k.received<<" ("<<k.receivedBytes<<" bytes) out "<<k.sent<<" ("<<k.sentBytes
             <<" bytes) frames "<<k.frames<<" accepted "<<k.accepted<<" refused "<<k.refused<<" unknown "<<k.unknown<<" malformed "<<crowd->counters().malformed<<" fetches "<<k.fetches
             <<" clock offset "<<std::llround(client.offsetMs())<<" ms rtt "<<std::llround(client.rttMs())<<" ms";   // llround: a 32-bit long (Windows) overflowed to its minimum
            if(client.welcome().otherBuild)o<<" near with another build "<<client.welcome().otherBuild;
            o<<"\n";note(o.str().c_str());}
    }
    void relayPoll(uint64_t now){
        if(crowd){crowdPoll(now);return;}
#ifndef MOD_FAKE_NETWORK
        if(!relayClient)return;
        // Where this porter is: the relay decides from it who is near. No place while there is no pose (loading, cutscene).
        if(cache.available&&!cache.gated)relayClient->setPosition({{cache.local.position[0],cache.local.position[1],cache.local.position[2]}},gameArea);
        else relayClient->clearPosition();
        relayClient->tick(now);
        for(unsigned budget=0;budget<256;++budget){
            char raw[2048];int n=recv(relaySocket,raw,sizeof(raw),0);if(n<=0)break;
            uint64_t from=0;const uint8_t* payload=nullptr;size_t size=0;
            if(relayClient->receive(reinterpret_cast<const uint8_t*>(raw),size_t(n),now,from,payload,size)){++relayIn;othersReceived(from,payload,size,now);}
        }
        for(auto& e:relayClient->takeEvents()){if(e.enter)othersEntered(e.id,now);else othersLeft(e.id,now);}
        if(relayClient->online()!=relayOnline){relayOnline=relayClient->online();
            note(relayOnline?"RELAY online\n":relayClient->refusal()!=ds::relay::Refusal::None?"RELAY refused this player\n":"RELAY offline: everybody near has left\n");}
        if(now-relayNotedAt>=mod::activeTimers().relayStatusLogMs){relayNotedAt=now;std::ostringstream o;o<<"RELAY "<<(relayOnline?"online":"offline")<<" near "<<relayClient->nearby().size()<<" in "<<relayIn<<" out "<<relayOut;
            if(others){auto& k=others->counters();o<<" accepted "<<k.accepted<<" refused "<<k.refused<<" unknown "<<k.unknown<<" malformed "<<k.malformed<<" other build "<<k.foreignBuild<<" other kind "<<k.kind
                <<" last refusal \""<<ds::reason(othersLastError)<<"\"";}
            o<<"\n";note(o.str().c_str());}
#else
        (void)now;
#endif
    }
    void relayStop(){
        if(crowd){try{crowd->bye();}catch(...){}}
#ifndef MOD_FAKE_NETWORK
        if(relayClient){try{relayClient->bye();}catch(...){}relayClient.reset();}
        if(relaySocket!=INVALID_SOCKET){closesocket(relaySocket);relaySocket=INVALID_SOCKET;}
#endif
    }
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
    bool perfCallsUsable(){
        if(perfChecked)return perfUsable;perfChecked=true;
#ifdef _WIN32
        static const uint8_t rate[13]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0xfa};
        static const uint8_t shadow[9]={0x48,0x85,0xc9,0x0f,0x84,0x91,0x00,0x00,0x00};
        static const uint8_t minLod[14]={0x3b,0x91,0xa0,0x01,0,0,0x74,0x10,0x89,0x91,0xa0,0x01,0,0};
        static const uint8_t pbd[9]={0x48,0x85,0xc9,0x74,0x10,0xc5,0xf8,0x57,0xc0};
        uint8_t a[13]{},b[9]{},c[14]{},d[9]{};
        perfUsable=sampler&&sampler->read(sampler->base+0x235f5a0,a,13)&&sampler->read(sampler->base+0x234cfa0,b,9)&&!std::memcmp(a,rate,13)&&!std::memcmp(b,shadow,9)
            &&sampler->read(sampler->base+0x237c930,c,14)&&sampler->read(sampler->base+0x239f5a0,d,9)&&!std::memcmp(c,minLod,14)&&!std::memcmp(d,pbd,9);
#endif
        if(!perfUsable)note("PERF body rate, shadow and cloth calls unavailable: the functions differ (far bodies keep their shadows and cloth)\n");
        return perfUsable;}
    // Before the bodies are driven: each body's state from its distance (bodylod.h); one hidden for it gets no goal.
    void bodyLodTick(const mod::puppet::Anchor& anchor){
        std::vector<mod::bodylod::Body> bodies;bodies.reserve(othersPlan.wants.size());
        for(auto& w:othersPlan.wants){mod::bodylod::Body b;b.key=w.key;if(w.goal)b.at=w.goal->position;bodies.push_back(b);}
        std::optional<std::array<double,3>> here;if(anchor.pose.available)here=mod::puppet::transform(anchor.pose).position;
        mod::bodylod::Settings s;s.detailMetres=config.bodyDetailMetres;s.hideMetres=perfHideMetres>0?perfHideMetres:double(config.bodyHideMetres);
        bodyLod.tick(bodies,here?&*here:nullptr,s);
        perfHidden=0;
        const uint64_t keepWatched=spectator&&spectator->active()?spectator->target():0;
        for(auto& w:othersPlan.wants)if(w.goal&&!w.freeze&&w.key!=keepWatched&&bodyLod.hidden(w.key)){w.goal=nullptr;w.sample=nullptr;++perfHidden;}
    }
    // After the bodies are driven: the game's calls for each of the mod's bodies of other players that is shown.
    void perfBodies(const mod::puppet::Anchor& anchor,uint64_t now){
        const bool lab=perfRate!=9||perfShadow!=9||perfMinLod!=99||perfPbd!=999;
        if((!lab&&!config.bodyDetailMetres&&perfApplied.empty())||!otherBodies||!perfCallsUsable())return;
#ifdef _WIN32
        std::optional<std::array<double,3>> here;if(anchor.pose.available)here=mod::puppet::transform(anchor.pose).position;
        std::set<uint64_t> seen;size_t slowed=0;
        for(auto& w:othersPlan.wants){
            const uint64_t e=otherBodies->entity(w.key);if(!e)continue;seen.insert(e);if(!w.goal)continue;   // hidden: kept as it is, own values remembered
            bool distant=perfFarMetres<=0;if(!distant&&here){double dx=w.goal->position[0]-(*here)[0],dy=w.goal->position[1]-(*here)[1],dz=w.goal->position[2]-(*here)[2];distant=dx*dx+dy*dy+dz*dz>perfFarMetres*perfFarMetres;}
            auto [it,fresh]=perfApplied.try_emplace(e);auto& a=it->second;
            if(fresh){uint8_t r=0;if(!sampler->read(e+0x204,&r,1)||r>6){perfApplied.erase(it);continue;}a.ownRate=r;}
            const uint8_t rate=distant&&perfRate<=6?perfRate:a.ownRate;
            if(rate!=a.rate){reinterpret_cast<void(*)(uint64_t,uint8_t)>(sampler->base+0x235f5a0)(e,rate);a.rate=rate;}
            if(rate!=a.ownRate)++slowed;
            {const uint32_t want=distant&&perfMinLod<99?perfMinLod:0;uint64_t r=0,back=0;
             if(want!=a.minLod&&sampler->read(e+0x60,&r,8)&&r&&sampler->read(r+0x80,&back,8)&&back==e){reinterpret_cast<void(*)(uint64_t,uint32_t)>(sampler->base+0x237c930)(r,want);a.minLod=want;}}
            // Shadow and cloth: the policy's, the lab's switches over it.
            const auto look=mod::bodylod::look(bodyLod.state(w.key),mod::bodylod::Lab{perfShadow,perfPbd},distant);
            uint64_t m=0;std::optional<float> cloth;
            if(sampler->read(e+0xb8,&m,8)&&m){float v=0;if(sampler->read(m+0x384,&v,4))cloth=v;}
            const auto change=a.look.step(look,cloth);
            if(change.shadow)reinterpret_cast<void(*)(uint64_t,bool,bool)>(sampler->base+0x234cfa0)(e,*change.shadow,true);
            if(change.cloth&&m)reinterpret_cast<void(*)(uint64_t,float)>(sampler->base+0x239f5a0)(m,*change.cloth);
        }
        for(auto it=perfApplied.begin();it!=perfApplied.end();)if(seen.count(it->first))++it;else it=perfApplied.erase(it);
        const std::array<size_t,3> counts{{seen.size(),bodyLod.reduced(),perfHidden}};
        if(lab?now-perfNotedAt>=10000:(counts!=perfNoted&&now-perfNotedAt>=10000)){perfNotedAt=now;perfNoted=counts;std::ostringstream o;
            o<<"BODIES "<<counts[0]<<", beyond "<<config.bodyDetailMetres<<" m without shadow and cloth "<<counts[1]<<", hidden beyond "<<(perfHideMetres>0?perfHideMetres:double(config.bodyHideMetres))<<" m "<<counts[2];
            if(lab){o<<"; lab: slowed "<<slowed<<" rate "<<int(perfRate)<<" shadow "<<int(perfShadow)<<" far "<<perfFarMetres<<" m min lod "<<perfMinLod<<" cloth "<<perfPbd<<"%";
                if(!perfApplied.empty()&&perfApplied.begin()->second.look.ownCloth())o<<" (first body's cloth multiplier was "<<*perfApplied.begin()->second.look.ownCloth()<<")";}
            o<<"\n";note(o.str().c_str());}
#else
        (void)anchor;(void)now;
#endif
    }
    // Lab: who writes into other entities' rep queues from a body's update (reptrace.h; `reptrace 1`).
    bool reptraceWanted=false;uint64_t reptraceNotedAt=0;std::map<uint64_t,uint64_t> reptraceSeen;
    void tickRepTrace(const mod::puppet::Anchor& anchor,uint64_t now){
        if(!reptraceWanted||!sampler)return;
        if(!mod::reptrace::installed()){try{mod::reptrace::install(*sampler);note("REPTRACE on\n");}catch(const std::exception& e){note((std::string("REPTRACE unavailable: ")+e.what()+"\n").c_str());reptraceWanted=false;return;}}
        std::vector<uint64_t> es;if(otherBodies)for(auto& w:othersPlan.wants)if(auto e=otherBodies->entity(w.key))es.push_back(e);
        if(ownEntity)es.push_back(ownEntity);   // the partner's body
        uint64_t r=0;if(anchor.entity)sampler->read(anchor.entity+0x60,&r,8);
        mod::reptrace::watch(es,r);
        if(now<reptraceNotedAt+10000)return;reptraceNotedAt=now;
        auto all=mod::reptrace::stacks();uint64_t sum=0;for(auto& s:all)sum+=s.count;
        note(("REPTRACE body updates seen "+std::to_string(mod::reptrace::bodyUpdateCalls())+", appends during them "+std::to_string(mod::reptrace::appendsFromBodies())+"; appends "+std::to_string(mod::reptrace::appends())+", from bodies into others' queues "+std::to_string(sum)+" ("+std::to_string(all.size())+" stacks, "+std::to_string(es.size())+" bodies)\n").c_str());
        for(auto& s:all){uint64_t key=0;for(auto a:s.at)key=key*31+a;auto& seen=reptraceSeen[key];if(seen==s.count)continue;seen=s.count;
            std::ostringstream o;o<<"REPTRACE stack x"<<s.count<<(s.porter?" into THIS PORTER's queue":" into another entity's queue")<<":";
            for(auto a:s.at)if(a)o<<" 0x"<<std::hex<<a<<std::dec;o<<"\n";note(o.str().c_str());}
    }
    // The mod's bodies never run the inventory display for this porter's cargo (repguard.h): published every tick.
    bool repGuardTried=false;uint64_t repGuardNotedAt=0;
    void tickRepGuard(uint64_t now){
        if(!config.bodyRepGuard||!sampler)return;
        std::vector<uint64_t> es;
        if(otherBodies)for(auto& w:othersPlan.wants)if(auto e=otherBodies->entity(w.key))es.push_back(e);
        if(crowdBodies)for(size_t i=0;i<crowdBodies->size()&&i<64;++i)if(auto e=crowdBodies->entity(i))es.push_back(e);
        if(ownEntity)es.push_back(ownEntity);
        mod::repguard::bodies(es);
        if(!repGuardTried){repGuardTried=true;   // before any body's first update
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            try{mod::repguard::install(*sampler);note("BODY guard on: bodies never run the inventory display for this porter's cargo\n");}catch(const std::exception& e){note((std::string("BODY guard unavailable: ")+e.what()+"\n").c_str());}
#endif
        }
        if(mod::repguard::installed()&&now>=repGuardNotedAt+60000){repGuardNotedAt=now;note(("BODY guard: "+std::to_string(mod::repguard::skipped())+" cargo display updates skipped on "+std::to_string(es.size())+" bodies\n").c_str());}
    }
    void tickOthers(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        tickRepTrace(anchor,now);
        othersShown.clear();
        if(!otherBodies||(!others&&!otherBodies->size()))return;
        if(others)othersShown=others->frame(now);
        carryPlaceBody();   // group_carry: the carried player's body at this porter's back
        const auto& shown=othersShown;
#ifndef MOD_MUTANT_PHOTO_HIDES
        const bool show=!event||photoGuard.paused();
#else
        const bool show=!event;
#endif
        mod::others::plan(shown,show,config.partnerPoses,config.partnerAnimation,othersPlan);
#ifndef MOD_MUTANT_DEATH_POSE_OFF
        // Not while this game loads or plays a cutscene: nobody is shown then, not even a player dying in his own event.
        if(config.othersDeathPose&&!photoGuard.paused())
            deathPose.apply(shown,show&&!cache.gated,config.partnerPoses,now,othersPlan,[this](uint64_t id,mod::deathpose::Stage st){
                note(("DEATH player "+std::to_string(id)+" "+mod::deathpose::stageName(st)+"\n").c_str());});
#endif
        // A player who left while the body wears gear copies: the copies' removal is queued now, the body's next tick.
#ifndef MOD_MUTANT_OTHERS_UNDRESSED
        if(gears){auto gone=mod::others::undress(shown,gears->keys(),othersPlan);
#ifndef MOD_MUTANT_PHOTO_HIDES
            photoGuard.protectUndress(gone,now);
#endif
            for(auto key:gone)gears->remove(key,anchor.entity);}
#endif
#ifndef MOD_MUTANT_PHOTO_HIDES
        photoGuard.apply(shown,now,othersPlan);
#endif
        bodyLodTick(anchor);
#ifndef MOD_MUTANT_SPECTATE_GONE
        if(spectator&&spectator->active()){
            std::vector<uint64_t> liveKeys;liveKeys.reserve(othersPlan.wants.size());
            for(auto& w:othersPlan.wants)if(w.goal)liveKeys.push_back(w.key);
            spectator->beforeRemove(liveKeys);
            spectatingNow.store(spectator->active(),std::memory_order_relaxed);
        }
#endif
        otherBodies->drive(othersPlan.wants,anchor,now);
        perfBodies(anchor,now);
        if(!photoGuard.paused()){
            tickOtherVehicles(anchor,event,now);
            tickOtherCarts(event,now);
        }
        std::array<size_t,4> state{{shown.size(),others?others->connected():0,otherBodies->made(),otherBodies->driving()}};
        if(state!=othersNoted&&now-othersNotedAt>=2000){othersNoted=state;othersNotedAt=now;std::ostringstream o;
            o<<"OTHERS near "<<state[0]<<" connected "<<state[1]<<" bodies made "<<state[2]<<" shown "<<state[3]<<"\n";note(o.str().c_str());}
    }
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
    std::vector<mod::gear::Node> gearNodes(uint64_t porter) {
#ifdef MOD_FAKE_NETWORK
        std::vector<mod::gear::Node> out;if(!porter)return out;unsigned worn=fakeGear.load();
        auto piece=[&](uint64_t entity,uint64_t vtable,uint64_t mover,const char* helper,bool visible){
            mod::gear::Node n;n.entity=entity;n.vtable=sampler->base+vtable;n.moverVtable=sampler->base+mover;n.helper=helper;n.flags=visible?mod::gear::FlagVisible:0;out.push_back(n);};
        piece(0x7001,mod::gear::BackpackVtable,mod::gear::BackpackMoverVtable,"HLP_Backpack",worn&1);
        piece(0x7002,mod::gear::EntityVtable,mod::gear::HelperMoverVtable,"HLP_Hcuf",worn&2);
        piece(0x7003,mod::gear::WeaponVtable,mod::gear::HelperMoverVtable,"HLP_WeaponHolster",worn&4);   // a weapon (others_weapon), shown with bit 2
        return out;
#else
        return mod::gear::snapshot(*sampler,porter);
#endif
    }
    // Is the body visible, and where: nothing while it cannot be read (no piece is ever made at an unreadable place).
    std::optional<mod::gear::Site> gearSite(uint64_t body) {
        auto pose=mod::puppet::readEntityPose(*sampler,body);if(!(pose.available&&pose.coherent))return std::nullopt;
        mod::gear::Site site;uint64_t flags=0;site.shown=sampler->read(body+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
        site.at=mod::puppet::transform(pose);return site;
    }
    void makeGears(mod::gear::Api api) {
        gears=std::make_unique<mod::gear::Mirrors>(std::move(api),[this](uint64_t body){return gearSite(body);},[this]{return gearNodes(gearPorter);},
            sampler->base,[this](const std::string& row){note(row.c_str());});
        gears->weaponAt(config.othersWeapon);   // lab others_weapon: where a weapon a player's set names hangs ("" off)
    }
    // Where the copy of a backpack is (the cases hang on it). The fake world's copies have no place of their own: the body's.
    mod::Pose packPose(uint64_t pack,uint64_t body) {
#ifdef MOD_FAKE_NETWORK
        (void)pack;return mod::puppet::readEntityPose(*sampler,body);
#else
        (void)body;return mod::puppet::readEntityPose(*sampler,pack);
#endif
    }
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
    std::function<void(uint32_t)> cargoGive,cargoDelete;std::function<void(uint8_t,const mod::puppet::Transform&,bool)> construct;std::function<uint32_t(uint8_t,const mod::puppet::Transform&,const std::vector<uint16_t>&)> constructRequest;std::function<bool(uint64_t,unsigned,bool)> partToggle;
    std::function<void(const std::array<float,4>&,const std::array<float,4>&,const mod::puppet::Transform&,bool,bool,bool)> unconstruct;
    std::function<void()> continueLastSave;mod::AutoContinue autoContinue;bool autoNoted=false,continueAgain=false;
    std::function<bool()> gameEvent;bool inEvent=false;uint64_t eventOverAt=0;std::atomic<bool> fakeEvent{false};
    // Shared cargo (cargo.h): placements read from the game's cargo map go to the partner; theirs are created here.
    mod::cargo::Sync cargoSync;uint64_t cargoReadAt=0,cargoManagerSlot=0,cargoManagerVtable=0,cargoSent=0,cargoMade=0,cargoTaken=0,cargoRemoved=0;
    uint64_t cargoFullAt=0;unsigned cargoLimit=mod::cargo::FirstRecords;   // a full record scan every 4 s, quick scans up to its mark
    bool cargoIdsSet=false;
    // One shared load per order (orderload.h): opt-in share_order_load.
    mod::orderload::Loads orderLoads;std::optional<mod::orderload::Tag> loadTag;std::optional<mod::orderload::Case> loadSaved;
    std::function<bool(const mod::orderload::Case&)> orderCaseCreate;bool orderCaseTried=false;uint64_t loadSent=0,loadMade=0,loadStripped=0;unsigned loadLeftNoted=0;
    void needOrderCaseCreate(){
        if(orderCaseTried||!sampler)return;
        orderCaseTried=true;try{orderCaseCreate=mod::orderload::nativeCreate(*sampler);}catch(const std::exception& e){note((std::string("ORDERLOAD unavailable: ")+e.what()+"\n").c_str());}}
    void tickCargo(uint64_t now) {
        // Watch the world even while the partner is away: what is placed or taken meanwhile is queued by the core and
        // sent when the partner connects (the core keeps undelivered events across reconnects).
        if(!core)return;
        // Shared ids below 2^53 (a wire t-field): 32 random bits above a 20-bit counter.
        if(!cargoIdsSet){cargoSync.setIdBase((nonce()>>32)<<20);cargoIdsSet=true;}
        auto incoming=core->takeCargo();
        bool coop=partnerMode()&&cargoCreate&&cargoManagerSlot;
        for(auto& e:incoming) {
            if(e.type==mod::carry::WireType){if(config.carryVisual)carry.incoming(e,carrySink);continue;}
            if(e.type==mod::carryplace::WireType){                                       // where the partner's cases sit (tickStack)
                if(config.carryVisual)if(auto list=placeRx.feed(e)){placeShown=std::move(*list);note(("CARRY the partner's "+std::to_string(placeShown->size())+" cases have their places\n").c_str());}
                continue;}   // ds3: tickCarry
            if(e.type==mod::carryplace::CartWireType){                                   // the cases on the partner's cart (tickStack)
                if(config.partnerCart)if(auto list=cartPlaceRx.feed(e)){cartPlaceShown=std::move(*list);note(("CART the partner's cart carries "+std::to_string(cartPlaceShown->size())+" cases\n").c_str());}
                continue;}
            if(e.type==3){structIn.push_back(e);continue;}   // a structure (tickStructures)
            if(e.type==mod::enemies::WireType){enemyIn.push_back(e);continue;}
            if(e.type==mod::bts::WireType){btIn.push_back(e);continue;}
            if(e.type==mod::roads::WireType){roadIn.push_back(e);continue;}
            if(e.type==mod::voidout::WireType){voidIn.push_back(e);continue;}            // a voidout crater (tickVoidouts)
            if(e.type==LevelWire){levelIn.push_back(e);continue;}                      // a structure reached a level (tickStructures)             // road news (tickRoads)                // BT news (tickBts)   // a MULE went down (tickEnemies)
            if(e.type==mod::orders::WireType){orderIn.push_back(e);continue;}    // an order changed (tickOrders)
            if(e.type==mod::orderload::WireType){                                // the next placement is an order's case
                loadTag.reset();
                if(config.shareOrderLoad){loadTag=mod::orderload::decode({e.item,e.ref,e.position});if(!loadTag)note("ORDERLOAD a case's tag was refused (not a standard order's case)\n");}
                continue;}
            if(e.type==mod::rewards::WireType){rewardIn.push_back(e);continue;}  // a facility's connection total (tickRewards)
            if(e.type==mod::story::WireType){storyIn.push_back(e);continue;}     // story resync news (tickStory)
            if(e.type==5){pingIn.push_back(e);continue;}     // a ping (tickMarkers, marker.h)
            if(e.type==mod::signals::EventWireType){signalIn.push_back(e);continue;}   // a shout or a scan (tickSignals)
            if(e.type==mod::signals::VitalsWireType){if(!vitalsRx.feed(e))note("SIGNAL vitals refused: malformed\n");continue;}
            if(e.type==mod::likes::WireType){likeIn.push_back(e);continue;}   // a like (tickLikes, likes.h)
            if(e.type==mod::nametag::WireType){if(auto n=nameRx.feed(e)){partnerName=*n;note(("TAG partner name "+std::to_string(n->size())+" bytes\n").c_str());}continue;}   // nametag.h
            if(e.type==mod::outfit::WireType){               // the partner's art parts (tickGear, outfit.h)
                if(auto p=mod::outfit::decode(e)){if(!partnerParts||*partnerParts!=*p)note(("OUTFIT the partner wears "+std::to_string(__builtin_popcountll(p->enabled))+" of "+std::to_string(p->count)+" parts\n").c_str());partnerParts=*p;}
                continue;
            }
            if(e.type==mod::gear::GearWireType){             // the gear the partner shows (tickGear, gear.h)
                if(auto s=wornRx.feed(e)){bool changed=!partnerWorn||*partnerWorn!=*s;partnerWorn=*s;
                    if(changed)note(("GEAR the partner shows "+std::to_string(s->size())+" pieces\n").c_str());}
                continue;
            }
            if(!coop){note("CARGO partner event ignored (not in peer mode)\n");continue;}
            if(e.type==4) {   // the partner dismantled a structure: by ref, or by type and place when the ref is unknown here
                if(netCopies.known(e.ref))netCopies.dismantled(e.ref,now);
                else if(auto net=mod::structures::netVariant(uint8_t(e.item)))netCopies.dismantledAt(*net,{e.position[0],e.position[2],e.position[1]},now);
                continue;
            }
            if(e.type==2) {
                // The partner picked up (or used) a shared item: remove our copy if it lies in the world here.
                std::array<double,3> at{e.position[0],e.position[2],e.position[1]};   // adapter -> game axes
                if(orderLoads.cancel(e.ref)){note(("ORDERLOAD the partner took case "+std::to_string(e.ref)+" back before it was made here\n").c_str());continue;}
                auto index=cargoSync.partnerTook(e.ref,e.item,at);std::ostringstream o;
                if(index&&cargoDelete){cargoDelete(*index);++cargoRemoved;o<<"CARGO partner took "<<e.ref<<": removed record "<<*index<<"\n";}
                else o<<"CARGO partner took "<<e.ref<<": nothing to remove here\n";
                note(o.str().c_str());continue;
            }
            if(e.type!=1){note("CARGO unknown partner event type ignored\n");continue;}
            auto t=mod::puppet::fromState(e.position,e.yaw);
            if(auto tag=std::exchange(loadTag,std::nullopt);tag&&mod::orderload::belongs(*tag,e.ref)){
                // An order's case: made by tickCargo's look below once this game holds no record of that unit.
                mod::orderload::Case c;c.tag=*tag;c.name=e.item;c.id=e.ref;c.position=t.position;c.rotation=t.rotation;orderLoads.want(c,now);
                std::ostringstream o;o<<"ORDERLOAD partner put down unit "<<int(tag->unit)<<" of "<<std::hex<<tag->mission<<std::dec<<" ref "<<e.ref<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
                continue;}
            cargoSync.expect({e.item,t.position,e.ref},now);cargoCreate(e.item,t);++cargoMade;
            std::ostringstream o;o<<"CARGO created partner item "<<e.item<<" ref "<<e.ref<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
        }
        if(!coop||now-cargoReadAt<250)return;
        cargoReadAt=now;uint64_t manager=0;if(!sampler->read(cargoManagerSlot,&manager,8))return;
        auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        bool full=!cargoFullAt||now-cargoFullAt>=mod::activeTimers().cargoFullScanMs;auto scanStart=mod::nowUs();
        auto records=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,full?mod::cargo::MaxRecords:cargoLimit);if(records.empty())return;
        if(full){auto limit=mod::cargo::scanLimit(records);
            if(!cargoFullAt||limit!=cargoLimit){std::ostringstream o;o<<"CARGO full scan: "<<records.size()<<" records in use, quick scans to "<<limit
                <<", took "<<(mod::nowUs()-scanStart)/1000.<<" ms\n";note(o.str().c_str());}
            cargoFullAt=now;cargoLimit=limit;}
        std::set<uint64_t> deliveredUnits;   // share_order_load: the units this game counts as delivered (their handles)
        if(config.shareOrderLoad){
            for(auto& u:mod::orders::readUnits(*sampler,sampler->base))if(u.state==mod::orders::Delivered)deliveredUnits.insert(mod::orderload::handle(u.mission,u.unit));
            // The cargo this game made for an order it took on for the partner goes (never from the porter) ...
            unsigned left=0;
            for(auto index:orderLoads.strip(records,now,&left))if(cargoDelete){cargoDelete(index);++loadStripped;
                note(("ORDERLOAD removed this game's own case of the partner's order (record "+std::to_string(index)+")\n").c_str());}
            if(left!=loadLeftNoted){loadLeftNoted=left;if(left)note(("ORDERLOAD "+std::to_string(left)+" own case(s) of the partner's order are not in the world here: left alone\n").c_str());}
            // ... and the cases the partner put down are made, each once no record of its unit is left here.
            for(auto& c:orderLoads.due(records,now,deliveredUnits)){
                needOrderCaseCreate();bool ok=false;
                if(orderCaseCreate){cargoSync.expect({c.name,c.position,c.id},now);ok=orderCaseCreate(c);}
                orderLoads.tried(c.id,ok,now);if(ok)++loadMade;
                std::ostringstream o;o<<"ORDERLOAD unit "<<int(c.tag.unit)<<" of "<<std::hex<<c.tag.mission<<std::dec<<" ref "<<c.id<<(ok?" made here as order cargo":" refused by the game (tried again)")<<"\n";note(o.str().c_str());
            }
            for(auto& c:orderLoads.takeDelivered()){std::ostringstream o;o<<"ORDERLOAD unit "<<int(c.tag.unit)<<" of "<<std::hex<<c.tag.mission<<std::dec<<" not made: it is delivered here\n";note(o.str().c_str());}
            for(auto& c:orderLoads.takeGivenUp()){std::ostringstream o;o<<"ORDERLOAD unit "<<int(c.tag.unit)<<" of "<<std::hex<<c.tag.mission<<std::dec<<" not made: this game still holds that unit\n";note(o.str().c_str());}
            // This game's own cases of a mirrored order are never shared cargo.
            records.erase(std::remove_if(records.begin(),records.end(),[&](auto& r){return orderLoads.own(r);}),records.end());
        }
        for(auto& p:cargoSync.observe(records,anchor.pose.position,now)) {
            ds::CargoEvent e;e.type=1;e.item=p.hash;e.ref=p.id;e.position={p.position[0],p.position[2],p.position[1]};   // game -> adapter axes
            if(config.shareOrderLoad&&mod::orderload::handedIn(p,deliveredUnits)){
                // Handed in at a terminal, not put down: the unit's delivery is what the partner is told (orders.h).
                std::ostringstream o;o<<"ORDERLOAD unit "<<int(p.unit)<<" of "<<std::hex<<p.mission<<std::dec<<" was handed in here: its case is not sent as cargo\n";note(o.str().c_str());continue;}
            if(p.mission&&config.shareOrderLoad){
                std::ostringstream o;o<<"ORDERLOAD unit "<<int(p.unit)<<" of "<<std::hex<<p.mission<<" put down here: name 0x"<<p.hash<<" item 0x"<<p.item<<" type "<<std::dec<<int(p.type)<<std::hex<<" flags 0x"<<p.flags<<" 0x"<<p.flags2<<std::dec<<" life "<<p.life[0]<<" "<<p.life[1];
                if(auto tag=mod::orderload::tagOf(p)){auto w=mod::orderload::encode(*tag);
                    ds::CargoEvent te;te.type=mod::orderload::WireType;te.item=w.item;te.ref=w.ref;te.position=w.position;core->queueCargo(te);++loadSent;o<<" -> partner as order cargo\n";}
                else o<<" -> partner as plain cargo (not a standard order's case)\n";
                note(o.str().c_str());}
            core->queueCargo(e);++cargoSent;
            std::ostringstream o;o<<"CARGO placed item "<<p.hash<<" ref "<<p.id<<" at "<<p.position[0]<<","<<p.position[1]<<","<<p.position[2]<<" -> partner\n";note(o.str().c_str());
        }
        for(auto index:cargoSync.takeDoomed()) {
            // The partner took this item before our copy of it appeared: remove the copy now.
            if(cargoDelete){cargoDelete(index);++cargoRemoved;note(("CARGO removed a copy taken before it appeared (record "+std::to_string(index)+")\n").c_str());}
        }
        for(auto& k:cargoSync.takeKept()) {
            std::ostringstream o;o<<"CARGO not shared: item "<<k.hash<<" kind "<<unsigned(k.kind)<<(k.pickedUp?" picked up":" put down")<<"\n";note(o.str().c_str());
        }
        for(auto& tk:cargoSync.takeTaken()) {
            ds::CargoEvent e;e.type=2;e.ref=cargoSync.wireRef(tk);e.item=tk.hash;e.position={tk.position[0],tk.position[2],tk.position[1]};   // game -> adapter axes
            core->queueCargo(e);++cargoTaken;
            note(("CARGO took item "+std::to_string(tk.hash)+(tk.id?" shared "+std::to_string(tk.id):std::string(" (no shared id)"))+" -> partner\n").c_str());
        }
    }
    // --- Map markers (marker.h): the partner on the map and pings. OFF until `puppet.marker` arms it for this process.
    // --- The partner's vehicle (ride.h): opt-in (partner_vehicle, or `puppet.ride on`). `lead K` is a one-copy test: the
    // vehicle of kind K drives 8 m ahead of this porter as if a partner rode it.
    std::filesystem::path rideCommand;std::unique_ptr<mod::ride::PartnerVehicle> ride;bool rideOn=false,rideConfigDone=false;
    uint8_t rideLead=0;uint64_t ridePorter=0;bool rideHideRider=false;   // test: `rider` hides the body while its vehicle is drawn
    std::function<void(uint64_t,const mod::puppet::Transform&)> rideTeleport;   // lab test: `goto X Y Z` (game axes)
    void makeRide() {
#ifdef MOD_FAKE_NETWORK
        note("RIDE unavailable: the fake world has no vehicles\n");
#else
        try{ride=std::make_unique<mod::ride::PartnerVehicle>(mod::ride::nativeApi(*sampler),[this](const std::string& row){note(row.c_str());});}
        catch(const std::exception& e){note((std::string("RIDE unavailable: ")+e.what()+"\n").c_str());}
#ifdef _WIN32
        try{rideTeleport=mod::join::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("RIDE goto unavailable: ")+e.what()+"\n").c_str());}
#endif
#endif
    }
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
    bool sampleControls(){
        ++gameFrames;   // every game frame (the frame rate, logged each minute: FRAMES)
        if(!controlsWanted.load(std::memory_order_acquire)||!sampler)return false;
        std::unique_lock<std::mutex> g(controlsLock,std::try_to_lock);if(!g||!controlEntity)return false;
        std::array<uint8_t,ds::AnimationBoolBytes> held{};std::array<float,ds::AnimationFloats> floats{};
        if(!mod::controls::readPorter(*sampler,controlEntity,animatorVtable,controlBinding,held,floats))return false;
        controlGather.add(held,floats);if(othersControls.load(std::memory_order_relaxed))othersGather.add(held,floats);++frameSamples;return true;}
    mod::carryplace::SlotCache handSlots;uint8_t handsNoted=0;
    std::vector<mod::carryplace::Placed> partnerHands;
    // Floating carriers (carts.h): the partner's towed carts made here, and what this porter tows.
    mod::carts::Display cartDisplay;std::optional<mod::carts::Api> cartApi;bool cartTried=false;size_t cartsNoted=0,partnerCartsNoted=0;
    std::vector<mod::wheels::Joint> partnerJoints;uint16_t partnerSkeleton=0;bool wheelsReadNoted=false,wheelsWriteNoted=false;   // the partner's wheels (tickRide)   // the cases in the partner's hands, relative to his root (tickStack)
    std::deque<std::pair<uint64_t,ds::Animation>> echoControls;std::array<uint8_t,ds::AnimationBoolBytes> echoLast{};bool echoHave=false;
    std::function<void(uint64_t,const mod::puppet::Transform&)> keepOut;uint64_t keptOutNoted=0;
    mod::passenger::Rider rider;mod::passenger::Api passengerApi;bool passengerTried=false;mod::marker::KeyEdge passengerEdge;std::optional<std::array<float,3>> seatTest;std::optional<mod::passenger::Seat> heldSeat;uint64_t seatedAt=0;   // heldSeat: a `place` seat being ridden (moved every frame)uint64_t seatedAt=0;
    // A rider held at a place (the bike): the place follows the display vehicle. Every tick and every frame between.
    uint64_t heldPorter=0;
    std::array<double,3> seatTarget{};bool seatMoved=false;   // where the held rider was last put, and whether the game took it
    void movePassenger(){
        if(!heldSeat||!rider.riding()||!heldPorter||!passengerApi.move||!sampler)return;
        // Where the ridden thing is now: a cart by its carrier record, another player's vehicle by where the mod last
        // put it (the entities' own poses lag both: live), else the entity's pose.
        std::optional<mod::puppet::Transform> at;
        if(fleet)for(auto& v:fleet->vehicles())if(v.entity==rider.truck()){mod::puppet::Transform t;t.position=v.at.position;t.rotation=v.at.rotation;at=t;}
        if(!at&&!otherCarts.empty())for(auto& c:mod::carts::read(*sampler,sampler->base))if(c.entity==rider.truck()){mod::puppet::Transform t;t.position=c.position;t.rotation=c.rotation;
            for(auto& d:otherCarts)if(auto p=d.second.placed(c.id)){t.position=p->position;t.rotation=p->rotation;}   // where the mod put it last (the pose lags)
            at=t;}
        if(!at){auto p=mod::puppet::readEntityPose(*sampler,rider.truck());if(p.available)at=mod::puppet::transform(p);}
        if(at){const auto seat=mod::passenger::seatPlace(*at,*heldSeat);seatTarget=seat.position;seatMoved=passengerApi.move(heldPorter,seat);}
    }
    // rider_pose (passenger.h Pose): the game's riding controls are on this porter while he rides along.
    bool riderSeated=false;float riderType=0;mod::passenger::Height riderHeight;
    struct RideCounts { unsigned seated=0,stood=0,reseats=0,setDowns=0,setDownTries=0,lastResorts=0,keptOut=0,pushes=0,pushRefused=0; std::array<double,3> setDownAt{}; };
    RideCounts rideCount;std::array<double,3> riderHere{};uint64_t keptOutOthersAt=0,pushedAt=0;
    std::function<bool(uint64_t,const mod::puppet::Transform&)> placeVehicle;bool placeVehicleTried=false;
    void seatRider(uint64_t porter,uint8_t kind){
        if(!config.riderPose||!passengerApi.seated)return;
        auto p=mod::passenger::pose(kind);if(!p)return;
#ifndef MOD_MUTANT_RIDER_STANDS
        if(!passengerApi.seated(porter,p))return;
#endif
        riderSeated=true;riderType=p->vehicleType;++rideCount.seated;
        std::ostringstream o;o<<"PASSENGER seated: the game's riding pose (Is_Vehicle, Vehicle_Type "<<p->vehicleType<<")\n";note(o.str().c_str());
    }
    void standRider(uint64_t porter){
        if(!riderSeated)return;
        riderSeated=false;
        if(porter&&passengerApi.seated&&passengerApi.seated(porter,std::nullopt)){++rideCount.stood;note("PASSENGER stands again (Is_Vehicle cleared)\n");}
    }
    // Moving this porter: the game's player teleport with its ground placement (ground) or exactly. The fake world moves
    // its own porter.
    bool movePorter(const mod::puppet::Transform& t,bool ground){
#ifdef MOD_FAKE_NETWORK
        fakePlace(t,ground);return true;
#elif defined(_WIN32)
        if(!sampler)return false;
        auto porter=mod::join::readPorter(*sampler);if(!porter.readable)return false;
        try{
            if(ground){if(!rideTeleport)return false;rideTeleport(porter.player,t);}
            else{if(!keepOut)keepOut=mod::join::nativeTeleportExact(*sampler);keepOut(porter.player,t);}
            return true;}
        catch(const std::exception& e){note((std::string("PASSENGER move failed: ")+e.what()+"\n").c_str());return false;}
#else
        (void)t;(void)ground;return false;
#endif
    }
    // Set down beside the vehicle with a ground check (passenger.h setDownPlaces): each place with the game's ground
    // placement and read back; the first that stands on ground near the vehicle's height is kept, else the last resort
    // (beside him at the vehicle's own height, exactly).
    void setDownBeside(const std::optional<mod::puppet::Transform>& vehicle,uint8_t kind,const std::optional<mod::puppet::Transform>& here,uint64_t porterEntity){
        if(!vehicle){note("PASSENGER set-down: no place of the vehicle known\n");return;}
        const auto places=mod::passenger::setDownPlaces(*vehicle,kind,here);
        for(size_t i=0;i<places.size();++i){
            ++rideCount.setDownTries;
            if(!movePorter(places[i],true)){note("PASSENGER set-down unavailable: no teleport\n");return;}
            auto p=mod::puppet::readEntityPose(*sampler,porterEntity);
            const double z=p.available?mod::puppet::transform(p).position[2]:std::nan("");
            std::ostringstream o;o<<std::fixed<<std::setprecision(2);
            if(mod::passenger::landed(places[i],z,vehicle->position[2])){
                ++rideCount.setDowns;rideCount.setDownAt={places[i].position[0],places[i].position[1],z};
                o<<"PASSENGER set down beside the vehicle (place "<<i+1<<" of "<<places.size()<<") at "<<places[i].position[0]<<","<<places[i].position[1]<<","<<z<<" on the ground";
                if(here)o<<" (he was at "<<here->position[2]<<")";
                o<<"\n";note(o.str().c_str());return;}
            o<<"PASSENGER set-down place "<<i+1<<": no ground near the vehicle's height (read back "<<z<<", asked "<<places[i].position[2]<<")\n";note(o.str().c_str());
        }
        auto t=mod::passenger::lastResort(*vehicle,kind,here);
        if(movePorter(t,false)){++rideCount.lastResorts;rideCount.setDownAt=t.position;
            std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"PASSENGER set down beside the vehicle at its own height (no ground found) at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());}
    }
    // Kept at the seat's height (passenger.h Height): a `place` seat's rider found off it is moved there exactly and held again.
    void keepSeatHeight(const mod::puppet::Anchor& anchor,const std::optional<mod::puppet::Transform>& here,const std::optional<mod::puppet::Transform>& at,uint8_t kind,uint8_t mover,uint64_t now){
        if(!rider.riding()||!heldSeat||!here||!at){riderHeight.reset();return;}
        const auto seat=mod::passenger::seatPlace(*at,*heldSeat);
        switch(riderHeight.tick(mover==mod::passenger::Held,here->position[2],seat.position[2],now)){
            case mod::passenger::Height::Do::Reseat:{
                const auto to=mod::passenger::boardPlace(*at,kind,*heldSeat,here);
                const bool moved=movePorter(to,false);
                const bool held=moved&&passengerApi.hold&&passengerApi.hold(anchor.entity,seat);
                if(held)++rideCount.reseats;
                std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"PASSENGER back on the seat: "<<here->position[2]-seat.position[2]<<" m off its height, moved "<<(moved?"":"(failed) ")<<"and held "<<(held?"":"(refused) ")<<"at "<<seat.position[2]<<"\n";note(o.str().c_str());
                break;}
            case mod::passenger::Height::Do::GiveUp:
                note("PASSENGER kept off the seat's height after five moves back: left as he is until he gets off\n");break;
            default:break;
        }
    }
    void tickPassenger(const mod::puppet::Anchor& anchor,bool connected,uint64_t now){
        // In group play the rider is tickGroupPassenger's: this partner path, with no partner, would let him go.
        if(config.othersVehicles&&!partnerMode())return;
        heldPorter=anchor.entity;
        if(!config.passengerKey||!ride||!anchor.entity)return;
        if(!passengerTried){passengerTried=true;try{passengerApi=mod::passenger::nativeApi(*sampler);note("PASSENGER ready: the passenger key gets on and off the partner's truck or bike\n");}catch(const std::exception& e){note((std::string("PASSENGER unavailable: ")+e.what()+"\n").c_str());}}
        if(!passengerApi.attach)return;
        const auto& r=cache.remote;mod::passenger::Look l;
        l.permitted=connected&&partnerMode()&&!inEvent&&(rider.riding()||!cache.local.vehicle);
        uint64_t truck=ride->entity();
        auto seat=mod::passenger::seat(r.state.vehicle,config.riderPose);   // a truck's side (its cab with rider_pose), or behind the driver of a bike
        if(seat&&seatTest){seat->right=(*seatTest)[0];seat->forward=(*seatTest)[1];seat->up=(*seatTest)[2];}
        l.partnerInTruck=r.visible&&seat&&truck&&ride->kind()==r.state.vehicle;
        l.truck=l.partnerInTruck?truck:0;
        auto here=anchor.pose.available?std::optional<mod::puppet::Transform>(mod::puppet::transform(anchor.pose)):std::nullopt;
        std::optional<mod::puppet::Transform> at;
        if(truck){auto p=mod::puppet::readEntityPose(*sampler,truck);if(p.available)at=mod::puppet::transform(p);}
        if(here&&at){double dx=here->position[0]-at->position[0],dy=here->position[1]-at->position[1],dz=here->position[2]-at->position[2];l.distance=std::sqrt(dx*dx+dy*dy+dz*dz);}
        l.key=passengerEdge.pressed(modKey(config.passengerKey),now);
        if(l.key&&localVehicle.riding)l.key=false;   // driving: the key tows (tickTow)
        l.mover=passengerApi.state(anchor.entity);
        if(l.key&&!rider.riding()&&!(l.permitted&&l.partnerInTruck&&l.distance<=mod::passenger::Reach&&l.mover==mod::passenger::Free)){
            std::ostringstream o;o<<"PASSENGER key: not now (permitted "<<l.permitted<<", partner in a truck or on a bike "<<l.partnerInTruck<<", distance "<<l.distance<<" m, mover "<<int(l.mover)<<")\n";note(o.str().c_str());}
        switch(rider.tick(l)){
            case mod::passenger::Do::GetOn:
                if(seat&&(seat->place?(at&&passengerApi.hold(anchor.entity,mod::passenger::seatPlace(*at,*seat))):passengerApi.attach(anchor.entity,rider.truck(),*seat))){if(seat->place)heldSeat=*seat;}
                if(seat&&passengerApi.state(anchor.entity)!=mod::passenger::Free){seatedAt=now;if(at)ridden.see(*at,r.state.vehicle);riderHeight.reset();note(r.state.vehicle==ds::Truck?"PASSENGER on the partner's truck\n":"PASSENGER on the partner's bike\n");seatRider(anchor.entity,r.state.vehicle);}
                else{rider.forget();note("PASSENGER refused by the game\n");}
                break;
            case mod::passenger::Do::GetOff:{
                heldSeat.reset();passengerApi.release(anchor.entity);standRider(anchor.entity);
                // Set down beside the truck on the ground (passenger.h setDownPlaces), never at the height he hung.
                setDownBeside(ridden.vehicle(at),ridden.kind()?ridden.kind():r.state.vehicle,here,anchor.entity);ridden.clear();
                note(("PASSENGER off: "+rider.why()+"\n").c_str());break;}
            default:break;
        }
        if(rider.riding()&&seatedAt&&now-seatedAt>=2000&&here&&at){seatedAt=0;   // where he ended up, in the vehicle's own axes (and from its driver)
            double d[3]={here->position[0]-at->position[0],here->position[1]-at->position[1],here->position[2]-at->position[2]};auto dot=[&](int row){return d[0]*at->rotation[size_t(3*row)]+d[1]*at->rotation[size_t(3*row+1)]+d[2]*at->rotation[size_t(3*row+2)];};
            auto driver=mod::puppet::fromState(r.state.position,r.state.yaw);double e[3]={here->position[0]-driver.position[0],here->position[1]-driver.position[1],here->position[2]-driver.position[2]};
            auto dotE=[&](int row){return e[0]*at->rotation[size_t(3*row)]+e[1]*at->rotation[size_t(3*row+1)]+e[2]*at->rotation[size_t(3*row+2)];};
            std::ostringstream o;o<<"PASSENGER held at right "<<dot(0)<<" forward "<<dot(1)<<" up "<<dot(2)<<" of the vehicle; right "<<dotE(0)<<" forward "<<dotE(1)<<" up "<<dotE(2)<<" of its driver\n";note(o.str().c_str());}
        if(rider.riding()&&at)ridden.see(*at,ride->kind());
        if(!rider.riding()){heldSeat.reset();standRider(anchor.entity);}
        movePassenger();
        keepSeatHeight(anchor,here,at,ride->kind(),l.mover,now);
        if(!rider.riding()&&!rider.why().empty()&&rider.why()=="the game let go"){note("PASSENGER off: the game let go\n");rider.forget();ridden.clear();}
        // Not riding: kept out of the partner's truck, which has no collision of its own.
        auto keepBox=truck?mod::passenger::box(ride->kind()):std::nullopt;
        auto now_=here;if(here){auto p=mod::puppet::readEntityPose(*sampler,anchor.entity);if(p.available)now_=mod::puppet::transform(p);}   // after a set-down this tick
        if(!rider.riding()&&keepBox&&now_&&at&&connected&&!inEvent&&!cache.local.vehicle){
            if(auto out=mod::passenger::pushOut(*at,now_->position,*keepBox)){
#ifdef _WIN32
                try{auto porter=mod::join::readPorter(*sampler);
                    if(porter.readable){if(!keepOut)keepOut=mod::join::nativeTeleportExact(*sampler);mod::puppet::Transform t=*now_;t.position=*out;keepOut(porter.player,t);
                        if(now-keptOutNoted>=10000){keptOutNoted=now;note(ride->kind()==ds::Truck?"PASSENGER kept out of the partner's truck\n":"PASSENGER kept out of the partner's bike\n");}}}
                catch(const std::exception& e){if(now-keptOutNoted>=10000){keptOutNoted=now;note((std::string("PASSENGER keep-out failed: ")+e.what()+"\n").c_str());}}
#endif
            }
        }
    }
    uint64_t passengerParent=0;uint8_t passengerSeen=0xff;
    std::string passengerTest(const std::string& args,const mod::puppet::Anchor& anchor){
#ifdef _WIN32
        if(!sampler||!anchor.entity)return "PASSENGER refused: no porter\n";
        auto same=[&](uint64_t rva,std::initializer_list<uint8_t> want){std::vector<uint8_t> got(want.size());return sampler->read(sampler->base+rva,got.data(),got.size())&&std::equal(want.begin(),want.end(),got.begin());};
        if(!same(0x26bcfa0,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x20})||!same(0x2696c50,{0xc5,0xfa,0x11,0x89,0x30,0x07,0x00,0x00})
           ||!same(0x190aa00,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9})||!same(0x190ad20,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19})
           ||!same(0x191c790,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09}))return "PASSENGER refused: the functions differ\n";
        uint64_t mover=0,vtable=0;
        if(!sampler->read(anchor.entity+0xb0,&mover,8)||!mover||!sampler->read(mover,&vtable,8)||vtable!=sampler->base+0x3d6f018)return "PASSENGER refused: no player mover\n";
        uint8_t state=0;sampler->read(mover+0x720,&state,1);
        auto parent=reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t)>(sampler->base+0x235e990);
        if(args=="off"){
            reinterpret_cast<void(*)(uint64_t,float)>(sampler->base+0x2696c50)(mover,0.0f);
            if(passengerParent){parent(anchor.entity,0,0);passengerParent=0;}
            return "PASSENGER released (state was "+std::to_string(state)+")\n";
        }
        char helper[64]{};char extra[16]{};int n=std::sscanf(args.c_str(),"on %63s %15s",helper,extra);
        uint64_t vehicle=ride?ride->entity():0;
        if(n<1||!vehicle)return "PASSENGER refused: say on HELPER, with the mod's vehicle made (lead 2, park)\n";
        alignas(16) uint8_t name[32]{};alignas(16) uint64_t slot[4]{vehicle+0x20,0,0,0};
        alignas(16) float local[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        uint32_t joint=0;sampler->read(anchor.entity+0x934,&joint,4);
        if(n>=2&&std::string(extra)=="parent"){parent(anchor.entity,vehicle,0);passengerParent=vehicle;}
        reinterpret_cast<void(*)(void*,const char*)>(sampler->base+0x190aa00)(name,helper);
        reinterpret_cast<void(*)(void*)>(sampler->base+0x191c790)(slot);
        reinterpret_cast<void(*)(uint64_t,uint32_t,void*,void*,float*,float)>(sampler->base+0x26bcfa0)(mover,joint,slot,name,local,0.0f);
        reinterpret_cast<void(*)(void*)>(sampler->base+0x190ad20)(name);
        uint8_t after=0;sampler->read(mover+0x720,&after,1);passengerSeen=0xff;
        std::ostringstream o;o<<"PASSENGER on "<<helper<<(passengerParent?" (parented)":"")<<" joint "<<joint<<": state "<<int(state)<<" -> "<<int(after)<<"\n";return o.str();
#else
        (void)args;(void)anchor;return "PASSENGER needs the game\n";
#endif
    }
    void watchPassenger(const mod::puppet::Anchor& anchor){
        uint64_t mover=0;uint8_t state=0;
        if(!sampler||!anchor.entity||!sampler->read(anchor.entity+0xb0,&mover,8)||!mover||!sampler->read(mover+0x720,&state,1))return;
        if(state!=passengerSeen&&passengerSeen!=0xfe){
            if(passengerSeen!=0xff||state)note(("PASSENGER mover state "+std::to_string(state)+"\n").c_str());
            passengerSeen=state;}
    }
    // `goto`: where it asked to be, watched for a while after (join.h liftedOff).
    mod::puppet::Transform gotoAsked{};uint64_t gotoUntil=0;std::function<void(uint64_t,const mod::puppet::Transform&)> gotoExact;
    void watchGoto(uint64_t now){
        if(!gotoUntil)return;
        if(now>=gotoUntil||inEvent){gotoUntil=0;return;}
        auto porter=mod::join::readPorter(*sampler);if(!porter.readable)return;
        if(!mod::join::liftedOff(gotoAsked.position,porter.position))return;
        gotoUntil=0;
        std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);o<<"RIDE goto: lifted "<<porter.position[2]-gotoAsked.position[2]<<" m above the asked height";
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        try{if(!gotoExact)gotoExact=mod::join::nativeTeleportExact(*sampler);gotoExact(porter.player,gotoAsked);o<<"; put at the asked height\n";}
        catch(const std::exception& e){o<<"; left there ("<<e.what()<<")\n";}
#else
        o<<"; left there (no game)\n";
#endif
        note(o.str().c_str());
    }
    void tickRide(const mod::puppet::Anchor& anchor,uint64_t now) {
        watchPassenger(anchor);watchGoto(now);
        auto stamp=" "+mod::runStamp()+"\n";
        if(config.partnerVehicle&&!rideConfigDone){rideConfigDone=true;if(!ride)makeRide();rideOn=ride!=nullptr;if(rideOn)note("RIDE partner vehicle on (config)\n");}
        if(commandWaiting(rideCommand)) {
            auto text=takeCommand(rideCommand,"ride");
            if(text=="on"+stamp){if(!ride)makeRide();rideOn=ride!=nullptr;rideLead=0;}
            else if(text=="off"+stamp){rideOn=false;rideLead=0;}
            else if(text=="park"+stamp){rideLead=0xff;}   // test: the lead vehicle stops where it is
            else if(text=="rider"+stamp){rideHideRider=!rideHideRider;}
            else if(float r=0,f=0,u=0;text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0&&std::sscanf(text.c_str(),"seat %f %f %f",&r,&f,&u)==3){
                seatTest=std::array<float,3>{r,f,u};note("RIDE seat offset set for the next ride along\n");}   // lab: where the rider is held, from the helper
            else if(text=="notice"+stamp){noticeTest=true;}           // test: one line in the game's info log
            else if(text=="continue"+stamp){continueAgain=true;}      // test: load the last save again (from the title screen)
            else if(text=="tag on"+stamp){tagTest=true;}              // test: a name over the partner body
            else if(text=="tag off"+stamp){tagTest=false;}
            else if(text=="tag all"+stamp){tagLimit=0;note("TAG test: a label for every shown body (no limit)\n");}   // lab: not run live
            else if(text=="tag near"+stamp){tagLimit=mod::nametag::LabelsAtOnce;note("TAG test: labels for the partner and the nearest others only\n");}
            else if(unsigned v=0;text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0&&std::sscanf(text.c_str(),"voice %u",&v)==1){voiceTest=int(v);}   // lab: one sentence container on the partner body
            else if(text=="pulse"+stamp){pulseTest=true;}             // lab: the scanner pulse variables at the partner body
            else if(text=="vitals"+stamp){vitalsTest=true;}           // lab: this porter's scan counter and status pairs, logged once
            else if(text=="stack off"+stamp){stackTest=-2;}            // test: no cases drawn
            else if(text=="stack auto"+stamp){stackTest=-1;}           // the partner's summary (the default)
            else if(text.rfind("stack ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test: `stack N` draws N plain cases on the body whatever the partner carries; `stack at ox oy oz ux uy uz`
                // moves them and sets the stacking direction (anchor axes right, forward, up; metres).
                mod::stack::Layout l;int n=0;
                if(std::sscanf(text.c_str()+6,"at %lf %lf %lf %lf %lf %lf",&l.offset[0],&l.offset[1],&l.offset[2],&l.up[0],&l.up[1],&l.up[2])==6){
                    auto now=stackLayout.value_or(mod::stack::Layout{});now.offset=l.offset;now.up=l.up;stackLayout=now;if(stacks)stacks->layout=now;}
                else if(unsigned cols=0;std::sscanf(text.c_str()+6,"across %lf %lf %lf %u",&l.across[0],&l.across[1],&l.across[2],&cols)==4&&cols>=1&&cols<=4){
                    auto now=stackLayout.value_or(mod::stack::Layout{});now.across=l.across;now.columns=cols;stackLayout=now;if(stacks)stacks->layout=now;}
                else if(std::sscanf(text.c_str()+6,"%d",&n)==1&&n>=0&&n<=int(mod::stack::Stack::MaxCases))stackTest=n;
                else {note("RIDE stack refused\n");return;}}
            else if(text.rfind("place ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test: put this porter exactly at X Y Z (game axes) facing HEADING degrees (0 = +x, 90 = +y), no ground placement.
#ifdef _WIN32
                double x=0,y=0,z=0,h=0;auto porter=mod::join::readPorter(*sampler);
                try{
                    if(std::sscanf(text.c_str()+6,"%lf %lf %lf %lf",&x,&y,&z,&h)==4&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&std::isfinite(h)&&porter.readable&&!inEvent){
                        auto exact=mod::join::nativeTeleportExact(*sampler);double r=h*3.14159265358979323846/180.0;float c=float(std::cos(r)),sn=float(std::sin(r));
                        mod::puppet::Transform t;t.position={x,y,z};t.rotation={sn,-c,0, c,sn,0, 0,0,1};   // rows: right, forward, up
                        exact(porter.player,t);note("RIDE place done\n");}
                    else note("RIDE place refused\n");
                }catch(const std::exception& e){note((std::string("RIDE place unavailable: ")+e.what()+"\n").c_str());}
#endif
                return;}
            else if(text.rfind("goto ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test: move this porter with the game's own player teleport (join.h), once, in normal gameplay. The
                // teleport is checked here when nothing made it yet (it came only with `on` or the passenger key before;
                // live gn164: the debug menu's goto without `on` did nothing).
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                if(!rideTeleport){try{rideTeleport=mod::join::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("RIDE goto unavailable: ")+e.what()+"\n").c_str());}}
#endif
                double x=0,y=0,z=0;auto porter=mod::join::readPorter(*sampler);
                if(rideTeleport&&std::sscanf(text.c_str()+5,"%lf %lf %lf",&x,&y,&z)==3&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)
                   &&porter.readable&&!inEvent){mod::puppet::Transform t;t.position={x,y,z};t.rotation=porter.rotation;rideTeleport(porter.player,t);
                    gotoAsked=t;gotoUntil=now+mod::join::GotoWatchMs;note("RIDE goto done\n");}
                else note("RIDE goto refused\n");
                return;}
            else if(text.rfind("passenger ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test (research-passenger): "passenger on HELPER [parent]" holds this porter at HELPER of the mod's
                // vehicle with the game's own follow-a-helper mode of the player mover (0x26bcfa0); "passenger off"
                // releases him (0x2696c50). The mover's state (+0x720: 0 off, 1 blending in, 2 attached) is logged.
                std::string rest=text.substr(10,text.size()-10-stamp.size());note(passengerTest(rest,anchor).c_str());
                return;}
            else if(auto k=mod::puppet::parseCargoCommand(text,mod::runStamp(),"lead");k&&*k<=3){if(!ride)makeRide();rideOn=ride!=nullptr;rideLead=uint8_t(*k);}
            else {note("RIDE ignored command for another process\n");return;}
            note(("RIDE command "+text.substr(0,text.find(' '))+(rideLead?" "+std::to_string(rideLead):std::string())+"\n").c_str());
        }
        if(!ride)return;
        if(anchor.entity!=ridePorter){if(ridePorter)ride->forget("world changed");ridePorter=anchor.entity;rider.forget();}
        if(!rideOn){ride->tick(now,false,0,nullptr);return;}
        if(rideLead==0xff){ride->tick(now,true,0,nullptr);return;}
        if(rideLead){
            bool ok=anchor.entity&&anchor.pose.available&&anchor.pose.coherent&&!inEvent;
            if(!ok){ride->tick(now,true,0,nullptr);return;}
            auto t=mod::puppet::transform(anchor.pose);
            // Forward is the rotation's second row (game axes, z up).
            for(int i=0;i<3;++i)t.position[i]+=8*double(t.rotation[3+i]);
            ride->tick(now,true,rideLead,&t);return;
        }
        bool connected=core&&core->connected();
        const auto& r=cache.remote;
        tickPassenger(anchor,connected,now);
        if(!connected||inEvent){ride->tick(now,false,0,nullptr);return;}
        if(!r.visible||!r.state.vehicle){ride->tick(now,true,0,nullptr);return;}
        auto t=mod::ride::vehicleTransform(r.state.position,r.state.vehicleOffset,r.state.vehicleAngles);
        ride->tick(now,true,r.state.vehicle,&t,{r.state.vehicleVariant,r.state.vehicleLook});
#ifdef _WIN32
        // His wheels, as his game posed them (wheels.h): only on the vehicle of his kind.
        if(ride->entity()&&ride->kind()==r.state.vehicle&&!partnerJoints.empty()){
            bool done=mod::wheels::write(*sampler,ride->entity(),partnerSkeleton,partnerJoints);
            if(!wheelsWriteNoted){wheelsWriteNoted=true;note(done?"WHEELS the partner's wheels turn on his vehicle\n":"WHEELS refused: the partner's vehicle has another model or no pose\n");}}
#endif
    }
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
    static std::vector<mod::stack::Item> backpackItems(const std::optional<mod::carry::Summary>& s){
        std::vector<mod::stack::Item> out;if(s)for(auto& e:*s)if(e.slot==1)for(unsigned i=0;i<e.count;++i)out.push_back({e.hash,e.variant});   // 1: BackPack
        return out;}
    void tickStack(uint64_t body,const mod::puppet::Anchor& anchor) {
        bool on=(config.carryVisual&&stackTest!=-2)||stackTest>=0;
        bool forOthers=config.othersCarry&&others&&otherBodies&&gears;
        // Off: the partner's stack keeps itself (and its count of refusals) with no cases, as the single stack did;
        // any other player's goes.
        if(!on&&!forOthers){if(stacks)stacks->tick({mod::stack::Load{}});return;}
#ifndef MOD_FAKE_NETWORK
        if(!stacks&&!stackTried){
            auto* sp=&*sampler;if(!stackJob.ready([sp]{return mod::stack::nativeApi(*sp);}))return;   // checked beside the game
            stackTried=true;
            try{auto api=stackJob.job.get();
                // Slow native calls are logged (a case's first mesh can stall a tick while the game sets it up).
                auto slow=[this](const char* what,uint64_t us){if(us>=10000)note((std::string("STACK slow ")+what+" "+std::to_string(us/1000)+" ms\n").c_str());};
                api.caseFor=[f=api.caseFor,slow](uint32_t item,bool variant){auto t=mod::nowUs();auto r=f(item,variant);slow("case lookup",mod::nowUs()-t);return r;};
                api.create=[f=api.create,slow](const mod::stack::Case& c,const mod::puppet::Transform& at){auto t=mod::nowUs();auto r=f(c,at);slow("mesh create",mod::nowUs()-t);return r;};
                stacks=std::make_unique<mod::stack::Stacks>(std::move(api),[this](const std::string& row){note(row.c_str());});
                if(stackLayout)stacks->layout=*stackLayout;}
            catch(const std::exception& e){note((std::string("STACK unavailable: ")+e.what()+"\n").c_str());}}
#else
        // The fake world's case meshes: a table of what the mod made and where it last put each.
        if(!stacks){mod::stack::Api api;
            api.caseFor=[](uint32_t item,bool)->std::optional<mod::stack::Case>{mod::stack::Case c;c.model=0x1000+item;return c;};
            api.create=[this](const mod::stack::Case& c,const mod::puppet::Transform& at)->uint64_t{fakeCases[fakeCaseNext+=0x40]={uint32_t(c.model-0x1000),at.position};return fakeCaseNext;};
            api.place=[this](uint64_t m,const mod::puppet::Transform& at){auto it=fakeCases.find(m);if(it==fakeCases.end())return false;it->second.at=at.position;return true;};
            api.release=[this](uint64_t m){fakeCases.erase(m);};
            stacks=std::make_unique<mod::stack::Stacks>(std::move(api),[this](const std::string& row){note(row.c_str());});}
#endif
        if(!stacks)return;
#ifndef MOD_MUTANT_PHOTO_HIDES
        if(photoGuard.paused())return;
#endif
        if(anchor.entity!=stackPorter){if(stackPorter)stacks->forget("world changed");stackPorter=anchor.entity;}
        std::vector<mod::stack::Load> loads;
        // The partner's (key 0), listed first: not permitted means his cases go.
        {mod::stack::Load partner;if(on)partnerLoad(body,partner);loads.push_back(std::move(partner));}
        // The other players': the nearest few carriers, each on the copy of the backpack that player's body wears.
        if(forOthers){
            auto viewer=others->here();
            for(auto& c:mod::others::carriers(othersShown,*otherBodies,[this](uint64_t id){return gears->copyAt(id,"HLP_Backpack");},!inEvent,viewer?&*viewer:nullptr,config.othersCarry,othersNearest)){
                // As the partner's: a hidden body or an unreadable backpack copy has no cases this tick (its stack stays).
                mod::stack::Load l;l.key=c.key;
                uint64_t flags=0;bool shown=sampler->read(c.body+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
                auto pose=packPose(c.pack,c.body);
                if(shown&&pose.available&&pose.coherent){l.permitted=true;l.anchor=mod::puppet::transform(pose);l.items=std::move(c.items);l.placed=std::move(c.placed);}
                loads.push_back(std::move(l));
            }
        }
        stacks->tick(loads);
    }
    // What the partner's body carries now (the partner path as it was; `load` stays not permitted when nothing is to show).
    void partnerLoad(uint64_t body,mod::stack::Load& load) {
        auto wanted=stackTest>=0?std::vector<mod::stack::Item>(size_t(stackTest)):backpackItems(carrySink.shown);
        if(!(core&&core->connected())){placeShown.reset();placeRx.reset();cartPlaceShown.reset();cartPlaceRx.reset();}
        uint64_t flags=0;bool shown=body&&sampler->read(body+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
        bool permitted=shown&&!inEvent&&(stackTest>=0||(partnerMode()&&core&&core->connected()));
        // On the copy of the backpack the body wears when there is one (it moves with the body's back), else the body.
        uint64_t on_=gears?gears->copyAt(0,"HLP_Backpack"):0;
        auto pose=on_?packPose(on_,body):mod::puppet::readEntityPose(*sampler,body);
        if(!permitted||!(pose.available&&pose.coherent))return;
        auto t=mod::puppet::transform(pose);load.permitted=true;load.anchor=t;
        // With the partner's measured places and a backpack copy to hang them on: every case exactly there. The cases in
        // his hands follow (relative to his root, as his mirrored arms hold them), after the others so the stack stays.
        bool cartCases=config.partnerCart&&cartPlaceShown&&!cartPlaceShown->empty()&&cartDisplay.idAt(0);
        if(stackTest<0&&(placeShown||!partnerHands.empty()||cartCases)&&on_){
            std::vector<mod::stack::Item> items;std::vector<mod::puppet::Transform> places;
            if(placeShown)for(auto& c:*placeShown){items.push_back({c.item,c.variant});places.push_back(c.rel);}
            auto root=mod::puppet::readEntityPose(*sampler,body);
            if(root.available&&root.coherent)for(auto& h:partnerHands){
                auto world=mod::carryplace::compose(mod::puppet::transform(root),h.rel);
                items.push_back({h.item,h.variant});places.push_back(mod::carryplace::relative(t,world));}
            // The cases on his cart, on the cart drawn here for it (carts.h), as many as the stack still draws.
            if(cartCases)for(auto& c:mod::carts::read(*sampler,sampler->base))if(c.id==cartDisplay.idAt(0)){
                mod::puppet::Transform cart;cart.position=c.position;cart.rotation=c.rotation;
                for(auto& p:*cartPlaceShown){if(items.size()>=mod::stack::Stack::MaxPlaced)break;
                    items.push_back({p.item,p.variant});places.push_back(mod::carryplace::relative(t,mod::carryplace::compose(cart,p.rel)));}
                break;}
            load.items=std::move(items);load.placed=std::move(places);return;
        }
        load.items=std::move(wanted);
    }
    // --- Likes for the partner (likes.h): opt-in partner_likes. L sends one like (at most one per 1.5 s); a like that
    // arrives is given to this porter the game's way (at most one a second, ten a minute).
    std::vector<ds::CargoEvent> likeIn;mod::likes::Sender likeTx;mod::likes::Receiver likeRx;mod::marker::KeyEdge likeEdge;
    std::optional<mod::likes::Api> likesApi;bool likesTried=false;Background<mod::likes::Api> likesJob;uint64_t likesSent=0,likesGiven=0;
    void tickLikes(uint64_t now) {
        if(!config.partnerLikes||!core){likeIn.clear();return;}
#ifndef MOD_FAKE_NETWORK
        if(!likesTried){
            auto* sp=&*sampler;if(!likesJob.ready([sp]{return mod::likes::nativeApi(*sp);})){likeIn.clear();return;}
            likesTried=true;
            try{likesApi=likesJob.job.get();note("LIKE on (config), key L\n");}
            catch(const std::exception& e){note((std::string("LIKE unavailable: ")+e.what()+"\n").c_str());}}
#endif
        bool coop=partnerMode()&&core->connected()&&!inEvent;
        if(likeEdge.pressed(coop&&modKey(0x4c),now))
            if(auto e=likeTx.press(now,coop)){core->queueCargo(*e);++likesSent;note("LIKE sent to the partner\n");}
        for(auto& e:likeIn){
            auto n=mod::likes::decode(e);if(!n){note("LIKE refused: malformed\n");continue;}
            if(!coop||!likesApi){note("LIKE dropped: not in play\n");continue;}
            if(!likeRx.accept(now)){note("LIKE dropped: too many\n");continue;}
            if(likesApi->give(*n)){++likesGiven;note("LIKE received from the partner\n");if(notices)notices->event(mod::notice::Kind::Liked,partnerName,now);}
            else note("LIKE dropped: no likes state\n");
        }
        likeIn.clear();
    }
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
    std::optional<mod::grouppings::Aim> aimNow(const std::array<double,3>& porter,std::string& why){
        mod::hudmarkers::Camera c;
#ifndef MOD_FAKE_NETWORK
        if(!mod::hudmarkers::camera(c)){why="no camera read (HUD markers not on, or its camera call not found)";return std::nullopt;}
#else
        if(!fakeCamera){why="no camera read";return std::nullopt;}
        c=*fakeCamera;
#endif
        auto a=mod::grouppings::aim(c.at,c.rot,porter);
        if(!a){std::ostringstream o;o<<"the camera at "<<c.at[0]<<","<<c.at[1]<<","<<c.at[2]<<" does not look at the porter";why=o.str();}
        return a;
    }
    bool groupLikesReady(){
#ifndef MOD_FAKE_NETWORK
        if(!likesTried){
            auto* sp=&*sampler;if(!likesJob.ready([sp]{return mod::likes::nativeApi(*sp);}))return false;
            likesTried=true;
            try{likesApi=likesJob.job.get();note("LIKE on (group play), key L\n");}
            catch(const std::exception& e){note((std::string("LIKE unavailable: ")+e.what()+"\n").c_str());}}
#else
        if(!likesApi){mod::likes::Api a;a.give=[](uint32_t n){return n==1;};likesApi=a;}   // the fake world: a like is counted
#endif
        return likesApi.has_value();
    }
    void tickGroupPings(uint64_t now){
        if(!config.groupPings||!crowd)return;
        auto& client=crowd->client();
        if(!groupPingsNoted){groupPingsNoted=true;groupSerials=mod::grouppings::Serials(uint32_t(nonce()));
            note("PINGS on (group play): B pings where this porter stands, B held (0.5 s) where the player looks, L likes the nearest player within 25 m\n");}
        const bool play=cache.available&&!cache.gated&&!inEvent;
        // The game's likes are found in the background as soon as this porter is in play, not when the first like
        // arrives: that like would be dropped while the search runs, and with no other like nothing collected the result.
        const bool likesReady=play&&groupLikesReady();
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes (y up)
        auto game=[](const std::array<double,3>& a){return std::array<double,3>{a[0],a[2],a[1]};};   // -> game axes (z up)
        auto named=[](const ds::broadcast::SignalNews& n){return n.name.empty()?"player "+std::to_string(n.source):n.name;};
        for(auto& n:takeGroupSignals(SignalQueue::Pings)){
            const std::string name=named(n);
            if(n.kind==ds::broadcast::SignalKind::Ping){
                if(!groupPings.take(n.source,n.serial,game(n.place),now))continue;
                ++groupPingsShown;double d=-1;
                if(here){d=0;for(int i=0;i<3;++i)d+=(n.place[i]-(*here)[i])*(n.place[i]-(*here)[i]);d=std::sqrt(d);}
                std::ostringstream o;o<<"PING from "<<name<<" at "<<n.place[0]<<","<<n.place[1]<<","<<n.place[2]<<" ("<<long(std::lround(d))<<" m)\n";note(o.str().c_str());
                pingLines.emplace_back(mod::grouppings::pingLine(name,d),playerColour(n.source),mod::nametag::fromUtf8(name).size());
                continue;}
            if(!play){note(("LIKE from "+name+" dropped: not in play\n").c_str());continue;}
            if(!likesReady){note(("LIKE from "+name+(likesTried?" dropped: likes unavailable\n":" dropped: likes not found yet\n")).c_str());continue;}
            if(!groupLikeGate.accept(n.source,n.serial,now)){note(("LIKE from "+name+" dropped: too many\n").c_str());continue;}
            if(likesApi->give(1)){++groupLikesGiven;note(("LIKE received from "+name+"\n").c_str());if(notices)notices->event(mod::notice::Kind::Liked,name,now);}
            else note(("LIKE from "+name+" dropped: no likes state\n").c_str());
        }
        const bool keys=play&&here.has_value();
#ifndef MOD_MUTANT_PINGS_GROUP
        // B: a tap pings where this porter stands, a hold (0.5 s) where the player looks (grouppings.h PingPress, aim).
        const auto press=groupPingPress.tick(keys&&keyFree(mod::grouppings::PingKey)&&modKey(mod::grouppings::PingKey),now);
        mod::hudmarkers::wantCamera(groupPingPress.holding()||muleWantCamera);   // the HUD's job reads its camera while the key is held (or MULEs are followed)
        if(press!=mod::grouppings::PingPress::Kind::None){
            std::array<double,3> place=*here;std::string how;bool aimed=false;   // the core's State axes (y up)
            if(press==mod::grouppings::PingPress::Kind::Aimed){
                std::string why;
                if(auto a=aimNow(game(*here),why)){place=game(a->at);aimed=true;   // game -> State axes (the same swap)
                    std::ostringstream o;o<<" (aimed: camera row "<<a->axis<<", "<<long(std::lround(a->metres))<<" m from the porter"<<(a->clamped?", at the limit":"")<<")";how=o.str();}
                else how=" (aimed, but "+why+": where the porter stands)";}
            const uint32_t serial=groupSerials.next();
            if(client.signal(ds::broadcast::SignalKind::Ping,serial,0,place,now)){
                ++groupPingsSent;if(aimed)++groupPingsAimed;
                groupPings.take(config.playerId,serial,game(place),now);   // on his own HUD too
                std::ostringstream o;o<<"PING sent at "<<place[0]<<","<<place[1]<<","<<place[2]<<how<<"\n";note(o.str().c_str());}
            else note(client.online()?"PING not sent: at most one every 500 ms and 20 a minute\n":"PING not sent: offline\n");
        }
#endif
        if(groupLikeEdge.pressed(keys&&keyFree(mod::grouppings::LikeKey)&&modKey(mod::grouppings::LikeKey),now)){
            std::vector<mod::grouppings::Candidate> candidates;
            for(auto& s:othersShown)candidates.push_back({s.id,s.render.state.position,s.visible});
            auto target=mod::grouppings::likeTarget(*here,candidates);
            if(!target){note("LIKE not sent: nobody within 25 m\n");pingLines.emplace_back(u"Nobody is near enough to like.");}
            else if(!groupLikeTx.press(now,true))note("LIKE not sent: at most one every 1.5 s\n");
            else{std::string name;for(auto& s:othersShown)if(s.id==*target)name=s.name;
                if(client.signal(ds::broadcast::SignalKind::Like,groupSerials.next(),*target,*here,now)){++groupLikesSent;note(("LIKE sent to "+(name.empty()?"player "+std::to_string(*target):name)+"\n").c_str());}
                else note(client.online()?"LIKE not sent: at most one signal every 500 ms and 20 a minute\n":"LIKE not sent: offline\n");}
        }
    }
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
    static mod::hudmarkers::Board& helpBoard(){static mod::hudmarkers::Board b;return b;}   // read by the HUD's job for as long as the game runs
#ifdef MOD_FAKE_NETWORK
    bool fakeVitalsSet=false,fakeCall=false;   // mod_test_set_vitals / mod_test_set_call: the porter's state for presence
    std::optional<std::array<double,3>> fakeCarryAt;   // group_carry: where the fake world's porter is held (game axes)
#endif
    // This porter's blood and stamina into the presence the crowd publishes (read twice a second, on the game thread).
    void groupGaugesInto(ds::State& state,uint64_t now){
        if(!config.groupSignals||!crowd||!sampler)return;
        if(now>=groupGaugesAt){groupGaugesAt=now+500;
            auto anchor=anchorNow();mod::signals::Raw raw;
#ifndef MOD_FAKE_NETWORK
            raw=mod::groupsignals::readGauges(*sampler,anchor.entity?mod::testmode::statusComponent(*sampler,sampler->base,anchor.entity):0);
#else
            raw=mod::groupsignals::readGauges(*sampler,anchor.entity&&fake?fake->base+0xf800:0);   // the fake world's status block (mod_test_set_gauges)
#endif
            if(anchor.entity){
                auto u=mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Unbalance_Rate",unbalanceVar);raw.unsteady=u&&*u>=mod::signals::UnsteadyFrom;
                auto v=mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Is_Loading_Over",overVar);uint32_t bits=0;if(v)std::memcpy(&bits,&*v,4);raw.overloaded=(bits&0xff)!=0;}
            auto g=groupGaugeTx.tick(now,raw);
            if(g!=groupGauges){groupGauges=g;
                note(("SIGNALS gauges published: health byte "+std::to_string(g.first)+" stamina byte "+std::to_string(g.second)+"\n").c_str());}}
        state.health=groupGauges.first;state.stamina=groupGauges.second;
    }
    bool groupVoiceReady(){
#ifndef MOD_FAKE_NETWORK
        if(!voiceTried){auto* sp=&*sampler;if(!voiceJob.ready([sp]{return mod::signals::nativeVoiceApi(*sp);}))return false;voiceTried=true;
            try{voiceApi=voiceJob.job.get();note("SHOUT voice on (group play)\n");}catch(const std::exception& e){note((std::string("SHOUT voice unavailable: ")+e.what()+"\n").c_str());}}
#else
        if(!voiceApi){mod::signals::VoiceApi a;a.play=[](uint64_t body,unsigned index){return body!=0&&index<mod::signals::VoiceContainers;};voiceApi=a;}   // the fake world: asked, counted
#endif
        return voiceApi.has_value();
    }
    void tickGroupSignals(uint64_t now){
        if(!config.groupSignals||!crowd)return;
        if(!groupSignalsNoted){groupSignalsNoted=true;
            note(config.groupShout?"SIGNALS on (group play): the players near who are down, caught or calling out, their gauges on the tags, their calls voiced\n"
                                  :"SIGNALS on (group play): the players near who are down, caught or calling out, their gauges on the tags\n");}
        const bool play=cache.available&&!cache.gated&&!inEvent;
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes
        std::vector<mod::groupsignals::Seen> seen;seen.reserve(othersShown.size());
        for(auto& o:othersShown){mod::groupsignals::Seen v;v.id=o.id;v.name=o.name.empty()?"player "+std::to_string(o.id):o.name;
            const auto& st=o.render.state;v.flags=st.flags;v.shown=o.visible&&!(st.flags&ds::PrivateRoom);v.at={st.position[0],st.position[2],st.position[1]};   // game axes
            if(here){double d=0;for(int i=0;i<3;++i)d+=(st.position[i]-(*here)[i])*(st.position[i]-(*here)[i]);v.metres=std::sqrt(d);}
            seen.push_back(std::move(v));}
        // The players near who are down or caught: a HUD marker on each while it lasts (tickHudMarkers draws the set).
#ifndef MOD_MUTANT_SIGNALS_GROUP
        {auto marks=mod::groupsignals::helpMarks(config.playerId,seen);
         if(marks.size()!=helpMarksNoted){helpMarksNoted=marks.size();note(("SIGNALS help markers: "+std::to_string(marks.size())+"\n").c_str());}
         helpBoard().publish(marks);}
#endif
#ifndef MOD_MUTANT_SIGNALS_GROUP
        auto step=groupWatch.tick(now,config.playerId,seen);
#else
        mod::groupsignals::Step step;   // the mutant: the others' flags are never looked at
#endif
        for(auto& l:step.lines){++groupSignalsTold;
            {std::string text;for(auto ch:mod::notice::text(l.kind,l.name))text+=ch>=0x20&&ch<0x7f?char(ch):'?';note(("SIGNALS from "+std::to_string(l.id)+": "+text+"\n").c_str());}
            groupSignalLines.push_back(l);}
        if(groupSignalLines.size()>16)groupSignalLines.erase(groupSignalLines.begin(),groupSignalLines.end()-16);   // no info log yet: the newest
        if(!config.groupShout)return;
        if(play)groupVoiceReady();   // look for the voice as soon as the porter is in play, not at the first call (that one was lost; the live signals smoke checks it)
        for(auto id:step.voices){
            uint64_t body=otherBodies?otherBodies->entity(id):0;
            if(!play||!body){note(("SHOUT of "+std::to_string(id)+" not voiced: "+(play?"no body":"not in play")+"\n").c_str());continue;}
            if(!groupVoiceReady()){note(("SHOUT of "+std::to_string(id)+(voiceTried?" not voiced: voice unavailable\n":" not voiced: voice not found yet\n")).c_str());continue;}
            bool ok=voiceApi->play(body,config.partnerShoutVoice);
            note(((ok?"SHOUT voiced on the body of ":"SHOUT refused (not the body class) on the body of ")+std::to_string(id)+", container "+std::to_string(config.partnerShoutVoice)+"\n").c_str());
            if(ok){++groupVoices;groupVoiced.push_back(id);if(groupVoiced.size()>32)groupVoiced.pop_front();}
        }
    }
    // Every signal arrives in one queue (core broadcast_client.h): pings and likes for tickGroupPings, blood for a downed
    // or caught player for tickGroupRescue, a carry's messages for tickGroupCarry, quick chat for tickQuickChat, a start
    // together of a route challenge (RaceGo) for tickRoute. Each tick takes its own kinds; a kind whose setting is off is
    // dropped. Each list is kept to the client's own bound, since a reader may return early and leave its list unread.
    enum class SignalQueue{Pings,Rescue,Carry,QuickChat,Route,Jobs};
    std::vector<ds::broadcast::SignalNews> pingSignalsIn,rescueSignalsIn,carrySignalsIn,quickChatSignalsIn,routeSignalsIn,jobSignalsIn;
    std::vector<ds::broadcast::SignalNews> takeGroupSignals(SignalQueue which){
        if(crowd)for(auto& n:crowd->client().takeSignals()){
            using K=ds::broadcast::SignalKind;
            auto keep=[&](std::vector<ds::broadcast::SignalNews>& to){if(to.size()<ds::broadcast::SignalNewsMax)to.push_back(std::move(n));};
            if(n.kind==K::BloodGive||n.kind==K::BloodGiven||n.kind==K::PullFree||n.kind==K::PullHelped||n.kind==K::PullOrBlood){if(config.groupRescue||config.groupPullFree)keep(rescueSignalsIn);}
            else if(mod::carryplayer::isCarryKind(uint8_t(n.kind))){if(config.groupCarry)keep(carrySignalsIn);}
            else if(n.kind==K::QuickChat){if(config.quickChat)keep(quickChatSignalsIn);}
            else if(n.kind==K::RaceGo){if(config.jobs&&jobSignalsIn.size()<ds::broadcast::SignalNewsMax)jobSignalsIn.push_back(n);if(config.routeTogether)keep(routeSignalsIn);}   // a start together: a challenge's or a job's (by its serial)
            else if(ds::broadcast::jobKind(n.kind)||ds::broadcast::hostileKind(n.kind)){if(config.jobs)keep(jobSignalsIn);}   // hostile mode's shoves go to the job's glue
            else if((n.kind==K::Ping||n.kind==K::Like)&&config.groupPings)keep(pingSignalsIn);}
        auto& in=which==SignalQueue::Rescue?rescueSignalsIn:which==SignalQueue::Carry?carrySignalsIn:which==SignalQueue::QuickChat?quickChatSignalsIn:which==SignalQueue::Route?routeSignalsIn:which==SignalQueue::Jobs?jobSignalsIn:pingSignalsIn;
        auto out=std::move(in);in.clear();return out;}
    // --- Blood for a downed or caught player in group play (rescue.h): opt-in group_rescue, over the relay's broadcast
    // mode (SIGNAL kinds BloodGive and BloodGiven). N next to a player whose presence says down or caught offers him a
    // quarter of this porter's blood; his game gives it with the game's blood setter only while its porter is down or
    // caught (its own reading), one transfusion in 10 s, and answers; the answer costs this porter the same share. Both
    // info logs name the other player.
    std::optional<mod::rescue::Api> rescueApi;bool rescueTried=false,rescueNoted=false;Background<mod::rescue::Api> rescueJob;
    mod::rescue::Asker rescueAsker;mod::rescue::Gate rescueGate;mod::marker::KeyEdge rescueEdge;mod::grouppings::Serials rescueSerials{1};
    std::vector<std::u16string> rescueLines;uint64_t rescueAsked=0,rescueGiven=0,rescueReceived=0,rescueRefused=0;
    bool rescueReady(){
#ifndef MOD_FAKE_NETWORK
        if(!rescueTried){
            auto* sp=&*sampler;if(!rescueJob.ready([sp]{return mod::rescue::nativeApi(*sp);}))return false;   // checked beside the game
            rescueTried=true;
            try{rescueApi=rescueJob.job.get();note("RESCUE blood setter found\n");}
            catch(const std::exception& e){note((std::string("RESCUE unavailable: ")+e.what()+"\n").c_str());}}
#else
        if(!rescueApi&&fake){   // the fake world: the status block at 0xf800 (as test mode's), written as the setter would
            mod::rescue::Api a;const uint64_t block=fake->base+0xf800;
            a.status=[block](uint64_t entity){return entity?block:0;};
            a.read=[this](uint64_t status,float& v,float& m){return status&&sampler->read(status+mod::testmode::BloodValue,&v,4)&&sampler->read(status+mod::testmode::BloodMax,&m,4)&&mod::rescue::rate(v,m).has_value();};
            a.set=[this](uint64_t status,float value){if(!status)return false;fake->mutate([&]{fake->put<float>(status-fake->base+mod::testmode::BloodValue,value);});return true;};
            rescueApi=a;}
#endif
        return rescueApi.has_value();
    }
    std::optional<mod::rescue::PullApi> pullApi;Background<mod::rescue::PullApi> pullJob;bool pullTried=false;
    mod::rescue::Asker pullAsker;
    uint64_t pullAsked=0,pullReceived=0,pullHelped=0;std::optional<mod::rescue::Struggle> fakeStruggle;
    bool pullReady(){
#ifndef MOD_FAKE_NETWORK
        if(!pullTried){auto* sp=&*sampler;if(!pullJob.ready([sp]{return mod::rescue::nativePullApi(*sp);}))return false;
            pullTried=true;try{pullApi=pullJob.job.get();note("PULL struggle path found\n");}
            catch(const std::exception& e){note((std::string("PULL unavailable: ")+e.what()+"\n").c_str());}}
#else
        if(!pullApi){mod::rescue::PullApi a;
            a.read=[this](uint64_t)->std::optional<mod::rescue::Struggle>{return fakeStruggle;};
            a.apply=[this](const mod::rescue::Struggle& s){
#ifndef MOD_MUTANT_PULL_FREE_GROUP
                if(!fakeStruggle||fakeStruggle->before!=s.before)return false;
                fakeStruggle->before=s.after;
                const auto next=mod::rescue::assisted(s.after,s.threshold,25,1);
                if(next)fakeStruggle->after=*next;else fakeStruggle.reset();
#else
                (void)s;
#endif
                return true;};pullApi=a;}
#endif
        return pullApi.has_value();
    }
    void tickGroupRescue(uint64_t now){
        if((!config.groupRescue&&!config.groupPullFree)||!crowd)return;
        auto& client=crowd->client();
        if(!rescueNoted){rescueNoted=true;rescueSerials=mod::grouppings::Serials(uint32_t(nonce()^0x5eedu));
            note("RESCUE on (group play): N helps a downed or caught player within 3 m\n");
            if(config.groupPullFree)note("PULL on (group play): N assists an active BT struggle before blood\n");}
        const bool play=cache.available&&!cache.gated&&!inEvent;
        const auto anchor=anchorNow();
        const bool ready=config.groupRescue&&play&&anchor.entity&&rescueReady();
        const bool pullAvailable=config.groupPullFree&&play&&anchor.entity&&pullReady();
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes (y up)
        auto nameOf=[this](uint64_t id,const std::string& given){if(!given.empty())return given;for(auto& s:othersShown)if(s.id==id&&!s.name.empty())return s.name;return "player "+std::to_string(id);};
        auto blood=[&](float& v,float& m)->uint64_t{uint64_t status=ready?rescueApi->status(anchor.entity):0;return status&&rescueApi->read(status,v,m)?status:0;};
        for(auto& n:takeGroupSignals(SignalQueue::Rescue)){
            const std::string name=nameOf(n.source,n.name);
            using K=ds::broadcast::SignalKind;
            if(n.kind==K::PullHelped){
                if(pullAsker.answered(n.source,mod::rescue::answerSerial(1,n.serial),now)){
                    rescueAsker.answered(n.source,mod::rescue::answerSerial(1,n.serial),now);   // closes blood fallback without charging
                    ++pullHelped;rescueLines.push_back(u"You helped "+mod::nametag::fromUtf8(name)+u" with the struggle.");
                    note(("PULL helped "+name+": struggle progress accepted; release unconfirmed\n").c_str());}
                continue;}
            if(n.kind==K::PullFree||n.kind==K::PullOrBlood){
                auto s=pullAvailable?pullApi->read(anchor.entity):std::nullopt;
                if(s){
                    auto why=rescueGate.accept(n.source,n.serial,now,(vitalsFlags&ds::Caught)!=0);
                    if(!why.empty()){note(("PULL from "+name+" refused: "+why+"\n").c_str());continue;}
                    if(!pullApi->apply(*s)){note(("PULL from "+name+" refused: struggle changed\n").c_str());continue;}
                    ++pullReceived;std::ostringstream o;o<<"PULL progress from "<<name<<": "<<s->before<<" -> "<<s->after<<" of "<<s->threshold<<" (release left to the game)\n";note(o.str().c_str());
                    rescueLines.push_back(mod::nametag::fromUtf8(name)+u" helped your struggle.");
                    client.signal(K::PullHelped,n.serial,n.source,here?*here:std::array<double,3>{},now);continue;}
                if(n.kind==K::PullFree||!config.groupRescue){note(("PULL from "+name+" refused: no active struggle\n").c_str());continue;}
                // PullOrBlood explicitly permits the existing transfusion when no active struggle can be assisted.
            }
            if(n.kind==K::BloodGive||n.kind==K::PullOrBlood){
                if(!ready){note(("RESCUE blood from "+name+" dropped: "+(play?"blood unavailable":"not in play")+"\n").c_str());continue;}
                auto why=rescueGate.accept(n.source,n.serial,now,(vitalsFlags&(ds::Down|ds::Caught))!=0);
                if(!why.empty()){++rescueRefused;note(("RESCUE blood from "+name+" refused: "+why+"\n").c_str());continue;}
                float v=0,m=0;const uint64_t status=blood(v,m);
                if(!status){note(("RESCUE blood from "+name+" dropped: no blood gauge\n").c_str());continue;}
                auto t=mod::rescue::transfused(v,m);
                if(!t){note(("RESCUE blood from "+name+" refused: blood full\n").c_str());continue;}
                if(!rescueApi->set(status,t->value)){note(("RESCUE blood from "+name+" dropped: not set\n").c_str());continue;}
                ++rescueReceived;
                {float r=0,rm=0;const bool back=rescueApi->read(status,r,rm);   // read back from the game
                 std::ostringstream o;o<<"RESCUE blood from "<<name<<": "<<t->percent<<"% ("<<v<<" -> "<<t->value<<" of "<<m<<", read back "<<(back?std::to_string(long(std::lround(r))):"unknown")<<")\n";note(o.str().c_str());}
                rescueLines.push_back(mod::rescue::receivedLine(name,t->percent));
                if(!client.signal(ds::broadcast::SignalKind::BloodGiven,mod::rescue::answerSerial(t->percent,n.serial),n.source,here?*here:std::array<double,3>{},now))
                    note(("RESCUE answer to "+name+" not sent: "+(client.online()?"at most one signal every 500 ms":"offline")+"\n").c_str());
                continue;}
            if(n.kind!=K::BloodGiven||!config.groupRescue)continue;
            // An answer: this porter pays the share his blood was taken for, once per ask; an answer nobody asked for costs nothing.
            auto percent=rescueAsker.answered(n.source,n.serial,now);
            if(!percent){note(("RESCUE answer from "+name+" ignored: nothing asked\n").c_str());continue;}
            pullAsker.answered(n.source,mod::rescue::answerSerial(1,n.serial),now);
            ++rescueGiven;rescueLines.push_back(mod::rescue::givenLine(name,*percent));
            float v=0,m=0;const uint64_t status=blood(v,m);std::optional<float> w;
#ifndef MOD_MUTANT_RESCUE_GROUP
            if(status)w=mod::rescue::donated(v,m,*percent);
            if(w&&!rescueApi->set(status,*w))w.reset();
#endif
            std::ostringstream o;o<<"RESCUE blood given to "<<name<<" ("<<*percent<<"%)";
            if(w){float r=0,rm=0;const bool back=rescueApi->read(status,r,rm);
                o<<", this porter's blood "<<v<<" -> "<<*w<<" of "<<m<<", read back "<<(back?std::to_string(long(std::lround(r))):"unknown");}
            else o<<", nothing taken from this porter";
            note((o.str()+"\n").c_str());
        }
        if(rescueEdge.pressed(play&&here.has_value()&&keyFree(mod::rescue::Key)&&modKey(mod::rescue::Key),now)){
            std::vector<mod::rescue::Candidate> candidates;
            for(auto& s:othersShown)if(config.groupRescue||(s.render.state.flags&ds::Caught))candidates.push_back({s.id,s.render.state.position,s.visible,s.render.state.flags});
            auto target=mod::rescue::target(*here,candidates);
            std::optional<double> rate;{float v=0,m=0;if(blood(v,m))rate=mod::rescue::rate(v,m);}
            const uint32_t serial=rescueSerials.next();bool caught=false;
            for(auto& c:candidates)if(target&&c.id==*target)caught=(c.flags&ds::Caught)!=0;
            if(config.groupPullFree&&target&&caught){
                auto p=pullAsker.press(now,target,1.0,serial);
                if(!p.ask){note(("PULL not offered: "+p.refused+"\n").c_str());return;}
                const bool mayGive=config.groupRescue&&rate&&*rate>=mod::rescue::DonorMinRate
                    &&rescueAsker.press(now,target,rate,serial).ask.has_value();
                const auto kind=mayGive?ds::broadcast::SignalKind::PullOrBlood:ds::broadcast::SignalKind::PullFree;
                if(client.signal(kind,serial,*target,*here,now)){++pullAsked;note(("PULL offered to "+nameOf(*target,"")+"\n").c_str());}
                return;}
            if(!config.groupRescue)return;
            auto p=rescueAsker.press(now,target,rate,serial);
            if(!p.ask){++rescueRefused;note(("RESCUE not offered: "+p.refused+"\n").c_str());rescueLines.push_back(mod::rescue::refusedLine(p.refused));
                if(!target){   // where the nearest player who needs help is (game axes), for a player or a test to walk there
                    auto distant=mod::rescue::target(*here,candidates,1e7);
                    for(auto& c:candidates)if(distant&&c.id==*distant){double d=0;for(int i=0;i<3;++i)d+=(c.at[i]-(*here)[i])*(c.at[i]-(*here)[i]);
                        std::ostringstream o;o<<"RESCUE nearest down or caught: "<<nameOf(c.id,"")<<" "<<long(std::lround(std::sqrt(d)))<<" m away at "<<c.at[0]<<","<<c.at[2]<<","<<c.at[1]<<"\n";note(o.str().c_str());}}}
            else if(client.signal(ds::broadcast::SignalKind::BloodGive,p.ask->serial,p.ask->target,*here,now)){++rescueAsked;note(("RESCUE blood offered to "+nameOf(p.ask->target,"")+"\n").c_str());}
            else note(client.online()?"RESCUE not offered: at most one signal every 500 ms and 20 a minute\n":"RESCUE not offered: offline\n");
        }
    }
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
    bool gestureApiReady(){
#ifndef MOD_FAKE_NETWORK
        if(!gestureTried){auto* sp=&*sampler;if(!gestureJob.ready([sp]{return mod::gestures::nativeApi(*sp);}))return false;
            gestureTried=true;
            try{gestureApi=gestureJob.job.get();note("GESTURES the game's gesture messages found\n");}
            catch(const std::exception& e){note((std::string("GESTURES unavailable: ")+e.what()+"\n").c_str());}}
#else
        if(!gestureApi){mod::gestures::Api a;
            a.send=[this](uint32_t message,int32_t arg){for(size_t i=0;i<mod::gestures::Count;++i){auto& g=mod::gestures::Table[i];
                if(g.message==message&&g.arg==arg){fakeGesture=int(i);fakeGestureAt=fakeGestureNow;return true;}}return false;};
            gestureApi=a;}
#endif
        return gestureApi.has_value();
    }
    void tickGestures(uint64_t now){
        if(!config.gestures||!sampler)return;
        if(!gesturesNoted){gesturesNoted=true;note("GESTURES on: NumPad 1-5 play the game's in-game gestures on this porter\n");}
        auto anchor=anchorNow();
#ifndef MOD_MUTANT_GESTURES_EVENT
        const bool play=cache.available&&!cache.gated&&!inEvent&&anchor.entity&&anchor.pose.available;
#else
        const bool play=cache.available&&!cache.gated&&anchor.entity&&anchor.pose.available;
#endif
        const bool ready=play&&gestureApiReady();
        mod::gestures::Situation s;s.inPlay=play;std::array<float,ds::AnimationFloats> floats{};
#ifndef MOD_FAKE_NETWORK
        if(play)s.controlsRead=mod::controls::readPorter(*sampler,anchor.entity,animatorVtable,gestureBinding,s.held,floats);
#else
        fakeGestureNow=now;s.controlsRead=play;
        if(fakeGesture>=0&&now-fakeGestureAt<1200){
            auto find=[](const char* const* names,unsigned n,const char* name){for(unsigned i=0;i<n;++i)if(names[i]&&!std::strcmp(names[i],name))return i;return n;};
            mod::controls::setBit(s.held,find(mod::controls::BoolNames,mod::controls::BoolCount,"Is_InGameGesture"),true);
            floats[find(mod::controls::FloatNames,mod::controls::FloatCount,"InGameGesture_Type")]=std::max(0.f,mod::gestures::Table[size_t(fakeGesture)].type);}
#endif
        if(s.controlsRead)if(auto o=gestureWatch.sample(s.held,floats,now)){
            if(o->played){++gesturesPlayed;gestureLastType=o->type;}else ++gesturesMissed;
            note((mod::gestures::line(*o)+"\n").c_str());}
        for(size_t i=0;i<mod::gestures::Count;++i){auto& g=mod::gestures::Table[i];
            if(!gestureEdges[i].pressed(keyFree(g.key)&&modKey(g.key),now))continue;
            const std::string name="GESTURE "+std::to_string(i+1);
            if(play&&!ready){++gesturesRefused;note((name+(gestureTried?" refused: the game's gesture messages are unavailable\n":" refused: the game's gesture messages are not found yet\n")).c_str());continue;}
            auto d=mod::gestures::decide(g,s,gesturePacer,now);
            if(!d.request){++gesturesRefused;note((name+" refused: "+d.why+"\n").c_str());continue;}
            if(!gestureApi->send(g.message,g.arg)){++gesturesRefused;note((name+" refused: the game has no player to take it\n").c_str());continue;}
            ++gesturesRequested;gestureWatch.requested(int(i),now);
            std::ostringstream o;o<<name<<" asked (message 0x"<<std::hex<<g.message<<std::dec<<", argument "<<g.arg<<", request "<<unsigned(g.kind)<<")\n";note(o.str().c_str());
        }
        // The other players' gestures, for the log only (their bodies play them through the mirror): who, the type, the body.
        for(auto& o:othersShown){if(!o.animation)continue;
            if(auto type=gestureSeen.feed(o.id,o.animation->animation)){++gesturesSeen;
                std::ostringstream m;m<<"GESTURE seen from "<<(o.name.empty()?"player "+std::to_string(o.id):o.name)<<": InGameGesture_Type "<<*type;
                if(otherBodies)if(auto e=otherBodies->entity(o.id))m<<" (body 0x"<<std::hex<<e<<std::dec<<")";
                m<<"\n";note(m.str().c_str());}}
    }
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
    void tickGroupScan(uint64_t now){
        if(!config.groupScan||!crowd||!sampler)return;
        auto& client=crowd->client();
        if(!groupScanNoted){groupScanNoted=true;groupScanSerials=mod::grouppings::Serials(uint32_t(nonce()));groupScans.emplace(config.playerId);
            note("SCAN on (group play): this porter's Odradek scans go to the players near, theirs are told and shown\n");}
        const bool play=cache.available&&!cache.gated&&!inEvent;
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes (y up)
        auto state=[](const std::array<double,3>& a){return std::array<double,3>{a[0],a[2],a[1]};};   // game axes (z up) <-> State axes
        // The others' scans: told once each, shown for a while.
        auto arrived=client.takeScans();
        if(!arrived.empty()&&now>=groupScanGazersAt){groupScanGazersAt=now+2000;groupScanGazers.clear();   // this game's BTs, for their places here
            for(auto& g:mod::groupscan::readGazers(*sampler,sampler->base))groupScanGazers[mod::groupscan::uuidKey(g.uuid)]=g.at;}
        for(auto& n:arrived){
            mod::groupscan::Scan s;s.sender=n.source;s.serial=n.serial;s.origin=n.place;s.range=n.range;s.marks=n.marks;
            if(!groupScans->take(s,now))continue;
            ++groupScansTold;const std::string name=n.name.empty()?"player "+std::to_string(n.source):n.name;
            auto tally=mod::groupscan::tally(n.marks,n.place,n.range,here);
            std::ostringstream o;o<<"SCAN from "<<name<<" at "<<n.place[0]<<","<<n.place[1]<<","<<n.place[2]<<": "<<tally.bts<<" BTs, "<<tally.cargo<<" cargo, range "<<n.range
                <<" m ("<<(tally.metres<0?std::string("unknown"):std::to_string(long(std::lround(tally.metres)))+" m")<<" away)\n";note(o.str().c_str());
            scanLines.push_back(mod::groupscan::scanLine(name,tally));}
        if(scanLines.size()>8)scanLines.erase(scanLines.begin(),scanLines.end()-8);   // no info log yet: the newest
        // This porter's scans: the counter read ten times a second; a new pulse read and sent once its wave has spread.
        if(now<groupScanReadAt)return;
        groupScanReadAt=now+100;
        auto anchor=anchorNow();std::optional<uint32_t> pulse;
#ifndef MOD_FAKE_NETWORK
        if(play)pulse=mod::signals::readScanCount(*sampler,anchor.entity);
#else
        if(play)pulse=fakeScanPulse;
#endif
        auto due=groupScanTx.observe(now,pulse,play?here:std::nullopt);
        if(!due)return;
        std::vector<mod::groupscan::Found> found;uint16_t range=mod::groupscan::DefaultRange;
#ifndef MOD_FAKE_NETWORK
        range=mod::groupscan::rangeOf(mod::groupscan::readRange(*sampler,sampler->base));
        auto revealed=mod::groupscan::readRevealed(*sampler,anchor.entity,due->pulse);
        if(!revealed.empty())for(auto& g:mod::groupscan::readGazers(*sampler,sampler->base))
            if(std::find(revealed.begin(),revealed.end(),g.id)!=revealed.end()){mod::groupscan::Found f;f.kind=ds::broadcast::ScanMarkKind::Bt;f.at=state(g.at);f.id=g.uuid;found.push_back(f);}
        uint64_t manager=0;
        if(cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords)){
                if(mod::cargo::location(r)!=mod::cargo::InWorld)continue;   // lying in the world, not carried or stored
                mod::groupscan::Found f;f.kind=ds::broadcast::ScanMarkKind::Cargo;f.at=state(r.position);std::memcpy(f.id.data(),&r.hash,4);found.push_back(f);}
#else
        found=fakeScanFound;if(fakeScanRange)range=fakeScanRange;(void)state;
#endif
        auto marks=mod::groupscan::compose(due->origin,range,found);
        size_t bts=0;for(auto& k:marks)bts+=k.kind==ds::broadcast::ScanMarkKind::Bt;
        std::ostringstream o;o<<bts<<" BTs, "<<marks.size()-bts<<" cargo, range "<<range<<" m, pulse "<<due->pulse;
#ifndef MOD_MUTANT_SCAN_GROUP
        if(client.scan(groupScanSerials.next(),due->origin,range,marks,now)){++groupScansSent;groupScanLast={bts,marks.size()-bts,range};note(("SCAN sent: "+o.str()+"\n").c_str());}
        else note(client.online()?("SCAN not sent (the signals' rate: one every 500 ms, 20 a minute): "+o.str()+"\n").c_str():"SCAN not sent: offline\n");
#else
        note(("SCAN read, not sent (mutant): "+o.str()+"\n").c_str());
#endif
    }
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
    std::optional<mod::hudmarkers::Mark> rosterMark() const {
        if(!roster||!roster->watched())return std::nullopt;
        auto& w=*roster->watched();
        if(config.spectate&&spectating()&&spectator->target()==w.key)return std::nullopt;   // the free camera shows him
        mod::hudmarkers::Mark m;m.x=float(w.at[0]);m.y=float(w.at[1]);m.z=float(w.at[2]);m.id=mod::roster::markId(w.key);return m;}
    void tickGroupRoster(uint64_t now){
        if(!config.groupRoster||!crowd)return;
        if(!rosterNoted){rosterNoted=true;
            note(keyFree(mod::roster::ListKey)?"ROSTER on (group play): hold O for the players, [ and ] watch one\n":"ROSTER off: O is another key of this game's config\n");}
        if(!keyFree(mod::roster::ListKey))return;
        if(!roster&&!rosterTried){
#ifndef MOD_FAKE_NETWORK
            auto* sp=&*sampler;if(!rosterJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;   // checked beside the game
            rosterTried=true;
            try{auto telop=rosterJob.job.get();mod::roster::Api a;
                a.show=[this,telop](const std::u16string& t,const std::u16string& b){return telop.show(t,b,rosterPlace);};a.hide=telop.hide;
                roster=std::make_unique<mod::roster::List>(std::move(a),[this](const std::string& row){note(row.c_str());});}
            catch(const std::exception& e){note((std::string("ROSTER unavailable: ")+e.what()+"\n").c_str());}
#else
            rosterTried=true;mod::roster::Api a;
            a.show=[this](const std::u16string& t,const std::u16string& b){fakeTelopTitle=t;fakeTelopBody=b;fakeTelopUp=true;return true;};
            a.hide=[this]{fakeTelopUp=false;};
            roster=std::make_unique<mod::roster::List>(std::move(a),[this](const std::string& row){note(row.c_str());});
#endif
        }
        if(!roster)return;
        // A separate map read: the list works without player_map and includes other regions (the device map's
        // request filters by this porter's region). The server's map policy and visibility choices still apply.
        if(!rosterMapLink&&!config.strandToken.empty())if(auto at=serverAt()){
            const std::string target=at->base+"/coop/map",token=config.strandToken;
            const uint32_t address=at->address;const uint16_t port=at->port;
            rosterMapLink=std::make_unique<mod::mapicons::Link>([=]{
                auto r=mod::strand::get(address,port,target,token,mod::strand::ConnectMs);
                return mod::mapicons::Result{r.status,r.body};},rosterMap,std::to_string(config.playerId));}
        if(commandWaiting(rosterCommand)){
            auto text=takeCommand(rosterCommand);
            std::istringstream in(text);std::string verb,stamp;in>>verb;mod::help::Place p=rosterPlace;
            if(verb=="at")in>>p.pivot>>p.x>>p.y;
            in>>stamp;
            if(stamp!=mod::runStamp())note("ROSTER ignored command for another process\n");
            else if(verb=="at"){roster->close();rosterPlace=p;std::ostringstream o;o<<"ROSTER at "<<p.pivot<<" "<<p.x<<" "<<p.y<<"\n";note(o.str().c_str());}
        }
        // The players: near from the relay, far from the server's map list (its entry of a near player is left out).
        std::vector<mod::roster::Near> nearPlayers;nearPlayers.reserve(othersShown.size());
#ifndef MOD_MUTANT_ROSTER_GROUP
        for(auto& o:othersShown){mod::roster::Near n;n.id=o.id;n.icon=mod::hudmarkers::iconId(o.id);n.name=o.name;n.connected=o.connected;
            n.stale=o.render.stale;n.flags=o.render.state.flags;n.at=o.render.state.position;nearPlayers.push_back(std::move(n));}
#endif
        std::vector<mod::roster::Far> farPlayers;
        if(rosterMapLink){static mod::mapicons::Board::Picture p;rosterMap.read(p);   // static: a large picture, read on the game thread only
            for(uint32_t i=0;i<p.count&&i<mod::mapicons::MaxIcons;++i){const auto& k=p.icons[i];mod::roster::Far f;f.id=k.id;f.at={k.x,k.y,k.z};f.area=k.area;
                for(size_t j=0;j<mod::mapicons::NameChars&&k.name[j];++j){uint32_t cp=k.name[j];
                    if(cp>=0xd800&&cp<0xdc00&&j+1<mod::mapicons::NameChars&&k.name[j+1]>=0xdc00&&k.name[j+1]<0xe000){cp=0x10000+((cp-0xd800)<<10)+(k.name[j+1]-0xdc00);++j;}
                    else if(cp>=0xd800&&cp<0xe000)continue;
                    if(cp<0x80)f.name+=char(cp);
                    else if(cp<0x800){f.name+=char(0xc0|(cp>>6));f.name+=char(0x80|(cp&0x3f));}
                    else if(cp<0x10000){f.name+=char(0xe0|(cp>>12));f.name+=char(0x80|((cp>>6)&0x3f));f.name+=char(0x80|(cp&0x3f));}
                    else{f.name+=char(0xf0|(cp>>18));f.name+=char(0x80|((cp>>12)&0x3f));f.name+=char(0x80|((cp>>6)&0x3f));f.name+=char(0x80|(cp&0x3f));}}
                farPlayers.push_back(std::move(f));}}
        mod::roster::Here here;if(cache.available){here.known=true;here.at=cache.local.position;here.area=gameArea;}
        rosterRows=mod::roster::rows(nearPlayers,farPlayers,here,config.playerId,&rosterLeft);
        // The keys: O held; [, ] and Esc on the tick they go down.
        // While the free camera watches (spectate.h) the mod's keys are held back from the other features; the list's own
        // keys are read as they are, so holding O keeps the watch.
        auto key=[this](unsigned vk){return spectating()?rawKeyDown(vk):modKey(vk);};
        const bool prev=key(mod::roster::PrevKey),next=key(mod::roster::NextKey),stop=key(mod::roster::StopKey);
        mod::roster::Keys k;k.held=key(mod::roster::ListKey);k.prev=prev&&!rosterPrevDown;k.next=next&&!rosterNextDown;k.stop=stop&&!rosterStopDown;
        rosterPrevDown=prev;rosterNextDown=next;rosterStopDown=stop;
        const bool pageUp=keyFree(mod::roster::PageUpKey)&&modKey(mod::roster::PageUpKey),pageDown=keyFree(mod::roster::PageDownKey)&&modKey(mod::roster::PageDownKey);
        k.pageUp=pageUp&&!rosterPageUpDown;k.pageDown=pageDown&&!rosterPageDownDown;rosterPageUpDown=pageUp;rosterPageDownDown=pageDown;
        const auto& client=crowd->client();const int ping=client.online()&&client.rttMs()>=0?int(std::lround(client.rttMs())):-1;
        // F1 owns the common caption while held. Close its previous page before the roster takes it back.
        const bool help=helpHeld||modKey(mod::help::Key);
        if(k.held&&!help&&helpPage)helpPage->close();
        roster->tick(k,inWorldNow()&&!help&&(!chatBox||!chatBox->typing())&&(!dialogApi||dialogApi->free()),rosterRows,rosterLeft,ping,now);
        // The watch through the free camera (spectate.h) when `spectate` is on: started for the watched player and stopped
        // with the watch. A player for whom the game kept its own camera over the free one stays on the HUD marker.
        if(config.spectate){
            const uint64_t w=roster->watching();
            if(rosterSpectated&&!spectating()&&spectateCameraOverridden())rosterCameraGaveUp=rosterSpectated;
            if(!w){if(rosterSpectated&&spectating()&&spectator->target()==rosterSpectated)spectateStop("roster watch ended");rosterSpectated=0;rosterCameraGaveUp=0;}
            else if(spectator&&roster->watched()&&roster->watched()->nearby   // the free camera follows a shown body only
                    &&mod::roster::watchView(true,rosterCameraGaveUp==w)==mod::roster::WatchView::Camera&&(!spectating()||spectator->target()!=w)){
                if(spectateWatch(w,roster->watched()->name))rosterSpectated=w;else rosterCameraGaveUp=w;}}
    }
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
    bool carryHoldReady(){
        if(carryHoldTried)return bool(carryHold);
        carryHoldTried=true;
#ifndef MOD_FAKE_NETWORK
        try{auto api=mod::passenger::nativeApi(*sampler);carryHold=api.hold;carryMove=api.move;carryRelease=api.release;note("CARRY hold ready (the passenger code's hold at a place)\n");}
        catch(const std::exception& e){note((std::string("CARRY hold unavailable: ")+e.what()+"\n").c_str());}
#else
        // The fake world: the hold is where the porter would be put (status held_at), as the game's would take it.
        carryHold=[this](uint64_t porter,const mod::puppet::Transform& at){if(!porter)return false;fakeCarryAt=at.position;return true;};
        carryMove=carryHold;carryRelease=[this](uint64_t){fakeCarryAt.reset();};
#endif
        return bool(carryHold);
    }
    // The carrier's transform in this game (game axes): where his body is drawn, from his presence.
    std::optional<mod::puppet::Transform> carrierTransform(){
        if(carryLink.role()!=mod::carryplayer::Role::Carried)return std::nullopt;
        for(auto& s:othersShown)if(s.id==carryLink.other()&&s.visible){
            try{return mod::puppet::fromState(s.render.state.position,s.render.state.yaw);}catch(const std::exception&){return std::nullopt;}}
        return std::nullopt;
    }
    // Every tick and frame while carried: the hold's place follows the carrier.
    void moveCarried(){
        if(!carryHeld||!carryMove||!carryPorter)return;
        if(auto c=carrierTransform()){carryAt=mod::carryplayer::backPlace(*c);carryMoved=carryMove(carryPorter,*carryAt);if(carryMoved)++carryMoves;}
    }
    // The carrier's game: the carried player's body at this porter's back, not where his presence says.
    void carryPlaceBody(){
        if(!config.groupCarry||carryLink.role()!=mod::carryplayer::Role::Carrying||!cache.available)return;
        for(auto& s:othersShown)if(s.id==carryLink.other()){
            auto& st=s.render.state;st.position=mod::carryplayer::backState(cache.local.position,cache.local.yaw);st.yaw=cache.local.yaw;st.velocity=cache.local.velocity;
            carryBodyAt=st.position;++carryBodyPlaced;}
    }
    // Whom H would carry now: the nearest player shown within 3 m who is down or caught (carryplayer.h target).
    std::optional<uint64_t> carryTargetNow(){
        if(!cache.available)return std::nullopt;
        std::vector<mod::carryplayer::Candidate> cs;
        for(auto& s:othersShown)cs.push_back({s.id,s.render.state.position,s.visible&&!(s.render.state.flags&ds::PrivateRoom),s.render.state.flags});
        return mod::carryplayer::target(cache.local.position,cs);
    }
    // H is the hand-over's key too (handover_key, H by default). With group_carry and group_handover both on and the same
    // key, each press is read once here, before either tick, and given to exactly one of them (carryplayer.h keyOwner):
    // carrying while a carry goes on or a player near is down or caught, the hand-over otherwise.
    mod::marker::KeyEdge handKeyEdge;mod::carryplayer::KeyOwner handKeyNow=mod::carryplayer::KeyOwner::None;uint64_t handKeyToCarry=0,handKeyToHandover=0;
    bool handKeyShared() const {return config.groupCarry&&config.groupHandover&&config.handoverKey==mod::carryplayer::Key;}
    void routeHandKey(uint64_t now){
        handKeyNow=mod::carryplayer::KeyOwner::None;
        if(!handKeyShared()||!crowd)return;
        if(!handKeyEdge.pressed(keyFree(mod::carryplayer::Key)&&modKey(mod::carryplayer::Key),now))return;
        handKeyNow=mod::carryplayer::keyOwner(true,true,carryLink.role(),carryTargetNow().has_value());
        if(handKeyNow==mod::carryplayer::KeyOwner::Carry)++handKeyToCarry;else if(handKeyNow==mod::carryplayer::KeyOwner::Handover)++handKeyToHandover;
        note((std::string("KEY H to ")+mod::carryplayer::keyOwnerName(handKeyNow)+"\n").c_str());
    }
    void tickGroupCarry(uint64_t now){
        if(!config.groupCarry||!crowd)return;
        auto& client=crowd->client();
        if(!carryNoted){carryNoted=true;carrySerials=mod::grouppings::Serials(uint32_t(nonce()^0xca77u));
            note("CARRY on (group play): H carries a player within 3 m who is down or caught; again, sets him down\n");}
        auto anchor=anchorNow();
        const bool play=cache.available&&!cache.gated&&!inEvent;
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes (y up)
        auto nameOf=[&](uint64_t id){for(auto& s:othersShown)if(s.id==id&&!s.name.empty())return s.name;return std::string();};
        auto shown=[&](uint64_t id){for(auto& s:othersShown)if(s.id==id&&s.visible)return true;return false;};
        if(carryHeld&&anchor.entity!=carryPorter){carryHeld=false;carryAt.reset();note("CARRY the world was replaced: nothing held\n");}
        auto apply=[&](const mod::carryplayer::Step& st){
            for(auto& row:st.log)note(("CARRY "+row+"\n").c_str());
            for(auto& l:st.lines){carryLines.push_back(mod::carryplayer::line(l,l.id?nameOf(l.id):std::string()));++carryTold;
                std::string text;for(auto ch:carryLines.back())text+=ch>=0x20&&ch<0x7f?char(ch):'?';note(("CARRY told: "+text+"\n").c_str());}
            if(st.release&&carryHeld){carryHeld=false;if(carryRelease)carryRelease(carryPorter);
                std::ostringstream o;o<<"CARRY let go";if(carryAt)o<<" at "<<carryAt->position[0]<<","<<carryAt->position[1]<<","<<carryAt->position[2];o<<"\n";note(o.str().c_str());carryAt.reset();}
            if(st.hold){
                auto c=carrierTransform();
                if(c&&anchor.entity&&carryHoldReady()){auto at=mod::carryplayer::backPlace(*c);
                    if(carryHold(anchor.entity,at)){carryHeld=true;carryPorter=anchor.entity;carryAt=at;
                        std::ostringstream o;o<<"CARRY held at the back of "<<carryLink.other()<<" at "<<at.position[0]<<","<<at.position[1]<<","<<at.position[2]<<"\n";note(o.str().c_str());}}
                if(!carryHeld){note(c?"CARRY hold refused by the game: getting down\n":"CARRY the carrier is not drawn here: getting down\n");
                    auto end=carryLink.press(now,std::nullopt,false,0);for(auto& row:end.log)note(("CARRY "+row+"\n").c_str());}}
        };
        // This porter down or caught by its own reading; free to be held or to carry.
        const bool down=(vitalsFlags&(ds::Down|ds::Caught))!=0;
        const bool onFoot=!cache.local.vehicle&&!rider.riding();
        auto in=takeGroupSignals(SignalQueue::Carry);
#ifndef MOD_MUTANT_CARRY_GROUP
        for(auto& n:in)apply(carryLink.receive(now,mod::carryplayer::Msg(uint8_t(n.kind)),n.source,n.serial,down,play&&anchor.entity&&onFoot&&carryHoldReady()));
#else
        (void)in;   // the mutant: no carry message is ever answered
#endif
        const bool carryPressed=handKeyShared()?handKeyNow==mod::carryplayer::KeyOwner::Carry   // routeHandKey: H shared with the hand-over
                                               :carryEdge.pressed(keyFree(mod::carryplayer::Key)&&modKey(mod::carryplayer::Key),now);
        if(carryPressed)apply(carryLink.press(now,carryTargetNow(),play&&here.has_value()&&anchor.entity&&onFoot&&!down,carrySerials.next()));
        apply(carryLink.tick(now,carryLink.role()!=mod::carryplayer::Role::None&&shown(carryLink.other()),inEvent));
        carryMoved=true;moveCarried();
        // The game no longer holds this porter at a place (its own state took the mover): get down rather than pretend.
        carryMoveFails=carryHeld&&!carryMoved?carryMoveFails+1:0;
        if(carryMoveFails>=10){carryMoveFails=0;note("CARRY the game no longer holds this porter: getting down\n");apply(carryLink.press(now,std::nullopt,false,0));}
        // The outbox: as many as the client's rate takes now (one every 500 ms, shared with pings and likes).
        for(int i=0;i<4;++i){auto s=carryLink.next(now);if(!s)break;
            if(!client.signal(ds::broadcast::SignalKind(uint8_t(s->msg)),s->serial,s->to,here?*here:std::array<double,3>{},now)){++carrySendsHeld;break;}
            carryLink.sent();
            if(s->msg!=mod::carryplayer::Msg::Hold){std::ostringstream o;o<<"CARRY sent kind "<<int(s->msg)<<" to "<<s->to<<" serial 0x"<<std::hex<<s->serial<<"\n";note(o.str().c_str());}}
    }
    // --- Shout, scan and vitals for the partner (signals.h). Each key covers both directions: what this porter does
    // is sent, and what the partner does is shown. `puppet.ride` "voice N", "pulse" and "vitals" try one piece alone.
    std::vector<ds::CargoEvent> signalIn;mod::signals::EventSender signalTx;mod::signals::EventReceiver signalRx;
    mod::signals::VitalsSender vitalsTx;mod::signals::VitalsReceiver vitalsRx;mod::signals::LabelPacer tagPacer;
    std::optional<mod::signals::VoiceApi> voiceApi;std::optional<mod::signals::PulseApi> pulseApi;bool voiceTried=false,pulseTried=false;
    Background<mod::signals::VoiceApi> voiceJob;Background<mod::signals::PulseApi> pulseJob;
    uint64_t signalBody=0,signalReadAt=0,vitalsReadAt=0;int voiceTest=-1;bool pulseTest=false,vitalsTest=false,scanNoted=false;
    mod::puppet::FloatVariable unbalanceVar,overVar;mod::signals::Vitals vitalsNoted;
    bool playVoice(unsigned index,const char* why) {
        if(!voiceApi||!signalBody){note((std::string("SHOUT not played (")+why+"): "+(voiceApi?"no partner body":"voice unavailable")+"\n").c_str());return false;}
        bool ok=voiceApi->play(signalBody,index);
        note((std::string(ok?"SHOUT voice asked on the partner body, container ":"SHOUT refused: not the body class, container ")+std::to_string(index)+" ("+why+")\n").c_str());return ok;
    }
    bool showPulse(const char* why) {
        auto pose=signalBody?mod::puppet::readEntityPose(*sampler,signalBody):mod::Pose{};
        if(!pulseApi||!(pose.available&&pose.coherent)){note((std::string("SCAN pulse not shown (")+why+"): "+(pulseApi?"no partner body":"pulse unavailable")+"\n").c_str());return false;}
        // The slot this porter's own last scan did not use (the game writes slot count & 1 after counting); all the way round, 60 m (the game's own range is unread).
        auto count=mod::signals::readScanCount(*sampler,anchorNow().entity);unsigned slot=count?((*count+1)&1):0;
        bool ok=pulseApi->show(slot,pose.position,pose.rotation[3],pose.rotation[4],6.2831853f,60.f);
        note((std::string(ok?"SCAN pulse variables written, slot ":"SCAN pulse refused, slot ")+std::to_string(slot)+" ("+why+")\n").c_str());return ok;
    }
    void tickSignals(uint64_t now) {
        bool wantVoice=config.partnerShout||voiceTest>=0,wantPulse=config.partnerScan=="pulse"||pulseTest;
        if(!core||!sampler){signalIn.clear();return;}
#ifndef MOD_FAKE_NETWORK
        if(wantVoice&&!voiceTried){auto* sp=&*sampler;if(voiceJob.ready([sp]{return mod::signals::nativeVoiceApi(*sp);})){voiceTried=true;
            try{voiceApi=voiceJob.job.get();note("SHOUT voice on\n");}catch(const std::exception& e){note((std::string("SHOUT voice unavailable: ")+e.what()+"\n").c_str());}}}
        if(wantPulse&&!pulseTried){auto* sp=&*sampler;if(pulseJob.ready([sp]{return mod::signals::nativePulseApi(*sp);})){pulseTried=true;
            try{pulseApi=pulseJob.job.get();note("SCAN pulse on\n");}catch(const std::exception& e){note((std::string("SCAN pulse unavailable: ")+e.what()+"\n").c_str());}}}
#else
        voiceTried=pulseTried=true;
#endif
        bool coop=partnerMode()&&core->connected();auto anchor=anchorNow();
        if(voiceTest>=0&&(voiceTried||!wantVoice)){playVoice(unsigned(voiceTest),"test");voiceTest=-1;}
        if(pulseTest&&pulseTried){showPulse("test");pulseTest=false;}
        if(vitalsTest){vitalsTest=false;auto c=mod::signals::readScanCount(*sampler,anchor.entity);auto i=mod::signals::readInfo(*sampler,sampler->base,anchor.entity);
            auto u=mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Unbalance_Rate",unbalanceVar);
            std::ostringstream o;o<<"SIGNAL test: scan count "<<(c?std::to_string(*c):"unknown")<<", first pair "<<(i.first?std::to_string(*i.first):"unknown")
                <<", second pair "<<(i.second?std::to_string(*i.second):"unknown")<<", Unbalance_Rate "<<(u?std::to_string(*u):"unknown")<<"\n";note(o.str().c_str());}
        // This porter's shout and scan, each once.
        if(config.partnerShout)if(auto e=signalTx.shout(now,coop,callSeen)){core->queueCargo(*e);note("SHOUT sent to the partner\n");}
        if(config.partnerScan!="off"&&now>=signalReadAt){signalReadAt=now+100;
            auto count=mod::signals::readScanCount(*sampler,anchor.entity);
            if(bool(count)!=scanNoted){scanNoted=bool(count);note(count?"SCAN counter read\n":"SCAN counter not readable\n");}
            if(auto e=signalTx.scan(now,coop,count)){core->queueCargo(*e);note("SCAN sent to the partner\n");}}
        // This porter's vitals, read twice a second, sent only when what the partner would see changes.
        if(config.partnerVitals&&now>=vitalsReadAt){vitalsReadAt=now+500;
            mod::signals::Raw raw;auto info=mod::signals::readInfo(*sampler,sampler->base,anchor.entity);raw.blood=info.first;raw.stamina=info.second;
            if(anchor.entity){
                auto u=mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Unbalance_Rate",unbalanceVar);raw.unsteady=u&&*u>=mod::signals::UnsteadyFrom;
                // A bool control's byte read as a float is a denormal: the bits (as for Is_TakeABreak).
                auto v=mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Is_Loading_Over",overVar);uint32_t bits=0;if(v)std::memcpy(&bits,&*v,4);raw.overloaded=(bits&0xff)!=0;}
            if(auto e=vitalsTx.tick(now,coop,raw)){core->queueCargo(*e);
                if(vitalsTx.shown()!=vitalsNoted){vitalsNoted=vitalsTx.shown();auto& w=vitalsNoted;
                    note(("SIGNAL vitals sent: blood "+std::to_string(w.blood)+" stamina "+std::to_string(w.stamina)+" overloaded "+std::to_string(w.overloaded)+" unsteady "+std::to_string(w.unsteady)+"\n").c_str());}}}
        // What the partner did.
        for(auto& e:signalIn){
            auto kind=mod::signals::decodeEvent(e);if(!kind){note("SIGNAL refused: malformed\n");continue;}
            bool shout=*kind==mod::signals::Kind::Shout;
            if(!coop||inEvent||(shout?!config.partnerShout:config.partnerScan=="off")){note("SIGNAL dropped: not in play\n");continue;}
            if(!signalRx.accept(*kind,now)){note("SIGNAL dropped: too many\n");continue;}
            if(shout)playVoice(config.partnerShoutVoice,"the partner shouted");
            else{note("SCAN the partner scanned\n");if(notices)notices->scan(now,true);if(config.partnerScan=="pulse")showPulse("the partner scanned");}
        }
        signalIn.clear();
    }
    // --- A private online server (online.h): opt-in `online_server`. The game's sign-in address is pointed at it as
    // soon as the image is checked, and the game is asked to sign in while its login task is idle.
    std::optional<mod::online::Api> onlineApi;bool onlineTried=false,onlinePointed=false;Background<mod::online::Api> onlineJob;
    mod::online::Requester onlineAsk;mod::online::Resumer onlineResume;mod::online::State onlineSeen;
    mod::vitals::Reporter vitalsReport;mod::vitals::State vitalsSeen;uint64_t vitalsAt=0;uint16_t vitalsFlags=0;bool partnerLaid=false;
    mod::vitals::CallReporter callReport;mod::puppet::FloatVariable callTypeVar,callForceVar;bool callSeen=false;
    void tickOnline(uint64_t now) {
        if(config.onlineServer.empty())return;
#ifndef MOD_FAKE_NETWORK
        if(!onlineApi&&!onlineTried){
            auto* sp=&*sampler;if(!onlineJob.ready([sp]{return mod::online::nativeApi(*sp);}))return;
            onlineTried=true;
            try{onlineApi=onlineJob.job.get();}
            catch(const std::exception& e){note((std::string("ONLINE unavailable: ")+e.what()+"\n").c_str());}}
#endif
        if(!onlineApi)return;
        if(!onlinePointed){
            onlinePointed=true;
            if(!onlineApi->plain()||!onlineApi->point(config.onlineServer)){note("ONLINE unavailable: address or body functions not set\n");onlineApi.reset();return;}
            note(("ONLINE server "+config.onlineServer+"\n").c_str());
            freeBuildPatch();receivedPatch();serverWorldPatch();structureSocialPatch();}   // before the game can sign in or load a save: no answer has arrived yet
        auto st=onlineApi->state();
        if(onlineResume.tick(st)){
            bool done=onlineApi->resume&&onlineApi->resume();
            note(done?"ONLINE login task knocked back to step 3 by a Steam ticket answer not its own: signed in again (step 7)\n"
                     :"ONLINE login task knocked back to step 3: not resumed (state changed)\n");
            if(done)st=onlineApi->state();}
        if(!(st==onlineSeen)){
            onlineSeen=st;
            note(("ONLINE login task state "+std::to_string(st.taskState)+" step "+std::to_string(st.step)+" error "+std::to_string(st.error)+(st.signedIn()?" (signed in)":"")+"\n").c_str());}
        if(onlineAsk.tick(now,st))note(onlineApi->request()?"ONLINE sign-in asked\n":"ONLINE sign-in not asked: no login task\n");
    }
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
    void freeBuildPatch() {
        if(!sampler||!config.freeBuild)return;
        auto* sp=&*sampler;
        freeBuild=mod::freebuild::apply(sampler->base,true,[sp](uint64_t at,uint8_t* out,size_t n){return sp->read(at,out,n);},mod::received::nativeCodeWrite());
        note((std::string("FREEBUILD ")+mod::freebuild::label(freeBuild)+"\n").c_str());
    }
    // A world that is the server's (serverworld.h): set up before any save loads, so no record of it ever stands.
    mod::serverworld::Filter* serverWorld=nullptr;std::unique_ptr<mod::serverworld::Link> serverWorldLink;uint64_t serverWorldNotedAt=0,serverWorldRefused=0,serverWorldSaves=0;
    void serverWorldPatch() {
        if(config.serverWorld.empty()||!sampler||serverWorld)return;
#ifdef _WIN32
        static mod::serverworld::Filter filter(config.serverWorld);   // the game's code calls it for as long as it runs
        try{mod::serverworld::install(*sampler,filter);serverWorld=&filter;note("SERVERWORLD on: only this server's structures stand in the world\n");}
        catch(const std::exception& e){note((std::string("SERVERWORLD unavailable: ")+e.what()+"\n").c_str());config.serverWorld.clear();}
#else
        static mod::serverworld::Filter filter(config.serverWorld);serverWorld=&filter;note("SERVERWORLD on: only this server's structures stand in the world\n");
#endif
    }
    void tickServerWorld(uint64_t now) {
        if(!serverWorld)return;
        if(!serverWorldLink){
            auto at=serverAt();if(!at){note("SERVERWORLD: no server address, its older structures stay hidden\n");serverWorld=nullptr;return;}
            const std::string target=at->base+"/coop/world-ids",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            serverWorldLink=std::make_unique<mod::serverworld::Link>([=]{auto r=mod::strand::get(address,port,target,token,mod::strand::ConnectMs);return mod::serverworld::Result{r.status,r.body};},*serverWorld,config.serverWorld,[this](const std::string& s){note(s.c_str());});
        }
        const auto seen=mod::serverworld::stats();
        if(seen.saves!=serverWorldSaves){serverWorldSaves=seen.saves;note(("SERVERWORLD save: left out "+std::to_string(seen.leftOut)+" of the server's records\n").c_str());}
        if(now>=serverWorldNotedAt+60000&&seen.refused!=serverWorldRefused){serverWorldNotedAt=now;serverWorldRefused=seen.refused;std::ostringstream o;o<<"SERVERWORLD kept out: asked "<<seen.asked<<" refused "<<seen.refused<<" loads "<<seen.loads<<" saves "<<seen.saves<<" left out of the last "<<seen.leftOut<<" listed "<<serverWorld->listed()<<"\n";note(o.str().c_str());}
    }
    void receivedPatch() {
        if(!sampler||!mod::received::early(config.buildReceived,!config.onlineServer.empty()))return;
        receivedEarly=mod::received::patchAnswers(*sampler,sampler->base,mod::received::nativeCodeWrite());
        note(mod::received::line(receivedEarly).c_str());
    }
    void tickReceived() {
        bool on=sampler&&mod::received::active(config.buildReceived,!config.onlineServer.empty(),onlineSeen.signedIn());
        if(on!=receivedOn){receivedOn=on;if(config.buildReceived)note(on?"RECEIVED on: structures this server hands the game are built at once\n":"RECEIVED off: not signed in to the server\n");}
        if(!on)return;
        if(!receivedWrite)receivedWrite=mod::received::nativeWrite();
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
        auto t0=mod::nowUs();
        for(auto& c:receivedBuilder.step(*sampler,sampler->base,imageSize,receivedWrite))note(mod::received::Builder::line(c).c_str());
        if(!receivedTimed){receivedTimed=true;std::ostringstream o;o<<"RECEIVED first scan: "<<(mod::nowUs()-t0)/1000.<<" ms\n";note(o.str().c_str());}
    }
    // --- What other players build, at once (livebuild.h): with build_received, while signed in to the server, its
    // `…/coop/built` is read on a thread of its own and, once a second on the game thread, what is missing near the
    // porter is asked of the game's construction queue with the server's online id; what was removed is taken down.
    std::unique_ptr<mod::livebuild::Reader> liveReader;mod::livebuild::Plan livePlan;
    std::function<uint32_t(uint8_t,const mod::puppet::Transform&,const std::string&)> constructServed;bool liveTried=false;
    uint64_t liveStepAt=0,liveBuilt=0,liveRemoved=0;unsigned liveTwice=0;
    std::optional<mod::structure_social::Calls> structureSocial;bool structureSocialTried=false;
    mod::structure_social::Memo structureSocialMemo;std::set<std::string> structureSocialRefused;
    void structureSocialApply(const mod::own_strand::Structure& s,const mod::structure_social::Metadata& social) {
        auto was=structureSocialMemo.find(s.online);const bool had=was!=structureSocialMemo.end();
        const uint64_t object=had?was->second.object:0;const int64_t likes=had?was->second.social.likes:-1;
        if(!mod::structure_social::apply(*sampler,s,social,*structureSocial,&structureSocialMemo)){
            if(structureSocialRefused.size()<256&&structureSocialRefused.insert(s.online).second)note(("STRUCTURE SOCIAL not applied to "+s.online+" (record changed, or no builder or likes from the server)\n").c_str());
            return;}
        auto now=structureSocialMemo.find(s.online);
        if(now!=structureSocialMemo.end()&&(!had||now->second.object!=object||now->second.social.likes!=likes)){
            std::ostringstream o;o<<"STRUCTURE SOCIAL "<<s.online<<" record "<<s.record.id<<" builder "<<social.creator<<" \""<<social.name<<"\" likes "<<social.likes<<" user "<<now->second.creator<<" key "<<now->second.key<<"\n";note(o.str().c_str());}
    }
    void structureSocialPatch() {
        if(!sampler||!config.buildSocial||!config.buildReceived||config.onlineServer.empty())return;
        auto* sp=&*sampler;
        auto byte=mod::received::nativeCodeWrite();   // byte by byte, once, before the game signs in (as the changes beside it)
        const bool on=mod::structure_social::patchHistory(sampler->base,[sp](uint64_t at,uint8_t* out,size_t n){return sp->read(at,out,n);},
            [byte](uint64_t at,const uint8_t* in,size_t n){for(size_t i=0;i<n;++i)if(!byte(at+i,in[i]))return false;return true;});
        note(on?"STRUCTURE SOCIAL native like history every 3 s (awards and notices stay native)\n":"STRUCTURE SOCIAL history pace unavailable: code differs or write refused\n");
    }
    void tickLiveBuild(uint64_t now) {
        // The notice token is all the reads need: the game's own sign-in may come and go (one more game on the same
        // Steam account ends it), what others build still arrives.
        if(!config.buildReceived||config.strandToken.empty()||config.onlineServer.empty()||!sampler)return;
        if(!liveReader){
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+"/coop/built",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            liveReader=std::make_unique<mod::livebuild::Reader>([=](const std::string& since){
                auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);
                return mod::livebuild::Result{r.status,r.body};},[this](const std::string& s){note(s.c_str());});
            note("LIVEBUILD on: what other players build here is built at once\n");
        }
        for(auto& a:liveReader->take()){
            livePlan.take(a);
            if(!a.pieces.empty()||!a.removed.empty()||a.skipped){std::ostringstream o;o<<"LIVEBUILD read "<<(a.full?"all":"changes")<<": "<<a.pieces.size()<<" structures, "<<a.removed.size()<<" removed"<<(a.skipped?", "+std::to_string(a.skipped)+" not understood":"")<<(a.more?" (more on the server)":"")<<"\n";note(o.str().c_str());}
        }
        if(now<liveStepAt+mod::activeTimers().liveBuildStepMs||livePlan.idle())return;
        liveStepAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!constructServed&&!liveTried){liveTried=true;
            try{constructServed=mod::puppet::nativeConstructServed(*sampler);}catch(const std::exception& e){note((std::string("LIVEBUILD unavailable: ")+e.what()+"\n").c_str());}}
        if(!constructServed)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
        std::vector<mod::livebuild::Seen> seen;
        if(config.buildSocial&&!structureSocial&&!structureSocialTried){structureSocialTried=true;
#ifndef MOD_FAKE_NETWORK
            try{structureSocial=mod::structure_social::nativeCalls(*sampler);note("STRUCTURE SOCIAL native builder names and likes on\n");}
            catch(const std::exception& e){note((std::string("STRUCTURE SOCIAL unavailable: ")+e.what()+"\n").c_str());}
#endif
        }
        for(auto& s:mod::own_strand::readStructures(*sampler,sampler->base,imageSize)){
            if(structureSocial)if(auto p=livePlan.find(s.online))structureSocialApply(s,p->social);
            mod::livebuild::Seen v;v.online=s.online;v.owner=s.owner;v.state=s.record.state;v.position=s.record.at.position;seen.push_back(std::move(v));}
        auto anchor=anchorNow();
        auto step=livePlan.step(seen,anchor.pose.position,anchor.entity&&anchor.pose.available,now);
        for(auto& p:step.build){
            mod::puppet::Transform t;t.position=p.at.position;t.rotation=p.at.rotation;
            uint32_t id=constructServed(p.type,t,p.id);++liveBuilt;
            std::ostringstream o;o<<"LIVEBUILD built "<<p.id<<" type "<<int(p.type)<<" record "<<id<<" at "<<p.at.position[0]<<","<<p.at.position[1]<<","<<p.at.position[2]<<"\n";note(o.str().c_str());
        }
        for(auto& r:step.remove){
            if(!unconstruct)break;
            mod::puppet::Transform t;t.position=r.position;t.rotation={1,0,0,0,1,0,0,0,1};
            unconstruct({-1.5f,-1.5f,-3,0},{1.5f,1.5f,3,0},t,false,false,true);++liveRemoved;   // Net only, a 3 m box
            std::ostringstream o;o<<"LIVEBUILD removed "<<r.online<<" at "<<r.position[0]<<","<<r.position[1]<<","<<r.position[2]<<"\n";note(o.str().c_str());
        }
        for(auto& id:step.givenUp)note(("LIVEBUILD given up: "+id+" did not stand after "+std::to_string(mod::livebuild::TriesPerPiece)+" asks\n").c_str());
        if(step.twice!=liveTwice){liveTwice=step.twice;note(("LIVEBUILD records with one online id twice: "+std::to_string(step.twice)+"\n").c_str());}
    }
    // --- Signs other players put up, at once (groupsigns.h): with group_signs, `…/coop/signs` is read on a thread of
    // its own with the notice token and, once a second on the game thread, the signs missing near the porter are put up
    // through the game's own steps for a served sign, the removed ones taken down, new likes shown.
    std::unique_ptr<mod::groupsigns::Reader> signReader;mod::groupsigns::Plan signPlan;std::unique_ptr<mod::groupsigns::Game> signGame;
    bool signTried=false;uint64_t signStepAt=0,signsMade=0,signsRemoved=0,signsRefused=0;
    void tickGroupSigns(uint64_t now) {
        if(!config.groupSigns||config.strandToken.empty()||config.onlineServer.empty()||!sampler)return;
        if(!signReader){
            auto at=serverAt();if(!at)return;
            #ifndef MOD_MUTANT_SIGNS_TOKEN
            const std::string target=at->base+"/coop/signs",token=config.strandToken;
#else
            const std::string target=at->base+"/coop/signs",token;
#endif
            const uint32_t address=at->address;const uint16_t port=at->port;
            signReader=std::make_unique<mod::groupsigns::Reader>([=](const std::string& since){
                auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);
                return mod::groupsigns::Result{r.status,r.body};},[this](const std::string& s){note(s.c_str());});
            note("SIGNS on: signs other players put up here stand at once\n");
        }
        for(auto& a:signReader->take()){
            signPlan.take(a);
            if(!a.signs.empty()||!a.removed.empty()||a.skipped){std::ostringstream o;o<<"SIGNS read "<<(a.full?"all":"changes")<<": "<<a.signs.size()<<" signs, "<<a.removed.size()<<" removed"<<(a.skipped?", "+std::to_string(a.skipped)+" not understood":"")<<(a.more?" (more on the server)":"")<<"\n";note(o.str().c_str());}
        }
        if(now<signStepAt+mod::activeTimers().groupSignsStepMs||signPlan.idle())return;
        signStepAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!signGame&&!signTried){signTried=true;
            try{signGame=mod::groupsigns::openGame(*sampler);}catch(const std::exception& e){note((std::string("SIGNS unavailable: ")+e.what()+"\n").c_str());}}
        if(!signGame)return;
        auto anchor=anchorNow();
        auto step=signPlan.step(signGame->held(),anchor.pose.position,anchor.entity&&anchor.pose.available,now);
        for(auto& s:step.make){
            auto made=signGame->make(s);std::ostringstream o;
            if(made.ok){++signsMade;o<<"SIGNS put up "<<s.id<<" kind "<<s.kind<<" comments "<<s.comments.size()<<" at "<<s.at.position[0]<<","<<s.at.position[1]<<","<<s.at.position[2]<<"\n";}
            else{++signsRefused;if(!made.transient)signPlan.refused(s.id);o<<"SIGNS refused "<<s.id<<": "<<made.why<<"\n";}
            note(o.str().c_str());}
        for(auto& r:step.remove){
            if(signGame->remove(r)){++signsRemoved;note(("SIGNS taken down "+r.id+"\n").c_str());}
            else note(("SIGNS not taken down "+r.id+": it moved in the game's list, tried again with the next read\n").c_str());}
        for(auto& u:step.update)if(signGame->update(u)){std::ostringstream o;o<<"SIGNS likes "<<u.sign.id<<":";for(auto& c:u.sign.comments)o<<" "<<c.likes;o<<"\n";note(o.str().c_str());}
        for(auto& id:step.givenUp)note(("SIGNS given up: "+id+" did not stand after "+std::to_string(mod::groupsigns::TriesPerSign)+" tries\n").c_str());
    }
    // --- A zipline network across players (ziplines.h): with group_ziplines, every 5 s the ziplines of this world and
    // their links are read and checked against the game's own rule; what was found at two checks running is repaired
    // with the game's own pieces of its link routine (a few at a time); this player's own zipline levels go to the
    // server as world events `level`. A line when the picture changes; lab `puppet.zipline links STAMP` lists them all.
    mod::ziplines::Keeper zipKeeper;mod::ziplines::Levels zipLevels;std::optional<mod::ziplines::Api> zipApi;bool zipTried=false;uint64_t zipAt=0;std::string zipNoted;
#ifdef MOD_FAKE_NETWORK
    mod::ziplines::Sandbox fakeZips;
#endif
    void tickGroupZiplines(uint64_t now){
        if(!config.groupZiplines||!sampler||now<zipAt+mod::activeTimers().ziplinesStepMs)return;
        zipAt=now;
        auto* courier=groupCourier();if(!courier)return;
        zipLevels.hear(std::exchange(zipReads,{}));   // keep levels through loads and until their ziplines arrive
        if(!cache.available||cache.gated||inEvent)return;
        if(!zipTried){zipTried=true;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            try{zipApi=mod::ziplines::nativeApi(*sampler);note("ZIPLINES on: links between players' ziplines are checked and repaired\n");}
            catch(const std::exception& e){note((std::string("ZIPLINES repair unavailable, links only read: ")+e.what()+"\n").c_str());}
#elif defined(MOD_FAKE_NETWORK)
            zipApi=fakeZips.api();
#else
            note("ZIPLINES on: links only read (no game to call)\n");
#endif
        }
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
#ifdef MOD_FAKE_NETWORK
        auto all=fakeZips.all;
#else
        auto all=mod::ziplines::read(*sampler,sampler->base,imageSize);
#endif
        if(!levelTried){levelTried=true;
#ifdef MOD_FAKE_NETWORK
            levelApi.raise=[this](uint64_t object,uint32_t level){return fakeZips.raise(object,level)?std::string("raised"):std::string("missing");};
#else
            try{levelApi=mod::roads::nativeLevels(*sampler);}catch(const std::exception& e){note((std::string("ZIPLINES upgrades unavailable: ")+e.what()+"\n").c_str());}
#endif
        }
        if(levelApi.raise)for(auto& l:zipLevels.step(all)){
            const auto done=levelApi.raise(l.object,l.level);
            note(("ZIPLINES another player raised "+l.online+" to level "+std::to_string(l.level)+": "+done+"\n").c_str());}
        auto c=mod::ziplines::check(all);auto step=zipKeeper.step(all,c);
        unsigned linked=0,unlinked=0;
        if(zipApi){for(auto& p:step.unlink)unlinked+=zipApi->unlink(p.from,p.to);for(auto& p:step.link)linked+=zipApi->link(p.from,p.to);}
        const std::string text=mod::ziplines::line(c);
        if(text!=zipNoted){zipNoted=text;note(text.c_str());}
        if(linked||unlinked){std::ostringstream o;o<<"ZIPLINES repaired: "<<linked<<" linked, "<<unlinked<<" unlinked with the game's routine\n";note(o.str().c_str());}
        if(!step.givenUp.empty())note(("ZIPLINES given up on "+std::to_string(step.givenUp.size())+" links after "+std::to_string(mod::ziplines::TriesPerPair)+" tries\n").c_str());
        if(!step.say.empty()){std::vector<mod::groupevents::Event> out;
            for(auto& l:step.say){out.push_back({"level",mod::groupevents::levelKey(l.online),int64_t(l.level)});note(("ZIPLINES "+l.online+" is level "+std::to_string(l.level)+" here -> server\n").c_str());}
            courier->send(std::move(out));}
        const auto command=modFolder/"puppet.zipline";
        if(!modFolder.empty()&&commandWaiting(command)){
            auto words=takeCommand(command);
            if(words.find("links")==0&&words.find(mod::runStamp())!=std::string::npos)for(auto& row:mod::ziplines::dump(all))note(row.c_str());
            else note("ZIPLINES ignored command for another process\n");}
    }
    // --- Cargo shared in group play (groupcargo.h): with group_cargo, while signed in to the server. The same detection
    // as two-player cargo, on a Sync of its own; set-downs and pick-ups go to `…/coop/cargo`, and the others' crates near
    // the porter are made here (CreateBaggage) and removed when taken (DeleteBaggage).
    mod::cargo::Sync groupSync;std::unique_ptr<mod::groupcargo::Plan> groupPlan;std::unique_ptr<mod::groupcargo::Courier> courier;
    uint64_t groupReadAt=0,groupFullAt=0,groupMade=0,groupRemoved=0,groupPlaced=0,groupTook=0;unsigned groupLimit=mod::cargo::FirstRecords;
    void tickGroupCargo(uint64_t now) {
        if(!config.groupCargo||config.strandToken.empty()||config.onlineServer.empty()||!sampler||!cargoCreate||!cargoManagerSlot)return;   // the token is enough (tickLiveBuild)
        if(!courier){
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+"/coop/cargo",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            const uint64_t base=(nonce()>>32)<<20;groupSync.setIdBase(base);groupPlan=std::make_unique<mod::groupcargo::Plan>(base+(uint64_t(1)<<19));
            courier=std::make_unique<mod::groupcargo::Courier>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::groupcargo::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::groupcargo::Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            note("CARGOSRV on: cargo set down here is shared through the server\n");
        }
        for(auto& a:courier->answered()){
            courier->send(groupPlan->answered(a.local,a.id));
            note(("CARGOSRV set-down "+std::to_string(a.local)+(a.id.empty()?" refused by the server: it stays in this world only":" is "+a.id+" on the server")+"\n").c_str());}
        for(auto& r:courier->reads())groupPlan->take(r);
        if(now-groupReadAt<250)return;
        groupReadAt=now;uint64_t manager=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager)return;
        auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        bool full=!groupFullAt||now-groupFullAt>=mod::activeTimers().cargoFullScanMs;
        auto records=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,full?mod::cargo::MaxRecords:groupLimit);if(records.empty())return;
        if(full){groupFullAt=now;groupLimit=mod::cargo::scanLimit(records);}
        if(!cache.gated&&!inEvent){
            auto step=groupPlan->step(anchor.pose.position,true);
            for(auto& p:step.make){
                mod::puppet::Transform t;t.position=p.position;t.rotation={1,0,0,0,1,0,0,0,1};
                groupSync.expect(p,now);cargoCreate(p.hash,t);++groupMade;
                std::ostringstream o;o<<"CARGOSRV made another player's item "<<p.hash<<" at "<<p.position[0]<<","<<p.position[1]<<","<<p.position[2]<<"\n";note(o.str().c_str());}
            for(auto id:step.gone){
                auto index=groupSync.partnerTook(id);
                if(index&&cargoDelete){cargoDelete(*index);++groupRemoved;note(("CARGOSRV another player took it: removed record "+std::to_string(*index)+"\n").c_str());}}
        }
        for(auto& p:groupSync.observe(records,anchor.pose.position,now)){
            if(p.mission)continue;   // an order's case stays this porter's
            courier->send(groupPlan->placed(p,gameArea));++groupPlaced;
            std::ostringstream o;o<<"CARGOSRV set down item "<<p.hash<<" at "<<p.position[0]<<","<<p.position[1]<<","<<p.position[2]<<" -> server\n";note(o.str().c_str());}
        for(auto index:groupSync.takeDoomed())if(cargoDelete){cargoDelete(index);++groupRemoved;}
        groupSync.takeKept();
        for(auto& tk:groupSync.takeTaken()){
            auto says=groupPlan->taken(tk);if(says.empty())continue;
            courier->send(std::move(says));++groupTook;note(("CARGOSRV took a shared item "+std::to_string(tk.hash)+" -> server\n").c_str());}
    }
    // --- Cargo handed to another player in group play (handover.h): with group_handover. The key (H) takes an offer
    // shown here, else takes back this porter's open offer, else offers the cargo he holds to the nearest other player
    // shown within 4 m. The server decides each step (`…/coop/handover`); the game's own calls take the item out of the
    // giver's load (DeleteBaggage) and make it in the taker's (CreateAndAddBaggageToPlayer, or CreateBaggage at his feet
    // when that made nothing). The calls are the game's, or the fake world's (mod_test_hand_set).
    std::unique_ptr<mod::handover::Desk> handDesk;std::unique_ptr<mod::handover::Courier> handCourier;mod::marker::KeyEdge handEdge;
    std::vector<std::u16string> handoverLines;uint64_t handReadAt=0,handFullAt=0;unsigned handLimit=mod::cargo::FirstRecords;bool handNoted=false;
    std::vector<mod::cargo::Record> handSeen;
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
    std::vector<mod::vehicleload::Target> loadTargets(){
        std::vector<mod::vehicleload::Target> out;std::set<uint64_t> riding;
        for(auto& s:othersShown){
            if(!s.visible||!s.render.visible)continue;
            const auto& st=s.render.state;
            if(config.othersVehicles&&st.vehicle){auto v=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);
                out.push_back({s.id,st.vehicle,v.position,v.rotation,s.name});riding.insert(s.id);}
            if(config.othersCarts&&s.animation){auto body=mod::puppet::fromState(st.position,st.yaw).position;
                for(size_t i=0;i<s.animation->animation.cartCount;++i){auto c=mod::carts::place(s.animation->animation.carts[i],body);
                    out.push_back({s.id,mod::vehicleload::CartKind,c.position,c.rotation,s.name});}}}
        if(fleet)for(auto& v:fleet->vehicles())if(!riding.count(v.id)&&v.at.position!=std::array<double,3>{}){
            std::string name;for(auto& s:othersShown)if(s.id==v.id)name=s.name;
            out.push_back({v.id,v.kind,v.at.position,v.at.rotation,name});}
        return out;
    }
    void setupLoad(){
#ifndef MOD_FAKE_NETWORK
        std::shared_ptr<mod::vehicleload::Native> native;
#ifdef _WIN32
        try{native=std::make_shared<mod::vehicleload::Native>(mod::vehicleload::nativeLoad(*sampler));}
        catch(const std::exception& e){note((std::string("LOAD the game's load call is not used (")+e.what()+"): cases are set down beside the vehicle\n").c_str());}
#endif
        loadFind=[this](mod::vehicleload::Dest d,const std::array<double,3>& place)->std::optional<mod::vehicleload::Own>{
            auto all=mod::vehicleload::readCarriers(*sampler,sampler->base);
            auto said=[this](const mod::vehicleload::Carrier& c,const char* how){
                std::ostringstream o;o<<"LOAD own carrier "<<c.id<<" type "<<c.type<<" slots";for(auto t:c.slots)o<<" "<<int(t);o<<" -> slot "<<int(c.slot)<<how<<"\n";note(o.str().c_str());};
            // The vehicle he rides, else the one he last rode when it stands near the offer: its own carrier (vehicleload.h).
            const bool riding=localVehicle.riding&&localVehicle.entity;
            const uint64_t vehicle=riding?localVehicle.entity:loadRidden;std::vector<uint64_t> rode;
            if(d==mod::vehicleload::Dest::Vehicle&&vehicle){
                std::array<double,3> at=localVehicle.position;
                const bool near=riding||(sampler->read(vehicle+mod::vehicleload::EntityPosition,at.data(),24)&&std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2])
                                          &&std::hypot(at[0]-place[0],at[1]-place[1],at[2]-place[2])<=mod::vehicleload::OwnReachMetres);
                if(near)rode=mod::vehicleload::entityCarriers(*sampler,vehicle);
                if(auto c=mod::vehicleload::ridden(d,rode,all)){said(*c,riding?" (the vehicle he rides)":" (the vehicle he last rode)");return mod::vehicleload::Own{c->placed?c->at:at,c->id,c->slot};}}
            std::set<uint64_t> drawn;if(fleet)for(auto& v:fleet->vehicles())drawn.insert(v.entity);
            if(auto c=mod::vehicleload::own(d,place,all,otherCartIds(),drawn)){said(*c,"");return mod::vehicleload::Own{c->at,c->id,c->slot};}
            note(("LOAD no carrier of his found: "+mod::vehicleload::describe(all,rode)+"\n").c_str());
            if(d==mod::vehicleload::Dest::Vehicle&&riding)return mod::vehicleload::Own{localVehicle.position,0,mod::vehicleload::NoSlot};   // under him, its carrier not found
            return std::nullopt;};
        loadedOn=[this](uint32_t index)->std::optional<uint32_t>{uint64_t m=0;if(!sampler->read(cargoManagerSlot,&m,8)||!m)return std::nullopt;return mod::vehicleload::holder(*sampler,m,index);};
        loadAct=[this,native](const mod::vehicleload::Act& a){
            if(!native)return;
            uint64_t m=0;if(!sampler->read(cargoManagerSlot,&m,8)||!m)return;
            uint64_t slot=0;for(auto& c:mod::vehicleload::readCarriers(*sampler,sampler->base))if(c.id==a.carrier)slot=mod::vehicleload::slotOf(*sampler,c,a.slot);
            std::ostringstream o;o<<"LOAD record "<<a.index<<" carrier "<<a.carrier<<" slot "<<int(a.slot);
            if(!slot){note((o.str()+": the carrier or its slot is gone, left beside it\n").c_str());return;}
            if(!native->fits(mod::vehicleload::recordAddress(m,a.index),slot)){note((o.str()+": does not fit (the game's own test), left beside it\n").c_str());return;}
            native->queue(mod::vehicleload::request(a.index,a.carrier,a.slot));note((o.str()+": load asked\n").c_str());};
#else
        loadFind=[this](mod::vehicleload::Dest d,const std::array<double,3>& place)->std::optional<mod::vehicleload::Own>{
            if(auto c=mod::vehicleload::own(d,place,fakeCarriers))return mod::vehicleload::Own{c->at,c->id,c->slot};
            return std::nullopt;};
        loadedOn=[this](uint32_t index)->std::optional<uint32_t>{
#ifdef MOD_MUTANT_VEHICLELOAD_GROUP
            (void)index;if(!fakeCarriers.empty())return fakeCarriers.front().id;   // the mutant: never reads the record
#endif
            auto f=fakeOnto.find(index);if(f==fakeOnto.end())return std::nullopt;return f->second;};
        loadAct=[this](const mod::vehicleload::Act& a){
            if(fakeFull.count(a.carrier))return;
            for(auto& c:fakeCarriers)if(c.id==a.carrier&&c.slot==a.slot)for(auto& r:fakeHand)if(r.index==a.index){fakeOnto[a.index]=a.carrier;r.state=8u<<8|mod::cargo::SharedKind;}};
#endif
        loadDesk=std::make_unique<mod::vehicleload::Desk>(config.playerId,mod::handover::hex(nonce()).substr(6)+"v");
        note(("LOAD on: "+keyName(config.handoverKey)+" next to another player's vehicle or floating carrier loads the cargo held onto it\n").c_str());
    }
    void tickGroupHandover(uint64_t now){
        if(!config.groupHandover||!crowd||!sampler)return;
        if(!handDesk){
            auto at=serverAt();if(!at)return;
#ifndef MOD_FAKE_NETWORK
            if(!cargoGive||!cargoDelete||!cargoCreate||!cargoManagerSlot){
                if(!handNoted){handNoted=true;note("HANDOVER unavailable: the game's cargo calls were not found\n");}
                return;}
            handRecords=[this](bool full){
                uint64_t manager=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager)return std::vector<mod::cargo::Record>{};
                auto r=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,full?mod::cargo::MaxRecords:handLimit);if(full&&!r.empty())handLimit=mod::cargo::scanLimit(r);
                return r;};
            handCarried=[this]()->std::optional<std::vector<mod::carry::Item>>{
                auto anchor=anchorNow();uint64_t manager=0;
                if(!anchor.entity||!sampler->read(cargoManagerSlot,&manager,8)||!manager)return std::nullopt;
                return mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager);};
            handRemove=[this](uint32_t index){cargoDelete(index);};
            handGive=[this](uint32_t hash){cargoGive(hash);};
            handDrop=[this](uint32_t hash,const std::array<double,3>& p){mod::puppet::Transform t;t.position=p;t.rotation={1,0,0,0,1,0,0,0,1};cargoCreate(hash,t);};
#else
            handRecords=[this](bool){return fakeHand;};
            // The fake porter's carrier: what mod_test_hand_set put in a slot, in its order (the last on top), else nothing
            // readable (the records alone, as before).
            handCarried=[this]()->std::optional<std::vector<mod::carry::Item>>{
                if(fakeHandSlots.empty())return std::nullopt;
                std::vector<mod::carry::Item> v;uint8_t level=0;
                for(auto& x:fakeHand){if(mod::cargo::location(x)!=mod::cargo::OnPorter)continue;auto s=fakeHandSlots.find(x.index);
                    mod::carry::Item i;i.hash=x.hash;i.index=x.index;i.slot=s==fakeHandSlots.end()?1:s->second;i.level=level++;v.push_back(i);}
                return v;};
            handRemove=[this](uint32_t index){for(auto it=fakeHand.begin();it!=fakeHand.end();++it)if(it->index==index){fakeHand.erase(it);break;}};
            handGive=[this](uint32_t hash){mod::cargo::Record r;r.index=fakeHandNext++;r.hash=hash;r.state=uint32_t(mod::cargo::OnPorter)<<8|mod::cargo::SharedKind;fakeHand.push_back(r);};
            handDrop=[this](uint32_t hash,const std::array<double,3>& p){mod::cargo::Record r;r.index=fakeHandNext++;r.hash=hash;r.position=p;r.state=uint32_t(mod::cargo::InWorld)<<8|mod::cargo::SharedKind;fakeHand.push_back(r);};
#endif
            const std::string target=at->base+"/coop/handover",token=config.strandToken,relay=mod::handover::hex(config.playerId);
            const uint32_t address=at->address;const uint16_t port=at->port;
            handCourier=std::make_unique<mod::handover::Courier>(
                [=]{auto r=mod::strand::get(address,port,target+"?relay="+relay,token,mod::strand::ConnectMs);return mod::handover::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::handover::Result{r.status,r.body};});
            handDesk=std::make_unique<mod::handover::Desk>(config.playerId,mod::handover::hex(nonce()).substr(6)+"n");
            note(("HANDOVER on: "+keyName(config.handoverKey)+" hands the cargo held to the nearest player within 4 m, or takes what one offers\n").c_str());
        }
        if(config.groupLoad&&!loadDesk)setupLoad();
        if(localVehicle.riding&&localVehicle.entity)loadRidden=localVehicle.entity;
        for(auto& r:handCourier->replies()){if(r.say.dest.empty())handDesk->answered(r,now);else if(loadDesk)loadDesk->answered(r,now);}
        for(auto& a:handCourier->reads()){handDesk->read(a,now);if(loadDesk)loadDesk->read(a,now);}
        handCourier->quick(handDesk->busy()||(loadDesk&&loadDesk->busy()));
        // Nothing is done to the game while it is not in play: the answers and reads wait in the Desk.
        if(!cache.available||cache.gated||inEvent)return;
        auto game=[](const std::array<double,3>& a){return std::array<double,3>{a[0],a[2],a[1]};};   // the core's State axes -> game axes
        const auto here=game(cache.local.position);
        auto handle=[&](mod::handover::Step st){
            for(auto& l:st.log)note((l+"\n").c_str());
            for(auto& l:st.lines)handoverLines.push_back(l);
            for(auto& a:st.act){
#ifndef MOD_MUTANT_HANDOVER_GROUP
                if(a.kind==mod::handover::Act::Remove)handRemove(a.index);
#else
                if(a.kind==mod::handover::Act::Remove){}   // the mutant: the giver's game never takes the item out
#endif
                else if(a.kind==mod::handover::Act::Give)handGive(a.hash);
                else handDrop(a.hash,here);}
            handCourier->send(std::move(st.say));};
        auto handleLoad=[&](mod::vehicleload::Step st){
            for(auto& l:st.log)note((l+"\n").c_str());
            for(auto& l:st.lines)handoverLines.push_back(l);
            for(auto& a:st.act){
                if(a.kind==mod::vehicleload::Act::Remove)handRemove(a.index);
                else if(a.kind==mod::vehicleload::Act::Load)loadAct(a);
                else handDrop(a.hash,a.at);}   // Drop (back at the giver's feet), Make (beside the owner's vehicle)
            handCourier->send(std::move(st.say));};
        const bool handPressed=handKeyShared()?handKeyNow==mod::carryplayer::KeyOwner::Handover   // routeHandKey: H shared with carrying
                                              :handEdge.pressed(keyFree(config.handoverKey)&&modKey(config.handoverKey),now);
        if(handPressed){
            std::vector<mod::handover::Near> nearby;
            for(auto& o:othersShown)nearby.push_back({o.id,game(o.render.state.position),o.visible,o.name});
            // His own gear: its case type from the item's list entry (cargo.h), read now for the records on him.
            auto records=handSeen;
#ifndef MOD_FAKE_NETWORK
            for(auto& r:records)if(mod::cargo::location(r)==mod::cargo::OnPorter&&mod::cargo::kind(r)==mod::cargo::PrivateKind&&r.def){
                uint8_t c=0;if(sampler->read(r.def+mod::cargo::CaseTypeInItem,&c,1))r.caseType=c;}
#endif
            auto choice=mod::handover::choose(handCarried(),records);
            if(choice.gear){uint8_t c=mod::cargo::NoCase;for(auto& r:records)if(r.index==choice.index)c=r.caseType;
                note(("HANDOVER gear chosen: item "+std::to_string(choice.hash)+" record "+std::to_string(choice.index)+" case type "+std::to_string(c)+"\n").c_str());}
            // The key's target: an offer shown or his own hand-over first; else his load offer, or a vehicle he stands next
            // to (cargo only: gear goes to a player); else the nearest player (the hand-over).
            std::optional<mod::vehicleload::Target> aimed;
            const bool loadable=loadDesk&&!handDesk->keyBusy()&&!choice.gear;
            if(loadable)aimed=mod::vehicleload::aim(here,loadTargets());
            if(loadable&&(aimed||loadDesk->offerOpen()))
                handleLoad(loadDesk->press(choice,aimed,here,int64_t(gameArea),now));
            else handle(handDesk->press(choice,mod::handover::nearest(here,nearby),here,int64_t(gameArea),now));}
        if(now-handReadAt<250)return;
        handReadAt=now;const bool full=!handFullAt||now-handFullAt>=mod::activeTimers().cargoFullScanMs;if(full)handFullAt=now;
        handSeen=handRecords(full);
        handle(handDesk->step(handSeen,here,int64_t(gameArea),now));
        if(loadDesk)handleLoad(loadDesk->step(handSeen,here,int64_t(gameArea),loadFind,loadedOn,now));
    }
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
    void tickParked(uint64_t now){
        if(!config.parkedVehicles||config.strandToken.empty()||config.onlineServer.empty()||!sampler)return;
        if(!parkedTried){parkedTried=true;
#ifdef MOD_FAKE_NETWORK
            parkedApi=fakeParkedApi();
#else
            try{parkedApi=mod::parked::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("PARKED unavailable: ")+e.what()+"\n").c_str());}
#endif
        }
        if(!parkedApi)return;
        if(!parkedCourier){
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+"/coop/vehicles",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            parkedPlan=std::make_unique<mod::parked::Plan>();
            parkedCourier=std::make_unique<mod::parked::Courier>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::parked::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::parked::Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            note("PARKED on: vehicles this porter leaves are shared through the server, the others' stand here\n");
        }
        for(auto& a:parkedCourier->answered()){
            auto backs=parkedPlan->answered(a.local,a.id);parkedBacks+=backs.size();parkedCourier->send(std::move(backs));
            note(("PARKED left vehicle "+std::to_string(a.local)+(a.id.empty()?" refused by the server: it stays in this world only":" is "+a.id+" on the server")+"\n").c_str());}
        for(auto& r:parkedCourier->reads()){parkedPlan->take(r);++parkedReads;}
        if(now-parkedAt<250)return;
        parkedAt=now;
        auto anchor=anchorNow();
        if(anchor.entity!=parkedPorter){if(parkedPorter)parkedPlan->forget();parkedPorter=anchor.entity;}
        if(!anchor.entity||cache.gated||inEvent)return;   // a game event or no porter: nothing made, removed or concluded
        mod::parked::Seen seen;seen.porterKnown=anchor.pose.available;seen.porter=anchor.pose.position;seen.area=gameArea;seen.me=config.playerId;
#ifdef MOD_FAKE_NETWORK
        seen.rideKnown=true;seen.riding=fakeRiding;
#else
        seen.rideKnown=localVehicle.at+1500>now;seen.riding=localVehicle.riding?localVehicle.entity:0;   // a stale read concludes nothing
#endif
        if(seen.riding)if(auto w=parkedApi->where(seen.riding)){seen.kind=w->kind;seen.look=w->look;}
        for(auto e:parkedPlan->wanted())if(auto w=parkedApi->where(e))seen.own[e]=w->at;
        seen.copies=parkedApi->copies();
        // Debug requests have their own lifetime, outside the server planner.
        for(auto it=seen.copies.begin();it!=seen.copies.end();)if(it->first.compare(0,7,"ydebug-")==0)it=seen.copies.erase(it);else ++it;
        auto step=parkedPlan->step(seen,now);
        for(auto& n:step.notes)note((n+"\n").c_str());
        for(auto& say:step.say){if(say.op==mod::parked::Op::Park)++parkedParks;else if(say.op==mod::parked::Op::Take)++parkedTakes;else ++parkedBacks;}
        parkedCourier->send(std::move(step.say));
        for(auto& v:step.make){
            std::set<uint64_t> before;if(config.puppetProbe&&parkedApi->unitActors)for(auto& a:parkedApi->unitActors(v.kind))before.insert(a.actor);
            const bool asked=parkedApi->spawn(v);if(asked)++parkedMade;
            if(asked&&config.puppetProbe){
                if(vehicleBodyPorter!=anchor.entity)vehicleBodyRequests.clear();
                vehicleBodyPorter=anchor.entity;vehicleBodyRequests.push_back({mod::vehiclebody::Probe(v,std::move(before),now),false});}
            std::ostringstream o;o<<"PARKED "<<(asked?"asked the game for":"could not ask for")<<" another player's "<<(v.kind==1?"bike ":"truck ")<<v.id<<" at "<<v.at.position[0]<<","<<v.at.position[1]<<","<<v.at.position[2]<<"\n";note(o.str().c_str());}
        for(auto& id:step.remove)if(parkedApi->remove(id))++parkedRemoved;
        if(fleet)for(auto id:step.hide)fleet->hide(id,now);
    }
    // --- Other players' vehicles in group play (othervehicles.h): with others_vehicles, each other player drawn here
    // who rides has his truck or bike under him; the passenger key gets on and off the nearest one being driven.
    std::unique_ptr<mod::othervehicles::Fleet> fleet;uint64_t fleetPorter=0,groupRideId=0,riderNotedAt=0;bool fleetNoted=false;
    mod::passenger::Ridden ridden;   // the vehicle ridden in group play, as last seen: where a rider let go is set down
    void tickOtherVehicles(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        if(!config.othersVehicles||!sampler)return;
        if(!fleet){
            fleet=std::make_unique<mod::othervehicles::Fleet>([this]()->std::optional<mod::ride::Api>{
#ifdef MOD_FAKE_NETWORK
                return fakeVehicleApi();
#else
                try{return mod::ride::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("VEHICLES pool unavailable: ")+e.what()+"\n").c_str());return std::nullopt;}
#endif
            },[this](const std::string& row){note(row.c_str());});
            note("VEHICLES on: other players' trucks and bikes are shown here\n");}
        if(anchor.entity!=fleetPorter){if(fleetPorter)fleet->forget("world changed");fleetPorter=anchor.entity;if(rider.riding())rider.forget();groupRideId=0;riderSeated=false;riderHeight.reset();heldSeat.reset();ridden.clear();}
        std::vector<mod::othervehicles::Seen> seen;
        for(auto& s:othersShown){
            mod::othervehicles::Seen v;v.id=s.id;v.visible=s.visible&&s.render.visible;const auto& st=s.render.state;v.kind=st.vehicle;
            if(v.kind){v.at=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);v.look={st.vehicleVariant,st.vehicleLook};}
            seen.push_back(v);}
        fleet->tick(now,!event&&anchor.entity,seen);
        tickGroupPassenger(anchor,event,now);
        tickSolidVehicles(anchor,event,now);
    }
    // Other players' vehicles are solid for this porter (othervehicles.h keepOut, push): on foot he is kept out of their
    // boxes; driving his own (vehicle_push) his vehicle is moved out of the one it runs into, with the game's entity
    // placement (Entity_ExportedPlaceOnWorldTransform 0x2361c00, no ground placement): game_offsets.md "Solid vehicles".
    void tickSolidVehicles(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        if(!fleet||!anchor.entity||event||!sampler)return;
        // Read now, not the tick's start: a set-down or a move back to the seat may have moved him this tick.
        const auto pose=mod::puppet::readEntityPose(*sampler,anchor.entity);if(!pose.available)return;
        const auto here=mod::puppet::transform(pose);riderHere=here.position;
        const auto vs=fleet->vehicles();if(vs.empty())return;
#ifndef MOD_MUTANT_OTHERS_VEHICLES_GHOSTS
        if(!rider.riding()&&!localVehicle.riding&&!cache.local.vehicle)
            if(auto out=mod::othervehicles::keepOut(vs,here.position)){
                auto t=here;t.position=*out;
                if(movePorter(t,false)){++rideCount.keptOut;if(now>=keptOutOthersAt+10000){keptOutOthersAt=now;note("PASSENGER kept out of another player's vehicle\n");}}}
#endif
        if(!config.vehiclePush||!localVehicle.riding||!localVehicle.entity||localVehicle.at+1500<=now)return;
        mod::ride::Transform own;own.position=localVehicle.position;own.rotation=localVehicle.rotation;
        auto m=mod::othervehicles::push(vs,own,localVehicle.kind);if(!m)return;
        if(!placeVehicleTried){placeVehicleTried=true;placeVehicle=vehiclePlacer();if(!placeVehicle)note("VEHICLES push unavailable: the game's entity placement differs\n");}
        if(!placeVehicle)return;
        auto t=own;t.position[0]+=(*m)[0];t.position[1]+=(*m)[1];
        if(placeVehicle(localVehicle.entity,t)){++rideCount.pushes;localVehicle.position=t.position;
            if(now>=pushedAt+2000){pushedAt=now;std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"VEHICLES this porter's vehicle pushed out of another player's by "<<std::hypot((*m)[0],(*m)[1])<<" m\n";note(o.str().c_str());}}
        else ++rideCount.pushRefused;
    }
    // This porter's own vehicle put at a transform: the game's entity placement without ground placement (the entity
    // tree, its seated porter included, and its physics bodies go with it: MsgEntityTeleported). Checked code; the
    // vehicle's class is one of the three player vehicles. The fake world moves its porter (his vehicle is under him).
    std::function<bool(uint64_t,const mod::puppet::Transform&)> vehiclePlacer(){
#ifdef MOD_FAKE_NETWORK
        return [this](uint64_t,const mod::puppet::Transform& t){fakePlace(t,false);return true;};
#elif defined(_WIN32)
        auto same=[this](uint64_t rva,std::initializer_list<uint8_t> want){std::vector<uint8_t> got(want.size());return sampler->read(sampler->base+rva,got.data(),got.size())&&std::equal(want.begin(),want.end(),got.begin());};
        if(!same(0x2361c00,{0x48,0x85,0xc9,0x74,0x08,0x45,0x33,0xc9,0xe9,0x03,0x84,0xff,0xff})||!same(0x235a010,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x48,0x89,0x70,0x20,0x55,0x57,0x41,0x56}))return {};
        return [this](uint64_t vehicle,const mod::puppet::Transform& t){
            uint64_t vt=0;if(!sampler->read(vehicle,&vt,8))return false;
            const uint64_t b=sampler->base;if(vt!=b+0x3e25db8&&vt!=b+0x3e26790&&vt!=b+0x3e274d8)return false;   // motorbike, truck, speed car
            for(double x:t.position)if(!std::isfinite(x))return false;
            alignas(16) mod::puppet::Transform copy=t;
            reinterpret_cast<void(*)(uint64_t,const mod::puppet::Transform*,bool)>(b+0x2361c00)(vehicle,&copy,false);
            return true;};
#else
        return {};
#endif
    }
    // The floating carriers other players tow (carts.h): one display per player, from his samples, at his body.
    std::map<uint64_t,mod::carts::Display> otherCarts;size_t groupCartsNoted=0,otherCartsNoted=0;uint64_t otherCartsSummaryAt=0;
    // Towing: the passenger key while this porter drives a truck or bike hooks his nearest floating carrier within
    // TowReach of the vehicle to it, with the game's one link routine (0x265a260(cart, puller, false), as Attach Carrier
    // calls it; live 2026-11-20: linked to the truck it reads mode 2 and the truck's id as puller, and follows it as
    // driven); pressed again by a towed one (mode 2), it is let go (puller 0). Never a cart drawn for another player.
    static constexpr double TowReach=8;
    mod::marker::KeyEdge towEdge;
    void tickTow(uint64_t now){
        if(!config.passengerKey||!localVehicle.riding)return;   // only while this porter drives: on foot the key is the passenger's
        if(towEdge.pressed(modKey(config.passengerKey),now))towWhileDriving();
    }
    bool towWhileDriving(){
        if(!localVehicle.riding||!localVehicle.entity||!sampler)return false;
#ifdef _WIN32
        static const uint8_t want[14]={0x40,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0x48,0x8b,0xf1};uint8_t got[14]{};
        if(!sampler->read(sampler->base+0x265a260,got,14)||std::memcmp(got,want,14)){note("TOW unavailable: the link routine differs\n");return true;}
        auto shown=otherCartIds();for(auto id:cartDisplay.ids())shown.insert(id);
        const mod::carts::Cart* best=nullptr;double bestD=TowReach;auto all=mod::carts::read(*sampler,sampler->base);const auto& v=localVehicle.position;
        for(auto& c:all){if(!c.entity||shown.count(c.id))continue;double d=std::hypot(c.position[0]-v[0],c.position[1]-v[1],c.position[2]-v[2]);if(d<=bestD){bestD=d;best=&c;}}
        if(!best){note("TOW no floating carrier of yours within 8 m of the vehicle\n");return true;}
        uint32_t mode=0;sampler->read(best->entity+0x698,&mode,4);
        const bool letGo=mode==2;
        reinterpret_cast<void(*)(uint64_t,uint64_t,bool)>(sampler->base+0x265a260)(best->entity,letGo?0:localVehicle.entity,false);
        uint32_t after=0,puller=0;sampler->read(best->entity+0x698,&after,4);sampler->read(best->entity+0x77c,&puller,4);
        std::ostringstream o;o<<"TOW "<<(letGo?"let go":"hooked")<<" floating carrier "<<best->id<<" at "<<std::fixed<<std::setprecision(1)<<bestD<<" m: mode "<<mode<<" -> "<<after<<" puller 0x"<<std::hex<<puller<<"\n";note(o.str().c_str());
        return true;
#else
        return false;
#endif
    }
    std::set<uint32_t> otherCartIds() const {std::set<uint32_t> ids;for(auto& d:otherCarts)for(auto id:d.second.ids())ids.insert(id);return ids;}
    void tickOtherCarts(bool event,uint64_t now){
        if(!config.othersCarts||!sampler)return;
#ifdef _WIN32
        if(!cartTried){cartTried=true;try{cartApi=mod::carts::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("CART unavailable: ")+e.what()+"\n").c_str());}}
#endif
        if(!cartApi)return;
        // A copy this porter attached is the other player's, not his: it goes (made again at its owner).
        {auto shown=otherCartIds();if(!shown.empty())for(auto& c:mod::carts::read(*sampler,sampler->base))if(c.attached&&shown.count(c.id)){cartApi->remove(c.id);note("CART this porter took another player's cart: removed, made again at him\n");}}
        std::set<uint64_t> here;size_t withAnimation=0,cartsSent=0;
        for(auto& s:othersShown){
            std::vector<mod::carts::Place> places;
            if(s.animation){++withAnimation;cartsSent+=s.animation->animation.cartCount;}
            if(!event&&s.visible&&s.render.visible&&s.animation){
                auto body=mod::puppet::fromState(s.render.state.position,s.render.state.yaw).position;
                for(size_t i=0;i<s.animation->animation.cartCount;++i)places.push_back(mod::carts::place(s.animation->animation.carts[i],body));}
            if(places.empty()&&!otherCarts.count(s.id))continue;
            here.insert(s.id);otherCarts[s.id].show(places,*cartApi,now);}
        for(auto it=otherCarts.begin();it!=otherCarts.end();){
            if(!here.count(it->first)||!it->second.count()){it->second.clear(*cartApi);it=otherCarts.erase(it);}else ++it;}
        if(now>=otherCartsSummaryAt+60000){otherCartsSummaryAt=now;std::ostringstream o;o<<"CART others: "<<othersShown.size()<<" drawn, "<<withAnimation<<" with animation, "<<cartsSent<<" carts in their samples\n";note(o.str().c_str());}
        size_t n=0;for(auto& d:otherCarts)n+=d.second.count();
        if(n!=otherCartsNoted){otherCartsNoted=n;note(("CART other players' floating carriers here: "+std::to_string(n)+"\n").c_str());}
    }
    // Riding along on another player's truck or bike (passenger.h), as on the partner's.
    void tickGroupPassenger(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        heldPorter=anchor.entity;
        if(!config.passengerKey||!fleet||!anchor.entity)return;
        if(!passengerTried){passengerTried=true;
#ifndef MOD_FAKE_NETWORK
            try{passengerApi=mod::passenger::nativeApi(*sampler);note("PASSENGER ready: the passenger key gets on and off another player's truck or bike\n");}catch(const std::exception& e){note((std::string("PASSENGER unavailable: ")+e.what()+"\n").c_str());}
#ifdef _WIN32
            try{rideTeleport=mod::join::nativeTeleport(*sampler);}catch(const std::exception&){}
#endif
#else
            passengerApi=fakePassengerApi();rideTeleport=[](uint64_t,const mod::puppet::Transform&){};   // the fake world's (movePorter)
#endif
            if(config.riderPose&&!passengerApi.seated)note("PASSENGER rider pose unavailable: the game's riding setters differ\n");
        }
#ifdef MOD_FAKE_NETWORK
        fakeMoverStep();
#endif
        if(!passengerApi.attach)return;
        auto here=anchor.pose.available?std::optional<mod::puppet::Transform>(mod::puppet::transform(anchor.pose)):std::nullopt;
        std::vector<mod::othervehicles::Candidate> cs;
        // Where each one is: where it was last put (the mover's playback target; the entity's own pose lags it by tens of
        // metres while it is driven: live), else its entity's pose.
        std::map<uint64_t,mod::puppet::Transform> placed;
        for(auto& v:fleet->vehicles()){
            mod::puppet::Transform t;t.position=v.at.position;t.rotation=v.at.rotation;
            if(t.position==std::array<double,3>{}){auto p=mod::puppet::readEntityPose(*sampler,v.entity);if(!p.available)continue;t=mod::puppet::transform(p);}
            placed[v.entity]=t;cs.push_back({v.id*16+v.kind,v.entity,v.kind,v.driven,t.position});}
        // The floating carriers other players tow, shown here: each one a place to stand on while he pulls it.
        if(!otherCarts.empty())for(auto& c:mod::carts::read(*sampler,sampler->base))for(auto& d:otherCarts)if(d.second.ids().count(c.id)&&c.entity)
            {auto p=d.second.placed(c.id);mod::puppet::Transform t;t.position=p?p->position:c.position;t.rotation=p?p->rotation:c.rotation;placed[c.entity]=t;
             cs.push_back({d.first*16+mod::passenger::CartKind,c.entity,mod::passenger::CartKind,true,t.position});}
        auto chosen=here?mod::othervehicles::choose(cs,here->position,rider.riding()?1e9:mod::passenger::Reach,rider.riding()?groupRideId:0):std::nullopt;
        mod::passenger::Look l;
        l.permitted=!event&&(rider.riding()||!cache.local.vehicle);
        auto seat=chosen?mod::passenger::seat(chosen->kind,config.riderPose):std::nullopt;
        l.partnerInTruck=chosen&&seat;l.truck=l.partnerInTruck?chosen->entity:0;
        std::optional<mod::puppet::Transform> at;
        if(chosen){if(placed.count(chosen->entity))at=placed[chosen->entity];else{auto p=mod::puppet::readEntityPose(*sampler,chosen->entity);if(p.available)at=mod::puppet::transform(p);}}
        if(here&&at){double dx=here->position[0]-at->position[0],dy=here->position[1]-at->position[1];l.distance=std::sqrt(dx*dx+dy*dy);}   // across the ground, as the choice is; the height is board's (below)
        l.key=passengerEdge.pressed(modKey(config.passengerKey),now);
        if(l.key&&localVehicle.riding)l.key=false;   // driving: the key tows (tickTow)
        l.mover=passengerApi.state(anchor.entity);
        // From above or below the seat (a roof, a ledge): moved to the vehicle first, or refused (passenger.h board).
        auto boarding=mod::passenger::Board::Hold;std::optional<mod::puppet::Transform> boardTo;
        if(l.key&&!rider.riding()&&seat&&at&&here){
            // Measured from the vehicle's own height (its wheels' ground), not the seat's: the cab seat is 1.94 m up.
            const auto s=*at;
            boarding=mod::passenger::board(here->position[2],s.position[2],bool(rideTeleport));
            if(boarding==mod::passenger::Board::Refuse&&l.permitted&&l.distance<=mod::passenger::Reach&&l.mover==mod::passenger::Free){l.key=false;
                std::ostringstream o;o<<"PASSENGER key: not now ("<<std::fixed<<std::setprecision(1)<<here->position[2]-s.position[2]<<" m above the vehicle: "
                    <<(rideTeleport?"further than "+std::to_string(int(mod::passenger::SeatClimb))+" m":std::string("the move to it is unavailable"))<<")\n";note(o.str().c_str());}
            if(boarding==mod::passenger::Board::MoveFirst)boardTo=mod::passenger::boardPlace(*at,chosen->kind,*seat,here);}
        if(l.key&&!rider.riding()&&!(l.permitted&&l.partnerInTruck&&l.distance<=mod::passenger::Reach&&l.mover==mod::passenger::Free)){
            std::ostringstream o;o<<"PASSENGER key: not now (permitted "<<l.permitted<<", a driven truck or bike near "<<l.partnerInTruck<<", distance "<<l.distance<<" m, mover "<<int(l.mover)<<"; "<<cs.size()<<" candidates";
            for(auto& c:cs)o<<" | "<<c.id<<" kind "<<int(c.kind)<<" driven "<<c.driven<<" at "<<int(c.at[0])<<","<<int(c.at[1])<<","<<int(c.at[2]);
            if(here)o<<"; porter at "<<int(here->position[0])<<","<<int(here->position[1])<<","<<int(here->position[2]);else o<<"; porter not read";
            o<<")\n";note(o.str().c_str());}
        switch(rider.tick(l)){
            case mod::passenger::Do::GetOn:{
                if(boardTo&&rideTeleport){   // the game's teleport with its ground placement (a dismount first), then the hold
                    auto porter=mod::join::readPorter(*sampler);
                    try{if(porter.readable){rideTeleport(porter.player,*boardTo);std::ostringstream o;o<<"PASSENGER moved to the vehicle first ("<<std::fixed<<std::setprecision(1)
                        <<here->position[2]-at->position[2]<<" m above the vehicle) to "<<boardTo->position[0]<<","<<boardTo->position[1]<<","<<boardTo->position[2]<<"\n";note(o.str().c_str());}}
                    catch(const std::exception& e){note((std::string("PASSENGER move to the vehicle failed: ")+e.what()+"\n").c_str());}}
                if(seat&&(seat->place?(at&&passengerApi.hold(anchor.entity,mod::passenger::seatPlace(*at,*seat))):passengerApi.attach(anchor.entity,rider.truck(),*seat))){if(seat->place)heldSeat=*seat;}
                if(seat&&passengerApi.state(anchor.entity)!=mod::passenger::Free){groupRideId=chosen->id;if(at)ridden.see(*at,chosen->kind);riderHeight.reset();note(("PASSENGER on player "+std::to_string(chosen->id/16)+(chosen->kind==ds::Truck?"'s truck\n":chosen->kind==mod::passenger::CartKind?"'s floating carrier\n":"'s bike\n")).c_str());seatRider(anchor.entity,chosen->kind);}
                else{rider.forget();ridden.clear();note("PASSENGER refused by the game\n");}
                break;}
            case mod::passenger::Do::GetOff:{
                heldSeat.reset();passengerApi.release(anchor.entity);groupRideId=0;standRider(anchor.entity);
                // Set down beside the vehicle (where it is now, else where it last was: a game event or the fleet may
                // have taken it this tick) on the ground, never where he hung: held up high he would fall from there.
                if(!at&&ridden.vehicle(at))note("PASSENGER set down beside the vehicle's last place\n");
                if(rideTeleport)setDownBeside(ridden.vehicle(at),ridden.kind(),here,anchor.entity);
                else note("PASSENGER set-down unavailable: no teleport\n");
                ridden.clear();
                note(("PASSENGER off: "+rider.why()+"\n").c_str());break;}
            default:break;
        }
        if(rider.riding()&&at)ridden.see(*at,chosen->kind);
        if(!rider.riding()){heldSeat.reset();ridden.clear();standRider(anchor.entity);}
        if(rider.riding()&&here&&now>=riderNotedAt+2000){riderNotedAt=now;std::ostringstream o;o<<"PASSENGER riding at "<<here->position[0]<<","<<here->position[1]<<","<<here->position[2];
            if(heldSeat)o<<" seat at "<<seatTarget[0]<<","<<seatTarget[1]<<","<<seatTarget[2]<<(seatMoved?" (held there)":" (not held: the game's hold is off)");o<<"\n";note(o.str().c_str());}
        movePassenger();
        keepSeatHeight(anchor,here,at,chosen?chosen->kind:ridden.kind(),l.mover,now);
    }
    // --- Offering the existing strand (offer_strand.h): opt-in `offer_strand`. While the game is signed in to the server
    // the config names and that server says this player's older strand may be offered (its notices answer, read with
    // the notice token below), the construction records he built that the game uploads are asked for, one at a time,
    // through the game's own upload call on the game thread: an empty online id with 0x2c9ed40, an id of the original
    // service with the uploader's re-create. The code and the uploader are checked before every call.
    mod::offer_strand::Offerer offerer;std::function<bool(uint64_t,bool)> offerAsk;bool offerTried=false;
    void tickOffer(uint64_t now) {
        if(!config.offerStrand)return;
        // Without strand_notices the token's reads are for the server's word only: their lines are not told.
        if(strandPoller&&!config.strandNotices){for(auto& row:strandPoller->logs())note(row.c_str());
#ifndef MOD_MUTANT_OFFER_LINES
            strandPoller->lines();
#endif
        }
        const std::string old=strandPoller?strandPoller->offerOld():std::string();
        bool on=sampler&&mod::offer_strand::active(config.offerStrand,!config.onlineServer.empty(),onlineSeen.signedIn(),old);
        if(on&&!offerTried){
            offerTried=true;
#ifdef _WIN32
            try{offerAsk=mod::offer_strand::nativeAsk(*sampler);note("OFFER the game's upload call and re-create queue are this build's\n");}
            catch(const std::exception& e){note((std::string("OFFER unavailable: ")+e.what()+"\n").c_str());}
#else
            note("OFFER unavailable: the game's upload call is Windows only\n");
#endif
        }
        if(!offerAsk)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
        mod::offer_strand::Offerer::Calls calls;
        calls.scan=[this]{return mod::own_strand::readStructures(*sampler,sampler->base,imageSize,mod::offer_strand::select());};
        calls.ask=offerAsk;
        calls.queued=[this](uint64_t object,bool again){return mod::offer_strand::queued(*sampler,mod::offer_strand::uploader(*sampler),object,again);};
        for(auto& line:offerer.step(on,poseAvailable&&!inEvent,now,calls))note(line.c_str());
    }
    // --- What the game is told about this player's builds on the server (strand_notices.h): opt-in `strand_notices`.
    // The server's API is read on a thread of its own with the notice token the launcher took (`strand_token`); its
    // lines go into the notices' queue below. With `offer_strand` alone it is read for the server's word on his older
    // strand only (tickOffer), and nothing is told.
    std::unique_ptr<mod::strand::Poller> strandPoller;
    void strandStart() {
#ifndef MOD_MUTANT_STRAND_OFF
        if(!config.strandNotices&&!config.offerStrand)return;
#else
        if(config.onlineServer.empty())return;   // the mutant: every game with a server reads, whatever its config says
#endif
        const std::string& url=config.onlineServer;const size_t colon=url.find(':',7),slash=url.find('/',7);
        auto address=mod::peerAddress(url.substr(7,colon-7));if(!address||colon==std::string::npos||slash==std::string::npos)return;   // checked by the config
        const uint16_t port=uint16_t(std::stoul(url.substr(colon+1,slash-colon-1)));const std::string token=config.strandToken;
        const std::string base=mod::serverApiBase(url).value_or(std::string());
        strandPoller=std::make_unique<mod::strand::Poller>(base,[a=*address,port,token](const std::string& target){return mod::strand::get(a,port,target,token,mod::strand::ConnectMs);});
        note(config.strandNotices?"STRAND notices on: this player's builds on the server are read every 5 s\n":"STRAND read on: the server's word on this player's older strand is read every 5 s (offer_strand)\n");
    }
    // --- Lost cargo notices (lostcargo.h): opt-in `lost_cargo_notices`. The game shares lost cargo through the server by
    // itself; this reads, on a thread of its own with the same notice token, which of this player's lost cargo other
    // players delivered, and its lines go into the notices' queue as the strand's do.
    std::unique_ptr<mod::lostcargo::Reader> lostReader;
    void lostStart() {
        if(!config.lostCargoNotices)return;
        const std::string& url=config.onlineServer;const size_t colon=url.find(':',7),slash=url.find('/',7);
        auto address=mod::peerAddress(url.substr(7,colon-7));if(!address||colon==std::string::npos||slash==std::string::npos)return;   // checked by the config
        const uint16_t port=uint16_t(std::stoul(url.substr(colon+1,slash-colon-1)));const std::string token=config.strandToken;
        lostReader=std::make_unique<mod::lostcargo::Reader>(mod::serverApiBase(url).value_or(std::string()),[a=*address,port,token](const std::string& target){
            auto r=mod::strand::get(a,port,target,token,mod::strand::ConnectMs);return mod::lostcargo::Fetched{r.status,r.body};});
        note("LOST notices on: this player's lost cargo delivered by others is read every 10 s\n");
    }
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
    static std::string routeJson(const std::string& s){std::string o;for(unsigned char c:s)o+=char(c>=0x20&&c<0x7f&&c!='"'&&c!='\\'?c:'?');return o;}
    static std::u16string routeWide(const std::string& s){std::u16string w;for(unsigned char c:s)w+=char16_t(c>=0x20&&c<0x7f?c:'?');return w;}
    static std::string routeStamp(){
        std::time_t t=std::time(nullptr);std::tm utc{};
#ifdef _WIN32
        gmtime_s(&utc,&t);
#else
        gmtime_r(&t,&utc);
#endif
        char b[32];std::strftime(b,sizeof b,"%Y%m%d-%H%M%S",&utc);return b;}
    // The co-op data folder's routes\ (beside logs\: %LOCALAPPDATA%\DeathStrandingCoop for a player, a test copy's own
    // folder in the lab, $XDG_STATE_HOME/DeathStrandingCoop in the fake world). Never a path from the config.
    // Beside the mod's own files (the mod config's folder, redirect-data\mod): the proxy lets the mod write there; a folder
    // beside the logs is outside it (live 2026-11-18: "routes folder unavailable" in every game).
    std::filesystem::path modFolder;
    std::filesystem::path routesDir() const {return modFolder.empty()?modFolder:modFolder/"routes";}
    bool routeWrite(const std::string& name,const std::string& text){
        auto dir=routesDir();if(dir.empty())return false;
        std::error_code ec;std::filesystem::create_directories(dir,ec);
        auto file=dir/name;
#ifdef _WIN32
        HANDLE h=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)return false;
        DWORD n=0;bool ok=WriteFile(h,text.data(),DWORD(text.size()),&n,nullptr)&&n==text.size();CloseHandle(h);return ok;
#else
        int fd=::open(file.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);if(fd<0)return false;
        bool ok=::write(fd,text.data(),text.size())==ssize_t(text.size());::close(fd);return ok;
#endif
    }
    // Route lines reach the info log whether or not `notices` is on (group play has no partner notices): the first one
    // brings the info log up, without a partner (Notifier::partnerless).
    void routeSay(const std::string& line){routeTold=true;routeLines.push_back(routeWide(line));if(routeLines.size()>8)routeLines.erase(routeLines.begin());}
    void routeStart(){
        if(config.route.empty())return;
        std::string why;auto r=mod::route::decode(config.route,&why);
        if(!r)throw std::runtime_error("route: "+why);
        routeString=config.route;routeRun.emplace(*r);
        char id[16];std::snprintf(id,sizeof id,"%08x",mod::route::id(config.route));
        note(("ROUTE challenge \""+r->name+"\" by \""+r->author+"\": "+mod::route::rulesText(r->rules)+", "+std::to_string(r->points.size())+" points, "
              +std::to_string(long(std::lround(mod::route::length(r->points))))+" m (id "+id+")\n").c_str());
    }
    // The porter's carried cases, read at most twice a second (carry_visual.h: cargo slots only); nullopt: unreadable.
    std::optional<unsigned> routeCases(uint64_t now,bool fresh=false){
        if(!fresh&&now-routeCasesAt<500)return routeCasesSeen;
        routeCasesAt=now;std::optional<mod::carry::Summary> read;auto anchor=anchorNow();uint64_t manager=0;
        if(sampler&&anchor.entity&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            if(auto items=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager))read=mod::carry::summarise(*items);
#ifdef MOD_FAKE_NETWORK
        if(anchor.entity&&fakeCarried)read=*fakeCarried;
#endif
        if(!read){routeCasesSeen.reset();return routeCasesSeen;}
        unsigned n=0;for(auto& e:*read)n+=e.count;routeCasesSeen=n;return routeCasesSeen;
    }
    void routeAskTogether(uint64_t now,const mod::route::Point& at,bool pose){
        const auto& name=routeRun->route().name;const auto phase=routeRun->phase();
        if(routeOver||(phase!=mod::route::Phase::Away&&phase!=mod::route::Phase::Ready)){note("ROUTE start together not asked: the run is under way or over\n");routeSay(name+" is already under way.");return;}
        if(routeRun->held()){note("ROUTE start together not asked: a countdown runs\n");return;}
        if(!pose||phase!=mod::route::Phase::Ready){note("ROUTE start together not asked: not at the start\n");routeSay("Go to the start of "+name+" to start it together.");return;}
#ifndef MOD_MUTANT_ROUTE_TOGETHER
        const std::array<double,3> here{at.x,at.y,at.z};   // the core's State axes (y up), as route points
        if(!crowd->client().signal(ds::broadcast::SignalKind::RaceStart,mod::route::id(routeString),0,here,now)){
            note(crowd->client().online()?"ROUTE start together not asked: at most one signal every 500 ms\n":"ROUTE start together not asked: offline\n");
            routeSay("Not connected: the start together was not asked.");return;}
#endif
        routeAskedAt=now;note("ROUTE start together asked\n");routeSay("Starting "+name+" together...");}
    static_assert(mod::route::CountdownMs==ds::broadcast::RaceCountdownMs,"one countdown for the mod and the relay");
    void routeTakeTogether(uint64_t now){
        for(auto& n:takeGroupSignals(SignalQueue::Route)){
            const bool mine=n.source==config.playerId;const std::string who=mine?std::string("You"):(n.name.empty()?"player "+std::to_string(n.source):n.name);
            if(!routeRun||routeOver){note(("ROUTE start together from "+who+" ignored: no challenge to run\n").c_str());continue;}
            if(n.serial!=mod::route::id(routeString)){note(("ROUTE start together from "+who+" ignored: another challenge\n").c_str());continue;}
            if(routeCountdown.armed()||!routeRun->hold(now+mod::route::CountdownMs)){note(("ROUTE start together from "+who+" ignored: "+(routeCountdown.armed()?"a countdown runs":"the run is under way")+"\n").c_str());continue;}
            routeCountdown.arm(now+mod::route::CountdownMs,who);routeTogetherFrom=who;routeAskedAt=0;
            note(("ROUTE start together from "+who+": the run starts in "+std::to_string(mod::route::CountdownMs)+" ms\n").c_str());}
        if(routeAskedAt&&now-routeAskedAt>3000){routeAskedAt=0;note("ROUTE start together: no answer from the server\n");routeSay("No answer: this server cannot start challenges together.");}
    }
    void tickRoute(uint64_t now){
        const bool pose=cache.available&&!cache.gated;
#ifndef MOD_MUTANT_ROUTE_AXES
        const mod::route::Point at{cache.local.position[0],cache.local.position[1],cache.local.position[2]};   // presence axes: y up
#else
        const mod::route::Point at{cache.local.position[0],cache.local.position[2],cache.local.position[1]};   // the mutant: the game's axes (z up)
#endif
        // With route_together and a challenge to run in group play, K is the start key, not the recorder's.
        const bool startKey=config.routeTogether&&routeRun&&crowd&&!routeRecorder.on();
        if(startKey&&config.routeRecordKey&&routeEdge.pressed(modKey(config.routeRecordKey),now))routeAskTogether(now,at,pose);
        else if(!startKey&&config.routeRecordKey&&routeEdge.pressed(modKey(config.routeRecordKey),now)){
            if(editor&&editor->active()&&!editorDry&&!routeRecorder.on())strandboxEdit(editor->recording()?"rec stop":"rec start",now);   // Strandbox's line
            else if(!routeRecorder.on()){routeRecorder.start();if(pose)routeRecorder.sample(at,now);note("ROUTE recording started\n");routeSay("Recording a route. Press the key again to stop.");}
            else{
                if(pose)routeRecorder.sample(at,now);
                auto points=routeRecorder.stop();
                mod::route::Route r;r.name="Route "+routeStamp().substr(0,13);r.points=points;
                r.author=mod::route::nameText(config.nickname,mod::route::AuthorMax,true)?config.nickname:std::string();
                std::string text;
                try{if(points.size()>=2)text=mod::route::encode(r);}catch(const std::exception& e){note((std::string("ROUTE recording not kept: ")+e.what()+"\n").c_str());}
                if(text.empty()){note("ROUTE recording too short: nothing written\n");routeSay("Route too short: nothing recorded.");}
                else{
                    const std::string file="recorded-"+routeStamp()+".txt";
                    note(("ROUTE recorded "+std::to_string(points.size())+" points, "+std::to_string(long(std::lround(mod::route::length(points))))+" m: "+text+"\n").c_str());
                    note((routeWrite(file,text+"\n")?"ROUTE recording file routes/"+file+"\n":"ROUTE recording file not written (routes folder unavailable)\n").c_str());
                    routeSay("Route recorded: "+std::to_string(long(std::lround(mod::route::length(points))))+" m. Open the launcher's Challenges to share it.");}
            }
        }
        if(routeRecorder.on()&&pose)routeRecorder.sample(at,now);
        if(config.routeTogether)routeTakeTogether(now);
        if(routeRun&&!routeOver)if(auto line=routeCountdown.tick(now,routeRun->route().name)){note(("ROUTE countdown: "+*line+"\n").c_str());routeSay(*line);}
        if(!routeRun||routeOver||!pose)return;
        mod::route::Sample sm;sm.ms=now;sm.at=at;sm.yaw=cache.local.yaw;
        sm.vehicle=(cache.local.flags&(ds::Vehicle|ds::Passenger))!=0;
        // The provider's own Teleport flag is set for any 5 m between two samples (providers.h), which a truck passes
        // in one long frame: the checker's own jump and speed rules decide instead.
        if(routeRun->route().rules.minCases)sm.cases=routeCases(now);
        auto events=routeRun->feed(sm);
        static const char* const kinds[]={"away","ready","started","leaving","back","failed","finished","wait"};
        for(auto& e:events){note(("ROUTE "+std::string(kinds[size_t(e.kind)])+": "+e.text+"\n").c_str());routeSay(e.text);}
        auto phase=routeRun->phase();
        if(phase!=mod::route::Phase::Failed&&phase!=mod::route::Phase::Finished)return;
        routeOver=true;const bool done=phase==mod::route::Phase::Finished;
        std::string track;
        try{auto r=routeRun->route();track=mod::route::encodeTrack({mod::route::id(routeString),routeRun->result(),routeRun->track()},r.points.front());}
        catch(const std::exception& e){note((std::string("ROUTE track not kept: ")+e.what()+"\n").c_str());}
        char id[16];std::snprintf(id,sizeof id,"%08x",mod::route::id(routeString));
        note(("ROUTE result "+std::string(done?"finished":"failed")+" "+std::to_string(routeRun->result())+" ms"+(done?"":" ("+routeRun->reason()+")")
              +(routeRun->casesVerified()?"":", cases unverified")+" track="+track+"\n").c_str());
        std::string json="{\"route\":\""+routeString+"\",\"outcome\":\""+(done?"finished":"failed")+"\",\"ms\":"+std::to_string(routeRun->result())
            +",\"reason\":\""+(done?"":routeRun->reason())+"\",\"cases_verified\":"+(routeRun->casesVerified()?"true":"false")+",\"track\":\""+track+"\"}\n";
        const std::string file="result-"+routeStamp()+"-"+id+".json";
        note((routeWrite(file,json)?"ROUTE result file routes/"+file+"\n":"ROUTE result file not written (routes folder unavailable)\n").c_str());
    }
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
    mod::jobaction::Facts jobFacts(){
        mod::jobaction::Facts f;f.limit=mod::jobs::tierOf(config.jobActions).value_or(mod::jobs::Tier::Message);f.saves=config.jobSaves;f.fallback=config.jobArenaFallback;
        f.spawner=true;    // the open-world spawner commands (spawners.h) are in this build
        f.arenaBosses=config.jobArenaBosses;   // titan and whale traps through the arena load (bosstrap.h)
        f.cargoCommands=config.puppetProbe&&!cargoCommand.empty();f.enemyPositions=config.shareEnemyPositions;
        const bool pose=cache.available&&!cache.gated;const bool event=gameEvent?gameEvent():inEvent;
        f.inWorld=pose&&!event;f.inEvent=event;f.down=(cache.local.flags&(ds::Down|ds::Caught))!=0;
        f.hostile=config.hostile;   // this player's consent; the server's policy over it once it said (apply)
        mod::jobclient::apply(jobPolicy,f);   // the server's job policy over the config, once it said it
        return f;}
    bool jobLoad(const std::string& what,const std::string& mode){
        std::string text=what;
        if(what.rfind("DSJ1-",0)!=0&&what.rfind("DSR1-",0)!=0){
            if(what.empty()||what.size()>48||what.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos){note("JOB not loaded: a job's file name is a-z, 0-9, _ and -\n");return false;}
            auto file=modFolder/"jobs"/(what+".dsjob.json");std::error_code ec;
            if(!std::filesystem::is_regular_file(file,ec)||std::filesystem::file_size(file,ec)>mod::jobs::BytesMax){note(("JOB not loaded: no file jobs/"+what+".dsjob.json\n").c_str());return false;}
            text=readConfig(file);}
        std::string why;
        if(!jobGlue->load(text,mode,jobFacts(),&why)){note(("JOB not loaded: "+why+"\n").c_str());jobSay("Job not loaded: "+why+".");return false;}
        return true;}
    // A story job from the catalogue (`puppet.job story ENTRY [coop|race]`): the job a board row loads (jobs.h storyJob).
    bool jobStory(const std::string& entry,const std::string& mode){
        std::string why;auto e=mod::jobs::storyEntry(mod::jobs::CatalogueId,entry,&why);
        if(!e||!jobGlue->load(mod::jobs::canonical(mod::jobs::storyJob(*e)),mode,jobFacts(),&why)){note(("JOB not loaded: "+why+"\n").c_str());jobSay("Job not loaded: "+why+".");return false;}
        jobOrderAt=0;return true;}
    void jobSay(const std::string& line){jobTold=true;jobLines.push_back(routeWide(line));if(jobLines.size()>8)jobLines.erase(jobLines.begin());}
    void jobStart(){
        if(!config.jobs)return;
        jobGlue=std::make_unique<mod::jobrunner::Glue>(config.playerId);jobGlue->selfName(config.nickname);
        if(!modFolder.empty())jobCommand=modFolder/"puppet.job";
        note(("JOBS on: actions up to "+config.jobActions+(config.jobSaves?", save-writing actions allowed":"")+(config.jobArenaFallback?", the private-room fallback on":"")+"\n").c_str());
        if(!config.job.empty()&&!jobLoad(config.job,config.jobMode))throw std::runtime_error("job: the job in the config was not loaded (the log says why)");
        jobBoard=std::make_unique<mod::jobboard::Board>([this](const std::string& l){return commandInbox.post("puppet.job",mod::commands::line(l,mod::runStamp()),mod::nowMs());});
        jobBoard->story(mod::jobs::storyCatalogue());
#ifndef MOD_FAKE_NETWORK
        boardKeys=mod::chat::nativeKeyboard();
#else
        boardKeys.take=[]{return true;};boardKeys.give=[]{};boardKeys.presses=[]{return std::vector<mod::chat::Press>{};};
#endif
        note(("JOBS board: F7 -> Job board"+std::string(config.jobBoardKey?", or its key":"")+", "+std::to_string(mod::jobs::storyCatalogue().size())+" story catalogue entries\n").c_str());
        if(!config.jobToken.empty())if(auto at=serverAt()){
            const uint32_t address=at->address;const uint16_t port=at->port;const std::string base=at->base,token=config.jobToken;
            jobWorker=std::make_unique<mod::jobclient::Worker>([=](const mod::jobclient::Request& r){
                auto f=mod::strand::job(r.method.c_str(),address,port,base+r.path,token,r.body,mod::jobclient::CallMs);return mod::jobclient::Answer{f.status,f.body};});
            jobWorker->post({"policy","GET","/coop/jobs?sort=new",""});note("JOBS server: reading its job policy\n");}
    }
    // A puppet.job command for the server: "" when posted, else why not.
    std::string jobServerCommand(const std::vector<std::string>& w){
        if(!jobWorker)return "no server (job_token and online_server)";
        auto& g=*jobGlue;
        if(w[0]=="fetch"){if(!mod::jobclient::serverId(w[1]))return "not a server job id";jobWorker->post({"fetch:"+(w.size()==4?w[2]:std::string()),"GET","/coop/job?id="+w[1],""});return {};}
        if(w[0]=="list"){jobWorker->post({"list","GET","/coop/jobs?sort=new",""});return {};}
        const auto* r=g.runner();
        if(w[0]=="board"||w[0]=="like"){
            // "board ID DIGEST" and "like ID" (the job board's rows); bare: the loaded job.
            std::string id,digest;
            if(w.size()>2){id=w[1];digest=w[0]=="board"&&w.size()>3?w[2]:std::string();
                if(!mod::jobclient::serverId(id))return "not a server job id";
                if(w[0]=="board"&&(digest.empty()||digest.size()>64||digest.find_first_not_of("0123456789abcdef")!=std::string::npos))return "the board needs the job's digest";}
            else{if(!r||!mod::jobclient::serverId(r->job().id))return "no server job loaded";id=r->job().id;digest=r->digest();}
            if(w[0]=="board")jobWorker->post({"board:"+id,"GET","/coop/job-board?id="+id+"&digest="+digest,""});
            else jobWorker->post({"like","POST","/coop/job-like","{\"id\":"+mod::jobclient::quote(id)+"}"});
            return {};}
        if(w[0]=="publish"){
            if(jobPolicy&&jobPolicy->jobs=="nobody")return "this server takes no jobs (its policy)";
            const std::string& name=w[1];
            if(name.empty()||name.size()>48||name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)return "a job's file name is a-z, 0-9, _ and -";
            auto file=modFolder/"jobs"/(name+".dsjob.json");std::error_code ec;
            if(!std::filesystem::is_regular_file(file,ec)||std::filesystem::file_size(file,ec)>mod::jobs::BytesMax)return "no file jobs/"+name+".dsjob.json";
            std::string why;auto j=mod::jobs::parse(readConfig(file),&why);if(!j)return why;
            jobWorker->post({"publish","POST","/coop/job-publish","{\"job\":"+mod::jobclient::quote(mod::jobs::encodePaste(*j))+"}"});return {};}
        return "unknown command";
    }
    // The server's answers (taken on the game thread).
    void jobServerAnswers(uint64_t now){
        if(!jobWorker)return;
        auto& g=*jobGlue;
        for(auto& [req,ans]:jobWorker->take()){
            const std::string& tag=req.tag;
            if(tag.rfind("run-",0)==0){jobReports_.answer(req,ans,now);continue;}
            if(tag.rfind("publish-sb:",0)==0||tag=="edit-fetch"){strandboxAnswer(tag,ans);continue;}
            if(ans.status!=200){note(("JOB server "+tag+": "+(ans.status?std::to_string(ans.status)+" "+mod::jobclient::errorOf(ans.body):std::string("no answer"))+"\n").c_str());
                if(tag!="policy")jobSay("The server said no ("+tag+"): "+(ans.status?mod::jobclient::errorOf(ans.body):std::string("no answer"))+".");continue;}
            if(tag=="policy"||tag=="list"){
                if(auto p=mod::jobclient::policyOf(ans.body)){jobPolicy=p;jobPolicyAt=now;
                    note(("JOBS server policy: publish "+p->jobs+", actions up to "+mod::jobs::tierName(p->actions)+", saves "+(p->saves?"on":"off")+", fallback "+(p->fallback?"on":"off")+"\n").c_str());
                    // A job loaded before the server said it: refused now if it is above what the server allows.
                    if(g.runner()){auto no=mod::jobaction::Gate::allowed(g.runner()->job(),jobFacts());
                        if(!no.empty()){note(("JOB unloaded: not on this server: "+no+"\n").c_str());jobSay("Job unloaded: not on this server: "+no+".");g.abandon("not on this server",now);g.unload();}}}
                if(tag=="list"){auto listed=mod::jobclient::listOf(ans.body);
                    for(auto& l:listed)note(("JOB server list: "+l.id+" v"+std::to_string(l.version)+" "+routeJson(l.name)+" tier "+l.tier+" runs "+std::to_string(l.runs)+" likes "+std::to_string(l.likes)+"\n").c_str());
                    if(jobBoard){jobBoard->community(listed);jobBoard->note(std::to_string(listed.size())+" community jobs");}}
                continue;}
            if(tag.rfind("fetch:",0)==0){std::string why;auto got=mod::jobclient::jobOf(ans.body,&why);
                if(!got){note(("JOB not fetched: "+why+"\n").c_str());continue;}
                note(("JOB fetched "+req.path.substr(req.path.find("id=")+3)+" digest "+got->digest+"\n").c_str());
                if(!g.load(got->job,tag.substr(6),jobFacts(),&why)){note(("JOB not loaded: "+why+"\n").c_str());jobSay("Job not loaded: "+why+".");}
                for(auto& l:g.takeLog())note(l.c_str());
                for(auto& l:g.takeLines())jobSay(l);
                continue;}
            json::Value v;try{v=json::parse(ans.body);}catch(const std::exception&){note(("JOB server "+tag+": not JSON\n").c_str());continue;}
            if(tag.rfind("board:",0)==0){size_t place=0;std::vector<std::string> rows;
                for(auto& row:v.get("board").items()){++place;note(("JOB board "+std::to_string(place)+": "+routeJson(row.get("name").string())+" "+std::to_string(row.get("ms").integer())+" ms "+row.get("verdict").string()+" "+row.get("mode").string()+"\n").c_str());
                    std::string score;
                    if(row.get("score").isObject()){const auto& s=row.get("score");score=" | hits "+std::to_string(s.get("hits_landed").integer())+"/"+std::to_string(s.get("hits_taken").integer())+" | boss "+(s.get("boss_share_bp").isNull()?std::string("unknown"):std::to_string(s.get("boss_share_bp").integer()/100)+"%");note(("JOB board score "+s.dump()+"\n").c_str());}
                    rows.push_back(std::to_string(place)+". "+routeJson(row.get("name").string())+" "+mod::route::clock(uint64_t(std::max<int64_t>(0,row.get("ms").integer())))+" "+row.get("verdict").string()+score);}
                if(!place)note("JOB board: empty\n");
                if(jobBoard)jobBoard->scores(tag.substr(6),rows);continue;}
            if(tag=="like"){note(("JOB liked: "+ans.body+"\n").c_str());jobSay("Liked.");continue;}
            if(tag=="publish"){note(("JOB published "+v.get("id").string()+" v"+std::to_string(v.get("version").integer())+" digest "+v.get("digest").string()+"\n").c_str());
                jobSay("Published: "+v.get("id").string()+".");continue;}
        }
    }
    // The run's reports (jobclient.h Reports): run-start at the go (the convoy id as its team), the runner's own events,
    // the result once; abandoned when the run is gone. Every tick, also with no job loaded (an unload ends the report).
    void jobReports(uint64_t now){
        if(!jobWorker)return;
        auto& g=*jobGlue;
        auto t=jobReports_.tick(g.runner(),g.serial(),g.takeOwn(),[&g]{return g.trackText();},now,g.scoreJson());
        for(auto& n:t.notes)note(n.c_str());
        if(t.post)jobWorker->post(*t.post);
        if(t.verdict)g.verdict(*t.verdict);
    }
    // Hostile mode (hostile.h): a shove at the nearest rival of this hostile race the others' bodies show within 3 m
    // (puppet.job shove, or hostile_key); a shove that passed this game's gate drains this porter's stamina through the
    // test mode's checked writer (testmode::refusal: the game thread, the porter readable, no event, not dead or caught),
    // never below hostile::FloorShare of its maximum, and is answered. The battery action uses the same checked path
    // for the battery component; no blood or cargo is written.
    mod::marker::KeyEdge hostileEdge;
    std::string jobShove(uint64_t now,bool battery=false){
        if(!cache.available||cache.gated||inEvent)return "not in the world";
        std::vector<mod::hostile::Rival> rivals;for(auto& o:othersShown)rivals.push_back({o.id,o.render.state.position,o.visible});
        const mod::jobs::Point here{cache.local.position[0],cache.local.position[1],cache.local.position[2]};
        return jobGlue->shove(here,rivals,now,battery);}
    void jobHits(){
        for(auto& h:jobGlue->takeHits()){
            auto anchor=anchorNow();
            mod::testmode::Gate gate;gate.gameThread=true;gate.porterReadable=anchor.entity&&anchor.pose.available;gate.inEvent=inEvent;
            if(porterVitals)gate.vitals=porterVitals(anchor.entity);
            const char* why=mod::testmode::refusal(gate);if(*why){jobGlue->missed(h,why);continue;}
            const uint64_t status=testBlock?testBlock(anchor.entity):0;
            auto effect=mod::hostile::applyDrain(anchor.entity,status,h.battery,[this](uint64_t at,void* out,size_t n){return sampler&&sampler->read(at,out,n);},testWritable,testPoke);
            if(!effect.refused.empty()){jobGlue->missed(h,effect.refused);continue;}
            jobGlue->landed(h,effect.before,effect.after);}}
    // The runner's action lines to the command path.
    void jobPostLines(uint64_t now){
        for(auto& p:jobGlue->takePosts()){
            // A convoy member's boss trap (jobrunner.h "Traps in a convoy"): its cleanup ends the copy this game shows as a
            // visitor, never a fight of its own.
#ifndef MOD_MUTANT_JOB_VISIT_UNGATED
            if(p.visit&&!fightVisiting()){note(("JOB not posted: "+p.file+" "+p.text+" (this game shows no convoy member's fight)\n").c_str());continue;}
#endif
            auto line=mod::commands::line(p.text,mod::runStamp());
            note((commandInbox.post(p.file,line,now)?"JOB posted "+p.file+" "+p.text+"\n":"JOB not posted (the inbox is full or the line bad): "+p.file+" "+p.text+"\n").c_str());}}
    void tickJobs(uint64_t now){
        if(!jobGlue)return;
        auto& g=*jobGlue;
        if(commandWaiting(jobCommand)){
            std::istringstream in(takeCommand(jobCommand,"job"));std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
            if(w.size()<2||w.back()!=mod::runStamp())note("JOB ignored command for another process\n");
            else if(w[0]=="load"&&(w.size()==3||w.size()==4))jobLoad(w[1],w.size()==4?w[2]:std::string());
            else if(w[0]=="go"&&w.size()==2){auto no=g.go(now,crowd&&crowd->client().online());if(!no.empty()){note(("JOB not started together: "+no+"\n").c_str());jobSay("Not started: "+no+".");}}
            else if(w[0]=="edit"&&w.size()>=3){std::string e;for(size_t i=1;i+1<w.size();++i){if(!e.empty())e+=' ';e+=w[i];}strandboxEdit(e,now);}
            else if(w[0]=="abandon"&&w.size()==2)g.abandon("stopped by the player",now);
            else if((w[0]=="shove"||w[0]=="battery")&&w.size()==2){auto no=jobShove(now,w[0]=="battery");note(("JOB hostile "+w[0]+(no.empty()?" asked\n":" not sent: "+no+"\n")).c_str());if(!no.empty())jobSay("No "+w[0]+": "+no+".");}
            else if(w[0]=="unload"&&w.size()==2){g.abandon("unloaded",now);g.unload();note("JOB unloaded\n");}
            else if(w[0]=="story"&&(w.size()==3||w.size()==4))jobStory(w[1],w.size()==4?w[2]:std::string());
            else if(w[0]=="page"&&(w.size()==3||w.size()==4))jobBoardCommand(w,now);
            else if((w[0]=="fetch"&&(w.size()==3||w.size()==4))||((w[0]=="list"||w[0]=="board"||w[0]=="like")&&w.size()==2)||(w[0]=="board"&&w.size()==4)||(w[0]=="like"&&w.size()==3)||(w[0]=="publish"&&w.size()==3)){
                auto no=jobServerCommand(w);note(no.empty()?("JOB server "+w[0]+" asked\n").c_str():("JOB server "+w[0]+" not asked: "+no+"\n").c_str());if(!no.empty())jobSay("Not asked: "+no+".");}
            else note("JOB unknown command\n");}
        jobServerAnswers(now);
        if(!g.loaded()){
            arenaWanted={};arenaNews.clear();   // nothing wanted: the arena drivers give back what they hold
            jobPostLines(now);   // a job unloaded mid-run (puppet.job unload, a stopped dry run): its traps' cleanup lines
            for(auto& l:g.takeLog())note(l.c_str());
            for(auto& l:g.takeLines())jobSay(l);
            jobMarksNow.clear();jobTelop(now,std::u16string());jobReports(now);return;}   // an unloaded run's report ends as abandoned
        // The convoy's signals (and the start together's answer).
        for(auto& n:takeGroupSignals(SignalQueue::Jobs)){mod::jobrunner::SignalIn in;in.source=n.source;in.name=n.name;in.kind=n.kind;in.serial=n.serial;in.target=n.target;g.signal(in,now);}
        jobHits();
        if(config.hostileKey&&hostileEdge.pressed(cache.available&&!cache.gated&&!inEvent&&keyFree(config.hostileKey)&&modKey(config.hostileKey),now)){
            auto no=jobShove(now);note(no.empty()?"JOB hostile shove (key)\n":("JOB hostile shove not sent: "+no+"\n").c_str());if(!no.empty())jobSay("No shove: "+no+".");}
        // One sample: presence axes (y up), as route challenges.
        mod::jobs::Sample s;s.ms=now;s.at={cache.local.position[0],cache.local.position[1],cache.local.position[2]};
        s.vehicle=(cache.local.flags&(ds::Vehicle|ds::Passenger))!=0;
        const auto facts=jobFacts();s.inWorld=facts.inWorld;
        if(g.runner()&&g.runner()->state()!=mod::jobs::State::Loaded)s.cases=routeCases(now);
        s.vitals=!vitalsSeen.known?mod::jobs::Vitals::Unknown:vitalsSeen.caught?mod::jobs::Vitals::Caught:vitalsSeen.dead?mod::jobs::Vitals::Dead:mod::jobs::Vitals::Ok;
#ifdef MOD_FAKE_NETWORK
        if(fakeVitalsSet)s.vitals=fakeVitals.caught?mod::jobs::Vitals::Caught:fakeVitals.dead?mod::jobs::Vitals::Dead:mod::jobs::Vitals::Ok;
        s.flagsKnown=fakeJobFlagsKnown.load();s.flags=fakeJobFlags.load();
        if(s.flagsKnown&&(s.flags&mod::jobs::FlagPrivateRoom))s.inWorld=false;
#else
        if(sampler){auto u=mod::ui::read(*sampler,sampler->base,cache.available);s.flagsKnown=u.flagsKnown;s.flags=u.flags;}
#endif
        for(auto& n:spawnNews)g.spawnResult(n.first,n.second);spawnNews.clear();
        // The titan and whale trap driver's news for the fights it was asked for.
        for(auto& n:arenaNews){using K=mod::bosstrap::News::Kind;   // a load refused for a wanted fight carries its serial (tickArenaTrap)
            if(n.kind==K::Fighting)g.arenaFight(n.serial,true,"");
            else if(n.kind==K::SpawnRefused||n.kind==K::LoadRefused)g.arenaFight(n.serial,false,n.why);
            else if(n.kind==K::WorldChanged&&n.serial)g.arenaFight(n.serial,false,n.why);}
        arenaNews.clear();
        // A story job's standard order: the order's record and its cases, once a second while the run needs them.
        if(const uint64_t id=g.storyOrder();id&&now>=jobOrderAt+1000){jobOrderAt=now;
#ifdef MOD_FAKE_NETWORK
            auto orders=fakeOrders;auto units=fakeUnits;
#else
            std::vector<mod::orders::Order> orders;std::vector<mod::orders::Unit> units;
            if(sampler){orders=mod::orders::readOrders(*sampler,sampler->base,jobOrderDetails);if(!orders.empty())units=mod::orders::readUnits(*sampler,sampler->base);}
#endif
            if(!orders.empty()){mod::jobrunner::OrderSeen o;
                for(auto& x:orders)if(x.id==id){o.found=true;o.state=x.state;o.result=x.result;o.detail=x.detail;}
                for(auto& u:units)if(u.mission==id){++o.units;if(u.state==mod::orders::Delivered)++o.delivered;}
                g.orderSeen(o,now);}}
        // A titan or whale trap's own fight (bosstrap.h): its record active and the boss's life (bossstate.h), by the
        // fight's actor id, twice a second; nothing of it while the driver has made no fight in this world.
        // Spawn traps (format 3): each trigger's groups in the registry, by its trap's tag; cleared once all are beaten,
        // gone once given back by their lifetime; a convoy trap's boss members' life (trapsync, read twice a second).
        {std::map<unsigned,bool> all,gone;
         for(const auto& [t,key]:g.spawnTraps()){const auto st=spawnReg.trapState(mod::spawnreg::ownerOfTag(key));
             auto it=all.find(t);all[t]=(it==all.end()?true:it->second)&&st.cleared();
             auto jt=gone.find(t);gone[t]=(jt==gone.end()?true:jt->second)&&st.gone();}
         for(const auto& [t,c]:all){s.spawns[t].cleared=c;s.spawns[t].gone=gone[t];}
         if(now>=trapLivesAt){trapLivesAt=now+500;trapLives.clear();
             for(const auto& [t,key]:g.spawnTraps())for(auto m:spawnReg.bossMembers(mod::spawnreg::ownerOfTag(key)))trapLives[t].push_back(bossLifeOf(uint32_t(m)));}
         for(const auto& [t,v]:trapLives)s.spawns[t].lives=v;}
        // Each driver's fight by its own id (several traps at once: Sample::arenas by the trap's trigger and boss).
        if(g.runner()&&g.runner()->trapArena()){
#ifdef MOD_FAKE_NETWORK
            for(size_t i=0;i<arenaTraps.size();++i){auto& seen=jobArenaSeen[i];seen={};
                if(arenaTraps[i].fightMine()){seen.fight=fakeArenas[i].fight;seen.life=fakeArenas[i].life;}else seen.fight=false;}
#else
            if(sampler&&now>=jobFightAt+500){jobFightAt=now;
                std::optional<mod::bossstate::Snapshot> snap;bool known=true;
                try{snap=mod::bossstate::read(*sampler,anchorNow().entity);known=snap->recordsKnown;}catch(const std::exception&){known=false;}
                for(size_t i=0;i<arenaTraps.size();++i){auto& seen=jobArenaSeen[i];seen={};seen.fight=false;
                    const uint32_t id=arenaTraps[i].fightMine()?arenaFightId(i):mod::spawners::NoActor;
                    if(id==mod::spawners::NoActor)continue;
                    if(!known||!snap){seen.fight.reset();continue;}
                    for(const auto& r:snap->records)if(r.active&&(r.id&mod::bossstate::NoActor)==id)seen.fight=true;
                    for(const auto& a:snap->actors)if((a.id&mod::bossstate::NoActor)==id&&a.life&&a.life->full>0)seen.life=a.life->current/a.life->full*100.f;}}
#endif
            for(size_t i=0;i<arenaTraps.size();++i)if(arenaWanted[i].fight)
                s.arenas[mod::jobs::arenaKey(arenaWanted[i].trigger,arenaWanted[i].boss)]={jobArenaSeen[i].fight,jobArenaSeen[i].life};
            s.fight=false;s.bossLife.reset();   // one trap (no entry of its own): the first fight of a driver's, as before
            for(size_t i=0;i<arenaTraps.size();++i)if(arenaTraps[i].fightMine()){s.fight=jobArenaSeen[i].fight;s.bossLife=jobArenaSeen[i].life;break;}
        }
        // A boss trap's catcher fight (spawners.h readFight), twice a second while one is awaited or runs.
        else if(g.runner()&&g.runner()->trapWatched()){
#ifdef MOD_FAKE_NETWORK
            if(fakeJobFight>=0)s.fight=fakeJobFight!=0;
#else
            if(sampler&&now>=jobFightAt+500){jobFightAt=now;try{jobFight=mod::spawners::readFight(*sampler,sampler->base).active>0;}catch(const std::exception&){jobFight.reset();}}
            s.fight=jobFight;
#endif
        }
        double bossOwn=0,bossTotal=0;bool bossKnown=false;
        if(fights){const auto& d=fights->damage();bossOwn+=d.own;bossTotal+=d.total;bossKnown|=d.known;}
        if(storyBoss){const auto& d=storyBoss->damage();bossOwn+=d.own;bossTotal+=d.total;bossKnown|=d.known;}
        g.bossTotals(bossOwn,bossTotal,bossKnown);
        const auto stateBefore=g.runner()?g.runner()->state():mod::jobs::State::Idle;
        g.tick(s,facts,now);
        {   // The run ended while the world is going (the boss won: the Game Over flag, the porter dead, a load): the arena
            // drivers must not take the end for a give-back in this world (bosstrap.h Want::lost).
            using St=mod::jobs::State;const auto after=g.runner()?g.runner()->state():St::Idle;
            const bool ended=after!=stateBefore&&(after==St::Failed||after==St::Finished||after==St::Abandoned);
            const bool going=(s.flagsKnown&&(s.flags&(mod::jobs::FlagGameOver|mod::ui::LoadingMask|mod::ui::bit(17)|mod::ui::bit(31+12))))||s.vitals==mod::jobs::Vitals::Dead;
#ifndef MOD_MUTANT_ARENA_LOST
            if(ended&&going){for(size_t i=0;i<arenaTraps.size();++i)if(arenaTraps[i].active())arenaLost[i]=true;
                note("ARENATRAP the run ended in a Game Over or a load: the arena drivers wait for the world after it\n");}
#endif
        }
        arenaWanted=g.arenaWants(s.at,double(config.jobArenaPreloadMetres));
        jobPostLines(now);
        // Out to the relay, in order; what the client holds back (its rate) waits for the next tick.
        {size_t n=0;const auto& q=g.signals();
         if(!crowd)n=q.size();
#ifdef MOD_MUTANT_JOB_SIGNALS
         else n=q.size();   // the mutant: nothing of the job reaches the relay
#endif
#ifndef MOD_MUTANT_JOB_SIGNALS
         else{const std::array<double,3> here{s.at.x,s.at.y,s.at.z};
             for(auto& x:q){if(!crowd->client().signal(x.kind,x.serial,x.target,here,now))break;++n;}}
#endif
         g.sent(n);}
        jobReports(now);
        for(auto& l:g.takeLog())note(l.c_str());
        for(auto& l:g.takeLines())jobSay(l);
        // The next place and the job's own markers, drawn with the pings' set (tickHudMarkers).
        jobMarksNow.clear();
        for(auto& m:g.marks(now)){mod::hudmarkers::Mark k;k.x=float(m.at.x);k.y=float(m.at.z);k.z=float(m.at.y);   // game axes: z up
            uint64_t h=1469598103934665603ull;for(char c:m.what){h^=uint8_t(c);h*=1099511628211ull;}k.id=(uint64_t(0x4a42)<<48)|(h&0xffffffffffffull);jobMarksNow.push_back(k);}
        std::string text=g.telop(s.at,now);std::u16string wide;for(unsigned char c:text)wide+=char16_t(c=='\n'?u'\n':(c>=0x20&&c<0x7f?c:'?'));
        jobTelop(now,wide);
    }
    // The common telop's API for the job's caption and Strandbox, checked beside the game once.
    bool jobHudReady(){
        if(jobHud)return true;
#ifndef MOD_FAKE_NETWORK
        if(jobHudTried||!sampler)return false;
        auto* sp=&*sampler;if(!jobHudJob.ready([sp]{return mod::help::nativeApi(*sp);}))return false;
        jobHudTried=true;
        try{jobHud=jobHudJob.job.get();}catch(const std::exception& e){note((std::string("JOB caption unavailable: ")+e.what()+"\n").c_str());return false;}
#else
        mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& b,const mod::help::Place&){fakeTelop=b;++fakeJobShows;return true;};a.hide=[this]{fakeTelop.clear();++fakeJobHides;};jobHud=a;
#endif
        return true;}
    // The job's caption on the common telop, only while no other caption wants it (the debug menu's panel, chat, F1, the
    // player list): it comes back when they close.
    void jobTelop(uint64_t now,const std::u16string& text){
        const bool busy=(debugPanel&&debugPanel->isOpen())||(editor&&editor->shown())||(jobBoard&&jobBoard->shown())||(chatBox&&chatBox->typing())||(helpPage&&helpPage->shown())||(roster&&roster->shown());
        if(!jobHud&&!text.empty()&&!busy&&!jobHudReady())return;
        std::string narrow;for(char16_t ch:text)narrow+=char(ch<0x80?ch:'?');
        auto step=jobCaption.tick(narrow,busy,now);
        if(!jobHud)return;
        // The game drops its queue of telops at once on a hide (help.h): before ours is shown again, and before it takes
        // the telop from Strandbox's caption (one owner, jobrunner.h Telop).
        using W=mod::jobrunner::Telop::Who;
        if(step.show){const bool other=telopOwner.show(W::Job);if(step.hide||other)jobHud->hide();
            mod::help::Place place;place.y=760;if(!jobHud->show(u"Job",text,place))jobCaption.tick(std::string(),false,now);}
        else if(step.hide&&telopOwner.hide(W::Job))jobHud->hide();
    }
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
    mod::jobeditor::Here editorHere() const {
        mod::jobeditor::Here h;h.known=cache.available&&!cache.gated;h.at={cache.local.position[0],cache.local.position[1],cache.local.position[2]};   // presence axes
        h.settled=editorSettled;return h;}
    void strandboxStart(){
#ifndef MOD_MUTANT_STRANDBOX_UNGATED
        if(!config.strandbox||!jobGlue)return;
#else
        if(!jobGlue)return;   // the mutant: the editor whatever the config says
#endif
        editor=std::make_unique<mod::jobeditor::Editor>([this](const std::string& l){return commandInbox.post("puppet.job",mod::commands::line(l,mod::runStamp()),mod::nowMs());});
#ifndef MOD_FAKE_NETWORK
        editorKeys=mod::chat::nativeKeyboard();
#else
        editorKeys.take=[]{return true;};editorKeys.give=[]{};editorKeys.presses=[]{return std::vector<mod::chat::Press>{};};
#endif
        note(("STRANDBOX on: "+std::string(mod::debugmenu::enabled(config)?"F7 -> Strandbox":"no debug menu")+(config.strandboxKey?", its key "+std::to_string(config.strandboxKey):std::string())+(config.jobToken.empty()?"; publishing needs the job token":"")+"\n").c_str());}
    std::vector<std::string> strandboxDrafts(){
        std::vector<std::string> v;if(modFolder.empty())return v;std::error_code ec;
        for(auto& e:std::filesystem::directory_iterator(modFolder/"jobs",ec)){const auto n=e.path().filename().string();const std::string tail=".dsjob.json";
            if(n.size()>tail.size()&&n.compare(n.size()-tail.size(),tail.size(),tail)==0)v.push_back(n.substr(0,n.size()-tail.size()));}
        std::sort(v.begin(),v.end());return v;}
    // A file of the mod folder's jobs\, written over.
    bool jobsWrite(const std::string& name,const std::string& text){
        if(modFolder.empty())return false;
        auto dir=modFolder/"jobs";std::error_code ec;std::filesystem::create_directories(dir,ec);auto file=dir/name;
#ifdef _WIN32
        HANDLE h=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)return false;
        DWORD n=0;bool ok=WriteFile(h,text.data(),DWORD(text.size()),&n,nullptr)&&n==text.size();CloseHandle(h);return ok;
#else
        int fd=::open(file.c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600);if(fd<0)return false;
        bool ok=::write(fd,text.data(),text.size())==ssize_t(text.size());::close(fd);return ok;
#endif
    }
    bool clipboardSet(const std::string& text){
#ifdef _WIN32
        if(!OpenClipboard(nullptr))return false;
        EmptyClipboard();HGLOBAL g=GlobalAlloc(GMEM_MOVEABLE,text.size()+1);bool ok=false;
        if(g){if(void* p=GlobalLock(g)){std::memcpy(p,text.c_str(),text.size()+1);GlobalUnlock(g);ok=SetClipboardData(CF_TEXT,g)!=nullptr;}if(!ok)GlobalFree(g);}
        CloseClipboard();return ok;
#else
        clipboardText=text;return true;
#endif
    }
    std::string clipboardGet(){
#ifdef _WIN32
        if(!OpenClipboard(nullptr))return {};
        std::string out;if(HANDLE h=GetClipboardData(CF_TEXT))if(auto* p=static_cast<const char*>(GlobalLock(h))){out.assign(p,strnlen(p,mod::jobs::BytesMax*2));GlobalUnlock(h);}
        CloseClipboard();return out;
#else
        return clipboardText;
#endif
    }
    void strandboxSay(const std::string& line){if(editor)editor->note(line);note(("STRANDBOX "+line+"\n").c_str());}
    void strandboxShow(){
        if(!editor)return;editor->drafts(strandboxDrafts());editor->show();
        if(debugPanel&&debugPanel->isOpen())debugPanel->close();}
    // One edit line ("VERB ARGS"), from the telop's rows or a test driver; then what it asks of the mod.
    void strandboxEdit(const std::string& line,uint64_t now){
        if(!editor){note("STRANDBOX refused: strandbox is off\n");return;}
        auto r=editor->apply(line,editorHere(),now);
        note(("STRANDBOX "+routeJson(line.substr(0,60))+": "+routeJson(r.line)+"\n").c_str());
        if(!r.ok)return;
        using E=mod::jobeditor::Effect;
        switch(r.effect){
        case E::Show:strandboxShow();break;
        case E::Save:editor->note(jobsWrite(r.file+".dsjob.json",r.text+"\n")?"written: jobs/"+r.file+".dsjob.json":"not written: the jobs folder is unavailable");editor->drafts(strandboxDrafts());break;
        case E::Copy:{const bool clip=clipboardSet(r.text);const bool file=jobsWrite(r.file,r.text+"\n");
            note(("STRANDBOX copied "+r.text+"\n").c_str());editor->note(std::string(clip?"on the clipboard":"not on the clipboard")+(file?", and in jobs/"+r.file:""));break;}
        case E::Publish:{
            jobsWrite(r.file+".dsjob.json",r.text+"\n");editor->drafts(strandboxDrafts());
            if(!jobWorker){strandboxSay("not published: publishing needs the job token (job_token) and online_server");break;}
            if(jobPolicy&&jobPolicy->jobs=="nobody"){strandboxSay("not published: this server takes no jobs (its policy)");break;}
            auto j=mod::jobs::parse(r.text);if(!j){strandboxSay("not published: the draft could not be read back");break;}
            // Tagged with the draft it is for: the answer names that draft, not whatever is open when it comes back.
            jobWorker->post({"publish-sb:"+std::to_string(r.draft),"POST","/coop/job-publish","{\"job\":"+mod::jobclient::quote(mod::jobs::encodePaste(*j))+"}"});break;}
        case E::DryRun:{
            std::string why;
            if(const auto* x=jobGlue->runner();x&&(x->state()==mod::jobs::State::Running||x->state()==mod::jobs::State::Suspended||x->state()==mod::jobs::State::Held))why="a job is under way";
            else if(!jobGlue->load(r.text,"",jobFacts(),&why)){}
            else{editorDry=true;editorDryEnd=0;for(auto& l:jobGlue->takeLog())note(l.c_str());for(auto& l:jobGlue->takeLines())jobSay(l);break;}
            editor->dryRunOver("not started: "+why);break;}
        case E::Back:
            if(editorDry){jobGlue->abandon("dry run stopped",now);jobGlue->unload();editorDry=false;editorDryEnd=0;note("STRANDBOX dry run stopped\n");}
            strandboxShow();break;
        case E::Goto:{
            const auto at=editor->draft().start.at;
            if(!config.testMode.on||!commandReady("puppet.ride").empty()){strandboxSay("refused: going to the start is a test-mode command (test_mode, puppet_probe)");break;}
            char b[96];std::snprintf(b,sizeof b,"goto %.1f %.1f %.1f",at.x,at.z,at.y);   // the game's axes: z up
            strandboxSay(commandInbox.post("puppet.ride",mod::commands::line(b,mod::runStamp()),now)?"to the start":"refused: the command queue is full");break;}
        case E::OpenFile:{
            auto file=modFolder/"jobs"/(r.file+".dsjob.json");std::error_code ec;std::string why;
            if(modFolder.empty()||!std::filesystem::is_regular_file(file,ec)||std::filesystem::file_size(file,ec)>mod::jobs::BytesMax)strandboxSay("not opened: no file jobs/"+r.file+".dsjob.json");
            else if(!editor->load(readConfig(file),&why))strandboxSay("not opened: "+why);
            else{strandboxSay("opened jobs/"+r.file+".dsjob.json");strandboxShow();}
            break;}
        case E::OpenServer:
            if(!jobWorker){strandboxSay("not opened: a server job needs the job token (job_token) and online_server");break;}
            if(!mod::jobclient::serverId(r.text)){strandboxSay("not opened: "+r.text+" is not a server job id");break;}
            jobWorker->post({"edit-fetch","GET","/coop/job?id="+r.text,""});break;
        case E::OpenPaste:{
            std::string t=clipboardGet(),why;while(!t.empty()&&(t.back()=='\n'||t.back()=='\r'||t.back()==' '))t.pop_back();
            if(t.rfind("DSJ1-",0)!=0&&t.rfind("DSR1-",0)!=0)strandboxSay("not opened: the clipboard holds no DSJ1 string");
            else if(!editor->load(t,&why))strandboxSay("not opened: "+why);
            else{strandboxSay("opened "+editor->draft().name+" from the clipboard");strandboxShow();}
            break;}
        default:break;}
    }
    void strandboxAnswer(const std::string& tag,const mod::jobclient::Answer& ans){
        if(!editor)return;
        if(ans.status!=200){strandboxSay("the server said no: "+(ans.status?std::to_string(ans.status)+" "+mod::jobclient::errorOf(ans.body):std::string("no answer")));return;}
        if(tag=="edit-fetch"){std::string why;auto got=mod::jobclient::jobOf(ans.body,&why);
            if(!got||!editor->load(got->job,&why)){strandboxSay("not opened: "+why);return;}
            strandboxSay("opened "+editor->draft().name+" from the server");strandboxShow();return;}
        json::Value v;try{v=json::parse(ans.body);}catch(const std::exception&){strandboxSay("the server's answer is not JSON");return;}
        const std::string id=v.get("id").string();const auto version=unsigned(v.get("version").integer());
        uint64_t draft=0;try{draft=std::stoull(tag.substr(tag.find(':')+1));}catch(const std::exception&){}
        editor->published(id,version,draft);
        note(("JOB published "+id+" v"+std::to_string(version)+" digest "+v.get("digest").string()+" (Strandbox)\n").c_str());jobSay("Published: "+id+".");
    }
    // F7 (or strandbox_key) with a draft open: shown <-> hidden. true when it did; else the caller does its own toggle.
    bool strandboxToggle(){
        if(!editor||!editor->active()||editorDry)return false;
        if(editor->shown())editor->hide();else strandboxShow();
        return true;}
    void strandboxKey(mod::jobeditor::Key k,uint64_t now){if(editor&&editor->shown())editor->key(k,editorHere(),now);}
    void tickStrandbox(uint64_t now){
        if(cache.available&&!cache.gated)editorHeight.feed({cache.local.position[0],cache.local.position[1],cache.local.position[2]},now);
        editorSettled=editorHeight.settled(now);
        if(!editor)return;
        const auto here=editorHere();
        // Its own key (F6 by default): shown <-> hidden, or the last draft (a new one when there is none). It needs no
        // debug menu: a player with Strandbox but neither test mode nor debug_menu opens it with this key alone.
#ifndef MOD_MUTANT_STRANDBOX_KEY_MENU
        const bool keyOn=config.strandboxKey!=0;
#else
        const bool keyOn=config.strandboxKey!=0&&mod::debugmenu::enabled(config);   // the mutant: the key only beside the debug menu
#endif
        if(keyOn&&editorEdge.pressed(modKey(config.strandboxKey),now)){
            if(!strandboxToggle())strandboxEdit(editor->draft().name.empty()?"new":"open last",now);}
        if(editor->shown()&&(!inWorldNow()||(chatBox&&chatBox->typing())||spectating()))editor->hide();   // a game event or another caption: hidden
        if(editor->recording())editor->sample(here,now);
        // The dry run: back to the editor a few seconds after it ends.
        // The dry run at its start: its countdown here (alone and offline), as `puppet.job go` would ask.
        if(editorDry&&now>=editorGoAt+1000)if(const auto* r=jobGlue->runner();r&&r->state()==mod::jobs::State::Ready){
            editorGoAt=now;auto no=jobGlue->go(now,false);note(no.empty()?"STRANDBOX dry run: the countdown\n":("STRANDBOX dry run not started: "+no+"\n").c_str());}
        if(editorDry){const auto* r=jobGlue->runner();const auto st=r?r->state():mod::jobs::State::Idle;
            if(!r||st==mod::jobs::State::Finished||st==mod::jobs::State::Failed||st==mod::jobs::State::Abandoned){
                if(!editorDryEnd)editorDryEnd=now;
                if(now>=editorDryEnd+3000){
                    const std::string line=!r?"stopped":st==mod::jobs::State::Finished?"finished in "+mod::route::clock(r->result()):st==mod::jobs::State::Failed?"failed: "+r->reason():"abandoned";
                    note(("STRANDBOX dry run "+routeJson(line)+"\n").c_str());jobGlue->unload();editorDry=false;editorDryEnd=0;editor->dryRunOver(line);strandboxShow();}}}
        // Keys while shown: the keyboard (typing on a text row) and the pad's D-pad, A, B, LB, RB.
        const bool shown=editor->shown();
        if(shown&&!editorKeysTaken)editorKeysTaken=editorKeys.take();
        using K=mod::jobeditor::Key;
        if(editorKeysTaken)for(auto& p:editorKeys.presses()){
            using P=mod::chat::Press;
            switch(p.kind){case P::Char:if(p.ch>=0x20&&p.ch<0x7f)editor->type(char(p.ch));break;
                case P::Up:strandboxKey(K::Up,now);break;case P::Down:strandboxKey(K::Down,now);break;case P::Left:strandboxKey(K::Left,now);break;case P::Right:strandboxKey(K::Right,now);break;
                case P::PageUp:strandboxKey(K::PageUp,now);break;case P::PageDown:strandboxKey(K::PageDown,now);break;case P::Enter:strandboxKey(K::Enter,now);break;
                case P::Escape:strandboxKey(K::Back,now);break;case P::Back:strandboxKey(editor->level()==3?K::Erase:K::Back,now);break;default:break;}}
        {uint16_t pad=mod::debugmenu::nativePad();
         if(padShared.enabled.load(std::memory_order_acquire)){std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;if(padShared.player.sample(mod::nowMs(),g))pad|=g.buttons;}
         if(shown&&!mod::debugmenu::padChord(editorPad,pad))for(auto k:mod::debugmenu::padKeys(editorPad,pad)){
             using N=mod::debugmenu::Nav;
             strandboxKey(k==N::Up?K::Up:k==N::Down?K::Down:k==N::Left?K::Left:k==N::Right?K::Right:k==N::Enter?K::Enter:k==N::Back?K::Back:k==N::PageUp?K::PageUp:K::PageDown,now);}
         editorPad=pad;}
        if(!editor->shown()&&editorKeysTaken){editorKeysTaken=false;if(!(chatBox&&chatBox->typing()))editorKeys.give();}
        // The telop, paced as the job's caption (jobrunner.h Caption): hidden before each show, at most one show a second
        // and only on a change (live jb7: shows without hides piled up in the game's telop queue and crashed it).
        {std::string text;if(editor->shown())text=editor->title()+"\n"+editor->body(here);
         const auto st=editorCaption.tick(text,false,now);
         if((st.hide||st.show)&&jobHudReady()){
             using W=mod::jobrunner::Telop::Who;
             if(st.show){const bool other=telopOwner.show(W::Editor);if(st.hide||other)jobHud->hide();   // the job's caption goes first
                 mod::help::Place place;place.x=140;place.y=120;const auto cut=text.find('\n');
                 if(!jobHud->show(mod::debugmenu::wide(text.substr(0,cut)),mod::debugmenu::wide(text.substr(cut+1)),place))editorCaption.tick(std::string(),false,now);}
             else if(st.hide&&telopOwner.hide(W::Editor))jobHud->hide();}
         editorUp=editorCaption.up();}
        // Its places on the HUD (tickJobs filled the job's own this tick), not during a dry run.
        if(editor->active()&&!editorDry)for(auto& m:editor->marks(here)){
            if(jobMarksNow.size()>=mod::hudmarkers::MaxMarks)break;
            mod::hudmarkers::Mark k;k.x=float(m.at.x);k.y=float(m.at.z);k.z=float(m.at.y);   // game axes: z up
            uint64_t h=1469598103934665603ull;for(char c:m.what){h^=uint8_t(c);h*=1099511628211ull;}k.id=(uint64_t(0x5342)<<48)|(h&0xffffffffffffull);jobMarksNow.push_back(k);}
    }
    // --- The job board's page (jobboard.h).
    void jobBoardKey(mod::debugmenu::Nav k){
        if(!jobBoard)return;using N=mod::debugmenu::Nav;using B=mod::jobboard::Key;
        jobBoard->key(k==N::Up?B::Up:k==N::Down?B::Down:k==N::Left?B::Left:k==N::Right?B::Right:k==N::Enter?B::Enter:k==N::Back?B::Back:k==N::PageUp?B::PageUp:B::PageDown);}
    void jobBoardOpen(){
        if(!jobBoard)return;
        if(!inWorldNow()){note("JOBBOARD not now: not in the world\n");return;}
        if(editor&&editor->shown())editor->hide();
        if(debugPanel&&debugPanel->isOpen())debugPanel->close();
        jobBoard->open(jobWorker!=nullptr);note("JOBBOARD open\n");}
    // `puppet.job page open|close|key NAME`.
    void jobBoardCommand(const std::vector<std::string>& w,uint64_t){
        if(!jobBoard){note("JOBBOARD refused: jobs is off\n");return;}
        if(w[1]=="open"&&w.size()==3)jobBoardOpen();
        else if(w[1]=="close"&&w.size()==3){jobBoard->close();note("JOBBOARD closed\n");}
        else if(w[1]=="key"&&w.size()==4){
            static const std::map<std::string,mod::debugmenu::Nav> keys={{"up",mod::debugmenu::Nav::Up},{"down",mod::debugmenu::Nav::Down},{"left",mod::debugmenu::Nav::Left},{"right",mod::debugmenu::Nav::Right},
                {"enter",mod::debugmenu::Nav::Enter},{"back",mod::debugmenu::Nav::Back},{"pgup",mod::debugmenu::Nav::PageUp},{"pgdn",mod::debugmenu::Nav::PageDown}};
            auto k=keys.find(w[2]);if(k==keys.end()){note("JOBBOARD unknown key\n");return;}
            if(!jobBoard->shown()){note("JOBBOARD key ignored: the board is closed\n");return;}
            jobBoardKey(k->second);}
        else note("JOBBOARD unknown command\n");}
    void tickJobBoard(uint64_t now){
        if(!jobBoard)return;
        if(config.jobBoardKey&&boardEdge.pressed(modKey(config.jobBoardKey),now)){if(jobBoard->shown())jobBoard->close();else jobBoardOpen();}
        if(jobBoard->shown()&&(!inWorldNow()||(chatBox&&chatBox->typing())||spectating()||(editor&&editor->shown())||(debugPanel&&debugPanel->isOpen())))jobBoard->close();
        const bool shown=jobBoard->shown();
        if(shown&&!boardKeysTaken)boardKeysTaken=boardKeys.take();
        using N=mod::debugmenu::Nav;
        if(boardKeysTaken)for(auto& p:boardKeys.presses()){
            using P=mod::chat::Press;
            switch(p.kind){case P::Up:jobBoardKey(N::Up);break;case P::Down:jobBoardKey(N::Down);break;case P::Left:jobBoardKey(N::Left);break;case P::Right:jobBoardKey(N::Right);break;
                case P::PageUp:jobBoardKey(N::PageUp);break;case P::PageDown:jobBoardKey(N::PageDown);break;case P::Enter:jobBoardKey(N::Enter);break;
                case P::Escape:case P::Back:jobBoardKey(N::Back);break;default:break;}}
        {uint16_t pad=mod::debugmenu::nativePad();
         if(padShared.enabled.load(std::memory_order_acquire)){std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;if(padShared.player.sample(mod::nowMs(),g))pad|=g.buttons;}
         if(shown&&!mod::debugmenu::padChord(boardPad,pad))for(auto k:mod::debugmenu::padKeys(boardPad,pad))jobBoardKey(k);
         boardPad=pad;}
        if(!jobBoard->shown()&&boardKeysTaken){boardKeysTaken=false;if(!(chatBox&&chatBox->typing()))boardKeys.give();}
        // The telop, paced as the job's caption (jobrunner.h Caption: hidden before each show, at most one a second, only on a change).
        {std::string text;if(jobBoard->shown())text=jobBoard->title()+"\n"+jobBoard->body();
         const auto st=boardCaption.tick(text,false,now);
         if((st.hide||st.show)&&jobHudReady()){
             if(st.hide)jobHud->hide();
             if(st.show){mod::help::Place place;place.x=140;place.y=120;const auto cut=text.find('\n');
                 if(!jobHud->show(mod::debugmenu::wide(text.substr(0,cut)),mod::debugmenu::wide(text.substr(cut+1)),place))boardCaption.tick(std::string(),false,now);}}
         boardUp=boardCaption.up();}
    }
    std::string jobBoardStatus() const {
        if(!jobBoard)return "{\"on\":false}";
        const auto& b=*jobBoard;auto sel=b.selected();
        std::vector<std::string> log(b.log().size()>4?b.log().end()-4:b.log().begin(),b.log().end());
        std::string l="[";for(size_t i=0;i<log.size();++i)l+=std::string(i?",":"")+"\""+routeJson(log[i])+"\"";l+="]";
        std::ostringstream o;
        o<<"{\"on\":true,\"shown\":"<<(b.shown()?"true":"false")<<",\"drawn\":"<<(boardUp?"true":"false")<<",\"source\":\""<<mod::jobboard::sourceName(b.source())<<"\",\"filter\":\""<<mod::jobboard::filterName(b.filter())<<"\""
         <<",\"level\":"<<b.level()<<",\"row\":"<<b.row()<<",\"selected\":\""<<(sel?routeJson(sel->id):std::string())<<"\",\"visible\":"<<b.visible().size()
         <<",\"community\":"<<b.communityRows()<<",\"story\":"<<b.storyRows()<<",\"server\":"<<(b.server()?"true":"false")<<",\"posts\":"<<b.posts()<<",\"refused\":"<<b.refused()<<",\"log\":"<<l<<"}";
        return o.str();}
    std::string strandboxStatus() const {
        if(!editor)return "{\"on\":false}";
        const auto& e=*editor;const auto& j=e.draft();
        auto list=[](const std::vector<std::string>& v,size_t most){std::string s="[";for(size_t i=0;i<v.size()&&i<most;++i)s+=std::string(i?",":"")+"\""+routeJson(v[i])+"\"";return s+"]";};
        std::vector<std::string> log(e.log().size()>4?e.log().end()-4:e.log().begin(),e.log().end());
        std::string digest;if(e.valid())if(auto p=mod::jobs::parse(e.document()))digest=mod::jobs::digestHex(*p);
        std::ostringstream o;
        o<<"{\"on\":true,\"active\":"<<(e.active()?"true":"false")<<",\"shown\":"<<(e.shown()?"true":"false")<<",\"drawn\":"<<(editorUp?"true":"false")
         <<",\"level\":"<<e.level()<<",\"page\":\""<<mod::jobeditor::pageName(e.page())<<"\",\"row\":"<<e.row()
         <<",\"name\":\""<<routeJson(j.name)<<"\",\"id\":\""<<routeJson(j.id)<<"\",\"recording\":"<<(e.recording()?"true":"false")<<",\"samples\":"<<e.samples()
         <<",\"line_points\":"<<(j.line?j.line->decoded.size():0)<<",\"line_m\":"<<long(std::lround(j.line?mod::route::length(j.line->decoded):0.0))
         <<",\"checkpoints\":"<<j.checkpoints.size()<<",\"areas\":"<<j.areas.size()<<",\"triggers\":"<<j.triggers.size()<<",\"rules\":"<<j.restrictions.size()
         <<",\"valid\":"<<(e.valid()?"true":"false")<<",\"errors\":"<<list(e.errors(),4)<<",\"digest\":\""<<digest<<"\",\"tier\":\""<<mod::jobs::tierName(mod::jobs::tier(j))<<"\""
         <<",\"dry_run\":"<<(editorDry?"true":"false")<<",\"edits\":"<<e.edits()<<",\"refused\":"<<e.refused()<<",\"marks\":"<<(e.active()?e.marks(editorHere()).size():0)<<",\"log\":"<<list(log,4)<<"}";
        return o.str();}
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
    bool spectateWatch(uint64_t relayId,const std::string& name={}){
        if(!config.spectate||!spectator)return false;
        return spectator->watch(relayId,name);
    }
    void spectateStop(const char* reason="stopped"){
        if(spectator)spectator->stop(reason);
        spectatingNow.store(spectator&&spectator->active(),std::memory_order_relaxed);
    }
    bool spectating() const {return spectator&&spectator->active();}
    // The game kept driving its own camera over the free camera (spectate.h, OverrideTicks): the roster's watch then falls
    // back to its map marker.
    bool spectateCameraOverridden() const {return spectator&&spectator->cameraOverridden();}
    void applySpectateFrame(){if(spectator&&spectator->active())spectator->frame();}
    mod::marker::KeyEdge chatEdge;std::vector<mod::colours::Text> chatLines;std::filesystem::path chatCommand;std::vector<mod::chat::Press> chatScripted;bool chatOpenCommand=false;
    // P: the server page (serverinfo.h, tickServerInfo).
    struct MapWhere {std::atomic<float> x{0},y{0};std::atomic<uint32_t> area{0};std::atomic<bool> known{false};};std::shared_ptr<MapWhere> mapWhere=std::make_shared<MapWhere>();
    std::unique_ptr<mod::mapicons::Link> mapLink;const mod::mapicons::Board* mapBoard=nullptr;bool mapHooked=false,areaTried=false;uint32_t gameArea=0;uint64_t mapNotedUpdates=0,mapNotedAt=0;std::function<uint32_t()> areaOf;std::filesystem::path mapCommand;
    mod::travel::Answer travelAnswer;mod::travel::Decision travelDecision;std::unique_ptr<mod::travel::Menu> travelMenu;
    std::future<mod::strand::Fetched> travelRead;std::string travelWanted,travelPending;bool travelOpen=false;uint64_t travelNextPoll=0,travelLastAnswer=0,travelEntity=0;
    std::unique_ptr<mod::join::Mover> travelMover;
    using TravelTeleport=std::function<void(uint64_t,const mod::puppet::Transform&)>;
    Background<TravelTeleport> travelNativeJob;TravelTeleport travelTeleport;bool travelNativeTried=false;
    std::unique_ptr<mod::serverinfo::Screen> infoScreen;mod::marker::KeyEdge infoEdge;std::future<mod::strand::Fetched> infoRead;
    // Hold F1: the co-op keys on the game's common telop (help.h). puppet.help (lab): "at <pivot> <x> <y> <stamp>" moves
    // it, "show <stamp>" / "hide <stamp>" hold and release the key for an unattended test.
    std::unique_ptr<mod::help::Page> helpPage;bool helpTried=false,helpHeld=false;Background<mod::help::Api> helpJob;std::filesystem::path helpCommand;
    void tickHelp(uint64_t now){
        if(!config.helpPage)return;
#ifndef MOD_FAKE_NETWORK
        if(!helpPage&&!helpTried){
            auto* sp=&*sampler;if(!helpJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;   // checked beside the game
            helpTried=true;
            try{helpPage=std::make_unique<mod::help::Page>(helpJob.job.get(),[this](const std::string& row){note(row.c_str());});note("HELP on: hold F1\n");}
            catch(const std::exception& e){note((std::string("HELP unavailable: ")+e.what()+"\n").c_str());}}
#endif
        if(!helpPage)return;
        if(commandWaiting(helpCommand)){
            auto text=takeCommand(helpCommand);
            std::istringstream in(text);std::string verb,stamp;in>>verb;mod::help::Place p=helpPage->place;
            if(verb=="at")in>>p.pivot>>p.x>>p.y;
            in>>stamp;
            if(stamp!=mod::runStamp())note("HELP ignored command for another process\n");
            else if(verb=="at"){helpPage->close();helpPage->place=p;std::ostringstream o;o<<"HELP at "<<p.pivot<<" "<<p.x<<" "<<p.y<<"\n";note(o.str().c_str());}
            else if(verb=="show"||verb=="hide")helpHeld=verb=="show";
        }
        mod::help::Facts f;f.ping=pingKey?pingKey:(config.groupPings&&crowd?mod::grouppings::PingKey:0);f.pingAim=!pingKey&&config.groupPings&&crowd;f.like=partnerMode()||(config.groupPings&&crowd);f.likeNear=!partnerMode()&&config.groupPings&&crowd;f.gestures=config.gestures;f.rescue=(config.groupRescue||config.groupPullFree)&&crowd&&keyFree(mod::rescue::Key)?mod::rescue::Key:0;f.pullFree=config.groupPullFree;f.ride=ride?config.passengerKey:0;f.route=config.routeRecordKey;
        f.handover=config.groupHandover&&crowd&&keyFree(config.handoverKey)?config.handoverKey:0;
        f.carry=config.groupCarry&&crowd&&keyFree(mod::carryplayer::Key)?mod::carryplayer::Key:0;
        f.load=config.groupLoad&&config.groupHandover&&crowd&&keyFree(config.handoverKey)?config.handoverKey:0;
        f.roster=config.groupRoster&&crowd&&keyFree(mod::roster::ListKey);
        f.routeTogether=config.routeTogether&&crowd;
        f.materials=config.testMode.on?config.testMode.materialsKey:0;f.story=config.storyResync!="off"?config.storyKey:0;f.debug=config.testMode.on&&debugMenu?mod::debugmenu::Key:0;f.server=infoScreen&&infoKeyFree()?mod::serverinfo::Key:0;f.chat=chatBox&&chatLink&&chatLink->counters().on&&keyFree(mod::chat::Key)?mod::chat::Key:0;
        f.quickChat=quickWheel&&chatLink&&chatLink->counters().on&&keyFree(mod::quickchat::Key)?mod::quickchat::Key:0;
        helpPage->tick(helpHeld||modKey(mod::help::Key),cache.available&&!cache.gated&&gameEvent&&!gameEvent(),f,now);
    }
    void tickNotices(uint64_t now) {
        if(!config.notices&&!noticeTest&&!config.strandNotices&&!routeTold&&!jobTold&&!config.testMode.on&&!config.chat&&!config.groupPings&&!config.groupOrders&&!config.groupReplays&&!config.groupSignals&&!config.groupHandover&&!config.lostCargoNotices&&!config.groupMaterials&&!config.groupRescue&&!config.travel&&!config.groupVoidouts&&!config.groupScan&&!config.groupTogether&&!config.groupCarry&&!config.groupBosses&&!config.groupPullFree&&!config.spectate)return;
#ifndef MOD_FAKE_NETWORK
        if(!noticeApi&&!noticeTried){
            auto* sp=&*sampler;if(!noticeJob.ready([sp]{return mod::notice::nativeApi(*sp);}))return;   // checked beside the game
            noticeTried=true;
            try{noticeApi=noticeJob.job.get();note("NOTICE on\n");}
            catch(const std::exception& e){note((std::string("NOTICE unavailable: ")+e.what()+"\n").c_str());}}
#else
        if(!noticeApi){mod::notice::Api a;a.show=[this](const std::u16string& text,uint8_t){fakeNotices.push_back(text);fakeNoticeColours.push_back(0);return true;};
            a.showColoured=[this](const mod::colours::Text& t,uint8_t){fakeNotices.push_back(t.text);fakeNoticeColours.push_back(t.rgb);return true;};noticeApi=a;}
#endif
        if(!noticeApi)return;
        if(noticeTest){noticeTest=false;note(noticeApi->show(u"Co-op mod: test notice.",mod::notice::PlainIcon)?"NOTICE test shown\n":"NOTICE test refused: no info log now\n");}
#ifndef MOD_MUTANT_STRAND_PARTNER
        if(!config.notices&&!config.strandNotices&&!routeTold&&!jobTold&&!config.testMode.on&&!config.chat&&!config.groupPings&&!config.groupOrders&&!config.groupReplays&&!config.groupSignals&&!config.groupHandover&&!config.lostCargoNotices&&!config.groupMaterials&&!config.groupRescue&&!config.travel&&!config.groupVoidouts&&!config.groupScan&&!config.groupTogether&&!config.groupCarry&&!config.groupBosses&&!config.groupPullFree&&!config.spectate)return;
#else
        if(!config.notices&&!config.testMode.on)return;   // the mutant: strand lines only beside the partner's notices
#endif
        if(!notices){notices=std::make_unique<mod::notice::Notifier>(*noticeApi,[this](const std::string& row){note(row.c_str());});
            if(config.group||!config.notices)notices->partnerless();}   // nobody is expected: no "No partner yet"
        {for(auto& line:routeLines)notices->route(line,now);routeLines.clear();}   // the route challenge's lines (tickRoute)
        {for(auto& line:jobLines)notices->route(line,now);jobLines.clear();}   // the job's lines (tickJobs)
        {for(auto& line:replayLines)notices->route(line,now);replayLines.clear();}   // boss replays together (replayStep), finished lines
        {for(auto& line:storyBossLines)notices->route(line,now);storyBossLines.clear();}   // story bosses together (tickStoryBoss)
        for(auto& line:testLines)notices->test(line,now);   // test mode's lines (tickTestMode), finished like the strand's
        testLines.clear();
        for(auto& line:chatLines)notices->chat(line.text,now,config.playerColours?line.rgb:0,line.nameUnits);   // what the players said (tickChat)
        chatLines.clear();
        for(auto& line:pingLines)notices->ping(line.text,now,line.rgb,line.nameUnits);   // the others' pings (tickGroupPings)
        pingLines.clear();
        for(auto& line:scanLines)notices->ping(line,now);   // the others' Odradek scans (tickGroupScan)
        scanLines.clear();
        for(auto& l:groupSignalLines)notices->event(l.kind,l.name,now);   // the players near: down, caught, calling (tickGroupSignals)
        groupSignalLines.clear();
        for(auto& line:handoverLines)notices->strand(line,now);   // cargo handed over (tickGroupHandover)
        handoverLines.clear();
        for(auto& line:rescueLines)notices->ping(line,now);   // blood given and taken (tickGroupRescue)
        rescueLines.clear();
        for(auto& line:carryLines)notices->ping(line,now);   // carrying and being carried (tickGroupCarry)
        carryLines.clear();
        for(auto& line:orderLines)notices->strand(line,now);   // orders taken together (tickGroupOrders), finished like the strand's
        orderLines.clear();
        for(auto& line:supplyLines)notices->strand(line,now);   // the builder's credits (tickGroupMaterials)
        supplyLines.clear();
        for(auto& line:voidLines)notices->strand(line,now);
        voidLines.clear();
        for(auto& line:deliveryLines)notices->strand(line,now);   // deliveries made together (tickGroupTogether)
        deliveryLines.clear();
        for(auto& line:spectateLines)notices->strand(line,now);
        spectateLines.clear();
        if(strandPoller&&config.strandNotices){for(auto& row:strandPoller->logs())note(row.c_str());for(auto& line:strandPoller->lines())notices->strand(line,now);}
#ifdef MOD_MUTANT_OFFER_LINES
        else if(strandPoller){for(auto& line:strandPoller->lines())notices->strand(line,now);}
#endif
        if(lostReader){for(auto& row:lostReader->logs())note(row.c_str());for(auto& line:lostReader->lines())notices->strand(line,now);}   // lost cargo delivered (lostStart)
        if(!config.notices){notices->tick(now,poseAvailable&&!inEvent,false,{});return;}
        bool connected=core&&core->connected();
        // Away: he reports an event or private room, or no pose of his has arrived (his game is at the title screen or
        // loading: without this a join was told at once, then "away" and "back" while he loaded).
        notices->call(now,connected,connected&&(cache.remote.state.flags&ds::Call));
        notices->link(now,connected,connected?core->presentationDelayMs():0);
        notices->status(now,connected,connected&&(cache.remote.state.flags&ds::Down),connected&&(cache.remote.state.flags&ds::Caught));
        notices->tick(now,poseAvailable&&!inEvent,connected,partnerName,connected&&((cache.remote.state.flags&ds::PrivateRoom)||!cache.remote.visible));
        notices->progress(now,connected,connected&&core->progressStatus()==ds::ProgressStatus::Mismatch);
    }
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
    static std::string keyName(unsigned vk){
        if((vk>='A'&&vk<='Z')||(vk>='0'&&vk<='9'))return std::string(1,char(vk));
        if(vk>=0x70&&vk<=0x87)return "F"+std::to_string(vk-0x6f);
        std::ostringstream o;o<<"key 0x"<<std::hex<<vk;return o.str();}
    static std::u16string wide(const std::string& t){return std::u16string(t.begin(),t.end());}
    // New debug actions share one parser/dispatcher for the menu and puppet.debug.
    mod::commands::DebugActions debugActions;
    struct VehicleBodyRequest {mod::vehiclebody::Probe probe;bool debug=false;};
    std::vector<VehicleBodyRequest> vehicleBodyRequests;uint64_t vehicleBodyPorter=0;
    void tickVehicleBodies(uint64_t now,bool gameContext){
        if(vehicleBodyRequests.empty()||!sampler)return;
        auto anchor=anchorNow();
        // Never let an old-world request acquire an actor after a load/porter change.
        if(vehicleBodyPorter!=anchor.entity){vehicleBodyRequests.clear();vehicleBodyPorter=anchor.entity;note("VEHICLEBODY cancelled: porter/world changed\n");return;}
        auto ui=mod::ui::read(*sampler,sampler->base,anchor.pose.available);
        const auto busy=mod::ui::LoadingMask|mod::ui::PausedMask|mod::ui::MenuMask|mod::ui::CutsceneMask;
        bool healthy=false;if(porterVitals){auto v=porterVitals(anchor.entity);healthy=v.known&&!v.dead&&!v.caught;}
        const bool safe=healthy&&anchor.pose.available&&!cache.gated&&!inEvent&&!cache.local.vehicle&&ui.flagsKnown&&!((ui.flags|ui.next)&busy);
        mod::vehiclebody::Gate g{mod::debugmenu::enabled(config)||config.parkedVehicles,config.puppetProbe,bool(gameContext),inWorldNow(),safe};
        // Both native APIs use the same actor reader and promotion adapter. Observations do not submit new requests.
        const auto* api=debugVehicles?&*debugVehicles:parkedApi?&*parkedApi:nullptr;
        if(!api)return;
        for(auto& p:vehicleBodyRequests){g.enabled=p.debug?mod::debugmenu::enabled(config):config.parkedVehicles;
            p.probe.step(now,g,*api,[this](const std::string& s){note((s+"\n").c_str());});}
        vehicleBodyRequests.erase(std::remove_if(vehicleBodyRequests.begin(),vehicleBodyRequests.end(),[](const auto& p){return p.probe.done();}),vehicleBodyRequests.end());
    }
    std::optional<mod::parked::Api> debugVehicles;
    std::optional<mod::commands::DebugAction> debugHealthWaiting;uint64_t debugHealthSince=0;
    static constexpr uint64_t DebugVehicleMs=20000;   // a body may come late: wait 20 s
    struct DebugVehicle {std::string id;uint64_t since=0;bool done=false;uint8_t kind=0;std::array<double,3> at{};std::set<uint64_t> before;};
    std::vector<DebugVehicle> debugVehicleRequests;uint64_t debugVehicleSerial=0,debugPorter=0,debugObserveAt=0;
    size_t debugVehiclesAsked=0;   // in this world (the cap; the requests themselves go once concluded)
    mod::testmode::Dropper debugDropper;
    struct DebugCargo {uint32_t key=0;std::array<double,3> at{};uint64_t since=0;std::set<std::pair<uint32_t,uint64_t>> before;};
    std::vector<DebugCargo> debugCargoRequests;
    static std::pair<uint32_t,uint64_t> debugCargoIdentity(const mod::cargo::Record& r){return {r.index,r.slot};}
    void debugLog(const std::string& s){if(!s.empty())note(("DEBUGACTION "+s+"\n").c_str());}
    bool debugReplayCode(int packed){
        if(packed<mod::commands::ReplayFirst+mod::commands::ReplayPacked||packed>mod::commands::ReplayLast+mod::commands::ReplayPacked)return false;
        const auto flow=gameFlow();
        if(!flow||!testWritable||!testWritable(flow+0x80,4)||!testWritable(flow+0x8c,1))return false;
        debugLog("replay trigger: checking porter flag signature; then flag call (0x1a,1,0), GF+0x80 code, GF+0x8c ready");
        const bool sent=writeReplayCode(packed-256,true,true);
        debugLog(sent?"replay trigger: flag call and blackboard writes returned":"refused: replay trigger failed its checks");return sent;
    }
    std::string debugApply(const mod::commands::DebugAction& action,uint64_t now){
        using K=mod::commands::DebugKind;auto anchor=anchorNow();
        mod::testmode::Gate gate;gate.gameThread=true;gate.porterReadable=anchor.entity&&anchor.pose.available;gate.inEvent=inEvent;
        if(porterVitals)gate.vitals=porterVitals(anchor.entity);
        const char* why=mod::testmode::refusal(gate);if(*why)return std::string("refused: ")+why;
        const auto status=testBlock?testBlock(anchor.entity):0;
        if(action.kind==K::Heal||action.kind==K::Stamina){
            if(!testWritable||!testPoke)return "refused: gauge writer unavailable";
            const auto r=mod::testmode::keepFull(gate,*sampler,status,action.kind==K::Heal,action.kind==K::Stamina,testWritable,testPoke);
            if(*r.refused)return std::string("refused: ")+r.refused;
            float value=0,maximum=0;const bool blood=action.kind==K::Heal;
            if(!status||!sampler->read(status+(blood?mod::testmode::BloodValue:mod::testmode::StaminaValue),&value,4)||!sampler->read(status+(blood?mod::testmode::BloodMax:mod::testmode::StaminaMax),&maximum,4)||!std::isfinite(value)||!std::isfinite(maximum)||maximum<=0||value!=maximum)return "refused: gauge readback is not full";
            return "observed: gauge full "+std::to_string(value);
        }
        if(action.kind==K::Battery){
            if(!testWritable||!testPoke)return "refused: battery writer unavailable";
            mod::testmode::keepBattery(gate,*sampler,status,anchor.entity,testWritable,testPoke);
            uint64_t battery=0;float v=0,m=0;
            if(!status||!sampler->read(anchor.entity+mod::testmode::EntityBattery,&battery,8)||!battery||!sampler->read(battery+mod::testmode::BatteryValue,&v,4)||!sampler->read(battery+mod::testmode::BatteryMax,&m,4)||!std::isfinite(v)||!std::isfinite(m)||m<=0||m>mod::testmode::GaugeCeiling||v!=m)return "refused: battery readback is not full";
            return "observed: porter battery full (vehicle charge unchanged)";
        }
        if(action.kind==K::Health){
            if(!rescueReady()){
                if(rescueTried)return "refused: the game's blood setter is unavailable (log: RESCUE)";
                debugHealthWaiting=action;debugHealthSince=now;   // set once the check beside the game is done (live gn192)
                return "queued: blood "+std::to_string(action.value)+" is set once the game's blood setter is checked (at most 15 s)";}
            if(!rescueApi->set(status,float(action.value)))return "refused: blood must be positive and at most the porter's maximum";
            float v=0,m=0;if(!rescueApi->read(status,v,m)||std::fabs(v-float(action.value))>.01f)return "refused: blood readback differs (continuous keep-full or game floor?)";
            return "observed: blood "+std::to_string(v);
        }
        if(action.kind==K::Cargo||action.kind==K::Material){
            const uint32_t key=action.kind==K::Cargo?uint32_t(action.value):mod::testmode::Materials[size_t(action.value)].hash;
            if(!cargoCreate||!testRecords)return "refused: cargo creator requires puppet_probe";
            if(!mod::commands::debugCatalogueKey([this](uint64_t p,void* v,size_t n){return sampler->read(p,v,n);},sampler->base,key))return "refused: key not found in the loaded catalogue";
            auto records=testRecords(mod::cargo::MaxRecords);debugDropper.observe(records,now);
            auto t=mod::puppet::transform(anchor.pose);auto drop=debugDropper.press(now,t.position,t.rotation[3],t.rotation[4],{key});
            if(drop.drops.empty())return "refused: "+drop.refused;
            DebugCargo pending;pending.key=key;pending.at=drop.drops[0].at;pending.since=now;
            for(auto& r:records)pending.before.insert(debugCargoIdentity(r));
            t.position=pending.at;cargoCreate(key,t);debugCargoRequests.push_back(std::move(pending));
            return "queued: real cargo key "+std::to_string(key)+" behind porter; awaiting a new world record";
        }
        if(action.kind==K::Truck||action.kind==K::Bike){
            if(!config.puppetProbe)return "refused: experimental vehicle body promotion requires puppet_probe";
            if(!mod::commands::debugVehicleRoom(debugVehiclesAsked))return "refused: four debug vehicle requests per world; reload to reset";
            if(!debugVehicles){
#ifdef MOD_FAKE_NETWORK
                debugVehicles=fakeParkedApi();
#else
                debugVehicles=mod::parked::nativeApi(*sampler);
#endif
            }
            mod::parked::Vehicle v;v.id="ydebug-"+std::to_string(std::hash<std::string>{}(mod::runStamp()))+"-"+std::to_string(++debugVehicleSerial);
            v.kind=action.kind==K::Truck?2:1;v.at.position=action.at;v.area=gameArea;
            {auto t=mod::puppet::transform(anchor.pose);bool sane=true;for(float r:t.rotation)sane=sane&&std::isfinite(r)&&std::fabs(r)<=1.01f;
                if(sane)v.at.rotation=t.rotation;}   // facing the way the porter faces, so it lies along his line of sight
            DebugVehicle request{v.id,now,false,v.kind,action.at,{}};
            if(debugVehicles->unitActors)for(auto& a:debugVehicles->unitActors(v.kind))request.before.insert(a.actor);   // what the unit had
            if(!debugVehicles->spawn(v))return "refused: vehicle unit/resource unavailable";
            if(vehicleBodyPorter!=anchor.entity)vehicleBodyRequests.clear();
            vehicleBodyPorter=anchor.entity;vehicleBodyRequests.push_back({mod::vehiclebody::Probe(v,request.before,now),true});
            debugVehicleRequests.push_back(std::move(request));++debugVehiclesAsked;
            return "queued: UNVERIFIED actor-backed vehicle "+v.id+"; may be saved; prompt/driving not established";
        }
        return "refused: unknown action";
    }
    // The private room has been controllable (StayPrivateRoom) since it was entered: a later PrivateRoom + Cutscene is
    // the figures view, not the room's entry cutscene (commands.h, "Boss Battle replays").
    bool debugRoomSettled=false;
    void tickDebugActions(uint64_t now){
        if(!sampler||modFolder.empty())return;
        const auto file=modFolder/"puppet.debug";
        const bool wanted=commandWaiting(file);
        const bool on=mod::debugmenu::enabled(config);
        if(on)rescueReady();   // the blood setter's check starts beside the game as soon as the actions are on
        if(on&&!wanted&&!debugActions.waiting()){   // follow the room while idle, cheaply
            const int room=inPrivateRoom();
            if(room!=1)debugRoomSettled=false;
            else if(!debugRoomSettled){auto ui=mod::ui::read(*sampler,sampler->base,true);
                if(ui.flagsKnown&&(ui.flags&mod::ui::bit(3))&&(ui.flags&mod::ui::bit(39)))debugRoomSettled=true;}
        }
        if(!wanted&&!debugActions.waiting()&&debugCargoRequests.empty()&&debugVehicleRequests.empty()&&!debugHealthWaiting)return;
        auto anchor=anchorNow();
        if(debugPorter!=anchor.entity){
            debugDropper=mod::testmode::Dropper{};debugCargoRequests.clear();debugVehicleRequests.clear();debugVehiclesAsked=0;debugPorter=anchor.entity;
            if(debugHealthWaiting){debugHealthWaiting.reset();debugLog("refused: blood not set: the porter changed while the setter was checked");}
        }
        mod::commands::DebugState state;state.enabled=on;state.thread=true;state.identity=anchor.entity;
        if(porterVitals){auto vitals=porterVitals(anchor.entity);state.healthy=anchor.pose.available&&vitals.known&&!vitals.dead&&!vitals.caught;}
        state.world=inWorldNow();
        auto ui=mod::ui::read(*sampler,sampler->base,anchor.pose.available);
        const uint64_t flags=ui.flags|ui.next;
        state.room=inPrivateRoom()==1&&ui.flagsKnown&&(ui.flags&mod::ui::bit(3));
        if(!state.room)debugRoomSettled=false;else if(ui.flags&mod::ui::bit(39))debugRoomSettled=true;
        state.settled=state.room&&debugRoomSettled;
        state.figures=state.settled&&(ui.flags&mod::ui::bit(6));   // live: the figures view reads PrivateRoom + Cutscene
        // In the room the figures view is a cutscene, so the room's own gate leaves cutscenes out.
        const auto stop=mod::ui::LoadingMask|mod::ui::PausedMask|mod::ui::MenuMask|mod::ui::bit(13)|mod::ui::bit(15)|mod::ui::bit(42)|mod::ui::bit(43);
        const auto forbidden=stop|mod::ui::CutsceneMask;
        state.busy=!ui.flagsKnown||(flags&(state.room?stop:forbidden))||(!state.room&&!state.world);
#ifdef MOD_FAKE_NETWORK
        state.busy=inEvent;
#endif
        mod::commands::DebugApi api;
        api.apply=[this,now](const mod::commands::DebugAction& a){return debugApply(a,now);};
        api.replayCode=[this](int code){return debugReplayCode(code);};
        try{
            debugLog(debugActions.poll(state,api,now));
            if(wanted){const auto text=takeCommand(file,"debug");auto action=mod::commands::parseDebug(text,mod::runStamp());
                debugLog(action?debugActions.run(*action,state,api,now):"refused: malformed debug command or wrong stamp");}
            if(debugHealthWaiting&&(!state.enabled||(rescueTried&&!rescueApi)||now>=debugHealthSince+15000)){debugHealthWaiting.reset();
                debugLog(state.enabled&&!rescueApi&&rescueTried?"refused: the game's blood setter is unavailable (log: RESCUE)":"refused: blood not set within 15 s (setter check, a game event or the gate)");}
            if(!state.enabled||!state.healthy||state.busy||now<debugObserveAt)return;
            if(debugHealthWaiting&&rescueApi&&state.world&&!state.room){auto a=*debugHealthWaiting;debugHealthWaiting.reset();debugLog(debugApply(a,now));}
            debugObserveAt=now+500;
            if(!debugCargoRequests.empty()&&testRecords){auto records=testRecords(mod::cargo::MaxRecords);debugDropper.observe(records,now);
                for(auto it=debugCargoRequests.begin();it!=debugCargoRequests.end();){bool found=false;
                    for(auto& r:records){double d=0;for(size_t k=0;k<3;++k)d+=(r.position[k]-it->at[k])*(r.position[k]-it->at[k]);
                        if(r.hash==it->key&&mod::cargo::location(r)==mod::cargo::InWorld&&!it->before.count(debugCargoIdentity(r))&&d<=4){found=true;debugLog("observed: cargo key "+std::to_string(r.hash)+" record "+std::to_string(r.index));break;}}
                    if(found||now>=it->since+10000){if(!found)debugLog("refused: cargo request timed out without a new matching record");it=debugCargoRequests.erase(it);}else ++it;}}
            // The new vehicle is the unit's new actor at the asked spot (parked::arrival); whether the id route (`copies`)
            // names it too is logged, as are the actor's source bits and id (live gn192: `copies` did not).
            if(debugVehicles){auto copies=debugVehicles->copies();for(auto& request:debugVehicleRequests)if(!request.done){
                auto named=copies.find(request.id);const bool byId=named!=copies.end()&&named->second.actor&&named->second.entity;
                std::optional<mod::parked::UnitActor> found;if(debugVehicles->unitActors)found=mod::parked::arrival(debugVehicles->unitActors(request.kind),request.before,request.at);
                if(found){request.done=true;double d=0;for(size_t k=0;k<3;++k)d+=(found->at[k]-request.at[k])*(found->at[k]-request.at[k]);
                    std::ostringstream o;o.setf(std::ios::fixed);o.precision(2);
                    o<<"observed: actor and entity for "<<request.id<<" "<<std::sqrt(d)<<" m from the asked spot (actor 0x"<<std::hex<<found->actor<<", source bits 0x"<<found->flags<<std::dec
                     <<", id '"<<found->id<<"', "<<(byId?"named by id":"not named by id")<<"); check Use Vehicle and driving live";debugLog(o.str());}
                else if(byId){request.done=true;debugLog("observed: actor and entity for "+request.id+" (by id only; not found new at the asked spot); check Use Vehicle and driving live");}
                else if(now>=request.since+DebugVehicleMs){request.done=true;
                    std::ostringstream o;o<<"refused: vehicle request timed out without actor and entity: "<<request.id;
                    if(debugVehicles->unitActors){if(auto bare=mod::parked::arrival(debugVehicles->unitActors(request.kind),request.before,request.at,false)){
                        double d=0;for(size_t k=0;k<3;++k)d+=(bare->at[k]-request.at[k])*(bare->at[k]-request.at[k]);o.setf(std::ios::fixed);o.precision(2);
                        o<<"; a new actor stands "<<std::sqrt(d)<<" m from the asked spot without an entity (actor 0x"<<std::hex<<bare->actor<<", source bits 0x"<<bare->flags<<std::dec
                         <<", LOD "<<bare->lod<<", id '"<<bare->id<<"', "<<(named!=copies.end()?"named by id":"not named by id")<<"): nothing drawn";}
                        else o<<"; no new actor of that unit near the asked spot";}
                    debugLog(o.str());}}}
            // Concluded requests go: an empty list lets this tick return early again.
            debugVehicleRequests.erase(std::remove_if(debugVehicleRequests.begin(),debugVehicleRequests.end(),[](const DebugVehicle& r){return r.done;}),debugVehicleRequests.end());
        }catch(const std::exception& e){debugLog(std::string("refused: ")+e.what());}
    }
    void tickTestMode(uint64_t now){
        const auto& t=config.testMode;if(!t.on||!sampler)return;
        auto anchor=anchorNow();const bool readable=anchor.entity&&anchor.pose.available;
        if(!testNoted){testNoted=true;testStamina=t.stamina;testBlood=t.blood;testBattery=t.battery;
            auto missing=mod::testmode::missingNames();
            note(("TESTMODE on: materials "+(t.materialsKey?"on "+keyName(t.materialsKey)+(missing.empty()?std::string():" (no crate known yet for "+missing+")"):std::string("off"))
                  +", stamina "+(t.stamina?"on":"off")+", blood "+(t.blood?"on":"off")
                  +(t.battery?", battery on (the porter's; a vehicle's charge field is not known for this build)":", battery off")+"\n").c_str());}
        if(!testAnnounced&&readable&&!inEvent){testAnnounced=true;
            std::string what=t.stamina&&t.blood?"unlimited stamina and blood":t.stamina?"unlimited stamina":t.blood?"unlimited blood":"";
            std::string keys=t.materialsKey&&testCreate?keyName(t.materialsKey)+" drops material crates":"";
            testLines.push_back(wide("Test mode is on"+(what.empty()&&keys.empty()?std::string("."):": "+what+(what.empty()||keys.empty()?"":"; ")+keys+".")));}
        mod::testmode::Gate gate;gate.gameThread=true;gate.porterReadable=readable;gate.inEvent=inEvent;
        if(readable&&porterVitals)gate.vitals=porterVitals(anchor.entity);
        // Materials: what of his crates still lies on the ground, twice a second while he has some out (quick scans up to
        // the mark of a full one, a full scan every 4 s, as the shared cargo reads the table); then the key.
        if(t.materialsKey&&testCreate){
            if(testRecords&&testDropper.onGround()&&now>=testReadAt){testReadAt=now+500;const bool full=now>=testFullAt;if(full)testFullAt=now+mod::activeTimers().cargoFullScanMs;
                auto records=testRecords(full?mod::cargo::MaxRecords:testLimit);if(full)testLimit=mod::cargo::scanLimit(records);
                testDropper.observe(records,now);}
            if(testEdge.pressed(modKey(t.materialsKey),now)){
                const char* why=mod::testmode::refusal(gate);mod::testmode::Dropper::Result r;
                if(*why)r.refused=why;
                else{auto tr=mod::puppet::transform(anchor.pose);r=testDropper.press(now,tr.position,tr.rotation[3],tr.rotation[4],mod::testmode::knownHashes());}
                if(r.drops.empty()){++testRefused;note(("TESTMODE materials refused: "+r.refused+"\n").c_str());
                    if(r.refused.find("on the ground")!=std::string::npos)testLines.push_back(wide("Test mode: "+std::to_string(mod::testmode::Dropper::MaxOnGround)+" of your crates are on the ground already."));}
                else{
                    for(auto& d:r.drops){mod::puppet::Transform at;at.position=d.at;at.rotation={1,0,0,0,1,0,0,0,1};testCreate(d.hash,at);}
                    ++testSets;testCrates+=unsigned(r.drops.size());
                    note(("TESTMODE materials dropped: "+std::to_string(r.drops.size())+" crates, "+std::to_string(testDropper.onGround())+" of yours on the ground\n").c_str());
                    testLines.push_back(u"Test mode: materials dropped.");}
            }
        }
        // Blood and stamina, ten times a second.
#ifndef MUTANT_TESTMODE_MENU_IGNORED
        const bool keepBlood=testBlood,keepStamina=testStamina,keepBattery=testBattery;
#else
        const bool keepBlood=t.blood,keepStamina=t.stamina,keepBattery=t.battery;
#endif
        if((keepBlood||keepStamina||keepBattery)&&now>=testGaugeAt){testGaugeAt=now+100;
            const uint64_t block=readable&&testBlock?testBlock(anchor.entity):0;
            auto k=mod::testmode::keepFull(gate,*sampler,block,keepBlood,keepStamina,testWritable,testPoke);
            testBloodWrites+=k.blood;testStaminaWrites+=k.stamina;
            if(keepBattery)testBatteryWrites+=mod::testmode::keepBattery(gate,*sampler,block,anchor.entity,testWritable,testPoke);
            if(testGaugeWhy!=k.refused){testGaugeWhy=k.refused;note(*k.refused?("TESTMODE gauges not kept: "+testGaugeWhy+"\n").c_str():"TESTMODE gauges kept full\n");}
        }
    }
    bool dialogReady(){
        if(dialogState==0){
#ifndef MOD_FAKE_NETWORK
            auto* sp=&*sampler;if(!dialogJob.ready([sp]{return mod::dialog::nativeApi(*sp);}))return false;   // checked beside the game
            try{dialogApi=dialogJob.job.get();dialogState=1;}catch(const std::exception& e){dialogState=2;note((std::string("DIALOGUE unavailable: ")+e.what()+"\n").c_str());}
#else
            mod::dialog::Api api;
            api.free=[this]{return !fakeDialogUp;};api.showing=[this]{return fakeDialogUp;};
            api.open=[this](const mod::dialog::Request& r){fakeDialogUp=true;fakeDialogAnswer=mod::dialog::NoAnswer;fakeDialogBody=r.body;return true;};
            api.take=[this]{auto v=fakeDialogAnswer;fakeDialogAnswer=mod::dialog::NoAnswer;if(v!=mod::dialog::NoAnswer)fakeDialogUp=false;return v;};
            dialogApi=api;dialogState=1;
#endif
        }
        return dialogState==1;
    }
    bool inWorldNow(){return cache.available&&!cache.gated&&gameEvent&&!gameEvent();}
    void tickDebugMenu(uint64_t now){
        if(!config.testMode.on||!testNoted||!sampler||!dialogReady())return;
        if(!debugMenu){
            debugMenu=std::make_unique<mod::debugmenu::Menu>(*dialogApi,std::vector<mod::debugmenu::Item>{{u"Unlimited stamina",&testStamina},{u"Unlimited blood",&testBlood},{u"Unlimited battery (not vehicles yet)",&testBattery}},
                [this](const std::string& row){note(row.c_str());});
            note("DEBUGMENU on: F3\n");
        }
        debugMenu->tick(debugEdge.pressed(modKey(mod::debugmenu::Key),now),inWorldNow(),now);
    }
    // F7: the debug menu (debugmenu.h, docs/debug-menu.md), with debug_menu or test mode. Its commands go to the shared
    // command path (commandInbox); puppet.menu (lab): "open", "close", "key up|down|left|right|enter|back|pgup|pgdn",
    // "run ID [V...]", each with the run's stamp.
    std::unique_ptr<mod::debugmenu::Panel> debugPanel;Background<mod::help::Api> panelHudJob;bool panelHudTried=false;std::optional<mod::help::Api> panelHud;
    mod::marker::KeyEdge panelEdge;uint16_t panelPad=0;bool panelKeysTaken=false;mod::chat::Keyboard panelKeys;
    std::mutex menuEchoLock;std::deque<std::string> menuEchoLines;std::atomic<bool> menuListening{false};
    void menuEcho(const char* s){
        if(!menuListening.load(std::memory_order_relaxed)||!s)return;
        std::lock_guard<std::mutex> l(menuEchoLock);if(menuEchoLines.size()<16)menuEchoLines.emplace_back(s);
    }
    std::string commandReady(const std::string& f){
        auto has=[](const std::filesystem::path& p){return !p.empty();};
        const std::string lab="needs puppet_probe (the lab's command files)";
        if(f=="puppet.debug")return mod::debugmenu::enabled(config)?"":"needs debug_menu or test mode";
        if(f=="puppet.job")return jobGlue&&has(jobCommand)?"":"needs jobs";
        if(f=="puppet.cargo")return has(cargoCommand)&&cargoCreate?"":lab;
        if(f=="puppet.ride")return has(rideCommand)?"":lab;
        if(f=="puppet.double")return has(twinCommand)&&twin?"":lab;
        if(f=="puppet.gear")return has(gearCommand)&&gears?"":"needs puppet_probe and the gear copies";
        if(f=="puppet.marker")return has(markerCommand)?"":lab;
        if(f=="puppet.story")return config.puppetProbe&&has(storyCommand)?"":lab;
        if(f=="puppet.ui")return has(uiCommand)?"":lab;
        if(f=="puppet.vehicle")return vehicleMonitor&&has(vehicleCommand)?"":"no vehicle reader here";
        if(f=="puppet.environment")return environmentReader&&has(environmentCommand)?"":"no environment reader here";
        if(f=="puppet.help")return helpPage&&has(helpCommand)?"":"needs help_page";
        if(f=="puppet.chat")return chatBox&&has(chatCommand)?"":"needs chat";
        if(f=="puppet.spectate")return spectator&&has(spectateCommand)?"":"needs spectate";
        if(f=="puppet.map")return mapLink&&has(mapCommand)?"":"needs player_map";
        if(f=="puppet.zipline")return config.groupZiplines&&!modFolder.empty()?"":"needs group_ziplines";
        return "not a command file of this mod";
    }
    std::string panelStatus(){
        std::ostringstream o;o.setf(std::ios::fixed);o.precision(0);
        if(cache.available)o<<"At "<<cache.local.position[0]<<" "<<cache.local.position[2]<<" "<<cache.local.position[1];else o<<"Not in the world";
        o<<(inEvent?" | game event":"")<<" | players near "<<othersShown.size()<<" | commands "<<commandInbox.taken()<<"/"<<commandInbox.posted();
        if(config.testMode.on)o<<" | test mode";
        return o.str();
    }
    void tickDebugPanel(uint64_t now){
        if(!mod::debugmenu::enabled(config)||!sampler)return;
        if(!panelHud){
#ifndef MOD_FAKE_NETWORK
            if(panelHudTried)return;
            auto* sp=&*sampler;if(!panelHudJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;   // checked beside the game
            panelHudTried=true;
            try{panelHud=panelHudJob.job.get();}catch(const std::exception& e){note((std::string("DEBUGMENU panel unavailable: ")+e.what()+"\n").c_str());return;}
#else
            mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& text,const mod::help::Place&){fakeTelop=text;return true;};a.hide=[this]{fakeTelop.clear();};panelHud=a;
#endif
        }
        if(!debugPanel){
            mod::debugmenu::Facts f;
            if(config.testMode.on){f.stamina=&testStamina;f.blood=&testBlood;f.battery=&testBattery;f.materialsKey=config.testMode.materialsKey;}
            f.handoverKey=config.groupHandover?config.handoverKey:0x48;f.passengerKey=config.partnerVehicle||config.othersVehicles?config.passengerKey:0;
            f.routeKey=config.routeRecordKey;f.storyKey=config.storyResync!="off"?config.storyKey:0;f.materials=mod::testmode::knownHashes();
            f.strandbox=editor!=nullptr;f.jobBoard=jobBoard!=nullptr;
            mod::debugmenu::Hooks h;h.stamp=mod::runStamp();
            h.ready=[this](const std::string& file){return commandReady(file);};
            h.post=[this](const std::string& file,const std::string& text){return commandInbox.post(file,text,mod::nowMs());};
            h.press=[](unsigned vk,uint64_t holdMs){const uint64_t from=mod::nowMs()+150;   // after the menu has given the keys back
                menuKeyUntil.store(0);menuKey.store(vk,std::memory_order_release);menuKeyFrom.store(from);menuKeyUntil.store(from+holdMs);};
            h.status=[this]{return panelStatus();};
            h.context=[this]{mod::debugmenu::Context c;if(cache.available){c.hereKnown=true;c.here={cache.local.position[0],cache.local.position[2],cache.local.position[1]};}
                auto anchor=anchorNow();   // his facing: rotation row 1 in the ground plane, as test mode's crates use it
                if(anchor.entity&&anchor.pose.available){auto t=mod::puppet::transform(anchor.pose);const double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                    if(std::isfinite(l)&&l>0.5){c.facingKnown=true;c.forward={fx/l,fy/l};}}
                return c;};
            mod::debugmenu::Hud hud;auto api=*panelHud;mod::help::Place place;place.x=140;place.y=120;
            hud.show=[api,place](const std::u16string& title,const std::u16string& body){return api.show(title,body,place);};hud.hide=api.hide;
            debugPanel=std::make_unique<mod::debugmenu::Panel>(mod::debugmenu::catalogue(f),std::move(h),std::move(hud),[this](const std::string& row){note(row.c_str());});
#ifndef MOD_FAKE_NETWORK
            panelKeys=mod::chat::nativeKeyboard();
#else
            panelKeys.take=[]{return true;};panelKeys.give=[]{};panelKeys.presses=[]{return std::vector<mod::chat::Press>{};};
#endif
            menuListening=true;
            note("DEBUGMENU panel on: F7 (pad: both sticks)\n");
        }
        for(auto& d:commandInbox.expire(now)){
            auto line="not taken in "+std::to_string(mod::commands::TakeWithinMs/1000)+" s: "+d.file+" "+d.text.substr(0,d.text.find(' '));
            debugPanel->note(line);note(("DEBUGMENU "+line+"\n").c_str());}
        std::vector<mod::debugmenu::Nav> keys;bool toggle=false;
        const auto menuFile=modFolder.empty()?std::filesystem::path():modFolder/"puppet.menu";
        if(commandWaiting(menuFile)){
            auto cmd=mod::debugmenu::parseScripted(takeCommand(menuFile),mod::runStamp());
            using K=mod::debugmenu::Scripted::Kind;
            if(cmd.kind==K::Open)toggle=!debugPanel->isOpen();
            else if(cmd.kind==K::Close){if(debugPanel->isOpen())toggle=true;}
            else if(cmd.kind==K::Key&&jobBoard&&jobBoard->shown())jobBoardKey(cmd.key);   // the job board has the telop
            else if(cmd.kind==K::Key&&editor&&editor->shown()){   // Strandbox has the telop: the key is its
                using N=mod::debugmenu::Nav;using E=mod::jobeditor::Key;const N k=cmd.key;
                strandboxKey(k==N::Up?E::Up:k==N::Down?E::Down:k==N::Left?E::Left:k==N::Right?E::Right:k==N::Enter?E::Enter:k==N::Back?E::Back:k==N::PageUp?E::PageUp:E::PageDown,now);}
            else if(cmd.kind==K::Key)keys.push_back(cmd.key);
            else if(cmd.kind==K::Run)debugPanel->run(cmd.id,cmd.values,now);
            else note("DEBUGMENU ignored command for another process or malformed command\n");
        }
        const bool typing=chatBox&&chatBox->typing();
        if(panelEdge.pressed(!typing&&!spectating()&&rawKeyDown(mod::debugmenu::PanelKey),now))toggle=true;
        uint16_t pad=mod::debugmenu::nativePad();
        if(padShared.enabled.load(std::memory_order_acquire)){   // a pad script's buttons too (the proxy gives them to the game; live gn164)
            std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;if(padShared.player.sample(mod::nowMs(),g))pad|=g.buttons;}
        if(mod::debugmenu::padChord(panelPad,pad))toggle=true;
        else if(debugPanel->isOpen())for(auto k:mod::debugmenu::padKeys(panelPad,pad))keys.push_back(k);
        panelPad=pad;
        const bool allowed=inWorldNow()&&!typing&&!spectating()&&!(quickWheel&&quickWheel->open())&&!(debugMenu&&debugMenu->open())&&!(infoScreen&&infoScreen->open())&&(!dialogApi||dialogApi->free());
        if(toggle&&!debugPanel->isOpen()&&strandboxToggle())toggle=false;   // a Strandbox draft open: F7 shows or hides it
        if(toggle){
            if(debugPanel->isOpen())debugPanel->close();
            else if(allowed)debugPanel->open(now);
            else note("DEBUGMENU panel not now: not in the world, a game event, or another menu is up\n");}
        if(debugPanel->isOpen()&&!panelKeysTaken){panelKeysTaken=panelKeys.take();}
        if(panelKeysTaken)for(auto& p:panelKeys.presses()){
            using P=mod::chat::Press;
            switch(p.kind){case P::Up:keys.push_back(mod::debugmenu::Nav::Up);break;case P::Down:keys.push_back(mod::debugmenu::Nav::Down);break;
                case P::Left:keys.push_back(mod::debugmenu::Nav::Left);break;case P::Right:keys.push_back(mod::debugmenu::Nav::Right);break;
                case P::PageUp:keys.push_back(mod::debugmenu::Nav::PageUp);break;case P::PageDown:keys.push_back(mod::debugmenu::Nav::PageDown);break;
                case P::Enter:keys.push_back(mod::debugmenu::Nav::Enter);break;case P::Escape:case P::Back:keys.push_back(mod::debugmenu::Nav::Back);break;default:break;}}
        for(auto k:keys)debugPanel->key(k,now);
        {std::deque<std::string> lines;{std::lock_guard<std::mutex> l(menuEchoLock);lines.swap(menuEchoLines);}
         for(auto& line:lines)debugPanel->heard(line,now);}
        debugPanel->tick(allowed,now);
        if(!debugPanel->isOpen()&&panelKeysTaken){panelKeysTaken=false;if(!typing)panelKeys.give();}
        menuOpenNow.store(debugPanel->isOpen(),std::memory_order_relaxed);
    }
    // The address the page reads: this game's server from online_server, whose form the config has checked.
    struct ServerAt {uint32_t address=0;uint16_t port=0;std::string base;};
    std::optional<ServerAt> serverAt() const {
        const std::string& url=config.onlineServer;if(url.empty())return std::nullopt;
        const size_t colon=url.find(':',7),slash=url.find('/',7);if(colon==std::string::npos||slash==std::string::npos)return std::nullopt;
        auto address=mod::peerAddress(url.substr(7,colon-7));if(!address)return std::nullopt;
        ServerAt at;at.address=*address;at.port=uint16_t(std::stoul(url.substr(colon+1,slash-colon-1)));at.base=mod::serverApiBase(url).value_or(std::string());return at;
    }
    bool keyFree(unsigned k) const {return config.passengerKey!=k&&config.storyKey!=k&&config.routeRecordKey!=k&&config.testMode.materialsKey!=k;}
    mod::travel::State travelState(uint64_t now){
        mod::travel::State s;s.play=inWorldNow()&&!(cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught|ds::Passenger))&&provider&&!provider->isInCutsceneOrLoading()&&!rider.riding()&&!(anchorNow().entity&&doubleBusy(anchorNow().entity))&&!(chatBox&&chatBox->typing());
        mod::vehicle::Reader reader(*sampler);auto v=reader.read(mod::nowUs());
        if(v.available&&v.coherent)s.vehicle=v.riding;
        s.cases=routeCases(now,true);return s;
    }
    void tickTravel(uint64_t now){
        if(!config.travel||!sampler)return;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        // The native signature scan reads the image; do it once beside the game, never while confirming a move.
        if(!travelNativeTried){auto* sp=&*sampler;if(travelNativeJob.ready([sp]{return mod::join::nativeTeleport(*sp);})){
            travelNativeTried=true;try{travelTeleport=travelNativeJob.job.get();}
            catch(const std::exception& e){note((std::string("TRAVEL unavailable: ")+e.what()+"\n").c_str());}}}
#endif
        if(travelMover){auto line=travelMover->tick(now);if(!line.empty()){note(("TRAVEL "+line).c_str());chatLines.emplace_back(travelMover->stage()==mod::join::Mover::Stage::Done?u"Travel complete.":u"Travel landing check failed. See the co-op log.");}}
        if(travelMenu)if(auto id=travelMenu->tick(inWorldNow(),now)){
            const bool busy=travelMover&&travelMover->stage()==mod::join::Mover::Stage::Settling;
            if(!busy){travelWanted=*id;travelNextPoll=0;chatLines.emplace_back(u"Asking the server for travel...");}}
        if(travelOpen&&!inWorldNow())travelOpen=false;
        if(travelOpen&&dialogReady()&&dialogApi->free()){
            travelOpen=false;
            if(now<travelLastAnswer||now-travelLastAnswer>(travelAnswer.on?mod::travel::FreshMs:mod::travel::OffPollMs+mod::travel::FreshMs)||!travelAnswer.read)chatLines.emplace_back(u"Travel: waiting for the server. Try P again.");
            else if(!travelAnswer.on)chatLines.emplace_back(u"Travel is off on this server.");
            else{if(!travelMenu)travelMenu=std::make_unique<mod::travel::Menu>(*dialogApi);travelMenu->start(travelAnswer.players,now);}}
        if(travelRead.valid()){
            if(travelRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            auto got=travelRead.get();
            if(!travelPending.empty()){
                auto granted=got.status==200?mod::travel::grant(got.body):std::nullopt;
                if(!granted){chatLines.emplace_back(got.status==429?u"Travel is cooling down.":u"Travel refused or the server did not answer.");note(("TRAVEL request refused: HTTP "+std::to_string(got.status)+"\n").c_str());}
                else{
                    std::vector<std::array<double,3>> positions;uint64_t manager=0;bool known=false;
                    if(sampler->readStrict(sampler->base+0x7bf4960,&manager,8)&&manager){
                        // Refuse a partially readable table: readTable's normal per-record fallback is for display only.
                        std::vector<uint8_t> raw(mod::structures::MaxRecords*mod::structures::Stride);
                        known=sampler->readStrict(manager+mod::structures::TableEnd-raw.size(),raw.data(),raw.size());
                        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
                        if(known){auto decoded=mod::travel::structures(raw,sampler->base,imageSize);known=bool(decoded);if(decoded)positions=std::move(*decoded);}}
                    auto plan=travelDecision.take(*granted,travelState(now),gameArea,now,positions,known&&travelEntity&&travelEntity==anchorNow().entity);
                    if(plan){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                        try{
                            mod::join::MoveApi api;auto* sp=&*sampler;auto v=std::make_shared<mod::vehicle::Reader>(*sampler);
                            api.porter=[sp]{return mod::join::readPorter(*sp);};
                            const unsigned limit=granted->cases;api.gameplay=[this,limit]{return mod::travel::ready(travelState(mod::nowUs()/1000),limit);};
                            api.riding=[v]()->std::optional<bool>{auto s=v->read(mod::nowUs());if(!s.available||!s.coherent)return {};return s.riding;};
                            api.teleport=travelTeleport;travelMover=std::make_unique<mod::join::Mover>(std::move(api));
                            note(("TRAVEL "+travelMover->start(*plan,now)).c_str());
                            if(travelMover->stage()!=mod::join::Mover::Stage::Settling)chatLines.emplace_back(u"Travel could not move this porter.");
                        }catch(const std::exception& e){note((std::string("TRAVEL unavailable: ")+e.what()+"\n").c_str());chatLines.emplace_back(u"Travel is unavailable on this game build.");}
#else
                        chatLines.emplace_back(u"Travel native move unavailable in this build.");
#endif
                    }else{chatLines.emplace_back(u"Travel refused: player state, stale answer or landing near a structure.");note("TRAVEL refused local state, answer age, region or landing\n");}
                }
                travelPending.clear();
            }else{
                travelAnswer=got.status==200?mod::travel::parse(got.body):mod::travel::Answer{};travelLastAnswer=now;
                for(auto& line:travelAnswer.news)chatLines.emplace_back(line);
            }
        }
        if(now<travelNextPoll)return;
        auto at=serverAt();if(!at)return;
        if(travelMover&&travelMover->stage()==mod::join::Mover::Stage::Settling)travelWanted.clear();
        travelPending=std::move(travelWanted);travelWanted.clear();
        if(!travelPending.empty()){travelDecision.request(travelPending,now);travelEntity=anchorNow().entity;}
        const auto data=mod::travel::body(travelState(now),travelPending);const auto a=*at;const auto token=config.strandToken;
        travelNextPoll=now+mod::travel::pollMs(travelAnswer,!travelPending.empty());
        travelRead=std::async(std::launch::async,[a,token,data]{return mod::strand::post(a.address,a.port,a.base+"/coop/travel",token,data,mod::strand::ConnectMs);});
    }
    bool infoKeyFree() const {return keyFree(mod::serverinfo::Key);}
    void tickChat(uint64_t now){
        if(!config.chat||!sampler)return;
        if(!chatHud){
#ifndef MOD_FAKE_NETWORK
            if(chatHudTried)return;
            auto* sp=&*sampler;if(!chatHudJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;
            chatHudTried=true;
            try{chatHud=chatHudJob.job.get();}catch(const std::exception& e){note((std::string("CHAT unavailable: ")+e.what()+"\n").c_str());return;}
#else
            mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& text,const mod::help::Place&){fakeTelop=text;return true;};a.hide=[this]{fakeTelop.clear();};chatHud=a;
#endif
        }
        if(!chatLink){
            auto at=serverAt();if(!at){note("CHAT unavailable: no server address\n");config.chat=false;return;}
            const std::string target=at->base+"/coop/chat",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            chatLink=std::make_unique<mod::chat::Link>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::chat::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::chat::Result{r.status,r.body};});
            mod::chat::Hud hud;auto api=*chatHud;mod::help::Place place;place.y=700;
            hud.show=[api,place](const std::u16string& title,const std::u16string& text){return api.show(title,text,place);};hud.hide=api.hide;
            chatBox=std::make_unique<mod::chat::Box>(hud,mod::chat::nativeKeyboard(),[this](const std::string& line){chatLink->say(line);},[this](const std::string& row){note(row.c_str());});
            note(keyFree(mod::chat::Key)?"CHAT on: Y\n":"CHAT off: Y is another key of this game's config\n");
        }
        for(auto& line:chatLink->takeColoured())chatLines.push_back(line);
        std::vector<mod::chat::Press> scripted;
        if(commandWaiting(chatCommand)){
            auto text=takeCommand(chatCommand);std::istringstream in(text);std::vector<std::string> words;std::string w;while(in>>w)words.push_back(w);
            if(words.size()<2||words.back()!=mod::runStamp())note("CHAT ignored command for another process\n");
            else if(words[0]=="open")chatOpenCommand=true;
            else if(words[0]=="enter")scripted.push_back({mod::chat::Press::Enter,0});
            else if(words[0]=="esc")scripted.push_back({mod::chat::Press::Escape,0});
            else if(words[0]=="type"&&words.size()==3)for(char c:words[1])scripted.push_back({mod::chat::Press::Char,c=='_'?u' ':char16_t(static_cast<unsigned char>(c))});
        }
        bool pressed=chatEdge.pressed(keyFree(mod::chat::Key)&&modKey(mod::chat::Key),now)||chatOpenCommand;chatOpenCommand=false;
        const auto seen=chatLink->counters();
        if(pressed&&seen.reads&&!seen.on){chatLines.emplace_back(u"Text chat is off on this server.");pressed=false;}
        const bool active=pressed||chatBox->typing();
        const bool allowed=active&&inWorldNow()&&!spectating()&&(!quickWheel||!quickWheel->open())&&(chatBox->typing()||!dialogApi||!config.testMode.on&&!config.serverInfo||dialogApi->free());
        chatBox->tick(pressed,mod::marker::keyDown(mod::chat::Key),allowed,scripted);
        chatTyping.store(chatBox->typing(),std::memory_order_relaxed);
    }
    // Hold X: quick-chat wheel of fixed lines (quickchat.h, tickQuickChat). Sends via chatLink and (in broadcast mode)
    // as SignalKind::QuickChat so nearby players see the line on the sender's name tag for 5 s.
    std::unique_ptr<mod::quickchat::Wheel> quickWheel;mod::quickchat::Bubbles quickBubbles;mod::grouppings::Serials quickSerials{1};
    mod::quickchat::NativeInput quickNative;mod::marker::KeyEdge quickOffEdge;
    uint64_t quickLastTick=0,quickChatSent=0,quickChatSignalsSent=0,quickChatSignalsShown=0;
    void tickQuickChat(uint64_t now){
        if(!config.quickChat||!sampler||!chatHud||!chatLink)return;
        if(!quickWheel){
            mod::quickchat::Hud hud;auto api=*chatHud;mod::help::Place place;place.y=360;
            hud.show=[api,place](const std::u16string& title,const std::u16string& text){return api.show(title,text,place);};hud.hide=api.hide;
            quickNative=mod::quickchat::nativeInput();
            quickSerials=mod::grouppings::Serials(uint32_t(nonce()));
            quickWheel=std::make_unique<mod::quickchat::Wheel>(hud,[this](const std::string& row){note(row.c_str());});
            note(keyFree(mod::quickchat::Key)?"QUICKCHAT on: hold X (Y is text chat)\n":"QUICKCHAT off: X is another key of this game's config\n");
        }
        auto incoming=takeGroupSignals(SignalQueue::QuickChat);
        for(auto& n:incoming){
            if(n.kind!=ds::broadcast::SignalKind::QuickChat)continue;
            const unsigned phrase=unsigned(n.target);
            if(!quickBubbles.take(n.source,n.serial,phrase,now))continue;
            ++quickChatSignalsShown;
            const std::string name=n.name.empty()?"player "+std::to_string(n.source):n.name;
            const char* text=mod::quickchat::line(phrase);
            note(("QUICKCHAT from "+name+": "+(text?text:"?")+"\n").c_str());
        }
        const double dt=quickLastTick&&now>quickLastTick?std::clamp(double(now-quickLastTick)/1000.,0.001,0.2):0.05;
        quickLastTick=now;
        mod::quickchat::Input in;
        in.held=keyFree(mod::quickchat::Key)&&modKey(mod::quickchat::Key);
        if(padShared.enabled.load(std::memory_order_acquire)){
            std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;mod::pad::Keys k;
            if(padShared.player.sample(now,g,&k)){
                for(size_t i=0;i<k.count;++i){
                    if(k.vk[i]>='1'&&k.vk[i]<='8')in.digit=k.vk[i]-'0';
                    else if(k.vk[i]==0x1b)in.cancel=true;
                }
                in.mouseDx+=double(k.mouseX)*dt;in.mouseDy+=double(k.mouseY)*dt;
                if(g.rx||g.ry){in.stickX=double(g.rx)/32767.;in.stickY=double(g.ry)/32767.;}
            }
        }
        if(quickNative.pollMouseAndKeys){
            double ndx=0,ndy=0;unsigned ndigit=0;bool ncancel=false;
            quickNative.pollMouseAndKeys(ndx,ndy,ndigit,ncancel);
            in.mouseDx+=ndx;in.mouseDy+=ndy;
            if(!in.digit&&ndigit)in.digit=ndigit;
            if(ncancel)in.cancel=true;
        }
        if(quickWheel->open()){
            if(!in.digit)for(unsigned d=1;d<=mod::quickchat::Count;++d)if(mod::marker::keyDown('0'+d)){in.digit=d;break;}
            if(!in.cancel&&mod::marker::keyDown(0x1b))in.cancel=true;
        }
        if(in.stickX==0&&in.stickY==0&&quickNative.pollStick)quickNative.pollStick(in.stickX,in.stickY);
        const auto seen=chatLink->counters();
        if(quickOffEdge.pressed(in.held&&seen.reads&&!seen.on,now))chatLines.push_back(mod::colours::Text(u"Text chat is off on this server."));
        const bool chatAllowed=!seen.reads||seen.on;
        in.allowed=chatAllowed&&inWorldNow()&&(!chatBox||!chatBox->typing())&&(!dialogApi||(!config.testMode.on&&!config.serverInfo)||dialogApi->free());
        const bool wasOpen=quickWheel->open();
        const unsigned picked=quickWheel->tick(now,in);
        if(wasOpen!=quickWheel->open()&&quickNative.setActive)quickNative.setActive(quickWheel->open());
        if(picked){
            if(const char* text=mod::quickchat::line(picked)){
                chatLink->say(text);++quickChatSent;
                note((std::string("QUICKCHAT sent: ")+text+"\n").c_str());
#ifndef MOD_MUTANT_QUICKCHAT_SIGNAL
                if(crowd&&cache.available){
                    if(crowd->client().signal(ds::broadcast::SignalKind::QuickChat,quickSerials.next(),picked,cache.local.position,now))++quickChatSignalsSent;
                    else note(crowd->client().online()?"QUICKCHAT signal not sent: at most one signal every 500 ms and 20 a minute\n":"QUICKCHAT signal not sent: offline\n");
                }
#endif
            }
        }
    }
    // Watching another player's delivery (spectate.h, config `spectate`): free-follow camera on local CameraEntity
    // while local input is held back. `puppet.spectate`: "spectate <relay id> <stamp>", "spectate stop <stamp>",
    // "esc <stamp>", "orbit <dx> <dy> <stamp>". Roster code calls spectateWatch(relayId, name) / spectateStop().
    void tickSpectate(uint64_t now){
        if(!config.spectate||!sampler)return;
        if(!spectateCamApi){
#ifndef MOD_FAKE_NETWORK
            if(spectateCamTried)return;
            auto* sp=&*sampler;if(!spectateCamJob.ready([sp]{return mod::spectate::nativeApi(*sp);}))return;
            spectateCamTried=true;
            try{spectateCamApi=spectateCamJob.job.get();note("SPECTATE camera API ready\n");}
            catch(const std::exception& e){note((std::string("SPECTATE unavailable: ")+e.what()+"\n").c_str());return;}
#else
            mod::spectate::CameraApi api;
            auto* sp=&*sampler;const uint64_t vt=fake->base+0xff00;
            api.find=[sp,vt](uint64_t porter){return mod::spectate::findCamera(*sp,porter,vt);};
            api.alive=[sp,vt](uint64_t porter,uint64_t cam){return mod::spectate::verifyCamera(*sp,porter,cam,vt);};
            api.read=[sp](uint64_t cam){return mod::puppet::readEntityPose(*sp,cam);};
            api.write=[this,sp,vt](uint64_t porter,uint64_t cam,const mod::puppet::Transform& t){
                if(!mod::spectate::verifyCamera(*sp,porter,cam,vt))return false;
                if(cam<fake->base||cam-fake->base+0x104>fake->data.size())return false;
                fake->setEntityPose(size_t(cam-fake->base),t.position.data(),t.rotation.data());
                return true;
            };
            api.bodyPose=[sp](uint64_t body){return mod::puppet::readEntityPose(*sp,body);};
            spectateCamApi=std::move(api);
#endif
        }
#ifndef MOD_FAKE_NETWORK
        if(!spectateStackTried){
            auto* sp=&*sampler;
            if(!spectateStackJob.ready([this,sp]{return mod::spectate::nativeStackApi(*sp,[this]{return gameGate.thread()==currentThread();});}))return;
            spectateStackTried=true;
            try{spectateStackApi=spectateStackJob.job.get();note("SPECTATE camera stack ready: a pushed camera shows the watch\n");}
            catch(const std::exception& e){note((std::string("SPECTATE camera stack unavailable (free camera only): ")+e.what()+"\n").c_str());}
        }
#endif
        if(!spectateHudTried){
#ifndef MOD_FAKE_NETWORK
            auto* sp=&*sampler;if(!spectateHudJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;
            spectateHudTried=true;
            try{spectateHud=spectateHudJob.job.get();}catch(const std::exception&){}
#else
            mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& text,const mod::help::Place&){fakeTelop=text;return true;};a.hide=[this]{fakeTelop.clear();};spectateHud=a;spectateHudTried=true;
#endif
        }
        if(!spectator){
            mod::spectate::HudCaption hud;
            if(spectateHud){
                auto api=*spectateHud;mod::help::Place place;place.y=700;
                hud.show=[api,place](const std::u16string& title,const std::u16string& text){return api.show(title,text,place);};
                hud.hide=api.hide;
            }
            spectator=std::make_unique<mod::spectate::Controller>(*spectateCamApi,mod::spectate::nativeInput(),std::move(hud),config.playerId,[this](const std::string& row){note(row.c_str());},spectateStackApi);
            note("SPECTATE ready: use roster watch or puppet.spectate (`spectate <relay id> <stamp>`), Esc returns\n");
        }
        if(commandWaiting(spectateCommand)){
            auto text=takeCommand(spectateCommand);
            auto cmd=mod::spectate::parseCommand(text,mod::runStamp());
            if(cmd.kind==mod::spectate::Command::Kind::Watch)spectateWatch(cmd.id);
            else if(cmd.kind==mod::spectate::Command::Kind::Stop)spectateStop("command");
            else if(cmd.kind==mod::spectate::Command::Kind::Orbit)spectator->orbit(cmd.dx,cmd.dy);
            else note("SPECTATE ignored malformed or foreign command\n");
        }
        auto anchor=anchorNow();
        mod::spectate::LocalContext local;
        local.allowed=inWorldNow()&&!(cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught|ds::Passenger))&&!(chatBox&&chatBox->typing())&&!(travelMenu&&travelMenu->active())&&!(debugMenu&&debugMenu->open())&&!(infoScreen&&infoScreen->open());
        local.porter=anchor.entity;
        local.porterValid=anchor.entity&&anchor.pose.available;
        local.escPressed=spectateEscEdge.pressed(rawKeyDown(0x1b),now);
        std::vector<mod::spectate::Target> targets;
        targets.reserve(othersShown.size());
        for(const auto& s:othersShown){
            mod::spectate::Target t;
            t.id=s.id;
            t.visible=s.connected&&s.visible&&!(s.render.state.flags&ds::PrivateRoom)&&!inEvent;
            t.name=s.name;
            t.body=otherBodies?otherBodies->entity(s.id):0;
            t.bodyAlive=t.body!=0&&t.visible;
            if(t.bodyAlive){
                uint64_t flags=0;
                const bool shownBody=sampler->read(t.body+mod::puppet::FlagsOffset,&flags,8)&&(flags&mod::puppet::FlagVisible)&&!(flags&mod::puppet::FlagSleeping);
                auto p=shownBody?mod::puppet::readEntityPose(*sampler,t.body):mod::Pose{};
                if(p.available&&p.coherent)t.pose=mod::puppet::transform(p);
                else t.bodyAlive=false;
            }
            t.yaw=s.render.state.yaw;
            targets.push_back(std::move(t));
        }
#ifdef MOD_MUTANT_SPECTATE_GONE
        if(spectator->active()&&std::none_of(targets.begin(),targets.end(),[&](const mod::spectate::Target& t){return t.id==spectator->target();})){
            mod::spectate::Target stale;stale.id=spectator->target();stale.body=spectator->targetBody();stale.visible=true;stale.bodyAlive=true;stale.name=spectator->targetName();
            stale.pose.position={0,0,0};stale.pose.rotation={1,0,0,0,1,0,0,0,1};
            targets.push_back(std::move(stale));
        }
#endif
        spectator->tick(local,targets);
        spectatingNow.store(spectator->active(),std::memory_order_relaxed);
        for(auto& line:spectator->takeNotices())spectateLines.push_back(std::move(line));
    }
    // Which of the game's maps this porter is in: the relay keeps players of different maps apart (they reuse coordinates), and
    // the map page shows each player on his own. The last known value stands while the game is between maps.
    void tickArea(){
#ifndef MOD_FAKE_NETWORK
        if(!sampler||config.provider!="game")return;
        if(!areaTried){areaTried=true;try{areaOf=mod::mapicons::nativeArea(*sampler);}catch(const std::exception& e){note((std::string("MAP area unknown: ")+e.what()+"\n").c_str());}}
        if(!areaOf)return;const uint32_t a=areaOf();if(a&&a!=gameArea){gameArea=a;note(("MAP area "+std::to_string(a)+"\n").c_str());}
#else
        if(fakeArea&&fakeArea!=gameArea){gameArea=fakeArea;note(("MAP area "+std::to_string(fakeArea)+"\n").c_str());}   // mod_test_set_area
#endif
    }
    // The other players on the game's map (mapicons.h). puppet.map (lab): "kind N", "ring METRES COUNT" (test icons around this
    // porter, at that moment), "clear", each with the run's stamp.
    void tickPlayerMap(uint64_t now){
        if(!config.playerMap||!sampler)return;
        static mod::mapicons::Board board;   // the map's update reads it for as long as the game runs
        mapBoard=&board;
        if(!mapHooked&&inWorldNow()){mapHooked=true;
#ifndef MOD_FAKE_NETWORK
            try{mod::mapicons::install(*sampler,board);note("MAP on\n");}catch(const std::exception& e){note((std::string("MAP unavailable: ")+e.what()+"\n").c_str());config.playerMap=false;return;}
#else
            note("MAP on\n");
#endif
        }
        if(!mapLink){
            auto at=serverAt();if(!at){note("MAP unavailable: no server address\n");config.playerMap=false;return;}
            const std::string target=at->base+"/coop/map",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            auto where=mapWhere;
            mapLink=std::make_unique<mod::mapicons::Link>([=]{std::string q;
                if(where->known.load(std::memory_order_relaxed)){std::ostringstream o;o<<"?x="<<where->x.load(std::memory_order_relaxed)<<"&y="<<where->y.load(std::memory_order_relaxed);if(auto a=where->area.load(std::memory_order_relaxed))o<<"&area="<<a;q=o.str();}
                auto r=mod::strand::get(address,port,target+q,token,mod::strand::ConnectMs);return mod::mapicons::Result{r.status,r.body};},board,std::to_string(config.playerId));
        }
        if(cache.available){mapWhere->x.store(float(cache.local.position[0]),std::memory_order_relaxed);mapWhere->y.store(float(cache.local.position[2]),std::memory_order_relaxed);mapWhere->area.store(gameArea,std::memory_order_relaxed);mapWhere->known.store(true,std::memory_order_relaxed);}
        const auto seen=mod::mapicons::stats();
        if(seen.updates!=mapNotedUpdates&&now>=mapNotedAt+5000){mapNotedUpdates=seen.updates;mapNotedAt=now;auto k=mapLink->counters();std::ostringstream o;
            o<<"MAP open: updates "<<seen.updates<<" taken "<<seen.taken<<" refused "<<seen.refused<<" map area "<<seen.shownArea<<" mode "<<seen.mode<<" porter area "<<gameArea<<" server on "<<k.on<<" players "<<k.shown<<"\n";note(o.str().c_str());}
        if(commandWaiting(mapCommand)){
            auto text=takeCommand(mapCommand);std::istringstream in(text);std::vector<std::string> w;std::string one;while(in>>one)w.push_back(one);
            if(w.size()<2||w.back()!=mod::runStamp())note("MAP ignored command for another process\n");
            else if(w[0]=="kind"&&w.size()==3){mod::mapicons::setKind(uint8_t(std::strtoul(w[1].c_str(),nullptr,0)));note(("MAP kind "+w[1]+"\n").c_str());}
            else if(w[0]=="hudkind"&&w.size()==3){const auto k=uint8_t(std::strtoul(w[1].c_str(),nullptr,0));mod::hudmarkers::setKind(k);note(("HUD markers kind "+w[1]+(mod::hudmarkers::safeKind(k)?"":" refused")+"\n").c_str());}
            // hudicon KIND|off: the far players' markers drawn with another kind's icon (hudmarkers.h); hudicons: the
            // game's icon items, once, read only; hudnames N: names over the nearest N far players (0: none).
            else if(w[0]=="hudicon"&&w.size()==3){const bool off=w[1]=="off";const unsigned long v=off?0:std::strtoul(w[1].c_str(),nullptr,0);
                const bool taken=(off||(v>0&&v<=0xff))&&mod::hudmarkers::setIconSource(uint8_t(v));
                note(("HUD markers icon "+w[1]+(taken?"":" refused")+"\n").c_str());}
            else if(w[0]=="hudicons"&&w.size()==2){for(auto& row:mod::hudmarkers::iconTableNow(*sampler))note(row.c_str());}
            else if(w[0]=="hudnames"&&w.size()==3){hudNames=std::min<size_t>(std::strtoul(w[1].c_str(),nullptr,10),mod::hudmarkers::MaxFarNames);note(("HUD names over "+std::to_string(hudNames)+" far players\n").c_str());}
            else if(w[0]=="clear")mapLink->setExtra({});
            else if(w[0]=="ring"&&w.size()==4&&cache.available){
                const double r=std::atof(w[1].c_str());const int n=std::min(std::atoi(w[2].c_str()),int(mod::mapicons::MaxIcons));std::vector<mod::mapicons::Icon> v;
                for(int i=0;i<n;++i){const double a=6.283185307*i/std::max(n,1);mod::mapicons::Icon k;k.x=float(cache.local.position[0]+r*std::cos(a));k.y=float(cache.local.position[2]+r*std::sin(a));k.z=float(cache.local.position[1]);k.area=gameArea;k.id=0x4d51000000000000ull+uint64_t(i);mod::mapicons::setName(k,"Test "+std::to_string(i+1));v.push_back(k);}
                mapLink->setExtra(std::move(v));note(("MAP test ring of "+w[2]+"\n").c_str());}
        }
    }
    // Far players on the HUD (hudmarkers.h): the map's players less those drawn here as bodies, published every tick for
    // the HUD's own job, which adds them to its marker list each frame. The pings of group play (grouppings.h) are a
    // second set on the same hook.
    // hudNames (lab `puppet.map hudnames N`): the nearest far players that get a name label (tickTag), 0 by default.
    bool rosterMarked=false,jobMarked=false;   // the watched player's marker was published (taken away once on the next tick without one)
    bool hudHooked=false,hudFailed=false;uint64_t hudNotedAt=0,hudNotedFrames=0;size_t hudNames=0;std::vector<mod::hudmarkers::FarName> farNamesNow;
    static mod::hudmarkers::Board& pingBoard(){static mod::hudmarkers::Board b;return b;}   // read by the HUD's job for as long as the game runs
    void tickHudMarkers(uint64_t now){
        const bool distant=config.playerHud&&mapBoard,pings=(config.groupPings||config.groupScan)&&crowd,watch=config.groupRoster&&crowd,help=config.groupSignals&&crowd;   // the others' scans on the pings' set
        if(!distant||!sampler||hudFailed)farNamesNow.clear();
        const bool jobsMarked=!jobMarksNow.empty()||jobMarked;   // a job's places (tickJobs), on the pings' set
        if((!distant&&!pings&&!watch&&!help&&!jobsMarked)||!sampler||hudFailed)return;
        static mod::hudmarkers::Board board;   // the HUD's job reads it for as long as the game runs
        if(!hudHooked&&inWorldNow()){hudHooked=true;
#ifndef MOD_FAKE_NETWORK
            try{mod::hudmarkers::attach(pingBoard());if(help)mod::hudmarkers::attachHelp(helpBoard());mod::hudmarkers::install(*sampler,board);note("HUD markers on\n");}
            catch(const std::exception& e){note((std::string("HUD markers unavailable: ")+e.what()+"\n").c_str());hudFailed=true;return;}
#else
            note("HUD markers on\n");
#endif
        }
        const auto watchMark=rosterMark();   // group_roster: the watched player's marker, with the pings' set (roster.h)
        if(pings||watchMark||rosterMarked||jobsMarked){auto marks=pings?groupPings.marks(now):std::vector<mod::hudmarkers::Mark>{};
            for(auto& m:jobMarksNow)if(marks.size()<mod::hudmarkers::MaxMarks)marks.push_back(m);jobMarked=!jobMarksNow.empty();
            rosterMarked=watchMark.has_value();if(watchMark)marks.push_back(*watchMark);
            if(marks.size()!=pingMarksNoted){pingMarksNoted=marks.size();note(("HUD pings: "+std::to_string(marks.size())+"\n").c_str());}
            if(config.groupScan&&groupScans){   // the others' scans: a BT where the same BT is in this game, if it is here
                auto scanned=groupScans->marks(now,[this](const ds::broadcast::ScanMark& k)->std::optional<std::array<double,3>>{
                    if(k.kind!=ds::broadcast::ScanMarkKind::Bt)return std::nullopt;
                    auto it=groupScanGazers.find(mod::groupscan::uuidKey(k.id));if(it==groupScanGazers.end())return std::nullopt;return it->second;});
                if(scanned.size()!=scanMarksNoted){scanMarksNoted=scanned.size();note(("HUD scan marks: "+std::to_string(scanned.size())+"\n").c_str());}
                for(auto& m:scanned)if(marks.size()<mod::hudmarkers::MaxMarks)marks.push_back(m);}
            pingBoard().publish(marks);
            const auto seen=mod::hudmarkers::stats();   // without far players: what the HUD took, as their line says it
            if(!distant&&seen.frames!=hudNotedFrames&&now>=hudNotedAt+10000){hudNotedFrames=seen.frames;hudNotedAt=now;std::ostringstream o;
                o<<"HUD markers: "<<marks.size()<<" pings, HUD frames "<<seen.frames<<" records added "<<seen.added<<" kept "<<seen.kept<<" icon "<<unsigned(mod::hudmarkers::iconSource())<<" restyled "<<seen.restyled<<"\n";note(o.str().c_str());}}
        if(!distant)return;
        mod::mapicons::Board::Picture p;mapBoard->read(p);
        // Drawn here: the players with a body, less those hidden for their distance (bodylod.h), which are far players.
        std::set<uint64_t> drawn;
        if(otherBodies){std::vector<std::pair<uint64_t,uint64_t>> bodies;for(auto& s:othersShown)bodies.push_back({s.id,otherBodies->entity(s.id)});
            for(auto id:mod::bodylod::drawn(bodies,bodyLod))drawn.insert(mod::hudmarkers::iconId(id));}
        std::optional<std::array<double,3>> here;if(cache.available)here=std::array<double,3>{cache.local.position[0],cache.local.position[2],cache.local.position[1]};
        auto marks=mod::hudmarkers::marks(p,gameArea,drawn,here?&*here:nullptr,mod::hudmarkers::MaxMarks);board.publish(marks);
        if(hudNames)farNamesNow=mod::hudmarkers::farNames(p,marks,hudNames);else farNamesNow.clear();
        const auto seen=mod::hudmarkers::stats();
        if(seen.frames!=hudNotedFrames&&now>=hudNotedAt+10000){hudNotedFrames=seen.frames;hudNotedAt=now;std::ostringstream o;
            o<<"HUD markers: "<<marks.size()<<" far players ("<<drawn.size()<<" drawn as bodies), HUD frames "<<seen.frames<<" records added "<<seen.added<<" kept "<<seen.kept
             <<" icon "<<unsigned(mod::hudmarkers::iconSource())<<" restyled "<<seen.restyled<<" names "<<farNamesNow.size()<<"\n";note(o.str().c_str());}
    }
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
    static mod::mapicons::Board& pinsBoard(){static mod::mapicons::Board b;return b;}   // the map's update reads it for as long as the game runs
    void tickGroupMarkers(uint64_t now){
        if(!config.groupMarkers||!sampler)return;
#ifdef MOD_FAKE_NETWORK
        if(fakeArea)gameArea=fakeArea;
#endif
        if(!pinsHooked&&inWorldNow()){
            if(config.playerMap&&!mapHooked)return;   // player_map installs the map's hook this tick
#ifndef MOD_FAKE_NETWORK
            if(!mod::mapicons::installed()){
                static mod::mapicons::Board none;   // no players: player_map is off
                try{mod::mapicons::install(*sampler,none);}catch(const std::exception& e){note((std::string("PINS unavailable: ")+e.what()+"\n").c_str());config.groupMarkers=false;return;}}
#endif
            mod::mapicons::attach(pinsBoard(),mod::groupmarkers::DefaultKind);pinsHooked=true;
            note("PINS on: the others' map markers on this map, this player's said to the server\n");
        }
        if(!pinsLink){
            auto at=serverAt();if(!at){note("PINS unavailable: no server address\n");config.groupMarkers=false;return;}
            const std::string target=at->base+"/coop/pins",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;auto where=pinsWhere;
            pinsLink=std::make_unique<mod::groupmarkers::Link>(
                [=]{std::string q;
                    if(where->known.load(std::memory_order_relaxed)){std::ostringstream o;o<<"?x="<<where->x.load(std::memory_order_relaxed)<<"&y="<<where->y.load(std::memory_order_relaxed);if(auto a=where->area.load(std::memory_order_relaxed))o<<"&area="<<a;q=o.str();}
                    auto r=mod::strand::get(address,port,target+q,token,mod::strand::ConnectMs);return mod::groupmarkers::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::groupmarkers::Result{r.status,r.body};},
                pinsBoard());
        }
        if(cache.available){pinsWhere->x.store(float(cache.local.position[0]),std::memory_order_relaxed);pinsWhere->y.store(float(cache.local.position[2]),std::memory_order_relaxed);pinsWhere->area.store(gameArea,std::memory_order_relaxed);pinsWhere->known.store(true,std::memory_order_relaxed);}
        // Lab: "place X Y Z GROUP POINT" puts a pin of this player's own with the game's own set (the call the map menu makes,
        // game axes), "remove GROUP" removes his pins of that group with the game's own remove: a player's own pins, as if
        // placed on the map, for an unattended test. The game's routines are checked first (beside the game, once).
        if(commandWaiting(pinsCommand)){
            auto text=peekCommand(pinsCommand);std::istringstream in(text);std::vector<std::string> w;std::string one;while(in>>one)w.push_back(one);
            const bool native=!w.empty()&&(w[0]=="place"||w[0]=="remove")&&w.back()==mod::runStamp();
#ifndef MOD_FAKE_NETWORK
            if(native&&!pinsApiTried){auto* sp=&*sampler;if(!pinsApiJob.ready([sp]{return mod::marker::nativeApi(*sp);}))return;   // the file waits for the check
                pinsApiTried=true;try{pinsApi=pinsApiJob.job.get();}catch(const std::exception& e){note((std::string("PINS lab: the game's marker routines are not usable: ")+e.what()+"\n").c_str());}}
#endif
            takeCommand(pinsCommand);
            if(w.size()<2||w.back()!=mod::runStamp())note("PINS ignored command for another process\n");
            else if(w[0]=="kind"&&w.size()==3){mod::mapicons::setAttachedKind(uint8_t(std::strtoul(w[1].c_str(),nullptr,0)));note(("PINS kind "+w[1]+"\n").c_str());}
            else if(native&&!pinsApi)note("PINS lab: no marker routines\n");
            else if(w[0]=="place"&&w.size()==7&&inWorldNow()){
                const std::array<float,3> at{std::strtof(w[1].c_str(),nullptr),std::strtof(w[2].c_str(),nullptr),std::strtof(w[3].c_str(),nullptr)};
                const unsigned g=unsigned(std::strtoul(w[4].c_str(),nullptr,10)),p=unsigned(std::strtoul(w[5].c_str(),nullptr,10));
                if(g<mod::marker::Groups&&p<mod::marker::Points&&std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2])){pinsApi->set(at,uint8_t(g),uint8_t(p));note(("PINS lab: placed group "+w[4]+" point "+w[5]+"\n").c_str());}
                else note("PINS lab: place refused\n");}
            else if(w[0]=="remove"&&w.size()==3&&inWorldNow()){
                const unsigned g=unsigned(std::strtoul(w[1].c_str(),nullptr,10));unsigned n=0;
                for(unsigned k=0;k<mod::marker::Points;++k){   // one at a time, read again after each: a removal closes the gap in a route
                    bool found=false;for(auto& r:pinsApi->read())if(r.used&&r.group==g&&!mod::marker::stamped(r.position)){pinsApi->remove(r.index);++n;found=true;break;}
                    if(!found)break;}
                note(("PINS lab: removed "+std::to_string(n)+" of group "+w[1]+"\n").c_str());}
            else note("PINS lab: command not taken\n");}
        {const auto m=mod::mapicons::stats();
         if(m.updates!=pinsMapNoted&&now>=pinsMapNotedAt+5000){pinsMapNoted=m.updates;pinsMapNotedAt=now;std::ostringstream o;
             o<<"PINS map open: updates "<<m.updates<<" pins taken "<<m.attachedTaken<<" refused "<<m.attachedRefused<<" map area "<<m.shownArea<<" porter area "<<gameArea<<"\n";note(o.str().c_str());}}
        // His own pins: only in the world (a menu or a load says nothing), at most once per LookMs.
        if(now<pinsLookAt+mod::activeTimers().groupMarkersLookMs||!inWorldNow())return;
        pinsLookAt=now;
        std::vector<mod::marker::Record> records;
#ifndef MOD_FAKE_NETWORK
        records=mod::marker::readRecords(*sampler,sampler->base+0x7bfd940);
#else
        if(fakeUserMarkers)records=*fakeUserMarkers;
#endif
        auto mine=pinsOwn.update(records,gameArea);if(!mine)return;
        if(mine->size()!=pinsMine){pinsMine=mine->size();note(("PINS own: "+std::to_string(pinsMine)+"\n").c_str());}
        if(auto body=pinsOutbox.due(*mine,now))pinsLink->offer(std::move(*body));
        const auto k=pinsLink->counters();
        if(k.shown!=pinsNotedShown&&now>=pinsNotedAt+5000){pinsNotedShown=k.shown;pinsNotedAt=now;std::ostringstream o;
            o<<"PINS shown: "<<k.shown<<" of "<<k.players<<" players (server on "<<k.on<<", reads "<<k.reads<<", said "<<k.posts<<", refused "<<k.refused<<", last "<<k.lastStatus<<")\n";note(o.str().c_str());}
    }
    std::unique_ptr<mod::board::Link> deliveryBoard;uint64_t boardAt=0;
    void tickBoard(uint64_t now){
        if(!config.groupBoard||!sampler)return;
        if(!deliveryBoard){
            auto at=serverAt();if(!at)return;
#ifndef MUTANT_BOARD_BASE
            const std::string target=at->base+"/coop/board";
#else
            const std::string target="/coop/board";
#endif
            const auto token=config.strandToken;const auto a=*at;
            deliveryBoard=std::make_unique<mod::board::Link>(
                [a,target,token]{auto r=mod::strand::get(a.address,a.port,target,token,mod::strand::ConnectMs);return mod::board::Result{r.status,r.body};},
                [a,target,token](const std::string& body){auto r=mod::strand::post(a.address,a.port,target,token,body,mod::strand::ConnectMs);return mod::board::Result{r.status,r.body};});
            note("BOARD on: deliveries on the server/player page (P)\n");}
        if(now<boardAt+mod::activeTimers().boardReadMs||!inWorldNow())return;
        boardAt=now;
        if(auto snapshot=mod::board::read(*sampler,sampler->base))deliveryBoard->publish(*snapshot);
    }
    void tickServerInfo(uint64_t now){
        if((!config.serverInfo&&!config.groupBoard)||!sampler||!dialogReady())return;
        if(!infoScreen){
            mod::serverinfo::Fetch fetch;
            if(config.travel)fetch.travel=[this]{travelOpen=true;};
            if(auto at=serverAt()){
#ifndef MUTANT_SERVERINFO_BASE
                const std::string target=at->base+"/coop/policy";
#else
                const std::string target="/coop/policy";
#endif
                // With player_stats: the leaderboards too, with the notice token (playerstats.h); both reads within WaitMs.
                fetch.start=[this,a=*at,target,token=config.playerStats?config.strandToken:std::string()]{infoRead=std::async(std::launch::async,[a,target,token]{
                    auto policy=mod::strand::get(a.address,a.port,target,std::string(),token.empty()?mod::strand::ConnectMs:mod::playerstats::ReadMs);
                    if(policy.status==200&&!token.empty()){
                        auto stats=mod::strand::get(a.address,a.port,a.base+"/coop/stats",token,mod::playerstats::ReadMs);
                        if(stats.status==200)policy.body=mod::playerstats::withLeaderboard(policy.body,stats.body);
                    }
                    return policy;});};
                fetch.poll=[this]()->std::optional<std::string>{
                    if(!infoRead.valid()||infoRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return std::nullopt;
                    auto got=infoRead.get();return got.status==200?got.body:std::string();};
            }
            infoScreen=std::make_unique<mod::serverinfo::Screen>(*dialogApi,fetch,[this](const std::string& row){note(row.c_str());});
            note(infoKeyFree()?"SERVERINFO on: P\n":"SERVERINFO off: P is another key of this game's config\n");
        }
        mod::serverinfo::Facts f;f.group=config.group;f.server=!config.onlineServer.empty();f.partner=partnerName;f.partnerHere=core&&core->connected();
        for(auto& s:othersShown)if(s.visible&&!s.name.empty()){f.nearby.push_back(s.name);f.nearbyColours.push_back(playerColour(s.id));}
        if(deliveryBoard)f.deliveries=deliveryBoard->picture();
        infoScreen->tick(infoEdge.pressed(infoKeyFree()&&modKey(mod::serverinfo::Key),now),inWorldNow()&&!(travelMenu&&travelMenu->active()),f,now);
    }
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
    std::optional<std::array<double,3>> labelPoint(uint64_t body) {
        uint64_t flags=0;if(!body||!sampler->read(body+mod::gear::Flags,&flags,8)||!(flags&mod::gear::FlagVisible))return std::nullopt;
        auto pose=mod::puppet::readEntityPose(*sampler,body);if(!(pose.available&&pose.coherent))return std::nullopt;
        std::array<double,3> at=pose.position;at[2]+=2.1;return at;
    }
    void makeTags(mod::nametag::Api api) {
        nameTags=std::make_unique<mod::nametag::Tags>(std::move(api),[this](uint64_t body){return labelPoint(body);},[this](const std::string& row){note(row.c_str());});
    }
    std::unique_ptr<mod::colours::Link> playerColours;
    uint32_t playerColour(uint64_t id) const {return config.playerColours&&playerColours?playerColours->get(id):0;}
    mod::colours::Roster coloursLogged;
    void tickPlayerColours(){
        if(!config.playerColours)return;
        if(playerColours){auto now=playerColours->roster();if(now!=coloursLogged){coloursLogged=std::move(now);note(mod::colours::describe(coloursLogged).c_str());}return;}
        if(auto at=serverAt()){
            const auto target=at->base+"/coop/colours",token=config.strandToken;const auto address=at->address;const auto port=at->port;
            playerColours=std::make_unique<mod::colours::Link>([=]{auto r=mod::strand::get(address,port,target,token,mod::strand::ConnectMs);return mod::colours::Result{r.status,r.body};});
        }
    }
    void tickTag(uint64_t body,const mod::puppet::Anchor& anchor) {
        // This player's name goes to the partner on every connection (both ends send; each shows the other's).
        if(core)for(auto& e:nameTx.tick(config.nickname,core->connected()&&partnerMode()))core->queueCargo(e);
        const bool bodyTags=tagTest||config.partnerTag;   // far players' names (farNamesNow) are a lab test of their own
        if(!bodyTags&&farNamesNow.empty()){if(nameTags)nameTags->tick(false,{});return;}
#ifndef MOD_FAKE_NETWORK
        if(!nameTags&&!tagTried){auto* sp=&*sampler;if(!tagJob.ready([sp]{return mod::nametag::nativeApi(*sp);}))return;
            tagTried=true;
            try{makeTags(tagJob.job.get());}
            catch(const std::exception& e){note((std::string("TAG unavailable: ")+e.what()+"\n").c_str());}}
#else
        // The fake world's HUD: the records the mod registered, by handle.
        if(!nameTags){mod::nametag::Api api;
            api.create=[this](const std::u16string& name,const std::array<double,3>& at)->uint64_t{fakeLabels[fakeLabelNext+=0x40]={name,at};return fakeLabelNext;};
            api.move=[this](uint64_t r,const std::array<double,3>& at){fakeLabels.at(r).at=at;};
            api.remove=[this](uint64_t r){fakeLabels.erase(r);};
            makeTags(std::move(api));}
#endif
        if(!nameTags)return;
        if(anchor.entity!=tagPorter){if(tagPorter)nameTags->forget("world changed");tagPorter=anchor.entity;}
        std::vector<mod::nametag::Named> named;
        // The partner (key 0), while his body is there and shown.
        if(bodyTags&&body&&!inEvent&&labelPoint(body)){
            auto name=mod::nametag::fromUtf8(partnerName);if(name.empty())name=u"Partner";
            // With partner_vitals: his blood, stamina and state after the name (signals.h), a new text at most every 2 s.
            if(config.partnerVitals)name=tagPacer.text(mod::nowMs(),name,vitalsRx.current(core&&core->connected()));
            named.push_back({0,body,std::move(name),std::nullopt});
        }
        // Every other player whose body exists (key: the player's id), with the name that player sent.
        if(bodyTags&&otherBodies)for(auto& n:mod::others::labels(othersShown,*otherBodies))named.push_back(std::move(n));
        // group_roster: the watched player's name marked on his tag (roster.h).
        if(roster&&roster->watching())for(auto& n:named)if(n.key==roster->watching()&&n.body)n.name=u">> "+n.name+u" <<";
        // group_signals: each player's blood and stamina after his name, from his presence (groupsignals.h).
        if(config.groupSignals&&crowd){std::set<uint64_t> kept;const uint64_t at=mod::nowMs();
            for(auto& n:named)for(auto& o:othersShown)if(o.id==n.key&&n.body){kept.insert(o.id);
                auto v=mod::groupsignals::vitalsOf(o.render.state.health,o.render.state.stamina);n.name=groupTags.text(o.id,at,n.name,v?&*v:nullptr);
                auto& was=groupTagLogged[o.id];if(was!=n.name){was=n.name;std::string t;for(auto ch:n.name)t+=ch>=0x20&&ch<0x7f?char(ch):'?';note(("SIGNALS tag "+std::to_string(o.id)+": "+t+"\n").c_str());}}
            groupTags.keep(kept);for(auto it=groupTagLogged.begin();it!=groupTagLogged.end();)it=kept.count(it->first)?std::next(it):groupTagLogged.erase(it);}
        // quick_chat: a player's recent quick-chat line shown on his name tag for 5 s (quickchat.h).
        if(config.quickChat&&crowd){std::set<uint64_t> kept;const uint64_t at=mod::nowMs();
            for(auto& n:named)if(n.body&&n.key){kept.insert(n.key);
                if(auto phrase=quickBubbles.active(n.key,at))n.name=mod::quickchat::tagText(n.name,*phrase);}
            quickBubbles.keep(kept);}
        // The nearest far players (not drawn here) at their place on the map, after the bodies in the limit's choice
        // since they are farther (hudmarkers::farNames; key: the mark's id).
        for(auto& f:farNamesNow)named.push_back({f.key,0,f.name,f.at,playerColour(f.player)});
        for(auto& n:named)if(n.body)n.colour=playerColour(n.key);
        nameTags->limit(tagLimit);
        nameTags->tick(!inEvent,named,anchor.pose.available&&anchor.pose.coherent?&anchor.pose.position:nullptr);
    }
    std::filesystem::path markerCommand;std::unique_ptr<mod::marker::Markers> markers;std::vector<ds::CargoEvent> pingIn;
    mod::marker::KeyEdge pingEdge;unsigned pingKey=0;bool markerConfigDone=false;Background<mod::marker::Api> markerJob;
    void makeMarkers() {
#ifdef MOD_FAKE_NETWORK
        note("MARKER unavailable: the fake world has no map markers\n");
#else
        try{markers=std::make_unique<mod::marker::Markers>(mod::marker::nativeApi(*sampler),[this](const std::string& row){note(row.c_str());});
            markers->setRefBase((nonce()>>32)<<20);}
        catch(const std::exception& e){note((std::string("MARKER unavailable: ")+e.what()+"\n").c_str());}
#endif
    }
    void tickMarkers(uint64_t now) {
        auto stamp=mod::runStamp();bool ping=false;
        // partner_marker: the pin and the partner's pings from the start; no ping key (whether V is free is unverified).
        if(config.partnerMarker&&!markerConfigDone&&!markers){
#ifndef MOD_FAKE_NETWORK
            auto* sp=&*sampler;
            if(markerJob.ready([sp]{return mod::marker::nativeApi(*sp);})){markerConfigDone=true;   // checked beside the game
                try{markers=std::make_unique<mod::marker::Markers>(markerJob.job.get(),[this](const std::string& row){note(row.c_str());});
                    markers->setRefBase((nonce()>>32)<<20);}
                catch(const std::exception& e){note((std::string("MARKER unavailable: ")+e.what()+"\n").c_str());}
                if(markers){markers->enable(true);pingKey=0;note("MARKER on (config), no ping key\n");}}
#else
            markerConfigDone=true;makeMarkers();
#endif
        }
        else if(config.partnerMarker&&!markerConfigDone){markerConfigDone=true;markers->enable(true);pingKey=0;note("MARKER on (config), no ping key\n");}
        if(commandWaiting(markerCommand)) {
            auto text=takeCommand(markerCommand,"marker");
            if(text=="on "+stamp+"\n"||text=="off "+stamp+"\n") {
                bool on=text[1]=='n';
                if(on&&!markers)makeMarkers();
                if(markers){markers->enable(on);pingKey=on?0x42:0;}   // B: V is the game's Melee (game_offsets.md, "Keys")
            }
            else if(text=="ping "+stamp+"\n")ping=true;
            else if(auto vk=mod::puppet::parseCargoCommand(text,stamp,"key");vk&&*vk<=0xfe&&*vk!=mod::bugmark::Key){pingKey=*vk;note(("MARKER ping key "+std::to_string(*vk)+"\n").c_str());}
            else note("MARKER ignored command for another process\n");
        }
        auto incoming=std::move(pingIn);pingIn.clear();
        if(!markers||!markers->enabled()){if(!incoming.empty())note("MARKER partner ping ignored (off)\n");return;}
        auto anchor=anchorNow();
        bool hidden=inEvent||(anchor.entity&&twin&&doubleBusy(anchor.entity));   // event, private room, cargo menu
        std::optional<std::array<double,3>> partner;
        if(partnerMode()&&cache.remote.visible&&core&&core->connected()){auto& p=cache.remote.state.position;partner=std::array<double,3>{p[0],p[2],p[1]};}   // adapter -> game axes
        for(auto& e:incoming)markers->partnerPing({e.ref,{e.position[0],e.position[2],e.position[1]}},now);
        if(pingEdge.pressed(pingKey&&modKey(pingKey),now))ping=true;
        if(ping) {
            if(!anchor.entity||!anchor.pose.available)note("MARKER ping refused: no porter\n");
            else if(auto p=markers->localPing(anchor.pose.position,now)) {
                if(core&&core->connected()){ds::CargoEvent e;e.type=5;e.ref=p->ref;e.position={p->position[0],p->position[2],p->position[1]};core->queueCargo(e);   // game -> adapter axes
                    note(("MARKER ping "+std::to_string(p->ref)+" -> partner\n").c_str());}
                else note(("MARKER ping "+std::to_string(p->ref)+" shown here only (no partner)\n").c_str());
            }
        }
        std::optional<std::array<double,3>> local;if(anchor.entity&&anchor.pose.available)local=anchor.pose.position;
        markers->tick(now,partner,hidden,local);
    }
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
    void tickCarry(uint64_t now) {
        // The same read serves the partner (carry_visual) and the other players (others_carry): each has senders of its own.
        bool forOthers=config.othersCarry&&others;
        if((!config.carryVisual&&!forOthers)||!core||!sampler||now-carryReadAt<250)return;
#ifndef MOD_FAKE_NETWORK
        if(!cargoManagerSlot)return;
#endif
        carryReadAt=now;uint64_t manager=0;std::optional<mod::carry::Summary> read;
        auto anchor=anchorNow();
        if(anchor.entity&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            if(auto items=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager))read=mod::carry::summarise(*items);
#ifdef MOD_FAKE_NETWORK
        if(anchor.entity&&fakeCarried)read=*fakeCarried;   // the fake porter's load (mod_test_set_carry)
#endif
        std::string d=read?"porter carries "+mod::carry::describe(*read):anchor.entity?"porter's carrier unreadable (layout or vtable check failed)":"";
        if(!d.empty()&&d!=carryLast){carryLast=d;note(("CARRY "+d+"\n").c_str());}
        if(config.carryVisual)for(auto& e:carry.tick(read,core->connected()&&partnerMode(),now,carrySink)){core->queueCargo(e);++carrySent;}
        // Where the cases sit, measured from this porter's backpack (found by the gear read), twice a second.
        std::optional<std::vector<mod::carryplace::Placed>> placedNow;   // only on the passes that measured
        if(now-placeReadAt>=500&&anchor.entity&&manager&&ownBackpack){
            placeReadAt=now;auto pack=mod::puppet::readEntityPose(*sampler,ownBackpack);
            if(pack.available&&pack.coherent){
                auto placed=mod::carryplace::readPlaced(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager,mod::puppet::transform(pack));
                placedNow=placed;
                if(config.carryVisual){
                    auto events=placeTx.observe(placed,core->connected()&&partnerMode(),now);
                    for(auto& e:events){core->queueCargo(e);++placeSent;}
                    if(!events.empty())note(("CARRY this porter's "+std::to_string(placed?placed->size():0)+" cases with their places -> partner\n").c_str());
                }
            }
        }
        if(forOthers){auto sent=others->carries(read,placedNow,now);if(sent)note(("CARRY "+std::to_string(sent)+" events of what this porter carries -> other players\n").c_str());}
        if(!config.carryVisual)return;   // the cart's cases are the partner path's only
        // The cases on the cart he tows (the nearest attached one, as carts.h sends first), relative to that cart.
        if(config.partnerCart&&now-cartPlaceReadAt>=500&&anchor.entity&&anchor.pose.available&&manager){
            cartPlaceReadAt=now;auto here=mod::puppet::transform(anchor.pose).position;auto shown=cartDisplay.ids();
            const mod::carts::Cart* best=nullptr;double bestD=1e18;auto all=mod::carts::read(*sampler,sampler->base);
            for(auto& c:all){if(!c.attached||shown.count(c.id))continue;double d=0;for(int k=0;k<3;++k)d+=(c.position[k]-here[k])*(c.position[k]-here[k]);if(d<bestD){bestD=d;best=&c;}}
            std::optional<std::vector<mod::carryplace::Placed>> onCart=std::vector<mod::carryplace::Placed>{};
            if(best){mod::puppet::Transform t;t.position=best->position;t.rotation=best->rotation;onCart=mod::carryplace::readCarrier(*sampler,best->carrier,manager,t);}
            auto events=cartPlaceTx.observe(onCart,core->connected()&&partnerMode(),now);
            for(auto& e:events)core->queueCargo(e);
            if(!events.empty())note(("CART this porter's cart carries "+std::to_string(onCart?onCart->size():0)+" cases -> partner\n").c_str());
        }
    }
    // --- end ds3 ---
    // Shared structures (structures.h): what this porter builds goes to the partner; theirs appear here as Net structures.
    // Upgrades (structures.h, LevelSync): event type 15, item = level, ref = the structure's ref.
    static constexpr uint8_t LevelWire=15;
    mod::structures::LevelSync levelSync;mod::structures::MaterialSync materialSync;mod::roads::Levels levelApi;std::vector<ds::CargoEvent> levelIn;std::map<uint64_t,std::pair<uint32_t,uint64_t>> levelWants;bool levelTried=false,levelTell=false;
    mod::structures::Sync structSync{mod::structures::clockNow()};uint64_t structReadAt=0,structSent=0,structMade=0,structIdBase=0,imageSize=0,structPorter=0,structSettled=0;bool structTimed=false,structLinked=false,structTell=false;
    void tickStructures(uint64_t now) {
        if(!core||!sampler)return;   // like tickCargo: watched while the partner is away, sent when it connects
        bool coop=partnerMode()&&construct;
        // Incoming structures arrive with the cargo events (type 3); tickCargo hands them over in structIn.
        uint64_t manager=0;std::vector<mod::structures::Record> records;
        auto table=[&]()->const std::vector<mod::structures::Record>&{
            if(records.empty()&&sampler->read(sampler->base+0x7bf4960,&manager,8)&&manager){
                if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
                auto t0=mod::nowUs();records=mod::structures::readTable(*sampler,manager,sampler->base,imageSize);
                if(!structTimed){structTimed=true;std::ostringstream o;o<<"STRUCT table read: "<<records.size()<<" records, "<<(mod::nowUs()-t0)/1000.<<" ms\n";note(o.str().c_str());}}
            return records;};
        for(auto& e:structIn) {
            if(!coop){note("STRUCT partner structure ignored (not in peer mode)\n");continue;}
            std::array<double,3> game{e.position[0],e.position[2],e.position[1]};   // adapter -> game axes
            auto b=mod::structures::unpack(e.item,game,e.yaw);auto net=mod::structures::netVariant(b.type);
            if(!net){note(("STRUCT partner type "+std::to_string(b.type)+" has no Net variant; ignored\n").c_str());continue;}
            netCopies.built(e.ref,*net,b.position);
#ifndef MOD_MUTANT_STRUCTURE_TWICE
            // Already here: as the partner's copy from an earlier session, or as this porter's own (two players on
            // copies of one save both have it).
            if(mod::structures::standing(table(),*net,b.position)||mod::structures::standing(table(),b.type,b.position)){note(("STRUCT partner structure ref "+std::to_string(e.ref)+" already stands here\n").c_str());continue;}
#endif
            mod::puppet::Transform t;t.position=b.position;t.rotation=mod::structures::rotation(b.yaw,b.pitch,b.roll);
            // Through the request without the wait for a build effect, so heavy structures stand at once (double.cpp);
            // the export (which sets that wait) only where the request functions were not recognised.
            if(constructRequest)constructRequest(*net,t,{});else construct(*net,t,false);
            ++structMade;
            std::ostringstream o;o<<"STRUCT created partner type "<<int(b.type)<<" as "<<int(*net)<<" ref "<<e.ref<<" at "<<b.position[0]<<","<<b.position[1]<<","<<b.position[2]<<"\n";note(o.str().c_str());
        }
        structIn.clear();
        if(!coop)levelIn.clear();
        if(!coop||now-structReadAt<500)return;
        structReadAt=now;
        if(!structIdBase)structIdBase=(nonce()>>32)<<20;
        records.clear();if(table().empty())return;
        // On joining, and after a save was loaded: the structures the save already has go to the partner too
        // (share_saved_structures); the partner skips those that already stand there.
        { auto anchor=anchorNow();bool linked=core->connected();
          if(anchor.entity!=structPorter){structPorter=anchor.entity;structSettled=now+10000;structTell=true;}
          if(linked&&!structLinked)structTell=true;
          structLinked=linked;
          if(structTell&&linked&&structPorter&&now>=structSettled){
              structTell=false;levelTell=true;
              if(config.shareSavedStructures){
                  auto all=structSync.everything(records);
                  for(auto& b:all){ds::CargoEvent e;e.type=3;e.item=mod::structures::pack(b);e.ref=structIdBase+b.id;e.yaw=b.yaw;e.position={b.position[0],b.position[2],b.position[1]};core->queueCargo(e);++structSent;}
                  std::ostringstream o;o<<"STRUCT this world's "<<all.size()<<" structures -> partner\n";note(o.str().c_str());
              }
          } }
        // Upgrades: a structure that rose a level here (this porter's, or the partner's copy) goes to the partner;
        // what the partner reports is raised here once the structure stands, with the game's own routine for
        // materials from other players.
        if(!levelTried){levelTried=true;try{levelApi=mod::roads::nativeLevels(*sampler);}catch(const std::exception& e){note((std::string("STRUCT upgrades unavailable: ")+e.what()+"\n").c_str());}}
        if(levelApi.raise){
            std::vector<mod::structures::LevelSync::Level> seen;std::map<uint64_t,const mod::structures::Record*> byRef;
            for(auto& r:records){
                if(r.state!=1&&r.state!=2)continue;                       // built (in or out of range)
                std::optional<uint64_t> ref;
                if(r.id>=mod::structures::PlayerFirst&&r.id<mod::structures::NetFirst)ref=structIdBase+r.id;
                else if(r.id>=mod::structures::NetFirst)ref=netCopies.refAt(r.type,r.at.position);
                if(!ref||r.level<1||r.level>mod::structures::LevelSync::MaxLevel)continue;
                seen.push_back({*ref,r.level});byRef[*ref]=&r;
            }
            auto tell=[&](const mod::structures::LevelSync::Level& l){ds::CargoEvent e;e.type=LevelWire;e.item=l.level;e.ref=l.ref;core->queueCargo(e);++structSent;};
            // Materials delivered here (item 100 + kind, the amount in the position) go to the same structure there.
            { std::vector<mod::structures::MaterialSync::Have> have;for(auto& [ref,r]:byRef)have.push_back({ref,r->own});
              for(auto& d:materialSync.observe(have)){
                  ds::CargoEvent e;e.type=LevelWire;e.item=100u+d.kind;e.ref=d.ref;e.position={double(d.amount),0,0};core->queueCargo(e);++structSent;
                  std::ostringstream o;o<<"STRUCT "<<d.amount<<" of material "<<int(d.kind)<<" delivered to ref "<<d.ref<<" here -> partner\n";note(o.str().c_str());}
              for(auto it=levelIn.begin();it!=levelIn.end();){
                  if(it->item<100){++it;continue;}
                  mod::structures::MaterialSync::Delivered d{it->ref,uint8_t(it->item-100),int32_t(it->position[0])};auto f=byRef.find(d.ref);
                  if(mod::structures::MaterialSync::wanted(d)&&f!=byRef.end()&&levelApi.give){
                      mod::roads::Set s{};s[d.kind]=d.amount;levelApi.give(f->second->object,s);
                      std::ostringstream o;o<<"STRUCT partner delivered "<<d.amount<<" of material "<<int(d.kind)<<" to ref "<<d.ref<<": counted here\n";note(o.str().c_str());}
                  it=levelIn.erase(it);
              } }
            for(auto& l:levelSync.observe(seen)){tell(l);std::ostringstream o;o<<"STRUCT ref "<<l.ref<<" reached level "<<l.level<<" here -> partner\n";note(o.str().c_str());}
            if(levelTell){levelTell=false;for(auto& l:seen)if(l.level>=2)tell(l);}
            for(auto& e:levelIn)levelWants[e.ref]={e.item,now+60000};
            for(auto it=levelWants.begin();it!=levelWants.end();){
                auto f=byRef.find(it->first);
                if(f==byRef.end()){if(now>it->second.second)it=levelWants.erase(it);else ++it;continue;}   // the copy is still being built
                mod::structures::LevelSync::Level l{it->first,it->second.first};
                if(mod::structures::LevelSync::wanted(f->second->level,l)){
                    levelSync.applied(l);auto did=levelApi.raise(f->second->object,l.level);
                    std::ostringstream o;o<<"STRUCT partner's structure ref "<<l.ref<<" is level "<<l.level<<", here "<<f->second->level<<": "<<did<<"\n";note(o.str().c_str());
                }
                it=levelWants.erase(it);
            }
        }
        levelIn.clear();
        for(auto& b:structSync.observe(records)) {
            ds::CargoEvent e;e.type=3;e.item=mod::structures::pack(b);e.ref=structIdBase+b.id;e.yaw=b.yaw;
            e.position={b.position[0],b.position[2],b.position[1]};   // game -> adapter axes
            core->queueCargo(e);++structSent;
            std::ostringstream o;o<<"STRUCT built type "<<int(b.type)<<" id "<<b.id<<" at "<<b.position[0]<<","<<b.position[1]<<","<<b.position[2]<<" -> partner\n";note(o.str().c_str());
        }
        // The partner dismantled a structure: once our Net copy stands, remove it (Net only, a 3 m box around it).
        for(auto& at:netCopies.due(records,now)) {
            if(!unconstruct)break;
            mod::puppet::Transform t;t.position=at;t.rotation={1,0,0,0,1,0,0,0,1};
            unconstruct({-1.5f,-1.5f,-3,0},{1.5f,1.5f,3,0},t,false,false,true);++structRemoved;
            std::ostringstream o;o<<"STRUCT partner removed at "<<at[0]<<","<<at[1]<<","<<at[2]<<"\n";note(o.str().c_str());
        }
        for(auto& rm:structSync.takeRemoved()) {
            ds::CargoEvent e;e.type=4;e.ref=structIdBase+rm.id;e.item=rm.type;e.position={rm.position[0],rm.position[2],rm.position[1]};   // game -> adapter axes
            core->queueCargo(e);
            note(("STRUCT dismantled id "+std::to_string(rm.id)+" -> partner\n").c_str());
        }
    }
    mod::structures::NetCopies netCopies;uint64_t structRemoved=0;
    std::vector<ds::CargoEvent> structIn;
    // Shared orders (orders.h): opt-in share_orders. Standard orders only.
    mod::orders::UnitSync unitSync;
    mod::orders::Sync orderSync;std::vector<ds::CargoEvent> orderIn;std::function<bool(uint64_t,uint8_t)> orderRequest;std::map<uint64_t,uint8_t> orderDetails;
    uint64_t orderReadAt=0,orderSent=0,orderApplied=0;bool orderTried=false,orderLinked=false;
    // The story (opt-in experiments): share_story_orders widens the order scope one way, host to guest (orders.h);
    // story_resync moves the host's fresh checkpoint to the guest and loads it there (story.h).
    mod::orders::StoryWatch storyWatch;uint64_t storyWatchAt=0;
    std::unique_ptr<mod::story::Host> storyHost;std::unique_ptr<mod::story::Guest> storyGuest;mod::story::Serve storyServe;std::unique_ptr<mod::story::Fetch> storyFetch;
    std::vector<ds::CargoEvent> storyIn;std::function<void()> storySave;std::function<int(uint8_t,uint8_t)> storyLoad;
    std::optional<mod::story::Account> storyAccount;std::optional<mod::story::Stamp> storyNewest;std::filesystem::path storyFolder,storyCommand;
    bool storyTried=false,storyKeyCommand=false;uint64_t storyLookAt=0,storyPollAt=0,storyWatchUntil=0,storyWatchNext=0,storyChunks=0;int storyPercent=-1;mod::marker::KeyEdge storyEdge;
    uint32_t storyOfferGeneration=0;uint64_t storyOfferUntil=0;   // a written checkpoint still to be read and offered
    unsigned guardNoted=0,cullNoted=0,walkNoted=0;
    // The partner body's queue of deferred rep calls (game_offsets.md, "Deferred rep calls"): what the mod's own
    // calls put there in a tick is run at the end of that tick with the game's own flush, so no node waits for a
    // rep update the body may not get before the game resets the arena the nodes live in.
    struct RepWatch { uint64_t entity=0,entryEntity=0,entryHead=0,flushed=0,waiting=0; };
    RepWatch repBody,repSelf;uint64_t repWatch=0,repNoted=0,repNotedAt=0;bool repTried=false;std::function<void(uint64_t)> repFlush;
    uint64_t repQueue(uint64_t entity,uint64_t* repOut=nullptr){
        uint64_t rep=0,head=0;if(!entity||!sampler||!sampler->read(entity+0x60,&rep,8)||!rep||!sampler->read(rep+0x228,&head,8))return 0;
        if(repOut)*repOut=rep;
        return head;
    }
    // The game's culling pass (game_offsets.md, "Culling job and a drawable that left the tree") walks its tree with no
    // lock, and a drawable moved meanwhile can end up listed with no place. The mod moves and attaches entities in
    // its tick, so the tick first waits (at most 4 ms) for a pass that is running to end: manager
    // *(image+0x578c130), +0x8 jobs running, +0x3c pass active.
    uint64_t cullTicks=0,cullBusy=0,cullGaveUp=0,cullNotedAt=0;
    void cullQuiet(uint64_t now){
        uint64_t manager=0,vtable=0;
        if(!sampler||!sampler->read(sampler->base+0x578c130,&manager,8)||!manager||!sampler->read(manager,&vtable,8)||vtable!=sampler->base+0x3c0e780)return;
        auto busy=[&]{uint8_t pass=0;uint32_t jobs=0;return sampler->readOnce(manager+0x3c,&pass,1)&&sampler->readOnce(manager+8,&jobs,4)&&(pass||jobs);};
        ++cullTicks;
        if(busy()){++cullBusy;auto t0=mod::nowUs();while(busy()){if(mod::nowUs()-t0>4000){++cullGaveUp;break;}std::this_thread::yield();}}
        if(now-cullNotedAt>=60000&&cullBusy){cullNotedAt=now;std::ostringstream o;o<<"CULL a pass was running when the tick began "<<cullBusy<<" of "<<cullTicks<<" times; not over within 4 ms "<<cullGaveUp<<" times\n";note(o.str().c_str());}
    }
    void repTickStart(){
        if(!sampler)return;
        // The partner body and this porter: the mod calls the game on both from its tick.
        repBody.entity=repWatch;repSelf.entity=anchorNow().entity;
        for(auto* w:{&repBody,&repSelf}){w->entryEntity=w->entity;w->entryHead=repQueue(w->entity);if(w->entryHead)++w->waiting;}
    }
    // The body is made from the player's resource, so it carries the player's inventory component
    // (DSPlayerAKukanInventoryComponent, vtable 0x3d7eec8), whose update, while its "active" bit (+0x270 bit 0) is
    // set, sets shader variables on the entities a global names (this porter and his gear) from the body's own
    // update job: an unlocked write to another entity's queue of deferred calls from another worker, which is what
    // corrupted those queues (game_offsets.md, "Deferred rep calls"). The body has no inventory to show: the bit is
    // kept clear on the body.
    uint64_t kukanBody=0,kukanComponent=0,kukanCleared=0,kukanNoted=0,kukanNotedAt=0;
    void quietBodyInventory(uint64_t body,uint64_t now){quietInventoryOf(body,now,kukanBody,kukanComponent);}
    void quietInventoryOf(uint64_t body,uint64_t now,uint64_t& kukanBody,uint64_t& kukanComponent){
        if(!sampler||!body){kukanBody=0;kukanComponent=0;return;}
        uint64_t vtable=0;
        if(body!=kukanBody||!kukanComponent||!sampler->read(kukanComponent,&vtable,8)||vtable!=sampler->base+0x3d7eec8){
            kukanBody=body;kukanComponent=0;int32_t count=0;uint64_t list=0;
            if(!sampler->read(body+0x90,&count,4)||!sampler->read(body+0x98,&list,8)||!list||count<=0||count>512)return;
            std::vector<uint64_t> parts;parts.resize(size_t(count));if(!sampler->read(list,parts.data(),parts.size()*8))return;
            for(auto part:parts){uint64_t v=0;if(part&&sampler->read(part,&v,8)&&v==sampler->base+0x3d7eec8){kukanComponent=part;break;}}
            if(!kukanComponent)return;
        }
        uint8_t state=0;if(!sampler->read(kukanComponent+0x270,&state,1)||!(state&1))return;
#ifdef _WIN32
        *reinterpret_cast<volatile uint8_t*>(kukanComponent+0x270)=uint8_t(state&~1u);
#endif
        ++kukanCleared;
        if(kukanCleared!=kukanNoted&&(kukanNoted<3||now-kukanNotedAt>=30000)){kukanNoted=kukanCleared;kukanNotedAt=now;
            note(("BODY the body's inventory component had been switched on by the game: switched off ("+std::to_string(kukanCleared)+" times so far)\n").c_str());}
    }
    // The game updates entities joined by update links one after another (a parent and its children are joined this
    // way) and other entities side by side on its workers. The body is a second entity of the player's kind: code it
    // runs in its own update reaches this porter's entities through the game's globals, and the game's queue of
    // deferred calls on an entity takes no lock, so side by side the two corrupted this porter's queues (bad
    // function pointers, then the game thread waiting for good; about one run in six of an order taken at a
    // terminal; game_offsets.md, "Deferred rep calls"). Joined to this porter with the game's own link call
    // (0x23f4040(owner+0x208, other, owner, kind 0), what SetParent uses) the body is never updated beside him.
    // Since 2026-11-20 the writer is named and skipped for the mod's bodies (repguard.h), so by default bodies are no
    // longer joined (body_update_link=true joins them again; it is the default only with body_rep_guard=false).
    uint64_t linkedBody=0,linkedPlayer=0;
    void linkBodyUpdate(uint64_t body,uint64_t player){
        if(!config.bodyUpdateLink||!sampler||!body||!player||(body==linkedBody&&player==linkedPlayer))return;
        linkedBody=body;linkedPlayer=player;
        if(joinUpdateGroup(body,player))note("BODY joined to this porter's update group\n");
    }
    bool joinUpdateGroup(uint64_t body,uint64_t player){
#ifdef _WIN32
        static const uint8_t want[16]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57};uint8_t got[16]{};
        if(!sampler->read(sampler->base+0x23f4040,got,16)||std::memcmp(got,want,16)){note("BODY update link unavailable: the link function differs\n");return false;}
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint32_t)>(sampler->base+0x23f4040)(player+0x208,body,player,0);
        return true;
#else
        (void)body;(void)player;return false;
#endif
    }
    // One tick of the crowd experiment (game thread, after the partner's body was driven).
    void tickCrowd(const mod::puppet::Anchor& anchor,const mod::puppet::Transform* goal,const ds::Animation* sample,bool fresh,double speed,uint32_t actions,uint64_t now){
        if(!crowdBodies||(!crowdWanted&&!crowdBodies->size()))return;
        uint64_t began=mod::nowUs();
        if(crowdTickAt&&now-crowdTickAt>crowdGapWorstMs)crowdGapWorstMs=now-crowdTickAt;
        crowdTickAt=now;
        // Rings of 6, 12, 18 ... bodies, 2 m apart, at the centre's height (flat ground is assumed). With no centre
        // (no partner shown and no readable porter) they wait hidden.
        std::vector<mod::puppet::Transform> places(crowdWanted);std::vector<mod::others::Want> wants(crowdWanted);
        bool centred=goal||(anchor.entity&&anchor.pose.available);
        mod::puppet::Transform centre;if(goal)centre=*goal;else if(centred)centre=mod::puppet::transform(anchor.pose);
        for(size_t i=0;i<crowdWanted;++i){
            size_t ring=1,first=0;while(i>=first+6*ring){first+=6*ring;++ring;}
            double angle=6.283185307179586*double(i-first)/double(6*ring),radius=2.0*double(ring);
            places[i]=centre;places[i].position[0]+=radius*std::cos(angle);places[i].position[1]+=radius*std::sin(angle);
            wants[i].key=i;if(centred){wants[i].goal=&places[i];wants[i].sample=sample;wants[i].fresh=fresh;wants[i].speed=speed;wants[i].actions=actions;}
        }
        crowdBodies->drive(wants,anchor,now);
        uint64_t took=mod::nowUs()-began;crowdSumUs+=took;++crowdTicks;if(took>crowdWorstUs)crowdWorstUs=took;
        if(now-crowdNotedAt>=5000){crowdNotedAt=now;std::ostringstream o;
            o<<"CROWD wanted "<<crowdWanted<<" made "<<crowdBodies->made()<<" driving "<<crowdBodies->driving()<<" given up "<<crowdBodies->givenUp()<<" tick avg "<<(crowdTicks?crowdSumUs/crowdTicks:0)<<" us worst "<<crowdWorstUs
             <<" us, longest gap between ticks "<<crowdGapWorstMs<<" ms over "<<crowdTicks<<" ticks\n";note(o.str().c_str());
            crowdSumUs=crowdTicks=crowdWorstUs=crowdGapWorstMs=0;}
    }
    // The game thread's last tick, for the watchdog on the mod's own thread (guard_win.h, breakEndlessWalk).
    std::atomic<uint64_t> gameTickUs{0};uint64_t ringTriedUs=0;unsigned ringNoted=0;
    void watchRing(uint64_t clockUs){
#ifdef _WIN32
        uint64_t last=gameTickUs.load(std::memory_order_relaxed);
        if(!last||clockUs<last||clockUs-last<2000000||clockUs-ringTriedUs<500000)return;
        ringTriedUs=clockUs;mod::guard::breakEndlessWalk();
        unsigned n=mod::guard::ringsBroken.load();
        if(n!=ringNoted){ringNoted=n;try{note(("GUARD the game thread was waiting for a walk of a dangling queue that did not end: the walk was sent to its end ("+std::to_string(n)+" so far)\n").c_str());}catch(...){}}
#else
        (void)clockUs;
#endif
    }
    void repTickEnd(uint64_t now){
        gameTickUs.store(mod::nowUs(),std::memory_order_relaxed);
        if(!repTried&&sampler){repTried=true;
#ifdef _WIN32
            static const uint8_t want[17]={0x48,0x89,0x5c,0x24,0x18,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x99,0x28,0x02,0x00,0x00};uint8_t got[17]{};
            if(sampler->read(sampler->base+0x237e240,got,17)&&!std::memcmp(got,want,17)){auto f=reinterpret_cast<void(*)(uint64_t)>(sampler->base+0x237e240);repFlush=[f](uint64_t rep){f(rep);};}
#endif
        }
        // Only what was queued during this tick (the queue was empty when the tick began, or the entity is new to
        // this tick): those nodes are fresh.
        repBody.entity=repWatch;
        for(auto* w:{&repBody,&repSelf}){
            uint64_t rep=0;
            if(repFlush&&w->entity&&(w->entity!=w->entryEntity||!w->entryHead)&&repQueue(w->entity,&rep)&&rep){repFlush(rep);++w->flushed;}
        }
        uint64_t sum=repBody.flushed+repBody.waiting+repSelf.flushed+repSelf.waiting;
        if(sum!=repNoted&&now-repNotedAt>=30000){repNoted=sum;repNotedAt=now;
            std::ostringstream o;o<<"REP deferred calls queued in the mod's tick were run at its end: body "<<repBody.flushed<<", porter "<<repSelf.flushed<<" times; found waiting when a tick began: body "<<repBody.waiting<<", porter "<<repSelf.waiting<<" times\n";note(o.str().c_str());}
    }
    void tickGuard() {
#ifdef _WIN32
        unsigned n=mod::guard::skipped.load();
        if(n!=guardNoted){
            for(unsigned i=guardNoted;i<n&&i<8;++i){
                auto& e=mod::guard::seen[i];uint64_t base=sampler?sampler->base:0;std::ostringstream o;o<<std::hex<<"GUARD hit "<<i<<": target 0x"<<e.target<<" vtable ";
                if(base&&e.vtable>=base&&e.vtable<base+0x8000000)o<<"ds.exe+0x"<<e.vtable-base;else o<<"0x"<<e.vtable;
                o<<" callers ds.exe+0x"<<(e.caller>base?e.caller-base:0)<<" ds.exe+0x"<<(e.caller2>base?e.caller2-base:0)<<"\n";note(o.str().c_str());
            }
            guardNoted=n;note(("GUARD a deferred call with a bad function was skipped ("+std::to_string(n)+" so far; "+std::to_string(mod::guard::abandoned.load())+" times the rest of that entity's queue was dropped)\n").c_str());}
        unsigned w=mod::guard::walkLeft.load()+mod::guard::abandoned.load();
        if(w!=walkNoted){walkNoted=w;std::ostringstream o;o<<"GUARD a dangling queue of deferred calls was left "<<w<<" times ("<<mod::guard::unwound.load()<<" from deeper frames); entities"<<std::hex;
            for(auto& q:mod::guard::queueEntity)if(uint64_t e=q.load())o<<" 0x"<<e;
            o<<"\n";note(o.str().c_str());}
        unsigned c=mod::guard::cullSkipped.load();
        if(c!=cullNoted&&(c<16||c-cullNoted>=1000||!cullNoted)){
            cullNoted=c;std::ostringstream o;o<<"GUARD the culling job met a drawable that had left the tree: skipped ("<<c<<" so far, "<<mod::guard::cullRepaired.load()<<" mended)";
            uint64_t base=sampler?sampler->base:0;
            for(auto& s:mod::guard::cullSeen)if(uint64_t at=s.object.load())o<<std::hex<<"; object 0x"<<at<<" vtable ds.exe+0x"<<(s.vtable>base?s.vtable-base:0)<<" index 0x"<<s.index<<" flags 0x"<<s.flags<<std::dec<<" x"<<s.hits.load();
            o<<"\n";note(o.str().c_str());}
#endif
    }
    void storySend(const std::string& d) {
#ifndef MOD_FAKE_NETWORK
        if(config.group)return;   // no partner (group play): the direct socket does not exist
        sendto(socket,d.data(),int(d.size()),0,reinterpret_cast<sockaddr*>(&peer),sizeof(peer));
#else
        (void)d;
#endif
    }
    // On the network thread, under the mod's lock: the checkpoint's datagrams (launcher/saves.h) from the partner.
    void storyDatagram(const std::string& d) {
        if(storyHost){auto a=storyServe.answer(d);if(!a.empty()){storySend(a);++storyChunks;}}
        else if(storyFetch)storyFetch->take(d);
    }
    void storyPoll(uint64_t now) {
        if(!storyFetch||now<storyPollAt||!core||!core->connected())return;
        storyPollAt=now+20;for(auto& d:storyFetch->poll(16))storySend(d);
    }
    void storyTell(const mod::story::News& n){core->queueCargo(mod::story::encode(n));}
    std::string storyState(const mod::story::SaveState& s){
        std::ostringstream o;o<<"readable="<<s.readable<<" in_game="<<s.inGame<<" requests="<<s.requests<<" pending_type="<<int(s.pendingType)<<" module_state="<<int(s.module);
        if(storyNewest)o<<" newest="<<storyNewest->folder<<" size="<<storyNewest->size<<" time="<<storyNewest->time;else o<<" newest=none";
        return o.str();
    }
    void tickStory(uint64_t now) {
        if(!core||!sampler){storyIn.clear();return;}
        bool on=config.storyResync!="off";
        if((on||config.shareStoryOrders)&&cache.available&&now-storyWatchAt>=1000){
            storyWatchAt=now;
            for(auto& m:storyWatch.observe(mod::orders::readOrders(*sampler,sampler->base,orderDetails))){
                std::ostringstream o;o<<"ORDER story "<<std::hex<<m.now.id<<std::dec<<" (detail "<<int(m.now.detail)<<") state "<<m.was.state<<"->"<<m.now.state<<" result "<<int(m.was.result)<<"->"<<int(m.now.result)<<"\n";note(o.str().c_str());
            }
        }
        // The lab commands below also run without the resync (group play has no partner to resync with) while
        // puppet_probe is on, as the other puppet command files do: only while a command waits or a watch runs.
        if(!on&&!(config.puppetProbe&&(storyWatchUntil||commandWaiting(storyCommand)))){storyIn.clear();return;}
        bool host=config.role=="host";
        if(!storyTried){
            storyTried=true;
            try{storyAccount=mod::story::account(storyFolder);}catch(const std::exception& e){note((std::string("STORY saves unavailable: ")+e.what()+"\n").c_str());}
            try{storySave=mod::story::nativeSave(*sampler);}catch(const std::exception& e){note((std::string("STORY save request unavailable: ")+e.what()+"\n").c_str());}
            try{storyLoad=mod::story::nativeLoad(*sampler);}catch(const std::exception& e){note((std::string("STORY load request unavailable: ")+e.what()+"\n").c_str());}
        }
        if(on&&!storyHost&&!storyGuest){
            bool automatic=config.storyResync=="auto";
            if(host)storyHost=std::make_unique<mod::story::Host>(automatic);else storyGuest=std::make_unique<mod::story::Guest>(automatic);
            note((std::string("STORY resync on: ")+(host?"host":"guest")+", "+config.storyResync+", key "+std::to_string(config.storyKey)+", save "+(storySave?"armed":"off")+", load "+(storyLoad?"armed":"off")+", account "+(storyAccount?std::to_string(storyAccount->id):std::string("unknown"))+"\n").c_str());
        }
        auto state=mod::story::readSaveState(*sampler,sampler->base);
        bool connected=core->connected(),inWorld=cache.available&&!cache.gated&&!inEvent&&state.readable&&state.inGame;
        // Lab commands, each one call alone: "save 1", "load <type*100+slot>" (100: manualsave0), "state 0", "key 1",
        // "watch <seconds>" (the save state twice a second).
        if(commandWaiting(storyCommand)){
            auto text=takeCommand(storyCommand,"story");
            auto stamp=mod::runStamp();
            if(mod::puppet::parseCargoCommand(text,stamp,"state")){if(storyAccount)storyNewest=mod::story::newest(storyAccount->folder);note(("STORY test: state "+storyState(state)+"\n").c_str());}
            else if(auto w=mod::puppet::parseCargoCommand(text,stamp,"watch");w&&*w<=600){storyWatchUntil=now+uint64_t(*w)*1000;storyWatchNext=0;}
            else if(mod::puppet::parseCargoCommand(text,stamp,"key")){storyKeyCommand=true;note("STORY test: catch-up key\n");}
            else if(mod::puppet::parseCargoCommand(text,stamp,"save")){
                if(!storySave||!inWorld)note((std::string("STORY test: save not asked (")+(storySave?"not in the world":"unavailable")+")\n").c_str());
                else{note(("STORY test: asking for a checkpoint; before: "+storyState(state)+"\n").c_str());storySave();
                     note(("STORY test: asked; after: "+storyState(mod::story::readSaveState(*sampler,sampler->base))+"\n").c_str());if(!storyWatchUntil)storyWatchUntil=now+90000;}
            }
            else if(auto l=mod::puppet::parseCargoCommand(text,stamp,"load");l&&*l<10000){
                if(!storyLoad||!inWorld||state.requests||state.pending)note((std::string("STORY test: load not asked (")+(!storyLoad?"unavailable":!inWorld?"not in the world":"the game is saving")+")\n").c_str());
                else{note(("STORY test: asking the game to load type "+std::to_string(*l/100)+" slot "+std::to_string(*l%100)+"; before: "+storyState(state)+"\n").c_str());
                     int r=storyLoad(uint8_t(*l/100),uint8_t(*l%100));
                     note(("STORY test: load result "+std::to_string(r)+" (0 not asked, 1 the game does not list that save, 2 asked); after: "+storyState(mod::story::readSaveState(*sampler,sampler->base))+"\n").c_str());if(!storyWatchUntil)storyWatchUntil=now+90000;}
            }
            else note("STORY test: command refused\n");
        }
        if(storyWatchUntil&&now>=storyWatchNext){
            storyWatchNext=now+500;if(now>=storyWatchUntil)storyWatchUntil=0;
            if(storyAccount)storyNewest=mod::story::newest(storyAccount->folder);
            note(("STORY watch: porter="+std::to_string(cache.available)+" event="+std::to_string(inEvent)+" "+storyState(state)+"\n").c_str());
        }
        if(!on){storyIn.clear();return;}
        std::vector<mod::story::News> news;
        for(auto& e:storyIn){if(auto n=mod::story::decode(e))news.push_back(*n);else note("STORY refused: malformed news\n");}
        storyIn.clear();
        if(storyHost){
            mod::story::HostIn in;in.now=now;in.connected=connected;in.inWorld=inWorld;in.saveBusy=state.requests||state.pending;in.episode=cache.story.episode;in.completed=storyWatch.completed();
            for(auto& n:news){
                if(n.what==mod::story::Ask)in.asked=true;
                else if(n.what==mod::story::Loaded)note(("STORY the partner loaded generation "+std::to_string(n.generation)+" ("+std::to_string(storyChunks)+" chunks served so far)\n").c_str());
                else if(n.what==mod::story::Failed)note(("STORY the partner could not load generation "+std::to_string(n.generation)+"\n").c_str());
            }
            if(storyAccount&&connected&&now-storyLookAt>=(storyHost->waiting()?500u:mod::activeTimers().storyLookIdleMs)){storyLookAt=now;storyNewest=mod::story::newest(storyAccount->folder);}
            in.newest=storyNewest;
            auto out=storyHost->tick(in);
            for(auto& l:out.log)note((l+"\n").c_str());
            if(out.save){if(storySave)storySave();else note("STORY save request unavailable: nothing asked\n");}
            if(out.offer){storyOfferGeneration=out.generation;storyOfferUntil=now+20000;}
            if(storyOfferGeneration){
                // The checkpoint the game just wrote, and no other: the newest readable one could be an older save.
                // The game can still be writing the file, so the read is tried again for twenty seconds.
                std::optional<launcher::saves::Checkpoint> c;std::string why="the save folder is not known";
                if(storyAccount&&storyNewest)c=launcher::saves::named(storyAccount->folder,storyNewest->folder,&why);
                if(c)storyServe.offer(config.session,storyOfferGeneration,*c);
                if(c&&storyServe.news().what){storyOfferGeneration=0;storyTell(storyServe.news());note(("STORY offering "+c->folder+" to the partner, "+std::to_string(c->bytes.size())+" bytes\n").c_str());}
                else if(now>=storyOfferUntil){
                    storyOfferGeneration=0;storyHost->unreadable();
                    // What was there, for the record: the size and the first bytes (three decimal sizes lead a checkpoint).
                    std::string seen="unknown";
                    if(storyAccount&&storyNewest){std::error_code ec;auto file=storyAccount->folder/storyNewest->folder/"checkpoint.dat";auto size=std::filesystem::file_size(file,ec);
                        std::ifstream f(file,std::ios::binary);char head[24]{};f.read(head,sizeof head);std::ostringstream o;o<<(ec?0:size)<<" bytes, head";
                        for(std::streamsize i=0;i<f.gcount();++i)o<<' '<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(static_cast<unsigned char>(head[i]));seen=o.str();}
                    note(("STORY the checkpoint could not be read ("+(c?std::string("too large or empty"):why)+"; file "+seen+"): nothing offered\n").c_str());}
            }
        }
        if(storyGuest){
            mod::story::GuestIn in;in.now=now;in.connected=connected;in.inWorld=inWorld;in.porter=cache.available;in.saveBusy=state.requests||state.pending;in.news=news;
            in.key=storyEdge.pressed(connected&&config.storyKey&&modKey(config.storyKey),now)||storyKeyCommand;storyKeyCommand=false;
            in.fetched=storyFetch&&storyFetch->done();
            if(storyFetch&&!in.fetched){int p=storyFetch->percent()/25*25;if(p!=storyPercent){storyPercent=p;note(("STORY fetch "+std::to_string(p)+"%\n").c_str());}}
            auto out=storyGuest->tick(in);
            for(auto& l:out.log)note((l+"\n").c_str());
            if(out.ask)storyTell({mod::story::Ask,1,0,0});
            if(out.fetch){storyFetch=std::make_unique<mod::story::Fetch>(config.session,*out.fetch);storyPercent=-1;storyPollAt=0;}
            if(out.notice&&notices)notices->event(mod::notice::Kind::StoryOffer,partnerName,now);
            if(out.install){
                bool ok=false;
                try{if(!storyAccount||!storyFetch)throw std::runtime_error("no account folder");mod::story::install(*storyAccount,storyFetch->bytes());ok=true;note("STORY the partner's checkpoint is in place as manualsave0 (re-signed for this account)\n");}
                catch(const std::exception& e){note((std::string("STORY install failed: ")+e.what()+"\n").c_str());}
                storyGuest->installed(ok);
                if(!ok){storyFetch.reset();if(notices)notices->event(mod::notice::Kind::StoryFailed,partnerName,now);}
            }
            if(out.load){
                int r=storyLoad?storyLoad(mod::story::LoadType,mod::story::LoadSlot):-1;
                note(("STORY load request result "+std::to_string(r)+" (2 asked, 1 the game does not list the save, 0 not asked, -1 unavailable); "+storyState(mod::story::readSaveState(*sampler,sampler->base))+"\n").c_str());
                if(r!=2){auto refused=storyGuest->refused(now);if(refused.tell)out.tell=refused.tell;note("STORY load refused\n");}
            }
            if(out.tell){
                if(connected)storyTell(*out.tell);
                storyFetch.reset();
                if(out.tell->what==mod::story::Loaded){
                    // A new world: what the order sync knew is the old one's. It learns again; nothing of the load is told as news.
                    orderSync.reset();unitSync=mod::orders::UnitSync();storyWatch.reset();
                    if(notices)notices->event(mod::notice::Kind::StoryLoaded,partnerName,now);
                }
                else if(notices)notices->event(mod::notice::Kind::StoryFailed,partnerName,now);
            }
        }
    }
    // A unit of an order marked delivered here as the game's own hand-in leaves its row (the packed word and the cargo's
    // two condition values, then the state; only while the row still says not delivered), and this game's copy of that
    // cargo lying in the world removed (never one on the porter). For the partner's hand-ins (tickOrders) and a party's
    // (tickGroupOrders). Returns how many cargo records were removed.
    unsigned deliverUnitHere(const mod::orders::Unit& u,uint32_t packed,float l0,float l1){
#ifdef _WIN32
        uint16_t seen=0;
        if(sampler->read(u.stateAt,&seen,2)&&seen==mod::orders::NotDelivered){
            std::memcpy(reinterpret_cast<void*>(u.stateAt+4),&packed,4);std::memcpy(reinterpret_cast<void*>(u.stateAt+0x10),&l0,4);std::memcpy(reinterpret_cast<void*>(u.stateAt+0x14),&l1,4);
            *reinterpret_cast<uint16_t*>(u.stateAt)=mod::orders::Delivered;
        }
#else
        (void)packed;(void)l0;(void)l1;
#endif
        unsigned removed=0;uint64_t manager=0;
        if(cargoDelete&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))
                if(r.mission==u.mission&&r.unit==u.unit&&mod::cargo::location(r)==mod::cargo::InWorld){cargoDelete(r.index);++removed;}
        return removed;
    }
    void tickOrders(uint64_t now) {
        if(!core||!sampler||!config.shareOrders){orderIn.clear();return;}
        if(!orderTried){orderTried=true;try{orderRequest=mod::orders::nativeRequest(*sampler);}catch(const std::exception& e){note((std::string("ORDER unavailable: ")+e.what()+"\n").c_str());}}
        bool linked=core->connected()&&partnerMode();
        // Story orders travel one way: the host tells, the guest takes (share_story_orders).
        orderSync.scope.storyOut=config.shareStoryOrders&&config.role=="host";
        orderSync.scope.storyIn=config.shareStoryOrders&&(config.role=="guest"||config.role=="client");
        if(!linked&&orderLinked)orderSync.reset();   // the next partner is told what is under way
        orderLinked=linked;
        if(!orderRequest||!linked){orderIn.clear();return;}
        if(orderIn.empty()&&now-orderReadAt<mod::activeTimers().orderReadMs)return;
        orderReadAt=now;
        auto orders=mod::orders::readOrders(*sampler,sampler->base,orderDetails);if(orders.empty())return;
        static const char* names[]={"","start","success","fail"};
        std::vector<mod::orders::Unit> units;if(config.shareOrderUnits)units=mod::orders::readUnits(*sampler,sampler->base);
        for(auto& e:orderIn){
            if((e.item&0xffff)>=mod::orders::UnitBase&&(e.item&0xffff)<mod::orders::UnitBase+64){
                // The partner handed a unit in: it is delivered here too, and this game's copy of that cargo goes.
                uint8_t n=uint8_t((e.item&0xffff)-mod::orders::UnitBase);
                if(!config.shareOrderUnits)continue;
                bool mine=false;for(auto& o:orders)if(o.id==e.ref)mine=mod::orders::takes(orderSync.scope,o);
                if(!mine){std::ostringstream o;o<<"ORDER partner handed in unit "<<int(n)<<" of "<<std::hex<<e.ref<<std::dec<<": not an order taken from the partner here\n";note(o.str().c_str());continue;}
                auto* u=unitSync.wanted(units,e.ref,n);
                std::ostringstream o;o<<"ORDER partner handed in unit "<<int(n)<<" of "<<std::hex<<e.ref<<std::dec;
                if(!u){o<<": not waiting here\n";note(o.str().c_str());continue;}
                unitSync.applied(e.ref,n);
                const uint32_t packed=(uint32_t(e.position[0])&0xffff)|((e.item>>16)<<16);
                const unsigned removed=deliverUnitHere(*u,packed,float(e.position[1]),float(e.position[2]));
                o<<": marked delivered, "<<removed<<" cargo record(s) removed\n";note(o.str().c_str());continue;
            }
            mod::orders::Change c{e.ref,uint8_t(e.item)};if(c.what<1||c.what>3)continue;
            if(!orderSync.wanted(orders,c)){std::ostringstream o;o<<"ORDER partner's "<<names[c.what]<<" of "<<std::hex<<c.id<<std::dec<<" does not apply here";
                for(auto& x:orders)if(x.id==c.id)o<<" (detail "<<int(x.detail)<<", state "<<x.state<<", result "<<int(x.result)<<")";   // a story order that does not fit: the two stories differ
                o<<"\n";note(o.str().c_str());continue;}
            bool ok=orderRequest(c.id,c.what);if(ok){orderSync.applied(c);++orderApplied;}
            if(ok&&config.shareOrderLoad){if(c.what==mod::orders::Start)orderLoads.started(c.id,true,now);else orderLoads.ended(c.id);}
            std::ostringstream o;o<<"ORDER partner: "<<names[c.what]<<" of "<<std::hex<<c.id<<std::dec<<(ok?" requested":" refused by the game")<<"\n";note(o.str().c_str());
        }
        if(!orderIn.empty()){orderIn.clear();return;}   // the game runs the requests on its next update: look again then
        std::vector<uint64_t> under;for(auto& o:orders)if(mod::orders::shareable(o)&&o.state==mod::orders::Progress)under.push_back(o.id);
        if(config.shareOrderLoad){cargoSync.shareMissions(under);orderLoads.underWay(under,now);}   // their cases are shared cargo that stays order cargo (tickCargo)
        if(config.shareOrderUnits){
            std::vector<uint64_t> underSent;for(auto& o:orders)if(mod::orders::sends(orderSync.scope,o)&&o.state==mod::orders::Progress)underSent.push_back(o.id);
            for(auto& u:unitSync.observe(units,underSent)){
                ds::CargoEvent e;e.type=mod::orders::WireType;e.item=uint32_t(mod::orders::UnitBase+u.unit);e.ref=u.mission;
                // The wire keeps positions within 100 km: the packed word travels as its low half there and its high
                // half in the item's upper bits; the two condition values are small numbers (a float is exact in a double).
                e.item|=(u.packed>>16)<<16;
                auto fits=[](float v){return std::isfinite(v)&&std::fabs(v)<=100000.f?double(v):0.0;};
                e.position={double(u.packed&0xffff),fits(u.life[0]),fits(u.life[1])};
                core->queueCargo(e);++orderSent;
                std::ostringstream o;o<<"ORDER unit "<<int(u.unit)<<" of "<<std::hex<<u.mission<<std::dec<<" handed in here -> partner\n";note(o.str().c_str());
            }
        }
        for(auto& c:orderSync.observe(orders)){
            ds::CargoEvent e;e.type=mod::orders::WireType;e.item=c.what;e.ref=c.id;core->queueCargo(e);++orderSent;
            if(config.shareOrderLoad&&c.what!=mod::orders::Start)orderLoads.ended(c.id);
            std::ostringstream o;o<<"ORDER "<<names[c.what]<<" of "<<std::hex<<c.id<<std::dec<<" here -> partner\n";note(o.str().c_str());
        }
    }
    // Shared rewards (rewards.h): opt-in share_rewards, with share_orders. A facility's connection points that rise
    // here are told to the partner as a total; his total is topped up here with the game's own routine.
    mod::rewards::Sync rewardSync;std::vector<ds::CargoEvent> rewardIn;mod::rewards::Api rewardApi;std::map<uint32_t,mod::rewards::News> rewardPending;
    uint64_t rewardReadAt=0,rewardSent=0,rewardApplied=0,rewardPorter=0,rewardSettled=0;bool rewardTried=false,rewardLinked=false;
    static std::string rewardLine(const mod::rewards::Facility& f){
        std::ostringstream o;o<<"facility "<<std::hex<<f.hash<<std::dec<<" points "<<f.points<<" level "<<f.level<<" (floor "<<f.floor<<", cap "<<f.cap<<")";return o.str();
    }
    // What holds a level below what the points have reached: the game's level cap for the facility (readHighest).
    static std::string rewardCap(const mod::rewards::Facility& f,int32_t points){
        std::ostringstream o;o<<"level cap ";if(f.highest==mod::rewards::Unknown)o<<"unknown";else o<<f.highest;
        o<<", points alone give level "<<mod::rewards::levelOf(f,points,mod::rewards::MaxLevel);return o.str();
    }
    std::string rewardCapNow(const mod::rewards::Facility& f,int32_t points) const {
        std::vector<mod::rewards::Facility> one{f};mod::rewards::readHighest(*sampler,sampler->base,one);return rewardCap(one[0],points);
    }
    void tickRewards(uint64_t now) {
        if(!core||!sampler||!config.shareRewards){rewardIn.clear();return;}
        if(!rewardTried){
            rewardTried=true;try{rewardApi=mod::rewards::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("REWARD add unavailable: ")+e.what()+"\n").c_str());}
            note((std::string("REWARD sharing on: add ")+(rewardApi.add?"armed":"off (read and log only)")+"\n").c_str());
        }
        // Another world (a save loaded): every total jumps; learn them again once it has settled.
        auto anchor=anchorNow();
        if(anchor.entity!=rewardPorter){rewardPorter=anchor.entity;rewardSync.forget();rewardPending.clear();rewardSettled=now+mod::activeTimers().rewardSettleMs;}
        bool linked=core->connected()&&partnerMode();
        if(linked!=rewardLinked){rewardSync.unlinked();rewardPending.clear();}
        rewardLinked=linked;
        for(auto& e:rewardIn){
            auto n=mod::rewards::decode(e);
            if(!n){note("REWARD refused: malformed news\n");continue;}
            if(!linked)continue;
            auto& p=rewardPending[n->hash];if(n->points>p.points)p=*n;     // the highest total heard counts
        }
        rewardIn.clear();
        if(!rewardPorter||now<rewardSettled||now-rewardReadAt<mod::activeTimers().rewardReadMs)return;
        rewardReadAt=now;
        auto facilities=mod::rewards::readFacilities(*sampler,sampler->base);if(facilities.empty())return;
        // First what rose here (so a delivery here is never mistaken for a top-up), then the partner's totals.
        for(auto& n:rewardSync.observe(facilities)){
            if(!linked)continue;
            core->queueCargo(mod::rewards::encode(n));++rewardSent;
            std::ostringstream o;o<<"REWARD facility "<<std::hex<<n.hash<<std::dec<<" rose here to "<<n.points<<" points (level "<<n.level<<") -> partner\n";note(o.str().c_str());
        }
        if(rewardPending.empty()||inEvent||!cache.available)return;       // a top-up waits for the porter to be in the world
        for(auto& [hash,n]:rewardPending){
            rewardSync.heard(n);
            const mod::rewards::Facility* local=nullptr;for(auto& f:facilities)if(f.hash==hash)local=&f;
            std::ostringstream o;o<<"REWARD partner's facility "<<std::hex<<hash<<std::dec<<" is at "<<n.points<<" points (level "<<n.level<<"): ";
            if(!local){o<<"unknown here\n";note(o.str().c_str());continue;}
            int32_t owed=mod::rewards::Sync::owed(*local,n);
            if(owed<=0){o<<"nothing to add (here "<<local->points<<", level "<<local->level<<")\n";note(o.str().c_str());continue;}
            if(!rewardApi.add){o<<owed<<" short here, not added (add unavailable)\n";note(o.str().c_str());continue;}
            bool ok=rewardApi.add(local->resource,owed);
            int32_t after[2]{local->points,local->level};sampler->read(local->record+8,after,8);
            if(ok)++rewardApplied;
            o<<owed<<(ok?" added here":" refused by the game")<<", "<<local->points<<" -> "<<after[0]<<" points, level "<<local->level<<" -> "<<after[1];
            if(after[1]<n.level)o<<" ("<<rewardCapNow(*local,after[0])<<")";     // behind the partner's level: say what the game holds it to
            o<<"\n";note(o.str().c_str());
        }
        rewardPending.clear();
    }
    // Shared roads (roads.h): opt-in share_roads. What this player delivers to a paver goes to the partner's paver
    // as delivered by others; a road built here is completed there.
    mod::roads::Sync roadSync;std::vector<ds::CargoEvent> roadIn;mod::roads::Api roadApi;uint64_t roadReadAt=0,roadSent=0,roadApplied=0,roadPorter=0,roadSettled=0;bool roadTried=false,roadLinked=false,roadTell=false;
    void tickRoads(uint64_t now) {
        if(!core||!sampler||!config.shareRoads){roadIn.clear();return;}
        if(!roadTried){roadTried=true;try{roadApi=mod::roads::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("ROAD unavailable: ")+e.what()+"\n").c_str());}}
        // Another world (a save loaded): the pavers' numbers jump; learn them again once it has settled.
        auto anchor=anchorNow();
        if(anchor.entity!=roadPorter){roadPorter=anchor.entity;roadSync.forget();roadSettled=now+mod::activeTimers().roadSettleMs;roadTell=true;}
        bool linked=core->connected()&&partnerMode();if(linked&&!roadLinked)roadTell=true;
        roadLinked=linked;
        if(!roadApi.give||!roadPorter||now<roadSettled||now-roadReadAt<mod::activeTimers().roadReadMs)return;
        roadReadAt=now;
        auto pavers=mod::roads::readPavers(*sampler,sampler->base);
        // On joining (and after a save was loaded) each side tells the other all its pavers hold: both worlds get
        // the roads of either.
        if(roadTell&&linked&&!pavers.empty()){
            roadTell=false;auto all=mod::roads::Sync::everything(pavers);
            for(auto& n:all){ds::CargoEvent e;e.type=mod::roads::WireType;e.item=n.item;e.ref=n.id;e.position={double(n.amount),0,0};core->queueCargo(e);++roadSent;}
            std::ostringstream o;o<<"ROAD this world's pavers -> partner ("<<all.size()<<" entries)\n";note(o.str().c_str());
        }
        // First what this game saw (so a delivery here is never mistaken for the partner's), then the partner's news.
        for(auto& n:roadSync.observe(pavers)){
            if(!core->connected()||!partnerMode())continue;
            ds::CargoEvent e;e.type=mod::roads::WireType;e.item=n.item;e.ref=n.id;e.position={double(n.amount),0,0};core->queueCargo(e);++roadSent;
            std::ostringstream o;if(n.item==mod::roads::Built)o<<"ROAD built at paver "<<n.id<<" here -> partner\n";else o<<"ROAD "<<n.amount<<" of material "<<n.item-mod::roads::Material<<" delivered to paver "<<n.id<<" here -> partner\n";
            note(o.str().c_str());
        }
        for(auto& e:roadIn){
            mod::roads::News n{uint32_t(e.ref),e.item,int32_t(e.position[0])};
            auto* p=mod::roads::Sync::wanted(pavers,n);if(!p)continue;
            std::ostringstream o;
            if(n.item==mod::roads::Built){roadSync.applied(n.id);roadApi.complete(p->address);o<<"ROAD partner's road at paver "<<n.id<<" is built: completed here\n";}
            else if(n.item>=mod::roads::Total){
                // Read again: an earlier entry of the same batch may have changed this paver.
                mod::roads::Paver fresh=*p;if(!sampler->read(p->address+0x210,fresh.own.data(),sizeof fresh.own)||!sampler->read(p->address+0x248,fresh.net.data(),sizeof fresh.net))continue;
                int32_t owed=mod::roads::Sync::owed(fresh,n);if(owed<=0)continue;
                mod::roads::Set s{};s[n.item-mod::roads::Total]=owed;roadSync.applied(n.id);roadApi.give(p->address,s);
                o<<"ROAD partner's paver "<<n.id<<" holds "<<n.amount<<" of material "<<n.item-mod::roads::Total<<": "<<owed<<" added here\n";
            }
            else{mod::roads::Set s{};s[n.item-mod::roads::Material]=n.amount;if(p->level<2)roadSync.applied(n.id);roadApi.give(p->address,s);
                o<<"ROAD partner delivered "<<n.amount<<" of material "<<n.item-mod::roads::Material<<" to paver "<<n.id<<": counted here\n";}
            ++roadApplied;note(o.str().c_str());
        }
        roadIn.clear();
    }
    // Shared voidouts (voidout.h), with share_enemies: a crater left in one world is added to the other.
    mod::voidout::Sync voidSync;std::vector<ds::CargoEvent> voidIn;std::function<uint32_t(const mod::voidout::Crater&)> voidAdd;
    uint64_t voidReadAt=0,voidPorter=0;bool voidTried=false;
    void tickVoidouts(uint64_t now){
        if(!core||!sampler||!config.shareEnemies){voidIn.clear();return;}
        if(!voidTried){voidTried=true;try{voidAdd=mod::voidout::nativeAdd(*sampler,[this](const std::string& row){note(row.c_str());});}catch(const std::exception& e){note((std::string("VOIDOUT unavailable: ")+e.what()+"\n").c_str());}}
        if(!voidAdd||(voidIn.empty()&&now-voidReadAt<mod::activeTimers().voidReadMs))return;
        voidReadAt=now;
        auto anchor=anchorNow();if(anchor.entity!=voidPorter){voidPorter=anchor.entity;voidSync.forget();}
        auto table=mod::voidout::read(*sampler,sampler->base);
        for(auto& k:voidSync.observe(table)){
            if(!core->connected()||!partnerMode())continue;
            core->queueCargo(mod::voidout::encode(k));
            std::ostringstream o;o<<"VOIDOUT a crater appeared here (radius "<<k.radius<<" m) -> partner\n";note(o.str().c_str());
        }
        for(auto& e:voidIn){
            auto k=mod::voidout::decode(e);if(!k)continue;
            if(!mod::voidout::Sync::wanted(table,*k)){note("VOIDOUT the partner's crater is here already\n");continue;}
            if(auto id=voidAdd(*k)){voidSync.applied(id);std::ostringstream o;o<<"VOIDOUT the partner's crater added here (radius "<<k->radius<<" m)\n";note(o.str().c_str());}
            else note("VOIDOUT the partner's crater was refused (no crater resource yet)\n");
        }
        voidIn.clear();
    }
    // Shared BTs (bts.h), with share_enemies: gazers destroyed, a catcher fight started, its area cleared.
    mod::bts::GazerSync gazerSync;mod::bts::FightSync fightSync;bool btQuietTold=false;mod::bts::HealthSync healthSync;std::function<void(const mod::bts::Catcher&,float)> btHurt;std::vector<ds::CargoEvent> btIn;
    std::function<void(uint64_t)> btDestroy;std::function<void(uint8_t)> btCatcher;uint64_t btReadAt=0,btSent=0,btApplied=0,btPorter=0,btSettled=0;bool btTried=false,btLinked=false,btTell=false;
    void tickBts(uint64_t now) {
        if(!core||!sampler||!config.shareEnemies){btIn.clear();return;}
        if(!btTried){btTried=true;try{btDestroy=mod::bts::nativeDestroy(*sampler);btHurt=mod::bts::nativeHurt(*sampler);btCatcher=mod::bts::nativeCatcher(*sampler);}catch(const std::exception& e){note((std::string("BT unavailable: ")+e.what()+"\n").c_str());}}
        if(!btDestroy||!btCatcher||(btIn.empty()&&now-btReadAt<500))return;
        btReadAt=now;
        auto anchor=anchorNow();std::array<double,3> at{};bool here=anchor.entity&&anchor.pose.available;
        if(here){auto p=mod::puppet::transform(anchor.pose).position;at={double(p[0]),double(p[1]),double(p[2])};}
        auto gazers=mod::bts::readGazers(*sampler,sampler->base);auto fights=mod::bts::readFights(*sampler,sampler->base);
        bool send=core->connected()&&partnerMode();
        bool visiting=fightVisiting();   // the catcher fight here is a visited one (fights.h): not this world's to share
        // One health bar for the two games' catchers: first what this game's lost since the last look goes out, then
        // what the partner's lost is taken off here.
        auto catchers=fights.active>0?mod::bts::readCatchers(*sampler,sampler->base):std::vector<mod::bts::Catcher>{};
        for(auto& h:healthSync.observe(catchers)){
            if(!send||visiting)continue;
            ds::CargoEvent e;e.type=mod::bts::WireType;e.item=mod::bts::CatcherHurt;e.ref=h.ordinal;e.position={double(h.percent),0,0};core->queueCargo(e);++btSent;
            std::ostringstream o;o<<"BT catcher "<<h.ordinal<<" lost "<<h.percent<<" % here -> partner\n";note(o.str().c_str());
        }
        for(auto& e:btIn){
            if(visiting&&e.item!=mod::bts::GazerDead)continue;
            if(e.item==mod::bts::CatcherHurt){
                mod::bts::HealthSync::Hurt h{uint32_t(e.ref),float(e.position[0])};
                if(auto next=healthSync.applied(catchers,h)){btHurt(catchers[h.ordinal],*next);catchers[h.ordinal].percent=*next;++btApplied;
                    std::ostringstream o;o<<"BT partner took "<<h.percent<<" % off catcher "<<h.ordinal<<": now "<<*next<<" % here\n";note(o.str().c_str());}
                continue;
            }
            if(e.item==mod::bts::GazerDead){
                if(auto* g=mod::bts::GazerSync::wanted(gazers,e.ref)){gazerSync.applied(e.ref);btDestroy(g->address);++btApplied;std::ostringstream o;o<<"BT partner destroyed a gazer: gone here too (lod "<<g->lod<<")\n";note(o.str().c_str());}
                continue;
            }
            double d=1e9;if(here)d=std::sqrt((at[0]-e.position[0])*(at[0]-e.position[0])+(at[1]-e.position[1])*(at[1]-e.position[1]));
            if(!mod::bts::FightSync::wanted(fights,e.item,d))continue;
            // Not into a new fight while this porter is down or just lost one here (bts.h FightSync::resting).
            if(e.item==mod::bts::FightOn&&(vitalsSeen.dead||fightSync.resting(now))){
                if(!btQuietTold){btQuietTold=true;note("BT partner's fight not started here: this porter is down or just lost a fight\n");}continue;}
            btCatcher(e.item==mod::bts::FightOn?0:1);++btApplied;
            note(e.item==mod::bts::FightOn?"BT partner is in a catcher fight: it starts here too\n":"BT partner's catcher fight is over, area cleared: ended here too\n");
        }
        if(!btIn.empty()){btIn.clear();return;}                          // look again next time, after the game acted
        // On joining (and after a load, once it has settled): the gazers destroyed in this world go to the partner.
        if(anchor.entity!=btPorter){btPorter=anchor.entity;btSettled=now+mod::activeTimers().btSettleMs;btTell=true;}
        if(send&&!btLinked)btTell=true;
        btLinked=send;
        if(btTell&&send&&btPorter&&now>=btSettled){
            btTell=false;auto all=mod::bts::GazerSync::everything(gazers);
            for(auto k:all){ds::CargoEvent e;e.type=mod::bts::WireType;e.item=mod::bts::GazerDead;e.ref=k;core->queueCargo(e);++btSent;}
            if(!all.empty()){std::ostringstream o;o<<"BT "<<all.size()<<" gazers are destroyed in this world -> partner\n";note(o.str().c_str());}
        }
        for(auto k:gazerSync.observe(gazers)){
            if(!send)continue;
            ds::CargoEvent e;e.type=mod::bts::WireType;e.item=mod::bts::GazerDead;e.ref=k;core->queueCargo(e);++btSent;note("BT a gazer was destroyed here -> partner\n");
        }
        if(!fightSync.resting(now))btQuietTold=false;
        for(auto w:fightSync.observe(fights,now)){
            if(!send||!here||visiting)continue;
            ds::CargoEvent e;e.type=mod::bts::WireType;e.item=w;e.position=at;core->queueCargo(e);++btSent;
            note(w==mod::bts::FightOn?"BT a catcher fight runs here -> partner\n":"BT a catcher fight ended here with the area cleared -> partner\n");
        }
    }
    // Fights with visitors (fights.h): config host_fights, join_fights, over the broadcast client's fight channel. Five
    // looks a second at this game's catcher fight (gazers only while owning or visiting one).
    std::unique_ptr<mod::fights::Fights> fights;uint64_t fightsReadAt=0;bool fightsTold=false;
#ifdef MOD_FAKE_NETWORK
    mod::fights::Sandbox fakeBts;   // the fake world's catcher manager, gazers and porter (mod_test_bts_*)
#endif
    // While this game visits a fight (or still runs the copy it showed), its catcher fight is not its own: none of it
    // goes to the partner, and the partner's fight news is not applied to it (tickBts).
    bool fightVisiting() const {return fights&&(fights->role()==mod::fights::Role::Visitor||fights->shown());}
    void tickFights(uint64_t now){
        if(storyBoss&&storyBoss->role()!=mod::storyboss::Role::None)return;   // story boss owns the fight channel right now
#ifndef MOD_MUTANT_FIGHT_SETTINGS
        if(!crowd||!sampler||!(config.hostFights||config.joinFights))return;
#else
        if(!crowd||!sampler)return;
#endif
        if(!fights){
            mod::fights::Api api;
#ifdef MOD_FAKE_NETWORK
            api=fakeBts.api();
#else
            try{api.command=mod::bts::nativeCatcher(*sampler);api.hurt=mod::bts::nativeHurt(*sampler);api.destroy=mod::bts::nativeDestroy(*sampler);}
            catch(const std::exception& e){if(!fightsTold){fightsTold=true;note((std::string("FIGHT unavailable: ")+e.what()+"\n").c_str());}return;}
            // A shown copy sent back: the catcher command 1, and the cleared sphere it adds taken out again by the
            // keep-clear window of catcherat_end 101 (tickSpawners), so the visitor's world keeps no cleared area.
            api.sendBack=[this,command=api.command]{
                auto before=mod::spawners::clearedSpheres(*sampler,sampler->base);
                command(1);spawnMade.keep.arm(std::move(before),spawnLook(),mod::nowMs());
                note(("SPAWN the fight shown for a visit is sent back (catcher command 1); new cleared spheres are taken out for "+std::to_string(mod::spawners::KeepClearMs/1000)+" s\n").c_str());};
#endif
            mod::fights::Settings s;s.host=config.hostFights;s.join=config.joinFights;s.handoff=config.fightHandoff;
#ifdef MOD_MUTANT_FIGHT_SETTINGS
            s.host=s.join=true;
#endif
            fights=std::make_unique<mod::fights::Fights>(s,std::move(api),[this](const std::string& row){note(row.c_str());});
            note((std::string("FIGHT ready:")+(s.host?" hosts fights":"")+(s.join?" joins fights":"")+"\n").c_str());}
        if(now<fightsReadAt+200)return;
        fightsReadAt=now;
        std::array<double,3> at{cache.local.position[0],cache.local.position[1],cache.local.position[2]};bool available=cache.available&&!cache.gated;
#ifdef MOD_FAKE_NETWORK
        auto l=fakeBts.local(at,available);l.area=gameArea;
#else
        mod::fights::Local l;l.fights=mod::bts::readFights(*sampler,sampler->base);l.at=at;l.area=gameArea;l.available=available;l.dead=vitalsSeen.dead;l.caught=vitalsSeen.caught;
        {auto u=mod::ui::read(*sampler,sampler->base,cache.available);l.boss=(u.flagsKnown&&(u.flags&(uint64_t(1)<<15)))||replayRunning;}   // BossBattle (ui.h), or a boss replay (fact 12)
        if(l.fights.active>0)l.catchers=mod::bts::readCatchers(*sampler,sampler->base);
        if(fights->role()!=mod::fights::Role::None)l.gazers=mod::bts::readGazers(*sampler,sampler->base);
#endif
#ifndef MOD_MUTANT_ARENA_TRAP_OFFERED
        if(arenaAnyFight())l.boss=true;   // a titan or whale trap's fight: never offered, never a visit (jobrunner.h)
#endif
        fights->tick(l,crowd->client(),now);
    }
    // Story bosses fought together (storyboss.h): config `group_bosses`, over the broadcast client's fight channel
    // (FightInfo::kind 110..114). Nearest player owns boss health, participants send cumulative damage events, owner
    // mirrors health back with rate and threshold; unsupported boss types are refused safely and logged.
    std::unique_ptr<mod::storyboss::StoryBoss> storyBoss;uint64_t storyBossReadAt=0;bool storyBossTold=false,storyBossUnitsDumped=false;
    std::vector<std::u16string> storyBossLines;
#ifdef MOD_FAKE_NETWORK
    mod::storyboss::Sandbox fakeBoss;
#endif
    void tickStoryBoss(uint64_t now){
        if(fights&&fights->role()!=mod::fights::Role::None)return;   // ordinary catcher fight owns the fight channel right now
#ifndef MOD_MUTANT_STORYBOSS_SETTINGS
        if(!crowd||!sampler||!config.groupBosses)return;
#else
        if(!crowd||!sampler)return;
#endif
        if(!storyBoss){
            mod::storyboss::Api api;
#ifdef MOD_FAKE_NETWORK
            api=fakeBoss.api([]{return mod::nowMs();});
#else
            try{
                api.hurt=mod::storyboss::nativeHurt(*sampler);
            }catch(const std::exception& e){if(!storyBossTold){storyBossTold=true;note((std::string("STORYBOSS unavailable: ")+e.what()+"\n").c_str());}return;}
#endif
            mod::storyboss::Settings settings;settings.replays=config.groupBossReplays;
            settings.higgs=config.groupBossHiggs;settings.cliff=config.groupBossCliff;
            storyBoss=std::make_unique<mod::storyboss::StoryBoss>(settings,std::move(api),[this](const std::string& row){note(row.c_str());});
            note(settings.replays?"STORYBOSS ready (group_bosses on; kinds 110..114; Boss Battle replays shared as story bosses)\n":"STORYBOSS ready (group_bosses on; kinds 110..114)\n");
        }
        if(now<storyBossReadAt+100)return;
        storyBossReadAt=now;
        std::array<double,3> at{cache.local.position[0],cache.local.position[1],cache.local.position[2]};
        bool available=cache.available&&!cache.gated;
#ifdef MOD_FAKE_NETWORK
        auto l=fakeBoss.local(at,available);l.area=gameArea;
#else
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        bool isRep=replayRunning||(replayFact()==1);
        mod::storyboss::Settings humans;humans.higgs=config.groupBossHiggs;humans.cliff=config.groupBossCliff;
        humans.higgsUnitRva=config.groupBossHiggsUnitRva;humans.cliffUnitRva=config.groupBossCliffUnitRva;
        auto l=mod::storyboss::readLocal(*sampler,sampler->base,at,gameArea,available,vitalsSeen.dead,isRep,u.flags,u.flagsKnown,config.groupBossReplays,humans);
#endif
        const auto refusedBefore=storyBoss->counters().refusedUnknown;
        storyBoss->tick(l,crowd->client(),now);
#ifndef MOD_FAKE_NETWORK
        // The actor units once per refused BossBattle, when it is refused (not while a fight is still starting).
        if(storyBoss->counters().refusedUnknown!=refusedBefore&&!storyBossUnitsDumped){
            storyBossUnitsDumped=true;
            auto units=mod::storyboss::actorUnitsSummary(*sampler,sampler->base);
            if(!units.empty())note(("STORYBOSS actor units during refused BossBattle (vtable:actors):"+units+"\n").c_str());
        }else if(!l.inBoss)storyBossUnitsDumped=false;
#endif
        for(auto& line:storyBoss->takeNotices()){
            storyBossLines.push_back(wide(line));
            if(storyBossLines.size()>8)storyBossLines.erase(storyBossLines.begin());
        }
    }
    // Shared MULEs (enemies.h): opt-in share_enemies. Each look sends the MULEs this player's game saw go down and
    // puts down the ones the partner reports, with the game's own defeat function.
    mod::enemies::Sync enemySync;std::vector<ds::CargoEvent> enemyIn;std::function<void(uint64_t,uint8_t)> enemyDefeat;
    mod::enemies::CampSync campSync;std::function<void(const std::array<uint8_t,16>&)> campAlert;
    uint64_t enemyReadAt=0,enemySent=0,enemyApplied=0,enemyPorter=0,enemySettled=0;bool enemyTried=false,enemyTimed=false,enemyLinked=false,enemyTell=false;std::map<uint64_t,uint64_t> enemyRetry;
    void tickEnemies(uint64_t now) {
        if(!core||!sampler||!config.shareEnemies){enemyIn.clear();return;}
        if(!enemyTried){try{campAlert=mod::enemies::nativeAlert(*sampler);}catch(const std::exception&){}}
        if(!enemyTried){enemyTried=true;try{enemyDefeat=mod::enemies::nativeDefeat(*sampler);}catch(const std::exception& e){note((std::string("ENEMY unavailable: ")+e.what()+"\n").c_str());}}
        if(!enemyDefeat||(enemyIn.empty()&&now-enemyReadAt<500))return;
        enemyReadAt=now;
        auto t0=mod::nowUs();auto mules=mod::enemies::readMules(*sampler,sampler->base);
        if(!enemyTimed&&!mules.empty()){enemyTimed=true;std::ostringstream o;o<<"ENEMY "<<mules.size()<<" MULEs read in "<<(mod::nowUs()-t0)/1000.<<" ms\n";note(o.str().c_str());}
        if(mules.empty())return;
        auto camps=campAlert?mod::enemies::readCamps(*sampler,sampler->base):std::vector<mod::enemies::Camp>{};
        for(auto& e:enemyIn){
            if(e.item==mod::enemies::CampAlert){
                if(auto* c=campSync.wanted(camps,e.ref)){campSync.applied(e.ref);campAlert(c->uuid);++enemyApplied;note("ENEMY partner's camp alarm: this game's camp is put on alert\n");}
                continue;
            }
            mod::enemies::Down d{e.ref,uint8_t(e.item)};
            if(auto* m=enemySync.wanted(mules,d)){
                enemySync.applied(d.key);enemyDefeat(m->address,d.kind);++enemyApplied;
                if(d.kind!=mod::enemies::Fainted&&d.kind!=mod::enemies::Dead)enemyRetry[d.key]=now;   // see below
                std::ostringstream o;o<<"ENEMY partner put a MULE down: id "<<std::hex<<m->id<<std::dec<<" kind "<<int(d.kind)<<" lod "<<m->lod<<"\n";note(o.str().c_str());
            }
        }
        if(!enemyIn.empty()){enemyIn.clear();mules=mod::enemies::readMules(*sampler,sampler->base);}
        // The game does not always take a knock-out or a sleep from outside (live: an alerted MULE ignored "asleep");
        // a MULE the partner reported down that still stands a second later is made to faint, which the game takes.
        for(auto it=enemyRetry.begin();it!=enemyRetry.end();){
            if(now-it->second<1000){++it;continue;}
            for(auto& m:mules)if(mod::enemies::key(m.uuid)==it->first&&mod::enemies::condition(m.state,m.flags)==mod::enemies::Up&&m.state!=5){
                enemyDefeat(m.address,mod::enemies::Fainted);note("ENEMY the partner's MULE still stood here: made to faint instead\n");}
            it=enemyRetry.erase(it);
        }
        // On joining (and after a load, once it has settled): the MULEs that are down here go to the partner.
        { auto anchor=anchorNow();bool linked=core->connected()&&partnerMode();
          if(anchor.entity!=enemyPorter){enemyPorter=anchor.entity;enemySettled=now+mod::activeTimers().enemySettleMs;enemyTell=true;}
          if(linked&&!enemyLinked)enemyTell=true;
          enemyLinked=linked;
          if(enemyTell&&linked&&enemyPorter&&now>=enemySettled){
              enemyTell=false;auto all=mod::enemies::Sync::everything(mules);
              for(auto& d:all){ds::CargoEvent e;e.type=mod::enemies::WireType;e.item=d.kind;e.ref=d.key;core->queueCargo(e);++enemySent;}
              if(!all.empty()){std::ostringstream o;o<<"ENEMY "<<all.size()<<" MULEs are down in this world -> partner\n";note(o.str().c_str());}
          } }
        for(auto k:campSync.observe(camps)){
            if(!core->connected()||!partnerMode())continue;
            ds::CargoEvent e;e.type=mod::enemies::WireType;e.item=mod::enemies::CampAlert;e.ref=k;core->queueCargo(e);++enemySent;
            note("ENEMY a camp went on alert here -> partner\n");
        }
        for(auto& d:enemySync.observe(mules)){
            if(!core->connected()||!partnerMode())continue;
            ds::CargoEvent e;e.type=mod::enemies::WireType;e.item=d.kind;e.ref=d.key;core->queueCargo(e);++enemySent;
            std::ostringstream o;o<<"ENEMY a MULE went down here: kind "<<int(d.kind)<<" -> partner\n";note(o.str().c_str());
        }
    }
    // --- Roads paved together in group play (roadshare.h): every 10 s, what the server told the game the others put into
    // its pavers, less what the game took and what the mod gave before, given into the pavers still without their road.
    mod::roadshare::Ledger roadLedger;bool roadLedgerRead=false;uint64_t groupRoadAt=0;size_t roadAskedNoted=size_t(-1);
    std::filesystem::path roadLedgerPath() const {
        uint64_t h=1469598103934665603ull;for(unsigned char c:config.onlineServer){h^=c;h*=1099511628211ull;}
        std::ostringstream n;n<<"roads-given-"<<std::hex<<h<<".txt";return modFolder.empty()?std::filesystem::path():modFolder/n.str();}
    void tickGroupRoads(uint64_t now){
        if(!config.groupRoads||!sampler||now<groupRoadAt+mod::activeTimers().groupRoadsStepMs)return;
        groupRoadAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!roadTried){roadTried=true;try{roadApi=mod::roads::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("ROAD unavailable: ")+e.what()+"\n").c_str());}}
        if(!roadApi.give||!roadApi.missing)return;
        if(!roadLedgerRead){roadLedgerRead=true;auto p=roadLedgerPath();if(!p.empty()){std::ifstream f(p);std::stringstream b;b<<f.rdbuf();roadLedger=mod::roadshare::Ledger::load(b.str());}}
        auto asked=mod::roadshare::readAsked(*sampler,sampler->base);
        if(asked.size()!=roadAskedNoted){roadAskedNoted=asked.size();note(("ROADSRV the game holds "+std::to_string(asked.size())+" totals from the server\n").c_str());}
        if(asked.empty())return;
        auto gives=mod::roadshare::plan(asked,mod::roads::readPavers(*sampler,sampler->base),roadApi.missing,roadLedger);
        for(auto& g:gives){
            roadApi.give(g.paver,g.set);
            std::ostringstream o;o<<"ROADSRV gave paver "<<g.id<<" the others' materials:";for(auto n:g.set)o<<" "<<n;o<<"\n";note(o.str().c_str());}
        if(!gives.empty()){auto p=roadLedgerPath();if(!p.empty()){std::ofstream f(p,std::ios::trunc);f<<roadLedger.dump();}}
    }
    // --- Materials and repairs on shared structures in group play (groupsupply.h): with group_materials, every 2 s,
    // through the world events (groupCourier, kind supply). The answers are taken at every look (a load does not lose
    // the first full one); the game is read and changed only while it runs outside an event.
    mod::groupsupply::Supply supply;mod::groupsupply::Ledger supplyLedger;mod::groupsupply::Counters supplyCount;
    std::optional<mod::groupsupply::Api> supplyApi;bool supplyTried=false,supplyLedgerRead=false;uint64_t supplyAt=0,supplyPorter=0,supplySettled=0;
    std::vector<mod::groupevents::Answer> supplyReads;std::vector<std::u16string> supplyLines;
    mod::groupsupply::Sandbox fakeSupply;   // the fake world's structures (mod_test_supply_*)
    std::filesystem::path supplyLedgerPath() const {
        uint64_t h=1469598103934665603ull;for(unsigned char c:config.onlineServer){h^=c;h*=1099511628211ull;}
        std::ostringstream n;n<<"repairs-applied-"<<std::hex<<h<<".txt";return modFolder.empty()?std::filesystem::path():modFolder/n.str();}
    void tickGroupMaterials(uint64_t now){
        if(!config.groupMaterials||config.strandToken.empty()||!sampler)return;
        auto* courier=groupCourier();if(!courier)return;
        mod::groupsupply::take(supply,std::exchange(supplyReads,{}),supplyCount);
        if(now<supplyAt)return;
        supplyAt=now+mod::activeTimers().groupMaterialsStepMs;
        if(!cache.available||cache.gated||inEvent)return;
#ifdef MOD_FAKE_NETWORK
        if(!supplyApi){supplyApi=fakeSupply.api();note("SUPPLY on: materials and repairs put into structures are shared through the server\n");}
        auto all=fakeSupply.read();constexpr uint64_t settle=1000;
#else
        if(!supplyTried){supplyTried=true;try{supplyApi=mod::groupsupply::nativeApi(*sampler);note("SUPPLY on: materials and repairs put into structures are shared through the server\n");}
            catch(const std::exception& e){note((std::string("SUPPLY unavailable: ")+e.what()+"\n").c_str());}}
        if(!supplyApi)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
        auto all=mod::groupsupply::read(*sampler,sampler->base,imageSize);const uint64_t settle=mod::activeTimers().groupMaterialsSettleMs;
#endif
        // After a load the save's numbers arrive over the first looks: nothing is said until the porter has settled.
        auto anchor=anchorNow();if(anchor.entity!=supplyPorter){supplyPorter=anchor.entity;supplySettled=now+settle;}
        supply.ready(supplyPorter&&now>=supplySettled);
        if(!supplyLedgerRead){supplyLedgerRead=true;auto p=supplyLedgerPath();if(!p.empty()){std::ifstream f(p);std::stringstream b;b<<f.rdbuf();supplyLedger=mod::groupsupply::Ledger::load(b.str());}}
        auto st=mod::groupsupply::step(supply,supplyLedger,all,*supplyApi,supplyCount);
        for(auto& n:st.notes)note(n.c_str());
        for(auto& l:st.lines){supplyLines.push_back(l);if(supplyLines.size()>8)supplyLines.erase(supplyLines.begin());}
        if(st.ledgerChanged){auto p=supplyLedgerPath();if(!p.empty()){std::ofstream f(p,std::ios::trunc);f<<supplyLedger.dump();}}
        if(!st.say.empty())courier->send(std::move(st.say));
    }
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
    void tickGroupWear(uint64_t now){
        if(!config.groupWear||config.strandToken.empty()||!sampler)return;
        auto* courier=groupCourier();if(!courier)return;
        wear.take(std::exchange(wearReads,{}),now,wearCount);
        if(now<wearAt)return;
        wearAt=now+mod::activeTimers().groupWearStepMs;
        if(!cache.available||cache.gated||inEvent)return;
        auto anchor=anchorNow();
#ifdef MOD_FAKE_NETWORK
        if(!wearApi){wearApi=mod::groupwear::sandboxApi(fakeSupply);note("WEAR on: the durability of shared structures is kept in step through the server\n");}
        auto all=fakeSupply.read();constexpr uint64_t settle=1000;const std::array<double,3> at{0,0,0};const std::array<double,3>* porter=&at;
#else
        if(!wearTried){wearTried=true;
            try{auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
                wearApi=mod::groupwear::nativeApi(*sampler,[writable,poke](uint64_t a,const void* from,size_t n){if(!writable(a,n))return false;poke(a,from,n);return true;});
                note("WEAR on: the durability of shared structures is kept in step through the server\n");}
            catch(const std::exception& e){note((std::string("WEAR unavailable: ")+e.what()+"\n").c_str());}}
        if(!wearApi)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
        auto all=mod::groupsupply::read(*sampler,sampler->base,imageSize);const uint64_t settle=mod::activeTimers().groupWearSettleMs;
        const std::array<double,3> at=anchor.pose.position;const std::array<double,3>* porter=anchor.entity&&anchor.pose.available?&at:nullptr;
#endif
        // After a load the save's numbers arrive over the first looks: nothing is said or set until the porter has settled.
        if(anchor.entity!=wearPorter){wearPorter=anchor.entity;wearSettled=now+settle;}
        auto st=wear.step(all,porter,wearPorter&&now>=wearSettled,*wearApi,now,wearCount);
        for(auto& n:st.notes)note(n.c_str());
        if(!st.say.empty())courier->send(std::move(st.say));
    }
    // --- Footpaths walked together in group play (groupfootpaths.h): the server read on a thread of its own; when other
    // players walked new paths, the road manager's own ask-again byte is set while it is idle (at most once a minute), so
    // the game asks for the walks near its porter now instead of at its next arrival somewhere.
    std::unique_ptr<mod::groupfootpaths::Poller> footpathPoller;mod::groupfootpaths::Refresh footpathRefresh;
    bool footpathCodeChecked=false,footpathCodeGood=false;uint64_t footpathAt=0,footpathAsked=0;std::string footpathRefusal;
    void tickGroupFootpaths(uint64_t now){
        if(!config.groupFootpaths||config.strandToken.empty()||!sampler)return;
        if(!footpathPoller){
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+"/coop/footpaths",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            footpathPoller=std::make_unique<mod::groupfootpaths::Poller>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::groupfootpaths::Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            note("FOOTPATH on: other players' walked paths are asked for as soon as the server has new ones\n");}
        for(auto& a:footpathPoller->reads())footpathRefresh.heard(a);
        if(now<footpathAt+mod::activeTimers().groupFootpathsStepMs)return;
        footpathAt=now;
        if(!cache.available||cache.gated||inEvent||!footpathRefresh.pending())return;
        const mod::groupfootpaths::Read read=[this](uint64_t a,uint8_t* o,size_t n){return sampler->read(a,o,n);};
        if(!footpathCodeChecked){footpathCodeChecked=true;const auto why=mod::groupfootpaths::checkCode(sampler->base,read);footpathCodeGood=why.empty();
            if(!footpathCodeGood)note(("FOOTPATH unavailable: "+why+"\n").c_str());}
        if(!footpathCodeGood)return;
        std::string why;auto manager=mod::groupfootpaths::readManager(sampler->base,read,why);
        if(!footpathRefresh.due(now,manager&&manager->state==0))return;
        auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
        why=mod::groupfootpaths::askAgain(sampler->base,read,[&](uint64_t at,uint8_t v){if(!writable(at,1))return false;poke(at,&v,1);return true;});
        if(why.empty()||why=="the game asks already"){footpathRefresh.done(now);++footpathAsked;
            note(("FOOTPATH the server has new walks of others: the game asks for the walks near its porter ("+std::to_string(footpathAsked)+")\n").c_str());}
        else if(why!=footpathRefusal){footpathRefusal=why;note(("FOOTPATH not asked: "+why+"\n").c_str());}
    }
    // --- MULEs down and camps alarmed in group play (groupevents.h): with group_enemies, the same detection as the
    // partner's (enemies.h Sync, CampSync), told to `…/coop/events` and read from it; the others' applied with the
    // game's own defeat and alert. After a load, once it has settled, every MULE down here is told once.
    // Structure levels (group play): a rise in this game is said under the hash of the structure's online id; another
    // player's rise raises the same structure here with the game's own routine (roads.h raise). A structure first seen
    // at some level is not said (it may come from the server so); what was raised for another player is not said back.
    std::map<int64_t,uint32_t> levelSeen,levelApplied;bool levelPrimed=false;uint64_t levelAt=0;   // levelTried, levelApi: the partner's (shared)
    void levelsStep(const std::vector<mod::groupevents::Answer>& reads,uint64_t now,std::vector<mod::groupevents::Event>& out){
        bool any=false;for(auto& a:reads)for(auto& e:a.events)if(e.kind=="level")any=true;
        if(!any&&now<levelAt+mod::activeTimers().levelsStepMs)return;
        levelAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!levelTried){levelTried=true;try{levelApi=mod::roads::nativeLevels(*sampler);}catch(const std::exception& e){note((std::string("LEVEL unavailable: ")+e.what()+"\n").c_str());}}
        if(!levelApi.raise)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
        auto all=mod::own_strand::readStructures(*sampler,sampler->base,imageSize);
        std::map<int64_t,const mod::own_strand::Structure*> byKey;for(auto& s:all)if(!s.online.empty()){
            if(config.groupZiplines&&s.record.type>=mod::ziplines::FirstType&&s.record.type<=mod::ziplines::LastType)continue;
            byKey[mod::groupevents::levelKey(s.online)]=&s;}
        for(auto& a:reads)for(auto& e:a.events){
            if(e.kind!="level")continue;
            auto f=byKey.find(e.key);if(f==byKey.end()||int64_t(f->second->record.level)>=e.value)continue;
            auto done=levelApi.raise(f->second->record.object,uint32_t(e.value));levelApplied[e.key]=uint32_t(e.value);levelSeen[e.key]=uint32_t(e.value);
            note(("LEVEL another player raised "+f->second->online+" to level "+std::to_string(e.value)+": "+done+"\n").c_str());}
        for(auto& [k,s]:byKey){
            const uint32_t lv=s->record.level;auto it=levelSeen.find(k);
            if(it==levelSeen.end()){levelSeen[k]=lv;continue;}
            if(lv>it->second){it->second=lv;
#ifndef MUTANT_LEVEL_ECHO
                if(levelApplied.count(k)&&levelApplied[k]>=lv)continue;
#endif
                if(levelPrimed){out.push_back({"level",k,int64_t(lv)});note(("LEVEL "+s->online+" rose to level "+std::to_string(lv)+" here -> server\n").c_str());}}}
        levelPrimed=true;
    }
    std::unique_ptr<mod::groupevents::Courier> enemyCourier;uint64_t groupEnemyAt=0,groupEnemyPorter=0,groupEnemySettled=0;bool groupEnemyTell=false;
    // Timefall shared in group play (groupweather.h): where this porter's own map says rain, it is said for his cell;
    // where others said rain, the game's own rain influence is placed here (never clear; never during an event).
    mod::groupweather::Rain groupRain;std::optional<mod::weather::Api> rainApi;bool rainTried=false;uint64_t rainCheckAt=0,rainNotedAt=0;unsigned rainSaid=0,rainPlaced=0;
    void rainStep(const std::vector<mod::groupevents::Answer>& reads,uint64_t now,std::vector<mod::groupevents::Event>& out){
        for(auto& a:reads)for(auto& e:a.events)if(e.kind=="rain")groupRain.heard(e.key,e.value,now);
        if(now<rainCheckAt)return;rainCheckAt=now+mod::activeTimers().rainCheckStepMs;
        if(!cache.available||cache.gated||inEvent||!environmentReader)return;
        auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        const auto here=mod::puppet::transform(anchor.pose).position;
        auto o=environmentReader->read(here);std::optional<float> c;if(o.weatherAvailable&&std::isfinite(o.rainFromMap))c=o.rainFromMap;
        if(auto s=groupRain.report(now,here,c)){out.push_back({"rain",s->first,s->second});++rainSaid;}
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!rainTried){rainTried=true;try{rainApi=mod::weather::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("RAIN unavailable: ")+e.what()+"\n").c_str());}}
        if(rainApi)for(auto& p:groupRain.apply(now,here))if(rainApi->influence(mod::weather::Mode::Rain,p.at,mod::groupweather::Radius,mod::groupweather::Lifetime,1+unsigned(p.slot)))++rainPlaced;
#endif
        if(now>=rainNotedAt+30000&&(rainSaid||rainPlaced)){rainNotedAt=now;std::ostringstream x;
            x<<"RAIN said for this porter's ground "<<rainSaid<<" times, others' rain placed here "<<rainPlaced<<" times; the map here "<<(c?std::to_string(*c):std::string("unread"))<<"\n";note(x.str().c_str());}
    }
    // Lab (research for boss replays played together): `replay ID` asks the game's mission start for that mission
    // (0x33b80a0(S = *(image+0x7c0aff8), id, 0, ranking 0); the 17 boss-replay ids, 0x33cb020), and the state is logged
    // when it changes: fact 12 "a boss replay runs" (0x33acd40(S, 12)), the game-state bits 13 GameOver, 15 BossBattle,
    // 16 AfterBeatBoss (*(image+0x7bf6e88)+8), and the private room (the game-flow manager's +0x58 bit 25).
    bool replayWatch=false;uint64_t replayCheckAt=0;int replayNoted=-1;int replayUsable=-1;bool replayRunning=false;
    bool replayCallsUsable(){
#ifdef _WIN32
        static const uint8_t start[19]={0x40,0x53,0x56,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x48,0x45,0x0f,0xb6,0xf8,0x45,0x0f,0xb6,0xf1};
        static const uint8_t fact[12]={0x48,0x83,0xec,0x28,0x0f,0xb6,0xc2,0xff,0xc8,0x83,0xf8,0x0c};
        uint8_t a[19]{},b[12]{};
        return sampler&&sampler->read(sampler->base+0x33b80a0,a,19)&&!std::memcmp(a,start,19)&&sampler->read(sampler->base+0x33acd40,b,12)&&!std::memcmp(b,fact,12);
#else
        return false;
#endif
    }
    // Fact 12 now (game thread): 1 a boss replay runs, 0 not, -1 unknown.
    int replayFact(){
#ifdef _WIN32
        if(!sampler)return -1;
        if(replayUsable<0)replayUsable=replayCallsUsable()?1:0;
        uint64_t s=0;if(!replayUsable||!sampler->read(sampler->base+0x7c0aff8,&s,8)||!s)return -1;
        return reinterpret_cast<bool(*)(uint64_t,uint8_t)>(sampler->base+0x33acd40)(s,12)?1:0;
#else
        return -1;
#endif
    }
    // The game-flow manager GF = *(image+0x7c0d6c0): +0x58 bit 25 while the porter is in his private room; +0x80 the
    // room's blackboard code and +0x8c its flag, which the room's script reads (GetPrivateRoomBlackBoardFromCpp 0x33c9fe0,
    // only in the room) to start the Boss Battle replay; the private-room logic writes both after the menu (0x27677f4).
    uint64_t gameFlow(){uint64_t g=0;if(!sampler||!sampler->read(sampler->base+0x7c0d6c0,&g,8))return 0;return g;}
    int inPrivateRoom(){const uint64_t g=gameFlow();uint32_t f=0;if(!g||!sampler->read(g+0x58,&f,4))return -1;return int((f>>25)&1);}
    // The code to the blackboard, only in the private room. With `flag`, first the call the game makes there:
    // 0x273fe10(object, 0x1a, 1, 0); the object is taken to be the porter's entity (inferred: the game passes the
    // logic's +0x30; the replay log's Blackboard record names it).
    bool writeReplayCode(int32_t code,bool flag,bool trace=false){
#ifdef _WIN32
        const uint64_t g=gameFlow();if(!g||inPrivateRoom()!=1)return false;
        if(flag){static const uint8_t head[8]={0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x20};uint8_t got[8]{};auto anchor=anchorNow();
            if(!anchor.entity||!sampler->read(sampler->base+0x273fe10,got,8)||std::memcmp(got,head,8))return false;
            if(trace)debugLog("replay trigger: porter identity and flag signature matched");
            reinterpret_cast<void(*)(uint64_t,int32_t,bool,bool)>(sampler->base+0x273fe10)(anchor.entity,0x1a,true,false);
            if(trace)debugLog("replay trigger: porter flag call returned");}
        *reinterpret_cast<volatile int32_t*>(g+0x80)=code;
        if(trace)debugLog("replay trigger: blackboard code stored "+std::to_string(code));
        *reinterpret_cast<volatile uint8_t*>(g+0x8c)=1;
        if(trace)debugLog("replay trigger: blackboard ready stored");
        return true;
#else
        (void)code;(void)flag;(void)trace;return false;
#endif
    }
    mod::roomexit::Context roomExitContext(bool gameContext){
        mod::roomexit::Context c;c.enabled=config.puppetProbe&&!cargoCommand.empty();c.thread=gameContext;
        c.riding=cache.local.vehicle!=0;c.replayPending=debugActions.waiting();
        c.arenaListed=farState.borrowed.active||!farState.keyed.empty()||!farState.restored.empty()||(warriorMade.kept&&warriorMade.kept->listed)
            ||!higgsMade.owned.empty()||!cliffMade.owned.empty()||!actorMade.owned.empty()||(higgsMade.kept&&higgsMade.kept->refs.listed);c.world=inWorldNow();
        c.ui=mod::ui::read(*sampler,sampler->base,cache.available);
        c.replay=gameContext?replayFact():-1;
        return c;
    }
    // roomexit's landing (roomexit.h): armed by an accepted exit, it puts the porter at the destination once the game's
    // own conditions hold, as the game's callers of the exit event do, and reports where he ended.
    mod::roomexit::Landing roomLanding;
    void requestRoomExit(bool gameContext,const mod::roomexit::Request& r){
        if(!sampler)return;
        auto log=[this](const std::string& row){note(row.c_str());};
        if(r.state){   // read only: in the room, in the world, during a load
            if(!config.puppetProbe||cargoCommand.empty()){log("ROOMEXIT state refused: needs puppet_probe\n");return;}
            mod::roomexit::state(*sampler,sampler->base,mod::ui::read(*sampler,sampler->base,cache.available),log);return;}
        if(r.load>=0){   // roomload: the game's own load of a save, asked from the settled room (roomexit.h loadGate)
            try{auto c=roomExitContext(gameContext);
                const auto save=mod::story::readSaveState(*sampler,sampler->base);
                c.saving=!save.readable||!save.inGame||save.requests||save.pending;
                log("ROOMLOAD preflight: "+mod::ui::describe(c.ui)+", replay "+std::to_string(c.replay)+", armed "+std::to_string(c.replayPending)+", arena listed "+std::to_string(c.arenaListed)
                    +", save system "+storyState(save)+"; "+std::to_string(farState.kept.size())+" kept, "+std::to_string(farState.arena.size())+" held arena object(s)\n");
                if(auto why=mod::roomexit::loadGate(c);!why.empty()){log("ROOMLOAD refused: "+why+"\n");return;}
                if(!storyLoad)storyLoad=mod::story::nativeLoad(*sampler);   // throws when the game's code differs from the pinned image
                const int result=storyLoad(uint8_t(r.load/100),uint8_t(r.load%100));
                const std::string name="type "+std::to_string(r.load/100)+" slot "+std::to_string(r.load%100);
                if(result!=2){log("ROOMLOAD refused: "+std::string(result==1?"the game does not list the save of ":"no game runs for the save of ")+name+"\n");return;}
                replayWatch=true;
                log("ROOMLOAD asked: the game's own load of "+name+" (the pause menu's request 0x3668f00); a loading screen follows only if the game takes it; after: "
                    +storyState(mod::story::readSaveState(*sampler,sampler->base))+"\n");}
            catch(const std::exception& e){log(std::string("ROOMLOAD unavailable: ")+e.what()+"\n");}
            return;}
        try{auto c=roomExitContext(gameContext);
            std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
            if(r.hasAt){c.hasDestination=true;c.destination=r.at;o<<"ROOMEXIT destination "<<r.at[0]<<","<<r.at[1]<<","<<r.at[2]<<" (given)\n";}
            else{const auto f=mod::roomexit::roomFacility(*sampler,sampler->base);
                if(f.found){c.hasDestination=true;c.destination=f.at;
                    o<<"ROOMEXIT destination "<<f.at[0]<<","<<f.at[1]<<","<<f.at[2]<<": the room's facility, id "<<f.id<<" type "<<unsigned(f.type)<<" area "<<f.area<<" (its own place; ground there is not established)\n";}
                else o<<"ROOMEXIT destination: none ("<<(f.recorded?"the room's facility id "+std::to_string(f.id)+" is not among the constructions":std::string("no room facility recorded"))<<")\n";}
            log(o.str());
            auto api=mod::roomexit::native(sampler->base);
            if(mod::roomexit::request(*sampler,sampler->base,c,api,log)){replayWatch=true;roomLanding.arm(c.destination,mod::nowMs());
                log("ROOMEXIT landing armed: waits for the room mode off, the player's busy bit clear and the scene tree loaded ("+std::to_string(mod::roomexit::LandWaitMs/1000)+" s at most)\n");}}
        catch(const std::exception& e){log(std::string("ROOMEXIT unavailable: ")+e.what()+"\n");}
    }
    void tickRoomExit(uint64_t now){
        if(!sampler||!roomLanding.on())return;
        using S=mod::roomexit::Landing::Step;
        auto log=[this](const std::string& row){note(row.c_str());};
        const auto ui=mod::ui::read(*sampler,sampler->base,cache.available);
        const auto step=roomLanding.step(mod::roomexit::landLook(*sampler,sampler->base),ui,now);
        if(step==S::Off||step==S::Wait)return;
        if(step==S::Expired){log("ROOMEXIT landing expired: the porter was not moved\n");mod::roomexit::state(*sampler,sampler->base,ui,log);return;}
        const auto porter=mod::join::readPorter(*sampler);
        if(step==S::Report){
            if(porter.readable)log(mod::roomexit::describe(mod::roomexit::arrival(roomLanding.at(),porter.position),porter.position));
            else log("ROOMEXIT landed: porter unreadable\n");
            mod::roomexit::state(*sampler,sampler->base,ui,log);return;}
        // Fire: once.
        if(!porter.readable||cache.local.vehicle){log("ROOMEXIT landing failed: the porter is unreadable or in a vehicle; not moved\n");roomLanding.stop();return;}
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!rideTeleport){try{rideTeleport=mod::join::nativeTeleport(*sampler);}catch(const std::exception& e){log(std::string("ROOMEXIT landing: ")+e.what()+"\n");}}
#endif
        if(!rideTeleport){log("ROOMEXIT landing failed: the game's player teleport is unavailable; not moved\n");roomLanding.stop();return;}
        mod::puppet::Transform t;t.position=roomLanding.at();t.rotation=porter.rotation;
        std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
        o<<"ROOMEXIT landing: room mode off, the porter at "<<porter.position[0]<<","<<porter.position[1]<<","<<porter.position[2]<<" goes to "
         <<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<" with the game's player teleport (ground placement)\n";
        log(o.str());
        try{rideTeleport(porter.player,t);}
        catch(const std::exception& e){log(std::string("ROOMEXIT landing failed: ")+e.what()+"\n");roomLanding.stop();}
    }
    // Lab: into the private room (enter) or out, with the game's own request 0x3411950(GF, hash, -1, facility): hash
    // 0x3a1bb216 enters (the room mode is not active), at the facility 0x2c57cf0(*(image+0x7bf4960), handle, 0) with the
    // handle *(*(image+0x7be7980)+0xfeb4) (0: none), as the game's direct path does (0x2839640); 0x303767f9 leaves.
    bool requestPrivateRoom(bool enter){
#ifdef _WIN32
        static const uint8_t req[16]={0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0xd9,0x81,0xfa,0xf9,0x67,0x37,0x30,0x74};
        static const uint8_t look[16]={0x40,0x53,0x48,0x83,0xec,0x20,0x81,0xfa,0xff,0xff,0x1f,0x00,0x74,0x3a,0x8b,0xc2};
        uint8_t a[16]{},b[16]{};const uint64_t g=gameFlow();const int room=inPrivateRoom();
        if(!g||room<0||(room==1)==enter){note(room<0?"REPLAY private room: the game flow is not read\n":enter?"REPLAY private room: already in it\n":"REPLAY private room: not in it\n");return false;}
        if(!enter){   // live bd4: asked during the room's load, the game faulted and hung
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
            if(!mod::ui::privateRoomSettled(u.flagsKnown,u.flags)){note(("REPLAY private room exit refused: the room is not settled ("+mod::ui::flagNames(u.flags)+")\n").c_str());return false;}}
        if(!sampler->read(sampler->base+0x3411950,a,16)||std::memcmp(a,req,16)||!sampler->read(sampler->base+0x2c57cf0,b,16)||std::memcmp(b,look,16)){note("REPLAY private room: the functions differ\n");return false;}
        uint64_t facility=0,player=0,table=0;uint32_t handle=0x1fffff;
        if(enter&&sampler->read(sampler->base+0x7be7980,&player,8)&&player&&sampler->read(player+0xfeb4,&handle,4)&&sampler->read(sampler->base+0x7bf4960,&table,8)&&table)
            facility=reinterpret_cast<uint64_t(*)(uint64_t,uint32_t,bool)>(sampler->base+0x2c57cf0)(table,handle,false);
        reinterpret_cast<void(*)(uint64_t,uint32_t,int32_t,uint64_t)>(sampler->base+0x3411950)(g,enter?0x3a1bb216u:0x303767f9u,-1,facility);
        std::ostringstream o;o<<"REPLAY private room "<<(enter?"entry":"exit")<<" asked (facility handle 0x"<<std::hex<<handle<<", facility "<<(facility?"found":"none")<<")\n";note(o.str().c_str());
        return true;
#else
        (void)enter;return false;
#endif
    }
    // Lab (`replaylog 1`): every record of the replay hooks (replayhooks.h) in the log.
    bool replayLog=false;
    void drainReplayHooks(){
        if(!mod::replayhooks::installed())return;
        for(auto& r:mod::replayhooks::drain()){
            if(!replayLog)continue;
            std::ostringstream o;o<<"REPLAYLOG ";
            switch(r.kind){
            case mod::replayhooks::Kind::Accept:o<<"Boss Battle accepted: code 0x"<<std::hex<<r.a<<std::dec<<", row "<<r.b;break;
            case mod::replayhooks::Kind::Blackboard:o<<"private room hands on code 0x"<<std::hex<<r.a<<" (object 0x"<<r.b<<", index 0x"<<r.c<<")"<<std::dec;
                {auto anchor=anchorNow();o<<(anchor.entity&&r.b==anchor.entity?"; the object is the porter's entity":"; the object is not the porter's entity");}break;
            case mod::replayhooks::Kind::Script:o<<"room script asks a mission start: resource 0x"<<std::hex<<r.a<<", record 0x"<<r.b<<std::dec<<", mission "<<r.c;break;
            case mod::replayhooks::Kind::Start:o<<"mission start "<<r.a<<(r.b?" passed the check":" refused by the check")<<(mod::groupreplay::replayMission(int64_t(r.a))?" (a boss replay)":"");break;}
            o<<"\n";note(o.str().c_str());}
    }
    uint64_t bossStateAt=0,bossStateSampled=0;
    std::string bossStateJson="null";
    mod::bossstate::Gate bossStateGate(bool gameContext){
        mod::bossstate::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();g.thread=gameContext;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        g.loaded=cache.available&&!cache.gated&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.inWorld=inWorldNow();g.event=inEvent;g.riding=cache.local.vehicle!=0;return g;
    }
    void sampleBossState(uint64_t now,bool gameContext){
        if(!sampler||!config.puppetProbe||!gameContext)return;
        auto g=bossStateGate(gameContext);bossStateSampled=now;
        bossStateJson=mod::bossstate::refusal(g,false).empty()?mod::bossstate::json(mod::bossstate::read(*sampler,anchorNow().entity)):"null";
    }
    void tickBossState(uint64_t now,bool gameContext){
        if(now<bossStateAt)return;
        bossStateAt=now+1000;sampleBossState(now,gameContext);
    }
    // unitcensus (unitcensus.h): read only, lab-gated, any settled world (open world, replay, private room).
    void runUnitCensus(const mod::unitcensus::Command& command,bool gameContext){
        const auto b=bossStateGate(gameContext);
        const mod::unitcensus::Gate g{b.lab,b.thread,b.loaded};
        if(auto why=mod::unitcensus::refusal(g);!why.empty()){note(("UNITCENSUS refused: "+why+"\n").c_str());return;}
        try{
            const auto census=mod::unitcensus::read(*sampler,command.locations);
            if(command.json){note(mod::unitcensus::json(census,command).c_str());return;}
            for(const auto& line:mod::unitcensus::text(census,command))note(line.c_str());
        }catch(const std::exception& e){note((std::string("UNITCENSUS failed: ")+e.what()+"\n").c_str());}
    }
    void runBossState(const mod::bossstate::Command& command,bool gameContext){
        auto g=bossStateGate(gameContext);
        if(auto why=mod::bossstate::refusal(g,command.hit);!why.empty()){note(("BOSSSTATE refused: "+why+"\n").c_str());return;}
        try{
            if(command.hit){
                mod::bossstate::Owned owned;
                if(spawnMade.fight){owned.id=spawnMade.fight->id;owned.territory=spawnMade.fight->picked;}
                owned.farFight=farState.borrowed.active&&farState.borrowed.territory==owned.territory;
                owned.porter=spawnMade.porter;owned.manager=farState.manager;
                auto h=mod::bossstate::hit(*sampler,anchorNow().entity,g,owned,command.damage,[this](const mod::bossstate::Actor& a,float percent){
                    mod::storyboss::Part p;p.address=a.lifeAddress;p.percent=a.life->current/a.life->full*100.f;p.catcherType=uint8_t(a.kind);
                    if(a.kind==3){p.titanDamage=a.component;p.titanEntity=a.entity;}
                    mod::storyboss::nativeHurt(*sampler)(p,percent);
                });
                note(("BOSSHIT "+h.detail+"\n").c_str());
            }
            sampleBossState(mod::nowMs(),gameContext);note(("BOSSSTATE "+bossStateJson+"\n").c_str());
        }catch(const std::exception& e){note((std::string("BOSSSTATE unavailable: ")+e.what()+"\n").c_str());}
    }
    // `godmode on|off|state` (lab) and config lab_godmode (godmode.h): the porter kept alive for lab showcases with the
    // game's own no-damage flags and god mode, held every game-thread tick; off at a world change.
    mod::godmode::Holder godmode;std::optional<mod::godmode::Api> godApi;bool godTried=false,godAutoSet=false;
    std::string godmodeJson="null";uint64_t godJsonAt=0;
    bool godReady(){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!godTried){godTried=true;
            try{godApi=mod::godmode::nativeApi(*sampler);
                // A placed ghost's fight is its catch (live gt2: let go, the fight ended within 0.25 s): kept.
                godApi->spare=[this](uint32_t handle){
                    for(const auto& [key,b]:bosses.bosses()){if(b.kind!=mod::bossapi::Kind::Ghost)continue;
                        auto it=spawnMade.fights.find(key);
                        if(it!=spawnMade.fights.end()&&(it->second.fight.id&mod::spawners::NoActor)==(handle&mod::spawners::NoActor))return true;}
                    return false;};}
            catch(const std::exception& e){note((std::string("GODMODE unavailable: ")+e.what()+"\n").c_str());}}
#endif
        return godApi.has_value();
    }
    mod::godmode::Gate godGate(bool gameContext){
        mod::godmode::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();g.thread=gameContext;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        g.loaded=cache.available&&!cache.gated&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.loading=u.flagsKnown&&(u.flags&mod::ui::LoadingMask);   // a load; an Annihilation or Game Over screen is not one
        return g;
    }
    void runGodmode(mod::godmode::Verb v,bool gameContext){
        if(!sampler)return;
        using V=mod::godmode::Verb;
        if(v==V::State){note(("GODMODE "+godmode.state(*sampler)+"\n").c_str());return;}
        if(v==V::Off){godmode.automatic(false);
            note(("GODMODE off: "+(godApi?godmode.off(*sampler,*godApi,"command"):std::string("already off"))+"\n").c_str());return;}
        if(!godReady()){note("GODMODE refused: unavailable (the pinned code differs, or not the game)\n");return;}
        const auto why=godmode.on(*sampler,anchorNow().entity,godGate(gameContext),*godApi);
        note((why.empty()?"GODMODE on: "+godmode.state(*sampler)+"\n":"GODMODE refused: "+why+"\n").c_str());
    }
    void tickGodmode(uint64_t now,bool gameContext){
        if(!sampler||!config.puppetProbe||!gameContext)return;
        if(config.labGodmode&&!godAutoSet){godAutoSet=true;godmode.automatic(true);}
        if((godmode.isOn()||godmode.automaticOn())&&godReady())
            godmode.tick(*sampler,cache.available?anchorNow().entity:0,godGate(gameContext),*godApi,[this](const std::string& t){note((t+"\n").c_str());});
        if(godTried&&now>=godJsonAt){godJsonAt=now+500;godmodeJson=godmode.json(*sampler);}
    }
    // Ordinary BTs in the open world (btareas.h, lab commands in puppet.cargo).
    mod::btareas::Holder btAreas;std::optional<mod::btareas::Api> btAreasApi;bool btAreasTried=false;
    mod::btareas::Api& btAreasAdapter(){
        if(!btAreasTried){btAreasTried=true;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            btAreasApi=mod::btareas::nativeApi(*sampler);
#else
            btAreasApi=mod::btareas::Api{};
#endif
        }
        return *btAreasApi;
    }
    mod::btareas::Gate btAreasGate(bool gameContext){
        mod::btareas::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();g.thread=gameContext;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        g.loaded=cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.inWorld=inWorldNow();g.inEvent=inEvent;g.riding=cache.local.vehicle!=0;return g;
    }
    void runBtAreas(const mod::btareas::Command& c,bool gameContext){
        if(!sampler)return;
        btAreas.run(*sampler,anchorNow().entity,mod::nowMs(),c,btAreasGate(gameContext),btAreasAdapter(),[this](const std::string& row){note(row.c_str());});
    }
    void tickBtAreas(uint64_t now,bool gameContext){
        if(!sampler||!config.puppetProbe||!gameContext)return;
        if(btAreas.areaActive()||!btAreas.owned().empty())
            btAreas.tick(*sampler,anchorNow().entity,now,btAreasGate(gameContext),btAreasAdapter(),[this](const std::string& row){note(row.c_str());});
    }
    // Lab (`bosslife 1`): read-only, every 2 s while a boss replay runs: the porter's destructibility (entity+0xc0: the
    // floats +0x5c, +0x68 (damage, as Entity_ExportedSetHealth 0x2361d10 -> 0x23ec3f0 writes it), +0x6c, and the
    // resource's +0x24 (full life)), the catchers' lives, and the actor manager's units (their vtables and actor counts)
    // when they change: where a human boss's life is, before anything is written to it.
    bool bossLifeSurvey=false;uint64_t bossLifeAt=0;std::string bossUnitsNoted;
    void tickBossLifeSurvey(uint64_t now){
        if(!bossLifeSurvey||!sampler||now<bossLifeAt)return;bossLifeAt=now+2000;
        auto anchor=anchorNow();std::ostringstream o;o<<"BOSSLIFE replay "<<replayFact()<<", BossBattle "<<(replayRunning?1:0);
        const auto p=mod::bossstate::read(*sampler,anchor.entity).porter;
        if(p.destructibility){
            o<<"; porter destructibility "<<(*p.destructibility?"present":"absent");
            if(p.damage)o<<" damage "<<*p.damage;
            if(p.extraLife)o<<" extra "<<*p.extraLife;
            if(p.destructibilityFull)o<<" full "<<*p.destructibilityFull;
        }else o<<"; porter destructibility unreadable";
        if(p.blood)o<<"; porter blood "<<p.blood->current<<"/"<<p.blood->full;else o<<"; porter blood unreadable";
        auto fightsNow=mod::bts::readFights(*sampler,sampler->base);
        if(fightsNow.active>0){o<<"; catchers";for(auto& c:mod::bts::readCatchers(*sampler,sampler->base))o<<" "<<c.percent<<"% (type "<<int(c.type)<<")";}
        o<<"\n";note(o.str().c_str());
        uint64_t manager=0,units=0;int32_t count=0;std::ostringstream u;
        if(sampler->read(sampler->base+0x7bbb8c0,&manager,8)&&manager&&sampler->read(manager+0x440,&count,4)&&sampler->read(manager+0x448,&units,8)&&units&&count>0&&count<=256)
            for(int32_t i=0;i<count;++i){uint64_t unit=0,vt=0;uint32_t n=0;
                if(sampler->read(units+8*uint64_t(i),&unit,8)&&unit&&sampler->read(unit,&vt,8)&&sampler->read(unit+0x40,&n,4))u<<" "<<std::hex<<(vt-sampler->base)<<std::dec<<":"<<n;}
        if(u.str()!=bossUnitsNoted){bossUnitsNoted=u.str();note(("BOSSLIFE actor units (vtable:actors)"+bossUnitsNoted+"\n").c_str());}
    }
    void tickReplayWatch(uint64_t now){
        drainReplayHooks();
        tickBossLifeSurvey(now);
        if(!(replayWatch||config.groupReplays||bossLifeSurvey)||!sampler||now<replayCheckAt)return;replayCheckAt=now+1000;
#ifdef _WIN32
        uint64_t g=0,flags=0;
        if(sampler->read(sampler->base+0x7bf6e88,&g,8)&&g)sampler->read(g+8,&flags,8);
        const int fact=replayFact();const int room=inPrivateRoom();
        replayRunning=fact==1;
        if(!replayWatch)return;
        const int state=int(fact==1)|int((flags>>13)&1)<<1|int((flags>>15)&1)<<2|int((flags>>16)&1)<<3|int(room==1)<<4;
        if(state!=replayNoted){replayNoted=state;std::ostringstream o;o<<"REPLAY boss replay runs "<<fact<<", BossBattle "<<((flags>>15)&1)<<", AfterBeatBoss "<<((flags>>16)&1)<<", GameOver "<<((flags>>13)&1)<<", private room "<<room<<"\n";note(o.str().c_str());}
#else
        (void)now;
#endif
    }
    // Boss Battle replays together (groupreplay.h; `group_replays`, with group_enemies): its own copy of the events' reads
    // (groupCourier), taken in the private room too (group_enemies drops its reads there: the porter's double is busy).
    std::unique_ptr<mod::groupreplay::Group> groupReplay;bool replayHooksTried=false;uint64_t replayStepAt=0;std::vector<std::u16string> replayLines;
    void replayStep(const std::vector<mod::groupevents::Answer>& reads,uint64_t now,std::vector<mod::groupevents::Event>& out){
        if(!config.groupReplays||!sampler)return;
        if(!groupReplay){
            if(!replayHooksTried){replayHooksTried=true;try{mod::replayhooks::install(*sampler);note("REPLAY hooks on\n");}catch(const std::exception& e){note((std::string("REPLAY unavailable: ")+e.what()+"\n").c_str());}}
            if(!mod::replayhooks::installed())return;
            groupReplay=std::make_unique<mod::groupreplay::Group>(mod::groupreplay::Settings{true,!config.groupBossReplays},[]{static std::mt19937 r(std::random_device{}());return uint16_t(1+r()%65535);},
                [this](const std::string& s){note(s.c_str());});
            note("REPLAY group replays on: a boss replay started here is told to the group; one another player started is joined from the private room\n");
            if(config.groupBossReplays)note("REPLAY the boss's life is left to group_bosses (group_boss_replays)\n");}
        for(auto& a:reads)for(auto& e:a.events)if(e.kind=="replay"||e.kind=="bosslife")groupReplay->heard({e.kind,e.key,e.value},now);
        if(now<replayStepAt)return;replayStepAt=now+250;
        if(!btTried){btTried=true;try{btDestroy=mod::bts::nativeDestroy(*sampler);btHurt=mod::bts::nativeHurt(*sampler);btCatcher=mod::bts::nativeCatcher(*sampler);}catch(const std::exception& e){note((std::string("BT unavailable: ")+e.what()+"\n").c_str());}}
        mod::groupreplay::Local l;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        l.available=u.flagsKnown&&!(u.flags&(uint64_t(1)<<22));   // the game runs and is not loading
        l.boss=u.flagsKnown&&(u.flags&(uint64_t(1)<<15));
        l.inRoom=inPrivateRoom()==1;l.running=replayFact()==1;replayRunning=l.running;
        l.mission=mod::replayhooks::lastMission();l.code=mod::replayhooks::lastCode();
        // The boss's life: the catchers of a BT boss (whale, titans). A human boss's life is not read yet (`bosslife`).
        std::vector<mod::bts::Catcher> catchers;
        if(l.running&&btHurt&&mod::bts::readFights(*sampler,sampler->base).active>0){catchers=mod::bts::readCatchers(*sampler,sampler->base);for(auto& c:catchers)l.lives.push_back(c.percent);}
        auto act=groupReplay->tick(l,now);
        for(auto& e:act.say)out.push_back({e.kind,e.key,e.value});
        if(act.start&&!writeReplayCode(*act.start,false))note("REPLAY the code could not be written (not in the private room)\n");
        for(auto& h:act.hurt)if(h.part<catchers.size())btHurt(catchers[h.part],h.percent);
        for(auto& n:act.notices){replayLines.push_back(routeWide(n));if(replayLines.size()>8)replayLines.erase(replayLines.begin());}
    }
    void tickGroupReplays(uint64_t now){
        if(!config.groupReplays||config.strandToken.empty()||!sampler)return;
        auto* courier=groupCourier();if(!courier)return;
        std::vector<mod::groupevents::Event> out;replayStep(std::exchange(replayReads,{}),now,out);
        if(!out.empty())courier->send(std::move(out));
    }
    // The server's world events (`…/coop/events`): one courier for every group feature that says or reads them (the
    // enemies, levels and timefall with group_enemies; orders with group_orders; boss replays with group_replays); each
    // takes its own copy of the reads.
    std::vector<mod::groupevents::Answer> enemyReads,orderReads,replayReads,voidReads,zipReads;
    mod::groupevents::Courier* groupCourier(){
        if(!enemyCourier){
            auto at=serverAt();if(!at)return nullptr;
            const std::string target=at->base+"/coop/events",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            enemyCourier=std::make_unique<mod::groupevents::Courier>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::groupevents::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::groupevents::Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            if(config.groupEnemies)note("ENEMYSRV on: MULEs down and camps alarmed are shared through the server\n");
            if(config.groupVoidouts)note("VOIDOUTSRV on: new craters are shared through the server\n");
            if(config.groupOrders)note("GROUPORDER on: standard orders are taken together by the players at one terminal, through the server\n");}
        for(auto& a:enemyCourier->reads()){
            if(config.groupVoidouts)voidReads.push_back(a);
            if(config.groupOrders)orderReads.push_back(a);
            if(config.groupReplays)replayReads.push_back(a);
            if(config.groupMaterials)supplyReads.push_back(a);
            if(config.groupWear)wearReads.push_back(a);
            if(config.groupZiplines)zipReads.push_back(a);
            if(config.groupEnemies)enemyReads.push_back(std::move(a));}
        auto cap=[](std::vector<mod::groupevents::Answer>& v){if(v.size()>32)v.erase(v.begin(),v.end()-32);};   // a consumer that cannot take them yet
        cap(enemyReads);cap(orderReads);cap(replayReads);cap(supplyReads);cap(wearReads);cap(voidReads);cap(zipReads);
        return enemyCourier.get();
    }
    // --- Orders taken together in group play (grouporders.h): with group_orders, a standard order taken at a terminal
    // is said with a party number and where the porter stands; a game whose porter stands there within two minutes takes
    // it on too with the game's own start request (orders.h); the party's hand-ins, success and the leader's give-up
    // reach its other games through the same requests and rows as the partner's (tickOrders). Never writes the save.
    std::optional<mod::grouporders::Together> together;uint64_t groupOrderAt=0,groupOrderPorter=0;bool groupOrderOffTold=false;
    std::vector<std::u16string> orderLines;
    void tickGroupOrders(uint64_t now){
        if(!config.groupOrders||config.strandToken.empty()||!sampler)return;
        if(!orderTried){orderTried=true;try{orderRequest=mod::orders::nativeRequest(*sampler);}catch(const std::exception& e){note((std::string("ORDER unavailable: ")+e.what()+"\n").c_str());}}
        if(!orderRequest)return;
        auto* courier=groupCourier();if(!courier)return;
        if(!together)together.emplace(config.playerId^(now*0x9e3779b97f4a7c15ull)^uint64_t(mod::nowUs()));
        std::vector<mod::groupevents::Event> heard;
        for(auto& a:std::exchange(orderReads,{})){
            if(!a.orders&&!groupOrderOffTold){groupOrderOffTold=true;note("GROUPORDER the server keeps orders each player's own (its rule cargo is off): nothing is shared\n");}
            for(auto& e:a.events)if(e.kind=="order"||e.kind=="unit")heard.push_back(e);}
        if(!heard.empty())together->hear(heard,now);
        if(now<groupOrderAt+mod::activeTimers().groupOrdersStepMs)return;
        groupOrderAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        auto anchor=anchorNow();
        if(anchor.entity!=groupOrderPorter){if(groupOrderPorter)together->reset();groupOrderPorter=anchor.entity;}   // another world: its parties are left
        if(!anchor.entity)return;
        std::optional<mod::grouporders::Place> porter;if(anchor.pose.available)porter=mod::puppet::transform(anchor.pose).position;
        auto orders=mod::orders::readOrders(*sampler,sampler->base,orderDetails);if(orders.empty())return;
        auto units=mod::orders::readUnits(*sampler,sampler->base);
        auto step=together->step(now,orders,units,porter);
        for(auto& line:step.log)note((line+"\n").c_str());
        for(auto& r:step.apply){
            bool ok=false;
            if(r.what==mod::grouporders::Request::Unit){
                for(auto& u:units)if(u.mission==r.mission&&u.unit==r.unit&&u.state==mod::orders::NotDelivered){
                    const unsigned removed=deliverUnitHere(u,r.packed,r.life[0],r.life[1]);ok=true;
                    std::ostringstream o;o<<"GROUPORDER unit "<<int(r.unit)<<" of "<<std::hex<<r.mission<<std::dec<<" marked delivered, "<<removed<<" cargo record(s) removed\n";note(o.str().c_str());}}
            else{ok=orderRequest(r.mission,uint8_t(r.what));
                if(!ok){std::ostringstream o;o<<"GROUPORDER the game refused the request "<<int(r.what)<<" for order "<<std::hex<<r.mission<<std::dec<<"\n";note(o.str().c_str());}}
            together->done(r,ok);
            if(ok&&r.what==mod::grouporders::Request::Success)deliveryWatch.skip(r.mission);}   // not this porter's own delivery (tickGroupTogether)
        if(!step.say.empty())courier->send(std::move(step.say));
        for(auto l:step.lines)switch(l){
            case mod::grouporders::Line::Joined:orderLines.push_back(u"A porter here took this order: it is under way for you too. Give it up to go alone.");break;
            case mod::grouporders::Line::UnitByOther:orderLines.push_back(u"A porter on your order handed in part of it.");break;
            case mod::grouporders::Line::DoneByOther:orderLines.push_back(u"A porter on your order completed it.");break;
            case mod::grouporders::Line::GivenUpByLeader:orderLines.push_back(u"The porter who took your order gave it up.");break;}
        if(orderLines.size()>8)orderLines.erase(orderLines.begin(),orderLines.end()-8);
    }
    // Persistent group craters, independently opt-in; reads survive loading/private-room gates.
    mod::groupvoidouts::Group groupVoids;std::vector<std::u16string> voidLines;
    std::function<uint32_t()> groupVoidArea;uint64_t groupVoidAt=0;bool groupVoidTried=false;
    void tickGroupVoidouts(uint64_t now){
        if(!config.groupVoidouts||!sampler)return;
        auto* courier=groupCourier();if(!courier)return;
        groupVoids.hear(std::exchange(voidReads,{}),now);
        if(jobGlue&&jobGlue->hostileRun())return;   // hostile mode: no crater is said or added while a hostile race runs (held until it ends)
        if(now<groupVoidAt+mod::activeTimers().groupVoidoutsStepMs||!cache.available||cache.gated||inEvent)return;
        groupVoidAt=now;
        if(!groupVoidTried){groupVoidTried=true;try{
            voidAdd=mod::voidout::nativeAdd(*sampler,[this](const std::string& row){note(row.c_str());});
            groupVoidArea=mod::voidout::nativeArea(*sampler);
        }catch(const std::exception& e){note((std::string("VOIDOUTSRV unavailable: ")+e.what()+"\n").c_str());}}
        if(!voidAdd||!groupVoidArea)return;
        auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        uint64_t manager=0;if(!sampler->read(sampler->base+0x7bee060,&manager,8)||!manager)return;
        auto step=groupVoids.step(mod::voidout::read(*sampler,sampler->base,true),anchor.entity^manager,groupVoidArea(),
            mod::puppet::transform(anchor.pose).position,now,voidAdd);
        for(auto& e:step.say)note(("VOIDOUTSRV a crater appeared here -> server, key "+std::to_string(e.key)+"\n").c_str());
        if(step.added)note(("VOIDOUTSRV "+std::to_string(step.added)+" other players' craters queued here\n").c_str());
        courier->send(std::move(step.say));
        for(auto& name:step.names){auto clean=mod::nametag::fromUtf8(name);if(clean.empty())clean=u"A porter";voidLines.push_back(clean+u" voided out nearby.");}
        if(voidLines.size()>8)voidLines.erase(voidLines.begin(),voidLines.end()-8);
    }
    // --- Deliveries made together in group play (together.h): with group_together, a standard order this porter completes
    // with other players near (shown here within 30 m in the last minute) is said to the server with who they were; the
    // server credits those its relay places near, with likes; every game reads its own credits and tells each once.
    mod::together::Watch deliveryWatch;std::unique_ptr<mod::together::Courier> deliveryCourier;mod::together::Told deliveryTold;
    std::vector<std::u16string> deliveryLines;std::map<uint64_t,uint8_t> deliveryDetails;
    uint64_t deliveryAt=0,deliveryPorter=0,deliverySaid=0,deliveryCredited=0,deliveryHeard=0;bool deliveryOffTold=false;
#ifdef MOD_FAKE_NETWORK
    std::vector<mod::orders::Order> fakeOrders;std::vector<mod::orders::Unit> fakeUnits;std::map<uint64_t,mod::together::Facts> fakeFacts;   // mod_test_set_order
#endif
    void tickGroupTogether(uint64_t now){
        if(!config.groupTogether||config.strandToken.empty()||!sampler)return;
        if(!deliveryCourier){
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+"/coop/together",token=config.strandToken,me="me="+std::to_string(config.playerId);const uint32_t address=at->address;const uint16_t port=at->port;
            deliveryCourier=std::make_unique<mod::together::Courier>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+"?"+me+(since.empty()?std::string():"&since="+since),token,mod::strand::ConnectMs);return mod::together::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::together::Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            note("TOGETHER on (group play): deliveries made with players near are said to the server, credits read back\n");}
        for(auto& s:deliveryCourier->said()){
            if(s.status!=200||s.credited.empty())continue;
            std::vector<std::string> names;for(auto& c:s.credited)names.push_back(c.second.empty()?"player "+std::to_string(c.first):c.second);
            deliveryCredited+=s.credited.size();deliveryLines.push_back(mod::together::deliveredLine(names));
            note(("TOGETHER the server credited "+std::to_string(s.credited.size())+" near, refused "+std::to_string(s.refused)+"\n").c_str());}
        for(auto& r:deliveryCourier->reads()){
            if(!r.on&&!deliveryOffTold){deliveryOffTold=true;note("TOGETHER the server's rule together is off: nobody is credited there\n");}
            for(auto& c:deliveryTold.take(r)){
                ++deliveryHeard;deliveryLines.push_back(mod::together::creditLine(c));
                std::ostringstream o;o<<"TOGETHER credited: delivered with "<<c.from<<", order "<<std::hex<<c.order<<std::dec<<", "<<c.cases<<" cases, "<<c.likes<<" likes\n";note(o.str().c_str());}}
        if(deliveryLines.size()>8)deliveryLines.erase(deliveryLines.begin(),deliveryLines.end()-8);
        if(now<deliveryAt+mod::activeTimers().togetherStepMs)return;
        deliveryAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        auto anchor=anchorNow();
        if(anchor.entity!=deliveryPorter){if(deliveryPorter)deliveryWatch.reset();deliveryPorter=anchor.entity;}   // a load: learn again
        if(!anchor.entity)return;
        std::optional<mod::together::Place> porter;porter=cache.local.position;   // the core's axes, like the others'
        std::vector<mod::together::Near> near;for(auto& s:othersShown)near.push_back({s.id,s.name.empty()?"player "+std::to_string(s.id):s.name,s.render.state.position});
#ifndef MOD_FAKE_NETWORK
        auto orders=mod::orders::readOrders(*sampler,sampler->base,deliveryDetails);if(orders.empty())return;
        auto units=mod::orders::readUnits(*sampler,sampler->base);
        std::set<uint64_t> going;for(auto& o:orders)if(o.state==mod::orders::Progress&&mod::orders::shareable(o))going.insert(o.id);
        auto facts=mod::together::readFacts(*sampler,sampler->base,going);
#else
        auto orders=fakeOrders;auto units=fakeUnits;auto facts=fakeFacts;
#endif
        auto step=deliveryWatch.step(now,orders,units,facts,porter,near);
        for(auto& line:step.log)note((line+"\n").c_str());
#ifndef MOD_MUTANT_TOGETHER_GROUP
        for(auto& d:step.deliveries){deliveryCourier->send(mod::together::body(d,config.playerId));++deliverySaid;}
#endif
    }
    void tickGroupEnemies(uint64_t now){
        if(!config.groupEnemies||config.strandToken.empty()||!sampler)return;
        if(!enemyTried){try{campAlert=mod::enemies::nativeAlert(*sampler);}catch(const std::exception&){}}
        if(!enemyTried){enemyTried=true;try{enemyDefeat=mod::enemies::nativeDefeat(*sampler);}catch(const std::exception& e){note((std::string("ENEMY unavailable: ")+e.what()+"\n").c_str());}}
        if(!enemyDefeat)return;
        if(!groupCourier())return;
        auto reads=std::exchange(enemyReads,{});
        if(!cache.available||cache.gated||inEvent)reads.clear();
        {std::vector<mod::groupevents::Event> lv;levelsStep(reads,now,lv);rainStep(reads,now,lv);enemyCourier->send(std::move(lv));}
        if(reads.empty()&&now-groupEnemyAt<mod::activeTimers().groupEnemyStepMs)return;
        groupEnemyAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!btTried){btTried=true;try{btDestroy=mod::bts::nativeDestroy(*sampler);btHurt=mod::bts::nativeHurt(*sampler);btCatcher=mod::bts::nativeCatcher(*sampler);}catch(const std::exception& e){note((std::string("BT unavailable: ")+e.what()+"\n").c_str());}}
        auto gazers=btDestroy?mod::bts::readGazers(*sampler,sampler->base):std::vector<mod::bts::Gazer>{};
        for(auto& a:reads)for(auto& e:a.events)if(e.kind=="gazer"&&btDestroy)
            if(auto* g=mod::bts::GazerSync::wanted(gazers,uint64_t(e.key))){gazerSync.applied(uint64_t(e.key));btDestroy(g->address);++btApplied;note("BT another player destroyed a gazer: gone here too\n");}
        auto mules=mod::enemies::readMules(*sampler,sampler->base);
        auto camps=campAlert?mod::enemies::readCamps(*sampler,sampler->base):std::vector<mod::enemies::Camp>{};
        for(auto& a:reads)for(auto& e:a.events){
            if(e.kind=="camp"){if(auto* c=campSync.wanted(camps,uint64_t(e.key))){campSync.applied(uint64_t(e.key));campAlert(c->uuid);++enemyApplied;note("ENEMY another player's camp alarm: this game's camp is put on alert\n");}continue;}
            if(e.kind!="mule")continue;
            mod::enemies::Down d{uint64_t(e.key),uint8_t(e.value)};
            if(auto* m=enemySync.wanted(mules,d)){
                enemySync.applied(d.key);enemyDefeat(m->address,d.kind);++enemyApplied;
                if(d.kind!=mod::enemies::Fainted&&d.kind!=mod::enemies::Dead)enemyRetry[d.key]=now;
                std::ostringstream o;o<<"ENEMY another player put a MULE down: id "<<std::hex<<m->id<<std::dec<<" kind "<<int(d.kind)<<"\n";note(o.str().c_str());}}
        for(auto it=enemyRetry.begin();it!=enemyRetry.end();){
            if(now-it->second<1000){++it;continue;}
            for(auto& m:mules)if(mod::enemies::key(m.uuid)==it->first&&mod::enemies::condition(m.state,m.flags)==mod::enemies::Up&&m.state!=5){
                enemyDefeat(m.address,mod::enemies::Fainted);note("ENEMY another player's MULE still stood here: made to faint instead\n");}
            it=enemyRetry.erase(it);}
        std::vector<mod::groupevents::Event> out;
        auto anchor=anchorNow();
        if(anchor.entity!=groupEnemyPorter){groupEnemyPorter=anchor.entity;groupEnemySettled=now+mod::activeTimers().groupEnemySettleMs;groupEnemyTell=true;}
        if(groupEnemyTell&&groupEnemyPorter&&now>=groupEnemySettled){groupEnemyTell=false;
            for(auto& d:mod::enemies::Sync::everything(mules))out.push_back({"mule",int64_t(d.key),d.kind});
            for(auto k:mod::bts::GazerSync::everything(gazers))out.push_back({"gazer",int64_t(k),1});
            if(!out.empty())note(("ENEMY "+std::to_string(out.size())+" MULEs are down in this world -> server\n").c_str());}
        for(auto k:campSync.observe(camps)){out.push_back({"camp",int64_t(k),mod::enemies::CampAlert});note("ENEMY a camp went on alert here -> server\n");}
        if(btDestroy)for(auto k:gazerSync.observe(gazers)){out.push_back({"gazer",int64_t(k),1});note("BT a gazer was destroyed here -> server\n");}
        for(auto& d:enemySync.observe(mules)){out.push_back({"mule",int64_t(d.key),d.kind});std::ostringstream o;o<<"ENEMY a MULE went down here: kind "<<int(d.kind)<<" -> server\n";note(o.str().c_str());}
        enemyCourier->send(std::move(out));
    }
    // --- MULEs in the same place in group play (groupmules.h): opt-in group_enemy_positions, with group_enemies. Every
    // look this game's standing MULEs near its porter are sampled (enemyposes::Sampler); the enemy groups whose nearest
    // porter is this one are said through the relay (STEER), and the MULEs of the groups held elsewhere are walked to the
    // holder's places with the game's forced destination (mule_goal.h) and teleported from groupmules::SteerSnapM while
    // they walk, from groupmules::SnapM when they do not take the walk.
    mod::groupmules::Authority muleAuthority;mod::enemyposes::Sampler muleSampler;mod::enemyposes::Corrector muleCorrector;
    std::map<uint64_t,uint64_t> muleSteered;std::map<std::string,uint64_t> muleRefusals;
    std::function<bool(uint64_t,const mod::enemyposes::Place&)> muleMove;bool muleMoveTried=false,muleNoted=false;
    uint64_t muleAt=0,muleSentAt=0,mulePorter=0,muleLogAt=0,muleSent=0,muleWrites=0,muleRefused=0,muleSnaps=0,muleSnapRefused=0;size_t muleFollowing=0;
    std::vector<double> muleErrors;   // since the last summary: each look, how far each followed MULE with a body is from the holder's
    mod::groupmules::Aims muleAims;uint64_t muleKept=0;
    bool muleWantCamera=false;uint64_t muleRuns=0,muleRanSeen=0,muleHiddenSnaps=0,muleViewLooks=0,muleLooks=0;std::map<uint64_t,uint64_t> muleRunAt;
#ifdef MOD_FAKE_NETWORK
    mod::groupmules::Herd fakeHerd;   // the fake world's MULEs (mod_test_mule_*)
#endif
    void tickGroupEnemyPositions(uint64_t now){
        if(!config.groupEnemyPositions||!crowd||!sampler)return;
        auto& client=crowd->client();
        for(auto& n:takeSteerNews(now))muleAuthority.heard(n,now);   // taken at every call: the client keeps few (trap members to trapMirror)
        if(now<muleAt+mod::activeTimers().groupMulesLookMs)return;
        muleAt=now;
        if(!muleNoted){muleNoted=true;note("MULEPOS on (group play): the porter nearest an enemy group says where its MULEs are; the others walk theirs there\n");}
#ifdef MOD_FAKE_NETWORK
        fakeHerd.walk(now);
#endif
        auto anchor=anchorNow();
        auto forget=[&]{if(muleAuthority.held())note("MULEPOS out of play: the groups held here are let go\n");muleAuthority.forget();muleCorrector.forget();muleSteered.clear();muleAims.forget();muleRunAt.clear();muleFollowing=0;};
        if(!cache.available||cache.gated||inEvent||!anchor.entity||!anchor.pose.available){forget();return;}
        if(anchor.entity!=mulePorter){mulePorter=anchor.entity;forget();}   // another world (a load): nothing held, nothing heard
        const auto here=mod::puppet::transform(anchor.pose).position;   // the game's axes, as the MULEs'
#ifdef MOD_FAKE_NETWORK
        auto mules=fakeHerd.mules();
#else
        auto mules=mod::enemies::readMules(*sampler,sampler->base);
#endif
        auto sample=muleSampler.select(mules,here,std::nullopt,now);
        auto plan=muleAuthority.step(config.playerId,sample,here,now);
        auto cell=[](const mod::groupmules::Cell& c){return std::to_string(c.first)+","+std::to_string(c.second);};
        for(auto& c:plan.taken)note(("MULEPOS holds group "+cell(c)+" (its porter is the nearest)\n").c_str());
        for(auto& c:plan.lost)note(("MULEPOS gives group "+cell(c)+" up to a nearer porter\n").c_str());
        for(auto& c:plan.released)note(("MULEPOS lets group "+cell(c)+" go (no MULE of it near)\n").c_str());
        if(!plan.say.empty()&&!client.nearby().empty()&&now>=muleSentAt+mod::activeTimers().groupMulesSendMs&&client.steer(plan.say,now)){muleSentAt=now;++muleSent;}   // nobody near: said to nobody
        if(plan.following.size()!=muleFollowing){muleFollowing=plan.following.size();
            std::ostringstream o;o<<"MULEPOS follows "<<muleFollowing<<" group(s) held by others:";for(auto& [c,id]:plan.following)o<<" "<<cell(c)<<" by "<<id;o<<"\n";note(o.str().c_str());}
        std::vector<mod::enemyposes::Move> steer;
        for(auto at=muleSteered.begin();at!=muleSteered.end();)if(now>at->second+mod::enemyposes::SteerHoldMs)at=muleSteered.erase(at);else ++at;
        // Out of the porter's view a copy is teleported from nearer (groupmules::hidden): the camera the HUD draws with.
        muleWantCamera=!plan.follow.empty();mod::hudmarkers::wantCamera(muleWantCamera||groupPingPress.holding());
        std::optional<mod::groupmules::View> muleView;
        {mod::hudmarkers::Camera cam;bool got=false;
#ifndef MOD_FAKE_NETWORK
            got=muleWantCamera&&mod::hudmarkers::camera(cam);
#else
            if(muleWantCamera&&fakeCamera){cam=*fakeCamera;got=true;}
#endif
            if(got)muleView=mod::groupmules::view(cam.at,cam.rot,here);}
        if(!plan.follow.empty()){++muleLooks;muleViewLooks+=muleView.has_value();}
        auto hiddenSnaps=mod::groupmules::hidden(plan,mules,muleView);
        auto moves=muleCorrector.decide(mules,plan.follow,here,now,false,&muleSteered,&steer,mod::groupmules::SnapM,mod::groupmules::SteerSnapM,&hiddenSnaps);
        for(auto& p:plan.follow)if(!(p.flags&mod::enemyposes::Fast))for(auto& m:mules)if(mod::enemies::key(m.uuid)==p.key){   // riders are each game's own
            double d=std::hypot(m.position[0]-p.position[0],m.position[1]-p.position[1],m.position[2]-p.position[2]);
            if(m.lod==2&&!m.rides&&mod::enemies::condition(m.state,m.flags)==mod::enemies::Up&&d<mod::enemyposes::MaxErrorM&&std::hypot(m.position[0]-here[0],m.position[1]-here[1],m.position[2]-here[2])>=mod::enemyposes::ReachM)muleErrors.push_back(d);
            break;}
        // The walk first: the MULE's own forced destination, a checked write and no call (mule_goal.h).
#ifndef MOD_FAKE_NETWORK
        auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
#endif
        for(auto& g:steer){
            // The walk goes to where the holder's MULE will be (groupmules.h LeadS), at a run when it runs or the copy is behind.
            auto lead=plan.lead.count(g.key)?plan.lead[g.key]:mod::groupmules::Lead{g.position,0};
            const float gait=mod::groupmules::gait(lead,g.error);g.position=lead.at;
            if(muleSteered.count(g.key)&&!muleAims.due(g.key,lead.at,now)){muleSteered[g.key]=now;++muleKept;continue;}   // still walking to the last one
#ifdef MOD_FAKE_NETWORK
            std::string why=fakeHerd.steer(g.key,g.position,gait)?std::string():std::string("the fake MULE does not walk");
#else
            auto chain=mod::mulegoal::read(*sampler,sampler->base,g.address);
            if(auto r=muleRunAt.find(g.key);r!=muleRunAt.end()&&now<=r->second+1000&&chain.pace&&*chain.pace==mod::groupmules::Run)++muleRanSeen;   // the reader took it
            auto why=mod::mulegoal::steer(*sampler,sampler->base,chain,g.from,here,g.position,!muleSteered.count(g.key),writable,poke,gait==mod::groupmules::Run?gait:-1.0f);   // a walk is the game's own choice
            if(why==mod::mulegoal::Pending)continue;   // not counted: the walk has not come round to the last one
#endif
            if(why.empty()&&gait==mod::groupmules::Run){++muleRuns;muleRunAt[g.key]=now;}
            if(why.empty()){muleSteered[g.key]=now;muleAims.wrote(g.key,lead.at,now);
                if(++muleWrites<=20||muleWrites%200==0){std::ostringstream o;o<<"MULEPOS MULE "<<std::hex<<g.key<<std::dec<<" sent walking, it was "<<g.error<<" m from the holder's, to "
                    <<g.position[0]<<","<<g.position[1]<<","<<g.position[2]<<" (writes "<<muleWrites<<", refused "<<muleRefused<<")\n";note(o.str().c_str());}}
            else{++muleRefused;++muleRefusals[why];}}
#ifndef MOD_FAKE_NETWORK
        if(!moves.empty()&&!muleMoveTried){muleMoveTried=true;try{muleMove=mod::enemyposes::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("MULEPOS teleport unavailable: ")+e.what()+"\n").c_str());}}
#endif
        for(auto& mv:moves){
            mod::enemyposes::Place p;p.position=mv.position;p.rotation=mod::enemyposes::upright(mv.heading);
#ifdef MOD_FAKE_NETWORK
            bool ok=fakeHerd.teleport(mv.key,p.position);
#else
            bool ok=muleMove&&muleMove(mv.address,p);
#endif
            ok?++muleSnaps:++muleSnapRefused;const bool unseen=hiddenSnaps.count(mv.key)!=0;if(ok&&unseen)++muleHiddenSnaps;
            std::ostringstream o;o<<"MULEPOS MULE "<<std::hex<<mv.key<<std::dec<<" teleported, it was "<<mv.error<<" m from the holder's, to "<<mv.position[0]<<","<<mv.position[1]<<","<<mv.position[2]<<(unseen?" (out of view)":"")<<(ok?"":" REFUSED")<<"\n";note(o.str().c_str());}
        if(now>=muleLogAt&&(muleAuthority.held()||muleFollowing)){
            muleLogAt=now+10000;auto& k=muleAuthority.counters();auto& c=client.counters();
            std::ostringstream o;o<<"MULEPOS holds "<<muleAuthority.held()<<" follows "<<muleFollowing<<" sent "<<c.steers<<" ("<<c.steerBytes<<" bytes) heard "<<c.steered<<" ("<<c.steeredBytes<<" bytes) walks "<<muleWrites
             <<" refused "<<muleRefused<<" teleports "<<muleSnaps<<" (out of view "<<muleHiddenSnaps<<") kept "<<muleKept<<" runs "<<muleRuns<<" (taken "<<muleRanSeen<<") camera "<<muleViewLooks<<"/"<<muleLooks
             <<" taken "<<k.taken<<" lost "<<k.lost<<" released "<<k.released;
            if(!muleErrors.empty()){std::sort(muleErrors.begin(),muleErrors.end());
                o<<" error median "<<muleErrors[muleErrors.size()/2]<<" m max "<<muleErrors.back()<<" m ("<<muleErrors.size()<<" samples)";muleErrors.clear();}
            for(auto& r:muleRefusals)o<<"; "<<r.first<<" "<<r.second;
            o<<"\n";note(o.str().c_str());}
    }
    // MULE positions (enemy_poses.h): opt-in share_enemy_positions, with share_enemies. The host's game says where the
    // MULEs near either player stand (the core's unreliable ENEMIES sample, five a second); the guest moves its own
    // MULEs there with the MULE actor's own teleport, except the ones its porter is fighting hand to hand.
    mod::enemyposes::Sampler enemyPoseSampler;mod::enemyposes::Corrector enemyPoseCorrector;
    std::function<bool(uint64_t,const mod::enemyposes::Place&)> enemyMove;bool enemyMoveTried=false;
    uint64_t enemyPoseAt=0,enemyPoseSent=0,enemyPoseMoved=0,enemyPoseRefused=0,enemyPoseSeen=0;
    // enemy_position_goal: key -> when the game's checks last let a forced destination through for that MULE.
    std::map<uint64_t,uint64_t> enemySteered;std::map<std::string,uint64_t> enemySteerRefusals;
    uint64_t enemySteerWrites=0,enemySteerRefused=0,enemySteerLogAt=0;
    // Lab only (mule_goal.h): the repeated forced destination of "mulegoto", and the watch of the goal after it.
    struct MuleGoto { bool active=false,first=true; uint64_t key=0,until=0,watchUntil=0,logAt=0,writes=0,refusals=0; mod::mulegoal::Chain chain; mod::mulegoal::Vec3 destination{}; std::string stopped; } muleGoto;
    void tickMuleGoto(uint64_t now) {
        auto& g=muleGoto;if(!g.active||!sampler)return;
        if(!config.shareEnemyPositions||now>=g.watchUntil){g.active=false;std::ostringstream o;o<<"MULEGOAL test: forced end key "<<std::hex<<g.key<<std::dec<<" writes "<<g.writes<<" refusals "<<g.refusals<<" last "<<(g.stopped.empty()?"ok":g.stopped)<<"\n";note(o.str().c_str());return;}
        mod::mulegoal::Vec3 mule{};bool placed=sampler->read(g.chain.actor+0x28,mule.data(),24);
        if(now<g.until){
            auto anchor=anchorNow();std::string why="porter or MULE position unreadable";
            if(placed&&anchor.pose.available)why=mod::mulegoal::force(*sampler,sampler->base,g.chain,mule,mod::puppet::transform(anchor.pose).position,g.destination,g.first,mod::mulegoal::nativeWritable(),mod::mulegoal::nativePoke());
            if(why.empty()){++g.writes;g.first=false;}else ++g.refusals;
            g.stopped=why;
        }
        if(now<g.logAt)return;
        g.logAt=now+mod::mulegoal::LogMs;
        auto c=mod::mulegoal::read(*sampler,sampler->base,g.chain.actor);
        std::ostringstream o;o<<"MULEGOAL test: forced watch key "<<std::hex<<g.key<<std::dec<<" phase "<<(now<g.until?"writing":"after")<<" writes "<<g.writes<<" refusals "<<g.refusals<<" last "<<(g.stopped.empty()?"ok":g.stopped)<<" at ";
        if(placed)o<<mule[0]<<","<<mule[1]<<","<<mule[2];else o<<"unreadable";
        o<<mod::mulegoal::describe(c,sampler->base)<<"\n";note(o.str().c_str());
    }
    void tickEnemyPositions(uint64_t now) {
        if(!core||!sampler||!config.shareEnemyPositions||!config.shareEnemies)return;
        if(now-enemyPoseAt<200)return;
        enemyPoseAt=now;
        if(!core->connected()||!partnerMode()){enemyPoseCorrector.forget();enemySteered.clear();return;}
        auto anchor=anchorNow();if(!anchor.pose.available)return;
        auto here=mod::puppet::transform(anchor.pose).position;
        if(config.role=="host"){
            auto mules=mod::enemies::readMules(*sampler,sampler->base);if(mules.empty())return;
            std::optional<std::array<double,3>> partner;
            if(cache.remote.visible){auto& p=cache.remote.state.position;partner=std::array<double,3>{p[0],p[2],p[1]};}   // adapter -> game axes
            auto sample=enemyPoseSampler.select(mules,here,partner,now);
            if(core->sendEnemies(sample,now)&&(++enemyPoseSent==1||enemyPoseSent%300==0)){
                std::ostringstream o;o<<"ENEMYPOS host: "<<int(sample.count)<<" MULEs near the players -> partner (sample "<<enemyPoseSent<<")\n";note(o.str().c_str());}
            return;
        }
        auto shown=core->latestEnemies(now);
        if(!shown)return;                                   // nothing fresh from the host: the MULEs are this game's own
        if(!enemyMoveTried){enemyMoveTried=true;try{enemyMove=mod::enemyposes::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("ENEMYPOS unavailable: ")+e.what()+"\n").c_str());}}
        if(!enemyMove)return;
        if(++enemyPoseSeen==1){std::ostringstream o;o<<"ENEMYPOS guest: the host's first sample, "<<int(shown->enemies.count)<<" MULEs, "<<shown->ageMs<<" ms old\n";note(o.str().c_str());}
        auto mules=mod::enemies::readMules(*sampler,sampler->base);if(mules.empty())return;
        std::vector<mod::enemyposes::Move> steer;bool goal=config.enemyPositionGoal;
        for(auto at=enemySteered.begin();at!=enemySteered.end();)if(now>at->second+mod::enemyposes::SteerHoldMs)at=enemySteered.erase(at);else ++at;
        auto moves=enemyPoseCorrector.decide(mules,&*shown,here,now,config.enemyPositionPull,goal?&enemySteered:nullptr,goal?&steer:nullptr);
        // The walk first: the MULE's own forced destination (mule_goal.h), a checked write and no call. A MULE that
        // does not walk, runs after someone or is held still refuses it and is corrected by the teleport as before.
        if(!steer.empty()){
            auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
            for(auto& g:steer){
                auto chain=mod::mulegoal::read(*sampler,sampler->base,g.address);
                bool first=!enemySteered.count(g.key);
                auto why=mod::mulegoal::steer(*sampler,sampler->base,chain,g.from,here,g.position,first,writable,poke);
                if(why==mod::mulegoal::Pending)continue;              // not counted: the walk has not come round to the last one
                if(why.empty()){
                    enemySteered[g.key]=now;
                    if(++enemySteerWrites<=20||enemySteerWrites%200==0){std::ostringstream o;o<<"ENEMYGOAL guest: MULE "<<std::hex<<g.key<<std::dec<<" sent walking, it was "<<g.error<<" m from the host's, to "
                        <<g.position[0]<<","<<g.position[1]<<","<<g.position[2]<<" (writes "<<enemySteerWrites<<", refused "<<enemySteerRefused<<")\n";note(o.str().c_str());}
                } else {++enemySteerRefused;++enemySteerRefusals[why];}
            }
        }
        if(goal&&now>=enemySteerLogAt){
            enemySteerLogAt=now+10000;
            std::ostringstream o;o<<"ENEMYGOAL guest: writes "<<enemySteerWrites<<" refused "<<enemySteerRefused<<" walking now "<<enemySteered.size()<<" teleports "<<enemyPoseCorrector.snaps();
            for(auto& r:enemySteerRefusals)o<<"; "<<r.first<<" "<<r.second;
            o<<"\n";note(o.str().c_str());
        }
        for(auto& mv:moves){
            mod::enemyposes::Place p;p.position=mv.position;p.rotation=mod::enemyposes::upright(mv.heading);
            bool ok=enemyMove(mv.address,p);uint64_t n=ok?++enemyPoseMoved:++enemyPoseRefused;
            if(mv.stuck){std::ostringstream o;o<<"ENEMYPOS guest: MULE "<<std::hex<<mv.key<<std::dec<<" stayed where it was when it was put at the host's place ("<<mv.stuck<<" in a row; it may ride): the next try waits longer\n";note(o.str().c_str());}
            if(n<=20||n%50==0){std::ostringstream o;o<<"ENEMYPOS guest: MULE "<<std::hex<<mv.key<<std::dec<<(mv.snap?" teleported":" stepped")<<", it was "<<mv.error<<" m from the host's, to "
                <<mv.position[0]<<","<<mv.position[1]<<","<<mv.position[2]<<(ok?"":" REFUSED")<<" (moved "<<enemyPoseMoved<<", refused "<<enemyPoseRefused<<")\n";note(o.str().c_str());}
        }
    }
    std::deque<std::pair<uint64_t,ds::State>> echo;
    mod::puppet::ActionCache actionCache;uint64_t animatorVtable=0;
    std::filesystem::path padCommand;bool padRunning=false,posePublished=false,poseLogged=false;
    // pad.script: a stamp-guarded script (pad.h) that replaces any running one; consumed when read.
    void tickPad() {
        if(!config.virtualPad)return;
        if(std::filesystem::exists(padCommand)) {
            auto text=readConfig(padCommand);
            if(!std::filesystem::remove(padCommand))throw std::runtime_error("cannot consume pad script");
            try {
                auto steps=mod::pad::parse(text,mod::runStamp());auto n=steps.size();
                {std::lock_guard<std::mutex> l(padShared.lock);padShared.player.load(std::move(steps));}
                padRunning=true;note(("PAD script started steps="+std::to_string(n)+"\n").c_str());
            } catch(const std::exception& e) {note((std::string("PAD script refused: ")+e.what()+"\n").c_str());}
        }
        if(padRunning) {bool done,failed;std::string why;{std::lock_guard<std::mutex> l(padShared.lock);done=padShared.player.done();failed=padShared.player.failed();why=padShared.player.failure();}
            if(done&&failed){padRunning=false;note(("PAD script FAILED: "+why+" (UI state: "+(uiWatch.text().empty()?"not read":uiWatch.text())+")\n").c_str());}
            else if(done){padRunning=false;note("PAD script finished\n");}}
    }
    // ui.h: which screen the game shows, read-only. A line per change while scripted input is on (virtual_pad) or after
    // `puppet.ui on`; `puppet.ui state` writes the line now, `puppet.ui dump` the candidate memory for the highlighted
    // entry. A running script's waitui step is answered here.
    std::filesystem::path uiCommand;mod::ui::Watch uiWatch;bool uiOn=false;
    void tickUi() {
        bool force=false,dump=false;auto now=mod::nowMs();
        if(commandWaiting(uiCommand)) {
            auto text=takeCommand(uiCommand,"ui");auto stamp=" "+mod::runStamp()+"\n";
            if(text=="on"+stamp)uiOn=true;else if(text=="off"+stamp)uiOn=false;
            else if(text=="state"+stamp)force=true;else if(text=="dump"+stamp)dump=true;
            else note("UI command refused (on, off, state, dump)\n");
        }
        std::string wanted;
        if(padRunning){std::lock_guard<std::mutex> l(padShared.lock);if(auto w=padShared.player.waiting(now))wanted=*w;}
        if(!sampler){if(force||dump)note("UI state: unknown (no reader in this mode)\n");return;}
        if(!force&&!dump&&wanted.empty()&&(!(uiOn||config.virtualPad)||!uiWatch.due(now)))return;
        auto state=mod::ui::read(*sampler,sampler->base,cache.available);
        if(uiWatch.changed(state,now)||force)note(("UI state: "+uiWatch.text()+"\n").c_str());
        if(dump)for(auto& row:mod::ui::dump(*sampler,sampler->base,cache.available))note((row+"\n").c_str());
        if(!wanted.empty()&&mod::ui::matches(state,wanted)){
            {std::lock_guard<std::mutex> l(padShared.lock);padShared.player.met(mod::nowMs());}
            note(("PAD waitui met: "+wanted+"\n").c_str());
        }
    }
    // One line per change, so an outside driver can wait for gameplay by reading the log.
    void notePose() {
        if(!game||(poseLogged&&posePublished==poseAvailable))return;
        poseLogged=true;posePublished=poseAvailable;
        note((std::string("POSE ")+(poseAvailable?"available":"unavailable")+" reason="+poseReason+"\n").c_str());
    }
    Cache cache;std::unique_ptr<ds::StateProvider> provider;std::unique_ptr<ds::Core> core;
    uint64_t sent=0,received=0,dropped=0,wrongAccepted=0,buildRefused=0,versionRefused=0,sessionRefused=0;
    uint64_t animationSent=0,animationShown=0;bool animationNoted=false;
    bool paired=false,failed=false;std::string failure;uint64_t startedAt=0;std::vector<double> errors;
#ifdef MOD_FAKE_NETWORK
    std::deque<ds::Bytes> outgoing;
#endif
#ifdef _WIN32
    HANDLE log=INVALID_HANDLE_VALUE,presenceLog=INVALID_HANDLE_VALUE;bool wsa=false;
#else
    int log=-1,presenceLog=-1;
#endif
    struct Pending {uint64_t receivedUs;uint64_t due;std::vector<uint8_t> b;size_t size;};std::vector<Pending> pending;mod::link::Profile linkProfile;uint64_t linkLost=0;uint32_t notedDelay=120;
    // The shared command path (commands.h): a command for one of the mod's command files comes from the debug menu's
    // inbox first, else from the file a test driver wrote; the handler parses both the same way. what: the
    // handler's name, given where a file that cannot be removed must stop the mod (it would be read again every tick).
    mod::commands::Inbox commandInbox;
    bool commandWaiting(const std::filesystem::path& file){
        return !file.empty()&&(commandInbox.pending(file.filename().string())||std::filesystem::exists(file));
    }
    std::string peekCommand(const std::filesystem::path& file){
        if(auto text=commandInbox.peek(file.filename().string()))return *text;
        return readConfig(file);
    }
    std::string takeCommand(const std::filesystem::path& file,const char* what=nullptr){
        if(auto text=commandInbox.take(file.filename().string()))return *text;
        auto text=readConfig(file);
        if(!std::filesystem::remove(file)&&what)throw std::runtime_error(std::string("cannot consume ")+what+" command");
        return text;
    }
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
            featHost=std::make_unique<mod::hotload::Host>(*featLoader,*featMemory,std::move(s),cargoCommand.parent_path(),mod::runStamp());
        }
        return featHost->command(verbArgs);
    }
#endif
    void note(const char* s) {
        menuEcho(s);
        diagnostic.Line(s);
        if(!std::strncmp(s,"LINK",4)||!std::strncmp(s,"STATE",5)||!std::strncmp(s,"POSE",4)||!std::strncmp(s,"HANDSHAKE",9))diagnostic.Flight(s);
        std::cerr<<"mod: "<<s<<'\n';
#ifdef _WIN32
        OutputDebugStringA(s);if(log!=INVALID_HANDLE_VALUE) {DWORD n=0;auto len=DWORD(strlen(s));if(!WriteFile(log,s,len,&n,nullptr)||n!=len||!FlushFileBuffers(log)) throw std::runtime_error("mod log write failure");}
#else
        if(log!=-1 && write(log,s,strlen(s))!=static_cast<ssize_t>(strlen(s))) throw std::runtime_error("mod log write failure");
#endif
    }
    // Group play (config without `peer`): there is no partner. The two-player core still runs, but nothing it asks to
    // send leaves this process, by the direct socket (never opened, see init) or the test queue.
    bool noPartner() const {
#ifdef MOD_MUTANT_GROUP_SENDS
        return false;
#else
        return config.group;
#endif
    }
    void send(const ds::Bytes& input) override {
        auto clock=mod::nowUs();
        if(input[6]==uint8_t(ds::Kind::Presence)) {
            if(lastPresence)sendInterval.add(clock-lastPresence);
            lastPresence=clock;
            sampleAge.add((clock/1000-cache.sampledAt)*1000);
            if(input[60]&ds::Teleport)cache.stickyTeleport=false;   // the jump has been sent
        }
        if(input[6]==uint8_t(ds::Kind::Ping)) {
            ++pingSent;lastPing=clock/1000-startedAt;if(pingSent==1)firstPing=lastPing;
        }
        auto b=input;std::copy(mod::WireBuild.begin(),mod::WireBuild.end(),b.begin()+16);
        if(config.fault=="build") b[12]^=1;
        if(config.fault=="version") b[4]=2;
        if(config.fault=="session") b[32]^=128;
        checksum(b);
        if(noPartner())return;   // the bookkeeping above still runs (a jump flag is not kept for ever)
        #ifdef MOD_FAKE_NETWORK
        if(outgoing.size()<256) {outgoing.push_back(b);++sent;} else ++dropped;
#else
        auto n=sendto(socket,reinterpret_cast<const char*>(b.data()),b.size(),0,reinterpret_cast<sockaddr*>(&peer),sizeof(peer));
        if(n==static_cast<int>(b.size())) ++sent;else ++dropped;
#endif
    }
    // ANIMATION (core.h): the one longer packet, with the same identity rewrite.
    void sendLong(const std::vector<uint8_t>& input) override {
        if(input.size()<ds::WireSize||noPartner())return;
        auto b=input;std::copy(mod::WireBuild.begin(),mod::WireBuild.end(),b.begin()+16);checksum(b.data(),b.size());
#ifndef MOD_FAKE_NETWORK
        auto n=sendto(socket,reinterpret_cast<const char*>(b.data()),int(b.size()),0,reinterpret_cast<sockaddr*>(&peer),sizeof(peer));
        if(n==static_cast<int>(b.size())) {++sent;++animationSent;} else ++dropped;
#endif
    }
    void accept(Pending p,uint64_t now) {
        uint64_t incomingSession=0;for(unsigned i=0;i<8;++i) incomingSession|=uint64_t(p.b[32+i])<<(8*i);
        bool badBuild=!std::equal(mod::WireBuild.begin(),mod::WireBuild.end(),p.b.begin()+16);
#ifndef MOD_MUTANT_BUILD
        if(badBuild) {++buildRefused;++dropped;return;}
#endif
        // Validate the full adapter identity first, then translate to the unchanged core pin.
        // Preserve original checksum failures: only rewrite identity on checksum-valid frames.
        auto check=p.b;checksum(check.data(),check.size());
        bool checksumOK=std::equal(check.begin()+120,check.begin()+124,p.b.begin()+120);
        if(checksumOK) {std::copy(ds::ModBuild.begin(),ds::ModBuild.end(),p.b.begin()+16);checksum(p.b.data(),p.b.size());}
        auto before=core->accepted();
        auto e=core->receive(p.b.data(),p.size,now);
        if(e==ds::Error::Progress&&!progressRefusalNoted){progressRefusalNoted=true;note("HANDSHAKE refused: story progress mismatch (progress_mismatch=refuse on one peer)\n");}
        noteHandshake();
        deliveryLateness.add((now-p.due)*1000);
        if(core->accepted()>before && !unappliedReceive)unappliedReceive=p.receivedUs;
        if(e==ds::Error::None && p.b[6]==uint8_t(ds::Kind::Pong)) {
            measuredRtt=core->rttMs();
            ++pongReceived;lastPong=now-startedAt;if(pongReceived==1)firstPong=lastPong;
        }
        if(e!=ds::Error::None) {
            ++dropped;if(e==ds::Error::Build)++buildRefused;if(e==ds::Error::Version)++versionRefused;if(e==ds::Error::Session)++sessionRefused;
        } else if(badBuild || p.b[12]!=uint8_t(ds::GameBuild) || p.b[4]!=1 || incomingSession!=config.session) ++wrongAccepted;
        paired|=core->connected();
    }
    void loop() {
        try {
            mod::Cadence cadence(2000);
            while(running) {
                {std::unique_lock<std::timed_mutex> guard(mutex,std::chrono::seconds(5));
                if(!guard.owns_lock()){
#ifndef MOD_MUTANT_NO_STALL_REPORT
                    if(!stallNoted){stallNoted=true;std::string m=std::string("STALL the game thread has held the mod for over 5 s in '")+stage.load()+"'; the mod has stopped\n";try{note(m.c_str());}catch(...){}}
#endif
                    continue;
                }
                auto clock=mod::nowUs();auto now=clock/1000;
                watchRing(clock);
                if(lastNetwork)networkTick.add(clock-lastNetwork);
                lastNetwork=clock;
                #ifndef MOD_FAKE_NETWORK
                for(unsigned budget=0;budget<64&&!config.group;++budget) {   // group play: no direct socket to read
                    sockaddr_in source{};
#ifdef _WIN32
                    int size=sizeof(source);
#else
                    socklen_t size=sizeof(source);
#endif
                    // Oversize datagrams must never be silently truncated to WireSize.
                    char raw[2048];int n=recvfrom(socket,raw,sizeof(raw),0,reinterpret_cast<sockaddr*>(&source),&size);
                    if(n<0) {
#ifdef _WIN32
                        int e=WSAGetLastError();if(e==WSAEWOULDBLOCK) break;
                        // A peer may not have bound yet; ICMP port-unreachable is transient.
                        if(e==WSAECONNRESET) {++dropped;break;}
                        if(e==WSAEMSGSIZE) {++dropped;continue;}
#else
                        if(errno==EAGAIN||errno==EWOULDBLOCK) break;
#endif
                        throw std::runtime_error("UDP receive failed");
                    }
                    ++received;
                    bool longKind=n>int(ds::WireSize)&&n<=int(ds::AnimationWireMax)&&(uint8_t(raw[6])==uint8_t(ds::Kind::Animation)||uint8_t(raw[6])==uint8_t(ds::Kind::Enemies));
                    bool fromPeer=source.sin_addr.s_addr==peer.sin_addr.s_addr&&source.sin_port==peer.sin_port;
                    // The checkpoint's datagrams (story.h) are not the core's: they carry their own secret and nonce.
                    if(fromPeer&&n>=13&&!std::memcmp(raw,"DSS1",4)&&(storyHost||storyFetch)){storyDatagram(std::string(raw,size_t(n)));continue;}
                    if((n!=int(ds::WireSize)&&!longKind)||!fromPeer) {++dropped;continue;}
                    std::vector<uint8_t> b(raw,raw+n);
                    auto fate=mod::link::fate(linkProfile,config.impairment,received,b[6]==uint8_t(ds::Kind::Presence));
                    if(fate.lost) {if(++linkLost%100==0){std::ostringstream o;o<<"LINK "<<config.link<<" lost "<<linkLost<<" of "<<received<<" received\n";note(o.str().c_str());}continue;}
                    uint64_t delay=fate.delayMs;
                    if(pending.size()>=256) {++dropped;continue;}
                    pending.push_back({mod::nowUs(),now+delay,b,size_t(n)});
                }
                #endif
                for(size_t i=0;i<pending.size();) if(pending[i].due<=now) {auto p=pending[i];pending.erase(pending.begin()+i);accept(p,now);} else ++i;
                storyPoll(now);
                core->tick(now);paired|=core->connected();
                // SEAM (others.h): the transport for other players is polled here, under this lock, and feeds
                // othersEntered / othersLeft / othersReceived; then their sessions tick like the partner's.
                relayPoll(now);
                if(others)others->tick(now);}
                cadence.wait();
            }
        } catch(const std::exception& e) {std::lock_guard<std::timed_mutex> guard(mutex);failed=true;failure=e.what();try{note(failure.c_str());}catch(...){}running=false;}
    }
    void init(const std::filesystem::path& path) {
        modFolder=path.parent_path();
        config=mod::parseConfig(readConfig(path));mod::setFastTimers(config.testFastTimers);config.link=mod::link::chosen(config.link,std::getenv("COOP_LINK"));mod::link::profile(config.link,linkProfile);
#if defined(COOP_TEST_HOT_RELOAD) && !defined(COOP_RELEASE) && !defined(NDEBUG)
        if(auto* flag=std::getenv("COOP_MOD_HOT_RELOAD");flag&&std::string(flag)=="1")
            if(auto* why=mod::reload::unsupported(config))throw std::runtime_error(why);
#endif
        diagnostic.Bind(diagnosticHost);
        if(!diagnostic.Open(diag::DefaultLogsDir(),"game",config.maxLogMb))
            std::cerr<<"mod: player diagnostic log unavailable\n";
        cache.progressReady=config.provider!="game";
        if(config.logging) {
#ifdef _WIN32
            auto filename=path.parent_path()/("mod-"+mod::runStamp()+".log");safePath(filename);
            log=CreateFileW(filename.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(log==INVALID_HANDLE_VALUE) throw std::runtime_error("cannot exclusively create instance mod log");
#else
            auto filename=path.parent_path()/("mod-"+mod::runStamp()+".log");safePath(filename);log=open(filename.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);if(log==-1)throw std::runtime_error("cannot create mod log");
#endif
        }
        if(mod::fastTimersEnabled())note("TEST-ONLY test_fast_timers enabled\n");
        routeStart();   // a bad challenge string refuses the start with its reason
        jobStart();     // so does a job in the config that cannot be loaded
        strandboxStart();
        if(config.discovery) {
            discovery=std::make_unique<mod::discovery::Worker>(path,config.discoveryOptions);
            note("read-only discovery worker started; no provider, network or game calls\n");
            return;
        }
        if(config.provider=="game") {
            // Real failures (cannot create the log, hash mismatch, signature scan failure) throw and refuse startup.
            // An unavailable pose (main menu, loading) is NORMAL: presence stays gated until a pose is available.
            openPresenceLog(path);
            sampler=openSampler();stages.sampler=sampler.get();
            // The MULE manager's actor pool (mulepool.h): written now or never, before the game builds the manager.
            {const unsigned want=config.muleActorPool?config.muleActorPool:(config.puppetProbe||config.strandbox)?512u:256u;uint32_t wrote=256;
             const auto why=mod::mulepool::install(*sampler,want,wrote);
             note(why.empty()?("MULEPOOL actor pool "+std::to_string(wrote)+(wrote!=256?" (patched at start-up; the game's registry bounds it to "+std::to_string(mod::mulepool::Max)+")":" (the game's)")+"\n").c_str()
                             :("MULEPOOL actor pool left at 256: "+why+"\n").c_str());}
            vehicleCommand=path.parent_path()/"puppet.vehicle";storyFolder=path.parent_path();storyCommand=path.parent_path()/"puppet.story";
            vehicleMonitor=std::make_unique<mod::vehicle::Monitor>(*sampler);
            environmentCommand=path.parent_path()/"puppet.environment";
            environmentReader=std::make_unique<mod::environment::Reader>(*sampler);
            if(config.shareEnvironment!="off") {
                std::function<void(float,float)> setter;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                auto address=environmentReader->setterAddress();
                setter=[address](float hour,float seconds){reinterpret_cast<void(*)(float,float)>(address)(hour,seconds);};
#endif
                // "rain" shares the host's rain only: the guest never applies the host's hour (the time setter can
                // advance the day counter, and the game shows no change of light; STATUS.md).
                if(config.shareEnvironment=="host")environmentSync=std::make_unique<mod::environment::Sync>(*sampler,std::move(setter));
                environmentSend=true;
                note(config.shareEnvironment=="host"?"ENVIRONMENT host sync enabled: time, and the host's rain (weather.h)\n":"ENVIRONMENT rain sharing enabled (no time)\n");
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                if(config.role=="guest"||config.role=="client") {
                    try{auto api=mod::weather::nativeApi(*sampler);auto* reader=environmentReader.get();
                        api.conditionAt=[reader](const std::array<double,3>& at)->std::optional<float>{
                            auto o=reader->read(at);if(!o.weatherAvailable||!std::isfinite(o.rainFromMap))return std::nullopt;return o.rainFromMap;};
                        weatherShare=std::make_unique<mod::weather::Share>(std::move(api),[this](const std::string& row){note(row.c_str());});}
                    catch(const std::exception& e){note((std::string("WEATHER unavailable: ")+e.what()+"\n").c_str());}
                }
#endif
            }
            if(config.gameThread) {
#ifdef MOD_FAKE_NETWORK
                const auto sites=mod::dispatch::FixtureSites;
                fake->dispatchSites(sites);
#else
                const auto sites=mod::dispatch::PinnedSites;
#endif
                mod::dispatch::validateSites(*sampler,sites);gameGate=mod::dispatch::Gate(sites.framePattern+16);dispatchVerified=true;
            }
            if(config.puppetProbe) {
                puppetCommand=path.parent_path()/"puppet.spawn";
#ifdef MOD_FAKE_NETWORK
                mod::puppet::Api api;
                api.local=[this]{return anchorNow();};
                api.read=[this](uint64_t e){return mod::puppet::readEntityPose(*sampler,e);};
                api.canCreate=[](uint64_t){return true;};
                api.resource=[this](uint64_t){return fake->base+0x9000;};
                api.create=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0x8000,t.position.data(),t.rotation.data());return fake->base+0x8000;};
                api.place=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0x8000,t.position.data(),t.rotation.data());};
                api.remove=[this](uint64_t){fake->mutate([&]{fake->blocked=fake->base+0x80c8;});};
#else
                auto api=mod::puppet::nativeApi(*sampler);
#ifdef MOD_PUPPET_DOUBLE_RESOURCE
                // Experiment builds only: create from the resident double's resource, which has no player controller.
                {auto getResource=api.resource;auto* sp=&*sampler;uint64_t camera=sampler->base+0x3d198e8,akukan=sampler->base+0x3d7de48;
                 api.resource=[getResource,sp,camera,akukan](uint64_t porter){auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d?getResource(d):0;};
                 api.canCreate=[](uint64_t r){return r!=0;};}
#endif
#endif
                puppet=std::make_unique<mod::puppet::Probe>(std::move(api),[this](const std::string& row){note(row.c_str());});
                twinCommand=path.parent_path()/"puppet.double";cargoCommand=path.parent_path()/"puppet.cargo";bodyCommand=path.parent_path()/"puppet.body";gearCommand=path.parent_path()/"puppet.gear";
                markerCommand=path.parent_path()/"puppet.marker";rideCommand=path.parent_path()/"puppet.ride";helpCommand=path.parent_path()/"puppet.help";rosterCommand=path.parent_path()/"puppet.roster";spectateCommand=path.parent_path()/"puppet.spectate";mapCommand=path.parent_path()/"puppet.map";pinsCommand=path.parent_path()/"puppet.pins";chatCommand=path.parent_path()/"puppet.chat";
#ifdef MOD_FAKE_NETWORK
                // Fake tree: player entity 0x6000 -> CameraEntity 0xa000 -> parked double 0xa800.
                fake->mutate([&]{auto B=fake->base;fake->put<uint64_t>(0x6078,B+0xa000);
                    fake->put<uint64_t>(0xa000,B+0xff00);fake->put<uint64_t>(0xa070,B+0x6000);fake->put<uint64_t>(0xa078,B+0xa800);
                    fake->put<uint64_t>(0xa800,B+0xff10);fake->put<uint64_t>(0xa870,B+0xa000);fake->put<uint64_t>(0xa888,mod::puppet::FlagSleeping|0x551);
                    const double camOrigin[3]{0,0,1.6},origin[3]{};const float identity[9]{1,0,0,0,1,0,0,0,1};
                    memcpy(fake->data.data()+0xa0c8,camOrigin,24);memcpy(fake->data.data()+0xa0e0,identity,36);
                    memcpy(fake->data.data()+0xa8c8,origin,24);memcpy(fake->data.data()+0xa8e0,identity,36);});
                mod::puppet::DoubleApi twinApi;
                twinApi.local=[this]{return anchorNow();};
                twinApi.find=[this](uint64_t p){return mod::puppet::findDouble(*sampler,p,fake->base+0xff00,fake->base+0xff10);};
                twinApi.flags=[this](uint64_t e){return mod::puppet::readFlags(*sampler,e);};
                twinApi.read=[this](uint64_t e){return mod::puppet::readEntityPose(*sampler,e);};
                auto flag=[this](uint64_t bit,bool on){fake->mutate([&]{uint64_t f=0;memcpy(&f,fake->data.data()+0xa888,8);fake->put<uint64_t>(0xa888,on?f|bit:f&~bit);});};
                twinApi.sleep=[flag](uint64_t,bool b){flag(mod::puppet::FlagSleeping,b);};
                twinApi.visible=[flag](uint64_t,bool b){flag(mod::puppet::FlagVisible,b);};
                twinApi.place=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0xa800,t.position.data(),t.rotation.data());};
                twinApi.anchor=[this](uint64_t,const mod::puppet::Transform& t){fake->mutate([&]{memcpy(fake->data.data()+0xab58,&t,60);});};
                twinApi.animate=[](uint64_t,double,uint32_t){};
                twinApi.upgrade=[](uint64_t,uint64_t){return uint64_t(0);};twinApi.downgrade=[](uint64_t,uint64_t){};
                twinApi.effects=[](uint64_t,bool){};
#else
                auto twinApi=mod::puppet::nativeDoubleApi(*sampler);
#ifdef _WIN32
                {   // the creation-callback guard (guard_win.h), once the call site is known to be the one read
                    const uint8_t want[8]={0xff,0xd0,0xb0,0x01,0x48,0x83,0xc4,0x28};uint8_t got[8]{};   // call rax; mov al,1; add rsp,0x28
                    if(sampler->read(sampler->base+0x22bdf18,got,8)&&!std::memcmp(got,want,8)){{uint64_t size=0;for(auto& sec:sampler->sections)size=std::max(size,sec.address+sec.size-sampler->base);if(size)mod::guard::imageSize.store(size);}
                        mod::guard::install(sampler->base);note("GUARD creation callback guard installed\n");}
                    else note("GUARD not installed: the call site differs\n");
                }
#endif
                cargoCreate=mod::puppet::nativeCargoCreate(*sampler);cargoGive=mod::puppet::nativeCargoGive(*sampler);cargoDelete=mod::puppet::nativeCargoDelete(*sampler);construct=mod::puppet::nativeConstruct(*sampler);try{constructRequest=mod::puppet::nativeConstructRequest(*sampler);}catch(const std::exception& e){note((std::string("CONSTRUCT request unavailable: ")+e.what()+"\n").c_str());}partToggle=mod::puppet::nativePartToggle(*sampler);unconstruct=mod::puppet::nativeRemoveConstructions(*sampler);
                gameEvent=mod::puppet::nativeGameEvent(*sampler);
                if(config.autoContinue){continueLastSave=mod::puppet::nativeContinueLastSave(*sampler);autoContinue=mod::AutoContinue(true);}
                body=std::make_unique<mod::body::Probe>(mod::body::nativeApi(*sampler),sampler->base+0x3d7de48,[this](const std::string& row){note(row.c_str());});
#endif
#ifdef MOD_FAKE_NETWORK
                {
                    // Own body in the fake world: made at 0xc800 (the double's class), visible and awake, as the game makes it.
                    mod::puppet::OwnBodyApi oa;
                    oa.resource=[this](uint64_t porter){return mod::puppet::findDouble(*sampler,porter,fake->base+0xff00,fake->base+0xff10)?fake->base+0x9000:0;};
                    oa.create=[this](uint64_t,const mod::puppet::Transform& t){fake->mutate([&]{fake->put<uint64_t>(0xc800,fake->base+0xff10);
                        fake->put<uint64_t>(0xc888,mod::puppet::FlagVisible|0x453);});fake->setEntityPose(0xc800,t.position.data(),t.rotation.data());return fake->base+0xc800;};
                    oa.alive=[this](uint64_t b){uint64_t v=0;return sampler->read(b,&v,8)&&v==fake->base+0xff10;};
                    oa.park=[this](uint64_t){fake->mutate([&]{uint64_t f=0;memcpy(&f,fake->data.data()+0xc888,8);fake->put<uint64_t>(0xc888,(f|mod::puppet::FlagSleeping)&~uint64_t(mod::puppet::FlagVisible));});};
                    oa.dress=[](uint64_t){return true;};oa.remove=[this](uint64_t){fake->mutate([&]{fake->put<uint64_t>(0xc800,0);});};
                    own=std::make_unique<mod::puppet::OwnBody>(std::move(oa),[this](const std::string& row){note(row.c_str());});
                    mod::puppet::DoubleApi oapi=twinApi;oapi.find=[this](uint64_t){return ownEntity;};
                    auto flag=[this](uint64_t bit,bool on){fake->mutate([&]{uint64_t f=0;memcpy(&f,fake->data.data()+0xc888,8);fake->put<uint64_t>(0xc888,on?f|bit:f&~bit);});};
                    oapi.sleep=[flag](uint64_t,bool b){flag(mod::puppet::FlagSleeping,b);};oapi.visible=[flag](uint64_t,bool b){flag(mod::puppet::FlagVisible,b);};
                    oapi.place=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0xc800,t.position.data(),t.rotation.data());};
                    ownTwin=std::make_unique<mod::puppet::Double>(std::move(oapi),[this](const std::string& row){note(row.c_str());});
                }
                gameEvent=[this]{return fakeEvent.load();};
                // The other players' bodies in the fake world (others.h): up to eight entities of the double's class in
                // 0xd000..0xefff, each made visible and awake as the game makes one, driven through the same calls.
                bodyParts=[this,twinApi]{
                    constexpr size_t First=0xd000,Each=0x400,Count=8;
                    mod::others::BodyParts p;auto at=[this](uint64_t e){return size_t(e-fake->base);};
                    auto flag=[this,at](uint64_t e,uint64_t bit,bool on){fake->mutate([&]{uint64_t f=0;memcpy(&f,fake->data.data()+at(e)+0x88,8);fake->put<uint64_t>(at(e)+0x88,on?f|bit:f&~bit);});};
                    p.own.resource=[this](uint64_t porter){return mod::puppet::findDouble(*sampler,porter,fake->base+0xff00,fake->base+0xff10)?fake->base+0x9000:0;};
                    p.own.create=[this](uint64_t,const mod::puppet::Transform& t)->uint64_t{
                        size_t slot=0;bool found=false;
                        fake->mutate([&]{for(size_t i=0;i<Count&&!found;++i){uint64_t v=0;memcpy(&v,fake->data.data()+First+i*Each,8);if(!v){slot=First+i*Each;found=true;}}
                            if(found){fake->put<uint64_t>(slot,fake->base+0xff10);fake->put<uint64_t>(slot+0x88,mod::puppet::FlagVisible|0x453);}});
                        if(!found)return 0;
                        fake->setEntityPose(slot,t.position.data(),t.rotation.data());return fake->base+slot;};
                    p.own.alive=[this](uint64_t b){uint64_t v=0;return sampler->read(b,&v,8)&&v==fake->base+0xff10;};
                    p.own.park=[flag](uint64_t b){flag(b,mod::puppet::FlagVisible,false);flag(b,mod::puppet::FlagSleeping,true);};
                    p.own.dress=[](uint64_t){return true;};
                    p.own.remove=[this,at](uint64_t b){
                        // A body removed while gear copies still hang on it (others.h, undress: they come off first).
                        for(auto& [id,x]:fakePieces)if(x.parent==b)++fakeOrphaned;
                        fake->mutate([&]{fake->put<uint64_t>(at(b),0);});};
                    p.drive=twinApi;
                    p.drive.sleep=[flag](uint64_t e,bool b){flag(e,mod::puppet::FlagSleeping,b);};
                    p.drive.visible=[flag](uint64_t e,bool b){flag(e,mod::puppet::FlagVisible,b);};
                    p.drive.place=[this,at](uint64_t e,const mod::puppet::Transform& t){fake->setEntityPose(at(e),t.position.data(),t.rotation.data());};
                    p.drive.anchor=[this,at](uint64_t e,const mod::puppet::Transform& t){fake->mutate([&]{memcpy(fake->data.data()+at(e)+0x358,&t,60);});
                        if(!fakePhotoMode.load())fake->setEntityPose(at(e),t.position.data(),t.rotation.data());};
                    p.drive.animate=[this](uint64_t e,double,uint32_t actions){fakeOtherActions[e]=actions;};
                    return p;};
                otherBodies=std::make_unique<mod::others::Bodies>([this](uint64_t){
                    return std::make_unique<mod::others::Body>(bodyParts(),[this](const std::string& row){note(("OTHERS "+row).c_str());});});
                // The fake engine's side of gear.h: a piece is a row in a table, with its parent, helper and visibility.
                {mod::gear::Api api;
                 api.resource=[](uint64_t e){return e;};
                 api.create=[this](uint64_t,const mod::puppet::Transform&)->uint64_t{fakePieces[fakePieceNext+=0x40]={};return fakePieceNext;};
                 api.attach=[this](uint64_t e,uint64_t parent,const std::string& helper){auto& x=fakePieces.at(e);x.parent=parent;x.helper=helper;};
                 api.visible=[this](uint64_t e,bool on){auto it=fakePieces.find(e);if(it!=fakePieces.end())it->second.visible=on;};
                 api.remove=[this](uint64_t e){fakePieces.erase(e);};
                 api.alive=[this](uint64_t e){return fakePieces.count(e)!=0;};
                 gearOn=config.partnerGear;makeGears(std::move(api));}
#endif
#if defined(MOD_PUPPET_DOUBLE_RESOURCE) && !defined(MOD_FAKE_NETWORK)
                // Experiment builds only: once the probe has created our own body, the double backend drives it
                // instead of the game's resident double.
                {auto origFind=twinApi.find;twinApi.find=[this,origFind](uint64_t player){return ownedBody?ownedBody:origFind(player);};
                 parkSleep=twinApi.sleep;parkVisible=twinApi.visible;}
#endif
                twin=std::make_unique<mod::puppet::Double>(std::move(twinApi),[this](const std::string& row){note(row.c_str());});
                twin->walk(true);   // borrow the porter's animation network so the partner walks (game_offsets.md)
                // Join at host, join_move native: the game's player teleport, once per session (join.h). Code checked here.
                if(config.joinAtHost&&config.joinMove=="native") {
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                    mod::join::MoveApi move;auto* sp=&*sampler;auto vehicles=std::make_shared<mod::vehicle::Reader>(*sampler);
                    move.porter=[sp]{return mod::join::readPorter(*sp);};
                    move.gameplay=[this,sp]{(void)sp;auto a=anchorNow();
                        return provider&&!provider->isInCutsceneOrLoading()&&gameEvent&&!gameEvent()&&a.entity&&twin&&!doubleBusy(a.entity);};
                    move.riding=[vehicles]()->std::optional<bool>{auto o=vehicles->read(mod::nowUs());if(!o.available||!o.coherent)return std::nullopt;return o.riding;};
                    move.teleport=mod::join::nativeTeleport(*sampler);
                    joinMover=std::make_unique<mod::join::Mover>(std::move(move));note("JOIN native move armed: code identity verified\n");
#else
                    note("JOIN native move unavailable in this build; join_move native logs only\n");
#endif
                }
#ifndef MOD_FAKE_NETWORK
                {
                    auto made=mod::puppet::nativeApi(*sampler);auto driver=mod::puppet::nativeDoubleApi(*sampler,true);
                    auto* sp=&*sampler;uint64_t camera=sampler->base+0x3d198e8,akukan=sampler->base+0x3d7de48;
                    mod::puppet::OwnBodyApi oa;auto resourceOf=made.resource;
                    oa.resource=[resourceOf,sp,camera,akukan](uint64_t porter){auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d?resourceOf(d):0;};
                    oa.create=made.create;oa.remove=made.remove;
                    oa.alive=[sp,akukan](uint64_t b){uint64_t v=0;return sp->read(b,&v,8)&&v==akukan;};
                    auto hide=driver.visible;auto rest=driver.sleep;oa.park=[hide,rest](uint64_t b){hide(b,false);rest(b,true);};
                    oa.dress=mod::puppet::nativeDress(*sampler,[this]{return dressMask;},[this](const std::string& row){note(row.c_str());});
                    oa.ready=[sp](uint64_t porter){return mod::puppet::wornParts(*sp,porter,sp->base+0x3cf2b18)>1;};   // dressed by the game
                    own=std::make_unique<mod::puppet::OwnBody>(std::move(oa),[this](const std::string& row){note(row.c_str());});
                    driver.find=[this](uint64_t){return ownEntity;};
                    ownTwin=std::make_unique<mod::puppet::Double>(std::move(driver),[this](const std::string& row){note(row.c_str());});
                    ownTwin->walk(true);
                    // One more Sam, made like the body above and driven by a backend of its own (others.h).
                    bodyParts=[this,sp,camera,akukan]{
                        mod::others::BodyParts p;auto made=mod::puppet::nativeApi(*sp);p.drive=mod::puppet::nativeDoubleApi(*sp,true);
                        auto resourceOf=made.resource;
                        p.own.resource=[resourceOf,sp,camera,akukan](uint64_t porter){auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d?resourceOf(d):0;};
                        p.own.create=made.create;p.own.remove=made.remove;
                        p.own.alive=[sp,akukan](uint64_t b){uint64_t v=0;return sp->read(b,&v,8)&&v==akukan;};
                        auto hide=p.drive.visible;auto rest=p.drive.sleep;p.own.park=[hide,rest](uint64_t b){hide(b,false);rest(b,true);};
                        p.own.dress=mod::puppet::nativeDress(*sp,[this]{return dressMask;},[this](const std::string& row){note(row.c_str());});
                        p.own.ready=[sp](uint64_t porter){return mod::puppet::wornParts(*sp,porter,sp->base+0x3cf2b18)>1;};
                        // As for the partner's body: its inventory component kept quiet, and updated in this porter's group.
                        struct Kept{uint64_t quietBody=0,quietComponent=0,linkedBody=0,linkedTo=0;};auto kept=std::make_shared<Kept>();
                        p.settle=[this,kept](uint64_t body,uint64_t porter,uint64_t now){
                            quietInventoryOf(body,now,kept->quietBody,kept->quietComponent);
                            if(config.bodyUpdateLink&&porter&&(kept->linkedBody!=body||kept->linkedTo!=porter)){kept->linkedBody=body;kept->linkedTo=porter;joinUpdateGroup(body,porter);}};
                        return p;};
                    auto bodiesNamed=[this](const char* label){return std::make_unique<mod::others::Bodies>([this,label](uint64_t){
                        return std::make_unique<mod::others::Body>(bodyParts(),[this,label](const std::string& row){note((std::string(label)+row).c_str());});});};
                    crowdBodies=bodiesNamed("CROWD ");otherBodies=bodiesNamed("OTHERS ");
                    gearOn=config.partnerGear;
                    makeGears(mod::gear::nativeApi(*sampler));
                }
#endif
                // The partner shown from the start (config partner), as the puppet.double command would; the Double
                // backends wait for a porter and a partner before they borrow or drive anything.
                if(config.partner=="own"&&own&&ownTwin){twinMode=TwinMode::Own;ownTwin->enable();twin->enable();note("DOUBLE start mode own (config)\n");}
                else if(config.partner!="off"){twinMode=TwinMode::Peer;twin->enable();note("DOUBLE start mode peer (config)\n");}
            }
            presence=std::make_unique<mod::PresenceLog>([this](const std::string& line){return writePresence(line);},uint64_t(config.presenceLogMaxMiB)*1024*1024,[this](const char* s){note(s);});
            auto* raw=sampler.get();
            auto g=std::make_unique<mod::GameProvider>([raw]{return mod::PoseReader(*raw).read();},mod::nowUs,presence.get());
            // What the porter rides travels in every presence packet (read-only; vehicle.h). Kind changes are logged.
            {auto rides=std::make_shared<mod::vehicle::Reader>(*raw);auto lastKind=std::make_shared<int>(-1);
             auto steerVar=std::make_shared<mod::puppet::FloatVariable>();
             g->ride([this,rides,lastKind,steerVar,raw](const mod::Pose& p){
#ifdef MOD_FAKE_NETWORK
                if(fakeRideKind){localVehicle={true,fakeRideKind,p.position,p.rotation,mod::nowMs(),FakeOwnVehicle};return mod::rideFrom(fakeRideKind,p.position,p.rotation,p.position);}   // mod_test_set_ride_kind
#endif
                auto o=rides->read(mod::nowUs());mod::Ride r;
#ifdef MOD_FAKE_NETWORK
                if(fakeRide.kind){   // the fake porter rides (mod_test_set_ride_offset): his vehicle beside him, facing north
                    const std::array<double,3> at{p.position[0]+fakeRide.offset[0],p.position[1]+fakeRide.offset[1],p.position[2]+fakeRide.offset[2]};
                    r=mod::rideFrom(fakeRide.kind,at,{1,0,0,0,1,0,0,0,1},p.position);localVehicle={true,fakeRide.kind,at,{1,0,0,0,1,0,0,0,1},mod::nowMs(),0};return r;}
#endif
                if(o.available&&o.riding){
                    uint8_t kind=o.kind==mod::vehicle::Kind::Motorbike?ds::Motorbike:o.kind==mod::vehicle::Kind::Truck?ds::Truck:o.kind==mod::vehicle::Kind::Car?ds::Car:0;
                    r=mod::rideFrom(kind,o.position,o.rotation,p.position);
                    // The rider's steering: the porter's own Turn_Heading control (read-only).
                    if(auto t=mod::puppet::readFloatVariable(*raw,o.porter,raw->base+0x3d09910,"Turn_Heading",*steerVar))r.steer=std::clamp(double(*t),-ds::SteerMax,ds::SteerMax);
                    if(o.variant<=ds::VehicleVariantMax){r.variant=uint8_t(o.variant);r.look=o.appearance;}
                }
                if(o.available)localVehicle={o.riding,r.kind,o.position,o.rotation,mod::nowMs(),o.riding?o.vehicle:0};   // an unavailable read keeps the last one
                if(o.available&&int(r.kind)!=*lastKind){*lastKind=r.kind;
                    std::ostringstream m;m<<"RIDE local kind="<<int(r.kind)<<" vehicle=0x"<<std::hex<<o.vehicle<<"\n";note(m.str().c_str());}
                return r;});}
            game=g.get();provider=std::move(g);
        } else provider=std::make_unique<mod::SyntheticProvider>(config.slot);
        padCommand=path.parent_path()/"pad.script";uiCommand=path.parent_path()/"puppet.ui";padShared.enabled=config.virtualPad;
        if(sampler)animatorVtable=sampler->base+0x3d09910;   // MorphemeAnimationManager (pinned build)
#ifndef MOD_FAKE_NETWORK
        if(sampler){cargoManagerSlot=sampler->base+0x7bf4968;cargoManagerVtable=sampler->base+0x3dd9338;}   // DSBaggage2Manager global, vtable
        if(sampler&&(config.testMode.on||config.debugMenu||config.hostile)){   // test mode (tickTestMode), hostile mode's stamina: the game's calls and memory
            testCreate=cargoCreate;
            testRecords=[this](unsigned limit){uint64_t manager=0;if(!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8))return std::vector<mod::cargo::Record>{};
                return mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,limit);};
            testBlock=[this](uint64_t entity){return mod::testmode::statusComponent(*sampler,sampler->base,entity);};
            porterVitals=[this](uint64_t entity){return mod::vitals::read(*sampler,entity);};
            testWritable=mod::mulegoal::nativeWritable();testPoke=mod::mulegoal::nativePoke();}
#else
        if(sampler&&(config.testMode.on||config.debugMenu||config.hostile)){   // the fake world: crates recorded, the status block at 0xf800, the state the test sets
            testCreate=[this](uint32_t hash,const mod::puppet::Transform& t){fakeDrops.push_back({hash,t.position});};
            testRecords=[this](unsigned){std::vector<mod::cargo::Record> out;uint32_t i=0;
                for(auto& d:fakeDrops){mod::cargo::Record r;r.hash=d.hash;r.position=d.at;r.state=uint32_t(mod::cargo::InWorld)<<8|mod::cargo::SharedKind;r.index=i++;out.push_back(r);}
                return out;};
            testBlock=[this](uint64_t entity){return entity?fake->base+0xf800:0;};
            porterVitals=[this](uint64_t){return fakeVitals;};
            testWritable=[this](uint64_t at,size_t n){return (at>=fake->base+0xf800&&at+n<=fake->base+0xfa00)||(at>=fake->base+0xe810&&at+n<=fake->base+0xe818);};
            testPoke=[this](uint64_t at,const void* from,size_t n){fake->mutate([&]{std::memcpy(fake->data.data()+(at-fake->base),from,n);});};}
#endif
        cache.sampledAt=mod::nowMs();
        if(!config.gameThread){cache.available=provider->readLocal(cache.local);cache.gated=provider->isInCutsceneOrLoading();provider->applyRemote({});}
        if(game){poseAvailable=cache.available;poseReason=game->reason();}
        if(!cache.available && !game) throw std::runtime_error("provider unavailable: synthetic provider failed; mod startup refused");
#ifndef MOD_FAKE_NETWORK
#ifdef _WIN32
        WSADATA data;if(WSAStartup(MAKEWORD(2,2),&data)) throw std::runtime_error("WSAStartup failed");wsa=true;
#endif
        // Group play (config without `peer`): no partner, so no direct socket at all: nothing is bound, nothing can be
        // sent to or taken from a partner's address. Other players come through the relay's own socket (relayStart).
        if(config.group)note("NET no partner (group play): the direct socket is not opened\n");
        else {
        socket=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(socket==INVALID_SOCKET) throw std::runtime_error("UDP socket failed");
        peer.sin_family=AF_INET;peer.sin_port=htons(ds::portForSlot(config.peerSlot));peer.sin_addr.s_addr=htonl(config.peerAddress);
        // Local address: loopback for a loopback peer; otherwise the configured bind address, or the address of the
        // interface that routes to the peer (a connected UDP socket's name; nothing is sent). Never all interfaces.
        uint32_t localAddress=(config.peerAddress>>24)==127?(config.bindAddress?config.bindAddress:0x7f000001):config.bindAddress;
        if(!localAddress) {
            auto probe=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);sockaddr_in route{};
#ifdef _WIN32
            int size=sizeof(route);
#else
            socklen_t size=sizeof(route);
#endif
            bool ok=probe!=INVALID_SOCKET&&connect(probe,reinterpret_cast<sockaddr*>(&peer),sizeof(peer))==0&&getsockname(probe,reinterpret_cast<sockaddr*>(&route),&size)==0;
            if(probe!=INVALID_SOCKET){
#ifdef _WIN32
                closesocket(probe);
#else
                close(probe);
#endif
            }
            if(!ok||!route.sin_addr.s_addr) throw std::runtime_error("no local address routes to the peer");
            localAddress=ntohl(route.sin_addr.s_addr);
        }
        sockaddr_in local{};local.sin_family=AF_INET;local.sin_port=htons(ds::portForSlot(config.slot));local.sin_addr.s_addr=htonl(localAddress);
        if(bind(socket,reinterpret_cast<sockaddr*>(&local),sizeof(local))) throw std::runtime_error("slot UDP bind failed (busy?)");
        {std::ostringstream o;o<<"NET local "<<(localAddress>>24)<<'.'<<((localAddress>>16)&255)<<'.'<<((localAddress>>8)&255)<<'.'<<(localAddress&255)
                              <<':'<<ds::portForSlot(config.slot)<<" peer "<<config.peer<<':'<<ds::portForSlot(config.peerSlot)<<"\n";
         if(config.link!="none")o<<"LINK stand-in "<<config.link<<": loss "<<linkProfile.lossPerMille/10.0<<" %, delay "<<linkProfile.delayMinMs<<".."<<linkProfile.delayMinMs+linkProfile.delaySpanMs-1<<" ms on every received packet\n";
         note(o.str().c_str());}
#ifdef _WIN32
        u_long nonblock=1;if(ioctlsocket(socket,FIONBIO,&nonblock)) throw std::runtime_error("nonblocking UDP failed");
#else
        if(fcntl(socket,F_SETFL,O_NONBLOCK)<0) throw std::runtime_error("nonblocking UDP failed");
#endif
        }
        #endif
        relayStart();
        strandStart();
        lostStart();
        ds::Config c;c.role=(config.role=="host"||(config.role=="none"&&config.slot<config.peerSlot))?ds::Role::Host:ds::Role::Client;
        c.progressPolicy=config.progressMismatch=="refuse"?ds::ProgressPolicy::Refuse:ds::ProgressPolicy::Warn;c.session=config.session;c.nonce=nonce();
        core=std::make_unique<ds::Core>(c,cache,*this);
#ifdef MOD_MUTANT_BUILD
        ds::Protection protections;protections.build=false;core->setProtections(protections);
#endif
#ifdef MOD_MUTANT_INTERPOLATION
        ds::Protection protections;protections.delay=false;core->setProtections(protections);
#endif
        startedAt=mod::nowMs();
        auto prev=mod::nowUs();for(unsigned i=0;i<4096;++i) {auto t=mod::nowUs();if(t>prev && (!observedClockStep || t-prev<observedClockStep))observedClockStep=t-prev;prev=t;}
        note(config.gameThread?"network ready; awaiting validated game-thread callback\n":game?"network ready; game provider (read-only pose, guarded copies, no writes, no actor); no game hook installed\n":"network ready; synthetic provider; no game hook installed\n");running=true;worker=std::thread([this]{loop();});
        if(config.selfTick)ticker=std::thread([this]{tickLoop();});
    }
    void openPresenceLog(const std::filesystem::path& path) {
#ifdef _WIN32
        auto filename=path.parent_path()/("presence-"+mod::runStamp()+".jsonl");safePath(filename);
        presenceLog=CreateFileW(filename.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(presenceLog==INVALID_HANDLE_VALUE) throw std::runtime_error("cannot exclusively create presence log");
#else
        auto filename=path.parent_path()/("presence-"+mod::runStamp()+".jsonl");safePath(filename);
        presenceLog=open(filename.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);if(presenceLog==-1)throw std::runtime_error("cannot create presence log");
#endif
    }
    bool writePresence(const std::string& line) {
        if(line.find("\"animation\"")==std::string::npos)diagnostic.Flight("PRESENCE "+line);
#ifdef _WIN32
        DWORD n=0;return WriteFile(presenceLog,line.data(),DWORD(line.size()),&n,nullptr)&&n==line.size()&&FlushFileBuffers(presenceLog);
#else
        return write(presenceLog,line.data(),line.size())==static_cast<ssize_t>(line.size());
#endif
    }
    std::unique_ptr<mod::discovery::Sampler> openSampler() {
#ifdef MOD_FAKE_NETWORK
        // Test build: fake process memory in the live layout. It starts in the main menu (manager null).
        fake=std::make_unique<fakemem::Fake>();fake->select(2);fake->menu();
        auto* memory=fake.get();
        auto s=std::make_unique<mod::discovery::Sampler>([memory](uint64_t a,void* p,size_t n){return memory->readLocked(a,p,n);},fake->base);
        s->scan(mod::discovery::PinnedHash,config.discoveryOptions.sha256);return s;
#else
        return mod::discovery::openHostSampler(config.discoveryOptions.sha256);
#endif
    }
    // The body of mod_tick, shared with the self-tick thread. Takes only the runtime mutex (never the lifecycle lock).
    // echo: the double replays the local porter one second late, two metres to the right (single-instance check).
    // peer: the double shows the received partner. off: hand it back to the game. One command per file write.
    // Own-body experiment: "create <stamp>" asks the engine for a second Sam from the double's resource, 3 m to the
    // porter's right; "remove <stamp>" removes what it produced. One command per file write; the probe logs the rest.
    void tickBody() {
        if(commandWaiting(bodyCommand)) {
            auto command=takeCommand(bodyCommand,"body");auto stamp=" "+mod::runStamp()+"\n";
            if(command=="create"+stamp) {
#ifndef MOD_BODY_CREATE_EXPERIMENT
                // Live 2026-11-07 the creator call never returned and froze the mod (game_offsets.md); refused by default.
                note("BODY refused: the direct creator route froze the mod live (build with MOD_BODY_CREATE_EXPERIMENT to retry)\n");
                return;
#endif
                auto anchor=anchorNow();
                auto twinEntity=anchor.entity?mod::puppet::findDouble(*sampler,anchor.entity,sampler->base+0x3d198e8,sampler->base+0x3d7de48):0;
                if(!anchor.entity||!anchor.pose.available||!twinEntity)note("BODY refused: no porter or no double\n");
                else {
                    auto t=mod::puppet::transform(anchor.pose);double rx=t.rotation[0],ry=t.rotation[1],l=std::hypot(rx,ry);
                    if(l>.5){t.position[0]+=3*rx/l;t.position[1]+=3*ry/l;}
                    std::array<uint64_t,2> id{mod::nowUs()^0x436f6f70426f6479ULL,std::hash<std::string>{}(mod::runStamp())|1};
                    body->create(twinEntity,t,id);
                }
            } else if(command=="remove"+stamp)body->remove();
            else note("BODY ignored command for another process\n");
        }
        body->tick();
    }
    // The porter's visible gear on the own body only (never on the game's resident double). "on <stamp>" / "off
    // <stamp>" in puppet.gear; off removes the copies. The copies are hidden whenever the body is.
    void tickGear(uint64_t bodyEntity,const mod::puppet::Anchor& anchor,uint64_t now) {
        if(!gears)return;
        if(commandWaiting(gearCommand)) {
            auto command=takeCommand(gearCommand,"gear");auto stamp=" "+mod::runStamp()+"\n";
            // As the single mirror did: off removes the partner body's copies and stops; on lets it make them again.
            if(command=="on"+stamp){gearOn=true;if(auto* one=gears->of(0))one->start();note("GEAR on\n");}
            else if(command=="off"+stamp){gearOn=false;if(auto* one=gears->of(0))one->stop();note("GEAR off\n");}
            // Lab: "weapon hand|holster|HLP_... <stamp>" moves the weapon other players' bodies hold (only with others_weapon).
            else if(command.rfind("weapon ",0)==0&&command.size()>7+stamp.size()&&command.compare(command.size()-stamp.size(),stamp.size(),stamp)==0){
                auto at=command.substr(7,command.size()-7-stamp.size());if(at=="hand")at="HLP_R_Hand";
                bool helper=at.size()>4&&at.size()<=mod::gear::MaxHelper&&at.compare(0,4,"HLP_")==0&&at.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==std::string::npos;
                if(config.othersWeapon.empty())note("GEAR weapon refused: others_weapon is off\n");
                else if(at!=mod::gear::WeaponHolster&&!helper)note("GEAR weapon refused: hand, holster or HLP_...\n");
                else{gears->weaponAt(at);note(("GEAR weapon at "+at+"\n").c_str());}}
            else note("GEAR ignored command for another process\n");
        }
        // gearOn: the partner's body (partner_gear, or the command). forOthers: the other players' bodies (others_gear).
        bool forOthers=config.othersGear&&others&&otherBodies;
        if(!anchor.entity)return;
#ifndef MOD_MUTANT_PHOTO_HIDES
        if(photoGuard.paused())return;
#endif
        if(!gearOn&&!forOthers){if(gears->size())gears->tick(anchor.entity,{});return;}   // whatever is left comes off
        if(gearOn&&gearChurnLeft){
            auto* one=gears->of(0);
            if(gearChurnMode==1){if(one)one->flash(gearChurnLeft%2==0?false:true);--gearChurnLeft;}
            else if(now-gearChurnAt>=6000){gearChurnAt=now;if(one)one->clear();--gearChurnLeft;}
#ifdef _WIN32
            if(!gearChurnLeft)note(("GEAR test: churn done, culling guard at "+std::to_string(mod::guard::cullSkipped.load())+"\n").c_str());
#endif
        }
        // What this porter shows goes to the partner (read once a second; sent when it holds still, and on every connection).
        // Nothing is read until a load (a game event) has been over for SettleMs: right after one the porter shows gear
        // and parts he hides seconds later (live: 7 pieces sent, then 2). The same read goes to the other players, each
        // session with a sender of its own.
        const uint64_t SettleMs=mod::activeTimers().gearSettleMs;
        bool settled=!inEvent&&now-eventOverAt>=SettleMs&&anchor.pose.available;
        if((core||forOthers)&&settled&&now-wornReadAt>=mod::activeTimers().wornReadMs){wornReadAt=now;stages.enter("gear worn",mod::nowUs());
            auto nodes=gearNodes(anchor.entity);
            ownBackpack=0;for(auto& n:nodes)if(n.parent<0&&n.vtable==sampler->base+mod::gear::BackpackVtable){ownBackpack=n.entity;break;}
            auto mine=mod::gear::worn(nodes,sampler->base);
            if(core&&gearOn){auto events=wornTx.observe(mine,core->connected(),now);
                if(!events.empty()){note(("GEAR sent "+std::to_string(mine.size())+" pieces\n").c_str());for(auto& e:events)core->queueCargo(e);}}
            if(forOthers)if(auto sent=others->wears(mine,now))note(("GEAR "+std::to_string(sent)+" events of this porter's "+std::to_string(mine.size())+" pieces -> other players\n").c_str());}
        stages.enter("gear",mod::nowUs());
        uint64_t flags=0;bool shown=bodyEntity&&sampler->read(bodyEntity+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
        // The outfit: this porter's art parts go to the partner; the body takes the partner's, a few parts a second.
        if(gearOn&&core&&now-outfitAt>=mod::activeTimers().outfitReadMs){outfitAt=now;stages.enter("gear outfit",mod::nowUs());
            if(settled)if(auto e=outfitTx.observe(mod::outfit::read(*sampler,anchor.entity),core->connected(),now)){note("OUTFIT sent\n");core->queueCargo(*e);}
            if(bodyEntity&&shown&&partnerParts&&partToggle)if(auto mine=mod::outfit::read(*sampler,bodyEntity)){
                auto todo=mod::outfit::changes(*mine,*partnerParts,4);unsigned done=0;
                for(auto& [index,on]:todo)done+=partToggle(bodyEntity,index,on);
                if(!todo.empty())note(("OUTFIT switched "+std::to_string(done)+" of "+std::to_string(todo.size())+" parts on the body\n").c_str());}}
        stages.enter("gear mirror",mod::nowUs());
        std::vector<mod::gear::Wearer> wearers;
        // The partner's body (key 0, first): the partner's own gear when they have sent it; else what this porter shows.
        if(gearOn){mod::gear::Wearer partner;partner.body=bodyEntity;partner.worn=partnerWorn;partner.local=true;wearers.push_back(std::move(partner));}
        // Every other player whose body exists (key: the player's id): what that player sent, nothing until then.
        // SEAM others_gear (off by default, not run live): per body these are the partner's calls, but the end-of-tick
        // flush of deferred rep calls (repTickEnd) watches only the partner's body. Whether attaching copies to other
        // bodies leaves calls waiting on their queues must be seen live (REP and GUARD lines, fault records) before
        // others_gear is on for anybody; generalising the watch to every body is the step after that.
        if(forOthers){
            for(auto& w:mod::others::wearers(othersShown,*otherBodies))wearers.push_back(std::move(w));
#ifndef MOD_MUTANT_PHOTO_HIDES
            if(photoGuard.inGrace(now))for(auto key:gears->keys())if(key&&photoGuard.holding(key,now)){
                bool listed=std::any_of(wearers.begin(),wearers.end(),[key](const mod::gear::Wearer& w){return w.key==key;});
                if(!listed)if(uint64_t e=otherBodies->entity(key)){mod::gear::Wearer w;w.key=key;w.body=e;wearers.push_back(std::move(w));}}
#endif
        }
        gearPorter=anchor.entity;
        gears->tick(anchor.entity,wearers);
    }
    void tickTwin(uint64_t now) {
        signalBody=0;
        if(commandWaiting(twinCommand)) {
            auto command=takeCommand(twinCommand,"double");auto stamp=" "+mod::runStamp()+"\n";
            if(command=="echo"+stamp){twinMode=TwinMode::Echo;echoOwn=false;}
            else if(command=="echoown"+stamp){twinMode=TwinMode::Echo;echoOwn=true;if(ownTwin)ownTwin->enable();}   // echo on the own body (controls test)
            else if(command=="peer"+stamp)twinMode=TwinMode::Peer;
            else if(auto ownMask=mod::puppet::parseOwnCommand(command,stamp)){
                // own: the porter's art parts (mask 8: drawn, stable; stretched-polygon artifacts). ownN / ownNN (hex),
                // research only: 1 cover, 2 cover+animation, 4 facial rig (lazy, empty components: 4 hangs the game),
                // 9 = 8 and remove the body's own ArtPartsData (hangs the game); 10 the engine's model swap, 20 the swap
                // then the apply if needed, 40 a read-only report (double.h). game_offsets.md, "Own-body mode".
                dressMask=*ownMask;twinMode=TwinMode::Own;if(ownTwin)ownTwin->enable();
                note(("DOUBLE own dress mask 0x"+[](unsigned m){std::ostringstream o;o<<std::hex<<m;return o.str();}(dressMask)+"\n").c_str());}
            else if(command.rfind("crowd ",0)==0&&command.size()>stamp.size()&&command.compare(command.size()-stamp.size(),stamp.size(),stamp)==0){
                auto n=command.substr(6,command.size()-stamp.size()-6);
                if(n.empty()||n.size()>3||n.find_first_not_of("0123456789")!=std::string::npos){note("CROWD refused: crowd <0..200>\n");return;}
                crowdWanted=std::min<size_t>(200,size_t(std::stoul(n)));note(("CROWD wanted "+std::to_string(crowdWanted)+(crowdBodies?"\n":" (unavailable in this build)\n")).c_str());return;}
            else if(command=="lead"+stamp)twinMode=TwinMode::Lead;
            else if(command=="still"+stamp){twin->walk(false);if(ownTwin)ownTwin->walk(false);note("DOUBLE own (private-room) network for the next acquire\n");return;}
            else if(command=="off"+stamp)twinMode=TwinMode::None;else {note("DOUBLE ignored command for another process\n");return;}
            note(("DOUBLE command "+command.substr(0,command.find(' '))+"\n").c_str());twin->enable();echo.clear();
        }
        std::optional<mod::puppet::Transform> target;double speed=0;uint32_t actions=0;
        auto packed=[](const ds::State& s){return uint32_t(s.flags)|(uint32_t(s.action&31)<<16);};
        auto horizontal=[](const ds::State& s){return std::hypot(s.velocity[0],s.velocity[2]);};
        if(partnerMode()&&cache.remote.visible){target=mod::puppet::fromState(cache.remote.state.position,cache.remote.state.yaw);speed=horizontal(cache.remote.state);actions=packed(cache.remote.state);
            // Riding: the body sits on the seat with the vehicle's pitch and roll, in the game's riding pose.
            if(auto kind=cache.remote.state.vehicle){target->rotation=mod::rotationFromAngles(cache.remote.state.vehicleAngles);actions|=uint32_t(kind)<<mod::puppet::VehicleShift;}}
        // Group play has no partner: `peer` copies the nearest other player the relay shows instead, 2 m to his right (his
        // own body stands where he is). Live gn164: `peer` in group play had nothing to copy and the double stayed away.
        if(twinMode==TwinMode::Peer&&noPartner()){
            const mod::others::Shown* best=nullptr;double bestD=0;
            for(auto& o:othersShown){if(!o.connected||!o.visible||o.render.stale)continue;
                const double d=std::hypot(o.render.state.position[0]-cache.local.position[0],o.render.state.position[2]-cache.local.position[2]);
                if(!best||d<bestD){best=&o;bestD=d;}}
            if(best){auto st=best->render.state;const double y=st.yaw;st.position[0]+=2*std::cos(y);st.position[2]-=2*std::sin(y);
                target=mod::puppet::fromState(st.position,y);speed=horizontal(best->render.state);actions=packed(best->render.state);}
            const uint64_t copied=best?best->id:0;
            if(copied!=peerCopied){peerCopied=copied;
                note(best?("DOUBLE peer in group play: copying the nearest other player, "+best->name+", 2 m to his right\n").c_str():"DOUBLE peer in group play: no other player shown to copy\n");}
        }else peerCopied=~0ull;
        // A partner riding along on this porter's truck (passenger.h): held at the rider's place on this game's own
        // truck, where it is now (his samples come a link delay late: at speed his body would trail behind).
        {bool aboard=target&&partnerMode()&&cache.remote.visible&&(cache.remote.state.flags&ds::Passenger)&&localVehicle.riding&&(localVehicle.kind==ds::Truck||localVehicle.kind==ds::Motorbike)&&localVehicle.at+1500>now;   // (read during this tick: at may be past now)
            // Seated in the cab beside this porter (the driver sits 0.43 m left of the truck's middle, 0.82 m ahead, 1.94 m
            // up: live), in the riding pose: held against the truck's side the body pushed the real truck (live).
            if(aboard&&localVehicle.kind==ds::Truck){auto& v=localVehicle;const double off[3]={0.43,0.82,1.94};
                for(int k=0;k<3;++k)target->position[k]=v.position[k]+off[0]*v.rotation[k]+off[1]*v.rotation[3+k]+off[2]*v.rotation[6+k];
                target->rotation=v.rotation;speed=0;actions=uint32_t(ds::Truck)<<mod::puppet::VehicleShift;}
            // On a bike: behind this porter, from where he sits now, leaning with the bike.
            else if(aboard){auto& v=localVehicle;auto me=mod::puppet::fromState(cache.local.position,cache.local.yaw);
                for(int k=0;k<3;++k)target->position[k]=me.position[k]-mod::passenger::BikeBehind*v.rotation[3+k]+mod::passenger::BikeUp*v.rotation[6+k];
                target->rotation=v.rotation;speed=0;actions=uint32_t(ds::Motorbike)<<mod::puppet::VehicleShift;}
            if(aboard!=partnerAboard){partnerAboard=aboard;std::ostringstream o;
                if(aboard)o<<"BODY the partner rides along on this "<<(localVehicle.kind==ds::Truck?"truck":"bike")<<"\n";
                else o<<"BODY the partner is off this truck (target "<<bool(target)<<" visible "<<cache.remote.visible<<" flag "<<bool(cache.remote.state.flags&ds::Passenger)<<" riding "<<localVehicle.riding<<" kind "<<int(localVehicle.kind)<<" read "<<int64_t(now)-int64_t(localVehicle.at)<<" ms ago)\n";
                note(o.str().c_str());}}
        // The partner's own animation controls (controls.h), taken every tick so that each pulse is given once. While he is
        // down, caught or riding the mod's own poses hold the body instead.
        std::optional<ds::AnimationShown> controlsShown;
        if(core&&core->connected())controlsShown=core->takeAnimation(now);
        bool mirrorOn=config.partnerAnimation&&controlsShown&&target&&partnerMode()&&cache.remote.visible&&!cache.remote.state.vehicle&&!partnerAboard
                      &&!(cache.remote.state.flags&(ds::Down|ds::Caught));
        // A partner who is down lies on his back where he fell (no locomotion underneath).
        if(config.partnerPoses&&target&&partnerMode()&&cache.remote.visible&&!cache.remote.state.vehicle){
            if(cache.remote.state.flags&ds::Down){speed=0;actions=mod::puppet::DeadPoseBit;target=mod::puppet::laidDown(*target);}   // the collapse, laid on his back
            else if(cache.remote.state.flags&ds::Caught){speed=0;actions=mod::puppet::DragPoseBit;}
            else if((cache.remote.state.flags&ds::Rest)&&!mirrorOn&&horizontal(cache.remote.state)<0.3){speed=0;actions=mod::puppet::RestPoseBit;}}
        {bool lay=target&&partnerMode()&&cache.remote.visible&&(cache.remote.state.flags&ds::Down)&&!cache.remote.state.vehicle;
            if(lay&&!config.partnerPoses){target=mod::puppet::laidDown(*target);speed=0;actions&=mod::puppet::FlagCrouchBit;}   // with poses: done above
            if(lay!=partnerLaid){partnerLaid=lay;note(lay?(config.partnerPoses?"BODY laid down: the partner is down (the game's collapse)\n":"BODY laid down: the partner is down\n"):"BODY upright again\n");}}
        if(twinMode==TwinMode::Echo&&cache.available) {
            echo.emplace_back(now,cache.local);
            while(echo.size()>1&&now-echo[1].first>=1000)echo.pop_front();
            if(now-echo.front().first>=1000) {
                auto s=echo.front().second;double y=s.yaw;
                // Game right vector (cos, -sin, 0) in adapter axes (x, up, z).
                s.position[0]+=2*std::cos(y);s.position[2]-=2*std::sin(y);
                target=mod::puppet::fromState(s.position,y);speed=horizontal(s);actions=packed(s);
                // The controls of the same moment; pulses of frames passed over go with the next one shown.
                while(echoControls.size()>1&&now-echoControls[1].first>=1000){auto r=echoControls.front().second.rose;echoControls.pop_front();
                    for(size_t k=0;k<r.size();++k)echoControls.front().second.rose[k]|=r[k];}
                if(config.partnerAnimation&&!echoControls.empty()&&now-echoControls.front().first>=1000){
                    controlsShown=ds::AnimationShown{echoControls.front().second,0,true};echoControls.front().second.rose={};mirrorOn=true;}
            }
        }
        if(twinMode==TwinMode::Lead&&cache.available) {
            // Single-copy view test: the double walks 3 m ahead and 1.5 m right of the porter, in front of the camera.
            auto s=cache.local;double y=s.yaw;
            s.position[0]+=3*std::sin(y)+1.5*std::cos(y);s.position[2]+=3*std::cos(y)-1.5*std::sin(y);
            target=mod::puppet::fromState(s.position,y);speed=horizontal(s);actions=packed(s);
        }
        if(twinMode==TwinMode::None)echo.clear();
        if(twinMode!=TwinMode::Echo){echoControls.clear();echoHave=false;}
        // During a local game event or cutscene the double goes back to the game, so it never appears in one.
        bool event=gameEvent&&gameEvent();
        if(event!=inEvent){inEvent=event;if(!event)eventOverAt=now;note(event?"DOUBLE game event: double handed back\n":"DOUBLE game event over\n");}
        // A partner who is only missing for now (late packets, private room) is hidden, not handed back; a game event
        // or the mode switched off hands the double back.
        const mod::puppet::Transform* goal=(target&&!event)?&*target:nullptr;bool hold=twinMode!=TwinMode::None&&!event;
        // Test toggle: hide the body (kept, not handed back) while the partner's vehicle is drawn.
        if(goal&&rideHideRider&&partnerMode()&&cache.remote.state.vehicle&&ride&&ride->entity()&&ride->kind()==cache.remote.state.vehicle)goal=nullptr;
        // Own body: made (once per world) and driven by its own backend; the resident double is released, never
        // dropped while borrowed. Until the body exists, or if the game refuses to make one, the resident double is used.
        bool useOwn=(twinMode==TwinMode::Own||(twinMode==TwinMode::Echo&&echoOwn))&&own&&ownTwin&&!own->exhausted();
        auto anchor=anchorNow();
        stages.enter("body make",mod::nowUs());
        if(useOwn)ownEntity=own->tick(anchor);
        stages.enter("body drive",mod::nowUs());
        {double steer=partnerMode()&&cache.remote.visible?cache.remote.state.steer:0;twin->steering(steer);if(ownTwin)ownTwin->steering(steer);}
        // Continuous controls blended between the two samples around the shown time (controls.h).
        std::optional<ds::Animation> blended;if(mirrorOn&&controlsShown)blended=mod::controls::blend(*controlsShown);
        const ds::Animation* mirrorSample=blended?&*blended:nullptr;bool mirrorFresh=mirrorSample&&controlsShown->fresh;
        partnerHands.clear();if(blended)for(size_t i=0;i<blended->handCount;++i)partnerHands.push_back(mod::carryplace::fromHeld(blended->hands[i]));
        // The partner's wheels (wheels.h), blended towards the next sample when it is for the same model.
        partnerJoints.clear();partnerSkeleton=0;
        if(controlsShown&&controlsShown->animation.jointCount){const auto& a=controlsShown->animation;partnerSkeleton=a.skeleton;
            for(size_t i=0;i<a.jointCount;++i)partnerJoints.push_back(mod::wheels::fromWire(a.joints[i]));
            if(controlsShown->between&&controlsShown->next.jointCount&&controlsShown->next.skeleton==a.skeleton){std::vector<mod::wheels::Joint> next;
                for(size_t i=0;i<controlsShown->next.jointCount;++i)next.push_back(mod::wheels::fromWire(controlsShown->next.joints[i]));
                partnerJoints=mod::wheels::blend(partnerJoints,next,controlsShown->fraction);}}
        // The partner's floating carriers (carts.h): made here by the game's own creator and placed at his body.
        if(config.partnerCart){
#ifdef _WIN32
            if(!cartTried){cartTried=true;try{cartApi=mod::carts::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("CART unavailable: ")+e.what()+"\n").c_str());}}
#endif
            if(cartApi){std::vector<mod::carts::Place> places;
                if(goal&&controlsShown&&partnerMode()&&cache.remote.visible)
                    for(size_t i=0;i<controlsShown->animation.cartCount;++i)places.push_back(mod::carts::place(controlsShown->animation.carts[i],goal->position));
                // A copy this porter attached is the partner's, not his: it goes, and a new one is made at the partner.
                if(cartDisplay.count()){auto shown=cartDisplay.ids();
                    for(auto& c:mod::carts::read(*sampler,sampler->base))if(c.attached&&shown.count(c.id)){cartApi->remove(c.id);note("CART this porter took the partner's cart: removed, made again at the partner\n");}}
                stages.enter("carts show",mod::nowUs());cartDisplay.show(places,*cartApi,now);
                if(cartDisplay.count()!=partnerCartsNoted){partnerCartsNoted=cartDisplay.count();note(("CART the partner's floating carriers here: "+std::to_string(partnerCartsNoted)+"\n").c_str());}}}
        if(mirrorSample&&!animationNoted){animationNoted=true;note("BODY moves with the partner's own animation controls\n");}
        if(mirrorSample)++animationShown;
        if(useOwn&&ownEntity){
            twin->mirror(nullptr,false);ownTwin->mirror(mirrorSample,mirrorFresh);
            twin->tick(true,nullptr);ownTwin->tick(true,goal,speed,actions,hold);
        }
        else{twin->mirror(mirrorSample,mirrorFresh);if(ownTwin)ownTwin->mirror(nullptr,false);
            twin->tick(true,goal,speed,actions,hold);if(ownTwin)ownTwin->tick(true,nullptr);}
        stages.enter("crowd",mod::nowUs());
        tickCrowd(anchor,goal,mirrorSample,mirrorFresh,goal?speed:0,goal?actions:0,now);
        stages.enter("others",mod::nowUs());
        tickOthers(anchor,event,now);tickRepGuard(now);
        twin->mirror(nullptr,false);if(ownTwin)ownTwin->mirror(nullptr,false);   // the sample lives only for this tick
        stages.enter("gear",mod::nowUs());
        repWatch=useOwn?ownEntity:0;
        quietBodyInventory(useOwn?ownEntity:0,now);
        if(useOwn&&ownEntity)linkBodyUpdate(ownEntity,anchor.entity);
        tickGear(useOwn?ownEntity:0,anchor,now);
        stages.enter("stack",mod::nowUs());
        tickStack(useOwn?ownEntity:0,anchor);
        stages.enter("tag",mod::nowUs());
        signalBody=useOwn?ownEntity:0;
        tickTag(useOwn?ownEntity:0,anchor);
        stages.enter("ride",mod::nowUs());
        tickRide(anchor,now);
    }
    bool tickOnce(std::string& err,bool gameContext=false) {
        std::lock_guard<std::timed_mutex> guard(mutex);
        stages.enter("start",mod::nowUs());++tickId;
        if(failed) {err=failure;return false;}
        try {
            auto clock=mod::nowUs();auto now=clock/1000;
            if(core)for(auto& e:core->takeCargo(mod::bugmark::WireType))
                if(auto mark=mod::bugmark::Decode(e))diagnostic.Bugmark(*mark);
            // Group play: the marks of the players near, passed on by the server (the sender's name as its roster gave it).
            if(crowd)for(auto& m:crowd->client().takeMarks())
                diagnostic.Bugmark(m.mark,diag::UtcMs(),m.name.empty()?"player "+std::to_string(m.source):m.name);
            if(lastProvider)providerTick.add(clock-lastProvider);
            lastProvider=clock;++ticks;
            if(auto mark=config.group?bugButton.press(modKey(mod::bugmark::Key),mod::bugmark::GroupPrefix(config.playerId),mod::bugmark::GroupBits)
                                     :bugButton.press(modKey(mod::bugmark::Key),config.slot)) {
                diagnostic.Bugmark(*mark);
                if(core&&core->connected()&&!config.group)core->queueCargo(mod::bugmark::Encode(*mark));
                // Group play over the broadcast relay: to the server (its log) and the players near who see this porter.
#ifndef MOD_MUTANT_MARK_GROUP
                if(crowd&&!crowd->client().mark(*mark,now))
                    diagnostic.Line("BUGMARK "+std::to_string(*mark)+" not sent to the server: "+(crowd->client().online()?"at most one every 2 s and 30 an hour":"offline"));
#endif
            }
            if(now>=flightAt){flightAt=now+250;std::ostringstream row;
                row<<"STATE presence="<<cache.available<<" gated="<<cache.gated<<" link="<<(core&&core->connected())
                   <<" sent="<<sent<<" received="<<received<<" dropped="<<dropped
                   <<" local="<<cache.local.position[0]<<","<<cache.local.position[1]<<","<<cache.local.position[2]
                   <<" partner="<<cache.remote.state.position[0]<<","<<cache.remote.state.position[1]<<","<<cache.remote.state.position[2];
                diagnostic.Flight(row.str());}

            stages.enter("provider",mod::nowUs());
            cache.sampledAt=now;cache.available=provider->readLocal(cache.local);cache.gated=provider->isInCutsceneOrLoading();
            // Riding along on the partner's truck (passenger.h): the porter moves with the truck, not on his feet. The
            // partner's game shows his body from these samples: with no speed it holds still at the truck's side
            // instead of running beside it.
            if(cache.available&&rider.riding()){cache.local.velocity={0,0,0};cache.local.flags|=ds::Passenger;}
            // Sitting down to rest: the porter's own Is_TakeABreak (his rest state writes it).
            if(cache.available&&sampler){auto a=anchorNow();if(a.entity){auto v=mod::puppet::readFloatVariable(*sampler,a.entity,sampler->base+0x3d09910,"Is_TakeABreak",restVar);
                // A bool control's byte read as a float is a denormal, which the game's floating-point mode takes for zero: the bits.
                uint32_t bits=0;if(v)std::memcpy(&bits,&*v,4);bool resting=(bits&0xff)!=0;if(resting)cache.local.flags|=ds::Rest;
                if(resting!=localResting){localResting=resting;note(resting?"REST this porter sits down to rest\n":"REST this porter is up again\n");}}}
            stages.enter("route",mod::nowUs());
            tickRoute(now);
            stages.enter("jobs",mod::nowUs());
            tickJobs(now);
            tickStrandbox(now);
            tickJobBoard(now);
            // The porter's own animation controls (controls.h), every frame: a one-frame pulse is seen only so.
            stages.enter("controls",mod::nowUs());
            bool othersUp=others&&others->connected();   // other players (others.h) get the controls too, at their own rate
            othersControls.store(othersUp,std::memory_order_relaxed);
            controlsWanted.store(config.partnerAnimation&&cache.available&&sampler&&core&&(core->connected()||othersUp),std::memory_order_release);
            if(config.partnerAnimation&&cache.available&&sampler&&core&&(core->connected()||othersUp||twinMode==TwinMode::Echo)){auto a=anchorNow();
                std::lock_guard<std::mutex> controlsGuard(controlsLock);
                if(!othersUp&&othersGather.ready())othersGather.reset();
                std::array<uint8_t,ds::AnimationBoolBytes> held{};std::array<float,ds::AnimationFloats> floats{};
                controlEntity=a.entity;
                if(a.entity&&mod::controls::readPorter(*sampler,a.entity,animatorVtable,controlBinding,held,floats)){
                    if(controlBinding.rebound){controlBinding.rebound=false;std::ostringstream o;
                        o<<"CONTROLS the porter's animation manager has "<<controlBinding.count<<" controls; not mirrored ("<<controlBinding.unknown.size()<<"):";
                        for(auto& n:controlBinding.unknown)o<<" "<<n;
                        o<<"\n";note(o.str().c_str());}
                    if(twinMode==TwinMode::Echo){ds::Animation e;e.held=held;e.floats=floats;
                        if(echoHave)for(size_t k=0;k<held.size();++k)e.rose[k]=uint8_t(held[k]&~echoLast[k]);
                        echoLast=held;echoHave=true;echoControls.emplace_back(now,e);}
                    controlGather.add(held,floats);
                    // Lab (record_animation): a sent sample into the presence log, on its clock, for a stand-in to replay.
                    auto record=[this](const ds::Animation& sent){if(!config.recordAnimation||!presence||presence->stopped())return;
                        auto pay=ds::encodeAnimationPayload(sent);
                        static const char hex[]="0123456789abcdef";std::string h;h.reserve(pay.size()*2);for(auto b:pay){h+=hex[b>>4];h+=hex[b&15];}
                        writePresence("{\"t_us\":"+std::to_string(mod::nowUs())+",\"animation\":\""+h+"\"}\n");};
                    if(othersUp){othersGather.add(held,floats);auto mine=othersGather.current();
                        // The carts he tows, as in the partner's sample; the copies shown here for others stay out.
                        if(config.othersCarts&&a.pose.available){
                            auto towed=mod::carts::towed(mod::carts::read(*sampler,sampler->base),mod::puppet::transform(a.pose).position,otherCartIds());
                            mine.cartCount=uint8_t(std::min(towed.size(),mine.carts.size()));for(size_t i=0;i<mine.cartCount;++i)mine.carts[i]=towed[i];
                            if(towed.size()!=groupCartsNoted){groupCartsNoted=towed.size();note(("CART this porter tows "+std::to_string(groupCartsNoted)+" floating carriers (to the others)\n").c_str());}}
                        if(others->animation(mine,now)&&!core->connected())record(mine);   // with no partner, what the others were sent
                        othersGather.sent();}
                    // What he holds in his hands, relative to his root: it moves with the mirrored arms (carry_visual).
                    stages.enter("hands",mod::nowUs());
                    {std::array<ds::HeldCase,ds::AnimationHands> hands{};uint8_t count=0;uint64_t manager=0;
                     if(config.carryVisual&&cargoManagerSlot&&a.pose.available&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                         if(auto inHands=mod::carryplace::readPlaced(*sampler,a.entity,sampler->base+mod::carry::ComponentVtable,manager,mod::puppet::transform(a.pose),true,&handSlots,now))
                             for(auto& p:*inHands)if(count<hands.size())hands[count++]=mod::carryplace::toHeld(p);
                     controlGather.hands(hands,count);
                     if(count!=handsNoted){handsNoted=count;note(("CARRY this porter holds "+std::to_string(count)+" cases in his hands\n").c_str());}}
                    // Driving: the vehicle's wheel joints as the game posed them (wheels.h); the controls stay out of that
                    // sample (the partner does not mirror them on a vehicle, and the datagram must stay under the MTU).
                    auto sample=controlGather.current();
                    // The carts he tows, relative to his root (carts.h); the ones drawn here for the partner stay out.
                    if(config.partnerCart&&a.pose.available){stages.enter("carts",mod::nowUs());
                        auto towed=mod::carts::towed(mod::carts::read(*sampler,sampler->base),mod::puppet::transform(a.pose).position,cartDisplay.ids());
                        sample.cartCount=uint8_t(towed.size());for(size_t i=0;i<towed.size();++i)sample.carts[i]=towed[i];
                        if(towed.size()!=cartsNoted){cartsNoted=towed.size();note(("CART this porter tows "+std::to_string(cartsNoted)+" floating carriers\n").c_str());}}
                    if(config.partnerVehicle&&localVehicle.riding&&localVehicle.entity&&localVehicle.at+1500>now){
                        stages.enter("wheels",mod::nowUs());
#ifdef _WIN32
                        if(auto w=mod::wheels::read(*sampler,localVehicle.entity,localVehicle.kind)){
                            sample.held={};sample.rose={};sample.floats={};sample.skeleton=w->skeleton;sample.jointCount=uint8_t(std::min(w->joints.size(),sample.joints.size()));
                            for(size_t i=0;i<sample.jointCount;++i)sample.joints[i]=mod::wheels::toWire(w->joints[i]);
                            if(!wheelsReadNoted){wheelsReadNoted=true;note(("WHEELS this porter's vehicle: "+std::to_string(sample.jointCount)+" joints of "+std::to_string(w->skeleton)+" sent\n").c_str());}}
#endif
                    }
                    if(core->connected()&&core->sendAnimation(sample,now)){controlGather.sent();
                        record(sample);}}}
            stages.enter("start",mod::nowUs());
            // A bounded, read-only observation; never writes story or save state.
            if(game&&cache.available&&sampler&&now>=nextProgressRead){
                auto progress=mod::join::ProgressReader(*sampler).read();cache.story=progress.value;nextProgressRead=now+1000;
                // Hold the first handshake until the episode is known (the first reads, before the world has loaded,
                // return unknown), but never more than 20 s after the first read.
                if(!firstProgressRead)firstProgressRead=now;
#ifdef MOD_FAKE_NETWORK
                constexpr uint64_t progressWaitMs=0;      // the fake world carries no story data: nothing to wait for
#else
                const uint64_t progressWaitMs=mod::activeTimers().progressWaitMs;
#endif
                cache.progressReady=progress.value.episode!=ds::UnknownProgress||now-firstProgressRead>=progressWaitMs;
                if(progress.reason!=progressReason){progressReason=progress.reason;   // why an episode is (not) known, once per change
                    note(("PROGRESS episode="+(progress.value.episode==ds::UnknownProgress?std::string("unknown"):std::to_string(progress.value.episode))+" reason="+progress.reason+"\n").c_str());}
            }
            if(gameContext){
                bool nextPhoto=false;
#ifdef MOD_FAKE_NETWORK
                nextPhoto=fakePhotoMode.load();
#else
                if(sampler)nextPhoto=mod::photomode::active(mod::ui::read(*sampler,sampler->base,cache.available));
#endif
                if(nextPhoto!=photoModeNow){
                    photoModeNow=nextPhoto;
                    if(nextPhoto)note(("PHOTO mode on: freezing "+std::to_string(otherBodies?otherBodies->size():0)+" other bodies\n").c_str());
                    else note(("PHOTO mode off: resuming other bodies (grace "+std::to_string(mod::photomode::ResumeGraceMs)+" ms)\n").c_str());
                }
                photoGuard.step(photoModeNow,now,otherBodies?otherBodies->keys():std::vector<uint64_t>{});
            }
            if(game&&cache.available&&gameContext) {
                // What the porter is doing, from his own animation variables (read-only): sprint and crouch.
                auto anchor=anchorNow();
                stages.enter("actions",mod::nowUs());
                if(anchor.entity){auto a=mod::puppet::readActions(*sampler,anchor.entity,animatorVtable,actionCache);
                    cache.local.flags|=uint16_t(a&0xffff);cache.local.action=uint8_t((a>>16)&31);}
                // In the private room the game uses this porter's own double: tell the partner, whose core then hides us.
                // Same for a game event or cutscene: the partner hides us instead of showing a porter in a cutscene pose.
                // In Photo Mode this porter is still standing in the world (do not mark PrivateRoom).
                const bool eventNow=gameEvent?gameEvent():inEvent;
                if(anchor.entity&&twin&&(doubleBusy(anchor.entity)||(eventNow&&!photoModeNow)))cache.local.flags|=ds::PrivateRoom;
                // Down or caught by BTs (vitals.h), read ten times a second; the partner is told in his info log.
                if(now>=vitalsAt){
                    vitalsAt=now+100;auto v=mod::vitals::read(*sampler,anchor.entity);
#ifdef MOD_FAKE_NETWORK
                    if(fakeVitalsSet)v=fakeVitals;   // mod_test_set_vitals: the fake porter's state
#endif
                    vitalsFlags=vitalsReport.flags(now,v);
                    if(!(v==vitalsSeen)){vitalsSeen=v;note(("VITALS known="+std::to_string(v.known)+" dead="+std::to_string(v.dead)+" caught="+std::to_string(v.caught)+" crouch="+std::to_string(v.crouch)+"\n").c_str());}}
                cache.local.flags|=vitalsFlags;
                // A call-out (the shout key), from the upper-body layer's two values.
                {bool callingNow=mod::vitals::calling(mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Basic_Upper_Type",callTypeVar),
                                                     mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Basic_Upper_Force_Type",callForceVar));
#ifdef MOD_FAKE_NETWORK
                    if(fakeCall)callingNow=true;   // mod_test_set_call: the fake porter calls out
#endif
                    if(callingNow!=callSeen){callSeen=callingNow;note(callingNow?"CALL the porter calls out\n":"CALL over\n");}
                    cache.local.flags|=callReport.flags(now,callingNow);}
                stages.enter("start",mod::nowUs());
            }
            bool jumped=cache.available&&(cache.local.flags&ds::Teleport);   // the provider's own flag, on the tick it rose
            if(cache.available) {
                // A jump flag must survive until a presence packet carrying it has been sent.
                if(cache.local.flags&ds::Teleport)cache.stickyTeleport=true;else if(cache.stickyTeleport)cache.local.flags|=ds::Teleport;
            }
            // The other players' sessions read this porter from here (each keeps the jump until it has sent it).
            if(others){mod::others::Local l;l.state=cache.local;l.available=cache.available;l.gated=cache.gated;l.jumped=jumped;l.sampledAt=cache.sampledAt;l.area=gameArea;
                if(gameContext&&cache.available)groupGaugesInto(l.state,now);   // group_signals: blood and stamina in presence (groupsignals.h)
#ifndef MOD_MUTANT_PHOTO_HIDES
                l=photoGuard.filterLocal(l);
#endif
                others->local(l);}
            if(game){poseAvailable=cache.available;poseReason=game->reason();}
            // Read-only, explicit per-process command; also usable with the ordinary self-tick provider.
            if(vehicleMonitor) {
                if(commandWaiting(vehicleCommand)) {
                    auto command=takeCommand(vehicleCommand,"vehicle");
                    note(vehicleMonitor->command(command,mod::runStamp(),clock)?"VEHICLE command accepted\n":"VEHICLE ignored command for another process or malformed command\n");
                }
                auto row=vehicleMonitor->tick(clock);if(!row.empty())note(row.c_str());
            }
            // Render at the actual apply time, not the preceding network iteration.
            core->frame(now);provider->applyRemote(cache.remote);
            // The delay follows the link (core): say so when it has moved, so a log shows what the link was like.
            if(core->connected()){uint32_t d=core->presentationDelayMs();if(d>notedDelay+30||d+30<notedDelay){
                std::ostringstream o;o<<"LINK partner shown "<<d<<" ms behind (was "<<notedDelay<<"), round trip "<<std::lround(core->rttMs())<<" ms\n";note(o.str().c_str());notedDelay=d;}}
            stage="cull wait";stages.enter("cull wait",mod::nowUs());
            if(twin&&gameContext)cullQuiet(now);
            repTickStart();
            stage="puppet";stages.enter("puppet",mod::nowUs());
            if(puppet&&gameContext) {
                if(!puppet->armed()&&std::filesystem::exists(puppetCommand)) {
                    auto command=readConfig(puppetCommand);
                    if(command=="spawn "+mod::runStamp()+"\n") {
                        if(!std::filesystem::remove(puppetCommand))throw std::runtime_error("cannot consume puppet command");
                        note("PUPPET command consumed for this process; one experiment only\n");puppet->arm();
                    } else if(!staleCommandNoted){note("PUPPET ignored command for another process\n");staleCommandNoted=true;}
                }
                puppet->tick(now,true);
#ifdef MOD_PUPPET_DOUBLE_RESOURCE
                if(puppet->actor()&&!ownedBody){
                    // Created visible and awake; the double backend takes only a parked body, so park it first.
                    ownedBody=puppet->actor();if(parkVisible)parkVisible(ownedBody,false);if(parkSleep)parkSleep(ownedBody,true);
                    note("BODY own body parked and ready for the double backend\n");}
#endif
            }
            stage="double";stages.enter("double",mod::nowUs());
            if(twin&&gameContext)tickTwin(now);
            // Join-at-host: runs only in the verified game callback. Moves the porter only with join_move native.
            if(config.joinAtHost&&gameContext){
                mod::join::Input input;input.enabled=true;input.gameThread=true;input.connected=core->connected();input.connection=core->connectionSerial();
                input.role=(config.role=="guest"||config.role=="client")?mod::join::Role::Guest:config.role=="host"?mod::join::Role::Host:mod::join::Role::None;
                input.localGameplay=cache.available&&!cache.gated&&twin&&gameEvent&&!inEvent;
                input.local=cache.local;input.host=core->latestPresence(now);
                if(auto plan=joinDecision.tick(input)){
                    if(!joinMover)note(mod::join::wouldMove(*plan).c_str());
                    else{note(mod::join::willMove(*plan).c_str());stage="join move";stages.enter("join move",mod::nowUs());note(joinMover->start(*plan,now).c_str());}
                }
                if(joinMover){stage="join settle";stages.enter("join settle",mod::nowUs());auto line=joinMover->tick(now);if(!line.empty())note(line.c_str());}
            }
            // End join dispatch.
            // Environment dispatch: reads are optional; writes require the independently attested callback.
            if(environmentReader&&(environmentSend||commandWaiting(environmentCommand))) {
                bool requested=false;
                if(commandWaiting(environmentCommand)) {
                    auto command=takeCommand(environmentCommand,"environment");
                    requested=mod::environment::readCommand(command,mod::runStamp());
                    if(!requested)note("ENVIRONMENT ignored command for another process or malformed command\n");
                }
                auto anchor=environmentSend&&gameContext?anchorNow():mod::puppet::Anchor{};
                bool gameplay=cache.available&&!cache.gated&&gameContext&&gameEvent&&!gameEvent()&&!(cache.local.flags&ds::PrivateRoom)&&
                    anchor.entity&&twin&&!doubleBusy(anchor.entity);
                std::array<double,3> position{cache.local.position[0],cache.local.position[2],cache.local.position[1]};
                if(!cache.available)position.fill(std::nan("")); // no stale porter position for a weather query in menus
                if(requested||(environmentSend&&gameplay&&now>=environmentReadAt)) {
                    auto observation=environmentReader->read(position);
                    // A host reads every second: log a reading only when it changed (or a test asked for it), not 3600 lines an hour.
                    auto envRow=mod::environment::row(observation);
                    if(requested||envRow!=environmentLastRow){note(envRow.c_str());environmentLastRow=envRow;}
                    environmentReadAt=now+1000;
                    if(environmentSend&&gameplay&&observation.available&&config.role=="host"){
                        ds::Environment sample{uint32_t(std::min<double>(ds::EnvironmentDayMs-1,std::llround(double(observation.hour)*3600000)))};
                        if(observation.weatherAvailable&&std::isfinite(observation.rainFromMap)){sample.haveRain=true;sample.rain=std::clamp(observation.rainFromMap,-ds::EnvironmentRainMax,ds::EnvironmentRainMax);}
                        core->sendEnvironment(sample,now);}
                }
                if(environmentSync&&gameContext&&now>=environmentApplyAt) {
                    environmentApplyAt=now+1000;
                    mod::environment::Input input;input.enabled=true;input.guest=config.role=="guest"||config.role=="client";
                    input.gameThread=gameContext;input.networkEnforced=gameContext; // dispatch Gate requires network_enforced==1
                    input.gameplay=gameplay;input.connected=core->connected();input.nowMs=now;input.host=core->latestEnvironment(now);input.gamePosition=position;
                    auto line=environmentSync->tick(input);if(!line.empty())note(line.c_str());
                }
                // Shared rain (guest): the host's last rain sample (sent every 30 s) is used for 40 s, placed at the
                // partner's position in this world.
                if(weatherShare&&gameContext) {
                    if(auto e=core->latestEnvironment(now);e&&e->haveRain){hostRain=e->rain;hostRainAt=now;}
                    if(hostRain&&now-hostRainAt>40000)hostRain.reset();
                    std::optional<std::array<double,3>> partnerAt;
                    if(cache.remote.visible){auto& r=cache.remote.state.position;partnerAt=std::array<double,3>{r[0],r[2],r[1]};}
                    weatherShare->tick(now,gameplay&&core->connected(),hostRain,partnerAt);
                }
            }
            // End environment dispatch.
            stage="cargo";stages.enter("cargo",mod::nowUs());
            if(twin&&gameContext)tickCargo(now);
            stage="carry";stages.enter("carry",mod::nowUs());   // ds3
            if(twin&&gameContext)tickCarry(now);
            stage="structures";stages.enter("structures",mod::nowUs());
            if(twin&&gameContext)tickStructures(now);
            stage="enemies";stages.enter("enemies",mod::nowUs());
            if(twin&&gameContext)tickEnemies(now);
            if(gameContext){tickBoard(now);tickGroupEnemies(now);tickGroupEnemyPositions(now);tickGroupVoidouts(now);tickGroupOrders(now);tickGroupReplays(now);tickGroupRoads(now);tickGroupFootpaths(now);}
            if(gameContext)tickGroupMaterials(now);
            if(gameContext)tickGroupTogether(now);
            if(gameContext)tickGroupWear(now);
            if(twin&&gameContext)tickEnemyPositions(now);
            if(gameContext)tickMuleGoto(now);
            stage="bts";stages.enter("bts",mod::nowUs());
            if(twin&&gameContext)tickBts(now);
            if(gameContext){tickFights(now);tickStoryBoss(now);}
            if(twin&&gameContext)tickVoidouts(now);
            stage="roads";stages.enter("roads",mod::nowUs());
            if(twin&&gameContext)tickRoads(now);
            stage="orders";stages.enter("orders",mod::nowUs());
            if(twin&&gameContext)tickOrders(now);
            if(twin&&gameContext)tickRewards(now);
            stage="story";stages.enter("story",mod::nowUs());
            if(gameContext)tickStory(now);
            tickGuard();
            stage="markers";stages.enter("markers",mod::nowUs());
            if(twin&&gameContext)tickMarkers(now);
            stage="likes";stages.enter("likes",mod::nowUs());
            if(twin&&gameContext)tickLikes(now);
            if(gameContext)tickGroupPings(now);
            if(gameContext)tickGroupSignals(now);
            if(gameContext)routeHandKey(now);   // H: carrying or the hand-over, before either tick looks at it
            if(gameContext)tickGroupHandover(now);
            if(gameContext)tickGroupRescue(now);
            if(gameContext)tickGestures(now);
            if(gameContext)tickGroupScan(now);
            if(gameContext)tickGroupCarry(now);
            stage="signals";stages.enter("signals",mod::nowUs());
            if(twin&&gameContext)tickSignals(now);
            stage="online";stages.enter("online",mod::nowUs());
            if(gameContext)tickOnline(now);
            stage="received";stages.enter("received",mod::nowUs());
            if(gameContext){tickReceived();tickLiveBuild(now);tickGroupSigns(now);tickGroupCargo(now);tickParked(now);}
            stage="ziplines";stages.enter("ziplines",mod::nowUs());
            if(gameContext)tickGroupZiplines(now);
            stage="offer";stages.enter("offer",mod::nowUs());
            if(gameContext)tickOffer(now);
            stage="test mode";stages.enter("test mode",mod::nowUs());
            if(gameContext)tickTestMode(now);
            stage="debug menu";stages.enter("debug menu",mod::nowUs());
            if(gameContext){tickDebugMenu(now);tickDebugPanel(now);tickDebugActions(now);tickVehicleBodies(now,gameContext);}
            stage="server page";stages.enter("server page",mod::nowUs());
            if(gameContext){tickServerInfo(now);tickTravel(now);}
            stage="map";stages.enter("map",mod::nowUs());
            if(gameContext){tickArea();tickPlayerMap(now);tickGroupMarkers(now);tickGroupRoster(now);tickHudMarkers(now);tickServerWorld(now);tickTow(now);tickReplayWatch(now);}
            tickPlayerColours();
            stage="chat";stages.enter("chat",mod::nowUs());
            if(gameContext){tickChat(now);tickQuickChat(now);}
            stage="spectate";stages.enter("spectate",mod::nowUs());
            if(gameContext)tickSpectate(now);
            stage="notices";stages.enter("notices",mod::nowUs());
            if(gameContext)tickNotices(now);
            stage="help";stages.enter("help",mod::nowUs());
            if(gameContext)tickHelp(now);
            if(gameContext){tickSpawners(now);tickArenaTrap(now);tickBosses(now);tickSpawnReg(now);tickTrapSteer(now);tickHandsWatch(now);
#ifndef MOD_FAKE_NETWORK
                tickLabTitans(now);
#endif
                tickAiTargetWatch(now);tickWriteWatch(now);tickRoomExit(now);tickBossState(now,gameContext);tickGodmode(now,gameContext);tickMuleAt(now,gameContext);tickBtAreas(now,gameContext);}
#ifndef COOP_RELEASE
            stage="feature module";stages.enter("feature module",mod::nowUs());
            if(gameContext&&featHost)featHost->tick(mod::nowMs());
#endif
            stage="cargo command";stages.enter("cargo command",mod::nowUs());
#ifdef MOD_FAKE_NETWORK
            // The fake world has no cargo calls, so nothing there takes puppet.cargo. It takes the one line whose effect is
            // the mod's own: catcherat_end for the fight this game shows for a visit (runSpawner). Every other line has no
            // handler here and is dropped, as it would be when it expires.
            while(gameContext&&commandInbox.pending("puppet.cargo")){
                auto spawn=mod::spawners::parse(*commandInbox.take("puppet.cargo"),mod::runStamp());
                if(spawn&&spawn->verb==mod::spawners::Verb::CatcherAtEnd&&fights&&fights->shown())runSpawner(*spawn,anchorNow(),gameContext);}
#endif
            if(cargoCreate&&gameContext&&commandWaiting(cargoCommand)) {
                auto text=takeCommand(cargoCommand,"cargo");
#ifndef COOP_RELEASE
                // The feature module's loader and the module see the line first (featOffer); a line they take reaches
                // no other handler. Here, between two module calls, is the reload's safe point on the game thread.
                if(featOffer(text))text.clear();
#endif
                auto id=mod::puppet::parseCargoCommand(text,mod::runStamp());auto anchor=anchorNow();
                auto give=mod::puppet::parseCargoCommand(text,mod::runStamp(),"give");
                auto erase=mod::puppet::parseCargoCommand(text,mod::runStamp(),"delete");
                auto list=mod::puppet::parseCargoCommand(text,mod::runStamp(),"list");
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfrate"))perfRate=uint8_t(std::min<uint32_t>(*v,9));
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfshadow"))perfShadow=uint8_t(std::min<uint32_t>(*v,9));
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfhide"))perfHideMetres=double(*v);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perffar"))perfFarMetres=double(*v);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"reptrace"))reptraceWanted=*v!=0;
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"replay")){
                    if(!replayCallsUsable())note("REPLAY unavailable: the functions differ\n");
                    else{replayWatch=true;
#ifdef _WIN32
                        uint64_t s=0;
                        if(*v&&sampler->read(sampler->base+0x7c0aff8,&s,8)&&s){reinterpret_cast<void(*)(uint64_t,uint64_t,bool,bool)>(sampler->base+0x33b80a0)(s,uint64_t(*v),false,false);note(("REPLAY asked the game to start mission "+std::to_string(*v)+"\n").c_str());}
#endif
                        note("REPLAY watching\n");}}
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"replaylog")){
                    replayLog=*v!=0;replayWatch=replayWatch||replayLog;
                    if(replayLog&&!mod::replayhooks::installed()){try{mod::replayhooks::install(*sampler);note("REPLAYLOG hooks on\n");}catch(const std::exception& e){note((std::string("REPLAYLOG unavailable: ")+e.what()+"\n").c_str());}}}
                if(auto exit=mod::roomexit::parse(text,mod::runStamp()))requestRoomExit(gameContext,*exit);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"privateroom")){replayWatch=true;
                    // Live bd4 and bd7: the exit (game-flow event 0x303767f9 sent directly) was followed by a fault in an
                    // entity update reading *(*(image+0x7be7980)+0x207c8)+0x28 (null) at 0x27ea61c and a hung main thread,
                    // also from a settled room. The game's own exit posts {0x52015c68, 0x303767f9} to the mission system
                    // (0x33bac50(*(S+0x60), ...), 0x33e60bc / 0x33e662c) after its own player-state steps. So 0 is refused;
                    // 2 asks the old direct exit anyway (lab, known to crash).
                    if(*v==1)requestPrivateRoom(true);
                    else if(*v==2)requestPrivateRoom(false);
                    else note("REPLAY private room exit refused: the direct exit crashed the game (bd4, bd7); privateroom 2 forces it (lab)\n");}
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"replaycode")){
                    // CODE (0x1f + row; ranking 0x24..0x2b), plus 256 for the game's flag call first (writeReplayCode).
                    replayWatch=true;const int32_t code=int32_t(*v&0xff);
                    note(writeReplayCode(code,(*v&0x100)!=0)?("REPLAY code "+std::to_string(code)+" written to the private room's blackboard\n").c_str():"REPLAY code not written: not in the private room, or the flag call's function differs\n");}
                if(auto boss=mod::arenaplan::parse(text,mod::runStamp())){
                    const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    const mod::arenaplan::Gate g{config.puppetProbe&&!cargoCommand.empty(),gameContext,
                        cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))};
                    mod::arenaplan::inspect(*sampler,*boss,g,mod::arenaplan::native(sampler->base),
                        [this](const std::string& row){note(row.c_str());});}
                if(auto c=mod::muleat::parse(text,mod::runStamp()))runMuleAt(*c,gameContext);
                if(auto c=mod::arenaload::parse(text,mod::runStamp()))runArenaLoad(*c,gameContext);
                if(auto c=mod::humanload::parse(text,mod::runStamp()))runHumanLoad(*c,gameContext);
                if(auto c=mod::bossapi::parse(text,mod::runStamp()))runBossLine(*c);
                if(auto c=mod::spawnreg::parse(text,mod::runStamp()))runSpawnLine(*c);
                if(auto a=mod::mstate::parseState(text,mod::runStamp()))runMState(*a);
                if(auto t=mod::mstate::parseReset(text,mod::runStamp()))runMReset(*t);
                if(auto m=mod::mstate::parseMembers(text,mod::runStamp()))runSpawnMembers(*m);
                if(mod::mstate::parsePorter(text,mod::runStamp()))runPorterState();
                if(auto n=mod::multitarget::parseInfo(text,mod::runStamp())){
                    if(config.puppetProbe&&!cargoCommand.empty())runTargetInfo(*n);else note("TARGETINFO refused: needs puppet_probe (the lab's command files)\n");}
                if(auto a=mod::multitarget::parseTarget(text,mod::runStamp()))runAiTarget(*a,gameContext);
                if(auto c=mod::writewatch::parse(text,mod::runStamp()))runWriteWatch(*c);
                if(auto t=mod::spawnreg::parseTrapLife(text,mod::runStamp())){if(config.puppetProbe&&!cargoCommand.empty())runTrapLife(*t);}
                if(const auto mode=mod::spawnreg::parseSpawnMode(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SPAWNMODE refused: needs puppet_probe (the lab's command files)\n");
                    else{spawnModeLab=*mode;note(*mode?"SPAWNMODE asked on: every kind's files load now (as the Strandbox opening does)\n":"SPAWNMODE asked off\n");
#ifndef MOD_FAKE_NETWORK
                        if(sampler&&gameContext)tickSpawnMode(mod::nowMs());
#endif
                    }}
                else if(const auto points=mod::groundz::parse(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("GROUNDZ refused: needs puppet_probe (the lab's command files)\n");
                    else if(!gameContext)note("GROUNDZ refused: not on the game thread\n");
                    else for(const auto& q:*points){const auto g=groundUnder(q[0],q[1],std::isnan(q[2])?std::nullopt:std::optional<double>(q[2]));
                        std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"GROUNDZ "<<q[0]<<" "<<q[1]<<" ";
                        if(g.found||!std::isnan(q[2]))o<<g.z;else o<<"none";o<<" "<<g.source<<"\n";note(o.str().c_str());}}
                else if(const auto kinds=mod::spawnreg::parsePreload(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SPAWNPRELOAD refused: needs puppet_probe (the lab's command files)\n");
                    else{spawnRegSetup();const uint64_t t=mod::nowMs();
                        for(const auto& kind:*kinds){
                            if(const auto b=mod::bossapi::kindNamed(kind)){bosses.preload(*b,t);note(("SPAWNPRELOAD "+kind+": its arena loads now, kept "+std::to_string(mod::bossapi::PreloadMs/60000)+" min\n").c_str());}
                            else if(spawnReg.preload(kind,t))note(("SPAWNPRELOAD "+kind+": its files load now, kept "+std::to_string(mod::spawnreg::PreloadMs/60000)+" min\n").c_str());
                            else note(("SPAWNPRELOAD "+kind+": nothing to load ahead ("+(mod::spawnreg::status(kind).empty()?std::string("resident, or placed by its own stream"):mod::spawnreg::status(kind))+")\n").c_str());}}}
                else if(const auto fog=mod::spawnreg::parseSceneFog(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SCENEFOG refused: needs puppet_probe (the lab's command files)\n");
                    else{sceneFogLab=*fog;sceneFog.want(*fog);placedSpheresAt=0;
                        note(*fog?"SCENEFOG off: each placed fight's parameter gets IsDisableWeatherControl (+0xb7) while it fights: its own rain is not renewed\n"
                                 :"SCENEFOG on: the placed fights' parameters get their own weather back\n");}}
                else if(mod::spawnreg::parseHuntNear(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("HUNTNEAR refused: needs puppet_probe (the lab's command files)\n");
                    else if(sampler&&cache.available){auto g=btAreasGate(gameContext);
                        const mod::btareas::Vec3 porter{cache.local.position[0],cache.local.position[2],cache.local.position[1]};   // presence axes to the game's
                        mod::btareas::huntNear(*sampler,porter,g,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);},
                            [this](const std::string& row){note(row.c_str());});}}
                if(auto v=mod::spawnreg::parseHandsWatch(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("HANDSWATCH refused: needs puppet_probe (the lab's command files)\n");
                    else{handsWatchOn=*v;handsWatchLog=0;handsWatchState.clear();handsWatchH.reset();handsWatchCrowd.reset();handsWatchGazer=0;handsWatchGazerBytes.reset();
                        note(*v?"HANDSWATCH on: the hunter manager, its crowd and the BT state logged on change, twice a second\n":"HANDSWATCH off\n");}}
                if(auto p=mod::arenakinds::parseProbe(text,mod::runStamp())){
                    const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    const mod::arenakinds::Gate g{config.puppetProbe&&!cargoCommand.empty(),gameContext,
                        cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))};
                    mod::arenakinds::probe(*sampler,*p,g,[this](const std::string& row){note(row.c_str());});}
                if(auto r=mod::multiboss::parse(text,mod::runStamp()))runMultiboss(*r,gameContext);
                if(auto c=mod::bossstate::parse(text,mod::runStamp()))runBossState(*c,gameContext);
                if(auto c=mod::unitcensus::parse(text,mod::runStamp()))runUnitCensus(*c,gameContext);
                if(auto v=mod::godmode::parse(text,mod::runStamp()))runGodmode(*v,gameContext);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"higgswatch")){   // higgswatch S: each owned Higgs every 10 s for S seconds (0: once)
                    if(config.puppetProbe&&!cargoCommand.empty()){note(mod::spawners::higgsWatch(*sampler,sampler->base,higgsMade).c_str());
                        higgsWatchUntil=*v?mod::nowMs()+uint64_t(*v)*1000:0;higgsWatchNext=mod::nowMs()+10000;}}
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"bosslife")){bossLifeSurvey=*v!=0;note(bossLifeSurvey?"BOSSLIFE survey on\n":"BOSSLIFE survey off\n");}
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"storybosshit");v&&*v>100&&*v<=200){
                    // "storybosshit 100+N": takes N percent off the story boss as group_bosses reads it (the titan, Higgs with
                    // group_boss_higgs), through the writer the sharing uses: the lab hit the catcher command cannot give.
                    mod::storyboss::Settings humans;humans.higgs=config.groupBossHiggs;humans.cliff=config.groupBossCliff;
                    humans.higgsUnitRva=config.groupBossHiggsUnitRva;humans.cliffUnitRva=config.groupBossCliffUnitRva;
                    auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    auto l=mod::storyboss::readLocal(*sampler,sampler->base,{0,0,0},0,true,false,replayFact()==1,u.flags,u.flagsKnown,true,humans);
                    std::string row="STORYBOSS test: ";
                    // As the sharing: never during a load, a Game Over or a cutscene (the boss's memory may be going).
                    if(!cache.available||cache.gated)row+="refused: not in play (a load, a Game Over or a cutscene)";
                    else if(l.understood&&!l.parts.empty()){
                        const float before=l.parts[0].percent,next=std::max(before-float(*v-100),mod::storyboss::Floor);
                        if(!(next<before))row+=std::string(mod::storyboss::kindName(l.kind))+" at "+std::to_string(before)+" %: at the floor, nothing written";
                        else try{mod::storyboss::nativeHurt(*sampler)(l.parts[0],next);
                            // The writer re-reads and may refuse: only a life that changed is a hit.
                            auto after=mod::storyboss::readLocal(*sampler,sampler->base,{0,0,0},0,true,false,replayFact()==1,u.flags,u.flagsKnown,true,humans);
                            const float now=after.understood&&!after.parts.empty()?after.parts[0].percent:before;
                            row+=now<before?std::string(mod::storyboss::kindName(l.kind))+" at "+std::to_string(before)+" % hurt by "+std::to_string(*v-100)+", now "+std::to_string(now)+" %"
                                           :std::string(mod::storyboss::kindName(l.kind))+" at "+std::to_string(before)+" %: the writer refused (life unchanged)";}
                        catch(const std::exception& e){row+=std::string("no writer: ")+e.what();}
                    }else row+="no understood story boss ("+l.refusalReason+")";
                    note((row+"\n").c_str());
                }
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfminlod"))perfMinLod=std::min<uint32_t>(*v,99);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfpbd"))perfPbd=std::min<uint32_t>(*v,999);
                if(give&&cargoGive){cargoGive(*give);note(("CARGO give id="+std::to_string(*give)+"\n").c_str());}
                else if(auto hand=mod::puppet::parseCargoCommand(text,mod::runStamp(),"hand");hand&&(*hand==6||*hand==7)&&anchor.entity) {
                    // Lab: the top case of the porter's back into a hand slot (6 left, 7 right) with the game's own calls,
                    // as its hand-to-carrier move does (27eb050): remove 2c50150(carrier, record, 0x4f, 1, 0), insert
                    // 2c7dbd0(carrier, slot, record, 2, 1). The case stays only while the player grips (both mouse buttons).
#ifdef _WIN32
                    static const uint8_t removeHead[8]={0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x89},insertHead[8]={0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57};
                    uint8_t got[8]{},got2[8]{};uint64_t comp=0,vt=0,carrier=0,slots=0,record=0;int32_t count=0;
                    bool ok=sampler->read(sampler->base+0x2c50150,got,8)&&!std::memcmp(got,removeHead,8)&&sampler->read(sampler->base+0x2c7dbd0,got2,8)&&!std::memcmp(got2,insertHead,8)
                        &&sampler->read(anchor.entity+0x54d0,&comp,8)&&comp&&sampler->read(comp,&vt,8)&&vt==sampler->base+0x3dd9750&&sampler->read(comp+0x50,&carrier,8)&&carrier
                        &&sampler->read(carrier+0x10,&count,4)&&count>0&&count<64&&sampler->read(carrier+0x18,&slots,8)&&slots;
                    for(int32_t i=0;ok&&i<count&&!record;++i){uint64_t slot=0;uint8_t type=0;int32_t stacks=0;uint64_t arr=0;
                        if(!sampler->read(slots+8ull*uint32_t(i),&slot,8)||!slot||!sampler->read(slot+1,&type,1)||type!=1)continue;
                        if(!sampler->read(slot+0x18,&stacks,4)||stacks<=0||stacks>16||!sampler->read(slot+0x20,&arr,8))break;
                        uint64_t stack=0;int32_t n=0;uint64_t recs=0;
                        if(sampler->read(arr+8ull*uint32_t(stacks-1),&stack,8)&&stack&&sampler->read(stack+0x10,&n,4)&&n>0&&n<=32&&sampler->read(stack+0x18,&recs,8))
                            sampler->read(recs+8ull*uint32_t(n-1),&record,8);}
                    if(!ok||!record)note("CARGO hand refused: no carrier, no back case or the calls differ\n");
                    else{reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t,uint64_t)>(sampler->base+0x2c50150)(carrier,record,0x4f,1,0);
                        reinterpret_cast<void(*)(uint64_t,uint32_t,uint64_t,int32_t,uint8_t)>(sampler->base+0x2c7dbd0)(carrier,uint32_t(*hand),record,2,1);
                        std::ostringstream o;o<<"CARGO hand "<<*hand<<": record 0x"<<std::hex<<record<<" moved\n";note(o.str().c_str());}
#endif
                }
                else if(auto load=mod::puppet::parseCargoCommand(text,mod::runStamp(),"tocart");load&&*load>0&&*load<=12&&anchor.entity&&anchor.pose.available) {
                    // Lab: the top N cases of the porter's back onto the nearest attached cart (its one slot, type 0) with
                    // the game's own calls (remove 2c50150 as above, insert 2c7dbd0(cart carrier, 0, record, 2, 1)).
#ifdef _WIN32
                    static const uint8_t removeHead[8]={0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x89},insertHead[8]={0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57};
                    uint8_t got[8]{},got2[8]{};uint64_t comp=0,vt=0,carrier=0,slots=0;int32_t count=0;
                    bool ok=sampler->read(sampler->base+0x2c50150,got,8)&&!std::memcmp(got,removeHead,8)&&sampler->read(sampler->base+0x2c7dbd0,got2,8)&&!std::memcmp(got2,insertHead,8)
                        &&sampler->read(anchor.entity+0x54d0,&comp,8)&&comp&&sampler->read(comp,&vt,8)&&vt==sampler->base+0x3dd9750&&sampler->read(comp+0x50,&carrier,8)&&carrier
                        &&sampler->read(carrier+0x10,&count,4)&&count>0&&count<64&&sampler->read(carrier+0x18,&slots,8)&&slots;
                    uint64_t cart=0;double best=1e18;auto here=mod::puppet::transform(anchor.pose).position;
                    for(auto& c:mod::carts::read(*sampler,sampler->base))if(c.attached){double d=0;for(int k=0;k<3;++k)d+=(c.position[k]-here[k])*(c.position[k]-here[k]);if(d<best){best=d;cart=c.carrier;}}
                    unsigned moved=0;
                    for(uint32_t n=0;ok&&cart&&n<*load;++n){uint64_t record=0;
                        for(int32_t i=0;i<count&&!record;++i){uint64_t slot=0;uint8_t type=0;int32_t stacks=0;uint64_t arr=0;
                            if(!sampler->read(slots+8ull*uint32_t(i),&slot,8)||!slot||!sampler->read(slot+1,&type,1)||type!=1)continue;
                            if(!sampler->read(slot+0x18,&stacks,4)||stacks<=0||stacks>16||!sampler->read(slot+0x20,&arr,8))break;
                            uint64_t stack=0;int32_t k=0;uint64_t recs=0;
                            if(sampler->read(arr+8ull*uint32_t(stacks-1),&stack,8)&&stack&&sampler->read(stack+0x10,&k,4)&&k>0&&k<=32&&sampler->read(stack+0x18,&recs,8))
                                sampler->read(recs+8ull*uint32_t(k-1),&record,8);}
                        if(!record)break;
                        reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t,uint64_t)>(sampler->base+0x2c50150)(carrier,record,0x4f,1,0);
                        reinterpret_cast<void(*)(uint64_t,uint32_t,uint64_t,int32_t,uint8_t)>(sampler->base+0x2c7dbd0)(cart,0,record,2,1);++moved;}
                    note(("CARGO tocart: "+std::to_string(moved)+" cases moved"+(cart?"\n":" (no attached cart)\n")).c_str());
#endif
                }
                else if(erase&&cargoDelete){cargoDelete(*erase);note(("CARGO delete id="+std::to_string(*erase)+"\n").c_str());}
                else if(auto code=mod::puppet::parseCargoCommand(text,mod::runStamp(),"part");code&&partToggle&&ownEntity) {
                    // Research: "part <index*2+on> <stamp>" switches one art part of the own body.
                    bool ok=partToggle(ownEntity,*code/2,*code&1);
                    note(("PART "+std::to_string(*code/2)+(*code&1?" on":" off")+(ok?"\n":" failed\n")).c_str());
                }
                else if(auto stream=mod::puppet::parseCargoCommand(text,mod::runStamp(),"stream");stream) {
#ifdef _WIN32
                    // Research: the game's own save sections over a memory buffer (game_offsets.md, "Save sections").
                    // "stream 1" writes the weather forecast section to stream-weather.bin beside the command file,
                    // "stream 2" reads that file into this game's forecast, "stream 3" writes it again as
                    // stream-weather-after.bin (to compare).
                    const uint64_t base=sampler->base;uint64_t forecast=0;auto file=rideCommand.parent_path()/(*stream==3?"stream-weather-after.bin":"stream-weather.bin");
                    if(!sampler->read(base+0x7bf83b8,&forecast,8)||!forecast)note("STREAM no forecast object\n");
                    else if(*stream==1||*stream==3){
                        static std::vector<uint8_t> buffer(1<<20);alignas(16) static uint8_t memory[0x30],writer[0x1000];
                        std::memset(memory,0,sizeof memory);std::memset(writer,0,sizeof writer);
                        reinterpret_cast<void(*)(void*,uint8_t,void*,int32_t)>(base+0x18fc750)(memory,1,buffer.data(),int32_t(buffer.size()));
                        reinterpret_cast<void(*)(void*,void*,uint32_t,uint32_t)>(base+0x1d3d420)(writer,memory,0x40,0x2000);
                        reinterpret_cast<void(*)(void*,void*)>(base+0x2e1e990)(reinterpret_cast<void*>(forecast),writer);
                        reinterpret_cast<void(*)(void*)>(base+0x1d3e8d0)(writer);
                        uint64_t begin=0,cursor=0;std::memcpy(&begin,memory+0x18,8);std::memcpy(&cursor,memory+0x20,8);size_t n=size_t(cursor-begin);
                        if(n>buffer.size())n=0;
                        std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(buffer.data()),std::streamsize(n));
                        uint32_t sum=0;for(size_t i=0;i<n;++i)sum=sum*31+buffer[i];
                        std::ostringstream o;o<<"STREAM wrote weather section: "<<n<<" bytes, sum "<<std::hex<<sum<<std::dec<<"\n";note(o.str().c_str());
                    }
                    else if(*stream==2){
                        std::ifstream in(file,std::ios::binary);static std::vector<uint8_t> buffer;buffer.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
                        if(buffer.empty())note("STREAM no file to read\n");
                        else{
                            alignas(16) static uint8_t memory[0x30],reader[0x200];std::memset(memory,0,sizeof memory);std::memset(reader,0,sizeof reader);
                            reinterpret_cast<void(*)(void*,uint8_t,void*,int32_t)>(base+0x18fc750)(memory,0,buffer.data(),int32_t(buffer.size()));
                            reinterpret_cast<void(*)(void*,uint16_t,void*,uint32_t)>(base+0x1d3d270)(reader,0,memory,uint32_t(buffer.size()));
                            reinterpret_cast<void(*)(void*,void*)>(base+0x2e12520)(reinterpret_cast<void*>(forecast),reader);
                            std::ostringstream o;o<<"STREAM read weather section: "<<buffer.size()<<" bytes\n";note(o.str().c_str());
                        }
                    }
#endif
                }
                else if(auto churn=mod::puppet::parseCargoCommand(text,mod::runStamp(),"gear");churn&&gears) {
                    // Test: "gear 1" hides and shows the partner's gear copies 40 times; "gear 2" removes them all
                    // (the mirror makes them again), 10 times, 6 s apart. To find what upsets the game's culling tree.
                    gearChurnMode=*churn;gearChurnLeft=*churn==1?80:10;gearChurnAt=0;
                    note(("GEAR test: churn mode "+std::to_string(*churn)+"\n").c_str());
                }
                else if(auto up=mod::puppet::parseCargoCommand(text,mod::runStamp(),"upgrade");up) {
                    // Test: "upgrade 0" lists this porter's and the partner's structures with their levels;
                    // "upgrade ID" takes structure ID one level up as its menu would (materials delivered, level-up queued).
                    try{
                        uint64_t manager=0;sampler->read(sampler->base+0x7bf4960,&manager,8);if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
                        auto all=mod::structures::readTable(*sampler,manager,sampler->base,imageSize);auto api=mod::roads::nativeLevels(*sampler);std::ostringstream o;
                        for(auto& r:all){
                            if(r.id<mod::structures::PlayerFirst)continue;
                            if(!*up){o<<"STRUCT id "<<r.id<<" type "<<int(r.type)<<" state "<<int(r.state)<<" level "<<r.level<<" at "<<int(r.at.position[0])<<","<<int(r.at.position[1])<<" own";for(auto v:r.own)o<<" "<<v;o<<"\n";}
                            else if(r.id==*up){o<<"STRUCT test: upgrade of "<<r.id<<" from level "<<r.level<<": "<<api.upgrade(r.object,r.level+1)<<"\n";}
                            else if(*up>=1000000&&r.id==(*up-1000000)/10){mod::roads::Set s{};s[(*up-1000000)%10%6]=50;api.deliver(r.object,s);o<<"STRUCT test: 50 of material "<<(*up-1000000)%10<<" delivered to "<<r.id<<"\n";}
                        }
                        note(o.str().empty()?"STRUCT test: nothing\n":o.str().c_str());
                    }catch(const std::exception& e){note((std::string("STRUCT test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto sp=mod::puppet::parseCargoCommand(text,mod::runStamp(),"supply");sp) {
                    // Test (groupsupply.h): "supply 0" lists the structures with an online id (key, record id, owner,
                    // level, durability, this porter's, listed, others' materials and his repairs); "supply 2000000 +
                    // ID*10 + M" (10000000 + ID*10 + M for an ID of 100000 or more) repairs structure ID with 50 of material M as this porter (the menu's routines);
                    // "supply 3000000 + ID" wears it to half its durability (a lab write, to see a repair arrive).
                    try{
                        uint64_t manager=0;sampler->read(sampler->base+0x7bf4960,&manager,8);if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
                        auto table=mod::structures::readTable(*sampler,manager,sampler->base,imageSize);auto all=mod::groupsupply::read(*sampler,sampler->base,imageSize);std::ostringstream o;
                        auto idOf=[&](uint64_t object){for(auto& r:table)if(r.object==object)return r.id;return 0u;};
                        auto list=[&](const mod::groupsupply::Set& s){std::string x;for(auto v:s)x+=" "+std::to_string(v);return x;};
                        for(auto& s:all){
                            const uint32_t id=idOf(s.object);
                            if(!*sp)o<<"SUPPLY key "<<s.key<<" id "<<id<<" type "<<int(s.type)<<" owner "<<int(s.owner)<<" level "<<s.level<<"/"<<s.top<<" durability "<<s.durability
                                   <<" own"<<list(s.own)<<" listed"<<list(s.listed)<<" net"<<list(s.net)<<" repair"<<list(s.repair)<<"\n";
                            else if(*sp>=3000000&&*sp<10000000&&id==*sp-3000000){
                                uint64_t config=0;float most=0;const uint32_t i=std::min<uint32_t>(std::max<uint32_t>(s.level,1)-1,4);
                                if(sampler->read(s.object+0x90,&config,8)&&config&&sampler->read(config+0xa0+4*i,&most,4)&&std::isfinite(most)&&most>0){
                                    float half=most/2;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                                    std::memcpy(reinterpret_cast<void*>(s.object+0xd8),&half,4);
#endif
                                    o<<"SUPPLY test: "<<id<<" worn from "<<s.durability<<" to "<<half<<" of "<<most<<"\n";}
                                else o<<"SUPPLY test: "<<id<<" does not wear\n";}
                            else if(((*sp>=2000000&&*sp<3000000)||*sp>=10000000)&&id==(*sp-(*sp>=10000000?10000000:2000000))/10){
                                if(!supplyApi&&!supplyTried){supplyTried=true;try{supplyApi=mod::groupsupply::nativeApi(*sampler);}catch(const std::exception& e){o<<"SUPPLY unavailable: "<<e.what()<<"\n";}}
                                if(supplyApi){mod::groupsupply::Set c{};c[*sp%10%6]=50;const float a=supplyApi->deliverRepair(s.object,c);
                                    o<<"SUPPLY test: 50 of material "<<*sp%10%6<<" repaired into "<<id<<": durability +"<<a<<"\n";}}
                        }
                        note(o.str().empty()?"SUPPLY test: nothing\n":o.str().c_str());
                    }catch(const std::exception& e){note((std::string("SUPPLY test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto vo=mod::puppet::parseCargoCommand(text,mod::runStamp(),"voidout");vo&&anchor.pose.available) {
                    // Test: "voidout 0" lists the craters; "voidout N" adds a crater of N metres 70 m ahead of this porter
                    // (area: the one an existing crater names, or 0), as the partner's crater would be added.
                    auto table=mod::voidout::read(*sampler,sampler->base);std::ostringstream o;
                    o<<"VOIDOUT test: "<<(table.readable?"":"(unreadable) ")<<table.craters.size()<<" craters, counter "<<table.counter<<"\n";
                    for(auto& k:table.craters)o<<"VOIDOUT crater "<<k.id<<" at "<<int(k.position[0])<<","<<int(k.position[1])<<","<<int(k.position[2])<<" r "<<k.radius<<" area "<<k.area<<(k.active?" active":"")<<(k.disabled?" disabled":"")<<"\n";
                    if(*vo){
                        try{auto add=mod::voidout::nativeAdd(*sampler,[this](const std::string& row){note(row.c_str());});auto t=mod::puppet::transform(anchor.pose);mod::voidout::Crater k;k.radius=float(*vo);
                            for(int i=0;i<3;++i)k.position[size_t(i)]=t.position[size_t(i)]+70*double(t.rotation[size_t(3+i)]);
                            k.area=mod::voidout::nativeArea(*sampler)();k.yaw=0.7f;o<<"VOIDOUT test: area "<<k.area<<"\n";
                            // N >= 1000: a crater of N-1000 metres that the mod treats as this game's own voidout (sent to the partner).
                            bool own=*vo>=1000;if(own)k.radius=float(*vo-1000);
                            auto id=add(k);if(id&&!own)voidSync.applied(id);o<<"VOIDOUT test: crater "<<id<<(id?" added":" refused")<<(own?" as this game's own":"")<<"\n";}
                        catch(const std::exception& e){o<<"VOIDOUT test unavailable: "<<e.what()<<"\n";}
                    }
                    note(o.str().c_str());
                }
                else if(auto pv=mod::puppet::parseCargoCommand(text,mod::runStamp(),"paver");pv) {
                    // Test: "paver 0" lists the auto-pavers; "paver ID*10+K" delivers 100 of material K to paver ID as
                    // this player would at its terminal; "paver 1000000+ID" delivers everything it still needs.
                    try{
                        auto api=mod::roads::nativeApi(*sampler);auto all=mod::roads::readPavers(*sampler,sampler->base);
                        uint32_t id=*pv>=1000000?*pv-1000000:*pv/10;std::ostringstream o;
                        if(!*pv){
                            o<<"ROAD test: "<<all.size()<<" pavers\n";
                            for(auto& p:all){auto need=api.missing(p.address);double at[3]{};sampler->read(p.address+0x40,at,24);
                                o<<"ROAD paver "<<p.id<<" level "<<p.level<<" at "<<int(at[0])<<","<<int(at[1])<<" own";for(auto v:p.own)o<<" "<<v;o<<" net";for(auto v:p.net)o<<" "<<v;o<<" needs";for(auto v:need)o<<" "<<v;int32_t pending[6]{};if(sampler->read(p.address+0x524,pending,sizeof pending)){o<<" online pending";for(auto v:pending)o<<" "<<v;}o<<"\n";}
                        }else{
                            bool found=false;
                            for(auto& p:all)if(p.id==id){found=true;mod::roads::Set s{};if(*pv>=1000000)s=api.missing(p.address);else s[*pv%10%mod::roads::Kinds]=100;
                                api.deliver(p.address,s);o<<"ROAD test: delivered to paver "<<id<<":";for(auto v:s)o<<" "<<v;o<<"\n";}
                            if(!found)o<<"ROAD test: no paver "<<id<<"\n";
                        }
                        note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("ROAD test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto gz=mod::puppet::parseCargoCommand(text,mod::runStamp(),"gazer");gz&&anchor.pose.available) {
                    // Test: "gazer 1" destroys the nearest living gazer the way a partner's kill does ("gazer 2": the nearest with a body).
                    auto at=mod::puppet::transform(anchor.pose).position;double best=1e18;uint64_t pick=0;uint32_t lod=0;
                    for(auto& g:mod::bts::readGazers(*sampler,sampler->base)){
                        double p[3]{};if(!(g.life>0)||mod::bts::dynamic(g.flags)||(*gz==2&&g.lod!=2)||!sampler->read(g.address+0x28,p,24))continue;
                        double d=(p[0]-at[0])*(p[0]-at[0])+(p[1]-at[1])*(p[1]-at[1]);if(d<best){best=d;pick=g.address;lod=g.lod;}
                    }
                    try{if(pick)mod::bts::nativeDestroy(*sampler)(pick);}catch(const std::exception&){pick=0;}
                    std::ostringstream o;o<<"BT test: "<<(pick?"destroyed the nearest gazer":"no living gazer")<<" at "<<std::sqrt(best)<<" m lod "<<lod<<"\n";note(o.str().c_str());
                }
                else if(auto catcher=mod::puppet::parseCargoCommand(text,mod::runStamp(),"catcher");catcher) {
                    // Research: the game's catcher (boss BT) control command: 0 bring at the player, 1 return, 4 force off.
                    uint8_t got[7]{};static const uint8_t want[7]={0x40,0x55,0x48,0x8d,0x6c,0x24,0xa9};
                    if(sampler->read(sampler->base+0x2a928c0,got,7)&&!std::memcmp(got,want,7)){
                        if(*catcher>=100){
                            // "catcher 100+N": takes N percent off this game's first catcher, as a hit here would.
                            auto all=mod::bts::readCatchers(*sampler,sampler->base);
                            if(!all.empty()){float next=std::max(all[0].percent-float(*catcher-100),mod::bts::HealthSync::Floor);mod::bts::nativeHurt(*sampler)(all[0],next);}
                            note(all.empty()?"BT test: no catcher with a body\n":("BT test: catcher at "+std::to_string(all[0].percent)+" % hurt by "+std::to_string(*catcher-100)+"\n").c_str());
                        }else{
                        reinterpret_cast<void(*)(uint8_t)>(sampler->base+0x2a928c0)(uint8_t(*catcher));
                        note(("BT test: catcher command "+std::to_string(*catcher)+"\n").c_str());
                        }
                    }else note("BT test: catcher command function differs\n");
                }
                else if(auto del=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cartdel");del) {
                    // Research: remove a GameActor by id the way the cargo manager removes a cart whose record went away
                    // (0x2c94a1b): 0x22fbd10(GameActor manager *(image+0x7bbb8c0), &id) -> true when its unit removed it.
                    uint64_t actors=0;uint8_t got[8]{};static const uint8_t want[8]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c};
                    if(sampler->read(sampler->base+0x7bbb8c0,&actors,8)&&actors&&sampler->read(sampler->base+0x22fbd10,got,8)&&!std::memcmp(got,want,8)){
                        uint32_t id=*del;bool ok=reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(sampler->base+0x22fbd10)(actors,&id);
                        note(("CART test: remove actor "+std::to_string(id)+(ok?" done\n":" not found\n")).c_str());
                    }else note("CART test: removal function differs\n");
                }
                else if(auto move=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cartmove");move&&anchor.pose.available) {
                    // Research: every floating carrier (a cargo-manager carrier of type 2, entity = carrier +0x20 - 0x20,
                    // vtable image+0x3d5fed0) put N m east of this porter with the game's SetWorldTransform (0x2361ea0).
                    uint64_t manager=0,list=0;int32_t count=0;unsigned moved=0;
                    if(sampler->read(sampler->base+0x7bf4968,&manager,8)&&manager&&sampler->read(manager+0x46d280,&count,4)&&sampler->read(manager+0x46d288,&list,8)&&list&&count>0&&count<4096){
                        for(int32_t i=0;i<count;++i){uint64_t c=0,inner=0,vt=0;uint32_t type=0;
                            if(!sampler->read(list+8ull*i,&c,8)||!c||!sampler->read(c,&type,4)||type!=2||!sampler->read(c+0x20,&inner,8)||!inner)continue;
                            uint64_t e=inner-0x20;if(!sampler->read(e,&vt,8)||vt!=sampler->base+0x3d5fed0)continue;
                            auto t=mod::puppet::transform(anchor.pose);t.position[0]+=double(*move);
                            // The game's own cart placement (0x2cb2e00) teleports the entity with a message (vtable
                            // image+0x3dd96b8, +8 byte 0, +0x10 position, +0x28 rotation) sent by 0x235c990(entity, &msg, 0).
                            alignas(16) uint8_t msg[0x60]{};uint64_t mv=sampler->base+0x3dd96b8;std::memcpy(msg,&mv,8);
                            std::memcpy(msg+0x10,t.position.data(),24);std::memcpy(msg+0x28,t.rotation.data(),36);
                            reinterpret_cast<void(*)(uint64_t,uint8_t*,uint32_t)>(sampler->base+0x235c990)(e,msg,0);++moved;}}
                    note(("CART test: moved "+std::to_string(moved)+" carts\n").c_str());
                }
                else if(auto link=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cartlink");link&&anchor.entity&&anchor.pose.available) {
                    // Research (game_offsets.md, floating carriers): the game's one link routine 0x265a260(cart, entity or 0,
                    // bool), as Attach and Detach Carrier call it. "cartlink 0": the nearest cart let go; 1: linked to this
                    // porter; 2: linked to the vehicle he rides. The cart's mode (+0x698: 1 ridden, 2 pulled) and puller id
                    // (+0x77c) are logged before and after.
#ifdef _WIN32
                    uint8_t got[14]{};static const uint8_t want[14]={0x40,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0x48,0x8b,0xf1};
                    const mod::carts::Cart* best=nullptr;double bestD=1e18;auto all=mod::carts::read(*sampler,sampler->base);auto here=mod::puppet::transform(anchor.pose).position;
                    for(auto& c:all){double d=std::hypot(c.position[0]-here[0],c.position[1]-here[1]);if(c.entity&&d<bestD){bestD=d;best=&c;}}
                    uint64_t target=*link==1?anchor.entity:*link==2?(localVehicle.riding?localVehicle.entity:0):0;
                    if(*link==3){std::ostringstream o;o<<"CART list "<<all.size()<<" carts";
                        for(auto& c:all){uint32_t m=0,id=0;if(c.entity){sampler->read(c.entity+0x698,&m,4);sampler->read(c.entity+0x77c,&id,4);}
                            o<<" | id "<<c.id<<" at "<<int(c.position[0])<<","<<int(c.position[1])<<","<<int(c.position[2])<<" attached "<<c.attached<<" mode "<<m<<" puller 0x"<<std::hex<<id<<std::dec;}
                        note((o.str()+"\n").c_str());}
                    else if(!sampler->read(sampler->base+0x265a260,got,14)||std::memcmp(got,want,14))note("CART link refused: the link routine differs\n");
                    else if(!best||bestD>30)note("CART link: no cart within 30 m\n");
                    else if(*link==2&&!target)note("CART link: this porter rides no vehicle\n");
                    else{
                        auto mode=[&]{uint32_t m=0,id=0;sampler->read(best->entity+0x698,&m,4);sampler->read(best->entity+0x77c,&id,4);std::ostringstream o;o<<"mode "<<m<<" puller 0x"<<std::hex<<id;return o.str();};
                        std::string before=mode();
                        reinterpret_cast<void(*)(uint64_t,uint64_t,bool)>(sampler->base+0x265a260)(best->entity,target,false);
                        std::ostringstream o;o<<"CART link "<<*link<<" cart "<<best->id<<" at "<<int(bestD)<<" m: "<<before<<" -> "<<mode()<<"\n";note(o.str().c_str());}
#else
                    note("CART link needs the game\n");
#endif
                }
                else if(auto cart=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cart");cart&&anchor.pose.available) {
                    // Research: the game's floating-carrier creation (0x2669710(&id, request)): a 0x70-byte request that it
                    // hands to the GameActor manager as actor type 9. Request: +0 position (3 f64), +0x18 rotation
                    // (9 f32), +0x40 variant word (0xffff: default), +0x48 the carrier's cargo record (none here), +0x50
                    // id (the image's default at 0x4af1150), +0x54/+0x55 bytes, +0x58 level-2 flag. "cart N": N m east.
                    uint8_t got[8]{};static const uint8_t want[8]={0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48};
                    if(sampler->read(sampler->base+0x2669710,got,8)&&!std::memcmp(got,want,8)){
                        alignas(16) uint8_t request[0x70]{};auto t=mod::puppet::transform(anchor.pose);t.position[0]+=double(*cart);
                        std::memcpy(request,t.position.data(),24);std::memcpy(request+0x18,t.rotation.data(),36);
                        uint16_t variant=0xffff;std::memcpy(request+0x40,&variant,2);
                        uint32_t id=0;sampler->read(sampler->base+0x4af1150,&id,4);std::memcpy(request+0x50,&id,4);
                        uint32_t out=0;reinterpret_cast<uint32_t*(*)(uint32_t*,const uint8_t*)>(sampler->base+0x2669710)(&out,request);
                        std::ostringstream o;o<<"CART test: requested at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<" id "<<out<<"\n";note(o.str().c_str());
                    }else note("CART test: creation function differs\n");
                }
                else if(auto reason=mod::puppet::parseCargoCommand(text,mod::runStamp(),"catcherend");reason) {
                    // Research: the game's end-of-fight message to every active catcher (0x2a6cf20(manager, -1, &reason,
                    // 0, 0)); the reasons it is called with differ in what the fight leaves (a cleared sphere or not).
                    uint8_t got[8]{};static const uint8_t want[8]={0x4c,0x8b,0xdc,0x55,0x53,0x49,0x8d,0x6b};uint64_t manager=0;
                    if(sampler->read(sampler->base+0x2a6cf20,got,8)&&!std::memcmp(got,want,8)&&sampler->read(sampler->base+0x7bee060,&manager,8)&&manager){
                        uint32_t hash=*reason;reinterpret_cast<void(*)(uint64_t,int32_t,const uint32_t*,uint32_t,uint32_t)>(sampler->base+0x2a6cf20)(manager,-1,&hash,0,0);
                        note(("BT test: catcher end reason "+std::to_string(hash)+"\n").c_str());
                    }else note("BT test: catcher end function differs\n");
                }
                else if(auto rain=mod::puppet::parseCargoCommand(text,mod::runStamp(),"rain");rain&&anchor.pose.available) {
                    // Test: "rain <seconds>" places the game's own timed rain around this porter (the influence the shared
                    // rain uses), so a host can have timefall on demand.
                    try{
                        auto api=mod::weather::nativeApi(*sampler);auto at=mod::puppet::transform(anchor.pose).position;
                        bool ok=api.influence(mod::weather::Mode::Rain,at,250.f,float(std::min<uint32_t>(*rain,900)),0);
                        std::ostringstream o;o<<"WEATHER test: rain for "<<*rain<<" s at "<<at[0]<<","<<at[1]<<","<<at[2]<<(ok?" placed":" refused")<<"\n";note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("WEATHER test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto lose=mod::puppet::parseCargoCommand(text,mod::runStamp(),"unitlose");lose) {
                    // Test: "unitlose <mission id * 10 + n>" removes this game's cargo of unit n and leaves the unit undelivered
                    // (so the player can only make a partial hand-in).
                    uint64_t id=*lose/10;uint8_t n=uint8_t(*lose%10);unsigned removed=0;uint64_t manager=0;
                    if(cargoDelete&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))
                            if(r.mission==id&&r.unit==n){cargoDelete(r.index);++removed;}
                    std::ostringstream o;o<<"ORDER test: cargo of unit "<<int(n)<<" of "<<std::hex<<id<<std::dec<<" removed ("<<removed<<")\n";note(o.str().c_str());
                }
                else if(auto info=mod::puppet::parseCargoCommand(text,mod::runStamp(),"loadinfo");info) {
                    // Test: "loadinfo <mission id>" logs every cargo record of that order as the shared load reads it, whether
                    // the record is in the manager's list of order cargo (+0x46d330), and the order's own flag word (+0x30).
                    uint64_t manager=0;unsigned n=0;
                    if(cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager){
                        int32_t listed=0;uint64_t list=0;sampler->read(manager+0x46d330,&listed,4);sampler->read(manager+0x46d338,&list,8);
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords)){
                            if(r.mission!=*info)continue;
                            uint64_t at=manager+0x20+0x240ull*r.index;bool in=false;
                            for(int32_t i=0;i<listed&&i<8192&&!in;++i){uint64_t p=0;in=sampler->read(list+8ull*i,&p,8)&&p==at;}
                            std::ostringstream o;o<<"ORDERLOAD info record "<<r.index<<std::hex<<" handle 0x"<<r.slot<<" unit "<<std::dec<<int(r.unit)<<" location "<<int(mod::cargo::location(r))<<" kind "<<int(mod::cargo::kind(r))
                                <<" type "<<int(r.type)<<std::hex<<" name 0x"<<r.hash<<" item 0x"<<r.item<<" flags 0x"<<r.flags<<" 0x"<<r.flags2<<std::dec<<" life "<<r.life[0]<<" "<<r.life[1]<<" listed "<<in
                                <<" at "<<r.position[0]<<","<<r.position[1]<<","<<r.position[2]<<"\n";note(o.str().c_str());++n;}
                    }
                    std::map<uint64_t,uint8_t> details;uint64_t system=0,array=0,data=0;int32_t count=0;uint32_t flags=0;bool found=false;
                    if(sampler->read(sampler->base+0x7c0aff8,&system,8)&&system&&sampler->read(system+0x108,&array,8)&&array&&sampler->read(array,&count,4)&&sampler->read(array+8,&data,8)&&data)
                        for(int32_t i=0;i<count&&i<8192&&!found;++i){uint64_t id=0;if(sampler->read(data+0xa0ull*i+0x38,&id,8)&&id==*info)found=sampler->read(data+0xa0ull*i+0x30,&flags,4);}
                    uint16_t state=0;for(auto& o:mod::orders::readOrders(*sampler,sampler->base,details))if(o.id==*info)state=o.state;
                    std::ostringstream o;o<<"ORDERLOAD info order "<<std::hex<<*info<<": "<<std::dec<<n<<" cargo record(s), state "<<state<<std::hex<<", order flags 0x"<<(found?flags:0xffffffffu)
                        <<std::dec<<", mirrored here "<<orderLoads.mirrored(*info)<<", waiting cases "<<orderLoads.waiting()<<"\n";note(o.str().c_str());
                }
                else if(auto save=mod::puppet::parseCargoCommand(text,mod::runStamp(),"loadsave");save) {
                    // Test: "loadsave <mission id * 100 + n>" remembers unit n's case of that order as a partner would be told
                    // of it; "loadmake 0" then makes it again 2 m behind the porter (after `unitlose` removed the original).
                    uint64_t id=*save/100;uint8_t n=uint8_t(*save%100);uint64_t manager=0;loadSaved.reset();
                    if(cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))if(r.mission==id&&r.unit==n&&!loadSaved){
                            mod::cargo::Placement p{r.hash,r.position,1};p.mission=r.mission;p.unit=r.unit;p.type=r.type;p.item=r.item;p.flags=r.flags;p.flags2=r.flags2;p.life[0]=r.life[0];p.life[1]=r.life[1];
                            if(auto tag=mod::orderload::tagOf(p)){mod::orderload::Case c;c.tag=*mod::orderload::decode(mod::orderload::encode(*tag));c.name=r.hash;c.id=1;loadSaved=c;}}
                    note(loadSaved?"ORDERLOAD test: case remembered\n":"ORDERLOAD test: no such case, or not a standard order's\n");
                }
                else if(auto make=mod::puppet::parseCargoCommand(text,mod::runStamp(),"loadmake");make&&anchor.pose.available) {
                    needOrderCaseCreate();
                    if(!loadSaved||!orderCaseCreate)note("ORDERLOAD test: nothing remembered, or the creator is unavailable\n");
                    else{
                        auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                        if(l>.5){t.position[0]-=2*fx/l;t.position[1]-=2*fy/l;}
                        t.position[2]+=.5;t.rotation={1,0,0,0,1,0,0,0,1};
                        auto c=*loadSaved;c.position=t.position;c.rotation=t.rotation;bool ok=orderCaseCreate(c);
                        std::ostringstream o;o<<"ORDERLOAD test: unit "<<int(c.tag.unit)<<" of "<<std::hex<<c.tag.mission<<std::dec<<(ok?" asked of the game's creator":" refused by the game (does the unit still exist here?)")<<"\n";note(o.str().c_str());
                    }
                }
                else if(auto unit=mod::puppet::parseCargoCommand(text,mod::runStamp(),"unit");unit) {
                    // Test: "unit <mission id * 10 + n>" marks unit n of that order delivered in this game (as a hand-in would).
                    uint64_t id=*unit/10;uint8_t n=uint8_t(*unit%10);bool done=false;
                    for(auto& u:mod::orders::readUnits(*sampler,sampler->base))if(u.mission==id&&u.unit==n&&u.state==mod::orders::NotDelivered){
#ifdef _WIN32
                        *reinterpret_cast<uint16_t*>(u.stateAt)=mod::orders::Delivered;done=true;
#endif
                    }
                    // ... and removes this game's cargo of that unit, wherever it is (as if the partner had handed it in).
                    unsigned removed=0;uint64_t manager=0;
                    if(done&&cargoDelete&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))
                            if(r.mission==id&&r.unit==n){cargoDelete(r.index);++removed;}
                    std::ostringstream o;o<<"ORDER test: unit "<<int(n)<<" of "<<std::hex<<id<<std::dec<<(done?" marked delivered, ":" not waiting, ")<<removed<<" cargo record(s) removed\n";note(o.str().c_str());
                }
                else if(auto what=mod::puppet::parseCargoCommand(text,mod::runStamp(),"rewards");what) {
                    // Test: "rewards 0" prints every facility's connection points and level, "rewards 1" the porter's
                    // likes and grade totals (read-only, whatever share_rewards says).
                    if(*what==0){
                        auto facilities=mod::rewards::readFacilities(*sampler,sampler->base);
                        mod::rewards::readHighest(*sampler,sampler->base,facilities);
                        note(("REWARD test: "+std::to_string(facilities.size())+" facilities\n").c_str());
                        for(size_t i=0;i<facilities.size();++i)note(("REWARD test: "+std::to_string(i)+" "+rewardLine(facilities[i])+" "+rewardCap(facilities[i],facilities[i].points)+"\n").c_str());
                    }
                    else{
                        auto p=mod::rewards::readPorter(*sampler,sampler->base);std::ostringstream o;
                        o<<"REWARD test: porter "<<(p.readable?"readable":"unreadable")<<" likes "<<p.likes<<" online "<<p.likesOnline<<" experience";
                        for(auto x:p.experience)o<<" "<<x;
                        o<<" level";for(auto x:p.level)o<<" "<<x;
                        o<<"\n";note(o.str().c_str());
                    }
                }
                else if(auto add=mod::puppet::parseCargoCommand(text,mod::runStamp(),"reward_add");add) {
                    // Test: "reward_add <row * 10000 + points>" adds 1..9999 connection points to the facility in that
                    // row of "rewards 0" with the game's own routine (needs share_rewards).
                    try{
                        if(!config.shareRewards)throw std::runtime_error("share_rewards is off");
                        auto api=mod::rewards::nativeApi(*sampler);auto facilities=mod::rewards::readFacilities(*sampler,sampler->base);
                        size_t row=*add/10000;int32_t points=int32_t(*add%10000);
                        if(row>=facilities.size()||points<1||inEvent||!cache.available)note("REWARD test: add refused (row or points out of range, or the porter is not in the world)\n");
                        else{
                            auto& f=facilities[row];int32_t owed=mod::rewards::Sync::owed(f,{f.hash,f.points+points,f.level});
                            bool ok=owed>0&&api.add(f.resource,owed);int32_t after[2]{f.points,f.level};sampler->read(f.record+8,after,8);
                            std::ostringstream o;o<<"REWARD test: "<<rewardLine(f)<<": "<<owed<<(ok?" added":" not added")<<", now points "<<after[0]<<" level "<<after[1]<<" ("<<rewardCapNow(f,after[0])<<")\n";note(o.str().c_str());
                        }
                    }catch(const std::exception& e){note((std::string("REWARD test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto order=mod::puppet::parseCargoCommand(text,mod::runStamp(),"order");order) {
                    // Test: "order <mission id>" asks the game to start that order; + 1000000000 to complete it,
                    // + 2000000000 to give it up (the game's own queued requests, orders.h).
                    try{
                        auto request=mod::orders::nativeRequest(*sampler);uint8_t what=uint8_t(1+*order/1000000000u);uint64_t id=*order%1000000000u;
                        bool ok=what<=3&&request(id,what);
                        std::ostringstream o;o<<"ORDER test: request "<<int(what)<<" id "<<std::hex<<id<<std::dec<<(ok?" accepted":" refused")<<"\n";note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("ORDER test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto kind=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mule");kind&&anchor.pose.available) {
                    // Test: "mule <kind>" puts the standing MULE nearest to the porter down (0 knocked, 1 fainted, 2 asleep, 3 dead).
                    try{
                        auto defeat=mod::enemies::nativeDefeat(*sampler);auto mules=mod::enemies::readMules(*sampler,sampler->base);
                        auto here=mod::puppet::transform(anchor.pose).position;const mod::enemies::Mule* best=nullptr;double bestD=1e18;
                        for(auto& m:mules){if(mod::enemies::condition(m.state,m.flags)!=mod::enemies::Up||m.state==5)continue;
                            double dx=m.position[0]-here[0],dy=m.position[1]-here[1],d=dx*dx+dy*dy;if(d<bestD){bestD=d;best=&m;}}
                        if(*kind==9){
                            auto alert=mod::enemies::nativeAlert(*sampler);auto camps=mod::enemies::readCamps(*sampler,sampler->base);
                            std::ostringstream o;o<<"MULE test: "<<camps.size()<<" camps, phases";for(auto& c:camps)o<<" "<<c.phase;
                            // the camp whose members are nearest is not known here: alert every calm camp (test only)
                            for(auto& c:camps)if(!mod::enemies::alarmed(c.phase))alert(c.uuid);
                            o<<"; all put on alert\n";note(o.str().c_str());
                        }
                        else if(!best||*kind>3)note("MULE test: none standing, or kind out of range\n");
                        else{defeat(best->address,uint8_t(*kind));std::ostringstream o;o<<"MULE test: id "<<std::hex<<best->id<<std::dec<<" kind "<<*kind<<" lod "<<best->lod<<" at "<<best->position[0]<<","<<best->position[1]<<","<<best->position[2]<<" ("<<std::sqrt(bestD)<<" m)\n";note(o.str().c_str());}
                    }catch(const std::exception& e){note((std::string("MULE test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto count=mod::puppet::parseCargoCommand(text,mod::runStamp(),"muleat");count&&anchor.pose.available) {
                    // Test, read-only: "muleat <n>" logs the n MULEs nearest to the porter (at most 12) as the position sync sees them.
                    auto mules=mod::enemies::readMules(*sampler,sampler->base);auto here=mod::puppet::transform(anchor.pose).position;
                    auto metres=[&](const mod::enemies::Mule& m){double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);return std::sqrt(d);};
                    std::sort(mules.begin(),mules.end(),[&](const mod::enemies::Mule& a,const mod::enemies::Mule& b){return metres(a)<metres(b);});
                    std::ostringstream o;o<<"MULEPOS test: "<<mules.size()<<" MULEs, porter at "<<here[0]<<","<<here[1]<<","<<here[2]<<"\n";
                    for(size_t i=0;i<mules.size()&&i<std::min<uint32_t>(*count,12);++i){auto& m=mules[i];
                        o<<"MULEPOS test: key "<<std::hex<<mod::enemies::key(m.uuid)<<" id "<<m.id<<std::dec<<" lod "<<m.lod<<" state "<<m.state<<" at "<<m.position[0]<<","<<m.position[1]<<","<<m.position[2]
                         <<" heading "<<mod::enemyposes::heading(m.rotation)<<" "<<metres(m)<<" m"<<(m.rides?" rides":"")<<"\n";}
                    note(o.str().c_str());
                }
                else if(auto cm=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mulemove");cm&&anchor.pose.available) {
                    // Test: "mulemove <cm>" moves the standing MULE nearest to the porter that many centimetres east with the
                    // MULE actor's own teleport (50 is one pull step, 500 a snap), and reads it back.
                    try{
                        auto move=mod::enemyposes::nativeTeleport(*sampler);auto mules=mod::enemies::readMules(*sampler,sampler->base);
                        auto here=mod::puppet::transform(anchor.pose).position;const mod::enemies::Mule* best=nullptr;double bestD=1e18;
                        for(auto& m:mules){if(mod::enemies::condition(m.state,m.flags)!=mod::enemies::Up||m.state==5)continue;
                            double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);if(d<bestD){bestD=d;best=&m;}}
                        if(!best||*cm>10000)note("MULEPOS test: none standing, or more than 100 m asked\n");
                        else{mod::enemyposes::Place p;p.position=best->position;p.position[0]+=double(*cm)/100.;p.rotation=mod::enemyposes::upright(mod::enemyposes::heading(best->rotation));
                            bool ok=move(best->address,p);std::array<double,3> after{};sampler->read(best->address+0x28,after.data(),24);
                            std::ostringstream o;o<<"MULEPOS test: key "<<std::hex<<mod::enemies::key(best->uuid)<<std::dec<<" lod "<<best->lod<<" "<<std::sqrt(bestD)<<" m away, from "<<best->position[0]<<","<<best->position[1]<<","<<best->position[2]
                                <<" asked "<<p.position[0]<<","<<p.position[1]<<","<<p.position[2]<<" now "<<after[0]<<","<<after[1]<<","<<after[2]<<(ok?" moved":" REFUSED")<<"\n";note(o.str().c_str());}
                    }catch(const std::exception& e){note((std::string("MULEPOS test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto count=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mulegoal");count&&anchor.pose.available) {
                    // Test, read-only (mule_goal.h): "mulegoal <n>" logs the movement goal of the n MULEs with a body nearest to
                    // the porter (at most 12): every link by guarded reads, `unreadable` for one that fails.
                    if(!config.shareEnemyPositions)note("MULEGOAL test: off (share_enemy_positions is not set)\n");
                    else{
                        auto mules=mod::enemies::readMules(*sampler,sampler->base);auto here=mod::puppet::transform(anchor.pose).position;
                        auto metres=[&](const mod::enemies::Mule& m){double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);return std::sqrt(d);};
                        mules.erase(std::remove_if(mules.begin(),mules.end(),[](const mod::enemies::Mule& m){return m.lod!=2;}),mules.end());
                        std::sort(mules.begin(),mules.end(),[&](const mod::enemies::Mule& a,const mod::enemies::Mule& b){return metres(a)<metres(b);});
                        size_t n=std::min<size_t>(mules.size(),std::min<uint32_t>(*count,12));
                        std::ostringstream o;o<<"MULEGOAL test: "<<mules.size()<<" MULEs with a body, "<<n<<" shown, porter at "<<here[0]<<","<<here[1]<<","<<here[2]<<"\n";
                        for(size_t i=0;i<n;++i){auto& m=mules[i];
                            o<<"MULEGOAL test: key "<<std::hex<<mod::enemies::key(m.uuid)<<" id "<<m.id<<std::dec<<" life "<<m.state<<" at "<<m.position[0]<<","<<m.position[1]<<","<<m.position[2]<<" dist "<<metres(m)
                             <<mod::mulegoal::describe(mod::mulegoal::read(*sampler,sampler->base,m.address),sampler->base)<<"\n";}
                        note(o.str().c_str());
                    }
                }
                else if(auto argument=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mulegoto");argument&&anchor.pose.available) {
                    // Test, a checked write and no call (mule_goal.h): "mulegoto <cm>" gives the nearest walking MULE with a body,
                    // 6 m or more from the porter, a forced destination that many centimetres (at most 5000) east of its own, once;
                    // "mulegoto <cm+1000000>" writes it every tick for 5 s. The goal is logged twice a second, and for 3 s after.
                    // "mulegoto <cm+2000000>": once, for the nearest MULE that stands at its walk goal, watched for 20 s.
                    auto wanted=mod::mulegoal::ask(*argument);
                    if(!config.shareEnemyPositions)note("MULEGOAL test: off (share_enemy_positions is not set)\n");
                    else if(!wanted)note("MULEGOAL test: forced refused: offset over 5000 cm\n");
                    else if(muleGoto.active)note("MULEGOAL test: forced refused: the last mulegoto is still watched\n");
                    else{
                        auto mules=mod::enemies::readMules(*sampler,sampler->base);auto here=mod::puppet::transform(anchor.pose).position;
                        auto metres=[&](const mod::enemies::Mule& m){double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);return std::sqrt(d);};
                        std::sort(mules.begin(),mules.end(),[&](const mod::enemies::Mule& a,const mod::enemies::Mule& b){return metres(a)<metres(b);});
                        auto writable=mod::mulegoal::nativeWritable();const mod::enemies::Mule* best=nullptr;mod::mulegoal::Chain chain;std::string last="no standing MULE with a body";unsigned looked=0;
                        for(auto& m:mules){if(m.lod!=2||mod::enemies::condition(m.state,m.flags)!=mod::enemies::Up||m.state==5)continue;
                            if(++looked>12)break;
                            chain=mod::mulegoal::read(*sampler,sampler->base,m.address);last=mod::mulegoal::refusal(*sampler,sampler->base,chain,m.position,here,writable);
                            // "<cm+2000000>": a MULE that stands at its walk goal (everything else as for a walking one).
                            if(wanted->standing){if(last=="not walking"&&mod::mulegoal::refusal(*sampler,sampler->base,chain,m.position,here,writable,false).empty()){best=&m;break;}
                                if(last.empty())last="it walks";continue;}
                            if(last.empty()){best=&m;break;}}
                        if(!best)note(("MULEGOAL test: forced refused: none of the "+std::to_string(std::min(looked,12u))+" nearest can be forced, the last: "+last+"\n").c_str());
                        else{
                            auto destination=mod::mulegoal::east(*chain.destination,wanted->cm);uint64_t key=mod::enemies::key(best->uuid);
                            { std::ostringstream o;o<<"MULEGOAL test: forced before key "<<std::hex<<key<<std::dec<<" cm "<<wanted->cm<<" repeat "<<(wanted->repeat?1:0)<<" to "<<destination[0]<<","<<destination[1]<<","<<destination[2]
                                <<" at "<<best->position[0]<<","<<best->position[1]<<","<<best->position[2]<<" dist "<<metres(*best)<<mod::mulegoal::describe(chain,sampler->base)<<"\n";note(o.str().c_str()); }
                            auto why=mod::mulegoal::force(*sampler,sampler->base,chain,best->position,here,destination,!wanted->standing,writable,mod::mulegoal::nativePoke());
                            { std::ostringstream o;o<<"MULEGOAL test: forced after key "<<std::hex<<key<<std::dec<<" result "<<(why.empty()?"written":"REFUSED: "+why)
                                <<mod::mulegoal::describe(mod::mulegoal::read(*sampler,sampler->base,best->address),sampler->base)<<"\n";note(o.str().c_str()); }
                            if(why.empty()){auto& g=muleGoto;g=MuleGoto{};g.active=true;g.first=false;g.key=key;g.chain=chain;g.destination=destination;g.writes=1;
                                g.until=wanted->repeat?now+mod::mulegoal::RepeatMs:now;g.watchUntil=g.until+(wanted->standing?mod::mulegoal::StandingWatchMs:mod::mulegoal::WatchMs);g.logAt=now+mod::mulegoal::LogMs;}
                        }
                    }
                }
                else if(auto mask=mod::puppet::parseCargoCommand(text,mod::runStamp(),"unbuild");mask&&unconstruct&&anchor.entity&&anchor.pose.available) {
                    // Removal experiment: "unbuild <mask> <stamp>", a 6 x 6 x 10 m box around the point 4 m in front of the
                    // porter; mask bit 1 = owner 1, bit 2 = owner 0, bit 4 = owner 2.
                    auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                    if(l>.5){t.position[0]+=4*fx/l;t.position[1]+=4*fy/l;}
                    unconstruct({-3,-3,-5,0},{3,3,5,0},t,*mask&1,*mask&2,*mask&4);
                    note(("UNBUILD mask "+std::to_string(*mask)+"\n").c_str());
                }
                else if(auto code=mod::puppet::parseCargoCommand(text,mod::runStamp(),"request");code&&constructRequest&&anchor.entity&&anchor.pose.available) {
                    // Research: "request <type + 1000*variant> <stamp>" queues a construction request built by the mod,
                    // 4 m in front of the porter, with a set of the request's flag bytes (game_offsets.md): 0 the wait for
                    // the build effect only (as the game's CreateConstruction export), 1 + the bytes both built and
                    // downloaded requests have, 2 + the built ones, 3 + the save's extra two, 4 = 3 + the upload flag,
                    // 5 no flag at all: built at once, 6 the upload flag only: built at once and uploaded.
                    uint32_t kind=*code%1000,variant=*code/1000;std::vector<uint16_t> flags;
                    if(variant<=4)flags.push_back(0x645);
                    if(variant>=1&&variant<=4)flags.insert(flags.end(),{0x625,0x627,0x631,0x632,0x634,0x63b});
                    if(variant>=2&&variant<=4)flags.insert(flags.end(),{0x641,0x644,0x647});
                    if(variant>=3&&variant<=4)flags.insert(flags.end(),{0x63d,0x63e});
                    if(variant==4||variant==6)flags.push_back(0x620);
                    if(kind>=46||variant>6)note("CONSTRUCT request refused: out of range\n");
                    else {
                        auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                        if(l>.5){t.position[0]+=4*fx/l;t.position[1]+=4*fy/l;}
                        auto id=constructRequest(uint8_t(kind),t,flags);
                        std::ostringstream o;o<<"CONSTRUCT request type "<<kind<<" variant "<<variant<<" id "<<id<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
                    }
                }
                else if(auto type=mod::puppet::parseCargoCommand(text,mod::runStamp(),"construct");type&&construct&&anchor.entity&&anchor.pose.available) {
                    // Structure experiment: "construct <type> <stamp>" (type < 46; +100 sets the flag) 4 m in front of the porter.
                    bool flag=*type>=100;uint32_t kind=flag?*type-100:*type;
                    if(kind>=46)note("CONSTRUCT refused: type out of range\n");
                    else {
                        auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                        if(l>.5){t.position[0]+=4*fx/l;t.position[1]+=4*fy/l;}
                        construct(uint8_t(kind),t,flag);
                        std::ostringstream o;o<<"CONSTRUCT type "<<kind<<" flag "<<flag<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
                    }
                }
                else if(auto spawn=mod::spawners::parse(text,mod::runStamp());spawn){
                    if(spawn->keyed)spawn->fights=uint8_t(fightCap.value);   // the lab's limit (multiboss cap); the job runner sets its own
                    runSpawner(*spawn,anchor,gameContext);}
                else if(auto bt=mod::btareas::parse(text,mod::runStamp());bt)runBtAreas(*bt,gameContext);
                else if(list) {
                    // Every record in use within `list` metres of the porter (0 = all): slot, +1c, +20, hash, position.
                    uint64_t manager=0;std::vector<mod::cargo::Record> records;
                    if(cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8))records=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable);
                    std::ostringstream o;o<<"CARGO list "<<records.size()<<" records"<<std::hex;
                    for(auto& r:records){
                        double d=anchor.pose.available?std::hypot(r.position[0]-anchor.pose.position[0],r.position[1]-anchor.pose.position[1]):0;
                        if(*list&&(!anchor.pose.available||d>*list))continue;
                        o<<" | slot="<<r.slot<<" h=0x"<<r.holder<<" s=0x"<<r.state<<" item=0x"<<r.hash<<std::dec<<" at="<<std::setprecision(7)
                         <<r.position[0]<<","<<r.position[1]<<","<<r.position[2]<<std::hex;
                    }
                    note((o.str()+"\n").c_str());
                }
                else if(!id){}   // not a cargo line: another handler's (spawn, scenefog...), which answers itself (live sm1: "CARGO refused command" after each)
                else if(!anchor.entity||!anchor.pose.available)note("CARGO refused command: the porter is not readable now\n");
                else {
                    // Two metres behind the porter (the side he just came from is free), half a metre up, upright.
                    auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                    if(l>.5){t.position[0]-=2*fx/l;t.position[1]-=2*fy/l;}
                    t.position[2]+=.5;
                    t.rotation={1,0,0,0,1,0,0,0,1};
                    cargoCreate(*id,t);
                    note(("CARGO create id="+std::to_string(*id)+"\n").c_str());
                }
            }
            stage="continue";stages.enter("continue",mod::nowUs());
            if(continueLastSave&&gameContext) {
                if(continueAgain){continueAgain=false;autoContinue.again(now-startedAt);autoNoted=false;note("AUTO continue asked again (test command)\n");}
                if(autoContinue.tick(now-startedAt,cache.available)){continueLastSave();if(autoContinue.calls()==1)note("AUTO continue: asking the game to load the last save\n");}
                if(autoContinue.done()&&!autoNoted){autoNoted=true;note(("AUTO in game after "+std::to_string((now-startedAt)/1000)+" s, "+std::to_string(autoContinue.calls())+" requests\n").c_str());}
            }
            stage="body";stages.enter("body",mod::nowUs());
            if(body&&gameContext)tickBody();
            stage="pad";stages.enter("pad",mod::nowUs());
            tickUi();tickPad();notePose();
            repTickEnd(now);
            stage="idle";stages.enter("idle",mod::nowUs());
            if(unappliedReceive) {receiveApply.add(clock-unappliedReceive);unappliedReceive=0;}
            if(gameContext){auto line=stages.report(mod::nowUs());if(!line.empty()){note(line.c_str());
                note(("CONTROLS read between ticks: "+std::to_string(frameSamples.exchange(0))+" frames in the last minute\n").c_str());}
}
            if(gameContext&&now>=gameFramesAt+15000){const uint64_t frames=gameFrames.exchange(0);if(gameFramesAt)note(("FRAMES "+std::to_string(frames)+" game frames in the last 15 s ("+std::to_string(frames/15)+" a second)\n").c_str());gameFramesAt=now;}
            if(!cache.available && !game) {err="provider unavailable during tick";note(err.c_str());return false;}
            if(now-startedAt>1000 && config.provider=="synthetic" && cache.remote.visible && core->connected()) {
                uint64_t behind=core->presentationDelayMs();auto truth=mod::trajectory(now>behind?now-behind:0,config.peerSlot);double e=0;
                for(unsigned i=0;i<3;++i) e+=std::pow(cache.remote.state.position[i]-truth.position[i],2);
                if(errors.size()<100000)errors.push_back(std::sqrt(e));
            }
            return true;
        }catch(const std::exception& e){err=e.what();return false;}
    }
    // Stand-in for a game-thread hook: fixed 20 Hz, a stall costs ticks, it never replays them.
    void tickLoop() {
        mod::FixedRate schedule(50000);
        while(running) {
            auto now=mod::nowUs();
            if(schedule.due(now)) {
                std::string err;
                if(!tickOnce(err)) {std::lock_guard<std::timed_mutex> guard(mutex);if(!failed){failed=true;failure=err;}running=false;try{note(err.c_str());}catch(...){}break;}
            }
            auto wait=schedule.deadline>mod::nowUs()?schedule.deadline-mod::nowUs():0;
            std::this_thread::sleep_for(std::chrono::microseconds(std::min<uint64_t>(std::max<uint64_t>(wait,500),5000)));
        }
    }
    // Only used at the guarded game-thread seam in the test reload ABI. Native
    // puppet profiles are refused: queued engine jobs still need a drain contract.
    void releaseReloadWorld() {
        if(!sampler)return;
        spectateStop("reload");
        if(roster)roster->close();
        if(helpPage)helpPage->close();
        if(nameTags)nameTags->tick(false,{});
        if(markers)markers->clear();
        if(stacks)stacks->clear();
        if(gears)gears->clear(); // child entities must leave before their parents
        if(ride)ride->tick(mod::nowMs(),false,0,nullptr);
        if(fleet)fleet->tick(mod::nowMs(),false,{});
        if(cartApi){cartDisplay.clear(*cartApi);for(auto& c:otherCarts)c.second.clear(*cartApi);}
        if(twin){twin->mirror(nullptr,false);twin->tick(true,nullptr);}
        if(ownTwin){ownTwin->mirror(nullptr,false);ownTwin->tick(true,nullptr);}
        if(own)own->remove();
        ownEntity=0;
        auto anchor=anchorNow();
        if(otherBodies)otherBodies->drive({},anchor,mod::nowMs());
        if(crowdBodies)crowdBodies->drive({},anchor,mod::nowMs());
        if(body)body->remove();
        if(puppet)puppet->stop();
    }
    ~Runtime() {
        running=false;if(ticker.joinable())ticker.join();if(worker.joinable())worker.join();
        // Debug registers of the write watch cleared on every thread and its handler removed before this module goes.
        mod::writewatch::engine::shutdown();
        // The weapon slot overflow's detours point into this module: the game's bytes go back before it unloads, then a
        // moment for a job thread still inside allocate(). Overflow slots in use stay (their memory is not the module's).
        if(mod::whaleclamp::installed())mod::whaleclamp::uninstall();
        if(mod::moverclamp::installed())mod::moverclamp::uninstall();
        if(mod::weaponslots::installed()){mod::weaponslots::uninstall();std::this_thread::sleep_for(std::chrono::milliseconds(50));}
        // All async readers must finish while their sampler, logs and Winsock
        // still exist (member destruction used to happen after Close/WSACleanup).
        stackJob.wait();likesJob.wait();rescueJob.wait();pullJob.wait();gestureJob.wait();rosterJob.wait();
        voiceJob.wait();pulseJob.wait();onlineJob.wait();noticeJob.wait();dialogJob.wait();chatHudJob.wait();
        spectateCamJob.wait();spectateStackJob.wait();spectateHudJob.wait();travelNativeJob.wait();helpJob.wait();
        pinsApiJob.wait();tagJob.wait();markerJob.wait();
        discovery.reset();serverWorldLink.reset();liveReader.reset();courier.reset();handCourier.reset();
        mapLink.reset();rosterMapLink.reset();deliveryBoard.reset();enemyCourier.reset();deliveryCourier.reset();
        if(core && socket!=INVALID_SOCKET) {try{core->disconnect(mod::nowMs());}catch(...){}}
        if(others){try{others->clear(mod::nowMs());}catch(...){}}
        relayStop();
        playerColours.reset();
        if(quickWheel){quickWheel->close();if(quickNative.setActive)quickNative.setActive(false);}
        if(debugPanel){debugPanel->close();if(panelKeysTaken&&panelKeys.give)panelKeys.give();panelKeysTaken=false;}menuOpenNow=false;menuListening=false;
        if(chatBox)chatBox->close();chatTyping=false;chatLink.reset();   // its thread ends within a read's time-outs
        spectateStop("shutdown");spectator.reset();
        if(travelRead.valid())travelRead.wait(); // End travel HTTP work before socket teardown.
        if(infoRead.valid())infoRead.wait();   // a read of the server page ends within its time-outs
        parkedCourier.reset();
        strandPoller.reset();   // its thread ends within a read's time-outs, before the sockets' library goes
        lostReader.reset();
        signReader.reset();
        footpathPoller.reset(); // its thread ends within a read's time-outs, before logs and sockets go
        pinsLink.reset();   // the same for the map pins' link
        if(socket!=INVALID_SOCKET)closesocket(socket);
        padShared.enabled=false;{std::lock_guard<std::mutex> l(padShared.lock);padShared.player.stop();}
        chatTyping=false;spectatingNow=false;
        diagnostic.Close();
#ifdef _WIN32
        if(wsa)WSACleanup();
        if(log!=INVALID_HANDLE_VALUE)CloseHandle(log);
        if(presenceLog!=INVALID_HANDLE_VALUE)CloseHandle(presenceLog);
#else
        if(log!=-1)close(log);
        if(presenceLog!=-1)close(presenceLog);
#endif
    }
};
// Deliberately no static Runtime destructor: Windows process detach is under
// loader lock. Explicit shutdown owns cleanup; process exit lets the OS reclaim.
Runtime* runtime=nullptr;
}
extern "C" {
// The proxy hosts file IO so save redirection never moves player diagnostics.
// diag::HostBind: the name follows the Host layout, so a proxy of another layout finds nothing to bind.
MOD_API void mod_diag_bind2(const diag::Host* host) {diagnosticHost=host;}
#ifdef MOD_FAKE_NETWORK
// Test-only datagram boundary. Production DLLs never export these functions.
// Move the fake player (game axes, z up; rotation row-major) and enter the world; menu=1 returns to the main menu.
MOD_API uint32_t mod_test_thread_id() {return currentThread();}
MOD_API uint64_t mod_test_frame_caller() {return mod::dispatch::FixtureSites.framePattern+16;}
MOD_API const char* mod_test_run_stamp() {static std::string stamp=mod::runStamp();return stamp.c_str();}
MOD_API void mod_test_set_event(int on) {std::lock_guard<std::mutex> lock(lifecycle);if(runtime)runtime->fakeEvent=on!=0;}
MOD_API void mod_test_set_photo(int on) {std::lock_guard<std::mutex> lock(lifecycle);if(runtime)runtime->fakePhotoMode=on!=0;}
// Fake construction state, read back by test_ziplines_world.py; production exports none of these.
MOD_API void mod_test_zipline(unsigned slot,const char* online,unsigned owner,unsigned level,double x,unsigned state){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeZips.put(slot,online?online:"",owner,level,x,state);
}
MOD_API unsigned mod_test_zipline_level(unsigned slot){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    auto* z=r.fakeZips.find(mod::ziplines::Sandbox::record(slot));return z?z->level:0;
}
MOD_API int mod_test_zipline_link(unsigned from,unsigned to){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    auto* z=r.fakeZips.find(mod::ziplines::Sandbox::record(from));if(!z)return 0;
    return std::find(z->links.begin(),z->links.end(),mod::ziplines::Sandbox::record(to))!=z->links.end();
}
// Delivery board in the fake world: one standard order (state, resource cargo count) in a fake mission table.
MOD_API void mod_test_board(int state,int cases) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(!r.fake||cases<0||cases>64)return;
    r.fake->mutate([&]{auto& m=*r.fake;auto b=m.base;m.boardSystem=b+0xd000;
        m.put<uint64_t>(0xd108,b+0xd200);m.put<int32_t>(0xd200,1);m.put<uint64_t>(0xd208,b+0xd400);
        std::memset(m.data.data()+0xd400,0,0xa0);m.put<uint64_t>(0xd400,b+0xd600);m.put<uint16_t>(0xd42c,uint16_t(state));m.put<uint64_t>(0xd438,0xab);
        m.put<uint8_t>(0xd646,2);m.put<uint32_t>(0xd640,12);m.put<uint32_t>(0xd430,1u<<9);
        m.put<int32_t>(0xd6c0,1);m.put<uint64_t>(0xd6c8,b+0xd800);m.put<uint64_t>(0xd800,b+0xd900);m.put<int32_t>(0xd970,4);m.put<uint16_t>(0xd968,226);
        m.put<int32_t>(0xd6d0,cases);m.put<uint64_t>(0xd6d8,b+0xda00);
        for(int i=0;i<cases;++i)m.put<uint64_t>(0xda00+8*i,b+0xdd00);
        m.put<uint64_t>(0xdd20,b+0xde00);m.put<uint8_t>(0xde3e,2);});
}
// Test mode in the fake world: the porter's state (dead, caught by BTs), his status block's two gauges (value, maximum)
// and the crates asked for; take_crate removes one, as a pick-up would.
// Fake-world struggle state; the real reader/writer guards are exercised by rescue_test.cpp.
MOD_API void mod_test_struggle(int active,float progress) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeStruggle.reset();if(active){auto next=mod::rescue::assisted(progress,100,25,1);
        if(next)r.fakeStruggle=mod::rescue::Struggle{1,1,progress,*next,100};}}
MOD_API float mod_test_struggle_progress() {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return -1;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    return r.fakeStruggle?r.fakeStruggle->before:-1;}
MOD_API void mod_test_set_vitals(int dead,int caught) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeVitals=mod::vitals::State{true,dead!=0,caught!=0,false};r.fakeVitalsSet=true;}
// Deliveries made together in the fake world: one order of the fake mission system (state 1 available, 4 under way,
// 16 completed), its number, its cases (rows while under way) and whether it is premium.
MOD_API void mod_test_set_order(uint64_t id,unsigned number,unsigned cases,unsigned state,int premium) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    mod::orders::Order o;o.id=id;o.state=uint16_t(state);o.result=state==mod::together::SuccessState?mod::orders::Completed:state==mod::orders::Progress?2:1;o.detail=2;
    bool found=false;for(auto& e:r.fakeOrders)if(e.id==id){e=o;found=true;}if(!found)r.fakeOrders.push_back(o);
    r.fakeUnits.erase(std::remove_if(r.fakeUnits.begin(),r.fakeUnits.end(),[&](const mod::orders::Unit& u){return u.mission==id;}),r.fakeUnits.end());
    if(state==mod::orders::Progress)for(unsigned i=0;i<cases;++i){mod::orders::Unit u;u.mission=id;u.unit=uint8_t(i);u.state=mod::orders::NotDelivered;r.fakeUnits.push_back(u);}
    r.fakeFacts[id]=mod::together::Facts{premium?mod::together::PremiumFlag:0u,uint16_t(number)};}
// The fake porter calls out (the shout key held) while on is set.
// Jobs in the fake world: the game's state flags the job runner reads (ui.h bits: 3 PrivateRoom, 13 GameOver, 15 BossBattle, 16 AfterBeatBoss).
MOD_API void mod_test_set_job_flags(uint64_t flags,int known) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;runtime->fakeJobFlags=flags;runtime->fakeJobFlagsKnown=known!=0;}
// A catcher fight for the job runner's boss trap in the fake world: 1 runs, 0 none, -1 not read.
MOD_API void mod_test_set_job_fight(int on) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;runtime->fakeJobFight=on;}
// The fake world's arena for a titan or whale trap (bosstrap.h Sandbox): 1 the world loaded (v 0/1), 2 another world
// (a load: the fight's actor gone), 3 the boss's life (percent), 4 the fight runs (0/1), 5 a fight can start (0/1),
// 6 the polls a load takes, 7 a load can be asked (0/1), 8 the arena's look lags the job's (1: the Game Over flag unseen).
static void fakeArenaOp(mod::bosstrap::Sandbox& a,int op,double v){
    switch(op){case 1:a.loaded=v!=0;break;case 2:a.worldChange();break;case 3:a.life=float(v);break;case 4:a.fight=v!=0;break;case 5:a.spawnable=v!=0;break;case 6:a.pollsToLoad=unsigned(v);break;case 7:a.loadable=v!=0;break;case 8:a.late=v!=0;break;default:break;}}
MOD_API void mod_test_arena_trap(int op,double v) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    for(auto& a:r.fakeArenas)fakeArenaOp(a,op,v);}   // both bosses' arenas (one world)
// The same for one boss's arena (0 titan, 1 whale): its life, its fight, ...
MOD_API void mod_test_arena_trap_boss(int boss,int op,double v) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||boss<0||boss>1)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    fakeArenaOp(r.fakeArenas[size_t(boss)],op,v);}
MOD_API void mod_test_set_call(int on) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeCall=on!=0;}
// The fake porter's Odradek scan (group_scan): his scan counter (pulse; -1 unreadable), the scanner's range (0: unknown) and
// what the scan found, `count` rows of five numbers: kind (1 a BT, 2 cargo), x, y, z (the core's State axes, y up), and a
// seed for the BT's UUID (its sixteen bytes seed*16+i) or the cargo's item hash.
MOD_API void mod_test_scan(long long pulse,unsigned range,const double* rows,unsigned count) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(pulse<0)r.fakeScanPulse.reset();else r.fakeScanPulse=uint32_t(pulse);r.fakeScanRange=uint16_t(range);r.fakeScanFound.clear();
    for(unsigned i=0;i<count&&rows;++i){const double* w=rows+5*i;mod::groupscan::Found f;f.kind=ds::broadcast::ScanMarkKind(uint8_t(w[0]));f.at={w[1],w[2],w[3]};
        const uint32_t seed=uint32_t(w[4]);
        if(f.kind==ds::broadcast::ScanMarkKind::Bt)for(unsigned j=0;j<16;++j)f.id[j]=uint8_t(seed*16+j);else std::memcpy(f.id.data(),&seed,4);
        r.fakeScanFound.push_back(f);}}
MOD_API void mod_test_set_gauges(float blood,float bloodMax,float stamina,float staminaMax) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake)return;auto* f=runtime->fake.get();
    f->mutate([&]{f->put<float>(0xf800+mod::testmode::BloodValue,blood);f->put<float>(0xf800+mod::testmode::BloodMax,bloodMax);
        f->put<float>(0xf800+mod::testmode::StaminaValue,stamina);f->put<float>(0xf800+mod::testmode::StaminaMax,staminaMax);});}
MOD_API void mod_test_set_battery(float value,float maximum){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake)return;auto* f=runtime->fake.get();
    f->mutate([&]{f->put<uint64_t>(0x6000+mod::testmode::EntityBattery,f->base+0xa000);
        f->put<float>(0xa000+mod::testmode::BatteryValue,value);f->put<float>(0xa000+mod::testmode::BatteryMax,maximum);});}
MOD_API float mod_test_battery(){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake)return -1;auto* f=runtime->fake.get();float value=0;
    f->mutate([&]{std::memcpy(&value,f->data.data()+0xa000+mod::testmode::BatteryValue,4);});return value;}
MOD_API void mod_test_gauges(float* four) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake||!four)return;auto* f=runtime->fake.get();
    f->mutate([&]{for(int i=0;i<4;++i){uint64_t at=0xf800+(i==0?mod::testmode::BloodValue:i==1?mod::testmode::BloodMax:i==2?mod::testmode::StaminaValue:mod::testmode::StaminaMax);std::memcpy(&four[i],f->data.data()+at,4);}});}
// The fake dialogue's body, as UTF-8 for ASCII text (other characters as '?'); returns its length.
MOD_API unsigned mod_test_dialog_body(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    unsigned n=0;for(char16_t c:r.fakeDialogBody){if(n+1<cap)out[n]=c<0x80?char(c):'?';++n;}if(cap)out[std::min(n,cap-1)]=0;return n;}
MOD_API unsigned mod_test_map(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    std::ostringstream o;if(r.mapBoard){mod::mapicons::Board::Picture p;r.mapBoard->read(p);for(uint32_t i=0;i<p.count;++i)o<<p.icons[i].x<<","<<p.icons[i].y<<","<<p.icons[i].z<<","<<p.icons[i].area<<";";}
    auto s=o.str();unsigned n=unsigned(s.size());if(cap){std::memcpy(out,s.data(),std::min(n,cap-1));out[std::min(n,cap-1)]=0;}return n;}
// Map markers shared in the fake world: the user-marker block ("x,y,z,group,point[,s];...": s = the mod's own fingerprinted
// place; "none": no block, as in a menu), the porter's area, and the others' pins as the map would draw them ("x,y,z,area,label;").
MOD_API int mod_test_set_user_markers(const char* spec){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!spec)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(std::string(spec)=="none"){r.fakeUserMarkers.reset();return 1;}
    std::vector<mod::marker::Record> v(mod::marker::Records);for(unsigned i=0;i<v.size();++i)v[i].index=i;
    std::istringstream in(spec);std::string one;unsigned i=0;
    while(std::getline(in,one,';')&&i<v.size()){if(one.empty())continue;std::istringstream f(one);std::string x,y,z,g,p,mark;
        if(!std::getline(f,x,',')||!std::getline(f,y,',')||!std::getline(f,z,',')||!std::getline(f,g,',')||!std::getline(f,p,','))return 0;
        std::getline(f,mark,',');
        auto& m=v[i];m.used=true;m.id=100+i;m.group=uint8_t(std::stoul(g));m.point=uint8_t(std::stoul(p));
        if(mark=="s")m.position=mod::marker::stamp({std::stod(x),std::stod(y),std::stod(z)});else m.position={std::stof(x),std::stof(y),std::stof(z)};++i;}
    r.fakeUserMarkers=std::move(v);return 1;}
MOD_API void mod_test_set_area(unsigned area){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeArea=area;}
MOD_API unsigned mod_test_pins(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    std::ostringstream o;mod::mapicons::Board::Picture p;r.pinsBoard().read(p);
    for(uint32_t i=0;i<p.count;++i){o<<p.icons[i].x<<","<<p.icons[i].y<<","<<p.icons[i].z<<","<<p.icons[i].area<<",";for(const char16_t* c=p.icons[i].name;*c;++c)o<<(*c<0x80?char(*c):'?');o<<";";}
    auto s=o.str();unsigned n=unsigned(s.size());if(cap){std::memcpy(out,s.data(),std::min(n,cap-1));out[std::min(n,cap-1)]=0;}return n;}
MOD_API unsigned mod_test_telop(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    unsigned n=0;for(char16_t c:r.fakeTelop){if(n+1<cap)out[n]=c<0x80?char(c):'?';++n;}if(cap)out[std::min(n,cap-1)]=0;return n;}
MOD_API int mod_test_camera_pose(double* position,float* rotation){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->sampler||!runtime->fake||!position||!rotation)return 0;
    auto& r=*runtime;auto p=mod::puppet::readEntityPose(*r.sampler,r.fake->base+0xa000);if(!p.available||!p.coherent)return 0;
    memcpy(position,p.position.data(),24);memcpy(rotation,p.rotation.data(),36);return 1;}
MOD_API void mod_test_set_camera_pose(const double* position,const float* rotation){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake||!position||!rotation)return;
    runtime->fake->setEntityPose(0xa000,position,rotation);}
MOD_API int mod_test_spectate_watch(uint64_t relay_id,const char* name){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    return r.spectateWatch(relay_id,name?std::string(name):std::string())?1:0;}
MOD_API void mod_test_spectate_stop(){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.spectateStop("api");}
MOD_API void mod_test_dialog_answer(unsigned row) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeDialogAnswer=row;}
MOD_API int mod_test_take_crate(unsigned index) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(index>=r.fakeDrops.size())return 0;
    r.fakeDrops.erase(r.fakeDrops.begin()+index);return 1;}
// What the fake porter shows of his gear (bit 0 the backpack, bit 1 the wrist cuff) and what he carries (the
// coop-partner --carry form, "hash[:slot[:count]],..." or "none").
// Vehicles in the fake world (parked.h): the porter rides `entity` (0: on foot) of `kind` standing at `position` (game
// axes); a copy's entity rides that copy. mod_test_parked lists the copies made: "id,entity,kind,x,y,z;" each.
MOD_API void mod_test_set_ride(uint64_t entity,int kind,const double* position) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    bool copy=false;for(auto& c:r.fakeCopies)if(entity&&c.entity==entity){copy=true;c.used=true;}   // the game marks a vehicle driven
    if(entity&&!copy&&position){auto& w=r.fakeOwn[entity];w.kind=uint8_t(kind);w.look={0,71};w.at.position={position[0],position[1],position[2]};}
    r.fakeRiding=entity;}
MOD_API unsigned mod_test_parked(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    std::ostringstream o;for(auto& c:r.fakeCopies)o<<c.id<<","<<c.entity<<","<<int(c.kind)<<","<<c.at.position[0]<<","<<c.at.position[1]<<","<<c.at.position[2]<<";";
    auto t=o.str();unsigned n=unsigned(t.size());if(cap){std::memcpy(out,t.data(),std::min(n,cap-1));out[std::min(n,cap-1)]=0;}return n;}
MOD_API void mod_test_set_gear(unsigned shown) {std::lock_guard<std::mutex> lock(lifecycle);if(runtime)runtime->fakeGear=shown;}
MOD_API int mod_test_set_carry(const char* spec) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!spec)return 0;
    auto summary=mod::carry::parseSpec(spec);if(!summary)return 0;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeCarried=*summary;return 1;
}
// The fake porter's load for cargo handed over: "hash[,hash...]" (a trailing "o": an order's case), "none" for nothing.
// "hash gCASE" is his own gear (kind 0) of that case type; "@SLOT" after any item puts it in that carrier slot (then
// the carrier is readable, the others in slot 1).
MOD_API int mod_test_hand_set(const char* spec) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!spec)return 0;
    std::vector<mod::cargo::Record> load;std::map<uint32_t,uint8_t> slots;std::string all(spec);uint32_t index=1;
    if(all!="none"){std::istringstream in(all);std::string item;
        while(std::getline(in,item,',')){
            mod::cargo::Record x;x.index=index++;x.state=uint32_t(mod::cargo::OnPorter)<<8|mod::cargo::SharedKind;
            try{
                if(auto at=item.find('@');at!=std::string::npos){slots[x.index]=uint8_t(std::stoul(item.substr(at+1)));item.resize(at);}
                if(auto g=item.find('g');g!=std::string::npos){x.state=uint32_t(mod::cargo::OnPorter)<<8|mod::cargo::PrivateKind;x.caseType=uint8_t(std::stoul(item.substr(g+1)));item.resize(g);}
                if(!item.empty()&&item.back()=='o'){x.mission=77;item.pop_back();}
                x.hash=uint32_t(std::stoul(item));}catch(const std::exception&){return 0;}
            if(!x.hash)return 0;
            load.push_back(x);}}
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeHand=load;r.fakeHandSlots=slots;return 1;
}
// The camera the fake HUD projects with, for a held ping key: its place (game axes) and rotation (3 x 3, rows); a null
// place: none.
MOD_API int mod_test_set_camera(const double* at,const float* rows) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(!at||!rows){r.fakeCamera.reset();return 1;}
    mod::hudmarkers::Camera c;for(int i=0;i<3;++i)c.at[size_t(i)]=at[i];for(int i=0;i<9;++i)c.rot[size_t(i)]=rows[i];r.fakeCamera=c;return 1;
}
// The fake porter's own carriers for loads onto his vehicles: "id,type,x,y,z,slot[,full];..." (type 2 cart, 3 truck,
// 4 bike; full: the game loads nothing onto it), "none" for none.
MOD_API int mod_test_load_set(const char* spec) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!spec)return 0;
    std::vector<mod::vehicleload::Carrier> all;std::set<uint32_t> full;std::string text(spec);
    if(text!="none"){std::istringstream in(text);std::string one;
        while(std::getline(in,one,';')){
            std::istringstream f(one);std::string v;std::vector<std::string> parts;while(std::getline(f,v,','))parts.push_back(v);
            if(parts.size()<6||parts.size()>7)return 0;
            mod::vehicleload::Carrier c;
            try{c.id=uint32_t(std::stoul(parts[0]));c.type=uint32_t(std::stoul(parts[1]));for(int i=0;i<3;++i)c.at[size_t(i)]=std::stod(parts[size_t(2+i)]);c.slot=uint8_t(std::stoul(parts[5]));}
            catch(const std::exception&){return 0;}
            c.placed=true;c.slots={c.slot};all.push_back(c);if(parts.size()==7&&parts[6]=="full")full.insert(c.id);}}
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeCarriers=all;r.fakeFull=full;return 1;
}
// The fake porter rides a vehicle of `kind` (ds::Truck 2...) at `offset` from him (game axes), 0: on foot.
MOD_API void mod_test_set_ride_offset(int kind,double dx,double dy,double dz) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeRide.kind=uint8_t(kind);r.fakeRide.offset={dx,dy,dz};
}
MOD_API void mod_test_set_pose(const double* position,const float* rotation,int menu) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake)return;
    auto* f=runtime->fake.get();
    f->mutate([&]{f->pose(position[0],position[1],position[2],rotation);if(menu)f->menu();else f->game();});
}
// The fake world's vehicles (others_vehicles, passenger.h): this porter drives a vehicle of `kind` (0: on foot) under
// him; the ground the game's placement finds (NaN: none) and the cliff beyond which it finds none; a roof a held
// porter cannot pass down through while above it (NaN: none).
MOD_API void mod_test_set_ride_kind(int kind) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeRideKind=uint8_t(kind);if(!kind)r.localVehicle.riding=false;}
MOD_API void mod_test_set_ground(double z,double cliffX) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeGround=z;r.fakeCliffX=cliffX;}
MOD_API void mod_test_set_roof(double z) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeRoof=z;}
MOD_API int mod_test_drain(unsigned char* bytes) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(r.discovery) {if(r.discovery->failed()){error="read-only discovery failed; inspect discovery JSONL and debug output";return 0;}return 1;}
    if(r.outgoing.empty())return 0;
    memcpy(bytes,r.outgoing.front().data(),ds::WireSize);r.outgoing.pop_front();return 1;
}
MOD_API void mod_test_deliver(const unsigned char* bytes) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);++r.received;
    if(r.pending.size()>=256){++r.dropped;return;}
    ds::Bytes b;memcpy(b.data(),bytes,b.size());
    auto fate=mod::link::fate(r.linkProfile,r.config.impairment,r.received,b[6]==uint8_t(ds::Kind::Presence));
    if(fate.lost){++r.linkLost;return;}
    uint64_t delay=fate.delayMs;
    r.pending.push_back({mod::nowUs(),mod::nowMs()+delay,std::vector<uint8_t>(b.begin(),b.end()),b.size()});
}
// The relay's side of the seam for other players (others.h), under the runtime lock as the network thread calls it:
// who is near, one datagram from a player, and what the sessions sent (returns its size, 0 when there is nothing).
MOD_API void mod_test_others_roster(uint64_t id,int enter) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(enter)r.othersEntered(id,mod::nowMs());else r.othersLeft(id,mod::nowMs());
}
MOD_API void mod_test_others_deliver(uint64_t from,const unsigned char* bytes,unsigned size) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.othersReceived(from,bytes,size,mod::nowMs());
}
// Broadcast mode (crowd.h): the test is the relay socket. One datagram from the relay for the client, and the client's
// next datagram for the relay (returns its size, 0 when there is nothing).
MOD_API void mod_test_relay_deliver(const unsigned char* bytes,unsigned size) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(r.crowd&&bytes){++r.relayIn;r.crowd->receive(bytes,size,mod::nowMs());}
}
MOD_API unsigned mod_test_relay_drain(unsigned char* bytes,unsigned capacity) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    while(!r.relayOutgoing.empty()){
        auto d=std::move(r.relayOutgoing.front());r.relayOutgoing.pop_front();
        if(d.empty()||d.size()>capacity)continue;
        memcpy(bytes,d.data(),d.size());return unsigned(d.size());
    }
    return 0;
}
// The fake world's structures for group_materials (groupsupply.h Sandbox): add one, put materials or repairs in as this
// porter, wear it, and read it back (level, durability, levels queued, then own, net and repair counts: 21 numbers).
MOD_API void mod_test_supply_add(int64_t key,int owner,unsigned level,unsigned top,const int32_t* need,float durability){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    mod::groupsupply::Set n{};for(int k=0;k<mod::groupsupply::Kinds;++k)n[size_t(k)]=need[k];r.fakeSupply.add(key,uint8_t(owner),level,top,n,durability);}
MOD_API int mod_test_supply_put(int64_t key,int repair,const int32_t* counts){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    mod::groupsupply::Set c{};for(int k=0;k<mod::groupsupply::Kinds;++k)c[size_t(k)]=counts[k];return repair?r.fakeSupply.repairHere(key,c):r.fakeSupply.deliver(key,c);}
MOD_API int mod_test_supply_wear(int64_t key,float durability){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);return r.fakeSupply.wear(key,durability);}
MOD_API int mod_test_supply_state(int64_t key,double* out){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    auto* t=r.fakeSupply.find(key);if(!t)return 0;out[0]=t->s.level;out[1]=t->s.durability;out[2]=r.fakeSupply.levelUps;
    for(int k=0;k<mod::groupsupply::Kinds;++k){out[3+k]=t->s.own[size_t(k)];out[9+k]=t->s.net[size_t(k)];out[15+k]=t->s.repair[size_t(k)];}return 1;}
// The fake world's BTs (fights.h Sandbox): a catcher fight that starts or ends by itself, this porter's own hits, gazers.
// The fake world's MULEs (groupmules.h Herd): one put at a place (game axes; standing or down), and where one is now.
MOD_API void mod_test_mule(uint64_t key,double x,double y,double z,int standing){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeHerd.set(key,{x,y,z},standing!=0);}
MOD_API int mod_test_mule_at(uint64_t key,double* out){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    auto at=r.fakeHerd.at(key);if(!at)return 0;for(int i=0;i<3;++i)out[i]=(*at)[size_t(i)];return 1;}
MOD_API uint64_t mod_test_mule_moves(int teleports){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);return teleports?r.fakeHerd.teleports:r.fakeHerd.steers;}
MOD_API void mod_test_bts_start(unsigned catchers) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.start(catchers);}
MOD_API void mod_test_bts_hit(unsigned ordinal,float percent) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.hit(ordinal,percent);}
MOD_API void mod_test_bts_end(int cleared) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.end(cleared!=0);}
MOD_API void mod_test_bts_gazer(uint64_t key,float life) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.gazer(key,life);}
MOD_API void mod_test_bts_kill(uint64_t key) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.kill(key);}
MOD_API float mod_test_bts_gazer_life(uint64_t key) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return -1;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);return r.fakeBts.life(key);}
// The fake world's story bosses (storyboss.h Sandbox): BT, human, or unknown boss, hits, stagger, boss position.
MOD_API void mod_test_boss_start(unsigned kind,unsigned parts,int hasStagger) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.start(uint8_t(kind),parts,true,hasStagger!=0);}
MOD_API void mod_test_boss_start_unknown(const char* reason) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.startUnknown(reason?reason:"unknown boss");}
MOD_API void mod_test_boss_hit(unsigned part,float percent) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.hit(part,percent);}
MOD_API void mod_test_boss_stagger(unsigned part,float percent) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.addStagger(part,percent);}
MOD_API void mod_test_boss_end(int defeated) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.end(defeated!=0);}
MOD_API void mod_test_boss_pos(double x,double y,double z) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.setBossPos({x,y,z});}
MOD_API void mod_test_boss_dead(int dead) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.dead=dead!=0;}
MOD_API void mod_test_boss_replay(int replay) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.isReplay=replay!=0;}
MOD_API unsigned mod_test_others_drain(uint64_t* to,unsigned char* bytes,unsigned capacity) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    while(!r.othersOutgoing.empty()){
        auto d=std::move(r.othersOutgoing.front());r.othersOutgoing.pop_front();
        if(d.bytes.empty()||d.bytes.size()>capacity)continue;
        *to=d.to;memcpy(bytes,d.bytes.data(),d.bytes.size());return unsigned(d.bytes.size());
    }
    return 0;
}
#endif
int mod_pad(mod_pad_state* s) {
    if(!s||s->size!=sizeof(mod_pad_state))return -1;
    const uint32_t size=s->size;*s={};s->size=size;
    if(!padShared.enabled.load(std::memory_order_acquire))return 0;
    ++padShared.calls;
    // The game's input thread must never wait: skip this poll when a script is being swapped in.
    std::unique_lock<std::mutex> l(padShared.lock,std::try_to_lock);if(!l)return 0;
    mod::pad::Gamepad g;mod::pad::Keys k;if(!padShared.player.sample(mod::nowMs(),g,&k))return 0;
    // While a watch runs the script's input is the mod's, not the game's (spectate.h ScriptedHold).
    padShared.spectateHold.filter(spectatingNow.load(std::memory_order_relaxed),g,k);
    s->buttons=g.buttons;s->left_trigger=g.leftTrigger;s->right_trigger=g.rightTrigger;s->lx=g.lx;s->ly=g.ly;s->rx=g.rx;s->ry=g.ry;
    static_assert(sizeof s->keys==mod::pad::MaxKeys,"key slots");
    memcpy(s->keys,k.vk,sizeof s->keys);s->key_count=k.count;s->mouse_buttons=k.mouseButtons;s->mouse_x=k.mouseX;s->mouse_y=k.mouseY;
    s->mouse_wheel=k.wheel;s->wheel_seq=k.wheel?k.wheelStep:0;
    s->pointer=k.point?1:0;s->pointer_x=k.point?k.pointX:0;s->pointer_y=k.point?k.pointY:0;
    ++padShared.active;return 1;
}
int mod_init(const char* path) {
    std::lock_guard<std::mutex> lock(lifecycle);
    try {if(runtime) throw std::runtime_error("mod already initialized");if(!path) throw std::runtime_error("null config path");auto r=std::make_unique<Runtime>();r->init(std::filesystem::path(path));runtime=r.release();error.clear();return 1;}
    catch(const std::exception& e) {error=e.what();std::cerr<<"mod_init FAILED: "<<error<<'\n';return 0;}
}
int mod_tick(double dt) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if(!runtime || !std::isfinite(dt)||dt<0||dt>1) {error="invalid tick or uninitialized mod";return 0;}
    auto& r=*runtime;
    if(r.config.selfTick||r.config.gameThread) {   // the mod ticks itself; an external tick is a validated no-op, never a second tick source
        std::lock_guard<std::timed_mutex> guard(r.mutex);
        if(r.failed) {error=r.failure;return 0;}
        return 1;
    }
    std::string err;
    if(!r.tickOnce(err)) {error=err;return 0;}
    return 1;
}
int mod_game_thread_frame(const mod_game_thread_context* context) {
    std::unique_lock<std::mutex> lock(lifecycle,std::try_to_lock);if(!lock)return 0;
    if(!runtime||!context)return 0;
    auto& r=*runtime;
    if(!r.config.gameThread||!r.dispatchVerified||!r.gameGate.accept(*context,currentThread()))return 0;
    if(r.failed)return 0;
    try{r.movePassenger();r.moveCarried();r.applySpectateFrame();return r.sampleControls()?1:0;}catch(...){return 0;}
}
int mod_game_thread_tick(const mod_game_thread_context* context) {
    // A hook must never wait for bootstrap or shutdown to release lifecycle.
    std::unique_lock<std::mutex> lock(lifecycle,std::try_to_lock);if(!lock)return 0;
    if(!runtime||!context)return -1;
    auto& r=*runtime;
    if(!r.config.gameThread||!r.dispatchVerified)return -1;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    // Independently attest the actual stack; C ABI fields alone are not proof.
    void* raw[32]{};auto count=CaptureStackBackTrace(0,32,raw,nullptr);uint64_t frames[32]{};
    for(unsigned i=0;i<count;++i)frames[i]=reinterpret_cast<uint64_t>(raw[i]);
    uint64_t size=0;for(auto section:r.sampler->sections)size=std::max(size,section.address-r.sampler->base+section.size);
    if(!mod::dispatch::frameStack(frames,count,r.sampler->base,size)){++r.gameRejected;return 0;}
#endif
    if(!r.gameGate.accept(*context,currentThread())){++r.gameRejected;return 0;}
    std::string err;
    if(!r.tickOnce(err,true)) {
        std::lock_guard<std::timed_mutex> guard(r.mutex);r.failed=true;r.failure=err;r.running=false;error=err;
        try{r.note(err.c_str());}catch(...){}return -1;
    }
    return 1;
}
void mod_shutdown() {std::lock_guard<std::mutex> lock(lifecycle);auto* r=runtime;runtime=nullptr;delete r;mod::setFastTimers(false);}
#if defined(COOP_TEST_HOT_RELOAD) && !defined(COOP_RELEASE) && !defined(NDEBUG)
int mod_reload_probe(const char* path) {
    try {
        auto* flag=std::getenv("COOP_MOD_HOT_RELOAD");
        if(!flag||std::string(flag)!="1"||!path)return 0;
        return mod::reload::unsupported(mod::parseConfig(readConfig(std::filesystem::path(path))))?0:1;
    }catch(...){return 0;}
}
int mod_reload_generation(uint64_t generation) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if(runtime||!generation||mod::reloadGeneration)return 0;
    mod::reloadGeneration=generation;return 1;
}
int mod_reload_ready() {
    std::lock_guard<std::mutex> lock(lifecycle);
    auto* flag=std::getenv("COOP_MOD_HOT_RELOAD");
    if(!flag||std::string(flag)!="1"||!runtime)return 0;
    std::lock_guard<std::timed_mutex> guard(runtime->mutex);
    return !runtime->failed&&!mod::reload::unsupported(runtime->config)&&runtime->gameGate.thread()==currentThread();
}
#ifdef MOD_FAKE_NETWORK
static unsigned reloadRemaining=~0u;
MOD_API unsigned mod_test_reload_remaining(){return reloadRemaining;}
MOD_API unsigned mod_test_reload_world_count(){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;
    return unsigned(r.fakePieces.size()+r.fakeCases.size()+(r.own&&r.own->body()?1:0)+
        (r.otherBodies?r.otherBodies->size():0)+(r.crowdBodies?r.crowdBodies->size():0));
}
#endif
int mod_reload_stop() {
    std::lock_guard<std::mutex> lock(lifecycle);
    auto* flag=std::getenv("COOP_MOD_HOT_RELOAD");
    if(!flag||std::string(flag)!="1"||!runtime||mod::reload::unsupported(runtime->config)||runtime->gameGate.thread()!=currentThread())return 0;
    auto& r=*runtime;
    try {
        r.running=false;if(r.ticker.joinable())r.ticker.join();if(r.worker.joinable())r.worker.join();
        r.releaseReloadWorld();
#ifdef MOD_FAKE_NETWORK
        reloadRemaining=unsigned(r.fakePieces.size()+r.fakeCases.size()+r.fakeOrphaned+
            (r.otherBodies?r.otherBodies->size():0)+(r.crowdBodies?r.crowdBodies->size():0));
        if(r.own&&r.own->body())++reloadRemaining;
        if(r.ticker.joinable()||r.worker.joinable())++reloadRemaining;
        if(reloadRemaining){error="reload fake world still owns objects";return 0;}
#endif
        // Explicit shutdown owns thread/socket/overlay cleanup, outside loader lock.
        auto* old=runtime;runtime=nullptr;delete old;return 1;
    }catch(const std::exception& e){error=e.what();return 0;}
}
#endif
const char* mod_last_error() {
    thread_local std::string copy;
    std::lock_guard<std::mutex> lock(lifecycle);
    if(runtime) {std::lock_guard<std::timed_mutex> guard(runtime->mutex);copy=runtime->discovery&&runtime->discovery->failed()?"read-only discovery failed; inspect discovery JSONL and debug output":runtime->failed?runtime->failure:error;} else copy=error;
    return copy.c_str();
}
unsigned mod_status(char* out,unsigned cap) {
    std::lock_guard<std::mutex> lock(lifecycle);std::string s="{}";
    if(runtime && runtime->discovery) {
        s=std::string("{\"discovery\":true,\"failed\":")+(runtime->discovery->failed()?"true":"false")+"}";
    } else if(runtime) {auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);auto errors=r.errors;std::sort(errors.begin(),errors.end());
        auto p=[&](double q){return errors.empty()?-1.:errors[size_t((errors.size()-1)*q)];};
        std::ostringstream o;o<<"{\"handshake\":"<<(r.paired?"true":"false")<<",\"connected\":"<<(r.core->connected()?"true":"false")<<",\"sent\":"<<r.sent<<",\"received\":"<<r.received<<",\"dropped\":"<<r.dropped<<",\"link_lost\":"<<r.linkLost<<",\"accepted\":"<<r.core->accepted()<<",\"wrong_accepted\":"<<r.wrongAccepted<<",\"build_refused\":"<<r.buildRefused<<",\"version_refused\":"<<r.versionRefused<<",\"session_refused\":"<<r.sessionRefused<<",\"rtt_ms\":"<<r.measuredRtt<<",\"current_rtt_ms\":"<<r.core->rttMs()<<",\"samples\":"<<errors.size()<<",\"error_p50\":"<<p(.5)<<",\"error_p95\":"<<p(.95)<<",\"error_p99\":"<<p(.99)<<",\"error_max\":"<<p(1)<<",\"failed\":"<<(r.failed?"true":"false")<<",\"self_tick\":{\"enabled\":"<<(r.config.selfTick?"true":"false")<<",\"ticks\":"<<r.ticks<<"},\"pose\":{\"available\":"<<(r.poseAvailable?"true":"false")<<",\"reason\":\""<<r.poseReason<<"\"}";
        o<<",\"game_thread\":{\"enabled\":"<<(r.config.gameThread?"true":"false")<<",\"verified\":"<<(r.dispatchVerified?"true":"false")<<",\"thread_id\":"<<r.gameGate.thread()<<",\"rejected\":"<<r.gameRejected<<"},\"puppet\":{\"enabled\":"<<(r.puppet?"true":"false")<<",\"stage\":\""<<(r.puppet?r.puppet->stage():"disabled")<<"\",\"actor\":"<<(r.puppet?r.puppet->actor():0)<<"}";
        o<<",\"pad\":{\"enabled\":"<<(r.config.virtualPad?"true":"false")<<",\"running\":"<<(r.padRunning?"true":"false")<<",\"calls\":"<<padShared.calls.load()<<",\"active_calls\":"<<padShared.active.load()<<"}";
        o<<",\"event\":"<<(r.inEvent?"true":"false")<<",\"cargo\":{\"sent\":"<<r.cargoSent<<",\"created\":"<<r.cargoMade<<",\"taken\":"<<r.cargoTaken<<",\"removed\":"<<r.cargoRemoved<<",\"shared\":"<<r.cargoSync.shared()<<",\"mirrored\":"<<r.cargoSync.mirrored()<<",\"structures_sent\":"<<r.structSent<<",\"structures_created\":"<<r.structMade<<",\"pending\":"<<(r.core?r.core->cargoPending():0)<<"}";
        {mod::others::Counters k;if(r.others)k=r.others->counters();
         o<<",\"others\":{\"on\":"<<(r.others?"true":"false")<<",\"mode\":\""<<(r.crowd?"broadcast":"pairs")<<"\",\"near\":"<<(r.others?r.others->size():0)<<",\"connected\":"<<(r.others?r.others->connected():0)
          <<",\"bodies\":"<<(r.otherBodies?r.otherBodies->made():0)<<",\"shown\":"<<(r.otherBodies?r.otherBodies->driving():0)<<",\"removes\":"<<(r.otherBodies?r.otherBodies->removes():0)
          <<",\"sent\":"<<k.sent<<",\"received\":"<<k.received<<",\"accepted\":"<<k.accepted<<",\"refused\":"<<k.refused<<",\"unknown\":"<<k.unknown<<",\"malformed\":"<<k.malformed<<"}";
         o<<",\"death_pose\":{\"on\":"<<(r.config.othersDeathPose?"true":"false")<<",\"collapses\":"<<r.deathPose.collapses()<<",\"respawns\":"<<r.deathPose.respawns()<<",\"stages\":{";
         {bool first=true;for(const auto& [id,st]:r.deathPose.stages()){o<<(first?"":",")<<"\""<<id<<"\":\""<<mod::deathpose::stageName(st)<<"\"";first=false;}}
         o<<"},\"actions\":{";
#ifdef MOD_FAKE_NETWORK
         if(r.otherBodies){bool first=true;for(auto id:r.otherBodies->keys()){auto e=r.otherBodies->entity(id);auto it=r.fakeOtherActions.find(e);if(it!=r.fakeOtherActions.end()){o<<(first?"":",")<<"\""<<id<<"\":"<<it->second;first=false;}}}
#endif
         o<<"}}";
         {auto nowMs=mod::nowMs();
          o<<",\"photo_mode\":{\"paused\":"<<(r.photoGuard.paused()?"true":"false")<<",\"grace\":"<<(r.photoGuard.inGrace(nowMs)?"true":"false")
           <<",\"pauses\":"<<r.photoGuard.pauses()<<",\"frozen\":"<<r.photoGuard.frozen()<<",\"kept_pause\":"<<r.photoGuard.keptPause()<<",\"kept_grace\":"<<r.photoGuard.keptGrace()<<"}";}
         o<<",\"labels_shown\":"<<(r.nameTags?r.nameTags->shown():0);
         // What is shown on the bodies: gear copies and case meshes that exist now, in all and per key (0: the partner).
         o<<",\"gear_shown\":{\"pieces\":"<<(r.gears?r.gears->made():0)<<",\"by\":{";
         if(r.gears){bool first=true;for(auto key:r.gears->keys()){o<<(first?"":",")<<"\""<<key<<"\":"<<r.gears->made(key);first=false;}}
         o<<"},\"sets\":"<<k.gear<<"},\"cases_shown\":{\"cases\":"<<(r.stacks?r.stacks->shown():0)<<",\"by\":{";
         if(r.stacks){bool first=true;for(auto key:r.stacks->keys()){o<<(first?"":",")<<"\""<<key<<"\":"<<r.stacks->shown(key);first=false;}}
         o<<"},\"sets\":"<<k.carried<<",\"dropped_events\":"<<k.events<<"}";}
        {mod::fights::Counters k;if(r.fights)k=r.fights->counters();auto role=r.fights?r.fights->role():mod::fights::Role::None;
         o<<",\"fights\":{\"on\":"<<(r.fights?"true":"false")<<",\"role\":\""<<(role==mod::fights::Role::Owner?"owner":role==mod::fights::Role::Visitor?"visitor":"none")
          <<"\",\"owner\":"<<(r.fights?r.fights->owner():0)<<",\"fight\":"<<(r.fights?r.fights->fight():0)<<",\"joined\":"<<(r.fights&&r.fights->joined()?"true":"false")
          <<",\"shown\":"<<(r.fights&&r.fights->shown()?"true":"false")<<",\"visitors\":"<<(r.crowd?unsigned(r.crowd->client().visitors()):0u)
          <<",\"hosted\":"<<k.hosted<<",\"visits\":"<<k.joined<<",\"released\":"<<k.released<<",\"states\":"<<k.states<<",\"reports\":"<<k.reports
          <<",\"states_taken\":"<<k.statesTaken<<",\"reports_taken\":"<<k.reportsTaken<<",\"damage_applied\":"<<k.damageApplied<<",\"gazers_applied\":"<<k.gazersApplied
          <<",\"kills_taken\":"<<k.killsTaken<<",\"kills_refused\":"<<k.killsRefused<<",\"own_first\":"<<k.ownFirst<<",\"commands\":"<<k.commands<<",\"writes\":"<<k.writes<<",\"sent_back\":"<<k.sentBack<<"}";}
        {mod::storyboss::Counters k;if(r.storyBoss)k=r.storyBoss->counters();auto role=r.storyBoss?r.storyBoss->role():mod::storyboss::Role::None;
         o<<",\"group_bosses\":{\"on\":"<<(r.storyBoss?"true":"false")<<",\"replays\":"<<(r.config.groupBossReplays?"true":"false")
          <<",\"higgs\":"<<(r.config.groupBossHiggs?"true":"false")<<",\"cliff\":"<<(r.config.groupBossCliff?"true":"false")
          <<",\"higgs_unit_rva\":"<<r.config.groupBossHiggsUnitRva<<",\"cliff_unit_rva\":"<<r.config.groupBossCliffUnitRva
          <<",\"role\":\""<<(role==mod::storyboss::Role::Owner?"owner":role==mod::storyboss::Role::Visitor?"visitor":"none")
          <<"\",\"owner\":"<<(r.storyBoss?r.storyBoss->owner():0)<<",\"fight\":"<<(r.storyBoss?r.storyBoss->fight():0)<<",\"kind\":"<<(r.storyBoss?unsigned(r.storyBoss->kind()):0u)
          <<",\"joined\":"<<(r.storyBoss&&r.storyBoss->joined()?"true":"false")<<",\"visitors\":"<<(r.crowd?unsigned(r.crowd->client().visitors()):0u)
          <<",\"hosted\":"<<k.hosted<<",\"visits\":"<<k.joined<<",\"released\":"<<k.released<<",\"states\":"<<k.states<<",\"reports\":"<<k.reports
          <<",\"states_taken\":"<<k.statesTaken<<",\"reports_taken\":"<<k.reportsTaken<<",\"damage_applied\":"<<k.damageApplied<<",\"stagger_applied\":"<<k.staggerApplied
          <<",\"writes\":"<<k.writes<<",\"mirror_writes\":"<<k.mirrorWrites<<",\"mirror_skipped_rate\":"<<k.mirrorSkippedRate<<",\"mirror_skipped_threshold\":"<<k.mirrorSkippedThreshold
          <<",\"hand_offs_sent\":"<<k.handOffsSent<<",\"hand_offs_taken\":"<<k.handOffsTaken<<",\"merges\":"<<k.merges
          <<",\"refused_unknown\":"<<k.refusedUnknown<<",\"start_waits\":"<<k.startWaits<<",\"kind_mismatch\":"<<k.kindMismatch<<",\"phase_mismatch\":"<<k.phaseMismatch<<",\"misreads\":"<<k.misreads<<",\"malformed\":"<<k.malformed<<"}";}
        o<<",\"route\":{\"on\":"<<(r.routeRun?"true":"false")<<",\"state\":\""<<(r.routeRun?mod::route::phaseName(r.routeRun->phase()):"none")<<"\",\"elapsed_ms\":"<<(r.routeRun?r.routeRun->elapsed():0)
         <<",\"progress_m\":"<<(r.routeRun?r.routeRun->progress():0)<<",\"outside_m\":"<<(r.routeRun?r.routeRun->outside():0)<<",\"reason\":\""<<(r.routeRun?r.routeRun->reason():std::string())
         <<"\",\"recording\":"<<(r.routeRecorder.on()?"true":"false")<<",\"recorded_samples\":"<<r.routeRecorder.samples()
         <<",\"together\":"<<(r.routeRun&&r.routeRun->together()?"true":"false")<<",\"held\":"<<(r.routeRun&&r.routeRun->held()?"true":"false")
         <<",\"together_from\":\""<<Runtime::routeJson(r.routeTogetherFrom)<<"\"}";
        o<<",\"bossstate_sample_ms\":"<<r.bossStateSampled<<",\"bossstate\":"<<r.bossStateJson;
        o<<",\"godmode\":"<<r.godmodeJson;
        o<<",\"job\":"<<(r.jobGlue?r.jobGlue->statusJson():std::string("{\"on\":false,\"state\":\"off\"}"));
        {const size_t shown=r.arenaTraps[0].active()||!r.arenaTraps[1].active()?0:1;   // the active driver (the titan's first)
         o<<",\"arena_trap\":"<<r.arenaTraps[shown].statusJson()<<",\"arena_traps\":["<<r.arenaTraps[0].statusJson()<<","<<r.arenaTraps[1].statusJson()<<"]";
#ifdef MOD_FAKE_NETWORK
         o<<",\"fake_arena\":"<<r.fakeArenas[shown].json()<<",\"fake_arenas\":["<<r.fakeArenas[0].json()<<","<<r.fakeArenas[1].json()<<"]";
#endif
        }
        o<<",\"job_caption\":{\"up\":"<<(r.jobCaption.up()?"true":"false")<<",\"shows\":"<<r.fakeJobShows<<",\"hides\":"<<r.fakeJobHides<<"}";
        o<<",\"strandbox\":"<<r.strandboxStatus();
        o<<",\"job_board\":"<<r.jobBoardStatus();
        o<<",\"test_mode\":{\"on\":"<<(r.config.testMode.on?"true":"false")<<",\"sets\":"<<r.testSets<<",\"crates\":"<<r.testCrates<<",\"refused\":"<<r.testRefused
         <<",\"on_ground\":"<<r.testDropper.onGround()<<",\"blood_writes\":"<<r.testBloodWrites<<",\"stamina_writes\":"<<r.testStaminaWrites<<",\"battery_writes\":"<<r.testBatteryWrites<<",\"gauges\":\""<<r.testGaugeWhy<<"\""
         <<",\"keep\":{\"stamina\":"<<(r.testStamina?"true":"false")<<",\"blood\":"<<(r.testBlood?"true":"false")<<",\"battery\":"<<(r.testBattery?"true":"false")<<"}"
         <<",\"menu\":{\"ready\":"<<(r.debugMenu?"true":"false")<<",\"open\":"<<(r.debugMenu&&r.debugMenu->open()?"true":"false")<<",\"opens\":"<<(r.debugMenu?r.debugMenu->opens():0)<<",\"switches\":"<<(r.debugMenu?r.debugMenu->switches():0)<<",\"selected\":"<<(r.debugMenu?r.debugMenu->selected():0)<<"}}";
        o<<",\"debug_menu\":{\"on\":"<<(mod::debugmenu::enabled(r.config)?"true":"false")<<",\"ready\":"<<(r.debugPanel?"true":"false")<<",\"open\":"<<(r.debugPanel&&r.debugPanel->isOpen()?"true":"false")
         <<",\"level\":"<<(r.debugPanel?r.debugPanel->level():0)<<",\"category\":"<<(r.debugPanel?r.debugPanel->category():0)<<",\"action\":"<<(r.debugPanel?r.debugPanel->action():0)
         <<",\"runs\":"<<(r.debugPanel?r.debugPanel->runs():0)<<",\"refused\":"<<(r.debugPanel?r.debugPanel->refused():0)<<",\"draws\":"<<(r.debugPanel?r.debugPanel->draws():0)
         <<",\"posted\":"<<r.commandInbox.posted()<<",\"taken\":"<<r.commandInbox.taken()<<",\"queued\":"<<r.commandInbox.size()<<"}";
        {mod::chat::Link::Counters k;if(r.chatLink)k=r.chatLink->counters();
         o<<",\"chat\":{\"ready\":"<<(r.chatBox?"true":"false")<<",\"on\":"<<(k.on?"true":"false")<<",\"typing\":"<<(r.chatBox&&r.chatBox->typing()?"true":"false")<<",\"reads\":"<<k.reads<<",\"sent\":"<<k.sent<<",\"refused\":"<<k.refused<<",\"received\":"<<k.received<<"}";}
        o<<",\"quick_chat\":{\"on\":"<<(r.quickWheel?"true":"false")<<",\"open\":"<<(r.quickWheel&&r.quickWheel->open()?"true":"false")<<",\"selected\":"<<(r.quickWheel?r.quickWheel->selected():0)
         <<",\"sent\":"<<r.quickChatSent<<",\"signals_sent\":"<<r.quickChatSignalsSent<<",\"signals_shown\":"<<r.quickChatSignalsShown<<",\"active_bubbles\":"<<r.quickBubbles.shown(mod::nowMs())<<"}";
        {mod::mapicons::Link::Counters k;if(r.mapLink)k=r.mapLink->counters();auto s=mod::mapicons::stats();
         o<<",\"player_map\":{\"ready\":"<<(r.mapLink?"true":"false")<<",\"on\":"<<(k.on?"true":"false")<<",\"reads\":"<<k.reads<<",\"shown\":"<<k.shown<<",\"area\":"<<r.gameArea<<",\"updates\":"<<s.updates<<",\"taken\":"<<s.taken<<",\"refused\":"<<s.refused<<",\"shown_area\":"<<s.shownArea<<",\"mode\":"<<s.mode<<"}";}
        {mod::groupmarkers::Link::Counters k;if(r.pinsLink)k=r.pinsLink->counters();
         o<<",\"group_markers\":{\"ready\":"<<(r.pinsLink?"true":"false")<<",\"hooked\":"<<(r.pinsHooked?"true":"false")<<",\"on\":"<<(k.on?"true":"false")<<",\"own\":"<<r.pinsMine<<",\"reads\":"<<k.reads<<",\"said\":"<<k.posts<<",\"refused\":"<<k.refused<<",\"shown\":"<<k.shown<<",\"players\":"<<k.players<<"}";}
        {auto s=mod::serverworld::stats();o<<",\"server_world\":{\"on\":"<<(r.serverWorld?"true":"false")<<",\"listed\":"<<(r.serverWorld?r.serverWorld->listed():0)<<",\"reads\":"<<(r.serverWorldLink?r.serverWorldLink->reads():0)<<",\"asked\":"<<s.asked<<",\"refused\":"<<s.refused<<",\"loads\":"<<s.loads<<",\"saves\":"<<s.saves<<",\"left_out\":"<<s.leftOut<<"}";}
        o<<",\"server_info\":{\"ready\":"<<(r.infoScreen?"true":"false")<<",\"open\":"<<(r.infoScreen&&r.infoScreen->open()?"true":"false")<<",\"opens\":"<<(r.infoScreen?r.infoScreen->opens():0)
         <<",\"page\":"<<(r.infoScreen?r.infoScreen->page():0)<<",\"pages\":"<<(r.infoScreen?r.infoScreen->pageCount():0)<<",\"answered\":"<<(r.infoScreen&&r.infoScreen->answered()?"true":"false")<<"}";
        o<<",\"travel\":{\"on\":"<<(r.config.travel?"true":"false")<<",\"server_on\":"<<(r.travelAnswer.read&&r.travelAnswer.on?"true":"false")<<",\"players\":"<<r.travelAnswer.players.size()
         <<",\"menu\":"<<(r.travelMenu&&r.travelMenu->active()?"true":"false")<<",\"stage\":"<<(r.travelMover?int(r.travelMover->stage()):0)<<"}";
        o<<",\"parked_vehicles\":{\"on\":"<<(r.parkedCourier?"true":"false")<<",\"reads\":"<<r.parkedReads<<",\"listed\":"<<(r.parkedPlan?r.parkedPlan->listed():0)
         <<",\"copies\":"<<(r.parkedPlan?r.parkedPlan->copies():0)<<",\"parked_here\":"<<(r.parkedPlan?r.parkedPlan->parkedHere():0)<<",\"made\":"<<r.parkedMade<<",\"removed\":"<<r.parkedRemoved
         <<",\"parks\":"<<r.parkedParks<<",\"takes\":"<<r.parkedTakes<<",\"backs\":"<<r.parkedBacks<<",\"lost\":"<<(r.parkedCourier?r.parkedCourier->lost():0)<<"}";
        {auto safe=[](const std::string& t){std::string s;for(unsigned char ch:t)if(ch>=0x20&&ch<0x7f&&ch!='"'&&ch!='\\')s.push_back(char(ch));return s;};
         o<<",\"spectate\":{\"on\":"<<(r.config.spectate?"true":"false")<<",\"ready\":"<<(r.spectator?"true":"false")
          <<",\"active\":"<<(r.spectator&&r.spectator->active()?"true":"false")
          <<",\"input_held\":"<<(r.spectator&&r.spectator->inputHeld()?"true":"false")
          <<",\"target\":"<<(r.spectator?r.spectator->target():0)
          <<",\"target_body\":"<<(r.spectator?r.spectator->targetBody():0)
          <<",\"target_name\":\""<<(r.spectator?safe(r.spectator->targetName()):std::string())<<"\""
          <<",\"writes\":"<<(r.spectator?r.spectator->writes():0)
          <<",\"starts\":"<<(r.spectator?r.spectator->starts():0)
          <<",\"stops\":"<<(r.spectator?r.spectator->stops():0)
          <<",\"refusals\":"<<(r.spectator?r.spectator->refusals():0)
          <<",\"camera_overridden\":"<<(r.spectator&&r.spectator->cameraOverridden()?"true":"false")
          <<",\"last_reason\":\""<<(r.spectator?safe(r.spectator->lastReason()):std::string())<<"\""
          // The camera-stack route: which route shows the watch, the pushed camera, the stack as last read on the game
          // thread (depth, top camera entity), pushes/pops and why a push was refused.
          <<",\"stack_ready\":"<<(r.spectateStackApi.available()?"true":"false")
          <<",\"route\":\""<<(r.spectator?r.spectator->route():"")<<"\""
          <<",\"pushed\":"<<(r.spectator&&r.spectator->pushed().held()?"true":"false")
          <<",\"camera\":"<<(r.spectator?r.spectator->cameraEntity():0)
          <<",\"stack_depth\":"<<(r.spectator?r.spectator->pushed().depth():0)
          <<",\"stack_top\":"<<(r.spectator?r.spectator->pushed().top():0)
          <<",\"pushes\":"<<(r.spectator?r.spectator->pushed().pushes():0)
          <<",\"pops\":"<<(r.spectator?r.spectator->pushed().pops():0)
          <<",\"pop_skipped\":"<<(r.spectator?r.spectator->pushed().popSkipped():0)
          <<",\"retargets\":"<<(r.spectator?r.spectator->retargets():0)
          <<",\"push_refusal\":\""<<(r.spectator?safe(r.spectator->pushRefusal()):std::string())<<"\"}";}
        o<<",\"free_build\":\""<<mod::freebuild::label(r.freeBuild)<<"\"";
        o<<",\"received_structures\":{\"on\":"<<(r.receivedOn?"true":"false")<<",\"answers\":\""<<mod::received::label(r.receivedEarly)<<"\",\"built\":"<<r.receivedBuilder.changed()<<",\"skipped\":"<<r.receivedBuilder.skipped()<<"}";
        {mod::strand::Poller::Counters k;if(r.strandPoller)k=r.strandPoller->counters();
         o<<",\"strand\":{\"on\":"<<(r.strandPoller?"true":"false")<<",\"reads\":"<<k.reads<<",\"answers\":"<<k.answers<<",\"failures\":"<<k.failures<<",\"told\":"<<k.told
          <<",\"known\":"<<k.known<<",\"refused\":"<<(k.refused?"true":"false")<<",\"pending\":"<<(r.notices?r.notices->pending():0)
          <<",\"offer_old\":\""<<(r.strandPoller?r.strandPoller->offerOld():std::string())<<"\"}";}
        {mod::hudmarkers::Board::Picture hud;r.pingBoard().read(hud);
         o<<",\"group_pings\":{\"on\":"<<(r.config.groupPings&&r.crowd?"true":"false")<<",\"pings_sent\":"<<r.groupPingsSent<<",\"pings_shown\":"<<r.groupPingsShown
          <<",\"likes_sent\":"<<r.groupLikesSent<<",\"likes_given\":"<<r.groupLikesGiven<<",\"aimed\":"<<r.groupPingsAimed<<",\"hud\":[";
         for(uint32_t i=0;i<hud.count;++i)o<<(i?",":"")<<"{\"id\":"<<hud.marks[i].id<<",\"at\":["<<hud.marks[i].x<<","<<hud.marks[i].y<<","<<hud.marks[i].z<<"]}";
         o<<"]}";}
        o<<",\"group_scan\":{\"on\":"<<(r.config.groupScan&&r.crowd?"true":"false")<<",\"sent\":"<<r.groupScansSent<<",\"told\":"<<r.groupScansTold
         <<",\"shown\":"<<(r.groupScans?r.groupScans->shown(mod::nowMs()):0)<<",\"hud_marks\":"<<r.scanMarksNoted
         <<",\"last_sent\":{\"bts\":"<<r.groupScanLast[0]<<",\"cargo\":"<<r.groupScanLast[1]<<",\"range\":"<<r.groupScanLast[2]<<"}}";
        {mod::hudmarkers::Board::Picture help;r.helpBoard().read(help);
         o<<",\"group_help\":[";
         for(uint32_t i=0;i<help.count;++i)o<<(i?",":"")<<"{\"id\":"<<help.marks[i].id<<",\"tag\":"<<(help.marks[i].id>>48)<<",\"at\":["<<help.marks[i].x<<","<<help.marks[i].y<<","<<help.marks[i].z<<"]}";
         o<<"]";}
        {auto& k=r.muleAuthority.counters();ds::broadcast::Counters c;if(r.crowd)c=r.crowd->client().counters();
         o<<",\"group_mules\":{\"on\":"<<(r.config.groupEnemyPositions&&r.crowd?"true":"false")<<",\"held\":"<<r.muleAuthority.held()<<",\"following\":"<<r.muleFollowing
          <<",\"sent\":"<<c.steers<<",\"sent_bytes\":"<<c.steerBytes<<",\"heard\":"<<c.steered<<",\"heard_bytes\":"<<c.steeredBytes<<",\"refused\":"<<c.steerRefused
          <<",\"walks\":"<<r.muleWrites<<",\"walks_refused\":"<<r.muleRefused<<",\"teleports\":"<<r.muleSnaps<<",\"teleports_refused\":"<<r.muleSnapRefused
          <<",\"taken\":"<<k.taken<<",\"lost\":"<<k.lost<<",\"released\":"<<k.released<<"}";}
        o<<",\"group_signals\":{\"on\":"<<(r.config.groupSignals&&r.crowd?"true":"false")<<",\"told\":"<<r.groupSignalsTold<<",\"dropped\":"<<r.groupWatch.dropped()
         <<",\"watched\":"<<r.groupWatch.watched()<<",\"voices\":"<<r.groupVoices<<",\"gauges\":["<<unsigned(r.groupGauges.first)<<","<<unsigned(r.groupGauges.second)<<"],\"voiced\":[";
        for(size_t i=0;i<r.groupVoiced.size();++i)o<<(i?",":"")<<r.groupVoiced[i];
        o<<"]}";
        {mod::handover::Desk::Counts k;if(r.handDesk)k=r.handDesk->counts();
         o<<",\"group_handover\":{\"on\":"<<(r.handDesk?"true":"false")<<",\"offered\":"<<k.offered<<",\"handed\":"<<k.handed<<",\"kept\":"<<k.kept<<",\"received\":"<<k.received
          <<",\"restored\":"<<k.restored<<",\"refused\":"<<k.refused<<",\"dropped\":"<<k.dropped<<",\"under_way\":\""<<(r.handDesk?r.handDesk->describe():std::string())<<"\"";
#ifdef MOD_FAKE_NETWORK
         o<<",\"load\":[";bool first=true;for(auto& x:r.fakeHand)if(mod::cargo::location(x)==mod::cargo::OnPorter){o<<(first?"":",")<<x.hash;first=false;}
         o<<"],\"ground\":[";first=true;for(auto& x:r.fakeHand)if(mod::cargo::location(x)==mod::cargo::InWorld){o<<(first?"":",")<<x.hash;first=false;}
         o<<"]";
#endif
         o<<"}";}
        {auto& k=r.wearCount;
         o<<",\"group_wear\":{\"on\":"<<(r.config.groupWear&&r.wearApi?"true":"false")<<",\"said\":"<<k.said<<",\"heard\":"<<k.heard<<",\"set\":"<<k.set<<",\"held\":"<<k.held<<"}";}
        {mod::vehicleload::Desk::Counts k;if(r.loadDesk)k=r.loadDesk->counts();
         o<<",\"group_load\":{\"on\":"<<(r.loadDesk?"true":"false")<<",\"offered\":"<<k.offered<<",\"handed\":"<<k.handed<<",\"kept\":"<<k.kept<<",\"restored\":"<<k.restored
          <<",\"refused\":"<<k.refused<<",\"accepted\":"<<k.accepted<<",\"received\":"<<k.received<<",\"loaded\":"<<k.loaded<<",\"beside\":"<<k.beside
          <<",\"under_way\":\""<<(r.loadDesk?r.loadDesk->describe():std::string())<<"\"";
#ifdef MOD_FAKE_NETWORK
         o<<",\"onto\":[";bool first=true;for(auto& x:r.fakeHand){auto f=r.fakeOnto.find(x.index);if(f!=r.fakeOnto.end()){o<<(first?"":",")<<"["<<x.hash<<","<<f->second<<"]";first=false;}}
         o<<"]";
#endif
         o<<"}";}
        {auto& k=r.supplyCount;
         o<<",\"group_materials\":{\"on\":"<<(r.config.groupMaterials&&r.supplyApi?"true":"false")<<",\"said\":"<<k.said<<",\"heard\":"<<k.heard<<",\"given\":"<<k.given
          <<",\"repaired\":"<<k.repaired<<",\"level_ups\":"<<k.levelUps<<",\"credits\":"<<k.credits<<",\"players\":"<<r.supply.parties()<<"}";}
        {auto& k=r.rideCount;auto v3=[](const std::array<double,3>& a){std::ostringstream x;x<<std::setprecision(9)<<"["<<a[0]<<","<<a[1]<<","<<a[2]<<"]";return x.str();};
         o<<",\"rider\":{\"riding\":"<<(r.rider.riding()?"true":"false")<<",\"seated\":"<<(r.riderSeated?"true":"false")<<",\"vehicle_type\":"<<r.riderType
          <<",\"place_seat\":"<<(r.heldSeat?"true":"false")<<",\"seated_count\":"<<k.seated<<",\"stood\":"<<k.stood<<",\"reseats\":"<<k.reseats<<",\"set_downs\":"<<k.setDowns
          <<",\"set_down_tries\":"<<k.setDownTries<<",\"last_resorts\":"<<k.lastResorts<<",\"set_down_at\":"<<v3(k.setDownAt)<<",\"kept_out\":"<<k.keptOut
          <<",\"pushes\":"<<k.pushes<<",\"push_refused\":"<<k.pushRefused<<",\"porter\":"<<v3(r.riderHere)<<",\"vehicles\":"<<(r.fleet?r.fleet->size():0);
#ifdef MOD_FAKE_NETWORK
         o<<",\"fake_is_vehicle\":"<<(r.fakeIsVehicle?"true":"false")<<",\"fake_vehicle_type\":"<<r.fakeVehicleType<<",\"fake_mover\":"<<int(r.fakeMover)<<",\"fake_vehicles\":"<<r.fakeVehicles.size();
#endif
         o<<"}";}
        o<<",\"group_pull_free\":{\"on\":"<<(r.config.groupPullFree&&r.crowd?"true":"false")<<",\"asked\":"<<r.pullAsked<<",\"received\":"<<r.pullReceived<<",\"helped\":"<<r.pullHelped<<"}";
        o<<",\"group_rescue\":{\"on\":"<<(r.config.groupRescue&&r.crowd?"true":"false")<<",\"asked\":"<<r.rescueAsked<<",\"given\":"<<r.rescueGiven
         <<",\"received\":"<<r.rescueReceived<<",\"refused\":"<<r.rescueRefused<<"}";
        o<<",\"gestures\":{\"on\":"<<(r.config.gestures?"true":"false")<<",\"asked\":"<<r.gesturesRequested<<",\"refused\":"<<r.gesturesRefused
         <<",\"played\":"<<r.gesturesPlayed<<",\"not_played\":"<<r.gesturesMissed<<",\"last_type\":"<<r.gestureLastType<<",\"seen\":"<<r.gesturesSeen<<"}";
        o<<",\"group_together\":{\"on\":"<<(r.config.groupTogether&&r.deliveryCourier?"true":"false")<<",\"said\":"<<r.deliverySaid<<",\"credited\":"<<r.deliveryCredited
         <<",\"heard\":"<<r.deliveryHeard<<",\"near\":"<<r.deliveryWatch.near()<<"}";
        {o<<",\"group_roster\":{\"on\":"<<(r.config.groupRoster&&r.crowd&&r.roster?"true":"false");
         if(r.roster){auto& k=r.roster->counters();o<<",\"shown\":"<<(r.roster->shown()?"true":"false")<<",\"watching\":"<<r.roster->watching()<<",\"rows\":"<<r.rosterRows.size()<<",\"left\":"<<r.rosterLeft<<",\"page\":"<<r.roster->page()
             <<",\"opens\":"<<k.opens<<",\"draws\":"<<k.draws<<",\"picks\":"<<k.picks<<",\"stops\":"<<k.stops;
             auto lines=[](const std::u16string& n){std::string t="[\"";for(auto ch:n){if(ch=='\n')t+="\",\"";else t+=(ch>=0x20&&ch<0x7f&&ch!='"'&&ch!='\\')?char(ch):'?';}return t+"\"]";};
             o<<",\"title\":"<<lines(r.roster->lastTitle())<<",\"body\":"<<lines(r.roster->lastBody());
             if(auto m=r.rosterMark())o<<",\"mark\":{\"id\":"<<m->id<<",\"at\":["<<m->x<<","<<m->y<<","<<m->z<<"]}";
#ifdef MOD_FAKE_NETWORK
             o<<",\"telop_up\":"<<(r.fakeTelopUp?"true":"false");
#endif
         }
         o<<"}";}
        {auto& k=r.carryLink.counts();auto vec=[&](const std::optional<std::array<double,3>>& v){if(!v){o<<"[]";return;}o<<"["<<(*v)[0]<<","<<(*v)[1]<<","<<(*v)[2]<<"]";};
         o<<",\"group_carry\":{\"on\":"<<(r.config.groupCarry&&r.crowd?"true":"false")<<",\"role\":\""<<mod::carryplayer::roleName(r.carryLink.role())<<"\",\"other\":"<<r.carryLink.other()
          <<",\"asked\":"<<k.asked<<",\"carried\":"<<k.carried<<",\"been_carried\":"<<k.beenCarried<<",\"ended\":"<<k.ended<<",\"refused\":"<<k.refused<<",\"dropped\":"<<k.dropped
          <<",\"sends_held\":"<<r.carrySendsHeld<<",\"told\":"<<r.carryTold<<",\"held\":"<<(r.carryHeld?"true":"false")<<",\"moves\":"<<r.carryMoves<<",\"body_placed\":"<<r.carryBodyPlaced
          <<",\"key_to_carry\":"<<r.handKeyToCarry<<",\"key_to_handover\":"<<r.handKeyToHandover<<",\"held_at\":";
         std::optional<std::array<double,3>> held;if(r.carryAt)held=r.carryAt->position;
#ifdef MOD_FAKE_NETWORK
         if(!r.fakeCarryAt)held.reset();   // the fake world: only what its hold took
#endif
         vec(held);o<<",\"body_at\":";vec(r.config.groupCarry&&r.carryLink.role()==mod::carryplayer::Role::Carrying?r.carryBodyAt:std::nullopt);o<<"}";}
        {o<<",\"player_colours\":{\"on\":"<<(r.config.playerColours&&r.playerColours?"true":"false")<<",\"players\":{";bool first=true;
         if(r.playerColours)for(auto& [id,c]:r.playerColours->roster()){o<<(first?"":",")<<"\""<<id<<"\":"<<c;first=false;}
         o<<"}}";}
        {auto& k=r.offerer.counters();
         o<<",\"offer_strand\":{\"on\":"<<(k.on?"true":"false")<<",\"asked\":"<<k.asked<<",\"uploaded\":"<<k.uploaded<<",\"sent_again\":"<<k.recreated<<",\"refused\":"<<k.refused
          <<",\"no_answer\":"<<k.timedOut<<",\"not_queued\":"<<k.unqueued<<",\"gone\":"<<k.gone<<",\"left_out\":"<<k.left<<",\"stopped\":"<<(k.broken?"true":"false")<<"}";}
#ifdef MOD_FAKE_NETWORK
        {auto ascii=[](const std::u16string& n){std::string t;for(auto ch:n)t+=(ch>=0x20&&ch<0x7f&&ch!='"'&&ch!='\\')?char(ch):'?';return t;};
         o<<",\"label_names\":[";bool first=true;for(auto& [id,l]:r.fakeLabels){o<<(first?"":",")<<"\""<<ascii(l.name)<<"\"";first=false;}
         o<<"],\"notices_shown\":[";first=true;for(auto& n:r.fakeNotices){o<<(first?"":",")<<"\""<<ascii(n)<<"\"";first=false;}
         o<<"],\"notices_rgb\":[";first=true;for(auto c:r.fakeNoticeColours){o<<(first?"":",")<<c;first=false;}
         o<<"],\"fake_drops\":[";first=true;for(auto& d:r.fakeDrops){o<<(first?"":",")<<"{\"item\":"<<d.hash<<",\"at\":["<<d.at[0]<<","<<d.at[1]<<","<<d.at[2]<<"]}";first=false;}
         o<<"],\"labels\":[";first=true;for(auto& [id,l]:r.fakeLabels){o<<(first?"":",")<<"{\"name\":\""<<ascii(l.name)<<"\",\"at\":["<<l.at[0]<<","<<l.at[1]<<","<<l.at[2]<<"]}";first=false;}
         o<<"]";
         // The fake engine's tables: every gear piece (the body it hangs on, where that body is) and every case mesh.
         o<<",\"pieces\":[";first=true;
         for(auto& [id,x]:r.fakePieces){auto pose=mod::puppet::readEntityPose(*r.sampler,x.parent);
             o<<(first?"":",")<<"{\"helper\":\""<<x.helper<<"\",\"visible\":"<<(x.visible?"true":"false")<<",\"at\":["<<pose.position[0]<<","<<pose.position[1]<<","<<pose.position[2]<<"]}";first=false;}
         o<<"],\"pieces_orphaned\":"<<r.fakeOrphaned<<",\"cases\":[";first=true;
         for(auto& [id,x]:r.fakeCases){o<<(first?"":",")<<"{\"item\":"<<x.item<<",\"at\":["<<x.at[0]<<","<<x.at[1]<<","<<x.at[2]<<"]}";first=false;}
         o<<"]";
         // The fake world's catcher manager and gazers, and everything the mod did to them.
         auto& b=r.fakeBts;o<<",\"fake_bts\":{\"active\":"<<(b.active()?"true":"false")<<",\"cleared\":"<<b.cleared()<<",\"lives\":[";first=true;
         for(float l:b.lives()){o<<(first?"":",")<<l;first=false;}
         o<<"],\"commands\":[";first=true;for(auto c:b.commands){o<<(first?"":",")<<int(c);first=false;}
         o<<"],\"writes\":"<<b.writes<<",\"sent_back\":"<<b.sentBack<<",\"unkillable\":"<<b.unkillable<<",\"destroyed\":[";first=true;for(auto k:b.destroyed){o<<(first?"":",")<<k;first=false;}
         o<<"]}";
         auto& sb=r.fakeBoss;o<<",\"fake_boss\":{\"active\":"<<(sb.active()?"true":"false")<<",\"defeated\":"<<(sb.defeated()?"true":"false")<<",\"kind\":"<<unsigned(sb.kind())<<",\"lives\":[";first=true;
         for(float l:sb.lives()){o<<(first?"":",")<<l;first=false;}
         o<<"],\"staggers\":[";first=true;for(float g:sb.staggers()){o<<(first?"":",")<<g;first=false;}
         o<<"],\"writes\":"<<sb.writes<<",\"stagger_writes\":"<<sb.staggerWrites<<",\"unkillable\":"<<sb.unkillable<<",\"heals\":"<<sb.heals<<"}";}
#endif
        o<<",\"carry\":{\"enabled\":"<<(r.config.carryVisual?"true":"false")<<",\"events_sent\":"<<r.carrySent<<",\"shown_entries\":"<<r.carry.view().shown().size()<<"}";   // ds3
        o<<",\"double\":{\"stage\":\""<<(r.twin?r.twin->name():"disabled")<<"\",\"mode\":\""<<(r.twinMode==Runtime::TwinMode::Echo?"echo":r.twinMode==Runtime::TwinMode::Lead?"lead":r.twinMode==Runtime::TwinMode::Peer?"peer":r.twinMode==Runtime::TwinMode::Own?"own":"none")<<"\",\"entity\":"<<(r.twin?r.twin->entity():0)<<"}";
        o<<",\"timing\":{\"clock\":\""
#ifdef _WIN32
        <<"QueryPerformanceCounter"
#else
        <<"steady_clock"
#endif
        <<"\",\"frequency_hz\":"<<mod::clockFrequency()<<",\"clock_quantum_us\":"<<1000000./mod::clockFrequency()<<",\"observed_step_us\":"<<r.observedClockStep<<",\"wire_quantum_us\":1000,\"interpolation_ms\":"<<r.core->presentationDelayMs()<<",\"extrapolation_cap_ms\":150,\"bucket_upper_us\":[";
        for(size_t i=0;i<mod::Histogram::limits.size();++i)o<<(i?",":"")<<mod::Histogram::limits[i];
        o<<"],\"network_tick\":"<<r.networkTick.json()<<",\"provider_tick\":"<<r.providerTick.json()<<",\"presence_send\":"<<r.sendInterval.json()<<",\"sample_age\":"<<r.sampleAge.json()<<",\"receive_to_apply\":"<<r.receiveApply.json()<<",\"delivery_lateness\":"<<r.deliveryLateness.json()
        <<",\"ping_sent\":"<<r.pingSent<<",\"pong_received\":"<<r.pongReceived<<",\"first_ping_ms\":"<<(r.pingSent?int64_t(r.firstPing):-1)<<",\"last_ping_ms\":"<<(r.pingSent?int64_t(r.lastPing):-1)<<",\"first_pong_ms\":"<<(r.pongReceived?int64_t(r.firstPong):-1)<<",\"last_pong_ms\":"<<(r.pongReceived?int64_t(r.lastPong):-1)<<"}}";s=o.str();}
    if(out&&cap>=s.size()+1)memcpy(out,s.c_str(),s.size()+1);
    return unsigned(s.size()+1);
}
}
