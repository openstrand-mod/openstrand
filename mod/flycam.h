#pragma once
// The Strandbox editor's free camera, research probe (design: docs/design/strandbox-dream.md SB-TEST-011, SB-PLACE-004;
// evidence: game_offsets.md "A free camera for the editor"). Lab only (puppet_probe): the command file `puppet.flycam`.
//
// A camera of the mod's own is pushed on the local player's camera stack exactly as the watch does it (spectate.h
// StackApi, PushedCamera: the game's FlyoverCameraEntity, which nothing but the mod moves) and flown with no body: its
// pose is a place, a heading (yaw, from north toward east) and a pitch (down positive), written every frame. Sam stays
// where he stood; keyboard and mouse are held back from the game while the camera flies (spectate's input gate).
//
// Streaming: every frame the game streams the world around a focus point, Sam's place, unless the GameModule's observer
// override is set (GameModule_sExportedSetObserverPositionOverride 0x2642ba0, Clear 0x2642a70: +0x481 on, +0x488 the
// place; the per-frame focus 0x263bad0 takes the override over Sam). The probe sets it to the camera's place while asked
// (`observer on`) so the world loads where the camera is. The override is written into a save (0x2640e40 unless
// +0x482): while it is on the probe sets +0x482 so no save records it, and puts both back when the camera stops.
//
// Aim: a ray from the camera along its view (the physics query groundz.h uses, any direction) and its nearest hit: the
// place a Strandbox item would be put.
#include "discovery.h"
#include "puppet.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::flycam {
using Vec3=std::array<double,3>;
// ---- Flight (game-free) ----------------------------------------------------------------------------------------------
constexpr double MinPitch=-1.45,MaxPitch=1.45;      // never straight up or down (the basis would turn over)
constexpr double Speed=12,FastSpeed=60,SlowSpeed=3; // metres a second
constexpr double MaxStep=0.25;                      // seconds of movement at most in one step (a long frame does not jump)
constexpr double MouseRadians=0.0025;               // per raw mouse count
constexpr double MaxCoord=200000;                   // the world's extent the probe accepts (metres)
constexpr double MaxRange=1000;                     // the longest aim ray
struct View {Vec3 at{};double yaw=0,pitch=0;};
// How it sees: degrees across; sharp from nearSharp to farSharp metres, softer up to nearFuzzy and farFuzzy, there as soft as softNear and softFar say (0: not at all).
struct Lens {float across=70,nearFuzzy=0,nearSharp=0,farSharp=0,farFuzzy=0,softNear=0,softFar=0;};
// Movement asked for one step: each axis -1..1 (forward along the view's heading, right, up along the world's Z).
struct Input {double forward=0,right=0,up=0;int32_t mouseDx=0,mouseDy=0;bool fast=false,slow=false;};
// The view after `dt` seconds of `in`. Movement is flat (forward/right in the ground plane, up along Z), so pitching the
// view down never drives the camera into the ground. Nothing moves for a non-finite or non-positive dt.
View step(const View&,const Input&,double dt);
// Unit vector the view looks along (east, north, up).
Vec3 forward(const View&);
// The camera transform of a view: rows right, forward, up (the convention of spectate::followCamera). nullopt when
// the view is not finite or out of the world.
std::optional<puppet::Transform> transform(const View&);
// The view a transform shows (its forward row); nullopt for a non-finite or degenerate one.
std::optional<View> viewOf(const puppet::Transform&);
// From above over all these places, `yaw` up: as high as they need with some room, never so high that the aim's ray ends in the air.
constexpr double OverMin=70,OverMax=480;
View over(const std::vector<Vec3>& places,double yaw,double fovDegrees,double aspect);
// One place seen from `yaw`, near enough to work on; `size`: its radius in metres.
View facing(const Vec3& place,double yaw,double size);
// From one view to another in `u` 0..1, the short way round, slow at both ends.
View between(const View& from,const View& to,double u);
constexpr uint64_t GlideMs=650;
// ---- Aim (game-free) -------------------------------------------------------------------------------------------------
using Cast=std::function<std::optional<std::vector<Vec3>>(const Vec3& from,const Vec3& to)>;
struct Aim {bool found=false;Vec3 at{};double distance=0;size_t hits=0;std::string why;};
// The hit nearest `from` among `hits` that lies on the segment (within 0.5 m of it); nullopt for none.
std::optional<Vec3> nearest(const std::vector<Vec3>& hits,const Vec3& from,const Vec3& to);
// Cast from the view along its forward vector for `range` metres (clamped to 1..MaxRange) and take the nearest hit.
Aim aim(const Cast&,const View&,double range);
// ---- The lab command file `puppet.flycam` ----------------------------------------------------------------------------
//   on                     push the camera at the current view (Sam's own camera)
//   off                    pop it, clear the observer override, give input back
//   goto X Y Z [YAW PITCH] put the camera there (degrees)
//   move DX DY DZ          move it by world metres
//   look YAW PITCH         set the heading and pitch (degrees)
//   observer on|off        stream the world around the camera, or around Sam again
//   aim [RANGE]            log where the view's ray first hits (default 300 m)
//   status                 log one status line now
//   behind [YAW]           put the game's own camera behind Sam (not in flight), or have it look that way (degrees), and say where it looks after that
//   lens FOV [NF NS FS FF MN MF]   how it sees: degrees across, and what is sharp (Lens)
// Every line ends with the run's stamp.
struct Command {
    enum class Kind:uint8_t {None,On,Off,Goto,Move,Look,Observer,Aim,Status,Outline,Make,Lens,Behind};
    Kind kind=Kind::None;
    Vec3 v{};double yaw=0,pitch=0;bool hasLook=false,flag=false;double range=300;Lens lens;std::string item;   // Make: a whole job or scene of the catalogue, there, turned the way the view looks
};
Command parse(const std::string& line,const std::string& stamp);
// ---- The observer override (native) ----------------------------------------------------------------------------------
constexpr uint64_t CameraFov=0x3c4;   // CameraEntity::FOV, a float: degrees across
constexpr uint64_t CameraNearFuzzy=0x3f0;   // NearFuzzy, NearSharp, FarFuzzy, FarSharp, MaxFuzzyNear, MaxFuzzyFar, floats one after another
constexpr uint64_t SetObserverRva=0x2642ba0,ClearObserverRva=0x2642a70;
constexpr uint64_t ObserverOn=0x481,ObserverNoSave=0x482,ObserverAt=0x488;
struct ObserverApi {
    std::function<bool(const Vec3&)> set;          // the game's Set export with this place
    std::function<void()> clear;                   // the game's Clear export
    std::function<std::optional<uint8_t>()> noSave;            // GameModule +0x482 as it is
    std::function<bool(uint8_t)> setNoSave;                    // write GameModule +0x482
    std::function<std::optional<std::pair<bool,Vec3>>()> read; // +0x481 and +0x488 as they are
    bool available() const {return set&&clear&&noSave&&setNoSave&&read;}
};
// The game's own camera behind Sam: player +0x70 (his entity) +0x330 (-0x20) +0x54d0 (-0x20) is its DSCameraMode (0x283eac0), whose +0xc10 is its pitch (up) and +0xc14 its heading (from north toward WEST),
// radians, what the right stick changes (0x281b110 reads both, adds and writes them back). DSCameraInterface SetCameraRotationHeading (0x26e60d0) and MsgResetPlayerCamera (0x3f2b628) turn nothing in ordinary play (live pp4, pp5).
constexpr uint64_t PlayerEntityAt=0x70,EntityCameraAt=0x330,CameraModeAt=0x54d0,CameraModeVtable=0x3d6f398,CameraModePitch=0xc10;
#ifdef _WIN32
ObserverApi nativeObserver(discovery::Sampler&);   // throws when the pinned code differs
std::function<bool(uint64_t player,float yaw,float pitch)> nativeTurn(discovery::Sampler&);   // yaw from north toward east, pitch down; false: that camera is not there
#endif
}
