#pragma once
// The camera of a porter who rides along (config key `ride_camera`; game_offsets.md, "The camera of a passenger"). The game
// has no "Sam rides" camera: its ride action asks the player's DSCameraMode for the ride camera of the vehicle he drives,
// every frame, and feeds it the vehicle's position. A porter who rides along as another player's passenger (passenger.h) is
// held at the seat by the mover and is mounted on nothing, so his camera stays the on-foot one (4 m behind him, focused on a
// Sam the mod moves every tick) and sits inside or just behind the vehicle's walls. The feed makes the ride action's four
// writes for him, with the vehicle he rides:
//   DSCameraMode +0x598  the Around module's request: the ride camera parameter 0x2B truck, 0x2C motorbike, 0x2D car (0x2E,
//                        0x2F, 0x30 when the vehicle's wheels are on road materials),
//   DSCameraMode +0x5bc  its flags, 0xF,
//   DSCameraMode +0x630  the "Manual" base: the vehicle's camera point (its +0xa60, in its own frame) in the world, moved by
//                        the distance the vehicle moved this tick, and the in-vehicle bit of +0x147b,
//   DSCameraMode +0x730  the vehicle's yaw quaternion (the follow reference), and its flag bits in +0x147f.
// The mode is found through the porter's controller (+0x5460, then +0x54d0 of it, 0x20 below the mode). Look input stays the
// on-foot one, so the mouse and the right stick turn the camera as before.
//
// The game's camera also casts against the world with a filter that ignores the entity tree the player is mounted on (the
// vehicle he drives), else only the player: a passenger's camera stopped at the vehicle's walls. Two detours add the ridden
// vehicle for his camera only: FilterIgnorePlayer 0x382fd30 (for callers inside the camera's code) and the camera's own
// filter build 0x2698a50 (the vehicle as his parent). Both are inert unless the feed is current (it ran in the last 250 ms).
//
// The design, the four writes, the parameters and the filter detours are from Stranded Together (TrollTaylor/stranded-together
// @937adbe, native/mod/ride_camera.cpp and docs/real-partner-body.md section 24.15); every site was checked in the RE atlas
// and in the executable. Everything here is game-free except nativeApi (Windows).
#include "codepins.h"
#include "discovery.h"
#include "puppet.h"
#include <array>
#include <atomic>
#include <optional>
#include <memory>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::ridecam {
// ---- Game layout (build 13300582) -----------------------------------------------------------------------------------
constexpr uint64_t ModeVtable=0x3d6f398,ModeWeakVtable=0x3d6f450,AroundVtable=0x3d6f610;   // DSCameraMode, its weak base at +0x20, the Around module
constexpr uint64_t ModeVtable0=0x269af60,ModeWeakVtable0=0x26833b0,AroundSelect=0x26db7f0;  // the slots the checks read
constexpr unsigned AroundSelectSlot=6;
constexpr uint64_t FilterIgnorePlayer=0x382fd30,IgnoreEntityTree=0x2380b80,CameraFilterBuild=0x2698a50,IgnoreParent=0x2380b00,OnRoad=0x2f6b370;   // named for the record: not called
constexpr uint64_t CameraCodeLo=0x2660000,CameraCodeHi=0x2700000;   // the camera's code: only its calls get the vehicle ignored
constexpr uint64_t PorterController=0x5460,ControllerMode=0x54d0,ModeWeakBias=0x20;   // player entity +0x5460 -> controller; its +0x54d0 -> mode+0x20
constexpr uint64_t ModePlayer=0x278,ModeController=0x280,ModeRequest=0x598,ModeFlags=0x5bc,ModeManual=0x630,ModeYaw=0x730,ModeInVehicle=0x147b,ModeYawFlags=0x147f;
constexpr uint8_t InVehicleBit=0x80,YawFlagBits=0x60;
constexpr uint32_t RequestFlags=0xf;
constexpr uint64_t VehicleCameraPoint=0xa60,VehicleWheels=0x330,VehicleWheelCount=0x4c0;   // the vehicle: camera point (3 floats), wheel records for the road check
constexpr uint16_t ParamTruck=0x2b,ParamBike=0x2c,ParamCar=0x2d,ParamTruckRoad=0x2e,ParamBikeRoad=0x2f,ParamCarRoad=0x30;   // the ride camera parameters
constexpr uint64_t IgnoreParentThunk=0x234a690,CollFilterCall=0x26c8fc1,BuildParentCall=0x2698aeb;   // the call to FilterIgnorePlayer in the camera cast; the call to the parent-ignore thunk (a jmp to IgnoreParent) in the filter build   // see game_offsets.md
// The Xbox app's build (docs/design/xbox.md) inlines FilterIgnorePlayer into the camera's four filter setups (the call sites
// below, as image.h BuildOnly places) and the entity-ignore of the filter build into two calls (the filter's append, then the
// sort): the camera's collision is made the vehicle-aware at those sites instead of at the two functions.
//   IgnoreWorld     the body the entity-tree thunk (IgnoreEntityTree) jumps to: (world manager, entity, filter, 0); the inline sites call it
//   FilterAppend    append an entity pointer to the filter's ignore list (+0x18 count, +0x20 items); FilterSort orders the list:
//                   the pinned build's FilterSort(filter), the Xbox build's (begin, end)
//   CastFilters     the filters' offsets in the DSCameraMode: +0x1578 (the attach and the first cast), +0x16c8, +0x1730
constexpr uint64_t IgnoreWorld=0x23f60d0,FilterAppend=0x1c390e0,FilterSort=0x1c47730;
constexpr uint64_t FilterCount=0x18,FilterItems=0x20,EntityTree=0x38;
constexpr uint64_t CastFilters[3]={0x1578,0x16c8,0x1730};
constexpr double MaxPointM=10.0;
constexpr uint64_t LeadWindowMs=250;
constexpr uint64_t FeedFreshMs=250;                // the detours act only this long after the last feed
constexpr double MaxLeadM=3.0;                      // the most the base is moved ahead of the vehicle (30 m/s over a tenth of a second)

