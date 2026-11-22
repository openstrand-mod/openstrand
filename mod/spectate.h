#pragma once
// Watching another player's delivery (opt-in config `spectate`).
//
// The game shows the top camera of the local Player's camera stack (game_offsets.md, "Spectating another player").
// The camera-stack route (StackApi, PushedCamera): when a watch starts the mod makes one plain camera entity of the
// game's own kind (a CameraEntity from the resource of a camera already on the stack that has no third-person
// component, through the same signature-checked creator the shown bodies use), pushes it on top of the stack with the
// game's ActivateCamera (0x23c3070), writes its transform behind the watched body every tick and frame, and pops
// exactly that camera with DeactivateCamera (0x23c4b30) on every stop, re-reading the stack first.
// Fallback (no stack route available, or the push refused): the old free-follow write on the local porter's own
// CameraEntity (vtable 0x3d198e8, direct child of DSPlayerEntity), which the porter's third-person component overrides
// live (2026-11-22); the override detection then stops it cleanly.
// Local keyboard/mouse input is held back on both routes so the porter stays frozen in place.
//
// Safety invariants:
//   - Only the camera the mod pushed is ever popped, at most once, and only while the stack still holds it and it is
//     still the mod's entity (class, resource reference, mode byte 0); a camera of the game is never popped.
//   - Every stop path (Esc, range, body removed, private room, local gate, world change, game camera on top, camera
//     driven by the game, write failure, shutdown) goes through release(), which pops.
//   - Never starts unless local gameplay is allowed, the target is not self, and the target is visible with a live
//     shown body and finite pose.
//   - Never leaves the camera on a removed, hidden, changed or absent body: stops and restores the saved camera
//     transform (and releases input) before removal and whenever the target disappears.
//   - Never writes to a CameraEntity whose vtable or parent back-link changed, or after a world reload (porter changed).
//   - Esc (or stop()) immediately restores the original camera transform saved when spectating began and gives input
//     back to the game.
//   - No new wire kinds.
#include "discovery.h"
#include "double.h"
#include "puppet.h"
#include "pad.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::spectate {
constexpr uint64_t CameraVtable=0x3d198e8;          // CameraEntity vtable (game_offsets.md, "The resident Sam double")
constexpr uint64_t SetWorldTransformRva=0x2361ea0;  // Entity_ExportedSetWorldTransform (puppet.cpp)
constexpr unsigned MaxChildren=64;
constexpr double FollowDistance=4.5;                // metres behind the watched player's focus point
constexpr double MinDistance=2.0,MaxDistance=12.0;
constexpr double LookHeight=1.45;                   // metres above feet (upper torso / pack)
constexpr double DefaultPitch=0.25;                 // radians (~14 deg downward)
constexpr double MinPitch=-0.35,MaxPitch=1.15;      // never flip overhead or underground
constexpr double MouseSensitivity=0.004;            // radians per raw mouse count
constexpr double MaxCoord=1e7;                      // sanity bound on world coordinates (metres)
constexpr uint64_t MaxRelayId=999999999999999ull;   // 15 digits (config.h / mod/README.md)
// The game's own third-person camera component writes CameraEntity's transform during its update (game_offsets.md,
// "Spectating another player"). If the camera read on a tick is not what the mod last wrote, the game moved it in
// between; after this many consecutive ticks (half a second) the free camera is not holding, so spectating stops
// rather than leave the porter frozen behind an unchanged view.
constexpr double OverrideTolerance=0.05;            // metres
constexpr unsigned OverrideTicks=10;

// Locate the unique CameraEntity direct child of `porter`, verifying the parent back-link (+0x70 == porter).
// Bounded walk; returns 0 if absent, ambiguous, unreadable or disowned.
uint64_t findCamera(const discovery::Sampler&,uint64_t porter,uint64_t cameraVtable);
// Re-verify that `camera` still has `cameraVtable` and parent back-link == `porter`.
bool verifyCamera(const discovery::Sampler&,uint64_t porter,uint64_t camera,uint64_t cameraVtable);

