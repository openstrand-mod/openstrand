#pragma once
// Places where the world pulls another way (jobs: Strandbox "Forces"): little weight, a lot of it, a well that drags everything to its
// middle, a push away from it, a rising wind, a wind along the ground, and a pad that throws whoever steps on it. Pure: where someone is
// says what pulls at him; leap.h moves Sam with it and machine.h a vehicle, so both feel the same place the same way.
// Axes: the game's (x and y on the ground, z up), metres and seconds.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::field {
using Vec3=std::array<double,3>;
constexpr double G=9.81;
enum class Kind : uint8_t { Light, Heavy, Well, Burst, Lift, Wind, Pad };
struct Info { Kind kind;const char* name;const char* title;const char* text;double radius,strength,low,high;bool aimed; };   // strength: what the player sets, low..high; aimed: its facing counts
const std::vector<Info>& kinds();
const Info* find(const std::string& name);
const Info& info(Kind);
struct Field {
    Kind kind=Kind::Light;Vec3 at{};double radius=30;
    double strength=0;      // Light, Heavy: his weight in percent; Well, Burst, Lift, Wind: metres a second he is taken along with; Pad: how many metres it throws
    double yaw=0,tilt=45;   // where a wind or a pad goes: degrees from +y clockwise (as an object faces), and up from the ground (a pad)
};
constexpr double HighM=60;                       // a place reaches so high over the ground (a well and a push: as high as it is wide)
// What it does to someone there. weight: his gravity, 1 as usual; flow: the wind he is taken along with (relative to nothing: a speed), and how
// firmly (1/s); thrown: the speed he leaves a pad with.
struct Pull { double weight=1;Vec3 flow{};double grip=0;std::optional<Vec3> thrown;bool any() const {return weight!=1||grip>0||thrown.has_value();} };
Pull at(const std::vector<Field>&,const Vec3& place,const Vec3& speed);
bool inside(const Field&,const Vec3& place);
Vec3 heading(double yaw,double tilt);            // one metre that way
// The speed that throws something `metres` far over flat ground at this angle, with this weight.
double throwSpeed(double metres,double tilt,double weight);
}
