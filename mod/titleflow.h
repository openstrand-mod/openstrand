#pragma once
// Title flow (B9; docs/reference/features/title-flow.md):
//   1. Direct title load (`auto_load`, lab verb `titleload`) via 0x142624A70(app, type, index), where app is the static
//      application object at image+0x7BE6330 (same target and argument as Application_sExportedContinueLastSave 0x142642A00).
//   2. Boot-logo skip (`skip_logos`, off by default: for test copies), patching splash page update vtable 0x3E94988 slot 14.
//   3. Private room wake (`roomwake ID`) via WakeupPrivateRoomStateById 0x1433CA730.
//   4. Opt-in shared-playthrough title flow (`title_flow`, `title_flow_apply`, `title_flow_session`, all off by default):
//      synchronized New Game coordination and Continue/Load gating over `/coop/events` kind `titleflow` (world/orderflags.h).
//      - Preserves the existing launcher/title and per-player saves whenever `title_flow` is off.
//      - Continue/Load gating uses a verified Rel5 detour on 0x142624A70 (first 6 bytes: push rsi; push r12; push r15; on
//        the Xbox app build push rsi; push r13; push r14) behind
//        `title_flow_apply`, with thread-local Bypass for the mod's own authorized calls.
//      - Synchronized New Game coordinates readiness, difficulty, monotonic nonce and leader authority through the server.
//        The native New Game path is pinned (build 13300582, narrowed partner sources in native/mod/title_wait.cpp):
//        DSUITitleMenuFunction::OnPressAcceptFontSize 0x3279DD0 is the game's New Game start (cue 0x3284870, root fade
//        0x1B56940, start type +0x130 = 1, input lock 0x63ED7512, profile difficulty type 6); the fade's end runs
//        DSUITitleMenuFunction::OnStartGameFlowImpl 0x327B1A0 (script thunk 0x3268FB0; RTTI method, no arguments), whose
//        New Game branch writes the starting area "_l000_area00" (0x32CC050) and starts the "ds_world" asset (0x3669400;
//        needs GameModule == null). No adapter calls it yet: the live DSUITitleMenuFunction instance is only obtained by
//        hooking the title menu Update (0x3278AB0, vtable slot 14), which OpenStrand does not install, and there is no live
//        call evidence; `startNewGameNative` fails closed with that exact missing evidence (game_offsets.md "Order gate,
//        order hide, title load ...").
//
// Title load 0x142624A70, splash skip, room wake, and the title-wait / synchronized New Game concepts come from Stranded
// Together (TrollTaylor/stranded-together@937adbe, native/mod/quickstart.cpp, title_wait.cpp, newgame_together.cpp,
// room_together.cpp), checked against build 13300582 and re-made for N-player server authority (CREDITS.md).
#include "codepatch.h"
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include "groupevents.h"
#include "ui.h"
#include "../world/orderflags.h"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::titleflow {
constexpr uint64_t LoadRva=0x2624a70,AppGlobalRva=0x7be6330,SplashVtableRva=0x3e94988,SplashSlot=14,SetFocusRva=0x1b4e7d0,PageFinishedRva=0x1b1eb60,DialogFlagRva=0x5558f78;
constexpr uint64_t RoomWakeRva=0x33ca730,MenuSysGlobalRva=game::Menu::Slot,SplashUpdateRva=0x3278770,SplashState=0xa0,SplashNext=0xa1,SplashEndTag=0xa8;
constexpr int CommonDialogPageId=6,TitlePageId=8,SaveLoadPageId=17;   // EDSUIMenuPageId: CommonDialogueMenu, TitleMenu, SaveDataLoadMenu (ui.h)
constexpr size_t LoadPrologueBytes=6;             // 40 56 41 54 41 57 (push rsi; push r12; push r15)
// The pinned native New Game candidate (build 13300582), read only. NewGameStartRva is DSUITitleMenuFunction::OnPressAcceptFontSize
// (the game's New Game start: cue, fade, start type +0x130 = 1, input lock 0x63ed7512, profile difficulty); the fade's end
// runs NewGameFlowRva = DSUITitleMenuFunction::OnStartGameFlowImpl (script thunk 0x3268fb0; RTTI method, no arguments), whose
// New Game branch calls the area write and the world start.
constexpr uint64_t NewGameStartRva=0x3279dd0,NewGameFlowRva=0x327b1a0,NewGameSetAreaRva=0x32cc050,NewGameStartWorldRva=0x3669400;
// [this+0x130] start type: DSUITitleMenuFunction::ctor_impl 0x326f220 (instruction at 0x326f2d3) and the title page
// init (vfunc_13 0x3278430, instruction at 0x32786bb) both write the word 0x02ff at +0x130, i.e. start type 0xff
// (-1, the pre-accept sentinel) and difficulty byte 2 (Normal) at +0x131. OnPressAcceptFontSize 0x3279dd0 writes 1
// (its New Game accept); FUN_14327b140 writes 3 for another flow. The live 2026-12-11 text-size-panel read saw -1/2.
constexpr int TitleStartTypeIdle=-1,TitleStartTypeNewGame=1,TitleStartTypeOtherFlow=3;
constexpr uint64_t TitleStartTypeCtorSite=0x326f2d3,TitleStartTypeInitSite=0x32786bb;
// The seven direct call/jump sites inside OnPressAcceptFontSize and their targets (build 13300582), checked read-only by
// newGamePinsDiffer. The UI-globals target is the layout name game::UIHub::Getter.
constexpr uint64_t NewGameCueSite=0x3279de4,NewGameCueRva=0x3284870,NewGameFadeSite=0x3279dfe,NewGameFadeRva=0x1b56940,
    NewGameUiSite=0x3279e0a,NewGameInputSite=0x3279e17,NewGameInputRva=0x300e240,
    NewGameProfileGetSite=0x3279e1c,NewGameProfileGetRva=0x2dd4170,
    NewGameProfileSetSite=0x3279e31,NewGameProfileSetRva=0x2dcf930,
    NewGameSaveSite=0x3279e67,NewGameSaveRva=0x2dcdab0;
