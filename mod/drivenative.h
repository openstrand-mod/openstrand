#pragma once
// The game's side of the driven follower (drivefollow.h): the calls behind `vehicle_drive_apply`, off until a live run
// proves them. Windows and the pinned build only; elsewhere nativeApi throws and tests use a fake Api.
//
// A follower is the game's NPC drive controller (the one MULE trucks use: DSMuleGameActor and DSNpcVehicleTrialEntity
// construct it) attached to a real vehicle that nobody drives. The controller is built in a block of the mod's own memory
// (the game's VehicleDriveCtl at +0, its input object at +0x30, an input buffer of the mod's at +0x1800): ctor 0x2f51c60,
// Attach 0x2f5a590 (full: a vehicle with an AI drive component, the truck) or the same writes done by hand (lite: the bike),
// SetEngine 0x2f5a310. The vehicle then reads its inputs from [vehicle+0x528] = the input object, whose vtable is the mod's
// copy of 0x3e229b8 with slot +0x08 replaced: it runs the game's own reset (0x2f54440, which the vehicle's update 0x2f8d920
// calls before each physics step), then copies the 48 input bytes the glue fed over +0x08..+0x37 through a sequence lock (the
// vehicle may update on another thread). Detach: the vtable restored, SetEngine 0, Detach 0x2f5a3d0, dtor 0x2f521f0, the block
// given back; the NPC-driven bits SetDriver set are cleared as the game's own get-off would.
//
// The chassis body: the vehicle's first physics instance (0x234dcd0) holds the body id (+0x90); bodies are
// [[0x14578C140]+0x20]+0x28 + id * 0xB0 and motions +0x158 + index * 0x80 (linear velocity +0x40, angular +0x50 in the body's
// frame). Read here; set through SetLinearAndAngularVelocity 0x1c34330 (its own lock and id check). RequestTeleport 0x2f7ca20.
// Ported from Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/vehicle_drive.cpp, vehicle_share.cpp).
#include "discovery.h"
#include "drivefollow.h"
#include "puppet.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace mod::drivenative {
using Transform=puppet::Transform;
// ---- Game layout (build 13300582; drivenative.cpp and drivepins.h) ------------------------------------------------
// The game's VehicleDriveCtl calls; the input object's vtable and its slot +0x08 reset; SetDriver (bike/truck) and
// SetController; the component lookup and its drive-component key; the engine's weak-reference addref/release;
// SetLinearAndAngularVelocity; the physics system global and the first physics instance; RequestTeleport.
constexpr uint64_t CtlCtor=0x2f51c60,CtlAttach=0x2f5a590,CtlEngine=0x2f5a310,CtlDetach=0x2f5a3d0,CtlDtor=0x2f521f0;
constexpr uint64_t InVtable=0x3e229b8,InReset=0x2f54440,SetDriverBike=0x2f7c4c0,SetDriverTruck=0x2f7c310,SetController=0x2f80310;
constexpr uint64_t CompLookup=0x22b2a60,DriveCompKey=0x4b35d30,HandleAddRef=0x191c790,HandleRelease=0x191c810;
constexpr uint64_t SetVel=0x1c34330,PhysSys=0x578c140,FirstInst=0x234dcd0,Teleport=0x2f7ca20;
// The input vtable's other checked slots (0, 2, 3, 4) and the input object's feed flag and steering word.
constexpr uint64_t InVtable0=0x2f52570,InVtable2=0x2f5a950,InVtable3=0x2f6f470,InVtable4=0x2f6a990,
    InFeedFlag=0x38,InSteer=0x0c;
// The vehicle entity: +0x63c has a driver, +0x4cc the ride state, +0x528 the input object, +0x8b0 the driver id,
// +0x408/+0x898 the NPC bits SetDriver sets (their flag word is +0x48).
constexpr uint64_t HasDriver=0x63c,RideState=0x4cc,Input=0x528,DriverId=0x8b0,Npc408=0x408,Npc898=0x898,NpcFlags=0x48;
constexpr uint32_t NoActor=0x1fffff;
// The controller block: 0x2000 bytes of the mod's own memory; its input object at +0x30; the fields Attach writes.
constexpr size_t BlockSize=0x2000,InBufOff=0x1800,InputOff=0x30;
constexpr uint64_t CtlState=0x18,CtlActor=0x1c,CtlDriver=0x20,CtlComponent=0x100;
// The vehicle's SetDriver vtable slot and actor slot; the first physics instance's live byte and body id; the physics
// chain [phys+0x20] -> bodies +0x28 / motions +0x158; a body record is 0xb0 bytes (id +0x70, flags +0x44, motion index
// +0x40), a motion 0x80 bytes (the 20 floats read from +0x10).
constexpr uint64_t SetDriverSlot=0x110,VtableActorSlot=0xe0,InstLiveByte=0xdb,InstBodyId=0x90,
    PhysWorld=0x20,PhysBodies=0x28,PhysMotions=0x158,BodyStride=0xb0,BodyId=0x70,BodyFlags=0x44,BodyMotion=0x40,
    MotionStride=0x80,MotionRead=0x10;
// The drive component's route source (+0x78 / +0x98 / +0x88) and where the route source's validity is read (+0x50 / +0x30).
constexpr uint64_t DriveRoute=0x78,DriveRouteByte=0x98,DriveRouteAlt=0x88,DriveSource=0x50,DriveSourceValid=0x30;
// The chassis body's velocities, world axes (the angular one rotated out of the body's frame).
struct Body { std::array<float,3> vel{},ang{}; };
// What the vehicle's owner feeds it this tick, read in his own game (the sender's half; the wire is not built yet).
struct Own { drivefollow::Inputs inputs;std::optional<Body> body; };
struct Api {
    // The follower's controller on this real vehicle (entity of a truck or bike, nobody in the seat). A handle > 0, else 0
    // with `why` set (a seat already held, a vehicle in state 5, the controller refused); < 0: the call faulted.
    std::function<int(uint64_t entity,uint8_t kind,std::string& why)> attach;
    std::function<void(int handle,const drivefollow::Inputs&)> feed;       // the bytes the vehicle reads from now on
    std::function<std::optional<Body>(int handle)> body;                    // the chassis body now (nothing: not found)
    std::function<bool(int handle,const std::array<float,3>& v,double wz)> setVelocity;   // linear world; angular z, x and y kept
    std::function<double(int handle)> steer;                                // the steering axis the vehicle reads (input +0x0C)
    std::function<uint64_t(int handle)> inputUpdates;                       // input updates the vehicle made (it reads the replay)
    std::function<void(int handle,bool entityLive)> detach;                 // not live: the block is left as it is
    std::function<std::optional<Transform>(uint64_t entity)> pose;
    std::function<bool(uint64_t entity,const Transform&)> teleport;         // deferred by the game; true: asked
    std::function<bool(uint64_t entity,uint8_t kind)> alive;                // still the vehicle class this kind made
    std::function<std::optional<Own>(uint64_t entity,uint8_t kind)> own;    // the local porter's own vehicle: inputs and body
    bool litePinned=false,bodyPinned=false,npcPinned=false;               // which optional groups of calls are pinned
};
// Check immediately at the native-call boundary: a cached observation can outlive its vehicle.
template<class First> uint64_t firstInstance(const Api& api,uint64_t entity,uint8_t kind,int* index,First first){
#ifndef MUTANT_DRIVE_STALE_NATIVE
    if(!api.alive||!api.alive(entity,kind))return 0;
#endif
    return first(entity,index);
}
Api nativeApi(discovery::Sampler&);
}
