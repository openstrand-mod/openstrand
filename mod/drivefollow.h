#pragma once
// A real driven follower for another player's vehicle (opt-in `vehicle_drive`, on by default; the game's calls behind
// `vehicle_drive_apply`, off until a live run proves them). The display vehicle of othervehicles.h is a body without
// physics, put where the owner's presence says: it lags tens of metres at speed, has no wheels turning of its own and no
// collision. A follower is a REAL vehicle of the game (parked.h makes one) driven the way the game drives an NPC's vehicle:
//
//   - the game's NPC drive controller sits in the driver's seat (no player), fed the owner's input bytes when they are
//     known (steering, throttle, brake) or idle ones; the wheels turn and the suspension works by the game's own physics;
//   - every tick a small velocity change on the chassis body closes what the replayed inputs leave (along, sideways, yaw),
//     and the yaw command is also put on the steering axis, as a driver would steer the error away;
//   - a teleport only for a stated reason: far, angle, stuck, stopped.
//
// This file is the pure part (no game, no clock, no link): the owner's stream as a track with prediction, the controller,
// the snap rule, the follower's state machine with its hand-over, and the choice of whom to follow at all. The calls are
// in drivenative.h. Ported as a design from Stranded Together's vehicle_wire (FollowVelocity, SteerTrim, DriveTeleport,
// HermitePos, Extrapolate, the follow rules in vehicle_drive.cpp) for N players: one Follower per owner player, the
// owner being the player who drives (the server's vehicle record owns it when nobody does), never "host and guest".
// Frames carry game axes (x, y, z up) and the game's rotation rows (right, forward, up), as puppet::Transform does.
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>
namespace mod::drivefollow {
using Vec=std::array<double,3>;
using Rows=std::array<float,9>;   // right, forward, up (row-major, game axes)
constexpr Rows Identity{1,0,0,0,1,0,0,0,1};
constexpr size_t InputBytes=48;      // +0x08..+0x37 of the game's vehicle input object

// ---- the owner's stream
// What the game feeds a vehicle: 11 floats (+0x08..+0x30), then the bytes +0x34..+0x36 0 or 1, +0x37 zero.
struct Inputs { std::array<uint8_t,InputBytes> bytes{};bool valid=false; };
Inputs idleInputs();                           // no throttle, no steering, the defaults, hold on
constexpr size_t BrakeOffset=16;               // how hard it brakes: 1 as it drives, 10 while he brakes against the way it goes (live, 2026-12-25)
constexpr float InputMost=4,BrakeMost=10;
bool inputsOk(const Inputs&);                  // finite floats |x|<=InputMost (the brake: BrakeMost), flag bytes 0/1, the last byte clear
Inputs saneInputs(const Inputs&);              // the nearest that are: whatever else the game may give a vehicle, it still drives and is still said
constexpr size_t SteerOffset=4;                // the steering axis: input +0x0C = byte 4 (a float, -1..1)
Inputs withSteer(Inputs,double trim);          // the trim added to the steering axis, the sum kept in -1..1
struct Frame {
    uint64_t t=0;                              // ms, the stream's own clock (the sender's, or the receiver's when it has none)
    Vec pos{};Rows rows=Identity;
    Vec vel{};bool haveVel=false;              // m/s, world; derived from neighbouring frames when the sender gave none
    double yawRate=0;bool haveYaw=false;       // rad/s about world z
    Inputs inputs;
    bool derivedVel=false,derivedYaw=false;    // set by Track::push when it filled them in
};
enum class Source : uint8_t { Interpolated, Extrapolated, Held };
struct Target { Vec pos{};Rows rows=Identity;Vec vel{};double yawRate=0;Source source=Source::Held;uint64_t newest=0; };
constexpr size_t FrameCap=24;
constexpr double ExtrapolateMaxMs=250;         // past the newest frame: dead reckoning this long, then held
constexpr double InputLeadMs=16;               // the inputs of the frame nearest to play time + this
constexpr double InputStaleMs=300;             // inputs older than this (past the newest frame) give an idle driver ...
constexpr double InputHoldCarriedMs=1500;      // ... or, with the local porter carried on it, this
class Track {
public:
    // false: rejected (not finite, a rotation that is not one, older than the newest frame, the same time again).
    bool push(Frame);
    // The target at play time `ms`: cubic Hermite between the two frames around it (their velocities the tangents; the
    // straight line when a velocity is missing or over 100 m/s), the rotation interpolated, past the newest frame dead
    // reckoning for ExtrapolateMaxMs and then held; before the oldest frame, that one. Nothing without frames.
    std::optional<Target> at(uint64_t ms) const;
    // The input bytes of the frame nearest to ms + InputLeadMs, `fresh` while that frame is not StaleMs older than ms.
    struct Replay { Inputs inputs;bool fresh=false; };
    Replay inputsAt(uint64_t ms,double staleMs=InputStaleMs) const;
    // Milliseconds the play time is past the newest frame (0 before it, and without frames).
    double silentMs(uint64_t ms) const;
    uint64_t newest() const {return frames_.empty()?0:frames_.back().t;}
    size_t size() const {return frames_.size();}
    bool empty() const {return frames_.empty();}
    void clear(){frames_.clear();}
private:
    std::vector<Frame> frames_;
};

// ---- what is heard against what is shown (one clock for both)
// The position of another player that the game shows is the core's sample of `delayMs` ago (Render::delayMs: 120 ms at the least, then
// the link's 95th percentile plus 100 ms, up to 500). A DRIVEN (the owner's inputs and chassis velocities) is newer than that: the
// moment it arrives. A frame made of the shown position and the latest DRIVEN, stamped with the clock of now, puts the velocity and the
// inputs a whole delay ahead of the position they are paired with (and stamps a position of the past with the present), and the play
// time then looks a further 150 ms back. Instead: a frame is stamped with the time its position belongs to (shownAt), carries the
// DRIVEN that was SENT then (HeardStream: the sender's clock put on ours), and is played PlayBehindMs behind its own stamp.
constexpr uint64_t PlayBehindMs=50;
inline uint64_t shownAt(uint64_t now,uint32_t delayMs){
#ifndef MUTANT_DRIVEFOLLOW_STAMP_NOW
    return now>delayMs?now-delayMs:0;
#else
    (void)delayMs;return now;
#endif
}
inline uint64_t playAt(uint64_t now,uint32_t delayMs){
#ifndef MUTANT_DRIVEFOLLOW_STAMP_NOW
    const uint64_t s=shownAt(now,delayMs);return s>PlayBehindMs?s-PlayBehindMs:0;
#else
    (void)delayMs;return now>150?now-150:0;
#endif
}
struct Heard { uint8_t kind=0;Inputs inputs;bool haveBody=false;Vec vel{};double yawRate=0; };
class HeardStream {
public:
    static constexpr size_t Cap=64;                // at 20 Hz more than three seconds: the window of the clock offset too
    void add(uint32_t senderClock,uint64_t heardMs,const Heard&);
    // What the sender sent nearest to local time `ms`: the inputs of the nearest sample that has valid ones, the velocities of the
    // nearest that has them (each within maxGapMs), the kind of the newest. Nothing without samples.
    std::optional<Heard> at(uint64_t ms,double maxGapMs=InputStaleMs) const;
    uint64_t newestHeard() const {return items_.empty()?0:items_.back().heard;}
    size_t size() const {return items_.size();}
    void clear(){items_.clear();have_=false;}
private:
    struct Item { int64_t sent=0;uint64_t heard=0;Heard h; };
    std::deque<Item> items_;bool have_=false;uint32_t lastClock_=0;int64_t ext_=0;
};

// ---- maths
double wrapPi(double);
double yawOf(const Rows&);                                  // about world z, from the forward row (atan2 of y, x)
Rows yawed(const Rows&,double rad);                         // the rotation turned about world z
double angleBetween(const Rows&,const Rows&);               // degrees
std::array<float,4> quatOf(const Rows&);                    // x, y, z, w
Rows rowsOf(const std::array<float,4>&);

// ---- the controller (docs/reference/features/vehicle-drive.md)
// Applied every tick through the chassis body's SetLinearAndAngularVelocity, on top of what the physics has now. Only the
// velocity in the plane of the vehicle's up axis and the yaw rate are steered: vertical velocity, pitch and roll stay the
// game's (suspension, slopes). Along the forward axis
//     v_des = v_target + clamp(kp * e_along + I, maxCorr)        I += ki * e_along * dt, |I| <= maxBias
//     dv    = clamp(beta * (v_des - v_now), maxDv)               beta = 1 - exp(-dt / tau)
// sideways only kpLat and at most maxDvLat a tick (a sideways push at the centre of mass tips a truck over), the side error
// mostly through the yaw:   w_des = w_target + clamp(kyaw * yawError, maxYawCorr),  dw = clamp(beta * (w_des - w_now), maxDw).
// The gains grow by farGain from farM on. The tyres take a sideways velocity back within a few frames, so a side error is
// also steered away like a driver would: the yaw target turns toward a point latAhead seconds of speed ahead (at least
// latMinM), by at most latMaxRad, while it moves over latMinSpeed.
struct Gains {
    double kp=2.0,ki=0.6,kyaw=2.0,tau=0.12,kpLat=0.5;
    double maxCorr=3.0,maxBias=1.0,maxDv=0.25,maxDvLat=0.05,maxYawCorr=1.0,maxDw=0.3;
    double farM=1.5,farGain=1.5;
    double latAheadS=0.7,latMinM=3.0,latMaxRad=0.35,latMinSpeed=0.5;
    double latSign=1.0;              // measured: +1 when a positive yaw rate turns left (see SignProbe)
    double kSteer=2.0,maxSteer=0.3;  // the steering trim: -kSteer * yaw command per rad, at most maxSteer
};
struct FollowIn {
    Vec err{};                       // target - ours (world)
    Rows rows=Identity;              // our vehicle's axes: forward row and up row are used
    std::array<float,3> vNow{},vTarget{};
    double yawErr=0;                 // target yaw - ours (rad, wrapped)
    double wNow=0,wTarget=0;         // yaw rates (rad/s, world z)
    double dt=1.0/30;
    bool still=false;                // both stand still: the integral is cleared
    bool yaw=true;                   // the yaw rate is steered
};
struct FollowOut { std::array<float,3> vSet{},dv{};double wSet=0,dw=0,yawCmd=0; };
// `bias` is the integral (horizontal, world), kept by the caller between ticks.
void follow(const FollowIn&,const Gains&,std::array<double,3>& bias,FollowOut& out);
// The steering trim (positive: steer right) for the yaw command: -kSteer * yawCmd, reversing the other way, clamped; zero
// under latMinSpeed along.
double steerTrim(double yawCmd,double vAlong,const Gains&);

// ---- the snap rule: a visible jump, never otherwise
// far     over FarM (FarCarriedM while the local porter rides it)
// angle   over AngleDeg (AngleCarriedDeg carried)
// stuck   over StuckM for StuckMs without getting under StuckFall of where it started (a rock only one world has); never while carried
// stopped the owner's vehicle stands for ParkedMs and ours is over ParkedM or ParkedDeg off; or both stand for StoppedMs and ours
//         is over StoppedM off, nobody carried and the local porter over StoppedNearM from it; or, carried, both stand for
//         StoppedMs, the owner's for ParkedMs, and ours is over StoppedM or ParkedDeg off (a re-seat at a standstill)
// at most one every GapMs.
enum class Snap : uint8_t { None=0, Far, Angle, Stuck, Stopped };
const char* snapName(Snap);
constexpr double FarM=4.0,FarCarriedM=8.0,AngleDeg=30.0,AngleCarriedDeg=60.0;
constexpr double StuckM=1.5,StuckMs=2000.0,StuckFall=0.8;
constexpr double StoppedM=0.3,StoppedMs=1500.0,StoppedNearM=3.0,GapMs=2000.0;
constexpr double ParkedM=1.0,ParkedDeg=10.0,ParkedMs=500.0;
struct SnapIn {
    double errM=0,angDeg=0;bool carried=false;
    double stuckMs=0,stuckErr0=0;    // over StuckM since (0: not), and the error then
    double stillMs=0,ownerStillMs=0; // both stand still since / the owner's vehicle alone (0: not)
    double samDistM=1e9;             // the local porter, on foot, to this vehicle
    double sinceLastMs=1e9;
};
Snap snapDecision(const SnapIn&);
// A teleport onto the target is allowed only where the vehicle fits: its box holds neither the local porter (0.6 m margin)
// nor another vehicle's box (oriented boxes, separating axes on the ground, heights apart). Half extents: right, forward, up.
struct Foot { Vec c{};Rows rows=Identity;std::array<float,3> half{1.5f,4.4f,2.0f}; };
Foot footOf(uint8_t vehicleKind,const Vec& c,const Rows&);   // ds::VehicleKind: 1 bike, 2 truck
bool footprintsOverlap(const Foot&,const Foot&);
bool clearAt(const Foot& target,const std::optional<Vec>& porter,const std::vector<Foot>& others);

// ---- measuring the two signs (hidden runs of the original needed it: the body's yaw rate and the steering axis against the
// vehicle's own turning differ by game version; until measured, no yaw steering and no trim)
class SignProbe {
public:
    // One sample: a (the quantity to calibrate) and b (what it should follow), both over `minA` / `minB` in size to count.
    void add(double a,double b,double minA,double minB);
    int sign() const;                 // +1 when they move together, -1 when against each other, 0 until measured
    static constexpr unsigned Needed=12;
private:
    unsigned n_=0;double sum_=0;
};

// ---- the follower: one per owner player
enum class Seat : uint8_t { None, Passenger, Driver };   // the local porter's place on this vehicle
enum class Stage : uint8_t { Idle, Attaching, Following, Released };
enum class Ready : uint8_t { None, LocalDriver, Rearm, GaveUp, OwnerAbsent, OwnerOff, NotReady, NoTrack, Silent, NoInputs, Spawning, Attaching, Following };
const char* readyName(Ready);
enum class Why : uint8_t { None, LocalDrives, OwnerGone, OwnerGotOff, Silent, VehicleGone, AttachFailed, Reset };
const char* whyName(Why);
constexpr double GoneMs=1500.0,GotOffMs=700.0;   // a player not seen / not on a vehicle this long has left it
constexpr double StallEndMs=1500.0,StallEndCarriedMs=4500.0;   // no new frame this long past the play time
constexpr uint64_t RearmMs=1500;                  // after a release, no new attach sooner
constexpr unsigned MaxAttachFailures=3;
constexpr double SettleM=0.3,SettleDeg=10.0;      // a hand-over puts the vehicle on its final place when it is further off
// What this game knows of a follower's owner. `seen`: his presence is fresh and shown; `onVehicle`: it says he drives; `chosen`: he
// is one of the drivers followed here. A player out of sight for a moment (late presence) has not got off: he is absent, and has
// GoneMs to come back. Only a presence that is seen can say that he left the seat.
struct Owner {bool present=false,driving=false;};
inline Owner ownerOf(bool seen,bool onVehicle,bool chosen){
#ifndef MUTANT_DRIVEFOLLOW_UNSEEN_OFF
    if(!seen)return {false,true};
#endif
    const bool on=seen&&onVehicle&&chosen;return {on,on};
}
struct Observation {
    uint64_t now=0,play=0;                        // the tick's clock (ms) and the stream's play time
    bool ownerPresent=false,ownerDriving=false;   // connected and in this world / his presence says he is on a vehicle
    Seat local=Seat::None;
    bool canSpawn=false;                          // a copy can be requested while the entity is missing
    bool vehicleLive=false;                       // the real vehicle's entity is there and is the class the kind made
    Vec pos{};Rows rows=Identity;                 // ours, read this tick
    bool bodyRead=false;Vec vel{};double yawRate=0;   // the chassis body's velocities, when it was found
    double steerNow=0;                            // the steering axis the vehicle reads (for the sign probe), when known
    bool clear=true;                              // a teleport onto the target is free (clearAt)
    double samDistM=1e9;
    uint8_t kind=0;
};
struct Step {
    bool spawn=false,attach=false,detach=false;Why why=Why::None;Ready ready=Ready::None;
    bool setVelocity=false;std::array<float,3> v{};double wz=0;
    bool feed=false;Inputs inputs;                // the bytes the controller's input object shows this tick
    bool teleport=false;Snap snap=Snap::None;Vec to{};Rows toRows=Identity;
    bool handOver=false;                          // the owner left: the vehicle stays here; `to` is where it should stand (settle)
    bool settle=false;
    double errM=0,angDeg=0;
    // what the step saw (for the log line of a teleport): the body's velocities were read, the local porter rides it, our speed and the owner's (m/s)
    bool bodyRead=false,carried=false;double ourSpeed=0,ownerSpeed=0;
};
class Follower {
public:
    Step step(const Observation&);
    // The native attach answered. false counts a failure; MaxAttachFailures give the follower up until reset().
    void attached(bool ok,uint64_t now);
    // A new frame of the owner's stream (the glue pushes one per presence sample).
    bool push(Frame f){return track_.push(std::move(f));}
    void reset();                                 // the world was replaced or the vehicle changed: forget everything
    Stage stage() const {return stage_;}
    bool gaveUp() const {return failures_>=MaxAttachFailures;}
    const Track& track() const {return track_;}
    Gains gains;
    // The real vehicle is fed the owner's input bytes (steering, throttle, brake; see the header): an idle driver brakes and
    // cannot hold a speed, so a stream without them is not attached to. The display vehicle (othervehicles.h) stays then.
    bool needInputs=true;
    struct Counts { unsigned ticks=0,sets=0,teleports=0,blocked=0,refused=0,handOvers=0,rested=0,noInputs=0;double errSum=0,errMax=0; } counts;
    int yawSign() const {return yawProbe_.sign();}
    int steerSign() const {return steerProbe_.sign();}
private:
    void leave(Step&,Why,bool handOver,const Observation&);
    Track track_;Stage stage_=Stage::Idle;unsigned failures_=0;uint64_t rearmAt_=0;
    std::array<double,3> bias_{};
    double lastNow_=-1,absentSince_=-1,offSince_=-1,stuckSince_=-1,stuckErr0_=0,ownerStillSince_=-1,lastTp_=-1e18;
    double prevYaw_=0;bool havePrevYaw_=false;Vec lastPos_{};bool havePos_=false;double bothStillSince_=-1;
    double errAtRest_=0,restSince_=-1;bool rested_=false;
    SignProbe yawProbe_,steerProbe_;
};

// ---- whom to follow: N players, a few real vehicles
// The real vehicles come from the game's vehicle pools (a pool holds four) and each one stays in the world; followers are
// few. A candidate is another player who drives a vehicle of a kind a follower can be made for. The nearest first, the ones
// already followed kept while they drive and stay within KeepM (so two players side by side do not swap), up to `cap`.
constexpr size_t MaxFollowers=4;
constexpr double NearM=250.0,KeepM=400.0;
struct Candidate { uint64_t id=0;bool driving=false;Vec at{};uint8_t kind=0; };
std::vector<uint64_t> chooseFollowers(const std::vector<Candidate>&,const Vec& local,const std::vector<uint64_t>& current,size_t cap=MaxFollowers);
}