// The Xbox app build (docs/design/xbox.md) inlines the cue, the profile getter, the profile set and the settings save into
// OnPressAcceptFontSize (the cue, the getter and the save have no out-of-line copy there at all; the set has, 0x366e880):
// there NewGameCueRva, NewGameProfileGetRva, NewGameProfileSetRva and NewGameSaveRva are not read as call targets; their sites carry the inlined bytes instead (titleflow.cpp newGameInlinedPins). The
// title load there reads the application object's fields as globals and ignores the rcx the callers pass; its first
// 6 bytes are push rsi; push r13; push r14 (whole instructions, the same Rel5 steal). The fields of this file (+0x130,
// +0x131, +0xa0, +0x50/+0xd0, +0x110; the splash's +0xa0/+0xa1/+0xa8) are the same in both builds.
// DSUITitleMenuFunction (RTTI descriptor 0x4d74090, size 0x148): vtable 0x3e94be8 (the instance's first qword), slot 14
// (+0x70) = 0x3278ab0, the per-frame Update(this, dt). It is the only verified source of the live instance (`this`) the
// native New Game path needs; see the observation below.
constexpr uint64_t TitleMenuVtableRva=0x3e94be8,TitleUpdateRva=0x3278ab0;
constexpr uint64_t TitleUpdateSlot=14;
constexpr uint64_t TitleObserveCurrentMs=2000;   // an Update this recent means the recorded instance is live now
// DSUITitleMenuFunction fields the New Game start reads/writes (build 13300582, size 0x148): OnPressAcceptFontSize
// reads [this+0x110] for the start cue (0x3284870), starts the root fade with [this+0xa0] and [[this+0x50]+0xd0],
// writes the start type 1 at +0x130 (FUN_14327b140 writes 3 for another flow), takes the UI input lock, and writes
// [this+0x131] as profile difficulty type 6 (0x2dcf930); OnStartGameFlowImpl reads +0x130 and its 1 branch starts the
// "ds_world" asset. Read-only: OpenStrand never writes or guesses title-menu fields.
constexpr uint64_t TitleStartType=0x130,TitleDifficulty=0x131,TitleFadeTarget=0xa0,TitleFadeOwner=0x50,
    TitleFadeOwnerSlot=0xd0,TitleCueArg=0x110;
// Exact live runtime proof gate for automatic direct native OnPressAcceptFontSize (0x3279dd0) invocation. Remains false
// (keeping automatic and release dispatch disabled and the normal launch path fail-closed) until a disposable run
// exercises the explicit one-shot lab direct call (`titleflow direct`) and observes the accept and the world. The
// pre-accept fields are now observed live on the text-size panel (2026-12-11: start type -1 from the pinned
// constructor, difficulty 2, nonzero cue/fade, input lock clear), and the native pad accept is proven; only the live
// direct-call proof is missing.
constexpr bool NewGameRuntimeProofVerified=false;

struct Spec {
    uint32_t type=0,index=0;
    bool operator==(const Spec& o) const {return type==o.type&&index==o.index;}
    bool operator!=(const Spec& o) const {return !(*this==o);}
};
// ContinueLastSave arguments passed by Application_sExportedContinueLastSave (0x2642a00 -> 0x2624a70).
constexpr Spec ContinueSpec{uint32_t(world::orderflags::TitleSaveContinueType),uint32_t(world::orderflags::TitleSaveContinueIndex)};

