#pragma once
// Lab area change (`areachange state|go AREA|accept`, the reloadable feature module, lab builds only): read the area
// manager, ask the game for another area through its own request on the game thread when the world gate is clear, and
// press the loading screen's Accept once the screen has waited long enough. For the story automation: a teleport leaves
// the area manager where it was, and an area change is what makes the game stream the new area's scenes.
// Addresses and the settle rule: game_offsets.md, "Stranded Together addresses (batch 1, static)", B3 (from Stranded
// Together, native/mod/story_jump.cpp@937adbe). Build 13300582. The decisions are here without a game (areachange_test.cpp);
// modfeat.cpp reads the game and makes the calls.
//
//   areachange state        one AREACHANGE state line: the area manager (+0x48 area, +0x4C pending, +0xA0/+0xA4 the request's
//                           arguments, +0xA8 valid, +0xA9 arrival), session +0x44C, the game state words, the loading screen
//   areachange go AREA [noaccept]   RequestAreaChange(session, AREA, -1, -1) when the gate is clear (refused with the
//                           reason otherwise); then every change of the manager or the state words is logged, and the
//                           loading screen's Accept is pressed once its conditions have held for 2.5 s (unless noaccept)
//   areachange accept       the Accept now, only when the settle rule holds
//   areachange stop         forget a running `go` (nothing is undone)
#include "codepins.h"
#include "gamelayout.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace mod::areachange {
// Globals and offsets (RVAs from the image base).
constexpr uint64_t SessionSlot=game::GameModule::Slot,AreaMgrSlot=0x7ae90e8,UiRootSlot=game::UIHub::Slot,GameStateSlot=game::DSGameState::Slot;
// Where each function loads its global (bytes after its entry), the UI root getter's load, and the PE header pointer.
constexpr uint64_t RequestAreaLoad=0x14,PressAcceptLoad=0x25,LoadBusyLoad=0x9,UiRootGetterLoad=0x30125b9,PeHeaderPointer=0x3c;
constexpr uint64_t MgrState=0x28,MgrArea=0x48,MgrPending=0x4c,MgrArgA=0xa0,MgrArgB=0xa4,MgrValid=0xa8,MgrArrival=0xa9;
constexpr uint64_t SessionLoadPending=0x44c,UiLoadingScreen=0x2c8,LoadingShown=0x18,GsCurrent=0x8,GsRequested=0x10;
// The functions: RequestAreaChange(session, i16 area, i32 -1, i32 -1) -> u8, the busy predicate(session) -> u8, the loading
// screen's OnPressAccept(null), its LoadBusy(ls) -> u8.
constexpr uint64_t RequestArea=0x26368a0,BusyPredicate=0x26303b0,PressAccept=0x3258eb0,LoadBusy=0x324ee40;
// RequestAreaChange's own steps (the Xbox app's build compiled it into its one caller, the area-change event 0x33e5a60): the
// busy predicate (the session's save list, then the manager's own busy check), the manager's switch(mgr, u16 area, i32,
// i32) -> u8 and, when the switch is granted, the game state's bit set(gs, AreaChanging). The caller's load of the area
// manager is that global's place on a build without RequestAreaChange.
constexpr uint64_t SwitchArea=0x32c6b80,StateSet=0x2dce3d0,RequestCaller=0x33e5a60,RequestCallerLoad=0x33e5ae9;
// DSGameState words (EDSGameStateForScript bits 0..30; EDSGameStateForScript2 above 32).
constexpr uint64_t GsCutscene=1ull<<6,GsMovie=1ull<<18,GsLoading=1ull<<22,GsSetup=1ull<<26,GsSystemPause=1ull<<28,
    GsAreaChanging=1ull<<29,GsWaitCloseLoadingScreen=1ull<<41;
constexpr uint16_t NoArea=0xffff;       // +0x4C when no change is pending
constexpr int MaxArea=0x7ffe;           // a request's area is an i16 below the "none" value
constexpr uint64_t SettleMs=2500;       // how long the loading screen's conditions hold before the Accept (a person's pace)
constexpr uint64_t StandMs=3000;        // the world must stand this long in the target area, screen gone, before a `go` is done
constexpr uint64_t TimeoutMs=120000;    // a `go` that is not done by then is dropped with its state logged

// What the verb is asked.
struct Command { enum Kind{State,Go,Accept,Stop} kind=State; int area=-1; bool noAccept=false; };
// `areachange state|go AREA [noaccept]|accept|stop` (no stamp: the resident's offer strips it).
std::optional<Command> parse(const std::string& line);

