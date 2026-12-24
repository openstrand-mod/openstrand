#pragma once
// How a monster moves that a player leads (docs/design/wild.md): somebody rides on its back, or is it. Its own mind sleeps; the stick says where it
// goes, as it does for Sam: away from the camera, to its sides, back. It turns no faster than something so large can, walks a bend rather than sideways,
// strikes when it is told to and cannot do much else meanwhile. What moves is a place, a heading and the numbers its animations go by; the glue
// (mod_runtime_beast.cpp) puts the game's monster there and sets its controls. Pure: no game, no clock but dt.
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
namespace mod::beast {
using Vec3=std::array<double,3>;                      // x, y flat, z up; metres
enum Type : uint8_t { Octopus=0, Quad=1, Whale=2, Titan=3, Ghost=4 };   // the game's own numbers for them
// What its animations are told while it strikes: one of its controls, from so many milliseconds of the strike until so many.
struct Press { const char* control=nullptr;float v=0;unsigned from=0,to=0; };
struct Blow {
    const char* name=nullptr;                         // on the key; nullptr: it has no such strike
    double reach=0,wide=0,throwM=0;                   // so far ahead of its middle, felt so far around, who is hit flies so far
    unsigned hitMs=0,strikeMs=0,restMs=0;             // from its start until it lands, until it is over, and until the next one
    std::array<Press,3> press{};
    double goes=0,up=0;                               // until it lands the monster itself flies so far ahead, so high over the ground in the middle
    bool aims=false;                                  // it lands where its leader looked as it began, as far as `reach`
    unsigned throwsMs=0;                              // so long after its start a rock leaves its hand; 0: it throws none
};
enum { Quick=0,Great=1,Leap=2,Blows=3 };
struct Nature {
    uint8_t type;const char* kind;                    // kind: spawnkinds.h
    double walk,run,turn,push;                        // metres a second; degrees a second at a walk; metres a second each second
    double far,eye,side;                              // the camera: how far behind it, how high the place it looks at, and how far to the right of its middle (one that aims must not stand before what it aims at)
    double near;                                      // so near he may climb on
    double up,back;                                   // the rider, where no joint of it is known: how high, how far behind its middle
    bool flies;double high,climb;                     // it may leave the ground: so far over it, so fast up and down
    double drop;                                      // what flies strikes so far down
    double lies;                                      // so far before and behind its middle it lies on the ground: over a gap narrower than that it goes straight on
    std::array<Blow,Blows> blows;                     // the quick one, the great one, and the leap
};
const Nature* of(uint8_t type);
struct In { double forward=0,right=0,up=0,look=0;bool fast=false;std::array<bool,Blows> strike{};std::optional<Vec3> aim; };   // look: where the camera looks, degrees clockwise from +y; aim: the ground he looks at
struct Out {
    Vec3 at{};double yaw=0,speed=0;                   // where it is now, which way its nose points, how fast it goes
    double off=0;                                     // how far the way it wants to go is from its nose: degrees, more than 0 to its right
    double turned=0;                                  // degrees a second it turns now
    bool goes=false,flying=false,strikes=false,began=false,hits=false;Vec3 hit{};   // strikes: one is under way; began, hits: in this step; hit: where it lands
    bool spins=false;                                 // it turns on the spot
    int blow=-1;unsigned ms=0;                        // which strike is under way, and for how long
    double lift=0;                                    // how high it is in a leap: `at` has it already
};
using Ground=std::function<std::optional<double>(double x,double y,double z)>;
class Led {
public:
    void begin(const Nature& n,const Vec3& at,double yaw,double high=0){n_=n;at_=at;yaw_=yaw;speed_=t_=0;high_=n.flies?high:0;struck_=-1e9;blow_=0;landed_=true;target_.reset();}   // high: so far over the ground already
    Out step(double dt,const In&,const Ground&);
    const Vec3& at() const {return at_;}
    double yaw() const {return yaw_;}
    double high() const {return high_;}
private:
    Nature n_{};Vec3 at_{};double yaw_=0,speed_=0,high_=0,t_=0,struck_=-1e9;int blow_=0;bool landed_=true;std::optional<Vec3> target_;
};
// Where the camera goes that looks at a monster: `far` behind the place it looks at, along its own look; nearer where something is in the way (free: how
// far it is clear from there towards the camera).
Vec3 eye(const Vec3& focus,const Vec3& look,double far,const std::function<double(const Vec3& from,const Vec3& to)>& free={});
// How hard somebody is hit who stands there: 0 not at all .. 1 under its foot.
double felt(const Blow&,const Vec3& hit,const Vec3& who);
}