// "TYPE INDEX" (decimal, one space or comma between): type 0..15, index 0..999. Empty or malformed: nothing (no hard refusal, a warning).
std::optional<Spec> parse(const std::string&);
// The splash's pre-logo update (state 0, or state 1 after the first update ran before install, both with next 1), with
// no settings-reset dialog open: the logos are skipped once.
bool skipSplash(bool enabled,int state,int next,bool dialogOpen);
// True when the UI is on the title screen (TitleMenu, SaveDataLoadMenu, or an in-title confirmation dialog) and not in the world.
bool isTitleUi(const ui::State&,bool inWorld,bool wasOnTitle=false);
// Deterministic 52-bit session key from `title_flow_session` (empty -> TitleDefaultKey = 1).
int64_t sessionKeyOf(const std::string& sessionName);

// ---- Continue/Load gate (pure decision + published hook view) ---------------------------------------------------------
enum class GateWhy : uint8_t {Own,Off,InWorld,Allowed,WaitingForLeader,NewGameActive,WrongSlot};
const char* gateWhyText(GateWhy);
struct LoadInput {
    bool own=false;                    // mod's own call (Bypass)
    bool enabled=false;                // title_flow is explicitly enabled
    bool inWorld=false;                // porter is in the world (title gate never touches in-world reloads)
    bool gating=false;                 // shared title gate is holding Continue/Load
    bool allowed=true;                 // leader released Continue/Load (or this player is the leader)
    bool newGameArmed=false;           // synchronized New Game is active/armed
    std::optional<Spec> requiredSlot;  // when set, only this exact slot is permitted
    Spec requested{};                  // slot requested by the game's 0x2624a70 call
};
struct GateVerdict {bool allow=true;GateWhy why=GateWhy::Off;};
GateVerdict decideLoad(const LoadInput&);

struct GateView {
    bool enabled=false,inWorld=false,gating=false,allowed=true,newGameArmed=false;
    std::optional<Spec> requiredSlot;
};
void publishGate(GateView);
inline int& bypassHere(){thread_local int n=0;return n;}
struct Bypass {Bypass(){++bypassHere();}~Bypass(){--bypassHere();}Bypass(const Bypass&)=delete;Bypass& operator=(const Bypass&)=delete;};
GateVerdict checkLoad(uint32_t type,uint32_t index,double nowMs);
struct LoadRefusal {Spec requested{};GateWhy why=GateWhy::WaitingForLeader;double at=0;};
std::vector<LoadRefusal> takeLoadRefusals();
// DSUITitleMenuFunction's Continue (0x32778f0) fades the whole title out, hides it (0x327b1a0) and only then asks for the load, so a
// load refused there left a black screen for good (live tc4, 2026-12-22). A Continue that has to wait is therefore refused here,
// before the fade: the menu stays. A refusal is kept as one of the load; a Continue that may start is not yet a load that passed.
constexpr uint64_t ContinueRva=0x32778f0,ContinueTypeSite=0x327791f;
const codepins::Table& continuePins();
bool continueMayStart(double nowMs);
// The title loads the gate let through (this game's own Continue/Load on the title, or the mod's own authorized load): the
// coordinator learns from them that this title visit ended in a load, not a New Game. In-world loads are not kept.
std::vector<Spec> takeLoadPasses();
struct GateCounts {uint64_t checked=0,refused=0;};
GateCounts gateCounts();
void resetGateCounts();

// ---- B9 Coordinator (pure N-player state machine; no clock, no I/O) ---------------------------------------------------
using Phase=world::orderflags::TitlePhase;
const char* phaseName(Phase);
constexpr double RenewMs=double(world::orderflags::TitleRenewSeconds)*1000.0;
constexpr double KeepMs=double(world::orderflags::TitleKeepSeconds)*1000.0;
// How long the host's New Game holds the guests' Continue/Load after the host entered its new world (they start New Game
// too); renewed while the host plays, then the host withdraws and the guests are free again.
constexpr double NewGameHoldMs=5*60*1000.0;
constexpr size_t MaxPeers=64;

groupevents::Event toEvent(int64_t sessionKey,Phase phase,uint32_t nonce,uint8_t difficulty,uint16_t saveType,uint16_t saveIndex);

struct PeerState {
    int64_t party=0;
    std::string name;
    Phase phase=world::orderflags::TitleIdle;
    uint32_t nonce=0;
    uint8_t difficulty=uint8_t(world::orderflags::TitleDiffNone);
    uint16_t saveType=uint16_t(world::orderflags::TitleSaveTypeNone);
    uint16_t saveIndex=uint16_t(world::orderflags::TitleSaveIndexNone);
    bool leader=false;
    uint64_t stamp=0;
    double heardAt=0;
};

