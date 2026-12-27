#pragma once
// Riding along on the partner's truck (passenger.cpp). When the partner drives a truck, this game shows it as the
// mod's display truck (ride.h). Standing next to it, the player presses the passenger key and his porter is held on
// the truck's side with the game's own "follow a helper" mode of the player mover, the one the game uses to carry the
// player on a buddy bot (game_offsets.md, "Riding along"): no seat, no physics, no driver change; the truck goes where
// the partner drives it and the porter goes with it. He gets off with the same key, and is let go by himself when the
// partner gets out, the truck goes, a game event starts or the link drops; he is then set down beside the truck.
#include "codepins.h"
#include "puppet.h"
#include <cstdint>
#include <array>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::passenger {
using puppet::Transform;
constexpr double Reach=4.5;                          // metres from the porter to the truck to get on
constexpr unsigned Key=0x4a;                         // J: the default passenger key (config passenger_key)
// What the game says about this porter's mover: 0 free, 1 blending onto the helper, 2 held, 3 blending off.
constexpr uint8_t Free=0,Held=2;
// The game's entity teleport used to place the seated porter (build 13300582).
constexpr uint64_t TeleportCall=0x235a010;
// The player mover's own calls (game_offsets.md, "Riding along"): the follow hold, the hold at a fixed place, the let go.
constexpr uint64_t FollowHold=0x26bcfa0,FixedHold=0x26bd130,LetGo=0x2696c50,NameMake=0x190aa00,NameFree=0x190ad20,SlotAdd=0x191c790;
// The player-side setters (bools, floats, one-frame pulses).
constexpr uint64_t SetBool=0x273f7f0,SetFloat=0x2741df0,Pulse=0x2741c80;
// The Xbox app's build (docs/design/xbox.md) has the fixed hold and the let go only inlined into the player's own calls of them,
// which take the mover from their first argument's +8 (the pinned build's 0x2743a70 and 0x270b360 jump to the two). There the mod
// calls these with {0, mover}: the same arguments otherwise.
constexpr uint64_t FixedHoldVia=0x2743a70,LetGoVia=0x270b360;
// Taken along (Api::along): an entity's place, three doubles and nine floats, under its lock; where it was in the frame before (0x2356b70 copies it: how fast he goes is taken from the two); and
// where the mover says his fall began. The last two, x y z in doubles, go along with him.
constexpr uint64_t AlongEntity=0x22dff80,EntityBefore=0x108,MoverFallFrom=0x220;
// The checked code for a build ("xbox"; any other name the pinned build's): the mover's calls, the setters, the capsule's and the
// place's, the inventory update's test of the pack flags, the player states' reads of the flags StillHold writes, and the two setters
// that take somebody along with what they stand on.
enum class Part { Mover, Setters, Capsule, Pack, Still, Solid, Along };
const codepins::Table& pins(const std::string& build,Part);
// The Xbox app's build compiled the pack's and the player states' code into other functions, so the map has no place for those
// pins: the same reads at their own places there, with the same fields. Empty for every other part.
const std::vector<codepins::OnlyPin>& xboxOnly(Part);
std::string differs(const discovery::Sampler&,const std::string& build,Part);   // "" when the part's code is as pinned in this build
struct Look {
    bool permitted=false;          // partner connected, no game event here, this porter on foot
    bool partnerInTruck=false;     // the partner drives a truck and this game shows it
    uint64_t truck=0;              // the display truck's entity (0: none)
    double distance=1e9;           // from this porter to the truck
    bool key=false;                // the passenger key was pressed (an edge)
    uint8_t mover=Free;            // the mover's follow state
    bool saveOff=false;            // the save guard asks the ride to end (saveguard.h): a save is about to capture this porter
    bool saveBusy=false;           // a save is pending, queued or being written: no boarding now (saveguard.h)
};
enum class Do { Nothing, GetOn, GetOff };
class Rider {
public:
    // One call per tick. GetOn: hold the porter on `truck()`; GetOff: let go and set him down beside it.
    Do tick(const Look&);
    bool riding() const {return truck_!=0;}
    uint64_t truck() const {return truck_;}
    const std::string& why() const {return why_;}   // why the last GetOff happened
    void forget(){truck_=0;heldSeen_=false;}         // the world was replaced: nothing to release
private:
    uint64_t truck_=0;bool heldSeen_=false;unsigned freeLooks_=0;std::string why_;
};
// The display truck has no collision (the pooled creation skips the game's physics setup; its collision parts have
// no instances: game_offsets.md, "Riding along"). The mod keeps this porter out of its box instead: a porter found
// inside is put just outside the nearest side, as a wall would stop him.
struct Box { double halfRight=1.5,halfForward=3.8,height=3.3,margin=0.15; };
// Where a rider is held on each kind of display vehicle: a helper of its model and a place from it (metres right,
// forward and up of the helper). The truck has a helper on its side; the bike only its driver's, so the rider sits
// behind the driver. Nothing for a kind nobody can ride along on.
// place: no helper is followed; the porter is held at a place worked out from the vehicle's own transform every frame
// (the game's "hold at a fixed place" form of the same mover mode). The display bike's driver helper holds a rider
// 3.6 m behind the bike whatever offset is given (live), so the bike uses this.
struct Seat { const char* helper;float right,forward,up;bool place=false; };
// The rider's transform for a `place` seat: the vehicle's, moved by the seat's offsets along its own axes.
Transform seatPlace(const Transform& vehicle,const Seat&);
// CartKind: a floating carrier another player tows (group play): the rider stands on it, held at its place.
constexpr uint8_t CartKind=9;
// seated (rider_pose): the truck's rider sits in the cab's other seat, where the driver's game shows him (0.43 m right
// of the truck's middle, 0.82 m ahead, 1.94 m up: the place the driver's game holds the partner's body, live), held
// at that place like the bike's rider instead of on the side helper.
constexpr Seat CabSeat{"",0.43f,0.82f,1.94f,true};
std::optional<Seat> seat(uint8_t vehicleKind,bool seated=false);
// Every place for riders on one vehicle, the seat above first. With the riding poses on, the next ones stand on the truck's roof
// (Roof, two abreast, as a porter stands on a carrier) and one more sits behind the bike's passenger. A carrier has one.
// The roof slopes down to the back: each row's height was measured with rays on the truck in the game.
constexpr float RoofFirst=-0.9f,RoofStep=0.95f,RoofSide=0.5f,RoofUp[]={3.09f,2.94f,2.75f};constexpr unsigned RoofRows=3;constexpr float BikeThirdBehind=0.55f;
std::vector<Seat> seats(uint8_t vehicleKind,bool seated=false);
// The place a new rider takes: the first with no other rider within SeatTaken of it, the last when every one is taken (nobody is
// refused). `others`: where the other players who ride along are now.
constexpr double SeatTaken=0.4;
size_t freeSeat(const Transform& vehicle,const std::vector<Seat>&,const std::vector<std::array<double,3>>& others);
// Two riders who got on at the same moment chose the same place: for a little while after getting on, the one with the higher player
// number moves on to the next free one. Nothing when he stays.
constexpr uint64_t SeatSettleMs=3000;
struct Other { uint64_t player=0;std::array<double,3> at{}; };
std::optional<size_t> settle(const Transform& vehicle,const std::vector<Seat>&,size_t place,uint64_t me,const std::vector<Other>& others);
bool standing(uint8_t vehicleKind,size_t place);   // a place to stand on, not a seat: the pose, pack and states of a carrier's rider
// The rider's own pose (rider_pose, game_offsets.md "A seated rider"): the game's mount writes these into the porter's
// own animation records with its player-side setters (0x273f7f0 bools, 0x2741df0 floats, 0x2741c80 one-frame pulses);
// the mod makes the same calls on getting on and clears Is_Vehicle on getting off, as the riding state's cleanup does.
// Vehicle_Type: 0 the bike, 1 a truck (doors), 10 riding a floating carrier (the player's carrier-riding entry,
// 0x27794d0, the sibling of the vehicle mount 0x2772c10 in one handler table). Nothing for a kind with no pose.
// loaded: enter the pose at once, as the mount does for a porter loaded into a vehicle (0x27749a1..0x27749cc: Temporary_Bool2,
// Is_Vehicle, then the rewind), without the two seconds of climbing in. Temporary_Bool0 left on by another state plays the
// climbing out instead, and the temporaries choose other clips, so all of them start at 0.
namespace control { constexpr unsigned TurnHeading=0x04,IsVehicle=0x19,VehicleType=0x1b,VehicleSeat=0x1c,RewindNoInter=0x44,ForceUpperReset=0x7d,
    TemporaryBool0=0x1a,TemporaryBool1=0x1b,TemporaryBool2=0x1c,TemporaryFloat0=0x10,TemporaryFloat8=0x18; }