// Compute a right-handed Z-up camera WorldTransform (rows: right, forward, up) positioned `distance` metres behind
// and above `targetPos + (0, 0, lookHeight)`, facing the focus point. Returns nullopt on non-finite or out-of-range
// inputs.
std::optional<puppet::Transform> followCamera(const std::array<double,3>& targetPos,double targetYaw,
                                              double orbitYaw=0,double orbitPitch=DefaultPitch,
                                              double distance=FollowDistance,double lookHeight=LookHeight);

// Stamped test command parser for `puppet.spectate`:
//   "spectate <relay_id> <stamp>"  -> Watch (id 1..999999999999999)
//   "spectate stop <stamp>" | "spectate 0 <stamp>" | "stop <stamp>" | "esc <stamp>" -> Stop
//   "orbit <dx> <dy> <stamp>"      -> Orbit (dx, dy in -2000..2000)
struct Command {
    enum class Kind:uint8_t { None, Watch, Stop, Orbit };
    Kind kind=Kind::None;
    uint64_t id=0;
    int32_t dx=0,dy=0;
};
Command parseCommand(const std::string& text,const std::string& stamp);

struct InputSample {bool escape=false;int32_t mouseDx=0,mouseDy=0;};
struct InputGate {
    std::function<bool()> take;             // hold back keyboard/mouse input from the game; false: refused
    std::function<void()> give;             // release keyboard/mouse input back to the game
    std::function<InputSample()> poll;      // drain Esc and accumulated relative mouse counts
};
struct HudCaption {
    std::function<bool(const std::u16string& title,const std::u16string& text)> show;
    std::function<void()> hide;
};
struct CameraApi {
    std::function<uint64_t(uint64_t porter)> find;
    std::function<bool(uint64_t porter,uint64_t camera)> alive;
    std::function<Pose(uint64_t camera)> read;
    std::function<bool(uint64_t porter,uint64_t camera,const puppet::Transform&)> write;
    // Optional per-frame body pose reader (used by frame() between 20 Hz ticks).
    std::function<Pose(uint64_t body)> bodyPose;
};

// ---- The camera-stack route (game_offsets.md, "Pushing a camera for the watched player") --------------------------
constexpr uint64_t PlayerManagerSlot=0x7bc7568;     // manager: i32 count at +0x38, players at +0x40 (signals.h)
constexpr uint64_t StackCount=0xe8,StackEntries=0xf0,StackEntrySize=0x18,WeakBase=0x20;   // Player camera stack
constexpr unsigned MaxStack=32;
constexpr uint64_t CameraResourceVtable=0x3d19670;  // CameraEntityResource (slot 0: type getter 0x2429c60)
constexpr uint64_t ThirdPersonType=0x4e99d50;       // ThirdPersonPlayerCameraComponent type record: u16 id, u16 range
// The porter's camera carries the DS subclass (live gn68: run-time id 6445, the base class 6592, both range 0), so a
// check against the base record alone never matches it: both records are checked.
constexpr uint64_t DSThirdPersonType=0x4bb25e0;     // DSThirdPersonPlayerCameraComponent type record
constexpr uint64_t ComponentIdCount=0xa0,ComponentIds=0xa8;   // entity component type table (lookup 0x22b2a60)
// The camera resource the game keeps in its system assets: GameLibSystemAssets (vtable 0x3f50638), looked up by type
// (0x1a980e0) at PlayerGame setup and kept in *(image + 0x7c309a8); +0xc8 is a CameraEntityResource from which the game
// itself makes an unparented camera (0x3643114, 0x3644320: 0x242c990, 0x234f3e0, world add, no parent).
constexpr uint64_t SystemAssetsSlot=0x7c309a8,SystemAssetsVtable=0x3f50638,SystemAssetsCamera=0xc8;
// A resource's component resources (i32 count +0x90, pointers +0x98; the creator's post-step 0x234f3e0 builds the
// entity's components from them). The third-person ones (base 0x3f2d478, DS 0x3d5e460) must not be among them.
constexpr uint64_t ResourceComponentCount=0x90,ResourceComponents=0x98;
constexpr uint64_t ThirdPersonResourceVtable=0x3f2d478,DSThirdPersonResourceVtable=0x3d5e460;
// Live gn105: that resource is a FlyoverCameraEntityResource (vtable 0x3ee94f8, getter 0x34f6dc0) with no component
// resources; it makes a FlyoverCameraEntity (vtable 0x3ee95b8, getter 0x34f6da0), a CameraEntity subclass whose own
// update (+0x110, 0x34fb8d0) writes only its view offset (+0x510, identity from the constructor 0x34f4ca0), never its
// world transform, and which the game itself pushes unparented on the player's stack (0x2f11dd5). Accepted only with no
// component resources.
constexpr uint64_t FlyoverResourceVtable=0x3ee94f8,FlyoverCameraVtable=0x3ee95b8;
constexpr uint64_t CameraModeOffset=0x39c;          // 2 for the game's own player cameras (0x242c990), 0 for the mod's
constexpr uint64_t ActivateCameraRva=0x23c3070,DeactivateCameraRva=0x23c4b30;