class Coordinator {
public:
    struct Step {
        std::vector<groupevents::Event> say;
        std::vector<std::string> log;
        bool triggerNewGame=false;
        uint8_t newGameDifficulty=2;
        uint32_t newGameNonce=0;
        bool triggerLoad=false;
        Spec loadSpec{};
        uint32_t loadNonce=0;
        GateView gate{};
    };
    explicit Coordinator(bool enabled=false,int64_t sessionKey=world::orderflags::TitleDefaultKey);
    void configure(bool enabled,int64_t sessionKey);
    bool enabled() const {return enabled_;}
    int64_t sessionKey() const {return sessionKey_;}
    void setMe(int64_t party){if(party>0)me_=party;}
    void setLeader(bool yes){isLeader_=yes;if(yes)sawOwner_=true;}
    bool isLeader() const {return isLeader_;}
    bool sawOwner() const {return sawOwner_;}
    Phase phase() const {return localPhase_;}
    uint32_t nonce() const {return localNonce_;}
    size_t peerCount() const {return peers_.size();}
    size_t readyCount() const;
    const std::map<int64_t,PeerState>& peers() const {return peers_;}

    // Process one server event of kind `titleflow`. Foreign, stale, malformed or unauthorized events are harmlessly ignored.
    void hear(const groupevents::Event&,double nowMs);
    // The server process epoch (the prefix of an events answer's version): a different one means the server restarted, so
    // the peers and the local title phase it knew are gone. The session key and the opt-in stay.
    void hearEpoch(const std::string& epoch);

    // The player's own title, without any command (the default flow for players; leader = the server's owner, the host):
    //  - a guest waits on the title only while the host is on the title too (a fresh owner entry that is not idle);
    //  - the host's own Continue/Load (seen through the gate, titleLoadSeen) releases the guests: a Continue makes their
    //    games continue as well, any other slot lets them pick their own;
    //  - a host who leaves the title for the world without a load (watchLoads: the gate detour is in, so a load would have
    //    been seen) started a New Game: the guests' Continue/Load stays held for NewGameHoldMs so they start New Game too.
    // Nothing is automatic on a server without an owner, and for the guests nothing but the gate and the released load.
    void watchLoads(bool yes){watchLoads_=yes;}
    std::string titleLoadSeen(const Spec& requested,double nowMs);   // what it did, for the log ("" nothing)
    // Local actions (all idempotent; refused cleanly when disabled, in-world, or unauthorized).
    std::string readyNewGame(uint8_t difficulty,double nowMs,uint32_t nonce=0);
    std::string startNewGame(uint8_t difficulty,double nowMs);
    std::string gateLoad(double nowMs);
    std::string allowLoad(std::optional<Spec> slot,double nowMs);
    std::string cancel(double nowMs);

    struct NewGameCoordView {
        bool enabled=false,onTitle=false,inWorld=false;
        Phase localPhase=world::orderflags::TitleIdle;
        bool localDirecting=false,localReady=false;
        bool hasDirective=false;
        Phase directivePhase=world::orderflags::TitleIdle;
        uint32_t directiveNonce=0;
        uint8_t directiveDifficulty=uint8_t(world::orderflags::TitleDiffNone);
        uint32_t cancelledNonce=0,executedNewGameNonce=0;
    };
    // Read-only snapshot of coordinator state for the synchronized New Game launch adapter (no state mutation).
    NewGameCoordView newGameState(double nowMs) const;
    uint64_t epochGeneration() const {return epochGen_;}
    // Advance one tick on the game thread. worldModule: the game's world module is up (GameModule non-null), which a New
    // Game reaches about 1.5 s after its accept, long before its opening cutscenes end and the porter is in the world.
    Step step(bool onTitle,bool inWorld,double nowMs,bool worldModule=false);
    std::string describe(double nowMs) const;
    // For the card on the title screen (cards.h): who leads, whether he waits there too or has begun a new game, who else is on the title.
    struct Seen {bool leader=false,hostSeen=false,hostWaits=false,newGame=false;std::string hostName;std::vector<std::string> here;};
    Seen seen(double nowMs) const;
private:
    uint32_t highestHeardNonce() const;
    const PeerState* activeDirective(double nowMs) const;
    bool ownerOnTitle(double nowMs) const;
    void prunePeers(double nowMs);
    void emitLocal(Step& out,double nowMs);
    void endTitleVisit(Step& out,double nowMs);

    bool enabled_=false;
    int64_t sessionKey_=world::orderflags::TitleDefaultKey;
    int64_t me_=0;
    bool isLeader_=false,sawOwner_=false;
    bool onTitle_=false,inWorld_=false;
    Phase localPhase_=world::orderflags::TitleIdle;
    uint32_t localNonce_=0;
    uint8_t localDifficulty_=uint8_t(world::orderflags::TitleDiffNone);
    uint16_t localSaveType_=uint16_t(world::orderflags::TitleSaveTypeNone);
    uint16_t localSaveIndex_=uint16_t(world::orderflags::TitleSaveIndexNone);
    double lastSaidAt_=-1e9;
    bool dirty_=false;
    uint32_t executedNewGameNonce_=0;
    uint32_t executedLoadNonce_=0;
    uint32_t cancelledNonce_=0;
    uint32_t notedNewGameNonce_=0;
    uint64_t epochGen_=0;
    std::string epoch_;              // the server process the state above came from ("" before the first answer)
    bool epochReset_=false;          // the next step says a restart was seen
    std::map<int64_t,PeerState> peers_;
    bool watchLoads_=false;          // the gate detour is in: every title load of this game passes titleLoadSeen
    bool titleVisit_=false;          // this game was on the title since it last left the world
    bool loadSeen_=false;            // ... and a title load went through in that visit
    double newGameHoldUntil_=0;      // the host's New Game hold (in the world) ends then
};