struct Pose { float vehicleType=0; bool loaded=false; };
std::optional<Pose> pose(uint8_t vehicleKind);
// Keeping a rider at the seat's height (a `place` seat; the place carries its height, but something can keep him off
// it: live, held 9.5 m above a carrier's seat from a roof). Once the game holds him (mover state Held), DriftTicks
// ticks in a row more than SeatDrift off the seat's height put him back: moved there exactly and held again, at most
// once every ReseatGapMs and MaxReseats times a ride (then said once and left: GiveUp).
constexpr double SeatDrift=0.75;constexpr unsigned DriftTicks=3,MaxReseats=5;constexpr uint64_t ReseatGapMs=2000;
class Height {
public:
    enum class Do { Nothing, Reseat, GiveUp };
    Do tick(bool held,double porterHeight,double seatHeight,uint64_t now);
    void reset(){over_=0;reseats_=0;last_=0;gaveUp_=false;}
    unsigned reseats() const {return reseats_;}
private:
    unsigned over_=0,reseats_=0;uint64_t last_=0;bool gaveUp_=false;
};
// The keep-out box of a kind (the truck's, a bike's much smaller one); nothing for other kinds.
std::optional<Box> box(uint8_t vehicleKind);
// Where the driver's game shows a partner who rides along on a bike: behind the driver, from the driver's own place.
constexpr double BikeBehind=0.62,BikeUp=0.06;
// The bike's driver sits this far behind the bike's origin (live: 0.55 m), so the rider's place is behind that.
constexpr double BikeDriverBehind=0.55;
// truck: its transform (rows right, forward, up); porter: a position. The position to move him to, or nothing.
std::optional<std::array<double,3>> pushOut(const Transform& truck,const std::array<double,3>& porter,const Box& box={});
// Group play: getting on from above or below the seat. Another player's vehicle is chosen by ground distance, so a
// porter on a roof or a ledge over it can press the key. The game's hold does not bring him down (live: held 9.5 m above
// a carrier's seat on a roof): the hold writes the whole place, height too, into the mover's target (0x26ca560 copies
// +0x7c0 into +0x800, 0x268a688 makes it the position once blended in), so what keeps him up comes later (most likely
// his own collision under the roof; unknown). Within SeatStep of the vehicle's height he is held as before; up to
// SeatClimb above or below he is first moved to the vehicle with the game's teleport (its ground placement looks 2 m
// above and below the target, so he lands on the ground there, not on the roof), then held; further than that (a
// bridge over a road, a cliff) the key is refused, as is any gap over SeatStep when the teleport is unavailable.
constexpr double SeatStep=1.5,SeatClimb=20;
enum class Board { Hold, MoveFirst, Refuse };
// The heights compared are the porter's and the vehicle's own (its wheels' ground), so a seat high up (the cab's) does
// not count as a climb.
Board board(double porterHeight,double vehicleHeight,bool canMove);
// Where a porter is put beside a vehicle (getting on a truck from above, set down after a ride): out of the vehicle's
// box (1.5 m out for a kind with none) on the side he is on, at the vehicle's own height plus SetDownLift (the ground
// placement then finds the ground within 2 m), never at his own height. Upright, facing as he does (or as the vehicle,
// when he is not read).
constexpr double SetDownLift=1.0,SetDownOut=1.0;
Transform beside(const Transform& vehicle,uint8_t kind,const std::optional<Transform>& porter);
// Where a porter who gets on from above or below is moved first: a place seat's own place (upright), else beside.
Transform boardPlace(const Transform& vehicle,uint8_t kind,const Seat&,const std::optional<Transform>& porter);
// Set down with a ground check: the places tried in turn (beside the vehicle on his side, the other side, behind, in
// front), each with the game's ground placement (it looks 2 m above and below the place). The placement leaves the
// place as it is when it hits nothing, so a read-back still at the asked height means no ground there: landed() says
// whether he stands on ground within GroundBelow below to GroundAbove above the vehicle's height. When none of them
// lands, lastResort(): beside him at the vehicle's own height (the wheels' ground), put there exactly.
constexpr double GroundBelow=2.5,GroundAbove=2.0,NoHit=0.005;
std::vector<Transform> setDownPlaces(const Transform& vehicle,uint8_t kind,const std::optional<Transform>& porter);
// The same places, those with an edge underfoot last: one step (FootRadius) from the place the ground is more than
// FootStep higher or lower, or missing (live f2-saveflow3: put on a rock's edge, he slid 2.6 m down). groundAt(x, y, near z):
// the ground's height there; a place whose own ground is not found keeps its turn (landed() judges it).
constexpr double FootRadius=0.8,FootStep=0.7;
std::vector<Transform> firmFirst(std::vector<Transform>,const std::function<std::optional<double>(double,double,double)>& groundAt);
bool landed(const Transform& asked,double readHeight,double vehicleHeight);
Transform lastResort(const Transform& vehicle,uint8_t kind,const std::optional<Transform>& porter);
// Driving into a vehicle that has no collision (vehicle_push): the two boxes across the ground (separating axes). The
// smallest move of `own` across the ground that ends the overlap, plus the box margin; nothing when they are apart,
// when their heights differ by more than the taller box, or when the overlap is deeper than MaxPush (made on top of it
// or teleported there: pushed that far it would jump).
constexpr double MaxPush=2.0;
std::optional<std::array<double,2>> separate(const Transform& own,const Box& ownBox,const Transform& other,const Box& otherBox);
// Group play: the vehicle being ridden, as last seen. A game event or the fleet dropping the vehicle can end the ride
// in the same tick the vehicle goes; the rider is then set down beside where it last was, not let go where he is.
class Ridden {
public:
    void see(const Transform& vehicle,uint8_t kind){at_=vehicle;kind_=kind;}
    void clear(){at_.reset();kind_=0;}
    // The vehicle's place now when it is read, else its last known one; nothing when it was never seen.
    std::optional<Transform> setDown(const std::optional<Transform>& now,const std::optional<Transform>& porter) const;
    // The vehicle to set him down by (now, else last seen) and its kind.
    std::optional<Transform> vehicle(const std::optional<Transform>& now) const {if(now)return now;return at_;}
    uint8_t kind() const {return kind_;}
private:
    std::optional<Transform> at_;uint8_t kind_=0;
};
// The capsule disable is counted. Own just one disable on the same porter and component.
struct CapsuleApi {
    std::function<uint64_t(uint64_t porter)> find;
    std::function<void(uint64_t component)> disable, enable;
};
class CapsuleHold {
public:
    bool acquire(uint64_t porter, const CapsuleApi&);
    bool release(uint64_t porter, const CapsuleApi&);
    bool heldBy(uint64_t porter, const CapsuleApi&) const;
    void forget() { porter_ = component_ = 0; }
private:
    uint64_t porter_ = 0, component_ = 0;
};
// The pack of a porter seated in a cab: it is as deep as the seat's back and stands out of the cab. The inventory component's
// byte PackFlags holds the game's own wishes to hide gear (bit 0 the backpack, bit 1 the spare shoes on it); its update
// (PackTest) reads them every frame, and an entity event (0x293a380) writes them. Set in the cab, they hide the pack on this
// screen, and on the others', which copy only the gear he shows (gear.h plan()).
constexpr uint64_t PackFlags=0x4c7c,PackTest=0x27f04aa;
constexpr uint8_t HidePack=1,HideSpareShoes=2;
struct PackApi {
    std::function<uint64_t(uint64_t porter)> find;                         // his inventory component, checked; 0: not read
    std::function<std::optional<uint8_t>(uint64_t inventory)> flags;
    std::function<void(uint64_t inventory,uint8_t bits,bool on)> set;       // those bits only: the byte's others are the game's
};
bool packHidden(uint8_t kind,bool seated);   // a ride that hides the pack: a truck's cab seat
class PackHold {
public:
    bool hold(uint64_t porter,const PackApi&);      // every tick of such a ride (the game may clear them); true when it hides now
    bool release(uint64_t porter,const PackApi&);   // gives back the bits this hold set, never one the game had set itself
    void forget() { porter_=inventory_=0;bits_=0; }
private:
    uint64_t porter_=0,inventory_=0;uint8_t bits_=0;
};
// A seated rider's own player states. The mod holds him at the seat without the game's riding state, so the states of a porter
// on foot still run and replace the riding pose (live, game_offsets.md "A seated rider"): nothing is under his feet, so the fall
// starts and ends three times a second; walking keeps Is_BasicAction on; and after a minute he sits down to rest. The player's
// parameter component has one word of wishes per 32 flags at StillFlags, read by every state (StillRead):
//   NoFall 34 (the fall state's own gate, 0x28d4d10), Walking 42 (Is_BasicAction is made from it, 0x27fff90; only the start of
//   the walking state sets it), NoRest 85 (the rest state's gate, 0x28b6179).
// His legs too: on foot the game lowers the whole body until the feet reach the ground (0x27c4a10 writes the offset at the
// component's +0x970, at most 0.6 m). In a seat it took the vehicle's floor or the road for that ground: his hips hung up to 0.6 m
// under the driver's, changing with every bump, and in the driver's game his legs went through the truck's floor and pressed the
// truck down until it could not drive (live). LegsWeight is how much of it counts; the game's own states set it to 0 the same way.
constexpr uint64_t StillFlags=0x5b0,StillRead=0x27926e0,WalkingRead=0x27fff90,RestRead=0x28b6179;
// The weight now, the one wished for, the seconds left and the whole time (LegsNow follows LegsWeight over them). LegsSet is the game's
// setter: it writes the wish and both times, and with no time the weight itself; the Xbox app's build has it only inlined.
constexpr uint64_t LegsNow=0x7200,LegsWeight=0x7204,LegsLeft=0x7208,LegsTime=0x720c,LegsSet=0x27e38c0;
constexpr unsigned NoFall=34,Walking=42,NoRest=85;
struct StillApi {
    std::function<uint64_t(uint64_t porter)> find;                          // his parameter component, checked; 0: not read
    std::function<std::optional<bool>(uint64_t params,unsigned flag)> flag;
    std::function<void(uint64_t params,unsigned flag,bool on)> set;          // that flag only
    std::function<bool(uint64_t porter)> walks;                             // the walking state runs now
    std::function<std::optional<float>(uint64_t params)> legs;               // how much his legs follow the ground, 0..1
    std::function<void(uint64_t params,float weight)> setLegs;               // at once
    std::function<std::optional<uint8_t>(uint64_t porter)> rests;            // the part of the rest state that runs now; nothing: he does not rest
    std::function<bool(uint64_t porter,uint8_t part)> restTo;                // asks it for another part, as its own steps do
};
class StillHold {
public:
    bool hold(uint64_t porter,const StillApi&);      // every tick of a seated ride; true: the riding pose must be entered (again)
    bool release(uint64_t porter,const StillApi&);   // gives back what this hold changed, never what the game had set itself
    void forget() { porter_=params_=0;fall_=rest_=walk_=false;legs_=0; }
private:
    uint64_t porter_=0,params_=0;bool fall_=false,rest_=false,walk_=false;float legs_=0;   // legs_: the weight to give back, 0: not changed
};
// Sam while his player builds from the air: nobody moves him, so after some minutes the game sat him down, he fell asleep, and a job played
// then began with him asleep (live 2026-12-26). The rest state's own gate keeps him on his feet as long as the flight lasts.
class AwakeHold {
public:
    bool hold(uint64_t porter,const StillApi&);      // every tick of the flight (the end of another state clears it); true: switched on now
    bool release(uint64_t porter,const StillApi&);   // gives back what this hold changed, never what the game had set itself
private:
    uint64_t porter_=0,params_=0;bool rest_=false;
};
// A porter who rests (sits or sleeps on the ground) when the key to ride along is pressed. Held at a seat he kept that pose, on the
// ground inside the vehicle (live). So he gets up first, the game's own way: asleep he is asked to sit, sitting to stand up, the two
// requests the rest state's own steps make (RestStand, RestWake); once the state has ended (about 4.6 s) the key counts.
constexpr uint64_t RestStand=0x28784ba,RestWake=0x287a93a;
constexpr uint8_t RestSits=2,RestSleeps=5,RestNods=6,RestStands=0x10;   // RestNods: he rubs his shoulders, and falls asleep over it
constexpr uint64_t RiseMs=15000;   // not up by then: the key is dropped
class Rise {
public:
    enum class Say : uint8_t { Nothing, Started, Up, GaveUp };
    // Every tick on foot: `key` pressed with a vehicle to ride in reach. True: ride along now.
    bool tick(bool key,uint64_t porter,const StillApi&,uint64_t now);
    Say say() const { return say_; }   // what this tick changed
    bool rising() const { return porter_!=0; }
    void forget() { porter_=until_=0; }
private:
    uint64_t porter_=0,until_=0;Say say_=Say::Nothing;
};
// Another player's body in THIS game while that player drives or rides: not solid. The body is put inside the vehicle every frame, and
// its collision (the model's own) pressed this porter's truck into the ground until it hardly drove (live). The game's own switch,
// Entity::SetCollisionEnabled (charbody.h), both ways, and the same for every piece worn on the body: each is an entity with a
// collision of its own (the piece on the head stands inside the cab). A body that was not solid anyway (a character body) is never touched.
struct SolidApi {
    std::function<std::optional<bool>(uint64_t body)> solid;   // nothing: not read, or its class has a switch of its own
    std::function<void(uint64_t body,bool on)> set;
    std::function<std::vector<uint64_t>(uint64_t body)> pieces;   // the entities worn on that body (its gear copies); may be empty
};
class RiderBodies {
public:
    struct Body { uint64_t entity=0;bool inVehicle=false; };
    unsigned tick(const std::vector<Body>&,const SolidApi&);   // every tick, the live bodies; how many switches were thrown, pieces included
    size_t off() const { return off_.size(); }
private:
    std::set<uint64_t> off_;   // the bodies and pieces this switched off; one that is gone is forgotten
};
// Why the last capsule lookup stopped and what it read there: diagnostics only, bounded by the caller's log throttle.
std::string capsuleFailure();
// The game's routines (Windows only): hold `porter` on `helper` of `vehicle`, let it go, read the follow state.
struct Api {
    std::function<bool(uint64_t porter,uint64_t vehicle,const Seat& seat)> attach;
    std::function<void(uint64_t porter)> release;
    // `place` seats: hold the porter at a world transform, and move that place (every frame while he is held).
    std::function<bool(uint64_t porter,const Transform& at)> hold;
    std::function<bool(uint64_t porter,const Transform& at)> move;   // false: the game does not hold him at a place (state, fixed)
    std::function<uint8_t(uint64_t porter)> state;
    // rider_pose: the game's riding controls on this porter (a pose) or Is_Vehicle cleared (nothing). Empty when the
    // setters differ from the pinned build (the ride itself still works).
    std::function<bool(uint64_t porter,const std::optional<Pose>&)> seated;
    CapsuleApi capsule;
    PackApi pack;   // empty when the inventory update differs
    SolidApi solid; // empty when the switch differs
    StillApi still; // empty when the player states differ
    std::function<bool(uint64_t porter,const Transform&)> exactSeat;
    // He goes along with what he stands on: his place and his body are put there, and all he does himself goes on as it was: a step, a jump, a fall. The teleport above ends all of that,
    // in every frame it is called (live 2026-12-25: nobody could jump from a platform that moved, and whoever came down on one hung half a metre over it). Empty when the setters differ.
    std::function<bool(uint64_t porter,const Transform& to)> along;
};
// The follow state (the mover's byte 0x720) of a porter, read only from a live DSPlayerMover: the mover pointer must be a user
// address and its first word the DSPlayerMover vtable. A stale mover (the porter's mover freed or replaced since the pointer
// was read) fails that check and the byte behind it is never read: a read of freed memory is guarded, but the first-chance
// access violation it raises is recorded as a crash. nullopt: not a live mover.
std::optional<uint8_t> moverState(const discovery::Sampler&,uint64_t porter);
Api nativeApi(discovery::Sampler&);
// The collision switch alone (empty when its code differs from the pinned build): also for the own gear on the self body (chargear.h SelfUnsolid).
SolidApi nativeSolid(discovery::Sampler&);
}