// The local Player for `porter`: the player in the manager's list (`managerSlot` is image + PlayerManagerSlot) with
// u32 +0x88 == 0, local human bytes (+0x78 != 0, +0x79 == 0) and +0x70 == porter. 0: none.
uint64_t findPlayer(const discovery::Sampler&,uint64_t managerSlot,uint64_t porter);
// Whether `player` is still one of the manager's local human players (any porter).
bool playerLive(const discovery::Sampler&,uint64_t managerSlot,uint64_t player);
// The player's camera stack, bottom to top, as camera entity addresses (an emptied weak entry reads 0). nullopt when
// unreadable or implausible (more than MaxStack).
std::optional<std::vector<uint64_t>> readStack(const discovery::Sampler&,uint64_t player);
// The game's component lookup (0x22b2a60): does `entity`'s type table hold an id in the record's [id, id + range]?
// nullopt when unreadable or the record's id is not assigned yet (0xffff).
std::optional<bool> hasComponent(const discovery::Sampler&,uint64_t entity,uint64_t typeRecord);
// Any of the records: true when one matches, nullopt when none matches and one was unreadable.
std::optional<bool> hasAnyComponent(const discovery::Sampler&,uint64_t entity,const std::vector<uint64_t>& typeRecords);
// A camera resource a camera may be made from: exactly `resourceVtable`, a readable component-resource list of at most 64
// entries, none of them of a `forbidden` vtable (the third-person component resources).
// maxComponents: 64 for a CameraEntityResource, 0 for the flyover one.
bool plainResource(const discovery::Sampler&,uint64_t resource,uint64_t resourceVtable,const std::vector<uint64_t>& forbidden,int32_t maxComponents=64);
// Cameras on the stack whose resource may be copied, top first: exact CameraEntity class, below the top (never the
// camera shown), no parent entity (+0x70 == 0: never the porter's camera, a child of DSPlayerEntity) and known to lack
// the third-person component. Empty: the route refuses before any game call ("no plain camera to copy").
std::vector<uint64_t> plainCameras(const discovery::Sampler&,const std::vector<uint64_t>& stack,uint64_t cameraVtable,const std::vector<uint64_t>& thirdPersonTypes);