// ---- Pure detour builder for LoadRva (testable on fake memory without Windows) ----------------------------------------
// The same for the title menu's own Continue (ContinueRva, its first six bytes push rbx; sub rsp,0x20), see continueMayStart.
bool buildContinueDetour(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why);
bool buildLoadDetour(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why);

// ---- The game (Windows; elsewhere these return false or a reason). Game thread unless said. ---------------------------
// "" when the title load's first bytes are as pinned, else why not.
std::string verifyLoad(const discovery::Sampler&);
// Load the save slot as the title menu does. False: not at title (GameModule != null), app not initialized, or pins differ.
bool titleLoad(const discovery::Sampler&,const Spec&);
// Continue/Load gate detour on LoadRva (0x2624a70). Idempotent; only installed when `title_flow` and `title_flow_apply` are on.
std::string installTitleGate(discovery::Sampler&);
void uninstallTitleGate();
bool titleGateInstalled();
std::string titleContinueWhy();   // why the menu's own Continue is not held before its fade, "" when it is

// Native New Game starter seam. Read-only pin probe: "" when the New Game start 0x3279dd0, its seven direct call/jump
// targets (cue, fade, UI globals, input lock, profile getter/set, settings save), the flow end 0x327b1a0 and both calls of
// its New Game branch (0x32cc050 area, 0x3669400 world) carry the pinned bytes/targets; else the first difference. Never
// calls the game.
std::string newGamePinsDiffer(const discovery::Sampler&);
// Read-only title readiness for a native starter: GameModule is null and the application object at image+0x7be6330 has a
// vtable (the same guard the title load uses). False when the game is not on the title or the state cannot be read.
bool newGameTitleReady(const discovery::Sampler&);
// Why automatic synchronized New Game cannot run here (fail closed, always non-empty): the candidate bytes differ, or the
// candidate is pinned but the missing evidence (a verified live DSUITitleMenuFunction instance and live call evidence).
std::string verifyNewGame(const discovery::Sampler&);
bool startNewGameNative(const discovery::Sampler&,uint8_t difficulty,std::string& why);

// ---- Native title-menu Update instance: opt-in lab observation -------------------------------------------------------
// The title menu's Update (DSUITitleMenuFunction vtable 0x3e94be8 slot 14 = 0x3278ab0) is the only verified source of the
// live instance (`this`). `titleflow observe on` patches that one vtable slot to a stub that records `this` and forwards
// the original call unchanged; no other byte is touched and New Game is never called. Off unless the lab verb asks for
// it. `titleflow status` reports an instance only while all three hold: the pinned build (the Update prologue and the
// New Game candidate pins), the title menu context (GameModule null and the title page up), and a current Update (the
// recorded `this` still carries the title vtable and the Update ran within TitleObserveCurrentMs).
struct ObserveInput {
    bool armed=false,observed=false,gameModuleNull=false,titlePage=false,pinnedBuild=false,vtableMatches=false;
    uint64_t instance=0,lastMs=0,nowMs=0;   // lastMs: when the Update was last seen; nowMs: the status read
};
struct ObserveView {bool valid=false;const char* why="observation_off";double ageMs=-1;};   // why: a short status code
ObserveView validateTitleObservation(const ObserveInput&);
// "" when the title menu Update prologue and vtable slot are as pinned, else the first difference. Read only; `stub`
// lets the slot hold the observation stub while it is armed.
std::string titleMenuPinsDiffer(const discovery::Sampler&,uint64_t stub=0);
// Patches the one title menu Update vtable slot, only on the pinned build (the Update and New Game pins); "" armed, else
// why not. Idempotent. Only the lab `titleflow observe on` verb calls this: nothing installs it by default.
std::string installTitleObservation(discovery::Sampler&);
void uninstallTitleObservation();
bool titleObservationArmed();
struct ObserveStatus {bool armed=false,valid=false;uint64_t instance=0,ticks=0;double ageMs=-1;std::string why;
    // Native New Game accept/flow evidence from the same opt-in callback (read only): the first start type 1 seen
    // on the pinned title instance, the input lock the accept took (sampled by the callback while the title is up and
    // latched so it survives the title->world transition), and the world module the flow end starts. Accept fields
    // are set only after the accept was latched.
    bool accept=false,acceptSameInstance=false,lockKnown=false,lockHeld=false,lockSeen=false,world=false;
    uint64_t acceptInstance=0,acceptVtable=0,acceptFadeTarget=0,acceptFadeOwner=0;
    int acceptStartType=0;
    double acceptAgeMs=-1,flowMs=-1;};
