#pragma once
// Watching another player's delivery (opt-in config `spectate`).
//
// Static retargeting of the third-person camera's orbit target onto a borrowed DSPlayerAKukanEntity body is not
// established for build 13300582 (game_offsets.md, "Spectating another player"): instead, this controller drives the
// local porter's own CameraEntity (vtable 0x3d198e8, direct child of DSPlayerEntity) as a free-follow camera behind
// and above the watched player's shown body, updated on every tick and frame through the signature-checked
// Entity_ExportedSetWorldTransform (0x2361ea0), while holding back local keyboard/mouse input so the porter stays
// frozen in place.
//
// Safety invariants:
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
    Controller(CameraApi camera,InputGate input,HudCaption hud,uint64_t selfId,std::function<void(const std::string&)> log);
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
    // True once spectating stopped because the game kept driving its camera (the roster falls back to a map marker).
    bool cameraOverridden() const {return cameraOverridden_;}
    std::optional<puppet::Transform> lastWritten() const {return lastWritten_;}
    std::vector<std::u16string> takeNotices();

private:
    bool enterTarget(const LocalContext& local,const Target& t,bool switching);
    void release(const char* reason,bool restoreCamera,const std::u16string& notice={});
    bool applyPose(const std::array<double,3>& pos,double yaw);
    void showCaption();

    CameraApi cameraApi_;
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
    uint64_t writes_=0,starts_=0,stops_=0,refusals_=0;
    unsigned overrides_=0;
    bool cameraOverridden_=false;
};

// Native Windows camera API (signature-checks Entity_ExportedSetWorldTransform once per image).
CameraApi nativeApi(discovery::Sampler&);
// Native Windows keyboard/mouse hold-back hook (WH_GETMESSAGE; key-up/button-up always pass through).
InputGate nativeInput();
}