// The ride camera parameter for a vehicle kind (core ds::VehicleKind: 1 motorbike, 2 truck, 3 car) and whether its wheels are
// on a road. 0: no ride camera for this kind (a cart, anything else).
uint16_t parameter(uint8_t kind,bool road);
// The vehicle's yaw (about up) and pitch as a quaternion x,y,z,w, from the forward row of its rotation (rows right, forward,
// up). False when the vehicle points straight up or down.
bool yawQuaternion(const std::array<float,9>& rotation,float (&q)[4]);
// What goes into the mode.
struct Feed {uint16_t parameter=0;uint32_t flags=RequestFlags;float base[4]{};float yaw[4]{};bool haveYaw=false;};
// The feed for a vehicle of `kind` at `at`, its camera point (its own frame: right, forward, up), the distance it moved this
// tick (lead) and whether its wheels are on a road. Nothing for a kind without a ride camera.
std::optional<Feed> makeFeed(uint8_t kind,bool road,const puppet::Transform& at,const std::array<float,3>& cameraPoint,const std::array<double,3>& lead);
// A camera point that could not be right (not finite, or farther than 10 m from the vehicle) is the origin.
std::array<float,3> sanePoint(const std::array<float,3>&);
// How far the vehicle moved since the last feed (m, per axis), only when that was a recent tick; zero otherwise or when over MaxLeadM.
std::array<double,3> leadOf(const std::array<double,3>& now,const std::array<double,3>& before,bool haveBefore,uint64_t nowMs,uint64_t beforeMs);