ObserveStatus titleObservation(const discovery::Sampler&,uint64_t nowMs);
// True when the accept latch belongs to the title instance observed now. The separate input-lock latch (`ng_lock_seen`)
// is evidence that survives the title->world transition; on its own it never blocks, because it can be left over from an
// earlier title instance (live 2026-12-11: start type -1 and every pre-accept field ready while ng_lock_seen=1).
bool newGameAcceptAlreadyLatched(const ObserveStatus&);
// "ng_observe=... ng_instance=..." for `titleflow status` (an address is printed only when valid); the accept/flow
// tokens are appended only when they have something to report.
std::string observeStatusText(const ObserveStatus&);

// ---- Native New Game accept/flow observation (pure side; the verified Update callback reads only) ---------------------
// The opt-in Update callback reads [this], [this+0x130], [this+0xa0] and [this+0x50] of the live title instance on
// every call. Nothing is called, no other byte is read and no hook is added. The first start type 1 on the pinned
// DSUITitleMenuFunction vtable is the native New Game accept (OnPressAcceptFontSize 0x3279dd0); the world module
// appearing afterwards is its flow end (OnStartGameFlowImpl 0x327b1a0 -> the "ds_world" start).
struct NewGameStepInput {
    bool armed=false;
    uint64_t instance=0,vtable=0,titleVtable=0;   // this, [this] and the pinned DSUITitleMenuFunction vtable
    int startType=-1;                             // [this+0x130], -1 when unread
    uint64_t fadeTarget=0,fadeOwner=0;            // [this+0xa0] and [this+0x50]
    double nowMs=0;
};
struct NewGameAccept {
    bool accepted=false;
    uint64_t instance=0,vtable=0,titleVtable=0,fadeTarget=0,fadeOwner=0;
    int startType=0;
    double atMs=0;
};
// Latch the first native New Game accept (start type 1, the pinned title vtable, a live instance). Idempotent: the
// first wins; a later start type 3 (another flow) or a different instance never replaces it. False: not an accept.
bool latchNewGameAccept(NewGameAccept&,const NewGameStepInput&);

struct NewGameFlowInput {
    const NewGameAccept* accept=nullptr;
    bool moduleKnown=false;        // the GameModule slot was read
    bool gameModuleNull=true;      // the title's guard; false means the world module exists (the flow completed)
    bool lockKnown=false,lockHeld=false;   // the bounded input-lock read while the title is up
    double nowMs=0;
};
struct NewGameFlowView {
    bool accepted=false,sameInstance=false,inputLocked=false,world=false;
    double flowMs=-1;
};
// Judge a new-game observation: the accepted instance must carry the pinned title vtable, the lock is reported only
// when it was read, and the world is the flow completion only after an accept.
NewGameFlowView validateNewGameFlow(const NewGameFlowInput&);

// The input lock the native New Game accept takes (OnPressAcceptFontSize 0x3279dd0 -> 0x300e240; the body 0x300e320
// sets bit 3, value 8, of the flags). U = *(image+game::UIHub::Slot), L = *(U+game::UIHub::InputLock) and held =
// (*(L+game::UIHub::InputLockFlags) & game::UIHub::InputLockHeld) != 0; the flow end's release 0x300e270 clears that
// bit. Read only, no game call; known=false when the hub, its vtable, the lock object or the flags are unreadable.
bool readTitleInputLock(const discovery::Sampler&,bool& known);
struct NewGameLockInput {
    bool accepted=false;                 // the native accept was latched on this title Update
    bool moduleKnown=false;              // the GameModule slot was read
    bool gameModuleNull=false;           // the title is still the frontend (no world module yet)
    bool lockKnown=false,lockHeld=false; // the bounded UI-hub read taken during this Update
};
// Latch that the accept's input lock was held. The per-frame title Update callback calls this while the title is the
// frontend; `seen` must stay true after the flow end starts the world module (the status read no longer reaches the
// lock there). True only when this call newly latched it.
bool latchNewGameLock(bool& seen,const NewGameLockInput&);

