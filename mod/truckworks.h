#pragma once
// One vehicle's own numbers, changed while it is driven and put back afterwards: how large its wheels are, how long its suspension, how it
// is geared, how strong its engine is, how heavy it is, and whether the game holds its speed down. The game copies them from the kind's data
// into each vehicle as its body is made and reads the copy every step (game_offsets.md, "A vehicle's own numbers"), so no other truck
// notices. Everything is looked up again and checked on each call: a vehicle that comes back from far away has a new body.
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace mod::truckworks {
struct Mem { std::function<bool(uint64_t,void*,size_t)> read;std::function<bool(uint64_t,const void*,size_t)> write; };
// Vehicle entity: its physics object, its collision instance, the ids of its wheels' joints.
constexpr uint64_t Physics=0x330,Collision=0x340,WheelCount=0x4c0,TruckWheelJoints=0xc60,BikeWheelJoints=0xcb0;
// The physics object: Havok's vehicle, the flags, the speed the game allows (m/s), the wreck's limit (below 0: none), the forced scale, the
// jump's own little state, and the speed now (km/h).
constexpr uint64_t Instance=0x28,Flags=0xe0,TopSpeed=0xec,SpeedNow=0xf0,WreckLimit=0xf4,SpeedScale=0xfc,JumpState=0x10c;
constexpr uint32_t Unbound=8;                  // Flags: the step leaves out its limits (0x1c185c0: 100 m/s on wheels, 25 and 15 up a slope, 8 upwards)
constexpr int32_t JumpNone=4;                  // JumpState: a value none of its steps knows, or it would hold the handbrake while Unbound is set
// Havok's vehicle (vtable 0x3cc75b8): its body's id and its parts.
constexpr uint64_t InstanceVtable=0x3cc75b8,BodyId=0x20,Data=0x30,Engine=0x48,Gears=0x50,Springs=0x60,Drag=0x68;
constexpr uint64_t DataWheels=0x30,DataWheelList=0xa0,WheelBytes=0x28,WheelRadius=0,WheelWidth=8,WheelGrip=0xc,WheelGripMost=0x14;
constexpr uint64_t SpringList=0x18,SpringBytes=0x30,SpringLength=0x20,EngineRpm=0x20,EngineTorque=0x24,GearRatio=0x20,DragArea=0x1c;
constexpr unsigned WheelsMax=4;
struct Found {
    uint64_t physics=0,instance=0;unsigned wheels=0;
    std::array<uint64_t,WheelsMax> radius{},length{},grip{};uint64_t ratio=0,torque=0,drag=0;
    bool operator==(const Found& o) const {return physics==o.physics&&instance==o.instance&&wheels==o.wheels&&radius==o.radius;}
};
// The numbers of the vehicle this entity is; nullopt with why: no body now (far away), or not as this build has it.
std::optional<Found> find(const Mem&,uint64_t entity,uint64_t imageBase,std::string* why=nullptr);
struct Numbers { std::array<float,WheelsMax> radius{},length{},grip{};float ratio=0,torque=0,drag=0; };
std::optional<Numbers> read(const Mem&,const Found&);
struct Want {
    double wheels=1;             // how many times as large
    double spring=1;             // the suspension: how many times as long
    double grip=1,torque=1;      // the engine's strength at the wheel, whatever the wheel's size
    bool unbound=false;          // no limit of the game's own
    bool operator==(const Want& o) const {return wheels==o.wheels&&spring==o.spring&&grip==o.grip&&torque==o.torque&&unbound==o.unbound;}
    bool nothing() const {return *this==Want();}
};
// The wheels as they are drawn: a joint each (its number on the entity), whose record in both poses has a scale the game's own writer leaves
// alone (0x2f9e750 stores the turn and the place). Written every frame while it is not 1; 1 once more gives them back.
constexpr uint64_t Model=0xb8,PoseJoints=0x1a0,PoseBytes=0x70,JointBytes=0x30,JointScale=0x20,PoseSkeleton=0x190,SkeletonJoints=0x20;
unsigned drawWheels(const Mem&,uint64_t entity,unsigned wheels,double scale);   // how many records it wrote
class Works {
public:
    // Every frame while he drives it. true: the vehicle has these numbers now. A body made anew gets them again.
    bool hold(const Mem&,uint64_t entity,uint64_t imageBase,const Want&,std::string* why=nullptr);
    void release(const Mem&,uint64_t imageBase);  // its own numbers again, if it is still that body
    uint64_t entity() const {return entity_;}
    const std::optional<Found>& found() const {return found_;}
    const Numbers& stock() const {return stock_;}
    double lift() const {return lift_;}           // how much higher it stands now
private:
    uint64_t entity_=0;std::optional<Found> found_;Numbers stock_;std::optional<Want> held_;double lift_=0;
    void put(const Mem&,const Want&);
};
}
