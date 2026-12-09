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
    std::function<std::optional<Own>(uint64_t entity)> own;                 // the local porter's own vehicle: inputs and body
    bool litePinned=false,bodyPinned=false,npcPinned=false;               // which optional groups of calls are pinned
};
Api nativeApi(discovery::Sampler&);
}