// ---- B9 Synchronized New Game native launch adapter (explicit disposable opt-in, automatic invocation disabled) ------
// Strict decimal nonce parser for lab commands (`titleflow launch NONCE`): accepts 1..TitleNonceMost only; rejects 0,
// signs, non-digits, overflow and trailing tokens.
std::optional<uint32_t> parseNewGameNonce(const std::string&);
// True only when the UI reader (read with focus=true) proves ordinary New Game preparation has reached the text-size
// (+0xB8) panel inside TitleMenu (page 8, no modal dialog open, focused text-size element).
bool isNewGameTextSizePanel(const ui::State&);
// True for the pinned pre-accept start type [this+0x130]: -1, the constructor and page-init sentinel.
bool newGamePreAcceptStartType(int type);
// Read-only snapshot of the exact DSUITitleMenuFunction fields OnPressAcceptFontSize (0x3279dd0) reads/writes, plus the
// bounded UIHub input lock. Never writes title memory and never calls the game; only call on a validated live instance.
struct NewGameTitleState {
    bool readable=false;
    uint64_t instance=0,vtable=0;
    int startType=-1;                                                     // [this+0x130]: 0 idle, 1 New Game, 3 other flow
    bool difficultyKnown=false;
    uint8_t difficulty=uint8_t(world::orderflags::TitleDiffNone);         // [this+0x131]: profile difficulty passed to 0x2dcf930
    uint64_t cueArg=0;                                                    // [this+0x110]: start cue arg to 0x3284870
    uint64_t fadeTarget=0,fadeOwner=0,fadeCallback=0;                     // [this+0xa0], [this+0x50], [[this+0x50]+0xd0]
    bool lockKnown=false,lockHeld=false;                                  // UIHub input lock (readTitleInputLock)
};
NewGameTitleState readNewGameTitleState(const discovery::Sampler&,uint64_t instance);
// Human-readable list of the exact runtime proofs still missing before direct native OnPressAcceptFontSize invocation.
std::string unresolvedNewGamePrerequisites();

enum class NewGameAbort : uint8_t {
    None,ReleaseBuild,OptInOff,AutomaticDisabled,WrongPhase,LocalNotReady,MalformedNonce,DuplicateNonce,
    InvalidDifficulty,BuildNotPinned,NotOnTitle,StaleInstance,NotTextSizePanel,TitleStateUnready,
    FlowAlreadyStarted,DifficultyNotConfirmed,InputLockHeld,RuntimeProofMissing,LabProofUsed,NoInvoker,InvokeFailed
};
const char* newGameAbortCode(NewGameAbort);
const char* newGameAbortText(NewGameAbort);

struct NewGameDispatchInput {
    bool releaseBuild=false;          // true in COOP_RELEASE (disposable opt-in always refused)
    bool titleFlowEnabled=false;      // config.titleFlow
    bool applyEnabled=false;          // config.titleFlowApply
    bool disposableOptIn=false;       // config.titleFlowNewGameLab (explicit disposable opt-in)
    bool automaticInvocation=true;    // automatic invocation stays disabled until exact live runtime proof exists
    bool runtimeProofVerified=false;  // false in live builds while NewGameRuntimeProofVerified is false
    bool explicitLabCall=false;       // the explicit one-shot lab direct invocation; the only way past the proof gate
                                      // while NewGameRuntimeProofVerified is false. Never automatic, never release.
    bool titleReady=false;            // newGameTitleReady(s): GameModule==null and app vtable non-null
    bool textSizePanel=false;         // isNewGameTextSizePanel(ui): ordinary New Game prep at text-size panel
    bool acceptAlreadyLatched=false;  // native accept already latched on the title instance observed now
    Coordinator::NewGameCoordView coord{};
    ObserveInput observe{};           // live DSUITitleMenuFunction observation (validated via validateTitleObservation)
    NewGameTitleState titleState{};   // read-only fields of the observed title instance + input lock
    uint64_t requestedNonce=0;        // explicit nonce (1..TitleNonceMost, must match coord.directiveNonce)
    uint32_t dispatchedNonce=0;       // highest nonce already dispatched in this epoch (at-most-once guard)
};
struct NewGameDispatchVerdict {
    bool allow=false;
    NewGameAbort abort=NewGameAbort::OptInOff;
    uint64_t instance=0;
    uint32_t nonce=0;
    uint8_t difficulty=uint8_t(world::orderflags::TitleDiffNone);
    std::string detail;
};
NewGameDispatchVerdict validateNewGameDispatch(const NewGameDispatchInput&);

// Smallest guarded single-shot dispatch seam: evaluates every prerequisite fail-closed, invokes the bound callback at
// most once per monotonic nonce with the verified live `this` pointer, and resets its dispatched nonce on epoch change.
// The explicit one-shot lab call is additionally at most once per adapter process (labCallUsed_).
class NewGameLaunchAdapter {
public:
    using Invoker=std::function<bool(uint64_t instance)>;
    void reset(){dispatchedNonce_=0;epochGen_=0;labCallUsed_=false;last_=NewGameDispatchVerdict{};}
    void syncEpoch(uint64_t epochGen){if(epochGen!=epochGen_){epochGen_=epochGen;dispatchedNonce_=0;}}
    uint32_t dispatchedNonce() const {return dispatchedNonce_;}
    bool labCallUsed() const {return labCallUsed_;}
    const NewGameDispatchVerdict& lastVerdict() const {return last_;}
    NewGameDispatchVerdict evaluate(NewGameDispatchInput in) const {
        in.dispatchedNonce=dispatchedNonce_;
        return validateNewGameDispatch(in);
    }
    NewGameDispatchVerdict dispatch(NewGameDispatchInput in,const Invoker& invoke);
private:
    uint32_t dispatchedNonce_=0;
    uint64_t epochGen_=0;
    bool labCallUsed_=false;
    NewGameDispatchVerdict last_{};
};