struct StackApi {
    std::function<uint64_t(uint64_t porter)> player;                                    // local Player, 0 none
    std::function<bool(uint64_t player)> live;                                          // still a local player
    std::function<std::optional<std::vector<uint64_t>>(uint64_t player)> stack;          // bottom..top
    std::function<uint64_t(uint64_t player,const puppet::Transform&)> make;             // a plain camera in the world, 0 refused
    std::function<bool(uint64_t camera)> ours;           // still the entity the mod made (class, resource ref, mode 0)
    std::function<void(uint64_t player,uint64_t camera)> push;   // ActivateCamera(player, camera, 0 s, 0, top)
    std::function<void(uint64_t player,uint64_t camera)> pop;    // DeactivateCamera(player, camera, 0 s, 0)
    std::function<bool(uint64_t camera,const puppet::Transform&)> write;
    std::function<Pose(uint64_t camera)> read;
    std::function<void(uint64_t camera)> remove;          // the game's queued entity removal
    bool available() const {return player&&live&&stack&&make&&ours&&push&&pop&&write&&read&&remove;}
};

// The one camera the mod pushes. Game-free bookkeeping: pushed only when none is held and accepted only when it is the
// top afterwards; popped exactly once, after re-reading the stack, only when the player is live, the stack holds it and
// it is still the mod's entity; never any other camera.
class PushedCamera {
public:
    enum class Where:uint8_t {None,Top,Covered,Gone};
    PushedCamera(StackApi api,std::function<void(const std::string&)> log):api_(std::move(api)),log_(std::move(log)){}
    bool available() const {return api_.available();}
    // Make and push a camera at `at`. False with `why` set when refused; then nothing of the mod's stays on the stack.
    bool push(uint64_t porter,const puppet::Transform& at,std::string& why);
    Where where();                                   // re-reads the stack (also records depth and top)
    bool write(const puppet::Transform&);
    Pose read() const;
    bool pop(const char* reason);                    // true when DeactivateCamera was called
    bool held() const {return camera_!=0;}
    uint64_t camera() const {return camera_;}
    uint64_t player() const {return player_;}
    unsigned depth() const {return depth_;}
    uint64_t top() const {return top_;}
    uint64_t pushes() const {return pushes_;}
    uint64_t pops() const {return pops_;}
    uint64_t popSkipped() const {return popSkipped_;}
private:
    StackApi api_;std::function<void(const std::string&)> log_;
    uint64_t player_=0,camera_=0,top_=0,pushes_=0,pops_=0,popSkipped_=0;unsigned depth_=0;
};

// The pad script's input (mod_pad: the proxy feeds it to the game as raw input, past the WH_GETMESSAGE hold-back) is
// held back from the game the same way while a watch runs; the mod still reads it (rawKeyDown). A key or mouse button
// down when the watch ends stays away from the game until released (live gn111: the rest of a scripted Esc tap reached
// the game after the Esc stop and opened its pause menu, which then refused the next watch). Not thread-safe: the
// caller holds the pad lock.
class ScriptedHold {
public:
    void filter(bool spectating,pad::Gamepad& pad,pad::Keys& keys);
    uint8_t latched() const {return latchedCount_;}
private:
    std::array<uint8_t,pad::MaxKeys> latched_{};uint8_t latchedCount_=0,latchedMouse_=0;
};

struct Target {
    uint64_t id=0;
    uint64_t body=0;
    bool visible=false;
    bool bodyAlive=false;
    std::string name;
    puppet::Transform pose{};
    double yaw=0;
};
struct LocalContext {
    bool allowed=false;                     // in gameplay, no event/cutscene/menu/death/caught/chat
    uint64_t porter=0;                      // local porter DSPlayerEntity
    bool porterValid=false;
    bool escPressed=false;                  // Esc from pad script or raw key
};

class Controller {
public:
    Controller(CameraApi camera,InputGate input,HudCaption hud,uint64_t selfId,std::function<void(const std::string&)> log,StackApi stack={});
    ~Controller();
    Controller(const Controller&)=delete;
    Controller& operator=(const Controller&)=delete;

