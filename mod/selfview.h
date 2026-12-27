#pragma once
// The self view (docs/design/character-choice.md 3.8, stage 9; config self_character, launcher "See myself as my character"):
// a player who picked a character other than Sam also sees themself as that character. The local Sam stays the player: he
// walks, rides, carries and is hit as always, his gear keeps drawing on his skeleton; only his own meshes are hidden, through
// the mesh controller's global part mask (our reason 63), and a character body made by charbody.h stands on him, placed every
// tick and posed from his own pose of the frame before (charpose.h, animpose.h). Wherever the body would be wrong the player
// sees plain Sam again: in a load, the private room, a cutscene or other game event (the body is taken away there and made
// again after the quiet time), while the game changes Sam's clothes (it waits for his paint, which needs him drawn), while the
// game hides Sam itself, and for a hold after each of those. Sam is never hidden by us unless the body is shown and posed.
//
// This file is the pure part: the gate that says whether the body is kept and shown (Gate), the body's readiness from the
// animate hook's write counter (Ready), the order of the mask writes (maskAct), and the throw guard (ThrowGuard: a body whose
// physics pushes Sam is taken away). The game's side, Windows only, is nativeApi(): the reason bit on the porter's mask with
// the checks before every write, and the reads the gate needs.
//
// The mechanism and its lessons are Stranded Together's (TrollTaylor/stranded-together@781ee2a, docs/real-partner-body.md
// sections 8, 33, 34, 43 and 54; native/mod/real_body.cpp SelfTick, room_outfit_rules.hpp, self_throw_rules.hpp), used as a
// reference: the reason-63 hide through the global part mask, the clothes rule, the cutscene hold, collision off and the
// throw guard's thresholds. The code is ours. Addresses checked in the RE atlas (game_offsets.md "Self view").
#include "../common/characters.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
namespace mod::selfview {
// ---- Game layout (build 13300582) ---------------------------------------------------------------------------------------
// DSPlayerEntity +0xA60: the mesh visibility controller (its update 0x26c16d0 is called with `lea rcx,[rdi+0xa60]` at
// 0x27313d4; its +0 is the entity). Controller +0x338: the Root hide reasons (SetPartVisible 0x26b4d80 writes them for part 0;
// IsRootVisible 0x26a0de0 reads only this word, so the inventory keeps Sam's gear shown). Controller +0x348: the mask of part 0,
// never written by SetPartVisible (part k >= 1 is +0x348 + 8k) and read by ApplyMeshControl 0x26d9120 as a second global
// condition (`cmp qword [rbx+0x348],0` at 0x26d91ef): any bit set hides every part of Sam's own model. Our bit is 63.
constexpr uint64_t MeshController=0xa60,RootMask=0x338,GlobalMask=0x348;
constexpr unsigned Reason=63;
constexpr uint64_t ReasonBit=uint64_t(1)<<Reason;
// The streaming control (DSPlayerEntity +0x54f8, update 0x27caae0): +0x70 its state (0 idle, 1 streaming, 2 apply, 3 waiting
// for the paint), +0x74 the body variant worn, +0x75 the one wanted. Busy: a state other than 0 or a wanted variant not worn.
constexpr uint64_t StreamingState=0x70,StreamingCurrent=0x74,StreamingWanted=0x75;
// Pinned code (the bytes checked before the first write): SetPartVisible, ApplyMeshControl's prologue and its global test,
// the controller update's call site, IsRootVisible (its second condition is a dword counter a scripted scene raises while it
// hides the entity; its address is taken from the pinned instruction at +0xa).
constexpr uint64_t SetPartVisible=0x26b4d80,ApplyMeshControl=0x26d9120,ApplyGlobalTest=0x26d91ef,ControllerUpdateSite=0x27313d4,
    IsRootVisible=0x26a0de0,IsRootVisibleCounter=0xa;

// ---- The game state (DSGameState current | requested; ui.h flagName) -----------------------------------------------------
constexpr uint64_t bit(unsigned n){return uint64_t(1)<<n;}
// The body goes (and is made again after the quiet time) in a load, the private room, the long scenes and a game over. In a scene of the
// world it is only hidden: another Sam plays there, and the character is back with the hold (made again, it took over ten seconds;
// charbody.h takes it away after character_hide_s). At a terminal the game sets its cutscene flag, too, but it is the porter himself who
// stands there and is drawn (live gs60: no hide reason on him), so he stays the character. Nothing changes in the pause menus. The game's own stopping-event test (0x2dd3760) is not used: it is also true for the weapon
// wheel, the cuff menu, a radio call and a terminal, where Sam stays on screen and the body simply stays on him.
constexpr uint64_t GsLoad=bit(22)|bit(29)|bit(12)|bit(41)|bit(26)|bit(30);   // Loading AreaChanging FastTravel WaitCloseLoadingScreen Setup DirectIntoPrivateRoom
constexpr uint64_t GsRoom=bit(3)|bit(39);                                    // PrivateRoom StayPrivateRoom
constexpr uint64_t GsCutscene=bit(52)|bit(53)|bit(9)|bit(23)|bit(25);        // EndingStaffRoll HeavyCutscene KnotSpace HeartmanRoom Onsen
constexpr uint64_t GsScene=bit(6)|bit(18)|bit(19)|bit(20);                    // Cutscene Movie InGameCutscene InGameActing
constexpr uint64_t GsTerminal=bit(0)|bit(1);                                  // TerminalOperation TerminalOperationSimple
bool inScene(uint64_t gs);                                                    // a scene, and not only the porter at a terminal
// The player's own cargo menu and nothing else: no terminal, scene, room or load, any of which can change his clothes and with them what the
// copies of his gear on others were made from (a crash, 2026-11-30).
bool onlyCargoMenu(uint64_t gs);
constexpr uint64_t GsCargoMenu=bit(4)|bit(8)|bit(50);                          // BaggageSelect Subspace StaySubspace
constexpr uint64_t GsOver=bit(13);                                           // GameOver
constexpr uint64_t GsPaused=bit(2)|bit(28);                                  // PauseMenu SystemPause: frozen
// A game event that was only the porter at a terminal or in their cargo menu, from its first tick to its last. The porter wears afterwards what
// they wore before, so their gear can be read and copied soon after it (gearCalmSettleMs) instead of after the long wait that a load or a scene needs.
class CalmEvent {
public:
    void step(bool event,bool known,uint64_t gs);
    bool calm() const {return calm_;}
private:
    bool on_=false,calm_=false;
};

// ---- Why the body is or is not shown ------------------------------------------------------------------------------------
enum class Why:uint8_t {Off,Sam,Refused,NoPorter,Event,Load,Room,Cutscene,Scene,Unknown,Clothes,GameHides,Hold,Waiting,Shown};
const char* whyText(Why);
// One tick's facts, read by the caller.
struct Facts {
    bool setting=true;                  // self_character
    uint8_t pick=characters::SamId;     // this player's own pick under the server's rule (characterrules::chooseOwn): Sam means no self view
    bool porter=false;                  // the porter entity is there and reads as one
    bool gsKnown=false;uint64_t gs=0;   // the game state words, current | requested
    bool frozen=false;                  // Photo Mode, the porter unreadable for now (and the pause menus, from gs): nothing changes
    bool clothesKnown=false,clothesBusy=false;   // the game is changing Sam's clothes (it waits for his paint, which needs him drawn)
    bool gameHides=false;               // the game hides Sam itself: a Root reason of its own, his entity's visible flag off, the scene counter
};
struct Decision {
    bool keep=false;                    // the body is kept (made if missing); false: it goes
    bool show=false;                    // the body may stand in for Sam now (the caller still waits for it to be ready)
    Why why=Why::Off;
};
// The gate. A blocking reason (a load, the room, a long cutscene, a game over, a scene, an unreadable game state, the clothes change, the
// game hiding Sam) shows Sam at once; the first four also take the body away (away()), the others only hide it; when it clears, the body waits HoldMs (ClothesHoldMs after the clothes change) before it may be
// shown again, so the game's own camera cuts (the flags drop for a frame between shots) never flash the body. Frozen ticks
// keep the last decision. A refusal (the throw guard) holds for this world, or for the session after a second one.
class Gate {
public:
    static constexpr uint64_t HoldMs=1000,ClothesHoldMs=500;
    Decision step(const Facts&,uint64_t now);
    const Decision& last() const {return last_;}
    // The body was taken away for a load, the room, a cutscene or a game over (the caller's quiet time before it is made again).
    static bool away(Why w){return w==Why::Load||w==Why::Room||w==Why::Cutscene||w==Why::Event;}
    // The throw guard tripped for this pick: refused until a new world (the second time: for the session).
    void refuse(uint8_t id);
    void newWorld(){worldRefused_=0;}
    bool refused(uint8_t id) const {return id&&(id==worldRefused_||id==sessionRefused_);}
    unsigned trips(uint8_t id) const {return id==tripId_?trips_:0;}
private:
    Decision last_;uint64_t clearAt_=0;bool blocked_=true;Why blockedBy_=Why::Off;
    uint8_t worldRefused_=0,sessionRefused_=0,tripId_=0;unsigned trips_=0;
};

// ---- The body's readiness: in the animate hook and posed lately ------------------------------------------------------------
// The body stands in for Sam only once it is registered in the hook and the hook has written a pose on it since it was
// registered, and only while writes keep coming (FreshMs): never its bind pose, never a pose that stopped.
class Ready {
public:
    static constexpr uint64_t FreshMs=250;
    void feed(bool registered,uint64_t writes,uint64_t now);
    bool ready(uint64_t now) const;
    // A frozen tick (the pause menu, Photo Mode): the game animates nothing, so the poses that stopped are not stale.
    void hold(uint64_t now){if(advanced_)advancedAt_=now;}
    void reset(){*this=Ready{};}
private:
    bool registered_=false;uint64_t base_=0,last_=0,advancedAt_=0;bool advanced_=false;
};

// ---- The order of the mask writes ------------------------------------------------------------------------------------------
// Sam is hidden only while the body stands in for him: the bit is set only when the gate shows and the body is visible and
// ready (after the body was made visible), and cleared before anything else whenever that stops (before the body is hidden).
// The game's own writes to the masks are plain read-modify-writes, so a set of ours can be lost (it is set again) and a clear
// can be lost (it is cleared again: the repair).
enum class MaskAct:uint8_t {None,Set,Clear};
MaskAct maskAct(bool show,bool bodyStandsIn,bool bitSet);

// ---- The camera inside the body --------------------------------------------------------------------------------------------
// The game fades its own Sam when the camera comes very close (against a wall, in a tight corner); the body has no such fade,
// so the player would look out through the inside of the character's head. While the camera (the one the HUD draws with) is
// nearer than CameraNearM to the porter's upright line (BodyLowM..BodyHighM over his feet, z up), the body is moved under the
// ground for those frames (still posed, so it is back at once) and our bit stays on: nobody is drawn there, as in the game. It
// counts as far again only past CameraFarM, so a camera at the edge does not make the body flicker.
constexpr double CameraNearM=0.5,CameraFarM=0.7,BodyLowM=0.3,BodyHighM=1.8;
double cameraGap(const std::array<double,3>& camera,const std::array<double,3>& feet);   // metres; NaN in, NaN out
bool cameraNear(bool wasNear,double gap);                                                // a NaN gap: not near

// ---- between the ticks --------------------------------------------------------------------------------------------------------
// The mod's tick runs about 20 times a second; the game draws many more frames, and Sam, his gear and the camera move in every one.
// So while the body stands in, every game frame between ticks also places it on the porter, publishes his pose, hides the pieces the
// game has shown again and takes the cargo cases along (Runtime::selfViewFrame). It decides nothing: the tick arms it, and a world
// that changed, a pause or a tick that stopped coming leaves the body to the next tick.
struct FrameFacts {
    bool armed=false;                     // the last tick left the body standing in for Sam, not frozen, the camera outside it
    bool paused=false;                    // Photo Mode now
    uint64_t porter=0,porterNow=0;        // the tick's porter and the one that reads now
    bool posed=false;                     // his transform reads now
    uint64_t tickAt=0,now=0;              // the last tick and this frame (ms)
};
constexpr uint64_t FrameFreshMs=500;
bool frameFollows(const FrameFacts&);

// ---- The throw guard ------------------------------------------------------------------------------------------------------
// Sam's world position sampled every tick while the body stands in for him, judged in windows of WindowMs:
//   shake  the path is ShakeSpeed m/s or faster and the steps jerk ShakeJerks times or more (a step that differs from the one
//          before by more than JerkRatio of it and JerkFloorM, whose velocity also differs by more than JerkRatio and
//          JerkFloorMps; only between evenly timed samples, frame times within UnevenRatio of the two before);
//   drag   the path across the ground is DragSpeed m/s or faster;
//   lift   he rose LiftM or more within the window and is still LiftKeepM above its start at its end.
// A window with an excluded sample (riding, his capsule out of the world on a ladder or zipline, a frozen or blocked tick),
// a teleport step (over TeleportM), too few samples or too short a time is not judged and ends a run of bad windows.
// TripWindows bad windows in a row trip the guard. The thresholds are Stranded Together's (self_throw_rules.hpp), from their
// runs of bodies that threw Sam (cliff_fbk, security_v02) and bodies that did not.
class ThrowGuard {
public:
    static constexpr double WindowMs=1000,ShakeSpeed=6.0,JerkFloorM=0.25,JerkRatio=0.75,JerkFloorMps=7.5,UnevenRatio=2.5,
        DragSpeed=11.0,LiftM=2.5,LiftKeepM=2.0,TeleportM=3.0,MinGapMs=1.5,MinSecs=0.5;
    static constexpr unsigned ShakeJerks=3,MinSamples=10,TripWindows=2;
    enum class Verdict:uint8_t {None,Calm,Shake,Drag,Lift,NotJudged};
    // One sample (ms on any steady clock). True when this sample closed a window (verdict() says how it was judged).
    bool sample(double ms,const std::array<double,3>& at,bool excluded);
    Verdict verdict() const {return verdict_;}
    unsigned badRun() const {return bad_;}
    bool tripped() const {return bad_>=TripWindows;}
    // Forget everything (a new body, a trip handled, the guard not watching).
    void clear(){*this=ThrowGuard{};}
    struct Window {unsigned n=0,jerks=0;double secs=0,path=0,ground=0,rise=0,end=0;bool excluded=false;};
    const Window& window() const {return judged_;}
private:
    void close(double ms);
    bool havePrev_=false,haveStep_=false;std::array<double,3> prev_{},step_{},vel_{},first_{};double prevMs_=0,dt1_=0,dt2_=0,startMs_=0;
    Window w_,judged_;Verdict verdict_=Verdict::None;unsigned bad_=0;bool open_=false;double zMax_=0;
};
const char* verdictText(ThrowGuard::Verdict);

// ---- The game's side (Windows) ----------------------------------------------------------------------------------------------
struct MaskRead {bool ok=false;uint64_t root=0,global=0;};
struct Api {
    std::function<MaskRead(uint64_t porter)> read;          // the porter's two masks (ok: the porter and its controller check out)
    std::function<bool(uint64_t porter,bool on)> reason;    // our bit set or cleared with an interlocked write; false: nothing written
    std::function<int(uint64_t porter)> clothes;            // 1 the game is changing his clothes, 0 not, -1 unreadable
    std::function<int()> sceneHide;                         // IsRootVisible's scene counter, -1 unreadable
};
// Windows only: checks the pinned code (throws std::runtime_error naming what differs). Every write first checks that the
// porter's vtable is DSPlayerEntity's, its controller points back at it and the word is committed read-write memory.
Api nativeApi(discovery::Sampler&);
}