// Assemble a read-only dispatch input from live game/coordinator/UI state (runtimeProofVerified is always
// NewGameRuntimeProofVerified=false; dereferences the title instance ONLY when the observation is currently valid).
NewGameDispatchInput buildLiveNewGameDispatchInput(const discovery::Sampler&,const Coordinator&,const ui::State&,
    uint64_t nowMs,bool applyEnabled,bool disposableOptIn,bool automaticInvocation,uint64_t requestedNonce);
// Run the guarded adapter on live state; without live runtime proof (NewGameRuntimeProofVerified=false) this always
// fails closed without calling the game.
NewGameDispatchVerdict dispatchNewGameNative(NewGameLaunchAdapter&,const discovery::Sampler&,const Coordinator&,
    const ui::State&,uint64_t nowMs,bool applyEnabled,bool disposableOptIn,bool automaticInvocation,
    uint64_t requestedNonce,const NewGameLaunchAdapter::Invoker& invoker={});
// The explicit one-shot lab-only direct invocation (`titleflow direct`): builds the live input, marks the call explicit
// (the only path past the runtime-proof gate while NewGameRuntimeProofVerified is false), and dispatches it with the
// invoker. It still refuses release builds, automatic invocation and every nonce/readiness/pin/panel/lock guard; the
// adapter allows one explicit call per process. Empty invoker: no call, NoInvoker.
NewGameDispatchVerdict dispatchNewGameLabOnce(NewGameLaunchAdapter&,const discovery::Sampler&,const Coordinator&,
    const ui::State&,uint64_t nowMs,bool applyEnabled,bool disposableOptIn,uint64_t requestedNonce,
    const NewGameLaunchAdapter::Invoker& invoker={});
// The one-shot MinGW fault-guarded direct call to OnPressAcceptFontSize 0x3279dd0. Immediately before the call it
// re-checks the pins, title readiness and the observed instance's pre-accept fields (idle start type, expected
// difficulty, nonzero cue/fade, input lock known clear). A one-shot vectored-exception guard returns to the caller
// instead of the game's crash handler if the pinned start faults. Lab only: `titleflow direct` is the only caller; it
// never sets NewGameRuntimeProofVerified. False with `why` set when anything is not ready or the call faulted.
bool invokeNewGameNativeGuarded(const discovery::Sampler&,uint64_t instance,uint8_t expectedDifficulty,std::string& why);
// Status tokens for `titleflow status` / `titleflow adapter`: returns "ng_adapter=off" when disposableOptIn is false
// (preserving the existing status format), or detailed readiness/prerequisite tokens when opted in or inspected.
std::string adapterStatusText(bool disposableOptIn,const NewGameDispatchVerdict&,bool textSizePanel,
    const NewGameTitleState&,bool verbose=false);

// WakeupPrivateRoomStateById(id): sets the room record's wake bit and starts its flow. From the open world it does not load the room.
std::string verifyRoom(const discovery::Sampler&);
bool roomWake(const discovery::Sampler&,uint32_t id);
// The pinned boot-splash update site (build 13300582, read-only): vtable 0x3E94988 slot 14 holds vfunc_14 0x3278770 and
// its prologue is pinned too, so a moved function is refused as well as a different slot value. Empty when both match,
// else why not. Cross-platform so the game-free tests drive the same check.
std::string verifySplash(const discovery::Sampler&);
// The boot logos: the splash page's update (vtable slot 14) skips them once from the pre-logo step (state 0, or state 1
// when the game's first update ran before the slot was patched) when `skip_logos` is on. Installed at startup (Runtime::init,
// before the game's first frame) so the page-on state 0 is not missed; `installSkipLogos` stays idempotent for a later retry.
std::string installSkipLogos(discovery::Sampler&);   // "" installed; else why not. Idempotent.
bool skipLogosInstalled();
std::string skipLogosReceipt();                       // empty until the native splash update makes its decision
// "Login Upon Launch" (EDSPlayerProfileValueType::AutoLogin, a byte of the profile's options, settingsmatch.h ProfileBytes). Alone there is no server to log in
// to: the game tries all the same and says three times, before and after the load, that it could not. So it is held off while he plays alone. On a group's
// server the login is how the game meets it: there it is put back, but only when it was this that turned it off (`held`: a file beside the config,
// because the game may have kept the value with his settings); his own choice stays.
constexpr uint64_t OptionAutoLogin=9;
struct LoginStep { std::optional<uint8_t> write;std::optional<bool> held; };   // what to write into the option, and whether the file is to be there
LoginStep loginStep(bool alone,uint8_t now,bool held);
}
