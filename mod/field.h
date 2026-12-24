#pragma once
// Places where the world pulls another way (jobs: Strandbox "Forces"): little weight, a lot of it, a well that drags everything to its
// middle, a push away from it, a rising wind, a wind along the ground, a pad that throws whoever steps on it, and a cannon he climbs into. Pure: where someone is
// says what pulls at him; leap.h moves Sam with it and machine.h a vehicle, so both feel the same place the same way.
// Axes: the game's (x and y on the ground, z up), metres and seconds.
#include "forcekinds.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::field {
using Vec3=std::array<double,3>;
constexpr double G=9.81;
using Kind=forcekinds::Id;
struct Field {
    Kind kind=Kind::Light;Vec3 at{};double radius=30;
    double strength=0;      // Light, Heavy: his weight in percent; Well, Burst, Lift, Wind: metres a second he is taken along with; Pad, Cannon: how many metres it throws
    double yaw=0,tilt=45;   // where a wind or a pad goes: degrees from +y clockwise (as an object faces), and up from the ground (a pad)
};
constexpr double HighM=60;                       // a place reaches so high over the ground (a well and a push: as high as it is wide)
// What it does to someone there. weight: his gravity, 1 as usual; flow: the wind he is taken along with (relative to nothing: a speed), and how
// firmly (1/s); thrown: the speed he leaves a pad with.
// sling: he is in a well, and this is the speed that takes him out of it.
// barrel: he is at a cannon; the middle of its pipe over the ground, which way it points by itself, how far it shoots.
struct Barrel { Vec3 middle{};double yaw=0,tilt=45,metres=250; };
struct Pull { double weight=1;Vec3 flow{};double grip=0,sling=0;std::optional<Vec3> thrown;std::optional<Barrel> barrel;bool any() const {return weight!=1||grip>0||thrown.has_value()||barrel.has_value();} };
constexpr double BarrelReach=2.4,BarrelHalf=1.95,BarrelWide=.7,BarrelLow=10,BarrelHigh=85;   // half its length, half its width, metres; how flat and how steep it can point, degrees
inline double barrelLift(double tilt){return BarrelHalf*std::sin(tilt*3.14159265358979/180)+BarrelWide+.35;}   // its middle over the ground: the lower end stays clear of it
Pull at(const std::vector<Field>&,const Vec3& place,const Vec3& speed);
bool inside(const Field&,const Vec3& place);
inline Vec3 heading(double yaw,double tilt){const double a=yaw*3.14159265358979/180,t=tilt*3.14159265358979/180;return {std::sin(a)*std::cos(t),std::cos(a)*std::cos(t),std::sin(t)};}   // one metre that way
// The speed that throws something `metres` far over flat ground at this angle, with this weight.
inline double throwSpeed(double metres,double tilt,double weight){
    const double s=std::max(.17,std::sin(2*std::clamp(tilt,5.,85.)*3.14159265358979/180));return std::sqrt(std::max(0.,metres)*G*std::max(.05,weight)/s);}
}