// One read of the game, taken together on the game thread.
struct Mgr { bool read=false; uint16_t area=NoArea,pending=NoArea; uint8_t valid=0,arrival=0; int32_t state=-1,argA=0,argB=0; };
struct Snapshot {
    bool session=false,mgrThere=false;uint64_t sessionAt=0;
    Mgr mgr;
    uint64_t gsCurrent=0,gsRequested=0;bool gsRead=false;
    uint32_t sessionPending=0;bool sessionPendingRead=false;
    bool lsThere=false;uint8_t lsShown=0;uint64_t ls=0;
    int busy=-1;                  // the game's busy predicate: 1 busy, 0 free, -1 not asked
    bool settled=false;           // the host's own settled-world gate (a world is loaded and no load or page covers it)
    uint64_t gs() const {return gsCurrent|gsRequested;}
};
// Reads the area manager, the state words, session +0x44C and the loading screen (not the busy predicate).
Snapshot read(const discovery::Sampler&);
std::string stateLine(const Snapshot&);
// "" when RequestAreaChange may be asked for `target` now, else why not. The same gate the partner's story jump keeps: a
// session, a valid manager with nothing pending, no area change or load or save in progress, no cutscene or movie, and the
// host's settled world.
std::string requestRefusal(const Snapshot&,int target);
// The loading screen waits for the player: nothing pending, the game no longer changing area or loading, its
// WaitCloseLoadingScreen bit held, the screen shown and the session's load count zero.
bool acceptWaiting(const Snapshot&);
// The change is over: in `target`, nothing pending, no area change, load, setup, pause or Accept wait in the state words, the
// loading screen gone, the busy predicate free and the world settled. (Live: Setup and SystemPause come before the WaitClose
// bit, so a state with the screen up and bit 41 not yet set is not over.)
bool arrived(const Snapshot&,int target);
// "" or why the screen is not waiting yet (for the log).
std::string acceptWhyNot(const Snapshot&);
// The game's side: fakes in the tests, the native calls in modfeat.cpp. Each call is made on the game thread.
struct Api {
    std::function<int(uint64_t session,int area)> request;   // RequestAreaChange: 1 asked, 0 refused, -1 failed
    std::function<int(uint64_t session)> busy;               // 1 busy, 0 free, -1 failed
    std::function<int(uint64_t ls)> loadBusy;                // 1 busy, 0 loaded, -1 failed
    std::function<bool()> accept;                            // OnPressAccept
};
// The pinned code the calls rely on (the bytes of each function's start, the area manager global its request loads, the
// session and game state globals its callers load). "" when all match, else why not; nothing is called before this is "".
std::string pins(const discovery::Sampler&);

// The pins of `build` (codepins::buildName): the pinned build's four functions; the Xbox app's build has no RequestAreaChange
// (pinned instead: the switch, the manager's busy check and the state set its steps call).
const codepins::Table& pinTable(const std::string& build);
// The rip-relative loads that name the globals (pinned-build RVA of the instruction, the global's pinned RVA): on the Xbox
// app's build the area manager's is the request's caller's load.
struct GlobalLoad{const char* name;uint64_t at,global;};
const std::vector<GlobalLoad>& globalLoads(const std::string& build);
// RequestAreaChange(session, area, -1, -1) step by step (what the pinned build's function does, for a build that has it
// inlined): 1 the switch was granted (and the state set), 0 refused (no valid manager, already there, busy, or the switch
// said no), -1 unreadable.
struct RequestOps {
    std::function<bool(uint64_t,void*,size_t)> read;
    std::function<bool(uint64_t session)> busy;   // the busy predicate
    std::function<uint8_t(uint64_t mgr,uint16_t area,int32_t,int32_t)> switchArea;
    std::function<void(uint64_t gs,uint64_t bits)> stateSet;
};
int requestSteps(const RequestOps&,uint64_t mgrSlot,uint64_t gsSlot,uint64_t session,int area);
// The game's own request for this build (the function on the pinned build, its steps on the Xbox app's): the calls of
// Api::request. Pins checked first (pins()). Windows only.
std::function<int(uint64_t session,int area)> nativeRequest(const discovery::Sampler&);

// The image's sections from its PE header (so the pins can tell code from data): empty when the header is not readable.
std::vector<discovery::Section> imageSections(const discovery::Sampler&);

// The state of one `go`, and of the Accept's hold time.
class Accept {
public:
    // The conditions hold now or not (`now` in ms): true once they have held SettleMs without a break.
    bool tick(uint64_t now,bool waiting);
    uint64_t heldMs(uint64_t now) const {return since_?now-since_:0;}
    void reset(){since_=0;}
private:
    uint64_t since_=0;
};
class Driver {
public:
    using Log=std::function<void(const std::string&)>;
    // The command's answer lines go to `log`. `settled`: the host's world gate. Returns 1 handled, -1 handled and refused.
    int command(const Command&,const discovery::Sampler&,const Api&,bool settled,uint64_t now,const Log& log);
    // Every game-thread tick: while a `go` runs, logs each change and presses the Accept when it is time.
    void tick(const discovery::Sampler&,const Api&,bool settled,uint64_t now,const Log& log);
    bool running() const {return on_;}
    unsigned requests=0,accepts=0,refusals=0;
private:
    bool on_=false,accepted_=false,noAccept_=false;int from_=-1,to_=-1;uint64_t t0_=0,standSince_=0;Accept hold_;
    std::string last_;
    void finish(const std::string& how,const Snapshot&,uint64_t now,const Log&);
    bool pinned(const discovery::Sampler&,const Log&,const char* verb);
    bool pinsOk_=false;
};
}