// ---- The detours' rule -----------------------------------------------------------------------------------------------
// Published by the feed (game thread), read by the detours (the camera's thread).
struct Published {
    std::atomic<uint64_t> mode{0},porter{0},vehicle{0},fedAt{0};
    std::atomic<bool> enabled{true};
    void set(uint64_t m,uint64_t p,uint64_t v,uint64_t now){mode.store(m);porter.store(p);vehicle.store(v);fedAt.store(now);}
    void clear(){vehicle.store(0);fedAt.store(0);}
};
// FilterIgnorePlayer(filter, player, layer) called from `fromCamera` code: add the ridden vehicle's tree for the fed porter.
bool ignoreTreeFor(const Published&,uint64_t player,bool fromCamera,uint64_t now);
// The camera filter build for `mode`: add the ridden vehicle as the player's parent for the fed mode.
bool ignoreParentFor(const Published&,uint64_t mode,uint64_t now);
// The Xbox build's inline FilterIgnorePlayer: the fed mode whose filter (at one of CastFilters) is `filter`, else 0. The detour then
// reads the mode's player (ModePlayer) and asks ignoreTreeFor with the camera flag set.
uint64_t castModeOf(const Published&,uint64_t filter);
// Add the vehicle's tree to a filter's ignore list as the pinned build's IgnoreParent does (append vehicle+0x38, then order the
// list). The pinned build has it as one function; the Xbox build as the two calls the camera's filter build makes inline.
struct ParentOps {
    bool xbox=false;
    std::function<void(uint64_t vehicle,uint64_t filter)> whole;                 // the pinned build's IgnoreParent
    std::function<void(uint64_t filter,uint64_t entry)> append;                  // FilterAppend
    std::function<void(uint64_t begin,uint64_t end)> sort;                       // the Xbox build's FilterSort
    std::function<bool(uint64_t at,void* out,size_t n)> read;                    // the game's memory
};
bool ignoreParentTree(const ParentOps&,uint64_t vehicle,uint64_t filter);

// ---- The feeder (game thread) ----------------------------------------------------------------------------------------
struct Api {
    std::function<uint64_t(uint64_t porter)> mode;                       // the porter's DSCameraMode (checked: vtables, player, controller); 0: none
    std::function<bool(uint64_t mode,uint64_t porter)> still;            // it is still that porter's mode (cheap, every tick)
    std::function<bool(uint64_t mode,const Feed&)> write;                // the four writes
    std::function<std::array<float,3>(uint64_t vehicle)> cameraPoint;    // the vehicle's camera point (its own frame)
    std::function<bool(uint64_t vehicle)> onRoad;                        // its wheels are on road materials (false when it cannot be told)
};
struct Counters {unsigned feeds=0,modeLost=0,writeFailures=0,stops=0;};
class Feeder {
public:
    // One call per tick while the porter rides a vehicle of `kind` at `at`. False: nothing was fed (no ride camera for the
    // kind, the mode not found, a failed write: said in `why`).
    bool feed(uint64_t porter,uint64_t vehicle,uint8_t kind,const puppet::Transform& at,Api&,Published&,uint64_t now,std::string& why);
    // The ride ended (any reason): no more requests; the game's own blend takes the camera back to the on-foot one.
    void stop(Published&);
    bool active() const {return active_;}
    uint16_t lastParameter() const {return parameter_;}
    const Counters& counters() const {return n_;}
private:
    uint64_t porter_=0,mode_=0,vehicle_=0,beforeMs_=0;bool active_=false,haveBefore_=false,failed_=false;uint16_t parameter_=0;std::array<double,3> before_{};Counters n_;
};

// The code the feature rests on: the sites table for a build ("xbox", else the pinned build's), and the whole check of the running
// build (the table, the camera vtables, the calls the detours depend on). "" when all hold, else the first difference.
const codepins::Table& sites(const std::string& build);
std::string verify(const discovery::Sampler&);
// The Xbox build's four inline call sites (BuildOnly places): the attach and the three filter setups of the collision cast.
extern const std::vector<codepins::OnlyPin> xboxCastSites;

// Windows only: the pinned sites (refused when the bytes differ) and the two filter detours (installed with the feeder's
// published state; removed by uninstall()). Throws with the first difference.
Api nativeApi(discovery::Sampler&,Published&);
void uninstall();
bool detoursInstalled();
}