    // Request to watch `relayId` (for group_roster's watch action or `spectate <id>` command).
    // Returns false for id 0 or selfId.
    bool watch(uint64_t relayId,std::string name={});
    // Add mouse orbit deltas (also accepted from test command `orbit <dx> <dy>`).
    void orbit(int32_t dx,int32_t dy);
    // Stop spectating immediately, restoring camera (when safe) and releasing input.
    void stop(const char* reason="stopped");
    // Called BEFORE otherBodies->drive removes bodies: if the watched player's key is no longer wanted with a visible
    // goal, release the camera and input BEFORE the body entity is removed.
    void beforeRemove(const std::vector<uint64_t>& liveKeys);
    // Game-thread 20 Hz tick.
    void tick(const LocalContext& local,const std::vector<Target>& targets);
    // Game-thread per-frame camera update (safe no-op when inactive).
    bool frame();

    bool active() const {return active_;}
    bool inputHeld() const {return inputHeld_;}
    uint64_t target() const {return targetId_;}
    uint64_t targetBody() const {return targetBody_;}
    uint64_t cameraEntity() const {return camera_;}
    const std::string& targetName() const {return targetName_;}
    const std::string& lastReason() const {return lastReason_;}
    uint64_t writes() const {return writes_;}
    uint64_t starts() const {return starts_;}
    uint64_t stops() const {return stops_;}
    uint64_t refusals() const {return refusals_;}
    uint64_t retargets() const {return retargets_;}   // the watched player's body remade and followed
    // True once spectating stopped because the game kept driving its camera (the roster falls back to a map marker).
    bool cameraOverridden() const {return cameraOverridden_;}
    std::optional<puppet::Transform> lastWritten() const {return lastWritten_;}
    std::vector<std::u16string> takeNotices();
    // The camera-stack route: "stack" while a pushed camera shows the watch, "free" on the fallback, "" idle.
    const char* route() const {return !active_?"":stackRoute_?"stack":"free";}
    const PushedCamera& pushed() const {return pushed_;}
    const std::string& pushRefusal() const {return pushRefusal_;}

private:
    bool enterTarget(const LocalContext& local,const Target& t,bool switching);
    void release(const char* reason,bool restoreCamera,const std::u16string& notice={});
    bool applyPose(const std::array<double,3>& pos,double yaw);
    bool writeCamera(const puppet::Transform&);
    bool cameraAlive();
    void showCaption();

    CameraApi cameraApi_;
    PushedCamera pushed_;
    bool stackRoute_=false;
    std::string pushRefusal_;
    InputGate input_;
    HudCaption hud_;
    uint64_t selfId_=0;
    std::function<void(const std::string&)> log_;

    bool active_=false,inputHeld_=false,hudShown_=false;
    uint64_t porter_=0,camera_=0;
    uint64_t targetId_=0,targetBody_=0;
    std::string targetName_,lastReason_;
    puppet::Transform savedCamera_{};
    std::array<double,3> lastTargetPos_{};
    double lastTargetYaw_=0;
    double orbitYaw_=0,orbitPitch_=DefaultPitch,distance_=FollowDistance;
    std::optional<puppet::Transform> lastWritten_;
    std::optional<uint64_t> pendingId_;
    std::string pendingName_;
    std::vector<std::u16string> notices_;
    uint64_t writes_=0,starts_=0,stops_=0,refusals_=0,retargets_=0;
    unsigned overrides_=0;
    bool cameraOverridden_=false;
};

// Native Windows camera API (signature-checks Entity_ExportedSetWorldTransform once per image).
CameraApi nativeApi(discovery::Sampler&);
// Native camera-stack API: signature-checks ActivateCamera/DeactivateCamera and the stack layout once per image, and
// makes, writes and removes its camera through the puppet creator (puppet::nativeApi). `gameThread` says whether the
// caller is on the game thread: the entity removal is queued only there (a shutdown elsewhere pops but leaves the
// entity for the game). Throws when the pinned image differs.
StackApi nativeStackApi(discovery::Sampler&,std::function<bool()> gameThread);
// Native Windows keyboard/mouse hold-back hook (WH_GETMESSAGE; key-up/button-up always pass through).
InputGate nativeInput();
}
